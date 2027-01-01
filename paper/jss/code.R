#' # Replication of Seasonal Adjustment with Kalos
#'
#' Run this script from the paper/jss directory. The README describes the
#' package revisions, build dependencies and environment variables.
#+ setup, include=FALSE, error=FALSE
options(prompt = "R> ", continue = "+  ", width = 74, useFancyQuotes = FALSE)
if ("knitr" %in% loadedNamespaces()) knitr::opts_chunk$set(error = FALSE)
for (d in c("build", "outputs", "figures")) dir.create(d, showWarnings = FALSE)
source("examples/listings.R")
mode <- match.arg(Sys.getenv("KALOS_REPLICATION_MODE", "exact"), c("exact", "portable"))
python <- Sys.getenv("PYTHON", "python3")
core <- rkalos::core_version()
environment_file <- "build/environment.txt"
writeLines(c(paste("Comparison mode", mode), capture.output(sessionInfo()),
             capture.output(str(core))), environment_file)
# In a non-interactive run also report the environment for early failures,
# including a build, length or model mismatch before the numeric comparison.
if (!interactive() && !"knitr" %in% loadedNamespaces()) {
  options(error = function() {
    writeLines(readLines(environment_file), stderr())
    quit(save = "no", status = 1L, runLast = FALSE)
  })
}
probe <- "import sys, pykalos; print(sys.version.split()[0], pykalos.core_version())"
py_build <- run(python, c("-B", "-c", shQuote(probe)))
cat(py_build, "\n", file = environment_file, append = TRUE)
stopifnot(packageVersion("rkalos") == "0.9.1",
          packageVersion("persephone3") == "0.1.0")
stopifnot(core$commit == "aacaffdf354d63ed62489590c8224b8c5026e0cf",
          any(grepl(core$commit, py_build, fixed = TRUE)))

#' ## Gas consumption and air passengers in R
#' Generate dated input vectors before invoking either independent process.
#+ series
series <- run_r("series")

#' ## Centered quarterly filter and complete adjustment
#' Use an installed C++ library, independent of both bindings.
#+ cpp
print(core[c("version", "commit", "provider", "blas_integer_bits")])
invisible(run("cmake", c("-S", "examples/cpp", "-B", "build/cpp", "-Ukalos_DIR",
                         "-DCMAKE_BUILD_TYPE=Release")))
invisible(run("cmake", c("--build", "build/cpp", "--config", "Release")))
invisible(run("ctest", c("--test-dir", "build/cpp", "-C", "Release",
                         "--output-on-failure")))
executable <- function(name) {
  exe <- if (.Platform$OS.type == "windows") paste0(name, ".exe") else name
  paths <- file.path(c("build/cpp", "build/cpp/Release"), exe)
  stopifnot(any(file.exists(paths)))
  paths[file.exists(paths)][1L]
}
cpp <- run(executable("trend"), character())
stopifnot(identical(cpp, "NA NA 1 2 2 2 1 NA NA"))
writeLines(cpp)
src <- readLines("examples/cpp/trend.cpp")
listing("trend", sub("^    ", "", src[region(src, "trend")]), cpp)
adjust <- run(executable("adjust"), c("outputs/gas.txt", "build/gas-cpp.txt"))
writeLines(adjust)
cat(adjust, sep = "\n", file = environment_file, append = TRUE)
stopifnot(length(adjust) == 4L, adjust[1] == "log 100 010",
          grepl("frequency must be 4 or 12", adjust[3]),
          grepl(core$commit, adjust[4], fixed = TRUE))
src <- readLines("examples/cpp/adjust.cpp")
listing("adjust", sub("^    ", "", src[region(src, "adjust")]), adjust[1:2])
writeLines(c(cpp, adjust), "outputs/cpp.txt")

#' ## Effective models for UK gas
#+ extraction
extraction <- run_r("extraction")
with(extraction$summary8, {
  rows <- sprintf("%s & %.2f & %d & %d & %.2f & %.2f %s",
                  ifelse(scale == "level", "Levels", "Logs"), boundary,
                  cut, changed, mean_abs, max_abs, "\\\\")
  writeLines(c(rows, "\\hline"), "outputs/boundary.tex")
})

#' ## Gas consumption and air passengers in Python
#+ python
py <- run(python, c("-B", "examples/series.py"))
writeLines(py)
writeLines(py, "outputs/python.txt")
stopifnot(identical(py[1], cpp), identical(readLines("outputs/series.txt")[1], cpp),
          any(grepl(core$commit, py, fixed = TRUE)))
src <- readLines("examples/series.py")
blocks <- c("filter_py", "gas_py", "air_py", "coefficients")
for (i in seq_along(blocks)) {
  x <- src[region(src, blocks[i])]
  listing(blocks[i], paste0(ifelse(startsWith(x, " "), "... ", ">>> "), x), py[i])
}

#' ## Numerical comparisons before display rounding
#' Use absolute differences and report exactly equal pairs for each group.
#+ comparison
expected <- with(series, c(list(gas_sa = gas$finalSA, forecasts = point,
                              errors = se, probabilities = moments[, "p_value"],
                              air_locked = locked$adjusted, air_fresh = fresh$finalSA),
                           restricted_values))
