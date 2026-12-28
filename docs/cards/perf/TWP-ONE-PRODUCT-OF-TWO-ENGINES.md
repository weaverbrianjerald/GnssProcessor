# TWP: one product from the slow and the fast engine

**STATUS**

- **id:** TWP
- **topic:** perf
- **status:** open
- **summary:** Piece 4 of card TWE. The fast engine writes the product a receiver reads: every epoch whole, its own satellite clocks with the biases, flags and counters of the network solve they were computed with, named on the epoch line. A receiver needs no change. A late solve is bridged for 300 s, a skipped solve's marks are kept.
- **dates in the text:** 2026-12-27, 2026-12-28
- **knobs / posture:** `network.fast_engine.slow_product` (default empty: the fast engine writes no product); `network.closed_loop.carry.clock_each_second` (default false: the receiver's side, section 7); in no reference file.
- **code:** `network/emit/FastProduct` (the epoch, the marks, the seams), called from the fast engine's branch of `ApplicationNetworkEpoch.cpp`; `solve=` on the E line in `products/NetworkProductIO`; `realtime/CarryClock` (the receiver's carry between two updates).
- **run dirs:** `D:/GnssProcessorSupport/gates/one_product_1227/`, `D:/GnssProcessorSupport/runs_oneproduct/`.
- **source:** `D:/GnssProcessorSupport/gates/full_network_1227/ONE_PRODUCT.md` (the design, the frozen forecasts and the readings, with the answers of the sessions that own the fast engine and the receiver).

**Outcome.** Built and read once (2026-12-27), on the simulator and on day 146 at 30 s. Every bias, flag and counter of the one product is that of the solve named, each mark goes out once, and the clocks differ from the network's of the same epoch by 1.9 and 1.4 mm rms between satellites. A fixed receiver differs by 0.2 mm; three that were still converging by 7 to 10 mm in both directions. When the slow engine stops for 2 minutes, four receivers on the one product keep every integer and stay within 2 mm; on the slow product all four lose theirs. At 1 s on simulated clocks that move within 30 s it takes the error of the noisy GPS satellites since the last full 30 s from 5.8 to 1.6 mm beside a 30 s clock file and from 14.8 to 1.7 beside an a priori that does not know the motion; the others stay as they were or gain. Still open: real 1 s data, and the receivers' first fix on many starts.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What is written, and by whom

**The fast engine writes whole epochs.** A clock is right only with the biases it was computed with. With one writer and whole epochs a receiver cannot combine the clock of one solve with the phase bias of the next.

| record | from | its time |
|---|---|---|
| satellite clock and its accuracy | the slow product's clock of the solve in use, moved by the change that the fast solve found since | the epoch itself |
| code and phase biases, wide-lane numbers, discontinuity counters | the solve in use | the solve's epoch, `solve=<week>:<second>` on the E line |
| link ionosphere, station wet delay | the solve in use | written only in the epoch that takes a solve up |

The slow engine writes its product as before. The fast engine follows that file with the reader of a live receiver and joins it with the hand-over by its epoch.

## 2. The rules

1. **A new solve is taken up** at the first epoch at which both its files are there and it is `age_s` old. Clocks and biases change in the same epoch.
2. **Marks go out once,** in that epoch: datum changes, bumps, level steps, a new contract, broadcast records. Those of solves that were never used are joined with them. The discontinuity counters are running totals and need no joining.
3. **An epoch that cannot carry the marks keeps them** for the next one.
4. **The stated accuracy grows with the solve's age:** its square by (0.26 mm)^2 a second, read on the simulator.
5. **A satellite gets no clock** when fewer than two stations see its phase, or when it had risen less than 10 minutes before a solve that is by now over 60 s old. Its biases stay.
6. **Without a solve younger than `max_age_s`** the epoch is a status line without clocks, as when the network withholds an epoch.

## 3. What it does not do yet

