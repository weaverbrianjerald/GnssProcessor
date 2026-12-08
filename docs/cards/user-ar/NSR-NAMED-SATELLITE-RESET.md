# NSR: a named satellite that is really broken is reset

**STATUS**

- **id:** NSR
- **topic:** user-ar
- **status:** open
- **summary:** The identification resets the satellite it names only when a post-fit residual is over its limit, and a break that
  the update takes in leaves none. With this key that satellite is reset then too, if it broke at this epoch by 8 cm or more in
  the ionosphere-free combination. Key `estimation.innovation_identification_unprompted_slip_m`, default 0 (off); 0.08 m
  in the GPS-only reference files since 2026-12-07.
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/NAMED_RESET_SPEC.md`, with its amendments.

**Outcome.** Armed at 0.08 m in the GPS-only reference files on 2026-12-07; off in two systems, where no start of 40 is better. The
first form, by size alone, reset held and wandering satellites and was not armed. The narrower form also asks that the satellite is
not held, that the size is a step of this epoch, and that one other satellite is to spare. Of the 64 GPS-only starts it can change,
9 are better and 1 worse; six of the nine are WUH2. It resets no held satellite, and there is no wrong integer that the base does
not hold. The chief cost is 146_ascg, worse from minute 30 to 72.

## 2026-12-07: the key, the code and the unit cases

**Why.** The user is run as a moving receiver, so the position takes most of a break. The broken satellites left in show 1.3 to
5.9 sigmas, median 3.0, against a limit of 6. Each moves the position at once, by 3 to 4 cm in GPS-only and 1 cm in two systems
(median).

**The rule.** At a pass with no row over the limit:

| the satellite the innovations name | |
|---|---|
| not clear of the others, or already reset at this epoch | nothing, as without the key |
| the pivot | left in: it has no ambiguity to reset |
| slip not on two frequencies | left in: no size |
| ionosphere-free slip under the key | left in |
| ionosphere-free slip at the key or over | **reset**, as by the identification today |

**Dual frequency only:** a satellite with three phases counts as "not on two frequencies" and is never reset by this rule. The
reference users take two.

The quarter-cycle floor of the identification's own reset stands. 0.08 m is proposed: one cycle on both phases is 10.7 cm for GPS
and 10.9 cm for Galileo, and a step of the ionosphere is 0.

**Why the size and not the statistic.** A quiet receiver names steps of a few centimetres that are no break: 145_tong alone names
88 to 155. A wrong reset moves the position by under 0.1 cm (mean).

**Both edges.** The reset is one line of the default log, with the size, beside the lines every reset has ("Post-fit phase row
back" marks the return). A named satellite left in is one line too, with the reason. The run-end line of the identification counts
them.

**How to read that line.** Its "post-fit actions on the named satellite" hold the resets by this rule too. The resets after a row
over the limit are that number less the rule's own "reset". In the same way "left to the worst-row rule" holds those that the
quarter-cycle floor refused, where no worst row was acted on.

**Where.** The size and the decision are `identityIonosphereFreeSlip` and `decideUnpromptedReset` in
`filter/InnovationIdentification`. The response is `KalmanFilter::resetNamedUnprompted_`, called from `dispatchWorstRow_`. The reset
itself is unchanged. The network does not read the key.

**Neither parked key.** The pivot handover and the iteration stay off and untouched. The iteration turns this key off.

**Unit cases.** `tests/test_innovation_unprompted.cpp` (`InnovationUnprompted`, `InnovationUnpromptedFilter`,
`InnovationUnpromptedConfig`). Written, not yet run.

**Reading rule.** Section 7 of the specification as amended, written before the code: GPS-only and the two systems are judged
apart, on the 78 starts of 5 h that can change.

## 2026-12-07: the fast set, confirmed by the lines, not armed

Engine `gnss_processor_nsr1207.exe` (sha256[:16] ed9fa27ad5b7f39f, commit 9d3f24f), key at 0.08, runs
`C:/GnssProcessorSupport/runs_nr`. The unit suites: 228 passed, 0 failed, 13 standing skips. Key off: 6 of 6 starts the
baseline's to the byte. Report: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/NAMED_RESET_RESULTS.md`.

**Every line confirms it, in both lineages:** 50 resets in GPS-only (12 starts) and 32 in two systems (8 starts), where 45 to 80
and 25 to 50 were written in advance; no wrong first set, lane or integer.

**The harm is outside the lines:**

