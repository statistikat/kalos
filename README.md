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

Each table reports median elapsed time in milliseconds (ms) for a single
Persephone3 fit, including object construction. The December 26, 2026 run
used macOS arm64 and R 4.5.2. Each preset uses two monthly Eurostat series.

- **AT industry** is Austrian unadjusted industrial production (`sts_inpr_m`), January 2005–December 2025, 252 observations.
- **HR aviation** is Croatian air passenger counts (`avia_paoc`), January 2008–August 2026, 224 observations.

The Kalos columns use core `34405b7` through rkalos `dcd743b` and
Persephone3 `a3faf6b`. Thread counts refer to Kalos OpenMP workers.
OpenBLAS 0.3.34 used one thread throughout. The Java column uses
JDemetra+ 3.9.0 through Persephone3 `6a8cd78` with a warm JVM.

Each configuration ran one warm-up and five timed fits per case, one fit
at a time, with randomized case order. All 26 cases completed on both
backends. At every thread count, native results and warnings matched the
single-thread Kalos `d64423d` baseline byte for byte after excluding the
recorded core revision. Java timings are a separate comparison.

### X-13

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 5.2 | 5.2 | 5.2 | 5.2 | 5.2 | 39.6 |
| RSA0 | HR aviation | 4.6 | 4.7 | 4.6 | 4.7 | 4.7 | 36.4 |
| RSA1 | AT industry | 12.8 | 11.9 | 11.7 | 12.8 | 12.0 | 55.4 |
| RSA1 | HR aviation | 67.9 | 62.2 | 59.1 | 62.8 | 60.1 | 233.6 |
| RSA2c | AT industry | 15.7 | 14.1 | 13.6 | 14.0 | 14.2 | 71.3 |
| RSA2c | HR aviation | 34.9 | 30.7 | 29.2 | 30.8 | 30.7 | 134.3 |
| RSA3 | AT industry | 87.7 | 79.1 | 77.4 | 77.8 | 76.1 | 127.5 |
| RSA3 | HR aviation | 283.8 | 245.1 | 228.5 | 232.0 | 233.0 | 769.8 |
| RSA4 | AT industry | 55.6 | 46.9 | 43.4 | 44.7 | 45.0 | 114.9 |
| RSA4 | HR aviation | 310.4 | 257.1 | 235.9 | 241.3 | 240.6 | 818.6 |
| RSA5c | AT industry | 69.1 | 58.0 | 54.8 | 56.3 | 56.5 | 150.5 |
| RSA5c | HR aviation | 490.3 | 368.1 | 315.7 | 318.5 | 318.3 | 1,395.3 |

### TRAMO–SEATS

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 7.0 | 6.8 | 6.7 | 7.0 | 6.7 | 37.1 |
| RSA0 | HR aviation | 8.2 | 8.1 | 8.1 | 8.2 | 8.2 | 37.6 |
| RSA1 | AT industry | 9.5 | 9.2 | 9.6 | 9.3 | 9.3 | 41.0 |
| RSA1 | HR aviation | 9.7 | 9.7 | 9.7 | 9.7 | 9.7 | 43.0 |
| RSA2 | AT industry | 10.4 | 10.3 | 10.4 | 10.4 | 10.2 | 51.3 |
| RSA2 | HR aviation | 10.4 | 10.4 | 10.4 | 10.7 | 10.4 | 48.1 |
| RSA3 | AT industry | 24.4 | 22.4 | 22.5 | 22.9 | 22.4 | 68.5 |
| RSA3 | HR aviation | 15.9 | 15.4 | 15.4 | 15.7 | 15.6 | 49.8 |
| RSA4 | AT industry | 20.5 | 19.5 | 19.9 | 19.7 | 19.7 | 64.3 |
| RSA4 | HR aviation | 24.4 | 24.6 | 24.8 | 25.0 | 24.8 | 68.0 |
| RSA5 | AT industry | 25.3 | 25.0 | 25.1 | 25.0 | 25.1 | 75.3 |
| RSA5 | HR aviation | 36.1 | 32.3 | 30.5 | 30.2 | 30.4 | 106.7 |
| RSAfull | AT industry | 22.8 | 22.4 | 22.7 | 22.3 | 22.5 | 70.3 |
| RSAfull | HR aviation | 36.4 | 35.2 | 35.1 | 35.1 | 35.0 | 99.9 |
