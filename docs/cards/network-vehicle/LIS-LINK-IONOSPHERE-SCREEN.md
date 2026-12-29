# LIS: the link ionosphere screen, a held pair against its neighbours at one epoch

**STATUS**

- **id:** LIS
- **topic:** network-vehicle
- **status:** open
- **summary:** Registered 2026-12-21. The network holds Galileo pairs one wide lane off, 3 cycles on E1 and 4 on E5a, which the ionosphere-free phase cannot see and the ionosphere shows as 0.565 m. The screen reads every link's ionosphere against its neighbours' at the epoch, refuses such a decision, releases such a hold and cuts such a tree edge. Merged default off in round 50c. On the two design days the engine leaves no wrong lane that the reader can see; on three unseen days it refuses five of eight wrong decisions, releases the other three after 5.5, 29 and 69 minutes, and refuses no right one. The record's 18 rows are byte-identical with it on. It should not be armed beside the wide-lane window test. Armed 2026-12-22 in the 14 reference files (section 12). On eight Oregon days on the armed files: 129.7 hours on wrong integers without it, 3.8 with it (section 13). After a stop of the whole network it costs no integer beside the test of the held integers; without that test the two runs lose different stations (section 14). Its zero rule, a sharper refusal of new links, is armed since 2026-12-27 in the same 14 files (sections 16 and 17).
- **dates in the text:** 2026-12-21 to 2026-12-28
- **knobs / posture:** `network.ring_fix.link_iono_screen` (default false), `network.ring_fix.link_iono_screen_false_per_day` (default 1.6). The first is ARMED since 2026-12-22 (the 14 GPS and Galileo and GPS-only reference files), the second PARAM and in no reference file. Form B's key (`link_iono_screen_refuse_at_zero`, the zero rule, section 11) is merged since round 51 and ARMED since 2026-12-27 in the same 14 files (sections 16 and 17).
- **code:** branch `net/link-iono-screen-2026-12-21` from `int/2026-12-01` at d6ee868. `network/qc/LinkIonoScreen` (the test), `network/ar/RingFixScreen` (what it reads and does).
- **run dirs:** `D:/GnssProcessorSupport/runs_lis/_rap_LS{0,1}_*` (the proof, and the unseen days with the screen on), `D:/GnssProcessorSupport/runs_wl1/_rap_WL_n{315,317,319}_24` (the unseen days, screen off), `runs_lis/_rap_LB_*` (with the window test), `runs_pair/_rap_LIS_*` (the record's rows). **The run folders of sections 6 to 14 were deleted on 2026-12-27** (cleanup of drive D). Each one's `arm.json` and `launch.json` are in `D:/GnssProcessorSupport/gates/week_1221/cleanup_1227/kept_arms/`, the list in `vrs-rover.tsv` beside it. The runs of section 16 followed on 2026-12-28 (`_rap_LF*`, `_rap_FB_*` but for the simulator's, `_rap_FC_*`, `_rap_FN_*`, `_rap_N5*`, `evseed_*`, `evleg_*`; the settings of the last two are not kept, a note in their folder says how to make them again). Still there: `runs_lis/_rap_LZ_n{311,313,314,315}_24` (card ESU2 rests on them), `_rap_LA1_n{316,318}_24`, `_rap_LN4_w1_n317_24` and the cut observation files (the stop unit's proof), `_rap_FB_GE15_sim_6`. Desk readings: `D:/GnssProcessorSupport/gates/vrs_rover_1221/` (the cases) and `D:/GnssProcessorSupport/gates/link_iono_screen_1221/` (the test on paper, the forecast).
- **source:** the managing session's order of 2026-12-21 (`gates/week_1221/orders/link_ionosphere_screen_order.md`), after the desk report `gates/week_1221/reports/vrs-rover_02.md`.

**Outcome.** On five Oregon days the screen takes nearly all of the time on a wrong lane away: from 38.7 hours to none that the reader sees on days 316 and 318, on which it was designed, and from 38.7 to about 4.3 on days 315, 317 and 319, which it had not seen. It refuses no right decision and opens two right links a day, most of them while setting. A rough ionosphere puts up to 19 % of the links out of its reach. One case failed: ONAB E02 on day 316 moved the whole satellite to its lane. The record's 18 rows are byte-identical with it on. Beside the wide-lane window test two satellites lose their integers for hours (section 11). Armed 2026-12-22 in the 14 reference files (section 12). On the armed files, eight Oregon days: 129.7 to 3.8 hours, and no good station taken out where without it three were (section 13).

## 1. The fault

On the two Oregon days 14 Galileo links are held one wide lane off, for 1.5 to 7 hours each (0.44 and 0.17 % of the
Galileo link-epochs), and one GPS link on day 318. The global network of day 146 holds two at REYK, one of them for
4 h 27 min. In every case the code averaged over the held arc stands on the neighbours' lane, within 0.12 cycle. The
decision was taken 23 to 55 minutes into a low pass, on code still 0.4 to 1.3 cycle off, with a stated wide-lane sigma
6 to 17 times smaller than the error. The link's own phase residual stays under 7 mm, because the pair (3, 4) moves the
ionosphere-free phase by 5.6 mm.

## 2. The test

One epoch and one satellite system: ionosphere = a level, an east and a north slope per satellite, and one offset per
station, weighted by the squared sine of the elevation, over every link whose pair is whole. A link about to be decided
is read at the pair it would take: the geometry-free phase turns the two floats' distance to the pair into a move of
the ionosphere, with no other quantity.

1. The largest misfit of a link to the fit without it, over the scale without it, is read against Student's t. Beyond
   the critical value the link leaves and the rest is read again.
2. Each link that left is read against the links that stand. It is named when zero is refused, a whole step of its pair
   is not, the same holds with any one other link of its station or satellite let go, and most links of its station and
   of its satellite stand.

**Nothing is set but the rate.** The level is a share of the refusals a day accepted over the network, by the time the
epoch covers and the links it tests: 1.6 a day is 1e-6 a link and epoch on 45 stations at 30 s. The steps follow from the
frequencies: 0.565 and 1.131 m for Galileo E1/E5a, 0.628, 0.711 and 1.338 m for GPS L1/L2 (a wide lane one or two cycles
off; this limit of two is the one number carried over from the desk reading). The least number of links follows from
the fit having to exist without the link. The reach follows from the scatter: a link whose critical value reaches half
a step is not tested.

**No distance is needed.** With a limit of 300, 600 and 1,000 km the Oregon verdicts are the same as without one. On
the global network of day 146 a limit would open 5 to 10 European stations, none with a wrong pair; REYK has no
neighbour at any of the three. Without a limit a flat surface over the globe leaves metres, and 0 of 55 stations are
tested.

## 3. The events, at both edges

| The link | Closed | Opened again |
|---|---|---|
| About to be decided | Refused, cause `neighbours`; the count of equal epochs starts again | The ring fix's own gate; the pair it brings is tested at that epoch |
| Held | Released before the next PASS B by the monitor's path, trigger `neighbours`; both bands' carried entries open; the integer mark leaves the wire's link record in the same epoch | The same |
| A tree edge | Cut at the next election by the chain's slip row, cause `tree_edge_split`; its mark leaves the wire in the same epoch | It returns as a chord, then the same. Named again while its last cut is younger than the ring fix's event window: counted, not cut twice |
| Not tested | Decided and held as without the screen; counted by cause (few links, lone station, wide scale, not told apart, split evenly) | |

The pair is never moved. The code-based guard moved it, and on the simulator 12 of its 13 moves took a right link to a
wrong pair (`network.ring_fix.nn_guard`).

## 4. The proof

The forecast, one number a reading and what falsifies it, is
`D:/GnssProcessorSupport/gates/link_iono_screen_1221/FORECAST.md`. The runs belong to round 50c.

## 5. What it does not reach

- A station without neighbours keeps the fault. The decision itself (a wide-lane sigma that slow code error exceeds) is
  another item.
- The first three links of a rising satellite, and the fourth, cannot be told apart: a wrong one among them stands until
  the fifth. ONAB E02 on day 316 is such a case, for five minutes.
- A reader of the network's trace files, not of its wire, sees a named hold as held for the one epoch before its release.

## 6. Results, 2026-12-22: the proof on round 50c's engine

Engine m1221r50c (sha256[:16] 5d2307984133e08d), runs `D:/GnssProcessorSupport/runs_lis`, all exit 0. Full text:
`D:/GnssProcessorSupport/gates/week_1221/reports/vrs-rover_05.md`, with its correction of 02:37.

| Reading | Forecast | Result |
|---|---|---|
| Control, the same engine with the key off, days 316 and 318 | | products byte-identical to the kept runs |
| Global network of day 146 and the simulator, screen on | no link tested | products and traces byte-identical, 0 link-epochs tested |
| Eleven known wrong decisions | ten refused at the decision | nine refused; ONAB E13 never came up wrong; ONAB E02 failed |
| Wrong Galileo link-epochs, days 316 and 318 | under 0.03 % | 3,190 to 0 and 1,196 to 0; at most 0.02 and 0.01 % with what the reader leaves out |
| Wrong GPS link-epochs, day 318 | | 260 to 0 |
| Galileo held share | within 0.3 points | 86.84 to 87.43 % and 86.86 to 86.93 % |
| Users, 98 starts | first hold unchanged within 1 minute | **not a test of the screen** (correction below): paired median 0.00 minutes, no hold lost, hourly medians of the 3D error within 0.3 mm |
| Time, 45 stations, 24 hours | | 864 against 854 s, 852 against 854 s |

**Correction, 2026-12-22: the receiver runs of this section did not test the screen.** A receiver reads the ionosphere from the network's
log folder (`network.closed_loop.iono_file_logs`), and in all 98 starts and in the seven E02 runs that folder was the kept run's. Only the clocks
and biases came from the network with the screen. What the screen does to a receiver is not shown by them.

**ONAB E02, day 316, failed the forecast.** It was decided wrong at 08:47, before the satellite had enough links to be
tested. When the test could speak, four links stood against two. The screen follows the majority: it released GTPS, cut
the tree edge at P446, and the whole satellite was decided on ONAB's lane. The result is consistent, since the lane of a
whole satellite is a convention its phase bias takes up. The cost was 61 epochs on two lanes. The satellite's phase
biases on the wire moved by 0.29 m (E1) and 0.49 m (E5a) in half an hour without a new discontinuity count. Fourteen
receivers were run through that hour and none held E02 during the move, so what a receiver that holds it would feel is not
shown.

**A refusal costs waiting.** Nine links stood wrong for 33.5 hours together before; they now wait 6.7 hours for another
pair.

**The run-end line** compared pair numbers across a restart of an arc. It now says so and adds how many of the later
decisions stood the test (34ef9f2, round 50d). No run has printed it yet.

## 7. Results, 2026-12-22: three days the test had not seen

The frozen desk test and reader on the networks of Oregon days 315, 317 and 319 (engine m1221r50, screen off). Forecast:
`D:/GnssProcessorSupport/gates/link_iono_screen_1221/FORECAST_outside_sample.md`, written before the runs. Full text:
`D:/GnssProcessorSupport/gates/week_1221/reports/vrs-rover_06.md`.

| Reading | Forecast a day | 315 | 317 | 319 | |
|---|---|---|---|---|---|
| Galileo links on a wrong lane | 3 to 11 | 2 | 2 | 5 | below on two days |
| Their share of link-epochs | 0.10 to 0.55 % | 0.22 | 0.14 | 0.17 | met |
| At ONAB and YONC | two thirds | | | 4 of 9 over the three days | failed |
| GPS links on a wrong lane | 0 to 1, a tree edge | 1 tree edge | 2 tree edges | 1 decided | failed |
| Wrong link-epochs named | 88 % or more | 63.5 | 83.5 | 78.1 | failed on 315 and 319 |
| Tested and passed though wrong | none | 0 | 6.7 % | 0.1 % | failed on 317 |
| Wrong decisions named at the decision | four in five | | | 5 of 7 over the three days | missed |
| Right link-epochs named | 0 to 20 | 16 | 19 | 4 | met |
| Not testable, Galileo and GPS | 3 to 8, 3 to 5 % | 19.3, 14.7 | 3.8, 2.2 | 8.9, 4.2 | failed on 315 |
| Refusals of zero | 1,000 to 5,000 | 2,741 | 2,082 | 1,713 | met |

- **The eight wrong decisions another session found on these days** (code, neighbours and whole arc, `gates/week_1221/reports/orbit-design_04.md`):
  FWBD E32, ONAB E06, YONC E02, ONAB E08 and RSBG G06 are named at the decision, MDMT E02 after 6.5 minutes (two links on the
  satellite), ONAB E21 after 29 and FWBD E27 after 69 (scatter). The reader counts seven: the code arc of MDMT E02 starts
  after its decision.
- **No right decision was refused:** 0 of 7,859 that could be tested, of 10,384.
- **Six right links were named,** three held and three tree edges, two events a day. Five of them stand at 20 degrees or
  lower. The sixth, P023 E29, follows a real wave of the ionosphere of 0.33 m that passed in 15 minutes.
- **The limit is the ionosphere's roughness.** On day 315 from 16 to 20 h UTC the scatter at the zenith is 38 to 42 mm for
  Galileo, against 15 to 24 mm on the other four days, and 70 to 82 % of the Galileo links could not be tested.
- **The links that were tested and passed though wrong** are all at KFRC in the first hour and a half of day 317. The largest,
  G14, lies within 5 cm of its neighbours' surface, where a wrong lane shows 63 cm: the code reading is wrong there.
- **Five long tree edges stood wrong,** three of them at P446. The test names four, at once and after 3, 47 and 54 minutes.
  SEAS E34 (51 minutes at 17 to 20 degrees) was out of its reach.

## 8. Results, 2026-12-22: the engine on the three unseen days

Engine m1222r50d (sha256[:16] 7d47f39e620c72e4), screen on, runs `D:/GnssProcessorSupport/runs_lis/_rap_LS1_n{315,317,319}_24`. Forecast:
`D:/GnssProcessorSupport/gates/link_iono_screen_1221/FORECAST_unseen_engine.md`, frozen before the runs; 27 of its 29 lines are met. Full text:
`D:/GnssProcessorSupport/gates/week_1221/reports/vrs-rover_07.md`. The same engine without the screen gives the kept products to
the byte on all three days.

- **The engine acted on the 19 links the desk test names and on no other,** 17 at the same epoch and two up to a minute earlier.
- **The eight wrong decisions:** five refused at the decision, three released (MDMT E02 after 5.5 minutes, ONAB E21 after 29, FWBD
  E27 after 69). Seven came back on the right pair, 10 to 64 minutes after the first refusal or 15 after the release; RSBG G06 set
  before it was held again.
- **The five wrong tree edges it names were cut,** and the four that had the time were held on the right pair 15 to 16 minutes later.
  SEAS E34 was never named.
- **Six right links were opened** for 56 link-minutes in all. Two came back after 15.5 minutes on the same integers; four were
  setting.
- **Wrong Galileo link-epochs:** 0.216, 0.140 and 0.170 % before, 0.020, 0.015 and 0.015 % now. Held share: +0.08, -0.02 and +0.16
  points.
- **The satellites' phase biases do not step** at an action: within 0.15 cycle of the kept run with equal discontinuity counts, in 18 of
  19 cases. In the 19th the satellite had just risen and its count went up nearly every epoch in both runs.
- **What a rover sees:** beside the station a wrong link is 0.50 to 0.67 m off, a wrong tree edge 0.57 to 0.73 m. At a receiver 70 to 125 km
  away the plane moves by 1 to 15 cm in the median when the link is among the nearest that hold the satellite.
- **Failed:** the wall time, 1,319 against 879 s on day 315, 1,014 against 863 on day 317, 867 against 869 on day 319. Processor time is up
  7.5, 7.7 and 0.0 %. Stages that have nothing to do with the screen were slower too, beside other work on the machine.

## 9. Results, 2026-12-22: three forms of the refusal, on three more unseen days

Order of the managing session. A desk reading on the networks of Oregon days 314, 313 and 311, screen off, run by the session `orbit-design`
(`D:/GnssProcessorSupport/runs_wl1/_rap_WL_n{314,313,311}_24`). Forms, days and the rule for the proposal were frozen before the runs:
`D:/GnssProcessorSupport/gates/link_iono_screen_1221/FORECAST_decision_forms.md`. Full text: `gates/week_1221/reports/vrs-rover_08.md`.

| | A, as built | B, refused as soon as zero is refused | C, B and waiting while it cannot be tested |
|---|---|---|---|
| Wrong decisions stopped, by the frozen reader | 8 of 13 | 11 of 13 | 13 of 13 |
| The same by the longer list of `orbit-design` | 8 of 16 | 11 of 16 | 16 of 16 |
| Right decisions put off, of 11,601 | 1 | 4, for 1.5 to 10 minutes | 3,941 |
| Galileo held share lost, points a day | 0 | at most 0.002 | 2.6 to 3.0 |
| Link-minutes on a wrong pair until the screen names it | 58 | 14 | none |

- **By the frozen rule form B should take the place of A, and C should not be built.** On all eight days A stops 22 of 30 and B 26 of 30, for six more
  right decisions put off. B is not built. None of the three days had a rough ionosphere.
- **An edge of the phase datum that keeps the others out is not reached.** On day 317 ASHL E33 was the only link of its satellite with an
  integer for six hours, while thirty stations agreed with each other on another fraction (`orbit-design`). The screen needs five links with
  integers. The wide-lane window test can take such links away: the two have not been run together.
- **Correction of the line above, 2026-12-22:** the edge at ASHL is right. Raw double differences from the observation files put E33 there 0.02 to
  0.10 cycle from a whole number; the other thirty stations carry a wrong common level from the satellite's first minutes (session
  `regional-loss`, `gates/week_1221/reports/regional-loss_04.md`). The satellite was without integers for six hours and the screen could not see
  it, but the edge was not the cause.
