# GLT: a gross line of sight leaves the solve at the epoch that declares it

**STATUS**

- **id:** GLT
- **topic:** raim-qc
- **status:** closed
- **summary:** The gross line-of-sight screen declares a wrong code row after the solve that used it. With `network.gross_los_tested_edges` the declaring epoch is solved again without the row, a release counts tested epochs only, and a hold-off grows with every new declaration. Mends its case on the simulator and at PARK00AUS on 2026 day 146; no harm on thirteen networks and 30 receivers. Armed 2026-12-27 in the 14 reference files.
- **dates in the text:** 2026-12-18 (design, build); 2026-12-22 (the planted pair); 2026-12-26 and 12-27 (on the armed record)
- **knobs / posture:** `network.gross_los_tested_edges`, default off, ARMED since 2026-12-27 in the 14 GPS and Galileo and GPS-only reference files. Needs `network.gross_los_screen`.
- **code:** branch `qc/gross-los-tested-edges-2026-12-18`, on the integration branch since round 45; `src/core/network/qc/GrossLos.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_fr/_rap_FC2{n,e}`, `_rap_FC3{n,e}` (the planted pair), `_rap_FC{G,B}_*` (the armed record with the key); scripts and outputs `D:/GnssProcessorSupport/gates/forgotten_1222/`.
- **source:** the managing session's order of 2026-12-18 (a finding on day 146); its orders of 2026-12-22 (row C of `orders/forgotten_three_rows.md`) and 2026-12-26 (`orders/night_1226.md`, section 5).

**Outcome.** The screen finds a wrong code row by its size after the solve, so the declaring epoch goes out with the row at full weight. With the key that epoch is solved again without it. On the simulator, planted code errors of 20 to 75 m reach the satellites' clocks with 94, 7 and 6 mm at the most in place of 267, 132 and 12. At PARK00AUS on day 146 the clock step of E33 goes from -100 to +9 mm. Phase users feel nothing either way. On thirteen networks of the armed record no held integer changes, and 30 receivers move by 0.75 mm at the most. Armed 2026-12-27 (section 6). Closed 2026-12-28.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect, 2026-12-18

Desk page `D:/GnssProcessorSupport/gates/gross_row_2026-12-18/GROSS_ROW_EDGES.md`, on sixteen six-hour networks of eight 2026 days.

- **The declaring edge.** All 18 declarations kept the row at full weight in their declaring epoch: the solve comes first, the screen reads its residuals.
- **The releasing edge.** Two releases rested on an epoch with one code row, whose residual is 0 by construction under a free ionosphere. PARK00AUS to E33 on day 146 was declared four times in ten minutes.

## 2. What the key does

- **At a declaration** the within-epoch tier solves the epoch again with the code rows of the line of sight at 1,000 times their sigma, the phase kept. The products and the carried states read that solve.
- **A release** counts an epoch only when the code of two bands was there and a residual is over 1 mm. An untested epoch neither counts nor starts the count again.
- **The hold-off** doubles with every new declaration within 1,800 s of a release, up to 16 times.

## 3. The planted pair, 2026-12-22

Simulator, two systems, six hours: 28 code errors on E26 from 00:32 (up to 75 m), one on G31 at 00:37 (20 m), two on G25 at 05:16 (40 m). Forecast `gates/forgotten_1222/FORECAST_BC_FROZEN_20261222_163417.md`. Bar of the managing session: hour 6, no satellite's clock less phase bias further from the run without a plant with the key than without it by over 5 mm, and no wrong integer. **Passed:** the largest difference is 0.00 mm, no wrong integer.

What the plants do, against the run without them (`c_case.py`, the constellation's middle out):

| satellite | what a receiver's code feels: clock less code bias, largest | the same in hour 6 | what its phase feels: clock less phase bias, largest | the same in hour 6 |
|---|---|---|---|---|
| E26, without the key | -266.8 mm | -14.1 | -22.2 | +0.005 |
| E26, with it | -93.8 | -3.0 | -22.2 | 0.000 |
| G31, without | -131.5 | -2.5 | +2.0 | +0.001 |
| G31, with it | +6.9 | -0.2 | -1.2 | +0.001 |
| G25, without | -12.0 | -9.1 | +0.6 | +0.013 |
| G25, with it | -6.2 | -4.6 | +0.6 | +0.018 |

- **The bar could not see the case:** the clock and the phase bias move together, so the phase is right without the key too. The case is in the code.
- **What stays with the key:** a third to a half of the error at E26 and G25. A row under the screen's bar is not declared, and at a sigma bar the first epoch over it is not yet a declaration.

## 4. PARK00AUS to E33 on 2026 day 146, 2026-12-27

The armed record (rerun E, engine m1223r50h) and the same with the key (`park_case2.py`).

| | without the key | with it |
|---|---|---|
| declarations | 00:08:30, 00:12:00, 00:14:30, 00:17:30 | 00:08:30, 00:12:00 |
| step of E33's clock less code bias at those epochs | -20, -100, -29, -29 mm | +22, +9, -1, -3 |
| step of the station's wet delay | +52, +208, +25, +24 mm | -70, -18, -7, -3 |
| marks of E33 to 00:45 | 16 | 12 |

At the first declaration the steps are as large with the key as without it.

**Harm on that day** (forecast `FORECAST_C18_FROZEN_20261226_234500.md`): two systems and GPS alone, no integer unlike the record's (free of frames), contradicted holds 13 against 13 and 9 against 8, held share of the last four hours the same to 0.002 point, no other satellite's clock less phase bias moved by over 0.06 mm in the last hour. E07's phase bias on L1C stands one whole cycle over through the hour, which no user feels.

**State, 2026-12-27: in hand.** Eleven networks, the planted pair on the armed files and the 17 receivers of days 146 and 153 are in line. Then `ARM_READY`, or the reason why not.

## 5. The harm on the armed record, 2026-12-27

**The planted pair on today's files** (`_rap_FC3n`, `_rap_FC3e`; rerun E's simulator file, engine m1223r50h): the same bytes as on 2026-12-22, with the key and without it. The bar is met, no integer is wrong (406,603 held link-epochs right), no re-solve was refused to the earthquake response. The frozen forecast (`FORECAST_C3_FROZEN_20261227_000126.md`) asked for 0.01 mm in one line, a bar copied wrongly: missed (G25 0.018 mm), corrected before the second run.

