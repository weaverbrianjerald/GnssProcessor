# GOR: the GPS-only L1/L2 reference lineage and its baseline

**STATUS**

- **id:** GOR
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-30 as step 1 of the author's depth-first roadmap of that day. A new generated lineage beside the GPS + Galileo reference files: `config/golden/golden_field_gps_refound.json` and `golden_sim_gps_refound.json`, each the reference file's generated output with `processing.active_systems` = [GPS] for the network and the built-in user, every other key unchanged (signals L1C and L2W, the ring-fix pair G:L1C/L2W, the station lists, 30 s). Baseline read 2026-11-30 on the GPS + Galileo baseline's engine: bars A, B, C pass (simulator 215,987 held link-epochs right, 0 wrong); held share within 2.2 points of the GPS + Galileo run except day 130 (47 % against 77 %); GPS integers free of the frame identical on the simulator and 2026 day 145, 3 links different on days 129 and 132, 31 on day 130; census +6.2 to +6.7 cm over hours 2 to 6; day-145 starts 47.5 min to 10 cm against 18.5; about 2.2 times faster per epoch. The branch-tip engine reproduces the GPS-only simulator run byte for byte. Step 8 (the managing session's addition): the ring fix's fixed constants with their refusals per hour on each bed; decisions of one epoch are not re-conditioned on each other; the decision cap set beyond reach changes no integer on the simulator or day 129 (0 wrong, up to 29 decisions in one epoch). Steps 9 and 10: no cap changes no integer on any of five beds; day 130's loss (stations in Europe, West Africa, the Indian Ocean and Australia, not South America as first written) is a half cycle on both bands of whole stations' chord floats, absent once Galileo's observations are in the solve with its integers unfixed (held share back to 80 %); the term in the GPS-only station block is not determined. The owner's ruling of 2026-11-30 (2026 data only; one evaluation standard) replaces further 2024 work; the standard E26 is registered before its runs. E26 baseline (2026-12-01): bars pass; the 85 GPS-only fixing starts 3.31 cm after the first hour, 41.5 min to 10 cm, 39 % of epochs fixed (GPS + Galileo 1.86 cm, 17.5 min, 64 %); the cap set beyond reach changes no integer and no start.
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

## 2026-11-30: steps 9 and 10 (added by the managing session)

The managing session ordered both steps the same night, with the owner asleep. Engine `int1123k` throughout, through the queue at priority 2, 4 threads, runs under `runs_gps`. Nothing is adopted.

### Correction to R3 (day 130's losing stations)

R3 named SAVO00BRA, POVE00BRA, BOGT00COL, WIND00NAM and STHL00GBR as leading day 130's fraction refusals. That list came from the run-end line "the first links", which prints in table order, not by count, and it is wrong. The counts from `network_ring_fix.csv` put the most refusals (share of the station's GPS rows) at YKRO00CIV 2,882 (60 %), MRO100AUS 2,758 (61 %), SEYG00SYC 2,522 (44 %), REYK00ISL 2,513 (49 %), DJIG00DJI 2,506 (43 %), MRC100USA 2,443 (59 %), BSHM00ISR 2,364 (60 %), BOR100POL, GOP600CZE and the German stations FFMJ, PTBB, POTS, WTZS, LEIJ (45 to 48 %). The five named stations have a fraction-refusal share of 18.1 %, against 49.4 % at the top 14 and 32.8 % at the other 39 (`_tools/out/d130_frac.txt`, `d130_arcs.txt`). The loss is network-wide, heaviest in Europe, West Africa, the Indian Ocean and Australia.

### Step 9. The no-cap arm on the other beds

`runs_gps/_rap_gps0cap0_{f130,f132,n145}_6`, the baseline arm with `network.ring_fix.max_decisions_per_epoch` 0 (checked key by key). Readings `_tools/out/cap_read_step9.txt`, `frames_cap0_<day>.txt` (planted-link self-test PASS on each).

| Bed | GPS integers free of the frame against the baseline | held share G:L1C/L2W by hour, no cap (baseline) | largest decisions in one epoch, no cap (baseline) | built-in user |
|---|---|---|---|---|
| day 130 | 0 different of 86,721 compared; held link-epochs identical (108,344) | 3.0 32.5 45.2 47.7 52.2 56.7 (identical) | 11 (11): the cap never binds | identical |
| day 132 | 0 different of 162,103 | 7.6 64.8 75.2 78.9 78.5 78.9 (identical to 0.1) | 23 (12), one epoch above 12 | +1 mm in hour 2, otherwise identical |
| 2026 day 145 | 0 different of 193,635 | 21.0 85.0 86.8 85.9 87.1 86.4 (identical) | 16 (12), two epochs above 12 | identical |

