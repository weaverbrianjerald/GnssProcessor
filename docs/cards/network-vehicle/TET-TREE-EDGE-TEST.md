# TET: a tree edge of the chain tested against the chords that cross it

**STATUS**

- **id:** TET
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-23 on the managing session's order (`gates/tree_edge_test/manager_ORDER.md`) after card GCB part 3 traced 2024 day 130 with GPS + BDS-3: one hold (DARW00AUS G03) became a tree edge of the chain and split the network's GPS links into two frames for 3.6 h, and nothing tests a tree edge. Measurement from existing traces only: a statistic of a tree edge against its crossing chords with its null, the known cases, a simulator run with truth, an audit of the reference days and the 2026 networks, an emulated response and a design note. No build.
- **dates:** 2026-11-23.
- **code:** none (existing traces). Branch `qc/tree-edge-test-2026-11-23` from `int/2026-11-23` (`bfbb172`), worktree `D:/GnssProcessorSupport/worktrees/tree_edge`.
- **run dirs (read only):** `runs_bds/_rap_gcb6_f130_{gc3,gc}_6`, `runs_nom/_rap_sen_s3_a`, `runs_nom/_rap_brp_f129_a3_2`, `runs_varrate/_rap_vre1b_s_base_6`, `runs_irm/_rap_{a22h,nbf_h}_s_6`, `runs_irm/_rap_a22h_f{129,130,132}_6`, the five 24 h networks of 2026. Tools and outputs: `D:/GnssProcessorSupport/gates/tree_edge_test/` (`tools/`, `out/`, `REPORT_0.md`).
- **source:** the managing session's order of 2026-11-23 (13:43) on the author's words of that morning ("Continue working, prioritize the most meaningful improvements first"); card GCB part 3 (`docs/cards/network-vehicle/GCB-GPS-BEIDOU-REFERENCE-part3.md` on branch `net/gps-beidou-2026-11-22`, `bd08ea8`).

**Outcome.** Pre-registered; the statistic, its null, the flag rule and the questions are fixed below before any is computed. Results follow under dated headings.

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
