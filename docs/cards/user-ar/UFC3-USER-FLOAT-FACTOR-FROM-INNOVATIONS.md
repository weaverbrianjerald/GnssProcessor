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
  crossed (146_utqi, 147_quin) and 146_wuh2's crossing time. (B2) The martingale test of the float ambiguities,
  k² = Σ Δa² / Σ Δq, as a fourth candidate. All read 2026-12-04: no candidate ranks the bed; k closed.
  (D) A screen of the user's stochastic model (code sd, phase sd, slant ionosphere and troposphere process noise,
  two doses each but one for the troposphere) against card HRT2's detached-hold test T on right holds. (E) The
  ionosphere's activity per start (ROTI from the user's own geometry-free phase) as a ranking variable, and the
  measured slant increments against the stated process noise. D and E pre-registered 2026-12-04. (F) The
  cross-receiver split of the phase rows' persistence against a shuffled-satellite null. E and F read 2026-12-04:
  ROTI does not rank and the stated ionosphere noise exceeds the measured increments everywhere; the persistence is
  local (no shared part, gap within ±0.006). D's results, the row `dhs_c2a` and the code questions: card
  [UFC3B](UFC3B-USER-FLOAT-SCREEN-AND-CODE-OFFSET.md), this file being at the 60 KB bar.
- **dates:** 2026-12-04 (pre-registration of A, B and C; A read; B amended and B2 pre-registered; B, B2 and C read; D and E pre-registered; D addendum and F pre-registered; E and F read; continued in UFC3B).
- **knobs / posture:** none new, nothing armed. Rows (B) run by the gps-reference worker on merge round 5's engine
  with the integer search off (`network.closed_loop.ar_mode` 0) and `estimation.log_innovation_test` true (log only).
- **code:** none. Readers in `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\`.
- **run dirs:** field users `D:\GnssProcessorSupport\runs_gps\_rap_agu3_r4c_<doy>_<site>`, `_rap_spp1_*`; network
  products `_rap_sfc_n<doy>_6`; rows (B) `_rap_agu3_r5f_*`, `_rap_agu3_r5fj_*`, `_rap_hrtbf_<rx>`.
- **source:** the managing session's order of 2026-12-04 (acceptance-side scale closed at card UFC2 60f43a4; the
  innovations ordered on the search-off rows; the wire's quality as a ranking variable while they run); card HRT
  (branch `docs/hold-release-test-2026-12-04`).

**Outcome.** Read 2026-12-04; open for the managing session's ruling. The wire's quality per satellite does not rank
(A, closed). From the w-tests of 231 search-off rows the factor F = √(s²Λ) is 1.9 to 2.1: the rows are small (s_p
0.6) but persistent (Λ_p 9 to 13). F ranks the 17 field sites with Spearman +0.88 to +0.95 and fails the bed (+0.24,
p 0.027); scaled, the float is under-confident by 15 to 30 % in every class. The martingale test k is 0.54 on the field
and 0.98 on the bed, where truth says 1.39: it fails the bed and is closed. In card HRT's position form F removes all
four right releases and ten of twelve wrong-span crossings, and delays 146_wuh2 from 9.5 to 29.5 minutes. The
ionosphere's activity does not rank (E) and the phase rows' persistence is each receiver's own (F); D continues in
card UFC3B.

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

## 2026-12-04: B, B2 and C, results (no candidate ranks the bed; k closed; F removes the right releases and delays the wrong ones)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\innov_read.py` (`grid` then `read`: `grid.csv`,
`innov.txt`, `hrt_scaled_spans.csv`, `hrt_scaled_spans_variant.csv`). Every one of the 231 rows has its INNOV lines
and a grid (85 + 85 + 61; none missing). 9,588 grid points, 9,336 usable for F and all 9,588 for k; no grid point
holds an integer (search off, as ordered). The INNOV lines carry a median of 59 rows of other kinds per run (not
used).

**Identity check** (not a rule): `agu3_r5f` against `agu3_r4c` before the first hold, position error and stated 3D sd to
0.1 mm. At the median start 99 % of the pre-hold epochs are equal (median |Δ error| 0.0000 m, sd ratio 1.000); the
rows part in the last epoch or two before the first hold (median minute 53), where the held run's resolver acts
before it holds (card HRT section 8 found the same at 14 of 85). Strictly equal through the whole pre-hold stretch:
1 of 85 against `agu3_r4c`, 2 of 85 against `spp1`. The engine change from m1204r4 to round 5 moves nothing before
that point.

### B and B2: the components and the factors (medians from minute 40)

| row | s_c | Λ_c | s_p | Λ_p | F_c | F_p | F | se(ln F) | ΣT / Σm | k (τ 2 / 10 / 40) | se(ln k) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| r5f | 0.47 | 5.4 | 0.64 | 9.4 | 1.05 | 1.93 | 2.12 | 0.127 | 0.17 | 0.43 / 0.54 / 0.62 | 0.135 |
| r5fj | 0.47 | 5.3 | 0.63 | 9.4 | 1.04 | 1.88 | 2.09 | 0.126 | 0.17 | 0.45 / 0.55 / 0.67 | 0.134 |
| bed | 1.00 | 1.12 | 0.59 | 12.7 | 1.06 | 2.11 | 2.11 | 0.074 | 0.56 | 0.94 / 0.98 / 0.99 | 0.138 |

