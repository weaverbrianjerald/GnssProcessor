# WLW: the window test of a ring-fix decision's wide lane

**STATUS**

- **id:** WLW
- **topic:** network-vehicle
- **status:** closed
- **summary:** Registered 2026-12-22. Only the code measures a link's wide lane, and the ring fix takes every epoch's code error as new. Errors at low elevation last for tens of minutes, so 36 decisions of sixteen observed days stood a whole lane off at odds of better than a million to one. The test reads the lane's variance from the link's own arc (five windows, Student's t) and refuses a decision whose pair does not beat every other one by 1,000 to one. Built default off. On three days nobody had seen it refuses 16 of 16 wrong decisions and averts 14 (desk), at 1.4 points of the Galileo held share; in the running network the price was 2.1 points. The link ionosphere screen (card LIS) averts more on the same days and costs no held integer, so this test stays off (ruling of 2026-12-22). Beside the screen it adds 34 minutes without a wrong lane in three days and costs 622 right link-minutes for each, and it locks satellites out that the screen alone keeps, two of them for more than two hours.
- **dates in the text:** 2026-12-21 to 2026-12-22
- **knobs / posture:** `network.ring_fix.wl_window_test` (`off`, `count`, `refuse`; default `off`), `network.ring_fix.wl_window_level` (default 1). UNVALIDATED and PARAM, in no reference file.
- **code:** `network/ar/RingFixWideLaneWindows` (the sums, the windows, the odds), the decision step in `network/ar/RingFix`, the code residuals in `network/ar/RingFixDecide`. In `int/2026-12-01` since round 50d (34f0208).
- **run dirs:** `D:/GnssProcessorSupport/runs_wl1` (Oregon days 315, 317 and 319 without the test, and the unseen days 314, 313 and 311 on `count`), `D:/GnssProcessorSupport/runs_wlwin` (days 315, 317 and 319 on `count` and on `refuse`), `D:/GnssProcessorSupport/runs_bed` (the simulator bed), `D:/GnssProcessorSupport/runs_lis` (the screen alone and both keys).
- **source:** the managing session's order of 2026-12-21 (`gates/week_1221/orders/wide_lane_window_test_order.md`) and its rulings of 2026-12-22; desk page `gates/orbit_design_1221/WIDE_LANE_SIGMA.md`; reports `orbit-design_02.md`, `_04.md`, `_05.md`, `_07.md` to `_10.md` and `_13.md`, and `regional-loss_04.md`, in `gates/week_1221/reports/`.

**Outcome.** The test does what it was built for and stays off. On three observed days nobody had seen it refuses all 16 wrong decisions, on a simulator day it averts 15 of 19. But it loses 21 right link-minutes for each wrong one it averts, and the link ionosphere screen (card LIS) averts more of the same faults and loses none. Beside the screen it adds 34 minutes without a wrong lane in three days and costs 622 right link-minutes for each, and it locks satellites out that the screen alone keeps, two of them for more than two hours (section 14). Its place is a network whose stations have bad code and no neighbours. Neither test sees an error all stations share. Closed 2026-12-28; nothing is owed for the reference files.

## 1. The fault

The slant ionosphere is free at every epoch, so the two phases of a link fix everything but one number, and only the code
measures it: the wide lane. The network's float is the weighted mean of the lanes the single epochs give, and its stated
sigma falls with the root of their number, as if every epoch's code error were new. At low elevation a code error lasts for
tens of minutes. A mean over the first half hour can then stand a whole lane off at a stated sigma of 0.06 to 0.14 lane.

- A wrong lane of Galileo E1/E5a leaves 0.05 cycle in the ionosphere-free row, which no test of the phase sees. A wrong lane
  of GPS L1/L2 leaves half a cycle, so GPS decisions are nearly safe by themselves.
- **Found on thirteen days of 2026** (Oregon days 315 to 319, global days 143 to 147 and 153 to 155): 19 of 13,858 Galileo
  decisions and 1 of 19,596 GPS decisions, each held for up to seven hours. They were named by the code of the whole arc, the
  raw code of the station's links and the neighbours' ionosphere, at least two of the three agreeing.

## 2. The test

For every link that is not held and has a float, each epoch enters with its own wide lane, formed from its two post-fit code
residuals under the rows' own weights. The arc runs from the birth of the two ambiguities.

1. The variance of the mean is the spread of five windows of equal length (batch means), with four degrees of freedom. A
   window needs two epochs, so an arc under ten never passes.
2. Every pair of integers near the float is scored by the ionosphere-free row (Gaussian, its stated sigma) and by the wide
   lane (Student's t with the windows' variance) together.
3. The decision's own pair passes when it beats every other one by the odds asked for, 1,000 to one by default.

The frequencies then decide where the test bites, and no satellite system is named in it. A link keeps 128 running sums. A
move of the network's frame shifts the earlier epochs, so a whole-cycle move leaves the spread as it was.

## 3. Its edges

| edge | what happens |
|---|---|
| a decision due by the other tests does not pass | refused with cause `wl_window`, the count of equal epochs starts again, event RINGFIX `wl_window_wait` once |
| it passes later | held after the same count; the hold carries the wait and whether the lane is the one it was due on |
| either band is born, dropped or latched free; the link was a tree edge; a hold | the sums are emptied and counted |
| the link ionosphere screen refuses a decision | the test's two runs of epochs start again with the count |
| a warm resume | the sums are not in the saved state: a link that is not held starts them anew, and what the earlier epochs left in the float falls on the first window, so the test errs towards waiting |

`count` forms all of this beside the decision and changes nothing.

## 4. The number of windows and the level are one lever

**How five came about.** The first forecast (2026-12-21, before any count) named eight windows at one in a million as the
reading that counts. After ten days had been counted, five windows at 1 in 1,000 were chosen. Five is therefore tuned on those
ten days.

**Three days the choice had not seen** (Oregon days 315, 317 and 319). The forms, the rule and the forecast were frozen before
the runs, and the wrong decisions were listed before any form was applied. Five and eight windows both averted six of eight, and
eight cost less than a quarter as many held integers, so by the frozen rule eight took the place of five. That was read into
eight cases, and it did not hold.

**The curve.** Every observed Galileo arc of the thirteen days was started again 4 to 40 epochs later, as a pass would on
another horizon. 201 wrong decisions from 35 arcs then appear. Each arc has one vote. This was counted after the choice, and 21
of the 35 arcs are at two stations.

| form | wrong decisions averted | Galileo held share lost, three new days | GPS |
|---|---|---|---|
| **five windows, 1 in 1,000 (built)** | **92 %** | **1.52 points** | **0.10** |
| five windows, 1 in 500 | 87 % | 0.95 | 0.05 |
| five windows, 1 in 200 | 78 % | 0.48 | 0.02 |
| seven windows, 1 in 1,000 | 80 % | 0.48 | 0.03 |
| eight windows, 1 in 1,000 | 74 % | 0.35 | 0.02 |
| eight windows, 1 in 10,000 | 86 % | 1.09 | 0.08 |

More windows and softer odds both buy held integers with averted cases, along one curve. The number of windows is no lever of
its own, and `network.ring_fix.wl_window_level` reaches every point. **Ruled by the managing session on 2026-12-22:** five windows
at 1 in 1,000, as built.

## 5. What it does not see

Both misses of the three days are at FWBD on day 315 (E32 and E27). The code stood a whole lane off, almost without moving, from
the birth to the decision, 46 and 47 epochs. No spread of windows shows an error that does not change.

The neighbours' ionosphere, averaged over the whole arc, names both, as it names all eight. The link ionosphere screen (card
[LIS](../../../cards/network-vehicle/LIS-LINK-IONOSPHERE-SCREEN.md)) has one epoch. Its desk test on the same days names five of the eight at the decision,
MDMT E02 6.5 minutes later, ONAB E21 after 29 minutes and FWBD E27 after 69, because a rough ionosphere leaves them untestable
at first. **On paper the two tests together stop seven of the eight at the decision.** They belong together: this one for a
network without neighbours, the screen where there are neighbours, and neither alone.

