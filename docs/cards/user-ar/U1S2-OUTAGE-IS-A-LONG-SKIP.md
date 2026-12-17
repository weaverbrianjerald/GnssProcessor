# U1S2: an outage is a long skip (the user's queue), the reactions across a gap, the carry to 10 minutes, the excursion key

**STATUS**

- **id:** U1S2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card U1S (`docs/cards/user-ar/U1S-USER-AT-ONE-SECOND-CADENCE-AND-CARRY.md`, at 52.8 KB;
  its sections 6.7 and 6.8). The managing session's ruling of 2026-12-17: a missed or withheld network epoch is never
  run, however long the network stays away; the first complete epoch runs over the whole gap. Built (the queue's
  outage state, `RunWithoutPair` and the mark `no_network` removed) and read at R8 and R20 on COVL and Oregon; the
  carry's error measured to 600 s; the key `processing.ssr_max_age_s` 20 graded against the excursions on a datum
  change. The cause of the three R20 failures (section 2): the wind-up accumulator restarts after 300 s and steps a
  satellite by whole cycles; the network answers that restart, the user does not.
- **dates in the text:** 2026-12-17 (ruling, build, runs, results, section 1; the cause, the pivot frame, the span table's scope, section 2)
- **knobs / posture:** no new key; `network.closed_loop.outage_after_s` bounds only the carry's output; nothing armed.
- **code:** branch `user/queue-long-skip-2026-12-17` from `int/2026-12-01` at 5e81c86 (f75df2c, 8fece63), worktree
  `D:/GnssProcessorSupport/worktrees/carry1s`; engine u1s10 in
  `D:/GnssProcessorSupport/gates/one_second_2026-12-16/exe/x64-Release/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_qs10` (the skip and the spans), `D:/GnssProcessorSupport/runs_qsk` (the
  key). Readers in `D:/GnssProcessorSupport/gates/one_second_2026-12-16/` (`qs_*.py`).
- **source:** the managing session's orders of 2026-12-17 (03:11, the ruling and its three points; the message on the
  excursion page, the key and its bars).

**Outcome.** Built; 0 integers different from the unbroken run at R8 and R20 (12 starts each), also in the pivot
frame. At 270 s the skip is clean. At 630 s three of 12 starts stay beyond three stated sigmas to the end of the run
(90 to 225 mm): the wind-up accumulator restarts after 300 s and steps a satellite high in the sky by one cycle on
both bands (the reference satellite at two of the three), which the network answers and the user does not (section
2). Not to be merged while that stands. The carry's own error is 11.4 mm rms at 600 s with CODE's clock file
interpolated (not valid for an outage in the field). The key takes the excursions on a datum change from 40 to 1 with
0 integers different; arming is the author's.

<!-- The text below is the record; results go under dated headings at its end. -->

## 1. Results of 2026-12-17

Ordered by the managing session on 2026-12-17 at 03:11, after card U1S section 6.7: "AN OUTAGE IS A LONG SKIP. A missed or withheld
network epoch is never run, however long it lasts." Branch `user/queue-long-skip-2026-12-17` from int 5e81c86
(f75df2c, the chain test's own logger; 8fece63, the rule); engine u1s10 (`exe/ENGINE.txt`: 7d869bea6911cd8a). The
branch `user/queue-outage-2026-12-17` (no wait in an outage, engine u1s9) is withdrawn. Gate folder files: `qs_*.py`,
`QS_KEY_FORECAST.md`; results `out/qs_events.txt`, `out/qs_spans.txt`, `out/qs_key_grade.txt`, `out/qs_key_detail.txt`,
`out/suite_qs1/`.

### 1.1 The rule

- The queue decides Run or Skip only. Missed, withheld, between and before the first complete epoch: skipped, however
  long; the first complete epoch runs over the whole gap (a resume, longest step counted). `RunWithoutPair`, the
  queue's outage state and counters, `setNetworkEpochWithoutPair`, the anchor field `without_pair` and the mark
  `no_network` are removed. `outage_after_s` bounds only the carry's output.
- Unchanged: under `network_epochs` the 1 s buffer folds the loss-of-lock flags of every skipped epoch into the next
  update (also when it trims). Under `every_epoch` a skipped epoch's flags are not kept (the drain's skip path returns
  for a user at the network's cadence only); found, not changed. At the five Oregon starts of 1.3 no loss-of-lock bit
  fell on a taken signal in the removed epochs.
- Evidence for the rule on round 34b's engine (reported by the round's preparing session): R8 run without the pair
  after 150 s makes `drop_unrecorded` drop every satellite; at the records' return 7 of 7 COVL starts are 60 to 695 mm
  off with no fix for minutes (`gates/merge_1217r34b/r34b_ev.json`).
