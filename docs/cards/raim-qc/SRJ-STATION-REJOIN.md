# SRJ: a station back from its test holds the coordinate frame again

**STATUS**

- **id:** SRJ
- **topic:** raim-qc
- **status:** parked
- **summary:** A station that returns from its test leaves the set of stations that holds the coordinate frame, until a restart. A
  key takes it back into the set once its estimate has stood still for 30 minutes, by the test that opened stations already
  have. In the simulator case the response to an earthquake opens the same 19 of 20 stations with 28 or 60 in the set.
- **dates:** 2026-12-26 (design, code, unit cases), 2026-12-27 (the runs without the key and of the earthquake alone).
- **knobs / posture:** `network.station_verdict_rejoin`, default off, on its branch only.
- **code:** `stationPositionRejoinStep` and `networkHarvestRxPosition` (`src/core/network/carry/StationPositionPrior.cpp`), the test
  `stationOpenRejoinStable` (`src/core/network/qc/StationOpen.cpp`); tests `tests/network/test_network_station_rejoin.cpp`; all on branch
  `net/station-rejoin-2026-12-26`, which is not merged: the key is in no engine of record.
- **run dirs:** `D:/GnssProcessorSupport/runs_rj/`; design, forecasts and readers `D:/GnssProcessorSupport/gates/rejoin_1226/`.
- **source:** the managing session's order of 2026-12-26 (`gates/week_1221/orders/night_1226.md`); the ruling of the author of 2026-12-17
  on card [SPC](../network-vehicle/SPC-STATION-POSITION-CONSTRAINT.md); card [SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md), sixteenth part.

**Outcome.** Parked on 2026-12-27: built, default off, and not needed for the reason it was built for. With 28 of 60 stations left in the set the
earthquake response opens 19 of the 20 stations that moved, as it does with all 60, refuses none and leaves no wrong integer
(sections 5 and 6). Section 2, point 1, is wrong. By its forecast's own rule the run with the key was not made. What is left is a
service that runs for weeks and whose set shrinks to a few stations; no run on file reaches that.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What is missing

A station that returns from its test (adopted or at its held coordinate) is marked as born again (`StationPositionCarry::reborn_s`) and is out of the frame set to the end of the run: `stationPositionPull` (`in_frame_set`) and the harvest (`h.in_frame`) both ask `reborn_s < 0`. Stations the earthquake response opened have a way back (`stationOpenRejoinStable`, 30 minutes of a still estimate); one back from its test has none.

## 2. What it costs

1. **The earthquake response loses its reach.** It may open at most half of the stations **now** in the frame set (`stationOpenFrameBudget`, `station_open_frame_floor` 0.5). Every return lowers that number by half a station. An earthquake that moves 20 of 54 stations needs 40 in the set; at about ten different stations a week (an estimate from three days) that is gone in ten days of service without a restart.
2. **The frame rests on fewer and one-sided stations.** What the condition removes is 0.001 mm an epoch, so this is slow.

## 3. The rule

- **Key:** `network.station_verdict_rejoin`, default off, identical when off. Needs the return and the position prior.
- **Test:** the one that exists. From the re-birth on, at the end of every 5 minutes: the estimate at each of the 6 earlier window ends lies within max(its sigma, 1 mm) of the estimate now, on all three axes. A window without a harvest waits for the next one.
- **At the pass** the station is in the frame set from the next harvest, and it counts for the earthquake response. Its sigma, its coordinate and what the pull reads stay as they are. The rate condition uses changes, so the join steps nothing (unit case `AJoiningStationMovesTheOthersNotAtAll` exists).
- **Another re-birth** starts again. A station that the earthquake response has opened rejoins by that opening's own test; the two do not run side by side.
- **Events** at the edge: `sta_frame_rejoined` with the minutes since the return, the offset and its sigma; a line at the run's end with the count, the longest wait and who is still out.
- **State:** the position carry starts cold at a resume, so no saved state changes.

Read at the desk on the runs on file (`station_verdict_r44/out_rejoin_desk.txt`): 6 returns would have passed after 33 to 84 minutes.

## 4. The simulator case

