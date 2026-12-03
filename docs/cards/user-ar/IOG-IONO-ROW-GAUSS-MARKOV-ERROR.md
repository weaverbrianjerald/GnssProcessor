# IOG: the plane ionosphere row's error at the user as a Gauss-Markov state

**STATUS**

- **id:** IOG
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-02 at the managing session's order of 21:05, which chose form 4 of card IOS
  section 9. Each satellite's plane correction error at the user is carried as a first-order Gauss-Markov state, with
  its correlation time estimated in the run from the sites' plane residuals. Step 1 (the model and its unit cases, no
  key, no call site) is built:
  - the engine equals the offline reader on the correlation time (synthetic set) and on a mirrored pass (day 145,
    G15 against G24, 43 epochs) to 1e-12 m;
  - pass starts and ends are counted by cause.
  Steps 2 to 4 (key, call site, run-end counter, arms) wait for the integration tip.
- **dates:** 2026-12-02 (pre-registration; step 1).
- **knobs / posture:** none yet; step 2 adds its own key, default off, ledger row UNVALIDATED.
- **code:** branch `user/iono-sigma-2026-12-02`: `realtime/NetworkIonoRowError` (`IonoCorrelationTime`,
  `IonoRowPasses`, `IonoRowErrorModel`, `ionoRowErrorTransition`), suite `NetworkIonoRowError`. Readers in
  `D:\GnssProcessorSupport\gates\iono_sigma\` (`ios_forms.py`, `unit_case_gm.py`).
- **run dirs:** none yet (step 4: the gps-user worker's WTZZ00DEU plane arms).
- **source:** card [IOS](IOS-NETWORK-IONOSPHERE-SAME-EPOCH-SIGMA.md) sections 8 and 9; the managing session's
  orders of 2026-12-02 19:05 and 21:05.

**Outcome.** Open. Card IOS showed that the plane's ionosphere rows are right for one row but wrong as a sequence:
re-applied every 30 s, they state 0.54 cm after 30 minutes against a true error near 4 cm. Carried as a first-order
Gauss-Markov error with its correlation time from the run, the same rows were calibrated over passes offline (RMS z
0.95 at 30 minutes) and kept 3.8 cm against 5.2 for the level applied once. This card builds that form in the
engine. Step 1, the model and its unit cases, equals the offline reader; the key, the call site and the grade on
the WTZZ00DEU arms follow.

> Results are appended TO THIS FILE, below the text.

## 1. The order and its decisions

The managing session's order of 21:05 (card IOS section 9 accepted as read):
- **Correlation time as estimated, no margin factor.** A factor would be a hand constant, the calibration holds
  without it, and a long estimate only costs information.
- **No row after a pass's first until the run has a correlation time.**
- **The change test is dropped,** for the reason in card IOS section 9.4: its chi-square null is wrong for the
  innovations.
- **The state's variance from the pass's running RMS sigma.**
- **The state form through `StateManager`** (keys through `StateKeySchema`) is preferred; measurement differencing
  only if clearly simpler and shown equal on the offline filter.
- **A change of reference and a return restart the state,** an event at both edges, counted.
- **Its own key,** default off, ledger row UNVALIDATED, byte-identical when off. The run-end counter of card IOS
  section 8.4 item 1 rides in the same commit series.

Sequence:
1. The model as a new file with its unit cases, one of them "engine equals offline" on a short mirrored pass. No key,
   no call site.
2. From the integration tip (gps-user's branch with be33831 and the pivot anchor, merged with the build gains): the
   key, one call site in `NetworkIonoConstraint.cpp`, the counter. Debug compile check and the unit cases only.
3. The branch to the gps-user worker, which merges it and builds the one engine.
4. On its WTZZ00DEU plane arms: engine equals offline, and the grade over passes (stated sd against WTZR00DEU's
   truth at 10, 20 and 30 minutes).

## 2. Design

- **Scope:** the plane form only. Its residuals feed the correlation time; the pair form has none, and its errors are
  0.2 to 0.6 cm (card IOS section 6.3).
- **State form, not measurement differencing.**
  - Differencing would apply z_k - phi z_(k-1) with the matching covariance. It needs the previous epoch's row and
    its covariance with the state. It also has to restart at every change of reference, return and row-reference
    change of the engine's rows, which compares rows against the highest active satellite rather than the plane
    reference.
  - The state form carries e per satellite. A row x_s - x_r = c_s - c_r gains +1 on e_s and -1 on e_r, where the
    plane reference's e is zero by construction. The state's birth, propagation and pruning are the existing pattern
    of the phase-colour family (233a08c), in the one owner.
  - Differencing is not simpler, so it is not built.
- **The model (step 1)** is a plain value-type file with no engine state:
  - `IonoCorrelationTime`, the causal estimate of one constellation: lag 10 min, window 60 min, 200 pairs, rho
    clipped to [0.01, 0.999];
  - `IonoRowPasses`, the passes of one constellation: starts by cause (first, return, reference change), ends by cause
    (left, reference change), and each row's step (birth variance s_0^2, phi, q = sbar^2 (1 - phi^2), the running RMS
    sigma, apply or withhold);
  - `IonoRowErrorModel`, both per constellation, with its run-end line.
  - A pass continues only from the constellation's previous row epoch. The transition uses the time since the
    satellite's last row.

## 3. Step 1: the model and its unit cases (2026-12-02, night)

Suite `NetworkIonoRowError` (`tests/test_network_iono_row_error.cpp`). Expected values come from
`gates/iono_sigma/unit_case_gm.py` (`unit_case_gm.txt`), which runs `ios_forms.py`'s own routines.
- **Transition numbers.**
- **Correlation time equals the offline routine.** On a synthetic set (3 sites by 2 satellites, 160 epochs, one series
  missing for 5 epochs): no estimate at 198 pairs; then 6 epochs checked, from the first estimate through the gap to
  the full window, equal to 1e-9 relative with the same pair counts.
- **Engine equals offline on a mirrored pass.** Day 145, G15 against G24, 43 epochs of S1 rows with the offline
  causal tau. The passes' steps drive a two-state filter (level, error). Its estimate and sd equal `gm_filter` of
  `ios_forms.py` at every epoch to 1e-12 m, also with no tau at epochs 1 to 3 (rows withheld, state not propagated).
- **Events at both edges.** First rows, a satellite leaving and returning (its index and running sigma restart), a
  change of the plane reference (every open pass ends and restarts; a satellite new to the run counts as a first),
  and a skipped constellation epoch.
- **The model composes the estimate and the passes,** with its run-end line.

Debug build of `gnss_tests` in the worktree (run gate, 2 slots): 11 of 11 cases in `NetworkIonoRowError` and
`NetworkIonoSameEpoch` pass (`gates/iono_sigma/build/unit3.txt`). No key, no call site, no Release build, no run;
nothing merged or pushed.
