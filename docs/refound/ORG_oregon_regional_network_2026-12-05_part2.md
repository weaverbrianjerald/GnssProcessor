# ORG part 2: the root offset, the frame rule and the 24 h network (card ORG, from 2026-12-05 09:20)

**STATUS**

- **id:** ORG-part2
- **topic:** network-vehicle
- **status:** open
- **summary:** The results of card ORG from 2026-12-05 09:20 on, in a file of their own because the card's file reached the 60 KB bar. The managing session's acceptance of the A1 reading (a root value set at a re-host from an unfixed station's float carries a fraction to every link of the satellite) and its correction from arms A1 to A3; the root offset reading from disk (the common fraction by hour against a null, the root station's state at the declaration, the code that sets and keeps the root value, two remedies with their falsification on the runs on disk); the frame rule of the frame check; the 24 h network of day 316, prepared and held; the open list.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed; no build.
- **code:** none. Code read at e7ccb60 (`int/2026-12-01`): `src/core/network/solve/ChainDatum.cpp`, `ChainFrame.cpp`, `src/core/network/ar/ArcGraph.cpp`, `include/network/ar/RingFix.hpp`.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n14{3,4,5,6,7}_6` (E26), `D:/GnssProcessorSupport/runs_orgn/_rap_org{A,A1,A2,A3}_n316_6`; prepared, not run: `D:/GnssProcessorSupport/runs_orgn/_rap_orgN_n316_24`. Scripts and tables: `D:/GnssProcessorSupport/gates/orgn_step1/` (`root_reading.py`, `root_alt.py`, `make_arm24.py`, `tet/`).
- **source:** [ORG](ORG_oregon_regional_network_2026-12-05.md) (arms A to A3, reads (a) to (e), the cause tables); the managing session's ruling received 09:09 (the A1 reading accepted, item 2 the root offset reading, item 3 the 24 h network, item 4 the open list) and its frame note of the same morning.

**Outcome.** A common narrow-lane fraction after hour 1 appears on 9 of 202 satellite-hours of station-rooted satellites against 1 of 172 on the null satellites. Both persistent cases (arm A G12 at LFLO00USA, E26 day 146 G04 at CUSV00THA) were declared with no station seeing the satellite holding any link, so the prevention rule had no candidate there and is falsified on disk. Card TET's existing tree-edge flag, read offline, flags arm A's G12 for 296 minutes and nothing on E26 day 146. The 24 h network is prepared and held: A2 shows a common fraction in hour 2.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-05 09:20: the A1 reading accepted, with its correction

The managing session (ruling received 09:09, R): "MY MECHANISM WAS WRONG (no slip re-seed) and yours is the reading
of record until tested: the root value set at the rehost from an unfixed station's float carries a fraction, every link
inherits it, nothing heals it, and the stated sigma says 0.03 while it is 0.37 wrong."

The reading of record, with the correction from arms A1 to A3 and the E26 networks (C, card ORG reads of A1 to A3 and
section (b) below): the fraction is removed by the satellite's first hold, at whichever station. In A1, A2 and A3 a
first link of G12 was decided at a fraction of 0.19 to 0.20 and G12 was held from then on; in arm A, with LFLO00USA in
the bed, no first hold came and the fraction stood for the whole run. "Nothing heals it" holds for the root edge's
value (no rule moves it, item (c)); it does not hold for the satellite's frame, which a hold moves.

## 2026-12-05 09:20: the root offset reading (computed, from disk)

Script `root_reading.py` (outputs `root_reading_frac.csv`, `root_reading_state.csv`, `root_reading.txt`) and
`root_alt.py` (`root_alt.csv`). Runs: the five E26 networks `_rap_sfc_n143_6` to `_rap_sfc_n147_6` and arms A, A1, A2,
A3 of day 316. A station-rooted satellite: a `CHAIN declared_keys` event on L1C whose `root` is a station of the run.
Null: per run the four satellites never station-rooted with the most ring-fix rows.

### (a) The network-common fraction by hour

Per satellite and hour: the per-station median of the signed narrow-lane fraction (`frac_if`, wrapped to [-0.5, 0.5),
rows held, decided or refused), then the median over stations, its spread (1.4826 x MAD over stations) and the number
of stations; common = |median| > 0.05 and |median| > 3 x spread / sqrt(n). Beside it the satellite's held share.

- Hour 1: every satellite of every run is common, null satellites included (null median |fraction| 0.114, station-rooted
  0.188). Hour 1 is ignition and is not read further.
- Hours 2 to 6, null satellites: 1 common of 172 satellite-hours (A3 G13, hour 2, 0.112, spread 0.065, held 42.6 %).
- Hours 2 to 6, station-rooted satellites: 9 common of 202 satellite-hours:

| run | sat | hour | stations | median | spread | held % |
|---|---|---|---|---|---|---|
| `sfc_n146` | G04 | 2 | 10 | 0.442 | 0.022 | 0.0 |
| `sfc_n146` | G04 | 3 | 11 | 0.281 | 0.053 | 9.1 |
| `orgA` | G12 | 2 to 6 | 50 | 0.324, 0.305, 0.361, 0.388, 0.379 | 0.041 to 0.008 | 0.0 |
| `orgA2` | G12 | 2 | 46 | 0.134 | 0.062 | 47.8 |
| `orgA3` | G12 | 2 | 43 | 0.327 | 0.048 | 0.0 |

A2's hour-2 median mixes the time before G12's first hold (at -0.32 from 62 to 86 min, card TET's score below) with
the time after it.

### (b) The root station's state at the declaration

At the last epoch before each station-root declaration (40 declarations on E26, 6 on day 316): the root station's held
links, the stations seeing the satellite and how many of them held any link, and the outcome.

- Roots holding no link at the declaration: KOKV00USA (day 143), CUSV00THA (4 on day 145, 5 on day 146, 5 on day 147),
  PALM00ATA (day 146), LFLO00USA (A), CHZZ00USA (A, A1), ONAB00USA (A1, A2, A3). Their satellites' first hold came 15 to
  136 minutes later, or never (LFLO00USA), except CHZZ00USA G15 (hour 2, first hold at once, in A and A1).
- Roots holding 1 to 7 links (HOLB00CAN, MBAR00UGA, GAMB00PYF, STJO00CAN, SEYG00SYC, SOLO00SLB, PALM00ATA on day 145):
  first hold 0 to 20 minutes later; no common hour after hour 1.
- The confound: the zero-held roots are almost all declared in hour 1 (network held links at the epoch 0 to 60, against
  84 to 338 for the holding roots), when every satellite is common.
- Whether a holding station was available (`root_alt.csv`): for arm A's G12 at LFLO00USA, 4 stations saw G12 and none
  held a link; for day 146's G04 at CUSV00THA, 10 saw G04 and none held a link. For A1, A2 and A3's G12 at ONAB00USA,
  4, 5 and 3 stations seeing G12 held links (most-held KFRC00USA with 4 in A1 and A2, WMSG00USA with 1 in A3); their
  first holds came 37.5, 43.0 and 81.0 minutes after the declaration.

"Root station holds nothing" separates the two persistent cases from the holding roots, but not from the eighteen
other zero-held roots of hour 1, whose satellites were held 15 to 81 minutes later.

### (c) From the code: where the root value is set, which rule picks the root link, what can move it

Code at e7ccb60.

1. **The event's root.** `declared_keys` rows are written by `chainFrameReleaseEvents` (`ChainFrame.cpp`, about line
   797): one per satellite of the moved side of a cut release, `root` the released vertex. A station root means the
   station's parent edge was cut and re-hosted; the declared satellites hang below that station in the new tree.
2. **Where the value is set.** The pin target of every tree edge is drafted by `draftPinTarget` (`ChainDatum.cpp`,
   about line 1330): with `network.phase_datum_eq34_pin_round` (default true, not set in the arms) and an incumbent
   anchor, the target is lambda x round(carry / lambda) per band, the carry being the new host arc's leveling carry
   (`value_abs`). With `phase_datum_eq34_seed_round` false (the arms) a cold host's target stays 0. The re-host row
   (`applyRehostRow`, about line 1803) keeps that target and releases the edge with an unknown step: the satellites of
   the moved side are re-referenced (their satellite phase-bias priors marginalized), the receiver phase-bias carries of
   its receivers dropped and the leveling carries touching it erased. The one exception
   (`network.ring_fix.rehost_keep_carry`, true in the arms; `keepOnHeldInteger`, about line 1762): a new edge on a held
   link whose carry sits on the held integer within 1e-4 cycle is kept at step 0. On an unfixed host the edge is pinned
   at the rounding of a float on each band, and the satellite phase bias and the root station's receiver phase bias
   re-converge around that pin.
3. **Which rule picks the root link.** `planChainComponent` and `arcgraph::growChainForest` (`ArcGraph.cpp`): the
   datum receiver of the component (`electDatumReceiver`: configured station, else the vote of the satellites'
   remembered roots, else the constellation's remembered datum receiver, else the highest coverage, ties by name); then
   the incumbent queue drains first (an edge keeps its seat while its arc lives); then a new edge for an unattached
   vertex: a held arc first (`network.ring_fix.held_first`, true in the arms; `chainHeldStep`), else the walk's own
   order. In the arms `phase_datum_eq34_longevity_election` and `ring_fix.held_first_by_life` are off and
   `eq34_anchor_min_arc_ep` is 0, so the walk's own order is the legacy satellite-name and station-index order, with a
   slipped arc refused in the first pass. Nothing in the rule asks whether the new parent station holds an integer.
4. **What can move the root value afterwards.** Nothing re-drafts the root edge's integer while it keeps its seat: each
   epoch's pin-to-round target is the rounding of a carry hard-pinned at that same integer, and on the same host the
   step is the target difference, 0. It changes only through another chain event on that edge (a re-host, a slip
   release, a returning row, a root handover or, with `network.ring_fix.tree_edge_test` "cut", a cut). The satellite's
   frame is moved by a hold: a held link's integer constrains the satellite phase bias and the receiver phase biases,
   which are free states of the solve, and that is the observed healing of (a) and (b).

### (d) Two remedies, as statistic, null and level, with the events at both edges

**Prevention: root only at a station holding an integer link.**
- Rule: a new tree edge for a vertex is taken at a station holding at least one integer link (held, not latched,
  monitor not tripped), the most-held station first; when none qualifies, the walk's present order, with the edge
  marked unanchored (a counter and a token in the `declared_keys` row).
- Statistic and level: a count, no noise model; level at least one held link.
- Decoupling edge: the release of the old edge (the existing cut release and `declared_keys` rows). Re-coupling edge:
  the first hold of a link at the unanchored root station, or the first holding station seeing the satellite; there the
  satellite's common fraction is re-tested (the detection statistic below) and, if it stands, the detection response
  runs.
- Needs: a per-station held count in the walk's candidate order (`chainHeldArcs` already lists held arcs); a key,
  default off, with its ledger row; counters.
- Falsification on disk (C, `root_alt.csv`): it fails for both persistent cases. At arm A's G12 declaration no station
  seeing G12 held a link (0 of 4), and at day 146's G04 declaration 0 of 10. The rule would have fallen back to the
  present order in both. Where it had candidates (A1, A2, A3 ONAB00USA G12) the first hold came anyway in 37 to 81
  minutes. On the runs on disk it acts only where the fraction heals without it.

**Detection with response: the fraction common to the stations of a tree edge, tested against zero.**
- This exists as card TET's tree-edge test ([TET](../cards/network-vehicle/TET-TREE-EDGE-TEST.md),
  `network.ring_fix.tree_edge_test`, ledger UNVALIDATED, default off, present in the m1205r10 engine). Statistic: per
  tree edge of the pair family's first band, the oriented signed narrow-lane remainders of the float chords whose cycle
  crosses it, their circular mean m and the share s within 0.1 cycle of m. Null: s by chord count from the two valid
  simulator runs, frozen. Level: s above the null's 99.9 % quantile for n, n at least 5, |m| at least 0.2 cycle,
  standing 5 sampled epochs (every fourth epoch). Response ("cut"): the flagged edge with the largest n x s is cut at
  the next election through the chain's slip row (cause `tree_edge_split`), its carried entries re-open, its integers
  are barred 60 minutes and the link returns as a chord; the moved side is re-hosted by the walk (held arcs first).
  Both edges are events: `TREE_EDGE` at the flag and at its clearing; the cut release and `declared_keys` rows at the
  re-coupling, which mark the moved satellites on the wire.
- The managing session's form (the common fraction of N stations tested against zero with its own standard error,
  the response re-anchoring the root by that fraction): the per-satellite median of (a) with the standard error of a
  median, 1.2533 x spread / sqrt(n). A re-anchor by a fractional amount would put a non-integer pin target on the root
  edge; the cut of TET re-pins at an integer on a new host instead.
- Read offline on the runs on disk (C, TET's own scorer and registered flag, `tet_score.py --systems G` and
  `tet_flags.py flag`, outputs `orgn_step1/tet/score_*.csv` and `flags_*.txt`):

| run | flagged episodes (edge station, satellite: minutes, m) |
|---|---|
| `orgA` | LFLO00USA G12: 62 to 358, -0.368; LFLO00USA G14: 62 to 88, -0.375; LFLO00USA G06: 90 to 298, -0.348; BASQ00USA G21: 226 to 240, -0.317; ARLN00USA G29 and LFLO00USA G29: 300 to 358, -0.366 and -0.375 |
| `orgA1` | ONAB00USA G12: 60 to 84, -0.313; ONAB00USA G14: 62 to 84, -0.309 |
| `orgA2` | ONAB00USA G12: 62 to 86, -0.322; ONAB00USA G14: 64 to 86, -0.319 |
| `orgA3` | ONAB00USA G12: 58 to 128, -0.312; ONAB00USA G14 (two episodes), G13 at ONAB00USA and ARLN00USA, ARLN00USA G06: 70 to 128, 0.25 to 0.38 in size |
| `sfc_n146` | none |

  The flag sees arm A's G12 for 296 minutes and the short ONAB00USA episodes before G12's first hold; no crossing held
  link of any flagged edge is wrong or right by audit (no truth on field data). It does not flag day 146's G04 at
  CUSV00THA (hours 2 and 3 at 0.44 and 0.28 by (a)). Card TET's audit of the 2026 networks flagged nothing on four of
  five days and three short episodes on day 144.
- Needs: nothing built; a run of arm A with `network.ring_fix.tree_edge_test` "flag" (identity with the arm expected,
  `TREE_EDGE` events) and one with "cut" would test the online flag and the response. The cut needs the chain's slip
  row, which the arms carry (`phase_datum_eq34_event_rows` includes `slip`).
- Falsification on disk and by those runs: the offline flag must not fire on the null satellites of hours 2 to 6 nor on
  E26 (it does not on day 146, and card TET reports the other days); under "cut", arm A's G12 must be held within about
  an hour of the cut with no new common fraction elsewhere, and the marks the cuts add (one per cut, every moved
  satellite) must be counted against A2's 29. Arm A's flags at LFLO00USA on G14, G06 and G29 say the cut would also act
  on LFLO00USA's other edges, which is the station left out of A2 for a named file cause.

The choice goes to the author through the managing session; nothing is built or run before it.

## 2026-12-05 09:20: the frame check, the frame rule (correction)

The frame check's sentence "the vertical differences have opposite signs" compares frames that differ (R, the managing
session's frame note): the engine's state is the antenna reference point, the GipsyX solution the monument. Reduced to
one point, Up is -6.0 mm at SPRA (dH 0) and -6.1 mm at P063 (dH 8.3 mm). Over twelve 24 h runs (`_zwdT316_*`, the
managing session's `manager_tools\orgn_frame_check.py 316 _zwdT ...`) the mean is +2.6 / +2.1 / -3.1 mm in E / N / U,
sd 1.5 / 0.6 / 4.4 mm. MDMT and CABL carry 8 cm of antenna height. The network arms are right as built:
`network.station_marker_to_arp` is on and MDMT is moved in `network_stations.csv`. The frame check's verdict (passed)
stands.

## 2026-12-05 09:20: the 24 h network of day 316, prepared and held

`make_arm24.py` built `D:/GnssProcessorSupport/runs_orgn/_rap_orgN_n316_24/arm.json` from A2's file (47 stations).
Keys changed against A2 (C, `arm_orgN_n316_24_keydiff.txt`): `processing.max_duration_s` and `network.max_duration_s`
21600 to 86400, and `network.product_output_path`. Gate command (priority 05, `--n 1`, 4 threads):
`cmds_orgN_n316_24_PREPARED.txt`. Not submitted: the ruling's condition was "A2 shows no satellite with a network-common
fraction above its noise", and A2's G12 is common in hour 2 (0.134 over the hour, -0.32 from 62 to 86 minutes). It is
the mechanism already accepted, cleared by G12's first hold at 43 minutes, but it is a common fraction above its noise,
so the run waits for the managing session's word.

## 2026-12-05 09:20: the open list

1. The built-in user's clock-only path (`reactToDatumChange_`, clock_only scope) has never run on E26.
2. One station's gross line of sight marks the satellite for every user (A2: CHZZ00USA 8 marks, LCS200USA 2).
3. 18 of A2's 29 marks are lowest-id pivot handovers (`sticky_pivot` on, `pivot_election` off); the user rows of arm B
   will measure their cost.
4. The replacement of the held-out user OAKR00USA (P15400USA or CHEM00USA) is with the managing session.

## 2026-12-05 09:35: correction to (a), the fraction's sign

The reader of (a), `root_reading.py`, took `frac_if` from the trace as the signed fraction. The trace's `frac_if` is
|n_if - n1|, so the medians of (a) are medians of the absolute fraction. Recomputed signed, f = wrap(n_if - n1)
(`root_reading_signed.py`, outputs `root_reading_signed_frac.csv`, `root_reading_signed.txt`):
- Hours 2 to 6: null satellites 0 common of 172 satellite-hours (absolute: 1); station-rooted 9 of 202, the same nine
  with the same values, except day 146's G04, which is +0.382 in hour 2 and -0.277 in hour 3 (absolute: 0.442 and
  0.281): its fraction changes sign, it is not one offset.
- Hour 1: 3 of 32 null satellite-hours and 12 of 42 station-rooted ones are common. The sentence "every satellite of
  every run is common, null satellites included" was an artifact of the absolute value and is withdrawn.
Items (b) to (d) read no sign and stand; card TET's scorer reads the signed fraction.
