# PSF: a post-fit slip flag with a repeated update

**STATUS**

- **id:** PSF
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01. The author's design for the slips the 30 s pre-solve detectors miss: "the post-fit residuals should flag it. We just need a new Kalman update afterward." Reading p0 (no build) shows the signature: the simulator's (+4, +5) slip leaves +10.9 mm on the link's post-fit phase along the direction the slant ionosphere cannot absorb at the slip epoch (64 % of the 16.9 mm estimate), decaying to 3 to 4 mm over ten epochs. Design: a new response class of the within-epoch RAIM tier on the one-epoch change of that projection, scaled by the station's own trailing scale and tested at a stated false-trip rate against the empirical quantile of the other warm links; the link re-floated and the epoch's update repeated. Bars p1 to p6 registered before the build. Built (float links, `9f8b523`, `171299e`): p1 met; with the trigger off the flag catches the (+4, +5) slip at its epoch and removes day 147's MBAR00UGA damage (208 contradicted minutes against 248 and 751), keeping most of the trigger-off held-share gain; p2, p3 and p4 missed by the letter (the slip epoch's own held row, a false rate 1.5 times alpha on the clean simulator, no bar in a cold start's first 2 h). The held-link use is read (GUAM00GUM G09 above the bar from 02:17), not built. 2026-12-01 night, the author's rulings (a test for new stations and real time; a robust statistical method with a cold-start fallback): the pooled bar and the order-statistic bar are replaced by Student's t on the same epoch's cross-section (network/qc/CrossSectionTest); E1, the held-link monitor, built in that form (a5b7144: single-epoch tier 4 running, level tier 7, both derived; fixed rule as the named fallback below 100 held links); its six checks read: identical when off, ladder and clean simulator clean, GUAM G09 unchanged, day 145 one level-tier trip back on the same integers and the fixed rule's 4 releases (30 to 50 mm, truth unknown) not made. E2 and the G06 item planned in the same form.
- **dates in the text:** 2026-12-01
- **knobs / posture:** new key to be built (`network.raim_postfit_slip`, default off); nothing armed.
- **code:** to be built on branch `qc/gf-burst-2026-12-01` (card GFB's branch).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gfb_*` (p0's runs) and `_rap_psf_*`; scripts and outputs `D:/GnssProcessorSupport/gates/gf_burst/` (`p0.py`, `detprob.py`, `detprob2.py`, `tails.py`, `tails2.py`).
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), after card GFB; the author's words of 2026-12-01 (in the managing chat).

