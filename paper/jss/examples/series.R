# The same quarterly impulse, as a time series in R.
# BEGIN filter_r
pulse <- ts(c(0, 0, 0, 0, 8, 0, 0, 0, 0), frequency = 4)
trend <- rkalos::x11_filter(pulse, "trend")
cat(paste(trend$values, collapse = " "), "\n", sep = "")
# END filter_r
stopifnot(identical(is.na(as.numeric(trend$values)), trend$missing),
          identical(as.numeric(trend$values), c(NA, NA, 1, 2, 2, 2, 1, NA, NA)))

# Write one number per line. Seventeen significant digits preserve binary64.
# BEGIN gas
gas <- rkalos::native_tramoseats_fit(UKgas, "RSA0", forecast = 8L)
stopifnot(gas$status == "ok", gas$mode == "additive")
writeLines(sprintf("%.17g", UKgas), "outputs/gas.txt")
print(round(tail(cbind(raw = UKgas, sa = gas$finalSA), 4), 2))
# END gas
# The C++ example also requests automatic TRAMO model selection.
selected <- rkalos::native_tramoseats_fit(UKgas, "RSAfull", forecast = 8L)
stopifnot(selected$status == "ok", isTRUE(selected$model$log),
          identical(unname(selected$model$orders), c(1L, 0L, 0L, 0L, 1L, 0L)),
          identical(tsp(selected$finalSA), tsp(UKgas)))
fc <- selected$merged
idx <- which(fc$component == "Series" & fc$information == "Forecast")
stopifnot(length(idx) == 1L)
selected_fc <- fc$values[[idx]]
stopifnot(length(selected_fc) == 8L)
# BEGIN forecast
tab <- gas$merged
pick <- tab$component == "Series" & tab$information == "Forecast"
stopifnot(sum(pick) == 1L)
point <- tab$values[[which(pick)]]
se <- gas$series_forecast_stdev
print(round(cbind(point, se), 2))
# END forecast
stopifnot(length(point) == 8L, all(start(point) == c(1987, 1)),
          identical(tsp(se), tsp(point)), all(is.finite(se)), all(se > 0),
          max(abs(UKgas - gas$finalSeasonal - gas$finalSA)) < 1e-8,
          max(abs(gas$finalSA - gas$finalTrend - gas$finalIrregular)) < 1e-8)

# BEGIN wk
wk <- gas$diagnostics$seats_wk
stopifnot(all(vapply(wk, function(x) x$status == "available", TRUE)))
cols <- c("n", "estimate", "theory", "standard_error", "p_value")
moments <- t(vapply(wk, function(x) unlist(x[cols]), numeric(5)))
print(round(moments, 4))
# END wk
print(gas$model[c("orders", "theta", "btheta", "mean_coefficient")])

# An expanding sample with a common start. Index 69 is 1977 Q1.
# BEGIN revisions
at_end <- function(i, h, control = list()) {
  vintage <- window(UKgas, end = time(UKgas)[i + h])
  fit <- rkalos::native_tramoseats_fit(vintage, "RSA0", forecast = 8L,
                                       control = control)
  stopifnot(fit$status == "ok")
  as.numeric(fit$finalSA[i])
}
origins <- 69:100
levels <- sapply(c(0, 1, 4, 8), function(h)
  vapply(origins, at_end, numeric(1), h = h))
changes <- levels[, 2:4] - levels[, 1]
colnames(changes) <- c("one", "four", "eight")
print(round(rbind(mean = colMeans(changes),
                  mean_abs = colMeans(abs(changes)),
                  max_abs = apply(abs(changes), 2, max)), 2))
# END revisions
stopifnot(all(is.finite(changes)), nrow(changes) == 32L,
          levels[32, 4] == gas$finalSA[100])
print(time(UKgas)[origins[which.max(abs(changes[, 3]))]])
print(changes[which.max(abs(changes[, 3])), 3])

# BEGIN sensitivity
logfit <- rkalos::native_tramoseats_fit(
  UKgas, "RSA0", forecast = 8L, control = list(transform = "log"))
loglevels <- sapply(c(0, 1, 4, 8), function(h)
  vapply(origins, at_end, numeric(1), h = h,
         control = list(transform = "log")))
