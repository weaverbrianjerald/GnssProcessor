# GFB: the slip-flag burst of 2026 day 146, real cycle slips or the detectors on a fast ionosphere

**STATUS**

- **id:** GFB
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the GPS-only base of card GOR (E26 standard). Day 146's slow first two hours come with a burst of slip flags at five high-latitude stations (REYK00ISL, SYOG00ATA, CHUR00CAN, CAS100ATA, SCTB00ATA; about 390 in hours 1 and 2, almost all from the arc-scoped geometry-free jump trigger), and slip re-levels cost about 1.9 points of held share in hours 3 to 6 on all days. Question: how many flags mark a real cycle slip? A reading of runs on disk and two 2 h counterfactual arms; nothing built, no repair proposed. Read 2026-12-01: 474 flags (444 from the geometry-free jump trigger, 43 per 1,000 link-epochs against 3.6 on day 144 at the same stations and 0 at mid latitude) in 73 clusters: 6 real (3 receiver L2 losses of lock of 8 to 45 wide-lane cycles, 3 near one cycle), 35 unchanged, 32 undecided. 2026-12-01, the managing session's rulings: the trigger is not switched off alone (f2, f4 and f5 missed with it off and nothing in its place); the switch-off and card PSF are measured together by PSF's bars; the card stays open. 2026-12-01, the author: "The jump trigger probably needs some enhancement for the >1s sampling case. Even with a disturbed ionosphere, we can still use the phase gf combination, but need to be extra careful for the ionospheric residual (contamination). Some data-driven method seems suitable there." The trigger stays at 30 s; its enhancement is a new card of another session (`local_5dddbb58`, worktree `D:/GnssProcessorSupport/worktrees/gf_iono`).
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

---

## 2026-12-01 (later): step 2, a bound that follows the ionosphere: the trigger's reason, the design on recorded data, the bars

The managing session's order of round 6: a bound for the geometry-free jump trigger that follows the ionosphere's own
variability, designed on recorded data, then built off by default. This section holds the design reading and the bars
as registered; the build waits on the question at its end.

**The trigger's reason.** Card ARL armed it (`docs/record/refound/ARL_integer_ambiguity_ladder_2026-10-09.md`,
sections 12 and 13; armed in the reference files on 2026-11-19 by card IRM, ledger row
`network.cycle_slip.gf_arc_jump`). On the simulator's slip ladder, ten of eleven slips were flagged at their epoch by
the receiver's loss-of-lock flag, MW or IF-TD; the eleventh, S8, a (+4, +5) slip, was blind to all of them (IF-TD at
0.51 times its floor, MW only 3 epochs late and dropped as an unknown integer): the free slant ionosphere absorbed
0.709 of its 0.711 m dispersive step, and the search made 6 wrong single-signal fixes and 16 wrong wide-lane
determinations. The trigger also catches S4b, a (+1, +1) slip whose ionosphere-free step equals the IF-TD floor (IF-TD
alone detects it 41 to 47 % of the time on control noise, 18 % at 15 to 20 degrees), and S7's second repetition, the
epoch after an IF-TD flag that has no IF-TD sample. With the trigger at k 6 and the 0.04 m floor, S8 was flagged at its
epoch (r = -0.465 m) and its wrong fixes were gone (36,096 of 36,096 correct), with 0 flags in 115,901 clean simulator
samples. Card ARL already noted the field cost: the fixed 0.04 m test flagged 1.2 % of field samples, 72 % of them at
SCTB00ATA and CAS100ATA, "so the field needs a per-arc noise scale", which is the k term the reference arms.

