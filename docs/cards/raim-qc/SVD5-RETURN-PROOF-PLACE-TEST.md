# SVD5: a station is moved only when one epoch's own phases say that it has moved (continuation of card SVD4)

**STATUS**

- **id:** SVD5
- **topic:** raim-qc
- **status:** open
- **summary:** The proof of a station's return moved two stations by 22 mm although their coordinates were right: its receiver states
  2 mm from an hour of epochs taken as independent, so every offset over 2 cm counts as a move. New behind a key, default off: such
  an offset is taken only when one epoch's own held phases say "moved" in an F test at 0.1 %, with the receiver clocks, the
  wet delay, its two gradients and the height free and the size of the error taken from the same epoch.
- **dates in the text:** 2026-12-28
- **knobs / posture:** `network.station_verdict_place_test`, loader default off; ARMED since 2026-12-28 in the seven GPS and Galileo reference files, beside `network.station_verdict_return`.
- **code:** `network/qc/StationPlaceTest` (the test), `stationPlaceProven` in `network/qc/StationReturnChecks` (its place in the return),
  `ConsumerSatRow::PhaseMisfit` (the receiver's phases against its model).
- **run dirs:** `D:/GnssProcessorSupport/runs_ruleK/still/` (the desk's receivers), `D:/GnssProcessorSupport/runs_ruleK/place/` (the planted moves).
- **source:** the managing session's order of 2026-12-28, on two finds of that night: SOLO00SLB by regional-loss and cards-census (GPS L5 networks),
  DJIG00DJI by the count over all whole-day runs (`gates/ruleK_1227/adoptions.py`). Gate folder `D:/GnssProcessorSupport/gates/ruleK_1227/proof_place/`,
  its forecast frozen before the first run (`FORECAST_2.md`, sha256[:16] dc2428638dda1ebf, in place of `FORECAST.md`, 249290d48af7795d).

**Outcome.** Built, default off, every bar of its frozen forecast met on 2026-12-28 (section 3). Without the key SOLO00SLB and DJIG00DJI are moved by 22 mm again;
with it both come back at their right place 54 and 30 minutes later. Of 36 stations whose coordinate was made wrong by 3 to 10 cm, 26 are found within three hours, 18 of them at once, none comes back at
its old place, 10 stay out (7 on the simulator, 3 of 3 cm on observed days). Without the key all 36 are found at the first settle: that is the price. No gain in the
links is shown. **After the second reading the test is asked only for offsets under 4 cm** (section 4). With that all 24 moves of 5 and 10 cm are found at the epoch of the run without the key
(section 5). In the earthquake with today's file nothing differs. In the harsher form without the group response one frozen bar is missed at one station: the moved stations have shifted the network, and against it a move of 62 mm
settles 35 mm off. The second reader says yes to arming; the managing session has ruled that the missed bar does not stand in the way and stays written as a miss (section 6). It is merged switched off with round 56 and
then armed in the two-system files. The record's ten two-system runs with the key on equal rerun J (section 7); there the test read "moved" at one station at rest, without effect.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

A station the verdict took out is processed by its own still receiver (card SVD, build 2). Once that has settled, an offset of more than
20 mm across and three stated sigmas replaces the held coordinate. The receiver states 2 mm. Over 41 settled proofs of whole days the offset
is 6.3 mm in the middle and 14.1 mm at 90 %, 3.5 stated sigmas in the middle where 1.2 are due. So the sigmas never decide, and
the 20 mm stand about three of the true ones from zero.

In 80 whole-day runs of ten network forms the return moved a station three times, two different cases, and each time the held
coordinate was right to a few millimeters on other days:

| station | network | moved | what the data were |
|---|---|---|---|
| SOLO00SLB, day 145, 16:26 | GPS L5, two forms | 21.9 mm south | 16 held satellites that alone, at that epoch, say 20 mm east and 7 mm south with sigmas of 17 and 21 mm (section 3) |
| DJIG00DJI, day 154, 10:50 | with BeiDou | 22.1 mm north-east | 20 held satellites that do show 20 mm north, and an hour later 4 to 8 mm: air that was slanted for a while |

Today's reference files carry the same rule. None of their eight whole days had such a case.

## 2. The test

One epoch, the satellites whose integers are held on two bands, their phases without the ionosphere. Let SSE_0 be the weighted sum of squares at
the held coordinate, SSE_1 the one with the east and north of the place free. Free in both: a receiver clock for each constellation, the wet delay, its two
gradients and the height, because each of them can look like a move. The chance of so large a gain at the held coordinate is
(SSE_1 / SSE_0)^(dof / 2), the tail of F(2, dof). The size of the errors is not stated: it is the epoch's own. Level 0.1 %.

A settled proof past the floors is taken only on that word. Without it the proof goes on (event `sta_place_test`, action `prove`) and is read again after 60
epochs, so that each reading has data of its own; at most five fit before the settle limit. An offset that falls back under the floors returns
the station at its held coordinate, as before. With too few satellites the test says nothing and is asked again at the next epoch. At a proof that settles
under the floors the test is read too and its chance written into the return's event, without a part in the decision.

**The price at a small real move** (second reading, cards-census, `gates/full_network_1227/signals/place_reading/READING_place_test.md`): while the proof waits, its
offset can fall under the floor, and a station that has moved comes back at its old place. At the desk 15 % at 25 mm, 6 % at 30 mm, 2 % at 35 mm, none from
40 mm on. Without the key it is moved at once.

**The level** is one reading's. Over the eleven station days 1.1 % of the proofs would hold a reading under it within five; a retry starts five new ones. Only four
or five of those days were disturbed.

**Why the still receiver is fooled:** it has gradient states, but stiff ones (1 mm at the start, 0.13 mm in an hour), and what they cannot take goes into its place.
That is the likely cause at DJIG00DJI; not shown.

**How the form was chosen** (eleven station days at rest on the networks' products, days 145 and 154, engine m1227r53, receivers with their phase-colour state off;
`null1.csv`, `tab.py`):

| form | under the 0.1 % level at rest | a planted 5 cm found at one reading |
|---|---|---|
| one epoch, no gradients | 1.8 % | 77 % |
| **one epoch, gradients free** | **0.28 %** (7 of 2,484) | 40 % |
| half an hour, spread from the satellites' sums | 4.3 % | 73 % |
| half an hour, spread by leaving out one satellite at a time | 1.2 % | 54 % |

The chosen form's true level is about three times the stated one. A planted move is found at the first reading / within five: 2 cm 7 / 25 %, 3 cm 18 / 48 %,
5 cm 39 / 67 %, 10 cm 63 / 84 %, 50 cm 83 / 95 % (`five.py`). Stations with few satellites take longest.

Both wrong cases were known when the form was chosen, so their desk values prove nothing: SOLO00SLB 10 to 50 %, DJIG00DJI 0.5 % at 11:40 and 2 to 47 % after it.
(The desk's receivers ran without the phase-colour state and held six satellites at SOLO00SLB where the engine holds 16; the first text of section 1 took the six for the engine's.)
The planted moves and the two cases against their controls are the proof (`FORECAST_2.md`).

## 3. 2026-12-28: the deciding runs

By `FORECAST_2.md` (dc2428638dda1ebf), frozen before the first of them. Engines: here gnss_processor_place1.exe (2fbf4a616fdfc9a0, fb7d67b); on the cluster fb7d67b, and b2d0359 (the same with the GPS L5 mends, fca3892).
The tip after fb7d67b moves one refusal in the loader and texts, nothing the runs use; its build passes 105 of 105 named cases.

| bar | result |
|---|---|
| 1. key off = round 54 (day 146, twelve planted removals, 4.2 h) | **met:** products, adopted table, events, ring fix, positions, wet delays and the user's traces equal to the byte; twelve adoptions in it |
| 2. today's network, day 145, whole day, on = off | **met:** products and ring fix equal to the byte, 0 readings past the floors |
| 3. SOLO00SLB, day 145, GPS L5, whole day | **met.** Control: moved 21.9 mm at 16:26:30, as before. Key on: chance 36 %, back at the held place at 17:20:30, 11.5 mm off |
| 4. DJIG00DJI, day 154, BeiDou, whole day | **met.** Control: moved 22.1 mm at 10:50:30. Key on: chance 5.0 %, back at the held place at 11:20:00, 19.9 mm off, a hair under the floor |
| 5. planted moves, found with the key on of those found without it | **met:** 10 cm 11 of 12 (bar 7), 5 cm 10 of 12 (bar 5), 3 cm 5 of 12; back at the old place 0 |
| 5b. the epoch's own move within 3 sigmas of the planted one where the test says "moved" | **met:** 24 of 26 |

**Planted moves by bed** (found with the key on / without it):

| | 3 cm | 5 cm | 10 cm |
|---|---|---|---|
| day 146 | 2 / 4 | 4 / 4 | 4 / 4 |
| day 153 | 3 / 4 | 4 / 4 | 4 / 4 |
| simulator | 0 / 4 | 2 / 4 | 3 / 4 |

18 of the 26 are found at the first reading, the others 30 to 90 minutes later. On the simulator the proofs settle an hour later than on observed days, so only one to three readings fit, and the epochs' error is larger (0.6 of the stated one in the middle for 0.3 to 0.4).

**The null on real proofs:** nine returns at the held place in the three key-on runs of the cluster, eight readings, none under the level (0.058, 0.071, 0.11 and larger); one had six satellites and no reading.

**The links** (`links.txt`, `frames.txt`): no integer differs in either pair (two at DJIG00DJI stand a whole turn of the wind-up apart). The forecast that fewer links stand off their phase at SOLO00SLB is **missed**: 54 link-minutes
for 48 after 16:26. Over all other stations 943 for 893 with L5 and 1,474 for 1,480 with BeiDou. Of the 30 holds contradicted in one run of a pair only, 29 are the same integer in the other, a little above or
below the limit (`pairs.py`). So neither a gain nor a harm in the links is shown. The gain is the coordinate: 22 mm wrong to the end of the run, and in the station memory of a service that restarts.

## 4. 2026-12-28: the second reading of the runs, and the test asked only under 4 cm

cards-census read the runs again with its own scripts (`gates/full_network_1227/signals/place_reading/READING_place_runs.md`): the same numbers, and a no to arming as it stood. Three points.

**The price was larger than section 3 says.** A proof that ends unsettled is thrown away with its receiver. The next try starts 2 hours later, then 4, then 8, each with up to three hours of proof; after the third failed retry,
26 hours after the start, the station is out until an operator acts (`network.station_verdict_retry_s` 7200 in the reference files, no daily try). On the simulator the first settle comes 105 to 173 minutes after the start,
so one to three readings are left: a station 10 cm off had one, with four degrees of freedom. An earthquake looks like that.

**So the test is asked only for a settled offset under 4 cm** (`kStationPlaceAskedUnderM`, twice the floor of "moved"); from there on the proof is adopted at once, as without the key. Of 70 settled proofs of stations at rest on 23 station days
the largest stood 22.1 mm off, of the 36 planted ones the largest error is 13.5 mm. The number is a constant and was chosen after the runs were seen; 3.0 and 3.5 cm give the same for the 5 and 10 cm moves. Against it stands one
receiver, CUSV00THA on day 153, that was 9.9 cm off for a while with its proof unsettled by the other bars. What remains of the price is a real move of 2 to 4 cm.

**DJIG00DJI at 19.9 mm is no near miss:** a waiting proof returns at the first epoch under the floor, so an offset that falls slowly always returns a hair below it. The epoch itself gave 46 % there.

An unread test now writes "unread" and a far one "far" into the event, where a chance of 1 stood before.

Forecast of the runs to come, frozen before the build: `FORECAST_3.md` (2a9c5bf1e8968688): the planted moves again, and the known earthquake of 20 stations with the data moving, with today's file and without the group response, which otherwise opens the
moved stations inside the network and leaves the return nothing to do.

## 5. 2026-12-28: the runs of the changed form: planted moves met, one bar of the earthquake missed

By `FORECAST_3.md` (2a9c5bf1e8968688). Cluster, dcd5117 on 95f6162 (Linux engine 7064cd0e31c700ae), `gates/hpc_1227/place_test_3/`; the runs without the key and with the test always asked are section 3's.

| bar | result |
|---|---|
| 1. moves of 5 and 10 cm adopted at the epoch of the run without the key | **met, 24 of 24** |
| 1b. moves of 3 cm: 5 of 12 found, none back at its old place | **met, 5 and 0** |
| 3A. the known earthquake, 20 stations, today's file | **met:** products, ring fix and events equal to the byte. 19 stations opened inside the network, none out, 0 wrong of 417,831 held link-epochs; the test is never asked |
| 3B. without the group response: no station moved by 4 cm or more later than without the key | **missed at 1 of 11:** S32000SIM |
| 3B. no more wrong integers | **met:** 3,299 in both, half hour by half hour the same |

(3B was made as `QC_*`: the loader refuses the fourth route, `network.station_open_move`, without the group response, so both were switched off.)

**The miss.** S32000SIM moved by 62 mm (51 west, 35 south). Its proof settled at 05:21:30 only 35 mm off, so under 4 cm: asked, 1.5 %, and again at 05:51:30, 0.16 %. The run ended with it still out. The limit reads where the proof settled and not how far
the station moved.

**What the run without the key does with it:** it brings S32000SIM back 29 mm beside its true place. All six proofs that settled in this form stand 17 to 32 mm beside the truth, short of the move. The epoch alone said 44 west and 47 south, then 51 and 20, nearer the
truth than the settled place both times, but with sigmas of 8 to 22 mm and seven or eight degrees of freedom not certain enough. A likely reason for the short proofs, not shown: the network itself held 3,299 wrong integers from 02:00 to 04:00, and a still receiver keeps
what it learned then.

**So:** the bar is missed as it was written. In today's files the case does not arise, since a group of moved stations is opened inside the network. Nothing was changed after the run.

**2026-12-28, second reading of these runs (cards-census, `signals/place_reading/READING_place_limit.md`): the numbers stand, two sentences above do not.**

- **The proofs settle short because the network is shifted,** and not because of what a still receiver keeps of the wrong integers. Moved stations that stay in with their old coordinates pull the whole network along, and a proof is made against that
  network (found for the same earthquake on card [SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md), sixth part, 45 mm). Checked with a script of its own (`shift.py`): one shift of 48 mm takes the six errors from 28.0 to 7.9 mm; each station told by the other
  five leaves 4 to 15 mm; six errors in random directions would leave so little in 0.03 % of the cases. So the still receiver is about 8 mm off here, as elsewhere, and seen from the network of that hour S32000SIM did stand 35 mm off.
- **That the run without the key brings it back 29 mm beside the truth is no argument for the key:** five others came back just as wrong, being 4 cm or more off, and S32000SIM held 209 link-epochs after its return there, none wrong. Nor is it one that the epoch alone was
  nearer the truth: it reads against the same shifted network and lies within 2 of its sigmas of the settled place.

**What the miss amounts to:** one station of eleven without its return for the rest of the run, 210 held link-epochs, no wrong integer, in a form that today's files do not run. The bar stays missed.

**Not covered by any run:** a station at rest that goes out while the network is shifted would settle about as far off as the shift and be moved wrongly, with the key as without it. That is the group response's case.

**2026-12-28, the same run with the key on to 07:30** (`gates/hpc_1227/place_test_3/QC_on_0730`, equal to the shorter one to 06:00): S32000SIM does not come back. Its proof ends at 06:21:00 as unsettled, the place alone failing, 30 seconds before
its third reading would have fallen due, and the next try starts at 08:21:00. With an hour or more for a new proof it is back after 09:00 at the earliest, where the run without the key has it back at 05:21:30: **the miss costs this station about four hours,** not the
39 minutes counted above. Of the eleven stations that went out seven are back by 07:30 (two more after 06:00, both 4 cm or more off and not asked), three end unsettled on other bars, one on the place.

**Corrected the same day (cards-census):** about five hours, not four. This station's first proof settled 120 minutes after its start (105 to 173 on the simulator), so the try of 08:21 has it back at about 10:20; and if the network is
still shifted by then, it is asked again. Its yes to arming stands with the larger number: no reference file runs this form, no wrong integer more, 24 of 24 without delay in a sound network.

**What reopens the question:** a run of the record, or of a service, in which a proof ends unsettled on the place alone (event `sta_unsettled` with `reason=place`).

## 6. 2026-12-28: the managing session's ruling, and the scale of the 4 cm

**Ruled: yes.** Merged switched off with round 56, then armed in the two-system files as a commit of its own. The missed bar does not stand in the way and stays written as a miss. The reasons given: the key mends a rule that stands armed today, which moved a
station by 22 mm three times in 80 whole-day runs though its coordinate was right; the test is one epoch's own at a stated level, with the size of the error from the same epoch; with today's file the earthquake pair is equal to the byte; in a sound network 24 of 24
wrong coordinates of 5 and 10 cm come back without delay. The miss is one station's return about five hours late in a form no reference file runs, with no wrong integer more.

**What the 4 cm are.** They are 4.8 times the still receiver's measured place error; above them the test is not asked (`scale.py`):

| the still receiver's distance from the right place, across | proofs | root mean square | largest | 40 mm are |
|---|---|---|---|---|
| stations at rest, whole 2026 days, one value a station day | 23 | **8.4 mm** | 18.2 mm | **4.8 times** |
| the same, every different proof | 57 | 9.3 mm | 22.1 mm | 4.3 times |
| planted moves against the true place, days 146 and 153, simulator | 36 | 4.8 mm | 13.5 mm | 8.4 times |

Most of the 23 station days are disturbed ones, since rule K had taken the station out. **The number belongs to this scale.** A network whose still receiver is noisier (fewer satellites, worse corrections, another receiver type) needs another one: 4 cm would then let a
wrong place pass unasked. The code holds the constant and does not read the scale; that it should is a later piece, with the paper on the fixed lower limits (`gates/misfit_floor_1227/PAPER.md`).

**Before the arming commit:** the record's two-system networks with the key on against rerun J (`FORECAST_record.md`, f7e495b2e2930ff8). The GPS-only files do not switch the station's return on, the loader refuses the key there, and they are not armed.

## 7. 2026-12-28: the record with the key on equals rerun J, and one false reading

By `FORECAST_record.md` (f7e495b2e2930ff8), frozen before the runs. Days 143 to 147 and 153 to 155, the simulator and the simulator's stop, six hours each (`runs_ruleK/record`, engine gnss_processor_place3.exe, cb86f13ece389588, built from 996b5f2 = round 54 and the place test), against `runs_rJ`. The key is the
only setting that differs (`record_check.py`).

| bar | result |
|---|---|
| products, adopted table, ring fix, positions, wet delays, the built-in receiver's traces equal to the byte in all ten | **met** |
| the event table equal but for the test's words at the two returns (MAJU00MHL day 147, LCK400IND day 155) | **met** |
| no proof past 2 cm, so no reading that decides | **met** (0 in every run) |
| forecast, no bar: the chance at both returns over 0.1 % | **missed at MAJU00MHL: 0.086 %.** LCK400IND 84 % |

Of the 41 trace tables of each run three more differ, in their columns of computing time only (`ms`, `loop_ms`, `ms_per_epoch`, `ms_per_epoch_window`; `record_cols.py`).

**The false reading.** MAJU00MHL went out at 04:20 on day 147 and its proof settled at 05:51, 14.8 mm off. The test, read there but not asked, says "moved" (13 satellites, 5 degrees of freedom). The station was at rest: in the network with BeiDou its proof of the same day settled 6.2 mm off. It came back at its held place, as without the key.

- It is the first in **eleven** readings that the engine wrote at stations at rest (`chances.py`). At the desk's 0.28 % a reading, one or more in eleven come in 3 of 100 cases. So the true level right after an outage may be higher than the desk's, which had few disturbed days; one reading gives no rate (95 % limits 0.2 to 41 %).
- **What it means for the key:** where the test decides, between 2 and 4 cm, a false "moved" does what the armed files do today without it. The key can take away some wrong moves and cannot add one. It is no full protection.

**What this does not show:** the key at work. No row of the record holds an adoption. The base is round 54; the arming commit stands on a later one and has its own rerun.

**What the 0.1 % holds for (second reader, cards-census, the same day; its yes to arming stands).** It holds for noise and not for disturbed air. Air that pushes the still receiver's place pushes the single epoch's in the same direction, and a station comes back from the test after a disturbance in about half of the cases (nine of the 19 taken out, card SVD4, section 7.4): MAJU00MHL's phases were
disturbed from about 03:20 to 05:00 (card SVD4, section 1). On the desk's eleven station days at rest (`gates/full_network_1227/signals/place_reading/cond.py`, `direct.py`, both repeated here):

| place of the hour before | hours | first reading under 0.1 % | one of five readings |
|---|---|---|---|
| 0 to 5 mm off | 1,532 | 0.13 % | 0.6 % |
| 5 to 10 mm | 646 | 0.5 % | 2.4 % |
| 10 to 15 mm | 226 | 1.0 % (2 readings, SOLO00SLB) | 3.3 % |
| over 15 mm | 76 | 0 of 45 | 1.7 % |

Asked only whether it confirms the side on which the proof stands, the epoch says so wrongly in 0.74 % of the cases; the test as built, for any side, in 0.27 %. So the eleven readings are no draws from one rate, and the "3 of 100" above makes the find look rarer than it is. **0.28 % and 1.1 % are averages over mostly quiet hours and not the chance of a wrong move.**

**Two corrections, the same day.** The simulator's stop is a run of five hours, not six: 00:00:30 to 05:00, silent from 01:59:30 to 03:00. Its two stations go out at 04:20 and a proof needs an hour, so none can end in it; the frozen forecast's "by 06:00" is wrong and changes nothing. And the files of these ten runs, copies of
rerun J's, already hold the stop unit, the wait of 90 s and the mask at 10 degrees; only the engine is that of round 54. The forecast for the rerun after the arming: `gates/ruleK_1227/proof_place/FORECAST_rerun_L.md` (a821bdd62590d39d).

## 2026-12-28: armed in the seven two-system reference files

`network.station_verdict_place_test` true in golden_field_refound and golden_sim_refound and through them in the two-system day files golden_field_n143..n147_refound (7 files), by the managing session on the author's word of 2026-12-27 ("adopt everything that is helpful"). Second reader cards-census: yes, confirmed after the record's result. Not in the GPS-only files: they do not switch the station's return on, and the loader refuses the key there.

**Known limits**

- **The level of 0.1 % holds for noise, not for disturbed air.** Air that pushes the still receiver's place pushes the single epoch's in the same direction. A false "moved" does what the files do without the key, so no wrong move is added.
- **The 4 cm are about five times the still receiver's measured place error,** 8.4 mm across. A network whose still receiver is noisier needs a larger constant.
- **S32000SIM came back about five hours later** in an earthquake without the group response, a form that no reference file runs.
- **No row of the record holds an adoption.** The key at work stands on whole days of the cluster, on planted moves and on the planted earthquake.

**To be reopened** when a proof of the record or of a service ends unsettled on the place alone (`sta_unsettled`, `reason=place`).
