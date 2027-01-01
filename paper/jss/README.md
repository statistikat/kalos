# Seasonal Adjustment with Kalos in C++, R, and Python

The manuscript, editable source and standalone replication report are `article.pdf`, `article.tex` and `code.html` in `kalos/paper/jss`. The paper is an anonymous working manuscript. The supplied archive contains all four source trees and all reference data used by the paper. No Git checkouts, Python patch or Java installation are needed for the native analysis.

## Start with the archive

Download `kalos-jss-replication.tar.xz` and its matching `.sha256` file from the supplementary materials. Run the following in their directory, using a new extraction directory. The first check verifies the download. The second checks every supplied file **before** the analysis rewrites the output files. On Linux, `sha256sum -c` also works.

~~~sh
shasum -a 256 -c kalos-jss-replication.tar.xz.sha256
mkdir kalos-replication
tar -xJf kalos-jss-replication.tar.xz -C kalos-replication
cd kalos-replication
shasum -a 256 -c SHA256SUMS > verified.log && tail -1 verified.log
~~~

### Build requirements

The reference run used Apple silicon, macOS 27.0.1, R 4.6.2 with its shipped BLAS and LAPACK, Python 3.12.16 and LP64 OpenBLAS 0.3.34. Use Bash, CMake 3.20 or newer, a C++17 compiler, OpenBLAS with CBLAS and LAPACKE, Python 3.10 or newer with venv and pip, and an R package toolchain including the Fortran libraries required by R. We used Homebrew LLVM and OpenBLAS for the standalone and Python builds. On macOS with these tools installed, set

~~~sh
export CXX="$(brew --prefix llvm)/bin/clang++"
export OpenBLAS_ROOT="$(brew --prefix openblas)"
export PATH="$(brew --prefix llvm)/bin:$PATH"
export CMAKE_ARGS="-DOpenMP_omp_LIBRARY=$(brew --prefix libomp)/lib/libomp.dylib"
~~~

These variables are optional when CMake finds the compiler and libraries directly. The Python wheel in the reference run uses the same Homebrew libomp as OpenBLAS. Without the last setting, automatic detection can leave Python's OpenMP support disabled. This flag appears in the transcript even for a single worker. The standalone library is built without Kalos OpenMP regions.

The reference macOS R 4.6.2 build used a project Makevars file to select R's shipped Fortran libraries and enable the OpenMP probe. Use this example only with that layout. For other toolchains see `rkalos/README.md`. This leaves the user's Makevars unchanged.

~~~sh
mkdir -p build
printf '%s\n' 'SHLIB_OPENMP_CXXFLAGS = -fopenmp' \
  'FLIBS = -L$(R_HOME)/lib -lgfortran.5 -lquadmath.0 -lm' > build/Makevars
export R_MAKEVARS_USER="$PWD/build/Makevars"
~~~

R must have the dependencies from Imports, Depends and LinkingTo of both local packages. The following optional step installs missing CRAN dependencies in a project library. It skips the local packages, optional Java packages and the remote version listed in the application metadata.

~~~sh
mkdir -p build/cran
export R_LIBS="$PWD/build/cran${R_LIBS:+:$R_LIBS}"
Rscript --vanilla -e '
  fields <- c("Imports", "Depends", "LinkingTo")
  deps <- unlist(lapply(c("rkalos", "persephone3"), function(p) {
    d <- read.dcf(file.path(p, "DESCRIPTION"), fields = fields)
    strsplit(paste(na.omit(as.vector(d)), collapse = ","), ",")[[1L]]
  }))
  pkgs <- setdiff(trimws(sub("[(].*$", "", deps)), c("", "R", "rkalos"))
  missing <- setdiff(pkgs, rownames(installed.packages()))
  if (length(missing)) install.packages(missing, lib = .libPaths()[1],
    repos = "https://cloud.r-project.org")'
~~~

### One command from the extraction directory

~~~sh
bash kalos/paper/jss/replicate.sh
~~~

This builds a standalone Kalos library, installs the local Python package in a fresh virtual environment and installs `rkalos` followed by `persephone3` in a project R library. All builds go under `kalos/paper/jss/build`. The script requests one worker per calculation. It then runs `Rscript --vanilla code.R` from the paper directory. Keep both project libraries ahead of older installations. Build dependencies may require network access. The comparisons use only local inputs.

For an offline build with the R dependencies already present, set `BUILDER_PYTHON` to an absolute Python path with pip, `scikit-build-core>=0.10` and `pybind11>=2.13` installed. This selects the tested route using `pip wheel --no-build-isolation --no-index`. For example, with an appropriately provisioned interpreter run

~~~sh
BUILDER_PYTHON="$(command -v python3)" bash kalos/paper/jss/replicate.sh
~~~

The optional `build` argument stops after installation. Use `check` to rerun the analysis with the existing build, or `report` to execute it through knitr and regenerate `code.html` with Pandoc. For a PDF-only build use the included outputs, figures, BibTeX, Latin Modern and latexmk.

