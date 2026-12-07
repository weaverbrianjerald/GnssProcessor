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
| `data\static\nc\EOT20_load.nc` (273 MiB) | `data\static\` | Ocean tide loading, read when `model_corrections.enable_ocean_tide_loading` is true: the shipped configs name it under the data root (`data_download.nc_path`: `static/nc/EOT20_load.nc`). Left out with `-NoEot20`, which also switches that key off in the shipped config. |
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

Every command below is typed in PowerShell (Windows PowerShell 5.1, which every Windows machine
has, or PowerShell 7), opened from the Start menu without administrator rights. Each step names
what a correct result looks like. The folder is assumed unzipped to `C:\gnss_processor_<date>`;
another location works the same way.

1. **Go to the folder that holds `bin\`.**
   ```powershell
   cd C:\gnss_processor_<date>
   ```
   ```powershell
   Test-Path bin\gnss_processor.exe
   ```
   Correct: `True`. `False` usually means that Windows "Extract All" made a folder inside the
   folder; then `cd C:\gnss_processor_<date>\gnss_processor_<date>` and the test again. Every
   later step runs in the folder where the test prints `True`.
2. **Check the CPU.**
   ```powershell
   powershell -ExecutionPolicy Bypass -File check_cpu.ps1
   ```
   Correct: `AVX2 supported: True`. `-ExecutionPolicy Bypass` lets this one script run where
   the default policy disables scripts. `AVX2 supported: False` with an AVX2 bundle means an
   SSE2 bundle is needed.
3. **Set the data root.** The three files of `config\` name the folder where the bundle was
   assembled. This command writes the absolute path of this folder's `data\` (forward slashes)
   into `files.internal_data_root` of all three; the same edit can be made by hand in a text
   editor.
   ```powershell
   $root = (Get-Location).Path.Replace('\','/') + '/data'; Get-ChildItem config\*.json | ForEach-Object { $t = [IO.File]::ReadAllText($_.FullName); [IO.File]::WriteAllText($_.FullName, [regex]::Replace($t, '("internal_data_root"\s*:\s*")[^"]*"', '${1}' + $root + '"')) }
   ```
   ```powershell
   Select-String -Path config\*.json -Pattern '"internal_data_root"'
   ```
   Correct: three lines, each naming this folder's `data`, for example
   `"C:/gnss_processor_<date>/data"`.
4. **Run the Nome day, the quick config first.** The run starts from this folder, which is
   where `logs\` is written and against which the sample's relative `observation_path` is read.
   ```powershell
   bin\gnss_processor.exe config\ppp_start_dual.json
   ```
   ```powershell
   $LASTEXITCODE
   ```
   Correct: `0` after about half a minute (24.8 s on the build machine, 2026-12-04), and
   `code rows excluded : 0` in the summary near the end of the console output. Each run
   rewrites `logs\`, so the folder is renamed to keep it:
   ```powershell
   Rename-Item logs logs_ppp_start_dual
   ```
5. **Run the best Nome config**, PPP-RTK with integer fixing.
   ```powershell
   bin\gnss_processor.exe config\ppp_rtk_start.json
   ```
   ```powershell
   $LASTEXITCODE
   ```
   Correct: `0` after a few minutes (146 s on the build machine). The positions are in
   `logs\state_trace.csv`: median 3D 1.15 cm in hours 2 to 23 from the station's 24 h static
   solution, integers fixed at 25 % of those epochs, the first fix after 40 min.
   `config\ppp_own_rinex.json` (PPP, four systems, every band) runs the same way (1.91 cm).
6. **Plot** (optional; Python 3.13). `Activate.ps1` is a script too: it needs
   `Set-ExecutionPolicy -Scope CurrentUser -ExecutionPolicy RemoteSigned` once (no
   administrator rights), as on [Setup, step 1](01_setup.md#step-1-install-the-tools).
   ```powershell
   python -m venv venv
   venv\Scripts\Activate.ps1
   pip install -r pyviz\requirements.txt
   python pyviz\run_report.py logs
   ```
   Two sky plots read the traces the starting configs switch on. `residual_skyplot` draws
   every code and phase residual at its satellite's azimuth and elevation, with the residual
   RMS per direction cell: multipath shows as a direction with large residuals on every
   satellite that crosses it. It reads `satellite_status_trace.csv`
   (`logging.enable_sat_status_trace`, on in `ppp_start_dual.json` and `ppp_rtk_start.json`)
   and is best read on a PPP run, whose residuals belong to one satellite each.
   `ionosphere` (PPP-RTK only) ends with a sky plot coloured by slant ionosphere
   (`logging.enable_ionosphere_trace`, on in `ppp_rtk_start.json`). One viewer alone:
   ```powershell
   python pyviz\run_report.py logs --only residual_skyplot
   ```

| Symptom | Cause | Fix |
| --- | --- | --- |
| A Windows dialog at start naming a missing `.dll` | A runtime file missing from `bin\` (not seen so far; see "Not tested" below) | The DLL's name is reported to a maintainer. |
| "Windows protected your PC", or an antivirus block | Files from a download or a cloud folder carry the mark of a download | `Get-ChildItem -Recurse \| Unblock-File`, run in the folder, then the run again. |
| An illegal-instruction error at once | The CPU has no AVX2 (step 2 says so first) | An SSE2 bundle. |
| `Internal data root` in `logs\gnss_config.log` names another folder | Step 3 not done, or done in another folder | Step 3 in the folder that holds `bin\`. |
| A folder assembled before 2026-12-07: no ocean tide loading, and no message | Its configs name the grid in a folder of the build machine | `data_download.nc_path` of the three files set to the absolute path of `data\static\nc\EOT20_load.nc` (forward slashes); its exe reads a relative path from the folder the run starts from. |

The contributor's own files and products are placed and configured as on
[own_rinex.md](own_rinex.md), with the bundle's `data\` as the data root. The three shipped configs
are kinematic (`position_q` `1e2`) until that key is edited.

**Not tested: a machine without Visual Studio.** Every trial ran on the build machine with
`PATH` reduced; the DLLs of Visual Studio stay installed there, so a DLL missing from `bin\`
would not show. A first run on a machine without Visual Studio is the remaining check: a
missing DLL stops the exe at start with a Windows dialog naming it.

**Trial, 2026-11-30.** The bundle above was copied to a new folder, the data-root step was done with one
text replacement, and the run was started with `PATH` reduced to `C:\Windows\System32;C:\Windows`
(no Visual Studio, vcpkg or Python on it): exit 0 in 1 min 24 s, the bundle's data root in
the log, and `state_trace.csv` byte-identical to the run of the same config in the build
checkout. The shipped `pyviz\` rendered the report with an existing Python environment; the
`pip install` of the plot step was not exercised (it downloads packages). The trial machine has AVX2;
an SSE2 bundle and a machine without AVX2 were not tried.
