# Building on Linux (the OSU engineering cluster)

The engine is developed and built on Windows ([setup](01_setup.md)). This page covers the
second platform: the College of Engineering HPC cluster of Oregon State University, where
many runs can go side by side as Slurm jobs.

**State on 2026-12-21: written and checked on Windows, not yet built on the cluster.** The
section [What has been checked](#what-has-been-checked) lists what that covers.

## What differs from Windows

| | Windows | Linux |
| --- | --- | --- |
| Compiler | MSVC 14.51 | GCC 14.3 |
| Libraries | vcpkg at `C:\vcpkg` | cluster modules, plus `scripts/linux/install_deps.sh` |
| Where the build file finds them | fixed paths in `CMakeLists.txt` | `cmake/UnixDependencies.cmake`, through `CMAKE_PREFIX_PATH` |
| Optimization | `/O2 /arch:AVX2` | `-O2 -mavx2 -mfma -ffp-contract=off` |
| Build tree | `build/x64-Release` | `build/linux-Release` |
| Python bindings (`gnss_processor_module`) | built | not built |

`-ffp-contract=off` keeps GCC from fusing `a*b+c` into one rounding outside Eigen's own
kernels. The two builds still differ in the compiler and in the math library, so equal output
is not expected. **Runs are compared within one build only**, and the Linux build needs a
baseline of its own.

## Before the first build

1. The HPC account is enabled in TEACH, and `sacctmgr -n show assoc user=$USER` lists an
   account (after `module load slurm`). Without one, Slurm refuses every job.
2. The directory `/nfs/hpc/share/$USER` exists. Build trees and runs go there: the home
   directory has a fixed quota of 25 GB. The share is scratch space, without backups.
3. The checkout is copied to the share. A git bundle over SSH needs no GitLab or GitHub
   credentials on the cluster.

Compiling and running happen in Slurm jobs, not on the submit nodes.

## Build

From the root of the checkout on the cluster:

```bash
sbatch -p share -c 4 --mem=8G -t 00:30:00 scripts/linux/install_deps.sh
sbatch -p share --constraint=avx2 -c 16 --mem=48G -t 02:00:00 scripts/linux/build.sh
```

The first command is needed once per account. It downloads Eigen, fmt, spdlog, nlohmann-json
and GoogleTest at the versions of the Windows build and installs them in `~/gnss_deps`
(another place: set `GNSS_DEPS`). Both scripts load their modules from `scripts/linux/env.sh`.
The memory and time requests are first guesses, to be corrected from the first build.

**Every job that runs the engine asks for `--constraint=avx2`.** The binaries need AVX2, and
the cluster still has Sandy Bridge and Ivy Bridge nodes without it.

## Runs

The reference files in `config/golden/` name their inputs by Windows paths
(`C:/GnssProcessor/data/...`, `C:/GnssProcessor/runs/...`). A run on the cluster uses a copy
with those roots replaced. The reference files themselves are generated and are not edited.

## Writing code that both compilers accept

Three forms compile with MSVC and fail, or hang, on Linux. Each was found in this repository.

- **A nested struct as a default argument.** `const Arms& a = Arms{}` inside the class that nests
  `Arms` is rejected when the struct has member initializers. A static function returns the
  default instead (`NetworkSbasis::codeDatumFamilyArmsOff`).
- **`for (auto& kv : obs.measurements)`.** The iterator of `ObsValueMap` yields a pair of
  references by value, and a non-const reference does not bind to a temporary. The loop is
  written `auto&& kv`, or `const auto& kv` when it only reads.
- **Closing a listening socket to end a thread that waits in `accept()`.** On Linux the thread
  stays in `accept()`. `shutdown(socket, SHUT_RDWR)` comes first.

## What has been checked

- **Windows is unchanged by the build-file edits.** The generated `build.ninja` (every compile
  and link command) is identical before and after, for Release, Debug, Release with unity
  batches and Release with SSE2.
- **The Linux branch of the build file configures**, with GCC and the target system set to
  Linux, on a Windows machine. No MSVC option is left in its commands.
- **The sources pass GCC's syntax and type check** (GCC 16.2 from MSYS2, on Windows): the 416
  engine sources, the 20 sources of the programs and the simulator, and 75 of the 632 test
  sources.
- **The modules in `env.sh` load on a submit node**, and GCC 14.3 finds the headers of netCDF,
  curl and zlib there.

Open until the first job on the cluster: the Linux sides of the `#ifdef _WIN32` sections (the
check above compiles their Windows sides), linking, the unit tests, the headers of curl and
zlib on the compute nodes, downloads from a compute node, and any run.
