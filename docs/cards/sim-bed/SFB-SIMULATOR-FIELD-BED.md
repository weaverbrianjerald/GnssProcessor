# SFB: a simulator data set with the conventions of the field files, every signal, and a clean start

**STATUS**

- **id:** SFB
- **topic:** sim-bed
- **status:** open
- **summary:** Registered 2026-12-27. The reference set of the simulator (`simnet60_quiet_col_24h`, made 2026-10-01) carries conventions the field files have left, dates its orbit file up to 18 microseconds off and cannot be used before 00:31. A new set, `simnet60_field_24h`, dates the files exactly, reads the days before and after, and takes the corrected Sun, the satellites' turns, the antennas' azimuth and the tide's sign of the field files. It adds BeiDou and four signals. A start at midnight on it is clean, and the two rows of record at six hours hold no wrong integer on it. The two simulator reference files read it since the switch of 2026-12-27; the frozen lineage keeps the earlier set.
- **dates in the text:** 2026-12-27, 2026-12-28
- **knobs / posture:** recipe keys, all off by default: `products.exact_epoch_time`, `products.adjacent_days`, `corrections.sun_frame_correction`, `noise.code_tau_s`, `signals.beidou`, `signals.extra`, `sat_clock.by_satellite`. No key of the engine is new. A run on the set turns on `estimation.enable_sun_frame_correction`, `processing.enable_noon_turn_attitude`, `processing.enable_eclipse_attitude`, `model_corrections.satellite_pcv_azimuth_from_y` and `model_corrections.solid_tide_iers_2007_sign`.
- **code:** `src/sim/main.cpp`, `src/sim/SimConfig.cpp`, `src/sim/EphemerisProvider.cpp` (`TruthConventions`), `include/sim/ExtraSignals.hpp`, `src/sim/SatClockError.cpp`; tests `tests/sim/test_sim_selfconsistency.cpp`, `test_sim_beidou.cpp`, `test_sim_extra_signals.cpp`, `test_sim_network_fixture.cpp`; recipes `config/sim/simnet60_field_24h.json`, `simnet60_field_1s.json`, `simnet60_field_1s_clk.json`.
- **run dirs:** `D:/GnssProcessorSupport/runs_newbed`; the reference set `C:/GnssProcessor/runs/simnet60_field_24h`, its source and the other sets under `D:/GnssProcessorSupport/sim_sets/`.
- **source:** card [CTU2](../../record/refound/CTU2_level_recursion_followup_2026-09-29.md) section 13, card [SPA](../network-vehicle/SPA-SATELLITE-PCV-AZIMUTH.md) section 8, page `gates/orbit_design_1221/SIM_BED_FOR_THE_AUTHOR.md`; order `gates/week_1221/orders/adopt_1227.md`.

**Outcome.** Open. The simulator has every option, each off by default and proven to change nothing when off. The whole set is made, 61 stations. On it a network starts at 00:00:30 with the engine as armed and holds no wrong integer, with two systems and with GPS alone. The two rows of record, six hours from 00:31, hold none either, and 2.2 % and 4.6 % more links than on the reference set (section 7). Six hours from 00:00:30 hold none (section 9). By the managing session's word the two simulator reference files read the new set (section 8). Sets at 1 s are made: 75 minutes of all 61 stations (section 11), the same minutes with satellite clocks that move within 30 s, which need a clock file of their own (section 12), and six hours with straight clocks (section 13). Open: three graders that need `--fixture` for a run on the new set.

## 1. What differs from the reference set

| | Reference set | New set |
|---|---|---|
| Dates of the orbit file | through a Julian date, up to 18 microseconds off | exact, as the engine's |
| Orbit and clock files | the day's own | the days before and after too |
| Sun and Moon | precession counted twice | once |
| Satellites in noon turn and shadow | nominal yaw | the engine's turn laws |
| Antenna azimuth, tide's sign | the readings before 2026-12-23 | the field files' |
| Signals | GPS L1 C/A, L2 P(Y), L5; Galileo E1, E5a, E5b | the same; BeiDou B1I, B3I; and by satellite block BeiDou B2a, B1C, Galileo E6, GPS L2C |

Stations, noise, integers, biases and atmosphere come from the same recipe and the same seeds. Still absent, as in the reference set: cycle slips, phase multipath, ocean tide loading, a second receiver antenna, an attitude law for BeiDou, GPS L1C, the wide E5, B2b, more than one kind of channel on a band.

