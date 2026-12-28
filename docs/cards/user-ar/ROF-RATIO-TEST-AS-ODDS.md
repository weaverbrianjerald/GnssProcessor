# ROF: the ratio test read as odds, on the hourly starts

**STATUS**

- **id:** ROF
- **topic:** user-ar
- **status:** open
- **summary:** `estimation.ambiguity_resolution.ratio_odds_form` replaces the ratio test of the narrow-lane search by the odds of the best
  set against the second. It was built and left off on 2026-12-02 (card [GL5U](GL5U-USER-GPS-L5-THREE-CARRIER.md)). On 3,272 hourly starts
  with two systems it fixes sooner and makes eight wrong fixes. Not armed. The cause is a stated accuracy that is too small at some
  receivers.
- **knobs / posture:** `estimation.ambiguity_resolution.ratio_odds_form`, default false, armed nowhere.
- **source:** the session userside, 2026-12-28; `D:/GnssProcessorSupport/gates/userside_1221/odds/` (`FORECAST_odds.md`, `DECEMBER.md`,
  `CAUSE.md`); runs of the HPC session on the OSU cluster (`gates/week_1221/reports/hpc_03.md`, `gates/hpc_1227/results/misfit_table.txt`).

**Outcome.** Not armed (the managing session, 2026-12-28 01:30). Both halves: with two systems starts fixed within an hour rise from 97.8 to
98.8 %, 32 starts fix over 30 minutes sooner and none later; eight first fixes are wrong, five of them over 300 mm after the first hour,
where today's receivers have none. The test asks whether the best set beats the second and never whether it fits. That is right where the
stated accuracy is right, as on the simulator (0 wrong). December's decision was right for a reason nobody had measured then.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why it was off since 2026-12-02

Six starts with GPS alone: three receivers of the simulator fixed at the same epoch in both forms, and one of three observed starts (WTZZ
day 145) fixed at 118.5 minutes instead of 101. No wrong fix was seen. With two systems those three receivers no longer speak against it
(at most 4 minutes later, once 7 sooner).

## 2. The hourly starts

Eight days, 21 hours a day, three hours each, two systems. The forecast was frozen before the set was read; its line on large errors (none
over 300 mm) was missed.

| start | pairs | misfit of the best set per pair (1 is right) | second set over best | float's error over stated, mm |
|---|---|---|---|---|
| CIBG day 155 12:00 | 7 | 2.5 | 2.95 | 295 / 108 |
| CIBG day 147 11:00 | 12 | 6.6 | 1.43 | 392 / 78 |
| UTQI day 144 09:00 | 8 | 1.7 | 3.10 | 232 / 119 |
| UTQI day 146 09:00 | 8 | 3.5 | 2.02 | 349 / 114 |
| WUH2 day 147 02:00 | 7 | 2.5 | 2.62 | 311 / 104 |
| KOUG day 145 10:00 | 13 | 3.3 | 1.72 | 229 / 128 |
| TONG day 145 13:00 | 7 | 3.9 | 2.03 | 198 / 60 |
| TONG day 145 18:00 | 6 | 6.2 | 1.99 | 191 / 75 |

**With GPS alone it does harm outright:** POHN day 146 takes a wrong set at minute 57 to 61 at all five begins. **On the simulator** 0 of 1.51
million held values are wrong, in either form. **At the networks** eight of nine products are the same bytes; the setting reaches them
through the still receiver that proves a station's return.

## 3. The cause: the stated accuracy at some receivers

The misfit per pair at the first fix, mean over about 168 starts a receiver: UTQI 2.12, CIBG 1.24, WUH2 0.95, SCRZ 0.93, POHN 0.90, the
other twelve 0.24 to 0.69. It ranks the receivers like their real error over the stated one (rank correlation 0.86).

- **It is not the code noise.** Against the simulator the stated 0.3 m is too large at 15 of 17 receivers. The levels are the receiver's own
  and steady to 10 % between days.
- **What is missing is an error that lasts for tens of minutes.** It does not come again at the same hour of the next day, so it is no fixed
  offset of a satellite. Local time gives hints and no proof. Open.

## 4. What would not have been enough

Counted on the same starts, so a description and not a proof:

| at the first fix | wrong fixes still taken, of the five at global receivers | right fixes kept that only the odds take, of 355 |
|---|---|---|
| a bound on the misfit, chi-square at one in a hundred (188d74b, written and never built) | 3 | 267 |
| the odds divided by the misfit of the same epoch, beside today's ratio test (HPC's proposal) | 0 (of all eight) | 92 |

The second form was found among eight tried on the same eight cases. It needs starts nobody has read.

## 5. Next

The missing part of the stated accuracy, before any gate. A receiver setting is proven on the hourly starts, not on the record's two begins
(the managing session, 2026-12-28).
