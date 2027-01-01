# SIB: the two inverses of the shared solve over column blocks

**STATUS**

- **id:** SIB
- **topic:** perf
- **status:** closed
- **summary:** The inverse of the carried prior's fold and the inverse of the primary solve are taken in blocks of identity columns, one thread a block, on the one factor. One joint solution is kept; the output is the same bytes at any thread count, and the two stages are 23.0 ms shorter with eight bands at 10 threads.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. The thread count of the station work (`network.parallel_max_threads`) governs it; one thread gives the whole solve of before. `network.parallel_coupling_prepare` keeps its own caller of the same function.
- **code:** `include/network/solve/InverseColumns.hpp`, `src/core/network/solve/InverseColumns.cpp` (`ldltInverseColumns` and its guard, moved from `network/carry/CouplingExact`); the sites `NetworkNormalEquations::solveSharedConstrained` and `NetworkEstimator::denseFoldTerms_`; cases in `tests/network/test_shared_inverse_blocks.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2e/`; the profile and the stand-alone program in `phase2/p2c/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r69/` and `D:/GnssProcessorSupport/runs_r69s1/`.
- **source:** order p2e of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2e_shared_inverse_blocks.md`); candidate A of `phase2/reports/p2c_01.md`.

**Outcome.** Closed (2026-12-31): taken into round 69, every bar met. The product and every table compared keep their bytes in all 19 networks, 4,340 receiver starts, the eight-band hour and two whole days, and at 1, 4 and 10 threads; every inverse was split at both sites. On a quiet machine the two stages fall from 136.0 to 113.0 ms an epoch with eight bands at 10 threads (bar 15) and from 32.3 to 29.2 with two systems at 4 threads (bar 3, cleared by 0.2 ms). The forecast was missed on both: 29 and 4.7 ms were expected. The gain of the whole epoch is less firm. The piece has no key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after." And: "I don't like that it segments the solution." 2026-12-31: "Do not segment the solution (extra bands computed after the core solve) without putting the design to me first."

This piece keeps one joint solution: one factor, every column of its inverse, the same numbers.

## 2. What is changed

| | before | now |
|---|---|---|
| factorization, the solve of the right-hand side, sums, scalings, symmetrizations | one thread | the same |
| the inverse of the carried prior in correlation scaling | `ldlt.solve(Identity)` | `ldltInverseColumns` on the same factor |
| the covariance of the primary solve, and of the held solves of the fixed cycles | `ldlt.solve(Identity)` | the same function on the same factor |
| the run's end | | two lines: inverses split and taken whole, for each of the two |

**Why the bytes stay.** In the library's triangular solve a column's arithmetic depends on the panels the rows are cut into and on its place in a group of four columns, not on how many columns share the call. Each block starts at a multiple of four columns and is at least eight wide, and the library is asked whether a block gets the panels of the whole. Where it does not, inside a parallel region, or where the library's own threads are not pinned to one, the whole solve is taken. The build fixes the cache sizes the library reads (`EIGEN_NO_CPUID`, `CMakeLists.txt`), so the answer does not follow the machine.

**No key.** By the author's word of 2026-12-22 a change that leaves the record byte-identical goes in without one (the managing session's ruling of 2026-12-31).

## 3. The bars (written 2026-12-31 16:32, before any run)

| | what | passes when |
|---|---|---|
| I1 | the 18 networks of the record, the simulator's stop, 4,340 receiver starts, the unit suite and the simulator's self-test, against d12f4f1 | every product and compared table equal; 0 failed; the new run-end lines the only unlike lines of the log |
| I2 | the same runs, from the run-end counts | in each of the 19 networks at least 90 % of the inverses of each site split |
| I3 | the eight-band hour (591 columns) and the two end-to-end days | every product and compared table equal; with eight bands at least 90 % of the inverses split |
| I4 | 1, 4 and 10 threads, three runs at 10, two systems and eight bands | products and `network_events` equal among all and to the control |
| I5 | a machine to itself | the two stages together at least 15 ms lower with eight bands at 10 threads and 3 ms with two systems at 4; no other stage slower by over 1 ms |
| I6 | Windows | Debug build clean, unit suite 0 failed, self-test 112 of 112, the structure and docs checks pass |
| I7 | the difference to 9fd41d0 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under the bar of I5 with eight bands the change is not merged for its gain.

## 2026-12-31: results of the builder

All read at the code commit 008715c. Linux with GCC on the cluster, both sides, against d12f4f1, without settings; the forecast was frozen at 17:15:52, before the first task.

| | result | read from |
|---|---|---|
| I1 | passed in the products and tables: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,042 unit cases, 0 failed; the simulator's self-test exits 0. The page does not show `stdout`, so its unlike lines are not read for these 19 | `gates/cluster_drop/done/p2e_record_1/page.md` |
| I2 | open: the run-end counts of the 19 networks are on the cluster and were asked for | `gates/week_1228/FOR_THE_HPC_SESSION.md`, section 21 |
| I3 | passed: product and seven tables equal in all three arms; with eight bands 123 and 124 inverses split, 0 taken whole | `done/p2e_arms_1/page.md`; counted again by `phase2/p2e/cmp_arms.py` and `runend.py` |
| I4, I5 | not run: ordered by the managing session | |
| I6 | passed: Debug build clean; 8,042 cases, 7,949 passed, 93 skipped, 0 failed, five of them new; self-test 112 of 112; both structure checks and the docs check pass | `phase2/p2e/i6/` |
| I7 | passed: 15 files, none of the kinds excluded | `git diff 9fd41d0` |

Inverses split and taken whole, from the run's end:

| arm | carried prior | primary solve |
|---|---:|---:|
| eight bands, one hour, 120 epochs | 123, 0 | 124, 0 |
| the simulator's whole day with two stops, 2,458 epochs | 2,461, 0 | 2,462, 0 |
| 2026 day 145, 2,880 epochs | 2,880, 0 | 2,881, 0 |

In the last 1,500 lines of the log, which these arms bring back, the two new lines are the only unlike ones beside lines with times.

**The guard and the machine.** The order supposed caches that differ between machines. The build fixes the sizes the library reads, so the guard gives one answer everywhere.

## 2026-12-31: the last bars, and round 69

Linux with GCC on the cluster unless said otherwise, tip 549116f (code 008715c) against d12f4f1. Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_03.md`.

