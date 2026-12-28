# Processing own RINEX files with PPP

**Goal:** a position series and its plots from observation files that are not part of the
bundled test data: a contributor's own station, own dates, own antenna.
**Starting point:** either a built checkout ([Setup](01_setup.md), steps 1 to 5) or a
binaries folder ([Binaries hand-over](binaries_handoff.md)). A clone outside
`C:\GnssProcessor` is built with `scripts\wt_build.ps1 -Config x64-Release` run from that
clone (it roots the build tree at its own checkout; `scripts\vs2026_build.ps1` always builds
`C:\GnssProcessor`): 8 min from an empty build tree in the trial, with vcpkg already installed. In a binaries folder, "the
repository root" below means the bundle folder and `build\x64-Release\gnss_processor.exe`
means `bin\gnss_processor.exe`.

Every command and number on this page was checked in the trial of 2026-11-30
([trial record](handoff_trial_2026-11-30.md)): a fresh clone, a Release build, and 24 h PPP
runs on NYA200NOR (Ny-Alesund, 78.9° N, 2024 day 129) and on ADEL (an Oregon network station
whose file has a short RINEX 2 style name, 2026 day 308). Items the trial did not exercise
are marked as such.

The page covers single-receiver PPP in post-processing. High-latitude and multipath data
have their own page: [High latitude and multipath](high_latitude_multipath.md).

---

## What a run reads

