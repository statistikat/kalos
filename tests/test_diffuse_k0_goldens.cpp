// Item-30 option (ii) adoption: k = 0 byte-identity golden pins (acceptance
// object per docs/item30-k0-routing-probe-2026-11-28.md S7 — maintainer
// adoption ruling of 2026-11-28). This test replays the frozen oracle panel
// validation/evidence/native/k0-structural-goldens/k0-goldens-x86_64.txt,
// captured at HEAD 64c5804 (before the structural k = 0 steps shipped) with
// drivers/m16-item30-goldens.cpp. The panels pin the same decisions. The
// differenced controls, former SLICOT initializer cases and three small
// Windows QR replays allow numeric roundoff. R-configured BLAS/LAPACK
// replays use the same numerical budgets against the OpenBLAS goldens and
// keep the discrete checks. Coverage includes both frozen
// k = 0 shapes and the S7 coverage row's
// gapped / mean != 0 / near-boundary-root arms, the zero-horizon arm, the
// canonical k = 0 refusal arms, and the thirteen non-k0 controls of the
// item-29 corpus (the D4-armed flagship, gapped, near-unit-root, period-4
// and differenced small shapes) that must stay byte-unchanged by the
// fail-closed witness. Panel lines are the dossier S7 dump protocol
// (m15-item30-route_probe.cpp dump) at %.17g. The corpus inputs are read
// from the frozen item-29 corpus; nothing here re-mints a series.
#include "kalos/detail/lapack.hpp"
#include "kalos/diffuse_state_space.hpp"
#include "kalos/state_space.hpp"
#include "native_replay_platform.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#ifndef KALOS_K0_GOLDEN_DIR
#error "KALOS_K0_GOLDEN_DIR must name the frozen oracle panel"
#endif
#ifndef KALOS_K0_CORPUS
#error "KALOS_K0_CORPUS must name the frozen item-29 corpus directory"
#endif

namespace {

using namespace kalos;

struct Case {
    std::string id;
    int freq, d, seasonal_d;
    std::vector<double> ar, ma, sar, sma;
    std::vector<double> values;
    std::vector<std::uint8_t> missing;
};

std::vector<double> split_list(const std::string& text, char sep = ';') {
    std::vector<double> out;
    std::stringstream in(text);
    std::string item;
    while (std::getline(in, item, sep)) if (!item.empty()) out.push_back(std::stod(item));
    return out;
}

std::vector<std::string> split_fields(const std::string& line, char sep) {
    std::vector<std::string> out;
    std::stringstream in(line);
    std::string item;
    while (std::getline(in, item, sep)) out.push_back(item);
    return out;
}

void load_series(const std::string& path, std::vector<double>& values,
                 std::vector<std::uint8_t>& missing) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("corpus series not found: " + path);
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        auto fields = split_fields(line, ',');
        if (fields.empty() || fields[0].empty() || fields[0] == "NA") {
            values.push_back(0);
            missing.push_back(1);
            continue;
        }
        values.push_back(std::stod(fields[0]));
        missing.push_back(fields.size() > 1 && fields[1] == "1" ? 1 : 0);
    }
}

Case load_case(const std::string& corpus_dir, const std::string& want) {
    std::ifstream cases(corpus_dir + "/cases.csv");
    if (!cases) throw std::runtime_error("corpus cases.csv not found");
    std::string line;
    std::getline(cases, line);
    while (std::getline(cases, line)) {
        if (line.empty()) continue;
        auto f = split_fields(line, ',');
        if (f.size() < 11 || f[0] != want) continue;
        Case c;
        c.id = f[0];
        c.freq = std::stoi(f[1]);
        c.d = std::stoi(f[2]);
        c.seasonal_d = std::stoi(f[3]);
        c.ar = split_list(f[4], ':');
        c.ma = split_list(f[5], ':');
        c.sar = split_list(f[6], ':');
        c.sma = split_list(f[7], ':');
        load_series(corpus_dir + "/" + f[8], c.values, c.missing);
        for (const auto index : split_list(f[10])) {
            const auto i = static_cast<std::size_t>(index) - 1;
            if (i < c.missing.size()) c.missing[i] = 1;
        }
        return c;
    }
    throw std::runtime_error("case not found: " + want);
}

