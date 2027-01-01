# SRS: what is left of the slip scans on one thread, station by station

**STATUS**

- **id:** SRS
- **topic:** perf
- **status:** open
- **summary:** The raw slip observables, the stepping of the geometry-free jump test and the terms of its four-value form are computed station by station in parallel; what the stations share is put together in station order. The output is meant to be the same bytes at any thread count.
- **dates in the text:** 2026-12-18, 2026-12-31
- **knobs / posture:** none new. The switch of the whole per-station work, `network.parallel_stations`, turns the parallel stages on (with more stations than `network.parallel_min_stations`), and `network.parallel_max_threads` sets the thread count.
- **code:** `include/network/slip/StationTasks.hpp` (`forEachSlipStation`), `src/core/network/slip/RawObservables.cpp` (`networkComputeRawObservables`, `networkQualifyRawObservables`), `src/core/network/slip/PassASlipScan.cpp` (`passARawObservables`), `src/core/network/slip/GfArcJump.cpp` (`gfStepStations`, `gfHybridTerms`, `gfFitHybridTerms`); cases in `tests/network/test_network_slip_scan_stations.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2f/`.
- **source:** order p2f of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2f_slip_scans_rest_by_station.md`); the measurement `phase2/reports/hpc_p2_02.md`, finding 4; card [JTS](../../record/cards/perf/JTS-JUMP-TEST-BY-STATION.md), whose work this continues.

**Outcome.** Open (pre-registered 2026-12-31). After card JTS the slip scans still hold about 24 ms an epoch on one thread with two systems at 4 threads, and 45 ms with eight bands at 10. About 16 ms of it is work of single stations and is moved into parallel tasks; the ionosphere-free test, 2.5 ms, stays. The proof (equal bytes) and the timing are owed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after."

## 2. What is changed

| part | its own work, now one task a station | put together afterwards, in station order |
|---|---|---|
| raw observables, formed | the station's rows | the count of tracker signals that are not the latched one; the counts of the lookups |
| raw observables, qualified | steps, scales, loss-of-lock credibility, returns, history | the lists of single-signal steps, returns and returning signals, the set of stepped links, nine counts |
| jump test, stepping | the station's arcs | the count of samples |
| jump test, terms | three values a link, its own scale, the station's leave-one-out centre and scale | the network's pool of each term, element for element in the earlier order |

The fit on the pool, the answers to the flags and every event stay on one thread. No arithmetic changes and no key is added: one thread gives the earlier order of work.

A station with a carrier whose lookup may write a warning (GLONASS, whose carriers depend on a frequency slot, or a band its constellation does not have) has its rows formed after the others, on the calling thread, so the lines of the log keep their order.

**Left as it is: the ionosphere-free test.** Its pools are formed by signal pair over the whole network, and its decisions, events and trace rows stand pair by pair and then station by station. A station's work is cut into as many pieces as there are pair kinds, and each piece writes shared response state between its events.

## 3. The bars (the managing session's, written 2026-12-31 20:08, before any run)

| | what | passes when |
|---|---|---|
| F1 | the record's 18 networks, the simulator's stop, 4,340 receiver starts, the unit suite, against 3a51357 | every product and compared table equal; 0 cases failed |
| F2 | planted slips on the simulator and 2026 day 146, three hours each; the end-to-end simulator day; an hour with eight bands; at most 8 runs | product and every compared table equal; at least 200 `T1_gf_jump` events over the planted runs and 20 in each |
| F3 | the runs of F1 and F2 | `network_events` and every run-end line of the slip scans equal |
| F4 | 1, 4 and 10 threads, three runs at 10, two systems and eight bands | products and `network_events` equal among all and to the control |
| F5 | a machine to itself, the sides interleaved, two pairs | two systems at 4 threads: the slip scans' stage at least 6 ms lower |
| F6 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the structure checks and the docs check pass |
| F7 | the difference to 3a51357 | no reference file, no ledger file, nothing under `src/core/realtime/`, no trace header |

Under 6 ms the change is not merged for its gain.