`PathResolver` (`include/products/PathResolver.hpp`) finds every input from the date of the
observation file under one data root (`data\` of the repository by default):

| Input | Folder | File in the trial (2024 day 129) | Needed for |
| --- | --- | --- | --- |
| Observation RINEX (2 or 3) | `data\<YYYY-DOY>\obs\<station>\` or any path named in the config | `NYA200NOR_R_20241290000_01D_30S_MO.rnx` | everything |
| Broadcast navigation | `data\<YYYY-DOY>\products\` (a `*_MN.*` file is preferred) | `BRDC00IGS_R_20241290000_01D_MN.rnx` | first position, satellite health |
| Precise orbits (SP3) | `products\` of the day **and of the day before and after** | `COD0MGXFIN_2024{128,129,130}0000_01D_05M_ORB.SP3` | satellite positions |
| Precise clocks (CLK) | same three days | `COD0MGXFIN_2024{128,129,130}0000_01D_30S_CLK.CLK` | satellite clocks |
| Signal biases (OSB, `.BIA`) | `products\` of the day | `COD0MGXFIN_20241290000_01D_01D_OSB.BIA` | code and phase biases |
| Earth rotation (ERP) | `products\` of the day | `COD0MGXFIN_20241290000_01D_12H_ERP.ERP` | frame rotation |
| Antenna calibrations | `data\static\atx\` | `igs20.atx` | satellite and receiver antenna offsets and patterns |
| Ocean tide loading grid | `data\static\nc\`, named by `data_download.nc_path` (under the data root when relative) | `EOT20_load.nc` | `model_corrections.enable_ocean_tide_loading` |

The products of a date are named by analysis centre, campaign and type: `COD0MGXFIN` is
the CODE multi-GNSS final product (2024 day 129 in the trial), `COD0OPSRAP` the CODE rapid
product (2026 day 308 in the trial). Both worked unchanged with `config\ppp_internal.json`.
The neighbour days' SP3 and CLK keep the orbit interpolation sound at the day boundaries.

## Getting products for a date

The repository stores no GNSS data. `scripts\bootstrap_internal_data.py` downloads the
products of a fixed list of dates (`FIXTURE_DATES` near the top of the script: 2024 day 129
and 2023 day 321) plus `igs20.atx`, `EOT20_load.nc` and `gpt3_5.grd`. Products for other
dates come from the same archive, NASA CDDIS, which requires a free NASA Earthdata login
written to `%USERPROFILE%\_netrc` ([Setup, step 6](01_setup.md#step-6-download-the-test-data)).
Two routes exist in the code:

- a `(year, doy)` entry added to `FIXTURE_DATES`, then the bootstrap re-run (existing files
  are skipped); `PRODUCT_TYPE` in the same script selects `MGXFIN`, `OPSRAP` or `OPSULT`;
- `"data_source": "production"` in the config, which downloads missing products at run
  start into `data_download.data_root` ([data files](data_files.md)).

> Neither route was exercised in the 2026-11-30 trial: it used products already on disk,
> copied into the same folders the bootstrap writes. Downloads wait for an Earthdata account.

A third route needs no account: `scripts\fetch_products.py <year> <doy> --root <data root>`
fetches the same CODE products from the University of Bern's server, with the ionosphere map
and the broadcast navigation file, for the day and its neighbours
([file_tools.md](file_tools.md#fetching-the-products-of-a-day); exercised on 2026-12-01 for
2024 day 094).

## Procedure

1. **Note the date of the file** as year and day of year (`YYYY-DOY`). The RINEX header
   line `TIME OF FIRST OBS` gives it.
2. **Place the products** of that date in `data\<YYYY-DOY>\products\`, and the SP3 and CLK
   of the day before and the day after in their own `data\<YYYY-DOY>\products\` folders.
3. **Place the observation file** in `data\<YYYY-DOY>\obs\<station>\` (a lower-case station
   folder, for example `data\2024-129\obs\nya200nor\`). The file must be plain RINEX:
   - a `.gz` file is decompressed first (standard-library Python, checked byte for byte in
     the trial):
     ```powershell
     python -c "import gzip,shutil,sys; shutil.copyfileobj(gzip.open(sys.argv[1]), open(sys.argv[1][:-3],'wb'))" adel3080.26o.gz
     ```
   - a Hatanaka-compressed file (`.crx`, `.YYd`) is converted with the `hatanaka` package of
     `requirements.txt` (not exercised in the trial).
4. **Check the receiver antenna** (see [The antenna](#the-antenna) below): the header line
   `ANT # / TYPE` must name a type found in `data\static\atx\igs20.atx`.
5. **Copy the starting config** and name it after the station:
   ```powershell
   copy config\ppp_internal.json config\nya2.json
   ```
   In the copy, `files.observation_path` is set to the file, relative to the repository root
   (forward slashes):
   ```json
   "observation_path": "data/2024-129/obs/nya200nor/NYA200NOR_R_20241290000_01D_30S_MO.rnx"
   ```
   `ppp_internal.json` pins an absolute `C:/GnssProcessor/...` path, which does not exist in
   a clone elsewhere, so this line is always edited. The date is read from the file name: the
   long name (`..._R_20241290000_...`) and the short name (`adel3080.26o`: day 308 of 2026)
   both worked in the trial. For a file whose name carries no date, `data_download.year` and
   `data_download.doy` give it.

   **Dual-frequency starting config.** `config\ppp_start_dual.json` is `ppp_internal.json`
   with five keys changed, each marked `changed` in the file: `active_systems` GPS and
   Galileo, `frequency_mode` `dual` (GPS L1/L2, Galileo E1/E5a), `channel_mode` `single`,
   `processing.eigen_threads` 1 and `logging.enable_sat_status_trace` (elevation and azimuth
   per satellite, read by the residual sky plot); `estimation.accumulate_phase_windup` is true
   in both files.
   One Eigen thread
   gives output byte-identical to ten at PPP state sizes for about half the CPU (card EPC,
   `ppp_internal.json` on the Nome sample, 94 states: one hour 10.5 against 21.8 s of CPU, the
   whole day 239 against 1,349 s of wall time); the ten threads of `ppp_internal.json` only
   split each matrix product. The two paths of `ppp_start_dual.json` are placeholders for absolute
   paths. It processes only signals the CODE bias file covers. `ppp_internal.json` processes
   every band of four systems and gives each code signal without a satellite code bias in the
   `.BIA` file (on 2024 day 094: GPS C5Q, Galileo C6C and C7Q, all of GLONASS) a satellite
   code-bias state of its own. On the Nome sample (2024 day 094, 30 s, 24 h) the configs compare
   as follows, median 3D offset from the 24 h static solution of `ppp_internal.json`, hours 2
   to 23:

   | Config | Static | Kinematic | Code rows excluded | Filter updates per epoch | Run time, kinematic |
   | --- | --- | --- | --- | --- | --- |
   | `ppp_internal.json` (as shipped, `position_q` 0 for static), engine before commit `556ec4a` | 0.36 cm | 2.09 cm | 71,966 | 26 | 22 to 74 min (10 threads), 238 s (1 thread) |
   | `ppp_internal.json`, engine with commit `556ec4a`, 1 thread | 0.36 cm | 2.09 cm | 0 | 1.01 | 87 s |
   | `ppp_start_dual.json` | 0.29 cm | 1.70 cm | 0 | 1 | 31 s |

   The kinematic up component has an RMS of 2.50 cm with `ppp_internal.json` and 1.68 cm with
   `ppp_start_dual.json`; every run log ends with exit code 0. The excluded rows of the first
   row were a defect, not a property of the signals: each new satellite code-bias state was
   seeded against the previous epoch's receiver clock, so on this receiver (clock drift 2.5 km
   per 30 s) it started kilometres from its value, the post-fit test excluded the row, and an
   excluded row never updated its state. Commit `556ec4a` seeds it against the epoch's own
   clock; the positions do not change, only the work (card EPC,
   `docs/cards/perf/EPC-ENGINE-EPOCH-COST.md`, section of 2026-12-02).

   **A receiver with a drifting clock** (no `RCV CLOCK OFFS APPL` line in the header, and a
   change of hundreds of metres per epoch in `clock_m` of `logs\state_trace.csv`; the Nome
   PolaRx5S drifts 0.28 ppm, 2.5 km per 30 s, and steps back by 1 ms) needs an engine with
   commit `556ec4a` or later when `estimate_sat_biases` is on; a steered clock or one on an
   external frequency standard, as at most IGS stations, is not affected.

   Fractional wind-up (`estimation.accumulate_phase_windup` absent or false) is a trap for any
   run that differences against a pivot satellite (PPP-RTK with between-satellite differences,
   baselines): the modelled wind-up wraps at ±0.5 cycle, so the pivot's phase steps by one whole
   cycle mid-pass, every differenced row takes the step at once, and the filter puts it into the
   height and the troposphere (float PPP-RTK on the Nome sample, hours 21 to 23: 7 to 18 cm, and
   0.6 to 2.4 cm with accumulated wind-up). The program refuses such a run: it stops before it
   reads data and names the setting.

   **Loss-of-lock bits** (`estimation.cycle_slip.lli_slip_mask`, 3 in the four starting configs
   and in the reference configurations). Each phase observation of a RINEX file carries a
   loss-of-lock digit of three bits. Bit 0 (value 1) means lost lock in RINEX 2.11 and 3. Bit 1
   (value 2) is the wavelength factor in RINEX 2.11 and a possible half-cycle ambiguity in RINEX 3.
   Bit 2 (value 4) means an observation under anti-spoofing in RINEX 2.11 and Galileo BOC tracking
   in RINEX 3; in neither version is it a loss of lock. The key says which bits reset the
   satellite's ambiguities: 3, the loader default since 2026-12-05 (key absent), reads bits 0
   and 1; 7 reads all three. A teqc RINEX 2.11 file sets bit 2 on every L2 epoch of a GPS satellite without L2C, so
   under 7 such a satellite is reset at every epoch (P063, 2026 day 316: four satellites with 673
   to 790 resets each in a day). An engine built before 2026-12-05 reads a configuration without
   the key as 7, so a configuration meant for such an engine sets 3 by hand (card LLI-DEFAULT).
