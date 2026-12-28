# CFS: the held satellite clock follows the step that the network reads from its phases

**STATUS**

- **id:** CFS
- **topic:** network-vehicle
- **status:** open
- **summary:** A held satellite clock is tied to its value of the epoch before within 0.9 mm in 30 s. Beside a clock file that does not know the clocks' motion the tie holds restless clocks back, and wrong integers follow. The network reads each satellite's own step from its phases at every epoch. With the key the tie of each satellite takes its noise from those readings, and in a second form its value moves by them. Switched off by default.
- **knobs / posture:** `network.clock_anchor_follow` (`off`, `read`, `own`, `step`; default `off`); every other key as in the reference files.
- **code:** branch `net/clock-follows-step-2026-12-28`; `include/network/solve/ClockFollow.hpp`.
- **run dirs:** `D:/GnssProcessorSupport/gates/clock_follow_1228/`; the finding that asks for it: `D:/GnssProcessorSupport/gates/full_network_1227/CLOCK_RATE.md`.
- **source:** managing session, 2026-12-28 05:16, on reports 30 and 31 of session `buildtime`.

**Outcome.** Open: designed, its forecast below, nothing run.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why

Fourteen simulator runs of 75 minutes (page `CLOCK_RATE.md`, part 0), whose clock file does not know that 15 of 32 GPS clocks move by 24 mm rms in 30 s:

| tie | links held right | wrong | what a receiver applies, noisy GPS, rms |
|---|---:|---:|---:|
| today's, 0.9 mm in 30 s for all | 28,850 | 18 | 26.8 mm |
| 17 mm for all | 34,567 | 1,577 | 3.3 |
| by a list of satellites, quiet ones as today | 35,328 | 16 | 13.5 |
| the same, the reference clock's own motion counted | 36,444 | 0 | 3.0 |
| today's, beside a file that knows the clocks | 39,699 | 0 | 0.8 |

Three things follow. The quiet clocks have to keep today's tie. The restless ones need a tie of their own size, the reference clock included, whose motion stands against all others. And a list does not last: which clocks are restless changes from year to year. The network can read it.

## 2. What was tried before

Cards [BRD](../../record/refound/BRD_broadcast_referenced_level_2026-11-02.md), [BRD2](../../record/refound/BRD2_broadcast_remainder_hold_days_2026-11-03.md) and [BRD3](../../record/refound/BRD3_anchor_decoupling_clock_share_2026-11-06.md) added the same reading to a broadcast clock file (`network.apriori_clock_track`). It held on three
of four days. Two lessons are taken over: the common part of a constellation must not wander, because receivers then have to estimate their offset between the systems anew at every epoch; and what spoiled the fourth day was the anchor's own release of a clock, not the reading.

`network.clock_anchor_step_release` lets a clock go when its step is large. In the tables above its best form held 39,144 links right and none wrong, but it lets the clock go altogether, writes a mark for nearly every step (565 in 75 minutes) and needs a size in millimeters.

## 3. The rule

At every epoch, after all slip tests, for each constellation:

1. **Read.** The satellites' steps from the stations' phase differences (`satelliteStepEpoch`), without every arc that a slip test has flagged in this epoch and without stations that moved. Each reading comes with its standard error s and its degrees of freedom, from the stations' scatter.
2. **Center.** What a constellation's clocks have in common cannot be read. It is set so that the clocks known as quiet do not move: the weighted median of the readings, weights 1 / sqrt(own motion + s2).
3. **Own motion.** From a satellite's last 60 readings: the mean square of the readings less the mean of their s2. It counts only if the ratio of the two is beyond the F distribution at one accepted rate of error (0.1 %). No size in millimeters, no list. Otherwise the satellite counts as quiet and **nothing changes for it:** today's tie, no move.
4. **Answer** for a satellite with an own motion m2:

| form | the held value | the tie's noise |
|---|---|---|
| `own` | stays | m2 |
| `step` | moves by g times its reading, g = m2 / (m2 + s2) | what is left: g s2 |

5. **The reference clock** is pinned. In the form `step` its pinned value moves in the same way. In both forms what is left of its motion goes into all the others together (the term of `network.clock_pivot_frame_q`).
6. **Too few stations** (under five) or no standard error: today's tie for that satellite in that epoch. Counted, with the epochs moved, at the run's end.

**Two forms, because one question is open.** The reading is made of the phases of this epoch and the one before, and the solve uses the phases of this epoch once more. The form `step`, the one ordered, therefore counts them twice: its tie claims a reading's sigma that is not independent of the data it meets. `own` claims nothing of that kind; it only gives the clock the freedom it
has shown to need. If `step` holds more links but wrong ones among them, this is why.

`read` forms everything, writes the trace and changes nothing.

**An event at both edges** (standing invariant 7): a satellite that begins or ceases to count as restless is a row in the event trace, with its own motion and the reading's sigma. The value's move is told to the emitter (`record_step_m`), as every measured step is today, so no mark is written for it.