With step 8b (simulator, day 129): on five GPS-only beds, removing the cap takes the same decisions (916, 889, 632, 1,042, 981), changes no integer, and leaves the time to 80 % held unchanged (82.5, 115.0, never, 208.0, 71.0 min). The largest single-epoch count reaches 29.

### Step 10. Day 130's loss at the fraction bound

**(a) Where.** GPS-only: 98,108 GPS link-epochs refused at the fraction bound (35.9 % of the GPS rows), 15,994 to 21,016 per hour in hours 2 to 5. Same links with Galileo: 29,300 (10.7 %), with 2,857 to 6,380 per hour after hour 1. Stations: see the correction above. Satellites: G19 7,942, G17 6,797, G22 6,725, G23 5,713, G30 5,456, G24 5,344 (with Galileo the most refused are G27, G16, G03, at 1,400 to 2,400). Time: every affected station's first fraction refusal falls at 60 to 75 min, the end of the event window's first hour; the offset then persists to the end of the run.

**(b) Shape** (`d130_frac.txt`, `d130_fine.txt`). The refused floats are precise and far from an integer: sigma_if median 0.059 cycle, |s| median 0.425 (s = n_if − round(n_if)), the wide lane near its integer (frac_wl median 0.063). The fine histogram of |s| rises steadily to its mode at 0.49 to 0.50. That is half a cycle, not the 0.471 a wide lane one cycle off would leave. Of the rows with |s| above 0.40, the per-band chord fractions are equal within 0.055 cycle (|p1| median 0.305, |p2| 0.282, p1 − p2 wrapped 0.055): the floats sit off the integers by the same number of cycles on L1 and L2. The offset is shared. Per station and epoch, R > 0.8 in 79.2 % of groups against a shuffled null of 55.9 % (median R 0.929 against 0.823). Per satellite and epoch, it is 68.0 % against 45.4 %. At the most affected stations one value holds for hours with R 0.9 to 1.0: PTBB00DEU +0.42 to +0.50 then −0.49 then +0.33, nearly the same as WTZS00DEU and GOPE00CZE at the same epochs. With Galileo and on GPS-only day 129, the refused fractions spread over 0.2 to 0.5 with no peak at 0.5 (13.6 % and 15.9 % within 0.05 of 0.471, against 51.9 % on GPS-only day 130).

Excluded on the runs on disk:
- **Not the ionosphere.** Along the geometry-free direction a wide-lane cycle is 0.672 m of L1 slant ionosphere. On the refused links the GPS-only slant ionosphere (`iono_total_m`, double-differenced over stations and satellites to remove level differences) agrees with the GPS + Galileo run's within |dd| median 0.021 m, with none near 0.67 m (`d130_iono.txt`).
- **Not a whole-cycle frame offset per band**, which leaves n_if integer; and not the tree-edge targets, whose fractions are 0.000 on both bands at every hour for the affected stations and the rest alike (`d130_edges.txt`).
- **Not one parent satellite.** The European cluster hangs from G05 until about 02:00 and from G24 afterwards, at tree depth 4 to 14. Its shared fraction does not step at the change.
- **Not the receiver code bias.** `GPS_ISC_C1W` at PTBB00DEU, YKRO00CIV and JPLM00USA is equal in the two runs to the millimetre.
- **Not the cap**: identical without it (step 9).

**(c) Arcs at the losing stations** (`d130_arcs.txt`). Arc length (median link-epochs per link 257 at the top 14, 239 at the rest) and the wide-lane fraction (median 0.044 against 0.021, p90 0.239 against 0.218) differ little. The top 14 carry more prior-residual census events (280 per station against 198), the carried priors in tension with the data. Slips (gf_jump) are not concentrated there. Since the ionosphere is excluded above, the slant ionosphere's rate does not carry the offset.

