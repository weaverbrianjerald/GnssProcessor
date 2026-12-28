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

**Outcome.** Read on 2026-12-28. Noisy GPS clocks between satellites, sent every 1, 5 and 30 s without delay, are off by 1.8, 3.0 and 5.9 mm beside a clock file that knows its records and by 2.3, 3.9 and 14.7 mm beside one that knows nothing of the motion. A message 2 s late costs as much as the step from 1 s to 5 s. The rate of 5 s is enough at 5 mm up to 2 s of delay with the first file and only without delay with the second. The forecast missed one cell of 144: each new solve of a network that lags moves the fast clocks. Beside the second file the fast clocks keep a slow error of 9.1 mm with today's tie of the network's clocks and 2.0 mm where a held clock follows its measured step (card CFS). Open: real clocks beyond 5 s, the delay of a live chain.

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

## 5. Read, 2026-12-28 04:14

All six runs ended with exit 0. Tables: `fast/clk/RESULT.txt`, each cell against the forecast in `JUDGED.txt` (`judge.py`).

| noisy GPS, rms mm, by the interval of the messages | 1 s | 2 s | 5 s | 10 s | 15 s | 30 s |
|---|---|---|---|---|---|---|
| knows, no delay | 1.8 | 2.1 | 3.0 | 4.3 | 5.4 | 5.9 |
| knows, 2 s late | 2.9 | 3.2 | 4.0 | 5.2 | 6.1 | 5.9 |
| knows, 5 s late | 4.5 | 4.7 | 5.4 | 6.3 | 7.0 | 5.9 |
| blind, no delay | **2.3** | 2.6 | 3.9 | 6.2 | 8.7 | 14.7 |
| blind, 2 s late | 3.6 | 4.1 | 5.5 | 7.8 | 10.2 | 16.0 |
| blind, 5 s late | 6.3 | 6.7 | 8.0 | 10.2 | 12.4 | 17.9 |

**The bar was missed.** 143 of 144 cells are inside. The cell printed bold is 24 % above its forecast (2.25 against 1.81 mm), with 20 % allowed.

| the other lines of the forecast | forecast | knows | blind |
|---|---|---|---|
| 5 s run against every fifth second of the 1 s run, rms | 0.1 mm | 0.01 | 0.05 |
| the same, largest | 0.3 mm | 0.29 | **1.09: missed** |
| fast clocks against the network's at its epochs | 3.3 (2.5 to 4.5); 15 (8 to 25) mm | 3.18 | 14.96 |
| breaks cut at 1 s / 5 s | at most 5 / 10 | 0 / 2 | 4 / 2 |
| held integers of the network's run, right / wrong | none wrong; some wrong | 39,699 / 0 | 28,850 / 18 |

**The agreement is partly built in.** The set has the same noise values as the one the noise of the forecast was read on. Independent are the motion of the clocks and the way it passes through the solve.

**Why the cell was missed** (`clk/UPTAKE.txt`). The clocks step when the fast process takes up a new solve: 3.8 mm rms beside the file that knows, 5.3 mm beside the blind one, against 1.2 mm between two seconds on the same solve. The product's phase biases change at the same moment. Clock and biases together step by 1.1 mm in the first case, so a receiver sees nothing of it. In the second 3.3 mm remain: the network lags behind its clocks, and each solve brings a part of what the one before had missed.

## 6. Added after the forecast: the clock together with the phase biases sent with it

A receiver's phase uses the clock less the ionosphere-free sum of the satellite's two phase biases. Read this way (`clk/PHASE_TERM.txt`), each satellite's constant taken off before the median of the epoch, satellites whose bias counter moved left out (blind: 12 of the 15 noisy ones stay, G05 is among those left out):

| noisy GPS, no delay, rms mm | 1 s | 5 s | 10 s | 30 s | the network's own 30 s product |
|---|---|---|---|---|---|
| knows, the slow level taken off | 0.9 | 2.5 | 4.0 | 5.6 | 5.5 |
| knows, only the ten minutes' mean taken off | 1.7 | 2.9 | 4.2 | 5.7 | 5.5 |
| blind, the slow level taken off | 1.3 | 3.1 | 5.4 | 13.2 | 25.1 |
| blind, only the ten minutes' mean taken off | 7.5 | 7.6 | 8.4 | 13.7 | 25.4 |

