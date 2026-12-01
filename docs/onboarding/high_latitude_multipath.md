# High latitude and multipath: what the PPP path offers

This page lists the settings of the single-receiver PPP path that bear on high-latitude
stations and strong multipath, what each one does, and where its effect shows in the output.
It recommends no value: the trial of 2026-11-30 ([trial record](handoff_trial_2026-11-30.md))
ran the shipped settings of `config\ppp_internal.json` and varied only
`filter.process_noise.position_q` (static and kinematic). A value chosen for a contributor's
data is chosen by comparing runs of that data. The procedure for a run is on
[own_rinex.md](own_rinex.md).

## What the trial showed at 78.9° N

NYA200NOR, 2024 day 129, 24 h at 30 s, GPS, Galileo, BeiDou and GLONASS, static, the shipped
settings otherwise (`satellite_status_trace.csv`, `dop_trace.csv` and the slip counters
switched on):

| Quantity | Value |
| --- | --- |
| Highest elevation reached, by system | GPS 60.7°, Galileo 62.6°, BeiDou 60.6°, GLONASS 72.7° |
| Share of used satellite-epochs below 20° / below 30° | 20 % / 42 % |
| Satellites used per epoch (min / median / max) | 30 / 37 / 42 |
| Satellite-epoch status | 105,347 used (`Clean`), 15,975 `BelowMask`, 10,951 `NoModel`, 6,297 `NoProduct`, 196 `Slip` |
| Melbourne-Wübbena slip detections, full satellite resets | 173, 108 |
| Hourly median 3D offset from the ITRF2020 coordinate, hours 2 to 24 | 0.8 to 1.5 cm |

At this latitude no satellite passes overhead, and a large share of the data sits at low
elevation, where multipath, troposphere mapping and antenna-pattern errors are largest. The
elevation mask and the weighting with elevation therefore act on a larger share of the data
than at mid-latitude.

## What exists for multipath in the PPP path

The PPP path has **no multipath estimate and no multipath indicator** of its own: it forms
no MP1 / MP2 code-minus-phase combination, keeps no sidereal multipath map and writes no
multipath column. Multipath reaches the output only through the instruments below.

| Instrument | What it is | Where it shows |
| --- | --- | --- |
| Post-fit residuals | `residual_m` per satellite, signal and epoch; with the shipped settings the signals are ionosphere-free pairs (`C1W_C2W`, `L1C_L2W`, ...), which amplify single-signal code noise | `logs\measurement_residuals.csv`; the report's residual panels |
| Standardized residuals | the residual divided by its predicted sigma | the same file, `standardized_residual` (`redundancy`, `w_test`, `mdb_m` are empty with the shipped settings) |
| Elevation and status per satellite | elevation, azimuth, `Clean` / `BelowMask` / `Slip` / `NoModel` / `NoProduct` | `logs\satellite_status_trace.csv` (`logging.enable_sat_status_trace`) |
| Post-fit screen counters | phase rows reset, code rows excluded, data-snooping rejections, Huber targets | "KF QC event counters" at the end of `logs\main_log.log` |
| Slip counters | detections, resets, repairs at run end | `logs\cycle_slip_manager.log` (`logging.enable_cycle_slip_manager` true and `logging.levels.cycle_slip_manager` `"info"`) |

The **block-Baarda test of estimable code errors** (`network.block_baarda_estimable`), the one check in the project
that reports code multipath per station, is an instrument of the multi-station network processing and does not
run in PPP.

### Residuals by elevation