- **A station can change lane as a whole.** On day 311 ONAB took three wrong pairs and a wrong edge within 21 minutes, and the test then
  named the older, right links as the minority.
- **Edges of the phase datum on a wrong lane:** seven more long ones, 14 over the eight days, half of them at P446.
- **Twelve links on which young networks of day 316 and the settled one disagree:** the young ones are right in all twelve
  (`gates/link_iono_screen_1221/TWELVE_LINKS.md`).

## 10. Open

1. The arming, which is the author's.
2. Receivers on the products of the three unseen days.
3. Whether the wire should declare the move of a whole satellite to another lane with a new discontinuity count.
4. Form B of section 9 as a second setting, default off.
5. The screen together with the wide-lane window test and with the test after a network stop.
6. A satellite that hardly any station has fixed: the screen needs five links with integers. The lock alarm (`network.ring_fix.lock_alarm`,
   measure only) reads the sign of it.

## 11. Results, 2026-12-22, afternoon: the record's rows, both tests together, the cause of the edges

**The record's 18 rows with the screen on** (engine m1222r50e, `D:/GnssProcessorSupport/runs_pair/_rap_LIS_{GE10,BA10}_*_6` against
`runs_rA`): products equal to the byte in 18 of 18, and no action in any. It tested 140 of 7.0 million link readings, in six rows, and all
stood. List B (515f052) changed the reference files afterwards. The rows run again on them (`runs_rB/_rap_{GE11,BA11}_*_6`) equal the earlier
ones to the byte in the products and in every link's ionosphere, 18 of 18, so the screen would read the same input.

