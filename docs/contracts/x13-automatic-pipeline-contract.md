# Automatic-spec X-13 pipeline (21-H, stage Z) — integration contract

**Status: design contract at the slice boundary — the composition code
follows the slices scheduled at the bottom.** This document is the durable
integration record for the 21-H pipeline: the pinned module order, the
chained decision-record vocabulary, the estimation adapter (call-site map
from the JVM processors to the qualified Kalos seams), the scope envelope
and fail-closed matrix, and the two producer gaps that gate the code
slices. Bytecode sources of record: the current-jar dumps under
`/tmp/opencode/jdprobe/cur/` (jdplus 3.9.0, re-pinned 2026-11-19; the old
`h1/h2` orchestration dumps are superseded per the pinning notes SECTION
12), the per-unit contracts of items 21-A…21-G and 21-H slice 1, and
[x13-fit-contract.md](x13-fit-contract.md) for the downstream composition.

## The seam

The pipeline lands as an **`automatic` spec kind alongside the restricted
fixed fit**, additive behind the kind:

```cpp
enum class X13FitSpecKind { fixed, automatic }; // default fixed = today

struct X13AutomaticRequest {
    std::vector<double> input;       // complete, finite, monthly (freq 12)
    int first_period = 1;
    // ---- decoder-equivalent module state, ALL required request data ----
    double aicc_log_correction;      // TransformSpec aicDiff (-2.0 in corpus)
    // DifferencingModule + ArmaModule states (the 21-D/21-E/21-F unit
    // fields: max_d, max_bd, ub1, ub2, cancel, precision; models_count,
    // max_p/max_q/max_bp/max_bq, balanced, mixed, arma eps)
    // OutliersDetectionModule: type set, span, max_round(30), tcrate
    double ljung_box_limit, ur_limit, reduce_va, va, precision, tsig;
    bool check_mu, mixed_model, accept_airline;
    // RegressionVariablesTest: mean_test_initial(1.96)/mean_test_final(1.0),
    // derived flag; tsig cutoffs arrive, never literals at the seam
    // X-11 block as in X13FitRequest: seasonal requests (Msr allowed),
    // trend_length (0 = automatic allowed), REQUIRED sigma policy,
    // sigma cuttings, mode, X-11 horizons (21-H.4: month counts, a negative
    // value meaning |h| annual frequencies, exactly as the pinned process
    // reads them; they route the initialStep extension path downstream)
    ...
};

struct X13AutomaticFitResult {
    std::string status;              // "available" | "unsupported:<...>"
    X13FitResult fit;                // preadjust → selection → finals
    // Final model description: log, mean, orders {p,q,bp,bq,d,bd}, the
    // estimated ARMA coefficients, the selected regression variables with
    // columns, coefficients and {ami, regeffect} attributes
    // Decision chain (below), in pinned execution order
    ...
};

X13AutomaticFitResult x13_automatic_fit(const X13AutomaticRequest&);
```

`X13FitRequest`/`X13FitResult` are not grown (the schema-change note in
the fit contract applies): the automatic kind is a distinct request/result
pair that *reuses* `X13FitResult` verbatim as its downstream composition
block. The fixed path is untouched by construction — the guards of the
fixed contract (fixed seasonal requests, fixed Henderson length) stay
where they are; the automatic kind passes its own, explicitly decoder
shaped X-11 request block (Msr seasonal requests, Henderson length 0,
calendarSigma None) straight into the qualified `x11_selection_pass`,
which already delivers those surfaces (items 22b.3c/22b.3d/22b.4/22b.5).
`EstimationSolver::Bfgs` remains the core default; the automatic driver
selects `PinnedLevenbergMarquardt` inside the qualified units that
already pin it internally (21-D/E/F machines, 21-C callback recipe) and —
since the CI-FDLIBM ruling — for the adapter row-1/row-4 estimate
(`base_request`). The
sigma policy stays a required explicit field on both kinds.

## Pinned composition order (RegArimaKernel.calc, current jar)

Every arrow is a qualified unit or a transcription of the pinned kernel
code in `cur/RegArimaKernel.txt` (lines 303-1073, pinning notes 12.2-12.4):

```
build   initial ModelDescription: log=false, mean=false,
        airline(freq) spec (0,1)(0,1)(0,1)(0,1) [setAirline, freq!=1],
        no variables                              X13ModelBuilder 12.11
  |     curva = va>0 ? va : default_critical_value(n)   (va0, needOutliers)
calc:   log&&any(v<=0) -> error status
        decide_transformation (21-B; level+log ML/Multiple 1e-7 branches,
          aicc compare against aiccLog + aicc_log_correction; the CHOSEN
          branch estimation stays in the modelling — 12.8)
        regAIC                                     no-op: calendar/easter
                                                   tests null in scope
        ATD.atd0 (automaticTradingDays)            ATD step (21-I stage 1)
        EAS.eas0 (easter spec live)                Easter step (21-I stage 2)
        checkMu(m, 1.96)         run_mean_controller (21-G; mean-added
                                 estimation = adapter row 3)
        if needOutliers && outliers.process(m, curva)==Changed:
            [m.estimate]? ; regressionTest0.process(m) (21-G, mean@1.96)
        isAutoModelling()==false branch is dead for this kind
        [m.estimate]? ; reference = copyOf(m)
        ModelController(0.95).accept(m)            model_controller_accept
        plbox0=1-p, rvr0, rtval0; acceptAirline==false -> rounds
   ┌─ LOOP (round<5):
   │   if needAutoModelling:
   │     refine_arma_model (21-F = AutoModellingModule: linearizedData,
   │       decide_differencing 21-D re-entry, re-difference,
   │       select_arma_orders 21-E, spec/mean compare, airline fallback)
   │     if Changed && desc has outliers: removeVariable(isOutlier(v,true))
   │       + clearEstimation + needOutliers=true     (round vocabulary 12.9)
   │     [m.estimate]?; if stable && loop<=1: regAIC
   │     ATD + EAS refire (21-I stages 1-2) unless stable && loop<=1
   │   if needOutliers: outliers.process(m, curva) [detect_outliers 21-C
   │     + forward-add as Variables + fixing, §Vocabulary] + [estimate]?
   │   if outliers!=null && loop<=2: pass2(stable,m) else accept-refresh
   │   if regressionTest1.process(m)==Changed: loop=max(loop,3),
   │     [estimate]?, accept-refresh
   │   do { ok = checkUnitRoots(m); ok &= checkMA(m) } while(!ok)
   │   final_mean_rule_adds_mean(auto,mean,checkMu,rtval0)  (21-G)
   │   FinalEstimator.estimate(m) loop: estimate(adapter row 4) →
   │     final_estimator_test (slice-1 unit) → reduced re-estimate,
   │     ≤5 rounds, status>1 → round failure
   │   if cascade ok -> END else if loop<=2: curva=max(2.8,curva*(1-
   │     reduceVa)); needOutliers=true; needAutoModelling=true
   └─ round++ (pass2/lastSolution may rewrite loop/curva/needAutoModelling)
END:    final description+estimation -> x13_preadjust -> x11_selection_pass
        (decoder X-11 surface, forced mode) -> results-builder -> x13_restore
```

