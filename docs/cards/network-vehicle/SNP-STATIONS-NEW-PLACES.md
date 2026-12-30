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

**Outcome.** Open; the code built 2026-12-29, off. Measured before the build on a proof-only engine and spent stops: with 34 of 45 stations moved the harm comes from the moved stations that stay held, not from the number
that leaves. Opened about the field's place they give no wrong link-epoch in ten stops where the posture of the day has 1,390, and a false field is given back in three cases of three. The rule for when it acts and the judge
were chosen on stops already seen, so neither is proven. An arming waits for a second reading and for a draw on new stops.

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
