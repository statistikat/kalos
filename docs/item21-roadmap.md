# Item 21 roadmap — automatic X-13 preprocessing and selection

Planning decomposition of item 21 (automatic preprocessing: transformation
decision, outlier detection, differencing, ARMA identification, estimation
control, regression-variable tests) into deliverable slices on top of the
qualified Kalos kernels. Every stage below is grounded in the pinned rjd3
3.9.0 bytecode (`jdplus-x13-base-core`, `jdplus-toolkit-base-core`,
`jdplus-sa-base-core` 3.9.0, `javap -p -c` dumps under the analysis tree);
evidence is cited as class::method. Nothing here is implemented — this is
the plan, its dependency order, its per-slice commit boundaries, and the
decision boundaries that need maintainer sign-off before their slices
start. The pinned reference for end-to-end checks remains the fast entry
`jdplus.x13.base.r.X13.process` already used by the 22c fit captures.

## The pinned master pipeline

`jdplus.x13.base.core.x13.regarima.RegArimaKernel.process(TsData,
ProcessingLog)` is the master sequence:

1. `IModelBuilder.build` (`X13ModelBuilder.build`): spec decoding into a
   `ModelDescription` — `initializeArima` (d/D from spec), `initializeMean`,
   `initializeTradingDays`/`initializeHolidays`/`initializeEaster`/
   `initializeOutliers`/`initializeUsers`/`initializeInterventions`/
   `initializeRamps` (AO/LS/TC/SO factories registered with the `regeffect`
   attributes the 22c M3c seam already consumes), `AverageInterpolator`
   missing handling, `initializeTransformation` (Log/None + LoP adjust).
   A null result is the log's `initialization failed`.
2. Critical value defaulting (`process`): `AmiOptions.getVa() == 0` →
   `X13Utility.calcCv(n)` = `max(2.8, CriticalValueComputer.
   advancedComputer()(n))`; stored as `va0`/`curva`.
3. `calc(RegSarimaModelling)`, the automatic-identification driver
   (log `regarima` → `automatic model identification` → `round 0`):
   - log-transform sanity: `isLogTransformation` and any value ≤ 0 →
     error `can't apply log transformation 'some obs. are <= 0'`;
   - **fully-specified short-circuit** (`isFullySpecified`: no
     transformation, outliers, auto-model, checkMu or calendar/easter test
     modules) → `FinalEstimator.estimate` + `build` only — this is the path
     the restricted fit (22c) qualified around;
   - `ILogLevelModule.process` (log/level decision, stage T below);
   - `regAIC` record, `checkMu(m, 1.96)` (mean test);
   - `IOutliersDetectionModule.process(m, va)` (stage O),
     `RegSarimaModelling.estimate(precision)`;
   - `RegressionVariablesTest.process(m)` (stage R);
   - auto-modelling branch: `ModelController(0.95)` snapshot compare,
     `IAutoModellingModule.process` (stage M), `removeVariable` +
     `clearEstimation` + re-estimate, second `regAIC` and second
     `outliers.process`;
   - `pass2` gate (ModelController measures: `getLjungBoxTest().
     getPvalue()`, `getRvr()`, `getRTval()`; bytecode threshold constants
     0.95, 0.75, 1.0126582278481011, -0.82 on `phi(1)`), `redoEstimation`,
     `checkUnitRoots`, `checkMA`;
   - final mean rule (log `2.5` branch on `isMean`) and the `2.8` floor
     re-entering the outlier critical value (`Math.max(2.8, ...)` before
     the final `FinalEstimator.estimate`);
   - `lastSolution` + `RegSarimaModelling.build()` → `RegSarimaModel`.

Modules are assembled by `X13SpecDecoder` from the `RegArimaSpec`
(LogLevelModule/DifferencingModule/ArmaModule/AutoModellingModule/
OutliersDetectionModule/MeanController/FinalEstimator + the sa-core
calendar/easter/automatic-TD modules). Kalos' job for item 21 is to
reproduce this decision pipeline natively. The 22c seams
(`x13_preadjust`/`x13_restore`) and `x13_fit` already sit at its output:
whatever `calc` produces as the final `ModelDescription` + estimation
feeds the qualified allocation and X-11 stages unchanged.

## Stages

Stage ids are stable names for the slice sequence below. "Consumes" lists
qualified Kalos units; "new" lists primitives this stage needs that do not
exist yet.

### T — transformation decision (log vs level)

Pinned: `jdplus.sa.base.core.regarima.LogLevelModule.process` (+ its
generic twin `jdplus.toolkit.base.core.regsarima.ami.
GenericLogLevelModule`). Inputs: series + current `ModelDescription`.
Sequence: any value ≤ 0 → levels (`negative values, levels are chosen`);
optional outlier preadjustment through `RobustOutliersDetector` and LoP
`setPreadjustment` (Builder `preadjust`, `outliersCorrection`, precision
default 1.0E-7); estimate the level model (`ModelDescription.estimate`
with `DemetraUtility.processor(false, precision)`), then the log model
(`copyOf` + `setLogTransformation(true)`), remove `lp` when adjusting;
record `LogLevelModule$Info(aiccLevel, aiccLog, diff)`; choose log iff
`aiccLog − aiccLevel ≤ thr` with Builder default `aiccdiff = -2.0`
(`isChoosingLog` compares the stored `aiccDiff`); failure path `log/level
failed` keeps levels. Outputs: log flag + both estimations (the chosen one
stays in the modelling).
Consumes: `sarima_regression_likelihood`, `sarima_innovations`/
`diffuse_innovations`/`stationary_innovations` (fixed likelihoods),
`optimize_arma_objective`, `preparation` (windows/transform). New: AICC
derivation from the concentrated likelihood statistics (the
`LikelihoodStatistics.getAICC` form), a level-vs-log compare driver, and
(if the preadjust variant is in scope) `RobustOutliersDetector` staging.
Sign-off: promote −2.0 as the comparison threshold; whether the default
`rsa*` product behavior pre-adjusts before the comparison.

### O — outlier detection scoring and the TsOO loop