**A satellite's generation comes from the antenna file.** BeiDou gave numbers of its second generation to satellites of the third: on 2024 day 129 C06 to C14 and C16 are BeiDou-2, on the 2026 days C06 to C08 and C11 to C14 are BeiDou-3.

## 2. What the options leave alone

- With all of them off the simulator writes the files it wrote before, to the byte (S30, 14 files).
- GPS and Galileo do not depend on BeiDou: 166,591 records at S01, S30 and SZZ are the same with it on and off. So one set serves the two-system rows and the three-system runs.
- The four signals only add columns: of 839,884 values at S30 and SZZ none changes with them. No satellite of an older block has one: BeiDou-2 (C06 to C14) sends neither B2a nor B1C, and GPS G02, G13, G16 and G19 to G22 send no L2C.

## 3. A start at midnight is clean

Two hours from 00:00:30, engine m1227r51 as armed, the simulator files of rerun F with the five conventions on (forecast frozen before the build; bar: no wrong integer):

| | GPS and Galileo | GPS alone | Reference set, GPS and Galileo |
|---|---|---|---|
| wrong decisions | 0 | 0 | 97 of 554 |
| held link-epochs right, wrong | 99,863, 0 | 51,412, 0 | 6,917, 30,374 |
| code residual of the first epoch over its sigma | 0.62 | 0.61 | 2.41 |
| phase of GPS, minutes 5 to 10 | 4.1 mm | 4.1 mm | 51 mm |

These two runs read two hours made for them, without the four signals of section 2's last line.

## 4. The whole set

Recipe `config/sim/simnet60_field_24h.json`, 61 stations, 2,879 epochs from 00:00:30, `D:/GnssProcessorSupport/sim_sets/simnet60_field_24h`. Being made on 2026-12-27; the readings frozen for it are in `gates/orbit_design_1221/bed/FORECAST_new_bed.md` and `ADDENDUM.md`. They are appended below when read.

## 5. Data at 1 s

The errors of the simulator are processes in time and mean the same at any interval, but for the code noise: it was drawn anew at every epoch. At 1 s that would put 30 independent values into 30 s. The roof receiver at 1 s (six hours of 2026-11-11) holds 1.1 to 2.6, by signal. `noise.code_tau_s` makes the code noise a first-order process; at 10 s it holds 2.2 values in 30 s and is white at 30 s in effect. Table and script: `gates/orbit_design_1221/one_s/`. One receiver on one roof.

Recipe `config/sim/simnet60_field_1s.json`, one hour from 00:00:30 (`trajectory.n_epochs` 21600 makes six), not made yet.

The 1 s set is not the 30 s set with epochs between: its noise is drawn anew, and its fair twin at 30 s is every 30th of its own epochs. Its satellite clocks are the 30 s file interpolated, so a clock carried forward looks better on it than on observed data.

## 6. The switch

It is the managing session's, once. It changes three reference files (paths, five keys on, no late start), their manifest exceptions, the rows of record, and what names the reference set: `gates/orbit_design_1221/bed/WHO_NAMES_THE_OLD_SET.md`. Saved states of the reference set do not carry over.

## 7. Results of 2026-12-27: the whole set, the clean start and the rows of record

Engine m1227r51 with the simulator files of rerun G (five keys more than in section 3) and the five conventions on. The forecast was frozen before the simulator was built; its margins were kept when the rows changed from rerun F to rerun G (`ADDENDUM.md`, third addendum).

**The bar for the switch: met.** No wrong integer and no wrong decision in any of the four networks. A count of its own, free of frames, finds none in the six-hour rows either (`bed/audit_GE.txt`, `audit_BA.txt`).

| | Forecast | Read |
|---|---|---|
| share of the dating error in the raw phase | 0 +- 2 % (reference set 98.9) | -1.5 +- 0.8 % |
| from 00:00:30, two hours: held right, two systems and GPS alone | none wrong | 99,863 and 51,412, none wrong |
| code residual of the first epoch over its sigma | under 0.75 | 0.62 and 0.61 |
| phase of GPS, minutes 5 to 10 | under 6 mm | 4.1 and 4.1 mm |
| from 00:31, six hours: held right, two systems | +1.0 to +2.8 % | 406,850 to 415,941, +2.2 % |
| held right, GPS alone | +3.0 to +4.8 % | 216,267 to 226,190, +4.6 % |
| ionosphere-free phase, whole run | 4 to 9 % smaller | GPS 5.8 %, Galileo 4.8 %; GPS alone 5.6 % |
| pattern left on E11, E12, E19 | within 5 % | -3.7 +- 2.2 % (reference set -4.0) |
| built-in user, hours 2 to 6, each hour | within 8 mm | **missed in three of ten hours, each time better:** 14 and 11 mm in hour 2, 93 mm in hour 3 with GPS alone |
| the same, mean of the five hours | not worse by over 2 mm | better by 3 and by 20 mm |

