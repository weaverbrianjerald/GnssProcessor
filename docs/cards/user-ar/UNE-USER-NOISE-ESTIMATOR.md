# UNE: the user's in-run noise estimator (card UFC continued: the code factor by elevation band and the phase-colour law, from the receiver's own residuals)

**STATUS**

- **id:** UNE
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order (20:42): build the in-run noise estimator that
  card UFC section 4.4 designed, default off, and validate it in four steps (engine equal to the offline reader, the
  truth bed, the 85 reference starts, the 85 dual starts). Why now: the per-pair odds gate refuses the WUH2 day-146 wrong
  fix but delays the first hold on every set (pooled hold share after minute 60, 78.2 to 70.9 %), and the per-receiver
  oracle `ufcy` refused it for 2.2 points; an honest float is the candidate, and it needs the estimator. Arming is the
  author's decision.
- **dates:** 2026-12-03 (pre-registration; built default off the same day, engine `gnss_processor_une2.exe`,
  sha256[:16] a360934ba2ce6677; 44 named unit tests passed; step 1 passed and step 2 missed the same day, validation stopped, section 3; the offline re-registration, section 4, read the same night: no law passes, 4.9; the attribution of E by the bed's truth, 4.10 and 4.11; the troposphere arm, 4.12 and 4.13, 2026-12-04).
- **knobs / posture:** `estimation.user_noise_estimator` (`off`, `measure`, `apply`; default `off`, byte-identical when
  off; ledger row UNVALIDATED); the reference row `agu3_rpbx` of the GPS-only lineage as the base.
- **code:** branch `user/noise-estimator-2026-12-03` (int/2026-12-01 at b9b098a merged with
  `user/iono-row-gm-r2-2026-12-03`); the persistence itself in the shared helper `math/ResidualPersistence` (plain
  series keys and rows, no lag range assumed), with the user's consumer `realtime/UserNoiseEstimator` on top and the
  network's call site stated in section 1.2.
- **run dirs:** `runs_gps/_rap_une0_*`, `_rap_unem_*` (step 1), `_rap_unet{0,m,a}_{szz,s05,s10}` (step 2).
- **source:** the managing session's order of 2026-12-03, 20:42; card [UFC](UFC-USER-FLOAT-CALIBRATION.md) sections 3
  and 4 (4.4 the design); card [IOG](IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md) (the causal lag sums).

**Outcome.** Stopped here (2026-12-04, the managing session's ruling); the estimator stays unbuilt. It was built default off (fba45b8): step 1 passed, step 2 missed on the truth bed. The user's free ionosphere takes most of a band-common phase error out of the per-signal rows, and on the ionosphere-free rows no one-process law fits: a slower process and a satellite-common part remain. The float's over-confidence is neither receiver colour by a one-process law nor the troposphere on the bed (4.13: the troposphere state becomes honest, the float ratio does not move). The held remainder of 6 to 9 mm is unattributed. The troposphere rate continues as card UTR.

> Results are appended TO THIS FILE, below the text.

## 1. The design (card UFC 4.4, with the constants resolved)

**What it estimates, causally, from the user's own receiver.**
1. **A code factor per elevation band.** The post-fit differenced code residuals (the between-satellite rows of the
   consumer, written under their non-pivot satellite), centred on the epoch's mean over the rows of the same signal.
   Lambda_code = 1 + 2 sum_(k=1..K) rho_k, rho_k the pooled lag-k autocorrelation (sum ab / sqrt(sum a^2 sum b^2) over
   the pairs of every series in the band). The band's code variance is multiplied by the armed factor (the sigma by its
   root), in the stochastic model's one weight function.
2. **A phase-colour law per receiver.** The post-fit differenced phase residuals, centred the same way, with the colour
   state's own estimate added back (the row's c_s - c_pivot): the series is the full colour process, so the estimator
   does not talk itself down once the colour is armed (UFC 4.2: Lambda 14.7 to 11.1 with the colour on).
   - tau = dt x the lag at which rho falls below 1/e, linearly interpolated between lags (rho_0 = 1); dt the run's epoch
     spacing;
   - phi = exp(-dt / tau); the coloured share f from a first-order process beside white noise over the K lags,
     Lambda - 1 = 2 f phi (1 - phi^K) / (1 - phi);
   - the colour sigma at zenith sigma_c = sigma_w sqrt(f / (1 - f)), ADDED on today's white phase sigma_w
     (`filter.measurement_noise.phase_std_m`), which is never reduced (UFC 4.1, 4.2: reducing the white part held wrong
     integers). The colour lives in the existing phase-colour family of `StateManager` with the same elevation law
     (sigma_c / sin(max(e, floor))).

**A series** is one kind (code or phase), signal, satellite, pivot and elevation band, over consecutive epochs (the
previous point exactly dt earlier). A gap, a pivot change or a band change starts a new series (counted). Pairs are
counted only inside a series, and both points of a pair lie in the window [t - W, t].

**Its sampling error.** Delete-one-series jackknife over the series in the window (the lag sums are additive by series):
SE^2 = (n - 1) / n sum_i (theta_(-i) - mean)^2, for each band's Lambda_code, for sigma_c and for tau.

**Arming, one rule for the first arm and a re-arm.** Each quantity has an armed value, at the start today's model (code
factor 1, colour off: sigma_c = 0). When an estimate exists, its candidate (the code factor max(1, Lambda_code); the law
(sigma_c, tau)) replaces the armed value when it differs from it by more than z SE (for the law: sigma_c or tau). An
estimate lost (the window no longer holds one) returns that quantity to today's model. Every edge is an event, counted:
armed, re-armed, lost; a colour armed or lost also births or prunes the colour states (born at their stationary
variance, as 233a08c does at a satellite's return).

**Modes.** `measure` estimates and traces the laws without applying them (the closed loop byte-identical to `off`);
`apply` applies them from the epoch after the estimate. With `estimation.phase_colour_state` on as well, the configured
law (an instrument) keeps the colour and the estimator applies only the code factor (logged).

**Output.** `logs/user_noise_estimator.csv` (one row per epoch, only when armed): per band the estimate, its SE, the
series and pairs, the armed factor; the phase law (Lambda, tau, f, sigma_c, their SEs, the armed sigma_c and tau). The
run-end line: epochs with and without an estimate, the armed values at the end and their range, arms, re-arms and losses
by quantity.

**Constants.** None is tuned on the 85 starts.

| Constant | In card UFC 4.4 | In the build | Reason |
|---|---|---|---|
| Band edges | 10, 30, 50, 90 deg | kept, design value | the bands of the offline measurement (UFC 3.2); 10 deg is the elevation mask |
| Lags | 1 to 20 | K = 20, design value | the reach of the offline measurement; the fixture's code multipath (300 s) is 10 lags; the phase 1/e lags run from 3 to beyond 20 |
| Window | 60 min | W = 3600 s, design value | card IOG's window; a receiver's surroundings change over a pass; a shorter window only raises the SE, which governs the arming |
| Pairs needed | 200 | replaced | an estimate exists when every lag 1 to K has pairs and the window holds at least two series (the jackknife needs two); its use is governed by its SE |
| Code factor clip | 1 to 25 | lower 1 kept (design), upper replaced | the estimator never makes the code more confident than today's model; no upper clip: a factor is armed only when it differs from the armed one by more than z SE |
| tau cap | 600 s | K dt, structural | the autocorrelation is observed to lag K; a crossing beyond it gives tau = K dt, a lower bound, counted |
| Coloured share f | 0.10 to 0.95 (offline law) | upper 0.95 kept (design), lower replaced | f near 1 is a colour without bound (sigma_c above 4.4 sigma_w), beyond what a white plus first-order split over K lags resolves; the colour is armed only when sigma_c exceeds z SE |
| Re-arm | a factor of 1.5 | replaced | the new value differs from the armed one by more than z SE |
| Level z | none | 2, design value | about 95 % two-sided |
| dt | 30 s | measured | the spacing of the estimator's first two epochs; an epoch at another spacing breaks the series (counted) |

**One owner.** The lag sums and the series bookkeeping are one class, `WindowedLagSums` (math), generalized from card
IOG's `IonoCorrelationTime`, which now uses it with one lag. The code factor is applied in `StochasticModelWeight`
(`computeVariance`). The colour law is read by `StateManager` (the family's Gauss-Markov propagation and its
stationary sigma).

## 2. Validation, in order (each step a decision rule; report once at the end or at a stop)

1. **Engine equals offline.** A `measure` run whose traced laws equal the offline reader's (`une_offline.py`, the same
   causal rule over the run's own traced residuals) at every epoch within 1e-9 relative; the closed loop byte-identical
   to `off`. Unit cases: on fixed input, Lambda and the 1/e lag equal `ufc_code_acf.py`'s `Acf` when the window holds
   the whole input.
2. **The truth bed.** On the simulator's fixture: the phase colour (4.4 to 4.9 mm, 300 s) and the code multipath (L1 2
   cm, L2 3 cm, 300 s) recovered within their sampling error (stated); the float position's ratio at 1 within its own
   sampling error; 0 wrong held integers. A miss here: stop.