- Tests: Release named tests 120 of 120; Debug suite 6,508 cases, 6,402 passed, 106 skipped, 0 failed; simulator
  selftest 99 of 99.

### 1.2 The user's gap rules (desk) and what reset at a resume (runs)

At a step longer than 1.5 times the measured spacing (`gap_detected`): the receiver clock is re-seeded from the
code, the geometry-free jump test and the three-carrier test drop their arcs (no slip declared). The MW detector's
arc ends past 120 s (`kDefaultMaxGapSeconds`, `MwArcState.hpp`), with a check of the new arc's first sample
(`mw_init_frac_threshold` 0.4) that can force an ambiguity reset; TurboEdit 1.5 intervals; EWL, GF, GRAPHIC and the
ionosphere variability monitor 120 s. In the 24 event runs of 1.3 none of these reset a hold (no "MW init suspicious"
line, no slip at a resume). What resets at a resume: a phase-bias counter that stepped in the gap (per satellite, the
counters are kept from update to update, so a step reaches the reaction as at 30 s), and the datum-change check.

**The datum-change check across a skip** (`reactToDatumChange_`, `datum_change_keep_holds`, armed in the Oregon and
COVL arms): its step is the correction's change less the change over the interval before, formed only when the two
intervals are equal. A change met at the first or second update after a skip has no step: every satellite of the
change is refused (`no_history`) and its ambiguities reset; two equal intervals after the gap keep a change again
(unit case `LongSkipReaction.ADatumChangeMetAfterASkipHasNoStepAndEverySatelliteIsRefused`). Seen in the runs at hour
18 (a Galileo change at epoch 3 of the gap): every satellite of the change refused, COVL and Oregon (6 of 6 at R8, 5 of
5 at R20). A mend (the drift scaled by
the ratio of the intervals) is not made: the managing session's decision.

### 1.3 R8 and R20 (point 1)

