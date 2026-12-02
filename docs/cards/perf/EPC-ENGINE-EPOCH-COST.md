# EPC: where the engine's time goes, and the largest parts cut at identical output

**STATUS**

- **id:** EPC
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the author's words of that day ("Can we target the most time consuming parts to optimize and increase efficiency? We run so many tests that improvements will pay off quite soon."; earlier: "a GPS-only network run in a few seconds"), relayed by the managing session. Stage 1 measures and changes nothing: the GPS-only network run (55 stations, 30 s, 6 h: 272 s wall, 215 s in the epoch loop), the fixing user start (34 s) and the loop around the engine (builds, the unit suite). Stage 2, on the managing session's word after the stage 1 report, cuts the largest parts one change per commit, each proved identical in products and every trace.
- **dates:** 2026-12-01 (pre-registered; stage 1 results)
- **knobs / posture:** none. No key changes meaning, no generated golden file changes what it arms, no diagnostic is removed.
- **code:** branch `perf/epoch-cost-2026-12-01` from `int/2026-12-01` at `1fd9dd8`, worktree `D:/GnssProcessorSupport/worktrees/perf`, one Release build tree.
- **run dirs:** scripts, tables and outputs in `D:/GnssProcessorSupport/gates/perf_2026-12-01/`.
- **source:** the managing session's order of 2026-12-01; its reading of `D:/GnssProcessorSupport/runs_gps/_rap_gsr_l00_n145_6/stdout.txt` (tables "Network (D0)" and "Network (D0b)"); the earlier performance record: card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), card [PSM](PSM_perf_scaling_300_2026-11-19.md).

**Outcome.** Stage 1 (2026-12-01, measurement only): the GPS-only 6 h network on 2026 day 145 uses 960 s of CPU, of which 425 s (44 %) is idle OpenMP workers waiting, and its main thread is busy for 280 of its 287 s, so the run is bound by serial work. Outside the loop the time is set-up (51 s): products parsed twice (the built-in user parses them again), the GPT3 grid read once per station and the clock index sorted twice per station. Text output costs 2 %. A user start is five sixths start-up (16.6 s CPU, 2.1 s of epochs). Five changes are proposed; none is built.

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
