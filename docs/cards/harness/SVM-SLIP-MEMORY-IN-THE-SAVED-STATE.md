# SVM: the slip tests' memory in the saved state

**STATUS**

- **id:** SVM
- **topic:** harness
- **status:** open
- **summary:** A network started from a saved state judged slips otherwise than the run without a stop, in its first epoch and up to a quarter of an hour later, because the saved state held only a part of the slip tests' memory. The station section (v5) now holds all of the jump test's and the ionosphere-free detector's, and which constellation is parked at a station.
- **knobs / posture:** no key; the station section of the saved state is version 5 and version 4 is still read.
- **code:** branch `net/restart-if-memory-2026-12-28` (worktree `D:/GnssProcessorSupport/worktrees/restart_slip`).
- **run dirs:** `D:/GnssProcessorSupport/gates/restart_slip_1227/memory/` (`proof.py`, `read_proof.py`, `same.py`, `runs`, `runs_b`).
- **source:** managing session, 2026-12-28, on the finding of card [WRS](WRS-WARM-RESUME-REFERENCE.md) of the day before (four of eleven rows of the library let one or two good links go in their first epoch).

**Outcome.** With the whole memory a start gives every answer of the jump test in the same epoch and with the same statistic as the run without a stop, on four observed networks for 20 minutes each. Without it, as saved states were until now, every one of the four judged some slip otherwise: good links let go, slipped
ones kept. A constellation that the band identity check had parked stays parked. A state of the version before is still read. Built, tested and offered for round 55.

