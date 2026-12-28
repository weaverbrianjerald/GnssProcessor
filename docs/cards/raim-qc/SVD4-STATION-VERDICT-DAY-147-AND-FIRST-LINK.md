# SVD4: two removals of good stations by rule K, day 147 and the wrong first link (continuation of card SVD3)

**STATUS**

- **id:** SVD4
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md) at the 60 KB bar. Rule K takes a station out when most of its
  links are refused for their fraction. Part one: MAJU on 2026 day 147. Its phases were disturbed at the station from about
  03:20 to 05:00, in both systems and in every direction, so the removal at 04:20 was right for the data although the station
  had not moved. Part two: a station with one wrong first link looks alike to rule K. Part three (sections 5 to 7): LCK400IND on
  day 155, a good station, was taken out; since then rule K's count only asks and the station's own position answers. Built behind
  a setting, default off, and proven on 14 short runs. **Eight whole days (section 7.4) speak against arming it:** two stations at rest went
  out by the answer "moved", and the stations nobody took out held 0.18 % fewer links.
- **dates in the text:** 2026-12-27, 2026-12-28
- **knobs / posture:** `network.station_verdict_ask` ("off", "links", "by_system"), default "off", not armed. Rule K is
  `network.station_verdict_fraction`, armed.
- **code:** `network/qc/StationAsk`, with its places in `RingFixDecide`, `RingFixHold`, `ChainDatum`, `PassASlipDrains`, `StationReturn`.
- **run dirs:** `D:/GnssProcessorSupport/runs_dzw/_rap_MAJU_M0` to `_M3` (engine `gnss_processor_vf1.exe`, sha256[:16] 9bfe67d5176d5fad);
  the network's run is `D:/GnssProcessorSupport/runs_rE/_rap_GE14_n147_6`.
- **source:** the managing session's orders of the night of 2026-12-27. Gate folders `D:/GnssProcessorSupport/gates/maju_147_1227/`
  (forecast frozen before the runs) and `ruleK_first_link_1227/`.

**Outcome.** MAJU's removal on day 147 was right for the data as they were. Processed alone, with published orbits and clocks, the
station shows the same trouble: phase residuals of 14 to 19 mm on satellites over 30 degrees where 5 to 8 mm are usual, shared by
GPS and Galileo satellites that stand in the same direction. No rule is changed. The form for a wrong first link is not built: the
record holds no such case, and the armed ionosphere screen removes it in the dense network. LCK4's removal on day 155 (section 5)
took out a station whose data were quiet. The answer (section 7): a station that rule K's count names stays in, barred from new
integers until its links are quiet, and goes out only when its own position says that it has moved or cannot answer in three hours.
Over eight whole days (section 7.4) that answer is not safe: the receiver states 7 mm while its error passes the 0.1 % level in 8 % of the windows.
Not armed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. MAJU, 2026 day 147: was the removal at 04:20 right?

**What the network did** (rerun E, `_rap_GE14_n147_6`). Between 03:01:30 and 04:03:30 eleven links of the station were opened by a rule and
three more ended in a gap.

| rule | links |
|---|---|
| the sign of the held link's phase (`network.ring_fix`, the monitor of the residual's sign) | G17 03:37, G07 03:45, G19 03:47:30, G04 03:49:30, E30 03:52, E18 03:56:30, E27 04:03, E07 04:03:30, held for 48 to 198 minutes before |
| the residual's size | E34 03:21, G01 03:24, G30 03:59:30 |
| a gap | G08 03:01:30, G03 03:32:30, G22 03:48:30 |

At 04:20 rule K removed the station with 60 % of its links refused. It came back at 05:51 at its held coordinate, 1.5 cm across and
1.7 cm in height from where its test placed it.

**The raw data.** From 03:30 to 04:20 no epoch is missing. The eight links carry no loss-of-lock digit, and their signal strength is steady.
The file does not state the receiver clock.

**The station alone.** Four runs of the station by itself, with the published orbits, clocks and biases of COD, GPS and Galileo, 00:00
to 06:00. Nothing of the network enters. Forecast: disturbed at the station if the phase residuals from 03:30 to 04:20 are at least twice
those from 01:30 to 03:00.

| root mean square of the phase residuals, mm | 01:00 to 02:50 | 03:30 to 05:00 |
|---|---|---|
| satellites at 30 degrees and more | 5 to 8 | 14 to 19 |
| satellites lower than 30 degrees | 8 to 15 | 13 to 49 |

The line is met, and the disturbance ends at about 05:00, forty minutes after the removal. A rise on low satellites alone begins at 02:50.

