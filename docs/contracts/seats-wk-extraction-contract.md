# SEATS Wiener-Kolmogorov extraction mirror (24-C.1)

Unit-qualified transcription of the LIVE pinned extraction machine that
`SeatsKernel.process` runs once the 24-A/24-B seams have produced a validated
model and a canonical UCARIMA decomposition: `SeatsModel` construction
(`buildDefinedModel`, fixed-parameter path), `WienerKolmogorovEstimator.
decompose` (the Burman/WK initial surface), `DefaultBiasCorrector.correctBias`
(the final surface) and the `SeatsResults` component views.
`kalos::seats_extract_wk` replays that machine on a
`tramo_seats_model_request`: it re-runs the 24-A validator and the 24-B
decomposition engine (bit-exact, shared code), then mirrors
`UcarimaModel.compact(2, 2)` → `BurmanEstimates` → the 30-add initial
assembly → `fillLevels`/`correctLogs` + the four fill{Fore,Back}casts passes,
emitting the fact grammar of
`validation/reference/SeatsWkExtractionProbe.java` (status, the three
`SeatsResults` domains, the init/final decomposition rows in the fixed
`ComponentType × ComponentInformation` enumeration) line for line.

```cpp
kalos::tramo_seats_model_request req;   // same request the 24-A/24-B units take
auto x = kalos::seats_extract_wk(req);
// x.facts()  - "status ok" | "status error:<class>[:<msg>]", then (ok only)
//              "dom actual|backcast|forecast n N start <year> <pos>", then
//              "init <Type> <Info> n N start <year> <pos> vals <%.17g ...>",
//              then the final rows. Row grammar: " vals " is literal, an
//              EMPTY item prints n 0 with a trailing space after vals.
```

## Effective extraction model

Read `result.effective_model` after `seats_extract_wk`, or
`fit.decomposition.extraction.effective_model` on a TRAMO/SEATS fit.
It contains the final validated SARIMA parameters, including any
replacement and refit, for either component estimator. The TRAMO estimates
remain in the preprocessing result. No second validation is needed.

| Result field | Meaning for a successful extraction |
| --- | --- |
| `parameters_cut_off` | At least one validation changed the parameters, including clipping roots or dropping a trailing zero. |
| `model_approximated` | The retry loop replaced the SARIMA model. |
| `noisy_model_used` | The aggregate required additional white noise. |
| `model_changed` | As before, true if either replacement or added noise occurred. A cutoff by itself leaves this flag false. |

The flags can overlap. A failed extraction returns an empty optional and
false flags. Inspect the extraction status before interpreting them.
The historical fact lines are unchanged.

The model's `orders()` returns `p, d, q, bp, bd, bq`. The `phi`, `theta`,
`bphi` and `btheta` vectors use the input polynomial convention.
`period`, `mean_correction`, `log` and `innovation_variance` describe the
model used for extraction. If Noisy mode added noise, the aggregate is
the reported SARIMA plus independent white noise. Its added variance
`noise_variance` is measured on the unit-innovation scale before multiplying
by `innovation_variance`. All other extractions have zero added variance.

For example, the quarterly UK gas level fit has an ordinary MA estimate
near −0.999994. The default SEATS validator uses −0.95 for extraction,
so `parameters_cut_off` is true and `model_changed` is false.

## Input and innovation variance

The frequency must be 4 or 12 and must match the validated model period.
The start month must identify the first month of a period. Quarterly
starts therefore use January, April, July or October.

Supply a nonempty series of finite observations. A log transformation
requires strictly positive observations. Both Burman and Kalman extraction
check these inputs before decomposition.

Supply a finite, nonnegative `innovation_variance`. Positive values specify
the variance directly. Zero asks SEATS to estimate the variance using the
supplied SARIMA parameters. Estimation requires at least three years of
observations and positive residual degrees of freedom.

1. Apply the requested log transformation and regular and seasonal
   differences. With period `s`, the effective length is `n = N - d - s * bd`.
2. Evaluate the concentrated likelihood at the original coefficients,
   before root clipping or dropping zero terms. With mean correction,
   fit a constant on the differenced series. For seasonal orders above
   one, use the same sparse polynomials as the JD+ 3.9 decomposition.
   The declared orders still determine the filter dimension and divisor.
3. Use `SSQ / (n - p - bp - q - bq)` for the innovation variance. The
   supplied-model calculation deducts only the AR and MA orders. A
   replacement model that requires re-estimation uses its own refit
   degrees of freedom.

