# Use the spin processor for code.R and the local Pandoc executable for HTML.
# This keeps the report standalone and requires no web resources.
stopifnot(requireNamespace("knitr", quietly = TRUE), nzchar(Sys.which("pandoc")))
dir.create("build", showWarnings = FALSE)
doc <- knitr::spin("code.R", knit = FALSE, format = "Rmd")
md <- knitr::knit(doc, output = "build/code.md", quiet = TRUE)
status <- system2("pandoc", c("--standalone", "--from=markdown", "--to=html5",
  "--metadata", "pagetitle=Kalos-replication", "--output=code.html", md))
stopifnot(status == 0L)
