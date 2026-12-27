# 1 · Setup

**Goal:** build the code, run one PPP solution, run the unit tests.
**Time:** about half a day, mostly installs and the first build.

The steps are done in order. Each step ends with a **Check** that must pass before the
next step. The [troubleshooting table](#troubleshooting) covers the failures seen so far.

---

## Step 1: Install the tools

The build scripts assume the locations below. Using them avoids editing scripts. The tools
are installed in the order of the table: Git for Windows comes first, because vcpkg is
installed with `git`.

| Tool | Required location | Notes |
| --- | --- | --- |
| Git for Windows | any | Provides `git` and Git Bash. A terminal opened after the install finds `git`. |
| Visual Studio **2026** Community, "Desktop development with C++" workload, plus the individual component "MSVC Build Tools v14.51 for x64/x86" | default install dir (`C:\Program Files\Microsoft Visual Studio\18\Community`) | Provides MSVC, CMake 4.x and Ninja. A separate CMake is not needed. The build wrappers pin the compiler to MSVC 14.51 (the compiler of every current baseline) and stop with a message naming the component when it is missing. For the Professional or Enterprise edition, `$vsRoot` at the top of `scripts\vs2026_build.ps1` and `scripts\wt_build.ps1` is changed accordingly. |
| [vcpkg](https://github.com/microsoft/vcpkg) | `C:\vcpkg` | A current, full `git clone` followed by `bootstrap-vcpkg.bat` (the two commands below the table). A vcpkg tool older than Visual Studio 2026 does not detect that compiler ("Unable to find a valid Visual Studio instance"). The libraries are installed in Step 3. |
| Python **3.13** | `C:\Python313` | Used by the build (pybind11) and by every script. The build wrappers pass `C:/Python313` to CMake, so the path matters. The python.org installer puts Python elsewhere by default (`C:\Program Files\Python313` for all users, `%LOCALAPPDATA%\Programs\Python\Python313` for one user); "Customize installation", then "Customize install location" set to `C:\Python313`, gives the required path. An installed Python is linked there instead (no reinstall; the target path is the one the installer used): `New-Item -ItemType Junction -Path C:\Python313 -Target "C:\Program Files\Python313"` |
| MiKTeX (or TeX Live) | any | Needed only for edits to the LaTeX reference. Can be installed later. |

vcpkg, after Git for Windows and Visual Studio:

```powershell
git clone https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
```

PowerShell scripts (`venv\Scripts\Activate.ps1` in step 4, the build wrappers in step 5) are
blocked by the default execution policy of Windows PowerShell ("running scripts is disabled on
this system"). They are allowed once for the current user, without administrator rights:

```powershell
Set-ExecutionPolicy -Scope CurrentUser -ExecutionPolicy RemoteSigned
```

`RemoteSigned` runs local scripts and refuses unsigned scripts downloaded from the internet. A
single script also runs without the setting: `powershell -ExecutionPolicy Bypass -File
scripts\vs2026_build.ps1 -Config x64-Release`.

**Check:** `C:\vcpkg\vcpkg.exe version` prints a version, Visual Studio starts, and
`Get-ExecutionPolicy` prints `RemoteSigned`.

## Step 2: Clone the repository

The clone location is `C:\GnssProcessor`. The build wrapper and the IDE settings use
that path.

```powershell
git clone https://gitlab.com/weaverb/gnssprocessor.git C:\GnssProcessor
```

The project's git hooks are enabled once per clone:

```powershell
git -C C:\GnssProcessor config core.hooksPath .githooks
```

**Check:** `git -C C:\GnssProcessor config core.hooksPath` prints `.githooks`.

## Step 3: Install the C++ libraries

The repository root holds `vcpkg.json`, which lists the libraries and pins their
versions through a vcpkg baseline. One command, run from the repository root, installs
exactly those versions into the shared location `C:\vcpkg\installed` (once per machine,
30 to 60 min because the libraries are compiled):

```powershell
cd C:\GnssProcessor
C:\vcpkg\vcpkg.exe install --triplet x64-windows --x-install-root=C:\vcpkg\installed
```

Pinned versions: eigen3 3.4.0, spdlog 1.15.3 (fmt 11.0.2), nlohmann-json 3.12.0,
pybind11 2.13.6, gtest 1.17.0, netcdf-c 4.8.1 (hdf5 1.14.6), curl 8.14.1, zlib 1.3.1.

The build itself does not use manifest mode: `CMakeLists.txt` forces
`VCPKG_MANIFEST_MODE` off, so both build trees and the IDE share the one install.
On a machine whose `C:\vcpkg\installed` also serves other projects this command is not
used, because it removes packages that are not in the list. There the libraries are
installed by name: `vcpkg install eigen3 spdlog nlohmann-json pybind11 gtest netcdf-c
curl zlib --triplet x64-windows`.

**Check:** `C:\vcpkg\installed\x64-windows\include\Eigen` and
`C:\vcpkg\installed\x64-windows\include\nlohmann\json.hpp` exist.

## Step 4: Create the Python environment

```powershell
cd C:\GnssProcessor
C:\Python313\python.exe -m venv venv
venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

`venv\` is git-ignored. The environment is activated (`venv\Scripts\Activate.ps1`) in
every new terminal before a project script is run.

**Check:** `python -c "import hatanaka, pandas, plotly"` prints nothing.

## Step 5: Build

All builds go through the wrapper. A bare `cmake --build` fails on this machine setup,
because the wrapper is what loads the compiler environment and selects the correct CMake.

```powershell
scripts\vs2026_build.ps1 -Config x64-Release      # the program that runs data  (~10 min first time)
scripts\vs2026_build.ps1 -Config x64-Debug        # the unit tests              (~10 min first time)
```

Later builds recompile only what changed and take seconds to a minute.

> **Debug versus Release.** Data is run only with the **Release** executable. Unit
> tests are run from **Debug**. A Debug data run is 50 to 100 times slower, and its
> timing numbers are meaningless.

**Check:** `build\x64-Release\gnss_processor.exe` and `build\x64-Debug\gnss_tests.exe` exist.

## Step 6: Download the test data

The repository does not store GNSS data. One script downloads a fixed set of IGS
products and station files into `data\`.

The source is NASA CDDIS, which requires a free account:

1. Register at <https://urs.earthdata.nasa.gov>.
2. Create the file `%USERPROFILE%\_netrc` with one line:
   `machine urs.earthdata.nasa.gov login YOUR_USER password YOUR_PASSWORD`

The same file holds the logins of the NTRIP casters that the real-time configs use
([NTRIP logins](02_code_tour.md#ntrip-logins)).

Then:

```powershell
python scripts\bootstrap_internal_data.py
```

The script can be re-run safely. Existing files are skipped.

**Check:** `data\2024-129\products\` contains `.SP3`, `.CLK` and `.BIA` files, and
`data\static\atx\igs20.atx` exists.

## Step 7: Run a first PPP solution

```powershell
build\x64-Release\gnss_processor.exe config\ppp_internal.json
```

This processes one station for one day (2024, day 129) with IGS final products. The
run is fully described by that one JSON file. Its comments are part of the
documentation and are worth reading.

**Check:** the run ends without an error and writes trace files under `logs\`.
[Page 2](02_code_tour.md) describes those files and how to plot them.

## Step 8: Run the unit tests

```powershell
build\x64-Debug\gnss_tests.exe                                   # full suite, about 43 min on a loaded machine (2026-11-13)
build\x64-Debug\gnss_tests.exe --gtest_filter=StochasticModel*   # one suite, < 1 s
```

**Check:** the last line reads `[  PASSED  ]`, and the only skipped tests (if any) are
the fixture-gated ones: 4 on 2026-11-13. One needs the bootstrap SP3 file
(`FixtureSmokeTest.Sp3HeaderTimeConversionMatches`), three skip because the AVX2 build
forms every station densely (`NeqSparseStationNormalsTest`).

## Step 9 (optional): Build the API reference

Doxygen renders the header comments as HTML. The `docs` target exists only when CMake
found [Doxygen](https://www.doxygen.nl/) at configure time; [Graphviz](https://graphviz.org/download/)
adds class, collaboration and include graphs. Doxygen installed after the first configure
is picked up with `-Reconfigure`.

```powershell
C:\GnssProcessor\scripts\vs2026_build.ps1 -Config x64-Release -Target docs
```

**Check:** `build\x64-Release\html\index.html` opens on the repository README, styled by
the theme in `docs\css`. With Graphviz the build took 62 min on 2026-12-23 (zoomable SVG
graphs, two data runs on the same machine); without it, about a minute. The formulas of
the comments are typeset with LaTeX (packages `amsmath` and `mathtools`): 1,318 formulas
on that date, with no LaTeX error.

The development setup is complete. IDE debugging is covered on [page 5](05_debugging.md). The next page is the [code tour](02_code_tour.md).

---

## Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `Cannot open include file: 'memory'` | `cmake` was run directly. | Use `scripts\vs2026_build.ps1`. |
| `No CMAKE_CXX_COMPILER could be found` | Same cause, or the C++ workload is missing. | Use the wrapper; check the VS installer. |
| `vswhere.exe is not recognized` during a build | Harmless noise. | Ignore. |
| Warnings `C4828` (illegal character) | Old mixed-encoding comments. | Ignore. |
| `LNK1104: cannot open file ...gnss_processor.exe` | The exe is running, or another build is. | Close it, rebuild. |
| Linker error `unresolved external symbol` after a new `.cpp` was added | The file is missing from `CMakeLists.txt`. Sources are listed explicitly. | Add it to the list ([worked example, stage 6](03_worked_example.md#stage-6-write-the-unit-test)). |
| Bootstrap prints HTTP 401 | `_netrc` is missing or wrong. | Re-check Step 6. |
| Test run reports a failure in `SetUpTestSuite` | A fixture threw, usually because `data\` is missing. | Run Step 6. |
| Build breaks after a Visual Studio update | Stale CMake cache. | `scripts\vs2026_build.ps1 -Config x64-Debug -Reconfigure` |
