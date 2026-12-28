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
  Step 2 (2026-12-03, section 4) is built on the merge round's tip: the key
  `network.closed_loop.iono_file_error_state` (off), the model's one call site in `NetworkIonoConstraint`, a
  `StateManager` family "iono row error" and the run-end expected counts; 44 of 44 named Debug cases pass.
  Step 4 (section 5), on the gps-user worker's WTZZ00DEU plane arms:
  - the engine equals the offline reader on every step and correlation time of the five days;
  - at the user, the error state is better calibrated before the first hold but less accurate (median 3.27 against
    1.35 cm, between satellites), and time to 10 cm is worse on all five days (by 2.5 to 21.5 min), with no held
    integer different.
  Not armed. Section 6 (third engine, cdc462dc4c08bad0) builds both repairs:
  - the correlation time is primed from the network file's preceding hour, and the frame is kept across a change of
    the plane reference, which is now held while it qualifies;
  - the engine equals the offline reader on arms a (error state) and b (with the pivot anchor), and no held integer
    differs;
  - arm a: 34.0 min to 10 cm (22.0 without the key) and settled 1.87 cm;
  - arm b: 61.0 min, not calibrated against the pivot, with a screen that still refuses too much.
  Section 7, the shared engine (5b89e4b7554a599c, the screen's remedy):
  - the anchor holds on 325 to 353 of 360 epochs, and no integer differs at the same epoch or across epochs;
  - arm b reaches 10 cm in a median of 58.0 min and is not calibrated against the pivot;
  - the bar is not met, and nothing further is built. Accepted by the managing session as a clean negative (12-03
    16:55): not armed; open notes in section 7.2.
- **dates:** 2026-12-02 (pre-registration; step 1); 2026-12-03 (steps 2 and 4; the repairs, section 6; the shared engine,
  section 7).
- **knobs / posture:** `network.closed_loop.iono_file_error_state` (default false, ledger row UNVALIDATED).
- **code:** branch `user/iono-row-gm-r2-2026-12-03` (the repairs and sections 5 to 7, on gps-user's ea89a3b; merged into
  `user/gps-l5-2026-12-02` at 9b21b1b) after `user/iono-row-gm-2026-12-03` (from `int/2026-12-01` at 85488fe; step 1 first built on
  `user/iono-sigma-2026-12-02`): `realtime/NetworkIonoRowError` (`IonoCorrelationTime`,
  `IonoRowPasses`, `IonoRowErrorModel`, `ionoRowErrorTransition`), suites `NetworkIonoRowError` and `IonoRowErrorWiring`;
  `StateManagerIonoRowError.cpp`. Readers in
  `D:\GnssProcessorSupport\gates\iono_sigma\` (`ios_forms.py`, `unit_case_gm.py`).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_iowg_<doy>_wtzz` (days 143 to 147, the error state on) against
  `_rap_iowe_<doy>_wtzz`; after the repairs `_rap_iogr_<doy>_wtzz` (arm a) and `_rap_iogp_<doy>_wtzz` (arm b, with
  the pivot anchor); keys-off pair `_rap_iogo_143_wtzz` / `_rap_iogd_143_wtzz`.
- **source:** card [IOS](IOS-NETWORK-IONOSPHERE-SAME-EPOCH-SIGMA.md) sections 8 and 9; the managing session's
  orders of 2026-12-02 19:05 and 21:05.

**Outcome.** Open (the managing session closes it). The plane rows' error is carried as a first-order Gauss-Markov
state per satellite pass, with its correlation time estimated in the run (primed from the network file's preceding
hour) and the plane reference held. It is built default off under `network.closed_loop.iono_file_error_state`, equals
its offline design on every arm, holds every integer, and is not armed. With an honest noise model, the plane rows from
stations 160 to 450 km away give WTZZ00DEU no measurable gain over no rows. Paired against the control, time to 10 cm
moves -5.5, -1.0, +7.5, -2.0 and -5.5 min alone, and -35, -1.5, +8, +25.5 and -1.5 min with the pivot anchor. The 22
minutes of the earlier rows came with a stated uncertainty about six times too small. Two notes stay open (section
7.2).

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

## 4. Step 2: the key, the call site and the run-end counter (2026-12-03)

Branch `user/iono-row-gm-2026-12-03`, from the merge round's tip `int/2026-12-01` at 85488fe (named by the
integration session, 12:55), with card IOS sections 8 and 9 and step 1 carried over.
- **The key:** `network.closed_loop.iono_file_error_state` (default false). The loader refuses it without
  `iono_file_combine` plane and `iono_file_sigma_form` epoch. Its ledger row is UNVALIDATED; the configuration dump is
  regenerated.
