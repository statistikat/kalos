#include "kalos/batch_fit.hpp"
#include "kalos/detail/ssq_levmar.hpp"
#include "kalos/estimation_control.hpp"

#include <atomic>
#include <cassert>
#include <cfenv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {

void threads(const char* setting) {
#ifdef _WIN32
    assert(_putenv_s("KALOS_NUM_THREADS", setting) == 0);
#else
    assert(setenv("KALOS_NUM_THREADS", setting, 1) == 0);
#endif
}

void same(double a, double b) {
    assert(std::memcmp(&a, &b, sizeof(double)) == 0);
}

// Constant residuals stop after the first gradient. A fixed middle slot,
// a rejected probe and two distinct errors exercise the indexed handoff.
struct ProbeError { std::size_t slot; };

struct Probes final : kalos::detail::SsqVectorFunction {
    kalos::detail::SarimaSsqDomain bounds{1, 1, 1, 1};
    mutable std::atomic<unsigned> seen{0};
    mutable std::atomic<unsigned> calls{0};
    mutable std::atomic<bool> team{false};
    mutable unsigned pairs = 0;
    bool parallel = true;
    bool fail = false;
    const int rounding = std::fegetround();

    const kalos::detail::SarimaSsqDomain& domain() const override { return bounds; }
    bool parallel_probes() const override { return parallel; }
    ProbePair ssq_evaluate_pair(const std::vector<double>& a,
        const std::vector<double>& b) const override {
        assert(!parallel && !kalos::in_parallel_region());
        assert(a[0] != 0. && a[2] == 0. && b[0] == 0. && b[2] != 0.);
        ++pairs;
        return SsqVectorFunction::ssq_evaluate_pair(a, b);
    }
    std::optional<kalos::detail::SsqPoint> ssq_evaluate(
        const std::vector<double>& x) const override {
        assert(std::fegetround() == rounding);
        ++calls;
        assert(x.size() == 4 && (x[1] == 0.125 || x[1] == 2.0));
        for (std::size_t j : {0u, 2u, 3u}) {
            if (x[j] == 0.0) continue;
            assert((seen.fetch_or(1u << j) & (1u << j)) == 0);
            if (kalos::in_parallel_region()) team = true;
            if (fail && j != 2) throw ProbeError{j};
            if (j == 2) return std::nullopt;
        }
        return kalos::detail::SsqPoint{{1.0, -0.0, 0.5, 0.0}, 1.25};
    }
};

void check_probes(bool parallel, bool fail) {
    Probes fn;
    fn.parallel = parallel;
    fn.fail = fail;
    const kalos::detail::SsqFixedSeam seam(fn.domain(), {0, 1, 0, 0}, {0., 0.125, 0., 0.});
    const auto caller = std::this_thread::get_id();
    int interrupts = 0;
    const auto interrupt = [&] {
        assert(std::this_thread::get_id() == caller);
        ++interrupts;
    };
    try {
        const auto result = kalos::detail::minimize_ssq_levmar(
            fn, {0., 0., 0.}, 1e-7, interrupt, &seam);
        assert(!fail && result.iterations == 1 && result.evaluations == 1);
        assert(result.stop == 1 && result.parameters[1] == 0.125);
        same(result.objective, 1.25);
        same(result.e[1], -0.0);
    } catch (const ProbeError& error) {
        assert(fail && error.slot == 0);
    }
    // Both failed slots and the rejected middle slot must finish before
    // the caller consumes any error, even with fewer workers than probes.
    assert(fn.calls == 4 && fn.seen == 0b1101);
    assert(interrupts == 3);
    assert(fn.pairs == (parallel ? 0u : 1u));
    assert(std::fegetround() == fn.rounding);
    const bool multiple = kalos::parallel_probe_threads(kalos::parallel_info()) > 1;
    assert(fn.team == (parallel && multiple));
}

void check_probe_groups() {
    // Two workers give a full group of 16 and a final partial group.
    // Use independent slots so no internal team size or ordering is assumed.
    constexpr std::size_t count = 19;
    std::atomic<unsigned> seen{0};
    const auto caller = std::this_thread::get_id();
    const int rounding = std::fegetround();
    const auto probe = [&](std::size_t i) {
        assert(i < count && std::fegetround() == rounding);
        assert((seen.fetch_or(1u << i) & (1u << i)) == 0);
        if (i == 0 || i == 15 || i == 18) throw ProbeError{i};
        return i;
    };
    const auto interrupt = [&] { assert(std::this_thread::get_id() == caller); };
    using namespace kalos::detail;
    const auto results = fit_batch_impl<BatchSchedule::Static>(count, probe, interrupt);
    assert(results.size() == count && seen == (1u << count) - 1);
    for (std::size_t i = 0; i < count; ++i) {
        if (i == 0 || i == 15 || i == 18) {
            try {
                std::rethrow_exception(std::get<0>(results[i]));
            } catch (const ProbeError& error) {
                assert(error.slot == i);
            }
        } else {
            assert(std::get<1>(results[i]) == i);
        }
    }
}

void check_skipped_probes() {
    using namespace kalos::detail;
    Probes fn;
    // The pinned value is outside the domain. No perturbation of a free
    // parameter can repair it, so all three deflated steps are zero.
    const SsqFixedSeam invalid(fn.domain(), {0, 1, 0, 0}, {0., 2., 0., 0.});
    const auto result = minimize_ssq_levmar(fn, {0., 0., 0.}, 1e-7, {}, &invalid);
    assert(fn.calls == 1 && result.evaluations == 1 && fn.pairs == 0);
    assert(result.stop == 5 && result.iterations == 1);

    const SsqFixedSeam valid(fn.domain(), {0, 1, 0, 0}, {0., 0.125, 0., 0.});
    struct Cancel {};
    try {
        minimize_ssq_levmar(fn, {0., 0., 0.}, 1e-7, [] { throw Cancel{}; }, &valid);
        assert(false);
    } catch (const Cancel&) {
        assert(fn.calls == 2 && fn.seen == 0);
    }
}

