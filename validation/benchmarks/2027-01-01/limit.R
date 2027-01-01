dyn.load(normalizePath("blas_thread.so"))
p <- getLoadedDLLs()[["rkalos"]][["path"]]
blas <- function(n=0L) .C("inspect_thread_count",as.character(p),as.integer(n))[[2]]
count_before <- blas()
stopifnot(count_before > 0L)
if(count_before != 1L) invisible(blas(1L))
cat("OpenBLAS threads",count_before,"before adjustment and",blas(),"before timing\n")
stopifnot(blas()==1L)