- **The model's one call site** is in `NetworkIonoConstraint.cpp` (`stepRowError_`, called from `decide` after the
  rows are formed and before they are counted):
  - every constellation of the epoch steps, with its sites' plane residuals (now returned by the plane fit) and the
    satellites whose corrections enter its rows: each row satellite and the row reference, which is the highest
    active satellite or the anchored pivot. The plane reference is excluded; its correction is zero by construction;
  - a row the model does not apply is withheld: after its pass's first, before the run has a correlation time;
  - the steps go to the engine in `IonoFileDecision::row_error`.
- **The state:** a new `StateManager` family, "iono row error" (label `IOERR:`, keyed by the bare satellite). It has
  no snapshot tag, no Q rule (the general predict leaves it unchanged) and is born by the caller. Its methods are in
  `StateManagerIonoRowError.cpp`: birth (an existing state is removed, the new one starts at 0 and the given
  variance, uncorrelated), one Gauss-Markov step (value, covariance row and column times phi, plus q on the
  variance), and a prune of the satellites whose pass ended.
- **The engine** (`RealTimeEngine::applyNetworkIonoFile_`), after the refloats and before the rows:
  - it prunes the states of satellites without a step and births at each start (or for a state missing without a
    start, at the running sigma's square);
  - it propagates the continuing states;
  - it reads the indices again, since births and prunes move them;
  - the rows (`ionoFileRowSystem` with error columns) gain +1 on e_s and -1 on e_r, the residual subtracts them, and
    the covariance is 1e-8 m^2 times the identity, the offline filter's floor.
  - In the measure-only form the model steps and writes its trace columns, and no state is made.
- **The run-end counter** (card IOS section 8.4, item 1). In the same-epoch form the line "applied beyond 2 / 3 sigma"
  is followed by the count expected under each row's own t(nu). Under the key, the model's line follows: passes
  started and ended by cause, rows applied and withheld, epochs with and without a correlation time, and the last
  correlation time.
- **The trace.** Under the key, `logs/iono_file_trace.csv` gains `tau_s,err_step,err_k,err_start,err_phi,err_q_m2,
  err_sbar_m,err_apply` for the engine-equals-offline check of step 4. The start code is 0 none, 1 first, 2 return,
  3 reference change.
- **Off.** Every path is gated on the key, so the products and the trace are unchanged. Two log texts change:
  - the run-start table "state families as armed" gains the family's line on every run;
  - in the same-epoch form, the run-end line gains its expected counts (log text only).
- **Known limits:**
  - before the first correlation time of a run, the run-end count "applied beyond" still counts a withheld row as
    applied;
  - a layout that holds the family cannot write a real-time state snapshot (the writer warns once and skips, as for
    any unserialized family).

Unit cases, Debug build of the named tests in the worktree (`wt_build.ps1 -TestFiles`, run gate 2 slots): 44 of 44
in 9 suites pass (`gates/iono_sigma/build_iog/unit1.txt`). The new suite `IonoRowErrorWiring`
(`tests/test_iono_row_error_wiring.cpp`) covers:
- the family's row;
- `StateManager` birth, step, re-birth and prune;
- the row system with error columns against the system without;
- the plane residuals: one per site, summing to zero, their sum of squares over nu the spread squared;
- the owner: the plane reference without a step, the first rows applied, the next epoch's rows withheld before a
  correlation time, and the run-end line;
- off: no step.

The suites run beside it: `NetworkIonoRowError`, `NetworkIonoSameEpoch`, `IonoPivotAnchor`, `StateFamilyTest`,
`StateManagerFamiliesTest`, `ConfigMemberDump`, `UserPhaseColour`, `UserPhaseColourNetwork`. No Release engine was
built and no run was made; nothing was merged or pushed.

## 5. Step 4: the WTZZ00DEU plane arms (2026-12-03)

The gps-user worker's arms `D:/GnssProcessorSupport/runs_gps/_rap_iowg_<doy>_wtzz`, days 143 to 147, 03:00 to 06:00, all
exit 0:
- **What they are:** each is `_rap_iowe_<doy>_wtzz` (plane, same-epoch sigma) with the key and
  `files.enable_product_parse_cache` added.
- **Engine:** `gnss_processor_gl5u1203c.exe` (sha256[:16] 88a5c8cd7de13ea7), branch `user/gps-l5-2026-12-02` at 978c2d7,
  with 55b0a97 merged (9725d1e).
- **Keys off:** the worker found `_rap_iowq_143_wtzz` on that engine byte-identical to `_rap_iowe_143_wtzz`, and the same
  for a pair copy and a truth-bed copy.

Readers `ios_iog_check.py` (`iog_check.txt`) and `ios_iog_grade.py` (`iog_grade.txt`), in the readers' folder.

### 5.1 The engine equals the offline reader

Every epoch of the five traces was mirrored from the network links:
- **The corrections:** 6,655 refitted, within 5e-6 m.
- **The correlation time:** formed from the run's own epochs. It exists at the same epochs in both (1,582 epochs, none in
  one only) and agrees within 5e-4 s, the trace's precision.
