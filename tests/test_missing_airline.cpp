// JDemetra+ 3.9 on a quarterly sample with one run and one isolated gap.
#include "kalos/tramo_tr0.hpp"
#include "kalos/tramo_seats_pipeline.hpp"
#include "kalos/x13_automatic.hpp"

#include <cassert>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
void close(double actual, double expected) {
    assert(std::abs(actual - expected) <= 2e-8 * (1.0 + std::abs(expected)));
}
}

int main() {
    const double gap = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> series;
    const int season[] = {12, 4, -21, 5};
    int walk = 0;
    for (int t = 1; t <= 80; ++t) {
        walk += (t * t * 13) % 89 - 44;
        series.push_back(100 + t * .25 + season[(t - 1) % 4] + (walk + t % 4) * .125);
    }
    series[19] = series[20] = series[43] = gap;
    const auto x = kalos::x13_estimated_rsa0_at_frequency(series, 2001, 1, 4);
    assert(x.status == "available" && x.stock_likelihood && x.effective_observations == 72);
    close(x.log_likelihood, -187.019459367805);
    close(x.stock_likelihood->residual_ssq, 678.79946835067);
    assert(x.stock_likelihood->full_residuals.size() == 72);
    close(x.stock_likelihood->full_residuals.front(), 1.75467677636279);
    close(x.stock_likelihood->full_residuals[19], 2.22688446241161);
    close(x.fit.finalSA[19], 98.0150138195411);
    close(x.fit.finalSA[20], 98.4274118884536);
    close(x.fit.finalSA[43], 113.836880947042);
    const auto xe = kalos::x13_stock_forecast_errors(x, 4);
    assert(xe.status == "available" && xe.standard_errors.size() == 4);
    close(xe.standard_errors.front(), 3.14545207691654);
    close(xe.standard_errors.back(), 5.24330708295775);

    const auto tr = kalos::estimate_tramo_tr0(series, 2001, 1, 4);
    assert(tr.effective_observations == 72 && tr.residuals.values.size() == 75);
    close(tr.log_likelihood, -186.724375989399);
    close(tr.residual_ssq, 663.458158224921);
    close(tr.residuals.values.front(), -2.60828520040842);
    close(tr.residuals.values[19], -3.6372336560882);
    const auto te = kalos::tramo_tr0_forecast_errors(tr, 4);
    assert(te.status == "available" && te.standard_errors.size() == 4);
    close(te.standard_errors.front(), 3.19322573706764);
    close(te.standard_errors.back(), 5.54534041794092);

    // Both the calendar test and automatic order selection must profile
    // the gaps. RSA2c retains Easter, while TRfull drops the drift.
    const auto calendar = kalos::x13_estimated_rsa2c_at_frequency(series, 2001, 1, 4);
    assert(calendar.status == "available" && calendar.stock_likelihood);
    close(calendar.fit.finalSA[19], 97.8684244171568);
    close(calendar.stock_likelihood->full_residuals.front(), -0.872970387044339);
    const auto ce = kalos::x13_stock_forecast_errors(calendar, 4);
    assert(ce.status == "available");
    close(ce.standard_errors.back(), 5.2169832373557);

    const auto selected = kalos::estimate_tramo_trfull_at_frequency(series, 2001, 1, 4);
    assert(selected.cl_nmissing == 3 && selected.ls_eff == 72);
    assert(!selected.mean && selected.orders.d == 1 && selected.orders.bd == 1);
    close(selected.full_residuals.front(), 1.75467677636279);
    const auto se = kalos::tramo_selected_forecast_errors(selected, 4);
    assert(se.status == "available");
    close(se.standard_errors.front(), 3.14545207691654);
    close(se.standard_errors.back(), 5.24330708295775);
    bool checked = false;
    for (const auto& row : kalos::run_tramo_seats_pipeline(selected, 0, 8).finals) {
        if (row.component == kalos::seats_component::seasonally_adjusted &&
            row.information == kalos::seats_information::value) {
            close(row.values.at(19), 97.7369689999616);
            close(row.values.at(20), 98.1095243119251);
            close(row.values.at(43), 113.918134128227);
            checked = true;
        }
    }
    assert(checked);

    // Both initial gaps touch the left edge of the estimation span.
    // Forecasts still condition on the complete observation history.
    auto req = kalos::x13_estimated_request(series, 2001, 1, 4, false, false);
    req.estimation_span = {19, 71};
    const auto restricted = kalos::x13_automatic_fit(req);
    assert(restricted.status == "available" && restricted.stock_likelihood);
    assert(restricted.stock_likelihood->missing.positions == std::vector<std::size_t>({19, 20, 43}));
    close(restricted.fit.finalSA[19], 97.7101443152691);
    const auto xe_restricted = kalos::x13_automatic_forecast_errors(restricted, 4);
    assert(xe_restricted.status == "available");
    close(xe_restricted.standard_errors.front(), 3.34806924702068);
    close(xe_restricted.standard_errors.back(), 5.50520210242446);

    kalos::TramoFitControl control{};
    control.estimation_begin = 19;
    control.estimation_end = 72;
    const auto narrow = kalos::estimate_tramo_controlled(series, 2001, 1, "TR0", 4, control);
    assert(narrow.builder.missing == std::vector<int>({19, 20, 43}));
    const auto te_restricted = kalos::tramo_selected_forecast_errors(narrow, 4);
    assert(te_restricted.status == "available");
    close(te_restricted.standard_errors.front(), 3.61726701752675);
    close(te_restricted.standard_errors.back(), 7.02607213384232);

    for (std::size_t i = 0; i < series.size(); ++i) {
        assert(std::isfinite(tr.model.series[i]) && std::isfinite(x.fit.preadjustment.a1[i]));
        if (std::isfinite(series[i])) {
            assert(tr.model.series[i] == series[i]);
            assert(x.fit.preadjustment.a1[i] == series[i]);
        }
    }
    for (unsigned index : {0, 20, 79}) {
        auto invalid = series;
        invalid[index] = index == 20 ? std::numeric_limits<double>::infinity() : gap;
        bool rejected = false;
        try { (void)kalos::x13_estimated_rsa0_at_frequency(invalid, 2001, 1, 4); }
        catch (const std::invalid_argument&) { rejected = true; }
        assert(rejected);
        rejected = false;
        try { (void)kalos::estimate_tramo_tr0(invalid, 2001, 1, 4); }
        catch (const std::invalid_argument&) { rejected = true; }
        assert(rejected);
    }
}