**Together with the wide-lane window test** ([WLW](../../record/cards/network-vehicle/WLW-WIDE-LANE-WINDOW-TEST.md)), days 315, 317 and 319, engine m1222r50e,
`D:/GnssProcessorSupport/runs_lis/_rap_LB_n{315,317,319}_24`. Forecast: `gates/link_iono_screen_1221/FORECAST_both_keys.md`, frozen before the runs. Full
text: `gates/week_1221/reports/vrs-rover_09.md`; the session `orbit-design` read its own side separately and comes to the same recommendation.

| | Neither | Screen alone | Window test alone | Both |
|---|---|---|---|---|
| Wrong decisions refused, of 8 | 0 | 5 | 6 | 7 |
| Time on a wrong lane, three days (minutes) | 2,326 | 227 | 1,181 | 213, or about 495 with the two edges below |
| Galileo held share, 315 / 317 / 319 (%) | 86.9 / 81.9 / 85.9 | 87.0 / 81.9 / 86.1 | 85.1 / 79.9 / 83.4 | 85.3 / 79.9 / 83.4 |
| Satellites without an integer at 30 or more stations for over 100 minutes | none | none | G08 (317), E05 (319) | the same two, 188 and 113 minutes |

- **Not both, as they are.** Both satellites hang on a wrong tree edge at P446. The screen alone cuts it, at 10:27 and 01:43. With the window test on, at
  most two links of the satellite carry integers, the screen needs five, and the edge stays.
