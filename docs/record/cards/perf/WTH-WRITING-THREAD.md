# WTH: files and log lines written by a thread of their own

**STATUS**

- **id:** WTH
- **topic:** perf
- **status:** closed
- **summary:** An epoch of the network waits for the drive while it writes traces, products and saved states. One thread that writes them all in the background was built, with the same bytes, timed on a quiet machine against a bar frozen before, and not taken in: it met one point of three.
- **dates in the text:** 2026-12-27, 2026-12-28
- **knobs / posture:** none. Not in the program.
- **code:** on the branch `perf/background-writer-2026-12-27` (088a6a5) alone: `logging/BackgroundFile` (the thread, its queue, the stream), `logging/BackgroundSink` (log lines), `logging/LogManager` (`writeInBackground`), `network/state/SnapshotWriter` (saved states).
- **run dirs:** `D:/GnssProcessorSupport/gates/bg_writer_1227/`.
- **source:** the managing session's ruling of 2026-12-27 on the longest epoch (`gates/full_network_1227/BUDGET.md`, section 1a; `gates/week_1221/reports/buildtime_20.md`); step 4 of `gates/week_1221/orders/full_network_1227.md`.

**Outcome.** Not taken in (2026-12-28). Where a state of 19 MB is saved at every epoch the thread shortens the mean epoch from 1,255 to 755 ms. With every trace on and no saved state it gives nothing, and beside a second program that writes to the same drive without a pause one epoch waited 22 s against 4 s without it: the thread takes the work and not the bytes, and when its queue of 256 MB is full an epoch waits for all of it. The bar asked for all three points. Saving the state at every tenth epoch would, by calculation, give most of the gain with no code.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What waited

Each trace row was flushed by the thread that solves the epoch, each info line twice (log file and console), and the saved state was written whole at its epoch: 111 ms for the 3.5 MB of an older network of 45 stations. Today's state is 15 to 19 MB.
In the record two runs stood still at 07:43:31 for 4.7 and 5.1 s, both in a stage that was writing.

## 2. What is built

| | how |
|---|---|
| **the thread** | one for the program, one queue, first in first out, so the order within a file is the order of the writes |
| **a file** | an output stream; a row is handed over when it is flushed; `close()` returns with the whole file on the drive |
| **a saved state** | the state is formed at its epoch as before and handed over; the swap of the old file for the new one is made by the thread, after the bytes |
| **log lines** | formatted on the thread that writes them, with its time and epoch; written in the background from the first epoch to the last. An error line, and everything before it, is on the drive before the call returns |
| **a drive that cannot keep up** | at most 256 MB wait; then the writer of the next row waits, as before |
| **a slow drive** | one line at the run end, only when one write took a second or more, or a row had to wait |

**What is lost by it:** a program killed from outside loses the rows still waiting, where it lost at most one before. A crash that goes through the program's own error line does not.

## 3. The check, and its forecast (frozen 2026-12-27 12:20, before any run)

1. **Unit cases:** the same bytes as a direct stream, over many files and threads; the order; a full queue; a failed write reported; log lines equal to a direct write, epoch field included; an error line on the drive at return.
2. **Four starts of 30 minutes** from the saved states of the simulator and of day 146, the engine before it and the one with it: products and every trace the same bytes, log lines the same but for times. *One different byte stops it.*
3. **A saved state written in the background is the same file:** one start with `state_snapshot_interval_s` 600, both engines.

| | forecast |
|---|---|
| mean epoch, quiet drive | 0 to 5 % shorter |
| most bytes waiting at once, without saved states | under 2 MB |
| epoch at which a state is saved, over its neighbors | from 200 to 500 ms down to 60 to 200 ms (forming the text stays) |

## 2026-12-27, 13:50: the byte check passed; no gain in time shown

Engines `gnss_processor_m1227r51` and `gnss_processor_bgwriter1227` (cfe8216), starts of 30 minutes from the saved states of int 47879cf, `gates/bg_writer_1227/runs`:

| | simulator | day 146 | day 146, a state saved every 10 minutes |
|---|---|---|---|
| products | the same bytes | the same bytes | the same bytes |
| traces and log lines | the same but for measured times | the same | the same |
| the saved states | | | four files, the same but for the line with the time of writing |
| mean epoch, before and after | 584, 604 ms | 796, 799 ms | 1,143, 1,374 ms |
| longest epoch | 1,218, 1,300 ms | 1,586, 1,568 ms | 3,401, 3,216 ms |

- **The time forecast (0 to 5 % shorter) is not met.** The machine was shared, and the last pair moved by 20 % with the load alone, so these runs can show neither a gain nor a loss. The drive did not stall in any of them.
- **The time to form a saved state was not separated:** its epochs are also the ones with the sweep of all stations.
- **Unit cases:** the 14 of the thread pass. One existing product case read the file right after `flush()`, which no longer waits for the drive; it and seven files with the same pattern now wait (`tests/support/OnDrive.hpp`, 90777d3). A build in which the
  thread sleeps 25 ms before every write runs over all 66 test files that write and read back.

## 2026-12-27, 17:53: the tests with a slow drive, and on int 80f3eb2