Built-in user, median of each hour in mm:

| | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| two systems, reference set | 647 | 36.4 | 13.7 | 36.5 | 21.1 | 12.4 |
| two systems, new set | 682 | 22.5 | 13.2 | 35.4 | 20.6 | 12.8 |
| GPS alone, reference set | 990 | 163.7 | 141.0 | 20.0 | 21.0 | 22.4 |
| GPS alone, new set | 935 | 153.1 | 48.2 | 20.8 | 24.4 | 21.5 |

**Where the gained links come from** (`bed/shadow.txt`). Of 8,743 more GPS links with two systems, 5,581 (64 %) belong to satellites in the Earth's shadow or in the 45 minutes after it; with GPS alone 5,011 of 9,923 (50 %). On the reference set these satellites are left out while the turn laws are off. The rest is spread over satellites without a shadow and its cause was not looked for.

**Six hours from midnight were not run.** The order for short runs of 2026-12-27 cut the clean start to two hours.

**The options off, on slips.** A second reader ran the simulator before and after on three sets with cycle slips (4, 3 and 7 slips; one with third bands and coloured phase): all 34 files are equal to the byte (`gates/merge_r52/sim_slips/result.txt`).

**Second reading** (another session, own script on the raw traces, written before it opened these numbers): every count and every hour of the built-in user of the two six-hour rows is the same on both sets, and the arms differ in the paths and the five settings only (`gates/full_network_1227/beidou/newbed/SECOND_READING_newbed.md`). It counted the engine's own audit. The true integers were worked out again only by the count free of frames above.

## 8. The switch, 2026-12-27

By the managing session's word of that day, on the author's rule to adopt what helps. `golden_sim_refound` and through it `golden_sim_gps_refound` read `C:/GnssProcessor/runs/simnet60_field_24h`, with the five conventions on and without `network.start_offset_hours`. Their five exceptions are gone. The two generated files are the files of the runs below but for the output path and the thread counts.

- **The generator** has a key for it, `repoint`: every input path of the base below one folder is read below another. A path left behind fails the check.
- **The run tool** `scripts/rapid_arm.py` refused every simulator network that starts in the first 30 minutes, so it would have refused the new reference file. It now asks the set: one whose own recipe dates its files exactly and reads the days before and after starts clean. The earlier set is refused as before.
- **One exception has a new reason.** `estimation.cycle_slip.pair_step_cyc` compares L2W with L2C. The earlier set had no L2C, the new one has it, but no run on it has read the key.
- **Saved states** of the earlier set are refused: the corrected Sun and the turns are part of the fingerprint. A user replayed on products of the earlier set needs the earlier settings.
- **A receiver copied from an older run starts half an hour early** (found by session verdict-up). Its `network.start_offset_hours` counts from the first epoch of the network's products, which moves from 00:31:00 to 00:00:30. For a start at 03:00 the value is 2.9875 on the new set, where it was 2.479167.
- **The built-in user's first hour** came out 35 mm worse with two systems and 55 mm better with GPS alone (section 7).

**What names the earlier set.** It stays on disk, unchanged. None of these files changes with the switch.

| File | Verdict | Why |
|---|---|---|
| `config/golden/golden_sim_rf0hv18.json` and its base files `config/refound/sim_gps_dual_rf0hv.json`, `sim_gps_dual_rf0hv_golden_2026-10-01.json` | stay | the frozen lineage; the reference files take the new folder on top of it |
| recipes `config/sim/arl/*` (7), `config/sim/simnet60_clk_col_24h.json` | stay | they name it in a comment, as the recipe they came from |
| `scripts/scenario_matrix.py`, `scripts/smx/matrix.json`, `scripts/clock_level/scb_arms.py` | stay | their arms are defined on the frozen lineage |
| `scripts/ird_make_arms.py`, `scripts/irdg_grade.py`, `scripts/clock_level/scl2_codepred.py` | stay | arms and readings of closed cards |
| `scripts/gcb_bds_fixture.py` | stays | it makes the earlier set's BeiDou sibling, which the new set replaces |
| `scripts/e1_code_ref_bed.py`, `e1_event_bed.py`, `nrf_code_bias_bed.py`, `nrf_mode_bed.py`, `ztl_zwd_grade.py` | stay | the set is an argument; the earlier one is only their example |
| `tests/network/test_ring_fix_windup_parse.cpp` | stays | a comment on where its sample lines come from |
| `scripts/ztl_colour_grade.py`, `scripts/clock_level/lgm_grade.py`, `scripts/e1_reach.py` | **move** | their default folder is the earlier set; until then `--fixture` must be given for a run on the new one |
| `gates/ge_port_2026-12-06/ge_truth.py`, `ge_dose.py` | **move, before the next record is read** | they read the true integers, the wind-up and the wet delay from the fixed folder, and the wind-up differs on the new set |