- **On these days the screen alone does nearly all of the window test's work,** without its price in held share.

**The cause of the wrong tree edges** (session `regional-loss`, `gates/week_1221/reports/regional-loss_06.md`): each of the fourteen long ones of eight days
follows one cycle slip at another station that the network corrects by too little. The satellite's level moves at every station, and the first
integers are taken while it comes back. These edges are 31 of the 143 hours on a wrong lane. A mend is in hand; it does not reach the other
hours, which are wrong decisions at single stations.

**Form B of section 9 is written:** `network.ring_fix.link_iono_screen_refuse_at_zero`, default false, branch `net/link-iono-zero-2026-12-22`. It compiles; its unit
cases and its days in the engine (314, 313, 311 and the rough day 315; forecast `gates/link_iono_screen_1221/FORECAST_form_b_engine.md`) have not run.

**Open now, in place of the list of section 10:** the receivers on the network with the screen in all three files they read (days 315 to 319, 210 starts,
running; forecast `gates/link_iono_screen_1221/FORECAST_receivers.md`); then the arming, which is the author's, with the page
`gates/link_iono_screen_1221/FOR_THE_AUTHOR.md`; form B's runs; the screen beside the test after a network stop; whether the wire should declare the
move of a whole satellite; a satellite that hardly any station has fixed.

