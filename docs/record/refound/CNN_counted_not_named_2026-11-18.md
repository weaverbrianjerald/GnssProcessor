# CNN: report lines that count without naming (2026-11-18)

**STATUS**

- **id:** CNN
- **topic:** harness
- **status:** superseded
- **summary:** A ranked list of 30 run-start and run-end report lines of the network and user engines that count fallbacks, drops or skips without naming the station, satellite, signal, constellation or cause, each with the smallest log-only change, and a plan of eight log-only steps. A check against the code confirms the inventory, with two wrong details (rows 28 and 29), the priority of row 9 lowered (a zero SSR code-bias lookup is gated to an estimated bias state) and the per-signal Galileo election of the headline not shown on the adopted configuration. Rows in `ChainDatum.cpp`, `RingFix.cpp` and `RingFixSeams.cpp` are handed to the chain cleanup; nothing is changed and no run is requested.
- **source:** an extra package of the plan of 2026-11-18, "report lines that count without naming"; drafted at `03dfcbc` (branch `chain/audit`); commits read for the check: `7fb0737` for network code and main `5ddc422` for user-engine code. Written by an agent team in the night of 2026-11-18 and checked against the code by an independent agent; the corrections are the last section.

**Outcome.** Superseded 2026-12-01 by card [CFA](../../refound/CFA_configuration_audit_set_2026-12-01.md) (the configuration and code-organisation audit set, consolidated). The per-signal election of a constellation under the pair family is reported only as a pooled count (`ChainDatum.cpp:3107-3122`); constellation and signal names are written only when `network.phase_datum_eq34_family_pairs` is set, which the adopted configuration does not do. With the single Galileo network, Galileo shows two signals of different bands and forms a pair, so a per-signal election on the adopted configuration is not shown to occur. Ten lines rank first: three in files the chain cleanup owns, then switches as asked against in effect, group-delay datum fallbacks, skip causes, the clock-pivot health fallback, zero SSR code-bias lookups (gated, lower priority) and the coverage window. Every fix is log-only.

Read at commit `03dfcbc`. Every `path:line` below is at that commit. Files with uncommitted edits in the worktree were read with `git show 03dfcbc:<path>`.

## 1. Scope and method

A line is in scope when it reports a count of fallbacks, substitutions, drops, skips or losses and does not name the entity (station, satellite, signal, constellation, link) or the cause, so that a wrong setup or a silent loss of information reads as an anonymous number. The two first-stage readings searched about 1,150 log calls for wording such as fallback, instead, skip, drop, clamp, missing and default, and read the hits most tied to the datum, signal choice, carried priors and user corrections. The skeptical re-reading checked the top items at their lines, refuted some, and added three. The writer re-read the lines of rows 1, 2, 4, 5, 6, 7, 8 and 9 at `03dfcbc`.

"Log-only" means: the change adds or reworks log text, and may add a counter or a bounded map that nothing in the solve reads. Products, traces and every number stay identical; the changed log lines are announced before the step lands (section 4).

Verdict column: CONFIRMED = re-read at the line by the skeptic or the writer; PLAUSIBLE = reported by one reader, not re-read; DEFERRED = real, but cannot occur in the adopted cold 24 h runs.

## 2. The ranked table

Ranking: most likely to have hidden a known case or a wrong setup on the adopted configuration first. "Handed" marks rows in files the chain cleanup owns: they are reported here and fixed by that session.

### 2.1 The ten most important

