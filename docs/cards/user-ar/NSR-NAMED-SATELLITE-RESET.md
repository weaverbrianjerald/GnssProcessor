# NSR: a named satellite that is really broken is reset

**STATUS**

- **id:** NSR
- **topic:** user-ar
- **status:** open
- **summary:** The user resets a satellite only when a post-fit residual is over its limit, and a break that the update takes
  in leaves none. With this key the satellite the innovations name is reset then too, if it broke at this epoch by 8 cm or
  more in the ionosphere-free combination. Key `estimation.innovation_identification_unprompted_slip_m`, default 0 (off).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/NAMED_RESET_SPEC.md`, with its amendments.

**Outcome.** Not armed. The first form, by size alone, passed every reading line written in advance, but did harm the lines do not
show: it resets held and wandering satellites, and a first lasting hold comes 27 to 39 minutes later at two receivers. Of its 133
resets, 58 were breaks and 53 were not. The narrower form asks three more things: the satellite is not held, the size is a step of
this epoch, and one other satellite is to spare. On that table it keeps all 58 and 14 of the 53. Its code is written, not built
and not run.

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
