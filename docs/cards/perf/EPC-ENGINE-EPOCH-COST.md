# EPC: where the engine's time goes, and the largest parts cut at identical output

**STATUS**

- **id:** EPC
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the author's words of that day ("Can we target the most time consuming parts to optimize and increase efficiency? We run so many tests that improvements will pay off quite soon."; earlier: "a GPS-only network run in a few seconds"), relayed by the managing session. Stage 1 measures and changes nothing: the GPS-only network run (55 stations, 30 s, 6 h: 272 s wall, 215 s in the epoch loop), the fixing user start (34 s) and the loop around the engine (builds, the unit suite). Stage 2, on the managing session's word after the stage 1 report, cuts the largest parts one change per commit, each proved identical in products and every trace.
- **dates:** 2026-12-01 (pre-registered)
- **knobs / posture:** none. No key changes meaning, no generated golden file changes what it arms, no diagnostic is removed.
- **code:** branch `perf/epoch-cost-2026-12-01` from `int/2026-12-01` at `1fd9dd8`, worktree `D:/GnssProcessorSupport/worktrees/perf`, one Release build tree.
- **run dirs:** scripts, tables and outputs in `D:/GnssProcessorSupport/gates/perf_2026-12-01/`.
- **source:** the managing session's order of 2026-12-01; its reading of `D:/GnssProcessorSupport/runs_gps/_rap_gsr_l00_n145_6/stdout.txt` (tables "Network (D0)" and "Network (D0b)"); the earlier performance record: card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), card [PSM](PSM_perf_scaling_300_2026-11-19.md).

**Outcome.** Pre-registered; no result yet. The question is where the CPU time of a GPS-only network run and of a fixing user start goes, function by function, and which changes return the most seconds per evidence row (six networks and 85 starts) at byte-identical output.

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
