# HFT: the chain's tree grown from the highest links

**STATUS**

- **id:** HFT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-08 on the author's order, after the desk study of how the chain's tree chooses its links (card TET, `TREE_CHOICE.md`). One new key, `network.phase_datum_eq34_highest_first`, default off: a new tree link is the one with the highest satellite on offer from the whole hung part, where the walk as built goes breadth first by satellite slot and station order. Question: does the GPS-only network settle sooner without a wrong integer. Beds: the simulator with its truth audit, then 2026 days 143 to 147 and 153 to 155. Run the same day: the simulator is clean and day 146 is mended (2 satellites unsettled at minute 60, 15 before), but by the lines it is not sooner (six of nine beds) and one wrong integer is the rule's own (MAJU00MHL to G30 on day 147, 43 minutes). The carry's cross key, run the same day with either tree, settles all nine beds sooner and is stopped by wrong integers at SGOC00LKA on day 154. Nothing armed.
- **dates:** 2026-12-08
- **knobs / posture:** new key `network.phase_datum_eq34_highest_first` (ledger UNVALIDATED); nothing armed.
- **code:** branch `chain/highest-link-tree-2026-12-08` from `int/2026-12-01` (`3024eb3`): `arcgraph::growChainForest` (`src/core/network/ar/ArcGraph.cpp`), `src/core/network/solve/ChainDatum.cpp`; unit cases `tests/network/test_chain_forest_highest.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_hft`; tools, lines and outputs `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/`.
- **source:** the managing session's order of 2026-12-08 on the author's word.

**Outcome.** Built, default off, armed nowhere; the lines stop it. The simulator is clean. The rule mends the bad starts (day 146: 2 satellites unsettled at minute 60 instead of 15), brings nothing on good days, and holds one wrong integer of its own (MAJU00MHL to G30, day 147). The floats depend on the tree because the carry loosens every link but the pinned ones (section 6). The key that keeps what a station's links share, `network.carry_coupling_exact_cross`, settles all nine beds sooner, 41 % with this tree, and is stopped too: wrong integers at SGOC00LKA on day 154 (section 7).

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

## 5. Results, 2026-12-08

Engine `gnss_processor_hft1.exe` (sha256[:16] 7807e5d6cb8ce9cd, commit `71b0c05`). Nine networks, all exit 0 with 720 epochs.
Report: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/HIGHEST_LINK_TREE.md`.

**Key off.** 1 h of the simulator and of day 146: the products are the baseline's first hour to the byte, and so are the
traces but for timing columns and run totals. Debug unit suite on the same sources: 6,376 cases, 6,270 passed, 106
skipped, 0 failed.

**The lines that stop.** (b) is met: 0 wrong decisions, 0 wrong of 226,360 held link-epochs.

| day | (c1) links different | (c2) minutes contradicted, baseline to arm | (c3) held share, points | (c4) built-in user, worst of hours 3 to 6 |
|---|---|---|---|---|
| 143 | 0 | 0 to 0 | -0.01 | +1 mm |
| 144 | 0 | 34 to 34 | **-0.47, missed** | +1 mm |
| 145 | 0 | 0 to 0 | -0.12 | +1 mm |
| 146 | 0 | not readable | +0.11 | **+52 mm, missed** |
| 147 | 0 (3 link-epochs not attributable) | not readable; 29.5 to 72.5 | -0.01 | +2 mm |
| 153 | 0 | 106 to 0 | +0.27 | **+10 mm, missed** |
| 154 | 0 | 111.5 to 0 | **-0.25, missed** | +1 mm |
| 155 | 0 | 107.5 to 104 | +0.03 | +3 mm |

- **MAJU00MHL to G30, day 147, stops the rule** by the evidence lines C and D: one cycle off from minute 237.5 to 280.5,
  when the engine's sign test dropped it (13 times the scale), then held on the baseline's integer. An older run of that day
  that kept the wrong integer reaches 29 times. The baseline has a wrong hold at the same station and hours by the same kind
  of evidence: G06, from 236.5 to the end, most of it as a tree link, which the phase test does not read. A third link, G02,
  is not decided.
- With the tree's links put in, the comparison names only MAJU00MHL on the eight days and nothing in the simulator.
- (c2)'s changes on 153 and 154 are no gain: both runs hold the same integers there, and on 154 the link went into the
  tree. Day 146's 34 minutes (GUAM00GUM to G09) are held wrong in both runs.
- (c4) is missed where the user fixes and the baseline's does not (146) or does so 69 minutes later (153), as in card RFT's
  runs of counts 7 and 5.

**The lines for a gain.** g1 met (2) and g4 met (G19 at 38.0). g2 missed on 145 and 155 (one satellite each, G27). g3 missed
on 143 (equal), 144 and 155. Six of nine beds have fewer satellite-minutes where seven were asked for "sooner on most beds";
the sum is 10.6 % lower.

| bed | unsettled at minute 60, baseline to arm | satellite-minutes of 3 h | |
|---|---|---|---|
| simulator | 8 to 0 | 1,627 to 1,216 | -25 % |
| 143 | 0 to 0 | 1,200 to 1,200 | 0 |
| 144 | 1 to 0 | 1,232 to 1,253 | +2 % |
| 145 | 0 to 1 | 1,275 to 1,244 | -2 % |
| 146 | 15 to 2 | 1,915 to 1,266 | -34 % |
| 147 | 1 to 0 | 1,407 to 1,196 | -15 % |
| 153 | 4 to 3 | 1,511 to 1,432 | -5 % |
| 154 | 0 to 0 | 1,357 to 1,302 | -4 % |
| 155 | 0 to 1 | 1,165 to 1,237 | +6 % |

**Why less than the desk study forecast.**
- **The floats depend on the tree.** The desk study moved the baseline's floats to the new tree as a change of reference.
  The engine's first tree is the desk's, link for link, on the three days checked (143, 146, 155). But after the best offset
  per station and satellite is removed, the two runs' ambiguities differ at minute 10, with nothing held, by 0.11 to 0.20
  cycle (median) and 0.6 to 1.2 (90 % point). A minimal datum would leave nothing. The cause was not looked for.
- **The ends of long chains settle late.** G27 hangs 3 links from the root in the tree as built and 13 to 29 in the new one,
  and settles 11 to 31 minutes later on six days of eight.
- **The rule acts almost only at 00:00.** Held links come first after that: 3 to 24 later links were the rule's. By hour 3
  the tree is as shallow as the one as built.

**Limits.** The first tree is nearly the same each day (78 to 84 of its links are day 146's on the four days around it, 59 to
68 on days 153 to 155), so the eight days are fewer than eight trials. The 17 receivers, two systems and Oregon were not run.

## 6. Why the floats depend on the tree, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/TREE_NOT_A_REFERENCE.md`. Pairs of 1 h runs of the same engine on day
146 and the simulator (the tree as built, the highest-link tree), one thing changed in both; runs
`D:/GnssProcessorSupport/runs_hft/_rap_why_*`.

