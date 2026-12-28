# CVG: the receiver's covariance loses its validity and nothing says so

**STATUS**

- **id:** CVG
- **topic:** filter
- **status:** open
- **summary:** At a simulator start without L2W the receiver's covariance has a negative eigenvalue from minute 94 on. On one build it
  stays small and heals, on another it runs away two hours later: 84 m off at a stated error of zero. The first loss is rounding in the
  ordinary measurement update, at an epoch in which a satellite is made the reference and reset at once, so that all pairs share its
  1e6 m2. Every update is of Joseph's form and symmetrized; that does not help. Proposed: such a satellite is not made the reference,
  and a check of the whole matrix at the end of every epoch, with a count and an answer. Read by a second
  session: the proof holds, both proposals in its form (last section). Nothing is built.
- **knobs / posture:** measured with `processing.cov_audit` (off in every file). Proposed: two keys, off.
- **source:** the managing session's order of 2026-12-28; found by the HPC session with the parked third rule of card
  [PLB](../user-ar/PLB-PHASE-CHOSEN-ON-THE-STREAMS-BIASES.md); pages `D:/GnssProcessorSupport/gates/userside_1221/covvalid/` and
  `second_latchgaps/REFERENCE_BACK_AND_FORTH.md`.

**Outcome.** Open; desk work and measuring runs only. The cause is proven in 60 digits on the engine's own matrices: the update that loses
the matrix is off by 7e-9 m2 where held variances are 1e-8, and valid when computed exactly. No receiver of the record is known to be hit:
0 variances below zero in 100 million rows of hourly starts, and the same start with L2W stays valid through 44 changes of the reference.
With an initial ambiguity sigma of 100 m in place of 1000 the loss does not occur (both engines, Windows).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The case, in three stages

