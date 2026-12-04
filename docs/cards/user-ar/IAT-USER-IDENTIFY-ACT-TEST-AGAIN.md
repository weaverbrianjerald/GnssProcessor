# IAT: the user's identification acts on the named satellite and tests again (two faults in one epoch)

**STATUS**

- **id:** IAT
- **topic:** user-ar
- **status:** open
- **summary:** Results 2026-12-04 in section 5 (the pair reset's one field epoch costs 3 m; ruling open). Pre-registered
  2026-12-03 at the managing session's order (part 2 of its order after card GL5U3
  section 9). One key, `estimation.innovation_identification_iterate`, default off and identical when off, on the
  branch of the pivot fix (`user/mw-zero-slip-2026-12-03`). When the identification's first candidate is significant
  and a second candidate is significant given it, the first is given the response of a clear identity (its reset, or
  the forced pivot handover), and the identification runs again on the next update pass, within the epoch. The
  iteration stops when nothing is significant, when the two leading candidates are not separable (a test with its
  null and level, section 2), or at a bound from the epoch's phase rows. At an epoch where the identification acted
  or ended not separable, the post-fit worst-row rule does not re-seed a held ambiguity from code. Independent of the
  key: every code re-seed of an ambiguity by the post-fit test logs one info line and counts at run end, held and
  floating apart.
- **dates:** 2026-12-03 (pre-registration: the rule, the tests and their bars, written before the first run);
  2026-12-04 (results of engines iat1 to iat3, the amendment of the not-separable response, the held rule; section 5).
- **knobs / posture:** `estimation.innovation_identification_iterate` (new, default off, ledger UNVALIDATED); it
  requires `estimation.innovation_identification` and `estimation.innovation_identification_pivot_handover` (card
  GL5U3 section 9). None armed.
- **code:** branch `user/mw-zero-slip-2026-12-03` (worktree `D:/GnssProcessorSupport/worktrees/mwz`), on f669697 (the
  pivot fix): da506b6 (the rule), 3a7b51b (the amendment, the held rule, the default-log events).
