// Item 24-C.1: replay the 36-case seats-wk-extraction corpus through
// kalos::seats_extract_wk. Zero innovation variance selects estimation. The Burman
// reference doubles are bit-exact and Kalman payloads use a 1e-8 tolerance.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "jvm_seats_wk_extraction.h"
#include "kalos/seats_extract_wk.hpp"
#include "kalos/detail/hostlineage.hpp"
#include "tramo_seats_model_replay.h"

namespace {

std::size_t g_checks = 0;
std::size_t g_failures = 0;
std::vector<std::string> g_problems;
bool g_verbose = false;

void fail(const std::string& id, const std::string& what) {
  ++g_failures;
  g_problems.push_back(id + ": " + what);
}

void check_spectrum_cos() {
  constexpr double pi = 0x1.921fb54442d18p+1;
  std::uint64_t signature = 0xcbf29ce484222325ULL;
  std::size_t count = 0;
  const auto bits = [](double value) {
    std::uint64_t word;
    std::memcpy(&word, &value, sizeof word);
    return word;
  };
  const auto sample = [&](double x) {
    signature = (signature ^ bits(kalos::detail::hotspot_spectrum_cos(x))) * 0x100000001b3ULL;
    ++count;
  };
  for (int k = -320; k <= 320; ++k) {
    for (const double step : {static_cast<double>(k), k + 0.5}) {
      const double x = step * pi / 32.0;
      sample(std::nextafter(x, -std::numeric_limits<double>::infinity()));
      sample(x);
      sample(std::nextafter(x, std::numeric_limits<double>::infinity()));
    }
  }
  std::uint64_t state = 21900;
  for (int i = 0; i < 32768; ++i) {
    state = state * 6364136223846793005ULL + 1442695040888963407ULL;
    sample(static_cast<double>(state >> 11) * 0x1p-53 * (2.0 * pi) - pi);
  }
  std::ifstream ref(KALOS_SPECTRUM_COS);
  std::string key;
  std::size_t inputs;
  std::uint64_t expected;
  if (!(ref >> key >> inputs >> std::hex >> expected) || key != "sample" ||
      inputs != count || expected != signature) fail("spectrum cosine", "JVM sample fingerprint");
  for (int i = 0; i < 3; ++i) {
    std::uint64_t input;
    if (!(ref >> key >> input >> expected) || key != "frequency") {
      fail("spectrum cosine", "missing optimizer frequency");
      break;
    }
    double x;
    std::memcpy(&x, &input, sizeof x);
    if (bits(kalos::detail::hotspot_spectrum_cos(x)) != expected) fail("spectrum cosine", "optimizer frequency");
  }
}

std::vector<double> parse_values(const char* s) {
  std::vector<double> v;
  std::string line(s);
  std::size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && line[i] == ' ') ++i;
    if (i >= line.size()) break;
    char* end = nullptr;
    v.push_back(std::strtod(line.c_str() + i, &end));
    if (end == line.c_str() + i) break;
    i = static_cast<std::size_t>(end - line.c_str());
  }
  return v;
}

std::size_t component_rows = 0, component_values = 0;

void check_components(const golden_swk::Case& c, const std::string& stage,
                      const std::vector<kalos::seats_component_series>& rows, bool kalman) {
  constexpr std::array<const char*, 6> types = {
      "Series", "Trend", "Seasonal", "SeasonallyAdjusted", "Irregular", "CalendarEffect"};
  constexpr std::array<const char*, 6> kinds = {
      "Value", "Stdev", "Forecast", "StdevForecast", "Backcast", "StdevBackcast"};
  std::size_t index = 0;
  for (std::size_t j = 0; j < c.nfacts; ++j) {
    const std::string line(c.facts[j]);
    if (line.compare(0, stage.size() + 1, stage + " ") != 0) continue;
    if (index == rows.size()) {
      fail(c.id, stage + " missing component row");
      return;
    }
    const auto& row = rows[index++];
    std::istringstream in(line);
    std::string token, type, kind;
    std::size_t length;
    std::int64_t year;
    int position;
    if (!(in >> token >> type >> kind >> token >> length >> token >> year >> position >> token)
        || token != "vals"
        || type != types.at(static_cast<std::size_t>(row.component))
        || kind != kinds.at(static_cast<std::size_t>(row.information))
        || row.start_year != year || row.start_month != position * (12 / c.freq) + 1
        || row.values.size() != length) {
      fail(c.id, stage + " component key, domain or length differs: " + type + " " + kind);
      return;
    }
    std::string payload;
    std::getline(in, payload);
    const auto expected = parse_values(payload.c_str());
    if (expected.size() != length ||
        (kalman ? !std::equal(expected.begin(), expected.end(), row.values.begin(),
                             [](double a, double b) { return std::abs(a - b) < 1e-8; })
                : length && std::memcmp(expected.data(), row.values.data(), length * sizeof(double)))) {
      fail(c.id, stage + " component values differ: " + type + " " + kind);
      return;
    }
    ++component_rows;
    component_values += length;
  }
  if (index != rows.size()) fail(c.id, stage + " has unexpected component rows");
}

