# IAT: the user's identification acts on the named satellite and tests again (two faults in one epoch)

**STATUS**

- **id:** IAT
- **topic:** user-ar
- **status:** open
- **summary:** Verdict 2026-12-04 (the managing session's ruling): not recommended for arming; the act-then-test key
  and the pivot hand-over stay default off and UNVALIDATED, and the line of work stops (no further engine, field row or
  pair hypotheses). Under the jump test neither gains on the truth bed or on the 85 field starts; one harm at 145_bake
  with the pair reset of 3a7b51b; the fallback of record, b7d5c6e, is not measured in the field.
  Results 2026-12-04 in sections 5 to 8 (section 6: on the truth bed the pair reset with the passes
  going on, iat4, is the better fallback; under the jump test the key is inert; section 7: on m1204r4 the keys with
  the jump test equal the jump test alone at 84 of 85 field starts, and the round-4 pair reset costs 145_bake 25.7 cm;
  section 8: two readings from disk).
  Pre-registered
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
  2026-12-04 (results of engines iat1 to iat3, the amendment of the not-separable response, the held rule; section 5;
  the fallback decided on the truth bed, engine iat4, the jump test with the key on merge round 4; section 6);
  the combined row after merge round 4 with the GF jump test, rule before the runs; section 7; the gross
  single-satellite rows and the user's lack of a pre-update gross-error test, the 144 wuh2 first fix; section 8).
  Verdict 2026-12-04 (header revision; the ledger rows of both keys on mwz at 3466cf8).
- **knobs / posture:** `estimation.innovation_identification_iterate` (new, default off, ledger UNVALIDATED); it
  requires `estimation.innovation_identification` and `estimation.innovation_identification_pivot_handover` (card
  GL5U3 section 9). None armed.
- **code:** branch `user/mw-zero-slip-2026-12-03` (worktree `D:/GnssProcessorSupport/worktrees/mwz`), on f669697 (the
  pivot fix): da506b6 (the rule), 3a7b51b (the amendment, the held rule, the default-log events; in merge round 4),
  b7d5c6e (the passes go on after a pair reset; round 5's list), c114abe (its ledger row: settled on truth).
- **run dirs:** `runs_gps/_rap_iat_*`, `_rap_iat2_*`, `_rap_iat3_*` (truth bed), `_rap_agu3_iatf_*` (key on),
  `_rap_agu3_iatc_*` (same engine, key off), `_rap_agu3_e26iat{,c}_146_wuh2`; first-build copies in
  `runs_gps/_user/dfg/iat12_logs/`; section 6: `_rap_iab_*` (fallbacks and round 4), `_rap_i4iat*` (iat4 on T1 to T3).
- **source:** the managing session (`local_b007c645`), order of 2026-12-03 after the WUH2 day-146 reading. Evidence,
  linked and not copied: card [GL5U3](GL5U3-USER-ALL-CHANNELS-AND-THREE-BAND-ROW.md) section 9 (the day-143 reading,
  WUH2 05:26:00) and the day-146 reading of the three-band user (WUH2 05:13:30 to 05:14:00), shared note
  `gl5u3_wuh2_146_release_2026-12-03.md` of the managing session's notes folder, with the worst-row census of the
  same day (`gl5u3_worstrow_reading_2026-12-03.md`).

**Outcome.** Verdict 2026-12-04: not recommended for arming; both identification keys stay off and UNVALIDATED.
With the key both WUH2 cases met their bar, and on the truth bed the pair reset with the passes going on (b7d5c6e) is
the better not-separable fallback (0.15 m against 1.15 m in the one case where a fallback acts). Under the jump test
the keys change nothing: ten injected cases identical, 84 of 85 field starts identical (section 7). The one field
difference is a harm: at 145_bake the pair reset of 3a7b51b hands over the pivot, 28.16 cm settled against 2.48 cm.
b7d5c6e is not measured in the field.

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

## 6. 2026-12-04: the not-separable fallback decided on the truth bed; the jump test with the key

Order of the managing session, 2026-12-04 (its points 2 to 5 after section 5). The iat3 report is accepted; the
branch went into merge round 4 at 3a7b51b (keys off). The fallback for a not-separable pair is decided on the truth
bed, injections only, among three rules on the same key: rows left out (engine iat2, da506b6), pair reset (iat3,
3a7b51b) and the pair reset with the passes going on (iat4, below); key off on iat3 is the control.

**Point 2: why the third satellite stayed in at 145 bake 03:37:00 (iat3).** After the pair reset one more pass ran
(max |sres| 4.188, 0 of 24 rows over the threshold) and the epoch was committed. The pair reset set the iteration to
its end (item 3 of section 1 as built), so no retest ran and G04's statistic on that pass was not computed. The
third slipped satellite was left in by the build (the passes stopped at the pair reset by construction), not by a
test that found it insignificant.

**iat4** (b7d5c6e, `gnss_processor_iat4.exe`, sha256[:16] 799308dd7db8035e; Release, unity; named Debug tests 48 of
48). One commit on the same key, the variant the order approved: a pair reset no longer ends the passes, and the
pair's phase rows count against the bound 2 (c + q) <= m before it acts; a later pass's identity (step 2 or beyond)
that is still significant and unused acts with no post-fit row over the threshold (the first pass's identity acts
only through a post-fit action, as before). Ledger row amended in the same commit.

**Cases** (`runs_gps/_user/dfg/make_iab.py`, arms `_rap_iab_<case>_<variant>`, spec `inject_spec_iab.json`, grader
`iab_grade.py`; every run exit 0):

| case | slips (L1C/L2W cycles) | epoch | state | identities as logged |
|---|---|---|---|---|
| ahold | G25 -1/-1, G10 -2/0, G32 0/-1 | 04:15:00 | all held | G10 T 2257.0, runner-up G32 T_cond 542.7, rho 0.685, p_mis 1.6e-79; G25 caught before the update (MW) |
| afloat | G25 -1/-1, G10 -2/0, G23 0/-1 | 03:30:00 | floating | G10 T 340.7 clear; G25 and G23 caught before the update (MW) |
| bns | G24 +1/0, G13 -1/0 | 03:13:30 | floating | G24 T 76.3, runner-up G13 T_cond 85.5, rho 0.849, p_mis 8.16e-3 (not separable); no row over the threshold |
| pns | G10 -2/0, G24 +1/0, G13 -1/0 | 03:13:30 | floating | step 1 G10 T 1163.6 (runner-up G24, separable); step 2 G24 T 74.5, runner-up G13 T_cond 83.8, rho 0.837, p_mis 6.83e-3 (not separable), no row over the threshold |

Probes for case b (iat3): G15/G24 and G24/G13 one-carrier pairs at 03:13:00 and 03:13:30 (same-sign pairs separable,
p_mis 1e-6 to 1e-16; L2W slips caught before the update), and six both-carrier pairs on held satellites at 04:15:00
(MW and the ionosphere release catch four; G10/G32 separable, p_mis 1e-26 and 1e-51). The bed gives a not-separable
pair only with floating one-carrier slips of opposite sign, and there the post-fit test stays under its threshold.

**Results** (3D error in m; "stays under" = from that time after the event to the end of the run; held off = held
samples at least half a cycle from truth plus the injected cycles):

| case | rule | peak | +1 min | +5 min | +15 min | +30 min | stays under 10 cm | stays under 5 cm | held off (of held) | hold share % |
|---|---|---|---|---|---|---|---|---|---|---|
| ahold | rows left out, pair reset, passes go on | 0.401 | 0.177 | 0.032 | 0.067 | 0.015 | +4m00s | +87m30s | 0 (4188) | 71.7 |
| ahold | key off | 0.402 | 0.177 | 0.033 | 0.066 | 0.015 | +4m30s | +87m30s | 0 (4188) | 71.7 |
| afloat | all four | 0.156 | 0.057 | 0.080 | 0.029 | 0.030 | +0m30s | +132m30s | 0 (4803) | 74.7 |
| bns | all four | 1.265 | 1.248 | 1.237 | 0.627 | 0.424 | +165m00s | never | 0 (0) | 0.0 |
| pns | rows left out, pair reset | 1.153 | 1.149 | 1.030 | 0.492 | 0.508 | +165m00s | never | 0 (0) | 0.0 |
| pns | key off | 1.158 | 1.154 | 1.034 | 0.493 | 0.508 | +165m00s | never | 0 (0) | 0.0 |
| pns | passes go on (iat4) | 0.146 | 0.146 | 0.036 | 0.039 | 0.010 | +1m30s | +149m00s | 0 (4978) | 81.1 |

Resets by rule (rt_engine events; iat2 has no event lines, its resets read from the per-satellite trace, the same
satellites at the same epoch). ahold: identification G10 then G32 (step 2, clear) under each rule; worst-row G10
L1C, G32 L2W and three correlated rows under the key off; G25 by MW and the ionosphere release under all four.
afloat: identification G10 under all four. bns: the ionosphere release refloats G13 and G24 (bound 0.168 m against
innovations +0.169 m and -0.236 m) under all four, and the identification then names G24 significant, not clear, for
15 epochs with nothing acting. pns: identification G10 under all four; under iat4 also the identification pair rule
on G24 and G13 at step 2 (6 rows), step 3 quiet; under the other three G24 and G13 stay in.

The three rules give the same trace in ahold, afloat and bns; they part only in pns, where iat4 alone acts on the pair
and the others leave both slipped satellites in for the run (no hold for the rest of the run).

**iat4 on T1 to T3** (the 58 key-on arms of section 5, copies `_rap_i4iat*`): traces byte-identical to iat3 on 56
(T2's 52, T3, T1 hf, 12 and pm). The two that part are the masking cases, which fail under every rule:

| case | rule | peak | +30 min | held off (of held) | resets at 04:15:00 |
|---|---|---|---|---|---|
| hh (G24 +1/0, G15 +1/0) | key off | 0.566 | 0.308 | 433 (3789) | worst-row |
| hh | iat3 | 0.434 | 0.366 | 80 (1548) | as section 5 |
| hh | iat4 | 0.472 | 0.370 | 246 (2820) | G12 (pivot, handover then reset), G29; step 3 G24 / G15 not separable (rho 0.941, p_mis 0.168) stopped at the bound (6 + 6 columns, 21 phase rows) |
| pv (G12 +1/0, G24 +1/0) | key off | 0.719 | 0.669 | 572 (1428) | worst-row |
| pv | iat3 | 0.719 | 0.669 | 568 (1413) | as section 5 |
| pv | iat4 | 0.582 | 0.576 | 110 (1395) | G25, G15, G23 (all innocent); step 4 quiet |

**Reading.** On the one truth case where a fallback acts (pns), the pair reset with the passes going on is better
by an order of magnitude in every measure, with no wrong held sample; the rows left out and the pair reset of iat3
are identical to the key off there. Elsewhere the three agree, except the two masking cases, where all fail and iat4
resets more innocent satellites (hh: worse holds, pv: better). iat4 is the rule better on truth. Not measured on
iat4: the 85 field starts (it adds actions with no post-fit row over the threshold).

**Point 4: the jump test and the key** (round 4 engine `gnss_processor_m1204r4.exe`, int/2026-12-01 at 0296e63,
sha256[:16] dcc0d5b24c7382ea; key on = iat3's pair reset; jump = `estimation.cycle_slip.gf_jump_m` 8; arms
`_rap_iab_r4<case>_{off,on,offj8,onj8}`, 40 runs, exit 0). The key-off and key-on runs without the jump test are
byte-identical to the iat3 engine's (ahold checked).

| case | jump off, key off | jump off, key on | jump 8 m, key off | jump 8 m, key on |
|---|---|---|---|---|
| hf (G25 +1/0, G29 +1/0) | 0.070 / 0 (2874) | same | 0.070 / 0 (2865) | same |
| hh (G24 +1/0, G15 +1/0) | 0.566 / 433 (3789) | 0.434 / 80 (1548) | 0.070 / 0 (4604) | same |
| pv (G12 +1/0, G24 +1/0) | 0.719 / 572 (1428) | 0.719 / 568 (1413) | 0.070 / 0 (4651) | same |
| 12 (G25 +1/0, G10 0/+1) | 0.070 / 0 (4605) | same | 0.070 / 0 (4554) | same |
| pm (G24 +1/0, G32 -1/0) | 0.718 / 1479 (4398) | 0.074 / 0 (4779) | 0.070 / 0 (4644) | same |
| bc (G10 +1/+1, G32 +1/+1, both held) | 0.071 / 0 (4755) | 0.076 / 0 (4755) | 0.070 / 0 (4574) | same |
| ahold | 0.402 / 0 (4188), < 10 cm +4m30s | 0.401, +4m00s | 0.534 / 0 (4139), +1m30s | same |
| afloat | 0.156 / 0 (4803) | same | 0.090 / 0 (4794) | same |
| bns | 1.265 / 0 (0) | same | 0.160 / 0 (4794), < 10 cm +2m00s | same |
| pns | 1.158 / 0 (0) | 1.153 / 0 (0) | 0.194 / 0 (4939), < 10 cm +22m30s | same |

(peak 3D after the event in m / held samples off (of held).) With the jump test every injected slip of hh, pv, pm,
bns and pns is caught before the update ("GF jump", both carriers reset), and the key on and off give byte-identical
traces in all ten cases: under the jump test nothing reaches the iteration. The jump test's pair label is wrong for
two slips that it catches: G32 -1/0 is labelled (+8,+7) and G10 -2/0 (-11,-7) (geometry-free equivalents; both
ambiguities are reset, so the label does not act here).

**Registered here, not fixed in this card** (one line each):

- Stale pivot map: the outlier response and the complete reset in `KalmanOutlierResponse.cpp` read a pivot map the engines never fill; latent (0 complete resets, 0 empty lookups in 310 logs), the complete reset has no fallback.
- 143 wuh2 05:48:00: an identity clear for three epochs (G25, T 63.7 to 27.1) with no post-fit row over the threshold never acts and the 5 holds take the error (0.377 m against 0.257 m float).
- Ionosphere release on one-carrier slips (truth bed, bns and pns without the jump test, every rule): the release refloats both slipped satellites, the 3D error jumps to 1.2 m at the epoch, stays over 10 cm for 165 min and nothing is held for the rest of the run; with the jump test 0.16 m.

**Point 5: the km-size code medians of the coherent-pivot lines.** Each follows a gross single-satellite observation
in the epoch's first pass: 145 arht 04:26:00, the rising G24 with code residuals C1C -941 m and C2W +403 m; 143 wuh2
05:44:30 and 145 wuh2 05:33:00, G13 phase on L1 only with a slip estimate of +600 to +900 km. The first update
spreads it over the position, so every single-difference row carries a common offset, which the coherent detector
reads as the pivot's. A receiver clock step cancels in single-difference rows and is not the cause.
## 7. 2026-12-04: the combined row after merge round 4 (rule written before the runs)

**Why.** Merge round 4 of `int/2026-12-01` carries the GF jump test of card GFU (`estimation.cycle_slip.gf_jump_m`)
and both identification keys of this card (`estimation.innovation_identification_pivot_handover`,
`estimation.innovation_identification_iterate`), all default off. The managing session's order of 2026-12-04: read
whether the two mechanisms add, overlap or interfere when both are on. The rule is written here because card GFU
stands at the size bar (continued in GFU2) and two of the three keys are this card's.

**Engine and rows.** `gnss_processor_m1204r4.exe` (sha256 dcc0d5b24c7382ea…). The 85 E26 starts (17 receivers,
2026 days 143 to 147), each arm `_rap_agu3_rpbx_<doy>_<site>/arm.json` with only the named keys and the run paths
changed (every row, the control included, also carries `files.enable_product_parse_cache` true, set by
`rapid_arm.py` for a replay), in `runs_gps`:
- `agu3_r4c`: no key (the same-engine control), compared with `agu3_rpbx` trace for trace (closed_loop_trace.csv
  and closed_loop_sat_trace.csv byte for byte);
- `agu3_r4j`: `gf_jump_m` 8 (expected equal to the earlier row `gfu8`, whose arm is the same file content);
- `agu3_r4i`: both identification keys (expected equal to `agu3_iatf`, which differs from it in the Kalman-filter
  log level and the parse-cache setting only);
- `agu3_r4ji`: all three.
Each expectation is checked trace for trace and a difference is stated, not argued away.

**Readings** (per row and paired against `agu3_r4c`): per start the settled 3D median (from minute 60), the time
to 10 cm and to 5 cm, the share of epochs held after minute 60 (`mgr_e26_check.py`), and the first lasting hold
(the first of 10 held epochs in a row); the paired medians with the counts better, worse and equal; wrong-looking
holds (`wrong_holds.py`: a hold with 3D error above 20 cm for more than 5 minutes); the hold cost classes
(`hold_cost.py`, r4ji against each of r4j, r4i and r4c); the epochs above 20 cm and above 50 cm after minute 10;
every post-fit phase reset and exclusion by rule from the `rt_engine.log` events, with the code re-seeds held and
floating (`_user/dfg/iat_events.py`); and every start where r4ji differs from both r4j and r4i, named one by one
with the first epoch of difference and the event that starts it.

**Paired spread.** The largest |r4c minus agu3_rpbx| over the 85 starts, per quantity. Where r4c is identical to
agu3_rpbx the spread is the reading's own resolution: one epoch (0.5 min) for the times, 0.01 cm for the settled
3D median, 0.1 point for the held share.

**Add, overlap, interfere** (per start and quantity, D = row minus r4c): the two add when D(r4ji) is within the
spread of D(r4j) + D(r4i) with both non-zero; they overlap when D(r4ji) is within the spread of the larger of
D(r4j) and D(r4i) in size and not of their sum; they interfere when r4ji is worse than the better of r4j and r4i
beyond the spread. Starts where neither single key moves the quantity are counted apart.

**Harm** (the verdict rule): a start whose settled 3D median, time to 10 cm or time to 5 cm is worse in r4ji than in
the better of r4j and r4i beyond the paired spread, or a wrong-looking hold in r4ji with no overlapping
wrong-looking hold of the same start in either r4j or r4i. Each harm is named with its start and size. No harm: the
combined row stands for the author's decision as it is read.

### 2026-12-04 (03:35): results of the combined row

**Runs.** 340 runs on `gnss_processor_m1204r4.exe`, every one exit 0, in `runs_gps/_rap_agu3_r4{c,j,i,ji}_<doy>_<site>`.
Readers: `D:/GnssProcessorSupport/gates/search_pivot_pair/r4/r4_read.py` (output `r4_read.txt`,
`r4_per_start.csv`), the managing session's `wrong_holds.py`, `hold_cost.py` and `mgr_e26_check.py` (output
`mgr_tools.txt`) and `_user/dfg/iat_events.py` (output `iat_events.txt`), all in that folder.

**The fallback these rows carry.** m1204r4 has the not-separable response of 3a7b51b (the pair reset, both
candidates' phase ambiguities reset, a pivot among them handed over first). The fallback of record since section 6,
the passes going on after a pair reset (b7d5c6e), is not in m1204r4. Rows `agu3_r4i` and `agu3_r4ji` therefore carry
the pair reset.

**Identity.** `closed_loop_trace.csv` byte for byte, and `closed_loop_sat_trace.csv` value for value on the columns
both files have (merge round 4 adds seven `sd_*` columns to the satellite trace, so its bytes differ from every
earlier run):
- `agu3_r4c` against `agu3_rpbx`: 85 of 85 identical. The paired spread is therefore the resolution of each reading
  (0.5 min, 0.01 cm, 0.1 point);
- `agu3_r4j` against `gfu8`: 85 of 85 identical;
- `agu3_r4i` against `agu3_iatf`: 85 of 85 identical.

**The decision pair, `agu3_r4ji` against `agu3_r4j`.** The traces are identical at 84 of 85 starts. One start
differs, 145_bake, from 03:33:30:

| | r4j | r4ji |
|---|---|---|
| settled 3D median | 2.48 cm | 28.16 cm |
| time to 10 cm / 5 cm | 73.0 / 101.0 min | not reached / not reached |
| held share after minute 60 | 51.7 % | 19.6 % |
| first lasting hold | 92.0 min | 156.5 min |
| wrong-looking holds | 0 | 0 |

What starts the difference, from the default log (`rt_engine.log`) of both runs at 03:33:30, after five GF jumps
of G28 and G03 between 03:31:30 and 03:33:00 that both runs share:
- both: identification step 1 names G31 (T 2771.7 > 18.0, not clear; runner-up G03, T_cond 242.3); the coherent
  pivot rule resets G31 L1C;
- r4j: the worst-row rule resets G31 L1C (|s| 18.92 > 6.00), the worst-row correlated rule G31 L2W, the worst-row rule
  G03 L1C (|s| 7.25); code re-seeds of G31 L1C and L2W and G03 L1C, floating;
- r4ji: the identification rule resets G31 L1C and L2W (iteration step 1, runner-up significant and separable);
  identification step 2 names G03 (T 253.7 > 17.7) with G28 (T_cond 73.4 > 17.7) not separable (rho 0.940, p_mis
  2.83e-03 > 1e-03); the identification pair rule resets G03 L1C and L2W, and the pivot G28 is handed over by the
  pivot handover rule. At 03:41:30 a second handover (G03) and an old-pivot reset follow. Raw phase at 03:33:30:
  G03 jumps (+0.147 m), G31 does not (+0.013 m), G28 is not tested (a handover names no signal).
After 03:33:30 r4ji holds nothing until after minute 150 (3D error 53.5 cm at minute 90, 27.9 cm at minute 120,
14.8 cm at minute 150); r4j holds 4 to 7 integers from minute 93 at 0.3 to 3.9 cm. This is the epoch the ledger row of
`innovation_identification_iterate` already names for the pair reset (145_bake 03:37:00 in the row without the jump
test, where the pair was G26 and G32).

Hold cost, r4j (A) against r4ji (B), 20,399 epochs after minute 60: hold in both 15,433 (2.2 against 2.2 cm
median); hold in A only 124 (2.1 against 25.9 cm); hold in B only 47 (2.0 against 11.9 cm); hold in neither 4,795
(5.8 against 5.8 cm). Epochs above 20 cm 157 against 300, above 50 cm 0 against 66; every difference is 145_bake.
Paired (`mgr_e26_check.py pair`): settled 84 equal, 1 larger (145_bake +25.68 cm); t10 and t5 equal on every start
both reach; 145_bake reaches 10 cm in r4j only.

**The four rows** (medians over the 85 starts; paired against r4c):

| row | settled | to 10 cm | to 5 cm | held after 60 | first lasting hold | epochs > 20 / > 50 cm | wrong-looking holds |
|---|---|---|---|---|---|---|---|
| r4c | 2.40 cm | 40.75 min (84) | 55.00 min (71) | 95.0 % | 62.5 min | 2,292 / 484 | 2 |
| r4j | 2.48 cm | 41.50 min (85) | 57.25 min (74) | 86.7 % | 63.0 min | 2,284 / 427 | 1 |
| r4i | 2.40 cm | 40.75 min (84) | 55.00 min (71) | 95.0 % | 62.5 min | 2,355 / 468 | 2 |
| r4ji | 2.50 cm | 41.50 min (84) | 57.00 min (73) | 86.7 % | 63.0 min | 2,440 / 522 | 1 |

Paired against r4c: r4j settled better 34, worse 31, equal 20; t10 better 10, worse 17; held after 60 better 11,
worse 22. r4i equals r4c on every reading but one or two starts per reading (settled better 1, worse 1). The
wrong-looking holds are those of WUH2: 144 from minute 71.5 for 7 min (25.3 cm) in all four rows, 145 from minute
158.5 for 7 min (58.1 cm) in r4c and r4i only (the jump test removes it). Hold cost r4c against r4j: epochs above
50 cm 39 against 0, hold in A only 831 epochs (1.9 against 2.5 cm), hold in B only 438 (6.6 against 2.1 cm).

**Post-fit events by rule** (`iat_events.py`, run-end lines summed over the 85 starts):
- r4j: coherent pivot 12, identification 16, worst-row 4, worst-row correlated 1; code re-seeds floating 37, held 0;
- r4i: coherent pivot 11, identification 78, identification pair 2 (145_bake 03:37:00, G26 and G32); re-seeds
  identification held 16, floating 143;
- r4ji: coherent pivot 12, identification 18, identification pair 1, pivot handover 2, old pivot 1 (all of these
  three at 145_bake); re-seeds floating 40, held 0.
Under the jump test the identification resets fall from 78 to 18 and the held re-seeds from 16 to 0: the jump test
resets those arcs first, so the keys find nothing left to act on except at 145_bake. That matches the truth bed of
section 6 (identical traces with the keys on and off in all ten injected cases under the jump test).

**Add, overlap, interfere** (counts of starts; D = row minus r4c). Settled: neither moves 27, add 0, overlap 28,
interfere 30. t10: 60, 0, 8, 15 (2 other). t5: 49, 0, 8, 14 (14 other). Held after 60: 52, 0, 10, 23. First lasting
hold: 63, 0, 6, 16. These classes read the combination against the better of the two single keys. Since r4i equals
r4c almost everywhere and r4ji equals r4j everywhere but 145_bake, every "interfere" except 145_bake is a start where
the jump test alone is worse than the control: the jump test's own cost (card GFU), not an interaction. No start adds.

**Harm, by the rule as written.** The literal rule lists 61 readings at 36 starts. At 35 of them r4ji equals r4j
trace for trace and r4i (equal to the control) is the better one: the listing measures the jump test against the
control, which the rule did not intend to judge. The one harm of the combination is 145_bake: settled 28.16 against
2.48 cm (beyond the 0.01 cm spread by 25.7 cm), 10 cm and 5 cm not reached against 73.0 and 101.0 min, held after
minute 60 19.6 against 51.7 %. Its cause is the pair reset of 3a7b51b with a forced pivot handover. No new
wrong-looking hold.

**Reading.** Under the jump test the two identification keys change one start of 85. At that start their round-4
fallback (the pair reset) costs 25.7 cm in the settled median and the start's convergence. The pair r4ji against r4j
is not equal within the neutral spread, and the only difference is this harm. Whether the fallback of record
(b7d5c6e, the passes going on) removes it at 145_bake under the jump test is not measured here: that needs an engine
with b7d5c6e and the jump test. Nothing in these rows shows a gain from the keys under the jump test.

**Correction (2026-12-04, 04:00).** The seven `sd_*` columns of `closed_loop_sat_trace.csv` came with merge round 3,
not merge round 4 as the identity paragraph above says: the round-3 rows `agu3_rpbr` and `gfu8` carry them,
`agu3_rpbx` does not. The identity counts stand (checked by the managing session: the round-4 identity pair is
byte-identical in both traces by raw hash).

## 8. 2026-12-04: two readings from disk (gross single-satellite rows; the 144 wuh2 hold at 04:11:30)

Ordered by the managing session after accepting section 6 (its rulings: the passes-going-on rule, b7d5c6e, is the
key's fallback of record, on round 5's list; the key's value waits on the field pair `agu3_r4ji` against `agu3_r4j`).
Section 7 is left to the combined-row section of branch `docs/r4-combined-2026-12-04`. No build and no run: the
runs read are `agu3_rpbr` (the reference user row) and `agu3_r4j` (merge round 4, jump test alone), with the
filter logs of `agu3_iatf` (round 3 engine, key on, filter log at info) for the first-pass rows. Every start is an
E26 start at 03:00:00; none of these events is a cold start.

### Reading A: the gross single-satellite rows of section 6, point 5

**The rows.**

| start | epoch | satellite | what is gross |
|---|---|---|---|
| 145 arht | 04:25:30 to 04:26:30 | G24 (rising, elevation 10.2 to 10.6 degrees) | code: C1C -941.3 m against the pivot G14 at 04:25:30; at 04:26:00 C1C +907.5 m and C2W +402.8 m against the new pivot G22; the identification still names G24 at 04:26:30 (T 96,990) |
| 143 wuh2 | 05:44:00 to 05:44:30 | G13 (L1 only, 18.4 degrees, back after a gap) | phase: the new L1 ambiguity is seeded at -899,416 m (3.000 ms is 899,377 m; the rest is the epoch's code error, C1C -34.1 m); at 05:44:30 the phase is normal again, so the row steps by +899 km (T 2.7e12) |
| 145 wuh2 | 05:32:30 to 05:33:00 | G13 (L1 only, 19.2 degrees, back after a gap of 7 minutes) | phase: seeded at -599,615 m (2.000 ms is 599,585 m; C1C -22.7 m); at 05:33:00 a step of +600 km (T 1.3e12) |

The two WUH2 rows are a receiver's L1-only phase that comes back from a gap with a whole number of milliseconds
(2 and 3 ms) for one epoch. The arht row is a rising satellite's code, wrong by close to a kilometre for at least
three epochs.

**What followed** (3D error in m and holds; the two rows are identical to the millimetre at arht):

| start | row | at the epoch | peak in 30 min | holds |
|---|---|---|---|---|
| 145 arht | rpbr | 0.091 | 0.091 | 6 kept |
| 145 arht | r4j | 0.086 | 0.086 | 6 kept |
| 143 wuh2 | rpbr | 0.150 | 0.257 | float throughout (0 held) |
| 143 wuh2 | r4j | 0.041 | 0.107 | 4 to 0 at 05:44:30, 5 at 05:45:30 |
| 145 wuh2 | rpbr | 0.025 | 0.581 | 4 to 5 kept; the 0.53 m step at 05:39:00 comes after G13 has set and is not this row |
| 145 wuh2 | r4j | 0.046 | 0.097 | 4 to 5 kept |

**How each engine took it.**
- Both engines run the first update pass with the gross row in it.
- In r4j (arht and both WUH2 days) the first pass moves the state by hundreds of metres to kilometres. The post-fit coherent-pivot detector then reads the common offset as the pivot's: medians -1,050 m on L1C and -6,609 m on C1C (arht, pivot G14), and -36 m and -239 m (143 wuh2, pivot G21). It asks for a forced handover of an innocent pivot. On 143 wuh2 this drops the 4 holds for one epoch. The rpbr filter logs carry no coherent-pivot line at these epochs.
- The worst-row rule then removes the gross code row on a later pass (arht: G24 C1C and C2W, `Outlier flagged`).
- On the WUH2 days the outcome differs by engine:
  - rpbr resets G13 at the next epoch (ambiguity variance 1e6).
  - r4j keeps a split state of -449,714 m ambiguity and -449,694 m ionosphere (143, at 05:44:30, G13's last epoch in the trace) and -299,827 m and -299,796 m (145, from 05:33:00 to G13's last epoch, 05:34:30). On day 145 the identification names G13 clear at each of the three later epochs (T 192 to 199) with no post-fit row over the threshold, so nothing acts: the case of section 5's registered 05:48 line. The 3D error stays under 0.11 m because the split state carries a variance of 1.1e4 to 1.2e4 m2.

**Which pre-update screen would take such a row.**
- The user has one pre-update screen, the innovation screen of `src/core/realtime/RealTimeEngineScreen.cpp`. It holds out a row whose conditional normalized innovation exceeds k (6), with floors of 0.3 m on phase and 1.0 m on code, and re-floats a persistent phase row after 3 epochs.
- It would take the arht code rows (941 m against a floor of 1 m). It would take the WUH2 phase row at the epoch after the seed (600 to 900 km against a standard deviation near 150 m). At the seed epoch it could not: the new ambiguity absorbs the offset.
- Its key `network.closed_loop.innovation_screen` is KEEP_OFF in the ledger and absent from the GPS-only lineage's user (`agu3_rpbr` and `agu3_r4j` arms). The screen returns at its first statement, so the rows pass because the screen is off, not because they failed its test.
- The user's WLS seed (`src/core/math/WlsEstimator.cpp`) has no outlier rejection.

**The gross-error fallback (the author's cold-start rule).** No: the reference user has no gross-error test on a code
row before the update, since the one pre-update screen returns at `src/core/realtime/RealTimeEngineScreen.cpp:88`
(`if (!config_.innovationScreen()) return false;`) with its key off, and a code row hundreds of metres off is taken
out only after it has entered the first update pass, by the post-fit worst-row rule
(`src/core/filter/KalmanPostFitQc.cpp:1205`).

### Reading B: the 144 wuh2 hold from 04:11:30

The same in `agu3_rpbr`, `agu3_r4j` and `gfu8` to the millimetre over 04:08:00 to 04:21:00 (r4j confirmed); `gfu12`
first fixes one epoch later and holds the same shape (0.249 m at 04:12:30, 5 held).

**The deciding epoch is 03:59:00, not 04:11:30.** The first fix: WL-constrained, 4 narrow-lane pairs against the pivot G06, ratio
7.43 (threshold 5.0), success rate 0.999656.

| pair | wide lane (by code) | narrow-lane fraction at the decision (cycle) | stated sigma (cycle) | log odds |
|---|---|---|---|---|
| G09-G06 | -70 | +0.345 | 0.227 | 3.00 |
| G11-G06 | -15 | -0.400 | 0.194 | 2.65 |
| G17-G06 | -152 | +0.411 | 0.211 | 2.01 |
| G21-G06 | 69 | -0.170 | 0.126 | 20.76 |

- G12-G06's wide lane is refused at that epoch (undecided between 54 and 55).
- The pair test passes: max statistic 2.058 against 3.023, settle maximum 2.496 against 3.023, common fraction 0.235 against 5.841, smallest log odds 2.01. Three of the four narrow lanes are decided within 0.1 cycle of the half.
- The holds join at 03:59:30, G12-G06 at 04:00:30 (narrow lane 24, fraction 0.059) to make 5. A sixth (G05, pivot G21) joins at 04:18:30.

**The float before it.** 3D error over its stated 3D sd: 1.1 at the start, 2.5 to 2.9 from 03:08, 3.4 to 5.2 from 03:11 to
03:45, 2.2 to 3.2 in the last five minutes, 3.15 at the decision (0.119 m against 0.038 m). After the fix the error
grows to 0.253 m at 04:12:30 with a stated sd of 0.033 m (7.7 times), over 0.20 m from 04:10:30 to 04:18:00.

**What ended the 7 minutes.** No release. No hold leaves from 03:59:30 to 04:38:30. The rt_engine lines between the fix and
04:39:00 are four partner refloats of float satellites (04:02:00 to 04:10:00, run total of hold releases 0), a jump-test
reset of the float G22 at 04:08:30 and one clear identity of G13 at 04:16:30 with no action; none touches a held
satellite. The error falls under 0.20 m after one
satellite sets at 04:17:00 (a pair-fraction refusal at 04:17:30) and the sixth hold joins at 04:18:30. It stays
between 0.12 and 0.18 m to 04:40, with the 5 or 6 holds kept. The first hold leaves at 04:39:00 in r4j and gfu8, by the
jump test on the held G17 (r +0.159 m, T 94.3), one of the pairs decided near the half at 03:59:00 (fraction +0.411);
rpbr, without the jump test, keeps 6 holds then.

**Reading.** A wrong first fix on an over-confident float. Three of four narrow lanes are decided near the half
cycle, with a success rate built on a float three times worse than its stated sd. No rule re-tests the holds while
the error stays at 3 to 8 times the stated sd for 40 minutes; the first to leave is G17, by the jump test at 04:39:00.
