#include "kalos/tramo_seats_pipeline.hpp"
#include "kalos/detail/seats_wk_diagnostics.hpp"

#include <cassert>
#include <cmath>
#include <vector>

namespace {
void check(const kalos::seats_wk_test& t, int n, double estimate, double theory,
           double se, double p) {
  assert(t.status == "available");
  assert(t.n == n);
  assert(std::abs(t.estimate - estimate) < 1e-7);
  assert(std::abs(t.theory - theory) < 1e-7);
  assert(std::abs(t.standard_error - se) < 1e-7);
  assert(std::abs(t.p_value - p) < 2e-6);
}
}  // namespace

int main() {
  // R datasets::UKgas. JD+ 3.9.0, TRAMO/SEATS RSA0, quarterly.
  const std::vector<double> gas{
      160.1, 129.7, 84.8, 120.1, 160.1, 124.9, 84.8, 116.9,
      169.7, 140.9, 89.7, 123.3, 187.3, 144.1, 92.9, 120.1,
      176.1, 147.3, 89.7, 123.3, 185.7, 155.3, 99.3, 131.3,
      200.1, 161.7, 102.5, 136.1, 204.9, 176.1, 112.1, 140.9,
      227.3, 195.3, 115.3, 142.5, 244.9, 214.5, 118.5, 153.7,
      244.9, 216.1, 188.9, 142.5, 301.0, 196.9, 136.1, 267.3,
      317.0, 230.5, 152.1, 336.2, 371.4, 240.1, 158.5, 355.4,
      449.9, 286.6, 179.3, 403.4, 491.5, 321.8, 177.7, 409.8,
      593.9, 329.8, 176.1, 483.5, 584.3, 395.4, 187.3, 485.1,
      669.2, 421.0, 216.1, 509.1, 827.7, 467.5, 209.7, 542.7,
      840.5, 414.6, 217.7, 670.8, 848.5, 437.0, 209.7, 701.2,
      925.3, 443.4, 214.5, 683.6, 917.3, 515.5, 224.1, 694.8,
      989.4, 477.1, 233.7, 730.0, 1087.0, 534.7, 281.8, 787.6,
      1163.9, 613.1, 347.4, 782.8};
  for (int horizon : {0, -2}) {
    const auto fit = kalos::run_tramo_seats_rsa0_at_frequency(gas, 1960, 1, 0, horizon, 4);
    const auto& extraction = fit.decomposition.extraction;
    // The full sample estimate is outside the 0.95 boundary. SEATS clips
    // it without replacing the airline model or changing the TRAMO record.
    assert(fit.preprocessing.model.theta.at(0) < -0.99);
    assert(extraction.effective_model && extraction.parameters_cut_off);
    assert(!extraction.model_changed && !extraction.model_approximated && !extraction.noisy_model_used);
    const auto& m = *extraction.effective_model;
    assert(m.period == 4 && m.theta == std::vector<double>{-0.95});
    assert(m.btheta == fit.preprocessing.model.btheta);
    assert(m.innovation_variance == fit.preprocessing.model.innovation_variance);
    const auto& d = extraction.wk_diagnostics;
    check(d.seasonal_variance, 105, 0.2364192458159217, 0.2086166633321297,
          0.03657622662478182, 0.447178592129434);
    check(d.irregular_variance, 108, 0.014017036591148143, 0.014426444882517224,
          0.0024145167679364824, 0.8653552610657949);
    check(d.cross_correlation, 105, 0.3591179198250484, 0.33754164594328717,
          0.1125101312356992, 0.847920936944524);
  }

  using namespace kalos::detail::seats_wk::diagnostic_detail;
  // Filter direction matters for asymmetric polynomials.
  assert(stationary({2, 3, 5, 9}, {1, -2}) == Values({0, 0, 0}));
  assert(stationary({1}, {1, -1}).empty());
  assert(kalos::seats_wk_test{}.status == "unavailable");
  assert(test(12, 0, 0, 0).status == "numerical_failure");
  const auto zero = test(12, std::nan(""), 0.2, 0.01, true);
  assert(zero.status == "available" && zero.p_value == 0);
  assert(test(12, std::nan(""), 0.2, 0.01).status == "numerical_failure");
}