~~~sh
bash kalos/paper/jss/replicate.sh check
bash kalos/paper/jss/replicate.sh report
cd kalos/paper/jss
latexmk -pdf -interaction=nonstopmode -halt-on-error article.tex
~~~

## Expected results

The following paths are relative to the manuscript directory. Listings under `outputs` come from marked regions in the executed examples. The two vector graphics are in `figures`.

| Check | Expected on the reference platform |
|---|---|
| Quarterly centered filter | NA NA 1 2 2 2 1 NA NA in three languages |
| R and Python | 999 of 999 equal, including both 144-month policies and four restricted refreshes |
| R and standalone C++ | 232 of 232 equal across RSA0 and RSAfull, each with 108 adjustments and eight forecasts |
| UK gas, effective MA under the default boundary | −0.950000 in levels, −0.921757 in logs for the last endpoint |
| UK gas, limited coefficients | 40 and 17 of 40 endpoints at 0.95, 40 and 16 at 0.99. No substitutions |
| UK gas, mean absolute revision after eight quarters | 9.58 million therms in levels and 8.40 after the log fit |
| UK gas, largest absolute revision after eight quarters | 26.64 and 29.25 million therms |
| April 1960, retained structure and fresh selection | 480.1063 and 472.5261 thousand passengers |
| Restricted refresh on original and extended passenger records | Same two coefficients and 144 adjusted values as a fresh restricted fit in each case |
| Opposite monthly changes in the full mortality sample | 14 of 71 under RSA3, one under RSA1 |
| RSA3, 37 targets from December 1976 to December 1979 | Zero disagreements at the endpoints and 11 using the full sample |
| November to December 1976 change using data through 1976 | +1.10 direct and +5.99 indirect |
| Same change using data through 1979 | +112.58 direct and −55.47 indirect |
| Illustrative screening in `outputs/release.csv` | 14 routine, 44 review and one artificial input error. Two routine if Severe display rows also warrant review |
| Independent full vectors in `outputs/independent.txt` | 1,260 adjusted observations and 104 original-series forecasts across six cases |
| Independent classification | 17,736 individual grades including 1,512 WK, plus 936 overall, all equal |
| Largest absolute WK probability difference | About 9.34 × 10⁻⁷, below 2 × 10⁻⁶ |
| Separate checks | Bad irregular variance on a synthetic input, 18 native values with no paired fit for Kosovo |

Exact equality before display rounding is the default across the three interfaces. `outputs/comparison.txt` gives counts and maximum absolute differences. `build/environment.txt` records the R session and BLAS, the two binding revisions and the standalone build. A comparison failure prints diagnostic information and returns a nonzero exit status. For exploratory comparisons on other platforms only, prefix the check command with `KALOS_REPLICATION_MODE=portable`. This still reports exact counts and permits at most `1e-10 * max(1, abs(R value))` per cross-language number. Both modes require identical grades, calendar and model decisions. Independent vectors use the peak-scaled bound of 1e-8 defined in Section 6.

## Following a release

- `examples/extraction.R` and `examples/cpp/extraction.cpp` compare the `effective_model` returned by R's `native_tramoseats_fit()` and C++'s `seats_extract_wk()` after any retries. For all 160 extractions the checks cover the model orders, coefficients, variances, transformation, mean correction and the flags `parameters_cut_off`, `model_approximated`, `noisy_model_used` and `model_changed`. The output file `outputs/extraction.csv` records both fitted and effective moving-average parameters, the cutoff and model change flags, and eight-quarter revisions in million therms. The final eight rows in each group have no later estimate. At the default boundary, both flags must match the Java capture exactly. Its parameter columns are rounded to 12 decimal places. The limit for absolute differences is 5.01 × 10⁻¹³ with an additional 10⁻¹⁰ in portable mode.
- `examples/series.R` saves the December 1959 fitted object in `build/selection.rds`. Reuse it for each update until reselection. `outputs/updates.csv` follows January 1960 across releases. A refreshed list contains estimates and the retained structure. Only a full fit provides model diagnostics. Refit the original sample if an older constrained fit lacks the restrictions. Also refit older R models with unsaved nondefault trading-day or leap choices. The two language examples each check a new restricted fit before comparing 584 additional values, comprising four sets of two MA coefficients and 144 adjusted observations.
- `outputs/mortality-models.csv` gives the selection, dated interventions and grade for each of the three series at every RSA3 endpoint and four annual RSA1 endpoints. The Java check covers 24 models, including December 1976 changes within 10⁻⁵ deaths. `outputs/mortality-changes.csv` compares the same 37 targets on truncated and final data.
- `outputs/release.csv` includes the dashboard's Severe warnings, the contributing tests by grade, the original action and a stricter alternative. Blank warning fields on the failed input do not denote a clean fit. Inspect the status first.

## Independent references

The historical applications use R datasets. Eurostat input data, attribution, filters and the original grade generator are in `persephone3/tools/seats-quality`. Both passenger counts and unadjusted production indices were retrieved on 30 November 2026. `examples/reference/kosovo.tsv` contains the 18 dated observations for the excluded geography XK from the same passenger series. The screening example restricts the panel to the 58 series covering 2005–2025. The artificial all-zero series, synthetic signal and Kosovo are excluded from the agreement counts.