// ---- panel capture ----
void line(std::string& sink, const char* format, ...) {
    char buffer[4096];
    va_list arguments;
    va_start(arguments, format);
    const int written = std::vsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);
    if (written < 0 || static_cast<std::size_t>(written) >= sizeof(buffer))
        throw std::runtime_error("golden line exceeds the capture buffer");
    sink.append(buffer, static_cast<std::size_t>(written));
    sink.push_back('\n');
}

void dump_likelihood(std::string& sink, const DiffuseLikelihood& l) {
    line(sink, "STATUS likelihood=%s profile=%s", l.likelihood_status.c_str(), l.profile_status.c_str());
    line(sink, "COUNTS observed=%zu diffuse=%zu finite=%zu initrank=%zu remain=%zu lastdiff=%zu",
         l.observed_count, l.diffuse_count, l.finite_count, l.initial_diffuse_rank,
         l.remaining_diffuse_rank, l.last_diffuse_index);
    line(sink, "SUM ssq %.17g", l.sum_squared_standardized);
    line(sink, "SUM logfinite %.17g", l.sum_log_finite_variances);
    line(sink, "SUM logdiffuse %.17g", l.sum_log_diffuse_variances);
    line(sink, "SUM fixed_ll %.17g", l.fixed_log_likelihood);
    line(sink, "SUM profiled_variance %.17g", l.profiled_variance);
    line(sink, "SUM profiled_ll %.17g", l.profiled_log_likelihood);
    const auto& n = l.numerics;
    line(sink, "NUMERICS rankchecks=%zu exactcert=%d zerocount=%zu pivotcount=%zu stable=%d rebuilds=%zu sqr=%d compressions=%zu clipped=%zu routes=%zu route=%zu poststeps=%zu postrebuilds=%zu",
         n.propagation_rank_checks, n.exact_history_certification ? 1 : 0,
         n.exact_history_zero_count, n.exact_history_pivot_count,
         n.stable_history_propagation ? 1 : 0, n.history_reconstructions,
         n.square_root_finite_covariance ? 1 : 0, n.finite_factor_compressions,
         n.finite_factor_clipped_eigenvalues, n.history_frame_rebuilds,
         n.post_pivot_route, n.post_pivot_certified_steps, n.post_pivot_rebuilds);
    line(sink, "RES projection=%.17g historynorm=%.17g factorinit=%.17g postres=%.17g postrebuildres=%.17g",
         n.maximum_projection_residual, n.maximum_history_normalization_residual,
         n.finite_factor_initialization_residual, n.post_pivot_certificate_residual,
         n.post_pivot_rebuild_residual);
    {
        // The capture protocol emits UKIND as one line: "UKIND" then a
        // space-prefixed token per step, then the newline.
        sink += "UKIND";
        char token[16];
        for (const auto kind : l.update_kind) {
            const int written = std::snprintf(token, sizeof(token), " %d", kind);
            if (written < 0) throw std::runtime_error("UKIND token failed");
            sink.append(token, static_cast<std::size_t>(written));
        }
        sink.push_back('\n');
    }
    for (std::size_t t = 0; t < l.predictions.size(); ++t) line(sink, "PRED %.17g", l.predictions[t]);
    for (std::size_t t = 0; t < l.finite_variances.size(); ++t) line(sink, "FVAR %.17g", l.finite_variances[t]);
    for (std::size_t t = 0; t < l.innovations.values.size(); ++t) line(sink, "INNO %.17g", l.innovations.values[t]);
    for (std::size_t t = 0; t < l.standardized_innovations.values.size(); ++t) line(sink, "STDI %.17g", l.standardized_innovations.values[t]);
    for (const auto v : l.final_state) line(sink, "FSTATE %.17g", v);
    const auto emit_matrix = [&sink](const char* tag, const DenseMatrix& p) {
        for (const auto v : p.values()) line(sink, "%s %.17g", tag, v);
    };
    emit_matrix("INITCOV", l.initial_finite_covariance);
    emit_matrix("INITDIFF", l.initial_diffuse_covariance);
    emit_matrix("FINALCOV", l.final_finite_covariance);
    emit_matrix("FINALDIFF", l.final_diffuse_covariance);
}