- **The passes:** rebuilt from the engine's membership and plane reference. Over 5,531 steps, k, the start cause and the
  apply flag never differ. phi agrees within 5e-10; the running sigma within 5e-5 m and q within 0.6 % relative, both
  limited by the trace's 1e-4 m print of `sigma_m`.

### 5.2 The run-end lines

| Day | Passes started (first / return / reference change) | Rows applied / withheld before tau | Epochs without tau | Applied beyond 2 / 3 against expected |
|---|---|---|---|---|
| 143 | 14 (9 / 1 / 4) | 953 / 98 | 52 (26 min) | 93 / 50 against 139.8 / 44.9 |
| 144 | 26 (9 / 1 / 16) | 957 / 127 | 52 (26 min) | 45 / 13 against 145.1 / 47.1 |
| 145 | 30 (9 / 0 / 21) | 980 / 122 | 55 (27.5 min) | 112 / 51 against 160.3 / 58.8 |
| 146 | 27 (9 / 0 / 18) | 1,064 / 97 | 30 (15 min) | 29 / 12 against 147.2 / 47.2 |
| 147 | 17 (9 / 0 / 8) | 1,066 / 67 | 29 (14.5 min) | 22 / 0 against 147.4 / 47.2 |

Beyond 3, days 143 and 145 sit at their expected count. On day 145 the excess is G29: 46 of its 71 rows beyond 2 are
also beyond 3, the dawn block of card IOS section 8.

### 5.3 The user against WTZR00DEU over passes

The user's slant state x_s and its stated sd come from the trace, before the epoch's rows. The user's error is
u_s = x_s - (I_s - I_p), with p the user's pivot (zero variance) and I WTZR00DEU's network slant. There is one value per
error-state pass at 10, 20 and 30 minutes into it, read from both arms at the same epoch and satellite.

- **Against the pivot, both arms fail.** RMS z is 5.2 to 6.8.
  - The cause is a part common to every satellite against the pivot: the median over epochs of the epoch's median u is
    6.7 to 7.5 cm with the error state on and 1.3 to 2.8 cm off (days 143 to 145), and 16 to 17 cm in both on days 146
    and 147.
  - That common level is free in rows that leave the pivot out (card GL5U2; `iono_file_pivot_anchor` was off in both
    arms). The error state's weaker rows let it grow on days 143 to 145.
- **Centred on the epoch** (the between-satellite part the network rows are about):

  | | Error state on: RMS z / beyond 3 / median abs. u / median sd | Off |
  |---|---|---|
  | 10 min (78 passes) | 1.76 / 7.7 % / 1.08 cm / 2.00 cm | 2.95 / 7.7 % / 0.63 cm / 1.53 cm |
  | 20 min (44) | 1.84 / 9.1 % / 0.51 cm / 1.46 cm | 2.29 / 6.8 % / 0.43 cm / 1.08 cm |
  | 30 min (31) | 1.37 / 6.5 % / 0.39 cm / 1.38 cm | 1.27 / 3.2 % / 0.34 cm / 0.66 cm |
  | Before the first hold | 2.27 / 14.1 % / 3.27 cm / 3.15 cm | 3.57 / 13.0 % / 1.35 cm / 2.67 cm |
  | After the first hold | 0.78 / 1.3 % / 0.22 cm / 0.72 cm | 0.98 / 1.2 % / 0.29 cm / 0.65 cm |

  Before the first hold, the error state's stated sd is closer to its errors, and its errors are larger. After the
  first hold the two are alike. Day 145 carries most of the excess in both arms (RMS z 2.91 on, 4.93 off).
