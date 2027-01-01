# ARP: a receiver set up beside a network takes its products from memory

**STATUS**

- **id:** ARP
- **topic:** perf
- **status:** closed
- **summary:** When the network asks about a station, the station gets a receiver of its own, and setting it up read the parsed products from the disk again, about 155 ms of waiting in that epoch. The records were then thrown away: every model of a receiver reads the run's own tables. The set-up no longer reads a product file once the run has loaded them. No key; the same bytes. An epoch with a set-up is 187 ms shorter.
- **dates in the text:** 2026-12-18, 2026-12-22, 2026-12-27, 2026-12-31, 2027-01-01
- **knobs / posture:** none new. Acts wherever an engine is set up in a process whose products are loaded.
- **code:** `src/core/realtime/RealTimeEngineInit.cpp` (`RealTimeEngine::initProducts`); cases in `tests/test_receiver_products_in_memory.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/week_1228/phase2/p2h/`; the round's proof `D:/GnssProcessorSupport/gates/merge_r71/` and `D:/GnssProcessorSupport/runs_r71s1/`.
- **source:** order p2h of the managing session, 2026-12-31 (`D:/GnssProcessorSupport/gates/week_1228/phase2/orders/p2h_asked_receiver_products.md`); the longest epochs in `phase2/reports/hpc_p2_06.md`, section 5.

**Outcome.** Closed (2027-01-01): taken into round 71, every bar of the card met; the round's bar on the seam gate is missed as frozen in one arm, for a line of run times. The receivers already read the tables the network holds; only a discarded load is removed. The product and every table compared keep their bytes in 19 networks, 4,340 receiver starts and six arms with 40 set-ups, and at 1, 4 and 10 threads. On a quiet machine with two systems at 4 threads the epochs with a set-up fall from 637.5 to 451.0 ms, 186.5 against a bar of 70. That no product file is opened inside a network rests on a unit case, the reading and the time. The piece has no key.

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

## 2027-01-01: the last bars, and round 71

Read by the HPC session at 6f9d374 against 3a51357, 2026-12-31. Source: `D:/GnssProcessorSupport/gates/week_1228/phase2/reports/hpc_p2_09.md`. H1, H2, H6 and H7 stand in the table above.

| | result |
|---|---|
| H3 | passed: `network_events` and every line of `stdout`, times apart, equal in 19 networks and 6 arms |
| H4 | passed: one product and one `network_events` over seven runs at 1, 4 and 10 threads |
| H5 | passed: see below |

**H5, the gain.** `cn-n-1` held whole, two pairs, the sides interleaved; two systems at 4 threads, 2026 day 143, the six epochs in which a station's receiver is set up. Milliseconds:

| | control | tip | lower by |
|---|---|---|---|
| epochs with a set-up (bar 70) | 637.5 | 451.0 | 186.5; the pairs 182.8 and 190.2 |
| the longest epoch but the first | 660.6 | 549.5 | 111.1; it is no longer an epoch with a set-up |
| the 713 epochs without a set-up | 337.9 | 335.5 | 2.4 |
| peak memory of the run, MB | 4,230 | 3,454 | 777 |

The control's own two runs lie 0.9 ms apart. The gain is over the forecast of 110.

**In round 71,** joined with card [RCC](RCC-REDUNDANCY-CENSUS-CHEAPER.md) on top of round 70. Two mends from the second reading:

- The comments in `RealTimeEngineInit.cpp`: beside a network the network loads and no engine does, and a load that found no record counts as loaded.
- A sixth unit case: a set-up beside a cache that was loaded with no orbit and no clock, as a network on broadcast orbits leaves it. The test day now holds biases and Earth rotation too, so a load of those files alone is noticed.

- The cluster, against e508c17: 19 of 19 networks and 4,340 of 4,340 receiver starts equal in every table compared; 8,081 unit cases, 0 failed; 0 wrong held and 0 wrong tree links in the three simulator runs (`gates/cluster_drop/done/r71_same/page.md`). Seven arms on the paths the two pieces were proven on, equal as well: three with 23 set-ups of a station's receiver together, four with 134 sweeps of the census, 14 of them beside a re-solve (`done/r71_arms/page.md`, counted in `gates/merge_r71/arms.txt`).
- Windows: two networks of the record (2026 day 146 and the simulator, GPS with Galileo, six hours) equal to `runs_r70rec` but for the columns of run times, and no line of `stdout` unlike in anything but run times; 8,081 cases, 7,988 passed, 93 skipped, 0 failed; the self-test 112 of 112.
- The real-time engine's seam gate, the engine of record of round 70 against the round's: arms `sbf`, `sbf_bssd` and `sbf_te` pass; arm `cl` fails on one line of run times that the gate does not mask, as the unchanged engine does against itself (`gates/merge_r71/seam_compare.txt`, `seam_control_compare.txt`). The bar asked for every arm equal to the byte and is **missed as frozen in arm `cl`**. By the managing session's ruling of 2027-01-01 (`gates/merge_r71/GO.txt`) the round goes on: the bar was set wrong, since it was not tried on a control before it was frozen. All ten tables and every other log line of `cl` are equal, and the arm took the case it was wanted for, a network on broadcast orbits whose product cache holds 0 orbits and 0 clocks.

**Limits.**

- No run shows directly that a set-up inside a network opens no product file (the loggers that would say so are off); it rests on a unit case, on the reading and on the time that went. A network fed by live streams was not run.
- A set-up no longer logs a product file that went missing in mid-run, and no longer writes the disk cache of parsed products; both were side effects of a load whose records nobody read.
- The round's bar on the seam gate is missed as frozen in arm `cl` for one line of run times that the gate does not mask; the unchanged engine fails it the same way. A mask for that line in `scripts/rt_seam_compare.py` is a follow-up, not made in this round.

**Not run.** The gain together with card RCC's or round 70's; the 24 keys of the live overlay off.
