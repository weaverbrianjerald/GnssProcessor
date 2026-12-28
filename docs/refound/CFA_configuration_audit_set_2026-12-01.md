# CFA: the configuration and code-organisation audit set of 2026-11-18, consolidated

**STATUS**

- **id:** CFA
- **topic:** config-ledger
- **status:** open
- **summary:** One card in place of six cards of the post-reset program of 2026-11-18 on how a configuration reaches the engines and how the code that reads it is organised: what a configuration asks against what is in effect (CFG), a run-start table and a split of the network loader (CRT), the decision paper on eleven configuration rulings (CRP), report lines that count without naming (CNN), the include fan-out of the configuration and run-state headers (HDR) and the phase map of the network setup function (NSM). Two items were built from them (CNN rows 1, 2 and 4; the configuration member dump and its tests), both in main; the rest are designs and decisions for the author. The six cards are in the record, unchanged.
- **dates:** 2026-11-18 to 2026-11-21 (the replaced cards); consolidated 2026-12-01; the table of settings in effect and one reader of the navigation file, 2026-12-27
- **source:** the replaced cards (section 5), each commit they name checked as an ancestor of main 98a05f7, the ledger `docs/CONFIG_promotion_ledger.json`, `config/golden/golden_manifest.json` and the reference files `config/golden/golden_{field,sim,field_bds}_refound.json` read on 2026-12-01; extraction notes `D:/GnssProcessorSupport/gates/cards_consolidate/digest_config.md`.

**Outcome.** The loaders read 1,104 distinct keys at 1,243 sites and take 1,417 further decisions, 393 of them with no log line; neither loader checks unknown keys and no run-start line prints a value asked beside the value in effect. At the held-out station four values differ from the file (the signal rule, the no-bias code weight, the bias age gate, the ionosphere request with no supply), and every graded user ran with them. Three keys set in every reference file are read by no loader line and are still there. Built and in main: the named chain and ring-fix rows (067027b) and the member dump with its tests (76b1944). Built 2026-12-27 for round 54: the start prints each setting whose value in effect is not the one asked for, and the setup reads the navigation file once (last section). The other designs wait for the author.

> Results are appended TO THIS FILE, below the text, under dated headings. Each replaced card still takes results in the record.

---

## 1. What is true now

1. **Asked against in effect.** At the held-out station the derived user configuration replaces the signal rule (Count) and the no-bias code weight (1.0 by 100), arms the bias age gate when unset and keeps the network ionosphere request with no supply; the same derivation runs in replay, so every graded user run carries these values (300 of 300 graded runs ask at least four replaced values; CFG Outcome, CRP section 3). The derived configuration (`deriveClosedLoopConsumerConfig`, `applyNetworkConsumerCouplings` in `GnssConfigLoadNetwork.cpp`) still has no log line (CFG section 1.1; file read 2026-12-01).
2. **Three keys nothing reads.** `network.redundancy_census` (true), `network.max_duration_s` (21600) and `network.min_stations` (10) are set in all three reference files (field, simulator, BeiDou), have no ledger row and are read by no loader line; the manifest's `unset` lists are empty, so the generator keeps them (CFG V1 to V3; CRP section 1).
3. **The ionosphere request.** `network.closed_loop.consume_network_iono` is true in all three reference files while its ledger row is KEEP_OFF (default false) and no supply exists (CFG V4; CRP section 2).
4. **No unknown-key check.** No `processing.strict_config`, `processing.config_key_check` or `ConfigDecision` exists in `src`, `include`, `tests` or `scripts` (git grep, 2026-12-01). The network loader is one file of 14,633 lines (14,340 at `7fb0737`); `ApplicationNetworkSetup.cpp` is one file of 1,983 lines; `GnssConfig.hpp` has 10,966 lines.
5. **Header fan-out.** An edit to `GnssConfig.hpp` or `GnssConfigTypes.hpp` rebuilds about 557 to 567 of about 721 translation units; an edit to most network headers rebuilds about 217, because `RunContext.hpp` pulls in 216 headers. These are include-graph counts; every count after a proposed change is a simulation and every compile-second figure is unconfirmed (HDR Outcome and corrections). No step of the split is built.
6. **The setup function.** `Application::networkSetup_` falls into 18 phases, an 8-part station lambda and 10 further phases. The coverage gates are tallied over the parse span, not the processing window, and count the held-out station and the stations the tier-2 rule drops later (read from the code, not run; NSM Outcome and corrections). No step of the split is built.
7. **Built from the set, in main.** Commit `067027b` (2026-11-19, branch `chain/line-a-2026-11-19`) names the links behind the chain and ring-fix counts (CNN rows 1, 2 and 4) with `include/network/diag/BoundedTally.hpp` (the first ten keys, then "and N more") and the suite `ChainNamedRows`; log text only, six 2 h controls identical in products and traces (CNN, section "2026-11-21"). Commit `76b1944` (2026-11-19) adds the configuration member dump (`tests/support/gen_config_dump.py`) and the asked-against-in-effect suites; each skipped case names a defect and passes once the derivation announces its replacement or lets the request stand (12 skips remain in the derived suite).
8. **The Galileo election on the adopted configuration.** On DOY 147 (first 2 h, `_rap_la1n_n147`), GPS and Galileo were elected per signal at 0 of 240 constellation-epochs; the older chain configuration without the single Galileo network elected Galileo per signal at all 240 (CNN, section "2026-11-21").
9. **Two rulings settled by later work.** `model_corrections.bias_coverage_requires_apply` is ARMED and true in the field and simulator reference files since 2026-11-23 (card NBF); whether the 29 + 29 replays CRP asked for were run first is not recorded here. `network.closed_loop.ar_wl_only` is false in those files, the graded value CRP asked to carry (ledger PARAM, default true).

