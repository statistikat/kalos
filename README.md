# Kalos

Experimental C++17 time-series engine extracted from Persephone. The core has no
R, Rcpp, Python or Java dependency. It supports fixed-order SARIMA estimation,
qualified inference and prediction, and the X-11 selection passes and finals.

Both monthly and quarterly series can use the following workflows.

- [Fixed X-13](docs/contracts/x13-fit-contract.md) uses supplied coefficients
  and zero horizons. [Estimated X-13](docs/contracts/x13-estimated-templates.md)
  fits RSA0, RSA1 and RSA2c. [Automatic X-13](docs/contracts/x13-automatic-pipeline-contract.md)
  supports RSA3, RSA4 and RSA5c with backcasts and forecasts.
- The [TRAMO/SEATS pipeline](include/kalos/tramo_seats_pipeline.hpp) links
  preprocessing, decomposition and restoration of deterministic effects.
  The R and Python bindings expose RSA0 through RSA5 and RSAfull.

Use `X13AutomaticRequest` or `TramoFitControl` for estimation spans,
fixed orders or coefficients, outlier settings and calendar effects.
Regression models can estimate internal missing observations and external
regressors jointly. The original observation calendar is retained when
the estimation window is shorter than the series.

Check the fit status before using results. The [contracts](docs/contracts/)
record the supported options and numerical limits for each stage.

## Standalone C++ build

