#include "kalos/arma_optimizer.hpp"
#include "kalos/detail/ssq_deviances.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
// The large level relative to month-to-month changes puts the stationary
// AR(1) optimum inside one difference step of a unit root. Alternating signs
// reflects the same likelihood at the negative boundary.
void check_ar1_boundary(int sign) {
    using namespace kalos;
    MaskedSeries x;
    for (int i = 1; i <= 120; ++i) {
        x.values.push_back((100+std::sin(i/3.)) * (i%2 ? 1 : sign));
        x.missing.push_back(0);
    }
    const RegressionDesign empty{0, {}, {}, {}};
    std::array<ArmaParameterBlock,4> blocks{};
    blocks[0] = {{.2*sign}, {0}};
    const ArmaParameterMap map(blocks);
    const auto run = [&](const OptimizerControl& control) {
        return optimize_arma_objective(x, empty, map, map.initial_coordinates(), 12, 0, 0,
                                       0, 1e-10, 0, control);
    };
    const OptimizerControl defaults;
    const auto fit = run(defaults);
    assert(fit.converged && fit.status == "converged_gradient");
    const auto point = std::static_pointer_cast<const ArmaOptimizationPoint>(fit.final.detail);
    const long double p = point->objective.parameters.coefficients[0][0];
    assert(std::abs(p-sign*0.9999973335004856) < 1e-12);
    // Independent score from the innovations, without the shifted polynomial.
    const long double initial = x.values[0];
    const long double variance = (1-p)*(1+p);
    long double ssq = variance*initial*initial, derivative = -p*initial*initial;
    for (std::size_t i = 1; i < x.values.size(); ++i) {
        const auto e = x.values[i]-p*x.values[i-1];
        ssq += e*e;
        derivative -= x.values[i-1]*e;
    }
    const auto score = (1-map.margin())*(x.values.size()*derivative/ssq+p/variance);
    assert(std::abs(score) <= defaults.gradient_tolerance);
    assert(std::abs(fit.gradient[0]-score) < 1e-7);
    assert(fit.difference_schemes[0] == "analytic_ar1" && fit.difference_steps[0] == 0);
    assert(fit.trace.back().gradient_bound == std::abs(fit.gradient[0])+fit.gradient_error[0]);
    assert(fit.trace.back().gradient_bound <= defaults.gradient_tolerance);
    assert(fit.trace.back().evaluations == fit.evaluations);
    assert(fit.trace.back().iteration == fit.iterations);
    assert(fit.trace.back().function_change > 0);
    assert(evaluate_arma_objective(x, empty, map, point->coordinates, 12, 0, 0).value ==
           fit.final.value);

    // The failed stencil cannot spend another evaluation or accept another
    // step when either limit has been reached. Retain the prior objective.
    auto limited = defaults;
    limited.max_evaluations = fit.evaluations-1;
    const auto budget = run(limited);
    assert(!budget.converged && budget.evaluations == limited.max_evaluations);
    assert(budget.final.value > fit.final.value);
    limited = defaults;
    limited.max_iterations = fit.iterations-1;
    const auto capped = run(limited);
    assert(!capped.converged && capped.iterations == limited.max_iterations);
    assert(capped.final.value == budget.final.value);
}
} // namespace

