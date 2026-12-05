# RSCBU: the receiver-satellite code bias in the network's built-in user (card RSCB's family on the consumer)

**STATUS**

- **id:** RSCBU
- **topic:** user-ar
- **status:** open
- **summary:** Built (dcead34) and read 2026-12-04; dose rows and a resolver fix 2026-12-05. Card UFC3B found an
  offset constant over the arc in the field user's code rows. The key carries card RSCB's family into the built-in
  user; the state takes the offset out of the code residual and repeats over the days. At a 0.15 m prior no wide-lane
  is admitted and the user never fixes; at 0.08 and 0.05 m (dose rows of a response curve, not a posture) admission
  returns: field R 3.17 to 0.93 and 1.39, arcs over 3.29 9.6 % to 2.6 % and 3.4 %, 0.05 m within 0.5 point and 0.5
  min of the control, bed 0 held integers wrong. A defect found on the way (a wide-lane reset dropped when the search
  fails) is fixed (3756d1d) and proved off-identical. Continued in card
  [RSCBU2](RSCBU2-CODE-BIAS-AND-SEARCH-PAIR-ON-THE-REFERENCE-POSTURE.md) (2026-12-05): the three rows on the reference
  posture, read; the arming bar met.
- **dates:** 2026-12-04 (pre-registered with the spec and the expected values; smoke of the key as wired; built,
  identity, rows run and read; a dated correction of the spec's gates; the spread from disk and the design reading),
  2026-12-05 (dose rows read; the resolver fix, its tests and its identity; the wide-lane admission from disk and
  three rows pre-registered; continued in card RSCBU2).
- **knobs / posture:** new `network.closed_loop.rx_sat_code_bias` (bool, default false; ledger row UNVALIDATED,
  off). The family's own keys unchanged: `estimation.rx_sat_code_bias_systems` (GPS), `filter.initial_std.rx_sat_code_bias`
  (0.15 m), `filter.process_noise.rx_sat_code_bias_q` (1e-10 m²/s), store none.
- **code:** branch `user/rscb-builtin-2026-12-04` from `int/2026-12-01` bde7e96 (dcead34 the key; 3756d1d the
  resolver fix with its two engine tests; a13a433 the flip test), worktree `D:\GnssProcessorSupport\worktrees\rscbu`;
  engines `gnss_processor_rscbu1204.exe` (311f3f553e3581fd, every row) and `gnss_processor_rscbu1204fix.exe`
  (d3d0ac4cf6ba99f8, the fix).
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_rsu{,8,5}_on_<doy>_<site>`, `_rap_rsu_off_<doy>_<site>` (85
  field starts), `_rap_rsub{,8,5}_on_<rx>`, `_rap_rsub_off_<rx>` (61 bed receivers); readers in
  `D:\GnssProcessorSupport\gates\user_float_cal\rscb_user\`.
- **source:** card [UFC3B](UFC3B-USER-FLOAT-SCREEN-AND-CODE-OFFSET.md) (the offset and its ranking); card
  [RSCB](RSCB-USER-RECEIVER-SATELLITE-CODE-BIAS.md) (the family); the managing session's order of 2026-12-04 10:26.

**Outcome.** Built and read. The state is born at every start, estimates the arc offset and removes it from the
post-fit code. The measured spread of the true biases is about 0.12 m on C1C (8.5 to 16.2 cm). At a 0.15 m prior the
float wide-lane's sigma floors near 0.17 cycle and no wide-lane is admitted. Dose rows at 0.08 and 0.05 m restore
admission: at 0.05 m the cost is within 0.5 point and 0.5 minute of the control while field R falls from 3.17 to 1.39
and the wrong-looking holds from 3 to 1; at 0.08 m R falls to 0.93 for 4.4 points of held share. The bed holds no
wrong integer at any dose. The wide-lane contradiction never fired with the key on. Posture prior not ruled.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why the key is needed (smoke, 2026-12-04)

Every E26 arm is a network-mode configuration (`processing.mode` `ppp-rtk-network`); the built-in user runs on the
derived copy `GnssConfig::deriveClosedLoopConsumerConfig()`, which keeps the mode. Three gates keep the family off
there: the loader (`GnssConfigLoad.cpp`, "INERT on this run: the network producer carries no such family", the key
set false), the birth gate of the run-start table (`StateManagerFamilies.cpp`, `!isNetworkMode()`) and the birth
itself (`MeasurementModelStates.cpp`, a return when the mode is `PPP_RTK_Network`). Smoke: `_rap_dhm_146_pohn` with
`estimation.estimate_rx_sat_code_bias` true and 600 s, engine `gnss_processor_m1204r8_unity.exe` (sha256[:16]
fc1be0c5eef04d52, round 8), exit 0: the warning is printed in `gnss_config.log` and the toggle line reads
`rx_sat_cb=off`. A row of that key would be the control again.

## 2. The spec

**One key, consumer only.** `network.closed_loop.rx_sat_code_bias` (bool, default false), parsed with the other
`closed_loop` keys into `ClosedLoopConfig::rx_sat_code_bias`. `deriveClosedLoopConsumerConfig` sets, on the derived
copy only, the family's existing flag (`estimate_rx_sat_code_bias_`) and a consumer-only mark
(`user_rx_sat_code_bias_armed_`, getter `userRxSatCodeBiasArmed()`), as it does for the user's phase-colour state.
The producer's configuration never carries either, so the producer's solve, its wire and its resume fingerprint are
untouched.

**One owner.** The existing family only: the `StateManager` receiver-satellite code-bias states, the one term in
`ObservationEquation.cpp` (`addReceiverSatelliteCodeBias`), the `StateKeySchema` helpers. The two network-mode gates
admit the family when the mark is set: the birth gate (`!isNetworkMode() || userRxSatCodeBiasArmed()`) and the birth
(`ensureRxSatCodeBiasStates` returns in network mode only without the mark). Births keep their existing rule: a GPS
raw code signal whose stream code bias is applied (`ssrCoversCodeSignal`), under the differenced user only a signal
its constellation's pivot tracks. One added `StateManager` method returns one (satellite, signal) state to the prior
(`resetRxSatCodeBiasStateToPrior(key)`); the per-satellite reset calls the same body, its output unchanged. No
parallel state, no second term. The standalone PPP path is not changed.

**Events (standing invariant 1).** A state with q 1e-10 that outlives its arcs is a stiff time-linked quantity.
1. The existing return to the prior of every state of a satellite on `ar_result.bias_reset_satellites`
   (`RealTimeEngineEstimate.cpp`, the wide-lane contradiction), now reachable on the consumer; counted by kind.
2. The stream's code-bias discontinuity (a new discontinuity counter for a satellite and code signal, inside
   `reinflateOnCodeBiasDisc`): the state of that (satellite, signal) returns to the prior (a reset, not a repair).
3. The stream's code-bias freshness flip that the same reaction already treats as a datum re-reference (fresh to
   absent or back, with the bias staleness gate armed, not suppressed by the declared roster): the same reset, its own
   counter. Added beside item 2 because the applied bias steps by the whole bias at such a flip with no counter change.
4. `code_bias_gap_response` (full in the reference posture) leaves a code row out while its stream bias is missing:
   the state is kept with no row (random walk only), no new state is born for a signal without its bias, and the
   rows resume against the same state when the bias returns; a return that is a freshness flip is item 3.
5. A tracking break, a slip and the solvable floor's prune of every ambiguity and ionosphere state
   (`pruneSatelliteStatesForNoSolution_`) leave the family alone: the state belongs to the receiver and satellite,
   not to the arc (card RSCB, "never pruned"). The user has no other restart that resets per-satellite states.

The managing session's count on the control rows (`manager_tools\cb_events.py dhm dhmb`): 48 `reinflate_disc` rows
in 24 of the 85 field starts (days 145 and 146, 4 a start), none on the bed, and the wire's `cb_m` does not move at
any of them. Item 2 is therefore expected to fire about 48 times in the field row with no step to respond to; those
starts are listed in the reading.

**Run-end telemetry (invariant 4).** One line per run on the consumer (`rt_engine.log`, every run-end tag the
consumer prints at): the family's counters (card RSCB's line: states, born, reset) and the returns to the prior by
kind (wide-lane contradiction, discontinuity, freshness flip); then one line per state, `RSCB final <sat> <signal>:
value <m>, sd <m>`. 0 born on a run with the key on is inert wiring, not a clean run. The run-start line
"[RT] Receiver-satellite code bias ARMED on the built-in user" with the systems, prior and q.

**Unit tests of their own.** Off: no state is born and the gates stay closed in network mode. On (the derived
consumer config): a state is born only for a signal whose stream code bias is applied, none for one without. The
discontinuity (and the flip) returns the state of that (satellite, signal) to the prior and leaves the satellite's
other signals alone. The producer's configuration stays off when the key is on.

**Identity off.** The engine with the key absent against `gnss_processor_m1204r8_unity.exe` (fc1be0c5), raw bytes, on
the five starts of merge round 8 (`gates\merge_1204r8\runs\_rap_r8u_<start>`: 146_wuh2, 144_wuh2, 145_arht, 143_wtzz,
147_dav1, each arm re-run with only its output path changed) and one bed receiver (`_rap_dhmb_s05`), with round 8's
allowed differences (wall-clock lines, timing, the live record, the run manifest, the timing columns).

**Build.** `wt_build.ps1 -Unity` in the worktree, one build ticket at priority 07 behind any build holding the gate;
Debug suite of the new and touched test files.

## 3. The rows and the expected values (written before the engine exists)

**Rows.** One key, `network.closed_loop.rx_sat_code_bias` true, the default prior 0.15 m and q 1e-10, nothing else
changed: field `_rap_rsu_on_<start>` (85, base `_rap_dhm_<start>`) and bed `_rap_rsub_on_<rx>` (61, base
`_rap_dhmb_<rx>`), with the same engine's controls `_rap_rsu_off_*` and `_rap_rsub_off_*` (the bases re-run, key
absent). Hold test in measure; no act row. Batch tickets of about 40 runs, at most 3 in the gate, priority 06.

**Reading** (as card UFC3 part D read `dhs_c2`, against the same-engine control): median R of T on right-held rows,
the share above the level and the factor at 1e-3, pooled, slow and quick, and at WUH2, POHN, UTQI, SCRZ; the float's
q; the cost columns: first lasting hold, t10, t5, settled, hold share after minute 60 (median of starts and pooled),
wrong-looking holds, spikes. Then:
1. **Does the state estimate the offset.** Per run and arc of one pivot (arcs ended at a pivot change), the control's
   arc mean of the code residual of (satellite s, signal) against the run's final state difference x_s - x_p (p the
   arc's pivot, the same signal): Pearson correlation and slope, pooled, against 1,000 shuffles of the states within
   each run.
2. **Its repeat over the days.** The final states per (site, satellite, signal), each run's mean per signal removed:
   the between-group share of their variance against 500 shuffles of the group labels, beside card UFC3B's 0.66 / 0.76
   for the residual's arc means.
3. **The offset leaves the residual.** Arc t of the post-fit code rows with the key on (arcs ended at a pivot
   change, 20 epochs or more): share over 3.29 and RMS t against the control's 9.6 % / 2.08.
4. The run-end counters of every run (born, resets by kind), the starts where the discontinuity fired.

**Expected values and why.** The state and the float ambiguity are both constant over an arc, so within a start the
code separates them only through the state's prior and the geometry: the code's hold on each satellite's ambiguity is
capped near 0.15 m, about the arc offsets' size on the field (6 to 13 cm) and comparable to the leverage left by code
x2 (arc mean of 200 epochs: 0.6 m / √200 at x2, about 0.04 m, against a 0.15 m cap).
- **Field:** pooled median R from the control's 3.2 to about 1.2 (range 0.9 to 1.6), the share above the level from
  42 % to about 8 %. The first lasting hold later by about 10 minutes (5 to 20); the hold share after minute 60
  within 3 points of the control; settled within 0.2 cm.
- **Bed:** its truth has no such offset, so the 0.15 m prior frees a part the data do not need, and the same cap
  weakens the code's hold on the ambiguities there: median R from 1.21 to about 0.75 (0.6 to 0.9), near code x2's
  0.69. The first lasting hold later by at most the field's delay; no wrong fix against truth that the control lacks.
- **Reading 1:** a positive correlation clear of the shuffle null with a slope under 1 (the prior shrinks the state).
  **Reading 2:** a between-group share clear of the null, below the residual's 0.66 / 0.76. **Reading 3:** the share of
  arcs over 3.29 falls from 9.6 % toward the bed's 0.1 %, not to it (the white part is still stated at today's size).

**The bed's bar.** Part D's rule "the bed stays at or above 0.8" was written for white-noise levers, which scale a
noise the bed's truth contains. It does not apply here: this term models an error the bed's truth does not contain,
so a fall of the bed's R is the prior's cost and is predicted above. The bed is asked to show no harm instead: no
wrong first fix against truth beyond the control's, settled within 0.2 cm, the hold share after minute 60 within
3 points, and a fall of R within the predicted range. A bed R far under 0.6 says the cap costs more than predicted.

**Not ordered** (wait for this row): a second key for the white part (within-arc sd 0.41 of the stated); the
plateau route (the class variance from the run's own long-lag residuals); any act row; the float position's
over-confidence, the second defect of card UFC3B.

## 2026-12-04: correction of section 2 (the gates)

Section 2's "One owner" paragraph and the Outcome as first written say that the built-in user is a network-mode
configuration and that two network-mode gates admit the family when the mark is set (the birth gate in
`StateManagerFamilies.cpp` and the return in `ensureRxSatCodeBiasStates`). That is wrong.
`applyNetworkConsumerCouplings`, called by `deriveClosedLoopConsumerConfig`, sets `processing_mode_` to `PPP_RTK` on
the derived copy: the built-in user is a single-receiver PPP-RTK configuration, and neither network-mode gate is
reached. The only gate was the loader, which turns `estimation.estimate_rx_sat_code_bias` off on the network
configuration the derived copy is made from. The two gate edits were made, found to be no-ops for the consumer and
reverted before the commit; the build touches neither gate. The managing session's order of 10:26 named the second
gate (the measurement model's return in network mode); by the managing session's own statement the error is its,
carried into this card's spec unchecked.

## 2026-12-04: the build and the identity

- **Code:** dcead34 on `user/rscb-builtin-2026-12-04` (from `int/2026-12-01` bde7e96). The key in
  `ClosedLoopConfig`; the derived copy sets `estimate_rx_sat_code_bias_` and the mark `user_rx_sat_code_bias_armed_`
  when the key is on and the run is uncombined. `StateManager::resetRxSatCodeBiasStateToPrior(key)` shares its body
  with the per-satellite reset. The discontinuity and the non-suppressed freshness flip call it from
  `reinflateOnCodeBiasDisc`; the wide-lane contradiction's existing reset is counted. Run-start ARMED line; run-end
  summary and one `RSCB final` line per state (engine, closed loop, replay). Ledger row UNVALIDATED, off.
- **Engine:** `gates\exe\x64-Release-rscbu\gnss_processor_rscbu1204.exe`, unity, AVX2, sha256[:16]
  311f3f553e3581fd.
- **Identity off:** 11 of 11 PASS (`gates\user_float_cal\rscb_user\proof.jsonl`, `rscbu_proof.py`, round 8's
  comparison and allowed differences): the five starts re-run as `runs\_rap_rsuid_<start>` against both
  `_rap_r8u_<start>` and `_rap_r8p_<start>`, and `_rap_rsuid_dhmb_s05` against `_rap_rsuid_ref_dhmb_s05` (the same arm
  on fc1be0c5). Only wall-clock log lines, `stdout.txt` and `timing.jsonl` differ.
- **Tests:** Debug named build of the new and 14 touched test files: 215 tests, 178 passed, 37 skipped, 0 failed.
  The six new tests (`tests/test_rx_sat_code_bias_builtin_user.cpp`) pass: off, no family on either configuration;
  on, the derived consumer only, still PPP-RTK; a birth only for the signal whose stream code bias is applied; one
  pair's return to the prior; the stream's discontinuity returns the stepping pair's state through the engine and
  leaves the other signal; without the key the same step touches nothing.
- **Smoke, key on:** `rscb_user\runs\_rap_rsusmoke_146_pohn`: ARMED line, 30 states born, 2 returns at a
  discontinuity, 30 final lines.

## 2026-12-04: the rows, results (the state takes the offset out of the code, and its prior stops every wide-lane)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\rscb_user\rscbu_read.py` (`read.txt`, `read_rows.csv`,
`read_grades.csv`, `read_states.csv`, `read_arcs.csv`); all 292 runs exit 0, none missing. Additions not
pre-registered, stated as such: the wide-lane diagnosis (`ambiguity_resolver.log`, WLFLOAT lines), the bed's truth
count restricted to held epochs (`bed_truth_held.txt`), the offset's size from the arc means.

**Part D reading** (cells: median R / share above the level / factor at 1e-3, right-held rows):

| set | control (key off) | key on |
|---|---|---|
| field pooled | 3.17 / 42.9 % / 9.9 (n 15,318) | 0.02 / 0.0 % / 0.0 (n 13) |
| field slow, quick | 3.73 (n 6,592), 2.79 (n 8,726) | 0.02 (n 13), no rows |
| POHN, SCRZ (WUH2, UTQI: no right-held row) | 1.73, 16.53 | no rows |
| field float q (RMS) | 2.55 | 1.86 |
| bed pooled | 1.21 / 0.5 % / 1.2 (n 35,084) | 0.06 / 0.0 % / 0.0 (n 203) |
| bed float q (RMS) | 1.80 | 1.40 |

The control reproduces `dhm` (3.16 / 42.4 %, card UFC3 part D) on the new engine. With the key on there are
almost no held epochs, so R is not readable: 13 and 203 rows are what is left of 15,318 and 35,084.

**Why no fix** (diagnosis, not pre-registered). Every epoch of the key-on rows ends the search at `no_nl_candidate`:
no pair passes the wide-lane admission. At 146_pohn the float wide-lane's sigma (median, WLFLOAT lines) is 0.085,
0.063, 0.037, 0.030 cycle by the windows 0 to 30, 30 to 60, 60 to 120 and 120 minutes on in the control (admitted 72,
90, 94, 96 %), and 0.185, 0.176, 0.168, 0.166 cycle with the key on (admitted 0 %). The user's cap is
|frac| + 3σ ≤ `wl_max_frac` 0.40, so σ above 0.13 admits nothing. The floor is the prior's: the double-differenced
narrow-lane code combination of two satellites, each with C1C and C2W states of 0.15 m, has an sd of
0.15 × 0.712 × √2 = 0.151 m, or 0.175 wide-lane cycle (0.862 m). State and wide-lane ambiguity are both constant
over the arc, so the run does not separate them: the final states keep a median sd of 13.0 cm of the 15 cm prior.
The expected values of section 3 assumed the cap acts on the narrow-lane's hold only; it acts first on the
wide-lane, which the float takes from the code.

**Reading 1** (the control's arc mean of the SD code residual, arcs of one pivot of 20 epochs or more, against the
on-run's final x_s - x_p; 1,000 shuffles of the states within each run): field 4,619 arcs, r +0.462 (shuffle mean
+0.001, 99.5 % +0.074, p < 0.001), slope +0.474 (C1C r +0.635, slope +0.730; C2W r +0.277, slope +0.248); bed 5,462
arcs, r +0.298 (99.5 % +0.040), slope +1.210. As expected: positive and clear of the null. The slope under 1 on the
field does not read as shrinkage alone: in the control part of the offset sits in the float ambiguities, so the
control's arc mean understates it. On the bed the state follows the white noise's arc means (slope 1.21: the state
about 0.8 of the arc mean), the part the prior frees and the data do not need.

**Reading 2** (final states, each run's mean per signal removed, between-group share by (site, satellite) over the
days, 500 shuffles): C1C 0.827 (267 groups; shuffle mean 0.205, 97.5 % 0.236), C2W 0.527 (265 groups; 0.204, 0.240).
Clear of the null as expected; C1C above the residual's 0.66 (expected below), C2W below the residual's 0.76.

**Reading 3** (arc t of the post-fit SD code rows, arcs as in reading 1): field control 9.6 %, RMS 2.08 (C1C 12.8 %,
C2W 6.4 %); key on 2.5 %, RMS 1.25 (C1C 1.7 %, C2W 3.4 %). Bed control 0.1 %, 1.05; key on 0.1 %, 1.00. As expected:
toward the bed's level, not to it.

**Cost against the same-engine control** (run minus control, median of starts; `dh_read.grades`):

| | field (85) | bed (61) |
|---|---|---|
| first lasting hold | +133.5 min (censored at the run's end: control 46.0) | +299.0 min (control 60.5) |
| t10, t5 | +0.0, +8.5 min (control 38.0, 50.5) | +1.0, +29.5 min (control 53.5, 72.0) |
| settled | +0.77 cm (control 2.27) | +0.74 cm (control 2.60) |
| hold share after minute 60, median of starts | -100.0 points (control 100.0 %) | -98.7 points (control 99.8 %) |
| the same, pooled over epochs | 90.1 % to 0.1 % | 93.8 % to 0.6 % |
| wrong-looking holds (over 20 cm, more than 5 min) | control 3, key on 0 | 0, 0 |
| spikes after minute 60 (over 30 cm, at most 6 epochs) | 0, 0 | 0, 0 |
| held epochs wrong against truth | | 0 of 35,084, 0 of 203 |

The managing session's `wrong_holds.py` and `spikes.py` give the same counts (3 and 0 control; 0 and 0 key on;
pooled hold share 90.1 % and 0.1 %). The bed's truth reading as first run counted 147 and 757 "held and wrong"
epochs; every one has `n_held` 0 in the trace: the rule also counts floats of equal variance as held (a known trap).
Restricted to held epochs both arms have 0.

**144_wuh2 and 146_wuh2.** Control: 144_wuh2 holds from minute 59.5 (11.8 cm at its first held epoch), one
wrong-looking hold from minute 71.5 for 7 min (23.7 cm), settled 11.4 cm; 146_wuh2's first hold at minute 44.5 is
wrong (30.4 cm), two wrong-looking holds (from minute 44.5 for 86.5 min, 33.5 cm; from 131.5 for 26 min, 71.5 cm),
settled 27.8 cm. Key on: no held epoch at either start, so no wrong first fix and no wrong-looking hold; the float
settles at 13.6 cm (144_wuh2, after minute 60 median 13.6, max 24.3 cm) and 11.3 cm (146_wuh2, median 11.3, max
31.9 cm). The key removes WUH2's wrong holds only by removing every hold.

**Reading 4** (run-end counters, every key-on run prints its summary; none of the controls does):

| | runs | born | returns at a discontinuity | at a freshness flip | at a wide-lane contradiction |
|---|---|---|---|---|---|
| field | 85 of 85 | 2,620 (median 30, none at 0) | 48 in 24 starts | 0 | 0 |
| bed | 61 of 61 | 2,426 (median 38, none at 0) | 0 | 0 | 0 |

The 24 starts are 145, 146 and 147 at BADG, BAKE, CIBG, KOKB, POHN, QUIN, UTQI and WUH2, two returns each, the same
24 starts and 48 rows as the control's `reinflate_disc` rows in `ev_cb` (the managing session counted days 145 and
146; the rows are on 145, 146 and 147). Final states: field |x| median 3.5 cm, 90 % 12.4 cm; bed 1.6 cm, 5.2 cm.
The freshness flip and the wide-lane contradiction never fired in these rows. Behind the wide-lane contradiction
stands only the `StateManager` per-satellite reset test (`test_rx_sat_code_bias_family.cpp`), not a test through the
engine on this key. Behind the freshness flip stands no unit test: the new tests drive the discontinuity only. Both
edges are therefore untested on data, and the flip has no test at all; a test of the flip through the engine belongs
in the next build of this branch.

