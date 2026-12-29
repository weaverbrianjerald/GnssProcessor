# CVG: the receiver's covariance loses its validity and nothing says so

**STATUS**

- **id:** CVG
- **topic:** filter
- **status:** open
- **summary:** At a simulator start without L2W the receiver's covariance has a negative eigenvalue from minute 94 on. On one build it
  stays small and heals, on another it runs away two hours later: 84 m off at a stated error of zero. The first loss is rounding in the
  ordinary measurement update, at an epoch in which a satellite is made the reference and reset at once, so that all pairs share its
  1e6 m2. Every update is of Joseph's form and symmetrized; that does not help. Built: such a satellite is not made the reference
  (behind a key, off, proven on 11,322 starts, to be armed), and a check of the whole matrix at every epoch, before the integer step and
  after the last step, with a count and an answer (no key).
- **knobs / posture:** `estimation.between_satellite_sd.pivot_keeps_held_pairs`, loader default off; ARMED since 2026-12-28 in the 14 GPS and Galileo and GPS-only reference files. The guard has no key. Measured with
  `processing.cov_audit` (off in every file).
- **source:** the managing session's order of 2026-12-28; found by the HPC session with the parked third rule of card
  [PLB](../user-ar/PLB-PHASE-CHOSEN-ON-THE-STREAMS-BIASES.md); pages `D:/GnssProcessorSupport/gates/userside_1221/covvalid/` and
  `second_latchgaps/REFERENCE_BACK_AND_FORTH.md`.

**Outcome.** Open: the arming of the mend's key. The cause is proven in 60 digits on the engine's own matrices: the update that loses the
matrix is off by 7e-9 m2 where held variances are 1e-8. The guard is built without a key, the mend behind one. Of the record's 868
receiver starts, 2 (simulator) lost the matrix on 2805f1a and none on round 55's base; the network product's last digits decide. The guard
answers each with one repair and moves it by 0.1 mm at most. With the mend on, the guard has nothing to do, no integer is wrong and no start
is worse by over 1.5 mm in 11,322 starts.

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

## 2026-12-28: the mend and the guard built, and the count on the record's starts

Ordered by the managing session: count first how often the refusal would act; none in a standard start, and it goes in without a
setting; some, and it goes in behind a key, off, and is proven at five shifted start times. The guard has no key either way. Forecast
`FORECAST_mend.md` (ec4ab33e766403fa), frozen before the build; results `RESULT_mend.md`.

**Built** (6eff6e3, 442428c, bac0cab):

- **The mend,** `estimation.between_satellite_sd.pivot_keeps_held_pairs`, default off. The rule is A of the section above. In place of a
  refused satellite the filter takes the best one with states above the threshold, else keeps the present reference above 20 degrees, else
  takes the best one with states at any elevation. **None of them may carry fewer phase signals than the refused one,** since a signal
  that the reference lacks is lost for the whole constellation; a unit case led to this. Off, the choice is made as before, named and
  counted.
- **The guard,** no key. At the end of every epoch the whole matrix is scaled to unit variances and factorized. A valid one is only read.
  Otherwise: B of the section above; if that is not enough, the satellite that carries most of the loss starts anew; if that is not
  enough either, the whole covariance. The receiver's satellite table names the event (`cov_rounding`, `cov_restart`), a line at the end
  of the run counts the epochs. The line is absent where nothing happened.
- **A negative variance is written as nan.** It used to be written as a stated error of 0, which a station's test would have passed.
- **`sta_user_signals`:** a row of `network_events.csv` names the signals a station's proving receiver has taken (point 6 of card PLB).

315 of 315 named unit cases, among them the three damaged matrices of section 4: each not valid as it is, valid after the small answer.

**On this PC, simulator start s27, 3 to 8 h, audit on:**

| L2W | key | choice named | guard | reference goes back and forth | invalid at an epoch's end |
|---|---|---|---|---|---|
| no | off | 22 epochs | 3 epochs, 4.4e-9 m2 each | 44 times | none |
| no | on | 44 epochs, E18 kept | silent | never | none |
| yes | off | 22 epochs | silent | | none; every table but the audit's the same bytes as round 54's engine |

