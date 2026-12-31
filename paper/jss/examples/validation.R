# From paper/jss, with the two R packages installed:
# Rscript --vanilla examples/validation.R > outputs/validation.txt
# Adapted from persephone3/tools/verify-seats-quality.R.
suppressPackageStartupMessages(library(persephone3))
src <- Sys.getenv("PERSEPHONE3_SRC", "../../../persephone3")
path <- file.path(src, "tools", "seats-quality")
inputs <- read.delim(file.path(path, "series.tsv"), header = FALSE,
                     col.names = c("id", "year", "month", "values"),
                     stringsAsFactors = FALSE)
ref <- read.delim(file.path(path, "grades.tsv"), stringsAsFactors = FALSE)
stopifnot(nrow(inputs) == 72L, !anyDuplicated(inputs$id),
          nrow(ref) == 936L, !anyDuplicated(ref$case))
source("examples/reference/grades.R", local = TRUE)
stopifnot(setequal(names(by_case), ref$case))
matched <- integer(nrow(ref))
check_native <- function() {
  stopifnot(!any(grepl("^(rJava|rjd3|RProtoBuf)", loadedNamespaces())),
            !any(grepl("libjvm", names(getLoadedDLLs()))))
}
check_native()

presets <- list(perTramo = c(paste0("rsa", 0:5), "rsafull"),
                perX13 = c("rsa0", "rsa1", "rsa2c", "rsa3", "rsa4", "rsa5c"))
fields <- c("seasonal_variance", "irregular_variance", "cross_correlation")
labels <- c("WK seasonal variance", "WK irregular variance",
            "WK seasonal-irregular correlation")
metrics <- c("seasonal", "irregular", "cross")
seats <- grepl("/perTramo/", ref$case, fixed = TRUE)
stopifnot(sum(seats) == 504L, sum(!seats) == 432L)
total <- rep(NA_character_, nrow(ref))
grades <- matrix(NA_character_, nrow(ref), 3L)
p <- matrix(NA_real_, nrow(ref), 3L)

for (i in seq_len(nrow(inputs))) {
  row <- inputs[i, ]
  y <- ts(scan(text = row$values, quiet = TRUE),
          start = c(row$year, row$month), frequency = 12L)
  for (method in names(presets)) {
    fit_model <- if (method == "perTramo") perTramo else perX13
    for (preset in presets[[method]]) {
      id <- paste(row$id, method, preset, sep = "/")
      j <- match(id, ref$case)
      stopifnot(!is.na(j), is.na(total[j]))
      fit <- fit_model(y, preset, backend = "native")
      fit$run()
      stopifnot(fit$result$backend == "native",
                fit$result$status$code == "success")
      tab <- getQualityTable(fit)
      stopifnot(!anyDuplicated(tab$Item))
      total[j] <- tab$Status[tab$Item == "Total quality"]
      matched[j] <- length(check_grades(fit, id))
      if (seats[j]) {
        grades[j, ] <- tab$Status[match(labels, tab$Item)]
        # The table displays rounded values. Compare full precision.
        wk <- fit$result$diagnostics$seats_wk[fields]
        stopifnot(all(vapply(wk, function(x) x$status == "available",
                            logical(1))))
        p[j, ] <- vapply(wk, function(x) x$p_value, numeric(1))
      } else {
        stopifnot(!any(labels %in% tab$Item))
      }
    }
  }
}
check_native()
stopifnot(sum(matched) == nrow(individual))
cat("Matched individual grades including WK:", sum(matched), "\n")
target <- as.matrix(ref[seats, metrics])
p_ref <- as.matrix(ref[seats, paste0("p_", metrics)])
p_fit <- p[seats, ]
stopifnot(length(p_fit) == 1512L, all(is.finite(p_fit)),
          all(is.finite(p_ref)), all(p_fit >= 0 & p_fit <= 1),
          all(p_ref >= 0 & p_ref <= 1))

# BEGIN validation
stopifnot(all(total == ref$total), all(grades[seats, ] == target))
max_error <- apply(abs(p_fit - p_ref), 2, max)
margin <- pmin(abs(p_ref - 0.005), abs(p_ref - 0.05))
min_margin <- apply(margin, 2, min)
stopifnot(all(max_error <= 2e-6))
# END validation

# Include even the grade categories absent from these reference cases.
categories <- c("Good", "Uncertain", "Bad", "Severe", "Error", "Undefined")
counts <- function(actual, expected) {
  stopifnot(all(actual %in% categories))
  n <- tabulate(match(actual, categories), length(categories))
  c(setNames(n, categories), Matched = sum(actual == expected),
    N = length(actual))
}
rows <- rbind(counts(grades[seats, 1], target[, 1]),
              counts(grades[seats, 2], target[, 2]),
              counts(grades[seats, 3], target[, 3]),
              counts(total[seats], ref$total[seats]),
              counts(total[!seats], ref$total[!seats]))
tests <- c("Seasonal variance", "Irregular variance", "Cross-correlation")
rownames(rows) <- c(tests, "TRAMO/SEATS overall", "X-13 overall")
options(width = 80L)
print(rows)
cat("\n")
print(data.frame(Max_abs_error = max_error, Min_ref_margin = min_margin,
                 row.names = tests), digits = 8)
k <- which(margin == min(margin), arr.ind = TRUE)[1, ]
cat(sprintf("\nClosest reference p-value to a cutoff\n%s, %s\np = %.15g\n",
            ref$case[seats][k[1]], tests[k[2]], p_ref[k[1], k[2]]))

# A match on the summary alone can hide a disagreement on a component.
all_good <- rowSums(grades[seats, ] == "Good") == 3L
severe_all_good <- sum(total[seats] == "Severe" & all_good)
good_bad_seasonal <- sum(total[seats] == "Good" & grades[seats, 1] == "Bad")
print(c(severe_all_good = severe_all_good, good_bad_seasonal = good_bad_seasonal))
stopifnot(severe_all_good == 154L, good_bad_seasonal == 2L)