## 6. The engine counts what the desk counts

Oregon days 315, 317 and 319, 24 hours, round 50d's engine (7d47f39e620c72e4), the test on `count`, the forecast frozen before.

| day | decisions | not ready by the test: forecast, engine | verdicts that differ |
|---|---|---|---|
| 315 | 3,815 | 506, 506 | 0 |
| 317 | 3,890 | 514, 514 | 0 |
| 319 | 3,839 | 546, 546 | 0 |

- The eight wrong decisions are judged as forecast: six not ready, FWBD E32 and E27 ready.
- Two arcs differ by one epoch (PKDL E16 on day 315, RSBG G08 on day 319). Their ambiguities were dropped after that epoch's
  solve. The engine starts the new arc at the next epoch, and the replay counted one too many. Neither verdict changes.
- On day 317 the products and every trace are those of the run without the key, but for the test's own words, timings and paths.

## 7. Owed

1. The simulator bed with real code errors on its links: its own baseline first, then `refuse` at 1 in 1,000 and beside it at
   1 in 500. The reference fixture cannot show the fault, because its code error is new at every epoch. The bed tells what
   `refuse` averts and whether the integer comes right afterwards. It is no proof outside the sample.
2. Three Oregon days nobody has seen, with the forecast frozen before: the proof outside the sample for the form as built.
3. `refuse` on observed days: held share and users.

