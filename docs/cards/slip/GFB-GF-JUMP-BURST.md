# GFB: the slip-flag burst of 2026 day 146, real cycle slips or the detectors on a fast ionosphere

**STATUS**

- **id:** GFB
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the GPS-only base of card GOR (E26 standard). Day 146's slow first two hours come with a burst of slip flags at five high-latitude stations (REYK00ISL, SYOG00ATA, CHUR00CAN, CAS100ATA, SCTB00ATA; about 390 in hours 1 and 2, almost all from the arc-scoped geometry-free jump trigger), and slip re-levels cost about 1.9 points of held share in hours 3 to 6 on all days. Question: how many flags mark a real cycle slip? A reading of runs on disk and two 2 h counterfactual arms; nothing built, no repair proposed. Read 2026-12-01: 474 flags (444 from the geometry-free jump trigger, 43 per 1,000 link-epochs against 3.6 on day 144 at the same stations and 0 at mid latitude) in 73 clusters: 6 real (3 receiver L2 losses of lock of 8 to 45 wide-lane cycles, 3 near one cycle), 35 unchanged, 32 undecided.
- **dates in the text:** 2026-12-01
- **knobs / posture:** none changed by this card; the counterfactual arms set `network.cycle_slip.gf_arc_jump` false (a measurement, not a candidate).
- **code:** none. Card on branch `qc/gf-burst-2026-12-01` from `int/2026-11-30` (`8a645bb`).
- **run dirs:** baseline networks `D:/GnssProcessorSupport/runs_gps/_rap_rft_ctl_n146_6` and `_rap_rft_ctl_n144_6` (E26 bases, engine `gnss_processor_rft1201.exe`, identical to `int1130` with the defaults, card RFT bar (a); the slip-flag events of the day-146 run are byte-identical to those of `_rap_e26c0_n146`, the run the order names); counterfactual arms `_rap_gfb_*`; scripts and outputs `D:/GnssProcessorSupport/gates/gf_burst/`.
- **source:** the managing session's order of 2026-12-01 04:55 (`local_b007c645`), from the GPS-only reference session's finding on day 146.

**Outcome.** Day 146's burst is the geometry-free jump trigger firing on a fast ionosphere, not cycle slips. At five high-latitude stations it flags 43 times per 1,000 link-epochs in hours 1 and 2 (3.6 on quiet day 144, 0 at mid latitude). Of 41 clusters that could be decided, 35 are unchanged: a run without the trigger carries the arc through and holds the same integers free of frames, and the raw geometry-free rate flips sign every epoch or two at up to 0.4 m per 30 s with no loss of lock and no wide-lane step. Six hold a real slip; the three large ones (REYK00ISL L2, 8 to 45 wide-lane cycles) other detectors also flag. 32 clusters stay undecided.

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

---

## 2026-12-01: the counts

Baselines `_rap_rft_ctl_n146_6` and `_rap_rft_ctl_n144_6` (6 h, E26, `rft1201`); counterfactual arms
`_rap_gfb_off_n146_2` and `_rap_gfb_off_n144_2` (2 h, the E26 base with only `network.cycle_slip.gf_arc_jump` false,
`rft1201`, run queue at priority 3, 4 threads, exit 0, 240 of 240 epochs). Scripts `gates/gf_burst/gfb.py` (clusters
and classes), `rates.py`, `raw10.py`; outputs `flags146_hl.csv` (the 474 flags with detector, statistic and bound),
`c146_hl.{csv,txt}`, `c144_hl.{csv,txt}`, `rates.txt`, `raw10.md`, the frame-tool outputs `frames2_*.txt` (self-test
PASS on both pairs).

**Two changes to section 3, made after a first pass of the counts and stated here.** The wide-lane test of a cluster first took the
10 minutes before the cluster's first flag. Most burst clusters begin at the run's first epoch, so that window was
empty and in the first pass three REYK00ISL clusters with receiver-flagged losses of lock came out undecided (first pass: 1 real, 35 unchanged, 37 undecided). The test now takes the
largest wide-lane step over the cluster's flag epochs (10 minutes a side, at least 5 epochs each). The counterfactual
test also reads every epoch after the cluster at which both runs hold the link (at least 10), not only the end of
hour 2, and a cluster at which the arm's other detectors (MW, LLI, IF-TD) fired on the link is undecided rather than
unchanged.