6. **Choose static or kinematic** in `filter.process_noise.position_q` (m²/s, the random-walk
   rate of the position):

   | Value | Treatment | Trial, NYA2, hours 2 to 24 |
   | --- | --- | --- |
   | `0.0` | **static**: one position for the whole file (the program classifies anything below 1e-6 as static, `Application::classifyDynamicsMode`) | hourly median 3D offset from the ITRF2020 coordinate 0.8 to 1.5 cm |
   | `1e2` (as shipped in `ppp_internal.json`) | **kinematic**: a new position every epoch | per-epoch scatter (1 σ) E 0.6, N 1.0, U 2.6 cm; 95 % of epochs within E 1.4, N 2.6, U 5.8 cm |

   A monument is processed static; `1e2` is the starting config's setting, so a static
   station processed without this edit is treated as moving.
7. **Run** from the repository root (the output folder `logs\` is created in the folder the
   program starts from, and a relative `observation_path` is read from there too):
   ```powershell
   build\x64-Release\gnss_processor.exe config\nya2.json
   ```
   A 24 h, 30 s file with GPS, Galileo, BeiDou and GLONASS took 1.5 min on the build machine.
   Only the Release exe is used for data ([Setup, step 5](01_setup.md#step-5-build)).
8. **Check the run log** before reading any result:

   | File | Line | Meaning |
   | --- | --- | --- |
   | `logs\gnss_config.log` | `Internal data root: ...` | the data root actually searched |
   | `logs\main_log.log` | `Resolved 10 product files into config` | SP3 and CLK of three days (6), BIA, ERP, ATX, EOT20; fewer means a missing product. The count says that the EOT20 file is there, not that it is read |
   | `logs\main_log.log` | `Ocean tide loading by source: registry 0, BLQ file 0, grid 1 (...)` | the receiver's ocean tide loading comes from the grid; `none 1` is a warning: no grid was found and none is applied |
   | `logs\main_log.log` | `Resolved navigation: ...` | the broadcast navigation file used |
   | `logs\main_log.log` | `Parsed 142080 observations from RINEX file: ...` | the observation file was read |
   | `logs\main_log.log` | `Initialized position from RINEX marker (...)` | the header position seeded the filter |
   | `logs\main_log.log` | `Processing completed in ... ms` | the run reached the last epoch |

9. **Keep the run**: `logs\` is overwritten by the next run, so it is renamed first:
   `move logs logs_nya2_static`.
10. **Plot** with the project's Python environment ([Setup, step 4](01_setup.md#step-4-create-the-python-environment)):
    ```powershell
    python pyviz\run_report.py logs_nya2_static -o nya2_static.html
    ```
    The report (47 s in the trial) opens in a browser. Its "State / position" panel shows
    east, north and up about the median of the second half of the run, with the clock and
    the zenith troposphere.

## The antenna

- **Type.** The receiver antenna is read from the header line `ANT # / TYPE` (columns 21 to
  40: 16 characters of model, 4 of radome) and matched against the `TYPE / SERIAL NO` lines
  of `igs20.atx`. A radome without its own calibration falls back to the same model with
  radome `NONE`. A check before the run:
  ```powershell
  Select-String -Path data\2024-129\obs\nya200nor\*.rnx -Pattern "ANT # / TYPE"
  Select-String -Path data\static\atx\igs20.atx -Pattern "JAVRINGANT_G5T  NONE.*TYPE / SERIAL NO"
  ```