- **The position** (the worker's readings, control `agu3_rpbx_<doy>_wtzz`):
  - Time to 10 cm is 40.5, 24.5, 77.5, 32.5 and 33.0 min, against 19.0, 22.0, 70.0, 17.5 and 30.5 without the key.
    That is worse on every day, by 2.5 to 21.5 min.
  - The first hold is later on four of the five days.
  - No held integer differs from the control.

### 5.4 Reading and proposal (the arming decision is the managing session's)

The form is built and equals the offline reader. It does what card IOS section 9 measured: the rows' stated
information falls to what their errors carry. At this user that costs accuracy before the first hold, and with it
time to 10 cm. Not armed. Two parts of the build lose information that card IOS's offline comparison did not lose,
and both are fixable without a number from another day:
1. **A correlation time from the run's start.** The engine estimates tau only from its own epochs, so for the first 15
   to 27 minutes of each 3-h user run no row after a pass's first is applied (67 to 127 rows a run). The network file
   holds the preceding hour of the same network run. The estimator can be primed from the file's own residuals for
   [start - 1 h, start). That is data of the run, not of another day.
2. **A plane-reference change that re-expresses the states rather than restarting them.** The plane reference changed 4
   to 21 times in 3 h. Each change ends every pass, re-births each error state at a fresh variance and drops its
   correlation with the past, which treats a persistent error as new. Over the same sites a correction against r' is
   the correction against r less the r' correction, so the states transform as e'_s = e_s - e_r'. Exact when the
   site sets agree; otherwise a restart, counted. A plane reference held while it still qualifies would remove most
   changes.

Then the same five arms again. Bar: time to 10 cm and held integers against `_rap_iowe`, and the grade of section 5.3.
Separately, the common level against the pivot (5.3, first item) is card GL5U2's `iono_file_pivot_anchor`; the error
state and the anchor have not been run together.

## 6. The two repairs and the third engine's arms (2026-12-03, afternoon)

The managing session's order of 14:57 approved both repairs of section 5.4 and set the bar. Arm b (the error state
with the pivot anchor) is the posture put to the author if it is calibrated against the pivot and centred, and reaches
10 cm in at most the over-confident form's 22 min. Otherwise the table is reported and nothing further is built. The
work stops on one differing integer.

### 6.1 What was built

The work is on branch `user/iono-row-gm-r2-2026-12-03`: commits d48917c (section 5) and eabb1a2 (the repairs) on
gps-user's ea89a3b (its weighted screen). Both repairs act under the key only.
- **Repair 1, a correlation time from the start.** At the first epoch the estimate is primed from the network file's own
  residuals over [start - 1 h, start): every satellite with a link at a listed receiver, with its elevation the mean
  over them, goes through the plane form with pools of its own (`NetworkIonoConstraint::primeRowError`,
  `NetworkIonoFile::epochsBetween`). A file holding less than the window primes what it holds; the epochs are counted.
- **Repair 2, a change of the plane reference.**
  - The states are kept in a frame: the frame satellite's error is zero by construction. A row is a difference of two
    corrections of one frame, so the reference cancels, and over equal site sets c'_s = c_s - c_r'.
  - At a change to r' that has an open pass, each satellite whose site set equals its own last one and r''s carries
    its pass; any other restarts, counted. A new reference without an error state restarts every pass with it as the
    frame, counted.
  - The new reference keeps its state, with its running sigma frozen while it is the reference.
  - The plane reference is held while it is offered and usable at six sites or more.
- **Unit cases (suite `IonoRowErrorRepairs`):**
  - the primed estimate equals the offline reader (`unit_case_prime.py`), and a ten-epoch file gives none;
  - the held reference;
  - across a change with equal site sets, the filter's estimate and covariance equal a filter that never changed
    reference, to 1e-12;
  - the site restart and the new frame, each counted.
- **Builds and identity:**
  - Debug named tests: 62 of 62 in 12 suites.
  - One Release engine, built the default way: `gnss_processor_iog2.exe`, sha256[:16] cdc462dc4c08bad0.
  - Keys off, it is byte-identical to gps-user's second engine `gnss_processor_gl5u1203d.exe` on `_rap_iogo_143_wtzz`
    against `_rap_iogd_143_wtzz`, on four traces (closed loop, closed-loop satellites, iono file, replay hourly).

### 6.2 The arms

The arms are `_rap_iogr_<doy>_wtzz` (arm a, the error state) and `_rap_iogp_<doy>_wtzz` (arm b, with
`iono_file_pivot_anchor`). Both are copies of `_rap_iowe_<doy>_wtzz` with `files.enable_product_parse_cache`, days 143
to 147, all exit 0. Readers: `ios_iog2_check.py` (`iog2_check_iogr.txt`, `iog2_check_iogp_em.txt`) and
`ios_iog2_grade.py` (`iog2_grade.txt`). Held integers come from gps-user's `runs_gps/_user/dfg/g2_integrity.py`.

- **Held integers:** none differs from the control on any day in either arm (differ 0 on 803 to 2,671 link-epochs
  held in both).