`pass2` is the pinned seven-filter reference-restore gate (notes 12.4:
filters 0-6 on n0/nOut, spec/mean equality, `plbox`/`plbox0` at 0.95/0.75,
`rvr` vs `FCT=1.0126582278481011`, the phi(1)<-0.82 and bphi(1)<-0.65
shape filters), the pcr accumulation (0.95 base + 0.025/0.015 per loop)
and its `plbox <= pcr` continue rule, the loop==2 curva reduction, the
`lastSolution` airline-of-last-resort (p=period-clamp, bp, q=mixedModel?1:0,
bq=1) and the reference bookkeeping — all transcription with the decoder
values as request data. `checkUnitRoots` fires `searchur` (|im|<=0.05,
re>0, |z|>ur_limit) over the mirrored AR roots, `checkMA` the
|theta(1)|<1e-3 demotion with setMean(true); both re-enter through
`redoEstimation` (12.4), whose checkMu(1.6)/outlier-strip/accept-refresh
sequence and `reference=copyOf(m)` are part of the transcription.

## Estimation adapter (call-site map)

| # | JVM call site | JVM processor | Kalos seam |
|---|---|---|---|
| 1 | `m.estimate(1e-7)` (kernel rounds, redoEstimation) | `RegSarimaComputer` builder, precision=eps, startingPoint HannanRissanen, default minimizer | `estimate_sarima_fixed`, control {eps=request, feps 1e-4, ml=true, starting_point HannanRissanen, solver **PinnedLevenbergMarquardt** (CI-FDLIBM 2026-11-21: supersedes the Bfgs product default of maintainer-ruling #2 on measured basin evidence — see the CI-FDLIBM section; the solver stays explicitly pinned, the "never implicit" half of the ruling stands)} |
| 2 | `transformation.process` | `DemetraUtility.processor(true,1e-7)` | inside the 21-B unit (unchanged) |
| 3 | mean-added estimation (`MeanController`, eps 1e-5) and the ODM `estimateModel` chain (`RegArimaUtility.processor(true,1e-7/1e-5)`) | `GlsSarimaComputer` + LM + HR init | 21-C callback recipe: `estimate_sarima_fixed`/`optimize_sarima_from` + `sarima_regression_likelihood` + `regression_t_statistics` (solver `PinnedLevenbergMarquardt` + HR — the recipe the 21-C sweep qualifies) |
| 4 | `FinalEstimator.estimate` computer | `RegSarimaComputer` + LM minimizer + Multiple start + `computeExactFinalDerivatives(true)` | adapter row 1 shape **plus the final-information producer — open gap G1 below** |
| 5 | differencing trial fits / ARMA candidate grids | pinned SSR/LM chains | inside the 21-D/21-E/21-F units (unchanged) |

Modelling-state semantics (`RegSarimaModelling`, 12.12): `desc` = {log,
mean, specification (SarimaOrders), variables (name, kind, ami attribute,
regeffect, columns, coefficient)}, estimation = null | {coefficients[4],
cl statistics (coefficients, unscaledCovariance, ssq, dim), neff, aicc,
passes}; `needEstimation` ⇔ estimation null; `clearEstimation` nulls and
frees; `copyOf` deep-copies; `set(desc,est)`/`setSpecification` per 12.12.
The cl statistics are the 21-C-sweep composition at the landing (row 3),
JVM-qualified at the basin tiers, never bit-claimed (see Envelope).

## Decision-record chain (provenance)

The result exposes the **full chain in execution order**; every entry is
stage-tagged and carries the unit's own qualified record verbatim:

| stage tag | payload (qualified type) |
|---|---|
| `init` | echo: request scalars, `va0`/`curva` rule (`spec` \| `calcCv(n)`), airline start |
| `transformation` | `TransformationDecisionResult` (outcome, aiccs, chosen branch) |
| `meantest0` | `MeanControllerResult` (tstat, flag flip) |
| `outliers0` | `OutlierScoringResult` (decisions, rejections, rounds) |
| `regtest0` | `RegressionVariableTestResult` (removed, tstats, audits) |
| `accept0` | `ModelControllerResult` (plbox0, rvr0, rtval0, accepted) |
| `round<k>.refine` | `ArmaRefinement` (differencing record, panel, refinement steps, spec/mean delta, fallback) |
| `round<k>.outliers` | `OutlierScoringResult` |
| `round<k>.pass2` | filter id 0-6, pcr after, loop after, restore?, curva after |
| `round<k>.regtest` | `RegressionVariableTestResult` |
| `round<k>.unitroots` | searchur counts per block, order changes |
| `round<k>.matest` | \|theta(1)\|, order change, mean set |
| `round<k>.meanrule` | rtval0, decision (`final_mean_rule_adds_mean`) |
| `round<k>.cascade` | per round: status, reduced orders, asy-diag inputs |
| `final` | final description echo + downstream fit composition |

Chain invariants: one entry per machine execution (accept-refreshes
included), never reordered, never merged; the downstream `X13FitResult`
keeps the `X11SelectionPass` stage records. The final description plus the
chain is the full regeneration recipe of the fit.

## Outlier round vocabulary (isOutlier(v, true))

The pinned round vocabulary (notes "ModellingUtility -- PINNED", 12.6,
12.9): machine-added outliers carry attribute `ami="x13"` and
`regeffect=<SaVariable.defaultComponentTypeOf>`; user-fixed outliers
carry no `ami` attribute and are never removed by the round code, only
excluded from the scan. `removeVariable(isOutlier(v,true))` in
`calc`/`redoEstimation`/`ODM.process` removes **all** ami outliers. The
driver adds each selected outlier through the qualified
`fill_outlier_column` factory (AO/LS-zero-ended/TC-rate/SO, pinned zone
set) with name `IOutlier.defaultName(code, period)`; `defaultComponentTypeOf`
maps AO/TC/SO → Irregular (capture-proven, 12.6) and LS → LevelShift
(pin-verify against the first LS-selected capture before enabling that
pairing at the seam — recorded below).

## ATD step (21-I stage 1)

The CEDM `AutomaticTradingRegressionModule` is wired as a qualified two-arm
comparator with request data `automatic_trading_days` (module gate),
`td_clustering` (JVM option index: 0 = td2 .. 8 = td7), `td_leap_year`
(default true, the td2 fold), `td_auto_adjust` (the preadjust-vs-column
fork) and `td_aicc_diff` (selection threshold, default 0). Firings sit at
the pinned anchors of the diagram above: `atd0` between the regAIC no-op
and `checkMu(1.96)`, and one per round after the refine/removal block,
skipped exactly when the round is stable with `loop <= 1`. Each firing
estimates the model with and without the trading-days column block
(estimation eps `td_estimation_eps`, default 1e-5) and records the JVM
`AutomaticTradingRegressionModule.Info` payload: per-arm effective
observations, parameter count, SsqErr at the retained coefficients and the
AICC on the Jacobian-adjusted log-likelihood, plus the winner index
(`best`: 0 = no td, 1 = td; the comparator picks the AICC-minimal arm when
the improvement clears `td_aicc_diff`, else arm 0).

Landing (option (iv) staging, matching the frozen battery): a `best = 1`
firing with `td_auto_adjust` sets the LoP preadjustment (the JVM
`lopTransform=LeapYear` bit; native `auto_calendar->preadjusted = true`,
the td columns leave the regression design); otherwise the td block lands
as regression columns (`preadjusted = false`, the columns precede the
outlier columns in the landing design and in `landing_statistics`). A
later RegressionVariablesTest group removal can demote the preadjustment
(`setPreadjustment(None)`), pinned at the 21-G unit.

Qualification: `validation/evidence/native/calendar-detection` (frozen
double JVM TD-only battery + native Tier-1 replays + generated tables);
the replay pin test is `tests/test_x13_automatic_td.cpp`. The transformation
decision consumes the td-selected design: the pinned log/level unit is
TD-extended (transformation-decision contract, "TD extension"). Known
residuals are recorded in the corpus README and the roadmap ledger (the
degenerate clean corpus reproduces a pre-existing 21-H baseline gap; two
TD-only runs sit at the refine/AMI ODM-boundary — ATD decision bits match
everywhere, finals diverge). The easter battery landed with 21-I stage 2
("Easter step" below); the refusal-ladder extension is stage 3 and stays
deferred.

## Easter step (21-I stage 2)

The `EasterDetectionModule` battery is wired as a candidate comparator with
request data `use_easter_detection` (module gate), `easter_durations` (the
decoder's TEST_ADD/Auto candidate list, default `{1, 8, 15}` — decoder offsets
334-351) and `easter_estimation_eps` (the EAS builder default, 1e-5). It shares
the decoder's one `AICcComparator` with the ATD step, so its threshold is
`td_aicc_diff` (`regression.aicdiff`, 0 in the pinned fixtures). Firings sit at
the two regAIC anchors next to the ATD step: `eas0` right after `atd0` (the two
`IRegressionModule` tests of `regAIC`, calendar first), and one re-fire per
round after the ATD re-fire inside the same skip guard.

Each firing estimates the easter-stripped baseline (the live description with
the moving-holiday variable removed — `desc0` in the decode) and then each
candidate duration (the candidate descriptions copy `desc0`, so a landing round
rebuilds from the stripped base), all on the live td state: the landed td/lp
columns and the LoP preadjustment are untouched by the battery, and the ATD
arms in turn carry an already-landed easter column (the TD × easter interplay
of one refiring round). The candidate column is the qualified
`easter_column(duration, pre_computed, -1, domain)`, named `easter [d]`.
Selection is `jvm_aicc_select_best` (the `AICcComparator` array overload: the
strict-`<` candidate loop keeps the earlier candidate on ties, a NaN candidate
never displaces an incumbent, and the winner is taken against the baseline
strictly, NaN answering -1). The winner replaces the live description and
estimation wholesale, so a baseline win *removes* a previously landed easter
variable; `AutoEasRecord` carries the JVM `Info` payload (candidate names,
baseline `ll0`, per-arm `ll[]`) and the scalars `best`/`changed`/`duration`
(the JVM's "old best" is the constant -1: `changed` iff `best >= 0`). The
landed column enters the fitted design after the days-related block
(`sortVariables` moving-holiday bucket), the final RegressionVariablesTest
carries `movingHolidaysTest(1.96)` whenever the easter spec is live, and the
landing attaches downstream as a `moving_holiday` calendar variable.

Scope: the decoder's TEST_REMOVE shape (a single candidate plus a spec-carried
easter column in the *initial* description, `X13ModelBuilder.initializeEaster`)
stays outside the core domain — the flag maps to the TEST_ADD battery; the
`e1rem` capture is corpus context only. The request exposes no easter *type*:
the battery is the Gregorian `Easter` computus only, so the JVM's
`JulianEaster`/`SCEaster` types cannot be requested at all — the I-5
disposition (julian detection refused, no live caller). Qualification:
`validation/evidence/native/calendar-detection/easter` (double-captured JVM
Easter battery + native Tier-1 replays + generated tables); the pin test is
`tests/test_x13_automatic_easter.cpp`, whose centerpiece replays each captured
likelihood stream through `jvm_aicc_select_best` — the JVM's answers, including
the `rsa5c/tdeff` out→in→out round flip, follow from the pinned stream. The
one re-fire whose decision the full pipeline misses sits on the stage-1
refine/AMI residual (corpus README), not on the battery.

## Scope envelope and fail-closed matrix

Delivered: monthly and quarterly data (frequency 12 or 4), arbitrary integer X-11 backcast/forecast
horizons (21-H.4 — period counts, negative meaning |h| annual frequencies;
the nonzero route is specified under "Horizon extension" below); the four
decomposition
modes through the pinned forcing; a complete, finite input (missing-value
interpolation is not part of the automatic description build); outlier
span = full estimation domain, no exclusions; `transform.function=Auto`
(the decoder builds the LogLevelModule only in that case); calendar
and user-variable detection **deferred/fail-closed** (21-I); automatic
trading-days detection runs (21-I stage 1, "ATD step" below) and so does the
easter battery in its TEST_ADD/Auto decode shape (21-I stage 2, "Easter step"
below); `SeasonalityDetector` and the
`FRegressionTest` joint branch dead in the current jar and fail-closed at
their unit surfaces; every module scalar required request data (nothing
promoted — decisions 1-9 stay open per the roadmap ledger).

| request | status |
|---|---|
| frequency outside {4, 12} | `unsupported:x13 automatic fit monthly or quarterly series only` |
| missing/non-finite observations | `unsupported:x13 automatic fit requires a complete finite series` |
| sigma policy unset | `unsupported:x13 fit requires an explicit sigma policy` (shared) |
| calendar/user detection requested | `unsupported:x13 automatic fit defers calendar/easter/TD/user detection (21-I)` (string kept verbatim from stage 1; the gate itself covers only the calendar/user flags) |
| `automatic_trading_days` requested | runs the machine (21-I stage 1, "ATD step" below; the narrowed gate) |
| `use_easter_detection` requested | runs the machine (21-I stage 2, "Easter step" below; the same narrowed gate) |
| `easter_durations` empty or outside 1..28, or `easter_estimation_eps` non-positive | `std::invalid_argument` (shape seam, beside the td clustering/eps check) |
| outlier span narrower than the series | `unsupported:x13 automatic fit spans the full series only` |
| selection-pass refusal | verbatim `unsupported:<stage>` (fit passthrough) |
| JVM-throw chain outcomes (kernel `return null`) | `failed:<stage>` with the chain kept |

Shape violations throw `std::invalid_argument` exactly as the seams below
do. Estimation non-convergence is not a refusal: the pinned kernel drives
on whatever the processor retained (the 21-C "available" semantics).

## Horizon extension (21-H.4)

The X-11 spec horizons are month counts and a negative value means |h|
annual frequencies, exactly as the pinned `X13AutomaticProcess` reads them;
the driver normalizes both request fields the same way. The horizons feed
the downstream composition ONLY — estimation, the decision chain and the
landing coefficients are horizon-invariant (verified: the horizon captures'
orders/arma facts are byte-identical to the zero-horizon oracle captures of
the same series). The composition extension is:

* **preadjust** (`X13PreadjustInput.backcast/forecast`, `arima`): with a
  nonzero horizon the landing SarimaModel point (blocks [ar, ma, sar, sma]
  with the two AR blocks sign-flipped onto the JVM surface, plus the
  mean-correction flag) drives the pinned `initialStep` route — the
  ExactArimaForecasts stack over the preadjusted linearized series
  (`r = v30 − v27`; unit `kalos::arima_forecasts`, its own contract).
  `a1a`/`a1b` carry the extended raw series on the forecast/backcast windows
  (backTransform'ed; pinned backcasts + v27 / forecasts + v27), `a6..a9u`
  and `out` span the extended calendar (n + nb + nf rows) and the outlier
  columns are the zero-ended factory fills over that calendar (the LS/SO
  patterns reach back across the position, the TC ramp runs forward with
  the pinned 1e-15 write cutoff). The extended det design carries outlier
  columns only — calendar/easter/TD/user effects stay fail-closed (21-I),
  so no extended determinant-column extension is needed at this seam.
* **X-11**: the selection pass runs on the extended `out` calendar with the
  shifted first period ((first_period − 1 − nb) mod 12) + 1 and the request
  horizons passed through; the log-additive fold is untouched.
* **finals** (`X13RestoreInput.backcast/forecast`): the restored tables are
  fitted to the a1 calendar and `d11a/d12a/d16a/d18a`/`d11b/d12b/d16b/d18b`
  carry the pinned `fitToDomain` slices over the a1a (forecast) and a1b
  (backcast) domains; all stay empty under zero horizons.

Tier envelope (measured, `tests/test_x13_automatic_horizon.cpp` against the
pinned captures in `validation/evidence/native/x13-horizon/`): the
decisions and `a1` (all four cases, AR-bearing ones included) and `d18`,
`d18a`, `d18b` are BIT claims; `a1a`/`a1b`/`out` land at ~1e-6 relative and
the split finals/X-11 tables at ~1e-7..1e-5, with the d13 class at ~2e-4,
`c17` at ~1e-3 and the `e2` outlier-position entries at ~2e-2. That floor
is not the route: the route itself reproduces the JVM filter trajectory to
≤1e-13 on pinned unit probes (arima-forecasts contract); the extension
inherits the native landing-coefficient basin drift (G2 seam) the oracle
test already bands at zero horizon (worst 1.2e-4) and it propagates once through
the extended route into every table that rides on `out`/`a1a`.

## Non-determinism and tier envelope (slice-3 policy)

* JVM `Polynomial.roots()` is `Random`-seeded for degree ≥ 3 (documented,
  regression-tests + final-estimator contracts). `checkUnitRoots` reads it
  through `mirror().roots()`: the regular-AR mirror is degree ≤ 2 (closed
  form, deterministic — `kalos::detail` port); the monthly seasonal-AR
  mirror is degree 12 — deterministically solved natively, and the JVM
  verdict is stable only because the |im| ≤ 0.05 window is far from the
  rotation-symmetric root angles of `1 + bphi(B^12)`. Slice 3 pins the
  count equality per case; a case landing within 0.01 of the |im| or
  modulus boundaries is removed from the corpus (21-A removal precedent)
  and the unit stays qualified structurally.
* FinalEstimator `checkRoots` degree ≥ 3 blocks are guarded fail-closed
  already (slice-1 contract envelope); the automatic corpus must stay in
  degrees 0-2, verified per case.
* Landing tiers follow the 21-B/21-C/21-F basin precedent: decisions
  bit-exact, landing quantities measured with per-quantity tiers and a
  pass-record root cause; the double-JVM-capture byte-identity gate and
  the nondeterministic-case removal rule are as specified in the roadmap
  stage-Z entry. No tolerance is ever applied to a decision bit.

## Open seams gating the code slices

* **G1 (hard gap, blocks the driver): final-information producer.** The
  FinalEstimator test cascade consumes the `asymptoticCovariance` diagonal
  of the final point (`LLPoint`, exact-final-derivatives path: the
  `NumericalDerivatives` stencil → information → `SymmetricMatrix.inverse`
  — pinned in `cur/NumericalDerivatives.txt`, `cur/LLPoint.txt`,
  `item21h/G2_LLPoint`, `G2_RegArmaProcessor`, `h3_NumericalDerivatives`).
  No qualified producer exists in the tree (recorded "remaining gap" in
  the pinning notes; `src/final_information.cpp` was never created). It
  needs its own JVM golden before the cascade can run natively.
* **G2 (decision recorded, precedent accepts): landing CL-statistics
  producer.** The adapter row-3 composition (`sarima_regression_likelihood`
  + `regression_t_statistics` at the landing) is the 21-C-sweep recipe,
  JVM-qualified at the basin tiers, not bit-exact (the pinned CLWM
  Householder/QR arithmetic differs from the 20b DGELSY path; the
  `detail::ssq_deviances` bit-exact CLWM covers only the design-free /
  single-column machines). Slice 3 measures whether any decision bit of
  the corpus lands near a cutoff where band drift could flip it; the
  maintainer keeps the alternative (a general bit-exact CLWM unit) on the
  table — the driver does not invent a third recipe.
* **G3 (pin-verify): LS `regeffect`.** AO capture-pinned to Irregular;
  the LS pairing (LevelShift expected) unverified — first LS-selected
  capture settles it, no LS case ships before then.
* **G4 (naming): X-11 decoder surface echo.** The automatic X-11 request
  block mirrors the 12.13 corpus facts (filters=[Msr], cvTables B3, sigma
  1.5/2.5, calendarSigma None, Henderson 0, horizons 0/0, mode Undefined
  → forced); calendarSigma None is the only qualified value.

## Slice plan (stage Z, remainder) and resume checklist

1. **21-H.0 — final-information unit (G1).** Transcribe the
   NumericalDerivatives stencil + information assembly + pinned inverse
   behind `final_estimator_test`'s input surface; golden-capture
   qualification (double JVM capture, intrinsic-disabled convention);
   ctest + sweep + sanitizer gates as usual.
2. **21-H.1 — driver (this contract).** `x13_automatic.{hpp,cpp}` +
   modelling state + adapter + decision chain + fail-closed matrix +
   `test_x13_automatic.cpp`; restricted-fit parity re-proven bit-exact
   (the fixed corpus through the untouched path); spec kind wired at the
   fit seam.
3. **21-H.2 — end-to-end oracle.** JVM automatic-modelling captures
   (`validation/reference` probe conventions, `jdprobe`/`jarcache` infra,
   double-JVM byte-identity) on realistic monthly series; decisions
   bit-exact, series at the measured tiers with per-case root causes;
   evidence under `validation/evidence/native/` only; corpus decisions,
   tier tables and removals recorded in this contract's qualification
   section at landing.

Resume checklist: `git log -3` (slice-1 unit commit first, then this
boundary commit); this contract; the pinning notes SECTION 12 and the
tail sections; the slice-1 contracts; the roadmap stage-Z ledger. The two
untracked files (`src/kalos_write_probe.cpp`, `cpp-out.txt`) are
user-pending, not part of the manifest, never `git add`.

## Implementation-actual deltas at landing (21-H.1)

What the driver shipped against, recorded where the transcription above
and the bytecode/probe evidence differ or sharpen it (the pinning notes
SECTION 15 carries the probe evidence):

* **G3 CLOSED by JVM probe (jshell, `SaVariable.defaultComponentTypeOf`
  bytecode + live call).** AO/TransitoryChange/SwitchOutlier →
  `Irregular`, **LevelShift → `Trend`**, **PeriodicOutlier(SO) →
  `Seasonal`**. The "LS pairing (LevelShift expected)" note above was
  wrong twice over: `LevelShift` is not a `ComponentType`, and SO is not
  Irregular. `AutoVariableRecord.regeffect` carries the probed names; no
  LS fail-closed gate was needed. The suite pins AO → Irregular; LS/SO
  ride on the probe.
* **The estimation-domain and concentrated-deviance laws are
  byte-verified** (`cur/RegArimaKernel_full.txt`, `FinalEstimator`):
  the estimator's effective count is `domainLength − xcols − armaDim`
  (cdf default true counts the innovation variance), sigma2 rides the raw
  estimation-domain length, and the cascade objective is the concentrated
  deviance `ssq · exp(Σ log var / dim)` (= `LLPoint`/`cl.ssq() ·
  exp(ldet/dim)`).
* **`desc.mapping()` is `SarimaMapping2.of(orders)` — ARMA-only getDim.**
  The cascade's `dim == 0` early-true therefore fires on a zero ARMA
  parameter count, never on an empty regression design.
* **Pass-2 NaN flavours** (the pinning note 12.4 pseudocode was corrected
  by the full bytecode): the continue rule is `plbox <= pcr` under
  `dcmpg` (a NaN operand takes the *false* path, i.e. the round body
  continues), the `curva > 2.8` reduction guard is `dcmpl`-based (a NaN
  curva skips the reduction) and the floor uses `Math.max` NaN
  propagation (`java_max`); the tail `needOutliers = true` escalation is
  unconditional at bytecode 640.
* **The refinement `Changed` branch clears the retained candidate**
  before calc's removal branch runs (21-F semantics: specification-or-
  mean change drives clearEstimation; a stale candidate at old orders
  must never reach the round's `estimate_if_needed`).
* **Chain vocabulary extensions** (beyond the record-kind table): the
  redoEstimation sub-machines re-enter the mean controller, the outlier
  machine and the accept refresh as repeated base tags with round
  context and the note `"redo"`; plain accept refreshes carry the note
  `"regtest"` (regtest-Changed branch) or nothing; the pass-2 record
  notes are `"last chance model"` and `"curva reduction"`; a refinement
  fallback notes `"fallback:<stage>"`; outlier removal after a failed
  refinement annotates the previous entry with `"outliers removed"`; the
  refusal path ends the chain with a `"final"` entry noting `"downstream
  refused" + status`, the success path with `"final"` noting `"downstream
  composed", "available"`, and the caught-throw path ends with a
  `"failed"` entry whose first note is the machine message.
* **Entry-point gate order** (pinned by the suite): the empty-series
  `invalid_argument` throw first, then the monthly-status refusal (it
  answers for every non-monthly request before anything interprets its
  shape), then the shape throws (`first_period`, one-seasonal-entry-per-
  period, `size <= 13`, outliers-without-type), then the status gates in
  order finite-data, explicit-sigma, deferred-modules,
  full-series-span. A refused request carries an empty chain; a caught
  machine throw maps to `"failed:<stage>"` with the chain kept plus the
  `"failed"` tail entry.
* **ML-window bounds (new trap, slice-found).** The JVM
  `MaLjungBox.calcg` indexes `psi[m_n − j]` for every `j < q` with
  `psi = RationalFunction(1, ma).coefficients(m_n)`: `q ≥ m_n + 2` raises
  an `ArrayIndexOutOfBoundsException` (a RuntimeException — the JVM run
  fails the same shape natively). The transcription reproduces the trap
  as a `std::runtime_error` from `MaLjungBox::prepare` (and the
  `ModifiedLjungBox` window-below-AR-degree case) instead of performing
  the out-of-range read, so the driver answers `failed:<stage>` exactly
  where the JVM returns null. No corpus-qualified case sits in-range of
  the boundary (all eight sweeps unchanged).
* **The landing estimator's status string passes through verbatim**
  (`"converged"` for the corpus shapes) — `estimation_status` is the row-4
  landing recipe's status, not the fit status; AICC/log-likelihood are
  the G2 landing statistics (never bit-claimed).
* `X13FitSpecKind` lives in `x13_automatic.hpp` (the fixed header stays
  byte-identical; the fit contract's schema-change note).

Deltas added at 21-H.3 (oracle-found, pinning notes SECTION 18):

* **The specification start is the AIRLINE.** `X13ModelBuilder` builds
  the (0,1,1)(0,1,1) start — `q` and `bq` are 1 from the beginning (the
  ODM entry facts echo the spec as `0 1 1 0 1 1`). The driver's
  `Description` initialized `q = bq = 0`; the ODM whitening and the
  refinement search size themselves from these orders, so the entry
  state diverged from the JVM's before the first scan (this was the
  ao/noout/multi decision residual, not an ODM-arithmetic gap).
* **`X13AutomaticFitResult.coefficients` exports the JVM surface's
  sign convention**: `SarimaSpec.parameters()` carries the all-plus
  polynomial signs, so the AR and SAR blocks are the negated driver
  φ-terms (MA/SMA keep the θ-convention). The internal estimation
  keeps φ; only the export negates blocks 0 and 2.
* **The landing AICC rides the ADJUSTED log-likelihood**
  (`LikelihoodStatistics.calc` reads `adjustedLogLikelihood`; the
  Builder adds the transformation Jacobian): in log mode the JVM
  subtracts `sum(log y_t)` over the estimation domain — the last
  `n − d − 12·bd` original values (pinned by the oracle stats facts:
  ao −333.0415626 at d=0, bd=1; rw −450.5425654 at d=1, bd=0; level
  cases carry no adjustment). The AICC is `−2·(adjLl − k·neff/(neff −
  k − 1))` with `neff` the stats effective count (`n − d − 12·bd`) and
  `k = armaDim + xcols + 1`.
* **`IOutliersDetectionModule.Info` pick payloads carry the FACTORY
  index** into the case's requested type list, not the global AO/LS/
  TC/SO code: the golden generator translates through the event's
  type header (the full AO,LS,TC,SO list hid this until the SO-only
  case exercised the gate).

## Oracle qualification (21-H.2)

The end-to-end JVM oracle observes the pinned automatic pipeline
(`validation/reference/X13AutomaticProbe.java` running
`X13Kernel.of(spec, ctx).process(ts.cleanExtremities(), log)` against the
rjd3/rjd3x13 3.9.0 jars, captured by
`validation/reference/capture-x13-automatic.R` under the
intrinsic-disable `_JAVA_OPTIONS` convention). Evidence:
`validation/evidence/native/x13-automatic/` (cases, inputs,
oracle-events, oracle-facts, metadata, SHA256SUMS); the double-capture
byte-identity gate passed (two fresh JVM runs, the four data files
byte-identical). `tools/gen_x13_automatic_golden.py` renders the golden
header `tests/jvm_x13_automatic.h`;
`tests/test_x13_automatic_oracle.cpp` diffs the driver's chain
vocabulary and landing surfaces case-by-case (argv selects case ids;
since 21-H.3 ctest registers all thirteen);
`tools/verify_x13_automatic.cpp`
sweeps the full corpus with the family report.

Corpus: 13 cases (monthly n=96 start 1990-1; single-AO, LS,
multi-outlier, all-reject, SO-set, detection-off, d=2,
random-walk-with-drift, seasonal-only and the three decomposition
forcings, all four modes effective on the mode series). The planned
14th case ("plain") was removed pre-capture under the slice-3 policy -
its round-0 ODM sits on the TC@69-versus-AO@63 knife edge inside the
documented G2 basin seam.

Tiers (decisions are always bit-exact; no tier is ever applied to a
decision bit); final column updated with the 21-H.3 measured values
(qualifying runs: oracle 4637 checks 0 failures, full sweep 71401
checks 0 bad, all thirteen cases):

| family | band | basis |
|---|---|---|
| decision bits, chain counts/scalars, model facts | bit-exact | this contract |
| diff-search tmean | 5e-3 | 21-D trial-fit class; re-measured 3.1e-3 under CI-FDLIBM pinned-JVM transcendentals + pinned-LM landing (was 7.4e-4 on the local-glibc trajectory — see the CI-FDLIBM section) |
| panel BIC2 | 1e-2 | measured 8.1e-3 at the automatic landing: the panel trial fits run on the ODM-altered design; membership and selections stay bit-exact |
| AICC display pair (observer `%.6g`) | 1e-5 | display round-trip (measured 3.4e-6) |
| landing regression coefficients, loglik, AICC | 2e-3 | adapter row-4 basin tier (measured 4.5e-7) |
| ARMA landing coefficient block | 1e-2 | adapter row 1 now runs the pinned LM machine (CI-FDLIBM): measured 5.8e-4 with 15/36 bit-exact (pre-routing Bfgs measured 9.8e-3 on the local-glibc trajectory and 6.2e-2 off-machine — the band stays at 1e-2 unchanged) |
| downstream tables (out, d11final, e11) | 1e-6 rel | measured 5.0e-7 over all thirteen cases |
| c17 composite column (full sweep only) | 1e-4 rel | measured 8.3e-5 — the composite filter recursion propagates the landing drift; the golden subset the gate carries excludes c17 |
| refine linearizedSeries (full sweep) | 1e-6 rel | measured 2.4e-7 — the linearization rides the landing regression coefficients (G2 seam); the decisions it feeds are the bit-exact diff-decisions |
| ODM scan-replay match (full sweep) | informational (the `|t|` cells at 1e-3) | probe replay artifacts — see the 21-H.3 resolution |

Landing verdict (H.2's final sweep; the two open residuals were
resolved by 21-H.3, recorded below): ten cases carry
bit-exact decision chains end to end (quick, seas, ls, so, ao_nodet,
d2, rw and the three forcing cases); quick and seas are bit-identical
across every family and form the ctest-registered pair. The four
display-class deviations of those ten are recorded with their
mechanism in the pinning notes 16.4/16.5 (selection-coefficient sign,
panel-BIC and AICC display scales, the 2e-7 a8 drift class in so) -
none of them carries a decision bit. Two cases (ao, noout) keep
decision-bit divergences at the round-0 ODM's first-entry state: the
driver's scan accepts candidates the JVM rejects. The JVM's
rejected-candidate t is not in the capture schema, so the follow-up's
first move - extend the probe's odm event with the best rejected
abs(t) against cv, recapture, re-pin the 21-C entry state with the
measured delta - is pinned in the pinning notes 16.5. Multi's residual
is the 21-E stage-grid (bp,bq) selection on its four-variable
linearization; its ODM machine itself reproduces the JVM's four-pick
rounds exactly.

Driver bugs found by the oracle and fixed with this slice: the ODM
retained-coefficient carrier, the Ansley p=0 loop underflow (segfault
on pure-MA models), the checkMu mean-on design mismatch (the estimation
carrier now records whether it was fitted with the mean column), and
the ODM estimate-before-detect seeding. The restricted fit
(`test_x13_fit`) and the 21-C corpus (`test_outlier_scoring`) stay
green unchanged throughout - the shared-engine fix is exercised by
both suites.

### 21-H.3 full qualification (2026-11-20)

**All thirteen cases are decision-bit qualified end to end and ctest
registers the full set** (the case-id filter argument was removed from
`add_test`; timeout raised to 3600 s, the full in-lane run takes
390 s). Both H.2 residuals — the ao/noout round-0 ODM over-accept and
the multi (bp,bq) stage-grid — had the one root cause: the
non-airline specification start (delta addendum above). The H.3 probe
instrumentation (the `odmscan`/`odmw`/`odmscanpost`/`refine`-state
facts, added to `X13AutomaticProbe.java` for exactly this diagnosis)
showed the driver whitening at orders the JVM entry spec (`0 1 1
0 1 1`) does not carry; with the init fixed the round-0 scan stops
accepting what the JVM rejects and multi's stage grid selects the JVM
pair. Post-fix decision-bit status: every decision family 0-bad over
all thirteen cases — odm-decisions 62/62 bit, diff-decisions, chain
counts/scalars, arma selections, panel membership, model facts,
variables, chain-count families all exact; oracle gate 4637 checks 0
failures; full sweep 71401 checks 0 bad, 13/13 cases ok. The recapture
that accompanies this slice is double-JVM byte-identical (`oracle-facts
.csv` sha256 `798c81ac…`, 4 data files; the event stream and every
golden-relevant fact are byte-identical to the H.2 capture — the
instrumentation is purely additive).

**Scan-replay policy (the one family no tier can honestly carry).**
The odmscan/odmscanpost facts are FRESH `ExactOutliersDetector`
re-runs on the captured whitening snapshot, not the pipeline's own
scans: their internal accept/verify round structure, stop-scan argmax
and `|t|` legitimately diverge from the in-pipeline call wherever a
candidate `|t|` sits near the cv or near an argmax tie (the so replay
finds nothing where the pipeline accepted two SO picks; ao's
(48,AO)/(85,SO) pair is a 0.0011 `|t|` tie). They are therefore an
informational sweep family — reported with the worst deviations,
excluded from verdicts — while the JVM's real in-pipeline selections
stay bit-qualified through odm-decisions. The `refine-x`
(linearizedSeries) family became a measured-tier family once the
G2-seam root cause was recorded (band table above).

**Unit-suite re-pin.** `test_x13_automatic` T08 (the driver-internal
worked search on the unit's own spiked series, not a corpus case)
re-pinned to the fixed trajectory: landed (0,0,0)(0,1,1) (was the
pre-fix (3,0,0)(0,1,1)), 20-entry chain (was 24), and the single
pass-2 gate now fires filter 5 and restores the reference (was a
keep). The JVM-verified landing surface is the oracle corpus; these
pins guard driver-trajectory regression only (comment recorded at the
test).

**Debug scaffolding disposition.** All `KALOS_DUMP_ODM` stderr dumps
added during the diagnosis were stripped from `src/`
(`outlier_scan_engine.cpp` is back at its pre-slice state, hot loop
included); the functional `ScanRecord` trajectory carrier added to
`OutlierScoringResult` stays (the sweep tool's diagnostic input).
The sweep tool keeps its `KALOS_DUMP_ODM`/`KALOS_DUMP_ARMA` switches
(tools are triage instruments, not shipped surface).

## CI-FDLIBM transcendental routing (2026-11-21)

Machine-independence of the automatic pipeline: every double-precision
transcendental on the estimation/landing/decision trajectory is pinned to the
pinned JVM's bytecode semantics (java.lang.FdLibm kernels, transcribed
operation-for-operation from javap dumps of OpenJDK 21.0.11+10-1-24.04.2;
golden-proved bit-exact against double-captured JVM goldens on 33M+ grid
points AND on every corpus-reached argument recorded through the LD_PRELOAD
argument shim — evidence: tmp_opencode/ci-fdlibm/{dumps,goldens}/, header
provenance table in include/kalos/detail/fdlibm.hpp).

Routed (std::exp/std::log/std::tanh/std::atanh -> detail::fdlibm_*):
arma_optimizer (reflection-coordinate maps), arma_parameters (coordinate
maps), estimation_control (to_coordinates atanh), x13_automatic (decided-log
value map, selection-gate exp, log-likelihood adjustment), transforms
(log/exp back-transform), transformation_decision (AICc value log),
arma_information (scale/damping logs), outlier_scoring (kernel scoring,
extreme-value constants).

Ledger — raw host libm, with recorded reasons (comments at each site):
[SUPERSEDED 2026-11-22 — the CI-FIX-2 subsection below routes every
double-precision site on this ledger to the vendored glibc-2.39 hostlineage
kernels; the JVM-lineage reasons below remain exactly why fdlibm_* is NOT
the target of those routings.]
- cos/sin (ucarima_engine rfr/fr_eval/dfr_eval, decompose_ucarima pnorm):
  the pinned JVM's Math.cos/sin dispatches to the live C2 dcos/dsin stubs —
  IBM-APML lineage shared by glibc and the macOS libm — not the FdLibm
  bytecode (probe: stub-vs-bytecode 337/14753 cos, 399/9507 sin of the
  corpus-reached arguments; stub-vs-glibc 19/16). Routing fdlibm sin/cos
  would break the corpora. The bytecode kernels stay vendored and
  golden-proved for the harness.
- pow (outlier_scoring transitory_change_rate, preparation drift): Math.pow
  is the _dpow intrinsic onto the HOST libm (Math.pow != StrictMath.pow on
  6.4% of integral-exponent pairs); the recorded corpus domain is the single
  pair pow(0.9999, 12), bit-identical across Math/StrictMath/glibc.
- x13_allocation / x13_fit / x13_automatic results-builder exp/log:
  the x13-allocation and x13-fit fixture corpora were captured WITHOUT the
  DisableIntrinsic recipe (capture-x13-allocation.R sets no _JAVA_OPTIONS),
  so their bit claims froze the HotSpot _dexp stub (APML) bits; routing
  fdlibm_exp moved 1-2 ulp at the q_log export arguments and broke 50
  boundary checks at the pinned 1e-15 exp-boundary class. Host-libm bits
  hold that class on every qualified platform; bytecode-recipe consumers
  reach these tables through tolerance bands only. CAVEAT for future
  captures: a corpus whose recipe omits DisableIntrinsic pins STUB bits for
  exp/log/pow/cos/sin — the recipe flag set is part of the corpus contract.
- expm1/log1p: no double call sites exist in the shipped pipeline (the new
  kernels back fdlibm_tanh and the harness); arma_residuals' log-sum-exp is
  missing-row preprocessing on band-claimed paths.
- long-double log/exp/log1p/expm1 (state_space, diffuse_state_space,
  regression_likelihood, prediction_moments): different engine axis, item
  25+ qualification ledger.

Estimation adapter row 1 (landing estimate) moved from Bfgs to
PinnedLevenbergMarquardt (the transcribed JVM LM machine), superseding the
Bfgs product default of maintainer-ruling #2 on measured evidence: with the
transcendentals pinned, Bfgs landing deterministically chose a different
basin than the JVM's LM landing on the four knife-edge cases (8/36 at
worst-rel 0.0622 = the CI run-#17 signature, machine-independent), while the
LM machine lands 0/36 bad, 15/36 bit-exact, worst-rel 5.75e-4, landing-stats
1.7e-9, tables 2708/3783 exact, legacy suite 140/140, shim/hwcaps invariant.
The solver stays explicitly pinned at every request builder.

Band re-measurement (only changed family; decisions untouched, all decision
families bit-exact): diff-search tmean 1e-3 -> 5e-3 (multi/diff0 measured
3.1e-3 — the trial-fit t-stat rides landing arithmetic; deterministic and
bit-noise/hwcaps invariant on the pinned trajectory). No band was widened to
absorb machine variation: the variation the old pins encoded WAS the machine
variation.

### CI-FIX-2 hostlineage routing (2026-11-22) — ledger completion, second lineage

Why a second lineage: the CI-green bar requires the bit claims to survive a
different machine's libm. The fdlibm routing above covers the JVM-bytecode
lineage; the remaining ledger sites froze HOST glibc bits instead. Probe
finding on the qualification machine (Ubuntu 24.04, glibc 2.39-0ubuntu8.8):
its libm is NOT the upstream generic dbl-64 C lineage. sin/cos resolve
through x86-64 multiarch IFUNCs (hand-written asm), and exp/log/pow/asin/
acos/atan2 deviate from the pinned glibc-2.39 C sources on rare points
(three-way harness tmp_opencode/kalos-ci4-fix/hl_proof: vendored-vs-original-
C = 0 mismatches on 17M grid points across all 9 kernels; original-C-vs-
Ubuntu-host = nonzero for every kernel except hypot). Dense-grid equality
with an arbitrary distro libm is therefore unattainable BY CONSTRUCTION and
is not the gate; the gate is (a) corpus-reached-argument replay and (b)
golden invariance of the flipped build, both below.

Vendored kernels — include/kalos/detail/hostlineage.hpp, src/hostlineage*.cpp:
operation-for-operation transcriptions of glibc 2.39 sysdeps/ieee754/dbl-64
(s_sin.c + e_rem_pio2.c/branred.c, e_exp.c, e_log.c, e_pow.c, s_hypot.c,
e_atan2.c, e_acos.c, s_asin.c [proof-only]) with the FMA/TOINT multiarch
branches compiled out (the Shift/non-FMA path is what the generic C
compiles), tables generated by tools/gen_hostlineage_tables.py and
SHA-pinned in tools/hostlineage-glibc-sha256.json against the exact upstream
files (all 8 table objects byte-identical to the originals parsed as C).
LICENSING NOTE: the transcribed upstream files are LGPL-2.1+; they coexist
in this MIT tree as derived math kernels with per-file provenance headers —
flagged for the licensing review alongside the pre-existing JVM-fdlibm
transcription (src/fdlibm.cpp, separate lineage, unmodified by this slice).

Routed (std:: -> detail::glibc_*, 31 calls across 14 source files; census =
distinct-argument replay of all 57 test corpora + 16 golden-capture corpora
through tools/verify_hostlineage --census-only, 32.98M checks):
| kernel | sites | corpus-arg replay vs host libm |
| hypot  | diffuse_state_space x2, regression_likelihood, finite_state_factor, sparse_history, ssq_levmar | 31,745,965 args: 0 divergences |
| cos/sin| ucarima_engine rfr/fr_eval/dfr_eval (4 calls), seats_ucarima_model root finder (2), seats_linear_filters fu_freq (5) | 136,734/890,457 args: 88/627 host divergences, PROVEN INERT (below) |
| exp    | x13_automatic + x13_fit results builders, x13_allocation | 201,066 args: 117 host divergences, PROVEN INERT |
| log    | x13_allocation input-log, x11_pinned.hpp log_domain | 2,009 args: 0 |
| pow    | preparation drift x2, outlier_scoring transitory_change_rate, ucarima_engine stabilization limit | 184 args: 0 |
| atan2  | ucarima_engine c_arg | 76 args: 0 |
| acos   | ucarima_engine root |re| clamp | 12 args: 0 |

Inertness proof for the 832 divergent corpus arguments (sin/cos/exp, plus 19
in the golden-capture corpora): they are arguments where the vendored
lineage differs by 1 ulp from the Ubuntu host bits the goldens were captured
against. Full ctest on the flipped build is 75/75 with every golden
bit-identical (tmp_opencode/kalos-ci4-fix/ctest_flipped_hl.log, ON lane,
RUNPATH-pinned provider) — the divergent results do not reach any bit-claimed
export. After routing, no bit claim READS host libm bits anymore: on another
machine the same golden bits are produced by the same vendored code, which
is exactly what machine independence requires. The shim battery confirms the
mechanism: under ledger-all@100 noise (1 ulp on EVERY distinct reached
host-libm argument) all 22 bit-claim suites are byte-identical to their
unaided runs (tools/ci-shim-invariance.sh; the last two reactions found
were TEST-side expected-value recomputations through raw host pow/log,
since routed to the same vendored lineage the goldens pin).

Ledger — remaining raw host libm (all proof-closed or band-tier):
- regression_likelihood.cpp Cholesky-diagonal log: census-proven UNREACHED
  by every recorded corpus (0 args); kept host, re-check if the corpus set
  grows.
- arma_residuals.cpp log-sum-exp (log1p/exp/log): missing-row preprocessing
  on band-claimed paths only; census args all match host anyway.
- tramo k-logs (tramo_arma_selection / tramo_differencing_decision /
  tramo_outlier_scan): log(n2*n2) cast to int — tier-insensitive by
  construction; census-reached args 0 divergences.
- long-double axis (logl/expl/powl/acosl/expm1l/log1pl: state_space,
  diffuse_state_space, regression_likelihood, prediction_moments,
  x11_musgrave): x87 engine, different lineage and different portability
  story; stays host-qualified under the item-25+ ledger, pinned by the
  ldlog100 battery cell (inert on the qualification machine).

Acceptance tooling (all in-tree): tools/verify_hostlineage.cpp (dense
known-answer grids — informational against patched host libms — plus
--census-only replay of recorded corpora), tools/diagnostics/{libm_shim,
lapack_shim}.cpp + tools/ci-shim-invariance.sh (plain / ledger-all@100 /
lapack1@100 battery; ledger cells are strict post-flip, lapack1 divergences
reported for honest provider-headroom tracking).

CTest runs `verify_hostlineage` against all 59 edge vectors and nine grid
digests. The grid generator explicitly draws the exponent before the
mantissa to reproduce the pinned sequence across C++ compilers. Only
the default quiet NaN generated from non-NaN arguments uses the original
x86 sign in the comparison. Propagated NaNs, payloads, signed zeros and
finite results retain their exact bit patterns.

Provider headroom (lapack1@100 = 1 ulp on EVERY distinct LAPACK/BLAS
top-level output; far beyond any real provider delta, kept as the strict
worst case): four suites react, all in families already documented —
estimation_control drifts only reported band statistics (ll delta
1.71e-13 -> 1.99e-13, orders inside band); x13_automatic_oracle moves the
diff-search tmean worst 3.1e-3 -> 6.25e-3, crossing the 5e-3 band on
multi/diff0/tmean (1 of 13 cases); arma_identification flips one
cancellation-boundary decision; diffuse_state_space loses one bit-equality
on standardized innovations. No band was widened for this: at this noise
level the diff-tmean family would need re-measurement as a product
decision, and no provider in the qualification matrix comes close to
all-outputs-1-ulp (the qualified provider reproduces the goldens exactly,
75/75 on both lanes with the RUNPATH-pinned build).


Automatic requests normalize negative horizon counts to years of twelve months before estimation. An extended series exceeding the signed integer index range or vector length limit raises `std::invalid_argument`.

The fixed and automatic entry points use the same `X13Kernel.updateSpec` mode rule. An explicit pseudo-additive request survives the log/level decision. Without this request, level fits use additive, and log fits use log-additive if requested and multiplicative otherwise. Two raw non-log automatic fits, with outlier detection disabled and enabled, match the public pseudo-additive X-11 and restored final tables. [Public non-log products](../../validation/evidence/native/x13-nonlog-pseudo/automatic-x86_64.txt)