## 2. What is armed, and where

Read on 2026-12-01 ("all three" = the field, simulator and BeiDou reference files).

| Key | Ledger | Reference files | Card |
| --- | --- | --- | --- |
| `network.redundancy_census`, `network.max_duration_s`, `network.min_stations` | no row | true, 21600, 10 in all three; read by nothing | CFG 1, CRT 4, CRP 1 |
| `network.closed_loop.consume_network_iono` | KEEP_OFF | true in all three | CFG 2, CRP 2 |
| `processing.canonical_signal_rule` | RECOMMEND_SCOPED | "priority" in all three; replaced by Count at the held-out station | CFG 3, CRP 4 |
| `estimation.no_bia_code_downweight` | no row | 1.0 in all three; 100 in effect at the held-out station | CFG 3 |
| `model_corrections.bias_coverage_requires_apply` | ARMED | true in field and simulator; absent in BeiDou | CRP 6 |
| `network.closed_loop.ar_wl_only` | PARAM | false in field and simulator; absent in BeiDou | CRP 13 |
| `network.phase_datum_eq34_family_pairs` | UNVALIDATED | absent | CFG 7, CNN |
| `network.cb_kaula_sigma_m` | PARAM | 3.0 in all three with `cb_kaula_prior` off | CRP 10 |
| `processing.strict_config`, `processing.config_key_check`, `network.closed_loop.signal_rule` | no row | absent (not built) | CRT, CRP 4 and 7 |

## 3. What is open: the decisions put to the author

One line per item, numbered as in the replaced card, in the form its corrections section left it. "Open" means no ruling or build is recorded.

**CFG** (CFG, "Decisions for the author")

1. Delete the three unread keys from the base configuration and regenerate, or give them meaning. Open (still in all three files).
2. Set `consume_network_iono` false through the manifest, or keep it. Open.
3. Keep the held-out station's pins as derived posture and announce them (step C1), or let the file's values stand. Open (the derivation has no log line).
4. A strict flag for unknown keys and requests with no effect (step C3), and its default. Open.
5. Retire, or give a reader to, each no-reader key of CFG section 4.3 (step C4). Open.
6. One policy for a dependent key set without its master switch (rule R8). Open.
7. The Galileo pair family: list `network.phase_datum_eq34_family_pairs`, or add a per-constellation line where a requested pair family falls back. The line was built (067027b) and the adopted run shows no fallback on DOY 147; the first alternative is not done.
8. Partial fixing in the user engine, ruled off, is accepted and run: refuse, warn or leave. Open.
9. The order of `network.service_mode` (move the profile before the validations, or re-validate after it). Open; no reference file sets it.
10. User-engine keys spelled `network.*`: parse them in every mode or warn. Open.
11. `estimate_ifb` at the held-out station: confirm the inherited true is the graded posture and correct the comment or the derivation. CRP section 3 shows it was graded with the inherited true; no ruling or comment change is recorded.

Plan steps C1 to C10 (CFG section 6): none built; the member-dump tool the steps need exists (76b1944).

**CRT** (CRT, "Decisions for the author", and the order questions of section 6.2)

1. The alias column: a warning period recording `alias_used`, then removal, or drop it at step S3.
2. The closed list of reason codes, and whether 93 run-time fallbacks outside the loaders get a code.
3. Which forcings are declared `designed`, including the `estimate_ifb` and `promote_sat_code_bias` writes of the same block.
4. The two unread keys: remove through the manifest, or declare them RETIRED.
5. The posture report's verdict from the value in effect, and whether replay and the Python module print it.
6. Whether the 48 silent single-key replacements print a line.
7. One refusal mechanism (throw at 189 sites and error plus `return false` at 85 in the network loader), or both.
8. Order rulings (profile after the validators; posture position): recorded, not changed.
9. Size target: about 2,000 lines per concern file and 150 lines per function, or another bar.
10. `logs/config_decisions.jsonl` for modes without a network manifest, or the log block only.
11. A ledger grouping column on key rows, or none.
12. The convention change of section 5.5 (a new plain key is a member, its getter and one table row); a recorder class and a befriended loader conflict with the rule of plain value types and tables. Same question as HDR decision 1.

