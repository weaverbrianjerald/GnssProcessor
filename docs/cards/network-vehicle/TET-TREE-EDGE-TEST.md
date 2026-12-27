# TET: a tree edge of the chain tested against the chords that cross it

**STATUS**

- **id:** TET
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-23 on the managing session's order (`gates/tree_edge_test/manager_ORDER.md`) after card GCB part 3 traced 2024 day 130 with GPS + BDS-3: one hold (DARW00AUS G03) became a tree edge of the chain and split the network's GPS links into two frames for 3.6 h, and nothing tests a tree edge. Measurement from existing traces only: a statistic of a tree edge against its crossing chords with its null, the known cases, a simulator run with truth, an audit of the reference days and the 2026 networks, an emulated response and a design note. Then built, default off: `network.ring_fix.tree_edge_test`.
- **dates:** 2026-11-23; 2026-12-07 (2026 day 146; where the results of T1 to T3 are); 2026-12-08 (how the tree chooses its links); 2026-12-27 (two wrong edges planted in today's network).
- **code:** `src/core/network/ar/RingFixTreeEdge.cpp` on the integration line, default off. The measurement: branch `qc/tree-edge-test-2026-11-23` from `int/2026-11-23` (`bfbb172`), worktree `D:/GnssProcessorSupport/worktrees/tree_edge`.
- **run dirs (read only):** `runs_bds/_rap_gcb6_f130_{gc3,gc}_6`, `runs_nom/_rap_sen_s3_a`, `runs_nom/_rap_brp_f129_a3_2`, `runs_varrate/_rap_vre1b_s_base_6`, `runs_irm/_rap_{a22h,nbf_h}_s_6`, `runs_irm/_rap_a22h_f{129,130,132}_6`, the five 24 h networks of 2026. Tools and outputs: `D:/GnssProcessorSupport/gates/tree_edge_test/` (`tools/`, `out/`, `REPORT_0.md`).
- **source:** the managing session's order of 2026-11-23 (13:43) on the author's words of that morning ("Continue working, prioritize the most meaningful improvements first"); card GCB part 3 (`docs/cards/network-vehicle/GCB-GPS-BEIDOU-REFERENCE-part3.md` on branch `net/gps-beidou-2026-11-22`, `bd08ea8`).

**Outcome.** Built, default off, armed nowhere. The test asks whether the links that cross a tree edge agree on one offset. It finds an error at one station or satellite (DARW00AUS G03 on day 130, SEYG00SYC G19 on 2026 day 153). It does not find a shift of whole cycles, nor two wrong links planted in the simulator (T2, its main reading, missed), nor the link that made 2026 day 146 settle late, which had nearly half the network below it. On the Oregon bed its cut followed one station through 17 links. No run is planned.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The case

One wrong hold that becomes a tree edge of the chain can split a component into two frames. On 2024 day 130 with GPS +
BDS-3 (`runs_bds/_rap_gcb6_f130_gc3_6`; card GCB part 3, `bd08ea8`):
- DARW00AUS G03 is decided at 49.0 min (ring 4, 28 / 66, fraction 0.078 at a stated sigma of 0.095).
- It becomes a tree edge at 55.5 min with its carry kept, and stays one with 28 / 66 to 273.5 min.
- From 60 min the stations on the two sides of that edge sit at -0.21 to -0.47 and +0.2 to +0.43 cycle in the signed
  narrow-lane fraction, and GPS is held at 48 to 54 % against 80 % in the runs without the edge.
- As a tree edge the link fits its own phase by construction, so the held-link sign (card HLA) cannot see it.
- No existing event tests a tree edge against the chords that cross it: a re-host keeps a held carry at a step of 0,
  and entry re-validation tests only gap crossings and the near-null signature.

`frac_if` and `frac_wl` of `network_ring_fix.csv` are absolute values (`RingFix.cpp:258`). Every tool here uses signed
remainders.

## 2. The statistic (registered before computing)

From `network_chain_edges.csv` (the tree) and `network_ring_fix.csv` (the links), at every fourth epoch (2 min), per
constellation's pair family and per chain component:
1. **The tree.** The rows of the epoch for the family's first band. Each row is an edge child > parent between a
   station and a satellite. Its link is (`edge_sta`, `edge_sat`).
2. **The two sides.** Removing an edge leaves the child's subtree and the rest of the component.
3. **The crossing chords.** Links of the family at that epoch with a float (state refused or decided; held links are
   held by construction and are left out), not tree edges, with exactly one end in the child's subtree.
4. **Signed remainders per chord.** Wide lane: rho_w = (f1 - f2) - round(f1 - f2). Narrow lane: rho_n = n_if - n1,
   wrapped to [-0.5, 0.5) (n_if is the ionosphere-free N1 with the wide lane rounded). Each remainder is oriented by
   which end is inside: +1 when the station is in the child's subtree, -1 when the satellite is. An integer error on
   the edge then moves every crossing chord the same way.
5. **The edge's score.**
   - n: the number of crossing chords.
   - m: the circular mean of the oriented rho_n.
   - s: the share of crossing chords within 0.1 cycle of m.
   - The same for rho_w (m_w, s_w).
   - **The reconciling step:** the wide-lane step k in {-2, ..., 2} on the edge that brings m nearest to 0. A wide-lane
     step of k moves rho_n by -k f2 / (f1 - f2): 0.529 per cycle on GPS L1/L2, 0.336 on BeiDou B1I/B3I, 0.949 on
     Galileo E1/E5a. The last is nearly invisible in the narrow lane, so a Galileo edge is read in rho_w.
6. **The null.** The scores of every edge of the two valid simulator runs (`runs_irm/_rap_a22h_s_6` and
   `_rap_nbf_h_s_6`, 0 wrong held link-epochs), as the distribution of s in bins of n (5 to 7, 8 to 11, 12 to 19, 20
   to 39, 40 and more).
7. **The flag (provisional; bars come with the design's tests).** n of 5 or more; s above the null's 99.9 % quantile
   for that n; |m| of 0.2 cycle or more (|m_w| for Galileo); standing at 5 consecutive sampled epochs (8 minutes).

## 3. The questions (registered before computing)

- **Q2, the known cases.**
  - Day 130 BDS-3 only: the minutes after 55.5 at which DARW00AUS G03's score stands clear; n; the reconciling step.
  - Card SEN's runs (`runs_nom/_rap_sen_s3_a`; `_rap_brp_f129_a3_2`, keys off): which edge.
  - The clean G+C run of day 130 (`runs_bds/_rap_gcb6_f130_gc_6`): are its 11 stations beyond 0.2 behind small edges
    of the same kind.
- **Q3, with truth.** The wrongly started simulator run (`runs_varrate/_rap_vre1b_s_base_6`):
  - the edges the flag names;
  - the share of the audit's wrong held link-epochs that cross a flagged edge;
  - minutes from an edge's creation to its flag;
  - whether the flagged edges' own integers are wrong against truth (the link's audit marks while it was held).

  False flags on the two valid simulator runs: counted, and explained if not zero.
- **Q4, the audit.** The adopted reference on days 129, 130 and 132 (`runs_irm/_rap_a22h_f*_6`) and the five 24 h
  networks of 2026: flagged edges per 6 h, the stations behind each and how long each stands. And whether card HLA's
  six contradicted holds (GCGO00USA G32; SGOC00LKA G13, PARK00AUS G26, KOKV00USA G21 / G32; SOLO00SLB G27, SOLO00SLB
  E19) are chords or lie behind such an edge.
- **Q5, a response emulated.** If a flagged edge were stepped by its reconciling integers at the flag (or cut and
  decided again):
  - the crossing chords that would then pass the fraction limit (0.20);
  - on day 130, the GPS held share by hour;
  - on the simulator with truth, the wrong held link-epochs ended;
  - the cost on the sound runs.
- **Q6, a design note** of at most 15 lines, no build.

## 2026-11-23: results from existing traces (the statistic and flag as registered)

Tools `gates/tree_edge_test/tools/tet_score.py` (scores), `tet_flags.py` (null and flag) and `tet_emulate.py` (item
5). Outputs in `gates/tree_edge_test/out/` (`score_*.csv`, `flags_known_truth.txt`, `flags_audit.txt`,
`emulate_*.txt`).

**The null.** Valid simulator runs, every edge-epoch:
- GPS: s median 0.50 to 0.37 with n; 99.9 % quantile 1.000 (n 5 to 11), 0.933 (12 to 19), 0.850 (20 to 39), 0.729 (40
  and more).
- Galileo (wide lane): 1.000, 1.000, 0.889, 0.897, 0.700.
- At fewer than 12 crossing chords the registered flag cannot fire; that is a property of the rule as registered.

**Q2, the known cases.**
- **Day 130, BDS-3 only (`_rap_gcb6_f130_gc3_6`).**
  - DARW00AUS G03 is flagged from 92 to 162 min: median 135 crossing chords, common remainder -0.376 cycle, reconciling
    step one wide-lane cycle (k = -1).
  - Its score stands from about 64 min (m near -0.42 with 10 to 12 chords, then near -0.38 with 120 to 147 chords at a
    share up to 0.80). The flag needs 88 to 92 min, about 35 min after the edge was made (55.5 min).
  - The flag names 43 episodes in all, on the edges along the same tree path (SOLO00SLB G02/G03, CAS100ATA G04,
    DARW00AUS G04, MBAR00UGA G05/G06/G13, KRGG00ATF G06/G09, CUSV00THA G17/G02, and others), all at |m| 0.32 to 0.40
    with k = +-1. Their crossing sets overlap the edge's, so the flag marks the region and the strongest edge within it.
- **Card SEN's runs.** `runs_nom/_rap_sen_s3_a`: 0 flagged edges. `_rap_brp_f129_a3_2`: two Galileo episodes (DJIG00DJI
  E19 and E09, 74 to 84 min, |m_w| 0.34). The nine-station group is not behind a flagged edge by this statistic. Its
  fraction of 0.3 to 0.4 was read from the absolute column and is not a tree-edge split here.
