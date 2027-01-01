# SIB: the two inverses of the shared solve over column blocks

**STATUS**

- **id:** SIB
- **topic:** perf
- **status:** open
- **summary:** The inverse of the carried prior's fold and the inverse of the primary solve are taken in blocks of identity columns, one thread a block, on the one factor. One joint solution is kept; the output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. The thread count of the station work (`network.parallel_max_threads`) governs it; one thread gives the whole solve of before. `network.parallel_coupling_prepare` keeps its own caller of the same function.
- **code:** `include/network/solve/InverseColumns.hpp`, `src/core/network/solve/InverseColumns.cpp` (`ldltInverseColumns` and its guard, moved from `network/carry/CouplingExact`); the sites `NetworkNormalEquations::solveSharedConstrained` and `NetworkEstimator::denseFoldTerms_`; cases in `tests/network/test_shared_inverse_blocks.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2e/`; the profile and the stand-alone program in `phase2/p2c/`.
- **source:** order p2e of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2e_shared_inverse_blocks.md`); candidate A of `phase2/reports/p2c_01.md`.

**Outcome.** Open (2026-12-31): built, the proofs not yet read. The two inverses hold 7.4 ms of an epoch with two systems and 34.7 ms with eight bands, on one thread. In a stand-alone program the split inverse was equal to the whole one to the byte in 369 of 369 cases, and at 591 columns it took 3.2 ms at 10 threads for 20.5. The bars ask for the same bytes in the 18 networks of the record, the simulator's stop, the eight-band hour and two whole days, for the split to have run in at least 90 % of the inverses there, and for at least 15 ms an epoch with eight bands.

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
