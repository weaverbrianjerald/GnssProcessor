# RCC: the redundancy census, the same numbers with less arithmetic

**STATUS**

- **id:** RCC
- **topic:** perf
- **status:** open
- **summary:** A sweep of the redundancy census multiplies every row of every station by the shared covariance. The covariance is read once for many rows and packed once for all cofactors, zero terms are left out, and what the walk copied or formed again is taken from the work done ahead. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-22, 2026-12-27, 2026-12-31
- **knobs / posture:** none new. `network.redundancy_census_stride` and `network.parallel_redundancy_census` are unchanged.
- **code:** `src/core/network/solve/CovarianceProducts.cpp`, `include/network/solve/CovarianceProducts.hpp`; read in `solve/NormalEquations.cpp` (`rowRedundancy`, `blockResidualCofactor`), `qc/RedundancyCensus.cpp`, `qc/BlockBaarda.cpp` and `qc/Congruence.cpp`; cases in `tests/network/test_covariance_products.cpp` and `tests/network/test_census_sweep_once.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2i/`.
- **source:** order p2i of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2i_census_cheaper.md`); the live profile `phase2/reports/hpc_p2_06.md`, section 5.

**Outcome.** Open (2026-12-31): built, the proof owed. A sweep adds about 100 ms to its epoch with two systems at 4 threads and 265 ms with eight bands at 10. Two thirds of it are products with one matrix, the shared covariance, read or packed anew for every row and block. With one reading for many, the builder expects 40 to 50 ms less on an epoch with a sweep with two systems. The bars ask for the same bytes in the record, in six further runs with the census's own tables, and for at least 30 ms. No key.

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