## 8. Results of 2026-12-22, 05:48 to 07:45

Every forecast below was frozen before its runs. Engine of round 50d (7d47f39e620c72e4), five windows at 1 in 1,000.

**Three days nobody had seen** (Oregon days 314, 313 and 311, `count`, report 09). The wrong decisions were named and the list closed
before the test was applied. A second reader (card [LIS](../../../cards/network-vehicle/LIS-LINK-IONOSPHERE-SCREEN.md)) named 13 of the 16 on its own and accepts the other three.

| | Forecast (range) | Result |
|---|---|---|
| wrong decisions | 11 (4 to 20) | 16, all Galileo, 14 of them at ONAB and YONC |
| averted, desk | 85 % (65 to 100) | 88 %: 16 refused at the decision, two come back wrong after 20 and 105 minutes |
| held share lost after the first hour | Galileo 1.5 points (1.2 to 1.8), GPS 0.10 | 1.41 and 0.10 |
| decisions on which engine and desk differ | 0 | 0 of 11,614 |

**`refuse` in the running network** (days 315, 317 and 319, 24 hours, beside the `count` runs of the same engine, report 08). Read before the form was
fixed, so no proof outside the sample.

- Eight wrong decisions: six refused, as the desk said. Four come right after 38, 52, 90 and 102 minutes, two never, none wrong. No other held integer differs.
- **The price is higher than at the desk.** Galileo loses 2.11 points of held share (1.79, 1.97 and 2.57 by day; forecast 1.6), because links also wait for
  each other. Counted with the tree's edges it is 1.75: a hub satellite's links are edges and no held rows, and the two runs of day 319 choose another hub.
- GPS loses 0.61 points, 0.07 without satellite G08 of day 317. That satellite gets no integer at 44 stations for its whole pass, because its only edge in the
  tree stands 0.23 cycle off all the others. The reference has the same with E33 on that day, so this cost is not the test's.

**The simulator bed with real code errors** (six hours, report 07). Twelve of its sixty stations carry the errors of ONAB and YONC. No fault rate is read from it.

- Five wrong decisions without the test, four averted with it, at 1 in 1,000 and at 1 in 500 alike. The fifth is refused and made wrong seven minutes later: its code
  stands off almost from the start.
- None of the four comes right in the rest of its pass or of the run. The held-out user changes by 3 mm at most.
- Galileo loses 1.35 points at the ordinary stations and 13.4 at the twelve. The observed days show the same: ONAB loses 14.2 points, YONC 7.7, the median station
  0.6 (desk, five days).

**What becomes of a refused link** (desk, five consecutive Oregon days): of 16 averted links 4 come right later in their own pass and 12 never. At the satellite's next
pass over the station 10 of 11 are fixed right and none wrong. The test refuses a pass, not a day.

