# One common sample per comparison. Each difference uses adjacent months
# within the same fit. Truncation does not reconstruct historical raw data.
suppressPackageStartupMessages(library(persephone3))
stopifnot(all(ldeaths == mdeaths + fdeaths))
fit_total <- function(n, preset) {
  cut <- function(x) window(x, end = time(x)[n])
  h <- perHts(Male = cut(mdeaths), Female = cut(fdeaths), aggregate_name = "Total",
              method = "tramoseats", template = preset, adjustment = "both",
              backend = "native")
  h$run()
  q <- h$qualityTable()
  q <- q[q$agg != "indirect", ]
  a <- as.numeric(h$adjustedDirect)
  b <- as.numeric(h$adjustedIndirect)
  stopifnot(all(q$run), length(a) == n, length(b) == n, all(is.finite(c(a, b))))
  members <- list(ldeaths = h, mdeaths = h$components$Male, fdeaths = h$components$Female)
  models <- do.call(rbind, lapply(names(members), function(id) {
    obj <- members[[id]]
    row <- q[match(switch(id, ldeaths = "Total", mdeaths = "Male", fdeaths = "Female"),
                   q$label), ]
    model <- obj$result$model
    z <- if (id == "ldeaths") a else as.numeric(obj$adjusted)
    data.frame(preset, n, series = id, as.list(model$orders), grade = row$TotalQ,
               delta = diff(z)[35], log = row$logTransform,
               interventions = paste(model$outliers$name, collapse = " | "))
  }))
  list(models = models, direct = diff(a), indirect = diff(b),
       mean_abs_gap = mean(abs(a - b)), opposite = sum(diff(a) * diff(b) < 0))
}
# The two archives share the last four December endpoints.
targets <- 36:72
monthly <- lapply(targets, fit_total, preset = "rsa3")
annual <- lapply(seq(36, 72, 12), fit_total, preset = "rsa1")
models <- do.call(rbind, lapply(c(annual, monthly), function(f) f$models))
write.csv(models, "outputs/mortality-models.csv", row.names = FALSE)
key <- function(x) paste(x$preset, x$n, x$series)
jd <- read.csv("examples/reference/mortality-java.csv")
stopifnot(nrow(jd) == 24L, !anyDuplicated(key(jd)), !anyDuplicated(key(models)))
native <- models[match(key(jd), key(models)), ]
stopifnot(identical(key(native), key(jd)), identical(native$grade, jd$grade),
          all(as.matrix(native[, 4:9]) == as.matrix(jd[, 4:9])),
          max(abs(native$delta - jd$delta_dec_1976)) < 1e-5)
full <- monthly[[length(monthly)]]
simple <- annual[[length(annual)]]
stats <- function(x) c(direct = x$direct[35], indirect = x$indirect[35],
                       mean_gap = x$mean_abs_gap, opposite = x$opposite)
print(round(rbind(RSA3 = stats(full), RSA1 = stats(simple)), 2))
stopifnot(full$opposite == 14L, simple$opposite == 1L,
          all(simple$models$log), all(simple$models$interventions == "AO (1976-02-01)"),
          all(c(simple$models$grade, full$models$grade) == "Good"))
pairs <- do.call(rbind, lapply(seq_along(targets), function(i) {
  j <- targets[i]
  data.frame(target = sprintf("%d-%02d", floor(time(ldeaths)[j]), cycle(ldeaths)[j]),
             direct_endpoint = monthly[[i]]$direct[j - 1L],
             indirect_endpoint = monthly[[i]]$indirect[j - 1L],
             direct_final = full$direct[j - 1L], indirect_final = full$indirect[j - 1L])
}))
pairs$opposite_endpoint <- with(pairs, direct_endpoint * indirect_endpoint < 0)
pairs$opposite_final <- with(pairs, direct_final * indirect_final < 0)
print(colSums(pairs[c("opposite_endpoint", "opposite_final")]))
stopifnot(nrow(pairs) == 37, sum(pairs$opposite_endpoint) == 0,
          sum(pairs$opposite_final) == 11)
write.csv(pairs, "outputs/mortality-changes.csv", row.names = FALSE)
for (id in c("mdeaths", "fdeaths", "ldeaths"))
  writeLines(sprintf("%a", get(id)), file.path("build", paste0(id, ".txt")))