- **The noise of the every-second clock, as a receiver meets it, is about 1 mm,** half of what the clock alone shows.
- **In the blind case no rate heals the slow part.** 7.5 mm stay at 1 s, against 1.7 beside the file that knows. They come through the values held from a network that lags, whose own product is off by 25 mm.

## 7. What it means

- **5 s stays a sound working rate** beside a clock file that knows its records, with messages up to 2 s old. Going to 1 s gains 1.2 mm on the noisy GPS satellites there and 0.3 mm or less on the others.
- **Delay and rate belong together.** One message a second that arrives 2 s late (3.6 mm) is no better than one every 5 s without delay (3.9 mm). Beyond about 3.5 s of delay no rate keeps the noisy satellites under 5 mm in the blind case. No measurement of the delay of a whole live chain, from the stations to the receiver, is known to this card.
- **An average hides single satellites.** At 5 s and 2 s late, 3 of 15 noisy satellites are over 5 mm beside the file that knows and 7 of 15 in the blind case; the worst is G05 with 5.9 and 9.2 mm.
- **For a live network the tie of the satellite clocks comes first** (`network.clock_anchor_q`; page `gates/full_network_1227/CLOCK_RATE.md`, session `buildtime`). Its guard does not see the lag: in the last 45 minutes of that session's blind run the noisy clocks moved by 24 mm in 30 s, the guard read 5 to 6 mm against a sigma of 20, and it never tripped in the 75 minutes (`clk/GUARD.txt`).

**A by-product.** One healthy arc was cut at 1 s by the jump test with a test value of 2.9 million (S14000SIM E10). The same signature stands in the record of round 53 at 30 s, once on the simulator, where no slip exists. Handed to the session that owns the test (`clk/JUMP_SCALE.md`).

**Limits.** As in section 4: ten minutes of one simulated hour; the motion is a form, sound up to about 5 s and too smooth beyond; the receivers' positions were not read here. The blind file is a worst case for this motion alone, since nothing of it is in the file; the errors and jumps of real broadcast clocks are not in this set.

## 8. The fast process beside a network whose tie is set for the blind file: forecast (frozen 2026-12-28 05:12, before the runs)

The session `buildtime` ran fourteen settings of the network's tie for 75 minutes each on the set of section 2 with the blind file (`gates/full_network_1227/CLOCK_RATE.md`). Two of the settings that passed on are repeated here with hand-over files and read with the fast process:

- **C2P:** a higher rate for the 15 noisy GPS satellites and four Galileo ones by a list (`network.clock_anchor_q_classes`), the walk of the reference clock counted at the others (`network.clock_pivot_frame_q`).
- **S10E:** a clock is let go at a measured step of over 10 mm and held again after one epoch (`network.clock_anchor_step_release`, `clock_anchor_recouple_epochs` 1), the reference elected by coverage (`network.pivot_election`).

**The reading** is the one of section 6 with two changes (`fast/tie.py`). Whole cycles that a bias jumps by at a moved counter are taken out, so that no noisy satellite is left out. In the quiet groups a satellite whose biases move by fractions of a cycle at a moved counter is left out and named. On the two runs of section 5 it gives for the network's own product at its epochs 0.81 and 26.7 mm, where the other session's own script gave 0.8 and 26.8.

**How the forecast is made.** The slow error of the fast clocks grows with the network's: 1.7 mm where that is 0.8 and 9.1 where it is 26.7, so by 0.34 of it, added as squares. The other session read 3.0 mm for C2P and 2.4 for S10E. The clocks' own motion is added as before.

| noisy GPS, no delay, rms mm, the ten minutes' mean off | knows (read) | blind, today's tie (read) | C2P | S10E |
|---|---|---|---|---|
| fast, every 1 s | 1.7 | 9.1 | 1.9 (1.6 to 2.8) | 1.9 (1.6 to 2.8) |
| fast, every 5 s | 2.9 | 9.3 | 3.6 (3.2 to 4.2) | 3.6 (3.2 to 4.2) |
| fast, every 30 s | 5.7 | 15.5 | 14.5 (13.5 to 15.5) | 14.5 (13.5 to 15.5) |
| change of the error at a new solve | 0.9 | 3.5 | 1.2 (0.9 to 2.0) | 1.2 (0.9 to 2.0) |
| other GPS, every 1 s | 1.6 | 2.5 | 1.7 (1.5 to 2.5) | 1.7 (1.5 to 2.5) |
| Galileo, every 1 s | 1.5 | 2.3 | 1.9 (1.5 to 2.5) | 1.9 (1.5 to 2.5) |
| held link-epochs of the network, right / wrong | 39,699 / 0 | 28,850 / 18 | 36,444 / 0 within 1 % | 39,144 / 0 within 1 % |