std::string run_case_lines(const Case& c, double mean) {
    std::string sink;
    line(sink, "CFG freq=%d d=%d D=%d mean=%.17g n=%zu", c.freq, c.d, c.seasonal_d,
         mean, c.values.size());
    try {
        const MaskedSeries series{c.values, c.missing};
        const auto lik = sarima_innovations(series, c.ar, c.ma, c.sar, c.sma,
                                            c.freq, c.d, c.seasonal_d, mean);
        dump_likelihood(sink, lik.likelihood);
    } catch (const std::exception& error) {
        line(sink, "THROW %s", error.what());
    }
    return sink;
}

std::string run_zero_horizon_lines(const Case& c) {
    std::string sink;
    line(sink, "CFG freq=%d d=%d D=%d mean=0 n=0", c.freq, c.d, c.seasonal_d);
    const MaskedSeries series{{}, {}};
    const auto lik = sarima_innovations(series, c.ar, c.ma, c.sar, c.sma,
                                        c.freq, c.d, c.seasonal_d);
    dump_likelihood(sink, lik.likelihood);
    return sink;
}

std::string run_refusal_lines(const std::vector<double>& ar, const std::vector<double>& ma,
                              const std::vector<double>& sar, const std::vector<double>& sma,
                              int freq, int d, int seasonal_d, double mean,
                              const Case& series_case) {
    std::string sink;
    line(sink, "CFG freq=%d d=%d D=%d mean=%.17g n=%zu", freq, d, seasonal_d, mean,
         series_case.values.size());
    try {
        const MaskedSeries series{series_case.values, series_case.missing};
        const auto lik = sarima_innovations(series, ar, ma, sar, sma, freq, d, seasonal_d, mean);
        line(sink, "NO-THROW observed=%zu", lik.likelihood.observed_count);
    } catch (const std::exception& error) {
        line(sink, "THROW %s", error.what());
    }
    return sink;
}

std::vector<std::string> read_lines(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("panel not found: " + path);
    std::vector<std::string> lines;
    std::string text;
    while (std::getline(in, text)) lines.push_back(text);
    return lines;
}

std::size_t find_arm_start(const std::vector<std::string>& lines, const std::string& id,
                           std::size_t from) {
    const std::string header = "ARM " + id;
    for (std::size_t i = from; i < lines.size(); ++i)
        if (lines[i] == header) return i;
    throw std::runtime_error("arm missing from the frozen panel: " + id);
}

// The expected payload of one arm: everything from the CFG line up to (not
// including) the next ARM header or end of file.
std::vector<std::string> arm_expected(const std::vector<std::string>& panel, std::size_t start) {
    std::vector<std::string> block;
    for (std::size_t i = start + 1; i < panel.size() && panel[i].rfind("ARM ", 0) != 0; ++i)
        block.push_back(panel[i]);
    return block;
}

std::vector<std::string> split_payload(const std::string& produced) {
    std::vector<std::string> lines;
    std::istringstream in(produced);
    std::string text;
    while (std::getline(in, text)) lines.push_back(text);
    return lines;
}

std::size_t mismatches = 0;
std::size_t compared_lines = 0;

bool close_number(const std::string& expected, const std::string& actual, double tolerance) {
    if (expected == actual) return true;
    char *expected_end, *actual_end;
    const double want = std::strtod(expected.c_str(), &expected_end);
    const double got = std::strtod(actual.c_str(), &actual_end);
    return expected_end != expected.c_str() && *expected_end == '\0' &&
           actual_end != actual.c_str() && *actual_end == '\0' &&
           std::isfinite(want) && std::isfinite(got) &&
           std::abs(got - want) <= tolerance * std::max(1.0, std::abs(want));
}