- **The clean G+C run of day 130.** 0 flagged edges, so its 11 stations beyond 0.2 are not behind edges of this kind.
- **The free frame choice of 2026 day 146** (HOLB00CAN G06, `runs_nom/evseed_wrc1_n4` and `evleg_wrc1_Lr_n`): 0
  flagged edges in both runs. A pin rounded from a float moves the component by whole cycles, so no chord's remainder
  moves. DARW00AUS G03 moved them by a fraction.

**Q3, with truth.** The wrongly started simulator run (`runs_varrate/_rap_vre1b_s_base_6`; 191,172 wrong and 80,619
right held link-epochs):
- **0 flagged edges.** No edge-epoch with 12 or more chords has a GPS share above the null at |m| of 0.2 or more. The
  Galileo edges sit at m_w near 0 with s_w 1.0.
- Its wrong holds, whole groups one cycle off together, are integer shifts common to a group. Such a shift moves no
  chord's remainder, so a test of remainders cannot see them; the run therefore gives no flag, no crossing share and no
  time to flag. The limit is a property of every remainder test, not of the threshold.
- False flags on the two valid simulator runs: 0 and 0.

**Q4, the audit.**
- **Days 129, 130 and 132 (`runs_irm/_rap_a22h_f*_6`):** 0 flagged edges.
- **The five 2026 networks (`runs_nom/_rap_ad_n143` to `_n147`, 24 h):** 0, 3, 0, 0, 0. Day 144: KIT300UZB G17 at 1308
  to 1320 and 1342 to 1356 min, and BOR100POL G17 from 1372 to 1438 min (median 27 chords, m +0.36, k +1, one station
  behind).
