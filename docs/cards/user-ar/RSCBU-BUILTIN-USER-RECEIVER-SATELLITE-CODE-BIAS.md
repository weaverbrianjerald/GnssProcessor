# RSCBU: the receiver-satellite code bias in the network's built-in user (card RSCB's family on the consumer)

**STATUS**

- **id:** RSCBU
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-04 at the managing session's order, before the engine exists. Card UFC3B
  found an offset constant over the arc in the field user's code rows (satellite against its pivot, 6 to 13 cm,
  repeated over five days, absent on the bed) that ranks the inflation of the detached hold's test. Card RSCB's
  family (`estimation.estimate_rx_sat_code_bias`) models it but is turned off in every network-mode run, the built-in
  user included (smoke `_rap_rscbsmoke_146_pohn`, engine fc1be0c5: "INERT on this run"). This card carries the
  existing family into the built-in user under one key, `network.closed_loop.rx_sat_code_bias`, default off, and
  runs it on the `dhm` posture against the same engine's controls.
- **dates:** 2026-12-04 (pre-registered with the spec and the expected values; smoke of the key as wired).
- **knobs / posture:** new `network.closed_loop.rx_sat_code_bias` (bool, default false; ledger row UNVALIDATED,
  off). The family's own keys unchanged: `estimation.rx_sat_code_bias_systems` (GPS), `filter.initial_std.rx_sat_code_bias`
  (0.15 m), `filter.process_noise.rx_sat_code_bias_q` (1e-10 m²/s), store none.
- **code:** branch `user/rscb-builtin-2026-12-04` from `int/2026-12-01` bde7e96, worktree
  `D:\GnssProcessorSupport\worktrees\rscbu`.
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_rsu_{on,off}_<doy>_<site>` (85 field starts),
  `_rap_rsub_{on,off}_<rx>` (61 bed receivers); readers in `D:\GnssProcessorSupport\gates\user_float_cal\rscb_user\`.
- **source:** card [UFC3B](UFC3B-USER-FLOAT-SCREEN-AND-CODE-OFFSET.md) (the offset and its ranking); card
  [RSCB](RSCB-USER-RECEIVER-SATELLITE-CODE-BIAS.md) (the family); the managing session's order of 2026-12-04 10:26.

**Outcome.** Pre-registered; nothing built or run beyond the smoke. The built-in user is a network-mode
configuration, so card RSCB's receiver-satellite code-bias family never reaches it: the loader turns the key off
and the measurement model returns before any birth. The build arms the existing family on the derived consumer only,
under one key, with the two edges of standing invariant 1 wired: the stream's code-bias discontinuity and its
freshness flip return the state of that satellite and signal to the prior. The rows ask whether the state takes the
arc offset out of the code residual and the hold test, at what cost on the fix, and what it does on the bed, whose
truth has no such offset.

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