- **run dirs:** `runs_gps/_rap_iat_*`, `_rap_iat2_*`, `_rap_iat3_*` (truth bed), `_rap_agu3_iatf_*` (key on),
  `_rap_agu3_iatc_*` (same engine, key off), `_rap_agu3_e26iat{,c}_146_wuh2`; first-build copies in
  `runs_gps/_user/dfg/iat12_logs/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-03 after the WUH2 day-146 reading. Evidence,
  linked and not copied: card [GL5U3](GL5U3-USER-ALL-CHANNELS-AND-THREE-BAND-ROW.md) section 9 (the day-143 reading,
  WUH2 05:26:00) and the day-146 reading of the three-band user (WUH2 05:13:30 to 05:14:00), shared note
  `gl5u3_wuh2_146_release_2026-12-03.md` of the managing session's notes folder, with the worst-row census of the
  same day (`gl5u3_worstrow_reading_2026-12-03.md`).

**Outcome.** Results 2026-12-04 (section 5). With the key both WUH2 cases meet their bar. Day 143 05:26:00: G09
reset, 1.31 m spike gone, 4 holds kept. Day 146 three-band: median 3D after the event 0.10 m against 0.54 m.
Truth bed: T1 3 of 5 (+1/-1 fixed; two held and pivot plus another fail with and without the key, a masking by a
third satellite); T2 52 of 52 unchanged; T3 clean. Field: 83 of 85 starts identical to the pivot-only row. Under the
key the worst-row rule never acts. The amended pair reset costs 3 m at its one field epoch (145 bake 03:37:00), where
the withdrawn exclusion held 0.5 m; ruling open.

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

## 5. 2026-12-04: results, the amendment and the held rule

**Builds.** Branch `user/mw-zero-slip-2026-12-03`. Engines in `gates/exe/x64-Release` (Release, unity):

| engine | commit | sha256[:16] | what it adds |
|---|---|---|---|
| `gnss_processor_iat1.exe` | da506b6 | 297e66ed34196801 | the rule of section 1 (truth bed) |
| `gnss_processor_iat2.exe` | da506b6 | 88e5a28fcb26a6c3 | the code re-seed run-end line on the real-time path (field) |
| `gnss_processor_iat3.exe` | 3a7b51b | 5fd0e3b1840e07e9 | the amendment, the held rule and the default-log events below |

Unit suites InnovationIterate (9 cases) and PostFitEventLog (4 cases); the named Debug tests 48 of 48. Every run of
this section exit 0. The first-build traces and logs are kept in `runs_gps/_user/dfg/iat12_logs/<tag>/`; the iat3
runs reuse the tags.

**Amendment (the managing session, 2026-12-04), replacing item 5 of section 1.** Two candidates that are not
separable both get the response of a clear identity: the full reset of their phase ambiguities (code re-seed),
counted as a pair reset with both named, never a third satellite. A pivot among them gets the forced handover, both
barred from the pivot, then its reset on a later pass of the epoch. The exclusion of both candidates' rows is
withdrawn: it would hold a slipped satellite's tight value across epochs while the pair stays inseparable.

**Held rule (defect of the first build, corrected in iat3).** Item 6 of section 1 and the re-seed counters read the
census rule on the ambiguity's own variance. The resolver applies it to a difference of two ambiguities. A field
hold keeps its own variance at the receiver-wide 3.6e-4 m2 (WUH2, day 143) or 1.6e-4 m2 (day 146, three-band) while
its pair sits near the hold variance 1e-7 m2, so the first build counted every field hold as floating (on the truth
bed the own variance is 2e-9 m2, so the bed was read right). In iat3 an ambiguity is held when its difference with
some ambiguity of the same signal and constellation is at most ten times the hold variance (`isHeldByAnyPair`). No
trace moved: under the key the worst-row rule never acted in the field, so the held guard never applied.

**Default log, independent of the key (iat3).** The closed-loop user's `rt_engine.log` carries one line per post-fit
phase reset or exclusion: the rule (identification, identification pair, pivot handover, old pivot, worst-row,
worst-row correlated, sub-cycle floor, held left out, coherent pivot, non-pivot multi-band slip), the satellite, its
signals, the statistic against its bound and the slip estimate. It also carries one line at each row's return, the
code re-seed lines, and the identification's significant identities per pass with the runner-up and a third
candidate. A run-end line counts them by rule. Log only, no trace changes. Grader `_user/dfg/iat_events.py`.

### Truth bed (iat1; iat3 byte-identical on all 66 arms)

T1, two slips at 04:15:00 (pivot G12, G29 floating; sizes in cycles L1C/L2W, one carrier each):

| case | slips | key on | key off (pivot key only) |
|---|---|---|---|
| hf, held and floating | G25 +1/0, G29 +1/0 | PASS: both reset at the epoch, nothing innocent, 0 held off | the same |
| 12, L1C and L2W | G25 +1/0, G10 0/+1 | PASS: both reset at the epoch, 0 held off | the same |
| pm, +1 and -1 | G24 +1/0, G32 -1/0 | PASS: both reset at the epoch, peak 0.074 m, 0 held off | FAIL: G10 reset (innocent), G32 missed until 05:04:30, 1479 of 4398 held off, peak 0.718 m |
| hh, two held | G24 +1/0, G15 +1/0 | FAIL: G12 named (T 209) and handed over, though innocent; step 2 names G29 (innocent) with G24 significant given it; no further post-fit action; 80 of 1548 held off, peak 0.434 m | FAIL: G24 reset, G29 (innocent) re-seeded, G15 missed; 433 of 3789 held off |
| pv, the pivot and another | G12 +1/0, G24 +1/0 | FAIL: G25 named (T 380, innocent) and reset; 568 of 1413 held off, peak 0.719 m | FAIL: the same in effect, 572 of 1428 held off |

In hh and pv the first identity names a satellite that did not slip, so acting on it cannot help. Reading (not
tested): the hypotheses are one satellite each and the user's position is free each epoch (sigma 54.8 m). Two equal
+1-cycle L1C slips are then explained better by a third satellite's column than by either slipped one, so the
slipped pair masks itself. Pair hypotheses are not built (the managing session, 2026-12-04): the two-slip cases are
judged after merge round 4 on the engine with the geometry-free jump test (`estimation.cycle_slip.gf_jump_m` 8).

T2: 52 of 52 single-slip cases byte-identical to the pivot-only runs (`tbs2`, `tbs3`, mwz6); key off byte-identical
to mwz6 (2 checks). T3: the clean file with the key, 0 actions, traces identical to the key off. The bed has no
not-separable epoch, so the amendment is untested on it.

### Field, 85 starts (`agu3_iatf` key on, `agu3_iatc` the same engine key off)

Control against the pivot-only row `agu3_rpbp`: 85 of 85 identical in both traces (iat2 and iat3). Key on
against `agu3_rpbp`, hours 2 to 6 of each start:

| start | iat2: median / max 3D, epochs over 0.5 m, held share | iat3 | rpbp |
|---|---|---|---|
| 143 wuh2 | 0.078 / 0.377 m, 0, 0.533 | identical to iat2 | 0.084 / 1.312 m, 1, 0.325 |
| 145 bake | 0.024 / 0.284 m, 0, 0.671 | 0.215 / 0.625 m, 8, 0.000 | 0.164 / 0.904 m, 30, 0.000 |

The other 83 starts identical to `agu3_rpbp`. iat3 against iat2: 231 of 232 arms byte-identical; the one that moves
is 145 bake, the only not-separable epoch.

**145 bake 03:37:00 under the pair reset.** First pass: G26 T 186.3 over 18.0, runner-up G32 T_cond 109.3 over
18.0, rho 0.898, p_mis 1.01e-3 against the level 1e-3 (not separable by 0.01e-3), and a third candidate G04
T_cond 106.4, also over its point. Raw L1-L2 second difference at the epoch: G26 +0.049 m, G32 -0.389 m, G04
+0.265 m (the control's worst-row reset of G04 at this epoch). The pair reset re-seeds G26 and G32 from code and
leaves G04's disturbed rows in the update. 3D: 1.70 m at 03:37:00 (all three arms equal there), then

| sod | iat3, pair reset | iat2, both rows left out | rpbp |
|---|---|---|---|
| 03:37:30 | 2.785 | 0.534 | 0.459 |
| 03:38:00 | 3.134 | 0.625 | 0.414 |
| 03:41:00 | 2.841 | 0.544 | 1.054 |
| 03:45:00 | 2.364 | 0.421 | 1.182 |
| 03:49:30 | 1.586 | 0.354 | 1.130 |

G04 is named clear at 03:38:30 (T 1033) and reset; the two re-seeded floats had by then settled on the biased
position and carry it for tens of minutes (the WUH2 day-146 mechanism, here on floats in the first hour). On the one
field epoch it reaches, the amended rule costs more than the withdrawn exclusion and more than the row without the
key. The ruling on it is the managing session's; no change is built.

**The two iterations of iat2 without a raw-phase jump at their epoch**, both in 145 bake after the not-separable
exclusion. 03:37:30 G06 (runner-up significant and separable, second difference -0.017 m) and 03:38:30 G04
(+0.035 m); both floating re-seeds. Cost: 3D 0.534 and 0.625 m against rpbp's 0.459 and 0.414 m at those epochs
(+7.5 and +21.1 cm). After 03:41:00 iat2 runs 0.35 to 0.55 m against rpbp's 1.05 to 1.37 m. G04 had jumped
+0.265 m at 03:37:00, unrepaired, so the 03:38:30 reset answers that earlier jump. The raw-phase check reads the
reset epoch only.

**Every post-fit reset or exclusion, iat3, by rule** (raw-phase rule of `worstrow_census.py`; per line in
`_user/dfg/iat3_events.txt`):

| rule | key on | key off |
|---|---|---|
| identification, jump yes | 72 | 66 |
| identification, no jump at the epoch | 5 | 4 |
| identification, L1 only | 1 | 2 |
| identification pair, jump yes | 2 (145 bake, G26 and G32) | 0 |
| worst-row and correlated, jump yes | 0 | 8 (145 bake 6, 145 wuh2 G25 2) |
| worst-row and correlated, no jump | 0 | 6 (143 wuh2: G06, G11, G25) |
| sub-cycle floor exclusion | 0 | 1 (145 bake G03, jump yes) |
| coherent pivot | 11 lines, no jump on the pivot | 9 lines, 1 with a jump |

Code re-seeds from the run-end line (held read from the pairs): key on, worst-row held 0 floating 0, identification
held 16 floating 143; key off, worst-row held 4 floating 10 (the 4 held are G06 and G11 at 143 wuh2, no jump),
identification held 14 floating 128. Rows back 160 (key on) and 156 (key off); 10 and 9 still out at the end (a
satellite that set). The five identification resets without a jump at their epoch, the same with the key on and
off apart from 145 bake 03:38:30: 144 wuh2 04:39:30 G17 (+0.023 m) and 05:17:00 G25 (+0.036), 145 bake 03:18:30
G26 (+0.014), 145 wuh2 04:59:30 G25 (+0.000), each a clear identity with T 243 to 732. The coherent-pivot lines
include code signals (C1C, C2W) with medians of hundreds of metres to kilometres (145 arht 04:26:00, 143 wuh2
05:44:30, 145 wuh2 05:33:00), the same with the key on and off; not read here.

**What is left for the worst-row rule under the key** (the managing session's question): nothing in these 85
starts, in either build. Of its 14 re-seeds in the control, the 6 without a jump are 143 wuh2 (G06, G11, G25), which
the key replaces by the reset of G09. Most of the 8 with a jump (145 bake 03:33:00 G28; 03:44:00 G04; 145 wuh2
05:20:00 G25) are taken under the key by the identification on the same satellite at the same epoch. 145 bake
03:37:00 G04 is taken one epoch later (the third candidate of the pair), and 03:41:00 G28 and G03 lie where the two
runs' states have already parted. Whether the jump test acts on them is not measured on this engine.

**F2.** Day 143 05:26:00 (`agu3_iatf_143_wuh2`): G09 reset at the epoch (T 1318.8, runner-up G13 T_cond 59.9,
separable, p_mis 8.8e-145); step 2 names G13 clear (T 59.7) with no further post-fit action; G06, G11 and G25 not
touched. 3D 0.084 m against rpbp's 1.312 m at the epoch; 4 holds kept. Day 146 three-band (`agu3_e26iat_146_wuh2`
against the same engine key off, identical to `e26l5`): G09 reset at 05:12:30 and at 05:13:30 (runner-up G25
significant and separable); G06 and G11 not re-seeded; 3D after 05:13:30 median 0.102 m (max 0.377 m) against
0.540 m (max 1.055 m), 4 holds kept against 0. Both bars met.

**F3, F4** are the event table above. The control's held re-seeds by the worst-row rule: 4 (143 wuh2 G06 and G11
on L1C and L2W), none with a raw-phase jump.

**A clear identity the post-fit test never sees** (143 wuh2 05:48:00, key on): G25 named clear for three epochs
(T 63.7, 39.7, 27.1) with 0 of 32 rows over the post-fit threshold, so nothing acts, and the 5 holds take the
error (3D 0.377 m, against rpbp's 0.257 m float). A clear identity acts only through the post-fit test's first phase
action; this is not changed by either key.

**The stale pivot map** (`KalmanOutlierResponse.cpp`, the outlier response near line 156 and the complete reset
near line 493). Both read the filter's measurement-model pivot map, which the engines never fill (GL5U3 section 9).
In the outlier response the pivot falls back to the reference end of the row's pair, which is the live pivot, so it
acts correctly; with no reference end it would warn "pivot lookup returned empty". The complete reset has no
fallback: it would set the pivot's ambiguity and ionosphere variances from frozen (0) to the initial variance. Count
over 310 logs (the 85 starts with the keys on and off, the pivot-only row, the truth bed): 0 complete resets and 0
empty lookups. A defect that does not act in these runs; no fix inside this card.
