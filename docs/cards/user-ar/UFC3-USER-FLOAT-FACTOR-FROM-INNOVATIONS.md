# UFC3: the float's covariance factor from the normalized innovations, and the network's stated quality per satellite as a ranking variable (continuation of card UFC2)

**STATUS**

- **id:** UFC3
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [UFC2](UFC2-USER-FLOAT-STATE-CLASSES-BED.md) at the 60 KB bar. Pre-registered
  2026-12-04 at the managing session's order. (A) From disk, now: the wire's per-satellite quality (`U` records,
  `network.emit_ura`) and the count of network stations observing each satellite, over the satellites a start uses
  in its first hour, as ranking variables against the float's error over its stated sd at the first fix and against
  the site classes (85 + 85 field starts; the bed's truth wire carries no `U` record). (B) On the search-off rows
  `agu3_r5f`, `agu3_r5fj` (85 starts each) and the bed's `hrtbf_<rx>` (61), run with `estimation.log_innovation_test`
  true: the covariance factor of card UFC2's last two sections (F² = s²·Λ per class) from the normalized innovations
  at every epoch, its jackknife uncertainty, its ranking against the float's error over sd, and its null (the scaled
  error over sd at 1). (C) What the factor does to card HRT's release statistic: its level, the two right holds that
  crossed (146_utqi, 147_quin) and 146_wuh2's crossing time.
- **dates:** 2026-12-04 (pre-registration of A, B and C).
- **knobs / posture:** none new, nothing armed. Rows (B) run by the gps-reference worker on merge round 5's engine
  with the integer search off (`network.closed_loop.ar_mode` 0) and `estimation.log_innovation_test` true (log only).
