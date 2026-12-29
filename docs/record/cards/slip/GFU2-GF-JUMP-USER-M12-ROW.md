# GFU2: the user GF jump test, the engine row at m 12 and the null of "slip-like" (continuation of card GFU)

**STATUS**

- **id:** GFU2
- **topic:** slip
- **status:** closed
- **summary:** Continuation of card [GFU](GFU-GF-JUMP-USER.md) at the 60 KB bar. The engine row at m 12, level 1e-3,
  pre-registered in card GFU (section "2026-12-04 (00:40)") with its rule before the runs, was run on the same engine
  (`gnss_processor_gfu8.exe`, key `estimation.cycle_slip.gf_jump_m` = 12): 16 truth-bed arms and the 85 starts. The bed
  passes. The 85 starts fail conditions (b), (c) and (e). At 143_utqi m 12 holds a (1,1) offset between two groups of
  satellites from 05:10 (734 link-epochs differing from the reference, the user's 3D error 8.2 cm median against 2.8
  cm). By the rule m 8 stands and the form is closed: m = 8 at level 1e-3, the exact law, the MW floor. Also the null of
  "slip-like" (offline): of the null law's own flags the classifier calls 15 to 52 % slip-like, by elevation class.
- **dates in the text:** 2026-12-04 (00:40 to 01:20).
- **knobs / posture:** `estimation.cycle_slip.gf_jump_m` = 8 armed 2026-12-04 in the GPS-only lineage only (the
  author's "Yes, arm it"; ledger ARMED; loader default 0); the GPS + Galileo files armed 2026-12-06; frozen and BeiDou lineages unarmed. The
  user reference row is `agu3_r5j` on m1204r5 (section "2026-12-04: armed in the GPS-only lineage").
- **code:** no code change. Card GFU's branch `qc/gfu-user-gf-jump-2026-12-03` (worktree
  `D:/GnssProcessorSupport/worktrees/gfu`); engine `gnss_processor_gfu8.exe` (the sources of 2682f96 and 7a4e9b6).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gfu12r_*` (truth bed, on `_rap_usd_s_6`, products identical to
  `_rap_sb1203_m1203r3_s_6`), `_rap_gfu12_<doy>_<site>` (the 85 starts). Scripts and outputs:
  `D:/GnssProcessorSupport/gates/gfu/m12/` (`make_m12r.sh`, `make_m12.sh`, `queue_m12.sh`, `heldset.py`,
  `paired_spread.py`, `slip_null.py`; `bed_*.txt`, `set_gfu12.txt`, `pair_gfu8_gfu12.txt`, `hold_cost_gfu8_gfu12.txt`,
  `paired_spread.txt`, `paired_gfu8_gfu12.txt`, `slip_null.txt`).
- **source:** the managing session's order of 2026-12-04 00:30 (`local_b007c645`): the level ruled at 1e-3, "one more
  engine row is ordered (m 12, no build)", its frame for the rule (a) to (e), and item 5, the null of "slip-like".

**Outcome.** m 12 does not replace m 8. On the truth bed it equals m 8 (18 of 18 single-carrier slips, (1,1) 8 of 9, 3
flags on the clean file, 0 wrong held, the pivot arms unchanged) and on the field it catches the one jump m 8 lets
through (146_wuh2 G25 05:37:30). But at 143_utqi it holds integers the reference does not have, offset by (1,1) between
two groups of satellites for 50 minutes, its tail grows (epochs above 20 cm 199 against 157, 99th percentile 19.8
against 17.4 cm) and the holds it loses cost 2.4 cm in the median. The form of record is m = 8 at 1e-3. Armed at 8 in
the GPS-only reference files on 2026-12-04 (merge round 7); a user start made from the regenerated reference equals
`agu3_r5j` at five of five starts.
Armed in the GPS + Galileo files on 2026-12-06. Closed 2026-12-28.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 2026-12-04 (01:20): the m 12 row against its rule

Every arm is the m 8 arm with only the key changed (12; `arm.json` differs from the `gfu8` arm in that line only). All
101 runs exit 0.

**Verdict by condition** (the rule as written in card GFU before the runs):

| condition | m 12 | bound | met |
|---|---|---|---|
| (a) single-carrier slips caught | 18 of 18 | 18 of 18 | yes |
| (a) (1,1) slips caught | 8 of 9 (G23 05:25:00 missed, as at m 8) | at least 8 | yes |
| (a) flags on the clean file | 3 (04:51:30 G28, 05:30:30 G28, 05:32:00 G24) | within 8 | yes |
| (a) wrong held, resolver's held set | 0 in every key-12 arm | 0 | yes |
| (a) pivot arms: 3D max 30 min / at end / wrong held | 3.5 / 2.3 cm / 0 in all four | 3.5 / 2.3 / 0 | yes |
| (b) held integers differing from `agu3_rpbx` | 734 link-epochs, 143_utqi from 05:10:00 | 0 | **no** |
| (b) wrong-looking holds (grader's rule) | 1 (144_wuh2 04:11:30) | at most 1 | yes |
| (c) epochs above 20 cm / above 50 cm | 199 / 0 | 157 / 0 | **no** |
| (c) all-epoch 99 % | 19.8 cm | 17.4 cm | **no** |
| (d) 146_wuh2 G25 05:37:30 flagged | yes, p 1.8e-4, pair (+4,+4) | flagged | yes |
| (e) settled 3D, pooled median, minus m 8 | +0.06 cm (2.54 against 2.48) | +0.28 | yes |
| (e) minutes to 5 cm, pooled median, minus m 8 | +1.3 min (58.5 against 57.2) | +4.5 | yes |
| (e) all-epoch median minus m 8 | 0.00 cm | +0.08 | yes |
| (e) all-epoch 90 % minus m 8 | +0.40 cm (8.6 against 8.2) | +0.38 | **no** |
| (e) class "hold in gfu8 only": m 12 minus m 8 | +2.39 cm (5.4 against 3.0) | +0.94 | **no** |

(The (e) values are the observed values of `paired_spread.py gfu8 gfu12`; the rounded tool outputs are in
`pair_gfu8_gfu12.txt` and `hold_cost_gfu8_gfu12.txt`.) By the rule m 8 stands, and that closes the form.

**143_utqi, the differing integers.** From 05:10:00 to the end (05:59:30), 100 epochs, the m 12 user holds every
double difference between {G06, G07, G09, G11} and {G26, G29, G31} one cycle off on both carriers against the
reference (dN1 -1, dN2 -1; `g2_integrity.py --one`): a (1,1) offset between two groups, which moves GF by 5.4 cm and the
wide lane not at all. The m 8 user holds nothing in that hour, so it does not count in m 8's comparison. The 3D error
of the hour against the station's known position: reference 2.8 cm median and 4.4 cm at 90 %, m 12 8.2 and 12.1 cm
(holding at every epoch), m 8 4.8 and 10.2 cm (holding at none). The reference's integers are the ones consistent with
the position; m 12's are wrong. The arm's flags that morning (19, most of them G25 at 10 to 22 degrees with GF steps of
4 to 32 cm) reset the arcs the reference's fixes were built on; which reset let the (1,1) group offset in is not traced
here.

**The 85 starts** (`set_gfu12.txt`, against `agu3_rpbx` and against `gfu8`):

| | `gfu12` | `gfu8` | `agu3_rpbx` |
|---|---|---|---|
| settled 3D (median) | 2.54 cm | 2.48 cm | 2.40 cm |
| to 10 cm / to 5 cm (median) | 44.0 / 58.5 min | 41.5 / 57.2 min | 40.8 / 55.0 min |
| first hold (median) | 63.0 min | 63.0 min | 59.5 min |
| hold share after minute 60, pooled | 76.8 % | 76.3 % | 78.2 % |
| held integers differing | 734 against `agu3_rpbx` (143_utqi); 0 of 221,447 against `gfu8` | 0 | |
| GF flags | 1,035 | 759 | |
| on held satellites (slip-like + tail) | 64 (58 + 6) | 56 (42 + 14) | |
| held again (median, 10 % to 90 %); not held again | 7.0 min (5.0 to 15.1); 15 | 8.5 min (5.5 to 29.0); 15 | |
| catches of the 11 | 8 | 7 | |
| of the 7 felt in `agu3_rpbx`, still felt | none (146_wuh2 G25 05:39:30, not felt in the reference, is felt) | 1 | |

The engine's flag count (1,035) sits below the offline port's (1,196), as at m 8 (759 against 892).

**Hold cost by epoch class, `gfu8` (A) against `gfu12` (B)** (`hold_cost.py gfu8 gfu12`, 20,399 epochs after minute
60):

| class | epochs | A median / 90 % | B median / 90 % |
|---|---|---|---|
| hold in both | 14,927 (73.2 %) | 2.2 / 6.2 cm | 2.2 / 6.3 cm |
| hold in A only | 630 (3.1 %) | 3.0 / 8.3 cm | 5.4 / 12.2 cm |
| hold in B only | 745 (3.7 %) | 4.0 / 6.8 cm | 2.5 / 7.7 cm |
| hold in neither | 4,097 (20.1 %) | 6.2 / 12.7 cm | 6.1 / 13.3 cm |
| all epochs: 50 / 90 / 99 % | | 2.7 / 8.2 / 17.4 cm | 2.7 / 8.6 / 19.8 cm |
| epochs above 20 cm / above 50 cm | | 157 / 0 | 199 / 0 |

Against the reference (`agu3_rpbx` against `gfu12`): hold in both 15,065, in the reference only 885 (2.5 against 3.2 cm
median), in `gfu12` only 607 (5.2 against 2.4 cm); all epochs 2.8 / 8.6 / 22.1 against 2.7 / 8.6 / 19.8 cm; above 50 cm 39
against 0.

## 2026-12-04 (01:20): the null of "slip-like" (offline)

**The null of "slip-like"** (offline, `gates/gfu/m12/slip_null.py`, output `slip_null.txt`). Some pair of the grid
explains almost any small GF step, so a slip-like flag is not by itself evidence of a slip. Read here: of the flags the
null law itself produces, the share the classifier calls slip-like. The configurations are the own-form tests (both
terms on their own scales, m = 8) of the 17 starts of day 146 under the chosen form. Per elevation class, 40 of them are
drawn; each gets 200,000 draws of the null law (each term its scale times a Student t with 8 degrees of freedom). The
flagged draws are the top 1e-3 by the joint statistic: for a fixed configuration the exact p falls as the statistic
rises, so this set is the engine's flag set at level 1e-3.

| class | GF / MW scale (median) | null flags slip-like | expected per 1,000 tests under the null: slip-like + tail | field, m 8 at 1e-3 (85 starts): slip-like + tail per 1,000 |
|---|---|---|---|---|
| 10-20 deg | 0.89 cm / 82 cm | 52 % | 0.52 + 0.48 | 7.31 + 1.07 |
| 20-30 deg | 0.65 / 51 | 44 % | 0.44 + 0.56 | 1.86 + 0.45 |
| 30-50 deg | 0.43 / 36 | 37 % | 0.37 + 0.63 | 1.19 + 0.19 |
| 50-90 deg | 0.24 / 24 | 15 % | 0.15 + 0.85 | 1.41 + 0.10 |

Read for the field's rates. If the field's flags were draws of the null law, the tail flags would outnumber the
slip-like ones at every elevation above 20 degrees. The opposite holds. Above 30 degrees the tail runs at 0.10 to 0.19
per 1,000 against 0.63 to 0.85 expected: below the null law, so the own scale is conservative there and the test's real
null rate is under its level. The slip-like flags run at 1.2 to 1.4 per 1,000 against 0.15 to 0.37. The rate of
1.4 to 1.5 per 1,000 above 30 degrees, against a level of 1, is therefore not a null law that is too loose: about one
test in 1,000 there (1.0 to 1.3 per 1,000 beyond the null's slip-like share) is a step that matches an integer pair,
a real small slip or a phase disturbance shaped like one. At 10 to 20 degrees the 8.4 per 1,000
are 14 times the null's slip-like rate. Without truth on the field, the truth bed's clean file is the one null
measured in the engine (2 flags in 2,929 tests); a field flag classed slip-like is not proven a slip, only far more
often than the null law makes one.

## 2026-12-04: armed in the GPS-only lineage

**Decision.** The author's words, typed in the managing session at about 07:25 in answer to "Arm the jump test in the
GPS-only reference user?": "Yes, arm it". Merge round 7 on `int/2026-12-01` (from 1d4c5c2), at the managing session's
order: `estimation.cycle_slip.gf_jump_m` = 8 (m = 8, the exact null law, level 1e-3) pinned in the manifest entries
`golden_field_gps_refound` and `golden_sim_gps_refound`; the 2026 day files `golden_field_gps_n143..n147_refound`
inherit it from the field file. Ledger row ARMED, golden "8 (GPS-only lineage)", the same form as the earlier GPS-only
user pins (`estimation.innovation_identification`); no exception is needed in the other lineages (an ARMED row is not a
recommended verdict for the generator). The GPS + Galileo reference files, the frozen lineages and the BeiDou lineage
are not regenerated in this round. Loader default unchanged (0).

**The grades of record** (the ledger note, each number read in its card): settled 2.40 to 2.48 cm; to 10 cm 40.8 to
41.5 min; to 5 cm 55.0 to 57.2 min (71 to 74 starts reach it); 99th percentile of all epochs after minute 60 22.1 to
17.4 cm; epochs above 20 cm 253 to 157, above 50 cm 39 to 0 (card GFU, `agu3_rpbx` against `gfu8`; card IAT section 7,
`agu3_r4c` identical to `agu3_rpbx` and `agu3_r4j` to `gfu8` at 85 of 85); wrong-looking holds 2 to 1 (card IAT section
7 and `wrong_holds.py`: 145_wuh2 minute 158.5 removed, 144_wuh2 minute 71.5 in both; card GFU's own table lists 3 for
the control, counting the 144_wuh2 05:23:30 jump as well); short spikes above 30 cm after minute 60 2 to 0 (146_wuh2
05:37:30 and 147_wuh2 05:29:00; the managing session's `spikes.py`, re-computed here); hold share after minute 60 95.0 to
86.7 % median, 78.2 to 76.3 % pooled (card SPP section of 05:26). `agu3_r5j` (m1204r5) equals `agu3_r4j` (m1204r4) in
both user traces by sha256 at 85 of 85 starts (card SPP).

**Open, in the ledger note.** The hold-share cost is bookkeeping of the search reference: 463 of the 831 epochs held in
the control and not with the key lie in whole-set gaps after the search reference is reset or moved to an unheld
satellite, with the position over them 1.8 / 4.6 cm against 1.8 / 4.0 cm (median / 90th percentile; card HRT sections 5
and 5a). It is gone with `estimation.ambiguity_resolution.search_includes_pivot` (median 100.0 %, card SPP), which stays
off for its wrong first fix at 146_wuh2. The reference rule that moves onto a just-reset satellite is registered (card
HRT section 5a); nothing is built.

**Proof, no build** (engine `gnss_processor_m1204r5.exe`, sha256[:16] bc21b8f6ac863c28; one ticket at priority 05;
scripts and records `D:/GnssProcessorSupport/gates/merge_1204r7/`, `r7_proof.py`, `b.jsonl`, `c.jsonl`):

- The seven regenerated GPS-only files differ from their 1d4c5c2 versions in `estimation.cycle_slip.gf_jump_m` (unset
  to 8) and in three lines of the generator's own text (date, ledger hash, pins or base hash) only.
- Five user starts made from the regenerated day file with only the start's own keys (station, replay products, start
  offset, durations, threads, elevation mask, resolver logging, parse cache) taken from the `agu3_r5j` arm: each arm
  equals the `agu3_r5j` arm in every key but the output path. Run on m1204r5: `closed_loop_trace.csv` and
  `closed_loop_sat_trace.csv` identical by sha256 and every file of `logs/` identical under card BLD's mask, with no
  non-log file differing by raw bytes, at 146_wuh2, 144_wuh2, 145_arht, 143_wtzz and 147_dav1.
- The identity set `_rap_m1202_{s,n146,u146}_r7` (`gates/merge_1202/runs`), made from the regenerated
  `golden_sim_gps_refound` and `golden_field_gps_n146_refound` with card BLD's run keys; each arm differs from the
  m1204r5 set's arm in the key alone. Products and `network_ring_fix.csv` identical; every network trace identical, the
  non-log files that differ by raw bytes being timing and run-identity fields only (`network_datum_graph.csv` column `ms`,
  `network_run_summary.csv` `loop_ms` and `ms_per_epoch`, `network_service_health.csv` `ms_per_epoch_window`,
  `network_live.jsonl`, `network_run_manifest.json`). The built-in user's files did not move: its test ran (1,806,
  1,878 and 1,267 tests in s, n146 and u146) and flagged nothing in these 2 h and 1.5 h windows, so `closed_loop_trace.csv`
  and `closed_loop_sat_trace.csv` are byte-identical to the m1204r5 set. The logs gain two lines per run: the
  configuration's "User geometry-free jump test ARMED" line and the test's run-end line. These runs are the identity
  reference from round 8 on. Note: the u146 arm, as `compare_ticket.py` makes it, replays through
  `network.closed_loop.replay_products_path` (`_rap_bld_n146_off/products.txt`); the top-level
  `network.replay_products_path` the script adds is not read by the loader, so both sides of every u146 pair so far
  replay the same products.
