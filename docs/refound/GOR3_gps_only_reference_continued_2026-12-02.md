# GOR3: the GPS-only reference lineage, continued from card GOR2 (the night of 2026-12-01 to 02)

**STATUS**

- **id:** GOR3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR2 ([GOR2_gps_only_reference_continued_2026-12-01.md](GOR2_gps_only_reference_continued_2026-12-01.md), at 57.7 KB near the 60 KB bar), for the records of the GPS-only lineage from the night of 2026-12-01 to 02 on. First record: the contradicted-minutes grader corrected (a missing W statistic is "not judged") and the night's rows re-counted; the reference rows are unchanged and item E1's day 147 becomes 240 contradicted plus 54 not judged minutes. The night's further records: SMK's successors adopted (G3 and the identification step by the overnight rule); the code-bias seed fix adopted without a key; the whole-day check (every epoch emitted, simulator 0 wrong); five unarmed rows read and set side by side for the author. Afternoon of 2026-12-02: the L5 step's judged pieces merged (cards GL5, GL5U, L5T; nothing armed, eleven UNVALIDATED rows), engine int1201v identical to engine u on the GPS-only simulator, field day 145 and the GPS + Galileo simulator, the Debug suite 0 failed; the author's ruling that the network uses only its own biases.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none changed by this card's first record; the lineage's arming record stays in card GOR2 (the detector repair, the Sun frame correction, the product cache, the reader fixes, card SMK's key, card DFG gate 1; item E1 merged and not armed). Since 2026-12-02: `estimation.ambiguity_resolution.success_rate_replaces_sigma_gate` armed (card DFG item G3, ledger ARMED). Since 2026-12-02 also `estimation.innovation_identification` (card DFG's identification step, ledger ARMED). Since 2026-12-02 also the user pair test's final form (card DFG2 arm (b): nl_pair_sigma_test with nl_pair_settle_test, nl_pair_common_test and nl_pair_small_call_odds, ledger ARMED), the author's word.
- **code:** branch `int/2026-12-01`, worktree `D:/GnssProcessorSupport/worktrees/int1201`; engines in `D:/GnssProcessorSupport/gates/exe/x64-Release/` (`gnss_processor_int1201m.exe` the latest).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/`; tools and outputs in `runs_gps/_tools_gsr/` and `_tools_gsr/out/`.
- **source:** the managing session's overnight order of 2026-12-01 (the author's word, "Proceed with fixes and adoption for any bugs found") and its note of 2026-12-02 on the grader's defect.

**Outcome.** This card continues the record of the GPS-only lineage from card GOR2, which reached the size bar. Its first entry corrects the grader of contradicted minutes: a hold whose comparison run has no statistic is no longer counted as contradicted but reported apart. The night's reference counts do not change; item E1's day 147 falls from 293 to 240 contradicted minutes, with 54 minutes not judged.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-02: the contradicted-minutes grader corrected; the night's rows re-counted

The defect, the fix and its self-test are recorded in card HLA3 ([HLA3-SIGN-RELEASE-LIMIT.md](../cards/network-vehicle/HLA3-SIGN-RELEASE-LIMIT.md), section of 2026-12-02), which owns the rule. Contradicted minutes per day (143 to 147) with the corrected rule, against the third run `_rap_gsr_e_s15_n<doy>_6`:
- **The night's reference** (`_rap_sfc_n<doy>_6`; `_rap_usd_n<doy>_6` the same): 0, 34, 0, 0, 208, unchanged; 0 minutes not judged.
- **Item E1** (`_rap_e1_n<doy>_6`, the monitor on): 0, 34, 0, 0, 240, with 54 minutes not judged on day 147 (MAJU00MHL G14). Card GOR2's figure of 293 for that day becomes 240 plus 54 not judged.

## 2026-12-02: card DFG item G3 adopted in the GPS-only lineage (the overnight rule)

**Order and rule.** Item G3 of the overnight order: the search's success rate replaces the fixed 0.05 m position-sigma gate. The rule was registered before the starts: the key stays armed if the simulator start holds no wrong integer and the 85 fixing starts are not worse than card DFG gate 1's starts `agu3_rdfgx` on all three of settled, minutes to 10 cm and hold share. The starts ran at priority 2, ahead of the whole-day check's cold starts (the managing session's word).

**Build.** Merge of `user/fixing-gates-2026-12-01` through 6319b39 (`d640176`). It also brings dc4a8ad, the next item's identification step, which sits between G3's code and its card section; it is default off. The conflicts were mechanical: the ledger JSON keeps gate 1's armed row and adds the G3 row, and the generated files were regenerated. Arming `1790d81`: `estimation.ambiguity_resolution.success_rate_replaces_sigma_gate`, ledger ARMED, pinned with the user's other fixing keys; the seven GPS-only files change in the one key (`runs_gps/_tools_gsr/out/g3_lineage_check.txt`). Engine `gnss_processor_int1201n.exe`, sha256 608ce83753345515934a840c4a3730b043a50869db6884aa71104c4ad3f3f4e3.

**Starts** (the reference products with card SMK's, gate 1's and G3's keys set; every run exit 0):
- **Simulator start `_rap_g3ul_s_x`.** 2,492 held samples checked against truth, 0 wrong; pair-free 0 wrong.
- **The 85 fixing starts `agu3_rg3x`.** Settled 3.290 cm and minutes to 10 cm 41.5 (84), both equal to gate 1's starts. Minutes to 5 cm 61.5 (68) against 64.5 (69). Epochs with a hold 43.9 against 43.1 % (after the first hour 65.8 against 64.6 %); by day, 144: 55.0 against 43.9 %, 146: 48.3 against 43.3 %.
- **Per start.** Settled smaller at 5, larger at 2, equal at 78; minutes to 10 cm equal at all 84.
- **Starts that move by more than 1 cm:** one, ARHT on day 146, -1.31 cm. Next: WUH2 day 147 -0.79, WUH2 day 143 -0.54. No start is worse by more than 0.3 cm.

**Verdict by the registered rule:** no wrong hold on the simulator and the starts not worse on any of the three. The key stays armed. The reference starts from here: `agu3_rg3x` with `_rap_g3ul_s_x`.

**A process note.** The first queueing of these starts ran after the arm maker had stopped at its 900 s time limit, before writing its list. Nine empty tickets were queued and withdrawn (the three that ran had nothing to do). The arms were remade in full, and the 86 starts queued once.

## 2026-12-02: card DFG's identification step adopted in the GPS-only lineage (item 5, the overnight rule)

**Order and rule.** When the user's post-fit test acts on a phase row, it resets the satellite the innovations name, provided that satellite stands clear; otherwise the worst-row rule acts. The rule was registered before the starts: the key stays armed if the simulator start holds no wrong integer and the 85 fixing starts are not worse than card DFG item G3's starts `agu3_rg3x` on all three of settled, minutes to 10 cm and hold share. The starts ran at priority 2.

**Build.** The step (dc4a8ad, default off) came with G3's merge. Merge through 80c12eb (`d00d2e5`): its run-end line in `rt_engine.log` (eebf33d), card DFG section 14 and card DFG2. Arming `3760f38`: `estimation.innovation_identification`, ledger ARMED, pinned with the user's fixing keys; the seven GPS-only files change in the one key (`runs_gps/_tools_gsr/out/id_lineage_check.txt`). Engine `gnss_processor_int1201p.exe`, sha256 c572f6cf0c14ddbed1735511146ff7354b2d562270765aae96b921761ea4a1ef.

**Starts** (the reference products with card SMK's, gate 1's, G3's and this key set; every run exit 0):
- **Simulator start `_rap_idul_s_x`.** 2,492 held samples checked against truth, 0 wrong; pair-free 0 wrong. Card DFG2 records that the simulator bar of its short checks was mis-set for this form: the step acts only when the post-fit test acts, which it does not in the simulator arms.
- **The 85 fixing starts `agu3_ridx`.** Settled 3.290 cm, minutes to 10 cm 41.5 (84), minutes to 5 cm 61.5 (68), epochs with a hold 43.9 % (after the first hour 65.8 %), each equal to G3's starts; by day, 144: 57.8 against 55.0 %.
- **Per start.** Settled smaller at 4, larger at 3, equal at 78; minutes to 10 cm equal at all 84.
- **Starts that move by more than 1 cm:** three, all WUH2 and all better: day 144 -2.68, day 145 -1.47, day 143 -1.02 cm. Next: WUH2 day 146 -0.32, BAKE day 145 +0.23. No start is worse by more than 0.3 cm.

**Verdict by the registered rule:** no wrong hold on the simulator and the starts not worse on any of the three. The key stays armed. The reference starts from here: `agu3_ridx` with `_rap_idul_s_x`.

## 2026-12-02: the satellite code-bias seed fix adopted without a key (card EPC)

**The defect.** Found on the student's Nome runs, fixed by the performance session. A satellite code-bias state born after the first epoch was seeded with the previous epoch's receiver clock. On a receiver whose clock drifts (the Nome PolaRx5S moves about 2.5 km per 30 s), the state started kilometres off; its row was excluded and the state never updated. The fix (556ec4a) seeds it against this epoch's clock, with one owner for that clock (`seedClockShift` in `measurement/Seeds`) and one coverage rule (`codeBiasPublished` in `measurement/RowRules`).

**Who it affects.** A single receiver with `estimate_sat_biases` on, uncovered code signals and a drifting or stepping clock. Every reference golden has `estimate_sat_biases` false, so none runs the corrected path.

**The performance session's quick test.** Two unit cases fail before and pass after (seeded at 2,504 m and at 299,796 m against the true 4 m). The Nome day excludes 0 code rows instead of 71,966 and makes 1.01 filter updates per epoch instead of 26, with positions equal to 0.01 cm and wall time 237 to 87 s. Five 2 h pairs are byte-identical in products and every trace: the GPS-only field and simulator arms, the GPS + Galileo field reference, the frozen field lineage and the BeiDou lineage.

**On this branch.**
- **Cherry-picks.** 556ec4a (`6d5b323`) and card EPC's section e987107 (`70f7e8d`) only, not the perf branch's other commits. Card EPC's file was taken as it stands on the perf branch at e987107, so that the card's record matches its owner's.
- **Engine.** `gnss_processor_int1201r.exe`, sha256 d71d68f247b0fd13c85508ac90a96d537d14b188b96754f44983687b1830c3ec, built from `d7e692c` (the fix, the post-fit code test's merge at ac897a8 default off, and the ledger note on `processing.eigen_threads`).
- **Identity pair.** Engine r against engine q, the GPS-only files as they run, 2 h, the simulator and 2026 day 145 (`runs_gps/_rap_rid_{q,r}_{s,n145}_2h`, `_tools_gsr/out/rid_*.txt`): RESULT IDENTICAL on both.
- **Adopted as it is, without a key.**

**Engine q against engine p** (the condition the managing session set for using engine q, built from `40510ea` with the post-fit code test merged default off): the 2 h simulator and day 145 pair (`_rap_qid_{p,q}_*_2h`) is RESULT IDENTICAL on both, and `nom_n4_verify --whole` and `nom_epoch_lint` pass on the merged tree. That merge came ahead of the code test's own checks because its four ring-fix field declarations make the structure check pass on the branch (the rehost-frame session's note of 2026-12-02).

## 2026-12-02: two unarmed rows, the settle test alone and E1's second round with the settle test (not armed)

**Order.** The managing session's word: run as E1's row was, the key on in the arm configs only, no arming commit and no automatic rule; it reads them. Merge of `qc/gf-burst-2026-12-01` at bd91fae (`81c1dd8`; E1's second round 4372e6d, the post-fit slip flag's t form 5e96989, the settle test 9ae1bb7; every key default off). Engine `gnss_processor_int1201o.exe`, sha256 2339119a8f16951e4afc6d139c2e1df8b32957f21cbc61cad7b07ed0c1fbc0b9. Identity with every new key off against engine n (2 h, the simulator and day 145): RESULT IDENTICAL on both.

**What the starts carry.** Both rows' starts were made from the rows' own network files when the lineage's user keys were card SMK's, gate 1's and G3's, without the identification step. Their reference is therefore `agu3_rg3x`, not `agu3_ridx` (the managing session's note). Grader `runs_gps/_tools_gsr/rows_grade.py` (outputs `out/rows_grade_st.txt`, `out/rows_grade_e1b.txt`); contradicted minutes with the corrected grader.

**Row 1, the settle test alone** (`network.ring_fix.settle_test`; networks `_rap_st_{s,lad_s,n143..n147}_6`, starts `agu3_rstx`; against the reference networks and `agu3_rg3x`).
- **Simulator.** 215,969 held link-epochs right, 0 wrong. **Ladder:** 0 wrong by the slip-aware rule, 9 of 9 slips flagged at their epoch.
- **Decisions delayed.** Base decisions made later on the same integers, per day 143 to 147: 13, 17, 17, 18, 40. Their median is 0.5 to 1.5 minutes; the longest by day are 2.5, 2.0, 12.5, 8.0 and 18.5 minutes. Candidate rows refused for settle per day: 17, 33, 36, 40, 85. Two of day 147's decisions are not made within 60 minutes.
- **Held share.** Hours 3 to 6 within 0.03 point of the reference on every day; hours 1 to 3 within 0.07 point.
- **Contradicted minutes.** 0, 34, 0, 0 on days 143 to 146, as the reference. On day 147, 30 against 208, with 34 minutes not judged.
- **Day 147 at MAJU00MHL.**
  - **G01:** held on -48 / -98 from 00:26 in both runs and released at 03:24. The reference decides it again at 03:38 on -47 / -97; that later decision is the grader's evidence that the first hold was contradicted (176 minutes). The settle test refuses that re-decision five times (03:38 to 03:40), and the link is not decided again. The 176 minutes leave the count without the hold having changed; the drop is an artefact of the count, not a repair.
  - **G30:** decided on the right -39 / -79 at 04:57 (reference 04:48); the reference's later false sign release at 05:22 does not happen.
  - **G06:** decided -142 / -190 at 03:55 and released by the sign test at 04:29 (the reference keeps it). It is decided again one cycle off, -141 / -189, at 04:51; these are the 34 not-judged minutes.
- **Starts.** Pooled settled 3.285 against 3.290 cm; minutes to 10 cm 41.5 (84); to 5 cm 62.0 (67) against 61.5 (68); hold share 43.9 %. Per start: 17 smaller, 17 larger, 51 equal. Every move over 0.5 cm is on day 147: UTQI +1.78, POHN +1.12, BADG -1.02, KOKB -0.76 cm.

**Row 2, E1's second round with the settle test** (`network.ring_fix.postfit_monitor` and `settle_test`; networks `_rap_e1b_*_6`, starts `agu3_re1bx`; against row 1's networks and starts, and against `agu3_rg3x`).
- **Simulator.** 215,960 right, 0 wrong. **Ladder:** 0 wrong, 9 of 9 flagged at their epoch.
- **Releases.** E1's tiers on day 144: 1 level release; day 147: 1 gross, 1 level. On day 145 the four fixed-rule releases of row 1 are not made.
- **Decisions and held share.** Equal to row 1 except days 145 (6 later decisions, up to 16 minutes) and 147 (8, up to 1.5 minutes). Held share within 0.04 point of row 1 on every day.
- **Contradicted minutes.** As row 1: 0, 34, 0, 0, 30, with 34 not judged on day 147.
- **Day 147 at MAJU00MHL.**
  - **G01:** released by the gross fallback at 03:22, decided again at 03:50 on -47 / -97, released by the sign test at 04:24.
  - **G30:** released by the level tier at 04:00 and decided again on the right -39 / -79 at 04:59, held to the end. E1 alone decided the wrong -38 / -78 at 04:10.
  - **G06:** as in row 1.
- **Starts.** Pooled settled 3.270 cm; minutes to 10 cm 41.5 (84); to 5 cm 62.0 (67); hold share 44.4 % (after the first hour 66.7 %).
  - Against row 1: 17 smaller, 22 larger, 46 equal; no start moves by more than 0.5 cm.
  - Against `agu3_rg3x`: every move over 0.5 cm is on day 147: UTQI +1.80, BADG -0.99, POHN +0.98, KOKB -0.70 cm.

**Not armed.** Both rows wait for the managing session's reading.

## 2026-12-02: the unarmed row of E2's second round, the post-fit slip flag on float links (not armed)

**Build.** Merge of `qc/gf-burst-2026-12-01` through efcab4b (`3c49fc3`; d003103, `network.raim_postfit_slip`, default off). Engine `gnss_processor_int1201q.exe`, sha256 8a2d5045fbb5d1bbe4919a1bb6e7b8c1777ea0eca45af3a10c1bac819099bf6c, built from `40510ea` (the merge at ac897a8 included); identical to engine p with every new key off (section above).

**The row.** `network.raim_postfit_slip` on in the arm configs only; the geometry-free jump trigger stays on. Networks `_rap_e2_{s,lad_s,n143..n147}_6`, starts `agu3_re2x`. The starts carry the four user keys adopted now (card SMK, gate 1, G3, the identification), so their reference is `agu3_ridx`. Networks against the reference of the night. Grader `rows_grade.py`, output `out/rows_grade_e2.txt`.
- **Simulator.** 215,959 held link-epochs right, 0 wrong. **Ladder:** 0 wrong by the slip-aware rule, 9 of 9 slips flagged at their epoch.
- **Float flags** (tier T2_postfit_slip, event phase_reset) per day 143 to 147: 8, 4, 13, 8, 13. Of these, 4, 1, 7, 2 and 5 are at the five high-latitude stations (REYK, SYOG, CHUR, CAS1, SCTB). They are spread over the hours, none above 3 at the five stations in any hour (out/rows_grade_e2.txt).
- **What the flagged float links did next.** No flagged link was later decided on other integers than the reference's, so no flag prevented a wrong decision on these days. Per day:
  - Decided on the reference's integers (a right decision, delayed or not): 5, 2, 8, 2, 9.
  - Not decided within 60 minutes in either run: 3, 2, 3, 6, 3.
  - Decided in the reference but not within 60 minutes in the row: 0, 0, 2, 0, 1.
- **Decisions delayed against the reference:** 2, 2, 3, 6, 17 (median 0.5 to 8.2 minutes, the longest 16 minutes on day 144).
- **Held share.** Hours 3 to 6 within 0.02 point of the reference on every day; hours 1 to 3 within 0.01 point.
- **Contradicted minutes** (corrected grader): 0, 34, 0, 0, 208, as the reference.
- **Starts.** Pooled settled 3.290 cm, minutes to 10 cm 41.5 (84), to 5 cm 61.5 (68), as `agu3_ridx`; epochs with a hold 44.2 against 43.9 % (after the first hour 66.2 against 65.8 %). Per start: 26 smaller, 28 larger, 31 equal. One move over 0.5 cm: BAKE day 145, -0.52 cm.

**Not armed.** The row waits for the managing session's reading. On these days the flag acts on float links only, about two a day at the high-latitude stations; it changes no integer and moves no grade.

## 2026-12-02: the unarmed row of the post-fit code test (the G06 item; not armed)

**Order.** The managing session's word, confirmed to this session directly before the runs. Merge of `qc/gf-burst-2026-12-01` at 8c7ea60 (`0f4f5f9`; 9fa0f8a, `network.raim_postfit_code` default off). Engine `gnss_processor_int1201s.exe`, sha256 c8d6221a9147e7e1028a0edc7fd2f73420374603b8a14f8516206ec0a370fc75 (it also carries the code-bias seed fix); identical to engine r with every new key off on the 2 h simulator and day 145 (RESULT IDENTICAL).

**The row.** The key on in the arm configs only. Networks `_rap_ct_{s,lad_s,n143..n147}_6` against the reference of the night; starts `agu3_rctx` on the row's own products, carrying the four user keys adopted now, against `agu3_ridx`. Graders `rows_grade.py` and `ct_grade.py` (outputs `out/rows_grade_ct.txt`, `out/ct_grade.txt`).
- **Simulator.** 216,001 held link-epochs right, 0 wrong. **Ladder:** 0 wrong by the slip-aware rule, 9 of 9 flagged at their epoch.

**The code test's own counts per day:**

| Day | Lines of sight left out | Taken back next epoch | Unmarked screen declarations | Most frequent satellite |
|---|---|---|---|---|
| 143 | 135 | 91 | 0 | G22 23 |
| 144 | 150 | 117 | 1 | G20 14 |
| 145 | 150 | 111 | 3 | G13 32 |
| 146 | 135 | 101 | 3 | G13 19 |
| 147 | 195 | 90 | 3 | G13 79 |

In every day, 0 lines of sight were left beyond the critical value at the re-solve budget.

**Emit marks** (marked epochs of the products, row against the reference): 121 / 121, 125 / 125, 188 / 121, 317 / 321, 258 / 259 on days 143 to 147. Day 145 has 67 more marked epochs, all phase-bias counter steps (5,304 against 5,102 steps); it has no clock or satellite discontinuity bump, where the reference has one. Day 146 has 4 such bumps against 1.

**Held share.** Hours 3 to 6 within 0.06 point of the reference. Hours 1 to 3: day 145 -0.20, day 146 -0.57 point.

**Decisions.** More base decisions are made later or not matched on the same integers: on day 146, 111 later (median 2 minutes) and 300 not matched within 60 minutes. The matching is by the integers in each run's frame, so a frame expressed differently in the row also counts as not matched. These counts are an upper bound on refused decisions, not a count of them.

**Contradicted minutes** (corrected grader): 0, 34, 0, 0, 208, as the reference.

**The users and card SMK's G06 cases.**
- **The reference starts.** They see the single-satellite G06 mark at 8 starts on day 145 (kept 7, refused 1), 8 on day 146 (kept 7, refused 1) and 8 on day 147 (kept 6, refused 2), besides marks of G01, G03, G08, G15, G17 and G21.
- **With the code test.** The users see no G06 mark on any day. On days 145 and 146 they see no mark at all; on day 147 only G17 at 6 starts, all refused (as in the reference); on day 143 the same 22 marks as the reference. The mark-keep key therefore acts on no G06 case: it keeps 0 satellites on days 145 to 147, against 7, 7 and 6 in the reference.
- **The 85 starts.** Pooled settled 3.230 against 3.290 cm; minutes to 10 cm 41.5 (84) as the reference; to 5 cm 62.0 (69) against 61.5 (68); epochs with a hold 45.4 against 43.9 % (after the first hour 68.2 against 65.8 %). Per start: 36 smaller, 35 larger, 14 equal.
- **Moves over 0.5 cm:** POHN day 146 +2.09 (the one start worse by more than 0.3 cm), CHTI day 146 -1.72, BADG day 147 -1.71 cm.

**Not armed.** The row waits for the managing session's reading.

## 2026-12-02: the night's whole-day check (item 5; no bar, for the managing session and the author)

**Networks.** 24 h on 2026 days 143 to 147 and the simulator (from 00:31), engine `gnss_processor_int1201m.exe` (sha256 04889cee07a232880fb803c8d4dc5895f4dd1f8a9ba5f405799b0a5256c427a5) with the GPS-only files as they ran at 22:58 (the held-link monitor off). Runs `runs_gps/_rap_wd_{n143..n147,s}_24`, priority 4, at most three at once: the first measured 16.4 GB peak working set and 31.6 minutes on a machine of 128 GB. Every run exit 0. Grader `runs_gps/_tools_gsr/wd_grade.py` (output `out/wd_grade.txt`; the run-end candidate lines per bed in `out/wd_runend_<bed>.txt`).

| Bed | Epochs emitted | Withheld | Marked epochs (counter steps) | Held share by 3 h block (%) |
|---|---|---|---|---|
| 143 | 2,880 of 2,880 | 0 | 130 (phase 4,820, code 31, clock 5, bump 5) | 65.9 87.0 87.8 85.8 85.9 88.5 86.4 86.6 |
| 144 | 2,880 of 2,880 | 0 | 136 (phase 4,950, code 20, clock 1, bump 1) | 66.6 88.0 87.2 86.0 85.7 87.1 86.3 86.0 |
| 145 | 2,880 of 2,880 | 0 | 131 (phase 5,126, code 30, clock 3, bump 3) | 64.6 86.5 87.0 84.8 85.4 87.2 85.5 83.2 |
| 146 | 2,880 of 2,880 | 0 | 330 (phase 7,702, code 29, clock 4, bump 4) | 58.2 88.0 87.3 86.3 86.1 87.7 85.9 85.6 |
| 147 | 2,880 of 2,880 | 0 | 268 (phase 5,658, code 28, clock 3, bump 3) | 64.5 86.4 85.6 85.5 85.8 87.5 86.4 86.4 |
| simulator | 2,818 (from 00:31) | 0 | 793 (phase 7,626, code 1,992, clock 47, bump 17, datum change 1) | 60.9 90.6 90.8 90.7 90.8 91.1 91.7 89.4 |

- **Heartbeat.** "ok" at every epoch of every bed.
- **Simulator truth audit.** 981,862 held link-epochs right, 0 wrong, 0 wrong decisions.
- **Hourly held share from hour 3** lies between 82.7 and 90.6 % on every field day; its lowest hours are day 145's hour 24 (82.7) and day 147's hour 14 (83.6).

**Run-end counters that are not zero** (lines of the last epoch with a non-zero count set before a word of failure, withholding, refusal, drop or expiry):
- **The measurement admission's response:** 20, 5, 10, 5 and 15 channel-epochs withheld (days 143 to 147), with the matching pruned states.
- **One rejection at birth** on days 143 and 146 (of 3,502 screenings).
- **Gross line-of-sight releases:** 5, 1, 3, 4, 3, against 0 expiries every day.
- **Signal-band losses** while the line of sight stayed present: 481 to 702 a day, most regained within 5 epochs.
- **The chain's re-host edge releases:** 46, 44, 56, 116, 68; returning edge releases 4 to 8 a day.
- **The sign release's episodes:** 53 (51 released) on day 144, 53 (52) on day 146, 64 (60) on day 147.
- **Stale-gap prior drops:** about 5,000 a day.

**Users.** The 17 held-out receivers started cold at 03:00, 09:00, 15:00 and 21:00 for 3 h on each day's 24 h products. At the managing session's word of 03:30 they were re-made with the user state adopted by then: card SMK's key, gate 1, G3 and the identification step, on engine `gnss_processor_int1201p.exe`. The user-side keys do not change the network products. Runs `_rap_wdv_<doy>_<site>_<hh>`, priority 4; 339 of 340 field starts ran. SCRZ00BOL on day 144 at 21:00 processed 0 epochs: no observation epoch of that file overlaps the product stream then (a gap in the station's data, not an engine failure). The five starts run earlier on engine m with the older user state (`wdu_*`) are kept as a note, not counted.

| Start | Settled (cm) | Minutes to 10 cm (reached) | Minutes to 5 cm (reached) | Hold share (%) | Settled by day 143 to 147 (cm) |
|---|---|---|---|---|---|
| 03:00 | 3.29 | 41.5 (84 of 85) | 61.5 (68) | 43.9 | 2.41 2.36 3.02 4.04 3.43 |
| 09:00 | 3.35 | 52.0 (81 of 85) | 80.0 (68) | 45.0 | 2.99 3.27 3.60 3.90 2.87 |
| 15:00 | 2.83 | 47.0 (81 of 85) | 76.75 (68) | 44.4 | 3.45 3.48 2.40 2.69 3.02 |
| 21:00 | 2.72 | 36.5 (80 of 84) | 69.25 (70) | 46.4 | 2.60 2.40 2.73 2.30 3.52 |

The simulator start settles at 2.07, 3.73, 3.11 and 6.57 cm (minutes to 10 cm 70.0, 42.0, 64.0, 63.5) at the four start times. The 03:00 field starts equal the identification's reference starts `agu3_ridx` (the same products' first 6 h and the same keys).

## 2026-12-02: the unarmed row of card GFI2, the hybrid form of the GF jump trigger at m = 4 (not armed)

**Order.** The managing session's word, confirmed to this session directly. Merge of `qc/gf-iono-2026-12-01` at 05ef715 (`5eb157a`; 69c32d5, 9d25e55, ea1cdfb, `network.cycle_slip.gf_arc_jump_hybrid_m` default off). Engine `gnss_processor_int1201t.exe`, sha256 17445e2fa2b8744bcb5216f8e13bc00425153f49c4e0cc7b7d90c577295b66a7; identical to engine s with every new key off on the 2 h simulator and day 145 (RESULT IDENTICAL; stdout differs in one timing warning).

**The row.** `network.cycle_slip.gf_arc_jump_hybrid_m` = 4 in the arm configs only. The key replaces the fixed-floor trigger's decision on the same arcs; the re-seed and the refloat response are unchanged. Networks `_rap_hy_{s,lad_s,n143..n147}_6` against the reference of the night; starts `agu3_rhyx` with the four user keys adopted now, against `agu3_ridx`. Graders `rows_grade.py`, `hy_grade.py` (outputs `out/rows_grade_hy.txt`, `out/hy_grade.txt`).
- **Simulator.** 215,511 held link-epochs right, 0 wrong. **Ladder:** 0 wrong by the slip-aware rule, 9 of 9 slips flagged at their epoch.

**Flags by detector and held share** (network / the five high-latitude stations REYK00ISL, SYOG00ATA, CHUR00CAN, CAS100ATA, SCTB00ATA):

| Day | GF jump flags, reference | GF jump flags, row (with the IF term) | MW flags, row = reference | IF-TD flags, row = reference | Held share h3-6, reference / row | At the five stations, reference / row |
|---|---|---|---|---|---|---|
| 143 | 397 / 238 | 88 / 24 (78) | 352 / 2 | 68 / 7 | 87.13 / 87.89 | 83.52 / 89.51 |
| 144 | 363 / 210 | 90 / 11 (78) | 296 / 3 | 76 / 1 | 87.89 / 88.54 | 84.60 / 90.46 |
| 145 | 621 / 493 | 81 / 22 (75) | 309 / 8 (reference 311 / 10) | 74 / 16 | 86.74 / 87.56 | 79.80 / 86.88 |
| 146 | 799 / 638 | 110 / 30 (96) | 371 / 19 | 81 / 11 | 87.61 / 88.22 | 84.67 / 90.43 |
| 147 | 919 / 667 | 78 / 34 (68) | 263 / 16 | 43 / 8 | 86.59 / 88.48 | 73.01 / 87.72 |

The run end also counts 365 to 403 steps a day with p below alpha that no integer pair fits better than no slip; these are not flagged. Held share in hours 1 to 3: +0.18, -0.84, +0.84, +0.01 and +0.93 point.

**Contradicted minutes** (corrected grader): 0, 34, 0, 0, 208, as the reference; no link's minutes rise. The weak spot named by the dense-network session, a slip missed on a link of the IF-TD reference satellite, shows no contradicted minutes on these days.

**Decisions.** Fewer decisions a day (946, 939, 935, 874, 922 against 973, 967, 964, 897, 989), because fewer re-levels follow fewer flags; matched by integers, many base decisions are not met within 60 minutes. The matching is frame-dependent, as noted for the code row.

**The 85 fixing starts.** Pooled settled 3.220 against 3.290 cm; minutes to 10 cm 41.75 against 41.5 (84 in both); to 5 cm 61.0 (69) against 61.5 (68); epochs with a hold 45.8 against 43.9 % (after the first hour 68.8 against 65.8 %). Per start: 47 smaller, 32 larger, 6 equal. Moves over 0.5 cm: POHN day 146 +2.15, CHTI day 146 -1.76, BADG day 147 -1.65, SCRZ day 143 -1.48 cm; UTQI day 145 is also worse by more than 0.3 cm.

**Not armed.** The arming is the author's decision.

## 2026-12-02 (morning): the five unarmed rows side by side

For the managing session and the author. All rows ran on the GPS-only files with one key, or two, on in the arm configs only; each section above holds the details. Networks are read against the night's reference (`_rap_usd_s_6`, `_rap_usd_lad_s_6`, `_rap_sfc_n<doy>_6`). Contradicted minutes use the corrected grader.

**What each row is and what its starts carry:**

| Row | Key(s) on | Engine | User keys of its starts | Start set compared with |
|---|---|---|---|---|
| A. settle test | `network.ring_fix.settle_test` | int1201o | SMK, gate 1, G3 | `agu3_rg3x` |
| B. held-link monitor, second round, with the settle test | `network.ring_fix.postfit_monitor`, `settle_test` | int1201o | SMK, gate 1, G3 | `agu3_rg3x` |
| C. post-fit slip flag, second round | `network.raim_postfit_slip` | int1201q | SMK, gate 1, G3, identification | `agu3_ridx` |
| D. post-fit code test | `network.raim_postfit_code` | int1201s | SMK, gate 1, G3, identification | `agu3_ridx` |
| E. jump-trigger hybrid, m = 4 | `network.cycle_slip.gf_arc_jump_hybrid_m` | int1201t | SMK, gate 1, G3, identification | `agu3_ridx` |

**Networks:**

| | Reference | A | B | C | D | E |
|---|---|---|---|---|---|---|
| Simulator wrong held (right) | 0 (216,000) | 0 (215,969) | 0 (215,960) | 0 (215,959) | 0 (216,001) | 0 (215,511) |
| Ladder wrong held, slips flagged at their epoch | 0, 9 of 9 | 0, 9 of 9 | 0, 9 of 9 | 0, 9 of 9 | 0, 9 of 9 | 0, 9 of 9 |
| Held share h3-6, days 143 to 147 (%) | 87.13 87.89 86.74 87.61 86.59 | 87.12 87.86 86.72 87.59 86.61 | 87.12 87.86 86.72 87.59 86.65 | 87.12 87.88 86.74 87.60 86.56 | 87.07 87.89 86.68 87.55 86.55 | 87.89 88.54 87.56 88.22 88.48 |
| Contradicted minutes, days 143 to 147 | 0 34 0 0 208 | 0 34 0 0 30 (+34 not judged) | 0 34 0 0 30 (+34 not judged) | 0 34 0 0 208 | 0 34 0 0 208 | 0 34 0 0 208 |
| Flags or releases by kind, days 143 to 147 | fixed-rule releases 0 2 4 0 3 | settle refusals (rows) 17 33 36 40 85; decisions delayed 13 17 17 18 40 | E1 releases: day 144 1 level, day 147 1 gross and 1 level; settle refusals as A | float flags 8 4 13 8 13 (at the five stations 4 1 7 2 5) | code-outs 135 150 150 135 195; taken back 91 117 111 101 90; unmarked declarations 0 1 3 3 3 | GF flags 88 90 81 110 78 against 397 363 621 799 919 |

**The 85 fixing starts** (each against its own comparison set; the pair under each row is row / comparison):

| | A | B | C | D | E |
|---|---|---|---|---|---|
| Settled (cm) | 3.285 / 3.290 | 3.270 / 3.290 | 3.290 / 3.290 | 3.230 / 3.290 | 3.220 / 3.290 |
| Minutes to 10 cm (reached) | 41.5 / 41.5 (84) | 41.5 / 41.5 (84) | 41.5 / 41.5 (84) | 41.5 / 41.5 (84) | 41.75 / 41.5 (84) |
| Minutes to 5 cm (reached) | 62.0 (67) / 61.5 (68) | 62.0 (67) / 61.5 (68) | 61.5 (68) / 61.5 (68) | 62.0 (69) / 61.5 (68) | 61.0 (69) / 61.5 (68) |
| Epochs with a hold (%) | 43.9 / 43.9 | 44.4 / 43.9 | 44.2 / 43.9 | 45.4 / 43.9 | 45.8 / 43.9 |
| Starts moving over 0.5 cm | day 147: UTQI +1.78, POHN +1.12, BADG -1.02, KOKB -0.76 | day 147: UTQI +1.80, BADG -0.99, POHN +0.98, KOKB -0.70 | BAKE 145 -0.52 | POHN 146 +2.09, CHTI 146 -1.72, BADG 147 -1.71 | POHN 146 +2.15, CHTI 146 -1.76, BADG 147 -1.65, SCRZ 143 -1.48 |

**Notes for the reading.**
- **A's and B's contradicted minutes on day 147.** They fall to 30 because MAJU00MHL G01's 176 minutes leave the count. The settle test refuses the re-decision that the grader takes as evidence; the wrong hold from 00:26 to 03:24 is unchanged. That fall is not a gain.
- **What the settle test changes.** It decides MAJU00MHL G30 on the right integers 9.5 minutes later and avoids the reference's false sign release at 05:22. It releases G06 at 04:29 and decides it again one cycle off (34 minutes not judged).
- **D.** It takes card SMK's G06 marks out of the users' stream on days 145 to 147: the users see 0 G06 marks against 8 starts a day in the reference, so the mark-keep key keeps no G06 there. It adds 67 marked epochs on day 145.
- **E.** It raises held share by 0.6 to 1.9 points over the network and by 6 to 15 points at the five high-latitude stations, with no rise in contradicted minutes and the simulator and ladder clean.
- **Shared start moves.** D and E share their largest start moves (POHN day 146 worse, CHTI day 146 and BADG day 147 better): their common products differ from the reference in the same way at those starts.

**Correction to the last note (same morning).** That D and E share their largest start moves is measured; why is not. It may come from the two keys acting alike at those starts. It may also come from what engines s and t share beyond their 2 h identity pairs (the code-bias seed fix and the code test's merge, both identical to the earlier engines over 2 h only). Row C, on engine q, shows no such moves. A 6 h key-off run of day 146 and 147 on engine t against the reference would separate the two; it has not been run.

**To do for the grader (2026-12-02, the managing session's word):** a hold whose only evidence of contradiction is the run's later decision needs a second witness, so that a change which delays or refuses that decision (the settle test on day 147, MAJU00MHL G01) cannot remove a wrong hold from the count; recorded in card HLA3, not built.

## 2026-12-02 (morning): the control for rows D and E, engine t with every new key off

**Order.** The managing session's word: before rows D and E can be read, separate their shared start moves (POHN day 146 worse by about 2.1 cm, CHTI day 146 and BADG day 147 better by about 1.7 cm) between the keys and what engines s and t carry beyond them. Between engine q (row C) and engine t, the code changes are three: the satellite code-bias seed fix (`6d5b323`), the post-fit code test's second round (merge `0f4f5f9`, default off) and card GFI2's merge (`5eb157a`, default off).

**The control.** Engine `gnss_processor_int1201t.exe` with every new key off (the GPS-only files as they stand), 2026 days 146 and 147 for 6 h (`runs_gps/_rap_tc_n{146,147}_6`), and those two days' 34 fixing starts on its products with the adopted user state (`agu3_rtcx`). Priority 3.
- **Products.** Identical to the night's reference networks on both days (`products.txt`, 162,017 lines each, from the first epoch to the last). The network traces are identical too. Only the built-in user's traces and logs differ, because that user now carries the adopted user keys (`out/tc_n146.txt`, `out/tc_n147.txt`).
- **Starts.** All 34 are byte-identical in their traces to `agu3_ridx`. POHN day 146 7.38, CHTI day 146 5.70, BADG day 147 3.60 cm, as in the reference.

**Reading.** The three starts do not move in the control, so the moves of rows D and E belong to their keys, not to what the two engines carry beyond them. Rows D and E stand as read against `agu3_ridx`. The correction to the five-row table's last note is resolved: the shared moves are the keys' own, by two mechanisms that change the products at those starts alike. Why the two keys act alike there is not traced.

## 2026-12-02 (morning, later): the five-row table re-counted with the two grader corrections

**The corrections** (the rehost-frame session's diagnosis; tools only, no run):
- **Contradiction evidence.** A later decision is evidence against an earlier hold only if it stands itself, 30 minutes as a chord (card HLA3, section of this morning).
- **Marks.** A phase-counter step at a record whose `signal_integer` is 0 (now or at the previous epoch) is the ring fix's unsettled-steps rule, reported apart, not a mark (`wd_grade.products_scan`).
- **Checks.** Unit checks on made-up cases (`runs_gps/_tools_gsr/check_graders.py`, PASS). The re-count: `recount_rows.py`, output `out/recount_rows.txt`.

**The rows' earlier columns** (this card's table of the same morning) stand as recorded. The corrected columns, days 143 to 147:

| Row | Contradicted min, earlier | Contradicted min, corrected (not judged) | Marked epochs, earlier | Marked epochs, corrected | Unsettled steps (corrected scan) |
|---|---|---|---|---|---|
| Reference | 0 34 0 0 208 | 0 34 0 0 30 (0) | 121 125 121 321 259 | 5 2 4 6 5 | 4,800 4,922 5,100 7,668 5,632 |
| A settle test | 0 34 0 0 30 (+34 nj) | 0 34 0 0 30 (34 on day 147) | not counted | 5 2 4 6 4 | as the reference |
| B monitor + settle | 0 34 0 0 30 (+34 nj) | 0 34 0 0 30 (34 on day 147) | not counted | 5 2 4 6 4 | as the reference |
| C post-fit flag | 0 34 0 0 208 | 0 34 0 0 30 (0) | not counted | 5 2 4 6 4 | as the reference |
| D code test | 0 34 0 0 208 | 0 34 0 0 30 (0) | 121 125 188 317 258 | 5 2 3 8 4 | 4,800 4,912 5,304 7,594 5,618 |
| E hybrid | 0 34 0 0 208 | 0 34 0 0 30 (0) | not counted | 6 2 5 5 6 | 4,962 5,294 5,092 7,702 5,672 |

**What changes in the reading.**
- **Day 147, every set.** The remaining contradicted holds are the same everywhere: KRGG00ATF G23 on day 144 (34 minutes) and BOGT00COL G03 on day 147 (30 minutes). MAJU00MHL G01 no longer counts in any set.
- **Rows A and B.** They add 34 not-judged minutes on day 147 (MAJU00MHL G06, released by the sign test and decided again one cycle off).
- **Row D's 67 extra marked epochs on day 145** were unsettled steps of G18, after a first decision one epoch later than in the reference. With them set apart, row D has 3 marked epochs that day against 4, and 8 against 6 on day 146.
- **The earlier marked-epoch counts of the whole-day check** (130 to 330 a field day) include unsettled steps in the same way; their corrected count is not re-run here.

**The whole-day check's marked epochs with the corrected scan** (the earlier counts, 130 to 330 a field day, stand as recorded; they include the unsettled steps):

| Bed | Marked epochs, corrected | Steps that are marks | Unsettled steps |
|---|---|---|---|
| 143 | 14 | phase 20, code 31, clock 5, satellite bump 5 | 4,800 |
| 144 | 13 | phase 28, code 20, clock 1, bump 1 | 4,922 |
| 145 | 14 | phase 26, code 30, clock 3, bump 3 | 5,100 |
| 146 | 15 | phase 34, code 29, clock 4, bump 4 | 7,668 |
| 147 | 14 | phase 26, code 28, clock 3, bump 3 | 5,632 |
| simulator | 33 | phase 2, code 1,992, clock 47, bump 17, datum change 1 | 7,624 |

The unsettled steps of the 24 h runs equal those of the 6 h reference runs: they all fall in the first hours.

## 2026-12-02 (morning): the unarmed row of the user's narrow-lane pair test with three conditions (card DFG2, arm (b); not armed)

**Order.** The managing session's word, confirmed to this session directly. Merge of `user/pair-settle-2026-12-02` at 01981d3 (`00a752f`: be2ecf3, the settle and common-fraction conditions; 01981d3, the small-call rule; three keys default off, read only with `nl_pair_sigma_test`), and card DFG2's text through 31de15a (`57b501b`). Engine `gnss_processor_int1201u.exe`, sha256 a07c5c4934ea3a51b7985df3ff9367e17b8a88ee32ac7134067d609af07e8bf8; identical to engine t with the keys off on the 2 h simulator and day 145 (RESULT IDENTICAL).

**The row.** User starts only, on the reference products: the 85 fixing starts and the simulator start, built on `agu3_ridx` and `_rap_idul_s_x` with four keys set in the arm configs only: `estimation.ambiguity_resolution.nl_pair_sigma_test`, `nl_pair_settle_test`, `nl_pair_common_test` and `nl_pair_small_call_odds`. The class tables are unset (every receiver on its formal sigma), `gate_alpha` stays at 0.01 and the wide-lane form stays off. Starts `agu3_rpbx`, `_rap_pbul_s_x`; control `agu3_ridx`. Graders `fix_grade.py` and `held_int_diff.py` (link-epochs held in both runs with the same pivot whose ambiguities differ by half a cycle or more).

| | Arm (b) | Control `agu3_ridx` |
|---|---|---|
| Settled (cm) | 2.395 | 3.290 |
| Minutes to 10 cm (reached) | 40.75 (84) | 41.5 (84) |
| Minutes to 5 cm (reached) | 55.0 (71) | 61.5 (68) |
| Epochs with a hold (%) | 65.0 | 43.9 |
| After the first hour (%) | 95.0 | 65.8 |
| Settled by day 143 to 147 (cm) | 2.28 2.34 2.12 3.43 2.41 | 2.41 2.36 3.02 4.04 3.43 |

- **Per start.** Settled smaller at 47, larger at 20, equal at 18; minutes to 10 cm earlier at 8, later at none.
- **Starts worse by more than 0.3 cm:** one, WUH2 day 143, +0.62 cm (7.79 to 8.41).
- **Moves over 1 cm, all better:** SCRZ day 144 -2.62, WTZZ day 145 -2.32, HARB day 144 -2.27, BADG day 147 -1.78, CHTI day 147 -1.76, POHN day 145 -1.68, CHTI day 146 -1.51, SCRZ day 147 -1.31, ASCG day 146 -1.26 cm.
- **Integers.** 94,190 link-epochs are held in both runs with the same pivot; 0 are on integers that differ from the control's.
- **Simulator start.** 2,630 held samples checked against truth, 0 wrong; pair-free 0 wrong.
- **The conditions' run-end counts** ("Pair-test conditions", summed over the 85 starts):

| Condition | Calls tested | Refused |
|---|---|---|
| Settle | 1,661 | 1,018 |
| Common fraction | 810 | 286 |
| Small-call odds | 851 | 7 |

**Against the gps-user session's own run of this form** (`_rap_dfg8b_*`, engine pset1202b): the same pooled values (2.40 cm, 40.75 min with 84, 55.0 min with 71, 65.0 and 95.0 %), the same refusal counts, the same single start worse by more than 0.3 cm and the same 0 differing link-epochs. The result reproduces on this branch's engine. Not armed; the arming needs the author's word and one commit.

## 2026-12-02: the user pair test's final form adopted in the GPS-only lineage (card DFG2, arm (b); the author's word)

**The author's decision** (2026-12-02, relayed by the managing session), to the question "Adopt the user pair-fraction gate's final form in the GPS-only lineage?": "Yes, adopt it".

**What is armed** (`eeacf76`). The pair test with its three conditions, exactly as the unarmed row ran it (`a648262`):
- `estimation.ambiguity_resolution.nl_pair_sigma_test`;
- `nl_pair_settle_test`: no decision while a new arc's float still moves, or in the call right after a release;
- `nl_pair_common_test`: no decision when every pair shares one fraction (the pivot's ambiguity is off);
- `nl_pair_small_call_odds`: a call of one or two new arcs needs each arc's odds against the next integer at ln 1e6.

All four are ledger ARMED (the built-in user's own keys, pinned with its fixing keys), with the date, the author's words, verified by and to do. The class tables stay unset, so the formal sigma is used, and the wide-lane form stays off. The seven GPS-only files change in the four keys, every other generated file in its header only (`runs_gps/_tools_gsr/out/pair_lineage_check.txt`). The GPS + Galileo reference files and the frozen and BeiDou lineages are unchanged: the keys are pinned in the GPS-only entries only. `make_golden_config.py --verify`, `config_posture_check.py --verify-loader` and `docs_record.py verify` PASS. Loader defaults unchanged.

**The generated files reproduce the row.** Three starts were made from the generated files (WUH2 day 146, WTZZ day 145, SCRZ day 144; engine `gnss_processor_int1201u.exe`, the reference products; runs `_rap_pgen_*`). Their arms differ from the row's only in `files.enable_product_parse_cache` (on in the generated files, identical output by its own pairs). Every trace of the three is identical to the row's starts `agu3_rpbx`. No new run was needed.

**The user reference of the lineage from here:** the 85 fixing starts `agu3_rpbx_<doy>_<site>` and the simulator start `_rap_pbul_s_x`, engine `gnss_processor_int1201u.exe` (sha256 a07c5c4934ea3a51b7985df3ff9367e17b8a88ee32ac7134067d609af07e8bf8), on the reference networks `_rap_sfc_n143..n147_6` and `_rap_usd_s_6`. Later user items are compared with it.

**Card DFG2's five-column table** (85 starts; the control is `agu3_ridx`; the armed form is the last column):

| Quantity | Control | Pair form alone | Pair + settle + common | (a) + small-call, class table on | (b) + small-call, class table off |
|---|---|---|---|---|---|
| Settled (cm, median of 85) | 3.29 | 2.34 | 2.41 | 2.41 | 2.40 |
| Minutes to 10 cm (starts reaching) | 41.5 (84) | 40.75 (84) | 40.75 (84) | 40.75 (84) | 40.75 (84) |
| Minutes to 5 cm (starts reaching) | 61.5 (68) | 53.0 (70) | 53.75 (70) | 55.0 (71) | 55.0 (71) |
| Hold share, overall / after the first hour (%) | 43.9 / 65.8 | 66.9 / 97.9 | 65.0 / 95.8 | 65.0 / 95.0 | 65.0 / 95.0 |
| Link-epochs on integers that differ from the control's | | 146 | 0 | 0 | 0 |
| Starts worse than the control by more than 1 cm settled | | SCRZ 145 (+2.47) | SCRZ 145 (+2.47) | none | none |
| Simulator: wrong held samples after the slip, six arms | 4,344 | 4,344 | 4,342 | 4,342 | 4,342 |

**To do** (in the ledger rows):
- the time to 10 cm does not move;
- 17 starts hold less after the first hour, the largest CIBG day 144;
- WUH2 day 143 is worse by 0.62 cm;
- the user still misses injected slips on the simulator.

## 2026-12-02 (morning): the full Debug suite on the tip 9b33eac

The day's full Debug suite after the night's merges (eleven since item C's tree: the product cache, the reader fixes, cards SMK, DFG gate 1, G3 and the identification step, E1, E1's second round with the settle test and E2's second round, the code-bias seed fix, the post-fit code test, card GFI and GFI2, and the user pair test's conditions). Six shards, three slots at priority 2: 5,374 cases in 742 suites, 5,280 passed, 94 skipped, 0 failed (`runs_gps/_tools_gsr/out/suite_d/summary.txt`). `gnss_simulator_selftest` 99 of 99.

## 2026-12-02 (afternoon): the L5 step's judged pieces merged, nothing armed; the author's ruling on bias sources

Order: the managing session's task 1 of 13:40. The author chose GPS L1/L2/L5 single channel as the next step of the
roadmap; the pieces judged so far are merged into `int/2026-12-01`, every one default off or identical on two bands.

**The ruling of the day** (the author, 2026-12-02): "Yes, our network should use only its biases. We can compare
against CODE biases if needed. The PPP user is safe to use all CODE products, as the independent check against our
network when needed." The network keeps reading no bias file (card NBF, `files.use_bias_file` false in the reference
files); CODE biases stay a comparison, and the PPP user may read every CODE product as the independent check.

**The merges, in order** (no conflicts in code; the generated ledger view re-rendered from the merged JSON at each):
1. `net/gps-l5-2026-12-02` at `331b5c9` only, not its later cascade commits (card GL5C, in work), as `eed908f`:
   the receiver code-bias stand-in (`0e1b163`, key `estimation.receiver_code_bias_stand_in`), its network pieces
   (`37da0f1`: fingerprint token, log line, network test), the satellite phase-bias process-noise classes by (block,
   band) (`b5b32a1`, `network.sat_phase_bias_q_classes`, default off) and the ring-fix window fix (`9282173`, keyless: a
   pair link's event window opens on its own bands' tree edges only; identical where every chain family is a considered
   pair), card GL5.
2. `user/gps-l5-2026-12-02` at `8c7c7bf`, as `600d314`: the user's third-signal keys, the unsettled-bias responses, the
   extra-wide-lane keys, the search log key and the odds form of the ratio test (all default off), card GL5U. It
   carries the same `0e1b163`.
3. `qc/l5-three-carrier-2026-12-02` at `0f49238`, as `53010af`: the three-carrier slip test and its response rule
   (`network.cycle_slip.three_carrier_m`, default off), card L5T.

Then `942a623`: the config dump (`tests/support/ConfigDumpGenerated.inc`) and the goldens regenerated (the goldens change
in their ledger and base hash comments only), and the ledger rows as the branches carry them: eleven new rows, all
UNVALIDATED and default off (`network.sat_phase_bias_q_classes`, `network.cycle_slip.three_carrier_m`,
`estimation.receiver_code_bias_stand_in`, and in `estimation.ambiguity_resolution` `log_search_candidates`,
`ratio_odds_form`, `third_signal_float`, `ewl_decided_first`, `band5_unsettled_response`, `ewl_pivot_handover`; in
`processing` `ssr_drop_unrecorded_third_signal`, `ssr_unsettled_phase_out`). `network.carry_rx_code_bias` takes a to-do
in its row: since the bias file was dropped (card NBF) no receiver code-bias column exists on two bands, so the armed
key acts on nothing there (card GL5: the control's prior-residual census, family 'rxcb', 240 epochs and zero rows); a
verdict under the posture without the bias file is owed. `make_golden_config.py --verify`,
`config_posture_check.py --verify-loader` (0 coverage gaps) and `docs_record.py verify` PASS.

**The engine:** `gnss_processor_int1201v.exe` (sha256[:16] d83b80b594287caa), built from `942a623`.

**Golden identity against engine u** (`gnss_processor_int1201u.exe`, the lineage's engine), 2 h, the same arm for both
engines (`rapid_arm.py make` on the regenerated files), `nom_td_gate.py --whole --no-arm-check`:

| Pair | products.txt | Traces | stdout |
|---|---|---|---|
| GPS-only simulator `_rap_vid_{v,u}_s_2h` | identical | 43 identical | the new entity field, a wall-clock warning |
| GPS-only field day 145 `_rap_vid_{v,u}_n145_2h` | identical | 43 identical | the new entity field, a wall-clock warning (in engine u's run) |
| GPS + Galileo simulator `_rap_vge_{v,u}_s_2h` (the window fix acts on the ring fix) | identical | 44 identical | the new entity field |

The stdout lines that differ: "entities as carried" counts 130 declared fields instead of 129, with the new field
`satellite.block` (the phase-bias process-noise classes, `b5b32a1`); on the simulator also the datum graph's timing
warning (worst census pass 2.6 ms against the 2.0 ms limit, a wall-clock reading on a shared machine).

**The day's Debug suite on `942a623`:** six shards, three slots at priority 2: 5,417 cases in 750 suites, 5,323 passed, 94 skipped, 0 failed (`runs_gps/_tools_gsr/out/suite_e`). `gnss_simulator_selftest` 99 of 99.

Nothing is armed by this round. The workers merge the tip into their branches.