**Against the expected values (section 3).** Field R about 1.2 and the share about 8 %: not readable (13 right-held
rows), failed at the fix. First lasting hold +10 min (5 to 20): failed (+133.5, censored). Hold share after minute 60
within 3 points: failed (-100). Settled within 0.2 cm: failed (+0.77). Bed R about 0.75: not readable. Bed no-harm
terms: no wrong fix against truth, met (0 and 0); settled within 0.2 cm, failed (+0.74); hold share within 3
points, failed (-98.7). Readings 1 and 3 as expected; reading 2 clear of the null, C1C above the stated bound.

## 2026-12-04: design reading for the next row (no build, no run)

**The offset's size.** The variance of the control's arc means (arcs of one pivot) on the field minus the bed's, by
signal: C1C 0.191² - 0.125² gives an SD offset of 0.144 m, 0.102 m per undifferenced state; C2W 0.160² - 0.122² gives
0.103 m, 0.073 m per state. The key-on runs' final states spread by 0.096 m (C1C) and 0.079 m (C2W). Both say about
0.08 m per state, half the family's default prior.

**The two rows offered, read against the diagnosis.**
- *The white part's sd at its within-arc size with the key on* (code sd 0.3 to about 0.12 m): the wide-lane sigma's
  white part falls, its floor (0.175 cycle, from the 0.15 m prior) does not. Expected: no wide-lane admitted, hold
  share after minute 60 near 0 again; R unreadable. It cannot answer its question on this prior.