The public quality table uses different thresholds for some display rows. The audit in `examples/reference/grades.R` uses the public `getQualityGrades()` to compare the set of defined grades and each grade supplied to the summary. It maps the returned names to the JDemetra+ labels in `individual.tsv`. The `Combined test` dashboard rows in the Austrian example refer to calendar effects. Only the irregular trading-day grade is Severe in the underlying summary.

`Independent.java` produces `jd39.tsv` from raw inputs, including the fresh X-13 passenger selection. The X-13 API names RSA2 and RSA5 correspond to RSA2c and RSA5c here. Numeric reference vectors and the C++ transfer use hexadecimal floating-point text to preserve the significand. R and Python transfer results as little-endian binary64. For the irregular-variance stress case, `examples/independent.R` checks the formula against the supplied hexadecimal observations. An exploratory search varied sample length, oscillation amplitude and period and stopped at the first finite irregular-variance probability below 0.004. This is a deliberately selected adverse example.

To regenerate the reference data optionally, use JDK 21 with the JDemetra+ **3.9.0** toolkit, SA, TRAMO/SEATS and X-13 API and core JARs and dependencies on the classpath. We used the `java/*` directories in rjd3jars, rjd3tramoseats and rjd3x13. Run after the native driver has written the gas, passenger and mortality inputs, from `kalos/paper/jss`. On other platforms compare the parsed values using the numerical limits above if final bits differ. The commands below test the exact reference capture.

~~~sh
p=../../../persephone3
java -cp "$CLASSPATH" examples/reference/Independent.java "$p" > build/jd39.tsv
cmp examples/reference/jd39.tsv build/jd39.tsv
java -cp "$CLASSPATH" examples/reference/FullGrades.java "$p" > build/individual.tsv
cmp examples/reference/individual.tsv build/individual.tsv
(cd "$p/tools/seats-quality" && java -cp "$CLASSPATH" Reference.java) > build/grades.tsv
cmp "$p/tools/seats-quality/grades.tsv" build/grades.tsv
java -cp "$CLASSPATH" examples/reference/Sensitivity.java >build/precedence-and-signs.txt
for f in gas-java.csv mortality-java.csv precedence-and-signs.txt; do
    cmp "examples/reference/$f" "build/$f"
done
~~~

The sensitivity generator uses JDemetra+ 3.9.0 directly. Its first two lines show how the order of Severe and Error affects a synthetic summary. The remaining lines count opposite signs for both presets by December vintage. These artificial grades are outside the 936-case panel.

## Exact sources

The 1 January 2027 archive includes the sources used in the analysis. The table identifies the upstream starting points. The manifest covers every file in the revised trees.

| Source | Version | Upstream base | Changes in the archive |
|---|---|---|---|
| kalos | 0.1.0 | [e831ac3b20a506571ec739df50d0d64661f133c7](https://github.com/statistikat/kalos/tree/e831ac3b20a506571ec739df50d0d64661f133c7) | Effective SEATS extraction model, replication and benchmarks |
| rkalos | 0.9.1 | [fb398e94ad51277610622667297c052dd36d51c7](https://github.com/statistikat/rkalos/tree/fb398e94ad51277610622667297c052dd36d51c7) | Estimation windows, SEATS model and tests |
| pykalos | 0.1.0 | [67d2da28b084a2ed803da78a11365c1c28f7d616](https://github.com/statistikat/pykalos/tree/67d2da28b084a2ed803da78a11365c1c28f7d616) | Estimation windows, SEATS model and parity checks |
| persephone3 | 0.1.0 | [b1faa2c3210a2a29b998e2b69ec6d143e261eeba](https://github.com/statistikat/persephone3/tree/b1faa2c3210a2a29b998e2b69ec6d143e261eeba) | Updated dependency, exact X-13 template names and dashboard tests |

The standalone examples and both bindings use Kalos `452cd43443fb423925d4232a5be135250f67a805`. Persephone3 is based on `rkalos_backend` and pins rkalos `1971315a0f7c80b6f913a5376a2b25b906aa8a69`. The build script installs the supplied local dependencies in order.

For maintainers, `bundle.py` creates the compressed archive, its external checksum and the internal manifest from four adjacent Git working trees. Run `python3 kalos/paper/jss/bundle.py /path/outside/repos/kalos-jss-replication.tar.xz` after reviewing the working trees. It includes local edits to tracked files. It refuses unexpected untracked files, missing inputs or revisions that do not descend from the listed bases. Review changes against the four bases before rebuilding.

The unmodified `jss.cls` and `jss.bst` come from the [JSS article template](https://www.jstatsoft.org/public/journals/1/jss-article-tex.zip), class 3.6 dated April 28, 2026. They retain their GPL-2 or GPL-3 notices. `COPYING` contains GPL-3. The template archive had SHA-256 digest `40cf0004a961d53e0d66c0490f8313dbb07a0699b714b6f13cca2783a1baa274`.
