# DFG3: the ratio threshold of the user's integer search (continuation of card DFG, gate 3)

**STATUS**

- **id:** DFG3
- **topic:** user-ar
- **status:** closed
- **summary:** Continuation of card [DFG](../../../cards/user-ar/DFG-USER-FIXING-GATES-DATA-DRIVEN.md), gate 3. The ratio threshold of the user's integer search,
  `estimation.ambiguity_resolution.ratio_threshold`, is 4 in place of 5 in the GPS + Galileo and the GPS-only reference files since
  2026-12-08; GPS-only misses one of its lines narrowly. The value 3 was run with two systems only, and is not armed. A limit, two
  systems: two wrong sets that no ratio threshold would have kept out, E29 at 143_wuh2 and G30 at 155_pohn.
  E29's is explained: WUH2's own phase error on E29's path, and a ratio that only rounds one float. The fixing mask at 25 and at 30 degrees
  was run and is stopped; it stays at 20. The wide lanes that only the plain cap on the fraction lets in, at SCRZ and UTQI, were read one
  by one: none is wrong, and the cap stays.
- **dates in the text:** 2026-12-08
- **knobs / posture:** `estimation.ambiguity_resolution.ratio_threshold`: loader default 3; 4 in the GPS + Galileo and the GPS-only
  reference files. The frozen and BeiDou lineages do not set it.
