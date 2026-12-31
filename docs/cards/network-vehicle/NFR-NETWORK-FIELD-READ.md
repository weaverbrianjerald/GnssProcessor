# NFR: how the stations of a dense network moved during a stop, read as one smooth field

**STATUS**

- **id:** NFR
- **topic:** network-vehicle
- **status:** open
- **summary:** An earthquake during a stop of the network moves neighboring stations alike, each by its own amount. The reading by groups (card NRT) gives a group one displacement and
  finds about half of such a field. Here the stations over the stop are read as one smooth field of displacements, and those shown to have moved go to route D, each with its own. Built,
  default off, in no reference file. Judged with card SNP's key on three draws of unseen cases; not armed (last heading).
- **knobs / posture:** `network.station_open_move_field` (default false). Needs `network.station_open_move`, `network.ring_fix.network_stop_test_stations` and
  `network.cycle_slip.if_phase_td_wet_delay`. Refused together with `network.station_open_move_block`.
- **code:** `include/math/FieldRead.hpp` (the model and the rule) on `include/math/PatchModel.hpp`, `include/network/slip/StationMoveField.hpp` (its place in route D), the stage
  `passAStationMoveFieldStage`.
- **run dirs:** cluster pages `D:/GnssProcessorSupport/gates/cluster_drop/done/fr_*`; desk `D:/GnssProcessorSupport/gates/week_1228/block_floor/desk/`, the build's comparison `D:/GnssProcessorSupport/gates/week_1228/field_build/`.
- **source:** the managing session's order of 2026-12-29 (`gates/week_1228/orders/field_build.md`) on the desk report `gates/week_1228/reports/block-floor_02.md`.

**Outcome.** Open; stage A, the code, built 2026-12-29, off. On all 478 saved desk stops the engine's form gives the desk form's answer: the same stations opened, at rest and alone, places within 0.004 mm. At
the desk, on two days that no version of the form had met, it reads 80 to 87 percent of the stations moved by over 3 cm in a field that falls off with distance, where the reading by groups finds 51 to 53
percent, and opens 2 of 10,878 stations at rest. It reads dense networks only and knows them by geometry. Stage B, the proof: two simulator's halves on unseen stops show the gain, and both refuse an arming where three quarters of the network moved. Oregon's half has not run. With card SNP's key three draws of unseen cases are read; the two
were not armed in round 66, for what a give-back costs the receivers in its first half hour (last heading).

## What it does not do

