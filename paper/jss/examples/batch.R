# Screen the 58 series with a common observation calendar. The extra row
# is a deliberate input fault and must never enter the 936-fit panel.
suppressPackageStartupMessages(library(persephone3))
src <- Sys.getenv("PERSEPHONE3_SRC", "../../../persephone3")
rows <- read.delim(file.path(src, "tools/seats-quality/series.tsv"),
                   header = FALSE, col.names = c("id", "year", "month", "values"),
                   stringsAsFactors = FALSE)
panel <- setNames(lapply(seq_len(nrow(rows)), function(i) {
  ts(scan(text = rows$values[i], quiet = TRUE), frequency = 12L,
     start = c(rows$year[i], rows$month[i]))
}), rows$id)
common <- vapply(panel, function(y) {
  all(start(y) == c(2005, 1)) && all(end(y) == c(2025, 12))
}, logical(1))
stopifnot(sum(common) == 58L)
monthly <- panel[common]

# BEGIN screen
monthly$zero <- monthly[[1]] * 0
batch <- perBatch(list = monthly, method = "tramoseats",
                  template = "rsa1", backend = "native")
invisible(batch$run(stop_on_error = FALSE))
audit <- batch$outcomes
audit$grade <- NA_character_
for (i in which(audit$status == "success")) {
  tab <- getQualityTable(batch$components[[audit$component[i]]])
  audit$grade[i] <- tab$Status[tab$Item == "Total quality"]
}
audit$action <- ifelse(audit$status != "success", "repair",
                ifelse(audit$grade == "Good", "routine", "review"))
print(table(audit$action))
# END screen

stopifnot(identical(as.character(audit$component), names(monthly)),
          identical(audit$component[audit$status != "success"], "zero"),
          all(!is.na(audit$action)))
# Confirm that batching preserved the independently archived grades.
ref <- read.delim(file.path(src, "tools/seats-quality/grades.tsv"))
ok <- which(audit$status == "success")
ids <- paste0(audit$component[ok], "/perTramo/rsa1")
stopifnot(identical(audit$grade[ok], ref$total[match(ids, ref$case)]))

# BEGIN severe
at <- batch$components[["avia_paoc/AT"]]
tab <- getQualityTable(at)
print(tab[tab$Status == "Severe" | startsWith(tab$Item, "WK "), ])
# END severe
severe <- c("Total quality", "TD in SA", "Combined test on SA",
            "Combined test on SA (last window)", "Combined test on irregular",
            "Combined test on irregular (last window)")
stopifnot(identical(tab$Status[startsWith(tab$Item, "WK ")], rep("Good", 3)),
          all(tab$Status[match(severe, tab$Item)] == "Severe"),
          identical(as.integer(table(audit$action)), c(1L, 44L, 14L)))
# Verify the underlying grades separately from the dashboard labels.
source("examples/reference/grades.R", local = TRUE)
scores <- check_grades(at, "avia_paoc/AT/perTramo/rsa1")
print(scores[c("td_sa", "td_irregular", "combined_sa", "combined_irregular")])
stopifnot(scores["td_sa"] == "Bad", identical(names(scores)[scores == "Severe"], "td_irregular"),
          sum(startsWith(names(scores), "combined_")) == 4L,
          all(scores[startsWith(names(scores), "combined_")] == "Good"))
# Inspect both the dashboard warnings and the actual contributors. A
# missing fit must never be treated as a fit without warnings.
collapse <- function(x) paste(x, collapse = " | ")
audit$severe_display <- audit$bad_scored <- audit$severe_scored <- NA_character_
audit$uncertain_scored <- audit$error_scored <- NA_character_
for (i in ok) {
  obj <- batch$components[[audit$component[i]]]
  display <- getQualityTable(obj)
  severe <- display$Item != "Total quality" & display$Status == "Severe"
  audit$severe_display[i] <- collapse(display$Item[which(severe)])
  scored <- check_grades(obj, paste0(audit$component[i], "/perTramo/rsa1"))
  for (grade in c("Bad", "Severe", "Uncertain", "Error")) {
    field <- paste0(tolower(grade), "_scored")
    audit[[field]][i] <- collapse(names(scored)[scored == grade])
  }
}
# BEGIN routine
be <- batch$components[["avia_paoc/BE"]]
tab <- getQualityTable(be)
show <- tab$Item %in% c("Normality", "Total quality")
print(tab[show, c("Item", "Status")])
print(getQualityGrades(be)["normality"])
routine <- subset(audit, action == "routine")
print(c(severe_display = sum(nzchar(routine$severe_display)),
        bad_scored = sum(nzchar(routine$bad_scored))))
# END routine
audit$screen_if_severe <- audit$action
audit$screen_if_severe[which(audit$action == "routine" &
                              nzchar(audit$severe_display))] <- "review"
stopifnot(nrow(routine) == 14L, sum(nzchar(routine$severe_display)) == 12L,
          sum(nzchar(routine$bad_scored)) == 13L,
          sum(audit$screen_if_severe == "routine") == 2L,
          routine$bad_scored[routine$component == "avia_paoc/EE"] ==
            "normality | independence",
          tab$Status[tab$Item == "Normality"] == "Severe",
          getQualityGrades(be)[["normality"]] == "Bad")
audit$decision <- ifelse(audit$action == "repair", "withhold and check source",
                  ifelse(audit$action == "review", "withhold for review", "routine checks"))
audit$decision[audit$component == "avia_paoc/AT"] <- "hold for review of residual trading days"
audit$template <- "rsa1"
audit$end <- "2025-12"
write.csv(audit, "outputs/release.csv", row.names = FALSE, na = "")