- **code:** none. Readers in `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\`.
- **run dirs:** field users `D:\GnssProcessorSupport\runs_gps\_rap_agu3_r4c_<doy>_<site>`, `_rap_spp1_*`; network
  products `_rap_sfc_n<doy>_6`; rows (B) `_rap_agu3_r5f_*`, `_rap_agu3_r5fj_*`, `_rap_hrtbf_<rx>`.
- **source:** the managing session's order of 2026-12-04 (acceptance-side scale closed at card UFC2 60f43a4; the
  innovations ordered on the search-off rows; the wire's quality as a ranking variable while they run); card HRT
  (branch `docs/hold-release-test-2026-12-04`).

**Outcome.** Open, pre-registered; nothing read yet. Part A asks whether the network's stated quality of the
satellites a start uses, or the count of stations seeing them, ranks the starts where the residuals' persistence did
not: a physical candidate for a time-correlated term per satellite. Part B reads the covariance factor from the
quantity it is defined on, the normalized innovations, at every epoch of float-only rows, and tests whether the scaled
float's error over sd sits at 1. Part C carries the factor into the hold-release test's null at its stated level.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## A. The network's stated quality per satellite as a ranking variable (pre-registered 2026-12-04, from disk)

**What the wire states.** `U,<sat>,<clock_ura_m>` follows each epoch record `E` of the network product when
`network.emit_ura` is armed (it is, in the reference files): URA = EWMA(σ̂₀) × the satellite's formal clock σ
(`NetworkProductEmitter.hpp`). The consumer reads it only with `network.consume_ura` (KEEP_OFF). The station count
is read from the network run's `network_station_residuals.csv` (one row per station and satellite in the solve, every
30 s): the number of distinct stations per (epoch, satellite).

**Starts.** The 85 of `agu3_r4c` and the 85 of `spp1` (the same float before any hold; their first fixes, t_f and q_f
are card UFC2's, `accept_starts.csv`). Each day's wire is `_rap_sfc_n<doy>_6/products.txt`. The bed is not tested:
its truth wire (`products_truth_s6.txt`) carries no `U` record and has no network run.

**Per start** (the satellites it uses: `closed_loop_sat_trace.csv` rows with `sd_pivot` set and elevation 20 degrees
and up, minutes 0 to 60 of the start, one entry per epoch and satellite):
- U_mean: the mean of the wire's URA over the entries (the wire's value at that epoch);
- U_worst: the mean over epochs of the largest URA among the satellites used;
- N_mean: the mean of the station count over the entries;
- N_min: the mean over epochs of the smallest station count among the satellites used.

**The rule** (four variables, each test at 0.05 / 4 = 0.0125; the sign: a larger URA or fewer stations goes with a
larger q). A variable ranks when both hold on r4c and on spp1:
1. Spearman of the signed variable with q_f > 0, one-sided permutation p under 0.0125 (starts with a first fix);
2. the starts of the 8 slow sites (WUH2, CIBG, UTQI, CHTI, WTZZ, QUIN, BADG, KOKB) carry the larger signed variable
   than those of the 9 quick ones, one-sided Mann-Whitney permutation p under 0.0125 (all 85 starts).

Also given, descriptive: the ranks of the order's five sites (WUH2, UTQI, KOKB, POHN, DAV1) by each variable; the
Spearman over the 17 sites of the site median of each variable against card UFC2's 17-site q (minutes 40 to 70,
unheld, five days pooled).

**Decision.** A variable that ranks is the first candidate with a physical reason, and the proposal is a
time-correlated error term per satellite on the consumer's corrections (not a white inflation), specified in a later
section. None ranks: one line closes it.

## B. The covariance factor from the normalized innovations, every epoch (pre-registered 2026-12-04, before the rows exist)

**Rows.** `agu3_r5f` (85 starts), `agu3_r5fj` (85, with the jump test) and the bed's `hrtbf_<rx>` (61), each with the
integer search off and `estimation.log_innovation_test` true. A start missing its INNOV lines is listed and left out.

**The INNOV line** (`KalmanFilter.cpp`, `logInnovationTest`): per update, `INNOV m=<m> T=<vᵀS⁻¹v> | rows: <id> <sig>
<v> <√S_ii> <w>; ... | sats: ...`. The epoch is the log prefix's tow. Code rows: signal starting with C. Phase rows:
signal starting with L. Other rows are counted and not used. Several updates in one epoch: the rows of the first
update that carries code or phase rows are used. The rotated files (`kalman_filter.<n>.log`) are read oldest first.

**The factor** (card UFC2's definition, here on the quantity it is defined on), per class c (code) and p (phase), from
the start's rows up to the epoch of use:
- e = v / √S_ii (S = H P⁻ Hᵀ + R, the update's own matrix);
- s² = the mean of e² (no centring: S carries the pivot's shared part);
- Λ = 1 + 2 Σ_{k=1..20} ρ_k, with ρ_k pooled over the arcs of 30 s steps of one (row id, signal);
- F_class = √(s²·max(Λ, 1)), and F = max(F_c, F_p);
- se(ln F) by the delete-one-satellite jackknife over the rows' primary satellite;
- the grid: every 10th epoch (5 minutes) from epoch 41 (20 minutes); usable as in card UFC2 (4 or more satellites with
  a 41-epoch arc).

**The target** q(t) = `pos_err_3d_m / sig_3d_m` of `closed_loop_trace.csv` at the grid epoch (search off: every epoch
is float; field against the trace's reference coordinate, the bed against truth).

**Ranking** (three candidates F_c, F_p, F; each test at 0.05 / 3 = 0.0167). A candidate ranks when both hold:
1. field: the Spearman over the 17 sites of the site medians of F(t) and of q(t), from minute 40, over the five days,
   > 0 with a one-sided permutation p under 0.0167, on `agu3_r5f` and on `agu3_r5fj`;
2. bed: the same over the 61 receivers (per-receiver medians from minute 40).

Descriptive: the Spearman over starts per 10-minute bin (field 85, bed 61), and the order's five sites.

**The null.** The scaled float's error over its sd, q(t) / F(t), whose RMS is 1 for a calibrated float (`sig_3d_m` is
the root of the trace of the position covariance). For each candidate, the RMS of q / F pooled from minute 40 per site
class (slow, quick, bed), with a 95 % bootstrap interval over starts. The null holds for a class when its interval
contains 1. Per 10-minute bin, reported. Control: the RMS of q unscaled.

**The bed's ambiguity class** (truth): card UFC2 section 2's float ambiguity between satellites against the pivot
(`ufc2_read.py`, class amb_p: amb_m against λ (ΔN + Δk), amb_var > 1e-6), from minute 40. The RMS of z unscaled and of
z / F_c, z / F_p and z / F at the same epochs (the latest grid value at or before the epoch). The class whose factor
brings the RMS nearest 1 (smallest |ln RMS|) is named as the factor for the narrow-lane block of the search and of
card HRT's ambiguity form T.

**Identity check** (as card HRT's reading 1, not a rule): `agu3_r5f` against `agu3_r4c` and `spp1` before their first
hold (position and stated sd equal). The rows run on merge round 5's engine, the held rows on m1204r4: a difference is
reported, not explained away.

## C. The factor in card HRT's release statistic (pre-registered 2026-12-04)

**The statistic** is card HRT's position form at every held epoch, q_HRT(t) = Σ_{e,n,u} (x_held - x_tw)² / σ_tw²,
against its stated level 25.90 (chi-square with 3 degrees of freedom at α 1e-5) and the persistence of 10 epochs. The
pairs are those of `hrt_twin_r5.py` (held `agu3_r4c`, `spp0`, `spp1` against twin `agu3_r5f`; `agu3_r4j`, `agu3_r5j`,
`agu3_r5js` against `agu3_r5fj`; the bed's `sppb0`, `sppb1` against `hrtbf_<rx>`), the pairs whose held row is on disk.

**With the factor in the float's covariance.** σ_tw² becomes F_tw(t)² σ_tw², so q_HRT' = q_HRT / F_tw(t)². The
level stays 25.90 at α 1e-5 by the managing session's ruling. The null is chi-square 3 under right integers when the
scaled twin is calibrated (part B's null), and conservative as card HRT says (P_tw - P_held ≤ P_tw). F_tw is the
position's class: F_p of the twin. F is given beside it. Both take the latest grid value at or before the epoch.

**Read:**
- the right spans crossing (per epoch and with persistence), unscaled and scaled;
- 146_utqi and 147_quin in every pair that holds them;
- 146_wuh2's crossing time (minutes since its span began), unscaled and scaled, and whether it still crosses;
- the wrong-looking spans crossing (card HRT's definitions: right = 3D error under 10 cm at every held epoch,
  wrong-looking = 10 cm or more for 10 consecutive epochs).

**Not on disk:** the ambiguity form T (the twin's narrow-lane covariance needs the build, card HRT order 1).

## 2026-12-04: A, results (no variable ranks; closed)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\ura_read.py` (`ura.txt`, `ura_starts.csv`). 64,341
(epoch, satellite) entries over the 85 starts' first hours; the wire's URA missing at 1,491 (2.3 %: no `U` record for
that satellite at that epoch), the station count at none.

