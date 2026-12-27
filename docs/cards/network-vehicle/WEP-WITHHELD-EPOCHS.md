# WEP: what an epoch without a stored solution loses

**STATUS**

- **id:** WEP
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-22. An epoch can end after many stages have run: at the rank gate, above the sigma0 ceiling, at a failed solve. The harvest, the stash, the emission and the audit then do not run, and what a stage has noted in the run's state, or found in the epoch, is not found again. A planted event (`network.inject` kind `withhold`) ends an epoch through a chosen exit; each entry of the list is mended without a key, with its planted run against a frozen forecast.
- **dates:** 2026-12-22
- **knobs / posture:** no key for the mends but one: `network.clock_anchor_age_from_stash` (W4, default false, in no reference file); `network.inject` kind `withhold` for the runs; `network.raim_withhold_sigma0`, `network.rank_gate_tol` are the thresholds of the two exits a service meets.
- **code:** branch `net/withheld-epochs-2026-12-22` from `b057bdf`: `src/core/network/solve/SolveGlue.cpp`, `src/core/network/carry/Inject.cpp`, and per entry the files of the list.
- **run dirs:** `D:/GnssProcessorSupport/runs_wep`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/withheld/`.
- **source:** the reading of the network folders against the code (card [MNR2](../tooling/MNR2-BATCHES-C-ON.md)): `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/comments_against_code/WITHHELD_EPOCHS.md`; the managing session's order of 2026-12-22 15:53.

**Outcome.** Five entries are built. The planted runs of 2026-12-22 show W3, W5 and W6 as forecast: integer decisions go on after a withheld epoch, a clock step at such an epoch is answered at the next one, and the variance at a pivot change is no longer added again. W4 lets every anchored clock go and marks it; that is a response a user can feel, so it is behind `network.clock_anchor_age_from_stash` (off); of 17 field receivers one loses 36 cm after a stretch, and the arming is the author's question. W9 moves the clocks by millimeters after a stretch. No run of the record has a withheld epoch.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The class

An epoch without a stored solution ends through one of the five rows of `kSolveSkips` (`network/solve/SolveGlue.hpp`), or
earlier when it has no shared column. Two things go wrong after it:

- **An edge is lost.** A stage found an event of this epoch and acted on part of it. The other part was to follow at the
  harvest, the stash or the emission. The next epoch compares with this one and finds nothing new.
- **Time is lost.** A stage reads the pause since the last epoch that reached it as an absence of the station, the link or
  the satellite, or takes one interval of process noise for several.

No run of the record has such an epoch: in the eighteen reference runs of 2026-12-21 every epoch is emitted. A service will
have them.

## 2. The list

Mended before this card: the satellites the chain re-referenced, and the keys a cut release freed (card
[ALR](ALR-ARC-LIFE-FROM-RETURN.md), its last section).

| | What is lost | What it does | Mend |
|---|---|---|---|
| W3 | that every link was tracked | the ring fix decides no integer in the whole network for ten minutes | the links present at the epoch are noted at the exit |
| W4 | an anchored clock's true age, after the sigma0 exit | a clock ten epochs old folds as one epoch old | the time is stamped where the value is stored |
| W5 | a satellite clock event | the carried clock folds stiff at the next epoch | a pending entry that the guard clears |
| W6 | that the carried clocks were moved at a change of the clock pivot | they stand off by the new pivot's level, or their variance is added at every further epoch | the record of the move is kept until the stash |
| W9 | the time since the carried biases and loose clocks were stored | process noise of one interval for several (net_core-1 of the reference's review) | the interval is taken from the stash |
| W7, W8, W10 to W16 | the source's list | | after these |

Order: the planted event, W3, W9, W4, W5, W6; the rest after a report.

## 3. How each is shown

A pair of runs a mend: the engine before it and the engine with it, both with the same planted event, on one field day of
the reference (GPS with Galileo, 6 h) or 2 h where that is enough. The forecast of each pair stands in
`withheld/FORECAST.md` before the pair runs. A null pair without the event must be identical in every part, as in cards ALR
and LLN. Each mend is a commit of its own with a unit case.

**Closing.** A mend is ready when its planted pair shows its case mended, no other link, clock or user is worse than before
it, and the null pair is identical.

## 2026-12-26: the planted runs, and a key for W4

Four runs of 2026-12-22 (`runs_wep`): 2026 day 143 (3.5 h) and the simulator (6 h), GPS with Galileo, the engine with the planted event alone (`e5d5070`) against the one with the mends (`trial/wep-1223`).

| | before | with the mend | forecast |
|---|---|---|---|
| W3, day 143, one epoch withheld at the rank gate | no decision of the ring fix for ten minutes, then 37 links at once | 39 links in 15 minutes (41 without the event) | held |
| W3, simulator, after three stretches, until the old engine's first decision | 0, 0, 0 | 45, 53, 45 | held |
| W5, a step of 1.5 m of G20's clock at a withheld epoch | the clock 1.12 m off at the next epoch, 0.22 m after 3.5 minutes; the user's median 10.2 mm in 30 minutes | right within 3 mm at the next epoch; 9.1 mm, as without the event | held |
| W6, a pivot change in a stretch of four epochs | the variance added at each of them: 6.05e-4, 1.21e-3, 2.42e-3, 4.84e-3 | 6.039e-4 four times | held |
| W4, simulator, ten epochs above the ceiling, the user's median in 30 minutes | 0.283 m, worst 0.871 m | 0.233 m, worst 0.894 m | bar met |

- **One line of W4's forecast is wrong.** The clocks were to be let go at the first epoch after the stretch. They are let go inside it, twice (268380 and 268500, 53 clocks each), because the anchor's guard
  runs at a withheld epoch too and takes them back after four of them. The marks reach the wire once, at the first emitted epoch.
- **W9** (with W4 and W3 in the same engine): on the simulator the emitted satellite clocks differ from the old engine's, their common part taken out, by 1.9 mm in the median and 8.4 mm at worst at the first
  epoch after the stretch above the ceiling, and by 0.7 mm in the median four minutes later (`w4key/w9.py`). Before the stretch they are equal.
- The simulator's integers are right in all runs.

**W4 is behind a key now** (`network.clock_anchor_age_from_stash`, default false; the managing session's ruling of 2026-12-26). One receiver is too few for a response that marks every clock. Next: two
planted stretches on day 143 and on the simulator with 17 and 61 receivers, key off and on (`w4key/FORECAST.md`). A receiver that loses more than 1 cm makes it the author's question.

## 2026-12-27: two second readings, and three more mends of the same class

Two readers went through the commits: a subagent of the session that wrote them (`r51/SECOND_READER_withheld.md`) and the session vrs-rover (`r51/SECOND_READING_vrs-rover.md`). Both agree on W3; W5 and W6
were incomplete:

| | What was left | Mend |
|---|---|---|
| W5 | The guard runs above the sigma0 ceiling too. A clock it lets go at the first epoch of a stretch was held again after four in-band epochs of that stretch, on the value from before the step, because no epoch there stores anything. The next accepted epoch then folds the old value stiff. In the simulator's planted run all 53 clocks let go at 268380 were held again at 268470. | An epoch without a stored solution does not count for the re-validation: what it counted is taken back (event `cta_recouple_undone`). A decoupling and a failed test stand. |
| W5 | An owed step was lost when the next epoch ended before the solve (too few common satellites, or a station refused). | Those two exits hand it on as well. |
| W6 | With `network.handover_stransform_dense` (in no configuration) each record holds the whole joint block; two constellations at one epoch were put back in the order they were made, which left the first one's transform in the block. | They are put back last one first. |

W9 made the first case reach further: a loose clock's bar grows with the true age of its value (1.02 m at 30 s, 2.28 m at 150 s), so a step between the two counted as in band.

A third reader (userside) found one thing more in W5: the handed-on event entered the epoch's map before the slip test, which keeps the arcs of a reference satellite that is in the map. A real slip of that
satellite, in the one epoch after the withheld one and at a station that has it as reference, would have passed as a step of the clock. The events are handed over after the slip stages now (case
`AnEventOfAnEarlierEpochInTheMapHidesASlipOfTheReference`).

Unit cases: `ARecouplingOfAnEpochWithoutAStoredSolutionIsTakenBack`, `AnEventOfAnEpochThatEndedBeforeTheGuardIsOwedToTheNext`, `TwoConstellationsOfOneWithheldEpochAreTakenBack`. A planted pair for the first
case is forecast in `w4key/FORECAST_2.md`, part A.

## 2026-12-27: W4 with receivers of the field: one loses 36 cm, so it is the author's question

2026 day 143, GPS with Galileo, 54 stations, 5 h, two planted stretches above the ceiling (300 s from 527400, 180 s from 532800), the key off and on, 17 receivers (`runs_w4key`, table `w4key/out.txt`,
forecast `w4key/FORECAST.md`). The products are equal up to the first stretch. With the key 60 clocks are let go in each stretch, without it none.

| Median 3D error in the 30 minutes after the stretch, key on less key off | middle receiver | worst | best |
|---|---|---|---|
| after 300 s | +0.01 cm | +0.37 cm | -0.22 cm |
| after 180 s | +0.01 cm | **+36.11 cm (WUH2)** | -0.09 cm |

**WUH2** starts again at the stretch in both runs. With the key off its integers are fixed again after 11.0 minutes, at a ratio of 4.17; with the key on the ratio stays below that and they are fixed after 46.5
minutes, so its median is 38.17 cm against 2.06 cm. At both stretches the other sixteen fix again at the same minute or 30 seconds apart (UTQI not at all after the second, in either run). One decision near its
bar falls the other way; the runs do not say whether the marks make that more frequent.

**The gain is not visible on the field:** no receiver is better by more than 0.22 cm. The rule of 2026-12-26 (more than 1 cm on any receiver) makes the arming the author's question. The 61 receivers of the
simulator are not finished.

**W5's second part, planted** (`w4key/o1.py`): G20's clock steps by 1.5 m at the first of six withheld epochs. Before the mend the clock is held again inside the stretch, comes out 1.14 m off at the first emitted
epoch and is still 0.24 m off seven minutes after it. With the mend it is right within 3 mm from the first emitted epoch on, and it is held again after four stored epochs. The forecast named the event
`cta_recouple_undone` for this run; it does not occur, because no count from before the stretch was near its end. The unit case covers it.
