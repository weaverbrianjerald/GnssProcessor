# Binaries hand-over: PPP without a build

This page lists what a hand-over of compiled programs contains, how
`scripts\make_handoff_bundle.ps1` assembles it, and how the folder is used on a machine
with no Visual Studio, vcpkg or source tree. Processing one's own files then follows
[own_rinex.md](own_rinex.md) from its step 3, with the bundle folder in place of the
repository root.

## What the hand-over contains

| Item | Source | Why |
| --- | --- | --- |
| `bin\gnss_processor.exe` | the **Release** build tree (`build\x64-Release`) | Data runs use Release only; a Debug exe is 50 to 100 times slower. |
| `bin\*.dll` from the build tree (`spdlog`, `fmt`, `netcdf`, `hdf5`, `hdf5_hl`, `szip`, `libcurl`, `zlib1`) | vcpkg, copied next to the exe by the build | The exe links them dynamically (`dumpbin /dependents`). `gtest*.dll` is left out. |
| `bin\msvcp140*.dll`, `vcruntime140*.dll`, `concrt140.dll`, `vccorlib140.dll`, `vcomp140.dll` | `VC\Redist\MSVC\14.51.*\x64\Microsoft.VC145.CRT` and `...OpenMP` of Visual Studio 2026 | The C++ runtime and OpenMP of the pinned compiler. Shipped next to the exe, so no Visual C++ Redistributable is installed on the target. |
| `data\static\atx\igs20.atx` | `data\static\` | Satellite and receiver antenna calibrations. |
| `data\static\nc\EOT20_load.nc` (273 MiB) | `data\static\` | Ocean tide loading, read when `model_corrections.enable_ocean_tide_loading` is true. Left out with `-NoEot20`, which also switches that key off in the shipped config. |
| `data\static\gpt3\gpt3_5.grd` | `data\static\` | Troposphere grid, used when `receiver.troposphere_apriori_source` is `gpt3`. |
| `data\<YYYY-DOY>\` (optional) | `-SampleDate`, `-SampleStation` | One day's products (with SP3 and CLK of the neighbour days) and one station, for a first run before the contributor's own products are in place. |
| `config\ppp_start_dual.json` | `config\ppp_start_dual.json`, the same two lines changed | The first config to run: GPS + Galileo, dual frequency, only signals the CODE bias file covers ([own_rinex.md](own_rinex.md), step 5). |
| `config\ppp_rtk_start.json` | `config\ppp_rtk_start.json`, the same two lines changed | PPP-RTK with integer ambiguity fixing, four systems, every band: the fixing settings of the reference configurations. The best Nome result of the shipped configs (median 3D 1.15 cm in hours 2 to 23, against 1.70 cm for `ppp_start_dual.json`). |
| `config\ppp_own_rinex.json` | `config\ppp_internal.json`, two lines changed | `files.internal_data_root` is the **absolute** path of the bundle's `data\`, and `files.observation_path` points at the sample (or is empty). Four systems, every band. |
| `pyviz\` | the repository | The plotting package; needs Python 3.13 with `pyviz\requirements.txt`. |
| `tools\rinex_multipath.py`, `compare_ppp_runs.py`, `fetch_products.py`, `rinex_trim.py` | `scripts\` of the repository | Code multipath per signal from a RINEX file and two runs side by side ([analysis_tools.md](analysis_tools.md)); the products of a day without an account, and a RINEX time window and header edits ([file_tools.md](file_tools.md)). The last two need no Python package. |
| `check_cpu.ps1` | written by the script | Prints whether the CPU has AVX2. It asks Windows (`IsProcessorFeaturePresent`), so it runs in Windows PowerShell 5.1 as well as in PowerShell 7. |
| `MANIFEST.txt` | written by the script | Commit, `GNSS_ARCH` of the build tree, SHA-256 of the exe, the file list. |
| `LICENSE`, `CITATION.cff` | the repository | The licence forbids redistribution without written permission: a hand-over is made with the owner's permission. |

### Two properties of the exe that shape the folder

1. **The data root.** A relative `files.internal_data_root` (such as `"./data"`) is resolved
   against the source folder baked into the exe at CMake configure time
   (`GNSS_PROJECT_ROOT`, `src/core/config/GnssConfigLoad.cpp`), not against the exe or the
   working folder. On another machine that folder does not exist, and on the build machine a
   relative root silently reads the build checkout's `data\` (seen in the trial: a moved
   bundle with `"./data"` logged the clone's data root). The shipped config therefore carries
   an absolute root, and after the folder is moved that one line is edited. The run log
   names the root it uses (`Internal data root: ...` in `logs\gnss_config.log`).
2. **The instruction set.** The default build is `GNSS_ARCH=AVX2` (CMake cache, since
   2026-11-07). Every machine that runs it needs a CPU with AVX2; `check_cpu.ps1` answers
   that. For a CPU without AVX2 the bundle is assembled from an SSE2 build:
   `scripts\wt_build.ps1 -Config x64-Release -Arch SSE2` writes `build\x64-Release-sse2`,
   which is passed as `-BuildDir`. Outputs of the two builds differ by a small neutral
   spread, so results are compared within one build only.

Features that call Python from the exe (`processing.auto_report`,
`data_download.atx_auto_refresh`) look for scripts under the baked source folder and are
off in the shipped config; the report is run by hand from `pyviz\` (below).

## Assembling the folder

From a checkout with a Release build:

```powershell
scripts\make_handoff_bundle.ps1 -SampleDate 2024-129 -SampleStation nya200nor
```

The default destination is `D:\GnssProcessorSupport\handoff\gnss_processor_<date>`
(`-Out` for another). The script refuses a Debug tree, an existing destination and a
missing static file. Nothing is uploaded or published; the folder is handed over by the
owner. With the sample above the folder is 534 MiB (EOT20 273, the sample day 167, `igs20.atx` 57,
the exe and DLLs 33).

## Using the folder

1. **Check the CPU** (Windows PowerShell 5.1 or PowerShell 7):
   ```powershell
   powershell -ExecutionPolicy Bypass -File check_cpu.ps1
   ```
   `-ExecutionPolicy Bypass` lets this one script run where the default policy disables
   scripts. `AVX2 supported: False` with an AVX2 bundle means an SSE2 bundle is needed.
2. **Set the data root.** In the three files of `config\`, `files.internal_data_root` is set to
   the absolute path of the folder's `data\` (forward slashes), when the folder no longer sits
   where it was assembled.
3. **Run from the bundle folder**, which is where `logs\` is written and against which a
   relative `observation_path` is read; `ppp_start_dual.json` first:
   ```powershell
   cd <bundle folder>
   bin\gnss_processor.exe config\ppp_start_dual.json
   ```
   `config\ppp_rtk_start.json` (PPP-RTK with integer fixing, the best Nome result) and
   `config\ppp_own_rinex.json` (PPP, four systems, every band) run the same way. Each run
   rewrites `logs\`; renaming the folder first keeps the earlier run.
4. **Plot** (optional; Python 3.13). `Activate.ps1` is a script too: it needs
   `Set-ExecutionPolicy -Scope CurrentUser -ExecutionPolicy RemoteSigned` once (no
   administrator rights), as on [Setup, step 1](01_setup.md#step-1-install-the-tools).
   ```powershell
   python -m venv venv
   venv\Scripts\Activate.ps1
   pip install -r pyviz\requirements.txt
   python pyviz\run_report.py logs
   ```

The contributor's own files and products are placed and configured as on
[own_rinex.md](own_rinex.md), with the bundle's `data\` as the data root. The three shipped configs
are kinematic (`position_q` `1e2`) until that key is edited.

**Not tested: a machine without Visual Studio.** Every trial ran on the build machine with
`PATH` reduced; the DLLs of Visual Studio stay installed there, so a DLL missing from `bin\`
would not show. A first run on a machine without Visual Studio is the remaining check: a
missing DLL stops the exe at start with a Windows dialog naming it.

**Trial, 2026-11-30.** The bundle above was copied to a new folder, step 2 was done with one
text replacement, and the run was started with `PATH` reduced to `C:\Windows\System32;C:\Windows`
(no Visual Studio, vcpkg or Python on it): exit 0 in 1 min 24 s, the bundle's data root in
the log, and `state_trace.csv` byte-identical to the run of the same config in the build
checkout. The shipped `pyviz\` rendered the report with an existing Python environment; the
`pip install` of step 4 was not exercised (it downloads packages). The trial machine has AVX2;
an SSE2 bundle and a machine without AVX2 were not tried.
