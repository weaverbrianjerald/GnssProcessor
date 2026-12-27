# CBG: the user fixes on a code without its bias (the code-bias gap)

**STATUS**

- **id:** CBG
- **topic:** user-ar
- **status:** closed
- **summary:** Pre-registered 2026-11-21 by the author's order of that evening. While the network sends no code bias for a satellite's second signal (a code-bias column needs two stations; card CPW's hold keeps the value inside the network and sends none), the user applies that signal's code with a bias of zero; a fix made while the satellite's ambiguities are loose takes the neighbouring Galileo wide lane with the matching narrow lane, the step (3, 4), and nothing tests it again. Observed at ARHT00ATA: E18 on 26 May 2026 held (91, 99) where (94, 103) is right, E32 on 27 May held wide lane -3 where -4 is right. Response under test: key `network.closed_loop.code_bias_gap_response` (off, revalidate, full), default off. Result 2026-11-22 (section 6): with the key off the user takes the wrong hold on the simulator (with the network's phase-bias reset inside the gap) and in both observed cases; "revalidate" releases it after 20 epochs and refixes right; "full" never takes it; no right hold released, off byte-identical, position within 5 mm. Question 5 (section 7, read again 2026-12-08): 5 wrong Galileo holds in the day-long users (901 of 1.71 million held satellite-epochs), 2 of them from this defect, where the twin check counts none; no GPS hold shown wrong. Armed 2026-11-22 at `full` in the two reference files (the author's "Adopt all improvements"; ledger ARMED). Open since 2026-12-08: the test of a held wide lane leaves the antenna offsets out (heading of 15:45); the mend, key `network.closed_loop.code_bias_gap_antenna`, met all five bars in 40 user runs on 2026-12-16 and is armed since 2026-12-16 in the 14 reference files that arm the gap response, by the author's word (last two headings).
- **dates:** 2026-11-21 (pre-registered, before any run of the response); 2026-11-22 (results, sections 6 and 7); 2026-12-08 (the antenna offsets); 2026-12-16 (the 40 runs of the antenna corrections: all five bars met); 2026-12-16 (the antenna corrections armed in the reference files, the author's word).
- **knobs / posture:** `network.closed_loop.code_bias_gap_response` with `code_bias_gap_revalidate_ep` (20) and `code_bias_gap_window_ep` (120), derived into the consumer as `processing.ssr_code_bias_gap_response` and its two lengths; default "off", byte-identical. User replays only: the 24 h simulator network `runs_irm/_rap_irm_day24_s` with the SZZ000SIM user of `runs_nom/_rap_ufq_s129_f0`, and the poster's day-long ARHT users (`runs_nom/_rap_agu3_d10x_{146,147}_arht`) on their network products. Since 2026-12-16 also `network.closed_loop.code_bias_gap_antenna` true (derived into the consumer as `processing.ssr_code_bias_gap_antenna`), armed beside it; default false.
- **code:** `include/realtime/CodeBiasGap.hpp`, `src/core/realtime/CodeBiasGap.cpp` (pure, unit-tested), `src/core/realtime/RealTimeEngineCodeBiasGap.cpp` (the engine seams), `AmbiguityResolver::forgetHeldPairs`; branch `user/code-bias-gap-2026-11-21`.
- **run dirs:** `D:\GnssProcessorSupport\gates\e18_wide_lane\runs\cbg_*`; tools and reports in `D:\GnssProcessorSupport\gates\e18_wide_lane\` (`REPORT_1.md`, `REPORT_2.md`, `tools\`).
- **source:** the author's order of 2026-11-21 (about 21:15), the managing session's brief `gates\e18_wide_lane\BRIEF.md`; `REPORT_1.md` (questions 1 to 3); card [CPW](../../refound/CPW_single_station_code_pin_2026-11-19.md).

**Outcome.** Closed 2026-12-27: the response and its antenna corrections are armed; the last section says where each leftover stands. The response passes every bar of section 4 on user replays. With the key off, the user holds the neighbouring Galileo wide lane in all three tests (simulator E14 with the network's phase-bias reset inside the gap, ARHT E18 on 26 May, ARHT E32 on 27 May); "revalidate" releases that hold 20 epochs after it is taken and the satellite is refixed right; "full" leaves the bias-less code out, bars the fix and takes the right integers. No right hold was released in 36 runs, off is byte-identical, the position moves at most 5 mm. The day-long users, read again on 2026-12-08: 5 wrong Galileo holds, 2 of them from this defect; no GPS hold shown wrong. Armed at "full" in the two reference files on 2026-11-22 (the author's "Adopt all improvements"; ledger ARMED). The test of a hold after the bias returns takes the antenna corrections of each band since 2026-12-16 (`network.closed_loop.code_bias_gap_antenna`), armed in the same reference files by the author's word after 40 user runs met all five bars.

> Results are appended TO THIS FILE, below the text.

---

## 1. Question

Can a default-off user response keep a user from fixing on a code whose satellite code bias the stream does not carry,
release a hold already taken on one, and leave every other hold and the position unchanged?

## 2. Mechanism (Report 1, section 1)

1. The stream carries a satellite's code biases as one record per epoch that replaces the previous one
   (`SsrCorrectionStore::pushCodeBias`); a signal left out of an epoch has no bias at the user from that epoch on.
2. The code row is then built with a bias of zero (`addSsrBias`, `ObservationEquation.cpp`) and stays in the update.
   The only reaction is a re-inflation of the constellation's receiver code-bias states at both edges
   (`reinflateOnCodeBiasDisc`); the satellite stays eligible for a fix (the AR gate reads phase biases only).
3. The network leaves the signal out whenever fewer than two stations carry it (`ApplicationNetworkAssembly.cpp:624`;
   the emitted code biases are the estimator's columns). Card CPW's hold keeps the parked value as a known term inside
   the network and does not emit it.
4. A missing E5a bias b moves the code's wide lane by f5 / (f1 + f5) b / lambda_WL (1.21 cycles for E18's -2.128 m,
   0.78 for E32's -1.376 m). It matters when the satellite's ambiguities are loose during the gap: a network phase-bias
   reset (E18, day 146) or a new arc (E32 rose inside its gap, day 147). The fix then takes the neighbouring wide lane
   with the matching narrow lane, (3, 4) cycles, which moves the range by 5.6 mm and the slant ionosphere by 0.56 m.

## 3. Response (default off)

Key `network.closed_loop.code_bias_gap_response`:

- **Detection, both edges.** A (satellite, code signal) is in a gap when the stream corrects the satellite this epoch (a
  fresh code or phase bias of another of its signals) and holds no code bias for this signal (the apply site's
  freshness test). Open and close are events with counters and identities (log lines `Code-bias gap OPEN` /
  `CLOSE`; satellite-trace actions `cbgap_open`, `cbgap_close`). A satellite the stream does not correct at all is the
  unrecorded-satellite rule's domain and is left alone.
- **"full", open edge.** The bias-less code row is left out of every pass of the update (the BSSD pivot's row is kept
  and counted). The satellite's ambiguities that are not held are barred from the integer search while the gap is
  open and for the first `code_bias_gap_revalidate_ep` epochs after it closes; a hold taken before the gap on clean
  code is kept.
- **"revalidate" and "full", close edge.** The satellite's re-validation window opens for `code_bias_gap_window_ep`
  epochs. Every hold of the satellite in the window is tested over `code_bias_gap_revalidate_ep` consecutive epochs
  of clean code: the held wide lane minus the receiver's Melbourne-Wubbena corrected with the stream's biases, less the
  per-epoch median of the same quantity over the held satellites of the system. A mean beyond half a cycle releases
  the satellite (its ambiguities are re-floated, the resolver forgets its held pairs, a new window opens); otherwise
  the hold is validated. Half a cycle is the rounding boundary of the tested quantity.
- **Counters** (run-end line `Code-bias gap response`): gaps opened and closed, signal-epochs in a gap, rows left out,
  pivot rows kept, satellite-epochs barred, windows, validated, released, expired, held epochs tested, closure.
- **Not in the RT snapshot:** a restored consumer starts with no open gap and no window (field-blocking only for a
  warm-resumed consumer, which no reference posture runs).

Options weighed (Report 2 gives the costs): (a) this signal-level response; (b) the satellite-level rule, an extension
of `network.closed_loop.drop_unrecorded_phase_bias` to code biases, which leaves the whole satellite out and releases
every hold carried through a gap; (c) the network side, emitting the parked value of card CPW with a quality mark,
which changes the products and needs a network rerun.

## 4. Tests and bars (fixed before the runs)

**Unit tests** (`tests/test_code_bias_gap.cpp`): the edges and their lengths, the rows left out, the bar and its
length, validation, release and a new window, an expired window, a gap superseding a window, the median removal, the
corrected Melbourne-Wubbena and the size of a missing bias. Every one passes; the full Debug suite has no new failure.

**Simulator, one injected event** (`runs_irm/_rap_irm_day24_s/products.txt`, DOY 129 of 2024; E14's C5Q and C5X code
biases removed from 14:00:00 to 14:29:30, 60 epochs; `tools\inject_cb_gap.py`). User SZZ000SIM, four starts, 3 h each:
A 12:00 (fixes E14 before the gap), B 14:00 (every float born in the gap), C 14:15 (born 15 minutes before the return),
D 14:35 (after the gap); arms off, revalidate, full, and a control on the untouched products. Truth: every hold of
10 epochs or more against the receiver's corrected Melbourne-Wubbena (`tools\wl_truth.py`, frame integer from the
control). E14's missing bias is -2.253 m: 1.28 cycles.

| Bar | Statement |
|---|---|
| S1 | The off arm shows E14's C5Q code bias empty in the user trace at exactly the 60 gap epochs. |
| S2 | The defect on the simulator: at least one of B and C off holds E14's wide lane 0.7 cycle or more from the truth. If neither does, the simulator shows the response is harmless but not that it helps; the observed cases carry that. |
| S3 | full: no hold of E14 more than 0.5 cycle from the truth in A to D; A's hold of E14 survives the gap (no release); one gap opened and closed in each user that tracks E14 across the edges, rows left out equal to the gap epochs it spends in the solution. |
| S4 | revalidate: every wrong E14 hold of B and C off is released within the window, and no hold that the truth calls right is released, in any user. |
| S5 | off identity: the off arm equals the same-exe run without the key in every user log file and trace (masked lines only as in card URS's comparison). |
| S6 | Position: after the gap, every hour's 3D median of full and revalidate within 1 cm of off, per user. |

**Observed** (user replays on the poster's network products; ARHT00ATA day 146 from 01:00 for 4 h, day 147 from
10:00 for 3.5 h; arms off, revalidate, full):

| Bar | Statement |
|---|---|
| O1 | off reproduces the defect: E18 held (91, 99) after 03:46 on day 146 (a 01:00 user held it in card IOF section 18), E32 held at wide lane -3 on day 147, if the 10:00 start fixes E32 inside its gap. |
| O2 | full: E18 and E32 hold the wide lane of the clean code (offset below 0.5 cycle in `wl_truth.py`), and no other hold changes its verdict. |
| O3 | revalidate: every wrong E18 or E32 hold of off is released within the window, and no hold the truth calls right is released. |
| O4 | Position: from the hour after each event, every hour's 3D median of full and revalidate within 1 cm of off. |

**Readings fixed now.** If S3, S4, O2 and O3 pass and S5 holds, "full" is the candidate posture for the user (both
edges), with "revalidate" as the release that also covers a hold taken by a consumer without the open-edge response.
A failure of S4 or O3 on a right hold (a release of a hold the truth calls right) stops the revalidate path until its
statistic is understood. If O1 fails on day 147 (the 10:00 user fixes E32 after the return), O3 for day 147 is read
on whatever hold the off arm takes. Nothing here is armed in a reference file or merged without the author's own words.

## 5. Question 5 (Report 2)

The count of wrong holds of the poster's day-long users, with and without these two events, from the truth tool of
Report 1.

## Results, 2026-11-22

### 6. The response on the simulator and on the two observed cases

Engine `gnss_processor_cbg1.exe` (sha256[:16] 01cede27227cca58, card commit 1788d73 plus the response); 36 user replays
in `gates\e18_wide_lane\runs\cbg_*`, every one exit 0; grade `gates\e18_wide_lane\cbg_grade_all.txt`
(`tools\cbg_grade.py`); full account in `gates\e18_wide_lane\REPORT_2.md`.

- **Unit tests.** The 73 tests of the touched suites pass (12 new, `tests/test_code_bias_gap.cpp`); the full Debug suite
  of the branch: 5,111 tests in 688 suites, 5,017 passed, 94 skipped, 0 failed (`gates\e18_wide_lane\tests_full.log`).
- **Simulator, gap only.** The simulator replay processes its first epoch about 31 minutes after its start offset, so
  the first B, C and D started after the gap; B2 and C2 were added 31.25 minutes earlier (first epochs 14:00 and
  14:15). User A holds E14 from 13:21 through the gap in every arm (validated at 14:39, -0.12 cycle). No user fixes E14
  in or soon after the gap, the control included: S1, S3, S5, S6 met; S2 not met by the gap alone.
- **Simulator, gap plus the network's declared phase-bias reset of E14 at 14:15** (counter +1, level unchanged, the
  pattern of E18 on 26 May; added because section 2 item 4 needs loose ambiguities during the gap). Control (reset, no
  gap): refixed at (-15, 159), right. Off: refixed at 14:36 at (-18, 155), the step (3, 4), offset +0.77, held to the
  end (S2 met). Revalidate: released at 14:45 (+0.78 over 20 epochs), refixed right, validated (S4 met). Full: refixed
  right, validated (S3 met). Position within 5 mm in every hour (S6 met).
- **Observed, day 146 (user from 01:00).** Off: E18 refixed at 03:46 at (17, 31), offset +1.00, held to the end (O1
  met). Revalidate: released at 03:56:30 (+1.06), refixed at 04:05 at (20, 35), validated (O3 met). Full: 63 code rows
  left out, 48 satellite-epochs barred, refixed at 03:52 at (20, 35), validated (O2 met).
- **Observed, day 147 (user from 10:00).** Off: E32 fixed at 12:07, 20 minutes after the return, at (477, 480), wide
  lane -3, offset +0.89 (O1 met in the form section 4's readings foresaw). Revalidate: released at 12:17:30 (+0.84),
  refixed at 12:28 at (480, 484), wide lane -4, validated (O3 met). Full: 127 rows left out, 146 satellite-epochs
  barred, fixed at 12:07 at (480, 484), validated (O2 met).
- **No right hold released:** 3 releases, each on a hold the truth calls wrong; 9 validations within 0.19 cycle;
  3 windows ended with no hold to test. No other hold changed its verdict in any run. Position: at most 1 mm per hour
  on both observed days (O4 met).
- **Off identity (S5).** Key absent, key written "off", and key absent on the engine of cade9f5: identical in all 29
  log files and stdout after card URS's three masks.

Reading (section 4, fixed before the runs): S2 to S6 and O1 to O4 pass, so "full" is the candidate posture of the
fixing user, with "revalidate" as the release for a hold taken without the open-edge response. Not armed: the author's
decision. Options (b) and (c) of section 3 are costed in REPORT_2 section 3.

### 7. Question 5: a correct count for the day-long users

Judge: the receiver's own Melbourne-Wubbena corrected with the network's biases over each hold's clean epochs (the
twin check cannot see a step (3, 4), and in a gap the twin's float is the side that moves). Day-long users, 100 of 105
graded, Galileo: 10,313 hold segments, 1,569,672 held satellite-epochs. Wrong beyond doubt: 5 segments, 607 epochs,
all from a missing code bias (ARHT E18 day 146, ARHT E32 day 147). Between 0.5 and 0.7 cycle: 106 segments, 7,741
epochs, mostly E11 and E19 at -0.5 to -0.6 at many receivers (a satellite-wide half-cycle code-phase disagreement of
the network's biases, which the code cannot decide), not counted. GPS not graded (Report 1: a +2 wide-lane frame on
ten satellites and tails that need their own look). The poster's 85 starts: no wrong Galileo hold from a gap.

## 2026-12-08, 15:45: the test of a held wide lane leaves the antenna offsets out

**The re-validation would release right holds of GPS III satellites, and some of E11 and E19. It has not been seen to.** The test compares the
held wide lane with the receiver's raw code and phase. The filter corrects the antenna offsets band by band, and the test does not. Account:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/HELD_MW_REREAD.md`. Nothing is changed or built.

- **Shown on three logged tests,** the mean over 20 epochs in cycles: 143_arht E14 logged -0.008, worked out again without the offsets -0.008
  and with them -0.053; 146_arht E18 +0.048, +0.048 and -0.019; 153_arht E18 +0.082, +0.083 and +0.008.
- **How often a hold would fail,** over 0.5 cycle, in 95,989 stretches of 20 held epochs (2026 days 143 to 147 and 153 to 155):

| | as the engine reads it | with the offsets |
|---|---|---|
| GPS III (G01 G04 G11 G13 G14 G18 G20 G21 G23 G28) | **99.0 %** | 0.3 % |
| other GPS | 6.2 % | 0.2 % |
| E11 and E19 | **12.2 %** | 1.0 % |
| other Galileo | 0.8 % | 0.5 % |

- **A release opens a new window,** so the next right hold is tested and released as well.
- **In the rows of record it did no harm:** of 272 starts with two systems only E14 and E18 had gaps, and all six holds tested were kept. The
  GPS-only rows and the simulator had no gap.

**Two sentences of section 7 have another reason,** *likely*: the judge there, `wl_truth.py`, forms the same value; its runs were not read again.

- "a satellite-wide half-cycle code-phase disagreement of the network's biases", E11 and E19: it is their antenna offsets. With them in, E11 goes
  from 0.41 to 0.03 cycle and E19 from 0.36 to 0.04, in other runs, of days 143 to 147 and 153 to 155.
- "a +2 wide-lane frame on ten satellites": the ten are the GPS III satellites, and their offsets make 2.2 cycles (card ARU found this on
  2026-11-10, its section 4). With them in, GPS can be graded: 3,872 readings, none over 0.42.

The five segments called wrong there (E18, E32) stand: the offsets move those two satellites by under 0.1 cycle.

## 2026-12-08, 16:00: section 7's judge, read again with the antenna offsets in

**GPS can be graded, and no GPS hold of the day-long users is shown wrong. The wrong Galileo holds are five, not two.** The judge
`wl_truth.py` had left out the same antenna offsets as the engine's test. The 105 users are kept as key-off reruns (`cbgd_*_off`), so nothing
was run. The judge first gave its old table again, all 27,032 holds to 0.001 cycle; then the offsets were put in. Account:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/CBG_JUDGE_REREAD.md`.

The mend of the engine's own test follows with a result of its own (branch `user/code-bias-gap-offsets-2026-12-08`).

| | Galileo, before | Galileo, now | GPS, before | GPS, now |
|---|---|---|---|---|
| holds graded | 10,880 | 10,880 | 15,414 | 15,414 |
| offset, median; 95 % (cycles) | 0.07; 0.36 | 0.02; 0.15 | 0.15; 2.24 | 0.03; 0.19 |
| 0.5 to 0.7: holds (epochs) | 95 (8,019) | 13 (394) | 105 (10,103) | 19 (424) |
| **0.7 or more: holds (epochs)** | 26 (1,413) | **17 (1,047)** | 5,078 (599,861) | **12 (187)** |

What becomes of section 7:

- **"Five segments wrong beyond doubt" stands:** ARHT's E18 and E32 read +0.84 to +0.93, over 607 epochs.
- **"Two wrong Galileo holds" becomes five.** Three more are at UTQI, 294 epochs: E34 on day 143, E23 on 145 and E04 on 146. Each lies (3, 4)
  from a right hold of the same satellite, with no code bias missing. They were recorded on 2026-11-23; the section 8 that says so (3f64678 on
  `user/code-bias-gap-2026-11-21`) never reached the integration branch.
- **E11 and E19: it was the judge, not the network's biases.** Of their 773 holds 74 read over 0.5 cycle before, and 2 now. This settles the
  "likely" of the heading above.
- **GPS: graded.** Of the twelve holds at 0.7 or more, nine have the integers of a neighbouring hold that reads right. Three are not settled
  (SOLO G04 on day 145, UTQI G04 on 145, UTQI G28 on 143; 44 epochs). The "+2 frame" and the tails were the missing offsets.
- **The 85 starts: stands.** Their one hold after a gap, ARHT E14 on day 143, reads -0.08. Only the four starts with a gap are kept.

**What it does not show:** an error that leaves the wide lane alone (both bands wrong by the same number of cycles), and 280 GPS holds (2.2 %
of the epochs), nearly all with too few satellites to grade.

## 2026-12-08, 16:08: the antenna corrections in the test, default off

**The mend of the fault found at 15:45 is the key `network.closed_loop.code_bias_gap_antenna`, default off and not yet run.** It is on branch
`user/code-bias-gap-offsets-2026-12-08`. A user without a network section sets `processing.ssr_code_bias_gap_antenna`.

**What it does.** The test first takes the model's own value off the four observations (two codes, two phases). These are the values that
the rows of the update use, so there is no second antenna formula.

- *Stays in:* the satellite's and the receiver's antenna offset and pattern of each band.
- *Cancels:* range, clocks, troposphere and tides, equal on the four; and the wind-up, the same number of cycles on both phases.

**What a run shows.** The log gives each verdict with the mean that the test as built would have had. A line at the run's end gives the held
epochs tested, the largest move of a reading with its satellite, and the verdicts that differ, each way.

**Unit tests:** `tests/test_code_bias_gap_antenna.cpp`, 13 cases. With the antenna offsets of G01:

| the hold of G01 | as built | with the key |
|---|---|---|
| right | released | kept |
| two wide lanes off | kept | released |
| one wide lane off | not tested | released |

The three logged tests of 15:45 come out as logged, on those runs' own observations.

**Left to do:** the Release build; identity with the key off; the starts with gaps, where equal verdicts are expected; and a planted gap at a
GPS III satellite.

## 2026-12-16, 16:43: the 40 runs of the antenna corrections

**All five bars of `CBG_ANTENNA_SPEC.md` (written 2026-12-08 16:25, before any run) are met.** The 40 users ran on the Release engine of
round 32 (m1216r32, sha256[:16] 8ccab0c34110c018, checked equal to m1208r31 with every key off), on the base of round 31 part C, every exit 0.
Runs `D:/GnssProcessorSupport/runs_cba`; the whole reading: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/CBG_ANTENNA_RESULTS.md`.

| | bar | result |
|---|---|---|
| 1 | with the key, no right hold released | met: the six of (a) kept (E14, E18 at -0.061 to +0.007 cycle); the four planted gaps at a right GPS III hold kept (-0.022 to -0.102) |
| 2 | with the key, no wrong hold kept | met: the four holds wrong by two wide lanes released (-1.930 to -2.094); all four taken by the user as planted (+7 cycles L1, +9 L2); right again 12.5 to 66.0 minutes later |
| 3 | (a) and 12 controls equal to the base | met: 24 of 24, both traces, to the byte |
| 4 | key on and off equal until the verdict | met: the first row that differs is the verdict epoch in all eight pairs |
| 5 | the key at work | met: "INERT" only where nothing held was tested (DAV1, the controls) |

Without the key the right hold is released at +2.10 to +2.15 cycles and again 9 to 11 times to the end of the run (six to nine forecast);
the wrong hold is kept at +0.12 to +0.25 and stays wrong to the end. Every reading lies within 0.03 cycle of the forecast. The position
moves little either way: the 3D error with the key less without, after the verdict, has a median of 0.0 to 2.0 mm a run and a largest
single epoch of 2.3 to 7.7 mm.

**By the arm rule the key is ready to arm** in the reference files that arm `code_bias_gap_response`; arming is the author's.

## 2026-12-16, about 17:25: the antenna corrections armed in the reference files

**Armed.** `network.closed_loop.code_bias_gap_antenna` true in the 14 reference files that arm `code_bias_gap_response` at
`full`: golden_field_refound, golden_sim_refound, golden_field_gps_refound, golden_sim_gps_refound and the day files
golden_field_n143..n147_refound and golden_field_gps_n143..n147_refound, through the manifest and the generator. No other
setting moves. The frozen and BeiDou lineages, which do not arm the gap response, are unchanged, and the loader default
stays false. No code changes.

By the author's word, "Yes, arm it" (2026-12-16, about 17:15), in answer to the managing session's question "Arm the
code-bias gap mend in the reference files?".

**Verified by** the 40 users of the heading of 16:43, on m1216r32 (the Release of b68534f, sha256[:16] 8ccab0c34110c018),
runs `D:/GnssProcessorSupport/runs_cba`, reading `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/CBG_ANTENNA_RESULTS.md`:

| | result |
|---|---|
| the five bars | all met |
| the 12 starts with a real gap and 12 controls | 24 of 24 equal to the base to the byte |
| a gap planted at a right GPS III hold | released 9 to 11 times a run without the key, kept with it (4 of 4) |
| a planted wrong hold | kept to the end without the key, released and right again 12.5 to 66 minutes later with it (4 of 4) |
| the managing session's own comparison | agrees |

**No baseline row moves.** The test runs only after a missing code bias returns. Of the baseline starts, that happens in
the 12 of `CBG_ANTENNA_SPEC.md` (a): rows GS8q0l4 and GL8q0l4 at 143 and 146 arht and dav1, rows GS8hq0l4 and GL8hq0l4 at
153 arht and dav1. With the key those 12 equal the base to the byte, so they are the rows that prove it. The other 764
baseline starts had no gap and never reach the test.

**Not shown.** No real gap at a GPS III satellite is on record. E11 and E19 (up to 0.7 cycle), a start where half the held
GPS satellites are GPS III (HARB), a real stream and the networks' built-in users are not run with the key. No gain in
position is shown: the wrong hold is worth millimetres.

Verifies: `scripts/docs_record.py verify`, `scripts/make_golden_config.py --verify`, `tests/support/gen_config_dump.py --check` and
`scripts/config_posture_check.py --verify-loader`.

## 2026-12-27: closed; where each leftover stands

The key is on in the reference files, so the card closes (small ruling 70 of the managing session, 2026-12-27).

- **Sections 8 and 9 of 2026-11-23** had stayed on a side branch (`user/code-bias-gap-2026-11-21`, 3f64678 to bd247f8). They stand below as they were written. The section of 2026-12-08, 16:00, corrects them in two points: the E11 and E19 class was the judge's missing antenna offsets, and GPS can be graded.
- **Three wrong Galileo holds at UTQI without a gap:** outside this response. Fixes taken after 16 to 28 epochs of a noisy code now meet the settle test and the odds with the receiver's own scale (cards WLN and WLRS, armed 2026-12-07). The three day-long users were not run again.
- **Three GPS holds not settled and 280 not graded** (44 epochs, and 2.2 % of the epochs): runs of the user before the December keys; left.
- The reference satellite without a code bias, the saved state, the kept code bias that is not sent, and the untried satellites and receivers of the antenna corrections: lines AR6, AR8, AR10 and AR13 of [the register of armed rules](../../../status/OPEN_ITEMS_ARMED_RULES.md).

## Results, 2026-11-23 (brought over on 2026-12-27)

### 8. The paired replay of the 105 day-long users (order 3 of 2026-11-22)

Order: `gates\e18_wide_lane\manager_ORDER_3.md`, readings C1 to C6 fixed before the runs. Engine
`gnss_processor_cbg1.exe` (sha256[:16] 01cede27227cca58); arms are copies of `_rap_agu3_d10x_<day>_<rcv>` (105) and
of the four starts with a gap `_rap_agu3_rm10x_{143,146}_{arht,dav1}` with only the key changed; runs
`gates\e18_wide_lane\runs\cbgd_*` and `cbgr_*`; grade `gates\e18_wide_lane\cbgd_grade.txt`
(`tools\cbgd_grade.py --controls rerun`); settlement `c1_settlement.md`; full account `REPORT_3.md`.

- **Exit codes.** 210 day-long runs (105 "full", 105 key off) and 8 starts: 218 of 218 exit 0.
- **Controls.** The key-off reruns on the same engine are numerically identical to the poster's runs: satellite trace
  byte-identical in 105 of 105 day-long users and 4 of 4 starts, epoch trace identical on the poster's 18 columns in
  105 of 105 apart from the AR gate label (`ratio_high` / `ratio_low` for `mlambda_fail`) and 5 added columns. The
  poster's numbers stand.
- **C1 clause 1, the two ARHT wrong holds: met.** Day 146 E18: judge +1.000 and +0.891 (control) against +0.007 and
  -0.034 ("full"); E18 minus E04 back on the pair held before the gap from 03:52:30 (190 epochs), where the control
  holds 3 and 4 cycles lower from 03:46:30 (202 epochs). Day 147 E32: judge +0.87 to +0.94 (control) against -0.06 and
  0.00 ("full"); the two lines are exactly 3 and 4 cycles apart to 15:00. E32 rose inside its gap, so on day 147 the
  side that is right rests on the judge alone.
- **C1 clause 2, no Galileo hold of 0.7 cycle or more: missed.** Control 26 of 10,880 graded segments (1,413 epochs),
  "full" 21 of 10,878 (806 epochs); the 21 are identical in both arms and none is near a gap. Settled by pair
  continuity against the satellite's neighbouring holds: 3 real wrong holds at UTQI (E34 day 143, E23 day 145 in two
  segments, E04 day 146; 294 held epochs), each exactly (3, 4) from a neighbouring hold of the same arc graded right,
  with no code bias missing; 8 the judge's scatter (same integers as an adjacent hold graded right); 7 the E11 / E19
  class (frame -0.25 to -0.43, same integers as an adjacent hold inside the class); 2 not settled (WTZR E19 day 144,
  UTQI E06 day 145).
- **Correction to section 7.** The judge is unchanged; section 7's row "between 0.5 and 0.7 cycle" (106 segments,
  7,741 epochs) held 85 segments in that class and the 21 segments of 0.7 or more above (806 epochs). The count
  without the response is 5 wrong Galileo holds in the 105 (2 at ARHT from a missing code bias, 607 epochs; 3 at UTQI,
  294 epochs), not 2; with the response, 3.
