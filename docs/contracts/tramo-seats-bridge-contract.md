# TRAMO fitted-model bridge reference (24-D)

The gate observes the actual `TramoSeatsKernel.of(RegSarimaModel)` result from
the pinned JDemetra 3.9.0 jars. The probe invokes that private method on the
result of a public `TramoKernel.of(template, context).process(series, log)`
call. The five monthly series and their dates come from the frozen 23-F
`tramo-fit/cases.txt`. The probe uses the standard templates listed below.

| 23-F series | Template | Log | Mean | Selected regression effects | Changed observations |
| --- | --- | --- | --- | --- | ---: |
| fit_tr0_air | TR0 | no | yes | none | 0/144 |
| fit_tr3_air | TR3 | yes | no | none | 0/144 |
| fit_tr1_ao | TR1 | yes | yes | AO to irregular | 1/96 |
| fit_ls | TR3 | yes | yes | LS to trend | 60/96 |
| fit_multi | TR3 | yes | no | AO and two LS | 70/96 |

## Replay and evidence

`reference.json` pins the six jars and the source cases by SHA-256. The
capture was produced on macOS ARM64 with Temurin 21.0.11+10 and the HotSpot
exp/log intrinsics disabled. From the Kalos repository root, run:

```sh
python3 validation/reference/capture-tramo-seats-bridge.py \
  --jdk "$JAVA_HOME" \
  --jar-dir "$(Rscript -e 'cat(system.file("java", package="rjd3jars"))')" \
  --jar-dir "$(Rscript -e 'cat(system.file("java", package="rjd3tramoseats"))')"
```

The runner compiles the probe, runs it in two fresh JVMs, and verifies both
outputs against the frozen file. It takes local jars and makes no network
requests. Binary64 numbers are 16 hexadecimal digits encoding their raw bits;
series rows give the first year, one-based month, length, then those bits.
[Bridge facts](../../validation/evidence/native/tramo-seats-bridge/bridge.txt)
· [Reference identity](../../validation/evidence/native/tramo-seats-bridge/reference.json)

## Observed mapping

- The bridge takes fitted d/bd and copies each phi, bphi, theta and btheta
  value into a fixed parameter. Log and mean-correction flags follow the fit.
- It transmits the likelihood statistic `ssqErr / (effectiveObservationsCount
  - estimatedParametersCount)`. Each captured variance matches bit-for-bit.
- It selects variables whose regression effect differs from `Undefined`.
  In this corpus the mean is excluded, the AO is irregular, and the LS is
  trend. Each selected variable has its own contribution row. The bridge
  back-transforms the summed effect with length-of-period correction enabled,
  then divides the original-scale interpolated series on log models or
  subtracts the effect on level models. The capture contains the fitted
  coefficients, each selected contribution, the combined effect, its back
  transformation, and the independently observed SEATS input.

The scope is the reference handoff for these five fitted models (576 monthly
observations). The native replay enters through `make_tramo_seats_model(fit)`
(`kalos/tramo_seats_bridge.hpp`). It uses the available 23-F result on its
complete estimation calendar, the AO/zero-ended LS factories, and the pinned
exponential. Malformed or unsupported fits throw `std::invalid_argument`.
The fixed request can be passed directly to `seats_extract_wk`. Nonzero additive
effects, TC/SO, calendar and missing-data surfaces have no witnesses in this
corpus. The merged product surface and its qualification are described below.

## Deterministic-effects merge gate

Replay the capture command above with `--stage merge`. It drives the actual
`SeatsKernel.process` on each observed fitted-model bridge, then supplies its
bias-corrected components to `TwoStepsDecomposition.merge`. The evidence pairs
each dated WK row with the observed product row, including conditional
standard deviations on the input side. The merge emits value, forecast and
backcast series for the original, trend, seasonally adjusted, seasonal and
irregular components. The mean is outside the assigned effects. AO belongs
to the irregular, and zero-ended LS belongs to trend.
[Merge facts](../../validation/evidence/native/tramo-seats-bridge/merge.txt)