**(d) The same links with Galileo.** Of the 89,576 GPS-only fraction refusals in hours 2 to 6, the GPS + Galileo run holds 64,242 at the same link-epoch and refuses 11,727 at the fraction bound; the rest are refused by other tests or absent. Both runs share the GPS observations and every GPS model (wind-up, attitude, tides, ionosphere). A half cycle that came from the GPS observation model would therefore appear in both. The double-differenced per-band carried floats (`network_dd_fractional.csv`, matched rows with the same reference satellite) are too loose to decide, with sigma 0.3 to 0.8 cycle per band (`d130_ddfrac.txt`).

**The discriminating test, one existing key.** The GPS + Galileo baseline arm with `network.ring_fix.pairs` = ["G:L1C/L2W"]: Galileo stays in the solve, but its integers are not decided or held. Runs `runs_gps/_rap_ggGpair_{s,f129,f130}_6`, exit 0 and 720 of 720 epochs each (`ggG_read.txt`, `frames_ggG_<day>.txt`, self-test PASS):

| Bed | G held share by hour: GPS + Galileo / Galileo unfixed / GPS-only | G fraction refusals, hours 3 to 6 per hour | truth audit |
|---|---|---|---|
| simulator | 21.7 87.8 90.9 91.7 91.2 89.9 / 18.9 83.3 90.7 91.7 90.6 89.8 / 13.6 78.5 90.6 91.5 90.6 89.8 | 232 to 350 / 296 to 420 / 317 to 475 | Galileo unfixed: 220,840 right, 0 wrong, 0 wrong decisions |
| day 129 | 4.8 70.0 80.9 84.2 84.5 83.7 / 4.1 67.3 82.6 85.1 84.2 83.5 / 2.1 58.0 82.4 84.6 84.4 83.1 | 1,655 to 3,853 / 1,682 to 2,955 / 2,109 to 3,021 | |
| day 130 | 5.2 61.8 80.4 80.0 80.9 80.1 / 4.6 57.0 80.2 79.6 81.3 79.3 / 3.0 32.5 45.2 47.7 52.2 56.7 | 2,857 to 4,352 / 3,389 to 4,493 / 13,265 to 21,016 | |

With Galileo in the solve and unfixed, day 130's GPS holds return to the GPS + Galileo level (about 80 % from hour 3), and the fraction refusals return to the GPS + Galileo level. GPS integers of that arm free of the frame against the GPS + Galileo baseline: day 129, 2 links differ (MAJU00MHL G22 and G17, (−1, −1), 05:21 to 05:34, the same two links as in R4); day 130, 2 links differ: SGOC00LKA G13 (+1, +1) from 02:53:30 to 04:20:00, and GAMB00PYF G08 (+1, +1) from 05:01 to 05:59. These are the two holds the baseline's post-fit phase contradicts there (R5): SGOC00LKA G13, and the wrong integer GAMB00PYF G08. Here the arm holds them on another integer.

**Carrier.** Shown: day 130's GPS loss comes from the absence of Galileo's observations in the solve, not from Galileo's integers, the GPS observation model, the ionosphere, the tree's integer targets or the cap. Without Galileo, the chord floats of whole stations sit half a cycle off on both bands, shared station-wide and regionally, from the first hour to the end. With Galileo's observations in the same station blocks they do not. Which term of the GPS-only station block carries the half cycle is **not determined**. It is equal in cycles on L1 and L2, so it projects onto both the non-dispersive and the dispersive directions. It is the same observation as card net305's regional coherent fractions (`gates/net305/diagnosis/REPORT_dense.md` section 1b, "the term that carries it is not determined"), seen there at 305 stations with both systems. The ledger rules out the receiver phase-bias floor as a test (`network.phase_datum_eq34_rpb_prior_sigma_m` at 1.0 moves receivers' wet delay by metres and their code bias one for one; the author's decision D0 keeps it off), so it was not run.

**Cheapest next test** (not run; a trace and no estimation change): on GPS-only day 130 for 2 h, write the station-block states of the affected stations per epoch (receiver clock, receiver phase bias per band, ZWD, receiver code bias) beside the same run with Galileo. The question is which state moves by the equivalent of half a cycle between the two at the onset (60 min).

For the lineage: the GPS-only reference is sound on four of five beds. Day 130 shows that GPS alone, at about 60 stations, cannot always separate the station-block terms that Galileo's observations pin down.

## 2026-11-30: the owner's ruling on the 2024 days, and the evaluation standard E26 (registered before its runs)