- **C2: met.** Held satellite-epochs outside the gap windows 3,557,052 to 3,557,164 (+0.0031 %); 0 of 105 user-days
  fall more than 0.5 % (largest fall -0.069 %, 143 and 145 ARHT). 2 of 23 gap windows change: 146 ARHT E18 147 to 135,
  147 ARHT E32 138 to 78.
- **C3: met.** 3D median over hours 3 to 24, "full" minus control: median +0.000 mm, largest 0.200 mm (146 ARHT), 1
  of 105 user-days changed, 0 of 105 beyond 5 mm.
- **C4: met.** Counters close in 13 of 13 day-long runs with a gap and 4 of 4 starts: windows 13 = validated 9 +
  released 0 + expired 4 (day-long), 4 = 1 + 0 + 3 (starts). 0 releases, so no released hold to judge.
- **C5: met.** Starts: 0 of 41 graded Galileo segments at 0.7 or more ("full"; 0 of 40 control), 0 of 4 falling more
  than 0.5 % in held epochs, position over hours 2 and 3 at most 0.6 mm.
- **C6: met.** HKSL graded (the judge now skips non-observation epoch records): 567 segments, 0 of 567 at 0.7 or more.

Reading: the response turns both gap holds right and changes nothing else in 105 user-days and 4 starts; the clause
"no hold of 0.7 or more" is missed by 3 wrong holds of the same kind without a gap, outside the response's reach.
Open questions (not worked under this order): the UTQI holds and a test of a new fix against its own arc's earlier
hold; the 2 unsettled segments; the E11 / E19 class; the GPS frame of +2 wide-lane cycles; option (c); the real-time
snapshot.

