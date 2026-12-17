# USF: the user keeps a float through a satellite's unsettled time

**STATUS**

- **id:** USF
- **topic:** user-ar
- **status:** open
- **summary:** Until the network has settled a satellite, its stream marks that satellite at every epoch, and the user restarts both of
  its ambiguities each time. The key `network.closed_loop.unsettled_float` keeps their ionosphere-free part instead. Default off, armed
  nowhere; its runs on the global network (2026-12-07) and on the dense Oregon network (2026-12-17) were each stopped
  by a line set beforehand. A float run beside the fix, read as an alarm for a wrong set (2026-12-17), was stopped by
  its two bars.
- **source:** the design `D:/GnssProcessorSupport/gates/unsettled_float/DESIGN.md` (2026-12-05); the specification and the results of
  the first runs, `UNSETTLED_MARK_SPEC.md`, `MARK_FORECAST.md` and `UNSETTLED_MARK_STAGE1.md` in
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`. The Oregon runs: `USF_OREGON_SPEC.md` (forecast and results) and
  `WRONG_HOLD_1217.md` (the wrong set read at the desk) in `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/`.

**Outcome.** Default off and armed nowhere. Two stages were stopped by lines set before them. On the global network (2026-12-07,
74 GPS-only starts) a kept float that stated less error was refused at one satellite and held the others back. On the Oregon network
(2026-12-17, 294 starts) the kept float is nearer its integer and states its error honestly (z 0.99 against the control's 0.69), and the
GPS-only first hold comes 4 minutes sooner, but one start holds a wrong set for 121 minutes at 0.20 to 0.40 m. With two systems the key
gains nothing. The key stays off and no larger stated sigma is built. A float run beside the fix, read as an alarm
(position test over 1.2 times its line and 5 cm apart), meets neither bar in every case and is not built.

## 2026-12-08, 00:44: the key and its first runs

The key was built on 2026-12-05 (`ad4b8ed`, 19 unit cases, merged in round 12) and had no card. This one is opened with its first
runs, made on 2026-12-07. Their lines were written before them.

### What the key does

- **Today:** while a satellite's two integer flags are not both up, both phase counters step at every emission, and once more when they
  rise. At each step the user restarts both ambiguities.
- **With the key** (`step_variance`, the form that was run) the ionosphere-free part of the two is kept. The other direction is freed at each
  mark, and the step of the correction is added as variance.
- **Still restarted:** the user's reference satellite, and a satellite without two earlier epochs.
- **Unchanged:** an unsettled satellite cannot be fixed. That bar reads the stream and not the restart.

**Two faults of the key as it was run,** found at the desk the same day:

1. It reads clock plus phase bias, where the applied correction is clock less bias. By the desk's count this only makes it too cautious.
2. It keeps a pair that is held. This happens at four starts of the baselines and at none of these runs.

Both are mended on `user/applied-correction-2026-12-07` (`dc35bd7`), which is neither compiled nor merged.

### The forecast

Desk only, float only (`MARK_FORECAST.md`):

- **Never keep the float unconditionally.** The one real step in view (G19, day 153, 6 cm) would add 1.2 m at WTZZ and 1.4 m at UTQI, over
  twice the stated error. The key is safe there, since it adds the step as variance.
- **The gain is early, and day 146's.** For the twelve below it gave 21 cm (26 now, the middle of eleven). The runs gave 17.

### The runs

**77 runs, GPS-only, starts of 5 h,** engine m1207r30, `C:/GnssProcessorSupport/runs_usf`: 52 simulator starts with such marks, the 16 of
day 146, the six of day 153 that saw G19 step, and three controls. *The twelve* are the starts of day 146 with three or more marked
satellites.

| line that stops it | found | |
|---|---|---|
| 1. the controls | 3 of 3 the baseline's to the byte | pass |
| 2. the key acts | at all 73 starts where it must | pass |
| 3. wrong integers | simulator: 0 in 188,510 satellite-epochs; field: 0 in 319 arcs | pass |
| **4. errors stated too small** | **146_kokb 45 minutes more over three stated sigmas, 146_chti 7 (5 allowed); all starts 347 to 395 minutes** | **stop** |
| 5. worse after a real step | none of 42 starts, 13 better | pass |
| 6. a held pair kept | none | pass |

| line for a gain | found | |
|---|---|---|
| 1. the twelve hold sooner | 6 of them (8 asked), the middle by 1.5 minutes (5 asked) | missed |
| 2. their error in minutes 5 to 60 | the middle ratio 0.77 (0.75 asked) | missed |
| 3. 146_ascg halved | 135 to 65 cm | met |
| 4. the simulator | 35 starts hold sooner, 1 later | met |

*Not the line: without WTZZ the ratio is 0.71 and still 6 hold sooner. Line 4 without 146_kokb is 338 to 341 minutes. 146_chti is a
threshold: its height is half a centimetre further off, in hours where it is 9 cm off in both runs.*

**Why it fails at 146_kokb and 146_quin,** in the report's own words:

> *146_kokb.* The kept float is the nearer of the two. It is refused because it states less error. The integer is right: -0.03 cycle at the
> known position. The test refuses the set, not the satellite, so the holds run out as satellites set. From 04:40 the height is 8 to 12 cm
> off, with 3 cm stated.
>
> *146_quin:* the same, with no minute over three sigmas. Both runs refuse G04 from 02:40. The baseline lets it in at 03:24:00 (0.121
> cycle, 3.076 of 3.090); with the key it is 3.745 then, and G04 gets in at 05:36:30. Hours 3 to 5: 2.6 to 3.6 cm.

At 146_kokb, 02:43:00, G04 is 0.189 cycle off the integer with 0.060 stated in the baseline, which passes the test (3.126 of 3.144). With
the key it is 0.157 off with 0.042 stated, and is refused (3.712). The baseline passes by a hair at both starts. *With the sign mended the
key would state still less error, so the mend will likely not help here.*

### The decision

**The key stays off and unvalidated; no second stage.** Decided by the managing session in the author's absence. Its own reading of the
traces agrees with the figures at 146_kokb and 146_chti and with the controls. The gain is at starts made before the network has
converged, which the evaluation standard excludes.

**Open, the author's:**

1. The stated error of a kept float.
2. A whole set refused for one satellite.
3. The regional case: on the Oregon network every satellite pass opens unsettled, for 28 minutes in the middle. The simulator's result
   speaks for it.

## 2026-12-17, 00:00: the regional case, the Oregon network (294 starts)

Source: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/USF_OREGON_SPEC.md` (forecast written 2026-12-16 22:18, before
the runs; results in its section 7) and `WRONG_HOLD_1217.md` (the wrong set, read at the desk on 2026-12-17). Engine
m1216r33 (sha256[:16] 2b1777d92b3f5f59, the Release of fa9d826), the users MCSO, TDLS, COND, UKIA, CABL, OAKR and P381,
2026 days 316 and 318, seven start hours, 3 h starts, 98 a row, every exit 0. Runs: `D:/GnssProcessorSupport/runs_oge/`,
`_rap_OGcaK_*`, `_rap_OGcaU_*`, `_rap_OGcbU_*` (the base `_rap_OGcb_*` is card ORG4's). Marks: shown unless marked.

The rows: OGcaK is GPS only with the regional pair and the key off (the control, equal to the earlier row OGca of
m1216r32 to the byte at 98 of 98 starts). OGcaU is the same with the key at `step_variance`. OGcbU against OGcb is the
same pair of rows with two systems.

| line | GPS only with the pair, OGcaU against OGcaK | two systems with the pair, OGcbU against OGcb |
|---|---|---|
| the key acts | entered 637, kept 32,779 satellite-epochs, settled 572, lost while unsettled 9 | entered 1,092, kept 56,386, settled 964, lost 15 |
| integers | **one wrong set: 318_18_oakr, minutes 58.5 to 179.5, 3D 0.20 to 0.40 m with 0.024 to 0.029 m stated. G08 and G30 held 1 to 2 cycles off the control's** | 0 different (GPS 399,911 and Galileo 338,118 satellite-epoch-signals) |
| holds lost | 0 | 0 |
| minutes over three stated sigmas | **122.0 against 14.5 (bar 24.5): fails**, all at 318_18_oakr | 0.0 against 0.0 |
| first lasting hold, median | 37.75 to 33.75 min (71 sooner, 0 later) | 8.50 to 8.50 min (12 sooner, 0 later) |
| the 18:00 starts, days 316 and 318 | 85.0 and 78.0 to 63.0 and 59.0 min | 8.5 and 12.5, unchanged |
| settled 3D median (from minute 60) | 1.27 to 1.12 cm | 0.96 to 0.91 cm |

### The two facts, side by side

The kept float against the integer the same pair is later held at in the same start, in narrow-lane cycles, in the first
5 minutes after the satellite settles (settles 30 minutes or more into a start, reader `og_usf_offset.py`):

| | offset, median | stated sigma, median | z, root mean square |
|---|---|---|---|
| GPS only, kept float (415 settles) | 0.059 | 0.087 | 0.99 |
| the same pairs and epochs in the control | 0.070 | 0.150 | 0.69 |
| two systems, kept float (647 settles) | 0.047 | 0.081 | 0.94 |
| the same in the control | 0.053 | 0.125 | 0.62 |

1. **The kept float is nearer its integer and honest:** its stated sigma is about its true error (z 0.94 to 0.99).
2. **The fixing tests live on the margin of floats that state about 1.5 times their error:** the control's float states
   1.45 to 1.6 times its error (z 0.62 to 0.69), and the ratio 4, the success rate 0.99 and the pair test were set on
   floats of that kind. An honest float takes the margin away. At 318_18_oakr the wrong set was taken at a success rate
   of 0.99003 against 0.99 and a ratio of 4.12 against 4.0, the nearest its bars of all 196 Oregon opening fixes (no
   right start lower in both). The control at the same epoch had a success rate of 0.821 and was refused. Stage 1's
   G04 at KOKB is the same mechanism with the opposite outcome (a right set refused by the pair test).

The second fact likely explains the minutes that the user's phase-colour dose gains (card
[PCD](PCD-USER-PHASE-COLOUR-DOSE.md)): a dose that makes the float state its error honestly passes the same tests sooner
and nearer their margin. Not measured: the dosed float's offset against its later integer before the hold.

