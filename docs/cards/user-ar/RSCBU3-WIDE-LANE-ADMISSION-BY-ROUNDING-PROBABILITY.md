# RSCBU3: the built-in user's wide-lane admission as a test with a level (the rounding failure probability)

**STATUS**

- **id:** RSCBU3
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-05 on the order of the managing session (`local_e7e6ffa0`, 08:07 and its
  ruling of 08:10), the to-do of card [RSCBU2](RSCBU2-CODE-BIAS-AND-SEARCH-PAIR-ON-THE-REFERENCE-POSTURE.md) and of the
  arming note of merge round 11. The wide-lane code admission |d| + 3 sigma_w <= 0.40 forces the built-in user's
  code-bias prior down to 0.05 m (at the measured 0.12 m nothing is admitted). It is replaced, behind a new key, by the
  probability that rounding the float is wrong, from its stated sigma, at the level 1 - min_success_rate, held 120 s
  with one integer. Built on a branch from round 11's tip, default off; bed first, then three rows of 85 once
  `agu3_r11` is named the reference row.
- **dates in the text:** 2026-12-05 (specification, boundary table, rows and bar pre-registered before any run).
- **knobs / posture:** new `estimation.ambiguity_resolution.wl_admit_rounding_test` (bool, default false; ledger row
  UNVALIDATED). Reads the existing `min_success_rate` (0.999) and `wl_branch_persist_s` (120 s). Rows: copies of
  `agu3_r11` (field, 85 E26 starts) and `agu3_r11b` (bed, 61 receivers) with only the key and
  `filter.initial_std.rx_sat_code_bias` changed.