| # | file:line | What is counted | What should be named | Log-only change | Verdict | Owner |
|---|---|---|---|---|---|---|
| 1 | `src/core/network/solve/ChainDatum.cpp:618` (count), `:3108-3121` (run-end lines) | `eq34_pair_fallbacks`: constellation-epochs elected per signal under `network.phase_datum_eq34_family` "pair", pooled over constellations; the text lists three causes without saying which applied | Per constellation: the signal set seen that epoch, and the cause (one signal; three or more; two of one band; a signal not in the configured pairs) | In `formChainFamilies` (`:601-620`), whenever `el.pair_family` is on, increment a bounded map keyed by "letter:signal set:cause" when `single` is set; the cause follows from `signals.size()` and the band digits already tested in `chainFamiliesOf` (`:551-566`). Print it in both run-end lines. Today the names come only from `noteChainFamilies` (`:575-597`), called only when `!eq34_family_pairs.empty()` (`:603`, `:619`); the adopted configuration sets no list (NRF part 18, line 21; ledger row UNVALIDATED, `docs/CONFIG_promotion_ledger.json:580`) | CONFIRMED | Handed |
| 2 | `src/core/network/ar/RingFixSeams.cpp:1134-1139` (count), `:1868-1870` (run-end) | `excluded_link_epochs`: chord link-epochs of pair families not considered, pooled; no count per listed pair | Per listed pair: link-epochs considered, and a warning for any listed pair at zero; the excluded families by key | Count link-epochs considered per entry of `rf.pairs`; at run end, warn for each listed pair at zero and print the excluded families. The member pair `E:L1X/L5X` in the run `_rap_n46c_n147` matched no chord and no line said so (NRF part 18, line 21); the loader now refuses only the member-name form (`src/core/config/GnssConfigLoadNetwork.cpp:1549-1555`), so a listed pair whose signals no station tracks still prints nothing | CONFIRMED | Handed |
| 3 | `src/core/config/GnssConfigNetworkPosture.cpp:1413-1418`; `src/core/network/driver/Knobs.cpp:58` (and the other parent-gated resolutions, for example `:386`, `:424`) | The posture block counts armed rows ("ON tier x/y") and prints only rows that apply and are off; requested values that `Knobs.cpp` resolves off are never shown | Every key whose value differs from the loader default, with requested and resolved values side by side; out-of-regime armed rows by key | One run-start table, separate from the posture block (whose tiers stay as they are), listing each non-default key with requested and resolved value. It covers the UNVALIDATED and KEEP_OFF switches the adopted configuration rests on (CHA part 3, lines 112-118), the resolved-off case of `network.amb_float_drop_decouple_always` (`Knobs.cpp:58`, loader `GnssConfigLoadNetwork.cpp:4779-4781`, no warning), and the rows dropped by `if (!it.applies) continue;` (`:1413`). It matches the author's ranked request "every switch as asked beside what is in effect" (CHA part 3, line 97) | CONFIRMED (gap); the table is a new design | This package |
| 4 | `src/core/network/ar/RingFixSeams.cpp:1043, 1045, 1047` (count), `:1743-1749` (run-end) | `rfix_no_column`: hold rows that never reach the solve, three causes merged (index past `x_lin`; key not in `h2local` or non-finite `x_lin`; non-finite eta); `rfix_gauge_skipped` (`:1040`) names no link either | The link (station pair, satellite, signal, ring) and the cause | Split into three counters and keep the first K identities per cause for the run-end line. A held integer that never reaches the solve changes which information reaches which states (invariant 7); the ring fix is on in the adopted configuration | CONFIRMED | Handed |
| 5 | `src/core/network/solve/Sbasis.cpp:1566-1574` (count); `src/core/network/solve/CodeBiasDatum.cpp:308-311` (per epoch); `src/core/network/assembly/MultiGnss.cpp:169-182`, `Sbasis.cpp:2382-2387, 2415-2425` (run-end) | Satellite geometry-free code datum pinned at 0 instead of the broadcast group delay: `pair_no_gd` and `tgd_missing`, per constellation; the per-epoch line merges both into "fallback-to-zero" | The satellite and the cause | A bounded map "sat:cause" beside the per-constellation counts, filled at the two `case` arms; the top N per constellation on the run-end line; the per-epoch "fallback-to-zero" split into its two terms. A satellite outside the group-delay latch window (NRF section 124) lands here unnamed | CONFIRMED | This package |
| 6 | `src/core/network/driver/ApplicationNetworkSetup.cpp:741-765` | `latch.n_in_force`: satellites latched on the healthy record in force at the window start (`GroupDelayLatchReason::InForceAtStart`, `include/network/solve/Sbasis.hpp:908`), counted only | The satellites | In the loop at `:730-739`, collect the satellites with reason `InForceAtStart` into a string as is already done for all-unhealthy ones (`:736-738`), and print it after the count. The line already names zero latches and every satellite that differs from the file's first record | CONFIRMED | This package |
| 7 | `src/core/network/emit/EmitStore.cpp:974-977` | "N skipped" names two causes (gate withhold, sigma0 ceiling); `n_skipped` is also incremented at `src/core/network/driver/ApplicationNetworkAssembly.cpp:127, 183, 199` (sync skip, missing pivot station, pivot model failure) and by the solve exits `datum_failed`, `solve_failed`, `we_restore_failed` (`src/core/network/solve/SolveGlue.cpp:372-381, 416`) | Every cause with its count | A per-disposition map keyed by the `kSolveSkips` disposition string, or "sync_skip" plus the site, incremented beside each `++n_skipped`, printed in the same line | CONFIRMED | This package |
| 8 | `src/core/network/solve/Sbasis.cpp:520` (count); `src/core/network/solve/ClockDatum.cpp:206` (sum); `src/core/network/solve/HandoverStransform.cpp:641-647` (report) | `pivot_health_fallbacks`: no healthy satellite found, so an unhealthy one stood as the constellation's clock pivot | The constellation and the pivot satellite | `plan.pivot_health_fallback_consts.insert(c)` beside the count, as the rank-failure line two below already does (`:522`), and a per-constellation map printed in the run-end line with the pivot satellite | CONFIRMED | This package |
| 9 | `src/core/products/SsrCorrectionStore.cpp:291, 305` (and, per reader 2, `:371-372, 382`) | User side: a missing SSR code-bias record, an exact miss without a sibling, or a stale bias returns 0.0 with no counter; only the sibling case is counted (`:302`) | Satellite, signal code and cause (no record, no entry, stale) | Count each zero branch in a second map keyed (sat, code, cause); print it beside the existing summary (`src/core/realtime/RealTimeEngine.cpp:651-674`), together with whether the sibling was applied (`code_bias_band_fallback_`; today stated only at `RealTimeEngineInit.cpp:49`) | CONFIRMED at `:291, 305`; `:371-382` PLAUSIBLE | This package |
| 10 | `src/core/network/driver/ApplicationNetworkSetup.cpp:842-912` (tally), `:905` (gate line) | The coverage tally runs over every synced epoch from the file start to start offset + duration + 60 s (`:294-297`, `:845`), while the processing window is defined separately (`:357-361`); the gate line states neither span | The span the tally covers and the processing window | Add both spans to the gate line at `:905`. Outside the adopted configuration: the tally is computed only with a coverage gate or `network.channel_mode` "all" (`:842`); both coverage fractions default to 0 (`include/config/GnssConfig.hpp:10273-10274`) and `channel_mode` is "single" (`config/golden/golden_field_refound.json:33`) | CONFIRMED | This package |