- **The engine equals the offline reader on both arms.**
  - Priming: 120 network-file epochs a day, equal in both.
  - The correlation time: equal at all 360 epochs, within 5e-4 s.
  - The steps: k, start and apply never differ; phi agrees within 5e-10. For arm b the satellites of the rows come
    from the engine's steps, since the screen's refusals are not in the trace.
  - Reference changes and new frames: equal counts.
- **Repair 1 works.** The correlation time exists from the first epoch on every day (14.9 to 49.0 min there), and no row
  is withheld (67 to 127 a run before).
- **Repair 2's held reference removes most changes:** one or two a run, against 4 to 21. Every change on the data was
  a new-frame restart (the new reference had no error state); the carry path never fired, and no restart came from
  differing site sets.

| | First hold, min (median) | Time to 10 cm, min, days 143 to 147 | Median | Settled, cm |
|---|---|---|---|---|
| Control `agu3_rpbx` | 89.0 | 46.0, 25.5, 70.0, 36.5, 59.5 | 46.0 | 2.61 |
| Without the key `iowe` | 71.0 | 19.0, 22.0, 70.0, 17.5, 30.5 | 22.0 | 2.00 |
| Arm a | 82.0 | 25.5, 24.5, 77.5, 34.5, 34.0 | 34.0 | 1.87 |
| Arm b (preliminary) | 103.0 | 14.5, 17.5, 78.0, 63.5, 61.0 | 61.0 | 2.27 |

The definitions are those of the gps-user worker and the managing session, reproduced on `iowe` and `iowg` ten of ten:
- time to 10 cm: the first epoch from which the 3D error stays under 10 cm for 10 minutes;
- settled: the median over the days of each day's median 3D error from minute 60.

The section 5.3 table, one value per error-state pass, paired with `iowe` at the same epoch and satellite:

| | Arm a | Without the key (a's points) | Arm b | Without the key (b's points) |
|---|---|---|---|---|
| Against the pivot, 10 / 20 / 30 min, RMS z | 5.39 / 5.83 / 6.50 | 4.26 / 4.18 / 4.73 | 3.85 / 4.32 / 4.77 | 4.99 / 4.59 / 5.79 |
| Common level against the pivot, cm by day | 9.7, 10.7, 7.9, 15.6, 14.3 | 1.3, 1.3, 2.8, 17.0, 16.7 | 3.2, 9.3, 7.7, 1.4, 8.3 | (same) |
| Centred, 10 / 20 / 30 min, RMS z | 1.52 / 1.43 / 1.54 | 2.23 / 1.00 / 1.11 | 1.39 / 1.58 / 1.76 | 1.23 / 1.04 / 1.21 |
| Centred, before the first hold: RMS z, median abs. u | 2.08, 4.49 cm | 2.05, 1.10 cm | 2.16, 3.10 cm | 1.50, 0.95 cm |
| Centred, after the first hold: RMS z, median abs. u | 0.83, 0.21 cm | 0.89, 0.21 cm | 0.71, 0.15 cm | 0.82, 0.15 cm |

The anchor's refusals in arm b, by class (run-end lines, 360 epochs a day):

| Day | Anchored epochs | Pivot refused | Too few values | Other satellites refused (satellite-epochs / refusals) |
|---|---|---|---|---|
| 143 | 295 | 8 | 45 | 313 / 16 |
| 144 | 197 | 68 | 83 | 314 / 2 |
| 145 | 180 | 30 | 137 | 246 / 14 |
| 146 | 284 | 30 | 39 | 396 / 18 |
| 147 | 254 | 84 | 10 | 219 / 10 |

### 6.3 Reading

- **The rule is not met.** Arm b is not calibrated against the pivot (RMS z 3.9 to 4.8) and reaches 10 cm in a median
  of 61.0 min, against the bar of 22. As ordered, nothing further is built. Arm b is preliminary: the anchor's screen
  refuses the pivot on 8 to 84 epochs a day, finds too few values on 10 to 137, and refuses other satellites on 219 to
  396 satellite-epochs. The shared next engine carries the screen's remedy, and arms a and b are rerun there.
- **Arm a, the noise form on its own.**
  - It holds the integers and settles at 1.87 cm, against 2.00 without the key.
  - Time to 10 cm (median 34.0 min) did not recover with the repairs (33.0 in section 5). The losses of section 5.4 are
    gone (no row withheld, one or two reference events a run), so they were not the cause of the lost time.
  - Before the first hold the user's between-satellite error is larger with the key (median 4.49 against 1.10 cm). The
    rows' honest weight leaves the user's states to code early on.
  - After the first hold the two arms are alike, and both are calibrated (RMS z 0.83 and 0.89).