**The replay.** The trigger is a pure function of the recorded geometry-free phase, so it was replayed offline from
`network_slip_raw.csv` (`gates/gf_burst/emu.py`, a mirror of `gfArcJumpStep`): day 146 794 of the engine's 797 flags
reproduced with 5 extra (the trace's 0.1 mm rounding at the bound), day 144 363 of 363. Each form below is an extra
condition on a present flag (it can only remove flags):

- (i) link: bound = max(present bound, k x s_link), s_link = 1.4826 x MAD of the arc's last 20 one-epoch GF steps
  (every step, flagged or not, before this one; at least 10);
- (ii) station: the same with s_sta = the median over the station's arcs at that epoch of their s_link;
- (iii) witness: when |r| is at most k x s_sta, the flag is kept only with a second witness at that epoch: IF-TD's
  abs_dev above half its threshold (`network_if_slip.csv`), a loss-of-lock flag, or an MW proxy (the arc's MW more than
  half a wide-lane cycle, 0.431 m, from the median of its last 10 epochs; the MW detector's own per-epoch statistic is
  not traced, so the proxy stands in for it).

**The table** (GPS flags of the trigger, `forms.py`, `forms_table.csv`; days 143 to 147 are the E26 baselines
`_rap_rft_ctl_n<doy>_6`, 6 h, every station; "real, slip epoch": a kept flag of any detector within one epoch of the
slip itself, the loss-of-lock epoch or the epoch of the largest wide-lane step):

| form | day 146 burst flags kept (of 444) | of the unchanged class (of 218) | of the undecided (of 126) | in real clusters (of 100) | 6 real clusters, first epoch | 6 real clusters, slip epoch | lost, day 144, five high-latitude stations (of 210) | lost, mid latitude, days 144 / 146 (of 2 / 2) | lost, days 143 / 145 / 147 (of 396 / 629 / 923) |
|---|---|---|---|---|---|---|---|---|---|
| present | 444 | 218 | 126 | 100 | 6/6 | 6/6 | 0 | 0 / 0 | 0 / 0 / 0 |
| link, k 3 | 243 | 119 | 74 | 50 | 6/6 | 6/6 | 68 | 1 / 0 | 73 / 185 / 314 |
| link, k 4 | 220 | 111 | 69 | 40 | 6/6 | 5/6 | 75 | 1 / 0 | 90 / 213 / 374 |
| link, k 6 | 195 | 101 | 59 | 35 | 6/6 | 5/6 | 100 | 1 / 0 | 128 / 263 / 443 |
| station, k 3 | 314 | 146 | 99 | 69 | 6/6 | 5/6 | 72 | 0 / 0 | 66 / 152 / 276 |
| station, k 4 | 269 | 123 | 89 | 57 | 6/6 | 5/6 | 94 | 0 / 0 | 84 / 228 / 396 |
| station, k 6 | 194 | 89 | 65 | 40 | 6/6 | 5/6 | 118 | 0 / 0 | 122 / 329 / 532 |
| witness, k 3 | 328 | 149 | 99 | 80 | 6/6 | 6/6 | 65 | 0 / 0 | 62 / 138 / 235 |
| witness, k 4 | 288 | 127 | 89 | 72 | 6/6 | 6/6 | 81 | 0 / 0 | 80 / 202 / 343 |
| witness, k 6 | 224 | 98 | 67 | 59 | 6/6 | 6/6 | 104 | 0 / 0 | 113 / 295 / 465 |

**What the table says.** The burst's unchanged flags and day 144's high-latitude flags are one population. Their
station scale has a median of 0.026 against 0.023 m (10 to 90 %: 0.015 to 0.047 against 0.004 to 0.051), and |r| over
the station scale has a median of 3.8 against 4.3 (1.6 to 10.2 against 1.4 to 18.5). A bound on the ionosphere's own
variability therefore removes day 144's high-latitude flags in the same proportion as the burst's: every form that
cuts the unchanged class by half (k 6) also removes 100 to 118 of day 144's 210, and on days 143, 145 and 147 it
removes 29 to 58 % of all flags. An activity gate does not change that (only where the station scale exceeds 0.01 to
0.03 m: day 144 still loses 53 to 104 while the burst's unchanged class keeps 98 to 180 of 218). The mid-latitude group
has 2 flags on each of days 144 and 146 in 6 h, and no form but the link scale touches them. Card GFB's own count found
no real slip among day 144's decided clusters, so what the forms remove there is the same kind of flag as the burst's;
"quiet" day 144 is quiet at mid latitude, not at the five high-latitude stations (3.6 and 8.1 flags per 1,000
link-epochs in hours 1 and 2 and 3 to 6, against 9.0 on day 146 after the burst).

**The choice, if built: (iii) witness, k 6.** It is the only form that keeps every real cluster at its slip epoch at
every k (the link and station forms lose SYOG00ATA G26's or CHUR00CAN G24's slip epoch from k 4), it leaves the
mid-latitude group untouched, and it acts only when a flag is within what the station's own ionosphere makes, and
even then a second witness keeps it. k 6 is not fixed by the data: it is the smallest of the three values at which the
unchanged class is cut by half, the number bar g3 sets. The MW proxy's half cycle and IF-TD's half threshold are the
order's numbers, not fitted.

**Step 5, the user engine (from the code, no build).** The user engine has no geometry-free trigger at 30 s. Its
detector set (`include/config/GnssConfigTypes.hpp`, `CycleSlipConfig`; `src/core/slip/SlipDetectorRegistry.cpp`) is the
MW detector on by default plus the receiver's loss-of-lock mask (`estimation.cycle_slip.lli_slip_mask`, the only user
slip key the E26 bases set); the GRAPHIC detector (code plus phase, ionosphere-free to first order) is off by default;
the geometry-free detector `GfSlipDetector` is staged, not compiled, and the registry skips it with a warning (its banner:
at low rates the ionosphere contaminates the geometry-free combination). TurboEdit (`estimation.cycle_slip.turbo_edit`,
MW plus GF repair, post-processing and real time) is off by default; when on, the GF jump only splits a slip MW already
flagged, gated on the arc's measured GF noise (`turbo_edit_split_max_sigma`) and a cross-satellite ionosphere gate, and
falls back to a reset under a disturbed ionosphere. The geometry-free second difference is used by
`IonoVariabilityMonitor` only to scale the ionosphere's process noise (`estimation.adaptive_iono_process_noise`, off in
the E26 runs). A high-latitude receiver's 30 s data would therefore not fire a geometry-free trigger in the user engine
as configured; its slips are seen by MW (blind to (k, k)) and the loss-of-lock flag.

