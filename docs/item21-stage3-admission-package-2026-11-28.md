# Item 21-I stage 3 — the rsa4/rsa5c admission decision package (2026-11-28)

Decision package for the stage-3 refusal-ladder ruling: with the native ATD
machine (stage 1) and the EasterDetectionModule battery (stage 2) landed on
the core, should the wrapper admission of the pinned automatic templates
`rsa4`/`rsa5c` be un-refused? This slice ships **no production code**: every
behavior statement below was produced by LIVE calls against the installed
lanes and the working trees during this session, and every measurement is
reproducible from the scratch drivers listed in §9.

Lanes used (live identities, not source reading):

* kalos core: HEAD `f038e0e` (stage 2 landed); the native replay probes link
  the up-to-date `tmp_opencode/m18-easter/build-rel/libkalos.a` (verified no
  kalos source newer than the archive);
* rkalos: scratch-installed lane `tmp_opencode/m18-rkalos/lib9036omp`,
  package 0.1.0.9036, `core_version()$commit = ec3f3a64dc2678661f0b2fd899472faa1a0fab8e`
  (the **stage-1** vendored core — the consumers are NOT yet on stage 2);
* pykalos: `tmp_opencode/m19-pykalos/venv`, same core commit `ec3f3a64…`;
* persephone3: working tree, loaded LIVE with `pkgload::load_all()` (a scratch
  `R CMD INSTALL` is blocked on this host: R 4.5.3 ignores `R_LIBS` and the
  lazy-load step fails for the full NAMESPACE against the scratch-library
  split — minimal-repackage probe isolates it to the host, not the package);
* JVM reference: pinned jarcache (rjd3 3.9.0), bridge intrinsic domain
  (`-XX:DisableIntrinsic=_dexp -XX:DisableIntrinsic=_dlog`), single-thread
  native lanes (`OPENBLAS_NUM_THREADS=OMP_NUM_THREADS=KALOS_NUM_THREADS=1`),
  all timed runs `nice -n 10` with load brackets in the battery logs.

## 1. The admission/refusal surface today, live at every layer

The three layers refuse **independently** and today they refuse in different
places. Recorded live this session (`out/r-transcript.txt`,
`out/py-transcript.txt`, both doubled captures byte-identical):

* **Wrapper (persephone3 tree).** `perX13(AirPassengers, "rsa3")` fits
  (class `x13Single`); `rsa4` and `rsa5c` are refused by name at specification
  construction: *"template 'rsa4' is outside the qualified native envelopes
  (automatic and restricted): the pinned JDemetra+ rsa4 specification carries
  the TD2/leap-year (test REMOVE) and Easter (test ADD) regressors; calendar
  detection is deferred (21-I)… No Java fallback was used."* The refusal table
  is `R/backend_native.R:77-89` (`backend_native_auto_refusals`, keys
  exactly `rsa4, rsa5c`), checked by `backend_native_check_template` at
  `R/backend_native.R:107-114`.
* **rkalos envelope (stage-1 lane).** The four flags answer live: `calendar`,
  `easter`, `user_variables` → `unsupported:x13 automatic fit defers
  calendar/easter/TD/user detection (21-I)`; `trading_days` → `available`.
  `capabilities()$automatic_fit$deferred` carries the same deferral as prose
  (`R/capabilities.R:131`), `regression.user_detection = FALSE`. The envelope
  formals are 20 names ending in the four flags
  (`R/native_x13_automatic_fit.R:73-76`); **no** `td_clustering`,
  ATD-tolerance, Easter-duration or coefficient knob exists (live
  `formals()` check). The bridge maps only the four flags
  (`src/rcpp_x13_automatic.cpp:482-485`), so every native request field for
  the two detection machines stays at its header default.
* **pykalos (venv).** Same matrix live (`use_calendar_detection`,
  `use_easter_detection`, `use_user_variables` → deferred status verbatim;
  `automatic_trading_days` → `available`); `capabilities()["automatic"]
  ["deferred"] = ('calendar', 'easter_detection', 'user_variables')`
  (`bindings/module.cpp:792`). `**overrides` is whitelisted to
  `_X13_AUTOMATIC_DEFAULTS` (`src/pykalos/__init__.py:395`), and
  `x13_automatic(..., td_clustering=8)` raises live: *"TypeError: unexpected
  x13_automatic specification keys: td_clustering"*.