**Steps 9 and 10.** The managing session's order replacing them reached this session after both were finished and committed (`b395142`), so nothing was stopped. Following the owner's ruling (below), day 130's loss is not pursued, and no further run or analysis is made on 2024 days 129, 130 and 132.

**The ruling** (the owner, 2026-11-30 about 22:00, relayed by the managing session): "Let's only focus on the 2026 data because the 2024 data were during a geomagnetic storm. We also need to use consistent configurations and evaluations, like allowing the network to converge for an hour or two before the user validation begins."

### E26, the standard every later layer uses

The arm bases and templates are in `D:/GnssProcessorSupport/runs_gps/_tools/e26/` (README.md, `base_gps_n143.json` to `base_gps_n147.json`, `base_gps_sim.json`, `user_template.json`, `ppp_template.json`, `make_e26.py`), written once and not changed afterwards.

- **Beds:** the simulator and 2026 days 143 to 147.
- **Network:** 6 h from 00:00:00 (simulator from 00:31:00), 4 threads. Each day takes the GPS-only reference file's settings with only the day's keys changed: `data_download.year`, `data_download.doy`, `files.observation_path`, `network.stations` (the poster network's 55 stations, its 17 test receivers held out), `network.closed_loop.station.rinex_path` and `network.closed_loop.station.position_ecef` (WTZZ00DEU), taken from the poster's day networks. The built-in user is as the reference file has it (fixing, differenced) and is a health reading, not a validation.
- **Network figures:** hours 3 to 6 (held share of G:L1C/L2W, integers free of the frame, marks); the simulator's truth audit over the whole run.
- **User validation** begins after three hours of network convergence. This is the poster's standard experiment, the managing session's choice within the owner's "an hour or two". The 17 receivers start cold at 03:00:00 for 3 h on the 6 h products of the same run, at a 10 degree mask, fixing and never fixing; GPS-only standard PPP (the poster's set F with GPS only) for the same starts is the outside reference. On the simulator the fixture has one receiver outside the network, SZZ000SIM, so the simulator's user form is one fixing and one never-fixing start there from 03:00:00; there is no standard PPP on the simulator. The user's own keys equal those of the poster's fixing user apart from the systems, day, station, mask, duration and threads (checked key by key).
- **User metrics,** from the user's own start: 3D median of minutes 60 to 180, minutes to 10 cm and to 5 cm, share of epochs fixed, the hold check against the never-fixing user (wrong = 0), and fixing against never fixing against PPP paired by start. Grader: the poster's `pf_grade.py`, with the run root and the pair list (G L1C/L2W) set.
- **Bars of a baseline:** exit 0, every epoch emitted, simulator truth 0 wrong. Everything else is a reading.

**What differs from tonight's day-145 arm.** `_rap_gps0_n145_6` descends from card BRP's day arm through `_rap_arm_h_n145_6`. The E26 day-145 base differs from it in 23 keys, all of the built-in user, run length, paths and threads aside:
- the fourteen `estimation.ambiguity_resolution.*` keys of the fixing user: mode 0 to 1; elevation_mask 20, enable_partial_ar false, hold_release_cyc 0.25, hold_variance 1e-7, max_position_sigma_m 0.05, min_epochs 10, nl_iono_free_row true, nl_sigma_floor_cyc 0.04, ratio_threshold 5, ratio_upper_bound 1e4, refloat_partner_signal true, wl_branch_check true and wl_from_float true, all added;
- `estimation.cycle_slip.lli_slip_mask` 3 (added);
- `network.closed_loop.ar_mode` 0 to 1, `consumer_undifferenced` true to false, `pb_hold_presence_flip` false to true, `ar_wl_only` false and `code_bias_gap_response` "full" (both added);
- `network.require_signal_integer_for_ar` true, `network.ring_fix.nn_monitor` true and `network.trace_live_record` true (added).

The network keys are equal.

**Reuse.** Tonight's simulator network `_rap_gps0_s_6` equals the E26 simulator arm and stands. The day-145 network, its 34 starts and the day-143, 144, 146 and 147 work are new. The day-145 GPS-only PPP (`_rap_agu3_pppGps0_145_<site>`) equals the PPP template and stands.

### Proposed, not applied: a generated 2026 field file

