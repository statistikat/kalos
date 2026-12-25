#include "kalos/detail/ssq_deviances.hpp"

#include <algorithm>
#include <cassert>
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

namespace {

// Original column-at-a-time Reflector.lapply, including the zero-sum guard.
void scalar(std::vector<double>& qr, std::size_t rows, std::size_t cols,
            std::size_t k, double beta) {
    const std::size_t start = k * (rows + 1);
    for (std::size_t j = k + 1; j < cols; ++j) {
        const std::size_t pos = j * rows + k;
        double s = qr[pos] / beta;
        for (std::size_t t = 1; t < rows - k; ++t) {
            s += qr[pos + t] * qr[start + t];
        }
        if (s != 0.0) {
            qr[pos] -= s;
            const double c = -s * beta;
            for (std::size_t t = 1; t < rows - k; ++t) {
                qr[pos + t] += c * qr[start + t];
            }
        }
    }
}

void check(std::vector<double> qr, std::size_t rows, std::size_t cols,
           std::size_t k, double beta) {
    auto expected = qr;
    scalar(expected, rows, cols, k, beta);
    kalos::detail::pinned_apply_reflector(qr.data() + k * (rows + 1), rows,
                                          rows - k, cols - k - 1, beta);
    // Folding a constant beta into -s * beta can change the sign of a
    // propagated NaN. Compare every other bit, including the signs of zeros.
    for (std::size_t i = 0; i < qr.size(); ++i) {
        const double actual = std::isnan(expected[i])
            ? std::copysign(qr[i], expected[i]) : qr[i];
        assert(std::memcmp(&expected[i], &actual, sizeof(double)) == 0);
    }
}

void same(double a, double b) {
    assert(std::memcmp(&a, &b, sizeof(double)) == 0);
}

// A scalar two-pass reference for well-conditioned full-rank designs. Save
// each reflector, then apply the chain separately to the untouched response.
void check_solve(std::size_t rows, std::size_t cols, bool directed = false) {
    using namespace kalos::detail;
    using Column = std::vector<double>;
    std::vector<Column> design(cols, Column(rows));
    Column qr(rows * cols), beta(cols), diagonal(cols), y(rows);
    // Each column is close to a coordinate vector, with strictly decreasing
    // norms even after projection. Reversing them forces the pivoting solver
    // to restore this same order. The larger response must never be a pivot.
    for (std::size_t j = 0; j < cols; ++j) {
        const double scale = std::ldexp(1.0, static_cast<int>(cols - j));
        for (std::size_t i = 0; i < rows; ++i) {
            const double perturbation = (static_cast<int>((73 * i + 19 * j) % 31) - 15) / (directed ? 128.0 : 1024.0);
            design[j][i] = qr[j * rows + i] = scale * ((i == j ? 1.0 : 0.0) + perturbation);
        }
    }
    for (std::size_t i = 0; i < rows; ++i)
        y[i] = (static_cast<int>(i % 7) - 3) * 0x1p32 + 0.125;

    for (std::size_t k = 0; k < cols; ++k) {
        double* v = qr.data() + k * (rows + 1);
        const double norm = pinned_data_norm2(v, rows - k);
        assert(norm > 0.0 && v[0] > 0.0);
        beta[k] = norm / (norm + v[0]);
        for (std::size_t i = 1; i < rows - k; ++i) v[i] /= norm;
        if (!directed)
            scalar(qr, rows, cols, k, beta[k]);
        else
            pinned_apply_reflector(v, rows, rows - k, cols - k - 1, beta[k]);
        diagonal[k] = -norm;
    }
    Column x = y;
    for (std::size_t k = 0; k < cols; ++k) {
        double sum = x[k] / beta[k];
        for (std::size_t i = k + 1; i < rows; ++i) sum += x[i] * qr[k * rows + i];
        if (sum == 0.0) continue;
        x[k] -= sum;
        const double factor = -sum * beta[k];
        for (std::size_t i = k + 1; i < rows; ++i) x[i] += factor * qr[k * rows + i];
    }
    double ssq = 0.0;
    for (std::size_t i = cols; i < rows; ++i) ssq += x[i] * x[i];
    for (std::size_t k = cols; k-- > 0;) {
        x[k] /= diagonal[k];
        for (std::size_t i = k; i-- > 0;) x[i] -= x[k] * qr[k * rows + i];
    }

    const auto fixed = pinned_fast_ols_fit(y, design);
    if (!directed) std::reverse(design.begin(), design.end());
    const auto pivoted = pinned_ols_fit(y, design);
    assert(fixed && pivoted && fixed->rank == cols && pivoted->rank == cols);
    same(fixed->residual_ssq, ssq);
    same(pivoted->residual_ssq, ssq);
    for (std::size_t j = 0; j < cols; ++j) {
        same(fixed->coefficients[j], x[j]);
        same(pivoted->coefficients[directed ? j : cols - 1 - j], x[j]);
    }

    // With no ARMA terms the filter is the identity. Check the compact
    // residual slice when rank is smaller than the number of columns.
    if (!directed && rows > cols) {
        design.insert(design.begin(), Column(rows, -0.0));
        PinnedRegressionDiagnostics diagnostics;
        const auto fit = pinned_deviances_evaluate_multi(y, 0, 0, 0, 0, 12, design, {},
            PinnedComputerShape::Full, &diagnostics);
        assert(fit && fit->rank == cols && fit->b.size() == cols + 1);
        same(fit->ssq_err, ssq);
        same(fit->b[0], 0.0);
        assert(diagnostics.qr_residuals.size() == rows - cols);
        for (std::size_t i = cols; i < rows; ++i)
            same(diagnostics.qr_residuals[i - cols], x[i]);
    }
}

// The first reflector maps row 1 to row 0. Both final columns then
// require a norm refresh. The tiny independent part of the last column
// must win the next available pivot over the exactly dependent column 18.
void check_norm_refresh() {
    using Column = std::vector<double>;
    constexpr std::size_t rows = 43, cols = 20;
    std::vector<Column> design(cols, Column(rows, -0.0));
    Column y(rows, -0.0);
    design[0][1] = 8.0;
    y[1] = 10.0;
    for (std::size_t j = 1; j < 18; ++j) {
        design[j][1] = 1.0;
        design[j][j + 1] = y[j + 1] = 4.0;
    }
    design[18][1] = design[19][1] = 2.0;
    design[19][19] = y[19] = 0x1p-26;
    y.back() = 0.25;
    const auto fit = kalos::detail::pinned_ols_fit(y, design);
    assert(fit && fit->rank == cols - 1);
    same(fit->coefficients[0], -9.0 / 8.0);
    for (std::size_t j = 1; j < cols; ++j)
        same(fit->coefficients[j], j == 18 ? 0.0 : 1.0);
    same(fit->residual_ssq, 0.0625);
}

// Squaring the first entry overflows the initial fast norm, but the
// scaled Householder norm and the solution are both finite.
void check_large_pivot() {
    constexpr std::size_t cols = 16;
    std::vector<std::vector<double>> design(cols, std::vector<double>(cols, 0.0));
    for (std::size_t j = 0; j < cols; ++j) design[j][j] = 1.0;
    design[0][0] = 0x1p600;
    const auto fit = kalos::detail::pinned_ols_fit(std::vector<double>(cols, 1.0), design);
    assert(fit && fit->rank == cols);
    same(fit->coefficients[0], 0x1p-600);
    for (std::size_t j = 1; j < cols; ++j) same(fit->coefficients[j], 1.0);
}

} // namespace

