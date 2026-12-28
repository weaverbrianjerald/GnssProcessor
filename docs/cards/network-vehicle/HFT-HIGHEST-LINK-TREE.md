# HFT: the chain's tree grown from the highest links

**STATUS**

- **id:** HFT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-08 on the author's order, after the desk study of how the chain's tree chooses its links (card TET, `TREE_CHOICE.md`). One new key, `network.phase_datum_eq34_highest_first`, default off: a new tree link is the one with the highest satellite on offer from the whole hung part, where the walk as built goes breadth first by satellite slot and station order. Question: does the GPS-only network settle sooner without a wrong integer. Beds: the simulator with its truth audit, then 2026 days 143 to 147 and 153 to 155. Run the same day: the simulator is clean and day 146 is mended (2 satellites unsettled at minute 60, 15 before), but by the lines it is not sooner (six of nine beds) and one wrong integer is the rule's own (MAJU00MHL to G30 on day 147, 43 minutes). The carry's cross key, run the same day with either tree, settles all nine beds sooner and is stopped by wrong integers at SGOC00LKA on day 154. The first floats are poor mainly by each station's wet delay, which starts with no value (no build). The network's elevation mask at 10 degrees is stopped by wrong integers at COCO00AUS on days 153 and 155 and stays at 15. Without the station BOR100POL, whose GPS phase is a quarter of a cycle off on a third of its passes, nothing stops the GPS-only network and by the lines it is not sooner; the two-system network is stopped by the letter, by one epoch of a wrong hold that both runs make, with no integer different and no cost to Galileo. Nothing armed.
- **dates:** 2026-12-08; 2026-12-27 (section 12: with BeiDou's integers); 2026-12-28 (section 13: two more days, the full set registered; section 14: day 145; section 15: the record's full set and the ruling; section 16: a correction, and hour 19 of day 153)
- **knobs / posture:** new key `network.phase_datum_eq34_highest_first` (ledger UNVALIDATED); read beside it, `network.carry_coupling_exact_cross` (section 7), `processing.elevation_mask_deg` (section 9), and `network.stations` and `network.phase_datum_eq34_receiver` (sections 10 and 11); nothing armed.
- **code:** branch `chain/highest-link-tree-2026-12-08` from `int/2026-12-01` (`3024eb3`): `arcgraph::growChainForest` (`src/core/network/ar/ArcGraph.cpp`), `src/core/network/solve/ChainDatum.cpp`; unit cases `tests/network/test_chain_forest_highest.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_hft`; tools, lines and outputs `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/`; section 12: `D:/GnssProcessorSupport/runs_gec/_rap_H1_*`, `D:/GnssProcessorSupport/gates/full_network_1227/beidou/hightree/`.
- **source:** the managing session's order of 2026-12-08 on the author's word.

**Outcome.** Built, default off, armed nowhere; the lines stop it. The rule mends day 146 (2 satellites unsettled at minute 60 instead of 15), brings nothing on good days, and holds one wrong integer (MAJU00MHL to G30, day 147). The tree matters because the carry loosens every link but the pinned ones (section 6). Stopped too, by wrong integers: the carry's cross key (section 7) and a mask of 10 degrees (section 9). The first floats are poor mainly by the wet delays' start (section 8). Without BOR100POL: GPS-only not stopped, not sooner; two systems stopped by one epoch (sections 10, 11). With BeiDou's integers (section 12) it frees the satellites that were off for every station but is stopped there by a wrong integer of its own on day 145 (sections 12 to 14). On the record's full set it is not armed (section 15): wrong integers at MAJU00MHL on day 147. For two systems it stays an option only as a pair with the station question.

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

## 8. Why the first hour's floats are poor, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/FIRST_FLOATS.md`; lines of its runs written first,
`FIRST_FLOATS_SPEC.md` there. BA8N on the eight days and the simulator, and six 1 h runs with existing keys
(`D:/GnssProcessorSupport/runs_hft/_rap_ff{C,W,M}_{n143,n154}_1`). **No build is advised; nothing is armed.**

