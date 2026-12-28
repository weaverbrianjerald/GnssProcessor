# TWE2: what a clock rate above 30 s gains, on simulated clocks that move within 30 s

**STATUS**

- **id:** TWE2
- **topic:** perf
- **status:** open
- **summary:** Continuation of card TWE. The fast process sends satellite clocks between the network's 30 s epochs. How much a rate of 1, 5 or 10 s gains, and how much a late message costs, is read against the simulator's own clocks, for a clock file that knows the clocks at its records and for one that does not.
- **dates in the text:** 2026-12-28
- **knobs / posture:** none of its own; the fast process of card TWE (`network.fast_engine.*`), in no reference file.
- **code:** none; the reader is `fast/moving.py` in the gate folder.
- **run dirs:** `D:/GnssProcessorSupport/gates/full_network_1227/fast/clk/`, runs `D:/GnssProcessorSupport/runs_fast/evleg_1s_clk_*`.
- **source:** the managing session's ruling of 2026-12-27 on the working rate (5 s for the first form, the rate a setting, the 1 s run goes ahead); the set of card SFB, sections 11 and 12 (branch `sim/satellite-clock-forms-2026-12-27`).

**Outcome.** Pre-registered on 2026-12-28; no run read yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The question

The set of card TWE has satellite clocks that take a straight line between the 30 s records, so a clock sent every second could gain nothing on it. The set `simnet60_field_1s_clk` has the same stations, noise and integers, and clocks that move within 30 s, each with a form fitted to real 30 s clocks.

The session on the build time has read one end of the question (`gates/full_network_1227/ONE_PRODUCT.md`, sections 6e and 6f): held for 30 s against sent every second, 14.8 against 1.7 mm on the noisy GPS satellites where the clock file knows nothing of the motion, 5.8 against 1.6 mm where it knows the clocks at its records. Not read are the working rate of 5 s, the other rates, and the age of a message on arrival.

## 2. The runs

Engine `gnss_processor_fast8.exe` (790a6f3, sha256 d862d1aaf2f45d28), 60 stations, GPS and Galileo, the configuration of card TWE's 1 s runs.

| | data | length |
|---|---|---|
| the network's own run, cold, with a hand-over at each solve | the 30 s twin | 75 minutes |
| the fast process at 1 s, wide-lane test silent (`mw_wait_s` 100000) | the set | 13.5 minutes from 01:02:00, the last ten read |
| the fast process at 5 s, wide-lane test as by default | the 5 s twin | the same |

Each of the three twice: **knows**, on the set's own product folder, whose clock file holds the clocks at its 30 s records, as a final file does; **blind**, on the day's own file, which knows nothing of the motion. A live network on broadcast clocks lies nearer to blind; blind is the worst case.

## 3. The reading

- **The clock a receiver uses** at second t is the a priori's value at t plus the correction of the newest message, sent every S seconds and L seconds old on arrival. The fast process solves each epoch by itself, so every rate is read from the 1 s run by leaving epochs out; the 5 s run proves that this is allowed.
- **Between the satellites of one system,** the median of the epoch taken off, against `truth_satclock.csv`.
- **The slow level of a satellite is taken off,** as the mean over a minute of the every-second clock's error, the same for every S and L. It moves by 7 to 9 mm in ten minutes while the network converges, also on the set with straight clocks. The product's biases carry the opposite, so a receiver does not see it.
- **Groups:** a GPS satellite whose own motion within 30 s is above 4 mm rms counts as noisy (15 of 32).

## 4. The forecast (frozen before the runs)

Not guessed but computed (`moving.py forecast`): the clock's own motion comes from the truth, the noise of the fast clocks from the run on the set with straight clocks (1.8 mm), added as squares. Whole table: `fast/clk/FORECAST.txt`. Rms in mm:

| noisy GPS, by the interval of the messages | 1 s | 2 s | 5 s | 10 s | 15 s | 30 s |
|---|---|---|---|---|---|---|
| knows, no delay | 1.8 | 2.1 | 3.0 | 4.3 | 5.4 | 5.9 |
| knows, 2 s late | 2.9 | 3.2 | 4.0 | 5.1 | 6.1 | 5.9 |
| knows, 5 s late | 4.4 | 4.7 | 5.3 | 6.2 | 7.0 | 5.9 |
| blind, no delay | 1.8 | 2.2 | 3.5 | 6.0 | 8.5 | 14.5 |
| blind, 2 s late | 3.3 | 3.8 | 5.2 | 7.6 | 10.0 | 15.8 |
| blind, 5 s late | 6.0 | 6.4 | 7.7 | 10.0 | 12.1 | 17.6 |

| 5 s against 1 s, no delay | 1 s | 5 s | 30 s |
|---|---|---|---|
| other GPS, knows / blind | 1.8 / 1.8 | 1.8 / 1.8 | 2.0 / 2.3 |
| Galileo, knows / blind | 1.9 / 1.9 | 2.1 / 2.1 | 2.5 / 3.2 |

- **Met** when each cell of the noisy GPS satellites is within 20 % and each cell of the other two groups within 0.5 mm.
- **The columns 1 s and 30 s without delay were known** from the other session's reading, which used another quantity. The rest is new.
- **The 5 s run against every fifth second of the 1 s run:** 0.1 mm rms, at most 0.3 (0.07 mm on the set with straight clocks).
- **The fast clocks against the network's at its own epochs:** knows 3.3 mm (2.5 to 4.5); blind far more, about 15 (8 to 25), since the network itself follows only a sixth of these motions.
- **Breaks cut in the last ten minutes:** at 1 s at most 5 arcs, at 5 s at most 10.
- **Held integers of the network's own run:** knows none wrong; blind some wrong (18 in the run of the simulator's session).

**What decides, fixed here:** a rate is enough where the noisy GPS satellites stay at or under 5 mm, the bar of card TWE. By the forecast 5 s is enough up to 2 s of delay where the clock file knows its records, and only without delay where it does not. At 5 s of delay no rate is enough in the blind case.

**Limits known before.** The motion within 30 s is a form. Against six hours of one real receiver it is about right at 3 to 5 s and 1.3 to 1.5 times too smooth from 10 s on; single satellites reach 2.6 times. So the columns up to 5 s stand on firmer ground than those from 10 s on, which are likely too low for real clocks. Ten minutes of one simulated hour, an hour after a cold start.
