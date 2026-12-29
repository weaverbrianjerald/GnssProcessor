# NRT: stations that moved a few centimeters during a stop, read together with their neighbors

**STATUS**

- **id:** NRT
- **topic:** network-vehicle
- **status:** open
- **summary:** A form for dense networks, where a station has others within 1,000 km. Over an hour's stop of the network one station does not show a move of 5 cm, and the armed stop
  unit opens nobody or, beside a block that moved, stations at rest. Neighbors see the same satellites' parts: read together they show which stations moved alike and which
  side is at rest. With `network.station_open_move_block` route D gets those stations as read, with their group's displacement. Built, default off, in no reference file.
- **knobs / posture:** `network.station_open_move_block` (default false). Needs `network.station_open_move`, `network.ring_fix.network_stop_test_stations` and
  `network.cycle_slip.if_phase_td_wet_delay`.
- **code:** `include/math/PatchModel.hpp` (the model of a stop), `include/math/PatchScan.hpp` (the rule), `include/network/slip/StationMoveBlock.hpp` (the bridge to route D),
  the stage `passAStationMoveBlockStage`.
- **run dirs:** desk and real stops `D:/GnssProcessorSupport/runs_br/`; pages `D:/GnssProcessorSupport/gates/week_1228/block_reading/`.
- **source:** the managing session's orders of 2026-12-29 (`gates/week_1228/orders/block_reading.md`, `block_reading_ruling_01.md`); report `gates/week_1228/reports/block-reading_01.md`.

**Outcome.** Open. At the desk, on days no form had seen, 89 percent of the Oregon stations moved by 5 cm are read and none of 20,000 readings at rest; the side is never taken wrong.
The first form was refuted for the worldwide network by one station at rest, opened with its nearest neighbor 2,600 km away; the built form names a station only beside another of its
group within 1,000 km. That rule, and handing on the group's displacement alone, were chosen after the draw was read, so the build is judged on stops kept closed until then.

## What it does not do

It comes before the rule, because it bounds where the key is worth arming.

| case (desk, an hour's stop unless named) | read |
|---|---|
| a field of displacements that falls off with distance, 7 cm at its middle | 46 percent of the stations over 3 cm, single places up to 4 cm off |
| a stop of two hours, Oregon, 5 cm | 41 to 49 percent |
| broadcast clocks | nothing by 5 cm, 82 percent by 20 cm; nobody at rest |
| a station that moved alone | never; it stays with route D |
| stations further than 1,000 km from the next | never |

## The rule

Stated in full in the head of `include/math/PatchScan.hpp`. In short: every station with its k nearest, for every k, is asked whether they moved alike, with the satellites' parts, the
wet delay's growth and the offsets averaged out; a set pays for its choice as a patch of neighbors and must stand without any one of its stations; the group that stands at zero by the
satellites' parts is at rest; a group is taken when it is shown to have moved by more than 2 cm and the answers that hold it at rest have less than the level of the weight; and each of
its stations has to say so by its own values.

| number | value | from |
|---|---|---|
| level | 0.001 | `network.ring_fix.network_stop_test_level` |
| least group | 3 | `network.station_open_group_min` |
| tolerance of a place | 2 cm | a fifth of a narrow-lane cycle |
| neighbor | 1,000 km | the distance over which the model lets the wet delay's growth be shared |
| a station's floor across, its wet growth, the shared one | 4, 7 and 7 mm after an hour, with the root of time | stations at rest on nine days of the building set |
| a slipped arc | 6 nats | about one arc in 400 |

## The two edges

The opening is route D's: the opened sigmas at this epoch, the arcs kept or restarted on what the displacement left, the guards and the frame's floor. Each group writes `block_read`,
each station of a group that is not at rest `block_station`, both under STATION_OPEN. The way back is the response's own: a station settles and rejoins the frame by its own estimate. The
frame's floor stays (at most half of the frame opens at one epoch); its refusals are counted on the run-end line.
