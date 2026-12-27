# UGR2: the gross-row test on the three-band user, and the bed's one residual tail (UGR continued)

**STATUS**

- **id:** UGR2
- **topic:** user-ar
- **status:** open
- **summary:** Card UGR continued (UGR at the size bar). Pre-registered 2026-12-04 at the managing session's order
  after card UGR section 9, before the runs. Reading A: the gross-row test of card UGR section 8
  (`network.closed_loop.gross_row_test`) in measure mode on the 85 starts of the three-band user's row of record, the
  first posture on which the band-fit residual is tested in the field. Reading B, from disk: the cause of the bed's one
  residual tail value (G28 at 05:30:30). Until A is read, the residual statistic is not proposed for acting on a
  three-band posture.
- **dates:** 2026-12-04 (pre-registration of A and B, sections 1 and 2; results of A the same day, section 3; the excursions inside the reference user, section 4; the arming case on round 8's engine, section 5).
- **knobs / posture:** `network.closed_loop.gross_row_test` = act armed 2026-12-04 in the GPS-only lineage only (the
  author's "Yes, arm it"; ledger ARMED; loader default off; merge round 9, section 6). Readings A and B: measure on the
  row of record's configuration, unchanged otherwise.
- **code:** branch `user/gross-test-2026-12-04` at ac5c56e, engine `gnss_processor_ugr1.exe` (sha256[:16]
  2e4b544a978fd444). Tools in `runs_gps/_user/dfg/`: `make_ugr_runs.py l5o | l5m` (the arms), `ugr_ident.py`
  (identity), `ugr_measure.py` (declarations), the residual grader named with the results.
- **run dirs:** `runs_gps/_rap_ugr_l5m_<doy>_<site>` (measure), `runs_gps/_rap_ugr_l5o_<doy>_<site>` (the key absent,
  on ugr1).
- **source:** the managing session (`local_b007c645`), ruling and order of 2026-12-04 after card UGR section 9 ("Until
  A is read, the residual statistic is not proposed for acting on a three-band posture").

**Outcome.** Open. Measure mode on the 85 three-band starts of `agu3_e26l5c` (section 3): outputs identical to the
off arms; the range statistic declares the same six whole-millisecond rows as on the dual-band posture. The band-fit
residual's null fails its pre-registered bar in the field: the body is far inside (0.53 % over the 5 % point), the
tail heavy (1.5e-4 over the 1e-6 point against 1e-4): 27 declarations, 26 at SCRZ and ARHT, low-elevation L2 P(Y)
code errors of 9 to 28 m repeating with the geometry, none whole-millisecond. The residual is not proposed for acting.
Nothing at the 146 wuh2 origins. Reading B: the bed's G28 tail is a fixture noise draw. Section 4 (from disk): in the
two-band reference user the 26 excursions cost no hold (their satellites float, the L2 phase slips with them), its
post-fit screen at 6 sigma removes 8, and its code weight has no signal-strength term (elevation model). Section 5: act on the armed
reference posture (round 8's engine): 80 of 85 starts identical to `agu3_r5j`, the five acting starts as in card UGR
9.4, 145 arht's 9 cm first epoch removed; the 85-start row unchanged. Armed at act in the GPS-only reference files on
2026-12-04 (merge round 9, section 6).

## 1. Reading A: measure mode on the three-band user, pre-registered 2026-12-04 (before the runs)

### 1.1 The row and its control

The L5 user's row of record is **`agu3_e26l5c`**: the closing E26 row of the L5 step, 85 starts (17 held-out receivers,
2026 days 143 to 147), three-band user (GPS L1/L2/L5) with `estimation.cycle_slip.mw_zero_slip_is_outlier`, on the
three-band networks `_rap_e26l5c_n<doy>_6`; engine `gnss_processor_m1203r3.exe` (sha256[:16] 81897a77999c64b1).

The measure arms `ugr_l5m_<doy>_<site>` are copies of `agu3_e26l5c_<doy>_<site>` with only
`network.closed_loop.gross_row_test` = measure and the run paths changed, run on ugr1. The control must be identical
apart from the test's own files (card UGR, run b). ugr1 is built from a later tree than m1203r3, so the control is
decided first:

- Three off arms on ugr1 (`ugr_l5o_146_wuh2`, `ugr_l5o_145_arht`, `ugr_l5o_143_cedu`: the key absent, otherwise the
  row's configuration) are compared with `agu3_e26l5c` by `ugr_ident.py`.
- If all three are identical in every file, `agu3_e26l5c` is the control.
- If any differs, the control is the 85 off arms `ugr_l5o_<doy>_<site>` on ugr1, and the card states the difference.

Identity is read with `ugr_ident.py <measure> <control> --new` on all 85 (the test's trace `gross_row_test.csv` and
its `rt_engine.log` lines set aside). Expected: 85 of 85 identical. A difference is a defect of the measure mode and
stops the reading.

### 1.2 The band-fit residual's null in the field

For every satellite-epoch with three code bands, the residual's statistic (`resid_chi2`, one degree of freedom with
three bands) against the chi-square points of its degrees of freedom: the share over the 5 %, the 1 % and the 1e-6
point, per start and pooled, by band set (`bands_u_m` column, the set of band digits) and by elevation class (10 to
15, 15 to 30, 30 to 60, 60 to 90 degrees). Satellites in a band-set group of fewer than three are not tested and are
counted apart.

Expected values: the stated code sigma is the user's elevation model and the field's code multipath is
time-correlated and larger at low elevation, so the shares are expected at or above nominal at 10 to 15 degrees and
at or below nominal above 30 degrees (the bed's body: 2.9 % and 0.64 % over the 5 % and 1 % points). Pooled share over
the 5 % point expected between 2 and 15 %.

Bar for the residual's null (for a later proposal to act on it; not a failure of this reading): pooled share over the
1e-6 point no more than 1e-4 (100 times nominal), no start with an abstention, and no elevation class with more than
1e-3 over the 1e-6 point. A null outside the bar means the residual statistic is not proposed for acting on a
three-band posture, whatever its declarations.

### 1.3 Every declaration, read by hand

Each declaration (range statistic or residual) is read in the RINEX of its receiver
(`C:/GnssProcessor/data/2026-<doy>/obs/<station>/`) and classed: a whole-millisecond code row (code, and phase if
present, an integer number of milliseconds of light off on one or more bands) or not; for a residual declaration also
the band that carries the misfit and its size.

Expected: the six whole-millisecond L1-only first-epoch rows of card UGR run b (143 badg G13, 143 wuh2 G13, 144 badg
G13 twice, 145 arht G24, 145 wuh2 G13) declared again if they are single-band at those epochs in this posture; residual
declarations few (under one per start on average) and at low elevation; none at an elevation over 30 degrees.

### 1.4 The metre-level case at 146 wuh2

In `agu3_e26l5c_146_wuh2` the position is 2.04 m off at 03:01:00 (the cold start, over 0.5 m from 03:00:00 to
03:06:30) and steps from 0.31 to 1.07 m at 05:13:30 to 05:14:30 (every hold leaves at 05:14:00; 0.5 to 0.98 m to
05:35:00). The managing session's record of the second event: an identification of G09 at 05:13:30 (T 206.42 against
21.11) with three Huber passes on the 4 mm G06 L1C row, followed by an ambiguity release of all holds (the mechanism of
day 143, part 2 of the pivot fix).

Reading: at both origins (03:00:00 to 03:01:30 and 05:13:00 to 05:14:30), every satellite's range statistic and
residual statistic, and whether a declared row or a row at or above half its bar sits there.

Expected: no declaration and no row near the bar at 05:13:30 (the disturbance is centimetric phase, far under a test
for rows of about 100 m); at the cold start, no declaration unless a single-band first epoch is a whole-millisecond row.
The test is not expected to explain the metre-level case.

## 2. Reading B: the cause of the bed's G28 tail at 05:30:30 (from disk), 2026-12-04

The value: in 8 of the 11 bed arms of card UGR run b, G28 at 05:30:30 (21 degrees) is declared by the band-fit residual
at 1.01 times its bar (chi-square 24.26 against 23.93), the three-band fit's L5 misfit -7.1 m against -2.5 to +2.4 m at
the 14 epochs around it.

The simulator draws code noise per band as white Gaussian with sigma = `code_sigma_zen_m` (0.3 m) / sin(max(el, 5
degrees)), 0.839 m per band at 21 degrees, plus Gauss-Markov multipath of 0.020, 0.030 and 0.015 m (L1, L2, L5;
tau 300 s). With the fixture's truth (`runs/simnet60_quiet_col_24h/SZZ000SIM/`: geometry, clocks and `truth_atmo.csv`
slant ionosphere) removed from the observed C1C, C2W and C5Q of G28 at that epoch, the noise realizations are
n2 - n1 = +2.53 m (+2.1 times the sigma of a difference of two bands) and n5 - n1 = -3.49 m (-2.9 times). The two
draws are opposite in sign along the one direction the three-band fit cannot absorb (range and ionosphere take the
other two): the misfit is about -6.6 m, 4.9 times the sigma of that combination. The engine's chi-square of 24.26
corresponds to 4.93 sigma, so the engine's stated code sigma equals the simulator's at that elevation, and no model
term (ionosphere scaling, a code bias, a multipath term) is needed to explain it. A 4.9-sigma value in one direction
has probability about 1e-6 per test; over the 2,963 residual tests of one arm, about 0.3 % of arms would show one.
Cause: a tail draw of the fixture's white code noise, carried into 8 of 11 arms because they share the base RINEX.

## 3. Results of reading A, 2026-12-04 (engine `gnss_processor_ugr1.exe`, sha256[:16] 2e4b544a978fd444)

Runs: the 85 measure arms `ugr_l5m_<doy>_<site>` and the 85 off arms `ugr_l5o_<doy>_<site>`, every run exit 0 (the
measure arms first as single tickets, then, by the managing session's gate rule of 08:00, the rest as five serial
batch tickets of at most 40 runs, at most three in the gate). Graders and outputs in `runs_gps/_user/dfg/`:
`ugr_l5_null.py` (`ugr2_null_out.txt`), `ugr2_rinex.py` and `ugr2_rinex_all.py` (`ugr2_rinex_all_out.txt`),
`ugr_l5_origin.py` (`ugr2_origin_out.txt`), identity lists `ugr2_ident_mo.txt` and `ugr2_ident_or.txt`.

### 3.1 The control and identity

The three off arms of 1.1 differ from `agu3_e26l5c` in `rt_engine.log` only, so by the rule of 1.1 the control is the 85
off arms on ugr1. Over all 85 starts the off arms equal the row of record in every file but `rt_engine.log`; that
file has only added lines (the later tree logs the identification step: "Innovation identification step 1" lines,
the identification rule's code re-seeds and phase-row returns, two end-of-replay lines); every trace and product
file is the same.

Measure against off: **85 of 85 identical** in every file but the test's own (`ugr_ident.py --new`). As expected.

### 3.2 The band-fit residual's null in the field

289,947 satellite-epochs; 183,372 residual tests (one degree of freedom, every one of band set L1/L2/L5, digits 125);
no row with three bands untested; no abstention in any start.

| elevation class | tests | over 5 % point | over 1 % point | over 1e-6 point |
|---|---|---|---|---|
| all | 183,372 | 0.53 % | 0.193 % | 27 (1.5e-4) |
| 10 to 15 | 19,061 | 0.40 % | 0.199 % | 14 (7.3e-4) |
| 15 to 30 | 62,080 | 0.60 % | 0.227 % | 12 (1.9e-4) |
| 30 to 60 | 78,389 | 0.56 % | 0.191 % | 0 |
| 60 to 90 | 23,842 | 0.35 % | 0.105 % | 1 (4.2e-5) |

Per start: UTQI is the one receiver near nominal (3.9 to 5.0 % over the 5 % point, 1.3 to 2.0 % over the 1 % point on
its five days); SCRZ 2.2 to 3.2 % (and 2 to 4 values over the 1e-6 point each day); WUH2 0.4 to 1.1 %; 50 of the 85
starts have no value over the 5 % point.

Against the pre-registered expectations and bar:
- The body is far inside the null: 0.53 % pooled over the 5 % point against an expected 2 to 15 %, and the low
  elevations are not above nominal (0.40 % at 10 to 15 degrees). The user's stated code sigma is wide for 16 of the 17
  receivers. Expectation not met.
- The tail is heavy: 27 values over the 1e-6 point (1.5e-4 pooled, 150 times nominal), against a bar of 1e-4.
  No class over 1e-3 and no abstention, but the pooled share is **outside the bar**: by 1.2 the residual statistic is
  not proposed for acting on a three-band posture.

### 3.3 Every declaration, read in the RINEX

33 declarations, 0 abstentions.

**Range statistic, 6:** the six rows of card UGR run b, the same satellites, epochs and offsets (143 badg G13 +1 ms,
143 wuh2 G13 -3 ms, 144 badg G13 +1 ms twice, 145 arht G24 -80 ms, 145 wuh2 G13 -2 ms), single-band first epochs.
Whole-millisecond rows (read in card UGR 9.2). As expected.

**Band-fit residual, 27**, none a whole-millisecond row. The code differences at the epoch against their median over
plus and minus 5 minutes (`ugr2_rinex_all.py`), ratio = residual statistic over its bar:

| start | sat | epoch | elev | ratio | C2W-C1C step m | C5-C1C step m | S2W dB-Hz (median) | opens an arc |
|---|---|---|---|---|---|---|---|---|
| 143 arht | G08 | 05:46:00 | 11.2 | 5.50 | +17.0 | -7.9 | 30.2 (33.5) | no |
| 143 arht | G08 | 05:46:30 | 11.0 | 2.45 | +19.2 | +4.5 | 32.0 (32.8) | no |
| 143 scrz | G26 | 04:55:30 | 18.4 | 1.02 | -9.9 | -2.8 | 31.2 (32.3) | yes |
| 143 scrz | G01 | 05:47:00 | 13.7 | 1.21 | +12.3 | +2.6 | 29.9 (31.0) | no |
| 144 arht | G08 | 05:41:30 | 11.3 | 2.61 | -6.1 | +13.4 | 31.2 (33.8) | no |
| 144 arht | G08 | 05:42:00 | 11.1 | 3.94 | +1.2 | -22.4 | 26.0 (33.8) | no |
| 144 arht | G08 | 05:42:30 | 10.9 | 2.36 | +10.6 | -6.3 | 38.5 (33.2) | no |
| 144 scrz | G01 | 05:33:30 | 11.8 | 1.19 | +9.6 | -1.6 | 28.8 (31.1) | no |
| 144 scrz | G01 | 05:57:00 | 16.9 | 1.25 | -3.5 | -3.5 | 32.1 (27.8) | no |
| 144 scrz | G01 | 05:58:00 | 17.2 | 2.23 | +19.1 | +0.8 | 27.8 (29.8) | no |
| 144 scrz | G01 | 05:59:00 | 17.4 | 3.00 | -14.4 | -3.9 | 23.5 (30.4) | no |
| 145 arht | G08 | 05:38:30 | 10.9 | 5.21 | +18.6 | -6.7 | 30.2 (33.8) | no |
| 145 scrz | G08 | 03:56:30 | 20.1 | 1.50 | -11.1 | -3.9 | 31.6 (35.6) | no |
| 145 scrz | G26 | 04:52:00 | 17.0 | 1.60 | -5.6 | +7.5 | 31.9 (30.6) | yes |
| 145 scrz | G01 | 05:33:30 | 12.6 | 10.07 | +28.0 | -1.6 | 22.6 (30.0) | yes |
| 145 scrz | G01 | 05:52:30 | 16.9 | 1.56 | -13.8 | +0.5 | 25.8 (25.7) | yes |
| 146 arht | G08 | 05:34:30 | 10.9 | 1.20 | +8.7 | -2.0 | 31.5 (34.2) | yes |
| 146 dav1 | G20 | 03:27:00 | 71.7 | 1.32 | -0.1 | +1.4 | 39.1 (41.9) | no |
| 146 scrz | G01 | 05:29:30 | 12.7 | 9.89 | +27.9 | -4.2 | 26.8 (26.9) | no |
| 146 scrz | G01 | 05:30:00 | 12.8 | 8.14 | -26.9 | -1.6 | 26.9 (26.8) | no |
| 146 scrz | G01 | 05:50:30 | 17.4 | 1.33 | +8.8 | -0.8 | 29.9 (31.3) | no |
| 146 scrz | G01 | 05:51:00 | 17.5 | 1.11 | -10.8 | -4.2 | 25.9 (31.8) | no |
| 147 arht | G08 | 05:29:30 | 11.3 | 4.32 | +22.6 | +3.7 | 27.5 (33.2) | no |
| 147 scrz | G08 | 03:47:30 | 19.8 | 1.31 | -9.1 | -1.5 | 21.8 (37.0) | yes |
| 147 scrz | G01 | 05:25:00 | 12.6 | 1.36 | +13.7 | +1.0 | 30.9 (27.9) | no |
| 147 scrz | G01 | 05:45:30 | 17.2 | 6.24 | +18.7 | +1.8 | 29.3 (31.2) | no |
| 147 scrz | G01 | 05:46:30 | 17.4 | 4.53 | -13.7 | +0.9 | 34.0 (31.1) | no |

Reading: 26 of the 27 are at two receivers, SCRZ (18) and ARHT (8), at 11 to 20 degrees, and 24 of them carry the
misfit mainly on the semi-codeless L2 P(Y) code (22 of the 26: C2W 9 to 28 m against C1C, at S2W of 22 to 39
dB-Hz). They repeat by day at the same satellite about 4 minutes earlier each day, the sidereal shift of the
geometry: ARHT G08 05:46:00, 05:42:00, 05:38:30, 05:34:30, 05:29:30 on days 143 to 147; SCRZ G01 in two clusters
(05:57:00 to 05:59:00 on day 144, then 05:52:30, 05:50:30, 05:45:30; and 05:33:30, 05:33:30, 05:29:30, 05:25:00). A repeating
geometry is multipath or an obstruction at the antenna, not a receiver event; the size on C2W (and the C5Q swings
of ARHT G08) says the low-elevation, low-signal L2 P(Y) code is heavy-tailed at these two receivers. Seven open an arc
(the first epoch of a low-signal L2W acquisition: 145 scrz G01 05:33:30, ratio 10.1). The one at a high elevation,
146 dav1 G20 at 71.7 degrees (ratio 1.32), is a 1.4 m step of C5Q against C1C for one epoch with an S2W dip of 2.8
dB-Hz: a real code excursion, small, over the bar only because the stated sigma at 72 degrees is small.

Against the expectations: 27 residual declarations, 0.32 per start (under one: met), low elevation for 26 (met), one
over 30 degrees (expected none: not met by one). Whole-millisecond rows among them: none.

### 3.4 The metre-level case at 146 wuh2

No declaration and no row at half its bar at either origin. At the cold start (03:00:00 to 03:01:30, 9 satellites, 6
with three bands) the largest range statistic is 0.054 and the largest residual 0.10 of its bar; at the release
(05:13:00 to 05:14:30) 0.22 (G13 at 05:13:30) and 0.095 (G20). G09, the satellite the identification names at
05:13:30, is at 0.041 of the residual's bar. As expected: the test does not see the case (a centimetric phase
disturbance and the release of every hold, card GL5U3's mechanism), and it is not the place to answer it.

### 3.5 What A says

- The range statistic on the three-band posture declares the same six whole-millisecond rows and nothing else, with
  identical outputs elsewhere: it behaves as on the dual-band posture.
- The band-fit residual's null fails the pre-registered bar in the field: the body is several times inside the null
  (the stated code sigma is conservative), and the tail is heavy at two receivers whose L2 P(Y) code at low elevation
  carries errors of 10 to 28 m that repeat with the geometry. As pre-registered, the residual statistic is not
  proposed for acting on a three-band posture. Acting on it would erase a satellite's code at 27 epochs over 85
  starts, all of them real code errors of metres, none a whole-millisecond row; a per-band response (drop the C2W
  row, keep the others) would be the form to measure if the managing session wants one, not a satellite erasure.
- A field null that fits needs the user's code sigma by receiver and band (16 of 17 receivers well inside it; UTQI at
  nominal), the subject of the stochastic table (by system, frequency, channel and generation), not of this test.


## 4. The 26 low-signal C2W excursions inside the reference user (from disk), 2026-12-04

Order of the managing session after section 3 (item 2): the 26 residual declarations at SCRZ and ARHT (3.3) are L2
P(Y) code 9 to 28 m off at low S2W; the reference user is two-band, uses that C2W code and has no residual test. Read
in `agu3_r5j` (engine m1204r5) from disk, no runs. Tools in `runs_gps/_user/dfg/`: `ugr2_l2w_cases.py`
(`ugr2_l2w_cases_out.txt`, with every log line per case) and `ugr2_c2w_count.py` (`ugr2_c2w_count_out.txt`).

### 4.1 What the reference user does with a bad code row

- **A post-fit screen exists and acts on code rows, silently.** `KalmanFilter::validatePostFitResiduals`
  (`src/core/filter/KalmanPostFitQc.cpp`) peels the row with the largest standardized post-fit residual
  (r / sqrt(R - H P Hᵀ)) while it exceeds 6.0, then re-solves; a code row is removed by `handleCodeOutlier`
  (`KalmanOutlierResponse.cpp`). The bar is hard-coded (`residual_threshold_` 6.0 in `GnssConfig.cpp`, no config key) and
  the action is logged at debug level only (the reference user's `kalman_filter.log` is empty), so an excluded row is
  seen only as a C2W code row missing from `closed_loop_sat_trace.csv` while its L2W phase row is present.
- **The code weight has no signal-strength term in the reference posture.** `filter.stochastic_model` is `elevation`.
  An SNR model exists in the code (`filter.stochastic_model` = `snr`: variance a² + b²·10^(-C/N0 / 10), a 0.3 m, b 50,
  floor 20 dB-Hz; the parameters are printed at every run start although the elevation model is in use), but the two
  are alternatives (no combined form), and the key has no row in the configuration ledger.

### 4.2 The 26 cases

Columns: the C2W row's single-differenced post-fit residual over its stated sigma at the epoch and the next; the
Melbourne-Wubbena value's deviation from its median over plus and minus 5 minutes, from the RINEX; the geometry-free
phase's second difference across the epoch (its median over plus and minus 10 minutes); the detectors naming the
satellite from 2 minutes before to 15 minutes after; the 3D error at the epoch before and its largest change from 5
minutes before to 15 minutes after; holds before, their minimum and holds left in the window. "Not in the update":
the satellite is absent at that epoch (a tracking gap).

| case | elev | C2W step m | S2W (median) | C2W code row at the epoch | at the next epoch | MW dev, wide-lane cycles | GF phase 2nd difference m (median) | MW flag / jump / identification, -2 to +15 min | 3D before, largest change (at) | holds before / min / left |
|---|---|---|---|---|---|---|---|---|---|---|
| 143 arht G08 05:46:00 | 11.2 | +17.0 | 30.2 (33.5) | EXCLUDED (post-fit screen) | res +7.72 / sig 1.62 = +4.8 | -2.9 | +0.306 (0.026) | MW flag 1 (first 05:46:00); jump 4 (first 05:45:30); ident 1 (first 05:46:30); reset 1 (first 05:46:30); re-seed 2 (first 05:46:30) | 0.026, -0.023 (05:48:30) | 4 / 4 / 0 |
| 143 arht G08 05:46:30 | 11.0 | +19.2 | 32.0 (32.8) | res +7.72 / sig 1.62 = +4.8 | res -5.74 / sig 1.65 = -3.5 | -24.8 | -6.905 (0.026) | MW flag 1 (first 05:46:00); jump 4 (first 05:45:30); ident 1 (first 05:46:30); reset 1 (first 05:46:30); re-seed 2 (first 05:46:30) | 0.021, -0.018 (05:48:30) | 4 / 4 / 0 |
| 143 scrz G26 04:55:30 | 18.4 | -9.9 | 31.2 (32.3) | not in the update | not in the update | n/a | n/a (n/a) | none | 0.051, +0.032 (04:53:00) | 0 / 0 / 0 |
| 143 scrz G01 05:47:00 | 13.7 | +12.3 | 29.9 (31.0) | res +3.52 / sig 1.30 = +2.7 | not in the update | n/a | n/a (n/a) | none | 0.010, +0.024 (05:59:00) | 3 / 3 / 0 |
| 144 arht G08 05:41:30 | 11.3 | -6.1 | 31.2 (33.8) | res -2.37 / sig 1.57 = -1.5 | EXCLUDED (post-fit screen) | +1.1 | -0.007 (0.043) | jump 1 (first 05:44:30) | 0.003, +0.022 (05:41:30) | 5 / 5 / 0 |
| 144 arht G08 05:42:00 | 11.1 | +1.2 | 26.0 (33.8) | EXCLUDED (post-fit screen) | res +6.30 / sig 1.63 = +3.9 | -20.1 | +0.484 (0.038) | jump 1 (first 05:44:30) | 0.025, -0.022 (05:41:00) | 5 / 5 / 0 |
| 144 arht G08 05:42:30 | 10.9 | +10.6 | 38.5 (33.2) | res +6.30 / sig 1.63 = +3.9 | res -4.64 / sig 1.66 = -2.8 | -15.4 | -1.561 (0.037) | jump 1 (first 05:44:30) | 0.015, -0.012 (05:41:00) | 5 / 5 / 0 |
| 144 scrz G01 05:33:30 | 11.8 | +9.6 | 28.8 (31.1) | res +4.39 / sig 1.50 = +2.9 | not in the update | -46.9 | -3.643 (4.164) | ident 1 (first 05:34:00) | 0.018, +0.021 (05:46:00) | 3 / 0 / 2 |
| 144 scrz G01 05:57:00 | 16.9 | -3.5 | 32.1 (27.8) | res -6.42 / sig 1.08 = -6.0 | not in the update | +43.2 | n/a (0.011) | none | 0.025, -0.015 (05:54:30) | 3 / 2 / 1 |
| 144 scrz G01 05:58:00 | 17.2 | +19.1 | 27.8 (29.8) | res +4.86 / sig 1.07 = +4.6 | not in the update | -41.2 | n/a (0.013) | none | 0.011, +0.015 (05:59:00) | 3 / 2 / 1 |
| 144 scrz G01 05:59:00 | 17.4 | -14.4 | 23.5 (30.4) | res -4.66 / sig 1.05 = -4.4 | res +2.41 / sig 1.05 = +2.3 | -15.5 | +12.189 (0.013) | none | 0.012, +0.013 (05:59:00) | 2 / 2 / 0 |
| 145 arht G08 05:38:30 | 10.9 | +18.6 | 30.2 (33.8) | res +7.48 / sig 1.63 = +4.6 | res -1.67 / sig 1.66 = -1.0 | -7.5 | +16.047 (0.018) | ident 1 (first 05:37:30) | 0.007, +0.011 (05:33:30) | 4 / 4 / 0 |
| 145 scrz G08 03:56:30 | 20.1 | -11.1 | 31.6 (35.6) | EXCLUDED (post-fit screen) | res -1.40 / sig 0.93 = -1.5 | +78.6 | n/a (0.004) | none | 0.087, +0.047 (04:07:00) | 0 / 0 / 0 |
| 145 scrz G26 04:52:00 | 17.0 | -5.6 | 31.9 (30.6) | res -2.37 / sig 1.07 = -2.2 | not in the update | n/a | n/a (0.002) | none | 0.098, +0.025 (04:49:30) | 0 / 0 / 0 |
| 145 scrz G01 05:33:30 | 12.6 | +28.0 | 22.6 (30.0) | res -0.33 / sig 1.40 = -0.2 | res -7.60 / sig 1.39 = -5.5 | -125.9 | n/a (13.778) | ident 1 (first 05:42:30) | 0.025, -0.013 (05:39:30) | 3 / 3 / 1 |
| 145 scrz G01 05:52:30 | 16.9 | -13.8 | 25.8 (25.7) | res -0.13 / sig 1.08 = -0.1 | not in the update | n/a | n/a (0.009) | none | 0.055, -0.040 (05:56:00) | 3 / 3 / 0 |
| 146 arht G08 05:34:30 | 10.9 | +8.7 | 31.5 (34.2) | res +1.43 / sig 1.63 = +0.9 | res -4.24 / sig 1.66 = -2.6 | -5.2 | +0.523 (0.030) | jump 2 (first 05:33:30) | 0.004, +0.025 (05:36:30) | 5 / 5 / 0 |
| 146 scrz G01 05:29:30 | 12.7 | +27.9 | 26.8 (26.9) | EXCLUDED (post-fit screen) | EXCLUDED (post-fit screen) | n/a | +2.126 (n/a) | none | 0.059, -0.030 (05:43:00) | 4 / 2 / 2 |
| 146 scrz G01 05:30:00 | 12.8 | -26.9 | 26.9 (26.8) | EXCLUDED (post-fit screen) | not in the update | n/a | +58.205 (n/a) | none | 0.054, -0.025 (05:43:00) | 4 / 2 / 2 |
| 146 scrz G01 05:50:30 | 17.4 | +8.8 | 29.9 (31.3) | res +1.16 / sig 1.06 = +1.1 | EXCLUDED (post-fit screen) | -12.6 | n/a (0.011) | MW flag 1 (first 05:58:30) | 0.042, +0.029 (05:48:00) | 3 / 2 / 1 |
| 146 scrz G01 05:51:00 | 17.5 | -10.8 | 25.9 (31.8) | EXCLUDED (post-fit screen) | not in the update | +25.6 | n/a (0.016) | MW flag 1 (first 05:58:30) | 0.046, -0.027 (05:55:30) | 2 / 2 / 0 |
| 147 arht G08 05:29:30 | 11.3 | +22.6 | 27.5 (33.2) | EXCLUDED (post-fit screen) | not in the update | -80.8 | -13.628 (0.028) | MW flag 2 (first 05:29:00); ident 2 (first 05:30:00) | 0.015, +0.017 (05:32:00) | 5 / 4 / 1 |
| 147 scrz G08 03:47:30 | 19.8 | -9.1 | 21.8 (37.0) | res -3.27 / sig 0.95 = -3.4 | not in the update | +0.3 | n/a (0.005) | none | 0.178, -0.074 (03:43:00) | 0 / 0 / 0 |
| 147 scrz G01 05:25:00 | 12.6 | +13.7 | 30.9 (27.9) | not in the update | res -4.85 / sig 1.40 = -3.5 | n/a | n/a (n/a) | none | 0.013, +0.019 (05:37:30) | 2 / 1 / 1 |
| 147 scrz G01 05:45:30 | 17.2 | +18.7 | 29.3 (31.2) | res +6.21 / sig 1.07 = +5.8 | res -6.20 / sig 1.06 = -5.9 | -134.7 | n/a (0.009) | jump 1 (first 05:59:00); ident 1 (first 05:45:00) | 0.019, +0.032 (05:44:00) | 3 / 2 / 2 |
| 147 scrz G01 05:46:30 | 17.4 | -13.7 | 34.0 (31.1) | EXCLUDED (post-fit screen) | not in the update | +30.7 | -19.903 (0.009) | jump 1 (first 05:59:00); ident 1 (first 05:45:00) | 0.027, -0.024 (05:51:00) | 3 / 2 / 2 |

Reading:
- **The C2W row at the excursion epoch:** removed by the post-fit screen in 8 of 26; in the update in 16; the
  satellite absent in 2. Of the 16 in the update, 7 stand at 4.4 to 6.0 sigma after the fit (under the screen's 6.0),
  and two first epochs of an arc are absorbed (145 scrz G01 05:33:30: innovation +30.4 m, post-fit -0.3 sigma, then
  -5.5 sigma at the next epoch: the new arc's ambiguity and ionosphere take the excursion and carry it one epoch).
- **The detectors:** the MW detector flags the satellite in 4 of the windows, the jump test in 7, the identification
  step in 7 (re-seeds and phase resets of that satellite). At most of these epochs the phase itself steps: the
  geometry-free phase second difference is 0.3 to 58 m against a median of 0.01 to 0.04 m (143 arht G08, 144 arht G08,
  145 arht G08, 146 scrz G01, 147 arht G08, 147 scrz G01, 144 scrz G01 05:59:00), and the RINEX carries loss-of-lock
  flags on L2W at 146 scrz G01's excursion epochs (05:29:30, 05:30:00, 05:51:00). The code excursion and an L2 phase slip arrive together in low-signal
  L2 P(Y) tracking; the resets are of the excursion satellite's own float ambiguities and are mostly warranted by the
  phase.
- **Holds and position:** the excursion satellites (G08 at ARHT, G01, G08 and G26 at SCRZ, 11 to 20 degrees, setting)
  are float at all 26 epochs (read from the resolver's held-set events) and none joins the held set in the window. Every hold that leaves in the windows is another satellite: G10, G15 and G16 leaving
  view ("absent"), and G02 and G16 at SCRZ released while observed by their own MW flags (deviation 0.80 to 1.00 m
  against bars of 0.70 to 0.93 m, estimate 1 cycle) or the jump test. The largest 3D change in a window is 2 to 5 cm
  and does not fall at the excursion epoch in any case. No hold and no metre of position is lost to these 26
  excursions.

### 4.3 The count over the 85 two-band starts

The reference user's L2W rows (255,106, pivot rows left out), read in the RINEX: misfit of C2W against C1C with the
ionosphere removed by the phase (d = C2W - C1C + λ1 L1C - λ2 L2W), minus its median over the same unbroken phase arc
within plus and minus 5 minutes; arcs break at a gap over 30 s, a loss-of-lock flag on L1C or L2W or a geometry-free
step over 0.5 m; 1,346 rows with fewer than 4 neighbours in their arc window are counted apart (short). Shares with
|misfit| > 5 m by S2W class and site, and the post-fit screen's exclusions of C2W rows:

| site | S2W 0-25 | S2W 25-30 | S2W 30-35 | S2W 35-40 | S2W 40-45 | S2W 45- | all | short arcs | rows | excluded by the post-fit screen |
|---|---|---|---|---|---|---|---|---|---|---|
| arht | 0/430 (0.0 %) | 1/1417 (0.1 %) | 7/2619 (0.3 %) | 0/5361 (0.0 %) | 0/4727 (0.0 %) | 0/3820 (0.0 %) | 8/18374 (0.04 %) | 23 | 18397 | 192 (1.04 %) |
| ascg | 0/355 (0.0 %) | 0/1758 (0.0 %) | 0/2575 (0.0 %) | 0/3418 (0.0 %) | 0/2579 (0.0 %) | 0/1609 (0.0 %) | 0/12294 (0.00 %) | 114 | 12408 | 0 (0.00 %) |
| badg | 0/1051 (0.0 %) | 0/931 (0.0 %) | 0/1809 (0.0 %) | 0/3171 (0.0 %) | 0/4213 (0.0 %) | 0/3161 (0.0 %) | 0/14336 (0.00 %) | 18 | 14354 | 1 (0.01 %) |
| bake | 0/2344 (0.0 %) | 0/1730 (0.0 %) | 0/2782 (0.0 %) | 0/3464 (0.0 %) | 0/2363 (0.0 %) | 0/3204 (0.0 %) | 0/15887 (0.00 %) | 4 | 15891 | 0 (0.00 %) |
| cedu | 0/717 (0.0 %) | 0/1456 (0.0 %) | 0/2635 (0.0 %) | 0/2986 (0.0 %) | 0/4291 (0.0 %) | 0/2811 (0.0 %) | 0/14896 (0.00 %) | 414 | 15310 | 0 (0.00 %) |
| chti | 0/1576 (0.0 %) | 0/1342 (0.0 %) | 0/3045 (0.0 %) | 0/5140 (0.0 %) | 0/1702 (0.0 %) | 0/2051 (0.0 %) | 0/14856 (0.00 %) | 67 | 14923 | 0 (0.00 %) |
| cibg | 0/1839 (0.0 %) | 0/3236 (0.0 %) | 0/6164 (0.0 %) | 0/4522 (0.0 %) | 0/3730 (0.0 %) | 0/56 (0.0 %) | 0/19547 (0.00 %) | 23 | 19570 | 0 (0.00 %) |
| dav1 | 0/369 (0.0 %) | 0/1701 (0.0 %) | 0/2854 (0.0 %) | 0/6836 (0.0 %) | 0/2469 (0.0 %) | 0/3404 (0.0 %) | 0/17633 (0.00 %) | 4 | 17637 | 0 (0.00 %) |
| harb | 0/1499 (0.0 %) | 0/1340 (0.0 %) | 0/2850 (0.0 %) | 0/3211 (0.0 %) | 0/3239 (0.0 %) | 0/1831 (0.0 %) | 0/13970 (0.00 %) | 0 | 13970 | 0 (0.00 %) |
| kokb | 0/1908 (0.0 %) | 0/1553 (0.0 %) | 0/2203 (0.0 %) | 0/2148 (0.0 %) | 0/1901 (0.0 %) | 0/4220 (0.0 %) | 0/13933 (0.00 %) | 1 | 13934 | 0 (0.00 %) |
| pohn | 7/6067 (0.1 %) | 0/1879 (0.0 %) | 0/1827 (0.0 %) | 0/1729 (0.0 %) | 0/2792 (0.0 %) | 0/2616 (0.0 %) | 7/16910 (0.04 %) | 20 | 16930 | 0 (0.00 %) |
| quin | 0/835 (0.0 %) | 0/1108 (0.0 %) | 0/2424 (0.0 %) | 0/3399 (0.0 %) | 0/3064 (0.0 %) | 0/2442 (0.0 %) | 0/13272 (0.00 %) | 0 | 13272 | 0 (0.00 %) |
| scrz | 0/6 (0.0 %) | 1/70 (1.4 %) | 7/608 (1.2 %) | 0/2119 (0.0 %) | 0/4159 (0.0 %) | 0/4391 (0.0 %) | 8/11353 (0.07 %) | 235 | 11588 | 6 (0.05 %) |
| stpm | 0/752 (0.0 %) | 0/820 (0.0 %) | 0/2109 (0.0 %) | 0/3501 (0.0 %) | 0/3114 (0.0 %) | 0/3269 (0.0 %) | 0/13565 (0.00 %) | 18 | 13583 | 0 (0.00 %) |
| utqi | 6/5886 (0.1 %) | 0/4758 (0.0 %) | 0/2446 (0.0 %) | 0/2048 (0.0 %) | 0/279 (0.0 %) | - | 6/15417 (0.04 %) | 257 | 15674 | 2 (0.01 %) |
| wtzz | 0/141 (0.0 %) | 0/1184 (0.0 %) | 0/1298 (0.0 %) | 0/5569 (0.0 %) | 0/5274 (0.0 %) | 0/544 (0.0 %) | 0/14010 (0.00 %) | 6 | 14016 | 0 (0.00 %) |
| wuh2 | 4/2508 (0.2 %) | 0/1660 (0.0 %) | 0/2622 (0.0 %) | 0/3448 (0.0 %) | 0/2585 (0.0 %) | 0/648 (0.0 %) | 4/13471 (0.03 %) | 142 | 13649 | 0 (0.00 %) |
| all | 17/28283 (0.06 %) | 2/27943 (0.01 %) | 14/42870 (0.03 %) | 0/62070 (0.00 %) | 0/52481 (0.00 %) | 0/40077 (0.00 %) | 33/253724 (0.013 %) | 1346 | 255106 | 201 (0.08 %) |

Reading:
- Excursions over 5 m are rare: 33 of 253,724 rows (0.013 %), all at S2W under 35 dB-Hz (0.06 % under 25, 0.01 %
  at 25 to 30, 0.03 % at 30 to 35, none above 35), at five sites (ARHT 8, SCRZ 8, POHN 7, UTQI 6, WUH2 4). The count is
  a lower bound where loss-of-lock flags are frequent: SCRZ has 235 short-arc rows and at 30 to 35 dB-Hz 1.2 % of its
  rows over 5 m.
- The post-fit screen removes 201 C2W rows (0.08 %); 188 of them are 145 arht G24 after the -80 ms row of 04:25:30
  (card UGR 9.2), not a signal-strength matter; the rest are 13 rows, 4 at ARHT (G08 at 11 degrees) and 6 at SCRZ.
- SCRZ's over-confident float cannot come from these: 8 counted excursions and 6 exclusions over 11,588 rows in five
  days, none costing a hold.

### 4.4 Answer to the two questions

- **Do low-S2W C2W excursions cost the reference user resets or holds?** Not holds, and no position at the
  centimetre level that can be tied to them. They come with L2 phase slips and loss-of-lock flags on the same,
  low, float satellite, whose resets the phase warrants. The post-fit screen at 6 sigma removes the largest at the
  epoch; rows at 4 to 6 sigma enter.
- **Is the code weight missing a signal-strength term?** Yes, by configuration: the reference user weights by
  elevation only; an SNR model is in the code but not selected and has no ledger row. The count says the term would
  matter for few rows (0.06 % of rows under 25 dB-Hz exceed 5 m), but which weighting fits the field is a statistic
  with its null, read against section 3.2's finding that the elevation model's code sigma is wide for 16 of 17
  receivers. No remedy is proposed.

## 5. The arming case: act on the armed reference posture, 85 starts, 2026-12-04

Order of the managing session after section 3 (item 1). Arms `ugr_r8x_<doy>_<site>`: the `agu3_r5j` arms with only
`network.closed_loop.gross_row_test` = act and the output path changed, on round 8's plain engine
`gnss_processor_m1204r8.exe` (sha256[:16] 60cfb02dbcec1d59, from `gates/merge_1204r8/exe`, copied byte for byte into
`gates/exe/x64-Release` because `rapid_arm.py` requires that folder). Two serial batch tickets at priority 06, queued
after the round's Debug suite ticket had its slots; every run exit 0. Control `agu3_r5j` (engine m1204r5). Grader
`ugr_act_starts.py ugr_r8x agu3_r5j` (`ugr2_r8x_out.txt`). This row stands on the round's identity proof: if the proof
fails, the row is re-run.

**Starts without an action: 80 of 80 identical** to `agu3_r5j` in every file but the test's own (`ugr_ident.py --new`):
the round 8 engine with the key at act equals m1204r5 on this posture wherever the test does not declare. As expected.

**The five acting starts** (the satellite whole at each declared epoch; the same declarations as card UGR 9.4):

| start | actions | 3D median by hour 1 to 3 (control) | hold share after minute 60 | epochs 1 cm or more apart | reading |
|---|---|---|---|---|---|
| 143 badg | G13 05:50:00 | 0.140 0.016 0.021 (same) | 99.6 % (99.6 %) | 0 | no change |
| 143 wuh2 | G13 05:44:00 | 0.268 0.110 0.053 (0.268 0.110 0.056) | 54.2 % (53.3 %) | 15, 4 of them lower, largest 2.1 cm | mixed, hour 3 median -3 mm |
| 144 badg | G13 05:46:30, 05:47:00 | 0.123 0.025 0.015 (same) | 87.5 % (87.5 %) | 0 | no change |
| 145 arht | G24 04:25:30 | 0.026 0.010 0.006 (same) | 91.7 % (91.7 %) | 3, all lower: -8.0 cm at 04:26:00, -2.4, -1.7 | the 9 cm first-epoch error removed (0.030 against 0.086 m at its peak) |
| 145 wuh2 | G13 05:32:30 | 0.205 0.043 0.031 (0.205 0.043 0.037) | 100 % (100 %) | 25, 23 of them lower, largest 2.4 cm | lower after 05:33; peak from 05:32 0.078 against 0.097 m, no epoch over 10 cm in either |

At 145 wuh2 the later 0.5 m episode of card UGR 9.4 (05:38:30) is absent from both rows: the jump test, armed in the
reference posture since round 7, removes it, as the order expected; the test's action then lowers the remaining
first-epoch disturbance by up to 2.4 cm.

**The 85-start row:** median of the hourly 3D medians 0.128, 0.0304, 0.0237 m against 0.128, 0.0304, 0.0237 m; median
hold share 86.7 % against 86.7 %. The test acts at five starts, removes 145 arht's 9 cm first epoch, lowers 145 wuh2's
first-epoch disturbance, moves 143 wuh2 by at most 2.1 cm in both directions, and leaves the 80 other starts identical.

## 6. 2026-12-04: armed in the GPS-only lineage

**Decision.** The author's words, typed in the managing session at 10:44: "Yes, arm it". Merge round 9 on
`int/2026-12-01`, at the managing session's order of 22:22: `network.closed_loop.gross_row_test` = act pinned in the
manifest entries `golden_field_gps_refound` and `golden_sim_gps_refound`; the 2026 day files
`golden_field_gps_n143..n147_refound` inherit it from the field file. Ledger row ARMED, golden "act (GPS-only lineage)",
the form of the jump test's arming (card GFU2); no exception is needed in the other lineages. The GPS + Galileo
reference files, the frozen lineages and the BeiDou lineage are not regenerated. Loader default unchanged (off). The
seven regenerated files differ from their versions before the arming in the key and in the generator's own text lines
(ledger hash, pins or base hash) only.

**The grades of record.** The 85-start row `ugr_r8x` (the `agu3_r5j` arms with the key at act, engine m1204r8)
against `agu3_r5j` (section 5): 80 of 85 starts identical, the test acts at five, 145 arht's 9 cm first epoch removed,
the row's hourly medians and median hold share unchanged; the managing session's re-computation: settled equal in 82 of
85 starts, time to 10 cm and to 5 cm equal in all, wrong-looking holds 1 and 1, spikes 0 and 0, pooled hold share
76.3 % in both. Card UGR sections 8 to 10: six of six whole-millisecond rows declared over 289,070 satellite-epochs,
none false.

**Open, in the ledger note.** The phase half is measured only; on a three-band posture the band-fit residual does not
act (section 3: its null fails its bar in the field).

**Proof.** Run on the round's engine after the arming commit; results appended below under a dated heading.

### 2026-12-04: proof of the arming (merge round 9)

Engine `gnss_processor_m1204r9.exe` (sha256[:16] 6dddb87753a947ab), built from 5ed50c3 (the arming commit); the final
tip after main 7a744d1 changes no source, test or CMake file. Three batch requests of gate version 5 at priority 6;
every run exit 0. Records `D:/GnssProcessorSupport/gates/merge_1204r9/` (`identity.txt`, `rows_vs_r8x.json`).

- **Code identity** with the arms that carry their own configurations (the `_m1204r8` set and the five `_rap_r8p_*`
  starts), through the held-set comparator of card HRT2 section 6: 8 of 8 pass. s and n146: line order of
  `main_log.log` only; u146, 146_wuh2, 144_wuh2, 143_wtzz identical; 145_arht the census class only; 147_dav1 the
  census class and the jump test's four kinds of `rt_engine.log` lines.
- **The new user reference row `agu3_r9`** (85 starts, `runs_gps/_rap_agu3_r9_<start>`), each arm built from the
  regenerated day file with only the start's own keys from `agu3_r5j`, and equal to the `ugr_r8x` arm of its start in
  every key but the output path. Against `ugr_r8x`: 61 starts identical in every compared file; 24 differ in the
  census class only (columns `n_held`, `held_joined`, `held_left` of `closed_loop_trace.csv`, the HELDSET and run-end
  census lines), 14 of them also in the jump test's line kinds of `rt_engine.log`. No position column moves at any
  start: the positions equal `ugr_r8x`.
