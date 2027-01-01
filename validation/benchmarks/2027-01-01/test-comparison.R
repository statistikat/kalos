# Self-contained regression checks. Run Rscript --vanilla test-comparison.R
# in this directory. No installed Kalos or Java package is needed.
source("specifications.R")
source("compare.R")
fails <- function(expr) inherits(try(force(expr), silent = TRUE), "try-error")

x <- ts(c(1, 2), 2005, frequency = 12)
y <- ts(c(1, 2 + 1e-12), 2005, frequency = 12)
small <- compare_field(x, y, "sa")
stopifnot(small$bitwise == 1L, small$equal == 1L, small$scaled < 1e-8,
          compare_field(0, -0, "test")$bitwise == 0L,
          compare_field(10, 11, "test")$scaled > 1e-8,
          fails(compare_field(x, 1, "test")),
          fails(compare_field(x, stats::lag(x), "test")),
          fails(compare_field(1, NA_real_, "test")),
          fails(compare_field(NA_real_, NA_real_, "test")))

td <- data.frame(
  Variable = c("Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
               "Saturday", "Sunday (derived)", "Trading days - FTest"),
  Coef = c(1:6, -21, 2), Std.Error = c(rep(1, 7), NA_real_),
  t.value = c(1:6, -21, NA_real_), P.value = rep(0.05, 8),
  Test = c(rep("t", 7), "F(6, 201)"))
series <- setNames(rep(list(x), 14), paste0("component", 1:14))
ref <- list(orders = fixed, mean = FALSE, log = FALSE, arma = c(0.1, 0.2),
            loglik = -4, events = c("AO@2005-01-01" = 2), td = td, values = series)
check <- function(z) compare_fit(z, ref, "fixed-td7")
good <- check(ref)
stopifnot(all(good$bitwise == good$n), sum(good$field == "weekday.Coef") == 1L)
bad <- ref
bad$orders <- airline
stopifnot(fails(check(bad)), fails(compare_fit(bad, bad, "fixed-td7")))
bad <- ref
bad$td <- td[c(2, 1, 3:8), ]
stopifnot(fails(check(bad)))
bad <- ref
bad$td$Coef[7] <- 0
stopifnot(fails(check(bad)))
bad <- ref
names(bad$events) <- "TC@2005-01-01"
stopifnot(fails(check(bad)))
cat("Java comparison regressions passed.\n")
