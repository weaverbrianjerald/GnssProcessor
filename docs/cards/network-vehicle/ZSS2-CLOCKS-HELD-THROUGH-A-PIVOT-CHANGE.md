# ZSS2: the satellite clocks stay held through a change of the clock pivot

**STATUS**

- **id:** ZSS2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ZSS from 2026-12-22 (its file approaches the size limit): the remedy named there, as a candidate for arming. When the satellite that serves as
  a constellation's clock reference changes, the engine lets every clock of that constellation go for four epochs, although nothing has happened to a satellite, and stations then count one common doubt
  as many. With `network.clock_anchor_datum_keep` and `network.handover_stransform_dense` the carried covariance changes its reference exactly and the clocks stay held. Proved on the simulator, also on
  top of list A, and on the sixteen changes of pivot of one observed day of a regional network, two systems and GPS alone. Found on the way: today's engine does not answer a clock jump of the pivot itself. Nothing is armed.
- **dates:** 2026-12-22 (day 316 for 24 hours, with two systems and with GPS alone, the covariance check, 49 users each; the two keys on top of list A; a station absent across a change; a jumping pivot; what an arming would touch).
- **code:** both keys exist since card SCL (2026-10-03, there a part of a clock-level package that missed its own gates; the two alone passed theirs: 31 clocks kept at one change on each bed, users identical to three decimals): the exact change of reference in `network/solve/HandoverStransform.cpp`, the keep rule in `network/solve/ClockAnchor.cpp` (the block at `datum_changed`). No code was
  written for this card.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_n316` (`_rap_P316`, `_rap_P316_held`, the pair with the check on `_check`, the users `_rap_P316u_*`, `_rap_P316_heldu_*`), `runs_uszs`, `runs_zrem`. Arms, readers and
  tables: `D:/GnssProcessorSupport/gates/userside_1221/remedy/` (`make316.py`, `r316_lib.py`, `final316/`).
- **source:** the managing session's orders of 2026-12-21 and 2026-12-22 ("the one thing missing is what you name, an observed run in which it acts"); card ZSS, section "2026-12-22: the candidate".

**Outcome.** Open; a candidate for arming together with a remedy not built yet. On the simulator the pair ends the wrong decisions of the two young networks that an early change of pivot spoils (28 and 17 become 0). On observed data (day 316, 45 Oregon stations: 24 hours with sixteen changes, and ten young networks) no held integer needed it and none differs; the
stated accuracy after a change becomes right (worst station 0.32 to 0.96 of its honest variance, then 0.71 to 1.00) and 1 to 2 points more links are fixed in the next hour. Open: a clock jump of the pivot is not answered today at any epoch, and the keys give up the cover of the epochs after a change.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What the two keys do

The pivot of a constellation is the satellite whose clock is the reference of all others. When it sets, another takes over.

| | as it is | with the keys |
|---|---|---|
| the carried covariance changes its reference | by a diagonal rule, not exact | exactly, off-diagonal terms included (`network.handover_stransform_dense`) |
| the clocks of the constellation | let go: 0.03 m2 of noise an epoch for four epochs instead of 8.7e-7 | stay held (`network.clock_anchor_datum_keep`); each is still tested in that epoch, but for a shift they all share (section "a reference satellite whose clock jumps") |
| a clock whose exact change failed its self-check, or that was not held | let go | let go |

Both act in the epoch of a change only. `datum_keep` needs the dense form; the loader switches it off without.

## 2. On the simulator, from card ZSS

| cold start with an early change of pivot | wrong decisions, as it is / held | station-epochs above 4 sigmas after the change |
|---|---|---|
| two systems, Galileo change after 20.5 minutes (`C1`, `X5`) | 26 / 0 | 151 / 1 |
| GPS, change after 12.5 minutes (`W_BA9_0430`, `X6`) | 17 / 0 | 207 / 0 |

## 3. Day 316: sixteen changes of pivot, the forecast and what was read

The regional network of 45 Oregon stations, two systems, 24 hours: the kept case `runs_oge/_rap_OGE_n316_24` as it is (`_rap_P316`) and with the two keys alone added (`_rap_P316_held`), engine m1221r50b (c6816564b4b96742). Forecast frozen first
(`remedy/FORECAST_day316.md`). The kept case has sixteen changes, nine GPS and seven Galileo; the fourteen on card ZSS belong to a sister run with other clock keys.

| time | new pivot | clocks loose as it is | median variance of the zenith delays, at the change over the epoch before: as it is / held | stations that rise by over 5 %: as it is / held | the check, lowest ratio in the four epochs after: as it is / held |
|---|---|---|---|---|---|
| 00:56:00 | G06 | 9 | 1.198 / 1.010 | 42 / 4 of 45 | 0.850 at ONAB / 0.980 |
| 02:21:30 | E06 | 7 | 1.047 / 0.993 | 21 / 1 of 45 | 0.970 at FWBD / 0.999 |
| 02:46:30 | E09 | 6 | 1.132 / 0.991 | 32 / 1 of 45 | 0.909 at P023 / 1.000 |
| 02:59:30 | E23 | 3 | 1.024 / 1.024 | 3 / 5 of 45 | 0.997 at P023 / 0.997 |
| 05:13:00 | G05 | 8 | 1.024 / 1.004 | 5 / 0 of 45 | 0.941 at P154 / 0.999 |
| 05:30:00 | E10 | 4 | 1.008 / 1.006 | 1 / 1 of 45 | 0.996 at KFRC / 0.999 |
| 08:47:30 | G10 | 8 | 1.019 / 1.000 | 2 / 0 of 45 | 0.918 at P446 / 0.999 |
| 12:33:30 | E04 | 6 | 1.003 / 0.996 | 0 / 0 of 45 | 0.996 at LKVW / 0.999 |
| 13:42:00 | E05 | 5 | 1.089 / 1.001 | 34 / 1 of 45 | 0.970 at SPRA / 0.999 |
| 14:27:30 | G01 | 6 | 1.028 / 1.015 | 14 / 8 of 45 | 0.941 at P154 / 0.999 |
| 16:43:30 | G03 | 7 | 1.048 / 1.020 | 21 / 1 of 44 | 0.959 at WMSG / 0.997 |
| 18:50:00 | G04 | 6 | 1.019 / 1.007 | 8 / 1 of 44 | 0.943 at P446 / 0.999 |
| 19:31:30 | E02 | 5 | 1.051 / 1.010 | 23 / 1 of 45 | 0.952 at P394 / 0.999 |
| 20:42:00 | G05 | 8 | 1.045 / 1.003 | 12 / 1 of 45 | 0.825 at P154 / 0.999 |
| 21:56:00 | G07 | 7 | 1.037 / 1.028 | 10 / 5 of 45 | 0.978 at P784 / 0.997 |
| 23:36:30 | G01 | 9 | 1.099 / 1.004 | 35 / 0 of 45 | 0.835 at SEAS / 0.999 |
| all | | | | 263 / 30 | 0.825 / 0.980 |

The check does not compare the epoch of a change itself. In every other epoch of the day both networks read alike: 14 of 125,425 station-epochs below 0.95, the lowest 0.423 (open row O3 of card ZSS, now seen on observed data).

| reading | forecast | read |
|---|---|---|
| clocks kept / refused; dense form used / fallen back | about 118 / 0; 16 / 0 | 118 / 0; 16 / 0 |
| clocks let go by a change, as it is / held | 118 / 0 to 5 | 118 / 0 |
| clocks let go by a gap | equal within 2 | **30 / 35: wrong.** The dense form carries the outgoing pivot on, and it goes stale later |
| median variance at a change, held | 0.97 to 1.01 at all 16 | **0.991 to 1.028: above 1.01 at four.** At 02:59:30 it is 1.024 in both networks: satellites that left |
| lowest ratio of the check after a change, as it is / held | 0.90 to 0.99, below 0.8 at most three times / 0.95 or more | 0.825, never below 0.8 / 0.980 |
| held integers that differ free of frames | 0.1 % or less | **0 of 1,626,087 link-epochs**; the phase contradicts no hold in either |
| held share by hour | within 0.5 point; over the day 0 to +0.3 | over the day 85.83 and 85.80 % GPS, 86.84 and 86.82 % Galileo; within 0.6 in every hour but one, **GPS 05:00 to 06:00 lower by 2.0** |
| clock marks on the wire | about 118 fewer | **wrong: 175 and 180.** A change of pivot marks every clock of its system by itself |
| a satellite's clock step at a change, median | | 0.85 and 0.54 mm (ordinary epochs 0.44) |
| 49 users of three hours, 3D median by hour | within 2 mm, none worse by over 10 mm | 0.0 mm in each hour, 5 to 95 % within -0.6 to +1.2 mm; fixed epochs 94.39 % in both |

**The hour that is lower is one satellite.** G18 had risen minutes before the change at 05:13:00. Its 43 links were fixed between 05:45 and 05:54 instead of mostly between 05:34 and 05:45, on the same integers. Without the keys the loose epochs leave its floats with a
smaller stated sigma (0.185 against 0.214 cycle at 05:18), so they pass the gate sooner; with them the sigma is the honest one (`remedy/hour6.py`, `g18.py`).

## 4. Networks without a change of pivot

With the keys, and with the shorter wait after a release beside them (card ZSS, "ce"), no held integer differs on the global networks of day 146 (0 of 388,009, two systems), day 153 (0 of 475,585, union schedule) and, with GPS alone, days 146, 147 and 154; the built-in user stays within
0.7 mm from the second hour on with two systems, and within 0.5 mm from the third with GPS alone (its second hour moves by -17, +8 and -1 mm). The reference files' list A was on in all of them.

**No kept 24-hour global network on observed data has a change of pivot** (`remedy/handovers24.py`, `.txt`): six runs, days 147 and 153, all 0. The simulator's 24 hours have two; the regional networks of days 316 and 318 have 14 to 16, nine of them GPS. So the keys act in regional networks, and at an early change in a global one.

## 5. What an arming would touch

- The reference files that list A touched, two-system and GPS-only: `golden_{field,sim}_refound`, `golden_{field,sim}_gps_refound` and the day files `golden_field_n143` to `n147` with their GPS twins, 14 files. The frozen and BeiDou lineages stay.
- Two ledger rows (both UNVALIDATED today, card SCL) and two tokens of the snapshot fingerprint (`stsdense:1`, `ctakeep:1`): a warm resume from a state written without them is refused, and the unit cases that pin the reference files' fingerprints move.
- List A stays in force (run since at changes of pivot: section "the two keys on top of list A"): no key of it stands aside, which the clock clone would have caused (`network.coupling_absent_update`, `network.parallel_carry_harvest`).

## 6. What is not shown

- A pivot satellite that fails: its clock jumps, then it is lost. The keep rule does not ask why the pivot left. A step of the pivot shifts all others alike, which differences do not see; one that had bent the others unequally would be kept.
  *Run since, on the simulator: section "a reference satellite whose clock jumps".*
- The epoch of the change itself: there the phase datum also releases some 24 satellite phase biases on the simulator, and each row takes their error as its own (card ZSS, "what the exactness table does not see"). The keys do not touch that.
- More than one regional day, and a network of more than 54 stations.

## 7. The second part of the remedy, a stop of the network

Not an arming of its own. `network.clock_anchor_recouple_epochs` 1 ends the wrong integers after a stop only where the integers from before the stop are answered (card ZSS). The rule for clocks released by the gap goes into the stop's second form.

## 2026-12-22: day 316 with GPS alone, and the share of fixed links with the tree counted in

The GPS-only network of the same day (`runs_oge/_rap_OGP_n316_24`), as it is and with the two keys (`runs_n316/_rap_G316`, `_rap_G316_held`), 49 users each, same engine. Nine changes of pivot; 75 of 75 clocks kept, 0 refused, nine exact changes of reference, 0 fallbacks.

| reading | as it is | with the two keys |
|---|---|---|
| median variance of the zenith delays at a change over the epoch before | **4.628** at 00:56:00, 1.028 to 1.206 at the other eight | 0.997 at 00:56:00, 1.004 to 1.038 |
| station steps of over 5 %, of 403 | 276 | 28 |
| held integers that differ free of frames | | 0 of 886,794 link-epochs |
| links with an integer, 01:00 to 02:00 | 81.8 % | **86.1 %**: G12 fixed in the median at 01:15:00 instead of 01:33:30, G13 at 01:28:30 instead of 01:33:30 |
| the same, hours from 05:00, 14:00, 16:00 and 19:00 | 92.3, 94.1, 83.9, 89.2 % | lower by 1.6, 1.1, 1.1 and 2.6 points: G18, G04, G09, G21, G30 and G27, which had just risen, are fixed 2 to 8 minutes later |
| the same, whole day | 86.59 % | 86.54 % |
| 49 users of three hours, 3D median by hour | 3.75, 1.20, 1.12 cm | change: median -0.3, 0.0, -0.1 mm; 5 to 95 % -14.0 to +8.6, -2.9 to +2.1, -1.3 to +2.8 mm |

The users that move sit in their first hour and still float at decimetres: five are better by over 10 mm, two worse, the largest 44 mm each way (`remedy/final316/G_users_h1.txt`).

**How the share is counted.** Section 3 took the rows of `network_ring_fix.csv`. A link that carries the chain's tree has no row there, and two runs may grow other trees (with GPS alone G08 against G10 and G02 from 10:40 on), which moves that share by a point or two for no reason. With the tree's links counted in
(`remedy/share_tree.py`) the two-system pair of section 3 reads 89.07 and 89.06 % Galileo, 87.91 and 87.88 % GPS, and every hour is within 0.5 point but one: GPS from 05:00, lower by 1.7, where G18 is fixed at 05:50:30 in the median instead of 05:41:15.

## 2026-12-22: the two keys on top of list A

The runs above with a change of pivot are older than list A (`remedy/listA_short.py`), but for the simulator's ordinary six hours. An arming would create the combination, so it was run: the two simulator starts on today's reference files (start, length and traces alone changed), day 316 with list A's keys added, all on
m1222r50d (7d47f39e620c72e4) with the check on, and the record's two simulator rows on the record's own engine m1221r50. Forecast frozen: `remedy/FORECAST_listA.md`; arms `remedy/make_la.py`, `make_la2.py`; readings `remedy/final_la/`, `remedy/sim_table_la.txt`.

| case | list A alone | with the two keys |
|---|---|---|
| simulator, two systems, from 03:00:00 (`LA_C1`): wrong decisions, link-epochs held wrong, whole run | 28, 3,162 | **0, 0** |
| the same: zenith delays over 4 sigmas, 03:20:30 to 05:00:00 | 162 station-epochs, all at S18000SIM | 0 |
| the same: rms of error over sigma an hour after the change | 1.85 | 0.97 |
| the same: the check after the Galileo change, lowest | 0.482 | 0.872 |
| **the same: rule K of the station verdict** | **takes the healthy station S18000SIM out from 05:10:00 to 07:27:30**, because its integers were wrong | takes nobody out |
| simulator, GPS, from 04:30:00 (`LA_0430`): wrong decisions, link-epochs held wrong | 17, 886 (the products are the same bytes as without list A) | **0, 0**; the check after the change 0.518 becomes 1.000 |
| two ordinary stations absent for three epochs across each change (`LA_C1_out`): zenith delay sigma at the return over the last one before | 1.014 and 1.144 | 1.004 and 1.137; the check 1.000 at both; 0 wrong decisions |
| day 316, two systems, 24 hours (`P316A`): clocks let go by a change; the check's lowest ratio after one | 118; 0.821 | 0, 118 kept, 0 refused; 0.980 |
| the same: held integers that differ, free of frames | | 0 of 1,624,707 link-epochs |
| the same: links with an integer over the day, tree counted in; stations the verdict takes out | 87.74 % GPS, 89.06 % Galileo; none | 87.79 and 89.06 %, no hour lower by more than 0.5; none |
| the record's simulator rows, two systems and GPS (`LB_GE_sim`, `LB_BA_sim`) | | 55 and 31 clocks kept; 0 of 531,696 and 0 of 281,006 held link-epochs on another integer; built-in user within 0.2 mm in every hour; the same bytes up to the first change |

Of the 18 networks of the record only these two change their pivot. Day 146 with GPS and day 153 with two systems have, with the two keys alone, the same product bytes as the record's runs (`remedy/null_c.txt`). So an arming moves these two rows and nothing else of the record.

**When satellites are fixed, by pass** (`remedy/passes.py`, median over the stations): on top of list A none of 94 passes is fixed two minutes or more later, one is three minutes sooner. In the older pairs one pass is later by 9 minutes with two systems, and with GPS alone six of 54 are later by 2 to 8 minutes and four sooner by 2.5 to 18.5. G09 among the six
rose 91 minutes after the last change, so the keys also act long after one.

**A bar set beforehand was crossed:** `FORECAST_day316.md` counts a held share lower by more than one point in an hour as speaking against the keys. In the older pairs that happened in one hour with two systems (-1.7) and in four with GPS alone (-1.6, -1.1, -1.1, -2.6); over the day the shares are equal within 0.05 point, and on top of list A no hour does it.

**List A itself on day 316** (`P316` against `P316A`, not the keys' doing): one link stands on another integer, ONAB00USA to E32, by (3, 4) cycles from 18:27:00 to 22:58:00, and E05 of the same station for 25 minutes. The code says that list A is right: the link's geometry-free code residual is +0.03 m in the mean with it and +0.32 m without (`remedy/link_judge.py`,
`final_la/onab_e32.txt`). The networks before list A hold the wrong one, with the two keys as without them.

**Outside the forecast:** the check at `LA_C1` was expected at 0.95 or more with the keys; one station, S58000SIM, stands at 0.872 two epochs after the change (open row O3 of card ZSS).

**G18 of section 3 once more.** What set it back is not its larger sigma alone. LCS200USA delivered codes on it that were 10.8 m wrong at 05:30:00 (the gross-error screen declares them at 05:30:30). In both runs the ionosphere level that the satellite shares over all stations moved in that epoch, by 0.14 m on L1 as it is and by 0.33 m with
the keys, and the gate refused its links until that had decayed. A state that is less sure yields more to one station's error; that this is the whole of the difference is a reading, not proven. With list A on, the same hour holds 89.4 % in both runs.

## 2026-12-22: a reference satellite whose clock jumps

The anchor's test takes each system's median residual out before it judges a clock (`solve/ClockAnchor.cpp`), and a jump of the pivot moves all other clocks alike: the test cannot see it. Three cases on today's armed simulator file, a step of 1 m each (`remedy/make_la3.py`, `make_la4.py`, readings `remedy/final_la/A_*.txt`, `held_*.txt`).

| case | list A alone | with the two keys |
|---|---|---|
| the pivot G01 jumps at 04:20:00 and is lost everywhere from 04:20:30 | 26 wrong decisions against 28 in the undisturbed run; zenith delays move by 0.4 mm in the median, by 26 mm at most; the station verdict takes four healthy stations out | 0 against 0; 0.7 and 26 mm; the same four stations |
| G02 jumps at 04:42:30, the epoch in which it becomes the pivot | harmless: 0.3 mm in the median, 2 mm at most; no station taken out for it | **35 wrong decisions**, four healthy stations taken out, 2,109 link-epochs held wrong, 57 links released by the monitor in five minutes; 0.9 mm in the median, 283 mm at most, still 85 mm after 40 minutes |
| the pivot G02 jumps at an ordinary epoch, 05:00:00 | **58 wrong decisions for 28**, 4,219 link-epochs for 3,162, seven healthy stations taken out within 40 minutes, 54 links released by the monitor in five minutes; 1.1 mm in the median, 400 mm at most, over 330 mm for 35 minutes | not run: the keys act only at a change |

- **Today's engine does not answer a jump of the standing pivot, at any epoch.** The slip layer names the satellite and the size in the same epoch (`T1_if_slip sat_clock_event`, G02, 1.0004 m) and rightly keeps its links; the anchor lets a satellite with such an event go, but the pivot has no carried clock, and nobody tells the others. The built-in user moved
  by less than 1 cm in all of these runs (medians of five minutes).
- **What the keys add to it:** the four loose epochs after a change cover such a jump by accident today, and the keys give that up. On day 316 that is 64 of 2,880 epochs; on a global network none.
- **How often:** the slip layer read no satellite clock event on day 316 nor in the 16 networks of the record on eight observed days. One size, one satellite and one moment were run for each case.
- **A remedy, by reading, not built,** two places behind one key. (1) The decision that lets a jumping satellite's own clock go is made before the station rows are built (`network/state/CarryDisposition.cpp`, the last argument of `clockAnchorFoldDecide`) and asks for that satellite only; asked for the system's standing pivot as well, every clock measured against it is let
  go in that epoch, and today's gap is closed. (2) At a change, a clock event of the incoming pivot takes the change of reference back to its diagonal form (`network/solve/HandoverStransform.cpp`, the path of `sts_dense_fallback`), which refuses the keep and is today's harmless case. A jumping pivot that hands its role over in the election would come too late: the rows of the
  epoch are built before the election.

## 2026-12-22: ten young networks on observed data

The harm is shown on the simulator only, and in a network that has just started. So day 316's regional network, with list A, was started 15 minutes before each of the ten changes that a fresh start meets (`remedy/young_times.py`: a network takes the first satellite by name as pivot until it sets) and run until 90 minutes after it, as it is and with the
two keys (`runs_n316/_rap_Y15_<start>`, `_held`; engine m1222r50d, the check on). Judged by the integers of the settled 24-hour network of the same day, free of frames and of the wind-up at restarts (`remedy/observed/read_young.py`). Forecast frozen: `remedy/FORECAST_young.md`.

| reading, ten starts | forecast | as it is | with the two keys |
|---|---|---|---|
| starts with integers off that the twin does not have | 1 to 4 / 0 or 1 | **0** (one link for one epoch) | **0** (one link for three epochs) |
| links off the settled network from the change on | 3 to 30 / a third | 32 on 6 starts | the same 32 |
| the check in the four epochs after the change, lowest station, by start | 0.5 to 0.9 / 0.85 or more | 0.84 0.80 0.50 0.35 0.48 0.52 0.32 0.37 0.96 0.60 | 0.86 1.00 0.99 0.99 0.96 0.94 0.71 1.00 1.00 0.76 |
| links with an integer, first, second, third half hour after the change | up by 0 to 3 points | 59.9, 88.4, 89.1 % | 61.6, 89.7, 89.7 % |
| stations the verdict takes out | 0 to 2 | 0 | 0 |

- **The forecast was wrong on the integers: the fault did no harm in ten observed starts,** although it is there in full: the worst station states a third to a half of its honest variance in six of the ten.
- With the keys three starts stay below 0.9 (ONAB, ENTR twice): the released phase biases, open row O3 of card ZSS.
- **The 32 links are not this fault's.** Twenty differ by one cycle on both bands, the signature of the wind-up count at the start of an arc, which the reader's correction misses there. Twelve differ by (3, 4) of Galileo's E1 and E5a: ONAB to E11, E02, E10, E15, E03, E34; YONC to E25, E02; KFRC to E11; GTPS to E05, twice. They stand in both columns, and which network is
  right was not judged. The ten starts are a test bed for the screens against that pair.

**Read again on 2026-12-22 (06:50):** the twenty links that differ by one cycle on both bands were the reader's (card ZSS, the same mistake on the cut days). With the accumulators' own starts 12 links on 4 starts remain, the same in both columns, all of them by (3, 4) (`remedy/reread/young15.txt`). Compared directly, twin against twin, no held integer differs: 0 epochs with an open cycle, 914,173 link-epochs held in both (`remedy/final_la/young15_twins.txt`).

**What follows for an arming.** On observed data the keys improve the stated accuracy after a change and fix 1 to 2 points more links in the hour after it; no integer needed them. They extend a stiff carried prior over an edge without a response to a jump of the pivot, which the project's first standing invariant asks for before a field run. So the
advice is: the two keys together with the remedy of the section before this one, not before it.

## 2026-12-22: the check on round 50d's engine, and a wrong integer it cannot see

The covariance check of card ZSS (`network.trace_covariance_identity`) as merged, on m1222r50d (7d47f39e620c72e4), by the managing session's order. Kept arms with that key alone added; forecast frozen (`covid/FORECAST_d50.md`), arms `covid/make_d50.py`, readers `covid/d50_read.py`, `one_station.py`, `low95.py`. The first build is the check's own engine of 2026-12-21
(710741c, 548a7ef7e356c345; runs `runs_uszs/_rap_V1` to `_V5`).

| case | products against the kept run | what it names, stations below 0.8 |
|---|---|---|
| S2, the stop, GPS (`runs_uszs/_rap_D50_S2`) | the same bytes | the same five epochs and stations as the first build, every ratio equal to six decimals; lowest 0.445 at S05000SIM 03:01:00 |
| S1, the stop, two systems (`_rap_D50_S1`) | the same bytes | the same twelve epochs; lowest 0.360 at S24000SIM 03:00:30 |
| C1, a change of pivot in a young network, six hours (`_rap_D50_C1`; the first build ran two) | the same bytes | the same five epochs, none after 03:21:30; lowest 0.482 at S09000SIM 03:21:00 |
| the same three with the clocks held (`_ce`; C1 for two hours) | the same bytes, all three | S2 and C1 none after the event (two and three epochs before it); S1 three before the stop, the lowest of the run among them (0.369 at S02000SIM 00:35:00), and six after it, one station each: 03:01:00 S26000SIM 0.597, 03:05:00 S22000SIM 0.514, and four more up to 03:45:00 |

**The forecast for the held clocks was wrong:** nothing below 0.95 in the ten epochs after the event. S1 has four station-epochs there (0.912, 0.857, 0.597, 0.514), C1 two (0.872 and 0.893), S2 one (0.841). The six of S1 below 0.8 are no loose clocks: in five a phase bias changes its host by an unknown step (open row O3 of card ZSS); at S26000SIM the geometry-free test declares a slip that the fixture does
not have (0.047 m against 0.040 m), and the two rows of E30 cut loose keep the variance they had (open row O2).

**Day 154 with the network stop cut in and both keys of the stop's new form** (`runs_uszs/_rap_D50_n154_t`, the arm of the session that builds it, `runs_ns/_rap_NSd154_t`; as forecast not the same bytes, from 03:00:30 on, by round 50d's rule for released clocks). That form's test kept a wrong integer through the stop at URUM00CHN (G19 against the tree's G06, one cycle), and the station's zenith delay came back
1.82 m off the uncut day at a stated 0.062 m, 0.94 m at 0.015 m half an hour later. **The check does not name the station:** its ratio stays between 0.999 and 1.006 at all 130 epochs from 03:00:30 to 04:05:00, as forecast. The first epoch back, 03:00:00, is not compared. The check asks whether a step from one epoch to the next invents information; none does, the integer is wrong and the accuracy follows from it.

What sees it at once is the size of the wet delay, 1.98 m; the ring fix's own monitor releases the link after 32 minutes. On the 16 observed networks of the record (604,723 station-epochs with a stated sigma below 0.10 m, `covid/zwd_bound.txt`) a bound of 0.60 m is crossed by 7, all in the first 13 minutes after a start (GUAM on day 147, PARK on day 146), and at URUM from the first epoch back for about an
hour. Below, -0.15 m is crossed by none; -0.05 m would not do, since CAS1 and SYOG stand at -0.05 to -0.075 m for about five hours.