- **Card HLA's six contradicted holds.** All are chords (held links, never tree edges), except SOLO00SLB G27, a tree
  edge for 27 epochs on day 132. None lies behind a flagged edge.

**Q5, a response emulated.** The strongest flagged edge (largest n x s) is stepped by k at every sampled epoch where a
flag stands. A crossing chord passes when its oriented narrow-lane remainder becomes 0.20 cycle or less. This is an
upper bound: odds, persistence and window still apply.
- **Day 130, BDS-3 only, GPS held by hour 2 to 6:** 40.8, 48.8, 50.5, 53.0, 57.6 % become at most 57.7, 79.5, 71.0,
  65.7, 59.2 %. The G+C run holds 80 to 82 %. The later hours gain less because the flags fade (n and s fall) while the
  edge still stands to 273.5 min.
- **On the simulator with truth:** nothing (no flag), so no wrong held link-epoch is ended.
- **On the sound runs:** no cost (no flag on the valid simulator runs or the three reference days). On 2026 day 144
  the step would add up to 758 link-epochs in hour 24 (78.7 to 85.2 %), unverified without truth.

## 2026-11-23: design note, a tree-edge test in the chain (no build)

1. **Where.** In the chain's own graph (`ar/ArcGraph`), which holds each family's tree and chords. A crossing chord is
   one whose tree path contains the edge (the walk to the common ancestor), so no new component search or tree walk
   is needed elsewhere.
2. **The statistic.** For each tree edge, the oriented signed remainders of the float chords that cross it: the
   narrow lane (ionosphere-free N1 with the wide lane rounded) for GPS and BeiDou, the wide lane for Galileo E1/E5a
   (where a wide-lane cycle moves the narrow lane by only 0.05 cycle). Read are n, the common remainder m and the
   share s within 0.1 cycle.
3. **The limit, in the statistic's own scale.** s above the null's 99.9 % quantile for its n (from the valid simulator
   runs), |m| of 0.2 cycle or more, standing 8 min. The bars come with the tests.
4. **What tells a hold kept as a pin from a pin rounded from a float.**
   - At the moment the edge is made: a held link entering the tree (`to_tree`, `known` = 1, carry kept at a step of
     0) against an uncertified re-host rounded from a float (`RehostUncertified`, `known` = 0).
   - Afterwards the score separates them: a rounded pin moves the component by whole cycles and no chord's remainder
     (0 flags on the day-146 pair). A wrong hold kept as a pin leaves a fraction across the edge.
   - The test acts only on the second kind, and among flagged edges on the one with the largest n x s.
