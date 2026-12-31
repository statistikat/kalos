#' # Replication of Seasonal Adjustment with Kalos
#'
#' Run this script from the paper/jss directory. The README describes the
#' package revisions, build dependencies and environment variables.
#+ setup, include=FALSE, error=FALSE
options(prompt = "R> ", continue = "+  ", width = 74, useFancyQuotes = FALSE)
if ("knitr" %in% loadedNamespaces()) knitr::opts_chunk$set(error = FALSE)
for (d in c("build", "outputs", "figures")) dir.create(d, showWarnings = FALSE)
source("examples/listings.R")
stopifnot(packageVersion("rkalos") == "0.9.1",
          packageVersion("persephone3") == "0.1.0")
core <- rkalos::core_version()
stopifnot(core$commit == "75d7b8b907dd3e984164c703749be64eff65ece4")

#' ## Centered quarterly filter
#' Use an installed C++ library, independent of both bindings.
#+ cpp
print(core[c("version", "commit", "provider", "blas_integer_bits")])
invisible(run("cmake", c("-S", "examples/cpp", "-B", "build/cpp",
                         "-DCMAKE_BUILD_TYPE=Release")))
invisible(run("cmake", c("--build", "build/cpp", "--config", "Release")))
invisible(run("ctest", c("--test-dir", "build/cpp", "-C", "Release",
                         "--output-on-failure")))
exe <- if (.Platform$OS.type == "windows") "trend.exe" else "trend"
candidates <- file.path(c("build/cpp", "build/cpp/Release"), exe)
cpp <- run(candidates[file.exists(candidates)][1L], character())
stopifnot(identical(cpp, "NA NA 1 2 2 2 1 NA NA"))
writeLines(cpp, "outputs/cpp.txt")
writeLines(cpp)
src <- readLines("examples/cpp/trend.cpp")
listing("trend", sub("^    ", "", src[region(src, "trend")]), cpp)

#' ## Gas consumption and air passengers
#' The R program creates inputs for an independent Python process.
#+ series
series <- run_r("series")
python <- Sys.getenv("PYTHON", "python3")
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
expected <- with(series, list(gas_sa = gas$finalSA, forecasts = point,
                              errors = se, probabilities = moments[, "p_value"],
                              air_sa = fresh$finalSA))
n <- lengths(expected)
stopifnot(sum(n) == 271L, file.size("build/python.bin") == sum(n) * 8)
reference <- unlist(lapply(expected, as.numeric), use.names = FALSE)
values <- readBin("build/python.bin", "double", n = sum(n), endian = "little")
err <- abs(values - reference)
groups <- factor(rep(names(n), n), levels = names(n))
comparison <- data.frame(count = n, equal = as.vector(tapply(err == 0, groups, sum)),
                         max_abs = as.vector(tapply(err, groups, max)))
print(comparison)
writeLines(capture.output(print(comparison)), "outputs/comparison.txt")
stopifnot(all(is.finite(err)))

#' ## Direct and indirect seasonal adjustment
#+ hierarchy
hierarchy <- run_r("hierarchy")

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
# Defer the exact comparison until the independent panel has finished.
# Preserve the observed differences in outputs/comparison.txt on other builds.
if (any(err != 0)) stop("R/Python differences found. See outputs/comparison.txt")
#' ## Session information
#+ session
sessionInfo()