| variable (signed so that larger = worse) | Spearman with q_f, r4c / spp1 (one-sided p) | slow against quick, starts | 17 sites against card UFC2's q |
|---|---|---|---|
| U_mean | -0.38 / -0.35 (0.9997 / 0.9996) | 0.013 / 0.014 m (p 1.00) | -0.64 |
| U_worst | -0.45 / -0.37 (1.00 / 0.9996) | 0.015 / 0.016 m (p 1.00) | -0.62 |
| N_mean (fewer stations = worse) | -0.15 / -0.17 (0.91 / 0.94) | 13.4 / 11.0 stations (p 0.95) | -0.31 |
| N_min | +0.03 / +0.01 (0.41 / 0.48) | 6.2 / 5.9 stations (p 0.32) | -0.19 |

- **No variable ranks; part A is closed.** The wire's stated quality has almost no spread over the starts once the
  network has converged (per-start mean URA 0.013 to 0.015 m, 5 to 95 %). What spread it has runs the wrong way: the
  slow sites' satellites carry a slightly smaller URA.
- **The slow sites are not the receivers whose satellites the network sees from the fewest stations.** Their
  satellites are seen from more stations (13.4 against 11.0 on average), and the order's five sites rank 12, 15, 3, 7
  and 4 of 17 by fewest stations (WUH2, UTQI, KOKB, POHN, DAV1). WTZZ, a slow site, has the most (21.9). KOKB and CHTI
  have few (8.5, 7.2), and so do the quick ARHT and DAV1 (8.0, 9.2).
- **The bed** has no URA on its truth wire, so this cannot explain why nothing ranks there.

## 2026-12-04: B, amendment before the reading (the row normalization)

Seen while testing the reader on the first finished run (`_rap_agu3_r5f_143_arht`), before any ranking or null was
computed. The INNOV line's √S_ii is dominated by a component common to the four rows of a satellite pair. At 04:39
it is 38 to 82 m on the code and the phase rows alike (the G01-G14 rows: 66.68, 66.69, 66.66, 66.67 m). The diagonal
normalization v / √S_ii therefore measures that common state, not the row: on this run it gives s_c 0.005 and s_p
0.001. The same line carries each row's w-test, w_i = (S⁻¹v)_i / √((S⁻¹)_ii), which normalizes the row with the full S.
It is N(0, 1) per row under a correct S, of unit size on this run (+0.17, -0.59, +0.86 for G01-G14).

