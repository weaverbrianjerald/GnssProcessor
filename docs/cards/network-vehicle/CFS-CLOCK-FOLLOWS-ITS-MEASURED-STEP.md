# CFS: the held satellite clock follows the step that the network reads from its phases

**STATUS**

- **id:** CFS
- **topic:** network-vehicle
- **status:** open
- **summary:** A held satellite clock is tied to its value of the epoch before within 0.9 mm in 30 s. Beside a clock file that does not know the clocks' motion the tie holds restless clocks back, and wrong integers follow. The network reads each satellite's own step from its phases at every epoch. With the key the tie of each satellite takes its noise from those readings, and in a second form its value moves by them. Switched off by default.
- **knobs / posture:** `network.clock_anchor_follow` (`off`, `read`, `own`, `step`; default `off`); every other key as in the reference files.
- **code:** branch `net/clock-follows-step-2026-12-28`; `include/network/solve/ClockFollow.hpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/clock_follow_1228/`; the finding that asks for it: `D:/GnssProcessorSupport/gates/full_network_1227/CLOCK_RATE.md`.
- **source:** managing session, 2026-12-28 05:16, on reports 30 and 31 of session `buildtime`.

**Outcome.** Open; off, not to be armed yet. Beside a clock file that does not know the clocks, six simulated hours hold 0 of 409,656 links wrong (today's tie 1,967), and the error a receiver sees on restless satellites is 2.3 instead of 28 to 34 mm. Beside today's files 18 networks and 3,120 receiver starts show no harm, nor does a storm day. The second reading found two clock steps that nobody answered with the key on; both are mended, and the reader's planted jumps then give the bytes of the key off. Next: a run that saves its state with the key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why

Fourteen simulator runs of 75 minutes (page `CLOCK_RATE.md`, part 0), whose clock file does not know that 15 of 32 GPS clocks move by 24 mm rms in 30 s:

| tie | links held right | wrong | what a receiver applies, noisy GPS, rms |
|---|---:|---:|---:|
| today's, 0.9 mm in 30 s for all | 28,850 | 18 | 26.8 mm |
| 17 mm for all | 34,567 | 1,577 | 3.3 |
| by a list of satellites, quiet ones as today | 35,328 | 16 | 13.5 |
| the same, the reference clock's own motion counted | 36,444 | 0 | 3.0 |
| today's, beside a file that knows the clocks | 39,699 | 0 | 0.8 |

Three things follow. The quiet clocks have to keep today's tie. The restless ones need a tie of their own size, the reference clock included, whose motion stands against all others. And a list does not last: which clocks are restless changes from year to year. The network can read it.

## 2. What was tried before

Cards [BRD](../../record/refound/BRD_broadcast_referenced_level_2026-11-02.md), [BRD2](../../record/refound/BRD2_broadcast_remainder_hold_days_2026-11-03.md) and [BRD3](../../record/refound/BRD3_anchor_decoupling_clock_share_2026-11-06.md) added the same reading to a broadcast clock file (`network.apriori_clock_track`). It held on three
of four days. Two lessons are taken over: the common part of a constellation must not wander, because receivers then have to estimate their offset between the systems anew at every epoch; and what spoiled the fourth day was the anchor's own release of a clock, not the reading.

`network.clock_anchor_step_release` lets a clock go when its step is large. In the tables above its best form held 39,144 links right and none wrong, but it lets the clock go altogether, writes a mark for nearly every step (565 in 75 minutes) and needs a size in millimeters.

## 3. The rule

At every epoch, after all slip tests, for each constellation:

1. **Read.** The satellites' steps from the stations' phase differences (`satelliteStepEpoch`), without every arc that a slip test has flagged in this epoch and without stations that moved. Each reading comes with its standard error s and its degrees of freedom, from the stations' scatter.
2. **Center.** What a constellation's clocks have in common cannot be read. It is set so that the clocks known as quiet do not move: the weighted median of the readings, weights 1 / sqrt(own motion + s2).
3. **Own motion.** From a satellite's last 60 readings: the mean square of the readings less the mean of their s2. It counts only if the ratio of the two is beyond the F distribution at one accepted rate of error (0.1 %). No size in millimeters, no list. Otherwise the satellite counts as quiet and **nothing changes for it:** today's tie, no move.
4. **Answer** for a satellite with an own motion m2:

| form | the held value | the tie's noise |
|---|---|---|
| `own` | stays | m2 |
| `step` | moves by g times its reading, g = m2 / (m2 + s2) | what is left: g s2 |

5. **The reference clock** is pinned. In the form `step` its pinned value moves in the same way. In both forms what is left of its motion goes into all the others together (the term of `network.clock_pivot_frame_q`).
6. **Too few stations** (under five) or no standard error: today's tie for that satellite in that epoch. Counted, with the epochs moved, at the run's end.

**Two forms, because one question is open.** The reading is made of the phases of this epoch and the one before, and the solve uses the phases of this epoch once more. The form `step`, the one ordered, therefore counts them twice: its tie claims a reading's sigma that is not independent of the data it meets. `own` claims nothing of that kind; it only gives the clock the freedom it
has shown to need. If `step` holds more links but wrong ones among them, this is why.

`read` forms everything, writes the trace and changes nothing.

**An event at both edges** (standing invariant 7): a satellite that begins or ceases to count as restless is a row in the event trace, with its own motion and the reading's sigma. The value's move is told to the emitter (`record_step_m`), as every measured step is today, so no mark is written for it.

## 4. Order of proof, as ordered

1. The 75 minutes: the set with moving clocks; the same beside the file that knows them; the set with straight clocks.
2. Six hours on the cluster.
3. Days 146 and 153 of 2026 with a clock file made as ignorant as a broadcast one (`gates/one_product_1227/apriori_thin`).
4. The record with today's files: no harm.

**First, `read` alone** on three runs, to see whether the stated sigma of a reading is honest. That decides nothing but step 3 of the rule: if the stations' scatter understates the error, every satellite would seem restless.

## 5. 2026-12-28: built, and `read` alone (engine of a6ed714 joined with cards SVM and the chain trace's mend; `clock_follow_1228/read.py`)

107 unit cases passed. With the key off, and with `read`, the products are those of round 53's engine to the byte (75 minutes, simulator).

| 75 minutes from a cold start | readings | of restless clocks | a reading's error against the truth, and its stated sigma, rms |
|---|---:|---:|---|
| clocks move, the file does not know it | 8,404 | 2,926 | noisy GPS 2.50 and 2.29 mm; quiet GPS 1.98 and 2.36; Galileo 1.6 to 2.4 and 2.2 to 2.3 |
| clocks move, the file knows it | 8,404 | **0** | 1.3 to 1.5 and 2.2 to 2.3 |
| clocks do not move beside their file | 8,404 | **0** | the same |
| observed, day 146, a clock file made ignorant (straight lines between records two hours apart) | 9,212 | 3,029 | without a truth: it names G02 G05 G07 G12 G15 G16 G17 G19 G22 G27 G29 G31 and E19 E12 E14 E11 E09 E04, the list that the day's own clock file gives; today's tie holds 29,435 link-epochs there instead of 43,439, 1,848 of them with another integer |
| observed, day 146, today's clock file | 9,213 | 40 | without a truth: a reading is 0.45 to 1.3 times its stated sigma, 0.7 in the middle |

- **The stated sigma is honest,** on the safe side for quiet clocks. The rule needs no change.
- **It finds the restless clocks by itself:** the 15 GPS satellites of the list and E19, E12, E14, E11, with 17 to 43 mm and 3 to 15 mm. G10 and G14, 2.5 mm in the simulator's model, are at the edge.
- None of the 17,000 readings without a motion made a clock restless.

## 6. Forecast of the two forms, 75 minutes (frozen 05:56, before the runs)

| | today's | `own` | `step` | the file knows the clocks |
|---|---:|---:|---:|---:|
| links held right, clocks that move | 28,850 | 35.5 to 38.5 thousand | 37.5 to 40 thousand | 39,699 |
| wrong | 18 | 0 | **0** (if not, the phases are counted twice, section 3) | 0 |
| what a receiver applies, noisy GPS, rms | 26.8 mm | 2.5 to 4 | 1.5 to 3 | 0.8 |
| quiet GPS | 3.2 | 1.5 to 2.2 | 1.2 to 2 | 0.9 |
| clock marks | 0 | 0 | 0 | 0 |

- **Straight clocks, and the file that knows:** the same bytes as today in both forms, because no clock counts as restless.
- **The bars, from the order:** on the straight set not fewer links right than today, wrong 0; on the moving set wrong 0. For the way to six hours a form needs 36,444 right or more, what the list with the reference's walk holds.

### Read, 06:07

| | today's | `own` | `step` | forecast |
|---|---:|---:|---:|---|
| links held right | 28,850 | 35,598 | 35,332 | own met; **step missed** (37.5 to 40 thousand) |
| wrong | 18 | 0 | 0 | met |
| what a receiver applies, noisy GPS, rms | 26.8 mm | 3.1 | **2.4** | met |
| quiet GPS; Galileo | 3.2; 4.3 | 2.0; 2.3 | 1.9; 2.3 | met |
| clock marks | 0 | 0 | 0 | met |

**Straight clocks in both forms, and `step` beside the file that knows the clocks: today's product to the byte** (40,106 and 39,699 right, 0 wrong). The order's bar for the quiet clocks is met as far as it can be.

Neither reaches the 36,444 that I had set for going on to six hours. The values are as good as they were expected to be, the integers come later.

**Two likely causes, each tried by a setting** (frozen 06:07, before the runs):

1. **The reference clock is still G01,** a restless one. What is left of its motion, 2.2 mm, is a doubt that all other GPS clocks share anew at every epoch. With a quiet reference (`network.pivot_election` coverage falls on G26 and E36 here) I expect 36.5 to 38 thousand for both forms (`own.E`, `step.E`).
2. **The best earlier run also tied a clock again after one epoch instead of four** (`network.clock_anchor_recouple_epochs`), which brings the ties of all clocks in earlier after a cold start and has nothing to do with restless clocks. If so, `step.E.r1` holds 38 to 40 thousand, and today's setting beside the file that knows the clocks gains as well (`off.r1`: 40.5 to 42 thousand
   against 39,699).

