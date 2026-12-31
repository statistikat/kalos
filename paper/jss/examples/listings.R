# Produce JSS transcripts directly from the code that ran. A region contains
# complete expressions. Keep the saved listings usable without any interpreters.
listing <- function(name, input, output = character()) {
  lines <- c("\\begin{CodeChunk}", "\\begin{CodeInput}", input,
             "\\end{CodeInput}", if (length(output))
               c("\\begin{CodeOutput}", sub(" +$", "", output), "\\end{CodeOutput}"),
             "\\end{CodeChunk}")
  writeLines(lines, file.path("outputs", paste0(name, ".tex")))
}

region <- function(lines, name) {
  boundary <- function(tag) {
    i <- grep(paste0("^[ ]*(#|//) ", tag, " ", name, "$"), lines)
    stopifnot(length(i) == 1L)
    i
  }
  seq.int(boundary("BEGIN") + 1L, boundary("END") - 1L)
}

# Run each expression once. srcref preserves indentation and command prompts.
run_r <- function(stem) {
  file <- file.path("examples", paste0(stem, ".R"))
  lines <- readLines(file)
  commands <- parse(file, keep.source = TRUE)
  starts <- vapply(attr(commands, "srcref"), function(x) x[1L], integer(1))
  env <- new.env(parent = globalenv())
  result <- lapply(commands, function(cmd) capture.output({
    value <- withVisible(eval(cmd, env))
    if (value$visible) print(value$value)
  }))
  for (name in sub("^# BEGIN ", "", grep("^# BEGIN ", lines, value = TRUE))) {
    i <- region(lines, name)
    input <- paste0(ifelse(i %in% starts, "R> ", "+  "), lines[i])
    listing(name, input, unlist(result[starts %in% i]))
  }
  output <- unlist(result)
  writeLines(output, file.path("outputs", paste0(stem, ".txt")))
  writeLines(output)
  env
}

run <- function(command, args) {
  out <- system2(command, args, stdout = TRUE)
  if (!is.null(attr(out, "status"))) stop("Failed to run ", command)
  out
}
