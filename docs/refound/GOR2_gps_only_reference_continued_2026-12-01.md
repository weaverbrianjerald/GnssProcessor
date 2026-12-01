# GOR2: the GPS-only reference lineage, continued (no cap armed, the 2026 day files, the early hours and the unheld share)

**STATUS**

- **id:** GOR2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR ([GOR_gps_only_reference_2026-11-30.md](GOR_gps_only_reference_2026-11-30.md), near the 60 KB bar), from its step 14 (2026-12-01). The managing session's decision in the author's absence: `network.ring_fix.max_decisions_per_epoch` 0 (no cap) in the GPS-only lineage only, through the manifest and the ledger. The 2026 days 143 to 147 become generated files `golden_field_gps_n<doy>_refound`, each equal to its E26 no-cap arm apart from run paths and threads, so the no-cap E26 runs are the armed lineage's baseline and nothing was rerun. Day 146's slow first two hours are a burst of geometry-free jumps at five high-latitude stations in its first 30 minutes. The unheld share of hours 3 to 6 (13 %) is mostly the window and persistence after new arcs and slip re-levels. Step 17 (2026-12-01): the run-start posture table reads no cap as armed in the GPS-only lineage (one loader line; products unchanged). Step 18: the only satellites the five networks leave out while stations track them are Earth-shadow passages (the deliberate eclipse exclusion, card OWD), about 150 satellite-minutes a day; nothing is withheld after admission.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `network.ring_fix.max_decisions_per_epoch` 0 pinned in `golden_field_gps_refound` and `golden_sim_gps_refound`; ledger row amended (armed when 12, or 0 with GPS alone); five new manifest entries `golden_field_gps_n143_refound` to `golden_field_gps_n147_refound`. The GPS + Galileo reference files and every other lineage unchanged (cap 12).
- **code:** branch `ref/gps-only-lineage-2026-11-30`, worktree `D:/GnssProcessorSupport/worktrees/gps_ref`; no source change.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_e26c0_n<doy>`, `_rap_agu3_re26c0l{x,f}_<doy>_<site>`, `_rap_gps0cap0_s_6`, `_rap_e26c0ul_s_{x,f}`); tools and readings in `_tools/`, `_tools/out/`.
- **source:** the managing session's order of 2026-12-01 01:00 (steps 14 to 16), on the author's words on the cap ("remove any ad-hoc decisions, like the 12 max new integers per epoch") and his ruling of 2026-11-30 (2026 data only, one evaluation standard).

**Outcome.** The GPS-only lineage now runs without the per-epoch decision cap. On every bed tested, removing the cap changed no integer and no user start. Each 2026 day has a generated file equal to its E26 no-cap arm apart from run paths and threads, so the E26 no-cap runs are the armed baseline. Day 146's slow start comes from 390 slip flags in its first 30 minutes, concentrated at five high-latitude stations, which reopen windows and delay holds until hour 2. In hours 3 to 6, 13 % of GPS link-epochs are unheld: 7.1 points in the event window (three quarters after arc births, one quarter after slip re-levels) and 3.2 points in the persistence count.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Step 14: no cap armed in the GPS-only lineage (2026-12-01)

**Decision.** The managing session, in the author's absence, by his words on the cap and by the arm rule. The GPS + Galileo reference files and every other lineage stay at 12.

**Ledger** (`docs/CONFIG_promotion_ledger.json`, row `network.ring_fix.max_decisions_per_epoch`, rendered with `scripts/ledger_render.py`):
- `armed_when` becomes `val(...) == 12 or (gps_only and val(...) == 0)`, so the GPS-only files arm no cap through the ledger itself.
- The `golden` column reads "12 (GPS-only lineage: 0)".
- The note in three parts:
  - **Date:** 2026-12-01.
  - **Verified by:** card GOR steps 8b, 9 and 13 (the simulator 0 wrong against truth; GPS integers free of the frame 0 different against the cap of 12 on 2024 days 129, 130, 132 and 2026 days 143 to 147; the 85 E26 starts paired equal within 0.01 cm) and the managing session's re-check of steps 11 to 13 (basic).
  - **To do:** the decisions of one epoch are not re-conditioned on each other (`ringFixDecideStep` holds every passing link from one solve), so sequential conditioning is the principled replacement of the cap, needed before the cap is lifted on a dense network or on GPS + Galileo.

**Manifest** (`config/golden/golden_manifest.json`):
- the pin `network.ring_fix.max_decisions_per_epoch` 0 in `golden_field_gps_refound` and `golden_sim_gps_refound`;
- five new entries `golden_field_gps_n143_refound` to `golden_field_gps_n147_refound`. Each has base `config/golden/golden_field_gps_refound.json`, pins the six day keys of E26 (`data_download.year`, `data_download.doy`, `files.observation_path`, `network.stations`, `network.closed_loop.station.rinex_path`, `network.closed_loop.station.position_ecef`) with the values of `runs_gps/_tools/e26/base_gps_n<doy>.json`, and takes the exceptions of its base.

From now on a field arm of this line is a copy of its day's generated file. The E26 folder stays as written, as the record of the first baseline.

**Checks.**
- `make_golden_config.py --verify`: PASS on all twelve lineages (each day file 91 recommended knobs armed in regime, 2 unarmed, both documented).
- Every generated file of the other lineages is byte-identical to before (sha256).
- `golden_field_gps_refound` and `golden_sim_gps_refound` differ from their previous versions in `network.ring_fix.max_decisions_per_epoch` only (12 to 0), besides the provenance comment.

**Each generated day file against its no-cap E26 arm, key by key** (`runs_gps/_tools/out/dayfile_vs_e26c0.txt`). On each of the five days the only differences are `network.product_output_path` (the run path) and the two thread keys, `processing.eigen_threads` and `network.parallel_max_threads`: 20 in the file, 4 in the arm, set at arm time by `rapid_arm.py make` as for every arm of the program. Every other key, the cap included, is equal. So the `_rap_e26c0_n<doy>` networks and the `_rap_agu3_re26c0l{x,f}_<doy>_<site>` starts are the baseline of the armed lineage, and nothing is rerun.
- The armed simulator's baseline is `_rap_gps0cap0_s_6` (card GOR step 8b: 216,000 held link-epochs right, 0 wrong, 0 wrong decisions).
- Its two SZZ000SIM starts were made and run tonight (`_rap_e26c0ul_s_{x,f}`): fixing 6.38 cm over minutes 60 to 180, 70.0 min to 10 cm, 78.5 min to 5 cm; never fixing 6.57 cm, 70.0 and 164.0 min. These figures equal those on the cap-12 products; the traces differ beyond them.

**Baseline of the armed lineage (E26, no cap; figures of card GOR steps 12 and 13).**
- **Networks:** exit 0, 720 of 720 on all five days; GPS held share in hours 3 to 6 of 87.2, 87.6, 86.5, 86.1 and 87.0 %.
- **The 85 starts:** fixing 3.32 cm over minutes 60 to 180, 41.5 min to 10 cm (82 of 85 reached), 61.0 min to 5 cm (64 of 85), 39.2 % of epochs fixed (58.8 % after the first hour); never fixing 3.44 cm; GPS-only standard PPP 3.82 cm.
- **Hold check:** 53,023 held, 29 flagged at POHN00FSM on day 146, not judged.

**Not done (a code change, not ordered).** The loader's own posture table (`src/core/config/GnssConfigNetworkPosture.cpp`, row `max_decisions_per_epoch == 12`) still lists the key as off its recommended value in the run-start "Network POSTURE" block of a GPS-only run. That is a log line; making it read the same rule as the ledger is a one-line loader change for a later build.

## 2. Step 15: the first two hours of day 146 (2026-12-01, from the runs on disk)

Readings: `runs_gps/_tools/d146_early.py`, `out/d146_early.txt`, `out/d146_slips.txt`; the armed baseline networks `_rap_e26c0_n143` to `n147`.

**Not stations, satellites or the datum.** Day 146 has the same stations (54 to 55) and GPS satellites (32) in the ring fix's rows as days 143 to 145 in every half hour of hours 1 and 2. The GPS tree has the same root (BOR100POL) and the same number of first sightings (88 against 87).

**An event: a burst of slip flags at high latitude in the first half hour.**

| Day | GPS gf_jump + slip_latch events in minutes 0-30, 30-60, 60-90, 90-120 | stations with most, hours 1 to 2 |
|---|---|---|
| 145 | 74, 32, 66, 27 | SYOG00ATA 45, CAS100ATA 40, SCTB00ATA 40, REYK00ISL 31 |
| 146 | **390**, 52, 41, 29 (190 in the first 10 minutes, 107 and 93 in the next two) | **REYK00ISL 122, SYOG00ATA 107, CHUR00CAN 91, CAS100ATA 77, SCTB00ATA 47** |
| 147 | 128, 18, 26, 23 | CAS100ATA 53, NYA200NOR 42, SCTB00ATA 33 |

Every re-level reopens the 600 s window on its links and disturbs the shared float. In minutes 30 to 60 of day 146:
- window refusals are 5,431, against 1,557 to 2,382 on the other days;
- fraction refusals are 5,860, against 2,111 to 3,373;
- 178 links are decided, against 248 to 283;
- the GPS tree re-hosts 99 times in hours 1 and 2, against 74 to 78 on the other days.

The held share is 1.5, 23.5, 74.1 and 84.9 % by half hour, against 2.1 to 5.3, 45.5 to 53.6, 83.4 to 87.5 and 87.4 to 88.5 % on the other days. The built-in user at WTZZ00DEU is 1.65, **2.44**, 1.39 and 0.23 m by half hour, against at most 1.39, 0.67, 0.65 and 0.20 m elsewhere.

**Cause: shown** as an event, a burst of geometry-free jumps at the high-latitude stations (Iceland, Hudson Bay and three Antarctic stations) at 00:00 to 00:30 UT on 26 May 2026. The flags come from the geometry-free (ionospheric) combination, so a high-latitude ionospheric disturbance is the **likely** physical source; no space-weather index was consulted. No key isolates it, so no run was made. From hour 3 on, day 146 holds 86.1 %, in line with the other days.

## 3. Step 16: the unheld share in hours 3 to 6 (2026-12-01, from the runs on disk)

Reading: `runs_gps/_tools/unheld.py`, `out/unheld.txt`; GPS L1C/L2W link-epochs of the armed baseline networks, hours 3 to 6.

Each unheld link-epoch is charged to the first test that refuses it (the ring fix tests in a fixed order). Window refusals are attributed to what opened the window, first match:
1. an arc birth in `network_amb_state.csv` within 600 s;
2. a slip re-level drop (`drop:relevel*`);
3. another drop or erase (gap);
4. a tree link within 600 s (`network_chain_edges.csv`);
5. a release (held earlier within 600 s);
6. a chord gap above 45 s;
7. otherwise "other".

| Day | held | window (arc birth / slip re-level / other) | persistence | fraction | odds | decided this epoch | wide lane |
|---|---|---|---|---|---|---|---|
| 143 | 87.1 % | 7.2 % (75 / 24 / 1 %) | 3.3 % | 1.2 % | 0.9 % | 0.3 % | 0.1 % |
| 144 | 87.6 % | 6.7 % (75 / 24 / 0 %) | 3.1 % | 1.5 % | 0.8 % | 0.3 % | 0.1 % |
| 145 | 86.5 % | 7.2 % (73 / 26 / 1 %) | 3.2 % | 2.0 % | 0.7 % | 0.3 % | 0.1 % |
| 146 | 86.1 % | 6.8 % (76 / 24 / 0 %) | 3.1 % | 2.9 % | 0.8 % | 0.3 % | 0.0 % |
| 147 | 86.9 % | 7.6 % (67 / 32 / 1 %) | 3.1 % | 1.3 % | 0.7 % | 0.3 % | 0.0 % |
| pooled (871,658) | 86.8 % | 7.08 % (5.19 points arc birth, 1.86 slip re-level, 0.04 other) | 3.16 % | 1.77 % | 0.80 % | 0.29 % | 0.05 % |

After births and re-levels, nothing else opens a window: tree links 0, releases 0, chord gaps 45 link-epochs (pooled), other 7. A window that a birth or re-level has also opened is charged to them first.

Ranking of what later layers can gain:
1. **The time a new arc waits:** the 600 s window after its birth plus 10 epochs of persistence, about 15 minutes per new arc: 5.2 points of window, plus the share of the 3.2 points of persistence that follows them (not separated here).
2. **Slip re-levels** (1.9 points of window plus their persistence). Day 147 has the most.
3. **The fraction bound** (1.8 points; 2.9 on day 146).
4. **The odds** (0.8 point).

The wide lane and the cap count for nothing measurable. The window and persistence lengths are fixed constants (card GOR step 8a, card THI row 7). A variable network rate or a shorter window tied to the float's own convergence would act on the largest share; a slip repair rather than a re-level would act on the second.

## 4. Proposed paragraph for `CLAUDE.md` (not applied; replaces the one proposed in card GOR)

> **GPS-only lineage (cards GOR, GOR2; the author's depth-first roadmap, step 1).** `config/golden/golden_{field,sim}_gps_refound.json` are the reference files' generated output with `processing.active_systems` = [GPS] for the network and the built-in user and, since 2026-12-01, `network.ring_fix.max_decisions_per_epoch` 0 (no cap; the GPS + Galileo files keep 12). Every other key is unchanged (signals L1C/L2W, ring-fix pair G:L1C/L2W, 30 s); the Galileo entries left in the files are inert. The 2026 field days are generated files `golden_field_gps_n<doy>_refound.json` (days 143 to 147: the poster's 55 stations, the 17 test receivers held out, built-in user WTZZ00DEU). A field arm of this line is a copy of its day's file; a simulator arm, of the simulator file. **Evaluation standard E26** (the owner's ruling of 2026-11-30: 2026 data only, the network converged before the user is validated; `D:/GnssProcessorSupport/runs_gps/_tools/e26/README.md` and addendum 1): networks 6 h on the simulator and days 143 to 147, 4 threads, figures from hours 3 to 6, simulator truth over the whole run; the 17 receivers start cold at 03:00:00 for 3 h on the same run's products, 10 degree mask, fixing and never fixing, with GPS-only standard PPP as the outside reference. Baseline (exe `gnss_processor_int1123k.exe`; the branch tip `gnss_processor_gps1130.exe`, sha256[:16] 13b84b18074a10ef, reproduces it on the 2 h simulator arm): networks `runs_gps/_rap_e26c0_n<doy>` and `_rap_gps0cap0_s_6`, every epoch emitted, simulator 216,000 held link-epochs right and 0 wrong; GPS held share in hours 3 to 6 86.1 to 87.6 %. The 85 starts `_rap_agu3_re26c0l{x,f}_<doy>_<site>`: fixing 3.32 cm over minutes 60 to 180, 41.5 min to 10 cm, 61.0 min to 5 cm (64 of 85), 39 % of epochs fixed; never fixing 3.44 cm; GPS-only PPP 3.82 cm (the poster's GPS + Galileo set: 1.86 cm, 17.5 min, 36.5 min, 64 %). Hold check: 53,023 held, 29 epochs flagged at POHN00FSM on day 146 (not judged). About 0.4 s per epoch. The 2024 days are not used on this line (geomagnetic storm).

## 5. Step 17: the run-start posture table reads the cap as the ledger does (2026-12-01)

**The change** (one line, `src/core/config/GnssConfigNetworkPosture.cpp`, the row `network.ring_fix.max_decisions_per_epoch`): the armed test becomes `max_decisions_per_epoch == 12 || (gps_only && max_decisions_per_epoch == 0)`, the ledger's armed condition. `gps_only` is the regime flag the table already computes (one active system, GPS). The row is a log row of the run-start "Network POSTURE" block and enters no estimation.

**Builds** (worktree, `scripts\wt_build.ps1`, under the queue):
- Debug `gnss_tests` (with `gnss_core`): exit 0, 778 s from a clean tree.
- Release `gnss_processor`: exit 0. Copy `gates\exe\x64-Release\gnss_processor_gps1201.exe`, sha256[:16] ecb9be576656119b.

**Unit cases** (`gnss_tests --gtest_filter=*Config*:*RingFix*:*Posture*`): 541 cases in 158 suites; 515 passed, 26 skipped (the worktree has no fixture data, as recorded for worktrees), 0 failed. No unit case reads the private posture table.

**Smoke, 10 epochs** on a copy of `golden_field_gps_n145_refound.json` (`runs_gps/_rap_smk1201_new` on gps1201 against `_rap_smk1201_old` on gps1130, the branch engine before the change): both exit 0 with 10 of 10 epochs. `scripts/nom_td_gate.py --whole --mask-time` (`_tools/out/gate_smk1201.txt`) finds:
- products.txt identical (2,266 lines);
- every trace CSV, the run manifest and the main_log set identical;
- stdout one line shorter: the line "POSTURE OFF [SCOPED] network.ring_fix.max_decisions_per_epoch" is gone and the count line reads "SCOPED tier 68/70 armed" in place of 67/70. A sorted comparison shows every other stdout difference is a wall-clock timing.

So the change is a log line only. Later GPS-only arms that want the cap to read armed run on gps1201. Their products equal those of gps1130 and `int1123k`, which the identity of card GOR R2 tied together.

## 6. Step 18: the satellites the network leaves out of its products (2026-12-01, from the runs on disk)

Reading: `runs_gps/_tools/absent_census.py`, `out/absent_census.txt`; the armed baseline networks `_rap_e26c0_n143` to `n147`. A span counts when a GPS satellite has no clock record (C) in the products at consecutive epochs while stations track it:
- **withheld:** at least 3 stations have admitted rows for it in `network_slip_raw.csv` during the span, so the producer leaves it out after admission;
- **eclipse:** no station has a row in the span while at least 3 do within 5 minutes on either side, and the satellite is inside Earth's cylindrical shadow at mid-span. The shadow test uses the day's CODE SP3 orbit and a low-precision Sun, so its edges are good to about a minute.

Marks (the R line) are counted separately.

**(a) G10 and G27, the user session's finding.** Both are dropped at the geometry stage by the eclipse rule. `src/core/model/ModelGeometry.cpp` drops a satellite in Earth's umbral shadow when `processing.exclude_eclipsing_satellites` is on, logging only at debug level. With no row from any station, no clock, code bias or phase bias is published, and the heartbeat reads "ok" with nothing withheld.

| Day | G10 absent (UT, min) | G27 absent (UT, min) |
|---|---|---|
| 143 | 03:14:00 to 03:50:00, 36.5 | 04:39:30 to 05:18:00, 39.0 |
| 144 | 03:13:00 to 03:46:00, 33.5 | 04:35:00 to 05:16:30, 42.0 |
| 145 | 03:12:00 to 03:42:00, 30.5 | 04:30:30 to 05:15:00, 45.0 |
| 146 | 03:11:30 to 03:37:30, 26.5 | 04:26:30 to 05:13:00, 47.0 |
| 147 | 03:11:30 to 03:32:30, 21.5 | 04:22:30 to 05:11:00, 49.0 |

Each span sits inside Earth's shadow at mid-span: G10 at 03:27 UT on day 145 is 5,248 km from the Earth–Sun axis on the night side, and outside the shadow at 03:00 and 04:00. G10's spans shorten and G27's lengthen day by day, as an eclipse season's shadow passages do. The receivers track through every span. The RINEX files of the three network stations that track the satellite before the span (PALM00ATA, LMMF00MTQ, POVE00BRA for G10; GAMB00PYF, PALM00ATA, LMMF00MTQ for G27) and SCRZ00BOL's own file hold L1C and L2W at every epoch of every span (for example 61 of 61 and 90 of 90 epochs on day 145).

**(b) The census, every span in the 6 h.**

| Day | eclipse spans (satellite: minutes) | satellite-minutes eclipse | withheld | marked (tracked by ≥ 3) |
|---|---|---|---|---|
| 143 | G05 1.0 (the first epoch), G08 27.0, G10 36.5, G23 30.5, G27 39.0 | 134.0 | 0 | 2.0 |
| 144 | G08 31.5, G10 33.5, G23 27.0, G27 42.0, G29 20.5 | 154.5 | 0 | 2.0 |
| 145 | G08 35.5, G10 30.5, G23 22.0, G27 45.0, G29 27.0 | 160.0 | 0 | 2.5 |
| 146 | G08 39.0, G10 26.5, G23 16.0, G27 47.0, G29 32.5 | 161.0 | 0 | 2.5 |
| 147 | G08 43.0, G10 21.5, G27 49.0, G29 36.5 | 150.0 | 0 | 2.0 |
| pooled | | **759.5** | **0** | 11.0 |

On these five days no GPS satellite tracked by at least 3 network stations is ever left out after admission: no coverage gap, withhold or QC exclusion removes a satellite from the products. Interrupted-satellite marks total 11 satellite-minutes. The only absences are Earth-shadow passages, about 150 satellite-minutes a day in the 6 h window: five satellites for 20 to 49 minutes each. G08's span runs to the end of the window.

**(c) Deliberate or a gap.** The eclipse exclusion is **deliberate**: ledger row `processing.exclude_eclipsing_satellites`, verdict ARMED, card OWD (`docs/record/refound/OWD_owed_defects_2026-09-22.md`). The row says "Drops satellites in Earth's umbra at the geometry (nominal yaw only)", and the code comment gives the reason: "Yaw attitude during eclipse and post-shadow recovery is block-specific and not modelled here; without yaw input the antenna PCO/PCV and phase wind-up are unreliable". The noon turn is modelled for GPS IIF and IIR (card NTA, armed in the field files); the shadow crossing and the midnight turn are not. The **gap** is that missing model: an eclipse yaw law per GPS block (shadow crossing, post-shadow recovery) for the PCO and the wind-up. With it, about 150 satellite-minutes a day of tracked observations would return to the products and to every user, including near-zenith satellites such as G10 and G27 over SCRZ.

**Ranking for a next network layer** (from this census and step 16):
1. The arc wait (window and persistence after births, about 8 points of held share).
2. Slip re-levels (about 2 points).
3. The fraction bound (about 2 points).
4. The eclipse yaw model (about 150 satellite-minutes a day absent from the products, about 1.3 % of the GPS satellite-minutes of the 6 h window at 31 satellites, but always at full tracking and including near-zenith satellites).

Coverage, withholds and marks offer nothing measurable on these days.