## 12. Armed 2026-12-22, evening

`network.ring_fix.link_iono_screen` is true in the 14 GPS and Galileo and GPS-only reference files since this date, by the author's word of 2026-12-22, about 20:50, "Yes, arm it", to the managing session's question "Arm the link ionosphere test in the 14 reference files?". Its companion link_iono_screen_false_per_day stays at its default 1.6 and is not written; the wide-lane window test (network.ring_fix.wl_window_test) stays off, because together two satellites lost their integers for hours.

- **Verified by:** this card's sections 6 to 11 and gates/link_iono_screen_1221/FOR_THE_AUTHOR.md. Five Oregon days, 45 stations, 24 h a day: the time links stand on wrong integers goes from 38.7 hours to none that the reader sees on the two design days, and from 38.7 to about 4.3 on three days it had not seen. Oregon day 317 on the reference keys of 2026-12-22, once with and once without it: both wrong links it can judge are stopped, no station is opened or taken out because of it (session vrs-rover's state file; read once). On the record's 18 networks it acts on none, and their products are identical to the byte.
- **Known cost:** On day 316 it moved a whole satellite (E02) to wrong integers.
- **Known cost:** About two right links a day are opened.
- **Known cost:** A receiver's first fix comes later slightly more often than sooner: of 147 paired starts 21 come later and 11 sooner, 78 minutes later in sum, most of it at one receiver (MCSO). On the design days alone 12 later and 6 sooner, one more than the bar allowed (U6 missed).
- **Known cost:** It cannot act in a global network, whose stations stand too far apart: REYK E08 on day 146 stays on wrong integers.
- **Still to do:** the record's 18 networks on the armed files; the screen together with the test after a network stop; form B (link_iono_screen_refuse_at_zero, on a branch); a warning where a receiver takes the network's ionosphere.

## 13. Results, 2026-12-22 to 12-26: eight Oregon days on the armed files, the receivers, the sign the reference already writes

**Eight Oregon days** (311 and 313 to 319; 45 stations, 24 h; files of 1cec964, engine m1222r50g; `D:/GnssProcessorSupport/runs_lis/_rap_LA{0,1}_n<day>_24`, without and with the
screen; forecast `gates/link_iono_screen_1221/FORECAST_armed_days.md`, frozen before the runs; full table `gates/week_1221/reports/vrs-rover_10.md`; read once).

| | Without | With |
|---|---|---|
| Time on wrong integers, eight days, by the code reading | 129.7 h | 3.8 h, on four links |
| Right links opened | | 20, at most 6 a day |
| Links with integers, change by day (points) | | Galileo +0.02 to +0.42, GPS -0.13 to +0.11 |
| Stations taken out by the station check | P154 (311 and 313), P739 (317), for 68 to 89 minutes | none |

- **The three stations taken out are good stations.** Rule K takes a station out when over 30 % of its readings are refused for their fraction. One wrong first link does that: with P739 G16 a step off,
  the station's other GPS links stand at a fraction of 0.22 to 0.38 cycle. All three came back at the coordinate they had. The screen cuts the first link and the case does not arise. Where the
  screen cannot act it stays possible.
- **ONAB does not turn over on day 311** with the screen as built, against the forecast and against the paper reading of section 9.
- **E02 moves as a whole again on day 316,** by 3 and 4 cycles between 09:00 and 09:30.

**Day 317 on the reference keys of 2026-12-22** (`_rap_LT{0,1}_n317_24`, forecast `FORECAST_today_keys.md`): the pair before the arming; the same five links as on the armed files.

**Seven receivers** that take products, slant ionosphere and wet delays from one network (engine m1216r33; `_rap_{URk,URs,URd,URe45}_*`; forecast `FORECAST_receivers.md`): 49 starts half an hour after a wrong decision,
the 98 usual starts of days 316 and 318, 56 quiet ones, and 7 through the hour in which E02 moved.

- **The network's Galileo ionosphere at the fixed receiver gets better:** 1.7 to 1.2 cm in the median of 126 pairs, better by over 1 mm in 52 and worse in one.
- **The first fix does not come sooner:** of 147 pairs 115 are equal within half a minute, 11 sooner, 21 later, 78 minutes later in sum; 114 are at one receiver (MCSO). U6 of the forecast is missed by one. The first 112
  pairs were counted twice, the second time from the raw traces by another reader.
- **Part of it is the receiver's error state** ([IOG](../user-ar/IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md)). A wrong link makes its correlation time 1,900 s and more. Without one it stands in rough afternoons at its
  lower limit (130 s, a correlation of 0.01 at ten minutes), where the error lasts 275 to 377 s. These are 20 pairs and 54 of the 78 minutes. The rest is unexplained.
- **Nothing lost:** no fix lost, none wrong-looking, the 56 quiet pairs equal; while E02 moved, positions within 9 mm.

**The armed block report names the same links** (`network.block_baarda_estimable`, event BLOCKBAARDA, at most one report a link in ten minutes): REYK00ISL E08 on day 146, 26 times in a row from 16 minutes after the wrong
decision, any other link of that run at most eight times. In Oregon three in a row stand on 40 of 48 links known to be wrong, and on about 420 right links a day. It points a reader to a link; it cannot refuse or release one.