**Young networks** (four starts on day 316): 28 % of their Galileo decisions wait, as in the settled network, and 6.5 % wait more than five minutes against 15 %.
A wrong lane spreads: once a wrong link is an edge of the tree, later links of the station are fixed onto its shifted level.

## 9. Owed after these results

1. The bed's whole day, with and without the test, read free of frames. The engine's audit line counts too many there: 120 wrong decisions, 19 free of frames.
2. A receiver's side: what a wrong lane, and what a late integer, does to a user.
3. Both keys together, this one and `network.ring_fix.link_iono_screen`. On paper they leave 1 of the 16. The window test may delay the links the screen needs before it can
   name a bad edge.

## 10. Results of 2026-12-22, 07:30 to 10:30, and the change of the recommendation

**The bed's whole day** (00:31 to 23:59:30, forecast frozen before, read free of frames, report 10): 19 wrong decisions without the
test, 16 of them at the twelve stations with bad code. The test averts 15. One passes and three are refused and come back wrong after
6 or 7 minutes. Seven of the 15 come right in their own pass, eight never. Galileo loses 0.88 points at the ordinary stations and
12.4 at the twelve. The held-out user changes by 0.30 cm at most.

**The engine's audit line counts too many** once a wrong link is an edge of the tree: 120 wrong decisions for the 19, 5 for the 4 with the
test. The count free of frames is `gates/manager_tools/audit_free_of_frames.py`.

**Beside the link ionosphere screen** (card [LIS](../../../cards/network-vehicle/LIS-LINK-IONOSPHERE-SCREEN.md)), days 315, 317 and 319 in the running network, eight wrong decisions:

| | Refused at the decision | Minutes on a wrong lane | Galileo held share lost |
|---|---|---|---|
| no test | | 1,699 | |
| this test | 6 of 8 | 744 | 2.11 points |
| the screen | 5 of 8, three released after 6, 28 and 69 minutes | 103 | none (0.08 gained) |

- This test loses 21 right link-minutes for each wrong one it averts, the screen none.
- In the global network, where the screen has no neighbours, the fault is rare: one of 6,204 Galileo decisions in eight days of six hours,
  averted at 39 right minutes for one (desk).
- **Ruling of the managing session, 2026-12-22:** the test stays off and is not offered for the reference. The key stays for a network
  whose stations have bad code and no neighbours.

## 11. Both tests together

Days 315, 317 and 319, `runs_lis/_rap_LB_n<day>_24`, engine of round 50e, both forecasts frozen before. This card's session and card
[LIS](../../../cards/network-vehicle/LIS-LINK-IONOSPHERE-SCREEN.md)'s read them apart and agree.

| | Refused at the decision | Minutes on a wrong lane | Galileo held share lost | Satellites locked out |
|---|---|---|---|---|
| this test | 6 of 8 | 744 | 2.11 points | G08 (317), E05 (319) |
| the screen | 5 of 8 | 103 | none | none |
| both | 7 of 8 | 69 | 2.04 | G08 (317), E05 (319) |

- **What the two together catch beyond the screen:** MDMT E02 and ONAB E21, which the screen alone lets stand for 6 and 28 minutes. That is
  34 wrong minutes, for 21,138 right ones lost. The right integer comes 18 to 70 minutes later on five of the eight links.
- **Two satellites are locked out only with this test on.** G08 on day 317 has no integer at 41 stations from 10:30 to 12:45, E05 on day 319
  none at 38 stations from 00:50 to 02:50. Each has one tree edge at P446 that stands off. The screen alone cuts it. Beside this test it cannot:
  it needs five links with integers on the satellite, and there are at most two.
- **This corrects section 8,** which called G08's cost not the test's and did not name E05. Its table of locked satellites asked for 25 degrees of
  elevation, and E05 stood at 16 to 23. Without a test E05 is the hub of the tree there. It makes 0.9 of day 319's 2.13 points (with the tree's
  edges). Without the two satellites the price is about 1.4 points of Galileo and none of GPS.
- Both lock-outs begin with a slip at another station that moves the satellite's level everywhere (session regional-loss). Its mend may remove
  them. The price of 622 right minutes for one stays.

## 12. A limit: an error all stations share

