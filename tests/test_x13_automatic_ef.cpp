// 21-I stage-3 prerequisite (M13-P5 on ATD-on fits): the y_ef route over the
// LANDED automatic calendar. The frozen JVM battery (validation/evidence/
// native/x13-automatic-ef-calendar/ef-calendar-x86_64.txt, doubled capture,
// JDK 21.0.11 bridge profile) publishes the published-forecasts standard
// errors y_forecast(i)^2 = Var[e_{n+i}] + x_{n+i}' V x_{n+i} (RegSarimaModel
// .internalForecasts, bytecode offsets 118-152: the design is the LANDED
// regression matrix over domain.extend(0, h), the response is regY(), the
// variance ssq/(eff - npar) on the model term with the UNSCALED final
// likelihood covariance on the regression form; the preadjusted LoP effect
// enters the forecasts only, never the standard errors, offsets 201-279) on
// every shape whose JVM landing matches the native landing. Before this
// slice the automatic y_ef entry REFUSED all of them (the rebuild omitted the
// landed td/lp/easter columns; see the IMPLEMENTATION_STATUS ledger).
//
// Tier policy (measured, no invented budgets):
//  - BIT claims: the native re-run answers with the frozen native capture
//    word-for-word (status, dates, counts and every y_ef word; the landing
//    facts, the coefficient vector, the covariance and the response); the
//    rebuilt response is BIT-equal to the JVM transformedSeries (the regY
//    response — no landing subtracts a preadjusted variable: the LoP factor
//    arm rides INSIDE the response, mirroring the driver's y_ = log(a1 * f)
//    data); the JVM/native horizon dates, orders, npar and effective counts
//    agree exactly.
//  - TOLERANCE claims: y_ef pairs within its measured class — standard
//    shapes at <= 1e-12 (achieved worst 1.15e-13, the P5 achieved class is
//    1.86e-14 and repeats on the air cells at 5e-15); the two witnesses of
//    the ill-conditioned (2,2,1)(0,1,1) tdeff shape (seasonal MA at 1.26e-5
//    inside the unit circle) at <= 5e-12 (achieved 4.033e-12), where the
//    panel's witness lines PROVE every engine input bit-equal (response,
//    extended design rows, coefficients, ssq, ARMA, covariance) — the
//    residual is the reference's own SE recursion under that conditioning,
//    not a surface difference (the ARMA-swap witness moves nothing). The
//    coefficient and covariance surfaces pair within 1e-12 (ulp-level).
//  - TRANSITION claims: the three cells the entry refused before the fix
//    (td2noadj/air, rsa4/tdeff, rsa5c/air) answer "available" here; the P5
//    guard domain (empty fit, negative months, zero months) is unchanged -
//    the diagnostics test keeps its own guard block verbatim.
//  - The d=2 mean cell (td7noe/tdeff) pins the sparse UnitRoots.D reading of
//    the TrendConstant column: the binomial (1-B)^2 reading grows
//    quadratically (46332-class future rows) while the JVM design rows are
//    the (1-B^2)(1-B^12) step response (468-class); the y_ef rows below are
//    sensitive to that column through x' V x.
//
// Disqualifications (documented in the panel README, NOT re-pinned here):
// rsa4/air (the native landing carries AO (1954-02) the JVM does not),
// rsa5c/tdeff (the JVM lands the const, the native does not) and
// td7noe/air (borderline AO class) diverge at the LANDING level - the y_ef
// contract requires the same final surface, so no comparison is valid there.

#include "kalos/x13_automatic.hpp"
#include "kalos/x13_estimated_calendar.hpp"
#include "kalos/detail/fdlibm.hpp"

#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef KALOS_X13_EF_JVM_PANEL
#error "KALOS_X13_EF_JVM_PANEL must be defined"
#endif
#ifndef KALOS_X13_EF_NATIVE_PANEL
#error "KALOS_X13_EF_NATIVE_PANEL must be defined"
#endif
#ifndef KALOS_TD1_CORPORA
#error "KALOS_TD1_CORPORA must be defined"
#endif

namespace {

long long g_checks = 0;
double g_worst_yef = 0.;
double g_worst_coef = 0.;
double g_worst_ssq = 0.;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error("FAILED: " + message);
    ++g_checks;
}