- **One modelling observation, measured offline (not built).** At one epoch, the level errors of different satellites'
  corrections correlate at 0.31 (days 143 to 147, 71,110 pairs, `forms_rows.pkl`). Each correction is against the plane
  reference and shares its error. Per-satellite independent states overstate the variance of a between-satellite row:
  the epoch's common part takes the errors' RMS from 5.10 to 3.84 cm. That is one reason the honest form weighs the
  rows lighter than their between-satellite accuracy warrants.

### 6.4 The stop rule on day 147, and the arms against the error state before the repairs (2026-12-03, 16:39 order)

The managing session asked whether the first hold at 6.0 min on day 147, in both arms, is a wrong integer. That reading
of section 6.2's "no held integer differs" compares only link-epochs held in both runs at the same epoch, and the
control first holds at 80.0 min. Reader `ios_iog_hold147.py` (`hold147.txt`) compares across epochs instead.
- **The first hold is one link, G12-G13.** Its integer equals the one the control holds at 80.0 min, the arm without
  the key at 64.0 and `iowg` at 74.0: D = 0.000 on L1C and L2W (0.004 against `iowe`). No integer differs. One link
  constrains little of the position, which is why the hold at minute 6 does not bring the position in.
- **The correlation time then:** 22.3 min at the first epoch (primed) and 21.1 min at the hold.
- **The user's errors against WTZR00DEU at minute 6** (against the pivot G25):
  - arm a: -17 to -28 cm on every satellite, a common level;
  - arm b: -3 to -13 cm;
  - G13 has no truth there (no integer link at WTZR00DEU).
- **Time to 10 cm on day 147, arm a.** Under 10 cm from 34.0 to 47.5 min, 10.0 to 10.9 cm from 48.0 to 53.5 min, then
  under. The 10-minute rule of 6.2 gives 34.0; a rule that asks for the error to stay under gives 54.0, the managing
  session's reading (median 40.5 against 34.0). Both are above 22.

Arm a against `iowg`, reader `ios_iog_vs_iowg.py` (`iog_vs_iowg.txt`), each run's own pass samples:

| | `iowg` (before the repairs) | Arm a `iogr` |
|---|---|---|
| Rows applied in the first 30 min, by day | 25, 32, 22, 122, 97 (of 123 to 219 steps) | 161, 190, 175, 219, 164 (all steps) |
| Passes restarted / carried at reference changes | 4 to 21 restarts a run | 1 or 2 new frames a run, 0 carried |
| Common level against the pivot, cm by day | 6.7, 7.5, 7.2, 16.6, 16.2 | 9.7, 10.7, 7.9, 15.6, 14.3 |
| Against the pivot, before / after the first hold: RMS z, median abs. u | 5.22, 12.53 cm / 7.22, 2.75 cm | 3.50, 10.08 cm / 7.18, 6.44 cm |
| Centred, before / after: RMS z, median abs. u | 2.27, 3.27 cm / 0.78, 0.22 cm | 2.08, 4.49 cm / 0.83, 0.21 cm |

**Why the repairs did not shorten the time to 10 cm.** The repairs gave arm a every row from the first epoch: 161 to
219 rows in the first 30 minutes against 22 to 122. Its between-satellite part is not better before the first hold
(centred median 4.49 against 3.27 cm), and its common level against the pivot is larger on days 143 to 145 (7.9 to
10.7 cm against 6.7 to 7.5). The rows leave the pivot out (card GL5U2), so their level against it is free. With honest
weights on the rows, the network holds the satellites' levels against one another loosely, and the common shift
against the frozen pivot wanders. That shift sits in every satellite's slant and is what the position feels before
the integers hold. Without the key the rows over-state their precision, but they pin the levels together, and the
common level stays at 1.3 to 2.8 cm on those days (section 6.2). The piece that constrains the common level is the
pivot anchor. Where its screen let it work (arm b, days 143 and 146, common level 3.2 and 1.4 cm), the time to 10 cm
was 14.5 min on day 143. On the other days the screen's refusals left it off. The noise form is therefore read
together with the anchor on the shared engine, whose screen carries the remedy.

## 7. Arms a and b on the shared engine (2026-12-03, evening)