**It lies in the air over the station.** Two satellites of different systems share no clock, no orbit and no tracking channel. The
five-minute means of their residuals go together when the two stand in the same direction (`same_way.py`; the null turns each Galileo series in time):

| angle between the two satellites | mean product, 03:20 to 04:30 | 95 % of the null | share of the null at or over it |
|---|---|---|---|
| under 20 degrees | +0.35 | +0.21 | 0.0025 |
| 20 to 40 | +0.04 | +0.17 | 0.31 |
| 40 to 70 | -0.01 | +0.11 | 0.53 |

In the quiet hour before, the products are +0.45 and +0.22 for the first two rows, at half the size (median over the
satellites 5 mm, against 10). During the disturbance satellites more than 20 degrees apart share nothing, so it is finer than that. The ionosphere-free phase does not contain the first-order ionosphere, which leaves the wet
part of the air. The hour is mid-afternoon at the station. No weather record was read.

**What was forecast and did not come.**

- The free station-only run does not show a steady tilt, high to the east and low to the west. The ten-minute means change by up to 81 mm
  from one window to the next (E27, 04:00 to 04:10).
- A gradient of the wet delay does not take the disturbance up (run M2: 18 to 40 mm against 18 to 36 without it), nor does an antenna that is free to move (run
  M3: 16 to 32 mm). An antenna that moved is not the cause.
- From 02:30 to 03:50 the station's own wet delay rises by 11 mm (run M1), the network's by 39 mm. **Not explained.** The tilt of 23 to 100 mm that the
  opened links show against the network's held state goes with the network's value and not with the station's own.

**Reading.** The rules that opened the links did what they are for: held integers were contradicted by the phase, because the phase was
disturbed by several centimetres. A test of the station's own quietness, not only of its coordinate, would name the reason. Nothing is proposed: one
case in the 18 networks of the record. Read once.

## 2. Rule K and one wrong first link: the form on paper

The first link of a system fixes the station's phase bias for that system. If it is a wrong integer off, every other link of the system
is refused for the same fraction, and rule K removes a good station. MAJU is not such a case (its trouble began before a first link changed, in both
systems), nor is BOGT on day 155 (opened by route C at 03:00 and removed for its carried offset). Three removals in the dense
Oregon runs without the ionosphere screen are:

| case | refused of links, GPS | refused of links, Galileo | one common shift fits the free GPS links | the shift |
|---|---|---|---|---|
| P154, day 311 | 4 of 8 | 0 of 4 | 40 of 40 epochs, median p 0.87 | 0.48 cycle, 15 sigma |
| P154, day 313 | 4 of 6 | 0 of 3 | 40 of 40 epochs, median p 0.50 | 0.50 cycle, 13 sigma |
| P739, day 317 | 4 of 7 | 0 of 7 | 8 of 40 epochs | 0.2 cycle at the end, two groups before |
| MAJU, day 147, for comparison | 7 of 7 | 4 of 8 | 0 of 40 epochs | no single shift |

**The form.** At rule K's second window, for the system with the larger share, with the free links' fractions f_i and stated sigmas s_i:

1. T = sum((f_i - c)^2 / s_i^2) at the best common c, chi-square with (links - 1) degrees of freedom if one first link is off.
2. c^2 / var(c), chi-square with one degree of freedom if there is no shift.
3. The other system has no link refused for its fraction and at least two held.

If T is not refused at 0.1 %, c is significant at 0.1 % and point 3 holds, the station stays in, its first link is cut and the system
gets another one. In every other case rule K acts as today.

**Why it is not built.** It has not happened in the record's 18 networks, and the armed screen
([LIS](../network-vehicle/LIS-LINK-IONOSPHERE-SCREEN.md)) removes the case in the dense network. A station moved by 5 cm (S48 on the simulator) passes point 1
with three free links in each system, so point 3 is needed, and with one system the form must not act. With 3 to 7 links in a system chance
alone gives so uneven a split in 4 to 14 % of cases. The managing session, 2026-12-27: no form is built now; it is taken up if the
global network shows the case once. The simulator case for that day is written in `gates/ruleK_first_link_1227/NOTE.md`, section 5.

## 3. 2026-12-27: day 154 with the rule of the station's own noise

The last run that the ledger row of `network.station_verdict_variance` asked for (card [SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md), fifteenth and seventeenth part, has the level and the simulator run). 2026 day 154, two systems, six hours, the reference files of int 5479a8b with the key on, engine m1227r51; run `runs_vn/_rap_V_n154_6`, forecast `gates/vnoise_1222/FORECAST_v154.md`, frozen before it.

