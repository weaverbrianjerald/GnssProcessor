# RSW: a carried ambiguity is reopened as wide as its own signal moved

**STATUS**

- **id:** RSW
- **topic:** network-vehicle
- **status:** open
- **summary:** Opened 2026-12-22 on the managing session's order: after a slip the network must reopen the carried ambiguity as wide as the phase of that signal moved. In 24 networks it did not at 342 arcs, and in the Oregon network such an arc pulls its satellite at every other station: 35 pulls of 1 m and more in eight days, 16 wrong integers after them. One key, `network.amb_float_drop_jump_by_signal`, default off, with the doors as its cases: doors 1 and 2 here, doors 4 to 8 by the session regional-loss. Not proven yet.
- **source:** `D:/GnssProcessorSupport/gates/band_step_1222/` (count, forecasts, arms); reports slipmove-r50b 15 and 16 and regional-loss 06, 08 and 09 in `D:/GnssProcessorSupport/gates/week_1221/reports/`; card [BER](BER_bad_epoch_response_2026-11-15.md) (the drop that covers its step, section 6)

**Outcome.** Open. The drop of card BER covers the step of a slipped band, but only a step that somebody recorded and handed to it. Where the record is missing, the arc is reopened to 0.3 to 1 m about its old level, tens or hundreds of metres away, and the network keeps the wrong value too firmly. The ways in which the record gets lost are the doors below. Doors 1 and 2 are written, with their unit cases; door 1's engine is built and its cases pass; no proof run has ended. Doors 4 to 8 are being written on a branch from door 1's commit.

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
