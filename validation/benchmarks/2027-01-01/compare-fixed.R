# Use the same cases, optimizer controls and numerical gates as
# validation/reference/verify-arma-fits.R. See README for the pinned runtime.
args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) == 1L, nzchar(args), !file.exists(args))
out <- args[[1L]]
stopifnot(getRversion() == "4.5.2", rkalos::core_version()$commit ==
            "452cd43443fb423925d4232a5be135250f67a805")
tooling <- "validation/reference"
source(file.path(tooling, "common.R"))
source(file.path(tooling, "extended-fixtures.R"))
base_dir <- reference_fixture_dir(reference_root())
for (pkg in c("rjd3toolkit", "rjd3x13","rjd3tramoseats")) stopifnot(requireNamespace(pkg, quietly=TRUE))
pin <- extended_assert_oracle(base_dir)
reference_source_fixture("validation/fixtures/native/arma-fit-cases.R")
setup <- getFromNamespace("native_arma_objective_setup", "rkalos")
optimize_native <- getFromNamespace("native_arma_optimize", "rkalos")
control <- list(max_iterations = 200L, max_evaluations = 4000L)
source(file.path(tooling,"arma-fit-reference.R"))
cases <- arma_fit_cases()

cat(R.version.string, "Kalos",rkalos::core_version()$commit, rkalos::core_version()$provider, "\n")
print(vapply(pin$packages,`[[`,"","Version"))
cat(length(pin$jars), "pinned JAR files verified\n")
stopifnot(length(cases)==64L)
rows <- list()
capture <- function(case, reference, group, keys, native, jd, tolerance) {
  stopifnot(length(native)==length(jd), length(keys)==length(jd), length(tolerance) %in% c(1,length(jd)),
            all(is.finite(native)),all(is.finite(jd)))
  bitwise <- vapply(seq_along(native),function(i)
    identical(writeBin(as.double(native[i]), raw()), writeBin(as.double(jd[i]), raw())), logical(1))
  data.frame(case=case$id, model=case$kind, period=case$period, reference, group, field=keys,
             native=sprintf("%.17g",native), java=sprintf("%.17g",jd), bitwise, exact=native==jd,
             abs_error=abs(native-jd), scaled_error=abs(native-jd)/(1+abs(jd)), tolerance,
             within=abs(native-jd)<=tolerance*(1+abs(jd)),row.names=NULL)
}
for (case in cases) {
  native <- optimize_native(do.call(setup,case$arguments),control=control)
  stopifnot(native$converged,native$final$available)
  n <- native$final
  ln <- n$likelihood
  for (ref in c("x13","tramoseats")) {
    jd <- reference_executor(ref)(prepare_reference(case,ref))
    lj <- jd$estimation$likelihood
    blocks <- lapply(c("phi", "theta", "bphi", "btheta"),function(key) {
      x <- jd$description$arima[[key]]
      if (is.null(x)) numeric() else as.numeric(x["value",])
    })
    names(blocks) <- names(case$specification)
    # The objective uses polynomial AR signs, opposite to the fitted Java terms.
    blocks$ar <- -blocks$ar; blocks$seasonal_ar <- -blocks$seasonal_ar
    stopifnot(identical(lengths(blocks),lengths(case$specification)),
              identical(lengths(blocks),lengths(n$parameters$coefficients)))
    jb <- unlist(blocks,use.names=FALSE)
    nb <- unlist(n$parameters$coefficients,use.names=FALSE)
    fixed <- unlist(case$specification,use.names=FALSE)
    stopifnot(all(jb[!is.na(fixed)]==fixed[!is.na(fixed)]),all(nb[!is.na(fixed)]==fixed[!is.na(fixed)]))
    fields <- paste0(rep(names(blocks),lengths(blocks)),"[",sequence(lengths(blocks)),"]")
    vars <- jd$description$variables
    stopifnot(identical(tail(vapply(vars,`[[`,"","name"),2),c("r.x","r.fixed")),
              identical(names(ln$regression_coefficients)[1:2],c("x","fixed")))
    beta <- vapply(vars,function(v) v$coef$value,numeric(1))[c(2,3,1)]
    stopifnot(beta[2]==.2,ln$regression_coefficients[2]==.2)
    rows[[length(rows)+1L]] <- rbind(
      capture(case,ref,ifelse(is.na(fixed),"arma_estimated","arma_fixed"),fields,nb,jb,ifelse(is.na(fixed),1e-4,0)),
      capture(case,ref,c("regression_estimated","regression_fixed","regression_estimated"),
              names(ln$regression_coefficients),ln$regression_coefficients,beta,c(1e-5,0,1e-5)),
      capture(case,ref,"counts",c("effective_observations","nparams"),c(ln$finite_count,ln$nparams_profiled),
              c(lj$neffectiveobs,lj$nparams),0),
      capture(case,ref,"adjusted_log_likelihood","adjusted_log_likelihood",n$adjusted_log_likelihood,lj$adjustedll,2e-8))
  }
}
res<-do.call(rbind,rows)
stopifnot(nrow(res) == 976L, dir.create(out))
write.csv(res, file.path(out, "fixed-fields.csv"), row.names = FALSE)
summary<-function(x) data.frame(n=nrow(x),bitwise=sum(x$bitwise),exact=sum(x$exact),within=sum(x$within),
                                max_abs_error=max(x$abs_error),max_scaled_error=max(x$scaled_error))
summarize<-function(keys,name) {
  tab<-do.call(rbind,lapply(split(res,res[keys],drop=TRUE),function(x)cbind(x[1,keys,drop=FALSE],summary(x))))
  rownames(tab)<-NULL
  write.csv(tab,file.path(out,paste0("fixed-",name,".csv")),row.names=FALSE)
  tab
}
groups <- summarize(c("reference","group"),"summary")
cases <- summarize(c("reference","case"),"cases")
print(groups,digits=10,row.names=FALSE)
print(summary(res),digits=10,row.names=FALSE)
cat("All exact pairs",sum(cases$exact==cases$n),"/",nrow(cases),"\n")
cat("Largest errors per group\n")
print(do.call(rbind,lapply(split(res,res$group),function(x)x[which.max(x$abs_error),c("reference","case","field","abs_error")])),row.names=FALSE)
stopifnot(nrow(cases)==128L,all(res$within))
