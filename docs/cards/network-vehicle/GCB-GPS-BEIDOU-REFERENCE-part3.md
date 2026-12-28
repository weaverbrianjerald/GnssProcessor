# GCB part 3: BDS-3 only, the observed days and their census (card GCB from 2026-11-23)

**STATUS**

- **id:** GCB-part3
- **topic:** network-vehicle
- **status:** open
- **summary:** Card GCB continued from [part 2](GCB-GPS-BEIDOU-REFERENCE-part2.md) (split by rule 4 as part 2 approached 60 KB). [Part 1](GCB-GPS-BEIDOU-REFERENCE.md) holds the question, step 0, the plan and stages 1 to 3 and 5. Part 2 holds stage 4, the user's coverage rule and fixing limit, the second fixture seed, stage 6 with its census, and day 129 with BDS-3 only. This part holds the BDS-3-only setup (its keys, its readings on days 130 and 132 and its census) and the BeiDou readings of the stochastic table's code rows (order step 3, registered 2026-11-23).
- **dates:** 2026-11-23; 2026-12-27 (the port; steps A and D on the simulator, steps A and E on 2026 day 146; step D again on the new simulator set; step E on days 143, 144, 145 and 147).
- **code:** branch `net/gps-beidou-2026-11-22`; no code in this part (existing keys only).
- **run dirs:** `D:/GnssProcessorSupport/runs_bds/` (`RAPID_RUNS_ROOT`): `_rap_gcb6_f<day>_gc3_6`, census `_rap_c6b<day>_*`, `_rap_c6bg<day>_*`; from 2026-12-27 `D:/GnssProcessorSupport/runs_gec/`. Tools and grades: `D:/GnssProcessorSupport/gates/gps_beidou/`.
- **source:** [part 2](GCB-GPS-BEIDOU-REFERENCE-part2.md); the managing session's order of 2026-11-23 after day 129 with BDS-3 only.

**Outcome.** Open; taken up again on 2026-12-27 for the network of all three systems: ported with every key off; on the simulator BeiDou-3 floats beside GPS and Galileo without moving one of their integers, and with its own integers it is held at 93 % in hour 2, 0 wrong of 182,256 link-epochs of the three systems (last sections). On 2026 day 146 floating BeiDou changes no GPS or Galileo integer of 178,945 compared, but one station leaves for 76 minutes on a decision at the edge of its test. With BeiDou's integers on the same day the bar is missed: one station holds GPS and Galileo links one cycle off for up to an hour, because a young station's drifting floats are decided too early; the drift is its wet delay, wrong where a flickering ionosphere cut its arcs, and the jump-test key adopted the same day removes it: repeated on the settings adopted that day, no GPS or Galileo integer of 164,967 differs and BeiDou is held at 74 % in hour 3. The same on days 143, 144, 145 and 147 (0 of 742,825 differ, BeiDou at 80 to 83 %); the built-in receiver loses its fix on day 143. On four of the five days one or two BeiDou satellites are off for every station and make up about a third of BeiDou's missing links (last section). Open: rule K of the station test reads nothing with BeiDou's links in its count. G + BDS-3 (every BDS-2 satellite left out at the network and the user) holds BDS-3 at 70 to 80 % on all three observed days of 2024, which passes R6.2 on days 129 and 130 and misses day 132 by 0.2 point at hour 3. The built-in user meets R6.3 on day 129 only. The census misses R6.4 on every day (QUIN, STPM, HARB, one receiver each day) and R6.5 by 2 to 3 mm. Open: on day 130 the BDS-3-only network holds GPS at about 50 % (80 % with BDS-2 in), through a network-wide narrow-lane offset on GPS that is not traced.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-11-23: the BDS-3-only setup, its keys

- **The keys.** The reference field file with:
  - `processing.active_systems` ["GPS", "BeiDou"], `processing.signal_priorities.BeiDou` ["C2I", "L2I", "C6I",
    "L6I"] and `network.second_band_admission` true;
  - `network.ring_fix.pairs` plus "C:L2I/L6I", `network.ring_fix.form_configured_pairs` true,
    `network.disc_step_class_pairs` plus "C:L2I/L6I", and `network.ring_fix.nn_families` ["C:L2I/L6I"];
  - `model_corrections.bias_coverage_requires_apply` true (being adopted in the reference files on `int/2026-11-23`);
  - `processing.excluded_satellites` ["C01", ..., "C14", "C16"]. This list is the BDS-2 satellites of 2024 by PRN.
    On days from April 2026, PRNs C06 to C14 belong to BDS-3 satellites (step 0), so the list must be the day's BDS-2
    satellites, not a fixed one.
- **What BDS-2 does to BDS-3.** BDS-2 lowers BDS-3's held share from 80 to 66 % (day 129, BDS-3 medium orbit, hours 3
  to 6; part 2). With BDS-2 out, BDS-3's wide lane is as often off its integer as GPS's. The path is a guess until
  shown: a quantity BDS-2 and BDS-3 share at each station, most likely the receiver's B1I and B3I code biases.

## 2026-11-23: registered, the BDS-3-only readings R6.2 to R6.5 on the three observed days

Registered before the runs, on the managing session's word. Bars as registered for stage 6 (part 1), read under
"BDS-3 only".
- **Arms:** `_rap_gcb6_f130_gc3_6` and `_rap_gcb6_f132_gc3_6`, the stage-6 G+C arms of those days plus
  `processing.excluded_satellites` ["C01", ..., "C14", "C16"]. 6 h, engine gcb4, run together at 4 threads each, one
  ticket (`gates/gps_beidou/tools/ticket_gc3_days.py`). Day 129's arm is part 2's `_rap_gcb6_f129_gc3_6`.
- **Controls:** the G+E controls `_rap_gcb6_f<day>_ge_6` (same engine).
- **R6.2 and R6.3:** BeiDou (BDS-3) held share in hours 3 to 6, 70 % or more on each day; WTZZ00DEU within +10 mm of
  the control, hour by hour, in hours 3 to 6.
- **R6.4 and R6.5:** census on the BDS-3-only products of each day, with `scripts/clock_level/gcensus.py`, in the
  same ticket after the runs:
  - R6.4: `c6b<day>`, WTZZ00DEU and the 10 receivers that track the pair, with G + BDS-3 (the arm's consumer
    knobs), against `c6e<day>`. Median change in hours 2 to 6 of +10 mm or less, no receiver worse by more than 30 mm.
  - R6.5: `c6bg<day>`, the six receivers without the pair plus ARHT00ATA, GPS only, against `c6eg<day>`. Median
    change within 1 mm.
  - QUIN, STPM, HARB and ASCG are named whatever they read.
- **From the files, no run:** the GPS products in user form, G + BDS-3 against G+E on day 129
  (`tools/gps_product_repeat.py`).

## 2026-11-23: result, the GPS products in user form, G + BDS-3 against G+E (day 129, from the files)

Tool `gates/gps_beidou/tools/gps_product_repeat.py` (method in part 2), grade `grades/gps_product_repeat.txt`.
`_rap_gcb6_f129_gc3_6` against `_rap_gcb6_f129_ge_6`, GPS satellites settled in both, between satellites, by hour 2
to 6:
- Wide lane: median 0.006 to 0.019 cycle, 90th percentile 0.016 to 0.063.
- Ionosphere-free narrow lane: median 0.016 to 0.022 cycle, 90th percentile 0.047 to 0.083. Pairs beyond 0.15 cycle:
  0.0, 1.4, 0.3, 0.2 and 0.4 %, mostly G10 (hour 3), then G32 and G09.

With BDS-2 in (G+C against G+E) the share beyond 0.15 cycle was 1.9 to 7.9 % with G16 above all. Without it, two
networks that differ in their second constellation agree to about 0.02 narrow-lane cycle (median), with a 90th
percentile under 0.09 cycle. Two near-identical networks agree to 0.004 cycle at most.

## 2026-11-23: result, the BDS-3-only readings R6.2 to R6.5 on the three observed days (as registered above)

