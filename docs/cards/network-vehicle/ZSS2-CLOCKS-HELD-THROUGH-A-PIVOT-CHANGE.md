# ZSS2: the satellite clocks stay held through a change of the clock pivot

**STATUS**

- **id:** ZSS2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ZSS from 2026-12-22 (its file approaches the size limit): the remedy named there, as a candidate for arming. When the satellite that serves as
  a constellation's clock reference changes, the engine lets every clock of that constellation go for four epochs, although nothing has happened to a satellite, and stations then count one common doubt
  as many. With `network.clock_anchor_datum_keep` and `network.handover_stransform_dense` the carried covariance changes its reference exactly and the clocks stay held. Proved on the simulator, also on
  top of list A, and on the sixteen changes of pivot of one observed day of a regional network, two systems and GPS alone. Found on the way: a clock jump of the pivot itself was answered by nothing; the answer is built, without a key (sections of 2026-12-22 to 27). Nothing is armed.
- **dates:** 2026-12-22 (day 316 for 24 hours, with two systems and with GPS alone, the covariance check, 49 users each; the two keys on top of list A; a station absent across a change; a jumping pivot; what an arming would touch); 2026-12-27 (the answer to a jump of the pivot and its proof on the files of the day; 244 receiver starts with the pair).
- **code:** both keys exist since card SCL (2026-10-03, there a part of a clock-level package that missed its own gates; the two alone passed what was read of theirs: 31 clocks kept at one change on each bed, users identical to three decimals; the half never read is in the section of 2026-12-22 on the registers): the exact change of reference in `network/solve/HandoverStransform.cpp`, the keep rule in `network/solve/ClockAnchor.cpp` (the block at `datum_changed`). No code was
  written for the pair; the answer to a jump of the pivot is `network/solve/ClockStepMove` and `network/slip/SatelliteStep`.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_n316` (`_rap_P316`, `_rap_P316_held`, the pair with the check on `_check`, the users `_rap_P316u_*`, `_rap_P316_heldu_*`), `runs_uszs`, `runs_zrem`. Arms, readers and
  tables: `D:/GnssProcessorSupport/gates/userside_1221/remedy/` (`make316.py`, `r316_lib.py`, `final316/`).
- **source:** the managing session's orders of 2026-12-21 and 2026-12-22 ("the one thing missing is what you name, an observed run in which it acts"); card ZSS, section "2026-12-22: the candidate".

**Outcome.** Open; a candidate for arming together with the answer to a clock jump, which is built. On the simulator the pair ends the wrong decisions of the two young networks that an early change of pivot spoils (28 and 17 become 0). On observed data (day 316, 45 Oregon stations: 24 hours with sixteen changes, and ten young networks) no held integer needed it and none differs; the
stated accuracy after a change becomes right (worst station 0.32 to 0.96 of its honest variance, then 0.71 to 1.00) and 1 to 2 points more links are fixed in the next hour. A clock jump of the pivot, which did more harm with the keys than without, is answered now (last section). 244 receiver starts and a satellite that is away during a change speak for the pair. On two more Oregon days it saves one satellite's pass (day 318) and loses the use of one that the control holds wrongly (day 317). With the slip mend's key beside it (`network.amb_float_drop_jump_by_signal`) it loses nothing on day 317. **Proven for an arming together with that key and on top of the answer to a clock jump; the author's question.**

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

## 2026-12-22: what the registers and older cards ask before the exact change of reference is armed

Collected by the card census (its report 05) and answered one by one.

| asked | where | answer |
|---|---|---|
| The clock as a receiver's phase sees it, in the ten epochs after a change: half of gate G7, never computed | card SCL, section 10 (this card's header said "the two alone passed theirs", which was not quite so) | **Read now, met with the two keys and missed without them** (table below) |
| The orphaned deficits at the change (2 to 94) | register `OPEN_ITEMS.md` | They belong to the smoothed phase-bias hold, which is off in all fourteen reference files |
| The walk frame's term of one epoch | the same | `network.clock_pivot_frame_q` is off in all fourteen |
| An epoch skipped right after a change | the same | By reading: the change is found again in the next epoch, and the exact form applied a second time is the identity (unit case); for that one epoch the station rows count the outgoing pivot as known. No epoch of the record was skipped after a change. Not run |
| The incoming pivot's phase biases stated 12 to 15 % too tight after a change | card CRO, 8.4 | The exact form removes it in that card's model; on real networks it is the check of section 3: worst station 0.32 to 0.96 of its honest variance as it is, 0.71 to 1.00 with the keys |
| A satellite that is away while the reference changes keeps its clock in the old reference, and nothing tests it on its return | card CRO, 8.4 and 10: "latent and unguarded", none of nine changes met it | Met by a planted case (`_rap_PK_0`, `_rap_PK_1`): every station loses G23 from 04:37:00 for ten minutes, across G01's change to G02 at 04:42:30. At its return its clock is **1.89 m** off the undisturbed run's as it is, 1.42 m after ten minutes and 1.00 m after thirty; with the two keys **9 mm**, 33 mm at most in the half hour (`night/pk.txt`) |

**The clock as the phase sees it**, the emitted clock less the ionosphere-free combination of the phase biases of its pair, each satellite's move from the last epoch before the change against the median move of its system (`remedy/phase_visible.py`, `phase_visible.txt`, `phase_visible_316.txt`; the simulator's two networks of the record and day 316's Oregon network, each as it is and with the two keys).

| | epoch of the change, median satellite and nine in ten | tenth epoch | of the ten epochs, over the 95 % of the run's other epochs |
|---|---|---|---|
| GPS, G01 to G02, as it is | 2.0 and 5.5 mm | 2.2 and 4.2 mm | 10 |
| with the two keys | **0.3 and 0.6 mm** | 1.5 and 3.0 mm | 2 |
| Galileo, E02 to E03, as it is | 1.0 and 3.1 mm | 2.4 and 5.5 mm | 10 |
| with the two keys | **0.2 and 0.5 mm** | 1.5 and 3.9 mm | 1 |
| GPS alone, as it is / with | 1.9 and 5.8 / **0.3 and 0.8 mm** | 1.9 and 4.8 / 1.3 and 3.1 mm | 10 / 0 |
| **Oregon, day 316, sixteen observed changes**, as it is | 0.1 to 1.9 and 1.1 to 6.3 mm; **16 of 16** over the 95 % of an ordinary epoch | 0.4 to 1.6 and 0.9 to 4.7 mm | 58 of 160 |
| with the two keys | 0.1 to 0.3 and 0.4 to 0.8 mm; **0 of 16** | 0.1 to 1.4 and 0.6 to 2.9 mm | 2 of 160 |

An ordinary epoch moves the median satellite by 0.2 mm and nine in ten by 0.7 to 0.8 mm at most (95 %). So today every receiver sees its satellites' clocks move by some millimetres at a change of the network's reference, and with the two keys it does not.

**Why the simulator's reference satellites leave:** E02 at 03:20:30 and G01 at 04:42:30 enter the Earth's shadow, where the simulator's files take satellites out (card OWD, O7). The field files keep a GPS satellite there since 2026-12-06. So what is left for a global network is a Galileo reference in the shadow and one that is lost, none in the record's eight mornings; in a regional network the reference sets, sixteen
times on day 316.

**Older keys near the same gap, and why they are not the answer to a step of the pivot:** `network.clock_anchor_gauge_free` (card Q3-ANCHOR-RESULTS) leaves what the clocks of a system have in common free, so they could follow a step together; the terms on the pivot in the stations' carried states would still stand against it, the clocks' common wander grew from 49 to 80 m over that card's three hours, and it was a trade
between tail and body. `network.apriori_clock_track` (card ICL) takes measured steps out of the modelled range at every epoch, and its level walked 85 to 183 mm in an hour, the lean of the readings found again here.

## 2026-12-22: a step of the pivot's clock: how small it may be, and the answer

**How small a step does harm.** One step of G02, pivot since 04:42:30, at an ordinary epoch (05:00:00), list A and the two clock keys on, nothing answering it (engine m1222r50d; forecast `pivot_event/FORECAST_dose.md`, readings `dose_read.txt`, `followed_held_*.txt`). The undisturbed twin has no wrong decision.

| step | wrong decisions after it | wrong link-epochs | largest change of a zenith delay | healthy stations taken out | links released by the monitor in five minutes | the pivot's clock follows, first epoch and after 45 minutes |
|---|---|---|---|---|---|---|
| 0.15 m | 13 | 938 | 28 mm | 0 | 9 | 0.006 and 0.078 m |
| 0.30 m | 7 | 358 | 51 mm | 2 | 26 | 0.013 and 0.161 m |
| 0.50 m | 24 | 862 | 54 mm | 3 | 57 | 0.021 and 0.247 m |
| 1.00 m | 37 | 1,496 | 405 mm | 4 | 49 | 0.042 and 0.430 m |

- **The forecast (0 to 2 wrong decisions at 0.15 m) was wrong.** The held clocks cannot follow, the pivot's phase biases do not move either (0.001 cycle), so the step goes into the pivot's own links: the monitor releases nine of them after two minutes, and 14 to 34 minutes later they are decided again one cycle higher on
  both bands. One cycle on both is 0.107 m of the ionosphere-free phase, so any step above about half of that can do it. A smallest size of the answer, set in metres, would have been wrong.
- **Today's form at a change of pivot is not clean either.** There (1 m at 04:42:30, `LA_C1_jump`) nothing wrong is decided, but the clock of the stepped satellite follows 0.50 of 1 m, still 0.63 m an hour later, and the other clocks stand up to 137 mm off among themselves (`followed_today_change.txt`): the anchored clocks are let go only after that epoch's solve.
- **A clock that goes and comes back does no harm.** G05's real clock (below) put on the pivot for 70 minutes, 135 steps, 6 cm rms, with held clocks and nothing answering it: no wrong decision, zenith delays within 9 mm (`LA_C1_held_jitter`; the forecast was 10 to 80 wrong decisions). What held clocks do not bear is a step that stays.

**What a real satellite clock does.** G05 on days 316 and 318, seen against broadcast clocks in a network that holds no clock (`runs_lap/_rap_LAm_n316_24`, `_n318_24`): thirteen named steps of 0.11 to 0.18 m in 80 and 86 minutes, all 45 stations within 2 to 5 mm. On day 316 they sum to 1.06 m while the clock stays between -0.48 and -0.96 m: it jitters by 5 to 16 cm
from epoch to epoch. Twelve GPS satellites have ordinary steps of 1.8 to 3.6 cm in 30 seconds against the broadcast clock, the others 0.2 to 0.4 cm. With the precise clock product, which the reference files use, the same day names no step at all.
**The measured step is the step of the clock.** At two midnights the precise product itself changes, and the step reader (card PCE) finds 11 and 20 satellites with steps of 2 to 10 cm. Their clocks, let go there and solved again, moved by minus the measured step with a scatter of 2.4 and 3.5 mm over 10 and 17 Galileo satellites (`step_against_clock.txt`).

**Forms that were left.**

| form | why it was left |
|---|---|
| every clock measured against the pivot is let go (the remedy named above; built, branch `net/pivot-clock-event-2026-12-22`) | read, not run: thirty clocks let go one by one resist a step they share thirty times as strongly as one clock resists its own; a parked satellite comes back held at the old level; every user gets a mark on every satellite |
| the same from a smallest size on | excluded by the table above |
| the value the pivot is pinned at moves by each step the slip layer names (engine `stepmove1222`) | right for a single step; a clock that jitters has its largest steps named and not the ones that bring it back: 12 wrong decisions, 102 link-epochs, a zenith delay 36 mm off, where nothing answering it gives none and 9 mm (`read_sm_jitter.txt`) |
| from the first large step on, every step is added up for good | read at the desk: the readings lean to one side with the stations' wet delays. Of 219 satellite passes with a quiet clock the readings of five hours add up to 131 mm in the median and 446 mm at most (`lean_table.txt`); a least-squares reading leans as much (`lean_desk.txt`) |
| any satellite's large step moves its clock, named by the slip layer or not | outside the order: it moves 11 and 20 stiff clocks at the two midnights. They are moved when `network.clock_anchor_step_release` names them |

**Not checked:** broadcast clocks as the a priori; the test is derived, its check is on the precise product.

**The answer** (`network/solve/ClockStepMove.hpp`, branch `net/clock-step-move-2026-12-22`, commit 5ac8a72 (code) on int b306dd8; no key):

- **The pivot.** Its first large step, more than its own noise allows (below) and borne out by three quarters of its stations, moves the value it is pinned at, and every carried reference to its clock with it. From then on every step of it is added up, and the value moves again when a step is large or their sum is more than their noise added up. After ten epochs without a large step it has settled.
  The other clocks stay held, and no station row sees the step.
- **Another satellite** that the slip layer names is let go as before; now its carried value moves by the measured step first.
- **Each clock is read over the span its value stands for:** from its own last reading on, by the station chains whose phase differences run from that epoch, ordinary and reference stations together. A late reading is left where the other clocks were loose in an epoch it runs over (after a change of pivot, for one): they have taken the step. Nothing is read across more than the anchor's longest gap, 120 s: after a stop the phases have changed by whole cycles of the wind-up as well.
- **What a step is.** No fixed size (the managing session's words of 14:51 and 15:28). The noise of a reading is the root of two estimated variances: that of the satellite's last readings, 60 at most, and that of this one, from its own stations. The reading over it follows Student's t with the degrees of freedom of such a sum (Welch and Satterthwaite; the number of earlier readings at most), and it is a step beyond one false step in 100 days over the network's pivots, one named constant (`kClockStepFalsePerDay`).
  Checked, not fitted: of 587,253 ordinary readings of eighteen networks 0.4 % are beyond the curve's 5 % level, 0.04 % beyond 1 %, 0.002 % beyond 0.1 %; at the level used one reaches its bar, by a tenth of a millimetre, at a satellite that is no pivot (`step_derived4.py`, `who_over.py`).
- **What it finds:**

  | stations that see the satellite | bar, median | 95 % of the readings need less than |
  |---|---|---|
  | ten and more | 14 mm | 29 mm |
  | seven to nine | 24 mm | 61 mm |
  | five or six | 40 mm | 159 mm |

  Of the 31 steps of 2 cm and more at the two midnights 25 are found. Harm begins at half a cycle on both bands, 54 mm, so with five or six stations a step that does harm can be missed; then it stays in the pivot's links as without this answer.
- **Against the fixed 2 cm it replaces:** at the midnight 144 to 145 the Galileo pivot E02 (-14.2 mm, bar 9.4, 22 stations) is now answered, and the GPS pivot G01 (+16.7 mm, bar 24.9, 12 stations) is left, as before. Both are far under 54 mm.
- **The users.** Their phases took the step too, so the emitter's four continuity tests and the clock's own jump test (1.5 m) read across it, and no clock mark is written for a clock that was moved. In the reference files such a mark steps the satellite's code and phase counters as well (table of the midnights).
- **Where it applies.** It is a part of the clock anchor: in all fourteen reference files; not in the frozen and BeiDou lineages (their phase-bias hold would carry the step on), nor with a state snapshot, broadcast clocks with the re-level (`brdc_rts`) or the tracked a priori. A run says at its end how often its pivots were read, or why the answer is off.
- **Eleven readings by independent readers** found, among others: a record kept for an absent constellation that changed a run without any step; a late reading left or applied by a count of readings and not by the clocks' own state; a noise of nothing where few stations or chains read; the terms of the stations' carried positions (list A) outside the list of carried references; a pinned value lost when a constellation is absent for one epoch; a step applied a second time by stations back from an absence; a following that never ended; a mark that steps every counter. All mended, each with a unit case.

**Its runs on the files armed today** (2026-12-27, int b306dd8, the rows of rerun E as undisturbed twins; "int" is engine m1223r50h, "with" the offered branch, engine clockstep1227, 1ba811590a797c75; forecast frozen first: `FORECAST_r51.md`, 369ab5c10e2f52cb as first written). The clock pair is off, as in every file. Wrong decisions are the ring fix's own truth audit over the whole run.

| planted in the simulator | int | with the answer |
|---|---|---|
| the pivot G02 steps by 1 m at 05:00:00 | 85 wrong decisions, 5,942 wrong link-epochs; 16 of 60 stations opened wrongly by the earthquake response; a wet delay 232 mm off | **0**; 0; 1.6 mm |
| the same, GPS alone | 84, 8,455; response not armed; 584 mm | **0**; 0.1 mm |
| the same, 0.15 m | 21, 1,829; 12 opened; 27 mm | **0**; 0; 1.6 mm |
| 1 m in the epoch in which G02 takes the role | 0; 0 opened; 4.3 mm | 0; 0; 0.3 mm |
| the same at E03's change | 0; 0 opened | 0; 0; 0.1 mm |
| G02 goes and comes back, 135 steps in 70 minutes, 6 cm rms | 0; 6 opened; 22 mm | 0; **0**; 9.7 mm |
| an ordinary satellite, G29, 0.5 m | known from 2026-12-22: 0 wrong, its code and phase counters step | 0; 0; 0.0 mm, no counter |

| nothing planted | |
|---|---|
| simulator, two systems (GE14) | the same bytes in all 43 products and CSV files |
| 2026 day 145, GPS alone (BA14) | the same bytes in all 40 |
| 2026 day 146, two systems (GE14) | the same bytes in all 43 |
| Oregon, day 316, 24 hours, sixteen changes of the pivot (2026-12-22, engine clockstep1222c) | the same bytes in all 40 |
| up to the step, the planted run of 1 m | the same products for all 538 epochs |

**The daily clock file changes** (midnights 144 to 145 and 143 to 144, files of today): 26 and 26 stations are opened wrongly with and without the answer, which is a matter of the other satellites' steps (card PCE, section 15). On the first night the Galileo pivot E02 has stepped by 14.5 mm (its bar 9): its value moves, the built-in receiver's jump is 19.1 mm in place of 23.6, its error in the hour after 11.8 mm in place of 7.5 (3D median), no held integer differs. That error is the one receiver's: fifteen receivers over this midnight on both networks (`pivot_event/FORECAST_mid_users.md`, `night/mid_pairs.txt`; a sixteenth, SCRZ, has no data at the midnight): in the hour after, the 3D error differs by -0.2 mm in the median, seven are worse at all, and only WTZZ by more than 3 mm; the held satellites are equal in number. On the second no pivot steps, and all 43 files are the same bytes.

**On the clock pair** (2026-12-22, engine clockstep1222c, files of that day): the same planted steps give 0 wrong decisions with the pair on, where int gives 62 in the epoch of a change; a planted earthquake of 20 stations opens the same 19 stations with and without the answer, and no clock is moved.

**What it does not cover:** a step within its noise (the table above) or of a satellite read by fewer than five stations (G01 falls to three or four for some minutes on three of five observed days while it is the reference, card DHH; the run's last line now counts such epochs), one at a satellite's first reading, a late reading over an epoch in which up to half of the clocks were loose, one common to a constellation, a slow drift of the pivot against its a priori, and another satellite's step that nothing names. It reads phases only: an event that moves a satellite's phase at every station and leaves its code (none is known in the record) is taken for its clock. The size of a step is not on the wire: at a change of pivot in the same epoch or the next, a user's own test of that change still restarts the stepped satellite's ambiguities.

**State of the keys, 2026-12-27.**

| key | state | next step |
|---|---|---|
| `network.handover_stransform_dense`, `network.clock_anchor_datum_keep` | **the author's question; the last section.** What speaks for them: The simulator's 244 receiver starts (forecast `remedy/FORECAST_starts122.md`): from the second hour on every start within 0.5 mm, the first lasting fix at the same epoch in 242, one 26 minutes sooner, one half a minute later; Oregon's day 316 with GPS alone on the keys of 2026-12-22: integers equal, no fewer links fixed in the first four hours, 0.09 points fewer over the day | armed together after the answer is merged (`gates/userside_1221/ARM_READY_pair.md`) |
| `network.clock_anchor_step_release` | leave off: at the third of three midnights 25 of 52 stations are opened wrongly with it as without (card PCE, section 15) | the third midnight's screen, then a bar for both |

**A sign nothing reads today: the size of a wet delay.** Desk only, ordered on 2026-12-22. A wrong start puts a station's wet delay metres away with a stated sigma of centimetres (1.98 m at the station of the section on round 50d's engine), and no check looks at the value itself. A bound of 0.60 m would be crossed by 7 of the record's 604,723 station-epochs, all within 13 minutes of a start, but it is a fixed size. A test without one compares the station's wet delay in the same epoch with what the other stations say at its place: a robust plane of the wet delays
over the stations' heights and latitudes, its residual over the root of two estimated variances (the scatter of the other stations about the plane, and the station's own stated variance), Student's t with the degrees of freedom of that sum, at one false name in a stated number of days over all stations. Read on three of the record's days (54 stations, every half hour from the second hour on, `zwd_scatter.py`; the surface is an exponential in height and latitude): 5 to 7 cm off it in 68 % of the readings, 17 cm at most, and the farthest station never beyond 2.9 robust scatters. At one false name in 100 days
over the stations the bar is about six scatters, 0.35 to 0.4 m, so the 1.98 m stands far beyond it and an error of 20 cm is not told apart from weather. What a named station should get (its wet delay opened, its integers
since the start let go) is a mend of its own. Not built.

**Next for the test of a step (desk, 2026-12-27, `moderated.py`, not built).** The standard error of a reading comes from its own few stations alone, and with five to nine of them the Student quantile makes the bar 24 to 40 mm in the median and up to 160 mm. All satellites' stations scatter alike, so the usual remedy is a moderated variance: the reading's own, weighted with the pool's by their degrees of freedom, the pool's weight (11 degrees of freedom here) read from the spread of the satellites' variances. On three midnights and ten networks:

| | as built | moderated |
|---|---|---|
| steps of 20 mm and more found at three midnights | 38 of 50 | 48 of 50 |
| bar with five or six stations, median and 95 % | 40 and 164 mm | 21 and 29 mm |
| with seven to nine | 24 and 61 mm | 17 and 23 mm |
| ordinary readings beyond the 0.1 % level | 0.002 % | 0.0007 % |

Among those left out today is Galileo's pivot E02 at the midnight 145 to 146 (+40 to +55 mm by the two readings, seven stations).

## 2026-12-27: the pair on Oregon days 317 and 318: one satellite's pass saved, the use of one lost

**Oregon day 317, two systems, 24 hours, read on 2026-12-27** (`runs_rl/_rap_K_n317_24` with the two keys against `_rap_LCK_n317_24`, engine m1222r50d, before the answer to a clock jump; nothing else differs; sixteen changes of the reference). Tools and outputs `gates/userside_1221/g12/`.

- **One satellite's pass differs, and the raw observations speak against the control** (`gates/userside_1221/g08/PAGE_G08.md`, one method of the sessions userside and regional-loss). G08 rises at 09:50. In the control it is held at 44 stations from 10:50 on, one wide-lane cycle off its tree link at P446 at every station that could be read (16 of 16). With the pair it is held at almost none from 10:35 to 13:10. From 11:44 on up to nine links at a time, eleven stations in all, are held at fractions of 0.15 to 0.20 with a stated sigma of 0.04, and they differ from the control's by (4, 5) cycles, 5 cm in the ionosphere-free range. Against the raw observations these are the right ones (10 of 10 stations read), and the control's, which differ by (4, 5), are wrong: free of frames one wrong link at the least, P446's. One link of the pair's run is wrong, P154 from 10:33 to 11:07, with the control's integer. Every other integer equals the control's, in both systems. Held share of the GPS links over hours 2 to 24: 1.34 points lower.
- **No change of the reference is near.** The last one was at 09:22:30. Until 10:15 the two runs agree on G08's common fraction to 0.001 cycle (+0.35, beyond the bound of 0.20). Then the control accepts a few links just under the bound, which pull the satellite in; the run with the pair misses them. The satellite hangs on the network by one link, at P446, and its stated sigma does not hold what is common to all its links. Day 318 shows the same without the pair (G12, `g12/PAGE_G12.md`).
- **Receivers:** seven, started at 10:00 on either network. 3D error in the second hour +0.1 mm in the median, from 12:00 to 13:30 +1.4; the worst is UKIA, 11.8 to 18.0 mm. They hold one satellite fewer.
- **The cause is a slip, not the clocks** (regional-loss): G08 slips at RSBG at 10:01:00 and an old level stays, in both runs; one epoch later the G08 links of the 33 other stations step together by -10.77 cycles, with the slip mend's key by 0.00. With the slip mend's key (`network.amb_float_drop_jump_by_signal`) and without the pair, `runs_um/_rap_US_n317_24`, half of the stations hold G08 from 10:18:30 on, rightly.
- **What it says about the pair:** no wrong decision of its own. It loses the use of one satellite for two and a half hours. The run that decides this day is the slip mend's key with the pair against the key alone.
- **Withdrawn:** an earlier text of this section (commit dfcf9b0) said that the control holds G08 rightly and the pair wrongly. It took the control's links' agreement with each other for evidence.

**Oregon day 318, two systems, 00:00 to 06:30, the pair added to the kept run** (`runs_uszs/_rap_G12_USpair` against `runs_bs/_rap_US_n318_24`, the kept run's own engine; forecast frozen, `g12/FORECAST_pair.md`). Here the pair saves a pass.

- G12 has risen 24 minutes before the reference changes at 00:48:00. As armed, all nine GPS clocks are let go, G12's floats step in common by 0.20 cycle, and G12 stands 0.27 to 0.33 cycle off at all 44 stations to the end of its pass at 06:07, held at none.
- With the pair no clock is let go. G12 is held at 30 stations at 01:00 and at 43 at 01:10, and to the end of its pass.
- Every other integer equals the control's. G12's equal those of `_rap_U0_n318_24`, the other kept run, in which G12 recovers by itself at 01:32.
- Up to the change the products are the same bytes.

The session regional-loss found the same case with runs of its own (`runs_rl/_rap_HC_n318_8`, `_rap_HK_n318_8`, eight hours, positions held, the slip mend's key on): 0 of 386,761 held integers differ free of frames, GPS links with an integer rise from 71.6 to 78.5 % to 86.7 to 90.6 % in hours 2 to 6 (the tree not counted), 23 clocks kept and none refused.

**The two days together:** day 318 is an observed case in which held integers need the pair. On day 317 it holds no satellite wrongly for longer than the control does, and loses the use of one.

**State at that point:** not ready; day 317 with the slip mend's key was missing. It follows.

## 2026-12-27: the pair with the slip mend's key, and the record's rows

**Oregon day 317, 14 hours, the slip mend's key with the pair against the key alone** (the session regional-loss, `runs_rl/_rap_HS_n317_14` against `runs_um/_rap_US_n317_24`, engine 77b00f21; forecast frozen before). The pair loses nothing: G08 is held at 44 of 44 stations at 10:45 and right against the raw observations, at five stations by its reader and at 16 of 16 by this card's (-0.12 to +0.14 cycle of the wide lane). 0 of 721,930 held integers differ. 60 clocks kept, none let go. The engine with the answer to a clock jump gives the same bytes (`_rap_HT_n317_14`).

**Oregon day 318, the pair on the kept run without the slip mend's key** (`runs_uszs/_rap_G12_U0pair` against `runs_bs/_rap_U0_n318_24`): G12 is held at 39 stations at 01:00; without the pair it recovers by itself from 01:32 on. 0 of 844,996 link-epochs held in both differ.

**The two rows of the record that an arming moves** (`runs_uszs/_rap_PR_{GE14,BA14}_sim`, engine clockstep1227, forecast frozen, `gates/userside_1221/g08/FORECAST_rows.md`), all as forecast:

| | two systems | GPS alone |
|---|---|---|
| truth audit, held link-epochs right / wrong | 406,653 / 0 (406,710 / 0 without) | 216,175 / 0 (216,000 / 0) |
| clocks let go at a change of the pivot | 0 in place of 55 | 0 in place of 31 |
| products the same up to | 03:20:30 | 04:42:30 |
| built-in receiver, median by hour | within 0.1 mm | within 0.2 mm |

**The pivot jumps by 1 m as it takes the role,** with the pair, the slip mend's key and the tested edges (regional-loss, clockstep1227): 0 wrong decisions, no station opened.

**Two conditions for an arming:** on top of the answer to a clock jump (62 wrong decisions without it), and together with the slip mend's key (without it the use of G08 is lost on day 317). An arming moves two tokens of the saved state's fingerprint, `stsdense:1` and `ctakeep:1`, and with them the pins `SnapshotFingerprintPins.FieldGolden` and `SimGolden`. Second reader: regional-loss, agree.

**The pivot jumps by 1 m at an ordinary epoch,** with the pair, on engine m1227r51 (`_rap_PR_step`): 0 wrong decisions, 0 wrong of 406,661 held link-epochs, no station opened, wet delays within 1.6 mm.

**Receivers on observed days.** Seven Oregon receivers a day, three and a half hours each, on the network with the slip mend's key alone and on the one with the pair added (engine m1227r51, `runs_uszs/_rap_PRu_{none,pair}_*`, forecast `g08/FORECAST_last.md` frozen before):

| | day 317, from 10:00 | day 318, from 02:00 |
|---|---|---|
| what differs between the networks | no integer | G12, held only with the pair |
| satellites held by the receivers | equal at five, 0.01 to 0.02 more at two, 1.9 more at OAKR | **one more at all seven** |
| difference of the 3D error, median of the receivers, by hour | -0.2, 0.0, -0.4, -0.4 mm | -0.1, +0.2, +0.2, +0.5 mm |
| best receiver after the first hour | UKIA, -0.9 mm (OAKR left out, below) | MCSO, 12.4 to 8.4 mm in the last half hour |
| worst receiver after the first hour | MCSO, +1.0 mm | **COND, 23.8 to 29.2 mm in the last half hour** |

The bar frozen before the runs counts a receiver that is worse by more than 5 mm after its first hour against the pair. **COND crosses it by 0.4 mm in one half hour** (05:00 to 05:30); the bar for the median (2 mm) is far from met. Read closer: east and north stay within 1.5 mm at all seven. In that half hour the additional satellite moves the heights by -6.1 to +2.8 mm, nearer to the known height at some receivers and farther at others (TDLS +4.7 mm in 3D, CABL -2.7). From 03:00 on the mean over receivers and hours is -0.7 mm in height. I read this as what one more satellite does to a height, not as an error of the pair, but it is my reading: seven receivers on one day.

**regional-loss, 2026-12-27, 05:20: agree stands.** "The bar is missed by 0.4 mm and stays on record; the shift is 0.4 of what one more satellite may do in that half hour, so it shows no harm and no gain." By its own reading one more satellite may move COND's height by 10.0 mm (one sigma, from the two stated accuracies) in that half hour; over all 33 half hours the shifts are 0.45 of that sigma in the rms, 1.60 at most. The bar of 5 mm did not allow for the half hour being weak for every receiver. G12's wide lane agrees with the raw observations at 44 of 44 stations. The gain of day 318 is in the network, not at these receivers.

**OAKR on day 317 is no gain of the pair,** although its second hour goes from 224 to 13 mm: the two networks hold the same integers there. Without the pair OAKR takes two satellites early and its height runs off; with it, it takes none until later. One early decision tipped, and it could tip the other way.

## 2026-12-27: a clock step in an epoch without a stored solution (round 51)

The answer to a clock jump beside card WEP's hand-over of clock events, which the two sessions had only read together. Simulator row GE14_sim_6, one planted epoch without a stored solution at 05:00:00, engine m1227r51 (`runs_uszs/_rap_R51_W0` to `_W3`; forecast frozen, `pivot_event/FORECAST_withheld.md`), all as forecast:

| planted | wrong decisions | wrong held link-epochs | wet delays against W0 |
|---|---|---|---|
| W0: the withheld epoch alone | 0 | 0 of 406,014 | |
| W1: the pivot G02 jumps by 1 m, withheld at the sigma0 exit | 0 | 0 of 406,009 | 1.6 mm at most |
| W2: the same at the rank gate | 0 | 0 of 406,009 | 1.6 mm |
| W3: an ordinary satellite, G29, 0.5 m, at the rank gate | 0 | 0 of 406,014 | 0.0 mm |

In W3 the value moves once, in the withheld epoch; in the next one the owed event lets the clock go (`cta_decouple`, `moved=1`), nothing moves again, and no counter on the wire steps. Not covered: observed data, several such epochs in a row, the other three exits.

## 2026-12-27: a satellite that hangs on one tree link (found on the way, no build)

A satellite that has just risen is tied to the network by one tree link, and every other link's fraction is measured against it. Two things came of it on Oregon days 316 to 318:

- **All links of a satellite stand off the integers together** after some events, agree with each other and are refused, although their stated sigma is small. Counted (`gates/userside_1221/shared/PAGE_SHARED_LEVEL.md`): one case on the record's eight mornings (G04, day 146), E33 on Oregon day 317, G12 on day 318, none on day 316. The slip mend's key removes the one, the clock pair the other. On ordinary days the stated sigma holds the shared part (95 % within 1.3 sigma); in the three cases it is exceeded 6 to 16 times, because the event raises no variance.
- **Which side is wrong is no question:** a shift that all links share is a frame. On day 317, against the slip mend's run and free of G08's frame, 41 of its 44 links in the control are right, and the tree link at P446 is one of the three that are not. A rule that hangs the satellite on another station exists, `network.ring_fix.reattach` (card NRF, part 12), parked by the author.
- **ONAB adds an offset of its own.** The 15 satellites that rose on ONAB's link alone on days 317 and 318, GPS and Galileo, start +0.141 cycle of the narrow lane off in the mean (scatter 0.071, 14 of 15 positive); the 147 at all other stations +0.014 (scatter 0.099). On day 316, not used to find it, +0.075 (8 cases). Its coordinates agree with GipsyX to 1 mm. The stations' height differences fitted days 317 and 318 and failed on day 316. **The cause is open.** Tools: `gates/userside_1221/g12/risers2.py`, `by_station.py`.

**State:** the pair is the author's question. The single tree link is on the list of faults found and not mended.

## 2026-12-27: the pair armed in the 14 reference files

By the managing session on the author's word of the morning, "adopt everything that is helpful". Both keys, with the slip mend's key and the answer to a clock jump beside them. Forecast for the record's rerun: `gates/userside_1221/ARM_pair_integ.md`, section 5. What comes later stands in a second file.