Five default horizon cases (0 backcasts, 24 forecasts) plus a three-backcast,
six-forecast run on the mixed AO/LS model give 65 product rows and 4,005
binary64 observations. The exit gate requires their identities, calendars,
lengths and values to match. On the mixed case the JVM changed the model
during SEATS approximation. Its frozen WK result qualifies the subsequent
merge independently. The native extractor now also refits the mixed model
and reproduces the full pipeline at both horizons. The AO-only case cuts off a parameter and stays in the admitted envelope.

The fitted bridge bytes reproduce unchanged on ARM64 and x86-64 Temurin
21.0.11. Two of the valid fitted models expose architecture differences in
the JVM's WK numerics. Replaying the *identical* fixed inputs on the two JVMs
changed 29 of 40 initial/final rows for TR3 AirPassengers and 30 of 40 for
the LS case. The other two admitted models matched on both. Kalos's existing
host-lineage math targets the pinned x86 JVM. The runner checks the total
capture against the executing JVM's profile. The native composition gate uses
the x86-64 profile on every host. The isolated merge gate uses both.
[x86-64 paired reference](../../validation/evidence/native/tramo-seats-bridge/merge-x86_64.txt)

## Native fitted-model composition

`kalos/tramo_seats_pipeline.hpp` exposes two entry points. Given a fitted
23-F result and the bias-corrected WK components, `merge_tramo_seats_components`
restores the original observed series and applies the fitted AO and LS
effects on the observed and extended domains. It requires the five
component rows on each nonempty interval, checks dates and lengths and
skips zero-length extensions. The observed WK series must equal the bridge
input. The 65 merged rows agree bit for bit on both pinned JVM profiles.

`run_tramo_seats_pipeline(fit, backcast_count, forecast_count)` builds the
fixed handoff, extracts WK components and merges the product. Its extraction
retains the dated initial and bias-corrected rows and standard deviations.
Its finals contain estimates for value, forecast and backcast intervals.
The default is zero backcasts and two years of forecasts. A WK error status
produces empty finals. All five fitted models, including the seasonal MA
refit on mixed AO/LS with two horizon settings, reproduce
the complete x86-64 reference extraction-final and product rows at identical
fitted inputs. Running a raw series and specification without captured fit
witnesses and qualifying the mandatory rsa3 and rsafull end-to-end oracles
remain 23-G/24-E work.

## Original monthly series through RSA0

`estimate_tramo_tr0(series, start_year, start_month)` constructs the TR0
monthly model and estimates the two airline MA parameters and the mean
correction. TR0's fully specified specification skips automatic model
identification. The response must be finite and complete and the fitted
model must leave positive residual degrees of freedom. The result contains
the fixed SEATS request, mean coefficient, log likelihood, residual SSQ,
effective observations and estimated parameter count.

`run_tramo_seats_rsa0(series, start_year, start_month)` exposes this fitted
projection together with the monthly extraction and restored final components.
Backcast and forecast counts are optional, with the same SEATS defaults and
D6 decision as the fitted-model pipeline. At the default horizon, six complete
series matched the public JVM's TR0 estimation and RSA0 finals, including all
3,960 component values. The fully specified TR0 branch requires no estimator
records, selected orders or coefficient inputs from a caller. RSA3's automatic
driver and the TRfull calendar stages still have separate qualification gates.
[Raw-input reference panel](../../validation/evidence/native/tramo-seats-bridge/rsa0-x86_64.txt)

### Original-series forecast standard errors

`tramo_tr0_forecast_errors(fit, months)` projects the fitted TR0 model's
public `y_ef(months)` field. It accepts a nonnegative future horizon in
months and returns a status with the standard errors. Zero months yields
`no_requested_predictions` and an empty vector. The caller can request this
projection independently of WK extraction and its Series/StdevForecast rows.

The fixed-fit covariance engine provides separate unit process and estimated
mean contributions. With residual sum of squares Q, effective sample n and
four estimated parameters k (including the innovation variance), the public
process component scales by Q/(n−k), and the mean component by Q/(n−k+1).
The 24-month reference covers 144 public standard errors and the corresponding
144 WK rows' values. The former use the existing forecast covariance budget
of 2e−8 × (1 + |reference|). The largest measured absolute error was
2.42e−13, and the paired WK values reproduced bit for bit.
[Forecast-error evidence](../../validation/evidence/native/tramo-seats-bridge/rsa0-forecast-errors-x86_64.txt)

