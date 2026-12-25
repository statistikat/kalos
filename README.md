# Kalos

Experimental C++17 time-series engine extracted from Persephone. The core has no
R, Rcpp, Python or Java dependency. It supports fixed-order SARIMA estimation,
qualified inference and prediction, and the X-11 selection passes and finals.
The [restricted fixed X-13 route](docs/contracts/x13-fit-contract.md) uses fixed coefficients and zero horizons.
[Automatic monthly X-13](docs/contracts/x13-automatic-pipeline-contract.md)
supports backcasts and forecasts and reports unsupported detection options explicitly.
[Monthly TRAMO](docs/contracts/tramo-fit-contract.md) requires kernel facts,
seam witnesses and a final record for automatic identification. Its decomposable fitted models can feed a
[monthly WK component pipeline](docs/contracts/tramo-seats-bridge-contract.md)
that restores deterministic effects to the final series. The monthly RSA0
template also runs directly from the original series via `run_tramo_seats_rsa0`.

## Build

Install an LP64 OpenBLAS with CBLAS, LAPACK and LAPACKE (baseline 0.3.34), then:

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

Numerical sources use an internal nine-routine provider boundary. The standalone core and
the Python and R bindings link the OpenBLAS C API.
The provider is selected at build time, never switched dynamically.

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

In isolated four-thread trials against Kalos `29127cc`, X-13 calendar fits
were 5.6% faster and X-13 ARMA fits were 1.2% faster across their respective
Eurostat samples. TRAMO fits in the outlier sample were 1.1% faster. In the
combined build at two threads, the X-13 calendar sample was 4.8% faster and
the TRAMO outlier sample was effectively flat.

The combined build matched all 949 Eurostat cases bit for bit at 1, 2, 4,
and 6 threads. [Full source audit, benchmark cases, and qualification](https://github.com/statistikat/kalos_development_info/blob/main/KALOS_OPENMP_SRC_AUDIT.md)

## Eurostat benchmark by preset

Median milliseconds per single-series fit on macOS arm64 with R 4.5.2.
Each preset uses two monthly Eurostat series.

- **AT industry** is Austrian unadjusted industrial production (`sts_inpr_m`), January 2005–December 2025, 252 observations.
- **HR aviation** is Croatian air passenger counts (`avia_paoc`), January 2008–August 2026, 224 observations.

Each timing includes Persephone3 construction and fit. Each case and configuration
received one warm-up and five timed calls in randomized order, with one fit running
at a time. Native columns show the production Kalos build at the indicated OpenMP
thread counts, with OpenBLAS 0.3.34 verified at one thread. Java uses JDemetra+ 3.9.0
through the Persephone3 R interface. The native and Java wrappers use revisions
`1290ca0` and `8d565e5`, respectively. The JVM stays warm across calls.
These are single-fit latencies. The independent-series batch API has a separate
throughput benchmark.

All 26 cases completed on both backends. Native outputs matched the one-thread
reference byte for byte at every thread count. The Java column compares timing.

### X-13

| Preset | Eurostat series | Native 1 thread | Native 2 threads | Native 4 threads | Native 6 threads | Java |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 5.9 | 6.1 | 6.3 | 6.0 | 43.8 |
| RSA0 | HR aviation | 5.4 | 5.4 | 5.2 | 5.3 | 37.7 |
| RSA1 | AT industry | 16.8 | 16.0 | 15.0 | 14.8 | 54.7 |
| RSA1 | HR aviation | 161.9 | 142.8 | 132.1 | 135.4 | 236.7 |
| RSA2c | AT industry | 26.5 | 22.3 | 19.7 | 20.5 | 73.3 |
| RSA2c | HR aviation | 79.7 | 65.3 | 57.6 | 59.8 | 137.0 |
| RSA3 | AT industry | 129.2 | 119.7 | 111.8 | 111.1 | 133.1 |
| RSA3 | HR aviation | 602.8 | 548.2 | 519.0 | 529.4 | 783.9 |
| RSA4 | AT industry | 94.8 | 79.7 | 71.3 | 73.0 | 118.2 |
| RSA4 | HR aviation | 693.9 | 611.9 | 573.7 | 584.0 | 822.3 |
| RSA5c | AT industry | 125.5 | 104.9 | 94.4 | 97.8 | 153.7 |
| RSA5c | HR aviation | 1,197.7 | 1,084.1 | 1,043.0 | 1,052.2 | 1,396.9 |

### TRAMO–SEATS

| Preset | Eurostat series | Native 1 thread | Native 2 threads | Native 4 threads | Native 6 threads | Java |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 6.9 | 6.7 | 6.9 | 7.0 | 36.3 |
| RSA0 | HR aviation | 9.3 | 9.3 | 9.3 | 9.1 | 41.9 |
| RSA1 | AT industry | 9.6 | 9.8 | 9.8 | 9.9 | 43.3 |
| RSA1 | HR aviation | 10.9 | 10.9 | 11.0 | 11.2 | 45.0 |
| RSA2 | AT industry | 11.3 | 10.9 | 11.1 | 10.9 | 53.8 |
| RSA2 | HR aviation | 11.4 | 11.2 | 11.3 | 11.4 | 53.6 |
| RSA3 | AT industry | 28.3 | 28.6 | 28.2 | 28.1 | 70.4 |
| RSA3 | HR aviation | 16.4 | 16.6 | 16.4 | 16.8 | 52.3 |
| RSA4 | AT industry | 23.7 | 23.9 | 23.5 | 23.8 | 64.2 |
| RSA4 | HR aviation | 29.6 | 29.6 | 30.0 | 29.9 | 71.5 |
| RSA5 | AT industry | 34.0 | 34.0 | 34.2 | 34.3 | 77.4 |
| RSA5 | HR aviation | 60.5 | 60.9 | 61.1 | 61.0 | 106.4 |
| RSAfull | AT industry | 28.9 | 28.4 | 28.9 | 29.0 | 69.8 |
| RSAfull | HR aviation | 52.3 | 52.9 | 52.6 | 52.7 | 104.6 |