**How a restart is judged.** A pair of quiet runs is blind to what only an event fills: both sides are then empty alike. So every value of the state is judged in the case that fills it, and the proof of a restart has quiet pairs and pairs with an event before the stop (a moved station, a station out under a verdict, a clock's jump). The judge is the network that did not stop, never the last engine.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-28: what is missing, and the proof (for round 55)

**Why.** With the first epoch's mend a start answers slips at once, but not yet all that the uninterrupted run answers. Of the eleven library rows written on fef870c, four (GE_n154, BA_n153, BA_n154, BA_n155) let one or two good links go in their first epoch: 5 of 4,842 links, none of
them with a wrong integer. The cause was named as one missing value, the ionosphere-free part of the jump test. Reading the code shows more:

| missing in the saved state | what the test does without it | how long |
|---|---|---|
| the ionosphere-free detector's last gradients, reference and gate | no satellite has a double difference, so the jump test decides on two terms of three | the first epoch |
| the arc's own values of the three terms (`network.cycle_slip.gf_arc_jump_hybrid_m`, 4 in the reference files) | it judges the arc in the network's scale and not in the arc's own | four epochs, each term by itself |
| the last wide-lane value | no wide-lane step | the first epoch |
| the two wide-lane windows (10 and 20 values) and the last 20 steps | the fallback scales and the whole-cycle pair are formed from fewer values | up to ten minutes |

Seen on day 146: a start at 03:00 gives an answer that the uninterrupted run does not give in its first epoch and another 3.5 minutes later.

**What is built** (branch `net/restart-if-memory-2026-12-28`, on fef870c). Three kinds of lines in the station section of the saved state: `GH` with the rest of each jump arc, `IE` and `IC` with the ionosphere-free detector of each station. No configuration key, and the section's
fingerprint stays.

**What it means for the saved states that exist.** The section's version goes from v4 to v5. A state of v4 is still read, and the parts it does not have begin anew, as today: **no library has to be written again to stay valid,** but only a state written by the new engine gains from the change.
The other direction does not work: an engine before this one refuses a state of v5. Of the pinned values one moves, the header line in `tests/network/test_station_memory.cpp`. A run that starts cold keeps every byte.

**Left out:** the wide-lane detector's own averages (`network.resume_slip_warmup_ep` stands for them) and the windows of the ring fix.

**The proof, in minutes of data** (`gates/restart_slip_1227/memory/proof.py`). The seam is laid just before an epoch in which the uninterrupted run is known to answer. From the library's 03:00 state one run goes on without a stop and writes its state one epoch before the seam. Two
starts of 20 minutes follow from that state: as it is, and with the new lines cut out (a state of v4). The same engine runs all three.

| row | first epoch of the start | answers there in the record |
|---|---|---|
| GPS and Galileo, day 154 | 03:40:00 | DARW00AUS E02 |
| GPS, day 155 | 03:35:00 | HKSL00HKG G06, G22 |
| GPS and Galileo, day 146 | 03:39:00 | DARW00AUS E06, and again in the next epoch |
| GPS and Galileo, day 145 | 03:40:00 | REYK00ISL G11 |

**Forecast, frozen before the build is ready:**

1. With the whole memory every start gives the same answers of the jump test as the run without a stop, in all 40 epochs of all four rows, and the statistic of each agrees to 1 %. **This is the bar.**
2. Without the new lines at least two of the four rows differ in the first ten epochs, by an answer missing or one too many. If none does, the change is not needed for these days and the page says so.
3. The links held in the first epoch are the same as in the run without a stop, with the whole memory.
4. The saved state grows from 19 MB by 2 to 3 MB.
5. Not mended by this: a start decides new links later than the run without a stop, since the windows of the ring fix begin again.

### Read, 04:19 (engine of 3445f49; `read_proof.py`, `together.py`)

| row | answers without a stop, 41 epochs from the seam | whole memory | without the new lines, as a state is today |
|---|---|---|---|
| GPS and Galileo, day 154 | 7 | the same 7 | 2 missing: DARW00AUS E02 in the first epoch, whose link the start therefore keeps, and MAC100AUS E29 after 5 minutes |
| GPS, day 155 | 9 | the same 9 | 5 too many: three good links let go in the first epoch (CHUR00CAN G04, NYA200NOR G25, STHL00GBR G29), MAC100AUS G15 twice; 1 missing, SYOG00ATA G08; the slips of HKSL00HKG G06 and G22 not seen by the ionosphere-free pool |
| GPS and Galileo, day 146 | 3 | the same 3 | 3 too many: CAS100ATA G23, 14 to 15.5 minutes after the start |
| GPS and Galileo, day 145 | 7 | the same 7 | 2 missing: SYOG00ATA G18 after 1.5 and 2 minutes; the slip of REYK00ISL G11 not seen by the pool |

- **Forecast 1, the bar, is met.** Every answer comes in its epoch, and the statistic agrees in every printed digit.
- **Forecast 2 is met:** without the lines three of the four rows differ within ten epochs, the fourth after 14 minutes. **The history acts for longer than I wrote.**
- Forecast 3 is met: the links held in the first epoch are the same (639, 309, 640, 604). No integer differs in 20 minutes, with the lines or without.
- **Forecast 4 was too high:** the state grows by 0.7 MB with GPS alone (6.1 to 6.7) and by 1.3 MB with two systems (18.5 to 19.8).
- **Forecast 5 was wrong in its direction:** the starts hold 1 to 4 links more after 20 minutes than the run without a stop, and not fewer. This has nothing to do with the new lines.

**What a receiver sees of a restart** (clock and phase bias together, between the satellites, a whole number of narrow lanes taken out): 0.2 to 0.5 mm rms over the 20 minutes, 2.1 mm at most. The clocks alone differ by up to 14 mm for a single satellite, and its phase biases take that up. The new lines change
this by 0.1 mm on day 155 and not at all on the others.

**Found on day 154: a parked constellation comes back.** HKSL00HKG sends another frequency in the columns of its second Galileo band, and the band identity check has parked its Galileo since 03:01:30. The state does not say so. The start takes all of it in again, seven satellites with a wrong ionosphere, until the
check has seen it fail for 90 s. The same version of the section therefore gets one line more, `BI`: which constellation is parked at a station and since when (043d4c0).

**Forecast for it, frozen 04:17, before the build:** the start on day 154 withholds HKSL00HKG's Galileo from its first epoch; its slip events are those of the run without a stop (4 instead of 10); the answers of the jump test stay the same 7.

### Read, 04:47 (engine of 043d4c0, 59 of 59 unit cases; `runs_b`)

- **Met.** HKSL00HKG's Galileo stays out from the first epoch. The slip events of the start are those of the run without a stop, 4 and 4, where they were 10. The jump test gives the same 7 answers with the same statistic.
- The run's log says what was put back: 1,497 jump arcs, 106 gradient chains, 1 parked constellation.

**Still begun anew at a start:** the wide-lane detector's averages, the windows of the ring fix, the third-band trigger's stretches of the band identity check, and the memories that the station table declares as cold (`ColdStart` in `include/network/state/Entities.hpp`).

## 2026-12-28, 07:00: after the second reading (netstop-next), on round 54 (`gates/restart_slip_1227/SECOND_READING_netstop-next.md`)

The reader agrees with the design. What it asked for is built (83a78ee, on round 54's tip 9c2e988):

| point | what was done |
|---|---|
| Round 54 gives the same detector a wet delay (`network.cycle_slip.if_phase_td_wet_delay`, off). Without its memory a start behind a gap would leave uncorrected what the run without a stop corrects | `IE` now carries the last epoch, the shortest step and the wet delay given; `IC` the mapping functions of the chain's last epoch. A unit case: three missed epochs, the same correction in both |
| The lines mean something only under the settings they were written with | a line `IM` names the hybrid window, the band pairs and the reference gate's scale. Under others `GH`, `IE` and `IC` are left and begin anew, with a warning; the rest of the state is taken. Not in the fingerprint, which would refuse the whole start and every state of version 4 |
| Chains without their detector's own line would be taken with the counter at zero | they are left |
| The sizes of a satellite's last steps, the bar of the step release, begin anew | line `CS`. The reader took that release for armed in the reference files; it is not (`network.clock_anchor_step_release`), so nothing of today depended on it |

**The comparison again, on this code** (engine of 3519d21, joined with cards CFS and PSM; 147 unit cases passed):

| start on | answers of the jump test without a stop, after the start | largest difference of the statistic | links held in the first epoch |
|---|---|---|---|
| GPS and Galileo, day 154 | 7, 7 | 0.000 % | 639, 639 |
| GPS, day 155 | 9, 9 | 0.000 % | 309, 309 |
| GPS and Galileo, day 146 | 3, 3 | 0.000 % | 640, 640 |

**To be done once more when it lands:** netstop-next's mend of the jump test for round 55 (`net/gf-jump-own-scale-2026-12-28`, key off) keeps no memory of its own. The comparison is run again on the merged code with its key on.

## 2026-12-28, 07:40: the reader's second look, and one limit left open

netstop-next has read the restore of the detector in 83a78ee: right and complete, nothing against the offer. It names one case, without making it a condition.

**The case.** `IE` carries the shortest step between two epochs, by which the wet delay's rule knows a missed epoch (more than one and a half times that step). A state written at 1 s and read at 30 s brings 1 s with it. Every ordinary step then counts as a gap, and the change of the wet delay is taken out at every epoch, which round 54's form avoids on purpose. The other way round is harmless: the shortest step falls at the first epoch.

**Not mended, and why.** Only `network.cycle_slip.if_phase_td_wet_delay` reads the value, and no reference file sets it. The reader's mend, the interval in the line `IM`, does not work as it stands: `IM` is compared with the reading run's settings, and an archive network run learns its interval from its second epoch, not from a setting. Another number in that line would have nothing to be compared with.

**When it must be closed:** before a run with that key takes a state from a process of a shorter interval. Then the detector should take the resumed run's own step once it has seen it, with a unit case for 1 s to 30 s. Until then the rule of use stands in `docs/onboarding/warm_start.md`: a state goes to a run with the same interval.

## 2026-12-28, 07:50: the epoch interval is in the settings line after all (4981605; managing session, ruling 7)

**Correction to the section above.** Its reason, that a run over files learns its interval only from its second epoch, is wrong. The synchronizer holds the run's whole list of epochs before the state is read. The reader's mend is built as proposed.

- **The line `IM` ends with the run's epoch interval in seconds:** the middle one of the steps between the synchronized epochs, times `network.epoch_decimation_n`; on live streams the setting `network.streaming.epoch_interval_s`.
- **At another interval `GH`, `IE` and `IC` are left** with the same warning as under other settings, and those parts begin anew. Where one of the two intervals is not known, the lines are taken.
- **Not covered: the lines `GA`,** which a state of version 4 has too. They are taken at any interval, and the arc's clean steps, from which the jump test forms its scale, are those of the writer's interval. The rule of use in `docs/onboarding/warm_start.md` stays for that reason: a state goes to a run with the same interval.
- Two unit cases: the comparison with every kind of mismatch, and the middle step over a week's end, a gap and a short step.

## 2026-12-28, 08:50: the joint build of round 55's four branches on round 54 (engine of 9a3c445; forecast `gates/restart_slip_1227/memory/FORECAST_joint.md`)

| | result |
|---|---|
| day 154, two systems, without a stop, against round 54's engine | the same product bytes; the traces too, but for measured time |
| day 154 and day 155 started again from their own state | every answer of the jump test (7 and 9) in the epoch and with the statistic of the run without a stop, 0.000 % |
| day 154 from the same state, altered to say that it was written at 1 s | one warning; 1,656 lines of the slip tests left; two answers missing, as the forecast said they would differ; no integer differs in 20 minutes |

**Second reader:** netstop-next has read 4981605 as well: nothing to change.

## 2026-12-28, 10:25: one more thing was missing, each station's own noise scale of the ionosphere-free test

**A correction.** The comparisons above judge the jump test, and for that test they hold. For the ionosphere-free slip test a start did not yet judge as the run without a stop. Its bar comes from each station's own noise scale for each signal pair and the number of samples behind it (`NetStation::if_pair_scale`). Both began anew, so for the first ten minutes the bar leaned on the network's scale.

**Seen** in the stop-and-start proof of card CFS (day 146, a clock file that does not know the clocks): over 20 minutes all 34,436 rows of the test agree in what was measured, and all of them differ in the count. At one the bar matters: a clock step of 117 mm at GOP600CZE stands under a bar of 141 mm without the stop and over one of 116 mm after it, and the start lets a good link go. With precise clocks such steps do not occur, which is why the four comparisons above showed nothing.

**Mended** (a1b1268, on `net/clock-follow-saved-state-2026-12-28`): one line `IP,<station>,<pair>,<samples>,<scale>` per pair, under the same settings and epoch interval as the other lines of the slip tests. **Not in round 55:** its saved state is without this line, as every state before it. A build of round 55 that reads a newer state counts these lines as malformed, warns, and leaves them.

## 2026-12-28, 11:10: the mend proven, and what a start still does otherwise

**With the station's noise scale in the state** (engine of a4d18e4, day 146, the case above): all 34,436 rows of the ionosphere-free test are the same in every field over 20 minutes, flags included.

**Not mended, true of every start: no new link is fixed for about six minutes.** Seen on days 154 and 155 with round 55's code and in both proofs of card CFS: a link that was not yet fixed when the state was written is refused for its odds until its float has settled again, then for its persistence. At FFMJ00DEU G25 the float's sigma after the start is 0.97 m, where the run without the stop has 3 mm and holds the link.

| new links fixed, by epoch after the start | first 12 epochs | epochs 13 to 16 |
|---|---:|---:|
| day 154, without the stop; in the start | 11; **0** | 4; 13 |
| day 155, without the stop; in the start | 12; **0** | 1; 11 |

In a settled network that is some 10 links for some minutes. In a network of one hour it is more: on the simulator the start holds up to 80 links fewer of 591 for five minutes. No integer differs in any of these runs. The accuracy of the floats not yet fixed lies in the per-station covariance, which the state does not hold (`docs/onboarding/warm_start.md`). A card of its own if it is wanted; nothing is built.

## 2026-12-28: a run that saves its state answers a large clock step as any other (59527b6, no setting, for round 56)

**The hole** (slipmove-r50b, `SECOND_READING_slipmove_saved_state.md`, section 3): with `network.state_snapshot_path` the engine applied no measured clock step, since the state had no place for the value that a reference clock is moved to. A jump of 0.30 m on the reference clock then left 381 link-epochs wrong and opened 16 stations that stood still. The record saves no state and cannot show it; the short development runs and any live network do.

**The repair.** The state has a section for the clocks, `CKMEM` (`network/state/ClockStepMemory.hpp`): the values the reference clocks are pinned at, their levels, each satellite's last reading and the sizes of its last steps. Every run that applies measured steps writes it, whatever else its state holds, and every resume into such a run puts it back. The first form, in the station section, would have left the reader's own case open: that section is written only with its key. Forecast: `gates/clock_follow_1228/FORECAST_repair.md`; engine of 4e54fe5.

| bar | result |
|---|---|
| the planted jump, state saved every ten minutes, nothing else of the state's keys on | **the product bytes of the run that saves no state:** 40,108 right, 0 wrong, 0 stations opened (before: 37,266, 381, 16) |
| days 154 and 155 from their library states, 60 minutes, against round 55's code | the same product bytes |
| the jump, a stop 90 s after it, the pinned value still followed | the value (-0.2985 m) and its level continue, the settling at 262230 s is the same to the micrometer; 0 of 18,825 links hold another integer; 0 stations opened |
| the jump 90 s after a start | answered in its epoch by 0.298536 m, as without the stop; 0 stations opened. **The bar "no differing integer" is missed as worded:** 150 of 16,806 link-epochs differ, all of G25 at every station by one cycle on L2, and one link of G01. That is a frame: counted with one frame for each connected group 0 differ. The same 150 appear in a start without any jump, so they do not come from the repair |

**Two limits** (the second reader's):
- After a start from an older state, or at another epoch interval, the sizes of the last steps are not known. For about five epochs a jump of a held reference clock then stays unanswered. Every network has that once, at its first start after the change.
- A state without the station section has no memory of the slip detectors. The first epoch after such a start has no reading, and a jump between the last epoch before the stop and that one stays unanswered.

**For whoever compares engines:** an older engine does not parse the new section and starts cold. Two engines are compared from a state that the older one wrote (`docs/onboarding/warm_start.md`).

## 2026-12-28, 12:00: the property itself (managing session): a table of every value, and the bar

**The bar from here on:** a network stopped at an epoch, saved and resumed gives the products of the network that never stopped, to the byte, or differs only by values that are named, each with its size. The page: `D:/GnssProcessorSupport/gates/clock_follow_1228/SAVED_STATE_TABLE.md`; the table: `state_table.tsv` beside it, 280 values, made from the declared fields.

97 are held, 9 written anew at every epoch, 43 for traces only, 95 off or empty in the reference files; 6 are held in part, 8 cold with a reason, 22 holes. Two make nearly all of what a start shows:

1. **The signal check's warm-up** (`network.signal_integrity.resume_warmup_vet`, default true) takes every phase at a hundredth of its weight for three epochs. With it off, by the setting, no code (forecast `gates/clock_follow_1228/novet/FORECAST.md`):

| what a receiver applies, mm off the run without a stop | solve 1 | 2 | 3 | 4 | 5 |
|---|---:|---:|---:|---:|---:|
| day 146, today | 0.85 | 1.48 | 2.07 | 0.89 | 0.75 |
| day 146, without the warm-up | **0.58** | **0.63** | **0.66** | 0.65 | 0.68 |
| simulator, today | 0.82 | 1.53 | 2.13 | 1.07 | 0.99 |
| simulator, without | **0.58** | **0.60** | **0.73** | 0.80 | 0.78 |

   Links held at the 15th epoch: day 146 573 for 559, simulator 587 for 556; no other integer. Two lines of the forecast are missed: the first solve's 1,010 extra rows stay, and its sigma0 is 0.166 where 0.17 to 0.20 was expected. Its reason in the code, that a start has no memory of the slip tests, has not held since round 55.

2. **The stations' joint covariance** (`LocalCarry::blk`) is not in the state. The receiver clocks' sigma goes from 77 to 490 mm at the first solve and is 95 after 20 minutes. This is very likely why no new link is fixed for six minutes (the section above), not shown by a run yet.

**The same warm-up is the cause of the 20 mm after a long stop** that newuser-fixes found (`D:/GnssProcessorSupport/gates/one_product_bars_1228/CAUSES.md`). Its restarts once more, its engine and its saved states, `resume_warmup_vet` off (forecast and runs `gates/clock_follow_1228/stops/`):

| restart after a stop, simulator, mm off the network without a stop | solve 1 | 2 | 3 | 4 | 8 |
|---|---:|---:|---:|---:|---:|
| 510 s, today | 20.4 | 17.6 | 16.1 | 1.7 | 2.4 |
| **510 s, without the warm-up** | **1.9** | 1.6 | 1.8 | 1.8 | 1.5 |
| one process that waits 510 s | 2.0 | 1.7 | 1.8 | 2.0 | 1.7 |
| 150 s, today | 19.0 | 18.4 | 14.9 | 1.9 | 1.4 |
| **150 s, without the warm-up** | **2.2** | 1.9 | 1.9 | 1.9 | 1.6 |
| 510 s with the stop unit, today | 2.3 | 2.3 | 1.6 | 4.5 | 4.0 |
| 510 s with the stop unit, without the warm-up | 2.7 | 2.7 | 3.1 | 3.5 | 3.6 |

- The restart is as good as the process that waits, and with the stop unit the step at the fourth solve goes.
- **Without the warm-up the stop unit makes the solves after a stop worse, not better:** 2.7 to 3.7 mm with it, 1.5 to 1.9 without, at 510 s. What it was seen to mend, the first solves of a restart, was the warm-up. What it does for the integers through a stop is not touched by this.
  **Corrected by netstop-next the same day: that is one satellite, E14,** which had no held integer at any station and stands 16 to 26 mm off. The unit leaves out carried phase biases and old floats at a stop, for the held integers bring the levels back; for a satellite without one nothing does. Without E14 the unit is the better of the two: 1.7 falling to 1.2 mm against 1.8 to 1.5.
- One line of the forecast is missed: with the unit after 330 s the first solve is 4.0 mm, 2 to 3.5 was expected.

### Second reading of the table, 2026-12-28: the station positions come first

Reader slipmove-r50b (`D:/GnssProcessorSupport/gates/clock_follow_1228/SECOND_READING_slipmove_state_table.md`, runs `second_reading/quake_restart/`). The table now has 284 values: 97 held, 9 anew, 39 for traces only, 95 off or empty, 6 in part, 13 cold with a reason, 25 holes.

**The size given above for the station positions, 0.3 mm, is wrong after an earthquake.** Simulator, 20 stations moved at 02:30, stopped and resumed at 03:52, after they had settled:

| | not stopped | stopped and resumed |
|---|---:|---:|
| east offset of S48000SIM, solve 10 | 44.2 cm | 0.5 cm, stated to 1 mm |
| links held at solves 4, 5, 41 | 654, 655, 665 | 647, 592, 615 |
| right links let go at solve 5, stations moved by over 6 cm | 0 | 54 |
| what a receiver applies, off at solves 3, 5, 10, 40 | | 1.0, 8.5, 11.6, 17.4 mm rms |

- All integers come back right. The ring fix then lets them go, for their phase contradicts the wrong position. No station is opened again.
- Offset, variance, opening and re-birth stand in no part of the state. They become the first mend.
- Links held and the millimeters to solve 10 were read again from the products by a script of this card (`quake_check.py`): the same.
- **The bar gets three cases with an event:** a pair of quiet runs has nothing in the values that only an event fills.
- The admission screen's flag of the epoch before, the phase biases' level for the S-basis completion and the contract's datum receiver act on the solve or the product. They stood as "traces only".

## 2026-12-28, 12:50: the warm-up is left out where the state holds the slip tests' memory

Order of the managing session: first mend of the table, decided by what the state holds, no setting; slips planted inside the stop have to be answered as without a stop. Code f13df56 (`networkStationMemoryRestore`), forecast and runs in `D:/GnssProcessorSupport/gates/clock_follow_1228/slips/` and `warmup/`, page `OFFER_r56_warmup.md`.

| simulator, slips 60 s into the stop | 150 s: slipped links at a wrong integer, epoch 1 / all epochs | first solve, mm | 510 s: epoch 1 / all epochs | first solve, mm |
|---|---:|---:|---:|---:|
| **one process that waits** | 2 / 8 | 2.7 | 0 / 0 | 2.8 |
| **the mend: state with the slip memory, no warm-up** | **2 / 8** | **2.9** | **0 / 0** | **3.1** |
| state with the memory, warm-up (today) | 2 / 8 | 19.7 | 2 / 8 | 3.1 |
| older state, warm-up (today and with the mend) | 12 / 48 | 21.6 | 8 / 32 | 14.1 |
| older state, no warm-up | 12 / 37 | 21.0 | 0 / 0 | 2.8 |

- The restart is the waiting process for each of the twenty slipped links at each epoch, and no other link holds a wrong integer.
- Two Galileo links with one cycle on both bands are missed at 150 s, by the waiting process too: the slip test's bar is one narrow-lane wavelength, the size of just that slip (`network.cycle_slip.if_phase_td_floor_frac` 1.0). In four networks of the record 11 to 16 of 282,000 differences lie between 0.75 of the bar and the bar. A finding for a card of its own.
- The warm-up weakened the stop unit's test: two wrong links for four epochs with it after 510 s, none without.
- The mended engine gives the bytes of the runs with the setting off, and for an older state those with it on.

### The decision, 2026-12-28, 13:25: the warm-up is left out

By the managing session. The bar of the forecast, "every planted slip is found at the first epoch back, or its link holds no integer", is **missed at 150 s by two links,** S04000SIM E11 and S06000SIM E10. They stay written as missed. Cause: the slip test's bar has the size of a slip of one cycle on both bands. The departure from the letter of the forecast is granted for three reasons:

1. The process that waited misses the same two, so the miss is not the restart's.
2. The restart without the warm-up equals the waiting process link by link and epoch by epoch, which is the property this work is for.
3. The warm-up mends neither of the two and costs two wrong links of its own at 510 s.

The slip test's bar has an owner, netstop-next, with these two links as its first case.

**One row of the equality set moves,** `_rap_state_r`, which starts from a network ten minutes old and without integers: by up to 9 mm in the clocks, 0.27 m in the phase biases, no flag. Neither version is nearer to that network run on without a stop (80 and 84 mm). The gain is shown for settled networks.

### 2026-12-28, 13:35: what the proofs had hidden, and the reading of the mend

Second reading of the warm-up's mend by slipmove-r50b (`SECOND_READING_slipmove_warmup.md`): agreed for round 56. Two findings beside it:

**1. A service that restarts from a reference file loses good links at its second epoch.** The wide-lane test starts without memory. `warm_start.py` sets `network.resume_slip_warmup_ep` to 5, so that its flags free nothing for five epochs; the reference files leave the key at 0. So no proof of the saved state until now had the settings of a service. Run with 0 (forecast and runs `gates/clock_follow_1228/service/`):

| start without a stop | wide-lane flags at epoch 2 | links held at epoch 2: no stop, with 5, **with 0** | at the last epoch |
|---|---:|---|---|
| simulator, 20 epochs | 52 | 549, 540, **505** | 622, 614, **576** |
| day 146, 40 epochs | 2 | 577, 573, **571** | 566, 566, 565 |

No integer differs for it, and the first solves are the same. On the observed day the cost is small. The table now names the detector's memory as a hole, and the bar gets a start with the reference file's own settings.

**2. The signal check's band history is not in the state.** An arc that was away in the last epoch before the stop and is back in the first three after it is a re-entry to the waiting process (a hundredth of its weight) and new to the started one (full weight). The warm-up had covered that by chance. About one arc a start on an observed day; the gap response on the restored slip history still judges it.

## 2026-12-28, 13:40: the stations' positions are part of the state

Order of the managing session; code ded287e (`network/state/StationPositionMemory`), no setting. A section of its own holds each station's offsets with variance and regression, its opening by the earthquake response, its re-birth, and the coordinate the offsets are stated about. Where a station is held elsewhere than when the state was written, the offset takes up the difference and the antenna stays in its place. A damaged line costs its station alone. Forecast and runs: `D:/GnssProcessorSupport/gates/clock_follow_1228/positions/`.

| simulator and day 146, restart against the network that did not stop | what a receiver applies, mm rms, solves 1, 5, 40 | other integers | places |
|---|---|---:|---|
| 20 stations moved, all settled, 82 minutes later | 0.13, 0.27, 0.22 (**before the mend 0.4, 8.5, 17.4**) | 0 (61) | S48 441.4 mm east for 441.7 (5) |
| the same, restarted 20 minutes after the earthquake, 18 still open | 0.18, 0.26, 0.14 | 0 (53) | S48 441.6 for 441.2; heights jump by 2.3 mm rms |
| one station moved alone, opened, settled | 0.15, 0.33, 0.26 | 0 | S48 203.3 for 203.0 |
| one station adopted at its new place, 55 minutes later | 0.14, 0.20, 0.11 | 0 | held at the adopted coordinate, 0.2059 m from the configured one; offset 0.1 mm for 0.1 |
| quiet, simulator (21 solves) | 0.57, 0.77, 0.57 | 0 | as before the mend |
| quiet, day 146 | 0.59, 0.72, 0.67 | 0 | as before the mend |

- **The links let go after the restart are those of the network that did not stop** in the first case: 46 releases in both (100 before).
- **Two lines of the forecast are missed.** The heights at the first row differ by up to 7 mm (under 0.5 had been expected; east and north are within 0.6 mm). And of the four stations that settle in the second case within 20 minutes only one does after the restart. The settling test asks for 30 minutes within one stated sigma, and the heights jump by up to one sigma at the start. Such a station stays open longer, the safe side. The likely cause is the matrix of cross terms that the state does not hold yet; not shown by a run.
- The state of day 146 grows from 19.5 to 21.0 MB, for the regressions.
- **The adopted station.** With today's settings the earthquake response opens a single moved station and nothing is adopted, so this case has the response off: S48's antenna moves by 20 cm at 02:00, the verdict takes the station out and adopts it at 03:59:00, restart at 05:00. After the start and 20 minutes later the verdict's line, the adopted coordinate and the birth sigma of the return are the same to the last digit; no second adoption.

## 2026-12-28, 14:25: the stations' joint covariances are part of the state; a restart equals the network that did not stop

Branch `net/joint-covariance-in-state-2026-12-28`, on the positions' branch. Code eb85149, ac59dcc (`network/state/StationJointMemory`), no setting. A section of its own holds every matrix that is still referred to, each value's place in it, and the receiver code biases, receiver phase biases and phase colours whole, with their regressions; the long lists are packed. 135 of 135 unit cases in twelve files. Design, forecast and runs: `D:/GnssProcessorSupport/gates/clock_follow_1228/JOINT_COVARIANCE.md` and `joint/`.

| restart against the network that did not stop | simulator, 21 solves: before, **now** | day 146, 41 solves: before, **now** |
|---|---|---|
| receiver clocks' stated sigma, first solve, mm (without a stop) | 476, **72.8** (72.8) | 490, **77.1** (77.1) |
| links fixed new, at the same epoch | 32 of 112, **112 of 112** | 30 of 78, **78 of 78** |
| what a receiver applies, rms mm, solves 1 to 5; the last | 0.57 to 0.78; 0.57, **0.00; 0.00** | 0.59 to 0.72; 0.66, **0.00; 0.42** |
| links held in one network only, most at an epoch | 41, **0** | 16, **3** |
| other integers | 0, **0** | 0, **0** |
| state, MB | 18.5, **24.2** | 21.0, **27.5** |

- **The bar is met on the simulator:** the products differ by at most 0.05 micrometers in the clocks and 0.26 in the phase biases, by rounding. The stated accuracies (0.8 mm) and sigma0 differ, which the table names.
- **On day 146 the first five solves are the same, and one hole of the table is seen at work.** At the sixth epoch the running network lets a contradicted hold go by its sign statistic (URUM00CHN G19, later GUAM00GUM G08 and KIT300UZB E26). The restarted network counts that statistic anew and keeps the three. From there the products part, to 0.42 mm after 41 solves; under 0.2 had been forecast. **The sign statistic (`carry.ring_fix.window`) is the next value to save.**
- **Not run, by the wind-down of this day:** the two earthquake pairs (`joint/cmds_b.txt`: heights at the start, stations that settle), the time of a start and of a write, the second reading of the code.

## 2026-12-28, 21:20: the second reading of the positions, on 8f3cee2 (session saved-state)

Agreed without a condition: `D:/GnssProcessorSupport/gates/clock_follow_1228/SECOND_READING_saved-state_positions.md`; runs, scripts and frozen forecasts in `gates/week_1228/saved_state/reading_positions/`. The numbers of the six restarts came out the same with another reader, and the engine of the merged tip gives the author's starts to the byte.

**What the section mends beside the places: without it no earthquake is answered in the first ten minutes after a restart.** The response counts a station's first 600 s from `first_s`, which no state held. Simulator, 20 stations moved shortly after a start, held integers against the record's undisturbed network (0 wrong in its truth audit):

| | stations opened at the earthquake | wrong link-epochs |
|---|---:|---:|
| engine of 8f3cee2 from the library's state, 18 minutes | 0, 14 moves refused (cause guard) | 404 of 23,766 |
| network of three hours, section made unreadable, 28 minutes | 0, 13 refused | 646 of 34,279 |
| the same, section read | 14 | **0 of 36,728** |

- **A stop in the epoch of the earthquake,** or one or two epochs after it: nobody is opened again, route B's restart of the arcs born since the event is done at the first epoch for the same stations, 0 other integers.
- **The offset comes back too sure of itself in one direction.** Height and wet delay are tied (correlation -0.61 at S48000SIM, -0.19 after the start), and the start does not know it: the stated sigma along that direction is 0.75 of the right one, 0.72 at the worst of 60 stations. So three of four stations settled late. The joint covariances remove it.
- **With a service's settings** (`network.resume_slip_warmup_ep` 0): 0 other integers, no station opened that had not moved; 42 and 50 links fewer at the second epoch, the known loss of the wide-lane test.
- **One damaged line** (`SA`, the adopted coordinate): the antenna stays in its place, 0 other integers, but the pull test reads the offset about the wrong coordinate and takes the station out after 20 minutes for two hours.
- Not in the state: route B's window of three epochs. Its size is not known; no case of these had an opening in it.

## 2026-12-28, 21:44: the joint covariances on 8f3cee2: the earthquake pairs, the stop in the epoch of an earthquake, the times (session saved-state)

The author's two open pairs are run (engine bt57j), and the merged engine (7d9d348) gives its bytes, 144 of 144 solves. Offer: `D:/GnssProcessorSupport/gates/week_1228/offers/joint_covariance.md`; runs and frozen forecasts: `gates/week_1228/saved_state/joint/`.

| restart against the network that did not stop, slip warm-up 5 | solves | what a receiver applies, largest rms, mm: positions alone, **with the matrices** | links |
|---|---:|---|---|
| 20 stations moved, settled | 41 | 0.28, **0.01** | equal at every epoch; 64 of 64 new ones at the same epoch |
| 18 stations still open | 40 | 0.28, **0.01** | equal; 63 of 63; **4 of 4 stations settle at the same epoch (1 of 4)** |
| stopped in the epoch of the earthquake | 56 | not run with 5, **0.00** | equal |

- 0 other integers in each. With the slip warm-up at 0 the first solve is still exact, and the wide-lane test's false flags then part the two: 31 to 46 links on the simulator, 2 on day 146.
- **Cost:** the section holds 5.5 MB on the simulator and 6.4 on day 146 (states of 25.0 and 27.5 MB). A write takes 0.86 to 0.94 s of processor time for 0.60 to 0.65, a start 6.9 s for 6.5.

## 2026-12-28, 21:44: `network.resume_slip_warmup_ep` 5 has missed its bar and is not armed

The bar: with 5 every held slipped link is let go at the epoch of the process that waited through the same stop. Slips after the start, engine of record, frozen forecasts; `gates/week_1228/saved_state/slip_warmup/` and `slip_warmup_146/`.

| draw | with 5 | with 0 | good links lost with 0 |
|---|---:|---:|---:|
| simulator, second epoch | 12 of 12 | 12 | 30 |
| simulator, unseen: epochs 2 to 5, sizes the ionosphere-free test does not see | 16 of 16 | 15, one earlier | 29 |
| **day 146, epochs 2 to 5, both kinds of sizes** | **15 of 16** | 16 | 3 |

GAMB00PYF G01, a slip of (7, 9) cycles at the second epoch: the waiting process finds it with the wide-lane test, the start with 5 only reports it and lets the link go an epoch later by the jump test. So neither value of the key gives the process that did not stop. The wide-lane test's memory in the state does (`net/wide-lane-memory-in-state-2026-12-28`).

## 2026-12-28, 22:10: the wide-lane test, the sign statistic and the verdict's windows remember across a stop (session saved-state)

Three pieces without a setting. Each is written by a run whose settings arm its test, and read where the settings that shape it are the same. Runs, scripts and frozen forecasts: `D:/GnssProcessorSupport/gates/week_1228/saved_state/`.

**1. The wide-lane test's memory** (lines `MS`, `ML`, `MA`, `MD`, `MB` of the station section, `network/state/WideLaneMemory`): each arc's mean, scale and window, the groups' reference satellites, the noise across satellites, the last epoch's loss of lock. Where a state holds it, the warm-up of `network.resume_slip_warmup_ep` is left out, whatever the key says. The draws of the section before, on the new engine:

| slips after a stop of 150 s, let go at the epoch of the process that waited | key 5, without the memory | key 0, without it | **with it, either value** | good links lost with 0: without, **with** |
|---|---:|---:|---:|---:|
| simulator, 12 | 12 | 12 | **12** | 30, **0** |
| simulator, 16 of all sizes | 16 | 15 | **16** | 29, **0** |
| **day 146, 16** | **15** | 16 | **16** | 3, **0** |

The test flags the same links at the same epochs as in the process that waited: 1, 1 and 26 flags in 20 epochs. A start without a stop, key at 0: no link held at the stop is lost, 0 other integers. 0.81 MB more in a state. A run without a state gives the bytes of the engine of record (120, 379 and 381 epochs). What no run fills: a demoted arc's level (`MD`) and an in-house bias (`MB`).

**2. The sign statistic of the held links** (lines `RSB`, `RSG` of the chain section, `network/ar/RingFixSignMemory`): the window in which a hold's phase contradicts it, and the time until which a released link is barred. With the joint covariances day 146 is then within 0.01 mm of the network that did not stop over 41 solves (0.42 before), the links equal at every epoch. The case that fills the bar, a start nine epochs after URUM00CHN G19 was released:

| 33 minutes after the start | no stop | with the lines | without them |
|---|---:|---:|---:|
| releases by the statistic | 6 | 6, the same epochs | 1 |
| URUM00CHN G19 | stays barred | stays barred | **held again after 10 minutes** |
| what a receiver applies, off, last solve | | 0.01 mm | 0.94 mm |

**3. The station verdict's windows** (lines `VN`, `VW`, `VV` of the station section, `network/state/VerdictWindowMemory`): the open window and its origin, the counts of rule K, the pull and rule V. Without them rule K, which reads a station only after six windows, names nobody for an hour after a start.

**A new field needs a verdict.** `docs/status/saved_state_verdicts.tsv` has a line for each of the 278 declared fields that live across epochs and that no snapshot record holds: held by the state, off, for a report only, begun anew without harm, or a hole with what it costs. The suite (`SavedStateVerdicts`) fails when a field is declared without a line, or a line outlives its field.

## 2026-12-28, 22:25: all pieces together: stopped equals never stopped (session saved-state)

Branch of the positions, the joint covariances, the wide-lane memory, the sign statistic and the verdict's windows; the reference files' own settings, no key of a tool. One network runs on from its own state of 02:59:30, one is stopped after an epoch and started from the state it wrote there. `D:/GnssProcessorSupport/gates/week_1228/saved_state/whole/` (`rows.py`, forecasts frozen before the runs).

| row | stopped | solves | what a receiver applies, off, rms | links | other integers |
|---|---|---:|---:|---|---:|
| simulator, quiet | after 5 minutes | 50 | 0.00 mm | the same at every epoch | 0 of 32,763 |
| day 146, quiet | after 5 minutes | 50 | 0.00 | the same | 0 of 32,034 |
| 20 stations moved, 16 opened | in the epoch of the earthquake | 50 | 0.00 | the same | 0 of 32,723 |
| the same | 10 minutes after it | 50 | 0.00 | the same; the same 3 stations settle at the same epoch | 0 of 32,171 |
| a clock jumps by 0.30 m, simulator | in the epoch of the jump | 50 | 0.00 | the same | 0 of 32,763 |
| the same, day 146 | in the epoch of the jump | 50 | 0.00 | the same | 0 of 32,034 |
| a station moves, no earthquake response | 11 minutes before its verdict | 41 | 0.00 | the same; **rule K takes it out at the same epoch with the same share (0.516)** | 0 of 25,969 |
| the same | 4 minutes after its verdict | 41 | 0.00 | the same; it stays out | 0 of 26,241 |

The largest difference of any correction is 1e-7 m on the simulator and 1e-5 m on day 146. **Every product line and every table was then compared, value by value** (`fields.py`, `tables.py`). What still differs:

- **The stated clock accuracy.** On day 146 the start states up to 1.8 times the accuracy of the network that runs on, for half an hour: the scale's running mean and the epochs of the census that feeds it begin anew.
- **The scope of a datum change in the first epoch after the stop.** The start marks every channel of the constellation, the network that runs on the clocks alone: the emitter has not its last two clocks.
- The sigma0 of the H line, by 1 to 3 %: stated from the residuals before the solve, about another point of linearisation. Nothing acts on it.
- Rows that only report (prior residuals, block tests, detectable errors): their sweeps fall on other epochs.

**A mistake put right:** the table of verdicts had left the counters out as "for a report only". One of them, `redun_epochs`, sets the census's epochs. The table now holds them, and members of the emitter, which is no field of the tables, were read by hand.

## 2026-12-29, 00:15: what a product states beside its corrections, the coordinate screen, and the edges open at a stop (session saved-state-2)

Branch `net/product-memory-in-state-2026-12-28`, on round 57. No setting. Rows of `equal_rows.py`, which compares a network stopped and started with the one that ran on: the held links with their integers, every counter and mark, clocks and biases within 0.1 mm, the stated accuracy within 1e-3, the coordinate screen's table and the events. All under `D:/GnssProcessorSupport/gates/week_1228/saved_state/`: `product/`, `equal/` (`rc_<row>.txt`), forecasts frozen before the runs.

**What the state holds now, and the case that fills it:**

| lines | what | the case | without | with |
|---|---|---|---|---|
| `VF`, `VC` | the scale of the stated clock accuracies, the census's phase | any start | accuracy up to 1.81 times off for half an hour (day 146) | 1.0000 |
| `EDH` | the last two clocks behind the scope of a datum change | a datum change in the first epoch after a stop | 24 satellites declared on every channel | the clocks alone |
| `DP` | marks still owed to a satellite | stopped in the epoch E33 is re-seeded | one mark fewer for good | the same |
| `KS` | the coordinate screen's own scale | an earthquake 5 minutes after a start | **16 of 20 moved stations opened** | 20 |
| `KO` | the window of sweeps after an earthquake | stopped in its epoch | two sweeps missed, the accuracy 1.0e-3 off | the same sweeps |
| `OP` | a pinned pair of code biases with one leg left | stopped in the epoch a satellite loses a leg | **its code bias walks 0.20, 0.16 and 0.25 m away** (day 146 E18, 153 E18, 143 E14) until the leg is back | within 0.04 mm, through the leg's return |
| `OA` | a station that is away | a station out by its verdict | its wet delay kept up to a quarter of an hour too long | let go at the same epoch |
| `OB` | the bands of a line of sight | a band lost before the stop | its return is no return; phase biases 2.2 mm off after 40 epochs (stop at 00:58:30) | the same |

Equal in every point of the bar: quiet (simulator, day 146); ten minutes after an earthquake; a clock's jump (both beds); a station before and after its verdict; a datum handover; a jump found in the epoch of the stop; a satellite parked in it and the two unseen days; 57 minutes after a cold start.

**Forecasts that were missed.** The accuracy in the row stopped in the epoch of an earthquake: 1e-6 was asked; 1.0e-3 with the product's lines alone, 5.3e-5 with all. The rest is one clock 0.18 mm off: a station opened in the epoch of the stop does not restart its arcs born since the event, because the arcs' lives (`ledger`) begin anew. No row shows that `KO` opens a station which would stay closed: a late station that moved half a metre is found without it, one that moved 2.6 cm is found by neither network.

**Cost.** 75 kB more in a state of 28.3 MB (simulator) and 32.1 MB (day 146). A run that reads no state writes the bytes of the record: the first three hours of rerun L, simulator and day 146.

## 2026-12-29: the limit: a network stopped in its first hour does not come back whole

| stopped | bed | clocks, largest | phase biases, largest |
|---|---|---:|---:|
| after 13 minutes, a gross line of sight open | day 146 | 20 mm | 46 mm |
| after 20 minutes, a station away | day 146 | 23 mm | 57 mm |
| twice, after 13 and 20 minutes | day 146 | 20 mm | 49 mm |
| after 58 minutes, the lock alarm on | day 146 | 0.02 mm | 0.02 mm |

Beside it the start may declare a datum change of every satellite in its first epoch (`PB_FRAME/resume_seam`): the writer's re-base has no key yet, and a start cannot tell that from a state without the section. The equality set's row of a resumed state, a network ten minutes old, says the same: its clocks are 12.89 mm rms from those of the network that never stopped (12.94 in round 56), its phase biases 54.3 mm (133.9), `D:/GnssProcessorSupport/gates/merge_r57/check_set.log`. The cause is not looked for yet. A state for a service, or for a test, is taken from a network at least an hour old.

## 2026-12-29, correction: three clocks, not one (session product-reader)

The section of 00:15 says that the rest of the row stopped in the epoch of an earthquake is one clock 0.18 mm off. Counted again on the same runs (`equal/runs_c`, 41 epochs) with another reader (`D:/GnssProcessorSupport/gates/week_1228/product_reader/last.py`): **three clocks are over 0.1 mm, E15 0.184, G28 0.162 and E25 0.125 mm**; 54 of 57 are over 0.02 mm, and E15 is 0.09 mm off at the last epoch. The cause stands: at S37000SIM the event `pos_restart` names two arcs in the network that ran on and none in the start. No integer, link, counter or mark is unlike. The second reading: `D:/GnssProcessorSupport/gates/clock_follow_1228/SECOND_READING_product-reader_product_memory.md`.

## 2026-12-29: the row that shows the window after an earthquake (session product-reader)

The section of 00:15 says that no row shows the line `KO` opening a station. In its rows `s_late` and `s_late2` the regular sweep of the coordinate screen falls on the late station's own epoch, so the line could not decide. Row `s_late3`: the wave reaches 19 stations at 270330, an epoch of the regular sweep, and S37000SIM one epoch later, moved by 3.5 cm; the network is stopped in between. Engine `gnss_processor_m1229r58.exe`, the reference file's own settings. All under `D:/GnssProcessorSupport/gates/week_1228/window_row/`: the tool `row.py` (bar of `equal_rows.py`, unchanged), `read_row.txt`, the forecast frozen at 10:07:23 before any run.

| network | S37000SIM | the screen's t for it (bar 10) |
|---|---|---|
| the one that ran on | opened by route B at 270360 | 16.3 at 270360 |
| stopped and started | **the same** | 16.3 at 270360 |
| the same start without the line `KO`, `KS` kept | **never opened** in 41 epochs | no sweep at 270360; 5.0 at the next regular one, 270630; 1.2 at 271230 |

Links, integers, counters, marks and events of the start are those of the network that ran on (41 epochs, 26,982 link-epochs), clocks within 1e-5 mm, the stated accuracy within 4e-10. Without the line the clocks are up to 2.4 mm off, and one link of S37000SIM (E13) is held two epochs sooner. So the line finds a station that a start would miss: after five minutes the network has taken the move into its other unknowns, and the screen no longer sees it.