The raw TR0 result also returns `residuals.tsres` and `residuals.ser`.
The observations lose the first 13 months to the regular and seasonal
differences. The fitted mean is removed before filtering the stationary
response with the fitted MA model. The scalar uses the concentrated sum
of squares and the residual degrees of freedom after the mean and two
free MA coefficients. Both fields are bit-exact on the six RSA0 cases.

For public `y_ef`, the complete monthly TR0 model conditions its 13 past
MA innovations on the differenced observations. Filtering a unit response
supplies the mean uncertainty. At each requested month the regular and
seasonal integration weights propagate the conditional boundary covariance
and accumulate independent future innovation variance. Runtime is linear in
the input and forecast lengths at the fixed monthly order. The two variance
scales remain unchanged. The general endpoint-covariance projection is an
independent test at three additional MA configurations and 39 horizons.

### Public monthly RSA0 residual independence test

`rsa0_residual_ljung_box` accepts the complete preprocessing innovation
series returned in `tramo_tr0_result.residuals.values`. The JD+ 3.9.0
public `residuals.lb` accessor calls `NiidTests.ljungBox()` with the
zero-mean autocorrelation function, 24 monthly lags and two fitted ARMA
parameters. The resulting chi-square reference has 22 degrees of freedom.
Controller acceptance still centers its input before evaluating its
separate Ljung–Box test.

The `rsa0-ljung-box` reference stage captures the public statistic,
upper-tail probability and chi-square description. All six ordinary
fits must match the original binary64 statistic and probability.
Additional AirPassengers prefixes of 36, 37 and 38 observations exercise
23, 24 and 25 fitted innovations. The first two statistics and
probabilities are undefined. The last yields a finite public test.

### Raw RSA1 and RSA3 oracles

The capture stages `rsa1` and `rsa3` run the public preprocessing and
seasonal-adjustment kernels from the same six monthly inputs as RSA0.
They record the full dated observations, selected model and regression
coefficients, public likelihood, full residuals, final component series,
forecast series and the model-change flag. SHA-256 and the source inputs,
jar and VM profile are recorded alongside the fixture. Replaying the stage
checks both independently started JVMs against the frozen bytes.

### Public monthly RSA0 residual normality test

`rsa0_residual_normality(residuals)` projects the public
`residuals.doornikhansen` result from the complete fitted preprocessing
residuals. The reference computes the centered third and fourth moments
using population variance, applies the finite-sample Doornik–Hansen
transform, and evaluates the combined statistic against a chi-squared
distribution with two degrees of freedom. Seven or fewer observations
yield an absent test. A constant sequence with at least eight
observations yields undefined statistic and probability.

The six public fits and the three short fits are frozen in
`rsa0-doornik-hansen-x86_64.txt` and use the same dated input residuals
as the public independence diagnostic. Reproduce the capture with
`capture-tramo-seats-bridge.py --stage rsa0-doornik-hansen` and the
locked x86-64 JDK and jars. The test compares both binary64 values.

`run_tramo_seats_rsa1(series, year, month, backcasts, forecasts)` calls
TR1 preprocessing and passes the complete fitted result to the existing
fixed-model SEATS pipeline. The returned structure includes the fitted
preprocessing state, the WK extraction with its model-change indicator,
and final component values. Six public raw inputs match every one of
the 3,960 dated fitted and forecast values at the stock horizon.
The bridge's existing AO/LS deterministic and D6 approximation envelope
applies whenever another monthly series selects a different configuration.


### Level-model AO and LS effects

Subtracting 1,000 from each observation in `fit_ao` and `fit_ls` selects
levels for both stock RSA1 fits. The first detects an AO and the second
an LS followed by an AO. The bridge subtracts their combined fitted
effect before WK extraction. Final components add the LS to trend and
the AO to irregular, with both effects included in the series forecasts
and seasonally adjusted rows. Two fresh, pinned x86-64 JVMs agreed on
all model, residual and public output bits. Reproduce these fixtures with
`capture-tramo-seats-bridge.py --stage rsa1-level-effects`.