All open, with the seven order questions of section 6.2. Steps H1, S1 to S9 and H2 are not built.

**CRP** (CRP, the eleven rulings and its closing list of 13 decisions; every recommendation is the paper's, the rulings the author's)

1. Unset the three unread keys in the manifest. Open.
2. Unset `consume_network_iono` in the primary entries. Open.
3. Declare the derived pins as graded posture, print asked beside in effect, then name each; no value change without a paired replay. Open.
4. The signal rule by design: correct the comments and add `network.closed_loop.signal_rule` (default count); option C only as its own ruling. Open.
5. Keep the float reference user and name it "float under the same refloat rule" in every grade. Open.
6. `bias_coverage_requires_apply`: replays, then arm. Armed 2026-11-23 under card NBF.
7. Warn by default; strict on unknown keys as opt-in `processing.config_key_check`. Open.
8. Aliases: a warning period, then removal. Open.
9. No-reader keys: correct the echoes, retire the never-set keys and the knob `prires_s0g_redun`, keep four by design. Open.
10. Dependent without master: a uniform warning from a declared ledger column, the ring fix keeps refusing, one refusal mechanism. Open.
11. Ledger rows for the 24 network leaf keys, and the ionosphere-weighting elevation cutoff to PARAM. Open (no rows added).
12. What "identical" means for log order, decided with the exact-resume paper (card XRS, now in card [CAS](CAS_chain_audit_set_2026-12-01.md)). Open.
13. Carry `network.closed_loop.ar_wl_only` false, the graded value. In effect in the field and simulator files.

**CNN** (CNN, "Decisions for the author" and plan steps L1 to L8)

1. Rows 1, 2 and 4 to the chain cleanup as reported. Built (067027b).
2. Scope of the row 3 run-start table (every key off its loader default, or only keys not RECOMMEND_ON plus every key whose requested and resolved values differ). Open.
3. The bound on named entities per line. Built as ten in `BoundedTally.hpp`; no ruling recorded.
4. Whether the log-only steps may add counter members to the run context. Open.
5. Whether row 9 (user SSR zero branches, which are gated) belongs here or to the real-time queue. Open.
6. Whether resume rows 21 to 24 fold into the saved-state work. Open.

Steps L4 to L8 are open; owed: a whole day of the adopted configuration read for the per-constellation line.

**HDR** (HDR, "Decisions for the author" and steps 1 to 10)

1. Where a network key lives: a member of `NetworkConfig` read through `getNetworkConfig()`, in place of the private member and getter of `CLAUDE.md`; without it step 10 saves nothing. Open.
2. Box the real-time and cycle-slip structs, and give the ring-fix, closed-loop and slip-QC structs their own indirection inside `NetworkConfig`. Open.
3. Start with step 1 (`GnssConfigFwd.hpp`) now. Open.
4. Order relative to the chain cleanup (now complete; card CAS). Open.
5. A lint rule against regrowth of leaf headers. Open.

**NSM** (NSM, "Decisions for the author" and steps 1 to 9)

1. Builder shape before `NetworkRun` exists: builders over `NetworkSetupResult&`, or construct `NetworkRun` earlier. Open.
2. Coverage gates over the processing window (or a causal running form), default off with a ledger row. Open.
3. The held-out station out of the coverage tally, and the tally before or after the tier-2 exclusion. Open.
4. One navigation reader, and where it lives. Open.
5. One return-code convention for setup failures and one owner of the closed-loop off state. Open.
6. Log the remaining silent changes (Galileo health mask fallback, pivot IF-TD skip, the dropped CLK half). Open.
7. `orbit_ref` "CoM" under `brdc_rts`: whether broadcast orbits need another declaration. Open.

## 4. Owed items named by the cards

- CRP section 10: night runs only on a ruling (a paired user replay with the pins removed or named; the rebuilt float reference user, 105 replays); code changes owed on a ruling (retired keys into `RetiredConfigKeys`, readers, the derivation reporting its own rows, the strict flag, the named signal-rule key, comment corrections, the misspelled gate keys of `config/_rtseam_sbf_bssd.json`).
- CFG section 4.4: the 588 silent rows below the verifier's cut remain unverified.
- CRT section 7: a same-build member dump over `config/` per step, 2 h reference runs after S6 and S8, strict mode tried against the reference files before it is offered.
- HDR section 5: full Debug and Release builds, a symbol comparison and same-build reference comparisons after the steps that move code.
- NSM section 9: per-step same-build comparisons of the reference files, a run-length check of the coverage gates and a held-out on/off check.

