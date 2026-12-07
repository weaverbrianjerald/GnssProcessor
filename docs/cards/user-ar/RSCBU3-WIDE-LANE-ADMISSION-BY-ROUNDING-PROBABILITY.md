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

**Outcome.** Bed and field read 2026-12-05. Bed: 0 held epochs wrong reference-free in every row, S28 clean, cost
+0.0. Field (85 E26 starts against `agu3_r11`): no new wrong-looking hold, medians of settled, t10 and t5 unchanged,
146_wuh2 clean, 1 phase contradiction in about 2,100 arcs per row and in `wlr05` one wrong wide lane admitted (145_scrz,
never held), against a stated expectation of 0.011; the pooled held share after minute 60 falls to
86.4 % (0.05 m) and 86.8 % (0.12 m) against 89.3 %, past the 2-point bar, lost in five starts where the earlier
wide lanes make the all-at-once narrow-lane set fail its ratio and pair tests. At 0.12 m the test holds as at
0.05 m with honest code rows (arc t over 3.29: 2.6 % against 3.9 %). Bar not met; nothing armed. The managing session then ordered the arming at 0.12 m for merge round 13 (commit `30ff90f`, on the author's word only). The 146_cibg contradiction is the phase's: the iono-free float of a low arc, with no slip in the raw data. The narrow-lane float is honest at no arc age before it is held. The armed test's early tail (read 2026-12-05 evening): in the first 15 minutes after a re-seed its stated probability is too small by about 70 times on the field, every wrong pass is one cycle, two wrong runs ripened in 244 starts and both were refused at the narrow-lane step; no remedy key, the test stays as armed. The package rows (read 2026-12-05 night, rows `pkF99`, `pkB99`, `pkO99`; nothing of the package is armed): `min_success_rate` 0.99 with `wl_rounding_alpha` 0.001 brings the first lasting hold 6.5 to 12 minutes sooner on three beds with 0 integers different; `troposphere_q` 2e-8 adds nothing to it and costs settled position at WTZZ on four of five days, so the package splits and only the bar pair goes to the author as the arming question. Correction 2026-12-05 late night: the controls of those rows carry the user's colour state, which no reference file arms; against the reference as armed the bar pair only buys back the colour state's cost in first hold (field paired 0.0 min, bed -3.0 min, placing figures across engines), so the arming question is the package of the colour state with the bar pair, decided by the same-engine rows B17R and B17P.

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

## 2026-12-05: field results (`wlr05`, `wlr12`, `wlc12` against `agu3_r11`, 85 E26 starts)

255 runs, every exit 0 (three batch tickets at priority 05), engine `gnss_processor_wlrt1205.exe`. Reader
`wlr_read.py field`, records `read_field.txt`, `adm_field.csv` and, for the managing session's item of 2026-12-05
(the test at 0.12 m against the test at 0.05 m start by start, the reference row beside them), `side_by_side_field.txt`
and `.csv`, all in `D:\GnssProcessorSupport\gates\user_float_cal\wl_rounding\`.

| row | first lasting hold | t10 | t5 | settled | held share after 60, pooled (`agu3_r11` 89.3 %) | wrong-looking holds (new) |
|---|---|---|---|---|---|---|
| `wlr05` | +0.0 min | +0.0 | +0.0 | +0.00 cm | 86.4 % | 1 (0 new) |
| `wlr12` | -0.5 min | +0.0 | +0.0 | -0.00 cm | 86.8 % | 1 (0 new) |
| `wlc12` | +128.0 min | +0.0 | +8.0 | +0.75 cm | 1.9 % | 0 |

Medians of the per-start differences against `agu3_r11`. The medians of the rows themselves (`agu3_r11`, `wlr05`,
`wlr12`): first lasting hold 49.5, 46.0, 45.0 min; t10 38.0, 38.0, 37.0 min; t5 47.8, 44.5, 46.0 min; settled 2.22,
2.25, 2.37 cm. Spikes after minute 60: 0 in every row. The one wrong-looking hold of `wlr05` and `wlr12` overlaps the
reference's own span; `wlc12` loses the reference's span at 144_wuh2 (minute 72, 7 min, 23 cm). 146_wuh2: no
wrong-looking hold in any row.

The test's run-end line: `wlr05` 184,676 pair-epochs tested, 173,674 admitted (19,964 of them refused by the fixed
rule); `wlr12` 172,270 admitted (56,204 refused by the fixed rule); neither refuses anything the fixed rule admits.
Code-bias key: born 2,619 in every row; returns 48 in `agu3_r11` and `wlc12` (all stream discontinuities), 60 in
`wlr05` and `wlr12` (12 wide-lane contradictions, all at 146_cibg). Arc t of the post-fit SD code rows over 3.29:
`agu3_r11` 3.6 % (RMS t 1.42), `wlr05` 3.9 % (1.46), `wlr12` 2.6 % (1.26), `wlc12` 2.5 % (1.26).

Arcs of admission by the test: `wlr05` 2,098 arcs, 1,026 with the first line refused by the fixed rule (every start);
`wlr12` 2,099 arcs, 1,344 refused by the fixed rule. Contradicted by the phase: 1 in each row, the same pair
(146_cibg G24-G20: the code's -87 at w = -86.79, sigma_w 0.12; the phase holds -86 from tow 193680, a persisted
contradiction every 120 s, 12 returns of the code-bias states; the start's cost 0.0 min and -0.02 cm). Released: 0.
Correction to the reader: its first window for a contradiction ended 30 s after the arc, and a contradiction ripens
120 s after the phase first disagrees; the window now runs to the arc's end + 120 + 60 s, plus a count at any later
time (both 1, the same pair). The bed was re-read with the corrected window: 0 contradicted in either test row, at any later time too, the rest of its reading unchanged. On the field the admitted
integers were compared with the integer `agu3_r11` admits for the same pair at any time: at 143_wtzz, 143_utqi,
145_utqi, 147_wtzz and 143_cibg none differs; at 145_scrz two differ in `wlr05` (G02-G27 -26 against -23, apparently
another arc; G32-G10 0 against -1 at w = -0.329, sigma_w 0.151, P_wrong 5.3e-4) and one in `wlr12` (G02-G27). Not
resolved without truth.

### Bar (the managing session's, 08:07)

1. No new wrong-looking hold: met in both test rows.
2. 0 held epochs wrong on the bed, reference-free: met (section above).
3. Pooled held share after minute 60 within 2 points of `agu3_r11` (89.3 %): **not met**, `wlr05` 86.4 % (-2.9),
   `wlr12` 86.8 % (-2.5).
4. Settled, t10, t5 not worse (median of the per-start differences): met (+0.00 cm, +0.0, +0.0 in both rows).
5. 146_wuh2 without its wrong first fix: met.

### Where the held share goes

The median start does not move; the pooled loss sits in a few starts that hold far less or never:

| start | `agu3_r11` | `wlr05` | `wlr12` | first lasting hold min (r11 / 05 / 12) |
|---|---|---|---|---|
| 143_wtzz | 95.4 % | 0.0 % | 0.0 % | 65.5 / never / never (settled 1.73 / 4.08 / 4.03 cm) |
| 143_utqi | 60.0 % | 0.0 % | 0.0 % | 108.0 / never / never |
| 145_scrz | 53.3 % | 10.0 % | 10.0 % | 103.0 / 168.0 / 168.0 |
| 145_utqi | 28.8 % | 0.0 % | 70.8 % | 110.5 / never / 44.0 |
| 147_wtzz | 95.8 % | 84.2 % | 49.6 % | 65.0 / 79.0 / 120.5 |

against gains elsewhere (145_badg 81.7 to 100 %, 146_badg 88.8 to 100 %, 147_bake 88.3 to 100 %, first lasting hold
16 to 32 min earlier). The mechanism, read from the resolver's log of these starts: with the key on, the code admits
4 to 7 wide lanes at minute 7 (the first epoch after the 10-epoch guard and the 120 s run), where the fixed rule
admits none before minute 10 to 12 and then one. The narrow-lane search takes every admitted pair at once. At
143_wtzz the test rows search 5 to 7 narrow lanes from minute 7, fail the ratio 229 times and the pair test about 100
times (the worst pair's fraction 0.25 to 0.41 cycle) and never fix; the reference searches 1 to 3, fixes 3 pairs at
04:05 and grows the held set (184 successes). 143_utqi: 4 to 6 against 1, ratio failed 319 to 328 times, no fix
against one. The admitted wide-lane integers there equal the reference's. The loss is the all-at-once narrow-lane
set the earlier admissions feed, not a wrong wide lane.

### The test at 0.12 m against the test at 0.05 m

Median of the per-start differences (`wlr12` minus `wlr05`): first lasting hold +0.0 min, t10 +0.0, t5 +0.0, settled
-0.00 cm, held share after 60 +0.0 points; pooled 86.8 % against 86.4 %. Starts with a difference over 5 minutes:
first lasting hold later in 2, earlier in 4; t10 later 2, earlier 9; t5 later 4, earlier 2. Settled worse by over
0.5 cm in 1 start, better in 3; held share after 60 lower by over 5 points in 2 (145_arht 100 to 93.8 %, 147_wtzz
84.2 to 49.6 %), higher in 2 (145_utqi 0 to 70.8 %, 146_chti 71.2 to 77.5 %). Arc t over 3.29: 2.6 % against 3.9 %
(the code-bias state at its measured spread; the reference row 3.6 %). The per-start table is
`side_by_side_field.txt`. On the bed the same pair reads 34,854 against 34,507 held epochs (93.6 % against 92.5 %).

Reading. The test admits only what it should on both beds as far as the bed's truth and the field's phase can tell
(0 wrong first integers on the bed, 1 contradiction in 2,098 field arcs), and at 0.12 m it holds as at 0.05 m with
honest code rows. The field bar fails on item 3 through the narrow-lane step: more wide lanes admitted earlier make
the all-at-once narrow-lane set too large to pass in a few starts. No question goes to the author on this result;
nothing armed.

## 2026-12-05: two loose ends of the field rows (the managing session's order 1)

**145_scrz G32-G10 in `wlr05`: a wrong wide lane admitted by the test.** One continuous arc (resolver log, WLBRANCH
lines): the float reads -0.22 (sigma_w 0.20) at tow 97500, the test admits W0 = 0 at tow 97770 (w -0.329, sigma_w
0.151, P_wrong 5.3e-4, the fixed rule refuses), and the same float then walks to -0.40 (97950), -0.51 (98070), -0.70
(98280, where W0 = -1 is admitted) and -0.83 (sigma_w 0.074, tow 100440, where `agu3_r11` admits -1). The phase never
decides on this pair (phase none throughout). The 0 is admitted for a few epochs and never held: no narrow-lane fix
of the pair in either row. `wlr12` does not admit it (sigma_w larger at 0.12 m). The float moved 0.5 cycle in 40
minutes against a stated sigma of 0.15: the admission rested on an over-confident sigma.

**146_cibg G24-G20, the one phase contradiction of each row: not settled.** The code float stays at -86.77 to -86.79
from tow 192930 to the end of the start (tow 194370, sigma_w 0.10 to 0.07); the test admits -87 at tow 193050; from
tow 193560 the phase holds -86 (r1 against r0) and the persisted contradiction returns the code-bias states 12 times.
No fix of the pair in any row, and no later integer to read: either the phase branch or the code float is wrong by
0.78 cycle (0.67 m on the Melbourne-Wubbena combination).

**The test in its own scale.** The stated wrong-admission probabilities (P_wrong at each arc's first admitted line)
sum to 0.011 over the 2,098 arcs of `wlr05` (30 arcs over 1e-4, largest 7.8e-4) and to 0.060 over the 2,099 arcs of
`wlr12` (172 over 1e-4, largest 9.4e-4). Observed: in `wlr05` one wrong by its own later float (145_scrz, stated
5.3e-4) and the unsettled contradiction (stated 2.0e-13); in `wlr12` the unsettled contradiction alone (stated
1.1e-7). One event against an expectation of 0.011 has a probability of about 1.1 %. The rule's stated level does not
hold in the field's tail: the stated sigma is optimistic there by one to two orders of magnitude, as card RSCBU's
field tail said. The bed (truth, calibrated sigma) shows no such event in 4,862 arcs.

## 2026-12-05: the managing session's ruling of 11:30 (scope of the tail claim, 146_cibg, the float against arc age, standing fractions, the two log keys)

**Scope of the tail claim (the ruling's item 2, appended as worded there).** The statement above that the stated sigma
is optimistic by one to two orders of magnitude is measured for 0.05 m (one wrong admission, 145_scrz, against a
stated sum of 0.011). For 0.12 m the stated sum 0.060 stands against 0 confirmed wrong and one arc, 146_cibg G24-G20,
read below. 145_scrz is closed as read (the ruling's item 1, the managing session's own read of `adm_field.csv`
agreeing); the 0.05 m prior is closed as an arming candidate. The arming at 0.12 m in the GPS-only lineage is commit
`30ff90f` of branch `user/wl-rounding-test-r13-2026-12-05` (rebased from `8b5bd77`, same content), merged only on the
author's word.

**146_cibg G24-G20: the odd side on day 146 is the phase, not a slip and not the admission.** Read in `wlr12`
(resolver log, WLBRANCH and CLFRAC lines) and in the station's RINEX (`data/2026-14{5,6,7}/obs/cibg00idn`, script
`gates/user_float_cal/sr_bar/cibg_phase.py`, record `cibg_phase.txt`):

- The same pass on all three days: G24 rising at 10 to 22 degrees, its arc 187 to 189 epochs old at the admission
  (information 12 zenith-epochs), G20 the reference at 32 to 82 degrees. The admission comes at the same point of the
  pass each day (tow 106920, 193050, 279210).
- The code side is the same on all three days: the filter's wide-lane float N1 - N2 reads 141.189, -86.780 and
  71.208 at the admission (sigma 0.12 to 0.13), +0.19 to +0.22 cycle from the nearest integer, and on day 146 it stays
  at -86.76 to -86.80 for the remaining 22 minutes with no step.
- The iono-free phase differs. On days 145 and 147 its residual for the code's integer is -0.05 and -0.09 before the
  admission, and the narrow-lane fix follows within 2 minutes (N1, N2 to 235, 94 and 183, 112), after which the pair is
  held. On day 146 it prefers the other integer from the first logged epoch: r1 (for -86) from -0.08 to +0.03 against
  r0 (for -87) from 0.44 to 0.50 (sigma_n 0.07), with no step; no narrow-lane fix comes, and the start ends at
  minute 179.5.
- No slip in the raw data. G24 carries one loss-of-lock flag on L1 at 05:00:30 (second of day 18030), 37 minutes
  before the admission. The geometry-free step there is -0.018 m, within its neighbours' -0.011 to -0.019 m of
  ionosphere slew. A one-cycle slip on L1 moves it by 0.19 m, on L2 by 0.24 m, and on both by 0.054 m. The raw
  Melbourne-Wubbena combination has no step: its 10-minute means stay within 0.3 cycle. G20 has no flag and no step.
  The arc was not reset (its age runs on).

So the admission (-87) agrees with the code's standing value of the four clean days; the contradiction comes from the
iono-free float of a low, information-poor arc that had not settled on day 146. Without a truth or a later fix the
integer of day 146 is not established; the arc counts as unsettled, not as a wrong admission.

**The narrow-lane float against the age of its younger arc (the ruling's item 6).** Script
`gates/user_float_cal/sr_bar/age_read.py`, record `read_age.txt`; z = error over sig_k (the searched marginal sigma,
the 0.04 floor included); bed against truth, field against the start's first fix (within 60 minutes, same wide lane).
The float does not become honest with age before it is held. On the bed, epochs before each receiver's first fix,
pivot-relative: RMS z 0.99 at 5 to 10 minutes, 1.25 to 1.40 at 10 to 25, 1.57 at 25 to 30, 1.83 at 30 to 40, 1.97 at
40 to 50, 2.33 at 50 to 60, 2.36 at 60 to 90 and 2.85 beyond 90 minutes (|z| > 3: 0.0, 1.9 to 3.7, 6.8, 11.2, 10.5,
16.0, 19.6 and 30.0 %). The field rows show the same rise (`agu3_r11`: 0.75 at 5 to 10 minutes to 1.74 beyond 90; the
Oregon rows of days 316 and 318 likewise). The young float is honest because its sigma is large (sig_k about 1
cycle); as the sigma shrinks to 0.1 to 0.3 cycle the error does not shrink with it. The old bins are weighted towards
the starts that stay unfixed, so the rise is in part selection, but no bin from any age onward meets RMS z <= 1.1 and
|z| > 3 <= 1 %. By the younger arc's information (sin^2 of elevation, zenith-epochs), on the bed only above 160 for
all epochs and above 80 at success-rate refusals.

At the failing epochs of the five losing starts, the pairs the test added (in the row's set, absent from
`agu3_r11`'s set at the same epoch) are younger and carry less information than the reference's pairs: median age 25
to 48 minutes against 31 to 77, information 8 to 25 against 18 to 66, sig_k 0.17 to 0.58 against 0.12 to 0.46 (`wlr12`;
`wlr05` alike). Against the reference's later fix they read RMS z 1.8 to 3.7 with |z| > 3 in 0 to 57 % (145_scrz 57 %,
143_utqi 46 %). The fixed wide-lane rule acted as a filter on low-information pairs, but not as an age filter in the
sense asked: there is no age past which the float is honest, so no age condition separates good pairs from bad ones.
The existing key that conditions entry to the narrow-lane set while the wide lane stands is
`estimation.ambiguity_resolution.min_arc_info` (both arcs of a candidate, both signals, accumulated sin^2 of
elevation; 0 = off, off in the reference; it has no ledger row). A value of about 30 would sit between the added
pairs' median information and the reference pairs'. It acts as a composition filter like the fixed rule, not as an
honesty bar, and its cost to early fixing is unmeasured.

**Standing wide-lane fractions (the ruling's item 3).** Script `gates/user_float_cal/sr_bar/standing_read.py`, records
`read_standing.txt`, `standing_groups.csv`, `standing_sat.csv`; `wlr12`, first admission per pair and day. Of 364
(station, pair) groups seen on three or more days, 29 stand (|mean| > 0.12 cycle, day-to-day spread < 0.06) against
1.3 by chance (most 5 in 200 draws) for a zero-mean float at the stated sigma. The managing session's census reads 34
against 2.2; the definitions differ slightly (stpm G04-G28, -0.310 with a spread of 0.066, falls just outside the
spread bar here).

- Per satellite: a least-squares split per station (f = s(i) - s(ref), minimum norm; each of the five stations
  examined uses two to four references, so the satellites are separable up to one common constant). The large terms
  are single-station: G09 -0.28 at STPM (median over 10 stations +0.002), G29 +0.25 at BADG (median 0.000), G27
  +0.21 at STPM, G30 -0.13 at ARHT (median -0.006). No satellite is large at more than three of its stations
  (G24 +0.11 to +0.18 at three of seven; G06 -0.13 at two of seven, median -0.088). So the standing part belongs to the
  receiver-satellite pair, not to the product. At ARHT the offset of every pair against G30 is shared: about -0.13
  from G30 and +0.07 to +0.10 from the other satellites.
- Hardware constant or the same pass's multipath: not separable from these rows. Each day's first admission falls at
  the same geometry (the pass repeats four minutes earlier), and the float is an arc average. A hardware receiver-
  satellite bias would be shared by stations of the same receiver type for the same satellite, and none is seen.
  A site-specific term that repeats each day is the pattern of multipath. Either way it is what the receiver-satellite
  code-bias state cannot remove: a constant code bias is inseparable from the wide-lane ambiguity, and the prior only
  widens the stated sigma (0.31 cycle is 0.27 m of narrow-lane code against the 0.12 m prior).
- Beyond 0.25 cycle: 5 of 364 groups (STPM G04-G28 -0.310, STPM G09-G26 -0.283, ARHT G23-G30 +0.280, BADG G29-G11
  +0.275, ARHT G20-G30 +0.252). A wrong admission needs the float within the test's boundary of the wrong integer, i.e.
  a fraction of at least 1 - b(sigma) = 0.615 to 0.714 from the right one: a margin of 0.31 to 0.46 cycle. With each
  group's own day-to-day spread (0.024 to 0.066) the chance per day is 1.6e-6 for STPM G04-G28 and below 1e-26 for
  the others. If the day-to-day value moved as the stated sigma allows (0.13 to 0.18), it would be 4e-3 to 9e-3 per
  day. Only admitted days are seen (a day the test refused is absent), so the spreads are lower bounds.
- Carrying the value: a station with history could carry each satellite's standing term from the day before as a
  prior, with the day-to-day spread measured here as its sigma (no proposal).

**The two log keys.** The logging arm on the engines of record (the existing keys `log_search_candidates` and
`log_search_spectrum`; bed first) is under way; its readings are appended when graded. The new key
`estimation.ambiguity_resolution.log_search_covariance` (one NLCOV line per narrow-lane search: the pairs, their floats
and the upper triangle of the searched covariance, floored and formal; default off, log only) is commit `808eaa5` on
branch `user/wl-rounding-test-r13-2026-12-05`, for the round-13 engine. It is not compiled on this branch; the
integration build compiles it and runs its unit file.

## 2026-12-05: the logging arm and the min_arc_info rows (items 4 and 3 of the ruling of 11:30)

**The logging arm.** 83 runs, each a copy of a run of record with only `log_search_candidates` and
`log_search_spectrum` set, on that run's own engine (`m1205r10` for `agu3_r11b`, `agu3_r11` and `oiR0`; `wlrt1205` for
`wlr05` and `wlr12`). Identity: every output file equal to the record's, apart from the run folder's name, the
config path's separator and wall times; the resolver logs equal once the NLCAND and SEARCHSPECTRUM lines are removed.
Bed 61 of 61, the rest 22 of 22 (`sr_bar/identity_bed.jsonl`, `identity_rest.jsonl`; readers `sr_bar/lg.py`,
`lgread.py`; outputs `read_lg_bed.txt`, `lg_bed_samples.csv`, `read_lg_rest.txt`, `read_lg_rest_anytime.txt`).

(a) Bed, the search's own candidate at success-rate refusals, reference-free against truth (one sample per receiver
and set of searched pairs; wrong when any of its epochs' candidates is wrong):

| P_s band | samples (receivers) | epochs | wrong samples | stated failures |
|---|---|---|---|---|
| 0.99 to 0.995 | 35 (27) | 136 | 0 | 0.249 |
| 0.995 to 0.998 | 37 (25) | 200 | 0 | 0.118 |
| 0.998 to 0.999 | 33 (28) | 164 | 0 | 0.047 |
| below 0.99 | 172 (60) | 711 | 61 (155 epochs) | 92.5 |

The pre-stated condition for lowering the bar to 0.998 (0 wrong in that band) is met. The band holds 33 samples, so
0 wrong bounds the true rate only below about 9 % (95 %); the stated failures expected there are 0.05. Below 0.99
the stated failures (92.5) exceed the wrong count (61): the success rate is pessimistic on the simulator.

(b) The seven Oregon starts (day 316), success-rate refusals at P_s 0.99 or more (56 to 105 a start): one
decorrelated direction carries the shortfall. Its share of the summed failure 1 - erf(1 / (2 sqrt(2 d))) has a
median of 0.96, 0.83, 0.98, 1.00, 0.99, 0.98 and 0.97 by start, over 0.8 in 72 to 95 % of the epochs; the searched set
is four or five pairs. The pair whose marginal variance is nearest that direction's (within 25 % at 0 to 76 % of the
epochs) is about 70 min old (median 68 to 81 min): the weak direction is a combination, not a young pair.

(c) The five losing starts, at the failing epochs before each row's first fix, the full set's candidate against
`agu3_r11`'s fixed integers with the same wide lane (here at any time; with a later fix only, the same verdicts and
more epochs ungraded):

| start | lg05: right (ratio, pair) / wrong | lg12: right (ratio, pair) / wrong | ungraded (lg05, lg12) |
|---|---|---|---|
| 143_wtzz | 114, 109 / 0 | 114, 109 / 0 | 115, 115 |
| 143_utqi | 92, 0 / 0 | 92, 0 / 0 | 242, 242 |
| 145_scrz | 96, 57 / 0 | 95, 58 / 0 | 162, 162 |
| 145_utqi | 112, 0 / 23 (reference pairs only, G31-G04) | 0, 0 / 0 | 194, 54 |
| 147_wtzz | 109, 15 / 19 (9 added only, 10 both) | 126, 75 / 25 (10 added only, 15 both) | 0, 0 |

At four starts the full set's candidate is right in every graded epoch and is refused only by the ratio or the pair
test; the test's added pairs are not wrong there. At 147_wtzz the wrong candidates are all pairs against G25 (G28,
G11, G12 against G25), in added and reference pairs alike: a G25 difference, not the added pairs as such.

**min_arc_info: a composition filter, not an honesty bar.** The key holds a pair out of the narrow-lane set while
either arc carries less than the stated sin^2-weighted information. It chooses which pairs are searched. It does not
make the float's stated sigma honest. Rows: copies of `wlr12` with only `estimation.ambiguity_resolution.min_arc_info`
set (engine `wlrt1205`; `sr_bar/mai.py`, `mai_read.py`, `read_mai_five.txt`, `read_mai_all_45.txt`).

- Five losing starts, values 20, 30 and 45: 20 and 30 recover none (145_utqi loses its hold, as in `wlr05`), 45
  recovers 145_scrz (first hold 70.0 min against 168.0 in `wlr12` and 103.0 in `agu3_r11`) and keeps a hold at
  145_utqi (100.5 min against 44.0 in `wlr12`) and 147_wtzz (79.0 against 120.5); 143_wtzz and 143_utqi get no hold under any value. The gate acted in 5 of 5 runs at every value; the
  covariance scan finds no signature.
- 45 on the 85 starts against `wlr12`: first lasting hold +9.5 min (median of starts; later at 65, earlier at 12),
  t5 +6.0 min (later at 45, earlier at 10), settled +0.14 cm, pooled held share after minute 60 86.0 % against
  86.8 % (`agu3_r11` 89.3 %). Two new wrong-looking holds, both at 146_utqi (from minute 101 for 7 min and from
  minute 113 for 36 min, 24 and 25 cm), where neither control holds. 146_utqi and 146_pohn (also held only under 45,
  clean) are two of the record's three damaged starts of partial fixing. The gate acted in 85 of 85 runs.
- Verdict against the pre-stated condition (an earlier first hold without the five lost starts): not met at any value.
  The filter delays first holds broadly and admits a wrong-looking hold at a damaged start. Nothing goes to the author
  from these rows; the ledger row stays UNVALIDATED with this measurement.

**The subset rule** (item 7): design text in card [NLS](NLS-USER-NARROW-LANE-SUBSET-DETACHED.md), written after
reading (a). No code.

## 2026-12-05: SCRZ G08-G10, a steady wide-lane offset (the managing session's ruling on the success-rate rows, item 4)

At SCRZ (LEICA GR10 4.12, LEIAR10, the receiver of 145_scrz) the float wide lane of G08-G10 sits 0.75 to 0.84 cycle from the integer `cmbA` later holds on days 143, 146 and 147 (w 142.247, -21.757, -26.844 against 143, -21, -26) at a stated sigma of 0.20 to 0.23, and the looser levels of `srA99` and `srA995` admitted it one cycle off at p_wrong 1.8e-3 to 3.3e-3 (`sr_bar/wl_loose.txt`).
The level 1e-3 only keeps that pair out; the cause is a steady wide-lane bias at that receiver, not the level, and it is recorded here as a separate finding, not worked now.

## 2026-12-05: the rounding test admits a low, setting pair after a re-seed (bed row `hqS`, receiver s14)

On the bed row `hqS` (`agu3_r13b` plus the user colour state at 4.9 mm, 300 s, floor 20 deg; engine m1205r13), receiver
S14000SIM re-seeds every ambiguity at tow 267720, when the unrecorded-satellite rule prunes the states over a
correction gap (tow 267570 to 267690). The pair G11-G05 (G11 setting, elevation 38.7 deg at the re-seed, 20.3 deg at
its narrow-lane fix at tow 271470) has its float wide lane at -113.98 with a stated sigma that falls to 0.140 cycle
and never below 0.1398. The rounding test admits its nearest integer, -114, from tow 268050 (5.5 minutes after the
re-seed) and keeps it at every epoch up to the fix (115 of 128 pair-epochs ripe). The earlier rule
(|d| + 3 sigma_w <= 0.40) refuses it at all 128 pair-epochs, since 3 x 0.14 = 0.42. The wide lane is right, and the
narrow-lane fix of the set that contains G11 is right under the corrected wind-up truth key (all 974 hold decisions of
`hqS` right, reference-free). Under the earlier rule G11 would not have entered the narrow-lane set at this time:
the test brings in a low pair the fixed cap never admitted, and here that admission was right and used.
(`gates/user_float_cal/sr_bar/s14_wl.py`, `s14_wl_hqS_s14.txt`. The reading first called this fix wrong; that was the
old truth key, which re-took the wind-up at the 180 s gap where the engine's accumulation runs through.)

## 2026-12-05: the early tail of the armed wide-lane test (near-miss census, its cause, the remedies weighed, the harm path)

The managing session's orders of the evening of 2026-12-05, read from the files of the round 15 rows (engine
m1205r15; field `cmbC15`, `fb995`, `fb99`, 85 E26 starts; Oregon `pcCo`, 98 starts; bed `hqS15`, 61 receivers). No run
was made for this section. Readers and records in `D:\GnssProcessorSupport\gates\user_float_cal\sr_bar\`:
`wl_nearmiss.py` (`wl_nearmiss.txt`), `wl_case.py` (`wl_case.txt`), `wl_honesty.py` (`wl_honesty_<bed>.txt`),
`wl_sigma_report.txt`, `wl_persist_bound.py`, `wl_age_gate.py` (`wl_age_gate.txt`), `wl_harm_path.txt`.

**The test's probability.** p_wrong (FixingGateForms.cpp, `wlRoundingFailureProbability`) is the posterior weight of
the neighbouring integers on the lattice under a flat prior, from the fraction d = w - round(w) and the filter's
accumulated float sigma_w: s = sum over k >= 1 of exp(-(k^2 - 2kd) / 2 sigma^2) + exp(-(k^2 + 2kd) / 2 sigma^2),
p = s / (1 + s). At sigma 0.2 the level 1e-3 admits any |d| under about 0.2.

**Near-miss census** (passing runs: p_wrong <= 1e-3, one integer, gaps of 120 s or less; a near miss is a run at an
integer other than the wide lane held later on the same segment). Two runs ripened at a wrong integer, both present in
`cmbC15` as in the success-rate rows: 143_scrz G02-G27 (120 s, admitted one epoch) and 147_utqi G31-G04 (570 s,
admitted 7.5 minutes). Neither became a held integer.

**Cause: an optimistic sigma, not an unflagged slip.** In all three long cases (the two above and 143_scrz G08-G10,
90 s) the raw single-difference Melbourne-Wubbena series of the user's RINEX, which has no memory, shows an excursion
of the code that returns (multipath at 21 to 27 deg; a 10-minute excursion under strong ionospheric activity at
UTQI), not a lasting step. The filter's phase innovations exclude any one-cycle wide-lane change on those arcs: their
ionosphere-free part stays at or under 2.3 to 4.0 cm, against at least 5.1 cm for the least visible change (the
(-4,-5) family, which moves the geometry-free phase 46 cm; the (4,3) and (5,4) families move the ionosphere-free phase
0.8 to 0.9 m). Each run was read 3 to 5 minutes after a re-seed, where the float is a mean of 6 to 9 epochs of one
correlated excursion and the stated sigma counts them as independent. At UTQI the MW detector's flag at 273000 opened
the excursion and re-seeded the float onto it.

**Honesty of sigma_w** (z = (w - N) / sigma_w over float pair-epochs; N held later, the truth on the bed). The rms of z
is 0.96 on the field (0.93 in the first 5 minutes), 0.53 on Oregon, 0.85 on the bed: the failure is in the tail of the
first minutes, not the rms. On the field |z| over 4 is 0.43 % of the first 5 minutes (about 70 times the Gaussian).
Read in `fb99`, which holds the UTQI segment: 33 wrong passing pair-epochs among 27,645 against 0.48 promised by the
stated p_wrong (0 to 5 minutes 13, 5 to 10 minutes 12, 10 to 15 minutes 8), none after 15 minutes. Oregon: 3 against
0.62. Bed: 0 against 0.05; the simulated code is white and its tails are empty.

**Remedies weighed, none pursued.** A longer persistence (`wl_branch_persist_s` 600 or 900 s) delays every admission
by 8 or 13 minutes and removes the UTQI run by one epoch (570 s). A gate on minutes since the re-seed leaves about
45 % of admissions untouched but delays the early ones, every satellite at the run start among them, by about the
gate, and removes the UTQI run only from 12 minutes, by 1.5 minutes. No key gates the wide-lane test by minutes since
a re-seed; the nearest, `min_arc_info`, keeps a young pair out of the narrow-lane candidates. The rows `fbW600` and
`fbW900` were made and withdrawn unrun.

**The harm path.** Every wrong passing pair-epoch is one cycle off: 0 of two or more among 101,193 passing pair-epochs
on three beds (field `cmbC15` and `fb99`, Oregon `pcCo`, bed `hqS15`). The two admitted runs were refused at the
narrow-lane step. At 143_scrz the narrow-lane float of G02-G27 sat at -19.508 under the wrong wide lane (-34) and at
-22.948 under the right one (-33) seven minutes later: the 3.53-cycle move of the ionosphere-free row less the
float's drift, a fraction of 0.49. The five-pair search failed its ratio test (1.07); the four held pairs stayed held,
and one epoch passed without a new fix. At 147_utqi the narrow-lane float itself carried 0.5 to 0.6 cycle sigma on an
8-minute arc and its fraction was 0.16 to 0.45, which hides the offset; every search failed its ratio test (1.12 to
1.37), as it did before the admission, and the station's first hold came at 277380. A one-cycle admission reveals
itself at the narrow-lane step when the narrow-lane float is precise; when the float is young, the defence is the
ratio and success-rate tests, not the fraction. A two-cycle error would move N1 by 7.06 cycles (fraction 0.06) and
pass a fraction test; none passed.

**Ruling (the managing session).** The armed test stays as armed, and the early tail is recorded as a known property
with the counts above. The structural remedy, an effective sample count of the code in sigma_w, stays on the later
list; nothing goes to the author as a question.

**Two corrections to the evening's first reports.** (1) A re-seed without an "ambiguities reset" line in the log (a
loss of lock, an MW detector flag) shows only as a rise of the float sigma; counted with those, the three runs began
3.0, 4.0 and 4.0 minutes after their re-seeds (first reported 9.5, 54.0 and 4.0). (2) The count of wrong passing
pair-epochs in `cmbC15` (12) covers four runs, not five, and "none after minute 10" held for `cmbC15` only: that row
never holds the UTQI segment, so the run had no reference there; read in `fb99` the last wrong passing epoch is at 13.5
minutes since the re-seed.

## 2026-12-05: the package rows (`pkF99`, `pkB99`, `pkO99`) and the split ruling

The managing session's order of the night of 2026-12-05: one row per bed with everything the colour-state question
would arm, read against that bed's control. Each arm is the control's `arm.json` with exactly three keys set:
`filter.process_noise.troposphere_q` 1e-9 to 2e-8, `estimation.ambiguity_resolution.wl_rounding_alpha` 0.001 and
`estimation.ambiguity_resolution.min_success_rate` 0.99, the value named by the managing session after the Oregon bar
rows. The key differences were checked on every arm (`pkg_keydiff.txt`). Rows: field `pkF99` against `cmbC15` (85 E26
starts), bed `pkB99` against `hqS15` (61 receivers), Oregon `pkO99` against `pcCo` (98 starts). Engine m1205r15, 244
of 244 runs exit 0; the `pk*995` arms were made and stay unrun. Makers, readers and logs in
`D:\GnssProcessorSupport\gates\user_float_cal\sr_bar\`: `pkg_rows.py`, `pkg_read.sh`, `pkg_read_*.log`,
`wtzz_q_table.py` (`wtzz_q_table.txt`).

**Before the package: the success-rate bar rows.** On Oregon (`pcCo995`, `pcCo99` against `pcCo`, 98 starts), 0
integers differ frame-free in 47,286 epoch-signals, and `pcCoA` equals `pcCo` byte for byte at the 14 starts of hour
18. The first lasting hold comes 4.5 and 6.75 minutes sooner (75 starts sooner, 0 later), with no start settled worse
by 0.5 cm. With the field rows (0 integers different) and the bed rows (0 held epochs wrong reference-free), no bed
separates 0.995 from 0.99 on integers, and 0.99 gains more on each.

**The package against the controls** (this session's read; integers frame-free where both rows hold):

| | field `pkF99` | bed `pkB99` | Oregon `pkO99` |
|---|---|---|---|
| integers different | 0 in 37,970 epoch-signals | 0 wrong reference-free in 36,612 held epochs | 0 in 47,090 epoch-signals |
| first lasting hold, paired median | -6.5 min (67 sooner, 5 later) | -12.0 min (58 sooner, 0 later) | -6.5 min (80 sooner, 10 later) |
| settled, paired median | +0.02 cm | -0.22 cm | +0.06 cm |
| starts worse / better by 0.5 cm | 9 / 12 | 0 / 14 | 7 / 8 |
| hold share from minute 60, mean | 87.5 to 89.6 % | 93.3 to 97.9 % | 92.0 to 93.4 % |
| rejoin after a re-seed, run start | -6.0 min (12 later, 334 sooner) | -10.0 min (0 later, 265 sooner) | -5.0 min (28 later, 362 sooner) |
| rejoin after a re-seed, mid-run | 0.0 min | 0.0 min | 0.0 min |

Starts worse by 0.5 cm or more. Field: 143_cibg 2.88 to 3.79, 143_wtzz 3.93 to 5.41, 144_scrz 7.21 to 8.33, 144_wtzz
5.62 to 6.19, 145_wtzz 3.91 to 5.74, 146_pohn 10.16 to 10.98, 146_wtzz 3.15 to 6.17, 147_cedu 1.95 to 2.58, 147_pohn
9.53 to 11.80 cm. Oregon: 316_09_mcso 1.32 to 1.88, 316_15_ukia 0.96 to 1.51, 316_21_oakr 1.54 to 2.06, 318_06_tdls
1.58 to 2.25, 318_09_oakr 2.56 to 5.58, 318_12_mcso 1.84 to 2.38, 318_18_ukia 1.39 to 12.50 cm (first lasting hold 96.5
to 123.0 min). Bed: none; the largest are s36 3.22 to 3.61, s29 2.82 to 3.05, s42 2.71 to 2.93 cm. No start loses a
lasting hold; one Oregon start gains one (318_18_mcso, 174.0 to 86.0 min, 10.73 to 1.67 cm). The bed's wet delay
against truth at 110 to 120 minutes: rms z 1.26 (`hqS15` 2.43, `hqSq2` 1.24), share over 2 0.12, error 8.8 mm, stated
sd 6.8 mm.

**The package against its parts** (does the wet-delay noise key add to the bar pair?):

- `pkF99` against `fb99`: 0 integers different in 41,138; first lasting hold 0.0 min (5 sooner, 37 later); settled
  +0.04 cm, 10 starts worse by 0.5 cm (the nine above and 146_dav1 1.47 to 2.00 cm).
- `pkO99` against `pcCo99`: 0 in 49,828; first lasting hold 0.0 min (6 sooner, 35 later); settled +0.07 cm, 7 worse
  by 0.5 cm.
- `pkB99` against `bb99`: first lasting hold 0.0 min (5 sooner, 27 later); settled -0.12 cm, 1 worse by 0.5 cm (s36
  2.98 to 3.61 cm). Against `hqSq2`: first lasting hold -13.5 min (57 sooner, 0 later), settled -0.03 cm.

The bar pair's gain survives in the package unchanged; the wet-delay noise key adds nothing to the first hold and
carries the position losses of the observed beds, where every integer is the same.

**Where the wet-delay noise key loses on the field** (fb99 to pkF99, 85 starts, by two properties of the start in
fb99 after minute 60):

| class | starts | settled change, median | worse by 0.5 cm | better by 0.5 cm |
|---|---|---|---|---|
| median held satellites 0 to 4 | 13 | +0.14 cm | 2 | 0 |
| median held satellites 5 to 6 | 58 | +0.09 cm | 7 | 9 |
| median held satellites 7 to 8 | 14 | -0.10 cm | 1 | 1 |
| hold share under 80 % | 16 | +0.15 cm (mean +0.56) | 6 | 2 |
| hold share 80 to under 100 % | 6 | +0.05 cm | 0 | 1 |
| hold share 100 % | 63 | +0.01 cm | 4 | 7 |

The loss gathers in starts that hold only part of the time after minute 60 (6 of the 16 under 80 %, among them WTZZ on
days 143 to 146 at a share of 62 to 70 % with a median of 5 held satellites), but it is not confined to them: four
starts held throughout (143_cibg, 144_scrz, 146_dav1, 147_cedu) are worse by 0.5 to 1.1 cm. The count of held
satellites separates less (Spearman -0.11; hold share -0.16). No rule is built from this table.

**The managing session's re-count** (its own tools, marked as such): field first lasting hold 55.0 to 46.5 min, paired
-6.5, integers 0 different in 253,087 satellite-epoch-signals, settled pooled 2.12 to 2.00 cm, 9 worse and 12 better at
the 0.5 cm bar; WTZZ settled 3.93 to 5.41, 5.62 to 6.19, 3.91 to 5.74, 3.15 to 6.17, 5.88 to 5.18 cm on days 143 to 147,
hold share from minute 60 67.9 to 49.6 % (145) and 62.1 to 52.9 % (146), Up scatter after minute 60 from 3.1 to 3.6 cm
up to 4.5 to 5.1 cm on days 143, 145 and 146. Bed: settled 2.51 to 2.27 cm, paired -0.22 (45 smaller, 16 larger),
integers 0 different in 469,750; wet-delay rms z at 110 to 120 min `hqS15` 2.41, `bb99` 2.47, `hqSq2` 1.23, `pkB99`
1.25. Oregon: first lasting hold 50.5 to 42.2 min, paired -6.5 (79 sooner, 10 later), integers 0 different in 286,832.
Where the figures differ: Oregon 79 against 80 starts sooner (98 finite pairs in this read); the bed's median settled
2.26 against 2.27 cm; the wet-delay rms z 2.43 and 1.26 here over 60 receivers without SZZ, 2.41 and 1.25 there.

**The managing session's ruling:** "the package splits. The bar pair (`min_success_rate` 0.99 with
`wl_rounding_alpha` 0.001, on the colour state as it is armed) goes to the author as the arming question: three beds,
6.5 to 12 min, 0 integers different, 0 wrong on the bed. `troposphere_q` 2e-8 does NOT go with it: it makes the bed's
wet-delay sigma honest and moves no median, but WTZZ is worse on four of five days and loses hold share on two. It stays
a test key; the author hears both halves." Nothing is armed.

## 2026-12-05 late night: correction of the ruling (the managing session), the controls carry the user's colour state

The managing session's correction of its own ruling quoted in the package section above. That ruling sends the bar
pair to the author "on the colour state as it is armed". The user's colour state is NOT armed in any reference file:
`estimation.phase_colour_state` is absent from every generated golden file of `int/2026-12-01` (only
`network.phase_colour_state`, the producer's key, is true there) and from the reference-made arm
`_rap_sy1_agu3_r13_143_arht` (checked by this session). The controls of the bar and package rows are colour-state rows:
`cmbC15` (field) and `hqS15` (bed) are the reference-made arms `agu3_r13` and `agu3_r13b` with
`estimation.phase_colour_state` true, `network.phase_colour_sigma_zen_m`, `network.phase_colour_tau_s`,
`network.phase_colour_elev_floor_deg` and two logging keys added (their `rapid.json`), and `pcCo` (Oregon) is a
colour-state row by the managing session's account. The gains of the bar rows (6.5 to 13 minutes of first lasting hold)
are therefore measured against a control that is itself behind the reference as armed.

**The managing session's re-count against the reference-made rows** (its own tools, marked as such). The rows' engines
differ by merge rounds 13 to 15, so these figures place the package and do not decide it.

| | reference as armed | colour state alone | colour state with the bar pair |
|---|---|---|---|
| field, row | `sy1_agu3_r13` | `cmbC15` | `fb99` |
| field, first lasting hold, median | 45.0 min | 55.0 min (paired +8.5; 63 later, 14 sooner) | 46.0 min (paired 0.0; 38 sooner, 37 later) |
| bed, row | `sy1_agu3_r13b` | `hqS15` | `bb99` |
| bed, first lasting hold, median | 65.0 min | 71.0 min (paired +8.5) | 56.0 min (paired -3.0; 44 sooner, 14 later) |

- Field, the colour state with the bar pair against the reference as armed: settled 2.37 cm in the reference, paired
  -0.36 cm (59 starts smaller, 26 larger); four lasting holds gained (143_utqi, 143_wtzz, 145_scrz, 146_utqi), one lost
  (144_utqi); integers 0 different in 250,191 satellite-epoch-signals.
- Bed, the same comparison: the reference holds 34,854 epochs with 0 wrong reference-free; settled paired -0.28 cm (48
  smaller, 13 larger); integers 0 different in 469,912.
- Oregon: no clean reference-made row was identified. The rows without a user colour state (`pcXk`, `pcX0o`) read a
  first lasting hold of 43.2 min, `pcCo` 50.5 min, `pcCo99` 41.8 min.

**The ruling as corrected** (the managing session): the arming question for the author is the PACKAGE: the user's
colour state at the bed's dose with `min_success_rate` 0.99 and `wl_rounding_alpha` 0.001, against the reference as it
stands. The bar pair is what buys back the colour state's cost in first lasting hold; the package's own gain is the
honest float and the settled error. `troposphere_q` 2e-8 stays out, as ruled above. The clean same-engine pair (rows
`B17R` and `B17P` on m1205r17, three beds) is being run by the gps-reference worker and decides the figures; the figures
of this section are placing figures only. Nothing is armed.

## 2026-12-06: the signal pairs the test applies to (key, code and unit cases; no run)

**Why.** On the GPS and Galileo rows the test held five Galileo satellites on a wrong wide lane (row GS4), the fixed rule
none (GS3w). The Galileo E1/E5a phase cannot undo such a hold: neighbouring wide lanes leave nearly the same fraction.

**Form.** `estimation.ambiguity_resolution.wl_rounding_scope`: `all` (default) or `phase_decidable`, the test only where
half the gap between those fractions, 0.5 |s - round(s)| with s = f2 / (f1 - f2), exceeds 3 x `nl_sigma_floor_cyc`
(`wlPhaseDecidable`). At the floor of 0.04: GPS L1/L2 0.235 in, Galileo E1/E5a 0.026 out. The other pairs keep the fixed
rule.

**The 0.12 m prior and Galileo: nothing.** The code-bias state is GPS only. Never-fixing rows at 0.12 and 0.05 m (GS4nf,
GS4wnf, 85 starts): Galileo's stated sigma ratio 1.0000 (largest 1.0063), GPS 1.95, where the fixed rule then admits 547
of 184,678 GPS pair-epochs against 142,051 (`gates/small_call_scope_2026-12-06/rscb_prior.txt`).

**Unit cases.** `tests/test_ar_wl_rounding_scope.cpp`, suites `ArWlRoundingScope*` (19).
