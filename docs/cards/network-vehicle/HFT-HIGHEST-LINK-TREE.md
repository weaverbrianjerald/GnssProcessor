# HFT: the chain's tree grown from the highest links

**STATUS**

- **id:** HFT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-08 on the author's order, after the desk study of how the chain's tree chooses its links (card TET, `TREE_CHOICE.md`). One new key, `network.phase_datum_eq34_highest_first`, default off: a new tree link is the one with the highest satellite on offer from the whole hung part, where the walk as built goes breadth first by satellite slot and station order. Question: does the GPS-only network settle sooner without a wrong integer. Beds: the simulator with its truth audit, then 2026 days 143 to 147 and 153 to 155.
- **dates:** 2026-12-08
- **knobs / posture:** new key `network.phase_datum_eq34_highest_first` (ledger UNVALIDATED); nothing armed.
- **code:** branch `chain/highest-link-tree-2026-12-08` from `int/2026-12-01` (`3024eb3`): `arcgraph::growChainForest` (`src/core/network/ar/ArcGraph.cpp`), `src/core/network/solve/ChainDatum.cpp`; unit cases `tests/network/test_chain_forest_highest.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_hft`; tools, lines and outputs `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/`.
- **source:** the managing session's order of 2026-12-08 on the author's word.

**Outcome.** Pre-registered, no run yet. The key is built, default off and armed nowhere. The desk study could not say when satellites are flagged as settled in such a tree, nor whether the holds made in it are right; both need runs. The lines that stop the rule and the lines for a gain were written before any run (section 4).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

The eq34 chain pins one phase ambiguity per tree link. Links off the tree are decided against the tree, so an error of
a tree link is shared by every link that crosses it. On 2026 day 146 one tree link, BOR1 to G10 at 15 to 19 degrees, was
a third of a cycle off with nearly half the network below it; none of the links across it was held for 47 minutes, and 15
of 32 satellites were unsettled at minute 60 (card TET, 2026-12-07).

Neither elevation nor sigma enters the choice of that link: the root takes all its satellites, then each satellite, by
number, takes every station that sees it. The desk study read what other choices would leave
(`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/TREE_CHOICE.md`):
- A better choice of the one link is not supported: 204 of the 221 links across would have served on day 146.
- A whole tree grown from the highest links is supported. At minute 20, 62 to 75 % of the links off the tree lie within
  0.20 cycle of an integer, where the tree as built has 40 to 68 %. Random trees as deep do far worse, and a shallow
  tree with each vertex on its highest link gains nothing.
- The price is long chains: a loop has 7 to 11 tree links where it has 4, and 8 to 19 tree links have 100 or more links
  across (2 or 3 in the tree as built).

Two questions are left: when satellites are flagged as settled in such a tree, and whether its holds are right.

## 2. The rule

`network.phase_datum_eq34_highest_first` (default off). The walk of `arcgraph::growChainForest` keeps its order of
steps: lead arcs, held arcs, the incumbent tree, then a new edge. Only the last step changes. Among all usable arcs with
one end in the hung part and one outside it that pass the new-edge test, the arc with the highest satellite elevation at
its station is attached (the lowest arc index on a tie). Off, nothing reads the elevation and the walk is the one before.

- With no incumbent and no held arc the tree is the maximum spanning tree of the elevations.
- A slipped arc and an ineligible host are refused in the first pass and admitted in the second, as before.
- It is not `network.phase_datum_eq34_longevity_election` (KEEP_OFF): that key sorts the links of one vertex by elevation
  plus a bonus for a rising satellite and leaves the walk breadth first and shallow.
- The key is inert without the chain (the loader warns) and is not part of the snapshot fingerprint, as the other election
  keys. The run-end line `Network (eq34 highest first)` counts the links it took and warns when it took none.

## 3. Runs

GPS-only, 6 h. Each arm is the config of the baseline network of its bed (`C:/GnssProcessorSupport/runs_b8/_rap_BA8N_<bed>_6`)
with the key and the product path changed. First the key-off control (1 h of the simulator and of day 146, to the byte in
the products), then the simulator, then 2026 days 143 to 147 and 153 to 155.

## 4. Lines, written before any run

Full text: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/HIGHEST_LINK_TREE_SPEC.md`.

Lines that stop:
- (b) The simulator: any wrong decision or wrong held link-epoch stops the work there (the baseline: 0, and 0 of 216,000).
- (c1) No link held on integers that differ from the baseline's, frames removed.
- (c2) Minutes of holds the post-fit phase contradicts, not above the baseline's.
- (c3) Held share of hours 3 to 6, not lower by more than 0.2 point.
- (c4) The built-in user's 3D median in each of hours 3 to 6, not above by more than 5 mm.

A miss of (c3) or (c4) alone is reported with its margin. Where the two trees differ, the whole-cycle reading of card RFT
(2026-12-08) says whether the evidence is for the arm or against it.

Lines for a gain:
- g1: day 146 has at most 7 satellites unsettled at minute 60 (the baseline: 15).
- g2: no bed has more at minute 60.
- g3: fewer unsettled satellite-minutes in the first 3 h, on every bed.
- g4: on day 153, G19 settles before minute 84.5.
