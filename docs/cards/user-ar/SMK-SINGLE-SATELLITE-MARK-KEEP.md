# SMK: the user keeps a satellite at a single-satellite mark without a product step (WUH2, 2026 day 146)

**STATUS**

- **id:** SMK
- **topic:** user-ar
- **status:** open
- **summary:** At 05:13:30 on 2026 day 146 the network marks G06 (the gross line-of-sight emit mark) although its
  products move by less than 2 mm; the WUH2 user resets G06, its float solution moves on the code re-seed and its
  post-fit test resets five more satellites (1.1 to 1.5 m). Built 2026-12-01: one user key, default off
  (`network.closed_loop.mark_keep_unstepped`), that keeps a satellite marked alone whose drift-corrected step lies within
  six robust sigmas of the unmarked satellites' (no fixed floor or cap). Bars: u1 identical off met; u2 simulator met;
  u3 WUH2 day 146 under 20 cm not met (the cascade is removed, two later post-fit and pair-fraction excursions remain);
  u4 three of four met, hold-check flags 48 against 29 as measured (37 of them are WUH2 checked against the baseline's
  cascaded never-fixing user; 0 against the key-on one); u5 seam gate met.
- **dates in the text:** 2026-12-01 (pre-registration, results section 5); 2026-12-16 (section 9, the test read with the
  right sign: the runs)
- **knobs / posture:** one new key, default off, ledger UNVALIDATED: `network.closed_loop.mark_keep_unstepped`. No
  network key (section 2 ends in a proposal only). Nothing armed in any generated file.