Ticket `gates/gps_beidou/tools/ticket_gc3_days.py`. `_rap_gcb6_f130_gc3_6` and `_rap_gcb6_f132_gc3_6` exit 0 with 720 of
720 epochs emitted, with no BDS-2 row in their ring-fix traces. The census ran on the three days' BDS-3-only products
(38 replays, exit 0). Grades: `gates/gps_beidou/grades/gc3_days.txt` and `gates/gps_beidou/gc3days/grade_r6{4,5}_<day>.txt`.

| day | R6.2 BDS-3 held, hours 3 to 6 (bar 70 %) | R6.3 WTZZ00DEU minus G+E, hours 3 to 6 (bar +10 mm) | GPS held, hours 3 to 6 |
| --- | --- | --- | --- |
| 129 | 80.2, 78.8, 80.4, 79.2 %: pass | -4.3, -17.3, -23.3, +4.0 mm: pass | 82.0 to 84.8 % |
| 130 | 76.9, 78.5, 79.1, 78.0 %: pass | +5.3, +17.5, +14.7, -11.6 mm: fail | 48.9 to 57.8 % |
| 132 | 69.8, 76.7, 75.4, 73.1 %: fail at hour 3 by 0.2 point | -3.6, -14.5, +15.8, +10.0 mm: fail | 74.9 to 79.1 % |

| day | R6.4 median (bar +10 mm) | R6.4 receivers worse by more than 30 mm | R6.5 median (bar 1 mm) |
| --- | --- | --- | --- |
| 129 | -1.6 mm, pass | QUIN +58, STPM +41: fail | -2.5 mm, fail |
| 130 | +2.8 mm, pass | STPM +114: fail | +3.0 mm, fail |
| 132 | +12.1 mm, fail | HARB +32: fail | -3.2 mm, fail |

The four named receivers, BDS-3 only (with G + full BeiDou in brackets):
- QUIN: +58, +24, +5 mm (+147, +58, +59).
- STPM: +41, +114, +22 mm (+36, +173, +40).
- HARB: +3, +2, +32 mm (+32, +8, +59).
- ASCG: -6, +4, +20 mm (+7, +38, +40).

The built-in user meets R6.3 only on day 129. On day 132 hours 5 and 6 are +15.8 and +10.0 mm. On day 130 the
user holds no pair until hour 6, with ratio below the bound at 363 of its searches in hours 3 to 6.

**Open: on day 130 the BDS-3-only network holds GPS at about 50 %, against 80 % with BDS-2 in and in the G+E
control.**
- GPS held share by 15 minutes reaches 49 % at 1.5 h and stays at 48 to 62 % to the end, against 73 to 84 % in the G+C
  arm.
- It is network-wide: 34 of 58 stations lose more than 20 points, CHUR00CAN among them, which tracks no BeiDou.
- The GPS refusals are "fraction" refusals, 35.7 % of GPS link-epochs against 8.2 %.
- The GPS wide lane is not the cause: 6.4 % of the unheld GPS rows are off by more than 0.25 cycle, against 12.5 % in
  the G+C arm. The ionosphere-free narrow lane is: median fraction 0.352 cycle with a formal sigma of 0.059, against
  0.220 and 0.120 in the G+C arm.
- Days 129 and 132 do not show it.

A narrow-lane offset on the GPS floats, network-wide and claimed precise, appears on day 130 when BDS-2 is left out.
Its cause is not traced here.

## 2026-11-23: trace of the day-130 GPS anomaly (BDS-3 only), by first divergence against the G+C run

From existing traces, on the managing session's order: `_rap_gcb6_f130_gc3_6` against `_rap_gcb6_f130_gc_6` (same GPS
data and stations; GPS held 80 % there and in the G+E control).

**A reading trap first.** `frac_if` and `frac_wl` in `network_ring_fix.csv` are absolute distances to the nearest
integer (`RingFix.cpp:258`, range 0 to 0.5). A circular mean of them is positive by construction: a uniform spread
gives +0.25 with a coherence of 0.64. The "+0.35 common fraction" of the first look is therefore a distance, not a
sign. Card SEN's `g_frac.py` reads the same column. The signed fraction is `n_if - n1`, and everything below uses it.

1. **First divergence.**
   - In what the chain writes for GPS, the runs part at TOW 345810 (3.5 min): re-hosts of G03 and G06 at SCTB00ATA
     and G04 at SEYG00SYC, whose uncertified carry targets differ by whole cycles on both bands (216/35 against
     218/37). A pin is a datum choice, so such differences, and the differing wide-lane pins from minute 4, move no
     fraction by themselves.
   - The first divergence that matters is at TOW 348930 (55.5 min), in the BDS-3-only run alone. The ring fix had
     decided the link DARW00AUS-G03 at 348540 (49.0 min; ring 4; n1/n2 28/66, wide lane -38, IF fraction 0.078 at a
     sigma of 0.095, log-odds 47). At 55.5 min the held link becomes a tree edge (`to_tree`, re-host with a known step
     of 0, carry kept). In the G+C run the same link is refused then (fraction 0.22 to 0.27, sigma 0.17) and enters the
     tree only at 58.5 min, as an uncertified carry of 20/56.
2. **How the fraction arises.**
   - From 60 minutes the stations split by where their chain path runs. Below G03 > DARW00AUS (SOLO, NIUM, KIT3,
     LCK4, HKSL, NYA2, GUAM, MAJU, CUSV and the subtrees under them) the signed fraction is -0.21 to -0.47. DARW00AUS
     itself, KRGG, MBAR, SEYG and the stations below G13 > MBAR00UGA > G06 > KRGG00ATF are at +0.2 to +0.43.
   - The split shows at 45 of 58 stations beyond 0.2 cycle (coherence 0.5 to 0.99), against 11 of 55 in the G+C run.
     The network's signed mean is near +0.45 from 1.0 h, where the clean runs stay within 0.2 of zero.
   - It is one constant per station over hours, and the satellites split in two groups as well. So it is a term of
     the tree's datum carried on both sides of an edge, not a receiver term. One wide-lane cycle in error moves the
     ionosphere-free N1 by f2/(f1-f2) = 3.529 cycles, a fraction of 0.47, which is the size seen.
   - What holds it in place is the edge DARW00AUS-G03, which stays in the tree with its pin 28/66 from 55.5 to
     273.5 min through every re-host (kept, known step). GPS held share stays at 48 to 54 % (15-minute bins) while it does, and
     recovers only after it (57.8 % in hour 6).
3. **Against card SEN.** SEN's cluster is the same nine central-European stations (WTZS, WTZR, LEIJ, GOPE, GOP6,
   FFMJ, POTS, GRAZ, PTBB), on a path through MBAR00UGA > G06, with an absolute fraction of 0.3 to 0.4 that does not
   clear. Here those stations are on one side of a split made at DARW00AUS-G03. The class looks the same: one link's
   integer frozen into the tree splits the component and leaves chords across the edge off their integers. The edge
   differs, and SEN's numbers are absolute distances, to be re-read signed.
4. **What would have cleared it.**
   - The state that must move is the pinned ambiguity of the tree edge DARW00AUS-G03 (with the phase-bias states
     carried on its moved side), by the step that brings the two sides onto common integers.
   - Existing events move a tree edge only through a cut or release of that link (a slip, a gap, a chain cut with an
     unknown step) followed by a new host. The re-host keeps a held link's carry at a step of 0. Entry re-validation
     tests only gap crossings and the near-null signature. The residual monitor releases on its own residual bound.
     No existing event tests a tree edge's integer against the chords that cross it.
   - That the hold of 49.0 min was the wrong integer is the reading of the split, not proved: the observed days have
     no truth.

## 2026-11-23: registered, the BeiDou readings of the stochastic table's code rows (order step 3)

Registered before any run, on the managing session's order of 2026-11-23 (`gates/stochastic_table/manager_ORDER_step3.md`,
after the author's "Yes, next step"). The table session builds the rows, the code and the table file. This card
reads BeiDou with them. The engine's commit, the table file's path and sha256 and the key's spelling are added under
a dated heading below, at hand-over and before the first run. No reading uses a file before its hash is written here.