**Bars, registered before any run** (the managing session's order of round 6, verbatim in substance):

- g1: identical when off (2 h simulator and day-145 pair, products and traces).
- g2: simulator, E26, 6 h, key on: 0 wrong held link-epochs; every slip of the simulator's event legs flagged at the
  same epoch as with the key off.
- g3: day 146, hours 1 and 2, the five stations: flags of the unchanged class cut by at least half; each of the 6 real
  clusters flagged at its first epoch.
- g4: day 144 and the mid-latitude group on both days: flag counts within 2 of the control.
- g5: integers free of frames against the control on days 144 and 146: 0 different on links with no removed flag; on
  links with a removed flag, the integers afterwards equal the control's (any that differ is a missed slip: bar none,
  each listed).
- g6: contradicted minutes not above the control on either day; held share of the five stations in hours 1 to 3
  reported.
- Users only if g1 to g6 pass: the 34 fixing starts of days 144 and 146, reported against `agu3_re26c0lx` (no bar).

**Prediction from the replay.** Witness, k 6 meets g3 (98 of 218 unchanged flags kept: cut 55 %; 6 of 6 real clusters
at their first and slip epochs) and fails g4 at the five high-latitude stations on day 144 (104 of 210 flags removed);
the mid-latitude group stays within 2 (0 removed). Since the replay is exact to 0.4 %, a build would reproduce that
failure. The build and the runs wait on the managing session's ruling on g4.

---

## 2026-12-01 (later): the managing session's ruling on g4, bar g4b registered before the build's runs

The managing session's ruling: build the witness form at k 6; bar g4 stays as written and is reported by the letter;
a new bar g4b is registered now. Its words on g4: it "rested on a wrong assumption (that day 144's flags at the five
high-latitude stations were sound)"; the replay shows they are the burst's population at a lower rate.