The five that move should read the folder from the run's own `network.ring_fix.truth_root`, as `gates/manager_tools/audit_free_of_frames.py` does. `scripts/event_leg.py` and `scripts/cost_attrib/abba.sh` name the reference file with the late start of the earlier set. Both work on the new one, 31 minutes in.

**Three systems on the set** (session regional-loss, 2026-12-27, run `runs_gec/_rap_D2_newbed_2`, the engine of the BeiDou port, two hours from 00:00:30 with the settings of the clean start): 158,853 held link-epochs right (GPS 58,480, Galileo 45,948, BeiDou 54,425), 0 wrong, 0 wrong decisions, by the engine's audit. BeiDou-3 on B1I and B3I; the BeiDou-2 satellites were left out by name; B2a and B1C were not used. None of the 94,938 GPS and Galileo integers shared with the two-system run differs.

## 9. Six hours from 00:00:30, 2026-12-27

The switch takes the late start away, so both networks ran once over the record's length from the first epoch. Engine m1227r51; the files are the two new reference files but for the output path and the thread counts (compared leaf by leaf). Forecast frozen before the runs were asked (`gates/orbit_design_1221/switch/FORECAST_six_hours_from_midnight.md`, 257e7a8e).

**The bar is met: no wrong integer and no wrong decision in either,** by the engine's audit and by the count free of frames (675 and 917 decisions with two systems, 900 with GPS alone).

| | Forecast | GPS and Galileo | GPS alone |
|---|---|---|---|
| held link-epochs right | within 4 % of 415,941 and 226,190 | 417,738 (+0.4 %) | 231,542 (+2.4 %) |
| ionosphere-free phase, GPS, Galileo | within 5 % of 5.88 and 5.35, of 5.85 | 5.90, 5.35 mm | 5.88 mm |
| products of the first two hours | those of the two-hour runs | the same, 104,699 lines | the same, 46,319 lines |
| built-in user, hours 3 to 6 | each under 60 mm, mean under 35; GPS alone hour 3 under 200, then under 50 | 14.9, 14.9, 30.9, 17.4 | 18.6, 19.0, 30.9, 24.4 |

The user's hours 1 and 2: 512 and 43 mm, and 811 and 195 mm.

**Pins.** The fingerprint of `golden_sim_refound` moves from d8271c6cc5bb0f98 to 4c86e1a51e746668. Those of the field and BeiDou files stay.

**Two of the five tools have moved** (session verdict-up, the same day): `ge_truth.py` and `ge_dose.py` take the data set from the run's own `arm.json` (`gates/ge_port_2026-12-06/sim_truth_root.py`) and stop at a run that names none. Six finished receivers read as before. For the built-in user of the two-system run above, 5,794 held satellite-epochs, the truth of the earlier set would have given the same whole numbers. Two more scripts of that folder, `ge_simzwd.py` and `ge_szz.py`, read the earlier set's folder through `ge_truth.py` and are missing in the table of section 8. They stay: the record is not read with them.

## 10. The reference files read the set from C:, 2026-12-27

By the managing session's decision: folders that a configuration reads stay on C:, because D: is a USB drive. `C:/GnssProcessor/runs/simnet60_field_24h` is a copy of `D:/GnssProcessorSupport/sim_sets/simnet60_field_24h`, which stays as the source. No junction.

