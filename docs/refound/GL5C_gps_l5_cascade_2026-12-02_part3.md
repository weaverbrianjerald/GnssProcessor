# GL5C part 3: the closing E26 row of the L5 step (card GL5C, from 2026-12-03 night)

**STATUS**

- **id:** GL5C-part3
- **topic:** network-vehicle
- **status:** open
- **summary:** The results of card GL5C from the closing E26 row on, in a file of their own because part 2 reached the 60 KB bar. The row: the complete GPS L1/L2/L5 network posture with the cut certification on round 3's engine (days 143 to 147 and the simulator), 85 three-band users with the user's MW zero-estimate rule and 85 dual users on the same products, graded against the two-band reference row `agu3_rpbx`, with the wrong-looking holds beside the medians.
- **code:** `int/2026-12-01` at 9580e4b (round 3: `net/cut-certify-2026-12-03` at 2ba73ce merged as c6fc4ef); engine `gnss_processor_m1203r3.exe` (sha256[:16] 81897a77999c64b1).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_e26l5c_{s,n143,n144,n145,n146,n147}_6`, users `_rap_agu3_e26l5c_<doy>_<site>` and `_rap_agu3_e26l5cd_<doy>_<site>`; tools and readings `D:/GnssProcessorSupport/gates/gl5/e26c/`.
- **2026-12-27:** engine `gnss_processor_m1227r51.exe` (sha256[:16] b50ee597a135b7da); runs `D:/GnssProcessorSupport/runs_l5/`; tools, frozen forecasts and readings `D:/GnssProcessorSupport/gates/full_network_1227/signals/`.
- **2026-12-28:** branches `fix/third-carrier-handover-states-2026-12-28` and, above it, `user/receiver-bands-2026-12-28`; engine `gnss_processor_l5pivot1228c.exe` (sha256[:16] 608de19592a27749); tools and forecasts in the same folder, the cluster's tables `D:/GnssProcessorSupport/gates/hpc_1227/results/`.
- **2026-12-28, 48 whole days:** the reference files of 6573892 (on `main` with 8f3cee2), the cluster's engine r56g (sha256[:16] 0a60e4938b9fb17b); tables `D:/GnssProcessorSupport/gates/hpc_1227/batch48/`, frozen forecast, programs and result `D:/GnssProcessorSupport/gates/full_network_1227/signals/batch48/`.
- **2026-12-28, whole days and mends:** branch `fix/third-signal-restart-after-gap-2026-12-28`; the cluster's traces and tables `D:/GnssProcessorSupport/gates/hpc_1227/l5_24h/`, `hpc_1227/results/`.
- **source:** [GL5C part 2](GL5C_gps_l5_cascade_2026-12-02_part2.md) (the drift estimate, the E26 row `e26l5`, the cut certification); the managing session's orders of 2026-12-03 21:13 (item B) and 23:40 (the reading of the wrong-looking holds).

**Outcome.** The network side of L5 is sound over six hours: 0 wrong integers on the simulator, no pair integer changed on any observed day, its phase stated three times weaker (`network.extra_band_phase_sigma_scale` 3); the receivers stay on two bands (`network.closed_loop.frequency_mode` "dual"), because L5 in them brings late first fixes. **2026-12-28, eight whole days** (last section): two defects of a network with a third signal found and mended without a setting; no wrong number more than today's network and no harm at the receivers, but two frozen lines missed, mostly by the hour at which the station test takes a disturbed station out. Not armed. **Measured again beside three harmless changes (last section):** a hint of harm, not shown. The next form of the station test comes first, then L5 on days it was never read.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-03 (night): the closing E26 row

**The item** (managing session, 2026-12-03 21:13, item B): after round 3's engine, the closing E26 row of the L5
step. Networks `_rap_e26l5c_n<doy>_6` for days 143 to 147 and the simulator: the e26l5 network (cascade, re-host
keep, one L5 family, the drift estimate) plus `network.ring_fix.cascade_cut_certify`, nothing else. Then 85
three-band users with `estimation.cycle_slip.mw_zero_slip_is_outlier` on and 85 dual users on the same products as
the control, both through the standard arm maker.

Every run exited 0 (6 networks, 170 user starts), one-slot tickets at priority 05. The engine was copied unchanged
with its own DLLs into `gates/merge_1203r3/x64-Release/`, because `rapid_arm.py run` accepts only an `x64-Release`
path; the hash was checked after the copy. Each user config differs from its e26l5 or e26l5d twin only in the key
and the product path; the users were made with the arm maker of the round 3 checkout, whose loader reads the user
key.

### 1. Networks

`arm_reading.py --hour-origin ringfix`, against e26l5 (the same posture before the certification, engine gl5h) and
against the two-band networks that `agu3_rpbx` replays (`_rap_sfc_n<doy>_6`, simulator `_rap_usd_s_6`):

- *Pair (L1C/L2W) held share against e26l5:* within -0.21 to +0.60 points in every hour of every field day; the
  simulator within +0.03.
- *Third band (L2W/L5x) held share against e26l5, hours 1 to 6:*
  - day 143: +6.94, +0.85, +2.67, +3.92, +3.44, +3.94 points;
  - day 144: +6.90, +1.30, +1.08, +1.89, +2.05, +3.94;
  - day 145: +3.02, +0.51, +2.22, +2.09, +3.04, +5.30;
  - day 146: +1.93, +3.01, +3.25, +2.45, +3.21, +7.30;
  - day 147: +0.98, +1.90, +0.33, +0.70, +1.48, +5.03;
  - simulator: +0.19, +0.12, +1.06, +2.37, +0.29, 0.00.
  In hour 6 the third band holds 87.1 to 90.2 % on the field days and 97.1 % on the simulator.
- *Held integers differing free of frames against e26l5:* 0 for the pair and the third band, every hour, every day
  and the simulator.
- *Pair against the two-band networks:*
  - hour 1: +2.41, +2.80, +8.99, +1.35, +2.66 points (days 143 to 147), simulator +3.29;
  - hour 2: +1.09, +0.84, +2.06, +3.33, +1.40, simulator +5.14;
  - hour 6: +0.03, -0.62, -0.80, -1.67, -0.66, simulator +0.78.
  The integers are equal free of frames except on day 146, where 205 open components in hours 5 and 6 are the GUAM00GUM
  episode (G30, G20, G19 from minute 250). It already stood in the e26l5 row and is not added by the certification.
- *Simulator truth audit:* 221,925 held link-epochs right, 0 wrong, decisions wrong 0. The simulator's two-band base
  `_rap_usd_s_6` has products byte-identical to the replay base `_rap_sb1203_m1203r3_s_6` (integration, 2026-12-03).

### 2. Users

Pooled over 85 starts, paired by receiver, with the managing session's definitions (`mgr_e26_check.start`: settled
= 3D median from 3,600 s on; to 10 or 5 cm = the first epoch from which the error stays below for 30 epochs; hold
share after 60 min = epochs with a hold). The managing session re-computed every median from the same 255 traces and
found them equal.

| row | settled cm (paired) | to 10 cm min (paired; reached) | to 5 cm min (paired; reached) | hold after 60 min, median of starts / pooled |
|---|---|---|---|---|
| `agu3_rpbx` (reference) | 2.40 | 40.75 (84) | 55.00 (71) | 95.0 % / 78.2 % |
| three-band `e26l5c` with the zero-estimate rule | 2.58 (-0.025) | 40.0 (-0.5; 83) | 53.8 (-1.0; 68) | 95.8 % / 77.8 % |
| dual `e26l5cd` on the same products | 2.56 (-0.03) | 41.5 (0; 83) | 53.0 (0; 70) | 97.1 % / 76.5 % |
| three-band against dual | (-0.045) | (-0.5) | (-0.5) | |

- Starts worse or better by more than 1 cm settled, or more than 5 min to 10 or 5 cm, or reaching a threshold in one
  row only:
  - three-band against the reference, 30 worse and 33 better;
  - dual against the reference, 14 and 8;
  - three-band against dual, 27 and 33.
  The row before the certification (e26l5) had 30 and 33.
- The zero-estimate rule at work (`rt_engine.log`): 466 "MW outlier, no slip" lines in 53 of the 85 three-band starts,
  452 of them on the L2/L5 lane (L2W/L5Q 233, L2W/L5X 219).

### 3. Wrong-looking holds, beside the medians

The medians do not show the whole cost. A wrong-looking hold here is a hold with a 3D error above 20 cm, lasting
longer than 5 min (the managing session's count). The counts:

| row | episodes |
|---|---|
| reference `agu3_rpbx` | 2 |
| three-band closing row | 5 |
| dual on the three-band products | 4 |

- **146_wuh2.** The reference stays at 9 to 13 cm, with 4 to 5 satellites held from 04:44. On the three-band products:
  - *The dual user* fixes 5 satellites at 03:49:30 with its float at 26 cm and stays at 31 cm for 55 min. From there
    to the end it is 50 to 104 cm (129.5 min with a hold; ZWD 5 cm off). The same episode stands in the e26d row, so
    the certification did not add it. It is a user gate matter: the per-pair odds gate refuses that fix.
  - *The three-band user* logs at 05:13:30 "AR release: 1 satellite, 3 keys refloated (partner refloat 17)" and at
    05:14:00 "AR release: 2 satellites, 6 keys (partner refloat 19)". Every hold leaves, and the position steps
    0.9 m in one epoch, then stays 50 to 98 cm to the end of the run. In e26z the user has no hold there; in e26l5c it
    has one from 05:19:30, which is the fifth episode. The G06 single-satellite mark at 05:13:30 is in the reference's
    log too and costs nothing there, so the products are not the cause. The managing session sends this case to the
    user side.
- **146_pohn.** The dual user equals the reference. The three-band user holds nothing all run (5 to 12 cm against
  4 to 9 cm).

The sentence "the three-band network costs the two-band user nothing" holds for the medians only.

### 4. Where the L5 step stands

The network side of L5 is closed:
- sound on the simulator (221,925 held link-epochs right, 0 wrong);
- integers equal free of frames to the row before the certification on every field day;
- the third band raised by 0.1 to 7.3 points by the certification, with the pair unchanged.

The user side carries the two cases above (146_wuh2's three-band release, 146_pohn's three-band start without a
hold) and the dual user's fix that the per-pair odds gate refuses. The managing session brings this row to the author,
whose decision it is whether the posture is armed. Nothing armed.

## 2026-12-27: L5 beside GPS and Galileo on today's reference files, in short sets

**The order.** The author, 2026-12-27: the full network with every system, signal and channel; and, the same morning,
runs of minutes until a form is stable, the six-hour runs once at the end. Step 2 of that program
(`gates/week_1221/orders/full_network_1227.md`) begins with GPS L5. The bar is the author's adoption rule of that day:
the whole numbers of the record stay and the receivers stay within a few millimetres.

**The posture.** The two-system reference file plus the L5 set of this card (the cascade `G:L1C/L2W>L5Q` and `>L5X`
with its odds gate, consistency test at 0.001, monitor, settle test, tree, re-host keep and cut certification; the
drift estimate; one L5 family; the free receiver and satellite columns). New against part 2: Galileo is in the network,
the sign rule (`network.ring_fix.sign_release`) is on, and no code-bias file is read. Each arm was compared key by key
with its two-band twin: only the settings of the set differ.

### 1. The whole numbers

| Run | Link-epochs compared with the two-band network | Different, free of frames |
|---|---|---|
| Simulator, 00:31 to 02:30, against the truth | 98,710 of the pairs, 48,736 of L5 | 0 wrong, 0 wrong |
| Day 144, 00:00 to 02:45, L5 as stated | 151,352 | 0 |
| The same, L5's code weighed down 100 times | 152,947 | 0 |
| Day 144, L5's phase stated 2 times weaker | 152,271 | 0 |
| Day 144, L5's phase stated 3 times weaker | 152,548 | 0 |
| Day 146, 00:00 to 04:45, phase 3 times weaker, the files adopted on 2026-12-27 | 151,139 GPS, 150,159 Galileo | 0, 0 |

The wrong pair integers that L5's code brought in early December do not come back, with or without a lower weight of the
code. The lower weight is not needed.

### 2. L5's phase is less accurate than it is stated

As stated (2 mm at the zenith, like the other phases), L5 costs the pair right holds. On day 144 the sign rule lets 16
holds go on satellites that send L5, against 2 without L5, and bars each integer for an hour; no integer was wrong.

- L5 disagrees with L1 and L2 by a standing 1.6 mm a link (root mean square of 45-minute means of the combination free of
  geometry and ionosphere), equal on blocks IIF and III and equal for antennas with and without an L5 table
  (`l5_fit.py`). The drift of block IIF is therefore not the cause.
- It shares the slant ionosphere with L1 and L2. The pair's residuals of such links lean 1.4 to 1.8 times as far over
  30 minutes as those of GPS satellites without L5, and the rule has one scale for all links of an elevation band.
- The filter takes errors as new at every epoch. A standing error of about 1 mm a phase weighs over half an hour
  (60 epochs) like a random one of about 8 mm.

`network.extra_band_phase_sigma_scale` states the third band's phase weaker. Day 144, cold start to 02:45:

| | without L5 | scale 1 | scale 2 | scale 3 |
|---|---|---|---|---|
| Sign releases on satellites with L5 | 2 | 16 | 4 | 3 |
| GPS pair held from 02:00 (%) | 87.27 | 85.36 | 87.26 | 87.53 |
| Galileo pair held from 02:00 (%) | 90.67 | 90.87 | 90.88 | 90.82 |
| L5 held from 02:00 (%) | | 90.9 | 94.9 | 95.0 |
| Products against the two-band network's from the second hour, 95 % (mm, whole-number frame taken out) | | 1.14 | 0.82 | 0.66 |

Scale 3 is taken: it states 6 mm, on the cautious side of the 8 mm above, and the result does not hang on the number.
In the first hour Galileo is held 0.8 points less at every scale.

### 3. A mend of the sign rule, tried and set aside

Branch `net/sign-release-phase-classes-2026-12-27` (c9bcdce, ad51470) gives links with a third band a scale of their
own. A two-band network keeps its bytes. With L5 the first build left 9 releases (forecast: 3 or fewer), because it
counted a satellite's bands from the list of carried ambiguities, which leaves out those pinned as tree edges; ad51470
counts them from the rows and is not built. The mend is set aside: it would double the rule's limit on links with L5,
and what that hides cannot be measured (the simulator offers no fair plant for this rule, card
[HLA2](../cards/network-vehicle/HLA2-SIGN-RELEASE-GPS-ONLY.md); three plants made here were let go after one epoch by
the network's fault detection under both engines). The weaker phase acts on the cause and leaves the rule as it is.

### 4. Day 146 and twelve receivers

| Hour | 1 | 2 | 3 | 4 | 5 (to 04:45) |
|---|---|---|---|---|---|
| GPS pair held, with L5 / without (%) | 36.8 / 36.3 | 86.4 / 85.2 | 87.8 / 86.9 | 89.9 / 89.0 | 90.2 / 90.2 |
| Galileo pair held (%) | 32.4 / 33.2 | 91.2 / 91.2 | 90.1 / 90.3 | 89.6 / 89.8 | 92.3 / 92.7 |
| L5 held (%) | 76.7 | 93.6 | 94.3 | 96.4 | 95.1 |

- *Receivers* (03:00 to 04:45, on L1/L2 and E1/E5a; ARHT, UTQI, DAV1, POHN, CIBG, SCRZ, WTZZ, WUH2, ASCG, BAKE, QUIN,
  KOKB): from 03:45 the middle change is +0.15 mm, the worst +0.8 (QUIN), the best -1.1. No receiver has a hold that
  looks wrong (a held set and over 20 cm for more than 5 minutes), on either network. WUH2, which had such a hold on the
  L5 products of 2026-12-03, stands at 35 mm. Its first hold comes 5 minutes later than without L5.
- *One line of the forecast missed:* VOIM loses 3.8 points of its held GPS links from the second hour. It is one link,
  G24, fixed 65 minutes later (its float waits for persistence). The station lost on day 144 as well.
- *Computing:* 1.25 to 1.7 times the processor time of the two-band network, on a machine under changing load.

### 5. What is missing

1. The six-hour check, asked on 2026-12-27 (forecast `FORECAST_long3.md`): the simulator, days 144 and 146, and the
   record's 68 receiver starts of the two days.
2. Then the record's other networks (GPS alone; days 143, 145, 147 and 153 to 155).
3. Owed by the keys' own rows: whether the re-host keep asks for a gap (card CAS, open question 4), and the count of
   `network.sat_gf_extra_band_free` at a satellite's return. On day 146 that response was never needed: 11,970
   column-epochs free, 0 carried, 0 held.
4. A receiver that uses L5 itself on these products; a saved network state with L5 in it.

All readings of this section were made once. Nothing armed.

## 2026-12-27 (afternoon): six hours on two beds, and the receivers inside an L5 network

Engine and settings as in the section before, `network.extra_band_phase_sigma_scale` 3. Runs
`D:/GnssProcessorSupport/runs_l5/`; readings `nets__rap_L5p3_sim_6.txt`, `nets__rap_L5p3_n144_6.txt`, `read_user.txt`;
frozen forecasts `FORECAST_long3.md` (85aa2bc8d3652935) and `FORECAST_user.md` (307b0cc0f918bf23).

### 1. Six hours on the simulator and on day 144

Against rerun G's networks of the same start and length:

| | Simulator | Day 144 |
|---|---|---|
| Wrong integers held, GPS and Galileo pairs | 0 of 410,905 link-epochs | |
| Wrong integers held, L5 | 0 of 219,083 | |
| Pair integers different, free of frames | 0 of 401,141 | 0 of 397,577 |
| GPS pair held, hours 2 to 6 (points) | +0.9 to +1.4 | +0.1 to +0.6 |
| Galileo pair held, hours 2 to 6 (points) | -0.1 to +0.2 | 0.0 to +1.0 |
| Galileo pair held, hour 1 (points) | +0.8 | +0.8 |
| L5 held, hours 2 to 6 (%) | 95.7 to 97.5 | 93.4 to 96.2 |
| Processor time | 1.95 times | 1.47 times |

- *A correction to the section before.* It says that Galileo is held 0.8 points less in the first hour at every scale. That
  was read on day 144 against a two-band run on the reference files before the adoption of 2026-12-27. On the files after
  it, day 144 is 0.8 points higher. Day 146 is 0.8 lower on those same files. No loss repeats.
- *One line of the forecast missed:* the simulator's processor time (at most 1.7 times was expected).
- Day 146 and the record's 68 receiver starts are still to run.

### 2. The receivers take L5 with the network

`processing.frequency_mode` and `processing.signal_priorities` are read by the network, by its built-in receiver, and by
every receiver of the record, because those are the reference files with replay settings added. With L5 in the files they
use three bands. By its default rule the integer search decides a satellite pair only when it has exactly two signals
(`filter/AmbiguityResolver.hpp`, `third_signal_float`), so such a receiver holds no GPS satellite that carries L5. On the
simulator that is all of GPS.

Twelve starts: SZZ000SIM from the network's first epoch and three hours later, and ten sites on day 144 from 03:00 for
3 h. Forms: B two bands on rerun G's products; on the products of the network with L5, D two bands, T the network's L5
settings and nothing else, F the same with `estimation.ambiguity_resolution.third_signal_float`, E the three-carrier form
of [part 2](GL5C_gps_l5_cascade_2026-12-02_part2.md). T reproduces the built-in receiver of the L5 network at all 720
epochs.

| Against B | D | T | F | E |
|---|---|---|---|---|
| Error after the first hour, day 144, middle change (mm) | 0.00 | +0.60 | +0.15 | -0.08 |
| Range over the ten sites (mm) | -0.8 to +0.9 | -4.0 to +2.3 | -11.9 to +1.6 | -11.9 to +0.6 |
| Satellites held, day 144, middle change | 0 | -3.5 | 0 | 0 |
| First hold, day 144, middle and latest (min) | 0, 0 | +5.8, +28 | 0, +12 | 0, +12 |
| Simulator from the first epoch, hours 2 and 3 (mm; B 36, 14) | 36, 14 | 59, 26 | 43, 14 | 38, 14 |
| Simulator from the first epoch, first hold (min; B 83) | 82 | 108 | 84 | 82 |

- A two-band receiver does not feel L5 in the network (D).
- L5 cannot be armed in the network's settings alone: T loses 2 to 5 held satellites and, from a cold start on the
  simulator, 23 mm in the second hour.
- F misses one line of its forecast (the simulator's second hour within 5 mm of B: +7). E meets it. No form has a hold
  that looks wrong.
- UTQI from 03:00 gets its first hold 12 minutes later in F and E. WTZZ holds 9 satellites for 12: the test on an offset
  common to the reference satellite (G25, 0.125 cycle) refuses newcomers from 03:40 to 05:09; its error is smaller
  meanwhile (4 to 10 mm against 8 to 25).
- Next: the record's 68 starts in the forms F and E (`FORECAST_files.md`), which decide the form.

All readings of this section were made once. Nothing armed.

## 2026-12-27 (evening): day 146, the record's receivers, and the station's own receiver

### 1. Day 146 in six hours

Against rerun G: 0 of 392,652 pair integers different, free of frames; GPS held links in hours 2 to 6 +1.2, +0.9, +1.0, 0.0,
-0.3 points, Galileo 0.0, -0.3, -0.2, -0.3, +0.7 (hour 1: -0.8); L5 held 93.6 to 96.4 %; processor time 1.59 times. With
the section before, L5 changes no pair integer on the simulator, day 144 or day 146 in six hours.

### 2. The record's receivers as the reference files with L5 make them

68 starts (17 sites, days 144 and 146, from 03:00 for 3 h and from 01:00 for 5 h) against rerun G's. The rule for the
choice of the form was fixed before the first was read (`FORECAST_files.md`): the three-carrier form (E) if it meets the
three deciding lines, whatever the form with `third_signal_float` alone (F) does.

| | F, day 144 | E, day 144 | E, day 146 |
|---|---|---|---|
| Middle change after the first hour, from 03:00 and 01:00 (mm) | +0.05, +0.10 | -0.20, +0.05 | +0.20, +0.30 |
| Range (mm) | -11.9 to +7.8 | -11.9 to +1.4 | -7.5 to +4.5 |
| New holds that look wrong | none | none | none |
| First hold, middle change (min) | +0.5, -0.5 | 0.0, -0.5 | 0.0, 0.0 |

- **E is taken.** F costs WUH2 7.8 mm on day 144 and its first hold 21 minutes.
- WUH2 on day 146, which lost its holds at 05:13:30 in the three-band row of 2026-12-03, holds 13 to 15 satellites to the end.
- POHN on day 146 from 01:00 holds nothing with three bands; on two bands it holds from 01:25. After two hours the
  errors are alike.
- Two-band receivers on the L5 products, the same 68 starts: middle changes 0.00 and 0.00 mm on day 144, +0.10 and -0.10
  on day 146, range -0.8 to +1.6. POHN on day 146 from 01:00 stands over 20 cm for 6 minutes (24.0 at most) in a hold that rerun G's receiver makes too (23.7 cm).

### 3. A station's own receiver

It proves a station before it returns (`network.station_verdict_return`) and takes its signals from the same files.

- On the simulator S48000SIM, taken out at 02:00 by plan, returns at its held coordinate after 118.0 minutes with L5 and
  121.5 without; 0 wrong integers held in both networks.
- Twelve starts held still: 11 settle in both forms, at the same places (middle change of the time 0 minutes). The proof's
  phase ratio (bar 0.38) is higher with L5 at all ten field sites; at UTQI the proof passes at 0.379 after 140 minutes
  for 75.
- The cause is that of the network: L5's phase disagrees with L1 and L2 by more than it states, and the residuals of L2
  rise as much as its own (GPS L2's ratio at UTQI 0.09 to 0.99). The receivers have no counterpart of
  `network.extra_band_phase_sigma_scale`. One is written, `filter.measurement_noise.third_signal_phase_sigma_scale` on
  branch `user/third-signal-phase-scale-2026-12-27`, default off, not run yet.

### 4. State

The unit of 25 settings for the seven two-system reference files is offered for arming:
`D:/GnssProcessorSupport/gates/full_network_1227/signals/ARM_READY_L5.md`. The second reader, slipmove-r50b, agrees without a
condition (`SECOND_READING_L5_slipmove.md` beside it: 25,096 readings of held pairs on days 144 and 146 against rerun G,
none different; 0 wrong of 1,630 decisions on the simulator). From that reading: the receivers gain nothing in accuracy (10
of 68 better by over 1 mm, 11 worse), the 95 % error of SCRZ on day 144 from 01:00 goes from 38 to 55 mm, and no run has a
stop of the whole network or an earthquake with L5. The other readings of this section were made once. Nothing armed.

## 2026-12-28, night: the full set on the cluster; not armed; a defect of the receivers' handover; the receivers on two bands

Order of the managing session of 2026-12-28 00:10. Runs of the author's cluster session (engine of b370dc0 on Linux: 0
integers different from Windows in the record's observed networks, receivers equal to 0.1 mm); files of b370dc0 (A) against
the arming branch 349c031 (B: 25 settings and the weight of a third signal at 3). Its page:
`D:/GnssProcessorSupport/gates/week_1221/reports/hpc_01.md`; tables `D:/GnssProcessorSupport/gates/hpc_1227/results/`. The
868 standard starts were read here as well; the 1,560 pairs of shifted starts are the cluster session's reading.

### 1. What the full set shows

| | B against A |
|---|---|
| Networks | no integer of the two bands different, in any |
| 312 observed starts, two systems: change after the first hour | middle -0.1 mm, range -11.4 to +26.1 |
| the same: first lasting fix | sooner 127, later 59; middle 0, mean +0.2 min; over 10 min later 6, sooner 5 |
| 1,560 pairs, starts shifted by up to six epochs: first fix within 10 minutes | 19.5 against 17.2 % |
| the same: first fix over 30 min later, sooner | 12, 5 |
| the same: lasting fix lost, gained | 3, 2 |
| the same: error after an hour over 5 mm worse, better | 7, 42 |
| Worst | SCRZ, day 145, begun six epochs early: 5.3 m wrong from 02:10 to the end, no hold, no alarm |

- **Not armed.** L5 and the weight wait; their form is decided in round 54's group.
- **The gain at one receiver.** WTZZ, the built-in receiver, is 5 to 21 mm better in hours 4 and 5 on days 143 to 147 with
  L5 in the receiver, 1 to 3 mm on days 153 and 154; with L5 in the network alone the gain is gone. No other of the 17 sites
  gains 0.5 mm at the middle of its 16 starts. Section 4 of 2026-12-27 says that the receivers gain nothing in accuracy: for
  WTZZ that is wrong.
- **The late tail:** WUH2 on day 143 from 03:00 fixes at minute 118 for 18.5 (at 9 of 13 start times), POHN on day 155 at
  minute 63 for 18. Neither the forced handover nor a wrong integer is behind it.
- **Its cause, read at UTQI** (day 144 from 03:00, first hold at minute 45 for 32): L5's rows make the wide lanes look 1.3
  times sharper (G25 0.116 to 0.087 cycle), so more pairs enter the search while their narrow lanes are 0.3 to 0.5 cycle off.
  The best set is the right one from minute 15 on, in all but one epoch. It misfits by 3.0 a pair, for 1.3 on two bands, and
  the ratio test refuses it until minute 45. With L5 floating and with L5 decided the search is the same to the digit, and
  the misfit is the same at a phase weight of 1 and of 3. L5's code is suspected and not shown.
- **At WUH2, in its own logs** (day 143): on two bands the search over all ten pairs is refused, the search over the seven
  that the wide-lane rule admits by itself fixes at minute 18. With L5 the rule admits every pair from minute 8 (on two bands
  G09 at 59 % of the epochs, G21 77, G11 82), so nine of the ten stay in the second search, G09 and G11 among them, and the
  ratio stands between 3.0 and 4.0 until minute 65, with 10 pairs or fewer. The best set is the one held at the end, at every
  epoch from minute 18 on.
- **POHN, day 155:** the best set is the one held at the end as well, but for G30, which wavers between two values until
  about minute 25. At both the early fix comes back when the L5 of one satellite is left out (WUH2 G04, G06 or G09; POHN G09
  or G30), and at POHN on day 146 with G03.

### 2. The defect and its mend

`estimation.ambiguity_resolution.ewl_pivot_handover` asks once for a reference satellite that sends L5 and bars every
satellite that does not, the present reference too. At SCRZ the only satellite left, G27, had come back in that very epoch
and had no states. The election had nothing else to take, the handover from G16 converted nothing, and the states stayed
relative to G16 while the rows were differences against G27. 107 of the 868 standard starts make the request; none lands so.

**Mended** on `fix/third-carrier-handover-states-2026-12-28` (509dc77, a68f088, 0099390), without a key, because the setting
is off in every reference file: the request is made only when a satellite with the third carrier has states of its own, both
ambiguities and the ionosphere, and is not barred by a request still pending (`PivotManager::forcedHandoverCanLand`). Until
then it is asked again each epoch. Six unit cases (`PivotNeedsState`). Second reader userside, agrees
(`D:/GnssProcessorSupport/gates/userside_1221/second_l5pivot/READING.md`).

**The case**, on the cluster (`results/scrz.txt`): SCRZ begun six epochs early follows the receiver on two bands: 168, 381
and 78 mm at 02:10:30, 02:30 and 03:00 for 172, 391 and 89; without the mend 3,803, 6,531 and 5,221. First hold after it at
03:09:30 in both.

**The first form was too wide.** 509dc77 and a68f088 also waited for the elevation threshold of the reference satellite. Over
the 1,560 starts that ended the handovers without states (2 to 0; largest error after an hour 5,342 to 76 mm), but it moved
441 of the 541 requests (381 later, 60 never) and the error after an hour by more than 1 mm in 19 runs, 13 worse and 6
better, WTZZ on day 155 by 5 mm at all five start times. The threshold is no part of the defect and is out since 0099390.

**The final form over the 1,560 starts** (code of 0aafadc on b370dc0, engine e76b2d4644162f38; read by the cluster session):
no satellite without states taken, largest error after an hour 75 mm. Against no mend SCRZ on day 145, begun six epochs
early, goes from 5,342 to 40 mm and its first lasting fix from minute 169 to 132.5; one other start moves by more than 1 mm
(SCRZ on day 153, four epochs early, 43.7 to 45.5) and no other first fix by over 5 minutes. 541 requests, as without a mend.

**The setting is not worth arming.** Made at once, 367 of the 541 requests change none of six figures against a run without
the handover, and 6 move the error by more than 1 mm (count of the second reader). Made later it does what it is for, and that
gains nothing: 10 of 481 worse and 9 better by more than 1 mm. No first fix depends on it: with a request 6 of 541 runs fix
over 10 minutes later than on two bands, without one 15 of 1,019. It leaves the receivers' set.

### 3. The receivers on two bands

`network.closed_loop.frequency_mode` "dual" (`user/receiver-bands-2026-12-28`, default absent): the built-in receiver, the
replayed receivers, the live one and a station's own receiver before its return stand on the two primary bands while the
network estimates L5. With it 17 of the 25 settings stay (signals 3, the network's L5 6, its whole numbers 8). The receivers'
eight and the weight are not needed, and a station's proof stays as it is.

**In effect the same receivers on the cluster** (side C: a two-band file on the L5 network's products, 312 observed starts at
five start times, 1,560 pairs against two bands on the two-band network; `results/pop_CA.txt`):

| | |
|---|---|
| fixed within 10, 20, 60 minutes | 17.6, 83.1, 97.6 % for 17.2, 82.9, 97.8 |
| first fix over 10 minutes later, sooner | 1, 1; over 30 minutes 0, 0 |
| error after an hour | middle +0.05 mm; over 5 mm worse 2, better 1; over 1 mm worse 49, better 24 |
| lasting fix lost, gained | 2, 0 (POHN on day 146 and UTQI on day 147, both from 01:00, at one of five start times each; both have none at two other start times without L5) |

**Proof of the setting** (`FORECAST_third.md`, frozen before each set; day 146 from 01:00 for five hours, WUH2, POHN and UTQI,
products of `_rap_L5p3_n146_6`): a receiver on the file as the reference files would be, L5's 17 network settings and the new
one, beside a receiver on a two-band file. First form (dbbcc76): **missed**, positions within 0.001 mm and the held sets the
same, but not equal to the byte. Band 5 was left in the receiver's signal list, and at an epoch without L2 the emission time
was seeded with L5's code (0.14 mm in the satellite's place). The list is now cut to the two bands (927c0bc): **all nine
traces equal to the byte.** Unit case `ClosedLoopLiveUser.TheUsersOwnBands`; 87 of 87 cases of the seven suites,
engine `gnss_processor_l5pivot1228c.exe` (sha256[:16] 608de19592a27749).

**On the cluster**, all 434 starts with two systems at no shift, receivers on the L5 files with two bands against receivers of
a two-band file, before the list was cut (`results/popCE_*.csv`): the simulator's 122 equal to the byte, of the 312 observed
207 equal and 105 different below the printed digits; no error by 0.01 mm, no first fix moved.

**The setting itself on the cluster** (four of the branch's patches on b370dc0, L5's 17 settings and "dual";
`results/nets_DB.txt`, `popD_*.csv`):

- **Nine networks against those with L5 in the receivers too:** the products equal to the byte in eight. Day 147 differs from
  05:51:30 on, the epoch after the proof of MAJU00MHL ends; the station returns at the same time and the same place, and no
  integer differs.
- **The built-in receiver, hours 2 to 6, against the files without L5:** at most 2.1 mm apart on the observed days, 5.0 mm better
  in hour 2 on the simulator, else within 0.5.
- **434 receiver starts on these products** against two-band files: 402 equal to the byte; the other 32 are day 147's. No error and
  no first fix differs in a printed digit.
- **Unit suite on Linux:** 7,487 cases, 7,417 passed, 69 skipped, 1 failed, `ActiveSystemAdmission.ArchivedGpsOnlyConfigsLoadWithTheWarning`,
  which fails there without the branch as well.

**A step on L5 alone does not reach such a receiver.** The L5 network's products of days 144 and 146 step the phase counter of
L5 alone at 430 and 409 satellite-epochs, none with a satellite-wide mark. A receiver asks for the counters of the signals it
models; five receivers on two bands show no response at the 96 such epochs they saw on day 146. The unit case
`OnTwoBandsTheReceiverIsThatOfATwoBandFile` compares every getter of the receiver of the field file with L5 and "dual" with
that of the same file on two bands, and names the settings that may differ.

Nothing armed.

---

## 2026-12-28 (morning): eight whole days with L5, two mends, not armed

**The runs:** days 143 to 147 and 153 to 155 of 2026, 24 hours each, two systems, 2,880 epochs a day, on the author's cluster. Three
sides: today's files (1bd2694), L5's 18 settings before the mends (tree d3d6f54), and the same with the two mends below
(b73c459, c7c20f3). Forecasts frozen before each side: `FORECAST_l5_24h*.md`. Page with every line:
`gates/full_network_1227/signals/ARM_READY_L5_two_band.md`.

**Two defects that six hours had not shown**, both on a network with a third signal alone:

1. **After a gap of a whole satellite with a jump of its level, L1 and L2 were started anew and L5 was not.** The row-level
   response named the pair's two bands, and the per-signal response leaves such a satellite to it. L5's old level was carried
   across the break and dragged the wide lane of L1 and L2 with it. CUSV00THA G23, day 144, 07:31, after a jump of 12.2 m: six
   cycles off, creeping back for two hours, the pair held on a wrong number for 90 minutes. 158 such returns on days 143 to 146.
   Every carried signal that is back in the epoch of the return is now started anew with the pair
   (`gapReentryFurtherBands`, `SlipQc.cpp`), also one that was lost after the pair (WARK00NZL G25, day 144, 21:13:00).
2. **At a reported loss of lock on one band, two other bands that contradicted each other were both kept.** KIT300UZB G04, day
   146, 19:44:00: L2W reported, L1C slipped by 19 cycles without a report, L1C and L5Q kept although their own pair test
   read 8.2 m where 0.11 is allowed; the station was taken out by the movement rule at 19:45 without having moved. Such a pair now
   names both of its bands (`networkCommonBandLliVerdict`, basis `pair_slip=`). Found by the session verdict-up.

Neither needs a setting: on two bands no arc is on a further band, and beside a reported band no pair of two others exists.

**The mended side against today:**

| | with L5 | today |
|---|---|---|
| links held on another whole number than the other side | 0 (14 differ by one turn of wind-up) | |
| wrong whole numbers held on the simulator | 0 of 655,243 | |
| the wide lane creeps after such a return on the side with L5 only, 196 readable returns | 0 (before the mends 16) | |
| stations taken out | 15 | 19 |
| 3,272 receiver starts: error in the last hour | 13.7 mm | 13.7 mm |
| the same: over 5 mm worse, better | 16, 6 | |
| processor time | 1.28 times | |
| holds that end 0.35 cycle or more off | 83 | 68 |
| of these wrong from the decision on and held for under an hour | 32 | 33 |
| holds of one side alone that their phase contradicts by more than 5 mm | 19 | 9 |

**Not armed.** Two frozen lines were missed: the holds that end far off (at most 1.25 times and at most 10 more) and the holds of one
side alone (at most 10 and at most 3 more). The surplus lies in holds that were right at first and ended in a disturbance, for the
larger part at stations near the equator. Minutes on a contradicted number, over the same links and spans: 1.173 times today's.
Changes without a new signal bring nearly as much: the tree of the highest links 1.166, the wet delay's old form 1.084, the zero
rule off 0.999, BeiDou 1.124. Counted only while both sides have the station in: L5 1.093, tree 1.106, wet delay 1.059, BeiDou 1.016,
zero rule 0.999. So the larger reason is the hour at which the station test takes a disturbed station out, and a part of L5's
surplus stays.

**Decided by the managing session (2026-12-28, 07:30):** the station test is mended first. Then L5 and BeiDou are measured again,
each by the minutes with the station in on both sides, with the bound frozen before the runs. Galileo E5b waits behind L5.

## 2026-12-28: Galileo E5b with whole numbers on top of L5, six hours; not armed

**The form:** four values on top of L5's 18 settings (`gates/full_network_1227/signals/arm_settings_e5b.json`): the band-7 types in
`processing.signal_priorities.Galileo`, `E:L1C/L5Q` in `network.phase_datum_eq34_family_pairs`, `E:L7X>L7Q` in
`network.phase_families`, `E:L1C/L5Q>L7Q` in `network.ring_fix.cascade`. Receivers on two bands. Never without
`network.closed_loop.frequency_mode` "dual".

**Read against the network with L5** (engine `gnss_processor_m1227r51.exe`; `FORECAST_e5b6.md` and `FORECAST_e5b_cluster.md`, frozen before
the runs):

| | simulator | 2026 day 144 | 2026 day 146 |
|---|---|---|---|
| wrong whole numbers held: pairs, L5, E5b | 0 of 415,460, 219,509, 179,233 | no truth | no truth |
| whole numbers different, GPS, L5, Galileo | 0, 0, 0 | 0, 0, 0 | 0, 0, 515 link-epochs, all REYK00ISL E08 |
| E5b held, hours 2 to 6 | 97.1 to 97.8 % | 97.3 to 98.4 % | 97.5 to 98.4 % |
| Galileo's pair held, points | +1.5 to +2.2 | +1.0 to +2.1 | +1.4 to +2.1 |

- Nine networks on the author's cluster: 0 wrong on the simulator, 0 different in eight, REYK00ISL E08 alone on day 146.
- 1,560 observed receiver starts: 0.00 mm at the middle, one worse and one better by over 5 mm, no lasting fix lost.
- Processor time 1.24 and 1.35 times that of the network with L5.

**Two holds that stay open:**

| link | span | held by | what speaks against it |
|---|---|---|---|
| GAMB00PYF E09, day 155 | 01:02 to 02:04 | the network with E5b alone | decided 0.19 cycle off at a stated sigma of 0.12; phase 8 mm off for an hour; the free float afterwards 0.43 to 0.47 cycle from any whole number; link at 17 to 20 degrees. The network with L5 alone never holds it. Found by the session regional-loss |
| REYK00ISL E08, day 146 | six-hour run, 515 link-epochs | today's network, on another number than with E5b | E5b's own fraction, and the codes over 276 minutes: they need 0.04 m of code error at E5b's number and 1.13 m at today's |

The receivers feel neither.

**Not armed.** Six hours are not enough since L5's whole days: E5b shares the first of the two defects mended in the section above. It
waits behind L5 and gets whole days of its own with the mends.

## 2026-12-28, 08:00: the two mends on int 95f6162, proven

Branch `fix/third-signal-restart-after-gap-2026-12-28`, code fca3892, no setting. Forecast frozen before the runs:
`gates/full_network_1227/signals/FORECAST_round55_mends.md`; result `RESULT_round55_mends.md` in the same folder.

- **The 18 networks of the record, without a third signal,** engine of the branch against an engine of 95f6162 built the same way, on
  the author's cluster: every product equal to the byte, every table too but for three that hold wall-clock times and differ
  nowhere else. Neither mend acts in any of them.
- **215 of 215 unit cases** of the 16 suites the change touches.
- **With L5, day 144 from 19:30 to 21:45:** at 6 of 7 returns that started L1C and L2W anew L5Q was started anew with them, WARK00NZL
  G25 at 21:13:00 and 21:20:30 among them. At the seventh, URUM00CHN G09 at 21:08:00, L5Q had no level left: a branch of the
  chain set again at 21:06:00, while the station was away, had deleted it at every station. The wind-up restart started the
  arc anew in the same epoch, and its stated variance a minute later is that of a new start.

The mends address their cases, and no harm was measured. They carry no key, because the record stays equal to the byte.

## 2026-12-28, 12:07: the two sides of day 144 had different engines; the numbers stay

The section "eight whole days with L5" compares two networks that differ in more than L5. The side with L5 was made with a trial tree of
round 54 (d3d6f54 with the mends), the side without it with round 53's engine. Between them lies the choice of a receiver's phase on the
stream's biases (2f9b620), which a station's own receiver uses as well. The two engines give the same networks on seven of the eight days
(card PLB, the cluster's whole days). On day 144 KIT300UZB is out from 20:00 to midnight with the older engine and back at 21:00 with
round 54's; with L5 it is out from 21:00 to 22:15.

Day 144 counted again with round 54's network as the side without L5 (`gates/hpc_1227/kit3_144/r54`; first count by the session
regional-loss, the lines marked * also by the owner of this card with a program of its own):

| | older engine without L5 | round 54 without L5 |
|---|---|---|
| minutes off the phase, station in on both sides, eight days | 1.093 | 1.093 |
| over all epochs | 1.173 | 1.173 |
| one side alone has a station out, eight days | 1,726 minutes | 1,698 |
| of these on day 144* | 209 | 180.5 |
| links one side alone holds there, day 144* | 1,486 link-minutes | 974 |

The minutes off the phase do not move because KIT300UZB's two holds that end far off with L5 (E31 to 20:09, G14 to 20:29)* lie in the hour
in which it is out in both networks without L5. The ruling stands: not armed. The next reading goes by
`gates/full_network_1227/signals/MEASURE_next_L5_BeiDou_f.md`.

## 2026-12-28, 17:34: L5 and BeiDou beside three harmless changes, eight whole days

**The question.** Is what L5 changed in the eight whole days more than a change without any meaning brings? 48 networks on one engine, days 143
to 147 and 153 to 155: today's two systems, the same with L5, with BeiDou's integers, and without one far station (MRC100USA, CEBR00ESP or
ULAB00MNG). Measure and forecast were frozen before (`MEASURE_next_L5_BeiDou_f.md`, `batch48/FORECAST_batch48.md`), and so was the
condition that the batch arms nothing, because the days were known. The result was counted by two programs written apart; they agree to the
half minute.

| against today's network | minutes off the phase, ratio | as large by chance, of 100 | links used by one side alone (new, old) | link-minutes a day lost by one side alone |
|---|---:|---:|---|---:|
| L5 | 1.099 | 5.7 | 8, 5 | 1,825 |
| BeiDou | 0.989 | 57 | 4, 6 | 2,008 |
| without MRC100USA | 1.021 | 30 | 0, 1 | 246 |
| without CEBR00ESP | 0.987 | 60 | 0, 1 | 700 |
| without ULAB00MNG | 0.970 | 81 | 0, 1 | 363 |

- **L5: a hint of harm, not shown.** It stands above all three harmless changes; "shown" asked for under 5 of 100 as well. The 1.093 of the night
  before comes from the same days, so 1.099 is a repetition and no second witness. The excess is 172 minutes in eight days; the
  links that one side alone holds make up about a third of it (224 minutes for 170).
- **BeiDou: not told apart from a harmless change.**
- **The measure is steady:** the harmless changes move it by 3 % at most; over 15 % would have refuted it. The network without MRC100USA
  differs at 15 station days where 20 were asked; without it the answers are the same.
- **The station test reacts to a new signal far more than to a harmless change:** 2.6 times the largest of the three with L5, 2.9 times with
  BeiDou; at most 1.5 had been forecast. With L5 it takes stations out 15 times, in the other networks 17 to 23 times.
- **Forecast:** eight of the fourteen lines came as written or as expected and four were missed, all because the harmless changes were smaller
  than thought. Two had been left open at 50 %: L5 does stand above the three, and a harmless change did bring another whole number (next line).
- **Beside it:** REYK00ISL E27 on day 153 is held for four hours on a wrong pair (3 and 4 cycles off) with and without L5; three of the other
  networks hold the right one. The near-null monitor names it in every network that holds it wrong and in none that holds it right
  (`batch48/RESULT_batch48.md`).

**L5 stays off.** Another count of these eight days cannot settle it. Next: the station test's next form, then L5 with three harmless changes
beside it on days it was never read.