**The main cause is each station's wet delay, which starts with no value:** it is known to about 1 m after one epoch, to 6 cm at
minute 10 and to 3 cm at minute 20. Its error goes into the floats and the tree passes it on. The floats against the integers
held later, median error in cycles, eight days:

| minute | 5 | 10 | 15 | 20 | 30 | 45 |
|---|---|---|---|---|---|---|
| as they are | 0.39 | 0.25 | 0.18 | 0.14 | 0.13 | 0.10 |
| each station's wet delay put right (its own value at minutes 75 to 120) | 0.10 | 0.09 | 0.08 | 0.09 | 0.10 | 0.08 |
| the same corrections given to other stations | 0.60 | 0.27 | 0.21 | 0.17 | 0.17 | 0.14 |
| forecast: started from the GPT3 climatology at 5 cm | 0.19 | 0.15 | 0.13 | 0.13 | 0.12 | 0.10 |

- **Why no build:** a first value would help mostly before minute 15, and no link is held before minute 18.
- **The stated sigmas are honest on the whole,** in the field as in the simulator. Too sure: GAMB00PYF on four days of eight,
  LMMF00MTQ on three, SYOG00ATA on two.
- **SGOC00LKA, day 154, is not the wet delay:** between minutes 12 and 15 the phase of G17 and G22 moves 6 to 7 cm, both bands
  together. **BOR100POL, day 146:** cause not found; its G15 is a quarter of a cycle off at minute 10 on each of days 143 to 147.
- **The runs:** code sigma 0.6 m not decided, and the links held at minute 55 fall from 243 and 241 to 65 and 114; the wet delay's
  walk at 1e-9 not the cause; a mask of 10 degrees not decided, with 322 and 268 links held (section 9).
- **What this does not say.** Links never held later are not judged (89 to 166 a bed), and they are probably the worst. The later wet
  delay stands in for the truth and moves by about 1 cm. Two days and one start each cannot prove a key good; wrong integers, the user
  and the 17 receivers were not read.

## 9. The network's elevation mask at 10 degrees, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/MASK_10.md`; lines written first, `MASK_10_SPEC.md` there.
`processing.elevation_mask_deg` 10 in place of 15 and nothing else, against BA8N, GPS-only, 6 h, engine
`gnss_processor_hft1.exe` (7807e5d6cb8ce9cd), runs `D:/GnssProcessorSupport/runs_hft/_rap_m10_<bed>_6`. **Stopped, and not
sooner; nothing is armed.**

The value stays at 15, the author's directive of 2026-08-05 (`docs/record/cards/ionosphere/LV-EXTCB-DEFECT2.md`, section 20.3). The
reason recorded then was the spherical-harmonic ionosphere, which the network no longer has; no 6 h run of the network at 10 is on
record since that day.

| | BA8N | at 10 degrees |
|---|---|---|
| simulator: wrong held link-epochs | 0 of 216,000 | 0 of 247,247 |
| eight days: held link-epochs | 1,592,989 | 1,793,414 (+13 %) |
| satellites unsettled at minute 60, day 146 | 15 | 2 |
| the same, the other seven days together | 6 | 14 |
| unsettled satellite-minutes of 3 h, nine beds | 12,689 | 12,252 (-3 %; without day 146 +0.3 %) |
| eight days: holds released by the engine's phase tests | 100 | 166 (line: 120) |
| eight days: a satellite's clock and biases marked as interrupted | 4 times | 12 times |

- **What stops it: three wrong holds at COCO00AUS,** one cycle off on both bands. Day 153: G24 from minute 153.5 to 216.5 and G15
  from 186 to 220; day 155: G15 from 182 to 216. The float was still falling when it was decided, at 15 to 18 degrees: it had
  started at 10 degrees and was called surer than BA8N's. The engine's phase test released all three and both runs then hold the
  integer one lower. The integer comparison cannot see them, since BA8N held none of the three yet.
- **The releases below 15 degrees are mostly false alarms.** There are 7.9 per 100 held link-hours, where the line was 3.8; 58 of the
  65 come from the fixed limit of 30 mm for 4 epochs, which at 12 degrees is one sigma of the assumed noise. In the simulator the
  same limit released 11 right holds.