Invalid samples, failed likelihoods and nonpositive residual degrees of
freedom raise `std::invalid_argument`. This last guard rejects a negative
or infinite variance that JD+ 3.9 can emit for an overparameterized
supplied model. An exact fit can have zero residual
sum of squares. Its standard errors are zero and the variance diagnostics
are unavailable.

## Component extraction

By default, SEATS uses Burman filters. Setting `components_method` to
`kalman_smoother` selects exact diffuse smoothing over the independent
trend, seasonal and irregular state blocks. A mean correction adds a
diffuse direction to the trend. Forecasts and backcasts are extensions
without observations. Standard errors are scaled by the effective innovation
variance. Only the Kalman component payloads use a numerical tolerance
(1e-8 absolute in the pinned corpus). Burman retains its binary64 checks.

For integrated models with mean correction, JDemetra+ 3.9.0 can report
unstable Kalman standard errors near the start of the series when backcasts
are requested. On AirPassengers with an airline model, MA coefficients
−0.45 and −0.35, innovation variance 13 and mean correction, the first
trend standard error changes from 1.80014 with no backcasts to 69.0942
with 24 backcasts. The native smoother conditions early signals directly
on the observations. It preserves the no-backcast value across these
extensions because the backcasts provide no new observations.

If the component spectral minima sum to a negative number, Noisy mode
adds white noise and factors the adjusted aggregate before extraction.
Legacy mode retries up to ten decompositions, including the original model.

When a monthly (0,1,q)(0,1,BQ) model with q at most one needs approximation, the toolkit keeps its ordinary MA
coefficient and chooses a seasonal MA of −0.2 if the negated ordinary coefficient
is strictly between 0.36 and 0.7, or −0.1 otherwise. An absent or zero ordinary
coefficient produces q=0. The same model recurs at every subsequent retry, so
a second failed decomposition determines the terminal failure. The extraction
uses the original observations, mean setting and innovation variance.

For a mean-free (2,1,0)(1,1,0) model the Legacy seasonal approximation
replaces the seasonal AR with a seasonal MA. The estimator applies the
configured level or log transform to the SEATS input, starts from
Hannan–Rissanen, and fits the three free parameters at precision 1e-7.
The innovation variance is residual SSQ divided by effective observations
less four (three coefficients and variance). The validator then applies the
configured parameter cutoff before the next decomposition.

## Mirror-status rows (data, not refusals)

A decomposition that came back null under mode None is the kernel's
SeatsException BEFORE estimation: the unit emits exactly
`status error:jdplus.tramoseats.base.api.seats.SeatsException:Invalid
decomposition` and no dom/init/final rows (x_stab_none). Mid-run JVM aborts inside the mirrored region are likewise
status rows — probe-observed classes: the prediction-error sink's
`jdplus.toolkit.base.api.eco.EcoException:Negative variance` (x_ar3,
x_stat_ar3), `NullPointerException` (unconditional WKE adds fed by a skipped
null component), `MatrixException`, `DemetraException`, and
`IllegalArgumentException:wrong dimensions` — always terminal (no dom/init/
final follow-up, pinned by the corpus).

## Two innovation variances (pinned, easy to get wrong)

`BurmanEstimates.initModel` reads `ucm.getModel()` — the **UcarimaModel's own
model** (`d model var`, 1.0 on every corpus path): it scales the MA
polynomial, divides the g numerator, and seeds the LU/ExactFc series model.
The WK stdev scaling `innovationStdev` is instead
`Math.sqrt(SeatsModel.getInnovationVariance())`, using the supplied or
estimated variance. The `x_var0` example estimates 18.268477694585233
from the 96 observations of series A with a mean correction.
The bm goldens never separate the two (their model iv is always 1.0), so both
wiring points are pinned only by this corpus (x_wn, x_seasonal).

## PED sink (ExactFc)

`ExactArimaForecasts.fcasts` attaches a fresh `PredictionErrorDecomposition
(false)` per call; the mirrored `CkmsFilter.process` loop saves
(error(i), pre-update variance) before every `update(i)` (no missing values
on the ported domain). Only the throw behaviour is live (the Burman path
never reads the accumulated values): `ResidualsCumulator.add` /
`DeterminantalTerm.update` reproduce the dcmpg/dcmpl comparison flavours and
raise `eco_abort` ("Invalid variance" / "Negative variance") or
`demetra_abort` — surfaced as status rows above. No xf/bm golden case
triggers the sink (8321 checks unchanged).

