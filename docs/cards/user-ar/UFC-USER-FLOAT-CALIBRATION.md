# UFC: the user filter's own calibration before the first hold

**STATUS**

- **id:** UFC
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order of 16:55. Card IOG found the user's stated sd
  against the frozen pivot too small by 4 to 7 in every arm, with or without the network's ionosphere rows. The gps-user
  worker found a float slant state 9 to 10 cm off with a stated 3 to 4 cm, and fix attempts three times over-confident
  at one simulator receiver. If the float filter is over-confident on field data, that, more than any correction, is
  the lever for the first hold (about 90 min at WTZZ00DEU in the control). From disk only: no build, no run.
  Results (section 2):
  - the float position is calibrated in its first 20 minutes, then its error over its stated sd rises to 1.8 to 2.1
    by 60 to 90 minutes (median over the starts still unheld; east 2.0 to 2.6), 0.45 to 2.87 by receiver;
  - WTZZ00DEU's slant states are over-confident by 2 to 3 between satellites before the hold;
  - the code residuals are not on disk for the reference row (BSSD rows are not traced);
  - the float's sd comes from white code rows of 0.3 m / sin(el) accumulating in near-constant ambiguities.
  Proposal (a), built and run (3.5): the differenced residuals traced (reporting only, identity proved), 85 starts.
  Code Lambda 4.5 to 5.9 but no rank with the receivers' over-confidence (-0.07). Phase Lambda 3 to 25, ranking
  with it (+0.52, p 0.018). On the truth bed the phase-colour state takes the float's ratio from 2.0 to 1.2 (3.4).
  The spread points to the phase model.