void check_effective_model(const std::vector<double>& series) {
  kalos::tramo_seats_model_request req;
  req.series = series;
  req.innovation_variance = 1.;
  req.d = req.bd = 1;
  req.theta = {-0.99};
  req.btheta = {0.8};
  // The initial cutoff survives a retry that needs no further validation.
  const auto retry = kalos::seats_extract_wk(req);
  ++g_checks;
  if (!retry.effective_model || !retry.parameters_cut_off || !retry.model_approximated ||
      retry.noisy_model_used || !retry.model_changed ||
      retry.effective_model->theta != std::vector<double>{-0.95} ||
      retry.effective_model->btheta != std::vector<double>{-0.1})
    fail("validation then approximation", "missing cutoff or replacement");

  req.mode = kalos::seats_approx_mode::noisy;
  req.phi = {-0.4};
  req.theta = {-0.9};
  const auto noisy = kalos::seats_extract_wk(req);
  ++g_checks;
  if (!noisy.effective_model || noisy.parameters_cut_off || noisy.model_approximated ||
      !noisy.noisy_model_used || !noisy.model_changed ||
      !(noisy.effective_model->noise_variance > 0) ||
      noisy.effective_model->noise_variance != -kalos::validate_tramo_seats_model(req).variance_floor)
    fail("noisy aggregate", "expected the variance added to the validated SARIMA");

  // Seasonal AR becomes seasonal MA on refitting. The new seasonal MA
  // needs validation, so neither the original nor the refit alone suffices.
  req.mode = kalos::seats_approx_mode::legacy;
  req.mean_correction = false;
  req.phi = {-0.8, 0.1};
  req.bphi = {-0.6};
  req.theta.clear();
  req.btheta.clear();
  const auto refit = kalos::seats_extract_wk(req);
  ++g_checks;
  if (!refit.effective_model || !refit.model_approximated || !refit.parameters_cut_off ||
      refit.noisy_model_used || !refit.model_changed ||
      refit.effective_model->orders() != std::array<int, 6>{2, 1, 0, 0, 1, 1} ||
      refit.effective_model->btheta != std::vector<double>{-0.95} ||
      refit.effective_model->innovation_variance == req.innovation_variance) {
    fail("refitted SEATS model", "missing validated parameters or re-estimated variance");
    return;
  }
  const auto& m = *refit.effective_model;
  req.mode = kalos::seats_approx_mode::none;
  req.phi = m.phi;
  req.bphi = m.bphi;
  req.btheta = m.btheta;
  req.innovation_variance = m.innovation_variance;
  ++g_checks;
  if (kalos::seats_extract_wk(req).facts() != refit.facts())
    fail("refitted SEATS model", "reported model does not reproduce the extraction");
}

