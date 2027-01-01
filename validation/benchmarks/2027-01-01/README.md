# Single-fit timings, 1 January 2027

The [Kalos tables](../../../README.md#eurostat-benchmark-by-preset) show the
OpenBLAS measurements. [Presets](presets.csv) also includes R BLAS. The
[2,530 observations](samples.csv) and [ranges](summary.csv) are in milliseconds.
These measurements describe this host and these inputs. Timing variation
between runs makes small differences hard to interpret.

## What was measured

[Croatian air passenger counts](cases/HR_air_RSA5c.dat) come from Eurostat
`avia_paoc` and [Austrian industrial production](cases/AT_ind_RSA5c.dat)
from `sts_inpr_m`. These files contain the actual 224 and 252 monthly
values used. The first line holds the legacy case label and start date.
The driver selects each of six X-13 and seven TRAMO/SEATS presets separately.

[The driver](benchmark.R) times construction of the Persephone3 object and
its `run()` method. It captures warnings during execution. After timing, it
checks completion and finite adjusted series. Each native run compares the
serialized raw fit, normalized result and warnings against the one-worker
warm-up for that provider. Java timings use a warm JVM. They do not measure
Java startup or establish numerical agreement between engines.

Each configuration warms every case once and times five rounds of 46
individual fits. The case order is randomized with seed 42042. R BLAS and
OpenBLAS each use five worker counts, followed by one Java configuration.
The 230 Java observations appear in both provider summaries.

## Fixed orders and individual trading days

The [specifications](specifications.R) add five variants for each of the
two series and two methods. Fixed orders leave all SARIMA coefficients
free to estimate. The variable `preset` in the samples identifies either
a stock preset or one of these variants.

| ID | Template | Monthly SARIMA orders | Weekday regressors |
| --- | --- | --- | --- |
| fixed | RSA0 | (1,1,0)(0,1,1) | None |
| td7 | RSA3 | Automatically selected | Built-in TD7 |
| airline-td7 | RSA0 | (0,1,1)(0,1,1) | Built-in TD7 |
| fixed-td7 | RSA0 | (1,1,0)(0,1,1) | Built-in TD7 |
| fixed-calendar | RSA0 | (1,1,0)(0,1,1) | Supplied contrasts |

TD7 retains all six Monday–Saturday contrasts against Sunday, without
selection or leap-year adjustment. The supplied matrix comes from
`genTd()` with Christmas and Easter Monday, extending through the forecast
horizon. Its generation precedes the timer. Both engines estimate the
weekday effects. Sunday is derived as the negative sum of the six estimates.

### Live Java agreement

All 20 additional specifications matched JDemetra+ 3.9.0 on model orders,
transformation, mean, outlier types and dates, and passed the numerical
checks on both providers. For each provider all 43 SARIMA coefficients
and 19 of 20 log likelihoods matched bit for bit. The largest absolute
differences in adjusted values were 2.32e-07 passengers for HR and
2.27e-13 index points for AT. The largest scaled difference was in the
irregular forecast for HR with TRAMO/SEATS, fixed orders and TD7.

| Native BLAS | All fields bit-identical | Entire SA series bit-identical | Weekday coefficients bit-identical | Bit-identical values | Largest scaled error |
| --- | ---: | ---: | ---: | ---: | ---: |
| R BLAS | 0/20 | 7/20 | 58/112 | 24,505/35,928 | 9.3e-10 |
| OpenBLAS | 0/20 | 7/20 | 59/112 | 24,589/35,928 | 9.3e-10 |

The [comparison](compare.R) uses unrounded outputs from the warm-up.
Every repetition and native worker count must reproduce those fields on
its own backend. The [case report](java-comparison.csv) counts individual
binary64 matches. The [field report](java-fields.csv) gives counts, the
largest absolute error, its one-based position and both values. Weekday
positions 1 through 7 are Monday through Sunday. The fields include six
components, their forecasts, original-series forecast standard errors,
residuals, SARIMA and outlier estimates, log likelihood, weekday
coefficients and inference, and the joint F statistic and p-value.

Orders, log and mean flags, outlier identities, trading-day labels,
test names, lengths and time domains must match exactly. Every numerical
field must be finite and meet the existing comparison rule
`max(abs(native - java)) / max(1, max(abs(java))) < 1e-8`.
The bitwise check compares all eight bytes of each double independently.
SA denotes the adjusted series.

The [individual weekday estimates](java-weekdays.csv) give both engines’
coefficients to 17 significant digits, their absolute difference and the
bitwise comparison. The 112 values per provider include 16 derived Sunday
coefficients. The largest absolute coefficient differences were 6.09e-11
with R BLAS and 5.09e-11 with OpenBLAS.

## Environment

- Apple M2, macOS 27.0.1 arm64, R 4.6.2, Rcpp 1.1.2 and Homebrew LLVM
  Clang 23.1.7. The rkalos build uses C++17, OpenMP and
  `-ffp-contract=off`. It compiles `ssq_deviances.cpp` at `-O3` and the
  remaining translation units at `-O2`.
- The two rkalos builds report Kalos
  [aacaffd](https://github.com/statistikat/kalos/commit/aacaffdf354d63ed62489590c8224b8c5026e0cf).
  The source trees of [rkalos 0.9.1](https://github.com/statistikat/rkalos/commit/5ab9e2e431aea778b6e8580516f343a5aafdf032)
  and [Persephone3 0.1.0](https://github.com/statistikat/persephone3/commit/2af570296f0217cc3f53521a964f51b435df629d)
  match those used for the paper's replication archive. Kalos `f13aa30`
  and rkalos `1bfec52` are the corresponding merges with identical file trees.
- R-configured BLAS and LAPACK 3.12.1, or LP64 OpenBLAS 0.3.34 with
  [runtime verification](limit.R) of one BLAS thread. Kalos uses one,
  two, four, five or six workers as recorded in each row.
- JDK 21.0.11, rjd3x13 and rjd3tramoseats 3.9.0, rjd3toolkit 3.9.1 and
  rjd3jars 0.0.6. The [JAR hashes](jars.sha256) are relative to the R
  library containing the reference packages.

## Verify or repeat

From this directory, check the files and recompute every displayed median
with the Python standard library.

```sh
shasum -a 256 -c SHA256SUMS
python3 verify.py
Rscript --vanilla test-comparison.R
```

For a new run, install the two rkalos builds into separate libraries.
Each library path must also make Persephone3 available. The R BLAS
path needs the Java reference packages and a configured rJava. Set
`JAVA_HOME` to the JDK. The [OpenBLAS probe](blas_thread.c) uses
`dlopen` and requires the OpenBLAS thread-control symbols. This rerun
targets the macOS configuration above. The destination must be new.

```sh
export R_BLAS_LIBRARY=/absolute/path/to/r-library
export OPENBLAS_LIBRARY=/absolute/path/to/openblas-library
bash rerun.sh /absolute/path/to/new-run
```

[The script](rerun.sh) writes eleven raw CSV files under `new-run/bench`
and saves the unrounded projections in its `capture` subdirectory.
It then checks the Java comparisons and prints both OpenBLAS tables. Run `python3 verify.py /absolute/path/to/new-run/bench`
again to summarize the files without refitting.

### Exact replay on the same machine

The [output hashes](replay.sha256) come from the optimized build before
the documentation and regression-test changes. They cover all 92 native
snapshots (46 requests on two providers), including the raw fit, normalized
result and warnings. They also cover the 60 projections for the additional
specifications (20 requests each on R BLAS, OpenBLAS and Java). The timing
columns are deliberately excluded.

To check a fresh run against those files, start in this directory and
substitute the destination used above.

```sh
manifest="$PWD/replay.sha256"
(cd /absolute/path/to/new-run/bench && shasum -a 256 -c "$manifest")
```

This is a byte comparison of R serialization files. It requires the same
builds, providers, runtime and serialization metadata. For comparisons
between engines or across platforms, use the field-level checks above.

## Other measurements on 1 January

- [Direct C++ samples](cpp-samples.csv) and [medians](cpp-summary.csv)
  cover seven automatic X-13 requests. They time the engine call alone.
- [Batch times](batch.csv) include object construction, serialization and
  hashing for 949 requests. Each run reproduced its own scalar baseline,
  including the 12 refusals. Each configuration has one elapsed time.
- [Historical comparisons](historical-summary.csv) cover 39 monthly and
  quarterly cases and 585 output fields.
- [Matched fixed-order samples](matched-raw.csv) and [summary](matched-summary.csv)
  come from [the 64-case verifier](../../reference/verify-arma-fits.R)
  on R 4.5.2 with JDK 27. Fit-only and setup-inclusive totals are reported
  separately. Each mean divides the median of three totals by 64.

### Fixed-order estimation without decomposition

The [matched timing study](matched-summary.csv) has a separate
[64-case audit](compare-fixed.R). It covers eight SARIMA models, two
frequencies, complete and gapped data, and two transformation settings.
The [field results](fixed-fields.csv), [case results](fixed-cases.csv)
and [summary](fixed-summary.csv) cover 128 comparisons against the
JDemetra+ X-13 and TRAMO estimators. All 976 values passed the existing
fit-specific tolerances. 418 were bit-identical, including every fixed
coefficient and count. None of the 128 full fit pairs were bit-identical.
The maximum absolute difference in freely estimated ARMA coefficients
was 4.96e-07. This study uses different data, model constraints and
optimizer controls from the full Persephone3 fits above.

To repeat this independent audit from the Kalos root, use the same
R 4.5.2 and Java environment as the [fixed-order verifier](../../reference/verify-arma-fits.R)
and a new destination directory.

```sh
R --vanilla --slave -e 'source("validation/benchmarks/2027-01-01/compare-fixed.R")' --args /absolute/path/to/new-audit
```
