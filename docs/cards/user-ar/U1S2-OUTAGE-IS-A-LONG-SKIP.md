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
  change.
- **dates in the text:** 2026-12-17 (ruling, build, runs, results)
- **knobs / posture:** no new key; `network.closed_loop.outage_after_s` bounds only the carry's output; nothing armed.
- **code:** branch `user/queue-long-skip-2026-12-17` from `int/2026-12-01` at 5e81c86 (f75df2c, 8fece63), worktree
  `D:/GnssProcessorSupport/worktrees/carry1s`; engine u1s10 in
  `D:/GnssProcessorSupport/gates/one_second_2026-12-16/exe/x64-Release/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_qs10` (the skip and the spans), `D:/GnssProcessorSupport/runs_qsk` (the
  key). Readers in `D:/GnssProcessorSupport/gates/one_second_2026-12-16/` (`qs_*.py`).
- **source:** the managing session's orders of 2026-12-17 (03:11, the ruling and its three points; the message on the
  excursion page, the key and its bars).

**Outcome.** Built; 0 integers different from the unbroken run at R8 and R20 (12 starts each). At 270 s the skip is
clean: no update beyond three stated sigmas after the resume. At 630 s three of 12 starts stay beyond three stated
sigmas to the end of the run (90 to 225 mm, 13.7 sigmas at most): two after the datum-change check refuses every
satellite of a change met over a skip, one with every hold kept and the float states not re-anchored (cause not
settled). The carry's own error is 11.4 mm rms at 600 s, under its stated sigma. The key takes the excursions on a
datum change from 29, 6 and 5 to 1, 0 and 0 with 0 integers different; arming is the author's.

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
