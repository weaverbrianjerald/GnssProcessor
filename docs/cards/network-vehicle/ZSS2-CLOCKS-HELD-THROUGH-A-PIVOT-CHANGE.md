# ZSS2: the satellite clocks stay held through a change of the clock pivot

**STATUS**

- **id:** ZSS2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ZSS from 2026-12-22 (its file approaches the size limit): the remedy named there, as a candidate for arming. When the satellite that serves as
  a constellation's clock reference changes, the engine lets every clock of that constellation go for four epochs, although nothing has happened to a satellite, and stations then count one common doubt
  as many. With `network.clock_anchor_datum_keep` and `network.handover_stransform_dense` the carried covariance changes its reference exactly and the clocks stay held. Proved on the simulator and,
  since 2026-12-22, on sixteen real changes of pivot in one day of a regional network. Nothing is armed.
- **dates:** 2026-12-22 (day 316 for 24 hours, twice, with the covariance check and 49 users; days without a change of pivot; what an arming would touch).
- **code:** both keys exist since card SCL (2026-10-03): the exact change of reference in `network/solve/HandoverStransform.cpp`, the keep rule in `network/solve/ClockAnchor.cpp` (the block at `datum_changed`). No code was
  written for this card.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_n316` (`_rap_P316`, `_rap_P316_held`, the pair with the check on `_check`, the users `_rap_P316u_*`, `_rap_P316_heldu_*`), `runs_uszs`, `runs_zrem`. Arms, readers and
  tables: `D:/GnssProcessorSupport/gates/userside_1221/remedy/` (`make316.py`, `r316_lib.py`, `final316/`).
- **source:** the managing session's orders of 2026-12-21 and 2026-12-22 ("the one thing missing is what you name, an observed run in which it acts"); card ZSS, section "2026-12-22: the candidate".

**Outcome.** Open; a candidate for arming. On day 316 (45 Oregon stations, 24 hours, sixteen changes of pivot) the keys keep all 118 clocks held. The loss at a change goes (263 station steps of over 5 % become 30), and so
does the invented information in the epochs after it (lowest ratio of the check 0.825 becomes 0.980). No held integer differs (0 of 1,626,087 link-epochs), the held share and 49 users are unchanged. One young satellite was
fixed ten minutes later. Days without a change of pivot are unchanged. Nothing is armed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What the two keys do

The pivot of a constellation is the satellite whose clock is the reference of all others. When it sets, another takes over.

| | as it is | with the keys |
|---|---|---|
| the carried covariance changes its reference | by a diagonal rule, not exact | exactly, off-diagonal terms included (`network.handover_stransform_dense`) |
| the clocks of the constellation | let go: 0.03 m2 of noise an epoch for four epochs instead of 8.7e-7 | stay held (`network.clock_anchor_datum_keep`); each is still tested in that epoch |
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
- List A stays in force: no key of it stands aside, which the clock clone would have caused (`network.coupling_absent_update`, `network.parallel_carry_harvest`).

## 6. What is not shown

- A pivot satellite that fails: its clock jumps, then it is lost. The keep rule does not ask why the pivot left. A step of the pivot shifts all others alike, which differences do not see; one that had bent the others unequally would be kept.
- The epoch of the change itself: there the phase datum also releases some 24 satellite phase biases on the simulator, and each row takes their error as its own (card ZSS, "what the exactness table does not see"). The keys do not touch that.
- More than one regional day, and a network of more than 54 stations.

## 7. The second part of the remedy, a stop of the network

Not an arming of its own. `network.clock_anchor_recouple_epochs` 1 ends the wrong integers after a stop only where the integers from before the stop are answered (card ZSS). The rule for clocks released by the gap goes into the stop's second form.
