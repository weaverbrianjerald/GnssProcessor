# CRE: satellite clocks held again after one quiet epoch instead of four

**STATUS**

- **id:** CRE
- **topic:** network-vehicle
- **status:** parked
- **summary:** A satellite clock that was let go is held again after four epochs in a row within the band. On two pairs of simulator runs of 75 minutes, waiting one epoch gave 2 to 3 % more held links and none wrong. The gain lies in the start, where all clocks begin loose. Two earlier cards speak against one epoch for every case.
- **knobs / posture:** `network.clock_anchor_recouple_epochs`, 4 in the reference files.
- **run dirs:** `D:/GnssProcessorSupport/gates/clock_follow_1228/runs/` (`knows_read`, `knows_off.r1`, `moving_step.E`, `moving_step.E.r1`).
- **source:** side finding of card [CFS](CFS-CLOCK-FOLLOWS-ITS-MEASURED-STEP.md); managing session, 2026-12-28: a card, no runs now.

**Outcome.** Parked. A side finding, not yet a result: 75 minutes, one simulated network, no forecast frozen for it. Not known: whether the gain lasts past the first hour, whether it holds on observed days, and what it does to a start right after a stop of the network.

> Results are appended TO THIS FILE, below the text.

---

## 1. What was seen

Simulator, 61 stations, 30 s, 75 minutes from a cold start, clocks that move (card CFS):

| | held right, 4 epochs | held right, 1 epoch | wrong |
|---|---:|---:|---:|
| the clock file knows the motion | 39,699 | 40,730 (+2.6 %) | 0, 0 |
| it does not; the clock follows its step, quiet reference clock | 36,930 | 37,692 (+2.1 %) | 0, 0 |

The error of what a receiver applies does not move (0.8 mm on restless GPS in the first pair, 2.4 in the second). In the first pair no clock was held again after having been let go, so the whole gain comes from the first time that clocks are held, after the cold start.

## 2. What is known against it

- **Card [EV7](../../record/refound/EV7_all_sat_clock_decouple_2026-09-21.md), section 5:** in the event where all satellite clocks were let go at once, one epoch did not end the episode (26 epochs with it and with four). Four was kept.
- **Card [ZSS](ZSS-ZENITH-DELAY-START-SIGMA.md), form (e):** after a stop of the network one epoch keeps the stated errors honest (no station below 0.95 of the honest variance, against 22 with today's setting). At a change of the clock pivot during a start it does not (20 stations below, lowest 0.35).
- **Card [ZSS2](ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md):** "Not an arming of its own."
- **The key speaks for every clock that was let go,** also for a single one released by the step test, where four quiet epochs are the check that it is quiet again (standing invariant 7).

## 3. What a run would have to show

The start alone is the case with a gain, so a form for the first holding after a cold start is the one to try; the wait after a release would stay at four. Before any run the forecast is frozen here. Bars: 0 wrong on the simulator with its real start, held links of hours 2 to 6 not lower, on observed days no integer that contradicts its connected group, and the receivers that start in the network's first two hours no worse.

## 2026-12-28: after a stop of the network one epoch does not help (newuser-fixes, `D:/GnssProcessorSupport/gates/one_product_bars_1228/CAUSES.md`)

After a stop of over 120 s every satellite clock is let go (`network.clock_anchor_max_gap_s`), and the first three solves are off in what a receiver applies. Simulator, clocks that follow their file, stop of 150 s, mm off the run without a stop:

| | solve 1 | 2 | 3 | 4 |
|---|---:|---:|---:|---:|
| four epochs, today | 18.8 | 18.6 | 14.8 | 3.3 |
| **one epoch** | 18.9 | 15.1 | 11.2 | 3.6 |
| the ties kept through the stop (`network.clock_anchor_max_gap_s` 900) | 0.3 | 0.4 | 0.4 | 1.5 |

The error enters with the first solve on free clocks and leaves with the fourth, held again or not. One more reason for the form of section 3: the first holding after a cold start alone.

**For card CFS:** keeping today's tie through a stop would hold back a clock that moves beside its file. A tie of the clock's own motion over the length of the stop would fit, and `network.clock_anchor_follow` knows that motion. Proposed to the managing session, not decided and not built.

## 2026-12-28, 12:10: the error after a stop is explained, and it is not the clocks

The three wrong solves of the section above come from a warm-up of the signal check at every start from a saved state, not from the clocks that were let go (card [SVM](../harness/SVM-SLIP-MEMORY-IN-THE-SAVED-STATE.md), last section). With it off the first solve after 510 s is 1.9 mm off, with clocks let go and held again after four epochs as today. The table above therefore says nothing for or against this card. For card CFS: a tie through a stop is needed only where a clock moves beside its file.