- **A wrong held integer stops a setting.** So does a value of 5 mm or more at one message a second: then the tie does not heal the slow error.
- **What no tie can do:** at 5 s and 2 s late the motion alone is 4.8 mm, so that cell stays near 5.2 mm.

## 9. Read, 2026-12-28 06:16: the right tie takes the slow error out of the fast clocks

Four runs, exit 0 each, engine fast8. Tables: `fast/tie/RESULT.txt`, `ONE_BY_ONE.txt`, `MARKS.txt`.

| noisy GPS, no delay, rms mm, the ten minutes' mean off | knows | blind, today's tie | C2P | S10E | forecast for both |
|---|---|---|---|---|---|
| fast, every 1 s | 1.7 | 9.1 | **2.9** | 2.0 | 1.9 (1.6 to 2.8) |
| fast, every 5 s | 2.9 | 9.3 | 4.1 | 3.5 | 3.6 (3.2 to 4.2) |
| fast, every 30 s | 5.7 | 15.5 | 14.4 | 14.2 | 14.5 (13.5 to 15.5) |
| change of the error at a new solve | 0.9 | 3.5 | 1.2 | 1.0 | 1.2 (0.9 to 2.0) |
| other GPS, every 1 s | 1.6 | 2.5 | 1.5 | 1.6 | 1.7 (1.5 to 2.5) |
| Galileo, every 1 s | 1.5 | 2.3 | 2.2 | 2.2 | 1.9 (1.5 to 2.5) |
| the network's own product at its epochs | 0.8 | 26.7 | 3.0 | 2.4 | |
| held link-epochs, right / wrong | 39,699 / 0 | 28,850 / 18 | 36,444 / 0 | 39,144 / 0 | the same counts, within 1 % |

- **S10E meets every line. C2P misses one,** printed bold: 2.90 where 2.8 was the limit. One satellite does it, G15, with 8.2 mm; without G15 the group reads 2.06. Neither setting reaches the stop of 5 mm, and none holds a wrong integer.
- **At 5 s and 2 s late** both stay just over 5 mm (5.1 and 5.6), as forecast: this is the motion of the clocks.

**A fault of the reader, found on C2P.** The first reading gave 8.8 mm for C2P. The biases of G15 stepped by 0.62 and 0.70 of a cycle at 263190, the clock with them, and the script took these for whole cycles, which made a jump of 107 mm. Only steps within a tenth of a whole cycle are taken out now, as section 8 says. The values of the other three runs move by at most 0.05 mm. The sign that something was wrong was the network's own product, 7.4 mm where the other session had read 3.0.

**The price: moved bias counters.** A receiver takes a moved counter of a phase bias as a break and starts that ambiguity anew or tests it.

| share of satellite, signal and epoch with a moved counter, last ten minutes | knows | blind, today's tie | C2P | S10E |
|---|---|---|---|---|
| noisy GPS | 0 % | 8 % | 20 % | 33 % |
| other GPS | 0 % | 6 % | 1 % | 0 % |

C2P writes no clock mark, but its biases still step and are declared. The receiver of the reference files keeps an integer at a mark whose products did not step (`network.closed_loop.mark_keep_unstepped`); how many it keeps on this stream, and what the rest costs, has not been run.

**Limits.** Ten minutes of one simulated hour. The list of C2P comes from the model that made the clocks, which no live network has.

## 10. The fast process beside a network whose held clocks follow their measured step: forecast (frozen 2026-12-28 06:45, before the runs)

Session `buildtime` has built a form without a list (card CFS, branch `net/clock-follows-step-2026-12-28`): `network.clock_anchor_follow` `step` moves a restless satellite's held value by the step that the network reads from its phases, and tells the emitter. In its own run it held 35,332 link-epochs right and none wrong, a receiver would see 2.4 mm on the noisy GPS satellites, and 1 % of their bias counters moved. It takes the place of C2P and S10E, which are dropped.

