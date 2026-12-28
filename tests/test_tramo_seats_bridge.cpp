#include "kalos/tramo_seats_bridge.hpp"
#include "kalos/tramo_seats_pipeline.hpp"
#include <algorithm>
#include <map>
#include "jvm_tramo_fit.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
using namespace kalos;

double unpack(const std::string& token) {
    const auto bits = static_cast<std::uint64_t>(std::stoull(token, nullptr, 16));
    double value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool identical(const std::vector<double>& a, const std::vector<double>& b) {
    return a.size() == b.size() &&
        (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(double)) == 0);
}

struct Case {
    std::string id;
    bool log = false, mean = false;
    int frequency = 0, d = 0, bd = 0, effective = 0, estimated = 0, year = 0, month = 0;
    double ssq = 0, transmitted = 0;
    std::vector<double> phi, bphi, theta, btheta, input, series;
    std::vector<std::string> outlier_names;
    std::vector<double> outlier_coefs;
};

std::vector<Case> read_cases() {
    std::ifstream in(KALOS_BRIDGE_FACTS);
    assert(in);
    std::vector<Case> cases;
    for (std::string line; std::getline(in, line);) {
        std::istringstream row(line);
        std::string key, token;
        row >> key;
        if (key == "case") {
            cases.emplace_back();
            row >> cases.back().id;
            continue;
        }
        Case& c = cases.back();
        if (key == "model") {
            row >> token >> std::boolalpha >> c.log >> token >> c.mean >> token >> c.frequency;
            row >> token >> c.d >> token >> c.bd;
        } else if (key == "likelihood") {
            row >> token >> token;
            c.ssq = unpack(token);
            row >> token >> c.effective >> token >> c.estimated >> token >> token;
            c.transmitted = unpack(token);
        } else if (key == "phi" || key == "bphi" || key == "theta" || key == "btheta") {
            auto& block = key == "phi" ? c.phi : key == "bphi" ? c.bphi :
                          key == "theta" ? c.theta : c.btheta;
            std::size_t count;
            row >> count;
            for (std::size_t i = 0; i < count; ++i) {
                row >> token;
                assert(token.substr(16) == "/Fixed");
                block.push_back(unpack(token.substr(0, 16)));
            }
        } else if (key == "variable") {
            const auto sep = line.find(" effect ");
            const auto name = line.substr(9, sep - 9);
            if (name != "const") {
                c.outlier_names.push_back(name);
                c.outlier_coefs.push_back(unpack(line.substr(line.rfind(' ') + 1)));
            }
        } else if (key == "interpolated" || key == "seats_series") {
            int y, m;
            std::size_t length;
            row >> y >> m >> length;
            if (key == "interpolated") { c.year = y; c.month = m; }
            else assert(y == c.year && m == c.month);
            auto& values = key == "interpolated" ? c.input : c.series;
            for (std::size_t i = 0; i < length; ++i) {
                row >> token;
                values.push_back(unpack(token));
            }
        }
        assert(!row.fail());
    }
    return cases;
}

struct MergeCase {
    std::string id;
    int backcasts = 0, forecasts = 0;
    bool approximation = false;
    std::vector<seats_component_series> wk, merged;
};

std::vector<MergeCase> read_merge_cases(const char* path) {
    const std::map<std::string, seats_component> types{
        {"Series", seats_component::series}, {"Trend", seats_component::trend},
        {"Seasonal", seats_component::seasonal}, {"SeasonallyAdjusted", seats_component::seasonally_adjusted},
        {"Irregular", seats_component::irregular}};
    const std::map<std::string, seats_information> kinds{
        {"Value", seats_information::value}, {"Forecast", seats_information::forecast},
        {"Stdev", seats_information::stdev}, {"Backcast", seats_information::backcast},
        {"StdevForecast", seats_information::stdev_forecast}, {"StdevBackcast", seats_information::stdev_backcast}};
    std::ifstream in(path);
    assert(in);
    std::vector<MergeCase> cases;
    for (std::string line; std::getline(in, line);) {
        std::istringstream row(line);
        std::string key, token, type, kind;
        row >> key;
        if (key == "case") {
            cases.emplace_back();
            auto& c = cases.back();
            row >> c.id >> token >> token >> c.backcasts >> token >> c.forecasts;
            row >> token >> token >> token >> std::boolalpha >> c.approximation;
        } else {
            auto& c = cases.back();
            assert(key == "wk" || key == "merged");
            auto& rows = key == "wk" ? c.wk : c.merged;
            seats_component_series r;
            std::size_t length;
            row >> type >> kind >> r.start_year >> r.start_month >> length;
            r.component = types.at(type);
            r.information = kinds.at(kind);
            for (std::size_t j = 0; j < length; ++j) { row >> token; r.values.push_back(unpack(token)); }
            rows.push_back(std::move(r));
        }
        assert(!row.fail());
    }
    return cases;
}

