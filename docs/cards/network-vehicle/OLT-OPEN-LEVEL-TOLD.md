# OLT: receivers are told of an open satellite level

**STATUS**

- **id:** OLT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-30. After the level agreement (card SLA) has moved one satellite, its neighbours that still stand off keep their settled flags, and receivers that hold integers on them stand 17 to 30 mm off for two hours. With `network.ring_fix.open_level_unsettled` (default off) the network does not flag such a satellite settled, on the guard's word or its free links'. No level and no integer changes.
- **dates:** 2026-12-30
- **knobs / posture:** `network.ring_fix.open_level_unsettled`, default off; needs `network.ring_fix.level_agreement` and `network.ring_fix.settled_flags`. Read beside it: `network.ring_fix.unsettled_steps`, `network.ring_fix.settled_wait_emissions` (both armed), `processing.ssr_unsettled_phase_out` (a receiver's key, off).
- **code:** branch `net/open-level-flag-2026-12-30` from `main` 203d5cf: `network/ar/RingFixOpenLevel`, the settled set in `network/ar/RingFixDecide.cpp`; `tests/network/test_ring_fix_open_level.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_lf`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/week_1228/open_level/`.
- **source:** order `gates/week_1228/orders/open_level_flag.md`; measured by hand before the build in `gates/week_1228/reports/open-level_01.md`.

**Outcome.** Built on 2026-12-30, default off; the deciding runs are owed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The level agreement moves one satellite at a time. After the first move a constellation stands on two levels. The moved
satellite is right and, decided again, unsettled for a while; the neighbours still stand off and keep the flag that calls them
settled. In the second joint draw 17 GPS satellites stood together about 0.35 cycle off (S01 02:00). Four were moved at 04:11,
the other 13 slid back by themselves until about 06:20, all of them flagged settled. Six settled receiver readings stand 17 to
30 mm off there and at S31 07:00, for 2 to 8 mm without the level agreement.

## 2. Who reads the flag

The network's estimation and fixing: nobody. Its emitter steps the phase counters of an unflagged signal at every emission and
once more when the flag rises (`network.ring_fix.unsettled_steps`, armed). The built-in user and the receivers start the
ambiguity again at every step and do not offer it to the search (`network.require_signal_integer_for_ar`, armed), so the phase
of such a satellite carries no weight and its code stays. The receiver's key `processing.ssr_unsettled_phase_out` leaves the
phase out altogether. One side is built, the network's.

## 3. The word

`include/network/ar/RingFixOpenLevel.hpp` states it. A satellite is told open:

- while a guard stands for its family: when it is on the guard's open list, from the family's first move since the guard began;
- where no guard stands, within the rule's 90 minutes after a move of the family: when five or more free links have stood for
  two minutes on a common fraction over 0.15 cycle and scatter by less than that, until the common fraction is back within
  0.15 cycle or fewer than five links are left.

It is then taken out of the settled set before the wait on the raise, so the flag rises after the same ten emissions as for a
satellite that comes into the set. The settled rule's own set, every level, integer and tie, and all other flags stay.

**How the free links' bar was chosen.** All its numbers are those of the level agreement. A move needs a scatter under
0.10 cycle, three free links for each held one, three stated sigmas and a wide lane within 0.25 cycle. Read on the finished
tables of 31 planted networks of the simulator against the true levels (`score2.py` to `score4.py`), and at receiver S23 of
S31 07:00, on products edited as the engine would write them, counters stepped (3D error in mm over the reading's two hours; 8.1 without the
level agreement, 30.5 with it):

| begins | ends | told while off / while right, satellite-minutes outside a guard | S23, no receiver key / with it |
|---|---|---|---|
| the hand form: resultant 0.6, six of ten epochs | ten epochs without | 559 / 677 | 11.9 / 6.0 |
| a move's tests without the held links | ten epochs without | 355 / 243 | 20.6 / 14.6 |
| the same | the fraction is back | 444 / 516 | 19.8 / 13.7 |
| scatter within the stated sigma, three sigmas of the mean | the fraction is back | 487 / 705 | 18.9 / 12.2 |
| scatter under 0.15 cycle | ten epochs without | 536 / 599 | 11.6 / 8.8 |
| scatter under 0.15 cycle | the fraction is back | 583 / 844 | 5.9 / 5.8 |
| **the same, for two minutes** | **the fraction is back** | **561 / 717** | **6.4 / 5.9** |

These cases made the choice, so they prove nothing.

## 4. The edges

RINGFIX `level_open_on` (whose word, whether the flag stood) and `level_open_off` (raised, untied, left); counts and a run-end
line. The satellites told open and the free links' clocks are lines of the snapshot's chain memory section (`RAT`, `RAO`).