- **The copy:** 1,892 files, 2,940,785,564 bytes, every sha256 equal (`gates/orbit_design_1221/toc/hashes.tsv`). After that comparison one file was changed on purpose: `network_fixture.json` of the copy names its own folder, 122 times. The other 1,891 stay equal.
- **The control:** two hours from 00:00:30 with GPS and Galileo, read from C:, engine m1227r51. The products are the bytes of the run from D: (sha256 bdb2c130...), and so are the traces of the ring fix, of the post-fit residuals and of the built-in user. 99,863 held right, 0 wrong.
- **The fingerprint of a saved state holds no path** (`src/core/network/state/SnapshotFingerprint.cpp`), so the pin stays 4c86e1a51e746668, and a state saved on one copy can be resumed on the other.

## 11. A set at 1 s, and satellite clocks that move within 30 s, 2026-12-28

**The set** `D:/GnssProcessorSupport/sim_sets/simnet60_field_1s` (recipe `config/sim/simnet60_field_1s.json`, `trajectory.n_epochs` 4,500) holds all 61 stations from 00:00:30 to 01:15:29, 5.9 GB. The bar was fixed before a station was made (`gates/orbit_design_1221/one_s/check.py`), the result is in `check_simnet60_field_1s.txt` beside it.

| | Bar | S01 and S30, GPS and Galileo |
|---|---|---|
| stations whole | 61 | 61, every epoch present |
| correlation of the code noise after 1, 10, 30 s | 0.85 to 0.95, 0.30 to 0.45, -0.05 to 0.12 | 0.90 to 0.91, 0.33 to 0.38, 0.00 to 0.07 |
| independent values in 30 s | 1.9 to 2.6 | 2.1 to 2.3 |

The noise values are drawn anew, so its fair companion at 30 s is the set itself with every 30th epoch, not the 24 h set.

**What it cannot show.** The clocks of the simulator, of the network and of the user come from one file with a record every 30 s, and between the records each of them takes a straight line. A satellite clock sent every second can therefore gain nothing on this set.

**A form of its own for a satellite's clock.** The recipe key `sat_clock.by_satellite` gives a named satellite a random walk and a bounded second-order process with the covariance sigma^2 (1 + |t| / tau) exp(-|t| / tau), on top of the file's clock. The process has a stream of random numbers of its own.

- **Why not a random walk alone.** In the 30 s final clocks of 2024 day 129, 15 GPS clocks have second differences over 5 mm at 30 s (robust sigma, divided by the root of 2). In the median they grow by a factor of 1.80 at 60 s, where a walk gives 1.41, and hardly at all after 300 s (3.21, then 3.39 at 1,800 s, where a walk gives 3.16 and 7.75). Galileo E19 and the noisy BeiDou clocks do walk.
- **The fit.** Of 95 satellites the form meets these differences within 7 %, C11 within 18 %. The 15 GPS clocks but G01 have a sigma of 26 to 54 mm and a time constant of 27 to 60 s, beside a walk of 0 to 14 mm in 30 s. G01 has 96 mm and 162 s.
- **Within 30 s the form is an extrapolation.** It was compared once with six hours of 1 s phases of one receiver (2026 day 315, the form fitted to day 146), for all eight noisy GPS clocks in view, by fourth differences. Only their growth from 1 s on counts, less that of the quiet satellites, so that a satellite's own phase noise drops out (`gates/orbit_design_1221/one_s/clock_growth.txt`).

| Lag | 3 s | 5 s | 10 s | 15 s | 25 s |
|---|---|---|---|---|---|
| measured over form, median | 1.12 | 1.10 | 1.33 | 1.38 | 1.49 |
| lowest and highest satellite | 0.51, 2.57 | 0.66, 1.99 | 0.92, 1.50 | 1.07, 1.74 | 1.15, 2.07 |

So the form is about right at 3 and 5 s in the median, with single satellites from half to 2.6 times it, and too smooth from 10 s on. A walk with the same change in 30 s is too rough at 3 and 5 s for each of the eight, twice in the median at 3 s. Fourth differences do not see a clock's rate. The error of a clock that is held from one message to the next therefore needs a check of its own.

**Proof.** Without the key the simulator writes the files it wrote before, to the byte (S30 of the 1 s set, 14 files, `gates/orbit_design_1221/clk/same.txt`). The self-test passes, 112 of 112, three of them new: the process keeps its sigma and is smooth at short times, a form changes its own satellite only, and the loader refuses what cannot be made.

**The second set**, `simnet60_field_1s_clk`, is the same 75 minutes with a form for each of the 95 satellites (recipe `config/sim/simnet60_field_1s_clk.json`). It is being made.

## 12. The set with moving clocks is made, and it needs a clock file of its own, 2026-12-28