The lineage should carry each 2026 field day as a generated file, so that a new arm is a copy of a generated file as for the 2024 field file. The proposal is a manifest entry per day, `golden_field_gps_n<doy>_refound`, whose base is `config/golden/golden_field_gps_refound.json` and whose pins are the six day keys above with the values of `base_gps_n<doy>.json` (the 55-station list included, so the entry is long). The generator would then produce `config/golden/golden_field_gps_n<doy>_refound.json` and its verify would cover it. A shorter variant: one generic 2026 entry whose station list is the poster's, plus a documented rule that a day's arm changes only the date and the date inside the paths. That rule is what `rapid_arm.py` would need to learn (a `--day` option); the per-day entries need no tool change. The generated files would be byte-identical to the E26 bases apart from the provenance comment.

## 2026-12-01: steps 12 and 13, the E26 baseline and the cap on E26

Engine `int1123k` throughout, through the queue at priority 2, 4 threads. Runs under `D:/GnssProcessorSupport/runs_gps`; arms made by `_tools/make_e26_arms.py` and `make_e26l_arms.py` from the E26 folder; tables by `_tools/e26_tables.py` (output `_tools/out/e26_tables.md`); user grades by `_tools/grade_e26.py`, the poster's `pf_grade.py` with the root and the G L1C/L2W pair set (outputs `_tools/out/e26l/`, `e26c0l/`).

**Addendum 1 to E26 (logging).** The first set of 340 starts was made from the user template alone, which lacks the two switches of the ambiguity-resolver debug log that the poster's starts carry. The grader reads that log for the hold check and the fixed share, so with the template alone both read 0. The E26 files stay unchanged. `e26/ADDENDUM_1_logging.md` adds the two switches to every start, and the starts were made again with them (tags `e26l`, `e26c0l`, simulator `e26ul_s_*`). Every one of the 342 starts writes `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` byte-identical with and without the switches (684 of 684 files, `_tools/out/log_identity.txt`). The never-fixing twin sets `wl_branch_check` false where the poster's twin removes it; the loader's default is false, so the two read alike.

**Reuse.** The simulator network `_rap_gps0_s_6` stands (its arm equals the E26 simulator arm). The day-145 network was rerun as `_rap_e26_n145`. Its products equal those of tonight's `_rap_gps0_n145_6`, since only the built-in user's keys differ, so the day-145 starts reproduce the step-4 figures exactly. The day-145 GPS-only PPP stands.

### Bars: all pass

Every network exits 0 with 720 of 720 epochs: `_rap_e26_n143` to `n147` and `_rap_e26c0_n143` to `n147`. The simulator truth audit reads 215,987 held link-epochs right, 0 wrong, 0 wrong decisions. All 85 PPP runs, the 340 starts and the two simulator starts exit 0.

### Networks (hours 3 to 6; built-in user WTZZ00DEU as a health reading)

| Bed | G:L1C/L2W held share (%) | GPS marks | largest decisions in one epoch, baseline / no cap | s per epoch | built-in user 3D median, hours 1 to 6 (m) |
|---|---|---|---|---|---|
| simulator | 90.6 | 34 | 12 / 19 | 0.83 | 0.882 0.145 0.127 0.042 0.142 0.041 |
| 2026 day 143 | 87.2 | 3 | 12 / 15 | 0.38 | 1.343 0.102 0.032 0.025 0.013 0.015 |
| 2026 day 144 | 87.6 | 3 | 12 / 14 | 0.37 | 1.103 0.049 0.014 0.012 0.011 0.042 |
| 2026 day 145 | 86.5 | 4 | 12 / 16 | 0.41 | 1.098 0.193 0.032 0.039 0.047 0.029 |
| 2026 day 146 | 86.1 | 4 | 12 / 43 | 0.41 | 2.174 0.830 0.037 0.024 0.018 0.011 |
| 2026 day 147 | 87.0 | 3 | 12 / 16 | 0.46 | 1.237 0.450 0.046 0.042 0.022 0.038 |

The no-cap networks have the same held share and marks to 0.1 point, and the same built-in user to 2 mm.

### Users, the 85 starts (03:00:00 for 3 h, 10 degree mask), GPS-only beside the poster's GPS + Galileo set

