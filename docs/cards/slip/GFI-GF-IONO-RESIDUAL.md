# GFI: the geometry-free jump trigger at 30 s with a data-driven account of the ionospheric residual

**STATUS**

- **id:** GFI
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-01. The arc-scoped geometry-free jump trigger (`network.cycle_slip.gf_arc_jump`) stays at 30 s: with it off, the simulator's (+4, +5) slip is caught by nothing and MBAR00UGA's 16.35 m step of day 147 is missed (card GFB, bars f2 and f4). Under a disturbed ionosphere it fires on the ionosphere: 43 flags per 1,000 link-epochs at five high-latitude stations on day 146, hours 1 and 2, most of them false (card GFB). Stage 1, an offline design by replay with no engine build and no engine run: candidates that account for the ionospheric residual from the data (the link's own prediction, the station's disturbance level at the epoch, the shape of a step, the agreement of the geometry-free, wide-lane and ionosphere-free combinations), each with no fixed floor and no chosen multiplier, graded against the simulator's slip ladder, a semi-synthetic set of slips planted in recorded phases and the real cases. Stage 2 (the build behind one key, off by default) waits for the managing session's word.
- **dates in the text:** 2026-12-01
- **knobs / posture:** none changed. A key for the build is named only in stage 2.
- **code:** none in stage 1. Card on branch `qc/gf-iono-2026-12-01` from the tip of `qc/gf-burst-2026-12-01` (`b2bf658`), worktree `D:/GnssProcessorSupport/worktrees/gf_iono`.
- **run dirs:** no new run. Read: `D:/GnssProcessorSupport/runs_gps/_rap_rft_ctl_n{144,146,147}_6` (the E26 bases of card GFB), `_rap_gfb_s6_on` and `_rap_gfb_s6_inj_on` (simulator, clean and with the slip ladder). Scripts and outputs: `D:/GnssProcessorSupport/gates/gf_iono/`.
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from the author's words of 2026-12-01 on the jump trigger: "The jump trigger probably needs some enhancement for the >1s sampling case. Even with a disturbed ionosphere, we can still use the phase gf combination, but need to be extra careful for the ionospheric residual (contamination). Some data-driven method seems suitable there."

**Outcome.** Pre-registered; the design by replay follows below the method.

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
