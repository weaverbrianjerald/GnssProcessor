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
  satellite by whole cycles; the network answers that restart, the user does not. Section 3: the reference satellite
  around the gap (one cause), the datum-change check over unequal intervals, the accumulator's walk through a skipped
  network epoch and the user's response to a restart (built, read at R20, R60 and a receiver gap of 450 s). Both keys
  armed 2026-12-17 in the 14 reference files of the integer-fixing posture, by the author's words "Yes, all four":
  `processing.ssr_max_age_s` 20 and `estimation.cycle_slip.windup_restart_refloat`, for the built-in user (last heading).
- **dates in the text:** 2026-12-17 (ruling, build, runs, results, section 1; the cause, the pivot frame, the span table's scope, section 2; the reference satellite, the datum-change check over unequal intervals, the walk and the restart response, the proof runs, section 3); 2026-12-17 (both keys armed in the reference files, last heading)
- **knobs / posture:** `estimation.cycle_slip.windup_restart_refloat` (new in section 3.3, default off; on without the
  key wherever the waiting queue runs); `network.closed_loop.outage_after_s` bounds only the carry's output. Armed
  since 2026-12-17 in the 14 reference files of the integer-fixing posture: `processing.ssr_max_age_s` 20 and
  `estimation.cycle_slip.windup_restart_refloat` true (ledger ARMED; not the frozen and BeiDou lineages, not the live
  configurations).
- **code:** branch `user/queue-long-skip-2026-12-17` from `int/2026-12-01` at 5e81c86
  (f75df2c, 8fece63, 57ad165, 62dc8da, 05eda4d; int f6f24e3 merged at 7337f1e; fec648c; int 93eedba merged at
  578cd37; 6b860ca), worktree
  `D:/GnssProcessorSupport/worktrees/carry1s`; engines u1s10 (sections 1 and 2), u1s11 (3.2), u1s12 and u1s12b (3.3) in
  `D:/GnssProcessorSupport/gates/one_second_2026-12-16/exe/x64-Release/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_qs10` (the skip and the spans), `D:/GnssProcessorSupport/runs_qsk` (the
  key), `D:/GnssProcessorSupport/runs_qs12` (the walk and the response).
  Readers in `D:/GnssProcessorSupport/gates/one_second_2026-12-16/` (`qs_*.py`).
- **source:** the managing session's orders of 2026-12-17 (03:11, the ruling and its three points; the message on the
  excursion page, the key and its bars; the messages on the reference satellite and the mend of the datum-change
  check, and the GO for the walk and the response).

**Outcome.** Built; 0 integers different from the unbroken run at R8 and R20 (12 starts each), also in the pivot
frame. At 270 s the skip is clean. At 630 s three of 12 starts stay beyond three stated sigmas to the end of the run
(90 to 225 mm): the wind-up accumulator restarts after 300 s and steps a satellite high in the sky by one cycle on
both bands (the reference satellite at two of the three), which the network answers and the user did not (section
2). Answered in section 3.3: the accumulator walks through every skipped network epoch, and a restart re-floats its
satellite, a reference's restart its system (`estimation.cycle_slip.windup_restart_refloat`, on wherever the waiting
queue runs). R20 at 12 starts: 0 integers different, at most 18.2 mm from the unbroken run, the three failures 4 to
10 mm; R60 at four: at most 11 mm; the receiver's own gap of 450 s: without the response 2 of 4 off to the end, with
it all 4 back in 7.5 to 11 min. A datum change met over unequal intervals is tested with a drift scaled to the gap
(section 3.2). The carry's own error is 11.4 mm rms at 600 s with CODE's clock file
interpolated (not valid for an outage in the field). The key takes the excursions on a datum change from 40 to 1 with
0 integers different. Both keys armed 2026-12-17 in the reference files (the author's words).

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

## 3. Results of 2026-12-17, later still (the reference satellite around the gap; the datum-change check over unequal intervals; the wind-up walk and
the restart response)