* **Core.** kalos HEAD refuses only calendar/user request flags
  (`src/x13_automatic.cpp:2774`): TD and Easter run. The **vendored** stage-1
  copies inside the consumers (`rkalos/src/kalos/src/x13_automatic.cpp:2599`)
  still refuse calendar + EASTER + user — so a stage-2 re-vendor of both
  consumers is a prerequisite of any un-refusal, independent of the wrapper
  decision itself.

## 2. What admission must express: the live request-flag audit

The two refused templates were dumped field-by-field from their pinned proto
buffers through the live JVM (`M20Probe` specinfo echo; the pinned hex is
grep-extracted verbatim from the frozen `m16-p7/P7Probe.java` — sha256
`9e037826…` — and the `hexEqFromString`/roundtrip witness is `true true` for
both templates in all nine live cells):

```
rsa3  td=NONE lp=None      test=None   autoAdjust=false   easter=Unused/None/8
rsa4  td=TD2  lp=LeapYear  test=Remove autoAdjust=true    easter=Easter/Add/8
rsa5c td=TD7  lp=LeapYear  test=Remove autoAdjust=true    easter=Easter/Add/8
```

The complete delta rsa3→rsa4 is exactly {TD_NONE→TD2, None→LeapYear,
None→Remove, autoAdjust→true, easter Unused→Add}; the delta rsa4→rsa5c is
**only** TD2→TD7. Everything else is identical and already in the qualified
envelope: `userDefinedVars=0 fixedOutlierVars=0 interventions=0 ramps=0`,
mean off, `regAicDiff=0.0`, transform `Auto/…/-2.0`, outliers
`AddOne/3 types/maxiter 30/tcrate 0.7`, automodel on, and the full X11Spec
echo byte-equal across the three templates (mode Undefined, msr filter,
B3 cross-validation, σ 1.5/2.5, hendersonFilterLength 0, forecastHorizon −1).

Consequences, both proven live:

* the **rsa4 flag closure is reachable on today's envelope defaults** —
  ATD default clustering is the td2 shape (`kalos/include/kalos/x13_automatic
  .hpp:124`: `int td_clustering=0;  // 0 = td2 (the rsa4 shape); td7 = 8`),
  and the frozen native replays map rsa4 to `td_clustering = 0`, rsa5c to
  `td_clustering = 8` (`easter/drivers/ea_replay.cpp:132,134`);
* the **rsa5c shape is inexpressible at both consumer boundaries** — no flag,
  bridge mapping, or override key carries `td_clustering` (live refusal
  above). Admitting rsa5c therefore requires a `td_*` pass-through in both
  envelopes plus bridge, not just re-vendoring.

## 3. Landing divergence: what un-refusal actually moves

A new native probe (`drivers/m20_comp_replay.cpp`, linking the HEAD-source
archive) and an extended live JVM probe (`drivers/M20Probe.java`, ATD/EAS
`Info` arrays with the full `getAICC()` streams, landed descriptions, and the
d11final/d12final/d13final/d18 series at `%.17g`) ran all nine cells
{rsa3, rsa4, rsa5c} × {clean, tdeff, air}, doubled and byte-identical
(run1 == run2, 9/9 on both engines, modulo the timing line).

Verification chain (frozen evidence first, then the new measurements):

* corpora generators byte-identical to the frozen P7Probe/EaProbe sources
  (`clean`/`tdeff` methods diff-empty; `AIR` array identical in all four
  driver sources);
* the live JVM battery reproduces the frozen `m16-p7/runA` numbers
  bit-for-bit in all nine cells (the three rsa3 cells match whole; the six
  easter cells match on every shared field — the only diffs are the `ll0
  eff=/np=` fields this probe additionally prints, which makes its streams
  byte-equal to the frozen EaProbe captures: `det-stream==EaProbe` 6/6);
