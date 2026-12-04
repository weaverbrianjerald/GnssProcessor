# UFC3B: the screen of the user's stochastic model and the arc-constant code offset (continuation of card UFC3)

**STATUS**

- **id:** UFC3B
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [UFC3](UFC3-USER-FLOAT-FACTOR-FROM-INNOVATIONS.md) at the 60 KB bar: the results
  of its part D (a one-key screen of the user's stochastic model against the detached hold's test T on right holds,
  85 field starts and the bed's 61 receivers), of the row `dhs_c2a` (the hold test in act on code sd x2) and of the
  three questions on the code rows, all pre-registered in card UFC3. Read 2026-12-04: only the code sd moves T on the
  field, and it overshoots on the bed; the field's code carries an offset constant over the arc, repeated per (site,
  satellite) over five days, absent on the bed, which ranks the sites' test inflation. `dhs_c2a`: 40
  releases, 31 of right holds against 0.14 allowed; 146_pohn's and 146_utqi's wrong-looking holds end before they
  begin; pooled hold share after minute 60 88.1 to 77.0 %.
- **dates:** 2026-12-04 (registered as the continuation; D, the code questions and `dhs_c2a` read).
- **knobs / posture:** none new, nothing armed. Rows one key each on the `dhm` posture (`agu3_r5js` with
  `estimation.ambiguity_resolution.detached_hold` true and `hold_test` measure); `dhs_c2a` with `hold_test` act.
- **code:** none. Engine `D:\GnssProcessorSupport\gates\exe\x64-Release-dhold\gnss_processor_dhold1204.exe`
  (sha256[:16] c906b4a56fb7d595). Readers in `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\` and its `screen\`.
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_dhs_<row>_<doy>_<site>` (rows c2, c3, p2, p3, i10, i100, t,
  pc, c2a), `_rap_dhsb_<row>_<rx>` (bed rows c2, c3, pc); controls `_rap_dhm_*`, `_rap_dhmb_*`.
- **source:** card UFC3 parts D (with its addendum) and the ninth row and code questions of 2026-12-04; card HRT2
  (branch `user/detached-hold-2026-12-04`); card [RSCB](RSCB-USER-RECEIVER-SATELLITE-CODE-BIAS.md).