**The cause is the carry's time update.** When the satellite clocks move between epochs, every carried ambiguity is loosened
for it separately and the covariance between a station's rows is dropped (the exact coupling update's per-row form). A tree
link is pinned and is not loosened, so the tree decides which links stay tight.

What the two trees' ambiguities differ by after the best offset per station and satellite, in cycles (median), before any
decision:

| changed in both trees | 146, minute 5 | 146, minute 14 | simulator, minute 5 | simulator, minute 14 |
|---|---|---|---|---|
| nothing | 0.224 | 0.134 | 0.347 | 0.200 |
| `network.carry_coupling_exact_cross` on | 0.088 | 0.021 | 0.141 | 0.046 |
| `network.clock_anchor_q` 1e-14 and `network.clock_anchor_var_floor_m2` 0 | 0.096 | 0.018 | 0.147 | 0.057 |

- Two smaller causes: the leveling warm-up (for six epochs only the pinned links tie the epochs together) and the re-hung
  links' releases (652 ambiguities restarted by minute 20 of day 146 in the tree as built, 280 in the new one).
- The check: with the clock step, the warm-up and the slip detectors off, the two trees agree to 0.003 cycle at the second
  epoch.
- The key `network.carry_coupling_exact_cross` (KEEP_OFF, card WSX) also settles both trees sooner in the first hour.
  Unsettled satellites at minute 50: day 146 from 19 to 2 (tree as built) and from 4 to 0 (highest links); the simulator
  from 15 to 3 and from 1 to 1. Simulator truth: 0 wrong of 14,828 and of 24,719 held link-epochs. One hour on two beds;
  nothing armed, and a 6 h test of the nine beds is proposed.

## 7. The carry's cross key on the nine beds, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/CROSS_KEY.md`; lines written first, `CROSS_KEY_SPEC.md` there. Two
arms against BA8N, GPS-only, 6 h, engine `gnss_processor_hft1.exe` (7807e5d6cb8ce9cd), runs
`D:/GnssProcessorSupport/runs_hft/_rap_{x,xh}_<bed>_6`: X is `network.carry_coupling_exact_cross` with the tree as built, XH the
same key with the highest links. **Both are stopped; nothing is armed.**

| | BA8N | X | XH |
|---|---|---|---|
| satellites unsettled at minute 60, day 146 | 15 | 1 | 0 |
| unsettled satellite-minutes of 3 h, nine beds | 12,689 | 9,894 (-22 %) | 7,525 (-41 %) |
| simulator: wrong held link-epochs | 0 of 216,000 | 0 of 229,284 | 0 of 241,116 |
| eight days: holds released by the engine's phase tests | 100 | 121 | 112 |
| eight days: decisions whose float stood over 3 sigmas from the integer | 0.6 % | 3.8 % | 1.6 % |
| eight days, hours 2 to 6: link-epochs over 4 sigmas off every integer | 9,434 | 44,254 | 19,055 |
| held share of hours 3 to 6, days lower by over 0.2 point | | 6 of 8 | 5 of 8 |

- **What stops them.** On day 154 both arms hold wrong integers at SGOC00LKA, minutes 20 to 183. The first is G22, decided at
  minute 19.5 with the float 0.8 cycle off and a stated sigma of 0.14. The two runs without the key agree on every integer of
  that station, and the engine's phase tests drop six of the station's holds in X and eight in XH by minute 190. X also misses
  the count of releases (day 146: 22 for 9), and it repeats MAJU00MHL to G30 on day 147.
- **Why.** The loosening that the key takes away is wrong in theory, but it lets a float move when its first value was poor.
  Without it the float keeps its early error at a sigma half of today's or less. The simulator has no such error: no link
  there stands over 4 sigmas off every integer, so it cannot show the harm.
- **The tree still matters with the key:** a poor link in the tree sets a whole group off. On day 146 with X most links to G20
  stand 0.2 to 0.4 cycle off an integer for four hours. Section 6's reading, that the key leaves the tree a mere reference,
  holds for the first minutes and the simulator and not for the observed days.
- **Beside.** No cost in wall time (191 and 190 ms an epoch, 190 without the key). With X the built-in user of day 147 never fixes.
