# SNP: where a stop moved most stations, each is opened about its new place

**STATUS**

- **id:** SNP
- **topic:** network-vehicle
- **status:** open
- **summary:** After a stop of a dense network during which most stations moved, the posture before this card keeps a part of them at their old places at 1 mm, which spoils the frame. With
  `network.station_open_field_place` every station that the smooth field read is opened about its old place plus the field's estimate, at the stated sigma, without the frame's floor. Some time later the network's own
  shape is asked whether the reading was right; if not, every station goes back. Built, default off, in no reference file.
- **knobs / posture:** `network.station_open_field_place` (default false) with `_share` 0.40, `_sigmas` 1.6, `_judge_min` [30, 45, 60], `_judge_margin` 0.15. Needs `network.station_open_move_field`; refused without it and
  so beside `network.station_open_move_block`.
- **code:** `include/network/slip/StationMovePlace.hpp`, the stage `passAStationMoveFieldStage`, route D (`networkStationOpenRouteD`), `net::StationPositionGiven`.
- **run dirs:** `D:/GnssProcessorSupport/runs_ff/`; pages and tools `D:/GnssProcessorSupport/gates/week_1228/frame_floor/`, cluster pages `gates/cluster_drop/done/ff_*`.
- **source:** the managing session's order of 2026-12-29 23:40 (`gates/week_1228/inbox/frame-floor.md`) on the reports `gates/week_1228/reports/frame-floor_01.md` and `_02.md`.

**Outcome.** Open; built 2026-12-29, off. With most stations of a dense network moved during a stop the harm comes from the moved stations that stay held, not from the number that leaves. On spent stops the built engine opens
all 45 about the field's places: no wrong link-epoch at 22 true fields (today's posture: 6,564), three false fields of three given back, the field's own bytes where few stations moved. The rule for when it acts and the judge
were chosen on these stops, so neither is proven, and the judge's first time has little room: at 20 minutes it keeps one false field of three. An arming waits for a second reading and a draw on new stops.

## The rule

Stated in full in the head of `include/network/slip/StationMovePlace.hpp`.

| number | value | from |
|---|---|---|
| a station counts as moved | over 1.6 stated sigmas across | 1.5 cm over the 9.5 mm stated, on 22 seen stops |
| the share that has to be over it | 0.40 of the stations read (18 of 45) | the same stops: at most 15 where the field alone does as well, 19 and more at the others |
| the opened sigma | as stated across, 20 mm up | half and double gave the same (report 02, section 2); the up is read about a centimeter too small |
| beside the field or alone | 20 cm about the old place | one station of a fault, 126 mm off otherwise |
| the judge's times | 30, 45 and 60 minutes after the return | 30 from three false fields; at 10 one of them still fitted the wrong places. The later two are for a margin not met |
| the judge's margin | 0.15 of the stated mean square | the thinnest false field at 30 minutes stood at 0.24 (12.8 against 14.4 mm), the thinnest true one over 1 |
| a station's most | 5 cm in the shape | one far off does not decide for all |

## The two edges

The opening is route D's: `field_place` at every stop with a field (the count, whether it acts), `field_place_open` for each station with its place and sigma, beside route D's own `pos_open`. The judge writes `field_judge` each
time it is asked, with both numbers. Back to the old place is one `field_place_back` a station. Into the frame again is the response's own (`position_settled`, `frame_joined`), counted apart for a given place and
for a station that had gone back. The run's end has a line with every count.

**A restart between the return and the decision.** What the judge needs stands in the station's opening (`net::StationPositionGiven`, inside the declared field `pos`) and is written into the saved state's section of the
stations' positions as a line of its own (`PP`), only where there is one. A restarted run asks at the times still ahead. A build from before this card reads such a line as damage and starts that station at its held
coordinate.

## What it does not do

- A false field that is one shift common to all stations, or one on top of a true move, is not seen by the judge.
- Everybody moved by 3 to 5 cm is not read by the field, so nothing acts.
- The field's error is largely common to all stations: after the return the whole network may stand some millimeters to 2 cm off.
- A station opened without a place (beside the field or alone) does not go back with the others: it stands about its old place already and settles by itself.

## 2026-12-30: the built engine on spent stops

Commit 843127e00 (this branch, `main` 55ccbc7 merged in). Forecast frozen before each group of runs (`gates/week_1228/frame_floor/FORECAST_build.md`, `frozen_build.txt`); page `gates/week_1228/reports/frame-floor_03.md`.

**Key off:** 19 of 19 networks and 4,340 of 4,340 receivers the bytes of 55ccbc7; 7,956 unit cases, 7,899 passed, 57 skipped, 0 failed (`ff_build_off`). **The field's key alone:** the bytes of 22283fd at six stops of six (`ff_build_field`).

Two hours after the return; the tasks `ff_build_a` and `_b`, every run with exit 0:

| | today | the field | the proof engine | built |
|---|---:|---:|---:|---:|
| three quarters moved, 10 stops: right links | 0 | -3.4 % | +4.3 % | +3.5 % |
| the same: wrong link-epochs; stations over 2 cm, of 450 | 1,390; 361 | 1,674; 329 | 0; 12 | 0; 6 |
| a field with a shape, 3 stops: right links; wrong | 0; 5,148 | 0; 5,148 | +22.1 %; 0 | +21.3 %; 0 |
| a false field, 3 stops: right links; wrong | 0; 0 | 0; 0 | -8.0 %; 101 | -6.5 %; 34 |
| a part moved, 16 stops: right links; wrong | 0; 26 | +4.2 %; 0 | +3.6 %; 0 | +2.6 %; 0 |
| the same: stations over 2 cm, of 720 | 236 | 110 | 6 | 6 |

The whole network stands 0 to 7 mm off two hours after the return at 28 of the 32 stops, and 11, 14, 14 and 16 mm at four of those with three quarters moved.

**Nobody is held now, and that has a price.** The proof engine still kept one station of 45 at its old place at 1 mm, the one least shown to move. Without it the right links are 0.8 percent lower with three quarters moved and 1.8 percent lower at the nine stops
where a part moved and the key acts. That this is the cause is by reading: nothing else that acts differs between the two engines at those stops, but no run held one station in the built engine.

**One step to each side** (`ff_build_steps`; a step is run where a decision changes):

| | lower | taken | higher |
|---|---|---|---|
| share | 0.35: no change | 0.40 | 0.45: one stop (nsim_3, fault) goes to the field: +9.9 % right links for +7.0 %, 3 stations over 2 cm for 0 |
| limit, sigmas | 1.4: one stop more acts (nsim_2, fault): -1.3 % for +4.5 % | 1.6 | 1.8: the same stop as share 0.45 |
| first time, minutes | 20: **one false field of three is kept**, 18 mm off, 305 wrong | 30 | 45: all three go back, wrong 196 for 34 |
| margin | 0.10: no change | 0.15 | 0.20: no change; 0.50: the thinnest false field is asked again and goes back at 45 minutes |

At 30 minutes the true fields lead by 1.3 to 5.1 for the given places, the false ones by 0.22, 1.16 and 2.49 for the old. The thinnest false one led by 0.4 for the wrong side five minutes earlier. A margin of 0.50 would ask
again in such a case where 0.15 may keep a false field for good; it was not taken, because it was seen on these stops only.
