# SRO: the station residuals of the within-epoch checks, computed once

**STATUS**

- **id:** SRO
- **topic:** perf
- **status:** closed
- **summary:** Three checks of the within-epoch tier each formed every station's post-fit residuals at the same solution. They are formed once, each station in a task of its own, and the three read them. The output is the same bytes at any thread count, and the tier's timers are 7.5 ms an epoch lower at 4 threads.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. The thread count of the station work (`network.parallel_max_threads`) governs it; acts wherever `network.raim_within_epoch` is armed.
- **code:** `src/core/network/solve/StationResiduals.cpp`, `include/network/solve/StationResiduals.hpp`; read in `qc/RaimWithinEpoch.cpp` (`weAssess`), `qc/GrossLos.cpp` (`networkGrossLosDeclaringNow`) and `qc/Raim.cpp` (`networkRaimStationProminence`); cases in `tests/network/test_station_residuals_once.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2d/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r69/` and `D:/GnssProcessorSupport/runs_r69s1/`.
- **source:** order p2d of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2d_station_residuals_once.md`); candidate C of the profile `phase2/reports/p2c_01.md`.

**Outcome.** Closed (2026-12-31): taken into round 69 with one bar MISSED as frozen. The bytes stay (R1 to R3). R4's first clause is met: the stage is 5.7 ms an epoch lower at 4 threads (bar 5). Its second is missed: the slip scans, which the piece does not touch, read 1.4 ms slower (1 allowed), inside the spread of equal runs. The piece went in on the condition written before the run: the glue's net time and the covariance readers together are 7.5 ms lower, at least 5 asked for. The whole epoch's gain at 4 threads, 3.9 ms, is not firm. A second line of defence was added in the round. No key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after."

## 2. What is changed

| | before | now |
|---|---|---|
| sigma0 assessment, after every solve | forms each station's local solution and residuals | reads them; forms them when the solve is new |
| the gross-line screen's declaring epoch | forms them again | reads them |
| RAIM's station prominence (route A of the earthquake response) | forms them again | reads them |
| pools, tables, counts, medians | one thread, in station order | the same |

**Life of the held value.** The tier's working state owns it. Inside the tier the estimator, the station-slot map and the shared solution change only through the replay (`weReplay`): a re-solve, one that throws half-way, each round of an undo, a station left out, a refloat, an opened position. The replay drops the held value in its first statement, and reading a dropped value throws. The station blocks themselves are not written in this stage: the re-solve edits copies.

**Not shared.** The hold of the station solutions after the glue (`networkHoldStationSolutions`) computes the same local solutions once more: it stores them inside the normal equations, and taking them over needs a change there. The post-fit slip flag and the post-fit code test, not armed, form their own.

No key is added: the output is the same bytes, one thread gives the earlier order of work.

## 3. The bars (written 2026-12-31 16:32, before any run)

| | what | passes when |
|---|---|---|
| R1 | the 18 networks of the record, the simulator's stop, 4,340 receiver starts, the unit suite, against d12f4f1 | every product and compared table equal; 0 cases failed |
| R2 | two end-to-end days; the simulator and 2026 day 146, three hours each, with planted gross lines of sight and with planted slips | every product, `network_events` and compared table equal; at least 20 epochs with a re-solve in each of the two gross-line runs, on both sides |
| R3 | 1, 4 and 10 threads, three runs at 10 | products and `network_events` equal among all and to the control |
| R4 | a machine to itself, 4 threads, two systems | the within-epoch stage at least 5 ms lower, no other stage slower by over 1 ms |
| R5 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the structure and docs checks pass |
| R6 | the difference to 9fd41d0 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under 5 ms the change is not merged for its gain.

## 2026-12-31: results of the builder

Code 3e280a6, every bar below read at that commit. The cluster's runs are Linux with GCC on both sides, against d12f4f1.

| | result | read from |
|---|---|---|
| R1 | passed: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,043 unit cases, 0 failed; the self-test exits 0 | `gates/cluster_drop/done/p2d_record_1/page.md` |
| R2 | passed: product, `network_events`, `network_epoch_status`, `network_ring_fix` and `network_if_slip` equal in all six arms; epochs with a re-solve 40 on the simulator and 42 on day 146 in the gross-line arms, the same on both sides | `done/p2d_arms_1/page.md`; counted again by `phase2/p2d/r2_count.py` |
| R3, R4 | not run: ordered by the managing session | |
| R5 | passed: Debug build clean; 8,043 cases, 7,950 passed, 93 skipped, 0 failed (6 new, none skipped); self-test 112 of 112; the structure and docs checks pass | `phase2/p2d/r5/` |
| R6 | passed: none of the kinds excluded | `git diff 9fd41d0` |

**Re-solves in the arms.** Each planted line of sight (40 an arm) was left out in one re-solve. The end-to-end simulator day had none, the observed day one, the slip arms none and two.

**What the arms did not reach.** No re-solve failed in any run, so the undo is covered by its unit case alone; the same holds for a position opened by a re-solve inside the tier.

**Log lines.** The end of each run's log (1,500 lines) is the same on both sides once run times, the order of the table sorted by time and folder names are set aside, the count of covariance-consumer calls included.

**The unit cases can fail.** With the drop in the replay taken out, the three cases of the tier failed (`phase2/p2d/named5/mutant_cases.log`).

**For the reading of R4.** The time of these reconstructions was counted as covariance-consumer time and taken off the glue's net time. It now stays in the net time. The two sides are compared by the stage's wall time, not by its net.

## 2026-12-31: the last bars, and round 69

Linux with GCC on the cluster unless said otherwise, tip 00db077 (code 3e280a6) against d12f4f1. Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_04.md`.

