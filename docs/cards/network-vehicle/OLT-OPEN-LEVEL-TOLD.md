# OLT: receivers are told of an open satellite level

**STATUS**

- **id:** OLT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-30. After the level agreement (card SLA) has moved one satellite, its neighbours that still stand off keep their settled flags, and receivers that hold integers on them stand 17 to 30 mm off for two hours. With `network.ring_fix.open_level_unsettled` (armed since 2026-12-30 in the seven two-system reference files) the network does not flag such a satellite settled, on the guard's word or its free links'. No level and no integer changes.
- **dates:** 2026-12-30, 2026-12-31
- **knobs / posture:** `network.ring_fix.open_level_unsettled`, loader default off; ARMED since 2026-12-30 in the seven GPS + Galileo reference files; needs `network.ring_fix.level_agreement` and `network.ring_fix.settled_flags`. Read beside it: `network.ring_fix.unsettled_steps`, `network.ring_fix.settled_wait_emissions` (both armed), `processing.ssr_unsettled_phase_out` (a receiver's key, off).
- **code:** branch `net/open-level-flag-2026-12-30` from `main` 203d5cf: `network/ar/RingFixOpenLevel`, the settled set in `network/ar/RingFixDecide.cpp`; `tests/network/test_ring_fix_open_level.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_lf`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/week_1228/open_level/`.
- **source:** order `gates/week_1228/orders/open_level_flag.md`; measured by hand before the build in `gates/week_1228/reports/open-level_01.md`.

**Outcome.** Built on 2026-12-30, default off. On the known networks of the second joint draw the network's word alone, without a
receiver key, brings the six readings from 18.1, 19.9, 17.2, 11.0, 19.2 and 30.5 mm to 6.2, 7.4, 6.2, 4.1, 5.9 and 15.1 (1.9 to 8.1 without the level
agreement). Over nine networks 12 of 422 settled readings stand over 5 mm worse than without the pair for 16, two over 10 mm for 11, and first fixes come
as soon as before. The cost: the network's own proof receivers read the flag too, and at S33 11:00 the moved station is not taken back inside the run. Armed on
2026-12-30 in the seven two-system reference files after a draw on new cases, its losses named (last heading).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The level agreement moves one satellite at a time. After the first move a constellation stands on two levels. The moved
satellite is right and, decided again, unsettled for a while; the neighbours still stand off and keep the flag that calls them
settled. In the second joint draw 17 GPS satellites stood together about 0.35 cycle off (S01 02:00). Four were moved at 04:11,
the other 13 slid back by themselves until about 06:20, all of them flagged settled. Six settled receiver readings stand 17 to
30 mm off there and at S31 07:00, for 2 to 8 mm without the level agreement.

## 2. Who reads the flag

The network's estimation and fixing do not. The receivers that it runs itself to prove a station's place (the return and the
question of the station verdict) read the stream as any receiver does, the flag included. Its emitter steps the phase counters of an unflagged signal at every emission and
once more when the flag rises (`network.ring_fix.unsettled_steps`, armed). The built-in user and the receivers start the
ambiguity again at every step and do not offer it to the search (`network.require_signal_integer_for_ar`, armed), so the phase
of such a satellite carries no weight and its code stays. The receiver's key `processing.ssr_unsettled_phase_out` leaves the
phase out altogether. One side is built, the network's.

## 3. The word

`include/network/ar/RingFixOpenLevel.hpp` states it. A satellite is told open:

- while a guard stands for its family: when it is on the guard's open list, from the family's first move since the guard began;
- where no guard stands, within the rule's 90 minutes after a move of the family: when five or more free links have stood for
  two minutes on a common fraction over 0.15 cycle and scatter by less than that, until the common fraction is back within
  0.15 cycle or fewer than five links are left.

It is then taken out of the settled set before the wait on the raise, so the flag rises after the same ten emissions as for a
satellite that comes into the set. The settled rule's own set, every level, integer and tie, and all other flags stay.

**How the free links' bar was chosen.** All its numbers are those of the level agreement. A move needs a scatter under
0.10 cycle, three free links for each held one, three stated sigmas and a wide lane within 0.25 cycle. Read on the finished
tables of 31 planted networks of the simulator against the true levels (`score2.py` to `score4.py`), and at receiver S23 of
S31 07:00, on products edited as the engine would write them, counters stepped (3D error in mm over the reading's two hours; 8.1 without the
level agreement, 30.5 with it):

| begins | ends | told while off / while right, satellite-minutes outside a guard | S23, no receiver key / with it |
|---|---|---|---|
| the hand form: resultant 0.6, six of ten epochs | ten epochs without | 559 / 677 | 11.9 / 6.0 |
| a move's tests without the held links | ten epochs without | 355 / 243 | 20.6 / 14.6 |
| the same | the fraction is back | 444 / 516 | 19.8 / 13.7 |
| scatter within the stated sigma, three sigmas of the mean | the fraction is back | 487 / 705 | 18.9 / 12.2 |
| scatter under 0.15 cycle | ten epochs without | 536 / 599 | 11.6 / 8.8 |
| scatter under 0.15 cycle | the fraction is back | 583 / 844 | 5.9 / 5.8 |
| **the same, for two minutes** | **the fraction is back** | **561 / 717** | **6.4 / 5.9** |

These cases made the choice, so they prove nothing.

## 4. The edges

RINGFIX `level_open_on` (whose word, whether the flag stood) and `level_open_off` (raised, untied, left); counts and a run-end
line. The satellites told open and the free links' clocks are lines of the snapshot's chain memory section (`RAT`, `RAO`).

## 2026-12-30: the known cases (`FORECAST_1.md`, `FORECAST_3.md`)

Tasks `lf_dec_1`, `lf_dec_2` (networks, key on against off, commit 0de3dd1) and the replays `lf_rx_1`, `lf_rx_1k` (1,240 receivers on the
cluster, one engine). N: without the pair; B: the pair, key off; F: key on, no receiver key; Fk: the same with `processing.ssr_unsettled_phase_out`. Median 3D error, mm:

| reading | N | B | hand form, with the receiver's key | **F** | Fk |
|---|---|---|---|---|---|
| S18 E, S01 02:00 | 1.9 | 18.1 | 6.2 | **6.2** | 4.1 |
| S18 L | 2.4 | 19.9 | 7.7 | **7.4** | 6.5 |
| S58 E | 4.7 | 17.2 | 6.7 | **6.2** | 7.8 |
| S58 E, next | 4.0 | 11.0 | 4.3 | **4.1** | 4.5 |
| S58 L | 5.8 | 19.2 | 6.5 | **5.9** | 6.7 |
| S23 E, S31 07:00 | 8.1 | 30.5 | 6.0 | **15.1** | 8.4 |

S23 stands at an edge: forms of the word that differ by an epoch or two gave 5.8 to 19.8 mm there on the desk.

| nine networks | B | F | Fk |
|---|---|---|---|
| settled readings (422) over 5 mm worse / better than N | 16 / 65 | **12 / 71** | 9 / 70 |
| the sum of those over 5 mm worse | 223 mm | **93 mm** | 100 mm |
| over 10 mm worse, the worst | 11, +30.8 | **2, +14.1** | 4, +23.1 |
| first fixes over 10 min later / sooner than B | | **19 / 13 of 297** | 42 / 10 of 302 |
| all first fixes beside B, summed | | **+30 min** | +1,115 min |

By network, F: S01 02:00 (all 59 receivers) 11 worse and 17 better than N for 9 and 17, worst +14.1 for +30.8; S31 07:00 2 and 29 for 6 and 22, worst +7.0 for +22.4;
the seven others none worse for one. **The receiver's key adds nothing in sum and costs first fixes.**

**Against the forecast.** Refuted: that the network does not change. Its own proof receivers (the station's return and question) read the flag. Missed: at S01 11 settled readings
over 5 mm worse where at most 9 were expected; S23 (15.1 for 9; with the receiver's key 8.4 for 8); with the receiver's key 22 late fixes at S01 for at most 18.
Met: the other five readings in both forms, the late fixes otherwise, the seven other networks, nobody told without a fault.

**Inside the network** (29 networks, nineteen with a moved station, nine with faulty data, one without a fault): 27 hold the same links, and the nine with faulty data and
the one without a fault tell nobody. Wrong held and tree links are the same to the last count (2,994 and 5,452 in the 20 networks that the audit counts; the nine with
faulty data have the same bytes in every table), 88 level moves in both. Two networks differ in their links. S01 02:00: the moved station is taken back 1.5 minutes sooner, and the question at S24 closes 2 h 10 min sooner. S33 11:00: the return's
first proof passed at 15:16 without the key, five minutes before its limit of three hours; with it the stated sigma is still over the bar at the limit, the
next proof begins two hours later, and the station is not taken back inside the run (17:05 without the key). The moved stations are out for 5,795 minutes for 5,711, and 16 are
taken back at their new place inside the run for 17.

**A restart while satellites are told open** (`restart.py`, Windows engine `gnss_processor_lf1230.exe`, 53e82de64c9db40f). S31 07:00 with the key on, saved after 08:56 with G19 told by its free links since 08:50
and G14 waiting for its flag, and started again from that state: over the 34 minutes to 09:30 all 10,880 phase-bias records carry the same flags as in the run that did not stop, and G14's rise
(09:04:30) and G30's telling (09:19:30) come at the same epochs. A guard that stood at a restart is held by the unit case alone.

**Key off** (task `lf_off_1`, commit 265f63a beside 203d5cf): 19 of 19 networks of the standard set are the same bytes in every table and product, and so are 4,340 of 4,340 receivers.

**Key on, the standard set** (task `lf_on_1`, commit 58dfff8): the same bytes as well, 19 of 19 networks and 4,340 of 4,340 receivers, where a change on day 146 was expected. The set holds one level move, G04 on day
146 at 00:57, and in the 90 minutes after it none of the 276 satellite-epochs with five free links stands off (`n146.py`). The key had nobody to tell: **it has not acted on
observed data yet.** Unit suite on the same commit: 8,003 cases, 7,948 passed, 55 skipped, 0 failed.

## 2026-12-30: armed in the seven two-system reference files

`network.ring_fix.open_level_unsettled` true in golden_field_refound and golden_sim_refound and through them in golden_field_n143..n147_refound, by the managing session on the author's words of 2026-12-30: "We should activate any fixes that are overall helpful. I don't care about a loss of a few mm when the fix solves a problem that causes tens, or more, mm error."

The draw on new cases (`gates/week_1228/reports/pair-judge_13.md`):

| new cases, the key on beside off (b17caeb) | on | off |
|---|---|---|
| open networks (11), settled readings over 10 mm farther off than without the station question and the level agreement | 3 | 10 |
| the same readings: over 10 mm nearer, farther than with the key off | 26, 1 | |
| the same, over 5 mm: nearer, farther | 73, 17 | |
| open networks, first fixes: over 10 minutes sooner, later (984) | 179, 72 | |
| the same, the mean | 3.9 minutes sooner | |
| all 33 networks, settled errors over 20 mm | 31 | 44 |
| wrong link-epochs of the simulated networks | 11,090 | 11,090 |
| held links | -0.006 % | |
| eight observed days: settled errors over 20 mm | 16 | 15 |

**Known losses, accepted with the arming**

- Receivers that estimate a new position every epoch have no such loss to cure: 0 settled readings over 10 mm farther off than without the station question and the level agreement, 2 with the key. No gain is proven for them.
- The network with the led station S02 14:30 pays: first fixes 5.6 minutes later in the mean, with free positions 12.1.
- One receiver loses its integers for over 30 minutes, and one never fixes with the key: the same, S44 at S30 10:00. Both bars stand at their limit.
- A station taken out comes back up to 12 minutes later (GCGO on day 145, 09:50 for 09:38).
- Two reported numbers miss their bars: readings over 5 mm farther off 28 for 42 (0.67 for at most 0.6), and 0.48 of the minutes off are told (at least half was asked).
- Four of the readings that improve also improve when the receiver starts a minute later. Without them the first line of the table is 3 for 8 and the second 23 for 1.
- 57 in 100 of the minutes told by the free links' word are of satellites that stood right (28 by the guard's).

**Not in the GPS-only files:** they do not arm the level agreement, and the loader refuses this key without it. The frozen and BeiDou lineages and the loader default are unchanged. In the standard set (19 networks, 4,340 receivers) the key tells nobody and changes no byte (`lf_on_1`). At the draw's hours on the eight observed days it acted for the first time on observed data, on six of the eight, and did little there. The judged code did not hold round 65's mends of the station question. The receiver's key `processing.ssr_unsettled_phase_out` stays off and is no part of the arming.

## 2026-12-31: the first acting on a reference network, 2024 day 129 (found in round 66)

The standard set, in which the key tells nobody, does not hold 2024 day 129. On that day's reference file (`golden_field_refound.json`) it acts: after a level move at 01:01:30 (G02) the network tells receivers that eleven GPS satellites are open, six from 01:02:00 and the last from 01:14:30. Without the key it tells none.

| built-in user, round 66 beside the version before it | with the key | without |
|---|---|---|
| hour 2, median 3D error | 17.9 mm | 83.9 mm |
| hours 3 to 6 | 9.1, 8.8, 5.7, 7.2 mm | 8.1, 8.9, 5.8, 7.3 mm |
| holds integers from | 01:29:30 | 01:39:00 |
| ten-minute medians, 01:00 to 01:30 | 21 to 38 mm farther off | |

The comparison holds round 66's change of the station question (card SVD6, section 15) as well; the user first differs at 01:02:00, the epoch of the first telling. Sources: `gates/merge_r66/WHY_f129.txt`, `gates/merge_r66/ADDENDUM_r66_barE.md`.
