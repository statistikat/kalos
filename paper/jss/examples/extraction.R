# The standalone fit calls the public SEATS validator before decomposition.
# Its intermediate file uses hexadecimal doubles for lossless transfer.
invisible(run(executable("extraction"), c("outputs/gas.txt", "build/extraction.csv")))
records <- read.csv("build/extraction.csv", stringsAsFactors = FALSE)
stopifnot(nrow(records) == 160L, all(records$cut_off %in% 0:1),
          all(records$model_changed == 0L))
records$cut_off <- as.logical(records$cut_off)
records$model_changed <- as.logical(records$model_changed)
records$quarter <- sprintf("%d-Q%d", 1960L + (records$n - 1L) %/% 4L,
                           1L + (records$n - 1L) %% 4L)

# Only the ordinary MA term reaches the boundary in this experiment.
# Check the observed SEATS decisions against that fact at every endpoint.
with(records, stopifnot(all(cut_off == (abs(theta_initial) > boundary)),
                        all(abs(theta_final - pmax(theta_initial, -boundary)) < 1e-14),
                        all(btheta_final == btheta_initial)))

# The frozen JDemetra+ capture reports the ordinary MA to twelve places
# at the default boundary. Both flags must agree exactly, even in portable mode.
java <- read.csv("examples/reference/gas-java.csv", stringsAsFactors = FALSE,
                 colClasses = c(cut_off = "logical", model_changed = "logical"))
default <- subset(records, boundary == .95)
tolerance <- if (mode == "exact") 0 else 1e-10
stopifnot(nrow(default) == 80L, identical(default$scale, java$scale),
          identical(default$n, java$n), identical(default$cut_off, java$cut_off),
          identical(default$model_changed, java$model_changed),
          max(abs(default$theta_initial - java$theta_initial)) <= 5.01e-13 + tolerance,
          max(abs(default$theta_final - java$theta_final)) <= 5.01e-13 + tolerance)

# Recover the adjusted levels independently in R. The later value for a
# target ending at n is observation n of the fit ending at n + 8.
audit <- function(scale, boundary) {
  rows <- records[records$scale == scale & records$boundary == boundary, ]
  stopifnot(identical(rows$n, 69:108))
  control <- list(seats = list(ma_boundary = boundary))
  if (scale == "log") control$transform <- "log"
  one <- function(n) {
    x <- window(UKgas, end = time(UKgas)[n])
    fit <- rkalos::native_tramoseats_fit(x, "RSA0", forecast = 8L, control = control)
    stopifnot(fit$status == "ok", identical(fit$model_changed, FALSE),
              identical(fit$model$log, scale == "log"),
              identical(unname(fit$model$orders), c(0L, 1L, 1L, 0L, 1L, 1L)))
    c(fit$model$theta, fit$model$btheta, fit$finalSA[n], fit$finalSA[n - 8L])
  }
  estimates <- vapply(rows$n, one, numeric(4))
  stopifnot(max(abs(estimates[1, ] - rows$theta_initial)) <= tolerance,
            max(abs(estimates[2, ] - rows$btheta_initial)) <= tolerance,
            all(is.finite(estimates)))
  rows$initial_sa <- estimates[3, ]
  rows$later_sa <- c(estimates[4, 9:40], rep(NA_real_, 8))
  rows$revision_8 <- rows$later_sa - rows$initial_sa
  if (boundary == .95) {
    original <- if (scale == "log") series$logchanges else series$changes
    stopifnot(identical(rows$n[1:32], series$origins),
              all(rows$revision_8[1:32] == original[, "eight"]))
  }
  rows
}
groups <- list(audit("level", .95), audit("log", .95),
               audit("level", .99), audit("log", .99))
records <- do.call(rbind, groups)
summary8 <- do.call(rbind, lapply(groups, function(x) {
  revisions <- abs(na.omit(x$revision_8))
  data.frame(scale = x$scale[1], boundary = x$boundary[1],
             cut = sum(x$cut_off), changed = sum(x$model_changed),
             targets = length(revisions), mean_abs = round(mean(revisions), 2),
             max_abs = round(max(revisions), 2))
}))
stopifnot(all(summary8$targets == 32L), all(summary8$cut == c(40, 17, 40, 16)),
          all(summary8$mean_abs == c(9.58, 8.40, 9.60, 8.53)),
          all(summary8$max_abs == c(26.64, 29.25, 26.65, 30.40)))
write.csv(records, "outputs/extraction.csv", row.names = FALSE, na = "")
cat("Default boundary, JDemetra+ flags and ordinary MA verified for 80 fits.\n")
print(summary8, row.names = FALSE)
