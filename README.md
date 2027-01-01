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

The native columns show Kalos `452cd43` through rkalos `1971315` and
Persephone3 0.1.0, using the indicated number of Kalos workers and one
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

All 20 new specifications matched JDemetra+ 3.9.0 on model orders,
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

### X-13

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 4.9 | 5.0 | 5.2 | 5.1 | 5.0 | 41.0 |
| RSA0 | HR aviation | 4.6 | 4.5 | 4.5 | 4.6 | 4.6 | 38.0 |
| RSA1 | AT industry | 11.4 | 11.2 | 11.7 | 11.8 | 11.3 | 55.6 |
| RSA1 | HR aviation | 67.0 | 58.9 | 56.8 | 58.3 | 58.6 | 241.4 |
| RSA2c | AT industry | 15.6 | 14.0 | 13.4 | 13.7 | 14.2 | 72.8 |
| RSA2c | HR aviation | 33.4 | 30.7 | 28.9 | 29.7 | 29.4 | 139.2 |
| RSA3 | AT industry | 83.5 | 77.6 | 73.6 | 72.8 | 73.6 | 135.0 |
| RSA3 | HR aviation | 270.9 | 235.5 | 217.6 | 220.8 | 221.9 | 790.5 |
| RSA4 | AT industry | 54.4 | 47.4 | 44.4 | 43.9 | 44.1 | 121.2 |
| RSA4 | HR aviation | 302.5 | 255.2 | 232.8 | 235.7 | 235.5 | 841.2 |
| RSA5c | AT industry | 65.0 | 55.3 | 53.2 | 52.2 | 54.2 | 154.5 |
| RSA5c | HR aviation | 470.0 | 349.6 | 305.2 | 301.9 | 303.0 | 1,449.3 |
| Fixed order | AT industry | 7.4 | 7.7 | 7.6 | 7.6 | 8.1 | 45.5 |
| Fixed order | HR aviation | 6.8 | 7.0 | 7.3 | 7.4 | 7.3 | 39.3 |
| Automatic + TD7 | AT industry | 37.8 | 36.0 | 34.8 | 35.4 | 35.3 | 107.6 |
| Automatic + TD7 | HR aviation | 760.2 | 573.4 | 497.6 | 490.8 | 486.7 | 2,376.7 |
| Airline + TD7 | AT industry | 10.0 | 10.1 | 9.9 | 10.0 | 10.2 | 50.2 |
| Airline + TD7 | HR aviation | 8.0 | 8.0 | 8.2 | 8.3 | 8.2 | 43.8 |
| Fixed order + TD7 | AT industry | 7.9 | 8.0 | 8.3 | 8.3 | 8.4 | 47.6 |
| Fixed order + TD7 | HR aviation | 7.7 | 7.7 | 7.8 | 7.8 | 7.8 | 42.6 |
| Fixed order + supplied weekdays | AT industry | 9.5 | 9.2 | 9.1 | 9.2 | 9.2 | 48.0 |
| Fixed order + supplied weekdays | HR aviation | 8.7 | 8.9 | 9.0 | 8.9 | 8.9 | 48.3 |

### TRAMO–SEATS

| Preset | Eurostat series | Kalos 1 thread (ms) | Kalos 2 threads (ms) | Kalos 4 threads (ms) | Kalos 5 threads (ms) | Kalos 6 threads (ms) | Java (ms) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 6.1 | 6.1 | 6.2 | 6.1 | 6.2 | 35.5 |
| RSA0 | HR aviation | 7.8 | 8.1 | 7.8 | 7.8 | 8.1 | 40.1 |
| RSA1 | AT industry | 8.3 | 8.4 | 8.5 | 8.4 | 8.4 | 48.3 |
| RSA1 | HR aviation | 9.0 | 9.2 | 9.4 | 9.3 | 9.2 | 46.4 |
| RSA2 | AT industry | 9.2 | 9.3 | 9.4 | 9.4 | 9.3 | 54.7 |
| RSA2 | HR aviation | 9.3 | 9.4 | 9.9 | 10.0 | 10.0 | 50.8 |
| RSA3 | AT industry | 21.5 | 21.3 | 21.6 | 21.0 | 21.1 | 70.7 |
| RSA3 | HR aviation | 14.2 | 14.1 | 14.9 | 14.4 | 14.5 | 55.2 |
| RSA4 | AT industry | 18.4 | 18.5 | 18.8 | 18.6 | 18.7 | 69.8 |
| RSA4 | HR aviation | 22.7 | 22.9 | 22.8 | 22.9 | 23.3 | 73.3 |
| RSA5 | AT industry | 23.4 | 23.4 | 23.7 | 23.5 | 24.6 | 79.5 |
| RSA5 | HR aviation | 34.3 | 30.7 | 29.0 | 28.6 | 28.8 | 108.6 |
| RSAfull | AT industry | 21.2 | 21.0 | 21.1 | 20.9 | 21.4 | 71.5 |
| RSAfull | HR aviation | 33.7 | 33.1 | 33.9 | 33.8 | 33.5 | 102.2 |
| Fixed order | AT industry | 8.1 | 8.1 | 8.3 | 8.3 | 8.4 | 42.3 |
| Fixed order | HR aviation | 7.1 | 7.2 | 7.4 | 7.2 | 7.3 | 37.8 |
| Automatic + TD7 | AT industry | 17.9 | 18.1 | 19.0 | 18.0 | 18.1 | 64.2 |
| Automatic + TD7 | HR aviation | 22.3 | 22.3 | 22.2 | 22.1 | 22.1 | 76.4 |
| Airline + TD7 | AT industry | 7.5 | 7.7 | 7.8 | 7.7 | 7.8 | 45.0 |
| Airline + TD7 | HR aviation | 15.3 | 15.4 | 15.5 | 15.4 | 15.4 | 60.1 |
| Fixed order + TD7 | AT industry | 7.9 | 8.1 | 8.0 | 8.2 | 8.0 | 48.0 |
| Fixed order + TD7 | HR aviation | 8.2 | 8.3 | 8.3 | 8.2 | 8.3 | 46.5 |
| Fixed order + supplied weekdays | AT industry | 9.2 | 9.3 | 9.3 | 9.3 | 9.3 | 46.1 |
| Fixed order + supplied weekdays | HR aviation | 9.1 | 9.1 | 9.1 | 9.4 | 9.2 | 42.4 |