3. **The 85 reference starts** `agu3_ufce_<doy>_<site>` (`apply`) against `agu3_rpbx`: no differing held integer on the
   common held link-epochs; no new wrong-looking hold; the float ratio by time bin and by receiver against the oracle
   `ufcy`; the row (settled, time to 10 and 5 cm, first hold, hold share after minute 60, pooled and by start); when the
   first estimate exists after a cold start (minutes, by receiver); the WUH2 day-146 start on the three-band products
   (fix at minute 49.5): does an estimate exist by then, and is the fix refused.
4. **If 3 holds:** the same on the 85 dual starts on the three-band products, `agu3_e26d` as the control.

## 1.1 Amendment before any run (2026-12-03, written before the first build ran)

Four points of section 1 change in the build. They were decided on the synthetic unit input and on the algebra, before
any run of the engine; none is tuned on the 85 starts.

1. **tau from the lag ratio, not from the 1/e lag.** For a first-order colour beside white noise, rho_k = f phi^k
   (k >= 1), so the 1/e crossing lies at k = (1 + ln f) / (-ln phi): shorter than tau / dt whenever f < 1, and the
   shorter it is, the larger the f that the Lambda relation then needs. On the synthetic input (AR(1) at 0.8 beside
   white noise) the 1/e rule put f at its cap of 0.95 at every epoch. The build uses the ratio that holds for any f:
   with S = sum_(k=1..K) rho_k, sum_(k=2..K) rho_k = phi sum_(k=1..K-1) rho_k, so phi = (S - rho_1) / (S - rho_K) and
   tau = -dt / ln phi. A phi at or above exp(-1/K) (or not finite) is held at exp(-1/K), tau = K dt, the same lower
   bound as in section 1 (counted as `tau_at_bound`). f then follows from the Lambda relation of section 1, clipped to
   [0, 0.95] (a clip counted as `f_at_cap`). The 1/e lag is still computed and traced, and the unit case against card
   UFC's `Acf` compares it (ceiling of the interpolated lag equal to `Acf.efold_lag`).
2. **The input rows are written.** With the key at `measure` or `apply` the engine also writes
   `logs/user_noise_rows.csv` (one row per differenced residual and epoch: time of week, kind, signal, satellite, pivot,
   elevation, residual at 17 significant digits). The satellite trace rounds residuals to 1 micrometre, too coarse for
   an equality at 1e-9; `une_offline.py` reads the rows file. Step 1 also checks the rows against the satellite trace's
   differenced columns within 1e-6 m (the rows are what the filter wrote).
3. **Trace precision.** `logs/user_noise_estimator.csv` writes its values at 10 significant digits; step 1's equality
   is at 1e-9 relative on those values.
4. **The white phase sigma.** sigma_w is `filter.measurement_noise.phase_std_m` read once at the engine's start (the
   default measurement noise): one zenith value for every phase signal. A per-signal or per-block phase sigma of the
   stochastic model, where configured, is not seen; the reference starts and the truth bed weight every phase row with
   the default. The receiver class scales of the fixing gate (narrow-lane and wide-lane sigma scales) do not enter it.

The elevation of a differenced row is that of its non-pivot satellite, as in section 1 ("written under their non-pivot
satellite"); the band of a row and the elevation law of the colour use it.

## 1.2 Amendment before any run (2026-12-03): one persistence helper, two consumers

At 20:43 the managing session added to the order: the persistence part of the estimator gets a second caller, the
network's ring fix (card NFP, branch `docs/nfp-network-float-persistence-2026-12-03`: the 16 stations carrying the holds
the post-fit phase contradicts have a median phase Lambda of 4.78 against 2.84 for the other 39; its proposal scales
the ring fix's stated sigma by sqrt(Lambda_hat) per station and elevation band). The build is split accordingly, before
any run:

- **`ResidualPersistence`** (`include/math/ResidualPersistence.hpp`), a value-type helper with no user type: a row is
  (who, signal, band, reference, residual), plain strings and an integer. It owns the pass bookkeeping (a gap, a
  reference change or a band change starts a pass; the spacing dt measured from the first two epochs), the lag sums
  (one `WindowedLagSums` per pool), and the estimates of section 1 and 1.1 with their jackknife sampling errors:
  Lambda, the 1/e lag, phi and tau. It returns the leave-one-series-out Lambda and phi, so a consumer carries a derived
  quantity through the same jackknife. Pools: all, by band, by who, by who and band. The lag count K, the window, the
  tolerance and the series an estimate needs are the caller's (`PersistenceSpec`): the helper assumes no lag range.
- **`UserNoiseEstimator`** is now the user's consumer of two helpers (code rows pooled by band, phase rows pooled over
  the bands; who = the non-pivot satellite, reference = the pivot, band = its elevation band). It keeps the centring,
  the colour law (f and sigma_c on the helper's Lambda and phi), the arming rule and the counters. The series keys and
  the summation order are those of the first build, so its estimates are unchanged (the unit cases' expected values
  stand as generated).
- Unit cases of the helper alone: `tests/test_residual_persistence.cpp` (suite `ResidualPersistence`): a pool equals a
  helper fed only its rows, bit for bit; K = 2 at a 1 s spacing; the pass counters; a pool without rows sliding out of
  the window; the ratio's phi for an exact first-order correlation at shares 1, 0.6 and 0.3.

**Where a network consumer would call it (not built here).** One helper instance per run, pooled by who and band
(who = the station, band = an elevation band of the satellite, reference = the link's reference when the residual is
differenced, empty otherwise), fed the post-fit phase residual of every station and line of sight once per epoch after
the epoch's last solve. Its run state is cross-epoch state of the network producer, so it is a `NetworkCarryState`
member with its `net::kRunFields` row (CLAUDE.md, "Cross-epoch state"). While it only measures and traces, it is one row
of `kNetworkEpochObservers` (`network/driver/EpochObservers.hpp`), in the FrameDiag slot beside the block Baarda census,
which reads the same post-fit residuals with the same predict-then-update order. Once the ring fix reads its Lambda, the
table's own rule makes it an explicit spine call instead ("a seam that writes ... anything a later non-observer stage
reads, is not an observer"); the ring fix of epoch t then reads the estimate through epoch t - 1.

**One difference to keep (card NFP, "Not determined here").** The network's persistence is short: a 1/e lag under one
minute, against 4 to 5 minutes for the user. At a 30 s spacing that is one or two lags. The user's K = 20 would sum
about 18 lags of noise into the network's Lambda and inflate its sampling error; the network consumer chooses its own K
(and, if the data are at a higher rate, its own dt), stated in its own card. The helper does not change for it.

## 3. Results, 2026-12-03: step 1 passes, step 2 misses (validation stopped)

Engine `gnss_processor_une2.exe` (sha256[:16] a360934ba2ce6677, commit fba45b8 on `user/noise-estimator-2026-12-03`).
Gate folder `D:/GnssProcessorSupport/gates/user_noise/`; runs under `D:/GnssProcessorSupport/runs_gps/`.

### 3.1 Step 1: the engine equals the offline reader (PASS)

Starts 146_wuh2 and 144_badg, `_rap_une0_<start>` (key off) and `_rap_unem_<start>` (measure), each a copy of
`_rap_agu3_rpbx_<start>`; readers `une_step1.py` and `une_offline.py`.

| Start | closed loop (`closed_loop_trace.csv`, `closed_loop_sat_trace.csv`) | trace rows differing from the offline rule (1e-9 relative) | rows against the satellite trace |
|---|---|---|---|
| 146_wuh2 | byte-identical (sha256[:16] 1d1001a5a96d19ba, bbc21564f09ec639) | 0 of 360 epochs (11,369 rows) | code max 5.0e-7 m; phase fit residual 5.0e-7 m |
| 144_badg | byte-identical (1702846a7bff6cc3, e7b377467aa455b2) | 0 of 360 epochs (11,636 rows) | code max 5.0e-7 m; phase fit residual 4.9e-7 m |

The phase rows differ from the trace's `sd_res_phase_m` by up to 1.1 cm on 1,659 (WUH2) and 3,515 (BADG) rows: the base
arms the phase-colour family (`network.phase_colour_state`), and a phase row carries the family's estimate added back
(c_s - c_pivot, section 1, item 1), which the satellite trace does not write. `une_step1.py` therefore compares the code
rows directly and the phase rows by their structure: per epoch, row minus trace fitted by least squares as
c_s - c_pivot with one c per satellite (shared by its signals). The fit leaves at most 5.0e-7 m, inside the trace's
1 micrometre. The 44 named unit tests passed on the same build (suites `ResidualPersistence` and `UserNoiseEstimator`
among them).

### 3.2 Step 2: the truth bed (MISS)

Arms `_rap_unet{0,m,a}_{szz,s05,s10}` (off, measure, apply), copies of card GL5U2 section 4's `_rap_tbl_<rx>` (6 h,
30 s, white phase configured at 3 mm). Reader `une_step2.py` (`step2.txt`). Truth from the fixture
(`runs/simnet60_quiet_col_24h`): white phase 0.5 mm and white code 0.30 m at zenith; phase colour 4.9 mm (SZZ, S10) and
4.4 mm (S05), tau 300 s, band-common; code multipath GPS L1 2 cm and L2 3 cm, tau 300 s. Expected code Lambda per band
(both signals pooled) 1.118. Decided at the last epoch (window: the last hour): each estimate within 2 of its own
jackknife sampling errors; the apply arm's float ratio (card UFC 3.4's statistic, minutes 10 to 50 before the first
hold) within 2 sampling errors of 1 (jackknife over the four 10-minute bins); 0 wrong held integers.

