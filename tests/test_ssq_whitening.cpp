#include "kalos/detail/ssq_deviances.hpp"

#include <algorithm>
#include <cassert>
#include <cfenv>
#include <cstring>
#include <limits>
#include <vector>

namespace {

using namespace kalos::detail;
using Column = std::vector<double>;

void same(double a, double b) {
    assert(std::memcmp(&a, &b, sizeof(double)) == 0);
}

void compare(const std::optional<PinnedMachinePoint>& actual,
             const std::optional<PinnedMachinePoint>& expected) {
    assert(bool(actual) == bool(expected));
    if (!expected) return;
    assert(actual->rank == expected->rank);
    same(actual->ldet, expected->ldet);
    same(actual->factor, expected->factor);
    same(actual->ssq_err, expected->ssq_err);
    same(actual->ssq_e, expected->ssq_e);
    same(actual->log_likelihood, expected->log_likelihood);
    assert(actual->b.size() == expected->b.size() && actual->e.size() == expected->e.size());
    for (std::size_t i = 0; i < actual->b.size(); ++i) same(actual->b[i], expected->b[i]);
    for (std::size_t i = 0; i < actual->e.size(); ++i) same(actual->e[i], expected->e[i]);
}

// Compare two independent models against individual calls. Reuse scratch
// across reversed lanes, rejected proposals, changed inputs and odd tails.
void check_pair(PinnedDeviancesWorkspace& workspace) {
    constexpr std::size_t n = 173;
    Column y(n, -0.0);
    for (std::size_t i = 5; i < n; ++i)
        y[i] = static_cast<double>((17 * i + i * i) % 97) / 8.0 - 4.0;
    for (std::size_t width : {1u, 2u, 3u, 4u, 5u, 7u, 8u, 15u, 16u, 17u, 21u}) {
        std::vector<Column> design(width, Column(n, -0.0));
        for (std::size_t j = 0; j < width; ++j) design[j][(j * 13 + 19) % n] = 1.;
        if (width > 3) design.back() = design.front();
        auto run = [&](const Column& a, const Column& b) {
            const auto pair = workspace.evaluate_pair(y, 1, 0, 2, 1, 12, design, a, b);
            compare(pair[0], pinned_deviances_evaluate_multi(y, 1, 0, 2, 1, 12, design, a));
            compare(pair[1], pinned_deviances_evaluate_multi(y, 1, 0, 2, 1, 12, design, b));
            return pair;
        };
        const Column a{0.25, 0., 0., 0.}, b{-0.5, 0.125, -0.25, 0.375};
        const auto first = run(a, b);
        assert(first[0] && first[1]);
        assert(first[0]->rank == width - (width > 3 ? 1 : 0));
        y.back() += 0.125;
        run(b, a);
        run(a, {0., 0.125, 0., 0.}); // Different effective AR orders.
        const Column invalid{0.25, 0., 0., std::numeric_limits<double>::infinity()};
        const auto rejected = run(invalid, b);
        assert(!rejected[0] && rejected[1]);
        const auto short_input = run(a, {});
        assert(short_input[0] && !short_input[1]);
        run(b, b);
    }
}

// The GLS landing calculation whitens each column separately. The Fixed
// computer uses the same unpivoted QR, so every coefficient, diagonal and
// residual sum of squares must agree, including the sign of a zero.
void check(PinnedDeviancesWorkspace& workspace, std::size_t p, std::size_t bp,
           std::size_t q, std::size_t bq, int period, const Column& parameters) {
    constexpr std::size_t n = 189;
    Column y(n);
    for (std::size_t i = 0; i < n; ++i)
        y[i] = static_cast<double>((i * i + 7 * i) % 97) / 8.0 - 4.0;
    for (std::size_t width : {3u, 4u, 5u, 7u, 8u, 9u, 24u}) {
        std::vector<Column> x(width, Column(n));
        for (std::size_t j = 0; j < width; ++j) {
            // Alternating dense and sparse columns have different first
            // active rows, even after the filter reaches its steady state.
            for (std::size_t i = 1; i < n; i += 2) x[j][i] = -0.0;
            const auto first = (j * 43 + 11) % (n - 1);
            x[j][first] = 1.0;
            if (j % 4 == 0) {
                for (std::size_t i = first + 1; i < n; ++i)
                    x[j][i] = static_cast<double>((i + j) % 5) / 16.0;
            }
        }
        x[2][3] = std::numeric_limits<double>::denorm_min();
        const auto scalar = pinned_gls_point(y, p, bp, q, bq, period, x, parameters, 0);
        PinnedRegressionDiagnostics diagnostics;
        const auto grouped = workspace.evaluate(y, p, bp, q, bq, period, x, parameters,
            PinnedComputerShape::Fixed, &diagnostics);
        assert(scalar && grouped && grouped->rank == width);
        assert(scalar->b.size() == width && grouped->b.size() == width);
        assert(scalar->uc_diag.size() == width && diagnostics.unscaled_covariance.size() == width * width);
        same(scalar->ssq_err, grouped->ssq_err);
        for (std::size_t j = 0; j < width; ++j) {
            same(scalar->b[j], grouped->b[j]);
            same(scalar->uc_diag[j], diagnostics.unscaled_covariance[j * (width + 1)]);
        }
        if (width == 7) {
            Column other = parameters;
            if (!other.empty()) other.front() *= 0.75;
            const auto pair = workspace.evaluate_pair(y, p, bp, q, bq, period, x, parameters, other);
            compare(pair[0], pinned_deviances_evaluate_multi(y, p, bp, q, bq, period, x, parameters));
            compare(pair[1], pinned_deviances_evaluate_multi(y, p, bp, q, bq, period, x, other));
        }
        if (width == 4) {
            std::fill(x[1].begin(), x[1].end(), -0.0);
            assert(!workspace.evaluate(y, p, bp, q, bq, period, x, parameters, PinnedComputerShape::Fixed));
            const auto full = workspace.evaluate(y, p, bp, q, bq, period, x, parameters);
            assert(full && full->rank == width - 1);
        }
    }
}

} // namespace