- **The w-test rows are under-dispersed and strongly persistent.** The phase scale s_p is 0.59 to 0.64 (s_p² 0.35 to
  0.41), and its integrated autocorrelation Λ_p is 9 to 13, so F_p = √(s_p² Λ_p) is 1.9 to 2.1. The code rows on the
  bed are white and at scale (s_c 1.00, Λ_c 1.12); on the field they are small and persistent (0.47, 5.3).
- **k is usable from the first grid point** (minute 20) on every run, with se(ln k) 0.13 to 0.14 throughout; se(ln F)
  is 0.07 to 0.13.
- **k sits below 1 on the field and at 1 on the bed.** It grows slowly with τ on the field (0.43, 0.54, 0.62), the sign
  of a correlated error, but stays under 1: the float ambiguities wander less than their stated variance falls. The
  segmentation (per run, median): 48 to 51 segments on the field and 76 on the bed; breaks at a gap 2 and 6, at a
  pivot change 18 and 36, at a variance rise 2 to 4 and 0; no duplicate rows.
- **The ZWD's k² (descriptive, τ 10)** is 0.15, 0.17 and 0.14 (r5f, r5fj, bed): the ZWD moves far less than its
  falling variance and its random walk (`troposphere_q` 1e-9 m²/s) allow.

### Ranking (rule: site medians from minute 40, one-sided permutation p)

| candidate | r5f (17 sites) | r5fj (17) | bed (61) | at 0.0167 | at 0.0125 |
|---|---|---|---|---|---|
| F_c | +0.66 (0.0018) | +0.68 (0.0018) | -0.07 (0.72) | does not rank | does not rank |
| F_p | +0.92 (0.0000) | +0.95 (0.0000) | +0.24 (0.029) | does not rank | does not rank |
| F | +0.88 (0.0000) | +0.92 (0.0000) | +0.24 (0.027) | does not rank | does not rank |
| k (τ 10) | +0.77 (0.0003) | +0.68 (0.0019) | +0.13 (0.16) | does not rank | does not rank |
| k, τ 2 (descriptive) | +0.88 | +0.88 | +0.11 (0.20) | | |
| k, τ 40 (descriptive) | +0.78 | +0.66 | +0.16 (0.11) | | |

- **No candidate ranks; every one fails on the bed.** The level of the family of four (0.0125) changes no verdict of
  part B's three: each passes the field at either level and fails the bed at either level.
- **On the field the innovations rank the sites as the truth does.** F_p puts WUH2 1st, UTQI 2nd and POHN 4th (q ranks
  POHN 1st, WUH2 2nd, UTQI 3rd or 4th); DAV1 is 11th to 14th by both. Per 10-minute bin over the 85 starts, F's
  Spearman with q is +0.29 at minutes 20 to 30, +0.6 at 50 to 90 and +0.4 to +0.5 after; k's is +0.25 to +0.48.
- **On the bed neither does.** F's per-bin Spearman is +0.27 at best (30 to 40 minutes) and between -0.11 and +0.22 after 70 minutes;
  k's is under +0.3 in every bin.

### The null: RMS of q / factor from minute 40, 95 % bootstrap over starts

| class | unscaled | F_c | F_p | F | k |
|---|---|---|---|---|---|
| slow (80 starts) | 2.04 [1.87, 2.21] | 1.72 [1.53, 1.91] | 0.85 [0.80, 0.91] | 0.83 [0.78, 0.88] | 5.02 [3.39, 6.89] |
| quick (90) | 1.88 [1.53, 2.24] | 1.60 [1.36, 1.88] | 0.89 [0.84, 0.94] | 0.85 [0.80, 0.90] | 45.9 [2.81, 79.0] |
| bed (61) | 1.37 [1.30, 1.43] | 1.29 [1.22, 1.35] | 0.71 [0.67, 0.75] | 0.71 [0.67, 0.75] | 1.55 [1.40, 1.71] |

- **No interval contains 1.** F_p and F over-correct by 15 to 30 %: the scaled float is now under-confident in every
  class. F_c under-corrects. k makes it worse than unscaled everywhere.
- **By bin, F starts calibrated and over-corrects as the start ages.** q / F is 1.56, 1.00 and 1.06 (slow, quick, bed)
  at minutes 20 to 30, about 1 near minutes 70 to 80 on the slow sites, and 0.62 to 0.76 at minutes 170 to 180. F
  accumulates over the start (Λ is cumulative) while q falls. The unscaled control is 1.4 to 2.5 in every bin.