- **Input tables (no run).** Network post-fit code residuals by class, signal and elevation band for the three days,
  with BeiDou and with BDS-3 only, and for both simulator fixtures: `gates/gps_beidou/code_tables/` (tool
  `tools/code_resid_tables.py`). With BDS-2 in, BDS-3's residuals grow with elevation (BDS-3 medium orbit C2I 1.12 to
  1.38 times GPS C1C). With BDS-2 out they are 1.04 to 1.21 times and flat. BDS-2 C2I is 2.6 to 5.2 times GPS above
  60 degrees.
- **Engine.** Test branch `test/bds-code-table-2026-11-23`: `net/gps-beidou-2026-11-22` plus the table session's
  step-3 tip, nothing else, in worktree `D:/GnssProcessorSupport/worktrees/bds_code`, built Release with
  `scripts/wt_build.ps1`. It runs as `gates/gps_beidou/exe/bdc/gnss_processor_bdc.exe` with its DLLs. Arms and controls
  run on this one engine.
- **Arms.** `_rap_bdc_f<day>_<set>_t_6` and the control `_rap_bdc_f<day>_<set>_n_6`, days 129, 130 and 132, set `gc`
  (G + all BeiDou) and `gc3` (G + BDS-3 only). Each is the stage-6 arm of that name (`_rap_gcb6_f<day>_<set>_6`: its
  base, its `--set` list and, for `gc3`, its `processing.excluded_satellites`). The table arm adds only
  `filter.stochastic_table`. The arms are the stage-6 setup, not regenerated from the reference files of
  `int/2026-11-23`. Simulator: `_rap_bdc_s1_{t,n}_6` and `_rap_bdc_s2_{t,n}_6` from `_rap_gcb4k_s_gc_6` (seed 1) and
  `_rap_gcb4s2_s_gc_6` (seed 2), same rule. 6 h, two engines at 4 threads per ticket (`bds-code...`, priority 4,
  `--wait-min 1440`). Order: day 130 `gc3` pair first (the tree-edge case), then the other observed pairs, then the
  simulator.
- **K1, BeiDou held share** in hours 3 to 6 from the first emitted epoch (`tools/grade_stage6.py`, extended to the
  new tags without changing its method). BDS-3 and BDS-2 apart. Bar: 70 % or more in each hour, each day and each
  set, table arm.
- **K2, refusals and wide lanes by class** (`tools/bds_held_causes.py`), table against control: the share of BeiDou
  link-epochs refused by the fraction test, and the share of unheld BeiDou rows with |frac_wl| over 0.25 cycle, by
  class (BDS-2 inclined, BDS-2 medium orbit, BDS-3 inclined, BDS-3 medium orbit). Reported, no bar.
- **K3, GPS held share:** not below the control by more than 1 point in any hour 3 to 6.
- **K4, built-in user** WTZZ00DEU (3D median by hour): within +5 mm of the control in each hour 3 to 6.
- **K5, simulator, both seeds** (`tools/grade_stage3.py --fix`): truth audit 0 wrong, with held, right and wrong
  link-epoch counts. BeiDou and GPS held shares within 1 point of the control in hours 3 to 6. Built-in user within
  +5 mm in hours 3 to 6. The simulated code noise is 0.30 m on every signal, so the expected reading is no harm,
  not a gain.
- **K6, census** of the 16 receivers plus WTZZ00DEU and ARHT00ATA, each day, on the table products against the
  control products (`scripts/clock_level/gcensus.py`). Users carry the arm's consumer knobs, the table key
  included on the table side. Tags: `bdc<set><t|n><day>` for WTZZ00DEU and the 10 receivers that track the pair,
  `bdc<set><t|n>g<day>` for the six without the pair plus ARHT00ATA (GPS only). Bars as R6.4 and R6.5: median change
  in hours 2 to 6 of +10 mm or less, with no receiver worse by more than 30 mm; GPS-only users within 1 mm. QUIN,
  STPM, HARB and ASCG are named whatever they read. Set `gc` first, then `gc3`.
- **K7, integers free of frames,** table against control on each observed arm
  (`gates/adopt_2026-11-23/manager_check/manager_integer_frames2.py`, its self-test run first). Every link beyond
  frames is named with its span and read by its own post-fit phase.
- **K8, tree-edge score** (card TET: `gates/tree_edge_test/tools/tet_score.py` and `tet_flags.py`, rule unchanged)
  on every 6 h arm. Day 130 `gc3`: whether DARW00AUS-G03 still becomes a tree edge after a hold at about 49 min,
  whether the flag still stands, and the GPS held share by hour.
- **Reading rule.** Day 129, which the rows were not fitted on, is reported apart. A miss is a miss. Arming a table
  in any reference or BeiDou lineage is the author's decision. A failed identity on the engine, or harm in K3, K4
  or K5, is reported at once and stops the ticket list.

## 2026-11-23: the stochastic table's hand-over (registered before the first run)

- **Tip:** `511fc8f` (branch `feat/stochastic-table-step3-2026-11-23`, on main `33c5fef` through `193860a`: steps 1 to 3
  of the table, every key default off).
- **Table:** `filter.stochastic_table` = `D:/GnssProcessorSupport/gates/stochastic_table/tables/stt3_beidou_code.json`,
  sha256 `57b0900a60927ba9e5069a431315075409ed9e0e294dffc3fd483b60e604441b`, checked here (the CRLF checkout of
  `config/stochastic/stt3_beidou_code.json` at `dc60e06`). 24 rows: the 14 GPS and Galileo rows of today and 10 BeiDou
  code rows (C2I and C6I for BEIDOU-2I, -2M, -3I, -3M-CAST and -3M-SECM). `filter.stochastic_model` stays elevation.
- **Read check:** a table arm counts only when its stdout shows the 10 "| generation row |" lines of the run-start table
  and one "Stochastic table: code weight" line per BeiDou satellite and signal; a control shows none.
- **Engine:** test branch `test/bds-code-table-2026-11-23` at `8775f5a` (`8f5d7f7` merged with `511fc8f`; two documents
  conflicted and were resolved: CARDS.md keeps both entries, the ledger view is re-rendered), worktree
  `D:/GnssProcessorSupport/worktrees/bds_code`. The engine's sha256 is written with the first results.
- **Their identity proofs** are queued behind the author's priority-3 tickets. A failure there moves the tip and voids
  any run made on this engine.

## 2026-11-24: the stochastic table's BeiDou readings K1 to K8, stopped by the reading rule

- **Engine:** `gates/gps_beidou/exe/bdc/x64-Release/gnss_processor_bdc.exe`, sha256
  `e8d72042b86552d079e962364fdf19e882f6fcd0e1f14dcfc3021c5fefa98adf` (test branch at `8775f5a`). The first queue of the
  pairs (2026-11-23 21:50 to 22:19) ran nothing: `rapid_arm.py run` refuses an engine path without `x64-Release`; the
  copy in `exe/bdc/x64-Release/` is byte for byte the build. The table session's identity proofs held for `511fc8f`
  and for its later tip `6f5b5ac` (same products and traces as `511fc8f`; card STT3 at `5393aab`), so these runs
  stand for both.
- **Ran:** seven of the eight pairs (the six observed and `s1`), each arm exit 0 with 720 epochs emitted; the read
  check holds on every pair (10 generation rows and 115 code-weight lines in each table arm, none in each control).
  Harm in K3 and K4 on the observed arms stopped the list: the `s2` pair was withdrawn from the queue before it
  started, and the K6 census was not queued. Grades: `gates/gps_beidou/code_table/grades_bdc.txt` (K1, K3, K4),
  `k2_held_causes.txt` and `k2_unheld.txt` (K2), `k7/` (K7), `tet/` (K8); `gates/gps_beidou/grades/stage3_bdc_s1_t_6.txt`
  (K5).
- **Day 129** (reported apart; the rows were not fitted on it). `gc`: K1 BeiDou 65.2, 68.1, 72.4, 73.9 % in hours 3
  to 6, MISS (control 56.5, 62.5, 66.8, 68.8); K3 GPS minus control -10.9, -8.3, -7.3, -5.2 points, MISS; K4 the user
  -7.5, -5.5, +2.2, +12.2 mm, MISS. `gc3`: K1 81.3, 79.2, 80.8, 78.6 %, PASS; K3 +0.1, +0.9, -0.1, -0.7, PASS; K4
  -1.2, -0.7, -1.1, +0.9 mm, PASS.