| | SZZ | S05 | S10 |
|---|---|---|---|
| code Lambda, bands 10-30 / 30-50 / 50-90 deg (z against 1.118) | 1.12 (+0.0), 0.53 (-1.2), 1.32 (+1.0) | 2.06 (+1.4), 0.89 (-0.5), 1.62 (+1.0) | 1.24 (+0.3), 1.30 (+0.5), 0.06 (-3.2) MISS |
| code Lambda sampling errors | 0.44, 0.50, 0.21 | 0.66, 0.50, 0.52 | 0.39, 0.41, 0.33 |
| phase f; sigma_c (truth 4.9 / 4.4 / 4.9 mm) | 0.917; 9.96 +- 2.89 mm | 0.950 (cap); 13.08 +- 1.73 mm MISS | 0.950 (cap); 13.08 mm MISS |
| phase tau (truth 300 s) | 408 +- 176 s | 600 s (bound) MISS | 600 s (bound) MISS |
| epochs from hour 2 with tau at its bound K dt = 600 s | 384 of 600 | 526 of 600 | 542 of 600 |
| float ratio off / measure / apply | 2.04 / 2.04 / 1.76 +- 0.08 MISS | 0.71 / 0.71 / 0.62 +- 0.05 MISS | 1.97 / 1.97 / 1.33 +- 0.21 |
| first hold off / apply (min) | 70.0 / 60.0 | 63.0 / 90.0 | 75.5 / none in 6 h |
| hold share off / apply | 80.6 / 66.9 % | 82.5 / 75.0 % | 79.0 / 0.0 % |
| wrong held integers off / apply (tb_grade.py) | 0 / 0 | 0 / 0 | 0 / no hold |

What the miss is (read from the traces, not from new runs):

1. **The colour law reads the configured white phase, not the white part in the residuals.** f is a share of the
   residual's own variance, and the law maps it onto sigma_w = `filter.measurement_noise.phase_std_m` (3 mm on these
   arms). On the bed the white part is 0.5 mm, so the share of the colour is about 0.99, f clips at 0.95, and
   sigma_c = 3 mm x sqrt(19) = 13.08 mm at every clipped epoch (517 of 720 on S10's apply arm): 2.7 to 3 times the
   truth. This is structural, not a sampling error. A form without it takes sigma_c from the residuals' own lag
   covariances (the lag sums hold ab, not only the correlation), not from a share of a configured value. That is a
   design change to section 1 and is not made here.
2. **tau sits at its bound.** From hour 2, phi is at or above exp(-1/20) = 0.951 on 64 to 90 % of the epochs (the
   truth: exp(-30/300) = 0.905); only SZZ's last epoch is inside its error. The post-fit phase residual is more
   persistent than the fixture's colour. One candidate, not tested: every post-fit residual also carries the float
   filter's own slowly converging state error (the float ambiguities), which the lag sums read as colour.
3. **The code factor cannot be decided on this bed.** The multipath's share of the code variance is 0.7 % (expected
   Lambda 1.118), against sampling errors of 0.2 to 0.66 per band: 8 of 9 bands lie within 2 SE because the errors are
   wide. S10's high band (8 series) gives 0.06 (z -3.2). Card UFC section 3 had found the same limit (the bed cannot
   test the code mechanism); the code factor is tested on the field starts only.
4. **In apply the over-large law costs the fix and does not reach a ratio of 1.** S10 holds nothing in 6 h, S05's
   first hold moves from 63 to 90 minutes, SZZ's ratio falls from 2.04 to 1.76. No wrong held integer.

Per section 2 a miss at step 2 stops the validation: steps 3 and 4 (the 85 reference and dual starts) were not run.
Nothing is armed, merged or pushed. The decision on a revised law (item 1) and a test of item 2's candidate rests with
the managing session and the author.

### 3.3 Where a network observer calls the helper (section 1.2, unchanged)

No change: one `ResidualPersistence` per run, pooling by who and band, as a `NetworkCarryState` member with its
`kRunFields` row; measure-only as a row of `kNetworkEpochObservers`; an explicit spine call once the ring fix reads it.
Item 1 above does not touch the helper: it concerns the user's law built on it.

## 4. Re-registration, offline first (2026-12-03, the managing session's ruling of 23:10; written before any reading)

No build and no run until a law recovers the bed's truth offline. Steps 3 and 4 stay stopped.

### 4.1 What changes

The colour's size comes from the residuals' own lag statistics as an absolute value, brought to zenith, and is added on
the configured white phase as before (never reduced). The white part read at lag 0 is traced in measure only, never
applied. An estimate at a bound or a clip is "not identified": counted, today's model stands, never applied as a value.

### 4.2 Inputs (no new run)

- The rows files of `_rap_unetm_{szz,s05,s10}` (section 3.2); the field arms `_rap_unem_{146_wuh2,144_badg}` are shown
  and not tuned on.