* the native battery's decision streams are byte-identical to the frozen
  native replays (`det-stream==frozen` 9/9) and the selected-model facts
  carry the frozen values (`aicc=1627.3301150509885`,
  `aicc=1279.6639390610958`, orders and ll equal).

Landed variables (native `landed` lines; JVM variable list — native `mean`
maps to the JVM `const` variable):

| cell | native | JVM |
|---|---|---|
| rsa3/clean | — | AO, AO, AO |
| rsa4/clean | — | AO, AO, AO |
| rsa5c/clean | — | AO, AO, AO |
| rsa3/tdeff | AO(1999-01) | AO |
| rsa4/tdeff | td | td |
| rsa5c/tdeff | td ×6 | const, td |
| rsa3/air | — | — |
| rsa4/air | td, easter, AO(1951-05), AO(1954-02) | td, easter, AO(1951-05) |
| rsa5c/air | td ×6, easter, AO(1951-05) | td, easter, AO(1951-05) |

Landing divergence vs the same-engine rsa3 baseline (max/mean abs delta):

```
NATIVE                       d11final      d12final      d13final          d18
clean  rsa4/5c                    0/0           0/0           0/0           0/0
tdeff  rsa4                 142.7/42.8     48.49/8.5    197.2/43.2       1.045/1
tdeff  rsa5c                157.9/44.7     48.14/7.7    197.2/43.2       1.059/1
air    rsa4                 11.31/2.15   2.909/0.954  0.0459/0.0077   0.0235/0.0082
air    rsa5c                11.29/2.28   3.364/1.01   0.0580/0.0083   0.0314/0.0086
LIVE JVM
clean  rsa4/5c                    0/0           0/0           0/0           0/0
tdeff  rsa4                 151.8/42.6   58.91/9.44    202.3/42.9       1.045/1
tdeff  rsa5c                155.9/44.6    61.3/8.45       202.3/42.9    1.059/1
air    rsa4                  9.857/2.02   2.916/0.889  0.0505/0.0072   0.0235/0.0081
air    rsa5c                11.29/2.28   3.364/1.01   0.0580/0.0083   0.0314/0.0086
```

and native-vs-live-JVM, same request (max abs delta / max ulp distance):
clean ≤ 2.1e-14/3u and d18 0/0u in all three specs; tdeff rsa4/rsa5c
≤ 1.5e-11/130u and ≤ 2.5e-8/8.3e4u; air rsa3 7.96e-13/14u, air rsa5c
2.84e-13/5u; the one genuine cross-engine landing gap on an admitted-shape
request is **air/rsa4, 4.38 / 1.92e14 u**, exactly the extra AO(1954-02) of
the §4 ODM-boundary class. The tdeff/rsa3 row (27.2) is the pre-existing
baseline gap (below), not admission exposure.

Readout: on calendar-free data un-refusal is a **bit-identical no-op in both
engines** (clean row: zero on every component, every spec). Where calendar
effects exist, the landing moves by design — every component, d11 up to
~1.6e2 on the td-effect synthetic — consistent in order of magnitude between
the engines. This is the same read the probe dossier §2/R5 gave from the JVM
battery alone, now confirmed native-vs-native on the HEAD source.

## 4. Residual exposure (restated from the frozen evidence — not re-litigated)

* **ODM-boundary AO, the `rsa4/air` class.** The frozen native replay accepts
  the borderline AO on `t = −3.9014901208830359` against
  `cv = 3.8898377639404154` (`replay-rsa4-air-native.out:26` scan `pos61`,
  landed line 35; margin 0.0117) and lands AO(1954-02) in addition to
  AO(1951-05); the frozen JVM capture lands AO(1951-05) only
  (`captures/rsa4-air.out:41-44`). All ATD/EAS bits and paired likelihoods
  agree ≤ 7 ulp — the divergence is the scan decision at a 0.3 %-of-cv
  margin, the measured face of dossier risk R1 on the outlier side. Precision
  note for the frozen record: the easter README's parenthetical phrases this
  borderline in terms of AO 1951-05, but the scan ordinal and both landed
  lists tie the 3.9015 firing to pos 61 = AO(1954-02) while the JVM does
  land AO(1951-05); this package states the dates as the captures record
  them. The README is under `SHA256SUMS.csv` and stays untouched.
