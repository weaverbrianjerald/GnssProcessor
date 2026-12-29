# RSW: a carried ambiguity is reopened as wide as its own signal moved

**STATUS**

- **id:** RSW
- **topic:** network-vehicle
- **status:** open
- **summary:** Opened 2026-12-22 on the managing session's order: after a slip the network must reopen the carried ambiguity as wide as the phase of that signal moved. In 24 networks it did not at 342 arcs, and in the Oregon network such an arc pulls its satellite at every other station: 35 pulls of 1 m and more in eight days, 16 wrong integers after them. One key, `network.amb_float_drop_jump_by_signal`, armed since 2026-12-27 in the 14 reference files, with the doors as its cases: doors 1 and 2 here, doors 4 to 8 by the session regional-loss. Proven on eight mornings, a network stop and planted returns (section 11) and on seven Oregon days with a second reader (section 12). Open: the rerun of the record with it.
- **source:** `D:/GnssProcessorSupport/gates/band_step_1222/` (count, forecasts, arms); reports slipmove-r50b 15 and 16, regional-loss 06, 08 and 09 and cards-census 01, 08 and 10 in `D:/GnssProcessorSupport/gates/week_1221/reports/`; card [BER](../record/refound/BER_bad_epoch_response_2026-11-15.md) (the drop that covers its step, section 6)

**Outcome.** Open. The drop of card BER covers the step of a slipped band, but only a step that somebody recorded and handed to it. Where the record is missing, the arc is reopened to 0.3 to 1 m about its old level, tens or hundreds of metres away, and the network keeps the wrong value too firmly. The ways in which the record gets lost are the doors below. Doors 1 and 2 are written, with their unit cases. Doors 4 to 8 are written too (section 7), door 8 with a limit for a stop of the whole network (section 10). On the eight mornings every wrong old level is given up and no integer changes; the satellite clocks' steps lie in the runs without the key (section 11). On seven Oregon days the hours on a wrong lane fall from 117.9 to 72.2 (section 12). Armed on 2026-12-27; the rerun of the record with it is not read yet.

## 1. The fault

A carried ambiguity whose phase slipped is dropped: its variance is raised, and the next epoch re-determines it. Since card BER the variance is at least the square of the band's phase-minus-code step (`network.amb_float_drop_jump_k` 1). That holds only if the step reaches the drop. Otherwise the drop falls back to the arc's birth variance.

What follows in a small network: the arc holds its satellite's phase bias to the wrong level, and all other stations are pulled. The instance that started this card is 2026 day 317, 06:54:00, station LCS200USA, satellite E33. The receiver had lost E5a and fell back on E5 and then on E5b; L1C jumped by 196 m against its code; the arc was reopened to 0.56 m about the old level. The satellite moved by 2.4 m on E1 and 4.4 m on E5a at every station, two wrong integers followed, and E33 was held almost nowhere in the hours after.

## 2. The doors

