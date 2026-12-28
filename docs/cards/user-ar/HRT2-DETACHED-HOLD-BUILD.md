# HRT2: the detached hold built (card HRT design (b)) and its release and entry test

**STATUS**

- **id:** HRT2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card HRT (`docs/cards/user-ar/HRT-USER-HOLD-RELEASE-TEST.md`, section 6, read at
  3ffe218; HRT is at 54 KB). The build of design (b): one float recursion that no fix touches, the held integers in
  memory per satellite against one anchor per (constellation, signal) group, the fixed solution formed every epoch by
  conditioning as the output (key `estimation.ambiguity_resolution.detached_hold`), and the release and entry test
  on the float at alpha 1e-5 with a measure mode (key `estimation.ambiguity_resolution.hold_test`). Both default off.
  Pre-registered 2026-12-04 before any run of the build was read.
- **dates in the text:** 2026-12-04 (order, build, pre-registration, results of runs (a) to (d), the census follow-up, pre-registration of the one held set without a memory and its results, section 6; the unrecorded rule's arm on B and the jump test's cost, section 6.2); 2026-12-22 (an open row on the test's trace, section 7)
- **knobs / posture:** two new keys, default off, ledger UNVALIDATED: `estimation.ambiguity_resolution.detached_hold`,
  `estimation.ambiguity_resolution.hold_test` (off, measure, act; needs the first). Nothing armed in any generated
  file.
- **code:** branch `user/detached-hold-2026-12-04` from `int/2026-12-01` at ac99799, rebased 2026-12-04 07:25 onto 1d4c5c2 (docs-only merge round 6; code unchanged), worktree
  `D:/GnssProcessorSupport/worktrees/dhold`; unity build, engine `gnss_processor_dhold1204.exe` in
  `D:/GnssProcessorSupport/gates/exe/x64-Release-dhold/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_dh*` (section 3). Readers in
  `D:/GnssProcessorSupport/gates/detached_hold/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 (about 05:50) giving the build of design
  (b) as card HRT section 6 defines it, on its re-computation of the combination rows of card SPP.

**Outcome.** Built and run (2026-12-04, sections 4 and 5). Keys off are byte-identical to m1204r5 and the measure mode acts on nothing. The detached hold (key D) leaves every grade of the 85 field starts at its control's median; with the search pair off its memory loses no set (section 5: the whole-set leaves were the resolver's census counting against the search's reference; fixed, measurement only), and the held share after minute 60 rises 5.5 points in the mean, about two fifths of the search pair's apparent gain. The test on the float finds right holds above the level in 42 % of field test rows (alpha 1e-5): the field float covariance is over-confident by a factor near 10. In act the wrong hold of 146_wuh2 ends in 7.5 minutes but the held share falls to 53 %: act is closed until the covariance is honest (card UFC3).

<!-- The text below is the record; results go under dated headings at its end. -->

## 1. The order (2026-12-04)

The managing session, after re-computing card SPP's rows (`agu3_r5js` against `agu3_r5j`: settled 2.48 to 2.32 cm;
to 5 cm 57.2 to 50.5 min; hold share after minute 60 86.7 to 100.0 % median; epochs above 20 cm 157 to 355, above 50
cm 0 to 3; one wrong-looking hold added, 146_wuh2 from minute 44.5 for 112.5 min, worst 58.8 cm), gave the build:

1. Key D, the detached hold (boolean): one float recursion that no hold touches; the held integers in memory per
   satellite against one anchor per group (card HRT 6c, second form); the fixed solution formed every epoch by
   conditioning, as the output; every reader of card HRT table 6b moved as the table says; the memory in the snapshot
   and its fingerprint. Off: byte-identical.
2. Key R (off, measure, act; needs D): T of the held set against the float with the full covariance, chi-square with
   the held set's degrees of freedom, alpha 1e-5, no factor on the covariance until one is agreed (card UFC3). Measure
   traces T, the position form and each pair's own standardized difference and acts on nothing. Act: at the first
   epoch above the level the group's held set leaves the memory (reset, not repair; no persistence count); the entry
   test of ruling 3 on every candidate; counters and lines at both edges with `after_same` and `after_other`; the
   closure identity at run end. If measure shows right holds above the level more often than alpha allows, the remedy
   is the covariance, not a persistence count: the count is reported for one epoch and for ten, and act uses one.
3. Unit tests of their own.
4. Ledger rows for both keys (UNVALIDATED, default off) and a dated note on the row of
   `estimation.ambiguity_resolution.hold_release_cyc`.
5. The results in this continuation card, pre-registered before the first run is read.

## 2. What is built

**The memory** (`include/filter/HeldMemory.hpp`, plain value types and free functions). One record per (constellation,
signal) group: an anchor satellite and, for every other held satellite, `n_s = N_s - N_anchor` in cycles with the
ambiguity generation of its key when the integer was taken. A double difference of two members is a subtraction.
GLONASS is not held (one wavelength per group).

- *Forget* (`heldMemoryForget`), at the start of every epoch's AR step and again after a refloat by the resolver: a
  member whose key left the state (absent) or whose generation moved (restart: birth, reset, re-seed request,
  translation, TurboEdit repair) leaves. A lost anchor is replaced first by the surviving member of the lowest id,
  every other `n_s` re-expressed (`n_s - n_new`); an anchor left alone is dropped (emptied). A reset, never a repair.
- *Conditioning* (`conditionOnHeld`): one row `a_s - a_anchor = lambda n_s` per member, Joseph form with R =
  `hold_variance`, the search's own install applied once.
- *Harvest* (`heldMemoryHarvest`): after a search that installs anything (success, or the extra-wide-lane path's
  `state_written`), the satellites whose double differences are at hold scale in the fixed state form connected
  components per group; a group with an anchor takes the anchor's component, each member at
  `round((x_s - x_anchor) / lambda)`; a new group takes its largest component, anchored at the member of least
  variance (the frozen BSSD pivot when it is one). This reads the result, not a path, so every path that fixes fills
  the memory (card HRT 6b, second row).
- *The set statistic* (`heldMemoryTest`): per constellation, `d_k = (x_s - x_anchor) / lambda - n_s`,
  `Q = H P H' / (lambda lambda)` with the float's full covariance, `T = d' Q^-1 d`, level `chi2(rows)` at 1 - 1e-5;
  each row's own `d_k / sqrt(Q_kk)` (the worst is traced).
- *The position form* (`heldPositionForm`): `q = D' (P_f - P_c)^-1 D` over the position block, `D` the conditioned
  position minus the float's.

**The engine** (`RealTimeEngineEstimate.cpp`, `resolveAmbiguities` and the `held*` seams). With key D, per epoch:
forget; with key R and an applied update, the test of every constellation's held set (traced; under act a set above
the level leaves the memory, `HELDREL release` line); the search on a copy of the state manager whose state is the
float conditioned on the memory; the fix taken into a copy of the memory; under R the entry test of each
constellation the fix touched (traced; under act a set above the level is refused and the memory keeps its earlier
set, `HELDREL entry refused`); the memory committed (`HELDMEM join`); the returns of released sets classified
(`after_same` when every pair of returned satellites carries its earlier integer difference, else `after_other`,
with the minutes without a member; `HELDREL return`); the resolver's own release list refloats the float as before and
its members leave by the forget; then the output, the float conditioned on the memory, formed every epoch whether or
not a search ran. The float (`state_manager_`, `ppp_state_`) is never written by a fix.