Simulator receiver S27000SIM, two systems, its L1W, C1W, L2W and C2W blanked, begun at second 262830 of the week. Two engines: today's
(round 54's sources) and the one with the parked rule, which keeps GPS on one band; each built for Windows and for the cluster (Linux).

| | today, Windows | today, Linux | with the rule, Windows | with the rule, Linux |
|---|---|---|---|---|
| matrix invalid at an epoch's end | 209 of 600 epochs | 157 | 141 | 351 |
| first at minute | 94.5 | 95.5 | 93.5 | 93.5 |
| first variance below zero, minute | 104.0 | 101.0 | 102.0 | 98.0 |
| smallest eigenvalue, m2 | -8e-9 | -1.4e-8 | -1.5e-8 | -9.9 |
| largest error, stated error of zero | none | none | none | 84 m, 78 epochs |

1. **The loss, minutes 93 to 113.** Galileo's reference goes back and forth between E25 and E18 at every epoch. E25's phase bias is not
   settled, so E25 is reset at every epoch; E18 stands below the 45 degrees that a reference needs. Integers are held all the time.
2. **At rest, minutes 113 to 206.** The bias has settled, nothing adds to the loss: -1.4e-7 to -8.5e-8 m2.
3. **The runaway, from minute 206.5, on one build.** The reference moves to E18 and sets of integers are imposed again, with a variance of
   1e-7 m2 (`hold_variance`). An update with noise R turns a negative p along its direction into pR/(p + R), which grows and has a pole at
   p = -R. `resolveAmbiguities` takes it from -1.0e-7 to -8.3e-7 in two minutes; from -1e-5 on the measurement update does the same with
   the phase noise. The stated error reaches zero at minute 232, before the position has moved by 25 cm.

Whether stage 3 comes is a matter of the last digits: the same rule on Windows ends at 18 mm.

## 2. The step that loses it

| the managing session's question | answer |
|---|---|
| first variance below zero | minute 98.0, in the row build (`model_build`): the change of the reference from E25 to E18. It only shows what was lost before |
| the loss itself | 9 epochs earlier, minute 93.5: the measurement update (`kf_update`), at an epoch in which E25 is the reference and was reset |
| kind of update | an ordinary measurement update; not a hold, a constraint or a reset |
| its form | Joseph's, as every update of the receiver (`KalmanFilter::update`, `josephPseudoUpdate`) |
| symmetry | restored exactly after each (card [SYM](SYM-EXACT-SYMMETRIZATION.md), armed); the largest asymmetry of any step is 2e-15 |

**Why.** E25 is reset to 1e6 m2 (1000 m, `filter.initial_std.ambiguity`) and is made the reference in the same epoch, being the one
satellite above 45 degrees. The change of the reference adds its variance to every pair: eight pairs a signal with 1e6 m2 each and
1e6 m2 between them, and held differences of 1e-8 m2 among them. In double precision 1e6 is resolved to 1e-10. The update has to cancel
the 1e6 and to leave the 1e-8.

**The proof** (`exact.py`, the engine's own matrices of single epochs):

| epoch | the engine's result against 60 digits | smallest eigenvalue, scaled to unit variances: exact, engine |
|---|---|---|
| E25 reset, E18 the reference | 7e-18 m2 | 1.1e-4, 1.1e-4 |
| **E25 reset and the reference** (today's engine) | **7e-9 m2** | 1.1e-8, **-1.0e-9** |
| the same (with the parked rule) | 5e-9 m2 | 3.9e-9, -6.7e-9 |
| the same with 1e4 m2 in place of 1e6 | 3e-11 m2 | 1.1e-8, 1.1e-8 |
| the same with 1e2 m2 | 9e-13 m2 | 1.1e-8, 1.1e-8 |

Another library loses the same update (numpy: -1.4e-8). The matrix that the update reads is still valid. The state is not harmed: the
position is off by 1e-7 m at most. So a reset by itself is harmless, and so is a change of the reference. The two in one epoch are not.

**What the run of a whole start adds:** with an initial sigma of 100 m the matrix stays valid in all 600 epochs on both engines on Windows,
with the same first lasting fix, the same number of held epochs and the same last hour (21.9 and 20.9 mm).

## 3. What is proposed

**A. The cause: a satellite that starts anew is not made the reference.** Card [PNS](../user-ar/PNS-PIVOT-NEEDS-STATES.md) asks that a
reference has states (`estimation.between_satellite_sd.pivot_needs_state`, armed). This is its next step: states that are no longer at
their start, a variance under a quarter of the initial one.

- Where a candidate above 45 degrees has started anew, the present reference is kept, also below 45 degrees, while its own states are good.
- Where no satellite of the constellation has better states, nothing changes: a network's start, a receiver's first epoch.
- It also ends the back and forth: the reference then waits for the first epoch without a reset. That is 6 of 3,272 hourly starts of
  today's receivers and 39 of 3,276 with BeiDou (five changes in a row or more).
- In `PivotManager::selectPivotCandidates`, `bestCandidate` and `handleDisturbedPivot`. A key of its own, off.

**B. The guard: the whole matrix is judged at the end of every epoch.** A check of the variances alone comes late: 9 to 19 epochs after the
loss in the four runs, and never where the loss stays between states.

- The check: the matrix scaled to unit variances has a Cholesky factor, but for a bound of rounding (n times 2.2e-16 times its largest
  eigenvalue). 0.05 to 0.07 ms for 46 to 79 states.
- **A loss of the size of rounding is lifted:** the negative eigenvalues go to the bound. On the two matrices above no variance changes by
  more than 2e-9 of itself. Starting states anew instead would take one state in the first and two in the second, held integers all, for
  an error of 7e-9 m2.
- **A larger one, or any variance at or below zero, starts the states anew** that carry the negative direction, one by one until the matrix
  is valid, and their holds are forgotten. Where the position is among them, the filter starts anew. The limit between the two answers: a
  lift that would change a variance by more than 1e-6 of itself.
- Both are events with the states' names, counters and a line at the run's end.
- **No silent zero.** `sigma3dFromCovariance` (`src/core/realtime/ConsumerTrace.cpp`) takes `max(0, trace)`, and the resolver's gate on the
  position's sigma does the same (`ArObserve.cpp`). A trace at or below zero has to read as "no stated error", and the epoch as without a
  solution.
- One key with three values: off, watch, act.

**Not proposed.** *A smaller initial sigma for every receiver:* it would do (section 2) and is a setting, but it moves every run of the
record in the last digits and leaves the mechanism in place. It is the way out where A cannot be had. *A square-root filter:* it would hold
the matrix valid by construction, but 16 source files write the covariance (resets, changes of the reference, prunes), and all would
have to work on the factor. A removes the one known source, B says when there is another.

The comment in `filter/CovarianceReReference.hpp` that the receiver runs without a guard because "handovers are rare" is refuted by this
card and changes with B.

## 4. The proof that is asked of A and B

1. **Unit cases:** eight pairs that share 1e6 m2 with held differences of 1e-8 (the loss in double, seen by the guard, lifted); a variance
   below zero (its state starts anew, one event); the election with a fresh satellite above and a good one below 45 degrees.
2. **The case itself** with the parked rule on both builds: valid at every epoch's end, under 5 cm in the last hour.
3. **HPC's 434 starts without L2W** and the two hourly sets with the audit on: no epoch ends invalid with A; the guard is silent beside it.
4. **The record:** B silent and every table the same bytes at 868 of 868 starts and in the 18 networks. A moves only starts at which a
   fresh satellite was made the reference, named beforehand from the finished tables.

## 5. Not known

- Whether a receiver of today ever ends an epoch with an invalid matrix that no variance shows. Asked of the HPC session for the 57 starts
  with the longest back and forth.
- Why the start with L2W stays valid. Its smallest scaled eigenvalue at an epoch's end is 7e-9, as small as here, so it may be luck.
- Other ways into a shared large variance: the resets of a whole constellation (a change of the network's datum) while pairs of another are
  held have not been looked at.

## 2026-12-28: the step of the first loss, asked again on the cluster's matrices

The HPC session read its two audited runs apart from this card. It confirms the loss in the back and forth, the rest of 97 minutes near
-1e-7 m2, the kick at `resolveAmbiguities` and the growth carried by the measurement update from minute 219 on. The audit itself moves no
table. It read the step of the first loss otherwise: the row build (`model_build`), where the reference changes, with -1.2e-9 m2 at minute
94.5 and four or five doublings there.

Decided on the matrices of its own engine (two windows, `gates/hpc_1227/latch_331c8f5/s27_audit/latch2/dump_a`, `dump_b`; readers
`exact.py`, `exact_build.py`):

| engine with the parked rule, Linux | against the exact result | smallest eigenvalue, scaled: exact, engine |
|---|---|---|
| minute 93.5, row build: the reference goes to E25, just reset | 3e-17 m2; differences of held pairs 1.8e-10 | valid |
| **minute 93.5, the update after it** | **3e-9 m2** | 3.1e-9, **-6.9e-9** |
| minute 101.0, row build: the reference goes back to E18 | 1e-17 m2 between the states without the 1e6 | -3.2, -3.2 |

- **The measurement update is the step,** on both builds.
- **The doubling at the row build is no new loss.** An eigenvalue is not kept by a change of the reference, only its sign is: at minute
  101.0 it goes from -4.4e-9 to -1.2e-8 in exact arithmetic as well.
- **A floor for the raw eigenvalue** has to grow with the largest one of the same matrix: beside 8e6 m2 the solver itself is good to 2e-9.
  The scaled matrix needs none of that, so the guard judges the scaled one.

## 2026-12-28: is a matrix of today's receivers ever invalid unseen? 57 starts

The first point of section 5, read by the HPC session with the audit on: the starts at which the reference goes back and forth five times
in a row or more. Judged is the last row of every epoch, scaled, against the bound of rounding (`covvalid/first_diag.py`); files
`gates/hpc_1227/reference_back_and_forth/cov_audit/`. The tables of the audited runs equal those of the runs without it.

| set | starts | invalid at an epoch's end | a variance below zero |
|---|---|---|---|
| hourly, two systems, as armed | 6 of 3,272 | **0** | 0 |
| hourly, three systems, the search by system | 39 of 3,276 | **0** | 0 |
| without L2W, round 54's engine | 12 of 434 | **3** | 2 |

| the three | epochs invalid | first at minute | first variance below zero |
|---|---|---|---|
| GL16sq0r4_s27 | 157 of 600 | 95.5 | 101.0 |
| GL16sq0r4_s32 | 154 of 600 | 196.0 | 201.5 |
| **GS16sq0r4_s32** | 48 of 360 | 91.5 | **never** |

- **At today's receivers the matrix is never invalid in these 45 starts.** Observed days only.
- **A check of the variances alone would have missed one of the three and come 5.5 minutes late at the others.** The guard has to judge the
  whole matrix.
- In all three the first step beyond the bound is a measurement update.
- Not covered: the hourly starts with a shorter back and forth, and the simulator with L2W but for one start (s27, valid).

The HPC session agrees with the step of the first loss as decided in the section before.

## 2026-12-28: the second reading, and both proposals in its form

Read by the session newuser-fixes (`covvalid/READER_newuser.md`): the proof holds, by another formula in 50 digits, and more directly: the
same losing update in double precision, with the pairs moved to another reference before it and back after, is off by 6e-14 m2 in place of
7e-9. Only the shared 1e6 m2 is taken out, and nothing is lost. That is also the proof that A works.

**The size of the loss follows a law:** about 20 x 2.2e-16 x the shared variance, for 10 to 1e6 m2.

**A valid matrix is not a right one.** At the losing epoch the variances of the differences of held pairs are off by up to 20 and 33 %
(30 % on the cluster), none of them negative. The guard cannot see that. **So A is the mend and B the alarm.**

Section 3 changes in two places. Both rules were tried on the three damaged matrices, two of Windows and one of the cluster
(`reader_rules.py`):

| | section 3 | now |
|---|---|---|
| A: which satellite is refused as the reference | one whose variance is over a quarter of the initial one | one for which 20 x 2.2e-16 x its largest ambiguity variance is over a hundredth of the smallest variance of a difference of two pairs |
| B: the small answer | the negative eigenvalues go to the bound of rounding | 20 x 2.2e-16 x the largest variance that an update of the epoch has read is added to the variance of every ambiguity |

- **A in this form** refuses over 3,700 to 5,300 m2 in the three cases: E25 with 1e6, and a quarter of it, which would still cost half of
  a held difference. A settled satellite with 0.06 m2 is taken. **With nothing held it never acts,** so a receiver's first half hour and
  every start without holds stay as they are.
- **B in this form** makes all three valid (scaled smallest eigenvalue 7e-8 and more). It errs to the safe side: held differences come out
  1.6 to 6.4 times their exact size, while no ambiguity's variance grows by more than 7e-7 of itself. The lift of section 3 left the
  damaged direction 30,000 to 100,000 times too sure. If the matrix is not valid after the small answer, the states start anew.

**Taken up as well:**

1. A present reference that has sunk below 20 degrees is given up for the best settled satellite; it is not kept without end.
2. Where every other satellite is fresh, a forced change goes as today; it gets its unit case, and so does a held pair beside 2.5e5 m2.
3. One function asks for "good states", for this rule and for `pivot_needs_state` (card PNS).
4. The guard counts its longest run of small answers in a row: more than a few epochs mean that A does not catch the source.

Not checked by the reader: the runaway, the Linux matrices (tried here), the 45 starts of today's receivers.
