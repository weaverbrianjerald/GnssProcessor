# ALR: an arc's life counts from its return

**STATUS**

- **id:** ALR
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-22. An epoch withheld right after an arc's return made the arc ledger date the same run a second time. The life stamp read that date, so the chain's kept row let go of a tree edge whose phase never broke. The ledger now writes the start of a run once, at the birth or at the return, and the stamp reads that. A mend without a key (the author, 2026-12-22: "Yes, no switch"): no run of the record holds the case. Two planted simulator runs show it.
- **dates:** 2026-12-22
- **knobs / posture:** no key. Read beside it, the row `kept` of `network.phase_datum_eq34_event_rows` and `network.raim_withhold_sigma0`.
- **code:** branch `net/arc-life-from-return-2026-12-22` from `int/2026-12-01` (`515f052`): `src/core/network/state/ArcLedger.cpp`, `src/core/network/ar/ArcLife.cpp`, `src/core/network/solve/ChainDatum.cpp`; unit cases in `tests/network/test_network_arc_life.cpp` and `test_network_arc_graph_oracles.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_alr`; tools, forecast and outputs `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/arc_life/`.
- **source:** the reading of the network folders' comments against the code (card [MNR2](../tooling/MNR2-BATCHES-C-ON.md)); the managing session's order of 2026-12-22.

**Outcome.** Pre-registered; no run yet. The defect needs three things at once: an arc returns, it is a tree edge, and the next epoch is withheld. In the eighteen reference runs of 2026-12-21 no epoch is withheld, so the reference is not touched by it. A disturbed day is where it can act: the release of an edge re-reads its integer from an old carry and re-references what hangs below it.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The chain pins one phase ambiguity a tree edge. The kept row holds an edge at its pin as long as the arc's life
continues, and the life is a stamp of the arc ledger's record: the count of its births and the start of its current run
(`network/ar/ArcLife.hpp`).

The ledger's admitted side moves in the roster audit, at the end of an accepted epoch. An arc back at epoch R is
Reentered there and becomes Tracking at the next audit. The run start was read from the date of the state: R + 1 for
Reentered, and the date itself for Tracking. The two agree when epoch R + 1 is accepted.

When epoch R + 1 is withheld, the audit does not run. Tracking is entered at R + 2, the stamp moves from R + 1 to R + 2,
and the election of R + 3 reads the pinned life as ended. The kept row lets the edge go: its target is read again from
the carry of the time before the pin, and the step is declared to everything that hangs below the edge. Nothing happened
to the arc's phase.

An epoch is withheld where the solve fails, where the datum or the rank gate refuses it, or where the settled sigma0 is
above `network.raim_withhold_sigma0`.

## 2. The rule

The ledger writes a new field of its record, the run start, at a birth (the birth's epoch) and at a return (the epoch
after it). The stamp reads that field.

- The field and the date of the state are the same number unless the epoch after a return was withheld, so a run without
  that sequence does not change.
- The run-end lines of the kept row name the edges held through such an epoch, when there is one.
- The producer AR's cycle search reads the same stamp.
- `network/ar/AnchorReentry` also reads the date of the state. Its keys are off in the reference files; it is left as
  it is.
- The saved state: the ledger is not saved. The chain's memory section saves the pinned lives, and each is judged once at
  the first election of the resumed run, on that run's own ledger. A state written before the mend resumes after it.

## 3. Where it can happen

Read from the eighteen reference runs of 2026-12-21 (`runs_rA`, 6 h, GPS only and GPS with Galileo), one row a band:
`D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/arc_life/exposure_reference_runs.txt`.

| bed | GPS only | GPS with Galileo |
|---|---|---|
| 2026 days 143, 146, 147, 153 | 0 | 0 |
| day 144 | 0 | 2 |
| day 145 | 0 | 3 |
| day 154 | 0 | 4 |
| day 155 | 5 | 10 |
| simulator | 8 | 14 |

These are tree edges at the first election after their arc's return: 46 in 12,960 epochs. No epoch of these runs is
withheld, so none of the 46 was let go. The sequence needs a return on a tree edge and a withheld epoch right after it.

## 4. Proof, written before any run

1. **Unit cases.** The ledger's own machine with a withheld epoch after a return; random presence and random withheld
   epochs against a model of the run; the election of a tree edge through that sequence, beside a control that dates the
   run twice.
2. **The record.** The engine with the mend against the engine of `515f052`: products, traces and logs equal on the
   simulator and on 2026 days 144 and 146, 2 h, and on the simulator, 6 h. The round compares the 18 networks of the
   record.
3. **The sequence, planted.** The simulator, 6 h, GPS with Galileo, with an epoch of code noise at ten receivers right
   after each of the returns that the arm without a plant shows on tree edges, so that the epoch is withheld; the engine
   before the mend and the engine with it. Bars: the planted epochs withheld in both; before the mend the edges let go;
   with it the same edges held and counted; the truth audit not worse.

The forecast with its numbers is written to `arc_life/FORECAST.md` before the runs.
