# UGR: one gross single-satellite row at the user, at a cold start and under holds (truth bed)

**STATUS**

- **id:** UGR
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-04 at the managing session's order, before the runs. The reference user has no
  gross-error test before the update (card IAT section 8, reading A): the one pre-update screen
  (`network.closed_loop.innovation_screen`) is KEEP_OFF and the user's cold start takes no WLS seed. This card injects
  the gross rows found in the field on the truth-wire bed user and measures what one such row does at a cold start and
  under holds, with the jump test off and at 8 m. A test, not a key: nothing is built.
- **dates:** 2026-12-04 (pre-registration: cases, readings, expected values and the failure bar, written before the
  runs); results and the proposal the same day, sections 5 and 6; the managing session's four points, section 7; the
  build and the readings of its runs a to d, pre-registered before the runs, section 8; their results, section 9).
- **knobs / posture:** `network.closed_loop.gross_row_test` (off, measure, act; default off, UNVALIDATED; section 8). Sections 1 to 7: none new. The bed user's arm with the three identification keys off (the reference user's
  posture) and `estimation.cycle_slip.gf_jump_m` 0 or 8.
- **code:** branch `user/gross-test-2026-12-04` at ac5c56e (section 8.1; engine `gnss_processor_ugr1.exe`). Sections 1 to 7: none; engine `gnss_processor_m1204r4.exe` (merge round 4, `int/2026-12-01` at 0296e63, sha256[:16]
  dcc0d5b24c7382ea). Tools in `runs_gps/_user/dfg/`: `inject_gross.py` (the injector), `make_ugr.py` (cases and arms),
  the grader named with the results.
- **run dirs:** `runs_gps/_rap_ugr_<case>_<j0|j8>`, `_rap_ugr_<case>_is` (the existing screen on), `_rap_ugr_p4{h,c}_j0`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 after card IAT section 8 (reading A: the
  rising G24 code at 145 arht 04:26:00, the 2 ms and 3 ms L1-only phase of G13 at WUH2 days 143 and 145; the author's
  rule that a cold start needs a gross-error fallback). Card IAT stands at the size bar, so this is its continuation
  for the gross row.

**Outcome.** Sections 1 to 7: three of six gross-row cases failed and the field's rows proved one pattern (an arc's first epoch on L1, code and phase whole milliseconds off). Built (section 8): `network.closed_loop.gross_row_test`, default off. Results (section 9): off identical; measure identical but the new trace, and over the 85 starts it declares only the six whole-millisecond rows, no abstention; on the bed one residual tail value (G28, 1.01 times the bar). Act passes c1lo, c1hi, c2hi and p4h, leaves p3h failing (the phase half does not act), and leaves the 85-start row unchanged except 145 arht's 9 cm first-epoch error, removed.

## 1. The bed and its limits

The truth-wire user of cards GL5U3 and IAT (`_rap_tbs3_G24_p100_on`): the simulator receiver SZZ000SIM, truth
products, truth ionosphere at 2 cm, start 03:00:00, end 06:00:00, GPS L1/L2/L5. Three limits, stated before the runs:

1. **The cold start's a priori position is the truth.** The bed's RINEX header carries the true position. The user is
   single-differenced with no clock state, so `seedClockFromWls` does not run and no WLS seeds the position: the
   filter starts from the header's antenna reference point, with a predicted position sd of 54.8 m at each epoch. The
   order's reading "the WLS seed's error at a cold start" is therefore "no WLS seed on this path". The first epoch's
   position is the first update's, from the header.
2. **The ionosphere is held to 2 cm by truth.** A phase error on an L1-only satellite cannot hide in an ionosphere
   estimate that is free, as it did in the field (the split ambiguity and ionosphere state of reading A). Case 3 tests
   the response to the row, not that split.
3. **No loss-of-lock flag** is set on the satellite's return after a gap (the injector drops the records; the arc
   breaks by the gap).

## 2. Cases (injector `inject_gross.py`, arms `make_ugr.py`)

Each case runs with the jump test off (j0) and at 8 m (j8): 18 runs, one slot each at priority 06 through the run gate.

| case | operation | when | satellite (elevation) |
|---|---|---|---|
| clean | none (the control of the start) | | |
| c1lo | C1C and C2W +941 m, three epochs | 03:00:00 to 03:01:00, the first three epochs of the start | G05 (12.4 degrees) |
| c1hi | the same | the same | G24 (58.2 degrees) |
| c2lo | the same | 04:15:00 to 04:16:00, with holds | G29 (11.9 degrees, floating) |
| c2hi | the same | the same | G25 (62.4 degrees, held) |
| p3h | the satellite missing 04:10:00 to 04:14:30, back at 04:15:00 L1 only (C1C, L1C, D1C, S1C) with -2 ms on L1C at that one epoch, L1 only after | with holds | G32 (22.4 degrees, held before the gap) |
| p3hc | p3h without the 2 ms (its control) | | G32 |
| p3c | L1 only from the start, -2 ms on L1C at the first epoch | 03:00:00 | G13 (29.5 degrees) |
| p3cc | p3c without the 2 ms (its control) | | G13 |

The pivot of the start is G15 (64.5 degrees) and is not injected. The injector can express an L1-only return: case
3 is the WUH2 pattern (sign as in the field: the returning phase short by 2 ms, a seed near -599.6 km).

## 3. Readings (per case, against its control: clean, or p3hc and p3cc)