| line of the forecast | result |
|---|---|
| exit 0, 720 epochs | met |
| products equal to the record's row (rerun F, `GE15_n154_6`) to the byte | met |
| no station named by the rule | met |

Read once. Nothing is missing for the key any more. It stays off: whether the station test may also name a station by its own noise is the author's question.

## 4. 2026-12-27: armed in the seven two-system reference files

`network.station_verdict_variance`, by the managing session on the author's word of the morning, "adopt everything that is helpful". It answers the question at the end of section 3. Second reader: netstop-next, agree. The GPS-only files carry no station test, and the loader refuses the key there. Known cost, limits and the forecast for the record's rerun: `gates/vnoise_1222/ARM_READY.md`.

## 5. 2026-12-27: LCK4 on day 155, and what rule K's count cannot tell

With the jump threshold by satellite pass (`network.cycle_slip.gf_arc_jump_hybrid_m`, card [GFI2](../slip/GFI2-GF-CROSS-SECTION-TEST.md)) armed, rule K takes LCK400IND
out on 2026 day 155 from 02:10:00 to 03:11:00 (rerun G, `runs_rG/_rap_GE16_n155_6`; the same epoch in `runs_fr/_rap_FA_n155_6`). Without the key
its share is 0.30, 0.33 and 0.28 in three windows, one of them over the bar of 0.3. The station came back at its held coordinate, 5.6 mm off sideways.

**Its data were quiet.** Processed alone with published orbits, clocks and biases (`runs_ruleK/_rap_LCK4_M0` to `_M2`, engine m1227r51), its phase
residuals from 01:50 to 02:10 are 14.2 mm, and 13.5 mm from 00:50 to 01:20. MAJU's (section 1) had doubled.

**Its low links lean to one side.** The six links refused for their fraction stand at 19 to 30 degrees and are all 0.22 to 0.44 cycle too long; the held
ones stand at 31 to 79. Over the eight days of rerun G 33 of LCK4's 36 low links (under 31 degrees, counted by hour from 01:00) lean that way; over all
stations the split is even (771 links, 50 %). LMMF00MTQ (29 of 36), VOIM00MDG (13 of 14) and URUM00CHN (5 of 29) also lean. The hours of one pass are not
independent, so the counts look firmer than they are.

**Its height does not fit.** Alone it is 4 cm below the IGS coordinate, in the proof 8.8 cm, with the wet delay of the network 3.5 cm above its own. The
likely cause is an error that depends on elevation, such as reflections near its small antenna without a choke ring, the only one of its kind in the
network; its calibration is complete. The cause is not shown.

| line of the forecast (`gates/ruleK_1227/FORECAST_LCK4.md`, frozen before the runs) | result |
|---|---|
| the wet delay alone 15 to 35 mm above the network's from 01:50 to 02:10, residuals under 1.5 times | **missed in sign:** 35 mm below (22 with a gradient); residuals 1.05 times |

**What follows.** A high share of refused links has four causes: disturbed air (MAJU), one wrong first link (section 2), a standing error of the station
(LCK4), and a fault (planted cases only). The links' pattern alone does not separate a move from chance within 20 minutes: for the planted 5 cm move at
S48 chance fits a displacement as well in 6 % of draws, for LCK4 in 4 %; two of the four planted cases had three such links, too few to fit. The
station's own position separates them, and the return's proof computes it, but only after the removal. **Proposed, not built:** at rule K's naming the
proof runs while the station stays in, without new fixed links and not as a reference, and the station goes out if the proof finds it off sideways or does
not settle. Open before a build: whether the proof is as good while the station still takes part in the corrections it is tested against, and how many
wrong links a station moved by 2, 5 or 10 cm holds in the meantime. Page: `gates/ruleK_1227/PAGE.md`. Read once.

## 6. 2026-12-27: rule K's base form on paper: the count asks, the station's own position answers

A fifth case the same day: with BeiDou floating beside GPS and Galileo on day 146, GUAM00GUM goes out where the control keeps it, by five link rows of 187.
Desk only, on tables of runs on record; candidates and expectations frozen before the numbers (`gates/ruleK_1227/CANDIDATES.md`, b8d30e44a3cce349). Paper:
`gates/ruleK_1227/PAPER_RULE_K.md`.

- **No count separates a fault from a good station.** The 30 % came from the simulator, where right stations stay under 27 %; on eight field days they reach 60 %. A
  hypergeometric and a beta-binomial count, in the unit of links, call LCK4, MAJU and GUAM as anomalous as the planted faults, and give 5 and 4 times more alarms at right
  field stations than a level of 1e-3 states. An F test for a sideways move in the links' fractions has no false alarm and finds none of the planted moves (missed: some
  windows were expected).
