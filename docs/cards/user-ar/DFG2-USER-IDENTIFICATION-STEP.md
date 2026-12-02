# DFG2: the identification step ahead of the user's post-fit reset (continuation of card DFG)

**STATUS**

- **id:** DFG2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [DFG](DFG-USER-FIXING-GATES-DATA-DRIVEN.md) at the 60 KB bar. Key
  `estimation.innovation_identification` (default off): when the post-fit test acts on a phase row, the reset goes to
  the satellite the innovations name, if it stands clear by the conditional chi-square step of DIA; otherwise today's
  worst-row rule acts. Short checks 2026-12-02: identity met; WUH2 days 146 and 147 met (day 147: G09 reset at
  05:10:00, not G06, G11 and G25); the 34 receivers met; the simulator bar missed by the letter (it asked for
  detection). Sent to the integration session. Gates 4 and 5 (item G2), measure only, four follow-ups for the
  author: the pair form alone carries the gain on the adopted lineage (settled 3.29 to 2.34 cm, hold share 43.9 to
  66.9 %); both forms together break WUH2 day 146 (52.8 cm, wrong holds from a search at sigmas of a third of a
  cycle); the in-run scale changes none of the bad decisions. Not sent. The discrimination condition (the ring fix's log-odds
  beside the fit), replayed: refuses WUH2 146's decision, not SCRZ 145, BAKE 147 or POHN 146; not built.
- **dates in the text:** 2026-12-02 (short checks; moved here from card DFG; the managing session's ruling on the
  simulator bar; gates 4 and 5, four follow-ups; the discrimination replay)
- **knobs / posture:** `estimation.innovation_identification` (ledger UNVALIDATED, default off); measure-only
  `estimation.log_innovation_test`.