- **k's quick-class value is driven by eight field runs where k collapses** below 0.2 (145_bake, 145_arht, 143_wuh2,
  144_utqi and four ARHT starts; minimum 0.009). The trace writes `amb_var` 1e6 m² on the row after a re-seed and
  about 1 m² on the next. The variance rise opens a new segment at the 1e6 row, so the first increment carries a
  Δq of about 1e6 m² against a Δa of metres and dominates the sum. Without those runs, q / k is 3.55 (slow), 2.56
  (quick) and 1.55 (bed): still worse than unscaled. The bed has no 1e6 row (largest `amb_var` 16 m²), so the bed's
  verdict does not depend on this.

**The bed's ambiguity class** (amb_p against truth, from minute 40): RMS unscaled 1.39 [1.31, 1.46]; with F_c 1.29
[1.23, 1.37], F_p 0.78 [0.73, 0.83], F 0.77 [0.72, 0.83], k 1.55 [1.41, 1.70]. By the rule (smallest |ln RMS|) F_p is
named, at 0.254 against F_c's 0.258: a tie in practice, on opposite sides of 1. The martingale test says the bed's float
ambiguities are calibrated (k 0.98) while truth says they are over-confident by 1.39. k computed only from increments
starting at minute 40 (descriptive) brings the RMS to 1.18.

**Reading of B2.** The martingale test sees only the part of the error that moves within an arc. An error that holds
still over an arc (a per-satellite bias of the corrections or slow multipath, constant over tens of minutes) sits in
the float ambiguity from its first epochs and never appears as an increment: the estimate is a martingale about the
wrong value. That is the error the truth sees and k does not. On the field the early, steep part of each arc
(Δq of metres squared against a code-seeded value already near the converged one) pulls k below 1. **k fails the bed
on both questions and is closed as the others were.**

### C. The factor in card HRT's position form (level 25.90, persistence 10 epochs)

Crossings, per epoch / persistent, summed over the six field pairs and the two bed pairs:

| scaling | right spans (field 471, bed 84) | wrong spans (field 31, bed 6) | unclear (field 78, bed 54) |
|---|---|---|---|
| unscaled | 4 / 4 | 12 / 9 | 13 / 9 |
| / F_p² (rule) | 0 / 0 | 2 / 2 | 0 / 0 |
| / F² | 0 / 0 | 2 / 2 | 0 / 0 |
| / k² | 181 / 140 | 12 / 6 | 26 / 20 |

- **F_p removes every right release.** The four right spans that crossed unscaled (spp1 146_utqi at 12.5 minutes,
  spp1 147_quin at 34.5, 144_scrz in spp1 and r5js at 30.5 and 31.5) stay under the level; their scaled maxima are
  7.8, 3.9, 7.2 and 6.9. 147_quin in its other pairs did not cross before and does not now.
- **It also removes most wrong releases.** Of the 12 wrong-span crossings, only 146_wuh2 in spp1 and r5js still
  crosses: at 29.5 minutes since the span began (persistent 34.0), against 9.5 (14.0) unscaled; its scaled maximum is
  72.6 and 77.6. 145_wuh2 (three pairs), 146_pohn (four pairs) and 144_wuh2 (three pairs, per epoch only) no longer
  cross: their scaled maxima are 5.8 to 6.0, 0.7 to 1.1 and 2.0. In distinct starts: unscaled, the form caught four wrong starts (144_wuh2, 145_wuh2, 146_pohn, 146_wuh2) and released three right ones (146_utqi, 147_quin, 144_scrz); scaled by F_p it catches one and releases none. The bed's six wrong spans crossed neither before nor after.
- **k releases right holds wholesale.** With k under 1 the statistic grows: 21 to 27 persistent right releases in each
  field pair and 1 on each bed pair. 147_quin crosses at 13.0 minutes (spp1, r5js) and 19.5 (r4j, r5j); 146_wuh2 at
  8.5 to 9.0.
- **The descriptive variant** (epochs failing their own χ²(m) at 1e-3 dropped from F; median 0 per run, at most 180)
  changes no verdict: the bed's Spearman stays +0.24 (p 0.030), the quick class's null interval now contains 1 (F_p
  0.99 [0.88, 1.14], F 0.95 [0.83, 1.11]) while slow (0.88 to 0.90) and bed (0.71) still exclude it, and part C's
  crossings are the same, with 146_wuh2 at 29.5 minutes.

**What part C says.** A factor on the twin's covariance acts on right and wrong holds alike: the wrong holds that
crossed sit at the sites where the float is most optimistic, and F is largest exactly there (WUH2 and POHN rank 1st and
4th by F_p). Scaled by F at the stated level, the form drops the four right-span crossings and ten of the twelve wrong-span
crossings; the two it keeps (146_wuh2, in two pairs) come 20 minutes later. That is the managing session's ruling (the level stays at α, the correction
goes into the covariance) read on these spans: the correction over-shoots by 15 to 30 % by the null above, which is
enough to hide 145_wuh2 and 146_pohn.

### Check of card HRT section 8, reading 9 (not taken on trust)

Recomputed from this reader's parse (per run from minute 30; the first update with code or phase rows, exact zeros
dropped), against the worker's numbers:

| quantity | field r5f, here (worker) | bed, here (worker) |
|---|---|---|
| median T / m | 0.162 (0.16) | 0.542 (0.54) |
| phase w² (mean over epochs) | 0.45 (0.47) | 0.38 (0.38) |
| z2 (median of the runs' mean) | 2.70 | 1.69 |
| rank correlation over runs, z2 with phase w² | +0.67 (0.63) | +0.28 (0.28) |
| rank correlation, z2 with T / m | +0.71 (0.71) | +0.19 (0.19) |
| z2 / w², p10 / p50 / p90 | 1.2 / 5.1 / 10.4 (1.0 / 4.9 / 10.5) | 2.7 / 4.5 / 6.6 (2.7 / 4.6 / 6.6) |

The numbers hold; the small field differences come from the parse (the worker's script keeps exact-zero rows and the
first INNOV line of an epoch whatever it carries). On `agu3_r5fj` they are the same within 0.02. **The inference
drawn from them does not hold for the defined factor.** The worker read the scale alone (w² under 1) and concluded
that a factor built on the innovations would shrink the float's covariance. The factor of card UFC2 is s²·Λ, and the
phase rows' persistence (Λ_p 9 to 13) outweighs their small scale: F_p is 1.9 to 2.1, and it inflates. What the
innovations get wrong is not the direction but the bed: they rank the field and not the truth bed.

## 2026-12-04: D, a screen of the user's stochastic model against the detached hold's test (pre-registered before any run of it)

The managing session's order of 2026-12-04 07:15, after card HRT2 (branch `user/detached-hold-2026-12-04`). With the
detached hold the float is never touched by a hold, and on a right hold the held integers are the truth of the float
ambiguities, so the hold test T = (a - N)ᵀ Q⁻¹ (a - N) at every held epoch is a truth-free check of the float's
covariance on the field. Card HRT2's reading (c) on the control: right holds above the 1e-5 level in 42 % of the
field's test rows and 0.54 % of the bed's; T over its null's median 3.2 (field) and 1.2 (bed); the variance factor
that would restore the level 10.2 and 1.5. The screen asks which part of the user's model, loosened, moves T toward
its null with a monotone dose, and at what cost on the fix. The doses are diagnostic: no row is a candidate for arming.

**Engine and control.** `D:\GnssProcessorSupport\gates\exe\x64-Release-dhold\gnss_processor_dhold1204.exe`
(sha256[:16] c906b4a56fb7d595), no build. Control: the rows `_rap_dhm_<doy>_<site>` on disk (85 field starts:
`agu3_r5js` with `estimation.ambiguity_resolution.detached_hold` true and `hold_test` measure) and `_rap_dhmb_<rx>`
(61 bed receivers). Each row below is a copy of the control's arm with one key changed (`rapid_arm.py make --base`
the control's `arm.json`, from the build's worktree), tickets through the run gate at priority 06.

| row | key | control | dose |
|---|---|---|---|
| `dhs_c2` | `filter.measurement_noise.code_std_m` | 0.3 | 0.6 |
| `dhs_c3` | same | 0.3 | 0.9 |
| `dhs_p2` | `filter.measurement_noise.phase_std_m` | 0.002 | 0.004 |
| `dhs_p3` | same | 0.002 | 0.006 |
| `dhs_i10` | `filter.process_noise.ionosphere_q` | 0.001 | 0.01 |
| `dhs_i100` | same | 0.001 | 0.1 |
| `dhs_t` | `filter.process_noise.troposphere_q` | 1e-9 | 5e-8 (the fixture's and the network's value) |

The arms are consumer replays of the day's network product file: the network is not re-estimated, so each key acts
on the user only. The per-block code and phase sd derive from `measurement_noise` (the control's `gnss_config.log`:
"Sat-block noise: derived from measurement_noise ... × per-block scale factors"), so the two sd rows scale every
block. `estimation.enable_iono_rate` and `estimation.adaptive_iono_process_noise.enable` are off, so `ionosphere_q`
is the slant ionosphere's random walk (zenith density over sin² of the elevation).

**Readings per row** (the field's 85 starts; card HRT2's definitions and readers, `dh_read.py`, `c_factor.py`):
1. **T on right holds.** Right-held test rows as card HRT2 (c): field, the 3D error under 10 cm at every epoch of the
   held span; bed, every held sample within 0.5 cycle of truth. Per row R = T / m₀.₅(rows), the null's median by
   Wilson-Hilferty. Read: the median of R, the share of right-held rows with T above the level, and the variance
   factor at a share of 1e-3; pooled, by site class (slow and quick as card UFC2: slow = WUH2, CIBG, UTQI, CHTI, WTZZ,
   QUIN, BADG, KOKB), and at WUH2, POHN, UTQI and SCRZ (five days pooled). Each row holds where it holds, so its
   right-held set is its own; the count is given.
2. **The float's error over its stated sd.** The detached float is not traced beside the fixed output
   (`closed_loop_trace.csv` writes the output solution, held where held). Read instead: the RMS of
   `pos_err_3d_m / sig_3d_m` at the float epochs (n_held 0) from minute 20, per class.