### 2.2 The remaining rows

| # | file:line | What is counted | What should be named | Log-only change | Verdict | Owner |
|---|---|---|---|---|---|---|
| 11 | `src/core/network/slip/PassASlipScan.cpp:633-636`; `src/core/network/assembly/StationSplit.cpp:559-563`; reported at `SecondPhaseScope.cpp:171, 181`, `SecondCodeScope.cpp:152-164` | Second phase and second code rows where the latched signal is absent and another allow-listed one is present (phase rows not added) | Station, constellation, band, latched and observed signal | Bounded map "station:sys:band:latched->observed", top N | PLAUSIBLE | This package |
| 12 | `src/core/network/slip/PassASlipScan.cpp:745-746`; `src/core/network/assembly/SignalRoster.cpp:2176-2202`; `src/core/network/assembly/SignalRosterSites.cpp:212, 243-247` | Roster reads that fall back to the latch (`trk_roster_fallback`, `trk_roster_none`, `fallback[site]`) | Constellation and band; the same detail string the disagreement branch records (`:215-217`) | Record the detail for the fallback branch under a "fallback " prefix; a (sys, band) map for the tracker reads | PLAUSIBLE | This package |
| 13 | `src/core/network/carry/RxCodeBiasCarryRunEnd.cpp:71-78`; `src/core/network/carry/Coupling.cpp:1054` | Receiver code-bias entries pushed but not folded (non-SPD block) and pairs zeroed for a missing cross term | Station | Carry the station index in the produce result (as `pl_blk_fallback_dim` does); per-station map at run end; the parallel produce stays free of logging | PLAUSIBLE | This package |
| 14 | `src/core/network/solve/ChainDatum.cpp:2378, 2415`; `src/core/network/solve/PhaseDatum.cpp:906`; run-end `src/core/network/solve/AnchorHygiene.cpp:550-556` | Cold pins on ineligible hosts (`cold_fallback_pins`) | Station and band (arc) | Per-(station, band) map filled from `edge` at the increments | PLAUSIBLE | ChainDatum lines handed; PhaseDatum and AnchorHygiene this package |
| 15 | `src/core/network/assembly/MeasurementAdmission.cpp:289-291, 907` | Stations skipped as thin (`skips_thin`) | Station | Per-station map, top N | PLAUSIBLE | This package |
| 16 | `src/core/network/ar/AmbFloat.cpp:660-672`; `src/core/network/assembly/StationBuild.cpp:88-98` | Ambiguity block fallbacks; stations named only in the first 20 warnings | Station | Per-station map beside `n_amb_block_fallback`, top N at run end | PLAUSIBLE | This package |
| 17 | `src/core/realtime/RealTimeEnginePrepare.cpp:42-49` | User side: broadcast-grade satellites dropped, count at debug level, no run-end total | Satellite | Per-satellite counter and a run-end info line in the form of the unrecorded-satellite rule (`:140-155`) | PLAUSIBLE | This package |
| 18 | `src/core/products/ProductParser.cpp:1273` | BIA satellite DSB lines skipped as out of scope | (system, code pair) set | Collect and print the set | PLAUSIBLE | This package |
| 19 | `src/core/network/driver/ApplicationNetworkSetup.cpp:1371, 1951` (count at `:999`) | Stations above 0.01 m eccentricity held at the monument coordinate; only the largest named | Every such station | Join the names, as done for `no_ecc_record_stations` (`:1388`). Applies only with `network.station_marker_to_arp` off | PLAUSIBLE | This package |
| 20 | `src/core/network/runend/SolveStationsRunEnd.cpp:53-60, 92-99`; `src/core/network/diag/RunTraces.cpp:2643` | `n_sta_pd_dropped`: stations rejected from the solve; named per epoch and in the event trace, not at run end | Station | Per-station map beside `pd_drop_family`, top N | PLAUSIBLE | This package |
| 21 | `src/core/network/runend/ResumeRunEnd.cpp:436-455` | RS-8: restored canonical channels the first epoch after a resume would have re-elected differently. With the restore armed these are flips the restore prevents (`:451-453`), not substitutions that happened | Station (band and signals need a retained record: `include/model/PppModel.hpp:1026-1027` holds counts only, inferred) | Print stations with a nonzero `canonicalAuditDisagreements()` from the loop at `:427-431` | DEFERRED (resume; NRF section 125) | This package |
| 22 | `src/core/network/runend/ResumeRunEnd.cpp:472-500` | RS-9: code-bias references carried but not seeded; the line says the station "can be refused for the whole leg" without naming it | Station | Print names where the per-station tally `ctx.carry.rxcb_lin_sta_counts` (`:466`) is nonzero | DEFERRED | This package |
| 23 | `src/core/network/runend/ResumeRunEnd.cpp:514` | RS-4: constellations marked at the seam | Constellation (needs a recorded set, inferred) | Record and print the set | DEFERRED | This package |
| 24 | `src/core/network/runend/ResumeRunEnd.cpp:116-123, 152-154, 172-176, 533-536` | Saved-state rows orphaned, not re-harvested, dropped for no restored D row, omitted for a non-finite value | Keys, or at least their families | Collect keys or family names at the drop sites | DEFERRED | This package |
| 25 | `src/core/network/runend/ReadmitRunEnd.cpp:40-46` | Parked re-admission entries expired, dropped at a datum change, dropped unconsumed; coupling terms diverted | Station and column key (identities not retained at run end, inferred) | Bounded record of identities at the drop sites | PLAUSIBLE | This package |
| 26 | `src/core/network/runend/ClosedLoopRunEnd.cpp:195-201, 277-285, 352-355, 368-373, 412-414` | Held-out user diagnostics: last transfer reused, coefficients without identity dropped, unknown reset key, no pair, counter changes ignored | Satellite | Bounded satellite lists | PLAUSIBLE (diagnostic only) | This package |
| 27 | `src/core/network/driver/StreamFrontEnd.cpp:408-418` | Real-time late arrivals and partial epochs, network-wide only | Station | Per-station counts on the per-lane lines | PLAUSIBLE | This package |
| 28 | `src/core/network/emit/SolPrep.cpp:1458-1460` (run-end); `:325-331, 348` | [corrected 2026-11-19: see Corrections, item 1] Clock runaway run-end names no constellation or ceiling (named per epoch) | Constellation and ceiling | Per-constellation map at `:348` | PLAUSIBLE | This package |
| 29 | `src/core/realtime/RealTimeEngineIngest.cpp:84` | SSR ingest-policy drops at trace level | [corrected 2026-11-19: see Corrections, item 2] Record type | [corrected 2026-11-19: see Corrections, item 2] Add the record type | PLAUSIBLE | This package |
| 30 | `src/core/network/driver/ApplicationNetworkSetup.cpp:314`; `src/core/config/GnssConfigLoad.cpp:402`; `src/core/network/runend/RunTimingRunEnd.cpp:73-98` | RINEX parse failure without station or cause (station named later at `:966` without cause); ignored non-string config entry not printed; sparse-to-dense and parallel "declined" fallbacks (identical in output) | Station and cause; the entry | Add the names | PLAUSIBLE (minor) | This package |