Likely, not built: to keep the control's margin, a kept float's stated sigma would be multiplied by about 1.4 (GPS only)
to 1.5 (two systems) in its first 5 minutes after it settles. The global network gives no like reading (after minute 30,
0 of 6 settles of stage 1 are read before their hold).

### What the user's own tests said at the wrong set (desk)

From the fix to the end of the start (121 minutes): the post-fit phase within 2.76 of its stated sigma and the code within
2.16. The innovation identification named nothing (the named reset is set in the GPS-only Oregon cases). The gross-row
test declared nothing, the jump tests flagged no held satellite, and the pair test refused joins at 27 epochs (a right
start of the same receiver on the other day has 28). One pair joined after the first set, and the control took 9. Read
with two older wrong sets (154_utqi, global GPS only, and 154_wuh2, global two systems with the pooled dose of card PCD),
no reading of the user's own separates all three from the right starts of their sets while held. The held set's share
of the searched pairs separates the two GPS-only ones from 10 minutes after the hold, and the regional plane's
ionosphere test the Oregon one from minute 85.5 (`WRONG_HOLD_1217.md`).

### The decision

Decided by the managing session on 2026-12-17: the bar holds, one wrong hold, and the key stays off. No build for a larger
stated sigma: in the stage's case (two systems with the pair) the key gains 0.0 minutes, so a mend would serve GPS only
alone. Of the open items of 2026-12-08, the third (the regional case) is answered. The first (the stated error of a kept
float) is measured above and not mended. The second (a whole set refused for one satellite) is not read here.

