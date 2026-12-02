# L5T2: the three-carrier slip test at the user (continuation of card L5T)

**STATUS**

- **id:** L5T2
- **topic:** slip
- **status:** open
- **summary:** Continuation of card [L5T](L5T-L1-L2-L5-THREE-CARRIER.md) at 53 KB. The same test at the user, in the real-time engine's slip seam: the epoch step of IF(L1,L2) - IF(L1,L5) per GPS satellite with phase on bands 1, 2 and 5, against the receiver's own three-band satellites, in the satellite's own variance over its last m values; the same hold, spike and step decision; a rule for which ambiguities are reset (reset, not repair). Key `estimation.cycle_slip.three_carrier_m` (default 0, off). Built and unit-checked 2026-12-02; no run.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none armed. New key `estimation.cycle_slip.three_carrier_m` (default 0, ledger UNVALIDATED).
- **code:** branch `qc/l5-three-carrier-2026-12-02`, worktree `D:/GnssProcessorSupport/worktrees/l5_three`: `src/core/realtime/RealTimeEngineSlipQc.cpp` (the test and response stages and the summary line), one call in `RealTimeEngineEstimate.cpp` (the held rows into the update's exclusions), the summary at the three run tails, the config key; the arc state, the per-link result and the counters are card L5T's types (`network/slip/ThreeCarrier.hpp`).
- **run dirs:** none.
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
