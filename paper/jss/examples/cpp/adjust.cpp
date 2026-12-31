// Read the quarterly levels written by examples/series.R. Keep full precision
// for the comparison with R and only round the console transcript.
#include <kalos/tramo_seats_pipeline.hpp>
#include <kalos/version.hpp>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace kalos;

const auto& values(const tramo_seats_pipeline_result& result,
                   seats_component kind, seats_information info) {
    const seats_component_series* row = nullptr;
    for (const auto& item : result.finals) {
        if (item.component == kind && item.information == info) {
            if (row) throw std::runtime_error("Ambiguous component");
            row = &item;
        }
    }
    if (!row) throw std::runtime_error("Missing component");
    return *row;
}

int main(int argc, char** argv) try {
    if (argc != 3) throw std::invalid_argument("Expected input and output paths");
    std::ifstream input(argv[1]);
    std::vector<double> gas;
    for (double y; input >> y;) gas.push_back(y);
    if (!input.eof() || gas.size() != 108) throw std::runtime_error("Expected 108 gas levels");

    // BEGIN adjust
    const auto fit = run_tramo_seats_rsafull_at_frequency(
        gas, 1960, 1, 0, 8, 4);
    const auto& model = fit.preprocessing;
    const auto& result = fit.decomposition;
    if (model.status != "available" ||
        result.extraction.fact("status") != "ok")
        throw std::runtime_error("TRAMO/SEATS failed");
    const auto& o = model.orders;
    std::cout << (model.log ? "log " : "level ")
              << o.p << o.d << o.q << " " << o.bp << o.bd << o.bq << '\n';
    const auto& sa = values(result,
        seats_component::seasonally_adjusted, seats_information::value);
    const auto& fc = values(result,
        seats_component::series, seats_information::forecast);
    std::cout << std::fixed << std::setprecision(2)
              << sa.values.at(107) << " " << fc.values.at(0) << '\n';
    // END adjust

    // Repeat the fixed-order request used for the revision experiment.
    const auto baseline = run_tramo_seats_rsa0_at_frequency(gas, 1960, 1, 0, 8, 4);
    const auto& fixed = baseline.preprocessing.model;
    if (baseline.decomposition.extraction.fact("status") != "ok" ||
        fixed.frequency != 4 || fixed.theta.size() != 1 || fixed.btheta.size() != 1 ||
        fixed.d != 1 || fixed.bd != 1 || !fixed.phi.empty() || !fixed.bphi.empty())
        throw std::runtime_error("Unexpected RSA0 fit");
    const auto& base_sa = values(baseline.decomposition,
        seats_component::seasonally_adjusted, seats_information::value);
    const auto& base_fc = values(baseline.decomposition,
        seats_component::series, seats_information::forecast);
    for (const auto* row : {&sa, &base_sa})
        if (row->start_year != 1960 || row->start_month != 1 || row->values.size() != gas.size())
            throw std::runtime_error("Unexpected adjustment calendar");
    for (const auto* row : {&fc, &base_fc})
        if (row->start_year != 1987 || row->start_month != 1 || row->values.size() != 8)
            throw std::runtime_error("Unexpected forecast calendar");

    // An unsupported frequency must fail before returning any components.
    bool rejected = false;
    try {
        (void)run_tramo_seats_rsa0_at_frequency(gas, 1960, 1, 0, 8, 2);
    } catch (const std::invalid_argument& e) {
        rejected = true;
        std::cout << e.what() << '\n';
    }
    if (!rejected) throw std::runtime_error("An unsupported frequency was accepted");
    std::ofstream out(argv[2]);
    // R's decimal parser can round even a 17-digit input to a neighbor.
    // Hexadecimal fractions preserve each significand exactly.
    out << std::hexfloat;
    for (const auto* row : {&base_sa, &base_fc, &sa, &fc})
        for (double v : row->values) {
            if (!std::isfinite(v)) throw std::runtime_error("Non-finite component");
            out << v << '\n';
        }
    out.close();
    if (!out) throw std::runtime_error("Cannot write comparison data");
    std::cout << "Kalos " << version << " " << core_revision << '\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