**The count on the cluster, key off, against main's engine** (`gates/hpc_1227/covariance_valid/`):

| | 868 standard starts | 434 without L2W |
|---|---|---|
| choice named | 19 starts: 14 of 434 with two systems, 5 of 434 with GPS alone | 3 starts |
| guard acts | **2 starts,** one epoch each | 3 starts, 6 epochs |
| tables unlike | the same 2 | the same 3 |
| choice taken for want of a better one | 0 | 0 |

**The two standard starts.** They are the simulator's GL16sq0r4_s32 and GS16sq0r4_s32, two systems, with L2W. Main's engine ends 4 epochs
(minutes 215.0 to 216.5, scaled smallest eigenvalue -6.0e-9) and 11 epochs (minutes 90.5 to 97.5, -0.10) with a matrix that is not valid,
and no variance is below zero at any step. With the guard none does. What moves there: the position by 0.1 mm at most, ambiguities by
0.016 mm, no held link. This corrects the section on 57 starts: its 45 starts of today's receivers were observed ones, and the record's
own simulator starts are not among them.

**Against the forecast:** the two standard starts were NOT expected. Cause: I took the standard starts for free of invalid epochs, and
two are not. Two of its three stop lines were hit; the managing session ruled that the guard goes in without a key: what it changes there
is a wrong matrix, by one answer each, with no held link changed. Missed as well: the guard's epochs at s27 (3, expected 5 to 40), and
the starts named without L2W (3, expected 10 to 60).

**So the mend keeps its key.** Its proof, key on against key off, runs on the cluster: the 868 at five shifted start times, the 434, both
hourly sets. Forecast `FORECAST_step2.md` (efaa0c731e0dfc80), frozen before its runs. The key is not armed.

## 2026-12-28: the reading of the code, and the guard before the integer step

newuser-fixes read the code (`READER2_newuser.md`). The mend is right as it stands. **The guard came too late:** the updates lose the
matrix, and the guard judged it after the integer step. In s27 without L2W the integer step worked on a matrix that is not valid at 3
epochs (minutes 94.5, 105.5 and 111.5; scaled -1.0e-9, -1.1e-9, -9.4e-9). Nothing went wrong there, but an integer that is held on such
a matrix outlives the epoch in which the matrix is mended.

Built (f8e84c9): the matrix is judged before the integer step and again after the last step that writes it. The second step still knows
the largest variance that the epoch's updates have read. Both count as one epoch, and the line at the run's end says how many of the epochs
were lost before the integer step. A restart of the whole covariance marks every ambiguity in the satellite table.

Two smaller points were not taken up. A satellite started anew does not mend a negative variance of the position itself, so trying one first
gains nothing. A frozen reference's row is set to exact zeros and an update keeps them; an alarm there could only start the whole filter
anew.

## 2026-12-28: the mend with its key on, 11,322 starts

On the cluster, one engine (bac0cab), key off against key on, both sides new. Forecast `FORECAST_step2.md` (efaa0c731e0dfc80); HPC's tables in
`gates/hpc_1227/covariance_valid/step2/`, counted again with `step2_mine.py`.

| | the record's 868 at five start times | 434 without L2W | hourly, two systems | hourly, three |
|---|---|---|---|---|
| starts | 4,340 | 434 | 3,272 | 3,276, 4 of them without data |
| starts in which the refusal acts | 82 | 3 | 32 | 56 |
| tables unlike | the same 82 | the same 3 | the same 32 | the same 56 |
| starts in which the guard acts, key off and on | 8 and **0** | 3 and **0** | 0 and 0 | 0 and 0 |
| 3D error after the first hour, change: median, worst, best (mm) | 0.00, +1.45, -1.50 | 0.00, 0.00, 0.00 | 0.00, +0.05, -0.45 | 0.00, +0.25, -9.30 |
| last hour, change: worst, best (mm) | +0.10, -4.90 | +0.05, -0.05 | +0.10, -0.45 | +0.30, -4.15 |
| first lasting fix later | none | none | none | none |
| reference back and forth, five or more in a row, key off and on | 100 and 82 | 12 and 10 | 6 and 5 | 39 and 27 |