- **The station's own position does.** 16 good station-days that rule K named, 14 stations: 1 to 20 mm off sideways, p from 0.003 (stated sigma and a constant part of
  5.5 mm, chi-square with 2 degrees of freedom). Eight proofs of planted moves of 5 to 50 cm: p under 2e-14.
- **It works while the station stays in.** Receivers with the data of S48 and S05 on networks that hold those stations at a wrong place: 5 to 17 mm from the truth after an
  hour; 50 cm is found after 10 to 15 minutes, 5 cm after 44 to 88, the controls never.
- **Opening the station's position in mid-run without starting its links again gives wrong answers:** with 50 cm planted at S48 the test says "not moved" for an hour.

**Proposed, not built:** the count only starts the station's receiver; while the question is open the station stays in, gets no new integer and is no reference; it goes out
when the receiver says that it has moved, or has no answer in three hours. Worked out on the planted runs, wrong held link-epochs up to the answer: 0, 197, 68 and 2,902
(5 and 50 cm at S48, 5 and 50 cm at S05), against 0, 131, 0 and 5,176 with today's removal and 19, 5,895, 68 and 8,500 without any. A code clock step at S48 has no answer:
114, against 16 today, and 1,868 if new integers were allowed. Open: the constant part comes from past days and has to come from the same day; field evidence for a
receiver beside a station that stays in. Read once.

## 7. 2026-12-27: the question, built and proven on short runs

Setting `network.station_verdict_ask`, default "off". Forecasts frozen before the runs (`gates/ruleK_1227/FORECAST_proof3.md` with six addenda, `FORECAST_proof4.md`,
19d9932ec91b3f3c). Second reader of every commit: cards-census (`gates/card_census_1222/SECOND_READING_station_ask.md`).

**The form.** The count of section 6 (beta-binomial at the other stations' rate in the same ten minutes, 1e-3) opens a question. The station stays in and gives up the
integers it decided since its last ordinary window (p over 0.05). It is barred from new integers and from datum roles, and a link that leaves the tree in that time keeps
no integer. The bar ends at the first window without a refused link while the question stands, and at the first ordinary one after the answer, two hours later at the
latest. The station's receiver, with a new position at every epoch, answers "moved" (1e-3, integers held, ten minutes in a row: out) or "not moved" (integers held for ten
minutes, precise enough to see 5 cm). Without an answer in three hours the station goes out. After "not moved" one shift shared by the free links of a constellation for ten
minutes starts its arcs of that constellation anew.

**What the first form taught.** The first engine (8338c6c) barred the station up to the answer and asked for 30 minutes of integers. It ran the clock step, 50 cm at S48
and S05, SYOG and two Oregon days. Three faults were found and mended: a new question within two hours ended the search for a wrong first link (a unit case had shown it,
and a wrong change of that case had hidden it); a link that lost its place in the tree at the question kept a wrong integer by inheritance (SYOG E30, S05 G04, half an hour
each); the bar was too long at a sound station (S43, 65 minutes) and too short at SYOG (to 01:47, links refused to 02:40). The bar's own end is an idea of the second reader.

**The proof of the form as built** (engine `gnss_processor_ask1227h.exe`, 925ec08ef3834d7d, of b47eb57; 14 runs of three to twenty hours of data):