**Outcome.** The float-link post-fit flag is built, default off. With the geometry-free trigger off it catches the (+4, +5) slip at its epoch and removes the measured field harm of switching the trigger off (day 147: 208 contradicted minutes against the control's 248), at a false rate of 1.5e-4 on the clean simulator. Its open points by the letter are the slip epoch's own held row, the bar's two blind hours at a cold start and that false rate. With the trigger on as well, the ladder is clean at a held-share cost of 0.3 to 0.6 point. The held-link use is read on the five days and not yet built.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

With the geometry-free trigger off at 30 s (the author's rule, card GFB), the (+4, +5) slip of the simulator's ladder
(S8) is flagged by no pre-solve detector: MW moves one wide-lane cycle but its detector does not flag within ten epochs,
and the ionosphere-free time difference sees 0.050 m against its 0.107 m floor. The author: "Although the (+4,+5) slip
is invisible to the MWWL and iono-free detectors, the post-fit residuals should flag it. We just need a new Kalman
update afterward." Can a post-fit flag, in the data's own scale and with no fixed floor, catch it at its epoch, re-float
the link and repeat the epoch's update, without the ionosphere driving false flags?

## 2. Reading p0: the signature in the engine

With a free slant ionosphere, a slip (n1, n2) leaves on the link's two phases only the part the ionosphere cannot
absorb, along u = (mu2, -1) / sqrt(1 + mu2^2), mu2 = (f1/f2)^2 = (77/60)^2: size (mu2 n1 lambda1 - n2 lambda2) /
sqrt(1 + mu2^2). Estimate for (+4, +5): 16.9 mm (+14.4 mm on L1, -8.8 mm on L2); (1, 1) 35.9 mm, (3, 4) 19.0 mm,
(5, 6) 52.8 mm, (7, 9) 2.1 mm (two wide-lane cycles, MW's to see).

The engine (`gates/gf_burst/p0.py`, output `p0.txt`; post-fit rows `network_pf_rows.csv`): the S8 link, S01000SIM G05
at 46 degrees, slip at 270000, in `_rap_gfb_s6_inj_gfoff` (the ladder, trigger off):

| epoch from the slip | -2 | -1 | 0 | +1 | +2 | +3 | +4 | +5 | +6 | +7 | +8 | +9 | +10 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| L1C (mm) | -0.6 | -1.4 | +9.4 | +6.5 | +6.2 | +5.4 | +3.8 | +3.5 | +3.5 | +3.5 | +3.0 | +2.6 | +3.4 |
| L2W (mm) | +0.4 | +0.8 | -5.6 | -3.8 | -3.6 | -3.2 | -2.2 | -2.1 | -2.0 | -2.0 | -1.6 | -1.5 | -2.0 |
| projection on u (mm) | -0.7 | -1.6 | +10.9 | +7.5 | +7.2 | +6.3 | +4.4 | +4.0 | +4.0 | +4.0 | +3.4 | +3.0 | +4.0 |

The direction agrees with the estimate (L1 over L2 -1.68 against -1.64). The size does not stand: 10.9 mm at the slip
epoch (64 % of the estimate), halving over about four epochs and settling near 3 to 4 mm. Where the engine departs from
the estimate: the link's own float ambiguities carry a variance, so the slip epoch's update already moves them toward
the slipped phase, and each later update moves them further (the carry's variance; the estimate assumed ambiguities
that stand until reset). The same link with the trigger on (`_rap_gfb_s6_inj_off`, re-floated at the epoch) reads
0.0 mm at the slip epoch and under 1 mm after; on the clean simulator (`_rap_gfb_s6_gfoff`) -0.4 to -2.2 mm.

Ordinary warm links (hours 2 to 6, every link but the injected ones): the projection's robust scale (1.4826 MAD) by
elevation band, simulator / field day 144: 15 to 20 degrees 3.2 / 1.9 mm, 20 to 30 2.6 / 1.3, 30 to 45 1.8 / 0.9,
45 to 60 1.3 / 0.6, 60 to 90 1.0 / 0.5 mm.

## 3. What exists, and why it did not catch S8 (read from the code)

- **Within-epoch RAIM, tier T2** (`src/core/network/qc/RaimWithinEpoch.cpp`; keys `network.raim_within_epoch`,
  `raim_sigma0_trigger` 3.0, `raim_k_sigma` 6.0, `raim_withhold_sigma0` 6.0): a whitened per-row residual on every warm
  carried link, a network sigma0 = max(1, 1.4826 x median of the pool); the adaptation loop runs only while sigma0
  exceeds 3.0, then chooses culprits by a median polish at 6 sigma0, re-floats an arc, a satellite or excludes a
  station, and re-solves the epoch (`weReplay`, up to `kMaxAdapt` = 5 re-solves). One link at 17 mm cannot move a
  network median, so sigma0 never exceeds 3 and the loop never starts.
- **Block-Baarda census** (`network/qc/BlockBaarda`, `block_baarda_estimable`, report bound 4.0): a block test per line
  of sight on the estimable directions (the slant-ionosphere direction dropped), every tenth epoch, measure only. It
  saw S8: `BLOCKBAARDA block_outlier` at 270060 (13.3 against 4.0), 270660 and 271260, and acted on nothing.
- **The ring fix's held-link monitor** (`kRingFixMonitorBoundM` 0.03 m on `kRingFixMonitorEpochs` 4): the held link's
  ionosphere-free post-fit residual (about 50 mm for (+4, +5) at the estimate, less after absorption), held links only,
  release at the next epoch, no repeated update. In `_rap_gfb_s6_inj_gfoff` the S8 link was held: it stood 6 epochs on
  the pre-slip integer and then entered the tree as the satellite's edge (RINGFIX to_tree, CHAIN rehost, 270180), kept
  on that integer, so it left the audited held links while staying in the satellite's frame.
- **The hold check of card HLA**: offline; its engine form `network.ring_fix.sign_release` (the 30-minute narrow-lane
  mean against other held links, |z| above 5 for 20 epochs) is off in the reference, held links only, and needs about
  24 minutes.
- **The bad-epoch response (card BER)**: a response, not a detector (the drop variance of an arc a detector latched);
  nothing latched S8.
- **RAIM T4** (post-solve isolated-arc refloat, `network/qc/Raim.cpp`): the same pool and network sigma0 as T2, the
  refloat for the next epoch, no repeated update.

So the post-fit evidence exists (the block-Baarda census sees it at +2 epochs), but no mechanism that acts reads it at
the slip epoch, and the one that repeats the update (T2) is gated on a network sigma0 that one slip cannot raise.

## 4. The statistic

For each warm carried link with both bands, after the epoch's solve:

- the projection of its post-fit phase on u: p = u . (r1, r2), the residuals T2's assessment already forms;
- the statistic is its one-epoch change, dp = p(t) - p(t-1), on a link observed at both epochs. The change, not the
  level: a standing per-link offset (multipath, a station's own bias) cancels, a slip is a step. In p0 the S8 step is
  12.5 mm (-1.6 to +10.9);
- scaled by s, the station's own robust scale: 1.4826 x MAD of the dp of the station's other warm links in the same
  elevation band over the previous 60 epochs (30 minutes), at least 50 values (else no statistic, counted). The
  elevation bands are those of the ring fix's sign test (`kRingFixSignBands`: 0 to 20, 20 to 35, 35 to 50, 50 to 90
  degrees). The scale is frozen during an episode: a link that flagged leaves the station's pool until it is warm
  again;
- tested against a threshold that holds a stated false-trip rate alpha per warm link-epoch: the empirical (1 - alpha)
  quantile of z = |dp| / s over the network's other warm links of the trailing window (links with a re-level, release,
  hold change or slip flag at that epoch or the one before left out of the pool), at least 10 / alpha values, else no
  statistic and a counter. No fixed floor and no normal assumption: the reading below shows why.

**Why an empirical quantile.** On recorded control noise (`detprob.py`, `detprob2.py`, `tails.py`, `tails2.py`) the
statistic's tail is far from normal. At the normal quantile for alpha 1e-5 (4.42) the clean-row rate is 1.7e-4 to 2.6e-4
on the simulator and 2e-3 to 9e-3 on field days 144 and 146, even with the station's own scale. The empirical
quantiles of z: simulator 3.7 / 4.6 / 5.9 at 1e-3 / 1e-4 / 1e-5; field day 144 5.0 / 9.0 / 20.3; day 146 5.1 / 7.8 /
51.9 (the station-scale form). About 20 % of the field's tail rows sit at an event of the link within an epoch; the rest
spread over stations (CAS100ATA, DARW00AUS, LCK400IND, GUAM00GUM, CPVG00CPV, CHUR00CAN lead), mostly on held links;
whether part of it is real small slips the field has no truth to tell.

**alpha = 1e-4 per warm link-epoch.** About 0.05 re-floats per epoch on a 55-station GPS network (about 500 warm links),
36 per 6 h: a tenth of what the geometry-free trigger re-floats on the 2026 days (304 to 870 warm re-floats per 6 h,
card GFB f4). The window then needs 10^5 values, about 100 minutes of the network. Named: alpha (this rationale), the 60
epochs and 50 values of the station scale, the 10 / alpha values of the quantile, the elevation bands (the sign test's).

**Detection at its epoch**, on recorded noise with the slip-epoch signature (the estimate times p0's 0.645), band scale,
normal threshold (an upper bound on what the empirical threshold detects on the field): simulator (4, 5) 32 % below 20
degrees, 72 % at 20 to 30, 100 % above 30; (3, 4) 48 / 87 / 100 %; (1, 1) and (5, 6) 100 %; (7, 9) 0 to 1 % (MW's). Day
144 (4, 5) 79 % below 20, 98 % at 20 to 30, 100 % above. With the field's empirical threshold (about 9 against 4.4), the
field detection of the (4, 5) and (3, 4) signatures falls below about 35 degrees; a slip missed at its epoch leaves a
3 to 4 mm standing level that a one-epoch change does not see again, and the held-link monitor (above) is then the
next line.

## 5. The response

A new response class of T2 in `network/qc/RaimWithinEpoch` (the solve banner names it as the home of a new T2 response,
one owner for the re-solve): after the solve, the links whose z exceeds the threshold, largest first, one link per pass:
the link's carried ambiguities on both bands are re-floated at that station (T2's per-station arc culprit), and the
epoch is re-solved (`weReplay`); the statistic is re-formed from the new residuals with the scale and threshold frozen
for the epoch, and the next link taken, until no link flags. Bound: T2's own `kMaxAdapt` (5 re-solves per epoch), shared
with T2's other classes; links still flagging at the bound are counted and tested again at the next epoch. Reset, not
repair: no integer is applied. Every epoch is emitted (T2's withhold stays its own, on sigma0 above 6). Both edges are
events with identities and counters: the flag (station, satellite, band, z, threshold, scale) and the re-coupling
(the link warm again, and its next ring-fix decision). The re-float acts through T2's re-solve, the only same-epoch
path; the next epoch's slip funnel receives the re-floated arcs as a deferred producer of its own (as the innovation
gate's deferred flags do), so the funnel names the slip. Run-end counters in T2's own report.

## 6. Bars (the order's, registered before the build's runs)

All with the geometry-free trigger off, the new key on, against the same-build control with the trigger on:

- p1. Key off: products and traces identical to the control with the same trigger setting.
- p2. Slip ladder: every slip is flagged at its epoch by some detector, the new one included; 0 wrong held link-epochs
  on the ladder; per slip the detector and the delay in epochs.
- p3. Clean simulator 6 h: 0 wrong held; the new flag's rate on truth-clean links inside the binomial 95 % interval of
  the stated false-trip rate; held share within 0.5 point of the control.
- p4. Field, five days: the new flag's rate per 1,000 warm link-epochs at the five high-latitude stations in day 146's
  hours 1 to 2 inside the interval of the same stations' rate in hours 3 to 6 (the test that the statistic is free of
  the ionosphere); the 6 real clusters flagged at the first epoch by some detector or the integers afterwards equal the
  control's; contradicted held minutes per 1,000 held link-epochs not above the control; frame-free integers outside
  flagged links 0 different.
- p5. The 85 fixing starts against `agu3_re26c0lx`: settled not above 3.32 cm, to 10 cm not above 41.5 min, share of
  epochs with a hold not below 39.2 %; each start worse by more than 0.3 cm listed.
- p6. Reported, no bar: repeated updates per run and wall time per epoch against the control.

One table for the owner at the end: control (trigger on), trigger off, trigger off with the post-fit flag.

---

## 2026-12-01 (later): design addendum before the build: the user's screen as the model, one post-fit link test for float and held links, no floor, the held case GUAM00GUM G09, bars h1 to h4

The managing session's addition, after the author's words of 2026-12-01: "I thought we already had a post-fit phase
residual evaluation for the user. Also, is the 30 mm phase a fixed threshold? I prefer if we can move away from the
fixed threshold approach where reasonable."

**1. The user's screen is the model.** `KalmanFilter::validatePostFitResiduals` (`src/core/filter/KalmanPostFitQc.cpp`,
stages listed in `include/filter/KalmanPostFitQc.hpp`) runs per rebuild pass: S5 `selectGateRow_` (the worst
standardized post-fit row against the sigma gate, or the Baarda w-test when armed), S6 `dispatchWorstRow_` with
`respondToPhaseOutlier_` (a phase row above it has its ambiguity reset on every frequency of the satellite; responses in
`KalmanOutlierResponse.cpp`), a rebuild of the measurement update, repeated until a pass is clean, with S7
`completeResetBackstop_` behind it. The network test takes the same order and the same words: select the gate link
(the worst statistic), dispatch it (reset every band of the link: its carried ambiguities re-floated), rebuild (the
epoch re-solved), repeat until clean; counters named as the user's (outlier found, phase reset, rebuild pass). Where
the two differ, and why:

- the residual: the user tests each band's row; the network tests the projection on u, since the free slant ionosphere
  absorbs the rest of a slip (section 2) and a per-band row would read the absorbed part as noise;
- the scale: the user standardizes by the row's formal sigma; the network divides by a robust scale from other links,
  because the field's post-fit tail is far from normal (section 4) and card HLA found the stated sigma of a float is
  not its uncertainty where post-fit rows are correlated in time;
- the bar: the user's sigma gate is a fixed multiple; the network's is the empirical (1 - alpha) quantile of the other
  links' statistic at a stated false-trip rate;
- the bound: the user rebuilds until clean (with the complete-reset backstop); the network shares T2's `kMaxAdapt`
  re-solves.

**2. One owner: the network's post-fit link test, for float and held links.** PSF's statistic is the network's single
post-fit test of a link, in two uses behind two keys, both off by default and measured apart:

- float links (the slip flag, `network.raim_postfit_slip`): the one-epoch change dp (a slip is a step);
- held links (`network.ring_fix.postfit_monitor`, the replacement of the fixed 30 mm for 4 epochs,
  `kRingFixMonitorBoundM` and `kRingFixMonitorEpochs`): the level p, since a wrong hold is a standing level, not a step
  (case below), divided by the class scale of `RingFixWindow` (`include/network/ar/RingFixWindow.hpp`: 1.4826 x MAD of
  the other links of the receiver class, system and pair over the trailing hour, the link's own residuals never in it,
  frozen while a link of the class is in an episode, no statistic with fewer than `kRingFixWindowMinOthers` others).
  That monitor's residual is the ionosphere-free post-fit residual, which on two bands is the same direction as p
  scaled by sqrt(1 + mu2^2) / (mu2 - 1) = 3.22, so its class scale serves unchanged; no second scale is built. The bar is
  the empirical (1 - alpha) quantile of the other held links' |p| / s; its value on the field, and the time form (one
  epoch, or the trailing mean the sign test uses), are read on recorded held links before the held-link build, as the
  float use's were (section 4).

**3. No wavelength-fraction floor.** The user's phase reset sits behind a quarter-cycle floor
(`estimation.pivot_slip_min_cycles` 0.25, with `enable_subcycle_slip_suppression`): about 48 mm on L1. The (+4, +5)
signature is +9.4 mm on L1 and -5.6 mm on L2 at its epoch (p0), far under it; such a floor would defeat this card, so the
network test has none.

**4. The held case GUAM00GUM G09** (day 146, held 01:06 to 05:37, a hold the phase contradicts, card HLA2;
`gates/gf_burst/guam.py`, control `_rap_gfb_ctl_n146_6`). On two bands the held link's ionosphere-free residual, the
sign test's narrow-lane quantity b and PSF's projection p lie along the same direction (mu2, -1) and differ only in
scale (IF = 3.22 p; b = mu2 (mu2 r1 - r2) / (1 + mu2^2), proportional too); what separates them is the time form:

| epoch | elevation | p (mm) | p over the other held links' level scale | dp (mm), its scale | IF residual (mm) |
|---|---|---|---|---|---|
| 01:30 | 32 | -2.6 | -2.6 | +1.0, 1.2 | -7.7 |
| 02:00 | 43 | -5.1 | -6.9 | +0.6, 0.8 | -15.1 |
| 03:00 | 63 | -4.1 | -7.7 | +0.1, 0.6 | -12.1 |
| 04:00 | 55 | -5.6 | -9.4 | -0.3, 0.6 | -16.5 |
| 05:00 | 30 | -3.9 | -3.5 | +2.1, 1.2 | -11.5 |
| 05:30 | 18 | -7.7 | -4.7 | -4.2, 1.7 | -22.9 |

Over the hold, p averages -4.5 mm and the IF residual peaks at 33 mm once, never 4 epochs past the fixed 30 mm. The
hold makes no step at its decision (the float sat near the wrong integer), so the step statistic dp does not see this
hold, and the level p does, at 7 to 9 times the other held links' scale from 02:00 at 40 to 60 degrees. That is why the
held use takes the level and the float use the step. The class CUSUM of `RingFixWindow` on the IF residual misses it
(card HLA3); the sign test's 30-minute mean of b, the same direction averaged, separates it (card HLA3).

**5. Bars for the held-link use** (the order's, registered before its runs; p1 to p6 stand for the float use):

- h1. Key off: identical.
- h2. Simulator with the planted errors of card HLA2: every plant released no later than under the fixed monitor;
  plant D (33.5 min under the release with no limit, never under 0.10) released; 0 wrong held on the clean simulator and
  no release of a right hold there.
- h3. Field, five days, against the fixed monitor: contradicted held minutes per 1,000 held link-epochs not above; the
  false-trip rate on held links that come back on the same integers stated against the rate the level was set for;
  held share hours 3 to 6 reported per day.
- h4. The 85 fixing starts: settled not above 3.32 cm, to 10 cm not above 41.5 min, hold share not below 39.2 %.

---

## 2026-12-01 (later): four points on method, before the runs (the managing session's go for the build)

Computed on the five days' controls (`_rap_gfb_ctl_n<doy>_6`, trigger on) and the clean simulator (`_rap_gfb_s6_gfoff`)
with the statistic as built (`gates/gf_burst/psf_method.py`, output `psf_method.txt`, table `psf_minstep.csv`). The pool
here is every warm link-epoch with a step and a station scale and no event of the link at that epoch or the one before;
the engine pools the same minus links freed by a detector this epoch (it cannot see a ring-fix state change inside the
solve).

**1. The false-trip rate.** About 405 warm link-epochs per epoch enter the pool on the field (445 on the simulator), so
the false flags per day are:

| alpha | field (per day, 55 stations) | simulator (60 stations) | the empirical bar on the field (z) |
|---|---|---|---|
| 1e-3 | 1,160 to 1,173 | 1,280 | 5.1 to 5.3 |
| **1e-4** | **116 to 117** | **128** | **7.6 to 8.8** |
| 1e-5 | 12 | 13 | 11.1 to 17.6 |

Against the trigger's warm re-floats on the 2026 days (304 to 870 per 6 h, about 1,200 to 3,500 per day, card GFB f4), 1e-4
costs a tenth or less; 1e-3 costs about as much as the trigger. What it must see: the (+4, +5) slip's 10.9 mm at its
epoch, which at 1e-4 is above the bar's step everywhere at 35 degrees and up (point 3); at 1e-5 the bar rises by half
again and the 20 to 50 degree bands lose most of it. The choice is the middle of the three, not fitted to a result.

**2. The empirical quantile.** Estimated from the pool of the network's other warm links over the trailing values (the
engine's pool holds the last 10 / alpha = 100,000 values, about 2 h of the network at 30 s); the bar is the
(1 - alpha) order statistic of that pool, ten values beyond it. Its spread, read over successive half-overlapping
windows of 100,000 values: field 7.1 to 10.6 (medians 7.6 to 9.4 by day), simulator 4.5 to 5.5 (median 4.6). Before the
pool holds 100,000 values (the run's first 2 h, and after a resume) there is no test; each such epoch is counted
(`no_bar`). The bar and the station scales are frozen for the epoch's passes; a flagged link's steps stay out of every
pool for its episode (600 s), so a slip cannot raise the bar that judges it.

**3. What the test can see on the field.** The smallest projected step above the bar (the day's quantile times the
station-band scale, median over the five days; full table in `psf_minstep.csv`): median over the 55 stations 17.2 mm
below 20 degrees, 11.0 mm at 20 to 35, 7.1 mm at 35 to 50, 4.7 mm at 50 to 90; the (+4, +5) slip's 10.9 mm is above the
bar on 5 of 55 stations below 20 degrees, 26 of 55 at 20 to 35, 53 of 55 at 35 to 50 and 55 of 55 at 50 and up (the
simulator: 13.5, 9.5, 6.2 and 4.3 mm). Stated plainly: below 20 degrees on 50 of 55 stations, and at 20 to 35 degrees
on about half, the (+4, +5) slip is not detectable at its epoch at 30 s by this test (the worst: DARW00AUS, SYOG00ATA,
BOGT00COL, CPVG00CPV, VOIM00MDG above 23 mm below 20 degrees). This is input to the 1 s detection note of card GFB.

**4. A one-epoch change across a data gap.** The step needs the link at the previous processed epoch (30 s plus 1 s
tolerance); across a gap there is no statistic (counted `no_step`), and the link re-enters the pools one epoch after it
returns. A slip across a gap is the carry's gap rule's: the gap re-entry response (`network.cycle_slip.gap_reentry_relevel`,
per signal) re-levels a returning arc that the raw level or the loss-of-lock flag says did not survive the break, and
the phase-leveling carry gives up a carry beyond `network.phase_leveling_max_gap_s` (900 s in the reference). The
case MBAR00UGA G13 at 02:21 on day 147 is not a gap: the link is present at 267630, 267660 and 267690 (raw GF -6.736,
+9.610, +9.123 m; no loss-of-lock flag), so the one-epoch change applies there (a step of metres). That slip went
unflagged by MW and IF-TD because the clock-datum station has neither detector under the eq34 chain (the diagnosis,
card GFB's hand-over note and below).

**The lineage's user baseline.** The user bars stay against `agu3_re26c0lx` as registered; the lineage has since armed
the release with no limit (starts `agu3_rgsrl00x`: 3.14 cm, 40.5 min, 42.8 %), so the integration session will measure
the sum.

**Diagnosis, alongside (reading and replay; not built).** The (2, 2) and repeated (2, 0) slips at S30000SIM and the
16.35 m step at MBAR00UGA share one cause, a code defect: under the eq34 chain the clock-datum station (station 0:
S30000SIM on the simulator, MBAR00UGA on the field) has no MW and no IF-TD detector. `ApplicationNetworkSetup.cpp:1180`
and `:1213` build them only on the raw `network.phase_datum_prioritized` key, which the eq34 chain leaves false, while
the slip loops visit station 0 (`Knobs.cpp:407`: prioritized = raw or eq34, `i_lo` = 0); `network_if_slip.csv` holds no
row of S30000SIM or MBAR00UGA (about 5,000 for every other station). Proposed repair, awaiting the managing session's
word: build both detectors for station 0 when the datum is eq34. Its bar: the ladder replay flags the three slips at
S30000SIM by IF-TD (and MW for the (2, 0)); day 147 flags MBAR00UGA G13 at 267660; legacy-pivot and
prioritized-without-eq34 arms identical; every eq34 arm changes output and needs a same-build golden comparison.

---

## 2026-12-01 (later): the float-link use built and measured; the held-link use read, not built

**Build.** `9f8b523` (`network.raim_postfit_slip`, default off; `network/qc/PostFitSlip.{hpp,cpp}`, the response class
in `RaimWithinEpoch.cpp`, run state `NetworkCarryState::postfit_slip`), then `171299e` (a link in its episode is still
tested, only kept out of the pools). Debug build and the full unit suite on `9f8b523`: 5,241 cases in 719 suites, 5,147
passed, 94 skipped, 0 failed; after `171299e` the PostFitSlip cases (5) pass. `nom_n4_verify.py --whole` and
`nom_epoch_lint.py` PASS. Engines `gnss_processor_psf1201.exe` (sha256 b7430164bff9f36e2826202e9171698fc4d9b2dea8954e5ffbb40165cc740609)
and `gnss_processor_psf1201b.exe` (e2afc7cd4cdbf71415d382a68900cac707a74c8a58bf7c094e0ed86ee4b9ab83, the episode fix,
used for the second ladder run only). Every run exit 0 with every epoch emitted; run queue at priority 3, 4 threads.
Grader `gates/gf_burst/grade_psf.py` (output `grade_psf.log`, `psf_days.csv`); the ladder grader's accumulation of a
repeated slip includes the slip epoch's own held row (corrected before this reading; it had graded the repeated slip's
right re-decision as wrong).

**The rule of evidence of 2026-12-01** (development on short runs, one full row per card) arrived when 12 of the 16
runs of the ticket had run; the last four finished. No full row and no user start was queued after it. The five-day rows
below were run before the rule and are read as development readings, not as the card's adoption row.

| bar | result (trigger off, flag on) |
|---|---|
| p1, key off identical | met: `nom_td_gate.py --whole` RESULT IDENTICAL on the 2 h simulator and day-145 pairs against `gfb1201` (`p1.txt`) |
| p2, the slip ladder | NOT MET by the letter: every slip flagged at its epoch except the repeated (2, 0) at S30000SIM 280830 (no detector; the link was re-floated 30 s earlier and its free float absorbs the step, so no wrong hold follows); 3 wrong held link-epochs, each the slip epoch's own held row of S8, the (2, 2) and the first (2, 0) (the ring fix holds through the epoch and releases at the next; the re-solved epoch emits the link re-floated) |
| p3, the clean simulator | 0 wrong held (215,207 right); held share hours 2 to 6 88.32 against 88.65 (-0.33: met); the flag's rate 47 over 318,609 tested link-epochs, 1.48e-4, against the binomial 95 % interval of 1e-4, 6.5e-5 to 1.4e-4: NOT MET by a hair |
| p4, five days | the 6 real clusters: integers after equal the control's (met); frame-free integers outside flagged links 0 different (met); contradicted minutes per 1,000 held link-epochs above the control on day 144 by 0.001 (140 minutes against 140, fewer held link-epochs): NOT MET by the letter; the ionosphere test (the five stations' rate in day 146's hours 1 and 2 against hours 3 to 6): not answerable on these runs, since the bar forms only once the pool holds 100,000 values (about 2 h): 0 link-epochs tested in hours 1 and 2: NOT MET by the letter |
| p5, the 85 starts | not run (the rule of evidence: one adoption row with both keys as intended) |
| p6, reported | phase resets (one re-solve each): clean simulator 47, ladder 50 per 6 h; the five days 60, 25, 37, 37, 42 per 6 h; wall times under queue load (243 to 1,220 s for a 6 h network) are not comparable to the control's |

**The owner's table** (same build; contradicted minutes, days 143 to 147; held share hours 3 to 6, %):

| reading | control (trigger on) | trigger off | trigger off + post-fit flag | trigger on + post-fit flag |
|---|---|---|---|---|
| slip ladder: wrong held link-epochs / slips flagged at their epoch | 0 / 9 of 9 | 8 / 5 of 9 | 3 / 8 of 9 | 0 / 9 of 9 |
| clean simulator: wrong held / held share h2-6 | 0 / 88.65 | 0 / 88.71 | 0 / 88.32 | 0 / 88.24 |
| contradicted minutes | 0, 140, 0, 272, 248 | 0, 140, 0, 298, 751 | 0, 140, 0, 272, 208 | 0, 140, 0, 272, 248 |
| held share h3-6 | 87.15, 87.56, 86.53, 86.13, 86.94 | 88.08, 88.36, 87.50, 86.83, 88.67 | 87.28, 88.11, 87.17, 86.49, 88.73 | 86.57, 87.13, 86.20, 85.86, 86.60 |
| post-fit flags per 6 h, days | - | - | 60, 25, 37, 37, 42 | 61, 42, 35, 34, 50 |
| the 85 starts | 3.32 cm / 41.5 min / 39.2 % (baseline) | 3.325 / 41.75 / 41.9 | not run | not run |

Reading: with the trigger off, the post-fit flag closes the measured harm of card GFB's f2 and f4 almost entirely: the
(+4, +5) slip is caught at its epoch (z 106 at the first (2, 0), the S8 step well above the bar), day 147's MBAR00UGA
damage disappears (208 contradicted minutes against the control's 248 and the trigger-off arm's 751), and the held
share keeps most of the trigger-off gain (+0.13 to +1.79 points over the control). With the trigger on as well, the
ladder is clean and the contradicted minutes equal the control's, at a held-share cost of 0.3 to 0.6 point (the two
responses re-float more links). Open by the letter: the slip epoch's own held row (a post-solve flag cannot release a
hold the ring fix applied before the solve), the bar's two blind hours at a cold start, and a false rate on the clean
simulator 1.5 times the stated one.

**The held-link use: read, not built.** On the five days' held links (`held_reading.py`, output `held_reading.txt`), the
level of the projection over the other held links' scale (same elevation band, trailing hour): one-epoch form, the
(1 - 1e-4) quantile 9.5 to 12.7; five-minute trailing mean, 5.4 to 11.8. GUAM00GUM G09 (day 146): the five-minute level's
median z 7.5, largest 10.5, above the day's 1e-4 bar (10.0) on 18 epochs from 02:17 (decided 01:05); the fixed 30 mm
for 4 epochs never trips on it. The held-link build (`network.ring_fix.postfit_monitor`: the five-minute level against
the empirical quantile of the other held links, the class scale of `RingFixWindow`) and its bars h1 to h4 are the next
step; not done in this stage.

---

## 2026-12-01 (later): the clock-datum station's slip detectors under eq34: built, bars d0 to d4

**The repair** (`75d571f`, key `network.cycle_slip.unpinned_station_detectors`, default off). One predicate with one
owner, `GnssConfig::networkStationNeedsSlipDetectors(is_pivot)` ("this station carries arcs that are not gauge-pinned,
so it needs the detectors"), read by both construction sites in `ApplicationNetworkSetup.cpp` (MW, with
`datum_station_detect` still OR-ed in; IF-TD). Its relation to `network.cycle_slip.datum_station_detect`:

- `datum_station_detect` builds the MW detector at the legacy pivot of the pivot datum, where every arc is
  gauge-pinned, and answers a slip there with a network re-reference; it is forced off under a prioritized or eq34
  datum (`Knobs.cpp:411`).
- Under the eq34 chain the pivot (station 0, the clock-datum station) carries arcs that are not gauge-pinned and the
  slip loops visit it from `i_lo` = 0, but its detectors were built only on the raw `phase_datum_prioritized` key.
- The new key builds both detectors there under eq34; their flags take the slip loops' ordinary refloat, the response
  of every other station. The legacy re-reference is untouched.

Engine `gnss_processor_psf1201c.exe` (sha256 e6c422e4a44142085d972215e1277c0e08f227dc857f17ed155a0985fbfe807e); runs
through the run queue at priority 2 (the managing session's turn), 3 at a time, every run exit 0 with every epoch
emitted. Grader `gates/gf_burst/grade_d.py` (output `grade_d.txt`), `d0.txt`, ladder by `ladder3.py`.

| bar | result |
|---|---|
| d0, key off identical (2 h simulator, 2 h day 145) | met: RESULT IDENTICAL on both against `gfb1201` |
| d1, ladder, trigger off, key on | met: IF-TD flags the (2, 2) at S30000SIM G29 (279000) and the (2, 0) at G12 (280800 and again 280830) at their epochs; S30000SIM now has 6,894 IF-TD trace rows (0 before). With the trigger on and the key on: 0 wrong held link-epochs, 9 of 9 slips flagged at their epoch. (Trigger off with the key: 6 wrong, all from the (+4, +5) slip, which MW and IF-TD cannot see by construction.) |
| d2, day 147 01:30 to 03:30, trigger off | met: with the key, MBAR00UGA G13's 16.35 m step at 267660 is flagged at its epoch by MW (wide-lane slip) and IF-TD, and the ring fix releases the link at that epoch (cause slip); without the key, only the gross-LOS cold declaration and RAIM's refloats react |
| d3, clean simulator 2 h, key on | met: 43,257 right, 0 WRONG held link-epochs; the datum station S30000SIM 1 flag, 0.395 per 1,000 link-epochs, inside the other stations' range (0 to 1.429; median 0) |
| d4, the datum station of each day | MBAR00UGA on all five days; its MW and IF-TD flags in the first 2 h (key on, trigger on): 63, 36, 29, 19, 1 (days 143 to 147), of which loss-of-lock flags 38, 21, 20, 14, 1; the top of the network on days 143 to 145 (other stations' median 3 to 4.5, largest 8 to 20) |

**For the integration session.** The key changes every eq34 run's output. On the field days its largest effect is
MBAR00UGA's own loss-of-lock flags, which had no detector to act through at the clock-datum station before: 14 to 38 per
2 h on days 143 to 146. Whether they are true slips was not read here; the station-credibility rule of the loss-of-lock
drain applies to them as to any station.


---

## 2026-12-01 (night): items E1 and E2 under the author's rulings: a robust statistical test of the same epoch

**The rulings.**
- 18:10: "The jump trigger needs to be suitable for new stations and for real-time, so we don't get to learn from
  previous historical days, or decades."
- 19:40: "The network starting cold without the test for its first 24 minutes is concerning. We should at least have
  some fallback to catch gross errors in the cold start condition. The held-link monitor as the second-largest value
  over the last several minutes seems ad-hoc. I prefer a statistical (robust) method."

The pooled bar of the first round (the (1 - 1e-4) quantile of 100,000 earlier values) goes. It left about 2 h with no
test, and it trimmed itself: flagged values stayed out of the pool, so the bar could only fall. At the flags of the
first round it fell 4.77 to 4.06 on the clean simulator and from about 9 to 6 on the field over hours 3 to 6, while the
simulator's flag rate rose 4, 8, 14, 21 per hour.

Every replay below reads the traces of the GPS-only reference row (`_rap_usd_s_6`, `_rap_usd_n143..147_6`) and the
ladder with the trigger off (`_rap_sd_s6_inj_goff`). Rates are counted on clean link-epochs, against a reference set
that holds every link of the epoch. Scripts and outputs: `D:/GnssProcessorSupport/gates/gf_burst/e12/cs_replay{,2..8}.py`,
`cs*.log`.

### 1. The form

**Detection.** A value x (the float link's one-epoch change dp of the projection p, or the held link's
ionosphere-free post-fit residual, or its 10-epoch mean) is standardized against the same epoch's values in its
elevation band: v = |x - median| / MAD. The MAD is the median absolute deviation, so the median of v is 1. Below the
band minimum, every band is taken together. The critical value is Student's t at a two-sided alpha = 1e-4:
t(nu; 1 - alpha/2) / t(nu; 0.75). Its degrees of freedom nu are those whose quantile ratio equals the cross-section's
ratio of a high quantile of v to its median.

**Identification.** The worst row beyond the critical value.

**Adaptation.** Float links: re-float and re-solve within the epoch (E2). Held links: a release at the next epoch,
cause monitor (E1).

One owner serves E1, E2 and the G06 item: `network/qc/CrossSectionTest` (standardization and tail), with
`math/StudentT` (incomplete beta, quantiles, nu from a quantile ratio).

**Why a named heavy-tailed distribution.** Under the normal critical value, the same-epoch standardized values flag 8
(simulator) to 100 (field) times the stated rate. Better standardization does not fix this:
- a station factor shrunk towards the network's still leaves 4e-3 on the field;
- station-centring and station-inflated scales are worse.

So the missing part is the tail, not a variance. Student's t with nu from the cross-section holds the rate. nu comes out
about 4.5 on the field and about 25 on the simulator.

| form (float step, alpha 1e-4) | clean simulator | five days | (+4, +5) at its epoch |
|---|---|---|---|
| normal, band scale | 7.9e-4 | 1.02 to 1.09e-2 | flagged |
| normal, band scale and station factor | 5.2e-4 | 3.9 to 4.3e-3 | flagged |
| t, nu on the 95 % point | 1.44e-4 | 0.55 to 1.24e-4 | flagged |
| **t, nu on the 99 % point** | **1.53e-4** (hourly 0.95 to 2.2e-4) | **0.76 to 1.50e-4** (hourly 0.4 to 2.4e-4) | **v 12.1 against about 6.8: flagged** |
| t with the station factor | 0.9e-4 | 2.1 to 4.7e-4 | flagged |

Day 146's five high-latitude stations, hours 1 and 2 against hours 3 to 6: 3.4e-4 against 3.5e-4 under the 99 % fit.
The order-statistic form left 5.3e-4 against 0.5e-4 there.

**The smallest step detected at power 0.8** (float step, 99 % fit, the run's median MAD and nu):

| elevation band | 0-20 deg | 20-35 deg | 35-50 deg | 50-90 deg |
|---|---|---|---|---|
| five days | 24 to 25 mm | 16 to 17 mm | 10 to 11 mm | 7 mm |
| clean simulator | 15 mm | 11 mm | 7 mm | 5 mm |

The (+4, +5) slip leaves 10.9 mm on p at its epoch in the engine (16.9 mm estimated, section 2). It is detected from 35
degrees on the field and from 20 degrees on the simulator.

**What covers the (+4, +5) slip below 20 degrees,** where this single-epoch test at 30 s does not detect it:
- The geometry-free arc-jump trigger, armed in the reference at 30 s, flags it. With the trigger on and the detector
  repair, the ladder's 9 slips are all flagged at their epochs with 0 wrong held link-epochs (bar d1).
- MW and IF-TD do not see it, by construction.
- A hold taken across such a slip leaves a standing residual, which the held level tier (E1) tests over the following
  epochs.
- The case belongs to card GFI's joint test and card GFB's 1 s note.

### 2. Where each size step comes from (the estimator, not the five days)

- **Under 8 values: no test.** A median absolute deviation of fewer than 8 values rests on 4 or fewer values, and one
  contaminated link moves it. From 8, the 50 % breakdown of the median and the MAD tolerates 3 bad links in the
  cross-section.
- **8 to 99 values: nu fixed at 3.** Below 100 values the 95 % point has fewer than 5 values beyond it, so the tail
  ratio cannot be estimated. nu = 3 is then the heaviest-tailed t with a finite variance. It bounds the measured tails
  from the heavy side (the field's per-epoch nu lies between 2.7 and 7.9 on 90 % of epochs), so the test there is a
  gross-error test: critical 36.6 MAD.
- **100 to 199 values: nu on the 95 % point.** At least 5 values lie beyond that point.
- **From 200 values: nu on the caller's fit point.** The float flag takes the 99 % point (at least 2 values beyond it),
  because that point lies nearer the 1e-4 tail the test uses, so the fitted nu describes the part of the distribution
  the critical value comes from. The replay confirms the choice: it closes the ionosphere-hour gap that the 95 % fit
  leaves (6.9e-4 against 3.0e-4).
- **The held tiers take the 95 % point.** Their cross-section is 250 to 300 links with a full level, so the 99 % point
  would rest on 2 or 3 values, and their persistence counts (below) guard the tail.

### 3. The persistence counts of the held tiers, derived

A tier releases a hold when its statistic stays beyond the critical value for k epochs running. The count is the
smallest k whose per-hold false-release probability is at most 1e-3 (about one false release per 1,000 holds, about one
per network-day on the field).

**Model.** Exceedances form clusters that start at rate p (1 - q) per epoch and reach length k with probability
q^(k-1), where:
- p is the per-link-epoch exceedance rate;
- q = P(exceed at t + 1 | exceed at t) is their continuation probability.

Over a hold of mean life H epochs, P = 1 - exp(-H p (1 - q) q^(k-1)). All three quantities are measured on the six
beds (`cs_replay8.py`).

The measured effective number of independent epochs in a 10-epoch mean is 2.4 on the simulator and 4.6 on the field
(from the residuals' autocorrelation within holds, lags 1 to 9: 0.65, 0.50, 0.38 ... on the simulator; 0.33, 0.17,
0.10 ... on the field). The cross-sections' MAD ratio gives the same, 2.4 and 4.0 to 4.3. This is why q is small for
the single-epoch tier and about 0.3 to 0.5 for the level.

| tier | worst bed (p, q, mean life) | P per hold at k = 1, 2, 3, 4, 5, 6, 7, 8 (model, worst bed) | measured, pooled over about 5,500 holds | derived k |
|---|---|---|---|---|
| single epoch | clean simulator (2.3e-4, 0.16, 232) | 4.3e-2, 7.0e-3, 1.1e-3, **1.8e-4**, 2.8e-5, ... | 3.0e-2, 2.5e-3, 5.3e-4, 0, ... | **4** (model; the measured fraction gives 3) |
| level | day 147 (4.0e-4, 0.54, 199) | 5.3e-2, 2.2e-2, 1.1e-2, 5.8e-3, 3.1e-3, 1.7e-3, **9.2e-4**, 5.0e-4 | 2.5e-2, 1.0e-2, 4.4e-3, 2.6e-3, 1.5e-3, 7.3e-4, 3.7e-4, 3.7e-4 | **7** (model; the measured fraction gives 6) |

The derivation keeps the single-epoch tier at 4 (the count built). It sets the level tier at 7, not the 10 built
earlier as "a second window that does not overlap the first"; the code now carries 7. On day 147 one hold stays beyond
the level's critical value for 15 epochs and more. It counts as a false release in the pooled measure, though it may be
a contradicted hold of that day (card HLA2 lists day-147 cases); E1's check on a field day reads it.

### 4. E1 as built (`network.ring_fix.postfit_monitor`, default off)

Two tiers against the other held links of the same epoch, in place of the fixed 30 mm for 4 epochs:
- single epoch: the ionosphere-free post-fit residual, 4 epochs running;
- level: its 10-epoch mean, 7 epochs running.

Triggers `postfit_gross` and `postfit_level`. The level needs its 10 epochs by definition; the single-epoch tier covers
a hold's first ones. The armed sign release is untouched.

**The named fallback.** From 8 to 99 held links (nu fixed at 3, critical 36.6 MAD, about 0.2 m), the fixed 30 mm rule
acts beside the t test. Below 8 links, the fixed rule acts alone. Reason (ratified by the managing session on
2026-12-01): in a small cross-section the statistical test is a gross test only, and the protection must not be less
than the reference's today. The run end counts trips by the t test (single epoch, level) and by the fallback apart.

Replayed held numbers (holds that would trip; the simulator's holds are all right):

| | single epoch, 4 running | level, 7 running |
|---|---|---|
| clean simulator | 0 of 909 | 0 of 892 (1 at 5 running) |
| days 143 to 147 | 0, 0, 0, 0, 1 | 0, 0, 2 (day 145, at 6), 0, 2 (day 147) |

GUAM00GUM G09:
- **Old day-146 control** (held on wrong integers from 01:06): level tier at 5 running 02:05:30, at 10 running
  02:25:00 (7 lies between); single-epoch tier 02:40:00. The fixed rule never trips it.
- **Base:** the sign release takes it at 01:39:30, and its re-hold never trips.

**Cold start: what protects the first minutes.**

| from | protection |
|---|---|
| the first epoch | the gross line-of-sight code screen with its 12 m cold bound; within-epoch RAIM with attribution (T2, withhold at sigma0 6.0); the slip detectors MW, IF-TD, LLI and the geometry-free jump trigger (station 0 included since the detector repair) |
| the first epoch with 8 links in the cross-section | the single-epoch post-fit test at t(3) (a gross-error test, 36.6 MAD), with the fixed rule beside it for held links |
| 100 links | nu estimated from the cross-section: the stated rate |
| held links | there are no holds before the ring fix's decision window; the single-epoch held tier starts with a hold's first epoch, the level tier with its 10th |

### 5. The order-statistic bar, kept as a record

It is the second largest of the other stations' values over the previous 23 min (float) or 15 min (held). It is a
distribution-free bound and held the rate: 1.05 to 1.28e-4 on the float step, and on the held level with 10 running, 1
right hold of 890 tripping on the simulator and 0 to 2 a field day. It was built (`15a77b1`), never run, and is not the
form adopted; its code is replaced in the same files.

### 6. E1's checks (registered before their runs)

Key on against the controls:
- identity pair with the key off: the 2 h simulator on `gnss_processor_int1201h.exe` and on the new engine;
- the 6 h ladder against `_rap_usd_lad_s_6`;
- the 2 h clean simulator against the identity run;
- day 146 from 00:00 to 03:30 against `_rap_sfc_n146_6`;
- day 145 6 h against `_rap_sfc_n145_6`.

Readings:
- identical when off;
- 0 wrong held on the simulator beds;
- every ladder slip flagged at its epoch, as in the control;
- the trips by tier and by the fallback, with the fate of each trip's integers, against the replay's counts;
- GUAM00GUM G09's release time and cause.

## 2026-12-01 (night, later): E1's six checks read (engine `gnss_processor_psf1201f.exe`, `a5b7144`)

Engine sha256 65f0ddfa882563d919fc11085660b05c8ad0163bd117c67604265cf7a7848caf. Six runs through the run queue at
priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `gates/gf_burst/e12/grade_e1.py` (output
`grade_e1.txt`); the ladder is graded with `ladder3.py`'s slip-aware grader, because the engine's own truth audit does
not carry injected slips (it reports 1,184 "wrong" held link-epochs on both ladders, all on the 8 slip links from about
15 min after each slip, which the slip-aware grader finds right).

| check | result |
|---|---|
| identity, key off (2 h simulator, `int1201h` against `psf1201f`) | RESULT IDENTICAL |
| ladder 6 h, key on, against `_rap_usd_lad_s_6` | 0 wrong held link-epochs in both; every slip flagged at its epoch in both (the geometry-free jump trigger on every slip, IF-TD on 8 of 9, MW on 2); 0 post-fit trips; the truth audit equal in both |
| clean simulator 2 h, key on | 43,270 right, 0 WRONG (equal to the key-off run); 0 trips of either tier; 0 fallback trips |
| day 146 00:00 to 03:30, key on, against `_rap_sfc_n146_6` | GUAM00GUM G09 identical to the control: held 01:05:30, released by the sign at 01:39:30, held again on -10 / -16 from 02:08:30, never tripped by either tier; the window's monitor releases identical (4, all by the sign); 0 post-fit trips |
| day 145 6 h, key on, against `_rap_sfc_n145_6` | monitor releases: control 9 by the sign and 4 by the fixed rule; key on 9 by the sign, 1 by the level tier and 0 by the fallback. The level-tier trip, GUAM00GUM G06 at 01:51:00 (14.4 MAD), came back on the same integers at 02:06:00 (a false release by the replay's definition, against a predicted 0 to 2 on this day). Held share hours 2 to 6 and 3 to 6 equal to the control to two decimals (86.53, 86.72) |

**What the fixed rule did on day 145 that E1 does not.** The fixed rule released LMMF00MTQ G13 (01:43), KIT300UZB G24
(03:36), SGOC00LKA G22 (04:01) and GUAM00GUM G09 (05:31) at 4 epochs above 30 mm (peaks 37 to 50 mm). None of the four
was decided again in either run, and day 145 has no truth, so whether those holds were wrong is not known. Under E1 they
stay held 10 to 17 min longer (KIT300UZB G24 is released at the same epoch by another cause; SGOC00LKA G22 by the sign
at 04:16:30). The reason: the held cross-section's MAD on day 145 is 1.72 mm (5 to 95 %, 1.37 to 1.97 mm) and the
single-epoch critical value runs 10 to 42 MAD with nu between 2.8 and 7.7 by hour (run-end course), about 17 to 73 mm;
a 37 to 50 mm episode of 4 or 5 epochs stays inside it. The statistical test is set for one false release per 1,000
holds on the measured tail; the fixed rule's 30 mm is about 17 MAD whatever the tail.

**Run-end telemetry (day 145):** 199,686 held link-epochs; tested 199,679 (single epoch) and 191,173 (level); 1,764
under the fixed rule before the first usable cross-section and in cold epochs (46 epochs at nu 3); trips by the t test
0 (single epoch) and 1 (level), by the fallback 0.


## 2026-12-01 (night, later): E1, the four links of day 145 and masking (`cs_replay9.py`, `cs_replay10.py`)

**The four links the fixed rule released on day 145 and E1 did not.** All four are on setting satellites in the last
minutes of their arcs:

| link | the fixed rule's release (control) | its elevation | the arc ends | under E1 |
|---|---|---|---|---|
| LMMF00MTQ G13 | 01:43:00 | 21.3 deg, setting | 01:59:30 at 15.2 deg (16.5 min later) | held to the arc's end |
| KIT300UZB G24 | 03:36:00 | the arc's last epoch, 18.6 deg | 03:35:30 | the same: the arc ends |
| SGOC00LKA G22 | 04:01:00 | 22.3 deg, setting | 04:20:00 at 15.2 deg (19 min later) | released by the sign at 04:16:30 |
| GUAM00GUM G09 | 05:11:00 | 27.2 deg, setting | 05:41:30 at 15.0 deg (30.5 min later) | held to the arc's end |

None was decided again in either run. Day 145 has no truth, so whether they were wrong is not known. The fixed rule's
releases on this day are low-elevation residual growth at the end of setting arcs (30 to 50 mm). The integration
session's row reads their contradicted minutes under E1.

**Masking.** The degrees of freedom come from the same cross-section, so bad links in it make the tail heavier and
raise the critical value for every link. Replayed by adding k bad links (12 or 25 MAD) to 120 real held cross-sections
of day 145 (median size 320 links): with the estimator as built (95 % point over the median, no floor), **6 bad links
(2 %) raise the critical value by half** (54.7 to 109.6 MAD in the all-band units of this reading), 10 more than
quadruple it, and from 15 the tail is read as Cauchy-like.

Leaving out the largest values does not help:
- trimming the top 1 % before the fit: also 6;
- leaving out values beyond the t(3) gross bound: also 6 (bad links at 12 to 25 MAD sit under it);
- fitting on the 90 % point: also 6, and it raises the clean rate (3.5e-4 against 2.3e-4 on day 145).

The breakdown of a tail estimate is set by the share of values beyond its fit point (5 % at q95), and the heavy tail's
quantile ratio is steep there. **The response: a floor nu >= 3 on the estimate** (the cold test's value, the heaviest t
with a finite variance). It caps what any number of bad links can mask at the gross test's critical value (36.6 MAD;
about twice the typical field value of 15 to 25 MAD). It changes no flag on clean data: rates identical with and
without it on the clean simulator and days 145 to 147, for the float flag (q99) and the held single-epoch tier (q95).
nu falls below 3 in 2.8 to 2.9 % of field epochs for the float cross-section and 11.8 to 14.2 % for the held one, and
none of those epochs has a clean value between the two critical values. Built in the shared routine
(`network/qc/CrossSectionTest`) with E2's commit; it applies to E1 and E2 alike.


## 2026-12-01 (night, later): E2, the post-fit flag in the t form: built and its four checks read

**Built** (`network.raim_postfit_slip`, default off). `qc/PostFitSlip` is reduced to:
- the projection;
- the step dp, the one-epoch change of the projection p;
- the pass's cross-section through `network/qc/CrossSectionTest`, with Student's t at 1e-4 and nu on the 99 % point,
  floored at 3;
- identification, the worst link beyond the critical value;
- the named station-wide and satellite-wide cases;
- the commit of the links' last projections.

Removed: the 100,000-value pool, its normal cold bar, the episodes and the station-band scale. Links freed by a
pre-solve detector, and links already dispatched in the epoch, are neither tested nor referenced. The within-epoch tier
keeps its order: detection, identification, adaptation (re-float, release the hold in the same epoch, re-solve),
repeated within `kMaxAdapt`.

The shared routine now floors nu at 3 (the masking reading above); this applies to E1 too and changes no flag on clean
data. Unit suite PostFitSlip rewritten (5 cases: the projection; the worst step identified; freed, dispatched and
unstepped links out; a station-wide step named, not flagged; the commit). CrossSectionTail gains the floor's case.

**Checks.** Engine `gnss_processor_psf1201g.exe`, sha256 a889f155dc162f1461600ab89c47f28289b7a4deeb401dc7e1babdcaa3f19aaf.
Four runs at priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `gates/gf_burst/e12/grade_e2.py`
(`grade_e2.txt`); the ladder uses the slip-aware grader.

| check | result |
|---|---|
| identity, key off (2 h simulator, `int1201h` against `psf1201g`) | RESULT IDENTICAL |
| p2, ladder 6 h, trigger off with the key on, against `_rap_usd_lad_s_6` (trigger on) | every slip flagged at its epoch; 0 wrong held link-epochs (control: also 0). The (+4, +5) slip at S01000SIM G05 is flagged by the new flag at its epoch (the control flags it by the geometry-free trigger); the others by IF-TD, MW and loss of lock |
| p3 short, clean simulator 2 h, trigger off with the key on | 43,073 right, 0 WRONG. Flags 6 and 8 in hours 1 and 2 against an expected 5.9 and 5.8 (95 % intervals 1.1 to 11.6): inside. No station-wide or satellite-wide case |
| p4 short, day 146 00:00 to 02:00 (the burst), trigger off with the key on | 16 flags. Five high-latitude stations: 6 of about 5,191 tested link-epochs in hour 1 (1.16 per 1,000) and 2 of about 5,081 in hour 2 (0.39); the other stations 0.06 and 0.11 per 1,000. The control's geometry-free trigger flags 444 times at the five stations in the same 2 h. No named case |

**The cost: hold releases.** Each flag on a held link releases the hold in its epoch (change (b) of the first round).
- Ladder: 40 holds released over 6 h. 32 came back on the same integers (false releases), 1 on other integers (the
  slip's link, rightly) and 6 were not held again.
- Clean simulator: 6 of 7 came back on the same integers.
- Held share: 88.09 against 88.55 on the ladder (hours 2 to 6) and 79.83 against 80.20 on the simulator (hour 2). This
  is the 0.3 to 0.6 point of the first round, now at the stated rate.
- The flag rate over the 6 h ladder is 63 per 347,000 tested link-epochs, 1.8e-4. One of the 63 is the slip.

**Readings against the bars as written.**
- p1: met.
- p2: met. Every slip is flagged at its epoch and 0 wrong.
- p3 short: met on 2 h (inside the interval each hour; 0 wrong; held share -0.37 point, inside 0.5).
- p4's ionosphere clause: predicted to miss, and it misses on hour 1. The five stations flag at 1.2e-3 against the
  others' 0.06e-3, ten times fewer flags than the trigger. Card GFI's same-epoch ionosphere reference is the input for
  that.
- p3, p4 and p5 at full length belong to the integration session's row.

**For the row's reading.** The false releases of right holds (32 of 40 on the ladder) are what the flag costs. Two
ways to reduce it, not built:
- (a) restrict the flag to float links, leaving held links to E1's single-epoch tier, which needs 4 epochs running;
  the (+4, +5) slip on a held link would then be held wrong for 3 epochs;
- (b) on a held link, release only when the flagged step agrees with an integer change of the pair (the step's size
  against the pair's (1, 1) and (1, 0) footprints).

---

**Continued in card PSF2** ([PSF2-HELD-MONITOR-SETTLE.md](PSF2-HELD-MONITOR-SETTLE.md)): this file reached the 60 KB bar; E1's second round and the settle test are there.