bool check_rows(const std::vector<seats_component_series>& actual,
                const std::vector<seats_component_series>& expected, const std::string& label) {
    if (actual.size() != expected.size()) {
        std::cerr << label << ": got " << actual.size() << " rows, expected " << expected.size() << "\n";
        return false;
    }
    for (std::size_t j = 0; j < expected.size(); ++j) {
        const auto& a = actual[j];
        const auto& e = expected[j];
        if (a.component != e.component || a.information != e.information ||
            a.start_year != e.start_year || a.start_month != e.start_month ||
            !identical(a.values, e.values)) {
            std::cerr << label << ": differing component, domain or values in row " << j << "\n";
            return false;
        }
    }
    return true;
}

void controlled_fits(std::vector<double> air) {
    // AirPassengers, JD+ 3.9.0. Freeze one AO and allow a new one on the
    // final spike. The older AO must remain present outside the search span.
    air.at(50) = 550;
    air.at(140) = 1000;
    TramoFitControl options;
    options.orders = TramoOrders{0, 1, 1, 0, 1, 1};
    options.outliers = {{50, TramoOutlierKind::Ao}};
    options.detection_begin = 132;
    auto fit = estimate_tramo_controlled(air, 1949, 1, "TR4", 12, options);
    assert(!fit.mean && fit.log && fit.variables.size() == 2);
    assert(fit.variables[0].position == 50 && fit.variables[1].position == 140);
    assert(std::abs(fit.variables[0].coefficient - 0.863930971349607) < 1e-8);
    assert(std::abs(fit.variables[1].coefficient - 0.663603255079406) < 1e-8);
    assert(make_tramo_seats_model(fit).series.size() == air.size());

    options.detection_begin = options.detection_end = 0;
    options.outliers = {{140, TramoOutlierKind::Ao}, {50, TramoOutlierKind::Ao}};
    auto frozen = estimate_tramo_controlled(air, 1949, 1, "TR4", 12, options);
    // Both spikes now enter the initial calendar tests. The working-day,
    // leap-year and Easter effects become significant.
    assert(frozen.calendar.coefficients.size() == 3 && frozen.variables.size() == 2);
    assert(frozen.variables[0].position == 50 && frozen.variables[1].position == 140);
    assert(std::abs(frozen.variables[0].coefficient - 0.844325236999564) < 1e-8);
    assert(std::abs(frozen.variables[1].coefficient - 0.665756629061559) < 1e-8);

    options.outliers = {{50, TramoOutlierKind::Tc}};
    options.tcrate = 0.8;
    auto tc = estimate_tramo_controlled(air, 1949, 1, "TR1", 12, options);
    assert(tc.variables.size() == 1 && tc.variables[0].column[51] == 0.8);
    assert(make_tramo_seats_model(tc).series.size() == air.size());
    options.outliers.push_back(options.outliers.front());
    try { (void)estimate_tramo_controlled(air, 1949, 1, "TR1", 12, options); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("duplicate manual TRAMO outlier accepted");
}

void refusals(const TramoFitResult& fit) {
    auto refuses = [&](auto change) {
        auto bad = fit;
        change(bad);
        try { (void)make_tramo_seats_model(bad); }
        catch (const std::invalid_argument&) { return; }
        throw std::runtime_error("bridge accepted an invalid or out-of-envelope fit");
    };
    refuses([](auto& f) { f.status = "refused:d10-calendar"; });
    refuses([](auto& f) { f.builder.annual_frequency = 6; });
    refuses([](auto& f) { f.builder.estimation_length--; });
    refuses([](auto& f) { f.builder.missing = {1}; });
    refuses([](auto& f) { f.builder.preadjustment = tramo_lop::leap_year; });
    refuses([](auto& f) { f.ls_eff = f.ls_npar; });
    refuses([](auto& f) { f.parameters.pop_back(); });
    if (!fit.variables.empty()) {
        refuses([](auto& f) { f.variables.front().type = static_cast<TramoOutlierKind>(-1); });
        refuses([](auto& f) {
            f.log = false;
            auto& v = f.variables.front();
            v.type = TramoOutlierKind::Tc;
            v.tc_rate = 1.0;
            v.column.clear();
        });
        refuses([](auto& f) { f.variables.front().position = -1; });
        refuses([](auto& f) { f.variables.front().column = {1}; });
    }
}
}  // namespace