- **No match: a warning at run start.** When the type is absent from `igs20.atx`, also
  after the radome fallback (ADEL's header reads `Unknown`), the run applies no receiver
  phase-centre offset or variation on any signal and says so once, before the first epoch,
  in `logs\main_log.log`:
  ```text
  [warning] Receiver antenna 'Unknown' (RINEX header ANT # / TYPE) has no entry in the antenna
  file ...\data\static\atx\igs20.atx, also after the radome NONE fallback: no receiver
  phase-centre offset or variation is applied on any signal (the height can be off by centimetres).
  ```
  In the trial, writing a type into ADEL's header moved the final position 3.8 cm in height
  and under 0.2 cm horizontally. The correct type comes from the station's site log; the
  header line is edited in a copy of the file, keeping the column layout.
- **A band without its own calibration.** When the type is found but has no entry for one of
  the header's phase bands, that band takes the calibration of the nearest frequency of the
  same system (`model_corrections.enable_atx_frequency_fallback`, on by default), and an info
  line in `main_log.log` lists the bands; NYA2's antenna, for example, has no Galileo E6, E5b
  or E5 entry and uses E5a for them. With no same-system frequency available, and the GPS
  stand-in `model_corrections.enable_receiver_cross_system_atx_fallback` off (the default),
  the band's receiver correction is zero and a warning names the bands (a case the trial did
  not meet).
  `model_corrections.receiver_antenna_type_override` applies to the real-time path only: a
  RINEX header always wins.
- **Height.** The position the filter estimates is the antenna reference point (ARP). The
  header line `ANTENNA: DELTA H/E/N` gives the ARP's offset from the marker, used to relate
  the two (`src/core/app/PppSetup.cpp`). Both trial files carry zero offsets, so the marker
  and ARP coincide there; a non-zero offset was not exercised.

## The outputs