**Additions of the same day** (the managing session's three questions; `gates\e18_wide_lane\REPORT_3.md` section 6,
`tools\why_utqi.py`, no engine run). Held totals: the 294 wrong held epochs at UTQI are of 56,798 Galileo held epochs at
UTQI on days 143, 145 and 146 (0.52 %) and of 1,705,491 over the 105 day-long users (0.017 %); the control's 901 (with
ARHT's 607 of 45,298) are 0.053 % of 1,705,453. The response's re-test, emulated from the traces with a window opened at
the fix (the engine opens one only when a missing code bias returns, and no key changes that): E23 day 145 and E04 day
146 released 9.5 minutes after the fix (means +0.88 and -1.03), E34 day 143 no verdict (17 epochs). Why UTQI: its code
wide lane is 3 to 10 times noisier than other receivers' on every Galileo satellite in the same epochs (median spread
0.44 to 0.53 cycle against 0.05 to 0.16), and the three fixes came after 16 to 28 float epochs where a Galileo fix of
the day typically follows about 80; elevation 28 to 42 deg. Candidate, not built: the same re-test opened at every new
Galileo fix behind a default-off key, after an emulation of its releases of right holds over the 105.

### 9. The judge on the poster's 85 starts (order 4 of 2026-11-23, part A)

