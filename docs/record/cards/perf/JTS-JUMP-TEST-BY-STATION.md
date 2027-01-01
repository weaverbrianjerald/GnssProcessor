# JTS: the jump test of the slip scans, station by station

**STATUS**

- **id:** JTS
- **topic:** perf
- **status:** closed
- **summary:** The four-value form of the geometry-free jump test decides each station's lines of sight in a task of its own, in parallel over the stations, and the flags are answered in station order as before. The output is the same bytes at any thread count, and an epoch is 27 ms shorter at 4 threads.
- **dates in the text:** 2026-12-18, 2026-12-30, 2026-12-31
- **knobs / posture:** none new. The switch of the whole per-station work, `network.parallel_stations`, turns the parallel decisions on (with more stations than `network.parallel_min_stations`), and `network.parallel_max_threads` sets the thread count; acts under `network.cycle_slip.gf_arc_jump_hybrid_m`, armed at 4, and under `gf_arc_jump_joint_bar`, not armed.
- **code:** `src/core/network/slip/GfArcJump.cpp` (`gfDecideStations`, `networkSlipDrainGfArcJump`), `include/network/slip/GfArcJumpStages.hpp`; cases in `tests/network/test_network_gf_arc_jump_stations.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2a/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r68/` and `D:/GnssProcessorSupport/runs_r68s1/`.
- **source:** order p2a of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2a_jump_by_station.md`); piece 1 (a) of `phase2/PLAN.md`; the measurement `phase2/MEASURED.md` of 2026-12-30.

**Outcome.** Closed (2026-12-31): taken into round 68, every bar met. The product and every table compared keep their bytes in all 19 networks, 4,340 receiver starts and six runs with planted slips, and at 1, 4 and 10 threads. On a quiet machine, 2026 day 146 at 4 threads, the slip scans fall from 87.3 to 56.1 ms an epoch and the epoch from 352.0 to 325.1 ms. The margins over the bars are small (1.2 and 1.9 ms), and the forecast was missed: about 50 ms was expected for the scans, and an epoch about 40 ms shorter. The piece has no key of its own.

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

## 2026-12-31: the last bars, and round 68

Linux with GCC on the cluster unless said otherwise, against d12f4f1. Source of B2, B4 and B5: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_01.md`.

| | read at | result |
|---|---|---|
| B2 | d9b07a1 | passed: `network_events` equal in 19 of 19 networks; the seven lines of the jump test at a run's start and end, and its lines for single epochs, equal in all 19 |
| B4 | d90a163 | passed: one product and one `network_events` in twenty runs of two hours, the control at 4 and 10 threads and the tip at 1, 4 and 10 |
| B5 | d90a163 | passed: see below |

**B5, the reading of record.** 2026 day 146, the second hour, on `cn-n-3` (the kind of machine the bars were written for), held whole from 16:17:08 to 16:44:26. Milliseconds an epoch, means of the runs:

| threads | | control | tip | lower by | bar |
|---|---|---|---|---|---|
| 4 | slip scans | 87.3 | 56.1 | 31.2 | 30 |
| 4 | whole epoch | 352.0 | 325.1 | 26.9 | 25 |
| 10 | slip scans | 78.5 | 40.3 | 38.2 | none |
| 10 | whole epoch | 300.5 | 262.1 | 38.3 | none |

- **The margins are small:** 1.2 and 1.9 ms. Each pair of runs alone is over both bars too (slip scans 30.0 and 32.4, epoch 25.5 and 28.4), and the tip is faster in 120 of 120 epochs of both pairs. The control's two runs are 1.4 ms apart, the tip's 4.2.
- **The forecast was missed:** about 50 ms was expected for the slip scans and 56.1 was measured; about 40 ms was expected for the epoch and 26.9 was measured.
- No stage is slower by over 3 ms; the largest is 0.7.
- A reading before it, on a machine 1.4 times faster (`cn-w-1`) that other jobs shared, gave 25.5 and 25.9 ms for the scans and 24.8 and 25.4 for the epoch. It missed the managing session's rule for taking the piece in before the reading of record.

**Which switch governs it.** The piece has no key of its own; card [SSP](../../../cards/perf/SSP-SERIAL-SPLIT.md) gives each of its stages one. The parallel decisions follow `network.parallel_stations`, the switch of the whole per-station work, the parallel scan before them included. With it off, with no more stations than `network.parallel_min_stations`, or with `network.parallel_max_threads` at 1, one thread decides the stations in order.

**In round 68,** joined with card [LRO](LRO-LIVE-RECORD-ONLY-OFF.md) at 0ab3813:

- The cluster: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,041 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r68_same/page.md`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r67rec` but for the columns of run times; 8,041 cases, 7,948 passed, 93 skipped, 0 failed; the self-test 112 of 112.

**Left as they are.** The sign that `std::lgamma` stores in a global of the C library on Linux: nothing reads it, and `lgamma_r` is a later tidy. The path of an exception inside a station's task is covered by reading only. The gain was not measured together with card LRO's.