Found by the session regional-loss (report 04, Oregon day 317, satellite E33). At 06:54 another station's phase jumped by 196 m, the
slip response recorded no step for it, and the reopened carry pulled E33 at every station. The wide lane of all stations stood four lanes
off and took hours to come back. On the way two links were decided wrong, and this test passed both:

| Link | Held | Right |
|---|---|---|
| MTCL E33 | (13, 11) | (10, 7) |
| PSPT E33 | (242, 213) | (239, 209) |

Both are the near-null step (3, 4). The sign release took them out after 34 and 38 minutes. **The test reads how far a link's own code wanders
from its own mean. An error in the satellite's common level is the same in every window and at every station, so it passes.** The
screen compares neighbours and cannot see a common error either.

## 13. Owed

Nothing for the reference. For a network with bad code and no neighbours: the test at that network, with its own baseline.

## 14. The lock-outs counted again, without a bar on the elevation (2026-12-22, 14:21)

Section 11 names two satellites. The table behind it counted held rows only, above 25 degrees, and E05 came from the other session's list. The
table of `gates/orbit_design_1221/out/sat_lockout2.txt` counts a tree edge as an integer and asks for no elevation: a satellite is locked out while at
least 20 stations have it and fewer than one in ten of them has an integer, for half an hour or more. Three whole days, every tenth epoch.

| Locked out | No test | The screen | This test | Both |
|---|---|---|---|---|
| E13, day 315 | no | no | 10:40 to 11:05 | 10:40 to 11:05 |
| G25, day 315 | no | no | 02:40 to 03:05 | 02:40 to 03:05 |
| G08, day 317 | 10:00 to 10:25 | 10:00 to 10:30 | 10:00 to 13:10 | 10:00 to 13:10 |
| E36, day 317 | 15:10 to 15:35 | 15:10 to 15:35 | 15:10 to 16:05 | 15:10 to 16:05 |
| E05, day 319 | no | no | 00:30 to 02:40 | 00:30 to 02:40 |

- **So this test locks two satellites out for more than two hours (G08, E05), two for half an hour (E13, G25), and keeps E36 out half an hour
  longer.** The screen beside it changes none of this. All lock-outs together last 830 minutes with the screen alone and 1,205 with this test.
- **Without any test eleven satellites are locked out on these days,** for 860 minutes, among them G06 for an hour and a half (day 315) and E33
  for more than seven hours (day 317, section 12). Either test gives one of them back (E07 on day 319). The others are not this test's.
- Links with an integer, edges counted, whole days: without a test 89.56, 87.51 and 88.95 %, the screen 89.63, 87.58 and 89.02 %, this test
  88.81, 86.00 and 87.97 %, both 88.93, 86.06 and 87.96 %.

## 15. What else was weighed (the card census, 2026-12-22, 14:28)

From `gates/week_1221/reports/cards-census_08.md`, each point checked at its source.

- **The spread of the code read from the station's links instead of the link's own arc is no way out.** It averts 27 of the 36 wrong decisions
  for 0.5 to 0.7 points of Galileo held share, five windows 32 of the 36 for 1.2 to 1.5 (the census's count, first order). That is a point on
  the curve of section 4, where five windows at 1 in 200 avert 78 % for 0.48. No build follows.
- **A stricter rule at the decision touches the author's word of 2026-11-15** ("Yes, adopt the faster setting if DOY 145 passes", card NRF part 5,
  section 30): `network.ring_fix.sigma_scale` 1, with twice the formal sigma as the fallback when named. The fallback does not cure this fault.
  Twice the sigma on the wide lane delays 91 % (Oregon) and 81 % (global) of the right Galileo decisions, by 19 minutes in the median, costs 6.7 and
  8.6 points of held share after the first hour, and 4 of the 12 wrong decisions known on 2026-12-21 still end on the wrong lane (desk,
  `gates/orbit_design_1221/out/wl_cost.txt` and `out/wl_cases.txt`, reading F2 at 1 in 1,000,000).
- **For a network without neighbours the third frequency is what is left.** It has been an open question to the author since 2026-11-19 (card
  [THI](../../../cards/tooling/THI_threshold_inventory_2026-11-19.md), decisions for the author, point 4).
