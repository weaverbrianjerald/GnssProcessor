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
- **dates:** 2026-12-03 (pre-registration).
- **knobs / posture:** none (reading only); the reference row `agu3_rpbx` of the GPS-only lineage.
- **code:** none yet. Readers in `D:\GnssProcessorSupport\gates\user_float_cal\`.
- **run dirs:** read only: `D:\GnssProcessorSupport\runs_gps\_rap_agu3_rpbx_<doy>_<site>` (17 receivers, days 143 to
  147, 85 starts) and the WTZZ00DEU arms of card IOG (`_rap_iowe`, `_rap_iogr`, `_rap_iogt`).
- **source:** the managing session's order of 2026-12-03 16:55; card [IOG](IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md) section
  7.1.

**Outcome.** Open, pre-registered. Results to follow below.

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