- **code:** branch `user/wl-rounding-test-2026-12-05` from `int/2026-12-01` `e7ccb60` (worktree
  `D:\GnssProcessorSupport\worktrees\wlrt`); engine `gnss_processor_wlrt1205.exe` (Unity Release) in
  `D:\GnssProcessorSupport\gates\exe\x64-Release-wlrt\`.
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_wlr*`; readers and records in
  `D:\GnssProcessorSupport\gates\user_float_cal\wl_rounding\`.
- **source:** the managing session (`local_e7e6ffa0`), order of 2026-12-05 08:07 and ruling 08:10; the author's
  agreement of 2026-12-05 (this is the first of two float items, one at a time beside the Oregon ionosphere step).

**Outcome.** Bed read 2026-12-05: 0 held epochs wrong reference-free in every row (34,507 in `wlr05b`, 34,854 in
`wlr12b`, against 34,978 in `agu3_r11b`); S28 clean; cost against `agu3_r11b` +0.0 on every median; the test admits
everything the fixed rule admits plus 902 (0.05 m) and 1,250 (0.12 m) arcs it refuses, none contradicted, released or
wrong against truth. The control at 0.12 m without the test stops the code's admissions (pooled held share 20.9 %).
The three field rows of 85 starts from `agu3_r11` are running. Nothing armed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-05: specification and pre-registration (before any run)

### What the present admission compares

In the armed posture the built-in user decides each float wide lane with `wl_branch_check` and `wl_from_float`
(`decideWlBranch`, `src/core/filter/AmbiguityResolver.cpp`). Row 3 of that table admits the nearest integer W0 by the
code alone when |d| + 3 sigma_w <= `wl_max_frac` (0.40 cycle), d = w - W0, sigma_w the float wide lane's sigma from the
full covariance. With `network.closed_loop.rx_sat_code_bias` on, the code-bias states' variance reaches sigma_w: about
1.168 cycle per metre of prior (card RSCBU), 0.14 cycle at 0.12 m, so 3 sigma_w alone exceeds 0.40 and the code never
admits. Merge round 11 armed the key at 0.05 m for that reason. The existing `wl_admit_sigma_test` needs a
receiver-class scale measured on past days and is not used.

### The test

- **Statistic:** P_wrong(d, sigma_w) = 1 - phi(d/sigma_w) / sum_k phi((k - d)/sigma_w), k over the integers relative
  to W0: the posterior probability that rounding is wrong for a Gaussian float with its stated sigma under a flat prior
  over the integers. Computed as S / (1 + S), S = sum_{k != 0} exp(-(k^2 - 2kd) / (2 sigma_w^2)), which keeps the tiny
  values exact; the neighbours to |k| = max(4, ceil(6 sigma_w) + 2) are kept (`wlRoundingFailureProbability`,
  `src/core/filter/FixingGateForms.cpp`). The neighbours' mass is inside the sum, so no second condition on W1 is
  needed.
- **Null:** W0 is the right integer.
- **Level:** alpha = 1 - `min_success_rate`, 1e-3 at 0.999: the failure budget the resolver already states for its
  integer search. No new number and nothing taken from past days.
- **Persistence:** the code admits alone only when P_wrong <= alpha has held at every evaluated epoch of the last
  `wl_branch_persist_s` (120 s) with one nearest integer (the run convention of the phase's persistence,
  `stepWlBranchPersistence`: a failing epoch, a change of integer or a gap over 120 s restarts it). At 30 s these are
  4 or 5 epochs of floats correlated in time: the window is a guard against a single-epoch excursion, not a
  multiplication of evidence. The level's claim is per decision.
- **Cold start:** the run starts at the pair's first passing epoch. With a code-dominated sigma (0.30 cycle: P_wrong
  7.7e-3 at d = 0) nothing passes; nothing is admitted until the float has narrowed and held one integer for 120 s.
- **What stays:** the phase rows of the table (a decision by the phase after 120 s, the persisted contradiction that
  blocks admission and, with the code-bias key on, returns that satellite's states to the prior), the integer
  search's success-rate test, the armed hold and gross-row tests. The fixed rule's verdict is still computed for
  every tested pair and counted.
- **Over-confident sigma:** the test trusts the stated sigma and does not repair it; no scale is learned. The known
  field tail (single lines at P_wrong 1e-4 to 1e-2 wrong 5 to 10 % of the time against a later integer, card RSCBU
  section "the wide-lane admission as a test with a level") is the risk this card measures, through the count below.

### Boundary table (computed; the k = -1 and k = 2 terms kept)

|d| at which P_wrong reaches the level, by sigma_w; the fixed rule's largest admitted |d| for comparison:

| sigma_w | 1e-2 | 1e-3 | 1e-4 | fixed rule (0.40 - 3 sigma_w) |
|---|---|---|---|---|
| 0.06 | 0.4835 | 0.4751 | 0.4668 | 0.22 |
| 0.10 | 0.4540 | 0.4309 | 0.4079 | 0.10 |
| 0.14 | 0.4099 | 0.3646 | 0.3195 | none |
| 0.18 | 0.3511 | 0.2762 | 0.2016 | none |
| 0.25 | 0.2127 | 0.0597 | none (P_wrong 6.7e-4 at d = 0) | none |

The k = 2 and k = -2 terms change no boundary at six digits for these sigmas; the unit test
`ArWlRoundingProbabilityTest.TheBoundaryTableOfTheCard` checks every cell and
`KeepsTheFarNeighboursWhereTheyMatter` a sigma (0.6) where they do. At the small sigmas the test admits far larger
fractions than the fixed rule (0.475 against 0.22 at 0.06): there an over-confident sigma matters most.

### Rows

Bed first, on the armed bed posture (`agu3_r11b`, 61 receivers), then the field (`agu3_r11`, 85 E26 starts, batch
tickets at priority 05, at most 3 at once) once the managing session names `agu3_r11` the reference row:

- `wlr05`: the test, prior 0.05 m (does the test alone move anything);
- `wlr12`: the test, prior 0.12 m (the aim);
- `wlc12`: prior 0.12 m without the test (control; expected to stop the code's wide-lane admissions, as 0.15 m did).

Bed rows `wlr05b`, `wlr12b`, `wlc12b` the same on `agu3_r11b`. The bed row of record's own count (held epochs wrong
against truth) is not yet vetted by a managing session; this card reports its count by the reader here beside the
rows'.

### Readings, each row against the reference row

Settled, time to 10 cm and to 5 cm, first lasting hold, held share after minute 60 (the trace's n_held > 0, the
reference-free count; median of starts and pooled), wrong-looking holds by identity (over 20 cm for more than 5
minutes while held; new when no span of the reference overlaps it), spikes after minute 60, arc t of the post-fit SD
code rows over 3.29, the code-bias key's run-end counters, and the run-end line of the test. Bed: held epochs wrong
against truth on epochs with n_held > 0.

Per start, the count the author's question rests on: the pairs the new form admits that the fixed rule refuses
(WLROUND lines with `ripe=1`, `decision=w0`, `cap=refuse`; counted once per arc of admission) and how many of those
are later contradicted by the phase branch (a persisted contradiction on the same pair) or released (a hold release
of either satellite while the pair is held). Also: the observed wrong first decisions against the level, on the bed
against truth.

### Bar for a question to the author (the managing session's, 08:07)

1. no new wrong-looking hold in any start against `agu3_r11`;
2. 0 held epochs wrong on the bed;
3. pooled held share after minute 60 within 2 points of `agu3_r11`;
4. settled, time to 10 cm and time to 5 cm not worse (median of the per-start differences);
5. 146_wuh2 still without its wrong first fix.

### Expected, written now

- `wlc12`: no wide lane admitted by the code; the user holds only through the phase rows, far later, if at all
  (as 0.15 m in card RSCBU).
- `wlr05`: more and earlier code admissions than `agu3_r11` (the test admits larger fractions at the small sigmas
  0.05 m leaves); first lasting hold and t5 earlier by minutes; a risk of new wrong-looking holds where sigma_w is
  over-confident.
- `wlr12`: admissions resume at a 0.12 m prior, later than `wlr05` (sigma_w floors near 0.14); cost against
  `agu3_r11` within the bar if the stated sigma is honest at that prior; field arc t over 3.29 at or below
  `agu3_r11`'s (the state at its measured spread).
- Bed: 0 held epochs wrong in every row (the bed's sigma is calibrated, card RSCBU).
These are expectations, not predictions from a measured row on this posture.

## 2026-12-05: amendment of the bed reading (the managing session, 08:53, before the bed was read)

Bar item 2 ("0 held epochs wrong on the bed") is read reference-free: the managing session's
`manager_tools/bed_pairs_truth.py <prefix> all`, which differences the held group's residuals against truth with its
own first member, so a floating pivot's error cancels. The pivot-relative count (`dh_read.bed_right_epochs` on epochs
with n_held > 0) is reported beside it and named as such: after a jump-test reset it reads the floating pivot's error
on every held satellite. The bed rows are compared with `agu3_r11b` only. Round 11 closed at `ecdcaa3` (engine of
record m1205r10, b825ff6b) with `agu3_r11` the user reference row and `agu3_r11b` the bed reference row; the field
rows were released on a clean bed reading.

## 2026-12-05: bed results (`wlr05b`, `wlr12b`, `wlc12b` against `agu3_r11b`)

183 runs, every exit 0, engine `gnss_processor_wlrt1205.exe` (sha256[:16] a100119bd8d95080). Each arm is
`rapid_arm.py make --base` of the `agu3_r11b` arm of the same receiver, checked to differ only in the named keys and
the output path. Identity with the key off: 6 of 6 starts (five `agu3_r11` starts, bed s05) identical as text to
`agu3_r11` / `agu3_r11b` except wall-clock lines. Reader `wlr_read.py bed`, record `read_bed.txt` (folder
`D:\GnssProcessorSupport\gates\user_float_cal\wl_rounding\`).

Held epochs wrong against truth (61 receivers):

| row | held epochs | wrong, reference-free (the bar) | wrong, pivot-relative | S28 held / wrong reference-free |
|---|---|---|---|---|
| `agu3_r11b` | 34,978 | 0 (largest residual 0.001 cycle) | 19 (all s35) | 559 / 0 |
| `wlr05b` | 34,507 | 0 (0.001) | 19 (all s35) | 559 / 0 |
| `wlr12b` | 34,854 | 0 (0.001) | 19 (all s35) | 559 / 0 |
| `wlc12b` | 7,648 | 0 (0.001) | 0 | 0 / 0 |

For S28: `agu3_r9b` holds G03 one cycle low there, 251 of 467 held epochs wrong reference-free; every row of this card
holds S28 clean or not at all.

Cost, median of the per-start differences against `agu3_r11b` (control medians: first lasting hold 65.0 min, t10
50.5 min, t5 73.5 min, settled 2.52 cm, held share after minute 60 98.3 %):

| row | first lasting hold | t10 | t5 | settled | held share after 60, pooled (control 93.8 %) |
|---|---|---|---|---|---|
| `wlr05b` | +0.0 min | +0.0 | +0.0 | -0.00 cm | 92.5 % |
| `wlr12b` | +0.0 min | +0.0 | +0.0 | +0.00 cm | 93.6 % |
| `wlc12b` | +237.0 min | +0.5 | +24.0 | +0.77 cm | 20.9 % |

Wrong-looking holds (over 20 cm for more than 5 minutes while held) 0 in every row, new spans 0, spikes after minute
60 0. Arc t of the post-fit SD code rows over 3.29: 0.0 % (`agu3_r11b`, `wlr05b`, `wlc12b`), 0.1 % (`wlr12b`), RMS t
0.99 in every row. Code-bias key: born 2,426, returns 0 in every row.

The test's run-end line:

| row | tested | passed | waiting | admitted | of them refused by the fixed rule | refused that the fixed rule admits |
|---|---|---|---|---|---|---|
| `wlr05b` | 262,737 | 261,698 | 9,934 | 251,764 | 8,947 | 0 |
| `wlr12b` | 262,737 | 261,174 | 9,969 | 251,205 | 49,378 | 0 |

Arcs of admission (WLROUND lines with `ripe=1`, `decision=w0`, one per arc):

- `wlr05b`: 2,433 arcs in 61 starts; the first admitted line is refused by the fixed rule in 902 (every start, 7 to
  23 per start); later contradicted 0, released 0; first integer wrong against truth 0 of 2,433.
- `wlr12b`: 2,429 arcs; refused by the fixed rule 1,250 (15 to 41 per start); contradicted 0, released 0; first
  integer wrong against truth 0 of 2,429.

Reading. On the bed the test admits what the fixed rule admits and more, never less, and every first integer it
admits is right; at the 0.12 m prior the user holds as at 0.05 m (pooled held share 93.6 % against 93.8 %). The
control `wlc12b` stops the code's admissions as expected (held share 20.9 %). The pivot-relative 19 at s35 are the
reference row's own and the same in the key-on rows. The bed's stated sigma is calibrated (card RSCBU), so the bed
does not test an over-confident sigma: that is the field rows' question.

The unrestricted `dh_read` count (all epochs, not only held ones) reads 281, 281, 552 and 633 in the four rows; those
are equal-variance floats outside a hold, not held epochs, and are not the bar's reading.
