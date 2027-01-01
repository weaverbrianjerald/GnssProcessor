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

**Outcome.** Open (2026-12-31): built, the proof owed. The residuals take 8.3 ms of an epoch with two systems and 22.7 with eight bands, on one thread, because three checks in a row form them at the same solution. Formed once, and over the stations in parallel, the stage is expected about 8 ms lower at 4 threads with two systems, 6.5 of it from forming them once. The bars ask for the same bytes in the 18 networks of the record, the simulator's stop, two end-to-end days, planted gross lines of sight and planted slips, and for at least 5 ms on a quiet machine.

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