Ordered by the managing session after section 2: (1) read first the reference satellite of the user's between-satellite
differences at the last update and at the resume, whether its state was carried, re-gauged or created anew, and what
the held pairs were re-expressed on; (2) "GO for the mend" of the datum-change check: "the step formed over unequal
intervals, the drift scaled by their ratio, its uncertainty grown with the gap", the unit case of 1.2 to keep the
holds, and past "the test's line" a refusal as today whose line "says which of the two it was". Readers in the gate
folder: `qs_pivots.py`, `qs_ident.py`, `qs_drift.py`, `qs_drift2.py`, `qs_drift3.py`; results `out/qs_pivots.txt`,
`out/qs_ident.txt`, `out/qs_drift.txt`, `out/qs_drift2.txt`, `out/qs_drift3.txt`.

### 3.1 The reference satellite around the gap: one cause

From the user's satellite trace (`sd_pivot`) and its log, the three R20 failures and the R8 starts of the same hours:

| start | system | reference at the last update | at the resume, event / U | its state | stepped by the restart |
|---|---|---|---|---|---|
| R20 COVL 18 | GPS | G09 (78 deg) | G09 / G09 | carried; no handover | G09: every GPS pair one cycle off |
| | Galileo | E03 | E32 / E03 | all 5 satellites refused by the datum check (no_history, 1.2) and reset; the reference chosen anew | not read (float) |
| R20 p381 18 | GPS | G09 (82 deg) | G09 / G09 | carried; no handover | G09: every GPS pair one cycle off |
| | Galileo | E03 | E32 / E03 | as at COVL (5 refused) | not read (float) |
| R20 COVL 21 | GPS | G30 (72 deg) | G30 / G30 | carried; no handover | G14 and G22, not the reference |
| | Galileo | E08 (48 deg) | E30 / E30 | handed over to E30 at the resume (U at 81420, inside the gap), E30's held state carried | E30: every Galileo pair one cycle off |
| R8 COVL 18, p381 18 | Galileo | E03 | E32 / E03 | the same refusal at the resume (6 refused) and reset | none; COVL fixed 10 of 22 again 6 minutes later |
| R8 COVL 21 | Galileo | E08 | E08 / E08 | carried; E30 30 minutes later in both | none |

- The held ambiguity states equal U's in the pivot frame at every compared epoch (2.1): no pair was re-expressed on a
  wrong reference, and no reference state was re-gauged or created at a hold. The reference appears in the failures
  because it is chosen high in the sky, where a static receiver's wind-up turns fastest, so the restart after 630 s
  steps it first; a step of the reference moves every pair of its system, a step of another satellite one pair.
- The Galileo change at hour 18 is the datum check's refusal, the same at R8's resume, where the run recovers. It
  makes Galileo float; it holds nothing wrong.
- What saw the step: the innovation identification at the resume update, in the three failures and in none of the 21
  other starts (nor in U at those epochs): T 53.9 (COVL 18), 64.2 (p381 18) and 91.8 (COVL 21) against 19.1 to 19.6,
  with no satellite clear. At COVL 18, 30 s later, it named G07 clear (T 22.4) and reset it, a satellite that did not
  step. The coherent pivot detector (the post-fit test of one offset on every pair of a reference) did not fire: it
  reads post-fit residuals, which the free position and the slant ionosphere bring to 1 to 3 cm.
- One cause, then: the wind-up restart of section 2.2. The pivot handling is right; it is the reference's own phase
  model that moved by a cycle.

### 3.2 The datum-change check over unequal intervals (built)