Pinned: `jdplus.x13.base.core.x13.regarima.OutliersDetectionModule.process`
(log `outliers selection`, `make(desc, cv)` →
`jdplus.toolkit.base.core.regsarima.ami.ExactOutliersDetector`; selected
outliers re-added as `Variable`s with `attributes()` — the `regeffect`
vocabulary the M3c seam already pins — then `clearEstimation`). The loop
(`ExactOutliersDetector.process` = `estimateModel` + `execute`):
`SingleOutlierDetector.process` scans candidates; `|getMaxTStat()| > cv` →
`addNewOutlier(getMaxOutlierType(), getMaxOutlierPosition())` +
re-estimate; else drop the last added outlier and re-estimate; bounded by
`round < maxRound` and `outliers.size() < maxOutliers`; `verifymodel`
failure forces an extra re-estimate. The scanner is
`jdplus.toolkit.base.core.regarima.outlier.ExactSingleOutlierDetector
(RobustStandardDeviationComputer, ArmaFilter, ResidualsComputer)` over
`PeriodicOutlierFactory` (AO/LS/SO) + `TransitoryChangeFactory(rate)`
(TC; `OutlierSpec.DEF_TCRATE` — the 0.7 seen in the api bytecode);
`setBounds`/`exclude` implement the span window; `OutlierSpec` carries
`lsRun`, `method`, `defaultCriticalValue`, `maxIter`. Critical values:
`CriticalValueComputer.advancedComputer` (constants 1.96, 2.0,
12.566370614359172, −0.5, 0.05, 3.3, 0.0025, 4.3) clamped by `calcCv =
max(2.8, ·)`.
Consumes: `sarima_regression_likelihood`, `arma_residuals` /
`sarima_complete_residuals`, the state-space likelihoods,
`optimize_arma_objective` (re-estimation inside the loop). New: robust
standard deviation computer; residual `ArmaFilter` staging (exact-residual
t-statistic machinery); outlier column factories for AO/LS/TC/SO (the
22c fit vocabulary, generator side); single-outlier scan with candidate
t-values; the TsOO loop driver; both critical-value computer forms.
Sign-off: `method` (RegARIMA vs simplified), TC rate default, `lsRun`,
`maxIter`/max-outliers policy, and the default critical-value rule
(spec `defaultCriticalValue` vs `calcCv(n)` floor 2.8).

### E — estimation control

Pinned: `jdplus.toolkit.base.core.regsarima.RegSarimaComputer` (implements
`IRegArimaComputer`; `PROCESSOR` constant, `DEF_EPS`, `DEF_INTERNAL_EPS`,
Builder defaults `eps = 1.0E-7`, `feps = 1.0E-4`, `ml`/`mt`/`cdf`/`fast`
flags, `StartingPoint`, `SsqFunctionMinimizer`; `tryUrpCancelling`/
`tryUrmCancelling` unit-root-cancellation passes with `UR_LIMIT`;
`finalProcessing`). Initializations:
`jdplus.toolkit.base.core.sarima.estimation.HannanRissanen` (+
`internal.HannanRissanenInitializer`, 1.0E-9 guard) and the Sarima
mappings (`SarimaMapping`, `SarimaMapping2`, `MultiPeriodicAirlineMapping`
for balanced/mixed options).
Consumes: the qualified fixed/diffuse likelihoods, `arma_objective` +
`optimize_arma_objective` (bounded fixed-order optimizer),
`arma_identification` (rank/degeneracy screening),
`arma_information`. New: the Sarima parameter mapping (free/balanced/
mixed factor sets), the SSQ minimizer driver with the two precisions, the
UR-cancellation passes, convergence/status records.
Sign-off: `ml`/`mt`/`cdf`/`fast` promotion (the promoted product
combination), `eps`/`feps` promotion, starting-point policy.

### F — differencing decision (d/D) and seasonality

Pinned: `jdplus.x13.base.core.x13.regarima.DifferencingModule` (Builder
`cancel`; unit-root tests via `Polynomial.mirror`/`roots` and
`Complex.abs`, `IRegArimaComputer.optimize/process` trial fits; threshold
constants 0.9, 0.16, 0.88, 0.17, 0.91, 0.89, 0.869, 0.136, 1.02, 0.002),
supported by `SeasonalityDetector`. `AutoModellingModule` re-enters this
stage through `IDifferencingModule$Info` (cancellation afterwards).
Consumes: `preparation` (differencing), the likelihoods (trial fits),
`arma_optimizer`. New: `SeasonalityDetector` reproduction, the d/D test
battery with its thresholds, cancellation rules.
Sign-off: this is a dense decision-threshold stage — the whole constant
set above is a spec-comparison-threshold sign-off before the slice.

### M — ARMA identification and refinement

Pinned: initial identification `ArmaModule` (`RegArimaUtility.
olsResiduals` + candidate enumeration through `ArmaModule$RegArmaBic`
(`getBIC`/`getSpecification`/`mergeInto`/`sort`), regularity/significance
constants 0.003, 0.0025, 0.0075, 0.01, 0.03, 0.0625, 0.25, sentinel
99999.0; Builder `balanced`/`mixed`/`estimationPrecision`) and refinement
`AutoModellingModule` (`SarimaComponent` add/remove steps with the −0.2/
−0.1 concentrated-likelihood thresholds, `UnitRoots.D`/`BackFilter`
residual recomputation, `RegArimaUtility.linearizedData`, comparison via
`jdplus.toolkit.base.core.regsarima.ami.AICcComparator`).
Consumes: stage E's estimation control, `arma_identification`,
`sarima_complete_residuals`, Hannan-Rissanen (stage E). New: the BIC
candidate search, the hill-climbing step engine (`SarimaComponent` form),
AICc model comparator, `ModelController` measure set (`LjungBox` with
`autoCorrelationsCount`/`hyperParametersCount`, `PeriodicLjungBox`
(0.5), rvr, rTval) feeding `RegArimaKernel.pass2`/`redoEstimation`/
`checkUnitRoots` (−0.82 `phi(1)`, 1.0126582278481011, 0.95/0.75)/`checkMA`.
Sign-off: the BIC/likelihood threshold sets and the pass2/checkUnitRoots
gates are decision boundaries; balanced/mixed promotion.

### R — regression-variable tests, mean, calendar

Pinned: `jdplus.toolkit.base.core.regsarima.regular.
RegressionVariablesTest` (Builder fields `tmu`, `ttd`, `tmh`, `ftd`,
`derived` — t-statistic and F-test cutoffs over the final estimation),
`MeanController.test` (1.0E-5 guard; `RegArimaKernel.checkMu` at 1.96 in
round 0; the final mean rule at 2.5 before `FinalEstimator`), and the
sa-core calendar modules (`CalendarEffectsDetectionModule`,
`EasterDetectionModule`, `AutomaticTradingRegressionModule` with
`AutomaticTradingDaysRegressionTest`/`...WaldTest`, the x13
`UserVariablesDetectionModule`).
Consumes: `arma_information` / asymptotic covariance (the
`LogLikelihoodFunction$Point.asymptoticCovariance` form the final
estimator already exposes), the qualified variable-column algebra of the
22c allocation contract. New: t/F decision records from covariance; the
trading-day/easter comparison drivers (later sub-slices).
Sign-off: p-value/t-statistic cutoffs (`RegressionTestSpec` defaults),
the 1.96/2.5 mean rules, whether calendar-detection modules are in
item-21 scope or a separate item.