- **Integers against truth,** the 122 simulator starts at five times: none wrong on either side. Right with two systems 7,552,244 (off) and
  7,561,488 (on), with GPS alone 3,622,582 on both.
- **The two standard starts with an invalid matrix** need no guard with the key on, at any of the five start times.
- **The cost:** six starts with three systems keep a reference below 45 degrees for over 30 minutes (58.5 at most, the lowest at 23.7
  degrees). Their errors move by 0.05 mm at most.
- **MISSED: I expected no reference back and forth in the hourly sets, and 5 and 27 starts are left.** In 5 and 20 of them the rule refuses
  nothing, because no held pair is at stake. In the other 7 it refuses and a part stays. The going to and fro as such is not this card's
  matter: it costs nothing here once no held pair is beside it.

The other lines of the forecast are met, and none that stops the arming is hit.

## 2026-12-28: on round 55's base, and what the two standard starts hang on

The code of 5cc55d7 (round 55 merged in, the guard at both steps), key off, against round 55's engine on round 55's files.

- **The 868 standard starts: every table the same bytes in all of them, and the guard acts in none.** The choice is named at the same 19.
- **The 434 without L2W:** three move, by 0.1 mm at most: GL16sq0r4_s27, GL16sq0r4_s32 and GS16sq0r4_s32 (3, 2 and 1 epochs, all lost before the
  integer step, all answered by rounding).
- **19 networks** (eight days and the simulator with two systems and with GPS alone, the simulator's run with the stop): the products the same
  bytes, the guard silent in the built-in and in the testing receivers. New are only the rows `sta_user_signals`.

**The two standard starts stand at the edge.** On the base of this morning (2805f1a) they lost the matrix, on round 55's they do not, with the
same engine. On Windows, with round 55's engine: on the product of the record before (rerun J) GS16sq0r4_s32 ends 35 epochs with an invalid
matrix (minutes 87.5 to 105.0, down to -2.0 where a sound one has no eigenvalue below 0) and no variance below zero; the guard answers
once, and none is left; the position moves by 0.1 mm at 7 epochs. On round 55's product the same start is sound. **So the last digits of the
network's product decide whether the matrix is lost,** and a count of such starts on one record says little about the next one. The mend takes
the cause away in either case.

Without L2W the integer step of s27 is handed an invalid matrix at 209 of 600 epochs by round 55's engine, and at none with the guard.

## 2026-12-28: the third latch rule of card PLB on the mended filter

On the cluster's build that rule alone runs GL16sq0r4_s27 without L2W to 84 m: 351 epochs end with an invalid matrix. With the guard alone, and with
guard and mend, no epoch does; the largest error after the first hour is 0.16 m and the last hour's median 21 mm. That is where this start
ends without the third rule as well (22 mm), not at millimeters. Of the other 433 starts none is worse by over 5 mm. Its integers against truth
are not checked yet. The rule comes back on a branch of its own after this card's code is in.

## 2026-12-28: the mend's key armed in the 14 reference files

`estimation.between_satellite_sd.pivot_keeps_held_pairs` true in golden_field_refound and golden_sim_refound and through them in the day files and the GPS-only files (14 files), by the managing session on the author's word of 2026-12-27 ("adopt everything that is helpful"). The frozen and the BeiDou lineages stay without it, as they are without `pivot_needs_state`. Proof: section on the 11,322 starts above; page `D:/GnssProcessorSupport/gates/userside_1221/ARM_READY_cvg.md`.

- **What moves:** 19 of the record's 868 receiver starts. Over all 11,322 starts none is worse by over 1.45 mm after the first hour, no first lasting fix comes later, no integer is wrong against the simulator's truth.
- **What the guard has left to do with the key on:** nothing in any of these starts. It stays in, without a key.
- **Known limits:** the reference still goes back and forth in 5 and 27 of the hourly starts (6 and 39 without the key), in 25 of these 32 because no held pair is at stake. Six starts with three systems keep a reference below 45 degrees for over 30 minutes, the lowest at 23.7 degrees; they move by at most 0.05 mm.
- **The networks do not move:** 19 of 19 with the same product bytes. This shows that the key does no harm there, not that it acts there.
