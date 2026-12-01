# GOR: the GPS-only L1/L2 reference lineage and its baseline

**STATUS**

- **id:** GOR
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-30 as step 1 of the author's depth-first roadmap of that day. A new generated lineage beside the GPS + Galileo reference files: `config/golden/golden_field_gps_refound.json` and `golden_sim_gps_refound.json`, each the reference file's generated output with `processing.active_systems` = [GPS] for the network and the built-in user, every other key unchanged (signals L1C and L2W, the ring-fix pair G:L1C/L2W, the station lists, 30 s). Its baseline: 6 h networks on the simulator, 2024 days 129, 130, 132 and 2026 day 145 on the GPS + Galileo baseline's engine, the 16-site census, the day-145 starts and GPS-only standard PPP, each read beside the GPS + Galileo baseline. Bars A, B, C and the readings are fixed in section 4 before any run. No result yet.
- **dates in the text:** 2026-11-30
- **knobs / posture:** no new key. Manifest entries `golden_field_gps_refound` and `golden_sim_gps_refound` (pin `processing.active_systems` = [GPS]; exceptions those of the base plus `processing.active_systems`, the author's ruling). The GPS + Galileo reference files, the frozen lineages and the BeiDou lineage unchanged.
- **code:** branch `ref/gps-only-lineage-2026-11-30` from `main` `98a05f7`, worktree `D:/GnssProcessorSupport/worktrees/gps_ref`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gps0_*` (networks), `_rap_gps0_<doy>_<site>` (census), `_rap_agu3_rgps0{x,f}_145_<site>` and `_rap_agu3_pppGps0_145_<site>` (day-145 starts).
- **source:** the author's roadmap of 2026-11-30 and his "Yes, start step 1", relayed by the managing session (`local_b007c645`).

**Outcome.** Pre-registered. The lineage is generated and verified (bar A, section 3); runs and readings follow under dated headings.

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
