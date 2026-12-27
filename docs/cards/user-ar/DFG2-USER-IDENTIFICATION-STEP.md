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
  beside the fit), replayed: refuses WUH2 146's decision, not SCRZ 145, BAKE 147 or POHN 146; not built. The settle and
  common-fraction conditions, replayed, built (branch `user/pair-settle-2026-12-02`, default off) and run on the 85
  starts: hold share 65.0 % against the pair form's 66.9 % and the control's 43.9 %, settled 2.41 cm, no held integer
  differing from the control's (146 link-epochs with the pair form alone). With the small-call rule and the class
  table off (arm b): settled 2.40 cm, hold share 65.0 %, no differing integer, no start worse by 1 cm; the table at the
  top. Measurement only; for the author. The count of first epochs (`estimation.ambiguity_resolution.min_epochs` 10)
  acts at no start; run at 1 on 356 starts, it moves the middle first lasting hold by 0.25 min at most and no integer:
  it stays at 10 (2026-12-16, a closed question).
- **dates in the text:** 2026-12-02 (short checks; moved here from card DFG; the managing session's ruling on the
  simulator bar; gates 4 and 5, four follow-ups; the discrimination replay; the settle and common-fraction conditions; the small-call rule and the class table off);
  2026-12-06 (the two conditions per pivot group; the scope of the small-call rule; holds carried through a change of
  reference satellite; the pair test's floor for settled arcs); 2026-12-16 (the count of first epochs stays at 10)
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

**Outcome (gates 4 and 5, for the author; 2026-12-02).** The narrow-lane pair test as a fraction over its sigma (item
G2's pair form) carries a real gain on the adopted lineage, one engine, 85 starts: hold share 43.9 to 66.9 %, settled
3.29 to 2.34 cm, minutes to 5 cm 61.5 to 53.0. Alone it admits wrong integers where the float sits off its integer at a
small sigma; three were found: SCRZ day 145 (05:33:30, one cycle on G32, 146 link-epochs), BAKE day 147 (03:58:00, the
epoch a hold was released, all five fractions equal) and POHN day 146 (05:30:00, on the older lineage). Two conditions
remove them: a settle test (no decision while a new arc's float still moves, or in the call after a release) and a
common-fraction test (a fraction shared by every pair is the pivot's). With both, the 85 starts keep most of the gain
(hold share 65.0 %, settled 2.41 cm) and hold no integer that differs from the control's. One likely wrong hold remains
that the integrity count cannot see: SCRZ day 145 at 04:44:30, a two-pair call on the receiver without a class table.
The wide-lane form shows no gain alone and compounds the harm (WUH2 day 146, 52.8 cm); it is left out.

**The table for the author (2026-12-02; 85 starts of 2026 days 143 to 147, six simulator slip arms; the proposal is (b)).**

| quantity | control | pair form alone | pair + settle + common | (a) + small-call, class table on | (b) + small-call, class table off |
|---|---|---|---|---|---|
| settled cm, median of 85 | 3.29 | 2.34 | 2.41 | 2.41 | 2.40 |
| minutes to 10 cm (starts reaching) | 41.5 (84) | 40.75 (84) | 40.75 (84) | 40.75 (84) | 40.75 (84) |
| minutes to 5 cm (starts reaching) | 61.5 (68) | 53.0 (70) | 53.75 (70) | 55.0 (71) | 55.0 (71) |
| hold share %, overall / after the first hour | 43.9 / 65.8 | 66.9 / 97.9 | 65.0 / 95.8 | 65.0 / 95.0 | 65.0 / 95.0 |
| link-epochs on integers that differ from the control's | | 146 | 0 | 0 | 0 |
| starts worse than the control by more than 1 cm settled | | SCRZ 145 (+2.47) | SCRZ 145 (+2.47) | none | none |
| simulator: wrong held samples after the slip, six arms | 4,344 | 4,344 | 4,342 | 4,342 | 4,342 |

- **Settle test:** no decision while a new arc's float still moves, or in the call right after a release.
- **Common-fraction test:** no decision when every pair shares one fraction (the pivot's ambiguity is off).
- **Small-call rule:** a call of one or two new arcs needs each arc's odds of its integer against the next at ln 1e6.
- **Second witness for holds the control does not have** (the count above cannot compare them): the position error
  while (b) holds a satellite the control does not, against the control's at the same epochs, is worse by more than 2 cm
  at no start (largest WUH2 143 +1.8 cm over 15 epochs); the same reading gives SCRZ 145 +8.2 cm for the pair form alone.
- **Open.** Time to 10 cm does not move (the first fix is no faster). 17 starts hold less after the first hour, the
  largest CIBG 144 (0 against 26.7 %), DAV1 143 (87.5 against 97.5 %) and WUH2 143 (32.5 against 42.1 %). WUH2 143 is
  worse by 0.62 cm settled. The user still misses injected slips on the simulator, unchanged by every column.
- **The wide-lane form** (left out: no gain alone, and with the pair form it broke WUH2 day 146 at 52.8 cm) would need
  the same two halves as the pair form: its fit, and the odds of the nearest wide-lane integer against the next one.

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

## 2026-12-02: the pair form's settle and common-fraction conditions: replay, build and the 85 starts (measure only)

**The conditions** (both from the evidence of the discrimination replay; each has a counterpart on the network side).

- **Settle.** For each new arc of a call (formal narrow-lane sigma above 0.01 cycle), the float's change over its run of
  calls against what two nested estimates of one constant allow, s = (y - y0) / sqrt(q0 - q), with (y0, q0) the float
  and formal variance at the run's first call (a run: consecutive calls as a new arc with one wide-lane integer, at most
  20 calls back). The call waits when max |s| exceeds the normal quantile for 0.01 / (2 m) over the m measured arcs, or
  when a new arc has no run yet (its first call, or the call right after a release). It is the ring fix's settle test
  (`network.ring_fix.settle_test`, card PSF2) without the cross-sectional standardization, which a call of two to six
  pairs cannot support; the level 0.01 is the ring fix's (a wait costs a fix an epoch or more later; a wrong hold cost
  10 to 50 cm for an hour on these starts).
- **Common fraction.** The call's new arcs' signed fractions f_k: t = |mean| / (sd / sqrt(n)) above Student's t(n - 1) at
  0.01 refuses the call, counted as a pivot event (a part common to every pair is the pivot's own ambiguity off). Three
  arcs or more.

**Replay** (`_user/dfg/g8_settle_replay.py` on the logs of the pair form alone, `dfg6p`, engine int1201p; the fit
reproduces the recorded decisions; a call without a new arc decides nothing and is admitted by every variant).

| conditions beside the fit | calls admitted of 7,482 | the fit's 133 extra admissions kept | of 7,303 cap-admitted calls refused |
|---|---|---|---|
| none (the pair form as built) | 7,436 | 133 | 0 |
| odds (ln 1e6, formal) | 7,365 | 69 | 7 |
| settle | 7,246 | 89 | 146 |
| common | 7,421 | 132 | 14 |
| settle and common | 7,238 | 89 | 154 |
| odds, settle and common | 7,181 | 37 | 159 |

| decision | odds | settle (max \|s\| against its threshold) | common (t against its threshold) | refused by |
|---|---|---|---|---|
| SCRZ 145 05:33:30 (`dfg6p`) | 63.9, admits | 9.05 against 2.94 | 1.01 against 9.93 | settle |
| BAKE 147 03:58:00 (`dfg2_x`, `dfg6b`) | 30.0, admits | no run (the release epoch) | 301 and 7,220 against 4.60 | settle and common, each alone |
| POHN 146 05:30:00 (`dfg2_x`) | 25.9, admits | 6.39 against 3.09 (all five floats moved together) | 1.63 against 4.60 | settle |
| WUH2 146 03:49:00 (`dfg6b`, both forms) | 0.33, refuses | 1.87 against 3.09 | 0.43 against 4.60 | odds only |
| simulator 04:14:00, the first hold (right by truth) | 0.94, refuses | 2.65 against 3.09 | 3.42 against 4.60 | odds only |
| simulator G12 (1,1) 05:31:00, after the slip | 46.7, admits | 2.23 against 2.58 | (one arc) | none |

The odds condition is not built: its only named catch, WUH2 146, arises with the wide-lane form, which is out of the
proposal; it would cost half the extra admissions and the simulator's first right hold (04:14, six minutes of holds
earlier and the clean start's settled 1.85 against 2.07 cm). The settle and common conditions are built.

**Build.** Branch `user/pair-settle-2026-12-02` from `a8f997d` (the sources of engine int1201p), commit `be2ecf3`: keys
`estimation.ambiguity_resolution.nl_pair_settle_test` and `nl_pair_common_test`, default off, read only with
`nl_pair_sigma_test`; plain functions `testPairsSettled`, `testPairsCommonFraction`, `studentUpperQuantile`
(`filter/FixingGateForms`); the resolver keeps each candidate's run; a `PAIRCOND` debug line per tested call and a run-end
line `Pair-test conditions` in `rt_engine.log`; unit suite `PairConditions` (8 cases) and the setup test's two fields
pass (100 of 100 in the touched suites); two ledger rows, UNVALIDATED. Engine `gnss_processor_pset1202a.exe`
(sha256[:16] 56645b53cbd74f10). With the keys off it is identical to int1201p by `nom_td_gate --whole`: the control
starts BAKE 147, POHN 146 and SCRZ 145 against `agu3_ridx`, and the pair form as it was on the same three against
`dfg6p`.

**The 85 starts** (`dfg7k_*` = the control start + the pair form with its class table + both conditions; every run exit
0; `_user/dfg/grade_g7.py`, `g7_table.txt`).

| quantity | control (`agu3_ridx`) | pair form (`dfg6p`) | pair form, settle and common (`dfg7k`) |
|---|---|---|---|
| settled cm, median of 85 | 3.29 | 2.34 | 2.41 |
| minutes to 10 cm (starts reaching) | 41.5 (84) | 40.75 (84) | 40.75 (84) |
| minutes to 5 cm (starts reaching) | 61.5 (68) | 53.0 (70) | 53.75 (70) |
| hold share %, median | 43.9 | 66.9 | 65.0 |
| starts worse than the control by more than 0.3 cm settled | | 1: SCRZ 145 8.88 to 11.36 | 2: SCRZ 145 8.88 to 11.36, WUH2 143 7.79 to 8.37 |
| link-epochs held in both / on integers that differ from the control's | | 195,505 / 146 | 186,094 / 0 |
| satellite-epochs held only in the arm | | 31,548 | 27,925 |

Run-end counters over the 85 starts: settle 1,794 calls tested, 1,070 refused (469 with an arc still moving, 601 with
an arc without a run; 609 of them calls the cap would have admitted); common fraction 919 tested, 370 refused as pivot
events (161 the cap would have admitted). A refusal is a wait: the hold share falls by 1.9 points.

**What stays open.** SCRZ 145 is worse by the same 2.5 cm in both pair arms. Its first hold, 04:44:30, comes from a
call of two pairs (G10-G32 fraction 0.302 at formal sigma 0.124, G16-G32 0.259 at 0.152; fit 2.43 against 2.81) that
neither condition can test (settle 1.53 against 2.81; two arcs are too few for the common part); the control holds
nothing until 05:30, so the integrity count has nothing to compare, and the error while it holds (15.8 and 14.2 cm by
half hour, against the control's 11.0 and 6.3 cm unheld) says the hold is likely wrong. The odds condition would refuse
it (log-odds 12.9 against 13.8). SCRZ is the one receiver without a class entry (scale 1). WUH2 143 holds earlier and
releases at 05:30 (hold share 27 % against 90 % in the last half hour); no held integer differs.

Simulator (`_user/dfg/g7_sim.py`; graded against the clean run's value of each link): held samples before the slip all
right in every arm; after it, off / pair form / with the conditions: G24 (1,1) 190 / 190 / 190, (3,4) 360 / 360 / 360,
(4,5) 360 / 360 / 360, G12 (1,1) 338 / 338 / 338, (3,4) 1,438 / 1,438 / 1,438, (4,5) 1,658 / 1,658 / 1,656; clean 0 /
0 / 0, settled 2.07 / 1.90 / 1.85 cm. The pair form alone adds no wrong hold after a slip; the +49 and +6 of follow-up
2 came with the wide-lane form.

## 2026-12-02: the small-call rule and the class table off: arms (a) and (b) (measure only)

**The small-call rule.** A call with one or two new arcs has no cross-section for the common-fraction test (with two
arcs the spread has one degree of freedom and Student's critical value at 0.01 is 63.7), so a stricter single test
stands in: each new arc's log-odds of its nearest integer against the next one, (1 - 2|f|) / (2 sigma^2) on the formal
sigma, at the ring fix's level ln 1e6. Replay (`g8_settle_replay.py`, the logs of the pair form alone): SCRZ 145 at
04:44:30 (G10-G32 0.302 at 0.124, G16-G32 0.259 at 0.151) has log-odds 10.6 and is refused; the rule costs 2 of the 89
extra admissions the settle and common tests keep (87 of 133); the simulator's first right hold at 04:14 is a call of
five new arcs, so the rule does not apply and the hold stays.

**The class table off.** The fit on the formal sigma (scale 1 for every receiver), with settle, common and the small-call
rule: the replay keeps 76 of the 106 extra admissions the formal-sigma fit makes (against 87 of 133 with the table). The
formal sigma was run rather than an in-run scale: it needs no estimator, the in-run scales of follow-up 4 ended near 1
for most classes, and a receiver type never seen gets the same test.

**Build.** Commit `01981d3` on `user/pair-settle-2026-12-02`: key `estimation.ambiguity_resolution.nl_pair_small_call_odds`
(default off, read only with `nl_pair_sigma_test`), `testPairsSmallCallOdds` with constants `kPairCommonMinArcs` (3) and
`kPairSmallCallMinLogOdds` (ln 1e6); counters on the `Pair-test conditions` run-end line; two `PairConditions` cases and
the setup test's field (102 of 102 in the touched suites); one ledger row, UNVALIDATED. Engine
`gnss_processor_pset1202b.exe` (sha256[:16] ff860bb292610af7): with the keys off identical to int1201p (BAKE 147 and
SCRZ 145 against `agu3_ridx`), and with settle and common on identical in every trace to pset1202a (`dfg7k`; only the
debug line gains its new fields).

**Runs.** `dfg8a_*` (the control start + pair form with its class table + settle + common + small-call), `dfg8b_*` (the
same without the class table), `dfg8s_*_a` and `_b` on the simulator; every run exit 0; `_user/dfg/grade_g8.py`,
`g8_table.txt`. The five-column table stands at the top of this card. Per start against the control: (a) settled smaller
at 45, larger at 20, equal at 20; (b) 44, 19, 22; worse by more than 0.3 cm: WUH2 143 only (7.79 to 8.37 in (a), 8.41 in
(b)). Run-end counters over the 85 starts: (a) settle 1,781 tested, 1,048 refused (445 moving, 603 without a run), common
912 tested, 370 refused, small-call 869 tested, 7 refused; (b) settle 1,661, 1,018 (438, 580), common 810, 286, small-call
851, 7. SCRZ 145 is no longer worse in either arm.

## 2026-12-02: the second witness for holds the control does not have; sent to integration as an unarmed row

The integrity count compares integers only where the control also holds. For the rest, `_user/dfg/g8_witness.py`
takes, per start, the epochs at which the arm holds a satellite the control does not (the resolvers' HELDSET state)
and compares the arm's median 3D error over those epochs with the control's at the same epochs (`g8_witness_dfg8b.txt`,
`g8_witness_dfg6p.txt`). Arm (b): no start worse by more than 2 cm; the largest WUH2 143 7.7 against 6.0 cm (15 epochs)
and CEDU 145 3.7 against 2.4 cm (39 epochs); SCRZ 145 2.3 against 2.8 cm (20 epochs). The pair form alone: SCRZ 145
16.4 against 8.2 cm over 84 epochs, the one start over the line, so the reading sees the hold the count could not.
After the first hour 17 starts of (b) hold less than the control: CIBG 144 (0.0 against 26.7 %), DAV1 143 (87.5 against
97.5), WUH2 143 (32.5 against 42.1), POHN 146 (48.3 against 57.5), SCRZ 143 (18.8 against 25.8), CIBG 143, QUIN 144,
ARHT 147, WTZZ 144, CEDU 147, BAKE 147, ARHT 143, ARHT 146, POHN 147, WUH2 146, SCRZ 146, ARHT 144 (each under 6.2 points).

Arm (b) sent to the integration session as an unarmed row on the managing session's word: branch
`user/pair-settle-2026-12-02` at `01981d3`, merge default off, identity pair, then the 85 fixing starts and the simulator
start with arm (b)'s keys in the arm configs only, against `agu3_ridx`.

Correction (2026-12-06): the bound "each under 6.2 points" of the twelve starts named without figures above is "each 6.2 points or less". CIBG 143 holds 57.1 against 63.3 %, 6.2 points less (`_user/dfg/g8_witness_dfg8b.txt`); the other eleven hold 0.4 to 5.4 points less.

## 2026-12-06: the common-fraction and small-call conditions per pivot group (code and unit cases; no run)

**Defect.** `AmbiguityResolver::pairConditionsRefuse_` handed the fractions of every pair of the call to
`testPairsCommonFraction` and `testPairsSmallCallOdds`, whatever pivot the pairs are differenced against. The
common-fraction test detects an offset that one reference satellite gives to all of its pairs, and each constellation
has its own reference. On a GPS and Galileo call the other constellation's pairs pull the mean towards zero and widen
the spread, and two opposite offsets cancel: the five fractions of BAKE day 147 (0.176 to 0.179) beside six clean
Galileo fractions give t 2.6 against 3.17, and the call passes. The small-call rule read the same pooled count: one or
two new arcs of one constellation beside three of the other were not a small call. Found by reading for the GPS and
Galileo port. The GPS-only rows above are not affected: every call there has one pivot.

**Form.** The pairs are grouped by their pivot: the reference satellite and the two signals of the narrow-lane
candidate (`PairPivot`, `groupPairsByPivot`). The resolver's satellite-pair groups (`ep.groups`) hold one candidate each
and do not serve.

- Common fraction (`testGroupsCommonFraction`). Statistic: t = |mean| / (sd / sqrt(n)) of the signed fractions of a
  group's n new arcs, for each group with at least 3. Null distribution: Student's t with n - 1 degrees of freedom.
  Level: with G groups tested, each at 0.01 / G (threshold t at 0.01 / (2 G)), so the call's false-refusal rate stays at
  most 0.01.
- Small-call odds (`testGroupsSmallCallOdds`). Each group of one or two new arcs is tested as a small call was; the
  level ln 1e6 is per arc and does not change.
- A call is refused when any group refuses. A one-group call does the earlier arithmetic in the earlier order. No key is
  added: this is the form of `nl_pair_common_test` and `nl_pair_small_call_odds` on a call of more than one pivot.
- A call still counts once per condition on the run-end line `Pair-test conditions`. A run with tested calls of more
  than one pivot group ends that line with their number and the groups tested and refused; a `PAIRGROUP` debug line names
  each group of such a call.

Reading check, resolver logs of finished runs (`gates/pair_groups_2026-12-06/pivot_groups_in_logs.txt`): the 104,187
epochs with an admitted wide lane of 244 GPS-only users (85 field starts, 61 simulator, 98 Oregon) have one pivot group
each. Nine simulator users of the GPS and Galileo port have two, one per constellation, at 6,150 of 6,350 epochs.

**Unit cases.** `tests/test_pair_pivot_groups.cpp`, suites `PairPivotGroups` (13) and `PairPivotGroupsResolver` (5): a
common offset on one group beside a clean one, and two opposite offsets, pass the pooled test and are refused; two clean
groups pass; a group of one or two new arcs meets the odds beside a large group; a one-group call returns the pooled
results bit for bit on 20 inputs; the threshold of a two-group call is the quantile at 0.01 / 2 per group, a group too
small to test takes no share of the level, and 2,000 null calls keep it; the resolver refuses a GPS pivot event beside
clean Galileo pairs through its own search.

**Checks.** Headers and sources compile (syntax check). The two changed sources in front of the library of `600637a`,
with eleven test files that reach them: 96 of 96 cases in Release and 96 of 96 in Debug with checked iterators; eight
hand-made defects of the two sources each fail the new suites (`gates/pair_groups_2026-12-06/check.py`,
`check_out.txt`). `AmbiguityResolverSetupTest` cannot run in that harness (it makes the library's engine, which allocates
the resolver at its old size) and waits for the merge round's build, with the full suite and the GPS-only identity arms.

**Not changed.** `decideExtraWideLaneCall` (the extra-wide lanes decided first) still pools the rows of every reference
in its common-fraction test. It has no row on two signals; a three-signal call of two constellations needs the same form.

## 2026-12-06: the scope of the small-call rule (key, code and unit cases; no run)

**Why.** Per pivot group the small-call rule refused right integers on the GPS and Galileo rows: 208 groups on 16 field
starts of row 4w, at a cost of 1 to 33.5 min to the first lasting hold (`gates/ge_port_2026-12-06/WL_CODE_ADMISSION.md`,
"The small-call condition"). It reads each arc's own sigma (median 0.49 cycle), most of which the new arcs of the other
constellation settle in the same call.

**Form.** `estimation.ambiguity_resolution.nl_pair_small_call_scope`, read with `nl_pair_small_call_odds`; the level stays
ln 1e6 per arc (`testSmallCallOdds`, `filter/FixingGateForms.hpp`).

- `group` (default): the rule of the section above, unchanged.
- `call`: the new arcs of the whole call, the rule before that section.
- `conditional`: as `group`, but a small group beside new arcs of other groups is read given the integers the search chose
  for those: fraction f_g - Q_go Q_oo^-1 f_o and variance Q_gg - Q_go Q_oo^-1 Q_og, with Q the covariance the search ran
  on, error floor included. For a lone arc the variance is 1 / W_kk, W the inverse of the new arcs' covariance.

In `conditional` the second arc of a two-arc group is not conditioned on. An offset of their reference satellite is in
both, so given the one the other looks settled however wrong the two are, and that offset is what the rule is there to
catch (unit case `OneArcOfASmallGroupIsNotTakenAsKnownForTheOther`).

A call of one pivot group is the same in all three, so a one-system run does not move. On calls of more than one group
the run-end line `Pair-test conditions` gives the verdict of every scope, whichever is in force. A refused call writes one
`PAIRREFUSED` debug line per pair: float, integer, fraction, sigma, and the conditional fraction and sigma where they apply.

**Limit of `conditional`, by the algebra.** For a lone new arc in a call without held pairs, its odds are half the rise of
the search's own cost when that arc alone moves to its next integer, so never under (s2 - s1) / 2. A call past the ratio
test with s2 - s1 of 27.6 or more cannot be refused by it. At a conditional sigma of 0.03 cycle it refuses only a fraction
over 0.488.

**Odds and fit.** The odds say which integer is the nearer, not whether the fraction fits its sigma: at a conditional sigma
of 0.02 cycle they pass up to 0.494 cycle, 25 sigmas. Two additions, neither of which moves a run by itself:

- On every call with such arcs, admitted or refused and in any scope, one `PAIRGIVEN` debug line per arc (integer,
  conditional fraction and sigma, their ratio, log-odds, verdict). The run-end line counts the arcs of admitted calls, and
  those of them over 3.3 sigma.
- `estimation.ambiguity_resolution.nl_pair_small_call_given_max_sigma` (0, the default: no bound). Read in `conditional`
  only: an arc whose ratio is over it refuses the call. The run-end line counts the calls it refuses and
  the odds admit.

**To be read from the rows.** `call` and `conditional`, each alone and each with `nl_pair_common_scope` `fisher`, on all 146
starts: integers wrong against truth first, then the arcs of admitted calls over 3.3 sigma, right and wrong. Whether the
bound is ever set is decided on those; a sharper test of a fraction against its sigma is also the kind that stalls WTZZ.

**Unit cases.** `tests/test_small_call_scope.cpp`, suites `SmallCallScopes` (15) and `SmallCallScopesResolver` (6); loader
cases in `AmbiguityResolverSetupTest`.

## 2026-12-06: the scope of the common-fraction test (key, code and unit cases; no run)

**Why.** The two-system simulator rows have one wrong narrow-lane call, at receiver s31 in rows GS4wcs (03:21:00) and GS3wms
(03:23:30): four of the same seven integers wrong, from a float 29 and 34 cm off at a stated 9 and 8 cm. Every fraction of
both groups had one sign. Alone, GPS gave p 0.0053 and 0.0064 and Galileo 0.0076 and 0.0102 against a level of 0.005, so
the per-group test admitted it; combined, 4.5e-4 and 7.0e-4 (`gates/small_call_scope_2026-12-06/s31_call*.txt`;
`gates/ge_port_2026-12-06/ROW.md`, section 15, addendum).

**Form.** `estimation.ambiguity_resolution.nl_pair_common_scope`, read with `nl_pair_common_test`
(`testCommonFraction`, `filter/FixingGateForms.hpp`).

| value | null | answers to | level on two groups |
|---|---|---|---|
| `group` (default) | this group has no offset | a wrong pivot: one group shifted | 0.01 / 2 per group |
| `call` | the call has no offset common to all its arcs | one shift in every group, of one sign | 0.01 |
| `fisher` | `group`, and besides it: no group has an offset | a wrong pivot, and a biased float that shifts every group | 0.01 and 0.005 |

`fisher` combines the tested groups' two-sided probabilities by Fisher's rule and refuses under 0.01 / G, so at least two
groups of three new arcs are needed. The two parts together refuse a clean call at most 0.01 (1 + 1 / G) = 0.015 of the
time, 0.0113 for independent groups. The groups of one call share the position and the wet delay, so the second part
refuses more often than that in a run.

A call of one pivot group is the same in all three, so a one-system run does not move. On calls of more than one group the
run-end line `Pair-test conditions` gives the verdict of every scope, whichever is in force, and a `PAIRCOMMON` debug line
gives each call's probabilities.

**Replay on the calls the rows accepted, two tested groups** (`gates/small_call_scope_2026-12-06/common_scopes.py`).

| row | calls | refused by `call` | refused by `fisher` |
|---|---|---|---|
| GS3ws, simulator | 60 | 13 | 4 |
| GS3w, field | 76 | 8 | 1 |
| GS4s, simulator | 60 | 9 | 2 |
| GS4, field | 82 | 20 | 6 |
| GS4w, field (the reference user with the colour state) | 85 | 10 | 1 |
| GS4ws, simulator (the same) | 61 | 10 | 2 |
| GS3wms, simulator (holds the wrong call) | 61 | 11 | 3 (the wrong one among them) |
| GS4wcs, simulator (holds the wrong call) | 60 | 18 | 5 (the wrong one among them) |

Nearly all of these calls are a start's first lasting fix, so a refusal costs a later first hold. The replay does not say
how much later.

**Which rows judge it.** With the phase-colour state in the reference user the wrong call does not arise: in row GS4ws s31
first holds at minute 51.0, right. So GS4w and GS4ws (85 and 61 starts) can only show what `fisher` costs: on the simulator,
where that row has no wrong integer, both refusals of the replay are of right calls. What it protects is shown by the rows
without the colour state, GS4wcs and GS3wms, whose wrong call it must refuse. The reason to carry it is that the armed user
should not rest on one guard.

**Unit cases.** `tests/test_common_fraction_scope.cpp`, suites `CommonFractionScopes` (11) and
`CommonFractionScopesResolver` (4), s31's fractions among them; loader cases in `AmbiguityResolverSetupTest`.

## 2026-12-06: holds carried through a change of reference satellite (key, code and unit cases; no run)

**Defect.** The pair conditions take a pair as held when its narrow-lane sigma is at most 0.01 cycle. A pair held once at
the variance 1e-7 m^2 reads 0.0088 cycle on GPS L1/L2 and 0.0075 on Galileo L1/L5. When its reference satellite is lost,
the pairs left are expressed against another satellite, each as the difference of two holds: 0.0123 and 0.0107 cycle. They
become new arcs. The settle condition then waits for their variance to fall, which only the fix it refuses would do. BAKE,
2026 day 143, row GS4wc (row GS4w without the colour state): eight satellites held at 03:15:30, G31 reset at 03:16:00, no
later call accepted (`gates/ge_port_2026-12-06/BAKE143_SETTLE_LOCK.md`). It takes a change of reference after one accepted
call only; a second one brings the differences under the bound. Row GS4w's own start there does not lock.

**Form.** `estimation.ambiguity_resolution.nl_pair_held_through_reference`, default off, read with any of the three
conditions. With it a pair is held, for the conditions, when both of its signals' pairs stand at the hold's own scale in
the covariance (ten hold variances, the test the held census uses), whichever satellite it is expressed against
(`AmbiguityResolver::candidateHeld_`). The memory of held pairs is not asked: the reset of a satellite forgets all of its
pairs, so the reset of a reference forgets its whole group. Never with the detached hold, nor where the hold variance
itself reads over 0.01 cycle. In the logs read, every pair that was held and over the bound followed a change of reference
satellite. The run-end line `Pair-test conditions` counts such pair-epochs.

**Where it would move a run.** Resolver logs of finished runs, calls refused while such a pair stood:

| row | start | refused calls | of those, this alone |
|---|---|---|---|
| GPS + Galileo, GS4wc | 143_bake | 323 | 278 |
| GPS + Galileo, GS4wc and GS3w | 143_wuh2 | 31 | 9 |
| GPS only, BA20_e26 | 146_ascg | 262 | 220 |
| GPS only, B17R | 147_bake | 4 | 4 |

The last column counts calls whose other conditions, as logged, would have passed. It is a reading, not a run. The other
83 or 84 starts of each row have no such refused call. Two GPS-only starts would therefore move with the key on.

**Unit cases.** `tests/test_pair_held_through_reference.cpp`, suite `PairHeldThroughReference` (6), on BAKE's logged
variances; a loader case in `AmbiguityResolverSetupTest`.

## 2026-12-06: the pair test's floor for settled arcs (keys, code and unit cases; no run)

**Why.** In the 5 h starts of the GPS and Galileo reference user the pair sigma test refuses 6, 15, 22, 27 and 23 % of its
calls by hour, set to refuse 1 %, and the held set decays. Nearly all are right integers: the stated sigma falls to 2 or 3 mm
while the site's slow phase errors stay at 15 (`gates/ge_port_2026-12-06/PAIR_TEST_STUDY.md`).

**Form.** `estimation.ambiguity_resolution.nl_pair_test_floor_cyc` (0, the default: off), read with `nl_pair_sigma_test`: a
pair whose arcs have all stood for `nl_pair_test_floor_min_age_s` (600) is tested on (scale sigma)^2 + floor^2
(`testPairsWithFloor`, `filter/FixingGateForms.hpp`). A pair's arcs are its two satellites' on both primary signals. Their age
is the time since the arc's first epoch or last reset, in seconds, so the key means the same at any data rate. A younger pair
reads as without the floor. The class scale does not multiply the floor.

**The event.** A call the plain test refuses and the floored one does not is logged with its pairs (`PAIRFLOOR`: fraction,
sigma, age, and whether every later gate passed it). `PAIRSIGMA` then carries both statistics. The run-end line `Pair-test
conditions` counts those calls by the age of their youngest arc, and the refusals that stay.

**To be read from the rows.** 0.04 and 0.05 on the 3 h and 5 h field starts: the refusals by hour; the starts under 4 held at
the end of hour 5; the settled position, WTZZ apart. A wrong hold at BAKE day 145 (E19, slip at 03:37:30) stops it.

**What the simulator can show: the cost only.** Its troposphere has no horizontal gradient (a hydrostatic and a wet zenith
delay through mapping functions of elevation, `src/sim/main.cpp`). Its only lasting phase error per satellite is a
Gauss-Markov process of 300 s (`sim/PhaseColour.hpp`; phase multipath is off in `simnet60_quiet_col_24h`), so its ten-minute
errors correlate 0.33 at 10 min and 0.04 at 20 against the field's 0.59 and 0.50. Its rows are read for wrong integers; no
gain there says nothing against this key or against estimating the gradients.

**Unit cases.** `tests/test_pair_test_floor.cpp`, suites `PairTestFloor` (10) and `PairTestFloorResolver` (6), the calls of BAKE
day 145 among them; the age in seconds in `ArArcAgeTest`; a loader case in `AmbiguityResolverSetupTest`.

## 2026-12-16: the count of first epochs stays at 10 (a closed question)

*Measure only, on the managing session's orders of 2026-12-16 (a desk spec, then a reduced run). Spec and results:
`D:\GnssProcessorSupport\gates\ge_port_2026-12-06\FIRST_EPOCHS_SPEC.md` sections 1 to 6; runs
`D:/GnssProcessorSupport/runs_fe` (614, exit 0, engine `gnss_processor_m1216r33.exe`, sha256[:16] 2b1777d92b3f5f59, int
fa9d826). Written here because card DFG sends further results of the user's gates to this card.*

`estimation.ambiguity_resolution.min_epochs` (10) skips the user's first ten calls of the integer search
(`AmbiguityResolver::resolveCore_`; the counter counts calls from the run's start and is never reset).

**At the desk it binds at no start.** Of 984 starts of round 31 part C, none fixes at the first allowed call or the two
after: the float's gates refuse every search there (no admitted lane, the success rate, the ratio, the pair settle
window). Its one effect is that the histories starting at the first allowed call (the rounding test's 120 s, the phase
decision's 120 s, the pair settle window of 20 calls) start 5 min later.

**At 1**, on the reference files of b68534f with `network.closed_loop.code_bias_gap_antenna`, against a base at 10:

| starts | middle first lasting hold, at 10 and at 1 | sooner (min in all) | later (min in all) | other integers |
|---|---|---|---|---|
| simulator GS8sq0r4 + GL8sq0r4, 122 | 22.50, 22.50 min | 5 (5.0) | 3 (5.0) | 0; 0 wrong by truth |
| field GS8q0l4 + GS8hq0l4, 136 | 12.25, 12.00 min | 4 (11.0) | 0 | 0 |
| Oregon (c-b), 98, against its case runs | 8.50, 8.50 min | 13 (18.0) | 0 | 0 |

- No start fixes in epochs 1 to 10.
- Where a start does not fix sooner, the float positions equal the base's to the byte up to the base's first fix.
- The settled error and the minutes over three sigmas are unchanged.
- Every lane admitted early carries the integer the base admits for it later.
- A start is sooner where a riper set passes 0.99 earlier (field 146_stpm by 8 min).
- A start is later where a fuller set is refused by the pair settle condition (simulator s33 by 3 min).

**The managing session's ruling:** the count stays at 10. At 1 s data the count lasts 10 s.
The user's counted constants at 1 s are listed in `gates/ge_port_2026-12-06/AT_ONE_SECOND.md`.

## 2026-12-26: `nl_pair_held_through_reference` run on the record's 788 receiver starts: ready to be armed

Engine m1222r50f, the starts of row GE11/BA11 with the key alone added; forecast `gates/userside_1221/FORECAST_refill_night.md`. 781 are the same bytes.

| start that moves | held satellite-epochs, at the end | last hour |
|---|---|---|
| 146_ascg, GPS alone (the case) | 855 to 1,414, 2 to 6 | 16.7 to 15.2 mm |
| 154_wtzz, GPS alone, 3 h | 1,117 to 1,904, 1 to 6 | 44.5 to 16.4 mm |
| 143_wuh2, two systems | 2,452 to 2,498, 10 to 10 | equal; 11.6 mm at most in between |
| 145_arht, 155_dav1, s02, s54 | equal | equal; 0.6 mm at most |

143_bake and 147_bake of the table of 2026-12-06 no longer meet it. Missed in the forecast: 1 mm for WUH2. State: proven, no harm measured. The network of day 147, whose returning station is tested by a receiver with these settings, is the same in all 43 files (engine m1223r50h).

## 2026-12-27: `nl_pair_held_through_reference` armed in the 14 reference files

On the word of the managing session as a proven defect fix. Second reader vrs-rover: agree, with the seven starts that move run again on today's files (0 held integers differ from the control). To do: the record's rerun on the files of the day, with the 80 regional starts that the 788 do not hold; a start that holds fewer satellites at its end, or whose last hour is worse by more than 5 mm, counts against it.
