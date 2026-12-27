# SVD4: two removals of good stations by rule K, day 147 and the wrong first link (continuation of card SVD3)

**STATUS**

- **id:** SVD4
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md) at the 60 KB bar. Rule K takes a station out when most of its
  links are refused for their fraction. Part one: MAJU on 2026 day 147. Its phases were disturbed at the station from about
  03:20 to 05:00, in both systems and in every direction, so the removal at 04:20 was right for the data although the station
  had not moved. Part two: a station with one wrong first link looks alike to rule K; the form that tells the two apart is
  on paper and not built.
- **dates in the text:** 2026-12-27
- **knobs / posture:** none new. Rule K is `network.station_verdict_fraction`, armed.
- **code:** none changed.
- **run dirs:** `D:/GnssProcessorSupport/runs_dzw/_rap_MAJU_M0` to `_M3` (engine `gnss_processor_vf1.exe`, sha256[:16] 9bfe67d5176d5fad);
  the network's run is `D:/GnssProcessorSupport/runs_rE/_rap_GE14_n147_6`.
- **source:** the managing session's orders of the night of 2026-12-27. Gate folders `D:/GnssProcessorSupport/gates/maju_147_1227/`
  (forecast frozen before the runs) and `ruleK_first_link_1227/`.

**Outcome.** MAJU's removal on day 147 was right for the data as they were. Processed alone, with published orbits and clocks, the
station shows the same trouble: phase residuals of 14 to 19 mm on satellites over 30 degrees where 5 to 8 mm are usual, shared by
GPS and Galileo satellites that stand in the same direction. No rule is changed. The form for a wrong first link is not built: the
record holds no such case, and the armed ionosphere screen removes it in the dense network.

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
