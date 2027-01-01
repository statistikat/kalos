// Audit the quarterly airline model passed from TRAMO to SEATS. The two
// boundaries act on the same fit, after estimation and before extraction.
#include <kalos/tramo_fit.hpp>
#include <kalos/tramo_seats_bridge.hpp>
#include <kalos/tramo_seats_model_validator.hpp>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

int main(int argc, char** argv) try {
    if (argc != 3) throw std::invalid_argument("Expected input and output paths");
    std::ifstream input(argv[1]);
    std::vector<double> gas;
    for (double y; input >> y;) {
        if (!std::isfinite(y) || y <= 0) throw std::runtime_error("Invalid gas level");
        gas.push_back(y);
    }
    if (!input.eof() || gas.size() != 108) throw std::runtime_error("Expected 108 gas levels");

    std::ofstream out(argv[2]);
    out << "scale,n,boundary,cut_off,model_changed,theta_initial,theta_final,"
           "btheta_initial,btheta_final\n" << std::hexfloat;
    for (bool logs : {false, true}) {
        kalos::TramoFitControl options;
        if (logs) options.transform = kalos::tramo_transform_function::log;
        for (std::size_t n = 69; n <= gas.size(); ++n) {
            std::vector<double> vintage(gas.begin(), gas.begin() + n);
            const auto fit = kalos::estimate_tramo_controlled(vintage, 1960, 1, "TR0", 4, options);
            if (fit.status != "available" || fit.log != logs)
                throw std::runtime_error("Unexpected TRAMO fit");
            auto model = kalos::make_tramo_seats_model(fit);
            model.forecast_count = 8;
            if (model.d != 1 || model.bd != 1 || !model.phi.empty() || !model.bphi.empty() ||
                model.theta.size() != 1 || model.btheta.size() != 1)
                throw std::runtime_error("Expected the quarterly airline model");
            for (double boundary : {0.95, 0.99}) {
                model.xl = boundary;
                const auto effective = kalos::validate_tramo_seats_model(model);
                // This validator stops before any approximation. Only a
                // successful direct decomposition identifies the final model.
                if (effective.approximation_required || effective.model_changed ||
                    effective.noisy_model_used || !effective.variance_max_ok)
                    throw std::runtime_error("SEATS requires approximation or model substitution");
                if (effective.theta.size() != 1 || effective.btheta.size() != 1)
                    throw std::runtime_error("Unexpected change in MA orders");
                out << (logs ? "log" : "level") << ',' << n << ',' << boundary << ','
                    << effective.parameters_cut_off << ',' << effective.model_changed << ','
                    << model.theta[0] << ',' << effective.theta[0] << ','
                    << model.btheta[0] << ',' << effective.btheta[0] << '\n';
            }
        }
    }
    out.close();
    if (!out) throw std::runtime_error("Cannot write the SEATS validation record");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