double rdbits(std::uint64_t bits) {
    double v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

bool bit_equal(double a, double b) {
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

std::string hex_bits(double v) {
    std::uint64_t b;
    std::memcpy(&b, &v, 8);
    std::ostringstream out;
    out << "0x" << std::hex << b;
    return out.str();
}

double rel(double got, double want) {
    if (want == 0.) return got == 0. ? 0. : 1e300;
    return std::abs(got - want) / std::abs(want);
}

std::vector<std::string> read_lines(const char* path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error(std::string("cannot open ") + path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line))
        if (!line.empty() && line.front() != '#') lines.push_back(line);
    return lines;
}

// One battery case, as captured: scalar facts, hex word vectors keyed by
// "y_ef_1".."y_ef_12"/"coefficients", and the landing variable names.
struct Cell {
    std::string name;                        // "<tpl>/<kind>"
    std::string log, mean, lop;              // fact-line flags
    long long eff = -1, npar = -1;
    std::uint64_t ssq = 0;
    int orders[6] = {0, 0, 0, 0, 0, 0};
    std::vector<std::string> vars;           // "name:dim" in model order
    std::vector<std::uint64_t> coefficients;
    std::vector<std::uint64_t> cov;          // regression covariance, row-major
    std::vector<std::uint64_t> ty;           // transformedSeries (response)
    int yef_start_year[3] = {0, 0, 0};
    int yef_start_month[3] = {0, 0, 0};
    std::vector<std::uint64_t> yef[3];       // h index 0,1,2 = 1,7,12
};

std::vector<Cell> parse_panel(const char* path) {
    std::vector<Cell> cells;
    for (const auto& line : read_lines(path)) {
        std::istringstream ps(line);
        std::string tag;
        ps >> tag;
        if (tag == "case") {
            cells.emplace_back();
            ps >> cells.back().name;
            continue;
        }
        if (cells.empty()) {
            if (tag == "coefficients" || tag == "cov" || tag == "ty" ||
                tag == "fact" || tag == "var" || tag.rfind("y_ef_", 0) == 0)
                throw std::runtime_error("panel line outside a case: " + line);
            continue;  // battery preamble lines (specinfo/timing) precede the case
        }
        auto& cell = cells.back();
        if (tag == "fact") {
            std::vector<std::string> w;
            std::string t;
            while (ps >> t) w.push_back(t);
            for (std::size_t i = 0; i + 1 < w.size(); ++i) {
                if (w[i] == "log") cell.log = w[i + 1];
                else if (w[i] == "mean") cell.mean = w[i + 1];
                else if (w[i] == "lopTransform") cell.lop = w[i + 1];
                else if (w[i] == "eff") {
                    cell.eff = std::stoll(w[i + 1]);
                    cell.npar = std::stoll(w[i + 3]);
                    cell.ssq = std::stoull(w[i + 5], nullptr, 16);
                } else if (w[i] == "orders") {
                    for (int k = 0; k < 6 && i + 1 + k < w.size(); ++k)
                        cell.orders[k] = std::stoi(w[i + 1 + k]);
                }
            }
            continue;
        }
        if (tag == "var") {
            std::string tok;
            ps >> tok;  // index
            std::string dim;
            std::vector<std::string> nameparts;
            bool inn = false;
            while (ps >> tok) {
                if (tok.rfind("name=", 0) == 0) {
                    nameparts.push_back(tok.substr(5));
                    inn = true;
                } else if (tok.rfind("dim=", 0) == 0) {
                    dim = tok.substr(4);
                    inn = false;
                } else if (tok.rfind("core=", 0) == 0) {
                    break;
                } else if (inn) {
                    nameparts.push_back(tok);  // "AO (1951-05-01)" spans tokens
                }
            }
            std::string nm;
            for (std::size_t i = 0; i < nameparts.size(); ++i) {
                if (i) nm += ' ';
                nm += nameparts[i];
            }
            cell.vars.push_back(nm + ":" + dim);
            continue;
        }
        if (tag != "coefficients" && tag != "cov" && tag != "ty" &&
            tag.rfind("y_ef_", 0) != 0) continue;
        std::vector<std::uint64_t> words;
        std::string token;
        int year = 0, month = 0;
        while (ps >> token) {
            bool hexish = token.size() == 16;
            for (char c : token)
                if (!std::isxdigit(static_cast<unsigned char>(c))) hexish = false;
            if (hexish) words.push_back(std::stoull(token, nullptr, 16));
            else if (token.rfind("y_ef_", 0) != 0) {
                try {
                    const int v = std::stoi(token);
                    if (!year) year = v;
                    else if (!month) month = v;
                } catch (const std::exception&) {}
            }
        }
        if (tag == "coefficients") {
            cell.coefficients = words;
            continue;
        }
        if (tag == "cov") {
            cell.cov = words;
            continue;
        }
        if (tag == "ty") {
            cell.ty = words;
            continue;
        }
        const int h = std::stoi(tag.substr(5));
        const int slot = h == 1 ? 0 : h == 7 ? 1 : h == 12 ? 2 : -1;
        if (slot < 0) throw std::runtime_error("unexpected horizon " + tag);
        cell.yef_start_year[slot] = year;
        cell.yef_start_month[slot] = month;
        cell.yef[slot] = words;
    }
    return cells;
}

const double kAir[144] = {
    112, 118, 132, 129, 121, 135, 148, 148, 136, 119, 104, 118, 115, 126, 141,
    135, 125, 149, 170, 170, 158, 133, 114, 140, 145, 150, 178, 163, 172, 178,
    199, 199, 184, 162, 146, 166, 171, 180, 193, 181, 183, 218, 230, 242, 209,
    191, 172, 194, 196, 196, 236, 235, 229, 243, 264, 272, 237, 211, 180, 201,
    204, 188, 235, 227, 234, 264, 302, 293, 259, 229, 203, 229, 242, 233, 267,
    269, 270, 315, 364, 347, 312, 274, 237, 278, 284, 277, 317, 313, 318, 374,
    413, 405, 355, 306, 271, 306, 315, 301, 356, 348, 355, 422, 465, 467, 404,
    347, 305, 336, 340, 318, 362, 348, 363, 435, 491, 505, 404, 359, 310, 337,
    360, 342, 406, 396, 420, 472, 548, 559, 463, 407, 362, 405, 417, 391, 419,
    461, 472, 535, 622, 606, 508, 461, 390, 432};

std::vector<double> read_series(const std::string& kind) {
    if (kind == "air") return {kAir, kAir + 144};
    std::ifstream in(KALOS_TD1_CORPORA);
    if (!in) throw std::runtime_error("cannot open the td1 corpora");
    std::string line;
    std::vector<double> out;
    bool active = false;
    while (std::getline(in, line)) {
        std::istringstream head(line);
        std::string tag;
        if (head >> tag && tag == "series") {
            std::string name;
            head >> name;
            active = name == kind;
            continue;
        }
        if (active) out.push_back(std::stod(line));
    }
    if (out.empty()) throw std::runtime_error("corpus series missing: " + kind);
    return out;
}

kalos::X13AutomaticRequest request_for(const std::string& tpl, const std::string& kind) {
    const bool air = kind == "air";
    kalos::X13AutomaticRequest r{};
    r.input = read_series(kind);
    r.frequency = 12;
    r.first_period = 1;
    r.first_year = air ? 1949 : 1990;
    r.aicc_log_correction = -2.;
    r.max_d = 2;
    r.max_bd = 1;
    r.ub1 = 1. / 1.0309278350515465;
    r.ub2 = 1. / 1.1363636363636365;
    r.cancel = 0.1;
    r.differencing_precision = 1e-7;
    r.models_count = 5;
    r.max_p = 2;
    r.max_q = 2;
    r.max_bp = 1;
    r.max_bq = 1;
    r.balanced = false;
    r.mixed = true;
    r.arma_accept_white_noise = false;
    r.arma_eps = 1e-7;
    r.outliers_used = true;
    r.outlier_types = {kalos::OutlierType::Additive, kalos::OutlierType::LevelShift,
                       kalos::OutlierType::TransitoryChange};
    r.outlier_max_round = 30;
    r.outlier_max_outliers = 30;
    r.tcrate = 0.7;
    r.precision = 1e-7;
    r.mean_precision = 1e-5;
    r.va = 0.;
    r.reduce_va = 0.14286;
    r.ljung_box_limit = 0.95;
    r.check_mu = true;
    r.accept_airline = false;
    r.ur_limit = 0.95;
    r.mean_test_initial = 1.96;
    r.mean_test_final = 1.;
    r.tsig = 1.;
    r.seasonal.assign(12, kalos::X11SeasonalRequest::msr);
    r.trend_length = 0;
    r.sigma = kalos::X11SigmaPolicy::legacy;
    r.lower_sigma = 1.5;
    r.upper_sigma = 2.5;
    r.msr_policy = kalos::X11MsrIterationPolicy::jdplus;
    r.mode = kalos::X11DecompositionMode::additive;
    r.backcast = 0;
    r.forecast = -1;
    r.automatic_trading_days = true;
    r.td_leap_year = true;
    r.td_aicc_diff = 0.;
    r.td_estimation_eps = 1e-5;
    if (tpl == "rsa3") {
        r.automatic_trading_days = false;
    } else if (tpl == "td2noe") {
        r.td_clustering = 0;
    } else if (tpl == "td7noe") {
        r.td_clustering = 8;
    } else if (tpl == "td2noadj") {
        r.td_clustering = 0;
        r.td_auto_adjust = false;
    } else if (tpl == "rsa4") {
        r.td_clustering = 0;
        r.use_easter_detection = true;
    } else if (tpl == "rsa5c") {
        r.td_clustering = 8;
        r.use_easter_detection = true;
    } else if (tpl == "eonotd") {
        r.automatic_trading_days = false;
        r.use_easter_detection = true;
    } else {
        throw std::runtime_error("unknown template " + tpl);
    }
    return r;
}

std::string truth(bool v) { return v ? "true" : "false"; }

const Cell& find(const std::vector<Cell>& cells, const std::string& name) {
    for (const auto& cell : cells)
        if (cell.name == name) return cell;
    throw std::runtime_error("panel cell missing: " + name);
}

void run_cell(const Cell& jvm, const Cell& nat_panel, double budget,
              const std::string& klass) {
    const auto slash = jvm.name.find('/');
    const std::string tpl = jvm.name.substr(0, slash), kind = jvm.name.substr(slash + 1);
    kalos::X13AutomaticFitResult fit = kalos::x13_automatic_fit(request_for(tpl, kind));
    check(fit.status == "available", jvm.name + ": fit available (transition from refusal)");

    // Landing facts vs both captures (the native re-run must reproduce the
    // frozen native landing; the two landings must describe ONE surface).
    check(truth(fit.log) == jvm.log && truth(fit.log) == nat_panel.log,
          jvm.name + ": log flag agrees");
    check(truth(fit.mean) == jvm.mean && truth(fit.mean) == nat_panel.mean,
          jvm.name + ": mean flag agrees");
    const std::string lop = fit.auto_calendar && fit.auto_calendar->preadjusted
                                ? "LeapYear" : "None";
    check(lop == jvm.lop && lop == nat_panel.lop, jvm.name + ": lopTransform agrees");
    check(fit.p == jvm.orders[0] && fit.d == jvm.orders[1] && fit.q == jvm.orders[2] &&
              fit.bp == jvm.orders[3] && fit.bd == jvm.orders[4] && fit.bq == jvm.orders[5],
          jvm.name + ": orders agree");
    const auto& stats = *fit.stock_likelihood;
    check(fit.effective_observations == static_cast<std::size_t>(jvm.eff) &&
              jvm.eff == nat_panel.eff,
          jvm.name + ": effective observations agree");
    check(stats.estimated_parameters == static_cast<std::size_t>(jvm.npar) &&
              jvm.npar == nat_panel.npar,
          jvm.name + ": estimated parameters agree");
    g_worst_ssq = std::max(g_worst_ssq, rel(stats.residual_ssq, rdbits(jvm.ssq)));
    check(rel(stats.residual_ssq, rdbits(jvm.ssq)) <= 1e-12,
          jvm.name + ": ssq pairs within 1e-12 of the JVM");
    check(bit_equal(stats.residual_ssq, rdbits(nat_panel.ssq)),
          jvm.name + ": ssq bit-equal to the frozen native capture");

    // The design variable list: JVM model order vs the native landing.
    std::vector<std::string> native_vars;
    if (fit.mean) native_vars.push_back("const:1");
    if (fit.auto_calendar)
        for (const auto& nm : fit.auto_calendar->names) {
            if (!native_vars.empty() && native_vars.back().rfind(nm + ":", 0) == 0 && nm == "td")
                native_vars.back() = "td:" + std::to_string(
                    std::stoi(native_vars.back().substr(native_vars.back().find(':') + 1)) + 1);
            else
                native_vars.push_back(nm + ":1");
        }
    for (const auto& v : fit.variables) native_vars.push_back(v.name + ":1");
    check(native_vars == jvm.vars, jvm.name + ": landing variables equal the JVM design");
    check(native_vars == [&] {
        std::vector<std::string> nat;
        for (const auto& w : nat_panel.vars) nat.push_back(w);
        return nat;
    }(), jvm.name + ": landing variables reproduce the frozen native capture");

    // Coefficients: bit-stable native re-run, tolerance-tier JVM pairing.
    check(stats.coefficients.size() == nat_panel.coefficients.size(),
          jvm.name + ": coefficient count stable");
    for (std::size_t i = 0; i < stats.coefficients.size(); ++i) {
        check(bit_equal(stats.coefficients[i], rdbits(nat_panel.coefficients[i])),
              jvm.name + ": coefficient " + std::to_string(i) +
                  " bit-equal to the frozen native capture (got " +
                  hex_bits(stats.coefficients[i]) + ")");
        g_worst_coef = std::max(g_worst_coef,
                                rel(stats.coefficients[i], rdbits(jvm.coefficients[i])));
    }
    check(g_worst_coef <= 1e-12, jvm.name + ": coefficient vector pairs within 1e-12");

    // The response witness: rebuild the filtered surface exactly as the entry
    // does (raw a1, leap factors on the preadjust arm, then the log) and pin
    // it BIT-EQUAL to the JVM transformedSeries and the native capture.
    std::vector<double> response = fit.fit.preadjustment.a1;
    const kalos::calendar_domain cdom{stats.start_year, stats.start_month, 12,
        static_cast<int>(response.size()) + 12};
    if (fit.auto_calendar && fit.auto_calendar->preadjusted) {
        const auto f = kalos::x13_rsa2c_leap_factors(cdom, false);
        // The factors cover the EXTENDED domain (response + 12 future months,
        // the entry's own span); the response arm consumes the in-sample
        // prefix — forward leap factors are pure per-month functions, so the
        // prefix equals the shorter-domain factors word for word.
        check(f.size() == response.size() + 12, jvm.name + ": leap factors cover the extended domain");
        for (std::size_t i = 0; i < response.size(); ++i) response[i] *= f[i];
    }
    if (fit.log)
        for (auto& v : response) v = kalos::detail::fdlibm_log(v);
    check(response.size() == jvm.ty.size() && !jvm.ty.empty(),
          jvm.name + ": response length matches the JVM transformedSeries");
    for (std::size_t i = 0; i < response.size(); ++i)
        check(bit_equal(response[i], rdbits(jvm.ty[i])),
              jvm.name + ": response word " + std::to_string(i) +
                  " bit-equal to the JVM transformedSeries");
    check(response.size() == nat_panel.ty.size(), jvm.name + ": response capture stable");
    for (std::size_t i = 0; i < response.size(); ++i)
        check(bit_equal(response[i], rdbits(nat_panel.ty[i])),
              jvm.name + ": response bit-equal to the frozen native capture");

    // The covariance witness (a Hessian-inversion output: it pairs at ulp
    // level, measured worst 2.4e-14 relative on the td7noe/tdeff witness,
    // bit-equal on the td2noe/tdeff scalar).
    check(stats.regression_covariance.size() == jvm.cov.size(),
          jvm.name + ": covariance dimensions match (0x0 on a zero-regressor landing)");
    double worst_cov = 0.;
    for (std::size_t i = 0; i < jvm.cov.size(); ++i)
        worst_cov = std::max(worst_cov,
                             rel(stats.regression_covariance[i], rdbits(jvm.cov[i])));
    check(worst_cov <= 1e-12, jvm.name + ": covariance pairs within 1e-12 (worst " +
                                  std::to_string(worst_cov) + ")");

    // The published rows themselves.
    double worst_cell = 0.;
    for (const int slot : {0, 1, 2}) {
        const int h = slot == 0 ? 1 : slot == 1 ? 7 : 12;
        const auto errors = kalos::x13_automatic_forecast_errors(fit, h);
        check(errors.status == "available", jvm.name + ": y_ef_" + std::to_string(h) +
                                                " answers available (refusal lifted)");
        const auto& want_nat = nat_panel.yef[slot];
        const auto& want_jvm = jvm.yef[slot];
        check(errors.standard_errors.size() == want_nat.size() &&
                  want_nat.size() == want_jvm.size(),
              jvm.name + ": y_ef_" + std::to_string(h) + " length agrees");
        check(jvm.yef_start_year[slot] == nat_panel.yef_start_year[slot] &&
                  jvm.yef_start_month[slot] == nat_panel.yef_start_month[slot],
              jvm.name + ": y_ef_" + std::to_string(h) + " horizon dates pair");
        check(fit.fit.forecast >= 12, jvm.name + ": X-11 forecast horizon covers 12");
        for (std::size_t i = 0; i < errors.standard_errors.size(); ++i) {
            check(bit_equal(errors.standard_errors[i], rdbits(want_nat[i])),
                  jvm.name + ": y_ef_" + std::to_string(h) + "[" + std::to_string(i) +
                      "] bit-equal to the frozen native capture (got " +
                      hex_bits(errors.standard_errors[i]) + ")");
            worst_cell = std::max(worst_cell,
                                  rel(errors.standard_errors[i], rdbits(want_jvm[i])));
        }
    }
    g_worst_yef = std::max(g_worst_yef, worst_cell);
    check(worst_cell <= budget, jvm.name + " [" + klass + "]: y_ef pairs within " +
                                    std::to_string(budget) + " (achieved " +
                                    std::to_string(worst_cell) + ")");
    std::printf("  cell %-14s [%s] worst y_ef rel %.3e\n", jvm.name.c_str(),
                klass.c_str(), worst_cell);
}

}  // namespace