| case (desk, an hour's stop with precise clocks unless named) | read |
|---|---|
| everybody moved by 3 to 5 cm | 0 to 6 percent: it looks like the satellites' own error |
| a move of 1 to 3 cm | about 3 percent; the ruling keeps the rule at 5 mm by 3.09 sigma, and the proof counts what such stations do afterwards |
| a station near the fault, far above its neighbors | set apart as alone and left to route D, which reads such a move by itself |
| a stop of two hours | 39 percent of 4 to 6 cm, 92 percent above; 12 of 2,509 stations at rest opened |
| fewer than 8 stations | not tried, so not read |
| a worldwide network | not read: the desk opened 84 of 4,730 stations at rest there, with places 6 cm off |

## The rule

Stated in full in the head of `include/math/FieldRead.hpp`. What the satellites show of a station is the field, the network's own place, and at a price a displacement of the station alone.

| number | value | from |
|---|---|---|
| sizes and lengths of the field | 1 to 32 cm, 50 to 800 km; up half of across; each weighed by its evidence | the desk |
| the network's own place | 8 mm across and 16 up after an hour, with the root of time | 216 quiet sides: within 6 mm in half, 27 mm at most |
| what a field has to be worth | ln(1 / level), level 0.001 | `network.ring_fix.network_stop_test_level` |
| the price of a station alone | ln(N / level), at most six | the desk |
| moved | over 5 mm by 3.09 sigma | the ruling of 2026-12-29 |
| satellites' parts | over 10 cm nothing is read | the desk |
| dense | three others within 600 km, for 75 percent of the network and 8 stations or more | below |

**Dense by geometry.** The thinnest networks the desk tried are 8 stations drawn from Oregon's 45: over 2,000 draws the third nearest is 591 km away at most. Oregon's own third is within 190 km at every
station. In the worldwide network of 54 stations 10 have three others within 600 km, in the simulator's of 60 none (`field_build/dense.txt`). A station without three others near by is left out, and
the rest are read only if they are three quarters of the network. The run says at its start which it is, and each stop has an event and a counter.

## The two edges

The opening is route D's: the opened sigmas at this epoch, the guards, the frame's floor. Each stop writes one `field_read`, and each station that moved or stands alone one `field_station`, under STATION_OPEN.
The way back is the response's own: a station settles and rejoins the frame by its own estimate. The stations shown to stand at their places are named and counted, so that the frame's floor can be set on
them later; it does not read them yet.

## 2026-12-29: stage A, the code

Branch `net/field-read-2026-12-29` from `main` at 1041932. The noise step of `math/PatchModel` now takes a displacement for every station; the reading by groups asks through it, with the same numbers.

**Against the desk form** (`fields2.py` 7e859ecc642e07c2 with `n_field.py` 66b7cbb34326af53) on 478 of its stops: the 392 of its final table (days 316 and 318, seven kinds), 14 with everybody moved, and
72 with 8, 12 and 20 stations drawn from Oregon's. The verdict of the stop, the stations opened (3,544), those at rest, those alone and the field's size and length are the same in 478 of 478; the places differ
by 0.004 mm at most (`field_build/compare.txt`).

**Against a solve written out in the test** (every value's covariance in one matrix, no average): evidence to 0.00001, displacements to 0.0001 mm, the covariance, and the stations alone, each worth its
price where no other is.

| time of a stop | 45 stations | 100 | 300 |
|---|---|---|---|
| one thread | 0.03 to 0.07 s | 0.16 to 0.24 s | 2.5 to 2.8 s |
| eight threads | 0.03 to 0.07 s | 0.10 to 0.11 s | 1.5 to 1.8 s |

Measured with other runs on the machine (`FieldReadTime` in `tests/test_field_read.cpp`, disabled by default, and `field_build/times.log`). The desk form needed 0.25 s and 6 s. Of the 300 stations' time 0.5 s is
the screen of slipped arcs, which the reading by groups shares. A stop is read once.

**Key off** (cluster, e8cf86f against 1041932, forecast frozen): 19 of 19 products and every table of the record's networks equal to the byte (`fr_off_b`). The first task did not compile under Linux: the
merged Windows build had hidden a missing include, and that the Windows headers define `near` and `far`. One unit case of the new ones failed there on a bound that depended on the draw; it now
stands on 720 other draws.

**Is it alive in the engine?** Four spent stops, key on against off, a check of the wiring that judges nothing (`fr_wire_b`):

| stop | what is read | planted stations named | others named | the products |
|---|---|---|---|---|
| Oregon 311, 18 moved by 5 cm | a field | 15, all opened (nobody without the key) | 0 | differ from the return on |
| Oregon 315, 17 moved by 5 cm | a field | 17, all opened (nobody without the key) | 0 | differ from the return on |
| worldwide 144, by 5 cm | not dense: 10 of 54 in reach | none read | none | the same bytes |
| worldwide 144, nothing moved | not dense | none read | none | the same bytes |

The stations called at rest, 6 and 9, had not moved. On day 311 the opening starts route B's window, and route B opens GTPS00USA, which is at rest, as it does beside the reading by groups.

**Not done in stage A:** a proof run. Links, integers, receivers, and what becomes of the stations moved by 1 to 3 cm are stage B's.

## 2026-12-29: the small mend, and the trial of stage B

**The mend** (38ad4ed, only with the key on; from the second reading of stage A). A stop after which no station has a value writes its `field_read` event (`no_values`) and its counter. The line at the run's start says that
each stop judges the density again, from the stations that have values over it. With the key off nothing of it is reached: the stage returns at the key, and `fieldRead` has no other caller. Two new unit
cases; the suite on the cluster: 7,931 cases, 7,874 passed, 57 skipped, 0 failed (`fp_unit_a`).

**The trial** (ae3b099; four spent stops of an hour, two on the dense simulator bed and Oregon 311 and 315; it judges nothing; `gates/week_1228/field_proof/`). Two hours after the return, eight stops with a
field that falls off by 7 cm or a fault off the coast:

| | key off | the reading by groups | the field | opened by hand |
|---|---:|---:|---:|---:|
| moved stations opened, of 125 | 51 | 74 | 108 | 123 |
| over 3 cm from their place at the end | 71 | 48 | 16 | 3 |
| wrong link-epochs | 1,726 | 1,342 | 0 | 0 |
| right link-epochs, thousands | 891.6 | 894.3 | 906.8 | 914.7 |
| stations at rest opened, of 119 | 1 | 4 | 1 | 1 |

**Where 34 of 45 stations moved by 5 cm the key does harm** (four stops): stations at rest opened 25 for 10, right link-epochs 389.9 for 440.2 thousand. The stations opened by hand do harm too (18 for 10, 408.0): the frame's
floor lets 22 leave, the others that moved hold the frame, and route B's window opens the ones at rest. Wrong link-epochs fall there, 388 for 1,390.

The forecast of the proof is frozen (`FORECAST_field.md`, c15ee3e020a00692): the dense simulator bed and Oregon 2026 days 307 to 309, no run made. Receivers have not been tried.

## 2026-12-29: its stations do not start route B's window

**The mend** (6e6ff7a, only with the key on; the managing session's ruling of 19:09). The field has asked every station of the network at once. Route B's screen, run at the same epoch on a frame that part of the
moved stations still hold, asked again and opened the ones at rest. Route D now starts the window only when a group of its stations was not read in the field, and route A starts none on their account. A
stop where the window was not started has an event (`field_window`) and a counter.

With the key off: 19 of 19 networks the same bytes as `main` at 1041932 in the product and every table; 7,934 unit cases, 7,877 passed, 57 skipped, 0 failed (`fp_off_a`).

**The trial again,** the same four spent stops (`fp_trial_c`; it judges nothing):

| | key off | before | with the mend | opened by hand, with it |
|---|---:|---:|---:|---:|
| field and fault: moved stations opened, of 125 | 51 | 108 | 100 | 123 |
| the same: stations at rest opened, of 119 | 1 | 1 | 0 | 0 |
| the same: right link-epochs, thousands | 891.6 | 906.8 | 919.9 | 915.5 |
| three quarters moved: at rest opened, of 44 | 10 | 25 | 6 | 11 |
| the same: right link-epochs, thousands | 440.2 | 389.9 | 423.4 | 404.8 |
| the same: wrong link-epochs | 1,390 | 388 | 1,284 | 572 |
| the same, simulator: receivers that lose their lasting fix, of 48 | | 0 | 8 | 12 |

What is left there is the frame's floor, which lets 22 of the 34 leave, and route C's sweep at the return, which opened the six at rest. **Receivers** (simulator, last 20 minutes, against the key off): the middle
4.6 mm nearer with the field, 0.4 mm with the fault; 4 worse by over 5 mm and 31 better, of 95 read; the control started five minutes later: 8 and 1.

## 2026-12-29: the simulator's half of the proof

Engine 5a58227, frozen forecast c15ee3e020a00692 with two addenda; stops drawn and met by nothing before (`gates/week_1228/reports/field-proof_03.md`, tasks `fp_sim_*`). Two hours after the return:

| | key off | the reading by groups | the field | opened by hand |
|---|---:|---:|---:|---:|
| fields and fault, 9 stops: moved stations opened, of 137 | 60 | 89 | 117 | 137 |
| the same: over 3 cm from their place at the end | 72 | 38 | 10 | 1 |
| the same: right link-epochs, thousands | 1,026.5 | 1,035.7 | 1,076.4 | 1,062.5 |
| every moving case, 16 stops: stations at rest opened, of 302 | 2 | | 0 | |
| the same: wrong link-epochs (by the truth) | 26 (104) | | 0 (0) | |
| three quarters moved, 3 stops: wrong link-epochs | 0 | | 355 | 331 |
| the same: receivers that lose their lasting fix, of 72 | | | 12 | 0 |

Receivers beside the fields, the fault and a small block: 7 worse by over 5 mm and 131 better, of 242 read, the middle 6.2 mm nearer. Nothing moved and everybody moved: the bytes of the key off.

**It refuses:** the wrong link-epochs and the lost fixes come from one of the three stops with three quarters moved, where 29 stations are named and the frame's floor lets 22 leave. **Not shown:** a restart inside a stop.

**Limits found.** A stop is read only from 900 s on (`max_gap_s` of the ring fix): after 5 or 12 minutes nothing is read, with no event and no counter. A saved state older than 900 s is refused, so a restart
inside a stop that is read starts cold. The GPS-only reference files cannot take the key: they do not arm `network.station_open_move`.

**What "not read in the field" means** (second reading of the two mends): not named by it. A station that route D had read by itself as well counts as the field's and does not start route B's window. One gap,
only with the key on: two stations by the field and one by route A withhold the window without an event or a counter.

## 2026-12-29: it stands back where it names more than the frame's floor lets leave

**The rule** (2e6fc1d, only with the key on; the managing session's rulings of 20:42 and 20:56). The floor is asked before the hand-over. If more of the named stations would leave the frame than may, nobody is handed over
and the routes answer as without the key, with an event (`field_stands_back`) and a counter. The run's start names the shortest stop that is read: over 900 s. Key off: 19 of 19 networks the same bytes as 1041932;
7,936 unit cases, 7,879 passed, 57 skipped, 0 failed (`fp_off_b`). On 22 spent stops: the bytes of the key off at the four where over 22 were named, those of the engine before at the other 18 (`fp_carry_a`).

**Left for the piece on the frame's floor:** on the spent stops the rule takes away all 355 wrong link-epochs beyond the key off and 12 of the 20 receivers' lost fixes. The other 8 stand at one stop of the first trial
(simulator b) where the field named 14 of the 34 stations that moved, under the floor's 22; opened by hand 12 are lost there. No count of the field's own estimates tells such a stop from a wide field that the
network follows well (`fp_est_a`).

**A second simulator's half,** three stops in hours met by nothing (`fp_pm_1`, `_2`, `_n`; addendum 3, `gates/week_1228/reports/field-proof_05.md`):

| | key off | the reading by groups | the field | opened by hand |
|---|---:|---:|---:|---:|
| one 7 cm field and two faults: moved stations opened, of 25 | 9 | 15 | 22 | 25 |
| the same: over 3 cm from their place at the end | 16 | 9 | 2 | 0 |
| the same: right link-epochs, thousands | 371.1 | 371.1 | 383.3 | 381.8 |
| a 15 cm field over 43 of the 45 stations | | | stands back | |
| three quarters moved, first stop: named; right link-epochs | | | 20; -2.3 % | -1.0 % |
| second stop | | | 13; **-7.1 %** | +4.3 % |
| third stop | | | 33, stands back | -5.6 % |

No wrong link-epoch in a field or a fault, nobody at rest opened by it, no receiver that loses its fix. **It refuses** at the second stop with three quarters moved, where the field names too few to stand back. Of ten such stops
met so far it named 22 or fewer at four.

## 2026-12-30: two harms of the second simulator's half, asked for by the second reading

At the second new stop with three quarters moved the field has 35 wrong link-epochs, the key off and the answer by hand none, and 18 of 24 receivers are worse by over 5 mm (opened by hand 18 as well)
(`gates/week_1228/reports/field-proof_05.md`; `gates/week_1228/field_build/SECOND_READING_4_reader-c.md`, remark 1).

## 2026-12-30: three draws together with the place key; not armed in round 66

Proven on three draws of unseen cases; not armed in round 66: receivers started at the network's return stand 3 to 149 mm from today's in the first half hour after a give-back; the arming waits for a give-back that costs the receivers less, or for the end-to-end check. The table, the losses and the receivers are in card [SNP](SNP-STATIONS-NEW-PLACES.md), last heading: the two keys were judged together (`gates/week_1228/reports/frame-proof_04.md`, `_05.md`, `_06.md`) and are armed
together or not at all. The guard of this field against a wide reading that the network does not confirm comes with the place key. At the reference networks the keys do not act: the same products with them and without in 19 of 19
(`gates/cluster_drop/done/r66_cut_frame`); on the simulator's stop the run writes one event more, `field_read`, which says that nothing was read.
