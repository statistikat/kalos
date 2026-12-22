#include "kalos/detail/ssq_deviances.hpp"

#include <cassert>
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

} // namespace

int main() {
    // Every remainder on both sides of the four- and eight-column boundaries,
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
    // in the same group, then a signed-zero column in the scalar tail.
    check({1.0, 0.5, -0.5, 0.0, 0.0, 0.0,
           1.0, -4.0, 0.0, -0.0, 0.0, 0.0,
           0x1p52, 2.0, 0x1p54, 0.0, 0.0, 0.0,
           -0.0, -0.0, 0.0, -0.0, -0.0, -0.0,
           1.0, std::numeric_limits<double>::quiet_NaN(), 2.0, 0.0, 0.0, 0.0,
           -0.0, -0.0, 0.0, -0.0, -0.0, -0.0}, 6, 6, 0, 0.5);
}