**Outcome.** Read 2026-12-04; open for the managing session's ruling. Of eight one-key rows only the code standard
deviation lowers T over its null on the field (median R 3.16, 1.34, 0.84 at x1, x2, x3); phase, ionosphere,
troposphere and the colour state do not, and phase x2 (the expected value) leaves 2.61. On the bed x2 takes R to 0.69,
so no lever calibrates by the pre-registered rule. The cause: the field's code carries an offset constant over the
arc (6 to 13 cm, the (site, satellite) pair's, repeated over five days, not shared between sites), absent on the bed,
with an overstated white part. Its size per site ranks the test's inflation (Spearman +0.69, p 0.004). Act on
code x2 releases 31 right holds against an allowance of 0.14 and costs 11 points of hold share: x2 is no honest
covariance for act.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-04: D, results (only the code standard deviation moves T on the field, and it overshoots on the bed: the missing part is an arc-constant code error of the receiver and satellite)

Readers `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\screen\screen_read.py` (`screen_field.txt`,
`screen_bed.txt`, `screen_bed_pc.txt`), engine dhold1204, all 85 field starts and 61 bed receivers read in every row.
`dhs_c2_143_arht`, finished during a gate overload and re-run, is equal to its re-run in its four CSV traces and log.

| row | field: median R / share above the level / factor at 1e-3 | slow / quick median R | float q | bed: median R / share / factor |
|---|---|---|---|---|
| control | 3.16 / 42.4 % / 9.9 | 3.87 / 2.66 | 2.53 | 1.21 / 0.5 % / 1.2 |
| c2 (code 0.6) | 1.34 / 13.6 % / 2.8 | 1.93 / 1.04 | 2.08 | 0.69 / 0.1 % / 1.1 |
| c3 (code 0.9) | 0.84 / 0.1 % / 1.0 | 0.95 / 0.77 | 1.89 | 0.56 / 0.1 % / 1.0 |
| p2 (phase 0.004) | 2.61 / 37.4 % / 9.4 | 2.97 / 2.41 | 1.73 | not run |
| p3 (phase 0.006) | 2.53 / 33.6 % / 8.7 | 2.75 / 2.41 | 1.32 | not run |
| i10 | 3.18 / 42.7 % / 9.9 | 3.93 / 2.68 | 2.58 | not run |
| i100 | 3.17 / 42.6 % / 9.9 | 3.93 / 2.65 | 2.51 | not run |
| t (5e-8) | 2.85 / 38.9 % / 10.0 | 3.15 / 2.45 | 2.47 | not run |
| pc (colour state) | 2.90 / 40.1 % / 9.2 | 3.33 / 2.61 | 1.63 | 1.16 / 0.0 % / 0.9 (float q 1.03) |

By name (median R, control, c2, c3): SCRZ 16.5, 4.8, 2.4; UTQI 6.4, 3.6, 2.3; POHN 1.73, 0.95, 0.82; WUH2 has no
right-held row in the control (its holds are the wrong-looking ones). By day the control spans 2.31 to 4.36, c2 1.13 to
1.77, c3 0.75 to 1.08.

**Cost on the fix** (per-start medians, run minus control; control: first lasting hold 46 min, held share after
minute 60 100 %, settled 2.27 cm; wrong-looking holds 3): c2 +8 min, +0.0 points, +0.07 cm, 4 wrong-looking holds;
c3 +25 min, -9.6 points, +0.29 cm, 2; p2 +19 min, -0.4, -0.00 cm, 4; p3 +42 min, -21.2, +0.24 cm, 1; i10 and i100
nothing; t +1 min, +0.37 cm, 1; pc +22 min, -1.7, -0.19 cm, 2. Bed: c2 +1.5 min, +0.04 cm; c3 +8 min, -0.2 points,
+0.13 cm; pc +7 min, -0.22 cm.

- **The verdict as pre-registered.** Only c moves the field (3.16, 1.34, 0.84: -73 %, monotone). Phase falls 20 %,
  the troposphere 10 %, the colour state 8 %, the ionosphere 0 %. The calibrating lever must keep the bed's median R
  at or above 0.8: c takes the bed to 0.69 at x2 and 0.56 at x3, so **no lever calibrates by the rule**. On the field R
  = 1 falls near a code sd of 0.77 m.
- **The expected value written in the addendum fails on the field.** Phase x2 leaves R at 2.61 and x3 at 2.53. The
  phase rows carry the float's position error over sd (float q 2.53, 1.73, 1.32) but not the test on the ambiguities.
- **The bed separates the two.** Its code is white and stated right, so inflating it over-inflates (0.69); its phase
  colour is known, and the colour state takes its float q from 1.80 to 1.03 with R barely moved (1.21 to 1.16). On
  the field the test on the ambiguities answers to the code, which the bed does not have: the questions below find
  what the field's code carries.
- The float column is read at the n_held 0 epochs from minute 20, so each row's selection differs; it describes, it
  does not grade.
- Wrong-looking holds of c2: 4 by `dh_read.grades` (146_pohn once, 146_utqi three stretches, two of them 5.5 minutes
  with the last epoch's 30 s counted), 2 by the managing session's `wrong_holds.py`, which counts a stretch from its
  first to its last epoch; both give 146_wuh2's and 144_wuh2's gone.

## 2026-12-04: the three questions on the code rows, results (an arc-constant code offset per receiver and satellite, absent on the bed, ranks the sites' test inflation)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\code_read.py` (`code.txt`, `code_arcs.csv`,
`code_sites.csv`); additions not pre-registered, stated as such: `code_extra.py` (`code_extra.txt`). Field 3,120 arcs
(454,955 rows), bed 2,818 arcs (686,012 rows).

**1(a) Autocorrelation of z = r / σ** (lags in 30 s epochs; Λ over 20 and 120 lags):

| set | form | lag 1 | 2 | 5 | 10 | 20 | 40 | 80 | 120 | Λ20 | Λ120 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| bed C1C | uncentred | +0.01 | +0.00 | +0.00 | +0.00 | -0.00 | -0.00 | -0.00 | -0.00 | 1.1 | 1.1 |
| bed C2W | uncentred | +0.01 | +0.01 | +0.01 | +0.00 | +0.00 | +0.00 | +0.00 | +0.00 | 1.2 | 1.2 |
| field C1C | uncentred | +0.39 | +0.29 | +0.17 | +0.15 | +0.13 | +0.10 | +0.11 | +0.07 | 7.8 | 26.3 |
| field C1C | centred | +0.32 | +0.20 | +0.08 | +0.05 | +0.03 | +0.00 | +0.01 | -0.03 | 3.9 | 2.2 |
| field C2W | uncentred | +0.50 | +0.31 | +0.16 | +0.09 | +0.06 | +0.07 | +0.04 | +0.03 | 6.3 | 15.1 |
| field C2W | centred | +0.47 | +0.26 | +0.11 | +0.03 | -0.00 | +0.01 | -0.02 | -0.03 | 4.0 | 1.0 |

**1(b) The arc mean against its white-noise standard error** (arcs of 20 epochs or more; share with |t| over 3.29,
RMS t): bed 0.1 %, 1.04 (every signal and elevation class within 0.0 to 0.5 %, 1.00 to 1.12); field 12.0 %, 2.30.
Field C1C 16.4 %, 2.68 (below 20° 3.6 %, 20 to 45° 17.9 %, above 45° 34.0 %); C2W 7.5 %, 1.83 (1.7 %, 7.1 %,
19.1 %); C2W by S2W: below 35 dB-Hz 5.0 %, 35 to 45 8.0 %, 45 and up 14.8 %. Within-arc sd of z (median): field
0.41, bed 0.99; RMS z field 0.60, bed 1.00.

**Additions (not pre-registered).** The arc mean in metres, median of its size: field C1C 0.13, 0.08, 0.08 m by the
three elevation classes (σ 1.24, 0.78, 0.52), C2W 0.08, 0.06, 0.06 m; bed 0.09, 0.04, 0.03 m, shrinking with σ as
white noise does. The share of the arc means' variance between groups, against 500 label shuffles (C1C; C2W):
(site, satellite) over the five days 0.66 against 0.19; 0.76 against 0.19. Satellite within a day, shared by the
sites: 0.13 against 0.12; 0.16 against 0.13 (no shared part). Satellite over all days and sites: 0.09 against 0.02;
0.13 against 0.02. Site: 0.09 against 0.01; 0.07 against 0.01.

- **Why the code, with part B's code factor at 1.05.** The field's code error is two parts. The white part is
  overstated: within an arc z has an sd of 0.41 (the bed 0.99). The other part is an offset constant over the arc,
  6 to 13 cm, that never shows in a 20-lag autocorrelation: uncentred the correlation stays at 0.07 to 0.13 out to
  60 minutes, and centring each arc removes it (Λ120 26.3 to 2.2 for C1C, 15.1 to 1.0 for C2W). Part B's factor
  multiplied the two (scale 0.47, persistence 5.3) and found them nearly cancelling. The float's ambiguities are
  levelled by the code over the arc, so the offset enters them whole, while the stated white sd lets it in as if it
  averaged away. Inflating the code sd weakens that leverage, which is why c moves T.
- **Whose offset.** It repeats for the same (site, satellite) over the five days (two thirds to three quarters of its
  variance) and is not shared by the sites seeing a satellite on a day: the receiver's, not the wire's. It does not
  shrink with elevation as multipath would, and in σ units it is largest at high elevation, where σ is smallest: the
  signature of card RSCB's receiver-satellite code bias (strongest here at STPM, the Trimble of that card). The starts
  begin at the same time of day, so a multipath pattern repeating with the sidereal day is not excluded by these runs.
- **S2W.** Low S2W does not mark the offset (5.0 % below 35 dB-Hz against 14.8 % at 45 and up, high S2W being high
  elevation). The 9 to 28 m L2 P(Y) errors at low S2W are not in these post-fit rows.
- **The bed decides x2.** Its code is white (Λ 1.1, arc t RMS 1.04): x2 overshoots there (median R 0.69), as an
  inflation of a rightly stated white noise must.

**2. Ranking of the sites** (17 sites, five days pooled; `code_sites.csv`): RMS t ranks the control's median R per
site, Spearman +0.69 (16 sites with right-held rows; shuffle p 0.004), the share over the 1e-3 point +0.61 (p 0.015);
neither ranks the float's q (+0.20, p 0.44; +0.21, p 0.42). The slow class does not separate (RMS t median 2.07
against 1.70, p 0.53). Largest RMS t: STPM 4.42, WUH2 4.08, CIBG 3.42, SCRZ 2.42, UTQI 2.40; POHN 1.70; smallest BAKE
0.72. The code offset explains which sites over-state the test on the ambiguities, not which sites have an
over-confident float position: two different defects.

