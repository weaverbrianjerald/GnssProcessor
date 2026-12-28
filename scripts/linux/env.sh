# Build and run environment on the OSU College of Engineering cluster.
#
# Sourced by the other scripts in this folder (`source scripts/linux/env.sh`), in a login
# shell and in Slurm jobs.  Another Linux machine sets the same three variables by hand:
# GNSS_DEPS (where install_deps.sh puts the libraries), CC and CXX.

# A batch shell does not always read the profile that defines `module`.
if ! type module >/dev/null 2>&1; then
    source /etc/profile
fi

module load gcc/14.3 cmake/3.31.8 netcdf-c/4.9.3

export CC=gcc
export CXX=g++
export GNSS_DEPS="${GNSS_DEPS:-$HOME/gnss_deps}"
