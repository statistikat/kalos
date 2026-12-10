#include "kalos/state_space.hpp"
#include "kalos/detail/lapack.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

template<class Function>
bool rejects(Function function) {
    try { function(); } catch (const std::exception&) { return true; }
    return false;
}

// A unit shift is nilpotent, so P is the finite sum of shifted process
// covariances. This gives an oracle independent of either LAPACK solve.
void check_shift_covariance(const kalos::StationaryInitialization& result,
                            const kalos::DenseMatrix& noise) {
    constexpr long double covariance_tolerance = 1e-12;
    constexpr long double residual_tolerance = 1e-10;
    const auto m = noise.rows();
    const auto process_entry = [&noise](std::size_t i, std::size_t j) {
        return static_cast<long double>(noise(i, 0)) * noise(j, 0) +
               static_cast<long double>(noise(i, 1)) * noise(j, 1);
    };
    for (std::size_t j = 0; j < m; ++j) {
        for (std::size_t i = 0; i <= j; ++i) {
            long double expected = 0;
            for (std::size_t k = 0; j + k < m; ++k) expected += process_entry(i + k, j + k);
            const long double covariance = result.covariance(i, j);
            const long double process = process_entry(i, j);
            const long double shifted = j + 1 < m ? result.covariance(i + 1, j + 1) : 0;
            assert(result.covariance(i, j) == result.covariance(j, i));
            assert(std::abs(result.process_covariance(i, j) - process) <=
                   covariance_tolerance * std::max(1.0L, std::abs(process)));
            assert(std::abs(covariance - expected) <=
                   covariance_tolerance * std::max(1.0L, std::abs(expected)));
            assert(std::abs(covariance - shifted - process) <=
                   residual_tolerance * std::max({1.0L, std::abs(covariance),
                                                  std::abs(shifted), std::abs(process)}));
        }
    }
    assert(result.scaled_residual >= 0 && result.scaled_residual <= residual_tolerance);
    // The stability certificate for the same shift is diag(m, m-1, ..., 1).
    assert(std::abs(result.certificate_reciprocal_condition - 1.0 / m) <= covariance_tolerance);
}

// Exercise the two-RHS factor cache with repeated and alternating state
// orders. Keep the exact DGELSY comparison for OpenBLAS.
void check_shift_qr(std::size_t m, double loading) {
    using namespace kalos;
    DenseMatrix transition(m, m), noise(m, 2);
    for (std::size_t i = 0; i < m; ++i) {
        if (i + 1 < m) transition(i, i + 1) = 1;
        noise(i, 0) = loading / (i + 1);
        noise(i, 1) = (i % 3 == 0) ? -0.25 : 0.0;
    }
    const auto result = stationary_initialization({transition, std::vector<double>(m), noise, 0});
    if (std::string_view(lapack::provider_name()) == "R-configured BLAS/LAPACK") {
        check_shift_covariance(result, noise);
        return;
    }
    const auto n = m * m;
    DenseMatrix system(n, n), rhs(n, 2);
    for (std::size_t j = 0; j < m; ++j) {
        for (std::size_t i = 0; i < m; ++i) {
            const auto row = i + m * j;
            system(row, row) = 1;
            if (i + 1 < m && j + 1 < m) system(row, row + m + 1) = -1;
            rhs(row, 0) = result.process_covariance(i, j);
            rhs(row, 1) = i == j ? 1 : 0;
        }
    }
    const auto qr = qr_least_squares(system, rhs, 1e-12);
    for (std::size_t j = 0; j < m; ++j) {
        for (std::size_t i = 0; i <= j; ++i) {
            const long double left = qr.coefficients(i + m * j, 0);
            const long double right = qr.coefficients(j + m * i, 0);
            assert(result.covariance(i, j) == static_cast<double>((left + right) / 2));
        }
    }
}

int main() {
    check_shift_qr(14, 0.7);
    check_shift_qr(14, -2.3);
    check_shift_qr(8, 0.125);
    check_shift_qr(16, 0.0);
    check_shift_qr(14, 1.1);
    using namespace kalos;
    const auto model = stationary_arma({.7}, {}, {}, {}, 12);
    const MaskedSeries observations{{0, 2, 0, 1, 0}, {1, 0, 1, 0, 1}};
    const auto fit = stationary_innovations(observations, model.state_space);
    assert(fit.observed_count == 2);
    assert(std::abs(fit.initialization.covariance(0, 0) - 1 / (1 - .7 * .7)) < 1e-12);
    assert(fit.innovations.missing == observations.missing);
    assert(std::abs(fit.predictions[3] - .7 * .7 * 2) < 1e-12);
    assert(std::abs(fit.innovation_variances[3] - (1 + .7 * .7)) < 1e-12);
    assert(std::abs(fit.final_state[0] - .7) < 1e-12);
    const auto white = stationary_arma({}, {}, {}, {}, 1);
    assert(stationary_innovations({{0}, {0}}, white.state_space).profile_status == "zero_scale_boundary");
    assert(stationary_innovations({{}, {}}, white.state_space).profile_status == "no_observations");
    assert(rejects([&] { stationary_innovations(observations, model.state_space, 0, 0); }));
    assert(rejects([&] { stationary_initialization(stationary_arma({1}, {}, {}, {}, 1).state_space); }));
    assert(rejects([&] { stationary_initialization(stationary_arma({1.1}, {}, {}, {}, 1).state_space); }));
    assert(rejects([&] { stationary_arma({}, {}, {.2, .1}, {}, 12); }));
    assert(rejects([&] { stationary_innovations({{1e308}, {0}}, white.state_space); }));
    assert(rejects([&] { stationary_innovations({{1e-200}, {0}}, white.state_space); }));

    // Every callback boundary must unwind without altering caller-owned data.
    int polls = 0;
    stationary_innovations(observations, model.state_space, 0, 1, [&] { ++polls; });
    assert(polls > 5);
    for (int cancel_at = 1; cancel_at <= polls; ++cancel_at) {
        int count = 0;
        bool cancelled = false;
        try {
            stationary_innovations(observations, model.state_space, 0, 1, [&] {
                if (++count == cancel_at) throw std::runtime_error("cancelled");
            });
        } catch (const std::runtime_error& error) {
            cancelled = std::string(error.what()) == "cancelled";
        }
        assert(cancelled);
    }
    const auto again = stationary_innovations(observations, model.state_space);
    assert(again.fixed_log_likelihood == fit.fixed_log_likelihood);
    assert(observations.values == std::vector<double>({0, 2, 0, 1, 0}));
}