- **code:** branch `user/fixing-gates-2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/dfg`), commits
  `dc4a8ad` (the step), `eebf33d` (the run-end line in `rt_engine.log`); engines `gnss_processor_dfg1202e.exe`
  (sha256[:16] 886ac0aae195bcac) and `gnss_processor_dfg1202f.exe` (5c0e644f23916eb9).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_dfg4_*`, `_rap_dfg4j_*`, `_rap_dfg4k_*` against G3's starts
  `_rap_dfg3_x_*` and the simulator slip arms `_rap_dfg5_s_*`; tools and tables in `runs_gps/_user/dfg/`.
- **source:** the managing session (`local_b007c645`), overnight order of 2026-12-01 on the author's "Proceed with
  fixes and adoption for any bugs found", after card DFG section 12.

**Outcome.** The identification fixes the field defect of card DFG section 11: on WUH2 day 147 the slipped G09 is
reset at 05:10:00 instead of three good satellites, the holds stay on and the largest error after the slip falls from
1.96 m to 0.53 m. Of the 34 receivers of days 146 and 147, three change and none is worse by 0.3 cm; every action
there went to a satellite that stood clear. On the simulator the key never acts, because the post-fit test never
acts on the injected slips: the user misses them entirely (40 to 275 wrong held link-epochs per arm), a detection gap
that waits for a noise model true on the field.

> Section 14 below was written in card DFG on 2026-12-02 and moved here byte for byte the same day. Results are
> appended TO THIS FILE, below the text, under dated headings.

---

## 14. The identification step ahead of the post-fit reset: short checks (2026-12-02)

Key `estimation.innovation_identification` (commits dc4a8ad, eebf33d; `filter/InnovationIdentification.hpp`). The
post-fit test keeps deciding when to act. When it acts on a phase row, the reset goes to the satellite with the
largest innovation slip statistic T_s, provided that satellite stands clear; otherwise today's worst-row rule acts.
**"Clear" is the conditional step of DIA, with no ratio and no fitted number:** T_A exceeds its chi-square point
chi2_{1-alpha_0}(q_A), and with A's slip in the model no other satellite's added statistic T_{B|A} = T_{AB} - T_A
exceeds chi2_{1-alpha_0}(q_B), where alpha_0 = 0.001 / (number of satellites). Today's rule also acts when the named
satellite is the pivot, when its slip estimate is under the quarter-cycle floor on every signal, or when the epoch's
identity has already been used once. Both branches are counted on the run-end line (`rt_engine.log`,
"Innovation identification: ..."; printed by the real-time engine since eebf33d). Engines
`gnss_processor_dfg1202e.exe` (sha256[:16] 886ac0aae195bcac) for the checks and `gnss_processor_dfg1202f.exe`
(5c0e644f23916eb9, with the run-end line) for the confirmation starts. Arms: G3's starts (section 13) with only this
key changed; priority 3; tools `_user/dfg/make_g4.py`, `grade_dfg.py`, `grade_slip.py`.

- **Identity, key off** (`dfg4_id_{147_wuh2,146_chti,147_cibg}` against G3's starts on G3's engine): every file
  identical, stdout included. With dfg1202f (`dfg4k_*` against `dfg4_*`): every trace identical; the logs add the
  run-end line only.
- **The six simulator slip arms** (`dfg4_s_{g24,g12}_{11,34,45}` against `dfg5_s_*`): the identification names the
  slipped satellite at 04:30:00 in all six and stands clear in five (G24 (3,4): T 12.2 under its point 18.0; runner-up
  conditionals 1.9 to 2.6 against 18.0). **But the post-fit test never acts in these arms** (no row reaches its gate
  of 6; section 5.7 (ii)), so the key never acts there either: outputs equal to the base, wrong holds unchanged (40,
  40, 40 on G24; 224, 224, 275 on the pivot), and no reset at 04:30:00. The order's bar, 0 wrong holds and the slipped
  satellite reset at its epoch, is **not met, and it cannot be met by an identification-only form**: these slips go
  undetected rather than misidentified. Meeting it needs a trigger, a detection test (section 12; the finding below).
- **WUH2 day 147** (`dfg4_x_147_wuh2`; the reruns `dfg4j_*` with the filter log on): at 05:10:00 the key resets G09,
  the satellite that slipped (T 878.4, point 18.4; runner-up G11 at 1.1), instead of G06, G11 and G25. The holds stay
  on after 05:10 (100 % of epochs against 87 %; G3's start was unfixed until 05:16:30); the largest 3D error after
  05:10 is 0.529 m against 1.962 m; settled 7.70 cm against 7.56 cm (+0.14). Run-end line: 360 epochs tested, 19 with a
  satellite clear; 11 post-fit actions on the named satellite, 0 left to today's rule.
- **WUH2 day 146** (`dfg4_x_146_wuh2`): G09 reset at 05:13:30 (T 239.4); settled 10.39 cm against 10.71 cm; the
  largest error after 05:14 is 0.378 m against 0.519 m. Run-end line: 42 epochs clear, 13 actions on the named
  satellite, 0 to today's rule.
- **The 34 receivers of days 146 and 147** (`dfg4_x_*` against `dfg3_x_*`): the key changes the output of three
  (WUH2 on both days, QUIN on day 146: one action, G06 at 03:56:00, settled +0.01 cm); the other 31 are identical.
  None is worse than 0.3 cm settled. Tables: `_user/dfg/ident_t2_146.txt`, `ident_t2_147.txt`; simulator:
  `ident_sim.txt`.

On the field the identification behaves as designed (it fixes the day-147 defect of section 11, and every action of
these starts went to a satellite that stood clear). The simulator bar is the one not met, for the reason above.

**Finding for the author.** A detection test on the innovations waits for a noise model that is true on the field:
four receivers (CEDU, SCRZ, WUH2, ASCG) carry 52 to 73 % of the alarms of section 12, and the stated S is optimistic
there. The run-end counts above say the same in other words: on WUH2 day 146, 42 epochs have a satellite clear and
only 13 of them see a post-fit action. This belongs with the stochastic table by identity (noise by system,
frequency, channel and generation), not with these fixes; the simulator slips of section 5.7 stay undetected until
then.

## 2026-12-02: the simulator bar, the managing session's ruling; sent to integration

Simulator bar (0 wrong holds and the slipped satellite reset at its epoch in the six arms): missed by the letter. The
bar asked for detection; the identification acts only when the post-fit test acts, and in those arms it never does (no
row reaches its gate). What the simulator shows for this form: the innovations name the slipped satellite in 6 of 6
arms, clear in 5; the key never acts; wrong holds unchanged (40, 224, 275 link-epochs). The managing session set that
bar when it ordered the identification-only form; by its own account it should have been "no change on the simulator,
and the naming right".

The field checks are what this form is judged on, and they are met (section 14): WUH2 day 147 resets G09 instead of
three good satellites and keeps its holds; WUH2 day 146; the 34 receivers with changes at three and none worse by
0.3 cm; no fallback to today's rule. Sent to the integration session on 2026-12-02 with commits `dc4a8ad`, `eebf33d`
and `77ef644`; its registered rule decides (the simulator start without a wrong hold, the 85 starts not worse on all
three against G3's starts `agu3_rg3x`).

**Open, for the author.** On the simulator the user still misses injected slips entirely: a slip from 04:30:00 with
no loss-of-lock flag, on a held satellite or on the pivot, leaves 40 to 275 wrong held link-epochs per arm, because no
post-fit row reaches its gate and the Melbourne-Wubbena gate of 8 sigma does not flag a one-cycle wide-lane change.
That is a detection gap. A detection test on the innovations would see most of these slips (the satellite statistic
exceeds its point in five of the six arms at 04:30:00), but it waits for a noise model that is true on the field: four
receivers carry 52 to 73 % of the alarms of card DFG section 12, and the stated S is optimistic there. It belongs with
the stochastic table by identity.

**Run-end telemetry of tonight's other user keys.** Card SMK's counters (the "satellites kept / refused" line), gate
1's and G3's (the "Fixing-gate forms" line) are printed by the real-time engine in `rt_engine.log`; only the
identification's went through the filter's routine, which the real-time engine never calls (fixed in `eebf33d`).

## 2026-12-02: gates 4 and 5 (item G2), four follow-ups for the author (measure only; nothing sent to integration)

**Where the class tables come from.** Both forms divide a fraction by its formal sigma times a scale per receiver
class, `nl_sigma_scale_by_receiver_class` and `wl_sigma_scale_by_receiver_class`. Each value is the ratio of a
class's empirical error to the filter's formal sigma (card DFG section 5.4): over the recorded resolver calls of the
85 fixing starts of 2026 days 143 to 147, every new arc that later held an integer gives its float's distance from
that integer over its formal sigma, pooled per class (the first word of the RINEX receiver type), scale = median |e| /
0.6745. The values are JAVAD (6 receivers) 2.08 narrow lane and 2.93 wide lane; SEPT (5) 1.39 and 1.34; TRIMBLE (5)
2.05 and 1.73. LEICA (SCRZ alone) has no entry and is tested on its formal sigma (scale 1). The tables are therefore
fitted to past days and to few receivers per class; a receiver outside them gets scale 1. This is the kind of
historical calibration the author ruled out for the jump test on 2026-12-01 (a new station must work); follow-up 4
replays the forms with the scale taken from the run itself.

**Follow-up 1. The four starts worse in the G2 table** (runs `_rap_dfg2_x_*` against `_rap_agu3_rsfcx_*`, the
lineage before G3 and the identification; held integers compared by `_user/dfg/g2_integrity.py`).

| start | wrong hold? | link and integers against the reference | decision and form | fraction, sigma, scale | the fixed rule at that decision |
|---|---|---|---|---|---|
| BAKE 147 | yes, narrow lane | G31 against the other five, dN1 = dN2 = -1 (wide lane equal), 03:58:30 to 04:06; then G16 held 194 against the reference's 195 from 04:18 to the end; 1,267 link-epochs | 03:58:00, the epoch a held set (03:51) was released by the post-fit test; both forms admitted the call | wide lane: all five rows \|d\| 0.109, sigma_w 0.198, c_w 1.34, bound z c_w sigma_w 0.684, neighbour 0.891; narrow lane: fractions 0.176 to 0.179 of one sign on all five pairs, s 0.104, c 1.39, stat 1.24 against 3.090; ratio 21.5 | wide lane \|d\| + 3 sigma_w = 0.70 > 0.40: refused; the cap 0.15 < 0.179: refused. The reference fixed at 04:02:30 with N1 -44 |
| POHN 146 | yes, narrow lane | G11 against the others, dN1 = dN2 = 1 in magnitude, held 22 against the reference's 21, 05:30:30 to the end; 236 link-epochs | 05:30:00, the pair form; before it the pair form refused 05:20:00 to 05:21:30 (stat 4.07 to 3.54) where the reference fixed G11 at 21 (fraction 0.096) | stat 3.087 against 3.090, worst pair G20 fraction 0.339, s 0.079, c 1.39; ratio 5.34 | the cap refused (0.339) |
| WUH2 146 | no held link differs where both hold; 605 satellite-epochs held only in the keyed run | G05-G11 held 87 from 04:42, re-held 85 at 05:18:00 and 84 at 05:35:00 after releases at 05:14:30 (the G09 code jump of card DFG section 8) and 05:31:00, wide lane 131 throughout: at most one of the three is right unless G05 slipped twice | the pair form, scale 2.08, at 05:20:30, 05:31:30, 05:35:00 | fractions 0.267, 0.219, 0.272; stats 1.94, 1.30, 1.72 | the cap would have refused all three; 05:30 to 06:00 the keyed run holds 100 % at 57 cm, the reference holds nothing at 15 cm |
| WUH2 143 | no held link differs; 185 satellite-epochs held only in the keyed run | first hold 04:46:30, the same integers the reference reaches later | the pair form, scale 2.08 | fraction 0.251, stat 1.42 | the cap would have refused; settled +0.56 cm |

On the adopted lineage (follow-up 3) the same BAKE call is made at 03:58:00 in the both-forms arm and admitted with the
same numbers; the post-fit test releases it, the next fix at 03:59:30 takes the reference's -44 and the start is not
worse. The wide-lane form alone admits the wide lane at 03:58:00 and the cap then refuses the narrow lane; the pair form
alone never sees the call (the fixed wide-lane rule refuses its rows). BAKE's call needs both forms.

**Follow-up 2. Integrity.** Field, no truth: for every satellite pair held in both runs at an epoch, the
between-satellite difference of the trace ambiguities of the two runs over the wavelength is an integer; the
link-epoch differs when it is not zero on L1C or L2W.

| runs (against their control) | link-epochs held in both | differing | starts with a difference | satellite-epochs held only in the arm / only in the control |
|---|---|---|---|---|
| `dfg2_x` against `agu3_rsfcx` (the G2 table) | 177,694 | 1,503 | 2 (BAKE 147: 1,267; POHN 146: 236) | 35,536 / 1,754 |
| `dfg6p` (pair form) against `agu3_ridx` | 195,505 | 146 | 1 (SCRZ 145, from 05:35:30) | 31,548 / not counted |
| `dfg6w` (wide-lane form) | 188,403 | 50 | 1 (SCRZ 143, from 05:47:30) | 2,753 / not counted |
| `dfg6b` (both) | 188,663 | 680 | 2 (SCRZ 143: 50; WUH2 146: 630 from 04:42:30) | 36,353 / not counted |

Simulator, truth (engine int1201p; `_rap_idul_s_x` and `_rap_dfg6s_*`; slip injected at 04:30:00). The mode rule of
`grade_slip.py` counts 40 / 62, 40 / 62, 40 / 62, 126 / 126, 425 / 573 and 551 / 703 wrong samples (off / on); the
rises are holds BEFORE the slip, which start at 04:14 with the forms on instead of 04:20 and are right: the rule calls
them wrong because the wrong post-slip holds are the majority. Graded instead against the clean run's value of the same
link (no slip, 0 wrong):

| arm | held samples off / on | wrong before 04:30 off / on | wrong after 04:30 off / on | settled cm off / on |
|---|---|---|---|---|
| clean | 2,524 / 2,728 | 0 / 0 | 0 / 0 | 2.07 / 1.85 |
| G24 (1,1) | 2,004 / 2,152 | 0 / 0 | 190 / 190 | 8.49 / 8.49 |
| G24 (3,4) | 2,330 / 2,618 | 0 / 0 | 360 / 360 | 4.44 / 4.23 |
| G24 (4,5) | 2,004 / 2,152 | 0 / 0 | 360 / 360 | 5.01 / 4.93 |
| G12 (1,1) | 2,120 / 2,604 | 0 / 0 | 338 / 387 | 24.14 / 23.84 |
| G12 (3,4) | 2,004 / 2,152 | 0 / 0 | 1,438 / 1,438 | 11.06 / 11.06 |
| G12 (4,5) | 2,334 / 2,488 | 0 / 0 | 1,658 / 1,664 | 12.40 / 12.41 |

The simulator receiver has no class entry (scale 1). The forms add 49 and 6 wrong post-slip samples on two pivot-slip
arms and none elsewhere; the post-slip wrong holds themselves are the open detection gap of this card.

**Follow-up 3. One engine, four ways** (engine `gnss_processor_int1201p.exe`, sha256[:16] c572f6cf0c14ddbe, the
lineage as adopted: card SMK, gate 1, G3 and the identification armed; control the starts `agu3_ridx`, three of them
re-run on the exe and identical by `nom_td_gate --whole`; arms `dfg6p_*`, `dfg6w_*`, `dfg6b_*` with the tables above;
every run exit 0; `_user/dfg/grade_g6.py`, `g6_table.txt`).

| quantity | control | pair form | wide-lane form | both |
|---|---|---|---|---|
| settled cm, median of 85 | 3.29 | 2.34 | 3.29 | 2.36 |
| minutes to 10 cm (starts reaching) | 41.5 (84) | 40.75 (84) | 41.5 (84) | 40.5 (83) |
| minutes to 5 cm (starts reaching) | 61.5 (68) | 53.0 (70) | 61.0 (67) | 53.5 (72) |
| hold share %, median | 43.9 | 66.9 | 43.3 | 67.8 |
| starts worse by more than 0.3 cm settled | | 1: SCRZ 145 8.88 to 11.36 | 4: SCRZ 143, 145, 146, 147 (+0.6 to +2.6) | 3: SCRZ 143 +0.70, POHN 146 +1.22, WUH2 146 10.39 to 52.77 |
| pair test: calls, refused, admitted that the cap refuses | | 18,016, 46, 133 | | 17,974, 39, 156 |
| wide-lane rows: admitted that the fixed rule refuses / refused that it admits | | | 15,220 / 4,194 | 12,466 / 4,178 |

The pair form carries the whole gain. The wide-lane form alone moves nothing pooled and is worse on all four days of
SCRZ, the receiver without a table entry. Both together break WUH2 day 146: at 03:49:00 the wide-lane form admits
five rows (fractions 0.10 to 0.33, sigma_w 0.044 to 0.062, c_w 2.93) that the fixed rule refuses, and the pair form
admits the narrow-lane search on them with fractions up to 0.745 cycle at formal sigmas of 0.23 to 0.32 cycle (stat
1.22 at c 2.08, 2.54 at scale 1, against 3.090; ratio 5.20, success rate 0.99964 on the unscaled covariance). The
held integers then differ from the control's by 1 to 4 narrow-lane cycles (630 link-epochs from 04:42:30) and the
start settles at 52.8 cm. A test in units of the formal sigma has no power when that sigma is a third of a cycle; the
cap of 0.15 cycle bounded the fraction absolutely.

**Follow-up 4. The scale from the run itself** (replay, no run; `_user/dfg/g2_inrun_replay.py`, tables
`g2_inrun_dfg2_x.txt` and `g2_inrun_dfg6b.txt`). Two estimators, each from the start's own earlier epochs only:
(A) c = max(1, 1.4826 median |frac / s|) over every unheld pair of every earlier search, and the same of |d| / sigma_w
over every earlier code-decided wide-lane row; (B) the same over the pre-hold fractions of arcs that the run had
already held (the estimator of section 5.4 made causal). Scale 1 until 20 values exist. The table form reproduces the
recorded decisions (600 of 600 pair tests and 25,701 of 25,704 rows on `dfg2_x`; 7,690 of 7,690 and 63,538 of
63,541 on `dfg6b`).

| trajectory | pair tests admitted: table / A / B (only table, only A) | wide-lane rows admitted: table / A (only table, only A) | in-run scales at the end, median by class (NL A, WL A, NL B) |
|---|---|---|---|
| `dfg2_x`, 600 tests, 25,704 rows | 458 / 491 / 475 (12, 45) | 19,494 / 21,047 (1,978, 3,531) | JAVAD 1.67, 3.02, 1.30; SEPT 1.00, 1.00, 1.00; TRIMBLE 1.00, 2.40, 1.04; LEICA 2.56, 9.40, 2.59 |
| `dfg6b`, 7,690 tests, 63,541 rows | 7,651 / 7,638 / 7,654 (28, 15) | 52,451 / 57,459 (1,764, 6,772) | JAVAD 1.00, 2.79, 1.07; SEPT 1.00, 1.00, 1.00; TRIMBLE 1.00, 2.15, 1.00; LEICA 1.00, 6.04, 2.47 |

The decisions named above do not change: BAKE 147 03:58:00 is admitted by A and B (stat 1.73 at scale 1); POHN 146
05:30:00 by A (c 3.67) and B (c 4.36); WUH2 146 03:49:00 by A and B (stat 2.54 at scale 1), with the in-run wide-lane
scale there 3.97 against the table's 2.93. On these trajectories the in-run scales admit about as many pair tests as
the table and more wide-lane rows, so the gain would likely hold without the table; the replay cannot follow a changed
decision forward, and that is not shown by a run. The table is not what admits the bad decisions; the form is.

## 2026-12-02: the pair form's second condition, discrimination (replay, no run; not built)

**The condition.** The fit test asks whether the nearest integer is consistent with the float; it does not ask
whether the float can tell the nearest integer from the next one. The second condition is the ring fix's reading
(`ringFixCascadeGate`, `RingFix.cpp`): the log-odds of the nearest integer against the next one given the pair's
fraction f and sigma s, (1 - 2 |f|) / (2 s^2), at or above a level L, on every pair of the call. At s = 0.3 cycle and
f = 0.4 the odds are 3 to 1; at s = 0.13 they are about 370 to 1. The levels replayed: ln 1e6 (the ring fix's
`kRingFixMinLogOdds`), ln 1e4 and ln(1e3 n) (a call-level failure rate of 1e-3 split over its n pairs), each on the
formal sigma and on the class-scaled sigma of the fit.

**Reasons for a level.** On these starts a wrong hold cost 10 to 50 cm for an hour or more (BAKE 147 on the old
lineage, WUH2 146 with both forms: 52.8 cm settled); a missed fix cost a later fix, a few minutes and the 0.95 cm
median the pair form gains in settled error. The formal narrow-lane sigma is optimistic by 1.4 to 2.1 (card DFG section
5.4), which divides the log-odds by 2 to 4. The ring fix's level ln 1e6 on the formal sigma therefore still asks for
odds of about 30 to 1 or more when the sigma is optimistic by a factor 2, and it decides the user side as the network
side decides. The fit keeps its level, alpha 0.01 split over the call's pairs.

**Replay** (`_user/dfg/g7_disc_replay.py`; every recorded pair test re-decided from its pairs; the fit reproduces the
recorded decisions at 7,690 of 7,690 tests on `dfg6b`).

| trajectory | level | sigma | calls admitted (fit and odds) of the fit's | the fit's extra admissions (cap refuses) kept | calls the cap admits that the odds refuse | starts with a refused call |
|---|---|---|---|---|---|---|
| `dfg6p` (pair form alone, int1201p), 7,482 tests | ln 1e6 | formal | 7,365 of 7,436 | 69 of 133 | 7 of 7,303 | 71 |
| | ln 1e6 | class | 7,341 of 7,436 | 53 of 133 | 15 of 7,303 | 77 |
| | ln 1e4 | formal | 7,375 of 7,436 | 77 of 133 | 5 of 7,303 | 61 |
| | ln(1e3 n) | formal | 7,375 of 7,436 | 77 of 133 | 5 of 7,303 | 61 |
| `dfg6b` (both forms), 7,690 tests | ln 1e6 | formal | 7,575 of 7,651 | 86 of 156 | 6 of 7,495 | 74 |
| `dfg2_x` (old lineage), 600 tests | ln 1e6 | formal | 386 of 458 | 91 of 155 | 8 of 385 | 72 |

| named decision | fit | smallest log-odds, formal / class-scaled | ln 1e6 (13.82) refuses? |
|---|---|---|---|
| WUH2 146 03:49:00 (`dfg6b`), worst G09-G06, \|f\| 0.477, s 0.266 | 1.22 against 3.090 | 0.33 / 0.08 | yes |
| BAKE 147 03:58:00 (`dfg6b`; `dfg2_x` alike), worst G04-G31, \|f\| 0.177, s 0.103 | 1.23 against 3.090 | 30.4 / 15.7 | no |
| POHN 146 05:30:00 (`dfg2_x`), worst G20-G06, \|f\| 0.339, s 0.079 | 3.09 against 3.090 | 25.9 / 13.4 | no on the formal sigma; yes, just, on the class-scaled |
| SCRZ 145 05:33:30 (`dfg6p`), worst G10-G08, \|f\| 0.200, s 0.069 | 2.91 against 2.935 | 63.9 / 63.9 (no class entry) | no |
| simulator 04:14:00 (`dfg6s_*_b`, the first hold, right by truth), \|f\| 0.436 | admits | 0.94 | yes |
| simulator G12 (1,1) 05:31:00 (`dfg6s_g12_11_b`, after the slip), \|f\| 0.228 | admits | 46.7 | no |

**Reading.** The discrimination refuses the decisions made at a large sigma (WUH2 146 at 03:49, and the simulator's
first hold, which was right) and keeps about half of the fit's extra admissions. It does not refuse three of the four
named wrong decisions: SCRZ 145, BAKE 147 and POHN 146 are floats displaced from their integer at a small sigma (0.07
to 0.10 cycle), where the odds are e^15 to e^64. What marks them is outside a single epoch: SCRZ 145's fit refused seven
epochs in a row while its float moved 0.06 cycle and admitted at the first epoch under the line (2.91 against 2.935); the
reference fixed the same link one cycle away 90 s later. BAKE 147's call came in the epoch a hold was released, with all
five fractions equal (0.176 to 0.179, one sign: the reference satellite's signature). POHN 146's fit had refused 05:20
to 05:21:30 and admitted at 3.087 against 3.090. The simulator's post-slip admission at 05:31:00 (the likely source of
the +49) is kept. In 71 of the 85 starts at least one recorded call is refused, so the replay cannot follow the
trajectories far enough to predict the hold share; on the adopted lineage the one start with integers that differ from
the control under the pair form alone (SCRZ 145, 146 link-epochs) is not changed by the condition.

**Not built.** The rule given for a build (the replay refuses the named wrong decisions and keeps most of the gain) is
not met: the discrimination refuses one of the four named decisions and keeps 52 % of the extra admissions at the ring
fix's level. A condition that would see the other three looks at the float across epochs: its movement between
consecutive calls against its sigma, or a wait after a release; not replayed.

**The wide-lane form.** It showed no gain alone (follow-up 3) and is left out of any proposal. It would need the same
two conditions as the pair form: the fit it has, and the discrimination of the nearest wide-lane integer against the
next one; today it admits rows with fractions to 0.33 at a scale of 2.93.
