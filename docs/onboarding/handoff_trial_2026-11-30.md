# Trial record: own RINEX files and the binaries hand-over, 2026-11-30

The acceptance trial of [own_rinex.md](own_rinex.md),
[high_latitude_multipath.md](high_latitude_multipath.md) and
[binaries_handoff.md](binaries_handoff.md), run before a hand-over of the project to a new
contributor who processes their own high-latitude, strong-multipath RINEX files. The pages
state only what this trial confirmed or what the code shows; untried items are marked on
them.

## Gaps found before the pages were written

A walk through the onboarding pages, as a newcomer with their own observation files, found
these points where the text stopped (state of `main` at `98a05f7`):

1. `config\ppp_internal.json` pins an absolute `C:/GnssProcessor/...` observation path; no
   page says where a contributor's file goes or how its date is found (`PathResolver`: the
   file name, then `data_download.year` / `doy`).
2. No page lists the products one date needs (SP3 and CLK of three days, BIA, ERP,
   navigation) or says that the bootstrap fetches fixed dates only.
3. The starting config is kinematic (`position_q` `1e2`); static processing is not
   described on the onboarding path.
4. The receiver antenna (header `ANT # / TYPE`, `igs20.atx`, the radome fallback, the ARP)
   is not described; a type missing from `igs20.atx` is skipped without a warning.
5. The elevation mask, the weighting models and the noise settings appear only as key names.
6. The outputs are listed (code tour) but not their columns, frames or the ionosphere-free
   pair naming of the residuals.
7. Nothing states what the PPP path reports about code multipath (no estimate or indicator;
   the block-Baarda test (`network.block_baarda_estimable`) runs only in the multi-station network).
8. A binaries route is not described: the baked source folder behind a relative data root,
   the runtime DLLs, AVX2.
9. A clone outside `C:\GnssProcessor` needs `scripts\wt_build.ps1`; setup names only
   `vs2026_build.ps1`.

## Setup of the trial

| Item | Value |
| --- | --- |
| Clone | `git clone` of branch `docs/student-handoff-2026-11-30` (at `98a05f7`) into `D:\GnssProcessorSupport\handoff_trial\GnssProcessor` |
| Build | `scripts\wt_build.ps1 -Config x64-Release -Target gnss_processor`: exit 0, 485 s, empty build tree; vcpkg and Visual Studio were already installed on the machine (setup steps 1 and 3 not re-run) |
| Data | No download: the files `scripts\bootstrap_internal_data.py` writes for 2024 day 129 (SP3 and CLK of days 128 to 130; BIA, ERP, navigation of day 129; `igs20.atx`, `EOT20_load.nc`, `gpt3_5.grd`) copied from the main tree's `data\`; for 2026 day 308, CODE rapid products of days 307 to 309 already on disk |
| Own files | `NYA200NOR_R_20241290000_01D_30S_MO.rnx` (Ny-Alesund, 78.93° N, IGS long name, RINEX 3.05, antenna `JAVRINGANT_G5T NONE`); `adel3080.26o.gz` from the Oregon network archive (short name, RINEX 3.05 content, gzip, antenna `Unknown`), decompressed with the standard-library line on own_rinex.md (byte-identical to a `zcat`) |
| Configs | copies of `config\ppp_internal.json` with `observation_path` set (relative), and `position_q` `0.0` for the static runs; nothing else changed |
| Plots | `pyviz\run_report.py` with the main tree's Python environment (the `pip install` of setup step 4 was not re-run) |

## Runs

All runs exit 0, 24 h at 30 s (2,880 epochs), GPS, Galileo, BeiDou and GLONASS, the same exe
(sha256 prefix `0a3a03b9fd2e7dcc`, AVX2).

| Run | Time | Result |
| --- | --- | --- |
| NYA2 static | 94 s | Against ITRF2020 (IGS SINEX solution 4 of NYA2, propagated to 2024.35; marker and ARP coincide): hourly median 3D offset 4.6 cm in hour 1, 0.8 to 1.5 cm in hours 2 to 24; last epoch E -0.4, N -0.5, U 0.7 cm |
| NYA2 kinematic (as shipped) | 86 s | Hours 2 to 24 against the same coordinate: median E -0.5, N -0.4, U 1.0 cm; 1 σ E 0.6, N 1.0, U 2.6 cm; 95 % E 1.4, N 2.6, U 5.8 cm |
| NYA2 static, traces on | 84 s | `state_trace.csv` and `measurement_residuals.csv` byte-identical to the NYA2 static run; the figures of high_latitude_multipath.md |
| ADEL static | 88 s | No reference coordinate; against its own last epoch, hourly median 3D 4.2 cm in hour 1, at most 0.9 cm from hour 2 |
| ADEL static, `ANT # / TYPE` set to `SEPPOLANT_X_MF NONE` | not timed | Last epoch moved E -0.1, N 0.1, U -3.8 cm against the run with `Unknown`; neither run logged anything about the antenna (the type used is a demonstration, not ADEL's antenna) |
| Report | 47 s | `run_report.py`: 3 viewers ran (state, residuals, satellite signals), 10 figures |

## Binaries folder

`scripts\make_handoff_bundle.ps1 -SampleDate 2024-129 -SampleStation nya200nor` in the trial
clone wrote `D:\GnssProcessorSupport\handoff\gnss_processor_2026-11-30` (534 MiB). The
folder was copied to `D:\GnssProcessorSupport\handoff_trial\empty_dir\gp`; `check_cpu.ps1`
printed `AVX2 supported: True`; `files.internal_data_root` was replaced with the new path;
`bin\gnss_processor.exe config\ppp_own_rinex.json` ran with `PATH` set to
`C:\Windows\System32;C:\Windows`: exit 0, 84 s, the new data root in `gnss_config.log`,
`state_trace.csv` byte-identical to the NYA2 kinematic run in the clone. The shipped
`pyviz\` rendered the report. With `"./data"` as the root, the moved folder read the clone's
`data\` (the baked source folder) without a message.

Not tried: `-NoEot20`, an SSE2 bundle, a machine without AVX2, a machine without Visual
Studio installed (only `PATH` was stripped), the Python `pip install`, any download.

## Findings returned to the pages

- The relative `observation_path` is read from the folder the run starts from, the relative
  data root from the baked source folder: two different anchors, both now stated.
- `Resolved 10 product files` is the count of a complete date (6 SP3 and CLK, BIA, ERP, ATX,
  EOT20); `gpt3_5.grd` is not counted.
- A missing receiver antenna is silent (no warning at any default level): stated with a check
  command. A run-start warning in the code is left to a follow-up.
- `redundancy`, `w_test` and `mdb_m` of `measurement_residuals.csv` are empty with the shipped
  settings.

## Addendum, 2026-11-30: the antenna warning

Branch `user/antenna-missing-warning-2026-11-30` (from `c5024ca`) adds the run-start record of
the receiver antenna's calibration to the post-processing PPP path
(`Application::logReceiverAntennaCoverage_`, `src/core/app/PppSetup.cpp`): a warning when the
header type has no entry in the antenna file, a warning per system for phase bands left at
zero, an info line per system for bands that take a neighbouring frequency's calibration. With
an exe of that branch (same compiler, Release), the NYA2 static and ADEL static runs above
gave `state_trace.csv` byte-identical to the runs recorded here (NYA2's
`measurement_residuals.csv` too); ADEL's `main_log.log` carries the warning, NYA2's three info
lines (Galileo L6C, L7Q, L8Q from E05; BeiDou L2I from C01, L6I and L7I from C05; GLONASS L3Q
from R02). own_rinex.md describes the warning.
