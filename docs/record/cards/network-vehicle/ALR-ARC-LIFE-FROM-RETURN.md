# ALR: an arc's life counts from its return

**STATUS**

- **id:** ALR
- **topic:** network-vehicle
- **status:** closed
- **summary:** Pre-registered 2026-12-22. An epoch that the arc ledger does not see right after an arc's return (withheld, left out by the decimation, or without rows of the arc's station) made it date the same run a second time. The life stamp read that date, so the chain's kept row let go of a tree edge whose phase never broke. The ledger now writes the start of a run once, at the birth or at the return, and the stamp reads that. A mend without a key (the author, 2026-12-22: "Yes, no switch"): no output of a run of the record moves. Unit cases show it. A second case of the same class is mended with it: what the chain changed at a withheld epoch stays marked until a solution is stored.
- **dates:** 2026-12-22
- **knobs / posture:** no key. Read beside it, the row `kept` of `network.phase_datum_eq34_event_rows` and `network.raim_withhold_sigma0`.
- **code:** branch `net/arc-life-from-return-2026-12-22` from `int/2026-12-01` (`515f052`): `src/core/network/state/ArcLedger.cpp`, `src/core/network/ar/ArcLife.cpp`, `src/core/network/solve/ChainDatum.cpp`; unit cases in `tests/network/test_network_arc_life.cpp` and `test_network_arc_graph_oracles.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_alr`; tools, forecast and outputs `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/arc_life/`.
- **source:** the reading of the network folders' comments against the code (card [MNR2](../../../cards/tooling/MNR2-BATCHES-C-ON.md)); the managing session's order of 2026-12-22.

**Outcome.** Unit cases show both mends, and three pairs of 2 h and one of 6 h are identical in all 50 parts. No run is planted (section of 2026-12-22, evening). The defect needs three things at once: an arc returns, it is a tree edge, and the ledger does not see its station in the next epoch. In the eighteen reference runs of 2026-12-21 no epoch is withheld; a station misses an accepted epoch 19 times, and one arc meets the sequence there (WIND00NAM G13 L2W, day 146), which is no tree edge, so no output moves. A disturbed day is where it can act: the release of an edge re-reads its integer from an old carry and re-references what hangs below it. Closed 2026-12-28; the one column not traced further moves no product.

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

## 2026-12-22 (afternoon): the review before the merge

A reviewer tried to break the mend, and a second reader tested the findings. The code stands: one date a run, never stale, never shared by two runs; the
three writers and three readers of the date were walked through. **What the text above says is too narrow in one place:** the date also changed

- when the arc's station alone misses the accepted epoch after the return (it has no data in it, or the station build refuses it): the audit
  leaves the arcs of a station without rows as they are;
- at every return in a run with `network.epoch_decimation_n` above 1: the ledger's index counts every synchronized epoch, and the epochs left out are not audited.

The mend treats all three alike, which is what the ledger does with an arc in the middle of a run. The comments, the counter's description and the run-end line
name the three causes now. The record holds the second case once: WIND00NAM G13 L2W on 2026 day 146, back at second 173940, the station without a row at
173970 and back at 174000. The arc is no tree edge there, and the pair of day 146 (2 h, both engines) is identical in every trace.

Also corrected: the other reader of the state's date is `network/solve/AnchorReentry` (section 2 names a folder that does not hold it), and the run-end line gives a
count of elections, not the names of the edges.

The table of section 3 counts four births as returns (day 154 BOGT00COL E14 and day 155 STHL00GBR E14, both bands: the arc had died and was born again, and a birth is
dated once by either rule). Right are 2 for day 154 and 8 for day 155 with Galileo, 42 in all; 39 of them were still tree edges at the next two elections, which the
sequence also needs.

New unit cases: an epoch without the station's rows after a return; such epochs in the random test; the cycle search across a withheld epoch after a return; the run-end line, only when the case was met.

## 2026-12-22 (evening): the runs, the plan withdrawn, and a second case of the class

**Unit cases:** 463 cases of the 29 test files the mends touch, 459 passed, 4 skipped by their own conditions, 0 failed (Release, engine sources `79f5eba`; `arc_life/out/mend_tests.out`).

**The record (section 4, item 2):** the engine of `515f052` against the one with the mends, 2 h on the simulator and on 2026 days 144 and 146, and 6 h on the simulator: 50 of 50 parts identical in
each pair, but for the name of the station position's carry site, which came with another mend (`arc_life/out/pair_*.txt`).

**The planted sequence (section 4, item 3) is not run.** The card census showed that its first forecast is wrong: the sigma0 that `network.raim_withhold_sigma0` judges is a median over the phase rows of
all stations, so noise at ten of sixty withholds nothing, and the edges aimed at are pinned at 0 when they return, so a release reads 0 again. The unit cases carry this mend.

**A second case of the class, named by the census.** The election makes its tree the incumbent before the solve. When the epoch then ends without a stored solution, the next election finds no change, and
two marks were lost with the epoch's events:

| what the election changed | who needs to know | before | now |
|---|---|---|---|
| satellites re-referenced by a step nobody knows (`eq34_reref`) | the folds of the carried phase biases, which are still in the old frame | known in that epoch only; the next one folded the old value as an ordinary prior | kept in `phase_anchor_reref` until the stash of a stored epoch, as the anchored election has done since August |
| keys freed by a cut release | the step declaration on the wire | read from the record of the epoch that emits | kept in `chain_release_keys` until the next emission |

In a stored epoch the two sets are the epoch's own, so no run without a withheld epoch changes. On older runs of 2026 day 153 the census counted 10 of 364 and 22 of 350 re-references in withheld epochs.
Unit case: an election with a release, neither stash nor emission, and the next election.

## 2026-12-26: the first natural case

In the Oregon network of 2026 day 315 (`runs_alr`, card [LLN](../../../cards/slip/LLN-NETWORK-LOCK-LOSS-DIGIT.md)) one arc has another life stamp with the mend: HALF00USA E03, its run starts at epoch 77 where the
old engine said 79, in 208 of 39,970 rows of `network_chain_edges.csv`. The column was read, the cause was not traced further. No product moves by it. The 58 set-up arms of 2026-12-23 show no other case.

Proven by its unit cases, no harm measured. In the integration branch without a key since round 50h.
