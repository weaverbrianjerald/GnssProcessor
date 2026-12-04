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
- **dates:** 2026-12-04 (pre-registration of A and B, sections 1 and 2; results under a dated heading below).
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

**Outcome.** Open. Pre-registered: reading A runs the gross-row test in measure mode on the 85 three-band starts of
`agu3_e26l5c` (engine m1203r3) and reads the band-fit residual's null in the field, every declaration against the
RINEX, and whether a declared or near-bar row sits at the origin of the metre-level case at 146 wuh2. Reading B
(from disk, section 2): the bed's G28 tail at 05:30:30 is two opposite Gaussian code draws of the fixture (C2W +2.1
and C5Q -2.9 times their sigma), 4.9 sigma of the combination; no model term.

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
