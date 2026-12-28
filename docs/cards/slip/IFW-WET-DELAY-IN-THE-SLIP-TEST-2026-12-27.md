# IFW: the wet delay is missing in the IF-phase slip test's values

**STATUS**

- **id:** IFW
- **topic:** slip
- **status:** open
- **summary:** The IF-phase slip test compares a station's phases at two epochs after the model is taken out; the model holds no wet delay. Over 30 s its change is some millimetres, over an hour without data decimetres. After a stop of an hour a third of the arcs pass their bars without a slip, and route D of the earthquake response reads a westward displacement common to all stations. The key `network.cycle_slip.if_phase_td_wet_delay` (on in the seven two-system reference files since 2026-12-28) takes the change out of differences that span missed epochs, with the zenith wet delay the network carries.
- **dates in the text:** 2026-12-27, 2026-12-28
- **knobs / posture:** `network.cycle_slip.if_phase_td_wet_delay`, default off; true in the seven two-system reference files since 2026-12-28, with the stop unit.
- **code:** branch `net/slip-test-wet-delay-2026-12-27`, on the stop unit's bdc7042.
- **run dirs:** `D:/GnssProcessorSupport/runs_fr/_rap_FZ_*` (pairs `_n`, `_w`), `_rap_FW_*`; desk scripts `D:/GnssProcessorSupport/gates/stop_form_d_1227/wet_desk.py`, `wet_block.py`.
- **source:** a common westward displacement at every stop, measured by the session slipmove-r50b on 2026-12-27 (`gates/earthquake_r46/which_side/NOTE.md`) and explained by the session netstop-next.

**Outcome.** Open. The missing term is the network's own wet delay: fitted 12.3 to 14.1 cm where 12.4 to 14.1 are carried; with it out, 32 to 49 arcs of about 570 pass the bar after an hour's stop in place of 178 to 193. Taken out at every epoch it gained nothing on ordinary data and cost stations (25 out for 19 over eight days), so it now acts over missed epochs only; there the stop unit's six settings change no integer and lose no station. Alone it harms where stations moved inside a stop: armed with the unit, on 2026-12-28.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-27: found, measured on kept runs, built

**What the test compares.** For each satellite of a station the ionosphere-free phase, observed less modelled, less that of the chain's reference satellite; then the difference between two epochs. The modelled phase holds the geometry, the clocks, the hydrostatic delay and the wind-up. It holds no wet delay, because the wet delay is estimated.

**What is left in the difference:** the zenith wet delay times the change of the wet mapping function, less the same for the reference. The test was built for epochs 1 to 30 s apart. A station that was silent is compared with its last epoch however long that was.

**Why it looks like a move to the west.** Seen from a station most satellites go from west to east. Over an hour those in the east sink and their path through the wet air grows; those in the west rise and theirs shrinks. A move of the station to the west does the same to the ranges.

**Measured** (`wet_desk.py`; the test's values at the first epoch after an hour's stop, nothing moved, runs on the files of the day; the zenith wet delay first fitted beside the displacement, then taken out with the value carried before the stop; medians over the stations, cm):

| stop | fitted | carried | common east, as now | common east, taken out | scatter east, as now | taken out | left by the fit, as now | taken out |
|---|---|---|---|---|---|---|---|---|
| Oregon, day 317 | 3.4 | 3.6 | -3.1 | 0.6 | 2.0 | 0.4 | 1.0 | 0.4 |
| day 146 | 14.1 | 14.0 | -5.1 | 0.0 | 7.4 | 1.1 | 5.5 | 1.0 |
| day 147 | 13.5 | 14.0 | -4.8 | 0.4 | 6.9 | 1.6 | 7.0 | 1.0 |
| day 154 | 12.3 | 14.1 | -3.4 | 0.0 | 4.8 | 1.2 | 8.4 | 0.9 |
| day 155 | 12.5 | 12.4 | -7.9 | 0.2 | 7.4 | 0.8 | 8.7 | 1.0 |

**What it does today** (`wet_block.py`):

- Arcs over the bar of 10.7 cm after the stop: 178, 193, 178 and 183 of 581, 583, 573 and 553 on the four days; with the change taken out 32, 49, 38 and 34.
- Route D on 30 of Oregon's 45 stations moved together, stations read by the size of the move, no row left out: 0 at 10 cm, 0 at 15, 10 at 20, 23 at 35, 25 at 50. With the change taken out 18, 24, 25, 26, 26. Nobody at rest is read in either form, at any of the five stops, nor in the block case.

