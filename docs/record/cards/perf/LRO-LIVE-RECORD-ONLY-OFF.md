# LRO: a live network without the traces and counts that only record

**STATUS**

- **id:** LRO
- **topic:** perf
- **status:** closed
- **summary:** The live network's overlay file switches off 24 traces and counts that write or count and change no product (26 in the first proof; two stay on). The product keeps its bytes on the record's 19 networks, through planted events and after a restart, and an epoch is 26.5 ms shorter at 4 threads.
- **dates in the text:** 2026-12-31
- **knobs / posture:** 24 keys of `network`, set to false in the `write` half of `config/live/live_producer.json` alone. The reference files, the ledger's verdicts and the record's traces stay as they are.
- **code:** none of the engine's; `config/live/live_producer.json`, applied by `scripts/live_posture.py`.
- **run dirs:** `D:/GnssProcessorSupport/runs_p2b/`, `D:/GnssProcessorSupport/runs_p2b2/`, `D:/GnssProcessorSupport/runs_r68s1/`; the cluster's pages `D:/GnssProcessorSupport/gates/cluster_drop/done/p2b_*` and `p2b2_*`.
- **source:** the author's ruling of 2026-12-31 (section 1); the order `D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2b_live_record_only_off.md` and, for the list of 24, `orders/p2b2_list24.md` beside it.

**Outcome.** The first proof (26 keys off) kept every product byte and missed the bar on the kept instruments. The managing session then ruled that two keys stay on: `block_baarda_corroborate`, without which a kept alarm reports a false word, and `trace_topology`, which names the stations a network takes out. The overlay switches off the other 24. Their losses in kept outputs are named in the overlay: eight columns of the epoch status, the `CHAIN` rows and the verdict of a returning code signal. Proven on 2026-12-31: the product keeps its bytes on the record's 19 networks, on seven further arms with events and after a restart, and the kept outputs differ in the named content alone. On a quiet machine the 24 keys save 26.5 ms an epoch at 4 threads (7.5 %). Closed: taken into round 68.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The ruling

The question put to the author on 2026-12-31: "May a live network's file switch off the 26 record-only traces and counts?", with this beside it: the live network's file alone, not the reference files and not the record; everything that acts on the product stays on; kept too are the live record, epoch status, manifest, events, the congruence screen, one post-fit trace and six alarms; the loss is that after an incident the detailed traces come back only by a replay of the kept observations through the reference file.

His answer: **"Yes, drop the 26"**.

## 2. What is switched off, and what stays

| | keys of `network` |
|---|---|
| off: 19 traces | `adm_trace`, `trace_amb_state`, `trace_chain_datum`, `trace_consumer_sat`, `trace_dd_fractional`, `trace_estimability`, `trace_flag_rates`, `trace_ionosphere`, `trace_phase_anchor`, `trace_postfit_keyed`, `trace_postfit_rows`, `trace_rx_states`, `trace_sat_bias_states`, `trace_slip_events`, `trace_slip_raw`, `trace_station_residuals`, `trace_topology`, `trace_windup_arcs`, `trace_zwd` |
| off: 7 counts | `block_baarda_corroborate`, `mdb`, `datum_graph_census`, `prior_residual_census`, `prior_residual_corroborate`, `prior_residual_global_sigma0`, `carry_vce` |
| kept, never set by the overlay | `trace_live_record`, `trace_epoch_status`, `write_run_manifest`, `trace_events`, `congruence_screen`, `trace_postfit_sigma0`, and the alarms `block_baarda`, `block_baarda_estimable`, `ring_fix.nn_monitor`, `band_identity.trace`, `rhs_attrib_on_trip`, `trace_station_pd_null` |

`python scripts/live_posture.py show --net <network arm>` prints each key with its reason. A scout run of two hours on 2026 day 146 at 4 threads took 347 ms an epoch with the 26 off and 377 ms as armed.

## 3. The bars, written before any run

| | bar | passes when |
|---|---|---|
| L1 | the record's 18 networks and the simulator's stop, the 26 off against none off | 19 of 19 products equal to the byte, every run exit 0 |
| L2 | the kept instruments say the same | `network_events` equal but for the kinds a switched-off instrument writes; the rows of the six alarms, of the congruence screen and of the post-fit trace equal; the live record equal but for fields a switched-off count feeds. A changed verdict, flag or count of a kept alarm fails the bar |
| L3 | the end-to-end simulator day (a faulty station, an earthquake at three stations, a creep, two stops), the end-to-end observed day (2026 day 145), and three hours each of the simulator and of 2026 day 146 with planted cycle slips | every product equal to the byte, with at least 20 `T1_gf_jump` events on both sides of each arm with planted slips |
| L4 | the service's own start on 2026 day 146: 30 minutes cold, then 30 minutes from the saved state, with the overlay as committed and as before | both products equal to the byte. Printed without a bar: the new overlay started from the old one's saved state |
| L5 | tools and scope | the selftest, `show` and the documentation's checks pass, and no other file changes |