- *The hold test in act on this posture:* nothing is held, so nothing is released; expected identical to `rsu_on`.

**The one row recommended:** the key on with the prior at the offset's measured size,
`filter.initial_std.rx_sat_code_bias` 0.08 m, everything else as `rsu_on` (tags `rsu8_on_<start>`,
`rsub8_on_<rx>`, 146 runs). The controls `rsu_off_*` and `rsub_off_*` are the same engine's and are reused: no
build, no new control. The wide-lane floor becomes 0.08 × 1.169 = 0.094 cycle; with the late white part (about 0.03)
σ is about 0.10, so the cap admits a pair with |frac| up to about 0.10 late and almost none in the first half hour.
Expected values:
- wide-lane admission after minute 60: about 75 % of pairs (60 to 90; control 94 to 96 %);
- field: first lasting hold +20 min (+10 to +40); hold share after minute 60 pooled about 80 % (70 to 88; control
  90.1 %); median R about 1.6 (1.2 to 2.2), share above the level about 15 % (8 to 25 %); arc t over 3.29 about 4 %
  (2.5 to 6 %); settled within 0.3 cm; at 146_wuh2 at most one of the control's three wrong-looking holds;
- bed: hold share after minute 60 pooled within 10 points of 93.8 %; R about 0.95 (0.8 to 1.1); no held epoch wrong
  against truth; settled within 0.3 cm.