- **Day 130.** `gc3`: K1 79.2, 80.1, 80.5, 78.2 %, PASS; K3 +0.5, +0.0, -0.7, -2.2, MISS; K4 +9.8, -3.6, -5.2, -2.0 mm,
  MISS. `gc`: K1 60.0, 63.8, 64.6, 67.1 %, MISS (control 59.2 to 60.7); K3 +1.7, +1.1, -1.2, +0.6, MISS; K4 +11.1,
  +7.1, +3.8, +10.4 mm, MISS.
- **Day 132.** `gc`: K1 55.9, 59.4, 60.1, 59.7 %, MISS (control 56.4, 63.3, 67.6, 69.0); K3 -2.0, +0.9, +0.4, +0.6,
  MISS; K4 -3.9, -13.8, +4.1, +0.5 mm, PASS. `gc3`: K1 59.8, 68.6, 68.9, 69.2 %, MISS (control 69.8, 76.7, 75.4, 73.1);
  K3 +0.6, +0.3, -0.2, +0.2, PASS; K4 -4.4, +7.8, +4.5, +11.2 mm, MISS.
- **K4, as read:** the built-in user in these arms almost never fixes (hours 3 to 6 end in `ratio_low`, `pair_frac` or
  `ratio_high` at all but at most 17 epochs), so its moves of up to 14 mm, of both signs, are differences between
  float solutions.
- **K5, simulator seed 1:** truth audit 0 wrong in both arms (held link-epochs right 543,574 with the table, 541,461
  without; decisions 0 wrong); BeiDou and GPS held shares within 0.1 point in hours 3 to 6; the user -9.6, -0.8, +1.4,
  +1.8 mm, PASS. Seed 2 not run (the stop).
- **K2** (hours 3 to 6; table / control). With all BeiDou the table cuts the share of unheld BeiDou rows whose wide
  lane sits beyond 0.25 cycle in every class and day: day 129 BDS-2 inclined 27.1 / 50.6 %, BDS-2 medium orbit 40.3 /
  61.8, BDS-3 inclined 19.1 / 55.8, BDS-3 medium orbit 23.4 / 28.3; day 130 24.7 / 48.2, 36.6 / 45.5, 18.1 / 56.8,
  9.9 / 22.0; day 132 21.8 / 53.8, 12.2 / 44.6, 8.0 / 37.7, 13.6 / 30.5. The fraction refusals do not follow: BDS-3
  medium orbit 19.9 / 19.8 % (day 129), 27.2 / 30.2 (day 130), 33.3 / 20.1 (day 132), and GPS on day 129 14.3 / 6.5.
  With BDS-3 only the wide-lane shares move both ways (day 130 BDS-3 inclined 38.2 / 20.9, day 132 BDS-3 medium orbit
  36.5 / 17.9). Seed 1: fraction refusals equal, wide-lane shares 2 to 6 points higher with the table.
- **K7** (self-test first: PASS, 218 of 218 plant epochs reported DIFFERENT (-1, -1), no other link changed). Links
  held in both arms that differ beyond frames: day 129 `gc` 8 links, 374 link-epochs (and 487 not attributable on 13
  links), among them BeiDou C39 at LCK400IND (01:16:30 to 03:13:30) and CAS100ATA (02:24:30 to 03:59:00), table minus
  control (-4, -5); day 129 `gc3` 1 link (MAJU00MHL G22, 05:33:00 to 05:57:00, 49 epochs); day 130 `gc` none; day 130
  `gc3` 4 links, 67 link-epochs (WARK00NZL G08, SOLO00SLB G04 and G14, MRO100AUS G14; 325 not attributable on 10);
  day 132 `gc` 6 links, 406 link-epochs (PARK00AUS G27 and five at NIUM00NIU, among them C13; 346 not attributable on
  4); day 132 `gc3` none. Each link's own post-fit phase over its span (`manager_link_postfit.py`, 15-minute bins)
  is small in both arms, 0.06 to 6.1 mm: the table arm's integers read smaller at 13 of the 19 links, the control's
  at 6 (`k7/postfit_summary.txt`). The post-fit phase does not separate the two.
- **K8** (`tet_score.py --systems G,C`, `tet_flags.py --t0` the first emitted epoch). Flagged edge episodes, table /
  control: day 129 `gc` 4 / 0 (GPS CUSV00THA G02 and G07, DARW00AUS G03 and G07, 76 to 102 minutes, m -0.40 to -0.41,
  k -1, 5 to 7 stations behind each); day 130 `gc` 1 / 0 (GCGO00USA G15, 80 to 90 minutes, no station behind); day
  130 `gc3` 39 / 43; every other arm 0 / 0, the simulator included. Day 130 `gc3`, the registered question:
  DARW00AUS-G03 still becomes a tree edge at 55.5 minutes after a hold from 46.5 minutes (control from 49.5), and the
  flag still stands (table 100 to 142 minutes, m -0.436; control 92 to 162 minutes, m -0.376). GPS held share by
  hour, table 6.6, 41.6, 49.4, 50.5, 52.3, 55.5 %; control 5.9, 41.1, 48.9, 50.5, 53.0, 57.8.
- **As read.** The table does what its rows are for in the wide lane (the unheld BeiDou wide lanes far from an integer
  fall by a third to three quarters with all BeiDou), but the narrow-lane refusals do not fall, and on day 129 with
  all BeiDou the GPS family loses 5 to 11 points of held share in every hour from hour 2 (-10.0 in hour 2), the hour
  in which four GPS tree edges at DARW00AUS and CUSV00THA are flagged with a wide-lane step of -1 cycle, which the
  control does not have (a coincidence in time, not a shown cause). The registered bars K1, K3 and K4 are missed on
  four of the six observed arms; arming the table is the author's decision.

## 2026-11-24: where the GPS loss of day 129 with all BeiDou sits (the managing session's order of 04:02; observation only)

Table arm `_rap_bdc_f129_gc_t_6` against its control `_rap_bdc_f129_gc_n_6`, hours 3 to 6 from the first emitted epoch,
from the two runs' own records (`gates/gps_beidou/code_table/gps_loss_f129.py`, output `gps_loss_f129.txt`). The stop
stands; nothing here is a run.

- **Where:** not only at the stations that track BeiDou. GPS held share (held rows over all rows): the 48 stations with
  BeiDou 75.8 against 82.9 % (-7.1 points), the 10 without 69.9 against 82.3 % (-12.4). Largest losses: HOLB00CAN
  -87.1, ULAB00MNG -63.1, MAJU00MHL -47.5 (no BeiDou), GUAM00GUM -39.2, KOKV00USA -32.0 (no BeiDou), NIUM00NIU -30.1,
  GAMB00PYF -28.5, CHUR00CAN -27.7 (no BeiDou), JPLM00USA -27.6, SOLO00SLB -25.9. 32 of 58 stations lose more than
  0.5 point, 10 gain more than that.
- **What happens to the links:** 23,452 GPS link-epochs on 222 links are held in the control and not in the table arm.
  The table arm's row there: refused by the fraction test 65.8 %, no row (not a candidate at that epoch) 27.8 %,
  persistence 4.2 %, window 1.6 %, decided 0.6 %, odds 0.1 %. The trace has no released state. 130 of the 222 links
  are held or decided again by the table arm later in the window; 54 never in hours 3 to 6.
- **The floats:** at the fraction refusals the table arm's float has |frac_if| median 0.353 cycle and sigma_if median
  0.046; the control's float at its own decision of the same links had |frac_if| 0.102 and sigma_if 0.111. All
  15,420 of those refusals have a signed frac_if between +0.2 and +0.5 cycle (median +0.353), at every station and
  every satellite.
- **The same sign without the table:** every GPS float row of day 129 has a positive median signed frac_if in all four
  runs. Hours 2 to 6, control +0.15, +0.20, +0.21, +0.21, +0.17 cycle (share above +0.2: 40 to 54 %); table arm with all
  BeiDou +0.27, +0.29, +0.27, +0.26, +0.23 (58 to 71 %); hour 1 equal (+0.24, +0.23). With BDS-3 only, table and
  control agree within 0.04 cycle in every hour.
