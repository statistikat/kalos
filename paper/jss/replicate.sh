#!/usr/bin/env bash
# Run from any directory. All compiled artifacts stay in the extracted project.
set -euo pipefail
paper=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$paper/../../.." && pwd)
cd "$root"
build="$paper/build/replication"
action=${1:-all}
case "$action" in
  all|build|check|report) ;;
  *) echo "Usage: bash replicate.sh [all|build|check|report]" >&2; exit 2 ;;
esac
export CMAKE_PREFIX_PATH="$build/prefix"
export R_LIBS="$build/R${R_LIBS:+:$R_LIBS}"
export PERSEPHONE3_SRC="$root/persephone3"
export PYTHON="$build/venv/bin/python"
export OMP_NUM_THREADS=1 KALOS_NUM_THREADS=1 PERSEPHONE_NUM_THREADS=1
export OPENBLAS_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 OMP_DYNAMIC=FALSE
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
export PYTHONDONTWRITEBYTECODE=1 PIP_DISABLE_PIP_VERSION_CHECK=1
unset PYTHONPATH PYTHONHOME

if [[ $action == all || $action == build ]]; then
    # Point to an existing interpreter with the build requirements for offline use.
    builder=${BUILDER_PYTHON:-python3}
    # The standalone build must identify the same numerical core as both bindings.
    core=$("$builder" - <<'PY'
import json
from pathlib import Path

def revision(package):
    return json.loads((Path(package) / "core.lock.json").read_text())["commit"]

if revision("rkalos") != revision("pykalos"):
    raise SystemExit("The R and Python bindings pin different Kalos revisions")
print(revision("rkalos"))
PY
    )
    mkdir -p "$build/R" "$build/packages" "$build/wheels"
    "$builder" -m venv "$build/venv"
    cmake -S kalos -B "$build/core" -DCMAKE_BUILD_TYPE=Release \
        -DKALOS_BUILD_TESTS=OFF -DKALOS_OPENMP=OFF \
        -DKALOS_REVISION="$core" \
        -DCMAKE_INSTALL_PREFIX="$CMAKE_PREFIX_PATH"
    cmake --build "$build/core" --config Release
    cmake --install "$build/core" --config Release
    if [[ -n ${BUILDER_PYTHON:-} ]]; then
        "$builder" -m pip wheel --no-build-isolation --no-index --no-deps \
            --wheel-dir "$build/wheels" ./pykalos
        "$PYTHON" -m pip install --no-index --no-deps --force-reinstall \
            --find-links "$build/wheels" pykalos==0.1.0
    else
        "$PYTHON" -m pip install --no-deps --force-reinstall ./pykalos
    fi
    # Install local sources in dependency order, preserving the distributed trees.
    export KALOS_BLAS_PROVIDER=r
    for package in rkalos persephone3; do
        work=$(mktemp -d "$build/packages/$package.XXXXXX")
        cp -R "$package" "$work/"
        R CMD INSTALL --preclean --clean --library="$build/R" "$work/$package"
    done
    [[ $action != build ]] || exit 0
fi
cd "$paper"
if [[ $action == report ]]; then
    Rscript --vanilla report.R
else
    Rscript --vanilla code.R
fi