int main() {
    PinnedDeviancesWorkspace workspace;
    check_pair(workspace);
    check(workspace, 0, 0, 0, 0, 4, {});
    check(workspace, 0, 0, 1, 1, 12, {0.25, -0.5});
    check(workspace, 0, 0, 1, 1, 4, {0.25, -0.5});
    check(workspace, 1, 1, 0, 0, 12, {0.2, 0.1});
    // The automatic TD7 case frequently whitens this 15-state model.
    check(workspace, 1, 1, 2, 1, 12, {0.2, 0.1, 0.25, -0.125, -0.25});
    check(workspace, 1, 1, 2, 1, 12, {-0.33, -0.15, 0.2, 0.11, 0.12});
    // Same dimensions, but a nonzero lag 2 requires the full recursion.
    check(workspace, 13, 0, 2, 1, 12,
          {0.15, 0.12, 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.02, 0.2, 0.1, -0.15});
    check(workspace, 3, 0, 1, 1, 12, {0.25, -0.125, 0.0625, 0.125, -0.5});
    check(workspace, 1, 0, 2, 1, 12, {0.5, 0.25, -0.125, -0.25});
    // State lengths on and beyond the grouped path's stack limit.
    check(workspace, 0, 0, 3, 1, 12, {0.25, -0.125, 0.0625, -0.25});
    check(workspace, 0, 0, 4, 1, 12, {0.25, -0.125, 0.0625, -0.125, -0.25});
#ifdef FE_DOWNWARD
    const int initial = std::fegetround();
    if (initial != -1 && std::fesetround(FE_DOWNWARD) == 0) {
        check(workspace, 1, 1, 2, 1, 12, {0.2, 0.1, 0.25, -0.125, -0.25});
        check(workspace, 1, 0, 2, 1, 12, {0.5, 0.25, -0.125, -0.25});
        check_pair(workspace);
        assert(std::fegetround() == FE_DOWNWARD);
        std::fesetround(initial);
    }
#endif
}
