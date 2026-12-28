# SCA: the correction-stream and user-reaction audit set of 2026-11-18, consolidated

**STATUS**

- **id:** SCA
- **topic:** wire-contract
- **status:** open
- **summary:** One card in place of four cards (six files) of the post-reset program of 2026-11-18 on the correction stream and how the user engine reacts to it: the stream read as a contract (CSC, two files, with the replay fixes built from it), the decision paper on its rulings with the contract body (SRP, two files), the user engine's 28 reactions to stream events (URE) and the design of a per-decision trace of user integer fixing (UHT). The stream replay fixes are in main; the reference files arm the serialized counters and the integer-flag veto through other rulings; the paper's rulings, URE's fix steps and the trace wait for the author. The sibling audit UFA stays open on its own. The four cards are in the record, unchanged.
- **dates:** 2026-11-18 to 2026-11-21 (the replaced cards); consolidated 2026-12-01; an open row of 2026-12-22 (section 6)
- **source:** the replaced cards (section 5), each commit they name checked as an ancestor of main 98a05f7, the ledger `docs/CONFIG_promotion_ledger.json`, `config/golden/golden_manifest.json` and the reference files `config/golden/golden_{field,sim}_refound.json` read on 2026-12-01, and a search of `src/` for the code facts of section 1; extraction notes `D:/GnssProcessorSupport/gates/cards_consolidate/digest_stream.md`.