| File (in `logs\`) | Content |
| --- | --- |
| `state_trace.csv` | **The solution**, one row per epoch: `week`, `tow_s` (GPS week and seconds of week), `x_m`, `y_m`, `z_m` (ECEF of the ARP, in the frame of the orbit products), their sigmas and covariances, `tropo_m` (zenith wet delay), `clock_m`, and the inter-system offsets of Galileo, BeiDou and GLONASS against GPS. |
| `measurement_residuals.csv` | One row per satellite, signal and epoch: `innovation_m`, `residual_m` (post-fit), `residual_std_m`, `standardized_residual`, `redundancy`, `w_test`, `mdb_m`. The signal names are pairs such as `C1W_C2W` and `L1C_L2W`: the starting config processes ionosphere-free combinations of two signals (`processing.uncombined_enabled` off). |
| `main_log.log`, `gnss_config.log`, `kalman_filter.log`, `state_manager.log` | The run log, the settings as read, the filter's QC counters, the state families. Other `.log` files stay empty unless their `logging.enable_<name>` is true **and** their level in `logging.levels` is below `warn`. |
| Optional traces | `logging.enable_sat_status_trace` adds `satellite_status_trace.csv` (elevation, azimuth and status of each satellite every epoch), `logging.enable_dop_trace` adds `dop_trace.csv` (satellites used per system, DOPs). Both were switched on in one trial run; neither changes the solution. |

The ECEF series is turned into east, north and up about a reference coordinate (the report
uses the run's own median). For a station with a published ITRF2020 coordinate and velocity
(IGS stations), the coordinate is propagated to the date before the comparison; NYA2's
comparison in the trial record was made that way. `tropo_m` is the zenith wet delay: the
hydrostatic part is modelled, not estimated.

## Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `Internal data root does not exist` | The data root is relative and the exe was built elsewhere (binaries), or `data\` is empty | An absolute `files.internal_data_root` ([binaries](binaries_handoff.md#two-properties-of-the-exe-that-shape-the-folder)) |
| `Resolved` count below 10 | A product or a neighbour day is missing | Step 2 |
| `Ocean tide loading by source: ... none 1` | No file where `data_download.nc_path` points: a relative path is read under the data root | `EOT20_load.nc` placed in `static\nc\` of the data root |
| `Internal mode: no observation RINEX under ...` | `observation_path` empty and the automatic search of `obs\<station>\` found no file | `observation_path` set to the file (step 5) |
| Height off by centimetres, horizontal fine; `main_log.log` warns about the receiver antenna | Receiver antenna type not in `igs20.atx` | [The antenna](#the-antenna) |
| Position wanders by centimetres every epoch on a fixed station | `position_q` left at `1e2` (kinematic) | Step 6 |
| `kalman_filter.log` repeats "Outlier flagged" for code rows (pairs such as `C1W_C5Q`, `C1C_C6C`, `C1C_C2C`) at every epoch; the run-end table counts tens of thousands of `code rows excluded`; the run takes tens of minutes | An engine older than commit `556ec4a`, `estimate_sat_biases` on and a receiver clock that drifts between epochs: the satellite code-bias state of each signal without a bias in the `.BIA` file was seeded against the previous epoch's clock, the post-fit test excluded its row, and each excluded row costs a filter update of its own (step 5) | An engine with commit `556ec4a` (in this tree since `int/2026-12-01`), or `config\ppp_start_dual.json` (step 5), which processes only covered signals |
| `main_log.log` says "Configuration refused: estimation.accumulate_phase_windup is false", or (older versions, and runs without a reference satellite) `gnss_config.log` warns "Phase wind-up runs in FRACTIONAL (wrapping) mode"; float PPP-RTK positions jump by centimetres late in a satellite pass, after a "PIVOT SLIP" line or none | Fractional wind-up wraps at ±0.5 cycle, so the modelled phase steps by one whole cycle mid-pass. On a pivot satellite the step reaches every single-difference row at once and the stiff ambiguities pass it to the height and the troposphere (Nome, 2024 day 094: hours 21 to 23 at 7 to 18 cm) | `estimation.accumulate_phase_windup` true (Nome hours 21 to 23: 0.6 to 2.4 cm) |
| `kalman_filter.log` starts in the middle of the day | The per-module logs rotate at 5 MB with three backups, so a long multi-system run loses its first hours; `main_log.log`, the console output and the CSV traces are complete | Read `main_log.log` and the CSV traces for the early hours |