- **Receiver states** of HOLB00CAN, ULAB00MNG and MAJU00MHL, hours 2 to 4 (`network_rx_states.csv`): the GPS code
  biases (GPS_DCB, GPS_ISC_C1W) agree between the arms within 2 mm and the clocks within 3.5 cm; the BeiDou ISB
  differs at ULAB00MNG by +0.29 to +0.37 m and at HOLB00CAN by 0.01 to 0.04 m. MAJU00MHL tracks no BeiDou and loses
  47 points with these states equal.
- **What the two arms' numbers carry:** the loss is the fraction test refusing GPS links whose float sits about 0.1
  cycle further along day 129's standing positive GPS offset when all BeiDou code is weighted by the table; the
  receiver GPS code biases do not move. Why the offset grows is not shown by these numbers.

## 2026-11-24: the second fixture's "wrong" Galileo hold is two floats, not a hold (a finding about the grader)

Card FBC's readings graded the adopted fixing user on the second fixture's G + Galileo products
(`_rap_fbc_s2_ge_off`, replaying `_rap_gcb4s2_s_ge_6`; the same with the key on) with
`gates/gps_beidou/tools/pairfree_bds.py` and found 10 wrong samples: E05 against E09, L1C 01:45:00 to 01:45:30 and L5Q
01:47:00 to 01:48:00, one cycle. The managing session ordered the table (2026-11-24 04:03):
`gates/gps_beidou/fbc/wrong_e05e09_table.py`, output `fbc/grades/wrong_e05e09_table.txt`.

- **No fix was made.** At those epochs the user's trace has `ar_success` 0, `num_fixed` 0, ratio 0, the ending
  `sigma_gate` (0.098 to 0.106 m) and `n_held` 0. The two satellites' ambiguity variances are 4.3e-3 m2 on L1C and
  8.2e-3 m2 on L5Q, within 0.3 % and 0.5 % of each other; the float difference stands -0.98 to -0.94 cycle (L1C) and
  -0.83 to -0.76 cycle (L5Q) from the true integer difference (true integers E05 L1C -38, L5Q -14; E09 L1C -40,
  L5Q 29), with a stated sigma of 0.48 to 0.50 cycle. The "hold" ends when the two variances drift more than 1 %
  apart; no check and no re-fix acts. 3D error 0.20 to 0.23 m in those epochs and 0.24 to 0.31 m in the five after
  (float). No correction event on either satellite (`ev_pb`, `ev_cb`, `ev_clk` none; `pb_disc` constant, 98 and 93).
  The network run's own built-in user shows the same pair at the same minutes, graded neither (|e| up to 0.71).
- **The grader's held rule** (from `gates/variable_rate/scripts/step0_grade.py`, `sat`): a satellite is held when it
  sits at its group's smallest positive variance with at least one other satellite there, within 1 %. A held set's
  satellites share one variance (the user holds single differences), so the rule cannot tell a hold from two floats
  whose variances happen to agree. Every "neither" sample of card FBC's simulator readings is the same case (first
  fixture C14 and C25, G05 and G24, E05 and E09: `n_held` 0, no fix).
- **With the user's own held count added** (`gates/gps_beidou/fbc/pairfree_userheld.py`: the same tool, a sample held
  only when the user holds at that epoch, `n_held_by_sys` of the constellation with the key on, `n_held` with it off),
  all ten replays of card FBC read 0 wrong and 0 neither (`fbc/grades/sim_f2_truth_userheld.txt`). The registered
  counts stand beside these. Earlier user grades with the tool (this card's R4 user readings among them) may include
  such samples; their 0 wrong stands.
- **The second fixture** differs from the first in each station's `station.seed_salt` (XORed by 0x5EED0002): new
  white noise, multipath, slips and integer draws per station, the same satellites, atmosphere and biases.
- So no wrong user fix on the simulator goes on record; what goes on record is the grader's rule.
- **Accepted by the managing session** (2026-11-24, after the table): the rule for later grades with
  `pairfree_bds.py` is that its held counts by the shared smallest variance are upper bounds, and its wrong or neither
  samples are checked against the user's own held count before they are called holds. The registered numbers (this
  card's R4, card FBC's F2) stand beside the supplementary reading with the user's own held count; on card FBC's
  observed replays and F8 that reading is the judge, the registered form beside it.

## 2026-11-24: correction to "where the GPS loss of day 129 with all BeiDou sits": the signed fractions are withdrawn

The managing session could not reproduce the points "the floats" (its sign statement) and "the same sign without the
table" of that section, and found the reason: the ring-fix trace's `frac_if` is |n_if - nearest integer| (checked here:
equal in all 107,574 unheld GPS rows of the table arm, never negative). The section read that absolute value as a
signed fraction. Withdrawn, and to be read as withdrawn wherever cited: "all 15,420 of those refusals have a signed
frac_if between +0.2 and +0.5 cycle", the whole point "the same sign without the table" (a "standing positive GPS
offset" of day 129), and in "what the two arms' numbers carry" the phrase "whose float sits about 0.1 cycle further
along day 129's standing positive GPS offset". The absolute values stand: |frac_if| median 0.353 cycle at the table arm's
fraction refusals, 0.102 for the control's float at its own decision of the same links.

Recomputed with a sign (`gates/gps_beidou/code_table/gps_loss_f129_signed.py`, section G of `gps_loss_f129.txt`): d =
n_if minus a held integer n1, its fraction d - round(d) and its whole cycles apart.
- **(i)** The table arm's float at the 16,924 lost link-epochs that have a float row, minus the control's held n1 there:
  fraction median -0.224, 42.9 % positive, 91.1 % beyond 0.2 cycle; whole cycles 0 at 8,264 rows, +1 at 5,147, -1 at
  2,121, -2 at 749.
- **(ii)** The control's float in the 30 minutes before its decision of the same 222 links, minus the n1 it then held:
  10,437 rows, fraction median +0.010, 51.4 % positive.
- **(iii)** The GPS + Galileo reference of the day (`runs_irm/_rap_arm_h_f129_6`, 215 of the links held there), the same
  measure: 10,300 rows, fraction median +0.039, 56.5 % positive.
- **(iv)** Over every GPS held span starting in hours 1 to 6: table arm -0.002 (49.5 % positive), control -0.015 (46.4
  %), BDS-3-only control -0.009 (47.6 %), GPS + Galileo reference -0.005 (48.8 %).
- The managing session's own definition (every unheld GPS row, n_if minus its nearest integer, median by hour 1 to 6)
  is reproduced: table +0.00 -0.03 -0.10 -0.02 -0.04 -0.04; control -0.03 -0.03 -0.07 +0.00 -0.02 +0.02; GPS + Galileo
  reference -0.03 -0.01 -0.06 +0.03 +0.01 +0.02.
- **As read:** the GPS floats of day 129 approach their held integers from both sides in every run; there is no
  one-sided GPS offset on that day by any of these definitions. At the lost link-epochs the table arm's floats stand
  two-sided at more than 0.2 cycle from the control's integer (91 %), and at about half of them a whole cycle or more
  away. The points "where", "what happens to the links" and "receiver states" of that section are unaffected.

## 2026-11-24: how much of the user's holds this card's pair-form readings saw, and the complete check

The shared-minimum held rule of `pairfree_bds.py` also misses holds whose satellites' variances differ by more than
1 % (card FBC, section "the complete simulator check", on its branch at `user/fix-by-constellation-2026-11-23`). Every
"0 wrong" this card gives for the user's holds in the pair form (R4 on both fixtures, part 2, and the first fixture's
replays `gcb4r_asis`, `gcb4r_cov`) therefore holds for the share of the user's held epochs the rule saw: against `n_held`
of any constellation (these users record no count per constellation, so per constellation the share is lower or
equal), `gcb4r_asis` 69 %, `gcb4r_cov` 77 %, `gcb4k_s_gc_6` 77 %, `gcb4k_s_ge_6` 100 %, `gcb4s2_s_gc_6` 64 %,
`gcb4s2_s_ge_6` 100 % (`gates/gps_beidou/fbc/grades/sharedmin_coverage.txt`).