## 3. Refuted, dropped and disagreements

**Refuted.**

- *Posture rows for the family keys* (reader 1, item 2). The posture table compares recommended against armed and covers the recommended keys only (134 of 134, CHA part 3, line 102). `network.phase_datum_eq34_family` and `_pairs` are UNVALIDATED (`docs/CONFIG_promotion_ledger.json:579-580`), so they have no row by design; adding them would blur the tiers. Replaced by row 3.
- *"Armed" printed for a value `Knobs.cpp` resolves off* (same item). Armed rows are counted, never printed (`GnssConfigNetworkPosture.cpp:1413-1415`), and the cited row's predicate (`:335-336`, `ambiguity_vehicle == FloatKf`) is the same parent as the resolution at `Knobs.cpp:58`. The resolved-off case is real but sits in the loader and `Knobs.cpp`, not the posture table; it is covered by row 3.

**Dropped.**

- *A run-start forecast of the pair family* (reader 1, item 1). The tally it would reuse (`ApplicationNetworkSetup.cpp:842-912`) is not computed on adopted runs (row 10), and a per-station tally cannot reproduce the per-epoch, network-wide signal set the election sees (`ChainDatum.cpp:604-609`). Row 1 places the fix at the formation site instead.
- *The DD trace reference* (reader 1, item 7, `src/core/network/diag/DdFrac.cpp:360-371`). The line exists only when tracing (`:358`) and the single reference is a grading trap already documented in CLAUDE.md, not a setup risk.