**Amendment:** e is replaced by w throughout part B (s², ρ_k, Λ, the jackknife, F). The INNOV's overall
T = vᵀ S⁻¹ v over its m rows, ΣT / Σm cumulative over the start (chi-square per degree of freedom: 1 under a correct
S), is reported beside F as a check. The w values are written to two decimals; quantization is negligible against a
unit scale. Exact-zero innovations (an arc's first phase row, whose ambiguity starts from it) are dropped, as in card
UFC2. Everything else stands as pre-registered.

## 2026-12-04: B2, a second candidate: the martingale test of the float ambiguities (pre-registered before any reading of the search-off rows)

The managing session's addition, written before parts B and B2 are read. Its premise, from the gps-reference worker's
reading (card HRT section 8 at 3ffe218, checked here and not taken on trust): the innovations are under-dispersed (T / m
0.16 on the field, 0.54 on the bed; phase w² 0.47 and 0.38), while the float's error over its sd is over-dispersed.
That is what a time-correlated error looks like when the float's states absorb it: the one-step prediction sees little
of it, and the state carries it.

**The statistic.** A float ambiguity is a constant in the model (`filter.process_noise.ambiguity_q` 1e-12, negligible
over these lags). Under a correct model its estimate is a martingale: over any interval the change has variance equal
to the decrease of its stated variance, Var[a(t+τ) - a(t)] = q(t) - q(t+τ), and no truth is needed. A time-correlated
error makes the estimate wander more than its variance falls. With Δa and Δq the increments, pooled over the start's
satellites and both phase signals from the start to t:

    k²(t; τ) = Σ Δa² / Σ Δq,    k = √k²

k is the factor on the ambiguity class of the float's covariance (card UFC2's D P D).

**From the trace** (`closed_loop_sat_trace.csv` of the search-off rows; all columns present):
- the series per (satellite, phase signal L1C or L2W): `amb_m` and `amb_var`, the float ambiguity against the epoch's
  pivot (`sd_pivot`) and its stated variance;
- rows with `amb_var` above 1e-6 m² (the pivot's own rows are 0) and elevation 20 degrees and up.

**Segments** (an increment across a reset is not an increment of one constant). A segment is broken at:
- a gap over 30 s;
- a change of `sd_pivot`;
- any rise of `amb_var` from one epoch to the next (a slip reset, a re-seed or a re-inflation raises it; `ev_pb` is
  "none" on every row of these runs, so the variance is the trace's own flag).

**Increments.** At lag τ inside a segment (overlapping), Δa = a(t+τ) - a(t) and Δq = q(t) - q(t+τ). An increment is kept
when Δq is at least 1e-5 m², ten steps of the trace's 1e-6 m² print. An increment counts toward k²(t) when it ends at
or before t.
- τ = 10 epochs (5 minutes) is the candidate. τ = 2 and 40 epochs are reported beside it: k² growing with τ is the
  signature of a time-correlated error.

**Its uncertainty:** the delete-one-satellite jackknife of ln k.

**Usable** on part B's grid (every 10th epoch from epoch 41), when increments from 4 or more satellites have entered.

**The questions are part B's,** with k as a fourth candidate. For the family of four, its level is 0.05 / 4 = 0.0125;
part B's three keep their pre-registered 0.0167, and whether 0.0125 changes their verdict is stated.
1. **Ranking:** the 17 site medians from minute 40 on `agu3_r5f` and `agu3_r5fj`, and the 61 bed receivers, as part B.
   A candidate that fails the bed is closed.
2. **Null:** the RMS of q / k per class (slow, quick, bed) from minute 40, as part B. On the bed, the direct check: the
   ambiguity class's error over its sd (part B's amb_p against `truth_ambiguities.csv`) scaled by k, whose RMS should
   be 1.
3. **Part C:** q_HRT / k_tw(t)², with k from the twin and the same level 25.90 (α 1e-5). The position form is scaled by
   the ambiguity class's factor as a stand-in. The ambiguity form T, which k scales directly, needs the twin build.

**Descriptive** (optional, by the managing session): the same reading for the ZWD (`rt_engine.log` zwd and zwd_sd, a
random walk with `troposphere_q` 1e-9 m²/s, so Var[Δ] = q(t) - q(t+τ) + Q τ), k²_zwd at τ = 10. Not the position: its
process noise (`position_q` 100) makes it no constant.
