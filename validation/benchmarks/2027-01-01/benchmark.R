args <- commandArgs(TRUE)
lane <- args[[1]]
nt <- as.integer(args[[2]])
is_java <- lane=="java"
suppressPackageStartupMessages(library(persephone3))
info <- rkalos::core_version()
provider <- switch(Sys.getenv("BLAS_LANE"),r="R-configured BLAS/LAPACK",openblas="OpenBLAS")
if (Sys.getenv("BLAS_LANE")=="openblas") source("limit.R")
stopifnot(as.character(getRversion())=="4.6.2",info$commit==Sys.getenv("KALOS_REV"),
          info$provider==provider, info$parallel$compiled,
          info$parallel$probe_threads==nt)
cat("R package",find.package("rkalos"),find.package("persephone3"),"\n")
print(info)
if(is_java) {
 stopifnot(as.character(packageVersion("rjd3tramoseats"))=="3.9.0",as.character(packageVersion("rjd3x13"))=="3.9.0")
}
cat(lane,nt,"threads",info$parallel$probe_threads,"\n")
read_ts <- function(file){
  meta<-strsplit(readLines(file,n=1)," ")[[1L]]
  ts(scan(file,skip=1,quiet=TRUE),start=as.numeric(meta[2:3]),frequency=12)
}
inputs <- list(HR=read_ts("cases/HR_air_RSA5c.dat"), AT=read_ts("cases/AT_ind_RSA5c.dat"))
stopifnot(length(inputs$HR)==224,length(inputs$AT)==252)
templates <- list(perX13=c("rsa0","rsa1","rsa2c","rsa3","rsa4","rsa5c"),
                perTramo=c("rsa0","rsa1","rsa2","rsa3","rsa4","rsa5","rsafull"))
source("specifications.R")
templates <- lapply(templates, c, extra)
cases <- do.call(rbind,lapply(names(templates),function(method)expand.grid(series=names(inputs),method=method,preset=templates[[method]],stringsAsFactors=FALSE)))
cases$id <- with(cases,paste(series,method,preset,sep="-"))
stopifnot(nrow(cases) == 46L, !anyDuplicated(cases$id))
provider <- if (is_java) "java" else Sys.getenv("BLAS_LANE")
dir.create(file.path("bench", "capture", provider), recursive = TRUE, showWarnings = FALSE)
one <- function(i,itr){
  row <- cases[i,]
  series <- inputs[[row$series]]
  arg <- c(list(series, backend = if (is_java) "rjd3" else "native"),
           options_for(row$preset, series))
  w <- character()
  start <- Sys.time()
  obj <- withCallingHandlers({
    x <- do.call(row$method,arg)
    x$run()
    x
  },warning=function(c){w<<-c(w,conditionMessage(c));invokeRestart("muffleWarning")})
  ms <- 1000*as.numeric(difftime(Sys.time(),start,units="secs"))
  stopifnot(identical(obj$result$status$code,"success"),obj$backend==arg$backend,
            length(obj$adjusted)==length(inputs[[row$series]]),all(is.finite(obj$adjusted)))
  if (row$preset %in% extra) {
    path <- file.path("bench", "capture", provider, paste0(row$id, ".rds"))
    fields <- capture_fit(obj)
    if (nt == 1L && itr == 0L) saveRDS(fields, path, compress = FALSE)
    if (!identical(readRDS(path), fields, num.eq = FALSE))
      stop("Non-repeatable benchmark output for ", row$id, " at ", nt, " workers")
  }
  if(!is_java){
    value <- serialize(list(raw=obj$output,result=obj$result,warnings=w),NULL,version=3)
    path <- file.path("bench","baseline",Sys.getenv("BLAS_LANE"),paste0(row$id,".rds"))
    if(nt==1L && itr==0L)saveRDS(value,path,compress=FALSE)
    if(!identical(readRDS(path),value))stop("Mismatch ",row$id," at ",nt," workers in repeat ",itr)
  }
  data.frame(row,workers=nt,lane=lane,iteration=itr,ms=ms,warnings=length(w))
}
for(i in seq_len(nrow(cases)))invisible(one(i,0L))
if(is_java)cat("JVM",rJava::.jcall("java/lang/System","S","getProperty","java.version"),"\n")
set.seed(42042)
out <- vector("list",5L)
for(itr in 1:5){
 out[[itr]] <- do.call(rbind,lapply(sample.int(nrow(cases)),one,itr=itr))
 cat("finished round",itr,"at",as.character(Sys.time()),"\n")
}
stopifnot(is_java || !any(grepl("^(rJava|rjd3|RProtoBuf)",loadedNamespaces())))
if (Sys.getenv("BLAS_LANE")=="openblas") stopifnot(blas()==1L)
write.csv(do.call(rbind,out),file.path("bench",paste0(Sys.getenv("BLAS_LANE"),"-",lane,nt,".csv")),row.names=FALSE)