**Demoted.** RS-8 (row 21) was read as a signal substitution; with the restore armed the count is of flips the restore prevents. Resume rows 21 to 24 cannot occur in the adopted cold 24 h runs and come into use once NRF section 125 lands. Reader 1's item 8 (`amb_float_drop_decouple_always` resolved off) occurs only when the vehicle is not `float_kf`; the reference posture is `float_kf`, and whether the adopted integer-fixing configuration keeps it is unconfirmed.

**Disagreements stated plainly.**

- Placement of the pair-family fix: reader 1 proposed a run-start forecast in setup; reader 2 a map at the formation site in `ChainDatum.cpp`. The skeptic and this document keep reader 2's version: only the formation site sees the network-wide signal set. One consequence the skeptic adds (inferred): since the signal set is gathered per constellation over all stations' groups, one station with one extra admitted phase signal puts the whole constellation-epoch into the fallback, which is a further reason to print the set.
- Rows 11 to 13, 14 and 16 were not re-read by the skeptic and stay PLAUSIBLE.
- Row 9: reader 2 cites `src/core/measurement/ObservationEquation.cpp:283-287` for how the zero is applied; that file was outside both slices and is not re-checked. Whether a zero SSR code bias on a non-covered signal is fully absorbed by the receiver code-bias states is inferred from the comments at `SsrCorrectionStore.cpp:297-300, 311-316`, not verified.

## 4. Plan: log-only steps, changed lines announced first

Each step is one commit, default behaviour unchanged, and states before it lands the exact log lines it adds or rewrites (old text, new text, file:line). Acceptance for every step: a same-build comparison on a 2 h control of the adopted configuration in which products and traces are byte identical and only the announced log lines differ (invariant 6). New counters are plain members that nothing in the solve reads; a step that would add a column to a trace (for example `network_run_summary.csv`, `RunTraces.cpp:2643`) keeps the new member out of the trace or announces the column. Counters reached through `ctx.counters` live in the run context (`include/network/state/RunContext.hpp`, inferred), which is in the paused step's set of uncommitted edits, so steps that add such members are sequenced after that step lands or is abandoned.

**Step L1 (handed to the chain cleanup): pair-family fallback named.** Row 1.
Announced lines: `ChainDatum.cpp:3110-3114` (the ZERO-pair warning) and `:3115-3121` (the info line) each gain one clause, for example "per signal by constellation: E {L1C L1X L5Q L5X} three or more x N; G {L1C} one signal x M". No other line changes. The map is filled whenever `el.pair_family` is on; `noteChainFamilies` stays as it is.

**Step L2 (handed): listed ring-fix pairs that match nothing.** Row 2.
Announced lines: `RingFixSeams.cpp:1868-1870` rewritten to name the excluded families by key with their link-epoch counts; one new run-end warning per listed pair with zero link-epochs considered, naming the pair.

**Step L3 (handed): hold rows without a column, by cause and link.** Row 4.
Announced lines: `RingFixSeams.cpp:1743-1749`, the clause "{} without a column" split into three causes, followed by up to K links per cause; the closure test `rows_closed` (`:1742`) sums the three. `rfix_gauge_skipped` gains the same K-link list.

**Step L4: run-start table of switches in effect.** Row 3.
Announced lines: a new block after the posture block, one line per key whose value differs from the loader default ("key: requested X, in effect Y"), and one closing line naming armed rows outside the run's regime. The posture block text is unchanged. Touches `GnssConfigNetworkPosture.cpp` or a new file beside it and reads the resolved values from `NetworkKnobs`; `Knobs.cpp` and `GnssConfigLoadNetwork.cpp` are in the paused step's edit set, so this step follows it. Needs one decision (section 5, item 2).

**Step L5: group-delay datum satellites named.** Rows 5 and 6.
Announced lines: `ApplicationNetworkSetup.cpp:745-747`, "{} on the healthy record in force at the window start" followed by the satellite list; `CodeBiasDatum.cpp:308-311`, "fallback-to-zero" split into "no group delay for the pair" and "group delay missing"; `MultiGnss.cpp:169-182`, the top N "sat:cause" per constellation appended.

**Step L6: skip causes and the pivot health fallback.** Rows 7 and 8.
Announced lines: `EmitStore.cpp:974-977`, the parenthesis lists every disposition with its count, and the sum is shown equal to `n_skipped`; `HandoverStransform.cpp:641-647`, "found none healthy at {}" followed by the constellations and the pivot satellite taken.

**Step L7: user SSR zero branches.** Row 9, after confirming that post-processed user runs read `SsrCorrectionStore` (section 6).
Announced lines: `RealTimeEngine.cpp:651-674`, one added line per cause with the top N (sat, code), and one line stating whether the same-band sibling was applied.

**Step L8: the remaining rows in batches by subsystem.** Rows 10 to 20 and 25 to 30 (the coverage window line first, then the latch and roster fallbacks, the carried-prior losses, admission and block fallbacks, the user side, then the minor ones). Rows 21 to 24 join the saved-state work of NRF section 125. Each batch announces its lines in the same form.

