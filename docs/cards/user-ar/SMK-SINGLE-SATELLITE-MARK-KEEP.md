# SMK: the user keeps a satellite at a single-satellite mark without a product step (WUH2, 2026 day 146)

**STATUS**

- **id:** SMK
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-01. At 05:13:30 on 2026 day 146 the network marks G06 discontinuous (the gross
  line-of-sight screen's emit mark at the CUSV00THA re-entry) although its products move by less than 2 mm. The WUH2
  user resets G06 alone (its BSSD pivot G21 does not move); its float solution, pulled by WUH2's biased code, moves 19
  cm in that epoch, and its post-fit phase test then resets the satellites that disagree with the moved position (G06
  L1C, G25, G11, G05, G12): 0.6 then 1.4 m. The never-fixing user takes the same path. Design: one user key, default
  off, that keeps a marked satellite whose products did not step. Bars u1 to u5 registered before any run of the build.
- **dates in the text:** 2026-12-01
- **knobs / posture:** one new key, default off, ledger UNVALIDATED: `network.closed_loop.mark_keep_unstepped`. No
  network key (section 2 ends in a proposal only). Nothing armed in any generated file.
- **code:** branch `user/datum-handover-holds-2026-12-01` (card DHH's branch, from `int/2026-11-30`), worktree
  `D:/GnssProcessorSupport/worktrees/dhh`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_wcm_*`, `_rap_agu3_rsmkx_*`; tools and readings in
  `D:/GnssProcessorSupport/runs_gps/_user/wcm/`.
- **source:** the managing session (`local_b007c645`), round 6 order of 2026-12-01, on card
  [ECU](ECU-ECLIPSE-USER-READING.md) question 4.

**Outcome.** Pre-registered; no result yet. The cascade is not a pivot handover: the user's pivot stays G21 and only
G06 is reset by the mark. The rest is the user's own post-fit phase test, which resets one healthy satellite after
another once a float solution has moved on a re-seeded satellite. The mark itself has no product step behind it (three
such marks over the five days, all on G06 at the CUSV00THA re-entry, 0.2 to 1.8 mm), and WUH2 jumps at all three (day
145 17.4 m, day 146 1.07 m, day 147 1.96 m). The user key keeps such a satellite; the network side gets a proposal only.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Mechanism at 05:13:30, WUH2 against CIBG

Runs: the E26 fixing and never-fixing starts `_rap_agu3_re26c0lx_146_wuh2`, `_rap_agu3_re26c0lf_146_wuh2`,
`_rap_agu3_re26c0lx_146_cibg`, and two same-engine replays of the two WUH2 starts with the Kalman-filter and
state-manager logs at debug (`_rap_wcm_dbgx_146_wuh2`, `_rap_wcm_dbgf_146_wuh2`; both traces byte-identical to the
starts).

- **Pivot.** The user is between-satellite differenced; its pivot (the satellite whose ambiguity is 0 with variance 0)
  is G19 from 03:00 and G21 from 04:42:00 to 06:00, in both starts. G06 is not the pivot, and the pivot does not move at
  or after the mark. The integer search's reference satellite is G11; the fixing user holds 4 pairs against it (G05,
  G06, G12, G19; covariance of each pair 1.0e-7 m2), and the block floats as a whole through the G11 to G21 term
  (variance 2.3e-4 m2).
- **What the mark resets, and how.** At 05:13:30 the stream steps G06's L1C and L2W phase counters and its clock counter
  (and the code-bias counters of 13 satellites, with no change of value). `RealTimeEngine::resetOnPhaseBiasDisc`
  resets G06's two ambiguities (`StateManager::resetAmbiguity`, 1000 m, pending re-seed); `reinflateOnClockDisc` notes
  the clock (GPS-only: no inter-system bias to re-inflate); `reinflateOnCodeBiasDisc` re-inflates the receiver code
  biases. Nothing else is reset. G06 is re-seeded from its code in the same epoch and the update brings it to a
  variance of 0.04 m2 at a value 0.166 m (0.87 L1 cycle) from its held value.
- **Why the position moves.** In that epoch the 3D error goes from 0.10 to 0.29 m (up from -8.8 to +22.5 cm). The
  products do not move: the datum-free step of every satellite's clock, L1C and L2W phase bias and code bias at
  05:13:30 and 05:14:00 is at most 1.6 mm. The receiver code-bias re-inflation alone does not move WUH2 (the same
  re-inflation at 04:26:30, with the user at 4 cm, leaves it at 3 to 5 cm). What changed is G06's phase information,
  replaced by a re-seed from WUH2's code, whose post-fit residuals at 05:14:00 reach 0.9 m on G06 and 2.4 m on G25 (WUH2
  has a -11.6 cm vertical bias in GPS-only standard PPP too: card ECU).
- **Why five more satellites refloat.** Not through the mark: through the post-fit phase test of the Kalman filter
  (`KalmanFilter` outlier response, threshold 6.0, phase sigma 1 to 6 mm), which resets the row with the largest
  standardized residual and repeats. At 05:14:00 the moved position leaves 6.1 cm on G06 L1C (s 8.2), 5.2 cm on G09 L1C
  (s 7.9) and 4.5 cm on G25 L1C (s 6.2): G06 L1C and G25 L1C are re-seeded, and the partner rule refloats G25 L2W
  (`PARTNERREL`). At 05:14:30 G11 L1C and L2W (s 8.9 and 7.0) are re-seeded; G11 is the integer search's reference, so
  every hold leaves (held 4, 3, 3, 0). Then G09 L2W (slip detector, 05:15:30), G25 again (05:16:00, 05:17:00), G05 and
  G12 (never-fixing user, 05:17:00), G06 again (05:22:00). Each loss of phase rows lets the biased code pull further:
  0.29, 0.60, 1.07 m; the fixing user is back under 0.20 m after 05:44:00, the never-fixing user only at 05:59:30
  (1.4 m at 05:20 to 05:30).
- **Why the never-fixing user jumps too.** Its filter is the same up to the integer search, and its float solution was
  within 3 cm of the fixing user's before the mark (0.13 against 0.10 m): the fixing user's holds add little to a block
  that floats through the reference term. Both take the same reset path (G06; post-fit G06 L1C, G25 L1C, G11 L1C+L2W;
  partner G25; G25, G12, G05 at 05:16 to 05:17; G06 at 05:22).
- **Why CIBG does not jump.** G06 is not in CIBG's view at the mark: CIBG tracks G06 from 03:00 to 03:48 and from 05:38:30
  to 05:59:30 (card ECU's "CIBG also tracks G06" holds for those hours, not for 05:13:30). At 05:13:30 CIBG sees only
  the code-bias counter steps (re-inflation, no ambiguity touched), and its ambiguities are held tightly (4e-8 m2)
  against its pivot G20; its error stays at 1 to 2.5 cm.
- **The same mark on the other days.** Days 145 (05:16:00) and 147 (05:09:30) carry the same mark on G06 at the same
  re-entry. Seven users of each day reset G06 (BADG, BAKE, KOKB, POHN, QUIN, UTQI, WUH2). WUH2's largest error in the
  next 30 minutes is 17.4 m (day 145), 1.07 m (146) and 1.96 m (147); the other six stay at or under 0.15 m, with held
  pairs lost at POHN (146: 3 to 0, 147: 5 to 0) and KOKB (145, 147: 4 to 3).

Tools: `_user/wcm/` (the commands of this section are in the session record; the reset path is read from the two debug
replays' `kalman_filter.log` and `state_manager.log`).

## 2. The network side

- **The rule.** The gross line-of-sight screen declares CUSV00THA's G06 (code residual 41.4 m on C1C and C2W, two rows
  over the bound of 8 at onset; the station's G06 arc re-entered after a 2-epoch gap with LLI at 05:13:00). The emit
  seam (`network/emit/SolPrep.cpp`, `network.gross_los_emit_exclude`, edges of card GLM) takes the line of sight out of
  G06's contributor set and, since 11 contributors remain, marks G06 with a per-satellite discontinuity (`RETRO
  retro_bump`, event `GROSSLOS gross_los_emit_disc`, `edge=onset`): clock and phase counters of G06 step.
- **The rule's stated reason** (the code's comment): "the consumer is told that the contributor set moved instead of
  seeing an unsignalled step".
- **The step at the mark, free of the datum.** G06's drift-corrected clock step against the median of the unmarked
  satellites 0.3 mm, its L1C and L2W phase-bias steps 0.2 mm (`q12_marks.py`); every satellite's clock and phase bias
  at 05:13:30 and 05:14:00 within 1.6 mm (section 1).
- **Every single-satellite mark of the five days** (E26 GPS networks `_rap_e26c0_n143` to `n147`; a mark is a satellite
  whose clock or phase counter steps at an epoch where fewer than half of the satellites step; the rule is read from the
  emitter's rules: an R record, the integer flags, the value test; `q12_marks.py`, `q12_marks_out.txt`):

  | rule | marks | step measured | step under 5 mm | median step | largest step |
  |---|---|---|---|---|---|
  | retro bump: gross line-of-sight emit mark (onset) | 3 | 3 | 3 | 1.7 mm | 1.8 mm |
  | unsettled key (integer flags not both set; steps at every epoch) | 2,581 | 2,581 | 1,126 | 6.0 mm | 347 mm |
  | settling (both flags set at this epoch) | 91 | 91 | 50 | 4.3 mm | 72 mm |
  | value jump (raw step over 0.25 cycle) | 7 | 7 | 0 | 144 mm | 381 mm |
  | other (step-class or release increment) | 5 | 5 | 0 | 29 mm | 59 mm |
  | return after a gap (no step defined) | 19 | 0 | | | |

  Constellation-wide steps (datum changes) are not single-satellite marks: 73 to 115 epochs a day. The step is the
  largest of the clock's drift-corrected step and the two phase biases' first differences, each against the median of
  the unmarked satellites.
- **Proposal (no network build here).** The three gross line-of-sight marks are marks the rule's own reason does not
  need: the reason is an unsignalled step, and none of the three has a step (at most 1.8 mm). The emit seam could mark
  the onset edge only when the satellite's phase-visible product (clock less phase bias) moves at the edge by more than
  a bound in the quantity's own scale (the emitter's phase-visible test, `disc_pv`, or 0.05 cycle), and count the edge
  as unmarked otherwise, as the release edge already is (`gross_los_emit_release`, `unmarked`). The unsettled marks
  serve another reason (a level that is not settled), which a step test cannot judge; no proposal for them here. They
  cost the user a satellite while they last: WUH2 day 146 resets G04 at every epoch from 03:00:30 to 03:24:30.

## 3. Design (written before the code)

The order's candidate (move the pivot before the reset) does not apply: the marked satellite is not the pivot. The
smallest user change that keeps what the mark does not concern acts at the mark itself: a satellite marked alone whose
products did not step keeps its ambiguities, so nothing is re-seeded from code and the post-fit test has no moved
position to act on. Neither the post-fit test nor any fixing gate is changed, and nothing is repaired.

- **Key:** `network.closed_loop.mark_keep_unstepped` (bool, default false), derived into the user engine
  (`GnssConfig::ssrMarkKeepUnstepped`), never read by the network.
- **Seam:** `RealTimeEngine::keepUnsteppedMarks_` (RealTimeEngineSsrBreaks.cpp), after `reactToDatumChange_` and before
  `resetOnPhaseBiasDisc`; its arming gate is its first statement. The decision is a plain value function,
  `decideMarkKeep` (`realtime/MarkKeep`), tested without an engine.
- **Quantity:** per (satellite, phase signal) the drift-corrected step of the applied correction (clock c0 plus phase
  bias: this epoch's change less the previous epoch's), as card DHH's user check reads it. The datum is removed with the
  median over the unmarked satellites of the same constellation and signal (at least 4).
- **Keep rule:** a satellite whose phase counter stepped is kept when (a) fewer than half of the epoch's satellites are
  marked (half or more is a datum change, left to today's path and card DHH), (b) each marked signal had its integer
  flag set at this epoch and the previous one (an unsettled or settling key's mark is about its level, which a step test
  cannot judge), (c) each of its signals has a step, and (d) each lies within 0.05 cycle of its wavelength of the median
  (9.5 mm on L1, 12.2 mm on L2: three times the 99th percentile of the unmarked satellites' drift-corrected clock step,
  1.2 to 3.1 mm, and a fifth of the network's own value-jump threshold of 0.25 cycle). A key with a hold generation is
  left to the hold reaction.
- **Keep action:** the kept satellite's phase counter steps are consumed (`StateManager::noteSsrDiscontinuity`), so the
  reset path does not see them; its ambiguities, holds and arc generations are untouched. A refused satellite is reset
  by the reset path exactly as today, including a real step on the pivot. The clock and code-bias counters keep their
  present reactions (inter-system bias and receiver code-bias re-inflation, which touch no ambiguity).
- **Both edges (invariant 7).** Decoupling: none (the satellite stays coupled); the decision is counted (epochs with a
  mark, kept, refused by reason, largest kept residual). Re-coupling: the hold release rule and the post-fit phase test
  still see every row of a kept satellite; the hold releases in the 20 epochs after a keep are counted. Run-end line in
  `rt_engine` and the closed-loop report; trace event `mark_kept`. Inert, logged once, on an undifferenced user or one
  with the phase-bias carry or step translation armed (they own the step reaction).
- **Off:** the seam returns at its first statement and writes nothing: byte-identical.
- **Field-blocking or field-inert:** the key keeps only marks without a step; a mark with a step under 0.05 cycle would
  be carried into the ambiguity. The data above has no single-satellite mark with a settled key between 1.8 mm and the
  value jumps' 144 mm except the step-class and release increments (29 to 59 mm, refused).

## 4. Bars (registered before any run of the build)

- **u1.** Key off: identical to the engine without the change (the 2 h pair: the simulator and the day-145 arms of card
  DHH's bar 0, traces byte-identical).
- **u2.** Simulator (the E26 simulator user `_rap_e26u_s_x`, products `_rap_gps0_s_6` doctored at 04:30:00, inside its
  held span 04:20 to 04:42 with pivot G12): with a mark injected on the user's pivot and no step in the products, every
  other pair is kept and 0 held wrong against the truth; with a real step on the pivot (one cycle on L1C and L2W with
  the mark), no pair is held wrong against the truth afterwards (truth read in the doctored frame).
- **u3.** WUH2 day 146, fixing and never fixing, key on: the error stays under 20 cm from 05:13:30 to 06:00.
- **u4.** The 85 fixing starts with the key on against `agu3_re26c0lx` (poster grader, never-fixing set the baseline's):
  pooled settled (median 3D minutes 60 to 180) not above 3.32 cm, median to 10 cm not above 41.5 min, epochs with a hold
  (median share) not below 39.2 %, hold-check flags not above 29; every start worse by more than 0.3 cm listed with its
  cause.
- **u5.** The real-time seam gate with the key off (`rt_seam_gate.ps1` + `rt_seam_compare.py`, as card DHH's step A).
- Full Debug suite before the 85 starts. No loosened fixing gate, no repair of a slip. Nothing armed, merged or pushed.
