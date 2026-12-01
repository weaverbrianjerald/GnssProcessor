# GFB: the slip-flag burst of 2026 day 146, real cycle slips or the detectors on a fast ionosphere

**STATUS**

- **id:** GFB
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the GPS-only base of card GOR (E26 standard). Day 146's slow first two hours come with a burst of slip flags at five high-latitude stations (REYK00ISL, SYOG00ATA, CHUR00CAN, CAS100ATA, SCTB00ATA; about 390 in hours 1 and 2, almost all from the arc-scoped geometry-free jump trigger), and slip re-levels cost about 1.9 points of held share in hours 3 to 6 on all days. Question: how many flags mark a real cycle slip? A reading of runs on disk and two 2 h counterfactual arms; nothing built, no repair proposed.
- **dates in the text:** 2026-12-01
- **knobs / posture:** none changed by this card; the counterfactual arms set `network.cycle_slip.gf_arc_jump` false (a measurement, not a candidate).
- **code:** none. Card on branch `qc/gf-burst-2026-12-01` from `int/2026-11-30` (`8a645bb`).
- **run dirs:** baseline networks `D:/GnssProcessorSupport/runs_gps/_rap_rft_ctl_n146_6` and `_rap_rft_ctl_n144_6` (E26 bases, engine `gnss_processor_rft1201.exe`, identical to `int1130` with the defaults, card RFT bar (a); the slip-flag events of the day-146 run are byte-identical to those of `_rap_e26c0_n146`, the run the order names); counterfactual arms `_rap_gfb_*`; scripts and outputs `D:/GnssProcessorSupport/gates/gf_burst/`.
- **source:** the managing session's order of 2026-12-01 04:55 (`local_b007c645`), from the GPS-only reference session's finding on day 146.

**Outcome.** Pre-registered; no result yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

How many of the slip flags of day 146's burst mark a real cycle slip, and how does that compare with a quiet day?
The standing rule for a slip is reset, not repair; the product of this card is the detectors' false-flag rate under a
disturbed ionosphere, not a remedy.

## 2. What the detectors test (from the code, before any count)

- The geometry-free jump trigger (`network/slip/GfArcJump`, event `T1_gf_jump`): per arc,
  `r(t) = d(t) - d(t_c)` with `d` the one-epoch step of the geometry-free phase `GF = lambda1 L1 - lambda2 L2` (m) and
  `t_c` the arc's last clean step; a flag when `|r|` exceeds `max(0.04 m, 6 x 1.4826 x MAD)` (the scale term once
  enough clean values are held). A flag on a warm carry frees both bands (re-level, cause gf_jump); on a cold carry it
  is diagnostic. A (1, 1) slip moves GF by 0.054 m; an ionospheric rate change of more than 0.04 m per 30 s also
  flags.
- The others: MW wide-lane (`T0_mw_detect` mw_wl_slip), the receiver's loss-of-lock flag (`lli_slip`), the pooled
  ionosphere-free triple difference (`T1_if_slip`).

## 3. Method (fixed before the counts)

**The flags.** Every GPS slip flag of hours 1 and 2 (from the run's first epoch, 00:00) at the five stations, from
`network_events.csv`: station, satellite, epoch, detector, statistic against its bound. A flag cluster is the flags of
one (station, satellite) arc with no gap above 5 minutes between consecutive flags.

**Why a counterfactual arm.** The burst falls in the run's first hour, so for most flags the network holds no converged
ambiguity from before the flag: the before-and-after comparison inside one run cannot be made there. The missing trace
is the arc's ambiguity carried through the flag without a re-level. Two 2 h arms supply it: the day's E26 base
(`base_gps_n146.json`, `base_gps_n144.json`) with only `network.cycle_slip.gf_arc_jump` false, on `rft1201`
(`_rap_gfb_off_n146_2`, `_rap_gfb_off_n144_2`), against the baseline's own first 2 h.

**Classification of each cluster**, in this order:

1. **Receiver or data evidence:** a loss-of-lock flag on either band (`network_slip_raw.csv` lli1, lli2) or a data gap
   (a missing epoch) within the cluster: "real (receiver)" when the wide-lane or ambiguity test below also moves,
   otherwise counted apart as "LLI or gap, no step".
2. **Wide lane (frame-free, ionosphere-free):** the median Melbourne-Wubbena combination (`mw_m`) over the 10 minutes
   after the cluster minus that over the 10 minutes before it (from the arc's start when shorter, at least 5 epochs on
   each side), in wide-lane cycles (0.862 m). A step of 0.5 cycle or more is a real wide-lane slip (n1 - n2 not zero).
3. **Equal counts on both bands** ((k, k), which the wide lane does not see): the counterfactual arm keeps the arc's
   carry through the cluster. The ring fix's held integers of the link in the baseline and in the arm over the end of
   hour 2, compared free of the frames (`manager_integer_frames2.py`): the same integers in both are "unchanged" (the
   re-level found nothing to re-level); different integers are "real" (the arm carried a slip the baseline re-levelled).
   A link the network does not hold in both runs at the end of hour 2 is "undecided", as is an arc that ends within
   10 minutes of its cluster.

Each cluster lands in one class: real (bands and cycles), unchanged, undecided. Counts by detector (the detector of the
cluster's first flag, and the mix) and by station group.

**Reference.** The same count on day 144 for the same five stations and for five mid-latitude stations of the day's
network (chosen before the count as the five non-polar stations with the most GPS links in hours 1 and 2 between 20 and
55 degrees of absolute latitude).

**Raw observables of ten unchanged clusters** (the first ten at the five stations, in time order): the geometry-free
phase rate (m per 30 s) and its change over the cluster, the wide-lane combination, loss-of-lock flags and data gaps
around the flag, and the elevation.

**Deliverable.** The three counts by detector and station group, and one paragraph: is the burst real slips, or the
detectors firing on fast ionosphere change.