- **The marks:** on one link at 10 to 14 degrees the code stands 13 to 44 m off for an epoch or two, and the network marks the
  satellite for every user. Six of the eight new ones are in the first hour, four of the eight at SYOG00ATA.
- **The corrections hardly move:** 0.6 to 0.7 mm rms in hours 3 to 6 on six days.
- **⚠ Comparing the integers of two runs with different masks:** the wind-up is counted from each link's first epoch, so a lower mask
  can put the count, and with it both integers, a whole turn off without any fault; put both runs on one count first, with
  `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/m10_norm.py` (here 52 passes, among them all 49 links the comparison named as
  different; none is left after it).
- **What this does not say.** The built-in user took the same mask, since no key keeps the two apart, so its rows are no evidence. Not
  run: 11 to 14 degrees, the 17 receivers, two systems, Oregon. 584 of the 3,230 holds that reach below 15
  degrees have no hold of BA8N to confirm them. Why COCO00AUS's floats fall for so long was not studied.

## 10. The network without BOR100POL, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/NO_BOR1.md`; lines written first, `NO_BOR1_SPEC.md` there. Two arms against
BA8N, GPS-only, 6 h, engine `gnss_processor_hft1.exe` (7807e5d6cb8ce9cd), 13 runs, all exit 0 with 720 epochs. **N**: the station's
entry deleted from `network.stations`, where it is the last, and nothing else; eight days
(`D:/GnssProcessorSupport/runs_hft/_rap_nob_<bed>_6`). **R**: the station kept and N's root named by
`network.phase_datum_eq34_receiver`; days 143 to 147 (`_rap_nor_<bed>_6`). **N is not stopped, and by the lines not sooner; R is
stopped; nothing is armed. The station list is the author's.**

