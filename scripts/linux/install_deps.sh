#!/bin/bash
# Installs the third-party libraries the cluster has no module for into $GNSS_DEPS.
#
#   sbatch -p share -c 4 --mem=8G -t 00:30:00 scripts/linux/install_deps.sh
#
# The versions are the ones the Windows build uses (vcpkg, docs/onboarding/01_setup.md).
# Eigen's must match: another version changes the arithmetic of the kernels.
# netCDF, curl, zlib and the compiler come from the cluster (scripts/linux/env.sh).
# Under sbatch the script runs from a spool copy: the checkout is the submit directory.
root="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
source "$root/scripts/linux/env.sh"
set -euo pipefail   # after env.sh: the cluster's profile scripts read unset variables

jobs="${SLURM_CPUS_PER_TASK:-4}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# fetch_and_install <name> <git url> <tag> [cmake options...]
fetch_and_install() {
    local name="$1" url="$2" tag="$3"
    shift 3
    echo "=== $name $tag"
    git clone --quiet --depth 1 --branch "$tag" "$url" "$work/$name"
    cmake -S "$work/$name" -B "$work/$name-build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$GNSS_DEPS" \
        -DCMAKE_PREFIX_PATH="$GNSS_DEPS" \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON "$@" >"$work/$name.log" 2>&1 \
        || { tail -40 "$work/$name.log"; return 1; }
    cmake --build "$work/$name-build" -j "$jobs" >>"$work/$name.log" 2>&1 \
        || { tail -40 "$work/$name.log"; return 1; }
    cmake --install "$work/$name-build" >>"$work/$name.log" 2>&1
}

fetch_and_install eigen https://gitlab.com/libeigen/eigen.git 3.4.0 \
    -DBUILD_TESTING=OFF -DEIGEN_BUILD_DOC=OFF
fetch_and_install fmt https://github.com/fmtlib/fmt.git 11.0.2 \
    -DFMT_TEST=OFF -DFMT_DOC=OFF
# The engine includes <fmt/format.h> itself, so spdlog must use the same fmt.
fetch_and_install spdlog https://github.com/gabime/spdlog.git v1.15.3 \
    -DSPDLOG_FMT_EXTERNAL=ON -DSPDLOG_BUILD_EXAMPLE=OFF
fetch_and_install json https://github.com/nlohmann/json.git v3.12.0 \
    -DJSON_BuildTests=OFF
fetch_and_install googletest https://github.com/google/googletest.git v1.17.0 \
    -DBUILD_GMOCK=OFF

echo "Installed in $GNSS_DEPS"
