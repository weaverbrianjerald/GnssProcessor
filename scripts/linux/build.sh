#!/bin/bash
# Configures and builds the engine on Linux.
#
#   sbatch -p share --constraint=avx2 -c 16 --mem=48G -t 02:00:00 scripts/linux/build.sh [target...]
#
# Without a target everything is built, the unit tests included.  The tree is
# build/linux-Release (GNSS_BUILD_TYPE=Debug: build/linux-Debug); data runs use Release.
# The binaries need AVX2, as on Windows: a job that runs them asks for
# --constraint=avx2 too, because the cluster still has nodes without it.
# Under sbatch the script runs from a spool copy: the checkout is the submit directory.
root="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
source "$root/scripts/linux/env.sh"
set -euo pipefail   # after env.sh: the cluster's profile scripts read unset variables

type="${GNSS_BUILD_TYPE:-Release}"
tree="$root/build/linux-$type"

cmake -S "$root" -B "$tree" \
    -DCMAKE_BUILD_TYPE="$type" \
    -DCMAKE_PREFIX_PATH="$GNSS_DEPS" \
    -DCMAKE_BUILD_RPATH="$(dirname "$("$CXX" -print-file-name=libstdc++.so)")"

target=()
if [ "$#" -gt 0 ]; then
    target=(--target "$@")
fi
cmake --build "$tree" -j "${SLURM_CPUS_PER_TASK:-4}" "${target[@]}"