Code residuals grouped by elevation are the first look at code multipath. With
`logging.enable_sat_status_trace` true, the two traces join on epoch and satellite (Python with
the project's environment, run where the `logs\` folder is):

```python
import pandas as pd
r = pd.read_csv("logs/measurement_residuals.csv")
s = pd.read_csv("logs/satellite_status_trace.csv")
m = r.merge(s[["week", "tow_s", "satellite", "elevation_deg"]], on=["week", "tow_s", "satellite"])
m["kind"] = m["signal"].str[0].map({"C": "code", "L": "phase"})
m["elev_bin"] = (m["elevation_deg"] // 10 * 10).astype(int)
t = m.groupby(["kind", "elev_bin"])["residual_m"].agg(lambda x: x.abs().median()).unstack(0)
print((t * 1000).round(1))
```

NYA2 in the trial, median |post-fit residual| in mm by 10° elevation bin:

| Elevation | 10 to 20° | 20 to 30° | 30 to 40° | 40 to 50° | 50 to 60° | 60 to 70° | 70° and above |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Code (ionosphere-free pair) | 694.9 | 308.7 | 206.8 | 168.6 | 167.2 | 178.9 | 183.0 |
| Phase (ionosphere-free pair) | 8.7 | 5.6 | 4.2 | 3.5 | 2.8 | 2.8 | 2.4 |

A station with stronger multipath than NYA2 shows larger code values, and a
direction-dependent one shows them concentrated at some azimuths (`azimuth_deg` of the same
trace).

## The settings

Every key below is read by `src/core/config/GnssConfigLoad.cpp`; the run prints the values
it used in `logs\gnss_config.log`. "Shipped" is the value in `config\ppp_internal.json` or,
when the file does not set the key, the loader default.

| Key | Shipped | What it does |
| --- | --- | --- |
| `processing.elevation_mask_deg` | 10.0 | Satellites below it are not used (`BelowMask` in the status trace). |
| `filter.stochastic_model` | `"elevation"` | Weighting of every row: `constant`, `elevation`, `snr` (carrier-to-noise based) or `satellite_block` (per satellite generation, with elevation). |
| `filter.measurement_noise.code_std_m`, `phase_std_m` | 0.300 m, 0.002 m | Zenith sigma of one code and one phase observation. |
| `filter.code_elevation_power`, `filter.phase_elevation_power` | 1.0, 1.0 | Elevation weighting: the variance is the zenith variance divided by sin(elevation) to the power 2 × p. A larger p lowers the weight of low satellites further. |
| `filter.snr_model_params` (`code_a`, `code_b`, `phase_a`, `phase_b`, `snr_floor_dbhz`, `snr_ceil_dbhz`) | 0.30, 50.0, 0.001, 0.5, 20, 55 | The `snr` model: variance a² + b²·10^(-C/N0 / 10), with C/N0 clipped to the floor and ceiling. |
| `processing.rinex_types` | `"CL"` (code and phase) | Observation types kept. The `snr` model needs `S` in this string (`"CLS"`); without it the run warns at load and falls back to default variances. |
| `estimation.cycle_slip.mw` | true | Melbourne-Wübbena detector. Its combination contains code, so code multipath enters its noise. |
| `estimation.cycle_slip.mw_sigma_multiplier` | 8.0 | The MW detector's threshold in robust sigmas. |
| `estimation.cycle_slip.graphic`, `.gf`, `.turbo_edit` | false | Further detectors (GRAPHIC code-plus-phase, geometry-free phase, the MW and GF joint mode), off as shipped. |
| `processing.active_systems` | GPS, Galileo, BeiDou, GLONASS | Systems used. |
| `processing.frequency_mode`, `processing.channel_mode` | `"all"`, `"all"` | Which frequencies and tracking channels are formed into rows. |
| `processing.uncombined_enabled` | false | Uncombined processing with slant ionosphere states instead of ionosphere-free pairs. |
| `processing.exclude_eclipsing_satellites` | true | Satellites in Earth's shadow are left out. |

None of these was varied in the trial. A setting under study is changed alone in a copy of
the config, both runs are kept (`move logs logs_<name>`), and the comparison uses the same
data, the same build and the hours after convergence: the first hour of a run is convergence
(NYA2: 4.6 cm in hour 1, 1.5 cm in hour 2).
