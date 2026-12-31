# From paper/jss:
# Rscript --vanilla examples/hierarchy.R > outputs/hierarchy.txt
# Monthly UK deaths from bronchitis, emphysema and asthma (datasets).

# BEGIN hierarchy
library(persephone3)
stopifnot(all(mdeaths + fdeaths == ldeaths))
h <- perHts(Male = mdeaths, Female = fdeaths, aggregate_name = "Total",
            method = "tramoseats", template = "rsa3",
            adjustment = "both", backend = "native")
h$run()
direct <- h$adjustedDirect
indirect <- h$adjustedIndirect
gap <- direct - indirect
k <- which.max(abs(gap))
peak <- sprintf("%d-%02d", floor(time(gap)[k]), cycle(gap)[k])
opposite <- diff(direct) * diff(indirect) < 0
print(data.frame(peak, direct = round(direct[k], 2),
                 indirect = round(indirect[k], 2),
                 gap = round(gap[k], 2),
                 mean_abs_gap = round(mean(abs(gap)), 2),
                 opposite = sum(opposite)), row.names = FALSE)
# END hierarchy

# BEGIN hierarchy_check
q <- h$qualityTable()
fields <- c("label", "agg", "logTransform", "arimaMdl",
            "nOutliers", "TotalQ", "tdTest")
print(q[fields], row.names = FALSE)
fc <- list(direct = h$forecastsDirect, indirect = h$forecastsIndirect)
print(sapply(fc, function(f) c(points = length(f$points$y),
                               errors = length(f$standard_errors$y))))
# END hierarchy_check

leaves <- h$components$Male$adjusted + h$components$Female$adjusted
fitted <- q$agg != "indirect"
stopifnot(all(h$ts == ldeaths), length(gap) == 72L, all(is.finite(gap)),
          isTRUE(all.equal(indirect, leaves)), all(q$run),
          sum(fitted) == 3L, all(q$TotalQ[fitted] == "Good"),
          all(is.na(q$TotalQ[!fitted])), all(q$logTransform[fitted]),
          identical(peak, "1976-12"), sum(opposite) == 14L,
          abs(gap[k] - 246.74) < 0.01,
          length(fc$direct$points$y) == 24L,
          length(fc$direct$standard_errors$y) == 12L,
          length(fc$indirect$points$y) == 24L,
          is.null(fc$indirect$standard_errors$y))
print(round(c(direct_change = diff(direct)[k - 1L],
              indirect_change = diff(indirect)[k - 1L]), 2))

# November and December 1976 are positions 35 and 36 in every sample.
# BEGIN vintage
december <- function(year) {
  cut <- function(x) window(x, end = c(year, 12))
  fit <- perHts(Male = cut(mdeaths), Female = cut(fdeaths),
                method = "tramoseats", template = "rsa3",
                adjustment = "both", backend = "native")
  fit$run()
  c(direct = diff(fit$adjustedDirect)[35],
    indirect = diff(fit$adjustedIndirect)[35])
}
releases <- t(vapply(1976:1979, december, numeric(2)))
rownames(releases) <- 1976:1979
print(round(releases, 2))
# END vintage
stopifnot(all(releases[1:3, ] > 0),
          releases[4, 1] == diff(direct)[35],
          releases[4, 2] == diff(indirect)[35])

# Calendar years are centred between the January boundaries.
draw <- function() {
  device <- list(file = "figures/hierarchy.pdf", width = 6.1,
                 height = 4.2, pointsize = 10, useDingbats = FALSE,
                 title = "Monthly UK deaths, 1974-1979")
  if ("timestamp" %in% names(formals(pdf))) device$timestamp <- FALSE
  do.call(pdf, device)
  on.exit(dev.off())
  layout(matrix(1:2), heights = c(1, 1))
  ink <- "#172F46"
  blue <- "#155A87"
  rust <- "#B74619"
  x <- seq_along(gap)
  edges <- seq(0.5, length(x) + 0.5, by = 12)
  panel <- function(title, limits, ticks, bottom) {
    par(mar = c(bottom, 4.6, 1.8, 0.45), col.axis = ink, fg = ink,
        cex = 1, family = "Helvetica", xaxs = "i", yaxs = "i")
    plot.new()
    plot.window(range(edges), limits)
    abline(v = edges, col = "#DFE4E9", lwd = 0.75)
    abline(h = ticks, col = "#DFE4E9", lwd = 0.75)
    axis(2, at = ticks, las = 1, lwd = 0, mgp = c(0, 0.35, 0),
         cex.axis = 0.88)
    mtext("Deaths per month", 2, line = 3.1, cex = 0.94)
    mtext(title, 3, line = 0.43, adj = 0, font = 2, col = ink)
  }
  panel("(a)  Seasonally adjusted totals", c(1400, 3100),
        seq(1500, 3000, 500), 0.7)
  lines(x, direct, col = blue, lwd = 1.65)
  lines(x, indirect, col = rust, lty = "43", lwd = 1.65)
  legend("topright", c("Direct", "Indirect"), col = c(blue, rust),
         lty = c("solid", "43"), lwd = 1.65, text.col = ink,
         cex = 0.94, bty = "n", horiz = TRUE)
  panel("(b)  Direct minus indirect", c(-255, 320),
        seq(-200, 200, 100), 1.65)
  rect(x - 0.36, 0, x + 0.36, gap, border = NA,
       col = ifelse(gap > 0, blue, rust))
  abline(h = 0, lwd = 1, col = ink)
  axis(1, at = edges[-1] - 6, labels = 1974:1979, lwd = 0,
       mgp = c(0, 0.35, 0), cex.axis = 0.94)
  for (j in c(which.max(gap), which.min(gap))) {
    label <- sprintf("%s %d  %+.0f", month.abb[cycle(gap)[j]],
                     floor(time(gap)[j]), gap[j])
    text(x[j], gap[j], label, pos = if (gap[j] > 0) 3 else 1,
         offset = 0.3, col = ink, cex = 0.88, font = 2)
  }
}
draw()
