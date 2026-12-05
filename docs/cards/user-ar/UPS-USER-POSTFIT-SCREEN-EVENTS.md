# UPS: the user filter's post-fit screen as an event at both edges

**STATUS**

- **id:** UPS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-04 (late evening) at the managing session's order (item B). The user filter's
  post-fit screen (|standardized residual| > 6.0) leaves code rows out and resets phase rows; in the real-time path
  its code exclusions had no counter, no trace row and no key, and its constants were hard-coded. Built: two keys at
  today's values (`filter.postfit_residual_threshold` 6.0, `filter.postfit_bad_share` 0.5) and one observability key,
  default off (`filter.trace_postfit_screen`): `logs/closed_loop_postfit_screen.csv` in a consumer replay, the
  run-end counter block in `rt_engine.log`, and a phase reset of a held satellite counted as a hold release of its
  own kind. Expected counts over the 85 reference starts below (section 4), before the runs.
- **dates:** 2026-12-04 (pre-registration and build).
- **knobs / posture:** `filter.postfit_residual_threshold` (PARAM, 6.0), `filter.postfit_bad_share` (PARAM, 0.5),
  `filter.trace_postfit_screen` (TRACE, false); reference row `agu3_r9` of the GPS-only lineage (engine of record
  `gnss_processor_m1204r9.exe`, sha256[:16] 6dddb87753a947ab).
- **code:** branch `user/postfit-screen-2026-12-04` from `int/2026-12-01` 5192320: `include/filter/PostFitScreenTrace.hpp`,
  `src/core/filter/PostFitScreenTrace.cpp`, the screen's call sites in `src/core/filter/KalmanPostFitQc.cpp`, the
  engine's observer `RealTimeEngine::observePostFitScreen_` (`RealTimeEngineEstimate.cpp`), the replay's writer
  (`ApplicationConsumerReplay.cpp`), `AmbiguityResolver::notePostFitScreenRelease`; tests
  `tests/test_postfit_screen_trace.cpp`.
- **run dirs:** to come (`D:\GnssProcessorSupport\runs_gps\_rap_ups*`).
- **source:** the managing session's order of 2026-12-04 22:38 (item B), go of 23:16.

**Outcome.** Pre-registered and built, not yet run. The screen is `KalmanFilter::validatePostFitResiduals`, shared by
post-processing and the consumer replay; it peels the worst row above 6.0 one pass at a time. Its phase events
already reach `rt_engine.log` (both edges); its code exclusions were silent, visible only as an empty code residual in
`closed_loop_sat_trace.csv`. The observability key writes one row per exclusion, phase action and re-admission, with
the statistic each action answered, and the run of epochs a code row stayed out. With every key at its default the
output is byte-identical; identity and the count are to be read on the reference starts.

## 1. What the screen does

- Statistic: s_i = r_i / sqrt((R - H P+ H^T)_ii), the post-fit residual over its post-fit sigma. The worst row above
  `filter.postfit_residual_threshold` is acted on, the update solved again, until no row exceeds the bound (the
  Baarda w-test gate replaces s_i when `enableDataSnooping()` is on; off in the reference).
- A code row is left out of the epoch's update (`excluded_measurements`, which belongs to the epoch's measurement):
  every code row is re-tested at the next epoch. The decoupling edge is one epoch long; the re-coupling edge is the
  first later committed update that carries the row again.
- A phase row is reset (identification, worst-row, coherent pivot, non-pivot multi-band slip rules), floored or left
  out (sub-cycle floor, held left out); `PostFitEventLog` already writes those lines.
- Above `filter.postfit_bad_share` of the epoch's rows acted on, the complete-reset backstop resets the covariance.
- A held satellite reset by the screen leaves the held set without a release event of the hold machinery.

## 2. The bound in its own scale

Under the filter's model s_i is N(0, 1) and P(|s| > 6) = 2e-9 per row; at 20 rows and 2,880 epochs a day the false
rate is about 1e-4 a day per receiver. The screen therefore fires on model mismatch (time-correlated code multipath,
low-S2W C2W excursions, an over-confident float), and its firing rate measures the stochastic model. A sigma too small
by a factor k makes 6.0 a gate of 6/k on the true scale.

## 3. The build

1. Keys `filter.postfit_residual_threshold` (default 6.0, range (0, 1000]) and `filter.postfit_bad_share` (default
   0.5, range (0, 1]); a value other than the default logs a SOLVE-AFFECTING warning. Ledger rows PARAM.
2. Key `filter.trace_postfit_screen` (default false, ledger TRACE). Armed:
   - the filter records one row per action: code excluded (rule `worst-row` or `w-test`), phase reset or excluded
     (the `PostFitEventLog` rule name, one row per signal), Huber inflation, complete reset;
   - the engine closes each epoch through `PostFitScreenLedger`: the streak of each code exclusion, and one
     `code_readmitted` row (rule `re-test`, the committed statistic, the run's length) when a pending row is carried
     again; a row absent from the update stays pending;
   - the held flag from the resolver's held set; a phase reset of a held satellite (once per satellite and epoch)
     counts on `AmbiguityResolver::postFitScreenReleaseCount` and writes `Hold release by the post-fit screen` to
     `rt_engine.log`; the held memory is left as it is;
   - the consumer replay writes `logs/closed_loop_postfit_screen.csv`
     (`week,tow,sat,sig,action,rule,sres,residual_m,sigma_m,held,streak`);
   - at the engine's run end: the filter's QC counter block (`formatKalmanQcCounters`), the trace's counts and the
     hold releases by kind (hold-release test, partner refloat, post-fit screen).
3. Off: no file, no line, no state; the screen's arithmetic is untouched in both states.

## 4. Pre-registered expectations (before the runs)

Read from disk on the 85 starts of the reference row `agu3_r9` (`runs_gps/_rap_agu3_r9_<doy>_<site>`):

- **Phase rows.** The `rt_engine.log` lines of the 85 starts name 38 phase rows reset (22 lines, 8 starts:
  identification 32, worst-row 4, coherent pivot 1, worst-row correlated 1) and none left out; 145 bake carries 11 of
  the lines. Expected: `phase_reset` rows equal to those, by start, satellite, signal and rule, exactly;
  `phase_excluded` 0.
- **Code rows.** Rows whose code residual is empty beside a present phase residual in `closed_loop_sat_trace.csv`:
  76 (C1C 62, C2W 13, one unlabelled), the upper bound of the screen's code exclusions (the gross-row test and other
  removals also empty the column). Expected: `code_excluded` between 36 and 76; WUH2 G04 C1C on days 143 and 144
  (18 consecutive epochs each, minutes 229.0 to 237.5 and 225.0 to 233.5) among them, so the largest streak is 18
  epochs, over the design note's 10-epoch mark of a persistent defect; every exclusion paired by a `code_readmitted`
  row or counted as still out at the end.
- **Complete resets:** 0. **Huber rows:** 0 (Huber off in the reference).
- **Hold releases by the screen:** at most the identification resets of held satellites; between 0 and 10.
- **Identity:** with every key at its default, every existing output of five starts and one simulator receiver
  identical to the engine of record; with the trace key on, every output except the new file and the run-end lines
  identical.

The threshold moves only on a row graded against the reference user (E26) with the census; this card changes nothing.