- **dates:** 2026-12-03 (pre-registration; results, section 2; proposal (a), sections 3.1 to 3.5).
- **knobs / posture:** none (reading only); the reference row `agu3_rpbx` of the GPS-only lineage.
- **code:** the differenced code and phase residuals in the consumer satellite trace (bd77590, cc3011f, branch
  `user/iono-row-gm-r2-2026-12-03`; engine `gnss_processor_ufc1.exe`, 04558bd3dbcd260c). Readers in
  `D:\GnssProcessorSupport\gates\user_float_cal\`.
- **run dirs:** read only: `D:\GnssProcessorSupport\runs_gps\_rap_agu3_rpbx_<doy>_<site>` (17 receivers, days 143 to
  147, 85 starts) and the WTZZ00DEU arms of card IOG (`_rap_iowe`, `_rap_iogr`, `_rap_iogt`).
- **source:** the managing session's order of 2026-12-03 16:55; card [IOG](IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md) section
  7.1.

**Outcome.** Open. Before its first hold the reference user's float is honest for about 20 minutes, then
over-confident by about 2 by the time it holds (0.45 to 2.87 by receiver). With the differenced residuals now traced
over the 85 starts, both the code and the phase errors persist far beyond white: Lambda 4.5 to 5.9 for code and 3 to
25 for phase, with phase correlation times of 1.5 to over 10 minutes. Only the phase's persistence ranks with the
receivers' over-confidence (Spearman +0.52, p 0.018); the code's does not (-0.07). On the truth bed the phase-colour
state brings the float's ratio from 2.0 to 1.2. The per-receiver spread points to the phase model; nothing is built.

> Results are appended TO THIS FILE, below the text.

## 1. Questions and method (pre-registered)

Before the first hold of each start (the epochs before the first with `n_held > 0` in `closed_loop_trace.csv`):

1. **Position.** The float position's actual error against its stated sd. Columns: `east_m, north_m, up_m` (the error
   against the configured truth coordinate) and `sig_e_m, sig_n_m, sig_u_m` (1-sigma from the filter covariance in the
   local frame at the truth coordinate; `include/realtime/ConsumerTrace.hpp`).
   - Statistic: z = error / sigma per axis, and the 3D ratio `pos_err_3d_m / sig_3d_m`.
   - Null: a calibrated filter has RMS z = 1 per axis (and E[(3D ratio)^2] = 1), with 0.27 % of |z| beyond 3 for
     normal errors.
   - Reported by 10-minute bin since the start and by receiver. Each start contributes one RMS per bin, and the bins'
     values are summarized over starts (median, and the share of starts with RMS z above 2), because epochs within a
     start are not independent.
2. **Slant states at WTZZ00DEU in the control.** The user's slant `iono_m` and `iono_var` (`closed_loop_sat_trace.csv`)
   against WTZR00DEU's network slant (integer links), against the user's frozen pivot (`iono_var` 0) and centred on the
   epoch's median, by 10-minute bin since the start. z = u / sqrt(iono_var), with the same null as item 1. The scale of
   `iono_m` is checked against the iono-file trace's `x_m` of an arm that has both.
3. **Code.** The post-fit code residuals' autocorrelation at lags of 1 to 20 epochs, by elevation band and receiver.
   - Statistic: rho_k pooled within continuous arcs.
   - Null: white noise, rho_k = 0 with standard error 1/sqrt(N).
   - Level: rho_k beyond 3/sqrt(N).
   - The variance inflation a white-noise model would need over a window of n epochs: Lambda_n = 1 + 2 sum_{k<n}
     (1 - k/n) rho_k, for n = 20 (10 minutes).
   - Nothing is fitted to another day. If the residuals are not on disk this part stops, and says what would put them
     there.
4. **Where the float's stated sd comes from in the code:** the code sigma model, the slant state's process noise and
   initial variance, and what narrows it. With file and line.
5. **A proposal only:** the smallest change that would make the float honest, and what it should do to the first hold,
   to be tested on the truth bed first.

## 2. Results (2026-12-03, evening)

Readers in `D:\GnssProcessorSupport\gates\user_float_cal\`: `ufc_position.py` (`position.txt`, `position_bins.csv`)
and `ufc_slant.py` (`slant.txt`). The runs are the 85 starts of `agu3_rpbx` (days 143 to 147). Their first hold has a
median of 62.0 min (10 to 90 %: 37.6 to 141.0), and 6 starts never hold in their 3 h.

### 2.1 The float position against its stated sd (item 1)

The columns are `east_m, north_m, up_m` against `sig_e_m, sig_n_m, sig_u_m` (the filter's covariance in the local frame,
`include/realtime/ConsumerTrace.hpp`), and `pos_err_3d_m` against `sig_3d_m`. Each value below is the median over the
starts still unheld in that bin of each start's RMS ratio.

| Since the start | Starts | RMS z east / north / up | RMS 3D ratio | Starts above 2 | abs. z beyond 3 | 3D error / stated sd |
|---|---|---|---|---|---|---|
| 0 to 10 min | 85 | 0.69 / 0.61 / 0.74 | 0.77 | 8 % | 2.2 % | 41.3 / 56.4 cm |
| 10 to 20 | 85 | 0.96 / 0.89 / 0.95 | 1.13 | 22 % | 7.5 % | 20.0 / 19.7 cm |
| 20 to 30 | 85 | 1.21 / 1.15 / 1.06 | 1.24 | 26 % | 8.9 % | 14.2 / 11.8 cm |
| 30 to 40 | 85 | 1.06 / 1.21 / 1.05 | 1.30 | 31 % | 10.1 % | 10.3 / 8.0 cm |
| 40 to 50 | 74 | 1.22 / 1.01 / 1.06 | 1.41 | 34 % | 13.5 % | 8.4 / 6.1 cm |
| 50 to 60 | 62 | 1.45 / 1.33 / 1.08 | 1.77 | 40 % | 15.3 % | 7.7 / 4.9 cm |
| 60 to 70 | 44 | 1.97 / 1.68 / 1.26 | 1.74 | 45 % | 21.1 % | 7.6 / 4.1 cm |
| 70 to 80 | 37 | 2.01 / 1.63 / 1.25 | 2.02 | 51 % | 24.3 % | 7.9 / 3.7 cm |
| 80 to 90 | 28 | 2.40 / 1.59 / 1.38 | 2.10 | 54 % | 26.3 % | 6.7 / 3.4 cm |
| 90 to 120 | 26 to 15 | 2.2 to 2.6 / 1.0 to 1.4 / 1.1 to 1.6 | 1.75 to 1.89 | 37 to 46 % | 19 to 22 % | 4.7 to 5.3 / 3.2 to 3.3 cm |

- **The float is honest for 20 minutes and over-confident after.** The stated sd falls about twice as fast as the
  error from 30 minutes on: by 60 to 90 minutes the 3D ratio is about 2 and a quarter of the axis values lie beyond 3.
  The east axis leads (2.0 to 2.6). The later bins hold the starts that are slow to hold, a selection that leans to the
  hard ones.
- **By receiver** (median over its unheld bins, 3D ratio): harb 0.45, arht 0.57, dav1 0.60, cedu 0.81, stpm 0.97, badg
  0.99, bake 1.46, ascg 1.48, cibg 1.58, wtzz 1.59, quin 1.80, kokb 1.82, scrz 1.83, utqi 1.86, chti 2.03, pohn 2.21,
  wuh2 2.87.
  - Four receivers are under-confident and eleven over-confident. A single factor fixed for all receivers would not
    be honest.
  - The receivers slow to hold lean over-confident: pohn holds at 115.5 min, utqi none, cibg 93.5, wtzz 89.0. The
    exceptions are kokb (1.82, holds at 38.5) and harb (0.45, holds at 54.5).

### 2.2 WTZZ00DEU's slant states in the control (item 2)

`iono_m` and `iono_var` of the L1C rows of `closed_loop_sat_trace.csv`. Its scale equals the iono-file trace's `x_m`
(checked on `_rap_iowe_145_wtzz`: median difference 0, variance ratio 1.00). The error is against WTZR00DEU's network
slant, against the frozen pivot (zero variance) and centred on the epoch's median.

| Since the start | Against the pivot: RMS z, median abs. u, median sd | Centred: RMS z, median abs. u | Held |
|---|---|---|---|
| 0 to 10 min | 1.01, 15.4 cm, 23.0 cm | 0.57, 6.0 cm | 0 % |
| 10 to 20 | 1.80, 9.1, 9.3 | 1.13, 5.0 | 0 % |
| 20 to 30 | 2.46, 8.3, 6.3 | 1.79, 4.6 | 0 % |
| 30 to 40 | 3.13, 11.8, 4.8 | 2.16, 4.6 | 0 % |
| 40 to 50 | 3.69, 12.3, 3.9 | 2.37, 3.2 | 0 % |
| 50 to 60 | 4.45, 11.6, 3.4 | 2.69, 2.8 | 0 % |
| 60 to 70 | 5.63, 12.7, 2.6 | 2.94, 1.9 | 21 % |
| 70 to 80 | 6.30, 12.5, 2.4 | 3.21, 1.9 | 21 % |
| 80 to 90 | 7.79, 13.7, 2.1 | 3.14, 1.0 | 42 % |
| 90 to 140 | 9.0 to 10.9, 15.6 to 17.0, 1.4 to 1.6 | 2.1 to 3.0, 0.4 to 0.7 | 60 to 92 % |
| 150 to 180 | 2.1 to 5.6, 1.2 to 1.5, 0.6 to 0.7 | 1.0 to 1.7, 0.3 to 0.4 | 100 % |

- **Between satellites the float is over-confident by 2 to 3** from 30 minutes until the hold (centred RMS z 2.2 to
  3.2). It falls to 1.0 to 1.7 once all five days hold.
- **Against the pivot there is a common offset** (median of the epoch's median u). Before / after the first hold, cm:
  day 143 11.5 / 13.0; day 144 1.1 / 1.4; day 145 5.4 / 17.6; day 146 13.6 / 16.8; day 147 13.8 / 16.4.
  - It persists after the hold, with a stated 1.3 cm, while the position settles at about 2 cm.
  - So the position does not feel it: it is a level common to every non-pivot slant against the frozen pivot, and a
    common slant level is absorbed with the receiver's common terms.
  - It is the quantity card IOG section 7 found in every arm. It is a property of the frozen-pivot convention, not of
    the rows. Its size, 1 to 17 cm, is that of one pivot's slant set from code, which no later data move (the pivot's
    slant takes no process noise and no update, `StateManagerProcessNoise.cpp:223`).

### 2.3 Code residuals (item 3): not on disk

The fixing user is between-satellite differenced (`GnssConfigLoadNetwork.cpp:14265`), so its update rows are labelled
`<sat>-<pivot>`. The satellite trace attributes only single-satellite rows (`RealTimeEngineSsrDiag.cpp:200-210`), so
`res_code_m` and `innov_code_m` are blank in every start of the reference row and of the WTZZ00DEU arms. The engine logs
(`kalman_filter.log`, `measurement_model.log`) are empty at this verbosity, and `network_station_residuals.csv` holds
the network's own normalized residuals of its stations, not WTZZ00DEU. The only user runs on disk with code residuals
(undifferenced consumers) are of 2024 day 129, outside the 2026 standard. The part stops here.

What would put the residuals on disk: the satellite trace writing each differenced code row's post-fit residual under
its non-pivot satellite. That is a reporting change, byte-identical for the products. Then the 85 starts run again,
about 20 s each.

### 2.4 Where the float's stated sd comes from (item 4)

- **Code and phase rows:**
  - variance = var_zenith / sin(el)^(2 p) (`src/core/model/StochasticModel.cpp:122-137`, `computeElevation`), with
    `filter.measurement_noise.code_std_m` 0.3 m, `phase_std_m` 0.002 m and `code_elevation_power` /
    `phase_elevation_power` 1.0 in the reference row's configuration (the loader's default code sigma is 0.6 m,
    `GnssConfigLoad.cpp:2483`). The closed-loop derivation keeps them (`GnssConfigLoadNetwork.cpp`,
    `deriveClosedLoopConsumerConfig`, from line 14269).
  - Each epoch's rows enter the update with a diagonal covariance and no time correlation: every epoch's code is a
    fresh, independent observation.
- **The slant state:**
  - a random walk of q_zenith / sin^2(el) per second (`StateManagerProcessNoise.cpp:208-266`, floor sin^2 0.01 at line
    238, the random-walk line 266), with `filter.process_noise.ionosphere_q` 0.001 m^2/s, about 17 cm a 30-s epoch at
    zenith;
  - born at `filter.initial_std.ionosphere` 5.0 m;
  - the BSSD pivot's slant is frozen at (0, 0) and takes no process noise (line 223).
- **The ambiguities** take `ambiguity_q` 1e-12 (`addAmbiguityQ_`, line 336): constant over an arc.
- **What narrows the float:** with a slant random walk this loose, a slant's level is carried from epoch to epoch by the
  geometry-free phase through its constant ambiguities. Those ambiguities are learned from code, epoch after epoch,
  each epoch's code counted as independent. If the code errors persist over minutes (multipath), N epochs carry fewer
  than N independent epochs of information, and the stated sd falls faster than the error. That is the pattern of
  2.1 and 2.2: honest at first, over-confident by about 2 by the time the integers come in, and receiver-dependent as
  multipath is.

### 2.5 Proposal only (item 5)

1. **Measure first.** The reporting change of 2.3 (the differenced code rows' post-fit residuals traced under their
   non-pivot satellite), then the 85 starts again to measure rho_k at lags 1 to 20 and Lambda_20 by elevation band and
   receiver, as pre-registered. A cheap run, no behaviour change.
2. **Then the smallest honest change:** weight each satellite's code rows by a time-correlation factor estimated in
   the run, var_code -> var_code x Lambda_hat. Lambda_hat comes from the post-fit code residuals' autocorrelation over
   the preceding window, per receiver (and per elevation band if 1 shows the dependence). This is the machinery of card
   IOG's correlation time, applied to the user's own code; no number comes from another day. A first-order
   Gauss-Markov code error state per satellite is the full form, if the factor is not enough.
3. **What it should do to the first hold:**
   - The float's stated sd follows its error, and the integer search's success rate is formed from an honest
     covariance. Today the bootstrap success rate is formed from a covariance about 2 times too narrow (in sd) by the
     time it passes.
   - Expected: fewer early decisions refused only after the fact, and no hold whose float was over-stated. The first
     hold may come later on the receivers that are over-confident today (wuh2, pohn, chti) and earlier where they are
     under-confident (harb, arht, dav1). It is not expected to shorten the median by itself.
   - The gain to look for is a float that can be trusted when it says 5 cm.
4. **Truth bed first.** It needs code errors that persist (multipath-like); a white-noise simulator shows nothing. The
   simulator's code noise model is checked before the arm is built.

### 2.6 The gps-user worker's numbers, and what they change in the proposal (2026-12-03, evening)

The worker's readings, all on disk (tools and outputs in `runs_gps/_user/dfg/`; card GL5U2 sections 7, 8, 10 and 12):
- **A newly entered satellite's float slant.** WTZZ00DEU, pair form with the anchor (`_rap_iopc_145_wtzz`,
  `_rap_iopc_146_wtzz`), G31 from its entry at 30 degrees. At the anchor's refusal and 10, 20 and 30 minutes later, its
  slant less the weighted centre is:
  - day 145: -10.2, -8.5, -7.5 and -8.9 cm;
  - day 146: -10.5, -9.8, -8.8 and -10.2 cm;
  - against a stated sd of 4.5, 3.9, 3.3 and 2.9 cm, while the other satellites scatter 0.1 to 0.4 cm about the centre.
  On days 143 and 144, G28 is +10.3 cm against a stated 7.1 to 7.9 cm and converges within about 20 minutes. That is
  over-confidence of 2 to 3.5 for a new satellite's float, the size of section 2.2's between-satellite ratio.
- **Over-confident fixing at one simulator receiver.** SZZ000SIM on the truth bed (start 00:31, 2 h): the squared norm
  per pair of the right best sets before the first fix, s1/n, is 3.0 to 3.3, against 0.4 and 1.7 to 2.2 at S05 and S10.
  The float up error over its stated sd at minutes 10 to 50 is 1.59 / 1.28 at SZZ, 0.46 / 0.69 at S05 and 1.94 / 1.97
  at S10 (unconstrained / dual with the ionosphere known to 2 cm). So the float position does not set SZZ apart.
- **The fixture's noise** (`runs/simnet60_quiet_col_24h/_child_<station>.json`): white code 0.3 m at zenith, white
  phase 0.5 mm, a phase colour (first-order Gauss-Markov) of 4.9 mm at zenith with tau 300 s, and no code multipath.

What this changes in section 2.5:
1. **The truth bed cannot test the code mechanism.** Its code is white, so item 4 of the proposal fails its own
   condition. The code factor is measured and tested on the field starts (item 1 of the proposal), not on the truth
   bed.
2. **A second candidate the truth bed can test: the phase's time correlation.**
   - The user weights phase as white at 2 mm / sin(el) (2.4). The fixture's phase carries a correlated part of 4.9 mm
     at zenith lasting about 5 minutes. On real receivers the carrier multipath is of the same kind.
   - Counted as white, ten epochs of a 300-s correlated error enter as ten independent ones. That narrows the float
     ambiguities and the slant levels they carry, the over-confidence of 2.1 and 2.2, and it would narrow the integer
     search's covariance, SZZ's s1/n.
   - The user's phase-colour state (`estimation.phase_colour_state`, card GL5U2, 233a08c) is the existing form for
     it. On the truth bed its law can be set to the fixture's own (4.9 mm, 300 s); on the field it would need its own
     estimate in the run.
3. **The order of tests becomes:**
   - first, the truth bed with the phase-colour state at the fixture's law (does SZZ's s1/n come to about 1, and the
     float's ratio to 1?);
   - second, the reporting change and the field starts for the code factor;
   - then the two together on the field.
   Either change makes the float honest only for the error it models; the field starts grade the sum.

## 3. Proposal (a): the differenced code residuals on disk, and their autocorrelation (pre-registered 2026-12-03)

The managing session's GO for proposal (a). Proposal (b), the in-run factor on the code variance, waits for these
numbers.

### 3.1 The reporting change

The consumer satellite trace (`logs/closed_loop_sat_trace.csv`) gains four columns at its end:
- `sd_pivot`, `sd_innov_code_m`, `sd_res_code_m` and `sd_sigma_code_m`;
- they hold the differenced code row `<sat>-<pivot>` on the row's `code_sig`, written under its non-pivot satellite,
  with the pivot named in its own column;
- `sd_sigma_code_m` is the root of the row's measurement variance (the diagonal of the update's full R under BSSD);
- `innov_code_m` and `res_code_m` stay blank for a differenced consumer, so a between-satellite value is never read as
  one satellite's.

Reporting only. Every other output must be byte-identical to the engine the change is built on, proved on three
starts; for the satellite trace, its first 24 columns.
- **Base:** this card's branch tip (`user/iono-row-gm-r2-2026-12-03`), whose engine is `gnss_processor_iog2.exe`
  (cdc462dc4c08bad0, default build). The change is built the default way (precompiled header, no unity).
- **Runs:** the 85 reference starts (`agu3_rpbx`, 17 receivers, days 143 to 147) again on the new engine, with
  `files.enable_product_parse_cache` set, in one-slot tickets at priority 05. Item 1's table is recomputed on these runs
  (and compared with the old ones).

### 3.2 The measurement

Before each start's first hold, per receiver and elevation band (10 to 30, 30 to 50, 50 to 90 degrees, at the
non-pivot satellite's elevation):
- **Statistic.** The autocorrelation of `sd_res_code_m` at lags k = 1 to 20 epochs (30 s to 10 min), within a pass:
  consecutive epochs of one satellite against one pivot on one code signal; a change of pivot or a gap ends the pass.
  rho_k = sum r_t r_(t+k) / sum r_t^2, pooled over the pairs of the pass set, uncentred (a post-fit residual has mean
  near zero). Lambda = 1 + 2 sum_(k=1..20) rho_k: the factor by which N epochs count for fewer than N.
- **Null.** White rows: rho_k = 0 and Lambda = 1. The sampling interval of rho_k under the null is 1 / sqrt(N_k), N_k
  the pairs at lag k; for Lambda it is 2 sqrt(sum_k 1 / N_k). rho_k counts as present beyond 3 / sqrt(N_k).
- **What differencing does.** A between-satellite residual is e_s - e_p. Its autocorrelation is the variance-weighted
  mean of the two satellites' (sigma_s^2 rho_s + sigma_p^2 rho_p) / (sigma_s^2 + sigma_p^2), and the pivot's part is
  common to every row of the epoch. The pivot's part is separated as follows:
  - **centred:** the residuals less the epoch's mean over its rows on the same code signal remove most of the pivot's
    common error, leaving the satellites' own part (with a small share of the others' mean);
  - **the epoch's mean:** it estimates the pivot's error (with a 1 / n share of the satellites').
  Lambda is reported for the raw, the centred and the epoch-mean series.
- **Then, by receiver,** Lambda beside item 1's position ratio, recomputed on the new runs. The mechanism is shown if
  the receivers with a large Lambda (wuh2, pohn, chti) are the ones with the large ratios, and harb, arht and dav1 the
  small ones. Statistic: Spearman's rank correlation over the 17 receivers. Null: no association, permutation p
  (10,000 shuffles). Level: one-sided 0.05.
- **Supported if** (b) the centred Lambda is clearly above 1 at most receivers (its 3-sigma interval excludes 1) and
  ranks with the position ratio at the level. If Lambda is near 1, or the ranks do not follow, the per-receiver
  spread points elsewhere: the phase model (card UFC 2.6), the slant's process noise or the troposphere, and the
  report says which the numbers lean to.

### 3.3 Widened to phase, a correction to 2.6, and what card GL5U2 section 4 settles (pre-registered 2026-12-03)

The managing session's widening: the trace also writes the differenced phase rows (`sd_innov_phase_m`,
`sd_res_phase_m`, `sd_sigma_phase_m`, under the non-pivot satellite, with the same `sd_pivot`). The 85 starts then give
the phase's persistence on real data, which a field phase-colour law would have to be estimated from.

**The phase statistic (pre-registered, as 3.2):**
- The autocorrelation of `sd_res_phase_m` at lags 1 to 20 within a pass (one satellite, one phase signal, one pivot,
  consecutive epochs). Raw, centred on the epoch's mean over the rows on that signal, and the epoch's mean. Before the
  first hold and, separately, after it (the held ambiguities pin the phase, so its residual is closer to the measurement
  error).
- Lambda_phase = 1 + 2 sum rho_k, with the same null (white, 1 +- 3 sd) and the same treatment of the pivot's share.
- Also the lag at which rho falls below 1/e (the correlation time a first-order law would take), and the RMS of the
  centred residual against the row's sigma. That ratio is the phase-colour amplitude the field would need beside the
  white part.
- Reported by receiver and elevation band. Beside the position ratio, the same rank test as 3.2 for Lambda_phase.

**A correction to 2.6.** The fixture does carry code multipath. Its station files (`_child_<station>.json`) set only the
multipath's phase amplitude (0.0) and leave the code amplitudes at the simulator's defaults
(`include/sim/SimConfig.hpp`, `Multipath`):
- GPS L1 2.0 cm and L2 3.0 cm at zenith, first-order Gauss-Markov with tau 300 s, elevation-amplified below 20
  degrees;
- the phase colour is 4.4 mm at zenith in S01's file (4.9 mm for SZZ by card GL5U2's run-end line), tau 300 s.

Card GL5U2 section 4 says this. 2.6's "no code multipath" (from a message) was wrong. So the truth bed can show a code
effect, though a small one: 2 to 3 cm correlated against 30 cm white per epoch, comparable only after about 100 epochs.
Card GL5U2 section 4 names it as the next term the same form could carry.

**What GL5U2 section 4 settles about the phase candidate** (the user's phase-colour state at the fixture's law on the
truth bed, 233a08c; read from the card, not rerun):
- **It settles that the phase colour is part of the over-confidence on the truth bed.** With the state on and the user's
  3 mm white phase, s1/n falls from 0.81 to 3.79 to 0.34 to 0.45, and the odds' calibration comes to or above the formal
  values. The stated covariance of the search then exceeds the error.
- **It settles that the colour is not all of it.** With the white phase set to the fixture's 0.5 mm, SZZ is
  over-confident again (s1/n 3.22). The user's 3 mm white phase, six times the fixture's, had been carrying part of the
  colour, and something coloured remains: the code multipath above is the candidate.
- **It settles that an honest float does not bring the first fix earlier by itself.** The first fix comes 13.5 to 19 min
  later with the state alone. With the ionosphere known to 5 cm it moves -3.5 to +2 min, while the time to 10 cm
  improves (SZZ 58.0 to 28.0, S05 17.0 to 11.0, S10 44.0 to 41.5 min).
- **It does not settle the float position's calibration:** the position ratio of section 2.1 was not read on those runs.
  That is the one new reading worth taking from them, from disk; the run folders are `_rap_tbp_*`, `_rap_tbpi_*`,
  `_rap_tbpw_*` against `_rap_tbl_*` and `_rap_tbi05_*` (card GL5U2 section 4).
- **It does not settle the field.** Real phase persistence and amplitude by receiver are what the widened trace measures.
- **For this card's proposal:** an honest code and phase model is expected to make the float and the odds honest, not
  to shorten the first hold. The gain to look for is in the time to 10 cm where something else (the network's
  ionosphere) informs the float, and in odds that can be trusted.

### 3.4 The float position's ratio on card GL5U2 section 4's truth-bed arms (from disk)

Reader `ufc_truthbed_position.py` (`truthbed_position.txt`). Statistic as 2.1: `pos_err_3d_m / sig_3d_m` and per axis,
before the first hold, RMS over minutes 10 to 50. Runs `_rap_<arm>_<rx>`.

| Arm | SZZ: 3D (east / north / up) | S05 | S10 |
|---|---|---|---|
| today (`tbl`) | 2.04 (2.85 / 2.05 / 1.59) | 0.71 | 1.97 |
| phase-colour state (`tbp`) | 1.21 (1.65 / 1.34 / 0.98) | 0.63 | 0.93 |
| state, fixture's 0.5 mm white phase (`tbpw`) | 1.65 (2.18 / 1.80 / 1.36) | 0.81 | 1.09 |
| ionosphere known to 5 cm (`tbi05`) | 1.13 | 0.60 | 1.86 |
| ionosphere 5 cm + state (`tbpi`) | 0.61 | 0.34 | 1.40 |

- **On the truth bed, the phase's time correlation is most of the float position's over-confidence.** Today SZZ and S10
  run at 2.0, the size of the field's ratio at hold time (2.1). With the phase-colour state they come to 1.2 and 0.9.
  S05, honest or under today (0.71), stays so.
- **With the fixture's own 0.5 mm white phase,** SZZ rises again to 1.65, the same direction as its s1/n (3.22). The
  user's 3 mm white phase had been carrying part of the colour, and the code multipath (3.3) is the candidate for the
  rest.
- **With the ionosphere known,** the state takes SZZ and S05 below 1 (0.61, 0.34) and S10 to 1.40. The east axis leads
  at both SZZ and S10, as on the field (2.1).
- **This does not carry over to the field by itself.** The fixture's colour is a chosen 4.4 to 4.9 mm with a 300-s
  correlation time. The field's persistence and amplitude are what the widened trace measures (3.3). If the field's
  phase persistence is of that size, the phase colour is the first candidate for the field's over-confidence too, ahead
  of the code factor.

### 3.5 Results of proposal (a) (2026-12-03, night)

**The change and the identity.**
- Commits bd77590 (code) and cc3011f (phase) on `user/iono-row-gm-r2-2026-12-03`.
- Engine `gnss_processor_ufc1.exe` (sha256[:16] 04558bd3dbcd260c), default build, one two-slot ticket; the schema suite
  passes 7 of 7.
- Against its base `gnss_processor_iog2.exe` on three starts (`_rap_ufcb` against `_rap_ufcr`, days 147 wtzz, 143 arht,
  145 wuh2): every output file is byte-identical except the satellite trace, whose first 24 columns are identical.
- The 85 starts (`_rap_ufcr_<doy>_<site>`, one-slot tickets, priority 05, all exit 0) have closed-loop traces
  byte-identical to the reference row `agu3_rpbx`, so section 2.1's table stands on these runs as it is.

Reader `ufc_code_acf.py` (`code_acf_ufcr.txt`, `code_acf_ufcr_phase.txt`, `code_acf_ufcr_phase_after.txt`, and the
receiver tables `code_acf_receivers_*.csv`).

**Code, before the first hold** (pooled by band, rho at lags 1, 2, 5, 10, 20 epochs; centred; Lambda against the null 1
+- 3 sd):

| Band | rho | Lambda raw / centred | 1/e lag |
|---|---|---|---|
| 10 to 30 deg | 0.36, 0.21, 0.13, 0.06, 0.04 | 5.20 / 4.55 (+- 0.09) | 1 epoch |
| 30 to 50 | 0.43, 0.27, 0.14, 0.06, 0.05 | 6.75 / 4.98 (+- 0.10) | 2 |
| 50 to 90 | 0.47, 0.30, 0.12, 0.07, 0.07 | 7.62 / 5.89 (+- 0.16) | 2 |

**Phase, before the first hold:**

| Band | rho | Lambda raw / centred | 1/e lag |
|---|---|---|---|
| 10 to 30 deg | 0.77, 0.65, 0.47, 0.30, 0.16 | 14.67 / 14.67 (+- 0.09) | 8 epochs |
| 30 to 50 | 0.76, 0.66, 0.54, 0.35, 0.22 | 16.44 / 16.77 (+- 0.10) | 10 |
| 50 to 90 | 0.75, 0.67, 0.52, 0.37, 0.28 | 16.33 / 17.73 (+- 0.16) | 10 |

After the first hold the phase's centred Lambda is 12.5 to 13.8 by band, with a 1/e lag of 6 to 7 epochs.

By receiver: centred Lambda (code; phase before the hold; phase after), and the position ratio of 2.1.

| Receiver | Code | Phase before | Phase after | Phase 1/e lag (epochs) | Position ratio |
|---|---|---|---|---|---|
| harb | 2.59 | 6.21 | 8.95 | 3 | 0.45 |
| arht | 5.07 | 3.50 | 4.35 | 3 | 0.57 |
| dav1 | 3.36 | 6.59 | 8.15 | 3 | 0.60 |
| cedu | 4.89 | 8.31 | 15.96 | 5 | 0.81 |
| stpm | 13.30 | 2.85 | 8.45 | 3 | 0.97 |
| badg | 2.41 | 8.75 | 11.03 | 5 | 0.99 |
| bake | 4.45 | 22.10 | 6.86 | over 20 | 1.46 |
| ascg | 6.52 | 6.85 | 8.47 | 4 | 1.48 |
| cibg | 13.78 | 24.51 | 16.73 | over 20 | 1.58 |
| wtzz | 4.86 | 17.59 | 21.16 | 12 | 1.59 |
| quin | 1.65 | 16.58 | 18.82 | 10 | 1.80 |
| kokb | 3.35 | 12.18 | 17.23 | 4 | 1.82 |
| scrz | 7.62 | 8.44 | 8.73 | 4 | 1.83 |
| utqi | 3.69 | 8.78 | 9.04 | 3 | 1.86 |
| chti | 4.33 | 8.24 | 14.24 | 7 | 2.03 |
| pohn | 3.89 | 13.48 | 17.35 | 9 | 2.21 |
| wuh2 | 3.75 | 11.69 | 15.74 | 4 | 2.87 |

Every receiver's centred Lambda lies above 1 beyond 3 sd, for code and for phase (17 of 17 each).

**The rank test (pre-registered, 17 receivers, one-sided permutation p, 10,000 shuffles):**
- **Code** Lambda against the position ratio: Spearman -0.07, p 0.60 (raw -0.24, epoch mean -0.24). No association.
- **Phase** Lambda before the hold: +0.52, p 0.018 (raw +0.55, epoch mean +0.45).
- **Phase** Lambda after the hold: +0.53, p 0.014 (epoch mean +0.84).

**What differencing does here.** For phase the raw and centred series agree, so the pivot's share of the persistence is
small. For code the epoch's mean is often more persistent than the centred series (ascg 25.4 against 6.5, dav1 22.7
against 3.4), so the pivot's code error carries part of the code's persistence, common to every row of the epoch.

**Reading.**
- **The code's persistence is real and large.** Lambda 4.5 to 5.9 by band means that 20 epochs of code count as about
  4. The residual's autocorrelation keeps 0.04 to 0.07 at 10 minutes: a part that does not average down. A white code
  model over-states the information it carries by this factor (in variance) wherever code still informs the float. That
  agrees with the float's over-confidence of about 2 in sd. But the code's Lambda does not rank with the receivers'
  position ratios, so it does not explain why some receivers are over-confident and others not.
- **The phase's persistence ranks with the position ratio** (p 0.018 before the hold, 0.014 after), at Lambda 3 to 25
  and correlation times of 1.5 to over 10 minutes. The receivers whose phase errors persist longest (wtzz, quin, pohn,
  cibg, bake) are among the over-confident ones, and harb, arht and dav1, with short phase persistence (3 epochs), are
  under-confident. The phase is weighted as white at 2 mm / sin(el) per signal.
- **Caveat.** These are post-fit residuals of a recursive filter. Its slowly adapting states add correlation of their
  own and absorb part of the persistent error. The levels of Lambda are therefore indicative. The rank test across
  receivers is the cleaner statement.
- **Verdict on (b).** The pre-registered condition for the in-run code factor is half met: the code Lambda is clearly
  above 1 at every receiver, but it does not rank with the position ratio. The per-receiver spread points to the phase
  model, as on the truth bed (3.4).
- **What would follow (proposal only, nothing built).** A phase-colour law estimated in the run from these residuals,
  per receiver (amplitude from the centred residual's level beside the row's sigma, correlation time from its 1/e lag,
  3 to over 20 epochs here), carried by the existing phase-colour state (233a08c). The code factor beside it addresses
  the level of the over-confidence, not its spread. Both are tested on the field starts, since the truth bed's colour is
  a chosen law.

## 4. Three oracle arms: the size of each effect (pre-registered 2026-12-03, night)

The managing session's order (after 3.5): before any estimator is built, three configuration-only arms measure what an
honest float is worth. The laws come from the same starts' residuals (3.5), so these are ORACLE arms: a comparison only,
nothing of them adoptable. Engine `gnss_processor_ufc1.exe` (it carries the new trace columns). The 85 reference starts
each, `files.enable_product_parse_cache` set, one-slot tickets at priority 05. The user starts replay stored network
products (`network.closed_loop.replay_products_path`), so these settings reach the user filter only.

- **Arm c, code** (`_rap_ufcc_<doy>_<site>`): `filter.measurement_noise.code_std_m` = 0.3 m x sqrt(4.90) = 0.664 m,
  everything else as `agu3_rpbx`. 4.90 is 3.5's centred code Lambda by band (4.55, 4.98, 5.89), weighted by the band's
  rows. The configuration takes one zenith value and an elevation power, not a value per band.
- **Arm p, phase** (`_rap_ufcp_<doy>_<site>`): `estimation.phase_colour_state` on (233a08c) with each receiver's own
  law (`phase_law.csv`, reader `ufc_phase_law.py`), computed from 3.5's centred phase residuals before the first hold:
  - tau = 30 s x the 1/e lag (600 s where the lag exceeds 20 epochs): `network.phase_colour_tau_s`;
  - the coloured share of the variance f, from Lambda for a first-order process beside white noise,
    Lambda - 1 = f ((1 + phi) / (1 - phi) - 1), phi = exp(-30 / tau), clipped to [0.10, 0.95];
  - **the white part:** today's 2 mm at zenith is split so that the total per-epoch variance is unchanged: colour
    `network.phase_colour_sigma_zen_m` = 2 mm sqrt(f), white `filter.measurement_noise.phase_std_m` = 2 mm sqrt(1 - f);
    the elevation floor stays at 20 degrees;
  - the laws: tau 90 to 600 s and f 0.37 to 0.95 by receiver (wtzz 360 s and 0.72; harb, dav1, kokb, scrz, utqi and
    wuh2 at the 0.95 clip).
  - On the truth bed, the white part decided the result: adding the colour to an unchanged white part gave an
    under-confident search, and the fixture's own small white part an over-confident one (card GL5U2 section 4). Here
    the per-epoch variance is today's, and only its persistence is modelled.
- **Arm b, both** (`_rap_ufcq_<doy>_<site>`): arm c's code sigma and arm p's phase law.

Read against `agu3_rpbx` (and `_rap_ufcr`, byte-identical to it in the closed loop):
- section 2.1's table: the float's 3D ratio by 10-minute bin and by receiver; whether it comes to about 1, and whether
  the spread across receivers closes;
- first hold, time to 10 cm and 5 cm, settled, hold share (the gps-user worker's `grade_pairs.py` definitions);
- held integers: 0 differing at the same epoch (`g2_integrity.py`) and across epochs (`ios_iog_cross_epoch.py`);
- the new residual columns again: whether the phase's Lambda falls toward 1 with the state on.

**Rule (the managing session's).** If arm p or arm b brings the ratio to between 0.8 and 1.2 up to the first hold with
no differing integer, the in-run estimator is the next build. If the ratio does not move, the mechanism is not shown and
nothing is built. The work stops on one differing integer.

**Caveat on the reference user.** Its network section carries `network.phase_colour_state` true, and the family's birth
reads that key besides the user's flag (`MeasurementModelStates.cpp:116`). So the reference user may already carry a
phase-colour state per satellite, born at the network's 5 mm and with no process noise (constant). The arms add the
Gauss-Markov propagation and the law. This does not change the comparison, which is against the reference user as it
runs.
