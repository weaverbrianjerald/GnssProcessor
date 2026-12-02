# GOR3: the GPS-only reference lineage, continued from card GOR2 (the night of 2026-12-01 to 02)

**STATUS**

- **id:** GOR3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR2 ([GOR2_gps_only_reference_continued_2026-12-01.md](GOR2_gps_only_reference_continued_2026-12-01.md), at 57.7 KB near the 60 KB bar), for the records of the GPS-only lineage from the night of 2026-12-01 to 02 on. First record: the contradicted-minutes grader corrected (a missing W statistic is "not judged") and the night's rows re-counted; the reference rows are unchanged and item E1's day 147 becomes 240 contradicted plus 54 not judged minutes.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none changed by this card's first record; the lineage's arming record stays in card GOR2 (the detector repair, the Sun frame correction, the product cache, the reader fixes, card SMK's key, card DFG gate 1; item E1 merged and not armed). Since 2026-12-02: `estimation.ambiguity_resolution.success_rate_replaces_sigma_gate` armed (card DFG item G3, ledger ARMED). Since 2026-12-02 also `estimation.innovation_identification` (card DFG's identification step, ledger ARMED).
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