| | result |
|---|---|
| I1, last part | passed: the two new run-end lines are the only unlike lines of `stdout` in 19 of 19 networks and in 3 of 3 arms |
| I2 | passed: every inverse of both sites split in each of the 19 networks, none taken whole |
| I4 | passed: one product and one `network_events` over seven runs at 1, 4 and 10 threads, for two systems and for eight bands |
| I5 | passed: see below |

**I5, the gain.** `cn-n-6` held whole, two pairs an arm, the sides interleaved. The engine has no timer for the two inverses alone; read are `solve-glue` (the carried prior's fold is in it) and `cov-inv` together. Milliseconds an epoch, means of the runs:

| arm | threads | control | tip | lower by | the two pairs | bar | forecast |
|---|---|---|---|---|---|---|---|
| eight bands, one hour | 10 | 136.0 | 113.0 | 23.0 | 20.3, 25.6 | 15 | 29 |
| two systems, the second hour | 4 | 32.3 | 29.2 | 3.2 | 3.2, 3.1 | 3 | 4.7 |

- **The forecast was missed on both,** and with two systems the bar is cleared by 0.2 ms.
- **The whole epoch moves less surely:** with eight bands 4.9 and 38.5 ms lower in the two pairs, where the control's own runs are 16 ms apart; with two systems 4.1 and 1.1 ms.
- No other stage is slower by over 1 ms.

**In round 69,** joined with card [SRO](SRO-STATION-RESIDUALS-ONCE.md) on top of round 68. Two mends from the second reading: the run-end line of the primary solve reads "primary and held solves", because it also counts the held solves of the fixed cycles; the guard's comment names both test files.

- The cluster, against c5eb55a: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,054 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r69_same/page.md`). Four arms on the paths both pieces were proven on, equal as well: the eight-band hour, the simulator and 2026 day 146 with planted gross lines of sight (40 and 42 epochs with a re-solve on both sides), the simulator's end-to-end day (`done/r69_arms/page.md`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r68rec` but for the columns of run times; 8,054 cases, 7,961 passed, 93 skipped, 0 failed; the self-test 112 of 112.

**Not shown.** The path of an exception inside a column block is covered by reading only. The gain was not measured together with card SRO's or with round 68's pieces.