**Card HRT table 6b, as built:**

| reader | as built under key D |
|---|---|
| the next epoch's search | runs on the conditioned copy: the resolver's tests, its `nl_pair_*` gates, its partner refloat and its `hold_release_cyc` rule see the state the held run carries, to the floor of 6a (one install at R instead of one per successful epoch) |
| the held memory | the new memory, filled from the fixed state on every path |
| census, `searchUnheld_`, `heldSatellites()` | from the memory (`AmbiguityResolver::setHeldMemory`): a double difference is held when both satellites are members of its group |
| readers of `heldSatellites()` (float phase scale, ionosphere-file rule, unrecorded prune, jump test response) | through the same accessor, unchanged code |
| the code-bias gap response | reads the float conditioned on the continuous members (`heldView_`) |
| the ionosphere-file rule | reads the float, held flag from the memory |
| the extra-wide-lane-first path | its installs reach the memory through the harvest when its lanes come with their signals' integers; a lane held alone (a combination without per-signal integers) is not kept (departure, stated) |
| screens, identification, post-fit QC, ambiguity-level check | read the float (no code change) |
| seeds, clock bar, BSSD re-gauge | read the float (no code change) |
| slip detectors | unchanged |
| output | `getPosition`, `getPositionCovariance` and the per-satellite trace read the conditioned solution; `ppp_state_` stays on the float (the ingest and the next epoch's sync read it); the trace logger's state files and the epoch log line stay on the float |
| snapshot | the memory as `H` lines (no generations; the restore stamps the restored keys' generations before the seam response, so a seam refloat drops them at the next forget) and `detached_hold:1` in the fingerprint, both only with the key on |
| the hold release | key R on the float |

**The trace.** `closed_loop_held_test.csv` in the replay's log folder when key D is on: `week, tow, event,
constellation, members, rows, T, level, pos_q, worst_w, worst_sat, worst_signal`, one `test` row per constellation's
held set before the search (and a `release` row under act), one `entry` or `entry_refused` row per entry test. Written
by the consumer replay only (the in-process closed loop writes no such file).

**Run end.** One line, `Detached hold: ...`: epochs and epochs with a member; searches and fixes taken; members
joined, integers moved, islands not taken; left by restart, absent, emptied, release; anchors re-keyed; held at the
end; the closure `joined = left + held` with "(holds)" or "(FAILS)"; the test's sets tested, sets above, crossings for
one epoch and for ten, releases with `after_same`, `after_other`, not returned and the minutes without a member; entry
tests and entries above.

**Unit tests** (suite `HeldMemoryTest`, `tests/test_held_memory.cpp`): conditioning once equals the hold installed at
epoch 20 and carried (two random-walk states, three constant ambiguities, 60 epochs: state and covariance within 1e-9);
no rows leave the state unchanged; a change of the search reference changes no integer of the memory; a reset of the
anchor re-keys and keeps every other member's differences; a member that restarts or leaves the state leaves alone;
the set statistic's mean and rate on 200,000 simulated nulls of a correlated covariance (6 rows: mean within 0.05 of
6, rate at alpha 1e-2 within 250 of 2,000, at most 10 above at 1e-5); a wrong integer above the level and the right one
not (entry refusal), the worst row named with its sign; the position form zero without a hold; the closure identity
over a sequence of joins, restarts, an absent key, a release and an emptied group; the snapshot record round trip and
no `H` line for an empty memory.

## 3. Pre-registration of the runs (written 2026-12-04, 06:12, before any run of the build is read)

Engine `gnss_processor_dhold1204.exe` (sha256 recorded with the results), control engine `gnss_processor_m1204r5.exe`
(sha256[:16] bc21b8f6ac863c28; its renamed copy `gnss_processor_m1204r5_hrt.exe`). Arms made with
`scripts/rapid_arm.py make` from the build's worktree, each an existing arm with only the named keys changed. One slot
each through the run gate.

**(a) Off identical** (priority 05). `dh0_146_wuh2`: the arm of `agu3_r5js_146_wuh2`, the build's engine, keys off,
against `agu3_r5js_146_wuh2` (m1204r5). `dh0m_b_s28` and `dh0_b_s28`: the arm of `sppb1_s28` on m1204r5 and on the
build's engine. Bar: `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` byte-identical in both pairs. The
comparison of `dh0m_b_s28` with `sppb1_s28` (engine spp1204) is reported, not a bar: it says whether `sppb1` is a
same-engine control for the bed.

**Measure neutral** (priority 05, before (b) is read). `dhd_146_wuh2`: key D alone; `dhm_146_wuh2`: key D with R in
measure, both on the arm of `agu3_r5js_146_wuh2`. Bar: `closed_loop_trace.csv` and `closed_loop_sat_trace.csv`
identical (measure acts on nothing).

**(b) D with R in measure** (field rows priority 05, bed 06).

- `dhm_<doy>_<site>`: the candidate posture (`agu3_r5js`: jump test 8, search pair on) with D and R measure, 85 starts,
  against `agu3_r5js`.
- `dhmn_<doy>_<site>`: `agu3_r5j` (search pair off) with D and R measure, 85 starts, against `agu3_r5j`. The question:
  whether the memory free of the reference gives the hold share back by itself.
- `dhmb_<rx>`: `sppb1` with D and R measure, 61 truth-bed receivers, against `sppb1`.

Read on card HRT 6b's terms. (1) Equal to the control up to the first differing decision: per run, the first epoch at
which any column of `closed_loop_trace.csv` other than the position and sigma columns differs (`n_sats`, `ar_success`,
`num_fixed`, `ratio`, `search_ratio`, `n_pairs`, `n_held`, `held_joined`, `held_left`, `ar_gate`), and before it the
largest position difference (expected under 1 mm: the floor of 6a). (2) Every first differing decision listed by
kind, from the columns that differ at that epoch and the log lines of both runs there: *census* (`n_held` or the
joins and leaves differ with the search unchanged: the memory against the variance), *search* (`ar_success`,
`num_fixed`, `ratio` or `search_ratio` differ: the search's tests on the conditioned copy, or a reset that removed a
member), *reset* (a `HELDMEM leave` line at or before the epoch whose cause the control does not share: a slip or
refloat that today leaves the hold's information in the other states, card HRT 6b reason (3)), *screen* (the
per-satellite trace's use or exclusion differs first: a float-innovation gate). (3) The rows' grades as card SPP read
them (the scripts of `gates/search_pivot_pair/r5`: first lasting hold, time to 10 and 5 cm, settled, hold share after
minute 60 median and pooled, epochs at 50, 90, 99 % of the 3D error, epochs above 20 and 50 cm, wrong-looking holds by
the rule of `wrong_holds.py`, whole-set epochs), each against its control.

**(c) From (b)'s measure columns.** (1) The share of right-hold test rows above the level: on the bed, a test row is
right-held when every member carries its truth integer (card UFC2's rule, truth_ambiguities.csv, re-based per arc);
in the field, when the start's 3D error is under 10 cm at every epoch of the held span (card HRT section 8's rule).
Compared with alpha (1e-5); the count for one epoch and for ten. (2) The crossing times at every wrong fix on disk:
146_wuh2, 144_wuh2, 147_wuh2, S28000SIM and any other wrong-looking hold of the (b) rows, minutes from the span's start
to the first test row above the level, and to the tenth consecutive. (3) The per-pair form beside the set form: the
first row whose worst |w| exceeds the two-sided normal quantile at alpha 1e-5 (4.42), against the set's crossing.

**(d) D with R in act** (priority 06). `dha_<doy>_<site>`: the candidate posture with D and R act, 85 starts;
`dhab_<rx>`: `sppb1` with D and R act, 61 receivers. Expected and read: the wrong hold of 146_wuh2 ends within about 15
minutes; no new wrong-looking hold; every release listed with `after_same` or `after_other` and the minutes without a
member it cost; epochs above 20 cm and above 50 cm (355 and 3 in `agu3_r5js`); the hold share after minute 60; on the
bed, wrong and right held link-epochs against truth (card UFC2's rule) against `sppb1`. The closure line holds at every
run end.

The run order: (a) and the neutrality pair first; (b) field rows; the bed's (b); (d). A failed bar in (a) or the
neutrality pair stops the rest until the cause is found and written here.

## 4. Results (2026-12-04, 07:13)

**Build.** Branch `user/detached-hold-2026-12-04`: cbfbe23 (keys D and R), 3c2a00f (this card's pre-registration and
the ledger rows), 708a8a7 (the fix below). Engine `gnss_processor_dhold1204.exe`, sha256[:16] c906b4a56fb7d595,
built from 708a8a7's sources (unity, Release). A first engine of cbfbe23 (sha256[:16] 64062f665a84da77) ran on no
data: its own unit test `ThePositionFormIsZeroWithoutAHoldAndPositiveAgainstAWrongOne` failed first. The position
form returned 0 whenever the held set moves the position in fewer than three directions (P_f - P_c singular, the
LDLT refused); 708a8a7 takes the form over the range of P_f - P_c (pseudo-inverse, eigenvalues above 1e-9 of the
largest). It feeds only the `pos_q` trace column. The same commit replaces a fixed tolerance in the conditioning test
with the closed form of the double differences' residual, r (r I + Q_dd)^-1 d (hold_variance 1e-7 leaves the
conditioned double differences a few millimetres from the integers when the float's double-difference variance is
near 1e-5 m^2; the test's main claim, conditioning once equal to an install carried, held to 1e-9 in both builds).

**Suite.** Debug unity `gnss_tests.exe` of 708a8a7, three shards (`scripts/unit_shards.py`): 5,575 cases in 783
suites, 5,481 passed, 94 skipped, 0 failed; 1,164 s wall. HeldMemoryTest 10 of 10.
(`D:/GnssProcessorSupport/gates/detached_hold/suite/summary.txt`)

**(a) Off identical: passes.** `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` byte for byte:
`dh0_146_wuh2` (build, keys off) against `agu3_r5js_146_wuh2` (m1204r5), sha256[:16] b952ff9c74f5479c and
c71cc1ea540f24b5 in both; `dh0m_b_s28` (m1204r5) against `dh0_b_s28` (build), 75a27665886e3e27 and 87dd1ca964240019 in
both. Reported: `dh0m_b_s28` is identical to `sppb1_s28` (engine spp1204), so `sppb1` is a same-engine control for the
bed. (`read_a.txt`)

**Measure neutral: passes.** `dhd_146_wuh2` (D alone) and `dhm_146_wuh2` (D, R measure): both traces identical
(5ebb24edee6f62a5, a8e7fff0d634fd0a). D itself moves 146_wuh2 from trace line 92 (minute 45.5), as expected.

**(b) D with R in measure.** All 231 runs exit 0; the closure line holds at all 231 run ends.

The first differing decision. The pre-registered strict reading (any of the ten columns, ratio and search_ratio
exact) finds a difference at 81 of 85 field starts and 61 of 61 bed receivers, at the first fix: ratio and
search_ratio differ in the fifth digit (573.51 against 573.49 at 143_arht), the floor of conditioning once instead
of carrying the install; before that epoch the largest 3D difference is 0.1 mm (dhm), 0.5 mm (dhmn), 0.1 mm (bed). A
fifth-digit ratio is no decision, so the reading below (added here, not pre-registered) takes the first epoch at
which a discrete column differs (ar_success, num_fixed, n_sats, n_pairs, n_held, held_joined, held_left, ar_gate).

| row | starts | none | search | reset | screen | census | other | largest 3D diff before it | over 1 mm |
|---|---|---|---|---|---|---|---|---|---|
| dhm (agu3_r5js + D + R measure) | 85 | 5 | 66 | 12 | 0 | 0 | 2 | 16.9 mm | 36 |
| dhmn (agu3_r5j + D + R measure) | 85 | 7 | 68 | 8 | 0 | 0 | 2 | 29.9 mm | 20 |
| dhmb (sppb1 + D + R measure) | 61 | 0 | 61 | 0 | 0 | 0 | 0 | 17.8 mm | 23 |

Every first decision of kind search is the search's verdict on the next epoch's fix (ar_success 1 against 0 with
ar_gate fixed against pair_frac, either way round), taken on a float that by then differs from the control's by
millimetres. The expectation of section 3 (under 1 mm before the first decision) fails at 36 field starts and 23 bed
receivers. The floor of card HRT section 6a is exact only for a linear recursion: the held run linearizes its
position on the held state, the detached run on the float, and the per-epoch searches continue in both, so the floats
part by millimetres within minutes of the first fix. The per-start list: `read_b.txt`, `b_first_diff.csv`.

Grades, run minus control (per start, 85 starts; pooled values are medians over the starts):

| grade | dhm minus agu3_r5js | dhmn minus agu3_r5j |
|---|---|---|
| first lasting hold (min) | median 0.0, range 0.0 to 0.0 | median 0.0, range -14.0 to +3.5 |
| t5 (min) | median 0.0, range -15.5 to +10.5 | median 0.0, range -3.5 to +0.5 |
| settled (cm) | median 0.00, pooled 2.32 to 2.27 | median +0.01, pooled 2.48 to 2.58 |
| held share after minute 60 (%) | median 0.0, mean 88.97 to 89.69 | median 0.0, mean 76.26 to 76.12 |
| 3D at 50 % (cm) | median +0.01 | median +0.01 |
| 3D at 90 % / 99 % (cm) | median 0.00 / 0.00 | median 0.00 / 0.00 |
| epochs above 20 / 50 cm from minute 60 | 355 / 3 to 348 / 10 | 157 / 0 to 155 / 0 |
| wrong-looking holds | 2 to 3 | 1 to 1 |

The wrong-looking holds of dhm: 144_wuh2 from minute 71.5 for 7.0 min (as the control); 146_wuh2 from minute 44.5 for
86.5 min (max 33.5 cm; the control 113.0 min, max 58.8 cm) and again from minute 131.5 for 26.0 min (max 71.5 cm; the
ten epochs of dhm above 50 cm from minute 60 are all at 146_wuh2, minutes 154.0 to 160.5; the control's three at
minutes 154.5 to 155.5). dhmn: 144_wuh2 as its control.

The question of the order for dhmn ("does the memory free of the reference give the hold share back by itself"):
no. The held share after minute 60 of dhmn equals agu3_r5j's (median 86.67 % in both, mean 76.12 % against 76.26 %);
the search pair's gain (agu3_r5js, median 100 %) does not come from the memory alone.

Bed against truth (card UFC2's rule): wrong first holds 0 in sppb1 and in dhmb; held link-epochs 477,110 (sppb1) and
471,928 (dhmb), none off by half a cycle.

**(c) From (b)'s measure columns.**

| row | right-held test rows | above the level | share | runs of ten | rows not right-held | of them above |
|---|---|---|---|---|---|---|
| dhm (field, under-10-cm rule) | 15,892 | 6,736 | 0.42 | 42 | 4,611 | 2,473 |
| dhmn (field) | 13,056 | 4,575 | 0.35 | 42 | 3,322 | 1,780 |
| dhmb (bed, truth) | 35,084 | 191 | 5.4e-3 | 4 | 0 | 0 |

Right holds are above the level far more often than alpha (1e-5) allows: in the field four in ten test rows, on the
bed one in 180. As the order directs, the remedy is the covariance, not a persistence count: the count of ten
consecutive (42, 42, 4 runs) is reported, and (d) acts on one. The factor on the float covariance the right holds
ask for (added here, `c_factor.py`): the test statistic over its median under the null (Wilson-Hilferty) has median
3.2, 90 % quantile 17.9 and 99.9 % quantile 43.7 in dhm (2.9, 11.5, 44.2 in dhmn), against 1.2, 2.1 and 4.6 on the
bed; the factor that brings the right-held share above the level to 1e-5 is 10.2 in the field (both rows) and 1.5
on the bed. The field float is over-confident by an order of magnitude in variance where the bed's is near
calibrated: card UFC3's question, with this number for it.

Crossings at the wrong fixes on disk (minutes from the held span's start; set form first above the level, tenth
consecutive; per-pair form |w| > 4.42 first):

| fix | held span | set first | set tenth | pair first |
|---|---|---|---|---|
| dhm 146_wuh2 (wrong-looking from minute 44.5) | from minute 44.5, 135.5 min | 1.0 | 5.5 | 7.5 |
| dhm 144_wuh2 (from minute 71.5) | from minute 59.5, 120.5 min | 0.0 | 4.5 | 9.5 |
| dhmn 144_wuh2 (from minute 71.5) | from minute 59.5, 120.5 min | 0.0 | 4.5 | 0.0 |

The set form crosses at every wrong fix within a minute and the per-pair form later, but with four right-held rows in
ten above the level neither crossing tells a wrong fix from a right one in the field. 147_wuh2 and S28000SIM: no
wrong-looking hold of any (b) row and no wrong first hold on the bed, so no crossing to read (S28000SIM's wrong
first fix belongs to another arm, not to `sppb1`).

**(d) D with R in act.** All 146 runs exit 0; the closure line holds at all 146 run ends.

| read | expected | agu3_r5js (or sppb1) | dha (or dhab) |
|---|---|---|---|
| 146_wuh2's wrong hold | ends within about 15 min | 113.0 min, max 58.8 cm | released at minute 52.0 (7.5 min after the fix; G, 12 members, T 42.13 above 41.30, worst G17 L1C w -4.61); wrong-looking 7.5 min, max 31.3 cm |
| new wrong-looking holds | none | 2 (144_wuh2, 146_wuh2) | 1 (146_wuh2, the 7.5 min above); none new |
| epochs above 20 / 50 cm from minute 60 | | 355 / 3 | 151 / 0 |
| epochs above 20 / 50 cm, all epochs | | 3,905 / 1,235 | 3,701 / 1,232 |
| held share after minute 60 | | median 100 %, mean 88.97 % | median 53.33 %, per start median -21.25 points (range -100 to +6.67) |
| first lasting hold (min) | | median 46.0 | median 53.5 (per start median 0.0, max +137.5) |
| settled (cm) | | 2.32 | 3.25 (per start median +0.19) |
| releases, field | listed | | 93 at 38 starts; returns after_same 67, after_other 1 (144_ascg, 1 of 4 pairs, after 52.0 min), 25 not returned; minutes without a member over the 75 returns median 6.5, max 111.0, sum 1,229.5; entry refusals 3,822 |
| 3D error at the release epoch, field | | | under 5 cm 57, 5 to 10 cm 29, 10 cm and over 7 |
| releases, bed | | | 7 at 6 receivers, all after_same; entry refusals 12 |
| bed held link-epochs against truth | | 477,110, 0 wrong | 464,388, 0 wrong; wrong first holds 0 and 0 |

The test in act does what was asked of it at 146_wuh2 (the wrong hold ends 7.5 minutes after the fix, the tail from
minute 60 falls from 355 / 3 epochs above 20 / 50 cm to 151 / 0) and costs what (c) predicts: of 93 field releases,
86 come at a 3D error under 10 cm, the held share after minute 60 falls from a median of 100 % to 53 %, settled rises
0.9 cm in the pooled median, and 3,822 entries are refused. On the bed all 7 releases release right holds and return
after_same. With the field covariance as it is, alpha 1e-5 is not the level it claims to be, and act at that level
is not a candidate for arming; the reading of (c) points to the float covariance (a factor near 10 in the field)
before the level is read again.

Departures from section 3, all added in reading and named above: the discrete first-decision reading beside the
pre-registered strict one; the counts above 20 and 50 cm from minute 60 (the window of the order's 355 and 3) beside
all epochs; the covariance factor of (c); the 3D error at each release. Readers: `read_a.py`, `dh_read.py` (b, c,
d), `c_factor.py`; outputs `read_a.txt`, `read_b.txt`, `read_c.txt`, `read_d.txt`, `b_first_diff.csv`,
`b_grades.csv`, `c_crossings.csv`, `d_releases.csv`, all in `D:/GnssProcessorSupport/gates/detached_hold/`.

Added 2026-12-04, 07:25: the branch is rebased onto `int/2026-12-01` at 1d4c5c2 (merge round 6, docs only), as the
managing session ordered. The commits named above are now f4ee029 (was cbfbe23), 6d014a2 (was 3c2a00f), af09d14 (was
708a8a7) and this card's results commit. The sources outside `docs/` are identical to 708a8a7, so the engine
(c906b4a56fb7d595) and every run above stand.

## 5. Whole-set leaves with the search pair off: the census, not the memory (2026-12-04, 08:11)

**The question** (the managing session, after section 4): epochs with three or more satellites leaving the held set,
counted by card HRT's rule (`hrt_leaves.py`, the HELDSET lines of the resolver's census), are 34 at 23 starts in
`agu3_r5j` and still 32 at 23 starts in `dhmn`, against 4 and 6 with the search pair on. Which event empties the
memory where the design says it survives?

**None empties the memory.** The 32 whole-set epochs of `dhmn` beside the detached hold's own log lines
(`whole_sets.py`, `whole_sets.csv`):

- 20 have a HELDMEM leave line at that epoch, and every one of them drops 2 members: one satellite's L1C and L2W
  restarted; 19 of the 20 have a GF jump line at that epoch, 8 of those on the search's reference. The other satellites (median 6
  per epoch, up to 9) leave the census but stay in the memory.
- 12 have no memory line at all: at each one the search's reference changes (G14 to G30 at 143_arht minute 74, G18 to
  G29 at 143_ascg minute 57, G24 to G15 at 143_dav1 minute 158.5, and nine more), and the memory is unchanged.

The output keeps the survivors: at 143_dav1 minute 56 (G15, the search's reference, reset by the jump test) the
per-satellite trace of `dhmn` holds 7 L1C / L2W samples at hold scale before and after the epoch while the trace's
n_held falls from 7 to 0 for ten minutes and more; `agu3_r5j` shows the same, its fix pinned in the filter.

**What empties is the count.** `AmbiguityResolver::censusHeldPairs_` (`src/core/filter/AmbiguityResolver.cpp`,
1877 to 1895 at af09d14) counts a satellite held when its double difference against the SEARCH's reference is held
on two signals; with the memory, `ddPairHeld_` (line 1868) asks that both the satellite and that reference be members.
When the reference leaves the memory (its reset) or the search moves to a reference outside it, every pair fails and
the census reports the whole set gone. The memory ties its members to each other whatever the reference: this is the
fourth case of the question, a count still taken from the search's pairs. The census feeds the trace's n_held,
held_joined and held_left, the run-end held-census line and `heldSatellites()` (the jump test's counters, the
float phase scale and the ionosphere file, both off in these arms, and the unrecorded rule's forget list); no state.

The unit test `AResetOfTheAnchorRekeysAndKeepsEveryOtherMember` (`tests/test_held_memory.cpp`) covers the memory:
the anchor's reset re-keys the group to the surviving member with the lowest id and keeps every other member and its
integer. It does not reach the resolver's census, which counts against the search's reference, not the memory's
anchor; no test fed the census a memory.

**The fix** (default off; the key-off census is unchanged): with a memory set, the census reads it per satellite. A
satellite is held when it is a member (anchor included) of at least two signal groups that hold another satellite;
n_held is the number of such satellites less one (the pairs against one of them, the count the variance census gives
when the reference is held). New unit test `ArFixQuality.WithTheMemoryAResetOfTheSearchReferenceCostsOnlyThatSatellite`
(`tests/test_ar_fix_quality.cpp`): a memory of four satellites anchored on the search's reference G12, then G12 reset
and the group re-anchored on G05: the census keeps three (n_held 2, one leave), where the variance census on the same
pairs loses all four. Release engine `gnss_processor_dhold1204b.exe` in `gates/exe/x64-Release-dhold2/` (sha256[:16]
c3a169eda713d8a3; the engine of section 4 left in place for the stochastic screen).

**Runs.** `dhmn2_<start>` (`agu3_r5j` + D + R measure) and `dhm2_<start>` (`agu3_r5js` + D + R measure), 85 starts
each, on the new engine; all exit 0 (`read_census.py`, `read_census.txt`).

| read | agu3_r5j | dhmn | dhmn2 | agu3_r5js | dhm | dhm2 |
|---|---|---|---|---|---|---|
| per-satellite trace identical to the row before | | | 85 of 85 (to dhmn) | | | 85 of 85 (to dhm) |
| trace columns other than the census differing | | | none | | | none |
| whole-set epochs (starts) | 34 (23) | 32 (23) | 0 (0) | 4 (4) | 6 (6) | 0 (0) |
| held share after minute 60, median | 86.67 % | 86.67 % | 97.50 % | 100 % | 100 % | 100 % |
| held share after minute 60, mean | 76.26 % | 76.12 % | 81.60 % | 88.97 % | 89.69 % | 90.11 % |
| starts under 100 % | 61 | 59 | 47 | 27 | 29 | 23 |

The fix moves the count only: every position, sigma and per-satellite column is identical to the runs of section 4.
With the search pair off the held share after minute 60 rises 5.49 points in the mean (higher at 23 starts, lower at
none); with it on, 0.42 points (higher at 7).

**How much of the search-pair key's gain is the count.** `agu3_r5js` minus `agu3_r5j`: +12.70 points in the mean
(higher at 52 starts, lower at 6). Read with the memory's census on both sides: `dhmn2` minus `agu3_r5j` +5.34 points
(the share of that gain the census against a moving reference had hidden with the pair off) and `dhm2` minus `dhmn2`
+8.51 points (higher at 38, lower at 5): the extra pair's own gain in holds. About two fifths of the key's apparent
gain in the held share was the count, three fifths are holds the extra pair adds. Not shown: whether the remaining
gap (`dhmn2` under 100 % at 47 starts) is the time to hold a satellite the memory has lost, which the per-start
rejoin times would say.

D stands with this census. The section 4 rows of D are unchanged in every graded quantity; their n_held columns are
the old count.


## 6. One held set without a memory (2026-12-04, pre-registered 09:32, before any run of it)

**The order** (the managing session, ruling (ii) on section 5's follow-up): one definition of the user's held set,
landed as two commits so that the move of the trace and the move of the readers can be told apart. Commit A: the
reference-free set drives the count, the trace columns and the HELDSET lines. Commit B: `heldSatellites()` returns
that same set and the pair definition goes; its four readers then read one set.

**The definition** (no new constant). Per (constellation, signal) group of the search's pairs, the satellites whose
mutual double differences have a variance at the resolver's existing hold scale (`isHeldDdVariance` with
`hold_variance`) form groups (connected components). A satellite is held when it belongs to a group of two or more
on two signals or more. Held satellites that share a group on two signals are joined, and the count is the sum over
those joined groups of the size less one; with the reference held, this is the count of the pair census. With the
detached hold's memory the set stays the memory's (9288713). Code: `AmbiguityResolver::referenceFreeHeldSet_`
(`src/core/filter/AmbiguityResolver.cpp`), called by `censusHeldPairs_` when no memory is set.

**The readers of `heldSatellites()`:** the unrecorded rule's teardown (`RealTimeEnginePrepare.cpp`, its forget list
for `forgetHeldPairs`, whose pairs `hold_release_cyc` reads); the float phase scale and the ionosphere file
constraint (`RealTimeEngineEstimate.cpp`, both keys off, ledger rows annotated in commit B); the jump test's counters
and log lines (`RealTimeEngineSlipQc.cpp`, `gfJumpRespond_`), which never reach a state: its resets do not read the
set. The count `n_held` feeds the trace and the run-end census line only.

**Unit cases** (`tests/test_ar_fix_quality.cpp`): without a memory, a reset of the search's reference costs only that
satellite (no fall of the count while the others stay tied); a satellite tied on one signal only is not held; two
separate tied groups count their sizes less one; after a reset of the search's reference, the teardown's forget list
(`heldSatellites()`) holds the tied satellites, and `forgetHeldPairs` forgets their pairs.

**Engines.** Commits A and B rebased onto merge round 8's tip, built as unity Release engines
`gnss_processor_hset1204a.exe` (commit A) and `gnss_processor_hset1204b.exe` (commit B) in
`D:/GnssProcessorSupport/gates/exe/x64-Release-hset{A,B}/`, one ticket at priority 07 after round 8's builds.

**Runs** (`D:/GnssProcessorSupport/gates/held_set_reffree/`, `make_rows.py`): every arm an existing arm with only the
output path changed. `hsa_<start>` and `hsb_<start>`: the 85 starts of `agu3_r5j` on A and on B. `hsa_r7_*` and
`hsb_r7_*`: the round 7 identity set (the five starts `_rap_r7u_*` and `_rap_m1202_{s,n146,u146}_r7`) on A and on B.
`hsa_usc` and `hsb_usc`: the unrecorded rule's ready arm `runs_irm/_rap_arm_ev_usc_s_6` (sim, GPS and Galileo,
6 h, `drop_unrecorded` on; its log records the rule's teardown). `hsb4_<start>`: the 85 starts of `agu3_r4c` (the
same arms without the jump test) on B. Tickets of at most 40 runs, at most three in the gate.

**Proof after A** (`compare.py a`): each `hsa` row against its control (the 85 starts against `agu3_r5j`; the round 7
set against round 8's unity runs of it, else round 7's), every file equal but the census columns (`n_held`,
`held_joined`, `held_left` of `closed_loop_trace.csv`), the HELDSET lines and the run-end held-census line. Not
compared, as in round 8's rule: arm.json, stdout, timing, the live record, the run manifest, the time columns, the
log time prefix and wall-clock figures, and the configuration line naming the run's folder. Any other difference is
a stop.

**Proof after B** (`compare.py b`; the rule as amended by the managing session at 09:31, its first statement,
identical in every file, having overlooked the jump test's own telemetry): each `hsb` row against its `hsa` row, on
the 85 starts, the five `_rap_r7u_*` starts and the set `_r7`, identical except, in `rt_engine.log`, the jump
test's four kinds of lines: the "held" / "float" label on a jump line, "left the held set after the flag", "held
again", and the run-end counters (flags_held, others_left_*, reheld). Any other difference, in any file, is a stop.
The jump test's line differences are reported by count and kind, with three examples read by hand (the label before
and after, and why the new one is right at that epoch).

**The teardown's reader beyond the unit case:** `hsb_usc` against `hsa_usc`, each difference classed (the forgotten
pair counts of the teardown lines, then anything downstream of them).

**Readings after the proof** (`read_hset.py`): the reference row's held share after minute 60 restated once under the
one count (median and pooled over the 85 starts), and the jump test's cost in it: `hsb4` against `hsb` under the
same count, beside the old count's `agu3_r4c` against `agu3_r5j` (+1.93 points in the mean, read before the runs).
The two paths' agreement: the memory's set (`dhmn2`, section 5) against the reference-free set (`hsa`) epoch by
epoch on the 85 starts, each run's set rebuilt from its HELDSET lines; the share of epochs with equal sets, and each
differing satellite-epoch classed by side (memory only, reference-free only) and by distance to the nearest join or
leave of that satellite in either run (edge: within 300 s; standing: farther). The two runs differ also in their
output (key D in measure moves the solution by millimetres, section 4), so part of any difference is the solution's.

*Added 2026-12-04 09:34, before any run of section 6:* two more run-end lines of `rt_engine.log` print the count
`n_held` and `held_left` (`RealTimeEngineSsrBreaks.cpp` 245 to 247, 323, 390, 491): "Datum-change keep-holds" (its
fields holds at change, released in the re-validation window, held at window end) and "Single-satellite mark keep"
(holds at keep, released in the re-validation window). After A they count in the census class with the run-end
held-census line, and only those named fields may move (`compare.py`, `CENSUS_RUNEND`); any other field of the
same lines is a stop. They read the count, not `heldSatellites()`, so after B they do not move. The jump test's
four kinds are matched the same way: a jump line counts as a label change only when it equals its counterpart
with the label masked, and the run-end summary only when its fields flags on held, others leaving the held set and
held again (with its mean and not yet) are the only ones that differ.

*Added 2026-12-04 09:39, before any run of section 6:* the network runs of the set `_r7` write the same lines of
`main_log.log` in another order from run to run (the parallel station set-up logs in thread order: `_rap_m1202_s_r7`
against round 8's `_rap_m1202_s_m1204r8u`, same arm, same lines). A log whose lines are the same multiset in
another order is classed "order" and passes after A and after B; a line present on one side only is classed as
above. Paths into a run's own folder are masked in log lines (the runs sit in another folder than their controls).

### 6.1 Results (2026-12-04, 11:14)

Commits A 54e9bf7 and B c7d218d on `int/2026-12-01` at bde7e96 (merge round 8), branch
`user/held-set-reffree-2026-12-04`. Unity Release engines `gnss_processor_hset1204a.exe` (sha256[:16]
3a3b929a7d503e99) and `gnss_processor_hset1204b.exe` (cfed60874c8c3ecc). Runs `gates/held_set_reffree/runs/_rap_hsa_*`
and `_rap_hsb_*`; readers `compare.py` (`compare_a.txt`, `compare_b.txt`) and `read_hset.py` (`read_hset.txt`,
`set_agreement.csv`). On the managing session's wind-down order (10:34) the unrecorded rule's arm ran on A only and
the rows of `agu3_r4c` on B only in part: neither is read here, and the jump test's cost under the one count stays
unread.

**After A:** 93 rows, every one a pass: 64 identical to their controls in every compared file, 27 differing only in
the census class (columns, HELDSET lines, the run-end census lines), 2 (the network runs `_r7` s and n146) only in
line order.

**After B:** 93 rows, every one a pass: 76 identical to A, 2 in line order only, 15 only in the jump test's kinds of
`rt_engine.log` lines: 120 "left the held set after the flag" lines, 5 "held again" lines, 5 label changes and 15
run-end summaries, whose only moved fields are those the rule names. The two run-end census lines do not move. All
five label changes go from "float" to "held". Three read by hand:
- 145_dav1 G23 at 03:48:00: the search's reference is G20, outside the held set; G23 is tied at the hold scale to
  G05, G08, G14, G18 and G30 on both signals at the three epochs before. The pair definition, against G20, holds
  nothing; the reference-free set holds G23.
- 145_dav1 G14 at 03:50:30: the same reference G20; G14 tied to G05, G08, G18 and G30.
- 147_bake G03 at 04:28:00: the search's reference G04 left the held set at 04:25:00 (275040); G03 stays tied to
  G06, G09, G26, G28 and G29. Against G04 the pair definition loses it; the set keeps it.
In each case the satellite's integers are held to the others when the jump resets it, so "held" is the right label.

**Whole-set epochs** (3 or more satellites leaving while present): `agu3_r5j` 34 at 23 starts; `hsa` and `hsb` 0.

**Held share after minute 60, restated under the one count** (85 starts of `agu3_r5j`): median 97.50 %, pooled
80.49 % (`hsa` and `hsb` equal), against 86.67 % and 76.26 % with the pair count; the memory's count (`dhmn2`)
97.50 % and 81.60 %.

**The two paths' agreement** (`dhmn2` against `hsa`, 30,598 common epochs): sets equal at 56.57 % of epochs (per
start median 52.50 %, all equal at 4 starts). Of the differing satellite-epochs, 95.4 % are satellites the memory
keeps and the reference-free census does not (68.9 % standing, 26.5 % within 300 s of a join or leave), 4.6 % the
reverse. The memory keeps a satellite whose variance the float no longer holds at the hold scale; read with the
held shares (median equal, pooled 1.1 points apart), the two counts agree on whether a set exists, not on its size.
Lowest agreement at 144_kokb (20.8 %), 143_kokb, 143_harb, 146_arht.

**Suite** (Debug unity at the branch tip, three shards): 5,594 cases in 784 suites, 5,500 passed, 94 skipped, 0
failed (800 s); the four new cases passed.

### 6.2 The unrecorded rule's arm on B and the jump test's cost under the one count (2026-12-04, 22:40)

Ordered by the managing session at 22:26 after it re-computed section 6.1. Engine `gnss_processor_hset1204b.exe`
(cfed60874c8c3ecc); one batch of 35 runs at priority 6 (`cmds_night.txt`), all exit 0.

**The unrecorded rule's arm** (`_rap_hsb_usc` against `_rap_hsa_usc`, both from `runs_irm/_rap_arm_ev_usc_s_6`):
identical in every compared file (`compare.py b`: no class at all). The teardown fires at the same two epochs
(04:02:00 and 06:31:30) and forgets 12 and 13 held pairs in both runs. Everything up to each teardown is identical,
so the resolver's held pairs are the same before it; with the same counts forgotten and every later output equal
(the hold release reads those pairs), the teardown acts on the same pairs under both definitions. Its forget list is
the satellites in view at that epoch plus the held set, so the two definitions can only differ on a held satellite
out of view at the teardown; none such changed what was forgotten here. The satellite lists themselves are not
logged (the resolver's debug lines are off in this arm), so "the same satellites" is shown by its effect, not
listed. With nothing different, there is no epoch at which to choose between the definitions in this arm.

**The row without the jump test under the one count** (`_rap_hsb4_<start>`, the 85 starts of `agu3_r4c`): every
column of `closed_loop_trace.csv` outside the census equal to `agu3_r4c` at all 85 starts.

**The jump test's cost in the held share after minute 60** (`read_hset.py`):

| count | without the test | with it | without minus with |
|---|---|---|---|
| pair count (`agu3_r4c`, `agu3_r5j`) | median 95.00 %, pooled 78.19 % | 86.67 %, 76.26 % | median of starts +8.33, pooled +1.93 |
| one count, B (`hsb4`, `hsb`) | median 98.33 %, pooled 79.74 % | 97.50 %, 80.49 % | median of starts +0.83, pooled -0.75 |

Per start under the one count: median difference 0.00 points, higher without the test at 11 starts, lower at 10
(pair count: higher at 22, lower at 11). The pair count's 8-point fall of the median with the test was the counting
artifact almost whole: a reset of the search's reference read as the set lost under the pair count (section 5: 8 of
the 19 jump-test whole-set leaves of `dhmn` were on the search's reference). Under the one count the test costs under one point of the median and nothing pooled.

*Added 2026-12-04 23:17 (the managing session's re-computation, after merge round 9 closed at 5192320):* the
reference row of record is now `agu3_r9` (engine m1204r9, sha256[:16] 6dddb87753a947ab, the user's gross-error test
armed). Under the reference-free count its held share after minute 60 is 97.50 % (median of starts) and 80.49 %
(pooled), with 0 whole-set epochs (33 on `ugr_r8x`), and its positions are equal as text to `ugr_r8x` at 85 of 85
starts.

## 7. 2026-12-22: open, the test's trace at an epoch without a test

Found by the readers of the refactor's batch G (card [MNR2](../tooling/MNR2-BATCHES-C-ON.md)). It is older than the batch, the
batch does not change it, and no code is changed here.

**What the code says.** The rows of the test (`RealTimeEngine::heldTestRows`) are emptied in one place, the fixing step
`RealTimeEngine::resolveAmbiguities` (`src/core/realtime/RealTimeEngineEstimate.cpp`), and there only behind its return for an
epoch at which fixing is barred. The user (`src/core/app/ClosedLoopUser.cpp`) writes the rows to `closed_loop_held_test.csv`
after every observation epoch that was not carried. Two kinds of epoch therefore repeat the rows of the last tested epoch under
a new time:

1. An epoch at which fixing is barred, because the running check of the product's S line refused the product
   (`network.closed_loop.contract_check_running`).
2. An epoch the engine turns away ahead of the fixing step (its corrections have not arrived, it is too old, its time is that of
   the epoch before, no satellite can be modelled). There the fixing columns of `closed_loop_trace.csv` are those of the last
   fixing step as well (`lastArRan`, `lastArResult`), and the user counts the epoch in its hour bands.

**What it touches.** The traces and the user's own counts. The test, the memory and the position do not read these rows.

**What the runs show.** Neither case occurs in the runs at hand. The one run of round 50d that writes the test's trace
(`runs_r50d_k/_rap_K2_147_scrz`, 917 rows at 532 epochs) has no epoch with the rows of the epoch before. In the 73 user runs of
that round (31,693 rows of `closed_loop_trace.csv`) no row has the position of the row before, as an epoch turned away would.

| point | state |
| --- | --- |
| The test's trace: rows only for an epoch with a test | open; it changes a trace of the paused real-time work, so it waits for the author |
| The fixing columns of the main trace at an epoch turned away | open, the same decision |

## 2026-12-27: section 7 mended on the managing session's ruling (no key)

Ruling 27 of the small rulings of that day: an epoch without a fixing step shows none. Written on branch
`fix/user-rulings-2026-12-27`, unit cases in `tests/test_fixing_readout.cpp`; not built, no run yet.

- **What changes, at an epoch the engine turns away ahead of the fixing step:**
  - `closed_loop_trace.csv`: the fixing columns (`ar_ran`, `ar_success`, `num_fixed`, `num_candidates`, `ratio`, `ar_gate`, `p_succ`, `search_ratio`,
    `n_pairs`, `n_held`, `held_joined`, `held_left`) read as for an epoch without a fixing step, `ar_gate` "not_run", in place of the values of the epoch before;
  - `closed_loop_held_test.csv`: no row. The same at an epoch at which fixing is barred;
  - the run-end counts of epochs with a fixing step and of fixes no longer count such an epoch.
- **What stays:** the position, its error and the hour bands. The last fixing step's result itself (`lastArRan`, `lastArResult`), because the next epoch's own tests
  read it: the geometry-free jump test (`RealTimeEngineGfJump.cpp`), the keep counters and the station's return (`StationReturn.cpp`). So no decision changes.
- **Asked before it is offered:** every product and trace of the record equal, and no grader of the record that reads the repeated rows. By the count above
  no run at hand has such an epoch.
