# RCC: the redundancy census, the same numbers with less arithmetic

**STATUS**

- **id:** RCC
- **topic:** perf
- **status:** open
- **summary:** A sweep of the redundancy census multiplies every row of every station by the shared covariance. The covariance is read once for many rows and packed once for all cofactors, zero terms are left out, and what the walk copied or formed again is taken from the work done ahead. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-27, 2026-12-31, 2027-01-01
- **knobs / posture:** none new. `network.redundancy_census_stride` and `network.parallel_redundancy_census` are unchanged.
- **code:** `src/core/network/solve/CovarianceProducts.cpp`, `include/network/solve/CovarianceProducts.hpp`; read in `solve/NormalEquations.cpp` (`rowRedundancy`, `blockResidualCofactor`), `qc/RedundancyCensus.cpp`, `qc/BlockBaarda.cpp` and `qc/Congruence.cpp`; cases in `tests/network/test_covariance_products.cpp` and `tests/network/test_census_sweep_once.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2i/`.
- **source:** order p2i of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2i_census_cheaper.md`); the live profile `phase2/reports/hpc_p2_06.md`, section 5.

**Outcome.** Open (2027-01-01): built, the same bytes in everything compared (I1, I2, I6, I7 passed); I3, the thread counts (I4) and the gain (I5) are owed. A sweep adds about 100 ms to its epoch with two systems at 4 threads and 265 ms with eight bands at 10. Two thirds of it are products with one matrix, the shared covariance, read or packed anew for every row and block. With one reading for many, the builder expects 40 to 50 ms less on an epoch with a sweep with two systems. The bars ask for the same bytes in the record, in six further runs with the census's own tables, and for at least 30 ms. No key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-27: "I want our network to actually produce all systems/signals/channels available with efficiency to run in real-time!"

2026-12-31: "For the computing load, my order stands: the serial split first, then cheaper channels. Do not segment the solution (extra bands computed after the core solve) without putting the design to me first."

## 2. What is changed

Milliseconds of the main thread a sweep, two systems at 4 threads, from the call trees of the live profile.

| | before | now | ms before |
|---|---|---|---:|
| covariance times a row's vector (`rowRedundancy`) | the matrix read from the second cache once a row | 48 rows over one reading, each element by the same chain of fused multiply-adds | 32 |
| the local part of that vector | every local column multiplied | packets of four whose entries are all zero left out | 11 |
| the covariance packed for Eigen's tile kernel (`blockResidualCofactor`) | once a satellite's block and once a station | once a sweep, read by all threads; Eigen's own kernel runs on it | 11 |
| rows of the Jacobians copied in the walk | always | only where no cofactor was formed ahead | about 5 |
| the post-fit residual | formed ahead and again in the walk | formed ahead and read | 3 |

What the census computes, for which rows, when, and the order of its sums, events, trace rows and log lines are unchanged.

**Life of the held values.** The packed covariance and the residuals are locals of one sweep. The estimator is not written inside the sweep, so no re-solve, undo or left-out station falls between forming and reading. Without the parallel loop the walk forms each value where it reads it, as before.

**Not taken, because the bits would change:** the block test's cofactors as parts of the congruence cofactor, the leverages as the diagonal of a cofactor, half of the symmetric covariance. Eigen cuts these sums at other places.

## 3. The bars (the managing session's, written 2026-12-31 23:11, before any run)

| | what | passes when |
|---|---|---|
| I1 | the 18 networks of the record, the simulator's stop, 4,340 receiver starts, the unit suite, against 3a51357 | every product and compared table equal; 0 cases failed |
| I2 | six runs with the census's traces: two networks of the record, two with planted gross lines of sight, the eight-band hour, the simulator's stop | every product and table equal; at least 30 sweeps in each run of 3 h or 6 h; at least one epoch with a sweep beside a re-solve |
| I3 | events and log lines of the same runs | equal, times apart |
| I4 | 1, 4 and 10 threads, three runs at 10, two systems and eight bands | equal among all and to the control |
| I5 | a whole machine, the sides interleaved, two pairs | two systems at 4 threads: the mean of the epochs with a sweep at least 30 ms lower |
| I6 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the structure and docs checks pass |
| I7 | the difference to 3a51357 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under 30 ms the change is not merged for its gain.

## 2027-01-01: results of the builder

Code 61dcc0f, every bar below read at that commit. The cluster's runs are Linux with GCC on both sides, against 3a51357.

| | result | read from |
|---|---|---|
| I1 | passed: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,061 unit cases, 0 failed, 55 skipped; the self-test exits 0 | `gates/cluster_drop/done/p2i_record_1/page.md` |
| I2 | passed: six runs equal in the product and eleven tables, those of the block test, the congruence screen, the detectable biases and the variance factors among them. Sweeps, the same on both sides: 72 and 72 (simulator, day 146, 6 h), 36 and 36 (the same with planted gross lines of sight, 3 h), 12 (eight bands, 1 h), 50 (the simulator's stop). Sweeps beside a re-solve: 8 and 6 in the two runs with gross lines, the first at second of week 260430 and 173700 | `done/p2i_arms_1/page.md`; counted by `phase2/p2i/i2_count.py` |
| I3, I4, I5 | not the builder's, owed | |
| I6 | passed: Debug build clean; 8,061 cases, 7,968 passed, 93 skipped, 0 failed, the 7 new ones run; self-test 112 of 112; `nom_epoch_lint`, `nom_n4_verify --whole` and `docs_record verify` pass | `phase2/p2i/i6/` |
| I7 | passed: 14 files, none of the excluded kinds, no attribution line | `git diff 3a51357` |

**The cases can fail.** With the packed covariance kept from the first sweep on, the sweep's case failed; with the kernel's columns cut at 8 in place of 16, two cases of the products failed (`phase2/p2i/mutant_cases.log`).

**The saving is an estimate.** No time was measured. From the call trees of the live profile the builder expects 40 to 50 ms less on an epoch with a sweep with two systems at 4 threads, and 120 to 170 with eight bands at 10.