**The change.** With the key on the detector keeps the mapping function of the epoch its stored values belong to. At the next epoch each stored value is moved by the carried zenith wet delay times the change of its mapping function, less the reference's, before the reference is judged. The wet delay is taken as constant between the two epochs. A station that never had a carried value is as before. One that was away for longer than the prune's horizon (900 s) has lost it in the network; the detector keeps the last value it was given and uses that.

**What is not known of the wet delay goes into the noise** (asked for by the session slipmove-r50b as second reader). A station at its first epoch can carry -0.64 m with a standard deviation of 0.97 m (MTCL00USA, day 317); taken out as if it were exact that would put decimetres on its arcs. With every value goes the carried standard deviation at that epoch (the variance of the carried prior plus the process noise `network.zwd_carry_q` over the gap, 1.4 cm after an hour, 3.3 cm after six) times the change of the mapping function less the reference's. It is added, root sum of squares, to the value's scale in the bars: the slip test's, the common-band preview's and the bar by which route D calls an arc slipped or kept. It is not in the scale of route D's rows. The error of the wet delay is one number for the whole station; in every row as if each had its own it widens the stated noise and does not show in what the fit leaves, by which route D divides. Tried on the desk by slipmove-r50b at seven stops with nothing moved, the largest reading at rest came to 0.97 of the bar (GOPE00CZE, day 155) with it in the rows and to 0.84 without (`gates/earthquake_r46/which_side/wet_floor.txt`, `wet_form.txt`).

**A value not known better than its own size stays in.** The square of the true delay is on average the square of the carried value less its variance. Taken out, an error of the size of the variance is left; left in, the delay itself. So it is taken out where its square is over twice the variance at that epoch. When a station's wet delay is first carried its standard deviation is about 60 cm; it is under 3 cm after 16 minutes in the middle and after 30 at the latest (slipmove-r50b, five networks of the record, `gates/stop_form_d_1227/SECOND_READING_slipmove_IFW.md`).

**It applies to every epoch and to route D's reading over a stop,** not only over gaps. The term is in every value and grows with the interval: up to about 1 cm on a low arc at 30 s, several times that at 300 s. A rule "only over gaps" would leave it in where the network runs at a slower rate. The price: every run's numbers move a little, so the record's rows are run with the key alone. A satellite that becomes the reference and was not there before has no known change; what it leaves is common to the chain and goes with the median by which a change of the reference moves it.

**Measured by the second reader** on five networks of the record, 2.7 million values at 30 s: the change is 0.7 mm in the middle, 8 to 9 mm at 99 %. With it out the scatter at 15 to 20 degrees falls from 9.1 to 8.0 mm, and two values pass their bar that did not before. Over an hour a station's wet delay changes by 0.4 cm in the middle, 1.9 at 95 % and 5.3 at most; 4.5 cm would be needed to bring an arc at 15 degrees to the bar of 10.7 cm.

**At the run's end** one line names the number of stations and the largest change taken out with the time it spans, the copies on which route D reads a stop included.

**Unit cases** (`tests/test_if_phase_wet_delay.cpp`): an hour's change is taken out; its uncertainty is published and enters the bar; a value not known yet stays in; the last value given is kept; a copy reports back; a slip keeps its size; a changed reference, one that was there before and one that was not; an unknown value, and one that becomes known.

**To be read:** the block at 50, 35, 20, 10 and 7 cm with the stop unit, the stops with nothing moved, then the record's rows with the key alone, since ordinary epochs change by millimetres as well.

## 2026-12-28: run; no gain at ordinary epochs, harm alone; the form over missed epochs

