# ESU2: the network stop's second form, the walk and the joint test (continuation of card ESU)

**STATUS**

- **id:** ESU2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) at the 60 KB bar, for the answer to a stop of the whole network. Two keys,
  loader default off. The walk (`network.stop_windup_walk`) carries the phase wind-up through the stop from the orbits: every proof asked for
  is read and passed, and it is armed since 2026-12-22 in the 14 reference files (heading "the walk armed"). The joint test (`network.ring_fix.network_stop_test_level`) keeps the held
  integers and tests them at the first epoch back: it had a gap where several arcs of one station slipped, and the remedy (round 50e)
  closes it on the day that showed it, at four links released beyond need or not to be told on four days. It is not to be armed alone: with an earthquake inside the stop it keeps up to 16 times today's wrong links and opens no station (2026-12-27). The second question in the same test, whether a station has moved (`network.ring_fix.network_stop_test_stations`), is built and run: with an earthquake of 52 cm inside the stop no wrong integer is held in the hour after it, and more moved and fewer unmoved stations are opened than with today's files. Where a region moves as one block it opened the stations at rest, because the test took away the values route D reads; that is mended. Armed with the whole unit since 2026-12-28 in the seven two-system reference files (last heading).
- **dates in the text:** 2026-12-22 (the clock rule's proofs, the walk's last proofs, the remedy and its proofs, the arming of the walk, the counts read again, a stop on the files as armed, the joint test beside the earthquake response); 2026-12-23 (the last networks); 2026-12-27 (Oregon; four stops and an earthquake inside a stop on round 51; the question to the stations built and run)
- **knobs / posture:** `network.stop_windup_walk` true in the 14 reference files since 2026-12-22 (loader default false);
  `network.ring_fix.network_stop_s` 300, `network_stop_test_level` 0.001 and `network_stop_test_stations` true in the seven two-system reference files since 2026-12-28
  (loader defaults 0, 0 and false; not in the GPS-only files). The clock rule and the remedy have no key: both act only with the test's level above 0.
- **code:** the two keys in `int/2026-12-01` since round 50c (2ff0ff3), the clock rule since round 50d (64326ac), the remedy
  since round 50e (65fc056).
- **run dirs:** `D:/GnssProcessorSupport/runs_ns/` (`_rap_NSe_*` the walk's last proofs, `_rap_NSr_*` the clock rule's, `_rap_NSm_*` the remedy's, `_rap_NSm_AB*_armed` a stop on the files as armed, `_rap_NSm_AS*` the joint test's last proofs, running; the earlier
  ones are named on card ESU). Engines `gnss_processor_m1221r50c_eq.exe` (5d2307984133e08d), `gnss_processor_m1222r50d_eq.exe` (7d47f39e620c72e4) and
  `gnss_processor_m1222r50e.exe` (261610bdcc739fe0).
- **source:** the managing session's orders of 2026-12-22. Gate folder `D:/GnssProcessorSupport/gates/netstop_next_1221/`: `FORECAST_walk_proofs.md`,
  `FORECAST_rule.md`, `FORECAST_remedy.md` (all frozen before their runs), `read/walk_proofs.txt`, `read/rule.txt`, `read/remedy_beds.txt`,
  `cut/remedy_all.txt`, `cut/kept_truth_remedy.txt`, `cut/urum_zwd_remedy.txt`, the page for the author `STOP_FORM_FOR_THE_AUTHOR.md`.

**Outcome.** Open; the walk armed 2026-12-22 in the 14 reference files (heading "the walk armed"), the joint test since 2026-12-28 with the whole stop unit in the seven two-system files. The walk is proven: no link kept through a stop was wrong on the simulator or unlike the uncut day on four observed days,
18 of 18 runs without a stop are identical to the runs of record, and a stop of every station under the armed schedule comes out as on the older one. The
joint test finds the receivers' real slips and gains for the users. It kept a wrong integer at URUM00CHN on 2026 day 154; the remedy releases it, and the four
observed days stand at 80 link-epochs unlike the uncut days (415 before, bar 203). The clock rule changes the clocks and hardly anything else, and does no harm.
**The unit:** the joint test with its question to the stations, the misfit test, route C's scale and the wet delay key, six settings armed together on 2026-12-28:
at seven stops no more stations at rest opened than with today's files, no wrong link-epoch (493 today), an earthquake without a stop unchanged to the byte
(heading "seven stops"). Its cost is a good station whose receiver loses its satellites inside the stop, and it does little where the stations come back minutes apart (last heading).

The first runs, the sixteen users and the four observed days are on card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) (headings of 2026-12-22).

## 2026-12-22: the walk's last proofs

Copies of the runs of record (`runs_rA`, the reference files as armed on 2026-12-21) with `network.stop_windup_walk` true and nothing else, engine m1221r50c.

| proof | result |
|---|---|
| nine runs without a stop, two systems: 2026 days 143 to 147 and 153 to 155 and the simulator, six hours | products identical in 9 of 9 |
| the same nine with GPS alone | 9 of 9 |
| their traces | identical but for measured times and one event's name (`sta_returned`, `sta_entry_returned` since round 50b; the runs of record are from m1221r50) |
| every station stopped, the hour cut out of all 60 files of the simulator, two systems, union schedule, list A in force | 0 epochs in the stop; equal to the run of record before it; 356 links kept, 0 wrong; 0 of 248,204 wrong held link-epochs to 06:30:30; share held 82.8 %; 0 zenith delays above 4 sigmas in the first hour; the station verdict restarts its evidence and takes no station out |

The held counts of the last run are those of bed S1, where one station's file set the epochs (356 and 0 wrong): that way of making a stop was a fair one.

## 2026-12-22: the clock rule's proofs

Round 50c's configurations on m1222r50d, which holds the rule (`ringFixStopReleasedClock`): the two simulator beds with both keys, the four cut days with the walk alone and with both.

| read | result |
|---|---|
| clocks the stop let go, held again at 03:00:00 in place of 03:01:30 | 29 of 29 (S2), 52 of 52 (S1), 31 of 31 on each cut day |
| clocks held after one epoch for another reason | 0. Three satellites back at 03:00:30 had set 25 to 30 minutes before the stop and waited four epochs, as the rule says (the forecast had them wrong) |
| the walk alone, four days | products identical to the byte |
| the test's verdicts at 03:00:00 | the same to the digit on all six |
| simulator | 0 wrong links; the same 245 and 472 links accepted; share within 0.02 point |
| link-epochs at another integer than the uncut day (146, 147, 154, 155) | 1, 78, 336, 0; before 1, 78, 337, 0 |

## 2026-12-22: the remedy for the test's gap, written and not run

At the station of a named arc, the accepted links whose own arc is unproven (one cycle on both bands seen with a probability under 0.8) are released as well. A link the named arcs left without any information stays: it takes a named tree edge's place. Every unproven arc that stays is written with its power
(RINGFIX `stop_unproven`). URUM's pattern rebuilt at the desk (`urum_pattern.py`) gives the run's wrong naming and a power of 0.003 for the link that stayed.

To be read when an engine holds it: the four cut days and the two simulator beds again, with the number of links released beyond need.