- **code:** branch `user/datum-handover-holds-2026-12-01` (card DHH's branch, from `int/2026-11-30`), worktree
  `D:/GnssProcessorSupport/worktrees/dhh`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_wcm_*`, `_rap_agu3_rsmkx_*`; tools and readings in
  `D:/GnssProcessorSupport/runs_gps/_user/wcm/`.
- **source:** the managing session (`local_b007c645`), round 6 order of 2026-12-01, on card
  [ECU](ECU-ECLIPSE-USER-READING.md) question 4.

**Outcome.** The key removes the day-146 cascade: G06 is kept, the fixing user keeps 4 holds and its error from the
mark to 06:00 falls from 1.07 to 0.54 m (never-fixing 1.47 to 0.51 m), and on the 85 E26 starts no start is worse by
more than 0.3 cm while six are better (pooled settled 3.32 to 3.24 cm, time to 10 cm unchanged, holds 39.2 to 39.7 %).
Bar u3 is not met: at 05:31:00 the post-fit test softens and then resets the held G12 (0.53 m), and from 05:34:30 the
pair-fraction cap refuses every search (0.4 m); both belong to card DFG. The bound was revised twice before grading and
is now in the step's own scale. The hold-check total over all 85 with key-on never-fixing references is not measured
(15 starts withdrawn under the author's one-item rule). Open: where the network should place its mark (section 5.6).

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

## 5. Results (2026-12-01)

### 5.1 Build and engines

- Code: 524ae5a (the key, the seam, the decision, the run-end lines, the unit suite) and the bound revision of 5.2
  (297f4f6). Engines: `gnss_processor_smk1201.exe` (sha256[:16] ab67449b425e0d2e, the bound of section 3) for the
  first u2 and u3 runs; `gnss_processor_smk1201b.exe` (sha256[:16] e839994a9bd47cfe, the bound of 5.2) for every bar
  below. Unit suite `MarkKeepDecision` 12 of 12; full Debug suite: see 5.7.

### 5.2 The bound: revised twice before the bars were graded

The design's bound (section 3 (d): 0.05 cycle) was a chosen constant. Two revisions, both before any bar was graded on
the final engine:

1. **After the first u2 run** (engine smk1201): the mark on the pivot G12 without a product step was refused at a
   residual of 0.067 cycle. The scatter of the statistic on unmarked satellites (`_user/wcm/step_scatter.py`, E26
   simulator network 03:00 to 06:00) has a p99 of 0.062 cycle on L1C: the fixed 0.05 cycle refuses 2.2 % of unmarked
   satellites there, 0.2 % on the field (day 146). The bound was made five robust sigmas of the epoch held between 0.05
   and 0.25 cycle.
2. **On the managing session's order of 2026-12-01** (the author: "I prefer if we can move away from the fixed
   threshold approach where reasonable"): the clamps had to be justified by the data or dropped. Measured on unmarked,
   settled satellites, each tested against the others as a marked one is (`_user/wcm/scale_trip.py`, 03:00 to 06:00,
   the window of the E26 starts):

| bed | tests | no scale | false trips at k = 3 / 4 / 5 / 6 / 7 / 8 / 10 sigmas (%) | 5 sigma under 0.05 (floor decides) | 5 sigma over 0.25 (cap decides) |
|---|---|---|---|---|---|
| day 143 | 22,296 | 0 % | 3.59 / 1.52 / 0.74 / 0.48 / 0.33 / 0.23 / 0.14 | 88 % | 0 % |
| day 144 | 22,446 | 0 % | 2.98 / 0.89 / 0.35 / 0.15 / 0.08 / 0.04 / 0.01 | 88 % | 0 % |
| day 145 | 22,414 | 0 % | 3.51 / 1.40 / 0.69 / 0.31 / 0.19 / 0.10 / 0.04 | 90 % | 0 % |
| day 146 | 22,298 | 0 % | 3.26 / 1.24 / 0.55 / 0.35 / 0.25 / 0.16 / 0.13 | 88 % | 0 % |
| day 147 | 22,418 | 0 % | 2.78 / 1.02 / 0.37 / 0.18 / 0.10 / 0.06 / 0.05 | 92 % | 0 % |
| simulator | 22,230 | 0 % | 1.84 / 0.56 / 0.22 / 0.10 / 0.04 / 0.04 / 0.04 | 7 % | 0.12 % |

   The floor would decide 88 to 92 % of the field tests: a fixed bound under another name, so it is dropped; the cap
   decides 0 to 0.12 % and is dropped. The bound is now k robust sigmas (1.4826 x the median absolute deviation of the
   unmarked satellites' steps of the same constellation and signal) with no clamp. **k = 6** is the smallest whole
   number whose false-trip rate is at or under 0.5 % on every bed (0.15 to 0.48 % on the field days, 0.10 % on the
   simulator); five sigmas reach 0.74 %. The statistic has heavy tails, so the rate is measured, not read from a normal
   law. A group without a scale (fewer than 4 reference steps, or a zero spread) tests nothing: its marked satellites
   are refused and counted as `no_scale` (0 on every run below). The minimum of 4 reference steps is a count for the
   median and the median absolute deviation to exist, not a tuned value.

   On the 85 E26 starts with the key on (the tests logged with their bound, `_user/wcm/clamp_share.txt`): 65 tests
   formed a bound (16 kept, 49 refused over it); the old floor would have set 52 of them (80 %) and the cap none. Ten
   verdicts would differ under the floor: CHTI day 143 (residual 0.048, bound 0.036) and the G06 marks of days 145 and
   147 at BAKE, KOKB, POHN, UTQI, WUH2 (day 145) and BADG, POHN, WUH2 (day 147), residuals 0.020 to 0.023 cycle against
   bounds of 0.014 to 0.023. Those residuals are the echo of G06's unflagged move of about -5 mm one epoch before the
   mark; the same mark is kept at the receivers whose own satellite set gives a wider scale (day 145 BADG and QUIN, day
   147 BAKE, KOKB, QUIN, UTQI). The open question this leaves is stated at the end of 5.6.

### 5.3 Bar u1, identical when off: met

`nom_td_gate.py --whole` (arm check off: the arms differ in their paths only), the 2 h pair of card DHH's bar 0 on
smk1201b with the key off against `_rap_dhh_id_{s,n145}_n` (engine dhh1201): RESULT IDENTICAL on the simulator and on
day 145 (`_user/wcm/logs/u1_{s,n145}.txt`).

### 5.4 Bar u2, the simulator with a mark on the user's pivot: met

`_rap_wcm_s_{pm0,ps1,nm0}_k1` (smk1201b) against the same streams key off (`_k0`), graded by `_user/wcm/grade_u2.py`
(truth absolute per satellite, the planted cycle taken out of the doctored frame):

| stream | key off | key on |
|---|---|---|
| pm0: mark on the pivot G12, no product step | G12 reset, pivot moves to G25, holds 5 to 0; 452 of 452 held samples right | G12 kept (residual 0.067 cycle, bound 0.105); pivot stays G12, holds 5 to 5; 524 of 524 right |
| ps1: mark with a +1 cycle step on the pivot G12 | G12 reset, holds 5 to 0; 452 of 452 right | G12 refused (residual 1.067 cycle, bound 0.105) and reset as without the key; 452 of 452 right |
| nm0: mark on the non-pivot G24, no product step | G24 reset, holds 5 to 4; 508 of 508 right | G24 kept (residual 0.013 cycle, bound 0.117), holds 5 to 5; 524 of 524 right |

Pair-free tool: 0 wrong in every run. Without a step every other pair is kept and 0 are held wrong; with the real step
on the pivot no pair is held wrong afterwards. The run end of each stream also counts 76 refusals as `unsettled` and 8
as `datum_wide`: the simulator network's own marks, left to the existing path.

### 5.5 Bar u3, WUH2 day 146 under 20 cm from 05:13:30 to 06:00: not met

`_rap_wcm_wuh2_<doy>_{x,f}1` (smk1201b) against `_rap_agu3_re26c0l{x,f}_<doy>_wuh2`, graded by `_user/wcm/grade_u3.py`:

| day, user | mark | key-on verdict | max 3D error, mark to 06:00, baseline / key on |
|---|---|---|---|
| 146 fixing | 05:13:30 | G06 kept (0.004 cycle) | 1.067 / 0.536 m |
| 146 never fixing | 05:13:30 | G06 kept | 1.469 / 0.513 m |
| 145 fixing, never fixing | 05:16:00 | G06 refused (0.023 cycle, bound 0.023) | 17.41 / 17.41 m; 17.45 / 17.45 m (identical runs) |
| 147 fixing, never fixing | 05:09:30 | G06 refused (0.021 cycle, bound 0.018) | 1.959 / 1.959 m (identical runs) |

On day 146 the key removes the cascade of section 1: the resets of G06 (05:14:00 and 05:22:00), G25 (05:14:00), G11
(05:14:30), G09 (05:15:30) and, for the never-fixing user, G05 and G12 (05:17:00) do not happen; the fixing user keeps
4 holds and stays under 0.10 m to 05:30:30 except one epoch each at 05:14:30 (0.222 m) and 05:22:00 (0.234 m). The resets
that remain happen at the same epochs without the key (G13 05:13:30 and 05:29:00, G25 05:16:00 and 05:17:00, G12
05:31:00, G25 05:43:30, G12 05:59:00), and G09 is refloated at 05:13:30 as a partner when its L1C is reset by the
post-fit test. Two excursions break the bar:

- **05:31:00, G12 (0.534 m for two epochs).** The post-fit phase test of the held G12 L1C: residual -3.8 cm, then -4.2
  and -4.6 cm (normalized 6.5 to 6.6 over a gate of 6) while three Huber inflations stand in for a reset because the raw
  residual is under the quarter-cycle floor (4.76 cm); each inflation lets the solution move off the row, its residual
  grows, and the fourth pass resets the ambiguity, re-seeded 0.92 m (4.8 cycles) away. The baseline takes the same test
  at the same epoch. Card DFG reads this response (its gate 6 and section on the post-fit path).
- **05:34:30 to 05:41:30 (0.38 to 0.44 m).** No reset: 3 then 2 holds, and every search refused by the pair-fraction cap
  (G20 to G11, 0.28 falling to 0.19 cycle against 0.15). Card DFG, gate 4.

On days 145 and 147 the six-sigma bound refuses the mark: one epoch before it the product of G06 moves by -5.6 and -5.2
mm without a mark (0.03 cycle), and that move is what the drift-corrected step sees at the mark (`_user/wcm/sat_steps.py`).
Both days are therefore identical to the baseline. The excursions there are not the mark's: day 145's 17.4 m is a
receiver-wide event at 05:33:00 (every satellite refloated), day 147's 1.96 m the resets of G13, G12 and G05 from 05:26:30.

**A finding against keeping a satellite on the post-fit path (engine smk1201, bound 0.05, day 147).** When G06 was kept
(residual 0.021), the next epoch's post-fit test found G09 (elevation 19 degrees) off by +10.5 cm on L1C and -6.4 cm on
L2W (normalized 15.9), inflated it twice, and then reset the held G06, G11 and G25, whose rows had absorbed G09's misfit;
without the key G06 was floating and G09 was reset. The post-fit test's attribution is the weak point, not the keep:
card DFG takes it up.

### 5.6 Bar u4, the 85 fixing starts with the key on: three of four met; hold-check flags not met as measured

`_rap_agu3_rsmkx_*` (smk1201b, key on), graded by `_tools/grade_e26.py smk` (`_tools/out/smk/`) against
`_tools/out/e26c0l/`; the never-fixing set the grade reads is the baseline's (`_rap_agu3_rsmkf_*`, junctions to
`_rap_agu3_re26c0lf_*`). Engine control: `_rap_smk_ctl_146_wuh2` (smk1201b, the baseline's arm) is IDENTICAL to
`_rap_agu3_re26c0lx_146_wuh2` (`nom_td_gate.py --whole`). The full Debug suite ran before the starts (5,251 cases in 720
suites: 5,157 passed, 94 skipped, 0 failed; `_user/wcm/suite/summary.txt`).

| quantity | baseline | key on | bar |
|---|---|---|---|
| pooled settled (median 3D, minutes 60 to 180) | 3.32 cm | 3.24 cm | <= 3.32: met |
| time to 10 cm, median | 41.5 min | 41.5 min | <= 41.5: met |
| epochs with a hold, median | 39.2 % | 39.7 % | >= 39.2 %: met |
| hold-check flags | 29 | 48 | <= 29: not met as measured |
| time to 5 cm, median (reported) | 61.0 min (64 converged) | 62.0 min (65 converged) | |

69 starts are identical; the 16 that change are exactly those where the key kept a satellite (ARHT, DAV1, SCRZ day
143; BADG, QUIN day 145; BADG, BAKE, KOKB, POHN, QUIN, UTQI, WUH2 day 146; BAKE, KOKB, QUIN, UTQI day 147). No start
is worse by more than 0.3 cm; six are better by more than 0.3 cm: UTQI 146 (9.40 to 7.53), WUH2 146 (11.29 to 9.71),
POHN 146 (10.40 to 9.46), UTQI 147 (5.91 to 5.02), SCRZ 143 (5.55 to 4.75), BADG 146 (3.99 to 3.24).

The flags: day 146 only, WUH2 37 (from 0) and POHN 11 (from 29). The hold-check compares the fixing user's holds with
the converged never-fixing user, and the reference here is the baseline's never-fixing WUH2, which takes the cascade of
section 1 (1.47 m). Against the key-on never-fixing WUH2 (`_rap_wcm_wuh2_146_f1`, the same `users_agu3.py both` check),
WUH2's 570 holds read 460 right, 0 wrong, 110 unverified; against the baseline's, 248 right, 37 wrong (narrow lane off
by 1 or 2 on G05, G20, G19, G12 against G11). The 37 are the reference's cascade, not wrong holds. The never-fixing
user differs from the baseline's only at the 16 starts with a keep; the key-on never-fixing runs of the other 15 were
queued and withdrawn before any ran (the author's order of 2026-12-01 14:25: one item at a time on the machine), so the
re-graded total over all 85 is not measured. Not run: those 15 never-fixing starts.

**The open question (the managing session's reading of the 65 bounds).** On days 145 and 147 the product of G06 moves
by about -5 mm one epoch before the gross line-of-sight emit mark, without a mark of its own; the mark then arrives on an
epoch where the product does not move. The user's statistic sees that earlier move as the mark's step, and the six-sigma
bound keeps the mark in 6 of the 14 (receiver, day) tests and refuses it in 8, according to each receiver's own scale. Should
the network place its mark on the epoch of the move (its onset edge one epoch earlier, card SMK section 2's proposal
extended), so that the user's test reads a clean zero step at the mark, or should the user's test read the step over
the two epochs before the mark?

### 5.7 Bar u5, the real-time seam gate with the key off: met

`scripts/rt_seam_gate.ps1` in the scratch root of card DHH step A (`D:/GnssProcessorSupport/worktrees/dhh_rtseam`),
label `smkb` on smk1201b against DHH's capture `post` (dhh1201), `rt_seam_compare.py post smkb`: `cl`, `sbf`,
`sbf_bssd`, `sbf_te` PASS, OVERALL PASS. A first capture (`smk`, engine smk1201) ran under Windows PowerShell 5.1,
whose `Tee-Object` writes UTF-16: the comparator's masks did not apply and only `console.log` differed (wall-clock
lines); re-encoded to UTF-8 it passed too (`smk8`). The final capture ran under PowerShell 7.

## 6. Short-check plan on the new base (2026-12-01, evening; written before any run)

Base: branch `int/2026-12-01` at a37480d merged into this branch (e322f42; the station-0 detector repair and the Sun
frame correction armed in the GPS-only field files). The sources of a37480d equal those of 6297999. The reference
products are the managing session's choice at the turn: `_rap_usd_*_6` (starts `agu3_rusdx`: 3.27 cm settled, 41.5 min
to 10 cm (84 starts reach it), 62.0 min to 5 cm (67), hold share 42.8 %) or `_rap_sfc_*_6` (starts `agu3_rsfcx`). On
both, the day-146 cascade stands: WUH2 reaches 1.08 m at 05:14:30 after the G06 mark of 05:13:30 (1.07 m on the old
base), and single-satellite phase-bias marks reach 8 of 17 receivers on day 145, 11 on day 146 and 13 on day 147.
A user-side key does not move the network products, so no network run belongs to this card. Bars u1 to u4 below
replace section 4's u1 to u4 on this base; u5 (the seam gate) stands as measured in 5.7: the merge changed no file
under `realtime/` or `filter/` (`git diff c16bb70 e322f42`).

| tier | bar | runs | reads |
|---|---|---|---|
| 1 | **u1** identical when off | 3 fixing starts key off: `agu3_rusdx_146_wuh2`, `_146_chti`, `_147_cibg` (each has a mark, so the seam runs its off path) | traces and products byte-identical to the reference starts (`nom_td_gate.py --whole`, arm check off), valid because the reference engine's sources equal a37480d; else a same-build pair |
| 1 | **u2** simulator, mark on the pivot | 6 user replays: the E26 simulator user on `_rap_usd_s_6`'s products doctored at 04:30:00 (`pm0`, `ps1`, `nm0`), key off and on | `grade_u2.py`: without a product step every other pair kept and 0 held wrong; with the real step on the pivot 0 held wrong afterwards. Precondition read first: G12 the pivot with held pairs at 04:30:00 on the new products; if not, the doctored epoch moves inside the new held span with its pivot, stated before the run |
| 1 | **u3** WUH2 day 146 | 2 starts key on: fixing (`agu3_rusdx_146_wuh2` + key) and never-fixing (its float twin + key) | the maximum 3D error from 05:13:30 to 06:00, stated; bar: under 20 cm outside the two windows named in 5.5, which belong to card DFG and are reported, not graded: the post-fit reset of the held G12 (05:31:00 to 05:32:00) and the pair-fraction refusals (05:34:30 to 05:41:30) |
| 2 | **day 146, 17 receivers** | 17 fixing starts key on against `agu3_rusdx_146_*` | per receiver: satellites kept and refused (run-end counters), settled error, minutes to 10 cm, hold share, the largest error after each kept mark; a start with no satellite kept must be byte-identical to its reference start; every receiver worse by more than 0.3 cm listed with its cause |
| 3 | **u4** adoption row | the 85 fixing starts key on against the reference row (`_tools/grade_e26.py`) | settled not above the reference's (3.27 cm on `rusdx`), minutes to 10 cm and to 5 cm not above it (41.5 and 62.0), counts reaching them not below (84 and 67), hold share not below (42.8 %); starts with no satellite kept byte-identical to their reference starts; every start worse by more than 0.3 cm listed with its cause |
| 3 | **u4** hold-check | never-fixing key-on runs at the starts where a satellite was kept, only | the hold-check (`users_agu3.py both`) of each such start against its own never-fixing key-on run (no never-fixing set exists on the new products; elsewhere the fixing run is identical to the reference and has no new hold to check) |

Order: tier 1 first (11 short runs, minutes), tier 2 only if tier 1 passes, tier 3 once. The Debug suite: the
MarkKeepDecision suite and the realtime suites on the merged tree before tier 3 (the full suite passed on this branch
before the merge, 5,251 cases); the full suite only on the managing session's word. Nothing armed, merged or pushed.

Engine for the plan: `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_smk1201c.exe` (sha256[:16]
65ac8782005452af), Release, target gnss_processor, built 2026-12-01 18:08 from e322f42 (one ticket, priority 5).

## 7. The bound from a stated probability (2026-12-01, evening; the managing session's order on the author's ruling)

The author's ruling of the day on the jump trigger applies here: "we don't get to learn from previous historical days".
Six robust sigmas was the smallest whole number that met 0.5 % on the five days and the simulator, so a number learned
from those days. It is replaced by a multiplier the code computes at each test from two things only: a stated
false-refusal probability, alpha = 0.005 per marked satellite whose products did not step (`kMarkKeepFalseRefusal`),
and the number n of unmarked steps the robust scale is taken from.

**The formula** (`markKeepMultiplier`). Under a normal law for the steps, the statistic (x - median) / s, with the
median and s = 1.4826 MAD taken from n steps and x one more, is close to Student's t: the robust scale has the
asymptotic variance 1.3604 sigma^2 / n, the variance of a chi-square scale with nu = n / (2 x 1.3604) = n / 2.72
degrees of freedom, and the median adds pi / (2 n) to the variance of x's departure from it. The probability is per
satellite and is split over the signals the satellite is tested on (Bonferroni, valid whatever their correlation):

    k = t_{alpha / (2 m)}(nu) * sqrt(1 + pi / (2 n)),   nu = n / 2.72,   m the satellite's tested signals.

Student's quantile is computed in the code (incomplete beta function, bisection), checked against the table
(2.5706, 3.1693, 12.7062 for p 0.025 / nu 5, 0.005 / 10, 0.025 / 1). The multiplier at alpha 0.005, two signals:

| n | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| k | 56.8 | 28.2 | 18.1 | 13.3 | 10.7 | 9.0 | 7.9 | 7.2 | 6.6 | 6.1 | 5.8 |

A normal-law simulation (200,000 draws per n, independent signals) gives false refusals of 0.14 to 0.45 % per
satellite at these k; one signal alone, 0.21 to 0.57 %.

**The sample sizes that occur.** The reference group is the user's own unmarked satellites of the constellation and
signal at the epoch. On the 85 E26 starts (the reference starts' observed satellites applied to the products of
`_rap_sfc_n143..n147_6`, each unmarked settled satellite tested against the others, as a marked one is): n from 4 to
13, 6 to 7 % at 6, 13 to 17 % at 7, 24 to 26 % at 8, 25 to 27 % at 9, 16 to 17 % at 10, median 9, so k is about 9 at
the median and 6.1 at the largest group. On the simulator user (`_rap_e26u_s_x`'s satellites on `_rap_usd_s_6`): n 6 to
8, median 7 (k 13.3). So the computed multiplier lies above six on nearly every test; the earlier results with six
are not a check of it. (The six of section 5.2 was measured with every satellite of the product in the group, n near
31, where the formula gives about 4.)

**Its false-refusal rate on the data** (a check, not an input): per satellite 0.52, 0.40, 0.35, 0.39 and 0.39 % on days
143 to 147, and 0.45 % on the simulator user, against the stated 0.5 %.

**No power.** At small n the multiplier is large, and a bound of half a cycle or more cannot tell a whole-cycle step
from none: such a satellite is refused and counted (`no_power`), as a group without a scale is (`no_scale`). Half a
cycle is the spacing of the integers, the scale of the quantity tested, not a number taken from the days.
`kMarkKeepMinSats` (4) stays as the smallest group whose MAD is a scale. The log lines give the multiplier and n of
each bound.

## 8. Results on the new base (2026-12-01, night; engine smk1201d)

Engine `gates/exe/x64-Release/gnss_processor_smk1201d.exe` (sha256[:16] 44c9ede87f339e1e), Release, from e72da83
(section 7's bound). The multiplier k is the upper alpha / (2m) quantile of Student's t distribution with
nu = n / 2.72 degrees of freedom (the chi-square equivalent of the robust scale of n steps), times
sqrt(1 + pi / (2n)) for the median's own variance. The SMK and real-time suites (Debug, one filtered run): 277 run,
256 passed, 21 skipped, 0 failed. Reference starts `agu3_rsfcx_*` (products `_rap_sfc_n143..n147_6`); simulator
user `_rap_usdul_s_x` (products `_rap_usd_s_6`).

**u1, identical when off: met.** `nom_td_gate.py --whole --no-arm-check`, `smk2_id_<ds>` against `agu3_rsfcx_<ds>`:
RESULT IDENTICAL on 146 WUH2, 146 CHTI and 147 CIBG (each has a mark).

**u2, the simulator: met.** Pivot check first: G12 the pivot with 5 holds from 04:25 to 04:45 on the new products.
`smk2_s_<stream>_k<0|1>` graded by `grade_u2.py` (truth absolute per satellite):

| stream | key off | key on |
|---|---|---|
| pm0: mark on the pivot G12, no product step | reset, pivot to G25, holds 5 to 0; 2,448 checked, 0 wrong | kept (residual 0.067 cycle, bound 0.234 = 13.29 sigmas of 7 steps), holds 5 to 5; 2,492 checked, 0 wrong |
| ps1: mark with a one-cycle step on G12 | reset, holds 5 to 0; 0 wrong | refused (over_bound, 1.067 cycle against 0.234) and reset as without the key; 0 wrong |
| nm0: mark on G24, no product step | reset, holds 5 to 4; 0 wrong | kept (0.013 cycle, bound 0.260), holds 5 to 5; 0 wrong |

Pair-free tool: 0 wrong in all six.

**u3: missed by the letter.** u3 missed by the letter: one epoch, 05:14:30, 0.238 m; cause a code jump of the setting
G09 at WUH2 (C2W minus C1C moves 1.04 m in 30 s), present in the never-fixing run; not an effect of the key. G06 is
kept at 05:13:30 (residual 0.004 cycle, bound 0.033 = 10.65 robust sigmas of 8 steps) and the cascade is gone: the
reference fixing start reaches 1.079 m at 05:14:30; with the key the fixing user reads 0.106, 0.099, 0.238, 0.106 m at
05:13:30 to 05:15:00 and the never-fixing user 0.114, 0.106, 0.244, 0.113 m. In WUH2's RINEX at 05:14:30 G09
(elevation 18.5 degrees, lost at 05:15:00) has C1W minus C1C 0.58 m against 0.05 m one epoch earlier; G06's products
are quiet (second differences under 2 mm), and the other 16 receivers show no change at that epoch (largest 0.017 m).
The two windows of card DFG: 0.518 m at 05:31:30 and 0.445 m at 05:37:00 (reported, not graded). The bar is not
re-read and no window is added; the code jump is the first field case of card DFG section 7 (the user's overall test).

**Tier 2, the 17 receivers of day 146 (key on against `agu3_rsfcx_146_*`): met.** `_user/wcm/grade_t12.py t2`
(settled: median 3D error, minutes 60 to 180; times to 10 and 5 cm by the poster's rule; hold share: epochs with a
hold):

| receiver | kept / refused | settled cm ref / key | to 10 cm min | hold share % | largest error 10 min after the keep, ref / key (m) |
|---|---|---|---|---|---|
| badg | 1 / 0 | 1.50 / 1.40 | 55.0 / 55.0 | 66.7 / 66.7 | 0.034 / 0.021 |
| bake | 1 / 0 | 1.72 / 1.79 | 40.5 / 40.5 | 69.2 / 69.2 | 0.023 / 0.025 |
| kokb | 1 / 1 | 4.62 / 4.61 | 40.5 / 40.5 | 43.3 / 43.3 | 0.067 / 0.066 |
| pohn | 1 / 1 | 7.71 / 7.38 | 49.0 / 49.0 | 34.4 / 38.3 | 0.098 / 0.081 |
| quin | 1 / 1 | 4.12 / 4.03 | 75.5 / 75.5 | 48.6 / 48.6 | 0.047 / 0.039 |
| utqi | 1 / 0 | 6.98 / 6.05 | 78.0 / 78.0 | 0.0 / 0.0 | 0.128 / 0.088 |
| wuh2 | 1 / 0 | 12.21 / 10.78 | 73.5 / 73.5 | 17.8 / 43.1 | 1.079 / 0.238 |

Every keep is G06 at 05:13:30 (the gross line-of-sight emit mark), residual 0.003 to 0.005 cycle against bounds of
0.033 to 0.065 (9.02 to 13.29 robust sigmas of 8 to 10 steps). No start is worse by more than 0.3 cm (largest change
BAKE +0.07 cm). The ten starts with no satellite kept (wtzz, arht, ascg, cedu, chti, dav1, harb, scrz, stpm, cibg):
settled, times and hold share equal, every product and trace byte-identical to the reference start (`nom_td_gate.py
--whole --no-arm-check`); their logs differ only by the key's own lines, the run-end line and one line per refused
mark (stdout longer by exactly that count at each start). Starts where a satellite was kept, for the hold check at
adoption: 146 badg, bake, kokb, pohn, quin, utqi, wuh2.

## 9. The test read with the right sign: the runs (2026-12-16)

*ge-user-gates, on the managing session's order of 2026-12-16. The key `network.closed_loop.keep_tests_applied_correction`
(`realtime/AppliedCorrection.hpp`, built 2026-12-07, in int 29bcae4) makes this test and card
[DHH](DHH-DATUM-HANDOVER-HOLDS.md)'s read the correction the phase row applies, phase bias less clock, in place of clock
plus bias. The key has no card of its own; the verdicts it changes are this test's. Forecasts written before the runs:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/APPLIED_CORRECTION_SPEC.md`; each result beside its forecast:
`APPLIED_CORRECTION_RESULTS.md` there. Measure only: the key stays off everywhere.*

**Runs.** Engine m1208r31 (sha256[:16] d0062dbe12cf9616, int 29bcae4), the key on, and
`estimation.between_satellite_sd.pivot_needs_state` on in both arms, against round 31 part C
(`D:/GnssProcessorSupport/runs_r31/_rap_c_*`): 51 user starts of the 788 baseline rows (the 39 where a desk copy of the
test changes a verdict, and 12 controls) and two runs of an injected event, in `D:/GnssProcessorSupport/runs_ac`; 53 of
53 exit 0.

**The 51 starts: as forecast but for five lines.** The 12 controls are equal to the byte in both traces
(`closed_loop_trace.csv`, `closed_loop_sat_trace.csv`); the 39 are equal before their first changed mark; all 103
verdicts at the 39 (51 changed: 47 kept become refused, 4 the other way) are as the desk copy gave them, residual and
bound to 0.001 cycle; 457,656 link-epochs are held in both, none with another integer (frame-free); the settled error
changes by 0.0 cm in the middle, 0.33 at most. Misses: 153_wuh2 (GPS-only, 3 h) reaches its first lasting hold 11.5 min
later (44.0 to 55.5; G12 reset half an hour before the baseline's first fix); at 146_ascg (GPS-only, 5 h) the refused
satellite is the float's reference, and the float is over three stated sigmas 16.5 min more before its first hold (3.32
sigmas where the baseline reaches 3.00); two starts hold sooner (1.0 and 4.0 min); after minute 60 the minutes over
three stated sigmas fall by 15 in all (at POHN mainly) where 10 was the bound; at STPM the 10 minutes after a floating
reset move 0.5 and 0.8 cm where 0.3 was forecast.

**The injected event: as forecast on eight of nine lines.** G06 at BADG, 2026 day 154, GPS-only 3 h: from the network's
mark at 04:41:00 a copy of the products carries G06's clock 20 mm higher and both its phase biases 20 mm lower, so the
applied correction moves 40 mm and clock plus bias does not. As built, G06 is kept (residual 0.015 cycle, bound 0.072)
and held until it sets at 05:33; from 04:41 to 05:11 the position moves 3.2 cm (1.2 west, 0.8 north, 2.8 up), never
over three stated sigmas, and no post-fit or hold-release test names G06. With the key, G06 is refused (0.205 cycle,
bound 0.028), reset and never held again (the search's ratio is 2.78 at most against the 4 needed); the position stays
0.6 cm from the baseline's in the middle, 1.4 at most. The ninth line (as built, after 05:33) is 0.7 to 0.9 cm for two
minutes where 0.5 was forecast.

**Reading.** The key guards against the right thing, a step in which clock and bias move oppositely, which the test as
built cannot see. On the baseline rows it costs holds and gains no accuracy: 47 of its 51 changed verdicts refuse a step
that the user's own ionosphere state takes up (the steps move L2 1.6 to 1.7 times as much as L1; their ionosphere-free
part is 1.8 mm at most). The managing session's advice to the author (2026-12-16): not to arm the key as it is. Ordered
next: the same test on the ionosphere-free part of the applied correction (`KEEP_TEST_IF_SPEC.md`, same folder).