bool same_numeric_line(const std::string& id, const std::string& expected, const std::string& actual,
                       double tolerance, bool r_provider) {
    const auto want = split_fields(expected, ' ');
    const auto got = split_fields(actual, ' ');
    if (want.empty() || want.size() != got.size() || want[0] != got[0]) return false;
    const auto& tag = want[0];
    // The slow-seasonal covariance has one eigenvalue at roundoff scale.
    // Its sign can change whether it is clipped. Keep the other counters exact.
    if (tag == "NUMERICS" && id == "slow-seasonal") {
        auto alternate = expected;
        const auto clipped = alternate.find(" clipped=0 ");
        if (clipped != std::string::npos) {
            return alternate.replace(clipped, std::strlen(" clipped=0 "), " clipped=1 ") == actual;
        }
        // The Mac OpenBLAS fixture clipped this eigenvalue. R's libraries
        // can instead return zero for the same eigenvalue.
        const auto clipped_once = alternate.find(" clipped=1 ");
        return r_provider && clipped_once != std::string::npos &&
               alternate.replace(clipped_once, std::strlen(" clipped=1 "), " clipped=0 ") == actual;
    }
    if (tag == "SUM")
        return want.size() == 3 && want[1] == got[1] && close_number(want[2], got[2], tolerance);
    if (tag == "RES") {
        for (std::size_t i = 1; i < want.size(); ++i) {
            const auto equals = want[i].find('=');
            if (equals == std::string::npos || got[i].find('=') != equals ||
                want[i].substr(0, equals) != got[i].substr(0, equals) ||
                !close_number(want[i].substr(equals + 1), got[i].substr(equals + 1), tolerance)) return false;
        }
        return true;
    }
    // This initializer has a seasonal root of 0.999. Only its initial
    // covariance needs the wider band measured against the old solver.
    if (id == "k0-nearboundary-seasonal" && tag == "INITCOV") tolerance = 1e-8;
    return want.size() == 2 &&
           (tag == "PRED" || tag == "FVAR" || tag == "INNO" || tag == "STDI" ||
            tag == "FSTATE" || tag == "INITCOV" || tag == "INITDIFF" ||
            tag == "FINALCOV" || tag == "FINALDIFF") && close_number(want[1], got[1], tolerance);
}

bool allow_qr_roundoff(const Case& c) {
    if (c.d != 0 || c.seasonal_d != 0) return true;
    if (native_replay::macos_arm64_qr) return false;
    const auto arma = stationary_arma(c.ar, c.ma, c.sar, c.sma, c.freq);
    return arma.state_space.transition.rows() >= 8; // former SLICOT size gate
}

