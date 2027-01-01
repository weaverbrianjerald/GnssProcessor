# SRO: the station residuals of the within-epoch checks, computed once

**STATUS**

- **id:** SRO
- **topic:** perf
- **status:** open
- **summary:** Three checks of the within-epoch tier each formed every station's post-fit residuals at the same solution. They are formed once, each station in a task of its own, and the three read them. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. The thread count of the station work (`network.parallel_max_threads`) governs it; acts wherever `network.raim_within_epoch` is armed.
- **code:** `src/core/network/solve/StationResiduals.cpp`, `include/network/solve/StationResiduals.hpp`; read in `qc/RaimWithinEpoch.cpp` (`weAssess`), `qc/GrossLos.cpp` (`networkGrossLosDeclaringNow`) and `qc/Raim.cpp` (`networkRaimStationProminence`); cases in `tests/network/test_station_residuals_once.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2d/`.
- **source:** order p2d of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2d_station_residuals_once.md`); candidate C of the profile `phase2/reports/p2c_01.md`.

**Outcome.** Open (2026-12-31): built, and the same bytes in all 19 networks, 4,340 receiver starts and six arms with re-solves and slips; the proof across thread counts (R3) and the gain (R4) are owed. The residuals take 8.3 ms of an epoch with two systems and 22.7 with eight bands, on one thread, because three checks in a row form them at the same solution. Formed once, and over the stations in parallel, the stage is expected about 8 ms lower at 4 threads with two systems, 6.5 of it from forming them once. The bars ask for the same bytes in the 18 networks of the record, the simulator's stop, two end-to-end days, planted gross lines of sight and planted slips, and for at least 5 ms on a quiet machine.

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