int main() {
    const auto cases = read_cases();
    assert(cases.size() == 5);
    controlled_fits(cases.front().input);
    bool ok = true;
    const auto merges = read_merge_cases(KALOS_MERGE_X64);
    const auto arm_merges = read_merge_cases(KALOS_MERGE_FACTS);
    assert(merges.size() == 6 && arm_merges.size() == 6);
    std::size_t observations = 0, merged_values = 0, native_runs = 0, approximation_runs = 0;
    for (const auto& c : cases) {
        TramoFitRequest request;
        build_fit(c.id, request);
        auto fit = tramo_fit(request);
        // Exercise the actual 23-F result. Its estimator witnesses were
        // captured on a different host. Compare decisions across the captures
        // and isolate the bridge arithmetic at identical fitted inputs below.
        const auto actual = make_tramo_seats_model(fit);
        assert(actual.series.size() == c.series.size());
        assert(actual.start_year == c.year && actual.start_month == c.month);
        assert(actual.log == c.log && actual.mean_correction == c.mean);
        assert(actual.d == c.d && actual.bd == c.bd && actual.frequency == c.frequency);
        assert(identical(fit.builder.interpolated, c.input));
        assert(fit.variables.size() == c.outlier_names.size());
        assert(fit.ls_eff == c.effective && fit.ls_npar == c.estimated);
        assert(actual.phi.size() == c.phi.size() && actual.bphi.size() == c.bphi.size());
        assert(actual.theta.size() == c.theta.size() && actual.btheta.size() == c.btheta.size());
        refusals(fit);

        fit.ls_ssq = c.ssq;
        fit.parameters.clear();
        for (const auto* block : {&c.phi, &c.bphi, &c.theta, &c.btheta})
            fit.parameters.insert(fit.parameters.end(), block->begin(), block->end());
        for (std::size_t i = 0; i < fit.variables.size(); ++i) {
            assert(fit.variables[i].name == c.outlier_names[i]);
            fit.variables[i].coefficient = c.outlier_coefs[i];
        }
        const auto replay = make_tramo_seats_model(fit);
        assert(identical(replay.phi, c.phi) && identical(replay.bphi, c.bphi));
        assert(identical(replay.theta, c.theta) && identical(replay.btheta, c.btheta));
        assert(replay.innovation_variance == c.transmitted);
        if (!identical(replay.series, c.series)) {
            for (std::size_t i = 0; i < c.series.size(); ++i) {
                if (replay.series[i] != c.series[i]) {
                    std::cerr << c.id << " observation " << i << " got " << std::hexfloat
                              << replay.series[i] << " expected " << c.series[i] << "\n";
                    break;
                }
            }
            return 1;
        }
        observations += replay.series.size();
        for (const auto& m : arm_merges) {
            if (m.id == c.id)
                ok &= check_rows(merge_tramo_seats_components(fit, m.wk), m.merged, m.id + " ARM JVM merge");
        }
        for (const auto& m : merges) {
            if (m.id != c.id) continue;
            const auto merged = merge_tramo_seats_components(fit, m.wk);
            ok &= check_rows(merged, m.merged, m.id + " isolated merge");
            for (const auto& row : merged) merged_values += row.values.size();
            if (m.id == "fit_tr0_air") {
                auto invalid = [&](auto rows) {
                    try { (void)merge_tramo_seats_components(fit, rows); }
                    catch (const std::invalid_argument&) { return; }
                    throw std::runtime_error("malformed WK component grid accepted");
                };
                auto rows = m.wk;
                rows.front().start_month++;
                invalid(rows);
                rows = m.wk;
                rows.push_back(rows.front());
                invalid(rows);
                rows.pop_back();
                rows.erase(rows.begin());
                invalid(rows);
                const auto observed_only = run_tramo_seats_pipeline(fit, 0, 0);
                assert(observed_only.finals.size() == 5);
                for (const auto& row : observed_only.finals)
                    assert(row.information == seats_information::value);
            }
            const auto product = run_tramo_seats_pipeline(fit, m.backcasts, m.forecasts);
            assert(product.extraction.fact("status") == "ok");
            // Effective-horizon echo (2026-11-29): the month counts the kernel ran,
            // with the SEATS sign convention resolved (a negative count is |h|
            // annual frequencies, the same normalization the X-13 driver's
            // fit.backcast/forecast echo applies).
            const auto months = [](int count) { return count < 0 ? -count * 12 : count; };
            ok &= product.effective_backcast == months(m.backcasts) &&
                  product.effective_forecast == months(m.forecasts) &&
                  product.extraction.effective_backcast == months(m.backcasts) &&
                  product.extraction.effective_forecast == months(m.forecasts);
            if (!ok) std::cout << m.id << " effective horizon echo mismatch\n";
            ok &= product.extraction.model_changed == m.approximation;
            ok &= check_rows(product.extraction.final_components(), m.wk, m.id + " WK");
            ok &= check_rows(product.finals, m.merged, m.id + " native pipeline");
            ++native_runs;
            if (m.approximation) ++approximation_runs;
        }

    }
    ok &= native_runs == merges.size() && approximation_runs == 2;
    std::cout << cases.size() << " fitted bridge handoffs, " << observations
              << " bit-exact adjusted observations, " << merged_values
              << " isolated merged values, " << native_runs << " admitted native pipeline comparisons\n";
    return ok ? 0 : 1;
}