**Read, 06:24**

| 75 minutes, simulator | links held right | wrong | noisy GPS at a receiver, rms | forecast |
|---|---:|---:|---:|---|
| `step.E` | 36,930 | 0 | 2.4 mm | met |
| `own.E` | 37,251 | 0 | 3.2 | met |
| `step.E.r1` | 37,692 | 0 | 2.4 | **missed** (38 to 40 thousand) |
| today's tie, the file knows the clocks, `off.r1` | 40,730 (39,699 without r1) | 0 | 0.8 | met |

- Both causes are real and each is worth a few percent of the links. **A restless reference clock costs 4 to 5 % of them,** not the values.
- **Tying a clock again after one epoch** gives 2 to 3 % more links in any cold start, also beside today's file. It has nothing to do with this card and is noted for one of its own.

**An observed day beside the ignorant clock file** (day 146, 75 minutes, `links.py`, `clocks_obs.py`; the control is the same day beside its own clock file):

| | links held | with another integer than the control | error of what a receiver applies, restless GPS | quiet GPS | Galileo |
|---|---:|---:|---:|---:|---:|
| control, today's file and tie | 43,439 | | | | |
| today's tie | 29,435 | 1,848 | 51.4 mm | 6.8 | 7.4 |
| `own` | 40,021 | 2,459 | 12.1 | 3.0 | 2.8 |
| **`step`** | **41,201** | **274** | **8.1** | 3.2 | 2.1 |
| `step` beside today's file | 43,445 | 0 | 0.0 | 0.0 | 0.2 |

