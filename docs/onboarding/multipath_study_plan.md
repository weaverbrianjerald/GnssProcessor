# Multipath study: the Nome sample and a plan of runs

This page is the starting point of a study of multipath with the project's PPP and PPP-RTK
processing, built around a station at the coast in Nome, Alaska. The study is made of runs and
their analysis, not of new processing code. It covers the sample file received on 2026-12-01,
what that file shows before any run, what each research question needs (runs, data, tools)
and which parts are possible now. The procedure of a run is on [own_rinex.md](own_rinex.md),
the multipath-related settings on [high_latitude_multipath.md](high_latitude_multipath.md) and
the analysis tools on [analysis_tools.md](analysis_tools.md).

The research questions:

1. The effect of multipath on standard PPP and on PPP-RTK, in post-processing and in a
   replay that runs as in real time.
2. Multipath mitigation.
3. Multipath on specific signals: which signals are affected more or less (for example the
   Galileo E5 AltBOC signal).
4. Further questions the station's position at the sea opens (below).

## The sample file

`nome\rinex\` of the study folder (a folder of one's own choosing, `D:\gnss_study` here) holds `NOME0940.24O` (observations) and
`NOME0940.24P` (broadcast navigation), converted from Septentrio binary data (SBF) by `sbf2rin`.

| Item | Value |
| --- | --- |
| Date, span, interval | 2024-04-03 (2024 day 094), 00:00:00 to 23:59:30 GPS time, 30 s, 2,880 epochs |
| Format | RINEX 3.04, mixed |
| Receiver | Septentrio PolaRx5S, firmware 5.5.0 |
| Antenna | `TWIVP6050_CONE   NONE` (Tallysman VP6050). The antenna file `igs20.atx` holds it, with calibrations of 22 frequencies including Galileo E5a, E5b, E5 (AltBOC) and E6: no antenna warning is expected. |
| Header position | 64.4951° N, 165.4395° W, ellipsoidal height 14.1 m. `ANTENNA: DELTA H/E/N` is zero: the header position is the antenna reference point. |
| Signals | GPS C1C L1C, C1W, C2W L2W, C2L L2L, C5Q L5Q; Galileo C1C L1C, C6C L6C, C5Q L5Q, C7Q L7Q; GLONASS C1C L1C, C2C L2C; BeiDou C2I L2I, C5P L5P, C6I L6I, C7I L7I; C/N0 (`S`) for each |
| Not in the file | Galileo E5 AltBOC (`C8Q`, `L8Q`), GPS L1C (`C1L`), BeiDou B1C (`C1P`), QZSS. Septentrio lists E5 AltBOC among the signals of the PolaRx5 family, so whether the receiver tracked it, and whether the converter dropped it, is a question for the data provider. |

Nome lies on the south coast of the Seward Peninsula, with Norton Sound to the south. Norton
Sound is usually ice-covered in early April; the ice state on 2024-04-03 is still to be
checked (for example in a sea-ice chart). The antenna's height above the water, its distance to
the shore and the objects around it are not known yet.

## First look: code multipath from the file alone

The products of 2024 day 094 were fetched later (see "Products" below); no PPP run of this file
has been made yet. `scripts\rinex_multipath.py` needs only the two files:

```powershell
cd D:\gnss_study\nome\analysis
python C:\GnssProcessor\scripts\rinex_multipath.py ..\rinex\NOME0940.24O --nav ..\rinex\NOME0940.24P --csv nome_mp_2024094.csv --plot nome_mp_2024094.png
```

Its output on 2026-12-01: 114 satellites, 955 arcs, 431,376 values, 3,779 single-epoch
outliers removed (0.9 %); the full tables are in `nome_mp_2024094.txt` of the same folder.
RMS code multipath in metres, by elevation bin, with the median C/N0 of each signal:

| Signal | C/N0 (dB-Hz) | All | 0 to 10° | 10 to 20° | 20 to 30° | 30 to 40° | 50 to 60° | 70 to 80° |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| GPS C1C | 42.9 | 0.293 | 0.524 | 0.364 | 0.216 | 0.163 | 0.102 | 0.081 |
| GPS C1W | 37.4 | 0.296 | 0.533 | 0.365 | 0.216 | 0.164 | 0.103 | 0.083 |
| GPS C2W | 37.4 | 0.440 | 0.646 | 0.580 | 0.389 | 0.296 | 0.203 | 0.154 |
| GPS C2L | 42.5 | 0.340 | 0.558 | 0.462 | 0.253 | 0.183 | 0.124 | 0.111 |
| GPS C5Q | 48.0 | 0.291 | 0.506 | 0.382 | 0.195 | 0.138 | 0.120 | 0.115 |
| Galileo C1C | 41.8 | 0.239 | 0.443 | 0.318 | 0.173 | 0.118 | 0.070 | 0.058 |
| Galileo C5Q | 46.0 | 0.255 | 0.472 | 0.349 | 0.165 | 0.120 | 0.090 | 0.067 |
| Galileo C7Q | 46.6 | 0.295 | 0.529 | 0.403 | 0.217 | 0.153 | 0.096 | 0.066 |
| Galileo C6C | 47.3 | 0.272 | 0.480 | 0.383 | 0.193 | 0.126 | 0.084 | 0.063 |
| BeiDou C2I | 42.6 | 0.474 | 0.706 | 0.572 | 0.339 | 0.233 | 0.171 | 0.070 |
| BeiDou C5P | 46.6 | 0.264 | 0.480 | 0.352 | 0.173 | 0.103 | 0.074 | 0.051 |
| BeiDou C6I | 46.3 | 0.341 | 0.547 | 0.404 | 0.187 | 0.123 | 0.098 | 0.070 |
| BeiDou C7I | 44.1 | 0.421 | 0.568 | 0.504 | 0.243 | 0.189 | 0.240 | n/a |
| GLONASS C1C | 48.0 | 0.422 | | | | | | |
| GLONASS C2C | 46.7 | 0.348 | | | | | | |

What the table shows (one day, one station; to be confirmed on more days):

- Every signal's multipath falls with elevation, by a factor of 4 to 10 from the lowest bin
  to the highest.
- **GPS C2W** (the semi-codeless L2 P(Y) code, C/N0 37.4 dB-Hz) is the largest GPS value in
  every bin. The starting config's GPS signal priority `"WCSLXPYMIQ"` selects the W codes
  first; NYA2's trial residuals were the pair `C1W_C2W`. The choice of GPS pair is therefore
  the first signal experiment: C1C with C2L or C5Q gives lower code multipath in this table.
- **Galileo** signals agree within about 0.05 m in every bin above 20°; E1 (`C1C`) is the
  lowest overall.
- **BeiDou C7I** grows again above 50° elevation (0.24 m at 50 to 60°, 0.32 m at 60 to 70°),
  unlike every other signal. In this file only BeiDou-2 satellites (C01 to C16) transmit C7I
  (B2I). BeiDou-2 satellites are known for an elevation-dependent code variation produced on
  the satellite, not at the station (Wanninger and Beer, 2015, GPS Solutions 19, 639 to 648),
  which a station study separates from the site's own multipath. BeiDou-3 `C5P` is among the
  lowest values of the table.

**Direction.** Satellites between 5° and 15° elevation, RMS code multipath in metres by 45°
azimuth sector (from the `--csv` output), a selection of signals:

| Signal | N 0° | 45° | 90° | 135° | S 180° | 225° | 270° | 315° |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| GPS C1C | 0.431 | 0.481 | 0.440 | 0.399 | 0.369 | 0.492 | 0.525 | 0.540 |
| GPS C5Q | 0.404 | 0.533 | 0.455 | 0.407 | 0.306 | 0.565 | 0.548 | 0.622 |
| Galileo C1C | 0.372 | 0.450 | 0.394 | 0.343 | 0.287 | 0.433 | 0.489 | 0.497 |
| Galileo C5Q | 0.429 | 0.493 | 0.417 | 0.356 | 0.286 | 0.466 | 0.587 | 0.520 |
| BeiDou C5P | 0.405 | 0.507 | 0.406 | 0.359 | 0.301 | 0.531 | 0.518 | 0.550 |

For every signal except BeiDou C6I and C7I, the 180 to 225° sector, towards the sea, has the
lowest code multipath at low elevation, and the sectors from 270° to 360° the highest. The
table holds one 10° elevation band, so that every sector compares satellites at similar
elevations. Two readings are open: the arc-mean removal hides a
slowly varying multipath, and a low antenna over a flat surface (water or ice) gives
reflections with a short extra path, which bias the code little and show instead as
oscillations of C/N0 and in the phase. The west and northwest values point at a reflector on
land; the site description decides.

## Question 1: multipath in PPP and PPP-RTK

**Standard PPP, post-processing.** The procedure of [own_rinex.md](own_rinex.md) applies to the
Nome file unchanged once products are in place: a static run (`filter.process_noise.position_q`
below 1e-6) gives the station coordinate and the convergence; a kinematic run of the same day
(a new position every epoch, as for a moving receiver; `1e2`, as shipped) shows how multipath
enters a position series epoch by epoch. Graded
quantities: the convergence time, the hourly 3D and up error against the static coordinate
(hours 2 to 24), and the residuals by elevation and azimuth (`logging.enable_sat_status_trace`
true). The PPP filter runs forward in time only (`processing.run_smoother` is false by
default), so each epoch's position uses the data up to that epoch, as in real time; the
products of a post-processed run are final products, not the products a real-time user has.

**PPP-RTK.** In this project a PPP-RTK user takes satellite clocks, phase biases and code
biases from a network run of the same day (a global network of about 60 stations) and fixes
its integer ambiguities with them. The network's ionosphere does not reach the user in the
reference configuration. The project replays a network run's stored products into a user,
epoch by epoch and forward in time (positioning from stored corrections), through the same
reader the real-time engine uses (`network.closed_loop.replay_products_path`); each replay
takes minutes. A user replay is a copy
of a network run's config with four keys changed, made with `scripts\rapid_arm.py`:

```powershell
python scripts\rapid_arm.py make --base <network run>\arm.json --tag nome_129 --set network.closed_loop.station.name=NOME00USA --set network.closed_loop.station.rinex_path=<Nome RINEX of the same day> --set "network.closed_loop.station.position_ecef=[X, Y, Z]" --set network.closed_loop.replay_products_path=<network run>\products.txt
python scripts\rapid_arm.py run --tags nome_129
```

The 16 test stations of the reference runs are made this way (for example
`D:\GnssProcessorSupport\runs_irm\_rap_arm_129_anmg\rapid.json`). `position_ecef` is the
station's coordinate for grading (Nome's static PPP coordinate). The station name is an example
in the IGS long-name form. A replay needs a network run covering the hours of the user's file.
**No network run exists for 2024 day 094.** Two routes:

- Nome files of days with network runs on disk: the observed-data reference days 2024 days 129, 130
  and 132, and 2026 day 145 (25 May 2026). The project's evaluation standard since 2026-11-30
  uses 2026 days (the 2024 reference days lie at the geomagnetic storm of 10 and 11 May 2024,
  days 131 and 132), with users that start after the network has converged.
- A network run for 2024 day 094: the observation files of about 60 IGS stations and the
  products of that day (a download), then a network run of several hours.

**Replay as in real time.** Two forms exist. (a) The PPP-RTK user replay above runs epoch by
epoch from a recorded product stream, with every discontinuity of the stream as the live user
saw it. (b) The real-time engine reads a recorded Septentrio SBF file in place of a live stream
(`realtime.input_type` `"file"`, `realtime.input_format` `"sbf"`; example `config\sbf_replay.json`).
The Nome RINEX was converted from SBF, so the SBF files of the data provider can drive the
real-time engine directly; this was not exercised with Nome data.

## Question 2: mitigation

Mitigation in this study is first what the existing settings do, each changed alone in a copy
of one base config and graded against the base run with the tools of
[analysis_tools.md](analysis_tools.md) (`compare_ppp_runs.py`, residuals by elevation):

| Setting | Values to try | What it does to multipath |
| --- | --- | --- |
| `processing.elevation_mask_deg` | 10 (shipped), 15, 20 | Leaves out the lowest data, where the multipath is largest; at 64° N this also removes a large share of the satellites. |
| `filter.code_elevation_power`, `filter.phase_elevation_power` | 1.0 (shipped), 1.5, 2.0 | Lowers the weight of low satellites further. |
| `filter.stochastic_model` `"snr"` with `processing.rinex_types` `"CLS"` | against `"elevation"` | Weights each row by its C/N0, which drops in a multipath fade. |
| `filter.measurement_noise.code_std_m` | 0.300 (shipped), 0.5, 1.0 | Lowers the weight of all code against the phase. |
| `processing.signal_priorities` (GPS) | `"WCSLXPYMIQ"` (shipped) against `"CLSXWPYMIQ"` | Puts C1C and C2L ahead of C1W and C2W, the lower-multipath GPS codes of the table above (the string lists tracking attributes in order of preference; not exercised). |
| `processing.uncombined_enabled` | false (shipped), true | Uncombined processing keeps each signal's own row (its noise is not amplified by the ionosphere-free combination). Not exercised in the trial. |

Every key and its shipped value is on [high_latitude_multipath.md](high_latitude_multipath.md#the-settings).
Methods outside the existing settings (sidereal filtering, a multipath map by azimuth and
elevation built from residuals of earlier days) need new code, and are a later step once the
runs above have measured the size of the effect.

## Question 3: multipath by signal

`scripts\rinex_multipath.py` gives the code multipath of every signal in the file without a run
(the table above). In the processing, a signal's effect on the position is measured by runs that
differ only in the signals used: the signal priorities, `processing.active_systems`, or
uncombined processing with its per-signal residuals. The Galileo E5 AltBOC signal is a band the
code knows (`GalE5`, codes `C8I`, `C8Q`, `C8X`; `E08` in the antenna file); the Nome file does
not hold it, and no run with E5 AltBOC data has been made in this project. Files with E5 AltBOC
tracked are the condition for this part of the question.

## Further questions the site opens

- **Sea level from C/N0.** The reflection from the water makes the C/N0 of a low satellite
  oscillate with a frequency set by the antenna's height above the reflecting surface: GNSS
  interferometric reflectometry estimates that height, and so the sea level, from the `S`
  observables already in the file. Nome has a tide gauge (to be confirmed) against which such a
  series is checked. This needs analysis scripts, not processing code.
- **Ice against open water.** The same station in April (ice) and in August (open water) shows
  whether the reflecting surface changes the multipath and the PPP result.
- **Day-to-day repetition.** GPS geometry repeats after one sidereal day (about 23 h 56 min) and
  Galileo after ten; multipath from fixed objects repeats with it, multipath from the sea moves
  with the tide. The correlation of the multipath series of consecutive days separates the two.
- **Satellite and site effects.** The BeiDou-2 elevation pattern above is a satellite effect;
  separating it from the site's multipath is a check every per-signal comparison needs.

## Data to request

| Item | Why |
| --- | --- |
| Consecutive days (a week) | Day-to-day repetition; more than one day for every table above. |
| Days in different seasons (ice and open water) | The reflecting surface. |
| Days with network runs on disk (2026 day 145; 2024 days 129, 130, 132) | PPP-RTK user replays without a new network run. |
| The SBF files of the same days | The real-time engine's file replay; rates and signals the RINEX conversion may have left out. |
| 1 s data, if logged | Multipath faster than the 30 s interval. |
| Galileo E5 AltBOC tracked and converted | Question 3. |
| A site description: antenna height above the water, distance to the shore, photographs in each direction, mount, nearby buildings | The direction table above. |

## Products

The products of 2024 days 093 to 095 were fetched on 2026-12-01 with
`scripts\fetch_products.py 2024 94` ([file_tools.md](file_tools.md#fetching-the-products-of-a-day)),
which needs no account. The data tree for the Nome runs is
`D:\gnss_study\data` (`SOURCES.txt` there names every file's origin):
`2024-093\products`, `2024-094\products`, `2024-095\products`, the observation file in
`2024-094\obs\nome\` and a copy of the repository's `data\static\`. A run's config points
`files.internal_data_root` at that folder and `files.observation_path` at the Nome file. No run
of the file has been made yet.
