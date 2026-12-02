# EPC: where the engine's time goes, and the largest parts cut at identical output

**STATUS**

- **id:** EPC
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the author's words of that day ("Can we target the most time consuming parts to optimize and increase efficiency? We run so many tests that improvements will pay off quite soon."; earlier: "a GPS-only network run in a few seconds"), relayed by the managing session. Stage 1 measures and changes nothing: the GPS-only network run (55 stations, 30 s, 6 h: 272 s wall, 215 s in the epoch loop), the fixing user start (34 s) and the loop around the engine (builds, the unit suite). Stage 2, on the managing session's word after the stage 1 report, cuts the largest parts one change per commit, each proved identical in products and every trace.
- **dates:** 2026-12-01 (pre-registered; stage 1 results; stage 2 first turn: the wait policy and changes 2, 3 and 4; second turn: engines at once and the parsed-product cache; third turn: the linear SP3 duplicate check, the SP3 and clock readers fixed, the lean-profile ranking; overnight: the antenna entries found once, the lean development overlay; 2026-12-02: the single-receiver PPP path on the Nome day, the Eigen thread count, the satellite code-bias seed fixed)
- **knobs / posture:** none. No key changes meaning, no generated golden file changes what it arms, no diagnostic is removed.
- **code:** branch `perf/epoch-cost-2026-12-01` from `int/2026-12-01` at `1fd9dd8`, worktree `D:/GnssProcessorSupport/worktrees/perf`, one Release build tree.
- **run dirs:** scripts, tables and outputs in `D:/GnssProcessorSupport/gates/perf_2026-12-01/`.
- **source:** the managing session's order of 2026-12-01; its reading of `D:/GnssProcessorSupport/runs_gps/_rap_gsr_l00_n145_6/stdout.txt` (tables "Network (D0)" and "Network (D0b)"); the earlier performance record: card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), card [PSM](PSM_perf_scaling_300_2026-11-19.md).

**Outcome.** Stage 1 (measurement): the GPS-only 6 h network on 2026 day 145 uses 960 s of CPU, 44 % of it idle OpenMP workers; its main thread bounds the run. Stage 2 (products and every trace identical on the reference arms): `OMP_WAIT_POLICY=PASSIVE` halves an engine's CPU; shared GPT3 grid and clock index (15 s, 1 GB off a network start); the parsed-product cache (7.4 of a user start's 16.6 s of CPU); the linear SP3 duplicate check (4.8 s more). The SP3 reader lost each file's first epoch and the clock reader the first record after the header: both fixed, which gives a single-SP3 start its 00:00 node back (20 m to 1.4 m at the first epoch). Committed on the branch, not merged.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Where does the time of the engine go in the runs this project repeats most, and which plain changes cut the largest parts without moving any output?