Runs these steps will need later (none requested now): one same-build 2 h control of the adopted configuration per step, before and after; for L1 and L2, one day of the adopted configuration on which Galileo is elected per signal (DOY 147, as in CHA part 2, results) to show the new clause names the signals and causes; for L7, one user run with SSR corrections.

## 5. Decisions for the author

1. Whether rows 1, 2 and 4 (and the `ChainDatum.cpp` lines of row 14) go to the chain cleanup session as reported, or wait until its refactor steps land, since its files carry uncommitted edits.
2. The scope of the run-start table of row 3: every key that differs from the loader default (about as long as a configuration file), or only keys whose ledger verdict is not RECOMMEND_ON plus every key whose requested and resolved values differ.
3. The bound K on named entities per line (the plan assumes a small fixed number, for example 10, with "and N more").
4. Whether the log-only steps may add counter members to the run context, which places them after the paused step, or should keep their maps local to the reporting subsystem.
5. Whether row 9 (user SSR zero branches) is in this package or in the real-time work queue.
6. Whether the resume rows 21 to 24 are folded into the saved-state work pre-registered in NRF section 125.

## 6. Not checked

- Whether post-processed user runs read `SsrCorrectionStore` (decides whether row 9 occurs outside real time).
- The adopted integer-fixing configuration's ambiguity vehicle (decides whether `Knobs.cpp:58` can resolve a requested value off on it); run folders were not opened.
- Rows 11 to 20 and 25 to 30 were not re-read at their lines by the skeptic or the writer.
- The remaining parent-gated resolutions in `Knobs.cpp` (about 40, lines 58-397 and 531-689) were not each matched to a loader warning; checked: the pair family (loader `:8536`), `vcf_apply_phase` (`:7588`), `carry_shift` (`:11160`).
- Whether a Galileo satellite with no F/NAV record falls back to I/NAV in the group-delay latch; the latch line counts I/NAV records set aside only.
- Whether `MultiRinexSync` logs the cause of a RINEX parse failure (row 30).
- Counters with neutral names printed only in the trace JSON (for example near `RunTraces.cpp:2501`) were not swept; the search was by wording, not exhaustive.
- That `ctx.counters` is defined in `include/network/state/RunContext.hpp`, and where `SatGfConstCounts` is declared (inferred, not opened).
- Whether `RingFixSeams.cpp` falls under the chain cleanup's ownership: taken from the chain audit's scope (CHA part 1, summary), which names `RingFix.cpp` and `RingFixSeams.cpp` together.

## 2026-11-19: corrections from the check against the code

Trees: `7fb0737` = the frozen checkout of branch `chain/audit` (network code, docs); main = `5ddc422` (user-engine code). Between `03dfcbc` and `7fb0737` none of `RingFixSeams.cpp`, `ChainDatum.cpp`, `Sbasis.cpp`, `ApplicationNetworkSetup.cpp`, `EmitStore.cpp` or the run-end files changed; the user-side files cited are identical at `03dfcbc` and main. Of 37 claims checked, 31 are confirmed, 2 wrong and 4 unconfirmed or overstated.