**g4, as written, reported by the letter.** Expected from the replay: a miss at the five high-latitude stations on
day 144 (witness k 6 removes 104 of 210 flags), for the reason the section above gives (the same population as the
burst's); its mid-latitude half (2 flags on each of days 144 and 146 in 6 h) expected within 2 of the control.

**g4b** (registered before any run of the build): at the five high-latitude stations on day 144, and on day 146
outside hours 1 and 2, no removed flag lies in a cluster classed real, and on every link with a removed flag the
integers free of frames afterwards equal the control's. Any that differ is a missed slip, listed, bar none.

**Addition to g5 and g4b.** The removed flags that stay undecided at 6 h (neither run holds the link for 10 epochs
after the removed flag, or its arc ends) are counted and listed by station and satellite. What an undecided removed
flag could hide: an equal-count slip, (k, k) on both bands, since a wide-lane slip shows in the MW witness and would
have kept the flag. With the GF flag removed, the only pre-solve detector left for an equal-count slip is IF-TD (a
(1, 1) step is 0.107 m in the ionosphere-free phase, at IF-TD's floor: card ARL's S4b, detected 41 to 47 % of the time),
and after the solve the ring fix's residual monitor on a held link.

**k is a constant the data do not fix.** The replay's neighbours of the witness form:

| witness k | the burst's unchanged flags kept (of 218), cut | 6 real clusters at first / slip epoch | lost, day 144, five high-latitude stations (of 210) | lost, days 143 / 145 / 147 (of 396 / 629 / 923) |
|---|---|---|---|---|
| 4 | 127, 42 % | 6/6, 6/6 | 81 | 80 / 202 / 343 |
| **6** | **98, 55 %** | **6/6, 6/6** | **104** | **113 / 295 / 465** |
| 8 | 83, 62 % | 6/6, 6/6 | 124 | 140 / 338 / 528 |

The choice is flat: each step of k moves the cut by 7 to 13 points and the other days' removals by 20 to 60 flags, with
every real cluster kept at all three values. k 6 is the smallest of these that meets g3's half.

---

## 2026-12-01 (later): a third form, the author's rule (the trigger off at 30 s), bars f1 to f5 registered before its runs

The managing session's order, from the author's words of 2026-12-01 on the jump trigger at high latitude: "Of course,
we follow the geometry-free slip check for 1s or faster sampling. We never found a better phase-only combination as
replacement. The main problem is ionospheric contamination." His earlier rule (2026-07-12): "I never intended to use
the GF, or MW+GF turboedit for the low-rate data (30s ... 60s)"; the pre-detection checks are "meant to be somewhat
relaxed, only seeing big slips. Then the estimation side (RAIM) needs to reset finer-scale slips."

**The rule form.** The trigger acts only at an epoch interval of 1 s or less; at 30 s it is off. At 30 s that is the
existing key `network.cycle_slip.gf_arc_jump` false, so the runs need no build. It is measured beside the control (the
trigger on, as the reference has it) and the witness form at k 6, on the same engine (`gnss_processor_gfb1201.exe`).

**Arms** (`runs_gps`, E26 bases, 6 h, 4 threads, run queue at priority 3): simulator `_rap_gfb_s6_gfoff`; the
simulator's slip ladder (the injected events of `gates/gf_burst/inject_events.json`, the same thirteen events as the
witness arms: (1,1) at 56 and 19 degrees, (4,5), L1 +25, L1 +1, L2 +1 with a loss-of-lock flag, (2,2), L1 +2 twice in
consecutive epochs) `_rap_gfb_s6_inj_gfoff` against `_rap_gfb_s6_inj_off`; the five days `_rap_gfb_gfoff_n<doy>_6`
against `_rap_gfb_ctl_n<doy>_6`; the 85 fixing starts (and their never-fixing twins, which the grader's hold check
reads) on the off networks, `agu3_rgfboff{x,f}_<doy>_<site>`, against `agu3_re26c0lx`.

**Grading the ladder.** The ring fix's truth audit does not know an injected slip, so on an injected link after its
slip a hold the audit calls right carries the pre-slip integer and is wrong, and a hold it calls wrong is right only if
it equals the pre-slip integer plus the slip. Those links are graded that way; every other link by the audit as it
stands.

