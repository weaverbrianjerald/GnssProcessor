# MNR: the monoliths that grew since the network reorganization, split at identical behaviour

**STATUS**

- **id:** MNR
- **topic:** tooling
- **status:** open
- **summary:** Pre-registered 2026-12-21 on the author's order of that day (refactor any new monolith sections), relayed by the managing session: the files and functions under `src/core/` and `include/` that grew large or came to mix several concerns since the reorganization of the network producer ended (`bb9a352`) are measured, ranked and split along the seams of `docs/onboarding/where_new_code_goes.md`. No key, no default, no log or trace text and no number changes.
- **dates:** 2026-12-21 (survey; pre-registered); 2026-12-21 (batch A committed with its move proofs); 2026-12-21 (rulings on the run-time proof and on batches B to F); 2026-12-21 (batch A's Debug build and unit suite: 0 failed); 2026-12-21 (batch A on `c99405b`: Release, SBF arms, K1 to K5, the arm `cl26`); 2026-12-21 (the split of `PppModel`: move proofs, Release, run-time bars, the 47-run equality for both, Debug suite); 2026-12-21 (batch B: code, proofs and syntax check, not built)
- **knobs / posture:** none. No configuration key, no ledger row, no reference file changes.
- **code:** branch `refactor/monoliths-2026-12-21`, worktree `D:/GnssProcessorSupport/worktrees/monolith_refactor_b`: batch A on `4a46963` (`3eb9ac2` to `569f48c`), then `int/2026-12-01` merged in at `28a1a7f` (`f04150b`) and at `c99405b` (`57465f4`). Batches B to F written early on `refactor/monoliths-d-2026-12-21` (`336c236`, old base, not compiled).
- **code (the split of `PppModel`):** branch `refactor/pppmodel-split-2026-12-21`, worktree `D:/GnssProcessorSupport/worktrees/pppmodel_split`, cut from batch A's merged tip.
- **code (batch B):** branch `refactor/network-setup-2026-12-21`, worktree `D:/GnssProcessorSupport/worktrees/network_setup`, cut from the split's tip `d2b880b`.
- **run dirs:** scripts, tables and logs in `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/`.
- **source:** the managing session's order of 2026-12-21; the organization directive of 2026-10-08 in `CLAUDE.md` (section "Conventions").

**Outcome.** Survey done 2026-12-21. `src/core/` grew by 31 % since the reorganization while the functions of 300 lines or more went from 83 to 90: the new monoliths are few. First in rank is `networkSetup_` (1,565 to 1,893 lines, 17 setup stages in one body), then four files of the real-time engine that each hold several concepts, the live user, the product emitter's store step and the built-in user's driver. The files with an active writer are listed and wait. Batch A (the real-time engine, moves only: 67 functions into ten new files) is committed with a mechanical proof per commit. Its Debug suite ran clean on the base before `c99405b`; on `c99405b` its Release build equals round 49's engine in the three SBF arms, the arm `cl26` and the five key-on arms; `PppModel` is split into four files (29 functions moved) and 18 of its 25 forwarders are cut, the last five after round 50 and not yet built; the split's engine, which holds batch A, equals round 49's in the same arms and in all 47 runs of the equality, and its whole Debug suite is clean. Both enter the integration branch with round 50b, batch A first, each as its own merge. Batch B (`networkSetup_` as a table of nineteen stages in five files) is committed with its proofs and is not built; its build and equality follow round 50b. Batches C to F wait.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 0. Rules of this work

- One commit, one idea. A move carries the code over unchanged; a cut or a rename is a commit of its own after it.
- A behaviour change is out of scope: where a merge of two copies would move a number, both copies stay and the case is listed.
- Proof per batch: the moved text compared byte for byte with the base commit, the epoch lint, the run-state check, the configuration dump check, the whole Debug unit suite, the simulator self test, then the same-build equality of the reference arms on a Release build.

## 1. How it was measured

| name here | commit | meaning |
|---|---|---|
| nom | `bb9a352` (2026-11-02) | end of the network reorganization (the docs record after the merge of its last step) |
| main | `88d58a2` (2026-12-05) | `main` |
| now | `4a46963` | newest code |

`measure.py` reads each commit with `git archive` and counts lines per file and per function (from the line of the
definition to its closing brace, comments included). Tables: `size_files.csv`, `size_funcs.csv`, ranked in `rank.txt`
(files of 1,500 lines or grown by 400; functions of 150) and `rank2.txt` (functions of 120 grown by 50, by growth).
`clones.py` / `clones.txt`: equal runs of nine statements or more in two places, and equal helper names. The function
finder is textual, not a compiler: a function's length can be off by a line or two, and a renamed or moved function
shows as new (`nom` 0).

| | nom | main | now |
|---|---|---|---|
| lines `src/core/` | 189,840 | 223,125 | 249,069 |
| lines `include/` | 119,565 | 146,993 | 164,823 |
| functions | 5,264 | 6,497 | 7,714 |
| functions of 150 lines or more | 221 | 235 | 255 |
| functions of 300 lines or more | 83 | 86 | 90 |

The code grew by 34 %, the number of functions by 47 %, the functions of 300 lines or more by 8 %. Most new code came in
short functions. The new monoliths are few and are named below; the larger part of the long functions is older than the
reorganization (section 6) and is not this work.

## 2. The ranked table (files with no active writer found)

Lines are nom / main / now. "Seam" is the place by `docs/onboarding/where_new_code_goes.md` or the nearest existing pattern.
Risk: low = a move of whole functions; medium = a long function cut into named steps that share many locals;
high = the order of side effects or the lifetime of objects matters.

| # | file, function (line) | lines nom / main / now | concerns mixed | belongs to | proposed split | risk |
|---|---|---|---|---|---|---|
| 1 | `network/driver/ApplicationNetworkSetup.cpp`, `Application::networkSetup_` (193) | function 1,565 / 1,754 / **1,893**; file 1,804 / 1,995 / 2,159 | 17 setup stages in one body: roster and closed-loop flags; epoch schedule; phase-family renames; parse, load, window; broadcast health; product cache, navigation staging, feed rule, precise-product refusal; broadcast clock a priori; ionosphere and code-bias datum inputs; signal coverage gate; station build (marker to ARP, model arming, antenna match, detectors); families as armed; roster table; parallelism; product emitter; S-basis contract; closed-loop consumer | the setup rule: a builder in the file of the subsystem that consumes what it builds, called once, never inline | keep `networkSetup_` as the ordered list of stages; each stage a function with its inputs and outputs in the signature; commits stage by stage. First the stages with few shared locals (roster table, parallelism, families as armed, consumer-only notes, health door), then product cache / broadcast clock, station build (a function per station), coverage gate, emitter plus contract, consumer. The four run-end reports at the file's end go to a report file | **high**: `NetworkSetupResult` member order is normative (references into the roster, the sync and the store); two phase-family refusals throw and others return 1; log order must not move |
| 2 | `realtime/RealTimeEngineSlipQc.cpp`, `detectAndRepairSlips` (42), `threeCarrierTest_` (478), `gfJumpTest_` (869) | file 299 / 299 / **1,247**; functions 271 / 271 / 335, 0 / 0 / 186, 0 / 0 / 160 | the main slip step, the shared reset response, the three-carrier test, the geometry-free jump test, the pair-step test, the wind-up restart and its ledger | consumer slip seam, one file per detector, as `RealTimeEngineCodeBiasGap.cpp` and `RealTimeEngineCarry.cpp` already are | moves: `RealTimeEngineThreeCarrier.cpp`, `RealTimeEngineGfJump.cpp` (with the pair step), `RealTimeEngineWindUpRestart.cpp`; then the TurboEdit block of `detectAndRepairSlips` (about 150 lines) becomes a named private step | low for the moves, medium for the cut |
| 3 | `app/ApplicationRealtime.cpp`, `runClosedLoopLive` (854), `runRealTime` (348) | file 762 / 763 / **1,124**; functions 0 / 0 / 269, 427 / 427 / 505 | the live streaming user, the tail-following user of the network's product files, the contract check, the pace, epoch assembly from two input forms | an application entry point per file, as `ApplicationConsumerReplay.cpp` | move `runClosedLoopLive` to its own file; cut it by its phases (wait for the head, open, one block, one epoch, summary); then the contract lambdas and the product source of `runRealTime` into named functions | low for the move, medium for the cuts |
| 4 | `realtime/RealTimeEngineSsrBreaks.cpp`, `keepUnsettledFloat_` (618), `keepUnsteppedMarks_` (439), `reactToDatumChange_` (245) | file 1,191 / 1,504 / **1,902**; functions 0 / 0 / 240, 0 / 114 / 143, 0 / 117 / 143 | the reactions to a moved datum, the tests that keep holds through a datum change or a mark, the phase-bias step family (reset, carry, translate) | the breaks seam keeps the reactions and their order; the tests and the phase-bias family are concepts of their own | moves: `RealTimeEngineKeepHolds.cpp` (three functions and their helpers), `RealTimeEnginePhaseBiasStep.cpp` (`resetOnPhaseBiasDisc`, `carryOnPhaseBiasDisc_`, `translatePhaseBiasStep_`); then the block written twice there (28 lines, 1044 and 1168) becomes one helper | low for the moves; the call order in the driver is not touched |
| 5 | `realtime/RealTimeEngineEstimate.cpp` | file 583 / 861 / **1,515** (no function over 150) | update and AR step, the network's ionosphere and wet-delay constraints, the detached hold, the AR quality and colour summaries, the ambiguity level check | estimate seam keeps the step's order; constraints, detached hold and level check are concepts | moves: `RealTimeEngineNetworkAtmosphere.cpp`, `RealTimeEngineDetachedHold.cpp`, `RealTimeEngineAmbLevel.cpp` | low |
| 6 | `realtime/RealTimeEnginePrepare.cpp`, `dropUnrecorded` (175), `testGrossRows_` (608) | file 138 / 479 / **859**; functions 0 / 232 / 232, 0 / 0 / 232 | conditioning steps next to two tests with state, counters and logs of their own | `UnrecordedSatGate.cpp` and `GrossRowTest.cpp` hold the arithmetic; the engine side belongs in one file each | moves: `RealTimeEngineUnrecorded.cpp`, `RealTimeEngineGrossRows.cpp`; then both functions cut into collect, decide, act, report | low, then medium |
| 7 | `products/NetworkProductEmitter.cpp`, `NetworkProductEmitter::emitToStore` (443) | function 405 / 889 / **918**; file 867 / 1,570 / 1,678 | eight declared pre-passes (age, code set change, clock set change, datum scope, phase step visibility, step class, continuity, unsettled steps) and one per-satellite loop of about 360 lines | the emitter; the pre-passes already have names in the comments | each pre-pass a private function returning its set; then the per-satellite loop's clock, code and phase records into three functions | medium: the passes share sets; the order of the discontinuity counters is output |
| 8 | `network/slip/GfArcJump.cpp`, `networkSlipDrainGfArcJump` (546) | function 94 / 337 / 337; file 359 / 876 / 974 | step of the arcs, terms of the hybrid test, decision and answer, log | PASS A drain stage | three `static` steps with a plain struct between them | medium |
| 9 | `app/ClosedLoopUser.cpp`, `closedLoopUserOpen` (225), `closedLoopUserEnd` (841), `processOne` (601) | file 0 / 0 / **996**; functions 264, 154, 122 | configuration checks, contract, construction, epoch processing, grading, summary text | application user driver | `closedLoopUserOpen` into header, products, engine, traces; the end report into its own file | medium |
| 10 | `products/StationInfoFile.cpp`, `fillStation` (118) | file 708 / 708 / **1,238**; function 0 / 0 / 166 | reading the station file, and resolving coordinates and the antenna reference point | products | move the coordinate half (from line 921) to `products/StationCoordinates.cpp`; cut `fillStation` by record kind | low |
| 11 | `network/carry/Inject.cpp`, `networkInjectEpoch` (611), `networkInjectArm` (424) | 308 / 332 / 426, 101 / 108 / 186 | one branch per injected event kind | carry; one function per kind | the branches become functions called from a short switch | medium; the injector is the instrument of the other sessions' events, so better between two campaigns |
| 12 | `realtime/NetworkIonoConstraint.cpp`, `decide` (401), `anchorPivot_` (643); `realtime/NetworkIonoSameEpoch.cpp`, `planeSameEpoch` (68) | file 0 / 581 / 972; functions 0 / 184 / 204, 0 / 45 / 128, 0 / 119 / 153 | choice of rows, pivot, plane fit; pair corrections written twice (18 lines, `NetworkIonoConstraint.cpp:30` and `NetworkIonoSameEpoch.cpp:226`) | realtime atmosphere supply | one owner for the pair corrections; `decide` into candidates, pivot, verdict | medium |
| 13 | `include/realtime/RealTimeEngine.hpp` | 1,381 / 1,873 / **2,693** | every feature's counters, latches and settings as members of one class | one header per feature's state, as `realtime/UnrecordedSatGate.hpp` | after 2 to 6: the counters of one feature into one struct in that feature's header; the member order of filters and stores is not touched | medium; about twelve engine tests include it |
| 14 | `filter/AmbiguityResolver.cpp`, `searchAndAccept_` (2839), `resolveCore_` (673), `applyMwWlConstraintsNlWl_` (4034), `resolveWlOnly` (3637) | file 2,898 / 4,394 / **4,728**; functions 0 / 0 / 507, 0 / 521 / 528, 562 / 562 / 562, 347 / 347 / 347; header 798 / 2,150 / **3,042** | five fixing paths in one file: single-difference core, wide-lane first, wide-lane only, narrow-lane with wide-lane, double difference; search, acceptance tests, logs and write back in one function | filter; `AmbiguityResolverWideLane.cpp` shows the pattern | moves by path into `AmbiguityResolver<Path>.cpp`; then `searchAndAccept_` into search, acceptance battery, partial set, write back | low for the moves, high for the cut; **asks the managing session first** (section 7) |
| 15 | `network/qc/RaimWithinEpoch.cpp`, `networkWithinEpochAdapt` (1210) | function 363 / 528 / **661**; file 1,642 / 1,981 / 2,183 | the loop of re-solves, the choice of the answer, the counters, the log; one block written twice (10 lines, 1523 and 1808) | RAIM within epoch | loop body into choose, apply, re-solve, judge | high: runs inside the solve and re-solves it; **asks first** |

Smaller, in the same files' commits or left: `rinex/MultiRinexSync.cpp` `synchronizeUnion` (148, new, changed in round 47),
`filter/KalmanPostFitQc.cpp` `resetInnovationNamedSatellite_` (0 / 51 / 140), `realtime/RealTimeEngineCodeBiasGap.cpp`
`revalidateCodeBiasGaps_` (0 / 125 / 148), `config/GnssConfigLoad.cpp` `loadArFixingGateForms_` (0 / 96 / 331).

Large but already in order, no work proposed: `network/solve/ChainDatum.cpp` (4,047 lines, longest function 89),
`network/state/WarmResume.cpp` (staged functions), `realtime/RealTimeEngineCarry.cpp`, `network/solve/ChainFrame.cpp`.

## 3. The files that must stay thin

| file | lines nom / main / now | state |
|---|---|---|
| `network/driver/ApplicationNetworkEpoch.cpp` | 617 / 634 / 676 (`networkProcessEpoch_` 465 / 479 / 515) | still a list of seam calls; the growth is new calls and their placement comments. Inline: the epoch clock values, one RAIM arming condition at the call, one comparison of emitted counts. **Has an active writer.** |
| `network/driver/ApplicationNetwork.cpp` | 354 / 363 / 384 (`runNetwork` 156 / 160 / 176) | thin. Inline: the station-name table, the pace loop of the live rehearsal, the save and restore of the linear-algebra thread count. The pace loop belongs beside `realtime/PaceClock` |
| `network/driver/ApplicationNetworkSetup.cpp` | 1,804 / 1,995 / 2,159 | **not thin**: rank 1 |
| `network/solve/SolveGlue.cpp` | 455 / 456 / 456 | thin |
| `network/runend/Teardown.cpp` | 68 / 68 / 68 | thin |
| `realtime/RealTimeEngine.cpp` | 730 / 749 / 872 (`processEpoch` 194 / 200 / 235) | an ordered list. Inline: per-epoch clears of the readouts, the run-length anchor, the predict block, more than twenty covariance audit calls. The clears and the predict block could be two private steps |
| `app/Application.cpp` | 567 / 584 / 605 | thin |

## 4. The same rule in two places

| rule | places | proposal |
|---|---|---|
| median | nine files, in **two conventions**: the upper middle element (`RingFixPostfit.cpp`, `PostFitCode.cpp`, `Vcf.cpp`, the last 0.0 on an empty list) and the mean of the two middle ones (`RingFixWindow.cpp`, `StationVerdict.cpp`, `DatumHold.cpp`, `NetworkIonoSameEpoch.cpp`, `MarkKeep.cpp`, `NetworkIonoConstraint.cpp`). `network/qc/RobustStats.hpp` already owns both (`medianCopy`, `medianMidMean`) | each file calls the owner **of its own convention**, so no number moves. Whether two conventions are wanted is a question of behaviour, not of this work |
| incomplete beta function (Student t, F) | `math/StudentT.cpp`, `filter/FixingGateForms.cpp`, `realtime/MarkKeep.cpp` | **left as they are**: compared line by line, the three stop at different tolerances (3e-14 against 1e-15) and different iteration limits (300, 299, 500), and one orders its operations differently. One owner would be a change of behaviour; the managing session decides whether it is wanted |
| incomplete gamma function | `InnovationIdentification.cpp`, `FixedCycles.cpp` | one owner only if a line-by-line comparison finds them equal; else left and listed |
| split of a CSV line; atomic write | `products/NetworkStateSnapshot.cpp` and `realtime/RtStateSnapshot.cpp` (38 and 15 equal statements), two more line splitters | one helper in `common/` |
| speed of light as a literal | about ten places and `RealTimeEngineSlipQc.cpp` | `Constants::SPEED_OF_LIGHT`, the same double |
| the built-in user's construction | `networkSetup_` (1972 to 2082) and `closedLoopUserOpen`, whose comment says it is identical | one builder, after rank 1 and 9, if a line-by-line comparison finds them equal |
| the S-basis contract check | `runRealTime` (two lambdas) and `closedLoopUserCheckContract` | one owner for the comparison; the texts differ and stay as they are |
| small helpers | `continuousSeconds`, `gnssTimeOf`, `wrapPi`, `observedPhase`, the class `Stopwatch`: two copies each; about eleven list joiners | one owner each where the body is equal |

## 5. Files with an active writer: surveyed, not edited

| file, function (line) | lines nom / main / now | what a later refactor would do | writer found |
|---|---|---|---|
| `config/GnssConfigLoadNetwork.cpp` | 12,983 / 14,874 / **16,154**; `loadNetworkCarries_` (5526) 1,204 / 1,374 / 1,508, `validateNetworkCarryPosture_` (13519) 1,049 / 1,170 / 1,185 and others near 1,000 | one source file per section (carries, QC tiers, observability, emission, validation), then the loaders per key family. Also shortens the build: one key recompiles the whole 16,000 lines today | every round |
| `config/NetworkConfigTypes.hpp` (0 / 4,126 / 4,846), `config/GnssConfig.hpp` (9,109 / 11,456 / 12,107) | | key families into their own headers, as `StationOpenConfig.hpp` | every round |
| `network/state/Entities.hpp` (1,875 / 2,625 / 2,825), `network/state/RunContext.hpp` (2,788 / 3,069 / 3,168) | | counters of one subsystem into its own header | verdict, round 46b |
| `network/qc/StationVerdict.cpp`: `networkStationVerdict` (627) 170, `networkStationVerdictRunEnd` (827) 160, `windowRulesEpoch` (175) 135 | file 0 / 0 / 988 | the rules, the withhold and the run-end report in three files | `qc/verdict-way-back-2026-12-21`, `net/earthquake-response-46b-2026-12-18` |
| `network/qc/StationReturn.cpp`: `networkStationReturn` (243) | 0 / 0 / 205 | read, test, adopt, log | the same |
| `network/state/StationMemory.cpp`: `networkStationMemoryRestore` (340) | 0 / 310 / **402** | one reader per record kind and a table of kinds; every new record kind grows this function today | the same |
| `network/qc/StationOpen.cpp`: `networkStationOpenAfterSolve` (307); `network/carry/StationPositionPrior.cpp`: `networkHarvestRxPosition` (507) | 0 / 0 / 132; 0 / 0 / 155 | short; one cut each | round 46b |
| `network/ar/RingFixSeams.cpp`: `networkRingFixRunEnd` (745) | 0 / 395 / **413** | a table of report lines per subject, in a report file | round 46b |
| `network/ar/RingFix.cpp`: `ringFixDecideStep` (597); `network/ar/RingFixDecide.cpp`: `networkRingFixDecideCascades` (914), `networkRingFixDecideReadings` (483) | 0 / 285 / 285; 0 / 283 / 285; 0 / 166 / 206 | the decide step by its stages; each cascade a function | round 46b; the serial split has a stage left in this file |
| `network/driver/ApplicationNetworkEpoch.cpp`, `network/runend/RunEnd.*` | section 3 | none needed | verdict |

## 6. Long functions older than the reorganization (listed only)

`networkSolPrep` 1,300 / 1,322 / 1,370; `networkPostFitRaim` 1,238 / 1,314 / 1,323; `networkEmitStore` 807 / 890 / 911;
`networkGrossLosScreen` 711 / 824 / 812; `networkSlipIfTdDriver` 676 / 797 / 817; `networkElectPhaseAnchors`,
`buildCodeBiasDatumRows`, `NetworkRunTraces::openAll`, `RinexParser::parse`, `networkMeasurementAdmission`,
`loadEstimationSection_` 816 / 991 / 1,109, `loadProcessingSection_` 915 / 994 / 1,031. They grew little and are not new
monoliths. Each is a piece of work of its own, after this one, if ordered.

## 7. Questions to the managing session

1. **`filter/AmbiguityResolver.cpp`, `.hpp`, `AmbiguityResolverWideLane.cpp`** (rank 14) changed in round 47. No unmerged
   branch with further work on them was found. Free?
2. **`network/qc/RaimWithinEpoch.cpp`** (rank 15) changed in round 47. Free, and wanted now, or after the round's arming question?
3. **`network/ar/RingFixDecide.cpp`**: is a stage of the serial split still to be written there? Until answered it counts as taken.
4. **`network/carry/Inject.cpp`** (rank 11): is another session adding an event kind? Until answered it waits.
5. Of the other files changed between `38b8336` and `4a46963`, this plan edits only `ApplicationNetworkSetup.cpp` (the epoch
   schedule's lines, already in the base commit). `MultiRinexSync`, `RinexParser`, `EpochSchedule`, `ChainFrame`, `ChainDatum`,
   `RedundancyCensus`, `Raim`, `Coupling`, `Responses`, `ProducerAr`, `AmbFloat` are left alone.
6. The review branch for `main` (`fix/ppp-week-roll-and-event-records-2026-12-18`) touches none of the files of ranks 1 to 13.

## 8. The order

One commit per step, a move never with a cut; every batch ends with the suite, the self test and the lints, then a Release for
the same-build equality.

| batch | content | why here |
|---|---|---|
| 0 | this card, its list entry, the survey as its body | before the first code commit |
| A | ranks 2, 4, 5, 6: the real-time engine's **moves** only (ten new files, function bodies unchanged) | the lowest risk and the largest gain for a reader; no signature changes; free files |
| B | rank 1, the stages of `networkSetup_` with few shared locals; then the others one by one | the largest single function that is new growth, needs the most care, so with a suite of its own |
| C | rank 3 and rank 10: moves of the live user and of the station coordinates | low risk |
| D | the shared helpers of section 4 whose bodies are equal | small commits, each file keeps its convention |
| E | the cuts of ranks 2, 3, 6, 7, 8, 9, 12 | each function on its own commit |
| F | rank 13, then ranks 14 and 15 and 11 when free | after the files around them are quiet |
| G | section 5 | on the managing session's word, best right after a round is merged and before the next one is cut |

The task's order would put `networkSetup_` first by size. Batch A goes before it because it proves the method (branch, suite,
equality) on moves that cannot change behaviour.

Checks per move: `git diff --color-moved=dimmed-zebra` shows only moved lines and new file heads; the static helpers a file
needs move with it or gain one owner; comments that name a moved file are updated in the same commit
(`tests/test_amb_level_check.cpp`, `tests/test_pb_step_translate.cpp`, `tests/test_if_phase_ref_gate_defaults.cpp`,
`tests/test_station_info_fast_scan.cpp`, `docs/onboarding/where_new_code_goes.md`, `docs/onboarding/02_code_tour.md`). These tests
name the files in comments only; none was found reading its source text. The `CLAUDE.md` rows that name a file whose content
moved are proposed in the package, not edited. `scripts/rt_seam_gate.ps1` is the engine's own four-arm check and is
offered to whoever runs the equality.

What the 44-run equality must cover for batch A and C: arms with the three-carrier test, the geometry-free jump test, the keep
tests, the gross-row test and the unsettled float **on**, and one live or replayed user. A default-off path that no arm
drives is proven only by the unit suite, and the package will say which.

## 9. Not verified at the survey

No build and no test had run on this branch when the survey was written. The list of active writers comes from unmerged branches and dirty worktrees
as of 08:15 on 2026-12-21; a session that has written nothing yet would not show. The equality of the duplicated blocks was
read from the statement comparison, not compiled; only the beta functions were compared line by line.

## 2026-12-21 (afternoon): batch A, the real-time engine's moves

**Base and branch.** Thirteen commits on `4a46963` (round 47's sources): `3eb9ac2` this card, then ten moves, one commit for
the banners and includes of the four files moved from, one for the comments and onboarding pages that name a moved file.
The integration branch at `28a1a7f` (round 47 merged; against `4a46963` it changes two test files only) is merged in as
`f04150b`, without a conflict. The four lints pass at `f04150b`: `nom_epoch_lint.py`, `nom_n4_verify.py --whole`,
`tests/support/gen_config_dump.py --check`, `docs_record.py verify`.

| commit | moved into | functions moved, all equal |
|---|---|---:|
| `1ded110` | `RealTimeEngineThreeCarrier.cpp` | 6 |
| `27ea30b` | `RealTimeEngineGfJump.cpp` (the geometry-free jump test, its witness and the pair step) | 16 |
| `c4e3df7` | `RealTimeEngineWindUpRestart.cpp` | 3 |
| `37ee73c` | `RealTimeEngineKeepHolds.cpp` (datum-change keep, mark keep, unsettled float) | 7 |
| `f2d0739` | `RealTimeEnginePhaseBiasStep.cpp` | 9 |
| `81149a5` | `RealTimeEngineNetworkAtmosphere.cpp` | 6 |
| `0918e78` | `RealTimeEngineDetachedHold.cpp` | 11 |
| `d8c8f96` | `RealTimeEngineAmbLevel.cpp` | 3 |
| `a49f4e8` | `RealTimeEngineUnrecorded.cpp` | 3 |
| `2d9d98b` | `RealTimeEngineGrossRows.cpp` | 3 |
| `70ee9bf` | banners and includes of the four files moved from | 0 (comments and includes only) |
| `569f48c` | comments, `docs/onboarding/where_new_code_goes.md`, `docs/onboarding/02_code_tour.md` | 0 (comments only) |

Lines: `RealTimeEngineSlipQc.cpp` 1,247 to 378, `RealTimeEngineSsrBreaks.cpp` 1,902 to 739, `RealTimeEngineEstimate.cpp`
1,515 to 622, `RealTimeEnginePrepare.cpp` 859 to 229.

**The move proof** (`move_proof.py` in the gates folder, one output per commit in `proofA/<commit>.txt`, list
`proofA/summary.txt`). For each commit it reads every changed file before and after and checks three things: every function
body is found again character for character apart from indentation, with nothing left out or doubled; every non-blank line
gone from one place is found in another, so a move loses no line, and the new lines are printed in full (for a move: the new
file's head and its namespace lines only); the code without comments and `#include` lines gains and loses nothing. The two
commits that change comments only are compared with comments set aside (`--comments`). All twelve commits after the card pass. The
tool fails on each of five faults put into a moved file by `move_proof_selftest.py` (one character of code, one character of
a comment, a dropped line, two lines swapped, a function doubled) and passes the undoctored commit (`proofA/selftest.txt`).
The commit bodies predate the tool and do not name the proof; this section does.

**What proves it at run time** (`RT_PROOF_PLAN.md` in the gates folder).
- The real-time gate's arm `cl` reads 2024 day 129 and waits for the managing session's ruling on a 2026 replacement; it is
  the only one of the four that reaches the producer's datum moves at the user. The three SBF arms read a capture of
  2026-06-05 (day 156), PPP without corrections; their inputs are on disk and they last ran on 2026-10-31.
- The 44-run equality set (`runs_r47eq`) drives with events the datum-change keep (9 runs), the mark keep (17), the gross-row
  test (44 tested, 1 declared), the geometry-free jump test (40 with flags) and the pair step (10 with flags); it never
  prints the unsettled float, the three-carrier test, the witness, the wind-up restart response, the level check, the
  phase-bias step paths, the file ionosphere, the wet-delay seed, the regional wire or the detached hold.
- Five key-on user arms (K1 to K5, copies of 2026 rows with only the named keys on) are proposed and not queued.
- Proven by the unit suite and the move proof only, as no existing 2026 row can drive them with a key alone: the
  three-carrier test (no row takes GPS L5 phase), the phase-bias hold reaction (no 2026 product with the hold), the
  unrecorded-satellite drop and the third-signal rule.

**Not done in batch A.** No compile, no unit suite, no self test, no Release, no real-time gate, no equality. The Debug build
and the suite are queued behind the other workers' tickets; the Release and the 44-run equality are the next session's
first step.

**The managing session's answers of 2026-12-21 to section 7.** (1) `AmbiguityResolver.cpp`, `.hpp`,
`AmbiguityResolverWideLane.cpp`: free, batch F as planned. (2) `RaimWithinEpoch.cpp`: a late batch, pure moves only, after
round 46b is merged, on a new word. (3) `RingFixDecide.cpp`: not free; round 48 edits it; stage S4 of the serial split is
sequenced, not being written. (4) `carry/Inject.cpp`: free, with a check before the start. Files of rounds 46b and 48, of
card PCE (the network's time-difference slip test, the satellite clock step path of the clock anchor) and of the review
branch for `main` wait; the list is in `STATE_FOR_NEXT_WEEK.md` in the gates folder.

**Duplications left on purpose** (the managing session agreed; not to be united without a line-by-line comparison):
- the incomplete beta function in `math/StudentT.cpp`, `filter/FixingGateForms.cpp` and `realtime/MarkKeep.cpp`: different
  tolerances (3e-14 against 1e-15), iteration limits (300, 299, 500) and order of operations, so a shared one moves digits;
- the nine medians in two conventions (the upper middle element; the mean of the two middle ones), each file keeping its own;
- the incomplete gamma function of `InnovationIdentification.cpp` and `FixedCycles.cpp`; `continuousSeconds`,
  `gnssTimeOf`, `wrapPi`, `observedPhase` (two copies each) and the list joiners: not compared line by line in batch A.

**Batches B to F** were written on 2026-12-21 before the managing session's word that batch B is not started in this session.
They stay on their own branch, `refactor/monoliths-d-2026-12-21` at `336c236` (on `4a46963`, the integration branch not merged
in), not compiled, not tested and without a move proof. Four of their commits touch files that are not this card's yet:
`075f1a8` (comments in `app/Application.hpp` and `corrections/GnssCorrections.hpp`), `4e63450` (comments in
`app/Application.hpp`), `d48ec5c` and `02ab5ec` (`network/slip/GfArcJump.cpp`, the geometry-free arc drain that waits for
round 46b).

## 2026-12-21 (afternoon): the managing session's rulings on batch A's run-time proof and on batches B to F

**The real-time gate.** On batch A's Release the gate runs its three SBF arms alone (`-Arms sbf,sbf_bssd,sbf_te`). The arm
`cl` is not run: it reads 2024 day 129, and the evaluation standard allows no new run on that day, a byte comparison
included. Its replacement for this card is the 44-run equality on 2026 days, which reaches the moved datum-change keep with
satellites kept in 9 runs (`coverage44.txt` in the gates folder). A 2026 `cl` configuration (a copy of a 2026 reference arm)
is an open item for the next session to propose; `config/_rtseam_cl.json` is unchanged.

**The key-on arms K1 to K5** are approved as listed. Their reference set runs on `m1218r47`
(`gnss_processor_m1218r47_eq.exe`, sha256[:16] b8ceba27e615d0b5) in `D:/GnssProcessorSupport/runs_r47on`, one ticket at
priority 9, and is kept for every later batch. Each folder holds its `arm.json` and `arm_diff.txt`, the keys that differ
from its base row (the named keys and the product path into its own folder); the maker is `karms/make_k_arms.py` in the
gates folder. The three paths no 2026 row can drive (the three-carrier test, the phase-bias hold reaction, the
unrecorded-satellite drop with the third-signal rule) are named in every package as resting on the unit suite and the move
proof only.

**Batches B to F** (`refactor/monoliths-d-2026-12-21`, 55 commits) are taken over batch by batch, not redone. The branch is
rebuilt on batch A's tip after batch A is merged into the integration branch, one batch at a time, each its own package. Left
out and deferred:

| commit | reason |
|---|---|
| `075f1a8`, `4e63450` | comments in `app/Application.hpp` and `corrections/GnssCorrections.hpp`, files of the review branch for `main` |
| `d48ec5c`, `02ab5ec` | `network/slip/GfArcJump.cpp`, whose geometry-free arc drain waits for round 46b |
| `b4084b3` | it changes the order of two steps of the live user (the error line written before the stop handler is removed): a change of behaviour that needs its own decision |
| `cd75cdc`, `5334e53` | dependent: without `d48ec5c` the emitter's stage cut conflicts on its lines in `NetworkProductEmitter.cpp`, and `5334e53` moves what `cd75cdc` made |

The other 48 commits apply to `8744ecf` without a conflict when the seven are left out (a replay without a branch,
`proofD/replay.txt`; not compiled). The move proof was run on all 55 (`proofD/<commit>.txt`, with comments and without):
twelve are moves (seven pass; `757cb64` and `5334e53` pass with their banners set aside; `04812d0`, `08806ae` and `b7fe38e`
move functions out of a file's anonymous namespace or `static` into a header, with bodies equal, which the tool's scope rule
reports as a failure), five change comments and includes only, two docs only, one wraps long lines, and 35 cut a function,
give one owner to a helper or gather run state into a struct. A cut cannot pass a character-equal proof: its proof is the
suite, the 44-run equality, the three SBF arms and K1 to K5, and each package says so. Three groups of moves move functions
that a cut created (`1e98f35` to `2994166` after `c2cce33` and `04812d0`; `757cb64` after `75f3408`; `5334e53` after
`cd75cdc`): those moves follow their cut. The list of files with a writer is checked against the integration branch before
each batch.

## 2026-12-21 (afternoon): batch A's Debug build and unit suite

On `4f41490` (batch A merged with `int/2026-12-01` at `28a1a7f`), through the run gate, judged by the logs:

| check | result | record |
|---|---|---|
| Debug build of every target | ran to its last link step; no `FAILED:` line, no compiler error | `batchA/debug.out` |
| compile of the 14 source files batch A added or changed, alone | passed | `batchA/plain.out` |
| unit suite `gnss_tests`, four shards | 6,919 cases in 1,042 suites: 6,812 passed, 107 skipped, 0 failed (the same number of cases as the integration branch's suite of round 47) | `batchA/suite/summary.txt` |
| `gnss_simulator_selftest` | 99 of 99 passed | `batchA/selftest.out` |

Paths are under `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/`. A first attempt of the build was stopped
by mistake: the build wrapper returns 1 under Windows PowerShell when `vswhere` writes to stderr, and the first script read
that exit code; its log shows no error. The second attempt reads the log instead. Both Debug trees were removed after the
suite. The Release build, the three SBF arms, K1 to K5 against their reference set and the 44-run equality are the next
session's first step.

## 2026-12-21 (evening): batch A's run-time proof on `c99405b`

`int/2026-12-01` at `c99405b` (round 49) is merged into the branch (`57465f4`), without a conflict. The only files changed on
both sides are `CMakeLists.txt` and `docs/refound/CARDS.md`; none of the engine files batch A moves changed in rounds 46b to 49. The
move proof was run again on the twelve commits (twelve pass) and on batch A as one commit on top of `c99405b`: 230 functions
before and after, 67 in another file, no code line gone, 20 new (the ten new files' namespace lines). The epoch lint, the run-state
check over the whole struct, the configuration dump check and the docs verify pass on `57465f4`.

Release of `57465f4`: `gnss_processor_mnrA.exe`, sha256[:16] 8df8920a893890a3, against round 49's `gnss_processor_m1221r49.exe`
(c916f7da4d8d11e0). The forecast (every bar equal) was written before the link (`FORECAST.md`).

| bar | result | record |
|---|---|---|
| three SBF arms (`sbf`, `sbf_bssd`, `sbf_te`; capture of 2026-06-05) | equal: every CSV to the byte, the console and the logs with times and paths masked | `check_sbf.txt` |
| the arm `cl26` (P381 on the Oregon network, 2026 day 318, 15:00 to 18:00), both engines captured in one worktree | PASS: the 5 CSVs equal to the byte, every log equal under the masks, 360 epochs each | `check_cl26.txt` |
| K1 to K5 (2026 days 316, 147, 145) against `runs_r49on` | 0 of 5 differ; the 30 files that are not logs equal to the byte, 637,668 log lines equal with times and paths masked | `check_k.txt` |
| the 47 equality runs against `runs_r49eq`, all strict | not run on this engine: one equality serves batch A and the split of `PppModel`, whose engine holds batch A. Batch A's own is run only if that one differs | the split's section |

Paths are under `batchA/proof_r49/` of the gates folder. The reference set of K1 to K5 was made again on round 49's engine;
it equals the set made on round 47's (0 of 5 differ, the same comparison, `k_r47on_r49on.txt`).

The arm `cl26` (`D:/GnssProcessorSupport/gates/rtseam_cl26/README.md`) takes the place of `cl`, whose data are of 2024 and
which was not run: it drives a generation change, phase-bias, code-bias and clock discontinuities, a clock re-reference and a
datum change with satellites kept. The Debug suite was not run again on `57465f4`: batch A is the first piece of integration
round 50b, whose Release, whole Debug suite and equality are the combined check. The three paths no 2026 row drives (the
three-carrier test, the phase-bias hold reaction, the unrecorded-satellite drop with the third-signal rule) rest on the unit
suite and the move proof only.

## 2026-12-21 (evening): `PppModel` split into four files, and 13 forwarders cut

Branch `refactor/pppmodel-split-2026-12-21`, from `57465f4`. `PppModel.cpp` had 2,672 lines and held four concepts; it now
holds the construction, the state's start, the epoch loop and the corrections both observation paths share.

| commit | content | proof |
|---|---|---|
| `3e83db2` | the RINEX-prefix-to-band table leaves the unnamed namespace and is declared in `PppModel.hpp`: two of the new files read it | body equal; the tool reports the one intended change of scope as a failure |
| `6497120` | `PppModelSignalSelection.cpp` (991 lines): which signals of one satellite are used this epoch | 13 functions moved, all equal |
| `bbd0daf` | `PppModelCanonicalSignals.cpp` (636): the one signal that stands for a band over the run, and the declared latch | 9 moved, all equal |
| `4336738` | `PppModelObservableForming.cpp` (504): observed and modelled values of the selected signals | 7 moved, all equal |
| `3e9b000` | banner and includes of `PppModel.cpp` (638 lines left); two texts name the new files | comments and includes only |
| `faf4036`, `64c920e`, `60370ad`, `1874f34`, `f1a7d44` | 13 one-line forwarders cut, one owner a commit; the callers reach `antenna()`, `getCorrections()` and `pppUtils()` | none by comparison: a cut changes its callers, so its proof is the unit suite and the run-time equality |

`antenna()` gains the non-const form `getGeometry()` already has, for the three members that arm or walk the wind-up.
Of the 25 forwarders surveyed, 13 are cut and 12 remain:

| forwarders | reason |
|---|---|
| `windUpRecords`, `restoreWindUpRecords`, `wasAtxSubstituted`, `wuRestarts`, `clearWuRestarts`, `windUpCensus`, `windUpBridgeCounters`, `windUpBridgeEvents` | wait: a caller is in a file with another writer (`StationMemory.cpp`, `PppEpochSteps.cpp`, `SlipQc.cpp`, `SlipQcRunEnd.cpp`) |
| `setSsrStore`, `setSsrOrbitStore`, `setSsrClockStore` | stay: each sets the geometry's corrections and the model's own together, so it is not a forwarder |
| `setGlonassSlots` | stays: the one writer of the slot map, while `pppUtils()` is read-only on purpose |

**The band table** (`getSystemToBands`). Its type does not change: a function that returns a reference to a `const std::map`
held as a constant static inside the function. Before and after, the table is built at the first call, once, under the
language's lock for such statics; it is neither a compile-time constant nor built at program start. The one change is the
function's linkage: internal to `PppModel.cpp` before, external in the namespace after, with one definition
(`PppModelSignalSelection.cpp`) and one declaration. Its four reads are in the bodies of `getAllowedBandDigits`,
`buildFrequencyBandMap`, `selectUncombinedSignals` and `decideConstellationCanonicals`; no `PppModel` object and no call of
`getAllowedBandDigits` stands at namespace scope, so nothing reads the table before `main`.

**The non-const `antenna()`.** Four calls use a member that changes the antenna model: `enableWindUpTracing`
(`PppSetup.cpp` 406), `enableWindUpCensus` (`PppSetup.cpp` 413, `ApplicationNetworkSetup.cpp` 1118) and, in a unit test,
`walkWindUp` (`test_windup_restart_response.cpp` 229). These are the wind-up trace, census and accumulator that the cut
forwarders gave before. The other calls through `antenna()` in the program use members declared `const`, and
`RealTimeEngineCarry.cpp` binds a const reference. A caller that holds a non-const `PppModel` could now change the antenna
model in other ways; none does.

**Proof at run time and by the suite.** Release of `f1a7d44`, which holds batch A on `c99405b`, against round 49's
`gnss_processor_m1221r49.exe` (c916f7da4d8d11e0). The forecast was written before the Release was queued (`FORECAST.md`).

| bar | result | record |
|---|---|---|
| Release build, every file that includes `PppModel.hpp` | built without an error; 4 compiler warnings, the same four as batch A's build; exe sha256[:16] b7159811373f8d1d | `release.out`, `markers.log` |
| three SBF arms | equal: every CSV to the byte, every log under the masks | `check_sbf.txt` |
| the arm `cl26` | PASS: 5 CSVs equal to the byte, every log under the masks, 360 epochs each | `check_cl26.txt` |
| K1 to K5 against `runs_r49on` | 0 of 5 differ; 30 files that are not logs, 637,668 log lines | `check_k.txt` |
| the 47 equality runs against `runs_r49eq`, all strict: for batch A and the split together | 0 of 47 differ (43 user runs, 4 networks); 332 files that are not logs, 12 of them differing in timing columns only; 4,608,776 log lines | `check_users.txt`, `check_nets.txt` |
| whole Debug build and unit suite | 6,949 cases in 1,055 suites: 6,842 passed, 107 skipped, 0 failed. Against batch A's run on the base before: 32 new cases and 2 dropped, all from c99405b, and the same 107 skipped | `debug.out`, `suite/summary.txt` |
| `gnss_simulator_selftest` | 99 of 99 | `selftest.out` |

Paths are under `split/proof_s/` of the gates folder; move proofs, scripts and the table of callers are in `split/`. The epoch
lint, the run-state check over the whole struct, the configuration dump check and the docs verify pass on `f1a7d44`. The
captures of the SBF arms and of `cl26` were made in batch A's worktree beside round 49's, whose configurations and gate
scripts are the same files. Nothing is renamed: `PppModel` keeps its name until the managing session's word.

## 2026-12-21 (evening): open row, write access through `PppModel::antenna()`

**Open.** Write access to the antenna model is now open to any holder of a non-const `PppModel`, and only review guards it.

| caller | member it uses |
|---|---|
| `src/core/app/PppSetup.cpp` 406 | `enableWindUpTracing` |
| `src/core/app/PppSetup.cpp` 413 | `enableWindUpCensus` |
| `src/core/network/driver/ApplicationNetworkSetup.cpp` 1118 | `enableWindUpCensus` |
| `tests/test_windup_restart_response.cpp` 229 | `walkWindUp` |

**How far the access reaches** (read in `Antenna.hpp`, which narrows the sentence "in other ways" of the section above). Six
public members of `Antenna` change something, all of them the wind-up: `enableWindUpTracing`, `enableWindUpCensus`,
`clearWuRestarts`, `walkWindUp`, `restoreWindUpRecords` and `setWindUpSatStateProvider`. `PppModel` passed the first five on,
publicly, before the split (`57465f4`), so only `setWindUpSatStateProvider` is newly open; its one call is inside `PppModel`'s
own construction. The phase-centre tables have no public member that changes them, and the object cannot be assigned, because
it holds references.

**For a review.** A new call of one of the six through `antenna()` outside the table is read as a change of who writes the
wind-up; a new public member of `Antenna` that is not `const` widens the access and is named here. When the five forwarders
that wait for round 50 are cut, `clearWuRestarts` joins the table with its caller. The row closes when the wind-up state has an
owner of its own, or when the managing session accepts review as the guard.

## 2026-12-21 (evening): round 50 in both branches, and the five forwarders that waited for it cut

`int/2026-12-01` at `e19ef8f` (round 50) is merged into batch A's branch (`34fb804`), and that tip into the split's (`0340dc0`). The
one conflict was in `docs/refound/CARDS.md`: the entries of MNR, ESU and PCE are all kept, ESU's in round 50's words. The only
source-side file changed on both sides is `CMakeLists.txt`.

| check | result | record, under `after_r50/` |
|---|---|---|
| the change of each piece against int, before (`c99405b`) and after (`e19ef8f`), code only | the same patch for batch A and for the split (`git patch-id`) | |
| move proofs of batch A's twelve commits, and batch A as one commit on `e19ef8f` | 13 PASS; 230 functions, 67 moved | `proof/summary.out` |
| move proofs of the split's five commits | as before: four PASS, `3e83db2` with its one intended change of scope | `proof/summary.out` |
| epoch lint, run-state check over the whole struct, configuration dump check, docs verify | pass on both branches | `lintA/`, `lintS/` |

`5691470` cuts `windUpCensus`, `wuRestarts`, `clearWuRestarts`, `windUpBridgeCounters` and `windUpBridgeEvents`: sixteen calls in five
files ask `antenna()`. Of the 25 forwarders surveyed, 18 are cut and 7 remain: `windUpRecords`, `restoreWindUpRecords` and
`wasAtxSubstituted` wait for files with another writer, and the four setters stay.

| check of the cut | result | record |
|---|---|---|
| syntax check without the precompiled header, every source and test file the split changes | 18 files, 0 failed | `syntax_2.txt` |
| calls of a cut member left, in the split's tree and in its trial merge with each other piece of round 50b that touches code | none | |

The cut is not built and not run: its Release, Debug suite and equality are those of round 50b.

**The open row on `antenna()`** gains the callers of `clearWuRestarts`, one of the six members named there:

| caller | member it uses |
|---|---|
| `src/core/network/slip/SlipQc.cpp` 2124 | `clearWuRestarts` |
| `src/core/realtime/RealTimeEngineWindUpRestart.cpp` 103 | `clearWuRestarts` |

## 2026-12-21 (evening): batch B, `networkSetup_` as a table of nineteen stages

Branch `refactor/network-setup-2026-12-21`, from the split's tip `d2b880b`: branch d's `c2cce33` to `98cb79b` laid on it one by
one, with the five lines the split of `PppModel` had changed (four calls that now ask `antenna()`), then three commits of
comments. `networkSetup_` was one body of 1,893 lines. It is now a loop over the table `kNetworkSetupStages`, twelve lines
long. The stages are declared in `include/network/driver/SetupStages.hpp` and stand in five files by concern. The longest
function left has 124 lines.

| commit | class | content | proof |
|---|---|---|---|
| `d3bd1a5` | cut | `networkSetup_` becomes nineteen stage functions and their table | expansion, below |
| `4ddb1d3` | move, change of scope | 18 stages lose `static` and are declared in `SetupStages.hpp` | bodies equal; the tool reports the 18 intended changes of scope as a failure |
| `e25c95d` | move, follows its cut | `SetupIngest.cpp`: roster, sync, window, satellite health | 8 functions moved, all equal |
| `11a5380` | move, follows its cut | `SetupProducts.cpp`: a priori products, ionosphere and code-bias datum inputs | 3 moved, all equal |
| `bd0c171` | move, follows its cut | `SetupStations.cpp`: coverage gates, station build, summaries, their run-end reports | 10 moved, all equal |
| `1b49718` | move, follows its cut | `SetupProductSink.cpp`: the emitter, the product file and its contract | 2 moved, all equal |
| `2120c07` | move, follows its cut | `SetupUser.cpp`: the built-in user | 2 moved, all equal |
| `85273f0` | cut | the station stage as one build per station, by steps | expansion |
| `5f01272` | cut (rename) | `joinNames` of these stages is `stationNameList`: another file has a `joinNames` | expansion |
| `90c6560` | cut | the a priori and ionosphere stages by steps | expansion |
| `23fb4b8` | cut | the emitter and product-file stages by steps | expansion |
| `5e7c741` | comments, includes | the banner and includes of `ApplicationNetworkSetup.cpp` (192 lines left) | equal with comments set aside |
| `b002655` | comments | twelve comments that cited a card say the thing itself; two lose an old indentation | equal with comments set aside |
| `d89ed12`, `f8ad0a8` | comments | how a stage fails, what the stages share outside the setup's result, three banners that claimed too much, and comments that a cut or a move had left beside the wrong thing | equal with comments set aside |

The five moves follow the cut that made their functions: the one place where the order "moves first" cannot hold.

**The cuts, proven as one.** A cut cannot pass the character comparison. `expand_proof.py` puts every stage and step back in
place, in the order they are called, and compares the statements in order with the old body. Of its 892 statements 821 stand in
the new code in the same order. The 71 others were read one by one. They are the bindings at the head of a stage; a parser taken by
reference where it was a pointer; `st.name` for `cfg.name`, which it was just set from; guards and branches written as early
returns; the enumerator behind a `bool`; locals that became fields with the same type and default; and blocks that lost their
braces. The old body has 22 `return 1` and one `return 0`, its last statement, so no stage can pass on where the old setup stopped. It has no
static and no `try`. The six functions beside it, and the lambda that became `stationNameList`, are equal token for token. Twelve
faults put into scratch copies, one at a time, were all reported (`expand_control.txt`).

**The independent check.**
Seven agents each read one part of the batch at `b002655`. They were told to refute that the behaviour is the same, and were not
told the result above. An eighth tried to refute their findings, and a ninth looked for what they had not examined. None found a
change of behaviour. The ninth made a second proof, independent of the first: both programs as graphs of statements and branches,
each step entered where it is called (`review/tools/critic/`). The graphs are equal at every commit of the batch: 595 nodes for the
setup, and 136 for the build of one station, with `st.name` read as `cfg.name` in nine places. The comparison was repeated here up to
`f8ad0a8`, and a refusal made to pass on in a scratch copy makes the graphs differ.

The agents reported 19 findings, several of them the same one. One is on the optional unity build (below). The others stand in
comments and pages. Some were statements of the batch's own that were not true of the code: one said that a replay rebuilds the producer's emitter from the contract, while six of its rules
travel in no field. Others were comments that a cut or a move had left pointing at the wrong place. `d89ed12` and `f8ad0a8` correct
all that stand in the batch's files.

| check | result | record under `batchB/replay/` |
|---|---|---|
| move proofs, plain and with comments set aside | as in the table | `proof/` |
| epoch lint, run-state check over the whole struct, configuration dump check, after each commit | all pass; an undeclared entity write put into `SetupStations.cpp` of a scratch copy fails the epoch lint, so the new files are in its view | `lints.txt`, `lints_2.txt`, `lints_3.txt`, `lint/` |
| syntax check without the precompiled header, one slot, every source the batch changes | 6 files, 0 failed at `d89ed12`; the one code commit after it changes comments only | `syntax_B2.txt` |
| trial merge with round 50b's assembled branch (`72450cf`) and with int (`d6ee868`) | no conflict; the six sources come through unchanged, and `CMakeLists.txt` is the only file of the batch that the round also changes | |

**Left out.** `075f1a8` names the new files where 18 other files named the old one (comments and two onboarding pages).
`Application.hpp` and `GnssCorrections.hpp` among them have another writer, so it waits. The independent check found more such
pointers in living pages, script comments and configuration notes; all are listed, with the place each should name now, in
`batchB/OWED_POINTERS.md` of the gates folder. None is executed.

**For a unity build.** The five new sources move the later files to other batches of 16. The scan (`scripts/unity_scan.py`) names
no collision at the batch's tip that int `e19ef8f` does not have already, and none in a file of this batch
(`unity_tip_vs_int.txt`).

**Not done.** The batch is not built, not linked and not run. Its Release, the Debug suite, the SBF arms, `cl26`, K1 to K5 and the
equality follow round 50b's merge, on the managing session's word; the batch then takes `int/2026-12-01` in first.

**What those bars can see.** Of all of them only the four network runs of the equality enter the setup, and no unit test calls a
stage. The four runs print 29 of the 99 messages in the six files (`log_reach.txt`). They print none of the broadcast a priori
(`brdc_rts`, `sp3_brdc_clock`), of the network's own ionosphere field, of the external map, of the coverage gates and of the
satellite health, and no refusal. For these the comparisons above are the only proof, unless short arms are added.

## 2026-12-21: continued in card MNR2

Batches C to F and the two large headers continue in card [MNR2](MNR2-BATCHES-C-ON.md): this file is close to the 60 KB bar.