| case | asked | answer | bar to | wrong held link-epochs after the question |
|---|---|---|---|---|
| S48, clock step of 1 ms on the codes at 02:00 | 02:21 | none, out 05:21 | the end | 0 (16 before it; 2,493 without any removal) |
| S48, 50 cm | 01:41 | moved, 02:17 | the answer | 0 |
| S05, 50 cm | 02:31 | moved, 03:16 | the answer | **46**, all its own (today's rule K: 1,967, at S05 and at least eleven others) |
| S48, 5 cm | 01:51 | moved, 02:44 | the answer | 0 |
| S05, 5 cm | 02:21 | moved, 03:14 | the answer | 0 (1 at the question's epoch) |
| simulator without a fault: S43 | 01:41 | not moved, 02:26 | 02:01 | 0; 395 right link-epochs fewer |
| SYOG, day 146, three systems, "by_system" | 01:10 | not moved, 01:27, and twice more | 02:50 | 0, also with the tree's links; no held link enters the tree (three without the question) |
| LCK4, day 155 | 01:50 | not moved, 02:32 | 02:50 | in; rerun G had it out for 61 minutes; 631 right link-epochs more to 03:00 |
| GUAM, day 146 | 01:40 | not moved, 02:08 | 02:20 | in; 53 more |
| MAJU, day 147 | 04:10 | not moved, 04:41, and twice more | the run's end | in; rerun G had it out from 04:20; 331 more to 05:30 |
| P154, Oregon day 311, a wrong first link | 07:40 | not moved, 08:04 | 08:20 | first GPS link opened 08:14:30 |
| P739, Oregon day 317 | 18:40 | not moved, 19:09 | 19:10 | its first link changed by itself; none opened |

- **On days 146, 147 and 155** no integer that both runs hold differs from rerun G (0 of about 680,000 compared). With the setting off, products and five tables equal
  rerun G to the byte (simulator and day 155, three hours each).
- **Lines missed:** the first forecast took the run without a fault for equal to rerun G (S43 is asked); SYOG asks twice more, not once; S05 with 50 cm answers 14 minutes
  earlier than expected; P154's bar ends one minute early; P739's first link was given 60 % on the first engine and was not opened.

**The price.** On the record's eight observed days with two systems the count asks 28 times in 48 network hours. Estimate from rerun G: 7,300 to 8,600 right link-epochs, of
about three million. The estimate is high: 395 measured where it gave 1,231 for the first form's bar at S43, and about 400 together at GUAM, LCK4 (day 146) and SGOC (day 147) where
it gave about 1,000. Not in it: links that leave the tree at a sound station and keep no integer (COCO day 155, four). Today's rule K takes out two sound stations in the same
hours, about 2,600 link-epochs while they are out.

**Limits.**
- No run has a station that moves within the two hours after "not moved".
- A station whose position the earthquake response or the stop unit has opened is not asked while the opening stands, and "not moved" does not put its position back: URUM on
  day 154 with a network stop goes out by the pull (netstop-next's joint run).
- The receiver has answered on two bands only. When GPS L5 is armed, LCK4 and the clock step are to be run once more.
- With BeiDou's integers a satellite refused at most stations holds the bar to the answer. A rule for it is on paper and passed its test on days 145 and 147
  (`gates/ruleK_1227/RULE_shared_satellite_2.md`); not built.
- Each case was run once. The whole unit suite has not run on this branch; 205 of 205 named cases pass, and `nom_n4_verify.py --whole` passes.

### 7.1 2026-12-27, evening: the second reading of the 14 runs, the products, and a satellite that hung on one station

Second reader's page: `gates/card_census_1222/SECOND_READING_station_ask.md`, eleventh note, with scripts of its own. It finds the numbers of section 7: 0 wrong after the
question but for S05's 46; no decision at a planted station after its question; 0 of 695,827 integers different on days 146, 147 and 155.

- **The network holds no fewer links there.** Over all stations, from the first question on: 665 and 128 more on days 155 and 147, 146 fewer on day 146. Together 647 link-epochs
  **more** than rerun G. The two sound stations that stay in outweigh the bars in these three windows. The other 23 questions of the observed days have not run.
- **The products** differ from rerun G by about 1 to 2 mm at the 95 % level and by 3 mm at most, but for one satellite.
- **G04 on day 146: up to 42 mm, and rerun G is the wrong one.** There G04 hangs on GUAM alone. From 00:40 to 02:40 nearly all other links to it are refused, by one common
  fraction (0.4 cycle, 0.25 at the end), and none is held before 02:30. GUAM's question at 01:40 bars it as a host; G04 moves to MAC1, the refusals stop at that epoch, and
  6 to 9 of 6 to 10 links are held from 02:00 on. (`gates/ruleK_1227/g04.py`)
- **What this shows about the record:** a satellite that stands wrong through its only host has no response of its own. It is the only case in the three windows.
- Of 13 ended bars one rests on links that had only just begun (P154 at 08:20, after its answer and after the ordered restart). A quiet window could ask for links that came as
  far as the fraction test: a follow-up.

Open: twelve receivers on the products of day 146 (the second reader runs them; no receiver has run on these products so far).

### 7.2 2026-12-27, night: the second reader's yes, and two runs with GPS L5 armed

The twelve receivers of day 146 (01:00 to 03:00) on the question's products: middle change -0.10 mm, from -2.55 (KOKB) to +0.45 mm (UTQI), no hold lost
(`gates/card_census_1222/ask_reading/FORECAST_ask12.md`). The second reader says yes to the arming of "links" in the seven files with two systems, on the condition of the two
runs below and of the unit suite on the round's branch. Not covered by it: the weighing of the price, "by_system", the files with GPS alone, a move within two hours after "not
moved", the five observed days without a run, receivers on other days.

**The two runs meet the condition.** Forecast `gates/ruleK_1227/FORECAST_l5.md` (ebb5084c6cc068db), engine `gnss_processor_askr53.exe` (this branch joined with round 53, 5c94f89),
with the zero rule, L5's 25 settings and the receivers' weight for L5:

- **LCK4, day 155, to 03:00:** asked 01:50 (p 8.05e-4 against 1e-3), "not moved" 02:32:30, barred to 02:50, in throughout.
- **The clock step at S48, to 05:30:** asked 02:21, no answer, out 05:21. Its last decision is at 02:19:30: none after the question, neither on a pair nor on L5. 16 wrong held
  link-epochs, all before the question.
- Against the same runs without L5: 0 of about 479,000 integers of the pairs different.

The answer comes at the same epoch as with two bands at LCK4. LCK4's count is close to the level: a small move in the data can leave it unasked, and it then stays in all the same.

The second reader has read both runs with scripts of its own (thirteenth note) and finds the condition met: 0 of 490,773 integers of the pairs different, free of frames. Two lines
of it: with L5, S43 is no longer asked in the clock-step run (01:41 without L5); and **on three bands only "not moved" has been answered so far, never "moved".**

### 7.3 2026-12-27, night: "moved" with GPS L5 armed

The managing session's condition for its word on the arming: since L5 goes into the reference first, a receiver with three bands has to have said "moved" once. One run, S05 planted
50 cm off from the start, simulator, to 04:15; engine and settings of 7.2; forecast frozen before (`gates/ruleK_1227/FORECAST_l5b.md`, fe303cd3b35a833c). **Condition met.**

| | forecast | read | without L5 |
|---|---|---|---|
| asked | 02:31 (02:21 to 02:41) | 02:31 | 02:31 |
| "moved" | 03:16 (02:55 to 03:45) | 03:19:30 | 03:16 |
| out | at the epoch of "moved" | 03:19:30 | 03:16 |
| offset named | 0.48 to 0.52 m | 0.49 m (E -0.490, N -0.003) | 0.50 m (E -0.500, N -0.001) |
| decisions at S05 after its question, pairs and L5 | 0 | 0 | 0 |
| wrong held link-epochs of the pairs after the question | 20 to 80, all S05's | 66 (one link, G26, to 03:04), all S05's | 46 |

- **G26 also holds L5 for the same 66 epochs.** It was decided at 00:48:30, before S05's last ordinary window ended (01:51), so the question leaves it; the sign monitor ends it at 03:04:30.
- One word of the forecast is wrong: it says the offset would be named "to the east". The receiver names 0.49 m to the west, and the run without L5
  names 0.50 m to the west for the same plant.

### 7.4 2026-12-28: eight whole days, and why rule K names a station

**The question is not ready to be armed.** Eight observed days of 24 hours with two systems on the cluster, one Linux engine of 71eeb4c, files of
1bd2694: side Q with `network.station_verdict_ask` "links", side Z without. Forecast `gates/ruleK_1227/FORECAST_day24.md` (sha256 begins
cbc3116b469e1afb) with its addendum (b1181088058a7848), both frozen before the runs. Files: `gates/hpc_1227/question24/`.

| line | forecast | result |
|---|---|---|
| questions | 80 to 220 | met: 112 |
| rule K's 19 stations asked, at most 20 minutes after rule K | all | **missed:** 16; KIT3 day 144 and GUAM day 153 not asked, SGOC day 145 an hour late |
| answered "moved" though at rest | none of the 15, in all at most 1 | **broken: 2** (COCO day 143 11:21, DJIG day 154 10:20) |
| out without an answer in three hours | 0 to 6 | met at the edge: 6 |
| station-hours out | under 15 | met: 11.6 (side Z 44.2) |
| bar, middle | 20 to 40 minutes | met: 40 |
| held link-epochs of the pairs | 0.05 to 0.5 % more | **broken:** 13,556,581 for 13,573,072, 0.12 % fewer |
| integers unlike where both hold | at most 2 links | **missed:** 22 links; not decided which side is right |
| wrong first links opened | 0 to 6 | met: 4 |
| every epoch emitted | yes | met |

**Why "moved" was wrong.** The receiver that answers has a new position at every epoch. With integers held it states 7 and 6 mm. In the 101 ten-minute
windows of all questions, at stations at rest, 8 % of its errors pass the 0.1 % level, and the mean of the squared error over the stated variance is
5.2 where 2 is due (`gates/ruleK_1227/why_moved/scatter.py`). The errors last: COCO stood 4.9 cm off, ten minutes later 1.7, then 5.8. Twenty epochs in a row are
therefore not twenty tests. A station that has moved stands still at its new place; the answer does not ask for that. Both cases lie in a
disturbance of the station's own data.

**Where the links go** (`why_moved/loss.py`, held link-epochs, Q less Z):

| place | difference |
|---|---|
| while a bar stands (97 bars, 82 station-hours) | -28,209, or 291 a bar |
| in the two hours after a bar | +12,667 |
| while side Z has the station out, and the hour after | +18,793 |
| while side Q has the station out, and the hour after | -6,111 |
| in the two hours after an outage of side Z | -1,483 |
| at all other stations and times | -12,148, or 0.01 link a station |

The price of a bar is what the desk had estimated (260 to 310). The gain is smaller than expected (`loss2.py`): in the 44.2 station-hours in which side Z
has a station out, side Q holds 29,262 link-epochs more, where a rough count had given 45,000. In 15.1 of these hours a bar stands on side Q (2.7 links a
station), in 6.2 the station is out there as well, and in the other 22.8 it holds 8.9.

**Does the bar last as long as the disturbance?** No. At the nine disturbed stations (below) the question comes 50 minutes after the beginning in the
middle (forecast 20 to 60), a bar reaches the end or beyond in 5 of 9 (forecast two of three), and the bars cover 36 % of the disturbance in the middle.
"Not moved" and one ordinary window end the bar while the air is still disturbed.

**Why did rule K name the 19 stations of side Z?** Signs and limits frozen before the reading (`gates/ruleK_1227/why19/FORECAST.md`, 8dd0a9af7996434b).
Each station alone over the whole day, with published orbits, clocks and biases, beside 19 stations that rule K did not name; and the network's own traces.

| kind | stations |
|---|---|
| moved | 0: 15 came back at the held coordinate, the other four ran on later days at the same one |
| disturbed for a while | **9**, against 1 of 19 controls: COCO 143 and 147, MBAR 143, CUSV 144, 153 and 154, SOLO 145, MAJU 147, DJIG 154 |
| one wrong first link | by the frozen limit 2 (KIT3 144, FFMJ 145), but the sign comes by chance in 34 % of comparable windows (13 of 38), so they are not counted |
| standing error | 0 |
| nothing shown | 8 by the frozen limits, 10 with the two above |

MBAR and SOLO are the ionosphere (its rate 14 and 6 times the station's middle, late evening and midnight there). At the other seven the ionosphere was quiet;
six of them lie between 12:40 and 17:20 local time. The disturbances last 100 to 320 minutes. So rule K was right to suspect the data in nine of 19 cases;
no station that it took out had moved.

**Correction to section 5.** LCK4's low links do not lean to one side over a whole day: 28 of 52 link-hours. The 33 of 36 came from the first six hours of
eight days, in which the same satellites pass at the same places. A standing error of the station is not shown. What section 5 says of its height stands.

**Before a next form is built:** the answer "moved" needs a test that knows how long the receiver's errors last, and the bar needs an end tied to the
disturbance itself. Nothing is proposed as a build here.

### 7.5 2026-12-28, later in the night: the 22 links, the lost links, and the next form

**19 of the 22 links hold the same integer on both sides; 3 differ.** The rules were frozen before the reading (`gates/ruleK_1227/links22/FORECAST.md`,
dfdf083016aa7972, and `FORECAST_windup.md`, cbe10fa09bc07a59).

| links | finding |
|---|---|
| 18 | **the same phase, counted from another start.** The phase wind-up is added up along an arc and starts again between -0.5 and 0.5 cycle when a station comes back. The two sides began at different times and stand exactly one turn apart (a whole number to 0.0001 cycle at every value); the integer takes the turn up on both bands, always with the opposite sign |
| 1 (CUSV G32, day 154) | the same as well: its own wind-up is equal, but the two links it was compared with (G18, G23) carry the turn |
| 2 (FFMJ G21 17:32 to 18:05, G05 18:38 to 19:11, day 145) | **wrong with the question,** one narrow-lane cycle for 34 minutes each. Residual 13 and 15 mm, released by the monitor of the phase, then the integer of side Z. The count of contradicted holds names the same two |
| 1 (KIT3 E09, day 146) | (-3, -4), a real difference. Undecided by the frozen rule, since the phase releases both holds, at 12:05 and 12:09. The free wide lane settles at 50.0 on both sides, the value of side Q; side Z had taken 49 while it still stood at 49.2 |

So the line "at most 2 links" of the forecast is missed by one link, not by twenty. **A trap for every comparison of integers "free of frames":** where a
station was out on one side only, a whole turn of the wind-up is counted as another integer. The two columns of `network_windup_arcs.csv` tell the two
apart (`links22/windup.py`).

**The lost links: probably the question's doing.** The size of chance was measured on two other changes over the same days, by a measure frozen before
(`why_moved/FORECAST_chance.md`, f0398b32679b137e): held links of the stations that neither side took out.

| change | mean of eight days | scatter from day to day |
|---|---|---|
| the question | -0.18 % (t = -3.74, past the 1 % level) | 0.13 % |
| wet delay key, old form | +0.04 % | 0.06 % |
| tree of highest links | +0.35 % | 0.32 % |

The two comparisons fall on opposite sides of the frozen limits (0.17 and 0.25 %), and the rule did not say what holds then; its note on the weak point gives the quieter
one more weight. Until the first question of a day the two sides hold the same number of links. While only a bar stands, the stations that nobody asked and nobody took out hold 0.86 % less
on the satellites that the barred station tracks (7 of 8 days, t = -3.04) and 0.16 % less on the others; the difference between the two groups is not certain
from day to day. With nothing going on they hold 0.22 % less, without an explanation. Where a disturbed station only stays in, no loss is seen (+0.15 %). They
decide as often as before (34,649 for 34,662) and are released no more often, so they decide later, by 18 seconds a hold in the mean.

**Contradicted holds, all of them:** 702 of 42,248 with the question, 736 of 42,162 without; by day not a certain difference.

**The proof of the return was right every time:** 23 of 23 returns on the two sides at the held place, at most 1.7 cm off, none adopted elsewhere. The six stations without an
answer in three hours were proven in 60 to 98 minutes once they were out, the two false "moved" in 70 and 150.

**The next form, on paper** (`gates/ruleK_1227/NEXT_FORM.md`): that proof runs while the station stays in under the bar, and no station goes out by the receiver
with a new position at every epoch or for want of an answer. Not built.

## 8. 2026-12-28: a station that has just come back needs no wait before new integers

The managing session's question, answered on the kept runs of section 7.4 (today's network) and on the eight whole days with BeiDou
(`gates/full_network_1227/beidou/hpc_full`). Page and frozen forecast: `gates/ruleK_1227/returned/PAGE.md`. No run, no code. Second reader asked: regional-loss.

| decisions wrong from the start | today's network, 15 returns | with BeiDou, 17 returns |
|---|---|---|
| first two hours after a return | 3 of 282 = 1.1 % | 2 of 496 = 0.4 % |
| same stations before they went out | 24 of 900 = 2.7 % | 23 of 1,661 = 1.4 % |

The columns use two rules for "wrong" and are read down. The frozen line for building the wait was three times the share at other times; it is 0.4 and 0.3 times. A wait of two hours
would leave 265 link-hours unheld (0.23 %) and put off 3 wrong decisions. The best possible test, one that knows the wet delay of the station processed alone, prevents none of them in
today's network and the three of SOLO00SLB (day 145) with BeiDou, for 82 and 41 link-hours. **Not built.**

Seen on the side, not frozen beforehand: 23 of the 32 wrong decisions at the 19 removed stations fall 30 to 120 minutes before rule K takes the station out (20 % of the decisions of that
time are wrong). An earlier question would reach them, a later wait does not.

**Second reading (regional-loss, the same day, `signals/reader_regional/returned/READING.md`): the conclusion holds, two sentences do not.** Rule K takes a station out at its worst, so its last hours are no fair
measure. Against its calm hours (more than two or three hours before a removal: 0.9 and 0.42 % wrong) a station decides as well after its return, not better. At SOLO00SLB two more decisions were wrong
(C23 at 17:14, C07 at 18:02), five after that one return. "Not on this evidence" is the wording that one return of 32 allows.

**Handing the wet delay over instead** (`gates/ruleK_1227/returned/HANDOVER.md`, forecast 84f3e478883cab94, twelve short starts of the proving receiver). The network starts a returned station's wet delay from nothing;
the receiver that proved it has it to 3.7 mm in the middle, under 10 mm at 10 of 12, and 0.6 mm at SOLO00SLB with BeiDou where the network is 38 mm off after 20 minutes. The network's error is 5.7 times as large after
10 minutes and 1.9 times after 30, where the frozen bar asked for twice. Missed by a hair: not proposed now, kept for a second return like that one.

**The wet delay as a cause of wrong decisions near the equator: not shown.** regional-loss's fair test on 14 station-days nobody had chosen for their trouble (`FORECAST_fair.md` 01306f40832231db), read a second time with a
reader of its own (`gates/ruleK_1227/wet/fair_read.py`): 8 of 18 wrong decisions with 20 mm or more along the line of sight against 22 % of the good holds, 2.0 times where 3 was the bar; 11 of 18 in direction where 13 was.
The stronger numbers of 28 December, 05:50 (0.6 against 4.6 %), came from station-days that rule K had picked.