**Runs:** engine `gnss_processor_r55try1228.exe` (sha256 0db6bc00a2c8866f: round 54's tip 9c2e988 with three branches of that session). STEP: the network with the key, then the fast process at 1 s without it, since it has no such tie. OFF: the network without the key on the same engine. Both without a state snapshot, which the key does not allow. The set, the blind file and the reading are those of section 8.

| noisy GPS, no delay, rms mm, the ten minutes' mean off | S10E (read) | STEP |
|---|---|---|
| fast, every 1 s | 2.0 | 2.0 (1.6 to 2.6) |
| fast, every 5 s | 3.5 | 3.5 (3.1 to 4.0) |
| fast, every 5 s, 2 s late | 5.1 | 5.1 (4.6 to 5.6) |
| fast, every 30 s | 14.2 | 14.2 (13.5 to 15.5) |
| change of the error at a new solve | 1.0 | 1.0 (0.9 to 1.5) |
| other GPS, every 1 s | 1.6 | 1.6 (1.4 to 2.0) |
| Galileo, every 1 s | 2.2 | 2.0 (1.5 to 2.5) |
| moved bias counters, noisy GPS | 33 % | 1 % (0 to 3 %) |
| held link-epochs, right / wrong | 39,144 / 0 | 35,332 / 0, right within 1 % |

- **OFF:** the products of section 5's blind run to the byte. If not, the fast process runs beside OFF as well.
- **What stops it:** a wrong held integer, or 5 mm or more at one message a second.

## 11. Read, 2026-12-28 06:55: beside clocks that follow their measured step the fast clocks are right, without marks

Exit 0 each. Tables: `fast/tie/STEP.txt`, `MARKS_step.txt`, `ONE_BY_ONE_step.txt`. **Every line of the forecast is met.**

| noisy GPS, no delay, rms mm, the ten minutes' mean off | knows | blind, today's tie | STEP | forecast |
|---|---|---|---|---|
| fast, every 1 s | 1.7 | 9.1 | 2.0 | 2.0 (1.6 to 2.6) |
| fast, every 5 s | 2.9 | 9.3 | 3.5 | 3.5 (3.1 to 4.0) |
| fast, every 5 s, 2 s late | 3.9 | 9.7 | 5.1 | 5.1 (4.6 to 5.6) |
| fast, every 30 s | 5.7 | 15.5 | 14.2 | 14.2 (13.5 to 15.5) |
| change of the error at a new solve | 0.9 | 3.5 | 1.0 | 1.0 (0.9 to 1.5) |
| other GPS, every 1 s | 1.6 | 2.5 | 1.6 | 1.6 (1.4 to 2.0) |
| Galileo, every 1 s | 1.5 | 2.3 | 1.8 | 2.0 (1.5 to 2.5) |
| moved bias counters, noisy GPS | 0 % | 8 % | 1 % | 1 % (0 to 3 %) |
| held link-epochs, right / wrong | 39,699 / 0 | 28,850 / 18 | 35,332 / 0 | 35,332 / 0 |

- **The control without the key** gives the products, the solution trace, the ring fix's trace and all 150 hand-over files of section 5's blind run to the byte. So the columns can be compared, although their engines differ.
- **What is left at one message a second** is 0.3 mm more than beside a file that knows the clocks. The worst satellite is G05 with 3.7 mm.
- **5 s stays enough for fresh messages,** and just misses 5 mm at 2 s of delay. That is the clocks' own motion, which no tie takes away.
- **Not healed:** G24, a quiet satellite, has a moved bias counter at each of the 20 epochs, as with today's tie. With S10E, whose reference clock is a quiet one, and beside the file that knows it has none.
- **While the network converges** the counters move more: over the last thirty minutes 18 % at the noisy satellites, 30 % with today's tie, 12 % beside the file that knows.

**Limits.** As in section 9, but for the list, which this form does not need.

**Added 2026-12-28 07:15, on G24:** the reference clock is the cause. In a run of session `buildtime` with the same form and the reference elected by coverage (`network.pivot_election`, G26 in place of the restless G01; 75 minutes, the network alone) no counter of a quiet GPS satellite moves in the last ten minutes. By that session's six hours the elected reference brings nothing for the held links, so it is not proposed for this alone (card CFS). These are that session's figures.