**Outcome.** The stream's two integer flags and three discontinuity counters have many writers and few readers. A held user integer is released only by a counter step, a hold-generation change or a generation-id change, never by a flag falling; `wide_lane_integer` has no reader in the engine. The users follow the network's counters only because the counters are serialized (the replay's own recompute disagrees at 33 to 41 % of epochs), which the reference files arm since 2026-11-19. The replay fixes built from the contract read are in main. Of the user's 28 reactions, the generation change is the least instrumented. The rulings and fix steps wait for the author.

> Results are appended TO THIS FILE, below the text, under dated headings. Each replaced card still takes results in the record.

---

## 1. What is true now

1. **Flags and counters.** A phase-bias record carries two integer flags (`signal_integer`, `wide_lane_integer`) with eight writers in five files, and the stream carries three discontinuity counters (phase, code, clock). A held user integer is released only by a counter step, a hold-generation change or a generation-id change, never by a flag falling (CSC Outcome and its correction 2). `wide_lane_integer` is still stamped `held_family ? 1 : 0` in `src/core/network/ar/RingFix.cpp` and has no reader in the engine code; scripts read it. The only resolver gate on `signal_integer` is behind `network.require_signal_integer_for_ar`.
2. **On the adopted files** (DOY 143 to 147, eight product files): no flag falls without a counter step, `wide_lane_integer` is 1 on every record, member records equal their identities, and 48 to 60 flagged keys per day vanish while flagged and fall only at their return (SRP section 1 and its independent check).
3. **The users follow the file's counters.** Every one of the 210 five-day users replays the network's product file, and the replay's own counter recompute disagrees with the file at 33 to 41 % of epochs (5,407 of 14,400). The users follow the network's counters because `network.serialize_disc_counters` is armed; that shows they follow them, not that they are right (wrong holds at combined-mode users on four of five days; SRP correction 1). Without serialized counters the reader writes no warning.
4. **The replay fixes are in main.** Built from the contract read (CSC part 2, branch `stream/fix-2026-11-19`, merged as `7826c1a`): `0829abd` makes the stream replay emit once with the file's counters, declares `pbhold=<1|2|3>` in the legend, lets the E and R records ignore unknown `key=value` and lists every record and key in the header grammar; `1443d82` reads the Galileo E1-E5a and E1-E5b group delays from SBF, records `reinflate_isb` after its test (`reinflate_isb_skipped` otherwise) and has the carry and translate paths call `noteFreshnessFlip_`. On nine real product files the stores are identical byte for byte against the base; three 2 h users are identical apart from the replay lines.
5. **The user's reactions.** URE tabulates 28 user-engine reactions to stream events with both edges. The phase-bias hold refloat, the freshness flip and the ephemeris jump carry counters, identities and engine tests at both edges; the generation change has a warning line, no counter, no engine test and partial scope. Code-bias discontinuities, flips and declared level steps leave held integers in place; an undecided ephemeris change is unanswered; a standalone user applies biases of any age. The users of 2026-11-18 fixed integers (ar_mode 1), so these gaps concern users in use (URE corrections).
6. **The user's hold.** Under ar_mode 1 the hold is the `josephPseudoUpdate` write-back at `hold_variance`; `holdAmbiguities` returns at once unless ar_mode is 3; the hold check is skipped silently in at least five cases; the runner-up of the integer search is computed and discarded (UHT, after its corrections). The per-decision trace `estimation.ambiguity_resolution.trace_decisions` is not built.
7. **Responses built later by other cards.** Card [USC](../record/cards/user-ar/USC-USER-SATELLITE-WITHOUT-RECORD.md) (a satellite without its stream record; `network.closed_loop.drop_unrecorded`, `drop_unrecorded_phase_bias`) and card [CBG](../record/cards/user-ar/CBG-USER-CODE-BIAS-GAP.md) (a code signal without its bias; `network.closed_loop.code_bias_gap_response` full) are armed in the reference files; card NBF armed `model_corrections.bias_coverage_requires_apply`, the answer to URE decision 1.

## 2. What is armed, and where

Read on 2026-12-01 from the ledger and from `golden_field_refound.json` and `golden_sim_refound.json` (the same value in both).

| Key | Ledger | Reference files | Card |
| --- | --- | --- | --- |
| `network.serialize_disc_counters` | RECOMMEND_SCOPED | true (since 2026-11-19, card IRM) | CSC 7, SRP D7 |
| `network.require_signal_integer_for_ar` | ARMED | true (since 2026-11-19, card IRM) | CSC 5 |
| `network.emit_pb_hold`, `network.emit_pb_hold_phase_clock` | RECOMMEND_SCOPED | false | CSC 3, SRP D3 |
| `network.ring_fix.settled_flags`, `unsettled_steps`, `unsettled_steps_unheld` | RECOMMEND_SCOPED | true | CSC 4 |
| `network.disc_phase_visible` | UNVALIDATED | absent | CSC 9 |
| `network.closed_loop.ar_mode` | PARAM | 1 | URE, UHT |
| `model_corrections.bias_coverage_requires_apply` | ARMED | true (since 2026-11-23, card NBF) | URE 1 |
| `network.closed_loop.drop_unrecorded`, `drop_unrecorded_phase_bias` | ARMED | true (card USC) | URE G8 |
| `network.emit_wire_chain_tokens`, `estimation.ambiguity_resolution.trace_decisions` and URE's proposed `processing.*` keys | no row | absent (not built) | SRP D8, UHT, URE |

The frozen lineages and the BeiDou lineage keep the phase-bias hold on and the counters' manifest exception (`config/golden/golden_manifest.json`).

## 3. What is open: the decisions put to the author

One line per item, numbered as in the replaced card, in the form its corrections left it.

**CSC** (CSC, "Decisions for the author")

1. One owner per flag rule: one function that sets both flags and emits the counter step every fall needs. Open (the eight writers stand).
2. `wide_lane_integer`: keep it with a reader and a definition, or retire it. Open.
3. The hold with the ring fix: refuse `network.emit_pb_hold` with `ring_fix.settled_flags` in the loader, or let the user's hold path honour a counter step on a key whose flag is down. The reference files run the hold off since 2026-11-19; no loader refusal exists. Partly.
4. Settled flags without unsettled steps: make one imply the other, or step the counter on every fall. Open (both are true in the reference files).
5. The veto key's two ledger statements, and declaring the settled flags on the stream. The ledger text was annotated and the key is true in the reference files; no stream key and no profile rule exist. Partly.
6. Whether a counter step on a key whose flag is down is a reset under the carry and translate paths (both off in the reference files). Open.
7. The file contract: carry the setter-armed rules as stream keys, or serialize the counters outside service mode. The counters are serialized in the reference files; the format text does not state the limit. Partly.
8. `cmp=`: write it, or drop it from the observe gate. Open (`network.emit_wire_chain_tokens` does not exist).
9. Whether the ring-fix configuration arms `network.disc_phase_visible`. Open.
10. One owner of the format description, brought to the code. The legend and header grammar were corrected (`0829abd`); the owner is not chosen and the draft contract card CSD (in SRP part 2) is not filed. Partly.

Owed by CSC part 2: the run-end print of the disagreement classes (a caller edit in `ApplicationConsumerReplay.cpp`), the test `RealtimeTailNeverChecksACodeBiasPinOnlyChange`, the skipped `TranslateFlipNeedsItsOwnCountAndRecord`, and the result of the night set of 21 DOY 146 users on two engines (specified, result not recorded).

**SRP** (SRP, "Decisions for the author"; each recommendation is the paper's)

1. D1: one emitter function owns both flags and the step (recommended), with its count inside it. Open.
2. D2: retire `wide_lane_integer` in the same change. Open.
3. D3: refuse the hold with the settled flags in the loader and remove it from the posture's gap list. Partly (the hold is off in the reference files).
4. D7: arm `network.serialize_disc_counters` through the manifest, keep the loader default off, state the limit in the format text, optionally warn on a file without counters. Armed in the reference files by card IRM (not recorded as a ruling on D7); the format text and the warning are not done.
5. D8: write `cmp=` behind `network.emit_wire_chain_tokens`, after D1. Open.
6. D10: a new reference page for the format, seeded from the contract body. Open.
7. Item 10: Galileo combined-mode users (L1X, L5X) keep declared copies of the pilot records (recommended), no term or record of their own until a differenced code-residual trace and the rank check of the native family exist (card CAS, NSF). Open.

**URE** (URE, "Decisions for the author", and the nineteen fix steps F1 to F19)

1. Arm `bias_coverage_requires_apply` in the user-integer posture (F6). Armed 2026-11-23 (card NBF).
2. Whether a generation change clears reaction memories and re-inflates ISBs, receiver-satellite code biases and satellite biases (F4). Open.
3. Whether a per-satellite code-level change releases a held pair (F8). Open; card CBG answers a different case.
4. Whether an undecided ephemeris change is answered as a jump of nominal size (F10). Open.
5. Whether roster suppression requires the record to be absent from the stream (F11). Open.
6. Whether trace content counts as output for the identical-output rule (F16 moved a mislabelled trace event, built in `1443d82`). Open as a ruling.
7. Whether stream conventions (ATX, frame, wind-up mode) stay warn-only or refuse a mismatched stream behind a key. Open.
8. Whether `sat_gf_datum` gets a user reader now or with a user group-delay term. Open.
9. The measure-only batch (F1, F2, F5, F7, F9, F13, F14, F16, F17, with F3, F18, F19) before the keyed behaviours. Open; only part of F16 is built.

Fix steps not built: F1 to F5, F7 to F15, F17 to F19 (F6 armed by NBF; F16 partly built). Gaps G1 to G14 stand as ranked in URE section 3; G2 is closed for the reference files by NBF, G8 mitigated by USC, G11 partly by `1443d82`.

**UHT** (UHT, "Decisions for the author"; nothing built)

1. Build base: main (a build on the chain audit branch would suppress the MW feed). Open.
2. Whether the runner-up output of `ils::mlambda`, a change to a shared search routine, default off, is acceptable. Open.
3. Whether the satellite trace gains the `ev_amb` column (a header change of an existing trace). Open.
4. Whether the five unchecked hold paths are only traced or later given a response. Open.
5. Scope of the read: the three wrong holds only, or also ARHT00ATA E14 on the member records. Open.

## 4. Owed items named by the cards

- SRP section 8: counter-less users on DOY 146 (21 users, prediction written before the run), CSC section 8 runs; none run.
- URE section 5: unit cases T01 to T35; none written.
- UHT corrections items 6 to 12: a definition of `held_state` by key in a trace-only map, the engine seam as a private member in `RealTimeEngineSsrDiag.cpp`, the sixth discontinuity `noteAmbiguityDiscontinuity`, the replay count of six to eight, before any build.

## 5. The replaced cards

Each moved, whole and unchanged in its text, into `docs/record/refound/` in the commit that filed this card; its STATUS reads `superseded`.

| Card | File | What it holds |
| --- | --- | --- |
| CSC | [CSC_correction_stream_contract_2026-11-18.md](../record/refound/CSC_correction_stream_contract_2026-11-18.md) | The stream read as a contract, record by record; the flag and counter rules; mismatches ranked by cost to a user. |
| CSC part 2 | [CSC_correction_stream_contract_2026-11-18_part2.md](../record/refound/CSC_correction_stream_contract_2026-11-18_part2.md) | The real-file replay tests and the stream fixes (`0829abd`, `1443d82`), their identity proof and the night set. |
| SRP | [SRP_stream_rulings_paper_2026-11-19.md](../record/refound/SRP_stream_rulings_paper_2026-11-19.md) | The decision paper for six stream rulings and the Galileo signal-type bias. |
| SRP part 2 | [SRP_stream_rulings_paper_2026-11-19_part2.md](../record/refound/SRP_stream_rulings_paper_2026-11-19_part2.md) | The contract body as built (draft card CSD) and its independent check. |
| URE | [URE_user_reaction_edges_2026-11-18.md](../record/refound/URE_user_reaction_edges_2026-11-18.md) | The 28 user reactions with both edges, gaps G1 to G14, fix steps F1 to F19, unit cases T01 to T35. |
| UHT | [UHT_user_hold_trace_2026-11-18.md](../record/refound/UHT_user_hold_trace_2026-11-18.md) | The design of a per-decision trace of user integer fixing for the three short wrong holds. |

Related cards that stay in the working set: [UFA](UFA_user_fixing_audit_2026-11-18.md) (the user fixing audit; open on its own because a source file cites it), the user cards [USC](../record/cards/user-ar/USC-USER-SATELLITE-WITHOUT-RECORD.md) and [CBG](../record/cards/user-ar/CBG-USER-CODE-BIAS-GAP.md), and [URS](../cards/user-ar/URS-USER-RESOLVER-STAGES.md) (the user resolver split).

## 6. 2026-12-22: open, two reactions that the satellite trace never shows

Found by the readers of the refactor's batch G (card [MNR2](../cards/tooling/MNR2-BATCHES-C-ON.md)). It is older than the batch
and no code is changed here.

**What the code says.** A reaction of the user engine to a stream event is noted for the per-satellite trace
(`closed_loop_sat_trace.csv`, card [CST](../record/refound/CST_consumer_sat_trace_2026-09-15.md)) under a key made of the
satellite and a name. For each of its rows the trace looks three keys up: the phase signal (column `ev_pb`), its code signal
(`ev_cb`) and `CLK` (`ev_clk`). Two reactions are noted under a name that is none of the three. Both are in
`src/core/realtime/RealTimeEngineSsrBreaks.cpp`:

| reaction (number in URE) | name and entry | function |
| --- | --- | --- |
| variance raised at a declared level step (C11) | `LVL`, `level_step_inflate` | `reactToDeclaredLevelSteps_` |
| satellite seeded anew after a jump of its broadcast record (C12) | `EPH`, `eph_jump_reseed` | `reactToEphemerisJumps_` |

**Effect.** At the epoch of such a reaction the three columns read as if nothing had happened. The reactions themselves are not
touched, and both leave other marks: the level step its run-end counts, the jump its warning line `EPH-JUMP` and its run-end
line. Both keys (`processing.ssr_level_step_inflate`, `processing.ephemeris_jump_reseed`) are off in the reference files.

**State: open.** The cure is a column for reactions of the whole satellite, or the two entries joined into `ev_clk`. Either
changes an existing trace, which is what URE 6 and UHT 3 of section 3 ask the author.