**Bars** (the order's, as written):

- f1. Simulator 6 h: 0 wrong held link-epochs; held share not lower than the control by more than 0.5 point.
- f2. Slip ladder: per slip, which detector flags it and at which epoch; for a slip no detector flags (S8 is the
  expected one), the wrong held link-epochs it causes and the time until the estimation side (held-link monitor,
  bad-epoch response, RAIM) releases or resets the link. Bar: wrong held link-epochs on the ladder not above the
  control's. A miss is the author's rule against a measured harm: reported plainly to the author with the figures,
  not tuned.
- f3. Field, the 6 real clusters of the burst: flagged at the first epoch by another detector, or the integers
  afterwards equal the control's from the first epoch both runs hold the link. Every real cluster that ends in a hold
  different from the control's is listed.
- f4. Field, five days: contradicted held minutes per 1,000 held link-epochs not above the control; frame-free
  integers outside the links of the trigger's clusters 0 different; held share hours 3 to 6 not below the control on
  any day (stated also for the five high-latitude stations alone, with the count of warm carries no longer
  re-floated).
- f5. The 85 fixing starts against `agu3_re26c0lx`: settled not above 3.32 cm, to 10 cm not above 41.5 min, share of
  epochs with a hold not below 39.2 %; each start worse by more than 0.3 cm listed with its cause.

Deliverables beside the bars: one table for the owner (control, witness k 6, off at 30 s: flags, real clusters kept,
wrong holds, contradicted minutes, held share, the users) and a half-page design note (the rate gate inside the
detector and its unit cases; the detectors left at 30 s and the smallest slip each sees, by slip pair; what detection
at 1 s on stations that publish 1 s files would need). No build for the rule form.

---

## 2026-12-01 (later): the witness form's results; the managing session's ruling: not a candidate

Build `30a6ce5` (key `network.cycle_slip.gf_arc_jump_witness_k`, default 0), engine
`D:\GnssProcessorSupport\gates\exe\x64-Release\gnss_processor_gfb1201.exe`, sha256
e7f8540ea97280da1f1d46ffb553aa7419c8e624d9fa9936ac058ae41339f75b. Debug build and the full unit suite: 5,236 cases in
718 suites, 5,142 passed, 94 skipped, 0 failed (`gates/gf_burst/build/suite/summary.txt`); the 31 cases of the
trigger's three suites pass; `nom_n4_verify.py --whole` and `nom_epoch_lint.py` PASS. Runs through the run queue at
priority 3, 4 threads, every run exit 0 with every epoch emitted. Grader `gates/gf_burst/grade_gfb.py`, output
`grade_gfb.txt`; the removed flags of each day `removed_<doy>.csv`.

| bar | result |
|---|---|
| g1, identical when off | met: `nom_td_gate.py --whole` RESULT IDENTICAL on the 2 h simulator and day-145 pairs against `int1130` (`g1.txt`) |
| g2, simulator | met: key on 215,987 right, 0 wrong, decisions 0 wrong (control the same); the 13 injected slip events flagged at the same epoch with the key on as off |
| g3, the burst | met: the unchanged class's flags 218 to 98 (cut 55 %); the 6 real clusters flagged at their first epoch |
| g4, as written | NOT MET at the five high-latitude stations on day 144 (214 to 110, -104), as the replay predicted; mid latitude within 2 on both days (2 and 2) |
| g4b | first clause NOT MET by the letter: day 144 none, but on day 146 after hour 2 three removed flags (02:51 to 02:54) lie on SCTB00ATA G14, whose cluster the wide-lane rule classes real (median MW step -1.05 to -1.07 cycles); the MW of that link scatters by about 1.5 m from epoch to epoch at 15 to 18 degrees, the run with the rule re-floated the link anyway on flags above the witness bar at 02:49:30, 02:54 and 02:56, and the frame tool finds no difference on it. Second clause met: 0 DIFFERENT link-epochs on either day |
| g5 | met: frame-free integers against the control 0 DIFFERENT and 0 not attributable on days 144 and 146, every link |
| g6 | met: contradicted minutes 140 against 140 (day 144), 270 against 272 (day 146); held share of the five stations in hours 1 to 3: day 144 28.1 90.2 86.9 against 28.0 88.6 85.0 %, day 146 9.8 81.8 86.5 against 8.5 77.1 84.2 % |

Removed (unwitnessed) flags: day 144 131 (104 at the five stations): 115 unchanged, 16 undecided; day 146 323 (322 at the
five stations): 227 unchanged, 73 undecided, 23 at an epoch whose 10-minute wide-lane step is half a cycle or more (20
in hours 1 and 2 inside the REYK00ISL and CHUR00CAN real clusters, whose slips the loss-of-lock flag, MW and IF-TD flag
at their own epochs; 3 on SCTB00ATA G14 above). Undecided removed flags by station and satellite: day 144 CAS100ATA G14
2, G26 1, SCTB00ATA G10 3, G27 4, YKRO00CIV G15 6; day 146 CAS100ATA G01 10, G04 1, G06 1, G12 1, G14 1, G16 1, G26 5,
CHUR00CAN G10 11, G16 4, G23 4, G24 2, REYK00ISL G22 11, SCTB00ATA G04 1, G11 2, G19 1, G21 6, G22 1, SYOG00ATA G09 5,
G11 3, G26 2. What an undecided removed flag could hide is an equal-count slip, which only IF-TD (at its floor for
(1, 1)) and the residual monitor of a held link would then see.

**Ruling (the managing session, 2026-12-01).** The witness form at k 6 is not a candidate: g4 and the first clause of
g4b are missed by the letter, and it is a geometry-free check at 30 s with a chosen constant. It stays built and off;
no witness users are run. The work continues with the author's rule form (the trigger off at 30 s, bars f1 to f5) and
a new card for the slips the 30 s detectors miss: a post-fit residual flag with a repeated update, after the author's
words of 2026-12-01: "Although the (+4,+5) slip is invisible to the MWWL and iono-free detectors, the post-fit
residuals should flag it. We just need a new Kalman update afterward."

---

## 2026-12-01 (later): the author's rule form (the trigger off at 30 s): bars f1 to f5, the owner's table, the design note

Arms on `gnss_processor_gfb1201.exe` (sha256[:16] e7f8540ea97280da), run queue at priority 3, 4 threads; every network
run exit 0 with 720 epochs, every user start exit 0. Graders `gates/gf_burst/grade_off.py` (output `grade_off.txt`,
`f4.csv`), the poster's `pf_grade.py` through `runs_gps/_tools/grade_e26.py` for the users (output
`gates/gf_burst/users_gfoff/`). The ladder is graded as section "a third form" states (an injected link's holds after
its slip checked against the pre-slip hold plus every injected slip on the link since; the grader's first form added
only the last slip, which misgraded the repeated slip, and was corrected before this reading).

