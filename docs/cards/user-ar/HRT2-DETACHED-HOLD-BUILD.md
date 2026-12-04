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
- **dates in the text:** 2026-12-04 (order, build, pre-registration)
- **knobs / posture:** two new keys, default off, ledger UNVALIDATED: `estimation.ambiguity_resolution.detached_hold`,
  `estimation.ambiguity_resolution.hold_test` (off, measure, act; needs the first). Nothing armed in any generated
  file.
- **code:** branch `user/detached-hold-2026-12-04` from `int/2026-12-01` at ac99799, worktree
  `D:/GnssProcessorSupport/worktrees/dhold`; unity build, engine `gnss_processor_dhold1204.exe` in
  `D:/GnssProcessorSupport/gates/exe/x64-Release-dhold/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_dh*` (section 3). Readers in
  `D:/GnssProcessorSupport/gates/detached_hold/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 (about 05:50) giving the build of design
  (b) as card HRT section 6 defines it, on its re-computation of the combination rows of card SPP.

**Outcome.** Pre-registration only: nothing of the build has been run or read. The order follows the managing
session's reading of card SPP's combination rows: with the jump test and the search pair, the user is the best row
measured and one wrong first fix (146_wuh2, held 112.5 minutes, up to 58.8 cm) is all that stands against it. This
card builds the detached hold that card HRT section 6 recommends and the test on the float that rulings 2 and 3 define,
proves the keys off identical, measures the test on the 85 field starts and the 61 truth-bed receivers, then acts.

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