A field hold share under 60 % says the prior still blocks; a field R above 2.5 says 0.08 m is too small to take the
offset out. Neither result is a remedy by itself: the row tells whether a prior exists that both removes the offset
and leaves the wide-lane decidable from the code. If none does, the wide-lane decision needs its own treatment (a
decision that does not rest on code alone), which is a design question, not a key.

## 2026-12-04: rulings on the reading, and two dose rows pre-registered (before any arm exists)

**Rulings (the managing session, 23:02).** The key at its default prior of 0.15 m is closed as a posture: the
prior's floor on the float wide-lane (0.175 cycle) against the admission rule |frac| + 3σ ≤ 0.40 is the whole
reason. The two rows offered at 10:26 are withdrawn. The discontinuity rows fall on days 145, 146 and 147. The
managing session's re-computation (`mgr_e26_check.py pair rsu_off rsu_on`, `wrong_holds.py`,
`code_arc_offset.py --pivot=sd_pivot`) equals the reading. Two facts it adds: the float with the code-bias states
settles at 3.40 cm without any fix, so today's fix buys about 1.1 cm settled and 18 min to 5 cm (50.5 against 68.2
min); and 146_wuh2 settles 16.5 cm better without its fix.

**Rows.** Two doses of `filter.initial_std.rx_sat_code_bias`, 0.08 m and 0.05 m, key on, everything else as `rsu_on`,
on the same engine (rscbu1204, 311f3f553e3581fd): `_rap_rsu8_on_<start>`, `_rap_rsu5_on_<start>` (85 each, base
`_rap_dhm_<start>`) and `_rap_rsub8_on_<rx>`, `_rap_rsub5_on_<rx>` (61 each, base `_rap_dhmb_<rx>`); controls
`rsu_off`, `rsub_off` reused. They are dose rows of a response curve (prior 0, 0.05, 0.08, 0.15 m), not a posture: a
posture's prior has to be the measured spread of the bias with its evidence, not the value that lets the fix through.