## 2026-12-22: the remedy's proofs

Ten networks on m1222r50e (int 65fc056, which differs from round 50d in the network by the remedy and by comments alone), the configurations of round 50c, forecast frozen at 06:05:32.
All ten exit 0; the arcs named are the same with the same statistics in all ten.

| day | link-epochs at another integer than the uncut day, 03:00 to 06:00: without, with the remedy | released as unproven (power) | beyond need |
|---|---|---|---|
| 146 | 1, 1 | SGOC00LKA G19 (0.56) | 1 |
| 147 | 78, 77 (all MAJU00MHL G06, a decision of 05:21:30) | REYK00ISL G28 (0.003) | 1 |
| 154 | 336, **2** (HKSL00HKG, the epoch 03:00:00 alone) | URUM00CHN G19 (0.0013), YKRO00CIV G29 (0.59) | 1, and 1 not to be told |
| 155 | 0, 0 (products identical to the byte) | none | 0 |
| all | 415, **80** (bar 204) | 4 | 3 and 1 (bar 25) |

"Beyond need": at the uncut day's integer at 03:00:00 in the run without the remedy. URUM G19 has no integer in the uncut run at that epoch and counts as "not to be told"; that its release was needed is shown by what followed. Its own arc did not slip: G06,
the tree edge it was judged against, did, and nothing could tell the two apart. With G19 released URUM hangs on the edge alone, which at any integer only places the station's receiver bias.

| read | without | with the remedy |
|---|---|---|
| URUM's wet delay less the uncut day's at 03:00:00 (its stated sigma) | +1.82 m (0.06 m) | +0.16 m (1.46 m) |
| the same at 03:30:00 | +0.94 m (0.015 m) | +0.002 m (0.008 m) |
| station-epochs with a wet delay off by more than 4 sigmas and 5 cm, 03:00 to 04:00, four days | 120, all URUM | 0 |
| share held, first hour, days 146, 147, 154 | 78.99, 75.95, 74.55 % | 78.82, 75.79, 75.15 % |
| the two simulator beds | 245 and 472 links kept, 0 wrong | products identical to the byte |
| four planted slips: links released as unproven beside the planted arc | | 2, 2, 1, 1; the planted edge still unseated at 03:00:30, 0 wrong links but the planted arc's own |

The planted arc's own "wrong" epochs in the engine's audit are the plant: the arc is held again at its new integer, which the simulator's truth does not know.

**What the remedy does not cover.** It acts only at a station of a named arc. Elsewhere an unproven link stays: 174 on the four days, 168 of them at the uncut day's integer and 6 with no integer to compare; 70 and 105 on the simulator beds,
none wrong. A slip on such a link at a station where nothing is named would still be kept. Releasing every unproven link would have cost those 174 for none found wrong.

**The forecast** missed one point: the share held on day 154 rises by 0.6 point where a fall of up to 0.5 was written, since URUM fixes again sooner.

The bar of 0.8 is the conventional power of reliability testing. It entered the code on 2026-12-21, before the test ran on an observed day; the comment beside it says so on `net/stop-power-words-2026-12-22` (dace575, a comment alone).

## 2026-12-22: the walk armed

**Armed:** `network.stop_windup_walk` true in the 14 reference files of the integer-fixing posture: golden_field_refound, golden_sim_refound, golden_field_gps_refound, golden_sim_gps_refound, golden_field_n143..n147_refound and
golden_field_gps_n143..n147_refound. Not in the frozen and BeiDou lineages. No code and no loader default changes.

By the author's words, "Yes, let's activate everything" (2026-12-22, about 07:52, relayed by the managing session), read back to him as three armings: the earthquake response, the wind-up carried through a network stop, and the second try of a
station's test. The page he had: `D:/GnssProcessorSupport/gates/netstop_next_1221/STOP_FORM_FOR_THE_AUTHOR.md`, key 1.

**Not in it: the joint test.** `network.ring_fix.network_stop_test_level` and `network.ring_fix.network_stop_s` stay 0. So nearly every held link is still let go in the second epoch back, as before (on the four cut days with GPS alone
10 of 140, then 0 of 140, 125 and 125 were held after it). What the walk changes: the accumulators keep their whole cycles, so the integers held in the first epoch back and those decided later count from the same angle.

**Verified by** the two headings above on the walk and the runs named on card [ESU](ESU-EPOCH-SCHEDULE-UNION.md); the ledger's row has the numbers. A saved state written before the arming is resumed after it: neither the snapshot's fingerprint nor
those of the chain memory and the stations' memory hold the key.

**Not shown, and to do.**
- The rerun of the record on the armed files. Expected identical: no run of it has a stop.
- Two systems on observed days with a stop: the joint test's last proofs run the walk alone beside it on four days.
- Stops of other lengths than one hour, and a program that was down and resumes from its saved state.
- The two reference files of the 2024 day have no run with the key: runs are on 2026 days only.

The page for the commit: `D:/GnssProcessorSupport/gates/netstop_next_1221/ARM_READY.md`. Branch `arm/list-B-walk-retry-2026-12-22`.

## 2026-12-22: the counts of the four cut days, read again

The table "four observed days with the stop cut in" on card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) and the counts taken from it were read with accumulator starts put together from the ring fix's own rows. Since 2026-12-22 the reader takes the starts and the angles from the
network's own trace (`network_windup_arcs.csv`). Read so, the four days give (`cut/TABLE_traced.txt`):

| link-epochs at another integer than the uncut day, 03:00 to 06:00 | 146 | 147 | 154 | 155 | all | on card ESU |
|---|---|---|---|---|---|---|
| the stop's keys off | **9** | 917 | 767 | 5 | **1,698** | 1,754 |
| the walk alone | 0 | 264 | 0 | 0 | 264 | the same |
| walk and test | 1 | 78 | 337 | 0 | 416 | the same |
| with the clock rule | 1 | 78 | 336 | 0 | 415 | the same |
| with the remedy | 1 | 77 | 2 | 0 | 80 | the same |
| every link released | **0** | 461 | 581 | 56 | **1,098** | 1,099 |
| the same with card ZSS's three keys | **0** | 147 | 0 | 56 | **203** | 204 |

The bar the forecasts took from the last row is therefore 203 and not 204. No verdict changes. The links kept at 03:00:00 unlike the uncut day (20 of 492 with the keys off, 0 of 519 with the walk alone, 1 of 835 with both) stand.

## 2026-12-22: what would have seen URUM's wrong integer

Card [ZSS2](ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md) reads day 154 with its own check of a station's stated covariance: the check does not name URUM at any of the 130 epochs with the wrong integer. It asks whether a step invents information, and here the integer is wrong and the
accuracy follows from it. The wet delay's own size would show it at once: 1.98 m, where a bound of 0.60 m is crossed 7 times in the 16 observed networks of the record, all within 13 minutes of a start.

| row | what | state |
|---|---|---|
| S3 | A bound on the size of a station's wet delay after a stop, as a second look at the integers the joint test kept | not built. Read on the runs (`zwd_size.py`), stated sigma under 0.10 m, from 03:00 on: without the remedy 109 of 19,064 station-epochs of day 154 are past 0.60 m; with it 0 of 76,611 on the four days, the largest 0.41 m |