**3. What a run can estimate (design reading, no build).**
1. The term is a code bias per (satellite, code signal) constant over the arc, with the white code sd lowered to its
   within-arc size (about 0.4 of today's σ on the field).
2. It is built: `estimation.estimate_rx_sat_code_bias` (card RSCB; one state per GPS satellite and raw code signal,
   prior 0.15 m, random walk 1e-10 m²/s, store off), wired into the shared measurement model and reset by the
   real-time engine; never graded on data. Its prior matches the offsets measured here (6 to 13 cm median size).
3. At a cold start, with nothing learned from other days, each state starts at its prior: the code then levels the
   ambiguity only to about 0.15 m per satellite until geometry separates it, a structured form of c2 that leaves the
   white part where it is. Its cost is the first hold's delay, expected near c2's +8 min and below c3's +25.
4. The fallback at a cold start is the prior itself; the store (`rx_sat_code_bias_store`) shortens later starts and is
   not part of a cold start's reading.
5. The class variance from the run's own residuals is the other route: σ_b² from the plateau of the uncentred
   autocorrelation at long lags (0.07 to 0.13 of z² here), per signal and elevation class, armed when its jackknife
   error allows. It needs 30 to 60 minutes of arcs, so it serves a later state of the run, not the first hold.
6. Card UNE's estimator inflates a white code factor by elevation band: the reading here says that form fixes the
   wrong part (the white part is already too large on the field).
7. The single next row is one key on the `dhm` posture: `estimate_rx_sat_code_bias` true, field and bed, read as part
   D read c2, with the run-end counter (0 born means inert wiring) checked first.

## 2026-12-04: row `dhs_c2a`, results (act on code sd x2 releases 31 right holds against an allowance of 0.14; the two wrong-looking holds end before they begin; the hold share falls 11 points)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\screen\screen_c2a.py` (`screen_c2a.txt`,
`screen_c2a_releases.csv`); all 85 starts read. Pooled hold share after minute 60 from the managing session's
`wrong_holds.py`.