- The fixture's truth: the colour of each satellite and epoch (`truth_phase_colour.csv`, column `e_m`), azimuth and
  elevation (`truth_atmo.csv`).
- Held or float: the satellite trace's `amb_var` (held at or below 1e-6, as `tb_grade.py`).

### 4.3 The three forms, on the sums the helper already keeps

Per lag k, the sums ab, aa, bb and n of the pooled phase rows give C(k) = ab / n and g(k) = (aa + bb - 2 ab) / (2 n),
half the mean squared difference at lag k. No addition to the helper is needed.

- **L1**, C(k) = A phi^k (section 3's proposal made absolute): phi = (S - C1) / (S - CK) with S = sum C(k), and A from
  the sum, A = S (1 - phi) / (phi (1 - phi^K)).
- **L2**, C(k) = A phi^k + B, a floor B fitted over lags 1 to K: weighted least squares (weights n_k), A and B linear,
  phi on a grid.
- **L3**, g(k) = s_w^2 + A (1 - phi^k): blind to anything constant over the lag reach; no mean is needed. Same fit.
- The grid: tau from dt / 2 = 15 s to K dt = 600 s. tau at either end, or A not positive, is not identified.
- Zenith: sigma_c^2 = A / Q, Q the mean over the window's pairs of the factor that takes a unit colour at zenith to the
  row. A centred between-satellite row is e_s - mean_j(e_j) over the m rows of its signal at the epoch (the pivot
  cancels exactly), so with g = 1 / sin(max(el, 20 deg)) (the fixture's law and the family's), the factor at lag 0 is
  q_s = g_s^2 (1 - 2 / m) + sum_j g_j^2 / m^2.
  - **Q_c** uses the centring alone: the engine can compute it from the rows.
  - **Q_p** also takes the kinematic position's share: the user is kinematic (`position_q` 100), so each epoch the
    position takes three parts of the band-common colour through the geometry. Q_p is the weighted (sin^2 el)
    least-squares projector, computed from the truth azimuth and elevation.
- The sampling error: the delete-one-series jackknife of section 1.

### 4.4 Expected values under the fixture's truth (point 2a)

- E[C(k)] = sigma_c^2 phi^k Q_p,k, with Q_p,k the lag-k factor of the projector, phi = exp(-30 / 300) = 0.905.
- E[g(k)] = s_w^2 Q_w + sigma_c^2 Q_p (1 - phi^k), the white part (0.5 mm at zenith, the fixture's white law) through
  the same projector.
- Order of the position's share: about 3 of the m (8 to 10) satellite rows, so A falls by about a third against Q_c
  alone. A form normalized by Q_c is therefore expected to read sigma_c low by about sqrt(1 - 3 / m) (0.8 to 0.85);
  with Q_p it is expected at the truth.
- The ionosphere takes none of the band-common colour (its geometry-free combination holds none). The troposphere
  (q 1e-9) takes none epoch by epoch.

### 4.5 The cause of tau at its bound (point 2b): the prediction, written now

A float ambiguity over a pass of age T carries the running mean of the colour, with a variance of about
sigma_c^2 g^2 2 tau / T: a floor nearly constant over the lag reach (a third of the colour at T = 30 min, a sixth at
60 min). A held ambiguity carries none.

| | Prediction if the float states are the cause |
|---|---|
| P1 | B is larger on rows whose ambiguity is float than on held rows (held B near 0) |
| P2 | B falls with the hour since the start, and with the pass's age |
| P3 | L1's phi is highest where B is largest (float rows, early hours) |

A direct check beside it: D = row - (the truth colour through the same differencing and centring) is what the filter
took plus the white part. Its lag covariance and its cross-covariance with the colour, by held or float and by hour,
show the floor without a fit. If B does not behave so, the section names what else it is.

### 4.6 Whether 2 SE is a level (point 2c)

Synthetic series, no engine: white plus first-order colour at a 30 s spacing, with the window (60 min), the pass lengths
and the series count of a real start (the rows of `_rap_unem_146_wuh2`, each band's code series and the phase series).

- **Field range:** code Lambda 3, 8 and 15 with 1/e lags of 3, 10 and 20 or more.
- **Bed values:** code Lambda 1.118; phase sigma_c 4.9 mm on 0.5 mm white, tau 300 s.
- **Centring:** each case with and without the per-epoch centring over the epoch's rows.
- **Read:** 400 draws each, at the last epoch, the share of draws whose estimate +- 2 SE covers the truth, for code
  Lambda (section 1's rule) and for sigma_c and tau (each form).
- **Level:** a coverage below 90 % says z = 2 is not a level, and the section then names the error the arming rule
  needs.

### 4.7 Decision rule (fixed now)

A law passes when all three hold:
1. sigma_c and tau lie within 2 SE of the truth on all three receivers at the last epoch;
2. its SE tells the truth from section 3's 13.08 mm and 600 s (each more than 2 SE from the truth);
3. a bound or a clip is reached on no more than 5 % of the epochs from hour 2.

Shown beside the rule: the share of epochs from hour 2 inside 2 SE, and C(k) and g(k) for k = 0 to 20 against the
curves of 4.4.

### 4.8 The new step 2 (after an offline pass only)

One build at priority 06 (measure identical to off, as before). The bed with the white phase configured at the
fixture's 0.5 mm:
1. an oracle arm, the fixture's law set by hand in the colour family;
2. measure on the oracle arm: the estimator returns the configured truth within its error (the fixed point);
3. apply from today's model: the law reached within its error, and first hold, hold share and float ratio equal to the
   oracle arm's within their sampling errors;
4. 0 wrong held integers in every arm.

The ratio is compared with the oracle's, not with 1; an oracle ratio far from 1 is reported apart.

The arms' corrections: the truth bed replays no network run. It reads the simulator's truth written as the wire
(`runs_gps/_user/dfg/truthprod/products_truth_s6.txt`, `products_truth.py`; the template `_rap_gl5r_s_6` supplies
only the header and the epoch grid). The code factor's evidence is 4.6 and the field starts of step 3 (this bed's
multipath share cannot decide it).

### 4.9 Results of the offline reading (2026-12-03): no law passes; the ionosphere takes most of the colour

Readers in `gates/user_noise/`: `une_law.py` (`law.txt`), `une_cause.py` (`cause.txt`), `une_law_if.py` (`law_if.txt`),
`une_coverage.py` (`coverage_code.txt`, `coverage_phase.txt`). No engine run, no slot.

**1. The three forms on the engine's rows: all fail on all three receivers.** σ_c and τ at the last epoch, rows at
zenith by Q_p:

| | SZZ (4.9 mm) | S05 (4.4 mm) | S10 (4.9 mm) |
|---|---|---|---|
| L1 | 2.21 mm, τ at bound | 2.57 mm, τ at bound | 4.17 mm, τ at bound |
| L2 | 1.92 +- 0.28 mm, 476 s | 1.60 +- 0.30 mm, 311 s | 0.89 mm, 45 s |
| L3 | 1.66 +- 0.20 mm, 368 s | 1.69 +- 0.35 mm, 385 s | 1.51 +- 0.20 mm, 348 s |
| L1 not identified from hour 2 | 81 % | 88 % | 90 % |

With Q_c the values are lower again (L3 1.04 to 1.20 mm). Per-row division by √q_p is unstable: rows that the position
nearly cancels have a small q. Section 4.3's form (rows divided before the sums) is replaced in reading 2 by the
pooled ratio A / Q.

**2. Why: the ionosphere's share. Section 4.4's "the ionosphere takes none" was wrong.**
- The user's slant ionosphere is free (q 1e-3 m^2/s, about 0.17 m per epoch) and enters the phases as (-1, -γ).
  The band-common colour (1, 1) is not orthogonal to it.
- So the ionosphere takes part of the colour each epoch. A free ionosphere leaves L1 with +0.287 c and L2 with
  -0.174 c: 94 % of the colour's variance leaves the per-signal rows.
- Measured, the slope of each signal's row on the truth row:

  | Signal | Predicted | SZZ | S05 | S10 |
  |---|---|---|---|---|
  | L1 | +0.287 | +0.22 | +0.19 | +0.22 |
  | L2 | -0.174 | -0.13 | -0.08 | -0.07 |

  The signs and the order agree. The size is about 70 % of the free-ionosphere value (the colour family and the
  ambiguities share the rest).
- A row's spread is a third of the colour's, on SZZ and S10: 1.8 and 2.0 mm against 6.4 and 6.7 mm, the same
  differencing and centring.
- The position's share, predicted at about 3 of m rows: measured 1 - Q_p / Q_c = 0.32 to 0.36.
- The truth colour taken through the differencing, the centring and the position share reproduces the expected curve
  σ_c^2 Q_p φ^k: on S10, 72.0 against 69.8 mm^2 at k = 1 and 10.7 against 10.4 at k = 20.

The geometry and the elevation law are thus right. The per-signal post-fit rows simply do not hold the colour.

**3. The ionosphere-free combination of the rows recovers the colour's size, not yet its time.** a r_L1 + b r_L2,
with a = γ / (γ - 1) and b = -1 / (γ - 1), of one satellite's rows (same epoch, same pivot) cancels the ionosphere's
share exactly. Last epoch, Q_p (pooled ratio):

| | SZZ (4.9 mm, 300 s) | S05 (4.4 mm, 300 s) | S10 (4.9 mm, 300 s) |
|---|---|---|---|
| L1 | 5.76 +- 1.16 mm, 150 +- 106 s | 4.82 +- 0.77 mm, τ at bound | 4.41 +- 0.50 mm, 253 +- 121 s |
| L2 | 6.44 +- 1.26 mm, 348 +- 227 s | 4.97 +- 0.67 mm, 89 +- 14 s | 4.59 +- 0.50 mm, 135 +- 34 s |
| L3 | 6.20 +- 1.61 mm, 335 +- 136 s | 4.81 +- 0.60 mm, 84 +- 17 s | 4.42 +- 0.51 mm, 163 +- 63 s |
| L1 inside 2 SE from hour 2; not identified | 0.73; 0.03 | 0.89; 0.04 | 0.73; 0.23 |

Decision rule 4.7: L1, L2 and L3 all FAIL:
- S05's τ;
- the shares from hour 2 inside 2 SE (0.29 to 0.89);
- L1 not identified on S10 for 23 % of the epochs.

With Q_c, σ_c reads lower by 14 % (the position's share, as 4.4 predicted).

The ionosphere-free row still carries a second part E = row - truth colour:
- size about 7 mm (per series);
- correlation 0.82 at lag 1 and 0.43 at lag 20;
- lag covariance 50 down to 24 mm^2 on SZZ, against a colour of 63 down to 8.

It is not a time misalignment: the cross-correlation with the truth peaks at shift 0. It is not the add-back: the
colour state's partial is +1 on every phase row, and the engine restores the same state value. It is not yet
attributed. The candidates:
- the per-signal float ambiguities, which the ionosphere-free weights amplify by about 3;
- the filter's split of position, troposphere and colour family, which differs from section 4.3's instantaneous
  projector.

**4. The cause test (4.5): the prediction fails.** `cause.txt`, L2's floor B in mm^2, Q_p:

| Prediction | Result |
|---|---|
| P1 (float B > held B) | fails: held 8.8 against float 3.0 (S05); 61 against 33 (S10) |
| P2 (B falls with the hour and the arc's age) | fails: no monotone fall (SZZ 1 to 5, S05 0 to 14, S10 0 to 97 by hour) |
| P3 (L1's φ highest where B is largest) | holds only in part: φ is near or above the bound in most subsets |

The floor of the per-signal rows is therefore not the float states' running mean. It is named instead as the
ionosphere's share (item 2) together with E (item 3). On S10 the floor reaches 40 to 100 mm^2 from hour 2, where the
direct D (row - truth colour) carries the same size: an offset the post-fit rows hold beside the colour.

**5. Coverage (4.6): 2 SE is not a level.** 150 draws per case on the WUH2 day-146 structure.

| Estimate | Delete one series, z = 2 | Delete one satellite, t at (satellites - 1) |
|---|---|---|
| Code Λ, band 0 (23 series) | 85 to 93 % | 86 to 93 % |
| Code Λ, band 1 (10 series) | 81 to 91 % | 84 to 93 % |
| Code Λ, band 2 (4 series) | 77 to 86 % | 89 to 99 % |
| Phase σ_c, band-common colour, rows as the engine's | 67 to 76 % | 79 to 85 % |
| Phase τ, the same | 63 to 76 % | about 81 % |
| Phase σ_c, colour per signal, rows as the engine's | 84 to 92 % | 86 to 92 % |

The estimates themselves are unbiased on these synthetic rows (median 4.87 to 4.99 mm, 275 to 308 s). The jackknife is
narrow because the series are not independent: a satellite's L1 and L2 series share its colour, and its passes are
pieces of one process. Deleting a satellite with a t quantile brings the code factor near a level. The phase still
falls short of 95 %, so its arming rule needs a wider error. A delete-one-satellite jackknife computed on the
ionosphere-free rows (one series per satellite, so the dependence between L1 and L2 disappears) is the candidate. It
is to be checked by the same coverage run before any use. S10's high-band code Λ of 0.06 (z -3.2) at 8 series is
consistent with the 77 to 86 % coverage of four to eight series.

**6. The field arms** (shown, not tuned on): the per-signal rows give σ_c 1.0 to 4.5 mm and τ from 25 s to the bound.
Item 2 makes them uninterpretable.

**7. Recommendation.** No law passes; nothing is built.
- **Next offline reading,** before any build:
  1. the forms on the ionosphere-free rows, with E attributed or removed (by held or float of both signals, and with
     the filter's own H P+ H^T in place of the instantaneous projector, which needs the engine to write it);
  2. their error by deleting one satellite, under the coverage run of 4.6 on ionosphere-free synthetic rows.
- **Candidate law:** L1 on the ionosphere-free rows, normalized by the pooled ratio Q_p. It recovers σ_c within 2 SE
  on two of three receivers and separates it from 13.08 mm; τ is not yet reliable.
- **A finding beside the estimator:** the user's free slant ionosphere takes most of a band-common phase error each
  epoch. Its estimates then carry a coloured error that its covariance does not describe. This is a candidate
  mechanism of the float's over-confidence itself (card UFC), to be tested separately: the ionosphere's error against
  the fixture's truth on these runs, by the colour's sign.

The reading list of the ruling (residual-based estimation with the H P+ H^T term; innovation correlation;
autocovariance least squares; variance components for time-correlated GNSS data) was not checked in this session and
is not cited.

### 4.10 Attribution of E by the bed's truth (2026-12-03, the managing session's order; written before the reading)

No engine change, no slot, no law chosen before it. The free-ionosphere algebra of 4.9 item 2 was checked by the
managing session: it leaves +0.287 on L1 and -0.174 on L2 of the ionosphere-free residual. The geometry takes 0.34,
which leaves +0.19 and -0.115, the measured slopes.

**Why E reaches the rows.** The arms carry the colour family (one state per satellite, shared by its signals). That
state absorbs any slow band-common per-satellite error the other states do not take, and the add-back restores it.
The managing session's reading of the five rows files fits this: L1 against L2 of the same satellite and epoch has
slope +0.70 (S10), +0.31 (S05), -0.03 (SZZ), +0.28 (146_wuh2) and +0.66 (144_badg), where a free ionosphere acting
alone gives -1.647.

**The decomposition.** For one satellite and epoch, every term of the ionosphere-free row
row_IF = a row_L1 + b row_L2 is formed from truth and taken through the same differencing and centring as the row:

| Term | Formed as | Source |
|---|---|---|
| T_c | the colour, e_m | `truth_phase_colour.csv` |
| T_pos | + u_s . dx | dx = the user's position error in east, north and up (`closed_loop_trace.csv`, estimate minus truth); u_s the line of sight from the truth azimuth and elevation |
| T_trop | - m_w(el_s) (zwd_hat - zwd_true) | zwd_hat from the engine log's per-epoch line (`[RT] Epoch n: ... zwd=`, 720 of 720 epochs); zwd_true from `truth_tropo.csv`; m_w the Niell wet mapping (the user's `mapping=nmf`) at the receiver's latitude |
| amb | float rows only | the remainder by held or float |

E0 = row_IF - T_c (section 4.9's E, without the instantaneous projector), E1 = E0 - T_pos and E2 = E1 - T_trop.
Reported, from hour 2 and by held or float rows (both signals) and by elevation band: each step's share of the
variance of E0, the lag correlation of the remainder, and the free least-squares coefficient of each term (+1
expected for each, as the terms are signed).

**Predictions, written now.**

| | Prediction |
|---|---|
| a. Troposphere | T_trop explains a part of E0 that grows toward the low band (10 to 30 deg), on held and float rows alike, slow (the ZWD error moves over tens of minutes) |
| b. The product's own error | Near zero on this bed. The corrections are the simulator's truth written as the wire (`products_truth_s6.txt`: satellite clock 0 against the simulator's own clock file, biases the truth biases). The per-satellite correlation of E2 between the three receivers on common satellites is near zero, and the field twin (point 5 of the order) is not asked for. |
| c. Ambiguities | Held rows carry no ambiguity term: after T_pos and T_trop their remainder is near the white level (0.5 mm per signal, about 1.5 mm in the ionosphere-free combination, times the centring factor). Float rows keep a larger remainder, their ambiguities' error (absorbing the slow terms). |
| d. Model differences | Read only if a to c leave a remainder on held rows (wind-up, antenna). |

**What the reading decides** (the managing session's three outcomes, fixed now):
1. E small once attributed: the estimator goes on, on ionosphere-free rows, with a law of the form the rows show.
2. E is the troposphere state's error: card UFC's over-confidence is a troposphere matter (its process noise or its
   stated sigma is the lever), not a receiver-noise matter.
3. E is the product's error: the network states it and the user carries it in the colour state's law, with nothing
   estimated at the user.

If E is a second, slower process, a one-process law is the wrong form whatever the rows.

### 4.11 Results of the attribution (2026-12-03): E is in part the up and troposphere pair, the troposphere state is over-confident, and a slower process remains

Offline, no slot, no engine change. Readers in `D:/GnssProcessorSupport/gates/user_noise`: `une_attr.py` (the
decomposition of 4.10, output `attr.txt`), `une_attr2.py` (point d, `attr2.txt`) and `une_attr3.py` (the states
against their stated sigmas and the satellite-common part, `attr3.txt`). Arms `_rap_unetm_{szz,s05,s10}`, from hour 2,
ionosphere-free rows (one satellite and epoch, both signals present, elevation 10 deg and above). Held and float mean
both signals held or both float; no mixed row occurs. `une_attr3.py` was not pre-registered: it is a check added
after the first reading, and it is reported as such.

**1. Size and share, held and float.** Standard deviations in mm; the shares are of var(E0), with each term
subtracted at its signed coefficient +1, in the order of 4.10; the coefficients are the free least-squares fit of
T_pos and T_trop together on E0.

| Receiver, rows | n | E0 | E1 (minus T_pos) | E2 (minus T_trop) | share removed: T_pos, then + T_trop | coef pos, trop |
|---|---|---|---|---|---|---|
| SZZ held | 3302 | 8.22 | 9.24 | 5.95 | -0.27, +0.47 | +0.73, +0.70 |
| SZZ float | 1076 | 11.77 | 16.76 | 15.74 | -1.03, -0.79 | +0.16, +0.16 |
| S05 held | 2679 | 8.84 | 11.22 | 8.74 | -0.61, +0.02 | +0.54, +0.46 |
| S05 float | 1974 | 9.29 | 13.34 | 14.59 | -1.06, -1.47 | +0.09, +0.00 |
| S10 held | 2688 | 9.76 | 9.40 | 6.75 | +0.07, +0.52 | +0.80, +0.68 |
| S10 float | 2087 | 11.90 | 16.80 | 16.98 | -0.99, -1.04 | +0.14, -0.03 |

- The fit trained on hours 2 and 3 and read on hours 4 to 6 (held rows, `attr2.txt`) removes +0.45 (SZZ), +0.09 (S05)
  and +0.48 (S10) of var(E0), with coefficients pos +0.72, +0.70, +0.82 and trop +0.71, +0.33, +0.54.
- The terms come as a pair: subtracting T_pos first raises the variance of the held E0 on SZZ and S05 (S10 +0.07),
  and adding T_trop then lowers it. The user's up error and ZWD error are anticorrelated (-0.76, -0.73, -0.47;
  `attr3.txt`), the known trade between the two states, so the attributable part is the pair.

**2. By elevation band, held rows** (share removed by T_pos and T_trop at +1; coefficients of the joint fit):

| Receiver | 10 to 30 deg | 30 to 50 deg | 50 to 90 deg |
|---|---|---|---|
| SZZ | +0.51 (pos +0.91, trop +0.98) | +0.32 (+0.61, +0.55) | +0.44 (+0.68, +0.58) |
| S05 | +0.39 (+0.89, +0.90) | -0.26 (+0.46, +0.32) | -1.11 (+0.39, +0.26) |
| S10 | +0.47 (+0.73, +0.94) | +0.39 (+0.76, +0.43) | +0.72 (+0.90, +0.63) |

In the low band the coefficients come near +1 on all three receivers: there the rows carry the pair's error whole.
Above it they fall to 0.3 to 0.9: another state (the colour family's, or the float ambiguities of the other
satellites through the centring) takes a part of it. The share does not grow toward the low band (S10's high band
removes the most).

**3. The states against their stated sigmas** (`attr3.txt`, 600 epochs from hour 2 per receiver):

| Receiver | ZWD rms error / stated sigma (mm) | ZWD rms z | ZWD share with abs(z) > 2 | up rms z | east, north rms z |
|---|---|---|---|---|---|
| SZZ | 9.6 / 2.6 | 3.97 | 0.550 | 1.06 | 0.57, 0.61 |
| S05 | 10.0 / 2.4 | 4.34 | 0.603 | 1.07 | 0.78, 0.68 |
| S10 | 7.0 / 2.6 | 2.76 | 0.493 | 0.97 | 1.30, 0.66 |

- The ZWD state is over-confident by a factor 2.8 to 4.3; the position is not (up honest; horizontal honest or
  under-confident, apart from S10 east at 1.30).
- The cause is visible in the configurations. The arms' `filter.process_noise.troposphere_q` is 1e-9 m^2/s. The
  fixture's truth ZWD is a Gauss-Markov process of 10 mm and 3600 s (`zwd_rw_sigma_m` 0.01, `zwd_rw_tau_s` 3600 in
  `runs/simnet60_quiet_col_24h/_child_*.json`), whose driving variance 2 sigma^2 / tau is 5.6e-8 m^2/s: 56 times the
  filter's. Over the colour's 300 s the truth moves about 4.1 mm and the filter allows 0.55 mm.
- Whether this is card UFC's over-confidence of the float is not read here: that needs a run of the bed with
  `troposphere_q` at the fixture's value (a slot, not taken). The field's own troposphere variability is a separate
  number, not read here.

**4. The satellite-common part (point b).** Only S05 and S10 share satellites in this window. E2 between them, on
common satellites and epochs: +0.244 over all rows (3110 rows, 16 satellites); +0.298 over held rows of both (1752
rows, 12 satellites; covariance 16.3 mm^2 against variances 77.6 and 38.7 mm^2). The per-satellite correlation ranges
from -0.05 (G07) to +0.73 (G04); means of the same satellite differ in sign at G08, G09 and G30. On this bed the
corrections are the simulator's truth, so the part is not the network product's error. It is unattributed: the
candidates are satellite-side models evaluated alike by both receivers (orbit and clock interpolation of the truth
wire, satellite antenna offset, satellite wind-up), not tested.

**5. The remainder's time.** Lag correlation of held E2 at 1, 10 and 20 epochs: SZZ +0.73, +0.17, +0.36; S05 +0.87,
+0.47, +0.53; S10 +0.77, +0.19, +0.28. A 300 s process gives +0.90, +0.37, +0.14. Lag 20 stands two to four times
above it, and on SZZ above lag 10: a fast part and a slow part, the slow one slower than the colour (the fixture's
3600 s troposphere, taken in part by other states, is one candidate; the satellite-common part is another).

**6. The predictions of 4.10:**

| | Prediction | Result |
|---|---|---|
| a. Troposphere | a part of E0 growing toward the low band, held and float alike, slow | **in part.** Present on held rows only, and only jointly with the up error (shares +0.09 to +0.48 of the held E0); coefficients near +1 in the low band; the share does not grow toward it; absent on float rows |
| b. The product | near zero; cross-receiver correlation near zero | **fails in its second half.** The product is truth, so its error is zero, but held E2 shares +0.30 between S05 and S10: a satellite-common part, unattributed |
| c. Ambiguities | held remainder near the white level; float larger | **float holds** (coefficients 0.00 to 0.16; subtracting the terms raises the variance: the float ambiguities took the slow terms). **Held fails**: remainder 5.95, 8.74 and 6.75 mm against a white level of about 1.4 mm (0.5 mm times sqrt(a^2 + b^2) = 2.98, times the centring factor) |
| d. Model differences | read only if a remainder is left | read for the elevation-only term (GMF truth against the user's Niell, basis (1/sin el)^k, k 1 to 4, trained on hours 2 and 3): **null**, at most +0.02 of var(E2) on hours 4 to 6. Wind-up and antenna terms not read |

**7. The decision of 4.10:**
1. **E small once attributed: no.** The held remainder is 6 to 9 mm, four to six times the white level.
2. **E is the troposphere state's error: in part, and the state is measurably over-confident.** Of the held E0, 0.09
   to 0.48 is the up and ZWD pair, and the ZWD state states 2.4 to 2.6 mm against 7 to 10 mm, with a process noise 56
   times below the bed's truth. On this bed the troposphere's process noise is a named lever. Its effect on the float's
   over-confidence (card UFC) is untested.
3. **E is the product's error: not on this bed.** A satellite-common part exists (held E2 correlation +0.30 between
   S05 and S10) and is not the product.

**A second, slower process is present** (item 5), so a one-process law is the wrong form on these rows: no law is
chosen and nothing is built. The estimator stays default off and stopped.

**8. Instruments that read per-signal post-fit phase rows** (point 6 of the order; nothing changed). With a free
per-satellite ionosphere, a per-signal row keeps +0.287 (L1) and -0.174 (L2) of a band-common phase error; an
ionosphere-free combination keeps it whole up to its scale.

| Instrument | Where | Row it reads |
|---|---|---|
| Coherent pivot-offset detector, phase per signal | `kalman::kPivotDetectors` row 1, stage S3 of `src/core/filter/KalmanPostFitQc.cpp` (table in `include/filter/KalmanPostFitQc.hpp`) | post-fit single-difference phase rows grouped by (pivot, full signal); median and MAD per group |
| Coherent pivot-offset detector, phase cross-band | the same table, row 2 | the same per-signal rows pooled across bands per pivot (not combined) |
| Post-fit outlier test and phase response | stages S4 to S6 of the same file | each row's standardized post-fit residual (Huber inflation of sub-cycle phase rows, then the largest row against the sigma threshold or the Baarda w-test) |
| Innovation identification | `include/filter/InnovationIdentification.hpp` (`estimation.innovation_identification`, true in these arms) | per-signal innovations v = y - H x-, with S = H P- H^T + R: a pre-update row; the ionosphere takes its share through the predicted state only, so the 0.287 and -0.174 shares do not apply as such |
| The user's noise estimator (this card) | `realtime/UserNoiseEstimator` over `math/ResidualPersistence` | per-signal post-fit rows, centred per epoch and signal (sections 1 and 3) |
| Card NFP, network | `logs/network_pf_rows.csv` on the branch of card NFP (worktree `nfp`) | post-fit rows per (epoch, station, satellite, signal, kind), phase L1C and L2W, persistence per (station, satellite, signal, kind) arc; beside them b = (r_L1C - g r_L2W) / (1 + g^2), g = (lambda1 / lambda2)^2, which is ionosphere-free and keeps (1 - g) / (1 + g^2) = 0.287 of a band-common error whatever the ionosphere takes; its persistence (rho, Lambda) is scale-free |

The network runs a free per-line-of-sight slant ionosphere as well, so NFP's per-signal L1C and L2W rows lose a
band-common error to it as the user's do; its b does not.

### 4.12 The troposphere arm on the bed (2026-12-04, the managing session's order; written before the runs)

The managing session checked 4.11 item 3 with its own reader (`gates/manager_tools/zwd_truth_check.py` on
`_rap_unet0_*`: the same figures) and found the user's `troposphere_q` at 1e-9 m^2/s on the bed and in the field
reference `agu3_rpbx`, while the network of the same lineage carries its ZWD at `zwd_carry_q` 5e-8: producer and user
differ by 50 on one quantity. It approved one bed arm.

**Arms** (engine `gnss_processor_une2.exe`, one slot each, priority 06):
- `_rap_unetq_<rx>`, rx szz, s05, s10: the `_rap_unetm_<rx>` arm (estimator in measure mode, so the rows file exists;
  closed loop identical to key off, section 3.1) with `filter.process_noise.troposphere_q` 5.6e-8 (the fixture's
  driving variance, 2 sigma^2 / tau for 10 mm and 3600 s) and nothing else. Controls `_rap_unetm_<rx>` and
  `_rap_unet0_<rx>`, already run on the same engine.
- **On the network's own products** (`_rap_sb1203_m1203r3_s_6/products.txt`, where the product carries its error):
  the pair `_rap_unetpm_szz` (control) and `_rap_unetpq_szz` (arm), each the `_rap_unetm_szz` arm with
  `network.closed_loop.replay_products_path` changed (and the arm also with `troposphere_q`). SZZ only: S05 and S10 are
  stations of that network, so their replay would read a product their own data shaped.

**The readings, with what is expected before the run:**

| | Reading | Expected |
|---|---|---|
| a | ZWD rms z and its share of epochs with abs(z) > 2, from hour 2 (`une_attr3.py`); the up error's rms z | ZWD rms z falls from 2.8 to 4.3 to 1.0 to 1.6, the share from 49 to 60 % to 5 to 15 %. The stated sigma rises from 2.5 mm to about 6 to 9 mm and the actual error falls a little (7 to 10 mm to 5 to 8 mm), since the state can now follow the truth's hour-scale wander. The up error's rms z stays within 0.9 to 1.2 |
| b | card UFC's float ratio (`ufc_truthbed_position.py` statistic: RMS of 3D error over stated sd before the first hold, minutes 10 to 50); control 2.04 / 0.71 / 1.97 | moves toward 1 by a small amount: SZZ and S10 to 1.7 to 1.9, S05 stays below 1. The float phase's colour (card UFC 3.4: the colour state takes SZZ to 1.21) is the larger cause; the troposphere is a second one through the up and ZWD trade |
| c | first hold, hold share after minute 60, wrong held integers, settled 3D and up error (hours 4 to 6) | first hold within plus or minus 5 minutes of the control; hold share within 2 points; wrong held integers 0; the settled up error grows by 10 to 30 % (a looser troposphere shares more of the vertical), the settled 3D by under 5 mm |
| d | the attribution of 4.11 on the arm's rows (`une_attr.py`): held remainder E2 and its lag-20 correlation | the joint up and ZWD share of the held E0 falls (smaller ZWD error), the held E2 falls from 6 to 9 mm to 5 to 8 mm and its lag-20 correlation from 0.28 to 0.53 to 0.2 to 0.4: a part of the slow tail is the troposphere, not all of it (the satellite-common part stays) |

On the network's products (SZZ): the same readings, read as the arm against its own control. The product's error
enters both alike, and no expectation is written beyond the direction of a to d.

**Decision.** If a moves to within 1.0 to 1.6 and c holds (wrong integers 0, the up error worse by under 30 %), the
bed is positive and the managing session orders the field row (85 starts with `troposphere_q` at the network's 5e-8,
with a same-engine key-off control). If a moves and b does not, the troposphere is not a cause of card UFC's float
over-confidence on the bed, and the field row is for the troposphere state's honesty alone.

### 4.13 Results of the troposphere arm (2026-12-04): the troposphere state becomes honest; the float's over-confidence does not move

Five runs on engine une2, every exit code 0. Reader `D:/GnssProcessorSupport/gates/user_noise/une_q.py` (output
`q.txt`; `une_attr.load` now takes the run's tag). Truth wire: control `unetm_<rx>`, arm `unetq_<rx>`.

| Reading | SZZ control / arm | S05 control / arm | S10 control / arm | Expected (4.12) |
|---|---|---|---|---|
| a. ZWD rms z | 3.97 / 1.24 | 4.34 / 1.28 | 2.76 / 1.16 | 1.0 to 1.6: **met** |
| a. ZWD abs(z) > 2 | 0.550 / 0.092 | 0.603 / 0.100 | 0.493 / 0.068 | 5 to 15 %: **met** |
| a. ZWD stated sigma (rms, mm) | 2.6 / 6.9 | 2.4 / 7.5 | 2.6 / 6.5 | 6 to 9: met |
| a. ZWD rms error (mm) | 9.6 / 8.6 | 10.0 / 9.5 | 7.0 / 7.8 | 5 to 8: **not met** (barely moves; S10 up) |
| a. up rms z | 1.06 / 0.92 | 1.07 / 0.90 | 0.97 / 0.72 | 0.9 to 1.2: met but S10 (0.72) |
| b. float ratio, 3D (minutes 10 to 50) | 2.04 / 2.01 | 0.71 / 0.70 | 1.97 / 1.94 | SZZ, S10 1.7 to 1.9: **not met** (no move) |
| c. first hold (min) | 70.0 / 71.0 | 63.0 / 63.5 | 75.5 / 82.0 | within 5: met but S10 (+6.5) |
| c. hold share after minute 60 (%) | 96.7 / 96.3 | 99.0 / 98.8 | 94.8 / 92.7 | within 2 points: met but S10 (-2.1) |
| c. held integers against the control | differ 0 | differ 0 | differ 0 | 0: met |
| c. wrong-hold episodes | none / none | none / none | none / none | |
| c. hours 4 to 6, 3D rms / median (cm) | 2.65 / 3.02, 2.17 / 2.02 | 3.78 / 3.49, 3.09 / 2.52 | 2.48 / 2.41, 2.04 / 2.02 | 3D within 5 mm: met |
| c. hours 4 to 6, up rms / median abs (cm) | 2.49 / 2.88, 1.97 / 1.87 | 3.59 / 3.29, 2.93 / 2.17 | 2.02 / 2.01, 1.40 / 1.35 | up worse by 10 to 30 %: **not met**; rms +16, -8 and 0 %, median abs better on all three |
| d. held E0 / E2 (mm) | 8.22 / 7.75, 5.95 / 5.66 | 8.84 / 7.88, 8.74 / 7.59 | 9.76 / 8.88, 6.75 / 6.61 | E2 5 to 8: met, small |
| d. share removed by T_pos + T_trop | +0.47 / +0.47 | +0.02 / +0.07 | +0.52 / +0.45 | falls: not met |
| d. E2 lag-20 correlation | +0.36 / +0.32 | +0.53 / +0.45 | +0.28 / +0.24 | 0.2 to 0.4: met but S05 (0.45) |

**On the network's own products** (`unetpm_szz` against `unetpq_szz`, `_rap_sb1203_m1203r3_s_6/products.txt`):
- **a.** ZWD rms z 3.63 / 1.40, abs(z) > 2 0.368 / 0.163, up rms z 0.98 / 0.94. The ZWD error is 25 mm rms in both
  runs (mean +12, sd 22 mm, against +4 and 9 mm on the truth wire). The product's error reaches the user's ZWD whatever
  its process noise; the stated sigma is reinflated at times (median 2.7 / 8.0 mm, 90th percentile 21 / 22 mm, maximum
  95 mm).
- **b.** Float ratio 0.72 / 0.72.
- **c.**
  - first hold 168.0 / 171.5 min;
  - hold share after minute 60 64.0 / 62.8 %;
  - held integers against the control differ 0, no episode;
  - hours 4 to 6, up rms 3.22 / 3.78 cm (+17 %), median abs 2.69 / 2.38.
- **d.** Held E2 6.85 / 6.42 mm, lag-20 correlation +0.41 / +0.36.

**What it settles:**
1. **The troposphere state's honesty is the process noise.** At the fixture's 5.6e-8 the stated ZWD sigma triples and
   the rms z comes to 1.2 to 1.3 on the truth wire (1.4 on the network's products), with the held integers unchanged
   and no wrong-hold episode. The ZWD error itself barely moves: the state was wrong by 7 to 10 mm and said 2.5 mm; now
   it is wrong by 8 to 10 mm and says 7 mm.
2. **The troposphere is not a cause of card UFC's float over-confidence on the bed.** The float ratio is 2.01, 0.70 and
   1.94 against 2.04, 0.71 and 1.97. The phase colour (card UFC 3.4) stays the cause found there.
3. **The precision cost is small and mixed.** The settled up rms is +16 % at SZZ, -8 % at S05 and 0 at S10; the median
   absolute up error is better at all three. S10's first hold comes 6.5 minutes later and its hold share is 2.1 points
   lower. Those are the readings outside their bars.
4. **The held remainder shrinks a little** (E2 by 0.1 to 1.2 mm, lag-20 by 0.04 to 0.08). Most of the slow tail and the
   satellite-common part are not the troposphere's process noise.

**Decision of 4.12:** a moves and c holds (integers 0, the up error worse by under 30 %); b does not move. By the rule
written there, the bed is positive for the troposphere state's honesty alone: the field row (85 starts at the
network's 5e-8) would be for that, not for the float's over-confidence. Ordering it is the managing session's.

### 4.14 Correction to 4.13 (2026-12-04, the managing session's reading)

The 25 mm rms ZWD error of `unetpm_szz` is not the product's: it is hour 2 of the user on the network's products
(52.2 mm rms at a stated 42.9 mm). From hour 4 the run equals the truth-wire run, and the network's own station ZWD
on the simulator is sound (mean -0.1 mm, rms 5.6 mm). 4.13's "the product's error reaches the user's ZWD" is wrong.
By hour (`gates/manager_tools/zwd_truth_check.py`), the stiff rate leaves hour-long excursions of 10 to 15 mm at a
stated 2.4 mm; the fixture's truth walks about 14 mm an hour and the state lags it. At the truth's rate the largest
excursions shrink and the stated sigma covers the rest: the same finding as 4.13, seen by hour.
