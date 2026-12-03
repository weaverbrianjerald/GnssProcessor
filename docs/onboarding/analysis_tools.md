# Analysis tools for single-receiver runs

This page lists the existing tools that read a RINEX file or the output of a PPP or PPP-RTK
user run, what question each answers and the command that starts it. How a run is configured
and started is on [own_rinex.md](own_rinex.md); the settings that bear on multipath are on
[high_latitude_multipath.md](high_latitude_multipath.md); the study plan for the Nome station
is on [multipath_study_plan.md](multipath_study_plan.md).

Every tool is Python and needs the packages of `pyviz\requirements.txt`
([Setup, step 4](01_setup.md#step-4-create-the-python-environment)). The commands below were
run on 2026-12-01 with Python 3.14, numpy 2.4.6 and pandas 3.0.5, from the folder named in each
example. In a binaries folder ([binaries_handoff.md](binaries_handoff.md)) the two scripts are
in `tools\` instead of `scripts\`.

| Question | Tool | Reads | Needs a run |
| --- | --- | --- | --- |
| How large is the code multipath of each signal, by elevation and direction? | `scripts\rinex_multipath.py` | RINEX 3 observation and navigation files | No |
| What did one run produce (position, residuals, satellites, slips)? | `pyviz\run_report.py` | a `logs\` folder | Yes |
| How do residuals grow towards the horizon? | the residual-by-elevation recipe | `measurement_residuals.csv`, `satellite_status_trace.csv` | Yes |
| Did a setting change the position or the convergence? | `scripts\compare_ppp_runs.py` | two `logs\` folders | Two runs |
| How does a PPP-RTK user run compare with another? | `pyviz\run_compare.py --only cl` | two user `logs\` folders | Two runs |
| What happens while a run is going? | `pyviz\live_view.py` | a `logs\` folder being written | A run in progress |

## Before any run: code multipath from the RINEX file

`scripts\rinex_multipath.py` forms, for every code observable of every satellite, the
code-minus-carrier multipath combination with two carrier phases of the same satellite:

MP_b = P_b − L_b − 2 / (g − 1) × (L_b − L_p), with g = (f_b / f_p)²

where P_b is the code in metres, L_b the phase of the same band and L_p the phase of a partner
band (in metres). Geometry, clocks, troposphere and first-order ionosphere cancel; the code
multipath and noise of P_b remain, plus a constant for each continuous phase arc, which the
script removes by subtracting the arc mean. A multipath that stays the same over a whole arc is
therefore not seen. An arc ends at a data gap, a loss-of-lock flag or a jump of the
geometry-free phase above 0.15 m between epochs; single-epoch outliers (more than 6 robust
sigmas, at least 1 m, from the arc median) are removed and counted.

```powershell
cd D:\gnss_study\nome\analysis
python C:\GnssProcessor\scripts\rinex_multipath.py ..\rinex\NOME0940.24O --nav ..\rinex\NOME0940.24P --csv nome_mp_2024094.csv --plot nome_mp_2024094.png
```

It prints two tables (the Nome output is quoted on
[multipath_study_plan.md](multipath_study_plan.md)):

- RMS multipath in metres by signal (`G C1C`, `E C5Q`, ...) and 10° elevation bin, with the
  number of values and the median C/N0 of the signal;
- RMS multipath of the satellites below 30° by 30° azimuth sector, which shows a reflector in
  one direction, such as a sea surface or a building.

`--csv` writes one row per satellite, signal and epoch (time, elevation, azimuth, multipath,
C/N0, arc number) for further analysis; `--plot` draws RMS multipath against elevation, one
panel per constellation. Further options: `--systems G,E`, `--hours 0 6`, `--low-deg`,
`--gf-jump-m`, `--min-arc`, `--outlier-k`, `--outlier-floor-m` (`--help` lists them).

Elevation and azimuth come from the broadcast ephemeris of the navigation file for GPS,
Galileo, BeiDou (geostationary satellites included) and QZSS. On NYA200NOR (2024 day 129,
hours 0 to 2) they agree with the processor's `satellite_status_trace.csv` within 0.001° in
elevation and 0.002° in azimuth for 6,820 satellite-epochs of GPS, Galileo and BeiDou. GLONASS
satellites get no elevation and appear in the overall column only.

Limits: RINEX 3 only (a RINEX 2 file is refused); a 30 s file shows multipath slower than about
a minute and averages faster multipath into noise.

## One run: the HTML report

```powershell
python pyviz\run_report.py logs_nome_static -o nome_static.html
```

The report draws every viewer whose trace file the run wrote and skips the others. For a PPP run
the panels that matter for multipath are `state` (position and its sigma), `measurement_residuals`
and `residual_strip` (post-fit residuals per satellite and signal), `satellite_status` and
`satellite_strip` (elevation and status per satellite; needs `logging.enable_sat_status_trace`),
`dops` and `mwwl_trace` (the Melbourne-Wübbena slip detector). `--only state dops` draws a subset;
`--ref-ecef X Y Z` adds the position error against a known coordinate (`rt_scorecard`); `--open`
opens the page. On a PPP-RTK user run the same command draws `network_closed_loop` (the user's
3D and ENU error and its integer fixing); checked on `runs_irm\_rap_arm_129_anmg\logs`.

## Residuals by elevation

The recipe and the NYA2 table are on
[high_latitude_multipath.md](high_latitude_multipath.md#residuals-by-elevation). With the
starting config each residual row is an ionosphere-free pair (`C1W_C2W`), which mixes two
signals; a per-signal reading needs uncombined processing (`processing.uncombined_enabled`,
not exercised in the trial) or `rinex_multipath.py`.

## Two runs side by side

`scripts\compare_ppp_runs.py` reads `state_trace.csv` of two runs and prints, for each, the
East, North, Up and 3D RMS about a common reference, the convergence time below a threshold
and the mean formal sigma. The two NYA2 runs of the trial (static and kinematic):

```powershell
cd D:\GnssProcessorSupport\handoff_trial\out
python C:\GnssProcessor\scripts\compare_ppp_runs.py logs_nya2_static logs_trial_nya2_kin --label-a static --label-b kinematic --skip-hours 1
```

```
run            epochs   conv<10cm [h]   E [cm]   N [cm]   U [cm]  3D [cm]  sigma3D [cm]
static           2880            0.24     0.28     0.16     0.67     0.74          0.08
kinematic        2880            0.23     0.62     1.12     2.62     2.92          0.98
```

Without `--ref X Y Z` the reference is the median of run A over its last 6 h, so the numbers
measure precision and convergence, not accuracy; the script says so in its first line. A known
coordinate (from a SINEX solution, or a 24 h static run of the same station) goes in `--ref`.
`--skip-hours` leaves the convergence hours out of the RMS; `--threshold-cm` sets the
convergence threshold (default 10 cm).

## PPP-RTK user runs

A PPP-RTK user run (the user replay of [multipath_study_plan.md](multipath_study_plan.md#question-1-multipath-in-ppp-and-ppp-rtk))
writes, in its `logs\` folder:

| File | One row per | Columns of interest |
| --- | --- | --- |
| `closed_loop_trace.csv` | epoch | `pos_err_3d_m`, `east_m`, `north_m`, `up_m` (error against the configured coordinate), `num_fixed`, `ratio`, `ar_success`, `sig_3d_m` |
| `closed_loop_sat_trace.csv` | satellite, signal and epoch | `elev_deg`, `res_code_m`, `res_phase_m` (post-fit code and phase residual), `innov_code_m`, `iono_m` |
| `consumer_replay_hourly.csv` | hour | `err3d_median_m`, `err3d_p95_m`, `up_min_m`, `up_max_m` |

`closed_loop_sat_trace.csv` gives per-signal residuals by elevation for the PPP-RTK user, the
counterpart of the PPP recipe above. Two user runs are compared with:

```powershell
python pyviz\run_compare.py runA\logs runB\logs --label-a base --label-b mask15 --only cl -o ab.html
```

checked on two runs of the user ANMG00MYS (`runs_irm\_rap_nbf_129_anmg`, `_rap_arm_129_anmg`).

## While a run is going

`pyviz\live_view.py logs` serves a page at `http://127.0.0.1:8765` that redraws as the run writes
its trace files (`--only state dops` for a subset). It was not exercised in the trial.

## Where the numbers come from

The trace files a run writes, and the switch that turns each on, are listed under "The outputs" on
[own_rinex.md](own_rinex.md). The run-end counters (slips, screened rows) are at the end of
`logs\main_log.log` and `logs\cycle_slip_manager.log`.
