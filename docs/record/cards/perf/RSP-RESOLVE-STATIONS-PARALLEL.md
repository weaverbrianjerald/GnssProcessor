# RSP: the re-solve of an epoch forms its stations in parallel

**STATUS**

- **id:** RSP
- **topic:** perf
- **status:** closed
- **summary:** A re-solve of the within-epoch tier added every station to the shared system again one by one on one thread. It forms them in parallel, by the build's own forming, and commits them in station order. The output is the same bytes at any thread count, and a re-solved epoch with eight bands is 325 ms shorter at 10 threads.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. `network.parallel_station_normals` with the thread count of the station work governs it; acts wherever an epoch is solved again (`network.raim_within_epoch`, and the test of the held integers after a stop of the network).
- **code:** `src/core/network/qc/RaimWithinEpoch.cpp` (`weEditStationRows`, `weReaddStation`, `weReaddStations`), `src/core/network/solve/SolveStations.cpp` (`networkStationsFormedAhead`); cases in `tests/network/test_resolve_stations_parallel.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2g/`; the tasks `p2g_record_1` and `p2g_arms_1` under `D:/GnssProcessorSupport/gates/cluster_drop/done/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r70/` and `D:/GnssProcessorSupport/runs_r70s1/`.
- **source:** order p2g of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2g_resolve_stations_parallel.md`); candidate D of the profile `phase2/reports/p2c_01.md`.

**Outcome.** Closed (2026-12-31): taken into round 70, every bar met. The product and every table compared keep their bytes in 19 networks, 4,340 receiver starts and the arms with planted gross lines of sight, and at 1, 4 and 10 threads. With eight bands at 10 threads the epochs solved again fall from 1,121.5 to 796.4 ms in the mean, 325.1 against a bar of 120, more than forecast. Epochs without a re-solve do not change. One run-end line counts the re-solves' stations too. Re-solves that refloat, whiten again or open a position were not compared with the old engine in a run. The piece has no key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after."

2026-12-31: "Do not segment the solution (extra bands computed after the core solve) without putting the design to me first." The change keeps one joint solution: the same stations, the same sums, in the same order.

## 2. What is changed

| step of a re-solve | before | now |
|---|---|---|
| a station's rows edited for the culprits (code rows, pins, opened position, refloated ambiguities) | one thread, at the station's turn | one thread, every station first |
| its normals, checks and factor | one thread, at its turn | in parallel, `NetworkNormalEquations::formStations`, as the first solve |
| added to the shared system, carried priors | station order | the same, by `commitStation` and `addDueBorders` |
| shared rows, priors, solve | one joint solve | the same |

**A replay that ends early leaves what it left before.** The counts of an edit are booked when its station is added, so a station behind a refused one is not counted. The shared blocks that added stations still owe are added before the exception goes on: they are formed from the replay's edited copies, which end with it.

**With one thread, or the switch off,** each station is edited, formed and added in turn, as before.

**One line of the log counts more.** "station normals: ... formed in parallel, ... committed" at a run's end includes the stations of the re-solves; its wording is unchanged. No key is added.

## 3. The bars (the managing session's, written 2026-12-31 20:40, before any run)

| | what | passes when |
|---|---|---|
| G1 | the networks of the record, 4,340 receiver starts, the unit suite, against 3a51357 | every product and compared table equal; 0 cases failed |
| G2 | the simulator, 2026 day 146 and the eight-band hour with planted gross lines of sight; the end-to-end simulator day | every product and compared table equal; at least 20 epochs with a re-solve in each planted arm, on both sides |
| G3 | 1, 4 and 10 threads, three runs at 10, two systems and eight bands with planted gross lines | products and `network_events` equal among all and to the control |
| G4 | a machine to itself, eight bands at 10 threads, the planted arm | the mean of the re-solved epochs at least 120 ms lower |
| G5 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the structure and docs checks pass |
| G6 | the difference to 3a51357 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under 120 ms the change is not merged for its gain.

## 2026-12-31: results of the builder

Code 4eae181, every bar below read at that commit. The cluster's runs are Linux with GCC on both sides, against 3a51357.

| | result | read from |
|---|---|---|
| G1 | passed: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,062 unit cases, 0 failed; the self-test exits 0 | `gates/cluster_drop/done/p2g_record_1/page.md` |
| G2 | passed: product and eight tables equal in all four arms; epochs with a re-solve, the same on both sides: 43 of 120 with eight bands, 40 on the simulator, 42 on day 146 | `done/p2g_arms_1/page.md`; counted again by `phase2/p2g/g2_count.py` |
| G3, G4 | not run: ordered by the managing session | |
| G5 | passed: Debug build clean; 8,062 cases, 7,969 passed, 93 skipped, 0 failed (8 new, none skipped); self-test 112 of 112; the structure and docs checks pass | `phase2/p2g/g5/` |
| G6 | passed: none of the kinds excluded | `git diff 3a51357` |

**The re-solves did form in parallel.** The run-end count of stations formed ahead is higher by 2,322 with eight bands (43 re-solves of 54 stations), 2,400 on the simulator (40 of 60) and 2,268 on day 146 (42 of 54), none formed serially. That line is the only one of the runs' last 1,500 log lines that differs once lines with run times are set aside (`phase2/p2g/run_end.txt`).

**The end-to-end simulator day** had no re-solve of the within-epoch tier. Its count is higher by 238: the epochs solved again by the test of the held integers after a stop of the network, which use the same replay.

**The unit cases can fail.** With the commits in another order all eight fail; with the owed shared blocks left out on a throw, or the counts booked at the edit, the case of a refused station fails (`phase2/p2g/mutant_*.log`).

**What the arms did not reach.** No re-solve failed in any run: the undo and the refused station are covered by their unit cases alone.

## 2026-12-31: the last bars, and round 70

Read by the HPC session at 4eae181 against 3a51357. Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_08.md`. G1, G2, G5 and G6 stand in the table above.