**1. The burst** (day 146, hours 1 and 2, the five high-latitude stations). 474 GPS flags: the geometry-free jump
trigger 444, MW loss-of-lock 10, IF-TD 11 (one a reference reset), MW wide-lane slip 5, MW re-flag 4. The trigger's
statistic: median 0.094 m (10 to 90 %: 0.046 to 0.283 m) against its bound, which is the 0.04 m floor for 76 % of the
flags and the scale term (6 x 1.4826 x MAD, up to 0.62 m) for the rest; median ratio of statistic to bound 1.7
(10 to 90 %: 1.08 to 4.7). Responses: 393 of the 444 re-floated a warm carry, 41 were diagnostic (a cold carry, the
first minutes), 10 coincided with another detector's flag. Rates (flags per 1,000 GPS link-epochs):

| stations | day 144, hours 1-2 | day 144, hours 3-6 | day 146, hours 1-2 | day 146, hours 3-6 |
|---|---|---|---|---|
| high latitude, the trigger | 3.6 | 8.1 | **43.2** | 9.0 |
| high latitude, the other detectors | 0.10 | 0.14 | 2.9 | 0.00 |
| mid latitude (CEBR, WTZS, GOP6, GOPE, WROC), the trigger | 0.00 | 0.10 | 0.00 | 0.10 |
| all 55, the trigger | 1.2 | 1.1 | 4.7 | 1.3 |

