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
- **dates:** 2026-12-04 (pre-registration of A and B, sections 1 and 2; results of A the same day, section 3).
- **knobs / posture:** `network.closed_loop.gross_row_test` = measure (default off, UNVALIDATED; accepted for code merge
  round 8, default off, by the managing session's ruling of 2026-12-04). Posture: the row of record's configuration,
  unchanged otherwise.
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
Nothing at the 146 wuh2 origins. Reading B: the bed's G28 tail is a fixture noise draw.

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
