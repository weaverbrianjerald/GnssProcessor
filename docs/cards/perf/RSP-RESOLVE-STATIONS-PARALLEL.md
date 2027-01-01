# RSP: the re-solve of an epoch forms its stations in parallel

**STATUS**

- **id:** RSP
- **topic:** perf
- **status:** open
- **summary:** A re-solve of the within-epoch tier added every station to the shared system again one by one on one thread. It forms them in parallel, by the build's own forming, and commits them in station order. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-31
- **knobs / posture:** none new. `network.parallel_station_normals` with the thread count of the station work governs it; acts wherever an epoch is solved again (`network.raim_within_epoch`, and the test of the held integers after a stop of the network).
- **code:** `src/core/network/qc/RaimWithinEpoch.cpp` (`weEditStationRows`, `weReaddStation`, `weReaddStations`), `src/core/network/solve/SolveStations.cpp` (`networkStationsFormedAhead`); cases in `tests/network/test_resolve_stations_parallel.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2g/`.
- **source:** order p2g of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2g_resolve_stations_parallel.md`); candidate D of the profile `phase2/reports/p2c_01.md`.

**Outcome.** Open (2026-12-31): built, the proof owed. With eight bands at 10 threads the four longest epochs of an hour (902 to 983 ms against a usual 550) are epochs solved twice, and 306 of the about 370 ms extra go into adding the stations again on one thread. The first solve forms its stations in parallel already; the re-solve takes the same forming. The bars ask for the same bytes in the record's networks and receivers, in arms with planted gross lines of sight and at any thread count, and for a re-solved epoch at least 120 ms shorter with eight bands.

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