logchanges <- loglevels[, 2:4] - loglevels[, 1]
colnames(logchanges) <- colnames(changes)
print(round(c(level = gas$model$theta, log = logfit$model$theta), 6))
print(round(rbind(mean_abs = colMeans(abs(logchanges)),
                  max_abs = apply(abs(logchanges), 2, max)), 2))
# END sensitivity
stopifnot(logfit$mode == "multiplicative",
          identical(gas$model$orders, logfit$model$orders),
          loglevels[32, 4] == logfit$finalSA[100],
          all(is.finite(logchanges)), all(loglevels > 0),
          all(colMeans(abs(logchanges)) < colMeans(abs(changes))),
          max(abs(logchanges[, 3])) > max(abs(changes[, 3])))

# A second experiment holds the full data fixed and varies the update rule.
# BEGIN refresh
old <- window(AirPassengers, end = c(1959, 12))
initial <- rkalos::native_x13_estimated_fit(old, "RSA2c")
print(initial)
saveRDS(initial, "build/selection.rds")
initial <- readRDS("build/selection.rds")
january <- window(AirPassengers, end = c(1960, 1))
first <- rkalos::native_x13_refresh(january, initial)
locked <- rkalos::native_x13_refresh(AirPassengers, initial)
fresh <- rkalos::native_x13_estimated_fit(AirPassengers, "RSA2c")
stopifnot(fresh$status == "available")
print(locked$structure$calendar$terms)
print(rkalos::native_x13_structure(fresh)$calendar$terms)
delta <- locked$adjusted - fresh$finalSA
print(round(window(delta, start = c(1960, 1)), 3))
writeLines(sprintf("%.17g", AirPassengers), "outputs/air.txt")
# END refresh
stopifnot(identical(locked$structure, rkalos::native_x13_structure(initial)),
          identical(locked$structure$calendar$terms, "td"),
          identical(rkalos::native_x13_structure(fresh)$calendar$terms,
                    c("td", "easter")), which.max(abs(delta)) == 136L)
# Two successive monthly releases and a year-end update all reuse the
# selected fit. The returned list is a set of estimates for this release.
# BEGIN update
february <- window(AirPassengers, end = c(1960, 2))
saved <- readRDS("build/selection.rds")
second <- rkalos::native_x13_refresh(february, saved)
print(round(c(first$adjusted[133], second$adjusted[133],
              locked$adjusted[133]), 2))
# END update
stopifnot(identical(first$structure, second$structure),
          identical(second$structure, locked$structure),
          identical(tsp(first$adjusted), tsp(january)),
          identical(tsp(second$adjusted), tsp(february)),
          all(is.finite(c(first$adjusted, second$adjusted))))
updates <- data.frame(end = c("1960-01", "1960-02", "1960-12"),
                      january = c(first$adjusted[133], second$adjusted[133],
                                  locked$adjusted[133]))
write.csv(updates, "outputs/updates.csv", row.names = FALSE)
print(updates)
replay <- rkalos::native_x13_refresh(old, initial)
replay_error <- max(abs(replay$adjusted - initial$finalSA))
print(replay_error)
stopifnot(replay_error < 1e-5)
print(round(c(locked = locked$adjusted[136], fresh = fresh$finalSA[136],
              mad = mean(abs(delta))), 4))

# Compare each restricted refresh to a new fit under the same restriction.
# Replaying a fit and extending one exercise different estimation paths.
# BEGIN restrictions
restricted <- function(y, fixed) {
  control <- list(orders = c(0, 1, 1, 0, 1, 1),
                  fixed_coefficients = fixed)
  rkalos::native_x13_estimated_fit(y, "RSA0", control = control)
}
both <- c(-0.5, -0.5)
one <- c(-0.5, NA_real_)
u <- rkalos::native_x13_refresh(AirPassengers, restricted(old, one))
print(c(ma = u$arima$ma, sma = u$arima$sma))
# END restrictions
check_fixed <- function(x, fixed) {
  fit <- restricted(x, fixed)
  current <- restricted(AirPassengers, fixed)
  res <- rkalos::native_x13_refresh(AirPassengers, unserialize(serialize(fit, NULL)))
  pair <- c(res$arima$ma, res$arima$sma)
  held <- !is.na(fixed)
  stopifnot(identical(res$structure$fixed_coefficients, fixed),
            identical(pair[held], fixed[held]),
            identical(as.numeric(res$adjusted), as.numeric(current$finalSA)),
            identical(pair, c(current$model$coefficients$ma, current$model$coefficients$sma)))
  c(pair, as.numeric(res$adjusted))
}
restricted_values <- list(both_same = check_fixed(AirPassengers, both),
                          both_extended = check_fixed(old, both),
                          one_same = check_fixed(AirPassengers, one),
                          one_extended = check_fixed(old, one))