| bar | result |
|---|---|
| f1, simulator 6 h | met: off 216,132 right, 0 WRONG, decisions 0 wrong; held share hours 2 to 6 88.71 against 88.65 % (+0.06) |
| f2, the slip ladder | NOT MET: wrong held link-epochs 8 with the trigger off against 0 with it on (the witness form 0) |
| f3, the 6 real clusters | met: on all six links the integers after equal the control's (frame tool, self-test PASS); SCTB00ATA G07 flagged at its first epoch by the loss-of-lock flag, the other five by no other detector at their first epoch |
| f4, five days | NOT MET: contradicted minutes per 1,000 held link-epochs above the control on day 146 (1.558 against 1.439; 298 against 272 minutes) and day 147 (3.745 against 1.258; 751 against 248); frame-free integers outside the trigger's links 165 DIFFERENT link-epochs on day 147 (0 on the other days). Held share hours 3 to 6 above the control on every day |
| f5, the 85 fixing starts | NOT MET by the letter: settled 3.325 cm (bar 3.32), to 10 cm 41.75 min (bar 41.5); share of epochs with a hold 41.9 % (bar 39.2: met); the hold check 29 wrong pair-epochs, the same two lines as the baseline (POHN00FSM, day 146) |

**f2, slip by slip** (first flag at or within 10 epochs after the slip; trigger on / off):