**Thirteen networks of rerun E with the key and nothing else** (`FORECAST_C18_FROZEN_20261226_234500.md`; readers `c18.sh`, `sum_c18.py`):

| read | forecast | measured |
|---|---|---|
| the simulator and day 155, no declaration | the same bytes | the same bytes |
| eleven networks with one: held integers unlike the control's, free of frames | 0, at most 40 link-epochs | 0 of 3,463,720 |
| held share, last four hours | within 0.05 point | 0.03 lower on day 143 with two systems, within 0.002 on the other ten |
| holds the phase contradicts | within 2 in all | 131 against 132 |
| satellites that are not named, clock less phase bias, last hour | middle under 0.2 mm, none over 2 | middle at most 0.014, largest 0.42 (G05, day 143) |
| the named satellites, the same | none over 5 mm | largest 0.03 |
| 30 receivers of days 146 and 153, two systems | middle within 0.1 mm, none worse by over 5 | middle 0.00, worst +0.75 (WUH2, day 146); no lasting hold lost or won |

**State, 2026-12-27: proven: mends its case, no harm measured: ready to be armed** (`gates/forgotten_1222/ARM_READY.md`).

## 6. Armed 2026-12-27

`network.gross_los_tested_edges` is true in golden_field_refound and golden_sim_refound and through them in the two-system day files golden_field_n143..n147_refound and in the GPS-only files golden_field_gps_refound, golden_sim_gps_refound and golden_field_gps_n143..n147_refound (14 files), by the managing session, on the author's word of 2026-12-22 that a mend is activated once it is confirmed to mend its case.

- **Verified by:** a planted pair on the simulator (largest error of a satellite's clock less its code bias 94, 7 and 6 mm in place of 267, 132 and 12; no wrong integer), PARK00AUS on 2026 day 146 (the step of E33's clock +9 mm in place of -100, of the station's wet delay -18 mm in place of +208), thirteen networks of rerun E (two without a declaration the same to the byte; eleven with one: 0 of 3,463,720 held link-epochs at another integer, 131 contradicted holds against 132) and 30 receivers of days 146 and 153 (worst +0.75 mm); gates/forgotten_1222/ARM_READY.md; together with network.amb_float_drop_jump_by_signal on day 145 with two systems 0 of 385,027 held integers differ from the run with that key alone; second reader regional-loss.
- **Known cost:** at a line of sight's first declaration the step is as large as without the key, but towards the later value (PARK00AUS, 00:08:30)
- **Known cost:** a third to a half of a planted error stays where rows under the screen's bar are not declared (E26, G25)
- **Still to do:** the rerun of the record: this key moves the rows of days 143, 145, 146 and 153 with two systems, perhaps 147, and none of the simulator; receivers were read on two of the eleven networks with a declaration.

## 7. After the second reading, 2026-12-27

Second reader regional-loss: agree (`gates/forgotten_1222/SECOND_READING_GLT_regional-loss.md`). What it corrects or adds:

- **Ten of the nineteen declarations are no wrong code.** They are wrong carried levels after a break of the phase: G06 at CUSV00THA (days 145, 146, 147 and 154, on both sets of files), E07 at GAMB00PYF (day 143), E27 at KIT300UZB (day 144). With `network.amb_float_drop_jump_by_signal` beside this key they do not occur.
- **The rows that move with both keys armed:** this key acts on days 143, 145, 146 and 153 with two systems, perhaps on day 147. Days 144 and 154 and every row with GPS alone move by the other key only.
- **The first declaration at PARK00AUS (section 4):** the step is as large as without the key, but it goes the other way, towards the later value: the wet delay falls from 707 to 637 mm with the key and rises to 758 mm without it, and stands at 175 mm an hour later.
- **Fewer marks for the user.** An ordinary declaration no longer brings a mark of its satellite, since the product of its epoch does not step (day 147: G13 and G06, one mark each without the key, none with it). Under the cold bound the marks stay.
- **Both keys together:** one run, day 145, by regional-loss; the bars of both hold.
- **The count of section 5, 0 of 3,463,720 integers different, is that of the links off the tree.** With the links of the tree counted it is 0 on all eleven networks as well.