**Made.** `D:/GnssProcessorSupport/sim_sets/simnet60_field_1s_clk` holds all 61 stations, whole, 6.4 GB. The truth of the clocks is the same at the two stations compared (S01, S30). Changes over 1, 5 and 30 s (rms): G05 2.3, 10.0 and 44 mm; G12 1.5, 6.0 and 26 mm; E19 2.8, 6.0 and 15 mm; G24, a quiet one, 0.3, 0.9 and 1.8 mm. Between two epochs the motion is a straight line.

**The day's clock file does not know these clocks, not even at its 30 s records.** The simulator adds the forms on top of the file. A real 30 s clock file holds a clock at its records and misses only the motion between them. A network on the set with the day's own file is therefore a network whose a priori does not know the clocks. The session on the build time found this (`gates/full_network_1227/ONE_PRODUCT.md`, sections 6e and 6f): such a network followed 16 % of the noisy GPS clocks' steps from record to record, because `network.clock_anchor_q` ties each clock to its value before.

**The folder to use** is `D:/GnssProcessorSupport/sim_sets/simnet60_field_1s_clk_products`, as `files.internal_data_root`. It is the data folder of 2024 days 128 to 130 with the forms added to the clock file of day 129 at every 30 s record, for all 95 satellites (maker and check: `gates/orbit_design_1221/clk/products_root.py`).

- **Checked:** 14,250 records lie inside the set, each changed by the simulator's own motion with no difference in the digits of the file. Every other line and file is unchanged.
- **Outside the set** a record keeps the first or the last value of the truth. The set ends at 01:15:29.
- **All three days are needed.** With day 129 alone, orbits near midnight are off by up to 91 mm (00:02:30; median 4 mm), by up to 33 mm at 00:07:30, and by nothing from 00:27:30 on.

**What a network of 75 minutes holds** (60 stations at 30 s, GPS and Galileo, `held_by_time.txt` beside the maker):

| Clocks | Products | Right held link-epochs | Wrong | Held links at an epoch, 00:30 to 00:45 | 01:00 to 01:15 |
|---|---|---|---|---|---|
| straight lines | the day's | 40,106 | 0 | 218 | 617 |
| moving | the day's | 28,850 | 18 | 123 | 510 |
| moving | forms at the records, day 129 alone | 37,261 | 0 | 189 | 597 |
| moving | the folder above | 39,699 | 0 | 218 | 616 |

So with the folder the network fixes as it does where the clocks do not move. The bar of its run was fixed before: exit 0, no wrong link, and a count within 1 % of the third row's. **The last part failed,** the count is 6.5 % above. The row was the wrong measure, since its orbits lack the neighbouring days. The count is 1.0 % below the first row's, a comparison chosen after the run. The first row was made with another build of the engine.

**Which question needs which file.** With the folder the set stands for work after the fact, with a final clock file. With the day's own file it stands for the worst case of a live network, whose a priori knows nothing of this motion.

## 13. Six hours at 1 s, 2026-12-28

**With straight clocks: made.** `D:/GnssProcessorSupport/sim_sets/simnet60_field_1s_6h` holds all 61 stations from 00:00:30 to 06:00:29, 21,600 epochs each, 23 GB with the truth files and logs. The recipe is `config/sim/simnet60_field_1s.json` with `trajectory.n_epochs` 21,600.

- **Whole,** and the code noise inside the bars of section 11 at S01 and S30: correlation 0.90 to 0.91 after 1 s, 0.35 to 0.38 after 10 s, 0.04 to 0.06 after 30 s, and 2.2 to 2.3 independent values in 30 s (`gates/orbit_design_1221/one_s/check_simnet60_field_1s_6h.txt`).
- **The 75 minutes made longer:** at each of the 61 stations the observation file starts with the file of the short set, line for line (`gates/orbit_design_1221/clk/straight6_check.txt`). A result on the short set is a result on the first 75 minutes of the long one.
- **The 30 s cut** is `simnet60_field_1s_6h_every30`, 720 epochs at each station, checked against its source.

**Memory.** The engine reads an observation file whole, however short the run is. One run on the 75-minute files took 9.8 GB (measured by the session on the fast engine). By proportion the six-hour files need about 47 GB, which nobody has measured. A run on another hour should read files cut to that hour. The 30 s cuts are not affected.

**With moving clocks** the same six hours are being made (`simnet60_field_1s_clk_6h`), with a product folder like the one of section 12.