void check_variance_estimation(const std::vector<double>& series) {
  using Request = kalos::tramo_seats_model_request;
  const auto compare = [](const char* id, Request model, double variance) {
    ++g_checks;
    const auto automatic = kalos::seats_extract_wk(model);
    model.innovation_variance = variance;
    const auto specified = kalos::seats_extract_wk(model);
    if (automatic.fact("status") != "ok" || automatic.facts() != specified.facts())
      fail(id, "estimated scale differs from the JD+ innovation variance");
  };
  const auto reject = [](Request model, const char* message) {
    ++g_checks;
    try {
      kalos::seats_extract_wk(model);
    } catch (const std::invalid_argument& e) {
      if (std::strstr(e.what(), message)) return;
      fail("invalid variance", e.what());
      return;
    }
    fail("invalid variance", std::string("expected refusal for ") + message);
  };

  // SeatsWkExtractionProbe with src E, n 96, var 0. The model var row
  // is recorded before clipping, dropping zero terms or trying a replacement.
  Request airline;
  airline.series = series;
  airline.d = airline.bd = 1;
  airline.theta = {-0.45};
  airline.btheta = {-0.35};
  compare("airline with mean", airline, 51.136886145078100);
  auto model = airline;
  model.mean_correction = false;
  compare("airline without mean", model, 51.204728683391600);
  model.phi = {-0.34};
  model.bphi = {0.1};
  compare("mixed AR and MA", model, 61.010879560578190);
  model.phi.clear();
  model.bphi = {-0.1, 0.13};
  compare("second-order seasonal AR", model, 52.501050928540750);
  model = airline;
  model.btheta = {-0.35, -0.15};
  compare("second-order seasonal MA", model, 74.874918992048790);
  model = airline;
  model.theta = {-0.99};
  compare("before clipping", model, 38.757800678465365);
  model.theta = {0};
  compare("before removing a zero coefficient", model, 72.082969705547000);
  model = airline;
  model.btheta = {0.8};
  compare("airline approximation", model, 143.82317990573063);
  model = airline;
  model.log = true;
  compare("log airline", model, 0.014082305813621347);
  model.frequency = model.period = 4;
  model.components_method = kalos::seats_components_method::kalman_smoother;
  compare("quarterly log Kalman", model, 0.024665442382255850);
  model.series[0] = 0;
  reject(model, "positive log inputs");
  model.series = series;
  model.log = false;
  model.series.resize(12);
  compare("quarterly minimum", model, 50.224915669842030);
  model.d = model.bd = 2;
  reject(model, "positive residual degrees of freedom");
  model.theta.push_back(-0.2);
  reject(model, "positive residual degrees of freedom");
  model.bd = 3;
  reject(model, "differencing must leave observations");
  model.bd = std::numeric_limits<int>::max();
  reject(model, "differencing must leave observations");
  model.series.resize(11);
  reject(model, "three years");

  model = airline;
  model.series.resize(35);
  reject(model, "three years");
  // Both extractors must validate the observations even when a supplied
  // scale bypasses the likelihood calculation.
  for (auto method : {kalos::seats_components_method::burman,
                      kalos::seats_components_method::kalman_smoother}) {
    for (double variance : {0., 1.}) {
      model = airline;
      model.components_method = method;
      model.innovation_variance = variance;
      for (double x : {std::numeric_limits<double>::quiet_NaN(),
                       std::numeric_limits<double>::infinity(),
                       -std::numeric_limits<double>::infinity()}) {
        model.series[12] = x;
        reject(model, "finite observations");
      }
      model.log = true;
      for (double x : {0., -1.}) {
        model.series[12] = x;
        reject(model, "positive log inputs");
      }
    }
  }
  model = airline;
  model.innovation_variance = 1;
  model.series.clear();
  reject(model, "empty series");
  model = Request{};
  model.series = series;
  model.phi = {-1.05};
  reject(model, "valid likelihood");
  model = airline;
  model.innovation_variance = -1;
  reject(model, "finite and nonnegative");
  model.innovation_variance = std::numeric_limits<double>::infinity();
  reject(model, "finite and nonnegative");

  // Zero SSQ is a valid result of profiling. Do not retry estimation or
  // invent a positive scale for the variance tests.
  model = airline;
  model.series.assign(96, 75.);
  const auto exact = kalos::seats_extract_wk(model);
  ++g_checks;
  if (exact.fact("status") != "ok" || exact.wk_diagnostics.seasonal_variance.status != "unavailable")
    fail("exact fit", "expected a decomposition with unavailable variance diagnostics");
  bool checked = false;
  for (const auto& row : exact.initial_components()) {
    if (row.information != kalos::seats_information::stdev_forecast || row.values.empty()) continue;
    checked = true;
    for (double v : row.values)
      if (v != 0.) fail("exact fit", "nonzero forecast standard error");
  }
  if (!checked) fail("exact fit", "missing forecast standard errors");
}

}  // namespace