The starting figures (the managing session's reading of `_rap_gsr_l00_n145_6`, GPS L1/L2, 55 stations, 30 s, 6 h, 4 threads): run wall 272 s, of which the epoch loop is 215 s (720 epochs, 298.9 ms each) and about 57 s lie outside it. In the loop: assembly 40.7 s, reduce 4.7 s, solve 0.4 s, covariance inverse 1.3 s, covariance consumers 17.5 s and "other" 150.8 s, of which slip scans 34.4 s, the frame diagnostic 26.1 s, pre-assembly 16.6 s, solution preparation 16.3 s, stash status 12.9 s, leveling 10.9 s, solve glue 8.5 s, roster 6.5 s, emit-store 6.0 s and RAIM 4.5 s. The run writes 415 MB of trace files. A user start (3 h from 03:00, one receiver) takes 34 s.

## 2. What is not retried

From card PES and the project's performance notes: the deterministic parallel stages of card PES are already armed (`parallel_station_normals`, `parallel_schur_columns`, `parallel_redundancy_census`, `parallel_carry_harvest`, `parallel_iono_traces`, `parallel_coupling_prepare`, `sbasis_values_first`); 1 s at 300 stations by optimization alone is closed (card PSM); a fused product split into a parallel product and a serial add rounds differently (the GMG^T trap); a split matrix product keeps every element's arithmetic only with one depth panel; every OpenMP region uses one team size; dual against triple frequency is not a speed lever. Switching diagnostics off or onto a cadence is not this card's work (it belongs to the fast lane of another session); here they get cheaper and stay.

## 3. Stage 1: measure (no engine change)

1. The network run: the time outside the loop broken into its parts (observation files, products, antenna and static data, set-up, run-end reports); inside the largest blocks, the hot functions by a sampling profiler or the engine's own section timers; the share spent formatting and writing text.
2. The user start: the same for its 34 s (inputs and product replay, the epoch, logging, traces).
3. The loop around the engine: Release and Debug build times (full and after a one-file change), the unit suite by shard, what a worker waits for between an edit and an answer.
4. A ranked list: seconds saved per evidence row and per short check, the risk of each change and the files it touches; the first five proposed.

Timing rule: on the shared machine wall time moves by a factor of three or more with load, so stage 1 quotes the process's CPU time and the engine's own section timers, and a timing that is quoted is repeated on an idle slot. Runs are Release only and go through the run gate `D:/GnssProcessorSupport/gates/run_queue/slots.py`.

## 4. Stage 2: optimise (on the managing session's word)

- One change per commit; the commit message gives the CPU seconds before and after (three repeats).
- Output identical: products and every trace byte for byte, proved per change on one 2 h field arm and one 2 h simulator arm (for a user-side change, the simulator user and two field starts). A change that cannot be made identical is not made; it is proposed separately with what moves and why.
- Plain changes a newcomer can follow: avoid repeated work, buffer and format text once, hoist what is constant over an epoch, reserve and reuse storage, read only the hours a run uses. Parallel work only in the deterministic form of card PES, with its identity proof.
- Files other sessions are editing are not touched until the managing session says they have landed: `network/slip/GfArcJump.*` and the PASS A scan stages, `network/qc/RaimWithinEpoch.*` and the slip funnel, `network/ar/RingFix*`, the user's fixing gates and the real-time seams, the attitude model.
- At the end, one adoption row: the six 6 h networks and the 85 fixing starts on the armed lineage with the optimised engine, products identical to the lineage's baseline row, with the times before and after.

## 2026-12-01: stage 1 results (measurement only, no engine change)

**Engine and method.** `gnss_processor_epc0.exe`, the Release build of `perf/epoch-cost-2026-12-01` at `29ba546` (sources of `int/2026-12-01` at `1fd9dd8`), sha256[:16] `22b66e4e08bc4edb`, kept with its PDB in `D:/GnssProcessorSupport/gates/perf_2026-12-01/exe/`. Four runs through the run gate at priority 3, one after another in one slot, each once: the GPS-only reference file of 2026 day 145 for 2 h and 6 h (`golden_field_gps_n145_refound.json`, 55 stations, 30 s, 4 threads), the GPS-only simulator file for 2 h (60 stations), and one fixing user start built as the evidence row builds them (ARHT00ATA, 3 h from 03:00, replaying the products of `runs_gps/_rap_gsr_e_on10_n145_6`). CPU time is the process's own (GetProcessTimes); the function tables come from the Visual Studio standard collector (system-wide CPU sampling at 1 ms with stacks, no elevation) decoded by xperf with the engine's PDB (`timed_run.py`, `etl_report.py`, `stage1_table.py`, `butterfly.py` in the gates folder). The sampled CPU of each run equals its measured CPU within 1.1 %. The machine was loaded throughout (all 20 logical processors at 90 to 100 % in the profiles), so the wall times below are loaded times and no wall figure is offered as a result; no idle repeat was taken.

**Table 1. The four runs.**

| Run | CPU (s) | of which kernel | OpenMP idle wait | Main thread | Loop wall (engine) | Wall (loaded) | Peak memory | Traces |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 2 h field | 238.3 | 47.9 | 94.0 | 84.4 | 50.4 s | 86.5 s | 2.5 GB | 137 MB |
| 2 h simulator | 241.6 | 49.3 | 101.4 | 82.7 | 53.0 s | 99.0 s | 2.1 GB | 139 MB |
| 6 h field | 959.8 | 202.7 | 425.1 | 279.6 | 229.0 s | 286.5 s | 4.3 GB | 411 MB |
| user start | 16.6 | 2.4 | 1.9 | 14.5 | (no loop table) | 15.4 s | 0.6 GB | small |

Three facts carry the rest. (1) The main thread is busy for nearly the whole wall time (279.6 s of 286.5 s on 6 h): the run is bound by its serial main thread. (2) The OpenMP worker threads spend most of their time waiting: 425 s of the 6 h run's 960 s CPU (44 %) is samples of idle workers in the runtime's wait path (VCOMP140 into Kernelbase and the kernel). That CPU does not shorten the run; on the shared machine it is taken from the other engines. (3) Text output is small: formatting and writing the 411 MB of traces costs about 21 s CPU on 6 h (2 %).

**Table 2. Where the main thread goes (inclusive CPU seconds; nested lines overlap).**

| Part | 2 h field | 6 h field | Notes |
| --- | --- | --- | --- |
| set-up (`networkSetup_`) | 32.2 | 51.3 | most of the time outside the loop; run-end is 0.2 and 0.8 |
| products parsed (every call) | 15.3 | 17.8 | SP3 6.2, CLK 6.5, ATX 4.7 on 6 h; parsed twice, see below |
| built-in user engine initialised | 8.8 | 11.5 | its own second parse of the same SP3, CLK and ATX (7.3 s on 2 h) |
| station models built (55, `PppModel` constructor) | 11.9 | 17.6 | |
| GPT3 grid file loaded, once per station model | 4.9 | 7.3 | the same grid read 55 times |
| satellite clock index built, twice per station model | 6.2 | 9.1 | a sort of the whole clock product each time |
| observation files read and synchronised | 2.9 | 11.4 | RINEX parsing on every thread: 7.7 and 25.6 |
| epoch loop (`networkProcessEpoch_`) | 49.9 | 224.1 | engine timers: assembly 18.6 %, covariance consumers 8.3 %, other 70.3 % on 6 h |
| measure-only observers | 11.0 | 48.7 | chain-frame observer 14.2, RHS attribution recorder 11.5, post-fit rows 9.9, redundancy census 4.1, live record 2.2 (6 h) |
| PASS B (assembly, main thread's share) | 9.4 | 42.2 | |
| PASS A slip scan (main thread's share) | 8.3 | 36.4 | in-flight files (card GFI) |
| ring-fix decision | 4.2 | 22.2 | in-flight files (cards HLA3, RFB) |
| solve glue | 3.7 | 15.9 | |
| leveling | 2.9 | 13.2 | |

On the parallel side (all threads, 6 h): assembly produce 125.3 s, PASS A station scan 90.9 s, antenna corrections 44.0 s, of which 33.5 s is searching the antenna tables by name on every observation (satellite entry 21.3 s, receiver entry 12.2 s).

**Inside the observers.** The RHS attribution recorder (armed, `network.rhs_attrib_on_trip`) copies the previous epoch's frame at every epoch: every station assembly is pushed into a vector that is emptied (`*this = {}`) and never reserved, so 6.6 s of its 11.5 s (6 h) is reallocation copies. The chain-frame observer's chord table spends 6.9 s in chord floats (the same quantity the ring-fix decision computes, card PSM) and about 1.6 s in text. The post-fit rows writer spends about 6 s of 9.9 s in per-field temporary strings and stream insertion.

**The user start (16.6 s CPU).** Engine initialisation 8.6 s (the SP3, CLK and ATX parse 7.1 s of it), the whole day's observation file read and synchronised 1.6 s, the network's products read and replayed 0.8 s, configuration and logging 1.0 s, the 360 epochs themselves 2.1 s. Five sixths of a user start is fixed start-up.

**The loop around the engine.**
- Release build (perf worktree, loaded machine, wall): full build from an empty tree 1,542 s; one `.cpp` changed, `gnss_processor` only, 110 s (compile, the core library, a 65 s link); the same change with every target 322 s (ten executables relinked, each with a full PDB of about 500 MB). Summed compile time 31,322 s over 1,075 objects: tests 19,690 s (63 %, 100 to 160 s per test file), network sources 8,079 s, other sources 3,553 s (`build/ninja_rank_release.txt`).
- Debug build and the unit suite: not re-measured (the managing session's ruling: stage 1 needs neither). The last full suite (2026-11-23, Debug, six shards): 911 s wall, shards 442 to 885 s; summed case time 4,166 s, of which the slowest 51 cases (1 %) hold 60 % and the slowest 10 % hold 91 %; the suite `NetworkArcGraphOracle` alone 1,026 s (25 %), `ConfigMemberDump` 355 s (`suite_rank_20261123.txt`).
- What a worker waits for between an edit and an answer, from these figures: a one-file engine build of about 2 minutes (5 if every target is built), a 2 h arm of about 4 minutes of CPU, and the run gate's queue, which on 2026-12-01 held 12 tickets.

**Table 3. Ranked list (CPU seconds saved, estimated from the profiles before any change is built; an evidence row is six 6 h networks and 85 user starts, about 7,170 s CPU today; a short check is one 2 h field arm, 238 s).**

| # | Change | Per row | Per short check | Risk | Files |
| --- | --- | --- | --- | --- | --- |
| 1 | Idle OpenMP workers block instead of spinning: `OMP_WAIT_POLICY=PASSIVE` in the environment of the runs (the MSVC runtime reads it) | about 2,700 CPU, not wall | about 94 CPU | low for output (scheduling only, identity still proved); wall time may rise and must be measured | none in the engine: the launchers (`scripts/rapid_arm.py`, the run tickets) or the machine's environment |
| 2 | The GPT3 grid read once and the satellite clock index built once, shared by every station model | about 100, on the main thread (wall) | about 11 | low | `atmosphere/Troposphere`, `atmosphere/Gpt3`, `corrections/GnssCorrections` |
| 3 | Faster product parsing (whole file read once, numbers converted with `from_chars`), and the observation file read only for the hours a run uses | about 450 (85 starts at about 4.5 s, plus the networks) | about 6 | medium (a parser rewrite; identity proved on every product file of the reference days, structure by structure) | `products/ProductParser`, `rinex/RinexParser` |
| 4 | Antenna table entries looked up once per satellite and receiver, not searched by name per observation | about 240 | about 7.6 | low for output | `model/Antenna` (edited by card ECA today: waits for the managing session's word) |
| 5 | The RHS attribution recorder reserves and reuses its storage | about 45, main thread | about 2 | low | `network/qc/RhsAttrib` |
| 6 | The built-in user engine reuses the network's parsed products | about 45, main thread | about 7 | low | `realtime/RealTimeEngineInit` (a real-time seam: waits for cards SMK and DFG) |
| 7 | The post-fit rows and chord-table text formatted into one reused buffer per epoch | about 35, main thread | about 2 | low | `network/diag/FrameDiag`, `network/solve/ChainFrame` |
| 8 | The coupling term lookups of the assembly produce by index instead of by string key and map walk | about 150 (estimate; needs a closer profile) | about 6 | medium (the hottest parallel path) | `network/carry/Coupling*` |
| 9 | Chord floats computed once per epoch for the ring-fix decision and the chain-frame observer | about 40 | about 3 | medium | `network/ar/RingFix*` (in flight: waits) |
| B1 | Development builds of the engine target only, and a faster-link option for development builds (certified engines keep the full link) | about 3 minutes per edit cycle | | low | `CMakeLists.txt` (option, default off), worker practice |
| B2 | A quick unit-test filter that leaves out the slowest 1 % of cases (run in full by the full suite) | about 60 % of a full suite's CPU per quick check | | low | `scripts/unit_shards.py` (a named filter) |

**Proposed first five (outside the files other sessions are editing):** 1 (measure the wall effect first, on one 2 h arm, with and without the variable), 2, 5, 7, then 3. Items 4, 6 and 9 wait for the files of cards ECA, SMK, DFG and RFB to land; item 8 needs a closer profile of the coupling rows first; B1 and B2 are tooling and can run beside them. With 1, 2, 5, 7 and 3 the evidence row would use about 3,300 s less CPU (about 45 %); the main-thread changes (2, 5, 7 and the network part of 3) shorten each 6 h network by about 30 s of its 280 s critical path, and each user start by about a quarter.

## 2026-12-01: stage 2, first turn (the wait policy; changes 2, 3 and 4)

**The turn.** Under the author's rule of 2026-12-01 (one item at a time, fast runs, no full row and no suite outside integration), the managing session gave this card one run-gate ticket at priority 4 holding all three slots (`turn3.py`, 15:41 to 16:02). Engines, Release AVX2, built in the perf worktree one on top of the other (`turn3_builds.py`, the tree restored and checked after the builds): epc0 (stage 1, `1fd9dd8`), epc2 (change 2), epc3 (changes 2 and 3), epc4 (changes 2, 3 and 4). The changes are numbered as in the managing session's order: change 2 is item 2 of table 3, change 3 is item 5, change 4 is the post-fit rows part of item 7 (the chord-table text is not touched). One repeat per case, not the three of section 4: the turn had room for one. Machine: Intel i9-9820X, 10 cores, 20 logical processors, 128 GB; every engine runs 4 threads (`parallel_max_threads`, `eigen_threads`). Wall time comes from the ticket, which held every slot of the queue; processes started outside the queue cannot be excluded.

**Identity method.** `products.txt` byte for byte; every file of `logs/` with `scripts/compare_network_run.py compare` and the mask spec `maskspec_epc2.json`: the comparator's frozen wall-clock masks, the live record's `wall_ms`, the datum graph's `ms` column (the census's own wall time, `DatumGraph.cpp`) and the run manifest's run-folder keys (`config_path`, `config_hash_fnv1a64`, `network.product_output_path`). The first pass, without the last two masks, tripped on those two files in every case, epc0 against epc0 included; the second pass passes in all eleven comparisons (`recompare.txt`). The comparator checks the `.log` files for presence only.

**Table 4. The OpenMP wait policy (engine epc0, the 2 h GPS-only field arm of 2026 day 145; outside loop = wall minus `loop_ms`).**

| Case | `OMP_WAIT_POLICY` | Engines at once | Wall s | Loop s | Outside loop s | CPU s (user + kernel) | Against case A |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A | unset | 1 | 106.5 | 69.1 | 37.4 | 314.2 (251.5 + 62.7) | |
| B | PASSIVE | 1 | 79.7 | 49.0 | 30.7 | 139.7 (135.9 + 3.8) | identical |
| C | unset | 2 | 87.5, 87.7 | 48.9, 49.0 | 38.6, 38.7 | 238.6, 239.2 (194.5 + 44.0, 195.9 + 43.4) | identical, identical |
| D | PASSIVE | 2 | 76.3, 76.5 | 45.6, 45.6 | 30.7, 30.9 | 126.4, 128.7 (121.9 + 4.5, 124.5 + 4.2) | identical, identical |

Case A is the outlier of its one repeat: its loop took 69.1 s against 48.9 s for the same engine and arm in case C, with a second engine beside it. It ran first, and a cause outside the ticket cannot be excluded, so the single-engine gain is not established. The firm comparison is C against D (the same conditions, two engines each): PASSIVE takes the CPU of an engine from 238.9 to 127.6 s (47 % less; kernel time 44 to 4 s), its wall from 87.6 to 76.4 s (13 % less), its loop from 48.9 to 45.6 s and its time outside the loop from 38.7 to 30.8 s. With PASSIVE, two engines at once (76.4 s) take no longer than one alone (79.7 s). A plausible cause of the wall gain, not proven here: each core carries two logical processors, so a spinning worker can share a core with an engine's main thread, which is the run's critical path (stage 1).

**Table 5. Changes 2, 3 and 4 (one repeat each, unset policy, the field and simulator arms run at once; epc0 field from case C, epc0 simulator from stage 1 under another load).**

| Engine | Field: wall s | loop s | outside loop s | CPU s | peak MB | Simulator: wall s | loop s | outside loop s | CPU s | peak MB | Identity |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| epc0 | 87.6 | 48.9 | 38.7 | 238.9 | 2,521 | 99.0 | 53.0 | 46.0 | 241.6 | 2,146 | |
| epc2 | 72.1 | 48.4 | 23.7 | 215.4 | 1,568 | 73.3 | 45.0 | 28.3 | 201.5 | 1,102 | identical, both arms |
| epc3 | 71.1 | 47.1 | 24.0 | 210.0 | 1,566 | 69.6 | 43.3 | 26.3 | 194.4 | 1,103 | identical, both arms |
| epc4 | 72.2 | 46.9 | 25.3 | 210.1 | 1,564 | 71.4 | 43.4 | 28.0 | 195.3 | 1,102 | identical, both arms |

- **Change 2** (commit `6f20d8c`: `Gpt3::shared`, `GnssCorrections::sharedClockIndex`, one owner for each shared table): 15.0 s less outside the loop on the field arm (38.7 to 23.7 s), more than table 3's estimate of 11 s, and about 1 GB less peak memory on both arms. The clock file carries every constellation, and each of the 56 station models held its own sorted index of it. `gpt3.log` has one load line instead of 56.
- **Change 3** (commit `901f612`, the attribution recorder reserves its per-station vectors): loop 1.3 s shorter on the field arm and 1.7 s on the simulator arm, as stage 1's 6.6 s of reallocation on 6 h scales (about 1.6 s on 2 h).
- **Change 4** (commit `28dd5ca`, the post-fit rows formatted into one buffer per epoch): loop 0.2 s shorter on the field arm and 0.1 s longer on the simulator arm; one 2 h repeat does not resolve a gain of this size (stage 1: under 1.5 s on 2 h).
- Together, under the unset policy: the 2 h field arm from 87.6 to 72.2 s of wall and from 238.9 to 210.1 s of CPU. The changes and PASSIVE were not run together.

**PASSIVE for every run.** Recommended: it is an environment variable of the engine's process, changes no key, no golden file and no output (five comparisons of five identical), halves the CPU and shortens the wall when engines share the machine. Its place is the launchers (`scripts/rapid_arm.py` and the run gate's tickets) or the machine's user environment; this card does not edit them. Limits: measured on the 2 h field arm at 4 threads only; the 6 h and 24 h networks, the many-thread runs and the user starts are not measured (a user start spent 1.9 s of its 16.6 s CPU in idle waiting in stage 1, so it gains little). A run whose parallel regions are many and short could lose wall time to waking its workers; the first rows run with it keep their wall times comparable to the rows before.

**More than three slots.** With PASSIVE an engine on the 2 h field arm uses about 1.7 logical processors on average (CPU over wall) against about 2.7 unset, and change 2 lowers its peak memory by about 1 GB, so five PASSIVE engines would ask the processor for about what three unset engines ask today (about 8 of 20 logical processors). Each engine's main thread still needs a core of its own, the machine has 10, and only two engines at once were measured. A fourth slot needs its own short test: four engines at once with PASSIVE on the 2 h arm, the wall of each against one alone, products identical; that ticket needs more than the queue's three slots, so it is the managing session's decision. Memory does not bound 2 h arms (1.6 to 2.5 GB each of 128 GB); for 6 h and 24 h runs the peak is read first (the 305-station run used 68 GB).

**One parse of the products for several user starts (proposal only; the user files are in flight on cards SMK and DFG).** One user process serving several starts would save about 8 s of start-up per start (about 690 s CPU over a row's 85 starts), but the user engine keeps process-wide stores (`ProductCache`, `SsrCorrectionStore`, `LiveEphemerisStore`) and writes to `./logs` of its working folder, so every store would need a reset between starts and the real-time initialisation files would change. Proposed instead: a binary cache of the parsed products inside `ProductParser`, keyed by the source files' paths, sizes and modification times and a format version, written under `data/cache/<YYYY-DOY>/` to a temporary file and then renamed. The first run of a day parses as now and writes the cache; later runs load it. About 6.5 of the 7.1 s parse per start (about 550 s CPU per row); it also removes the network's second parse for its built-in user, and touches no real-time seam. Each start keeps its own process. The binary round trip of a double is exact, which the identity pair proves. Risks: a stale cache (the key), two writers at once (the rename), disk space. Recommended before change 5 (the faster parser, about 4.6 s per start), on the managing session's word.

Files: `D:/GnssProcessorSupport/gates/perf_2026-12-01/` (`turn3.py`, `turn3_builds.py`, `turn3_results.jsonl`, `recompare.py`, `recompare.txt`, `maskspec_epc2.json`, the run folders `runs/_rap_epc_omp_*` and `runs/_rap_epc_id{2,3,4}_{f,s}` with their `compare_vs_*.txt` of the first pass, the build logs `build/release_epc{2,3,4}.log`, the engines `exe/gnss_processor_epc{2,3,4}.exe`).

## 2026-12-01: the trace comparison between two run folders (accepted by the managing session)

Two runs of one engine in two run folders differ in two places that are not output, so `scripts/compare_network_run.py compare` is given a mask spec that masks them on top of its frozen wall-clock set: the datum graph's `ms` column (`network_datum_graph.csv`, the census's own wall time, measured with `steady_clock` in `network/solve/DatumGraph.cpp`) and the run manifest's keys that name the run folder or hash the configuration file that names it (`config_path`, `config_hash_fnv1a64`, `network.product_output_path` in `network_run_manifest.json`). Without them the comparison fails on epc0 against epc0. The spec used by this card is `D:/GnssProcessorSupport/gates/perf_2026-12-01/maskspec_epc2.json` (the comparator's default spec plus these masks and the live record's `wall_ms`); the comparator's own default spec is unchanged. The network knobs of the manifest stay compared, so a configuration difference still fails the comparison.

## 2026-12-01: stage 2, second turn (engines at once; the parsed-product cache)

**Engines at once.** One run-gate ticket holding all three slots (`turn4.py` part 1, 16:28 to 16:36, no other ticket of the gate running): the 2 h GPS-only field arm of 2026 day 145 with engine epc4 (changes 2, 3 and 4) and `OMP_WAIT_POLICY=PASSIVE`, at 1, 2, 4 and 6 engines at once, each case once; every run's products and traces identical to epc4's run of the arm (13 of 13).

**Table 6. Engines at once (means over the engines of a case; outside loop = wall minus `loop_ms`).**

| Engines | Wall s | Loop s | Outside loop s | CPU s per engine | Logical processors per engine | All engines | Peak MB per engine |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 82.3 | 58.4 | 23.9 | 145.9 | 1.77 | 1.8 | 1,565 |
| 2 | 87.0 | 59.2 | 27.8 | 153.5 | 1.76 | 3.5 | 1,563 |
| 4 | 93.7 | 62.5 | 31.2 | 165.4 | 1.77 | 7.1 | 1,564 |
| 6 | 98.4 | 64.9 | 33.5 | 171.1 | 1.74 | 10.4 | 1,564 |

Six engines at once each take 20 % longer than one alone (the loop 11 %, the set-up 40 %) and finish six runs in the time one takes plus 16 s, five times the throughput of one engine. The absolute times of this ticket are about 10 s of loop slower than the comparable runs of the first turn, for a cause outside the gate (the run folders are on D:, a USB disk); the scaling inside the ticket is the reading. Peak memory read from the runs on disk (stage 1, engine epc0): the 6 h GPS-only network 4,288 MB (change 2 takes about 1 GB off a network run), a user start 620 MB.

**What the gate could hold (the managing session's question).** For 2 h network arms, six at once (about 10 of the 20 logical processors, 9.4 GB). For 6 h networks, the same six by the same engine and thread count, at about 3.3 to 4.3 GB each; not measured at 6 h. User starts use about one logical processor each and 0.5 to 0.65 GB; the repair row's 85 starts ran fifteen at once (five per ticket, three tickets) in 3.5 minutes, so about ten at once (one per core) keeps each start near its own speed. A count by cores fits both: a network engine as two, a user start as one, about twelve in all. The 24 h runs and the 305-station run (68 GB) still take the machine alone.

**The parsed-product cache (commit `05e6a39`, the managing session's GO).** `ProductDiskCache` (products/) keeps the parsed orbit, clock and antenna records of `ProductParser::loadProducts` in binary files under `<root>/cache/<YYYY-DOY>/parsed_products/` of the run's day; the key `files.enable_product_parse_cache` is default false (ledger row UNVALIDATED). `ProductDiskCache::staleReason` is the one validity rule: this build's format version, the kind, the same source files in the same order, each with the same path, size, last write time and FNV-1a 64 content hash. A corrupt, truncated, foreign, older or stale file is a miss that parses and says why in the `product_cache` log. Numbers are stored with their exact bytes; files are written under a temporary name and renamed. The unused antenna binary helpers of `ProductCache` are removed. Seven unit cases (suites `ProductDiskCache`, `ProductDiskCacheParser`) pass in the Release build.

**Its checks.** The first cache check ran inside the three-slot ticket `perf-turn4b` (16:39 to 17:00). It held the machine while the integration session's priority-2 build waited 866 s, so by the managing session's word the rest ran as single-slot tickets at priority 5 (`turn5.py`: build, network, users). That first check found a defect: the folder was taken from the first product file, and a run's product list starts with the day before, so the day-145 cache was written under day 144 and the user starts meant to be cold read it warm. The folder is now the observation file's day (else the first product file's), with a unit case. The identity checks then ran on the corrected engine.

**Table 7. The cache's checks (engine epc5 = epc4 plus the cache; references epc4; one repeat, process CPU, machine shared with other tickets).**

| Run | Key | CPU s | Wall s | Outside loop s | Peak MB | Against epc4 |
| --- | --- | --- | --- | --- | --- | --- |
| 2 h field network | false | 163.0 | 93.3 | 31.0 | 1,564 | identical |
| 2 h field network | true, cold (folder emptied) | 153.1 | 89.4 | 28.3 | 1,564 | identical |
| 2 h field network | true, warm | 143.2 | 73.9 | 13.1 | 1,563 | identical |
| user starts ARHT, BADG, WTZZ (mean) | false | 16.6 | 17.7 | | 517 to 644 | identical, 3 of 3 |
| user starts (mean) | true, cold (three writers at once) | 16.6 | 17.7 | | 518 to 644 | identical, 3 of 3 |
| user starts (mean) | true, warm | 9.3 | 10.7 | | 458 to 581 | identical, 3 of 3 |

A warm user start uses 7.4 s less CPU (44 %); a warm network start 19.8 s less, its set-up 31 to 13 s. A cold network start already saves 10 s, because its built-in user reads what the network part wrote. Per evidence row (six networks and 85 user starts, the cache written by the first run of each day): about 740 s of CPU. The cache of one day holds 143 MB (orbits 7.7, clocks 80, antennas 55); the antenna file is the same on every day and is written once per day folder.

**Found on the way (not changed: each moves output and needs its own card).**
- `ProductParser::parseSp3` drops the first epoch of every SP3 file: the header loop `while (getline(...) && in_header)` reads one more line after the epoch line that ends the header, so the 00:00 node and its records are skipped (on 2026 day 145, 289 epoch lines in the file; the 00:00 node is never parsed). `parseClk` has the same loop shape and drops the first record after `END OF HEADER` (no effect while that record is a receiver `AR` line).
- `parseSp3`'s duplicate check walks the satellite's whole arc for every P record (quadratic in the epochs per satellite): the bulk of the 2.9 s a 2 MB SP3 file takes. A search in the time-ordered map gives the same result in linear time, at identical output: the first candidate for change 5 if the profile still shows parsing on top. The `##` interval line is never read (its branch follows the `#` branch, which takes it first); the interval is used only for a warning.
- The observation files remain the largest uncached set-up item of a network run (`RinexParser::parse`, 25.6 s of CPU on the 6 h network).

Files: `D:/GnssProcessorSupport/gates/perf_2026-12-01/` (`turn4.py`, `turn4_results.jsonl`, `turn5.py`, `turn5_results.jsonl`, `cache_tree.py`, `changes/c5/`, `build/unit_epc5.txt`, the run folders `runs/_rap_epc_cap*`, `runs/_rap_epc_c4_ref_*`, `runs/_rap_epc_c6_*`; the first cache check's runs `runs/_rap_epc_c5_*`, read only for identity).

## 2026-12-01: correction to the SP3 finding of the second turn

The first finding above overstates the effect on a run. Read back from the day-145 orbit cache (the parsed records of the run's three SP3 files, days 144, 145 and 146, each of which runs from 00:00 to 24:00): G01 has 864 nodes, from day 144 00:05 to day 147 00:00, so only the first epoch of the first file (day 144 00:00) is missing. The 00:00 nodes of days 145 and 146 come from the previous file's 24:00 epoch. A run with its neighbouring days' files therefore loses only a node a day before it starts; a run that reads a single SP3 file loses its own day's 00:00 node. The defect in the loop stands as described.

## 2026-12-01: stage 2, third turn (the linear SP3 duplicate check; the SP3 and clock readers fixed)

**Change 6, the SP3 duplicate check (commit `6015df3`).** `parseSp3` skips a record within 1 s of a node already stored for its satellite; it walked the satellite's whole arc for every record. The nodes are a time-ordered map and `TimeUtils::continuousGpsSeconds` is non-decreasing in its order, so only the first node not before the epoch and the last node before it can be within 1 s; the check reads those two. Measured on one single-slot ticket, three user starts at once with the key off: 17.2 s of CPU with the old check, 12.5 s with the new one, 17.4 s with the old one again (means of ARHT, BADG, WTZZ): 4.8 s less per start. The first unit case placed a kept record exactly 1 s from a node; the calendar conversion's rounding (about 1e-5 s) puts such a record inside the window, in the old code too, so the case now uses 2 s.

**The two reader fixes (commits `1a00d0b` and `7426f68`, on the author's word of 2026-12-01: "A quick test is sufficient instead of a giant ladder of runs for validation. Then adopt and move on!").** Both header loops read with `std::getline` before testing `in_header`. The SP3 loop now tests `in_header` first and stops on the epoch line, and matches the `##` interval line before the `#` branch. The clock loop stops on `END OF HEADER`. Unit cases: suites `Sp3HeaderEnd` (three cases) and `ClkHeaderEnd` (two). The four that need the fix failed on the old reader; all pass after, with the duplicate-check and cache cases (28 of 28, one fixture skip). The quick test (single-slot tickets at priority 3, `turn7.py`, `turn9.py`):

- The reference pair with the three changes together, against epc4: the 2 h GPS-only field network of 2026 day 145 (cache on, emptied, so its parsed records were written) and the 2 h simulator arm are identical in products and every trace. The field run's parsed orbits are the old parser's 100,224 records plus 116, one per satellite at 2026 day 144 00:00 (the first file's first epoch), none changed. Its parsed clocks are the old 1,001,998 records, record for record: every CODE clock file in use starts with a receiver (`AR`) record. The fixes therefore land without a key.
- The single-SP3 start, which a contributor with one day of their own data runs: a GPS PPP start of WTZZ00DEU on 2026 day 145 from 00:00 to 01:00 on a data tree holding only that day (`single_sp3/data`), before (epc6) and after (epc7). The run's parsed orbits gain the 00:00 node of all 116 satellites (33,408 to 33,524 records).

**Table 8. The single-SP3 start: distance of the PPP position from the station's registry position (m).**

| Minutes from 00:00 | 0 | 1 | 3 | 5 | 10 | 15 | 20 | 25 | 30 | 60 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| before the fix | 20.21 | 18.54 | 3.59 | 6.76 | 7.62 | 6.70 | 2.86 | 0.86 | 0.55 | 0.31 |
| after the fix | 1.36 | 14.43 | 3.60 | 0.90 | 1.65 | 0.88 | 0.74 | 0.67 | 0.56 | 0.36 |

Without the 00:00 node the satellites' first orbits came from an off-centre window over later nodes, so the position stayed metres off for most of the first 20 minutes. From 30 minutes on both runs are near 0.55 m. At 60 minutes they differ by 5 cm: a float start of one hour, not converged, that took two paths. (The first minutes, 1 to 3, are the filter's start-up transient in both runs.)

**Does the parsed-product cache need invalidating (the managing session's question)?** Yes. A cache file stores the records the parser returned and its validity rule checks the source files, not the parser, so a file written before the SP3 fix would hand back orbits without the first file's first node. `ProductDiskCache::kFormatVersion` goes to 2 with the SP3 fix and to 3 with the clock fix (its comment now says it is raised when the records a parser returns change); a file of another version is a miss, parsed again and rewritten. Engines of different versions sharing one day folder rewrite each other's files until they run the same version: on 2026 day 145 a version-1 engine rewrote the day's three files at 18:52, a minute after this card's version-3 runs.

**Found on the way (not changed).** `Application::resolveData` replaces the product list with the resolver's whenever the resolver finds products, although the loader says an explicit `files.product_list_path` is left alone. The first single-SP3 attempt named one SP3 file in a list and still read three days (its runs report 100,224 and 100,340 orbit records); the reading above used a one-day data tree instead.

**The cache folder on C: (the managing session's question).** The cache sits in the data tree on C:, at `C:\GnssProcessor\data\cache\<YYYY-DOY>\parsed_products\`, one folder per run day. For 2026 day 145 it holds 143 MB: orbits 7.7 MB, clocks 80 MB (three days of 30 s clocks, every constellation) and antennas 55 MB (the whole ATX file, the same on every day and written again in each day's folder). The days in use are the GPS-only lineage's 2026 days 143 to 147 and card ECA2's days 153 to 155: about 1.1 GB for these eight days. All 25 day folders on disk (2026 days 142 to 148, 153 to 155 and 307 to 321) would reach about 3.6 GB, against 316 GB free on C: today. A file is written only by a run with the key on, and is replaced when a run with the same source list finds it stale (a changed product, another format version). Files of a source list no run uses any more stay until removed. Clearing is a delete of the folders: a run with the key on parses and writes them again. Nothing else reads them.

```powershell
Remove-Item -Recurse -Force C:\GnssProcessor\data\cache\*\parsed_products
```

**The serial main thread: the next three candidates (proposal only).** From the stage 1 profile of the 6 h GPS-only network (engine epc0, main-thread inclusive seconds below `networkProcessEpoch_`, 224 s in all), the parts that are serial work and not the main thread's share of a parallel region (`formStations`, the Schur reduce, the PASS A and PASS B station loops, the assembly produce):

| # | Candidate | 6 h main-thread s | What would change | Files |
| --- | --- | --- | --- | --- |
| 1 | The chord floats computed twice per epoch: in the ring-fix decision (`chainChordFloats` in `networkRingFixDecideReadings`, 7.0 s) and in the chain-frame observer's chord table (6.9 s) | about 7 | computed once and read by both (table 3, item 9); or gone with the chord table in a lean profile | `network/ar/RingFix*` (in flight on card RFB), `network/solve/ChainFrame` |
| 2 | The chain datum election (`networkElectChainDatum`: `electFamily` 4.8 s, `groupChainKeys` 1.0 s, the rest 0.8 s) | 6.6 | a closer profile of `electFamily` first (one election per family per epoch over the chain keys) | `network/solve/ChainDatum` |
| 3 | Storage freed and rebuilt every epoch: the carry harvest's vectors (`std::vector::_Tidy` 2.9 s in `networkHarvestAmbiguityStation`) and the epoch's own vectors (`_Tidy` 2.5 s directly under `networkProcessEpoch_`) | about 5.4 | storage kept and reused across epochs, as change 3 did for the attribution recorder | `network/carry/LocalCarryHarvest` and the family files, `network/driver/Epoch` |

The next ones are below 5 s each: the S-basis completion's reduced normals (4.4 s, the first call that fills the cached Schur complement, not repeated work), the D2 carry prior fold (2.8 s), the within-epoch RAIM adaptation (2.5 s), the roster audit and build (3.5 and 2.8 s).

**The measure-only observers, one by one (6 h main-thread s; who reads the output).** The grading tools were searched for the files they read (`runs_gps/_tools_gsr/*.py`, `scripts/rapid_arm.py`, `scripts/grading/*.py`, `scripts/gcensus.py`): they read the products, `network_events.csv`, `network_ring_fix.csv`, `network_chain_edges.csv`, `network_epoch_status.csv`, `network_raim.csv`, `network_ionosphere.csv` (the simulator truth), the users' `closed_loop_trace.csv` and `consumer_replay_hourly.csv`, and `stdout.txt`.

| Observer (`kNetworkEpochObservers`) | 6 h s | Output | Read by a grader | Needed for |
| --- | --- | --- | --- | --- |
| chain-frame observer: chord table (`networkChainFrameChordTable`) | 11.9 | `network_chain_frame.csv` | no | diagnosis |
| chain-frame observer: event rows (`networkChainFrameEventRows`, chain memory and classification) | 2.1 | `network_chain_edges.csv`, CHAIN events | yes (`truth.py`, `users.py`, `network_hourly.py`, `two_run.py`) | grading |
| RHS attribution flight recorder (`networkRhsAttribTrip`, `network.rhs_attrib_on_trip`) | 11.5 (change 3 takes about 4 s) | a window only when a trip fires | no | diagnosis |
| post-fit sigma0 and rows (`networkPostfitSigma0`, `trace_postfit_*`) | 9.9 | `network_pf_rows.csv`, `network_pf_keyed.csv` | only `rapid_arm.py score --pf` (optional) and `code_signature.py` | diagnosis |
| redundancy census (`networkRedundancyCensus`) | 4.1 | feeds the block-Baarda, congruence, MDB and variance-factor drains | no | diagnosis (the code-multipath report) |
| live record (`networkLiveRecord`, `trace_live_record`) | 2.2 | `logs/network_live.jsonl` | no (the live monitor) | monitoring |
| prefit census (`networkPrefitCensus`) | 2.0 | prefit census, topology ledger | no | diagnosis |
| carry-state trace (`networkAmbStateTrace`) | 2.0 | `network_amb_state.csv` | no | diagnosis |
| entity tables' reach sampler (`networkEntitiesReachSample`) | 1.4 | its counters | no | diagnosis |
| datum graph census (`networkDatumGraphCensus`) | 1.0 | `network_datum_graph.csv` | only `compare_runs.py` (a comparison, not a grade) | diagnosis |
| wind-up arcs trace (`networkWindupArcsTrace`) | 0.2 | `network_windup_arcs.csv` | no | diagnosis |
| the rest (block-Baarda, congruence, MDB and variance-factor drains, near-null monitor, inventory notes and the rows not armed in the GPS-only reference, eighteen rows) | 0.2 together | their traces and counters | no | diagnosis |

Two traces outside the observer table cost main-thread time too: the ring-fix decision trace (`networkRingFixDecideTrace`, 3.4 s, `network_ring_fix.csv`: every integer grader reads it) and the DD fraction trace (`networkDdFrac`, 3.5 s, `network_dd_fractional.csv`: no grader). A lean profile that keeps what a row's grading reads and leaves out the rest would save about 46 s of the 280 s main thread on a 6 h network (the chord table, the flight recorder, the post-fit rows, the censuses, the live record, the carry-state trace, the sampler, the datum graph and the DD fraction trace), about 16 %.

## 2026-12-01: the reader fixes' quick test with the cache off; the cache-version rule

**Why again.** The integration session found that the third turn's runs with the cache on (`_rap_epc_c8_f`, `_rap_epc_single_*`, `_rap_epc_single1_*`, 18:50 to 18:53) shared day 145's cache folder with its own cache runs on an engine with the old readers. A cache file is checked against its source files and format version, not against the reader that parsed it. The reader fixes had raised the version (2, then 3), so a fixed engine and an old one could not read each other's files. Still, the managing session asked for the test again with the key off on both sides, so that no comparison rests on that argument.

**Results (single-slot ticket at priority 3, `turn10.py`).** With the key off, the engine with the three product changes (epc7) gives the 2 h GPS-only field network of 2026 day 145 and the 2 h simulator arm identical in products and every trace to epc4. The single-SP3 PPP start loads 33,408 orbit records with the old SP3 reader and 33,524 with the fixed one. Its positions equal the cache-on reading of Table 8 at all 121 epochs, to 0.0000 mm (20.205 m before and 1.361 m after at 00:00; 7.619 and 1.651 m at 10 min; 0.551 and 0.560 m at 30 min).

**The rule, stated once (commit `1eadff5`).** The records `parseSp3`, `parseClk` and `parseAtx` return are what the cache keeps, and a cache file is not checked against the reader. So any change to what one of these readers returns for the same file raises `ProductDiskCache::kFormatVersion` in the same commit. The rule is written in `ProductParser`'s class comment, where the readers' output is defined. The comment at the version constant refers there and lists the versions: 1 the first layout, 2 the SP3 reader keeps each file's first epoch, 3 the clock reader keeps the first record after the header. Unit case `ProductDiskCache.AFileWrittenByTheReadersBeforeTheirFixesIsNotRead`: the version is at least 3, and files of versions 1 and 2 are misses.

**Cache files written during the mixed period (dead for an engine with the fixed readers; left for the clean-up proposal).** Engines of the old readers (this card's epc5 and epc6, and the integration session's cache runs) wrote version-1 files; the fixed engine (epc7) writes version 3.

| Folder | Files | Size | Written (2026-12-01) |
| --- | --- | --- | --- |
| `C:\GnssProcessor\data\cache\2024-128\parsed_products` | 3, version 1 | 146.6 MB | 18:50 |
| `C:\GnssProcessor\data\cache\2024-129\parsed_products` | 3, version 1 | 146.6 MB | 18:50 |
| `C:\GnssProcessor\data\cache\2026-145\parsed_products` | 3, version 1 | 142.9 MB | 18:53 (rewritten after the version-3 runs) |
| `D:\GnssProcessorSupport\gates\perf_2026-12-01\single_sp3\data\cache\2026-145\parsed_products` (this card's one-day tree, no other run reads it) | 3, version 3 | 84.3 MB | 18:53 |

On C: that is 436.1 MB of version-1 files. An engine with the old readers still reads them until the fixes are merged; after that they are never read.

## 2026-12-01 (overnight): change 7, the lean development overlay, and the state of the ranking

The managing session's overnight order: identical-output changes, one per commit, each with one 2 h identity pair (simulator and 2026 day 145, single-slot tickets at priority 5, the parsed-product cache on), most seconds first; a lean run profile for development runs; any defect that moves output fixed at once.

**Change 7, the antenna entries found once (commit `031179d`).** Every antenna correction searched the whole antenna list by name. The satellite search took 21.3 s of CPU and the receiver search 12.2 s on the 6 h network, all threads, the largest identical-output CPU item left.
- `Antenna::indexSatelliteEntries` lists each satellite id's matching entries in list order, from the same rule. The antenna model builds it at construction and only reads it afterwards.
- The selection loop is shared by the scan and the indexed path.
- The no-match summary string is built only for its warning.
- The station's receiver match is computed at construction.
- Unit suite `AntennaSatelliteIndex`: the indexed selection equals the scan in entry, count and summary for 15 ids at 7 epochs, edge cases included.
- Identity pair: identical in products and every trace.
- CPU on the same ticket, heavily loaded machine: 179.1 to 174.8 s (field) and 155.0 to 148.3 s (simulator).

**The lean development overlay (commit `a1123f2`).** `config/overlays/lean_dev.json` switches off 24 keys: the measure-only observers and traces that no grading tool reads. `rapid_arm.py make --overlay` applies it as `--set` entries before the caller's own. Kept on are every output a row's grading reads and the censuses another part depends on.
- The prefit and redundancy censuses feed the variance-factor drain that `vcf_apply` uses.
- The loader requires the prior-residual census for its corroboration and global sigma0.
- `h_sigma0_prefit_census` writes its sigma0 into the products' `H` lines. The first version switched it off and changed 241 product lines (the `S` line and every `H` line).

With the 24 keys the products are byte-identical on the 2 h field and simulator arms. Same ticket: CPU 175.3 to 161.8 s (field) and 154.6 to 145.3 s (simulator); the run folders 146 to 44 MB and 147 to 46 MB. For short development checks only, never a row. The fast-lane session has a note in the shared folder.

**A ledger finding (not changed).** `network.h_sigma0_prefit_census` carries the verdict TRACE (solve-inert output), but it writes into the products: the sigma0 of every `H` line, and `hsig=pc` in the `S` contract line. It moves nothing in a run that keeps its posture; the verdict is the author's to correct.

**The ranking after tonight (6 h main-thread seconds).**
- *Chord floats computed twice* (about 7): waits. `network/ar/RingFix*` changed on two branches today (card RFB, the held-link monitor at 19:46).
- *Chain datum election* (6.6): proposal. Its cost is the chain observatory, whose chord cycles the ring fix reads, so this is the chord-floats item.
- *Per-epoch frees* (5.4): proposal. Two `std::string` ids in every `CoupledShared`; typed ids reach the carry code and the warm-resume snapshot.
- *`reconstructStation` repeated by eight consumers* (about 4 of 5.6, all threads): proposal. A memo needs mutable state and thread care in the estimator for about 0.9 s of CPU per 2 h arm.
- *Dense prior fold* (2.3): proposal. It adds a zero-filled shared-size matrix to the normals. A sparse add would leave a `-0.0` that the dense add turns into `+0.0`, so it may not be byte-identical.
- *The observation files:* already windowed. `MultiRinexSync` clips each station's parse to the run's span. The user start's parse goes through the real-time seam, which is in flight on cards SMK and DFG.

**Speed commits for the morning batch (CPU seconds saved on the 2 h field arm of 2026 day 145).**

| Commit | Change | CPU s saved | Note |
| --- | --- | --- | --- |
| `6f20d8c` | GPT3 grid and clock index shared | 23.2 | set-up 15 s shorter, peak 0.95 GB lower |
| `901f612` | attribution recorder reserves | 5.4 | |
| `28dd5ca` | post-fit rows in one buffer | below 0.5 (not resolved) | |
| `05e6a39` | parsed-product cache (key, default off) | 19.8 with the cache warm | a user start 7.4 s |
| `6015df3` | linear SP3 duplicate check | a user start 4.8 s | the network arm parses only on a cold cache |
| `031179d` | antenna entries found once | 4.3 (simulator 6.7) | loaded machine |
| `a1123f2` | lean development overlay | 13.5 (simulator 9.3) | development runs only |

Correctness commits, ahead of these: `1a00d0b` (the SP3 reader), `7426f68` (the clock reader), `1eadff5` (the cache-version rule).

## 2026-12-02: the single-receiver PPP path on the Nome day; the Eigen thread count; the satellite code-bias seed

The managing session's order: the student hand-off session's Nome runs (2024 day 094, receiver NOME, `config/ppp_internal.json` with the Nome paths, four systems, 30 s) took 22 to 74 minutes a day against 31 s for the dual-frequency config, with 26 filter updates per epoch (one per excluded code row). Measure first, then propose; single-slot tickets. Scripts and readings in `gates/perf_2026-12-01/nome*` and `nome_day/`.

**Measurement (one hour, engine `epc9`).** At `processing.eigen_threads` 10 (the starting config's value) one covariance update took 1,832 µs; at 1 thread 331 µs, and the process 21.8 against 10.5 s of CPU. A temporary probe build counted subnormal numbers in every filter matrix: none, and flush-to-zero in the Joseph product changed neither output nor time. The cost is Eigen splitting each 94-state product over 10 OpenMP threads on a shared machine.

**The Eigen thread count.** One thread is byte-identical to ten on the Nome path: one hour of `ppp_internal.json` (27 log files and stdout), one hour of float `ppp_rtk_internal.json` (30 log files and stdout; CPU 58.1 to 31.9 s, wall 42.0 to 34.4 s) and the whole PPP day (update count, exclusions, phase resets and positions by hour equal; wall 1,349 to 239 s, the filter 1,077 to 83 s). In the reference lineage the producer pins Eigen to one thread for the whole epoch loop, built-in user included (`ApplicationNetwork.cpp`, around the epoch source); `processing.eigen_threads` (20 in the goldens, 4 in every arm `rapid_arm.py` makes) acts only in set-up, at the run end and in a user start, whose consumer replay returns before the pin. Four against one thread on epc10, single-slot ticket: the GPS-only 2 h field and simulator arms and three user starts (ARHT, BADG, WTZZ) byte-identical in products and every trace; CPU 156.6 to 155.5 s, 137.5 to 132.7 s and about 0.2 s less a user start; wall not resolved on the loaded machine. Proposals, not applied here: a ledger note on the `processing.eigen_threads` row (the integration session), and one line for the starting configs on the onboarding branch (the student hand-off session).

**The satellite code-bias seed (defect, fixed in commit `556ec4a`).** The 26 updates per epoch were not rows without a bias. With `estimate_sat_biases` on, every code row without a published bias has its own satellite code-bias state, seeded from the row's innovation against the state vector before the epoch's update, whose receiver clock is the previous epoch's. This receiver's clock drifts -2,491 m per 30 s (median of the day) and is stepped back by 0.99 ms 24 times a day, so every state born after the first epoch started about 2.5 km from its value at sigma 10 m (G04 C1W_C5Q at -2,479.5 m, still at its birth sigma at the end of the day). The first update could not absorb it, the post-fit test excluded the row, and an excluded row never updates its state. The stuck code-bias reset could not help: without residual history it never runs, and with it (arm `d_t1_rh`: 14,343 resets) the streak branch re-applies the same value and the same sigma, and the day is unchanged.
- The fix: `seedClockShift` (measurement/Seeds), the median innovation of the epoch's code rows whose bias is published, one per satellite, is subtracted from an undifferenced seed (`MeasurementModel::epochClockShift`); under BSSD the pivot re-reference stays. One rule says which code rows carry a published bias (`codeBiasPublished`, measurement/RowRules), read by both birth branches and by the median.
- Not changed: the ambiguity seeds also read the previous clock, but they are born at 1000 m sigma against millimetre phase and take the whole move in their first update; the ionosphere, inter-system bias, cold clock, phase clock and receiver code-bias seeds are clock-free or formed at the first epoch.
- Unit suite `SatBiasSeedClock`: a 2.5 km clock move, and a 1 ms step with a 50 m error on one covered row; the new state is born at its 4 m bias. Before the fix: 2,504 m and 299,796.458 m. The 13 related suites: 129 of 129 pass.
- Quick test, the Nome day before (epc10) and after (epc11), one thread, single slot, priority 4:

| Nome, 2024 day 094 | kinematic before | kinematic after | static before | static after |
| --- | --- | --- | --- | --- |
| code rows excluded | 71,966 | 0 | 71,966 | 0 |
| filter updates per epoch | 26.0 | 1.01 | 26.0 | 1.01 |
| wall (s) | 237.5 | 87.1 | 208.5 | 68.7 |
| CPU (s) | 170.7 | 48.7 | 170.3 | 48.2 |
| median 3D, hours 2 to 23 (cm) | 2.09 | 2.09 | 0.36 | 0.36 |

Positions by hour and the last epoch agree to 0.01 cm: a code row with its own free satellite bias carries almost no position information, so the gain is the filter's work, not the solution.
- Identity, epc10 against epc11, 2 h, single slot, priority 4: the GPS-only field (day 145) and simulator arms, the GPS + Galileo field reference with its fixing built-in user, the frozen field lineage and the BeiDou lineage with their undifferenced built-in users: products and every trace byte-identical in all five. Every reference golden has `estimate_sat_biases` false, so the corrected path is not one the reference runs exercise; the fix carries no key.
- Who it reaches: a single receiver with `estimate_sat_biases` and code signals the bias product does not cover, whose clock moves more than about 200 m (low-elevation rows) to 1 km (high-elevation rows) between epochs, about 0.03 to 0.1 ppm of drift at 30 s, and any receiver at a 1 ms clock step for a state born at that epoch. This PolaRx5S (no `RCV CLOCK OFFS APPL` line) drifts 0.28 ppm. A steered clock, or one on an external frequency standard as at most IGS stations, moves metres between epochs and never reached the defect; at 1 s data the same Nome clock moves 83 m an epoch. A check: the per-epoch change of `clock_m` in `logs/state_trace.csv`.

| Commit | Change | Effect |
| --- | --- | --- |
| `556ec4a` | satellite code-bias seed against this epoch's clock | Nome PPP day CPU 170.7 to 48.7 s; reference arms identical |