## 2026-12-17, 02:50: a float run beside the fix as an alarm (stopped by its bars)

Sources: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/SEPARATION_SPEC.md` (sections 1 to 6) and
`CALIB_WRONG_SPEC.md` (sections 1 to 9), each with its forecast and bars written before its runs and readings. Engine
m1216r33 (sha256[:16] 2b1777d92b3f5f59). Runs: `D:/GnssProcessorSupport/runs_oge/` and `D:/GnssProcessorSupport/runs_dose/`,
the rows named below. Shown unless marked.

**The question.** Could the user have seen the wrong set of 318_18_oakr (section of 2026-12-17, 00:00) by running the
same start as a float beside it? The float twin is the same case with `network.closed_loop.ar_mode` 0 (the key
`estimation.ambiguity_resolution.mode` does not reach the built-in user, ledger row of `network.closed_loop.ar_mode`).
At each held epoch: d = held position minus the twin's, D = the twin's covariance minus the held one's, T3 = d'D^-1 d on
the positive eigenvalues of D, against the chi-square line of 3 degrees at 0.999 (16.27).

**What was found, in order.**

1. At the chi-square line the three known wrong sets speak 11.5 to 47.5 minutes after their hold (318_18_oakr Oregon
   GPS, 154_utqi global GPS only, 154_wuh2 global two systems), but right starts speak too: 13 of 97 and 11 of 98 on
   Oregon GPS, 15 of 47 (956.5 minutes) on global GPS only, 7 of 50 on global two systems.
2. One factor on D per case, fitted on the right starts of half the days and judged on the other half: Oregon 1.01 to
   1.24, global GPS only 5.04 and 5.85, global two systems 1.27 and 3.71. On Oregon the stated covariances are close to
   honest, on the global network they are not, and no single factor serves every case.
3. WTZZ (global, three days): the two positions differ by 1 to 3 cm in a direction of north with up that the fix states
   to 3 to 4 mm, and the difference repeats from day to day at the same hour. A line on T3 alone raises that alarm on a
   harmless difference.
4. Wrong holds made on purpose, with the fixing tests opened in case files (ratio 1.2, success rate 0.5, the four pair
   tests off, the per-pair bound `nl_max_per_pair_frac` 0.5, `max_position_sigma_m` 0.15, the wide-lane rounding test
   off, on global GPS only kept at a level of 0.5 because its fallback bound held the wide lane back): Oregon GPS with
   the pair 12 of 98 starts, Oregon two systems with the pair 0 of 98, global GPS only 10 of 49, global two systems 14
   of 50. 35 of these 36 are over 10 cm (the other 0.062 m), and the user's own tests released none of them.
5. The grade of a held integer: the user's ambiguities are differenced against a pivot satellite, so the frame is taken
   from the pivot. The median over satellites, used until then, missed a wrong integer shared by every compared
   satellite (316_09_oakr of the opened GPS row: 0.32 m off, graded right). Every integer count of 2026-12-16 and 17
   (35 readings) was read again in the pivot frame: every 0 stays 0, and the three counts that were not 0 stay at the
   starts already named.

**The last reading.** Set by the managing session before step 2 was read: the alarm speaks when (a) T3 is over 1.2
times its line (Oregon's factor, every case) and (b) |d| is over 5 cm, the bound the float's own sigma must reach before
the user may fix. Bar 1: no right start over the alarm for more than 5 minutes (all days). Bar 2: of the wrong holds
over 10 cm, at least 9 of 10 found within 30 minutes.

| case | bar 1: right starts over more than 5 min | bar 2: opened row, over 10 cm found within 30 min | both |
|---|---|---|---|
| Oregon GPS with the pair | 0 of 97 and 0 of 98 | 9 of 12 (the others at 32.0, 33.0, 34.0 min) | no |
| Oregon two systems with the pair | 1 of 98 (318_03_oakr, 13.0 min) | no wrong hold made | no |
| global GPS only | 3 of 47 (WTZZ on two days, 154_pohn) | 4 of 9 | no |
| global two systems | 1 of 50 (155_utqi, 9.5 min) | 14 of 14 | no |

The known wrong sets at this alarm: 318_18_oakr 27.5 minutes after the hold, 154_utqi 13.5, 154_wuh2 50.0. No wrong
hold stays under 5 cm.

**The decision.** By the managing session's rule, set before the last reading: no case meets both bars, so the alarm
stops here. No key and no build.