int main() {
    try {
        const auto jvm = parse_panel(KALOS_X13_EF_JVM_PANEL);
        const auto nat = parse_panel(KALOS_X13_EF_NATIVE_PANEL);
        check(!jvm.empty() && jvm.size() == nat.size(), "paired panels carry the same cases");

        // The P5 guard domain is unchanged by the extension (mirrors the
        // diagnostics battery).
        bool rejected = false;
        try { (void)kalos::x13_automatic_forecast_errors({}, 0); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "forecast errors on an unavailable fit");

        // A landed (0,1,0)(0,1,0)[12] still has an innovation variance.
        // Its first 12 impulse weights are one and its 13th weight is two.
        kalos::X13AutomaticFitResult integrated_noise{};
        integrated_noise.status = "available";
        integrated_noise.d = integrated_noise.bd = 1;
        integrated_noise.fit.frequency = 12;
        integrated_noise.fit.preadjustment.a1.assign(60, 0.0);
        integrated_noise.effective_observations = 47;
        auto& likelihood = integrated_noise.stock_likelihood.emplace();
        likelihood.start_year = 2005;
        likelihood.start_month = 1;
        likelihood.estimated_parameters = 1;
        likelihood.residual_ssq = 4.0 * 46;
        likelihood.full_residuals.assign(47, 0.0);
        const auto errors = kalos::x13_automatic_forecast_errors(integrated_noise, 13);
        check(errors.status == "available" && errors.standard_errors.size() == 13,
              "integrated white noise has forecast standard errors");
        for (int h = 1; h <= 13; ++h) {
            const double variance = 4.0 * (h == 13 ? 16 : h);
            check(std::abs(errors.standard_errors[h - 1] - std::sqrt(variance)) < 1e-12,
                  "integrated white-noise forecast variance follows its impulse weights");
        }

        for (const auto& cell : jvm) {
            // Measured classes (see the panel README; every input to the y_ef
            // unit — response, extended design, coefficients, ssq, ARMA,
            // covariance — is proven bit-equal cell by cell):
            //  - standard: engine-vs-engine floor, achieved <= 1.2e-13;
            //  - the (2,2,1)(0,1,1) tdeff shape carries its seasonal MA at
            //    |1 + bq| = 1.2555e-5 inside the unit circle: with bit-equal
            //    inputs the SE recursion is conditioned by ~1/|1 + bq| ~ 8e4,
            //    so each engine's own rounding amplifies to the 1e-11 band —
            //    achieved 4.033e-12 on both witnesses of that shape
            //    (td2noe/tdeff and its rsa4/tdeff twin — identical landings),
            //    invariant under probe ordering and ARMA decimal swaps.
            const bool illcond = cell.name == "td2noe/tdeff" || cell.name == "rsa4/tdeff";
            run_cell(cell, find(nat, cell.name), illcond ? 5e-12 : 1e-12,
                     illcond ? "illcond" : "standard");
        }

        std::printf("%lld checks, corpus-worst y_ef rel %.3e, worst coefficient rel "
                    "%.3e, worst ssq rel %.3e\n",
                    g_checks, g_worst_yef, g_worst_coef, g_worst_ssq);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "test_x13_automatic_ef: " << e.what() << "\n";
        return 1;
    }
}