int main(int argc, char** argv) {
  check_spectrum_cos();
  g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
  std::size_t n = 0;
  const golden_swk::Case* cs = golden_swk::table(n);
  for (std::size_t i = 0; i < n; ++i) {
    const golden_swk::Case& c = cs[i];
    kalos::tramo_seats_model_request req;
    std::string err;
    const golden_tsm::Case proxy{c.id,  "",  "", 0, 0, c.nreq, c.req,
                                 0,     nullptr, 0, nullptr};
    if (!replay_tsm::parse_request(proxy, req, err)) {
      fail(c.id, "request parse: " + err);
      continue;
    }
    ++g_checks;
    if (static_cast<int>(req.frequency) != c.freq) {
      fail(c.id, "golden freq disagrees with the req spec echo");
      continue;
    }
    // The 24-C knobs tail (forecastCount backcastCount method bias) is not
    // part of the 24-A echo grammar; read it from the captured knobs line.
    for (std::size_t j = 0; j < c.nreq; ++j) {
      const std::string ln = c.req[j];
      if (ln.compare(0, 10, "req knobs ") != 0) continue;
      const std::vector<std::string> t = replay_tsm::tokens(ln);
      if (t.size() != 12) {
        fail(c.id, "bad knobs tail");
        break;
      }
      req.forecast_count = std::atoi(t[8].c_str());
      req.backcast_count = std::atoi(t[9].c_str());
      req.components_method = t[10] == "Burman"
                                  ? kalos::seats_components_method::burman
                                  : kalos::seats_components_method::kalman_smoother;
      req.bias = t[11] == "Legacy" ? kalos::seats_bias_correction::legacy
                                   : kalos::seats_bias_correction::none;
    }
    req.series = parse_values(c.values);
    if (std::strcmp(c.id, "x_srcE") == 0) {
      check_variance_estimation(req.series);
      check_effective_model(req.series);
    }
    {
      const std::vector<std::string> st = replay_tsm::tokens(c.start);
      if (st.size() != 2) {
        fail(c.id, "bad start");
        continue;
      }
      req.start_year = std::atoi(st[0].c_str());
      req.start_month = std::atoi(st[1].c_str());
    }

    if (*c.reason != '\0') {
      std::string msg = "NO THROW";
      bool invalid = false;
      try {
        kalos::seats_extract_wk(req);
      } catch (const std::invalid_argument& e) {
        invalid = true;
        msg = e.what();
      } catch (const std::exception& e) {
        msg = std::string("wrong type: ") + e.what();
      }
      ++g_checks;
      if (!invalid || msg != c.reason) fail(c.id, "refusal: got [" + msg + "]");
      continue;
    }

    kalos::seats_extract_wk_result result;
    try {
      result = kalos::seats_extract_wk(req);
    } catch (const std::invalid_argument& e) {
      fail(c.id, std::string("unexpected refusal: ") + e.what());
      continue;
    } catch (const std::exception& e) {
      fail(c.id, std::string("escaped exception: ") + e.what());
      continue;
    }
    const auto& got = result.facts();
    // Effective-horizon echo (2026-11-29): on a completed extraction it equals
    // the JVM-pinned dom row counts; whenever no extraction ran (the mirrored
    // error status rows) it stays 0/0 - the echo states what ran, never what
    // was requested.
    if (result.fact("status") == "ok") {
      ++g_checks;
      if (!result.effective_model || result.effective_model->period != c.freq ||
          result.effective_model->log != req.log ||
          result.effective_model->mean_correction != req.mean_correction ||
          result.effective_model->noise_variance != 0 ||
          result.model_changed != result.model_approximated || result.noisy_model_used)
        fail(c.id, "wrong effective model or flags");
      if (result.effective_model && !result.model_approximated) {
        const auto validated = kalos::validate_tramo_seats_model(req);
        const auto& m = *result.effective_model;
        if (result.parameters_cut_off != validated.parameters_cut_off ||
            m.phi != validated.phi || m.bphi != validated.bphi ||
            m.theta != validated.theta || m.btheta != validated.btheta ||
            m.orders() != std::array<int, 6>{validated.orders_p, validated.orders_d,
                validated.orders_q, validated.orders_bp, validated.orders_bd, validated.orders_bq})
          fail(c.id, "extraction model differs from validated model");
      }
      const auto dom_count = [&result](const char* key) -> int {
        std::istringstream rest(result.fact(key));  // "n <count> start <year> <pos>"
        std::string label;
        int count = -1;
        return (rest >> label >> count && label == "n") ? count : -1;
      };
      const int nf = dom_count("dom forecast"), nb = dom_count("dom backcast");
      ++g_checks;
      if (nf < 0 || nb < 0 || nf != result.effective_forecast || nb != result.effective_backcast)
        fail(c.id, "effective horizon echo differs from the pinned dom rows");
    } else {
      ++g_checks;
      if (result.effective_backcast != 0 || result.effective_forecast != 0)
        fail(c.id, "nonzero effective horizon without an extraction");
      if (result.effective_model || result.parameters_cut_off || result.model_changed ||
          result.model_approximated || result.noisy_model_used)
        fail(c.id, "effective model without a successful extraction");
    }
    const bool kalman = req.components_method == kalos::seats_components_method::kalman_smoother;
    check_components(c, "init", result.initial_components(), kalman);
    check_components(c, "final", result.final_components(), kalman);
    if (c.freq == 4) {
      auto misaligned = req;
      misaligned.start_month = 2;
      ++g_checks;
      try {
        kalos::seats_extract_wk(misaligned);
        fail(c.id, "accepted a quarterly series starting in February");
      } catch (const std::invalid_argument& e) {
        if (std::string(e.what()) != "start_month must identify the first month of a period")
          fail(c.id, "unexpected quarterly start refusal");
      }
    }
    if (std::string(c.id) == "x_airline") {
      for (const auto& boundary : golden_swk::kAirlineBoundaries) {
        auto trial = req;
        trial.theta.clear();
        if (boundary.theta != 0.0) trial.theta.push_back(boundary.theta);
        trial.btheta = {0.8};
        const auto retried = kalos::seats_extract_wk(trial);
        trial.btheta = {boundary.btheta};
        trial.mode = kalos::seats_approx_mode::none;
        const auto replacement = kalos::seats_extract_wk(trial);
        ++g_checks;
        if (retried.fact("status") != "ok" || retried.facts() != replacement.facts())
          fail(c.id, "airline retry differs from the JVM replacement model");
        bool endpoints_match = false;
        for (const auto& row : retried.final_components()) {
          if (row.component == kalos::seats_component::seasonally_adjusted &&
              row.information == kalos::seats_information::value && row.values.size() == 96)
            endpoints_match = row.values.front() == boundary.first && row.values.back() == boundary.last;
        }
        ++g_checks;
        if (!endpoints_match) fail(c.id, "airline threshold adjusted endpoints differ from JVM");
      }
    }
    if (std::string(c.id) == "x_bc1") {
      // An actual January start and a one-month backcast straddle year zero.
      req.start_year = 0;
      req.start_month = 1;
      req.backcast_count = 1;
      for (int huge : {std::numeric_limits<int>::min(), std::numeric_limits<int>::max()}) {
        auto oversized = req;
        oversized.forecast_count = huge;
        bool refused = false;
        try { (void)kalos::seats_extract_wk(oversized); }
        catch (const std::invalid_argument& error) {
          refused = std::string(error.what()).find("monthly index range") != std::string::npos;
        }
        if (!refused) fail(c.id, "oversized annual/combined horizon accepted");
      }
      const auto shifted = kalos::seats_extract_wk(req);
      if (shifted.fact("dom backcast") != "n 1 start -1 11")
        fail(c.id, "backcast domain before year zero");
      for (const auto& row : shifted.final_components()) {
        if (row.information == kalos::seats_information::backcast &&
            (row.start_year != -1 || row.start_month != 12))
          fail(c.id, "backcast component before year zero");
      }
    }
    if (got.size() != c.nfacts) {
      fail(c.id, "fact count: got " + std::to_string(got.size()) + ", want " +
                     std::to_string(c.nfacts));
    }
    std::size_t bad = 0;
    const std::size_t m = got.size() < c.nfacts ? got.size() : c.nfacts;
    for (std::size_t j = 0; j < m; ++j) {
      ++g_checks;
      if (replay_tsm::matches_extraction(got[j], c.facts[j], kalman)) continue;
      ++bad;
      if (bad <= 3) {
        std::string w = "fact[" + std::to_string(j) + "]";
        if (got[j].substr(0, 40) != std::string(c.facts[j]).substr(0, 40)) {
          w += " got [" + got[j].substr(0, 60) + "]";
          w += " want [" + std::string(c.facts[j]).substr(0, 60) + "]";
        } else {
          // Same prefix: locate the first differing value cheaply.
          std::size_t k = 0;
          while (k < got[j].size() && k < std::string(c.facts[j]).size() &&
                 got[j][k] == c.facts[j][k])
            ++k;
          w += " differs at char " + std::to_string(k) + " got [" +
               got[j].substr(k, 40) + "] want [" +
               std::string(c.facts[j]).substr(k, 40) + "]";
        }
        fail(c.id, w);
      }
    }
    g_checks += (c.nfacts > m ? c.nfacts - m : 0);
    if (bad > 3) fail(c.id, "... " + std::to_string(bad) + " differing lines");
    if (g_verbose)
      std::printf("%-16s %zu facts %s\n", c.id, got.size(),
                  bad == 0 && got.size() == c.nfacts ? "ok" : "FAILED");
  }
  std::printf("test_seats_extract_wk: %zu checks, %zu failures, %zu cases\n",
              g_checks, g_failures, n);
  std::printf("structured components: %zu JVM rows, %zu binary64 values\n",
              component_rows, component_values);
  for (std::size_t i = 0; i < g_problems.size() && i < 40; ++i)
    std::printf("  %s\n", g_problems[i].c_str());
  return g_failures == 0 ? 0 : 1;
}