**The wire's silence about E02 is a rule.** A step that only the ionosphere feels raises no discontinuity counter (card NRF part 6), because a receiver with its own ionosphere state is not hurt by it. A counter for it was proposed
there on 2026-11-15 and not built. The reason fails for a receiver that takes the network's ionosphere: for that one the move of E02 is a step in its input.

**Form B** (`network.ring_fix.link_iono_screen_refuse_at_zero`) ran on days 311, 313, 314 and 315 on 2026-12-22 (`_rap_LZ_*`, forecast `FORECAST_form_b_engine.md`): 10 of 11 wrong decisions refused, the eleventh right at once,
6 right ones put off for 5 to 15 minutes, none back wrong. Its own gain over the armed screen is being run (`FORECAST_form_b_armed.md`).

**Open:** the screen with the test after a network stop (read since, section 14); form B's pairs on the armed files; a warning where a receiver takes the
network's ionosphere (`network.closed_loop.iono_file`); whether the wire should declare a move like E02's; a satellite that hardly any station has fixed (section 9).

## 14. Results, 2026-12-27: Oregon day 317 with the whole network silent for 20 minutes

The epochs from 17:00:00 to 17:19:30 are cut from all 45 files (engine m1222r50g, files of 1cec964; `D:/GnssProcessorSupport/runs_lis/_rap_LN2_{w,t}{0,1}_n317_24`; forecast `gates/link_iono_screen_1221/FORECAST_armed_days.md`,
set B, frozen before the runs; readings `out/stop2_grade.txt`, `stop2_w.txt`, `stop2_t.txt`, `stop2_why.txt`, `stop2_ints.txt` there; read once). w: as armed, the wind-up walked through the stop. t: with the
test of the held integers after a stop as well (`network.ring_fix.network_stop_s` 300, `network_stop_test_level` 0.001; not armed). 0: without the screen, 1: with it. The runs of 2026-12-23,
`runs_lis/_rap_LN_{w0,w1,t0,t1}_n317_24`, count for nothing: their cut knew only RINEX 3, so 19 of the 45 files stayed whole and 26 stations fell silent, which is no stop of the network. They were deleted on 2026-12-27; their
`arm.json` files and the cut scripts are in `gates/link_iono_screen_1221/ln_wrong_cut_1223/`.

| Line | Forecast | Read |
|---|---|---|
| B1 | equal to the uncut runs up to the stop | met: 275,168 product lines, all four runs |
| B2 | the test after the stop lets the two wrong links of the run without the screen stand | **wrong, for the better:** it names both |
| B3 | at most 3 right links opened by the screen from 17:20 to 18:20 | met: the screen acts on nothing between 16:28:30 and 23:54:30 |
| B4 | no wrong integers over 30 minutes that the run without the screen does not have | met with the test: no held integer differs, free of frames, in 22,823 link-epochs (every tenth minute from 17:25). As armed five differ by the wind-up's whole turn, no integer is wrong (below) |
| B5 | with the test, links held from 17:20 to 18:20 within 1 point | met: +0.45 |
| B6 | no station taken out or opened with the screen only | **missed.** With the test none is taken out, but HALF, KFRC and GTPS are opened at 18:46:30 with the screen only. As armed PKDL is taken out with the screen only, LCS2 and BRNT without it only |

| Links held, 17:20 to 18:20 | without the screen | with it |
|---|---|---|
| as armed (w) | 40.3 % | 27.6 % |
| with the test (t) | 88.9 % | 89.4 % |

- **With the test the screen costs no integer after a stop.** The test finds both wrong links on its own, ONAB E06 and the tree edge P739 G16, and gives up four right links at those two stations with them. The screen had
  stopped the same two at 14:12 and 16:28:30, so in its run the test accepts all 512 links it can test and releases none.