5. **The response.** An existing chain event with a cause of its own (`tree_edge_split`): the edge is cut on both
   bands with an unknown step. The chain re-hosts the moved side, its carried entries and phase biases are re-opened
   (the cut path), and the link returns as a chord, refused for a window as card HLA's re-decided links are. A known
   step of k wide-lane cycles is faster but asserts a new integer, so the cut is the first form.
6. **Events and counters.** A `TREE_EDGE` event at the flag and at its clearing (edge, n, m, s, k, stations behind);
   run-end counters of edges flagged, cut and chords recovered.
7. **The key and the ledger.** `network.ring_fix.tree_edge_test` (off, flag or cut), default off and identical when
   off, with its ledger row (UNVALIDATED).
8. **Tests.**
   - Simulator: a wrong wide-lane integer planted on a held link at the moment it enters the tree (the `ring_fix_plant`
     kind at `to_tree`), with the flag, the cut and 0 wrong after.
   - The wrongly started run as a second bed, expected silent: it documents the limit.
   - Observed: day 130 BDS-3 only, the GPS held share within 2 points of the G+C run; days 129, 130 and 132 identical
     where nothing is flagged.
9. **The limit.** An integer shift common to a group (81 % of the truth run's wrong link-epochs) moves no remainder.
   It needs a frame-free comparison (card HLA's sign, or a second run), not this test.

## 2026-11-23: why the emulated gain on day 130 fades by hour (from the files)

Tool `gates/tree_edge_test/tools/tet_emulate2.py`, output `out/emulate2_f130_gc3.txt`. GPS links beyond the 0.20
fraction limit, in excess of the clean G+C run: 33.3, 31.8, 30.1 and 19.4 points of all links in hours 3 to 6 (44.3,
43.3, 39.5 and 31.0 % against 11.0, 11.5, 9.4 and 11.6 %).
1. **The fade is not a missing flag in hours 3 to 5 or a count taken only at the flag.** Flags stand at 30, 30 and 29
   of 30 sampled epochs, and each flagged epoch counts its own chords. The excess moves from the strongest edge onto
   several smaller edges of the 43 episodes (CUSV00THA, PARK00AUS, COCO00AUS, LCK400IND, with 20 to 66 chords), so one
   step covers 92, 64, 42 and 8 % of it.
2. **A second step at the same flag** (the next strongest edge whose chords are not the first's) adds 5.0, 5.6, 0.2 and
   0 points: 84.5, 76.6, 65.9 and 59.2 % against the single step's 79.5, 71.0, 65.7 and 59.2 %. DARW00AUS G03 alone,
   stepped at its flag and kept, gives 71.1, 57.9, 58.1 and 57.6 %; it leaves the tree at 273.5 min.
3. **In hour 6 the flags stand at 9 of 30 epochs while 19 points of excess remain.** The edges that carry it have too
   few chords, or too low a share, to clear the null. A cut would have to be repeated as the error moves along the tree
   with each re-host. The traces cannot say whether one cut at 92 min would have stopped that spread.

## 2026-11-23: the build ordered, and readings T1 to T5 registered before any run (the builder, chain line A)

The author answered "Yes, build it" (2026-11-23, shortly before 15:48) to "Build the backbone-link test for the network's
integers (default off)?"; the order is `gates/tree_edge_test/manager_ORDER_BUILD.md`. Builder: the chain session, branch
`chain/tree-edge-test-2026-11-23` from `int/2026-11-23` at fe17c22 with this card's branch merged first (119e5f6),
worktree `D:/GnssProcessorSupport/worktrees/chain_tet`. Reader of the day-130 case (T6): the GPS+BeiDou session.

**What is built.** Key `network.ring_fix.tree_edge_test`: `off` (default, identical), `flag` (measure only), `cut`.
- The score, in `ar/ArcGraph`, from the chain record of the epoch: for each pair family, the tree edges of its first band;
  a chord crosses an edge when the edge is a term of the chord's fundamental cycle in the record; the crossing chords are
  the family's links with a float that are neither held nor tree edges. Signed remainders as in section 2 (narrow lane
  for GPS and BeiDou, wide lane for Galileo), each oriented +1 when the chord's station is in the edge's child side (from
  the edge's sign in the cycle and which end is the child), n, m, s, the reconciling step k. Sampled at every fourth epoch
  from the first epoch the ring fix decides, as the emulation.
- The flag as registered in section 2 item 7, with the null's 99.9 % quantiles of section "results" frozen as constants
  (GPS and BeiDou narrow lane: 1.000, 1.000, 0.933, 0.850, 0.729 for n 5 to 7, 8 to 11, 12 to 19, 20 to 39, 40 and more;
  Galileo wide lane: 1.000, 1.000, 0.889, 0.897, 0.700; BeiDou takes the GPS column, the null having no BeiDou run):
  n 5 or more, s above the quantile, |m| (|m_w| on Galileo) 0.2 or more, at 5 consecutive sampled epochs.
- `flag`: a `TREE_EDGE` event at the flag and at its clearing (edge, n, m, s, k, stations behind), run-end counters;
  nothing else changes. `cut`: per family, at the flag, the flagged edge with the largest n x s is cut at the next
  election with cause `tree_edge_split` (the chain's deseat path: the edge loses its seat, the moved side is re-hosted
  with an unknown step and the cut path re-opens its carried entries and phase biases); the link returns as a chord,
  refused for the window; events at the cut and at the link's next decision; counters.
- Test tooling: `network.inject` kind `ring_fix_plant` with trigger `to_tree`, simulator only (it refuses to run without
  `network.ring_fix.truth_root`): at the epoch a held link enters the tree with its carry kept, its band-1 integer and
  band-1 carried entry move by the planted cycles (a wrong wide-lane integer that the carry does not contradict).

**Readings (bars fixed here, before the first run).**
- **T1.** With the key absent, the two reference files at 2 h (observed day 129 and the simulator with the start offset)
  identical in full to the same build's runs before the key, under `nom_td_gate.py --whole --mask-time`, after each stage.
  With the key at `flag`: products and every trace identical to off apart from the test's own events and log lines.
- **T2.** Simulator (m1, from 00:30:15, guard: first network epoch at second of week 261060 and 0 wrong held in the
  control), the plant at `to_tree` on a link with 12 or more crossing chords at its entry: the flag within 45 min of the
  edge being made; under `cut`, the cut at the flag; from 60 min after the cut the truth audit counts no wrong held
  link-epoch behind that edge (on the links whose fundamental cycles cross it), integers compared free of frames
  (`manager_integer_frames2.py`). A null leg (the same arm without the plant) has no flag and is identical to off. Held,
  right and wrong counts reported for the plant, cut and null legs.
- **T3.** The two reference files with the key at `cut`, 6 h: observed days 129, 130 and 132 and the simulator: no flag
  (the emulation's count: 0), so products and traces identical to off. A flag that appears is named and explained.
- **T4.** The broadcast arm `runs_nom/_rap_brp_f129_a3_2` (2 h, G+E): `flag` gives the emulation's two Galileo episodes
  (DJIG00DJI E19 and E09, 74 to 84 min); `cut`: the held share by family and hour and the built-in user against the key
  off, reported without a bar.
- **T5.** The wrongly started simulator setup (no start offset; existing run `runs_varrate/_rap_vre1b_s_base_6`), one 2 h
  run in `flag`, named as the wrong start: expected silent (whole-cycle shifts common to a group move no remainder); it
  documents the limit.
- **Stop rule.** If T1 fails, or T2 or T3 shows a wrong held integer that the key causes, the build stops and reports
  before anything else.

## 2026-11-23: three points added to the registration before the first run (the managing session's acceptance)

1. **The plant's step.** The plant moves band 1 (with its carried entry) by k cycles at `to_tree`: a wide-lane step of
   k, which moves the ionosphere-free N1 by k (1 + 3.529) = 4.529 k cycles on GPS L1/L2, so every crossing chord reads
   a common remainder of wrap(4.529 k) in magnitude: 0.47 for k = +1 or -1 (the day-130 class; T2 uses k = +1 or -1 and
   expects |m| near 0.47), but 0.06 for k = 2, nearly a whole-cycle frame. **The test is blind to k = 2** (and to any
   step whose remainder falls under the 0.2 bound); no run is made for it.
2. **The spacing of cuts.** Under `cut`, one cut per family at a sampled epoch (the flagged edge with the largest n x s),
   and every edge of that family restarts its standing count at the cut, so the next cut in the family needs a flag
   that stands its five sampled epochs again: the least time between two cuts in one family is four sampling intervals
   after the first sample that follows the cut, 8 to 10 minutes at a 30 s rate. The run-end report counts cuts per
   family and hour; every cut is an event with its time, edge, n, m and s. T6 is read on how many cuts it takes and
   whether they stop.
3. **The cost.** With the key at `flag` the run-end report gives the score's own time (it runs at every fourth epoch),
   read against the run's epoch wall in T1, so the two-rate work knows what it adds.

## 2026-11-23: T2's arms corrected before the first valid run, and a second plant (the builder, chain line A)

**A void first plant run.** The first two T2 runs (`runs_tet/_rap_tet2_plant_{flag,cut}_s`, engine `tet2`) never fired
their plant and ended with exit 1 (the injector's unfired event). Two faults of the test's tooling, none of the test:
the arms lacked `network.inject.enable` (the injector stays unarmed without it), and the plant's count of crossing
chords at the tree entry (`crossingChordsAt` in `RingFixHold.cpp`) built each chord's arc with the planted link's
satellite instead of the chord's own, so only chords of the edge's own satellite counted and 12 was never reached.
The count is corrected, with a unit test (`RingFixPlant.TreeEntryPlantCountsTheCrossingChordsOfEverySatellite`: 11
crossing chords of other satellites, no plant; 12, the plant), in engine `tet2b`. The tool is inert without the plant
event, so T3 to T5 stay on `tet2`; the T2 runs use `tet2b`.

**When a held GPS link enters the tree with 12 or more unheld crossing chords** (the clean simulator run
`_rap_tet3_off_s`, counted offline from its traces by `gates/tree_edge_test/build/entry_crossing.py`, which reads the
chords of the epoch before the entry): at 01:05, 01:09, 01:15:30 (two), 01:23, 03:45:30, 03:53, 05:51, 05:52:30, 06:19:30
and 06:27; 152 of the 185 entries have fewer than 5. In a network that holds most of its links, few float chords cross
a tree edge, and an edge under 12 cannot be flagged at all (the null's quantile is 1 below 12).

**The T2 arms as run** (the managing session accepted the changes, and added the second pair, before any valid run):
the plant from 263700 (01:15, 44 minutes after the first epoch, in the settling network), 6 h runs:
`_rap_tet2b_plant_{flag,cut}_s`; the same form from 272700 (03:45, the settled network):
`_rap_tet2b_plant2_{flag,cut}_s`. Each reads the epochs from the plant to the flag and to the cut, the score at the flag
and the truth count from 60 minutes after the cut; if the two pairs differ, by how much.

## 2026-12-07, 23:53: why 2026 day 146 settled late, what this test sees of it, and where its readings are

Two desk studies without runs, on the GPS-only networks of 2026 days 143 to 147 and 153 to 155 (`C:/GnssProcessorSupport/runs_b8/_rap_BA8N_n<day>_6`):
`NET146_LATE_SETTLE.md` and `TET_DAY146_DESK.md` in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`. The code was read at 46ef35a.

### Why the network of day 146 settled late

**One tree link, BOR1 to G10, was wrong by a third of a cycle (3.6 cm), with nearly half the network below it.**

- **The link.** BOR1 is the root of the GPS tree. Below its link to G10 hang 13 of the 32 satellites and 25 of the 55 stations, with G10 at
  only 15 to 19 degrees. The same holds on days 143, 144, 145 and 147.
- **The error.** The 140 to 160 links across it shared an offset of about 0.34 cycle. The gate allows 0.20, and none was held, so the
  network settled as two groups. Only the larger is flagged.
- **The end.** At minute 47.0 G10 sank below 15 degrees at BOR1 and the tree was hung from another link. The offset fell from 0.34 to 0.06 at
  that epoch. The first link across was held at 61.5 and the satellites were flagged at 66.5. The 5 h users had started at minute 60.

| | 143 | 144 | 145 | **146** | 147 |
|---|---|---|---|---|---|
| common offset of the links across, minute 35 (cycle) | +0.01 | +0.03 | +0.12 | **+0.33** | -0.10 |
| held across, just before the link went | 116 | 124 | 75 | **0** | 44 |
| the link went at minute | 59.0 | 55.0 | 51.0 | **47.0** | 43.0 |

**How much it explains.** 15 satellites were flagged after minute 60, and 14 of them share this cause. Over three hours the delay is 662
unsettled satellite-minutes more than on the middle usual day. A desk copy of the ring fix gets back 387 of them (58 %, a lower bound)
with that link made right. GUAM to G04, which kept G04 marked until minute 160, explains another 97 (15 %).

**What put 3.6 cm into the link cannot be told.** It was no slip and not the satellite, and there is no sign of the zenith delay. A slope of the
air at BOR1 would fit, but that is four unknowns on eight or nine links. It may be chance. Not supported as causes of the delay: the
rough ionosphere in the north, late floats, a missing station, the order of the rings, a product.

### What this test sees of it

**It raises no flag on day 146.** It asks that the links across be off in the mean and that they agree.

- **They are off:** by 0.26 to 0.41 cycle from minute 10 on, where 0.2 is asked.
- **They do not agree:** 27 to 43 % lie within a tenth of a cycle of their mean, where 73 % is asked, because each also carries the errors of the
  other tree links on its way. A lower bar would not help: on the four sound days the same link shows 21 to 67 %.
- **GUAM to G04 cannot be flagged.** It has 5 to 11 links across, and the test needs 12.

**Elsewhere it flags two links, both on day 153:** SEYG to G19 at minute 56.0, which did stand 0.38 cycle off until it went at 65.0, and SEYG to G05
at 60.0. There is no other flag on the eight days of 6 h and none in the GPS-only simulator, so no false one.

**No run was made** (the managing session): with "flag" or "cut" the network of day 146 would repeat its baseline.

**A caution for any later cut:** it bars the cut link's integers for an hour as wrong. An error like that of BOR1 to G10 leaves them right.

### Where the readings T1 to T3 are

**In the copy of this card on `chain/tree-edge-phase-2026-11-24` (0c63ecd), which was never merged.** This is that copy's word; its run folders
were cleared on 2026-11-30.

1. **T1 and T3 held:** identical when off, and no flag on 2024 days 129, 130 and 132 nor in the simulator.
2. **T2, the main reading, was missed:** two wrong tree links were planted in the simulator, and neither was flagged.
3. **A second form,** which scores the link's own phase, flagged every plant after 12 minutes. But of the five plants two links were decided wrong
   again after the cut, and the work stopped there.

**On the Oregon bed** (card [ORG2](../../refound/ORG2_oregon_bed_24h_first_hold_2026-12-05.md), 2026-12-05, sections of 09:52 and 10:05) "cut" made 17
cuts in 160 minutes, following LFLO00USA from link to link. The cut links came back to the integers they had, so those were not wrong.
The managing session closed the test for that step.

**Added 2026-12-08, 00:52: how the tree came to hang from that link, and whether a plain rule would choose better.** A desk study without runs,
`TREE_CHOICE.md` in the same folder. Its lines were written first (`TREE_CHOICE_SPEC.md`).

- **How it chooses:** neither the elevation nor the sigma enters. The root is the station with the most satellites, a tie going by name.
  It takes all its satellites, and each of them, by number, all the stations that see it, in the order of the list. BOR1 is the root by
  the alphabet, and G10 is its lowest number.
- **A rule for the one link is not supported.** The highest link and the one with the smallest sigma both leave 5 satellites unsettled after
  minute 60 on day 146, not 15. But 204 of the 221 links across would leave 7 or fewer: the one in place was bad luck.
- **The whole tree from the highest links is supported at minute 10, and thinly at minute 20.** Read by the share of the other links that lie
  within 0.20 cycle of an integer, days 143 to 147 and 153 to 155:

| | minute 10 | minute 20 |
|---|---|---|
| the run's tree | 36 to 53 % | 40 to 68 % |
| today's rule in the desk copy | 38 to 52 % | 40 to 72 % |
| highest first | 46 to 63 %, better on all eight days | 62 to 75 %, better on seven; day 155 is 2 points lower than the run's, 6 than the copy's (5 allowed) |

- **Its price:** a loop runs through 7 to 11 tree links instead of 4, and 8 to 19 tree links have 100 or more links across instead of 2 or 3. The
  desk copy cannot say when the satellites would be flagged, nor whether the holds would be right.
- **It needs a new key and a build.** `network.phase_datum_eq34_longevity_election` (off) is not it: that key only sorts the links each node
  offers, the tree stays shallow, and the copy finds it no better than today's on seven of the eight days.

Nothing is built or run. The other cure, a shorter wait after a change of the tree, is in card [RFT](RFT-RING-FIX-TIME-KEYS.md).

## Results, 2026-12-27: two wrong tree edges planted in today's network (simulator)

Asked by the full-network program before any BeiDou integer is held on an observed day: which of today's armed tests ends a wrong GPS link in the tree? Plant `ring_fix_plant`, mode `to_tree`: the held band-1 integer, its carried entry and the pin move by one cycle. Rerun F's simulator row with the event alone, engine m1227r51; runs `runs_gec/_rap_PT1_sim_6`, `_rap_PT2_sim_6`, 90 minutes from each plant. Forecast, reader and outputs: `gates/full_network_1227/beidou/treelink/`.

| | PT1, settling network | PT2, settled network |
|---|---|---|
| link, time | S03000SIM G28, 01:05 | S19000SIM G01, 03:45:30 |
| wrong held link-epochs by the truth audit | 5, over after 1 minute | 2,798, over after 28 minutes |
| what ended it | the station test: suspect in the same epoch, out after 60 s | the ring fix's own check of held links: 9 releases at this station in 2 to 29 minutes (6 by residual, 3 by sign) |
| integers of the other stations against the control | none wrong | **none changed at any epoch** |
| GPS held share less control | -5 to -14 points for 40 minutes | at most -1.9 points, back within 1 after 70 minutes |
| built-in receiver less control | +31 and +49 mm in the half hours 2 and 3, +8 mm after | within 3 mm |

- **In the settled network the tests release the right links and keep the wrong one.** The planted edge stays in the tree; the station's other GPS links contradict it and are released one by one. From 04:15 to 04:55 the station holds no GPS link. Then they come back as one consistent set, which is right by truth.
- **Most of the 2,798 are a matter of the audit's frame.** They are links of other stations whose integers never changed; the audit's frame ran through the planted edge.
- **In the settling network the good station stayed out** to the end of the run, 89 minutes later: its return test never passed.
- **Forecast:** missed on the number of wrong link-epochs of PT2 (under 1,500; November 3,219), on PT1 being the worse, on the planted link's release within 10 minutes (PT2), on no station out (PT1) and on the receiver (PT1).
- **What the plant cannot show:** it moves the integer at one epoch, and the post-fit test sees that jump at once. The link of 2024 day 130 was wrong from the start, without a jump. Whether today's tests find such a link is still open.

The tree-edge test of this card was off in both runs.

## 2026-12-27: a wrong edge without a jump, on an observed day, and what reads it

SYOG00ATA G30, 2026 day 146, in the first run with BeiDou's integers (card [GCB part 3](GCB-GPS-BEIDOU-REFERENCE-part3.md)): decided one narrow-lane cycle off at 00:56, in the tree from 01:22 to the end of the run, never released. The sign test released the links that disagreed with it, and from 02:19 on all GPS links of the station lay one cycle lower together. Desk reading, page `gates/full_network_1227/beidou/treelink/WRONG_EDGE.md`.

- **The armed sign test was eight minutes short.** It needs 34 minutes of holding; G30 entered the tree after 26, its statistic at 13 against the limit of 5, and a link in the tree is read by no armed test. On today's settings 30 to 39 % of the entries come before the 34 minutes.
- **This card's test cannot see it:** a whole narrow-lane cycle moves no remainder.
- **Asking the sign test at the entry** would have stopped G30 and 0 to 3 entries in each of ten field runs on today's settings (0 on the simulator, two systems and GPS alone). It cannot see MAJU00MHL G06 (day 147, GPS alone), which entered 30 seconds after its decision.
- **Reading the edge after its entry** (third form of the branch `chain/tree-edge-phase-2026-11-24`, not built, limit 15) names G30, MAJU00MHL G06 and the planted S19000SIM G01, each 33 minutes after the entry, up to three further edges in a field run and none on the clean simulator. Its limit was chosen on cases.

What was built from it: the next section.

## 2026-12-27: the sign test asked at the entry (`network.ring_fix.entry_sign`), built, set aside

**The form.** When the chain's tree needs a new link, a held link whose sign statistic stands past the release's limit (5, from the first epoch of the run, with its 48 rows) is taken only when no other held link reaches the vertex. A link passed over stays held and the sign release goes on counting on it. No number of its own. Events RINGFIX `entry_passed` and `entry_last`, counters and the first links at the run's end. It acts before the election (`chainHeldArcs`, `arcgraph::kHeldArcLast`).

**Why not a release at the entry, as first ordered.** The count of what the form would have met in the ten field runs of rerun G (days 143 to 147, two systems and GPS alone): 13 entries. In the tree, without the key, 12 of these links kept a residual of their own within 1.4 mm (narrow-lane form, means of 30 minutes; the wrong G30: 4.2 mm); the thirteenth was there for five minutes only. URUM00CHN G12 was decided again later at the same integers, in both of its runs. A release would have thrown out right links and barred their integers for an hour.

| Run | Links past the limit at their entry |
|---|---|
| day 143 | none, none (two systems, GPS alone) |
| day 144 | KOKV E06; none |
| day 145 | URUM G12, SVTL G25; the same two |
| day 146 | GUAM E07, SVTL G25, COCO G24; SGOC G30, COCO G24, SVTL G25 |
| day 147 | MAJU G09; GUAM G17 |
| simulator | none; none |

Forecast, frozen before the build, and the short proof runs: `gates/full_network_1227/entry_sign/FORECAST.md`. Its weak place: where several links of a station are wrong together, one that agrees with the wrong frame shows no residual and is not doubted. It cannot see a link that enters right after its decision.

### Result, the same day: it does not mend its case; set aside, not merged

Branch `net/entry-sign-2026-12-27` (93bfbc0, 253 of 253 named unit cases). Page `gates/full_network_1227/entry_sign/RESULT.md`.

| Run | Read |
|---|---|
| key off, day 146, one hour | every line of rerun G's |
| key on, simulator, two hours | every line of rerun G's; 0 wrong of 115,577; none passed over |
| key on, step E's old settings | G30 passed over at 01:22 and released at 01:30. **G16, one cycle off too but without a residual, entered in its place in the same epoch,** G15 after it; the wrong state lasted to 02:45:30, without the key to 02:19 |
| key on, day 146, today's settings | GUAM00GUM E07, a right link, passed over at 01:59:30 and then released by the sign test, whose count it completed outside the tree; Galileo's held share -0.43 point in hour 3; no integer different |

- **Why:** where several links of a station are wrong together, the edge that enters defines the frame, and a wrong link that agrees with it shows no residual. No test of one link can tell the halves of a split station apart. Reading the edge after its entry would name G15 here, not G16.
- **What stands out is the station:** 12 sign releases at SYOG00ATA within 90 minutes, at most 8 at any station in eleven field runs on today's settings; and the count of refused links that verdict-up proposes in place of rule K asks for the station 20 minutes before the first wrong edge.