- **code:** none.
- **run dirs:** `D:/GnssProcessorSupport/runs_ratio` (two systems) and `D:/GnssProcessorSupport/runs_ratio_gps` (GPS-only), engine m1207r30
  (sha256[:16] 543da1e28c7057d3); read also: `D:/GnssProcessorSupport/runs_mask` (the user's elevation mask at 15 degrees) and
  `D:/GnssProcessorSupport/runs_fixmask` (the fixing mask at 25 and 30 degrees).
- **source:** the managing session's orders of 2026-12-08. The lines, written before the runs, are in `RATIO_STAGE1_SPEC.md`,
  `RATIO_ROWS_SPEC.md`, `FIX_MASK_SPEC.md` and `RATIO_GPS_SPEC.md`, the results in `RATIO_STAGE1.md`, `RATIO_ROWS.md`, `E29_WUH2.md`,
  `FIX_MASK.md`, `RATIO_GPS.md` and `WL_CAP.md`, all in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`.

**Outcome.** The user accepts a set of integers at a ratio of 4, in place of 5, in the GPS + Galileo reference files and in the GPS-only
ones. No held set reads newly wrong and no start holds later; of 256 starts each, 68 hold sooner with two systems and 74 with GPS alone.
GPS-only misses one of its lines narrowly: more minutes over three stated sigmas, at two starts. At 3, run with two systems only, wrong
sets come up to a ratio of 3.00. Limit: wrong sets that only the pair tests kept out, so none of those may be loosened. A fixing mask of 25
or 30 degrees is no remedy.
Closed 2026-12-28. Not run: set A at 4, and the desk study of 145_wtzz at 3; the built-in users run at 4 in every run of the reference files since.

## 2026-12-08, 10:24: 4 in place of 5

### What the key does

- A searched set of integers is accepted only if the next best set fits at least this many times worse.
- The other tests stay as they are: the success rate (0.99) and the four pair tests, with their floor.
- Only the user reads it. The network's own search has a key of its own.

### The rows

The 17 receivers on 2026 days 143 to 147 and 153 to 155, 3 h and 5 h: 272 starts at each value. The 16 of WTZZ00DEU are listed apart,
so the table has 256.

| | at 5 | at 4 | at 3 |
|---|---|---|---|
| held sets that read wrong (all 272) | 0 | **0** | **0** |
| first lasting hold: sooner, later | | 68, **0** | 77, **0** |
| later than 30 minutes or never (of these never) | 30 (3) | **26** (2) | **23** (1) |
| first lasting hold at 50, 75, 90 %, min | 13.0, 18.5, 32.0 | 12.5, 16.0, 31.0 | 12.0, 16.0, 29.5 |
| settled error at 50, 75, 90 %, cm | 1.47, 2.03, 3.10 | 1.47, 2.01, 3.10 | 1.47, 2.00, 3.10 |
| the worst change of a settled error, cm | | +0.37 | +0.37 |
| minutes over three stated sigmas after the first hour | 754.5 | 702.0 | 667.0 |

- **The control:** the row at 5, run again on this engine, equals the baseline's to the byte at 272 of 272 starts.
- **The gain is small and uneven.** Two of the four fewer late starts pass 30 minutes by a minute. UTQI, WUH2 and POHN have 299 of the 379
  minutes gained at 4.
- **Not judged:** 410.5 minutes of hold at 4, beside 38,047.0 that read right, at the 179 starts whose run changes. Nearly always it is one
  satellite under 25 degrees.
- **The simulator:** 122 starts at 4, 0 wrong of 630,855 satellite-epochs; first lasting hold sooner at 60, later at none.
- **A second reading, the managing session's, of the positions alone (all 272):** no start holds later, none settles over 0.5 cm worse, and
  the largest ten-minute median above the row at 5 after minute 20 is 1.3 cm (147_wuh2, 5 h).

### Why not 3

- **No margin.** Wrong sets whose success rate passes come up to a ratio of 2.71 (146_pohn 5 h), 2.95 (143_wuh2 3 h) and 3.00 (153_wuh2 5 h).
- **One start is worse:** 145_wtzz 3 h settles at 2.40 cm in place of 0.78, with every held integer right. Why is not known.

### Open finding: two wrong sets that no ratio threshold would have kept out

| | E29 at 143_wuh2, 5 h | G30 at 155_pohn, 5 h |
|---|---|---|
| the wrong integer | one cycle off on both bands | one cycle off on both bands |
| shown by | the same run, which holds the right one from 04:54:30 | the 3 h start, which holds the right one from 04:59:00 |
| its largest ratio; success rate | **8.44**; 1.00 | **6.26**; 1.00 |
| calls that only the pair tests refused: at 5, 4, 3 | 6, 8, 13 | 9, 14, 23 |

- **E29 was a near miss.** At its first call (04:04:30, the ratio of 8.44) `nl_pair_sigma_test` read 3.256 against a bound of 3.291, so it
  would have passed the set. Only `nl_pair_settle_test` refused it. From the next epoch on the sigma test refused it too (3.42 and rising).
- **G30 was not as close:** 3.77 and more against a bound of 3.42, by the sigma test alone.
- **The threshold does not decide these cases.** The reference at 5 meets them too; a lower one only asks the pair tests more often.
- **So no pair test may be loosened,** although nearly every set they refuse is right. `PAIR_TEST_COST.md`, in the same folder: a floor of
  0.05 cycle in place of 0.04 would have let E29 through, and 0.056 G30.
- **E29's error comes back ten days later,** on day 153, when the Galileo geometry repeats. On both days its phase reads 0.8 cycle off at 22
  degrees, 0.5 at 25, 0.2 at 30, and nothing from 35. *Likely* WUH2's surroundings or its antenna, not the air.

### The two-system baseline from now on

**Runs:** `D:/GnssProcessorSupport/runs_ratio/_rap_<row>_<start>`. The field rows have the search logs on (`log_search_candidates`,
`log_search_covariance`), which change no output, as the control shows. First lasting hold in minutes at 50, 75 and 90 %; settled error in
cm at 50, 75, 90 and 95 %, and the largest. "Before" is the same row at 5 (GS8q0 and so on, in `C:/GnssProcessorSupport/runs_tail`).

| row | starts | never | first lasting hold | *before* | settled | *before* |
|---|---|---|---|---|---|---|
| **GS8q0l4**, days 143 to 147, 3 h | 85 | 0 (*1*) | 12.5, 18.5, 28.5 | *13.5, 18.5, 31.0* | 1.54, 2.04, 3.10, 3.62, 5.12 | *1.54, 2.04, 3.10, 4.01, 7.84* |
| without WTZZ | 80 | 0 (*1*) | 12.5, 18.5, 28.5 | *13.2, 18.5, 31.0* | 1.44, 1.99, 3.11, 3.72, 5.12 | *1.44, 1.99, 3.10, 4.09, 7.84* |
| **GL8q0l4**, the same, 5 h | 85 | 2 (*2*) | 13.0, 17.5, 34.5 | *13.0, 18.5, 34.5* | 1.51, 2.19, 3.02, 3.80, 6.65 | *the same* |
| without WTZZ | 80 | 2 (*2*) | 12.8, 18.0, 41.5 | *13.0, 18.5, 48.5* | 1.45, 2.03, 3.14, 3.90, 6.65 | *the same* |
| **GS8hq0l4**, days 153 to 155, 3 h | 51 | 0 (*0*) | 12.0, 18.0, 37.5 | *12.5, 20.0, 37.5* | 1.55, 1.95, 2.47, 3.51, 4.73 | *1.55, 1.98, 2.41, 3.51, 4.73* |
| without WTZZ | 48 | 0 (*0*) | 12.2, 18.0, 40.5 | *12.5, 20.0, 45.0* | 1.48, 1.96, 2.61, 3.51, 4.73 | *1.48, 2.04, 2.57, 3.51, 4.73* |
| **GL8hq0l4**, the same, 5 h | 51 | 0 (*0*) | 12.0, 15.5, 24.0 | *12.0, 16.0, 25.0* | 1.55, 1.96, 2.59, 3.49, 4.38 | *the same* |
| without WTZZ | 48 | 0 (*0*) | 12.0, 15.0, 27.0 | *12.0, 16.0, 27.0* | 1.51, 1.94, 2.68, 3.57, 4.38 | *the same* |
| **GS8sq0r4**, simulator, 3 h | 61 | 0 (*0*) | 21.5, 25.5, 35.5 | *24.5, 29.0, 38.0* | 1.82, 2.24, 2.83, 3.64, 3.96 | *the same* |
| **GL8sq0r4**, simulator, 5 h | 61 | 0 (*0*) | 24.5, 29.5, 36.5 | *26.5, 33.5, 44.5* | 1.87, 2.50, 3.00, 3.30, 3.77 | *the same* |

What stays as it was: the GPS-only rows, all networks, and set A (RS8q0 and RL8q0, 20 receivers on day 145), which is not run at 4.

### To do

1. GPS-only at 4: not run.
2. The two-system networks' built-in users at 4: not rerun.
3. Set A at 4: not run, 40 starts.
4. Why the fuller hold of 145_wtzz at 3 is the worse one (a desk study, ordered).

## 2026-12-08, 13:03: E29 at WUH2, why a wrong integer passes at a ratio above 8

A desk reading of existing runs, `E29_WUH2.md` in the same folder. **No test is built from it, and no pair test is changed.**

**E29 has been held wrong once since, in a form that is not adopted.** With the user's elevation mask at 15 degrees in place of the rows'
10 (`USER_MASK_15.md`), the 3 h start of 143_wuh2 took it one cycle off on both bands at 04:05:00, at a ratio of 8.6, and held it for 115
minutes, to the end. The managing session checked it against three other runs; the horizontal error in the last hour is 4.2 cm, where
theirs is 1.4 to 1.6. At 10 degrees no held set reads wrong.

### Shown

- **E29's phase at WUH2 is up to 9 cm long while it rises from 21 to 36 degrees,** on days 143 and 153 alike, to 0.6 cm. It draws the float
  toward the wrong integer, and the float comes back as the satellite rises.
- **It is WUH2's own.** A position fit from the RINEX files with CODE's orbits and clocks, without this engine or network, shows it at WUH2
  and not at HKSL, 900 km away, at the same minutes. Five other users read E29 within 1.4 cm then.
- **It is not the air,** which differs between the two days: the north slope is -4.7 mm on one and +1.0 mm on the other.
- **The ratio is high because only E29 is free.** Nine of the ten pairs are held, so the search only rounds E29's float: 0.254 cycle from
  the wrong integer, 0.746 from the right one, and the squared quotient is 8.6. The right set is the second candidate. With one free
  satellite, a threshold of 4 means a float within a third of a cycle.
- **The success rate is 1.00 because it reads the stated error alone,** 0.07 cycle. The float is ten times as far from the right integer.
- **Why this run:** at the same epoch the 5 h starts' floats are within 0.02 cycle of it, but they state a smaller error, so the sigma test
  refuses them (3.42 against 3.291) and passes this one (3.129).
- **At the decision nothing separates it without a cost.** Of the 4,264 satellites that join a standing set in the 272 starts at 4, 30 read
  as high in the sigma test and 41 have as large a fraction.
- **About 20 minutes later the post-fit phase does,** on L1, over its own stated error, averaged while the satellite is held:

| | mean over 10 min | over 20 min |
|---|---|---|
| **E29, at its largest** | **2.82** | **2.67** |
| the largest hold of the 272 starts at 4 | 1.62 | 1.35 |
| the largest hold of the 122 simulator starts | 0.66 | 0.51 |

E29 passes 1.62 at 04:23:00 and 1.35 at 04:24:30, 18 and 19.5 minutes into its hold. In centimetres the two do not separate.

### Likely, or not known

- **The cause at WUH2 is not found.** Other satellites within 10 degrees of E29's path read within about 2 cm, its strength is ordinary from
  22 degrees up, and its five phases agree. *Likely* something at the site that E29 meets on this path only.
- **WUHN, next to WUH2, could not be asked:** its file is on disk for day 145 only.

### Limits

- **One wrong hold, and the measure was chosen after seeing it.** It does not say how another wrong hold would read.
- E29 would still have been held wrong for 18 minutes.

### What follows

A test on the rows is ordered: the mask of the user's fixing, `estimation.ambiguity_resolution.elevation_mask`, at 25 and at 30 degrees in
place of 20, since E29's error is 2 cm at 29 degrees and gone at 37. The forecast, from the same 4,264 joins:

| elevation at the join | joins | fraction at 50, 95, 99 %, cycles | fraction of 0.20 or more |
|---|---|---|---|
| 20 to 25 | 2,966 | 0.052, 0.193, 0.263 | 4.4 % |
| 25 to 30 | 391 | 0.046, 0.157, 0.253 | 2.6 % |
| 30 and over | 907 | 0.027, 0.119, 0.153 | 0.2 % |

- **At 25,** 2,966 joins come later, by 12 minutes or more in the middle, or not at all (537). E29's float is still nearer to the wrong
  integer there, up to about 28 degrees. G30's wrong sets at 155_pohn, at 21 to 24 degrees, would be out of the search.
- **At 30,** 3,357 joins come later, by 25 minutes or more in the middle, or not at all (1,019). E29's nearer integer is the right one.

## 2026-12-08, 13:12: the holds at 4 and at 5 judged again, and the turns from geometry

**"No held set reads wrong" stands, at 4 and at 5** (`RATIO_ROWS.md` section 9). E29's wrong hold had shown that the reading used for it
can hide part of a wrong cycle, because the user's slow phase term (`estimation.phase_colour_state`) takes it up.

- **The check added:** the 3 h against the 5 h start of the same receiver and day. Every two satellites both hold must have the same
  integers, or differ by a whole turn of the wind-up, which is the same number on both bands. At 4, of 14,069 pairs 12,950 are the same
  and 1,119 are such turns; none differs otherwise.
- **The turns are confirmed from geometry alone,** from the orbits, the Sun, the receiver, the epochs at which each run saw the satellite
  and the engine's own wind-up rule: no float, no hold, no phase. 1,117 of the 1,119 turns are as the geometry says. The other two, and
  nine pairs with the same integers, are G19 at 153_pohn 3 h, whose angle began 0.0003 of a turn from the half turn, so the geometry
  cannot tell its side; there the phase shows the turn. E29's seven wrong pairs at 15 degrees fail the same check, as they should.
- **What it does not show:** an error both starts share, in the network's products for example; and the holds of a 5 h start before the
  3 h start has its own. By arcs, the two starts together cover 90.4 % of the held satellite-minutes at 4.

## 2026-12-08, 14:33: the fixing mask at 25 and at 30 degrees, stopped

**The mask of the user's fixing, `estimation.ambiguity_resolution.elevation_mask`, stays at 20 degrees.** 2 x 394 starts in
`D:/GnssProcessorSupport/runs_fixmask`, engine m1207r30; lines in `FIX_MASK_SPEC.md`, result in `FIX_MASK.md`.

| 256 starts | at 20 | at 25 | at 30 |
|---|---|---|---|
| a wrong hold that is not in the baseline | | **E23 at 155_scrz 5 h: stops** | none |
| a wrong integer in the simulator, against its truth file | none | none | none |
| a start over 2 cm worse settled | | **146_pohn 3 h, 3.30 to 5.63 cm: stops** | **146_pohn 3 h, 3.30 to 5.70 cm: stops** |
| first hold sooner, later, the same (chance) | | **26, 87, 143 (7e-9): stops** | **31, 168, 57 (6e-24): stops** |
| a receiver over 1 cm worse | | none | none |
| late or never | 26 | 27 | 29 |
| first hold at 50, 75, 90 %, min | 12.5, 16.0, 31.0 | 13.0, 18.5, 31.5 | 15.5, 22.0, 33.0 |
| settled error at 50, 75, 90 %, cm | 1.47, 2.01, 3.10 | 1.52, 2.04, 3.13 | 1.50, 2.07, 3.03 |

### Why the first hold is later

The floats are the same, but the search has fewer of them. At the starts that hold later, 10.7 pairs become 8.8 at 25, and 10.5 become 7.3
at 30. The success rate, and at 25 also the ratio, then take longer to pass. The forecast that the first hold would not move was wrong: it
had included an epoch at which the floats were already fixed.

### The wrong wide lane at 25, and what it says about 20

**E23 at 155_scrz 5 h is held on wide lane 12 from 01:39:30 to the end; the right one is 11.** The 5 h runs at 20 and 30 and the 3 h run at
25 all hold 11. The error, 3 cycles on E1 and 4 on E5a, moves the ionosphere-free phase by only 0.6 cm. So it costs little (1.44 to 1.66 cm
settled), and the left-out reading cannot see it.

- **How it got in:** the plain cap on the fraction admits the lane, although the rounding test gives it a 31 % chance of being wrong. At 20
  the settle test for newcomers, `wl_newcomer_settle_test`, then refuses it, because its float drifts. That test reads the last 20 searches
  (10 minutes), and a satellite is searched only above the mask. At 20 the window is full and reads 3.82 (limit 2.58); at 25 E23 had been
  searched for 4.5 minutes, and it reads 2.36. A higher mask weakens the one test that guards Galileo's wide lane.
- **At 20 the cap is armed too.** 591 of 7,217 entries into a held set come through it against the rounding test, all at SCRZ and UTQI, 257
  of them Galileo. None is known to be wrong. But the reading is blind to such a lane, so where only one start holds the satellite, "likely
  right" (`RATIO_ROWS.md` section 9) is too strong for Galileo at these two receivers. A desk study is ordered (`WL_CAP.md`).

### Satellites kept out because the whole set is refused

A refused set keeps out satellites that would pass alone for **808.0 minutes at 20, 672.0 at 25 and 1,003.5 at 30** (1.4, 1.2 and 1.8 % of the
time held). A higher mask does not mend it: at 20, one that does not fit stands above 30 degrees in 520.5 of the 808 minutes. The 78 minutes
first given for 143_wuh2 5 h are 32.0; in the rest, nothing that would pass alone was waiting.

### What it does not show

- The GPS-only user, and any change of the whole-set rule. The minutes kept out are a count from the logs.
- 161.0 and 112.0 minutes of hold, at 25 and 30, have a satellite that could not be judged. None reads over 0.5 cycle.
- Found beside, not the mask's doing: a float user of the simulator (s27, at 30) is thrown 26 m when E25 returns to the network's products
  (`FIX_MASK.md` section 7).

## 2026-12-08, 14:57: GPS-only, 4 in place of 5

**Decided by the managing session in the author's absence, under the author's arm rule. One line is missed, narrowly.** By the author's word
of 2026-12-05 a narrow miss of a line set beforehand is not harm; the author can turn it back, with a pin of 5 in the two GPS-only entries
of the manifest. 2 x 394 starts on engine m1207r30; lines in `RATIO_GPS_SPEC.md`, result in `RATIO_GPS.md`.

### The lines

256 starts, the 16 of WTZZ00DEU apart. The control, all 394 starts at 5, equals the baseline to the byte.

| | at 5 | at 4 | |
|---|---|---|---|
| a new wrong hold, all 272 | | none | passes |
| wrong in the simulator, against its truth file | 0 | 0 | passes |
| a start over 2 cm worse settled | | worst 144_pohn 3 h, 2.94 to 3.95 cm | passes |
| first hold sooner, later | | 74, 0 | passes |
| a receiver over 1 cm worse in the middle | | none; the middle change is 0.00 at all 16 | passes |
| G1: later than 60 minutes or never (of these never) | 59 (10) | **49** (7) | met |
| - first hold at 50, 75, 90 %, min | 45.5, 58.0, 86.5 | 43.5, 56.0, 80.0 | |
| G2: settled error at 50, 75, 90 %, cm | 1.96, 2.91, 4.97 | 1.96, 2.91, 4.36 | met |
| **G3: minutes over three stated sigmas after minute 60** | 1,195.5 | **1,230.5** | **MISSED** |
| **- a start over 5 minutes more** | | **147_pohn 3 h +27.5, 144_cibg 3 h +12.0** | **MISSED** |

**The gain is small and uneven.** Three starts that never held now hold (144_cibg 3 h at minute 36.0, 155_utqi 3 h at 81.0, 144_utqi 3 h at
97.0) and nine more gain over 10 minutes; the other 62 gain 2 in the middle. Of the ten no longer late, eight were within 8 minutes of the
mark.

### Why G3 is missed

**The two starts hold right integers sooner, and the stated error falls faster than the real one.** *Likely* the cause is a slope of the air,
which the GPS-only user does not estimate and which goes into the height.

- **Partly it is a real loss.** 147_pohn 3 h is 11 to 15 cm off at minutes 85 to 110 with 3 cm stated, and from about minute 95 to 130 that is
  worse than at 5. Over all starts 54.0 minutes are newly over three sigmas, 43.0 of them with a larger error; 19.0 are no longer over.
- **On the whole the error is smaller.** Minutes after minute 60 with an error over 5, 10 and 20 cm: 6,562.0, 2,060.0 and 216.0 at 5; 6,328.5,
  1,986.0 and 199.5 at 4.

### The judges

**Nothing new reads wrong.** 8,014.5 satellite-minutes are held at 4 and not at 5. The first judge that reads each as right:

| judge | satellite-minutes |
|---|---|
| 1, the control's integers | 3,584.0 |
| 2, the two-system start's integers | 4,267.0 |
| 3, the 3 h against the 5 h start | 43.0 |
| 4, the left-out reading | 71.5 |
| none at that moment; judge 2 reads them right a few minutes later, without a break | 49.0 |

The one wrong set the judges name is the control's own, at 154_utqi 5 h: the same satellites, integers and epochs at 4. Judge 2 covers 97.8 %
of the held satellite-minutes. The simulator: 0 wrong of 284,657 satellite-epochs at 5, and 0 of 288,919 at 4.

The five starts named beforehand:

| start | at 4 |
|---|---|
| 146_pohn 5 h | not held, as at 5: the pair tests refuse all 51 sets that pass the ratio and the rate. They cannot be judged |
| 146_pohn 3 h | not held, as at 5: the pair tests refuse all 41. Judge 2 reads all of them as right |
| 144_cibg 3 h | held from minute 36.0 to the end (never at 5); all nine satellites of the first set as in the two-system start |
| 155_pohn 5 h | the same hold as at 5, right by all four judges |
| 145_utqi 5 h | the same hold as at 5 (G03, G04), right by judge 3; judges 2 and 4 have nothing to read |

### A near miss: no pair test may be loosened with 4 armed

**145_utqi 5 h, 02:43:00:** a set with G06 wrong, at a ratio of 4.33 and a success rate of 0.9904. At 5 the ratio refuses it. At 4 only
`nl_pair_settle_test` (no run yet) and `nl_pair_small_call_odds` (-0.42) do; `nl_pair_sigma_test` would pass it (1.81 against 3.02). Of the
float sets that pass the rate at a ratio of 4 to 5, 814 read right and this one wrong.

### The GPS-only baseline from now on

**Runs:** `D:/GnssProcessorSupport/runs_ratio_gps/_rap_<row>_<start>`, with the search logs on, which change no output. Columns as in the
two-system table above. "Before" is the same row at 5: `C:/GnssProcessorSupport/runs_b8`, with the 40 starts of the named reset in `runs_nr2`.

| row | starts | never | first lasting hold | *before* | settled | *before* |
|---|---|---|---|---|---|---|
| **BS8r4**, days 143 to 147, 3 h | 85 | 1 (*3*) | 44.0, 56.0, 87.5 | *46.5, 57.5, 102.5* | 2.09, 3.10, 4.33, 5.99, 10.17 | *2.09, 3.07, 4.98, 5.95, 10.17* |
| without WTZZ | 80 | 1 (*3*) | 43.0, 52.0, 81.0 | *45.5, 56.0, 98.0* | 2.05, 2.91, 4.33, 5.99, 10.17 | *2.05, 2.91, 4.97, 6.57, 10.17* |
| **BL8r4**, the same, 5 h | 85 | 4 (*4*) | 46.0, 60.5, 75.5 | *46.5, 62.0, 78.5* | 2.07, 3.11, 5.08, 9.49, 12.37 | *the same* |
| without WTZZ | 80 | 4 (*4*) | 45.5, 59.0, 78.0 | *45.8, 61.5, 80.0* | 2.01, 3.03, 5.41, 9.79, 12.37 | *the same* |
| **BS8hr4**, days 153 to 155, 3 h | 51 | 0 (*1*) | 41.5, 60.0, 81.0 | *43.0, 61.5, 84.0* | 2.00, 2.76, 3.65, 4.71, 7.88 | *2.00, 2.76, 3.67, 6.94, 8.11* |
| without WTZZ | 48 | 0 (*1*) | 43.5, 61.5, 83.5 | *45.5, 62.5, 92.5* | 1.83, 2.76, 3.65, 4.71, 7.88 | *1.83, 2.76, 3.67, 6.94, 8.11* |
| **BL8hr4**, the same, 5 h | 51 | 2 (*2*) | 40.0, 56.0, 100.5 | *40.0, 58.0, 126.5* | 1.90, 3.01, 5.71, 9.18, 17.70 | *1.90, 2.84, 5.71, 9.18, 17.70* |
| without WTZZ | 48 | 2 (*2*) | 39.5, 50.5, 63.5 | *39.8, 51.0, 63.5* | 1.81, 2.75, 6.61, 9.18, 17.70 | *the same* |
| **BS8sr4**, simulator, 3 h | 61 | 0 (*0*) | 55.0, 63.5, 75.0 | *58.5, 65.5, 75.0* | 2.40, 2.72, 3.21, 3.35, 5.14 | *2.42, 2.71, 3.21, 3.53, 5.17* |
| **BL8sr4**, simulator, 5 h | 61 | 0 (*0*) | 65.0, 90.5, 99.0 | *69.5, 91.5, 101.0* | 2.44, 2.82, 3.32, 3.65, 4.10 | *the same* |

What stays as it was: the GPS-only networks, and set A (RGS8 and RGL8, 20 receivers on day 145), which is not run at 4.

### What it does not show

- Judge 2 cannot see an integer that the two-system start has wrong as well.
- The value 3: not run for GPS-only.

### To do

1. The slope of the air at POHN and CIBG, the cause of G3's miss.
2. The GPS-only networks' built-in users at 4: not rerun.
3. Set A at 4: not run, 40 starts.

## 2026-12-08, 15:45: the wide lanes that come in through the plain cap

**None of the 591 is wrong by either judge. The cap and `wl_rounding_adds` stay as they are, and no run is made** (the managing session's
decision, in the author's absence). A desk study of the entries at the armed fixing mask of 20 degrees, with two systems; full account in
`WL_CAP.md`, where the forecast and the bars were written before the first was judged.

### The keys

All under `estimation.ambiguity_resolution`, as in the GPS + Galileo reference files.

| | key | rule |
|---|---|---|
| the cap | `wl_max_frac`, not set: the loader's 0.40 | the fraction plus three stated sigmas is at most 0.40 cycle |
| the rounding test | `wl_admit_rounding_test` true, `wl_rounding_alpha` 1e-6, `wl_rounding_receiver_scale` true | the odds of a wrong integer are at most one in a million for 120 s, with the sigma times the receiver's own scale |
| how the two join | `wl_rounding_adds` true | either one lets the lane in |
| the newcomer test | `wl_newcomer_settle_test` true | Galileo only, while a set is held: the float has not drifted over the last 20 searches |

- **Only SCRZ and UTQI have such entries,** because the receiver's scale is about 3.9 and 2.3 there. At the other 14 receivers its median is
  under 1, where it does nothing.
- **What would make the rounding test bind:** `wl_rounding_adds` false, or `wl_max_frac` 0.

### The 591, of 7,217 entries

| | entries | other runs agree | the code's own mean reads right | read by neither |
|---|---|---|---|---|
| SCRZ, GPS | 146 | 125 | 137 | 5 |
| SCRZ, Galileo | 160 | 153 | 140 | 2 |
| UTQI, GPS | 188 | 175 | 90 | 10 |
| UTQI, Galileo | 97 | 95 | 85 | 2 |
| **all** | **591** | **548** | **452** | **19** |

- **474 read right on evidence of their own, 98 more only by runs that share most of their code, 19 by neither.** The 19 read within 0.28
  cycle too, but with a sigma over the bar.
- **The second judge** is the Melbourne-Wubbena mean of the whole arc, 00:00 to 10:00, against the search's reference satellite. It calls the
  one known wrong lane wrong: E23 at 155_scrz 5 h, held at a mask of 25, reads -0.95 +- 0.17. On 5,634 entries at the other 14 receivers it
  reads 0.22 cycle at the 95th percentile and 0.53 at most; wrong begins at 0.65.
- **The odds overstate the danger.** Added up, the rounding test's own odds say that 16 of the 591 should be wrong.

### The cost, if the rounding test bound

| | SCRZ | UTQI | the other 14 |
|---|---|---|---|
| entries refused at their time | 306 of 399 | 285 of 503 | 0 |
| held satellite-minutes that rest on such lanes | 73 % | 53 % | 0 |
| first lasting sets with such a lane | 16 of 16 | 12 of 15 | 0 |

- **SCRZ would lose hours.** All its first sets are made of cap lanes alone, at 16 to 45 minutes. In the runs that never fix (days 143 to 147),
  the rounding test has four lanes ready after 64 to 279 minutes. So a hold sooner than that is unlikely.
- **UTQI:** of the 12 sets, nine keep 4 to 11 other lanes and might hold near their present time; three keep one lane and would be later.

### What it does not show

- A third receiver with code as poor as SCRZ's or UTQI's.
- The simulator's entries, which were not counted.
- What becomes of a held pair when the search's reference changes, if the rounding test bound.

**Added 2026-12-08, 16:00: the older readings of held wide lanes stand.** The judge above has the antenna offsets in. Two older tools lack them,
and `WL_CAP.md` first called what they had named "not safe". That was too strong: read again with the offsets, every verdict stands
(`HELD_MW_REREAD.md`).