| reading | `dhs_c2` (measure) | `dhs_c2a` (act) |
|---|---|---|
| releases (of right holds / wrong-looking) | none (measure) | 40 (31 / 9), in 27 starts |
| returns after_same / after_other | | 27 / 0 |
| allowed by the level over the right-held test rows | 0.14 (14,277 rows) | |
| 3D error at release, median: right / wrong-looking | | 5.3 / 11.6 cm |
| hold share after minute 60, median of starts / pooled | 99.2 % / 88.1 % | 90.0 % / 77.0 % |
| settled (median of starts) | 2.59 cm | 2.73 cm (per start +0.00, -11.8 to +2.4) |
| first lasting hold, t10 (median of starts) | 57.5, 40.5 min | 57.5, 40.5 min |
| wrong-looking holds (`dh_read.grades`; `wrong_holds.py`) | 4; 2 | 0; 0 |

A release counts as of a right hold when the 3D error stayed under 10 cm over its span up to the release (a span's
largest error of 10 cm or more counts as wrong-looking here, a looser bar than the 20 cm and 5 minutes of the
wrong-looking holds).

- **The expected value written before the row holds; the managing session's does not.** Pre-registered: about 16 first
  releases of right holds and about 40 releases in all, the share about 9 points down. Read: 40 releases, 31 of right
  holds, the median share 9.2 points down and the pooled share 11.1. Act on code x2 releases right holds about 200
  times as often as its level allows.
- **146_pohn and 146_utqi.** Both spans are released before their wrong-looking stretch begins (146_pohn at minute
  85.5, the stretch at 111; 146_utqi at minute 75, the stretch at 102), and the re-holds do not reach 20 cm for 5
  minutes: both starts end without a wrong-looking hold.
- **Where the releases fall.** WUH2, SCRZ, STPM and WTZZ carry 31 of the 40 (10, 8, 8, 5), and the worst pair at STPM
  is G25 L2W or G26 L1C, |w| 3.3 to 5.8, in seven of its eight releases: the sites and satellites with the largest arc offsets of the
  code questions above. Code x2 dilutes the offset; it does not remove it from the test.

## 2026-12-04: the code questions, a correction of the attribution (the managing session's re-computation)

`sd_res_code_m` is a difference against the row's `sd_pivot`, and an arc as defined above can contain a pivot change.
With arcs also ended at every change of `sd_pivot` (the managing session's `manager_tools\code_arc_offset.py`): field
9.6 % of arcs over the 1e-3 point, RMS t 2.08 (C1C 12.8 %, 2.39), bed 0.1 %, 1.05. The finding stands; the offset
read is the satellite's minus the pivot's, so "(site, satellite)" above reads "(site, satellite against its pivot)".
