# JTS: the jump test of the slip scans, station by station

**STATUS**

- **id:** JTS
- **topic:** perf
- **status:** open
- **summary:** The four-value form of the geometry-free jump test decides each station's lines of sight in a task of its own, in parallel over the stations, and the flags are answered in station order as before. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-18, 2026-12-30, 2026-12-31
- **knobs / posture:** none new. The thread count of the station work (`network.parallel_max_threads`) governs it; acts under `network.cycle_slip.gf_arc_jump_hybrid_m`, armed at 4, and under `gf_arc_jump_joint_bar`, not armed.
- **code:** `src/core/network/slip/GfArcJump.cpp` (`gfDecideStations`, `networkSlipDrainGfArcJump`), `include/network/slip/GfArcJumpStages.hpp`; cases in `tests/network/test_network_gf_arc_jump_stations.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2a/`.
- **source:** order p2a of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2a_jump_by_station.md`); piece 1 (a) of `phase2/PLAN.md`; the measurement `phase2/MEASURED.md` of 2026-12-30.

**Outcome.** Open (2026-12-31): built, the proofs not yet read. The slip scans take 89.7 of the 366 ms of an epoch at 4 threads on 2026 day 146, and 53 of them are this test on one thread. With the decisions spread over the stations the scans are expected near 50 ms and the epoch about 40 ms lower. The bars ask for the same bytes in the 18 networks of the record, the simulator's stop and planted slips, and for at least 25 ms an epoch at 4 threads on a quiet machine.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after." The first task of Phase 2, in the opening message of 2026-12-31: "the jump test of the slip scans, station by station, the same output bytes".

## 2. What is changed

| step of the drain | before | now |
|---|---|---|
| every station steps its arcs | one thread | the same |
| the cold terms are fitted on the network's pool | one thread | the same |
| each station decides its lines of sight, and its arcs settle on the decisions | one station after the other, each answered before the next decides | all stations, one task each, in parallel |
| the flags are answered: counts, events, ambiguities freed | after each station's decisions | after all decisions, station by station in the same order |

No answer writes anything that a decision reads: a decision reads the knobs, the epoch's rows and samples, the fit and its own station's arcs. The five counts a decision makes are kept with its station and added in station order. No arithmetic of the test changes, and no key is added: one thread gives the earlier order of work.

The p-value is still formed for every tested line of sight. Forming it only where a flag is possible would save about 10 ms more and lose one count of the run end; the managing session ruled it out on 2026-12-31.

## 3. The bars (written 2026-12-31 14:23, before any run)

| | what | passes when |
|---|---|---|
| B1 | the 18 networks of the record, the simulator's stop, 4,340 receiver starts, the unit suite, against d12f4f1 | every product and compared table equal; 0 cases failed |
| B2 | the same runs | `network_events` and the run-end lines of the jump test equal in all 19 |
| B3 | planted slips on the simulator and 2026 day 146, three hours each, at most 6 runs | product, `network_events` and `network_slip_events` equal; at least 200 flags in all and 20 in each run |
| B4 | 1, 4 and 10 threads, and three runs at 10 | products and `network_events` equal among all and to the control |
| B5 | 2026 day 146, second hour, a machine to itself, two runs a side at 4 and at 10 threads | at 4 threads the slip scans at least 30 ms lower and the epoch at least 25 ms lower |
| B6 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the two structure checks pass |
| B7 | the difference to 9fd41d0 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under 25 ms at 4 threads the change is not merged for its gain.
