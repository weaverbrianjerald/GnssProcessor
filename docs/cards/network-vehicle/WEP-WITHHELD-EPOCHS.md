# WEP: what an epoch without a stored solution loses

**STATUS**

- **id:** WEP
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-22. An epoch can end after many stages have run: at the rank gate, above the sigma0 ceiling, at a failed solve. The harvest, the stash, the emission and the audit then do not run, and what a stage has noted in the run's state, or found in the epoch, is not found again. A planted event (`network.inject` kind `withhold`) ends an epoch through a chosen exit; each entry of the list is mended without a key, with its planted run against a frozen forecast.
- **dates:** 2026-12-22
- **knobs / posture:** no key for the mends; `network.inject` kind `withhold` for the runs; `network.raim_withhold_sigma0`, `network.rank_gate_tol` are the thresholds of the two exits a service meets.
- **code:** branch `net/withheld-epochs-2026-12-22` from `b057bdf`: `src/core/network/solve/SolveGlue.cpp`, `src/core/network/carry/Inject.cpp`, and per entry the files of the list.
- **run dirs:** `D:/GnssProcessorSupport/runs_wep`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/withheld/`.
- **source:** the reading of the network folders against the code (card [MNR2](../tooling/MNR2-BATCHES-C-ON.md)): `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/comments_against_code/WITHHELD_EPOCHS.md`; the managing session's order of 2026-12-22 15:53.

**Outcome.** Pre-registered. The planted event is built; no run yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The class

An epoch without a stored solution ends through one of the five rows of `kSolveSkips` (`network/solve/SolveGlue.hpp`), or
earlier when it has no shared column. Two things go wrong after it:

- **An edge is lost.** A stage found an event of this epoch and acted on part of it. The other part was to follow at the
  harvest, the stash or the emission. The next epoch compares with this one and finds nothing new.
- **Time is lost.** A stage reads the pause since the last epoch that reached it as an absence of the station, the link or
  the satellite, or takes one interval of process noise for several.

No run of the record has such an epoch: in the eighteen reference runs of 2026-12-21 every epoch is emitted. A service will
have them.

## 2. The list

Mended before this card: the satellites the chain re-referenced, and the keys a cut release freed (card
[ALR](ALR-ARC-LIFE-FROM-RETURN.md), its last section).

| | What is lost | What it does | Mend |
|---|---|---|---|
| W3 | that every link was tracked | the ring fix decides no integer in the whole network for ten minutes | the links present at the epoch are noted at the exit |
| W4 | an anchored clock's true age, after the sigma0 exit | a clock ten epochs old folds as one epoch old | the time is stamped where the value is stored |
| W5 | a satellite clock event | the carried clock folds stiff at the next epoch | a pending entry that the guard clears |
| W6 | that the carried clocks were moved at a change of the clock pivot | they stand off by the new pivot's level, or their variance is added at every further epoch | the record of the move is kept until the stash |
| W9 | the time since the carried biases and loose clocks were stored | process noise of one interval for several (net_core-1 of the reference's review) | the interval is taken from the stash |
| W7, W8, W10 to W16 | the source's list | | after these |

Order: the planted event, W3, W9, W4, W5, W6; the rest after a report.

## 3. How each is shown

A pair of runs a mend: the engine before it and the engine with it, both with the same planted event, on one field day of
the reference (GPS with Galileo, 6 h) or 2 h where that is enough. The forecast of each pair stands in
`withheld/FORECAST.md` before the pair runs. A null pair without the event must be identical in every part, as in cards ALR
and LLN. Each mend is a commit of its own with a unit case.

**Closing.** A mend is ready when its planted pair shows its case mended, no other link, clock or user is worse than before
it, and the null pair is identical.
