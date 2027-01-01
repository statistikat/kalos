"""Fit the same two series independently with the Python interface."""
from pathlib import Path
import math
import struct
import sys

# BEGIN filter_py
import pykalos as k
pulse = [0, 0, 0, 0, 8, 0, 0, 0, 0]
trend = k.x11_filter(pulse, "trend", frequency=4)
pairs = zip(trend["values"], trend["missing"], strict=True)
print(*("NA" if miss else int(x) for x, miss in pairs))
# END filter_py
if trend["values"][2:-2] != [1, 2, 2, 2, 1] or (
    trend["missing"] != [True] * 2 + [False] * 5 + [True] * 2
):
    raise ValueError("Quarterly trend or boundary mask changed")

# BEGIN gas_py
with open("outputs/gas.txt") as f:
    y = [float(line) for line in f]
fit = k.tramoseats_fit(y, template="RSA0", frequency=4,
                       start_year=1960, start_month=1, forecast=8)
if fit["status"] != "ok":
    raise ValueError(fit["status"])
print([round(x, 2) for x in fit["finalSA"][-4:]])
# END gas_py
rows = [r for r in fit["merged"] if r["component"] == "Series"
        and r["information"] == "Forecast"]
if len(rows) != 1 or (rows[0]["start_year"], rows[0]["start_month"]) != (1987, 1):
    raise ValueError("The forecast must begin in 1987 Q1")
tests = ("seasonal_variance", "irregular_variance", "cross_correlation")
wk = fit["diagnostics"]["seats_wk"]
if not all(wk[t]["status"] == "available" for t in tests):
    raise ValueError("Incomplete diagnostic vector")

# BEGIN air_py
with open("outputs/air.txt") as f:
    air = [float(line) for line in f]
opts = dict(template="RSA2c", start_year=1949, start_month=1)
initial = k.native_x13_estimated_fit(air[:132], **opts)
locked = k.native_x13_refresh(air, initial)
fresh = k.native_x13_estimated_fit(air, **opts)
april = locked["adjusted"][135], fresh["finalSA"][135]
print(*(round(x, 4) for x in april))
# END air_py
if (fresh["status"] != "available" or
        locked["structure"] != k.native_x13_structure(initial) or
        locked["structure"]["calendar"]["terms"] != ["td"] or
        k.native_x13_structure(fresh)["calendar"]["terms"] != ["td", "easter"]):
    raise ValueError("Unexpected calendar selection")

# A likelihood illustration, not a model choice for a trending series.
# BEGIN coefficients
ll = k.fixed_likelihood(air, ma=[0.7])
print(round(ll["profiled_log_likelihood"], 6))
# END coefficients
try:
    k.fixed_likelihood(air, ma={0: 0.7})
except TypeError:
    print("Mapping rejected")
else:
    raise AssertionError("A mapping must not be interpreted as lag coefficients")

# Verify preservation independently of agreement with R. None marks a free term.
def check_fixed(x, fixed):
    def restricted(y):
        return k.native_x13_estimated_fit(
            y, template="RSA0", start_year=1949, start_month=1,
            control=dict(orders=[0, 1, 1, 0, 1, 1], fixed_coefficients=fixed))
    result = k.native_x13_refresh(air, restricted(x))
    current = restricted(air)
    pair = result["arima"]["ma"] + result["arima"]["sma"]
    if (result["structure"]["fixed_coefficients"] != fixed or
            any(a != b for a, b in zip(pair, fixed, strict=True) if b is not None) or
            pair != current["coefficients"][1] + current["coefficients"][3] or
            result["adjusted"] != current["finalSA"]):
        raise ValueError("Refresh failed to reproduce the restricted fit")
    return pair + result["adjusted"]


restricted_values = [check_fixed(x, fixed)
                     for fixed in ([-.5, -.5], [-.5, None])
                     for x in (air, air[:132])]

# R positions 13 through 132 correspond to the Python interval [12, 132).
period_fit = k.native_x13_estimated_fit(
    air[:132], control={"estimation": [12, 132]}, **opts)
period_replay = k.native_x13_refresh(air[:132], period_fit)
period_update = k.native_x13_refresh(air, period_fit)
if (period_update["structure"]["estimation"] != [12, 132] or
        any(period_update[field] != period_replay[field]
            for field in ("structure", "arima", "regression")) or
        len(period_replay["adjusted"]) != 132 or len(period_update["adjusted"]) != 144):
    raise ValueError("The fixed estimation period was not retained")
Path("build/period.bin").write_bytes(struct.pack("<144d", *period_update["adjusted"]))

# The R checker reads these as little-endian binary64 to avoid rounding
# the results to the precision used for display.
groups = (fit["finalSA"], rows[0]["values"], fit["series_forecast_stdev"],
          [wk[t]["p_value"] for t in tests], locked["adjusted"], fresh["finalSA"],
          *restricted_values)
if [len(x) for x in groups] != [108, 8, 8, 3, 144, 144] + [146] * 4:
    raise ValueError("Length mismatch")
values = [v for group in groups for v in group]
if not all(map(math.isfinite, values)):
    raise ValueError("Non-finite result")
Path("build/python.bin").write_bytes(struct.pack(f"<{len(values)}d", *values))
print(sys.version.split()[0], k.core_version())