- **The three openings at 18:46:30 are a ratio at its bar, not a misfit.** At that epoch the same three stations stand out in all six runs, the uncut ones too, with nearly the same effect (GTPS 0.10, HALF 0.16, KFRC 0.15 of
  a stated sigma). The ratio divides by the spread of all stations' effects: 0.0175 to 0.0195 in the four runs without the test, 0.0118 with it, about 0.0105 with it and the screen. So it reads 5 to 10, then 8.2, 13.6 and
  12.7 (two of three over the bar of 10, no group), then 11.1, 15.2 and 14.2: a group. Their phases fit: 28 to 34 rows, a misfit of 1.5 to 2.6 where one degree of freedom alone needs 11.3 (card SPC3's bound). They settle
  within 6 mm across and 11 mm in height of where they stood and are back in the frame after 40 to 55 minutes; no held integer changes. Why the spread is smaller in the runs with the test is not read. The
  first version of this section missed them; the session of the stop test found them.
- **As armed the stop itself does the harm, in both runs.** All links of the ring fix (509 and 510) are given up at 17:20:30 with the cause `refloat` (their ambiguities start anew); what floated them is not read. The first new ones are decided together at 17:34:30, and at that epoch route A of the
  earthquake response opens 14 stations without the screen and 13 with it, then 4 and 6 more. None had moved: the 36 that settle do so within 12 mm across and 29 mm in height of where they stood. This is the mechanism of card SPC3 (a
  ratio whose spread goes to nothing), 14.5 minutes after the return and not at it. GPS links are held again in number from 17:52 without the screen and from 18:14 with it.
- **The stations taken out come back with right integers.** From 19:15 to 20:25 BRNT (G04, E04) and LCS2 (E04) in one run and PKDL (G04, E04) in the other stand one cycle off on both bands against the uncut day. Those
  five links are the only ones whose wind-up count also stands one whole turn apart (616 and 667 links read at 19:30 and 20:10, `network_windup_arcs.csv`): the returned station's links start a new count, and the
  integer takes the turn up. A first version of this section called them wrong; the session of the station verdict found the cause. A comparison of integers across a restart of an arc has to add the wind-up count.
- **The difference of B6 as armed is not the screen's.** The same stop on route A's misfit test (card SPC3's branch, not merged; `runs_lis/_rap_LN3_w{0,1}_n317_24`, engine 964257d5c35fbc2c) and on int's engine as the control
  (`_rap_LN4_w{0,1}_n317_24`, c599b7f0c1d6f51a, products equal to the byte to the two runs as armed above). Forecast `FORECAST_stop_misfit.md`, frozen before; readings `out/stop3_grade.txt`, `stop3_same.txt`, `stop3_ints.txt`; read once.
  All seven lines are met:

  | | Without the misfit test | With it |
  |---|---|---|
  | Stations opened, without the screen / with it | 18 / 19 | 0 / 0 |
  | Stations taken out | LCS2, BRNT / PKDL | none / none |
  | Links held, 17:20 to 18:20 | 40.3 % / 27.6 % | 48.8 % / 49.7 % |
  | GPS alone | 31.6 % / 5.7 % | 36.4 % / 38.3 % |

  At 17:34:30 the ratio names 14 and 13 stations and none stands: the largest misfit, at GTPS, is 0.16 of its bound. At 17:40:30 it names 5 and 4 more, none stands. Up to the first new decisions the products equal the control's
  to the byte. So the screen costs no GPS link after a stop; the 13 GPS points of the first pair were the scatter of the wrong openings.
- **One link differs between the two runs with the misfit test, for the screen.** P739 G26 stands one lane off, (4, 5), from 17:35 to 18:30 in the run without the screen; with it the link agrees with the uncut day. The code
  agrees: 0.94 wide lanes off, stated sigma 0.02. The screen itself did nothing in that hour, and the cause is not read.
- **What these runs do not show.** They hold no moved station. The misfit test in this form loses an earthquake that falls inside a stop (card SPC3, section 3), so it is not ready, and as armed the harm of a stop stays. The loss of
  all links at 17:20:30 is the same in all of them: the misfit test does not touch it, the test after a stop does.
- SEAS E34 stands on another lane for 50 minutes in all four runs, and WDBN E34 in the uncut ones: a first link of a satellite that two or three stations see, out of the screen's reach.

## 15. The runs of the zero rule overwrote three products of the record (2026-12-27)

- Three runs with `network.ring_fix.link_iono_screen_refuse_at_zero` on (`runs_lis/_rap_FB_{GE15_sim,GE15_n154,BA15_n153}_6`) kept the record's product path and wrote over `products.txt` of the same rows in `runs_rF` (12:20 to 12:24; for the first two rows `station_adopted.csv` as well). They count as no result of the rule and are run again in folders of their own (`runs_lis/_rap_FC_*`); the record's three rows are run again from its own settings and checked against its untouched traces.

## 16. Results, 2026-12-27: the zero rule, with and without it

`network.ring_fix.link_iono_screen_refuse_at_zero` (form B of section 11).

- **Oregon,** 45 stations, two systems, on the reference files of int b306dd8, which lack the nine keys armed on 2026-12-27: days 311, 313 and 314 for 24 hours with `gnss_processor_vrszero1226.exe` (b3d683969a3dd562), day 315 from a saved state, 16:00:30 to 17:15, with `gnss_processor_m1227r51.exe` (b50ee597a135b7da).
- **The record,** on the files of rerun F (three of the nine keys) with m1227r51: simulator and day 154 with two systems, day 153 with GPS alone, six hours each.

The bars were frozen before (`gates/link_iono_screen_1221/FORECAST_form_b_armed.md`, five addenda).

| Read | Bar | Result |
|---|---|---|
| Key off, day 313, 24 h | equal to the byte | products and 34 of 37 traces equal; the other three differ in columns of milliseconds only |
| Products up to the key's first refusal, four Oregon pairs | equal | equal |
| Wrong decisions not taken | one of two | both: ONAB E25 (day 314, 23:29) and ONAB E16 (day 311, 23:17) |
| Time on wrong integers, all four Oregon pairs | less | 152 to 117 minutes; 23.5 of the 35 are sure (E25), 11.5 likely (E16) |
| Links wrong for over 30 minutes with it only | 0 | 0 |
| Stations taken out or opened with it only | 0 | 0, in seven pairs |
| Held share | not lower by over 0.05 points | lowest: -0.012 (day 315), -0.008 (day 153) |
| Right decisions put off, Oregon | at most 8, none for an hour | 4, for 5 minutes each |
| Decisions put off, the record's three rows | at most 1 %, none for an hour | simulator 0 of 1,625, products equal to the byte; day 154 1 of 1,716; day 153 2 of 928; 5 minutes each |
| Integers against the simulator's truth | 0 wrong | 0 wrong |
| Twelve receiver starts of two hours, the last hour's middle 3D error | median within 3 mm, none worse by over 1 cm | median 0.00 mm, worst +0.05 mm |

- **E25 was wrong, shown without the screen.** Its arc runs over midnight, and the network of day 315 was started cold. All 127 Galileo links over midnight keep their wide lane between the two runs if E25 stood on (-231, -182), the pair taken with the key at 23:56. With (-234, -186), held for 23.5 minutes without it, E25 alone is one lane off.
- **E16 was probably wrong.** Its arc ends with the day. The code over the arc asks for lane 226.35 with an error of 0.34: 227 was held without the key, 226 with it. If 226 is not right either, the last 14.5 minutes of that day are wrong ones with the key: the run without it asks for a third pair there.
- **The four links put off in Oregon were right** (KFRC G20 and LKVW G20 on day 313, SEAS E21 on 311, SEAS E02 on 315): over each arc the code asks for the lane that was held within 0.06 of a lane, with errors of 0.04 to 0.21. For the three of the record only the same pair five minutes later says so.
- **No receiver gains by it.** A wrong link at ONAB for 23 minutes moves the nearest receiver, 102 km away, by 0.1 mm in the middle and by 2 mm at one epoch. The forecast had expected 1 to 10 mm. What the key saves is time on wrong integers in the network.
- **In a global network it has only put decisions off.** The screen itself cannot test there; the key can refuse, and three times did.
- **Small effects beside the refusals:** HRPR E25 held 6 minutes later on day 314 (it follows from ONAB E25), KFRC G15 1.5 minutes later on 313, ONAB E05 and CUSV E26 (day 154) one minute later, ONAB G01 3 minutes less on 314 and 12.5 minutes earlier on 311. No held integer differs at any epoch where both runs hold the link.
- **Second reader (netstop-next): agrees, no harm found,** and confirms E25 by double differences of its own over the midnight (`gates/link_iono_screen_1221/READER_zero_rule.md`). The reader found the files and the engine of the Oregon pairs misstated in the first form of this section; they stand right above.
- **The case on the files of 2026-12-27,** asked for by the second reader, bars frozen before (forecast, sixth addendum): day 314 from a cold start at 16:00, one saved state at 22:00, two legs to the end of the day, files and engine of int 47879cf (m1227r51), `runs_lis/evseed_m314`, `evleg_m314_{off,on}`. Without the key ONAB E25 is held wrong from 23:29:00 to 23:52:00 (47 epochs), off by (-3, -4) as before. With it the pair is refused at 23:28:30 and 23:33:30 and the right one is held from 23:56:30. It is the only decision refused of 341. No other link stands on a wrong pair in either leg (713 and 714 compared), no right decision is put off, no station event differs, and the held share without that link is 0.002 points lower (bar 0.05).
- By the adoption rule (it addresses its case, no harm measured, second reader agrees) it is ready to be armed: `gates/link_iono_screen_1221/ARM_READY_zero_rule.md`.

## 17. 2026-12-27: the zero rule armed

`network.ring_fix.link_iono_screen_refuse_at_zero` is true in golden_field_refound and golden_sim_refound and through them in the day files and the GPS-only files (14 files), by the managing session on the author's word of that day ("adopt everything that is helpful"), together with GPS L5 on one branch, a commit each.

- **What it answers:** wrong first decisions that the screen itself lets go only later (ONAB E25 and E16, section 16).
- **Known cost:** right decisions put off by five minutes, four in the Oregon runs, three in the record's rows read. The gain is half an hour of one link's wrong integers in about three days.
- **To do:** the record's rerun. It reads the share of decisions put off against the bar of 1 %.

## 18. 2026-12-28: the record's rerun with the zero rule

The key was merged into int/2026-12-01 at fef870c by itself; GPS L5, named beside it in section 17, was not armed. The forecast was frozen on 2026-12-27 (`gates/link_iono_screen_1221/FORECAST_rerun_zero.md`, 59a1995e3e457e03): ten links put off for 150 link-epochs together. Runs: two systems and the simulator `runs_rI/_rap_GE18_*` (files of 1bd2694), GPS alone `runs_rH/_rap_BA17_*` (no L5 in that lineage), engine m1227r53.

| | Bar | Read |
|---|---|---|
| Decisions put off, by row | at most 1 % | 0.36 % at most (day 146, two systems; counted with every repeat) |
| Links put off, sixteen observed rows | at most 25 | 9 of the 10 forecast, and no other |
| Longest wait | one hour | 20 minutes (HKSL G09, day 146) |
| Held link-epochs, two systems | no bar, 130 fewer forecast | 131 fewer |
| Held link-epochs, GPS alone | no bar, 20 fewer forecast | **53 fewer** (day 153: 10, day 155: 43) |
| Integers against rerun G, two systems | none different | 0 |
| Rows without a refusal | equal to the byte | days 144, 147, 155 and the simulator with two systems; days 143 to 147 and 154 with GPS alone |
| Receivers | equal, or the key's part under 0.5 mm | built-in receivers 0.0 mm in every hour, five starts with GPS alone on day 146 +0.0 mm; 868 receivers at most 0.2 mm (the integrating session's count) |

- **The links:** two systems 143 HKSL G09 and SOLO G06, 145 CUSV E05, 146 HKSL G09 and SOLO E33, 153 CUSV E29, 154 CUSV E08; GPS alone 153 COCO G25, 155 CUSV G30. Named and not seen: 153 HKSL E19.
- **Every one was taken later with the same pair of whole numbers.** In the record the key has so far only cost waiting time; its gain is shown in Oregon alone (section 16).
- **The missed line, day 155 with GPS alone.** CUSV G30 waited 15 minutes, not 5 (30 link-epochs, not 10). While it waited, G21 of the same station was decided 7 minutes later than without the key (01:25:30, not 01:18:30: 14 link-epochs), with the same pair. A refused link can so hold up another one of its station, which the reading on paper does not show.
- The record is read by the session that reads it for every arming; this section is the card owner's own count of the same runs.