| | result |
|---|---|
| G3 | passed: one product and one `network_events` over seven runs at 1, 4 and 10 threads, in each of two arms with planted gross lines (eight bands; 2026 day 146) |
| G4 | passed: see below |

**G4, the gain.** `cn-n-1` held whole, two pairs, the sides interleaved. Mean of the epochs solved again, milliseconds:

| arm | threads | epochs solved again | control | tip | lower by | the pairs | bar |
|---|---|---|---|---|---|---|---|
| eight bands, 40 planted gross lines | 10 | 43 | 1,121.5 | 796.4 | 325.1 | 303.2, 347.0 | 120 |
| two systems, 2026 day 146 with gross lines | 4 | 42 | 443.8 | 380.1 | 63.7 | 73.4, 54.1 | none |

- The control's own two runs of the first arm lie 25.3 ms apart; the bar stood clear of three times that.
- The gain is over both forecasts: 190 ms by the managing session, 150 to 260 by the builder.
- The longest epoch falls from 1,433.5 to 1,085.8 ms with eight bands and from 721.5 to 656.5 with two systems. Epochs without a re-solve: 659.1 to 656.1, inside the control's spread.

**In round 70,** joined with card [SRS](SRS-SLIP-SCANS-REST-BY-STATION.md) on top of round 69. Three mends from the second reading, comment text alone:

- `NormalEquations.hpp`: the rows handed to `formStations` live until `addDueBorders` has run, not only until the commit, because the owed shared blocks are formed from them then. The path of a replay that ends early depends on this rule.
- The header of the unit file: the cases compare thread counts of the same code, not the code before the change.
- The same header: no case drives an edit that throws, loosened pins, hold rows left out or the within-epoch weights; those rest on the reading.

- The cluster, against 3a51357: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,068 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r70_same/page.md`). Seven arms on the paths the two pieces were proven on, equal as well: three with planted slips, one of them with `network.roster_tracker` on both sides; three with planted gross lines of sight; the simulator's end-to-end day (`done/r70_arms/page.md`, `done/r70_tracker/page.md`, counted in `gates/merge_r70/arms.txt`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r69rec` but for the columns of run times and the numbers of one run-end line (card RSP); 8,068 cases, 7,975 passed, 93 skipped, 0 failed; the self-test 112 of 112.

**The run-end line, a ruling.** "Network (PES) station normals: ... formed in parallel, ... committed; ..." keeps its wording and now counts the stations of re-solves, and of the test after a stop, too. Its numbers move in 5 of the 19 networks and in all four of the builder's arms. Accepted by the managing session (`phase2/state/manager10.md`, section 5): the line says how many stations were formed in parallel.

**Not shown.** No run compares the old engine with the new for a re-solve that refloats a satellite, whitens a block again or opens a station's position. The 125 re-solves of the planted arms leave out code rows; the record's 19 networks hold 6 re-solves, each a gross line of sight left out. Those edits rest on the unit cases at several thread counts, on two readings, and on a count of the changed lines (no line of an edit's arithmetic changed). No run had a failed or refused re-solve. The gain was not measured together with card SRS's, nor with the 24 keys of the live overlay off.

**Not built.** A count of the re-solves' stations alone in the run-end line. The edits stay on one thread. The memory of all edited copies held at once was not measured.