## Capture and corpus

`validation/reference/SeatsWkExtractionProbe.java` (public entry points:
the real `SeatsKernel.process` with the toolkit default wiring; `%.17g`
Locale.ROOT doubles) driven by `capture-seats-wk-extraction.R` (rJava,
OpenJDK 21); 36 cases captured twice with byte-identical csv output under
`validation/evidence/native/seats-wk-extraction/` (`cases.csv`,
`inputs.csv`, `model-facts.csv`, `model-events.csv`, `SHA256SUMS.csv`).
`tools/gen_seats_wk_extraction_golden.py` harvests the replayed subset
(status/dom/init/final rows + request echo + series + start) into
`tests/jvm_seats_wk_extraction.h`; `test_seats_extract_wk` replays all 36
cases, including the quarterly case, the zero-variance estimate, the
classical airline retry and the degenerate fixMa MatrixException. CTest also
runs `verify_seats_wk_extraction` directly against the CSV files.
The archived case description for `x_var0` records the former refusal.
Its original JD+ result rows now participate in both checks.

On Apple silicon with Java 21, set the following options before starting
R to reproduce the archived SEATS extraction files.

```sh
export JAVA_TOOL_OPTIONS="-XX:+UnlockDiagnosticVMOptions -XX:DisableIntrinsic=_dexp,_dlog,_dcos"
```

Disabling only the exponential and logarithm intrinsics left differences
in `x_tpl_zero`, `x_cut_bq2` and `x_fail_airline_nod`. Disabling the cosine
intrinsic as well reproduced the four archived CSV files byte for byte
and passed all 144 checks. The broader portable profile that also disables
`_dpow`, `_dsin` and `_dtan` gave the same result.

Eight boundary requests cover both adjacent floating-point values at 0.36 and
0.7, an interior value and an absent ordinary MA. Each reproduces the adjusted
endpoints and all components of the replacement model. To regenerate the small
oracle, compile `SeatsAirlineApproximationProbe.java` together with
`SeatsWkExtractionProbe.java` using the same locked 3.9.0 jars and Java 21.0.11
x86-64. Run its main class twice with
`-XX:+UnlockDiagnosticVMOptions -XX:DisableIntrinsic=_dexp,_dlog` and compare
standard output with `validation/evidence/native/seats-airline-approximation/thresholds.csv`.

## Facts this unit deliberately does NOT emit

The k.* kernel surface and kevt rows (record-only), the v./model/d/cmp/r
blocks (owned by the 24-A/24-B units), the `CalendarEffect` columns (never
present on the ported domain), and every `dom` row when a status error
aborted the run.

## 24-D extraction result for pipeline assembly

The pipeline consumes the initial and bias-corrected decompositions already
returned by the JVM probe. The structured C++ entry points on
`seats_extract_wk_result` are `initial_components()` and `final_components()`.
Each returns the present component series in the probe's component/information
order. Each row identifies its component, information kind, calendar start
(year and one-based month), and original binary64 values. A present row with
zero observations retains its calendar. A missing row is omitted. An extraction
error returns two empty decompositions and its existing status. Request
refusals still throw.

The comparator is the existing double-captured 36-case WK corpus. The exit
gate requires the ordered keys, dates, lengths and every value of both views
to match the JVM rows, with the same status/refusal decisions. Standard
deviations here describe conditional extraction uncertainty. The
`TwoStepsDecomposition.merge` result has a different set of rows and has its
own later gate.

## Native WK diagnostics

The extraction result also contains `wk_diagnostics`, independent of the
historical fact lines. Its three tests correspond to JDemetra+ 3.9.0
`SeatsTests`, `WienerKolmogorovDiagnostics` and `BartlettApproximation`.
Each exposes the sample size, estimate, theoretical value, standard error
and two-sided normal p-value. Use the initial, in-sample, model-scale
components and the effective SEATS innovation standard deviation. Forecasts,
backcasts and bias-corrected product finals do not enter these tests.

Apply the unit-root filter of each final stationary WK estimator and
center each filtered sample independently. Scale its sample second moment
by the innovation variance. The correlation uses the end-aligned overlap
without recentering. Compute the theoretical moments and Bartlett errors
from the estimator filters, truncating unbounded tails at 1,000 lags.
A present zero-energy component yields an undefined sample correlation
and a zero p-value, as in JD+. Absent components give `unavailable` tests.
A failed diagnostic calculation is reported as `numerical_failure` and
leaves the decomposition and independent tests usable.