## 4. Order of proof, as ordered

1. The 75 minutes: the set with moving clocks; the same beside the file that knows them; the set with straight clocks.
2. Six hours on the cluster.
3. Days 146 and 153 of 2026 with a clock file made as ignorant as a broadcast one (`gates/one_product_1227/apriori_thin`).
4. The record with today's files: no harm.

**First, `read` alone** on three runs, to see whether the stated sigma of a reading is honest. That decides nothing but step 3 of the rule: if the stations' scatter understates the error, every satellite would seem restless.

## 5. 2026-12-28: built, and `read` alone (engine of a6ed714 joined with cards SVM and the chain trace's mend; `clock_follow_1228/read.py`)

107 unit cases passed. With the key off, and with `read`, the products are those of round 53's engine to the byte (75 minutes, simulator).

| 75 minutes from a cold start | readings | of restless clocks | a reading's error against the truth, and its stated sigma, rms |
|---|---:|---:|---|
| clocks move, the file does not know it | 8,404 | 2,926 | noisy GPS 2.50 and 2.29 mm; quiet GPS 1.98 and 2.36; Galileo 1.6 to 2.4 and 2.2 to 2.3 |
| clocks move, the file knows it | 8,404 | **0** | 1.3 to 1.5 and 2.2 to 2.3 |
| clocks do not move beside their file | 8,404 | **0** | the same |
| observed, day 146, a clock file made ignorant (straight lines between records two hours apart) | 9,212 | 3,029 | without a truth: it names G02 G05 G07 G12 G15 G16 G17 G19 G22 G27 G29 G31 and E19 E12 E14 E11 E09 E04, the list that the day's own clock file gives; today's tie holds 29,435 link-epochs there instead of 43,439, 1,848 of them with another integer |
| observed, day 146, today's clock file | 9,213 | 40 | without a truth: a reading is 0.45 to 1.3 times its stated sigma, 0.7 in the middle |

- **The stated sigma is honest,** on the safe side for quiet clocks. The rule needs no change.
- **It finds the restless clocks by itself:** the 15 GPS satellites of the list and E19, E12, E14, E11, with 17 to 43 mm and 3 to 15 mm. G10 and G14, 2.5 mm in the simulator's model, are at the edge.
- None of the 17,000 readings without a motion made a clock restless.

## 6. Forecast of the two forms, 75 minutes (frozen 05:56, before the runs)

| | today's | `own` | `step` | the file knows the clocks |
|---|---:|---:|---:|---:|
| links held right, clocks that move | 28,850 | 35.5 to 38.5 thousand | 37.5 to 40 thousand | 39,699 |
| wrong | 18 | 0 | **0** (if not, the phases are counted twice, section 3) | 0 |
| what a receiver applies, noisy GPS, rms | 26.8 mm | 2.5 to 4 | 1.5 to 3 | 0.8 |
| quiet GPS | 3.2 | 1.5 to 2.2 | 1.2 to 2 | 0.9 |
| clock marks | 0 | 0 | 0 | 0 |

- **Straight clocks, and the file that knows:** the same bytes as today in both forms, because no clock counts as restless.
- **The bars, from the order:** on the straight set not fewer links right than today, wrong 0; on the moving set wrong 0. For the way to six hours a form needs 36,444 right or more, what the list with the reference's walk holds.

### Read, 06:07

| | today's | `own` | `step` | forecast |
|---|---:|---:|---:|---|
| links held right | 28,850 | 35,598 | 35,332 | own met; **step missed** (37.5 to 40 thousand) |
| wrong | 18 | 0 | 0 | met |
| what a receiver applies, noisy GPS, rms | 26.8 mm | 3.1 | **2.4** | met |
| quiet GPS; Galileo | 3.2; 4.3 | 2.0; 2.3 | 1.9; 2.3 | met |
| clock marks | 0 | 0 | 0 | met |

**Straight clocks in both forms, and `step` beside the file that knows the clocks: today's product to the byte** (40,106 and 39,699 right, 0 wrong). The order's bar for the quiet clocks is met as far as it can be.

Neither reaches the 36,444 that I had set for going on to six hours. The values are as good as they were expected to be, the integers come later.

**Two likely causes, each tried by a setting** (frozen 06:07, before the runs):

1. **The reference clock is still G01,** a restless one. What is left of its motion, 2.2 mm, is a doubt that all other GPS clocks share anew at every epoch. With a quiet reference (`network.pivot_election` coverage falls on G26 and E36 here) I expect 36.5 to 38 thousand for both forms (`own.E`, `step.E`).
2. **The best earlier run also tied a clock again after one epoch instead of four** (`network.clock_anchor_recouple_epochs`), which brings the ties of all clocks in earlier after a cold start and has nothing to do with restless clocks. If so, `step.E.r1` holds 38 to 40 thousand, and today's setting beside the file that knows the clocks gains as well (`off.r1`: 40.5 to 42 thousand
   against 39,699).
