# RTO: the orbit a real-time network flies

**STATUS**

- **id:** RTO
- **topic:** network-vehicle
- **status:** open
- **summary:** Registered 2026-12-27 from pages of 2026-12-21 to 12-27. On GFZ's predicted orbit, 6 to 12 h old, the global network loses 13 points of its held integers on GPS and 19 on Galileo, and its receivers settle at 3.3 cm in place of 1.45. Files six hours fresher bring back 6.6 and 2.2 points. A correction of the prediction from the network's own residuals brings back half on GPS and less than a third on Galileo (desk, not flown). Two recorded real-time streams stand at 0.45 to 1.0 cm between the stations against 1.13 and 1.57 for the prediction. The choice is the author's.
- **dates in the text:** 2026-12-21 to 2026-12-27
- **knobs / posture:** none. The orbit is a product file that `PathResolver` finds; no key is new.
- **code:** none in the engine. Desk scripts `orb1_*.py`, `orb2_*.py`, `orb3_*.py`, `orbit_fit*.py`, `stream_*.py`, `loss_rule.py` in `gates/orbit_design_1221`.
- **run dirs:** `D:/GnssProcessorSupport/runs_orb1`, `runs_orb2`, `runs_orb3`; recordings `D:/GnssProcessorSupport/runs/rt_agu_2026-11-10` and `rt_cov_2026-11-02`.
- **source:** pages `ORBIT_DESIGN.md`, `PREDICTED_COST.md`, `PREDICTED_COST_NEXT.md`, `PART2_STOP.md`, `ORBIT_CHOICES.md` in `gates/orbit_design_1221`; reports `orbit-design_01.md` to `_14.md`.

**Outcome.** Open: two questions stand with the author (`ORBIT_CHOICES.md`), a day of recorded streams for the global network, and a trial of the chain in Oregon on the two recorded hours. Recommended: the streamed orbit, with the prediction behind it, and no more work on a correction of our own. The rows of section 1 stand on different days and compare in size only.

## 1. What decides it

How far the 54 stations of the global network disagree about a satellite's place, along their lines of sight, less the mean over the stations that see it. The held share lost follows it: the decision's fraction gets a second variance, against a bar of 0.2 cycle (`loss_rule.py`, fitted to the first row).

| Orbit | GPS, cm | Galileo, cm | Held share lost, points | Measured on |
|---|---|---|---|---|
| GFZ's prediction, 6 to 12 h old | 1.13 | 1.57 | 13.3 and 18.9, measured | 2026 days 143 to 147, hours 2 to 6 from 00:00 |
| the same, 9 to 15 h old | 1.30 | 1.69 | 18.3 and 18.2, measured | the same days, hours 2 to 6 from 03:00 |
| the same, 3 to 9 h old | 1.01 | 1.42 | 11.7 and 16.1, measured | the same |
| our own correction, first form | 0.93 | 1.38 | 9 and 15, by the rule | as the first row, not flown |
| our own correction, improved form | 0.78 | 1.28 | 6 and 13, by the rule | the same |
| CAS stream | 0.45 | 0.55 | 2 and 2, by the rule | 2026-11-10, 22:52 to 00:53 |
| CNES stream | 1.01 | 0.88 | 11 and 6, by the rule | 2026-11-10, 20:51 to 22:52 |
| IGS combination | 0.54, 0.57 | 0.45, 0.41 | 3 and 1, by the rule | 2026-11-03, twice five minutes |

The reference is CODE's final orbit in May and its rapid orbit in November. The streams' figures were counted by two sessions with their own programs, the rest once.

## 2. The price of a prediction (2026-12-22, `runs_orb1`)

Ten networks and 340 receivers, the final orbit against the predicted one, nothing else changed. Of 160 receiver starts 87 never get a lasting hold (2 on the final orbit), 114 are worse by over 1 cm. Of the held integers 0.6 % differ. European stations lose 7 points in the median, stations that stand alone about 30.

## 3. A correction of our own (2026-12-22, `runs_orb2`)

Six numbers a satellite from the past four hours of the network's residuals, renewed every ten minutes. Two bars, both missed, nothing flown:

- **The network's own word:** the correction had to predict the held links of the next half hour a fifth better than none. It reached 16 %. The bar was set badly: the true orbit itself reaches 9 % on GPS and nothing on Galileo.
- **Half of the loss back:** the improved form (the tree's links counted, two wet-delay gradients a station, the noise stated larger) had to leave at most 0.81 and 1.09 cm. It left 0.78 and 1.28.

**Why it is weak, and will stay so for any correction built on held links:** once the clocks are out, the orbit error on a link is 4 to 5 mm. Beside it stand other errors of 5 mm. A constant a link over its pass takes 31 % of their power on GPS and 57 % on Galileo, two gradients of the wet delay a station 11 and 36 %. Alone, with no orbit error at all, they make a false correction of 0.54 and 0.78 cm. Windows of 2, 4 and 6 hours leave the same (one day, GPS). The desk test before the runs had drawn this noise with a memory of 171 s and so could not show it.

## 4. The streams

- CAS changes by 0.2 mm between the stations from one 30 s epoch to the next, CNES by 0.7 and 0.5 mm. Neither steps when the broadcast record changes.
- **A stopped stream ages:** the last GPS message of CAS stands at 0.52 cm after a minute, 1.12 after five, 2.69 after fifteen. Galileo stays under 0.6 cm for five minutes.
- G12 was taken out of service on 2026-11-10. CAS sent it to 00:00 while its broadcast said unhealthy; CODE has no orbit for it from 23:35 to 23:55. It is left out of the CAS row.
- Five of the seven streams of 2026-11-03 stand at 0.37 to 0.62 cm (CAS, IGS, BKG, CHC, SHA), CNES at 0.77 and 0.72, GFZ at 1.75 and 1.02.

## 5. If the correction comes back

A file node every 30 s (card LAP), the satellite clock shifted by the difference of the old and the new orbit where they overlap (card PCE), and clock records that name the orbit they belong to.