The complete check (every held single difference of the resolver's CLFRAC lines against the truth difference, the
network's integer frame solved once per run, `gates/gps_beidou/fbc/truth_clfrac.py`) on replays of these products with
the same user (started at product minute 30.5, as `gcb4r_cov`): 0 wrong and 100 % of the held epochs covered on both
fixtures, key off and on (first fixture key off BeiDou 1,828 and GPS 1,402 held samples; second fixture key off 4,176 and
3,026).

**The adopted user** (the reference's built-in user SZZ000SIM on the armed simulator products
`runs_irm/_rap_arm_h_s_6`, as it stands; a replay from the products' first epoch, equal to the built-in user hour by
hour: 0.6853, 0.0977, 0.0331, 0.0268, 0.0220, 0.0160 m), its first complete check on the simulator: Galileo 2,696 held
samples and GPS 2,868 from hour 2, all right, 0 wrong, 100 % of its held epochs covered
(`fbc/grades/truth_clfrac_t5.txt`, `truth_clfrac_keyoff_union.txt`).

## 2026-11-24: paused on the author's word

Paused on the author's word, 2026-11-24 (the managing session's message of about 07:35). **State:** the stochastic table's
BeiDou readings are stopped by their reading rule and stay stopped (no seed-2 pair, no census, no further run of the
table); the day-129 GPS-loss table and its correction (section G), the grader finding and the complete simulator check
(the adopted user included, 0 wrong) are recorded above. **Withdrawn:** nothing of this card is queued (the census of card
FBC, withdrawn at the pause, is listed in that card). **Next step:** what comes next for the table is the author's choice;
the tree-edge test's reading T6 (card TET) waits for the chain session's hand-over.

## 2026-12-27: taken up again for the full network, and the port

On the author's word of this morning for one network of GPS, Galileo and BeiDou with every signal (order `gates/week_1221/orders/full_network_1227.md` on the support drive, step 1). Plan, forecasts and steps A to F: `gates/full_network_1227/beidou/PLAN_BEIDOU.md`.

**The port.** The 34 commits of `net/gps-beidou-2026-11-22` (tip 3f99058) are not merged as they stand. Their content is taken over in three commits on the integration branch 5479a8b: the graders, the cards, and the engine's part with its tests. The simulator's part of 85ef18e and the fixture tool are on `sim/field-bed-2026-12-27` (c899f1d) and left out here.

| Piece | On the integration branch before | Now |
|---|---|---|
| `network.ring_fix.nn_families`, the near-null pair of a listed family | no | carried over, default empty |
| `network.sat_gf_bds_tgd1`, the group-delay pin of B1I/B3I | no | carried over, default off |
| the loader's warning for a constellation without signal priorities | no | carried over, no key |
| a planted wrong hold with a shift of its own for band 2 | the plant had gained the modes `to_tree` and `chord` | `delta2_cycles` works in the default mode and in `chord`, where band 2's carried entry moves by the same cycles; the loader refuses it with `to_tree`, which moves band 1 alone |
| the user's coverage rule (`model_corrections.bias_coverage_requires_apply`) | armed 2026-11-23 | nothing to do |

Mode `chord` is the plant that section "open, the monitor's own window (R4.6)" of part 2 asks for: it moves the carried ambiguity with the integers. Mode `to_tree` plants the class of the day-130 anomaly above: a wrong wide-lane integer kept as a tree edge.

**On the 2026 days BeiDou-2 plays no part.** Of its satellites C09 and C10 alone still send B1I and B3I, and CODE's orbits do not carry them (step 0).

## Results, 2026-12-27: BeiDou-3 floating beside GPS and Galileo, simulator (step A)

`runs_gec/_rap_B1_sim_6` against `runs_rF/_rap_GE15_sim_6`: today's two-system simulator file with BeiDou added as a floating system (`processing.active_systems`, its signal list, `network.second_band_admission`; BeiDou-2 left out by name on this 2024 bed), engine m1227r51, six hours. The first run of all three systems with GPS and Galileo fixed. Forecast frozen before it (`gates/full_network_1227/beidou/FORECAST_first.md`).

| | with BeiDou | without | forecast |
|---|---|---|---|
| held link-epochs right, wrong (truth audit) | 408,824, 0 | 406,710, 0 | met |
| GPS and Galileo integers that differ, free of frames | 0 of 396,782 compared | | met |
| held share, hours 3 to 6 | within 0.12 point | | met |
| held share, hour 1 | +2.4 (Galileo), +2.2 points (GPS) | | - |
| built-in receiver, median of hours 2 to 6 | 20.2 mm | 20.7 mm | met |
| built-in receiver, hour 1 | 705 mm | 647 mm | missed (10 mm) |
| satellite clocks against truth, hours 3 to 6 | BeiDou 26 to 31 mm | GPS and Galileo 15 to 21 mm | met |
| processor time | 2,252 s | 804 s: **2.8 times** | missed (at most 2.5 times) |

- Hour 1 is the receiver's own convergence; by ten minutes the two runs take turns. One start cannot tell a cost from chance.
- The chain carries a BeiDou family (L2I with L6I, 62,640 edges a band); no rank failure, no station out.
- The bed's orbits are dated through a rounded Julian date (card CTU2, section 13). Both runs share it.

**A trap for the next steps.** The list of integer pairs is part of a saved state's identity, so a state written while BeiDou floats cannot start a run that fixes BeiDou. And the truth audit counts right links as wrong on a run that starts from a saved state.

## Results, 2026-12-27: BeiDou's integers beside GPS and Galileo, simulator (step D)

`runs_gec/_rap_D1_sim_6` against step A's run above: the same arm with `C:L2I/L6I` in `network.ring_fix.pairs`, `form_configured_pairs`, `nn_families` and `network.disc_step_class_pairs`. Engine of the port (db66fb1, `gnss_processor_beidou1227b.exe`, 4c04c3d55bf96b04; with every key off its output is that of engine m1227r51). Cold start at 00:31, emitted to 02:46. IRD-5 in the form of the ring fix, for a new pair; the first run that fixes all three systems. Forecast frozen before it (`gates/full_network_1227/beidou/FORECAST_CD.md`).

| | read | forecast |
|---|---|---|
| held link-epochs right, wrong (truth audit) | 182,256 (BeiDou 63,403), 0 | met |
| BeiDou held, hours 1 and 2 | 33.0, 93.1 % | met (25 to 45, 88 to 95) |
| GPS and Galileo integers that differ from step A, free of frames | 0 of 113,692 compared | met |
| held share in hour 2 | GPS +0.86, Galileo +0.16 point | GPS missed (within 0.5), to the good side |
| built-in receiver, hour 2 | 28 mm, step A 32 mm | met |
| monitor of the pair (13, 16), named steps | 0 of BeiDou, 5 of Galileo on right links | met |
| processor time an epoch | 3 % more than step A | met (at most 15 %) |

- **The bar holds** (no wrong link, BeiDou at 88 % or more in hour 2). Hour 3 has 15 minutes and is not read.
- The built-in receiver uses the BeiDou pairs: 11.8 pairs on average from hour 2 on instead of 7.4, 9.6 held instead of 5.4. Its whole set was refused by the pair test at 3 epochs.
- 28 BeiDou satellites carry a clock; no station left the solve; no rank failure.

**Before BeiDou's integers go to an observed day** the class of the day-130 fault was planted in GPS on this bed: card [TET](TET-TREE-EDGE-TEST.md), section of 2026-12-27.

## Results, 2026-12-27: BeiDou-3 floating beside GPS and Galileo, 2026 day 146 (step A, observed)

`warm/gec_m1227r51/evseed_B1_n146` (00:00 to 03:15, saved state of 02:59:30) against `runs_rF/_rap_GE15_n146_6`, engine m1227r51. Forecast frozen before it (`FORECAST_first.md`), page `RESULT_A_n146.md`, both in `gates/full_network_1227/beidou/`.

| bar | read | |
|---|---|---|
| no GPS or Galileo integer that the phase contradicts where it differs | 0 of 178,945 compared differ | held |
| no station out that the control keeps | GUAM00GUM out from 01:50 to 03:07 | **missed** |
| built-in receiver within 3 mm in hours 2 and 3 | +0.4, +0.5 mm | held |
| every epoch emitted | 390 of 390 | held |

