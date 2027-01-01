# ARP: a receiver set up beside a network takes its products from memory

**STATUS**

- **id:** ARP
- **topic:** perf
- **status:** open
- **summary:** When the network asks about a station, the station gets a receiver of its own, and setting it up read the parsed products from the disk again, about 155 ms of waiting in that epoch. The records were then thrown away: every model of a receiver reads the run's own tables. The set-up no longer reads a product file once the run has loaded them. No key; the same bytes expected.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-27, 2026-12-31
- **knobs / posture:** none new. Acts wherever an engine is set up in a process whose products are loaded.
- **code:** `src/core/realtime/RealTimeEngineInit.cpp` (`RealTimeEngine::initProducts`); cases in `tests/test_receiver_products_in_memory.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2h/`.
- **source:** order p2h of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2h_asked_receiver_products.md`); the longest epochs in `phase2/reports/hpc_p2_06.md`, section 5.

**Outcome.** Open. The receivers already read the tables the network holds; only a discarded load is removed. Built and proven to the builder's part on 2026-12-31: the record's 19 networks, 4,340 receiver starts and six arms with 40 set-ups of a station's receiver are the same bytes (H1, H2), and Windows passes (H6, H7). Open: every log line of the raw runs (H3), the thread counts (H4) and the gain (H5), which the managing session orders. No key.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The author's words

2026-12-18: "Split serial seems helpful regardless so perhaps we start there then try cheaper channels after."

2026-12-27: "I want our network to actually produce all systems/signals/channels available with efficiency to run in real-time!"

## 2. What is changed

| | before | now |
|---|---|---|
| the tables a receiver's models read | the process-wide `ProductCache`, filled by the network | the same |
| a set-up with the cache loaded | reads orbits, clocks, antennas, Earth rotation and the navigation header, and checks their source files; the cache refuses the records | reads none of them |
| the receiver's own parser | holds a full set of records for the receiver's life, read by nobody | empty |
| a set-up with the cache empty (a single real-time user, a replay) | loads | the same |

**Scope.** The rule is one test at the one place where an engine loads: the cache is loaded. It acts for a station's receiver (a question, a return, a second proof) and for the built-in user at the run's start.

**Log.** `Product cache: N orbits, M clocks` stays, with the counts of the tables in memory. The lines of the discarded load, all of the loggers `product_cache`, `product_parser` and `ppp_model`, which are off by default, are no longer written at such a set-up; `product_cache` says in one line that the products are in memory.

**Not changed.** The station's observation file is still read for its header, and the grids and station tables of the tide models as before: none of them is a product of this path.

No key is added: the output is the same bytes.

## 3. The bars (the managing session's, written 2026-12-31 21:59, before any run)

| | what | passes when |
|---|---|---|
| H1 | the 18 networks of the record, the simulator's stop, 4,340 receiver starts, the unit suite, against 3a51357 | every product and compared table equal; 0 cases failed |
| H2 | at most 6 arms chosen for their asked stations | every product and compared table equal, `network_events` among them; at least 3 set-ups in each arm and 20 together, the same on both sides |
| H3 | the raw runs | `network_events` equal; every line of `stdout` equal but for the named lines of a set-up's load |
| H4 | 1, 4 and 10 threads, three runs at 10 | products and `network_events` equal among all and to the control |
| H5 | a machine to itself, two systems, 4 threads, two pairs | the mean of the epochs with a set-up at least 70 ms lower |
| H6 | Windows | Debug build clean, unit suite 0 failed, simulator self-test 112 of 112, the structure and docs checks pass |
| H7 | the difference to 3a51357 | no reference file, no ledger file, no trace header |

Under 70 ms the change is not merged for its gain.

## 2026-12-31: results of the builder

Code 6f9d374, every bar below read at that commit. The cluster's runs are Linux with GCC on both sides, against 3a51357.

| | result | read from |
|---|---|---|
| H1 | passed: 19 of 19 networks equal in the product and in every table compared (41 with two systems, 39 with GPS alone); 4,340 of 4,340 receiver starts equal; 8,059 unit cases, 0 failed; the self-test exits 0 | `gates/cluster_drop/done/p2h_record_1/page.md` |
| H2 | passed: product, `network_events`, `network_ring_fix`, `network_epoch_status`, `network_station_position` and `closed_loop_trace` equal in all six arms; set-ups 11, 6, 6, 6, 6 and 5, together 40, the same on both sides | `done/p2h_arms_1/page.md`; counted by `phase2/p2h/h2_count.py` |
| H3, H4, H5 | not run: ordered by the managing session | |
| H6 | passed: Debug build clean; 8,059 cases, 7,966 passed, 93 skipped, 0 failed (5 new, all ran); self-test 112 of 112; the structure and docs checks pass | `phase2/p2h/h6/` |
| H7 | passed: none of the kinds excluded | `git diff 3a51357` |

**One arm is longer than the others.** The simulator's stop of the record sets up one station receiver, under the bar's three. The simulator's day with moved stations and two stops (24 h) was taken instead; its eleven set-ups are seven questions and four receivers of stations out, second proofs among them.

**A first run of the Windows suite failed one case, by the builder's own hand.** The old load had been put back into the source to see that the cases notice it (one of the five does, the one on the files). The source was then restored with its old write time, so the next build kept the object of the trial. With the file compiled again the whole suite passes. The same commit had passed on the cluster.

**Log lines.** The last 1,500 lines of each arm's log are the same on both sides once run times, spacing, folder names and the order of the table sorted by time are set aside.
