# VRS: a virtual reference station written from the network's corrections

**STATUS**

- **id:** VRS
- **topic:** realtime
- **status:** open
- **summary:** Pre-registered 2026-12-27. An ordinary RTK rover cannot read the network's corrections; it reads the observations of a base station near it. This card builds those observations for a chosen place from the network's own output: the satellite clocks and biases on the wire, the stations' slant ionosphere and their wet delays. Step 1 is an offline run that writes a RINEX file. No RTCM, no server, no network connection. The desk check of 2026-12-21 says that it works inside a dense network under two conditions, a publication rule and a finer ionosphere than the plane.
- **dates:** 2026-12-21 (design and desk check), 2026-12-27 (pre-registration of step 1), 2026-12-28 (step 1 built and read: V2 and V5 met, V1, V3 and V4 missed)
- **knobs / posture:** `network.closed_loop.virtual_station` (`output`, `wait_s`, `max_leverage`), absent by default, in no reference file
- **code:** branch `app/virtual-station-r54-2026-12-27`, on int/2026-12-01 at fef870c (first branch: `app/virtual-station-2026-12-27`, from b306dd8)
- **source:** the managing session's orders of 2026-12-21 and 2026-12-26; design `D:/GnssProcessorSupport/gates/vrs_rover_1221/VRS_DESIGN.md`

**Outcome.** Step 1 is built and off by default. On two whole days at five receivers inside the Oregon network the written file agrees with the receivers' own phases to 6 to 15 mm on the first band, as well as the desk script does to within 1.3 mm (bar V2 met). Against the desk script itself 28 of 40 values are under 5 mm and the largest is 8.8 mm (bar V1 missed). No file has an unmarked jump. The network must run the link ionosphere screen: without it one wrong station put 0.2 m into the file. Runs without the key are unchanged (V5 met). Real rovers in the project's baseline engine fix on right integers against it, but late and at 31 to 83 % of the epochs (bar 95 %, V3 missed). That engine takes the ionosphere between rover and base as zero; a one-epoch rover that allows for 2 cm of it finds the right integers on the same files at 98.4 % or more.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What step 1 writes

One RINEX 3 observation file for one place, at the network's epochs (30 s), with the signals of the network's pairs: GPS L1C and L2W, Galileo E1 and E5a, code and phase. A baseline program reads it as a base station with
a perfect clock. The place comes from the configuration (Earth-fixed coordinates of the antenna reference point).

Each value is the engine's own prediction for a receiver that has no clock error, no bias and no noise:

    modeled range (tides, relativity, satellite antenna, wind-up, dry delay)
      + satellite clock and bias of the wire + slant ionosphere + wet delay  (+ a whole number of cycles on the phase)

The sum is `observationEquation` (measurement/ObservationEquation.hpp) and nothing beside it. The generator is a fourth reader of that equation, after the network, the user and the seeds. The receiver antenna is the null
antenna, and the header says so.

## 2. Where the pieces come from

| Piece | Taken from |
|---|---|
| The wire: clocks, code and phase biases, integer marks, counters | `NetworkProductReader`, `SsrCorrectionStore` |
| The modeled range | `PppModel::computeModels` on placeholder observations of every satellite above the mask |
| Slant ionosphere at the place | `ionoSameEpochCorrections` with the local term (realtime/NetworkIonoSameEpoch) |
| Wet delay at the place | `zwdInterpolate` (realtime/NetworkZwdPrior) |
| The file | `RinexObsWriter` (sim/), moved to a folder that both programs use |

New code: the epoch loop, the publication rule, the kept whole numbers, the configuration section, their unit cases.

## 3. The publication rule

A satellite is written when all of these hold, and left out otherwise. Leaving a satellite out costs the rover little. A wrong one costs it the fix.

1. The wire marks both phases of its pair as integer, for at least 13 minutes without a break.
2. The place lies inside the network for this satellite: the leverage of the ionosphere surface at the place is at most 0.2.
3. The network that made the ionosphere ran the link ionosphere screen (`network.ring_fix.link_iono_screen`), or the file's header says that it did not.

Events at the wire's edge:

| Event | Answer |
|---|---|
| The phase correction steps by whole cycles | taken into the kept whole number, nothing in the file |
| It steps by anything else over a tenth of a cycle, the clock taken into account | loss-of-lock indicator on that satellite's phases |
| The network gives no epoch | no epoch is written; old values are not carried on |
| A new solution (generation), or a gap over two epochs | loss-of-lock indicator on every phase, once |

## 4. How it is judged

Oregon, 2026 days 316 and 318, on networks made from the armed reference files, the seven held-out receivers. The numbers of the rule were chosen on day 316; day 318 has not been used for them.

| | Reading | Bar |
|---|---|---|
| V1 | The file against the desk script at the five inside receivers, phase, both bands | 5 mm rms |
| V2 | The file against the receiver's own observations, between satellites, first band | 5 to 13 mm rms at the five inside receivers, as on the desk |
| V3 | **The project's baseline engine** with the virtual station 5 km from the receiver as base, integers on | the right integers at 95 % of the epochs after ten minutes, and no wrong set held for over five minutes, at four of the five on both days |
| V4 | The same against a real station of the network at 25 to 40 km | the virtual station is not worse in time to fix or in height |
| V5 | Without the keys | every existing run unchanged to the byte |

A frozen forecast goes before every run that decides one of them.

## 5. What step 1 does not do

A rover at 1 Hz (the wire is at 30 s), RTCM messages, a caster, GLONASS, BeiDou, GPS L5, Galileo E5b, places outside the network. Steps 2 to 4 of the design (RTCM writer, a caster on this machine only, faster clocks) each
need the author's word; opening a port is his alone.

## 2026-12-28: step 1 is built and read on fourteen cases

**What was built.** The replay with `network.closed_loop.virtual_station.output` predicts a receiver without errors at the place, at every epoch of the product file, and writes it as RINEX (`app/ApplicationVirtualStation.cpp`, `realtime/RealTimeEnginePredict.cpp`, `realtime/VirtualStationRules`). A day takes half a minute. The run's start offset and length are not read: a file covers the whole product file. A place outside the network (CABL) gets no file and exit code 1, because no satellite has an ionosphere there.

**The runs.** Oregon, 2026 days 316 and 318, held-out receivers TDLS, OAKR, MCSO, UKIA and COND (inside) and P381 (edge). Forecast with ten addenda, each frozen before its runs: `D:/GnssProcessorSupport/gates/vrs_rover_1221/FORECAST_step1_first_runs.md` (hashes in `step1/frozen.txt`). Four first files showed faults in the publication rule, and each was mended with a unit case that fails before the mend: the ionosphere's error state belongs to a filter and is off here; a step is read against the satellite's own drift; the whole number of a step is read against the median of the satellite's last five raw steps; the drifts of a constellation have no common part.

**The reading,** on networks with the link ionosphere screen armed (`runs_lis/_rap_LA1_n316_24`, `_n318_24`), files `runs_vrs/_rap_VL_<day>_<site>`, engine `gnss_processor_vrsgen54.exe`, phase, mm rms:

