#include "../src/sarima_forecast_uncertainty.hpp"

#include <cassert>
#include <cfenv>
#include <cstring>
#include <optional>
#include <vector>

namespace {

using V = std::vector<double>;

auto forecast(int period, int n, int d, int bd, const V& ar, const V& sar,
              const V& ma, const V& sma, bool log, bool regressors, int horizon = 5) {
    V y(n);
    for (int i = 0; i < n; ++i) y[i] = 2. + ((i * 13) % 29 - 14) / 32.;
    std::vector<V> columns;
    V beta, covariance;
    if (regressors) {
        columns.assign(2, V(n + horizon));
        for (int i = 0; i < n + horizon; ++i) {
            columns[0][i] = (i % 7 - 3) / 8.;
            columns[1][i] = (i % 5 == 0) ? 1. : 0.;
        }
        beta = {0.25, -0.125};
        covariance = {0.03125, -0.0078125, -0.0078125, 0.015625};
    }
    return kalos::detail::sarima_forecast_uncertainty(
        y, columns, ar, sar, ma, sma, d, bd, beta, covariance, 0.0625, log, horizon, period);
}

void check(const std::optional<V>& actual, const V& expected) {
    assert(actual && actual->size() == expected.size());
    if (!expected.empty())
        assert(std::memcmp(actual->data(), expected.data(), expected.size() * sizeof(double)) == 0);
}

} // namespace

int main() {
    // Exact binary64 results from the dense implementation at ea47af0.
    // The monthly airline model exercises both forecast scales and the
    // covariance of the two regressors, including its off-diagonal terms.
    check(forecast(12, 72, 1, 1, {}, {}, {-0.625}, {-0.375}, true, true),
          {0x1.b4b02f37aa411p+1, 0x1.640881c74b609p+1, 0x1.b5f4088598e1bp+1,
           0x1.91dbd2061d512p+1, 0x1.2383df1556d36p+2});
    check(forecast(12, 72, 1, 1, {}, {}, {-0.625}, {-0.375}, false, true),
          {0x1.0ff5d09aaaef3p-2, 0x1.1251d226a90c3p-2, 0x1.25dd56cde8467p-2,
           0x1.483be7ac780bap-2, 0x1.5638d3d994387p-2});

    // The sample ends before diffuse initialization finishes.
    check(forecast(12, 4, 1, 1, {}, {}, {-0.625}, {-0.375}, false, false),
          {0x1.172cd6c111f41p-2, 0x1.29681fb845d1cp-2, 0x1.3a955ee5cf79ap-2,
           0x1.4adea55b98d13p-2, 0x1.5a641c697d12bp-2});

    // Quarterly AR(2) with row pivots in the Lyapunov solve, with and
    // without diffuse history, then a second seasonal difference.
    check(forecast(4, 49, 2, 1, {-1.25, 0.5}, {-0.25}, {0.5, -0.125}, {-0.25}, true, true),
          {0x1.88bce2daf51f9p+3, 0x1.66290d8b5767fp+18, 0x1.cfa81397ae072p+55,
           0x1.798859fff5701p+136, 0x1.d552f1bb85436p+298});
    check(forecast(4, 40, 0, 0, {-1.25, 0.5}, {-0.25}, {0.5, -0.125}, {-0.25}, false, false),
          {0x1.0000000000057p-2, 0x1.01fe03f61baeap-1, 0x1.466f6f4f6ca8p-1,
           0x1.62681369a9778p-1, 0x1.69bf013cafab3p-1});
    check(forecast(4, 28, 1, 2, {}, {}, {-0., 0.25}, {0.125, -0.375}, true, false),
          {0x1.6d8c0af0015fbp+0, 0x1.1640612b718d7p+1, 0x1.cff1127546da2p+1,
           0x1.4c4e024511b8ep+2, 0x1.d052baa0971eap+3});

    // A nearly singular system, an exact unit root and an overflowing MA.
    check(forecast(12, 20, 0, 0, {-0.999999}, {}, {}, {}, true, false),
          {0x1.ff5df04815031p+0, 0x1.7b09219de137bp+1, 0x1.e6b2728a3264bp+1,
           0x1.26a59019157cap+2, 0x1.597c71450482ep+2});
    assert(!forecast(12, 3, 0, 0, {1.}, {}, {}, {}, true, false));
    assert(!forecast(4, 3, 0, 0, {}, {}, {1.e308}, {}, true, false));
    assert(!forecast(12, 72, 1, 1, {}, {}, {-0.5, 0.25}, {0.5, 0.25}, false, false)); // >64 states
    check(forecast(4, 12, 0, 0, {}, {}, {}, {}, false, false, 0), {});

    // White noise is exact even under directed rounding. A longer forecast
    // must preserve the first error and leave the caller's mode untouched.
    const int original = std::fegetround();
    for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        if (std::fesetround(mode) != 0) continue;
        check(forecast(4, 10, 0, 0, {}, {}, {}, {}, false, false, 2), {0.25, 0.25});
        const auto full = forecast(4, 32, 1, 1, {}, {}, {-0.25}, {0.5}, true, true);
        assert(full && full->size() == 5);
        check(forecast(4, 32, 1, 1, {}, {}, {-0.25}, {0.5}, true, true, 1), {full->front()});
        assert(std::fegetround() == mode);
    }
    assert(std::fesetround(original) == 0);
}