## 2026-12-22: a stop of every station on the files as armed

Four networks on m1222r50e, all exit 0: 2026 days 146, 147, 154 and 155, two systems, the hour 02:00:00 to 02:59:30 taken out of every station's file, the earthquake response (list B), the walk and the second try of a station's test armed.
Forecast frozen at 09:15:02, before the first run (`FORECAST_armed_stop_FROZEN_20261222_091502.md`). Twins without list B and the retry: `_rap_NSm_AS<day>_w`.

**The earthquake response takes the return for an earthquake.** It opens 18 of 54, 16 of 53, 13 of 53 and 16 of 53 stations, all at 03:00:00, the first epoch back: route A 58, route B 5 (SGOC, CHUR, YKRO, HKSL, WROC), routes C and D none. None opens in the twins.
Cause and mend belong to the response's card, [SPC2](SPC2-EARTHQUAKE-RESPONSE-46B.md) (the spread that RAIM's station prominence is divided by collapses where the network gives up its held integers all at once).
It is a matter of that one epoch: in the runs without the response none of the 12 and 17 stations over route A's bar at the return of days 154 and 146 is over it at any later epoch, and never three stations together (that session's reading, `gates/earthquake_r46/stop_d/out_later.txt`).

| read | without the response, days 146 / 154 | as armed |
|---|---|---|
| held integers unlike the uncut day, 03:00 to 06:00 | 323 (all REYK E08, below) / 0 | 323 / 0 |
| share of links held, 03:00 to 04:00 | 60.9 / 59.6 % | 58.4 / 54.4 % |
| satellite clocks between satellites, as armed less without, 03:10 to 04:00, median | | 0.8 / 0.7 mm |
| opened stations' height against the uncut day, first ten minutes, median and largest | 0.2 and 1 mm / 0.3 and 1 mm | 23 and 71 mm / 34 and 196 mm |
| the same, 05:00 to 06:00 | 0.1 and 2 mm / 0.3 and 1 mm | 8.7 and 35 mm / 8.1 and 126 mm |
| built-in receiver, first quarter hour | 449 / 612 mm | 450 / 610 mm |

Two of the five stations opened by route B were taken out of the network afterwards: CHUR on day 147 for 63 minutes, HKSL on day 154 from 04:20 to the end.

**REYK E08 on day 146: the uncut day is the wrong one.** It holds (65, 168) from 01:29:30 with the near-null alarm on from 02:09 to 03:14 and again later. The runs with the walk alone decide the link afresh at 03:15:00 on (62, 164), one near-null step away, with fractions of 0.06 and 0.08.
The joint test would keep the old integer through the stop. So a link that agrees with the uncut day is not thereby right, and here keeping is the worse answer.

## 2026-12-22: the joint test with the earthquake response armed

With the integers kept, route A stays quiet at the return: no station stands at its bar on days 146 and 154. The position screen does not. At 03:00:00 of day 154 it names five stations, and four of them are past the 2 cm of the response's route C (SGOC 3.2 cm, MAJU 2.3 cm, FFMJ 2.4 cm, HKSL 107 cm).
Three make a group, so route C would open them. On day 146 two stand at the bar and no group is made (`screen_group.py`).

The stations have not moved and their integers are those of the uncut day but for HKSL's. The screen's stated errors are too small for that one sweep. Its statistic has a median of 0.79 over the stations when the stated errors are right:

| sweep of 03:00:00, median over the stations | day 154 | day 146 |
|---|---|---|
| uncut day | 0.80 | 0.81 |
| the walk alone | 1.73 | 1.27 |
| walk and joint test | 2.67 | 1.83 |

At 03:05:00 it is 0.47 to 0.59 in all four. The displacements have no part in common (mean under 0.2 cm). At the first epoch back no phase level and no wet delay is carried, so every slow error of a link goes into the station's position; that this is the whole cause is not proven.

**So the joint test is not to be armed beside the earthquake response before route C has an answer to such a sweep.** With GPS alone the same reading gives a group on days 147 and 154 too (`_rap_NSm_d147_t`, `_d154_t`); there the response is not armed.

**An answer without a time limit, read at the desk** (126 runs, 10,268 sweeps): the sweep states by itself how short its errors are. For the question whether there is a group, every station's statistic is divided by a scale k of the sweep, at least 1; a group opens the stations at the bar as today.

| group of three past 2 cm, and the third largest value on which it hangs (bar 10) | simulated earthquakes, first group | return after a stop | first hour | Oregon days 316, 318 |
|---|---|---|---|---|
| as today | 38 of 38; 16.0 and more | 3; up to 16.0 | 6; 11.2 | 2 |
| k: median over all stations / 0.789 | 38; 10.9 and more | 0; up to 4.7 | 0; 9.9 | 2 |
| **k: the same from the stations that do not stand out** | 38; 11.5 and more | 0; up to 4.7 | 6; 10.2 | 2 |
| in the rows' stated noise, chi-square at 1 in 1,000 | 31 | 0 | 0 | 0 |

The third row is the form taken (the trimming is the response's session's idea; forecast `FORECAST_trimmed_scale_FROZEN_20261222_124532.md`, held on every point; `sweep_trim.py`, `last/sweep_trim.txt`). It is chosen for an event that moves most of a network: such an event lifts the median over all stations itself.
The 38 are runs of a few simulated events. The six groups of the first hour are one GPS-only bed and its copies, where the response is not armed. The form is frozen in `FORM_route_C_scale.md`.

**Not tested:** an event that moves more than 20 of 60 stations. One such run, about 30 of 45 stations in Oregon, comes before the build is offered; the form is not adjusted on it. The build is the response's session's; the joint test's arming waits for it.

## 2026-12-22: every user starts anew at a stop of the network, also one whose own data went on

The design page said that such a user keeps its integers. It does not, and it loses them at the START of the stop. The card census named the case; read by this session on the kept runs (`gates/netstop_next_1221/user_keeps.py`, `marks_at_return.py`):

- **At the first epoch without a stream:** 16 replay users with unbroken data and both systems on the simulator held 168 integers before the stop and none at its first epoch. `network.closed_loop.drop_unrecorded` (card
  [USC](../../record/cards/user-ar/USC-USER-SATELLITE-WITHOUT-RECORD.md), armed 2026-11-23) leaves a satellite out 30 s after its last record and prunes its ambiguity and slant delay; at the return both are seeded afresh.
- **At the return the product would take them a second time:** on days 146 and 154, after an hour, 120 to 124 of 124 phase counters step, with the walk alone and with both keys, while the phases moved 1.8 to 3.5 mm in the median.
  The mark names the clock only (a carried clock older than 120 s is let go); the scope in force, `network.disc_mark_scope` `sat`, steps every channel of the satellite.
- **What it takes to change:** a rule of the user that suspends its ambiguities in place of pruning them, and marks that step the channel they name. Either alone gives nothing. It belongs to one design on the user's side.
- **What the joint test gives a user today is time:** the first held integers after the stop came back after 26 minutes in place of 48 (middle of 16 users, two systems, simulator).

## 2026-12-23: the joint test's last networks