### Level-model transitory changes

The stock monthly RSA1 fit of `fit_multi`, shifted down by 1,000, detects
one AO, five level shifts and two transitory changes. Both transitory
changes contribute to the irregular component. Their monthly decay of
0.7 continues across the end of the observed domain into the forecasts.
The observed bridge and extended component merge use the same outlier
factory and fitted decay. Reproduce the two public JVM captures with
`capture-tramo-seats-bridge.py --stage rsa1-level-tc`. Other decay rates,
and seasonal outliers remain outside this qualification.


### Log-model transitory changes

Starting at the midpoint of each original series, multiply observations
by one plus a 10% impulse that decays by 0.7 per month. Stock RSA1 selects
a log TC alone on `fit_noout`, a log TC and LS on `fit_ls`, and a log TC
with AO and multiple LS effects on `fit_multi`. Two independent captures
from the public x86-64 JVM agree on all three models and 1,800 final
component values. Reproduce them with
`capture-tramo-seats-bridge.py --stage rsa1-log-tc`.

### Public residual tests after TR1 preprocessing

The complete monthly airline residual controls are shared by RSA0 and
RSA1. `monthly_airline_residual_ljung_box()` evaluates 24 lags using
two free MA parameters and zero-mean autocorrelations.
`tramo_residual_normality()` computes the centered Doornik–Hansen
statistic. `tramo_residual_standard_error()` divides the fitted residual
SSQ by the effective count less the number of free coefficients, then
takes its square root. LikelihoodStatistics also counts the estimated
variance, so the coefficient count is its estimated count less one.

The public `rsa1-residual-diagnostics` stage obtains all three getters
from the original observations in fresh x86-64 JVMs. Six original
models, two shifted level fits and four stock transitory-change cases on
the level and log scales compare all 60 returned numerical values bit-for-bit. The original RSA0 entry point names remain available.


### Raw RSA1 original-series forecast standard errors

`tramo_tr1_forecast_errors(fit, months)` projects the public `y_ef` on a
complete monthly stock TR1 airline fit. The 13-innovation boundary
covariance conditions on the fitted history. Filtering the differenced
regressor columns with the same gains yields the sensitivity of each
forecast to the fitted drift, AO, zero-ended LS and stock TC coefficients.
The prediction variance adds the process contribution at `ssq/(effective
- estimated)` and the quadratic form in the fitted coefficient covariance.
Level fits return its square root. For log fits the raw forecast location
and standard deviation determine the original-scale lognormal deviation.
The filter also accepts the fitted AO model with a regular MA coefficient
within `6e-9` of −1. Its finite moving-average covariance is well defined.

The frozen `rsa1-forecast-errors` stage includes 12 raw fits, their 288
public forecast errors, raw forecast locations and scales, and the separate
WK series errors. The direct public-error gate uses the RSA0 budget of
`2e-8 * (1 + abs(reference))`. Zero months return `no_requested_predictions`
and a positive-horizon out-of-range covariance returns `covariance_range`
with no partial values. Shorter requested horizons use the same dated prefix.

### Public residual tests after monthly TR3 identification

`monthly_tramo_residual_ljung_box(residuals, arma_parameters)` evaluates the
public 24-lag independence statistic around zero on the fitted residuals.
Supply the selected regular and seasonal AR and MA parameter count
(`p + q + bp + bq`). Its reference distribution has `24 - arma_parameters`
degrees of freedom. The public `residuals.ser` and `residuals.doornikhansen`
use the existing residual-scale and normality functions on the same fitted
model. The frozen `rsa3-residual-diagnostics-x86_64.txt` gives all three
outputs for the original six public RSA3 fits and the three additional fits
covering seasonality restart and multiple outliers.

### Public RSA3 original-series forecast errors

`tramo_tr3_forecast_errors(fit, months)` conditions the selected monthly
SARIMA model on its observed series. It propagates the companion-state
covariance and the conditional means for the transformed response and each
estimated regression column. The future sensitivity of the fitted drift
and stock AO, LS or TC effect contributes its regression covariance. The
log-mode result uses the original-scale lognormal variance transformation.
The forecast horizon is a nonnegative count of months, with
`no_requested_predictions` at zero. A nonfinite covariance projection
returns `covariance_range` and an empty vector. The fitted WK series
uncertainty remains available as a separate seasonal decomposition product.
[Public 13-fit capture](../../validation/evidence/native/tramo-seats-bridge/rsa3-forecast-errors-x86_64.txt)

