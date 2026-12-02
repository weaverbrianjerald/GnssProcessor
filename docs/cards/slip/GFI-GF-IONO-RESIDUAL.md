# GFI: the geometry-free jump trigger at 30 s with a data-driven account of the ionospheric residual

**STATUS**

- **id:** GFI
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01. The arc-scoped geometry-free jump trigger (`network.cycle_slip.gf_arc_jump`) stays at 30 s: with it off, the simulator's (+4, +5) slip is caught by nothing and MBAR00UGA's 16.35 m step of day 147 is missed (card GFB, bars f2 and f4). Under a disturbed ionosphere it fires on the ionosphere: 43 flags per 1,000 link-epochs at five high-latitude stations on day 146, hours 1 and 2, most of them false (card GFB). Stage 1, an offline design by replay with no engine build and no engine run: candidates that account for the ionospheric residual from the data (the link's own prediction, the station's disturbance level at the epoch, the shape of a step, the agreement of the geometry-free, wide-lane and ionosphere-free combinations), each with no fixed floor and no chosen multiplier, graded against the simulator's slip ladder, a semi-synthetic set of slips planted in recorded phases and the real cases. Stage 2 (the build behind one key, off by default) waits for the managing session's word. Stage 1 read 2026-12-01: the joint test D (geometry-free step in the station's disturbance scale, wide lane and IF-TD in their own scales, one bar from alpha 1e-3) cuts the burst's false trips from 10.5 to 1.9 per 1,000 and detects every planted pair at 0.97 or more where the link has an ionosphere-free sample; on the IF-TD reference satellite (12 % of links) a (1,1) slip is not separable from the ionosphere at 30 s (0.16 against the present trigger's 0.23); bar b3 not met by the letter. Stage 2 (2026-12-01): built behind `network.cycle_slip.gf_arc_jump_joint_bar` (off); the old-base row stopped and void, the base moved by the clock-datum station's detector repair; the short checks for the turn on the new base registered (S1 to S5); the reference satellite stays a hole of its own. The turn on the new base (2026-12-01 night): S1 identity, S2 ladder, S3 burst rate (1.178 per 1,000) and S4 MBAR00UGA step all met; a bar learned inside the run in card PSF's form ratchets downward with this statistic (pool rule), and with every value pooled and a floor at 0 it does not equalize the days (factor 2.8 against 5.0). Continued in card [GFI2](GFI2-GF-CROSS-SECTION-TEST.md) (2026-12-01 night): stage 3, the test from the epoch's cross-section.
- **dates in the text:** 2026-12-01
- **knobs / posture:** none changed. A key for the build is named only in stage 2.
- **code:** none in stage 1. Card on branch `qc/gf-iono-2026-12-01` from the tip of `qc/gf-burst-2026-12-01` (`b2bf658`), worktree `D:/GnssProcessorSupport/worktrees/gf_iono`.
- **run dirs:** no new run. Read: `D:/GnssProcessorSupport/runs_gps/_rap_rft_ctl_n{144,146,147}_6` (the E26 bases of card GFB), `_rap_gfb_s6_on` and `_rap_gfb_s6_inj_on` (simulator, clean and with the slip ladder). Scripts and outputs: `D:/GnssProcessorSupport/gates/gf_iono/`.
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from the author's words of 2026-12-01 on the jump trigger: "The jump trigger probably needs some enhancement for the >1s sampling case. Even with a disturbed ionosphere, we can still use the phase gf combination, but need to be extra careful for the ionospheric residual (contamination). Some data-driven method seems suitable there."

**Outcome.** Stage 1 (2026-12-01, replay only). The joint test D weighs the geometry-free step by the station's current disturbance scale and asks the wide-lane and ionosphere-free steps to agree with an integer pair, at a bar set by a stated false-trip rate (1e-3). In day 146's burst it cuts false trips from 10.5 to 1.9 per 1,000 and detects every planted pair at 0.97 or more (present trigger: (1,1) 0.11). It flags the whole ladder and the same 5 of 7 real cases, MBAR00UGA included. Its limit is the reference satellite with no ionosphere-free sample, where (1,1) stays at 0.16. Bar b3 is not met by the letter; stage 2 waits.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Can a geometry-free slip check at 30 s keep the present trigger's detection of cycle slips while its false-trip rate
under a disturbed ionosphere stays at its quiet-hours level, with every number of the test a measured scale or the
consequence of a stated false-trip rate? If no candidate reaches it, the operating curve is the measured limit of the
geometry-free check at 30 s and the case for detection at 1 s.

## 2. What is known (card GFB, read 2026-12-01)

- The trigger (`include/network/slip/GfArcJump.hpp`): per arc, `r(t) = d(t) - d(t_c)` with `d` the one-epoch step of
  `GF = lambda1 L1 - lambda2 L2` (m) and `t_c` the arc's last clean step; a flag when `|r|` exceeds
  `max(0.04 m, 6 x 1.4826 x MAD)` of the arc's last 20 clean `r` (once 10 are held). On the E26 days the 0.04 m floor
  sets the bar on 79.6 % of tests and on 1,989 of 2,762 re-floats (card GFB's companion ranking,
  `gates/fixed_thresholds_gps_2026-12-01/BINDING.md`).
- It is a pure function of the recorded geometry-free phase: card GFB's replay (`gates/gf_burst/emu.py`) reproduces
  794 of the engine's 797 flags on day 146 and 363 of 363 on day 144.
- Day 146, hours 1 and 2, the five high-latitude stations (REYK00ISL, SYOG00ATA, CHUR00CAN, CAS100ATA, SCTB00ATA):
  444 trigger flags in 73 clusters, 6 real, 35 unchanged, 32 undecided. Day 144's high-latitude flags are the same
  population at a lower rate; a bound on the link's or the station's own variability alone removes both alike, and a
  second-detector witness at a chosen k was rejected as a chosen constant.
- Off at 30 s it does harm: the ladder's (+4, +5) slip gives 8 wrong held link-epochs, and MBAR00UGA G13 at 02:21 on
  day 147 (a 16.35 m geometry-free step) is seen by the trigger alone (contradicted minutes 751 against 248).

## 3. Method (fixed before any count)

### 3.1 The observables, per link and epoch, from the recorded traces

From `logs/network_slip_raw.csv` (`gf_m`, `mw_m`, `elev_deg`, `lli1`, `lli2`) and `logs/network_if_slip.csv`
(`dd_m`, `med_m`, `s_eff_m`, `elev_map`, `is_ref`) of the runs above, GPS only, 30 s:

- `d(t) = GF(t) - GF(t-1)` on a continuing arc (the next 30 s epoch, same signal pair, finite values; otherwise the arc
  restarts, as in the engine).
- The geometry-free residual `y_GF(t) = d(t) - d(t-1)` (the second difference; the present trigger's `r` with the
  previous step as reference).
- The wide-lane residual `y_MW(t) = MW(t) - median(MW over the arc's previous 20 epochs)` (at least 10).
- The ionosphere-free residual `y_IF(t) = dd_m - med_m`, the IF-TD detector's own centred sample (absent on the
  constellation's reference satellite, where `dd_m` is 0 by construction).

A slip `(n1, n2)` at epoch `t` moves them by `Delta_GF = n1 lambda1 - n2 lambda2`, `Delta_MW = lambda_WL (n1 - n2)`
and `Delta_IF = (f1^2 lambda1 n1 - f2^2 lambda2 n2) / (f1^2 - f2^2)` (m), at that epoch; the ionosphere moves the
geometry-free phase alone. All three are linear in the phases, so a slip is planted offline by adding its three steps
at one epoch.

### 3.2 The truth sets

a. **The simulator's slip ladder:** the thirteen injected events of `gates/gf_burst/inject_events.json` in the
   recorded phases of `_rap_gfb_s6_inj_on` ((1,1) at 56 and 19 degrees, (4,5), (25,0), (1,0), (0,1) with a loss-of-lock
   flag, (2,2), (2,0) twice in consecutive epochs). False trips on the clean simulator `_rap_gfb_s6_on`.
b. **The semi-synthetic set:** the recorded phases of the five high-latitude stations and of the five mid-latitude
   stations of card GFB (CEBR00ESP, WTZS00DEU, GOP600CZE, GOPE00CZE, WROC00POL), days 144 and 146, 6 h each.
   - **The clean background** (how the unplanted series is known clean): every GPS link-epoch of those stations except
     (i) the span of each card GFB cluster classed real or undecided, widened by 10 minutes each side, on its link;
     (ii) any epoch with a loss-of-lock flag on either band; (iii) any epoch at which MW, the loss-of-lock drain or
     IF-TD flagged the link in the engine run (`network_events.csv`); (iv) the first 20 epochs of each arc. The
     unchanged clusters stay in: they are the ionosphere the test must not trip on. The removed share and the
     undecided share are reported. A slip hidden in the background would count as a false trip of a detector that
     sees it, so the false-trip rates are upper bounds.
   - **Disturbance levels:** mid latitude (both days, all hours), high latitude quiet (day 144 hours 1 to 6 and
     day 146 hours 3 to 6), high latitude burst (day 146 hours 1 and 2).
   - **Plants:** for each level and each slip pair, link-epochs drawn at random from the clean background (seed fixed
     in the script, non-reference links only), the pairs (1,0), (0,1), (1,1), (2,0), (2,2), (3,4), (4,5), (5,6), (7,9)
     and (25,0) as the large one; detection by slip pair, elevation band (under 20, 20 to 40, 40 degrees and above)
     and disturbance level.
c. **The real cases:** the 6 real clusters of day 146 (each at its slip epoch: the loss-of-lock epoch, otherwise the
   epoch of the largest one-epoch wide-lane step in the cluster), and MBAR00UGA G13 at 02:21 on day 147.

### 3.3 The calibration (the one stated number)

Every candidate is a statistic `T` on a link-epoch; it flags when `T` exceeds `c_alpha`, the `(1 - alpha)` quantile
of `T` over the clean background of **day 144** (both station groups, all six hours). Detection and false trips are
graded on **day 146**, the simulator and the real cases (out of sample). The stated false-trip rate is
`alpha = 1e-3` per link-epoch (1 per 1,000); the operating curves span `alpha` from 1e-4 to 3e-2. The present trigger
has no `alpha`: it is graded at its own fixed bar, one point on each curve.

### 3.4 The candidates (no floor, no chosen multiplier)

Scales are robust (1.4826 x MAD). A scale needs at least 10 values for a link and at least 4 other links for a
station; without one, the term is left out, and with no term left there is no test (counted).

- **P, the present trigger:** card GFB's replay of `gfArcJumpStep`.
- **A, the link's own prediction:** `T = |e_m| / s_m`, `e_m` the m-th order time difference of GF at `t` (m = 2, 3)
  or the residual of a quadratic fitted to the arc's previous 6 GF values and extrapolated to `t`; `s_m` the arc's own
  scale of `e_m` over its previous 20 epochs.
- **B, the station's disturbance level:** `T = |y_GF| / s_GF`, with
  `s_GF = M(el) x max(s_epoch, s_trail)`: `s_epoch` the robust scale over the station's other links at `t` of
  `y_GF / M(el)`, `s_trail` the median of the station's `s_epoch` over its previous 10 epochs, and `M(el)` the
  ionospheric slant factor of a thin shell at 350 km (the standard single-layer height; a physical constant, not
  fitted). It exists from an arc's first epoch and rises at once with a disturbance.
- **C, the shape (two-sided, one epoch of delay):** `T = |y_GF(t)| / sqrt(s_GF^2 + b^2)`, with
  `b = d(t+1) - d(t-1)`, the link's own return across the step: a slip is one raised step between two ordinary
  ones (`b` small), a disturbance a run of raised steps (`b` large). The delay is costed in the results.
- **D, the agreement of the three combinations:** `T = sum_k y_k^2 / s_k^2 - min over (n1, n2) != (0, 0) of
  sum_k (y_k - Delta_k(n1, n2))^2 / s_k^2` over `k` in {GF, MW, IF}, with `s_GF` from B, `s_MW` the arc's scale of
  `MW` over its previous 20 epochs, `s_IF = s_eff_m x elev_map` (the IF-TD detector's own empirical scale); the
  integer set `|n1|, |n2| <= 30`. `T` is the log-likelihood ratio between "a slip (n1, n2)" and "an ionosphere change
  of the size this station shows now" with each observable in its own scale.
- **Combinations:** D with C's geometry-free scale (DC); B with the shape (that is C); any better form the data
  suggest, labelled as found after the first pass.

### 3.5 The readings

For P and each candidate: false-trip rate by disturbance level on day 146 with its binomial 95 % interval; detection
by slip pair, elevation band and level at `alpha = 1e-3`; the operating curve (detection of each pair against the
false-trip rate at the high-latitude burst); the ladder slip by slip (flagged at its epoch, or one epoch late for C);
the 7 real cases; the simulator's clean false trips. One table for the owner.

### 3.6 Bars for the build (stage 2), registered now

With `alpha` as stated in the stage 1 result:

- b1. Identical when the key is off (2 h simulator and day-145 pair, products and traces).
- b2. On the ladder, every slip the present trigger flags is flagged at the same epoch.
- b3. On the semi-synthetic set at the stated `alpha`, detection of each slip pair not below the present trigger's,
  and the false-trip rate at the high-latitude stations in the burst hours inside the binomial 95 % interval of their
  quiet hours.
- b4. On the five E26 days: contradicted held minutes not above the control; the MBAR00UGA step of day 147 flagged;
  frame-free integers equal outside the touched links; held share reported.
- b5. The 85 fixing starts not worse than `agu3_re26c0lx` (settled 3.32 cm, to 10 cm 41.5 min, share of epochs with a
  hold 39.2 %).

If no candidate meets b3 in the replay, stage 1 says so with the curve.

---

## 2026-12-01: stage 1, the design by replay

Scripts and outputs in `D:/GnssProcessorSupport/gates/gf_iono/`: `gfi_lib.py` (observables, candidates, the present
trigger's replay, the sequential pass), `s1_semisynth.py` (background, calibration, false trips, plants; `s1_out.txt`,
`s1_calib.csv`, `s1_false.csv`, `s1_detect.csv`), `s2_ladder_real.py` (`s2_out.txt`), `s3_readings.py` (operating curves,
bar b3's shape at every alpha, elevation bands, the left-out epochs; `s3_out.txt`, `s3_b3.csv`, `s3_curve.csv`),
`s4_diag.py`, `s5_noif.py`, `s6_split.py`, `s7_d2.py`, `s8_d2_cases.py` (their `*_out.txt`). No engine build, no engine
run. False trips and the plants use the vectorized observables (the reference of `y_GF` is the previous step); the
ladder and the real cases use each candidate's sequential pass (the last unflagged step, re-seed after two flags).

**Three changes against section 3, stated before the readings they touch.**
- Two candidates were added after the first pass, as section 3.4 allows: Dr (D with the reference satellite's own
  centred IF residual, `-med_m`) and D2 (D with one bar per observable set: links with an IF sample and links without).
- The background removes, besides the classes of section 3.2(b), every trigger flag that card GFB never classed
  ("unclassified": flags outside hours 1 and 2 that are not in the witness reading's unchanged list). The removed
  epochs are graded apart as "left out".
- The arc scales use the interquartile range over 1.349, not 1.4826 x MAD. Both estimate the same quantity under a
  normal law; the change keeps the rolling computation exact. The station scale keeps 1.4826 x MAD.

### 1. The truth sets

- **Background** (`s1_out.txt`). The ten stations give 61,519 GPS link-epochs on day 144 and 61,358 on day 146.
  - Removed on day 144: 9.7 % (the first 20 epochs of an arc 4,107; unclassified trigger flags with 10 minutes a side
    1,349; undecided clusters 324; undecided removed flags 120; MW flags 44; loss of lock 30).
  - Removed on day 146: 11.0 % (first 20 epochs 3,778; unclassified flags 1,176; undecided clusters 1,140; real
    clusters 348; undecided removed flags 231; loss of lock 55; real removed flags 36).
  - Clean: 55,545 link-epochs on day 144 (the calibration) and 54,594 on day 146. The burst level (high latitude,
    day 146, hours 1 and 2) keeps 7,885 link-epochs.
  - Undecided share: 808 testable burst link-epochs outside the real clusters, with no loss of lock, were left out as
    undecided or unclassified, 9.3 % of the burst's testable link-epochs. Their flag rates are given apart as an upper
    bound for the hardest ionosphere.
  - The IF-TD detector logged no flag at these ten stations on these two days.
- **Plants:** 3,000 link-epochs per level and pair (non-reference links), plus 928 to 2,000 per level on
  reference-satellite links (`s5_noif.py`, `s7_d2.py`).
- **Calibration (day 144), the bars at alpha 1e-3** (`s1_calib.csv`): A2 6.08, A3 6.72, Aq 6.02, B 10.7, C 5.19,
  D 34.8 (a log-likelihood ratio), DC 6.81.

### 2. False trips (day 146, per 1,000 clean link-epochs, 95 % binomial interval; `s1_out.txt`)

| candidate | mid latitude | high latitude, quiet hours | high latitude, burst | left-out burst epochs | clean simulator (of 327,778) |
|---|---|---|---|---|---|
| P, present trigger (its own bar) | 0.00 | 0.62 | 10.53 | 61.9 | 10 |
| A2, own second difference | 0.77 | 1.66 | 4.44 [3.19, 6.17] | 33.4 | 215 |
| B, station level | 0.04 | 0.78 | 1.40 [0.78, 2.50] | 5.0 | 2 |
| C, shape (two-sided) | 0.15 | 1.04 | 1.27 [0.69, 2.33] | 2.5 | 4 |
| D, joint test | 0.00 | 0.42 [0.21, 0.82] | 1.90 [1.15, 3.14] | 9.9 | 8 |
| DC, joint with the shape | 0.04 | 0.78 | 2.92 [1.94, 4.37] | 9.9 | 147 |
| Dr, joint with the reference's IF | 0.07 | 2.75 | 3.55 | | 2,393 |

A3 and Aq behave like A2. Dr is rejected: it is worse than D at every level, and on the clean simulator it gives
2,393 false trips against D's 8.

**Where D's false trips sit** (`s4_out.txt`, `s6_out.txt`). In 67 to 82 % of them the link has no ionosphere-free
sample: the IF-TD reference satellite, 12.3 % of link-epochs. There the test rests on GF and MW alone, and the best
fit is a (k, k) pair.

| D, alpha 1e-3 | with an IF sample | without one |
|---|---|---|
| day 146 burst | 0.72 [0.31, 1.68] (P 10.07) | 10.73 [5.84, 19.64] (P 13.95) |
| day 146 quiet hours | 0.12 [0.03, 0.43] (P 0.71) | 2.61 [1.20, 5.69] (P 0.00) |
| day 144 high latitude | 0.41 [0.22, 0.75] (P 0.57) | 13.40 [10.06, 17.83] (P 0.29) |
| mid latitude, both days | 0.00 | 0.00 |

### 3. Detection of planted slips (day 146, alpha 1e-3; `s1_out.txt`, `s3_out.txt`, `s5_out.txt`)

Burst, all elevations, non-reference links (P at its own bar):

| pair | (1,0) | (0,1) | (1,1) | (2,0) | (2,2) | (3,4) | (4,5) | (5,6) | (7,9) | (25,0) |
|---|---|---|---|---|---|---|---|---|---|---|
| P | 0.71 | 0.82 | 0.11 | 0.94 | 0.39 | 0.95 | 0.96 | 0.98 | 1.00 | 1.00 |
| A2 | 0.72 | 0.83 | 0.13 | 0.94 | 0.41 | 0.95 | 0.97 | 0.98 | 1.00 | 1.00 |
| B | 0.30 | 0.48 | 0.00 | 0.75 | 0.04 | 0.78 | 0.82 | 0.86 | 0.97 | 1.00 |
| C | 0.57 | 0.70 | 0.02 | 0.88 | 0.22 | 0.89 | 0.92 | 0.93 | 0.98 | 1.00 |
| D | 1.00 | 1.00 | 0.97 | 1.00 | 1.00 | 0.99 | 0.99 | 1.00 | 1.00 | 1.00 |

- **Quiet hours at high latitude:** P detects (1,1) 0.32 and (2,2) 0.62; D detects 0.99 or more on every pair.
- **Mid latitude:** every candidate is at 0.97 or more on every pair, except A3 (0.84 on (1,1)).
- **Burst, under 20 degrees:** D detects (1,1) 0.85, (3,4) 0.96 and (4,5) 0.98, against P's 0.12, 0.97 and 0.98.
- **Reference-satellite links in the burst** (no IF sample): D detects (1,1) 0.16 against P's 0.23, and (2,2) 0.60
  against 0.41; every other pair 1.00. In the quiet hours: (1,1) 0.49 against 0.48.
- **Operating curve of D at the burst** (`s3_curve.csv`), false trips per 1,000 against detection:
  - alpha 1e-4: 0.13 false; (1,1) 0.38, (3,4) 0.67, (4,5) 0.71;
  - alpha 3e-4: 0.51; (1,1) 0.79, (3,4) 0.93, (4,5) 0.94;
  - alpha 1e-3: 1.90; (1,1) 0.97, (3,4) 0.99;
  - alpha 3e-3: 6.98; every pair 0.998 or more.

  P sits at 10.53 false with (1,1) 0.11.

### 4. The ladder and the real cases (`s2_out.txt`, `s8_out.txt`)

- **Ladder** (the 9 slip epochs of the 13 injected events). P flags 9 of 9 at the epoch, and so do D and A2. B flags 8
  (it misses (1,1) at 19 degrees). C flags 6 and DC 8: the two-sided test misses the first of the two consecutive
  (2,0) slips, whose return `b` contains the second slip. The S30000SIM links and S01000SIM G11 have no IF sample (no
  IF-TD row at S30000SIM in the recorded trace; why is not read here); D flags them on GF and MW at the simulator's
  quiet ionosphere (`s_GF` 2 to 5 mm).
- **Real cases at the slip epoch.** P flags 5 of 7 and D the same 5: CHUR00CAN G24, REYK00ISL G17, G22 and G32, and
  MBAR00UGA G13 (day 147, `y_GF` 16.35 m). Neither flags SCTB00ATA G07 (whose loss-of-lock flag sees it) or SYOG00ATA
  G26 (a -1.2 wide-lane cycle step that returns within its cluster). B and C flag 3; DC flags 4 (it misses
  REYK00ISL G17 at its epoch).
- **D2** flags the same ladder and real cases as D (its bars at alpha 1e-3: 165.5 without IF, -7.3 with IF).

### 5. D2, one bar per observable set (`s7_out.txt`)

Calibrating the links with and without an IF sample apart does not remove the limit. It moves the false trips onto the
links with IF, and it removes the reference links' (k, k) detection:
- alpha 1e-3: burst 3.68 [2.56, 5.28] per 1,000, quiet hours 2.80 [2.15, 3.66]; on reference links in the burst,
  (1,1) 0.00 and (2,2) 0.09 against P's 0.23 and 0.41.
- alpha 1e-4: burst 0.38 [0.13, 1.12], quiet hours 0.05 [0.01, 0.29], pooled with day 144 0.15 [0.07, 0.31]; reference
  links lose more.

D2 is not preferred over D.

### 6. The two-sided shape and its delay

C and DC cost one epoch: the slip epoch's data enter the solve on the old ambiguity, and the release comes one epoch
later. Card GFB measured that cost as 1 wrong held link-epoch for the (2,2) slip released one epoch late. C also
detects less than P and than D, misses consecutive slips and one real case, and lowers no false-trip rate that D does
not lower without the delay. Not a candidate.

### 7. Bar b3's shape by the letter (`s3_b3.csv`)

No candidate meets it at one stated alpha.
- **D at alpha 1e-3:** detection is not below P's on every pair at every level on links with an IF sample (smallest
  margin 0.000), and below it on reference-satellite links in the burst for (1,1) (0.16 against 0.23). The burst rate
  of 1.90 per 1,000 lies above the quiet hours' interval: day 146 hours 3 to 6 [0.21, 0.82], pooled with day 144
  [1.06, 1.73]. On links with an IF sample the burst rate is 0.72 [0.31, 1.68] against 0.29 in the pooled quiet hours:
  the point estimate is outside, the intervals overlap.
- **D at alpha 3e-4:** inside the pooled interval (0.51 against [0.24, 0.60]), and (4,5) and (3,4) at 0.94 and 0.93
  against P's 0.96 and 0.95.
- **B at alpha 3e-2** meets the letter on day 146 (34 per 1,000 against [31.0, 36.1]), but at 12 per 1,000 at mid
  latitude, where P has 0.
- The quiet hours of the two days are not one population for D (high latitude, without IF: 13.4 on day 144 against
  2.6 on day 146), so the binomial interval of one set of quiet hours is narrower than the day-to-day spread.

### 8. The measured limit, and the design for stage 2

- **The limit of the geometry-free check at 30 s.** On a link without an ionosphere-free witness, under a disturbed
  ionosphere, a (k, k) slip is not separable from the ionosphere by the geometry-free phase. Every GF-only form reaches
  the quiet false-trip rate only by losing (1,1) and (2,2):
  - B detects (1,1) 0.00 and (2,2) 0.04 in the burst;
  - D2 on reference links detects 0.00 and 0.09;
  - P keeps 0.11 to 0.23 only at 10.5 false trips per 1,000.

  That is the case for detection at 1 s on those links.
- **With the witness, the limit goes away.** On the 88 % of links that have an IF-TD sample, the joint test D detects
  every planted pair at 0.97 or more in the burst. Its false-trip rate is 0.72 per 1,000 there, against P's 10.07,
  and 0.12 to 0.41 in quiet hours.
- **The design for stage 2 (if ordered): D, one-sided.**
  - The statistic: the log-likelihood ratio between "a slip (n1, n2)" and "no slip" over the geometry-free residual in
    the station's current disturbance scale `s_GF` (the other links at the epoch, a trailing span, mapped by the
    350 km slant factor), the wide-lane residual in its arc scale, and the IF-TD residual in IF-TD's own scale.
  - The bar: the quantile of the stated false-trip rate alpha = 1e-3, measured on clean data.
  - It replaces the 0.04 m floor and the multiplier 6.
- **Constants that stay, and where they come from:**
  - the scale windows (20 values, at least 10, the present trigger's), the station minimum (4 other links) and the
    trailing span (10 epochs): structural counts, written in seconds for the variable-rate step;
  - the shell height 350 km (the standard single-layer value);
  - the integer set |n1|, |n2| <= 30, which covers every wide-lane step up to 30 cycles; a larger slip still fits a
    pair better than no slip;
  - the bar's value: a measured quantile, re-measured if the receiver class changes.
- **Open for stage 2:** the reference-satellite links (no IF witness). The reference residual tried here (Dr) fails.
  An IF observable on the reference that does not ride on another satellite would be needed (the IF-TD two-way
  centring, `network.cycle_slip.if_phase_td_sat_centre`, is off and unmeasured here). Without one, those links keep a
  GF-plus-MW test with the limit above.

### 9. For the owner (plain words)

| reading (day 146 unless stated) | present trigger | station level, GF only (B) | joint test, GF + MW + IF (D) |
|---|---|---|---|
| false trips per 1,000, mid latitude / high latitude quiet / burst | 0 / 0.6 / 10.5 | 0.04 / 0.8 / 1.4 | 0 / 0.4 / 1.9 |
| burst detection of (1,1) / (2,2) / (4,5) | 11 / 39 / 96 % | 0 / 4 / 82 % | 97 / 100 / 99 % |
| reference-satellite links, burst (1,1) / (2,2) | 23 / 41 % | not read | 16 / 60 % |
| ladder slips flagged at their epoch | 9 of 9 | 8 of 9 | 9 of 9 |
| real cases flagged at their epoch (with MBAR00UGA) | 5 of 7 | 3 of 7 | 5 of 7 |
| clean simulator false trips (of 327,778) | 10 | 2 | 8 |
| delay | none | none | none |
| fixed numbers in the test | 0.04 m floor, multiplier 6 | none but alpha | none but alpha |

In one sentence: the joint test removes about 80 % of the present trigger's false trips under the disturbed
ionosphere and detects every slip pair better, except (1,1) on the one link per station that has no ionosphere-free
witness. There the geometry-free check at 30 s cannot tell a (k, k) slip from the ionosphere, and only 1 s data or a
witness on that link would.

---

## 2026-12-01 (later): stage 2 ordered; bar b3c and the false-trip level registered before any stage 2 run

**The managing session's rulings** (`local_b007c645`, after reading stage 1):

1. Build the joint test D behind one key, off by default. Bar b3 stays as written and is reported missed by the
   letter: the managing session set it in a shape the data cannot meet, because one day's binomial interval is
   tighter than the day-to-day spread of the quiet hours. Bar b3c is registered beside it (below).
2. The false-trip level is one parameter with its source stated: 1 per 1,000 link-epochs, measured on day 144's clean
   data. The E26 row runs at that level. The stage 1 operating curve at 0.3 and 3 per 1,000 stands beside it in the
   owner's table. No other number is chosen by hand.
3. No second threshold for the reference satellite. Its residual's failure is explained first (below). A sample that
   leans on no single satellite is proposed with its bar and built only on the managing session's word.

**The key.** `network.cycle_slip.gf_arc_jump_joint_bar`, default 0 (off: the present trigger, byte-identical); ledger
UNVALIDATED. A value above 0 is the bar on the joint statistic D and decides every flag in place of the 0.04 m floor
and the multiplier 6. The E26 row runs at 34.8: the 0.999 quantile of D over day 144's clean background
(55,545 link-epochs at the ten stations; `gates/gf_iono/s1_calib.csv`), that is 1 false trip per 1,000 link-epochs on
that day. The bars at the other two levels, from the same calibration, are 0.3 per 1,000 and 3 per 1,000; their
stage 1 operating points are quoted in the owner's table.

**Bar b3c** (registered now, before any stage 2 run). The built test's false-trip rate in the burst hours, on links with
an ionosphere-free sample, lies inside the spread of the quiet-hours rates of the same stations over the five E26
days. At the bar 34.8, the detection of every planted pair on those links is not below the present trigger's. The
reference satellite's links are reported apart, with no bar.

- **Population.** GPS link-epochs of the five high-latitude stations with an IF-TD sample, leaving out:
  - loss-of-lock epochs, and epochs at which MW or IF-TD flagged the link, each with 10 minutes a side;
  - the first 20 epochs of an arc;
  - card GFB's real clusters of day 146, with 10 minutes a side.
- **Hours.** Quiet: days 143, 144, 145 and 147 hours 1 to 6, and day 146 hours 3 to 6. Burst: day 146 hours 1 and 2.
- **The five quiet-hours values, by replay** of the E26 bases `_rap_rft_ctl_n14x_6`
  (`gates/gf_iono/s9_b3c_ds.py`, `s9_b3c.csv`), false trips per 1,000:

  | day | link-epochs | flags | per 1,000 (95 % interval) |
  |---|---|---|---|
  | 143 | 25,528 | 29 | 1.14 [0.79, 1.63] |
  | 144 | 25,717 | 19 | 0.74 [0.47, 1.15] |
  | 145 | 25,335 | 39 | 1.54 [1.13, 2.10] |
  | 146, hours 3 to 6 | 17,954 | 8 | 0.45 [0.23, 0.88] |
  | 147 | 25,625 | 57 | 2.22 [1.72, 2.88] |

  Spread: 0.45 to 2.22 per 1,000. The replay predicts the burst at 0.79 [0.36, 1.73] (6 of 7,557), inside.
- **Grading after the build.**
  - The burst rate is read from the built network run of day 146: the joint form's flags (`network_events.csv`,
    `T1_gf_jump` with the joint detail) on the population above.
  - The five quiet values stay as registered here. The built run's own quiet rates are reported beside them.
  - Detection is read by replaying the engine's statistic on the semi-synthetic set. The replay is the engine's test:
    the runs check it flag by flag (match counted).

**Why the reference residual of stage 1 (Dr) gave 2,393 false trips on the clean simulator.** The term it adds is
empty, not wrong:
- In the IF-TD driver (`src/core/network/slip/SlipQc.cpp`, the pooled loop), `dd` is the double difference of a
  satellite against the station's chain reference, and `med` is the median of the pair's samples pooled across ALL
  stations, not the station's.
- On the reference satellite `dd` is 0, so `dd - med = -med`: a network-wide centre that carries nothing of that link.
  Its standardized size has a median of 0.00 and a 99th percentile of 0.17, on the clean simulator and on day 146
  alike (`if_slip.csv`, 42,421 and 38,824 reference rows), against 0.6 and 2.5 to 2.7 on the other links.
- It is neither the receiver clock step (the between-satellite difference already cancels it) nor the reference's own
  geometry or clock: those enter every other link of the station as `-x_ref` and are not in the network median.
- What changed was the bar. Adding a zero-valued term on the reference links removed the population that set D's
  upper tail on day 144 (in 67 to 82 % of D's flags the link had no IF sample). The 0.999 quantile then fell from 34.8
  to -7.1: a bar below zero flags a line of sight even where "no slip" fits better than every slip. That calibration
  does not carry over to the simulator, where it gave 2,393 flags.

**A sample that leans on no single satellite (proposal, not built).**
- Ds: `y_IF = dd - m_s`, with `m_s` the median over the station's own non-reference samples of the pair at the epoch
  (at least 4). That is `x_i - median_j(x_j)` for every link, and `-m_s = x_ref - median_j(x_j)` on the reference.
  Every link of the station gets a sample; a reference slip shows on the reference link itself, not spread over the
  others.
- Measured by replay (`s9_b3c_ds.py`, `s9_out.txt`):
  - the reference links' false trips fall: burst 0.00 per 1,000 against D's 10.73; day 144 high latitude 3.50
    against 13.40;
  - the same bar collapse follows: the 0.999 quantile is -7.93 on day 144, and the other links' false trips rise
    (day 146 quiet hours 2.86 against D's 0.42; burst 3.30 against 1.90).
- With a witness on every link, D's tail above zero on clean data is thinner than 1 per 1,000, so a stated rate of
  1e-3 forces a bar below the likelihood ratio's own decision point. The proposal and its bar are completed in the
  stage 2 results (the quantile at a lower stated rate, or the decision point 0 where the quantile falls below it).
  Not built without the managing session's word.

**Why IF-TD has no sample at S30000SIM (simulator) and MBAR00UGA (field)** (told to card GFB's session in the shared
notes).
- Each is its run's clock-datum station: S30000SIM is the simulator's `clock_datum_station`, and MBAR00UGA the field
  network's.
- `ApplicationNetworkSetup.cpp:1214` builds the station's IF-TD detector only when
  `config_.networkPhaseDatumPrioritized()` is set, or when the station is not the pivot.
- `Knobs.cpp:407` treats the eq34 chain as a prioritized datum (`i_lo = 0`). Under eq34, with the prioritized flag
  itself false (the GPS-only lineage), the datum station therefore runs with no IF-TD detector.
- This is why IF-TD is silent on the S30000SIM ladder slips (card GFB) and on MBAR00UGA G13's step of day 147. On
  those stations the joint test runs on the geometry-free and wide-lane terms alone.
- Not changed by this card (outside its scope; a fix would move the reference lineage's output).

**Baseline note for b5.** Since `agu3_re26c0lx` was run, the lineage has armed the sign release with no limit (card
HLA3) and the eclipse model. Bar b5 is graded against `agu3_re26c0lx` as registered; the integration session measures
the sum.

**Added 2026-12-01 (night), the managing session's word on the author's ruling of 18:25.** This stage's form (the
joint test with a bar taken as a quantile from the station's own past days) is parked for permanent stations with a
history of their own and is possible paper material; its results at `98a2814` stay as they are. The author: "For the
jumps, the learned from five past days method might be good to revisit for CORS sites in the future, maybe even part of
a journal paper. For now, we need to be more flexible, so I approve your decisions." Stage 3 (below) replaces it for
new stations and real time.

## 2026-12-01 (evening): the old base set aside; the short-check plan for the turn on the new base, registered before any run

**What happened to stage 2's runs.** By the managing session's order (the author's "one item at a time"), every GFI
ticket was stopped. Old-base results (engine `gnss_processor_gfi1201.exe` at `d42590c`):
- b1 identical;
- b2 met: 9 of 9 at the same epoch, 0 wrong;
- b3c met by replay;
- the 6 h networks of days 143 to 147, the clean simulator and the 85 user starts ran.

The row is void: the clock-datum station's detector repair (`network.cycle_slip.unpinned_station_detectors`, card PSF)
moves the base, so it is not graded as an adoption row. The stopped `_6p` folders carry `INCOMPLETE.txt`.

**The new base.**
- Branch `qc/gf-iono-2026-12-01` at `c18721b`: the merge of `int/2026-12-01` at `a37480d` (the station-0 repair armed in
  the GPS-only lineage, the Sun frame correction armed in the GPS-only field files with the Block IIF cut off, card
  EPC's three identical-output changes).
- Base files: the generated `config/golden/golden_sim_gps_refound.json` and `golden_field_gps_n14{3..7}_refound.json`
  of that tree. If the Sun-direction row is not adopted, the field files follow the managing session's word.
- New controls on disk: `_rap_usd_{s,lad_s,n143..n147}_6` (engine before the Sun correction and EPC). The Sun correction
  is field only; EPC is identical output.
- Engine for the turn: one Release build of `gnss_processor` at `c18721b` (queued at priority 5, one slot).

**What the repair changes, read from the runs on disk** (`gates/gf_iono/s11_newbase_read.py`, `s11_out.txt`;
`s12_b3c_newbase.py`, `s12_out.txt`):
- **IF-TD rows at the datum station.**
  - Old base: 0 at MBAR00UGA (day 147) and 0 at S30000SIM (ladder).
  - New base: MBAR00UGA 6,674 on day 147, of them 719 reference rows; S30000SIM 6,894, of them 719 reference rows.
  - The pooled per-pair median barely moves: the median standardized `|dd - med|` of non-reference links is 0.595
    against 0.596 on day 147, and 0.591 against 0.591 on the simulator.
- **Ladder** (`_rap_usd_lad_s_6` against `_rap_gfb_s6_inj_on`). IF-TD now flags the four S30000SIM slips at the slip
  epoch: G24 (0,1) at 277200, G29 (2,2) at 279000, and G12 (2,0) at 280800 and 280830. The other five slip epochs are
  unchanged. The present trigger flags all nine at the epoch on both bases.
- **Day 147, MBAR00UGA G13 at 267660.** On the new base MW (`mw_wl_slip`), IF-TD and the present trigger all flag it at
  the epoch. On the old base only the present trigger and the joint form did.
- **Day 146 burst, the present trigger at the five high-latitude stations** (REYK00ISL, SYOG00ATA, CHUR00CAN,
  CAS100ATA, SCTB00ATA): 444 flags in hours 1 and 2 and 194 in hours 3 to 6, against 444 and 192 on the old base. The
  old-base joint form gave 61 and 27.
- **Bar b3c by replay on the new controls.** Quiet hours: 1.133, 0.736, 1.533, 0.445 and 2.216 per 1,000. The burst
  is 0.785 (6 of 7,642). The flag counts equal the registered ones; each population is 0.2 to 1.1 % larger. The
  registered values stand.
- **The joint form at the datum station.**
  - Old-base engine, days 143 to 147: 94 joint flags at MBAR00UGA, every one without an ionosphere-free witness. That
    is 7 % of the 1,318 joint flags, from 1 station of 55.
  - Simulator: 2 of the clean simulator's 19 joint flags were at S30000SIM.
  - Replay on the new controls at the bar 34.8 (MBAR00UGA, the same exclusions as b3c), on links with an IF sample:
    0 flags in 25,576 link-epochs over the five days.
  - On its reference link: 10 flags in 3,375 link-epochs (8 on day 143, 2 on day 146).

**Old-base figures that change on the new base:**
1. The four S30000SIM ladder slips gain the ionosphere-free term (old base: geometry-free and wide lane alone). The
   flag epoch is expected unchanged; the statistic rises.
2. MBAR00UGA G13's step of day 147 is no longer seen by the geometry-free tests alone. Bar b4's "the MBAR00UGA step
   flagged" stays as a regression check but no longer separates the joint form from the base.
3. The joint form's flags at the datum station: from 94 over the five days, expected to fall to the reference link's
   share (the replay: 0 on links with a sample).
4. The clean simulator's joint flags at S30000SIM: 2 on the old base, expected 0 on links with a sample.
5. Held share, contradicted minutes and the users move with the base. They are graded only in a row, on the managing
   session's word.

**Old-base figures that do not change:**
- b3c's five quiet values and the burst prediction;
- the semi-synthetic detection set (ten stations, none a datum station; the scale moves by 0.001 standardized);
- the operating curve at 0.3, 1 and 3 per 1,000;
- the bar 34.8 (one parameter, measured on day 144).

**The reference satellite is still a hole of its own.**
- 12.0 to 12.1 % of IF-TD link-epochs on the new base are reference rows with no sample (old base 12.1 to 12.4 %).
  The datum station now has one such link, like every other station.
- The joint form's flags without a witness at the other 54 stations (old base 62 to 127 a day) are untouched by the
  repair.
- The limit of stage 1 stands: (1,1) detection 0.16 on reference links in the burst.
- The candidate is Ds (the station-centred sample above). It is not built without the managing session's word.

**Short checks for the turn** (tier 1: a gate, stop on failure; tier 2: a bar, graded and reported; tier 3: reported, no
bar). Every arm is a copy of a base file with only the key and the run paths changed.

| # | check | arm | tier | bar | control |
|---|---|---|---|---|---|
| S1 | identity, the key off | 2 h simulator (start 00:31:00) and 2 h day 145 | 1 | products and every trace byte-identical (b1) | the same two arms on the integration engine (`gnss_processor_int1201g.exe`, or the engine the integration session names at the tip); 2 runs, plus 2 if no control pair on that engine is on disk |
| S2 | ladder, the key at 34.8 | `golden_sim_gps_refound` with card GFB's thirteen injected events, 6 h (the slips sit at hours 2 to 5.5) | 1 | each of the 9 slip epochs flagged by the joint form at the epoch the present trigger flags (b2); 0 wrong held link-epochs by the truth audit | `_rap_usd_lad_s_6` |
| S3 | event window 1: day 146 burst | day 146, 2 h (hours 1 and 2 equal the 6 h run's) | 2 | the joint form's burst rate on links with an IF sample inside [0.445, 2.216] per 1,000 (b3c); replay fidelity flag by flag at the five stations (old base 9 of 9 on the burst population) | `_rap_usd_n146_6` hours 1 and 2 |
| S4 | event window 2: day 147, MBAR00UGA G13 at 267660 | day 147, 2.5 h (02:21 lies at 2.35 h) | 2 | joint flag at 267660 with the ionosphere-free term present (`if=1` in the detail); joint flags at MBAR00UGA on links with a sample: 0 expected | `_rap_usd_n147_6` to 02:30 |
| S5 | the joint form against the fixed-floor trigger | from S2 to S4 and the desk replay | 3 | none; reported: false trips per 1,000 (burst and quiet, with and without an IF sample; P at 10.53 in the stage 1 replay), detection on the semi-synthetic set (re-replayed on the new controls before S3), and the datum station's and the reference link's counts apart | the present trigger on the same arms |

Cost on the machine: S1 two or four 2 h runs, S2 one 6 h simulator run, S3 one 2 h field run and S4 one 2.5 h field run,
one slot each. The E26 row (five 6 h networks and 85 user starts) runs only on the managing session's word after S1 to S4.

## 2026-12-01 (night): the turn on the new base, short checks S1 to S5

Engine `gnss_processor_gfi1201b.exe` (sha256 4f068060…, branch at `c18721b` = `int/2026-12-01` `a37480d` plus this card).
Every arm is a copy of its control's own file (`_rap_usd_*`), with the key and the run paths changed (and the hours for
S1, S3 and S4). Control engine: `gnss_processor_int1201g.exe`. Grader `gates/gf_iono/grade_nb.py`, `grade_nb.txt`. Every
run exit 0, every epoch emitted.

| # | check | tier | result |
|---|---|---|---|
| S1 | identity, key off: 2 h simulator, 2 h day 145 | gate | **met**: products and all 40 traces identical on both pairs; the manifest, main_log, rt_engine.log and the exit code identical. The whole stdout differs in two explained ways: `int1201g` predates `fd07222`, so it lists one SCOPED posture row fewer (`estimation.enable_sun_frame_correction`); it also predates card EPC, so it prints the GPT3 load line once per station (55 lines on day 145), against once for the run. The rest are wall-clock timing lines. |
| S2 | ladder, 6 h simulator, key 34.8 | gate | **met**: 9 of 9 slip epochs flagged by the joint form at the present trigger's epoch; 0 wrong held link-epochs after the slips, counted against the injected integers. The four S30000SIM slips now carry the ionosphere-free term (`if=1`; statistics 3,058 to 18,975), as the plan expected. |
| S3 | day 146 burst, 2 h | bar | **met**: 9 flags in 7,642 link-epochs = 1.178 per 1,000, inside [0.445, 2.216]; the replay finds the same 9. At the five stations: engine 61 flags, replay 59, 59 in common. The present trigger in the control's hours 1 and 2: 444 at the five stations and 512 over the network, against 61 and 117. |
| S4 | day 147, MBAR00UGA G13 at 267660, 2.5 h | bar | **met**: the joint form flags it with the ionosphere-free term present (`if=1`, pair (30,-30), T 3.76e7), beside MW, IF-TD and the present trigger. Joint flags at MBAR00UGA on links with a sample: 2, both on G13 at the step and the next epoch (267690, `coincident`). The other 2 are on G20 without a sample (259290, 1.5 minutes after the start, `diagnostic`; 259380, `refloat`); G20 is MBAR00UGA's IF-TD reference satellite for most of the window. |
| S5 | joint form against the fixed-floor trigger | reported | below |

**The truth audit's 1,184 "wrong" on the ladder.** The run-end line of each ladder run reports 1,184 wrong held
link-epochs on `_rap_gfb_s6_inj_on`, `_rap_gfi_s6_inj`, `_rap_usd_lad_s_6` and `_rap_gfi2_lad_s6` alike. Every one sits on
an injected link after its slip (8 links), where the audit's truth does not carry the injected cycles. Counted against
the injected integers, as card GFB grades the ladder, the count is 0 on all four runs. The clean simulator's audit is 0
wrong.

**S5, the joint form against the fixed-floor trigger (present trigger P, 0.04 m floor and multiplier 6).**

| arm, hours | joint flags | at the datum station: with / without an IF sample | at other stations: with / without | P flags (control, same hours) |
|---|---|---|---|---|
| ladder, 6 h | 26 | 4 / 0 | 13 / 9 | 23 (4 at the datum station) |
| day 146, hours 1 and 2 | 117 | 4 / 3 | 78 / 32 | 512 (6) |
| day 147, to 02:30 | 105 | 2 / 2 | 37 / 64 | 253 (4) |

- False trips, by replay on the new controls (b3c's population, per 1,000): quiet 0.445 to 2.216 and burst 0.785 for
  D, against P's 10.53 in the burst (stage 1). D on the reference link (no sample): stage 1's figures stand (burst
  10.73, quiet 2.61; MBAR00UGA's reference link 10 of 3,375 on the new base).
- Detection, by replay in the day-146 burst (non-reference links, 2,000 drawn link-epochs, `s13_log.txt`): D at 34.8
  detects every planted pair at 0.97 or more ((1,1) 0.97, (3,4) 0.99, (4,5) 0.99); stage 1's P figures stand ((1,1)
  0.11, (3,4) 0.95, (4,5) 0.96).
- At the datum station, the flags without a witness are 0, 3 and 2 in the three arms, every one on G20, its IF-TD
  reference satellite for most of the window. On links with a sample, every joint flag there is also a present-trigger
  flag (G13). The old base had 94 flags at MBAR00UGA over the five 6 h days, all without a witness.

**S5 addition: a bar learned inside the run** (the managing session's order; replay only, `s13_learned_bar.py`,
`s13b_floor0.py`, outputs `s13_log.txt`, `s13b_log.txt`, `s13_bars.csv`, `s13b_bars.csv`). The form is card PSF's: the
empirical 0.999 quantile of the network's warm links over a trailing pool capped at 10 / alpha = 10,000 values. The cold
bar 34.8 holds until the pool is full (20.5 to 21 minutes); a flagged link is out of the pool for 600 s. Three pool
rules:

| rule | bar on the field days (median over epochs) | b3c quiet rates, per 1,000 (five days) | burst | clean simulator flags (of 327,778) |
|---|---|---|---|---|
| fixed 34.8 | 34.8 | 0.445 to 2.216 (factor 5.0) | 0.785 | 6 |
| learned, flagged values not pooled (card PSF's rule) | -38 to -186 | 253 to 414 | 48 | 43,125 |
| learned, every tested value pooled | 2.3 to 16.5 | 0.890 to 2.527 (factor 2.8) | 1.047 | 353 (bar -8.8) |
| learned, every value pooled, bar at least 0 | 2.3 to 16.5 | 0.890 to 2.527 (factor 2.8) | 1.047 | 58 (bar 0) |

- **Card PSF's pool rule ratchets with this statistic.** A value above the bar is flagged and left out, so each epoch
  trims the pool's upper tail. The next quantile is then the 0.999 quantile of a tail-trimmed sample, which is lower;
  with a pool that turns over every 20 epochs, the bar falls without limit (D is unbounded below). Not usable here. The
  same trimming exists in card PSF's own flag (`src/core/network/qc/PostFitSlip.cpp:128`, the dispatched links are not
  pooled). There the pool holds 100,000 values of a statistic bounded at 0, so the drift is slower; it is not measured
  here (a note for card PSF).
- **Pooling every tested value** keeps the bar on the field days near the fixed bar's level, but lower (median 2 to 16
  against 34.8). It swings within each run (5th to 95th percentile from about -10 to 103), because 10,000 values are about
  10 minutes of the network. The day-to-day factor of the quiet rate falls from 5.0 to 2.8; every quiet rate and the
  burst rise. The pool is network-wide, while b3c's population is five high-latitude stations, so the learned bar does
  not follow their tail.
- **On the simulator** the clean tail above zero is thinner than 1 per 1,000. The learned quantile falls below the
  likelihood ratio's decision point (median -8.8; 353 flags against 6). With the decision point as floor it sits at 0:
  58 flags against 6.
- **Would S2 to S4 read differently?**
  - S2: no for the gate. All nine slips have D of 160 or more, against a learned bar of at most 0 on the simulator.
    The ladder run's flags would rise from 23 to 75 (floored) or 367 (unfloored).
  - S3: yes in the rate, not in the verdict. The burst rate is 1.047 against 0.785. Against its own five quiet values
    [0.890, 2.527] it stays inside; against the registered spread [0.445, 2.216] it is also inside. Burst detection:
    (1,1) 0.99 against 0.97, every other pair 1.00.
  - S4: no. MBAR00UGA G13's D is 3.4e7 against a learned bar of 4.2.

The form of the bar is the managing session's decision. On these numbers, a learned bar in card PSF's form does not
equalize the days, and it needs two changes to be usable: pool every tested value, and floor the bar at the decision
point 0.

## 2026-12-01 (night, later): continued in card GFI2

Stage 3 (the test from the epoch's cross-section, by replay; not built) is in card
[GFI2](GFI2-GF-CROSS-SECTION-TEST.md), opened at this card's 60 KB bar.