Forecast `gates/netstop_next_1221/FORECAST_last_FROZEN_20261222_073850.md`, engine m1222r50e.

- **Nine networks without a stop** (days 143 to 147, 153 to 155, the simulator): products the same to the byte, 9 of 9.
- **Day 147 stopped:** 0 link-epochs unlike the uncut day (the walk alone 82, at MAJU00MHL). REYK G25 and MBAR G13, which slipped in the hour, are named; so is SGOC G19, which has no integer on the uncut day afterwards. Four right holds released as unproven. Share held in the first hour back 78.1 against 52.9 %.
- **Day 155 stopped:** 0 link-epochs unlike the uncut day. KIT3 E25 and G24 named, neither has an integer afterwards on the uncut day; one right hold released as unproven. Share 77.3 against 56.5 %. **Missed:** the wet delay of KIT300UZB is off the uncut day's by more than 4 stated sigmas at 12 station-epochs (8 cm at the most).
- **Receivers' clocks at the return are wider** (day 154, middle of the stations): 61 mm on the uncut day, 480 with the walk alone, 600 with the joint test at 03:00:00; 60, 80 and 110 at 03:30.

**State, 2026-12-26: with the author.** All runs of the frozen forecast are read. Its page comes with the known limits: a wrong integer the test accepts stands for at least 33.5 minutes (the sign rule needs 48 rows and 20 epochs), a tree edge is seen by neither, and after a restart from a saved state older than 900 s neither key acts.

## 2026-12-27: beside the earthquake response on round 51, and an earthquake inside the stop: not to be armed alone