| slip | link, elevation | trigger on | trigger off | wrong held after, off |
|---|---|---|---|---|
| (+1, +1) | S01000SIM G11, 57 | GF, IF-TD reference reset, epoch 0 | IF-TD reference reset, epoch 0 | 0 |
| (+4, +5) | S01000SIM G05, 46 | GF, epoch 0 | none | 6 (held 6 epochs on the pre-slip integer, then the satellite's tree edge, kept on it, at 270180) |
| (+25, 0) | S01000SIM G01, 32 | MW, GF, IF-TD, epoch 0 | MW, IF-TD, epoch 0 | 0 |
| (+1, +1) | S15000SIM G11, 19 | GF, IF-TD, epoch 0 | IF-TD, epoch 0 | 0 |
| (+1, 0) | S01000SIM G18, 48 | GF, IF-TD, epoch 0 | IF-TD, epoch 0 | 0 |
| (0, +1) with loss of lock | S30000SIM G24, 52 | loss of lock, GF, epoch 0 | loss of lock, epoch 0 | 0 |
| (+2, +2) | S30000SIM G29, 43 | GF, epoch 0 | none (released as a re-float one epoch later) | 1 |
| (+2, 0) then (+2, 0) again | S30000SIM G12, 22 | GF, epochs 0 and 0 | none (released as a re-float at the second) | 1 |

On the (+2, +2) and the repeated (+2, 0) at S30000SIM, IF-TD does not flag a step at 2 to 9 times its floor; why IF-TD
is silent on that station's links is not read here (it is the expected detector for both).

**f4, the field's misses.** Day 147: at 02:21 the control's trigger flagged a 16.35 m geometry-free step on MBAR00UGA G13
(and a 0.48 m return the next epoch); no other pre-solve detector flagged it in either run. With the trigger off, the
within-epoch RAIM tier re-floated four of the station's links one epoch later (G13, G15, G20, G24); the station's later
decisions (04:02 to 04:05) landed one cycle off on both bands on G15, G24, G25 and G13 (frame tool), holds the phase
contradicts (MBAR00UGA 543 of the 751 minutes). Day 146: 298 against 272 minutes. Held share hours 3 to 6, all stations
/ the five high-latitude stations, off against control: day 143 88.08 / 89.24 against 87.15 / 82.67; 144 88.36 / 90.79
against 87.56 / 84.21; 145 87.50 / 87.31 against 86.53 / 79.42; 146 86.83 / 89.98 against 86.13 / 84.04; 147 88.67 /
89.70 against 86.94 / 73.05. Warm re-floats no longer made: 333, 304, 562, 693, 870 (at the five stations 223, 205,
472, 585, 647).

**f5, the starts worse by more than 0.3 cm** (settled over minutes 60 to 180, baseline then off; paired median change
+0.005 cm; 9 worse, 7 better): day 143 CHTI00NZL 2.59 to 3.90 (fixed share 39 to 15 %), STPM 1.95 to 2.48, UTQI 4.36 to
4.98; day 146 BADG 3.98 to 4.76 (fixed share 33 to 5 %), BAKE 5.69 to 6.02, QUIN 3.32 to 3.84, WUH2 11.28 to 14.90; day
147 BADG 3.86 to 4.28, WUH2 8.12 to 8.92. Two of the nine fix far fewer epochs; the other seven keep their fixed share
and move with the float level of the products.

**The owner's table** (same engine; the control is the trigger on as the reference has it):

| reading | control (trigger on) | witness form, k 6 | trigger off at 30 s |
|---|---|---|---|
| trigger flags, day 146 hours 1 and 2, five high-latitude stations | 444 (218 of the unchanged class) | 224 (98) | 0 |
| real clusters of the burst kept | 6 of 6 | 6 of 6 at their first epoch | 6 of 6 by the integers after (1 flagged at the first epoch) |
| wrong held link-epochs: clean simulator / slip ladder | 0 / 0 | 0 / 0 | 0 / 8 |
| contradicted minutes, days 143 to 147 | 0, 140, 0, 272, 248 | -, 140, -, 270, - | 0, 140, 0, 298, 751 |
| held share hours 3 to 6 (%), days 143 to 147 | 87.15, 87.56, 86.53, 86.13, 86.94 | -, 87.76, -, 86.36, - | 88.08, 88.36, 87.50, 86.83, 88.67 |
| the 85 starts: settled / to 10 cm / hold share | 3.32 cm / 41.5 min / 39.2 % (baseline) | not run (g4 missed) | 3.325 cm / 41.75 min / 41.9 % |

**Design note (no build).**

(a) The rate gate. The trigger acts only where the arc's step span is 1 s or less: `GfArcJumpParams` gains the bound,
`gfArcJumpStep` tests a step only when its span is within it (the arc still advances, so a decimation change restarts
it as today), and the run-end report says "inactive at this rate" with the count of arcs seen above the span rather
than the "tested NOTHING" warning. One lineage then serves 30 s and 1 s data. Unit cases: at 30 s a (4, 5) step is not
tested and nothing is freed; at 1 s the same step flags at its epoch; a 1 s arc decimated to 30 s mid-run restarts and
goes quiet; two stations at 1 s and 30 s in one epoch, each tested at its own rate; the run-end line in both cases.

(b) What remains at 30 s, by slip pair (step sizes in each combination; IF-TD floor 0.107 m; MW in wide-lane cycles):

| slip | GF (m) | MW (wide-lane cycles) | IF (m), against the IF-TD floor | seen at 30 s by |
|---|---|---|---|---|
| (1, 0) | +0.190 | +1 | +0.484, 4.5 times | IF-TD, MW (late) |
| (0, 1) | -0.244 | -1 | -0.378, 3.5 times | IF-TD, MW (late) |
| (1, 1) | -0.054 | 0 | +0.107, 1.0 times | IF-TD about half the time (card ARL S4b), loss of lock if set |
| (2, 2) | -0.108 | 0 | +0.214, 2.0 times | IF-TD (silent at S30000SIM, above) |
| (4, 5) | -0.460 | -1 | +0.050, 0.47 times | MW only, late; nothing at its epoch (card PSF) |
| (3, 4) | -0.406 | -1 | -0.057, 0.53 times | MW only, late |
| (7, 9) | -0.866 | -2 | -0.006, 0.06 times | MW (two cycles) |
| (5, 4) | -0.025 | +1 | +0.912, 8.5 times | IF-TD, MW |
| (25, 0) | +4.757 | +25 | +12.11 | IF-TD, MW at the epoch |

The receiver's loss-of-lock flag sees any slip the receiver marks. After the solve: the held-link monitor (held links
only) and, with card PSF, a post-fit test of every warm link.

