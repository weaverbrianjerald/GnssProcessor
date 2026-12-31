# LRO: a live network without the traces and counts that only record

**STATUS**

- **id:** LRO
- **topic:** perf
- **status:** open
- **summary:** The live network's overlay file switches off 26 traces and counts that write or count and change no product. The proof asks for the same product, byte for byte, on the record's 19 networks, through planted events and after a restart.
- **dates in the text:** 2026-12-31
- **knobs / posture:** 26 keys of `network`, set to false in the `write` half of `config/live/live_producer.json` alone. The reference files, the ledger's verdicts and the record's traces stay as they are.
- **code:** none of the engine's; `config/live/live_producer.json`, applied by `scripts/live_posture.py`.
- **run dirs:** `D:/GnssProcessorSupport/runs_p2b/`; the cluster's pages `D:/GnssProcessorSupport/gates/cluster_drop/done/p2b_*`.
- **source:** the author's ruling of 2026-12-31 (section 1); the order `D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2b_live_record_only_off.md`.

**Outcome.** Proven for the product on 2026-12-31: without the 26 keys it is the same bytes on the record's 19 networks, through planted faults, earthquakes, stops and slips, and after a restart. The bar on the kept instruments is missed. The rows of the block test, a kept alarm, lose their word on the raw slip evidence, and a returning code signal's row says "untested" where it said "kept" or "moved". No find, statistic or count of finds changes. A running network also no longer names the station it takes out. Open: whether these losses are accepted.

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