# Estimate on 1950–1959 in both releases. X-11 still uses the entire series.
period_fit <- rkalos::native_x13_estimated_fit(
  old, "RSA2c", control = list(estimation = c(13L, 132L)))
period_replay <- rkalos::native_x13_refresh(old, period_fit)
period_update <- rkalos::native_x13_refresh(AirPassengers, period_fit)
stopifnot(identical(period_update$structure$estimation, c(13L, 132L)),
          identical(period_update$structure, period_replay$structure),
          identical(period_update$arima, period_replay$arima),
          identical(period_update$regression, period_replay$regression),
          identical(tsp(period_replay$adjusted), tsp(old)),
          identical(tsp(period_update$adjusted), tsp(AirPassengers)))

# Exercise the registered methods. A summary keeps its unrounded p-values.
snapshot <- summary(initial)
print(snapshot)
stopifnot(inherits(snapshot, "summary.rkalos_fit"),
          length(snapshot$p_values) > 0L, snapshot$n == length(old))
plot_initial <- function() {
  pdf("build/initial.pdf", width = 6, height = 4)
  on.exit(dev.off())
  shown <- plot(initial)
  stopifnot(identical(tsp(shown), tsp(old)),
            identical(as.numeric(shown[, "Adjusted"]), as.numeric(initial$finalSA)))
}
plot_initial()

# A two-panel plot using distinct line styles and a common time axis per panel.
plot_gas <- function() {
  device <- list(file = "figures/revisions.pdf", width = 6.1, height = 4.25,
                 pointsize = 10, useDingbats = FALSE, title = "UK gas consumption")
  if ("timestamp" %in% names(formals(pdf))) device$timestamp <- FALSE
  do.call(pdf, device)
  on.exit(dev.off())
  layout(matrix(1:2), heights = c(1.15, 1))
  ink <- "#172F46"
  blue <- "#155A87"
  rust <- "#B74619"
  panel <- function(title, limits, ticks, years) {
    par(mar = c(2.1, 4.7, 1.8, 1.2), col.axis = ink, fg = ink,
        cex = 1, family = "Helvetica", xaxs = "i", yaxs = "i")
    plot.new()
    plot.window(range(years), limits)
    abline(v = years, h = ticks, col = "#DFE4E9", lwd = 0.75)
    axis(2, at = ticks, las = 1, lwd = 0, mgp = c(0, 0.35, 0), cex.axis = 0.88)
    mtext("Million therms", 2, line = 3.2, cex = 0.94)
    mtext(title, 3, line = 0.43, adj = 0, font = 2, col = ink)
  }
  panel("(a)  Quarterly consumption and full-sample adjustment",
        c(0, 1230), seq(0, 1200, 300), seq(1960, 1987, 3))
  axis(1, at = seq(1960, 1987, 3), lwd = 0, mgp = c(0, 0.4, 0), cex.axis = 0.94)
  lines(as.numeric(time(UKgas)), UKgas, col = "#788793", lwd = 1.15)
  lines(as.numeric(time(UKgas)), gas$finalSA, col = blue, lwd = 2.2)
  legend("topleft", c("Observed", "Adjusted"), lwd = c(1.15, 2.2),
         col = c("#788793", blue), text.col = ink, cex = 0.94, bty = "n", horiz = TRUE)
  panel("(b)  Revision after eight quarters, by quarter first estimated",
        c(-32, 32), seq(-30, 30, 10), 1977:1985)
  x <- as.numeric(time(UKgas)[origins]) + 0.125
  y <- changes[, 3]
  rect(x - 0.093, 0, x + 0.093, y, border = NA, col = ifelse(y > 0, blue, rust))
  abline(h = 0, col = ink)
  axis(1, at = 1977:1984 + 0.5, labels = 1977:1984,
       lwd = 0, mgp = c(0, 0.4, 0), cex.axis = 0.94)
}
plot_gas()