int main() {
    using namespace kalos;
    check_ar1_boundary(1);
    check_ar1_boundary(-1);
    const MaskedSeries series{{.2,.6,-.3,.1,-.7,-.3,.1,.7,.6,-.2,-.5,.3},std::vector<std::uint8_t>(12,0)};
    const RegressionDesign empty{0,{},{},{}};
    std::array<ArmaParameterBlock,4> blocks{}; blocks[0]={{0},{0}};
    const ArmaParameterMap map(blocks);
    const auto fit=optimize_arma_objective(series,empty,map,{0},4,0,0);
    assert(fit.converged);
    const auto detail=std::static_pointer_cast<const ArmaOptimizationPoint>(fit.final.detail);
    assert(detail && detail->objective.status=="available" && detail->objective.value==fit.final.value);
    const auto phi=detail->objective.parameters.coefficients[0][0];
    // Closed AR(1) likelihood under stationary initialization, no filtering.
    const auto analytic=[&](double p) {
        double q=(1-p*p)*series.values[0]*series.values[0];
        for(std::size_t i=1;i<series.values.size();++i) q+=std::pow(series.values[i]-p*series.values[i-1],2);
        return .5*(12*(std::log(2*std::acos(-1.0))+1+std::log(q/12))-std::log(1-p*p));
    };
    // Independent golden-section scalar search, separate from BFGS/differences.
    double low=-.95,high=.95;
    const double ratio=(std::sqrt(5.0)-1)/2;
    for(int i=0;i<100;++i) {
        const auto left=high-ratio*(high-low),right=low+ratio*(high-low);
        if(analytic(left)<analytic(right)) high=right; else low=left;
    }
    assert(std::abs(phi-(low+high)/2)<2e-6);
    assert(std::abs(fit.final.value-analytic(phi))<1e-10);
    assert(evaluate_arma_objective(series,empty,map,detail->coordinates,4,0,0).value==fit.final.value);
    OptimizerControl limited; limited.max_evaluations=2;
    const auto limit=optimize_arma_objective(series,empty,map,{0},4,0,0,0,1e-10,0,limited);
    assert(limit.status=="evaluation_limit" && limit.evaluations==2 && !limit.converged);
    const auto extreme=optimize_arma_objective(series,empty,map,{1000},4,0,0);
    assert(extreme.status=="initial_unavailable" && extreme.final.status=="parameter_boundary");
    const auto near=optimize_arma_objective(series,empty,map,{10},4,0,0);
    assert(!near.converged); // Saturating coordinates must not yield a false small gradient.
    const auto thread=std::this_thread::get_id();
    int callbacks=0;
    optimize_arma_objective(series,empty,map,{0},4,0,0,0,1e-10,0,{},[&]{
        assert(std::this_thread::get_id()==thread); ++callbacks;
    });
    for(int stop=1;stop<=callbacks;++stop) {
        int count=0; bool interrupted=false;
        try { optimize_arma_objective(series,empty,map,{0},4,0,0,0,1e-10,0,{},[&]{
            if(++count==stop) throw std::runtime_error("optimizer cancellation");
        }); } catch(const std::runtime_error& e) { interrupted=std::string(e.what())=="optimizer cancellation"; }
        assert(interrupted);
    }
    const auto again=optimize_arma_objective(series,empty,map,{0},4,0,0);
    assert(again.coordinates==fit.coordinates && again.final.value==fit.final.value && again.evaluations==fit.evaluations);

    kalos::detail::ExactArmaProfileCache cache;
    for (int run = 0; run < 2; ++run) {
        const auto cached = kalos::detail::optimize_exact_profile(series, empty, map,
            {0}, 4, 0, 0, {}, {}, cache);
        assert(cached.status == fit.status && cached.evaluations == fit.evaluations);
        assert(cached.coordinates == fit.coordinates && cached.final.value == fit.final.value);
    }
    auto other = series;
    other.missing.front() = 1;
    const auto masked_exact = optimize_arma_objective(other, empty, map, {0}, 4, 0, 0);
    const auto masked_cached = kalos::detail::optimize_exact_profile(other, empty, map,
        {0}, 4, 0, 0, {}, {}, cache);
    assert(masked_exact.final.value != fit.final.value);
    assert(masked_exact.final.value == masked_cached.final.value);

    // Compare the same physical point before finite-difference steps, with
    // both seasonal frequencies and parameters near the admissibility limits.
    OptimizerControl one_point;
    one_point.max_evaluations = 1;
    for (int period : {4, 12}) {
        MaskedSeries seasonal;
        RegressionDesign design{1, {}, {0}, {0}};
        for (int t = 0; t < 84; ++t) {
            seasonal.values.push_back(std::sin(t * 1.31) + std::cos(t / 7.0) + 2 * t);
            seasonal.missing.push_back(0);
            design.values.push_back(std::cos(t / 17.0));
        }
        const ArmaParameterMap near_boundary({{
            {{.995}, {0}}, {{-.995}, {0}}, {{}, {}}, {{-.985}, {0}}
        }});
        const auto point = near_boundary.initial_coordinates();
        const auto differences = kalos::detail::pinned_backfilter_apply(
            kalos::detail::pinned_differencing_polynomial(period, 1, 1), seasonal.values);
        const std::vector<double> jvm{-.995, -.995, -.985};
        const auto full_profile = kalos::detail::pinned_deviances_evaluate(
            differences, 1, 0, 1, 1, period, {}, jvm);
        const auto scalar_profile = kalos::detail::pinned_stationary_scalar_profile(
            differences, 1, 0, 1, 1, period, jvm);
        assert(full_profile && scalar_profile && *scalar_profile == full_profile->log_likelihood);
        const std::vector<double> zero(differences.size());
        assert(!kalos::detail::pinned_stationary_scalar_profile(zero, 1, 0, 1, 1, period, jvm));
        const auto run = [&] {
            const auto exact = optimize_arma_objective(seasonal, design, near_boundary, point,
                period, 1, 1, 0, 1e-10, 0, one_point);
            const auto accelerated = kalos::detail::optimize_stationary_profile(seasonal, design,
                near_boundary, point, period, 1, 1, one_point, {});
            assert(exact.final.status == accelerated.final.status);
            if (exact.final.status == "available")
                assert(std::abs(exact.final.value - accelerated.final.value) < 1e-8);
            return std::static_pointer_cast<const ArmaOptimizationPoint>(accelerated.final.detail);
        };
        const auto complete = run();
        assert(complete->objective.status == "available" && !complete->objective.likelihood);
        seasonal.missing[period + 1] = 1;
        const auto gapped = run();
        assert(gapped->objective.status == "available" && gapped->objective.likelihood);
        seasonal.missing[period + 1] = 0;
        design.fixed.front() = 1;
        design.coefficients.front() = .25;
        const auto fixed = run();
        assert(fixed->objective.status == "available" && fixed->objective.likelihood);
        design.fixed.front() = 0;
        design.coefficients.front() = 0;
        const auto column = design.values;
        design.values.insert(design.values.end(), column.begin(), column.end());
        design.columns = 2;
        design.fixed.push_back(0);
        design.coefficients.push_back(0);
        const auto dependent = run();
        assert(dependent->objective.status == "rank_deficient" && dependent->objective.likelihood);
    }
    std::cout<<"PASS: ARMA optimizer, independent AR(1) optimum, limits and "<<callbacks<<" main-thread cancellation boundaries\n";
}