The standalone library requires LP64 OpenBLAS with CBLAS, LAPACK and LAPACKE
(baseline 0.3.34). After installing it, build and test with CMake.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOpenBLAS_ROOT=/path/to/openblas
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix /path/to/install
```

Consumers use `find_package(kalos CONFIG REQUIRED)` and link `kalos::kalos`.
Use `-DKALOS_OPENMP=OFF` for a serial build; OpenMP is otherwise detected optionally.
`KALOS_NUM_THREADS` selects 1–64 owned worker threads (default 2).
`PERSEPHONE_NUM_THREADS` is a compatibility alias; an explicit Kalos setting wins.
No process-wide BLAS/OpenMP policy is changed. Configure the external provider's
thread count separately to avoid oversubscription.

For independent series, include `kalos/batch_fit.hpp` and call
`kalos::fit_batch(count, fit)` with a native callable that takes the input
index and runs the desired Kalos fit:

```cpp
const auto outcomes = kalos::fit_batch(input.size(), [&](std::size_t i) {
    return kalos::x13_automatic_fit(input[i]);
});
```

The batch preserves input order and stores each result or fitting exception in
its input slot. Configure the BLAS provider to one thread before the batch.
The outer team schedules whole fits dynamically, and Kalos suppresses nested
teams. Keep host-language object conversion and callbacks on the calling thread.
An optional interrupt callback runs on the calling thread between groups.

Kalos selects its BLAS and LAPACK provider at build time. The standalone
library and Python binding use the OpenBLAS C API. The
[rkalos source package](https://github.com/statistikat/rkalos#source-installation)
bundles the core and uses R's configured LP64 BLAS and LAPACK by default.
R users can skip the standalone build. Set `KALOS_BLAS_PROVIDER=openblas`
when installing rkalos to compare against the OpenBLAS C API.

See [implementation status](IMPLEMENTATION_STATUS.md), [contracts](docs/contracts/),
and [original provenance](validation/reference/NATIVE_PROVENANCE.md).
This initial series does not promise a stable binary ABI.

On macOS, compiler and OpenBLAS OpenMP runtimes must be the same library.
Configuration runs a joint provider/OpenMP probe and selects serial fallback if
it fails. With Homebrew LLVM and OpenBLAS, use
`-DOpenMP_omp_LIBRARY=/opt/homebrew/opt/libomp/lib/libomp.dylib` (adjust the prefix
for Intel Macs). Never bypass duplicate-runtime errors with environment overrides.

## OpenMP performance

Kalos can parallelize independent series, eligible X-13 outlier positions, X-13
ARMA candidate grids and calendar fits, and TRAMO outlier tables for long scans.
Model-selection decisions and winner searches retain their original order.

For complete-data regressions with at least 64 differenced observations and
16 free regression columns, the pinned Levenberg–Marquardt solver can evaluate
independent finite differences concurrently. It needs at least two free ARMA
parameters. Each worker uses private Kalman and QR buffers. The caller checks
parameter bounds, assembles the gradient in parameter order and chooses the
next step. Similar-sized probes use a static schedule and synchronize at
the end of the parallel region. Batches of independent series retain
dynamic scheduling. The same `KALOS_NUM_THREADS` setting controls both levels.

On one worker, including inside parallel batches, eligible regression fits
can process two adjacent finite-difference probes with SIMD. The two lanes
whiten the shared response and remaining design columns using independent
filter states. Each probe retains its own QR pivots, rank, coefficients and
failure status. Full groups of four design columns use a separate panel
kernel specialized for common monthly models with 14 or 15 states. All
evaluations recompute their results using fit-local scratch space.

Both serial and OpenMP builds can whiten four regression columns together
when the Kalman state has at most 16 entries. Each column keeps its own
innovation and follows the original time and lag order. Long X-13 outlier
scans can filter, project and score eight candidate positions together.
Each position follows the original filter and pivot order. Excluded
positions remain masked and the final scan chooses the winner in the
original order. Short tails, directed rounding and scans with interrupt
callbacks use the scalar scoring loop.

The regression solver applies each Householder reflector to the response
alongside the remaining design columns. Only the design participates in
pivot selection and rank determination. The solver processes up to eight
independent sums together and keeps the original row order within each
sum. On SSE2 and AArch64 targets with GCC or Clang, a two-row by
eight-column SIMD kernel performs the full groups of dot products. The
original response remains available for residuals. With directed
rounding, each reflector updates the design in the original groups of four
and transforms the response separately.

On the same SIMD targets, fully pivoted designs with 16 to 64 columns
and at least as many rows as columns use a row-major work panel under
round-to-nearest. The top row is updated immediately for pivot selection.
The remaining rows receive the previous reflector update as they are
read for the next dot products. The selected pivot column and any exact
norm refresh see the corrected entries. The triangular solve uses the
same column-major QR layout as before. Each solve starts from its inputs.

For SARIMA forecast standard errors, Kalos indexes the nonzero entries of
the current model's transition matrix in lag order. Covariance propagation
keeps the original `(T P) T'` order and uses dense products for directed
rounding or nonfinite inputs. Once the diffuse covariance reaches the
existing cutoff, the filter can propagate only the finite covariance.
The stationary covariance solve updates the remaining columns in the
original pivot order. Each call initializes its own state from scratch.

In earlier isolated four-thread trials against Kalos `29127cc`, X-13 calendar fits
were 5.6% faster and X-13 ARMA fits were 1.2% faster across their respective
Eurostat samples. TRAMO fits in the outlier sample were 1.1% faster. In the
combined build at two threads, the X-13 calendar sample was 4.8% faster and
the TRAMO outlier sample was effectively flat.