### Forecast uncertainty for a selected model with calendar effects

`tramo_selected_forecast_errors(fit, months)` accepts a selected monthly
SARIMA fit, including estimated working-day or trading-day contrasts, leap
year, Easter and registered outliers. The regression design on the full
observation and future domain follows the fitted coefficient order. The
projection incorporates covariance between all estimated columns and uses
the original-series lognormal standard error for a log fit. Zero months
returns `no_requested_predictions`. The public RSA3 entry point uses this
same projection on the model it identified. The RSAfull evidence covers
the 26 models refitted from their independently selected descriptions.
[Forecast reference](../../validation/evidence/native/tramo-seats-bridge/rsafull-forecast-errors-x86_64.txt)

## Effective-horizon echo (2026-11-29)

The TRAMO-SEATS pipeline envelope now carries the effective-horizon echo
pair `effective_backcast`/`effective_forecast`, mirroring the X-13
mechanism of the rsa3-gap era (the `X13FitResult.backcast/forecast`
provenance fields the automatic driver sets from its normalized horizons,
which the rkalos bridge exposes as `effective_backcast`/
`effective_forecast`). The entry-point counts follow the existing SEATS
sign convention — a negative count is |h| annual frequencies, the same
normalization the X-13 driver applies to its request horizons (item
21-H.4) — and the echo carries the converted month counts the kernel
actually ran: the WK kernel's own values from `extrap()`
(`seats_extract_wk.cpp`), recorded on `seats_extract_wk_result` where the
extraction completes and mirrored to `tramo_seats_pipeline_result` by the
shared `extract_and_merge` path, so every entry point
(`run_tramo_seats_pipeline`, `run_tramo_seats_rsa0`, `run_tramo_seats_rsa1`,
`run_tramo_seats_rsa3`, `run_tramo_seats_rsafull`) states what ran. The
echo is fail-closed: results that ran no extraction (error status rows,
the null-decomposition outcome, the mirrored mid-run aborts) keep 0/0 —
the pair states what the engine used, never what was requested, and no
value is invented.

Live anchors (2026-11-29, host-move path
`/data/home/kowa/R/x86_64-pc-linux-gnu-library/4.5`, pinned jars
SHA-verified). The rjd3 TRAMO-SEATS templates (DEFAULT, RSA0, RSA1, RSA3,
RSAfull) all carry `seats.nfcasts = -2`, `seats.nbcasts = 0`
(`DecompositionSpec.DEF_FORECASTS = -2`, `DEF_BACKCASTS = 0`) and the
RSA0 template fit of `fit_tr0_air` produces 24 forecast and 0 backcast
finals — the |h| x 12 conversion in months. The spec accepts overrides
(`DecompositionSpec.toBuilder().forecastCount(...).backcastCount(...)`):
(nfcasts=1, nbcasts=3) produces 1/3, (6, 0) produces 6/0 and (24, 0)
reproduces the template default's 24/0. The native lane matches: the
defaults echo 0/24 on all six RSA0 pin cases (the same horizon the frozen
60-row product panels pin), `(3, -1)` echoes 3/12 and `(0, 6)` echoes 0/6
with the produced series rows exactly matching the echo, and the
positive-literal (0, 24) run replays the default product bit-identically.

Qualification: the WK replay test ties the echo to the JVM-pinned dom-row
counts on every completed case and pins 0/0 on every mirrored error row;
the bridge pipeline replay pins the echo against the corpus horizons
(including the 3-backcast/6-forecast `fit_multi` profile); the RSA0 test
pins the default 0/24 and the override probes above. The X-13 lanes are
untouched — the change set contains no X-13 file and the horizon pins
replay value-identical. The consumer-side mirrors (rkalos bridge
exposure, rkalos re-pin, the reference-backend envelope on the
persephone3 side) are a follow-up batch.
