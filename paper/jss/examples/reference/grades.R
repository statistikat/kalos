# Names on the left are internal to the bundled Persephone3 source. The
# descriptions on the right are the original JDemetra+ 3.9.0 diagnostics.
diagnostics <- c(
  definition = "definition", annual = "annual totals",
  normality = "normality", independence = "independence",
  spectral_td = "spectral td peaks", spectral_seasonal = "spectral seas peaks",
  outliers = "number of outliers", q = "q", q2 = "q2",
  combined_sa = "Combined seasonality tests on sa",
  combined_sa_recent = "Combined seasonality tests on sa (last years)",
  combined_irregular = "Combined seasonality tests on irregular",
  combined_irregular_recent = "Combined seasonality tests on irregular (last years)",
  sa_qs = "Qs test on SA", sa_f = "F-Test on SA (seasonal dummies)",
  irregular_qs = "Qs test on I", irregular_f = "F-Test on I (seasonal dummies)",
  td_sa = "F-Test on SA (td)", td_irregular = "F-Test on I (td)",
  wk_seasonal_variance = "seas variance", wk_irregular_variance = "irregular variance",
  wk_cross_correlation = "seas/irr cross-correlation"
)
individual <- read.delim("examples/reference/individual.tsv", header = FALSE,
                        col.names = c("id", "test", "grade"), stringsAsFactors = FALSE)
stopifnot(nrow(individual) == 17736L, !anyDuplicated(individual[c("id", "test")]),
          setequal(individual$test, diagnostics), !anyDuplicated(diagnostics),
          all(individual$grade %in% c("Good", "Uncertain", "Bad", "Severe", "Error")))
individual$key <- names(diagnostics)[match(individual$test, diagnostics)]
by_case <- split(individual, individual$id)

# The dashboard applies separate display thresholds to some tests. Inspect
# the actual inputs to the overall grade for this version-specific audit.
check_grades <- function(fit, id) {
  native <- persephone3:::diagnostic_metrics(fit)$quality$grades
  native <- native[native != "Undefined"]
  expected <- by_case[[id]]
  if (!length(native) || anyDuplicated(names(native)) ||
      !setequal(names(native), expected$key) ||
      !identical(unname(native[expected$key]), expected$grade))
    stop("Individual grade or availability mismatch in ", id)
  native
}
