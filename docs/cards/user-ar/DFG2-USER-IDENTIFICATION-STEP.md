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
  detection). Sent to the integration session.
- **dates in the text:** 2026-12-02 (short checks; moved here from card DFG; the managing session's ruling on the
  simulator bar)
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
