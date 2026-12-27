# ZSS3: the clock reference, continued: the completion's targets at a change, a steadier step test, the pair in young networks

**STATUS**

- **id:** ZSS3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [ZSS2](ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md) from 2026-12-27 (its file is at the size limit). Three things: at a change of one constellation's clock reference the held directions of the others lost their targets (net_core-6), mended without a key; a steadier error for the test of a clock step, built, run and left off; the clock pair in a third young network.
- **dates:** 2026-12-27.
- **code:** `networkSbcContinuityTargets` (`src/core/network/solve/SbasisCompletion.cpp`), unit case `tests/network/test_sbasis_targets.cpp`, branch `fix/completion-targets-2026-12-27`. The step test: branch `net/clock-step-moderated-2026-12-27` (e618e4d), not merged.
- **run dirs:** `D:/GnssProcessorSupport/runs_uszs` (`_rap_NC6_*`, `_rap_MOD_*`, `_rap_YN_*`), engines `gnss_processor_clockmod1227b_eq.exe` (782dd2293471d0ed) and `gnss_processor_m1227r51.exe` (b50ee597a135b7da).
- **source:** `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS_2.md` (net_core-6); card ZSS2, section "Next for the test of a step". Forecasts, frozen before the runs: `D:/GnssProcessorSupport/gates/userside_1221/pivot_event/` (`FORECAST_nc6.md`, `FORECAST_mod.md`, `FORECAST_young.md`).

**Outcome.** Open. The completion's targets are mended: a change of the GPS reference no longer sets Galileo's and the biases' targets to zero. No run at hand has a completion at such a change, so the mend stands on its unit case and on runs that do not move. The steadier step test follows real steps that the present one leaves, and no receiver gains; it stays off its branch. The clock pair ends the wrong integers of a third young network (24 to 0).

> Results are appended TO THIS FILE, below the text.

---

## 1. The completion's targets at a change of one reference (net_core-6)

**The fault.** `network.sbasis_complete` holds a direction that the epoch cannot determine at its last value. At a change of any constellation's clock reference every target became zero, those of the biases and of the other constellations too, although nothing they refer to had changed. A held direction then steps by its share of the level.

**The mend.** Zero only for the clocks of the constellation whose reference changed. Unit case for the clocks of both constellations and the biases; the value a new reference is pinned at is not in it.

**What is left** (the second reader, cards-census): the changed constellation's own clocks still get 0. Their right target is the carried clock less the new
reference's, and both stand in one frame there, because the completion runs before the carried clocks are moved.

**Runs.** The engine with the mend against round 51's, simulator with two systems, 90 minutes each, started 20, 8, 12 and 6 minutes before a change of the reference (Galileo at 03:20:30, GPS at 04:42:30):

| started | wrong decisions, without and with | products and 41 CSV files |
|---|---|---|
| 03:00 | 28, 28 | the same bytes but for computing times |
| 03:12 | 0, 0 | the same |
| 04:30 | 24, 24 | the same |
| 04:36 | 0, 0 | the same |

**Missed:** at least one pair was to differ. No completion was folded in any of the eight runs, so the fault was not met. The record's simulator row, day 146 with two systems and day 145 with GPS alone are the same bytes as well (the same engine, section 2). The completion acts at no epoch of the record; with BeiDou it did.

## 2. A steadier error for the test of a clock step: built, run, left off

Card ZSS2 left open that a step's standard error comes from the step's own few stations. The form with a moderated error (the pool's scatter shared among the readings, trigamma form) was built and run:

| run | read |
|---|---|
| nothing planted: simulator, day 146, day 145 with GPS alone | the same bytes as round 51's engine |
| planted 1 m, 0.15 m, a jittering clock | 0 wrong decisions, the same moves |
| midnight 143 to 144 | follows G01 by 23 mm, which the present test leaves; the clock files say +10 |
| midnight 144 to 145 | follows E02 as before, and G01 by 19.5 mm; clock files +20.7 |
| midnight 145 to 146 | **E02 is answered by neither** (+60 mm in the clock files; seven stations that scatter, reading +40 mm, bar 45) |

At both midnights where it follows one satellite more the built-in receiver stays within 0.2 mm and the wet delays within 0.5 mm. New code without a measured use: not offered. Worth another look for a network with few stations a satellite.

## 3. The clock pair in a third young network

Card ZSS2's two cases (28 and 17 wrong decisions, both 0 with the pair) and one more, all on the simulator, now on the reference file of int 5479a8b with the three fixes armed that morning:

| started, systems | wrong decisions, wrong held link-epochs without the pair | with it | held right, without and with |
|---|---|---|---|
| 03:00, two | 28, 3,162 | 0, 0 | 399,834, 408,734 |
| 04:30, two (new) | 24, 1,533 | 0, 0 | 397,259, 403,859 |

As forecast.
