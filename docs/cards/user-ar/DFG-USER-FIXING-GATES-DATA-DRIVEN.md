# DFG: the user's fixing gates as data-driven tests (GPS, E26 starts and the simulator user)

**STATUS**

- **id:** DFG
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-01. The fixing user's integer search is held back by fixed numbers: a ratio
  upper bound of 1e4 (a strong solution refused as a "degenerate covariance"), a 3D position sigma of 0.05 m before any
  search, a ratio test of 5 on a covariance floored at 0.04 narrow-lane cycle, a narrow-lane pair fraction of 0.15
  cycle that refuses the whole fix, a wide-lane admission of |fraction| + 3 sigma <= 0.40, and the post-fit test's
  quarter-cycle floor. Stage 1 (offline and simulator, no build) states what each guards, what its refusals would have
  fixed, a data-driven form and its replay on the recorded resolver logs, and registers the stage 2 bars. Stage 2 (the
  builds behind keys, off by default, and the runs) waits for the managing session's word.
- **dates in the text:** 2026-12-01
- **knobs / posture:** none in stage 1. Stage 2 adds one key per gate, default off, ledger UNVALIDATED.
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

**Outcome.** Pre-registered; no result yet. The author's rule since 2026-11-19 governs the card: a gate is expressed
in the quantity's own scale and decided at a stated level; a chosen constant is not a fix. His words of 2026-12-01: "I
prefer if we can move away from the fixed threshold approach where reasonable", and, asked whether the user's fixing
gates are included, "Yes, include them". On the simulator no user integer is wrong, so there the gates cost waiting
only; the observed days have no truth for them. Stage 1 must therefore show, refusal by refusal, what each gate would
have let through and whether that agrees with the truth (simulator) or with the integers the start fixes later.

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