(c) Detection at 1 s on stations that publish 1 s files, as input to the roadmap's variable-rate step: the 1 s RINEX of
those stations (IGS high-rate files, 15-minute blocks); a slip pass that reads them at 1 s between the 30 s estimation
epochs and hands its verdicts (link, bands, epoch) to the next estimation epoch's slip funnel; the arc's GF reference
and scale kept at 1 s; the trigger's floor re-read at 1 s, where the ionosphere moves the GF by millimetres per step;
memory and time for 30 times the raw rows on those stations only. The real-time engine already receives 1 Hz streams
(RTCM). No download was made.

## 2026-12-02: the owner's table, the open cell (from card PSF2)

Card PSF2's E2 second round confines the post-fit flag to float links: on a held link a single epoch's step cannot
tell a slip from noise (the ladder's slip 12.5 mm against false releases up to 11.9 mm; the integer-pair footprints
are dense near zero; a step-and-stay reading separates neither). The consequence for the trigger-off posture of the
owner's table:

| case | trigger on (reference) | trigger off at 30 s, with the float-only flag |
|---|---|---|
| a (+4, +5) slip on a float link | the trigger at its epoch | the post-fit flag at its epoch |
| a (+4, +5) slip on a held link | the trigger at its epoch (ladder: 0 wrong) | **open: no same-epoch detector.** 6 wrong held link-epochs on the ladder; E1's single-epoch tier sees only the first epoch (the held IF residual 32.5 mm, then decaying under 22 mm against a 3.3 mm MAD), its level tier about 16 epochs later |

The candidate for the open cell is card GFI's hybrid (the joint form of the geometry-free and post-fit evidence with
the same-epoch ionosphere reference), or the raw geometry-free jump read in cycles of the pair. Until one is built and
measured, switching the trigger off at 30 s leaves this case uncovered.