3. **The cost on the fix**, run minus control per start with `dh_read.grades` (the manager's tools'
   definitions): the first lasting hold (10 held epochs), the held share after minute 60, the settled error, and the
   wrong-looking holds (held, 3D above 20 cm, more than 5 minutes).

**The verdict.** A lever moves the field when its stronger dose lowers the pooled median R by at least 25 % against
the control and the response is monotone (control, first dose, second dose in non-increasing order of the pooled
median R); the troposphere's single dose moves the field on the 25 % alone. Only a lever that moves the field runs on
the bed (`dhsb_<lever>_<rx>`, base `dhmb_<rx>`, both doses). The calibrating lever is the mover whose stronger dose
brings the field's pooled median R nearest 1 (smallest |ln R|) while the bed's median R at that dose stays at or above
0.8 (the bed sits at 1.2: a lever that takes it well under 1 over-inflates there). It names the mis-specified part; its
run-own estimator is the next proposal, not this step. Several movers are ranked by |ln R| on the field.

## 2026-12-04: E, the ionosphere's activity per start as a ranking variable (pre-registered before any reading)

The physical reason (the managing session): the slow and wrong sites are WUH2, POHN, SCRZ, KOKB (the equatorial
anomaly) and UTQI, DAV1 (polar).

**The index.** From the user's RINEX (`network.closed_loop.station.rinex_path` of the start's arm), GPS L1C and L2W
phase in metres, the geometry-free combination GF = λ₁φ₁ - λ₂φ₂ per satellite. An arc breaks at a gap over 30 s, a
loss-of-lock flag on either phase, or |ΔGF| over 1 m in one epoch (about 9.5 TECU in 30 s). ROT = ΔGF / (0.1051 m
per TECU) per minute; ROTI = the standard deviation of ROT over a window of 10 consecutive ROT values of one arc
(5 minutes; the standard rate-of-TEC index, the window's mean rate removed). Elevation 20 degrees and up (from the
start's `closed_loop_sat_trace.csv`). Per start: ROTI_mean, the mean over (satellite, window) in the start's first
60 minutes (the window part A used), and ROTI_p90, its 90th percentile. The start's first epoch is that of its
`agu3_r4c` run (card UFC2's starts).

**The rule** (part A's, at 0.05 / 2 = 0.025 for the two variables): a variable ranks when the Spearman with q_f is
positive with a one-sided permutation p under 0.025 on both `r4c` and `spp1` (85 starts each, those with a first fix),
and the slow class sits above the quick class (Mann-Whitney, one-sided p under 0.025). The managing session's six
(WUH2, POHN, SCRZ, KOKB, UTQI, DAV1) against the other eleven are reported beside it, as a description.

**Beside it, per site: the measured ionosphere increments against the user's stated process noise.** The slant L1
delay's increment over one epoch, ΔI₁ = ΔGF · f₂² / (f₁² - f₂²), within the arcs above, against the variance the
user's random walk gives it, q · 30 s / sin²(el) with q = `ionosphere_q` 0.001 m²/s. Per site (five days, first 60
minutes of each start): the ratio of the mean of ΔI₁² sin²(el) to q · 30 s, and its 99th percentile. A ratio above 1
says the stated process noise is short of the measured increments; part D's ionosphere rows test the same from the
other side. The user consumes the network's ionosphere (`network.closed_loop.consume_network_iono`), so this compares
the measured activity with the random walk alone, not with the constraint the user ends up with.

## 2026-12-04: D, addendum before any run of the screen is read (expected value, the bed's doses, an eighth row) and F, the persistence's origin (pre-registered)

**The expected value** (the managing session, after accepting parts B, B2 and C): F_p near 2 is the dose "phase sd
× 2". If the float's over-confidence is the phase rows' time correlation treated as white, T over its null on right
holds falls toward 1 at × 2 and overshoots at × 3, on the field and the bed alike. If the bed does not follow the field
under the phase rows, the bed's persistence has another origin.

**The bed is coloured by construction.** The fixture's receivers (`runs/simnet60_quiet_col_24h/_child_<rx>.json`)
carry white phase noise of 0.5 mm at zenith and a phase colour of 6 mm at zenith with a 300 s correlation time
(`phase_colour.sigma_zen_m` 0.006, `tau_s` 300, elevation floor 20 degrees). A Gauss-Markov term of 300 s at 30 s
steps has an integrated autocorrelation over 20 lags of about 17.5, against part B's measured 12.7 on the bed's w
rows. The bed user states its phase as white at 3 mm (`phase_std_m` 0.003); the field user at 2 mm.

**The bed's phase doses are relative**: × 2 and × 3 of the bed control's 0.003, so 0.006 and 0.009 (the table above
gave the field's values). The bed's other control values equal the field's.

**An eighth row, added by this session** (one key, single dose): `dhs_pc`, `estimation.phase_colour_state` true, the
user's own Gauss-Markov phase term per satellite (card GL5U2; σ and τ from `network.phase_colour_sigma_zen_m` 0.005
and `_tau_s` 300, the network's values in both controls). Off in both controls. It is the model's own form of the
bed's known error: the screen's phase rows inflate a white sd, this row models the correlation. Its ledger row says
the configured values are an instrument for the truth bed, and no field arm with configured values is evidence; on
the field it is read as a diagnostic dose like the others. It enters the verdict as a single-dose lever (the 25 %
rule alone, as the troposphere's), and it runs on the bed whatever the field shows, because the bed is where its
values are right.

### F. Where the phase rows' persistence comes from (from disk, pre-registered before any reading)

**Rows.** The INNOV phase w rows (signal L*) of the search-off runs: the bed's `hrtbf_<rx>` (61 receivers, one day,
equal epochs) and the field's `agu3_r5f` (17 sites a day, five days), from minute 20 of each start, exact zeros
dropped (part B's parse). The code rows are read the same way as a description.

**The pivot.** A row `Gs-Gp` is satellite s against the receiver's pivot p, so p's error sits in every row of that
receiver and signal. Each row is re-referenced to the median of its (receiver, epoch, signal): x = w - median(w). The
pivot itself carries no x. Reported: the share of groups below in which some receiver uses the group's satellite as
its pivot, and the share of epochs at which all receivers of a group share one pivot.

**Cross-receiver correlation.** A group g = (epoch, satellite, signal) seen by n_g ≥ 2 receivers, with sums S_g = Σ x
and Q_g = Σ x². The pooled pair correlation ρ = Σ_g (S_g² - Q_g) / Σ_g (n_g - 1) Q_g (the mean product over receiver
pairs against the mean square; for an error shared by all receivers plus a local one it is the shared share of the
variance). **Null:** within each (receiver, epoch, signal) the satellite labels of x are shuffled, 20 times; the null's
mean and its 2.5 to 97.5 % range. The gap ρ - mean(null) is the statistic.

**The lag structure.** Per (satellite, signal), the cross-receiver mean m(t) over groups with n_g ≥ 5 (bed) or ≥ 3
(field), and the residual x - m(t) per (receiver, satellite, signal). Λ = 1 + 2 Σ_{k=1..20} ρ_k pooled over arcs of
30 s steps (part B's form), for the mean series and for the residual series.

**The reading.** A gap of 0.2 or more with Λ of the mean above Λ of the residual: the persistence is the wire's
(satellite clock, phase bias, orbit), common to every user, and nothing a user's own noise model should absorb as
white noise. A gap under 0.05 with the residual's Λ near part B's: local (the user's own troposphere, ionosphere and
multipath, or on the bed the fixture's per-receiver colour if its draws are independent). Between: mixed, stated with
both numbers. Bed and field are read apart: the bed's colour is known, so it is the check that the reading finds a
local origin where the origin is known to be local (if the fixture draws its colour per receiver).

## 2026-12-04: D, a ninth row (the hold test in act on code sd x2) and three questions on the code rows (pre-registered before the row is run and before the code rows are read)

Ordered by the managing session after the field reading of D (only the code standard deviation moves T: pooled median
R 3.16, 1.34, 0.84). Written before any run of the row below exists and before any reader of the code rows is written.
The bed rows of c2 and c3 are running and not yet read.

### Row `dhs_c2a`

**Arms.** `dhs_c2` (code standard deviation 0.6 m) with `estimation.ambiguity_resolution.hold_test` = `act`, the key
value of `dha`: 85 field starts, engine `gnss_processor_dhold1204.exe` (sha256[:16] c906b4a56fb7d595), against
`dhs_c2`. It tests the ruling that act waits for an honest covariance.

**Reading.** Every HELDREL release and return (`dh_read.py`'s parse), with `after_same` and `after_other`; the 3D error
at the release epoch; a release is of a right hold when the 3D error stayed under 10 cm at every epoch of the held span
up to the release, else of a wrong-looking one. The grades of `dh_read.grades` per start, run minus `dhs_c2`; the
wrong-looking holds (`wrong_holds.py`'s rule), with 146_pohn and 146_utqi by name.

**The count the level allows.** The level is set at 1e-5 per test row: over the 14,277 right-held test rows of
`dhs_c2`, 0.14 rows above it, so nominally no release of a right hold.

**Expected value, from the measure column of `dhs_c2` (already read in D), against that allowance.** In `dhs_c2`
1,948 of the 14,277 right-held rows are above the level (13.6 %), in 16 of 68 right-held spans; in `dhm` 6,736 rows in
37 of 66 spans, and `dha` released 93 times (67 returns after_same, 1 after_other). Scaled by spans: about 16 first
releases of right holds and about 40 releases in all with the re-holds; the held share after minute 60 below `dhs_c2`
by about 9 points (`dha`'s median -21 points times 16/37), outside the 2-point window. The managing session's expected
value (right holds released rarely, the share within 2 points) is therefore expected to fail. At 146_pohn the set test
of `dhs_c2` first crosses the level 14.5 minutes into the held span, whose wrong-looking stretch begins 40 minutes in;
at 146_utqi 11.5 minutes in, against 38.5. Act is expected to release both spans before their wrong stretch begins;
whether the re-hold lands on the same integers decides how those two starts end.

### Questions on the code rows

**Rows.** `closed_loop_sat_trace.csv` of the controls `dhm` (85 field starts) and `dhmb` (61 bed receivers), from
minute 20 of each start: the single-difference code post-fit residual `sd_res_code_m` over its stated standard
deviation `sd_sigma_code_m`, z = r / σ, per (satellite, code signal C1C or C2W). An arc: a run of epochs with no gap
over 60 s.

**1. Why the code (part B's code factor was 1.05).** (a) The pooled autocorrelation of z by lag at 1, 2, 5, 10, 20,
40, 80 and 120 epochs (30 s to 60 minutes), over arcs, in two forms: uncentred (part B's form) and centred on each
arc's mean; Λ over 20 and over 120 lags. A slow or arc-constant code error shows as an uncentred correlation that stays
up past lag 20 and falls away when the arcs are centred. (b) Per arc of at least 20 epochs, t = mean(z) √n, the arc
mean against its standard error under the stated white noise; the share of arcs with |t| above 3.29 (two-sided 1e-3)
and the RMS of t, by code signal, by elevation class (arc median below 20°, 20 to 45°, above 45°) and, for C2W, by
S2W class (the arc's median S2W from the user's RINEX: below 35, 35 to 45, 45 dB-Hz and above). Post-fit residuals are
shrunk against σ, so the null of (b) is the bed's own share (its code is white); field against bed is the statistic.
The bed rows `dhsb_c2` and `dhsb_c3` decide whether x2 overshoots on the bed (median R below 0.8).

**2. Does it rank the sites.** Per site (17, pooled over the days), the share of arcs over the 1e-3 point and the RMS
of t, against the float's RMS of q (D's float column, `dhm`) and the control's median R per site: Spearman over the
sites, with a null of 10,000 shuffles of the site labels (two-sided p). The eight slow sites against the other nine
(the difference of medians against the same shuffle), and WUH2, POHN, UTQI and SCRZ by name.

**3. What can be estimated from the run itself.** A design reading in ten lines, no build: which term (a code term per
satellite and signal constant or slow over the arc, or the code class's variance from the run's own residuals at long
lags), what it costs at a cold start with nothing learned from other days, and its fallback.

## 2026-12-04: E, results (ROTI does not rank; the stated ionosphere process noise exceeds the measured increments at every site)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\roti_read.py` (`roti.txt`, `roti_starts.csv`). All 85
starts read; a median of 766 five-minute windows per start's first hour. ROTI_mean median 0.055 TECU/min (5 to 95 %:
0.021 to 0.431).

| variable | Spearman with q_f, r4c / spp1 (one-sided p) | slow against quick (p) | the six against the other eleven (p, description) |
|---|---|---|---|
| ROTI_mean | -0.19 / -0.13 (0.95 / 0.87) | 0.042 / 0.058 (1.00) | 0.064 / 0.044 (0.0003) |
| ROTI_p90 | -0.19 / -0.12 (0.95 / 0.85) | 0.075 / 0.094 (1.00) | 0.103 / 0.075 (0.0002) |

Per site (five days; ROTI_mean median in TECU/min; increment ratio = mean of ΔI₁² sin²(el) over q · 30 s, and its 99th
percentile):

| site | ROTI_mean | ROTI_p90 | increment ratio | p99 | class |
|---|---|---|---|---|---|
| BAKE | 0.494 | 0.862 | 0.151 | 0.700 | quick |
| DAV1 | 0.352 | 0.696 | 0.026 | 0.321 | quick, six |
| ARHT | 0.263 | 0.487 | 0.024 | 0.157 | quick |
| UTQI | 0.158 | 0.388 | 0.011 | 0.075 | slow, six |
| WUH2 | 0.067 | 0.118 | 0.011 | 0.052 | slow, six |
| SCRZ | 0.060 | 0.087 | 0.002 | 0.011 | quick, six |
| CIBG | 0.058 | 0.086 | 0.009 | 0.053 | slow |
| STPM | 0.055 | 0.084 | 0.003 | 0.015 | quick |
| POHN | 0.055 | 0.094 | 0.006 | 0.027 | quick, six |
| ASCG | 0.053 | 0.094 | 0.002 | 0.003 | quick |
| QUIN | 0.042 | 0.075 | 0.003 | 0.011 | slow |
| KOKB | 0.040 | 0.067 | 0.019 | 0.144 | slow, six |
| CEDU | 0.040 | 0.064 | 0.004 | 0.025 | quick |
| CHTI | 0.039 | 0.069 | 0.003 | 0.013 | slow |
| BADG | 0.032 | 0.063 | 0.005 | 0.021 | slow |
| WTZZ | 0.031 | 0.054 | 0.002 | 0.011 | slow |
| HARB | 0.019 | 0.036 | 0.0002 | 0.001 | quick |

- **ROTI does not rank; part E's variable is closed.** It runs the wrong way against q_f and against card UFC2's slow
  class. The managing session's six do carry more activity than the other eleven (p 0.0003), but only through the
  two polar sites with the most of it: the three most active sites (BAKE, DAV1, ARHT, 0.26 to 0.49 TECU/min) are
  polar and two of them are among the quickest. The equatorial sites (WUH2, SCRZ, POHN, KOKB) sit at 0.04 to 0.07,
  inside the quiet sites' range: in these starts' first hours the anomaly does not show as a rapid change of TEC.
- **The stated ionosphere process noise is not short anywhere; it is generous everywhere.** The random walk's
  variance per epoch (`ionosphere_q` 0.001 m²/s over sin² of the elevation) exceeds the measured one-epoch slant
  increments by 7 times at BAKE, the most active site, 40 to 100 times at the slow and equatorial sites and 5,000
  times at HARB; even the 99th percentile stays under it at every site (0.70 at BAKE). If the float's optimism
  came from an ionosphere that moves faster than the user lets it, the ratio would exceed 1 at the slow sites. It
  does not, so part D's ionosphere rows can only add freedom that the data do not ask for (their reading below).

## 2026-12-04: F, results (the phase rows' persistence is local, on the field and on the bed)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc3\cross_read.py` (`cross.txt` as pre-registered,
`cross_screened.txt` with part B's screen).

**A deviation, stated before the conclusions were drawn.** The pre-registered reading has no screen, and a handful of
epochs dominate it: INNOV events with w in the hundreds to 1.6e6 (one WUH2 epoch on day 143; ARHT, UTQI and WUH2
epochs of the same kind as part B's T = 46,623). On days 143 and 145 those epochs alone set every lag sum, and the
integrated autocorrelation reads exactly 1.00 there. The reading is therefore also given with part B's own screen
(epochs whose overall T fails χ²(m) at 1e-3 dropped; 0.7 to 5.9 % of the rows per field day, none on the bed). The
correlations agree in both forms. The Λ values are quoted from the screened form.

**A check of the statistic** (not pre-registered): a term common to all receivers, with the variance of the bed rows
themselves (rows |x| < 5), added to every group gives ρ = +0.499 against the expected 0.5.

| set | groups (n ≥ 2) | ρ | null mean (2.5 to 97.5 %) | gap | Λ, cross-receiver mean | Λ, residual about it | Λ, the row itself |
|---|---|---|---|---|---|---|---|
| bed (61 receivers) | 42,492 | -0.006 | +0.000 (-0.001 to +0.001) | -0.006 | 13.8 | 13.3 | 13.4 |
| field day 143 | 20,022 | +0.004 | +0.001 (-0.003 to +0.005) | +0.003 | 10.2 | 10.7 | 10.8 |
| field day 144 | 20,134 | +0.005 | -0.000 (-0.005 to +0.004) | +0.005 | 13.3 | 15.4 | 15.3 |
| field day 145 | 19,901 | -0.005 | -0.001 (-0.006 to +0.002) | -0.004 | 12.0 | 12.4 | 12.3 |
| field day 146 | 20,063 | -0.002 | +0.000 (-0.002 to +0.004) | -0.003 | 12.4 | 13.4 | 13.3 |
| field day 147 | 20,194 | -0.003 | -0.000 (-0.003 to +0.003) | -0.003 | 10.9 | 11.8 | 11.9 |

(screened form; as pre-registered, the gaps are -0.006 on the bed and between -0.002 and +0.000 on the field days.)
The code rows give the same picture: gaps of 0.000 to +0.009.

- **No shared part.** On every set the gap to the null is within ±0.006, against the 0.2 a wire error of half the
  rows' variance would give (the check above). By the pre-registered reading the persistence is **local**.
- **The mean is as persistent as the residual, and that is what independent local series give.** The mean of three
  or more receivers' independent persistent series keeps their autocorrelation, so Λ of the mean (10 to 14) next to Λ
  of the residual (11 to 15) adds nothing shared. A wire error would show as a mean persistent above its residual.
- **Not the pivot.** The rows re-referenced to their epoch's median keep a Λ of 10 to 15, as part B's rows did
  without it (9 to 13): the persistence is satellite by satellite, not the pivot's error carried in every row.
  The receivers of a group almost never share a pivot (0.0 to 0.1 %); the group's satellite is some receiver's pivot
  in 47 to 49 % of the field's groups and 93 % of the bed's, whose pivots are drawn from a smaller common sky.
- **The bed confirms the reading where the origin is known.** The fixture adds a 300 s phase colour per receiver;
  the reading finds no shared part and a row Λ of 13.4, near the colour's 17.5 over 20 lags. On the field the same
  signature points at the user's own slow errors: multipath and the unmodelled part of its troposphere and
  ionosphere, which part E found well inside the stated ionosphere process noise. The model term that matches the
  signature is the user's own time-correlated phase state (`estimation.phase_colour_state`, row `dhs_pc` of part D).

## 2026-12-04: continued in card UFC3B

This file reached the 60 KB bar. The results of D (the screen), of the row `dhs_c2a` and of the three questions on the
code rows, pre-registered above, are in card [UFC3B](UFC3B-USER-FLOAT-SCREEN-AND-CODE-OFFSET.md).