The 3D error at the epoch, its peak, and the time after the epoch from which it stays under 10 cm and under 5 cm (for
a cold start, against the control's own times); holds lost and regained; held samples at least half a cycle from
truth (`tb_grade_inj2.py`); every rule that acted, by name and epoch (the rt_engine default-log events, the filter
log at info); the state the row left behind (the satellite's ambiguity, ionosphere and position states, their
variances, and how many epochs a move of metres lives).

## 4. Expected values, written before the runs

The response that exists: the post-fit test of each update pass (`src/core/filter/KalmanPostFitQc.cpp`). It acts on
the row with the largest standardized post-fit residual over 6. A code row is excluded for the rest of the epoch's
passes (`handleCodeOutlier`, one row a pass: C1C, then C2W). A phase row's ambiguity is reset and re-seeded from code
(`respondToPhaseOutlier_`). Before it, the coherent-pivot detector reads a common offset of all single-difference rows
as the pivot's and forces a hand-over. That is the field's failure mode when the first pass has moved the state by
the row.

| case | expected | the way it could fail |
|---|---|---|
| c2lo, c2hi (holds) | the phase-held position barely moves in the first pass; the code row's post-fit residual stays near 941 m, so the worst-row rule excludes C1C, then C2W, in passes 2 and 3 of each of the three epochs; 3D within 1 cm of the control; no hold lost, no held sample off | none expected |
| c1lo, c1hi (cold start) | with a position sd of 54.8 m the first pass moves the position by a share of the 941 m (tens of metres or more); the gross row keeps a residual far over 6 and is excluded by the worst-row rule in later passes; the time under 10 cm within a few epochs of the control's | (a) the coherent-pivot detector fires first on the moved state and hands over the innocent pivot G15; (b) the satellite's new ambiguity is seeded from its gross code (941 m), lives after the row ends at 03:01:00 and is reset only when its phase residual trips the test; (c) the low satellite has less redundancy, so its residual is smaller after the first pass |
| p3h (holds) | the new arc's ambiguity is seeded from the returning phase and code at 04:15:00 (near -599.6 km), with no residual at that epoch; at 04:15:30 the phase is normal, the L1C row steps by +599.6 km, and the worst-row rule resets the ambiguity; the error within a few cm of p3hc; no hold lost | the first pass at 04:15:30 moves the held position (unlikely with holds), or the coherent-pivot detector fires first, as in the field on r4j |
| p3c (cold start) | the same at 03:00:00 and 03:00:30 | (a) as for c1, and the 600 km step at a loose position may spread before the reset |
| j8 against j0 | the jump test reads only phase (geometry-free and Melbourne-Wubbena), so the code cases are the same with it on and off; in case 3 it needs two carriers, so with L1 only it cannot act | any difference is reported |

**Failure bar** (the managing session's):
- a cold start that does not come under 10 cm within 5 minutes of the control's time;
- any held sample off;
- a state move of metres that outlives the row by more than three epochs.

If a case fails, a proposal follows for the smallest gross-error test in the form statistic, null distribution and
level, as a proposal to the managing session (the network's gross line-of-sight screen read first as the precedent).
Nothing is built here.

## 5. Results, 2026-12-04 (18 runs, engine m1204r4, every run exit 0)

Grader `runs_gps/_user/dfg/ugr_grade.py` (output `ugr_grade_out.txt`); held samples by `tb_grade_inj2.py`. Times are
from the case's epoch; "stays under" is the time after which the 3D error stays under the bar to the end of the run.
The jump test at 8 m (j8) gives the same position, the same rules and the same state as j0 in every case; only the
held-sample counts differ (it acts elsewhere in the control too: 4,794 held samples against 4,803).

| case | 3D at the epoch (control) | peak to +30 min (control) | stays < 10 cm (control) | stays < 5 cm (control) | holds before / fewest / back at | held off (of held), j0 / j8 | state of metres after the row | bar |
|---|---|---|---|---|---|---|---|---|
| c1lo G05 12 deg, cold | 0.196 (0.675) | 0.607 (0.904) | +21m30s (+20m30s) | +162m30s (same) | none yet | 0 (4,803) / 0 | ionosphere 560 m and ambiguities to 03:06:00, 10 epochs past the row, gone only when G05 sets | **fails** (state) |
| c1hi G24 58 deg, cold | 3.060 (0.675) | 3.060 (0.904) | +53m30s (+20m30s) | +162m30s (same) | none yet | **280 (3,773) / 132 (3,594)** | ionosphere 571 to 575 m and ambiguities to the end of the run (357 epochs); G24 L1C held at 571.45 m | **fails** (all three) |
| c2lo G29 12 deg, holds | 0.007 (0.007) | 0.048 (0.046) | +0 (+0) | +87m30s (same) | 5 / 5 / kept | 0 (4,803) / 0 | none | passes |
| c2hi G25 62 deg, holds | 0.015 (0.007) | 0.057 (0.046) | +0 (+0) | +87m30s (same) | **5 / 0 / 04:52:00** | 0 (3,377) / 0 (3,368) | none | passes (37 min without holds) |
| p3h G32 L1 only, holds | 0.021 (0.021) | **63.407** (0.051) | **+35m00s** (+0) | +89m00s (+87m00s) | 4 / 0 / 04:15:00 count back, new holds | 0 (2,325) / 0 | the G32 ambiguity at -599.6 km to 04:18:30, 7 epochs past the step | **fails** (state) |
| p3c G13 L1 only, cold | 0.415 (0.415) | 0.778 (0.752) | +35m00s (+33m00s) | +162m30s (same) | none yet | 0 (5,563) / 0 | none after 03:00:30 | passes |

### 5.1 The code row at a cold start (c1lo, c1hi): a split ionosphere and ambiguity state that the clean code cannot undo

The order of events is the same on both satellites:

1. **03:00:00, first pass.** The satellite's ionosphere and ambiguities are seeded from the full equation with the
   gross C1C and C2W. The update puts the 941 m into the free slant ionosphere and the ambiguities (G24: ionosphere
   571.7 m, L1C ambiguity 569.4 m, L2W 954.7 m, L5Q 1,019.3 m; G05: ionosphere 579.9 m, L1C 563.3 m).
2. **The worst-row rule takes the clean row first.** In pass 2 the largest standardized residual is the satellite's
   C5Q, which carries no error (G24-G15 C5Q |s| 1,086; G05-G15 C5Q |s| 390), then its C1C. A range error on two of
   three bands looks dispersive to a state with a free ionosphere, and the one honest band is the outlier. C2W stays
   in. The same two rows go out at 03:00:30 and 03:01:00.
3. **c1hi only: the coherent-pivot detector** reads the moved state at 03:00:30 as a disturbance of the innocent pivot
   ("PIVOT CODE DISTURBANCE on GPS G15 C1C", 7 of 7 coherent, median +65.0 m) and hands the pivot to G12 (failure mode
   (a) of section 4, as expected).
4. **03:01:30, the code is clean again.** The Melbourne-Wubbena detector reads the return as a slip of 1,092 cycles
   and resets the satellite's ambiguities. The ionosphere state (variance 0.06 to 1 m²) is not reset, so the
   ambiguities re-seed on the 570 m ionosphere and the phase stays consistent with it. The clean code rows now
   disagree with the state by hundreds of metres and the worst-row rule excludes all three on every epoch: G24's C1C
   is excluded in 360 of 360 epochs of the run (1,077 outlier lines in all). Nothing that could re-anchor the state
   is left in.
5. **The truth ionosphere file cannot correct it.** Its admission test (a cross-section of the file's corrections
   against the state, `NetworkIonoConstraint.cpp`) refuses G24 on every epoch because the state is 571 m away; G24
   never gets a first use (11 first uses and 1,877 rows, against 12 and 2,237 in the control) and no counter names the
   refusal (a refused first use is counted nowhere). Limit 2 of section 1, written before the runs, is wrong: on this
   bed the ionosphere does absorb the error, exactly the field's split state of reading A.
6. **c1hi: the integers are fixed on the split state.** By the end of the run G24 L1C is held at 571.45 m (variance
   2.8e-9 m²) with the ionosphere at 574.80 m; 280 held samples (j0) and 132 (j8) are off by half a cycle or more
   against truth, and the time under 10 cm is 33 min later than the control's. On G05 (c1lo) the same state lives
   until the satellite sets at 03:06:30; the position is not harmed, because G05 at 12 degrees is down-weighted and
   gone within six minutes.

The pre-registered expectation (the gross row excluded in later passes, the start within a few epochs of its control)
holds for the position of c1lo only. Failure mode (b) occurred in a stronger form than written: not a gross ambiguity
reset when its phase trips the test, but a split state that the test protects.

### 5.2 The code row under holds (c2lo, c2hi): excluded as expected; a held satellite loses every hold

On both satellites the worst-row rule excludes C1C and C2W in passes 2 and 3 of each of the three epochs (G29-G12 C1C
|s| 465 to 654), and the position moves by 4 mm (c2lo) and 2.9 cm at most (c2hi). On G25, a held satellite, the
Melbourne-Wubbena detector reads the code step as a slip of -1,092 wide-lane cycles at 04:15:00 and of +1,091 at
04:16:30; at 04:15:00 every hold leaves (resolver `HELDSET`, six satellites, cause `present`) and the count is back to
5 at 04:52:00. No held sample is off. The bar passes; the cost is 37 minutes without holds for one code row that the
post-fit rule had already excluded.

### 5.3 The 2 ms phase on an L1-only return (p3h, p3c)

- **p3h (holds).** At 04:15:00 the returning arc's ambiguity is seeded at -599,583 m and fits. At 04:15:30 the phase
  is normal and the L1C row steps by 599.6 km. The first pass spreads the step over the held state, and the post-fit
  rules then act on innocent satellites: the worst-row rule re-seeds the held G10 and G15 and the floating G29 from code
  (residuals of -274.5 m, +371.5 m and +13.2 m), and the coherent-pivot rule acts 30 times in the epoch and 49 by
  04:16:30 (control: 0), on G12, G25, G24, G23, G15 and G10 in turn. G32 itself only has its variance raised to 1e6 m² with its value kept at -599,592 m;
  at 04:16:00, with every other ambiguity reset, the pivot goes to G32 and the 3D error is 63.4 m. It is 3.7 m at
  04:17:00, 0.29 m at 04:19:00 and stays under 10 cm from 04:50:00 (control: at once). No held sample is off.
  Expected (the ambiguity reset by the worst-row rule) did not happen; the field's r4j failure is reproduced.
- **p3c (cold start).** At 03:00:30 the coherent-pivot rule resets G13 L1C, the satellite with the step (median
  residual -0.53 m), and the row is back at 03:01:00. The start is 2 minutes behind its control under 10 cm. Passes.
- **The jump test** reads two carriers and cannot act on an L1-only satellite: j8 equals j0 in both cases.

### 5.4 Verdict against the bar

Three cases fail: c1hi (time, held samples, state), c1lo (state) and p3h (state; peak 63 m). c2lo, c2hi and p3c
pass, c2hi with all holds lost for 37 minutes. The WLS seed's error does not exist on this path (section 1, limit 1).
The proposal for a gross-error test follows in section 6.

## 6. Proposal to the managing session: the smallest gross-error test (nothing built)

**Why the existing tests miss it.** Every test the reference user runs on these rows comes after the state has
absorbed them. The post-fit worst-row rule reads residuals of a state that the first pass moved (p3h: 49 actions on
innocent satellites). With a free slant ionosphere, it also takes the one clean band of a satellite whose range is off
on two bands (c1: C5Q first). The Melbourne-Wubbena detector reads a code step as a slip and drops every hold (c2hi).
The ionosphere file's admission test protects a split state (c1hi). The one pre-update screen,
`network.closed_loop.innovation_screen` (KEEP_OFF), tests rows one at a time, so it faces the same band question. Its
response reaches only the update, not the seed or the slip detector, which read the same epoch's code before it.

**Precedents read.** The network's gross line-of-sight screen (`include/network/qc/GrossLos.hpp`) uses three things:
- a row standardized by its own sigma, not a pooled one;
- a declaration only when at least two of the line of sight's code rows are over the bar (a range error is on every
  band at once; one band over the bar is that band's multipath);
- at a cold start, an absolute bound of 12 m on post-fit code, against a clean maximum of 6.7 m (field) and 4.9 m
  (sim).

The user's ionosphere-file admission (`src/core/realtime/NetworkIonoConstraint.cpp`) already holds a median-centred
cross-section between satellites, with the centre's variance at pi/2 times the median variance over n.

**Statistic.** Before the slip detectors, the clock seed and the update (with the measurement-set conditioning, after
`computeModels`), for each satellite s of a constellation:
- take its code prefit residuals u_sb = observed minus modelled, at the predicted state, band by band;
- form its range estimate d_s, the median of u_sb over its code bands (the mean for two bands, with both bands
  required over the bar, as the network's two-row rule);
- compute T_s = |d_s - med_j d_j| / sqrt(sigma_s^2 + sigma_c^2), where:
  - sigma_s^2 is the prefit variance of d_s from H P H^T + R (it carries the predicted position's spread: 54.8 m at
    the first epoch on this bed);
  - sigma_c^2 = (pi/2) median_j(sigma_j^2) / n is the centre's variance.

  The centre removes the receiver clock and every other common part, so the test needs no clock state and holds on
  the single-differenced path.

**Null distribution.** With no gross range error and the stated model, T_s is approximately |N(0,1)|. The
cross-section and its centre are the same approximation as the ionosphere-file admission. Heavier tails (multipath at
low elevation) make the null optimistic, so the level is set on clean data first: the clean-population maximum of T_s
over the IAT field starts and the bed's controls, as the network's `cold_v_under_max_m` margin.

**Level.** alpha = 1e-6 two-sided per satellite-epoch (k = 4.89); about 7,000 tests in a 3 h bed run give an
expected 0.007 false declarations under the null. If the clean maximum is above 4.89, k is set above it with a stated
margin. The cases here sit far above any such k:
- c1hi at 03:00:00: d = 941 m against sigma near 55 m, T about 17;
- c1 from the second epoch, and c2: sigma under 1 m, T in the hundreds.

**Abstention.** If more than a quarter of a constellation's satellites are over k, the prior is wrong (position or
clock), not the satellites. The test then declares none of them and counts the epoch, as the network's station-fault
rule and the existing screen's abstention do. A cold start without a usable a priori position therefore abstains
rather than taking good satellites.

**Response (both edges, standing invariant 7).**
- **Decoupling edge.** The satellite's code observations leave the epoch's measurement set before anything reads
  them: the update, the full-equation seed of a new satellite's ionosphere and ambiguities (deferred to its first
  clean epoch) and the Melbourne-Wubbena detector. One drop at one place covers c1 (no split state is seeded) and
  c2hi (no false slip, no lost holds). Event: satellite, d_s, T_s.
- **Re-coupling edge.** Re-tested on every epoch. The code returns on the first epoch under k, and a satellite whose
  seed was deferred is seeded then.
- **Closure identity:** declared = returned + lost + still out. The run-end counters are the on-path telemetry.

**The phase case (p3h).** The phase case is the same cross-section on the phase prefit (each satellite's L1C, the
one band every GPS satellite has). A satellite over k has its ambiguity re-floated before the update, through the
reset path of a first sighting. At 04:15:30 G32's L1C prefit is +599.6 km against a seed variance of 0.65 m², so
T is about 7e5, and G32 is re-floated before the held state is touched. A new ambiguity (large sigma) cannot trip,
which is correct: it has no prior to contradict. The code half and the phase half are one test on two observation
kinds. The phase half could be left for a second step if the managing session wants the smallest change first. The
code half alone repairs c1lo, c1hi and c2hi; p3h needs the phase half.

**Placement (the decision tree of CLAUDE.md).** This is measurement-set conditioning before the slip detectors, so
`RealTimeEnginePrepare.cpp`, beside `dropUnrecorded`. The arithmetic goes in a pure function with its counters,
default off and byte-identical when off.

**Cheaper reading first (a run, not a build).** The existing pre-update screen can be read on these six cases with
its key on (`network.closed_loop.innovation_screen`). That shows whether a row-wise conditional test, without the
band rule and the seed and slip-detector reach, already repairs any of them.

**Adjacent findings (follow-ups, not part of this test).**
1. A Melbourne-Wubbena slip of one held satellite takes every hold with it (c2hi, `HELDSET` cause `present` on six
   satellites).
2. The slip reset re-seeds a satellite's ambiguities but keeps its ionosphere state, so a split ionosphere survives
   the reset (c1).
3. The ionosphere file counts no refused first use. A satellite the admission test refuses from its first epoch is
   invisible at run end (standing invariant 4).

## 7. The managing session's four points, the existing screen and the hold loss, 2026-12-04

The managing session accepted sections 5 and 6 and asked for the following before the build: four points from
disk, the run of the existing pre-update screen, and one line on the hold loss of c2hi. Tools in
`runs_gps/_user/dfg/`:
- `ugr_rinex_census.py`, `ugr_census_split.py` and `ugr_census_cl.py`: the raw census, with outputs `*_out.txt`;
- `ugr_grade.py --is` and `--j0`: the grader, with outputs `ugr_grade_is_out.txt` and `ugr_grade_p4_out.txt`.

### 7.1 The field's gross rows are one pattern: an arc's first epoch, code and phase together, a whole number of milliseconds

Read from the raw RINEX:
- **145 arht G24 at 04:25:30 (the satellite's first epoch).** It has one band, C1C, at 1,145,102.8 m: 80.000 ms
  (23,983,370 m) short of its range. Code minus phase is -0.3 m, so the phase is short by the same amount. At
  04:26:00 both C1C and C2W are normal (code minus phase -0.5 m and +1.1 m).
- **The 941 m, 907 m and 403 m of reading A** are first-pass post-fit residuals of a state that took the 80 ms. They
  are not raw row errors.
- **WUH2 G13 (143 at 05:44:00, 145 at 05:32:30).** It returns after a gap with L1 only. C1C is 3 ms and 2 ms short,
  and code minus phase is normal (-4.4 m and -0.8 m), so the code and phase are short together. Reading A recorded
  only the phase.

So no injected case of section 5 matched the field: c1 and c2 put a code error on two bands, and p3 a phase error
alone. Two field-pattern cases were added (j0, priority 06): C1C and L1C both 2 ms short at the return epoch.

| case | 3D at the epoch (control) | peak to +30 min (control) | stays < 10 cm (control) | holds before / fewest | held off | state after the row | bar |
|---|---|---|---|---|---|---|---|
| p4h G32 return, holds | 0.021 (0.021) | 0.074 (0.051) | +0 (+0) | 4 / 2 | 0 (3,921) | ambiguity -299,808 m and ionosphere -299,795 m (variance 8,464 m²) to the end of the run, 209 epochs; G32's C1C excluded on every epoch (212 outlier lines) | **fails** (state) |
| p4c G13, first epoch | 2.692 (0.415) | 2.692 (0.752) | +35m00s (+33m00s) | none | 0 (5,578) | none | passes |

In p4h the worst-row rule also re-seeds the held G10 and G23 at 04:15:30, as in p3h.

### 7.2 Point 1: the ionosphere at a first sighting

**Choice: d_s is the satellite's range estimate from its own code bands with its ionosphere free.** This is the
least-squares fit of u_sb = rho_s + mu_b I_s (mu_b = f1²/f_b²) over the satellite's code bands:
- with two bands it is the ionosphere-free combination;
- with three, the minimum-variance one.

A range error on every band passes through with coefficient 1, while the slant delay does not enter at all. The rule
is the same at a first sighting and later, and needs no ionosphere state. The cost is noise: the standard deviation
from code alone is 0.89 m for L1/L2 and 0.76 m for L1/L2/L5, at 0.3 m a band.

- **sigma_s^2** is the range estimate's variance from R, plus the predicted geometry's term a_s^T P a_s, plus the
  centre's variance (section 6).
- **A satellite with one band** (the field's rows: L1 only at the epoch) has no ionosphere-free combination. Its d_s
  is its one prefit, and sigma_s^2 carries the satellite's ionosphere variance: the state's if it has one, the
  filter's initial value if not (`filter.initial_std.ionosphere` 5 m on this bed). With one band the power at the
  first epoch is set by that prior. If it under-states a low-elevation slant delay of the day, a clean single-band
  satellite can trip, so the prior's adequacy is part of the validation (7.5).
- **c1 at 03:00:00, re-derived.** The injected (+941, +941, 0) m on (C1C, C2W, C5Q) gives a range estimate of
  +1,851 m and an ionosphere of -827 m. With the position's 54.8 m, T is 33.7 at 12 degrees and 33.8 at 58 degrees
  (section 6 said about 17, from 941 m). From the second epoch (geometry sd about 1 m) T is 486 (12 degrees) and
  1,376 (58 degrees).
- **The field rows.** Single band, with the 5 m prior and the first epoch's 54.8 m:
  - ARHT 80 ms: T = 4.4e5;
  - WUH2 2 ms: T = 1.1e4.

### 7.3 Point 2: one band off

The coefficient of a one-band error d in the range estimate is:

| satellite | C1C | C2W | C5Q |
|---|---|---|---|
| two bands (L1/L2) | +2.546 d | -1.546 d | - |
| three bands (L1/L2/L5) | +2.327 d | -0.360 d | -0.967 d |

The median over bands of section 6 is withdrawn: it ignores one band of three. The ionosphere-free estimate sees
every one-band error, amplified on L1 and attenuated on L2 of a three-band satellite. For that weak case, the three-
band satellite carries one redundancy inside its own fit: the fit residuals are -0.109 d, +0.589 d and -0.480 d. That
residual is free of position and clock (the satellite's own bands only), so a second statistic, its 1-degree-of-
freedom chi-square against R alone, sees a one-band error of a few metres even at a cold start.

Smallest detectable one-band error at k = 4.89:

| case | first epoch (geometry 54.8 m) | under holds |
|---|---|---|
| two-band C1C | 105 m | about 2 to 8 m (58 to 12 degrees) |
| two-band C2W | 173 m | about 3 to 14 m |
| three-band C2W, range estimate only | 745 m | 12 to 50 m |
| three-band C2W, with the fit residual | 2 to 9 m | 2 to 9 m |

The field rows of reading A are all single-band at the epoch (7.1), so the band question does not arise for them.
The raw census (7.5) finds 16 single-band code steps of 28 to 116 m. None is on a band and satellite the engine used.

### 7.4 Point 3: the level

Accepted. The level stays alpha = 1e-6 two-sided per satellite-epoch, k = 4.89, and is not tuned. The null's scale
is the larger of the stated sigma_s and the epoch's robust spread of the range estimates about their median
(1.4826 times the MAD over the constellation's satellites). The clean population validates; it does not calibrate.

### 7.5 Point 4: the validation from disk

**The statistic cannot be computed from the traces on disk.** On the single-differenced user,
`closed_loop_sat_trace.csv` writes its innovation and residual columns blank by design: `RealTimeEngineSsrDiag.cpp`
skips rows labelled as satellite pairs, and the user's rows are all single differences. The counts of filled
`innov_code_m`, `innov_phase_m`, `res_code_m` and `res_phase_m` are 0 of 8,072 rows (145 arht), 0 of 6,487
(143 wuh2) and 0 of 8,889 (bed control).
- The count of declarations at the stated level needs the statistic itself. It comes from a measure mode of the
  build (the statistic traced per satellite-epoch, acting on nothing), run over the 85 starts and the controls before
  the act mode is graded. Undifferenced prefits per satellite (before the single difference) are what the test reads,
  so that trace writes the column the validation needs.
- Without that, disk gives a model-free census of the raw observations in each start's window
  (`ugr_rinex_census.py`): 86 runs (85 starts and the bed control), 1,153,070 satellite-band-epochs.

| class | events | where | what the test does |
|---|---|---|---|
| receiver clock steps of 1 ms (every satellite and band at one epoch) | CEDU 8 to 10 epochs on each of 5 days; UTQI 2 on each of 4 days | | common mode: the median centre removes it, nothing declared |
| whole-millisecond rows on one satellite, all at an arc's first epoch (9) | ARHT 80 ms: 143 G10 03:28:30, 145 G10 03:20:00, 145 G17 04:10:00, **145 G24 04:25:30**, 147 G02 03:04:30, all C1C only; WUH2 **145 G13 05:32:30** 2 ms, C1C only (143 G13 05:44:00 3 ms is a two-epoch arc, read by hand); 1 ms: 144 utqi G29 (3 bands), 145 badg G13 (C1C), 145 utqi G30 (4 bands) | engine row: only 145 arht G24 (10.2 degrees) and 145 wuh2 G13 (19.2 degrees); the others have no engine row there (below the elevation mask) | declared (T 1e4 to 4e5); the known gross rows are among them |
| single-band code steps of 28 to 116 m (16) | ARHT G20 and G21 (C2X, C5X), 147 arht G08 C2X, 144 utqi G19 C2W +115.7 m, 144 and 145 bake G07 C1C -49.6 and -27.9 m | no engine row, or a band the user does not use (C2X, C5X) | would be declared if the engine used them |
| single-band phase steps of 30 to 70 m (42; slips of 150 to 370 cycles) | spread over stations | | phase half: re-float (the slip detectors' response) |
| bed control | none | | |

The census bounds what the test can meet on these 85 starts. Every gross row the engine used is a first epoch on one
band, and nothing else of metres or more reaches the engine's bands. The false-declaration count at k = 4.89 stays
open until the measure mode runs.

### 7.6 The response, revised by 7.1

A satellite with no ambiguity state yet (a first sighting, or a return after a gap) that is declared leaves the epoch
whole, code and phase. Its phase would otherwise seed an ambiguity on the predicted geometry, carrying the
millisecond (p3h, p4h). It is seeded at its first clean epoch.

A satellite with carried ambiguities that is declared loses its code rows only. The phase half re-floats an ambiguity
whose phase prefit trips.

With this rule the code half alone covers every field row and p4h, p4c, c1lo, c1hi and c2hi. The phase half is needed
only for a phase-only step (p3h), which the census did not find among the engine's satellites.

### 7.7 The existing pre-update screen on the six cases (point 5)

`network.closed_loop.innovation_screen` true on the nine arms `_rap_ugr_<case>_is` (the six cases and their three
controls), j0, priority 06, every run exit 0.
- **The screen never tests a row on this path.** Its run-end line reads "epochs 0 / eligible rows 0 ... skipped calls
  360": the size check of `RealTimeEngine::evaluateInnovationScreen_` (H's columns against P) fails on the
  single-differenced rows on every epoch.
- Every trace is byte-identical to j0.
- The reading is therefore not "the row-wise test repairs nothing" but "the row-wise test is inert on the reference
  user" (standing invariant 4). It stays KEEP_OFF.

### 7.8 The hold loss of c2hi (point 6)

At 04:14:30 and 04:15:00 the integer search's reference satellite is G25 (`CLFRAC`/`WLBRANCH ... sat_ref=G25`), while
the single-difference pivot is G12. The Melbourne-Wubbena reset of G25 at 04:15:00 removes the reference of every held
pair: `HELDSET ... leave cause=present` on all six. The search-pair key (the pivot as the search reference) removes
this cause. In c2hi the code half also removes the trigger, since the detector never sees the gross code.

### 7.9 The adjacent findings with the test in place

1. **One held satellite's slip takes every hold.** It remains for real slips, so the search-pair key is the remedy
   (7.8).
2. **The slip reset keeps the ionosphere state.** It no longer arises from a gross code row: the satellite is not
   seeded from it. It still matters for a split that enters another way (a row under k, or a phase-half re-float that
   resets the ambiguity and keeps the ionosphere: p4h shows a 300 km ionosphere and ambiguity pair kept for 209
   epochs). It is lower in priority than the test.
3. **A refused first use of the ionosphere file is counted nowhere.** This is unchanged by the test: run-end
   telemetry (standing invariant 4).

## 8. The build and its runs, pre-registered 2026-12-04 (before the runs)

The managing session gave the build its go on sections 6 and 7 (one key, default off, a measure mode before the act
mode, the code half acting and the phase half measured only). This section records what was built, two corrections
to section 7 found while building, and the readings and expected values of runs a to d, written before any of them.

### 8.1 The build

Branch `user/gross-test-2026-12-04` (worktree `D:/GnssProcessorSupport/worktrees/ugr`), commit ac5c56e on
`int/2026-12-01` at ac99799; local only, nothing pushed or merged.
- **Key.** `network.closed_loop.gross_row_test` = `off` (default), `measure` or `act`, derived into the consumer as
  `processing.gross_row_test`; any other value reads as off. Ledger row UNVALIDATED, default off.
- **Arithmetic** (`realtime/GrossRowTest`, a pure function with its counters and the episode ledger): per satellite
  of a CDMA constellation (GLONASS is not tested), the first code signal of each frequency digit; prefit = observed
  minus modelled minus the stream code bias, asked with the apply site's own age test; the range estimate is the
  weighted least-squares fit of rho + mu_b I over the bands; the centre is the median over the constellation's
  multi-band satellites (all satellites when fewer than three have two bands); sigma_s^2 = the range estimate's
  variance from the row variances + a^T P_pred a + the centre's variance; scale = max(sigma_s, 1.4826 MAD of the
  centre set). A single-band satellite uses its ionosphere state, or the initial ionosphere variance (5 m) without
  one. With three or more bands the band-fit residual (the n_b - 2 combinations orthogonal to (1, mu_b)) is centred
  component by component by the median over the satellites with the same band set (at least three; fewer and it is
  not tested), its covariance from the row variances plus the centre's, each diagonal raised to the component's
  robust spread where larger; chi-square at alpha 1e-6 (23.928, 27.631, 30.665, 33.377 for 1 to 4 degrees of
  freedom, from the exact tail). Abstention above a quarter of the tested satellites; fewer than four satellites with
  a code prefit, not tested.
- **The receiver's code biases between bands.** The residual is centred (the managing session's point 3); the range
  estimate is centred over the multi-band satellites, whose ionosphere-free receiver bias is common. A single-band
  satellite carries the receiver's L1 code bias, not the ionosphere-free one: the difference (about 1.5 times the
  receiver's L1-L2 code bias) is not removed and falls under the 5 m ionosphere prior (times mu). If the measure mode
  declares clean single-band satellites, this is the first suspect.
- **Phase half** (measured only): the L1 phase prefit minus the stream phase bias, the carried ambiguity and the phase
  colour (when carried), plus mu_1 times the ionosphere state; tested only with an ambiguity and an ionosphere state;
  the variance adds the states' variances and the geometry, correlations ignored; the same median cross-section and
  abstention.
- **Seam** `RealTimeEngine::testGrossRows_` (`RealTimeEnginePrepare.cpp`), right after `dropUnrecorded`, before the
  seed, the slip detectors and the update. Act mode: a declared satellite without an ambiguity state is erased from
  the epoch (the model then seeds nothing from it); one with carried ambiguities loses every code observable,
  `raw_observed` included (the detectors that read it). Episode edges logged in `rt_engine.log` ("Gross-row test:");
  the run-end block at the three summary tails with the closure. Trace `logs/gross_row_test.csv`, one row per
  satellite-epoch, opened only with the key on.
- **Unit tests** `tests/test_gross_row_test.cpp`, 14 cases: the modes, the critical values, the one-band coefficients
  of 7.3, the null's level (400,000 clean satellite-epochs, two- and three-band, the three-band ones with a common
  receiver bias of 0, +3 and -4 m by band: at most 4 over either bar), the centring across that bias, one band off on
  two and on three bands, a whole millisecond on every band, the single-band satellite with and without the field's
  2 ms, the abstention at 2 and 3 of 8, too few, constellations apart, the phase half, the episode closure. Passed in
  a standalone compile of the two files; the suite's line in the build follows with the results.
- **Same branch:** a dated note on the ledger row of `network.closed_loop.innovation_screen` (inert on the
  single-differenced user, section 7.7, verdict KEEP_OFF).

### 8.2 Two corrections to section 7, found while building

**The predicted position carries 54.8 m at every epoch, not only the first.** The users' arms set
`filter.process_noise.position_q` 100 m^2/s without a velocity state, so the prediction adds 3,000 m^2 (sd 54.8 m) to
the position variance at every 30 s epoch, and a^T P_pred a is at least that at every epoch. Corrected:
- 7.2, c1: T is about 33.7 (12 degrees) and 33.8 (58 degrees) at every epoch of the row; the "486 and 1,376 from the
  second epoch" assumed a geometry of about 1 m and is withdrawn.
- 7.3: the "under holds" column of the range estimate equals the first-epoch column (two-band C1C 105 m, two-band C2W
  173 m, three-band C2W 745 m); the fit residual's 2 to 9 m is position-free and stands. The robust spread only
  raises the scale. On this posture the range statistic sees rows of about 100 m and more, the residual one-band rows
  of metres on three-band satellites; the field's rows (whole milliseconds, 300 km and more) and every case of
  section 2 are far above both.

**The order's control was run on m1204r4.** `agu3_r4c` (85 starts) is identical to `agu3_rpbx` and was run on
`gnss_processor_m1204r4.exe` (dcc0d5b24c7382ea); the build sits on round 5 (ac99799, the source of
`gnss_processor_m1204r5.exe`). Run a therefore also compares m1204r5 with `agu3_r4c` at its field start, so a
difference in run b can be laid to round 5 or to the measure mode.

### 8.3 Readings and expected values (runs at priority 06, engine `gnss_processor_ugr1.exe` from ac5c56e)

**a. Off.** Two arms with the key absent, each on ugr1 and on m1204r5: the field start `145_arht` (copy of
`agu3_r4c_145_arht`) and the bed control (copy of `ugr_clean_j0`). Reading: every file under `logs/` and the products
compared byte for byte, spdlog files after stripping the wall-clock prefix. Expected: identical. Also m1204r5 against
`agu3_r4c_145_arht` (expected identical; if not, round 5 moves that start and run b's control is the round-5 off arm).

**b. Measure.** The key `measure` on the 85 starts (copies of `agu3_r4c`, tags `ugr_m_<doy>_<site>`), on the bed's
three controls (clean, p3hc, p3cc) and its eight cases (c1lo, c1hi, c2lo, c2hi, p3h, p3c, p4h, p4c; j0). Identity: every
file but `gross_row_test.csv` and the new `rt_engine.log` lines identical to the control (`agu3_r4c`, or the round-5
off arm under a; the bed arms against `ugr_<case>_j0` with the same proviso). Readings:
1. Declarations at the stated level, by class. The census's whole-millisecond rows that reach the engine: 145 arht G24
   04:25:30 and 145 wuh2 G13 05:32:30, expected declared (T of order 1e4 to 4e5); 143 wuh2 G13 05:44:00 (the two-epoch
   arc) expected declared if the engine has a row there. Every other declaration listed with its start, satellite,
   epoch, elevation, bands, the size (offset in metres and milliseconds), the statistic that tripped, and what the
   engine did at that satellite and epoch (slip flags, post-fit exclusions, seed). Expected: none beyond those rows (the
   null's 1e-6 over about 3e5 satellite-epochs gives 0.3 expected false declarations).
2. Abstentions (constellation-epochs), with start and epoch. Expected: none, or only at a start's first epochs.
3. The single-band satellites' share of the tested satellite-epochs, and their declarations. Expected: a few per mille
   (first epochs and L1-only returns).
4. The phase half: its satellite-epochs over the bar, each beside the slip detectors' flags of the same satellite and
   epoch (MW, GF, jump test, LLI) and the census's 42 phase steps. Expected: over the bar where a detector flags or the
   census has a step; any over the bar without either listed.
5. The run-end closure: HOLDS on every run.
On the bed: c1lo and c1hi declared at 03:00:00 to 03:01:00 (G05, G24), c2lo and c2hi at 04:15:00 to 04:16:00 (G29, G25),
p4h and p4c at the injected epoch (G32, G13), nothing on the controls; p3h's code is clean, so its code half declares
nothing, and its phase half is expected over the bar at G32 04:15:00 if G32 still carries an ambiguity there.

**c. Act on the bed.** The eight cases and their three controls with the key `act`, graded with `ugr_grade.py`
against section 4's bar (the same control, same variant). Expected:
- c1lo, c1hi, c2hi and p4h pass: the satellite leaves the epoch whole at a cold start (c1, p4h after the gap, when
  the model pruned its ambiguity) or loses its code under holds (c2hi: no MW slip, so no hold lost);
- c2lo, p3c and p4c pass, as before;
- p3h stays as it is (the phase half does not act);
- the controls identical to their measure arms but for the new trace's action column (nothing declared).
Risk named before the run: if G32 in p4h still carries an ambiguity at its return, the response is the code-only
branch, the 2 ms phase seeds into the carried ambiguity and p4h stays a failure (then the phase half is needed for it).

**d. Act on the 85 starts,** only if b declares nothing beyond the census's whole-millisecond rows; then both rows are
reported (the 85-start table of the reference user: 3D median by hour, hold share, against `agu3_r4c`). If b declares
anything else, the runs stop after b and c, and the report says the null is the question, not the test.

## 9. Results of runs a to d, 2026-12-04 (engine `gnss_processor_ugr1.exe`, sha256[:16] 2e4b544a978fd444)

Engine: branch `user/gross-test-2026-12-04` at ac5c56e, unity Release, one build ticket at priority 07. Suite (Debug
unity, six shards, `runs_gps/_user/dfg/ugr1_suite/`): 5,579 cases in 783 suites, 5,485 passed, 94 skipped, 0 failed,
879 s wall; the 14 cases of `GrossRowTest` among the passed. Every run below exit 0. Tools in `runs_gps/_user/dfg/`:
`make_ugr_runs.py` (arms), `ugr_ident.py` (identity), `ugr_measure.py` (b), `ugr_grade.py --x` (c),
`ugr_act_starts.py` (d); outputs `ugr_measure_starts_out.txt`, `ugr_measure_bed_out.txt`, `ugr_grade_x_out.txt`,
`ugr_act_starts_out.txt`.

### 9.1 a. Off: identical

Every file under `logs/` identical once two wall-clock readings are masked (the seconds of the backlog warning, the
RINEX parse time); no products file on these arms:
- ugr1 off against m1204r5 at `145_arht` and at the bed control: identical;
- m1204r5 against `agu3_r4c_145_arht` (m1204r4): identical, so round 5 does not move this start and `agu3_r4c` stands as
  the control of b and d;
- ugr1 off against `ugr_clean_j0` (m1204r4): identical, so the j0 bed arms stand as the controls of b and c.

### 9.2 b. Measure

**Identity.** All 85 starts and all 11 bed arms identical to their controls in every file but the test's own
(`gross_row_test.csv` and its `rt_engine.log` lines).

**The 85 starts** (289,070 satellite-epochs, all tested; GPS L1/L2, so no satellite has three bands and the residual
is never tested; no abstention; closure HOLDS on 85 of 85). Six declarations, all of one class: a satellite's first
epoch or first two epochs on L1 only, code a whole number of milliseconds off.

| start | satellite | epoch | elevation | offset | T | ambiguity state | engine at that epoch (control) |
|---|---|---|---|---|---|---|---|
| 143 badg | G13 | 05:50:00 | 10.7 | +1.0000 ms | 4,985 | none | identification names G13 (T 89,876); 3D 2.0 cm |
| 143 wuh2 | G13 | 05:44:00 | 18.4 | -3.0000 ms | 14,957 | none | the known row (7.1) |
| 144 badg | G13 | 05:46:30 | 10.5 | +1.0000 ms | 4,985 | none | identification names G13 (T 89,875); 3D 1.9 cm |
| 144 badg | G13 | 05:47:00 | 10.3 | +1.0000 ms | 1,102 | seeded at 05:46:30 | identification names G13 (T 28.8); 3D 1.3 cm |
| 145 arht | G24 | 04:25:30 | 10.2 | -79.9998 ms | 405,423 | none | the known row (7.1) |
| 145 wuh2 | G13 | 05:32:30 | 19.2 | -2.0000 ms | 9,971 | none | the known row (7.1) |

The two BADG rows are not in the raw census's list (7.5): each sits next to a gap longer than the census's 30 s
continuity rule (143: 05:50:00 then 05:51:00; 144: 05:46:30 and 05:47:00 then 05:50:30). Read by hand from the RINEX,
C1C is 1 ms long at those epochs and normal at the next arc. They are of the census's whole-millisecond class.
Nothing else is declared. The largest undeclared range statistic of any start is 0.61: with the predicted position's
54.8 m in every sigma (8.2) the range statistic's null sits far inside the bar, so on this posture it is a test for
rows of about 100 m and more.

Single-band satellite-epochs: 3,271 of 289,070 (1.13 %), 6 declared (the six rows above).

Phase half: 286,689 satellite-epochs tested, 3 over the bar, each at the epoch after a declared first-epoch row
(143 wuh2 G13 05:44:30, 145 arht G24 04:26:00, 145 wuh2 G13 05:33:00), where the control seeded the ambiguity from the
millisecond-short phase and the next phase is normal (d of 0.6 to 24,000 km). At the two WUH2 epochs the engine's
identification rule re-seeds the ambiguity in the same epoch; at 145 arht G24 04:26:00 no detector acts (the epoch of
reading A's 941 m post-fit residual). No phase-half declaration without a gross row before it.

**The bed** (11 arms; 32,563 satellite-epochs; no abstention; closure HOLDS on 11 of 11):
- c1lo, c1hi: G05 and G24 declared at 03:00:00 to 03:01:00 (range T 16.8 at the first epoch, 30.9 after; residual
  6,800 to 34,000 times its bar); c2lo, c2hi: G29 and G25 at 04:15:00 to 04:16:00 (T 30.9); p4c: G13 at 03:00:00
  (2 ms, T 5,386); p4h: G32 at 04:15:00 (2 ms, T 9,858) and then at every epoch to the end of the run (208 more),
  offset +1 ms: in measure mode the control's split state (ionosphere -299,795 m, section 7.1) is kept and the range
  estimate of the single-band G32 subtracts it. p3h, p3hc, p3cc, clean: no row of the injected kind.
- One declaration outside the injected rows, in 8 of the 11 arms (the same base RINEX): G28 at 05:30:30, 21 degrees,
  the band-fit residual at 1.01 times its bar (chi-square 24.26 against 23.93; 0.89 times in the three arms where
  G32's state changes the group's centre). The three-band fit's L5 misfit is -7.1 m at that epoch and -2.5 to +2.4 m
  at the 14 epochs around it. Over the 2,963 residual tests of the clean arm the statistic is conservative in its
  body (mean 0.67; 2.9 % over the 5 % point, 0.64 % over the 1 % point) and has this one value far in the tail (the
  next is 11.3). Its cause (a fixture tail or the code model) is not established.
- Phase half: 5 over the bar, each the epoch after a declared or injected first-epoch row (p3c, p3h twice, p4c, p4h).

### 9.3 c. Act on the bed, against section 4's bar

| case | 3D at the epoch (control) | peak to +30 min (control) | stays < 10 cm (control) | holds before / fewest | held off | ambiguity differs >= 1 m after the row | bar (j0 before) |
|---|---|---|---|---|---|---|---|
| c1lo | 0.195 (0.675) | 0.831 (0.904) | +20m00s (+20m30s) | 0 / 0 | 0 (4,803) | 0 epochs | passes (failed: state) |
| c1hi | 3.081 (0.675) | 3.081 (0.904) | +21m30s (+20m30s) | 0 / 0 | 0 (4,803) | 0 epochs | passes (failed: time, held, state) |
| c2lo | 0.006 (0.007) | 0.046 (0.046) | +0 (+0) | 5 / 5 | 0 (4,803) | 0 | passes (passed) |
| c2hi | 0.007 (0.007) | 0.046 (0.046) | +0 (+0) | 5 / 5 | 0 (4,803) | 0 | passes, no hold lost (passed, all holds lost 37 min) |
| p3h | 0.021 (0.021) | 63.407 (0.051) | +35m00s (+0) | 4 / 0 | 0 (2,325) | 7 epochs, 599,595 m | fails as before (the phase half does not act) |
| p3c | 0.415 (0.415) | 0.778 (0.752) | +35m00s (+33m00s) | 0 / 0 | 0 (5,563) | 0 | passes (passed) |
| p4h | 0.021 (0.021) | 0.051 (0.051) | +0 (+0) | 4 / 4 | 0 (4,143) | 1 epoch, 1.0 m (04:15:30, the clean seed) | passes (failed: state) |
| p4c | 2.345 (0.415) | 2.345 (0.752) | +33m00s (+33m00s) | 0 / 0 | 0 (5,233) | 0 | passes (passed) |

Controls are the act arms of clean, p3hc and p3cc. Actions: c1lo and c1hi the satellite whole at 03:00:00, 03:00:30 and
03:01:00 (no ambiguity state at any of the three, since none was seeded); c2lo and c2hi the code out at 04:15:00 to
04:16:00; p4h and p4c the satellite whole at the injected epoch (G32 had no ambiguity state at its return: the
pre-registered risk did not occur). Every pre-registered expectation holds. c1hi's 3.08 m at 03:00:00 is the first
epoch without G24 (j0 3.06 m); the start is 1 min behind its control. The G28 declaration acts too (code out at
05:30:30) in every arm where it is declared: the controls clean and p3cc move by at most 0.1 mm in 3D afterwards and no
hold changes. Closure HOLDS on 11 of 11.

### 9.4 d. Act on the 85 starts

Run because b declared only rows of the census's whole-millisecond class (9.2; the two BADG rows are of that class,
missed by the census's continuity rule, which is stated here as the reading behind the decision).

80 starts without an action: identical to `agu3_r4c` in every file but the test's own. Five starts act (the
satellite whole at each declared epoch):

| start | actions | 3D median by hour 1 to 3 (control) | hold share after minute 60 | largest change of 3D |
|---|---|---|---|---|
| 143 badg | G13 05:50:00 | 0.130 0.016 0.021 (same) | 99.6 % (99.6 %) | 0.00 cm |
| 143 wuh2 | G13 05:44:00 | 0.268 0.110 0.077 (same) | 32.5 % (32.5 %) | 0.00 cm |
| 144 badg | G13 05:46:30, 05:47:00 | 0.123 0.030 0.018 (same) | 100 % (100 %) | 0.02 cm |
| 145 arht | G24 04:25:30 | 0.028 0.009 0.007 (0.028 0.010 0.007) | 100 % (100 %) | -8.7 cm at 04:26:00 (0.004 against 0.091 m), 4 epochs 1 cm or more, all lower |
| 145 wuh2 | G13 05:32:30 | 0.207 0.042 0.062 (0.207 0.042 0.061) | 100 % (100 %) | 18 epochs 1 cm or more, mixed in sign; the later 0.5 m episode (05:38:30, card GL5C's case that the jump test removes) stays, its peak 0.516 against 0.581 m, 21 against 22 epochs over 10 cm; one hold fewer on 45 epochs (05:34 to 05:56) |

The 85-start row: median of the hourly 3D medians 0.128, 0.0304, 0.0245 m against 0.128, 0.0304, 0.0245 m; median
hold share 95.0 % against 95.0 %. The test removes the 9 cm first-epoch error of reading A at 145 arht and leaves the
row of the reference user otherwise unchanged.

## 10. Correction to 9.2: the largest undeclared range statistic, 2026-12-04

The 0.61 of section 9.2 ("the largest undeclared range statistic of any start") is the largest of the first 30 of the
85 starts in the grader's output order (days 143 and 144 up to 144 scrz: G01 05:59:00, 17.4 degrees), read from a
truncated view of `runs_gps/_user/dfg/ugr_measure_starts_out.txt`. Over all 85 starts the largest undeclared range
statistic (column `T` of `gross_row_test.csv` over the rows with `declared` 0) is 0.77: 147 wuh2 G17 04:36:30,
17.4 degrees; the next are 0.75 (146 scrz G01 05:30:00) and 0.71 (145 scrz G01 05:33:30). The reading of 9.2 stands:
against the bar of 4.89 the null sits far inside it. The managing session found the 0.77 in its re-grade. Further
results of the test: the continuation card UGR2 (`UGR2-USER-GROSS-ROW-THREE-BAND.md`), opened because this file is at
the size bar.