kalos::SarimaEstimationRequest regression(std::size_t columns, bool fixed) {
    kalos::SarimaEstimationRequest r{};
    r.control = {1e-7, 1e-4, true, false, true, true, kalos::EstimationStartingPoint::Zero,
        kalos::EstimationSolver::PinnedLevenbergMarquardt};
    r.period = 12;
    r.d = r.seasonal_d = 1;
    r.request_landing_point = true;
    r.blocks[0] = {{0., 0., 0.}, {0, 0, 0}};
    if (fixed) {
        r.blocks[0].fixed[1] = 1;
        r.blocks[0].initial[1] = 0.125;
    }
    r.blocks[1] = r.blocks[3] = {{0.}, {0}};
    constexpr std::size_t n = 180;
    r.series.missing.assign(n, 0);
    unsigned state = 17;
    for (std::size_t i = 0; i < n; ++i) {
        state = 1664525u * state + 1013904223u;
        r.series.values.push_back(100. + i / 16. + i % 12 + (state >> 16) / 65536.);
    }
    r.design.columns = columns;
    r.design.coefficients.assign(columns, 0.);
    r.design.fixed.assign(columns, 0);
    r.design.values.assign(columns * n, 0.);
    for (std::size_t j = 0; j < columns; ++j) r.design.values[j * n + 21 + 5 * j] = 1.;
    return r;
}

void compare(const kalos::SarimaEstimationResult& a, const kalos::SarimaEstimationResult& b) {
    assert(a.status == b.status && a.converged == b.converged);
    assert(a.has_landing_point == b.has_landing_point && a.passes.size() == b.passes.size());
    same(a.log_likelihood, b.log_likelihood);
    for (std::size_t i = 0; i < a.coefficients.size(); ++i) {
        assert(a.coefficients[i].size() == b.coefficients[i].size());
        for (std::size_t j = 0; j < a.coefficients[i].size(); ++j)
            same(a.coefficients[i][j], b.coefficients[i][j]);
    }
    for (std::size_t i = 0; i < a.passes.size(); ++i) {
        const auto& x = a.passes[i];
        const auto& y = b.passes[i];
        assert(x.stage == y.stage && x.attempted == y.attempted &&
            x.gates_passed == y.gates_passed && x.accepted == y.accepted &&
            x.optimizer_status == y.optimizer_status && x.evaluations == y.evaluations &&
            x.detail == y.detail);
        same(x.log_likelihood, y.log_likelihood);
    }
}

void check_fit(std::size_t columns, bool fixed) {
    const auto r = regression(columns, fixed);
    const auto caller = std::this_thread::get_id();
    int calls = 0;
    const auto interrupt = [&] {
        assert(std::this_thread::get_id() == caller);
        ++calls;
    };
    threads("1");
    const auto reference = kalos::estimate_sarima_fixed(r, interrupt);
    assert(std::isfinite(reference.log_likelihood));
    assert(!reference.passes.empty() && reference.passes.front().evaluations > 1);
    if (fixed) same(reference.coefficients[0][1], 0.125);
    const int serial_calls = calls;
    auto inference = r;
    inference.capture_lm_derivatives = true;
    const auto reported = kalos::estimate_sarima_fixed(inference);
    compare(reference, reported);
    assert(reference.lm_gradient.empty() && reference.lm_curvature.empty());
    const std::size_t n = fixed ? 4 : 5;
    assert(reported.lm_gradient.size() == n && reported.lm_curvature.size() == n * n);
    assert(std::isfinite(reported.lm_objective) && reported.lm_objective > 0.);
    for (std::size_t j = 0; j < n; ++j) {
        assert(std::isfinite(reported.lm_gradient[j]));
        assert(reported.lm_curvature[j * n + j] > 0.);
        for (std::size_t i = 0; i < j; ++i)
            same(reported.lm_curvature[j * n + i], reported.lm_curvature[i * n + j]);
    }
    const auto warm = kalos::optimize_sarima_from(r, reference.coefficients);
    assert(warm.has_landing_point && std::isfinite(warm.log_likelihood));
    for (const char* count : {"2", "5", "3"}) {
        threads(count);
        calls = 0;
        compare(reference, kalos::estimate_sarima_fixed(r, interrupt));
        assert(calls == serial_calls);
        compare(warm, kalos::optimize_sarima_from(r, reference.coefficients));
    }
    const auto batch = kalos::fit_batch(4, [&](std::size_t) {
        return kalos::estimate_sarima_fixed(r);
    });
    for (const auto& fit : batch) compare(reference, std::get<1>(fit));
}

} // namespace

int main() {
    threads("4");
    check_probes(false, false);
    check_probes(true, false);
    check_probes(true, true);
    check_skipped_probes();
    threads("2");
    check_probes(true, true);
    check_probe_groups();
#ifdef FE_DOWNWARD
    const int initial = std::fegetround();
    if (initial != -1 && std::fesetround(FE_DOWNWARD) == 0) {
        check_probes(true, false);
        assert(std::fesetround(initial) == 0);
    }
#endif
    check_fit(5, false);
    check_fit(24, false);
    check_fit(24, true);
}