- **GUAM is a decision on the edge.** Rule K of the station test wants 30 % of a station's links refused for their fraction in two windows of ten minutes in a row: the control read 36.3 and 28.3 %, this run 38.2 and 31.0 %. BeiDou has no row in that count while it floats; the rows are the same in both runs, and nine readings of G06 and E31 lie on the other side of the 0.20 cycle limit. Whether BeiDou makes such decisions more frequent needs more than one run.
- **Held share:** hour 2 Galileo -1.00, GPS +0.11 point; hour 3 +0.43, +1.28 (forecast within 0.5, missed). Receiver in hour 1: 551 against 421 mm, the direction of the simulator.
- **The start from the saved state** holds all 632 links with the same integers.
- 30 BeiDou satellites with a clock; 49 of 54 stations with BeiDou.

## Results, 2026-12-27: BeiDou's integers on 2026 day 146, observed (step E, first run): bar missed

`warm/gec_beidou1227b/evseed_D1_n146`, 00:00 to 03:15, engine of the port, against the two runs of the section above. IRD-5 in the form of the ring fix, for a new pair, on observed data. Forecast frozen before it (`FORECAST_E.md`), page `RESULT_E_n146.md`, both in `gates/full_network_1227/beidou/`.

- **Held:** BeiDou at 31.9, 76.5 and 78.7 % in hours 1 to 3 (bar 70 % in hour 3); every epoch emitted; no station out; no BeiDou link at a step of the pair (13, 16); 887 of 887 links after a start from the saved state.
- **Missed:** no GPS or Galileo integer that its own phase contradicts. 276 of 178,231 compared link-epochs differ from the control, all at SYOG00ATA: G16, G30, G15, E06, E09 (and shorter G29, E27). The station's middle residual is 5 mm for 40 minutes against 1 to 2 mm in both controls.
- **How it came about:** the station's first integer was BeiDou's C34 at 00:46:30. Three minutes later E06 was held at a wrong integer. Its float drifts by one cycle in 25 minutes in every run while its stated sigma says 0.19 to 0.08 cycle; without BeiDou the tests only just refuse it at that moment. G16 and G30 followed, G30 entered the tree, and G15 and E09 were decided to agree with it. The sign test released the links one by one, and by 02:39 the right integers were back.
- **The test that would see it:** `network.ring_fix.settle_test` (card [PSF2](../slip/PSF2-HELD-MONITOR-SETTLE.md), off) reads a float's move over the ten epochs before its decision. Emulated from the files, the three first wrong decisions (C34, E06, G16) read 4.1, 3.8 and 4.2 against a limit between 3.8 and 7.6: undecided. Over up to 30 minutes the move against the stated sigmas is 7.3, 5.9 and 6.8, and 1.3 in the middle of all decisions; 2 to 3.5 % of all lie over 5. The longer time was chosen after the case was known.
- The other days wait for this.

### Added the same day: why the floats at SYOG00ATA drifted

The links of the station drift together with the mapping: one common shift plus one wet-delay change explains 91 to 98 % of it from 00:30 to 00:50, and the change is that of the network's own wet delay (172 mm at 00:20, stated sd 41; -17 mm once settled). Two things made it wrong together. The geometry-free jump test cut 224 arcs in the first 45 minutes, the most of 429 station-days, because the ionosphere flickers there (steps of 5 to 50 cm in 30 s on many satellites); these are no slips. And the station's GPS code error grows toward the horizon by 0.25 to 0.31 m per unit of mapping on all eight days (seven other cases: -0.03 to +0.07). Stations with one of the two alone are right within their sigma (REYK00ISL: 197 cuts, 15 mm).

- **The stated sigmas are sound in general:** one station-day of 429 stands out at 30 minutes, this one.
- **`network.cycle_slip.gf_arc_jump_hybrid_m` 4, adopted 2026-12-27, removes the cause:** 4 cuts, wet delay -10 mm at 00:20 (rerun G). The run above stood on rerun F's settings and is repeated.
- **The wrong tree edge (G30, 01:22) was never released.** The sign test released the links that disagreed with it; from 02:19 on all GPS links of the station lie one cycle lower together, a consistent frame. The wrong state lasted 90 minutes. The same as with the planted edge of card [TET](TET-TREE-EDGE-TEST.md), here without a jump.

Page: `gates/full_network_1227/beidou/drift/WHY_THE_FLOAT_DRIFTS.md`.

### Added the same day: BeiDou's integers left rule K of the station test blind

In the same run rule K read no station in any of its 19 windows; with BeiDou floating it began to read. It asks first that the median station have no link refused for its fraction in a window (`stationVerdictNetworkFit`), and with BeiDou's links counted that never held: 0 of 19 windows as built, 15 with GPS and Galileo alone, 10 without C24. So "no station out" above says nothing about GUAM00GUM. On the simulator, where BeiDou's links are clean, the rule read as usual.

C24 stands off by the same 0.41 to 0.45 cycle at about 20 stations at a time and is held at 1 % of its links. One link, NYA200NOR, ties it to the tree from the first epoch to the end. The lock alarm (`network.ring_fix.lock_alarm`, not armed in this run) is made for that; the key that moves such an edge (`network.ring_fix.reattach`) is off.

**Before BeiDou's integers are adopted, rule K has to be replaced or its readiness condition changed.** verdict-up has read both runs (`gates/ruleK_1227/PAPER_RULE_K.md`). Counting each constellation by itself was tried and taken back: each count has too few links. What works at the desk, without a readiness condition, is all links together, each weighed by the rate of its own constellation at the other stations: on day 146 with BeiDou's integers it asks for GUAM00GUM, LCK400IND and SGOC00LKA, as in the control, and in the first run for SYOG00ATA from 01:00 on, the station that held links one cycle off. Its price: 42 questions for 28 on the eight field days; a question only starts a receiver at the station.

## Results, 2026-12-27: step E repeated on the settings adopted that day: bar held

`runs_gec/_rap_E2_n146_3`, 00:00 to 03:00, against rerun G's two systems (`runs_rG/_rap_GE16_n146_6`). Forecast frozen before it (`FORECAST_E2.md`), page `RESULT_E2_n146.md`, both in `gates/full_network_1227/beidou/`.

| | read | bar |
|---|---|---|
| GPS and Galileo integers that differ, free of frames | 0 of 164,967 compared | none that its phase contradicts: held |
| BeiDou held, hours 1, 2, 3 | 32.7, 75.0, 74.0 % | 70 in hour 3: held (forecast 75 to 88, missed) |
| held share in hour 3 against the control | GPS +0.35, Galileo -0.21 point | |
| built-in receiver, hours 2 and 3 | +1.3, +5.5 mm | |
| stations out | none | rule K read 0 of 17 windows, so this says little |

- SYOG00ATA holds the control's integers, its first at 00:22:30 (there at 00:23:00).
- The lock alarm names C24 (+0.41 cycle at about 20 stations, 00:48 to the end), C25 (+0.47, from 01:28) and G04, which the control has too. Without C24 and C25 BeiDou would be held at 84.8 % in hour 3.
- The built-in receiver's common fix was refused by the ratio at 37 of 240 epochs from 01:00 on, in the control at none.
- **Open before an adoption:** rule K with BeiDou's links; a wrong link in the tree (card [TET](TET-TREE-EDGE-TEST.md)); C24 and C25; the other days.

## Results, 2026-12-27: step D again on the new simulator set: bar held

`runs_gec/_rap_D2_newbed_2`: the set whose orbits are dated right (`sim_sets/simnet60_field_24h`), from midnight, two hours, on the settings adopted that day, with step D's BeiDou settings, against the same start with two systems (`runs_newbed/_rap_GE16_mid`). Forecast frozen before it (`gates/full_network_1227/beidou/newbed/FORECAST_D2.md`).

| | read | forecast |
|---|---|---|
| held link-epochs right, wrong (truth audit) | 158,853 (BeiDou 54,425), 0 | met |
| BeiDou held, hours 1 and 2 | 37.0, 92.9 % | met (25 to 45, 88 to 95) |
| GPS and Galileo integers that differ, free of frames | 0 of 94,938 compared | met |
| held share in hour 2 against two systems | GPS +0.30, Galileo +2.17 points | Galileo missed (within 1), to the good side |
| built-in receiver, hour 2 | 25 mm against 43 | missed (within 10), to the good side |
| stations out; rule K; lock alarm | none; it began to read after an hour; no satellite named | met |