- **Two counts of product epochs** in the regional pair (the ionosphere's scale, the wet-delay prior) would count copies of one solve as samples at 1 s. Both are off in the reference files. Before a regional product is written at 1 s they have to count by `solve=`.
- **At 1 s the fast engine needs `network.fast_engine.mw_wait_s` longer than the run** (card TWE): the code's noise lasts about 10 s, and the wide-lane slip test cuts good arcs otherwise, 444 in ten minutes of the simulator. Silent, it cuts none, and 120 of 120 planted slips are still found by the joint jump test. At 5 s nothing has to be set.
- **In its first 30 to 60 s the fast engine has clocks from code alone,** up to 1 m off, with no station in phase. Rule 5's floor of two stations in phase keeps them out of the product.
- **One login for both engines at a caster** needs a small relay outside the program; on files it is not needed.
- **The size:** 16.8 kB an epoch, 1.5 GB a day at 1 s. Biases that repeat could be left out on a wire that needs it.

## 4. Results of 2026-12-27: the first runs

Engine of f6bff46, 142 unit cases. The fast engine at 30 s on the finished slow runs of card TWE, piece 3, hand-overs 30 s old; 60 epochs each. Forecast frozen before (`ONE_PRODUCT.md`, 6b).

| | simulator | day 146 |
|---|---|---|
| bias records that differ from those of the solve named | 0 of 19,412 | 0 of 23,926 |
| clock counters that differ | 0 | 0 |
| marks of the slow product, and in the one product | 2, each once, 30 s later | none in the half hour |
| satellites left without a clock | 1 of 3,372 | 0 of 3,720 |
| clocks against the network's of the epoch, between satellites, rms | 1.88 mm | 1.42 mm |
| other files with and without the key | the same bytes, but for measured run times | the same |

| receiver, 29 minutes | first fix, slow and one product | position error, median of the last 15 minutes |
|---|---|---|
| DAV1 | 8.5 and 8.5 minutes | 9.1 and 9.3 mm |
| UTQI | none for good | 157 and 167 mm |
| S36 (simulator) | none for good | 141 and 150 mm |
| S54 (simulator) | none for good | 246 and 239 mm |

**One forecast was missed:** 2 mm was expected for every receiver. That holds after a fix. Before it a receiver reads its position from small changes of the phases while the satellites move, and enlarges a clock error of 1.4 mm many times. Whether the first fix comes later in the mean needs many starts.

**What these beds cannot show:** a gain from clocks sent more often. The a priori clock file already holds the motion of the clocks within 30 s, so holding the clock for 30 s gives 0.6 mm on day 146 and the fast solve 1.4. The gain can be read where the a priori does not know the clock.

## 5. Results of 2026-12-27: the slow engine stops and starts again

The slow engine ended after its solve of 03:12:00 and started again from its own saved state, 2 or 8 minutes later (2.5 and 8.5 on the simulator, whose grid starts half a minute off). The fast engine ran through at 30 s. Forecast frozen before (`ONE_PRODUCT.md`, 6c).

| | simulator | day 146 |
|---|---|---|
| last solve used up to | 300 s, then epochs without clocks | the same |
| biases not of the solve named, counters that go down | 0, 0 | 0, 0 |
| marks after the start | once each | once each |
| clocks in the pause against the run without a stop: solves up to 120 s old, 150 to 300 s old | 2.35 and 3.38 mm | 1.55 and 2.97 mm |
| clocks after the start against the network's of the epoch: first five minutes, later | 7.6 and 1.8 mm | 1.4 and 1.4 mm (2 minutes); 6.4 and 1.4 (8 minutes) |

| 2 minutes, day 146 | receiver on the slow product | on the one product | without a stop |
|---|---|---|---|
| integers held in the minutes 12 to 20 | 0 at all four | 11 to 16, none lost | the same |
| position error, median of the minutes 12 to 20 | 65, 140, 209, 224 mm | 12, 6, 9, 14 mm | 12, 6, 10, 14 mm |
| integers held again after the restart | after 8.5 to 10.5 minutes | never lost | |

**After 8 minutes both products lose the fixes,** as the limit of 300 s says. On the slow product they are lost at the first missing epoch, on the one product 5 minutes later. Afterwards both start anew. ARHT and CEDU fix at the same epoch on both, 8.5 minutes after the restart (last epoch, one product and slow: 16 and 22 mm, 10 and 8 mm), DAV1 and HARB
on neither before the run ends. No receiver holds a wrong integer. While they converge the one product's receivers are 42, 75 and 130 mm worse and once 81 mm better (medians of the last minutes).

**Why the clocks after a restart missed the forecast:** the network's own first two solves after a stop that breaks its arcs are poor. Its clocks change by 7 to 25 mm from one epoch to the next for a minute and a half, then by 1. The one product uses each solve 30 s later, so its two poor epochs are 30 s later too: 14 to 17 mm in the first
minute, 0.5 to 3.9 at 1.5 minutes, 1 to 2.3 from then on. It adds nothing of its own. A stop of 2 minutes on day 146 broke no arc, and there nothing of it is seen (1.4 mm).

**Not tested:** a reader that follows the slow product while it is written anew from length zero.

## 6. Results of 2026-12-27: on round 53, together with the writing thread

One engine with round 53, the fast engine, this product and the writing thread of card WTH (`try/buildtime-r54`, 309775e): 379 unit cases passed. Against the first engine of section 4 (`D:/GnssProcessorSupport/gates/bg_writer_1227/r54same/`):

- **Simulator:** the same product, to the byte.
- **Day 146: not the same,** by up to 0.003 mm rms in any five minutes; every bias is still that of the solve named. The forecast had said "the same".
- **The cause** is round 53's restart mend (card WRS): the wait after a start (`network.fast_engine.mw_wait_s`) now holds back the wide-lane test alone and no longer the receiver's own loss-of-lock flag. Without that wait both engines write the same product to the byte.

## 6a. The second reading of 2026-12-27, and what it changed

Read by the session that owns the fast engine. The arithmetic of clocks and marks, the field on the epoch line, the loader's refusals and the path without the key: nothing found. Mended after it, each with a unit case:

| found | mended |
|---|---|
| the run called its own file a stale product of an earlier run and wrote a failed contract check | the one product's own report closes the file, reads it back, and writes the check |
| the marks of a solve were lost when its hand-over never came, or when an epoch ended before the product was written | the product goes by its own memory of the solve it took up last and joins every product epoch in between |
| a clock-level step stands on the clock record: a satellite without a clock in that epoch, or missing in the solve taken up, lost it | the step waits for the satellite's next clock |
| nothing compared the a priori products of the two runs, and a clock record is a correction to it | the first contract is compared: without a common clock file the slow run is refused. Lists that differ and share one get a warning, because a run names the files of its own time window, and a fast engine started again on the second day names fewer |

**Proven after the mends** (9587150): 159 unit cases; the one product of day 146 and of the simulator the same bytes as before them, the check at the end PASS on both.

**Beside a running slow engine** its product needs `network.emit_epoch_end` and `network.product_flush_per_epoch`. Without them the reader knows an epoch as complete only when the next one is out, so a solve is taken up 30 s late and the last one before a stop never. The reference files have neither. The fast engine says so at its start. The runs of sections 4 and 5
read finished files and do not show it.

**The check at the end reads the whole file back.** At 1 s that is 1.45 GB of text a day, and several times that in memory. It needs a bound (the head and a count of the epochs) before the first day at 1 s.

**The hand-over's folder** has to be empty at the start of a slow run: a file names its epoch and not its run. One solve is 0.55 MB, 1.6 GB a day, and nothing removes the old ones. Both wait for the next version of the file, with the lines of sight that the network's own tests left out within an epoch, which it does not name yet.

## 7. The receiver's side at one second: its carry has to follow the clock (2026-12-27)

**Found by reading, before the first run at 1 s.** A receiver with 1 s data runs its filter every 30 s and carries the position between by the change of the phase since the last update (card U1S). Both ends of that change take the network's clock from the newest record. With a 30 s product this is right. With the one product it cancels just what the fast
engine is there for: the clock's motion since the update. So a receiver would gain nothing from clocks sent every second. The session that owns the receiver read it again and agreed.

**The change** (`network.closed_loop.carry.clock_each_second`, default off, `realtime/CarryClock`): the anchor keeps the correction that its filter update used, and the anchor's end of the difference takes that one in place of the second's.

| rule | why |
|---|---|
| only within one network solve (`solve=` of both records), with the same discontinuity counter and the same broadcast ephemeris | across two solves the clocks move together with the biases, and the carry has cancelled those |
| a whole system or none; a satellite without a usable record of its own gets the median of the others' shifts | the carry has one receiver clock per system, which takes the clocks' common part. A satellite left out of it would put that part into the position |
| fewer than half of a system usable: the system is carried as by default | the median would stand on too little |
| the correction is replaced, not added | the record's rate already gives a change over the span |
| the wander term, where armed, counts from the record in use | the clock is known up to there |

Counted at the run's end: rows with their own motion, with the common part, as by default; the changes between them within a span; the largest motion.

**Checks**

1. Unit cases: a standing receiver stays where it is while each clock moves by its own amount and by a common one; the same record at both ends gives exactly zero; nothing across two solves; a common motion with three satellites that cannot follow does not move the position; the half rule; the sign against the filter's own clock model; the solve's epoch from the
   product to the record.
2. Key off, and key on with a 30 s product: the carry's file the same bytes.
3. Receivers at 1 s on the simulator's set whose satellite clocks move within 30 s (`one_product_1227/one_s_rx.py`), against the network's 30 s product. Its forecast is frozen before the runs.

**Check 2 passed, and a rehearsal at 1 s** (2026-12-28, `sim_sets/simnet60_field_1s`, whose clocks do not move within 30 s; receivers SZZ, S36, S54 from 00:05, the one product from 00:45:30 to 01:15; `D:/GnssProcessorSupport/runs_oneproduct/one_s/line/`):

- The one product: 1,770 epochs with 57 clocks each, solves 30 to 59 s old, 0 of 580,560 biases other than those of the solve named.
- Key on with the 30 s product: the carry's file the same bytes, three of three.
- Without the key the seconds between carry the update's difference on (11.37 and 11.37 mm, 12.59 and 12.61, 16.07 and 16.08): the clock of the second cancels, as read in the code. With it every row takes its satellite's own motion, 3.1 to 3.5 mm rms apart.
- **It shows no gain and cannot:** the clocks do not move, and the receivers held no integers until 01:13. The set with moving clocks is as short, so there the product's clocks are read against the simulator's own first.

**Built** (6b4bd0e): 159 unit cases with those of the one product. **Second reading** by the session that owns the receiver (`D:/GnssProcessorSupport/gates/userside_1221/carry_clock/READING.md`): agreed, key off. Three points before the gain is judged:

- **The stated error is too large with the key.** The row's variance holds the a priori clock's error between its 30 s records (7.4 mm for GPS, 1.9 for Galileo in the middle). A row with its own clock motion does not have that error, but that of the fast clocks, about 1.4 to 1.9 mm. To be measured first and then set. Until then GPS weighs too little.
- **A late product switches the key off without a word.** The update at the full 30 s then reads the solve before, and the whole span is carried as by default. `epoch_wait_s` has to cover the delay (said at the key). To be shown with `replay_latency_s` 3, with and without the wait.
- **Two instruments cannot show the gain:** the step at a change of anchor and the span trace both cross two solves. The positions of the seconds between, against the truth, can.

## 8. 2026-12-28: satellite clocks that move within 30 s: what a clock each second is worth

Simulated set `sim_sets/simnet60_field_1s_clk`: every satellite's clock moves by a form fitted to the day's real clocks (75 minutes, 1 s data). The one product from 00:45:30 to 01:15 on hand-overs 30 to 59 s old; the clocks of both products against the simulator's own, between the satellites of a system, as the change since the last full 30 s. Forecasts frozen before (`ONE_PRODUCT.md`, 6e
and 6f). Runs `D:/GnssProcessorSupport/runs_oneproduct/one_s/{clk,nodes}/`.