| Day | set | 3D median min 60 to 180 (cm), GPS-only / GPS + Galileo | min to 10 cm (reached) | min to 5 cm (reached) | fixed share, after 60 min (%) | holds: held / flagged |
|---|---|---|---|---|---|---|
| 143 | fixing | 2.59 / 1.71 | 45.0 (17) / 17.0 (17) | 59.0 (15) / 30.5 (17) | 39.2, 58.8 / 64.4, 96.7 | 10,480 / 0 |
| 144 | fixing | 2.40 / 1.73 | 33.8 (16) / 15.5 (17) | 52.0 (13) / 24.5 (17) | 44.2, 65.8 / 66.1, 98.3 | 12,544 / 0 (poster: 44) |
| 145 | fixing | 2.94 / 1.92 | 47.5 (17) / 18.5 (17) | 62.0 (11) / 42.0 (17) | 34.7, 50.8 / 67.5, 100.0 | 11,364 / 0 |
| 146 | fixing | 4.17 / 2.27 | 46.2 (16) / 18.5 (17) | 83.0 (12) / 46.5 (14) | 22.2, 33.3 / 42.8, 63.8 | 7,058 / 29 |
| 147 | fixing | 3.35 / 1.82 | 39.5 (16) / 14.0 (17) | 60.0 (13) / 34.2 (16) | 43.1, 64.6 / 64.4, 92.9 | 11,574 / 0 |
| pooled | fixing | 3.31 / 1.86 | 41.5 (82 of 85) / 17.5 (85) | 61.0 (64 of 85) / 36.5 (81) | 39.2, 58.8 / 64.4, 94.2 | 53,020 / 29 (poster: 72,077 / 44) |
| pooled | never fixing | 3.44 / 2.22 | 41.5 (82) / 17.5 (85) | 59.5 (64) / 38.2 (80) | | |
| pooled | standard PPP | 3.82 / 2.15 | 42.5 (83) / 17.0 (85) | 79.2 (66) / 41.5 (77) | | |

The per-day never-fixing and PPP rows are in `_tools/out/e26_tables.md`. Paired by start after the first hour: fixing smaller than PPP in 61 of 85 (median 0.55 cm), fixing smaller than never fixing in 50 of 85 (13 larger, 22 equal; median 0.07 cm), never fixing smaller than PPP in 52 of 85.

**The hold check's 29 flags** are all on day 146 at POHN00FSM: G20 − G06, narrow lane −1, 28 epochs; G07 − G19, +1, 1 epoch. My first reading of the undifferenced states (selected by the hold's variance) found one held satellite per epoch and cannot decide between a wrong hold and the never-fixing user wandering. They are counted as **flagged, not judged**, as the poster's 44 flags of day 144 were until the managing session's ruling on them.

**Simulator starts** at SZZ000SIM, the fixture's only receiver outside the network, from 03:00:00 (tow 270000) for 3 h on `_rap_gps0_s_6`: fixing 6.38 cm (min 60 to 180), 70.0 min to 10 cm, 78.5 min to 5 cm; never fixing 6.57 cm, 70.0 and 164.0 min. No standard PPP on the simulator.

### Step 13, the cap on E26 (`network.ring_fix.max_decisions_per_epoch` 0)

- **GPS integers free of the frame against the baseline:** 0 different on every day (compared link-epochs: 195,641; 198,218; 193,635; 184,760; 193,648; self-test PASS on each, `_tools/out/frames_e26c0_<doy>.txt`). The simulator's no-cap run of step 8b: 0 different, 0 wrong.
- **Held share, hours 3 to 6:** equal to 0.1 point. Held link-epochs over 6 h: +3, +6, +13, +259 and +12.
- **Largest count in one epoch:** 15, 14, 16, 43 and 16 (baseline 12).
- **The 85 fixing starts on the no-cap products against the baseline's, paired:** 3D median of minutes 60 to 180 identical in 81 and within 0.01 cm in all 85; minutes to 10 and 5 cm equal in every start reaching them (82 and 64); fixed share equal in 82, up in 3; hold check 53,023 held, the same 29 flags.

Across the simulator, the three 2024 days of step 9 and the five E26 days, the cap of 12 decides nothing differently. Removing it moves no integer and no user.

## 2026-12-01: continued in card GOR2

This card is near the 60 KB bar. From step 14 on (no cap armed in the GPS-only lineage, the 2026 day files, day 146's first hours, the unheld share) the results are in [GOR2_gps_only_reference_continued_2026-12-01.md](GOR2_gps_only_reference_continued_2026-12-01.md), with the updated proposed `CLAUDE.md` paragraph.