| Day, receiver | File less desk script, 15 degrees and more: G1, G2, E1, E2 (V1, bar 5) | Receiver less file, 30 degrees and more (the desk's value): G1 | the same: E1 |
|---|---|---|---|
| 316 TDLS | 3.3, 3.7, 2.9, 3.4 | 7.5 (7.1) | 6.6 (6.4) |
| 316 OAKR | 4.1, 4.9, 4.3, **6.3** | 12.9 (12.9) | 11.4 (11.0) |
| 316 MCSO | 4.6, **5.8**, 4.0, **5.2** | 6.9 (6.3) | 6.2 (5.5) |
| 316 UKIA | 3.9, **5.4**, 4.1, **6.4** | 14.7 (14.4) | 11.3 (11.0) |
| 316 COND | 3.5, 4.0, 3.1, 3.7 | 8.8 (8.6) | 7.1 (7.0) |
| 318 TDLS | 3.4, 4.1, 3.0, 3.8 | 6.0 (5.5) | 5.7 (5.3), see below |
| 318 OAKR | **5.9**, **8.6**, **5.5**, **8.8** | 11.4 (10.1) | 11.1 (10.2) |
| 318 MCSO | 4.4, **5.6**, 3.4, 4.2 | 6.3 (5.9) | 6.3 (5.7) |
| 318 UKIA | 4.7, **7.0**, 3.9, **6.1** | 12.5 (11.6) | 11.8 (11.2) |
| 318 COND | 3.7, 4.9, 3.1, 4.1 | 7.7 (7.1) | 7.1 (6.7) |

- **V1 is missed.** 28 of 40 values are under 5 mm, 18 of 20 on the first band; the largest is 8.8 mm. The desk values here belong to the older network of the same days, so the difference holds a part of the two networks' own difference. On that older network, with its wrong station, 18 of 40 were under 5 mm.
- **V2 is met** at all ten cases as frozen in the forecast (no worse than the desk by 3 mm; the worst is 1.3 mm). The card's own words, 5 to 13 mm, are missed at UKIA on day 316 by the file (14.7 mm) and by the desk script (14.4 mm) alike.
- **No unmarked jump and no constellation gone** in any file. The reader names six jumps; at each the receiver and the file agree to 0.06 cycle, and the desk script is the one that steps.
- The files hold 93 to 95 % of the desk script's satellite-epochs, with 17 to 113 loss-of-lock marks a day.

**The screen of the network decides.** On the older network of day 316 (`runs_oge/_rap_OGE_n316_24`, before the screen) the file at OAKR was 0.15 to 0.22 m off on E12 and E25 for three to four hours (E1 45.2 mm against 11.0). YONC, OAKR's nearest network station, held a wrong pair of whole numbers on exactly these satellites: its ionosphere stood 0.55 to 0.62 m off its neighbors, one step of the pair (3, 4), 0.565 m. With the screen the network refuses both decisions, at 03:52:30 and 06:13:00, and E1 at OAKR is 11.4 mm. The desk script had taken YONC out by its own test. A virtual station cannot: a user's tests read the user's own observations, and it has none. Rule 3 of this card is therefore built: the file's header says whether the network ran the screen, and a run that takes the ionosphere of a network whose log does not name it is warned (commits 71bf459 and 603f58c). The files of `_rap_VL_316_oakr` and `_rap_VH_318_cond`, written again by that engine, differ from the first ones in these header lines alone.

**Three mistakes of the reader, not of the file,** found on the way and mended in `step1/vs_read2.py`: (1) The clocks of the real receivers at UKIA and COND stand -0.274 and +0.376 ms off all day, so they observe at another moment than their time tag; the first reading showed 90 to 254 mm there. The range rate times that clock is now put in, and nothing else changed at the other receivers. (2) The clock was empty in epochs before GPS enters the file, which made eight false jumps. (3) At TDLS on day 318 (E1) and P381 on day 316 (E1) the search for whole numbers between receiver and file ends on a wrong set for passes of the first hours (42.7 and 28.4 mm). Formed as receiver less desk script, less file less desk script, whose whole numbers are each sure, the values are 5.7 and 15.6 mm; the two ways agree to 0.1 mm at the 22 other values (`step1/vh_v2.py`).

**V5 is met,** as far as it was read. Two starts of 30 minutes from saved states of day 146, two systems and GPS alone, on the round's engine (`gnss_processor_m1227r53.exe`) and on the branch's (`gnss_processor_vrsgen56.exe`, b3004665ff341990), with the built-in receiver in each and two more receivers on the products of the first: products, 87 trace tables and the saved states (but for their date line) are equal to the byte, and in the 8 tables that remain only the columns of run time differ (`runs_vrs/v5/evleg_{ge,ba}_{ctrl56,mine56}`). The simulator's self-test, which uses the same RINEX writer, passes with 109 of 109, the branch's own test files with 53 of 53.

**Not done.** V3 and V4: a real receiver fixed against the virtual station, and against a real station, by the project's baseline engine. Until they are read nothing here says that a rover fixes, and the feature stays off. OAKR on day 318 (5.5 to 8.8 mm against the desk script) is not explained.

## 2026-12-28, later: real receivers as rovers (V3 and V4)

**Runs.** The five inside receivers on both days as rovers in the project's baseline engine (`config/baseline_single.json`, GPS and Galileo, fix and hold), started from the header's place with 30 m: against a virtual station 5 km north (`runs_vrs/_rap_BV_*`, ten) and against real stations of the network (`_rap_BR_*`: MCSO from STAY 19 km, TDLS from PKDL 35 km, COND from GRAS 50 km, six). Forecast: eleventh, thirteenth and fourteenth addendum. True integers: formed from the receiver, the files and the desk script, independent of the baseline engine.

| Rover | First right fix, minutes: virtual, real | Right integers after ten minutes, % of the epochs: virtual, real | Place after three hours, virtual: east, north, up, mm |
|---|---|---|---|
| 316 TDLS | 138, 481 | 67, 26 | 1, -5, -12 |
| 316 MCSO | 189, 104 | 75, 47 | 9, 2, 18 |
| 316 COND | 169, 305 | 54, 29 | 1, 4, -9 |
| 316 UKIA | 324 | 36 | 2, -1, 15 |
| 316 OAKR | 439 | 31 | -8, -2, 11 |
| 318 TDLS | 129, 167 | 75, 42 | 4, -3, -14 |
| 318 MCSO | 140, 97 | 83, 41 | 9, 7, 10 |
| 318 COND | 238, 154 | 57, 36 | 4, 3, -11 |
| 318 UKIA | 117 | 41 | 3, 1, 4 |
| 318 OAKR | 127 | 58 | 4, 2, -4 |

- **V3 is missed at all ten cases.** The bar asks for 95 %. In the rest of the epochs the engine reports no fix.
- **No fixed value is wrong.** At the epochs with a fix the engine carries 180,792 values against the virtual station. Two stand on a wrong whole number, both below the 20 degrees where it starts to fix, so neither was fixed.
- **OAKR and MCSO fix GPS alone.** They record Galileo as L1X and L5X, the station gives L1C and L5Q, and the engine fixes no difference between two tracking codes. MCSO and its real station STAY share their codes, so there the real one has the advantage of a second system.
- **V4 is missed.** The virtual station has the larger share of right epochs at all six pairs, but the first right fix comes later than with the real one at three. Only one of the three real stations is 25 to 40 km away, as the bar asks. In height neither is better throughout.
- **With 10 mm of phase noise in place of 2** (`_rap_BW_*`, `_rap_BQ_*`) the share of right epochs rises at seven of the ten cases, to 80 % at most.

**The rover's model falls short, not the file.** The baseline engine has no ionosphere between rover and base in this mode. What is left of it, one to three centimeters, bends its float numbers, and the ratio test waits. The desk's one-epoch rover, which allows for 2 cm, was run on the written files of the same receivers (`step1/file_rover.py`, station at the receiver's own place, 247 single epochs a case):

| | Allows for 2 cm | Takes it as zero |
|---|---|---|
| Right integers | 98.4 to 100 % | 83 to 100 % |
| Accepted by the ratio test and right | 74 to 99.6 % | 59 to 96 % |
| Accepted and wrong | 0 | 0 |
| Place, single epoch, rms east, north, up | 5 to 8, 3 to 6, 9 to 19 mm | 6 to 12, 8 to 17, 16 to 37 mm |

**Two mistakes on the way:** the eleventh addendum said that the engine estimates a free ionosphere (it has none), and the first reader counted hardly any value as fixed and took a whole turn of the wind-up, counted from another start at rover and base, for a wrong pair. Both are in the thirteenth addendum, written before the other cases ran.

**What would come next** (not ordered): an ionosphere between rover and base in the baseline engine, small and tied to zero, and V3 and V4 again; and a rover that starts anew every hour, since each case here has one start.

**Also mended:** the screen's line in the network's log is looked for in the rotated log files too, and the answer is "not known" where the start of the log can be gone (commit 620bfd2; found by the reader of round 54). Before, a run of more than 5 MB of log would have been called one without the screen.