| | without the key | with it |
|---|---|---|
| 145_tong, two systems: first lasting hold, min | 19.0 | 50.0 |
| 145_tong, GPS-only | 186.5 | 213.0 |
| 145_sey2, GPS-only | 38.5 | 77.0 |
| 145_bake, GPS-only: settled error, cm | 1.83 | 3.52 |

- At 145_bake the rule resets G32, which is held and not broken, and half an hour without a fix follows.
- 18 resets fell on a held satellite: 15 were not breaks, 3 cannot be told.
- Two systems gains nothing on these starts.

**The gain is in GPS-only:** the largest error after minute 60 falls at six of the 12 starts by 8 to 47 cm, and rises at one by 10.

The statement above that a wrong reset moves the position by under 0.1 cm is a mean over many and hides these cases. The managing
session did not arm the rule, and asked for a narrower one.

## 2026-12-07: the narrower rule

**Why.** Each of the 133 resets of those runs (the fast set, 145_tong, 145_nain, 145_sey2) was followed at the known position:

| resets | all | break | excursion | wander | not told |
|---|---|---|---|---|---|
| the first form | 133 | 58 | 27 | 26 | 22 |
| not held | 115 | 58 | 16 | 22 | 19 |
| and a step of this epoch | 85 | 58 | 12 | 3 | 12 |
| **and one to spare** | **84** | **58** | **12** | **2** | **12** |

The size is two things added: the step of this epoch, and what stood in the residuals before. A break stood at 0.1 cm (median)
before it came; a wander at 4 cm, because a settled ambiguity does not follow it. Report:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/NAMED_RESET_NARROW.md`. The table chose the rule, so it does not confirm it:
the 58 starts not run yet are for that.

**The rule.** At a pass with no row over the limit, the satellite the innovations name clear of the others, once per epoch. Where
several reasons to leave it in hold, the first in this order is logged and counted:

| | reason in the log |
|---|---|
| it is the pivot | left in, the pivot |
| its slip is not on two frequencies | left in, not on two frequencies |
| its ambiguities are held, before the update | left in, held |
| no residuals at the epoch before | left in, no residual before |
| the step is under the key | left in, step under 0.080 m |
| the size is under the key | left in, slip under 0.080 m |
| under four other satellites | left in, none to spare |
| the quarter-cycle floor of the reset itself, or no row | left in, under the sub-cycle floor or without a row |
| none of these | reset |

The key and the 0.08 m stay; there is no new key.

**The step.** The size, less the same estimate made of the post-fit phase residuals of the epoch before.

- *The epoch before* is the last one whose update was committed, at most 1.5 nominal intervals back. There is none after a gap,
  after an epoch without an update, or at the first two epochs, which give no interval yet.
- *What is kept* is that epoch's residuals in its last pass, by satellite and signal, with the pivot at 0. A row of this epoch is a
  difference of two satellites, so a changed pivot is differenced away.
- *No residual* on a phase that was absent, excluded or reset then, or whose ambiguity restarts at this epoch. The named satellite
  needs one on both phases. Another satellite without one counts as 0 in the estimate.

**Four others.** Three satellites measure the displacement of the receiver, and with those alone any of them explains the misfit as
well as the named one. The fourth tells which. They are counted over all systems, with a residual before on two phases; the pivots
are not counted. That is for users differenced between satellites, as the reference users are. An undifferenced user also has a
receiver clock per system to measure, which the count does not include.

**The log line** of a named satellite gives all of it, whether it is reset or left in:

```
Innovation identification, no row over the limit: G05 reset: ionosphere-free slip +0.107 m, before +0.012, step +0.095; 5 others, 2 to spare
```

**Where.** `decideUnpromptedReset` decides on an `UnpromptedEvidence`; `phaseResiduals`, `residualsOnRows`, `satelliteSlip` and
`otherSatellites` make it (all in `filter/InnovationIdentification`; `identityIonosphereFreeSlip` is now `ionosphereFreeSlip`).
`KalmanFilter::takeUnpromptedEvidence_` reads it at the identification, before the update. With the key at 0 nothing is kept and
nothing computed.

**Unit cases.** `tests/test_innovation_unprompted.cpp`, 47 cases: each statement, the order of the reasons, a wander, a break on
top of a wander, a changed pivot, a gap, the floor, and the counts. Written, not yet run.

**Next.** One build; six starts with the key off; the fast set with TONG, NAIN and SEY2, read by [N6] of the specification, which
was written before the code.

## 2026-12-07, evening: the narrower rule, run and armed in the GPS-only reference files

Engine `gnss_processor_nsr2.exe` (sha256[:16] 543da1e28c7057d3, commit c2660f0), key at 0.08, runs
`C:/GnssProcessorSupport/runs_nr2`. Reports, in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06`: `NAMED_RESET_NARROW_RESULTS.md`,
`NAMED_RESET_STEP2.md`, `NAMED_RESET_GPS_ADOPTION.md`, `BASELINE_GPS_NAMED_RESET.md`; the rules [N6] to [N8] are in
`NAMED_RESET_SPEC.md`, each written before its runs.

