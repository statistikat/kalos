#!/usr/bin/env bash
# Stocked R libraries supply the two builds of rkalos and the application.
set -euo pipefail
: "${R_BLAS_LIBRARY:?Set R_BLAS_LIBRARY to the R-configured installation}"
: "${OPENBLAS_LIBRARY:?Set OPENBLAS_LIBRARY to the OpenBLAS installation}"
where=$(cd "$(dirname "$0")" && pwd)
dest=${1:?Pass a new directory for the raw run}
mkdir "$dest"
cp -R "$where"/{benchmark.R,specifications.R,cases,blas_thread.c,limit.R} "$dest/"
cd "$dest"
mkdir -p bench/baseline/{r,openblas}
export KALOS_REV=452cd43443fb423925d4232a5be135250f67a805
export OPENBLAS_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 OMP_NUM_THREADS=6
export OMP_DYNAMIC=FALSE OMP_WAIT_POLICY=PASSIVE
unset PERSEPHONE_NUM_THREADS
R CMD SHLIB blas_thread.c
for BLAS_LANE in r openblas; do
    export BLAS_LANE R_LIBS="$R_BLAS_LIBRARY"
    if [[ $BLAS_LANE == openblas ]]; then export R_LIBS="$OPENBLAS_LIBRARY"; fi
    for n in 1 5 2 4 6; do
        KALOS_NUM_THREADS=$n Rscript --vanilla benchmark.R native "$n"
    done
done
R_LIBS="$R_BLAS_LIBRARY" BLAS_LANE=r KALOS_NUM_THREADS=1 Rscript --vanilla benchmark.R java 1
Rscript --vanilla "$where/compare.R" bench
python3 "$where/verify.py" bench