The managing session's order of 15:44 called for arms a and b again on the shared engine. That engine is
`gnss_processor_gl5u1203e.exe` (sha256[:16] 5b89e4b7554a599c), a default build of `user/gps-l5-2026-12-02` at ea10891:
eabb1a2 merged (9b21b1b) plus gps-user's screen for the pivot anchor (generalized least squares, covariance by state
class, pooled scale floored at 1). The arms are `_rap_iogs_<doy>_wtzz` (a) and `_rap_iogt_<doy>_wtzz` (b), made as in
section 6.2, days 143 to 147, all exit 0. Readers: `ios_iog_cross_epoch.py` (`cross_iogs.txt`, `cross_iogt.txt`),
`ios_iog2_check.py` (`iog2_check_iogt_em.txt`) and `ios_iog2_grade.py` (`iog2_grade_iogs.txt`).

- **Held integers:** none differs.
  - At the same epoch against the control (`g2_integrity.py`): differ 0 on every day and arm.
  - Across epochs (each link at the first epoch the arm holds it, against the reference's first hold of it), against
    the control and the arm without the key: differ 0 on 19 to 41 links a day. No held link changes its integer while
    held. The third engine's arm a passes the same check.
- **Arm a is byte-identical to the third engine's arm a** on every day (closed loop, iono file and closed-loop
  satellite traces): the screen acts only with the anchor. Section 6's reading of arm a stands.
- **Arm b: the engine equals the offline reader** (priming 120 epochs a day, the correlation time at 360 epochs within
  5e-4 s, every step), with the rows' satellites taken from the engine's steps.
- **The anchor now works:**
  - anchored on 325 to 353 of 360 epochs;
  - the pivot refused on 0, 23, 0, 0 and 23 epochs, with no fallback for too few values;
  - other satellites refused on 0 to 24 satellite-epochs;
  - the pooled scale's median is 0.02 to 0.41, so the floor at 1 binds in 1,282 to 1,597 of about 1,600 tests a day.

| Arm b | Days 143 to 147 | Median |
|---|---|---|
| First hold, min | 100.5, 98.5, 102.5, 92.5, 6.0 | 98.5 |
| Time to 10 cm, min | 11.0, 24.0, 78.0, 62.0, 58.0 | 58.0 |
| Settled, cm | | 2.15 |
| Common level against the pivot, cm | 6.3, 10.4, 8.0, 1.3, 10.3 | |

Against the arm without the key at the same points:

| | Arm b: RMS z, median abs. u | Without the key |
|---|---|---|
| Against the pivot, 10 / 20 / 30 min | 4.57 / 4.96 / 5.70; 2.9 / 3.1 / 5.4 cm | 4.25 / 4.18 / 4.73; 5.6 / 2.9 / 3.5 cm |
| Against the pivot, before / after the first hold | 3.23, 4.34 cm / 6.08, 2.77 cm | 4.07, 9.20 cm / 4.68, 1.33 cm |
| Centred, 10 / 20 / 30 min | 1.62 / 1.99 / 2.25 | 2.23 / 1.01 / 1.11 |
| Centred, before / after the first hold | 2.80, 4.29 cm / 0.92, 0.24 cm | 2.05, 1.10 cm / 0.90, 0.23 cm |

### 7.1 Reading

- **The rule is not met, and nothing further is built.** Arm b reaches 10 cm in a median of 58.0 min against the bar
  of 22, and is not calibrated against the pivot (RMS z 4.6 to 5.7). Days 143 and 144 come in at 11.0 and 24.0 min;
  days 145 to 147 at 58 to 78.
- **Anchoring the rows did not remove the common level against the pivot** (6.3 to 10.4 cm on four days; 1.3 on day
  146), although the anchor now holds on nearly every epoch. The anchored rows carry e_s - e_p. The pivot's correction
  error is one per-satellite state, so the level against the pivot is known no better than the pivot's own correction,
  about 4 to 5 cm a row. With honest error states, an anchored row gives the common level the pivot's error and no
  more.
- **The user's stated sd against the pivot is too small in every arm,** with or without the key (0.7 to 1.4 cm stated
  against 3 to 9 cm errors). The over-confidence against the frozen pivot lies in the user's filter itself, outside
  this card's rows.
- **The noise form's verdict, on arm a (section 6.3):** it holds the integers, settles at 1.87 cm and is calibrated
  after the first hold. It costs time to 10 cm (34.0 against 22.0 min), because honest rows give the levels against the
  pivot less than the over-confident rows appear to.

### 7.2 Open notes (the managing session's 16:55 reading)

The managing session re-computed both arms by its E26 rule: arm a 40.5 min median to 10 cm, arm b 58.0, the control
46.0, 25.5, 70.0, 36.5 and 59.5 by day. Paired against the control, arm a moves -5.5, -1.0, +7.5, -2.0 and -5.5 min,
and arm b -35, -1.5, +8, +25.5 and -1.5. Five starts show no gain. The form is built, equals its offline design,
defaults off and is not armed. With an honest noise model, the plane rows from stations 160 to 450 km away give
WTZZ00DEU no measurable gain over no rows. The 22 minutes of the earlier form came with a stated uncertainty about six
times too small (card IOS section 9: RMS z 6.47 at 30 minutes).