- **`step`, the form that was ordered, is the better one on real data,** with a tenth of the differing integers of `own`. The doubt of section 3 (the phases counted twice) does not show here.
- **Beside today's file it does no harm:** no integer differs and no clock by more than 0.2 mm, though 40 readings of one satellite counted as restless.
- 274 link-epochs differ, most of them G29 and G26 at stations in and around Antarctica. Not looked into yet.

## 7. Forecast of the six hours (frozen 06:24, before the runs; arms `clock_follow_1228/six`, for the cluster)

| | today's tie | `step` | `step`, quiet reference | `own` |
|---|---|---|---|---|
| simulator, clocks move: wrong link-epochs | over 200 | **0** | **0** | 0 to 200 |
| links held in hours 2 to 6, against the file that knows | 5 to 25 points fewer | within 2 | within 1.5 | within 2.5 |
| noisy GPS at a receiver, rms over any ten minutes of hours 2 to 6 | 20 to 30 mm | 1.5 to 3 | 1.5 to 3 | 2.5 to 4 |
| days 146 and 153, ignorant file: links with another integer than the record | 2 to 8 % | under 0.7 % | under 0.5 % | |
| the same days with today's file: integers that differ, clocks | | 0; under 1 mm | | |

**Bars:** wrong 0 on the simulator; not one integer that differs beside today's file; on the observed days beside the ignorant file fewer than a quarter of today's differing integers. A form that fails one of them stops here.

## 8. What a live network still needs

A run that saves its state cannot use the key: the saved state has no place for the value that a reference clock was moved to, nor for the readings of the last half hour, and a run with both is refused at its start. A live network saves its state. So before it may carry this key, both have to go into the saved state, beside what card SVM puts there.

## 9. 2026-12-28, 06:27: the phase biases' marks decide between the forms (`pbmarks.py`, asked by newuser-fixes)

A receiver restarts or tests a satellite's integer when the counter of its phase bias moves. Share of satellite-epochs with a moved counter, restless GPS satellites:

| | the last ten minutes | the last 40 |
|---|---:|---:|
| the file knows the clocks | 0 % | 20 % |
| today's tie | 8 | 47 |
| list of satellites and the reference's walk (C2P) | 25 | 38 |
| let go by the measured step, quiet reference (S10E) | 36 | 46 |
| `own` | 24 | 39 |
| **`step`**, with G01 as reference and with a quiet one | **1; 0** | **26; 26** |
| day 146 beside the ignorant file: today's tie, `own`, **`step`** | 16; 29; **8** | 34; 33; **14** |
| day 146 beside its own file | 0 | 10 |