**Armed** at 0.08 in `golden_field_gps_refound`, `golden_sim_gps_refound` and the GPS-only day files. The GPS + Galileo, frozen and
BeiDou files keep it off; the loader default stays 0. Decided by the managing session in the author's absence, under the author's
arm rule.

**The code.** The named unit suites: 254 passed, 0 failed, 13 standing skips. Key off: 6 of 6 starts the baseline's to the byte. Key
on: each run is its base's to the byte up to its first reset, and each reset is as the rule says.

**GPS-only.** A start is better if its largest error after minute 60 falls by over 10 cm or its time over 20 cm by over 5 minutes,
and worse if either rises by as much.

| starts | better | worse |
|---|---|---|
| the development set, which chose the rule: 15 of 5 h | 6: wuh2 143, 144, 146, 153; 144_utqi; 145_tong | 1: 146_ascg |
| step 2: the other 26 of 5 h, never run with the key before | 0 | 0 |
| **23 of 3 h, never run with it before either** | **3:** 145_bake (32.7 to 16.2 cm), 146_wuh2 (35.5 to 15.9), 153_wuh2 (59.3 to 9.7) | **0** |

- **These are the 64 starts that the rule can change,** of 312 in the field; 24 of them have no reset. The 9 to 1 is 8 to 1 without
  145_tong, which is also listed as a cost.
- **The three conditions of [N8] hold:** no stop line is met; over all starts the better are at least three times the worse (9 to
  1); on the new ones the worse are no more than the better (3 to 0).
- **On the 23:** 34 resets in 15 starts, none of a held satellite; all 147 arcs on the base's integers; the first lasting hold
  unchanged but at 153_utqi (83.5 to 84.0 min). Three of the starts that the forecast left out were run too, and are the base's to
  the byte.

**The GPS-only baseline with the key** (`BASELINE_GPS_NAMED_RESET.md`): 40 of its 312 field starts have a reset, 96 in all. They are
read in `runs_nr2`, the other 272 in `runs_b8`; the map is `gjw_build/nsb_map.csv`.

- **No row's first lasting hold or settled error moves.** The largest change is BL8 without WTZZ00DEU, 2.02 to 2.01 cm.
- **The large errors after the first hour do:** 20 starts over 20 cm for 29, and 246.0 minutes for 283.5. One start is newly over
  50 cm, 146_ascg.
- **The networks stand:** the built-in users of the nine GPS-only networks name no satellite at any epoch, and the key acts on users
  only.

**Two systems: off.** By the tally none of 40 starts is better or worse. 145_tong, not one of the 40, settles 0.53 cm worse, where 0.5
was allowed.

- Eight of the 40, and 145_tong, ran on the old wet delay walk of 1e-9; the reference files have 3e-9.
- One first lasting hold is sooner, which the tally does not read: 144_utqi's, 80.5 to 61.5 min.

**Step 2 is a reading for harm only.** The tally of [N7] could hardly show a gain on its 58 starts, both lineages, because their
bases had almost nothing over 10 cm to lose. That was a design error of the managing session.

**Costs, GPS-only:**

- **146_ascg, 5 h:** eight resets between minutes 10 and 45. They help until minute 30 (at most 246 cm between minutes 12 and 16, for
  634) and cost from then until the hold, by up to 89 cm: at most 108 cm between minutes 44 and 48, for 26, and 65 between 60 and
  68, for 20. The first lasting hold goes from 68.5 to 72.0 min; afterwards they are equal.
- **145_bake, 3 h:** up to 20 cm larger from minute 28 to 50, in a disturbance where the base reaches 124 cm; up to 20 cm smaller
  from 52 to 90.
- **145_tong, 5 h:** it holds sooner (118.0 min for 186.5), but the hold does not last: 33 % of the time after the first hour, for
  47.