* **Easter decision margins.** The `rsa5c/tdeff` round flip keeps the dossier
  centerpiece: bests `−1 → 0 → −1` with raw-AICC margins
  2.0876 / 21.0521 / **0.768981** (`easter/tables/eas-firings.csv:10-11`).
  The margin-floor policy stands: decision bits are pinned only where every
  margin ≥ 0.1 raw AICC; the 0.768981 shape is pinned by exact event-stream
  replay, not corpus agreement.
* **Pre-existing baseline gaps, orthogonal to admission.** On `clean` the JVM
  lands three AOs and picks ARIMA 0 1 1 0 1 1 while the native core lands
  nothing at 0 0 0 0 1 0 (the 21-H degenerate-variance gap), finals still
  agree to ≤ 2.1e-14; on `tdeff` the rsa3 baseline itself splits engines
  (27.2 d11 max — log-selection/ODM boundary, already in the stage-1 README).
  Both exist today on the admitted rsa3 path and no option below changes
  them; they are stated so the package is not read as claiming cross-engine
  identity on the baseline.

## 5. Cost anchors (this session, load-bracketed, nice −10)

Single-fit wall time, JVM bridge domain: 0.36–2.28 s per cell; native HEAD
replay, single thread: rsa3/air 1.26 s, rsa4/air 1.74 s, rsa5c/air 1.75 s,
clean 4.6–5.5 s (degenerate search), tdeff 47–66 s (detection-dominated
synthetic). The stage-2 battery cost anchor holds: the Easter battery adds
≈ +0.1 s median per full fit (dossier §2 / tier3 timing lane). Un-refusal
itself moves no new compute — the machines already run whenever their flags
are set; it changes which requests are let in.

## 6. The honesty-pin inventory (what must move, per option)

Verified line-for-line this session. Wrapper: `R/backend_native.R:77-89`
(refusal table), `:107-114` (dispatch), the rsa3 decode table at `:158-189`
(one table per admitted template is required), and the fingerprint canonical
`native_auto_canonical_text("rsa3", …)` hardcoded at `:535`; pins
`inst/tinytest/test-backend.R:41,:146`,
`test-backend-reinitialization.R:21`, `test-native-x11-mstats.R:145-146`,
`test-native-x13-iforecast.R:140`, `test-parity.R:285,:288,:1098`,
`tools/verify-nojava.R:35-45,:151`, `IMPLEMENTATION_STATUS.md:310` (mentions
also at :67, :411-414, :1038, :1216). rkalos: `R/capabilities.R:131` (deferred
prose), `R/native_x13_automatic_fit.R:76` (flag surface),
`src/rcpp_x13_automatic.cpp:482-485` (four-flag bridge), the vendored gate
`src/kalos/src/x13_automatic.cpp:2599`; pins
`inst/tinytest/test-native-x13-automatic.R:392-395,:437-443,:444-452,:465-467,:546`.
pykalos: `bindings/module.cpp:792` (deferred tuple),
`src/pykalos/__init__.py:395` (overrides whitelist); pins
`tests/test_request_validation.py:455-463,:465`,
`tests/test_x13_automatic.py:208-219`. kalos: the roadmap 21-I line and this
package close the documentation loop; the frozen evidence tree stays under its
own hashes.

## 7. Options, priced

**(A) Keep the refusals.** The wrapper table, both envelopes and all §6 pins
stay; the M4 gap remains the documented product boundary (rsa4/rsa5c →
`backend = "rjd3"`). Cost: nothing. What it costs users: §3 shows precisely
what they cannot get natively — the td/easter landings on calendar-bearing
data (d11 moves up to ~1.6e2 there), and nothing at all on clean data (bit
zero on every component).