- **Only `step` keeps the phase biases still.** The other forms free the clock and leave the emitter to see its motion as a step of the biases. `step` tells it of every move (`record_step_m`).
- So `step` is better than the settings that hold more links (S10E 39,144, C2E 37,157), and the comparison by links alone was not the right one. The six hours read this share as well, and the receivers how often they lose a restless satellite's integer.

## 10. 2026-12-28: the six hours, on the cluster (HPC session; engine fef870c with this branch; tables `D:/GnssProcessorSupport/gates/hpc_1227/clock_follow/`)

With every new key off, day 146 and the simulator are round 53's products to the byte.

| bar of section 7 | result |
|---|---|
| no wrong link on the simulator where clocks move | **met:** `step` 0 of 409,656, also with a quiet reference and for `own`; today's tie **1,967** |
| no integer differs beside today's file | **met:** 0 on days 146 and 153, clocks within 0.1 mm from hour 2; on the simulator beside the file that knows the same bytes |
| beside the ignorant file fewer than a quarter of today's differing integers | day 146: 4,548 against 23,757, 19 %, met. Day 153: 4,866 against 14,341, **34 %, missed.** With a quiet reference 26 and 36 %, **missed** |

**The third bar is missed as it was frozen, and the count behind it does not measure wrong integers.** HPC ran the same count on the simulator: 1,420 differences where all links are right. It takes off each satellite's commonest offset and then each station's, and where the held links fall into groups of stations with different frames this invents differences. HPC's own comparison, one frame
for each connected group, finds 0 in every `step` run, and cannot see a shift of a whole station either (0 for today's tie on the simulator, where 1,967 are wrong). So on observed days neither count says how many integers are wrong. The bar was not changed after its run; what takes its place is the managing session's to say.

| hours 2 to 6 | links held, % | error of what a receiver applies, restless GPS, mm rms | phase-bias counters of restless GPS moved, % |
|---|---|---|---|
| simulator: the file knows; today's tie; **`step`** | 90 to 92; 77 to 84; **89 to 91** | 0.8 to 0.9; 28 to 34; **2.2 to 2.3** | ; 0.1 to 7.1; **0.0 to 1.0** |
| day 146, ignorant file: today's tie; **`step`** | 82 to 87; **85 to 90** | 23 to 31; **1.4 to 1.6, hour 2: 6.2** | 1.8 to 10.6; **0.0, hour 2: 8.5** |
| day 153, ignorant file: today's tie; **`step`** | 84 to 87; **86 to 88** | 26 to 29; **1.6 to 2.1** | 0.0 to 4.1; **0.0 to 0.1, hour 2: 1.6** |

- `own` moves the counters in 18 to 21 % of the epochs all six hours through: section 9 holds. A quiet reference clock brings nothing over six hours.
- **Hour 2 of day 146 is one satellite, G05.** The ionosphere-free slip test takes its clock's steps, up to 12 cm in 30 s, for slips: it frees its arcs at five to seven stations at once, five times in 40 minutes, with today's tie in the same epochs. The test asks for the satellite's common step only with `network.cycle_slip.if_phase_td_sat_centre`, which the reference files do not set. Tried in section 12.

**The cost, and its mend.** With twenty restless clocks the preparation took 0.42 s an epoch more, on one thread: each moved clock walked through all carried values of the network by itself. beb0458 moves all of them in one walk (section 12).

## 11. The receivers on those networks (HPC session; forecast and bars frozen before, `clock_follow_1228/six/FORECAST_receivers.md`)

| 122 starts of the simulator, 34 of day 146, at five start times each | the file knows | today's tie, ignorant file | `step`, ignorant file |
|---|---:|---:|---:|
| **simulator:** integers held right; wrong | 7,553,738; 0 | 6,670,156; **14,878** | 7,521,318; **0** |
| fixed within an hour | 99.8 % | 85.4 | **99.3** |
| last hour, middle 3D error | 17.6 mm | 28.8 | **17.5** |
| starts over 100 mm, of 610 | 0 | 16 | **0** |
| **day 146:** fixed within an hour | 96.5 % | 92.9 | **94.7** |
| last hour, middle 3D error | 15.1 mm | 22.3 | **16.4** |
| starts over 100 mm, of 170 | 5 | 4 | **4** |

**All bars met.** Every line that I forecast for `step` holds. Three of today's tie are missed, because it does less harm to receivers than I thought: 14.4 points fewer fixed on the simulator (15 or more), 3.6 on day 146 (10 or more), 1.47 times the error on day 146 (over 1.5).

## 12. 2026-12-28: all clocks in one walk, and the slip test that still believes the file

**The mend of the cost (beb0458).** `shiftCarriedClocks` moves all clocks of an epoch in one walk over the carried values. A unit case compares it with one walk after the other, bit for bit, at every carried site. On the simulator where clocks move (75 minutes, engine of 8906451, round 54 with this branch) the products and 39 of 42 traces are the same bytes as before; the other three (`network_datum_graph`, `network_run_summary`, `network_service_health`) differ in their columns of measured time only.

| 150 epochs | before | after |
|---|---:|---:|
| preparation | 102.7 s | **12.4** |
| whole run | 193 s | **119** |

Both runs shared the machine with others, so the whole run's time is a guide only; the preparation runs on one thread, and its processor time falls from 102.7 to 12.1 s.

**The slip test** (`network.cycle_slip.if_phase_td_sat_centre` = `satellite` together with `step`; 75 minutes; forecast `gates/clock_follow_1228/FORECAST_centre.md`):

| | `step` | with the setting | forecast |
|---|---:|---:|---|
| day 146, ignorant file: arcs of restless GPS freed by that test | 75 | **4**, the four that today's file has | met |
| links held (the file that knows: 43,439) | 41,201 | 41,548 | missed (41.8 to 43.4 thousand) |
| link-epochs with another integer, count of section 7 | 274 | 2,171 | **missed** |
| the same, one frame for each connected group (`groups.py`) | 0 | 0 | |
| phase-bias counters of restless GPS moved, last ten minutes | 8 % | **0** | met |
| error of what a receiver applies, restless GPS; Galileo | 8.1; 2.1 mm | **2.9**; 3.4 | |
| simulator: links right; wrong | 35,332; 0 | 35,383; **0** | met |
| day 146, today's file: links held; another integer, count of section 7 | 43,445; 0 | 43,516; **97** | the second bar **missed** |
| the same, one frame for each connected group | 0 | 0 | |

The bar "no other integer beside today's file" is missed as it was frozen. The 97 come from the count that section 10 shows to be no measure; the count by groups finds none. That count is blind to a shift of a whole station or satellite (0 on the simulator for today's tie, where 1,967 are wrong), so it does not acquit the setting either. The simulator's truth does: none wrong.

For comparison, the count by groups beside the ignorant file on day 146: today's tie 155 link-epochs that contradict the control, `own` 41, `step` 0.

**So** the setting does what HPC's finding asks for: the test no longer frees the arcs of a clock that stepped. It changes today's product slightly and has an open doubt of its own (card PCE section 11), so it is not tied to this key. It is a candidate for networks whose clock file does not know the clocks.

## 13. The record with today's files: forecast (frozen 2026-12-28, 07:05, before any of these runs)

**Runs:** the record's networks, six hours, today's reference files, `network.clock_anchor_follow` `off` against `step`, one engine. Then the common receivers on each network whose product differs.

| | forecast |
|---|---|
| held values moved | under 1 % of the readings; the files know the clocks, so none should be called restless for long |
| integers that differ, free of frames | **0** on every network |
| held share | within 0.2 point on every network |
| receivers, hours 2 to 6 | within 0.5 mm in the median on every network; none over 5 mm worse |
| simulator with straight clocks | the same bytes |

**Bars (no harm):** 0 wrong on the simulator, no integer that contradicts its group, no network over 0.5 point fewer links held, no receiver start more over 100 mm.

**What would speak against `step`:** the storm days of May 2024. There the phases of many stations are noisy at once, and a reading's noise could pass for a clock's own motion.

## 14. 2026-12-28: beside the fast engine; the setting of the slip test is withdrawn

**With the clocks and biases of a second engine at 1 s** (newuser-fixes, card TWE2 sections 10 and 11; simulator, last ten minutes, restless GPS, clock and biases together, rms mm):

| | the file knows | today's tie, ignorant file | `step`, ignorant file |
|---|---:|---:|---:|
| fast product, every 1 s | 1.7 | 9.1 | **2.0** |
| fast product, every 5 s | 2.9 | 9.3 | **3.5** |
| fast product, every 5 s, 2 s late | 3.9 | 9.7 | 5.1 |
| jump of the error at a new solve | 0.9 | 3.5 | 1.0 |

Every line of its forecast is met. With the key off this engine gives its earlier run to the byte.

**G24, a quiet satellite, has a moved bias counter at all 20 of the last epochs** with `step` and with today's tie, and none beside the file that knows. It comes from the restless reference clock G01: with a quiet reference (`network.pivot_election` = `coverage`, run `moving_step.E`) no quiet GPS satellite's counter moves in the last ten minutes.

**The setting of section 12, `if_phase_td_sat_centre` = `satellite`, is no candidate any more.** The last sentence of that section is taken back. netstop-next named a reason that no ledger row holds: with the setting on, the armed jump test no longer reads a link's own step but the centered one, so a satellite's or station's common part stands in it. The runs show it:

| flags of the arc jump test | in both | without the setting only | with it only |
|---|---:|---:|---:|
| simulator, clocks move | 0 | 0 | **22** |
| day 146, ignorant file | 43 | 10 | 22 |
| day 146, today's file | 45 | 8 | 7 |

The simulator's set holds no slip at all, so its 22 flags are all false (`false_jumps.py`); most are of quiet satellites. I had looked at the ionosphere-free test alone and not at the jump test. A second reason: the earthquake response reads its level from the same samples, and its known weak case is an epoch in which every satellite steps (card SPC2, section 9, point 7).

**The better way, netstop-next's proposal, not built:** the reference files arm `if_phase_td_sat_clock_event`, which keeps the arcs of a satellite that is flagged with one common step at most of its stations. A 12 cm step passes the test's bar (10.7 cm and more) at some stations only, so the rule does not speak. If it asked for the satellite's own step with its stated error, which this card already forms at every epoch, in place of the share of flagged stations, G05 would keep its arcs and no other test's value would move.

## 15. 2026-12-28: the managing session's rulings on reports 32 and 33

- **The third bar of section 7 is replaced because its measure failed on truth.** It is not met: with it the result on day 153 stays 34 % for a quarter. In its place:
  (a) truth on the simulator, network and receivers: 0 wrong, **met** (sections 10 and 11);
  (b) the receivers on observed days: **met** (section 11);
  (c) new: on days 146 and 153, the holds that their own post-fit phase contradicts, `step` against today's file, no more with `step` than chance allows. The HPC session adds it to the record's run (section 13).
- **The key goes to round 55 switched off** on (a) and (b). (c) is read before any arming.
- **Second reader:** slipmove-r50b.
- **Saved state:** the moved reference clock and the last readings go into it after the record's run. Until then a run that saves its state refuses the key.
- **The slip test's setting stays withdrawn** (section 14). netstop-next gets the piece on `if_phase_td_sat_clock_event`, the satellite's own step with its stated error, behind a key.
- **Clocks held again sooner** (`network.clock_anchor_recouple_epochs`): card [CRE](CRE-CLOCKS-HELD-AGAIN-SOONER.md), no runs now.

## 16. 2026-12-28: the record with today's files, and the count that takes the third bar's place (HPC session, on the cluster)

18 networks of six hours, `off` against `step`, one engine (54305f8c3d85cd59; `off` is round 53's record in 18 of 18), and 3,120 receiver starts at five start times on each side. Tables: `D:/GnssProcessorSupport/gates/hpc_1227/clock_follow/` (`rec_nets.txt`, `rec_receivers.txt`, `off_after_*.txt`).

| | forecast (section 13) | found | |
|---|---|---|---|
| simulator | the same bytes | both networks the same bytes, 0 wrong | met |
| held values moved | under 1 % | 0 to 0.38 % (day 143: 169 values, at most 3.8 mm) | met |
| integers that differ | 0 on every network | 0 on 17; **one link on day 147, GPS alone** | **missed by one link** |
| held share | within 0.2 point | worst hour -0.16 point | met |
| receivers, median | within 0.5 mm | 0.00 mm on every network | met |
| receivers, none over 5 mm worse | none | **2 of 3,120** | **missed** |

**The bars of section 13 are met:** 0 wrong on the simulator; held links within 0.5 point; starts over 100 mm 7 for 7 with two systems and 10 for 11 with GPS alone.

- **The one link** is G14 at MAJU00MHL, from 05:54:00 to the end. Over its 12 epochs its own phase stands 13.2 mm off its integer with `off` and 0.2 mm with `step`. It speaks for `step`.
- **The two starts** are at POHN: 108.5 to 117.7 mm (day 146) and 16.8 to 30.1 mm (day 145, GPS alone). The other way UTQI on day 154 goes from 192.6 to 67.3 mm.

**Bar (c) of section 15:** holds that their own post-fit phase contradicts, days 146 and 153 together, each network judged by itself (regional-loss's `off_after.py`):

| | today's file, `off` | today's file, `step` | ignorant file, `off` | ignorant file, **`step`** |
|---|---:|---:|---:|---:|
| holds | 3,328 | 3,328 | 3,562 | 3,593 |
| let go by sign or size | 49 | 49 | 200 | **48** |
| 0.35 cycle or more off afterwards | 2 | 2 | 33 | **5** |
| gone to the tree 8 mm or more off | 6 | 6 | 36 | **7** |

Beside today's file nothing moves. Beside the ignorant file `step` has as many contradicted holds as today's file has, up to 3 in 3,593. Whether that is "no more than chance allows" is the managing session's to say; 5 against 2 in some 3,500 is well within the chance of two counts of that size.

**Not covered by the record:** the storm days of May 2024, named in section 13 as what could speak against `step`. They are not on the cluster.

## 17. 2026-12-28: a storm day (forecast `gates/clock_follow_1228/FORECAST_storm.md`; code before the mends of section 18)

Day 132 of 2024, 11 May from 00:00, 75 minutes, 55 stations, today's field reference file; beside the day's own clock file and beside one made ignorant (straight lines over two hours). Section 13 names this as what could speak against `step`.

| | forecast | found | |
|---|---|---|---|
| today's file: quiet clocks called restless at the end | at most 3 | 0 | met |
| today's file: held values moved | under 5 % of the readings, none over 30 mm | 6 of 8,375, at most 3.7 mm | met |
| today's file: link-epochs that do not fit one frame a group | 0 | 0 of 23,944 | met |
| today's file: held links | within 1 % of `off` | 24,250 against 23,973, +1.2 % | missed, upward |
| ignorant file: held links | over `off`, within 6 % of today's file | 16,497, `off` 11,758, today's file 23,973 | over `off`; the second half **missed by far** |
| ignorant file: link-epochs that do not fit, against today's file | `step` no more than `off` | `step` 25, `off` 4 | **missed** |
| stated error of a reading | 3 to 6 mm | 2.3 mm GPS, 2.1 Galileo, as on a quiet day | missed: the storm does not make the readings noisier |

**The bar is met:** beside today's file nothing that does not fit, and no links lost. The storm does not make a quiet clock look restless.

**The two misses beside the ignorant file:**
- **Fewer links than hoped is the start.** In the last ten minutes 292 links an epoch are held with `step`, 309 with today's file and 209 with today's tie. On day 146 the start with `step` runs beside that with today's file; in the storm it lags by about ten minutes.
- **The 25 link-epochs are one link,** G03 at MAJU00MHL, which stands (1, 1) from the run with today's file for the last quarter of an hour. With today's tie the same link stands (1, 1) off as well. The count names the other links of the station because its frame starts at the wrong one. Which of the two integers is right is not known. It does not come from `step`.

## 18. 2026-12-28: the second reading (slipmove-r50b, `gates/clock_follow_1228/SECOND_READING_slipmove.md`) and its mends

With the key off the reader found nothing against round 55. With it on, two kinds of clock step went unanswered. **Both were errors of this rule, and none of the runs above could show them.**

1. **A single jump of a quiet clock.** The key switched the single moves (`networkClockStepMove`) off for every clock, and the rule's own answer is for restless clocks alone. They now run for every clock that the rule has not moved in the epoch (23e7a1e).
2. **A restless clock without a reading.** A large step of its clock can flag most of a satellite's arcs, and fewer than five are left. It kept today's tie. It now gets a tie of its own motion for that epoch, in both forms and for a reference clock too. This departs from the base form of the order of 05:16 ("read by too few stations: today's tie"), for restless clocks only.
3. **A step that its stations do not share** no longer moves a restless clock (the reader's third point, seen in no run).
4. **What the loose tie lets the solve take is not read a second time** (81f2225, found by the reader in the mend).

**The planted jumps,** 0.30 m, 45 minutes into the straight set of the simulator (forecast `FORECAST_holes.md`):

| | key off | `step` before | `step` mended |
|---|---:|---:|---:|
| on the reference clock G01: links right; wrong | 40,108; 0 | 37,266; **381** | 40,108; **0** |
| stations opened, none of which moved | 0 | 16 | 0 |
| on the carried clock G26: links right; wrong | 40,107; 0 | 40,107; 0 | 40,107; 0 |
| product against the key off | | differs | **the same bytes, both jumps** |

**G05 at 176190 s of day 146, ignorant file,** six of ten arcs flagged, no reading:

| | before | mended |
|---|---:|---:|
| emitted clock takes, of 119 mm | 15 | **117** |
| its bias counter afterwards | moves at every epoch | moves once, then stands |
| error of what a receiver applies, restless GPS, last 40 minutes | 8.1 mm | **3.1** |
| links held; link-epochs that do not fit one frame a group | 41,201; 0 | 41,288; 0 |

The simulator with moving clocks, day 146 beside today's file and the storm day beside both files hold neither kind of step: their products are the bytes of before the mends. **Every line of the forecast is met.** So part of what section 10 puts down to the slip test in hour 2 of day 146 came from this.

## 19. The measure for observed days (managing session, 2026-12-28)

**The holds that their own post-fit phase lets go,** by sign or size, each network judged by itself; days 146 and 153 together (section 16): 49 with today's file, with and without `step`; beside the ignorant file 200 with today's tie and **48 with `step`**. It takes the place of the count of differing integers of section 7, which called 1,420 link-epochs different on the simulator where all links are right: it takes off one offset for each satellite and one for each station, and where the held links fall into groups with frames of their own such a pair does not exist.

## 20. 2026-12-28: the managing session's rulings on report 34

**The departure from the base form is accepted.** A restless clock that cannot be read in an epoch gets a tie of its own motion for that epoch. It fits the rule on three conditions, and all three hold:

1. **A clock is called restless only on its own earlier readings.**
2. **Without such readings the answer is today's tie.**
3. **The planted jump on a quiet clock gives the bytes of the key off** (section 18).

**The storm day of section 17 is outside the evaluation's days.** It is a look at a hard case and not a bar.

**What its miss is made of** (`gates/clock_follow_1228/storm_miss.py`). Beside the ignorant file `step` lacks 9,089 link-epochs that the run with today's file holds, and holds 1,336 that it does not:

| the lacking link-epochs | storm day | day 146 |
|---|---:|---:|
| of links that `step` holds later | 6,032 (66 %) | 1,724 |
| of links that it does not hold within the 75 minutes | 2,535 (28 %) | 383 |
| of links that it held before and let go | 522 (6 %) | 1,256 |
| first hold later by, middle: restless; quiet satellites | 4.0; 5.5 minutes | 0; 0 |

So the miss is a slower start, for quiet satellites as much as for restless ones, and not integers that were lost. Why the start is slower in the storm than on day 146 is not known.

**Still to come before the key may be offered for arming:** the proof that a run with the key can be stopped and started from its saved state. Its second reader is slipmove-r50b.

## 21. 2026-12-28: a run with the key saves its state (branch `net/clock-follow-saved-state-2026-12-28`, not in round 55; forecast `gates/clock_follow_1228/FORECAST_saved.md`)

**What the state holds more** (station section, version 6, only where the key acts): the value each reference clock is pinned at, its level, each satellite's last readings and the time of the last one. A run that cannot hold a moved reference clock refuses the state. Second reader: slipmove-r50b (`SECOND_READING_slipmove_saved_state.md`), whose three points are built: readings are counted in the reader's epoch interval, a damaged line of a reference clock refuses the state in every run, and a unit case saves the state while a jump is still being followed.

**First proof** (engine of 639beeb): a cold run beside the ignorant clock file writes its state at 01:04:30; a second one starts from it at 01:05:00.

| | simulator, clocks move | day 146 |
|---|---|---|
| links held in the first epoch, both runs | 531, the same | 575, the same |
| other integers in links held by both | 0 of 11,386 | 0 of 22,946 |
| the clocks' readings | 1,197, every field the same | 2,499: the same for 3.5 minutes, then up to 0.7 mm apart |
| forecast ("every one within 0.001 mm") | met | **missed** |

**The miss is not the clocks' memory.** The start called one step a slip that the run without the stop did not, because the state lacked each station's noise scale of the slip test (card SVM, last section; mended). **A second line is missed as worded:** a run without the key refused the state, but by the older check of the settings, which tells the two apart already. The proof is repeated with the mend, and with a run that passes the older check.

The engine's truth audit counts 2,292 links wrong in the start on the simulator. It cannot judge a start (`docs/onboarding/warm_start.md`); the same links are right in the run without the stop, with the same integers.

## 22. 2026-12-28: the second proof of a start with the key (engine of a4d18e4)

| | simulator, clocks move | day 146 |
|---|---|---|
| the clocks' readings over the start | 1,197, every field the same | **2,499, every field the same** |
| rows of the ionosphere-free slip test | | 34,436, every field the same |
| other integers in links held by both | 0 of 11,386 | 0 of 22,959 |
| links held at the end, without the stop; in the start | 616; 601 | 565; 566 |

**Forecast met on both beds.** The 15 links on the simulator are those that every start fixes later (card SVM, last section), key or no key.

**The refusal by a run without the key** was not tried: my run had a wrong value in its file and did not load. It is repeated on the next engine.

**The clocks have a section of their own in the state now** (59527b6), because the repair for runs without the key needs it (`gates/clock_follow_1228/FORECAST_repair.md`): the station section is written only with its key. Version 6 of that section was never in use and is gone.

## 23. 2026-12-28: the same proof on the final code (engine of 4e54fe5, the clocks in a section of their own)

Every line of section 22 again: 1,197 and 2,499 readings and 34,436 rows of the slip test the same in every field, no other integer, 531 and 575 links in the first epoch in both runs.

**The refusal by a run without the key does not apply any more:** since the repair for runs that save their state (card SVM, last section) such a run holds a moved reference clock too. Given the simulator's state, whose reference clock stands 71 mm off, it put the value back and went on. Refused is a state with a moved reference clock by a run that applies no measured step, and a damaged line; both are held by unit cases alone, no run has shown them.

**With this the managing session's three conditions of 2026-12-28 are met** (the two holes, a run that saves its state, the measure). What is open before an arming: the clock's own tie through a stop of the network, ordered as part of this card, and the managing session's word.
