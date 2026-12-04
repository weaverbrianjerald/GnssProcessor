# IAT: the user's identification acts on the named satellite and tests again (two faults in one epoch)

**STATUS**

- **id:** IAT
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order (part 2 of its order after card GL5U3
  section 9). One key, `estimation.innovation_identification_iterate`, default off and identical when off, on the
  branch of the pivot fix (`user/mw-zero-slip-2026-12-03`). When the identification's first candidate is significant
  and a second candidate is significant given it, the first is given the response of a clear identity (its reset, or
  the forced pivot handover), and the identification runs again on the next update pass, within the epoch. The
  iteration stops when nothing is significant, when the two leading candidates are not separable (a test with its
  null and level, section 2), or at a bound from the epoch's phase rows. At an epoch where the identification acted
  or ended not separable, the post-fit worst-row rule does not re-seed a held ambiguity from code. Independent of the
  key: every code re-seed of an ambiguity by the post-fit test logs one info line and counts at run end, held and
  floating apart.
- **dates:** 2026-12-03 (pre-registration: the rule, the tests and their bars, written before the first run).
- **knobs / posture:** `estimation.innovation_identification_iterate` (new, default off, ledger UNVALIDATED); it
  requires `estimation.innovation_identification` and `estimation.innovation_identification_pivot_handover` (card
  GL5U3 section 9). None armed.
- **code:** branch `user/mw-zero-slip-2026-12-03` (worktree `D:/GnssProcessorSupport/worktrees/mwz`), on f669697 (the
  pivot fix).
- **run dirs:** to be written with the results.
- **source:** the managing session (`local_b007c645`), order of 2026-12-03 after the WUH2 day-146 reading. Evidence,
  linked and not copied: card [GL5U3](GL5U3-USER-ALL-CHANNELS-AND-THREE-BAND-ROW.md) section 9 (the day-143 reading,
  WUH2 05:26:00) and the day-146 reading of the three-band user (WUH2 05:13:30 to 05:14:00), shared note
  `gl5u3_wuh2_146_release_2026-12-03.md` of the managing session's notes folder, with the worst-row census of the
  same day (`gl5u3_worstrow_reading_2026-12-03.md`).

**Outcome.** Pre-registered; no result yet. The defect it answers: at WUH2 (2026 day 143 05:26:00, reference user;
day 146 05:13:30, three-band user) the identification named the slipped G09 far above its point, but a second
candidate was significant given G09, so the identity was not clear and the post-fit worst-row rule acted instead. That
rule re-seeded from code three satellites whose phase did not step (G06 and G11 held) and kept G09's disturbed holds;
on day 146 the cost was 0.9 m and lasted the rest of the run. The rule written here acts on G09 first and tests
again, and keeps the worst-row rule off the held ambiguities at such an epoch.

## 1. The rule

The identification of card [DFG2](DFG2-USER-IDENTIFICATION-STEP.md) computes, once per epoch on the first update
pass, a statistic T_s per satellite (its slip columns on the phase rows, metric S^-1 of the innovations), names the
largest (A), and tests every other satellite B conditionally (T_{B|A} = T_{AB} - T_A). A clear identity (T_A over its
chi-square point, every conditional under its own) gets a response at the post-fit test's first phase action: the
reset of A's ambiguities, or for the pivot the forced handover then the old pivot's reset (GL5U3 section 9).

With the key `estimation.innovation_identification_iterate`:

1. **Act on the named.** An identity whose first candidate is over its point and whose runner-up (the largest
   T_{B|A} over its point) is also over its point is given the response of a clear identity, provided the two are
   separable (section 2) and the bound (item 4) allows it. A clear identity acts as it does without the key.
2. **Test again.** After a response has used the identity, the next update pass of the epoch computes the
   identification again, on that pass's innovations and P (the acted satellite's rows are out of that pass through
   the exclusion of its reset), with the measurement noise the first pass used (the epoch's Huber R-inflations, which
   apply from the second pass, are left out of S for this test). The new identity is used by the same rule.
3. **Stop.** The iteration ends at the first of: nothing significant (T of the new first candidate under its point);
   the two leading candidates not separable (section 2); the bound (item 4). It also ends when the named satellite's
   response is refused by today's tests (the sub-cycle floor, no phase row).
4. **The bound.** A further candidate is acted on only while 2 (c + q) <= m, with c the slip columns (signals) of the
   satellites already acted on at the epoch, q the candidate's own columns and m the phase rows of the epoch's first
   pass: the acted hypotheses never take more than half of the epoch's phase rows, so the majority of rows that sets
   the reference of the test stays untouched.