1. Row 28 says the clock runaway run-end line "names no constellation or ceiling". The line prints both ceilings; only the constellation is missing (`src/core/network/emit/SolPrep.cpp:1458-1460`, `7fb0737`). Corrected text: names no constellation (the ceilings are printed).
2. Row 29 says the SSR ingest-policy drop line lacks the record type and proposes adding it. The line already prints `parser.lastMessageType()` (`src/core/realtime/RealTimeEngineIngest.cpp:83-86`, main); what is unnamed is the satellites and the policy cause. Corrected text: satellites and policy cause (the message type is already printed); add the satellites and the cause.
3. The Outcome and section 4 say that on the adopted configuration Galileo is still elected per signal, and plan a run on "one day of the adopted configuration on which Galileo is elected per signal (DOY 147)". Unconfirmed, with evidence against: the adopted single Galileo network reads L1X/L5X under L1C/L5Q at intake (`docs/refound/NRF_network_ring_fixing_2026-11-14_part18.md:19`; loader comment `src/core/config/GnssConfigLoadNetwork.cpp:1549-1550`, `7fb0737`), so Galileo shows two signals of different bands and `chainFamiliesOf` forms a pair (`ChainDatum.cpp:553-556`, `7fb0737`) whenever the pair family is on. CHA part 2's per-signal days predate that merge. Corrected plan text: a day on which a constellation is elected per signal under the adopted configuration, to be identified first.
4. The Outcome names row 9 as "user SSR biases applied as zero". Overstated: `hasCodeBias` gates the satellite-bias state with the same limits, so an uncovered or stale row gets an estimated bias state and the no-BIA downweight; the zero is the designed constant (`src/core/measurement/MeasurementModelRow.cpp:50-68`, main). The same comment (`:56`) states the store is empty in post-processing, which bears on the open question of section 6 (comment only, not traced). The four zero branches themselves are confirmed (`src/core/products/SsrCorrectionStore.cpp:291, 302, 305, 371-372, 382`, main).
5. Row 7 is incomplete: the cause of each skipped epoch is already written per epoch to the epoch-status record (`SolveGlue.cpp:441`, `row.disposition`; "sync_skip" at `ApplicationNetworkAssembly.cpp:185, 201`, `7fb0737`); the run-end line lacks only the breakdown. Likewise for row 9, the user satellite trace records code-bias presence per (satellite, signal) when armed (`src/core/realtime/RealTimeEngineSsrDiag.cpp:280-288`, main). Each row of the plan should be marked "unnamed anywhere" or "named per epoch in" a named trace.
6. Row 10 is a window statement, not a count without a name, and so lies outside the scope of section 1; it does not run on the reference configuration. The channel mode cited (`config/golden/golden_field_refound.json:33`) is that of the reference configuration; the adopted integer-fixing configuration's own channel mode is not shown.
7. Missed class of lines. The search wording misses counts worded as refused, released, reseed or reset: the ring fix's refused link-epochs by cause with no link (`RingFixSeams.cpp:1732-1755`, `7fb0737`; a per-link trace may exist, not checked) and the receiver inter-signal RESEED count with no station (`SecondCodeScope.cpp:154-163`, `7fb0737`). Per-epoch count-only lines are also missed: the real-time "SSR coverage" line counts satellites with a code bias ("cbias n/total") and names none (`RealTimeEngineSsrDiag.cpp:47-51`, main).
8. Two items marked inferred are confirmed: `ctx.counters` is in `include/network/state/RunContext.hpp:2620`, and `SatGfConstCounts` is declared at `include/network/solve/Sbasis.hpp:337` (`7fb0737`).
9. Row 22 quotes the code text `"for the whole leg"`; in a paraphrase the meaning is "for the whole run segment".

### Line numbers that moved

At `7fb0737`: ledger row of `network.phase_datum_eq34_family_pairs` (row 1, section 3) `docs/CONFIG_promotion_ledger.json:582` and `:581-582` (were `:580`, `:579-580`); loader of `amb_float_drop_decouple_always` (row 3) `GnssConfigLoadNetwork.cpp:4798-4800` (was `4779-4781`; a sibling key warns at `4805-4811`, this one does not); other parent-gated resolutions (row 3) `Knobs.cpp:387, 425` (were `:386`, `:424`); coverage defaults (row 10) `include/config/GnssConfig.hpp:10288-10289` (were `10273-10274`); coverage gate condition (row 10) `ApplicationNetworkSetup.cpp:843` (was `:842`); latch loop (row 6) starts at `:724` (cited `:730`); thin-station format (row 15) `MeasurementAdmission.cpp:905-909`; pair-family run-end lines (row 1) `ChainDatum.cpp:3107-3122`.

### What stands

The inventory stands: every row opened counts without naming the entity, apart from the two wrong details (rows 28 and 29) and the trace identities omitted for rows 7 and 9. The top-ten ranking is weaker in two places: row 9's risk is mitigated by the `hasCodeBias` gating, and row 10 does not run on the reference configuration and is a window statement. The headline about the per-signal Galileo election describes runs before the single Galileo network; on the adopted configuration the case it names is not shown to occur. The six decisions of section 5 stand as posed: (1) whether rows 1, 2 and 4 (and the `ChainDatum.cpp` lines of row 14) go to the chain cleanup as reported or wait for its refactor steps; (2) the scope of the run-start table of row 3; (3) the bound K on named entities per line; (4) whether the steps may add counter members to the run context; (5) whether row 9 is in this package or the real-time work queue, now with the point that the zero branches are gated, which lowers row 9's priority; (6) whether resume rows 21 to 24 fold into the saved-state work of NRF section 125.

### Left unconfirmed

The "about 1,150 log calls" figure; the paused step's uncommitted edit set; whether the pair family is on in the adopted configuration (run folders not opened); rows 24 and 26 beyond one sample line each; whether the ring-fix trace names refused links; the remaining 40 parent-gated resolutions in `Knobs.cpp`.

## 2026-11-21: the first rows named (package config-cnn-chain-rows, 2026-11-19)

Filed on 2026-11-21, after the fact, from the package `config-cnn-chain-rows` of the day program of 2026-11-19 (`D:/GnssProcessorSupport/gates/day_program_2026-11-19/packages/config-cnn-chain-rows/`: `CHECKPOINT_1.md`); commit 067027b on `chain/line-a-2026-11-19`, in main. The text below is the package text, unchanged apart from heading levels.

### config-cnn-chain-rows, checkpoint 1 (2026-11-19): done

The chain and ring-fix report lines now name their links. Commit `067027b` on `chain/line-a-2026-11-19`
(worktree `D:\GnssProcessorSupport\worktrees\chain_line_a`, base `int/2026-11-19` at `cf983dc`). Log text only;
products and traces identical on six 2 h controls. IRD step IRD-1 (observatory rows, log text only), gate 1 reused.

