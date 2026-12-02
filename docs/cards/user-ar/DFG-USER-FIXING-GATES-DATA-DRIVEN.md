# DFG: the user's fixing gates as data-driven tests (GPS, E26 starts and the simulator user)

**STATUS**

- **id:** DFG
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered and stage 1 read 2026-12-01. The fixing user's integer search is held back by fixed
  numbers (ratio upper bound 1e4, position sigma 0.05 m, ratio 5 on a covariance floored at 0.04 cycle, pair fraction
  0.15 cycle, wide-lane admission 0.40, the post-fit quarter-cycle floor). Stage 1, from the recorded logs of the 85
  starts and simulator runs with existing keys: the ratio bound refuses re-confirmations of the held set (97 %), not a
  degenerate covariance; the pair and wide-lane caps in their own class-scaled form admit hundreds of refusals that
  agree with the later integers; the ratio test of 5 guards something real; the quarter-cycle floor changes nothing on
  injected slips (no row reaches the gate) and costs two starts when off; it stays (the managing session's ruling).
  Stage 2 code written the same evening (section 6): gate 1 (item G1) and gates 4 and 5 (item G2), each behind its key,
  default off; no run before the managing session's turn.
  G1 adopted at integration (2026-12-02). G3 (the search's success rate in place of the position-sigma gate) met its
  short checks 2026-12-02 (section 13) and went to integration.
  The identification step (section 14): field checks met (WUH2 day 147: G09 reset at 05:10:00, not G06, G11 and
  G25), simulator bar not met by construction (the post-fit test never acts on those slips); held for a ruling.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `estimation.ambiguity_resolution.no_ratio_upper_bound`, `nl_pair_sigma_test`,
  `wl_admit_sigma_test` (UNVALIDATED, default off), with `gate_alpha` and the two receiver-class scale tables (PARAM).
- **code:** stage 1 reads `include/filter/AmbiguityResolver.hpp`, `src/core/filter/AmbiguityResolver*.cpp`,
  `src/core/filter/KalmanPostFitQc.cpp`, `src/core/filter/KalmanOutlierResponse.cpp` on branch
  `user/datum-handover-holds-2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/dhh`).
- **run dirs:** stage 1 reads `D:/GnssProcessorSupport/runs_gps/_rap_agu3_rgsrl00{x,f}_*` (the lineage's present
  baseline), `_rap_agu3_re26c0l{x,f}_*` and the simulator fixing user; tools and readings in
  `D:/GnssProcessorSupport/runs_gps/_user/dfg/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-01 after the author's "Yes, include them"
  (the user's fixing gates in the move to data-driven tests), on the ranking of
  `D:/GnssProcessorSupport/gates/fixed_thresholds_gps_2026-12-01/BINDING.md`; and its item 2 of the same morning (the
  post-fit quarter-cycle floor), folded in here.

**Outcome.** Stage 1 (section 5) supports three data-driven forms for stage 2: no ratio upper bound (gate 1), the
narrow-lane pair test and the wide-lane admission as a fraction over its class-scaled sigma at a stated false-refusal
rate (gates 4 and 5). The class ratio (empirical over formal, per receiver class, the tested day left out) is 1.4 to
2.1 on the narrow lane and 1.3 to 2.9 on the wide lane, and is used as max(ratio, 1). Gate 3's form needs the resolver's
decorrelated variances, which the logs do not hold. On the simulator no form and no gate turned off admits a wrong
integer. The post-fit floor is not the user's slip problem: a (4, 5) slip on a held satellite leaves every row under the
gate of 6 and the holds wrong; the epoch's residual RMS rises 2 to 3.5 times. Stage 2's code (section 6) carries gates 1,
4 and 5 behind their keys; gate 5 adds the neighbour condition the fixed rule held by construction (replayed: 5,692
refusals admitted, 0 differing), and no stage 2 bar has been run.

## 1. Place in the integer chain

The gates sit on the user's side of the chain: step IRD-8 of card IRD section 11 (the consumer proof), whose bars
K-a (0 wrong among settled integers, with its Wilson bound) and K-c (the fixed solution's gain) are reused here. No
network step changes. Card [URS](URS-USER-RESOLVER-STAGES.md) (the resolver's stages) and the record of wrong
integers from partial fixing are read before any form is proposed. That record (measured 2026-11-21 on the same 85
starts): partial fixing alone damaged 3 of 85 starts (WUH2 day 144, POHN and UTQI day 146) where the first fix took 1
or 2 integers of 21 to 23 while the true position error was 5 to 16 times the user's own 3D sigma; ratio (18 to 422)
and success rate (0.9991 to 1.0000) looked healthy there, and no gate value (position sigma 0.05 to 0.20 m, wait 2 to
10 epochs) separated them. A form that admits more fixes is graded against that failure mode first.

## 2. The gates (ranking of the reading of 2026-12-01, counts to be checked in stage 1)

| # | gate | inventory | refusals on the 85 fixing starts | simulator user |
|---|---|---|---|---|
| 1 | ratio upper bound 1e4, "degenerate covariance" | UE-02 | 9,598 of 30,595 resolver calls; 47.7 % of 20,103 searches above 1e4 | 179 of 360 |
| 2 | 3D position sigma 0.05 m before any search | UE-07 | 9,500 calls | 147 |
| 3 | ratio test 5 on a covariance floored at 0.04 narrow-lane cycle | UE-01, UE-13 | 5,119 calls; the floor sets sigma on 54 % of arc rows | 0 |
| 4 | narrow-lane pair fraction 0.15 cycle refuses the whole fix | UE-04 | 4,440 calls; 65 % at fraction over sigma <= 2.5 | 19 |
| 5 | wide-lane admission \|fraction\| + 3 sigma <= 0.40 | UE-08, UE-09 | 9,582 of 107,005 rows | 22 of 935 rows |
| 6 | post-fit phase test, quarter-cycle floor on the raw residual | `estimation.pivot_slip_min_cycles`, `enable_subcycle_slip_suppression` | to be measured | to be measured |

## 3. Stage 1 (offline and simulator, one report)

- **a.** Per gate: what it guards (code, file and line, and its history), and what the refused searches would have
  fixed: on the simulator user against the truth (right or wrong per refusal); on the 85 starts, whether the refused
  candidate equals the integers the start fixes later, and whether a later hold-check flag or post-fit misfit
  contradicts it.
- **b.** Why 47.7 % of searches have a ratio above 1e4: which ambiguities are in the search (held ones at a near-zero
  variance, the covariance floor), and whether the bound guards a numerical hazard or only refuses strong solutions.
- **c.** A data-driven form per gate: gate 1 a test of what it guards (the conditioning of the searched covariance
  against a stated numerical bound, or held ambiguities left out of the search), so that a large ratio alone refuses
  nothing; gate 2 the bootstrap success rate of the searched set at a stated failure rate in place of a position
  sigma in metres; gate 3 a fixed-failure-rate ratio test for the model at hand, on a covariance scaled by the receiver
  class's empirical-to-formal ratio, with no fixed floor; gates 4 and 5 the fraction over its class-corrected sigma at
  a stated false-refusal rate, with no fixed cap; gate 6 the post-fit test in the residual's own scale. Cautions
  answered in the card: formal sigmas are optimistic on observed data (1.2 to 2.4) and collapse on the simulator; a
  scale estimated from the tested rows grows with the fault; the record of wrong integers from partial fixing.
- **d.** A replay of each proposed form on the recorded resolver logs: how many refusals it admits, and of those how
  many agree with the later integers (observed days) or the truth (simulator).
- **e.** The stage 2 bars, written into section 4 before any build.
- **Gate 6, ordered measurement (item 2 of the morning, a table for the author, no bar):** (i) what the E26 user
  configurations and the built-in user set for `estimation.pivot_slip_min_cycles`,
  `estimation.enable_subcycle_slip_suppression` and the other fixed numbers of the post-fit path (sigma gate,
  `persistent_bias_min_cycles` 0.10, the Huber threshold); (ii) the simulator user with a (+4, +5) slip injected on a
  non-pivot satellite and on the pivot, floor on and off, and (1, 1) and (3, 4) for comparison: the link's post-fit
  residuals at the slip epoch and after, what the test does, wrong holds against the truth, position error; (iii) the
  85 fixing and 85 never-fixing starts with the floor off against `agu3_re26c0l{x,f}`: settled, to 10 cm, hold share,
  resets per start; (iv) one paragraph on the G12 post-fit outlier of WUH2 at 05:31:00 on day 146 (what it was, what
  the response did, why it cost 0.53 m).

## 4. Stage 2 bars (registered before any build; one gate at a time, then the sum)

- **v0.** Each key off: identical to the same build without it (a 2 h simulator pair and a 2 h observed pair, every
  product and trace).
- **v1.** Simulator user: 0 wrong user integers against the truth (K-a), also on the difficulties of card SMK bar u2
  (a mark on the pivot without a product step, a one-cycle step on the pivot, a mark on a non-pivot satellite).
- **v2.** Observed days, the 85 fixing starts against `agu3_rgsrl00x` (3.14 cm settled, 40.5 min to 10 cm, hold share
  42.8 %): hold-check flags and post-fit resets per start not above the baseline's; settled not worse; each start
  worse by more than 0.3 cm listed with its cause.
- **v3 (reported as the gain, no bar).** Time to 10 cm and to 5 cm, and the hold share.
- No bar on the built-in user.

## 5. Stage 1 results (2026-12-01)

Offline readings of the lineage's present baseline (`_rap_agu3_rgsrl00x_*`, 85 fixing starts, 30,595 resolver calls)
and its simulator fixing user (`_rap_gsr_l00ul_s_x`), plus simulator runs with existing keys (no build). Tools in
`D:/GnssProcessorSupport/runs_gps/_user/dfg/`: `arlog.py` (the resolver log as calls), `stage1.py` (what each refused
search would have fixed), `replay.py` (the proposed forms on the recorded calls), `inject_slip.py` and `grade_slip.py`
(gate 6). Line numbers are at 524ae5a of the card's branch.

### 5.1 What the logs hold, and the candidate rebuilt

A refused search's candidate integers are never logged (they appear only in the `NL pair` lines of a full fix,
AmbiguityResolver.cpp:2553). The searched narrow-lane float is the ionosphere-free row of the two single-difference
floats with the wide lane fixed, `(f1 a1 - f2 a2)/(f1 - f2) - f2/(f1 - f2) W` (`T` row and shift, :1366-1374 and
:2327-2332), and the debug `CLFRAC` lines give `a1`, `a2` per arc; rebuilt this way it equals the logged float of every
fix to 0.0007 cycle (24 arcs on the simulator, 5 on WUH2 day 146). The candidate is taken as its nearest integer, which
is the search's best candidate when no other arc pulls it (an inference, not a guarantee of the code). An arc is held at
a call by the resolver's own test (its double-difference variance at most 10 x `hold_variance` = 1e-6 m^2 on two
signals, `isHeldDdVariance`, AmbiguityResolverStages.hpp:190, read from the call's `CLCOV`); a test on the satellites'
own variances counts arcs held through their correlation as new and was dropped after a first reading. An arc's later
integer is the one it holds at the first later epoch where both satellites are held (`closed_loop_sat_trace.csv`).

### 5.2 (a) What each gate guards, and what its refusals would have fixed

Gate order in one call (the first failing gate ends it): minimum epochs (:528), pairs (:622), held census (:632), 3D
sigma (:638), then in `resolveWlConstrained` the hold release (:1899), the wide-lane admission per pair (:1997), the
floored covariance (:2199-2222), MLAMBDA (:2434), ratio below 5 (:2468), ratio above 1e4 (:2473), success rate (:2480),
pair fraction (:2495).

| gate | location, history | stated purpose |
|---|---|---|
| 1 ratio upper bound 1e4 | hpp:227, `ratio_upper_bound` (GnssConfigLoad.cpp:2029); 4519284 (2026-05-06), battery form 0c1ab6b; no card | "a ratio above this indicates a degenerate covariance direction (often from a previous wrong-integer hold)" (:673) |
| 2 3D sigma 0.05 m | hpp:226, `max_position_sigma_m` (:2027); 4519284; no card | "When the 3D position sigma is wide, the ambiguity covariance is usually still wide too" (:634) |
| 3 ratio 5, floor 0.04 | `ratio_threshold` (:2019, default 3, the starts set 5); floor `nl_sigma_floor_cyc` (:2076, default 0, the starts set 0.04), eb50158 (card ARU stage B, the 0.04 chosen from the same runs) | the ratio: the classic discrimination test; the floor: the formal narrow-lane sigma keeps shrinking while the actual miss levels off near 0.045 cycle (hpp:427) |
| 4 pair fraction 0.15 | hpp:283, `nl_max_per_pair_frac` (:2058); 232015a (2026-05-29) | pairs near the half cycle are "likely contributing the wrong integer"; the whole fix is refused |
| 5 wide-lane admission | `wl_max_frac` 0.40 (:2035) with a literal 3 (no key); 232015a, float form eb50158 (card ARU), branch decision 8ca1a20 | a wide lane admitted only when \|frac\| + 3 sigma_w <= 0.40 (`decideWlBranch`, :1400) |

What the refusals would have fixed (new arcs only; a held arc's candidate is its held integer):

| ending | calls | calls without a new arc | new arcs | later integer agrees / differs / never held | simulator (truth) |
|---|---|---|---|---|---|
| fixed (control: the inference's own background) | 279 | 1 | 585 | 482 / 5 / 98 | 7 right, 0 wrong (5 calls) |
| ratio above 1e4 (gate 1) | 10,287 | 9,968 | 370 | 361 / 0 / 9 | 179 calls, none with a new arc |
| ratio below 5 (gate 3) | 4,567 | 0 | 20,255 | 3,439 / 1,104 / 15,712 | none |
| success rate 0.999 | 710 | 0 | 2,649 | 1,385 / 23 / 1,241 | none |
| pair fraction 0.15 (gate 4) | 4,371 | 0 | 19,013 | 7,012 / 71 / 11,930 | 23 right, 0 wrong, 2 not reachable (19 calls) |
| 3D sigma 0.05 m (gate 2) | 9,383 | no search is built: nothing logged | | | see 5.6 |

The counts of the reading of 2026-12-01 (ratio bound 9,598, sigma gate 9,500, pair fraction 4,440) were taken on
`re26c0lx`; on `rgsrl00x` they are 10,287, 9,383 and 4,371 (ratio below 5: 4,567; success rate: 710). Reading: the ratio
bound refuses almost only re-confirmations of the held set, and its few new arcs agree with the later integers as
often as the accepted fixes' (0 of 370 differ, against 5 of 585); the ratio test of 5 refuses searches whose new arcs
differ from the later integers in 24 % of the checked cases (1,104 of 4,543), so it guards something real; the pair
fraction's refusals differ in 1.0 % (71 of 7,083) and the success rate's in 1.6 %. The hold-check of the poster's grade
(holds against the converged never-fixing user, `_tools/e26_tables.py`) is the stage 2 instrument for these arcs.

### 5.3 (b) Why 47.7 % of searches have a ratio above 1e4

The held pairs stay in every search (`search_unheld_only` off), with their floats on their integers: the best
candidate's distance s1 shrinks toward zero while the second best must move a held integer by a cycle, s2 near
1/(f^2/2) of the floored covariance; the ratio lands at 1e5 to 1e6 (refused p50 2.3e5 in the reading). The code says so
itself (hpp:472-475). It is not a numerical hazard: with the floor on, the searched covariance is Q + f^2/2 (I + M) with
M positive semidefinite, so every eigenvalue is at least f^2/2 = 8e-4 cycle^2 and Q cannot be near singular. Of the
10,287 refusals, 9,968 (97 %) hold no unheld arc at all (a re-confirmation of the held set, which would install the same
integers); on the simulator all 179 do. Card UFQ (record, item 2) already built the form "held ambiguities left out of
the search" (`search_unheld_only`, conditioned on the held set, with its own conditioning test, `searchUnheld_`
:1767-1854) and measured it on these 85 starts on 2026-11-20 (then GPS + Galileo): times to 10 and 5 cm unchanged, the
error after the first hour worse in 22 starts and better in 12, 0 wrong holds; it is KEEP_OFF in the ledger.

### 5.4 (c) Data-driven forms

- **The class ratio.** The scale of a narrow-lane or wide-lane fraction is its formal sigma times the receiver class's
  empirical-to-formal ratio, `c = median|e| / 0.6745` with `e = (N1f - N1_later) / s` over unheld arcs (s the formal
  narrow-lane sigma without the floor, `sqrt(sig_k^2 - 0.0016)`), per receiver class (JAVAD: ARHT, BADG, QUIN, UTQI,
  WTZZ, WUH2; Septentrio: BAKE, DAV1, HARB, KOKB, POHN; Trimble: ASCG, CEDU, CHTI, CIBG, STPM; Leica: SCRZ), estimated
  on the other four days (the tested day's rows never set its own scale: answers the caution that a scale estimated
  from the tested rows grows with the fault). Measured: narrow lane JAVAD 2.08, Septentrio 1.39, Trimble 2.05; wide
  lane 2.93, 1.34, 1.73 (the optimism of 1.2 to 2.4 on record). On the simulator the ratio is near 0 when held-correlated
  arcs are pooled and 3.6 on its 30 unheld arcs (formal sigmas collapse there, as the order warned). The scale is used
  as max(c, 1): it corrects an optimistic formal sigma and never makes a test claim more precision than the filter's own
  model.
- **Gate 1:** no ratio upper bound. A call is decided by the tests below; held arcs are not re-searched for a ratio
  (their re-confirmation installs nothing). Where a degenerate direction must be caught, the test is the smallest
  eigenvalue of the searched covariance conditioned on the held set against the numerical precision of the
  decomposition (UFQ's `searchUnheld_` test), not a ratio.
- **Gate 2:** no position sigma in metres. The search runs and the success rate of the searched set decides (gate 3).
- **Gate 3:** the ratio test of 5 and the 0.04 floor are replaced by the bootstrap success rate of the searched set on
  the class-scaled covariance (the resolver's own decorrelated conditional variances times c^2), at the stated failure
  rate 1e-3 (the present `min_success_rate` 0.999 read as that level). No floor.
- **Gates 4 and 5:** the fraction over its class-scaled sigma at a stated false-refusal rate: narrow lane
  `max_k |frac_k| / (c s_k) <= Phi^-1(1 - alpha / (2n))` over the call's n arcs, wide lane
  `|w - W| / (c_w sigma_w) <= Phi^-1(1 - alpha / 2)` per row, alpha = 1 %; no cap.
- **The record of wrong integers from partial fixing** (3 of 85 starts damaged on 2026-11-21 where the true error was 5
  to 16 times the user's own sigma): every form here decides the whole searched set (no partial fix), and the class
  ratio is the measured remedy for exactly the optimism that let those fixes through; stage 2 bar v2 lists every start
  worse by more than 0.3 cm, and those three starts are read by name.

### 5.5 (d) The forms replayed on the recorded calls

`replay.py s1_obs.json s1_sim.json 0.01 0.001` re-decides every call that built a search by gates 1, 3, 4 together
(no ratio bound, class-scaled success rate, class-scaled pair test). The logs hold no decorrelated variances, so the
replay's success rate is the bound on the unconditional sigmas, `prod_k erf(1 / (2 sqrt 2 c s_k))`, which is not larger
than the bootstrapped rate: the replay of gate 3 is conservative.

| old ending | calls | admitted by the forms | new arcs of the admitted calls: agree / differ / never held |
|---|---|---|---|
| fixed | 279 | 197 (82 refused, all by the conservative success bound) | 238 / 0 / 20 |
| ratio above 1e4 | 10,287 | 10,285 (9,968 without a new arc) | 361 / 0 / 7 |
| ratio below 5 | 4,567 | 90 | 12 / 0 / 365 |
| success rate | 710 | 0 | |
| pair fraction | 4,371 | 801 | 855 / 0 / 1,167 |
| wide-lane rows refused | 8,955 rows | 7,824 rows | later wide lane agrees 3,255, differs 5, never held 4,564 |
| wide-lane rows admitted | 97,925 rows | 981 rows refused by the form | |

Sensitivity: alpha 0.1 % admits 860 pair-fraction and 170 ratio refusals (1 arc differs); a failure rate of 1e-4 admits
472 and 41 and refuses 134 of the 279 fixes; alpha 5 % with 1e-2 admits 1,350 and 164 (0 differ). Simulator: the forms
admit the 179 re-confirmations and none of the 19 pair-fraction refusals.

### 5.6 The simulator user with gates off (existing keys, engine smk1201b)

The control (`_rap_dfg_s_ctl`) equals the lineage's run in every log and trace (stdout differs in the posture line's
ledger count only). Truth absolute per satellite (`_user/wcm/grade_u2.py`):

| arm | endings | held samples right / wrong | held share | first hold | to 10 cm | to 5 cm |
|---|---|---|---|---|---|---|
| control | sigma gate 147, ratio above 1e4 179, pair fraction 19, fixed 5 | 2,492 / 0 | 55.6 % | 80.0 min | 70.0 | 78.5 |
| gate 2 off (`max_position_sigma_m` 1000) | ratio below 5 123, ratio above 1e4 180, pair fraction 28, success rate 7, fixed 5 | 2,492 / 0 | 55.6 % | 80.0 | 70.0 | 78.5 |
| gate 1 off (`ratio_upper_bound` 1e30) | fixed 184 (the re-confirmations) | 2,492 / 0 | 55.6 % | 80.0 | 70.0 | 78.5 |
| gate 4 off (`nl_max_per_pair_frac` 0.5) | ratio above 1e4 198, fixed 5 | 2,546 / 0 | 56.1 % | 79.0 | 70.0 | 78.5 |
| all three off | ratio below 5 123, fixed 212 | 2,636 / 0 | 58.6 % | 74.5 | 70.0 | 74.0 |

Gate 2's refusals, when the search runs, end at the ratio test of 5 instead (123 calls): on the simulator the position
sigma gate stands in front of a search that would have failed anyway. No arm holds a wrong integer.

### 5.7 Gate 6: the post-fit path (item 2 of the morning)

**(i) The fixed numbers.** Neither the E26 start files nor the reference file (`golden_field_refound.json`, the
built-in user) set any of them: the loader defaults apply. `estimation.pivot_slip_min_cycles` 0.25 with
`estimation.enable_subcycle_slip_suppression` true (a phase outlier whose raw residual is under a quarter cycle is
Huber-inflated instead of reset); `estimation.persistent_bias_min_cycles` 0.10; `estimation.phase_huber_sres_threshold`
6.0 with `enable_huber_r_inflation` true; the post-fit gate itself, `residual_threshold_` 6.0, and the complete-reset
share `bad_meas_percent_` 0.5 have no JSON key (constants of GnssConfig.cpp:117-118); the Melbourne-Wubbena slip gate
`estimation.cycle_slip.mw_sigma_multiplier` 8.0. The user runs one slip detector (MW; graphic, extra-wide-lane, GF, IF
and TurboEdit off).

**(ii) The simulator user with injected slips** (E26 user `_rap_e26u_s_x`, slip from 04:30:00 with no loss-of-lock
flag, on the non-pivot G24 and on the pivot G12, floor on and off; `_rap_dfg_slip_*`):

| slip (L1, L2 cycles) | satellite | max \|s\| at 04:30:00 / 04:30:30 / 04:31:00 (RMS) | response | wrong holds | 3D error 04:30 to 05:00, max |
|---|---|---|---|---|---|
| (4, 5) | G24 | 2.39 / 1.45 / 2.74 (1.09 / 0.73 / 1.04) | none | 40 of 524 | 0.949 m |
| (1, 1) | G24 | 3.70 / 3.16 / 3.28 (1.38 / 1.10 / 1.28) | none | 40 of 524 | 0.957 m |
| (3, 4) | G24 | 2.10 / 1.67 / 2.45 (0.92 / 0.73 / 0.96) | none | 40 of 540 | 0.941 m |
| (4, 5) | G12 (pivot) | 2.27 / 3.08 / 3.43 (1.06 / 1.52 / 1.49) | none | 275 of 544 | 1.814 m |
| (1, 1) | G12 (pivot) | 4.98 / 5.70 / 5.45 (1.71 / 1.86 / 1.83) | none | 224 of 524 | 1.035 m |
| (3, 4) | G12 (pivot) | 3.54 / 2.69 / 3.37 (1.39 / 1.45 / 1.53) | none | 224 of 524 | 1.746 m |

Floor on and floor off are identical in every case: no row reaches the gate of 6, so the floor is never consulted. At
04:29:30 the largest normalized residual is 1.20 (RMS 0.54). The slip is absorbed by the user's states (position sigma
54.8 m at the slip epoch: the position is nearly free each epoch, and the free slant ionosphere takes the
geometry-free part), and the holds then keep the wrong integers (the slipped satellite on every held sample after the
slip; on the pivot, every held pair). The MW detector's 8-sigma gate does not flag a one-cycle wide-lane change ((4, 5)
and (3, 4)). What does change is the epoch as a whole: the RMS of the normalized residuals rises from 0.54 to 0.9 to 1.9,
two to three and a half times. The managing session's estimate (+14 mm on L1, -9 mm on L2 left by a (+4, +5) slip) is borne out:
the per-row test cannot see it at any floor; an epoch-level test of the variance factor, or a slip test in the
detector's own scale, could.

**(iii) The 85 fixing starts with the floor off** (`_rap_agu3_rdfl0x_*`, `estimation.enable_subcycle_slip_suppression`
false, engine smk1201b; its control `_rap_smk_ctl_146_wuh2` is IDENTICAL to the baseline's start) against
`agu3_re26c0lx`, graded by `_tools/grade_e26.py dfl0` (`_tools/out/dfl0/`; the never-fixing set it reads is the
baseline's, by junction). Reported for the author's decision, no bar:

| quantity | floor on (baseline) | floor off |
|---|---|---|
| pooled settled, median 3D minutes 60 to 180 | 3.32 cm | 3.32 cm |
| time to 10 cm, median | 41.5 min | 41.5 min |
| time to 5 cm, median (converged) | 61.0 min (64) | 61.0 min (64) |
| epochs with a hold, median | 39.2 % | 39.2 % |
| hold-check flags | 29 | 29 |
| starts identical | | 82 of 85 |

The three that change: BAKE day 145 settled 16.28 to 23.38 cm (L1C ambiguity resets 10 to 12), WUH2 day 146 11.29 to
13.39 cm (resets 29 to 31), WUH2 day 147 8.12 to 8.13 cm (38 and 38). With the floor off the post-fit test resets where
it otherwise inflates; on these starts that costs, and nowhere does it gain. The never-fixing half was withdrawn under
the managing session's evidence rule of 2026-12-01 before any of it ran: resets per never-fixing start are not measured.

**(iv) WUH2 day 146, G12 at 05:31:00** (fixing user with card SMK's key on, `_rap_wcm_wuh2_146_xd`, debug logs). The
held G12 L1C misfits by -3.8 cm (normalized -6.5) in the first pass. Because the raw residual is under a quarter cycle
(4.76 cm), the response does not reset it: it queues a Huber inflation of the row's variance, three times (residual
-3.8, -4.2, -4.6 cm, normalized 6.5 to 6.6); each inflation lets the solution move off the row, so its residual grows,
and on the fourth pass it crosses the floor and the ambiguity is reset, its partner L2W refloated (PARTNERREL). The
reset re-seeds G12 L1C 0.92 m (4.8 cycles) from its held value, and the epoch's solution, which had followed the row
through three passes, is 0.53 m off (0.07 m the epoch before) for two epochs, until G12 re-converges (05:32:00, 0.08 m).
The baseline takes the same test at the same epoch (G12 floats there; error 0.20 m). Which error the 4 cm misfit was
(a sub-cycle phase disturbance of G12 at 24 degrees, or another row's error attributed to G12) the logs do not settle;
the response's three softenings followed by a reset are what turned a 4 cm row into a 0.5 m epoch.

### 5.8 What stage 1 supports for stage 2

- **Gate 1 (no ratio upper bound): supported.** 97 % of its refusals re-confirm the held set and its few new arcs agree
  with the later integers (0 of 370 differ); on the simulator turning it off installs the same integers. UFQ's
  unheld-only search is on record and is not the form proposed: here held arcs stay in the search and only the bound
  goes.
- **Gate 4 (pair test in its own scale): supported.** The class-scaled form admits 801 of 4,371 refusals with 0 of 855
  checked arcs differing, and at 0.1 % 860 with 0 differing; on the simulator gate 4 off fixes 1 minute sooner with 0
  wrong. WUH2 day 146 from 05:34:30 is the case in point (0.28 to 0.19 cycle refused at 0.15 while the error is 0.4 m).
- **Gate 5 (wide-lane admission in its own scale): supported with a caution.** It admits 7,824 of 8,955 refused rows (5
  differ of 3,260 checked) and refuses 981 rows admitted today; stage 2 grades both directions.
- **Gate 3 (success rate on the class-scaled covariance in place of ratio 5 and the 0.04 floor): not yet supported by
  the logs.** The ratio test's refusals differ from the later integers in 24 % of checked arcs, so it guards something
  real, and the replay's conservative bound refuses 82 of today's 279 fixes; the resolver's own decorrelated variances
  are needed (a measure-only log line in stage 2's first build) before the form can be judged.
- **Gate 2 (position sigma): no separate form.** On the simulator its refusals, when the search runs, end at the ratio
  test (123 calls); it goes with gate 3.
- **Gate 6 (post-fit path): not a gate change.** The floor neither helps the slips (no row reaches the gate) nor gains on
  the 85 starts when off (two starts worse). The data point instead at an epoch-level test of the variance factor (RMS
  of the normalized residuals 2 to 3.5 times its pre-slip value at every injected slip) and at the response itself
  (three softenings followed by a reset, WUH2 day 146 05:31:00): a question for the author before any code.
- **Not written:** stage 2's code. The managing session allowed it to be written now; it is left for the turn that
  follows the baseline row's re-run on the repaired network, when stage 2's first build adds the measure-only line gate
  3 needs.

## 6. Stage 2 code (2026-12-01, evening; written, compile check queued, no run)

The managing session's rulings on section 5: the quarter-cycle floor of the post-fit test stays (with it off 82 of the
85 starts are identical and two worse), gate 3 waits for its log line of the decorrelated variances, gate 2 has no form
of its own. The user items are adopted one at a time after card SMK: gate 1 (item G1), then gates 4 and 5 together
(item G2). Branch `user/fixing-gates-2026-12-01` (from e322f42, card SMK on the new base), worktree
`D:/GnssProcessorSupport/worktrees/dfg`.

| item | gate | key (`estimation.ambiguity_resolution.`) | form in the code |
|---|---|---|---|
| G1 | 1, ratio upper bound 1e4 | `no_ratio_upper_bound` | a ratio above `ratio_upper_bound` refuses nothing in the full-set battery, in the check after the search and in the partial-subset gates; the call goes on to the success-rate and pair tests and is counted. The unheld search (off in the reference files) keeps its own degeneracy test |
| G2 | 4, pair fraction 0.15 | `nl_pair_sigma_test` | refuse when max_k \|frac_k\| / (c s_k) > z, z the normal quantile for alpha / (2 n), s_k the formal sigma before the 0.04 floor (the diagonal of the searched matrix is kept before the floor is added), c the class's narrow-lane scale; the partial-subset path keeps the fixed cap (off in the reference files) |
| G2 | 5, wide-lane admission 0.40 | `wl_admit_sigma_test` | the code admits W0 when \|d\| <= z c_w sigma_w and 1 - \|d\| >= z c_w sigma_w, z the normal quantile for alpha / 2; in the wide-lane decision (`decideWlBranch`, the reference files' path) and in the plain float test |
| G2 | shared | `gate_alpha` (0.01), `nl_sigma_scale_by_receiver_class`, `wl_sigma_scale_by_receiver_class` (empty) | the class is the first word of the header's receiver type; the engine looks it up at the resolver's construction (`RealTimeEngine::applyReceiverClassScales`) and uses max(value, 1); a receiver without an entry is tested on its formal sigma and the line says so |

**One change from the replayed form of gate 5.** The fixed rule excluded the neighbouring integer by construction
(\|d\| + 3 sigma_w <= 0.40 puts W1 more than 0.6 + 3 sigma_w away); the replayed form of section 5.5 did not, and it is
the source of the 5 differing rows there. The code adds the neighbour condition at the same reach. The replay with it
(`_user/dfg/replay_nb.py`, the same calls): 5,692 of the 8,955 refused rows admitted, 3,093 without a later integer,
2,599 agreeing with it, 0 differing (without it: 7,824 admitted, 5 differing); the simulator's 22 refused rows are
admitted with or without it, all agreeing with the truth. The count of admitted rows the form would refuse (981 of
97,925) was read without the neighbour condition and can only rise with it; it is read again from the run-end counters.

Telemetry (standing invariant 4): one run-end line, `Fixing-gate forms`, written only when a key is armed: searches
passed on above the old bound; pair-test calls, refusals, refusals the cap would have admitted, admissions the cap
would have refused and pairs without a scale; wide-lane rows, admissions the fixed rule would have refused and
refusals it would have admitted; the scales and alpha. A `PAIRSIGMA` debug line per tested call. Unit suite
`FixingGateForms` (8 cases: the quantile against the table, the pair test in each fraction's own sigma, the threshold's
growth with n, no scale counted and not tested, the neighbour condition, the class lookup, the wide-lane decision with
the form off and on); `AmbiguityResolverSetupTest` covers the four copied fields. Six ledger rows (three UNVALIDATED
keys, three PARAM). Not covered: the post-processing PPP path (`PppSetup`) builds its resolver without the class
lookup, so an armed form there runs at scale 1.

**Bars on the new base.** Section 4's bars stand, with the baseline of v2 re-pointed at the turn to the reference row
the managing session names (`agu3_rusdx` or `agu3_rsfcx` on the products `_rap_usd_*_6` or `_rap_sfc_*_6`), its
settled error, time to 10 cm and hold share taken from that row, and the class scales set in each arm from section
5.4's values (JAVAD 2.08 / 2.93, SEPT 1.39 / 1.34, TRIMBLE 2.05 / 1.73; LEICA without an entry, formal sigma).
Order: G1 (v0, v1, v2 with `no_ratio_upper_bound` alone), then G2 (the two G2 keys together). No run before the turn.

## 7. Plan: the user's overall test with a robust variance factor (2026-12-01, night; plan and replay, not built)

**The hole (section 5.7).** An injected slip on a held satellite raises the epoch's residual level 2 to 3.5 times, no
single row reaches the gate of 6, and the holds keep wrong integers (40 to 275 wrong held samples per run). The
author's wish of the day: "I prefer a statistical (robust) method".

**Design (DIA, Baarda / Teunissen, on the innovations of the update):**
1. **Detection.** The local overall model test on the epoch's innovations v = y - H x^- (the predicted residuals, before
   the update spreads a fault over every state), T = v^T Q_v^-1 v / (m s0^2), Q_v = R + H P^- H^T, m rows. The variance
   factor s0^2 is robust and the filter's own: the median of T over the previous W epochs (W from the stated
   level, about 20), so a mis-scaled R does not trip it every epoch and a single fault does not raise it. Under H0,
   m T ~ chi^2(m); critical value chi^2_{1-alpha}(m) / m at a stated alpha per epoch (0.001), computed in the code.
2. **Identification.** The w-test of each satellite's slip hypothesis: c_i the unit vector of satellite i's phase rows
   (a two-signal slip is a two-dimensional hypothesis, tested as chi^2(2) at alpha_0, with alpha_0 tied to alpha by a
   common power gamma = 0.8, Baarda's B-method). The largest statistic names the satellite.
3. **Adaptation.** Reset the named satellite's ambiguities (both signals, its holds released) and repeat the update on
   the same epoch; re-test; at most one pass per satellite, then the epoch's remaining fault is a reset of every
   flagged row. Counters at both edges (standing invariant 7): epochs tripped, satellites named, repeats, epochs left
   unresolved.
4. **Smallest detectable slip.** MDB_i = sqrt(lambda_0) x sigma of satellite i's innovation, lambda_0 = (z_{alpha_0/2} +
   z_gamma)^2 = 17.07 at alpha_0 0.001, gamma 0.8 (11.68 at 0.01). With the reference files' phase sigma (2 mm at the
   zenith, the elevation weighting of the filter), a between-satellite row of a held satellite has an innovation sigma
   of about 4 to 8 mm from 60 to 15 degrees: MDB about 17 to 33 mm, against 190 mm (one cycle of L1C) and 244 mm (one
   cycle of L2W). Every one-cycle slip is detectable on the innovations, by a factor of 6 or more; the values are
   computed from each row's own sigma in the code, not taken from this sentence.

**Replay on the stage-1 slip arms** (`_user/dfg/overall_replay.py`). The logs hold only the post-fit form (the
'Residual summary' line: RMS and max of the standardized post-fit residuals per epoch), so this replay tests the
weaker form, the overall test on post-fit residuals with the same robust factor (median of the previous 20 epochs):

| arm (slip at 04:30:00) | alpha 0.001: verdict 04:30:00, :30, 04:31:00, :30 | max\|w\| at 04:30:00 (gate 6) |
|---|---|---|
| G12 (pivot) (1,1) | detect, detect, detect, detect (T 4.9 to 5.8, crit 2.03) | 4.98 |
| G12 (3,4) | detect x4 (T 3.2 to 4.3) | 3.54 |
| G12 (4,5) | pass, detect, detect, detect (T 1.9, 3.9, 3.6, 4.8) | 2.27 |
| G24 (1,1) | detect, pass, detect, detect (T 3.2, 2.0, 2.6, 2.1) | 3.70 |
| G24 (3,4) | pass x4 (T 1.4, 0.9, 1.6, 1.5) | 2.10 |
| G24 (4,5) | pass x4 (T 2.0, 0.9, 1.8, 1.4) | 2.39 |

False alarms from 03:30 to 04:29:30 (the same stream in every arm): 4 of 120 epochs (3.3 %) at alpha 0.001 and 13 of
120 (10.8 %) at 0.01. The post-fit form is therefore neither calibrated (the rows are correlated and the residuals
standardized by their diagonal only) nor powerful on a non-pivot satellite (the update has absorbed the slip). Both
are why the design tests the innovations with their full Q_v. What a build needs first, measure-only and identical
when off: one line per epoch with m, T, its critical value and the robust factor, and per row the innovation and its
sigma, so that the innovation form can be replayed on the same arms before the test acts.

## 8. Gates 4 and 5, measure only (2026-12-01, night)

**Where the class scales come from, and what a receiver outside the tables gets.** Each value in
`nl_sigma_scale_by_receiver_class` and `wl_sigma_scale_by_receiver_class` is the ratio of a receiver class's empirical
error to the filter's formal sigma, measured on the five 2026 days (143 to 147) from the recorded resolver calls of the
85 fixing starts (section 5.4): for every new arc that later held an integer, the float's distance from that integer
divided by its formal sigma, pooled per class (the first word of the RINEX receiver type), scale = median |e| / 0.6745.
The 17 receivers fall in four classes: JAVAD (6 receivers: 2.08 narrow lane, 2.93 wide lane), SEPT (5: 1.39, 1.34),
TRIMBLE (5: 2.05, 1.73), LEICA (1, SCRZ: no entry). The values are therefore fitted to past days, and to few
receivers per class: they are the part of these forms that needs the author's eye, and why gates 4 and 5 are not sent
for adoption. A receiver type whose first word is not in a table, or a stream that gives no receiver type, is tested
on its formal sigma (scale 1); the engine writes one line at the start naming the receiver, its class and "no class
entry: formal sigma". A value under 1 is used as 1, so a table can only widen a test, never narrow it below the
filter's own model. A form that needs no table would take the scale from the user's own recent arcs instead (the
running ratio of the residuals of its held arcs to their formal sigma); that is not built.

**First field case for the plan of section 7 (added the same night).** WUH2, 2026 day 146, 05:14:30: the setting G09
(18.5 degrees, lost at 05:15:00) carries a code jump of about 1 m on one epoch (C2W minus C1C moves 1.04 m in 30 s,
C1W minus C1C goes from 0.05 to 0.58 m). Both the fixing and the never-fixing user move to 0.24 m for that epoch
(card SMK section 8, u3). The overall test on the innovations must trip at 05:14:30 and the worst-row identification
must name G09's code rows (a code-row hypothesis beside the phase-slip hypotheses), with the adaptation a
down-weighting or exclusion of that row for the epoch, not an ambiguity reset. It stands beside the injected slips as
a case the replay of the innovation form has to pass.

## 9. G1 (gate 1, no ratio upper bound): short checks (2026-12-01, night)

Engine `gates/exe/x64-Release/gnss_processor_dfg1201.exe` (sha256[:16] 3f1d7cd198633a7d), Release, from c7aa042 (this
branch with card SMK's bound of e72da83 merged in; every key of both cards off unless named). Arms: the reference
start's config with only `estimation.ambiguity_resolution.no_ratio_upper_bound` changed.

- **v0, identical with the key off: met.** `dfg1_id_<ds>` against `agu3_rsfcx_<ds>`: RESULT IDENTICAL on 146 WUH2,
  146 CHTI, 147 CIBG (`nom_td_gate.py --whole --no-arm-check`).
- **v1, the simulator user, 0 wrong: met.** `_rap_usdul_s_x` with the key on, on the plain products and on card SMK's
  three doctored streams (pm0, ps1, nm0; the SMK key off): 2,492, 2,448, 2,448 and 2,476 held samples checked against
  the truth, 0 wrong; pair-free 0 wrong. The gate passed on 174 to 179 searches above the old bound per run.
- **The 17 receivers of day 146, key on against `agu3_rsfcx_146_*`: met.** The gate acts at 14 (24 to 244 searches
  above 1e4 passed on); settled changes from -0.04 to +0.01 cm, times to 10 and 5 cm and the hold share unchanged at
  every receiver (the passed searches re-confirm integers already held, as section 5.2 found). The three starts where
  it never acted (chti, dav1, utqi): every product and trace identical to the reference start; stdout differs only by
  the key's two lines (the configuration notice and the run-end line).

## 10. The overall test replayed on the innovations (2026-12-01, night; replay only, not built)

The INNOV line (`estimation.log_innovation_test`, log only; commit 396c749, engine `gnss_processor_dfg1201c.exe`
sha256[:16] 6d7a785c3c9565a2; identity with both log keys off: RESULT IDENTICAL on 146 WUH2) gives per update the
overall statistic T = v^T S^-1 v with S = H P^- H^T + R, each row's w-test, and each satellite's two-signal phase-slip
statistic T_sat (chi-square with 2 degrees of freedom under H0). Arms: the stage-1 slip arms with the key
(`dfg5_s_<sat>_<n1n2>`), the same simulator user without a slip (`dfg5_s_none2`), WUH2 day 146 (`dfg5_w_146_wuh2b`).
Replay: `_user/dfg/innov_replay.py`, alpha 0.001 per epoch, alpha_0 = alpha / (number of hypotheses), power 0.8.

**What the innovations show.** Every row's innovation sigma is 30 to 65 m: the user's position is re-seeded each epoch
(kinematic), so S is dominated by the position and a single satellite's fault is shared with it. The overall
statistic T / m is therefore weak (1.2 to 2.4 at the slip epochs); the satellite statistic is not:

| arm, slip at 04:30:00 | T_sat of the slipped satellite | its own null, 99.9 % | named at the slip epoch | detectable at |
|---|---|---|---|---|
| G24 (1,1) | 31.8 | 3.5 | G24 | 0.95 x the slip |
| G24 (4,5) | 21.3 | 3.5 | G24 | 1.18 x |
| G24 (3,4) | 12.2 | 3.5 | G24 | 1.62 x |
| G12, the pivot (1,1) | 46.4 | 4.6 | G12 | 0.78 x |
| G12 (4,5) | 54.0 | 4.6 | G12 | 0.72 x |
| G12 (3,4) | 53.4 | 4.6 | G12 | 0.72 x |

"Detectable at" is sqrt(lambda_0 / (T_sat - 2)), lambda_0 = 26.8 (chi-square 2, alpha_0 5e-5, power 0.8): the slip
size, as a multiple of the injected one, that the satellite test would catch with probability 0.8. The pairs (4,5)
and (3,4) are the classic weak ones: their ionosphere-free effect is 5 and 6 cm (4 x 0.190 x 2.546 - 5 x 0.244 x
1.546 = 0.050 m) and their geometry-free part goes into the free slant ionosphere. The satellite named is right at
the slip epoch in 6 of 6 arms. Null epochs (03:00 to 04:29:30 and the slip-free run): the formal overall test (A) 0
false alarms in 179 + 360 epochs; with the robust factor (B) 4 of 360 (1.1 %, above the stated 0.1 %); with the
rows read against Student's t (C) 0.

**WUH2, 05:14:30 (the G09 field case).** G09's phase rows are inconsistent before the code jump: L1C innovation -0.38 m,
|w| 19 at 05:14:00, its T_sat null 99.9 % at 142 over the run, and at 05:14:30 T_sat 210 with |w| 14.5: the
identification names G09 at the event, but for a standing phase misfit. The code jump itself, C2W innovation +1.98 m,
has |w| 2.3: on this user a code step's detectable size is about sqrt(24.2) / 2.3 x 1.98 m = 4.2 m, so a 1 m code step
on one satellite is not detectable at its epoch while the position is re-seeded each epoch. The field false-alarm
rate over the 268 epochs before 05:14:30 is 5.2 % (A), 8.6 % (B), 4.9 % (C), at a stated 0.1 %: the field
innovations have a heavy tail (and G09's misfit is in them).

**Answers for the plan (the author's standard: statistic, null distribution, level, detectable error, from the first
epochs).**
- Statistic: the per-satellite slip statistic T_sat = b^T N^-1 b (b = C^T S^-1 v, N = C^T S^-1 C) over its phase
  signals, and the per-row w-test for code rows; the overall T only as a gate before them. On a user whose position is
  re-seeded each epoch the overall test is the weaker of the two by a factor of 5 to 20 in this replay.
- Null distribution: chi-square(q) for T_sat and N(0,1) for w with S as stated, from the receiver's first epoch (no
  history needed). The tail is the problem the field shows (5 % false alarms at 0.1 %). Where the scale comes from:
  each satellite's own recent statistics (the median of its T_sat / q over the previous 20 epochs as its variance
  factor, falling back to 1, the stated S, until it has 20) rather than the epoch's cross-section of about 9 satellites,
  which is at the small-sample limit (the network side's Student t fallback with 3 degrees of freedom from 8 links is
  the alternative, at a loss of power). A satellite with a standing misfit (G09 here) then carries its own scale, and
  the standing misfit is a separate event to report (its own counter), not silenced.
- Level: alpha 0.001 per epoch, split over the hypotheses (alpha_0 about 3e-5 for 9 satellites and 30 rows).
- Detectable error on this user: a non-pivot slip of (1,1) at about its own size, (4,5) at 1.2 times, (3,4) at 1.6
  times (that is not detectable as a (3,4) with power 0.8); pivot slips at 0.7 to 0.8 times; a code step on one
  satellite at about 4 m. A user whose position carries a dynamic model (static, or a velocity model) shares less of a
  fault with the position; the numbers above are the kinematic re-seeded user's.
- First field case: G09 at WUH2 is caught at 05:14:30 for its phase misfit, not for the 1 m code step, which this user
  cannot see. Next, measure only: the per-satellite variance factor above on the same arms, before anything acts.

## 11. Field case: WUH2, 2026 day 147, 05:10:00 (identification and gate 2; measure only)

Card SMK's key kept G06 at the gross line-of-sight mark of 05:09:30 (residual 0.021 cycle, bound 0.036); with the key the
start loses every hold at 05:10:00 and never fixes again (+0.71 cm settled, -41.7 points of hold share). Diagnostic run
`dfgd_147_wuh2` (the integration session's key-on start `agu3_rsmkx_147_wuh2` with the filter logger at debug and
the innovation line; engine dfg1201c; identical errors and holds to that start):

- **The event is a slip of G09 at WUH2**, the setting satellite (L1 lost at 05:10:30): its geometry-free phase jumps
  0.334 m at 05:10:00 against a trend of 0.015 m per epoch, with the Melbourne-Wubbena combination unchanged (an
  equal-cycle slip). G06 and the pivot G21 are quiet in the data (geometry-free within 1 cm of trend).
- **The innovations name G09.** The overall statistic rises from 24 (m 34) at 05:09:30 to 895; the satellite slip
  statistics are G09 878, G06 524, G25 159, G19 128, G21 126, G11 48.
- **The post-fit identification names G06.** The post-fit test softens the largest rows first (Huber R-inflation of
  G09 and G06 rows on two passes), after which the largest standardized residual is G06 L1C (|s| 10.1, -77 mm), held
  tight by the keep; the response resets G06 L1C, then G11 and G25, and the partner-signal rule refloats their L2W.
  G09 is not reset: its slipped L2W stays held until it sets. In the reference start G06 was floating (reset at the
  mark) and the same response reset G09, correctly.
- **So the keep was right and the identification was wrong**: the post-fit worst-row rule after Huber softening moves
  a fault to whichever satellite is held tightest. The satellite statistic on the innovations (section 10) names the
  slipped satellite here as on the simulator. Second field case for section 7.
- **Gate 2 then keeps the receiver unfixed for 50 minutes.** With every hold gone the float position sigma stays at
  0.055 to 0.063 m against the fixed 0.05 m, and every search is skipped to the end of the run. Measure-only run
  `dfgd_147_wuh2_g2` (the same start with gate 2 lifted and the search-spectrum line): searches resume and the first
  new hold is at 05:16:30; after 05:10 the hold share is 86 % against 0 % (the reference without the key: 100 %), the
  median 3D error 0.101 m against 0.189 m (reference 0.099 m). The search-spectrum lines show what decided the
  delay instead: the bootstrap success rate on the floored matrix rises from 0.983 at 05:13:00 to 0.994 at 05:14:00
  and passes 0.999 by 05:16:30 (ratios 140 to 790); a test in the search's own terms, its success rate at the stated
  0.999, would have taken the place of gate 2 here and fixed six minutes after the event rather than never.

## 12. The per-satellite variance factor as a test: the stated rate is not held (2026-12-02, night; replay only)

`_user/dfg/satfactor_replay.py`, `satfactor_nu.py`, `satfactor_pooled.py`; arms of section 10 plus the 16 other
receivers of day 146 with the innovation line (`dfg5_w_146_<site>b`, one run per ticket at priority 3), 6,027 field
epochs. Test: F_s = (T_s / q) / f_s against F(q, nu) at alpha_0 = 0.001 / (satellites at the epoch), f_s the median
of the satellite's last W values of T_s / q over the median of chi2(q)/q, nu = 0.961 W (the median's efficiency for
chi2(2)/2), the stated S (chi2(q)/q) until the satellite has W values.

| W | 10 | 14 | 16 | 18 | 20 | 30 | 40 |
|---|---|---|---|---|---|---|---|
| lambda_0 (power 0.8) | 76.3 | 53.7 | 48.3 | 44.6 | 41.9 | 34.9 | 32.0 |
| non-pivot (1,1), detectable at | 1.36x | 1.03x | 0.88x | 0.74x | 0.71x | 0.65x | 0.62x |
| non-pivot (3,4) | 2.28x | 1.72x | 1.46x | 1.22x | 1.17x | 1.06x | 1.02x |
| non-pivot (4,5) | 1.68x | 1.27x | 1.08x | 0.91x | 0.87x | 0.79x | 0.76x |
| pivot (1,1) / (3,4) / (4,5) | 1.32 / 1.23 / 1.22x | 0.95 / 0.89 / 0.88x | 0.80 / 0.75 / 0.74x | 0.74 / 0.69 / 0.69x | 0.67 / 0.62 / 0.62x | 0.56 / 0.52 / 0.52x | 0.49 / 0.46 / 0.46x |
| field false alarms, stated 0.1 % | 1.29 % (1.02 to 1.61) | 1.43 % | 1.56 % | 1.64 % | 1.81 % (1.49 to 2.18) | 2.06 % | 2.16 % |
| simulator null (360 epochs) | 13 | 18 | 18 | 20 | 20 | 23 | 29 |

By the power rule (the shortest W at which a non-pivot (1,1) slip is caught at its own size with power 0.8) W would be
14 to 16. The stated rate is not met at any W: the field rate is 13 to 22 times the stated 0.001, its 95 % interval
far from it, and it rises with W (the median of a satellite's own recent values runs low, factors of 0.2 to 0.6: the
statistic is time-correlated and heavy-tailed, not chi-square with a steady scale). Fitting the degrees of freedom to
the data does not cure it: with nu lowered to 1 the field rate falls only to 0.55 %, a floor set by the satellites
still on the stated S (their first W epochs and newly risen satellites), where the stated S is itself too optimistic
on the field. A receiver-wide pooled factor gives 5.5 % (field) and 11 of 360 (simulator), the hybrid (own factor once
it has W values, pooled before) 2.9 % and 26 of 360. So the test is not built.

**What does hold: the identification.** Every form names the slipped satellite in all six simulator arms. The pooled
form names G09 at WUH2 day 146 at 05:14:00 and 05:14:30, the hybrid G09 at 05:14:00 and G11 at 05:14:30, and on day 147
the innovations name G09 first at 05:10:00 (section 11). **Next form, proposed:** identification only. The existing
post-fit test keeps deciding when to act (its rate is what it is today), and when it acts, the satellite to reset is
the one with the largest innovation slip statistic T_s (full S) at that epoch, not the largest post-fit row after
Huber softening. No new false-alarm rate is introduced, and the WUH2 day-147 case (G06, G11, G25 reset; the slipped G09
left held) is exactly what it changes. A detection test on the innovations needs first a noise model whose field
tail is right (the phase and code sigmas of low-elevation rows, where the false alarms concentrate: CEDU, SCRZ, WUH2,
ASCG carry 52 to 73 % of them, by W).

## 13. G3 (gate 2 replaced by the search's success rate): short checks (2026-12-02)

Key `estimation.ambiguity_resolution.success_rate_replaces_sigma_gate` (commit 73202ff): when the float position
sigma exceeds `max_position_sigma_m`, the search is not skipped but passed on to the success-rate test already in the
battery (bootstrap success rate on the floored matrix at its stated 0.999). Engine `gnss_processor_dfg1201d.exe`
(sha256[:16] bc4d60f4d256b275). Arms: the integration session's gate-1 starts `agu3_rdfgx_*` (gate-1 and SMK keys on)
with only this key changed; priority 3; tools `_user/dfg/make_g3.py`, `grade_dfg.py`, `_user/wcm/grade_u2b.py`.

- **Identity, key off** (`dfg3_id_{147_wuh2,146_chti,147_cibg}` against `agu3_rdfgx_*`, `nom_td_gate.py --whole
  --no-arm-check`): every CSV trace identical. The logs differ only in wall-clock lines, the new first clause of the
  run-end "Fixing-gate forms" line, and two lines from the base engine's newer integration tree (one more ledger row,
  `files.enable_product_parse_cache`, and the product-cache orbit count it prints).
- **Simulator user** (`dfg3_s_{plain,pm0,ps1,nm0}`, gate-1, SMK and G3 keys): truth audit 0 wrong in every arm
  (2,492, 2,492, 2,448, 2,492 checked samples); the pair-free tool 0 wrong.
- **WUH2 day 147** (`dfg3_x_147_wuh2`): first hold after the 05:10:00 slip at 05:16:30 (base: never); hold share after
  05:10 87.0 % against 0 %; settled 7.56 cm against 8.35 cm; median 3D after 05:10 0.098 m.
- **The 17 receivers of day 147** (`dfg3_x_147_*` against `agu3_rdfgx_147_*`): the key passes 61 to 174 searches on to
  the success-rate test in every start; settled worse by more than 0.3 cm: none (largest +0.05 cm, ARHT, whose 5 cm
  time falls from 58.0 to 52.5 min); 15 of 17 unchanged in settled error, minutes to 10 cm and 5 cm; hold share up at
  ARHT (+2.2), BAKE (+2.2), DAV1 (+0.3), WUH2 (+24.2). Table: `_user/dfg/g3_t2_147.txt`.

Every bar of the order met. Sent to the integration session for adoption after gate 1.

## 14. The identification step ahead of the post-fit reset: short checks (2026-12-02)

Key `estimation.innovation_identification` (commits dc4a8ad, eebf33d; `filter/InnovationIdentification.hpp`). The
post-fit test keeps deciding when to act. When it acts on a phase row, the reset goes to the satellite with the
largest innovation slip statistic T_s, provided that satellite stands clear; otherwise today's worst-row rule acts.
**"Clear" is the conditional step of DIA, with no ratio and no fitted number:** T_A exceeds its chi-square point
chi2_{1-alpha_0}(q_A), and with A's slip in the model no other satellite's added statistic T_{B|A} = T_{AB} - T_A
exceeds chi2_{1-alpha_0}(q_B), where alpha_0 = 0.001 / (number of satellites). Today's rule also acts when the named
satellite is the pivot, when its slip estimate is under the quarter-cycle floor on every signal, or when the epoch's
identity has already been used once. Both branches are counted on the run-end line (`rt_engine.log`,
"Innovation identification: ..."; printed by the real-time engine since eebf33d). Engines
`gnss_processor_dfg1202e.exe` (sha256[:16] 886ac0aae195bcac) for the checks and `gnss_processor_dfg1202f.exe`
(5c0e644f23916eb9, with the run-end line) for the confirmation starts. Arms: G3's starts (section 13) with only this
key changed; priority 3; tools `_user/dfg/make_g4.py`, `grade_dfg.py`, `grade_slip.py`.

- **Identity, key off** (`dfg4_id_{147_wuh2,146_chti,147_cibg}` against G3's starts on G3's engine): every file
  identical, stdout included. With dfg1202f (`dfg4k_*` against `dfg4_*`): every trace identical; the logs add the
  run-end line only.
- **The six simulator slip arms** (`dfg4_s_{g24,g12}_{11,34,45}` against `dfg5_s_*`): the identification names the
  slipped satellite at 04:30:00 in all six and stands clear in five (G24 (3,4): T 12.2 under its point 18.0; runner-up
  conditionals 1.9 to 2.6 against 18.0). **But the post-fit test never acts in these arms** (no row reaches its gate
  of 6; section 5.7 (ii)), so the key never acts there either: outputs equal to the base, wrong holds unchanged (40,
  40, 40 on G24; 224, 224, 275 on the pivot), and no reset at 04:30:00. The order's bar, 0 wrong holds and the slipped
  satellite reset at its epoch, is **not met, and it cannot be met by an identification-only form**: these slips go
  undetected rather than misidentified. Meeting it needs a trigger, a detection test (section 12; the finding below).
- **WUH2 day 147** (`dfg4_x_147_wuh2`; the reruns `dfg4j_*` with the filter log on): at 05:10:00 the key resets G09,
  the satellite that slipped (T 878.4, point 18.4; runner-up G11 at 1.1), instead of G06, G11 and G25. The holds stay
  on after 05:10 (100 % of epochs against 87 %; G3's start was unfixed until 05:16:30); the largest 3D error after
  05:10 is 0.529 m against 1.962 m; settled 7.70 cm against 7.56 cm (+0.14). Run-end line: 360 epochs tested, 19 with a
  satellite clear; 11 post-fit actions on the named satellite, 0 left to today's rule.
- **WUH2 day 146** (`dfg4_x_146_wuh2`): G09 reset at 05:13:30 (T 239.4); settled 10.39 cm against 10.71 cm; the
  largest error after 05:14 is 0.378 m against 0.519 m. Run-end line: 42 epochs clear, 13 actions on the named
  satellite, 0 to today's rule.
- **The 34 receivers of days 146 and 147** (`dfg4_x_*` against `dfg3_x_*`): the key changes the output of three
  (WUH2 on both days, QUIN on day 146: one action, G06 at 03:56:00, settled +0.01 cm); the other 31 are identical.
  None is worse than 0.3 cm settled. Tables: `_user/dfg/ident_t2_146.txt`, `ident_t2_147.txt`; simulator:
  `ident_sim.txt`.

On the field the identification behaves as designed (it fixes the day-147 defect of section 11, and every action of
these starts went to a satellite that stood clear). The simulator bar is the one not met, for the reason above.

**Finding for the author.** A detection test on the innovations waits for a noise model that is true on the field:
four receivers (CEDU, SCRZ, WUH2, ASCG) carry 52 to 73 % of the alarms of section 12, and the stated S is optimistic
there. The run-end counts above say the same in other words: on WUH2 day 146, 42 epochs have a satellite clear and
only 13 of them see a post-fit action. This belongs with the stochastic table by identity (noise by system,
frequency, channel and generation), not with these fixes; the simulator slips of section 5.7 stay undetected until
then.