Two notes stay open:
1. **The errors correlate across satellites.** At one epoch, the corrections' level errors of different satellites
   correlate at 0.31 (section 6.3), through the shared plane reference. Per-satellite independent states over-state
   the variance of a between-satellite row.
2. **The anchor passes on only the pivot's own error.** With error states, an anchored row carries e_s - e_p, so the
   common level against the pivot is known no better than the pivot's correction (about 4 to 5 cm), whatever the
   anchor's screen does (section 7.1).

The over-confidence of the user's own filter against the frozen pivot, found in every arm (section 7.1), is the
next item, a card of its own.

## 2026-12-27: the held plane reference leaves with the hull of its sites (no key of its own)

**The fault** (found by the session vrs-rover on a virtual station at TDLS). Repair 2 of section 6.1 holds the plane reference while it is offered and usable at six sites or more, wherever
they are. A satellite that sets is left with the sites on one side of the user. Every plane uses only sites that have the reference, so every satellite is refused with "outside hull" until fewer
than six sites are left. At TDLS on day 316, 18:09, the reference G03 is still used by 34 sites when the first epoch without a row begins; it lasts 16 epochs.

**Reach,** the kept Oregon starts of card [ORG4](../../refound/ORG4_oregon_two_systems_regional_pair_2026-12-16.md), 98 a row: with two systems every GPS satellite refused at 1,080 epochs in 81 starts and every Galileo
satellite at 1,156 in 60; with GPS alone 941 in 71. Before the first lasting hold 1 and 9 starts have such a loss. The key is off in every reference file.

**The mend.** The reference is held only while the user is also inside the hull of its sites. The same in the hour before the start that primes the correlation time. Unit case
`IonoRowErrorRepairs.HeldReferenceLeavesWithTheHullOfItsSites`; branch `fix/completion-targets-2026-12-27` (306f6f0), engine `gnss_processor_small1227_eq.exe` (f007a5e66377a0a0).

**Read on twelve starts** (`runs_uszs/_rap_HR_{base,mod}_*` against round 51's engine; forecast `D:/GnssProcessorSupport/gates/userside_1221/planeref/FORECAST_ref.md`):

| | GPS alone, 6 starts | two systems, 6 starts |
|---|---|---|
| epochs with every satellite of a system refused | 94 to 0 | 151 to 0 |
| held integers other than the control's | 0 of 16,606 | 0 of 41,600 |
| first lasting hold | 2.0 min sooner, 3.5 later, 4 the same | 0.5 min sooner, the others the same |
| settled 3D | middle -0.1 mm; worst +5.0 (OAKR 318, 18 h) | middle 0.0; worst +0.2 |

**No gain at the receivers is shown,** as the forecast allowed: rows return where there were none, and the fix comes when it came. The mend closes a gap and no more.
**Missed or on the bar:** one start (OAKR 318, 06 h) parts from its control at the first epoch and not at the first loss: the primed correlation time is 1,612.7 s in place of 1,597.6, by the same rule in the hour before.
OAKR 318, 18 h, settles 5.0 mm worse, the size of the bar: its fix comes at minute 143.5 in place of 140, and the median counts from minute 60. COND 316, 18 h, reaches 10 cm 17.5 minutes later and UKIA 13
sooner: 2 to 5 cm in a float that states 50.

**Counted for the second reader** (cards-census, agree): of 230 losses in 196 kept starts none is followed by rows with the old reference again, so a release at the first epoch outside gives nothing away.

## 2026-12-27, round 52: two kept arms with the key on move by the held plane reference

The section above named twelve starts and no arm that the integration line keeps. Two of those have `network.closed_loop.iono_file_error_state` on, both on Oregon day 316, and both move by the mend of the held reference alone: the engine with that piece alone gives the round's bytes (`D:/GnssProcessorSupport/gates/merge_r52/README.md`, section 3, and `attr.txt`).

| | what moves |
|---|---|
| `_rap_live_rtcm`, MTCL, a live receiver | the plane reference changes from 04:31 on, once the receiver is outside the hull of its sites; rows refused as "outside hull" 349 to 208; the position by 5.0 mm at most; the last hour's median error 20.5 to 19.4 mm; 346 epochs fixed in both |
| `_rap_K1_316_cabl`, CABL | the ionosphere trace alone, no position |

So a run of either arm is compared with a run of round 52 or later, not with an older one. The key stays off in every reference file.