**Expected values.** The wide-lane floor is 1.168 cycle per metre of prior (0.712 × √2 / 0.862 m), combined with the
white part (late about 0.03 cycle, first half hour about 0.085).

| quantity | dose 0.08 m | dose 0.05 m |
|---|---|---|
| float wide-lane σ after minute 60 (median) | about 0.10 cycle (0.09 to 0.11) | about 0.066 cycle (0.06 to 0.075) |
| float wide-lane σ, minutes 0 to 30 | about 0.13 | about 0.10 |
| wide-lane admission after minute 60 | about 75 % (60 to 90) | about 90 % (85 to 95) |
| field hold share after minute 60, pooled (control 90.1 %) | about 80 % (70 to 88) | about 87 % (82 to 90) |
| field first lasting hold, run minus control | +20 min (+10 to +40) | +8 min (+3 to +20) |
| field median R (control 3.17) | about 1.6 (1.2 to 2.2) | about 2.2 (1.6 to 2.8) |
| field arcs over 3.29 (control 9.6 %, 0.15 m 2.5 %) | about 4 % (2.5 to 6) | about 6 % (4 to 8) |
| field wrong-looking holds (control 3) | at most 2; at most one at 146_wuh2 | about 2 (1 to 3) |
| bed hold share after minute 60, pooled (control 93.8 %) | within 10 points | within 5 points |
| bed median R (control 1.21) | about 0.95 (0.8 to 1.1) | about 1.1 (0.95 to 1.2) |
| bed held epochs wrong against truth | 0 | 0 |
| settled, run minus control | within 0.3 cm | within 0.2 cm |

Why: the prior caps the code's hold on both wide-lane and narrow-lane ambiguities; a smaller prior lets more of the
code's leverage (and of the offset, 0.07 to 0.10 m per state measured) back in, so R and the arc t move back toward
the control as the dose falls, and the admission moves back toward the control's. A field hold share under 60 % at
0.08 m says the prior still blocks; a field R above 2.5 at 0.08 m says the offset is not taken out.

**Added to the reading, per dose.** The float wide-lane's σ over time against the 0.40 rule. The sd of the code-bias
states before and after the first wide-lane fix of their satellite: the engine prints the states' sd only at the run's
end (no per-epoch trace of the family exists), so the reading compares, within each run, the final sd of the states
of satellites whose wide-lane was admitted against those never admitted, stated as a proxy.

## 2026-12-04: the spread of the true biases, from disk (the 0.15 m rows)

Script `D:/GnssProcessorSupport/gates/user_float_cal/rscb_user/rscbu_spread.py`, output `spread.txt`, `spread.csv`
there. Each final state x of `rsu_on` (prior p 0.15 m, posterior sd s) is the data's estimate y shrunk by
k = 1 - s²/p²; y = x/k has the variance v = p²s²/(p² - s²). The spread τ of the true biases is the weighted moment
estimate of y² - v, each run's weighted mean per signal removed first (the states are fixed only up to a common
part), iterated with weights 1/(v + τ²)²; 95 % intervals from 1,000 resamples of the starts. The shrinkage is
strong (k median 0.24, sd of y median 26.4 cm), so the estimate is noisy: the information on a state comes only
from the dynamics of the free slant ionosphere against two arc-constant ambiguities.

| cell | τ | 95 % | states |
|---|---|---|---|
| field, both signals | 14.6 cm | 7.6 to 28.1 | 2,606 |
| field C1C | 12.3 cm | 8.5 to 16.2 | 1,303 |
| field C2W | 25.6 cm | 0.0 to 46.4 | 1,303 |
| bed (truth: no such bias), every cell | 0.0 cm | 0.0 to 0.0 | 2,425 |
| days 143 to 145, C1C | 13.5 cm | 7.7 to 18.9 | 781 |
| days 146 to 147, C1C | 10.2 cm | 5.6 to 13.6 | 522 |
| days 143 to 145, C2W | 33.6 cm | 0.0 to 62.9 | 781 |
| days 146 to 147, C2W | 0.0 cm | 0.0 to 9.0 | 522 |

By receiver (both signals): WUH2 29.1 cm (25.6 to 33.0), CIBG 26.0 (24.6 to 27.4), STPM 22.2 (21.6 to 22.8),
UTQI 15.6 (12.2 to 18.7), BADG 13.0 (12.3 to 13.9), ASCG 10.3 (9.2 to 11.1), WTZZ 2.7 (1.9 to 3.3), CEDU 1.3 (0.0
to 2.7); BAKE, CHTI, DAV1, HARB, KOKB, POHN and QUIN 0.0; ARHT 62.8 (0.0 to 113.8) and SCRZ 35.7 (0.0 to 82.9)
unresolved. A receiver's interval resamples only its five starts and understates its spread.

Reading.
1. The method finds nothing where the truth has nothing: the bed gives 0.0 cm in every cell.
2. C1C is the one tight cell: 12.3 cm (8.5 to 16.2), consistent with the arc-mean estimate of section "the rows,
   results" (0.102 m per state), and stable across the two day groups (13.5 against 10.2 cm, intervals
   overlapping). C2W is not resolved (25.6 cm with an interval from 0, and 33.6 against 0.0 cm between the day
   groups).
3. One number for all 17 receivers is not rejected at the 5 % level: the sd of the receivers' τ is 17.1 cm against
   15.7 cm (95th percentile 17.2) with the starts shuffled between receivers, p 0.070. The split is nevertheless
   suggestive: WUH2, CIBG and STPM are tight and high (22 to 29 cm), seven receivers are at 0, and the quiet
   receivers are not distinguished from zero.
4. For a posture's prior the measured value is the C1C spread, about 0.12 m (0.09 to 0.16); 0.15 m lies inside the
   interval of the pooled cell (7.6 to 28.1 cm). The 0.15 m of the first rows is therefore not too wide for the
   measured bias; the absence of every wide-lane admission at 0.15 m is a property of the admission rule (next
   section), not of an over-wide prior.

## 2026-12-04: design reading, wide-lane admission when sigma is held up by a bias that never averages down