**The form of 2026-12-27 took the change out at every epoch.** Files of 1bd2694 (`lacks.py`: the key is the one setting otherwise; Oregon's roster has three of its own on both sides). Forecasts frozen before the runs: `gates/stop_form_d_1227/FORECAST_wet_record.md`, `FORECAST_quiet.md`, `FORECAST_wet_24h.md`.

**The record's 18 networks, six hours** (HPC session, `gates/hpc_1227/results/nets_YZ.txt`, `nets_WZ.txt`, `flags_WZ.txt`). Key off: products equal to the byte in 18 of 18. Key on: integers unlike on 0 links, 0 wrong on the simulator, the same stations out, 1,246 flags to 1,231. **The seven flags that are new:** CHUR00CAN day 145 at 02:48:00, G03 and G25, with two systems and with GPS alone; KIT300UZB day 154, one in each set; YKRO00CIV day 146, one. The one difference in the held share, +1.14 point of Galileo on day 147, is chance: at 01:06:00, an ordinary epoch, E27 loses its place in the tree at NYA200NOR without the key and 29 links go with it.

**Whole days, 16 networks** (`nets_WZ24.txt`, `flags_WZ24_in.txt`):

| | key off | key on |
|---|---|---|
| flags at stations at work | 7,612 | 7,617 |
| stations taken out, two systems, eight days | 19 | **25** |
| links with unlike integers | | 5, about 780 link-epochs (7 and 1,150 before the correction below) |

Of the unlike integers the key's side is right at REYK00ISL E27 (day 153, 479 link-epochs) and wrong by the residuals at SOLO00SLB G31 (day 145, GPS alone, 274); three at SOLO00SLB are open, 6 to 9 link-epochs each (G27 on day 154, G23 and G03 on day 145, GPS alone). **Corrected 2026-12-28 (HPC session):** COCO00AUS G27 (day 143) and KRGG00ATF G08 (day 145) are no different integers. The station came back at another time on the two sides, its accumulated wind-up started again a whole turn apart, and the integer took up that turn on both bands; the phase is the same. The other links were tested for this too, and their wind-up is the same on both sides. Two of the four stations lost more on day 145 are lost under another, unrelated change as well.

**Cause.** The two networks of day 145 part at 02:47:30 at CHUR00CAN, between neighbouring epochs, with GPS swinging by up to 13 cm under a disturbed ionosphere. The millimetres taken out at 30 s make the scale of the values smaller, and a decision at its bar falls the other way: the reference satellite is reset in place of another satellite flagged. The values are read by other tests too, so a decision can move without a flag.

**The stops, key alone, the stop unit off** (03:00 to 04:00; Oregon 04:00 to 05:00):

| case | at rest opened, off and on | moved opened | links held in the hour, per cent |
|---|---|---|---|
| day 146, nothing moved | 16, 4 | | 58.9, 56.4 |
| day 147, nothing moved | 18, 4 | | 54.5, 58.3 |
| day 154, nothing moved | 15, 8 | | 58.4, 54.8 |
| day 155, nothing moved | 20, 11 | | 47.2, 46.7 |
| Oregon, 30 of 45 stations by 50 cm | 12, 2 | 28, 30 of 30 | 24.4, 28.7 |
| Oregon, the same by 20 cm | 3, **15** | 26, 26 of 30 | 19.8, 26.3 |
| simulator, up to 52 cm, each its own way | 1, 0 | 8, **6** of 20 | 49.0, 42.6; wrong link-epochs 697 on 15 links, 681 on **32** |

The false flags after a stop are gone (183 of 680 arcs to 16 on day 154; 112 of 481 to 0 at the simulator's stations at rest). **What they had also done was to start arcs anew at stations that really moved;** taking them away exposes what the stop unit is there to do. Against the uncut day the key adds no link with an unlike integer on days 146, 154 and 155; on day 147 both sides hold some at MAJU00MHL alone (20 and 43 link-epochs), the station that the verdict takes out at 04:20 on the uncut day.

**Ruling (managing session, 2026-12-28):** the key is armed together with the stop unit, as one group, and not before it.

**The new form** (0978fca, f8abf05): the change is taken out only of a difference that spans missed epochs, more than one and a half of the shortest step between the detector's epochs. The step to the last processed epoch would not do: after a stop of the whole network it is the stop itself. Between neighbouring epochs the values are the same to the bit (unit case). Everything off: products equal to the byte in 18 of 18 networks (HPC session, inside 4e065b5). Second reading: slipmove-r50b, agree. Engine on Windows `gnss_processor_stopside1228b.exe` (759f7290d7d21c15, fdd1aa8), 303 of 303 unit cases.

**The group of six settings in this form, nine networks with two systems, six hours, against everything off** (HPC session, engine 6c71aa10c03a828f, forecast `FORECAST_six_gap.md` met): products equal to the byte in 7 of 9 (simulator, days 143, 144, 145, 146, 153, 154). Days 147 and 155 part at 05:51:30 and 03:11:30, where MAJU00MHL and LCK400IND are readmitted by the station verdict. No integer unlike, the same stations out, the built-in receiver the same to 0.1 mm. Taken out in 56 of 60 readings that spanned missed epochs.

**The same over whole days, eight days with two systems** (`gates/hpc_1227/results/nets_xZ24.txt`, `first_xZ24.txt`, `share_xZ24.txt`, `wet_xZ24.txt`; every line of the forecast met):

| | everything off | the six settings |
|---|---|---|
| stations taken out | 19 | the same 19 at the same times (the old form: 25) |
| links with unlike integers | | 0 (the old form: 5 in sixteen networks) |
| held share by day and constellation | | within 0.04 point in 16 of 16 |
| built-in receiver by hour | | within 0.1 mm but for two hours of day 144, +0.3 and +0.2 mm |
| first difference | | on each of the eight days at the return of a station after missed epochs, in the flags as in the products |

Taken out in 251 of 275 readings that spanned missed epochs, the largest change 0.98 m (MAJU00MHL, day 147, after 92 minutes). No day holds a stop of the whole network: this says that the group does no harm on ordinary days, and nothing about the stop.

To be read: the unit's stops on this form (slipmove-r50b).

**The seven new flags of the form at every epoch, six hours, by name** (with the key: HPC session; without it: reruns H and I, `gates/stop_form_d_1227/neigh.py`; metres):

| network | time | station, satellite | value and bar with the key | without it |
|---|---|---|---|---|
| day 145, two systems and GPS alone | 02:48:00 | CHUR00CAN G03 | 0.1354, 0.1070 | 0.1343, 0.1597 |
| day 145, two systems and GPS alone | 02:48:00 | CHUR00CAN G25 | 0.1339, 0.1070 | 0.1334, 0.1988 |
| day 146, two systems | 00:08:00 | YKRO00CIV E36 | 0.1302, 0.1298 | 0.1349, 0.1437 |
| day 154, two systems and GPS alone | 02:53:00 | KIT300UZB G21 | 0.1084 and 0.1085, 0.1070 | 0.1062, 0.1070 |

Every one lies 30 s after the station's epoch before. At CHUR00CAN and YKRO00CIV it is the bar that came down, with the scale of the station's values; at KIT300UZB the value went up by 2 mm over a bar that stands at its floor. In return three flags are gone at CHUR00CAN in each network of day 145 (G03 at 02:47:30 and 03:10:30, G25 at 03:11:00). In the form over missed epochs the products of days 145, 146 and 154 with two systems equal everything off to the byte over the same six hours; GPS alone was not run in that form.

**How far a corrected reading reaches** (`gates/stop_form_d_1227/pooled.py`; Oregon's earthquake without a stop, one engine, the six settings off and on, products equal): the values differ at the readings over missed epochs alone, 10 rows of 375,408. They enter the station's running scale and the network's pooled scale, so the bars differ afterwards as well: 268 rows at 16 stations up to the end of the run, by 1 part in 10,000 in the middle and 4.4 per cent at most, at the station itself. No flag differs. Over eight whole days no decision moved before the first station came back.

**Where the correction is not made, and what that costs** (2026-12-28, `gates/stop_form_d_1227/zwd_growth.py`, `p392c.py`): the value is taken out where it exceeds the root of two times its sigma, and the sigma grows by `zwd_carry_q` to 14 mm in an hour. The zenith wet delay really changes by 6.5 to 8.2 mm rms in an hour (Oregon on day 317, the network on days 146 and 153). So after an hour's stop values under 20 mm stay in: at 8 of 45 stations in Oregon, whose air is dry, and at 2 to 4 per cent of the station-epochs of the global network. At P39200USA, with 17 mm, this alone makes a station at rest read as moved by 1.5 cm. A growth nearer to the real one would take it out; not built.

## 2026-12-28: armed with the stop unit

True in the seven two-system reference files, one of six settings in one commit (card [ESU2](../network-vehicle/ESU2-NETWORK-STOP-SECOND-FORM.md), last heading, with the limits). The unit's stops on this form are read there. The files with GPS alone do not take it.

**Saved states.** Since round 55 (2026-12-28) this test's memory is part of a saved state (card SVM), so a state goes only to a run with the same epoch interval; at another one its lines are left with a warning and it begins anew. The setting takes a step of more than one and a half times the shortest one so far for one over missed epochs. A state saved by a run at 1 s would bring 1 s with it, and in a run at 30 s every ordinary step would then count as one (netstop-next, from buildtime's work on the saved state).

**On the record** 60 readings of the slip test span missed epochs in the nine networks with two systems. From the first of them on the pooled scale and the bars of the table `network_if_slip.csv` move at other stations too, by 1 part in 10,000 in the middle; products are forecast to move on days 147 and 155 alone.

**What it removes on ordinary days:** a false question about a move, at the two long returns of the record. MAJU00MHL comes back on day 147 at 05:51:30 and LCK400IND on day 155 at 03:11:30. With the wet delay left in, seven arcs at each are read as slips at once, and the earthquake response asks whether the station moved: the best answer is 1.14 and 1.16 m up, found not to explain the arcs (statistics of 0.8 and 0.4 for a bar of 6.7). With it taken out neither the seven flags nor the question arises (`runs_rI/_rap_GE18_*` and `runs_rJ/_rap_GE19_*`). The arcs start anew in both, after a gap that long.
