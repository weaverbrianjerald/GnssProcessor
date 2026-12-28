# TWP: one product from the slow and the fast engine

**STATUS**

- **id:** TWP
- **topic:** perf
- **status:** open
- **summary:** Piece 4 of card TWE. The fast engine writes the product a receiver reads: every epoch whole, its own satellite clocks with the biases, flags and counters of the network solve they were computed with, named on the epoch line. A receiver needs no change. A late solve is bridged for 300 s, a skipped solve's marks are kept.
- **dates in the text:** 2026-12-27
- **knobs / posture:** `network.fast_engine.slow_product` (default empty: the fast engine writes no product); in no reference file.
- **code:** `network/emit/FastProduct` (the epoch, the marks, the seams), called from the fast engine's branch of `ApplicationNetworkEpoch.cpp`; `solve=` on the E line in `products/NetworkProductIO`.
- **run dirs:** `D:/GnssProcessorSupport/gates/one_product_1227/`, `D:/GnssProcessorSupport/runs_oneproduct/`.
- **source:** `D:/GnssProcessorSupport/gates/full_network_1227/ONE_PRODUCT.md` (the design, the frozen forecasts and the readings, with the answers of the sessions that own the fast engine and the receiver).

**Outcome.** Built and read once (2026-12-27), on the simulator and on day 146 at 30 s. Every bias, flag and counter of the one product is that of the solve named, each mark goes out once, and the clocks differ from the network's of the same epoch by 1.9 and 1.4 mm rms between satellites. A fixed receiver differs by 0.2 mm; three that were still converging by 7 to 10 mm in both directions. Still open: a stop and restart of the slow engine, 1 s data, and the receivers' first fix on many starts.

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