Fourteen runs on engine `gnss_processor_m1227r51.exe` (b50ee597a135b7da) and the reference files as armed on 2026-12-27 (int 5479a8b: `network.gross_los_tested_edges`, `network.amb_float_drop_jump_by_signal` and `estimation.ambiguity_resolution.nl_pair_held_through_reference` on), `runs_fr/_rap_FJ_<day>_{c,t}` and `_rap_FQ_{q00,q13,q52}_{c,t}`: `c` as armed, `t` with `network_stop_s` 300 and `network_stop_test_level` 0.001. Forecasts `gates/forgotten_1222/FORECAST_J51_FROZEN_20261227_061452.md` and `FORECAST_Q51_FROZEN_20261227_061946.md`; reader `read_51.py` (its counts equal slipmove-r50b's on a kept run); outputs `out/r51/`. Read once.

**Four days, every station cut from 02:00 to 03:00, nothing moved** (`c`, then `t`):

| day | held, first hour back, per cent | opened at rest, by route | taken out | link-epochs unlike the uncut day (the tree's links counted) | built-in user, first hour, 3D median, mm |
|---|---|---|---|---|---|
| 146 | 58.5, 80.0 | 16 (A 15, B 1), 0 | 0, 0 | 323 (REYK00ISL E08), 1 | 39, 31 |
| 147 | 48.5, 78.2 | 15 (A 13, B 2), 0 | 3, 1 (MAJU00MHL, out on the uncut day too) | 25, 0 | 121, 53 |
| 154 | 56.4, 75.7 | 14 (A 13, B 1), 3 (C) | 1, 1 (HKSL00HKG) | 0, 2 | 97, 34 |
| 155 | 51.6, 69.2 | 18 (A), 6 (C) | 0, **4** | 0, 0 | 82, 14 |

- **Met:** no opening by route A with the test on any day; no late opening; integers within 10 link-epochs of the uncut day; no link that the block Baarda test names for an hour.
- **Missed, day 155:** route C opens six stations (0 to 4 written) and four of them are taken out between 04:10 and 04:40 (none written); the share is 69.2 (75 to 82 written). Also missed: HKSL00HKG on day 154, taken out with the test and without it; the control's share on day 147 (48.5 for 50 to 62). By the forecast's own rule the test is offered only with route C's scale.

**The simulator, 60 stations, the same stop, 20 stations moved at 02:30** (every line of the forecast met):

| largest move | | `c` | `t` |
|---|---|---|---|
| none | wrong link-epochs; held; share, first hour | 0; 248,204; 62.2 % | 0; 265,287; 82.3 % |
| 13 cm | opened, moved and at rest; wrong | 6 and 11; 0 | 0; **375 on 4 links, all at S48000SIM** |
| 52 cm | opened, moved and at rest; wrong | 11 and 10; 468 on 9 links | 0; **7,438 on 139 links** |

The 375 and the 7,438 are slipmove-r50b's counts with its two mends of the response armed as well (its card SPC3, on its own branch): the mends make no difference here. The test puts the move down to four to eight wrong arcs a station, and the stations' ratio stays under route A's bar.

**Oregon, day 317, 45 stations silent for 20 minutes** (vrs-rover's runs `runs_lis/_rap_LN2_*`, counted again by this session): links held 17:20 to 18:20 40.3 per cent as armed and 27.6 with the ionosphere screen, 88.9 and 89.4 with the test; opened at rest 18 and 19 against 0 and 3; the three (HALF, KFRC, GTPS, 18:46:30) come from route A, whose bar is a ratio over the spread of all stations, and the spread is smaller with the test.

**What it needs, settled on paper with slipmove-r50b, nothing built** (`gates/earthquake_r46/stop_quake/DESIGN_quake_inside_stop.md`; this session's reading `gates/forgotten_1222/form_d/REPLY_form_d.md`):

- **A second kind of alternative in the same test, a station that moved.** Its columns are sums of the columns its own arcs have already, each times the line of sight over the wavelength; the station's opening fits the stage's last solve. Directions known to worse than the opened sigma (0.20 m) are not asked and not set free.
- **Two rules for a receiver that restarted inside the stop:** a station named as moved keeps its old integers only if none of its arcs is named beside it; and it gives up every link whose own arc is unproven with its displacement unknown, an arc without any information left counting as unproven.
- **Known limits:** moves under about 8 cm across an hour's stop; more than half of a regional network moving as one block, where the stations at rest are named; with GPS alone, stations with four arcs or fewer (0.12 of 3.9 wrong arcs kept on the desk).
- **Before it:** the position question in route A at the first epoch back, without this test (slipmove-r50b's order). Its measuring runs were counted twice (`form_d/recount_step0.py`, the same numbers).

**State, 2026-12-27: in hand, not to be armed alone.** Page for the author: `gates/netstop_next_1221/STOP_KEY2_FOR_THE_AUTHOR.md`. Next: route A's position question, built and proven; then the second alternative in this test, with route C's scale.

## 2026-12-27: the test asks the stations as well, built, default off

Commit cdf1f16 on `net/stop-test-station-moved-2026-12-27`, cut from slipmove-r50b's unit (21aaf36, int 5479a8b under it). Key `network.ring_fix.network_stop_test_stations`, on the managing session's word of the same morning.

- **The alternative.** A displaced station has three columns: the sums over its arcs of coefficient times line of sight over wavelength. Chi-square over the directions in which the integers know the displacement better than the opened sigma (0.20 m), at the stop's part of `network.station_open_move_false_per_day` shared by the held stations (2.0e-5 each after an hour with 60 stations; bar 24.4 with three directions). Round by round the smallest probability is named; a tie names the arc.
- **What a station named gets.** Its position is opened in the epoch's last solve, in route A's way, with the frame's floor. It keeps its integers, unless an arc of its own is named beside it. It gives up those on which one cycle would be missed more than one time in five with the displacement unknown. A station that the frame's floor refuses gives up all.
- **Who is asked.** Each held station past its first 600 s, once a stop, when its arcs are first under test: a station whose data come back later is asked then. Route A and `network.station_open_return_position` do not ask at such an epoch. The loader refuses the latter beside the test only without this key.
- **Proof so far.** 20 new unit cases, whose expected values come from the same test written apart in Python (`gates/stop_form_d_1227/proto.py`): a move alone, a move with a slip there, three moves, slips on four arcs, nothing, a restarted receiver, four arcs with one system, a tree edge whose stand-in goes with its station, and the known limit of a block of two thirds. 186 of 186 cases of twelve test files. Nothing is run on data yet.
- **Runs.** 13 of the 26 that were agreed, by the order for short runs; what is left out and why stands in the frozen forecast (`gates/forgotten_1222/FORECAST_formd_FROZEN_20261227_105705.md`). Engine `gnss_processor_formd1227a.exe` (2cab30a248f14880).

## 2026-12-27, evening: the test with the stations is run, part of the stop unit

The unit is `net/stop-unit-2026-12-27` (code 31ac154, int 47879cf in it): slipmove-r50b's two mends of the response, `network.station_open_route_c_scale`, this test and its question to the stations. The position test at a return is taken out (card SPC3, section 13). What the section above says of `network.station_open_return_position` is therefore past. Runs `runs_fr/_rap_FD_*` on engine `gnss_processor_formd1227b.exe` (34fb51108e055db6), forecasts `gates/forgotten_1222/FORECAST_formd_FROZEN_20261227_*.md`, readers `gates/stop_form_d_1227/read_fd.py` and slipmove-r50b's own, the same counts. Report `gates/week_1221/reports/netstop-next_19.md`.

**Found by the second reading and mended before the runs (058cffe, 4b3ae5a):** of a receiver that restarted in the stop, a wrong tree edge that the displacement explains was not named and stayed pinned. Every tree edge of such a station now goes the way of a named one. On the simulator with all arcs of S130 and of S030 slipped: 2 wrong edges and 5 and 7 wrong decisions before, none after.

**The hour after an hour's stop** (today: engine m1227r51 on the same files):

| case | wrong link-epochs: today, the test alone, with the stations | opened at rest: today, now | opened, moved: today, now | links held, per cent: today, now | built-in user, 3D median, mm: today, now |
|---|---|---|---|---|---|
| simulator, 20 of 60 moved, up to 52 cm | 247, 4,906, **0** | 10, 1 | 11, 12 | 46.6, 71.0 | 195, 46 |
| up to 13 cm | 0, 286, **0** | 11, 0 | 6, 1 | 55.8, 80.6 | 192, 33 |
| up to 2.5 cm | 0, not run, 0 | 3, 0 | 2, 0 | 61.1, 82.0 | - |
| nothing moved | 0, 0, 0 | 0, 0 | | 62.4, 82.4 | 216, 57 |
| Oregon, 30 of 45 moved, up to 50 cm | no truth | 10, 5 | 22, 27 | 20.9, 46.5 | - |
| 2026 day 146, nothing moved | no truth | 16, 0 | | 58.5, 80.0 | 39, 31 |
| day 147 | no truth | 15, 0 | | 48.5, 78.2 | 121, 53 |
| day 154 | no truth | 14, 2 | | 56.4, 77.3 | 97, 34 |
| day 155 | no truth | 18, 0 | | 51.6, 77.1 | 82, 13 |

Both sides of a line are read over the same epochs: on the simulator 03:00:00 to 04:00:00, on the observed days to 03:59:30.

The zeros on the simulator stand in the independent audit too (`manager_tools/audit_free_of_frames.py`). Of day 154's 83,762 held link-epochs one is unlike the uncut day, at 03:00:00.

**Two lines of the frozen forecast are missed:**

- **Oregon:** 5 stations at rest opened where 1 was the bar. The test itself names 19, all moved; the five come from route B after the group.
- **Day 154:** the test names HKSL00HKG and URUM00CHN, which never moved. Both lost lock on many arcs in the hour. The forecast had said that a station at rest named on an observed day would refute the form; it had not provided for a receiver that loses its arcs in the stop.

**What that costs.** A station that lost its arcs in the stop is opened and gives up its integers. In the hour after it S390, S130 and S030 of the simulator hold 38, 21 and 96 link-epochs against 656, 601 and 728 with today's files, URUM00CHN 0 against 736, with no wrong integer on either side. The network holds more in each of these runs (80.8, 80.6 and 80.9 per cent against 61.8, 71.4 and 70.2). S030 is taken out at 04:20 by the pull after its rejoin, a fault of its own that slipmove-r50b mends apart. The managing session counts this as a known cost (2026-12-27).

**A mend for it was tried on paper and withdrawn (0c0ff79, not merged):** to open nobody when the named arcs explain every displacement. With three stations moved and every arc of each slipped it opens none of them, where the form opens 2.75 of 3 (slipmove-r50b, `gates/earthquake_r46/need_question/READING.md`). The phases of such a station do not say whether it moved.

**A region that moves as one block: the bar is missed, by the test's own doing.** Oregon, an hour's stop, 30 of 45 stations moved together by 50 cm (`runs_fr/_rap_FN_ORH_block`, the unit's engine). Opened with the unit: 1 moved and all 15 at rest; with today's files 28 and 12; with the position test in place of this one 30 and 2, 22 of them by route D of the response. Route D measures each station's own displacement over the stop from the values of the ionosphere-free slip test, so it knows which side moved. With `network_stop_test_level` above 0 those detectors' memory is cleared at the first epoch back (`networkStopReturn`), and route D reads nothing (0 moves in the run, 26 without the test). What the section above calls a known limit is therefore one of this form only. Oregon with a stop of 20 minutes and nothing moved: nobody opened, 89.6 per cent held.

**Mended (baeebf4).** At the first epoch back route D reads the moves over the stop from the slip detectors as they were before it; the detectors start anew all the same; the test takes the stations route D opened as moved from the start. `runs_fr/_rap_FG_*`, engine `gnss_processor_stopunit1227d.exe` (154ff1bb0bfb3cd3), forecast frozen 2026-12-27 16:17:

| Oregon, 30 of 45 moved together by 50 cm | opened, moved | opened, at rest | links held in the hour, per cent |
|---|---|---|---|
| files of the day | 28 | 12 | 33.3 |
| the test before the mend | 1 | 15 | 76.8 |
| the test with the mend | 30 | 1 | 74.3 |

Route D opens 22, all moved; the test 8 moved and one at rest (P739). Route D reads P392, at rest, as moved too, as it does without the test; the frame's floor keeps it closed. At the other stops route D opens nobody, and the products are those of the engine before to the byte: Oregon with 50 cm and with 20 minutes, the simulator with 52 cm. A region of which more than about three quarters move as one block stays a limit, since the frame's floor lets route D open half of the stations.

**Six hours, the station verdict included** (`runs_fr/_rap_FS_*`, engine `gnss_processor_stopunit1227a.exe`, efacea263fe1acd9, before the mend; from 03:00 to the end, the files of the day first):

| | wrong link-epochs | links held, per cent | stations taken out |
|---|---|---|---|
| simulator, 52 cm | 468, 0 | 74.2, 83.7 | 9, 3 |
| simulator, 13 cm | 0, 0 | 80.3, 87.4 | 1, 0 |
| 2026 day 154, nothing moved | no truth; unlike the uncut day 0, 1 | 77.4, 84.4 | HKSL00HKG; HKSL00HKG and URUM00CHN |

**URUM00CHN is the larger cost.** It holds no link in the 80 minutes for which it is open, rule K takes it out at 04:20 with 78 per cent of its links refused, and it is not back by 06:00. With the files of the day it stays in and holds 3,172 link-epochs in the three hours: a good station out that they keep.

**The keys off:** rerun G's nine rows on that engine, the first 90 minutes, are the beginning of rerun G's to the byte but for files of counts written at the end of a run (`runs_fr/_rap_FU_*`). On days 147 and 155 `gross_row_test.csv` differs too: the station test's own receiver writes that file anew when it starts later in the long run.

**State, 2026-12-27, evening:** in hand, offered as one unit with `network.station_misfit_test` and `network.station_open_route_c_scale`, on `net/stop-unit-keyed-2026-12-27`. Report `gates/week_1221/reports/netstop-next_20.md`.

## 2026-12-27: before a station is opened, the stations that stay held are asked whether they are at rest (built, not run)

Ordered by the managing session: "'The larger side is at rest' is an assumption, not a test; where no test decides, the unit should not open stations on the size of a side alone." Paper and desk: `gates/stop_form_d_1227/WHICH_SIDE_IS_AT_REST.md`; second reading by slipmove-r50b beside it.

- **What was so:** the integers hold the move of one side against the other. The test names the smaller side, and every station named was opened as far as the frame's floor allows. Of Oregon's block of 30 of 45 stations moved by 20 cm, route D reads 11 and 12 of the 15 at rest were opened (`runs_bf/_rap_SB_20_u`).
- **The question** (`include/network/slip/HeldSide.hpp`): one fit over the slip test's values over the stop at all stations that stay held, the wet delay's change out (card IFW). A common displacement, an offset for every station and constellation, a part for every satellite as noise with a spread read from the parts. Is the held side at rest, or did it move by the named displacement the other way? The two likelihoods are compared with each other, at the test's own level.
- **Names are taken back first** (asked for by slipmove-r50b): after the last round every displacement comes from one estimate with everything named unknown; the name least over its bar and no longer over it is taken back, one after the other, and the rest is read again. A station at rest that was named while others that moved were still held loses its name.
- **What follows:** at rest likelier by a thousand: the station is opened. Moved likelier by a thousand, or neither: nobody is opened for it; it gives up its links and tree edges, and routes A to C ask it again from the next epoch. Each answer is an event with its ratio, the held side one line with its displacement, stated sigma and satellites' spread.
- **On the desk,** stops of an hour cut into days without one: with all stations held the right side in every one of 65 stops on five global networks from 3 cm on; in Oregon in 98 % of 225 stops at 5 cm and in all from 7 cm (slipmove-r50b). On the values of kept runs all 28 stations that had moved each its own way and were named are cleared, and S390, URUM00CHN and HKSL00HKG as before.
- **With few stations held** the scatter between them says too little, since each pulls the fit to itself: with 8 held after two hours 12 of 500 answers were wrong. Each station's residuals are now those it has when it is left out of the fit. Two hours, five global networks, five sizes of the move from 3 to 20 cm: 8 held 3 wrong of 2,500, 10 held 3 of 2,500, 15 held none; the level is 0.001. Oregon, five days, 6 to 30 held, one and two hours: 2 wrong of 26,400, both at 3 cm (`gates/stop_form_d_1227/which_side_sign.py`, `out/few_*.txt`, `out/fewO_*.txt`). The answer refused where the fit without one station turns round (slipmove-r50b) gave none wrong and decided less; an unknown wet delay for each station made it worse.
- **With broadcast clocks little is decided:** 0 % up to 10 cm, 13 % at 20 cm, 89 % at 50 cm in Oregon. Nobody at rest is opened, and most moves inside a stop go unanswered by this test there.
- **It needs** `network.cycle_slip.if_phase_td_wet_delay`; the loader stops without it. No key of its own: it is part of `network.ring_fix.network_stop_test_stations`, off everywhere.

## 2026-12-28: the question which side is at rest is built; a flaw in taking names back, mended

- **Built** (Windows, engine 0caabc90979c7bb0, and GCC 14.3). Everything off: products equal to the byte in 18 of 18 networks at six hours, and on day 154 over an hour's stop 38 of 41 traces line for line, the others counts of the run's length. The six settings on nine networks with two systems at six hours: equal to the wet delay key alone, since no row holds a stop of the whole network.
- **The flaw:** an arc named beside a station was made unknown only in the band that the station's displacement had left it. With the name taken back, the slip on its other band was put down to the next arc. It named too many, never too few. Two readings had missed it; a unit case under GCC found it (`AStationOfFourArcsKeepsNoInteger`, a third arc at 14 against 13.8). Mended in fdd1aa8: after a name is taken back all unknowns are made so again from the start.
- **Two places of the same kind stay** (found by slipmove-r50b): a station named after the one taken back keeps the directions it was given beside it, and names given in the second reading are not looked at again. No difference in 480 draws, 253 of them with a name taken back (`gates/earthquake_r46/which_side/second_pass/`).
- **What taking names back does** (`gates/stop_form_d_1227/take_back6.py`, one station of 8, 40 draws): moves alone never need it. Six arcs, two slipped, moved by 50 cm: named 33 for 34 without the step, at rest 0 for 4. All six slipped, a restarted receiver: at rest 24 for 33, moved by 50 cm 16 for 27. Whether such a receiver moved cannot be told from its phases, with or without the step.
- **Armed with the wet delay key as one group** (managing session): six settings. On ordinary data the group does no harm: over eight whole days with two systems the same 19 stations out at the same times, 0 integers unlike (card IFW). The runs of the unit at stops on this form are slipmove-r50b's.

## 2026-12-28: the unit at seven stops on the files of int fef870c: the bar is kept in all

Six settings (the unit's five and `network.cycle_slip.if_phase_td_wet_delay`) against today's files, both on 1bd2694's reference files, engine of fdd1aa8. Forecast frozen before the engine existed (`gates/earthquake_r46/stop_quake/FORECAST_unit_zero.md`). The hour after a stop of one hour:

| case | at rest opened: today, unit | moved opened: today, unit | wrong link-epochs, free of frames | links held |
|---|---|---|---|---|
| simulator, 20 of 60 moved by 2 to 52 cm | 1, 1 | 8, 12 | 493, 0 | 42,270, 62,029 |
| Oregon, 30 of 45 moved together by 50 cm | 12, 0 | 28, 30 | no truth | 15,105, 46,197 |
| the same by 20 cm | 3, 0 | 26, 30 | no truth | 12,289, 46,145 |
| 2026 day 146, nothing moved | 16, 0 | | no truth | 50,699, 70,358 |
| day 147 | 18, 0 | | no truth | 45,594, 68,422 |
| day 154, links to 06:00 | 15, 2 | | no truth | 191,843, 207,648 |
| day 155 | 20, 0 | | no truth | 37,322, 63,954 |

- **The cost stands:** URUM00CHN on day 154, opened at 03:00, out by rule K at 04:20, 0 link-epochs to 06:00 for 3,173. HKSL00HKG is the other one; today's files lose it too.
- **The simulator's eight stations that stay closed** moved by 2.1 to 4.1 cm; every one that moved by 5 cm or more is opened. S550, at rest, is opened by route B on both sides, which the question which side is at rest does not reach.
- **The built-in user,** middle of the 3D error in the first half hour: 39 to 74 cm with today's files, 3 to 17 with the unit. Day 147's second half hour is 1.5 cm worse with it.
- **With the pull mend of card SPC3, section 16,** the simulator's case to 05:00: 0 wrong link-epochs for 1,038 with today's files; the unit alone 0 too. The mend keeps S320 and S550, which the pull takes out of the unit alone.
- **Two compilers** (Windows, GCC 14.3) give the same decisions and events, 3 of 1.4 million rows apart; so does today's engine with the keys off against int's own code.
- **Forecast missed for today's side:** Oregon at 20 cm, 3 at rest where 11 to 17 was written.
- **An earthquake without a stop** (two of the settings act there too): products and ring-fix table equal to the byte with and without the unit, on the simulator (18 of 20 moved opened, 0 at rest, 0 wrong) and in Oregon (28 of 30, 0 at rest), `runs_fr/_rap_FQ_*quake_*`.
- **Not claimed:** a block smaller than 20 cm (at 10 cm 25 of 30 and 8 at rest on the files of 2026-12-27); stops of other lengths, GPS L5 in the files.

Runs: `runs_hpc_uz/_rap_*` (cluster), `runs_bf/_rap_UZ_*`, `_rap_UP_simstop`, today's side `runs_fr/_rap_FZ_*_n`. Page: `gates/earthquake_r46/stop_d/final/ARM_READY_stop_unit.md`; second reading by netstop-next beside it.

## 2026-12-28: late returns, the limit the unit is armed with

A common return is the case the unit is built for. Two sets of runs ask what happens when the stations come back minutes apart (`runs_bf/_rap_LR_*`, `runs_bf/_rap_LO_*`; forecasts `FORECAST_late_return.md` and `FORECAST_order_of_return.md` in `gates/earthquake_r46/stop_quake/`, most lines of the first missed, the unit's lines of the second missed in one of two orders).

**One station in three back at the first epoch, the others 30 s to 10 minutes later.**

| today's files, unit | simulator, moves of 2 to 52 cm | day 146, nothing moved |
|---|---|---|
| moved stations opened, of 20 | 0, 2 (common return: 12 with the unit) | |
| stations at rest opened | 4, 0 | 0, 0 |
| wrong link-epochs, free of frames | 1,580, 1,261 (common return: 0 with the unit) | |
| links held in the hour | 24,262, 26,653 | 31,822, 30,846 |

**Oregon, 30 of 45 stations moved together by 20 cm, the hour after the stop.** Wrong means unlike the same day without a stop and a move, free of frames; before the stop 0 of 141,210 are unlike in every run. The unlike cycles follow the planted move along the line of sight (correlation 0.97, slope 1.06), so they are wrong and not merely different.

| today's files, unit | common return | moved stations first | stations at rest first |
|---|---|---|---|
| moved stations opened, of 30 | 26, 30 | 12, 13 | 0, 0 |
| stations at rest opened, of 15 | 3, 0 | 0, 0 | 0, 0 |
| links held | 12,289, 46,145 | 25,752, 30,985 | 17,655, 18,369 |
| wrong link-epochs | 878, 0 | 2,445, **2,987** | 3,762, 3,740 |

**With the moved stations back first the unit holds 542 more wrong link-epochs than today's files.** That is the one case of eleven in which its bar is not kept. The managing session arms the unit with this limit named.

Four causes (`gates/stop_form_d_1227/late2.py`). The chain's root moves at the first epoch while the datum station is away (93 of 214 links of the stations that are back). The chain's answer to a returning station gives its links up before the test can see them (383 of 440 links of the late ones). Beyond 300 s of its own gap a station's wind-up starts anew. The reading of a station's move over the stop is taken once, at the network's return, so a moved station that comes later is opened by nobody.

A small mend that spared the late links from the second cause (63317dc) was built, run and withdrawn: on the simulator the wrong link-epochs, by the engine's truth audit this time, rose from 1,743 to 2,213, all of them decided after the return. The mend that is planned keeps the integers by arc while a station is away, and keeps the detectors' memories until the last station is back (`gates/stop_form_d_1227/PLAN_integers_by_arc.md`). Its proof case is the order with the stations at rest first: 0 of 30 today, 30 of 30 at a common return.

## 2026-12-28: the six settings armed in the seven two-system reference files

By the managing session on the author's word of 2026-12-27 ("adopt everything that is helpful"), one commit, never one of them alone: in golden_field_refound and golden_sim_refound and through them in the two-system day files golden_field_n143..n147_refound (7 files). The files with GPS alone take none: they carry no earthquake response. The frozen, BeiDou and retired files are unchanged.

| setting | value | what it does |
|---|---|---|
| `network.ring_fix.network_stop_s` | 300 | a longer silence of the whole network is a stop for the held integers |
| `network.ring_fix.network_stop_test_level` | 0.001 | they are kept and tested together instead of given up |
| `network.ring_fix.network_stop_test_stations` | true | the test asks the stations as well |
| `network.station_open_route_c_scale` | true | route C reads its group against the scale of its own sweep |
| `network.station_misfit_test` | true | a station is named only when its phases misfit beyond their stated noise |
| `network.cycle_slip.if_phase_td_wet_delay` | true | the change of the wet delay over missed epochs is taken out of the slip test |

**What it costs and does not do** (found with the late returns, after the section above was written):

- **A good station can be lost.** URUM00CHN on day 154: its receiver lost its satellites inside the planted stop, the unit takes it for a station that moved, and it holds 0 link-epochs to 06:00 for 3,173.
- **It helps little when the stations come back minutes apart** (one in three at the first epoch, the others 30 s to 10 minutes later). Simulator: 2 of 20 moved stations opened for 0, 1,261 wrong link-epochs for 1,580. Day 146: nobody opened on either side, 3 % fewer links held.
- **In one order of return it holds more wrong integers than without it:** Oregon, 30 of 45 stations moved together by 20 cm and back first, 2,987 wrong link-epochs for 2,445. None of them is an integer the unit kept; they are decided afterwards beside moved stations that nobody has opened.
- **Oregon with a common return, counted since against the uncut day:** 0 unlike for 1,874 (50 cm) and 0 for 878 (20 cm).
- **Saved states.** Since round 55 (2026-12-28) the slip tests' memory is part of a saved state (card SVM), so a state goes only to a run with the same epoch interval: the wet delay's setting reads the shortest step between epochs, and a state of a run at 1 s would make every step of a run at 30 s one over missed epochs. At another interval the lines of the ionosphere-free test are left with a warning and it begins anew.
- **No recorded earthquake has been run.** Every move here is planted.

**On the record** no run holds a stop: the products are forecast equal to the byte but on days 147 and 155 from the return of one station on (`gates/earthquake_r46/stop_quake/FORECAST_record_six.md` and its addendum). The rerun is `runs_rJ`.

**Next:** the integers kept by arc and not by link, walked on while a station is away, so that a late return is answered as a common one is (netstop-next, `gates/stop_form_d_1227/PLAN_integers_by_arc.md`). Page: `gates/earthquake_r46/stop_d/final/ARM_READY_stop_unit.md`.

## 2026-12-28: what the levels at the network's first epoch back mean

None of them is a chance per stop that something at rest is touched. Three rules stand beside each other.

| who is judged | rule | what its level bounds |
|---|---|---|
| a held integer's arc (`network.ring_fix.network_stop_test_level`, 0.001) | each arc by itself, the worst named first | one arc's false naming; not divided by the 430 to 490 links under test |
| a station, by the test of the integers | equal shares of the stop's part of `network.station_open_move_false_per_day` | the chance that any station at rest is named, 0.0012 after an hour, whatever the others did |
| a station, by route D's reading over the stop | the step-up of Benjamini and Hochberg over the stations read, at the same part | the chance of any false opening while nothing moved; with moves, the expected share of false openings among the stations opened |

For route D the difference is large where many moved. In Oregon's block of 20 cm (26 of 30 moved stations read, 15 at rest) the chance that some station at rest is opened is 8.7 times the level (`gates/stop_form_d_1227/levels.py`, 40,000 simulated stops). The rule stays as armed: for an earthquake a bounded share of false openings is the aim. P39200USA is the example: at rest, read as moved (3.41 for a bar of 3.14), refused by the frame's floor alone.

**Why P39200USA reads as moved** (`gates/stop_form_d_1227/p392c.py`, `zwd_growth.py`): the model, not its data. On the uncut and unmoved day the station's phases over the same hour give the reading back (1.48 cm west, 0.63 cm south, residual 1.0 mm) when the wet delay is left in, and none (a ratio of the variances of 1 in place of 58) when its 17 mm at zenith are taken out. The slip test leaves them in: a value is taken out only where it exceeds the root of two times its stated sigma, 20 mm after an hour.

## 2026-12-28: a limit of the armed unit: a block of 5 cm

Where a block of stations moves by only 5 cm inside a stop and all return together, the bar 'no more wrong integers than without the unit' is not kept. Oregon, 2026 day 317, GPS and Galileo, 45 stations, 30 of them moved together by 5 cm, every station away from 03:00 to 04:00: in the hour after the return the unit opens nobody and holds 1,609 wrong link-epochs, all at stations at rest, beside 57,422 right ones; the same files without the unit's six settings hold 309 wrong beside 23,642 right and open 9 of the 30 moved stations and 11 of the 15 at rest. One run of one network; with blocks of 10 and 20 cm at a common return the unit holds fewer wrong ones than the files without it (567 for 938, and 0 for 878).

- **Where they lie:** all 1,609 are one cycle on both bands, at the satellites G28, E26, E23 and G29, from 25 minutes after the return on. The likely source, not proven: moved stations that nobody has opened hold right integers in a position 5 cm off, and new satellites are decided wrong beside them.
- **What wrong means here:** unlike the same day without a stop and a move, with the frames and the wind-up's whole turns taken out.
- **Source:** `D:/GnssProcessorSupport/gates/hpc_1227/arc_memory/unseen/unseen.tsv`, rows `ore_com_5` and `ore_com_10`, side u with the unit and t without; engine of 10941e0, GCC, on the cluster. Both 5 cm runs were counted again from the raw tables (`gates/stop_form_d_1227/un_unit.py`). The 20 cm pair is an older count: `gates/earthquake_r46/stop_quake/late/unlike_uncut.txt`, the lines "common return".
- **What is built against it and not on `main`:** the noise scale that the stations share (`net/station-move-shared-scale-2026-12-28`, card RDS); by its offer 254 wrong link-epochs for 1,579 in this case.

The arming of this morning stands (the managing session). Found and counted by the session netstop-next.

## 2026-12-28: route D keeps the row of a chain whose reference changed over the stop

Route D of the earthquake response reads a station's move from the slip test's values over the stop. When a chain's reference satellite had changed, the detector had moved
the chain by a median of its own, and route D left the chain's offset free, which costs the fit a row. Over an hour's stop that is 50 to 60 % of the chains of a global network.
The amount is known where the new reference was tracked before the stop: it is that satellite's own value with its sign turned. It is now put back and the offset keeps its prior.
No key; only over a stop. An epoch without a stop before it reads as it did.

Branch `net/lost-row-over-stop-2026-12-28` (858d081), engine bb9f1e2f39d942bc against `int` 10941e0 (3da756bd564b645b), the same files on both sides. Forecast frozen before the code:
`D:/GnssProcessorSupport/gates/earthquake_r46/lost_row/FORECAST.md` (reader of the form: netstop-next). Runs `runs_bf/_rap_LW_*`.

| an hour's stop, common return | chains whose reference changed | read as moved, before and now | at rest read | products |
|---|---:|---|---|---|
| simulator, 20 of 60 moved by 2 to 52 cm | 65 of 120 | 2, **8** | none | equal to the byte before the stop; after it 0 wrong integers, held link-epochs 62,347 and 62,104 |
| Oregon, 30 of 45 moved by 20 cm | 4 of 85 | 27, 27 | P39200USA, as before | equal to the byte |
| Oregon, by 50 cm | 4 of 85 | 28, 28 | P39200USA, as before | equal to the byte |
| days 146, 147, 154, 155, nothing moved | 48 to 63 of 104 to 108 | 0, 0 | none | equal to the byte |
| the record's stop run (`runs_rK/_rap_GE20_simstop`) | | 2, **8** | none | equal to the byte before the stop; the same 13 stations opened; 0 wrong of 234,950 (235,205 before) |
| the equality set's stop with GPS alone (`_rap_AR_gps146_stop`) | | the response is off | | equal to the byte |

- **What it gives today is small.** At a common return route A opens the same 13 stations at the same epoch. The row matters where a station is judged by itself: at a late return and with
  the shared scale (card RDS).
- **Forecast, missed:** S43000SIM reads 6.0 for a forecast of 6.6, LKVW00USA 7.9 for 7.4 and 10.0 for 9.5. The five others are within 0.2.
- **0.4 % fewer links held on the simulator, explained.** Four stations are opened by route D in place of route A. The test of the held integers then takes them as moved with the place free,
  where route A's opening comes with a solved offset. S53000SIM, with six arcs, has four integers that cannot be proven in place of two and loses 236 link-epochs. A remedy would hand route D's
  own displacement and its covariance to that test. Not built.
