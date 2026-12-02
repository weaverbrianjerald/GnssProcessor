# GOR2: the GPS-only reference lineage, continued (no cap armed, the 2026 day files, the early hours and the unheld share)

**STATUS**

- **id:** GOR2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR ([GOR_gps_only_reference_2026-11-30.md](GOR_gps_only_reference_2026-11-30.md), near the 60 KB bar), from its step 14 (2026-12-01). The managing session's decision in the author's absence: `network.ring_fix.max_decisions_per_epoch` 0 (no cap) in the GPS-only lineage only, through the manifest and the ledger. The 2026 days 143 to 147 become generated files `golden_field_gps_n<doy>_refound`, each equal to its E26 no-cap arm apart from run paths and threads, so the no-cap E26 runs are the armed lineage's baseline and nothing was rerun. Day 146's slow first two hours are a burst of geometry-free jumps at five high-latitude stations in its first 30 minutes. The unheld share of hours 3 to 6 (13 %) is mostly the window and persistence after new arcs and slip re-levels. Step 17 (2026-12-01): the run-start posture table reads no cap as armed in the GPS-only lineage (one loader line; products unchanged). Step 18: the only satellites the five networks leave out while stations track them are Earth-shadow passages (the deliberate eclipse exclusion, card OWD), about 150 satellite-minutes a day; nothing is withheld after admission. Step 19: the eclipse exclusion off (one knob, not armed): the simulator 0 wrong; integers of non-shadow satellites equal; built-in user and held share within bounds on all days; SCRZ settled 23 to 43 cm to 4 to 9 cm; per block: IIR-M and IIIA not needed on the network (users untested), IIF undecided (a millimetre-level IIF-only signature in the shadow; three network bars and the hold check fail by the letter on unchanged integers). Since 2026-12-01 (later): the base row with the clock-datum station's slip detectors armed (`network.cycle_slip.unpinned_station_detectors`, card PSF) is the lineage's reference: simulator 0 wrong, the ladder 0 wrong with 9 of 9 flagged at their epoch, held share, contradicted minutes and the 85 starts as the A3 sum row (3.27 cm, 41.5 min).
- **dates in the text:** 2026-12-01
- **knobs / posture:** `network.ring_fix.max_decisions_per_epoch` 0 pinned in `golden_field_gps_refound` and `golden_sim_gps_refound`; ledger row amended (armed when 12, or 0 with GPS alone); five new manifest entries `golden_field_gps_n143_refound` to `golden_field_gps_n147_refound`. The GPS + Galileo reference files and every other lineage unchanged (cap 12). Since 2026-12-01 also `network.cycle_slip.unpinned_station_detectors` (ledger RECOMMEND_ON, GPS-only lineage), section "the GPS-only base row". Since 2026-12-01 also `files.enable_product_parse_cache` (ledger RECOMMEND_SCOPED, identical output), section "the parsed-product disk cache". Since 2026-12-01 the SP3 and clock reader fixes of card EPC (no key), section "the SP3 and clock reader fixes". Since 2026-12-01 (night) also `network.closed_loop.mark_keep_unstepped` (card SMK, ledger RECOMMEND_ON), section "card SMK's key adopted". Since 2026-12-01 (night) also `estimation.ambiguity_resolution.no_ratio_upper_bound` (card DFG gate 1, ledger ARMED), section "card DFG gate 1 adopted".
- **code:** branch `ref/gps-only-lineage-2026-11-30`, worktree `D:/GnssProcessorSupport/worktrees/gps_ref`; no source change.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_e26c0_n<doy>`, `_rap_agu3_re26c0l{x,f}_<doy>_<site>`, `_rap_gps0cap0_s_6`, `_rap_e26c0ul_s_{x,f}`; step 19: `_rap_ecl0_{s,n<doy>}`, `_rap_eclc_{s,n<doy>}`, `_rap_ecl0ul_s_{x,f}`, `_rap_eclcul_s_{x,f}`, `_rap_agu3_recl0l{x,f}_<doy>_<site>`); tools and readings in `_tools/`, `_tools/out/`. Base row: `_rap_usd_{s,n143..n147}_6`, `_rap_usd_lad_s_6`, `_rap_usdul_s_x`, `_rap_agu3_rusdx_<doy>_<site>`; tools `runs_gps/_tools_gsr/`.
- **source:** the managing session's order of 2026-12-01 01:00 (steps 14 to 16), on the author's words on the cap ("remove any ad-hoc decisions, like the 12 max new integers per epoch") and his ruling of 2026-11-30 (2026 data only, one evaluation standard).

**Outcome.** The GPS-only lineage runs without the per-epoch decision cap, which changed no integer and no user start; each 2026 day has a generated file whose E26 no-cap runs are the armed baseline. Day 146's slow start is a burst of slip flags at five high-latitude stations. In hours 3 to 6, 13 % of link-epochs are unheld, mostly in the window and persistence after arc births and re-levels. The only satellites left out are Earth-shadow passages. With that exclusion off, integers stay held through the shadow and SCRZ settles at 4 to 9 cm instead of 23 to 43 cm; only IIF satellites show a millimetre-level signature there.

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

## 7. Step 19: what the eclipse exclusion costs, per satellite block (registered 2026-12-01, before the runs)

**Order.** The managing session, 2026-12-01 03:35. One knob: `processing.exclude_eclipsing_satellites` false. Nothing is built. The lineage is not changed; the managing session decides any arming.

**Hypothesis under test (not assumed).** A yaw error in the shadow is common to all stations in its wind-up part (the satellite clock and phase bias take it, and the user applies the same nominal yaw), so what separates the blocks is the horizontal antenna offset, which projects differently per station. A block with a near-zero horizontal offset may not need the exclusion.

**The six shadow satellites and their antenna offsets** (`data/static/atx/igs20.atx`, the entry valid in 2026; satellite body frame x, y, z in mm; horizontal = the x, y part):

| PRN | SVN | Block | L1 offset x, y, z | L2 offset x, y, z | horizontal |
|---|---|---|---|---|---|
| G05 | G050 | IIR-M | -3.3, -0.3, 742.6 | the same | 3 mm |
| G29 | G057 | IIR-M | 10.9, -4.5, 722.8 | the same | 12 mm |
| G23 | G076 | IIIA | -66.5, 19.1, 1183.8 | -64.9, 17.1, 707.3 | 69 mm (L1), 67 mm (L2) |
| G08 | G072 | IIF | 394.0, 0.0, 1427.7 | the same | 394 mm |
| G10 | G073 | IIF | 394.0, 0.0, 1429.5 | the same | 394 mm |
| G27 | G066 | IIF | 394.0, 0.0, 1436.3 | the same | 394 mm |

**Arms** (engine `gnss_processor_gps1201.exe`, sha256[:16] ecb9be576656119b; 6 h, 4 threads, the run gate at priority 2; `RAPID_RUNS_ROOT` = `D:/GnssProcessorSupport/runs_gps`):
- `_rap_ecl0_s`: the simulator, a copy of the no-cap simulator run's file (`_rap_gps0cap0_s_6/arm.json`) with the exclusion off. The fixture's yaw is the model's, so this run bounds the gain from above.
- `_rap_ecl0_n143` to `_rap_ecl0_n147`: copies of the E26 no-cap networks' files (`_rap_e26c0_n<doy>/arm.json`) with the exclusion off.
- Same-engine controls `_rap_eclc_s` and `_rap_eclc_n<doy>`: the same files unchanged, run on gps1201. They must equal `_rap_gps0cap0_s_6` and `_rap_e26c0_n<doy>` (run on `int1123k`) in products; the bars are read against them.
- Simulator users `_rap_ecl0ul_s_{x,f}` (and `_rap_eclcul_s_{x,f}` on the control): the E26 simulator starts on the new products, with the user's own exclusion off (the same key, `processing.exclude_eclipsing_satellites`, read by the user's geometry stage).

**Bars, fixed now** (per day; hours from the run's first epoch):
- **e1:** integers free of the frames (`gates/adopt_2026-11-23/manager_check/manager_integer_frames2.py`, family G:L1C/L2W) on the links held in both runs: 0 DIFFERENT on the links of satellites that never cross the shadow, and the self-test PASS. The links of the six shadow satellites are listed apart.
- **e2:** contradicted minutes on the non-shadow satellites not above the control. Contradicted minutes: card HLA's rule (`hl_core.candidates`: |z| of the 30-minute post-fit narrow-lane mean above 5 for 20 consecutive epochs), counted from the epoch the rule fires to the end of the hold, 0.5 minute per epoch. Both runs use the control's null scale, so the shadow satellites' rows of the new run cannot widen the null.
- **e3:** built-in user 3D median, each of hours 3 to 6, not above the control by more than 5 mm.
- **e4:** held share of G:L1C/L2W, hours 3 to 6, not lower than the control by more than 0.2 point.
- **Simulator:** the ring-fix truth audit 0 wrong over the whole run.

**Readings, per shadow satellite**, with its block and horizontal offset:
- **r1:** post-fit phase residual (L1C and L2W, RMS over the stations' rows) inside the shadow, in the 30 minutes after exit, and outside (the rest of hours 1 to 6). The shadow spans are the control's absent spans (the model's own umbral test).
- **r2:** the satellite's clock and phase-bias series through the shadow: largest epoch-to-epoch step and drift in cycles, after removing a quadratic fitted outside the shadow and its 30-minute exit window; the same statistic over the satellite's outside epochs as the null.
- **r3:** holds on that satellite: kept through the shadow, released (count and time), and whether the integer after exit equals the one before entry, free of a common shift of the satellite and of each station's shift on its other links.
- **r4:** contradicted minutes on that satellite's links.

**Step 3, only on a day where e1 to e4 pass:** the 17 starts of that day on the new products, fixing and never fixing (the hold check needs the twin), tags `_rap_agu3_recl0l{x,f}_<doy>_<site>`: each the E26 start's file (`_rap_agu3_re26c0l{x,f}_<doy>_<site>`) with the replay path set to the new products and the user's exclusion off. Bars: pooled settled error (3D median of minutes 60 to 180) within +0.1 cm of the baseline starts; hold-check flags not above the baseline's. SCRZ and every start with a shadow satellite above 30 degrees are reported apart.

**End table:** per block (IIR-M, IIIA, IIF): exclusion needed, not needed, or undecided, with the reading it rests on.

### 7.1 Results (2026-12-01)

Readings: `runs_gps/_tools/step19.py` (bars and readings per bed, `out/step19_<bed>.txt`), `s19_e1b.py` (beside e1), `s19_links.py`, `s19_summary.py` (`out/step19_summary.txt`), `s19_netband.py` (`out/step19_netband.txt`), `s19_simusers.py`, `grade_ecl.py` (`out/ecl0l/`), `s19_usercmp.py`, `s19_starts.py` (`out/step19_starts.csv`). Arms: `make_ecl_arms.py`, `make_ecl_users.py`; drivers `driver_ecl.py`, `driver_eclu.py`.

**Runs.** All twelve networks exited 0 with 720 of 720 epochs (17 to 21 min each, run three pairs at a time); the 4 simulator starts and the 102 field starts exited 0. Each gps1201 control is byte-identical in `products.txt` to its `int1123k` run (`_rap_gps0cap0_s_6`, `_rap_e26c0_n143` to `n147`), so the E26 baseline holds on this engine. Turning the exclusion off adds no run time. The spans the exclusion removes, read as epochs published by the new run only, match step 18's census on every day. The control publishes no satellite epoch that the new run lacks.

**Simulator** (the 2024 fixture; shadow satellites G01 and G12 IIR-M, G16 and G20 IIR-A, G25 and G26 IIF, the ATX entries valid on 2024-05-08; spans 11.5 to 55 min):
- Truth audit: 224,782 held link-epochs right, 0 wrong, decisions 0 wrong (control: 216,000 right, 0 wrong).
- e1 PASS: 0 DIFFERENT on non-shadow satellites (2 not attributable at S48000SIM), self-test PASS.
- e2 PASS: 0 and 0 contradicted minutes.
- e3 PASS: the built-in user −41.8, −11.4, −105.6 and −15.6 mm in hours 3 to 6 (control 0.127, 0.042, 0.142, 0.041 m).
- e4 PASS: +1.46, +0.06, +0.31, +2.31 points.
- E26 simulator starts at SZZ000SIM, the user's exclusion off (3D median of minutes 60 to 180):
  - fixing: 6.38 → 2.14 cm; to 10 cm 70.0 → 67.5 min; to 5 cm 78.5 → 75.0 min.
  - never fixing: 6.57 → 3.40 cm; to 5 cm 164.0 → 111.5 min.
  - The control starts equal the E26 baseline starts.

**Field bars, days 143 to 147:**

| Day | e1 frames, non-shadow | e2 contradicted min, non-shadow (new / control) | e3 user, h3 to h6 (mm) | e4 held share, h3 to h6 (points) | held link-epochs added |
|---|---|---|---|---|---|
| 143 | **FAIL** by the letter: STHL00GBR G32, 55 epochs (see below) | **FAIL** 594.0 / 551.5 | −1.1 +2.2 +3.5 +0.8 | +0.65 +1.25 +0.25 +0.36 | 3,284 |
| 144 | PASS (0) | PASS 466.0 / 492.5 | −0.2 −0.2 +0.0 +0.2 | +0.75 +0.33 +0.04 +0.34 | 2,402 |
| 145 | PASS (0; 1 not attributable) | **FAIL** 424.0 / 421.0 | +0.3 +0.6 +0.1 +0.0 | +0.84 +0.40 −0.08 +0.37 | 2,518 |
| 146 | PASS (0) | PASS 1275.0 / 1275.0 | +0.3 +3.8 +1.8 +0.8 | +0.54 +0.38 +0.03 +0.50 | 2,479 |
| 147 | PASS (0; 3 not attributable) | PASS 751.0 / 877.5 | +0.3 +0.2 −0.1 −0.1 | +0.07 +0.26 −0.07 +0.82 | 2,196 |

Self-test PASS on every day. The three failures by the letter:
- **Day 143, e1.** STHL00GBR G32 holds (−85, −209) from 03:28 to 05:59 in both runs, so its raw integers are equal. STHL holds only two to four links. The control restarts every shadow satellite's arcs after the shadow (new integers per link), and the frame solve takes that as a (−1, −1) station shift at STHL, which leaves G32 with a remainder. Beside the bar (`s19_e1b.py`): the comparison run on both runs' rows without the shadow satellites gives 0 DIFFERENT and 0 not attributable, self-test PASS. The raw integers of non-shadow links differ only by station frames at KRGG00ATF and SCTB00ATA, and are equal link by link on days 144 to 147.
- **Day 143, e2.** +42.5 min, from two holds with the same integers in both runs:
  - LCK400IND G25 holds (254, 117) from 04:14 in both runs, with largest |z| 5.4 in both; the 20-epoch rule fires in the new run only (28.0 min).
  - CPVG00CPV G24's rule fires 14 minutes earlier in the new run (+14.5 min).
- **Day 145, e2.** +3.0 min: SVTL00RUS G25, the same hold, fires at 03:15 instead of 03:18.

No flagged hold of the new run carries an integer the control does not hold. The changes come from the post-fit means moving across the threshold once the shadow satellites enter the solve.

**Readings per shadow satellite** (field, the new run; null = the other GPS satellites over the same window; `out/step19_summary.txt`):
- **r1, network post-fit L1C phase** (`out/step19_netband.txt`; RMS in shadow / outside by elevation band, five days pooled):

  | Block | 15 to 30° | 30 to 50° | 50 to 90° |
  |---|---|---|---|
  | IIF | 1.74 / 1.58 mm | 0.98 / 0.77 mm | 0.57 / 0.46 mm |
  | IIIA | 1.43 / 1.48 mm | 0.98 / 0.97 mm | 0.57 / 0.76 mm |
  | IIR-M | 1.41 / 1.53 mm | 0.75 / 0.73 mm | 0.35 / 0.49 mm |

  Only IIF is higher in the shadow, in every band, by 0.1 to 0.2 mm (10 to 27 %). It returns to 1.34, 1.15 and 0.57 mm in the 30 minutes after exit. 6 to 10 stations see a shadow satellite, and the satellite clock takes the common part.
- **r2, clock and phase bias.** No epoch step beyond the null on any satellite (largest 0.007 to 0.026 L1 cycle) and no whole-cycle step.
  - G27 (IIF): the clock drifts in the shadow beyond every other satellite on four of five days: +0.083, +0.063, +0.101, +0.099 L1 cycle (16 to 19 mm) against null maxima 0.053 to 0.065; day 143 +0.026.
  - G08 (IIF): drifts 0.11 to 0.20 cycle, within the null's range.
  - G10 (IIF), G23 (IIIA), G29 (IIR-M): inside the null. G29's L1C phase bias exceeds the null on day 143 only (0.140 against 0.126).
  - The simulator's IIF satellites (G25, G26) show no drift (−0.011, −0.006). The field IIF drift is therefore not a property of the filter. It is a yaw error common to the stations, or the IIF clock's own response to the eclipse; the runs cannot tell the two apart.
- **r3, holds.** In the new run 3 to 7 links hold each shadow satellite at entry. Every one stays held through the shadow except links whose satellite leaves the station's view (the last row of the link, at the station's mask); the monitor releases none. Every link held again after exit carries the integer it held before entry, with 0 off a common shift on all 24 field spans. The control drops every hold at entry and restarts after exit.
- **r4, contradicted minutes on the shadow satellites' links:** 0 in both runs, except G23 on day 144 (KRGG00ATF, 132.5 min in both runs, a hold begun after the shadow) and G29 on day 147 (0 new, 32.5 control).

**Step 3, days 144, 146, 147 (the days passing e1 to e4)** (51 starts each set, `out/ecl0l/`; the key the user reads: `processing.exclude_eclipsing_satellites`, off in every new start):
- **Fixing, pooled settled (median of the 51 starts):** 3.52 → 3.45 cm, **PASS** (bar: within +0.1 cm). Mean 6.23 → 4.64 cm; better in 22 starts, worse in 19, equal in 10.
- **Time to accuracy:** to 10 cm, reached in 48 → 50 starts, median 39.5 → 40.0 min (6 sooner, 1 later); to 5 cm, reached in 38 → 39, median 66.0 → 60.0 min. Fixed share median 39.7 → 42.8 %.
- **Never fixing:** median 3.52 → 3.67 cm, mean 6.48 → 4.87 cm.
- **Hold check:** 33 flags against 29, **FAIL** by the letter:
  - Day 146, POHN00FSM: 28 flags against 29, the same pair.
  - Day 144, ASCG: 5 new epochs, G24 − G32, narrow lane −1, hour 5. Neither satellite is a shadow satellite; the start's settled error improves by 2.56 cm. Flagged, not judged, as card GOR's POHN flags.
- **SCRZ** sees the three IIF shadow satellites near the zenith: G08 56 to 69°, G10 67 to 85°, G27 66 to 88°. Settled error 22.64 → 8.59 cm (day 144), 37.28 → 5.21 cm (146), 42.53 → 4.26 cm (147); in the shadow windows 24.1 → 10.9, 36.4 → 5.5 and 40.5 → 4.9 cm. SCRZ is the only start with a shadow satellite above 30°.
- **The starts that see IIF shadow satellites low** (10 to 29°; settled change, cm):
  - ARHT: −0.02, 0.00, −0.06.
  - ASCG: −2.56, +0.70, +0.63.
  - STPM: 0.00, −0.28, 0.00.
- **Largest change at a start that sees no shadow satellite:** WUH2 day 146, +3.76 cm.
- **No E26 start sees an IIIA or IIR-M satellite in the shadow:** G23 and G29 cross the shadow before 03:00.

**Per block** (rests on the readings named; the key is one switch for every block today, so arming per block would need a per-block list in the geometry stage, a code change outside this step):

| Block (horizontal offset) | Exclusion | Reading it rests on |
|---|---|---|
| IIR-M (3 to 12 mm) | **not needed** on the network; users untested | r1 not higher in the shadow in any band; r2 within the null (one day on the L1C phase bias); r3 every hold kept and continuous; r4 0. No E26 start sees one in the shadow. |
| IIIA (67 to 69 mm) | **not needed** on the network; users untested | The same four readings clean on four days; one IIIA satellite (G23). No E26 start sees it in the shadow. |
| IIF (394 mm) | **undecided**; turning it off helped every graded quantity but two bars fail by the letter | For removing the exclusion: SCRZ 23 to 43 cm → 4 to 9 cm; integers kept and continuous; e3 and e4 within bounds on all days; pooled settled −0.07 cm. Against: an IIF-only signature (post-fit +0.1 to 0.2 mm in the shadow in every band; G27 clock drift of 16 to 19 mm beyond the null on four days) that no user start sees at the low elevations where the horizontal offset projects most (ARHT, ASCG, STPM: within ±0.7 cm except ASCG day 144, −2.6 cm). Failures by the letter: e1 day 143 (a frame artifact), e2 days 143 and 145 (+42.5 and +3.0 min, thresholds crossed on unchanged integers), 5 new hold-check flags at ASCG day 144 on two non-shadow satellites. |

The hypothesis holds in its sign: only the block with a large horizontal offset shows a residual signature in the shadow. At this network's density the signature stays at the millimetre level, and the geometry the satellite brings back counts for more at SCRZ. No arming follows from this step. The lineage is unchanged.

## 2026-12-01: the GPS-only base row with the clock-datum station's slip detectors (the reference of later cards)

**Order.** The managing session's order of 2026-12-01 (the author's rule of the day: one change at a time, one row after the changes that move the baseline). On `int/2026-12-01`: merge of `qc/gf-burst-2026-12-01` through 75d571f (`469b641`; card PSF's repair, card GFB's witness rule and card PSF's post-fit flag, every key off; not merged: b1bff5c, the held-link post-fit monitor). The merge had three mechanical conflicts (the generated configuration dump, regenerated; the ledger view, re-rendered; the card list), none in code. Arming `fe332a4`: `network.cycle_slip.unpinned_station_detectors` RECOMMEND_ON in the ledger, regime the eq34 chain, under the author's standing arm rule, with the date, verified by and to do, and the note on MBAR00UGA's flags; pins in the two GPS-only entries (the five day files follow); documented exception in the GPS + Galileo reference files; the frozen and BeiDou lineages run eq34 off. Regenerated: the seven GPS-only files change in the one key, every other generated file in its header only (`runs_gps/_tools_gsr/out/usd_lineage_check.txt`). `make_golden_config.py --verify`, `docs_record.py verify` and `config_posture_check.py --verify-loader` PASS. Release engine (`-Target gnss_processor`) `gnss_processor_int1201g.exe`, sha256 62155dff0cba55534c99ac4b8d1f11642c279c2da4f64ced89a33bb6b424236a.

**Identity before arming** (the merged engine with every new key off, the A3 files, against `gnss_processor_int1201f.exe`; 2 h, the simulator and 2026 day 145; `out/usdid_s.txt`, `out/usdid_n145.txt`): products, every trace, the run manifest, the main log and the real-time log identical on both beds; stdout differs in the posture lines only (the new ON row listed OFF, tally 26/27 against 26/26) and in wall-clock timings.

**The row** (the regenerated files with nothing set; 6 h, 4 threads, through the run gate at priority 2; every run exit 0): networks `runs_gps/_rap_usd_{s,n143..n147}_6`, the slip ladder `_rap_usd_lad_s_6` (the simulator file with the 13 injected events of `_rap_gfb_s6_inj_on`, 9 slips), the simulator start `_rap_usdul_s_x` and the 85 fixing starts `_rap_agu3_rusdx_<doy>_<site>`; no never-fixing starts (no bar reads them). Old base: the A3 sum row (`_rap_gpsall_*`, `agu3_rgpsallx`). Grader `runs_gps/_tools_gsr/usd_grade.py` (self-tested on the old base against itself and on card PSF's ladder run `_rap_sd_s6_inj_gon`, which it reads as the card does), `fix_grade.py`; records `out/usd_grade.txt`, `out/usd_grade.json`, `out/fix_grade_usd.json`, `out/usd_s_vs_gpsall.txt`.

| Hard bar | Reading | Verdict |
|---|---|---|
| Simulator 0 wrong held link-epochs | 216,000 right, 0 wrong, 0 wrong decisions; products identical to the old base (2 more detector events, the IF-TD trace rows of the datum station) | met |
| Ladder 0 wrong, 9 of 9 flagged at their epoch | 0 wrong held link-epochs on the ladder (0 outside the slipped links); 9 of 9 flagged at their epoch, the (2, 2) at S30000SIM G29 and both (2, 0) at G12 by the GF jump and IF-TD | met |

The ladder run's own truth-audit line reads 1,184 WRONG held link-epochs and 8 wrong decisions, every one on a slipped link after its slip (the audit's truth integer does not follow an injected slip; card PSF's ladder run reads the same counts).

Readings against the old base (no pass value):

| Day | Held share h3-6, new / old | Contradicted minutes, new / old | MBAR00UGA held share h3-6, new / old | MBAR00UGA MW + IF-TD flags, 2 h / 6 h, new (old) |
|---|---|---|---|---|
| 143 | 87.04 / 87.04 | 0 / 0 | 72.0 / 72.0 | 63 / 108 (38 / 82) |
| 144 | 87.90 / 87.90 | 34 / 34 (KRGG00ATF G23) | 89.6 / 89.8 | 36 / 41 (21 / 24) |
| 145 | 86.76 / 86.76 | 0 / 0 | 92.0 / 92.0 | 29 / 33 (20 / 21) |
| 146 | 87.58 / 87.58 | 0 / 0 | 89.1 / 89.1 | 19 / 25 (14 / 19) |
| 147 | 86.58 / 86.58 | 208 / 208 (MAJU00MHL G01, BOGT00COL G03) | 92.6 / 92.6 | 1 / 5 (1 / 2) |

Without the key MBAR00UGA's flags are its receiver's loss-of-lock flags only (82, 24, 21, 19, 2 in 6 h); the key adds the MW and IF-TD detections on top. Whether these are true slips is not checked. Products are identical to the old base on days 146 and 147. On days 143 to 145 they differ, the days of the added flags. Built-in user by hour identical to the old base on every day to 0.1 cm.

**The 85 fixing starts:** settled 3.270 cm, minutes to 10 cm 41.5 (84 reach it), to 5 cm 62.0 (67), epochs with a hold 42.8 % (after the first hour 64.2 %), as the old base; per start equal at 0.0005 cm on all 85 and the minutes to 10 cm equal on all 84 that reach it. On days 143 to 145 the user traces differ below the grade: the largest 3D difference of a start over all its epochs has a median of 0.1 mm across the 51 starts and a maximum of 7.6 mm (QUIN00USA, day 145); 2 epochs in all have a different hold count. The simulator start is identical.

**Harm, as the arm rule means it:** none (no wrong held link-epoch on the simulator; the starts are not worse on any of settled, minutes to 10 cm and hold share). The key stays armed. **This row is the GPS-only lineage's reference from 2026-12-01:** networks `_rap_usd_{s,n143..n147}_6`, starts `agu3_rusdx` with `_rap_usdul_s_x`, the ladder `_rap_usd_lad_s_6`, engine `gnss_processor_int1201g.exe`. The full Debug suite for the day runs once after the next item is merged (the managing session's order).

## 2026-12-01: the parsed-product disk cache armed in the GPS-only lineage (item D, without a row)

**Order.** The managing session's item D as changed by the author's ruling of 18:10 on card GFI's bar: card GFI's joint form is not armed and has no row; its merge (`0d99ead`, every key off) stays. The product cache goes ahead alone as an identical-output item. On `int/2026-12-01`: merge of `perf/epoch-cost-2026-12-01` through 12e9396 (`c760f58`; 05e6a39, `files.enable_product_parse_cache`, default off; two mechanical conflicts in generated files). Arming `036957a`:
- **Ledger:** RECOMMEND_SCOPED, regime the GPS-only lineage, with the date, verified by and to do (the cache lives under `data/cache` on C:, about 143 MB a day).
- **Posture table:** one SCOPED row, the first in the `files` section; `scripts/config_posture_check.py` reads `files.*` rows since this commit.
- **Pins:** in the two GPS-only entries (the five day files follow).
- **Regenerated:** the seven GPS-only files change in the one key, every other generated file in its header only (`runs_gps/_tools_gsr/out/cache_lineage_check.txt`).

Release engine (`-Target gnss_processor`) `gnss_processor_int1201i.exe`, sha256 b500b630fed5a51ac88769263e92ba50af1daf391ed98202aa3ce292df0e35c3.

**Identity** (2 h, the detector repair row's files; every run through card EPC's `timed_run.py`, which records the process's CPU; `runs_gps/_tools_gsr/out/cacheoff_*.txt`, `cachecold_*.txt`, `cachewarm_*.txt`):
- **Every new key off, engine i against engine h** (`_rap_cache_off_{s,n145}_2h` against `_rap_epcid_h_{s,n145}_2h`): products, every trace, the main log and the run manifest identical. They differ only in the config path's separator (the timed runner passes a Windows path) and in stdout's posture lines (the new row listed OFF).
- **Key on, cold, then warm, against key off** (`_rap_cache_{cold,warm}_{s,n145}_2h` against `_rap_cache_off_*`): identical in the same way, stdout's posture lines aside. The cold runs found no cache: day 145's folder was renamed aside first (`parsed_products_epc_before_1201i`), and the simulator's folders (`data/cache/2024-128`, `2024-129`) did not exist before.
- **Three user starts of day 145** (ARHT, BADG, WTZZ, replaying `_rap_sfc_n145_6`), off, cold (three writers at once, the day's folder renamed aside again as `parsed_products_net_1201i`) and warm: every trace byte-identical to the reference starts `agu3_rsfcx_145_*` (engine h, key off).

**Measured CPU** (user plus kernel seconds, one run each on the loaded six-slot machine):

| Run | Key off | Cold | Warm |
|---|---|---|---|
| Simulator network, 2 h | 138.9 | 126.2 | 107.4 |
| Day 145 network, 2 h | 149.5 | 127.7 | 126.9 |
| ARHT start | 17.6 | 17.8 | 10.8 |
| BADG start | 14.7 | 14.9 | 7.8 |
| WTZZ start | 16.7 | 15.5 | 9.7 |

A warm start uses 5.8 to 7.1 s less CPU than a cold one (the parse of the orbit, clock and antenna files); a warm simulator network 18.8 s less than its cold run.

**The day-145 network timings are not clean.** The performance session's runs `_rap_epc_c8_f`, `_rap_epc_single_{before,after}` and `_rap_epc_single1_{before,after}` (18:51 to 18:53, the SP3 and clock reader fixes) ran with the cache on the same day folder, and its files were rewritten at 18:52:02 to 18:52:09, during the warm day-145 run. The identity is unaffected (every run equals the key-off run). The hazard is real, though: a cache file is valid for the same source files and the same format version, not for the same reader. An engine with the fixed readers can read records parsed by the old ones, and the reverse, unless the reader fix bumps the cache format version. Reported to the managing session at once. The renamed folders (about 275 MB on C:) are left in place for that check.

## 2026-12-01: the SP3 and clock reader fixes adopted without a key (card EPC)

**Order.** The managing session's word (2026-12-01, evening): merge the reader fixes with the cache version bump, one identity pair as the whole check, no row. Merge of `perf/epoch-cost-2026-12-01` through 8192b4f (`6410dbe`, clean):
- 6015df3: the SP3 duplicate check as a search in the time-ordered map (identical output).
- 1a00d0b: the SP3 reader keeps each file's first epoch (cache format version 2).
- 7426f68: the clock reader keeps the first record after the header (version 3).
- 1eadff5: the version rule where the readers' output is defined, with its unit case (files of versions 1 and 2 are not read).
- d30a4e6 and 8192b4f: card EPC's notes.

Release engine (`-Target gnss_processor`) `gnss_processor_int1201j.exe`, path `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_int1201j.exe`, sha256 8444a4965d980bb3dde6379018569c523745c5733b48d83bafc44dd93461ffa6.

**Identity pair** (engine j against engine i, the GPS-only files as they run, the cache armed, 2 h, the simulator and 2026 day 145; `runs_gps/_rap_rdid_{i,j}_{s,n145}_2h`, `_tools_gsr/out/rdid_*.txt`): products, every trace and the run manifest identical. The logs differ in one line each: the orbit records loaded (simulator 104,665 against 104,544; day 145 100,340 against 100,224, the first epoch of each file now kept); the clock records are equal in number. Engine j rewrote both days' caches under version 3 on its first run.

**Adopted as they are, without a key:** they correct readers whose dropped records the reference runs do not exercise (the multi-day orbit files supply the lost node from the neighbouring day). The performance session's quick test (cache key off on both sides) shows the case they fix: a single-SP3 start (WTZZ00DEU, day 145, a one-day data tree) loads 33,524 orbit records instead of 33,408 (the 00:00 node of 116 satellites); its error at 00:00 falls from 20.2 m to 1.36 m, and at minute 10 from 7.6 m to 1.65 m.

## 2026-12-01 (night): card SMK's key adopted in the GPS-only lineage (item F, the overnight rule)

**Order and rule.** Item F of the managing session's overnight order, under the author's overnight word, "Proceed with fixes and adoption for any bugs found". The rule was registered before the starts: the key stays armed if the simulator start holds no wrong integer and the 85 fixing starts are not worse than `agu3_rsfcx` (3.29 cm, 41.5 min to 10 cm with 84, hold share 43.1 %) on all three of settled, minutes to 10 cm and hold share.

**Build.** Merge of `user/datum-handover-holds-2026-12-01` at 0224fa1 (`c5d5193`; mechanical conflicts in generated files only). Arming `46c7099`: `network.closed_loop.mark_keep_unstepped` RECOMMEND_ON, regime the differenced closed-loop user, documented exception in the GPS + Galileo reference files. The seven GPS-only files change in the one key (`runs_gps/_tools_gsr/out/smk_lineage_check.txt`). Engine `gnss_processor_int1201k.exe`, sha256 57c665f7fdf5dd89560d84875a1be3a1175921b386a32cfcc2e9ff480afdffb4.

**Starts** (the reference products `_rap_sfc_n143..n147_6` and `_rap_usd_s_6`, the key set on each start; every run exit 0):
- **Simulator start `_rap_smkul_s_x`.** Card SMK's truth grader (`runs_gps/_user/wcm/grade_u2.py`): 2,492 held samples checked, 0 wrong; the pair-free tool also 0 wrong. The key does not act on the reference stream (satellites kept 0, refused 76 as unsettled), and the start equals `_rap_usdul_s_x`.
- **The 85 fixing starts `agu3_rsmkx`.** Settled 3.290 cm, minutes to 10 cm 41.5 (84 reach it), epochs with a hold 43.1 %, each equal to the reference; minutes to 5 cm 64.5 (69) against 63.25 (68). Per start: settled smaller at 15, larger at 6, equal at 64; minutes to 10 cm equal at all 84.
- **Starts that move by more than 1 cm:** one, WUH2 on day 146, -1.43 cm (12.21 to 10.78). Next largest: UTQI on day 146 -0.93, UTQI on day 147 -0.81, WUH2 on day 147 +0.71 (7.67 to 8.38, the one start worse by more than 0.3 cm).
- **Never-fixing pairs at the seven day-146 starts where a satellite was kept** (`agu3_rsmkf_146_*` against `agu3_rsfcf_146_*`): settled key on against off BADG 1.78 / 1.90, BAKE 1.68 / 1.64, KOKB 4.87 / 4.91, POHN 9.64 / 10.06, QUIN 3.96 / 4.09, UTQI 6.05 / 6.98, WUH2 11.20 / 12.36 cm. The fixing start with the key is within 0.11 cm of its never-fixing twin or better at all seven (BAKE +0.11, QUIN +0.08).

**Verdict by the registered rule:** the simulator start holds no wrong integer and the starts are not worse on any of the three. The key stays armed.

## 2026-12-01 (night): card DFG gate 1 adopted in the GPS-only lineage (item G1, the overnight rule)

**Order and rule.** Item G1 of the overnight order. The rule was registered before the starts: the key stays armed if the simulator start holds no wrong integer and the 85 fixing starts are not worse than card SMK's starts `agu3_rsmkx` (3.29 cm, 41.5 min to 10 cm with 84, hold share 43.1 %) on all three of settled, minutes to 10 cm and hold share.

**Build.** Merge of `user/fixing-gates-2026-12-01` at 6fd9e01 (`60b55c5`; the keys of gates 1, 4 and 5, default off; mechanical conflicts in generated files only). Arming `dbeb233`: `estimation.ambiguity_resolution.no_ratio_upper_bound`, ledger ARMED, the built-in fixing user's own key pinned as its other fixing keys are. The seven GPS-only files change in the one key (`runs_gps/_tools_gsr/out/dfg_lineage_check.txt`). Engine `gnss_processor_int1201l.exe`, sha256 24c4a93a71a976431b9087293659bc6ef22214ee79927186d1d670a5d11d41d0.

**Starts** (the reference products, with card SMK's key and this key set; every run exit 0):
- **Simulator start `_rap_dfgul_s_x`.** 2,492 held samples checked against truth, 0 wrong; pair-free 0 wrong.
- **The 85 fixing starts `agu3_rdfgx`.** Settled 3.290 cm, minutes to 10 cm 41.5 (84), minutes to 5 cm 64.5 (69), epochs with a hold 43.1 %, each equal to card SMK's starts. Per start: settled smaller at 25, larger at 13, equal at 47; minutes to 10 cm equal at all 84.
- **Starts that move by more than 1 cm:** none. The largest change is WTZZ on day 145, +0.52 cm (3.62 to 4.13, the one start worse by more than 0.3 cm); the next is WUH2 on day 146, -0.07.

**Verdict by the registered rule:** no wrong hold on the simulator and the starts not worse on any of the three. The key stays armed. **Reference of the night from here:** networks `_rap_sfc_n143..n147_6` and `_rap_usd_s_6`, starts `agu3_rdfgx` with `_rap_dfgul_s_x`.

## 2026-12-01 (night): item E1's row, the held-link post-fit monitor in its statistical form (merged default off, not armed)

**Order.** The managing session's item E1: merge default off, run the row from arm configs, report; no arming commit and no automatic rule, since the arming waits for the managing session's reading.

**Build.** Merge of `qc/gf-burst-2026-12-01` through 67e2d4f (`7c83aa6`). It brings b1bff5c, 15a77b1 and a5b7144 (`network.ring_fix.postfit_monitor`, default off) and the shared routines `network/qc/CrossSectionTest` and `math/StudentT`; mechanical conflicts in generated files only. Engine `gnss_processor_int1201m.exe`, sha256 04889cee07a232880fb803c8d4dc5895f4dd1f8a9ba5f405799b0a5256c427a5.

**Identity before the row** (engine m with every new key off against engine l, the GPS-only files as they run, 2 h, the simulator and day 145): RESULT IDENTICAL on both.

**The row** (the key on in the arm configs only; networks `runs_gps/_rap_e1_{s,lad_s,n143..n147}_6`, starts `_rap_agu3_re1x_<doy>_<site>`; every run exit 0). It is read against the reference networks (`_rap_usd_s_6`, `_rap_usd_lad_s_6`, `_rap_sfc_n<doy>_6`) and card DFG's starts `agu3_rdfgx`. Grader `runs_gps/_tools_gsr/e1_grade.py`, output `out/e1_grade.txt`.
- **Simulator.** 215,991 held link-epochs right, 0 wrong, 0 wrong decisions; one release by the gross fallback (`postfit_gross`).
- **Ladder.** Its ring-fix trace is identical to the reference ladder's: 0 wrong held link-epochs by the slip-aware rule, 9 of 9 slips flagged at their epoch. The engine's audit line reads 1,184, the known artefact of the injected links.

**Releases by kind, contradicted minutes and held share per day:**

| Day | Reference: sign / fixed rule | E1: sign / single-epoch / level / gross | Contradicted min, reference / E1 | Held share h3-6, reference / E1 |
|---|---|---|---|---|
| 143 | 12 / 0 | 12 / 0 / 0 / 0 | 0 / 0 | 87.13 / 87.13 |
| 144 | 8 / 2 | 8 / 0 / 0 / 0 | 34 / 34 | 87.89 / 87.90 |
| 145 | 9 / 4 | 9 / 0 / 1 / 0 | 0 / 0 | 86.74 / 86.73 |
| 146 | 9 / 0 | 9 / 0 / 0 / 0 | 0 / 0 | 87.61 / 87.61 |
| 147 | 12 / 3 | 11 / 0 / 1 / 1 | 208 / 293 | 86.59 / 86.62 |

**The reference's fixed-rule releases that E1 does not make (seven), all with 0 contradicted minutes on the link under E1:**
- Day 144: CEBR00ESP G15 at 01:31 (21.1 deg; the link ends by a gap at 01:46) and GUAM00GUM G22 at 04:39 (16.8 deg; gap at 05:03).
- Day 145: LMMF00MTQ G13 at 01:43 (21.5 deg; gap 02:15), KIT300UZB G24 at 03:36 (18.6 deg; gap 03:51), SGOC00LKA G22 at 04:01 (22.5 deg; sign release 04:16) and GUAM00GUM G09 at 05:31 (19.3 deg; gap 05:57).
- Day 147: LMMF00MTQ G12 at 00:59 (31.8 deg; gap 02:05).
- The other two fixed-rule releases of day 147 are made by E1 too: MAJU00MHL G01 by the gross fallback at 03:22, and MAJU00MHL G30 by the level tier at 03:52 (the fixed rule at 03:59).

**Day 147's contradicted minutes (+85).**
- E1's level tier releases MAJU00MHL G30 seven minutes before the fixed rule. G30 is then decided again at 04:10 on other integers (-38 / -78; the reference re-decides -39 / -79 at 04:48). The sign test contradicts that hold for 34 minutes and releases it at 04:44; G30 returns to -39 / -79 at 05:07.
- MAJU00MHL G14 (13 / -10 from 05:06, the integers the reference decides at 05:05) counts 54 contradicted minutes under E1 and none in the reference.
- MAJU00MHL G01 (176 minutes) is contradicted in both.

**The 85 fixing starts:**
- **Pooled.** Settled 3.195 against 3.290 cm; minutes to 10 cm 41.5 against 41.5 (84 in both); to 5 cm 63.25 against 64.5; epochs with a hold 43.9 against 43.1 % (after the first hour 65.8 against 64.6 %).
- **By day.** Days 143 to 146 within 0.04 cm; day 147 3.19 against 3.43 cm.
- **Per start.** Settled smaller at 22, larger at 20, equal at 43; minutes to 10 cm earlier at 1, later at 1.
- **Starts that move by more than 1 cm, all on day 147:** BADG -2.46, WUH2 -1.39, POHN +1.56 (10.30 to 11.87) and UTQI +1.20 (4.72 to 5.92). CHTI +0.74 is also worse by more than 0.3 cm.

**Not armed.** The arming waits for the managing session's reading. On these numbers, the fixed rule's releases that E1 does not make cost nothing on the five days. E1's own earlier level release of MAJU00MHL G30 on day 147 is followed by a wrong re-decision that the sign test catches in 34 minutes.

## 2026-12-02: continued in card GOR3

This file is near the 60 KB bar; the lineage's records continue in [GOR3_gps_only_reference_continued_2026-12-02.md](GOR3_gps_only_reference_continued_2026-12-02.md) (first: the contradicted-minutes grader corrected; item E1's day 147 is 240 contradicted plus 54 not judged minutes, not 293).
