// Audit the quarterly airline model passed from TRAMO to SEATS. The two
// extractions use different boundaries but the same fit at each endpoint.
#include <kalos/seats_extract_wk.hpp>
#include <kalos/tramo_fit.hpp>
#include <kalos/tramo_seats_bridge.hpp>
#include <array>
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
           "btheta_initial,btheta_final,model_approximated,noisy_model_used,"
           "mean_correction,innovation_variance,noise_variance\n" << std::hexfloat;
    const std::array<int, 6> airline{0, 1, 1, 0, 1, 1};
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
                const auto result = kalos::seats_extract_wk(model);
                if (result.fact("status") != "ok" || !result.effective_model)
                    throw std::runtime_error("SEATS extraction failed");
                // This is the model used for extraction, including any retries.
                const auto& effective = *result.effective_model;
                if (effective.period != 4 || effective.orders() != airline || effective.log != logs ||
                    result.effective_forecast != 8 || result.effective_backcast != 0)
                    throw std::runtime_error("Unexpected quarterly extraction model or horizon");
                out << (logs ? "log" : "level") << ',' << n << ',' << boundary << ','
                    << result.parameters_cut_off << ',' << result.model_changed << ','
                    << model.theta[0] << ',' << effective.theta[0] << ','
                    << model.btheta[0] << ',' << effective.btheta[0] << ','
                    << result.model_approximated << ',' << result.noisy_model_used << ','
                    << effective.mean_correction << ',' << effective.innovation_variance << ','
                    << effective.noise_variance << '\n';
            }
        }
    }
    out.close();
    if (!out) throw std::runtime_error("Cannot write the SEATS extraction record");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