Numbers: the state's prior p puts a floor under the float wide lane's sigma of 1.168 p cycle (section "the rows,
results"): 0.175 cycle at 0.15 m, 0.093 at 0.08 m, 0.058 at 0.05 m. The fixed rule |d| + 3σ ≤ 0.40 admits
|d| ≤ 0.40 - 3σ: nothing at 0.15 m (the bound is -0.126), 80 % of honest floats at 0.08 m (|d| ≤ 0.120), all at
0.05 m. At the same sigma the rounding fails with probability 2Φ(-0.5/σ): 4.3e-3, 8.8e-8 and 1e-17. Conditioned on
the observed fraction, the odds of the neighbouring integer are exp(-(1 - 2|d|)/(2σ²)): at σ 0.175 and |d| 0.1 they
are 2.2e-6, and at the rule's own boundary 5.6e-13 (σ 0.133, d 0), 9.3e-20 (σ 0.093) and 3.7e-44 (σ 0.05). The rule
therefore refuses floats whose integer is certain to many orders of magnitude when sigma is honest; it was set for
a float whose sigma understated its error (white noise, no arc-constant terms), and its margin is a safety factor
on sigma of about 2.5. The first wide-lane fix of a satellite is expected to constrain the code-bias combination
of its two signals (the integer pins the code-minus-phase offset), so the state's sd should fall and stop holding
the sigma up: the delay would then not sustain itself once one fix is in. This is not measured (no per-epoch trace
of the family exists); the dose rows' proxy, the final sd of the states of satellites with an admitted wide lane
against those never admitted, is its first test. Whether the delay belongs to an honest
model or to the rule turns on one number not yet measured, the scale q of the wide-lane float's actual error over
its stated sigma. The whole float's q is 1.86 (field) and 1.40 (bed, where the true bias is zero) with the key on;
if that factor applies to the wide lane, the true sigma at 0.15 m is 0.33 cycle, the rounding fails 13 % of the time
and the refusal is the honest model's; if the wide lane's own q is near 1, the refusal is the rule's.

Proposal (no build: the existing key `estimation.ambiguity_resolution.wl_admit_sigma_test`, `wlCodeAdmitsBySigma`,
on the built-in user through its derived configuration, reach to be read from the loader before any arm). Statistic:
the fraction d = |w - round(w)| against the reach r = z(α/2) · q · σ_w; admit when d ≤ r and 1 - d ≥ r. Null: the
nearest integer is the right one. Level: α = 1e-4 per decision. Scale: q measured first, from disk, on the bed rows
`rsub_on` (truth integers of the sim network): the sd of (w - W_true)/σ_w per receiver over the WLFLOAT lines, its
95 % upper bound taken as q; on the field the same statistic against the wide lane the run later held is a
consistency check only. Decision before any row: with q ≤ 1.5 the rule is the cause and one arm pair (key on,
prior at the measured C1C spread, the sigma form at the measured q) follows; with q near 1.9 the honest model refuses
at 0.15 m and the prior question returns to the dose rows.

## 2026-12-05: the wide-lane reset dropped when the search fails (fix), its identity and the coverage

Found by the test through the engine that the managing session ordered (condition d, test ii). The test enters the
engine's production AR step (`RealTimeEngine::resolveAmbiguities`) on a real StateManager, with a resolver of the
wide-lane decision by the phase (persistence 0) set through the test friend. With a clean pair fixed in the same
epoch, the contradicted satellite's two code-bias states returned to the prior and two wide-lane resets were counted.
With the contradicted pair as the epoch's only candidate, the resolver counted one contradiction and one satellite
returned, but `AmbiguityResolver::resolveCore_` returned an empty result after the failed wide-lane search (the
non-extra-wide path) and no state moved: a reset that cannot fire in the epoch it is asked for (standing invariant
1). The post-processing user (`PppEpochUpdate.cpp`, `estimation.estimate_rx_sat_code_bias`) reads the same list and
had the same gap, so the defect dates from card RSCB.

Fix (the managing session's ruling (a), commit 3756d1d on `user/rscb-builtin-2026-12-04`): the reset list is copied
into the result before that return, and the comment states what reaches the caller. Both readers act on the list only
with the family on, so the output with the family off is unchanged. Tests: the two cases above, the lone pair failing
before the fix and passing after; Debug unity, `RxSatCodeBiasBuiltinUserTest.*` and `ArWlBranch*`, 83 of 83. The
flip test is its own test-only commit (a13a433).

Identity of the fixed engine (`gnss_processor_rscbu1204fix.exe`, d3d0ac4cf6ba99f8; records `proof_fix.jsonl` in
the readers' folder): key off, 11 of 11 PASS (five starts against the round-8 unity and plain references, and the
bed receiver against its round-8 run); key on, five starts (146_wuh2, 144_wuh2, 145_arht, 143_wtzz, 147_dav1)
equal as text to the `rsu_on` rows of the engine without the fix, 5 of 5 (0 contradictions at 0.15 m, so equal was
the expectation).

Coverage of the wide-lane reset, link by link:
1. The resolver emits the list for a persisted contradiction: `test_ar_wl_branch.cpp`
   (`ArWlBranchResolverTest`, contradiction at persistence 0 and after 120 s).
2. The list reaches the engine, also when the search fails, and the engine returns the named satellite's states to
   the prior with the counter written: the two engine tests (through `resolveAmbiguities`, so the call between the
   resolver and the reset is exercised by the tests, not only by reading).
3. End to end in data: none. With the key on, no contradiction was requested in any of the 438 key-on runs (146 at
   0.15 m, 146 at 0.08 m, 146 at 0.05 m); the only requests were 3 in the control's 146_wuh2, where the key is
   absent and no state exists. The dose rows ran on the engine without the fix; with 0 requests no request was
   dropped and no start needed a re-run on the fixed engine.

Release list (the managing session's design statement, not in the fix): in the hold-release block of
`resolveWlConstrained` the resolver counts a release, logs it (`HOLDREL ... refloat sat=`) and forgets the held
pair; if the same epoch's wide-lane search then fails, `resolveCore_` drops `release_satellites` and the engine never
refloats the states, so the resolver's memory and the filter disagree. Inert today (0 resolver releases in the 85
`agu3_r9` starts; the engine's release lines there are partner refloats, appended after `resolveCore_`); it becomes
live when a release can fire (the detached hold), and its fix is ruled then with its own test and row.

## 2026-12-05: the dose rows, results (prior 0.08 and 0.05 m against the same control)

Rows `rsu8_on`, `rsu5_on` (85 field starts), `rsub8_on`, `rsub5_on` (61 bed receivers), engine rscbu1204, controls
`rsu_off`, `rsub_off` reused; 292 runs, every exit 0. Readers: `rscbu_read.py` (`RSCBU_DOSE` 8 and 5: `read_d8.txt`,
`read_d5.txt`), `rscbu_dose_read.py` (`dose_read.txt`), `rscbu_bed_truth.py` (the bed's truth count restricted to
epochs the trace marks held, `bed_truth_held.txt`).

| | expected 0.08 | measured 0.08 | expected 0.05 | measured 0.05 | control |
|---|---|---|---|---|---|
| float WL sigma, minutes 0 to 30 (median) | 0.13 | 0.123 | 0.10 | 0.102 | 0.086 |
| float WL sigma, minutes 30 to 60 | 0.10 | 0.101 | 0.066 | 0.071 | 0.044 |
| WL lines admitted after minute 60 | 75 % | 76 to 84 % | 90 % | 90 to 91 % | 93 to 94 % |
| field hold share after 60, pooled | 80 % | 85.7 % | 87 % | 89.7 % | 90.1 % |
| first lasting hold, median of starts | +20 min | +8.0 min | +8 min | +0.5 min | 46.0 min |
| t10 / t5, median change | | +0.0 / +1.5 min | | +0.0 / +0.0 min | 38.0 / 50.5 min |
| settled, median change | within 0.3 cm | +0.02 cm | within 0.2 cm | -0.02 cm | 2.27 cm |
| field R, pooled median | 1.6 | 0.93 | 2.2 | 1.39 | 3.17 |
| field share of R above the level | | 2.0 % | | 17.1 % | 42.9 % |
| arc t over 3.29 | 4 % | 2.6 % | 6 % | 3.4 % | 9.6 % |
| wrong-looking holds | at most 2 | 2 | about 2 | 1 | 3 |
| bed hold share after 60, pooled | within 10 points | 93.7 % | within 5 points | 94.1 % | 93.8 % |
| bed R | 0.95 | 0.67 | 1.1 | 0.79 | 1.21 |
| bed held epochs wrong against truth (n_held > 0) | 0 | 0 of 34,772 | 0 | 0 of 35,124 | 0 of 35,084 |
| spikes after minute 60 | | 0 | | 0 | 0 |

The pooled R is median over right-held rows, as in section "the rows, results". Without the restriction to held
epochs the bed count reads 298 and 189 (control 147): equal-variance floats, the known trap.

Per dose:
- In the first 30 minutes the float wide lane's sigma is the floor 1.168 p and the control's float added in
  quadrature: 0.123 measured against 0.127 (floor 0.093, control 0.086) at 0.08 m, 0.102 against 0.104 (floor
  0.058) at 0.05 m. After minute 60 the median line is a held wide lane (sigma near 0.003);
  the floats still waiting have a median sigma of 0.10 to 0.11 at every dose and in the control, so the waiting set
  is the same kind of float with or without the key.
- State-sd proxy (run-end sd, satellites with an admitted wide lane against never admitted): 6.7 against 7.5 cm at
  0.08 m, 4.5 against 4.9 cm at 0.05 m (bed 7.0 against 7.6, 4.4 against 4.9). The first wide-lane fix lowers the
  state's sd by about 10 %, not to a small value: the expected collapse (design reading) is not seen. One wide-lane
  integer pins one combination of the two signals' biases, and the state is per signal.
- Reading 1 (control's arc means against the on-run's state differences): field r +0.639, slope 1.05 at 0.08 m;
  +0.651, slope 1.31 at 0.05 m (0.15 m: +0.462, 0.474). Reading 2 (between-day share): C1C 0.942 and 0.966, C2W
  0.854 and 0.937 against a null of 0.20 (0.15 m: 0.827, 0.527). The smaller priors give states that repeat over
  the days more tightly; at 0.05 m the slope above 1 shows the states shrunk below the arc offsets.
- Float q (field RMS): 2.08 at 0.08 m, 2.41 at 0.05 m (control 2.55, 0.15 m 1.86); bed 1.84 and 1.81 (control 1.80).
- Counters, every dose: field 2,620 born, 48 discontinuity returns in the same 24 starts (days 145, 146, 147 at
  BADG, BAKE, CIBG, KOKB, POHN, QUIN, UTQI, WUH2), 0 freshness flips, 0 wide-lane; bed 2,426 born, 0 returns. The
  flip and the wide-lane kinds have only their unit tests behind them.
- 144_wuh2: first lasting hold 56 and 59 min (control 60), settled 10.68 and 10.79 cm (11.37), one wrong-looking hold
  at minute 71.5 for 6.5 min (23.2 and 23.3 cm), the control's own (the site's standing Up error, present with
  nothing held). 146_wuh2: first lasting hold 103 min at both doses (control 44), held share after 60 64.2 % (100 %),
  settled 9.16 and 8.71 cm (27.84), 0 wrong-looking holds (control 2: 86 min from minute 44.5 at 33.5 cm and 25.5 min
  from minute 131.5 at 71.5 cm). The key on removes 146_wuh2's two wrong holds at both doses by delaying its first
  hold.
- 0.08 m adds one wrong-looking hold that the control does not have: 146_pohn from minute 110 for 14 min, worst 25.8
  cm.

Reading. The response curve over the prior is monotone in every column: the larger the prior, the more of the code
offset the state takes (R, arc t) and the later and rarer the holds. 0.05 m is nearly free on the cost columns
(first lasting hold +0.5 min, pooled hold share -0.4 point, settled -0.02 cm) and halves the field R; 0.08 m takes
the field R below 1 for 4.4 points of pooled hold share and 8 minutes of first hold. Neither dose is a posture: by
the ruling of 2026-12-04 a posture's prior is the measured spread of the bias with its evidence, which is about
0.12 m on C1C (section "the spread of the true biases"), where the current admission rule admits no float in theory
(3 x 1.168 x 0.12 = 0.42 cycle, above 0.40, before the white part; the curve between 0.08 and 0.15 m is not
sampled). The admission question of the design reading (the wide lane's own scale q) decides whether that
prior can be fixed under the existing sigma form.

## 2026-12-05: the wide-lane admission as a test with a level (from disk), a correction, and three rows pre-registered

Correction to the dose reading above: "the response curve over the prior is monotone in every column" is wrong for
the wrong-looking holds (0, 2 and 1 at 0.15, 0.08 and 0.05 m) and for the settled error; the managing session's
re-computation (0.05 m settled 2.14 cm, to 5 cm 47.5 min; 0.08 m 2.46 cm, 56.5 min) has 0.08 m worse than 0.05 m
on every count. The curve is not monotone in the prior, consistent with the admission rule, not the model, setting
the outcome. The rest of that reading stands.

Configuration of the rows read so far: `rsu_off` differs from the reference row `agu3_r9` in three keys (arm.json,
identical on 146_wuh2, 143_arht, 147_dav1): `estimation.ambiguity_resolution.search_includes_pivot` true (the
search-pair key), `detached_hold` true with `hold_test` "measure" (from the detached-hold rows the arms were copied
from), and no `network.closed_loop.gross_row_test` "act" (armed in `agu3_r9`).

### The float wide lane's error against its stated sigma

Script `rscbu_wl_error.py` (output `wl_error.txt`, `wl_error.csv`) and `rscbu_wl_cross.py` (`wl_cross.txt`), in
the readers' folder. Every WLFLOAT line of the four rows (control, 0.15, 0.08, 0.05 m) on both beds; arcs of one
pair split at gaps over 60 s and where the float's sigma jumps by more than 1.5 times (a re-initialised ambiguity).
Reference integer: truth on the bed; on both beds the integer the same arc later admitted (on the bed it agrees with
truth on 100.00 % of lines in every row); for the field's 0.15 m row, whose arcs are almost never admitted, the
integer the 0.05 m (check: 0.08 m) run of the same start admitted on the same pair over a span covering the line.
Lines after an arc's first admission are the held wide lane and are left out. Statistic per line:

P_wrong(d, σ) = 1 - φ(d/σ) / Σ_k φ((k - d)/σ), k over the integers,

the probability that the nearest integer is wrong for a Gaussian float with the stated sigma σ (which carries the
code-bias state's variance through the covariance) under a flat prior over integers, d the signed fraction.

Calibration, observed share of lines whose nearest integer is wrong against the predicted, by predicted bin:

| bin of P_wrong | bed control | bed 0.08 m | bed 0.05 m | field control | field 0.08 m | field 0.05 m | field 0.15 m (ref 0.05 m row) |
|---|---|---|---|---|---|---|---|
| below 1e-4 | 0.000 / 0.000 % | 0.000 / 0.000 | 0.000 / 0.000 | 0.311 / 0.000 | 0.003 / 0.000 | 0.084 / 0.000 | 0.050 / 0.000 |
| 1e-4 to 1e-3 | 0.000 / 0.037 | 0.000 / 0.036 | 0.000 / 0.038 | 11.4 / 0.036 | 0.000 / 0.036 | 4.8 / 0.039 | 6.5 / 0.031 |
| 1e-3 to 1e-2 | 1.1 / 0.35 | 0.000 / 0.34 | 0.93 / 0.35 | 7.5 / 0.39 | 6.4 / 0.38 | 8.9 / 0.38 | 9.8 / 0.26 |
| 1e-2 to 1e-1 | 0.75 / 3.9 | 1.1 / 3.9 | 0.67 / 3.9 | 19.7 / 3.9 | 8.8 / 3.7 | 15.7 / 3.7 | 62 / 3.8 |

(bed against truth; field against the proxy). The cap admits no line with a predicted P_wrong above 1e-4 in any row.

Decision arc by arc (the first line with P_wrong ≤ α, or with every line of the last 120 s passing with one nearest
integer, the existing `wl_branch_persist_s` default), first decisions wrong:

| | α 1e-3 | α 1e-4 | α 1e-4 held 120 s |
|---|---|---|---|
| bed, every arc against truth, control / 0.15 / 0.08 / 0.05 m | 0 of 2,310 / 0 of 2,311 / 0 of 2,317 / 0 of 2,310 | 0 / 0 / 0 / 0 (2,295 to 2,314 arcs) | 0 / 0 / 0 / 0 |
| bed, of them arcs the cap never admitted | 54 / 2,301 / 141 / 80 | 50 / 2,285 / 138 / 76 | 46 / 2,243 / 126 / 69 |
| field control (proxy) | 10 of 1,992 | 9 of 1,992 | 3 of 786 |
| field 0.08 m (proxy) | 1 of 1,649 | 1 of 1,649 | 0 of 852 |
| field 0.05 m (proxy) | 7 of 1,897 | 4 of 1,897 | 1 of 836 |
| field 0.15 m (reference: the 0.05 m row) | 4 of 1,863 | 2 of 1,829 | 0 of 1,783 |
| field 0.15 m (reference: the 0.08 m row) | 4 of 1,631 | 2 of 1,617 | 0 of 1,571 |

The held variant counts only arcs whose float lasted 120 s before the cap's admission (later lines are held), so its
arc counts are smaller in the rows where the cap admits; at 0.15 m the cap admits almost nothing and the counts are
comparable. The wrong decisions at 0.15 m are all at 145_arht (pairs with G22 and G14), the receiver whose bias
spread is unresolved (section "the spread of the true biases"). The cap's own first admissions: 0 wrong in every row
on both beds. Lead of the test on the cap where both admit: median 0 to 9.5 minutes, 90th percentile 7 to 33 (at 0.15 m, on the
few arcs the cap admits, 56 to 73 minutes).

Reading.
1. On the bed the stated sigma is honest: P_wrong is calibrated in every bin and row, and the cap refuses every line
   between 1e-4 and 1e-2 where the observed failure is near zero. There the cap is far more conservative than its
   own error rate: at 0.15 m a test at α 1e-4 admits 2,285 arcs the cap never admits, with 0 wrong.
2. On the field the bulk is calibrated (below 1e-4 the observed failure is 0.003 to 0.08 % with the key on), but a
   tail is not: lines predicted at 1e-4 to 1e-2 fail 5 to 10 % of the time, with or without the key. The proxy may
   carry part of this (an unflagged integer event between a float and its arc's admission would count as a wrong
   float), but the pattern holds against the reference from another row. The cap's margin is what guards that tail.
3. The tail does not survive persistence: held over 120 s with one nearest integer, the α 1e-4 test makes 0 wrong
   first decisions at 0.08 m and at 0.15 m (both references), 1 at 0.05 m and 3 in the control (proxy).

### Proposal (no build)

Admission of a float wide lane by its rounding failure probability, held:
- statistic: P_wrong(d, σ) above, with σ the stated float sigma from the full covariance (the code-bias state's
  variance included, so the bias part of the sigma comes from the state, not from a constant);
- null: the nearest integer is the right one;
- level: α = 1e-4 per decision, required at every epoch of the last `wl_branch_persist_s` (120 s, the existing
  default) with one nearest integer; neither number is fitted on these days (1e-4 is one order below the hold test's
  1e-3 level of card UFC3, the 120 s is the key's default);
- in place of |d| + 3σ ≤ 0.40 for the built-in user's float wide lane, default off, a new key; the cap's verdict is
  logged beside it.
Evidence for it on disk: bed 0 wrong first decisions at every prior, including 2,243 arcs at 0.15 m the cap never
admits; field 0 of 1,783 at 0.15 m against the 0.05 m row's integers. Against it: the field's tail is measured only
against proxies; one wrong first decision remains at 0.05 m and three in the control. It would make the measured
prior (about 0.12 m, section "the spread of the true biases") admissible, where the cap admits nothing. Its first row
is that prior with this test on the reference posture, after the three rows below; its build waits for the author.

### Three rows pre-registered (before any arm exists; engine: merge round 10's unity engine, path and hash from the
managing session)

Each is a copy of `agu3_r9` (85 field starts) with only the named keys, batches at priority 6:
- `r10s`: `estimation.ambiguity_resolution.search_includes_pivot` true (the same-engine control of the search-pair key);
- `r10b`: `network.closed_loop.rx_sat_code_bias` true with `filter.initial_std.rx_sat_code_bias` 0.05;
- `r10sb`: both; and the bed's 61 receivers for `r10sb`.
Read each against `agu3_r9`: settled, to 10 cm and to 5 cm, held share after minute 60 (the reference-free count of
this engine), wrong-looking holds, spikes after minute 60, arc t over 3.29, run-end counters by kind, and the
wide-lane resets requested against returned; bed: held epochs wrong against truth on epochs the trace marks held.

What `r10sb` must show to be brought to the author for arming (the managing session's bar): no new wrong-looking hold
in any start against `agu3_r9`; 0 held epochs wrong on the bed; held share after minute 60 not lower than `r10s` by
more than 2 points; 146_wuh2's wrong first fix (present with the search-pair key) gone.

Expected, written now:
- `r10s`: the search-pair key's known gain and its one wrong first fix at 146_wuh2 (as in the row `agu3_r5js`).
- `r10b`: cost within 0.5 point and 1 minute of `agu3_r9` (as 0.05 m against `rsu_off`), field R and arc t over 3.29
  down by about half (3.17 to 1.4, 9.6 % to 3.4 % in the dose rows); counters as in the dose rows (2,620 born, 48
  discontinuity returns, 0 flips, 0 wide-lane).
- `r10sb`: 146_wuh2's wrong first fix gone (it was gone at 0.05 m with the search-pair key in the dose rows); held
  share within 1 point of `r10s`; the one wrong-looking hold left at 144_wuh2 (the site's height, present in
  `agu3_r9` with nothing held) and no other; bed 0.
The dose rows carried the detached hold and lacked the gross-row test, so these are expectations by analogy, not
predictions from a measured row on this posture.

## 2026-12-05: continued in card RSCBU2

The three rows pre-registered in the section above (`r10s`, `r10b`, `r10sb`, and the bed's 61 receivers for `r10sb`)
ran on merge round 10's unity engine (da13bf1eda5bfed5) against `agu3_r9`. Their identity check and results are in
card [RSCBU2](RSCBU2-CODE-BIAS-AND-SEARCH-PAIR-ON-THE-REFERENCE-POSTURE.md), opened at the 60 KB bar of this file.
Further results of the key go there.