int main() {
    for (std::size_t cols = 1; cols <= 17; ++cols) {
        check_solve(cols, cols);
        check_solve(73, cols);
    }
    // Exercise repeated tiles, a partial tile, and both sides of the
    // packing limit with and without the final response tail.
    for (std::size_t cols : {20, 21, 28, 33, 63, 64, 65}) {
        check_solve(cols, cols);
        check_solve(211, cols);
    }
    check_norm_refresh();
    check_large_pivot();

    // Directed rounding can distinguish a sign change before multiplication
    // from one after it. Compare each solve with applying the same design
    // reflectors without the response, then transforming it separately.
#if defined(FE_DOWNWARD) && defined(FE_UPWARD) && defined(FE_TOWARDZERO)
    const int initial = std::fegetround();
    for (int mode : {FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        if (initial == -1 || std::fesetround(mode) != 0) continue;
        for (std::size_t cols = 4; cols <= 17; ++cols) check_solve(cols + 3, cols, true);
        assert(std::fegetround() == mode);
        std::fesetround(initial);
    }
#endif

    // A nonzero response cannot supply rank to an all-zero design.
    const std::vector<double> y{1., -2., 3., -4., 5., -6., 7., -8.};
    const std::vector<std::vector<double>> zero(8, std::vector<double>(8, 0.0));
    const auto empty = kalos::detail::pinned_ols_fit(y, zero);
    assert(empty && empty->rank == 0 && empty->coefficients.size() == zero.size());
    same(empty->residual_ssq, 204.0);

    // Every remainder on both sides of the eight-column boundary,
    // then a wide monthly design. Exercise later diagonals with a shorter window.
    for (std::size_t cols : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 37}) {
        for (std::size_t rows : {cols, std::size_t{224}}) {
            std::vector<double> qr(rows * cols);
            for (std::size_t i = 0; i < qr.size(); ++i) {
                qr[i] = (static_cast<int>((i * 73 + i / rows) % 101) - 50) / 53.0;
            }
            for (std::size_t k = 0; k < cols; ++k) {
                check(qr, rows, cols, k, 0.731);
            }
        }
    }

    // Exact cancellation, order-sensitive cancellation and NaN propagation
    // in the same group, then a signed-zero column.
    check({1.0, 0.5, -0.5, 0.0, 0.0, 0.0,
           1.0, -4.0, 0.0, -0.0, 0.0, 0.0,
           0x1p52, 2.0, 0x1p54, 0.0, 0.0, 0.0,
           -0.0, -0.0, 0.0, -0.0, -0.0, -0.0,
           1.0, std::numeric_limits<double>::quiet_NaN(), 2.0, 0.0, 0.0, 0.0,
           -0.0, -0.0, 0.0, -0.0, -0.0, -0.0}, 6, 6, 0, 0.5);
}