Order: `gates\e18_wide_lane\manager_ORDER_4.md`; full account `gates\e18_wide_lane\REPORT_4.md` part A; tools
`tools\grade_starts.py`, `tools\positive_control.py`, `tools\unjudged2.py`. Runs: the poster's fixing users
`runs_nom\_rap_agu3_rm10x_<day>_<rcv>` at the 10 degree mask, 85 of 85 judged from their own traces, observation files
and network products. Measurement only.

- **The held rule in two forms.** At these differenced users a held satellite is in the tight form (both ambiguities
  at a variance below 1e-6 m2 on whole cycles; the pivot at variance 0) or in the shared form (a group of satellites
  with the same variance and the same fraction on both bands, differences whole cycles, the common fraction the
  group's unresolved term). The judge of sections 7 and 8 took the tight form only; in about 30 of the 85 starts no
  Galileo satellite other than the pivot reaches it. The judge now takes the shared form as an option, each group
  against its own per-epoch median; with the option off it is byte-identical (2 of 2 starts compared).
- **Positive control.** In copies of 6 starts at 6 receivers, (3, 4) cycles added to one Galileo hold (3 tight: BAKE
  E18, CHTI E31, KOKB E07; 3 shared: DAV1 E07, ARHT E12, ASCG E23): 6 of 6 read at 0.7 cycle or more (-0.91 to -1.27);
  no other hold changes class (largest change 0.034 cycle).
- **Counts.** Galileo held satellite-epochs 118,526, of them the pivot 24,105 (the datum, not a fix). Judged: 937
  holds with the per-epoch median (85,010 epochs; 0 at 0.7 cycle or more; 8 between 0.5 and 0.7, 358 epochs) and 42
  more through a graded group-mate (1,647 epochs: 40 within 0.5, WUH2 E23 +0.51, SCRZ E33 day 145 +0.88 over 10
  epochs, which holds the same integers as the following tight hold, judged 0.000: E33 minus E07 stays at (+19, +94)
  cycles from about 95 minutes to the end of the start). Not judged: 7,764 epochs (holds in groups of 2 or 3
  satellites, or shorter than 10 epochs). The tight-only count (70,139 held, 502 holds graded, 0 at 0.7 or more) is a
  subset; its 138 "ungraded holds" were the pivot.
- **The sentence** offered for the poster's integrity line: "Judged also by each receiver's own Melbourne-Wubbena wide
  lane, corrected with the network's biases (a check that sees a hold one wide-lane cycle off, which the never-fixing
  user cannot, and that found 6 of 6 holds planted one cycle off in a control), the 85 starts hold no wrong Galileo
  integer: 86,657 of 94,421 Galileo held satellite-epochs were judged (979 holds); one hold of 10 epochs read +0.88
  cycle and holds the same integers as the hold that follows it, judged at 0.00; 7,764 held epochs could not be judged
  (holds of two or three satellites, or shorter than 10 epochs); GPS is not judged this way."

Open question of the judge (GPS). Against the satellite's frame of the day (+2 on ten satellites, 0 on the others),
58 GPS holds of the starts (5,901 epochs, tight form) sit about one wide-lane cycle off, all at ASCG, HARB, CIBG and
QUIN: three receiver makes whose other receivers are clean, the same L1C/L2W pair everywhere, every satellite block.
HARB G05 and G20 repeat at -0.8 and -0.95 on all five days (a pattern of the judge's code input); at ASCG and CIBG
the holds come and go between mornings (CIBG: 8 satellites in one 21-minute window of day 143, ending together). None
follows an earlier hold of its own arc, so the pair check cannot test them. No verdict from the judge alone.
