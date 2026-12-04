# L5T2: the three-carrier slip test at the user (continuation of card L5T)

**STATUS**

- **id:** L5T2
- **topic:** slip
- **status:** open
- **summary:** Continuation of card [L5T](L5T-L1-L2-L5-THREE-CARRIER.md) at 53 KB. The same test at the user, in the real-time engine's slip seam: the epoch step of IF(L1,L2) - IF(L1,L5) per GPS satellite with phase on bands 1, 2 and 5, against the receiver's own three-band satellites, in the satellite's own variance over its last m values; the same hold, spike and step decision; a rule for which ambiguities are reset (reset, not repair). Key `estimation.cycle_slip.three_carrier_m` (default 0, off). Built and unit-checked 2026-12-02. Evening: the code-outlier wave-off moved under its own switch (`estimation.cycle_slip.three_carrier_code_outlier`, default off); key-off identity by run on a reference user start; on the three-carrier truth bed the user's existing responses (the resolver's release, the MW pairs with L5) already reset all of card DFG's injected slips at their own epoch, so the test adds no detection there, costs 0.50 false three-carrier resets per 1,000 satellite-epochs and one epoch on a held (1,0,0); the field reading not obtained (the user took no L5 phase on the products tried); not adopted. 2026-12-03: the cold form moved to the small cross-section (3 satellites, where the old fit needed 8); on held L5 products WTZZ00DEU is tested at 1,141 of 1,158 steps (none on 12-02) and BAKE00CAN's untested steps fall from 700 to 19; key 0 byte-identical across engines; 4 warm-form false alarms in 2,477 warm tests (the design rate), one resetting three carriers; no held integer changed.
- **dates in the text:** 2026-12-02, 2026-12-03
- **knobs / posture:** none armed. New keys `estimation.cycle_slip.three_carrier_m` (default 0) and `estimation.cycle_slip.three_carrier_code_outlier` (default false), ledger UNVALIDATED.
- **code:** branch `qc/l5-three-carrier-2026-12-02`, worktree `D:/GnssProcessorSupport/worktrees/l5_three`: `src/core/realtime/RealTimeEngineSlipQc.cpp` (the test and response stages and the summary line), one call in `RealTimeEngineEstimate.cpp` (the held rows into the update's exclusions), the summary at the three run tails, the config key; the arc state, the per-link result and the counters are card L5T's types (`network/slip/ThreeCarrier.hpp`).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_tc5id{0,1}_147_bake`, `_rap_tc5u{0,4}_*`, `_rap_tc5uw_*`, `_rap_tc5f{0,4}_146_{wtzz,bake}`; scripts `D:/GnssProcessorSupport/gates/l5_three/run2/`; 2026-12-03 `_rap_tc6k{0,4}_146_{wtzz,bake}`, scripts `D:/GnssProcessorSupport/gates/l5_three/run3/`; code on branch `qc/l5t2-on-int-2026-12-03` (worktree `l5t2_m`, the cold start e83fd6f).
- **source:** the managing session's order of 2026-12-02 13:40 (`local_b007c645`): "THE THREE-CARRIER TEST AT THE USER, default off, in the user's slip seam ... Why: an open finding of the lineage is that the user misses injected slips on the simulator entirely. This is the candidate for the 21 satellites with L5."

**Outcome.** Built and unit-checked; not run. The bed exists without a new ladder: the user's injected slips of card DFG (SZZ000SIM, G24 and G12, (4,5), (1,1), (3,4) on L1C and L2W at 04:30, `D:/GnssProcessorSupport/runs_gps/_user/dfg/inject_slip.py`) sit on a RINEX file that carries L5Q, so a three-carrier user sees them as (4,5,0), (1,1,0), (3,4,0), steps of D of -1.67, -0.32 and -1.35 m. The user's rule differs from the network's in one place: a held step resets L1, L2 and L5, because the user has no ionosphere-free L1/L2 detector and its MW is blind to these three classes.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. The bed (checked before the build)

- The ladder of `_rap_usd_lad_s_6` is network-side (`network.inject.events` at S01000SIM, S15000SIM, S30000SIM,
  L1C and L2W only) and does not touch the user's input.
- The user-side slips are the gps-user worker's: `inject_slip.py <sat> <n1> <n2> <hh:mm:ss> <tag>` copies SZZ000SIM's
  RINEX with a persistent, unflagged slip on L1C and L2W (L5Q untouched); slips at 04:30:00 of 2024 day 129 on G24
  (not a pivot) and G12 (a pivot), (4,5), (1,1), (3,4); files `_user/dfg/rinex/SZZ000SIM_{G12,G24}_{45,11,34}.rnx`.
  Card DFG section (ii) records the user missing all six ("none" on all six, wrong holds 40 of 524 on G24, 224 to 275
  on G12).
- The simulator's RINEX carries C1C, L1C, C2W, L2W, C5Q, L5Q for GPS.
- The truth bed (`_user/dfg/products_truth.py`, `tb_grade.py`; arms `_rap_tb6e_*` with three carriers on the truth
  product) isolates the user from the network.
- A slip on L5 too is one argument added to `inject_slip.py` (a copy of a 23 MB RINEX file per slip case); no new
  fixture is needed.

## 2. The user's rule

| this epoch | response |
|---|---|
| an MW mandate, the satellite's phase test ran and stayed quiet, no loss of lock | code outlier: the mandate's phase reset is skipped |
| loss of lock on L1 or L2 | the loss-of-lock mandate resets its signal; L5 is reset too (an equal slip is invisible to D) |
| loss of lock on L5 alone | L5 reset |
| D flag and an MW mandate (the phase confirms it) | L1, L2 and L5 reset now |
| D flag alone | HOLD: the satellite's three phase rows leave this epoch's update (a BSSD pivot's rows are kept), the ambiguities stay |
| a hold from the previous epoch | the two-epoch change under the flagged step's law: SPIKE (nothing reset) or STEP (L1, L2 and L5 reset) |
| a hold with no step at the next epoch | UNRESOLVED: L1, L2 and L5 reset |

- The difference from the network: there a held step refloats L5 alone, because IF-TD on L1/L2 would have flagged
  an L1/L2 slip. The user has no IF-TD, and its MW cannot see (1,1), (4,5) or (3,4). Resetting L5 alone would leave
  exactly the bed's slips in. The cost of resetting the three carriers is a clean L1/L2 reset when only L5 slipped.
- The cross-section is the receiver's own three-band satellites (4 to 9 with L5), so the cold Student t is fitted
  on 4 to 9 values and its nu is fixed cold; the own variance takes over after m = 4 values.
- Events: a log line and the satellite trace's consumer event column per edge (`tc_hold`, `tc_spike`, `tc_step`,
  `tc_unresolved`, `tc_reset`, `tc_lli12`, `tc_lli5`, `tc_code_outlier`); counters in one summary line at each run
  tail.

## 2026-12-02 (evening): the managing session's three objections, the runs, and what the bed shows

**Changes after the review of `29222df`.**
- `27bd577`: the code-outlier wave-off under its own switch `estimation.cycle_slip.three_carrier_code_outlier` (bool,
  default false, read only with `three_carrier_m`; ledger row UNVALIDATED), so the part that adds detection (D, the
  hold, the step) and the part that removes resets are measured apart.
- New unit case `AHeldPivotKeepsItsRowsAndIsCounted`.
- Build tree `run/l5t2-user-2026-12-02` (worktree `D:/GnssProcessorSupport/worktrees/l5t2_run`) = integration's
  `9460044` (engine int1201v, which holds `0f49238`) plus `29222df` and `27bd577` (`bc31226`; the generated ledger
  view and config dump regenerated). Engine `gnss_processor_l5t2a.exe` (sha256[:16] 6de4bc7ecc9ed996). Debug unit check
  of that tree: 181 passed, 0 failed (the user and network three-carrier suites, the innovation screen, the config
  dumps).
- Scripts and outputs: `D:/GnssProcessorSupport/gates/l5_three/run2/` (`make_arms.py`, `inject.py`, `tc5_grade.py`,
  `grade_six.txt`, `grade_b.txt`, `identity.txt`); `out_id/mw_count.txt`. Runs `D:/GnssProcessorSupport/runs_gps/_rap_tc5*`.

### Objection 3: key-off identity by run

`_rap_agu3_rpbx_147_bake`'s file run by `gnss_processor_int1201v.exe` (`_rap_tc5id0_147_bake`) and by this card's engine
with both keys off (`_rap_tc5id1_147_bake`): `closed_loop_trace.csv`, `closed_loop_sat_trace.csv` and
`consumer_replay_hourly.csv` byte-identical (the run is a user replay and writes no products file).

### The truth bed: the six injected slips and the clean file (key 4 against key 0, wave-off off)

The three-carrier truth-bed user (`_rap_tb6e_szz`'s file, the truth product, 6 h) with SZZ000SIM's RINEX replaced by
each of card DFG's six injected files. The grader (`tc5_grade.py`) is `tb_grade.py`'s rule with the truth integers moved
by the case's slip from 04:30:00 on (`tb_grade.py` itself does not know the injected slip).

| case | key 0: reset of the slipped satellite, wrong holds | key 4: reset, wrong holds | three-carrier edges on the slipped satellite (key 4) |
|---|---|---|---|
| G24 (4,5), (1,1), (3,4) | at the slip epoch (the resolver's release, variance 1e6), 0 wrong | at the slip epoch, 0 wrong | D flag with an MW mandate: L1, L2, L5 reset at once (`tc_reset`) |
| G12 (pivot) (4,5), (1,1), (3,4) | the pivot hands over to G25 at the slip epoch; G12 re-floated (variance 1e6), 0 wrong | the same handover; G12's new ambiguity starts at variance 0.0077 m^2 (not re-floated), 0 wrong | `tc_reset` on the pivot at the slip epoch; the resolver's release does not fire |
| clean | 0 wrong | 0 wrong | 10 flags in 6,004 tests (1.67 per 1,000), 7 spikes, 3 steps (3 false resets of three carriers, 0.50 per 1,000), held pivot rows kept 3 |

Position 3D median by hour, key 0 / key 4 (the same in every case to the millimetre, so set by the clean file's
events): 0.168 0.044 0.030 0.024 0.021 0.017 / 0.169 0.037 0.028 0.025 0.023 0.017 m.

- **The bed does not reproduce card DFG's misses.** On integration's tip with three carriers, the user's existing
  responses reset every injected slip at its own epoch with no wrong hold. Two things catch them:
  - the resolver's release (`AR release: 1 satellite(s), 3 ambiguity key(s) refloated`), the phase-innovation test of
    held satellites in the gps-user worker's fixing code;
  - the MW pairs with L5 (L1/L5, L2/L5), which see an L1/L2-only slip because the injection leaves L5 untouched.
- So the hypothesis "the user resets the ambiguities of the ladder's slips it holds through today" has nothing to
  improve on this bed: today already resets them.

### Objection 1(b): (7,1,0), (1,0,0) and a code outlier on G24, wave-off off and on

| case | key 0 | key 4, wave-off off | key 4, wave-off on |
|---|---|---|---|
| (7,1,0) (D 2.3 mm) | reset at the slip epoch (resolver's release), 0 wrong | the same | the three MW mandates waved off as code outliers (D quiet, p 0.61), and the resolver's release still re-floats G24 at the slip epoch; 0 wrong |
| (1,0,0) (D 54 mm) | reset at the slip epoch (resolver's release), 0 wrong | D holds G24 (p 4.9e-5), which keeps its phase rows out of the update, so the release does not see the slip; the next epoch resolves a step and resets the three carriers; 1 wrong held L1C sample before the reset | the same (D flagged, so no wave-off) |
| C1C +10 m for one epoch | nothing reset, 0 wrong; position at 04:30:00 0.050 m | the same, 0.051 m | 4 MW mandates waved off as code outliers; 0.046 m |

- **The wave-off has a tested backstop on this bed for a held satellite:** the resolver's release re-floated the
  (7,1,0) slip at its epoch with the wave-off on.
- **For a float satellite nothing covers it:** the release watches held satellites only. The objection stands there.
- **The hold costs the (1,0,0) case one epoch and one wrong held sample.** It hides a held satellite's slipped phase
  from the release, which would have caught it at once.

### Objection 1(c): what the wave-off is worth

The reference starts do not log MW mandates (`mw_slip_detector.log` is empty there, as the gps-user worker reported).
By replay from the RINEX files of the 17 held-out receivers, days 143 to 147, per 3 h window (`mw_count.py`; the user's
MW rule as replayed in card L5T):
- MW(1,2) firings on three-band satellites: median 0, mean 2.2, 90th percentile 8.
- Of them with D tested and quiet (the wave-off's targets): median 0, mean 1.2, 90th percentile 4.
- These concentrate at ASCG, SCRZ and UTQI. Overall 0.62 per 1,000 three-band satellite-epochs.
- A handful per 3 h start.

### Objection 1(d): the wave-off's future (proposal, not built)

The claim "this MW change is code" can be tested with the user's own pre-update innovation screen
(`realtime/InnovationScreen`): its statistic is the code row's standardized innovation against the predicted state,
with the screen's null and level. The proposal:
- defer an MW mandate with D quiet by one hold (the same mechanism as the D hold);
- wave it off only if the screen flags one of the pair's code rows at that epoch;
- otherwise reset at the next epoch.

Until then the switch stays off, its default.

### Objection 2: the pivot

- No pivot was held on the slip cases: the slip came with an MW mandate, so G12 was reset at once (`tc_reset`).
- That reset bypassed the resolver's release on the pivot. After the existing handover to G25, G12's ambiguity
  started at variance 0.0077 m^2 instead of being re-floated.
- No held integer went wrong. The position at 04:30:30 was 0.049 against 0.041 m (key 0), and the same from 04:31.
- The clean file kept 3 held pivot rows ("held pivot rows kept 3").
- The harm is not shown, but the mechanism differs from today's. The proposal is that a pivot is left to the
  existing path (the MW mandate, the handover, the release) whenever an MW mandate exists, and a pivot's lone D flag
  resets at once with no hold. Not built in this round.

### The field reading: not obtained

On the float-L5 products of day 146 (`_rap_gl5r_n146_2`, the gps-user worker's arm `_rap_l5t_n146`), the user modelled
no three-band satellite: 0 three-band satellite-epochs at WTZZ00DEU (5X, `_rap_tc5f{0,4}_146_wtzz`) and at BAKE00CAN
(5Q, `_rap_tc5f{0,4}_146_bake`). The cause, from the runs' logs: the products' L5 phase biases are unsettled (float L5), and the arm's `estimation.ambiguity_resolution.band5_unsettled_response` leaves every such satellite's third-signal phase out of the update (`Third-signal phase of G10 left out: its phase bias is unsettled`), so the test, which reads modelled phase, never sees L5 phase; keys 0 and 4 are identical. The reading
needs a product and an arm where the user's L5 phase is modelled; the network worker's newer day-146 products
(`_rap_gl5kf_n146_2` and others) are the candidates.

### Where this leaves the user test

- On the simulator's three-carrier truth bed the test adds no detection: the user's existing responses already reset
  every injected class at its own epoch.
- It costs false resets of three carriers (0.50 per 1,000 three-band satellite-epochs on the clean file) and, where
  it holds a held satellite, one epoch of delay on a slip the resolver's release would have caught.
- Where it could add something, an L1/L2/L5 slip invisible to the MW pairs with L5 on a float satellite, the bed has
  no case: every injected slip leaves L5 untouched.
- Not adopted. The next bed, if wanted:
  - slips on all three carriers (`inject.py slip <sat> n1 n2 n5`), for example (1,1,1) and (4,5,5), which MW with L5
    cannot see;
  - float satellites (a user without integer fixing);
  - the field reading on a product where the user takes L5 phase.

## 2026-12-02 (night): the field reading on held L5 phase biases

**Runs.** The managing session's order of 19:05: products `D:/GnssProcessorSupport/runs_gps/_rap_gl5ka_n146_6` (the
network worker's day-146 cascade, third-band held share 63 to 78 % by hour), WTZZ00DEU (5X) and BAKE00CAN (5Q), key 0
and key 4, from 03:00:15 (`network.start_offset_hours` 3.004167) for 2 h, `band5_unsettled_response` as in the base arm,
engine `gnss_processor_l5t2a.exe` (no build). Arms `D:/GnssProcessorSupport/runs_gps/_rap_tc5k{0,4}_146_{wtzz,bake}`
(base `_rap_l5t_n146`, each pair differing only in `estimation.cycle_slip.three_carrier_m`); every run exit 0; grader
`D:/GnssProcessorSupport/gates/l5_three/run2/fk_grade.py`, output `fk_grade.txt`. The engine reads the wire: the same
record kinds and keys as `_rap_gl5r_n146_2`, and 17,287 of its 29,967 L5 phase-bias rows carry an integer.

| receiver | three-band satellite-epochs | tests (own variance, cross-section) | not tested | flags (trips) | largest abs z | first hold | time to 10 cm | hold share | 3D median by hour |
|---|---|---|---|---|---|---|---|---|---|
| WTZZ00DEU (5X) | 1,178 | 0 (0, 0) | 1,158 | 0 | none | none | 96.5 min | 0 % | 0.150 0.089 m |
| BAKE00CAN (5Q) | 1,515 | 791 (751, 40) | 700 | 0 | 5.8 (G06) | 103.5 min | 40.5 min | 13.8 % | 0.186 0.023 m |

Times from the first epoch; time to 10 cm is the first epoch from which the 3D error stays at or below 0.10 m; hold
share is the share of epochs with a held integer. The first hold, time to 10 cm, hold share and position are those of
both keys: key 4 differs from key 0 in no output (`closed_loop_trace.csv`, `closed_loop_sat_trace.csv` and
`consumer_replay_hourly.csv` byte-identical at both receivers), so the held integers are the same and none differs.
No `tc_` event on any satellite, so the trips by satellite are none.

**Why the outputs are identical, from the counters.**
- No trip at either receiver: no flag, so no hold, no step and no reset.
- WTZZ00DEU was never tested. The cold test needs the receiver's own cross-section fit, which forms only with at least
  `kCrossSectionMin` = 8 three-band steps in one epoch (`network/qc/CrossSectionTest.hpp`); WTZZ00DEU modelled 4 to 6
  three-band satellites per epoch. The warm test needs 4 earlier tested values of the satellite's own, which only
  tests produce, so the warm path never starts either.
- BAKE00CAN reached 8 or 9 three-band satellites in 23 epochs; those gave 40 cold tests, and the arcs that passed them
  then gave 751 warm tests. The largest standardized change was 5.8 (G06), below the Student t(4) point at
  alpha 1e-3 (8.61).

**Reading.** On real L5 phase from a held network, the test raised no false flag at a 5Q receiver in 791 tests over
2 h. At a GPS-only 5X receiver with up to 6 three-band satellites it does nothing at all: the user's start-up rule,
taken from the network's form, needs a single-receiver cross-section of 8 that a GPS-only user rarely has. That is a
defect of the user form (a test that never starts), recorded here; a user start that does not wait on the
cross-section (for example the cold Student t on the receiver's own pool from fewer values, or the own variance seeded
from an elevation-dependent prior) is a code change for a later round, not built.

## 2026-12-02 (late): BAKE00CAN, could the test have fired?

**Method.** The engine logs no statistic per test, so BAKE00CAN's tests are replayed offline:
`D:/GnssProcessorSupport/gates/l5_three/run2/fk_power.py`, output `fk_power.txt`. The replay applies the engine's user
rule (`RealTimeEngine::threeCarrierTest_`, m 4) to the RINEX phases of the satellites with L1, L2 and L5 rows in the
satellite trace of `_rap_tc5k4_146_bake`.

The replay matches the engine on the test itself:
- 1,515 three-band satellite-epochs, 7 restarts;
- 791 tests (751 own variance, 40 cross-section), 0 flags;
- the largest statistic 5.8 on G06 at epoch 12.

It counts 6 steps more than the engine (1,497 against 1,491), and all 6 are untested (706 against 700), so the tests
are the same.

**(1) The statistic against its null.** Statistic z = |v| / scale, with the null Student t at the test's degrees of
freedom (warm: own variance, nu 4; cold: cross-section, nu 3). Interval: 95 % Wilson.

| form | tests | beyond 2: observed (interval) / t | beyond 3: observed (interval) / t | z at 50 / 90 / 99 %: observed (t) |
|---|---|---|---|---|
| warm, nu 4 | 751 | 0.124 (0.102 to 0.149) / 0.116 | 0.041 (0.029 to 0.058) / 0.040 | 0.77 (0.74), 2.24 (2.13), 4.32 (4.60) |
| cold, nu 3 | 40 | 0.200 (0.105 to 0.348) / 0.139 | 0.075 (0.026 to 0.199) / 0.058 | 0.63 (0.76), 2.84 (2.35), 4.89 (5.84) |

The warm statistic follows its null t(4) at both points, inside the intervals. The scale is right, so the critical
value of 8.61 is where it should be. The cold form's 40 tests are too few to say more than "not inconsistent".

**(2) The smallest step it would flag at BAKE00CAN's noise.** The threshold is crit × scale at each test:
- warm: crit 8.61, median scale 4.42 mm;
- cold: crit 12.92, median scale 5.00 mm.

A one-cycle L5 slip moves D by 1.2606 λ5 = 321.2 mm. A one-cycle slip of the extra-wide lane (N2 − N5) moves D by
321.2 mm when it is on L5 and by 377.5 mm when it is on L2.

| form | threshold 10 / 50 / 90 % (largest), mm of D | in L5 cycles (= extra-wide-lane cycles on L5) | extra-wide-lane cycles on L2 | share of tests flagging (1,0,0), 54.3 mm | share flagging one L5 or one L2 cycle |
|---|---|---|---|---|---|
| warm | 16.7 / 38.1 / 68.2 (135.6) | 0.052 / 0.119 / 0.212 | 0.044 / 0.101 / 0.181 | 0.78 | 1.00 |
| cold | 32.7 / 64.7 / 112.1 (127.7) | 0.102 / 0.201 / 0.349 | 0.087 / 0.171 / 0.297 | 0.35 | 1.00 |

- **Large slips:** any slip of one cycle on L5 or on L2 alone, or of one extra-wide-lane cycle, would have flagged
  at every one of the 791 tests. The median warm threshold is 0.12 L5 cycle, and the largest threshold is under half
  a cycle.
- **(1,0,0), 54 mm in D:** flags at 78 % of the warm tests.
- **(1,1,1) (2.0 mm) and (7,1,0) (2.3 mm):** never flag. They lie below any threshold of this form, as card L5T
  found at the network.

The test did not fire at BAKE00CAN because nothing in those 2 h was large enough. It is not silent by construction:
its statistic matches its null, and its threshold sits well under every single-carrier cycle except L1's.

## 2026-12-03: the cold start on the small cross-section, field reading on held L5

**Change.** Commit `e83fd6f` on branch `qc/l5t2-on-int-2026-12-03` (worktree
`D:/GnssProcessorSupport/worktrees/l5t2_m`: `int/2026-12-01` at 85488fe, this card's branch merged as 7715c78, and the
small cross-section of `network/qc/CrossSectionTest` from 0fe04e1 cherry-picked as 879877c). The cold form no longer
fits a Student t on the receiver's own standardized steps, which needs 8 values. It is the small cross-section
(`crossSectionSmallTest`): the step against the mean of the receiver's other three-band steps of the epoch, the scale
pooled over the last 10 epochs with the tested satellite left out, Student t at the pool's degrees of freedom. It forms
from 3 satellites. The pool (`RealTimeEngine::tc_small_pool_`) holds the epoch's candidate steps less the flagged ones;
within an epoch the cold test runs in rounds, the largest refused step leaving the pool before the rest are tested
again. The warm form (own variance, nu 4) is unchanged. Unit cases (Debug, named tests, 13 of 13 passed): a
five-satellite receiver is tested cold, then warm, with nothing untested and no flag; an L5 slip on a young arc of a
five-satellite receiver is held by the cold form alone and resets the three carriers at the next epoch.

**Runs.** Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_l5t2b.exe` (sha256[:16]
bc25f05c1b0ffff9, default build: precompiled header, unity off). Products `_rap_gl5ka_n146_6`, from 03:00 for 2 h,
`files.enable_product_parse_cache` set; arms `D:/GnssProcessorSupport/runs_gps/_rap_tc6k{0,4}_146_{wtzz,bake}`, every
run exit 0. Scripts and outputs: `D:/GnssProcessorSupport/gates/l5_three/run3/` (`make_k6.sh`, `fk6_grade.py` /
`fk6_grade.txt`, `fk6_held.py` / `fk6_held.txt`, `fk6_power.py` / `fk6_power.txt`).

**(1) Key 0, new engine against old engine.** `_rap_tc6k0` against `_rap_tc5k0` (engine `gnss_processor_l5t2a.exe`):
`closed_loop_trace.csv`, `closed_loop_sat_trace.csv` and `consumer_replay_hourly.csv` byte-identical at both
receivers.

**(2) The tests, key 4 (run-end line).**

| receiver | run | three-band sat-epochs | steps | not tested | tests (warm, cold) | flags | holds: spikes, steps | resets | largest z |
|---|---|---|---|---|---|---|---|---|---|
| WTZZ00DEU (5X) | 12-02 `tc5k4` | 1,178 | 1,158 | 1,158 | 0 (0, 0) | 0 | 0 | 0 | none |
| WTZZ00DEU (5X) | 12-03 `tc6k4` | 1,178 | 1,158 | 15 | 1,141 (1,085, 56) | 2 | 1, 1 | L1+L2+L5 of G25 (3 ambiguities) | 8.8, G25 |
| BAKE00CAN (5Q) | 12-02 `tc5k4` | 1,515 | 1,491 | 700 | 791 (751, 40) | 0 | 0 | 0 | 5.8, G06 |
| BAKE00CAN (5Q) | 12-03 `tc6k4` | 1,515 | 1,491 | 19 | 1,470 (1,392, 78) | 2 | 2, 0 | none | 11.1, G11 |

Tests by satellite (offline replay, warm / cold / flags):
- WTZZ00DEU: G06 100/4/0, G11 200/12/0, G18 50/8/0, G21 21/4/0, G24 64/4/0, G25 214/8/2, G26 80/4/0, G28 216/8/0,
  G32 146/4/0.
- BAKE00CAN: G01 44/4/0, G03 122/20/0, G04 85/4/0, G06 217/8/1, G09 116/4/0, G11 115/4/1, G13 40/4/0, G25 159/8/0,
  G26 176/10/0, G28 222/6/0, G32 102/6/0.

The replay (`fk6_power.py`, the engine's rule from the RINEX phases) matches the engine on the cold tests (56, 78), the
untested steps (15, 19), the flags (the same satellites at the same epochs) and the largest z. It counts 6 warm tests
more at each receiver, on the same 6 steps it forms beyond the engine's on 12-02.

**(3) The statistic against its null** (share beyond 2 and beyond 3, 95 % Wilson interval, against the mean null
tail at each test's own nu):

| receiver | form | tests | nu median (10 to 90 %) | beyond 2 / null | beyond 3 / null |
|---|---|---|---|---|---|
| WTZZ00DEU | warm | 1,091 | 4 | 0.119 (0.101 to 0.140) / 0.116 | 0.044 (0.033 to 0.058) / 0.040 |
| WTZZ00DEU | cold | 56 | 12 (4 to 40) | 0.143 (0.074 to 0.257) / 0.080 | 0.000 (0.000 to 0.064) / 0.019 |
| BAKE00CAN | warm | 1,398 | 4 | 0.119 (0.103 to 0.138) / 0.116 | 0.039 (0.030 to 0.051) / 0.040 |
| BAKE00CAN | cold | 78 | 23 (8 to 58) | 0.103 (0.053 to 0.190) / 0.066 | 0.026 (0.007 to 0.089) / 0.011 |

- The warm statistic follows t(4) at both receivers.
- The cold statistic is inside its interval at each receiver. Pooled over both (134 tests), its share beyond 2 is
  0.119 (0.075 to 0.185) against 0.072, a heavier tail than the null at 2 sigma. Beyond 3 it is 0.015 (0.004 to 0.053)
  against 0.014. The cold tests are the first steps of new arcs, mostly rising satellites; the scale is pooled from the
  others with no elevation weight. That is a likely cause, not checked.
- Threshold (crit times scale), median: warm 18.9 mm of D at WTZZ00DEU and 38.5 mm at BAKE00CAN; cold 13.8 and
  23.4 mm. One L5 or L2 cycle flags at every test of both forms at both receivers; (1,0,0) at 94 to 100 % of the tests,
  except BAKE00CAN warm at 77 %.

**(4) The four flags and what each did** (engine lines; centred = the step about its centre):

| receiver | satellite | time | form | centred step | scale | p | resolution | effect |
|---|---|---|---|---|---|---|---|---|
| WTZZ00DEU | G25 (L5X) | 93.0 min | warm | -3.4 mm | 0.4 mm | 9.8e-4 | step (93.5 min, p 1.3e-4) | L1, L2 and L5 of G25 reset |
| WTZZ00DEU | G25 (L5X) | 94.0 min | warm | +3.4 mm | 0.4 mm | 9.1e-4 | spike (94.5 min) | none |
| BAKE00CAN | G06 (L5Q) | 65.5 min | warm | -9.8 mm | 1.1 mm | 9.2e-4 | spike (66.0 min) | none |
| BAKE00CAN | G11 (L5Q) | 73.5 min | warm | -12.8 mm | 1.2 mm | 3.8e-4 | spike (74.0 min) | none |

- All four are warm-form flags, none cold. They come from tests the 12-02 engine never made: the cold form now starts
  the arcs, and their own variance follows.
- Four flags in 2,477 warm tests, against 2.5 expected at alpha 1e-3 (1.1 at WTZZ00DEU, 1.4 at BAKE00CAN). The
  centred steps (3 to 13 mm of D) are no slip class this test can name: the smallest single-carrier class, (1,0,0), is
  54.3 mm. They are the test's false alarms at its design rate.
- **G25 at WTZZ00DEU.** The level of D moved by 3.4 mm, and the warm scale of 0.4 mm (four small values) made the
  two-epoch sum a "step". So the three carriers of G25 were reset for a 3 mm level move: a false reset. G25 then
  returned by 3.4 mm, a spike.

**(5) Held integers, key 4 against key 0.** The satellite trace's `amb_var` is the float undifferenced variance, so
holds are read from the resolver (`fk6_held.py`):
- **BAKE00CAN:** the run-end AR line is identical in both runs (34 fixes, 33 epochs with a held pair, 165 of 1,521
  pair-epochs held, 6 joins). The 170 `NL pair` integer lines (N_1 and the wide-lane integer) are identical, and the
  held epochs are the same set. No held integer changed.
- **WTZZ00DEU:** neither run holds a pair, so there are no held integers to compare. After the G25 reset the resolver
  ends differ: ratio refusals 169 against 158, success-rate refusals 49 against 60.
- **Position:**
  - WTZZ00DEU moves from 93.0 min. The largest change is 6.7 mm at 109.0 min (0.052 m for key 0, 0.045 m for key 4).
    Time to 10 cm (96.5 min) and the 3D median by hour (0.150, 0.089 m) are unchanged.
  - BAKE00CAN moves at the G06 hold only, by 1.6 mm at 65.5 min. Time to 10 cm (40.5 min), first hold (103.5 min),
    hold share (13.8 %) and the 3D median by hour (0.186, 0.023 m) are unchanged.

**Reading.** The cold start does what it was built for: WTZZ00DEU, never tested on 12-02, is tested at 1,141 of
its 1,158 steps, and BAKE00CAN's untested steps fall from 700 to 19. Nothing was found to detect in these 2 h. The
price is the warm form's false-alarm rate, now exercised: 4 flags in 2,477 warm tests, one of which reset three carriers
for a 3 mm level move. No held integer moved. The three-carrier veto of the L1/L2 trigger stays the author's decision.

## 2026-12-03 (later): the managing session's acceptance and two notes

The field reading above was accepted by the managing session (12-03 15:25), closing that item; the branch goes to
integration at the next merge round, default off, and the veto of the L1/L2 trigger stays the author's. Two notes:
- The cold statistic's heavier tail at 2 sigma (0.119 against 0.072, pooled) is the unequal-variance case met in the
  same helper by the gps-user worker: a rising satellite is looser than the others. The helper's weighted form
  (optional weights, empty meaning today's form) lands with its second engine; the cold start passes weights then.
- The engine's line for a resolved hold prints `centred +nan, scale nan` (the resolution leaves those fields unset). It
  is fixed in the same change as the weights, so that no line of the run prints nan.