5. **Not separable.** When the two leading candidates are not separable, neither is reset. Both candidates' phase
   rows are left out of that epoch's update through the existing exclusion seam (`excluded_measurements`, re-tested
   the next epoch), with no state reset. For the pivot, whose rows are the reference of every row of its
   constellation, the response is the forced handover (a datum move, no ambiguity reset) with its rows left out
   after it; when no satellite takes the pivot, its rows stay and the worst-row rule acts under item 6.
6. **No code re-seed of a held ambiguity at such an epoch.** At an epoch where the identification acted (item 1,
   any step) or ended not separable (item 5), the post-fit worst-row rule does not re-seed a held ambiguity from
   code: the row is left out of the epoch's update instead, through the same exclusion seam. Floating ambiguities are
   re-seeded as today. Held is the resolver's own census rule (`isHeldDdVariance`: the ambiguity's variance at most
   ten times `estimation.ambiguity_resolution.hold_variance`).
7. **Not built:** a Huber rule that keeps the named satellite's row from being inflated (acting on the named
   satellite first removes the case), and a refloat of the held set (card GL5U3 section 9's proposal, replaced by
   this rule).

**Observability, independent of the key.** Every code re-seed of an ambiguity by the post-fit test logs one info
line (satellite, signal, old and new value, held or floating, and which rule: worst row or identification) and
counts in the run-end block of the KF QC counters, held and floating apart, for each rule. The counter line is new
in every run's log; no trace changes.

## 2. "Not separable": the statistic, its null and its level

For the two leading candidates A and B with slip columns C_A and C_B, the normal matrices N_A = C_A^T S^-1 C_A,
N_B = C_B^T S^-1 C_B and N_AB = C_A^T S^-1 C_B give the largest canonical correlation rho between the two
hypotheses' column spaces (the largest singular value of L_A^-1 N_AB L_B^-T, N = L L^T). It is a property of the
epoch's geometry and noise, not of the data. For one column each, rho is the correlation of the two test statistics
w_A and w_B.

Under the null "A carries the fault" with the observed size (noncentrality sqrt(T_A)), w_A has mean sqrt(T_A) and
w_B mean rho sqrt(T_A), and the probability that B's statistic exceeds A's is

    p_mis = Phi( -sqrt(T_A) * sqrt((1 - rho) / 2) ).

The two are **separable** when p_mis <= alpha, with alpha the identification's stated rate per epoch (0.001, the
same alpha as its two tests); otherwise not separable. No ratio of two T values enters; the multi-column case takes
the worst direction (largest rho).

The test applies where the key changes the response: a first identity whose runner-up is significant given it, and
every identity of a later pass whose runner-up is significant given it. A clear identity (no runner-up over its
point) acts as without the key, so every single-slip case runs as with the pivot fix alone.

## 3. Tests, written before the first run

**Truth bed** (truth wire and truth ionosphere, no network replayed; the injected slip files of card GL5U3 sections
7 to 9 and new two-slip files from the same injection, same receiver and epochs).

- T1. Two slips at one epoch, five combinations: a held and a floating satellite; two held satellites; the pivot and
  another satellite; L1C on one satellite and L2W on the other; +1 cycle on one and -1 cycle on the other.
  Bar: each slip acted on at its epoch (a reset of the slipped satellite, or the pivot's handover then its reset),
  and nothing innocent touched (no reset or code re-seed of a satellite that did not slip).
- T2. Every single-slip case of sections 7 to 9 (`tbs2`, 24 pivot cases; `tbs3`, 28 cases) with both keys against
  the pivot-only row (`_rap_tbs2_*_on`, `_rap_tbs3_*_on`). Bar: unchanged, the same action at the same epoch and 0
  held samples off.
- T3. The clean file (no injected slip) with both keys. Bar: 0 actions of the iteration (no second step, no
  not-separable ending).

**Field** (2026 days 143 to 147, the 85 reference starts of the fixing user, GPS-only lineage).

- F1. The 85 starts with the pivot key and this key, against the pivot-only row (`agu3_rpbp`) and the reference
  (`agu3_rpbx`): hold share, settled error, wrong-looking holds, spikes and drops, read by the managing session.
- F2. The two WUH2 cases: day 143 05:26:00 (reference user) and day 146 05:13:30 (three-band user, products
  `_rap_e26l5_n146_6`). Bar: G09 acted on at the first epoch it is named; G06 and G11 not re-seeded.
- F3. Every firing of the iteration (second step, not-separable ending, held row left out by item 6) checked against
  the raw phase (the L1-L2 second difference per epoch from the RINEX file): a reset satellite should show a step.
- F4. The control (85 starts, same engine, this key off) gives the count of code re-seeds of held ambiguities by the
  worst-row rule from the new counter, with and without a raw-phase jump.

The managing session re-computes the rows, the wrong-looking holds, the spikes and the drops.

## 4. Order

The pivot fix first (GL5U3 section 9, reported), then this build: one build ticket at a time, priority 05. Nothing
armed, merged or pushed.
