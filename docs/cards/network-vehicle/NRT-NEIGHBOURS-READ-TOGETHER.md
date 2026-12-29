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

**Outcome.** Open; built and judged 2026-12-29, off. In two Oregon stops with 5 cm moved the network holds 27 percent more right link-epochs and opens one station at rest where today's unit opens twelve; on the
four days it was built on, wrong link-epochs fall from 1,957 to 384. Off Oregon and with nothing moved the products are the same bytes. The frame's floor keeps some of the stations it names closed, and the wrong
links that are left stand there (last heading). At the desk, on days no form had seen, 89 percent of the Oregon stations moved by 5 cm are read and none of 20,000 readings at rest; the side is never taken wrong.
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

## 2026-12-29: the build

Branch `net/block-reading-2026-12-29` from `int/2026-12-01` at 489d57e: 647a1a0 (the scan, the stage, the key), 783ca2f (the scan reads as its steps, no number moved). The scan in the engine equals the desk's
form in 86 of 86 cases (groups, stations, displacements to 0.005 mm; `D:/GnssProcessorSupport/gates/week_1228/block_reading/port/`). Time: 34 ms a stop with 45 to 60 stations, 3 to 6.5 s with 300 made-up
stations that see 32 satellites each, once per stop.

**Seen stops** (the further draw of card RDS; development, they judge nothing). Wrong and right are link-epochs of the hour after the return, unlike or like the uncut day free of frames.

| Oregon, four days, 73 moved | wrong, off and on | right, off and on | named by the block | at rest named |
|---|---|---|---|---|
| by 5 cm | 1,957, **384** | 212,550, 209,095 | 60 | 0 |
| by 10 cm | 1,229, **84** | 215,270, 221,277 | 68 | 0 |

On days 311 and 314 by 5 cm, where nobody was opened, route B's window now opens with the block's stations and route B opens three stations at rest (GTPS00USA twice, ONAB00USA).

## 2026-12-29: the judged stops

Forecast and bars frozen 11:26:06 before any of the runs (`FORECAST_build.md` there, 1023f21a531aa2c6). Tip 783ca2f, key on against off, Linux: the second hour and block of four days kept closed since the first
draw, and every station within 1,000 km of GOPE00CZE. The days themselves had been met by the desk's random trials, with other blocks. Right and wrong here against the same stop without the move, key off.

| stop | wrong, off and on | right, off and on | moved stations opened, off and on | at rest opened by the other routes, off and on |
|---|---|---|---|---|
| Oregon 316, 26 of 45 by 5 cm | 0, 0 | 47,752, **56,829** | 24, 26 | 5, **0** |
| Oregon 318, 27 of 45 by 5 cm | 0, 0 | 40,081, **54,757** | 22, 24 | 7, **1** |
| Oregon 316 by 10 cm | 397, 397 | 57,677, 57,677 (the same bytes) | 22, 22 | 0, 0 |
| Oregon 318 by 10 cm | 0, 0 | 57,116, 56,908 | 27, 27 | 0, 0 |
| global 143, 6 and Europe 10 of 54, by 5 and 10 cm | 0, 0 | the same bytes | all, all | 2, 2 in each |
| global 145, 7 of 54, by 5 and 10 cm | 0, 0 | the same bytes | all, all | 3 and 0, the same |
| nothing moved, four stops | 0, 0 | the same bytes | none | none |

- **The block names nobody at rest** in any of the fourteen arms, and its displacement is within 4.2 mm across of the planted one.
- **One bar is missed by 3 mm:** no station that the block opened was to end the hour more than 2 cm from its place, and KFRC00USA (day 318 by 10 cm) ends 23 mm off. It does so without the key as well.
- **The key acts through which stations are opened, and through nothing else:** where the same stations are opened without it, the products are the same bytes.
- **The gain is right links, not fewer wrong ones:** in the two stops by 5 cm nobody holds a wrong link without the key either, but route B opens 12 stations at rest, and they lose theirs. With the key 27 percent
  more right link-epochs are held.
- **The frame's floor is what is left.** All 397 wrong link-epochs of the judged stops stand at four stations that stayed closed: 339 at the three that the block named and the floor refused (YONC00USA, JIME00USA, RSBG00USA),
  58 at KFRC00USA, which it did not name. By 5 cm on day 318 the floor refused four, and three of them end the hour 5 cm off.

**Receivers on these products** (they start at the return and run the hour; each about its own place on the stop without the move; `users_read.py`, `last20.py`). Only the two Oregon stops by 5 cm and day 318 by 10 cm can
differ, the other products being the same bytes.

| 5 cm, on less off, 3D | middle, median of the hour | worst | middle, last 20 minutes (after the fact) | worst |
|---|---|---|---|---|
| day 316, 12 receivers at rest | -1.7 mm | **+13.4** (LFLO) | -2.7 mm | +2.6 |
| day 318, 12 receivers at rest | -9.2 mm | **+41.6** (CHZZ) | -8.5 mm | +6.2 |
| the opened stations' own receivers, 6 and 6 | +0.9, -10.2 mm | +4.0 | -1.7, -6.8 mm | +16.2 (JIME) |

- **The bar of 5 mm is missed by two of 24 receivers at rest.** Both have their first fix after 45 and 36 minutes, and their hour's median lies in the convergence, where they are off by decimeters on any of the products.
- The first fix comes earlier with the key at 7 of 22 receivers, later at 1. By 10 cm on day 318 no receiver at rest moves by over 0.7 mm.