| rms over all seconds, mm | a priori file does not know the motion: network's 30 s product | one product | a priori file knows it at its 30 s records: network's 30 s product | one product |
|---|---|---|---|---|
| noisy GPS (15 and 13 satellites) | 14.8 | **1.7** | 5.8 | **1.6** |
| other GPS | 2.2 | 1.6 | 1.6 | 1.6 |
| Galileo | 2.9 | 1.8 | 1.6 | 1.8 |
| wrong held link-epochs of the network | 18 of 28,868 | | 0 of 37,261 | |

- **No group loses.** The fast clocks' own noise is 1.2 to 1.3 mm after a second and 1.8 to 2.0 before the next record.
- **The receiver needs `clock_each_second` for it** (section 7). In the last seconds before a record its carried position is 9 to 11 mm rms from the update in place of 19 to 22 in the first case; in the second 9 to 11 in place of 10 to 12, where its own phase noise is most of it. Without the key nothing changes.
- **Beside an a priori that does not know the motion the network's own solve falls behind.** It follows 16 % of the noisy clocks' step from one solve to the next (true step 23.7 mm rms), because `network.clock_anchor_q` ties each clock to its value before, 0.9 mm in 30 s. The one product follows all of it, since the fast solve has no such tie. Beside a 30 s clock file the tie does
  no harm. A live network needs its rate judged on the a priori it will have; `network.clock_anchor_q_classes` gives a rate by satellite and is not validated.
- **Limits:** one simulated half hour and one form of the clocks; the receivers had no fix but in the last minutes.
