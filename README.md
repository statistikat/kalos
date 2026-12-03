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
| RSA0 | AT industry | 6.0 | 6.6 | 6.1 | 6.0 | 40.0 |
| RSA0 | HR aviation | 5.3 | 5.2 | 5.4 | 5.4 | 41.0 |
| RSA1 | AT industry | 17.7 | 16.7 | 15.3 | 15.6 | 58.0 |
| RSA1 | HR aviation | 161.8 | 141.5 | 131.1 | 134.4 | 238.3 |
| RSA2c | AT industry | 26.8 | 22.8 | 21.0 | 21.1 | 70.5 |
| RSA2c | HR aviation | 79.3 | 65.8 | 58.3 | 61.2 | 138.4 |
| RSA3 | AT industry | 132.2 | 125.6 | 122.5 | 122.1 | 131.3 |
| RSA3 | HR aviation | 595.1 | 546.1 | 528.3 | 527.8 | 778.7 |
| RSA4 | AT industry | 95.2 | 86.0 | 81.2 | 82.5 | 120.1 |
| RSA4 | HR aviation | 685.2 | 626.9 | 596.1 | 609.6 | 816.2 |
| RSA5c | AT industry | 128.3 | 114.1 | 108.1 | 110.6 | 157.5 |
| RSA5c | HR aviation | 1,188.9 | 1,137.0 | 1,112.8 | 1,127.4 | 1,387.2 |

### TRAMO–SEATS

| Preset | Eurostat series | Native 1 thread | Native 2 threads | Native 4 threads | Native 6 threads | Java |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| RSA0 | AT industry | 6.7 | 6.9 | 6.8 | 6.7 | 35.3 |
| RSA0 | HR aviation | 9.3 | 9.3 | 9.2 | 9.2 | 44.3 |
| RSA1 | AT industry | 9.6 | 9.8 | 9.8 | 9.6 | 44.0 |
| RSA1 | HR aviation | 11.1 | 11.3 | 11.2 | 11.2 | 46.0 |
| RSA2 | AT industry | 11.2 | 11.1 | 11.1 | 11.3 | 53.3 |
| RSA2 | HR aviation | 11.4 | 11.1 | 11.3 | 11.3 | 53.0 |
| RSA3 | AT industry | 27.8 | 27.8 | 28.0 | 28.1 | 71.2 |
| RSA3 | HR aviation | 16.4 | 16.3 | 16.3 | 16.5 | 54.8 |
| RSA4 | AT industry | 23.8 | 23.8 | 23.6 | 23.9 | 62.2 |
| RSA4 | HR aviation | 29.4 | 29.5 | 29.4 | 29.4 | 70.4 |
| RSA5 | AT industry | 34.1 | 33.9 | 33.9 | 34.0 | 80.4 |
| RSA5 | HR aviation | 60.0 | 60.5 | 61.5 | 60.9 | 105.5 |
| RSAfull | AT industry | 28.7 | 29.3 | 29.3 | 29.1 | 71.7 |
| RSAfull | HR aviation | 51.5 | 51.7 | 51.8 | 51.8 | 101.5 |