On the simulator BeiDou's links are clean, and there rule K reads with them; on the observed day 146 it did not. The receiver is one start of one receiver: a sign, no proof of a gain.

## Results, 2026-12-27: step B, twelve receivers of GPS and Galileo on the network with BeiDou's integers: bar held

Rerun G's receivers of day 146, 01:00 to 03:00, once on rerun G's two-system products and once on step E's second run (`runs_gec/_rap_E2_n146_3`). The receivers do not use BeiDou. Forecast frozen before it (`gates/full_network_1227/beidou/FORECAST_B2.md`); runs `runs_gec/_rap_B2L_146_*`.

| | read | bar or forecast |
|---|---|---|
| middle of the changes from 02:00 on | +0.10 mm | within 3 mm: held (forecast within 1: met) |
| worst receiver | +0.7 mm (CIBG, CEDU, ARHT) | none over 1 cm: held |
| best | POHN 74.1 to 48.5 mm, KOKB 24.9 to 17.1, WUH2 26.8 to 23.9 | |
| first lasting hold | sooner by over 2 minutes at one (POHN, 25.5 to 20.5), later at none | met |

One start each on one day: that nothing is lost is shown by all twelve, the gain at three Pacific and Chinese receivers is a sign only.

## Results, 2026-12-27: step E on days 143 and 144 of 2026: bar held

The settings of day 146's second run, 00:00 to 03:15, against rerun G's two-system networks. Forecast frozen before the runs (`gates/full_network_1227/beidou/FORECAST_days.md`); page `RESULT_days.md` there; runs `warm/gec_beidou1227b/evseed_E2_<day>`. Days 145 and 147 are still to be run.

| | day 143 | day 144 | forecast |
|---|---|---|---|
| GPS and Galileo integers that differ, free of frames | 0 of 187,802 | 0 of 185,560 | met |
| BeiDou held, hours 1, 2, 3 | 30.5, 82.6, 82.1 % | 33.1, 77.6, 79.8 % | met (70 to 85 in hour 3) |
| held share in hour 3 against two systems | GPS +0.67, Galileo +0.21 points | +0.48, +0.17 | met (within 1) |
| built-in receiver, hours 2 and 3 | +4.9, +13.1 mm | +1.6, +4.9 mm | day 143 missed (within 10) |
| stations out | none | none | met |
| windows rule K of the station test read | 6 of 19 | 11 of 19 | missed (none), to the good side |
| satellites off for all stations (lock alarm) | C37, 91 minutes | C23, 120 minutes | met |

- **The receiver.** It uses BeiDou too. On day 143 its fix is refused at every epoch of hours 2 and 3 (a low ratio, or the fraction of a pair), where it is fixed at every epoch without BeiDou. That is step F, the receiver's side.
- **Rule K.** It read nothing on day 146; here it reads part of the time. How much it sees depends on the day.
- **For the station test:** no tree link named by the sign statistic at 15, no station with more than 4 sign releases in 90 minutes. One held link stands over 8 mm for 33 minutes (SGOC00LKA C08, day 144).

### Added the same day: the settle test does not mend step E's first run

`network.ring_fix.settle_test` (card PSF2) alone on step E's first settings (`runs_gec/_rap_S1_n146_3`): at SYOG00ATA the same links are decided at the same epochs with the same integers, and the same 276 link-epochs differ from two systems. The test compares a float's movement over 5 minutes with the other candidates'; this station's floats drift over 30 minutes and more. It held back 19 links in the network. Two of them, at SYOG, were right and were not decided again in the run. Page `RESULT_S1.md`.

## Results, 2026-12-27: step E on days 145 and 147 of 2026: bar held

As on days 143 and 144, same forecast (`gates/full_network_1227/beidou/RESULT_days_145_147.md`). With day 146 the bar is held on all five days: 0 of 907,792 GPS and Galileo integers differ.

| | day 145 | day 147 | forecast |
|---|---|---|---|
| GPS and Galileo integers that differ, free of frames | 0 of 184,212 | 0 of 185,251 | met |
| BeiDou held, hours 1, 2, 3 | 35.6, 78.8, 81.7 % | 35.0, 85.6, 83.1 % | met (70 to 85 in hour 3) |
| held share in hour 3 against two systems | GPS +0.19, Galileo +0.24 points | +0.42, -0.08 | met (within 1) |
| built-in receiver, hours 2 and 3 | -5.2, -0.1 mm | -13.7, +1.4 mm | day 147 missed (within 10), to the good side |
| stations out | none | none | met |
| windows rule K of the station test read | 0 of 19 | 13 of 19 | met; missed, to the good side |

- **For the station test:** GUAM00GUM has 9 sign releases in 90 minutes on day 147. SGOC00LKA C08 is held for about half an hour at a middle residual of 9 to 14 mm on days 144, 145 and 147, always to the same side.
- **A start from a state saved with BeiDou's integers** holds every link of the cold run with the same integers on all four days.

## Results, 2026-12-27: BeiDou satellites that are off for every station

Desk work on the five days, no run (`gates/full_network_1227/beidou/locked/LOCKED_SATELLITES.md`).

| Day | Satellite, common fraction (cycle) | Share of the BeiDou links not held after hour 1 | First tree link |
|---|---|---|---|
| 143 | C37, +0.30 to +0.22 | 30 % | NYA200NOR at 30 degrees |
| 144 | C23, +0.49 to +0.37 | 30 % | NYA200NOR at 25 |
| 145 | C25, +0.39 to +0.38 | 33 % | NYA200NOR at 18 |
| 146 | C24, +0.46 to +0.42; C25, +0.42 to +0.48 | 42 % | NYA200NOR at 17; PALM00ATA at 29 |
| 147 | none | | |

- **Likely cause:** the first tree link is a low one, while other stations see the satellite at 65 to 75 degrees, and its first error stays in the satellite's level as long as the link is kept. The evidence is thin: 5 of 37 low BeiDou links kept 90 minutes went wrong, 1 of 34 higher ones. GPS has one such case, G04 on day 146.
- **The receiver on day 143** loses its fix by C37 alone (userside's replays): C37 is its BeiDou reference satellite, and one held link is enough to flag it as integer while 17 of 18 stations refuse it.
- **Two keys exist, both off:** `network.phase_datum_eq34_highest_first` (card HFT), which would hang a satellite on its highest link, in test with BeiDou; and `network.ring_fix.reattach`, parked by the author, which by replay would move C23, C24 and C25, but not C37.

## Results, 2026-12-27: the highest-link tree, the integer flag, C08 at low latitudes

- **The tree from the highest links** (card [HFT](HFT-HIGHEST-LINK-TREE.md), section 12): the satellites that were off are held again on days 144 and 146, no integer differs, and nothing is wrong on the simulator. The bar is missed on one line (BeiDou +3.15 points in hour 2 of day 146, 5 asked). Off.
- **A stricter integer flag, on paper only** (`gates/full_network_1227/beidou/flag/DESIGN_FLAG.md`): the odds of the held links cannot carry it, since each was decided at a million to one or better. Proposed is a test of the links that refuse, at 1 in 1,000 against the other satellites' rate at the same epoch. Replayed on five days it takes every flag of C37, C23, C24 and C25 and 0.07 to 0.21 % of the others. The level was chosen with these days in view.
- **C08 at low latitudes** (`gates/full_network_1227/beidou/sgoc/WHY_SGOC.md`): SGOC00LKA, DARW00AUS, COCO00AUS and MAJU00MHL often leave C08 open at 0.2 to 0.4 cycle, on low links. No other integer is shown, and most European stations that see C08 hold it. The second-order ionosphere is ruled out by size (0.03 to 0.05 cycle) and by sign. Cause open.

## 2026-12-28: continued in part 4

[Part 4](GCB-GPS-BEIDOU-REFERENCE-part4.md): eight whole days on the cluster (rule 4: this file approaches 60 KB).