- **With a drive made slow** (the thread sleeps 25 ms before every write; a build for this test only): 66 test files that write and read back, 940 cases passed, 6 skipped, 1 failed. The failed one (`tests/network/test_network_live_record.cpp`) read the live record right after `flush()`; it now
  waits for the drive (48ad165), and the comment of `flush()` says that it does not wait. The 25 ms are not in the branch.
- **Round 52 merged in (1daac55):** its new test files read no file that a run is still writing. One build of this branch together with the restart mend of card WRS (4687fb6, Release): 312 cases of 19 test files, all passed, none skipped.
- **Still open:** a gain in time. It needs a run on a machine without other work, or a drive that stalls.

## 2026-12-27, 18:29: a second reader's finding, mended; what a kill loses, corrected

- **Found by session integ-r50:** an exception on the writing thread ended the program, with every row that still waited. spdlog's sinks throw when a log file cannot be renamed at its 5 MB (another program holds the older one open) and when the drive is full; its logger caught both before.
- **Mended (d6271be):** each sink is caught as the logger does it (a message on the console, at most one a second; the other sinks get the line). The thread catches whatever a job throws, counts it, and the run's end names the count and the first text. A saved state's failure reaches the run as before.
- **Proof:** one build with the restart mend (c0e90a0, trial branch), 316 cases of 19 test files, all passed. Four are new: a job that throws, a sink that always fails, a state that cannot be written, and a log file whose older copy another handle holds open. In the last the rename really failed, the program went on, and the
  later lines are in the file.
- **Correction of sections 1 and 2.** "Each trace row was flushed by the thread that solves the epoch" is true of a few streams only (product, live record, some monitors, the log lines). Most traces went out in blocks of 4 KB. So "it lost at most one before" is wrong for them:

| a program killed from outside loses | before | with the thread |
|---|---|---|
| product, live record (flushed at each epoch) | nothing that was flushed | what still waits in the queue: milliseconds of it, or as long as the drive stalls |
| a trace that is not flushed | up to 4 KB a file | up to 64 KB a file, and the queue |
| a saved state | the old one or the new one, whole | the same: written to a file of its own, closed, then renamed. The run counts it as written only after the rename |

"Written" means handed to the system in both; neither waits for the device itself.

## Results of 2026-12-27: on round 53

Merged with round 53 (e32bced) and built together with card TWP's piece (`try/buildtime-r54`, 309775e): 379 unit cases passed. Day 146 with two systems, 30 minutes from its saved state, two saved states written: the same products, saved states and traces as round 53's engine; what differs is measured times, times of writing, folder names and the manifest's
list of keys (`D:/GnssProcessorSupport/gates/bg_writer_1227/r54same/`). The timing on a quiet machine is still to come.

## 2026-12-28, 02:12: the timing on a quiet machine: one point of three, so it is dropped

All six slots of the run gate, 01:45:52 to 02:12:14, nothing else in the gate. Day 146 with two systems, 30 minutes from its saved state, 4 threads: round 53's engine and the joint one with the thread (309775e) in turn. The bar was frozen on 2026-12-27 before any of it (`D:/GnssProcessorSupport/gates/bg_writer_1227/BAR_round54.md`). Two other sessions had
read and computed beside the first three pairs. That was reported to me before I had looked at a time, and the three pairs were run again at the end of the window (`timing/NOTE_overlap.md`).
The last of the repeats, one without the thread, had a short reader beside it as well. It changes nothing: the slowest live run with the thread (808 ms) is 191 ms and 19 % under the fastest without it (999 ms).

| posture | mean epoch without the thread, each run | with it | longest epoch without | with |
|---|---|---|---|---|
| live: a state saved at every epoch, the record's checks off | 999, 1,651, 1,116 ms | 808, 714, 744 | 2,696 ms | 1,140 |
| the same, disturbed, not counted | 1,650, 1,251, 1,235 | 791, 832, 784 | 2,755 | 1,071 |
| record: every trace, no state | 576, 567, 622 | 564, 665, 605 | 963 | 1,044 |
| live beside a program that writes 2 GB files without a pause | 1,631, 1,528 | 1,711, 811 | 4,138 | **22,219** |

| point of the bar | read | |
|---|---|---|
| 1. live posture: at least 100 ms and 10 % shorter | 500 ms, 40 % | met |
| 2. record posture: at most 1 % longer | 3.9 % longer; the three pairs -13, +98 and -17 ms, and one engine's own runs differ by 10 % | **missed** |
| 3. busy drive: the longest epoch at most half of today's | 5.4 times it | **missed** |

**Why 22 s.** The runs are not paced: 30 minutes of data pass in about one, so an epoch hands over some 20 MB about every second. Without the thread the epoch waits for each file and so slows down with the drive. With it the epochs run on, the drive falls behind, and after 16 epochs the queue was full. Three epochs in a row then waited 16, 22 and 6 s. In the
other busy run the queue never filled and the longest epoch was 2.1 s, half of today's and still over the bar.

**What a test of three pairs cannot say:** whether the record posture is 1 % longer or not. Two of three pairs were shorter. The bar was set finer than the machine's own spread.

**What stays.** The cost of a saved state is now known: about half a second for 19 MB, nearly all of the live posture's gain. At one state in ten epochs that would be about 50 ms an epoch (calculated, not run), with the setting that exists (`network.state_snapshot_interval_s`). A thread for the saved states alone, with one state under way at most and the next one left out while it is, would be
another card with a bar of its own, and a paced run to judge it.