Why: BOR100POL's GPS phase is a quarter of a cycle off on about a third of its passes, on both bands alike, and its Galileo phase is
clean (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/RX_SAT_PHASE_OFFSETS.md`). On days 143 to 147 it is the root of the GPS
tree, so 11 satellites hang from it at 00:00, two or three of them on such a pass.

**The quarter cycle delays satellites.** Last unsettled minute of those the RINEX files could tell apart, median, days 143 to 147:

| satellites that hang from BOR100POL in BA8N at 00:00 | BA8N | N | R |
|---|---|---|---|
| a quarter of a cycle off (12) | 42.75 | 27.75 | 27.5 |
| right (26) | 33.0 | 31.5 | 31.5 |

| N against BA8N | 143 | 144 | 145 | 146 | 147 | 153 | 154 | 155 |
|---|---|---|---|---|---|---|---|---|
| unsettled at minute 60 | 0, 0 | 1, 0 | 0, **1** | 15, 2 | 1, 1 | 4, 4 | 0, 0 | 0, 0 |
| unsettled satellite-minutes of 3 h | +1.7 % | -4.9 % | -0.9 % | -32.0 % | -5.3 % | 0.0 % | -0.3 % | +0.2 % |
| held share of hours 3 to 6, points, without BOR100POL's links | -0.02 | **-0.39** | -0.10 | **-0.42** | **-0.28** | -0.12 | -0.01 | +0.05 |
| built-in user, worst of hours 3 to 6, mm | +2 | -1 | +1 | **+48** | 0 | 0 | +1 | 0 |

- **What stops is met:** every integer both runs hold is the same, tree links included; no hold is newly contradicted (day 146 not
  readable); 102 holds released by the phase tests, 100 in BA8N.
- **The gain lines are missed by one day:** "sooner on most days" asked for six days of eight and 5 % in all; N has five and 6.7 %
  (1.4 % without day 146). On 153 to 155 the root is MBAR00UGA in both and the first tree is the same, so those days could only tie.
- **Day 146 is mended by the new root's link to G10 and not by the quarter cycle:** BOR100POL to G10 was a third of a cycle off and is
  not on such a pass. The new link, FFMJ00DEU to G10, happens to be better.
- **The two misses that do not stop it:** the held share, about half of it counting (other stations' held links go into the tree in
  place of BOR100POL's); and the user of day 146, who fixes in N and hardly does in BA8N, at WTZZ00DEU's own poor fixed height.
- **R settles as N does** (6,285 unsettled satellite-minutes on the five days, N 6,291, BA8N 7,029), so it is the root that matters and
  not the station's data. R holds MAJU00MHL to G14 on day 147 on another integer, which the phase contradicts.
- **What is lost:** 8 of 458 links an epoch; no satellite is seen by fewer than 5 stations at any epoch in either run.
- **What this does not say.** The root's link to G10, at about 20 degrees, still carries nearly half the network on days 143 to 147, so
  another day can draw a bad one again. The five days have nearly the same first tree and are not five trials. The simulator has no
  BOR100POL and was not run. Two systems and the user starts were not run.

## 11. The two-system network without BOR100POL, 2026-12-08

Page: `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/NO_BOR1_GE.md`; lines written first, `NO_BOR1_GE_SPEC.md` there. One arm,
**B**, against GE8 (GPS and Galileo, 6 h, `C:/GnssProcessorSupport/runs_b8/_rap_GE8_<bed>_6`): the station's entry deleted from
`network.stations` and nothing else, the eight days of section 10, `D:/GnssProcessorSupport/runs_hft/_rap_geb_<bed>_6`, all exit 0
with 720 epochs. Engine of both `gnss_processor_m1207r29.exe` (95dd2a2659ea9919), which gives GE8's products again to the byte over
one hour of day 146. Every line is read for each system. The station's fault itself is card
[RPF](../raim-qc/RPF-RECEIVER-PHASE-FAULTS.md). **By the letter B is stopped, by one epoch of one hold; nothing else stops it; nothing
is armed. The station list is the author's.**

**The miss is (c2) on day 154, GPS.** The phase contradicts a hold for 110.5 minutes where the line allows GE8's 110, a value set
before the first run. The hold is URUM00CHN to G11, wrong in both runs on the same integers: both decide it at minute 53.5, and the
sign test releases it at 163 in GE8 and at 163.5 in B. The line had no allowance, so it counts as missed. It is not read as harm, and
goes to the author as it is.

| what stops | asked | GPS | Galileo |
|---|---|---|---|
| (c1) integers different, tree links included | 0 | 0 | 0 |
| (c2) minutes of holds the phase contradicts | not above GE8, any day | **missed on 154: 110.5 for 110** | 0 on every day |
| (s2) holds the phase tests release, eight days | at most 141 GPS, 128 Galileo | 126 (GE8 118) | 107 (GE8 107) |
| (s2) any one day | at most 7 above GE8 | at most 3 | at most 2 |
| evidence where the runs differ | none against | none | none |

| B against GE8 | 143 | 144 | 145 | 146 | 147 | 153 | 154 | 155 |
|---|---|---|---|---|---|---|---|---|
| GPS, unsettled at minute 60 | 0, 0 | 0, 0 | 0, 0 | 3, 2 | 1, 1 | 1, 1 | 0, 0 | 0, 0 |
| GPS, unsettled satellite-minutes of 3 h | **+4.4 %** | -3.6 % | -10.5 % | -25.5 % | -2.2 % | -0.3 % | +0.4 % | -0.2 % |
| GPS, held share of hours 3 to 6, points, without BOR100POL's links | -0.15 | -0.19 | -0.06 | 0.00 | **-0.32** | -0.09 | +0.01 | +0.08 |
| Galileo, unsettled at minute 60 | 2, 1 | 0, 0 | 3, 3 | 4, 4 | 1, 1 | 2, 2 | 1, 1 | 0, 0 |
| Galileo, unsettled satellite-minutes of 3 h | +1.3 % | -0.3 % | +0.2 % | +0.1 % | -0.4 % | +0.1 % | +0.3 % | -0.6 % |
| Galileo, held share, the same | -0.12 | -0.05 | +0.21 | -0.02 | -0.11 | 0.00 | +0.02 | +0.04 |
| built-in user, worst of hours 3 to 6, mm | +1.6 | +0.3 | +1.0 | +0.2 | -0.3 | +0.2 | +0.4 | +0.5 |

- **The lines that only ask:** the GPS held share is missed on day 147, by 0.32 point where 0.2 is allowed (0.12 with the tree's links
  counted as held). The built-in user's line, 5 mm, is met on every day.
- **Galileo, "no cost": met.** BOR100POL is never the root of the Galileo tree and carries no Galileo satellite at 00:00, so roots and
  first trees are GE8's. Unsettled satellite-minutes change by +0.1 % in all. The line reads minute 60, and so does not see that on day
  146 E27, E29 and E30 settle at 69.5 and not at 62.5.
- **GPS, with the one epoch set aside: "sooner on most days", thinly.** Six days of eight and 5 % in all were asked; B has six and
  5.7 % (1.8 % without day 146). Two of the six, 153 and 155, are ties: their tree is the same in both runs.
- **The quarter cycle's delay is confirmed.** The 12 satellites of section 10 on such a pass settle at minute 27.5 (median), 37.25 in
  GE8; the 26 right ones at 29.25, 32.5 in GE8.
- **Day 143 is later by the new root.** FFMJ00DEU loses G14 at minute 15.5, and BOR100POL kept it to 31. The link that takes its place
  is poorer, and G07 and G09 hang below G14.
- **What this does not say.** The first GPS trees are those of section 10's arm N on days 143 to 147, with the same link to G10 under
  nearly half the network; the five days are not five trials. The user starts on these networks follow.

## 12. With BeiDou's integers, 2026-12-27

**Why again.** On four of five mornings with BeiDou's integers one or two satellites are off the integers by the same fraction at
every station for hours (card [GCB part 3](GCB-GPS-BEIDOU-REFERENCE-part3.md)). Each hung at first on a low tree link. The key alone on
step E's settings, cold: 2026 days 144 and 146 from 00:00 to 02:30, and two hours of the new simulator set. Forecast and bar frozen
before the runs (`FORECAST_H.md`), results `RESULT_H.md`, both in `gates/full_network_1227/beidou/hightree/`.

**The bar is missed on one line: BeiDou gains 3.15 points in hour 2 of day 146, where 5 were asked. Nothing is armed.**

| | bar | day 144 | day 146 | simulator |
|---|---|---|---|---|
| GPS and Galileo integers that differ | none the phase contradicts | 0 of 132,841 | 0 of 124,454 | 0 wrong of 170,964 |
| GPS held share, hour 2 | not lower by over 0.5 point | -0.04 | +2.29 | +0.20 |
| Galileo held share, hour 2 | the same | -0.38 | +0.44 | +0.74 |
| BeiDou held share, hour 2 | +5 on both days | +5.06 | **+3.15** | +0.01 |
| first hour, BeiDou, Galileo, GPS | none | +11.2, +10.1, +10.5 | +1.7, +14.5, +6.8 | +7.1, +7.3, +12.2 |
| built-in user, hour 2 | none (10 mm forecast) | -1.8 mm | +0.7 mm | -2.4 mm |

The counts of integers include BeiDou's.

- **The stuck satellites are free.** In hour 2 C23 on day 144 is held at 89 % of its links, and on day 146 C24 at 89 %, G04 at 85 % and
  C25 at 51 %. All four were at 0 %.
- **Why day 146 gains less:** C11, C41, C28, C13, C23, C34 and C38 settle late. All hang behind one station, URUM00CHN (as 11 of
  BeiDou's 30 satellites do), in a tree up to 27 links deep. The stations on each side of it agree among themselves and stand about a third of a cycle apart across it, until 01:20
  to 01:40. Its two tree links stand at 71 and 78 degrees, so height does not find a bad station. With the old tree URUM00CHN holds
  44 % of its BeiDou links over five days, the fewest of 49 stations.
- This is the price named in section 1: a long chain puts one bad link above many satellites.
- **Not read yet:** the wrong integer of section 5 (MAJU00MHL to G30, day 147) on today's engine. It has to be read before the key is
  offered for anything.

## 13. Days 143 and 147 with BeiDou's integers, G04, and the full set registered, 2026-12-28

The managing session took the miss of section 12 as a narrow one of a size and asked for the other days, with one wrong integer of the
key's own as the line that ends the matter (`FORECAST_H2.md`, frozen before the runs). Folder `gates/full_network_1227/beidou/hightree/`,
page `RESULT_H.md`. The key alone on step E's settings, cold.

| | bar | day 143, to 02:30 | day 147, to 04:45 |
|---|---|---|---|
| wrong integers of the key's own | none | none | none |
| integers that differ, against step E's run | none | 0 of 139,415 | 0 of 204,071 to 03:14, 0 of 140,491 after |
| integers that differ, against the record's two systems | none | 0 of 97,937 | 0 of 231,696 |
| GPS held share, hour 2 | not lower by over 0.5 point | -0.26 | 0.0 |
| Galileo held share, hour 2 | the same | **-0.51, missed by the letter** | +0.1 |
| BeiDou held share, hour 2 | read | +5.45 | -1.8 |
| first hour, GPS, Galileo, BeiDou | read | +9.7, +9.3, +16.5 | +6.8, +3.7, +6.8 |
| built-in user, fixed from 01:00 | read | **180 of 180 epochs, 0 without the key** | as without |

- **Day 143:** C37 hung on NYA200NOR and took the user's fix away. Now it hangs on CPVG00CPV first and is held at 85 % of its links in hour 2
  (10 % before).
- **Day 147, MAJU00MHL to G30, the link of section 5.** The key's run holds December's wrong integer from 04:14 to the end at 04:44, with
  the phase 13 mm off. The old tree in the same network holds it too, from 04:02 to 04:35, so it is not the key's own. In the record's
  two systems the station test takes MAJU00MHL out at 04:20; with BeiDou in, the station stays. With GPS alone the record has the other
  integer back from 04:37 at -3 mm, which shows which one is wrong.
- **G04 on day 146.** In the record it hangs on GUAM00GUM at 15 degrees and stands 51 to 19 mm off from 01:00 to 02:45, in every rerun, with
  no link held to 02:30. With the key it hangs on MAC100AUS at 73 degrees and is held at 79 % of its links. The station test's question to
  GUAM00GUM (card [SVD4](../raim-qc/SVD4-STATION-VERDICT-DAY-147-AND-FIRST-LINK.md)), another remedy, puts it at the same place within 2.3 mm
  from 02:00 to 02:25.
- **Levels are read as satellite clock less phase bias,** ionosphere-free. The sum of the two is not what a user feels
  (`two_system/SIGN.md`).
- **URUM00CHN on day 146 (section 12):** the tree would be better split there. Without that station one link changes, ULAB00MNG to C29 at
  65 degrees, and the step would be about a tenth of a cycle and not a third. No build is proposed: height cannot tell a poor station.

**Registered, before any run: the record's full set.** The key alone on the reference files of int b370dc0, on a Linux build of that engine,
against its own control: the 18 networks, eight days at 24 hours, and the users at five start times. Forecast
`gates/full_network_1227/beidou/hightree/hpc/FORECAST_HPC.md`, reader `tree_pair.py` beside it. It ends on a wrong integer of the key's own by the
simulator's truth, by two runs with different integers where the phase speaks against the key's, or by a hold of the key's run alone that
stands over 8 mm off for 30 minutes. Between two reruns of the record (48 hours) these occur 0 times.

## 14. Day 145 with BeiDou's integers: a wrong integer of its own, 2026-12-28

The last of the five days, read after section 13 was written. **It ends the matter for the network with BeiDou by the rule frozen before the
runs.** LMMF00MTQ holds C32 from 00:51 to 01:24 on an integer whose phase stands 13 mm off, and the sign test lets it go. The old tree refuses the link
until 01:23, then holds the next integer, with a pause of 15 minutes, to the end of its run at 0 to 2 mm.

| | bar | read |
|---|---|---|
| GPS, Galileo, BeiDou held share, hour 2 | GPS and Galileo not lower by over 0.5 point | **-1.09**, +1.72, **-4.76** |
| satellites off for every station | none | C32, 0.3 cycle, from 01:10 to the end; C25 is free |
| built-in user, fixed from 01:00 to 02:30 | read | **133 of 180 epochs, 176 without the key** |
| first hour, GPS, Galileo, BeiDou | read | +7.6, +16.1, +5.5 points |

- **The cause is that of day 146:** 16 of BeiDou's 30 satellites hang behind URUM00CHN, the station that holds the fewest BeiDou links. The far side stands
  0.3 to 0.4 cycle off, and the step does not die out by 02:30. Of the five days, the two with few satellites behind that station (143 and
  144: 2 and 3) are the two with a clear gain in hour 2.
- Six satellites on the far side are flagged as integer while most of their settled links refuse (5.15 % of all flags), which takes the
  user's fix away for 23 minutes.
- **What follows:** not proposed with BeiDou. The registered set of section 13 has no BeiDou and is read by its own forecast. The GPS tree of day 145 is
  the same there, and GPS lost 1.1 points in hour 2.

## 15. The record's full set, and the ruling, 2026-12-28

The set of section 13: the reference files of int b370dc0 with the key alone, on a Linux build of that engine that gives the record's integers, against
its own control. The first networks may have started before the forecast was frozen at 00:48; no number had been read. Tables
`gates/hpc_1227/results/nets_HA.txt` and `popH_*.csv`; account `gates/full_network_1227/beidou/hightree/maju/MAJU_AND_RULES.md`.

**Ruled: not armed.** The rule frozen before the runs ends it, for GPS alone and for two systems, at one station on one day.

| | two systems | GPS alone |
|---|---|---|
| simulator, truth | 0 wrong of 428,269 (10,500 more held) | 0 wrong of 237,138 (5,600 more held) |
| first hour, held share, eight days | GPS +2.4 to +10.0, Galileo +6.3 to +16.8 points | -5.0 to +10.5 points |
| integers that differ from the control's | 0 on eight days | **day 147: MAJU00MHL to G30 and to G14, one cycle on both bands** |
| holds of the key's run alone | **day 147: MAJU00MHL to G30, 04:01 to 04:36**; others not read | not read |
| stations out | MAJU00MHL stays in on day 147; **COCO00AUS out on day 155 at 02:50** | none |
| users, five start times, last hour over 5 mm worse, better | 4, 10 of 1,560 | **97, 57** of 1,560 |
| lasting fixes lost, gained | 2, 7 | 1, 10 |

**MAJU00MHL on day 147.** The station's own phases were disturbed from 03:20 to 05:00 (card
[SVD4](../raim-qc/SVD4-STATION-VERDICT-DAY-147-AND-FIRST-LINK.md)): links that it had held for hours stand 0.2 to 0.9 cycle off their own integers and
are back by 04:50. An integer decided there in that hour is a guess under any tree, and the old tree makes the same one when BeiDou is in. G30's right integer is
the one that the record held first: in a run where the station stays in and may not decide, its float stands 0.07 cycle from it from 04:49 to 05:29, and at 04:01 the
next integer was the nearest. **The tree is not the cause, but the key takes a protection away:** without it the station test takes MAJU00MHL out at
04:20, with it the station stays. Both runs with the key let the wrong G30 go by themselves (04:36 and 04:40), take the right integer at about 05:00 and hold it to the end at
-0.6 mm. G14 with GPS alone is wrong from 05:06: the same link had held the other integer until 03:56, and the receiver tracked it in between without a break.

**Why GPS alone fails where two systems do not (paper).** It is the same tree, link for link, on the six days compared. With GPS alone a station has 6 or
7 links, with two systems 12 or 13, and its wet delay, height and clock rest on them. The GPS floats are known less well while the tree matters most: a
sigma of 0.42 to 0.58 cycle at minute 15 against 0.36 to 0.46, and 0.22 to 0.30 against 0.15 to 0.19 at minute 30. Half of the GPS links are held
6 to 12 minutes later. An error of a first link or of a station's air therefore lasts longer into the time when integers are decided, and fewer
held links are there to contradict it.

**Day 145 with GPS alone is no wrong hold, and its cause is a defect of the engine.** It makes 79 of the 97 worse starts (KOKB from 35 to 392 mm). At 05:09:30 the tree
was joined again through WTZR00DEU to G18, a link decided on (27, 14) one epoch before. It entered the tree on (28, 15), each band's float rounded by itself, so 167
links and 27 satellites were renumbered by one cycle, the product marked them, and every receiver started over. No integer became wrong. Today's record has the
same event once in its 16 observed networks (two systems, day 143, 03:47:30: 25 links, 12 satellites, a small loss at the receivers). Account and proposed mend:
`gates/full_network_1227/beidou/hightree/maju/TREE_ENTRY_DEFECT.md`. Without that epoch GPS alone has 18 worse and 52 better starts, and day 147 is what speaks against the key there.

**The whole days, two systems.** The gain in held share is hour 1 only (GPS +2.4 to +10.0, Galileo +6.3 to +16.8 points); later mostly within a point, but Galileo on day 153 in hour 19 at
-11.7 points, not explained. Stations out 22 against 19. Five links on other integers, all after 06:00: REYK00ISL to E27 (day 153; today's integers are the likely wrong ones),
COCO00AUS to G27 and MBAR00UGA to G17 (day 143), KRGG00ATF to G08 (day 145), MAJU00MHL to G19 (day 147), the last four one cycle on both bands and not decided.

**Narrower rules, on paper.** The height rule acts at 00:00 on 166 to 168 links and then on 1 to 4 in a run; all other later links are taken because they
are held. So "the highest link only for a satellite's first hang" is nearly the key as it is, with the same gain and the same harm; and "never through a station
under question" cannot act, because the first tree is made before any station can be asked. A tree grown breadth first over links of 45 degrees and more, lower ones only for
the rest, keeps the key's gain on paper with 9 to 15 links to the far end in place of 18 to 28. No build is proposed.

**What is left open, by the ruling:** with two systems the key may be tried again in one form only, as a pair with the station question (`network.station_verdict_ask`, counted by
system), after that is armed. On day 147 the wrong hold may last no longer than 9 to 19 minutes, which is what the question gives on paper, and no other day may show a new one;
read on the record's set with the whole days. Until then the key is off and no run is asked.

## 16. A correction to section 15, and hour 19 of day 153 (2026-12-28)

**Four of the five links "on other integers" are no different integers.** The accumulated wind-up of COCO00AUS to G27, MBAR00UGA to G17 (day 143), KRGG00ATF to G08 (day 145)
and MAJU00MHL to G19 (day 147) differs by exactly one turn between the two runs, because the station came back at another time, and the integer takes up the cycle
(read from `network_windup_arcs.csv`). Only REYK00ISL to E27 (day 153) is a real difference, and there today's integers are the wrong ones. So in eight whole days
with two systems no link that both runs hold has a wrong integer with the key. (Holds of the key's run alone, as MAJU00MHL's on day 147, are not in that comparison.)

**MAJU00MHL to G14 on day 147 with GPS alone stays wrong.** Its wind-up starts anew at 04:48 as well, in both runs, but runs on without a whole turn (0.080 cycle at 03:55, 0.150 at
04:48). So its integer has to be the one of before the gap. The control holds that one again, the key's run the next.

**Hour 19 of day 153 is explained: a refused entry, not a wrong integer.** At 18:29 the tree link STJO00CAN to E13 ends, two minutes after it was made. YKRO00CIV to E13 takes its place,
held since 15:13 at a phase of 1 mm. The entry test refuses its integers all the same, for the near-null signature, which is read from the smoothed code (geometry-free -0.24 m,
ionosphere-free -0.30 m). The branch below it is let go: 24 stations, 6 satellites, 122 Galileo links. They are held again by 18:55. The control holds the same link,
with the same signature on and off, to its end at 19:17, and never needs it in the tree. So the loss is chance in which link the tree needs, and the case belongs to the entry test, not to the key.

**The other traces of the six-hour set:** no finding on day 145 with GPS alone, day 155 (both kinds) and day 146 (two systems), on either side.
The ruling of section 15 is not touched by any of this.