*(Annotation of 2026-12-17: the cause of the three R20 failures is the wind-up accumulator's restart, section 2.2; it replaces the attribution below.)*

Day 316, the event at start + 01:30, `epoch_wait_s` 90, U the unbroken control on the same engine; 7 COVL starts (1 s,
`network_epochs`) and 5 Oregon OGcb starts after their first lasting hold (03 cond, 06 ukia, 09 mcso, 15 oakr, 18
p381; 30 s, `every_epoch`).

| | R8 (270 s) | R20 (630 s) |
|---|---|---|
| held set before the gap equal to U's | 12 of 12 | 12 of 12 |
| integers different from U after the resume | 0 (57,357 compared) | 0 (48,121 compared) |
| starts with updates beyond 3 stated sigmas after the resume | 0 | 3, each to the end of the run (80 min) |
| largest error over its stated sigma, first 20 updates after the resume | 2.7 | 13.7 |
| U holds at the resume that the event run does not | satellites U fixed inside the gap (re-held 5 to 40 updates later); hour 18: the Galileo refusals (re-held after 28 updates on COVL, 5 on p381) | as R8, plus hour 18 not re-held to the end |

The three R20 failures: COVL 18 (first position 90 mm, stated 27.8 mm) and Oregon 18 p381 (101 mm, 27.3 mm), the
hour of the refusals; and COVL 21, where every hold is kept and the integers equal U's, but the first position is 225
mm off (stated 26.8 mm, height +220 mm), grows to 370 mm and is 265 mm 75 minutes later, while U stays within 5 to 14
mm. At that resume the held satellites' differenced phase innovations are 0.05 to 0.57 m and their post-fit phase
residuals 1.5 to 3 cm (stated 3 to 10 mm); the wet delay drifts 1 mm an update at a stated 3.6 mm; U's differenced
slant ionosphere moved 0.1 to 1.2 m over the gap, a Galileo reference change inside it included. The float states the
held phase relies on (slant ionosphere, wet delay) are not re-anchored after 630 s, and a position free at each epoch
takes the misfit. Cause not settled. The carry in the gap (COVL): positions for 120 s from the last anchor (largest
11.9 to 37.4 mm a start), then none (149 s at R8, 509 s at R20).

### 1.4 The carry's error to 10 minutes (point 3)

The span trace from 1 to 4, 6, 10 and 20 updates back (`network.closed_loop.carry.trace_spans`, measure only), the 14
COVL starts of days 316 and 318, from minute 60 (3,360 positions a span; 16 to 17 satellites in the solve at the
median, at least 12). The carry's own error is the carried position less the anchor's update (the anchor's error
cancels for a static receiver).

*(Annotation of 2026-12-17: valid with CODE's 30 s clock file interpolated through the span, not for an outage in the field; section 2.5.)*

| span | own error rms / p95 (mm) | own stated sigma, median (mm) | beyond 3 stated sigmas | whole position against the site, rms (mm) |
|---|---|---|---|---|
| 30 s | 4.4 / 7.7 | 4.8 | 0.0 % | 18.8 |
| 120 s | 7.2 / 13.3 | 8.2 | 0.1 % | 19.3 |
| 180 s | 8.2 / 14.5 | 9.8 | 0.1 % | 19.6 |
| 300 s | 9.3 / 16.8 | 12.4 | 0.0 % | 20.2 |
| 600 s | 11.4 / 21.0 | 17.3 | 0.1 % | 21.6 |

The stated sigma stays above the error out to 600 s; the whole position is never beyond 3 stated sigmas. On this
receiver (static, 17 satellites, continuous lock) the output could go on 10 minutes with an honest stated accuracy.
`outage_after_s` stays 120 s.

### 1.5 The excursion key: `processing.ssr_max_age_s` 20 (the managing session's point 2)

The one-epoch excursion on a datum change (EXCURSION_1217.md): the user applies the 30 s old record of a satellite that
has just left, on the datum before the change. The key reaches only the built-in user; the armed `drop_unrecorded`
asks the store at the model's own limit (30 s), so a 30 s old record counts as recorded. Forecast first
(`QS_KEY_FORECAST.md`, 04:09, before any run); runs: OGcb 98 (m1216r33, control `runs_oge`), OGb 98 with and 98 without
the key (m1216r33), COVL 14 (u1s8, control `runs_u1s8`); 308 of 308 exit 0.

| bar | OGb | OGcb | COVL |
|---|---|---|---|
| excursions on a datum change, control to key | 29 to 1 | 6 to 0 | 5 to 0 |
| integers different | 0 of 850,583 | 0 of 873,009 | 0 of 125,233 |
| first lasting hold, key less control | 0 at 92, 1 epoch at 5, -1 at 1 | 0 at 97, 1 epoch at 1 | 0 at 14 |
| settled 3D median (control, key) | 0.935, 0.895 and 1.090, 1.065 cm | 0.905, 0.890 and 1.100, 1.075 cm | 1.160, 1.160 and 1.605, 1.560 cm |
| satellite-epochs lost to a record missing for one epoch only | 0 | 0 | 0 |

The OGb excursion that remains (316 12 oakr, 13:42:00) is identical with and without the key (33.5 mm): another
cause. Holds the key does not hold while the control does: all at departures (the satellite dropped one epoch early)
or a single epoch of the whole set early in a run (3 starts). The forecast held. Arming is the author's.

## 2. Results of 2026-12-17, later (the cause of the R20 failures; the pivot frame; the scope of the span table)

Ordered by the managing session after section 1: read the three R20 failures (and all twelve) in the pivot frame,
find the cause; if it cannot be removed at its root, place a bound with R12 and R16; QS_KEY_RESULTS.md; the span
table's scope. Readers in the gate folder: `qs_pivot.py`, `qs_resume.py`, `qs_resume2.py`, `qs_windup.py`,
`qs_key_pivot.py`, `qs_key_float.py`; results `out/qs_pivot.txt`, `out/qs_windup.txt`, `out/qs_key_pivot.txt`.

### 2.1 The integers in the pivot frame

The rule of `gates/oregon_ge_2026-12-16/og_int_pairs_pivot.py`, applied to the event runs against U from the resume
on (that reader skips rows on different products files; the event products are U's with the gap's epochs taken out):
0 of 105,478 satellite-epoch-signals at another integer, free frame and pivot frame, at all 24 pairs, including the
three failures. Both rows had the same pivot at every compared epoch, except at hour 18, where the Galileo pivot
differs (event E32, U E03) and the frame comes from the event run's pivot held in U. The held ambiguity states are
equal; the 225 mm is not in them.

### 2.2 The cause: the wind-up accumulator restarts after 300 s, and the user keeps its holds through it

- **The mechanism (code).** `GnssCorrections::computePhaseWindUp` (accumulated mode) unwraps each epoch's angle
  against the previous one only while the step is under `estimation.phase_windup_max_gap_s` (300 s). Past it the
  accumulator restarts from the raw angle, which "applies an exact integer-cycle step to every signal of the
  satellite" (`corrections/WindUpGapBridge.hpp`), and records the restart in a ledger. Only the network reads that
  ledger (`network/slip/SlipQc.cpp`, the restart refloat of `network.cycle_slip.windup_restart_refloat`); the user
  has no response, and none of its slip detectors sees a model term. A skip of 270 s stays inside the horizon; one of
  630 s restarts every satellite.
- **The signature (traces).** With the same integers held, the same observations and the same corrections, a
  between-satellite geometry-free phase row of the event run and of U can differ only by the slant ionosphere and by
  a step of k cycles on both bands: k = (-(g - 1) dI - dGF) / (lambda_1 - lambda_2). Read for every satellite whose two
  bands are held in both runs on the same pivot, 30 and 60 minutes after the resume:

| starts | satellite-epochs read | stepped | stepped satellites (k) | 3D error at +30 / +60 min, event (U) |
|---|---|---|---|---|
| R8, 12 | 249 | 0 | none | as U's |
| R20, 9 that recovered | 196 | 0 | none | as U's |
| R20 COVL 18 | 4 and 4 | 4 and 1 | every GPS satellite -1.00 against the pivot G09 (G09 +1.00 against G07 at +60 min) | 139 (15), 116 (10) mm |
| R20 Oregon 18 p381 | 6 and 6 | 5 and 5 | every GPS satellite -1.00 / -1.01 against the pivot G09 | 147 (7), 162 (6) mm |
| R20 COVL 21 | 9 and 8 | 5 and 7 | G14 and G22 +1.00 against G30; every Galileo satellite -1.00 against the pivot E30; at +60 min (pivot G22) the four others -1.00 | 357 (16), 330 (10) mm |

  The steps are whole cycles to 0.01. The stepped satellites were high in the sky over the gap: G09 at 78 to 73 deg
  (COVL) and 82 to 76 deg (p381); G14 at 82 deg, G22 64 to 68 deg, E30 69 to 72 deg. There the wind-up of a static
  receiver turns fastest, and the accumulated angle had moved more than half a cycle since its arc began. When the
  stepped satellite is the reference satellite, every hold of its system is one cycle off. A step of one cycle on both
  bands leaves the wide lane, moves the ionosphere-free row by 0.107 m (GPS), and the geometry-free row by
  lambda_1 - lambda_2 (0.054 m GPS, 0.064 m Galileo). After 630 s the slant ionosphere states are loose enough to take
  most of the geometry-free part, and the moving user's position takes the ionosphere-free part. The post-fit phase
  residuals stay at 1 to 3 cm, and no hold is released (the release bound is 0.25 cycle).
- **What section 1 said that this replaces.** Section 1.3 gave two of the three failures to the datum-change check
  that refuses a change met over a skip (1.2). That refusal is real, and it resets the Galileo set at hour 18. But the
  position error of both hour-18 failures comes from the GPS pivot G09's wind-up step, and the third failure is the
  same mechanism, not an open question about the float states.
- **The same restart follows any data gap of over 300 s with continuous tracking** (no loss-of-lock bit), for every
  user with `accumulate_phase_windup`. Not exercised here.

### 2.3 The bound is not a data question

The bound the managing session named as the fallback (release the holds after a skip longer than N, N placed by R12
and R16) has its N in the code: the wind-up horizon, 300 s. Below it, the unwrap over the skip is right only while the
angle moves less than half a cycle. For a satellite passing near the zenith that can fail in less than 300 s, so R12
and R16 would place N for these 12 starts' geometry only. They are not run. Ways to remove the cause at its root, none
made (the wind-up horizon is a gap rule of the kind the managing session keeps for itself):
- **(a) Keep the accumulator walking through the skip.** The receiver's observations are there at every skipped
  epoch, and the wind-up needs only the geometry. Evaluating it for each satellite at each skipped network epoch keeps
  the unwrap step at 30 s, as in an unbroken run (a skip action in the drain; the waiting user only).
- **(b) The user's response to a restart (standing invariant 1).** Read the restart ledger, as the network does, and
  re-float the holds of a restarted satellite; a restart of the reference satellite re-floats its system. This is the
  backstop for a restart that (a) does not prevent: a gap in the data of over 300 s.
- **(c) The gap bridge** (`estimation.phase_windup_gap_bridge`, KEEP_OFF by the author's decision of 2026-10-31). It
  walks 300 to 900 s through virtual epochs from the orbit, but refuses a pass on which the angle turns a quarter of a cycle in half a step (near the
  receiver's zenith), and the three steps happened high in the sky. Not enough on its own.

### 2.4 The key in the pivot frame; `QS_KEY_RESULTS.md`

The key's 154 pairs (1.5) in the pivot frame: 0 of 1,565,455 satellite-epoch-signals at another integer, the same
pivot at every compared epoch (`out/qs_key_pivot.txt`). The epochs where the key run holds fewer satellites than its
control with the same satellites in view: 7 starts of 196 Oregon starts, one epoch each (two at 318 09 p381). At six
of them the whole set is float for that epoch, in the start's first 20 minutes; at 318 06 p381, after 70 minutes, 3
are held against 4. `QS_KEY_RESULTS.md` gives the arming table and the files an arming would touch. Its scope: the key
is safe only where the newest record at an update is always that epoch's own (the post-processed built-in user, or a
live user with the waiting queue). With a late record and no queue, the armed `drop_unrecorded` would drop every
satellite. The bar on one-epoch gaps passed only because the products never miss a record.

### 2.5 The span table's scope (1.4)

The span runs model the satellite clocks from CODE's 30 s clock file, interpolated through every span. A live user
has no such file. The table measures the carry with a precise a priori clock and is not valid for an outage in the
field. `outage_after_s` stays 120 s until the span error is measured on a broadcast a priori (the product of R2).