void check_arm(const std::vector<std::string>& panel, const std::string& id,
               const std::string& produced, bool allow_roundoff = false) {
    const auto start = find_arm_start(panel, id, 0);
    const auto expected = arm_expected(panel, start);
    const auto actual = split_payload(produced);
    const bool r_provider = std::string_view(kalos::lapack::provider_name()) == "R-configured BLAS/LAPACK";
    double tolerance = (allow_roundoff || r_provider) ? 1e-9 : 0.0;
#ifdef _WIN32
    // UCRT64 can land on adjacent doubles in these small stationary fits.
    // Keep flags, counts and the update sequence exact.
    if (!r_provider && (id == "syn-stat-arma21" || id == "k0-arma21-mean" || id == "k0-nearboundary")) {
        tolerance = 1e-12;
    }
#endif
    if (expected.size() != actual.size()) {
        std::printf("ARM %s LINE-COUNT expected=%zu actual=%zu\n", id.c_str(),
                    expected.size(), actual.size());
        ++mismatches;
    }
    const auto count = std::min(expected.size(), actual.size());
    std::size_t first = static_cast<std::size_t>(-1);
    bool identical = true;
    for (std::size_t i = 0; i < count; ++i) {
        ++compared_lines;
        if (expected[i] == actual[i]) continue;
        identical = false;
        if (first == static_cast<std::size_t>(-1) &&
            !(tolerance > 0 && same_numeric_line(id, expected[i], actual[i], tolerance, r_provider))) {
            first = i;
        }
    }
    if (first != static_cast<std::size_t>(-1)) {
        ++mismatches;
        std::printf("ARM %s FIRST-DIFF at %zu\n  expected: %s\n  actual:   %s\n",
                    id.c_str(), first, expected[first].c_str(), actual[first].c_str());
    } else if (expected.size() == actual.size()) {
        std::printf("ARM %s %s (%zu lines)\n", id.c_str(),
                    identical ? "BYTE-IDENTICAL" : "WITHIN QR ROUNDOFF BUDGET", count);
    }
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string corpus = KALOS_K0_CORPUS;
    const char* file = native_replay::macos_arm64_qr ?
        "/k0-goldens-macos-arm64-qr.txt" : "/k0-goldens-x86_64.txt";
    const auto panel = read_lines(std::string(KALOS_K0_GOLDEN_DIR) + file);
    assert(!panel.empty());

    const char* case_ids[] = {"real-airline-noreg", "real-airline-x", "real-airline-gaps-x",
                              "real-airline-redundant-x", "real-airline-zerocol-x", "syn-airline12",
                              "syn-stat-arma21", "syn-stat-sarma11", "syn-airline4", "syn-mixed4",
                              "nearur-airline", "nearni-airline", "d2-arma12", "slow-seasonal",
                              "leadgap-airline-x"};
    for (const auto* id : case_ids) {
        const auto c = load_case(corpus, id);
        check_arm(panel, id, run_case_lines(c, 0.0), allow_qr_roundoff(c));
    }

    // Dossier S7 coverage-row arms assigned to this slice (captured with the
    // driver in this evidence directory; index lists below are reproduced
    // from drivers/m16-item30-goldens.cpp one-for-one).
    {
        auto c = load_case(corpus, "syn-stat-sarma11");
        for (const auto index : {18U, 42U, 43U, 101U, 200U}) c.missing[index] = 1;
        check_arm(panel, "k0-sarma11-gap", run_case_lines(c, 0.0), allow_qr_roundoff(c));
    }
    {
        const auto c = load_case(corpus, "syn-stat-arma21");
        check_arm(panel, "k0-arma21-mean", run_case_lines(c, 1.25));
    }
    {
        auto c = load_case(corpus, "syn-stat-arma21");
        c.ar = {0.999};
        c.ma = {-0.3};
        check_arm(panel, "k0-nearboundary", run_case_lines(c, 0.0));
    }
    {
        auto c = load_case(corpus, "syn-stat-sarma11");
        c.ar = {0.5};
        c.ma = {-0.3};
        c.sar = {0.999};
        c.sma = {-0.2};
        check_arm(panel, "k0-nearboundary-seasonal", run_case_lines(c, 0.0), allow_qr_roundoff(c));
    }
    {
        const auto c = load_case(corpus, "syn-stat-sarma11");
        check_arm(panel, "k0-zerohorizon", run_zero_horizon_lines(c), allow_qr_roundoff(c));
    }
    {
        const auto c = load_case(corpus, "syn-stat-arma21");
        check_arm(panel, "k0-refuse-period",
                  run_refusal_lines(c.ar, c.ma, c.sar, c.sma, 6, 0, 0, 0.0, c));
        check_arm(panel, "k0-refuse-dorder",
                  run_refusal_lines(c.ar, c.ma, c.sar, c.sma, 12, 3, 0, 0.0, c));
        check_arm(panel, "k0-refuse-dmean",
                  run_refusal_lines(c.ar, c.ma, c.sar, c.sma, 12, 1, 0, 0.5, c));
        check_arm(panel, "k0-refuse-nanmean",
                  run_refusal_lines(c.ar, c.ma, c.sar, c.sma, 12, 0, 0,
                                    std::numeric_limits<double>::quiet_NaN(), c));
    }

    std::printf("K0-GOLDENS arms=24 compared_lines=%zu mismatches=%zu\n",
                compared_lines, mismatches);
    assert(mismatches == 0);
    assert(compared_lines > 40000);
    return 0;
}
