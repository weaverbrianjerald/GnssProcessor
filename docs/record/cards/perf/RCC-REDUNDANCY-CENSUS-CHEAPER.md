# RCC: the redundancy census, the same numbers with less arithmetic

**STATUS**

- **id:** RCC
- **topic:** perf
- **status:** closed
- **summary:** A sweep of the redundancy census multiplies every row of every station by the shared covariance. The covariance is read once for many rows and packed once for all cofactors, zero terms are left out, and what the walk copied or formed again is taken from the work done ahead. The output is the same bytes at any thread count, and an epoch with a sweep is 39 ms shorter with two systems at 4 threads.
- **dates in the text:** 2026-12-27, 2026-12-31, 2027-01-01
- **knobs / posture:** none new. `network.redundancy_census_stride` and `network.parallel_redundancy_census` are unchanged.
- **code:** `src/core/network/solve/CovarianceProducts.cpp`, `include/network/solve/CovarianceProducts.hpp`; read in `solve/NormalEquations.cpp` (`rowRedundancy`, `blockResidualCofactor`), `qc/RedundancyCensus.cpp`, `qc/BlockBaarda.cpp` and `qc/Congruence.cpp`; cases in `tests/network/test_covariance_products.cpp` and `tests/network/test_census_sweep_once.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2i/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r71/` and `D:/GnssProcessorSupport/runs_r71s1/`.
- **source:** order p2i of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2i_census_cheaper.md`); the live profile `phase2/reports/hpc_p2_06.md`, section 5.

**Outcome.** Closed (2027-01-01): taken into round 71, every bar met. The product and every table compared keep their bytes in 19 networks, 4,340 receiver starts and six arms with 278 sweeps, and at 1, 4 and 10 threads. On a quiet machine with two systems at 4 threads the epochs with a sweep fall from 431.2 to 392.0 ms, 39.3 against a bar of 30; with eight bands at 10 threads from 890.6 to 748.8. Epochs without a sweep read 7.9 ms higher with eight bands in one pair, not settled. The bits rest on loops that follow the kernels of Eigen 3.4.0, guarded by unit cases alone. The piece has no key.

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

## 2027-01-01: the last bars, and round 71

Read by the HPC session at 61dcc0f against 3a51357. Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_11.md`. I1, I2, I6 and I7 stand in the table above.

| | result |
|---|---|
| I3 | passed: `network_events` and every line of `stdout`, times apart, equal in 19 networks and 6 arms |
| I4 | passed: in each of two arms, seven runs at 1, 4 and 10 threads equal in the product and in all 41 tables |
| I5 | passed: see below |

**I5, the gain.** `cn-n-2` held whole, two pairs, the sides interleaved. Mean of the epochs with a sweep, milliseconds:

| arm | threads | epochs with a sweep | control | tip | lower by | the pairs | bar |
|---|---|---|---|---|---|---|---|
| two systems | 4 | 12 | 431.2 | 392.0 | 39.3 | 40.9, 37.6 | 30 |
| eight bands | 10 | 11 | 890.6 | 748.8 | 141.8 | 140.1, 143.5 | none |

- The control's own two runs lie 0.6 ms apart with two systems and 21.0 with eight bands. The builder expected 40 to 50 and 120 to 170.
- With eight bands, what a sweep adds to its epoch falls from 271 to 119 ms.
- The longest epoch with two systems falls from 607.1 to 562.6 ms.

**In round 71,** joined with card [ARP](ARP-ASKED-RECEIVER-PRODUCTS.md) on top of round 70. Four mends from the second reading:

- `CovarianceProducts.hpp` names the one exception to the same bits, the sign of a zero after an underflow.
- The unit cases hold a station without columns of its own and negative zeros among the entries of a row.
- The packing of the covariance is guarded: a failed allocation hands on no packed copy, and the plain product runs, with the same bits. No case can make that allocation fail alone; the guard rests on reading.
- Two unnamed constants of `CovarianceProducts.cpp` no longer share their names with those of `OrderedProduct.cpp`, which a bundled compile could have joined.

- The cluster, against e508c17: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,081 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r71_same/page.md`). Seven arms on the paths the two pieces were proven on, equal as well: three with 23 set-ups of a station's receiver together, four with 134 sweeps of the census, 14 of them beside a re-solve (`done/r71_arms/page.md`, counted in `gates/merge_r71/arms.txt`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r70rec` but for the columns of run times, and no line of `stdout` unlike in anything but run times; 8,081 cases, 7,988 passed, 93 skipped, 0 failed; the self-test 112 of 112.
- The 13 cases of `test_covariance_products.cpp`, `test_census_sweep_once.cpp` and `test_receiver_products_in_memory.cpp` in a Windows Release build: 0 failed (`gates/merge_r71/RELTESTS.txt`). Until then they had run on Windows in Debug alone.
- The real-time engine's seam gate, the engine of record of round 70 against the round's: arms `sbf`, `sbf_bssd` and `sbf_te` pass; arm `cl` fails on one line of run times that the gate does not mask, as the unchanged engine does against itself (`gates/merge_r71/seam_compare.txt`, `seam_control_compare.txt`).

**Limits.**

- The bits rest on loops that follow the order of sums of Eigen 3.4.0's kernels. Another Eigen version is caught by the unit cases alone, not by the build. After an underflow one intermediate vector can differ in the sign of a zero; no result reads it differently. The SSE2 build was not made.
- Epochs without a sweep read 7.9 ms higher with eight bands in one pair (1.6 with two systems, where the tip's own runs lie 3.5 apart). The HPC session puts 4.4 of the 7.9 to steps of about 10 ms that the covariance readers show between runs of one engine. Not settled whether anything of it is the piece's; the timing of the merged tip reads it again.

**Ruled out, because the bits would change:** the block test's cofactors as parts of the congruence cofactor, the leverages as a cofactor's diagonal, half of the symmetric covariance, and one triangular solve for rows, blocks and screen. The two readers' cofactors are therefore not shared; only their packed factor is.

**Not touched.** The cadence of the census, which is the author's.

**Not run.** The gain together with card ARP's or round 70's; the 24 keys of the live overlay off.
