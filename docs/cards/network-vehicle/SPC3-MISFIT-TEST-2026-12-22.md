# SPC3: a station is named only when its phases misfit beyond their stated noise (continuation of card SPC2)

**STATUS**

- **id:** SPC3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [SPC2](SPC2-EARTHQUAKE-RESPONSE-46B.md) at the 60 KB bar. RAIM's station prominence is a
  ratio, a station's effect over the spread of all stations' effects, and the spread goes to nothing where nearly every
  row fits by itself. After a stop of the network, or beside a stop of half of it, healthy stations stand far over any bar
  on it. Route A of the earthquake response and rule F of the station verdict now ask such a station whether its phases
  misfit beyond their own stated noise: chi-square with the rows' redundancy as degrees of freedom, at a level that follows
  from the accepted rate of false openings. No run of the record is asked.
- **dates in the text:** 2026-12-22 (the defect, the test, the count on quiet runs, the wind-up's part), 2026-12-22 and 12-23
  (the proof runs, section 3)
- **knobs / posture:** sections 1 to 3: `network.station_misfit_test`, default off (since 2026-12-27, section 14). Section 4, default off, refused without route D: `network.station_open_route_c_scale`. Sections 5 and 12: a guard and a key (`network.station_open_return_position`) that were taken out again before they were merged. The level comes from `network.station_open_move_false_per_day` (0.0288 a day),
  which every run now reads, with the earthquake response on or off. `network.stop_windup_walk`, on in the
  reference files, widens the test's margin after a stop.
- **code:** branch `net/misfit-test-2026-12-22` from `int/2026-12-01` at 515f052: ac23351 (the test and the loader's
  warning), 159c333 (route A), c5c34a1 (rule F). The two mends are taken together or not at all (the managing session,
  2026-12-22). Int b306dd8 merged on 2026-12-26 (wording only). Since 2026-12-27 the unit is `net/stop-unit-keyed-2026-12-27`:
  the two mends, route C's scale and card [ESU2](ESU2-NETWORK-STOP-SECOND-FORM.md)'s test after a stop that asks the
  stations (section 13).
- **run dirs:** `D:/GnssProcessorSupport/runs_gap/` (`_rap_K3_*` the proofs, `_rap_K0_*` the engine of int).
- **source:** the managing session's orders and rulings of 2026-12-22 (11:37 the form, 12:49 rule F, 12:52 one unit), and
  report 05 of the card census. Gate folder `D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/`.

**Outcome.** Open. The two mends are proven for what they change: at twelve armed stops with nothing moved route A opens
nobody and rule F names nobody, where the reference files opened 13 to 18 stations at the four stops of an hour and 13
beside a half stop. The simulated earthquake keeps its group and two simulated stations at fault go out at the same
epochs, all to the byte. One bar is missed: after the hour's stop of day 155 route C opens three stations (16 before),
and one of them goes out for 82 minutes. Route C's own form is built behind a key, off (section 4). Alone they leave an earthquake inside a stop unanswered (section 3). The answer is the test after a stop that asks the stations whether they moved (card ESU2): with it 0 wrong link-epochs in the hour after a stop with a 52 cm earthquake, where the files as armed on 2026-12-27 have 247 (section 13). The two are one unit, off, being run again on the files of 2026-12-28. The pull after a rejoin is mended without a key (sections 15 and 16). On nine quiet runs 23 of 292,310 station-epochs are
over the bar where the level states 222.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. 2026-12-22: route A counts a station only when its phases misfit beyond their stated noise (no key)

**The defect.** After a stop of the whole network the response opened 13 to 18 stations where nothing had moved (card [SPC2](SPC2-EARTHQUAKE-RESPONSE-46B.md), section 15; day 155, read since, 16). Route A reads RAIM's station prominence, which is a ratio: a station's effect over the spread of all stations' effects. Where nearly every row fits by
itself, the spread goes to nothing, and stations that fit well stand far over the bar of 10. The spread is 0.04 to 0.08 at ordinary epochs of eight observed mornings and 0.10 to 0.13 at the simulated earthquake's.

| nothing has moved | over the bar | the spread there |
|---|---|---|
| every station stops for an hour, days 146 and 154 | 17 and 12, at the return | 0.0001, 0.0004 |
| every station stops for 20 or 40 minutes, days 146 and 154 | 3 to 13, 30 s after the return | 0.0002 to 0.0007 (day 146) |
| every second station stops for an hour, days 146 and 154 | 5 and 25 of those that went on, at the return | 0.023, 0.007 |

The first two are the epoch in which the network gives up its held integers all at once. So the cause is the ratio and not the stop, and a guard by time, which card SPC2 names as to do, would not have covered the third: a stop of every second station opened 13 on day 154 (`runs_gap/_rap_K0_PT154`, the armed
file, engine m1222r50f).

**The rule.** Where the ratio alone makes a group, each of its stations is asked for two sums over its phase observation rows: the misfit, w v² with the stated weight w and the residual v, and the rows' redundancy numbers. It counts, and is opened, only when the misfit exceeds chi-square with that redundancy
as degrees of freedom, at least one. The carried values are left out, as RAIM leaves them out with `network.raim_prior_channel`, which every reference file has on. At every other epoch nobody is asked and nothing changes.

**The level has no number of its own.** Three and more of the stations read are over their tests together by chance no more often than `network.station_open_move_false_per_day` allows (0.0288 a day, the rate of the fourth route; the binomial tail). For 53 stations and an epoch of 30 s that is 7.6e-4 a station. An epoch after a
gap has the gap's share, as in the fourth route, so its bar is lower.

| degrees of freedom | 1 | 2 | 3 | 5 | 10 | 30 |
|---|---|---|---|---|---|---|
| misfit needed, an epoch of 30 s | 11.3 | 14.4 | 16.8 | 21.1 | 30.3 | 60.7 |
| the first epoch after an hour's stop | 8.3 | 11.1 | 13.4 | 17.3 | 25.9 | 54.6 |

The misfit is a sum of squares whose variances add up to the redundancy, none of them over 1. That chi-square with the redundancy rounded up bounds its tail was checked with Imhof's integral for redundancies of 0.05 to 10 shared over the rows in four ways: the stated chance is reached and not exceeded.

**What the recorded residuals say.** A station's own redundancy is not in the traces, so both ends were read, one degree of freedom and all rows. The network's sum is there (`network_vcf.csv`): 1.5 to 2.0 a station on average at the return from an hour's stop, 10 beside a stop of every second station, 20 at ordinary epochs.

| | stations over the ratio's bar | misfit | over the test at one degree, at all rows |
|---|---|---|---|
| back after an hour, days 154 and 146 | 12, 17 | up to 1.7, 1.6 | 0, 0 |
| 30 s after 20 and 40 minutes | 3 to 13 | up to 1.0 | 0, 0 |
| beside a stop of every second station, days 146 and 154 | 5, 25 | up to 2.6, 12 | 0 and 1, 0 |
| the simulated earthquake, 02:00:00 | 3 | 65, 112, 155 | 3, 3 |

**Does the stated noise carry the bar?** Counted on every epoch after the first hour of nine quiet runs, eight observed mornings and the simulator, 292,310 station-epochs (`out_quiet_count.txt`):

| redundancy taken | 1 | 5 | 10 | 20 | 30 |
|---|---|---|---|---|---|
| the bar | 11.3 | 21.1 | 30.3 | 46.2 | 60.7 |
| station-epochs over it; the level states 222 for any of these columns | 849 | 206 | 83 | 23 | 12 |

- A station's redundancy on these runs is about 20 (19.4 to 20.6 in the median). There 23 pass where 222 are stated, and no epoch has three stations over the bar. Even at one degree of freedom only three epochs have three, all on day 155.
- The noise is stated too large: the network's phase misfit is 0.15 to 0.17 of its redundancy in the median and 0.25 at the most (`out_redundancy.txt`). So the test passes chance less often than it states, and it is blunter toward a small move than its level suggests.
- The far tail is heavier than chi-square all the same: 12 pass the bar at thirty, and single stations reach 60 to 102 (KIT3, SGOC, CHUR and REYK among them).

**An older rule is set aside by this count.** Card [PRIOR-RESIDUAL-CENSUS](../../record/cards/raim-qc/PRIOR-RESIDUAL-CENSUS.md) holds that a critical value is empirical, never tabular, because the tails of this data are not Gaussian, and card [IOS](../user-ar/IOS-NETWORK-IONOSPHERE-SAME-EPOCH-SIGMA.md) found a chi-square test that tripped 1.8 times as often as stated. Here the named distribution at a stated level comes first, by
the author's rule on thresholds (relayed by the managing session, 2026-12-22), and the count is its check. The count is repeated on the quiet mornings of the proof.

**The wind-up carried through the stop widens the test's margin** (`network.stop_windup_walk`, armed in the reference files on 2026-12-22; how far, section 3). A gap of more than 300 s breaks the accumulated wind-up off, and whole cycles are missing from the phases afterwards. Four pairs of runs that differ by that key alone, an hour's stop, read at the return (`out_walk_need.txt`; found by the card census, report 05):

| day | 146 | 147 | 154 | 155 |
|---|---|---|---|---|
| largest misfit without the walk, with it | 23.3, 1.3 | 15.6, 2.9 | 19.2, 1.7 | 10.8, 3.2 |
| stations over the ratio's bar and over the test at one degree, without and with | 2, 0 | 3, 0 | 1, 0 | 2, 0 |

At the redundancy the rows have there, fewer may stand. The loader now warns where the response or the station verdict is armed without the walk.

**No blind minutes.** A guard by time (600 s after a gap) was tried first and is not part of this change. The author spoke against a test that is off for a time without a fallback (card [PSF](../slip/PSF-POSTFIT-SLIP-FLAG.md), the rulings of 2026-12-01). The question is asked at every epoch that has a group, the first after a gap included.

**No key.** A mend goes in without one where every run of the record stays identical (the author, 2026-12-22, relayed by the managing session). No run of the record holds a stop, and route A had no group in the nine quiet runs of list B, so nobody is asked there. The log changes: the response's start-up
sentence and one line at the run's end (epochs at which stations were asked, stations left out, epochs left without a group). An epoch at which they are asked is the event `pos_open_misfit`: every station asked with its misfit, its redundancy and the bar it had to exceed.

**Unit cases.** `test_network_station_misfit.cpp`: the level of one station against the binomial tail, the bar by redundancy, the misfit and the redundancy of a station on a small solve, the accepted rate with the response off, the loader's warning. `test_station_open_misfit.cpp`: day 154's return with and without the question, the earthquake with every
row counted as a full degree of freedom, a station that fits beside a group that stands, nobody asked without a group or in the stations' first minutes, a station beside two that the fourth route opened.

**What this rule does not answer.** Route C reads the congruence screen, whose stated errors are short at the first sweep after a stop: the same question
is open there and this rule does not answer it.

Files, all in `D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/`: `FORECAST_misfit.md`, `out_chi_group.txt`, `out_spread.txt`, `out_effect.txt`, `out_gap_level.txt`, `out_bound.txt`, `out_redundancy.txt`, `out_quiet_count.txt`, `out_walk_need.txt`.

## 2. 2026-12-22: rule F of the station verdict asks the same question (no key)

**The defect.** Rule F makes a station suspect when RAIM's prominence is over 40, and the congruence screen then takes it out (card [SVD](../raim-qc/SVD-STATION-VERDICT.md)). It reads the ratio of section 1. Beside a stop of every second station (2026 day 154, 02:00 to 03:00, the response off, `runs_gap/_rap_PT154`) four stations that had
gone on and had not moved stood over 40 at the return. GUAM and SGOC went out at that epoch and PARK 15 minutes later, on the screen's statistic of 4.9, 18.4 and 6.3 over its bar of 4. They came back after 58, 81 and 73 minutes, each at its held coordinate.

With the response as armed today nobody is suspect there: route A opens 13 stations and the epoch is solved again (`_rap_K0_PT154`). With section 1 alone the first solve would stand and the three would go out (reasoned from `_rap_PT154`; no run of it exists). So the two mends belong together, and the managing session ruled that they are taken together or not at all. After a stop of every station the question does not arise, since the verdict starts anew there.

**The rule.** A station over the bar that the rule reads is asked for its misfit as in section 1, at the level of one station alone: the epoch's share of the accepted rate, shared over the stations read. For 53 stations and 30 s that is 1.9e-7, a bar of 27.1 at one degree of freedom. A station that fits is not named. Nobody else is asked.

| | misfit | needed at one degree | at all rows |
|---|---|---|---|
| right: S48 and S13 of the simulator (cases E7 and E8), the epoch they were named | 425, 439 | 27 | 74, 87 |
| right: the later epochs at which they stood over 40 | 193 and more | 27 | 70 to 87 |
| wrong: GUAM, HKSL, PARK, SGOC, day 154, 03:00:00 | 4.0, 2.1, 3.0, 12 | 27 | 97, 70, 84, 93 |

**What the test is not.** At the level of one station alone the misfit is no safeguard by itself: on the nine quiet runs of section 1 four of 292,310 station-epochs pass it at a redundancy of 20 where 0.05 are stated (KIT3, SGOC and CHUR twice, 77 to 102; `out_quiet_count_single.txt`). RAIM's ratio stood at 6.5 to 10.5 there, far under 40, and no station-epoch passed both bars. So the test takes namings of the ratio away and adds none.

**No key.** Rule F names nobody in the 18 networks of the record (`runs_rA`, GE10 and BA10), so none of them changes. The log changes: the verdict's start-up sentence and one line at the run's end. A station that fits at a prominence over the bar is the event `sta_fits`. The level comes from
`network.station_open_move_false_per_day`, which every run now reads: 0.0288 a day where the file does not set it, also in a file that arms the verdict without the response. The start-up sentence gives the key and the value.

**Unit cases** (`test_network_station_verdict_misfit.cpp`): a station that fits at a prominence of 58 is not named, one that misfits is, nobody is asked whom the rule does not read, whom the rule reads.

Files in `D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/`: `out_rule_f.txt`, `out_rule_f_series.txt`, `out_quiet_count_single.txt`, `FORECAST_rulef.md`.

## 3. 2026-12-22 and 12-23: the proof

Engine `gnss_processor_misfit.exe` (sha256[:16] 5d23cf323127897b, from c5c34a1), 23 runs and two controls on the engine of int, all exit 0. Forecasts frozen before each set: `FORECAST_misfit.md`, `FORECAST_rulef.md`, `FORECAST_more.md`; readings `out/proof_*.txt`, all in `D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/`. "Equal" means products, ring-fix, ambiguity, position, user and RAIM traces to the byte, and the events without the response's own rows.

| runs (`runs_gap/_rap_`) | opened, with today's files | with both mends | against the same stop without the response |
|---|---|---|---|
| K3_AB146, _AB147, _AB154: every station stops for an hour | 18, 16, 13 | 0, 0, 0 | equal |
| **K3_AB155**, the same on day 155 | 16 | **3, by route C** | not equal |
| K3_SH146, _SH146_down, _SH154_up, _SH154_down: five stops of 2 to 40 minutes each | not run | 0 | equal |
| K3_PT146, _PT147, _PT154, _PT155: every second station stops for an hour | 13 on day 154, the others not run | 0 | equal |

- **Rule F beside the half stops:** 4, 12 and 26 station-epochs over its bar on days 154, 155 and 147, all found to fit; nobody suspect, nobody out by it. Before, GUAM, SGOC and PARK went out on day 154.
- **The earthquake:** without the fourth route three of three stand (155, 112 and 65 against 30.7, 23.4 and 27.1) and 18 stations are opened as before; with it nobody is asked and 19 are opened as before. Both equal the runs on record.
- **Stations at fault** (E7, E8 on the armed simulator file): suspect at 02:03:00 and out at 02:06:00, as on the engine of int, every output equal.
- **Quiet mornings 147 and 154:** equal to the runs on record, nobody asked; the count of section 1 comes out the same.

**The missed bar.** The managing session's bar was that the four stops of an hour open no station. On day 155 route A opens nobody (15 asked, none stands). Route C reads the congruence screen in the same epoch and opens WROC, KIT3 and BOGT at 14.9, 12.1 and 10.4 against its bar of 10. BOGT rejoins the frame after 35 minutes and is taken out by the
pull at 04:20, for 82 minutes; with today's files nobody goes out there. The sweep's stated errors are short at that epoch: scaled by the sweep itself, in the form frozen in `gates/netstop_next_1221/FORM_route_C_scale.md`, the scale is 2.08 and the three stand at 7.1, 5.8 and 5.0. That form is route C's own mend. Route C opened somebody at one of the twelve stops.

**Forecasts missed beside it.** The redundancy at the return is 1.6 to 5.1 a station after an hour's stop, where under 3 was expected; no bar depends on it. Of the two controls without the wind-up walk, the short stops open nobody and name nobody (85 % was put on the opposite), and the hour's stop of day 147 has two stations over the test and no group, as forecast, but there route C opens 14
stations and ten go out by the pull. So the walk is needed at such a stop, for route C first; for the misfit test it widens the margin and no more is shown.

**On the record.** In the nine rows of two systems of rerun E (`runs_rE`, GE14) route A has no group and rule F names nobody, as in the rows before.

**2026-12-27, what the test costs, from the second reading** (netstop-next, `gates/earthquake_r46/stop_d/final/SECOND_READING_netstop-next.md`: agree, for both mends as one unit).

- **Route A.** The moved station with the least misfit in the simulated earthquake, S27 with 8.5 cm, had 64.9 against a bar of 27.1. The misfit goes with the square of the move, so by this one case a group whose stations moved by less than about 5.5 cm is no longer route A's. With the files as armed route D reads such moves; with route D off this is a gap.
- **Rule F.** A fault whose phases stay within about 2.2 times their stated noise is no longer named. The bar at one station is about 55 on an ordinary epoch. From 830 station-epochs of rerun E, a fault must be larger than today's smallest named one by a factor of 1.04 to 1.16 in the middle and 2.25 at the worst. The station is asked again at every epoch.

**2026-12-27, what the missed day costs: the pair waits for route C's guard.** Held link-epochs from the return at 03:00:00 to the end of the run at 05:59:30 (`stop_d/day155b.py`, output `out/day155b.txt`):

| day | today | both mends | mends less today | the same stop without the response |
|---|---|---|---|---|
| 146 | 201,706 | 204,135 | +2,429 | 204,135 |
| 147 | 178,545 | 186,791 | +8,246 | 186,791 |
| 154 | 187,355 | 192,836 | +5,481 | 192,836 |
| **155** | **180,008** | **178,757** | **-1,251** | 184,952 |

On day 155 the pair holds less than today's files. The loss is one station: BOGT, opened by route C at the return, goes out at 04:20:00 by the pull (offset over birth sigma 49.1 against 5), comes back at 05:43:00 after 82.5 minutes, and holds 222 link-epochs after the stop against 3,517. All other stations together hold 2,044 more. The managing session had let the pair ride only
if this day held no fewer links; so it waits. Day 155 with WROC, KIT3 and BOGT is the first test case of route C's guard: it must open none of the three and leave BOGT in.

**2026-12-27, a cost the proof had not measured: the two mends lose an earthquake inside a stop. They are not ready.** The proof had stops without an earthquake and an earthquake without a stop, never both. Simulator, 20 of 60 stations moved in the middle of an hour's stop, counted after the return (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/read_stop.txt`; engines c599b7f0c1d6f51a and 964257d5c35fbc2c):

| | moved / at rest opened | wrong held link-epochs | held |
|---|---|---|---|
| up to 50 cm, without the mends | 11 of 20 / 10 | 468 on 9 links | 201,925 |
| up to 50 cm, both mends | **0 / 0** | **11,111 on 106 links** | 212,242 |
| both mends and the test of the held integers (`network.ring_fix.network_stop_test_level` 0.001) | 0 / 0 | 7,438 on 139 links | 223,052 |
| up to 12.5 cm, without the mends | 6 of 20 / 11 | 0 | 239,610 |
| up to 12.5 cm, both mends | **0 / 0** | 184 on 2 links | 230,038 |
| both mends and the test of the held integers | 0 / 0 | 375 on 4 links | 258,675 |

At the first epoch back RAIM's ratio names 14 stations in each case, 5 and 3 of them moved. One epoch's phases hardly show the move: S430, moved by 12.3 cm, has a misfit of 12.3 where 17.6 is needed. So the test lets moved stations off with the healthy ones, and rule K takes nine of them out only three hours later.

**What shows the move there: the integers held from before the stop.** The test of the held integers names 27 arcs in the 50 cm case, at S480, S400, S560, S350 and S530, 4 to 8 of each station's 8 to 12; all five moved, by 14 to 50 cm. In the hour-long stops of 2026 days 146, 147, 154 and 155 without an earthquake, one, none, two and no station have four or more (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/named_stop.txt`). The seven stations
that moved by 4.9 to 12.3 cm are not named. In the 12.5 cm case it names six arcs, all at S480, the one station that moved by more than 5 cm: one station is no group. An idea for route A at a return, not a design: it would see a large earthquake and not a small one, and no bound for the number of arcs has been derived.

## 4. 2026-12-26: route C reads its group against the sweep's own scale (default off)

`network.station_open_route_c_scale`. The congruence screen's statistic is a variance ratio: with nothing moved and the errors as stated it is chi-square with three degrees of freedom over 3. At the first sweep after a stop of the whole network the stated errors are short, and every station's statistic is too large.

**The form,** frozen on 2026-12-22 by netstop-next on 126 recorded runs before any run in which most stations move (`D:/GnssProcessorSupport/gates/netstop_next_1221/FORM_route_C_scale.md`). The scale k starts at the lowest fifth of the sweep's statistics over the distribution's own, at least 1. The stations at the bar times k are left out, k becomes the median of the others over the distribution's median, and this is repeated until the
stations left out stay the same. A group stands when three of its members are at the bar times k. It then opens the stations at the bar, as without the key: the scale says whether there is an event, not who takes part. Route B is not scaled, since route A or D has established its event.

| groups on the 126 runs | simulated earthquake, first sweep | return after a stop | Oregon, days 316 and 318 |
|---|---|---|---|
| without the key | 38 of 38 | 3 | 2 |
| with it | 38 of 38, the third member at 11.5 or more | 0, at 4.7 at the most | 2 |

The code takes the two quantiles from the distribution, where the frozen program has them rounded to four digits. On two sweeps of real runs the scales agree within 0.001: 2.079 at the return of day 155, 1.648 at a 2.5 cm earthquake.

**Unit cases** (`test_station_open_route_c_scale.cpp`): off by default and refused without the response; 1 where the errors are as stated, 4 where they are half as large as they should be; the two sweeps; 30 of 45 stations moved leave it at 1, 45 of 54 do not; day 155's return opens nobody with the key and three stations without it; the earthquake opens the same six stations either way; nothing is
scaled without a group.

**Not shown yet.** Runs with the key on: the stops, the simulated earthquakes, and an Oregon network in which 30 of 45 stations move, with a control in which none does. If route C goes quiet there, the form is refuted and is not adjusted on that run.

**2026-12-27, the runs (engine 964257d5c35fbc2c, forecast `D:/GnssProcessorSupport/gates/earthquake_r46/route_c/FORECAST_scale.md`).**

- **The frozen test: refuted.** The claim was that route C with the scale still sees an earthquake in which most stations move. Oregon, 30 of 45 stations moved by 5 cm to 1 m, route D off: the scale rose to 434 (forecast 80 to 320), route C was quiet for 75 minutes and then opened three stations. Without the scale it opens 22 at once, 10 of them at rest. The form was not adjusted.
- **The claim since, by the managing session's ruling: with route D armed the response loses nothing by the scale.** Frozen before the runs were read. With the scale against without it, equal to the byte in all four cases (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/read_ten.txt`): Oregon as armed, 27 moved and 15 at rest opened; the simulator with up to 50 cm, 19 and 0; with up to 12.5 cm, 6 and 0, a group of route C at 11.5 times the scale; with up to 50 cm inside a stop, 0 and 0. The last case is empty: nobody is opened with any setting.
- **So the key is refused without `network.station_open_move`.** A unit case holds Oregon's sweep as the known limit.
- **Day 155's stop, with both mends:** nobody opened, 184,952 held link-epochs after the stop, equal to the byte to the stop without the response.
- **Midnights at which the daily clock file changes** (found by the session userside, card PCE, section 15): today route C opens 26 of 52 stations on each of the nights 143 to 144 and 144 to 145, none of which moved; with the scale none. In 18 kept runs over three nights in which route C has a group today, the scale leaves none (third member 1.6 to 3.6 times the scale). Links held from midnight on: 1 fewer on the first night, 721 fewer on the second (0.5 %), 493 of them LMMF, out by rule K at 01:30 with a share of 0.3093 against 0.3.
- **Beside `network.clock_anchor_step_release`:** the release leaves 25 openings on the third night, the scale none. The receivers' jump at midnight, about 23 mm, is taken down to about 13 mm by the release only.

**State:** off. The scale does what it is for. It is offered together with the two mends, and they wait for an answer to the earthquake inside a stop (section 3).

## 5. 2026-12-27: a second guard for the same case, route C waits for the sweep after the return (default off)

**The doubt about the scale.** In a small network the part of a move that all stations share goes into the satellites' clocks. Every station then reads its move less the middle of all, and those that stood still read as moved. The scale rises with the earthquake itself. The desk (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/oregon_desk.py`, forecast `FORECAST_scale.md`) gives a third member at 8.2 to 8.4 times the
scale, under the 10 it needs, when 30 of 45 Oregon stations move by 1 m to 5 cm. The run is not made yet.

**What the sweeps show.** In 19 runs in which nobody was opened, 15 with an hour's stop of the network and 4 with one of half of it, on 2026 days 146, 147, 154 and 155 (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/after_stop2.py`):

| sweep | third largest statistic past 2 cm | scale |
|---|---|---|
| at the return, 03:00 | 3.3 to 82, at the bar of 10 in 7 runs | 1.0 to 3.8 |
| 5 minutes later | 0 in all 19: two stations past 2 cm at the most | 1.0 to 1.2 |

The short errors last for one sweep.

**The guard,** `network.station_open_route_c_wait_after_stop`: at the first epoch after a stop of the network, `estimation.phase_windup_max_gap_s` or more without an epoch, route C opens nobody. The next regular sweep is read at the screen's bar as ever. No new number, and no share of the stations enters. Routes A, B and D are not touched. **Its price:** an earthquake during the stop
that only route C sees is answered five minutes later.

**A guard tried on the desk and dropped:** route A's misfit test for route C's members. At a simulated 2.5 cm earthquake five of six members have misfits of 5.5 to 17.1 and would pass it; the wrongly opened stations of day 155 have 0.4 to 4.0.

**Next.** Day 155's stop with each guard, an earthquake during a stop with each, and the Oregon run of section 4. The guard that loses is removed.

**2026-12-27, the guard loses and is taken out of the code** (fb94c45). It does nothing at a midnight, where no epoch is missing. And it would lose what it waits for: in three kept runs with an earthquake and nobody opened, the group had 8, 12 and 7 members at the first sweep and 1, 3 and none at the next (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/persist.txt`), because the network takes the wrong position into its ambiguities within minutes. The runs with an earthquake inside a stop did not decide: route C has no group there with any setting.

## 6. 2026-12-27: what sees an earthquake inside a stop (design note, nothing built)

The note: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/DESIGN_quake_inside_stop.md`, with the case table, its layout frozen before the kept runs were looked for (`TABLE_FROZEN.md`). Kept runs and two desk models; no run was made for it.

**A correction to section 3.** "One epoch's phases hardly show the move" is wrong as a general statement. At the first epoch back S480, moved by 13.0 cm, has a misfit of 49.2 against 15.7, and S560, moved by 18.6 cm, has 24.0. The group fails for other reasons:

- in the smaller earthquake the next largest moves are 5.0 and 4.7 cm;
- route A asks only the stations its ratio names, and S560 is not among them;
- the slip test compares phases across the stop at a scale of 62 mm in place of 4 and restarts the arcs of the largest movers, so S480 (52.2 cm) and S530 (18.7 cm) show nothing.

The earthquake named "2.5 cm" in section 4 and "up to 12.5 cm" in section 3 is one run: largest move 13.0 cm, the next 5.0 cm, the middle one 1.7 cm.

**What the kept runs decide**

- **Waiting is refuted.** The files as armed let all old integers go at the second epoch back. S480's misfit falls from 49.2 to 0.0 in 30 seconds, and later epochs add no more to a moved station than to one at rest.
- **The position separates, the phases do not.** 97 openings of stations at rest, 76 of them on observed days, reach 6.8 at the most in offset squared over variance (two degrees, bar 11.3); three stations moved by 13 and 14 cm have 15.6 to 51.6, and those moved by 7.8 cm and less stay under the bar.
- **In the stated noise the congruence screen is quiet at a return.** 727 station readings at 14 returns with nothing moved: 2 over 13.4 where 2.8 are stated, never two at one return. The noise factor it learns at ordinary epochs (0.34 to 0.38) is what made route C open three stations on day 155. Taking the noise from the same epoch's stations instead fails: three and more healthy stations over the bar at 5 of the 8 returns after an hour.

**The recommended form:** a displaced station as a second kind of alternative in the test of the held integers after a stop (`network.ring_fix.network_stop_test_level`, card [ESU2](ESU2-NETWORK-STOP-SECOND-FORM.md)), chi-square with three degrees, at the epoch's share of `network.station_open_move_false_per_day` over the stations. On the desk it names every station moved by 8.5 cm and more in the 52 cm earthquake and none at rest; in Oregon, with 30 of 45 stations moved by up to 50 cm, 22 and none. It does not see
moves under about 8 cm across an hour's stop.

**State:** designed, not built. The managing session has read the note and allowed four measuring runs without a build (the screen read at the first epoch back; forecast `FORECAST_step0.md` beside the note). **Next:** those runs are read, and the owner of the test of the held integers says whether the addition fits its form. No code before both.

## 7. 2026-12-27: the case table, empty cells included

Stop by size of the earthquake by bed, four settings each. T: the files as armed. M: the two mends. S: M and route C's scale. H: M and the test of the held integers after a stop. An entry: moved stations opened / stations at rest opened; wrong held link-epochs; held link-epochs, from the event or the return to the end of the run. The layout was frozen before the kept runs were
looked for (`D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/TABLE_FROZEN.md`); the entries are in `cells.txt` there. A run belongs to a size when its largest move is within a factor of 1.5 of it.

**The global simulator, 60 stations, 20 of them moved**

| stop of an hour | largest move | T | M | S | H |
|---|---|---|---|---|---|
| none | none | 0/0; 0; 350,232 | same bytes: nobody is asked | same bytes | same bytes |
| none | 2.5 cm | not run | not run | not run | not run |
| none | 13 cm | same as M: nobody is asked | 6/0; 0; 349,690 | equal to M | reasoned: no stop, so it does nothing |
| none | 52 cm | 19/0; 0; 350,226 | the same | equal to M | reasoned, as above |
| every second station | none | not run | not run | not run | not run |
| every second station | 2.5 cm | not run | not run | not run | not run |
| every second station | 13 cm | not run | not run | not run | not run |
| every second station | 52 cm | not run | not run | not run | not run |
| every station | none | 0/0; 0; 248,204 | reasoned: no group, nobody is asked | reasoned | not run with the response on |
| every station | 2.5 cm | not run | not run | not run | not run |
| every station | 13 cm (route D off) | 6/11; 0; 239,610 | 0/0; 184 on 2 links; 230,038 | equal to M | 0/0; 375 on 4; 258,675 |
| every station | 52 cm | 11/10; 468 on 9; 201,925 | 0/0; 11,111 on 106; 212,242 | equal to M | 0/0; 7,438 on 139; 223,052 |

**Oregon, 45 stations**

| stop of an hour | largest move | T | M | S | H |
|---|---|---|---|---|---|
| none | none | not read | not read | 0/0; no truth; 138,417 (three hours) | not read |
| none | 2.5 cm | not run | not run | not run | not run |
| none | 12.5 cm | not run | not run | not run | not run |
| none | 50 cm | not run | not run | not run | not run |
| every second station | none | not run | not run | not run | not run |
| every second station | 2.5 cm | not run | not run | not run | not run |
| every second station | 12.5 cm | not run | not run | not run | not run |
| every second station | 50 cm | not run | not run | not run | not run |
| every station | none | not run | not run | not run | not run |
| every station | 2.5 cm | not run | not run | not run | not run |
| every station | 12.5 cm | not run | not run | not run | not run |
| every station | 50 cm | not run | not run | not run | not run |

**17 of the 24 cells have never been run:** 6 on the simulator, 11 in Oregon. In the row of 13 cm after a stop of every station route D is off. That should not matter, since route D read nothing as a move across the stop at 52 cm, where it was on: reasoned, not run.

**Beside the table**

| case | T | M | S | H |
|---|---|---|---|---|
| Oregon, no stop, 30 moved by up to 103 cm | not run | 27/15 | equal to M | not run |
| Oregon, every station stopped for 20 minutes, nothing moved (day 317, runs of the session vrs-rover) | 0/18 | 0/0 | not run | 0/0 on an engine without the mends |
| observed days 146, 147, 154, 155 of 2026, every station stopped for an hour, nothing moved | 0/18, 0/16, 0/13, 0/16 | 0/0, 0/0, 0/0, 0/3 | day 155: 0/0 | not run with the response on |

## 8. 2026-12-27: the two mends at a second kind of stop, Oregon for 20 minutes

Runs and reading of the session vrs-rover (card [LIS](LIS-LINK-IONOSPHERE-SCREEN.md), section 14, on its branch `docs/lis-stop-2026-12-27`, 44c858d). Oregon, 45 stations, 2026 day 317, all silent from 17:00:00 to 17:19:30, nothing moved, 24 hours, without and with the link ionosphere screen. Both mends: `D:/GnssProcessorSupport/runs_lis/_rap_LN3_w{0,1}_n317_24` (964257d5c35fbc2c); control `_rap_LN4_w{0,1}_n317_24` (c599b7f0c1d6f51a).

| | control | both mends |
|---|---|---|
| stations opened, without and with the screen | 18, 19 | **0, 0** |
| stations taken out | LCS2 and BRNT; PKDL | none; none |
| links held from 17:20 to 18:20 | 40.3 %, 27.6 % | 48.8 %, 49.7 % |

The openings of the control come 14.5 to 15.5 minutes after the return, when the first new links are fixed together, so a guard by time of 600 s would not catch them. At 17:34:30 RAIM's ratio names 14 and 13 stations and none stands: the largest misfit is GTPS with 4.3 and 4.6 where 26.3 and 28.0 are needed. At 17:40:30 it names 5 and 4, again none. The products equal the control's to the byte up to 17:34:30.

The openings, the stations taken out and the misfits were counted in the runs by both sessions; the held shares and the equal bytes are vrs-rover's, read once.

**What it does not show:** no station moved in these runs, so they say nothing about the earthquake inside a stop (section 3). All ring-fixed links are still given up at the second epoch back; the mends do not touch that.

## 9. 2026-12-27: the reading of the test's owner, a correction of the table, and two rules

The session netstop-next, owner of the test of the held integers, has read the note (`D:/GnssProcessorSupport/gates/forgotten_1222/form_d/REPLY_form_d.md`): a displaced station fits the test as a second kind of alternative, with no further solve of the epoch, and the test should not be armed without an answer to an earthquake.

**Correction to section 7.** In the rows with an earthquake inside a stop, column T is not the files as armed today. Four settings armed since the evening of 2026-12-22 are missing: `estimation.cycle_slip.lli_one_band_reset`, `network.ring_fix.link_iono_screen`, `network.station_verdict_retry` and its time. The run without a stop at 52 cm of section 7 (350,226 held) lacks them too; a run with them (`runs_rj/_rap_RJ_ref_sim_9`) opens 19 of 20 as well. The runs of columns M, S and H lack them in every row with an earthquake. In column T the rows
without an earthquake have them. Column H holds the test with the two mends; beside the response as armed it has not been run. Six runs of netstop-next (`runs_fr/_rap_FQ_*`) fill both.

**A case the note left out: a receiver that restarts in the stop.** Three free numbers explain slipped arcs as well as a move, so the station is named as moved and its wrong integers stay. Two rules answer it, both on the desk only (`D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/break_rule.py`):

1. netstop-next's: a station named as moved keeps its old integers only if none of its own arcs is named beside it. It breaks at a station with four arcs or fewer, where nothing is left over: 3.9 of 3.9 wrong arcs kept. With GPS alone 8 of 60 stations are like that, with two systems none.
2. In addition, with no new number: the station gives up each arc whose slip of one cycle on both bands would be found with a chance under 0.8, reckoned with its displacement unknown. No wrong arc is left there. Where stations really moved it gives up 32 of 643 right arcs at 52 cm, against 23 with the test as it is.

**The limit no rule removes:** where more than half of a regional network moves as one block, the stations at rest are named and those that moved are held. On the desk Oregon turns over between 20 and 25 of 45 stations. The satellites' clocks take the common part, and nothing inside the network tells the two cases apart.

**State:** designed, not built. **Next:** the four measuring runs are read by both sessions; no code before that.

## 10. 2026-12-27: the four measuring runs, the desk stands

Engine m1227r51 (b50ee597a135b7da), no build, `D:/GnssProcessorSupport/runs_rc/_rap_RC_R0_{none,q025,q130,q522}`: an hour's stop of the simulator, 20 of 60 stations moved in it, the largest move 0, 2.5, 13 and 52 cm, the response off, the congruence screen read at the first epoch back. The statistic is taken in the stated noise, chi-square with three degrees. Forecast frozen before: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/FORECAST_step0.md` (5b38bdc14cc5f990); output `step0.txt` there.

| run | moved, over 13.6 | of them over 24.4 | at rest, largest |
|---|---|---|---|
| 52 cm | **6:** S350 49.3, S560 36.0, S510 24.5, S580 21.6, S400 17.0, S430 16.5 | S350, S560, S510 | 9.1 |
| 13 cm | 2: S480 87.3, S400 21.1 | S480 | 5.0 |
| 2.5 cm | none, largest 6.2 | none | 3.7 |
| none | | | 3.7 |

The forecast's conditions for refuting the design are not met: S350, S560 and S480 (13 cm) stand over 13.6, and no station at rest does in any run. The engine gives about 0.7 of the desk's statistic. S480 (52.2 cm) and S530 (18.7 cm) show nothing, since the slip test across the stop took their arcs; the recommended form keeps them.

**Missed:** S400 at 21.1 in the 13 cm run (7 to 14 written), the largest value at rest 9.1 (under 9 written), up to 3.95 between the run of 2.5 cm and the one without an earthquake (under 3 written). The runs went six hours, not to 03:16 as the forecast says; the reading does not depend on it. The arms lack the four settings named in section 9.

**On section 9, second rule:** where nothing of an arc's information is left, the stage gives no power and keeps the link. At a station named as moved "no power" has to count as unproven (netstop-next, checked in `RingFixStopTest.cpp`).

**The branch:** int 278a76e (round 51) merged; 134 of 134 unit cases on 4647096 (engine misfit52, 594d527c2fe77285), the case of route C's scale without route D among them.

**State:** designed, measured without a build, not built. **Next:** the managing session and netstop-next read the four runs. Open between two forms: the position test at the return in route A alone, which needs no test of the held integers and misses the largest moves, or the displaced station in that test.

## 11. 2026-12-27: two readings of the four runs looked at again

The session netstop-next has counted the four runs of section 10 with a program of its own and gets the same numbers. Files here: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/s400.txt`, `six_read.txt`.

- **S400's change of 3.95 is one link, not its move of 1.0 cm.** The slip test across the stop dropped its link to G23 in the 2.5 cm run (356 held links without the earthquake, 354 with it; the other one is S480's to E31). Its up is then known to 26 cm in place of 13. At the 58 stations that keep their links nothing changes by more than 0.80, at those at rest by 0.33.
- **What the 2.5 cm case can show does not change:** that nobody is opened, and no more. A move of 2.5 cm lies far under what one epoch can find (about 6 cm as one of three).
- **It does say how rough the value is:** one link more or less moves it by up to 4. The largest value at rest, 9.1 at S550 in the 52 cm run, is 4.5 under the group's bar.

**The test says who moved, not by how much.** The offset read before anybody is opened, less the one read there without an earthquake, along the true horizontal move:

| | S480 (13 cm) | S560 | S350 | S430 | S580 | S510 | S400 (52 cm) |
|---|---|---|---|---|---|---|---|
| moved, cm | 12.5 | 17.8 | 13.8 | 12.3 | 6.5 | 7.5 | 19.2 |
| read, cm | 12.7 | 15.4 | 7.9 | 5.5 | 5.1 | 0.9 | 3.0 |

With one station moved the offset is right; with twenty it is not, since the neighbours pull. S400 also reads 116 cm up where it moved 6 down. It stands over the bar for a disturbance that is only partly its own move. So whether the opened stations settle at the right place shows only in a run with the base form, and the bar on wrong links is the one that decides.

**State:** as in section 10. The build order of the position test in route A is written and waits for the managing session (`ORDER_base_form.md` there): one key, default off, directions known worse than 0.20 m left out, and no more than the 468 wrong link-epochs of the files as armed at 52 cm as its first bar.

## 12. 2026-12-27: the position test at a return is built, default off, not run

`network.station_open_return_position` (the name is open), on the managing session's word. Commits 9aea545 and fa422dd on int 5479a8b, `network/qc/StationOpenReturn.hpp`. The build order with its reasons: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/ORDER_base_form.md`.

**What it does.** At the first epoch after a stop route A asks every held station for its position, in place of RAIM's ratio and the misfit. The statistic is the congruence screen's offset on the epoch's solve, in the stated noise, over the directions in which the position is known within the opened sigma (0.20 m). Half of the epoch's share of the accepted rate goes to a group of three, half to a station alone. After an hour, for 60 stations and three
directions, the bars are 14.2 and 25.9.

**Why 0.20 m.** On 13 kept returns with nothing moved (`weak_dirs.txt` there) the smallest p over all directions is 3.2e-5 at HKSL00HKG on day 154, against 2.3e-5 for a station alone, in a direction known to 0.6 m. A limit of one metre leaves it at 3.5e-5. At 0.20 m that station is not asked and the smallest is 1.2e-2. No moved station of the four measuring runs is lost by it.

**The second reading** (netstop-next, `SECOND_READING_base_form_netstop-next.md` there) agrees with the statistic, its degrees of freedom, both bars, the guards and the opening. Its points and what became of them:

| point | answer |
|---|---|
| it stood down for the test of the held integers, which asks no station: with both keys on nobody asks | the loader refuses the two together until that test asks about stations |
| a group is lost when the epoch's re-solves are spent, and no later epoch can open it | the opening has a re-solve beyond the budget; a failed one is the event `group_left` |
| route D asks at the same epoch with a share of its own | named: a false opening there is up to twice as likely as the epoch's part says |
| a station that is not back at the first epoch is never asked | named and counted; no answer yet |

**Checked:** 162 of 162 unit cases (engine misfit54, fa925d720ea5cdc8), 13 of them new; two of them found a mistake in the first version, which took a network without shared states for a failed solve.

**State:** built, off, no run. **Next:** 17 runs, three of them read from netstop-next, and the record's nine arming rows, when the drive has room. The forecast is frozen (`FORECAST_base_form.md` there): the first bar, no more than the 468 wrong link-epochs of the files as armed at 52 cm, is expected to be missed with two chances in three, and form d inside the test of the held integers is then the way.

## 13. 2026-12-27: the position test's runs, and why it is taken out again

Engine misfit54 (fa925d720ea5cdc8, the unit of section 12) against today's files on m1227r51 (b50ee597a135b7da), runs `D:/GnssProcessorSupport/runs_bf/_rap_BF_*` and `runs_fr/_rap_FQ_*_c`. Forecasts frozen before the runs and the readings: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/` (`FORECAST_*.md`, `read_first.txt`). netstop-next counted the same numbers apart.

**The simulator,** an hour's stop from 02:00, 20 of 60 stations moved in it, read from 03:00 to 06:30:

| largest move | | the unit of section 12 | today's files |
|---|---|---|---|
| none | opened, moved and at rest; wrong; held link-epochs | 0 and 0; 0; 248,204, the products equal to today's to the byte | 0 and 0; 0; 248,204 |
| 2.5 cm | the same | 0 and 0; 0; 247,213 | 2 and 3; 0; 244,171 |
| 13 cm | the same | 1 (S480, the one that moved 13 cm) and 0; 0; 237,213. The station verdict takes S560 and S400 (about 5 cm) out at 04:20 and 04:40, where today's files keep them | 6 and 11; 0; 239,610 |
| **52 cm** | the same | 8 and 1; **1,553 on 17 links** (S480 1,069, S530 484); 211,690 | 11 and 10; **468**; 201,925 |

**The first bar is missed, as forecast:** no more wrong link-epochs than the 468 of today's files. The slip test across the stop takes the arcs of the two stations that moved most, so the position question has nothing to read there. The two mends without any question to the stations leave 184 at 13 cm and 11,111 at 52 cm.

**Quiet stops.** Nobody is opened after the hour's stop of days 146 and 147 (18 and 16 stations with the files as armed on 2026-12-22, engine 261610bdcc739fe0), and the first hour holds 52,357 link-epochs for 50,200 and 44,491 for 40,135. In Oregon after an hour nobody is opened, and nobody with today's files either.

**Oregon, 45 stations, an hour's stop, 30 stations moved, no truth:**

| | opened, moved | opened, at rest |
|---|---|---|
| each its own move, up to 50 cm | 22 of 30 | 7 of 15 (three by route A, four by route B); up to 3 were forecast |
| 30 stations together by 50 cm | 30 of 30 (22 by route D, 8 by the position question) | 2 of 15; the known limit, all at rest and none that moved, was forecast |

**Why it is taken out.** The test of the held integers after a stop asks the stations itself now (`network.ring_fix.network_stop_test_stations`, card ESU2) at every stop longer than 300 s, and route A stands down there. The position question began at 300 s. The 52 cm run and Oregon's 50 cm run of that test are equal to the byte with and without the key (43 and 39 files, columns of wall time taken out; `nk_same.txt`). Commit 31ac154 takes the key, its code and its cases out, 913 lines, before they were ever merged. Two pieces stay because that test uses them: the candidates of one reading, and an opening of route A written with bars of its own.

**What stays without an answer of its own:** a stop of exactly 300 s, and an epoch at which that test has no covariance to ask with. There route A asks as before, with its two mends. No run has met either.

**The same runs with the stations asked by that test,** read apart from their owner (`read_formd.txt`; engine formd1227b, 34fb51108e055db6; the first hour after the stop):

| run | wrong link-epochs; today's files | opened, moved | opened, at rest |
|---|---|---|---|
| none | 0; 0 | 0 | 0 |
| 13 cm | 0; 0 | 1 of 20 (S480) | 0 |
| 52 cm | **0; 247** | 12 of 20, every one that moved over 5 cm | 1, by route B |
| Oregon, 50 cm | no truth | 27 of 30 | 5, all by route B; the bar of one is missed |

**A receiver that restarted in the stop** (every arc of one station slipped, nothing moved). The second reading of that test found that the station's links were given up and its tree edges were not. In the engine S130, with nine tree edges before the stop, kept two wrong ones and took five wrong decisions in the hour after, S030 two and seven. With the mend (058cffe) S130 has neither. S030 is in line.

**A fault of a tool, found on the way:** `gates/manager_tools/audit_free_of_frames.py` did not know slips that a run plants itself, nor arcs that go on through a stop. It counted 2,944 right link-epochs of a restarted receiver as wrong. Its owner put both right on 2026-12-27 at 10:58; counts of planted slips from before that time are to be taken again. The engine's own audit still does not know them, and its words "WRONG" at such a station say nothing.

**State:** the unit is one branch, `net/stop-unit-2026-12-27`: the two mends (no key), `network.station_open_route_c_scale`, and card ESU2's test with the stations asked. **Next:** its build, the record's nine network rows of rerun G with the keys on over six hours and with them off over 90 minutes, Oregon's two earthquakes on today's files, and the 13 cm run over six hours for S560 and S400. Then the adoption rule of 2026-12-27.

## 14. 2026-12-27, evening: the two mends get a key, and none of the three parts goes alone

**The key.** Sections 1 and 2 were built without one, because no run of the record is asked. A merge would have switched them on, and alone they do harm. They stand behind `network.station_misfit_test` now (703cd23, default off, the managing session's order): one key for route A and rule F. Off, both decide by RAIM's ratio as before.

**What each part does alone,** found this afternoon when netstop-next asked whether they could go ahead of the stop test:

| part, alone | case | today's files | with it |
|---|---|---|---|
| the misfit test | simulator, an hour's stop, 52 cm | 468 wrong link-epochs | 11,111 (section 3) |
| route C's scale | Oregon, an hour's stop, up to 50 cm | route C opens 17 moved stations | none of them: the scale is 27.5 at the first sweep, 7.7 at the next. Desk, on the kept run's sweeps (`D:/GnssProcessorSupport/gates/earthquake_r46/route_c/scale_on_today.txt`), not run |

The misfit test and the scale end the false openings, and the test after the stop finds the stations that moved. The loader warns where one of the first two is set without the third.

**The unit broke its bar in one case, and the case is mended.** Oregon, 30 of 45 stations moved together by 50 cm in the stop: 1 of 30 moved and all 15 at rest opened, where the files as armed open 28 and 12. The test after the stop clears the slip detectors at the first epoch back, and route D reads its moves from their values. With baeebf4 (netstop-next, card ESU2) route D reads copies of them: 22 opened by route D, eight more and one at rest by the test, together 30 and 1, and 46,059 link-epochs held in the hour for 20,611. In every other stop that was run route D reads nothing, and nothing changes there.

**Six hours, read twice:** 52 cm, 0 wrong link-epochs for 468, three stations out for nine; 13 cm, 0 for 0, nobody out, so S560 and S400 of section 13 went out by the position test's run alone; 2026 day 154, 84.4 % of the links held for 77.4.

**A cost that is larger than an hour.** URUM00CHN never moved on day 154, but its receiver lost lock in the stop. The unit opens it, rule K takes it out at 04:20, and it holds nothing for the three hours to the end of the run, where the files as armed hold 3,172 link-epochs. Its phases cannot say whether it moved, and a rule that leaves such a station closed leaves it closed after an earthquake as well (`D:/GnssProcessorSupport/gates/earthquake_r46/need_question/READING.md`).

**A station that rejoins is taken out for converging.** Found with a restarted receiver (S030): the pull reads the way back to the true place against a birth sigma of a millimetre. 16 cases in the kept runs, 15 after a rejoin and one after the limit of two hours. Its mend is a branch of its own, `net/pull-after-rejoin-2026-12-27`, not part of this unit.

**State:** five settings, off, one unit: this key, `network.station_open_route_c_scale`, and card ESU2's `network.ring_fix.network_stop_s` 300, `network_stop_test_level` 0.001 and `network_stop_test_stations`. **Next:** the final engine (int 80f3eb2 in it) with everything off at three stops, and the record's nine network rows with all five on.

## 15. 2026-12-27, night: the pull after a rejoin, mended and run

**The fault** (end of section 14). After an earthquake opening ends, the pull divides a station's carried offset by a birth sigma of 1 to 2 mm, while the station is still on its way back from where the opening left it, known to some centimetres. **The mend** (35ab24c, 8bf7744, 702ab69; branch `net/pull-after-rejoin-2026-12-27`, no key): the offset is divided by the root of the squares of the birth sigma and of the sigma stated when the opening ended. The point it is measured from moves on once an axis, when five stated sigmas are within the rule's floor, and not while the pull is over its bar.

| run, to 05:00 unless noted | out by the pull: before, now | link-epochs held: before, now | wrong free of frames: before, now |
|---|---|---|---|
| simulator, S030 restarted in the stop | S030, nobody | S030: 236, 913 | 0, 0 |
| simulator, an hour's stop, 52 cm, the files as armed | S430, S550, S450, S560, S350; nobody | from 04:10: 55,358, 58,190 | 468, 468: S480 and S270, both sides alike |
| the same, the stop unit | S550, S320; nobody | from 04:10: 61,006, 62,518 | 0, 0 |
| 2026 day 155, an hour's stop, route A and rule F with the misfit test | BOGT00COL, nobody | from 04:20: 45,378, 46,303 | no truth; 424 of BOGT's 934 can be compared with the day without a stop, none differs |
| 2026 day 154, an hour's stop, the stop unit, six hours | HKSL00HKG at 04:00, nobody | from 04:00: 139,135, 139,128 | no truth |

- **Stations that belong out still go:** rule K takes S560 at 04:30 and HKSL00HKG at 04:20, which the pull had taken ten and twenty minutes before. URUM00CHN goes by rule K at 04:20 as before: the mend does not reach that rule.
- **All forecast lines are met** (`D:/GnssProcessorSupport/gates/earthquake_r46/pull_after_rejoin/DESIGN.md`). One run was made again: its engine had the misfit test on without a key.
- **What it costs:** a station that drifts by 2 cm an hour from its rejoin on is named after 110 to 130 minutes, for 80 before (desk).
- **Not run:** the 52 cm cases after 05:00.
- **The record:** none of the nine network rows of rerun G has an opening or a station taken out by the pull, so no byte should change. The rows are in line.

**Second readings:** netstop-next and verdict-up, both agree; the commits go in together or not at all.

## 16. 2026-12-28: the pull after a rejoin on the files of the zero rule

The cases of section 15 again on the reference files of 1bd2694 (int fef870c), engine 4ccff9c042c06374 (2199cdc) against 93f25f780cd371ff, to 05:00. No setting differs; day 154 has the stop unit's five.

| an hour's stop | out by the pull: before, now | link-epochs held: before, now | wrong free of frames: before, now |
|---|---|---|---|
| simulator, up to 52 cm, new data set | S270, S350, S400, S550; nobody | from 04:10: 53,688, 54,755 | **1,038, 1,072** |
| 2026 day 147, nothing moved | CHUR00CAN; nobody | from 04:00: 71,418, 72,194 | no truth |
| 2026 day 154, nothing moved, the stop unit | HKSL00HKG; nobody (rule K takes it at 04:20) | from 04:00: 71,475, 71,475 | no truth |

- **What it saves:** CHUR00CAN and S550 never moved. CHUR00CAN stood 0.6 cm from its place when the old rule took it out, for the 10 cm its height had come back since the rejoin.
- **What it costs:** S270 holds a wrong GPS link from 04:02 on both sides. The old rule took the station out at 04:10, rule K does at 04:30 (also S350 and S400). At 04:10 it stood 11.5 cm from the truth with 1.3 cm stated. The frozen forecast called such a link a refutation; the managing session ruled on 2026-12-28 that it does not forbid the mend. The built-in user moves by 1 mm.
- **Why it is left in:** since the rejoin it had gone 4.2, 3.0 and 6.5 cm, with 2.2, 2.2 and 5.3 stated there: 2.6 against the bar of 5. **A sharper form is not better:** over the variance at the rejoin less the one now, S270 reads 3.4 and S560, whose place is right within its stated uncertainty, 4.4. No level takes the one and leaves the other (71 ended openings).
- **The record:** 18 of 18 networks equal to the byte in products and tables (six hours, two systems and GPS alone, one compiler on the cluster); on this machine the five rows that were run (days 147, 153, 154, 155 and the simulator) are equal to rerun I.
- **A run with an earthquake prints other pulls even where nobody goes out.** In the round's equality run `_rap_AR_sim_events` (19 openings) the products and positions are equal to the byte, and the run-end line of the pull reads 0 station-windows over the bar for 31, S380 1.92 for 9.57: opened stations are measured against the 1 cm their height was known to at the end, no longer against 2 mm (`ar_events.py`).

Files: `D:/GnssProcessorSupport/gates/earthquake_r46/pull_after_rejoin/` (`FORECAST_zero.md`, `READ_zero.md`, `way_back.py`), runs `runs_bf/_rap_PZ_*`, `_rap_PN_*`, `_rap_PR_*`.