**2. The classes** (a cluster is one link's flags with no gap above 5 minutes).

| day, stations | flags | clusters | real | unchanged | undecided |
|---|---|---|---|---|---|
| 146, high latitude | 474 | 73 | 6 (128 flags) | 35 (218 flags) | 32 (128 flags) |
| 144, high latitude | 38 | 19 | 0 | 9 (23 flags) | 10 (15 flags) |
| 144, mid latitude | 0 | 0 | | | |
| 146, mid latitude | 0 | 0 | | | |

By detector (the cluster's first flag), day 146: the trigger 70 clusters (5 real, 35 unchanged, 30 undecided); MW
loss-of-lock 1 (real); MW wide-lane slip 1 and IF-TD reference reset 1 (undecided). Day 144: the trigger 18 (9
unchanged, 9 undecided), MW loss-of-lock 1 (undecided). By station, day 146 (real / unchanged / undecided): CAS100ATA
0 / 9 / 9, CHUR00CAN 1 / 6 / 5, REYK00ISL 3 / 5 / 3, SCTB00ATA 1 / 4 / 10, SYOG00ATA 1 / 11 / 5.

The six real clusters:

| link | cluster start | flags (detectors) | LLI | wide-lane step (cycles) |
|---|---|---|---|---|
| REYK00ISL G17 | 00:01 | 29 (trigger 25, LLI 1, IF-TD 1, MW 2) | L2, 00:18:30 | +44.9 (GF jump 10.8 m at the LLI epoch) |
| REYK00ISL G32 | 00:01 | 33 (trigger 19, LLI 5, IF-TD 5, MW 4) | L2, 7 epochs from 00:10:30 | +33.5 (GF jumps 9.4 m, 4.4 m) |
| REYK00ISL G22 | 00:01 | 35 (trigger 29, LLI 2, IF-TD 2, MW 2) | L2, 00:13:30 to 00:14:00 | -8.2 (GF jump 2.1 m) |
| SYOG00ATA G26 | 00:05 | 12 (trigger 12) | none | -1.21 at one flag epoch; +0.13 over the whole cluster |
| CHUR00CAN G24 | 00:16 | 15 (trigger 13, IF-TD 2) | none | -1.01 |
| SCTB00ATA G07 | 00:01 | 4 (LLI 2, trigger 2) | L1 and L2, 00:01:00, 00:02:30 | -0.59 (2 to 5 epochs before the flag) |

The three REYK00ISL clusters are the receiver's own L2 losses of lock (semi-codeless L2 under the disturbance), tens of
wide-lane cycles, which the loss-of-lock flag, MW and IF-TD flag too. The other three are near one wide-lane cycle;
SYOG00ATA G26 steps -1.2 cycles at one flag epoch and returns over the cluster, and SCTB00ATA G07 rests on 2 to 5
epochs before its flag.

Undecided, day 146: 27 clusters whose link both runs do not hold for 10 epochs after the cluster within the 2 h of the
arm, 4 whose arc ends within 10 minutes, 1 at which the arm's other detectors fired. Where the wide lane was measured
(43 of the 72 clusters that are not real), its step is below 0.25 cycle in 39 and 0.25 to 0.5 in 4 (median 0.05): an
undecided cluster can hide only an equal-count slip, which the counterfactual could not read there.

**3. Ten unchanged clusters, the raw observables** (day 146, the first ten in time; `raw10.md`):

| link | cluster | flags | elev | abs GF step, 10 min before (m per 30 s) | abs GF step in the cluster: median, largest | after | sign changes of the GF step in the cluster | GF change over the cluster (m) | MW step (WL cycles) | LLI | gaps |
|---|---|---|---|---|---|---|---|---|---|---|---|
| CAS100ATA G09 | 00:01, 1.5 min | 3 | 71 | 0.048 | 0.025, 0.093 | 0.019 | 2 of 3 | -0.035 | -0.15 | 0 | 0 |
| CAS100ATA G16 | 00:01, 26.0 min | 31 | 31 | 0.131 | 0.066, 0.265 | 0.030 | 15 of 52 | -0.607 | -0.30 | 0 | 0 |
| CHUR00CAN G02 | 00:01, 11.0 min | 10 | 40 | 0.044 | 0.035, 0.423 | 0.024 | 9 of 22 | 0.097 | +0.08 | 0 | 0 |
| REYK00ISL G24 | 00:01, 11.5 min | 11 | 73 | 0.069 | 0.025, 0.089 | 0.032 | 12 of 23 | -0.283 | +0.08 | 0 | 0 |
| REYK00ISL G19 | 00:01, 10.5 min | 9 | 18 | 0.001 | 0.024, 0.114 | 0.031 | 14 of 21 | -0.184 | -0.35 | 0 | 0 |
| CAS100ATA G11 | 00:01, 3.0 min | 4 | 38 | 0.018 | 0.070, 0.123 | 0.018 | 0 of 6 | 0.454 | -0.09 | 0 | 0 |
| SYOG00ATA G07 | 00:02, 9.5 min | 14 | 21 | 0.028 | 0.052, 0.321 | 0.017 | 7 of 19 | -0.065 | -0.14 | 0 | 0 |
| SYOG00ATA G29 | 00:02, 7.5 min | 8 | 42 | 0.011 | 0.037, 0.186 | 0.021 | 5 of 15 | 0.280 | +0.09 | 0 | 0 |
| SYOG00ATA G21 | 00:02, 7.0 min | 8 | 67 | 0.011 | 0.031, 0.236 | 0.009 | 9 of 14 | 0.105 | +0.02 | 0 | 0 |
| CHUR00CAN G32 | 00:03, 1.5 min | 2 | 58 | 0.017 | 0.015, 0.033 | 0.012 | 2 of 3 | -0.012 | -0.04 | 0 | 0 |

(The "before" column of the 00:01 clusters rests on one or two epochs: the run starts at 00:00.) None has a
loss-of-lock flag or a data gap; the wide lane does not move; the geometry-free step changes sign every one to three
epochs, with single steps up to 0.42 m, and settles to 0.01 to 0.03 m per 30 s after the cluster, at high and low
elevations alike. The geometry-free phase wanders by up to 0.6 m over the cluster and comes back on no whole-cycle
pattern.

**Reading.** The burst is the detectors on a fast ionosphere, not cycle slips. Of the 474 flags, 444 come from the
geometry-free jump trigger, at 43 per 1,000 link-epochs against 3.6 on the quiet day at the same stations and 0 at
mid latitude. Of the 41 clusters that could be decided, 35 are unchanged: the run without the trigger carries the arc
through and later holds the same integers free of frames. Their raw observables show a geometry-free rate that flips
sign every epoch or two, at up to 0.4 m per 30 s, with no loss of lock, no gap and no wide-lane step. Six clusters hold
a real slip. Three are the REYK00ISL receiver's L2 losses of lock (8 to 45 wide-lane cycles), which the loss-of-lock
flag, MW and IF-TD also see. The other three are near one wide-lane cycle, and one of them returns within its cluster.
So at least 35 of 41 decided burst clusters (85 %), and 218 of the 474 flags, are false; 32 clusters (128 flags) stay
undecided, with no wide-lane step, because neither run held their link long enough within 2 h. Every real slip with a
step above two wide-lane cycles was also seen by a detector other than the trigger. On the quiet day the same
stations give 9 unchanged and 10 undecided clusters, and no real one.
