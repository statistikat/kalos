# Compare full vectors with frozen JDemetra+ 3.9.0 output. Source and
# regeneration instructions accompany the reference in examples/reference.
suppressPackageStartupMessages(library(persephone3))
ref <- read.delim("examples/reference/jd39.tsv", stringsAsFactors = FALSE)
stopifnot(nrow(ref) == 14L, !anyDuplicated(ref[c("id", "field")]))
cases <- list(gas = perTramo(UKgas, "rsa0", backend = "native"),
              air = perX13(AirPassengers, "rsa2c", backend = "native"),
              austria = perTramo(batch$panel[["avia_paoc/AT"]], "rsa1", backend = "native"),
              cyprus = perTramo(batch$panel[["sts_inpr_m/CY"]], "rsa5", backend = "native"),
              industry = perTramo(batch$panel[["sts_inpr_m/AT"]], "rsafull", backend = "native"),
              germany = perX13(batch$panel[["sts_inpr_m/DE"]], "rsa5c", backend = "native"))
compare <- function(id) {
  x <- cases[[id]]
  x$run()
  stopifnot(x$result$status$code == "success", x$result$backend == "native")
  m <- x$result$model
  orders <- if (is.null(m$orders)) m else m$orders
  orders <- unlist(orders[c("p", "d", "q", "bp", "bd", "bq")])
  values <- list(sa = x$adjusted, y_f = x$result$forecasts$points$y)
  checks <- vapply(names(values), function(field) {
    row <- ref[ref$id == id & ref$field == field, ]
    z <- values[[field]]
    expected <- scan(text = row$values, quiet = TRUE)
    stopifnot(nrow(row) == 1L, length(orders) == 6L,
              identical(paste(orders, collapse = " "), row$orders),
              identical(m$log, as.logical(row$log)), is.ts(z),
              all(start(z) == c(row$year, row$period)), frequency(z) == row$frequency,
              length(z) == length(expected), length(z) > 0L,
              all(is.finite(z)), all(is.finite(expected)))
    err <- max(abs(as.numeric(z) - expected)) / max(1, abs(expected))
    c(n = length(z), error = err)
  }, numeric(2))
  c(n_sa = checks[1, 1], n_fc = checks[1, 2],
    err_sa = checks[2, 1], err_fc = checks[2, 2])
}
comparison <- t(vapply(names(cases), compare, numeric(4)))
print(comparison, digits = 5)
stopifnot(sum(comparison[, 1]) == 1260, sum(comparison[, 2]) == 104,
          all(comparison[, 3:4] <= 1e-8))
labels <- c(gas = "UK gas", air = "Air passengers", austria = "Austrian air",
            cyprus = "Cypriot production", industry = "Austrian production",
            germany = "German production")
presets <- c("T, RSA0", "X, RSA2c", "T, RSA1", "T, RSA5", "T, RSAfull", "X, RSA5c")
specs <- ref[match(rownames(comparison), ref$id), ]
stopifnot(identical(names(labels), specs$id))
rows <- sprintf("%s & %s & %s & %s & %d & %d \\\\", labels, presets,
                gsub(" ", "", specs$orders), ifelse(as.logical(specs$log), "Log", "Level"),
                comparison[, 1], comparison[, 2])
writeLines(c(rows, "\\hline"), "outputs/independent.tex")

# The stress signal was deliberately selected to exercise an unfavorable
# grade. Supply exactly the same double precision inputs to Java and R.
stress <- ts(scan("examples/reference/stress.txt", quiet = TRUE),
             start = 2000, frequency = 12L)
t <- seq_along(stress)
signal <- 200 + 0.02*t + 12*cos(2*pi*t/12) + 100*sin(2*pi*t/2.01) +
          3*sin(t^2) + cos(t^3)
stopifnot(length(t) == 108L, max(abs(stress - signal)) < 1e-9)
x <- perTramo(stress, "rsa0", backend = "native")
x$run()
tab <- getQualityTable(x)
grade <- tab$Status[tab$Item == "WK irregular variance"]
p <- x$result$diagnostics$seats_wk$irregular_variance$p_value
edge <- ref[ref$id == "stress", ]
stopifnot(nrow(edge) == 1L, identical(grade, "Bad"), identical(grade, edge$field),
          abs(p - as.numeric(edge$values)) <= 2e-6)
print(c(native = p, reference = as.numeric(edge$values)), digits = 9)
print(grade)

# The 18 published observations excluded from the paired Eurostat panel.
short <- read.delim("examples/reference/kosovo.tsv", header = FALSE)
dates <- format(seq(as.Date("2025-01-01"), by = "month", length.out = 18), "%Y-%m")
stopifnot(identical(short$V1, dates), identical(ref$field[ref$id == "kosovo"], "unavailable"))
x <- perTramo(ts(short$V2, start = 2025, frequency = 12L), "rsa0", backend = "native")
x$run()
stopifnot(x$result$status$code == "success", length(x$adjusted) == 18L,
          all(is.finite(x$adjusted)))
cat("Kosovo RSA0, native fit available, no valid reference fit. Excluded from counts.\n")