#### What changed

- `include/network/diag/BoundedTally.hpp` (new, header only): the first ten keys with their counts, then "and N
  more"; total exact; filled serially only.
- Stage 1 (CNN row 1): the pair family's elections per signal by constellation, signal set and cause; both
  pair-family run-end lines end with "Per constellation: ...; per signal: ...".
- Stage 2 (CNN row 2): link-epochs considered per listed `ring_fix.pairs` entry, the left-out families by key, a
  warning per listed pair that matched no chord.
- Stage 3 (CNN row 4, corrections item 7): `rfix_no_column` split into three causes (closure sums them); the first
  ten links per hold-row skip cause, merged from PASS B's per-station lists in station order; the first ten links
  per refusal cause.
- One commit, not three: stages 2 and 3 share hunks in `RingFix.hpp` and `RingFixSeams.cpp`. The commit body
  announces every changed line, old and new.

#### Tests and lints

- Suite `ChainNamedRows` (6 cases, `tests/network/test_chain_named_rows.cpp`), including PASS B's hold-row step at
  one station meeting every skip cause. Debug filter `ChainNamedRows.*:RingFix*:NetworkChainFrame.*:ChainMemory*:`
  `NetworkArcGraphOracle.ChainPairFamilyEqualsTheSignalFamilyWithBothBands`: 138 passed, 0 failed.
- `nom_epoch_lint.py`: PASS (V12: 105 bindings, 105 `kEntityWriters` rows). `nom_n4_verify.py --whole`: PASS.

#### Controls (2 h; exe `gates\exe\x64-Release\gnss_processor_linea1.exe`, sha256 b7814e2ff9ebbaed...)

| run | against | products.txt | traces, manifest | log |
| --- | --- | --- | --- | --- |
| `_rap_la1n_f40sc` | `_rap_cs11_f40sc` | identical (cfb3ba06, 103793 lines) | identical | announced lines + 3 base lines |
| `_rap_la1n_h40` | `_rap_cs11_h40` | identical (ef8ce7b5) | identical | same |
| `_rap_la1n_cm1` | `_rap_cs11_m1` | identical (fc7bc48f) | identical | same |
| `_rap_la1n_cn147` | `_rap_cs11_n147` | identical | identical | same |
| `_rap_la1n_cn147e` | `_rap_cs11_n147e` | identical | identical | same |
| `_rap_la1n_n147` (adopted setup) | `_rap_la1b_n147` (`gnss_processor_int1119.exe`) | identical | identical | announced lines only |

Gate: `scripts/nom_td_gate.py --whole --mask-time`, parts 0 to 2 IDENTICAL in all six; part 3 (whole logs) reports
DIFFER because it compares in order and the new lines shift the run-end block. The log was checked order-free
(timestamps, run folders and timing numbers masked; `logset.py` of the line A session): the only lines are the
announced ones and the spacing of masked timing lines. The 3 base lines in the `cs11` comparisons (posture header
"ON tier 21/23" to "21/24", the Toggles line gaining `rx_sat_cb=off`, the posture line of
`network.trace_live_record`) come from `int/2026-11-19` against the `cha_s11` engine: they are absent from the
same-base adopted pair.

Reach: the new lines were written on every control. Hold rows skipped: 0 on all six (the "hold rows not folded"
line correctly absent). Refusal lines on every run (adopted n147: window 28359, odds 13568, persist 9100, fraction
8662, cap 393, wide-lane fraction 44 link-epochs). Listed pairs all matched (adopted n147: E:L1C/L5Q 75993,
G:L1C/L2W 83688).

#### The answer CNN corrections item 3 asked for (DOY 147, first 2 h)

- Adopted setup (`_rap_la1n_n147`): "GPS 0 of 240 constellation-epoch(s) elected per signal, Galileo 0 of 240; per
  signal: none."
- Older chain setup without the single Galileo network (`_rap_la1n_cn147`, and the simulator beds h40 and m1):
  Galileo elected per signal at all 240 epochs, "E {L1C L1X L5Q L5X} three or more x240", although both Galileo pairs
  are listed and matched (34147 and 35462 link-epochs).

#### Owed

- A whole day of the adopted setup on this branch reads the per-constellation line for a full day (no night run
  requested; read from the next whole-day run of this branch).
- One reviewer outside the session to grep that no new member is read by any seam and that the closure holds
  (the record's independent check; not requested under the budget notice of 13:15).

## 2026-12-01: superseded

Superseded by card [CFA](../../refound/CFA_configuration_audit_set_2026-12-01.md), the consolidated card of the configuration and code-organisation audit set of 2026-11-18 (the card consolidation of 2026-12-01, branch `docs/cards-consolidate-2026-12-01`). Card CFA carries this card's findings, what was built from it and its open decisions; the text above stays as written.