The combined build matched all 949 Eurostat cases bit for bit at 1, 2, 4,
and 6 threads. [Full source audit, benchmark cases, and qualification](https://github.com/statistikat/kalos_development_info/blob/main/KALOS_OPENMP_SRC_AUDIT.md)

## Eurostat benchmark by preset

Median elapsed time in milliseconds (ms) includes object construction and
one full Persephone3 fit. The 1 January 2027 run used an Apple M2, macOS
arm64 and R 4.6.2. The two unadjusted monthly Eurostat series are

- **AT industry**, Austrian industrial production (`sts_inpr_m`), January 2005–December 2025, 252 observations.
- **HR aviation**, Croatian air passenger counts (`avia_paoc`), January 2008–August 2026, 224 observations.

The native columns show Kalos `aacaffd` through rkalos `5ab9e2e` and
Persephone3 `2af5702`, using the indicated number of Kalos workers and one
OpenBLAS 0.3.34 thread. The Java column uses JDemetra+ 3.9.0 through
the same application with a warm JVM. Each configuration ran one warm-up
per case and five timed rounds in randomized order. Every timed native
fit reproduced its provider’s single-worker results and warnings byte for byte.

The additional rows use fixed SARIMA orders with estimated coefficients,
individual trading days (TD7), or both. **Fixed order** uses
`(1,1,0)(0,1,1)[12]` and **Airline** uses `(0,1,1)(0,1,1)[12]`.
TD7 keeps six contrasts against Sunday. The supplied weekday matrix also
accounts for Christmas and Easter Monday. Automatic + TD7 selects the
SARIMA orders with those weekday contrasts retained.

All 20 additional specifications matched JDemetra+ 3.9.0 on model orders,
transformation, mean, outlier types and dates, and passed the numerical
checks on both providers. All 43 fitted SARIMA coefficients and 7 of the
20 complete adjusted series were bit-identical on each provider. No fit
matched bit for bit across every field. The largest absolute differences
in adjusted values were 2.32e-07 passengers for HR and 2.27e-13 index
points for AT.

See the [inputs, method and rerun instructions](validation/benchmarks/2027-01-01/),
[Java comparison by case](validation/benchmarks/2027-01-01/java-comparison.csv),
[individual weekday coefficients](validation/benchmarks/2027-01-01/java-weekdays.csv),
[medians for both R BLAS and OpenBLAS](validation/benchmarks/2027-01-01/presets.csv)
and [all 2,530 samples](validation/benchmarks/2027-01-01/samples.csv).
The [replay instructions](validation/benchmarks/2027-01-01/#exact-replay-on-the-same-machine)
let you compare 152 saved outputs byte for byte on the same setup.

### X-13

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 4.7 | 4.7 | 4.7 | 4.8 | 4.8 | 44.3 |
| RSA0 | HR aviation | 4.1 | 4.2 | 4.2 | 4.2 | 4.2 | 37.6 |
| RSA1 | AT industry | 10.8 | 10.6 | 10.6 | 10.7 | 10.7 | 56.6 |
| RSA1 | HR aviation | 61.2 | 54.2 | 52.5 | 54.1 | 54.6 | 239.8 |
| RSA2c | AT industry | 14.3 | 13.1 | 12.6 | 12.8 | 13.1 | 73.7 |
| RSA2c | HR aviation | 31.5 | 28.2 | 27.0 | 27.9 | 28.1 | 136.2 |
| RSA3 | AT industry | 76.8 | 71.6 | 68.3 | 67.6 | 68.5 | 135.3 |
| RSA3 | HR aviation | 263.8 | 228.7 | 212.1 | 215.4 | 216.7 | 801.5 |
| RSA4 | AT industry | 52.0 | 44.5 | 42.2 | 42.4 | 42.8 | 118.7 |
| RSA4 | HR aviation | 289.6 | 242.7 | 221.9 | 225.9 | 226.5 | 850.5 |
| RSA5c | AT industry | 63.3 | 54.1 | 50.2 | 51.1 | 51.5 | 152.7 |
| RSA5c | HR aviation | 448.7 | 333.6 | 290.4 | 289.4 | 291.9 | 1,466.4 |
| Fixed order | AT industry | 7.0 | 7.1 | 7.2 | 7.3 | 7.2 | 45.1 |
| Fixed order | HR aviation | 6.5 | 6.6 | 6.8 | 6.8 | 6.8 | 39.4 |
| Automatic + TD7 | AT industry | 36.3 | 34.3 | 33.1 | 33.6 | 34.0 | 101.6 |
| Automatic + TD7 | HR aviation | 676.9 | 518.6 | 452.3 | 445.9 | 449.6 | 2,395.7 |
| Airline + TD7 | AT industry | 9.4 | 9.5 | 9.5 | 9.5 | 9.6 | 47.3 |
| Airline + TD7 | HR aviation | 7.4 | 7.5 | 7.5 | 7.5 | 7.7 | 46.2 |
| Fixed order + TD7 | AT industry | 7.5 | 7.6 | 7.8 | 7.6 | 7.7 | 44.3 |
| Fixed order + TD7 | HR aviation | 7.2 | 7.3 | 7.3 | 7.3 | 7.4 | 46.3 |
| Fixed order + supplied weekdays | AT industry | 8.5 | 8.5 | 8.5 | 8.5 | 8.5 | 48.7 |
| Fixed order + supplied weekdays | HR aviation | 8.3 | 8.3 | 8.6 | 8.6 | 8.6 | 47.6 |

### TRAMO–SEATS

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 5.5 | 5.5 | 5.7 | 5.6 | 5.6 | 36.6 |
| RSA0 | HR aviation | 7.1 | 7.1 | 7.1 | 7.2 | 7.2 | 42.2 |
| RSA1 | AT industry | 7.7 | 7.7 | 7.8 | 7.8 | 7.8 | 44.6 |
| RSA1 | HR aviation | 8.4 | 8.5 | 8.6 | 8.6 | 8.7 | 49.5 |
| RSA2 | AT industry | 8.6 | 8.7 | 8.8 | 8.7 | 8.8 | 50.7 |
| RSA2 | HR aviation | 8.7 | 8.7 | 9.0 | 9.1 | 9.1 | 47.7 |
| RSA3 | AT industry | 20.4 | 20.1 | 19.8 | 19.8 | 19.9 | 70.3 |
| RSA3 | HR aviation | 13.5 | 13.5 | 13.7 | 13.6 | 13.7 | 57.2 |
| RSA4 | AT industry | 17.3 | 17.5 | 17.5 | 17.5 | 17.8 | 62.9 |
| RSA4 | HR aviation | 22.2 | 22.2 | 22.5 | 22.3 | 22.6 | 77.0 |
| RSA5 | AT industry | 22.3 | 22.3 | 22.9 | 22.3 | 22.4 | 76.8 |
| RSA5 | HR aviation | 33.0 | 29.5 | 27.5 | 27.6 | 27.7 | 107.9 |
| RSAfull | AT industry | 20.2 | 20.0 | 20.1 | 19.8 | 20.2 | 75.7 |
| RSAfull | HR aviation | 32.6 | 31.8 | 32.1 | 31.9 | 32.1 | 102.6 |
| Fixed order | AT industry | 7.5 | 7.5 | 7.7 | 7.7 | 7.7 | 42.4 |
| Fixed order | HR aviation | 6.6 | 6.5 | 6.6 | 6.6 | 6.7 | 37.5 |
| Automatic + TD7 | AT industry | 17.1 | 17.0 | 17.1 | 17.1 | 17.2 | 66.0 |
| Automatic + TD7 | HR aviation | 21.3 | 21.0 | 21.2 | 21.1 | 21.4 | 74.4 |
| Airline + TD7 | AT industry | 6.9 | 6.9 | 7.0 | 7.0 | 7.0 | 44.0 |
| Airline + TD7 | HR aviation | 14.7 | 14.8 | 14.7 | 14.7 | 14.9 | 56.2 |
| Fixed order + TD7 | AT industry | 7.5 | 7.5 | 7.5 | 7.5 | 7.6 | 42.7 |
| Fixed order + TD7 | HR aviation | 7.7 | 7.7 | 7.7 | 7.7 | 7.7 | 45.1 |
| Fixed order + supplied weekdays | AT industry | 8.6 | 8.7 | 8.7 | 8.7 | 8.8 | 44.0 |
| Fixed order + supplied weekdays | HR aviation | 8.8 | 8.7 | 8.8 | 8.9 | 8.9 | 47.5 |