A product byte unlike in any leg stops the piece: the key is found by halving the list and named with the first unlike epoch and column.

## Results, 2026-12-31

Engine d12f4f1 on both sides; the settings read from the overlay as committed in 6d56a96. The cluster's pages: `D:/GnssProcessorSupport/gates/cluster_drop/done/p2b_L1/page.md` and `p2b_L3/page.md`. The comparison of the kept instruments: `kept.py`, with its output `L2_cluster.txt` and `L2_this_pc.txt`, in `D:/GnssProcessorSupport/gates/week_1228/phase2/p2b/`.

| | read | verdict |
|---|---|---|
| L1 | 19 of 19 products equal, every run exit 0 | met |
| L2 | see below | **missed** |
| L3 | 4 of 4 products equal; `T1_gf_jump` 40 and 40 on the simulator, 113 and 113 on day 146; the jump test names all 40 planted links in each | met |
| L4 | cold start equal; each resumed from its own saved state equal. Without a bar: the new overlay starts from the old one's saved state, and its product is equal | met |
| L5 | the selftest, `show` (26 keys with their reasons) and `docs_record.py verify` pass; three files changed | met |

**What the kept instruments say (L2), over the four arms of L3:**

| instrument | equal | unlike |
|---|---|---|
| `block_baarda`, `block_baarda_estimable` | the blocks found, their epochs, statistics, scale and size: every row, and 32 of 38 columns of the table | the word `corrob=` reads `no_evidence` in 18,241 rows that had `raw_flat` or `raw_stepped`; the six columns `c_hi_noev` to `c_lo_step`; one line of the run's end for each constellation |
| `ring_fix.nn_monitor` | 245, 547, 24 and 57 rows | none |
| congruence screen, post-fit trace, `network_vcf`, `network_ring_fix`, `network_station_position` | all | none |
| epoch status | the 60 columns left | eight columns of `prior_residual_census` and `prior_residual_global_sigma0` are absent |
| other kept rows of `network_events` | 67,750 | 2 on day 145: the `CB_PIN` row of a returning code signal reads `untested` for `kept` |
| live record (this PC: three hours with slips, and both halves of L4) | all other fields | `ev` (the same rows gone, the same word changed) and `wall_ms`, a time |

`band_identity.trace`, `rhs_attrib_on_trip` and `trace_station_pd_null` wrote no row on either side, so their equality is not shown by these runs.

**Kinds of rows gone:** `PRIORRES`, `MDB`, `DATUMGRAPH`, `CHAIN` (written under `trace_chain_datum`, not foreseen) and those of `TOPOLOGY` written under `trace_topology`.

**What a running service loses besides the tables.**

- `sta_out`, `sta_barred`, `sta_asked`, `sta_adopted`, `sta_returned` and their like are `TOPOLOGY` rows. Without them the epoch status says how many stations are suspect or out, not which; the names come in the log at the run's end.
- The `CB_PIN` verdict comes from `prior_residual_census`, read at `src/core/network/solve/Sbasis.cpp:2594`. It goes into the row, its counts and the run-end line; no step of the solve reads it.
- `network_run_summary.csv` is written under `trace_flag_rates` and goes with it.

Not shown: the live record on the cluster's arms, since its tables are brought back as `.csv` alone; a restart later than the first half hour.

## Ruling on the first proof, 2026-12-31: 24 keys, two stay on

**The first proof** (26 keys off, the section above): L1, L3, L4 and L5 passed. L2 was missed and stays a miss: the word `corrob=` of the kept alarm `block_baarda` read `no_evidence` in 18,241 rows that had `raw_flat` or `raw_stepped`, and two `CB_PIN` rows read `untested` for `kept`.

**A second reader** traced the 26 keys in the code (`D:/GnssProcessorSupport/gates/week_1228/phase2/reports/p2b_reader_01.md`): 22 only record, 4 feed a kept output, none acts on the product, the solve, the carry or a response.

**The managing session's ruling** (2026-12-31 15:36, in the author's absence; the order `orders/p2b2_list24.md`):

- `block_baarda_corroborate` and `trace_topology` stay on, as the base has them. Without the first, a kept alarm carries a false word. The second names the stations and columns a network asks, bars, takes out, adopts and takes back, in the events and in the live record, and keeps its ledger in the saved state.
- The other 24 go off. Named losses: the `CB_PIN` row reads `untested` in its verdict, statistic and threshold, and five `prires_*` columns leave the epoch status (`prior_residual_census`); `sigma0_global`, `prior_tension_ratio` and `s0g_flags` leave it too (`prior_residual_global_sigma0`); the `CHAIN` rows go with `trace_chain_datum`; `network_run_summary.csv` goes with `trace_flag_rates`.

**Two conditions, stated in the overlay's reasons.** `trace_postfit_keyed` and `trace_postfit_rows` only record while `trace_postfit_sigma0` is on: any of the three arms the pass that feeds rule V of the station verdict. `carry_vce` only records while `carry_vce_apply` is off.

**The bars of the new proof**, written 2026-12-31 15:36 before any run of the 24:

| | bar | passes when |
|---|---|---|
| M1 | the record's 18 networks and the simulator's stop, the 24 off against none off | 19 of 19 products equal to the byte, every run exit 0 |
| M2 | the kept outputs on every arm of M3 | `network_events` equal row for row but for the kinds `CHAIN`, `MDB`, `PRIORRES` and `DATUMGRAPH`, gone, and the verdict, statistic and threshold of `CB_PIN` rows; every `TOPOLOGY` and `BLOCKBAARDA` row and every column of `network_block_baarda` equal; `network_congruence`, the post-fit sigma0, `network_ring_fix`, `network_station_position` and the near-null monitor's rows equal; `network_epoch_status` equal but for its eight columns, gone. Anything else unlike fails the bar |
| M3 | the two end-to-end days, three hours each of the simulator and of 2026 day 146 with newly drawn slips, 2024 day 129 (six hours), one Oregon day | every product equal to the byte, with at least 20 `T1_gf_jump` events on both sides of each arm with planted slips |
| M4 | the service's own start: 30 minutes cold, then 30 minutes from the saved state | products equal to the byte; the live record equal but for the fields named in the frozen forecast |
| M5 | tools and scope | as L5, with 24 keys in `show` |

## Results of the 24 keys, 2026-12-31

Engine d12f4f1 on both sides; the settings read from the overlay as committed in 10369b7. The cluster's pages: `D:/GnssProcessorSupport/gates/cluster_drop/done/p2b2_M1/page.md`, `p2b2_M3a/page.md` and `p2b2_M3b/page.md`. The forecast, the comparison `kept2.py` and its outputs `M2_a.txt`, `M2_b.txt` and `M4_this_pc.txt`: `D:/GnssProcessorSupport/gates/week_1228/phase2/p2b2/`.

| | read | verdict |
|---|---|---|
| M1 | 19 of 19 products equal, every run exit 0 | met |
| M2 | nothing unlike beyond the named differences on all seven arms | met |
| M3 | 7 of 7 products equal; `T1_gf_jump` 40 and 40 on the simulator, 113 and 113 on day 146; the jump test names all 40 planted links in each | met |
| M4 | cold start equal; each resumed from its own saved state equal; the live record differs in `ev` and `wall_ms` alone. Without a bar: the new overlay starts from the old one's saved state, and its product is equal | met |
| M5 | the selftest, `show` (24 keys with their reasons) and `docs_record.py verify` pass; three files changed | met |

**The kept outputs (M2), over the seven arms:** the end-to-end simulator day, the end-to-end observed day (2026 day 145), the simulator and day 146 with slips, 2024 day 129, Oregon day 309 with moved stations, 2026 day 155.

- `network_events`: 118,930 kept rows a side, in the same order, 118,928 equal whole. Among them 2,685 `TOPOLOGY`, 26,980 `BLOCKBAARDA` and 1,104 near-null rows. The two others are `CB_PIN` rows of E32 on day 145, which read `untested` for `kept` and leave the threshold blank. The same row is unlike on three of the 19 networks of M1.
- `network_block_baarda`, `network_congruence`, `network_vcf`, `network_ring_fix`, `network_station_position`: equal to the byte.
- `network_epoch_status`: eight columns gone, as named; every other column equal, the post-fit sigma0 among them (it has no table of its own).
- `band_identity.trace` wrote 8 rows and `trace_station_pd_null` 1 on day 155, 2 on Oregon day 309: equal on both sides.

Not shown: `rhs_attrib_on_trip` wrote nothing on either side of any case; the live record was compared on day 146 alone (30 minutes cold, 30 minutes resumed); a restart later than the first half hour; the gain in time with the 24.

## The gain, and round 68, 2026-12-31

**The gain**, which had no bar. 2026 day 146, the second hour, 4 threads, on `cn-n-3` held whole, three runs a list against two of the control (352.0 ms an epoch). Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_01.md`, section D.

| keys off | an epoch shorter by |
|---|---|
| the 24 of the overlay | 26.5 ms (7.5 %) |
| all 26 of the first proof | 27.8 ms |

The two keys that stay on, `block_baarda_corroborate` and `trace_topology`, cost 1.2 ms together, all in the frame diagnostics. The products were equal to the control's in 3 of 3 runs of each list. The gain was not measured together with that of card [JTS](JTS-JUMP-TEST-BY-STATION.md).

**In round 68,** joined with card JTS at 0ab3813, on Windows (`D:/GnssProcessorSupport/gates/merge_r68/item3.txt`): 2026 day 146, 30 minutes cold and 30 minutes resumed. The product with this overlay equals the one with the overlay before it, to the byte, in both halves, and the engine of record (round 67) gives the same two products. Against the reference file with no overlay at all the product holds 60 `Z` records more and their declaration in three header lines, as it did before this card (`network.emit_epoch_end`); every other line is equal.

Not shown still: `rhs_attrib_on_trip`, which wrote nothing in any case; the live record beyond day 146; a restart later than the first half hour.
