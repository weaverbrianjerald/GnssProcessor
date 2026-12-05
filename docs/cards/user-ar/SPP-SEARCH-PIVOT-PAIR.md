# SPP: the user's integer search includes the pivot's own pair (search reference minus frozen pivot)

**STATUS**

- **id:** SPP
- **topic:** user-ar
- **status:** open
- **summary:** The between-satellite differenced user never searches one integer per constellation and signal: the
  BSSD pivot's ambiguity is exactly 0 with zero variance, `buildDdPairs` drops it, and the search differences the
  remaining single differences against the highest remaining satellite. The double difference search reference minus
  pivot (the reference's own single-difference state) is left float, at 100 % of unheld epochs at all 17 held-out
  receivers (pairs = used satellites above the AR mask minus 2), exactly during the convergence hour. One key, default
  off, makes the frozen pivot the group's search reference when it passes the same filters, so the pairs are the
  single-difference states themselves and one more integer is searched under the same tests. Result 2026-12-04:
  harm by the rule of section 4c (one new wrong-looking hold, field 146_wuh2), so the key stays off, although the
  4-pair receivers' first lasting hold is 35 minutes shorter (median, 19 of 20) and the truth bed loses its one wrong
  first hold. Ruling of the managing session (2026-12-04): not closed as harmful; default off and UNVALIDATED, its
  arming waits on a guard against a wrong first fix on an over-confident float (card UFC's question).
- **dates in the text:** 2026-12-04 (pre-registration; results)
- **knobs / posture:** one new key, default off: `estimation.ambiguity_resolution.search_includes_pivot`. Armed
  2026-12-05 in the GPS-only lineage only, together with the built-in user's code-bias state at 0.05 m (the
  author's "Yes, arm both"; ledger ARMED; card RSCBU2); loader default off.
- **code:** branch `user/search-pivot-pair-2026-12-04` from `int/2026-12-01` at 9580e4b, worktree
  `D:/GnssProcessorSupport/worktrees/spp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_spp0_<doy>_<site>` (key off) and `_rap_spp1_<doy>_<site>`
  (key on), 85 field starts each; `_rap_sppb0_<rx>` and `_rap_sppb1_<rx>`, 61 truth-bed receivers each. Readers in
  `D:/GnssProcessorSupport/gates/search_pivot_pair/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 approving the build, on the reading of
  notes GL5C_19 and GL5C_20 (why WTZZ00DEU is weak; what sets the pivot-level offset).

**Outcome.** The search left out one integer per group: the search reference minus the frozen pivot. With the key on,
the pivot is the search reference and that integer is searched. The key off is byte-identical (bed 61 of 61, field 85
of 85). On the truth bed the one wrong first hold (S28000SIM) goes and nothing new is wrong. In the field the 4-pair
receivers reach a lasting hold 35.25 minutes sooner (median; 19 of 20 starts) and UTQI holds on days 144 to 146,
where it never did. One start, WUH2 day 146, fixes at minute 44 on a float 30 cm off (ratio 5.44 with the extra pair)
and holds wrong for 135 minutes, up to 93 cm. By the pre-registered rule that is harm: the key stays off
(results 2026-12-04). The managing session ruled the key not closed as harmful: it stays default off and
UNVALIDATED, and its arming waits on a guard against a wrong first fix on an over-confident float.

## 1. The omission (read 2026-12-04, at 9580e4b)

- `PivotManager::reReferenceAmbiguities` (`src/core/filter/PivotManager.cpp` lines 507 to 544) sets the new pivot's
  ambiguity column to exactly 0.0 and subtracts its old value from every other column of its kind (line 536);
  `freezePivotAmbiguityCovariance` (lines 1079 to 1095) zeroes the pivot's row and column. The pivot's value is a
  convention, not a float.
- `AmbiguityResolver::buildDdPairs` (`src/core/filter/AmbiguityResolver.cpp` lines 357 to 483) skips the pivot
  (value 0 and variance 0, lines 420 and 421), then takes the highest remaining satellite of each (constellation,
  signal) group as the search reference.
- The fix (`writeBackKept`, lines 2794 to 2840) writes rows (state_i - state_ref) = integer: held pairs pin only
  differences. The search reference's own single difference (reference minus pivot) stays a float until the pivot hands
  over to a satellite already held, when the subtraction makes every held single difference an exact integer (a
  relabelling; no double difference changes value).
- The comment at lines 3727 to 3730 handles "an AR-internal pivot equals the BSSD pivot", which never occurs: the
  frozen pivot is removed before the reference is chosen.
- Measured on the reference row `_rap_agu3_rpbr_<doy>_<site>` (2026 days 143 to 147, 17 receivers): the search
  reference differs from the pivot at 100 % of unheld epochs at every receiver, and the searched pairs equal the used
  satellites above 20 degrees minus 2 at every such epoch. At WTZZ00DEU, ASCG00SHN, SCRZ00BOL and QUIN00USA that is 4
  pairs where 5 exist.
- One start, WTZZ00DEU day 146: pivot G25 from minute 0, hand-over to G29 at minute 145.0. Between the first fix
  (minute 88.5) and the hand-over, every held single difference carries the same fraction, the float of the double
  difference reference minus pivot: +0.050, +0.064, +0.056, +0.110, +0.085, +0.078 L1 cycle at minutes 89.5, 100,
  110, 120, 130 and 140, at a stated sd of 0.074 cycle. It is a live float of an ordinary double difference.

## 2. The change (one key, default off)

**Key:** `estimation.ambiguity_resolution.search_includes_pivot` (bool, default false). Off: byte-identical.

**On:**
- `buildDdPairs` keeps a group's frozen BSSD pivot (a satellite of `StateManager::getFrozenPivotSatellites()` whose
  ambiguity has zero variance) as a candidate when it passes the filters every candidate passes: the AR elevation mask,
  the unresolvable flag (missing bias or antenna coverage) and `ar_active_systems`. Such a pivot is the group's search
  reference. The pairs are then (state_i - pivot) = state_i: each pair's row has one non-zero entry, the pivot column
  stays exactly 0 with zero variance through the fix's pseudo-observation, and the search has one more integer.
- A pivot that fails a filter (below the mask, unresolvable) leaves the reference rule as it is with the key off: the
  highest remaining satellite.
- Every test is unchanged and applies to the new pair as to every other: the wide-lane decision (code and
  ionosphere-free phase, `wl_branch_check`), the ratio test, the success rate, the pair tests (sigma, settle, common
  fraction, small-call odds), the shared-reference floor (`nl_sigma_floor_cyc`). No new constant.

**The wide lane of the new pair.** The reference user takes the wide lane from the float states
(`wl_from_float` true). The pivot's two columns are 0 by construction, so the pair's float wide lane is the satellite's
own single-difference wide lane (L1 state over lambda 1 minus L2 state over lambda 2) with its own variance;
`floatWidelane_` and `decideWlBranchOfPair_` read it from the same state indices with no change. With the MW source
(`wl_from_float` false) the pair takes the pivot satellite's resolved MW integer from the detector's per-satellite map,
as any reference does.

## 3. The events that touch the new pair, at both edges (standing invariant 7)

**a. A change of the search reference** within a group, R_old to R_new. Causes: a BSSD pivot hand-over (the new pivot
becomes the reference), the pivot leaving or entering the mask, or an elevation reorder while the pivot is not
eligible. The held-pair memory (`held_pairs_`, the base of the release check `hold_release_cyc`) is keyed by
(satellite, reference, signals). With the key off a reference change leaves its entries stale (unchanged here). With the
key on, at the change:
- each remembered (i, R_old) is re-keyed to (i, R_new) when (R_new, R_old) is also remembered: its integers are
  n1(i, R_new) = n1(i, R_old) - n1(R_new, R_old) and wl likewise, the difference of two earned integers, and the old
  reference's own pair is (R_old, R_new) = -(R_new, R_old). No integer is asserted that was not earned. The re-keyed
  pairs go through the release check against the float in the same epoch (re-validation): a contradiction releases as
  for any held pair;
- when (R_new, R_old) is not remembered (the new reference was not held), every (., R_old) entry is dropped from the
  memory. The pairs against the new reference carry its float in their variance, so the census does not count them
  held and the search must earn them again under every test;
- counters: reference changes, pairs re-keyed, pairs dropped; one `SPPREF` log line per change.

**b. The BSSD pivot hand-over itself.** The pivot manager's subtraction is a relabelling. If the new pivot was held,
every held single difference becomes an exact integer and every re-keyed pair is earned (a difference of two held
pairs). If not, (a) drops the memory and the pairs are searched again. At the decoupling edge the old pivot becomes an
ordinary state and a non-reference candidate.

**c. The release rule's reference-at-fault branch.** `chooseReleaseSatellites_` refloats a reference that most of its
held pairs contradict. A frozen pivot is never refloated by this rule (a refloat would inflate a frozen column); when the
reference at fault is a frozen pivot, the contradicted pairs' own satellites are released instead. Unreachable with the
key off, where the pivot is never a reference.

**d. A slip on the pivot.** Unchanged: the pivot manager's own response. Read in the runs through its counters.

## 4. The rule (written before any run)

**Engine.** One Release engine from this branch, built with `wt_build.ps1 -Unity`; the Debug suite once before the
commit. Every row below runs on it, key off and key on.

**a. Truth bed.** The 61 receivers of the fixture `runs/simnet60_quiet_col_24h` (SZZ000SIM, S01000SIM to S60000SIM)
as users of the truth wire, arm = card UFC2's `_rap_ufb_<rx>/arm.json` (the bed user of card UFC 3.4) with only the
key and the run paths changed: `sppb0_<rx>` key off, `sppb1_<rx>` key on. Read with UFC2's definition (`ufc2_read.py`):
the first hold is wrong when any held sample of L1C or L2W at the first held epoch is 0.5 cycle or more from
`truth_ambiguities.csv` (wind-up re-based). Bar: wrong first holds key on not above key off. Reported: held samples
off anywhere in the run, the first lasting hold (10 held epochs in a row) per receiver, held integers.

**b. Field.** The 85 E26 starts (17 receivers, 2026 days 143 to 147), arm = `_rap_agu3_rpbr_<doy>_<site>/arm.json`
with only the key and the run paths changed. `spp0` (key off) is compared with `agu3_rpbr` trace for trace; if the
engine alone moves a number (build mode), `spp0` is the control and the difference is stated. `spp1` (key on).
Reported: wrong-looking holds (`wrong_holds.py`: a hold with 3D error above 20 cm for more than 5 minutes), held
integers differing from the control judged by the 3D error at those epochs, the paired first lasting hold, time to
5 cm, settled 3D and the hold cost (`hold_cost.py`) with the paired spread, and the run-end counters of section 3
(changes, re-keyed, dropped). The 4-pair receivers (WTZZ00DEU, ASCG00SHN, SCRZ00BOL, QUIN00USA, 20 starts) are
reported apart from the other 13 (65 starts).

**c. Verdict, in the quantity's own scale.**
- **Gain:** at the 4-pair receivers the median paired change of the first lasting hold (key on minus key off) is
  shorter than zero by more than the control's paired spread (spp0 against agu3_rpbr, or against a repeat of spp0
  where the two are identical), with bar (a) met and no new wrong-looking hold in the field.
- **Harm:** any new wrong first hold on the bed, or a new wrong-looking hold in the field.
- **Neither:** the key stays off and the comment at lines 3727 to 3730 is corrected to state what is searched.

## 5. Before any arming (the managing session, 2026-12-04)

The bars of section 4 are read on this branch's engine against its own key-off control. If the author arms the user's
GF jump test (`estimation.cycle_slip.gf_jump_m`, card GFU), the reference user changes: after this build is merged,
one row with the jump test on, on that round's engine, is asked for before any arming of this key. Nothing is run for
it now.

## 2026-12-04 (04:00): results; verdict harm (one new wrong-looking hold in the field), the key stays off

**Engine.** `gates/exe/x64-Release/gnss_processor_spp1204.exe`, sha256 ad2834ecf0e23d747fe6fd2d64d2e40c707afb81cbe95303984daef6f01f8356
(this branch, `wt_build.ps1 -Unity`, tree `build/x64-Release-unity`). The build log's "RELEASE FAILED" was the wrapper's
`vswhere.exe` message turning the PowerShell exit non-zero after the link had completed; the exe was copied by hand.
The code comment named in section 1 (lines 3727 to 3730 at 9580e4b, 3853 to 3856 on this branch, above
`applyMwWlConstraintsNlWl_`) was corrected after the build (same line count, a comment only). Debug unity build: the named suites (ArSearchPivotTest 11 cases, AmbiguityResolverSetup, ArUnheldSearch,
ArFixQuality and the resolver suites) 37 of 37 passed; the full suite is pending, its line follows when it is in. Readers and
outputs: `D:/GnssProcessorSupport/gates/search_pivot_pair/` (`spp_bed_read.py` with `bed_read.txt`,
`spp_field_read.py` with `field_read.txt`; the managing session's `wrong_holds.py`, `hold_cost.py`, `start_view.py`).
Every run exit 0.

**a. Truth bed** (61 receivers, card UFC2's definitions). `sppb0` (key off) is byte-identical to card UFC2's `ufb_<rx>`
(engine une2) at 61 of 61 receivers.

| | sppb0 (key off) | sppb1 (key on) |
|---|---|---|
| receivers holding | 61 | 61 |
| first hold wrong | 1 (S28000SIM: G03 L1C -0.74, L2W -0.74 cycle) | 0 |
| held samples 0.5 cycle or more off truth, whole run | 502 of 451,510 (S28000SIM) | 0 of 477,110 |
| first lasting hold, median | 74.0 min | 60.5 min |

Paired first lasting hold, key on minus key off: median -3.5 min, range -96.5 to +76.0; shorter 45, longer 13, equal 3.
Bar (a) is met. Run-end counters (sums over the 61): group-epochs with the pivot as the search reference 86,610,
with another reference 0; reference changes 436 (each BSSD hand-over is counted once in the L1C group and once in
the L2W group; the held-pair memory is keyed on L1C, so the L2W group's changes re-key nothing); held pairs re-keyed
1,247, dropped 7; release choices of a frozen pivot redirected 0.

**b. Field** (85 E26 starts). `spp0` (key off) is identical to `agu3_rpbr` trace for trace (closed_loop_trace.csv and
closed_loop_sat_trace.csv by sha256) at 85 of 85 starts, so the control's paired spread is zero on every reading.

| receivers | first lasting hold, key on minus off | shorter / longer / equal | time to 5 cm, median change | settled 3D, median change | held after minute 60, median change |
|---|---|---|---|---|---|
| 4-pair (WTZZ, ASCG, SCRZ, QUIN; 20 starts) | median -35.25 min (-89.0 to +22.0) | 19 / 1 / 0 | -11.25 min (18 starts reach 5 cm in both) | -0.25 cm | +20.4 points |
| other 13 (65 starts) | median -7.5 min (-138.0 to +73.0) | 48 / 9 / 8 | 0.00 min | -0.02 cm | 0.0 points |
| all 17 (85 starts) | median -9.0 min | 67 / 10 / 8 | -0.50 min | -0.03 cm | 0.0 points |

Per start at the 4-pair receivers (first lasting hold key off / key on, minutes): WTZZ 133.5 / 65.5, 134.5 / 45.5,
101.0 / 66.0, 89.0 / 49.0, 80.0 / 44.5 (days 143 to 147); QUIN 76.0 / 67.0, 109.5 / 29.5, 78.5 / 35.5, 92.5 / 50.0,
100.0 / 34.5; ASCG 48.0 / 46.0, 76.0 / 49.5, 161.5 / 112.0, 76.5 / 52.0, 94.0 / 78.0; SCRZ 157.5 / 71.5, 73.0 / 58.0,
146.0 / 168.0, 67.5 / 51.0, 82.0 / 75.5. UTQI, which never reached a lasting hold with the key off on days 144 to 146,
holds from minute 44.5, 43.0 and 41.5 with it on (145 and 146 reach 5 cm at 92.0 and 85.0 min).

Wrong-looking holds (`wrong_holds.py`): key off 2 (144_wuh2 minute 71.5, 7.0 min, 25.3 cm; 145_wuh2 minute 158.5,
7.0 min, 58.1 cm); key on 3: the same two (6.5 min, 23.7 cm; 7.0 min, 57.7 cm) and **146_wuh2 from minute 44.5 for
135.0 min, worst 93.0 cm (new)**. At 03:44:00 of that start the key-on search has 5 narrow-lane integers against 4,
ratio 5.44 against 2.92 (threshold 5) and success rate 0.9994, with every pair test passed (PAIRSIGMA max 1.22 against
3.09, settle 2.21 against 3.09, common t 0.99 against 4.60; the smallest pair log-odds 1.71, G11), while the float's
3D error is 30.3 cm at a stated 3D sigma of 6.3 cm. Five integers are held from 03:44:30, the set of the extra pair
included; key off waits on the ratio until minute 103. Settled 3D 31.36 against 10.46 cm. The one extra integer lifts
the ratio of a float that is about five sigma off over the bar; the pair tests do not see a common offset of that
size here.

Held integers differing between the rows (frame-free within the receiver, pivot left out): 1,113 of 187,238 common
held integer-epochs, at 17 starts. At 16 of them the 3D error at those epochs is lower with the key on or within
1 cm (largest: 146_kokb 16.2 against 4.4 cm, 147_quin 15.1 against 2.0 cm, 144_utqi 11.7 against 3.1 cm); at
146_wuh2 (1,015 of the 1,113) it is 10.6 cm key off against 27.7 cm key on.

Hold cost (key off A, key on B; 20,399 epochs after minute 60): hold in both 15,598 (2.2 against 2.2 cm median); hold
in A only 352 (3.3 against 4.6 cm); hold in B only 2,615 (5.6 against 2.8 cm); hold in neither 1,834 (8.1 against
8.1 cm). Pooled hold share after minute 60 78.2 against 89.3 %. Epochs above 20 cm 253 against 479 and above 50 cm
39 against 53; without 146_wuh2, 241 against 239 and 39 against 39: the whole tail cost is that start.

Run-end counters (field, sums over the 85): pivot as the search reference 59,494 group-epochs, another reference 0;
reference changes 308; re-keyed 773, dropped 5; pivot releases redirected 0.

**c. Verdict, by the rule of section 4c.** Harm: one new wrong-looking hold in the field (146_wuh2, 135 min at up to
93 cm). The key stays off. The gain the rule names is present and large at the 4-pair receivers (first lasting hold
-35.25 min median, 19 of 20 shorter, against a control spread of zero) and the bed is cleaner (0 wrong first holds
against 1), but under the rule a gain does not offset a new wrong-looking hold. The comment of section 1 is corrected either way (it
described a case that never occurred); with the key off it now states that the frozen pivot is left out of the search.

**What the harm points at.** The new hold at 146_wuh2 is the ratio and success-rate test admitting a float that is
five sigma off once one more pair is searched; the pair tests pass. WUH2 day 146 is the start the three-band user
already carries open as a metre-level case. A change that searches the pivot pair under a stricter admission at the
first fix (for example the per-pair odds gate `nl_pair_odds_gate`, which would refuse the G11 pair at log-odds 1.71
against ln 1e3 = 6.9) is a separate question for the managing session; nothing of it is run here.

**Ruling of the managing session (2026-12-04, 04:00).** The verdict by the bar is accepted: the key stays off and the
card stays open. The gain is the largest measured in the user so far, and all of its harm is one start at the most
over-confident site, so the key is not closed as harmful: it stays default off and UNVALIDATED, and its arming waits
on a guard against a wrong first fix on an over-confident float (card UFC's question). The same signature is reported
at 144_wuh2 by the gps-user worker (three of four narrow lanes decided at 0.35 to 0.41 cycle on a float 3.15 times its
stated sd). The managing session's own reading of the 85 starts (pooled, key off to key on): settled 2.40 to 2.29 cm;
time to 10 cm 40.8 to 37.5 min; time to 5 cm 55.0 to 49.0 min (71 to 75 starts reach it); hold share after minute 60,
median 95.0 to 100.0 %, pooled 78.2 to 89.3 %; paired, settled smaller at 58 starts and larger at 17, time to 5 cm
earlier at 36 and later at 8, hold share higher at 42 and lower at 8; epochs after minute 60, 50 % 2.8 to 2.5 cm, 90 %
8.6 to 7.9 cm, 99 % 22.1 to 31.4 cm. A new one-epoch spike of 132 cm at 143_wuh2 05:26:00. Bed spot check: S28000SIM
447 held link-epochs and 32.5 % of epochs under 5 cm from hour 2 with the key off, 3,760 and 90.5 % with it on;
S05, S40 and SZZ gain held link-epochs with the same peaks. The combination rows (with the jump test; with the float
lever the field rows of the rehost-frame work point to) are not yet ordered.

## 2026-12-04 (04:10): the fix at 146_wuh2 minute 44.5, the spike at 143_wuh2 and 143_utqi

Read from the default logs and traces of `_rap_spp0_146_wuh2` (key off) and `_rap_spp1_146_wuh2` (key on); the start
is 03:00:00, one epoch every 30 s, 360 epochs, so minute 44.0 is 03:44:00 (tow 186240) and the run ends at minute
179.5.

**The deciding epoch, 03:44:00.** The BSSD pivot is G19 and, with the key on, the search reference of both groups.
The 13 candidate single differences carry wide-lane decisions for G06, G09, G11, G17, G21 (G12 left undecided by the
wide-lane branch rule). The search with the key on, pair by pair (pair = satellite minus G19):

| pair | wide lane w, sigma | decided WL | L1 float, decided | fraction | stated sigma | log-odds |
|---|---|---|---|---|---|---|
| G06-G19 | -156.098, 0.040 | -156 | -212.001, -212 | -0.001 | 0.175 | 16.3 |
| G09-G19 | -98.963, 0.059 | -99 | -180.065, -180 | -0.065 | 0.196 | 11.3 |
| G11-G19 | -274.907, 0.045 | -275 | -190.818, -191 | +0.182 | 0.431 | 1.71 |
| G17-G19 | -98.887, 0.044 | -99 | -120.064, -120 | -0.064 | 0.170 | 15.1 |
| G21-G19 | -168.959, 0.050 | -169 | -30.656, -31 | +0.344 | 0.281 | 1.98 |

Ratio 5.44 against the threshold 5.0, bootstrap success rate 0.99938 against 0.999; pair sigma test largest
statistic 1.222 against 3.090; settle condition largest 2.208 against 3.090; common-fraction t 0.986 against 4.604;
smallest pair log-odds 1.71 (G11). Every test passes; five integers are held from 03:44:30 (six satellites with the
pivot; G12 joins at 03:45:30). The search with the key off at the same epoch uses G06 as its reference (G09, G11, G17, G21 minus G06) and
fails the ratio, 2.92. The pair the key adds is G06-G19, the key-off reference minus the pivot; it is the most
confident pair of the set (fraction 0.001, log-odds 16.3).

**The float before the decision.** Key off and key on are the same run until 03:44:00. The float's 3D error over its
stated 3D sd: 3.0 at minute 20 (44.5 cm against 14.7 cm), 3.5 at 22.5, 3.7 at 25, 4.0 at 30, 4.5 at 32.5, 4.8 at
37.5, 4.6 at 40, 4.4 at 42.5 (28.7 against 6.5 cm), 4.5 at minute 43.5 (28.1 against 6.3 cm). At the decision the
resolver logs a stated 3D sd of 6.21 cm. The error is mostly east (26 to 41 cm east, 10 to 25 cm north, the up
component within 3 cm) and present from the start: a standing offset that the stated sd shrinks under, not a late
event.

**Which integers are wrong.** The key-off run fixes first at 04:42:30 (5 pairs against G11, ratio 22.2, success rate
1.0; its 3D error falls to about 4 cm). Its integers are compared with the key-on held set at the same epoch, frame
free (both re-referenced to one satellite). The wide-lane integers agree for every common satellite; the L1 integers
do not. Against G19, key on minus key off: G06 -1, G09 +1, G11 -3 cycles (G05 -3 and G12 -4, both joined later; G17
and G21 are not in the key-off set). The key-on held integers of G06, G09, G11 and G19 are the same at 03:44:00 and
04:42:30 (no reset on those arcs), so the comparison reads the decision itself. Against the key-off reference of
03:44 (G06): the pairs searched before, G09-G06 and G11-G06, are off by +2 and -2 cycles; the new pair G06-G19 by -1
cycle. The wrong integers are therefore not confined to the newly searched pair: the float is off as a whole (the
east offset), each pair near a wrong integer with a small fraction. The new pair adds one more such pair at high
apparent confidence (1.00 cycle from the key-off integer at a stated sigma of 0.175 cycle, 5.7 sigma; G09-G19 4.8
sigma; G11-G19 6.5 sigma), which lifts the ratio over the bar.

**Why nothing released it for 135 minutes.** The release rule (`hold_release_cyc` 0.25) compares each remembered
held pair with the filter's ambiguity state, and the hold pseudo-observation (variance 1e-7 m²) pins that state to
the held value: the misfit goes into the position, not into the ambiguities, and the rule never fires (no HOLDREL
line in the run). Each later search re-fixes the held set with ratios of 1e5 to 1e7 (one refusal by the settle or
common-fraction condition in 135 minutes), since the held states carry the hold's variance. The held set changes only by satellites leaving: G17 at 04:32:30
(present, a partner restart), G09 at 05:10:00, G19 at 05:39:30 and G12 at 05:46:30 (absent from the pairs); 4 integers are
still held at the last epoch. No other rule in this run tested a held integer against the data: the log has no release or re-validation line
for these satellites. The
wrong-looking hold of 135 minutes is therefore minute 44.5 to the end of the run (22 cm at minute 179.5), standing
at 30 to 40 cm, with two epochs at 93.0 and 91.9 cm at minutes 151.0 and 151.5 (an event both rows see: the key-off
run moves 10 to 38 cm there, with four held).

**The spike at 143_wuh2 05:26:00 (one line).** Present in both rows, 131.2 cm key off and 132.5 cm key on, so not
new with the key: at 05:26:00 G06, G11 and G25 restart (ambiguity variance 1e6 in the satellite trace; the default
log names no rule) while the held G09 L1C shows a phase innovation of -0.49 m (L2W -0.035 m) that no test catches in
that epoch; the MW detector flags G09 one epoch later (05:26:30, |dev| 8.43 m against 4.37 m, estimate -10 cycles).
The key-off run drops its holds at that epoch (5 left), the key-on run keeps 3; the error of the epoch is the same.

**143_utqi (one line).** Key off: the search against G09 (4 pairs) fixes at 04:46:00, minute 106.5 (ratio 6.58,
success rate 0.99988, largest fraction 0.213), and holds to the end of the run (61.3 % after minute 60). Key on: the
pivot G04 (from 03:47:00) is the reference of 6 pairs, and the set never passes: ratio failures at 237 epochs, the
pair sigma test refusing G06-G04 (48 epochs) and G11-G04 (28 epochs), the settle or common-fraction condition 21,
the success rate 13. At 04:46:00 the key-on fractions are G06-G04 +0.463, G03-G04 -0.285, G26-G04 -0.297 (the
settle or common-fraction condition refuses it at ratio 7.07). Searching against the pivot puts its float error into
every pair and the larger set meets the pair tests later than the key-off 4-pair set: settled 3.45 against 4.41 cm.

**Debug suite (2026-12-04, run 04:06, unity tree of 4149fda's sources).** `gnss_tests.exe` 5,526 cases in 775
suites: 5,432 passed, 94 skipped, 0 failed (three shards, 1,027 s wall; `unit_shards.py`, results in
`D:/GnssProcessorSupport/gates/search_pivot_pair/suite/summary.txt`).

## 2026-12-04 (05:10): the combination rows on merge round 5, pre-registered before any of them is read

**Order** (the managing session, 2026-12-04): the key with the GF jump test on, as section 5 asks before any arming.
No arming follows from these rows by themselves.

**Engine.** `gnss_processor_m1204r5.exe` of merge round 5 (`int/2026-12-01` at ac99799, sha256[:16]
bc21b8f6ac863c28), run as the renamed copy `gates/exe/hrt_m1204r5/gnss_processor_m1204r5_hrt.exe` with its DLLs;
the managing session found it identical to m1204r4 in products and every trace on three runs.

**Rows.** The 85 E26 starts, each `_rap_agu3_rpbx_<doy>_<site>/arm.json` with only the named keys and the run paths
changed, one slot each, priority 05: `agu3_r5j` with `estimation.cycle_slip.gf_jump_m` 8 (the same-engine control,
expected equal to `agu3_r4j`); `agu3_r5js` with `gf_jump_m` 8 and `estimation.ambiguity_resolution.search_includes_pivot`
true. Arms and tickets: `D:/GnssProcessorSupport/gates/search_pivot_pair/r5/`.

**Readings** (definitions of section 4b and of the 04:00 results unless named):

1. **Identity.** `agu3_r5j` against `agu3_r4j`: `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` by sha256 at
   every start; where they differ, the epochs differing and the largest 3D error difference. Where they are identical,
   the control's paired spread is zero, as in the 04:00 results.
2. **The key under the jump test, `agu3_r5js` against `agu3_r5j`, per start and per epoch.** Wrong-looking holds
   (`wrong_holds.py`: 3D error above 20 cm for more than 5 minutes) by start; the paired first lasting hold; t5; settled
   3D; the held share after minute 60; the hold cost (`hold_cost.py`) with the paired spread; held integers differing
   between the rows with the 3D error of both at those epochs; the run-end counters of section 3 for `agu3_r5js`. The
   4-pair receivers (20 starts) apart from the other 13 (65 starts).
3. **The wrong-looking holds by start.** 146_wuh2 (minute 44.5), 144_wuh2 (minute 71.5), 145_wuh2
   (minute 158.5): in each of `agu3_r5j` and `agu3_r5js`, present or not, with its span and largest 3D error; every
   wrong-looking hold of either row at another start is listed as new.
4. **The four corners: the held share after minute 60** (epochs with a held pair over epochs from minute 60, median over
   the 85 starts, and the starts lower than the other corner) in `spp0` (key off, jump test off), `spp1` (key on, jump
   test off), `agu3_r5j` (key off, jump test on), `agu3_r5js` (both on). Stated: the key's change without the jump
   test (`spp1` against `spp0`) and with it (`agu3_r5js` against `agu3_r5j`). `spp0` and `spp1` ran on
   `gnss_processor_spp1204.exe`; the corners across engines are read as share differences, not as trace identities.
5. **Whole-set epochs** (card HRT section 5: three or more satellites leaving the held set while present in one epoch)
   in `agu3_r5j` and `agu3_r5js`: counts and starts, how many are a reset of the search reference or a change of it to
   a satellite not held, how many carry a GF jump reset at that epoch, and the epochs of hold share they open
   (`hrt_leaves.py`).

**Verdict.** None is drawn from these rows by themselves (the managing session's order); the readings go to the
arming question of the jump test and of this key.

**Correction (2026-12-04, 05:13).** The renamed copy runs from `gates/exe/x64-Release-hrt_m1204r5/` (same file, sha256[:16]
bc21b8f6ac863c28): `rapid_arm.py run` refuses an engine path without `x64-Release` in it, so the first queue from
`gates/exe/hrt_m1204r5/` ran nothing.

## 2026-12-04 (05:26): the combination rows read (jump test on, key off and on)

**Runs.** 170 of 170 exit 0 (each about 20 s). Readers and outputs: `gates/search_pivot_pair/r5/` (`spp_r5_read.py`
with `r5_read.txt`, `r5_extra.py` with `r5_extra.txt`, `r5_wrong.csv`, `r5_corners.csv`, `r5_whole.csv`; the managing
session's `hold_cost.py`).

**1. Identity.** `agu3_r5j` equals `agu3_r4j` in both traces by sha256 at 85 of 85 starts: the control's spread is
zero on every reading.

**2. The key under the jump test, `agu3_r5js` against `agu3_r5j`.**

| reading | 4-pair receivers (20) | other 13 (65) | all 85 |
|---|---|---|---|
| first lasting hold, paired median (min) | -35.0 (19 shorter, 1 longer) | -9.5 (50 shorter, 7 longer, 8 equal) | -10.5 (69, 8, 8) |
| t5, paired median (min) | -11.25 | -1.5 | -3.75 |
| settled 3D, paired median (cm) | -0.25 | -0.03 | -0.06 (range -3.35 to +18.82) |
| held share after minute 60, paired median (points) | +23.1 | +0.8 | +2.9 |

Censored in either row: 6 starts. Held integers differing between the rows: 1,088 of 184,751 common held
integer-epochs, 999 of them at 146_wuh2 (the wrong fix of reading 3); the other 89 at 16 starts, where the key-off row's
3D error at those epochs is the larger at 12 of them (equal at 1). Run-end counters (`agu3_r5js`, sums): group-epochs with the pivot as
the search reference 59,494, with another 0; reference changes 364; held pairs re-keyed 727, dropped 10; pivot releases
redirected 0. Per epoch after minute 60 (20,399 epochs): held in both 74.8 %, in the key-off row only 1.4 %, in the
key-on row only 14.1 % (3D error there 4.5 cm median key off against 2.4 cm key on), in neither 9.6 %; 3D error over all
epochs at the 50th percentile 2.7 against 2.5 cm, at the 90th 8.2 against 7.7 cm, at the 99th 17.4 against 26.7 cm;
epochs above 20 cm 157 against 355, above 50 cm 0 against 3 (the 146_wuh2 hold).

**3. The wrong-looking holds by start** (3D error above 20 cm while held for more than 5 minutes):

| start | spp0 | spp1 | agu3_r5j | agu3_r5js |
|---|---|---|---|---|
| 146_wuh2 minute 44.5 | none | 135.5 min, 93.0 cm | none | 113.0 min, 58.8 cm |
| 144_wuh2 minute 71.5 | 7.5 min, 25.3 cm | 7.0 min, 23.7 cm | 7.5 min, 25.3 cm | 7.0 min, 23.7 cm |
| 145_wuh2 minute 158.5 | 7.5 min, 58.1 cm | 7.5 min, 57.7 cm | none | none |

Also in `spp0` and `spp1` (jump test off) 144_wuh2 minute 143.5 (5.5 min, 31.5 cm), absent with the jump test on. New in
either combination row at another start: none. The jump test removes 145_wuh2 and the second 144_wuh2 episode with the
key off and on; the key brings back the 146_wuh2 fix under the jump test (113 minutes, against 135.5 without it).

**4. The four corners: held share after minute 60, median over the 85 starts.**

| | jump test off | jump test on |
|---|---|---|
| key off | `spp0` 95.0 % (mean 78.2) | `agu3_r5j` 86.7 % (mean 76.3) |
| key on | `spp1` 100.0 % (mean 89.3) | `agu3_r5js` 100.0 % (mean 89.0) |

Paired per start: the key without the jump test +0.0 points median (higher at 42 starts, lower at 8); with it +2.9
(higher at 52, lower at 6); the jump test without the key +0.0 (higher at 11, lower at 22); with the key +0.0 (higher at
8, lower at 6). With the key on, the jump test costs no hold share.

**5. Whole-set epochs** (card HRT section 5's definition): `agu3_r5j` 34 at 23 starts (as `agu3_r4j`; 19 with a GF jump
reset at that epoch), followed by 866 epochs without a held pair; `agu3_r5js` 4 at 4 starts (the search reference reset
at all 4; 3 with a GF jump reset), followed by 25. Leaves while observed (run-end census) 276 against 146.

**Reading.** Under the jump test the key gives back the hold share the jump test costs (median 86.7 to 100.0 %), and it
does so through the whole-set epochs (34 to 4): the reference of the held set is the pivot, which the jump test's resets
reach at 4 epochs only. Its price is the one it had without the jump test: the 146_wuh2 fix at minute 44.5 (the over-confident
float, section of 04:10), held 113 minutes with up to 58.8 cm error. No arming follows from these rows (the managing
session's order); the guard against a wrong first fix on an over-confident float (card HRT) is the condition the
earlier ruling set.

## 2026-12-05: armed with the built-in user's code-bias state (GPS-only lineage)

The author's "Yes, arm both": the key armed (true) in the GPS-only reference files together with
`network.closed_loop.rx_sat_code_bias` true and `filter.initial_std.rx_sat_code_bias` 0.05 (merge round 11). With the
state the 146_wuh2 wrong first fix of the rows above is gone; the evidence and the proof are in card RSCBU2 (section
"2026-12-05: armed in the GPS-only lineage").