60 stations. 16 sound ones are taken out by hand at 01:31 and 16 more at 04:31; they return at their coordinates in one to three hours. At 08:00 twenty others move (`antenna_move`, the known earthquake of list B's proof, 1.9 to 52 cm). Runs to 09:31.

## 5. Results, 2026-12-27: without the key the smaller set costs nothing here, and a correction of section 2

Run `runs_rj/_rap_RJ_off_sim_9` (engine m1223r50h; forecast `gates/rejoin_1226/FORECAST_off.md`, frozen before the run). Exit 0, 1,080 epochs. Read once.

| Line | Forecast | Read |
|---|---|---|
| back before 08:00 of the 32 taken out | 30 to 32 | 30 (S29 and S31 did not settle in 180 minutes; S31 came back at 09:01:30 at its second try) |
| stations in the frame set at 08:00 | 28 to 30 | 28, counted from the events |
| stations opened at 08:00:00 | 14 or 15 | **19: missed.** Route D 12, route B 7 |
| refused for the floor | 3 or more | **0: missed** |
| wrong integers held after 08:00 | more than 0, or stations taken out | **0 and none: missed** (516,754 link-epochs of the run right) |

**Section 2, point 1, is wrong, and the forecast with it.** Two things in the code were passed over:

- The limit of half the set holds for one reading, not for one earthquake. Route D reads the set and may open half of it. Route B reads the set again at the same epoch, without the stations just opened, and may open half of the rest. A set of 28 allows 14 and, after the 12 of this run, 8 more.
- A returned station that has moved takes nothing from the limit. It is outside the set, and `stationOpenDecide` never refuses such a station for the floor.

So returns do not take away the response's reach as section 2 says. A refusal needs an earthquake that moves most of the stations that never left.

**What the frame rests on after the earthquake.** 9 stations were left in the set. The 40 stations that did not move stand 1.1 mm from their coordinates (root mean square, horizontal) before the earthquake, 1.2 mm at 08:30 and 2.0 mm at 09:30 (`gates/rejoin_1226/out_frame_off.txt`). Whether the 0.8 mm of the last hour belongs to the small set is read against the run of the earthquake alone, `_rap_RJ_ref_sim_9`, which waits in the line.

**What follows.** By the forecast's own rule the run with the key is not filed if the earthquake alone opens no more than these 19. The key stays off. What is left for it is section 2, point 2: a service that runs for weeks ends with few stations in the set, and with fewer than two the condition on the frame is not applied at all (`networkHarvestRxPosition`).

## 6. Results, 2026-12-27: the earthquake alone opens the same 19 stations, so the run with the key is not made

Run `runs_rj/_rap_RJ_ref_sim_9`: the run of section 5 without the 32 stations taken out, same engine. Exit 0, 1,080 epochs. Read once.

| Line | 28 stations in the set (section 5) | all 60 in the set |
|---|---|---|
| stations opened | 19, all at 08:00:00 | 19: 18 at 08:00:00, S14 at 08:00:30 |
| not opened, of the 20 moved | S24 | S24 |
| opened though not moved | none | none |
| refused for the floor | 0 | 0 |
| wrong integers held | 0 of 516,754 link-epochs | 0 of 643,445 |

**Decision, by the rule in the forecast of the run with the key** (`gates/rejoin_1226/FORECAST_on.md`, frozen before any of the three runs): that run is not filed, because the smaller set opens as many stations as the full one.

**What the small set costs in position.** The 40 stations that did not move, in millimetres from their coordinates (root mean square, `gates/rejoin_1226/out_frame_split.txt`):

| Stations | Time | horizontal, 28 in the set | horizontal, 60 in the set | height, 28 | height, 60 |
|---|---|---|---|---|---|
| 30 back from their test | 07:55 | 1.26 | 0.74 | 3.49 | 0.59 |
| | 09:30 | 2.11 | 1.13 | 4.82 | 0.77 |
| 9 never out | 07:55 | 0.66 | 0.73 | 0.38 | 0.44 |
| | 08:30 | 0.71 | 0.75 | 0.39 | 0.42 |
| | 09:30 | 1.82 | 1.30 | 0.70 | 0.34 |

- The 30 stations back from their test already stand further off before the earthquake. Their position estimate started anew at the return, and the key does not change that: it leaves the estimate and its sigma as they are.
- The 9 stations that were never out are the same in both runs until half an hour after the earthquake. At 09:30 they stand 0.5 mm further off with the small set. Of the 0.8 mm left open in section 5 a part belongs to both runs. This is one run at one time, so whether the 0.5 mm stays or grows is not known.

**What is left for the key.** Section 2, point 2, and nothing shown yet: a service that runs for weeks without a restart, whose set shrinks to a few stations. No run on file reaches that state. The key stays off.

## 7. Parked, 2026-12-27

By the managing session's decision the card is parked and its text joins round 52. The code stays on `net/station-rejoin-2026-12-26` (353b44e) and is not merged. The reason: an earthquake of 20 stations opens the same 19 with 28 or with 60 stations in the frame set, and the limit of half the set holds for one reading, not for one earthquake. It is taken up again if a service that runs for weeks is left with a few stations in the set.
