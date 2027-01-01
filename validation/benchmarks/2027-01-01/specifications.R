# The non-stock specification fixes orders only. Both engines estimate all
# coefficients. TD7 always retains six free weekday contrasts against Sunday.
fixed <- c(1L, 1L, 0L, 0L, 1L, 1L)
airline <- c(0L, 1L, 1L, 0L, 1L, 1L)
td7 <- list(td.option = "TradingDays", td.test = "None", td.automatic = "Unused",
            td.leapyear = "None", td.autoadjust = FALSE)
extra <- c("fixed", "td7", "airline-td7", "fixed-td7", "fixed-calendar")

options_for <- function(id, series) {
  switch(id,
    fixed = list(template = "rsa0", arima = fixed),
    td7 = c(list(template = "rsa3"), td7),
    "airline-td7" = c(list(template = "rsa0", arima = airline), td7),
    "fixed-td7" = c(list(template = "rsa0", arima = fixed), td7),
    "fixed-calendar" = {
      # Include the complete forecast horizon in the supplied regressors.
      days <- genTd(12, start(series)[1], end(series)[1] + 2,
                    hd = c("12-25", "easter+1"))[[3]][, 1:6]
      list(template = "rsa0", arima = fixed, td = days, td.test = "None")
    },
    list(template = id))
}

# Extract a comparable view after the timer stops. Read Java parameters
# directly, without passing through a printed table.
capture_fit <- function(x) {
  result <- x$result
  keys <- c("p", "d", "q", "bp", "bd", "bq")
  if (x$backend == "native") {
    m <- result$model
    order <- if (is.null(m$orders)) unlist(m[keys]) else m$orders
    arma <- unlist(m$coefficients[c("ar", "sar", "ma", "sma")])
    mean <- if (is.null(m$mean)) m$mean_correction else m$mean
    log <- m$log
    likelihood <- x$output$likelihood$log_likelihood
    residuals <- result$diagnostics$residuals$tsres
  } else {
    u <- x$output$user_defined
    m <- x$output$preprocessing
    order <- unlist(u[paste0("arima.", keys)])
    arma <- m$estimation$parameters$val
    mean <- any(vapply(m$description$variables, function(v) identical(v$name, "const"), logical(1)))
    log <- m$description$log
    likelihood <- m$estimation$likelihood$ll
    residuals <- u$residuals.tsres
  }
  events <- x$getOutliers()
  ids <- if (nrow(events)) paste(events$type, events$date, sep = "@") else character()
  series <- c("y", "t", "sa", "s", "i", "cal")
  values <- c(result$components[series],
              setNames(result$forecasts$points[series], paste0(series, "_f")),
              list(y_ef = result$forecasts$standard_errors$y, residuals = residuals))
  stopifnot(length(order) == 6L, length(arma) == sum(order[c(1, 3, 4, 6)]),
            length(log) == 1L, length(mean) == 1L, length(likelihood) == 1L,
            all(vapply(values, is.ts, logical(1))), all(lengths(values) > 0),
            identical(as.numeric(values$sa), as.numeric(x$adjusted)))
  list(orders = as.integer(order), mean = as.logical(mean), log = as.logical(log),
       arma = as.numeric(arma), loglik = as.numeric(likelihood),
       events = setNames(as.numeric(events$coef.value), ids)[base::order(ids)],
       td = getTradingDaysTable(x), values = values)
}