21-I stage 1 (recorded 2026-11-28): the ATD machine
(`AutomaticTradingRegressionModule`, two-arm comparator + the LoP
preadjust-vs-column fork + per-round re-fires) is wired into the automatic
driver and replay-qualified against the frozen TD-only JVM battery —
contract "ATD step (21-I stage 1)", corpus
`validation/evidence/native/calendar-detection/`, pin test
`test_x13_automatic_td`. The easter battery landed as stage 2
(next ledger entry); the refusal-ladder extension is stage 3 and stays a
maintainer decision.

### Z — integration and qualification

Pinned: the `calc` round structure itself (round steps, `pass2`,
`lastSolution`), `X13SpecDecoder` module assembly, and the seam into the
qualified downstream: final `ModelDescription` → `x13_preadjust` →
`x11_selection_pass`/`x13_fit` → `x13_restore`. The forecast side is
already boundary-pinned (the {0,0} fixed-path domain and the
`ExactArimaForecasts` route of the fit contract): item 21 is exactly what
makes nonzero horizons reachable natively, and the M3-finale evidence rows
(`horizons.csv`) become the first cross-checks.
Deliverable: end-to-end captures replacing the fit's fixed coefficients
with the automatic decisions (full rsa0–rsa5c spec corpus), decision-trace
fixtures (stage records like the selection pass's), and the OLS/final
estimation through `FinalEstimator` (exact final derivatives +
asymptotic covariance + `FilterUtility.checkRoots`).

## Dependency order and recommended slice sequence

E is the numerical spine (T, O, F, M, R all re-estimate), so the
recommended sequence front-loads it even though the pinned pipeline *runs*
T/O first. One slice = one commit pair at most, following the standing
house gates (ctest growth, sweeps, OMP/serial/sanitized, manifest, status):

1. **21-A — estimation control core (stage E)**: Sarima mappings, Hannan-
   Rissanen initializer, SSQ driver with both precisions, UR-cancellation
   passes, status records. Largest single reuse of existing kernels.
2. **21-B — transformation decision (stage T)**: AICC forms + level/log
   driver (no preadjust variant yet). Needs E; sign-off list is small.
3. **21-C — outlier scoring (stage O)**: robust sd, residual t-statistic
   scan, factories, critical values; TsOO loop driver over a *given*
   estimation. Fixture: pinned `OutliersDetectionModule` outcomes.
4. **21-D — differencing decision (stage F)**: seasonality + d/D tests +
   cancellation.
5. **21-E — initial ARMA identification (stage M part 1)**: OLS-residual
   BIC candidates (ArmaModule).
6. **21-F — refinement and model comparison (stage M part 2)**:
   `AutoModellingModule.process` (linearizedData, differencing re-entry,
   one-tap re-differencing, ArmaModule.select, spec/mean comparison, airline
   fallback) — the roadmap's `SarimaComponent`/`AICcComparator` vocabulary is
   dead or stage-R code in the pinned 3.9.0 bytecode (see 21-F ledger).
7. **21-G — regression tests + mean rules (stage R)**.
8. **21-H — integration (stage Z)** — partial (slice 1: decision units):
   round structure, decoder-equivalent spec plumbing, final estimator,
   end-to-end qualification against double-JVM-captured full-process
   evidence, then the nonzero-horizon fit extension as the first consumer.

Calendar/easter/automatic-TD detection modules and user-variable
detection (`UserVariablesDetectionModule`) are deferred behind 21-H as an
optional 21-I: they are separable modules in the pinned decoder and do
not block the preprocessing spine.

## Maintainer decision list (sign-off before the owning slice)

| # | Decision | Stage |
|---|---|---|
| 1 | `RegSarimaComputer` flag promotion (`ml`/`mt`/`cdf`/`fast`) and `eps`/`feps` promotion | E |
| 2 | Starting-point policy (Hannan-Rissanen vs defaults) per call site | E |
| 3 | Log/level AICC threshold −2.0; pre-adjustment on/off for the decision | T |
| 4 | Outlier method (RegARIMA vs simplified), type set, TC rate 0.7, `lsRun`, `maxIter`/max-outliers, critical-value default (spec vs `calcCv` floor 2.8) | O |
| 5 | d/D test thresholds (0.9/0.88/0.91/0.869 + 0.16/0.17/0.136 + 1.02/0.002) promotion | F |
| 6 | ARMA BIC thresholds (0.0025…0.25) and balanced/mixed promotion | M |
| 7 | pass2/checkUnitRoots gates (0.95, 0.75, 1.0126582278481011, −0.82) and Ljung-Box lag policy | M |
| 8 | t/F cutoffs for regression tests; mean rules 1.96/2.5 | R |
| 9 | Scope: calendar-detection and user-variable modules inside item 21 or separate | R/21-I |

The resolved 22b.3a sigma default (`legacy`, 2026-11-17) applies to every
re-estimation path that reaches the X-11 stages; no open default remains
there.

Stage E position recorded with 21-A.1 (2026-11-17): decisions 1 and 2 stay
pinned-behavior — no `ml`/`mt`/`cdf`/`fast` or `eps`/`feps` promotion and no
starting-point default. `estimate_sarima_fixed` keeps every control field a
required argument; pinned values (builder defaults 1e-7/1e-4, ml true, mt
false, cdf true, fast true) arrive from the call site, and the
HannanRissanen-dependent starts are explicit rejections until 21-A.2. The
PROCESSOR singleton (`eps = 1e-9`) is not adopted anywhere. No promotion
without a maintainer ruling.

Stage E completed with 21-A.2 (2026-11-17): all four starting policies are
delivered, still strictly as request data — `feps` is now numerically active
(the Multiple chains) but has no core default, the HannanRissanen builder
default is a supported value rather than a Kalos default, and the
initializer's `stabilize`/`useDefaultIfFailed`/`failifunstable`,
`biascorrection`/`finalcorrection` and the 1e-9 guard constant remain pinned
transcription constants, not configuration. The PROCESSOR `eps = 1e-9` is
qualified as a captured case value, still not adopted. Stage E is closed;
21-B consumes this seam.

Stage T position recorded with 21-B (2026-11-17): the log/level decision is
delivered as the qualified unit `decide_transformation`
(contracts/transformation-decision-contract.md). Decision 3 stays open — the
AICC comparison value arrives as required request data (the decoder-pinned
`-2.0` is a captured call-site value, never a core default), and the default
`rsa*` pre-adjustment-on-decision stays undecided: this slice transcribes
only the pinned `preadjust = None, outliersCorrection = false` call site
(the preadjust/outlier pre-fit staging belongs to stage O's slice). No
fit seam is wired. Two corpus fixtures (`reflected_level`, `seasgrowth_log`)
show the pinned LM and the qualified replay selecting different local
basins through the discrete Multiple alternate-start sign; the decision bit
stays pinned there and the landing is qualified — a future 21-A replay-
fidelity pass should start from those fixtures.

Stage O position recorded with 21-C (2026-11-17): the scoring/selection layer
is delivered as the qualified units `scan_outlier_candidates` and
`detect_outliers` over the new warm re-entry `optimize_sarima_from`
(contracts/outlier-scoring-contract.md). The slice stays inside the "score
and select over a given estimation" boundary: outlier fixing into specs and
the preadjust staging remain with 21-H. The pinned call-site values
(`X13Utility.processor(true, 1e-7)`, cv via `calcCv(n)`, monthly tcrate 0.7,
decoder maxRound/maxOutliers 50/30) are captured corpus facts, still not
promoted to configuration. One behavioral deviation is documented and swept
(the `getMaxTStat` sentinel escape); driver final fits are qualified inside
a flat-valley basin band whose noise was verified as basin, not surface,
difference.

Stage F position recorded with 21-D (2026-11-18): the d/D decision is
delivered as the qualified unit `decide_differencing`
(contracts/differencing-decision-contract.md). Decision 5 stays open — the
whole threshold set (0.9/0.88/0.91/0.89/0.869 + 0.136/0.15/0.16/0.17/0.19/
0.25 + 1.02/1.12/1.005/0.002 and the two t-tables) stays pinned transcription
constants and every module scalar is required request data (the decoder
call-site values, including the JVM-computed reciprocals of `DEF_UB1/DEF_UB2`,
arrive from the call site). The slice consumed two new pinned seams: the raw
Hannan-Rissanen pipeline (whose 21-A.2 public wrapper is unchanged in shape)
and the `EstimationSolver::PinnedLevenbergMarquardt` solver seam over the
bit-exact deviances machine — BFGS stays the default and the 21-A/B/C corpora
are untouched by it. Evidence for the sign-off: the corpus replay reproduces
all 39 decisions exactly and every banded landing quantity bit-identically;
the only measured drift is the step0 root-scan pair in `m_i2_144` (3.2e-5 /
1.31e-4, banded at 2e-4). `SeasonalityDetector` and the fit-seam wiring stay
with 21-H.

Stage M part 1 position recorded with 21-E (2026-11-18): the initial ARMA
identification is delivered as the qualified unit `identify_initial_arma`
(contracts/initial-arma-identification-contract.md) — the OLS-residual cursor,
the three-stage (bp, bq)/(p, q)/(bp, bq) RegArmaBic enumeration with the mixed
gate and the bd clamp, the pinned sort/merge, and the eleven-rule BIC-margin
refinement, composed on the 21-C candidate chain (design-free HR +
PinnedLevenbergMarquardt, BIC2 with k = parameters + 1, no mean: the pinned
`RegArimaModel$Builder` never stores its mean field). Decision 6 stays open —
the decoder call-site module state (modelsCount 5, maxP/maxQ 2, maxBp/maxBq 1,
balanced false, mixed true, eps 1.0E-7, the stored-never-read
acceptWhiteNoise) stays transcription constants and required request data.
Evidence for the sign-off: the double-captured JVM corpus (72 cursors, 1908
candidate cells, 288 select runs, byte-identical across two JVM processes)
replays with 0 failures — every decision, enumeration slot, cursor and panel
set exact; 1858 checks bit-exact; the 29 banded checks are the documented
basin/drift classes around the 21-A.2 HR 1-ulp start band, none of which
moved a decision. The refinement hill-climb, SarimaComponent/AICc comparison
and the round-structure wiring stay with 21-F/21-H.

Stage M part 2 position recorded with 21-F (2026-11-18): the refinement and
comparison stage is delivered as the qualified unit `refine_arma_model`
(contracts/arma-refinement-contract.md). Bytecode resolution first: the
planned `SarimaComponent` hill-climb + `AICcComparator` -0.2/-0.1 margins are
dead or stage-R code in the pinned 3.9.0 jars (`SarimaComponent` has zero
users; `AICcComparator` is used only by the calendar/TD modules) - the live
stage is `x13.regarima.AutoModellingModule.process`, transcribed here on the
21-D decision unit and the 21-E `select_arma_orders` seam (21-E refactored to
expose it). Key pinning finding: `UnitRoots.D(n)` is the single tap
`1 - B^n`, not `(1 - B)^n`, so the module re-differences the linearized data
with `(1 - B^d)(1 - B^P)^bd` - genuinely different from the 21-E cursor
filter at d = 2 (exercised by the `m_i2_d2*` corpus cases). Decision 6 stays
open: both module states arrive as required request data (decoder
`readAutoModel` values). Evidence for the sign-off: the double-captured JVM
corpus (23 cases - 21 normal, 2 genuine airline-fallback runs - byte-
identical across two JVM processes) replays with 0 failures: linearized data,
re-differencing filter, differencing quadruple and all 21 t-statistics bit-
identical, every spec/mean/changed decision and panel slot exact, 86/105
panel cells bit-exact with the 22 remaining in the documented 21-E
tight/basin/drift bands (worst dBIC2 7.9e-06, none moving a decision). The
round-structure wiring stays with 21-H.

Stage R position recorded with 21-G (2026-11-19): the live stage-R decision
machines are delivered as the qualified unit trio `run_regression_variable_tests`,
`run_mean_controller` and `final_mean_rule_adds_mean` with the bit-exact
statistics machine behind them (contracts/regression-tests-contract.md).
Scope resolution first - the slice NOTE's two candidates are both not stage R
in the pinned 3.9.0 bytecode: user-variable elimination never enters
`RegressionVariablesTest.process` (its three filters are isTradingDays/
isLengthOfPeriod/isMovingHoliday; user detection is the separate
`UserVariablesDetectionModule`, dead on the default decoder path and deferred
to 21-I), and the outlier-fix integration is stage O/round structure (21-H);
what is live and is qualified here is the decoder-built
`RegressionVariablesTest` (both `regressionTest0`/`regressionTest1` shapes),
the `MeanController` checkMu machine and the kernel's final mean rule. Key
pinning findings: the decoder never calls `tdJointTest`, so the
`FRegressionTest` constructor branch is dead at every pinned call site (the
unit rejects it fail-closed); the final meanTest runs at 1.0 while the initial
runs at 1.96; the TD pass gives failing multi-column variables a derived
second life (`DerivedRegressionTest(t, ml = true)`) and both passes gate the
batch removal on all-fail-or-none, with the preadjustment reset firing only
inside that gated branch on adjusted descriptions; `MeanController` constants
1.96/1.6/2.5 and the 1.0E-5 mean-added guard are transcription constants, the
estimations themselves are request data at the 21-H boundary. Decision 6
stays open - every cutoff and module scalar is required request data.
Evidence for the sign-off: the double-captured JVM corpus (18 cases,
byte-identical CSVs across two OpenJDK 21 processes) replays 494 checks with
0 failures and no tolerance tiers - every statistic bit-identical, every
decision exact - and the 56th ctest suite isolates the gate, reset and
derived-rescue branches the corpus reaches only in combination; ASan/UBSan
clean on both the unit and the sweep. The round-structure wiring, the
`ModelController` rtval computation and the mean-added estimation stay with
21-H; user-variable detection stays with 21-I.

Stage Z position, slice 1 recorded 2026-11-19: the three remaining JVM
decision units are delivered qualified - `special_functions` (the JVM's
chi-square p-values: `SpecialFunctions`' regularized incomplete gamma with
its continued-fraction / asymptotic-expansion split at x = 150 and the
positive-termination rule, plus `ChiSquareTest`; 2261 JVM-pinned rows
replay with 0 failures, all bit-exact, including the 46 rows where the JVM
throws), `arma_diagnostics` (regres's acf via `AutoCovariances`,
`LjungBox.calcLbLength`/`test`, `TestsUtility.calcResidualStatistics` and
the `ModelController.accept` rule; 1637 JVM-pinned rows exact, the 58
`df <= 0` JVM throw cases pinned as throws) and `final_estimator`
(regres's test cascade with the checkRoots promotion rules; `check_roots`
pinned verbatim from `FilterUtility` into `kalos::detail`, 584 JVM-pinned
rows exact, plus the 16-case cascade truth-table suite). Pinning findings:
`AutoCovariances.autoCovarianceNoMissing` divides by n (not n - lag) -
the acf and the Ljung-Box variance therefore use `sum/n` and
`gamma[k]/n`, both confirmed bit-exact against the JVM; the JVM's
`Polynomial.getCheckRoots`/`getComplexRoots` are Random-seeded
nondeterministic upstream (documented in
contracts/regression-tests-contract.md) while `FilterUtility.checkRoots`
is the deterministic surface and is what the decision machines route
through; `Polynomial.checkRoots` at degree >= 3 is Random-seeded and is
guarded fail-closed in the wrapper. The shared mlj evaluation engine
(Hannan-Rissanen ACVF and the two Ljung-Box recursions, the ARMA filter
utilities and the sarima polynomial expansion extracted verbatim from
`SarimaItem.computeAuto`) moved from `outlier_scoring.cpp` into
`src/mlj_engine.hpp` unchanged - 21-C's sweep re-verified 98/98 and its
suite 24/24 after the move. The round structure (`ModelController`/
`OutliersDetectionModule` loops, `ar_autom`/`regtest`/`mod_arma`), the
final `estimate()` loop and the end-to-end qualification against the
double-JVM-captured full-process evidence continue in the following
slices of 21-H.

Stage Z position, slice 2 recorded 2026-11-19: the integration contract
landed - [x13-automatic-pipeline-contract.md](contracts/
x13-automatic-pipeline-contract.md) pins the automatic-spec seam (a
distinct `x13_automatic_fit` request/result pair reusing the qualified
fit composition downstream, the fixed path untouched), the current-jar
`RegArimaKernel.calc` order with its per-step unit map, the estimation
adapter call-site table (Bfgs stays the core default; the pinned-LM
footprints stay inside the qualified units), the chained
decision-record vocabulary, the outlier round vocabulary and the scope
envelope with its fail-closed matrix (monthly, horizons {0,0}, four
modes, 21-I deferrals). Pinning resolutions: `SeasonalityDetector` is
dead in the current jar - the interface has zero callers and zero
implementors in the `cur/` dumps of the live pipeline (same resolution
as the 21-F `SarimaComponent` finding), so the roadmap's "backed by
SeasonalityDetector" dependency is void; the landing CL-statistics
producer is the 21-C-sweep recipe (basin tiers, gap G2 recorded). Two
gates ahead of the driver code: **G1** the final-information producer
(`NumericalDerivatives` stencil -> information -> pinned inverse behind
`final_estimator_test`, golden qualification required, never
implemented) and **G3** the LS `regeffect` pairing pin-verify. The
slice sequence for the remainder: 21-H.0 (final-information unit),
21-H.1 (driver), 21-H.2 (end-to-end oracle). Decision 7 stays open on
the pass2/checkUnitRoots constants (request data); nothing promoted.

Stage Z position, 21-H.0 recorded 2026-11-19: **G1 closed** - the
final-information producer landed qualified as
`kalos::final_information` (contract
[final-information-contract.md](contracts/final-information-contract.md)).
The double-JVM corpus (27 cases / 362 distinct stencil nodes, byte-identical
across two intrinsic-disabled JVM processes; the probe replays the pinned
tail at the estimator's own Point and aborts on any bit deviation, so est
rows certify tail == estimator) replays bit-exactly through ctest
`test_final_information` (#60): the deviance callback is the raw-bit node
table itself, so a lookup miss or an uncovered node is stencil drift, and
status, fx, the post-checkepsilon epsilons, gradient, hessian, score,
information, covariance and diagonal match bit for bit in the OMP and
serial lanes; ASan/UBSan clean. The sweep
(`tools/verify_final_information.cpp`) re-verifies the corpus from the csv
files: 266 checks, 0 failures, plus kernel gates on the qualified domain
(est-row converged-point ssq 8/8 bit-exact, rejected-point rejections 5/5)
with node-level kernel agreement tallied (283/376). Pinning findings: the
stencil branch is `NumericalDerivatives(point, false)` (`checkAll` from the
`IFunctionPoint` default), whose `checkepsilon` probes the whole vector
through `checkBoundaries` (explaining eps-zeroing at points sitting on a
limit and the all-zero-eps single-node rows); `SymmetricMatrix.inverse`
deep-clones for Cholesky and its MatrixException catch decomposes the
ORIGINAL argument (`CroutDoolittle.decompose` mutates only its `toArray`
copy, so neither branch touches the caller's matrix); `lcholesky` at
tol = 0 throws iff `!(s > -tol)` (NaN passes the guard, the `s < tol`
branch is dead), and `Constants.getEpsilon = 1.1102230246251565E-16`
governs the Crout pivot with the same NaN-passthrough. Recorded for
follow-up (outside the 21-D.2 kernel domain, not gated): the pinned deviance
kernel drifts 1-2 ulp from the corpus stencil values at some +/-sqrt(eps)
nodes of the (0,1,1)(0,1,1)12 rows and structurally for the single bq = 2
row - the producer surface is bit-pinned against the capture regardless
(the replay table replaces the deviance source). Remaining: 21-H.1 (driver:
`CompoundMapping` design columns, round wiring onto
`final_estimator_test`), 21-H.2 (end-to-end oracle), G3.

Stage Z position, 21-H.1 recorded 2026-11-19: **the driver landed** as
`kalos::x13_automatic_fit` (`src/x13_automatic.cpp`, contract
[x13-automatic-pipeline-contract.md](contracts/x13-automatic-pipeline-contract.md)
with its "Implementation-actual deltas at landing" section). **G3 closed**
by direct probe: `SaVariable.defaultComponentTypeOf` maps AO/TC/SwitchOutlier
-> Irregular, LevelShift -> Trend, SO -> Seasonal (pinning notes SECTION
15.1; the contract's LS/SO expectations superseded by the probe). The suite
`test_x13_automatic` (#60, 140 checks) gates the fail-closed matrix with
gate precedence, the throw matrix, the chain vocabulary/payload-mirror law,
the downstream composition, the final-record echo and bit-exact run-to-run
determinism; the full outlier search on the probe corpus (~230 s, ctest
timeout raised to 3600) runs once, its twin on the cheap shape carries
determinism. Engine fix found by the suite under ASan: the JVM
`MaLjungBox.calcg` psi-window bound (`q >= m_n + 2` ->
ArrayIndexOutOfBoundsException in the JVM, UB natively) now traps as a
`std::runtime_error` in `src/mlj_engine.hpp` and maps onto `failed:<stage>`
exactly where the JVM run returns null; no corpus case sits in range.
Gates: 61/61 ctest OpenMP + serial, 61/61 ASan/UBSan with the new suite
foreground-clean, all seven sweeps unchanged (39/11/27+10/4368/423/98/494)
plus final_information 266, manifest 140/112/184, migration 406.

**21-H.2 (2026-11-20) — the oracle machine landed; stage Z keeps one
open item.** The end-to-end JVM automatic oracle is in the tree
(probe + capture under `validation/reference/`, thirteen-case double-
captured evidence under `validation/evidence/native/x13-automatic/`,
generated golden header, oracle test #62 (ctest registers the
bit-identical pair quick+seas), full-corpus sweep tool). First
qualification run: ten of thirteen cases with bit-exact decision
chains, four measured display classes, and two cases (ao, noout) whose
round-0 ODM over-accepts at the scan's first-entry state — the JVM's
rejected-candidate t is not yet captured, so the next move is pinned
in the pinning notes 16.5: extend the probe event with the best
rejected |t| vs cv, recapture, re-pin the 21-C entry state against the
measured delta, then widen the registered set and close stage Z. The
oracle also found and this slice fixed four driver bugs (ODM retained
carrier, Ansley p=0 underflow, checkMu mean-on design mismatch, ODM
estimate-before-detect). See the contract's qualification section for
the tier tables and removal record.
- Build semantics (2026-11-20, dated IMPLEMENTATION_STATUS entry): the
  kalos target now pins `-ffp-contract=off` (PUBLIC; `/fp:precise` on
  MSVC) - the bit-exact JVM goldens are unfused IEEE and FMA-capable CI
  images (x86-64-v3, arm64) contracted by default; CI was never green
  (the same 17 tests red at every run since the workflow exists), the
  fix is bit-neutral locally and proven under `-march=x86-64-v3`.

**21-H.3 (2026-11-20) — stage Z closes: all thirteen oracle cases are
decision-bit qualified and ctest registers the full set.** The two H.2
residuals (ao/noout round-0 ODM over-accept, multi stage-grid) shared
one root cause, found by the H.3 probe scan-replay facts and fixed:
the driver's specification start was not the X13ModelBuilder airline
(0,1,1)(0,1,1). Three further transcription fixes landed with the
slice (JVM-surface AR/SAR export sign, the adjusted-log-likelihood
AICC with the transformation Jacobian over the estimation domain, the
golden generator's factory-index ODM pick translation), the measured
tier bands were re-qualified on all thirteen cases (contract tier
table), the scan-replay diagnostic family was recorded as
informational (probe-replay artifacts, root causes in the contract),
and the gate's `add_test` lost its case filter (62/62 both lanes with
the full oracle at 390 s). Oracle 4637 checks 0 failures; full sweep
71401 checks 0 bad; double capture byte-identical; sanitizer subset
clean. The pinning notes SECTION 18 carries the session record.

**21-H.4 (2026-11-20) — the nonzero-horizon route landed; the automatic
driver now drives arbitrary X-11 backcast/forecast horizons.** The
`initialStep` extension branch was ported as a faithful unit,
`kalos::arima_forecasts` (the `ExactArimaForecasts` consumer stack:
CkmsFilter steady-state filtering with the diffuse fast initializer, the
mean-correction fold and the JVM surface conventions; new
contracts/arima-forecasts-contract.md): the diffuse INIT state reproduces
the JVM post-initialize state ulp-for-ulp, the pinned unit probe lands the
airline forecasts within 3.3e-13 and an MA(1) bit. A reuse of
`forecast_information` was ruled out and rejected (different machine:
conditional endpoint prediction, not the CKMS filter trajectory). The
allocation seam takes the horizons (`X13PreadjustInput`,
`X13RestoreInput`): `a1a`/`a1b`, the extended `out` calendar with the
zero-ended outlier-column fills (LS/SO backward, TC forward with the
1e-15 cutoff — reg-column probe), the shifted first period into the X-11
pass and the split finals `d11a/.../d18b`. The horizon gate left the
automatic driver; the fixed fit keeps refusing (extended design not
representable at that seam). Four horizon captures (quick_h6, ao_b3,
multi_b3h6, so_h6; validation/evidence/native/x13-horizon, repro
byte-identical) qualify the route: decisions, `a1` and `d18`/`d18a`/`d18b`
bit-exact on all four cases (AR sign fix verified through the driver),
`a1a`/`out` ~1e-6, split finals ~1e-7, c17 ~1e-3, e2 at outlier positions
~2e-2 — the floor is the oracle's own landing-coefficient basin band
(measured 1.2e-4 at zero horizon), not the route. New ctest
`test_x13_automatic_horizon` (6459 checks, 0 failures) and
`test_arima_forecasts`; zero-horizon lanes untouched (oracle 4637/0). The
pinning notes kalos-21h4-pinning.md sections A–J carry the decode.

**21-I stage 1 (2026-11-28) — the CEDM ATD step landed; the automatic
driver now runs automatic trading-days detection.** The
`AutomaticTradingRegressionModule` is wired as a two-arm comparator
(`run_atd`): request data `automatic_trading_days`, `td_clustering`
(JVM option index, 0 = td2 .. 8 = td7), `td_leap_year`, `td_auto_adjust`,
`td_aicc_diff`, `td_estimation_eps`; firing anchors are the pinned calc
positions - `atd0` between the regAIC no-op and `checkMu(1.96)`, one
re-fire per round after the refine/AMI-removal block, skipped exactly when
the round is stable with `loop <= 1` (calc offsets 405-423). Each firing
records the JVM `AutomaticTradingRegressionModule.Info` payload (per-arm
observations/parameters/SsqErr/AICC on the Jacobian-adjusted likelihood,
winner index) as a chain entry. The preadjust-vs-column fork follows the
battery: a td win with `td_auto_adjust` sets the LoP preadjustment (the
JVM `lopTransform=LeapYear` bit, native `auto_calendar->preadjusted`),
otherwise the td block lands as regression columns ahead of the outlier
columns; a later RegressionVariablesTest group removal can demote the
preadjustment (`setPreadjustment(None)`, the 21-G unit semantics: TD units
tested jointly with `TRegressionTest(cval)`, `DerivedRegressionTest(1.96)`
fallback, LoP column width-1, mean test last). Three latent bugs, invisible
to the RSA2c-only replays, were root-caused and fixed at the caller:
the log-level test is calendar-aware (the decoder hands `Builder.preadjust
= autoAdjust ? lp : None` - the level branch estimates with [td, lp], the
log branch drops lp, a preadjustment folds the LoP factors into the data
with the sum-log Jacobian gain; the 21-B unit is extended with empty-safe
columns, byte-identical when empty), a Changed `outliers0` skips the
initial `regtest0` (calc 137-189; full-case chain pin 20 -> 19), and
`landing_statistics` folds the calendar columns before the outlier columns
(t-stat alignment on td runs). The refusal gate narrowed per the probe
spec's option (iv): calendar/easter/user flags refuse verbatim,
`automatic_trading_days` runs the machine; the wrapper table and the
rsa4/rsa5c envelope paths stay untouched. Evidence:
`validation/evidence/native/calendar-detection` (double-captured JVM
TD-only battery, 4 templates x {clean,tdeff,air}, all twelve captures
byte-identical modulo the timing line; native Tier-1 replays; the javap
decode set; generated tables). Replay qualification: ATD arm selections
exact on every paired firing of all nine cases, the preadjust fork exact
9/9, final states exact-or-ulp (<= 10 ulp) on `td2noe/{tdeff,air}`,
`td7noe/tdeff`, `td2noadj/air`, both rsa3 baselines unmoved; the
`td7noe/air` and `td2noadj/tdeff` refine/AMI ODM-boundary residuals
(mid-round re-fire states differ, every decision bit matches - carried to
stage 2) and the pre-existing 21-H clean-corpus gap (degenerate variance;
reproduced by the HEAD-source binary, not TD-related) are pinned as native
baselines, never as JVM claims. Lanes: ctest 102/102 Release+OpenMP and
102/102 serial; new pin test `test_x13_automatic_td` (209 checks,
generated golden, pinned-decision margins >= 0.1); the ASan+UBSan
estimation/automatic neighborhood is 5/5 with zero sanitizer diagnostics
(strict direct rerun, `halt_on_error=1`); replay determinism 9/9
byte-identical double runs (2.8-95 s/case, single thread, loadavg-
bracketed in `tables/tier3-timing.txt`). The easter battery landed as
stage 2 (next entry); the refusal-ladder extension (stage 3) stays a
maintainer decision.

**21-I stage 2 (2026-11-28) — the EasterDetectionModule battery landed; the
automatic driver now runs easter detection in the decoder's TEST_ADD/Auto
shape.** Request data `use_easter_detection` (the module gate),
`easter_durations` (the decoder's candidate list, default {1, 8, 15}, decoder
offsets 334-351) and `easter_estimation_eps` (1e-5); the threshold is the
decoder's shared `AICcComparator` value `td_aicc_diff`. Firings sit at the two
regAIC anchors beside the ATD step — `eas0` right after `atd0`, one re-fire per
round after the ATD re-fire inside the same skip guard — and each firing
compares the easter-stripped baseline against the candidate durations (the
candidate descriptions copy the stripped base, so a landing round rebuilds from
it) on the live td state: the landed td/lp columns and the LoP preadjustment
ride through untouched and the ATD arms carry an already-landed easter column
(the TD × easter interplay of one refiring round). Selection is the extracted
`kalos::jvm_aicc_select_best` seam — the `AICcComparator` array overload with
its exact bytecode semantics (unconditional first-candidate accept, dcmpg NaN
skips, strict gate against the baseline) — shared by the driver and the pin
test, so every pinned decision is derived from the pinned likelihood stream,
never a literal outcome. A baseline win *removes* a previously landed easter
variable (the JVM replaces description and estimation wholesale);
`AutoEasRecord` carries the JVM `Info` payload and the landing enters the
design after the days-related block, attaches downstream as a `moving_holiday`
calendar variable, and puts `movingHolidaysTest(1.96)` on the final
RegressionVariablesTest. The TEST_REMOVE decode shape (spec-carried column,
decoder offsets 312-325 plus `X13ModelBuilder.initializeEaster`) stays outside
the native domain — the flag maps to the Add battery; the request exposes no
easter type, so the JVM's JulianEaster/SCEaster computus cannot be requested
(the I-5 disposition). Evidence: `validation/evidence/native/calendar-detection/easter`
(double-captured JVM battery, 12 cells byte-identical modulo the timing line,
cross-checked against the independent m16-p7 capture; native Tier-1 replays;
javap decode set; generated tables). Replay qualification: ATD decision bits
12/12, EAS decision bits 17/18 — the single miss (rsa5c/tdeff round1.eas) sits
on the stage-1 refine/AMI ODM-boundary state, proven easter-independent (the
JVM round-1 ATD ssq is identical with and without the easter leg, and the
native round-1 values are byte-equal to the frozen stage-1 replay); the flip
case rsa5c/tdeff runs −1 → 0 → −1 with margins 2.0876 / 21.0521 / 0.768981 and
is reproduced bit-for-bit from the captured streams through the machine's own
comparator, with the full pipeline answering the flip rounds exactly like the
JVM; state-clean streams agree within 81 ulp (ssq) / 24 ulp (aicc) with every
decision bit equal; finals bit-exact on rsa4/tdeff, rsa5c/air, eonotd/air and
5 ulp on rsa5c/tdeff; `rsa4/air` is the stage-1 `td7noe/air`-class borderline
AO outlier (accepted at |t| = 3.9015 against cv 3.8898377639404154, margin
0.0117; all ATD/EAS bits and paired likelihoods agree) and the clean corpus
and eonotd/tdeff keep their recorded pre-existing gaps, all pinned as native
baselines, never as JVM claims. Zero movement: the stage-1 corpus replays
byte-identically (11/11) and the 102 existing tests are value-identical with
the deferred-gate pin row narrowed to calendar/user. Lanes: ctest 103/103
Release+OpenMP and 103/103 serial (new pin test `test_x13_automatic_easter`,
529 checks, 225 s / 200 s; td test 173 s / 148 s); replay determinism 12/12
captures, 12/12 native replays and 9/9 cost-lane double runs byte-identical;
the load-bracketed cost lane puts the marginal battery cost over the TD-only
machine at -2.9 to +0.3 s per full fit (median +0.1 s) — inside the noise of
the estimation-dominated pipeline (roadmap cost anchor O(0.1-1 s)); the
ASan+UBSan automatic/estimation neighborhood is strict-clean
(`halt_on_error=1`) — and the strict lane earned its keep: it caught that the
new test's `check()` helper printed failures without incrementing `g_failures`
(a dropped line; the sibling harnesses do increment), together with one wrong
dead-zone expectation (at `aicDiff = 1` only (99, 100] is refused, so a 98.9
candidate wins). Both were fixed and both ctest lanes re-run green on the
corrected harness. Pin test `tests/test_x13_automatic_easter.cpp` (ctest 103).
The stage-3 refusal-ladder extension (wiring rsa4/rsa5c-style specs through
the wrapper, which still does not set the flags) stays a maintainer decision.

**21-I stage-3 prerequisite (2026-11-29) — the M13-P5 y_ef attach lands on the
landed automatic calendar; the disclosed surface-invariant is settled at the core
and the TrendConstant column is corrected to the sparse `UnitRoots.D` reading.**

rkalos 0.1.0.9038 disclosed (IMPLEMENTATION_STATUS, INVARIANT DISCLOSED): the
`x13_automatic_forecast_errors` rebuild ignored the 21-I landed-calendar columns,
so an ATD-on request with a landed td variable and a forecast horizon answered
`invalid X-13 automatic regression surface`; the disclosure bound "SLICE 3 MUST
settle this before admitting forecast-bearing templates". Settled here at the
core. `AutoCalendarLanding` now carries the column-generation parameters
(`td_clustering`, `td_lp_column`, `easter_duration`; JVM provenance documented at
the struct), and the entry regenerates the landed td/lp/easter columns over the
forecast-extended domain through the same pinned `calendar_generation` mirrors
the landing estimation ran on — the JVM forecast design is
`regressionMatrix(domain.extend(0, h))` (`RegSarimaModel.internalForecasts`,
bytecode offsets 118-124), the calendar variables computing their own future
rows; the LoP preadjust arm carries its leap factors INSIDE the response before
the log (`regY()` removes the preadjusted effect from the transformed series;
the effect enters the forecasts only, never the standard errors, offsets
183-279). No fallback, no degraded-surface substitution: the entry consumes
exactly the final landed surface the estimation produced.

The pairing surfaced a second, independent defect in the same entry:
`trend_constant_column` built the mean-correction column from the BINOMIAL
`difference_polynomial(d, bd)`, but the JVM `TrendConstantFactory.FACTORY` column
is the zero-seeded step response of the SPARSE `UnitRoots.D(d) ·
UnitRoots.D(12, bd)` — `javap UnitRoots` `D(int)` builds `[0] = 1, [k] = -1`
(`fromDegree(k)`), and `D(period, 0)` is `Polynomial.ONE` — the two readings
coincide only for `d + bd <= 1`. At d = 2 the sparse column steps in pairs
(0, 0, 1, 1, 2, 2, ...) while the binomial reading grows quadratically: the
package-private `TrendConstantFactory` probe and the td7noe/tdeff extended-design
rows (374 ... 468, 481) pin the sparse class against a 46,332-class binomial
value. The function is private to this entry, so every frozen estimation lane is
untouched BY CONSTRUCTION — and the Tier-A zero movement below is the proof, not
an assumption. The pairing also settled the reference's response-side semantics:
the native rebuild (raw a1, in-sample leap factors on the preadjust arm, then
the pinned log) is BIT-equal to `transformedSeries()` word for word on all eight
cells (144/156 words), and the JVM y_ef words are invariant under four probe
orderings (pure `getData`, assertion, dmx and witness sections), so no
capture-order artifact can hide in the reference.

Evidence: `validation/evidence/native/x13-automatic-ef-calendar` — doubled
capture both sides (21 cells each, run1 == run2 byte-identical modulo the JVM
probe's own timing line), the JVM side the verbatim `getData("y_ef(h)")` battery
(asserted word-identical to
`getPreprocessing().forecasts(h).getForecastsStdev()`), the native side the
patched-library `yef_capture` verbatim including the covariance and response
witness lines; drivers, the ARMA decimal-swap witness and the design-row pairing
script are frozen in `drivers/`. Eight cells qualify (JVM landing == native
landing); three refusals lifted (td2noadj/air, rsa4/tdeff, rsa5c/air); the
disqualified shapes (rsa4/air, rsa5c/tdeff, td7noe/air landing-level divergences
and the recorded model-gap families) are documented in the panel README, never
re-pinned. Tier B (worst relative, h in {1, 7, 12}): seven standard cells at the
engine floor (worst 1.154e-13; the air family 1.8-7.9e-15, the P5 achieved class
1.86e-14 repeats) and the (2,2,1)(0,1,1) tdeff shape — seasonal MA at
|1 + bq| = 1.2555e-5 inside the unit circle, d = 2 — at 4.033e-12 on BOTH
witnesses (td2noe/tdeff and its identical-landing rsa4/tdeff twin). The shape's
witness lines prove every SE input bit-equal (response BIT, extended dmx
calendar columns BIT on all seven calendar-bearing cells, coefficients BIT, ssq
BIT, covariance BIT or worst 2.4e-14, the ARMA decimal swap moving nothing), so
the residual is each engine's own rounding in the SE recursion amplified by the
shape's conditioning ~1/|1 + bq| ~ 8e4 — an attribution, measured, not an
expanded tolerance: the 1e-12 gate stands for every standard shape and the
ill-conditioned class carries its own measured 5e-12 budget (achieved 4.033e-12,
deterministic). Tier A zero movement: the frozen TD-only (11/11) and easter
(12/12) decision-stream replays are byte-identical on the patched library with
run1 == run2 23/23, and the 103 existing tests are value-identical. Lanes: ctest
104/104 Release+OpenMP (303.1 s) and 104/104 serial (295.6 s; the new pin at
161.0/154.9 s); the ASan+UBSan estimation/automatic neighborhood (oracle,
horizon, diagnostics, iforecast, the new pin) is strict-clean
(`halt_on_error=1`, 5/5, 2533 s bracketed); the new pin test doubles
byte-identical (2806 checks, 290 s single-thread serial double, load-bracketed).
Pin test `tests/test_x13_automatic_ef.cpp` (ctest 104). Downstream: the rkalos
re-vendor (0.1.0.9039) retires the INVARIANT DISCLOSED paragraph — the core-side
settlement this entry records is its precondition; the stage-3 wrapper refusal
ladder and the persephone3 admission stay maintainer decisions.

## Non-goals

No TRAMO/SEATS (items 23/24), no benchmarking/diagnostics (item 25), no
exact `rsa3` promotion until its full pipeline exists (roadmap acceptance
rule), and no unilateral change to any pinned verbatim surface — the two
coordinated-change-needed items recorded in
contracts/x11-selection-pass-contract.md stay coordinated.
