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
  runs); results and the proposal the same day, sections 5 and 6).
- **knobs / posture:** none new. The bed user's arm with the three identification keys off (the reference user's
  posture) and `estimation.cycle_slip.gf_jump_m` 0 or 8.
- **code:** none. Engine `gnss_processor_m1204r4.exe` (merge round 4, `int/2026-12-01` at 0296e63, sha256[:16]
  dcc0d5b24c7382ea). Tools in `runs_gps/_user/dfg/`: `inject_gross.py` (the injector), `make_ugr.py` (cases and arms),
  the grader named with the results.
- **run dirs:** `runs_gps/_rap_ugr_<case>_<j0|j8>`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 after card IAT section 8 (reading A: the
  rising G24 code at 145 arht 04:26:00, the 2 ms and 3 ms L1-only phase of G13 at WUH2 days 143 and 145; the author's
  rule that a cold start needs a gross-error fallback). Card IAT stands at the size bar, so this is its continuation
  for the gross row.

**Outcome.** Three of six cases fail the bar (section 5). One gross code row on two of three bands at a cold start seeds a split ionosphere and ambiguity state (570 m) that the clean code cannot undo. The worst-row rule takes the clean band first and then excludes every later code row of the satellite; on G24 at 58 degrees, integers are held on that state (280 held samples off) and the start is 33 min late. A 2 ms L1-only phase return under holds cascades through innocent satellites (peak 63 m). Under holds, code rows are excluded as expected, but a held satellite's false wide-lane slip drops every hold for 37 min. The jump test changes nothing. Section 6 proposes a pre-update satellite cross-section on code (and phase) prefits; nothing is built.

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
