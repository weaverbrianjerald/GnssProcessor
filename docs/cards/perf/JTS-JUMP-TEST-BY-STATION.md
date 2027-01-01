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

**Outcome.** Open (2026-12-31): built, and the same bytes in all 19 networks, 4,340 receiver starts and six runs with planted slips; the proof across thread counts (B4) and the gain (B5) are owed. The slip scans take 89.7 of the 366 ms of an epoch at 4 threads on 2026 day 146, and 53 of them are this test on one thread. With the decisions spread over the stations the scans are expected near 50 ms and the epoch about 40 ms lower. The bars ask for the same bytes in the 18 networks of the record, the simulator's stop and planted slips, and for at least 25 ms an epoch at 4 threads on a quiet machine.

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

## 2026-12-31: results of the builder

Code d9b07a1; 15698b6 changes two comments and the test file alone. The tables name the commit each bar was read at. Linux with GCC on the cluster, both sides, against d12f4f1.

| | read at | result | read from |
|---|---|---|---|
| B1 | d9b07a1 | passed: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,041 unit cases, 0 failed; the simulator's self-test exits 0 | `gates/cluster_drop/done/p2a_record_1/page.md` |
| B2 | d9b07a1 | open in part: every table is equal, but the page does not name them, and it does not show the run-end lines of the jump test | the same page |
| B3 | 15698b6 | passed: product, `network_events`, `network_if_slip` and `network_ring_fix` equal in all six runs; 619 flags together, 65 to 66 in the simulator's runs and 140 to 142 on day 146 | `done/p2a_slips_1/page.md`; counted again from the files by `phase2/p2a/b3_count.py` |
| B4, B5 | | not run: ordered by the managing session | |
| B6 | d9b07a1 whole, 15698b6 in part | passed: Debug build clean at both; 8,041 cases, 7,948 passed, 93 skipped, 0 failed, and the self-test 112 of 112 at d9b07a1; the 63 cases of the jump test's suites at 15698b6; the structure and docs checks pass | `phase2/p2a/b6/` |
| B7 | 15698b6 | passed: nine files, none of the kinds excluded | `git diff 9fd41d0` |

The slip table that the bar calls `network_slip_events` is written as `network_if_slip.csv` (key `network.trace_slip_events`).

**Planted slips.** Each run took 90 slips. At the planted epoch the test flagged 144 of 144 slips of 1 to 9 cycles on one band, 117 of 120 of (1,1), 120 of 120 of the pairs (4,5), (3,4), (7,9), (8,10), and 18 of 156 of 0.02 to 0.25 cycle. The forecast's ranges held in all six runs; small slips were flagged less often than the one in five it named. The simulator's page counts 6,246 to 7,654 wrong held links in these runs, the same on both sides: the planted cycles are not in the simulator's truth.

**The unit cases can fail.** With a station's counts added twice, and with one station's counts dropped, the case of the counts failed.

**Read, not tested.** An exception inside a station's task is kept and rethrown at that station's answer; no unit case covers it, it is covered by reading. `std::lgamma` stores a sign in the C library's global `signgam` on Linux, and tasks may now do so at the same time: the arguments are positive, the value is returned, and nothing reads `signgam`, so it stays as it is; `lgamma_r` is a later tidy.