**No line by the filter's state is added** (`NAMED_RESET_TIMING.md`, a desk study; its bands and test were written first). A rule
that waits for the hold, or for a small stated error, is not supported:

| first resets, GPS-only | help | cost | do nothing |
|---|---|---|---|
| 15 before the first lasting hold | 8 | 1 | 6 |
| 24 readable ones after it | 6 | 1 | 17 |

*Help and cost: the mean error of the next ten minutes moves by over 1 cm.*

- **Either line would turn the 9 to 1 into 6 to 0,** by the stated error perhaps 7 to 0. It stops the one cost and three gains, and
  the six that are left are all WUH2.
- **146_ascg's early resets help.** Its cost builds up after the sixth of the eight, at minute 36.5.
- **145_bake's cost is not one of convergence.** The 5 h start, which has held since minute 45.5, pays it too, at the same clock time.
- The numbers are small, so a dependence is not excluded. Any line read from these starts is fitted to them.

**How a sentence above should read.** "A quiet receiver names steps of a few centimetres that are no break" (first section, "Why the
size and not the statistic"): a receiver whose phase wanders does. 145_tong's wanders by 10 cm over minutes.

**Not shown:**

- Six of the nine better starts are WUH2. One count per receiver gives 4 to 1.
- The 3 h starts repeat the breaks of the 5 h ones, so there is no second sample of breaks. Set A gives no other place: only TONG has
  a reset.
- The simulator names no satellite in 122 starts. The key is inert there, and nothing is read against the truth.

**Open:**

- The one break of a held satellite that is left in (G06 at 154_utqi, 05:25:00; the pair step resets it 30 s later).
- Whether the key helps at receivers other than WUH2. They have 51 of the 96 resets, in 26 of the 40 starts: 3 better and 1 worse, or
  2 and 1 without 145_tong.
- The witness's second form (card [GJW](../slip/GJW-GEOMETRY-FREE-JUMP-WITNESS.md)) on top of this rule, unrun.

*2026-12-07, night:* the witness's second form has now run on top of this rule, and is refuted in GPS-only (card GJW).

### 2026-12-07, 22:59: the start that is the chief cost began in a network that had not settled

A desk study without runs (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ASCG_FIRST_HOUR.md`; card
[GJW](../slip/GJW-GEOMETRY-FREE-JUMP-WITNESS.md) has more of it) asked why the first hour of 146_ascg is so poor, in the baseline already.

- **The larger cause:** at 01:00 on day 146 the GPS-only network had settled 17 of 32 satellites. The stream marks the others at every
  epoch, and the user restarts their phases each time: five of ASCG's eleven until 01:06:30, one of them until 01:11:30.
- **The second:** the ionosphere, with lock losses on the northern satellites until about 02:00.
- **The size:** without the restarts at the marks the height error of minutes 5 to 60 falls from 210 to 62 cm (rms). *That is a desk
  copy of the float, and the managing session has not recomputed it.*

**The verdict and the cost stand:** the key stays armed in the GPS-only files, and 146_ascg stays in the rows as it is.

**Decided by the managing session in the author's absence (S78):** nothing is built, run or armed from the study.

**Open:**

- **The author's:** whether day 146 at 5 h belongs in the GPS-only rows. By the author's standard users start after the network has
  converged, and 12 of the 17 starts there have three or more marked satellites.
- **Ordered at the desk, without runs:** what the user does at an unsettled mark (`UNSETTLED_MARK_SPEC.md`), and the wet delay's start
  (`ZWD_START.md`).
- **Not known:** why the network settled late that day; when the user would have held without the marks; the marks in the two-system
  rows. *(The first is answered at the end of this section.)*

**Added 2026-12-07, 23:53:**

- **Why the network settled late that day:** one link of its tree, BOR1 to G10, was a third of a cycle off, with nearly half the network
  below it (card [TET](../network-vehicle/TET-TREE-EDGE-TEST.md), its last section).
- **Corrected, which days have resets at the marks** (first 15 minutes, starts of 5 h): 4 of 17 starts on day 144 as well, with 15 on
  day 146, 14 on 153 and 7 on 147. Card GJW and the merge message of 46ef35a had none for day 144, the managing session's count.
- **Without day 146's starts at 5 h** the named reset would read 8 better and 0 worse of 59 starts, where it is 9 and 1 of 64
  (`E26_DAY146_ROWS.md`: a what-if, no new verdict).
