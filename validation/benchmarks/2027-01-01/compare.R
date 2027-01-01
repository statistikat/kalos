# Compare the unrounded projections produced by benchmark.R. Timings play no
# part in the comparison. The strict result is separate from the error budget.
bit_equal <- function(x, y) {
  # Compare every byte, including the sign of zero.
  stopifnot(length(x) == length(y))
  same <- writeBin(as.double(x), raw()) == writeBin(as.double(y), raw())
  colSums(matrix(same, nrow = 8L)) == 8L
}

compare_field <- function(x, y, field) {
  stopifnot(length(x) > 0L, length(x) == length(y),
            identical(tsp(x), tsp(y)), identical(is.finite(x), is.finite(y)))
  x <- as.double(x)
  y <- as.double(y)
  stopifnot(all(is.finite(x)), all(is.finite(y)))
  delta <- abs(x - y)
  i <- which.max(delta)
  data.frame(field, n = length(y), bitwise = sum(bit_equal(x, y)),
             equal = sum(x == y), max_abs = delta[i],
             scaled = delta[i] / max(1, abs(y)), position = i,
             native = sprintf("%.17g", x[i]), java = sprintf("%.17g", y[i]))
}

compare_fit <- function(x, y, profile) {
  stopifnot(identical(x$orders, y$orders), identical(x$log, y$log),
            identical(x$mean, y$mean), identical(names(x$events), names(y$events)),
            identical(names(x$values), names(y$values)), length(x$values) == 14L)
  if (profile != "td7") {
    expected <- if (profile == "airline-td7") airline else fixed
    stopifnot(identical(y$orders, expected))
  }
  rows <- lapply(names(x$values), function(k) compare_field(x$values[[k]], y$values[[k]], k))
  for (k in c("arma", "loglik", "events")) {
    if (k == "events" && !length(x$events) && !length(y$events)) next
    rows[[k]] <- compare_field(x[[k]], y[[k]], k)
  }
  if (profile == "fixed") {
    stopifnot(nrow(x$td) == 0L, nrow(y$td) == 0L)
  } else {
    labels <- c("Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
                "Saturday", "Sunday (derived)", "Trading days - FTest")
    for (tab in list(x$td, y$td)) {
      stopifnot(identical(tab$Variable, labels), all(tab$Test[1:7] == "t"),
                startsWith(tab$Test[8], "F(6, "), is.na(tab$Std.Error[8]),
                is.na(tab$t.value[8]), tab$Coef[7] == -sum(tab$Coef[1:6]))
    }
    stopifnot(identical(x$td$Test, y$td$Test))
    for (k in c("Coef", "Std.Error", "t.value", "P.value")) {
      field <- paste0("weekday.", k)
      rows[[field]] <- compare_field(x$td[[k]][1:7], y$td[[k]][1:7], field)
    }
    rows$F <- compare_field(x$td$Coef[8], y$td$Coef[8], "joint.F")
    rows$prob <- compare_field(x$td$P.value[8], y$td$P.value[8], "joint.P.value")
  }
  do.call(rbind, unname(rows))
}

compare_runs <- function(folder) {
  rows <- list()
  weekdays <- list()
  cases <- expand.grid(series = c("AT", "HR"), method = c("perX13", "perTramo"),
                       profile = extra, stringsAsFactors = FALSE)
  for (i in seq_len(nrow(cases))) {
    id <- paste(cases$series[i], cases$method[i], cases$profile[i], sep = "-")
    read <- function(lane) readRDS(file.path(folder, "capture", lane, paste0(id, ".rds")))
    java <- read("java")
    for (provider in c("r", "openblas")) {
      native <- read(provider)
      pair <- tryCatch(compare_fit(native, java, cases$profile[i]),
                       error = function(e) stop(id, " / ", provider, " / ", conditionMessage(e)))
      if (cases$profile[i] != "fixed") {
        x <- native$td$Coef[1:7]
        y <- java$td$Coef[1:7]
        weekdays[[length(weekdays) + 1L]] <- data.frame(
          id, provider, weekday = java$td$Variable[1:7],
          native = sprintf("%.17g", x), java = sprintf("%.17g", y),
          abs_error = abs(x - y), bitwise = bit_equal(x, y))
      }
      rows[[length(rows) + 1L]] <- data.frame(id, provider,
        orders = paste(java$orders, collapse = " "), log = java$log, mean = java$mean,
        outliers = length(java$events), pair)
    }
  }
  fields <- do.call(rbind, rows)
  summary <- do.call(rbind, lapply(split(fields, list(fields$id, fields$provider)), function(x) {
    sa <- x[x$field == "sa", ]
    td <- x[x$field == "weekday.Coef", ]
    data.frame(x[1, c("id", "provider", "orders", "log", "mean", "outliers")],
      values = sum(x$n), bitwise = sum(x$bitwise), equal = sum(x$equal),
      all_identical = all(x$bitwise == x$n), max_scaled = max(x$scaled),
      sa_identical = sa$n == sa$bitwise, sa_max_abs = sa$max_abs,
      weekday_equal = sum(td$bitwise), weekdays = sum(td$n))
  }))
  days <- do.call(rbind, weekdays)
  stopifnot(nrow(summary) == 40L, sum(summary$weekdays) == 224L,
            nrow(days) == 224L, sum(days$bitwise) == sum(summary$weekday_equal))
  write.csv(days, file.path(folder, "java-weekdays.csv"), row.names = FALSE)
  write.csv(fields, file.path(folder, "java-fields.csv"), row.names = FALSE)
  write.csv(summary, file.path(folder, "java-comparison.csv"), row.names = FALSE)
  print(aggregate(cbind(values, bitwise, equal, all_identical, sa_identical,
                       weekday_equal, weekdays) ~ provider, summary, sum))
  print(aggregate(cbind(max_scaled, sa_max_abs) ~ provider, summary, max))
  if (any(fields$scaled >= 1e-8)) {
    print(subset(fields, scaled >= 1e-8))
    stop("Java comparison exceeded the existing field tolerance")
  }
  invisible(summary)
}

if (sys.nframe() == 0L) {
  source("specifications.R")
  compare_runs(commandArgs(TRUE)[1])
}