- **The rule.** Over two equal intervals the step is formed as before (the same branch and arithmetic). Over unequal
  ones, dt1 (this update) and dt2 (the one before), the drift of the interval before is scaled:
  step = (v1 - v0) - (v0 - v_1) dt1 / dt2. Its extra standard deviation against a step over 30 s and 30 s comes from
  a model of white noise s_w on each value and a random walk q of the drift,
  var = s_w^2 (1 + (1 + r)^2 + r^2) + (q / 3) (dt1^3 + dt1^2 dt2), r = dt1 / dt2 (`datumHoldExtraSigmaM`). The step's
  bound grows to hypot(0.03 m, 3 x extra). A step whose 3 x extra passes 0.03 m is not tested: the satellite is
  refused as `drift_over_line` (its own counter; its log line gives the two intervals and the uncertainty against
  the line). With 30 s before it, the line falls at about 350 s: a skip of 270 s (R8) is tested with a bound of
  37.8 mm, one of 630 s (R20) is refused as drift_over_line. A short interval after a long one carries no extra (the
  long interval's drift is the better) and keeps the 30 mm bound. The largest bound, 42.4 mm, stays under a quarter
  cycle of L1 (47.6 mm): a whole-cycle step of a satellite's phase bias is still refused.
- **The model, fitted to the products** (`qs_drift.py`; days 316 and 318, the user's and every other phase signal,
  residual of the step against its (constellation, signal) median, satellites with a phase counter change or a lone
  clock counter change left out): s_w 0.565 mm, q 3.96e-13 m^2/s^3.

| dt1 / dt2 (s) | 30 / 30 | 90 / 30 | 270 / 30 | 630 / 30 | 900 / 30 | 1800 / 30 | 30 / 270 | 30 / 630 |
|---|---|---|---|---|---|---|---|---|
| robust sigma, measured (mm) | 1.02 | 2.67 | 7.79 | 18.32 | 26.42 | 55.82 | 0.83 | 0.79 |
| model (mm) | 1.39 | 2.91 | 7.82 | 18.18 | 26.36 | 55.89 | 0.87 | 0.87 |
| p95 / p99 (mm) | 8.3 / 19.9 | 22.4 / 53.6 | 65.0 / 153.3 | 153.0 / 356.0 | 220.5 / 510.0 | 454.4 / 1045.2 | 6.4 / 14.5 | 5.5 / 11.9 |

- **What it keeps** (`qs_drift3.py`: the check as built, replayed on the products at every epoch, the user's signals
  GPS L1C L2W and Galileo L1C L5Q; a common datum step cancels in the residual, so every epoch samples the check):

| dt1 (s), dt2 30 s | 30 | 60 | 120 | 180 | 270 | 330 | 360 | 630 |
|---|---|---|---|---|---|---|---|---|
| bound (mm) | 30.0 | 30.4 | 31.7 | 33.7 | 37.8 | 41.2 | refused | refused |
| kept, every epoch (%) | 99.47 | 97.95 | 94.30 | 91.32 | 88.05 | 86.46 | 0 | 0 |
| kept, at the network's 31 datum changes (%) | 100.00 | 98.09 | 94.71 | 92.79 | 91.83 | 83.98 | 0 | 0 |

  Before the mend every satellite of a change met over unequal intervals was refused (0 % kept). The satellites
  refused with no step of their own are the drift's tails: at 270 s the 95th percentile is 65 mm against a robust
  sigma of 7.8 mm. Each column of the every-epoch row counts about 80,000 satellite tests, of the datum-change row
  about 208.
- **Not built (information).** A drift from a slope over the last 5, 11 or 21 updates instead of one interval
  (`qs_drift2.py`) narrows the spread at 270 s to a robust sigma of 5.4, 4.5 and 4.1 mm (one interval: 7.8) and the
  99th percentile to 102, 81 and 67 mm (154). It needs a history of that length per signal; the check keeps two values.
- **Where it acts.** Only where the two intervals differ: the waiting user's skip (card U1S, default off) and a
  product epoch the network did not send. The built-in user of the reference files reads every product epoch, and the
  products of these runs miss none, so its outputs do not move. Not behind a key: the managing session's GO names the
  unit case that now keeps the holds.
- **Unit cases.** `LongSkipReaction.ADatumChangeMetAfterASkipIsTestedOverTheUnequalIntervalsAndKept` (the case of
  1.2, renamed: a change met after a skip of 270 s, at the update after it and after two equal intervals: 6 kept each
  time, no reset); `LongSkipReaction.PastTheLineADatumChangeAfterALongSkipIsRefusedUnderThatName` (630 s: 6 refused
  as drift_over_line, none as no_history, both ambiguities of each reset); `DatumHoldDecision.`
  `TheExtraUncertaintyIsZeroAtTheBoundsIntervalAndGrowsWithALongOne`, `AStepOverUnequalIntervalsIsTestedWithItsGrownBound`,
  `PastTheLineAStepIsNotTestedAndTheRefusalNamesIt`. The run-end line adds `drift_over_line N` after the parenthesis
  of the three earlier refusals (the reader `ge_port_2026-12-06/ge_inventory.py` matches up to that parenthesis).
- **Tests.** Release, the named suites: 37 of 37 on u1s11 (six suites); 55 of 55 on u1s12 (ten suites, with the
  merge and 3.3). Debug, the whole unit suite on fec648c: 6,433 passed, 106 skipped, 1 failed of 6,540 (the walk
  before the first processed epoch, mended at 6b860ca, 3.3); on 6b860ca with int 93eedba merged: 6,438 passed, 106 skipped, 0 failed of 6,544 (three shards, 571 s); gnss_simulator_selftest 99 of 99
- On data: R20 and R60 with the mend in 3.3 (engine u1s12); R8 not run. Under `every_epoch` a skipped epoch's
  loss-of-lock flags are not kept (1.1); the round-22 session's branch closes that in `ClosedLoopUser`
  (`closedLoopSkippedFlags`, one owner for each cadence), merged into this branch with int f6f24e3 at 7337f1e.

### 3.3 The walk through a skip and the response to a restart (built, 2026-12-17)

The managing session's GO of 2026-12-17: (a) the accumulator walks through every skipped network epoch, no key; (b)
the user's response to a restart in the ledger, with its key, default off, on without the key wherever the waiting
queue runs; (c) the gap bridge stays off (the author's decision of 2026-10-31).

- **The walk (a).** Where the waiting queue skips a network epoch (withheld or missed; not a second between network
  epochs) the drain advances the wind-up accumulator of every satellite of that epoch with a phase, geometry only:
  `RealTimeEngine::walkWindUpThrough`, `PppModel::walkWindUp` (the satellite's state from the model's own orbit
  products), `Antenna::walkWindUp` (the angle with the satellite's turn law, unwrapped as at a modelled epoch). It sits
  in the drain of `app/ClosedLoopUser.cpp` beside `closedLoopSkippedFlags`, so the replay and the live user both have
  it, under both cadences. A skip of any length then unwraps at the network's 30 s as an unbroken run does. A walked
  epoch changes no filter state and writes no correction; its trace rows carry wavelength 0.
- **The response (b).** `estimation.cycle_slip.windup_restart_refloat` (default off, byte-identical; armed without the
  key wherever the waiting queue runs, `network.closed_loop.epoch_wait_s` above 0). Each restart in the accumulator's
  ledger re-floats every ambiguity of the restarted satellite; a restart of a reference satellite of the
  between-satellite differences (the frozen pivots and the measurement model's) re-floats its system. One log line per
  restart (the satellite, the gap, the ambiguities re-floated), one consumer-trace event per ambiguity; the ledger is
  cleared at each update, and every restart since the last update counts. The run-end line counts the restarts, those
  of a reference, the ambiguities re-floated, the restarts with none live, and the walk. Placed after the slip tests
  and before the network's step reactions (`RealTimeEngineSlipQc.cpp`); the choice is a value function
  (`realtime/WindUpRestartResponse.hpp`).
- **Unit cases.** `WindUpRestartTargets` (4: the choice of the ambiguities; each named once) and
  `WindUpRestartResponse` (6: off, the restart stays in the ledger; armed by the key, its satellite only; armed by the
  queue without the key, the same; a reference re-floats its system; a skip walked every 30 s keeps its arc and
  re-floats nothing; before the first position the walk does nothing).
- **Engines.** u1s12 (sha256[:16] fa66463377747e0d, commit fec648c) and u1s12b (1679f1e0119904bc: fec648c without the
  walk's one line in the drain, the response alone). Both carry the datum-change check over unequal intervals (3.2):
  the R20 runs below are also that check's R20 on data. Run dirs `D:/GnssProcessorSupport/runs_qs12`; reader
  `qs_proof_grade.py` (`out/qs_proof.txt`).

- **Proof runs.** The 12 starts of section 1 (COVL at 1 s, hours 3 to 21; Oregon at 30 s, cond 3, ukia 6, mcso 9,
  oakr 15, p381 18), each against U of the same engine (U of u1s12 equals U of u1s10 at all 12: 0 integers different,
  0.0 mm over the run). Integers frame-free as in section 1 (per epoch, system and signal, the held difference less
  its median; over 0.25 cycle counts); position the 3D difference from U after the resume.

| start | R20 u1s10: max, epochs over 1 cm | R20 u1s12 (walk and response) | R20 u1s12b (response alone) | re-floated at the resume (u1s12b) |
|---|---|---|---|---|
| COVL 3 | 1.3 mm, 0 | 1.3 mm, 0; 0 different | 352.5 mm, 23 (to +11.0 min); 0 different | 32 |
| COVL 6 | 3.0 mm, 0 | 3.0 mm, 0; 0 | 289.0 mm, 18 (+8.5); 0 | 38 |
| COVL 9 | 3.0 mm, 0 | 3.0 mm, 0; 0 | 367.8 mm, 23 (+11.0); 0 | 36 |
| COVL 12 | 18.2 mm, 5 (+2.0) | 18.2 mm, 5 (+2.0); 0 | 357.4 mm, 130 (+64.5); 0 | 28 |
| COVL 15 | 9.0 mm, 0 | 9.0 mm, 0; 0 | 413.5 mm, 21 (+10.0); 0 | 36 |
| COVL 18 | 136.9 mm, 160 (to the end) | 9.8 mm, 0; 0 | 474.7 mm, 18 (+8.5); 1,028 (the step) | 30 |
| COVL 21 | 355.0 mm, 160 (to the end) | 4.4 mm, 0; 0 | 443.2 mm, 21 (+10.0); 1,096 (the step) | 34 |
| Oregon 3 cond | 2.6 mm, 0 | 2.6 mm, 0; 0 | 200.4 mm, 15 (+7.0); 0 | 32 |
| Oregon 6 ukia | 5.0 mm, 0 | 5.0 mm, 0; 0 | 478.1 mm, 11 (+5.0); 0 | 38 |
| Oregon 9 mcso | 6.5 mm, 0 | 6.5 mm, 0; 0 | 177.8 mm, 10 (+4.5); 0 | 36 |
| Oregon 15 oakr | 4.7 mm, 0 | 4.7 mm, 0; 0 | 563.2 mm, 16 (+7.5); 0 | 34 |
| Oregon 18 p381 | 160.0 mm, 160 (to the end) | 5.3 mm, 0; 0 | 136.7 mm, 13 (+6.0); 1,292 (the step) | 30 |

- **With the walk (R20, u1s12).** 0 integers different at the 12 starts; the three failures of section 2 closed (9.8,
  4.4 and 5.3 mm, were 137, 355 and 160 mm to the end of the run); at the nine others the runs equal those of u1s10
  (the walk changes nothing where the restart would not have stepped). The response re-floats nothing at any start:
  its lines name only satellites with no live ambiguity (risen after an absence of 300 to 1,830 s). The datum-change
  check of 3.2 meets the hour-18 Galileo change at COVL 18 and p381 18 over 630 s after 30 s and refuses its five
  satellites as `drift_over_line` (3 x 18.1 mm over the line of 30 mm), as designed past about 350 s.
- **R60 (60 epochs, 30 min; COVL 18 and 21, cond 3, p381 18; u1s12).** 0 integers different; at most 11.1 mm from U;
  at most 3 epochs over 1 cm (COVL 18, to +5.0 min). The walk covers 60 skipped epochs (1,252 to 1,265
  satellite-epochs); the datum-change check refuses as `drift_over_line` (3 x 56.9 mm).
- **The response alone (R20b, u1s12b).** After 630 s every satellite's accumulator restarts, the references among
  them: both systems re-float at every start (28 to 38 ambiguities). The three failures recover: the user refixes after
  6 to 10 min, and the satellites the restart stepped come back one cycle away from U on both bands (COVL 18 and 21,
  p381 18). That is the step taken into the ambiguity with the model, not a wrong integer: after the refix their phase
  residuals and the position equal U's (p381: 0.79 against 0.88 mm rms; position median 7.8 against 7.6 mm). The nine
  clean starts pay 4.5 to 11 min of re-convergence (177 to 563 mm on the way); at COVL 12 the user holds U's integers
  from +12 min, then stays 10 to 21 mm from U for an hour while a float state settles (its error to the site's
  coordinates 2 to 30 mm, U's 5 to 35 mm).
- **The receiver's own gap (G400: 14 epochs, 450 s, removed from the station's file with no loss-of-lock bit, the
  network going on; COVL 18 and 21, cond 3, oakr 15).** Only the response can act: no network epoch is skipped, so
  there is nothing to walk.

| start | without the response (u1s11) | with the response (u1s12) | re-floated |
|---|---|---|---|
| COVL 18 | 92.5 mm, 156 epochs over 1 cm to the end | 483.4 mm, 23 (+11.0); then as U | 30 |
| COVL 21 | 359.7 mm, 166 to the end | 468.0 mm, 21 (+10.0); then as U | 34 |
| Oregon 3 cond | 4.1 mm, 0 | 288.6 mm, 16 (+7.5) | 32 |
| Oregon 15 oakr | 11.7 mm, 1 | 450.9 mm, 16 (+7.5) | 34 |

  Without the response COVL 21 holds its stepped integers to the end (210 to 360 mm), and COVL 18 stays 76 to 92 mm
  off for 20 min, then 1 to 2 cm with 4 to 12 fewer holds. With it the user re-converges in 7.5 to 11 min; at COVL 18
  and 21 the stepped satellites (E03, E25, G04; E27, E30, G14, G22) come back one cycle away on both bands with phase
  residuals equal to U's (1.27 against 1.40 mm; 0.54 against 0.57 mm rms) and the position of U (median 13.7 against
  11.9 mm; 10.9 against 13.2 mm). At cond and oakr no held satellite stepped and the 7.5 min are a cost without a
  gain.
- **Reading.** The walk is the answer to a skip: with it the response has nothing to do there. The response is the
  backstop for what cannot be walked (the receiver's own gap): it catches every stepped satellite but re-floats every
  system whose reference restarted, also where nothing stepped, because a restart does not know its step without the
  geometry through the gap. A narrower answer needs that geometry (the gap bridge, item (c), off by the author's
  decision of 2026-10-31). Not run: R8 with the mend of 3.2 (the case where it keeps holds).
- **Merge.** `int/2026-12-01` at
  f6f24e3 (the round-22 session's branch: the user's drain in `app/ClosedLoopUser.cpp`, shared by the replay and the
  live path) merged into this branch at 7337f1e; the long-skip drain of section 1 is carried into `ClosedLoopUser`,
  and the walk sits there beside `closedLoopSkippedFlags`. Then `int/2026-12-01` at 93eedba (the live user closes an
  SBF epoch on the receiver's last block of its time) at 578cd37, without a conflict: this branch touches none of
  its files.
- **The walk's first epoch (6b860ca).** The Debug suite failed one case of 3.3 (a walk before the first epoch
  counted). The case builds the engine's parts without `initialize()`, so the position is left unset; the Debug
  heap's fill pattern is a finite, very large vector that passed the walk's guard, and the Release build met another
  value. In a real engine the position before the first processed epoch is the seed of `seedInitialState` (a
  configured or RINEX position, or the Earth-centred fallback of a live stream), which passes that guard too but is
  not a position to walk from. The walk now starts after the first processed epoch (`epochCount()` above 0); the
  proof runs skip only after their first update and do not change.

## 2026-12-17, about 14:00: both keys armed in the reference files

**Armed** in the 14 reference files of the integer-fixing posture: golden_field_refound, golden_sim_refound, golden_field_gps_refound, golden_sim_gps_refound and the day files
golden_field_n143..n147_refound and golden_field_gps_n143..n147_refound,
through the manifest and the generator (branch `arm/four-2026-12-17`):
- `processing.ssr_max_age_s` 20 (a new ledger row, ARMED, with its scope; the loader default stays 30);
- `estimation.cycle_slip.windup_restart_refloat` true (the ledger row goes from UNVALIDATED to ARMED; the loader default
  stays false).

Both act in the built-in user only. The frozen and BeiDou lineages and the live configurations
(`config/realtime_igs_ntrip.json` and `config/realtime_ppp_rtk.json`, which set 60 s and do not take the response) are
unchanged. No code changes.

By the author's words, "Yes, all four" (2026-12-17, 12:51, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/FOR_THE_AUTHOR_1217.md`, decision 3 (the age) and section 2 (the response). The same answer armed, on the same branch, `network.closed_loop.keep_test_form` = `applied_iono_free` (card
[KTF](../../record/cards/user-ar/KTF-KEEP-TEST-FORM.md)) and station BOR100POL out of the networks (card
[RPF](../raim-qc/RPF-RECEIVER-PHASE-FAULTS.md)).

**Verified by:**

| key | runs | result |
|---|---|---|
| `processing.ssr_max_age_s` 20 | 308 in `D:/GnssProcessorSupport/runs_qsk`, each start against its control: 98 OGcb and 98 OGb starts on m1216r33, 14 COVL starts on u1s8 (section 1.5, `QS_KEY_RESULTS.md`) | one-epoch excursions over 20 mm at a datum change 40 to 1 (the one left, 316 12 oakr, equal without the key); 0 of 1,848,825 held satellite-epoch-signals at another integer (free frame), 0 of 1,565,455 (pivot frame); no hold lost; the first lasting hold within one epoch at every start |
| `estimation.cycle_slip.windup_restart_refloat` | a receiver gap of 450 s without a loss-of-lock bit at 4 starts of day 316, u1s11 against u1s12 (section 3.3, `WU_REFLOAT_ARMING.md`); unit suites WindUpRestartTargets, WindUpRestartResponse and WindupRestartResponseConfig | without the response COVL 18 and 21 stay over 1 cm to the end (up to 92 and 360 mm); with it all four are within 1 cm again after 7.5 to 11 min, two of them paying that for nothing (no held satellite stepped) |

**The scope of the age, as armed.** Only where the newest record at an update is always the epoch's own: the
post-processed built-in user, or a live user with the waiting queue. Never a user whose filter runs between the
network's epochs (records up to 29 s old at 1 s), or a live user on a stream without the queue, where a late record
would leave every satellite out.

**Left to do.** The age: the replays never miss a record for one epoch, so the cost of a missing or late record is not
measured. The response: counted from the traces of the 788 baseline and 210 Oregon and COVL starts, no restart has a
live ambiguity, so no row should move; no baseline start was run with the key before the arming (the rerun of
2026-12-17 shows it in its run-end lines). The post-processed single-receiver path has no response; a narrower response
(only a satellite whose restart moved its wind-up by a whole cycle) is not built.

The proof that nothing else moved: every file of `config/golden` compared before and after
(`D:/GnssProcessorSupport/gates/arm_four_2026-12-17/diff20.txt`): the 14 files differ by the three keys and, in
the 12 field files, by BOR100POL alone (every other station equal); the frozen lineages, the BeiDou lineage and the
retired files are byte-equal. Verifies: `scripts/docs_record.py verify`, `scripts/make_golden_config.py --verify`,
`scripts/config_posture_check.py --verify-loader` and `tests/support/gen_config_dump.py --check`.
