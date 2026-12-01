# GOR2: the GPS-only reference lineage, continued (no cap armed, the 2026 day files, the early hours and the unheld share)

**STATUS**

- **id:** GOR2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR ([GOR_gps_only_reference_2026-11-30.md](GOR_gps_only_reference_2026-11-30.md), near the 60 KB bar), from its step 14 (2026-12-01). The managing session's decision in the author's absence: `network.ring_fix.max_decisions_per_epoch` 0 (no cap) in the GPS-only lineage only, through the manifest and the ledger. The 2026 days 143 to 147 become generated files `golden_field_gps_n<doy>_refound`, each equal to its E26 no-cap arm apart from run paths and threads, so the no-cap E26 runs are the armed lineage's baseline and nothing was rerun. Day 146's slow first two hours are a burst of geometry-free jumps at five high-latitude stations in its first 30 minutes. The unheld share of hours 3 to 6 (13 %) is mostly the window and persistence after new arcs and slip re-levels.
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