| | result |
|---|---|
| R1, R2 | passed, as above: 19 of 19 networks equal; six arms equal, with 40 and 42 epochs with a re-solve on both sides in the gross-line arms |
| R3 | passed: one product and one `network_events` over seven runs, the tip at 1, 4 and 10 threads, the control at 4 and 10 |
| R4 | **MISSED as frozen, by its second clause alone** |

**R4, the gain.** `cn-n-6` held whole, two systems, the second hour, 4 threads, two pairs, the sides interleaved. The within-epoch check has no timer of its own; its stage is read as the net time of the solve glue. Milliseconds an epoch:

| | control | tip | difference | the two pairs |
|---|---|---|---|---|
| solve glue, net | 28.7 | 23.0 | -5.7 | -5.7, -5.8 |
| the same and the covariance readers | 38.2 | 30.7 | -7.5 | -7.5, -7.6 |
| solve glue, wall, whole run | 54.4 | 46.1 | -8.3 | -8.2, -8.5 |
| slip scans | 86.9 | 88.3 | +1.4 | +1.8, +1.0 |
| whole epoch | 352.5 | 348.6 | -3.9 | -1.9, -6.0 |

- **First clause met:** the stage is 5.7 ms lower, 5 asked for.
- **Second clause missed** ("no other stage slower by over 1 ms"): the slip scans read 1.4 ms slower. The piece changes no file of that stage. The control's own slip scans lay between 86.6 and 88.5 ms in six runs on machines of that kind that day, and both runs of the tip lie in that range. No further pairs were run after the reading.
- **The clause was set wrong:** it fails for the spread between equal runs, and it was not scored against that spread before it was frozen.
- **Why the piece goes in all the same:** the condition written before the run (`phase2/orders/hpc_p2_04.md`) asks for at least 5 ms in the sum of the glue's net time and the covariance readers. The sum is 7.5 ms lower; about 8 was forecast.
- **The whole epoch is not firm at 4 threads.** It is 10.7 ms lower at 10 threads, and 27.2 with eight bands (one pair).

**In round 69,** joined with card [SIB](SIB-SHARED-INVERSE-BLOCKS.md) on top of round 68. Three mends from the second reading:

- A unit case in which the undo of a failed re-solve leaves a station out, so that a value kept past the undo is wrong. With the replay's drop taken out it fails at the check after the undo. The case before it, whose undo restores the first solution, could not show that.
- The comment at `weResiduals` says who may pass a solution and who has to drop the held residuals.
- A second line of defence: the residuals keep the solution they were formed on. Asked for a solution with other bytes they are formed anew (`networkStationResidualsOn`), and the run's end prints the count when it is not zero. It does not see a change of the estimator or of the station-slot map that leaves the solution's bytes as they were; the drop stays the rule.

- The cluster, against c5eb55a: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,054 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r69_same/page.md`). Four arms on the paths both pieces were proven on, equal as well: the eight-band hour, the simulator and 2026 day 146 with planted gross lines of sight (40 and 42 epochs with a re-solve on both sides), the simulator's end-to-end day (`done/r69_arms/page.md`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r68rec` but for the columns of run times; 8,054 cases, 7,961 passed, 93 skipped, 0 failed; the self-test 112 of 112.

**Covered by unit cases only:** a re-solve that fails, and a position opened by a re-solve inside the tier. No run reached either.

**Not built.** The hold of the station solutions after the glue computes the same local solutions once more; the post-fit slip flag and the post-fit code test, not armed, form the same residuals for themselves. The gain was not measured together with card SIB's or with round 68's pieces.
