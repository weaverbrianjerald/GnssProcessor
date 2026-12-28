# Building on Linux (the OSU engineering cluster)

The engine is developed and built on Windows ([setup](01_setup.md)). This page covers the
second platform: the College of Engineering HPC cluster of Oregon State University, where
many runs can go side by side as Slurm jobs.

**State on 2026-12-28: built and tested on the cluster.** The record's 18 networks have the
same integers as on Windows, and no product value differs by more than 0.23 mm. The section
[What has been checked](#what-has-been-checked) has the figures.

## What differs from Windows

| | Windows | Linux |
| --- | --- | --- |
| Compiler | MSVC 14.51 | GCC 14.3 |
| Libraries | vcpkg at `C:\vcpkg` | cluster modules, plus `scripts/linux/install_deps.sh` |
| Where the build file finds them | fixed paths in `CMakeLists.txt` | `cmake/UnixDependencies.cmake`, through `CMAKE_PREFIX_PATH` |
| Optimization | `/O2 /arch:AVX2` | `-O2 -mavx2 -mfma -ffp-contract=off` |
| Debug information in Release | full (`/Zi`) | line numbers (`-g1`) |
| Build tree | `build/x64-Release` | `build/linux-Release` |
| Python bindings (`gnss_processor_module`) | built | not built |

`-ffp-contract=off` keeps GCC from fusing `a*b+c` into one rounding outside Eigen's own
kernels. The two builds still differ in the compiler and in the math library, so the output
files differ in their last digits. **Both sides of a comparison run on the same build.** One
Linux binary gives the same bytes on every node type tried and with 4 or 16 threads, because
`CMakeLists.txt` fixes the cache sizes that Eigen cuts its matrix products by. Without that,
Eigen reads them from the processor, and a node with a 48 KB first-level cache (AMD EPYC 9005)
gives other last digits than one with 32 KB.

`-g1` keeps the line numbers for stack traces and profiles. With `-g` the engine library alone
is 9 GB, and every program that links it waits on that.

## Before the first build

1. The HPC account is enabled in TEACH, and `sacctmgr -n show assoc user=$USER` lists an
   account (after `module load slurm`). Without one, Slurm refuses every job.
2. The directory `/nfs/hpc/share/$USER` exists. Build trees and runs go there: the home
   directory has a fixed quota of 25 GB. The share is scratch space, without backups.
3. The checkout is copied to the share. A bare repository there that takes a `git push` over SSH
   needs no GitLab or GitHub credentials on the cluster. `receive.shallowUpdate true` lets it
   take a push from a clone with one commit (80 MB instead of the whole history).

Compiling and running happen in Slurm jobs, not on the submit nodes.

## Build

From the root of the checkout on the cluster:

```bash
sbatch -p share --constraint="avx2&el9" -c 8 --mem=8G -t 00:30:00 scripts/linux/install_deps.sh
sbatch -p share --constraint="avx2&el9" -c 20 --mem=60G -t 02:00:00 scripts/linux/build.sh
```

The first command is needed once per account. It downloads Eigen, fmt, spdlog, nlohmann-json
and GoogleTest at the versions of the Windows build and installs them in `~/gnss_deps`
(another place: set `GNSS_DEPS`). Both scripts load their modules from `scripts/linux/env.sh`.
The libraries take about one minute on 8 cores.

**Every job, build or run, asks for `--constraint="avx2&el9"`.** The binaries need AVX2, and the
cluster still has Sandy Bridge and Ivy Bridge nodes without it. The nodes run two systems, Rocky
Linux 8 and 9 (features `el8` and `el9`): a binary built on 9 does not start on 8.

**Many small runs go into one job.** The scheduler starts about one waiting job per user in each
pass, so forty small jobs wait longer than two large ones. A job of 20 to 40 cores works through
a list of tasks instead. `-p share,preempt --requeue` adds the idle nodes of other groups; a job
there can be stopped and started again from the beginning.

## Runs

The reference files in `config/golden/` name their inputs by Windows paths
(`C:/GnssProcessor/data/...`, `C:/GnssProcessor/runs/...`). A run on the cluster uses a copy
with those roots replaced. The reference files themselves are generated and are not edited.

**Threads.** GCC's OpenMP threads spin while they wait, and starting them for small matrices
costs more than the product itself. Two settings avoid both, and the output stays the same to the
byte:

- `OMP_WAIT_POLICY=passive` in the environment of every run.
- `processing.eigen_threads` 1. A replay of one receiver also takes `network.parallel_max_threads`
  1: 7.5 s instead of 147 s when four of them shared four cores.

| Run | Cores | Time |
| --- | --- | --- |
| Network, 6 h, GPS + Galileo | 4 | 5 to 8 min, 2.5 GB |
| Network, 6 h, GPS alone | 4 | 2 to 3 min |
| Network, 24 h, GPS alone | 4 | 9 to 10 min |
| Receiver replay, 3 to 5 h | 1 | 5 to 10 s |

The git-ignored inputs (`data/static/*`, `data/<YYYY-DOY>/`) are linked into the checkout's
`data/` folder too: the engine and the unit tests look for some of them under the root of the
checkout they were built from.

## Writing code that both compilers accept

Five forms compile with MSVC and fail, or hang, on Linux. Each was found in this repository.

- **A nested struct as a default argument.** `const Arms& a = Arms{}` inside the class that nests
  `Arms` is rejected when the struct has member initializers. A static function returns the
  default instead (`NetworkSbasis::codeDatumFamilyArmsOff`).
- **`for (auto& kv : obs.measurements)`.** The iterator of `ObsValueMap` yields a pair of
  references by value, and a non-const reference does not bind to a temporary. The loop is
  written `auto&& kv`, or `const auto& kv` when it only reads.
- **An include path that starts at the wrong folder.** MSVC also looks for `#include "support/X.hpp"`
  beside the files that led to the including file; GCC looks beside the including file only.
  A header in `tests/support/` includes its neighbour as `"X.hpp"`.
- **A fixed bound on a random sample.** `std::normal_distribution` and `std::shuffle` use the
  generator's numbers in another order under GCC, so one seed gives another sample. A test that
  holds a sample against a bound takes its draws from `tests/support/SameDraws.hpp`.
- **Closing a listening socket to end a thread that waits in `accept()`.** On Linux the thread
  stays in `accept()`. `shutdown(socket, SHUT_RDWR)` comes first.

## What has been checked

On the cluster, 2026-12-27 and 2026-12-28, the sources of `main` b370dc0 with GCC 14.3:

- **Build.** Release and Debug compile and link completely, about 15 min each on 20 cores.
- **Unit tests.** The sources of `main` 10941e0 (round 55), Release: 7,722 cases, 7,665 passed,
  57 skipped, 0 failed. On b370dc0, Release and Debug: 7,480 cases, 1 failed, an archived config
  that named its base file under `C:/GnssProcessor`; its bases are relative paths now.
  `gnss_simulator_selftest` passes.
- **The record against Windows** (round 53, 18 networks of 6 h): no held integer differs. The
  largest difference of a product value is 0.0012 mm on the simulator and 0.23 mm on the observed
  days. The built-in receiver and 624 receiver replays agree to the printed 0.1 mm.
- **Repeatability.** The same bytes on Broadwell and Skylake nodes and with 4, 8 and 16 threads.
  On ten nodes of eight processor types, 2026-12-28, one receiver start gave the same bytes on
  eight; the two with AMD EPYC 9005 differed beyond the printed digits. With the
  fixed cache sizes two starts and two networks of 6 h run there are equal to the byte to the
  runs of the other nodes.

The unit tests load reference files that name `C:/GnssProcessor/...`. On Linux that is a relative
path: a folder `C:` in the checkout with a link `GnssProcessor` to the folder that holds `data` and
`runs` gives them their files.

On Windows, before the first build on the cluster (2026-12-21): the generated `build.ninja` was
identical before and after the build-file edits, for Release, Debug, Release with unity batches and
Release with SSE2. With the branch merged (round 55, 2026-12-28) the Debug suite on Windows gives
7,722 cases, 7,629 passed, 93 skipped, 0 failed, and the record's networks are unchanged by the
fixed cache sizes.
