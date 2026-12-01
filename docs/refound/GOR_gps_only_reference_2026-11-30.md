# GOR: the GPS-only L1/L2 reference lineage and its baseline

**STATUS**

- **id:** GOR
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-30 as step 1 of the author's depth-first roadmap of that day. A new generated lineage beside the GPS + Galileo reference files: `config/golden/golden_field_gps_refound.json` and `golden_sim_gps_refound.json`, each the reference file's generated output with `processing.active_systems` = [GPS] for the network and the built-in user, every other key unchanged (signals L1C and L2W, the ring-fix pair G:L1C/L2W, the station lists, 30 s). Baseline read 2026-11-30 on the GPS + Galileo baseline's engine: bars A, B, C pass (simulator 215,987 held link-epochs right, 0 wrong); held share within 2.2 points of the GPS + Galileo run except day 130 (47 % against 77 %); GPS integers free of the frame identical on the simulator and 2026 day 145, 3 links different on days 129 and 132, 31 on day 130; census +6.2 to +6.7 cm over hours 2 to 6; day-145 starts 47.5 min to 10 cm against 18.5; about 2.2 times faster per epoch. The branch-tip engine reproduces the GPS-only simulator run byte for byte. Step 8 (the managing session's addition): the ring fix's fixed constants with their refusals per hour on each bed; decisions of one epoch are not re-conditioned on each other; the decision cap set beyond reach changes no integer on the simulator or day 129 (0 wrong, up to 29 decisions in one epoch).
- **dates in the text:** 2026-11-30
- **knobs / posture:** no new key. Manifest entries `golden_field_gps_refound` and `golden_sim_gps_refound` (pin `processing.active_systems` = [GPS]; exceptions those of the base plus `processing.active_systems`, the author's ruling). The GPS + Galileo reference files, the frozen lineages and the BeiDou lineage unchanged.
- **code:** branch `ref/gps-only-lineage-2026-11-30` from `main` `98a05f7`, worktree `D:/GnssProcessorSupport/worktrees/gps_ref`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gps0_*` (networks), `_rap_gps0_<doy>_<site>` (census), `_rap_agu3_rgps0{x,f}_145_<site>` and `_rap_agu3_pppGps0_145_<site>` (day-145 starts).
- **source:** the author's roadmap of 2026-11-30 and his "Yes, start step 1", relayed by the managing session (`local_b007c645`).

**Outcome.** The GPS-only lineage is generated and verified (bar A) and its baseline measured on one engine beside the GPS + Galileo reference (bars B and C pass on five beds, 99 users exit 0). The network keeps its GPS integers: identical free of the frame on the simulator (0 wrong held) and 2026 day 145, three links different on days 129 and 132 (one of them a GPS + Galileo hold its own phase contradicts), while day 130 loses a third of its GPS holds. The user pays more: census +6 cm over hours 2 to 6 and the poster's starts 2.5 times slower to 10 cm, still ahead of GPS-only PPP. About 2.2 times faster per epoch. Identity of the branch-tip engine proven.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Ruling and question

The author, 2026-11-30: "We should switch to GPS-only runs for now, for the network and user. We can even squeeze efficiency and rapid development by using only L1 and L2. This way, we control variables isolate errors and build up from known working conditions. I picture the roadmap as: GPS L1/L2, ~60 network stations, 30s rate. Then, variable network rate. Then, network iono for user. Then, L1/L2/L5. Then all channels. Finally all IGS stations. Then, real-time network from streamed IGS orbits." Then, to the question "Start step 1: build and measure the GPS-only L1/L2 reference?": "Yes, start step 1".

Question: what does the integer-fixing reference produce with GPS alone, everything else held, so that later steps of the roadmap start from a measured, working GPS-only configuration? No such generated reference exists: `config/golden/golden_field_gps_dual.json` is retired (float posture of September, never a base).

## 2. Definition of the lineage

One variable changes: the systems.

| Item | GPS + Galileo reference | GPS-only lineage |
|---|---|---|
| Files | `golden_{field,sim}_refound.json` | `golden_{field,sim}_gps_refound.json` |
| Base | `golden_{field,sim}_rf0hv18` plus the reference pins | the reference file's generated output (manifest order) |
| `processing.active_systems` | GPS, Galileo | GPS |
| Everything else | | inherited byte for byte (the only other difference is the generator's own `network.product_output_path`) |

Keys considered and left unchanged, with the reason:

- `processing.signal_priorities.GPS`: unchanged. It already puts L1C first on band 1 and L2W first on band 2 (`canonical_signal_rule` priority), so the GPS signals are L1C and L2W wherever a receiver tracks them, as in the reference. Restricting the list to those two would drop or change stations that track other band-2 codes and would be a second variable.
- `processing.signal_priorities.Galileo`, the E entries of `network.ring_fix.pairs` and `network.disc_step_class_pairs`, `network.phase_families` (E:L1X>L1C, E:L5X>L5Q): read only for Galileo signals, inert without Galileo. Removing `network.phase_families` would also make the loader refuse `network.phase_family_codes`. Kept, so that the lineage differs from its base in one key.
- The six ledger rows whose regime needs two constellations fall out of regime here (the generator then stops requiring them; their values are inherited unchanged): `network.code_datum_family_difference`, `network.code_family_birth_prior_sigma_m`, `network.scoped_handover_response`, `estimation.clock_disc_isb_reinflate_std`, `model_corrections.enable_receiver_cross_system_atx_fallback`, `processing.signal_priorities.Galileo`. No row comes into regime.
- The ledger row `processing.active_systems` (RECOMMEND_SCOPED, GPS + Galileo) is the one documented exception added to each entry, citing the author's ruling. The ledger's verdict stands and stays armed in the GPS + Galileo reference files.
- Simulator start and threads: the simulator file inherits `network.start_offset_hours` 0.504167 (first epoch 00:31:00, second of week 261060). Both files inherit 20 threads; every run here sets 4 threads on both thread keys at arm time (`rapid_arm.py make`, default), as `_arm_h` ran.

## 3. Bar A (generation), checked 2026-11-30 before any run

`python scripts/make_golden_config.py --only <name>` for each new entry, then `--verify`: PASS on all seven lineages (field GPS 91 recommended knobs armed in regime, 2 unarmed, both documented; simulator GPS 87 armed, 3 unarmed, all documented). The five existing generated files are byte-identical to `98a05f7` (sha256 compared before and after). Each new file against its base: `processing.active_systems` and `network.product_output_path` only.

## 4. Runs, bars and readings (fixed before any run)

**Engine.** `D:\GnssProcessorSupport\gates\exe\x64-Release\gnss_processor_int1123k.exe` (sha256[:16] a638ca112925ed1e), the GPS + Galileo baseline's engine, so every comparison is same-engine. Runs through the queue `D:\GnssProcessorSupport\gates\run_queue\slots.py`, priority 2, `RAPID_RUNS_ROOT` = `D:/GnssProcessorSupport/runs_gps`.

**Networks.** A 10-epoch smoke on each bed, then 6 h, 4 threads: `_rap_gps0_s_6` (simulator, start 00:31:00, ring-fix truth audit on), `_rap_gps0_f129_6`, `_rap_gps0_f130_6`, `_rap_gps0_f132_6` (field days, as `_rap_arm_h_f{129,130,132}_6` were made from the field reference file: days 130 and 132 with the day keys of those arms), `_rap_gps0_n145_6` (2026 day 145: the GPS-only field file with the keys by which `_rap_arm_h_n145_6/arm.json` differs from `_rap_arm_h_f129_6/arm.json`, run paths aside; that arm descends from card BRP's day-145 arm and its built-in user is float and undifferenced, so the pair stays one variable apart).

- **Bar B (simulator):** exit 0, every epoch emitted, truth audit 0 wrong held link-epochs and 0 wrong decisions.
- **Bar C (observed days):** exit 0, every epoch emitted.
- A miss of A, B or C stops the step with a report; a miss stays a miss.

**Users** on the GPS-only products, GPS-only themselves:

- the 16-site census on days 129, 130, 132: replays as `_rap_arm_<doy>_<site>` were made (the day's network arm with the closed-loop station and `replay_products_path` changed), named `_rap_gps0_<doy>_<site>`;
- day 145, the poster's 17 starts at 03:00 for 3 h: fixing and never fixing as `_rap_agu3_rf1123x_145_<site>` and `_rap_agu3_rf1123f_145_<site>` (their arm files with `processing.active_systems` = [GPS] and `replay_products_path` the GPS-only day-145 products), named `_rap_agu3_rgps0x_145_<site>` and `_rap_agu3_rgps0f_145_<site>`; GPS-only standard PPP as `_rap_agu3_pppF1123_145_<site>` (same file, `processing.active_systems` = [GPS], 10 degree mask), named `_rap_agu3_pppGps0_145_<site>`.

**Readings** (no bar; they define the baseline), each beside the GPS + Galileo baseline (`runs_irm\_rap_arm_h_*_6`, census `runs_irm\_rap_arm_<doy>_<site>`, the day-145 starts graded in `gates\net305\f1123_d145\`):

1. held share of `G:L1C/L2W` by hour against the same family of the GPS + Galileo run;
2. GPS integers compared free of the frame against the GPS + Galileo run, per day (`gates\adopt_2026-11-23\manager_check\manager_integer_frames2.py`, per family, with its planted-link self-test): links compared, links different, each difference with its size and span;
3. the baseline's known GPS weaknesses (`CLAUDE.md`, "Baseline of the reference files"): the two wrong integers of day 130 (KOKV00USA G31, GAMB00PYF G08) and the holds the post-fit phase contradicts (day 129 GCGO00USA G32; day 130 SGOC00LKA G13, PARK00AUS G26, KOKV00USA G32 with G21; day 132 SOLO00SLB G27): present, absent or changed;
4. built-in user 3D median by hour; the census (median over sites of the hours 2 to 6 change, per day); the day-145 starts: error after the first hour, minutes to 10 cm and to 5 cm, share of epochs fixed, wrong holds by the hold check, fixing against never fixing against PPP;
5. seconds per epoch and peak memory against the GPS + Galileo runs; interrupted-satellite marks per day.

Grading rules: hour 1 is ignition (settled figures from hours 2 to 6); graders that pool systems or assume 2024 for the hour clock are checked before use (day 145 is 2026); numbers from different engines or simulator fixtures are not compared.

**Identity for later arms.** A Release engine built from the branch tip (`scripts\wt_build.ps1 -Config x64-Release`, renamed copy `gnss_processor_gps1130.exe` in the exe folder, sha256 recorded) reproduces a 2 h GPS-only simulator run of `int1123k` byte for byte in products and traces (`scripts/nom_td_gate.py`). A difference is reported with its first differing file.

---

## 2026-11-30: results

Everything below was read by script from the run folders (tools and outputs in `D:/GnssProcessorSupport/runs_gps/_tools/`, readings in `_tools/out/`). Engine `gnss_processor_int1123k.exe` (sha256[:16] a638ca112925ed1e) for every run of both sides. Every GPS-only arm differs from its GPS + Galileo counterpart in `processing.active_systems` and its own output paths only (checked key by key for the 5 networks and the 99 users; the day bases equal `_rap_arm_h_<day>_6/arm.json` with GPS only, `_tools/make_bases.py`).

### R1. Bars

- **A: PASS** (section 3).
- **B: PASS.** `_rap_gps0_s_6`: exit 0, 720 of 720 epochs emitted, first epoch second of week 261060; truth audit: held link-epochs right 215,987, WRONG 0, without a true integer 11,455; decisions WRONG 0 (GPS + Galileo `_rap_arm_h_s_6`: 406,385 right, 0 wrong, 0 wrong decisions).
- **C: PASS.** Days 129, 130, 132 and 2026 day 145: exit 0, 720 of 720 epochs emitted each. The 10-epoch smokes (simulator, day 129): exit 0, 10 of 10. All 99 users (48 census, 34 starts, 17 PPP) exit 0.

### R2. Identity for later arms

`gnss_processor_gps1130.exe` (branch tip `66aba2f`, `wt_build.ps1 -Config x64-Release -Target gnss_processor`, AVX2; sha256[:16] 13b84b18074a10ef; copy in `gates\exe\x64-Release\`) against `int1123k` on the 2 h GPS-only simulator arm (`_rap_gps0_s_2h_k`, `_rap_gps0_s_2h_b`): `nom_td_gate.py --whole` RESULT IDENTICAL (products.txt 45,438 lines, every logs CSV, the manifest, stdout, main_log, rt_engine.log, exit code). The branch tip carries card RSG's warm-resume guard, which `int1123k` lacks; a fresh run does not reach it.

### R3. Networks, GPS-only beside GPS + Galileo (same engine)

| Bed | held share G:L1C/L2W, hours 2 to 6 mean (%) | built-in user 3D median, hours 1 to 6 (m) | marks (GPS) | s per epoch |
|---|---|---|---|---|
| simulator | 88.2 / 90.3 | 0.882 0.145 0.127 0.042 0.142 0.041 / 0.685 0.098 0.033 0.027 0.022 0.016 | 36 / 63 (36) | 0.83 / 1.80 |
| day 129 | 78.5 / 80.7 | 1.135 0.343 0.016 0.011 0.024 0.049 / 2.280 0.092 0.026 0.012 0.008 0.007 | 52 / 88 (54) | 0.87 / 1.95 |
| day 130 | **46.9 / 76.6** | 1.588 0.484 0.037 0.047 0.073 0.103 / 2.036 0.110 0.020 0.036 0.043 0.038 | 40 / 42 (40) | 0.84 / 1.85 |
| day 132 | 75.3 / 76.5 | 0.963 0.198 0.010 0.083 0.041 0.011 / 0.602 0.049 0.032 0.026 0.015 0.007 | 40 / 67 (40) | 0.82 / 1.85 |
| 2026 day 145 | 86.2 / 86.8 | 1.100 0.191 0.032 0.035 0.036 0.015 / 1.026 0.167 0.196 0.272 0.185 0.106 (float, undifferenced user of that arm) | 5 / 11 (5) | 0.34 / 2.39 |

Held share by hour (GPS-only / GPS + Galileo): simulator 13.6 78.5 90.6 91.5 90.6 89.8 / 21.7 87.8 90.9 91.7 91.2 89.9; day 129 2.1 58.0 82.4 84.6 84.4 83.1 / 4.8 70.0 80.9 84.2 84.5 83.7; day 130 3.0 32.5 45.2 47.7 52.2 56.7 / 5.2 61.8 80.4 80.0 80.9 80.1; day 132 7.6 64.8 75.2 78.9 78.5 78.9 / 12.8 67.3 76.4 79.2 79.6 79.8; day 145 21.0 85.0 86.8 85.9 87.1 86.4 / 27.4 87.0 87.1 86.0 87.4 86.7.

Cost. Wall time over the 720 epochs, both sides through the queue at 4 threads in the same ticket grouping (simulator with day 129, day 130 with day 132, day 145 alone), but under different machine load on different days: GPS-only 591 to 626 s for four runs (five engines and a build on the machine) and 247 s for day 145 (two 2 h identity runs beside it); GPS + Galileo 1,294 to 1,722 s. The ratio is about 2.2 at comparable load; the day-145 figure reflects a quieter machine, not a different cost. Peak working set (GPS-only, sampled every 5 s): simulator 2.54 GiB, field 4.17 to 4.49 GiB; the GPS + Galileo runs recorded none.

Day 130 is the one bed where GPS alone fixes far less: 632 GPS links decided against the GPS + Galileo run's 1,424 (both systems), 250 held at the end, and 98,108 GPS link-epochs refused at the fraction test (the GPS + Galileo run's total over both systems: 67,172), led by stations of the South Atlantic and South America (SAVO00BRA, POVE00BRA, BOGT00COL, WIND00NAM, STHL00GBR). Read as the GPS float solution being weaker without Galileo on that day; not diagnosed further.

### R4. GPS integers free of the frame (G:L1C/L2W, GPS-only A against GPS + Galileo B; `manager_integer_frames2.py`, planted-link self-test PASS on every day)

| Bed | link-epochs compared | DIFFERENT | NOT ATTRIBUTABLE |
|---|---|---|---|
| simulator | 207,097 | 0 | 0 |
| day 129 | 160,066 | 69 on 2 links | 0 |
| day 130 | 61,543 | 763 on 31 links | 614 on 36 links |
| day 132 | 150,743 | 163 on 1 link | 0 |
| 2026 day 145 | 190,205 | 0 | 0 |

Each difference with its span (A minus B beyond the frames, cycles on both bands), and which side card HLA's statistic contradicts (largest |z| of the 30-minute post-fit narrow-lane mean of each run's overlapping hold; RULE = past 5 for 20 epochs; null over each run's GPS held link-epochs; `_tools/out/contradicted.txt`):

- Day 129: MAJU00MHL G22, 05:28:30 to 05:57:00, (-1, -1) x58: GPS-only contradicted (13.7, RULE), GPS + Galileo not (5.7). MAJU00MHL G17, 05:21:00 to 05:26:00, (-1, -1) x11: GPS + Galileo contradicted (8.8, RULE), GPS-only 11.4 without the rule.
- Day 132: SOLO00SLB G14, 04:38:30 to 05:59:30, (-1, -1) x163: **the GPS + Galileo hold is contradicted (24.5, RULE), the GPS-only one is not (4.3)**. This hold is not among the baseline's listed weaknesses.
- Day 130 (31 links; the full list with spans in `_tools/out/frames_f130.txt`): the largest are SGOC00LKA G13 03:07:30 to 04:20:00 (+1, +1) x117 and (+2, +2) x11 (both contradicted: GPS-only 6.0, GPS + Galileo 11.3); ULAB00MNG G24 03:50 to 05:00 (-1, -1) x59, (+1, +1) x44 (neither); KOKV00USA G21 04:40:30 to 05:48:30 (-1, -1) x38, (+1, +1) x34 (both); SOLO00SLB G27 04:02:30 to 04:31:00 (-1, -1) x58 (GPS + Galileo only); GCGO00USA G28 05:13 to 05:59:30 (-1, -1) x47 (neither by the rule; GPS-only 5.4); COCO00AUS G20 05:10 to 05:35:30 (+1, +1) x42, (+2, +2) x2 (GPS-only); SOLO00SLB G14 (+2, +2) x38 (both); COCO00AUS G07 (-2, -2) x35 (GPS-only). Of the 31, the rule fires on the GPS-only hold alone at 5 links, on the GPS + Galileo hold alone at 5, on both at 5, on neither at 16. Every day-130 difference lies after 03:00 and at a station with few compared links (the 36 not-attributable links are of the same stations: MAJU00MHL, WARK00NZL, KOKV00USA, REYK00ISL, NIUM00NIU, COCO00AUS).

Holds the rule contradicts, GPS links, GPS-only / GPS + Galileo (one instrument on both runs, a wider net than the six holds of `CLAUDE.md`, which card HLA confirmed with a witness): simulator 0 / 0; day 129 25 / 24; day 130 22 / 36; day 132 22 / 26; day 145 7 / 6. Mostly the same edge stations on both sides (MAJU00MHL, NIUM00NIU, PARK00AUS, GCGO00USA, KOKV00USA).

### R5. The baseline's known GPS weaknesses

| Day, link | GPS + Galileo (this read) | GPS-only | Verdict |
|---|---|---|---|
| 130 KOKV00USA G31 (wrong integer) | held 04:02 to 05:59, max abs z 8.2, RULE | held 04:18 to 05:59, max abs z 3.0; frame-free (-1, -1) against the baseline in the 3 epochs where compared (04:31 to 04:32) | changed: a different integer, one the phase does not contradict |
| 130 GAMB00PYF G08 (wrong integer) | held 03:03 to 05:59, 12.5, RULE | never held | absent |
| 129 GCGO00USA G32 | 01:47 to 05:34, 23.4, RULE | 01:47 to 05:42, 23.6, RULE; same integer (no frame-free difference) | present |
| 130 SGOC00LKA G13 | 01:52 to 04:20, 11.3, RULE | 01:52 to 04:24, 6.0, RULE; frame-free (+1, +1) from 03:07 | changed: another integer, still contradicted |
| 130 PARK00AUS G26 | 00:26 to 03:02, 7.7, RULE | 00:46 to 02:30, 2.9; no frame-free difference | changed: shorter, not contradicted |
| 130 KOKV00USA G32 | 01:02 to 04:06, 11.2, RULE | 01:14 to 01:30 only (too short for the 30-minute mean) | absent in effect |
| 130 KOKV00USA G21 | 01:11 to 05:59, 11.5, RULE | 02:07 to 05:59, 9.4, RULE; frame-free one cycle either way in 04:40 to 05:48 | present, changed in part |
| 132 SOLO00SLB G27 | 01:22 to 04:23, 10.3, RULE | 01:25 to 04:36, 9.8, RULE; same integer | present |

### R6. Users

Census, 16 sites, median over sites of the per-site change of the mean hourly p50 over hours 2 to 6, GPS-only minus GPS + Galileo (`_tools/out/census.txt`; the GPS + Galileo row reproduces `gates\adopt_2026-11-23\arm_users_grade_129.txt` exactly):

| Day | median site p50 by hour, GPS-only (m) | GPS + Galileo (m) | change hours 2 to 6 | better / worse by 1 cm |
|---|---|---|---|---|
| 129 | 1.100 0.295 0.092 0.055 0.046 0.075 | 0.818 0.094 0.046 0.021 0.026 0.028 | +6.3 cm | 0 / 15 |
| 130 | 1.045 0.327 0.083 0.067 0.047 0.084 | 0.695 0.104 0.041 0.030 0.036 0.038 | +6.7 cm | 0 / 14 |
| 132 | 1.067 0.240 0.099 0.115 0.050 0.025 | 0.684 0.105 0.049 0.030 0.027 0.023 | +6.2 cm | 1 / 15 |

Worst sites over hours 2 to 6: SCRZ00CHL +27 to +68 cm, STPM00SPM +16 to +59 cm, ASCG00SHN +19 to +31 cm, UTQI00USA +3 to +24 cm.

2026 day 145, the poster's 17 starts (03:00, 3 h, 10 degree mask; `grade145.py`, the poster's `pf_grade.py` with the day and root patched, which reproduces `gates\net305\f1123_d145\summary.json` exactly on the GPS + Galileo runs):

| Set | minutes to 10 cm, median | minutes to 5 cm, median (reached) | 3D median, minutes 60 to 180 |
|---|---|---|---|
| fixing, GPS-only | 47.5 | 62.0 (11 of 17) | 2.94 cm |
| never fixing, GPS-only | 47.5 | 62.0 (11 of 17) | 3.10 cm |
| standard PPP, GPS-only | 45.5 | 96.5 (13 of 17) | 4.14 cm |
| fixing, GPS + Galileo | 18.5 | 42.0 (17 of 17) | 1.92 cm |
| never fixing, GPS + Galileo | 18.5 | 42.0 (17 of 17) | 2.39 cm |
| standard PPP, GPS + Galileo | 18.5 | 35.25 (16 of 17) | 2.93 cm |

Fixed share of epochs (median over starts): GPS-only 34.7 %, 50.8 % after the first hour (GPS + Galileo 67.5 %, 100.0 %); four starts fix almost never (BAKE 0.8 %, POHN 2.2 %, SCRZ 0.0 %, UTQI 0.0 %). Hold check (G L1C/L2W against the never-fixing user): 11,364 held, 10,498 right, 0 wrong, 866 unverified (GPS + Galileo, same pair: 14,077 held, 0 wrong). Paired by start after the first hour: fixing smaller than PPP in 14 of 17 (median 0.89 cm), fixing smaller than never fixing in 11 of 17 (0.19 cm), never fixing smaller than PPP in 13 of 17. GPS-only against GPS + Galileo after the first hour: fixing +1.04 cm (worse in 14 of 17), never fixing +0.99 cm, PPP +1.54 cm.

### R7. What surprised

1. Day 130 alone loses a third of the GPS holds without Galileo (held share 47 % against 77 %); the other observed days and the simulator lose 1 to 2 points.
2. Without Galileo the GPS integers are identical free of the frame on the simulator and on 2026 day 145, and differ at three links on days 129 and 132; on day 132 the GPS-only network avoids a GPS + Galileo hold that the latter's own post-fit phase contradicts (SOLO00SLB G14, z 24.5), and on day 130 it does not hold GAMB00PYF G08 and holds KOKV00USA G31 on an integer the phase accepts.
3. The GPS-only user costs more than the network: census +6 cm over hours 2 to 6 on every day, the poster's starts 2.5 times slower to 10 cm and fixed in half the epochs. The fixing user still leads GPS-only PPP after the first hour (14 of 17 starts).

### Proposed paragraph for `CLAUDE.md` (not applied)

> **GPS-only lineage `golden_{field,sim}_gps_refound` (card GOR, 2026-11-30; the author's depth-first roadmap, step 1).** The reference files' generated output with `processing.active_systems` = [GPS] for the network and the built-in user, every other key unchanged (signals L1C/L2W, ring-fix pair G:L1C/L2W, the station lists, 30 s); the Galileo entries left in the file are inert. Baseline `_rap_gps0_{s,f129,f130,f132,n145}_6` under `D:/GnssProcessorSupport/runs_gps` (6 h, 4 threads, exe `gnss_processor_int1123k.exe`; the branch-tip exe `gnss_processor_gps1130.exe`, sha256[:16] 13b84b18074a10ef, reproduces it byte for byte on the 2 h simulator arm); census `_rap_gps0_<doy>_<site>`, day-145 starts `_rap_agu3_rgps0{x,f}_145_<site>`, PPP `_rap_agu3_pppGps0_145_<site>`. Every run exit 0, every epoch emitted. Sim truth audit: 215,987 held link-epochs right, 0 wrong. Built-in user 3D median by hour 1 to 6: simulator 0.88 0.15 0.13 0.04 0.14 0.04 m, DOY 129 1.14 0.34 0.02 0.01 0.02 0.05 m, DOY 130 1.59 0.48 0.04 0.05 0.07 0.10 m, DOY 132 0.96 0.20 0.01 0.08 0.04 0.01 m. Census against the GPS + Galileo reference: +6.2 to +6.7 cm over hours 2 to 6. Held share of G:L1C/L2W within 2.2 points of the GPS + Galileo run except DOY 130 (47 % against 77 %). GPS integers free of the frame against the GPS + Galileo run: 0 different on the simulator and 2026 day 145, 2 links on DOY 129, 1 on DOY 132 (SOLO00SLB G14, where the GPS + Galileo hold is the contradicted one), 31 on DOY 130. About 0.85 s per epoch at the queue's load (2.2 times faster than GPS + Galileo), 4.2 to 4.5 GiB peak on the field. New GPS-only arms are copies of these two files.

## 2026-11-30: step 8, the fixed constants of the network integer fixing (added by the managing session)

The managing session added step 8 to this card on 2026-11-30, after the owner's remark that the isolated approach "will also give us ability to remove any ad-hoc decisions, like the 12 max new integers per epoch". It has two parts: 8a, an inventory reading with no new run; 8b, one arm with one key changed. Neither part has a bar, and nothing is adopted.

### 8a. The constants the GPS-only reference carries, and what each refused

The starting list is card THI (`docs/cards/tooling/THI_threshold_inventory_2026-11-19.md`, rows RF-01 to RF-09, RF-14, RF-15). Values come from `include/network/ar/RingFix.hpp`, the table of time windows (`include/network/driver/TimeWindows.hpp`, as the run start prints it) and the reference file's `network.ring_fix` block. The tests in `ringFixDecideStep` (`src/core/network/ar/RingFix.cpp`) run in a fixed order: window, code event, fraction, odds, lattice, persistence, wide-lane fraction, and then the cap over the links that passed every test. A refused link-epoch is therefore charged to the first test it fails. Counts are GPS link-epochs refused, from `logs/network_ring_fix.csv` (`state` refused, column `refused`), hours from the first emitted epoch, given as hour 1 / hour 2 / mean of hours 3 to 6 (`runs_gps/_tools/refusals.py`, output `_tools/out/refusals.txt` by hour).

| Constant (source) | Value | Refusals, sim; day 129; day 130; day 132; 2026 day 145 | What it protects against (code comment and card NRF) |
|---|---|---|---|
| Event window, `kRingFixWindowS` (time-window row "ring fix event window"; THI RF-07) | 600 s | window: 17,629/2,790/2,306; 25,286/6,739/2,926; 27,752/6,858/3,442; 18,155/6,007/5,110; 13,517/3,278/3,172 | A decision on a link whose carried float was just disturbed. No decision while either band's carry was re-levelled (birth, slip re-level, drop, erase), latched, or was a tree link or released within 600 s, or when the link was not a chord with a float throughout the window (NRF section 4.1, "the damage gate"). |
| Chord gap, `kRingFixGapS` (THI RF-08) | 45 s | counted under window | A pause above 45 s restarts the window's continuity count (NRF 4.1). |
| Fraction bound, `kRingFixMaxFracCyc` (THI RF-02) | 0.20 cycle | fraction: 9,968/2,038/399; 9,302/4,568/2,500; 8,532/19,486/17,522; 10,892/4,511/2,273; 7,260/714/884 | Rounding a float that sits far from any integer. Kept under the odds gate as a separate bound on the ionosphere-free N1 fraction (NRF section 10, change L: "the fraction bound kept"). |
| Log-odds bound, `kRingFixMinLogOdds`, with `network.ring_fix.sigma_scale` 1 (THI RF-03, RF-04) | ln(1e6) = 13.8155, for N1 and the wide lane | odds: 9,843/2,588/492; 7,926/4,338/349; 5,772/2,727/384; 7,741/2,383/359; 10,155/396/325 | A wrong integer when the next integer is nearly as likely. The likelihood ratio between the nearest and the next integer must be at least 1e6, with (1 - 2d)/(2 sigma^2) on the formal sigma. Chosen at 1e6, "deliberately not 1e4" (NRF section 10). |
| Sigma bound, `kRingFixMaxSigmaCyc` (THI RF-01) | 0.10 cycle | 0 on every bed: not tested under gate `odds` | The frozen gate's formal-sigma bound. Inert in the reference (THI row 3). |
| Persistence, `kRingFixPersistEpochs` (time-window row "ring fix persistence"; THI RF-09) | 10 epochs (300 s at 30 s) | persist: 2,145/2,430/1,145; 958/3,521/1,527; 722/2,304/1,192; 1,887/2,705/1,771; 3,414/1,694/1,414 | A decision on one lucky epoch. The link must pass with the same (N1, N2) at each of its last 10 candidate epochs, and any refusal restarts the count (NRF 4.1). |
| Wide-lane fraction, `network.ring_fix.wl_frac_max` (THI RF-05) | 0.25 cycle | wl_fraction: 1/1/3; 5/50/38; 15/41/24; 13/21/29; 24/33/25 | A wide lane rounded to the wrong integer, which an error both runs share would pass. Tested last, so a refusal names a link every other test would decide. Motivated by 27 % of GPS L1C/L2W arcs carrying a wide-lane offset above 0.25 cycle (NRF section 19, part 3). |
| Decision cap, `network.ring_fix.max_decisions_per_epoch` (loader default 3, the former constant `kRingFixMaxDecisionsPerEpoch`; the reference 12) | 12 per epoch | cap: 0/11/0; 1/51/0; 0/0/0; 0/12/0; 8/0/0 | Too many decisions taken at once from one solve (change O, NRF section 10: "at most 3 per epoch ... The next solve, which the earlier holds already enter, decides on the later links"). The value 3 was "set when a wrong decision was still expected" (NRF section 44). With 12 and with no cap, every simulator bar passed (section 48, `kq0_sim`: 0 wrong, up to 27 decisions in one epoch). 12 was adopted. |
| Lattice veto (no constant) | | 0 on every bed | A gate integer that disagrees with the producer's lattice of fixed cycles (NRF 4.1). |
| Code-event window, `network.ring_fix.code_event_window_s` | off (0) | not tested | |
| Settled wait, `network.ring_fix.settled_wait_emissions` | 10 emissions | no refusal (it delays the stream's settled flag, not a decision) | A user fixing on a satellite the moment it enters the settled set (NRF section 45 onwards). |
| Held-link monitor, `kRingFixMonitorBoundM`, `kRingFixMonitorEpochs` (THI RF-14, RF-15) | 0.03 m, 4 epochs | releases, not refusals: monitor releases 0; 5; 2; 3; 4 over 6 h | A held integer its post-fit ionosphere-free phase contradicts (NRF 4.1, section 7 item 5). THI row 1: 12.6 robust scales of the clean held residual, catches 2 of 38 one-signed holds. |
| Hold sigma, `kRingFixHoldSigmaM` | 1e-4 m | no refusal | The hold is a tight prior row rather than an exact constraint (NRF section 7, item 4). |

Decisions per hour (GPS links): sim 200/257/115, day 129 73/328/122, day 130 46/192/98, day 132 167/254/155, day 145 323/153/126. In hours 3 to 6, window and persistence refuse about ten times as many link-epochs as the gate's own tests on most beds. Day 130 is the exception: its fraction refusals rise to 15,000 to 21,000 per hour from hour 2 on, against 400 to 2,500 on the other beds. That is the day-130 loss of R3, located at the fraction bound.

**Is the solution re-conditioned between two decisions of one epoch? No.** In `ringFixDecideStep` (RingFix.cpp, from line 690), every link that passes all tests in an epoch is collected, ranked by the log-odds of N1, and held in that order, up to the cap. All of them are decided from the one float and covariance of that epoch's solve. No decision updates the remaining links' floats; a hold enters only the next epoch's solve as a prior row. The cap therefore stands in for sequential conditioning, which would update the remaining floats on each decided integer before the next one is tested.

### 8b. One arm, one key: the cap set beyond reach (`network.ring_fix.max_decisions_per_epoch` 0, "no cap")

Arms `runs_gps/_rap_gps0cap0_{s,f129}_6`: the baseline arm with that one key changed (checked key by key), same engine `int1123k`, 6 h, 4 threads. Readings `_tools/out/cap_read.txt`, `frames_cap0_{s,f129}.txt`.

| Reading | sim, baseline / no cap | day 129, baseline / no cap |
|---|---|---|
| exit, epochs | 0, 720 / 0, 720 | 0, 720 / 0, 720 |
| truth audit: wrong decisions, wrong held link-epochs | 0, 0 / 0, 0 (right 215,987 / 216,000) | n/a |
| held share G:L1C/L2W, hour 1; hour 2 | 13.6; 78.5 / 13.6; 78.5 % | 2.1; 58.0 / 2.1; 58.1 % |
| time to 80 % held (holding 10 minutes) | 82.5 / 82.5 min | 115.0 / 115.0 min |
| decisions in 6 h; largest in one epoch; epochs above 12 | 916; 12; 0 / 916; 19; 1 | 889; 12; 0 / 889; 29; 5 |
| GPS integers free of the frame against the baseline | 0 different of 212,516 compared | 0 different of 175,057 compared, 0 not attributable (self-test PASS) |
| built-in user 3D median, hours 1 to 6 (m) | identical: 0.882 0.145 0.127 0.042 0.142 0.041 | 1.135 0.343 0.016 0.011 0.024 0.049 / 1.135 0.346 0.016 0.011 0.024 0.049 |

On GPS alone the cap of 12 binds only in hour 2 (11 and 51 link-epochs). Removing it takes the same decisions a few epochs sooner (up to 29 in one epoch), adds 13 and 64 held link-epochs, changes no integer, and moves the built-in user by 3 mm in hour 2 of day 129 only. With no re-conditioning between decisions of an epoch, the cap is the only within-epoch limit on joint decisions from one unconditioned solve. On these two beds that limit is not exercised: no decision taken past 12 was wrong (simulator truth), and on day 129 none differs from the baseline.
