# Seasonal Adjustment with Kalos in C++, R, and Python

[Read the paper](article.pdf) · [LaTeX source](article.tex) · [Replication output](code.html)

The paper uses the Journal of Statistical Software article class. This is an anonymous working manuscript. The byline, affiliation, contact details and publication metadata have deliberately been left for the authors. The PDF carries no journal masthead or assigned publication information.

## Contents

- [code.R](code.R) compiles and tests the C++ example, runs both language interfaces, compares the results before rounding, reproduces the applications and validates all 936 reference fits. It finishes with session information.
- [examples](examples) contains the source programs, including the plotting code. [outputs](outputs) contains generated console output, inputs transferred between languages and LaTeX listings. The listings come from marked regions of executed source. [figures](figures) contains the two vector graphics.
- [report.R](report.R) runs the full replication through the knitr spin processor and converts the resulting Markdown to a standalone HTML report using Pandoc.
- [references.bib](references.bib) is the bibliography. The unmodified [jss.cls](jss.cls) and [jss.bst](jss.bst) come from the [JSS article template](https://www.jstatsoft.org/public/journals/1/jss-article-tex.zip), class 3.6 dated April 28, 2026. They retain their GPL-2 or GPL-3 notices. [COPYING](COPYING) contains the GPL-3 text. The archive used here had SHA-256 digest 40cf0004a961d53e0d66c0490f8313dbb07a0699b714b6f13cca2783a1baa274.
- [pykalos-inputs.patch](pykalos-inputs.patch) records the source and regression tests for the Python input checks. The accompanying replication archive already contains the corrected Python tree.

## Versions and files

Use the four source directories side by side. Keep this directory at `kalos/paper/jss`. Full source revisions matter because version numbers alone do not identify the experimental builds.

| Directory | Version | Source |
|---|---|---|
| kalos | 0.1.0 | [41a87751bfa0f32412e2a08c088dd91bbe59f5fe](https://github.com/statistikat/kalos/tree/41a87751bfa0f32412e2a08c088dd91bbe59f5fe) |
| rkalos | 0.9.1 | [8d6e0fe7b94e16352d735e14a5b9fabcdab3d04e](https://github.com/statistikat/rkalos/tree/8d6e0fe7b94e16352d735e14a5b9fabcdab3d04e) |
| pykalos | 0.1.0 | [2861b967ecdbd7ce2bc7515e9ddc7442f8262d3e](https://github.com/statistikat/pykalos/tree/2861b967ecdbd7ce2bc7515e9ddc7442f8262d3e) with the supplied patch |
| persephone3 | 0.1.0 | [7b1a5ba61ea199b7252574a5853ebf8677c44b34](https://github.com/statistikat/persephone3/tree/7b1a5ba61ea199b7252574a5853ebf8677c44b34) from the rkalos_backend branch |

Both language bindings vendor Kalos 75d7b8b907dd3e984164c703749be64eff65ece4. Its source tree is identical to 41a8775. The archived Eurostat data, JDemetra+ 3.9.0 reference grades and instructions for independent regeneration are in [the Persephone3 source tree](../../../persephone3/tools/seats-quality/README.md). The installed R package excludes these files. Set PERSEPHONE3_SRC to the absolute path of a different source tree if necessary. Neither the live network nor Java is needed after setup.

## Software setup

The tested platform was macOS 27.0.1 on Apple silicon, R 4.6.2 with its configured BLAS and LAPACK, Python 3.12.16 and OpenBLAS 0.3.34. The standalone library and the Python extension require a C++17 compiler and LP64 OpenBLAS with CBLAS and LAPACKE. Use CMake 3.20 or newer. The test machine used Homebrew LLVM. Set CXX and OpenBLAS_ROOT to local installation paths. On a machine with system discovery, both can be omitted. On macOS an example is

~~~sh
export CXX="$(brew --prefix llvm)/bin/clang++"
export OpenBLAS_ROOT="$(brew --prefix openblas)"
~~~

Run the following setup commands in the directory containing the four source trees. For an **unmodified** pykalos checkout at 2861b96 only, first run the following command. Skip it with the replication archive or the corrected local source.

~~~sh
patch -d pykalos -p1 < kalos/paper/jss/pykalos-inputs.patch
~~~

Build an installed standalone library for the C++ example. Keep the environment variable in the shell that runs the replication.

~~~sh
export CMAKE_PREFIX_PATH="$PWD/build/kalos-prefix"
cmake -S kalos -B build/core -DCMAKE_BUILD_TYPE=Release \
  -DKALOS_BUILD_TESTS=OFF -DKALOS_OPENMP=OFF \
  -DKALOS_REVISION=41a87751bfa0f32412e2a08c088dd91bbe59f5fe \
  -DCMAKE_INSTALL_PREFIX="$CMAKE_PREFIX_PATH"
cmake --build build/core --config Release --parallel 4
cmake --install build/core --config Release
~~~

The Python example needs only the Python standard library and pykalos. Use an isolated environment, with Python 3.10 or later. If needed, set CMAKE_ARGS to pass the OpenBLAS root to the Python build.

~~~sh
python3 -m venv build/venv
export PYTHON="$PWD/build/venv/bin/python"
"$PYTHON" -m pip install ./pykalos
~~~

Use an R library with the packages listed in the Imports and LinkingTo fields of both DESCRIPTION files. R needs a working package compilation toolchain and Rcpp. The following optional setup installs missing dependencies from CRAN and the two local packages into a project library. An existing installation of the pinned versions works directly.

~~~sh
mkdir -p build/R
export R_LIBS_USER="$PWD/build/R"
Rscript --vanilla -e 'options(repos = c(CRAN = "https://cloud.r-project.org"))
  if (!requireNamespace("remotes", quietly = TRUE)) install.packages("remotes")
  for (p in c("rkalos", "persephone3")) {
    remotes::install_deps(p, dependencies = NA, upgrade = "never")
    remotes::install_local(p, dependencies = FALSE, upgrade = "never",
                           build_vignettes = FALSE)
  }'
~~~

## Replication

From the same shell run

~~~sh
export KALOS_NUM_THREADS=1 OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
export VECLIB_MAXIMUM_THREADS=1
cd kalos/paper/jss
Rscript --vanilla code.R
~~~

The script creates a local build directory and regenerates the files in outputs and figures. It uses no random simulation. Expect the following results on the tested platform.

| Check | Expected result |
|---|---|
| Quarterly centered filter | NA NA 1 2 2 2 1 NA NA in all three languages |
| Matched R and Python values | 271 of 271 exactly equal before rounding |
| Mean absolute revision after eight quarters | 9.58 million therms |
| April 1960 retained structure minus fresh selection | 7.5802 thousand passengers |
| Opposite monthly changes, full sample | 14 of 71 |
| November to December 1976 change using data through 1976 | +1.10 direct and +5.99 indirect |
| Same change using data through 1979 | +112.58 direct and −55.47 indirect |
| Exact matches to archived diagnostic grades | 1,512 individual WK and 936 overall |
| Largest absolute WK probability difference | About 9.34 × 10⁻⁷, below 2 × 10⁻⁶ |

Exact cross-language equality is deliberately checked. If another compiler or linear algebra provider changes the last bits, the script reports the maximum absolute difference per group in outputs/comparison.txt and runs the independent hierarchy and reference checks before failing. No tolerance is used to classify grades. The archived data contain no unfavorable irregular-variance grades.

To regenerate the HTML report instead of running the plain driver, install the R package knitr and Pandoc, then run the first command below. Rebuild the paper with the second command using a TeX installation with Latin Modern, amsmath, BibTeX and latexmk. The supplied listings and figures also allow a PDF-only build without running any analysis.

~~~sh
Rscript --vanilla report.R
latexmk -pdf -interaction=nonstopmode -halt-on-error article.tex
~~~