| door | how the step is lost | place |
|---|---|---|
| 1 | The step is formed on the satellite's pair of signals, and only when two epochs in a row hold the same pair. A signal whose partner changed or is missing has none | `RawObservables.cpp` |
| 2 | The receiver flags one band; the common-band scope keeps the others, whatever their own step | `CommonBandScope.cpp` |
| 3 | A RAIM drop puts the arc back to under 1 m about the wrong value. Found only one epoch after another door | `AmbFloat.cpp` |
| 4 | A return after a gap with one band before or after it: the gap check needs a pair on both sides | `SlipQc.cpp` |
| 5 to 8 | Other returns that nobody measured (the admission screen, flagged and unflagged returns, an arc past the carry's 900 s) | the session regional-loss |

Doors 1, 2 and 4 were found without assuming one: every carried value folded on a network was compared with the raw phase minus code of its own signal, station-wide and satellite-wide shifts taken out, and an arc counts when its old level is more than 5 m and three of its own sigmas off (`doors.py`).

## 3. How often, and what follows (engine without the key)

Sixteen global mornings of six hours (2026 days 143 to 147 and 153 to 155, GPS and Galileo, and GPS alone) and eight Oregon days of 24 hours. `out/per_run.txt`, `out/sizes24.txt`.

| networks | arcs reopened too narrowly: door 1 | door 2 | door 4 | satellites pulled by 10 cm and more after the first hour (by 1 m) | wrong integers after a pull |
|---|---|---|---|---|---|
| Oregon, days 311 and 313 to 319 | 115 | 21 | 145 | 55 (35) | 16 |
| global, two systems, eight mornings | 9 | 1 | 23 | 0 | 0 |
| global, GPS alone, eight mornings | 9 | 1 | 18 | 0 | 0 |

- The 35 pulls of 1 m and more by door: 23 through door 1, 7 through door 2, 5 through door 4. One more, E31 on day 313, is no arc's fault: the satellite's reference station changed.
- The wrong integers are the fourteen long wrong edges that regional-loss traced to a pull (its report 06) and the two on E33. Twelve came through door 1 at the source station (E33's two among them), three through door 2, one through door 4.
- 172 more pulls on the Oregon days, of 10 cm to 0.62 m, have no door found. None is followed by a wrong integer known today.
- In the global networks the fault exists and is harmless so far: many stations hold each satellite.

## 4. Door 1: the step of a signal alone

**Commit** 6c95d6f. With the key every signal reported at two epochs in a row has its own phase-minus-code step, read from the row's list of signals. Where the pair gives the step nothing changes, to the bit. A return after a gap stays with the gap check. Six unit cases (`test_band_step_by_signal.cpp`). Engine `gates/band_step_1222/exe/gnss_processor_bandstep.exe` (384a75ae874b0e61); these cases and the seven of the bad-epoch response pass in Release; the whole Debug suite is owed.

**The narrower form was not taken.** Treating only a changed second signal would miss 28 of the 70 Oregon arcs of days 315 to 319 whose step is over 10 m: there a band is missing in one of the epochs or in both.

**Forecast,** frozen 2026-12-22, 08:56, before the engine: `gates/band_step_1222/FORECAST_proof.md`. Day 317 with the key on and off, the 16 mornings, the simulator.

## 5. Door 2: a kept band that stepped itself

**Commit** a05e163. A band whose own phase minus code stepped by 5 m or more between two epochs in a row is implicated by both rules of the scope, and the drain of the receiver's flags frees it with the flagged ones. Its drop covers the step as any other. Five unit cases (`test_band_own_step.cpp`). Not compiled yet.

**The bar of 5 m.** The 23 cases stepped by 7.2 to 223 m, 17 of them at RSBG00USA. Of 2,917 kept bands with a step on days 311 and 317 and one global morning, 13 passed 5 m: 11 slips of 13 m and more and two noisy ones of 5.9 and 6.6 m. A noisy band freed beside a flagged one costs one more arc reopened.

## 6. Owed

- Door 1: the runs of its forecast.
- All doors on one engine: regional-loss's proof bed, seven Oregon days with the fourteen edges and E33 (`gates/regional_loss_1221/PROOF_BED_slip_mend.md`), read by the frozen reader of the session vrs-rover; the sixteen mornings; the simulator to the byte.
- Whether door 3 still occurs once the others are shut.
- The whole Debug suite before the branch is offered, then the arming question to the author.

## 7. Doors 4 to 8: a return that nobody measured

A carried arc that comes back after a break has two sound answers. Measured as clean, it keeps its level. Measured as shifted, it gives the level up (100 m, card BER). Where nobody could measure the break there was a third one: the level was kept as if it were clean, or reopened to the arc's birth sigma of 0.6 to 1 m about the old value.

| door | the return | the old level before |
|---|---|---|
| 4 | one band before or after the gap, so that no pair spans it | kept, or the birth sigma where the receiver flags it |
| 5 | a band that the admission screen (`network.adm_screen`) held back and lets in again | kept: the screen writes the pending-reseed mark alone, and the birth step clears it before the fold. The first open item of card [SCE](../record/cards/raim-qc/SCE-STATION-CODE-EVENT.md) |
| 6 | flagged by the receiver, not measurable | the birth sigma |
| 7 | neither flagged nor measurable | kept (`network.cycle_slip.gap_reentry_relevel_unmeasurable` off: missing evidence was not read as evidence of a slip) |
| 8 | after more than the carry's 900 s, in the very epoch in which the arc passes them | the birth sigma |
| beside them | the pair of signals changed across the gap: the check subtracts two different pairs and calls the return shifted, and a signal new in the pair has no step of its own on record | the birth sigma |

**What the record shows.** Eight global mornings with two systems, engine without the key. An arc is judged when it lives two minutes or more after its return without another event. Its level is wrong when it lies over three stated sigmas from where it settles. Scripts and lists: `gates/regional_loss_1221/band/`.

| return | with a carried level | judged | wrong |
|---|---|---|---|
| flagged, not measurable | 101 | 30 | 13, up to 12.6 m |
| neither flagged nor measurable | 23 | 5 | 4, by 1.0 to 3.8 m |
| through the admission screen | 1 | 1 | 1, by 10.2 m |
| control: measured and clean | 427 | 201 | 0 |

- **Through the screen** came seven returns in all kept networks. Two had a carried level, and both levels were wrong: VOIM00MDG G13, day 143, 04:13:30 (10.2 m at a stated 0.68 m), and GCGO00USA G27, day 153, 07:01:00 (3.9 m at 0.60 m).
- **Past the 900 s:** BRNT00USA E09, day 314, 23:20:30, 122 m off and folded at 0.57 m; 38 such arcs on the Oregon days, 4 harmless ones on the eight mornings.
- **What followed** on the global networks: no wrong integer, and no satellite's clock or phase bias moved by more than 5 mm at the two returns through the screen. In Oregon door 4 pulled satellites (section 3).

**The signal's own step does not measure such a return.** At GCGO00USA the receiver moved phase and code together by 60 ms while the band was held back, without a flag. Phase minus code across the hold reads 2.7 m where the level is 3.9 m off. At KIT300UZB and VOIM00MDG the code scatters by 0.5 to 6 m from epoch to epoch.

**The change.** With the key, one function decides how wide (`ambDropCoverVar`): a return that nobody measured gets 100 m, or its signal's own step where that is wider. Every door only reports what is known of the break, through one writer (`RelevelEpochState::latchReturn`), so that no door can leave a part of the record out. The 100 m are no tuned number. One epoch of code fixes a level to about a metre, so a level 10 m off leaves about a millimetre in the float; a unit case holds this. The key implies door 7's older switch, which alone reopens such a return to the birth sigma only.

**Left as it is.** The signal check's "band regained" writes the same ineffective mark. On the eight mornings 108 of its 109 judged levels were right, so it should not act. A whole station held back for one epoch by the screen's guard keeps its levels: the guard doubts its own reference and not the phases, and no kept run holds a case.

**Unit cases:** `tests/network/test_unmeasured_return.cpp`, sixteen, among them a band held back while its link holds an integer, which no kept run contains.

## 8. Forecast for doors 4 to 8

Frozen 2026-12-22, 10:37, before any engine, with two dated addenda: `gates/regional_loss_1221/build/FORECAST_doors.md`. The runs: the eight mornings with two systems; day 153 from 06:00 to 12:00 for GCGO00USA; the simulator, which holds no such return and must stay equal to the byte; one morning with the key off; Oregon day 317, which is also the proof bed's day. All of them carry door 2.

## 9. What was on file, and the older key beside this one

**On file before today** (found by the card census, report cards-census 01 of the week, 2026-12-22):

| door | where | since |
|---|---|---|
| 1 and 6 | card [BER](../record/refound/BER_bad_epoch_response_2026-11-15.md), the description of `network.amb_float_drop_jump_k`: "a step formed across a signal-pair change, or not measured, gives nothing" | 2026-11-15 |
| 2 | card BER, "Not covered: a slip on both bands at once" | 2026-11-15 |
| 7 | the review of the branch before the adoption, [BRV](../record/refound/BRV_branch_since_main_review_2026-11-18.md), finding R2, ranked high; before it card [G](../record/cards/slip/CARD-G-GAP-REENTRY-RELEVEL.md), section 12.1, with 24 such returns in 12 hours | 2026-11-18; 2026-09-09 |
| 5 | card [SCE](../record/cards/raim-qc/SCE-STATION-CODE-EVENT.md), section 10 | 2026-11-23 |

R2 had two halves. The integer's half was answered on 2026-11-20: a held integer is given up at a return that nobody measured (`network.ring_fix.resume_response`). The carried level's half was not, and no register carried it. Door 7 is that half.

**The older key.** `network.amb_float_drop_declared_var_m2` (card BER, order 3) was built on 2026-11-15 and never armed. It puts a floor under the reopened variance of every arc that a slip detector or the gap check has latched, whatever was measured. At 10,000 m2, that is 100 m, the two keys compare as follows:

| door | the older key alone | this key |
|---|---|---|
| 1 | frees the arc: all 16 of day 317 are latched by such a detector | covers the step |
| 2 | no: nothing latches the kept band | latches it and covers the step |
| 3 | no: a RAIM drop is left out on purpose | not by itself: a RAIM drop follows another door, and whether it still happens once the others are shut is read on the proof bed |
| 4 | where the return is latched, 16 of 17 on day 317 | yes |
| 5 | no: nothing latches the band the screen lets back | latches it |
| 6 | yes | yes |
| 7 | no: nothing latches the return | latches it |
| 8 | no: the drop past 900 s is not a latch | yes |
| a pair that changed across the gap | yes, where the check calls it shifted | yes |
| a small slip with a measured step, a flagged return measured as clean | **frees them too** | leaves the birth sigma, or covers the step |

The last row is the difference in kind. The older key gives up every level that a detector doubts. This one gives up only a level about which nothing is known.

**The two are not to stay side by side.** Two comparisons decide which one goes, both with their rule frozen before the runs: day 317 for door 1 (`runs_bs/_rap_BD1_n317_24`, `gates/band_step_1222/FORECAST_older_key.md`), and three of the eight mornings for door 6 and the first hour of a start, which card BER left open in its section 17.3 (`runs_um/_rap_UO_n143_6`, `_n144_6`, `_n146_6`, third addendum of `gates/regional_loss_1221/build/FORECAST_doors.md`). If they are the same thing for doors 1 and 6, the older key gives the width and this change keeps its latches. If not, the older key is removed.

## 10. 2026-12-22, afternoon: door 8 after a stop, a class that was missing, and what stays open

From the card census's second reading of this branch (report cards-census 10 of the week) and the managing session's rulings on it.

**Door 8 is limited.** As first written it gave up every level older than the carry's 900 s. After a stop of the whole network of more than 900 s that is every level at once. This works against the wind-up walk armed the same day (`network.stop_windup_walk`), which exists to carry them through. In two kept stops of one hour 1,022 and 953 levels came back, and all 604 that could be judged were right to 3 to 5 cm (the census's count). Door 8 therefore counts an arc's absence without a stop of the whole network. A level that is past the 900 s because of the stop alone comes back at birth strength, as without the key. A stop is what the walk calls one: the wind-up's horizon (`estimation.phase_windup_max_gap_s`, 300 s) or more without an epoch. The last epoch before it is read from the carry itself, so a process restarted after a stop is served as well. The unit case `AStopOfTheWholeNetworkKeepsItsLevels` holds it. The simulator's stop of one hour runs with the key and without it; the managing session's bar is a held share in the first hour back no lower than without the key, and no level given up that is right without it. **The key is not armed on round 50g alone, which holds door 8 as first written. It is armed only when this limit is merged and the proof holds the stop** (the managing session's ruling).

Six of the 1,022 levels (three links) had already been missing for three to four minutes when the network stopped. They are kept with the others. On the simulator they are right, because nothing slips there. On observed data they are as doubtful as any return that nobody measured, but there are few of them and they come back at birth strength.

**A class missing in section 7's table.** Returns that nobody measured and that only the wind-up restart reopens today, to birth strength: 14 with a carried level on the eight mornings, 7 judged, 5 wrong by 2.2 to 4.9 m. The change reaches them through door 7. All classes together: 23 wrong levels of 43 judged.

**Planted returns with a known answer.** 24 returns on the simulator, 36 arcs, with a step and without one, flagged and not flagged (`network.inject`, kind `outage`): one run with the key and one without. Cases, reader and forecast: `gates/regional_loss_1221/build/` (`plan_plant.py`, `plant_read.py`, `FORECAST_doors.md`, fifth addendum).

**Where two of the doors were on file before section 9's table:**

| door | where | since |
|---|---|---|
| 5 | card [PRM3](../record/refound/PRM3_responses_2026-10-02.md), the row "pending-reseed": "still dead", the mark only re-seeds a value the solve does not feel | 2026-10-02 |
| 8 | card [EVL](../record/refound/EVL_event_library_2026-11-18.md), the list's item 6: a past-horizon entry "is still injected, at birth variance, by design" | 2026-11-19 |

**A station held back for one epoch keeps its levels.** Card [MEAS-ADMISSION-IMPL](../record/cards/raim-qc/MEAS-ADMISSION-IMPL.md) says the opposite: it refloats every arc of the station. That was written for the chord carry, which nothing watched during the missing epoch. The float vehicle's levels are watched: the screen holds back the observations from the solve and not from the slip tracker, which reads the raw phases of that epoch and would see a step. In five such cases on kept runs 93 levels came back, 79 could be judged, and none was wrong (the census's count).

**Two defects beside the mend** (found by the documentation session, `gates/latex_docs_1222/CODE_FINDINGS_2.md`):

- *The return test subtracts two different pairs of signals (wire_rt-14).* Covered. With the key the test no longer compares two different pairs. The return counts as unmeasured and its arcs are given up. This has a price: on the eight mornings 62 such arcs carry a level, 41 of them are given up already without the key, and 21 more will be with it. Of the 8 that can be judged 3 were right. An arc's own phase minus code, good to a metre, could not have cleared it. The number with the key comes from the proof runs.
- *A band that the admission screen has refused enters the solve at full weight in an epoch with fewer than four usable satellites (net_ops-5).* No door covers it. Its mend is a commit of its own without a key (665d7dd), merged only when a run that plants the case has been read (`runs_um/_rap_UN_thin_1`, forecast TH1 to TH3): the band stays out, its record is left as it is, and such an epoch counts neither for nor against the heal. No kept run holds a case. Unit case `ARefusedBandStaysOutWhileItsStationRunsLow`.

**Which test judges a return after an absence, and with what bar** (question of the refactor session's report 14, item A10).

- *The gap check judges it* (`RawObservables.cpp`). It compares the wide lane and the geometry-free phase before and after. Its bars are five times the station's own epoch-to-epoch scale and at least 5 cm in the geometry-free phase. They are made for one epoch and do not grow with the gap. The ionosphere alone can therefore cross them after some minutes. The error is on one side: a right level is given up, a wrong one is not kept.
- *The ionosphere-free detector* forgets a satellite that is missing for an epoch, so after a satellite's own absence it has nothing to say. After the absence of the whole station its first difference spans the gap, also against a bar for one epoch. That error is on the same side. (`IfPhaseSlipDetector.cpp`, line 649 at int 515f052, called from `PassASlipScan.cpp`, line 112; the wide-lane detector has a bound of 120 s.) The refactor session counts 70 such tests over 60 to 90 s in four field runs, five flagged, by 0.7 to 7.8 m, all real breaks. A longer absence was not met: what happens there is read from the code and not shown by a run.
- *What follows:* no fixed limit in seconds. The gap check stays the judge, and a return it cannot measure counts as unmeasured. The detector is only an additional witness; if its count shows a false flag after a longer absence, its memory is cleared at the station's return, as it already is after a stop of the network. A bar that grows with the gap by the quantity's own noise would keep more right levels at the gap check. That is a gain to be measured first, and not part of this change.

**Open: a phase that comes back without its code.** The slip tracker reads phase and code together and does not see such a signal (card [SDM](../record/refound/SDM_slip_detector_map_2026-11-18.md), exception E1). None on the eight mornings; 18 on three Oregon days, 15 of them L2W at MDMT00USA. Two of the five that could be judged were 4 and 6 m off (the census's count).

**Open, small: a measured step of 3 to 4 m.** On day 317 three arcs of MDMT00USA were reopened to 0.6 to 1.3 m after such a step, and their old level still pulled them. The step is split over the two bands with the code's help, and the share of the band that moved came out too small. It is no loss of the record and not part of this change.

## 11. 2026-12-22 to 12-27: what the proof runs show

All forecasts were frozen before the runs (`gates/regional_loss_1221/build/FORECAST_doors.md`, thirteen addenda). Files: the `proof/` folder beside it, summed on `SECOND_READING.md`.

| Question | Result |
|---|---|
| Key off, day 143 | products and traces equal but for computing times |
| Wrong old levels, eight mornings with two systems | 23 of 23 given up; 23 of 23 floats within three own sigmas, median error 0.45 m |
| Integers, held share, built-in user | none differs; within 0.05 point; within 0.2 mm in hours 2 to 6 |
| GPS alone, days 143, 145, 155 | no integer differs; user within 0.1 mm but for hour 1 (18 mm better on day 143) and hour 2 (3.6 mm better on day 143, 2.3 mm worse on day 145) |
| The simulator's stop of one hour | products and traces equal but for the traced width of absent arcs |
| Planted returns on the simulator, 36 arcs | no harm and no gain: the engine recovers from the planted steps without the key too. Not forecast |
| Clean returns | none reopened |
| Refused band at a station with too few satellites, planted (no key) | without the mend G20's clock is 16 m off, with it 15 mm |

**The price.** At a return with another pair of signals the level is always given up: 61 of 62 arcs, 41 without the key. Of the 8 that can be judged, 3 old levels were right. A link reopened this way can be held again later than without the key (KIT300UZB E11, day 145).

**The clock steps.** The runs with and without the key differ in some satellite clocks by steps of over 5 mm, against the forecast: after hour 1 nine such steps in eleven pairs of runs, up to 42 mm in all (G22, day 155).

- *They are steps of the runs without the key.* The network's clock is written as a correction to CODE's 30 s clock. In the nine epochs it moves by 5 to 14 mm without the key and by at most 1.7 mm with it (`gates/regional_loss_1221/steps/steps.py`).
- *The mechanism.* A station returns after a break nobody measured, and its old level is folded back firmly. KIT300UZB, G22, day 155, 01:54:00: L1C alone after seven missed epochs, 3.8 m off, folded at 0.29 m. ULAB00MNG, G13, day 145, 05:24:00: the engine's own test contradicts the old level at 16 sigmas.
- *This is a defect of the files as armed today, whatever becomes of the key:*

  | Case | Station, signal | Break | Old level, folded at | The satellite's clock |
  |---|---|---|---|---|
  | G22, 2026 day 155, 01:54:00 | KIT300UZB, L1C alone | seven missed epochs, no flag, no pair | 3.8 m off, 0.29 m | 43 mm in about four minutes |
  | G13, 2026 day 145, 05:24:00 | ULAB00MNG, L1C and L2W | one missed epoch after the loss of L2W, no flag | contradicted at 16 sigmas in the same epoch | 5.5 mm |

- *They reach no receiver that uses the phase.* The satellite's phase bias moves with its clock. For G22 the clock less the ionosphere-free phase bias changes by at most 0.6 mm while the clock changes by 42 mm (`clkpb.py`). A receiver that uses the code alone would see the 42 mm. The session slipmove-r50b finds the same on the GPS-only mornings with doors 1 and 2: clocks up to 3.5 mm apart in the hourly median, clock less phase bias within 0.04 mm on days 146, 147 and 155 and 0.10 mm on day 144 (`gates/band_step_1222/clock_pb.py`, `out/clock_pb.txt`). Its forecast of 0.3 mm read the clock alone and stays missed.

**The older key** (`network.amb_float_drop_declared_var_m2`, section 9) **is not the same thing and is the one to go.** On day 144 it holds 0.21 point fewer GPS links than this key, over the frozen bound of 0.15 (days 143 and 146: within 0.08). On Oregon day 317 it holds 85.79 % of the Galileo and 85.18 % of the GPS links, against 85.89 and 85.25 with door 1; no link is held on another integer (slipmove-r50b). It leaves unflagged returns and the bands the screen lets back as they are. Its removal is the author's decision; it stands in the one question on removals (cards-census). Nothing is taken out before his word.

**Not judged yet:** the Oregon bed of seven days (vrs-rover judges it first). **Not settled:** why the planted returns come right without the key while the observed ones do not.

## 12. 2026-12-27: the Oregon bed, and the second reading

Judged by the session vrs-rover with a reader frozen on 12-22, before it opened any other reading (`gates/regional_loss_1221/build/SECOND_READER_VERDICT.md`; bed and forecast `PROOF_BED_slip_mend.md`). Seven days, two systems, 45 stations. **Second reader: agree, all eight doors.**

| Line | Forecast | Result |
|---|---|---|
| P1, the fourteen wrong tree edges | 13, at least 12 | 14 right |
| P2, E33 on day 317, 09:00 to 14:00 | held at half its stations or more | 29 or 30 of 31; without the key none |
| P5, hours on a wrong lane | down 15 to 25 % | 117.9 to 72.2 h, down 39 %, down on every day |
| P6, new wrong edges | 0 or 1 | 1 (ONAB00USA E06, day 317, 22 minutes; the same link stands wrong without the key too) |
| P7, held share, links at 25 degrees and more | -0.1 to +0.6; no day over 0.3 down | seven days together +0.79. **Missed on day 318: -1.43** |
| P8, wrong decisions | within 3 a day | 23 to 20 in all, never more on a day |
| D20 to D22, arcs reopened too narrowly on day 317 | the ten named arcs clean; 3 to 6 left | all ten clean; 2 left (13 without the key), none at the eight stations of card ORG2 |

**The miss on day 318** is one satellite. G12 has integers at 44 stations without the key from 01:41 to 06:07 and at none with it. The runs part at P02300USA G12, 00:45:30: the key gives up an old level that was 35 m off, which is right. Without the key that wrong level moved the satellite by 3 mm, by chance under the bound of the fraction (0.183 cycle against 0.208, bound 0.20). It is not counted as harm of the key. The offset of 0.2 cycle itself is in both runs. It starts at 00:48:00, in the epoch in which G12's clock is let go by the clock anchor (`cta_decouple`), and is a finding of its own.

**The eight stations whose receivers start their L1 phase again** gain 0.7 to 1.5 % of held link-hours each and lose none. P3 and P4 of the bed's forecast are not in the verdict.

**The number computed again:** G22's clock on day 155 moves by 43.0 mm without the key and at most 2.7 mm with it when the median of the levels is taken out; by the median of the changes it is 36.8 and 7.0 mm.

**Added by the second reader, 2026-12-27: day 318 in five lines.**

- G12 is held from 01:21 without the key, by all its stations from 01:41 to 06:07; with the key it stays out for the whole pass.
- At 00:45:30 P02300USA G12 returns after five missed epochs. Its old level is 35 m off (L1C) and 11 m (L2W). The key gives it up; the first float of L1C is then 0.3 m from where it settles, against 5.1 m without the key.
- That wrong level had pulled the satellite by 0.03 cycle (3 mm), by chance the helpful way: at 01:21:30 the first station, P06300USA, reads a fraction of 0.183 without the key and 0.208 with it, against the bound of 0.20.
- So the day's -1.43 points are the loss of a lucky pull. The seven days together gain 0.79, and no hour on a wrong lane is added on any day.
- **Engine of all these runs:** the one of 2026-12-22 (sha256[:16] 77b00f2140f2c063), before the loss-of-lock mend (card LLN). With the key off it gives the kept days 317 and 318 back to the byte; the other five days are read against the kept runs without such a check.

**P3 of the bed, read afterwards:** met. With the key MTCL and PSPT hold E33 from 07:18 and 07:25 to 14:26 and 14:08 on the lane of the other 29 stations. Without it they held it for 34 and 38 minutes, with two stations in all, too few for the reader to judge.

**P4 of the bed, read by regional-loss on 2026-12-27:** met. The satellites stay still at the moments at which they were pushed. With the key the step is under 0.2 wide lane at 14 of the 15 moments, and 0.24 at the last (SEAS E34, summed over three minutes). Without the key the steps are 1.3 to 6.2 wide lanes (`gates/regional_loss_1221/edge/p4/P4.txt`).

## 13. 2026-12-27: a third case of the defect, larger than the two of section 11

Found while the forecast for the record's rerun was made (`gates/regional_loss_1221/rerun/`, `rowmove.py`, `side145.py`, `out/e36_pb.txt`). Section 11 counted the clock steps after hour 1 only. The largest one lies in hour 1.

| Case | Station, signal | Old level, folded at | The satellite's clock without the key, less with it |
|---|---|---|---|
| E36, 2026 day 145, 00:36:00 | KIT300UZB, L1C (no flag) and L5Q (30 s later, flagged) | 3.5 m off, 0.13 m and 0.65 m | 117 mm at once, 211 mm at 00:40, 152 mm at 01:08, 86 mm at 02:08, 37 mm at 05:28 |

- **A receiver that uses the phase does not see it:** the clock less the ionosphere-free phase bias differs by 1.0 mm at most.
- **A receiver that uses the code alone sees 209 mm of it.** The 42 mm of section 11 hold for the settled network only, after hour 1.
- **The other Galileo satellites move too:** after hour 1 by 4 mm in the median and up to 73 mm (E10). In every hour the clocks of the run with the key lie nearer to their level of the last two hours, by 5 to 6 mm (median) in hours 1 to 3.
- **The built-in user with GPS alone moves once more than section 11 says:** on day 146 it fixes one more integer from 05:40 on, and the median of hour 6 is 14.9 mm smaller with the key.

## 2026-12-27: armed

`network.amb_float_drop_jump_by_signal` is true in the 14 reference files, by the author's standing word on defect fixes of 2026-12-22, about 11:55, relayed by the managing session: 'a defect fix needs to be activated when we confirm it is helpful, or addresses the case it meant to fix'. Second reader: vrs-rover (`gates/regional_loss_1221/build/SECOND_READER_VERDICT.md`). The frozen and BeiDou lineages stay as they are.

## 14. 2026-12-27, after the arming: the miss of day 318 explained, and what the screen of gross lines of sight declared

**Day 318 has its cause, and it is not this key.** Section 12 left open why G12 stands 0.2 cycle off from 00:48:00 on. At that epoch GPS changes its reference satellite, nine satellite clocks are let go, and G12's level steps by 0.20 cycle at all stations. Eight hours with the key on, 44 stations (`gates/regional_loss_1221/share/FORECAST_share.md`, section 7, frozen before the runs):

| | the slip key alone | with the two keys that keep the clocks through a change |
|---|---|---|
| G12's level | 0.27 to 0.32 cycle off to the end of its pass | right |
| G12 at 01:30 | held at none of 44 stations, and at none later | held at 43 of 44 |
| GPS held share, hours 2 to 6 | 71.6 to 78.5 % | 86.7 to 90.6 % |
| held link-epochs on another integer | | 0 of 386,761 |

The two keys are those of card [ZSS2](../cards/network-vehicle/ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md). They are not armed: that question is with the author. Until then the 1.43 points of day 318 stay lost.

**Of the 19 gross declarations of rerun E, at least ten are the fault of this card.** The screen of gross lines of sight (card [GLT](../record/cards/raim-qc/GLT-GROSS-LOS-TESTED-EDGES.md)) looks for wrong code. At nine of the ten the raw data show that the phase had broken and the old level was kept; at E27 they are not conclusive. With the key none of the ten is declared.

| Declared in rerun E | Declarations | L1C phase less code before and after the break | With the key |
|---|---|---|---|
| G06 at CUSV00THA, days 145, 146, 147 and 154, two systems and GPS alone | 8 | -36 to +6 m, -40 to 0, -50 to 0, -33 to -17 | none |
| E07 at GAMB00PYF, day 143 | 1 | -19 to 0 m | none |
| E27 at KIT300UZB, day 144 | 1 | not conclusive | none |
| G13 at GCGO00USA, day 147, two systems | 1 | -5 to +10 m | open |
| E18, day 143; E12, day 145; E33 four times, day 146; E28 and E21, day 153 | 8 | not read as breaks of the phase | declared as before |

- **G13 is most likely the eleventh.** Its phase jumps by 15 m between 02:34:00 and 02:35:30, and in rerun E the old level was reopened to 0.41 m only. The one run with the key (`runs_um/_rap_UF_n147_6`) opens it to 100 m and declares nothing. It proves nothing, because its engine is older and declares nothing there without the key either. Forecast for the rerun, frozen before it ran: not declared (`gates/regional_loss_1221/second_glt/FORECAST_both_g13.md`).
- **Runs with the key:** `runs_um/_rap_UF_n*_6` and `_rap_UX_n145_6` (two systems), `runs_bs/_rap_BB_n*_6` (GPS alone). Raw data: `gates/regional_loss_1221/second_glt/out/which.txt`.