## 5. The replaced cards

Each moved, whole and unchanged in its text, into `docs/record/refound/` in the commit that filed this card; its STATUS reads `superseded`.

| Card | File | What it holds |
| --- | --- | --- |
| CFG | [CFG_asked_vs_in_effect_2026-11-18.md](../record/refound/CFG_asked_vs_in_effect_2026-11-18.md) | Every configuration key, asked against in effect, at the network, the held-out station and in replay; plan steps C1 to C10. |
| CRT | [CRT_run_start_table_2026-11-18.md](../record/refound/CRT_run_start_table_2026-11-18.md) | One record per configuration decision, the run-start table, the strict mode and the network loader split into twelve concern files. |
| CRP | [CRP_config_rulings_paper_2026-11-19.md](../record/refound/CRP_config_rulings_paper_2026-11-19.md) | The decision paper: eleven configuration and user-posture rulings with evidence and cost. |
| CNN | [CNN_counted_not_named_2026-11-18.md](../record/refound/CNN_counted_not_named_2026-11-18.md) | 30 report lines that count without naming, each with a log-only fix; rows 1, 2 and 4 built. |
| HDR | [HDR_header_fanout_2026-11-18.md](../record/refound/HDR_header_fanout_2026-11-18.md) | The include fan-out of the configuration and run-state headers, a split design and its steps. |
| NSM | [NSM_network_setup_phase_map_2026-11-18.md](../record/refound/NSM_network_setup_phase_map_2026-11-18.md) | The phase map of `Application::networkSetup_` and a nine-step identical-output split. |

Related: the configuration ledger and its page [topics/config-ledger.md](../topics/config-ledger.md); card [CAS](CAS_chain_audit_set_2026-12-01.md) (the chain cleanup these cards waited on).

## 2026-12-27: asked beside in effect at the start, one reader of the navigation file, one way to stop

Built on the managing session's small rulings 37 and 46 (branch `refactor/setup-nav-once-2026-12-27`, for round 54, no key). They answer decision 3 of CRP in its first half (print asked beside in effect) and decisions 4 and 5 of NSM in part.

**The table.** The start prints each setting whose value in effect is not the one the file asks for: after the load, at the network's built-in user, and at a live user with the network-consumer profile (`config/SettingsInEffect.hpp`). The pairs of a setting and its member are generated from the loader's source by `scripts/gen_settings_in_effect.py`, which `scripts/ledger_render.py --check` keeps up to date: 1,169 settings. On the field reference file the loader replaces 9 and the built-in user 18.

- **Followed are** settings stored as they are read. The ones parsed into another type are not: `network.apriori_source`, `network.ambiguity_vehicle`, the signal rule and its station list, the channel mode. `--left` lists them.
- **Not in the table either:** what a part of the network decides later for itself (`NetworkKnobs`).
- **Never printed:** passwords, account names, credential paths, addresses. A host given as `user:password@host` was printed by 23 log calls of the loader, the live user, the stream lanes and the clients; they print the host alone now (`logging/HostForLog.hpp`).
- **Unit cases that had been skipped** because no line named a replaced value: 9 of 12 at the held-out station and 3 of 11 at the network are checks now.

**The setup.** The broadcast navigation file is parsed once for all stages (`networkSetupNavRecords`) in place of up to three times. The two phase-family stages that threw log the same text and return 1, as the others do. A table that a helper below a stage refuses still throws, and `Application::run` logs it. The owner of the closed-loop off state (decision 5, second half) is as it was.

**Proof** (`gates/refactor_monoliths_2026-12-21/r54/`, engine of `trial/r54-refactor-1227`, which also holds three other branches of the round).

- **Unit cases:** 167 test files, 2,295 passed, 21 skipped, 1 failed. The failed case gave its streamed file no transport, so the loader refused it before the stage under test; mended, it passes.
- **Runs.** Seven pairs against round 53's engine (`r54/read54.py`): starts of 30 minutes from saved states (two systems on 2026 days 145 and 146, GPS alone on day 143, the simulator, three systems), the Oregon network with a planted earthquake, and a real-time file with a login in its hosts. Products equal to the byte in the six that write them; the table's lines are the only new ones from this branch.
- **The login pair:** `user:password@127.0.0.1` stands in three lines of round 53's log and in none of the new one, which names the host in the same three.
- **The 15 setup arms** and two refusals of the phase-family stages: exit codes, products and tables equal in all 17. The two refusals print the same text and one line more, the closing line about exact symmetrization, as every other refusal does. A state written and started from, a live user, a user of the record and three starting files: tables equal, no line lost.
- **Second reader** (from the code alone): the setup holds; the table was refuted in one corner, the login inside a host, and had one false row in nine starting files (`velocity_q`, the earlier name of `acceleration_psd_q`). Both are mended, as are four untrue comments.