n <- lengths(expected)
stopifnot(sum(n) == 999L, file.size("build/python.bin") == sum(n) * 8)
reference <- unlist(lapply(expected, as.numeric), use.names = FALSE)
values <- readBin("build/python.bin", "double", n = sum(n), endian = "little")
cpp_values <- scan("build/gas-cpp.txt", quiet = TRUE)
stopifnot(length(cpp_values) == 232L)
values <- c(values, cpp_values)
reference <- c(reference, reference[seq_len(116)], series$selected$finalSA, series$selected_fc)
n <- c(n, cpp_gas_sa = 108L, cpp_forecasts = 8L,
       cpp_selected_sa = 108L, cpp_selected_fc = 8L)
err <- abs(values - reference)
groups <- factor(rep(names(n), n), levels = names(n))
comparison <- data.frame(count = n, equal = as.vector(tapply(err == 0, groups, sum)),
                         max_abs = as.vector(tapply(err, groups, max)))
print(comparison)
writeLines(capture.output(print(comparison)), "outputs/comparison.txt")
limit <- if (mode == "exact") 0 else 1e-10 * pmax(1, abs(reference))
if (any(!is.finite(err)) || any(!is.finite(reference)) || any(err > limit)) {
  if (interactive() || "knitr" %in% loadedNamespaces())
    writeLines(readLines(environment_file), stderr())
  stop("Comparison failed in ", mode,
       " mode. See outputs/comparison.txt and build/environment.txt")
}

#' ## Restrict the estimation period to January 1950 through December 1959
#' Compare the extended series separately from the coefficient restrictions.
#+ period
stopifnot(file.size("build/period.bin") == 144L * 8L)
period_py <- readBin("build/period.bin", "double", n = 144L, endian = "little")
period_r <- as.numeric(series$period_update$adjusted)
period_err <- abs(period_r - period_py)
period_limit <- if (mode == "exact") 0 else 1e-10 * pmax(1, abs(period_r))
stopifnot(length(period_r) == 144L, all(is.finite(period_err)),
          all(period_err <= period_limit))
cat("Adjusted levels with a fixed estimation period:", sum(period_err == 0),
    "of 144 equal, maximum absolute difference", max(period_err), "\n")

#' ## Direct and indirect seasonal adjustment
#+ hierarchy
hierarchy <- run_r("hierarchy")
vintages <- run_r("vintages")

#' ## Screen a release and trace a severe result
#+ screen
batch <- run_r("batch")

#' ## Independent adjusted levels, forecasts, orders and edge cases
#+ independent
independent <- run_r("independent")

#' ## Additional specifications for Austrian production and Croatian air travel
#' Reconstruct the summaries from the archived field comparisons. The full
#' Java rerun is a separate step documented in the benchmark directory.
#+ specifications
fields <- read.csv("../../validation/benchmarks/2027-01-01/java-fields.csv")
stopifnot(setequal(unique(fields$provider), c("r", "openblas")),
          !anyDuplicated(fields[c("provider", "id", "field")]))
for (provider in c("r", "openblas")) {
  f <- fields[fields$provider == provider, ]
  sa <- f[f$field == "sa", ]
  ar <- f[f$field == "arma", ]
  matches <- tapply(f$n == f$bitwise, f$id, all)
  stopifnot(length(matches) == 20L, !any(matches), all(is.finite(f$scaled)),
            nrow(sa) == 20L, sum(sa$n == sa$bitwise) == 7L,
            sum(ar$n) == 43L, all(ar$n == ar$bitwise),
            signif(max(sa$scaled), 3) == 1.97e-13,
            signif(max(f$scaled), 3) == 9.30e-10,
            f$field[which.max(f$scaled)] == "i_f")
  cat(provider, "bitwise matches:", sum(ar$bitwise), "SARIMA coefficients,",
      sum(sa$n == sa$bitwise), "adjusted series\n")
  cat("Maximum scaled error, adjusted and all fields:",
      max(sa$scaled), max(f$scaled), "\n")
}

#' ## JDemetra+ 3.9.0 reference panel
#' Fit all 936 cases afresh. Input and reference files come from the
#' Persephone3 source checkout. The fits require no Java process.
#+ validation
panel <- run_r("validation")
with(panel, {
  print(base::table(sub("/.*", "", inputs$id)))
  durations <- lengths(strsplit(trimws(inputs$values), "[[:space:]]+"))
  print(sum(inputs$year == 2005 & inputs$month == 1 & durations == 252))
  mat <- rows[, c("Good", "Uncertain", "Bad", "Severe", "Matched", "N")]
  body <- sprintf("%s & %d & %d & %d & %d & %d/%d \\\\", rownames(mat),
                  mat[, 1], mat[, 2], mat[, 3], mat[, 4], mat[, 5], mat[, 6])
  writeLines(c(body, "\\hline"), "outputs/grades.tex")
  stopifnot(all(rows[, c("Error", "Undefined")] == 0))
})
#' ## Session information
#+ session
sessionInfo()
cat(capture.output(sessionInfo()), sep = "\n", file = environment_file, append = TRUE)
cat("Comparison mode", mode, "passed\n")
