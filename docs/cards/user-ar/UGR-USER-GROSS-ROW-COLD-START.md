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
  runs).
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

**Outcome.** Pre-registered; no result yet.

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