**(B) Admit rsa4 only.** Measured as reachable in §2: rsa4's closure equals
the envelope defaults (`td_clustering = 0` is the td2 shape; the easter flag
already exists and runs the stage-2 battery at the pinned defaults; the flag
audit shows no user/intervention/ramp surface to pass). Movement: stage-2
re-vendor in rkalos and pykalos (mechanical, unpicks their core gate);
wrapper rsa4 decode table + fingerprint template name + refusal-table entry;
§6 pins flip polarity (refusals become positive assertions); the M4-gap
fixtures become rsa4 demand oracles (dossier §5 corpus floor); the §4
ODM-boundary AO becomes **live native behavior** on air-class data and must
be disclosed, per the Tier-3 "no fixture-bit-exactness claimed" convention.
Not needed: any new pass-through knob.

**(C) Admit rsa4 + rsa5c.** Everything in (B), plus the `td_clustering`
pass-through at both envelopes and the bridge (the live TypeError is the gap
statement), a td7-shaped pin corpus whose decisions satisfy the ≥ 0.1 margin
floor, and a wrapper decode table for the td7 template. The td7 replay
machinery already bit-matches the JVM decision streams (stage-2 evidence and
§3's native battery), so the pass-through is plumbing over qualified
behavior — but it widens the envelope beyond the decoder-default shapes,
which the dossier's "nothing is promoted" envelope principle (§1: request
data arrives as pinned module state, not knobs) should be amended to allow.

Not offered: TD-only admission. The probe dossier priced it as internal only
and it stays so: both templates always request Easter (TEST_ADD), so
template-level admission cannot complete while the easter flag refuses — and
since stage 2 that asymmetry no longer buys risk reduction anyway.

## 8. Decision asks

1. Choose A, B or C. The §3/§4/§5 measurements price each; nothing beyond
   them is needed to choose.
2. If moving: ratify the re-vendor sequence (kalos stage-2 lane → rkalos →
   pykalos → wrapper tables), since every consumer today still vendors the
   stage-1 core (`ec3f3a64…`) that refuses the easter flag at its own gate;
   ratify the §6 pin list as the polarity-flip inventory (refusal assertions
   become admission assertions, none deleted); and ratify the §4 disclosures
   (borderline-AO cross-engine statement, 0.768981 event-stream replay pin,
   21-H baseline gaps restated unchanged).
3. If C: ratify the envelope amendment that promotes `td_clustering` (and
   only `td_clustering`) from pinned default to request data, and the td7
   margin-floor qualification corpus.

## 9. Reproduction

Scratch tree `tmp_opencode/m20-stage3/` (drivers, run dirs, logs; all battery
outputs doubled and byte-identical modulo timing lines):

* `drivers/M20Probe.java` (sha 3b572e32…), templates loaded verbatim from
  `jvm/pinned-hex.txt` (sha 9e037826…, grep-extracted from `m16-p7/P7Probe
  .java`); battery `drivers/run_m20_jvm.sh` → `jvm/run{1,2}/`;
* `drivers/m20_comp_replay.cpp` (sha 84114132…) built against the HEAD-source
  archive; battery `drivers/run_m20_native.sh` → `nat/run{1,2}/`;
* verification drivers `drivers/verify_jvm_battery.py`,
  `drivers/diff_vs_runA.py`, `drivers/check_corpora.py`,
  `drivers/divergence_m20.py` → `out/divergence-tables.txt` (sha 273e60d1…);
* live transcripts `drivers/transcript_consumer_boundaries.R` →
  `out/r-transcript.txt` (sha b0d8e841…) and `drivers/transcript_pykalos.py`
  → `out/py-transcript.txt` (sha 00d08357…);
* spot fingerprint of the centerpiece cell: `jvm/run1/rsa4-air.out`
  (sha d39c1561…), `nat/run1/rsa4-air.out` (sha 97e7e88b…).

Cross-checked against (untouched): `m16-p7/runA/` frozen JVM battery,
`kalos/validation/evidence/native/calendar-detection/easter/{captures,replay,
tables}/` frozen stage-2 evidence, the rkalos lane fixtures (the live flag
matrix above is built from the installed `oracle-facts.csv`/`inputs.csv`).
