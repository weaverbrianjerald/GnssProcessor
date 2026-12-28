# PSF2: card PSF continued: the held-link monitor's second round and the settle test before a decision

**STATUS**

- **id:** PSF2
- **topic:** slip
- **status:** open
- **summary:** The continuation of card PSF (its file reached the 60 KB bar). E1's second round (`network.ring_fix.postfit_monitor`, off): the degrees of freedom pooled over the last 10 epochs, and a level shared by a station named a station event. Built `4372e6d`; its six checks read on 2026-12-02: identical when off, ladder and clean simulator clean, GUAM G09 unchanged, day 145's false level-tier release gone. Day 147's MAJU00MHL G30 is still released by the level tier and re-decided one cycle off, so round 2 alone does not fix day 147. Item (a), the settle test before a decision (`network.ring_fix.settle_test`, off), is built and replayed: it holds that wrong re-decision.
- **dates in the text:** 2026-12-02; 2026-12-22 (one scale for both systems, read and kept); 2026-12-23 (both keys on both file sets); 2026-12-27 (the adoption rule; the settle test at SYOG00ATA)
- **knobs / posture:** `network.ring_fix.postfit_monitor`, `network.ring_fix.settle_test`; both default off, nothing armed.
- **code:** branch `qc/gf-burst-2026-12-01`: `4372e6d` (E1 round 2); the settle test after it.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_e1b_*` (E1 round 2's checks); scripts and outputs `D:/GnssProcessorSupport/gates/gf_burst/e12/` (`cs_replay11.py`, `cs_replay12.py`, `grade_e1b.py`).
- **source:** the managing session's rulings of 2026-12-02 (`local_b007c645`) after card PSF's day-147 diagnosis; the author's words of 2026-12-01 (a test for new stations and real time; a robust statistical method).

**Outcome.** E1's second round steadies the critical value by pooling the degrees of freedom over 10 epochs. The count is derived: it is the smallest pool for which the per-epoch tail probability moves by at most a factor 2 on 95 % of epochs. Round 2 also names a level shared by a station's links as a station event. Its six checks are clean on the simulator and the ladder, and day 145's false release is gone. On day 147, MAJU00MHL G30 is still released by the level tier and re-decided one cycle off. MAJU was never named a station event: its disturbance is not a level common to its links. The settle test before a decision holds that re-decision in replay. Its build and checks follow.

> Results are appended TO THIS FILE, below the text, under dated headings. Card PSF (`PSF-POSTFIT-SLIP-FLAG.md`)
> holds the item's design, the replays of 2026-12-01 and E1's and E2's first rounds.

---

## 2026-12-02: E1's second round: built and its six checks read

**The rulings.** (c): one epoch's estimate of the degrees of freedom made the held tiers' critical value jump between
12 and 104 MAD. The same run's recent epochs are pooled to estimate that one parameter. The number pooled is derived,
and the single-epoch estimate stands until the pool fills. (d): a level shared by a station's other held links is the
station's; it is tested in the same form and named a station event, and the link test runs on the level less the
station's common part.

**Replay before the build** (`cs_replay11.py`, the reference row's traces).
- *The derived pool.* N is the smallest number of epochs for which |log c_t - log c_(t-1)| stays at or under
  log(2) / nu on 95 % of epochs; the per-epoch tail probability, proportional to c^-nu, then moves by at most a factor
  2 from one epoch to the next. Result: N = 10 on all five field days, for both tiers (95th percentile 0.14 to 0.17
  against targets of 0.17 to 0.19).
- The critical value's 5 to 95 % range narrows from about 9 to 37 MAD at N = 1 to about 13 to 37 MAD.
- On the simulator's light tail (nu about 20, target about 0.04) the target is not reached by 30 epochs; N = 10 cuts its
  jumps from 0.83 to 0.15.
- E2's float estimator shows the same jumpiness; N = 10 meets its target on the field (0.12 to 0.13 against 0.15 to
  0.16) and lowers its rate to 1.0e-4 (simulator) and 0.3 to 0.5e-4 (days 146, 147). That is for E2's second round.
- *The station event.* Removing the station's common part only when the station is named gives 0 level trips on every
  bed; removing it always gives 1 on day 147. The "only when named" form is built.
- With the pooled tail, the replay showed both false level-tier releases of the first round gone (GUAM00GUM G06 on day
  145, MAJU00MHL G30 on day 147).

**Built** (`4372e6d`).
- `network/qc/CrossSectionTest`: `crossSectionTailPooled`, with `kCrossSectionPoolEpochs` = 10.
- The held monitor: four pools (single epoch, level, level less the station's part, station medians), the station test
  (stations with at least 4 held links with a full level), and a counter and the named stations at run end.
- With pooling, the cold regime (t(3) with the fixed rule beside it) lasts until 100 values are pooled: the first epoch
  on a full network, about 10 epochs on a network of 10 held links.
- Unit suites pass (197 cases), among them the station event's case and the pooled tail's case.

**Checks.** Engine `gnss_processor_psf1201h.exe`, sha256 f2e60ccb1c71650618a84d4af3a0e5969e7091d2c69f1bcac1909dd8b011ef15.
Six runs at priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `grade_e1b.py`, output
`grade_e1b.txt`; the ladder uses the slip-aware grader.

| check | result |
|---|---|
| identity, key off (2 h simulator, `int1201h` against `psf1201h`) | RESULT IDENTICAL |
| ladder 6 h, key on, against `_rap_usd_lad_s_6` | 0 wrong held link-epochs in both; every slip flagged at its epoch; 0 monitor trips |
| clean simulator 2 h | 43,270 right, 0 WRONG; 0 trips; 6 epochs on the cold tail |
| day 146 00:00 to 03:30 | identical to the control in GUAM00GUM G09 and in the monitor's releases (4, all by the sign); 0 E1 trips |
| day 145 6 h | 0 E1 trips (the first round's false GUAM00GUM G06 level release is gone) and 0 fallback trips; the sign's 9 releases as in the control; the fixed rule's 4 not made; held share 86.55 / 86.72 (control 86.53 / 86.72) |
| day 147 6 h | E1's trips: single epoch MAJU00MHL G01 at 03:22 (the control's fixed rule releases it at 03:24), level MAJU00MHL G30 at 03:56 (the control's fixed rule at 03:59). G30 is decided again at 04:10:30 on -38/-78, released by the sign at 04:44:30, and decided again on -39/-79 at 04:59. Station events: 10 epochs, all at GUAM00GUM; MAJU00MHL is never named. Held share 86.65 / 86.64 (control 86.58 / 86.56; first round 86.62 / 86.60) |

**Reading.**
- Round 2 does what (c) was for: day 145's false release is gone, and the critical value is steady.
- Day 147's MAJU00MHL G30 is not a station event. MAJU's disturbance (a fast wet-delay change, by the diagnosis) does
  not leave a level common to its links: its links' residuals depend on elevation, and its other links meet it through
  the sign release instead (G17, G07, G19 and G04 released by the sign between 03:36 and 03:53, all back on the same
  integers or not re-held; the control shows the same).
- The level tier releases G30 within 4 minutes of the fixed rule. The harm is the wrong re-decision 15 minutes later,
  which the reference escaped only by its timing (card PSF's diagnosis). That is what item (a) targets.
- The replay's prediction of no G30 trip did not hold in the engine. The replay approximates the station's common part
  by a median that includes the link, and reads held links from the trace's states; the engine's level crossed its
  critical value for 7 epochs.

## 2026-12-02: item (a), the settle test before a decision: built and its six checks read

**The form** (`network.ring_fix.settle_test`, default off; built `9ae1bb7`). A link in its persistence run carries
s = (n_if(t) - n_if(t0)) / sqrt(sigma_if(t0)^2 - sigma_if(t)^2): its float's change over the run, against what two
nested estimates of one constant allow. A decision that reaches its persistence count is tested against the same
epoch's candidates (v = |s - median| / MAD, Student's t, nu pooled over 10 epochs and floored at 3). Beyond the critical
value it waits: refusal `settle`, its count kept. With fewer than 8 candidates there is no test.

**The level, 1e-2, and its reason.** A wait costs minutes; a wrong hold costs about half an hour (card PSF's day-147
diagnosis: MAJU00MHL G30's wrong hold lasted 34 min under the sign test). The candidates' cross-section is small, so
the critical value mostly sits at the floor of 3 degrees of freedom, 7.6 MAD. In the replay, the control's right 04:48
decision of MAJU00MHL G30 lies close under it, at 7.1.

**Checks.** Engine `gnss_processor_psf1201i.exe`, sha256 f3877157acd4cf892394521ea20a1ce0878ed540f50e9e32a71a2f3d5d1a1f82.
Six runs at priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `grade_st.py`, output
`grade_st.txt`.

| check | result |
|---|---|
| identity, key off (2 h simulator, `int1201h` against `psf1201i`) | RESULT IDENTICAL |
| ladder 6 h, key on | 0 wrong held link-epochs; every slip flagged at its epoch; 37 refusals on 21 links (853 decisions tested, 108 without a usable cross-section); delay to the next decision median 0.5 min, at most 3 min |
| clean simulator 2 h | 43,253 right, 0 WRONG; 16 refusals on 8 links; delay median 0.5 min, 90 % 1.9, at most 3.0; every delayed link decided again, none wrong; held share 80.17 against 80.20 |
| day 145 6 h | 36 refusals on 13 links (963 decisions tested, 37 without a cross-section); delay median 1.0 min, 90 % 4.8, at most 12.5; every delayed link decided again; held share 86.50 against 86.53 |
| day 147 with the reference's timing (settle alone) | MAJU00MHL G30: the fixed rule's release at 03:59:30 as in the control, then decided again on the right -39/-79 at 04:57:30, 9.5 min after the control's 04:48. Held to the end: the control's later sign release at 05:22 (a false one, card PSF's diagnosis) does not happen. 85 refusals on 25 links; held share 86.58 as in the control |
| day 147 with E1 round 2 on | MAJU00MHL G30: released by the level tier at 04:00:30, then decided again on the right -39/-79 at 04:59:00 and held to the end. E1 alone decides it on the wrong -38/-78 at 04:10:30 (34 min contradicted). 104 refusals on 22 links; held share 86.62 against 86.65 (E1 alone) and 86.58 (control) |

**Reading.**
- The test holds the rate it was set for on the simulator and the ladder, with 0 wrong.
- It delays about 13 decisions per 6 h on a field day, most by 1 epoch or 2 (median 1 min), the longest by 12.5 min.
- On day 147 it removes the wrong re-decision of G30 with E1 on, and keeps the right decision with the reference's
  timing, 9.5 min later.
- One point stated plainly: in both day-147 runs G30 carries no `settle` refusal of its own. The 85 and 104 refusals
  elsewhere at MAJU and in the network change the trajectory, so that G30's float has settled on -39 by the time it
  is decided. The wrong 04:10 decision is avoided, but not by a refusal of that decision.
- Next: two unarmed rows at the integration session, the settle test alone against the reference, and E1's second
  round with the settle test on.

## 2026-12-02: E2's second round: float links only, pooled degrees of freedom: replayed, built and its checks read

**Replay first** (`cs_replay13.py`, `cs_replay14.py`): can the flag act on a held link only when its step matches an
integer change of the pair?
- *The step alone, no.* On E2's first-round ladder the slip's link (held) stepped 12.5 mm; the 32 releases that came
  back on the same integers stepped up to 11.9 mm. The pair footprints on the projection are dense near zero:
  (7, 9) 2.1 mm, (4, 5) 16.9, (3, 4) 19.0, (1, 1) 35.9. Almost any step lies near some pair.
- *Step and stay, no.* The change of the held IF residual between the next m and the previous m epochs (m = 2 to 4),
  tested against the held links' same statistic: that cross-section is heavy-tailed (critical value 30 to 37 MAD), the
  slip reads v 8 to 12, and the false releases' links show steps of 11 to 33 mm against the slip's 23 to 31 mm.
- So the flag falls back to float links, as ruled for this case. Held links stay in the reference and are never
  identified; those beyond the critical value are counted and left to the held-link monitor and the geometry-free jump
  trigger.
- *What catches a (+4, +5) slip on a held link.* Its IF residual is 32.5 mm at the slip epoch, then 22, 21, 19, 13 and
  12 mm as the other states absorb it, against a held cross-section MAD of about 3.3 mm. E1's single-epoch tier sees
  only the first epoch; its level tier needs about 16 epochs. The geometry-free jump trigger, armed in the reference,
  flags it at its epoch.

**Built** (`d003103`):
- float links only, and the same-epoch hold release removed;
- the degrees of freedom pooled over the last 10 epochs, a later pass of an epoch replacing its values
  (`crossSectionTailPooled`, `replace_last`);
- unit suite PostFitSlip 7 cases, 201 cases in all.

**Checks.** Engine `gnss_processor_psf1201j.exe`, sha256 7a9d0bce103522367734d25bf9ff8bc8625fc6a5288a96524c6b7155173bae5d.
Five runs at priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `grade_e2b.py`, output
`grade_e2b.txt`.

| check | result |
|---|---|
| identity, key off | RESULT IDENTICAL |
| ladder 6 h, trigger on with the flag | 0 wrong held link-epochs; every slip flagged at its epoch; 10 float-link flags in 6 h, no hold released; held share hours 2 to 6 88.53 against the control's 88.55 (the first round: 88.09) |
| ladder 6 h, trigger off with the flag | the (+4, +5) slip at S01000SIM G05 is on a held link: not flagged, 6 wrong held link-epochs, as the replay predicted; every other slip flagged at its epoch by IF-TD, MW or loss of lock; held share 87.90 |
| clean simulator 2 h, trigger off with the flag | 43,267 right, 0 WRONG; 3 flags in 2 h (1 and 2 by hour against an expected 5.9 and 5.8: under the stated rate); held share 80.19 against 80.20 |
| day 146 00:00 to 02:00, trigger off with the flag | 4 flags: five high-latitude stations 0.58 and 0.20 per 1,000 in hours 1 and 2, the other stations 0 (the first round: 1.16 and 0.39 against 0.06 and 0.11); the trigger flags 444 times there |

**Reading.**
- The second round removes the first round's cost: no hold is released and the held share equals the control's.
- The pooled degrees of freedom lower the rate below the stated 1e-4 on the simulator and halve the high-latitude
  hours on day 146.
- The flag now covers float links. A slip on a held link is the trigger's (at its epoch) or E1's (later).
- With the trigger on, the flag adds float-link coverage at no cost on these checks. With the trigger off, the held-link
  case is open: it needs card GFI's joint test or the raw geometry-free jump in cycles. That is input to the owner
  table of card GFB.

## 2026-12-02: the G06 item (option B), the post-fit code test: replayed, built and its checks read

**Replay before the build** (`cs_replay15.py`, `cs_replay16.py`). Per line of sight, the larger of its code rows'
statistics, each signal standardized in its elevation band at the epoch, rescaled to a median of 1; Student's t at
0.5e-4 per row, nu on the cross-section pooled over 10 epochs.

| fit point of nu | clean simulator | five days | events flagged at their epochs |
|---|---|---|---|
| 95 % / 99 % | 8.5e-6 | 8.5 to 9.9e-4 (about 9 times the stated rate) | all |
| 99 % with the station's own factor (shrunk) | 8.5e-6 | 5 to 6e-4 | all |
| **99.9 %** (built) | 8.5e-6 | **1.9 to 2.2e-4, flat by hour (about twice the stated 1e-4)** | all: CUSV00THA G06 days 145 to 147 at the band loss and the re-entry (v 80 to 115), WARK00NZL G02 day 146 (75), VOIM00MDG G13 day 143 (32) |

- The field's code tail is heavier beyond the 99 % point than the 99 % fit reads. With the 99.9 % fit the test still
  runs at about twice its stated rate on the field; that is written here beside the table.
- *Cold start.* The 99.9 % fit needs at least 1,000 pooled values (two beyond the point), about 3 epochs of a full
  network. Before that the 95 % point is used (from 100 values), and before 100 values nu is 3. Behind all three
  stands the gross line-of-sight screen with its 12 m cold bound, from the first epoch.

**Built** (`ac897a8`, `network.raim_postfit_code`, default off): `network/qc/PostFitCode` on the shared routine; a
culprit kind `code_los` (the line of sight's code rows left out of the re-solve, its phase kept); the epoch's culprits
in `EpochEvents::Solve::we_code_los`, read by the gross line-of-sight screen's emit edge as an onset at that epoch.
`nom_epoch_lint` passes (no seam signature changed: the solve already writes the epoch's events and the screen only
reads them); `nom_n4_verify --whole` passes after four missing ring-fix declarations were added.

**Checks.** Engine `gnss_processor_psf1201k.exe`, sha256 f56b3a6cb12cb62184c849832943ccec2cf9df2cfbae10ad956c33ac223332f3.
Six runs at priority 3, one per ticket, every run exit 0. Grader `grade_pfc.py`, output `grade_pfc.txt`.

| check | result |
|---|---|
| identity, key off | RESULT IDENTICAL |
| clean simulator 2 h | 43,271 right, 0 WRONG; 5 lines of sight left out |
| day 145, 00:00 to 05:40 | G06's move at 05:15:30 (-5.7 mm on L1C against the unmarked satellites in the control) is gone (under 1.5 mm); the mark moves from 05:16:00 to 05:15:30, the event's epoch |
| day 146, 00:00 to 05:40 | G06's moves at 05:11:30 (-4.8 mm) and 05:13:00 are gone; the mark moves from 05:13:30 to 05:11:00, the event |
| day 147, 00:00 to 05:40 | G06's moves at 05:07:30 (-7.5 mm) and 05:09:00 (-5.3 mm) are cut to -1.8 and -1.7 mm; the mark moves from 05:09:30 to 05:07:30, the event |
| day 146, 6 h | 135 lines of sight left out at 22 stations (4.2e-4 per line-of-sight epoch; the replay read 2e-4); **100 emit marks against the control's 1** (99 onsets of code-outs); built-in user 3D median by hour 2.256, 0.819, 0.034, 0.017, 0.019, 0.030 m against 2.174, 0.831, 0.036, 0.027, 0.019, 0.013 |

**Reading.**
- The test does what it was built for: the gross code row no longer moves G06's product. Most of the 135 code-outs
  are one-epoch outliers (ULAB00MNG G13 for nine epochs running, POTS00DEU G13, DARW00AUS G05) that the screen never
  declares.
- The emit-edge rule built here is wrong: it marks every code-out as an onset. Leaving out a code row prevents a
  product step; it does not create one, so it owes no mark. The 99 extra marks reach the users, and the built-in
  user's hour 6 is worse.
- The consistent rule: a code-out marks nothing; the screen's later declaration of a line of sight that the code test
  left out at that epoch or the one before marks nothing either (its code had already left without a step), and is
  counted. Then the G06 events have neither a move nor a mark, which is what card SMK's users need.
- That is the item's second round (code only, then the same checks).

## 2026-12-02: the G06 item, second round: no mark for a code-out; both edges as events; checks read

**Built** (`9fa0f8a`; ruled by the managing session on 2026-12-02):
- A code-out marks nothing.
- The gross line-of-sight screen's declaration of a line of sight the code test left out at that epoch or the one
  before is unmarked and counted (`quiet_onsets`).
- Both edges are events with identities. `code_out` fires when a line of sight's code rows leave. `code_back` fires
  when a line of sight left out at the previous epoch is not left out at this one. The return is re-validated by that
  epoch's test: its value under the critical value at one epoch.

**Checks.** Engine `gnss_processor_psf1201l.exe`, sha256 7c94c750b06319e54fc67d906467d58d883551ff01ff27d1bd0fc6b2890cdc89.
Six network runs and five user starts at priority 3, one per ticket, every run exit 0. Graders `grade_pfc2.py` and
`grade_pfc2u.py`.

| check | result |
|---|---|
| identity, key off | RESULT IDENTICAL |
| clean simulator 2 h | 43,271 right, 0 WRONG |
| day 145 window | G06's move at 05:15:30 gone; no G06 mark (the control: a -5.7 mm move unmarked, then a mark at 05:16:00 on a still epoch) |
| day 146 window | G06's moves at 05:11:30 and 05:13:00 gone; no G06 mark (the control: -4.8 mm unmarked, mark at 05:13:30) |
| day 147 window | G06's moves cut from -7.5 / -5.3 to -1.8 / -1.7 mm; no G06 mark (the control: mark at 05:09:30) |
| day 146 6 h | 135 code-outs in 101 episodes, 101 returns, 3 unmarked screen declarations; **emit marks 2 against the control's 1** (the first round: 100); built-in user 3D median by hour 2.256, 0.825, 0.025, 0.029, 0.020, 0.011 m against 2.174, 0.831, 0.036, 0.027, 0.019, 0.013 |

**Held-out users of day 146** (starts 03:00 to 06:00 on the 6 h products, key off `_rap_agu3_rsfcx_146_<site>` against
key on `_rap_pfc2_u146_<site>`; 3D median by hour, and the largest error from 05:05 to 06:00):

| user | key off | key on |
|---|---|---|
| WUH2 | 0.390, 0.104, 0.151; largest 1.079 m | 0.391, 0.104, 0.114; largest 0.519 m |
| UTQI | 0.109, 0.054, 0.075; largest 0.131 m | 0.108, 0.054, 0.064; largest 0.100 m |
| POHN | 0.157, 0.141, 0.072; largest 0.174 m | 0.125, 0.139, 0.090; largest 0.168 m |
| BADG | 0.163, 0.013, 0.018; largest 0.044 m | 0.161, 0.012, 0.016; largest 0.044 m |
| KOKB | 0.160, 0.050, 0.043; largest 0.080 m | 0.162, 0.050, 0.042; largest 0.080 m |

The starts write no event file, so whether each user reset G06 at 05:11 is not read here. The products no longer carry
a G06 mark there.

**The rate** (the first round's 6 h day, where the second round's code-outs are the same, 135).
- 135 code-outs form 101 episodes: 85 last one epoch, 11 two or three, 5 four or more. ULAB00MNG G13's nine epochs
  running are one episode, one `code_out` chain with one `code_back`, not nine events.
- 14 code-outs come at a later pass of an epoch (after a re-solve).
- Episodes per line-of-sight epoch: 3.1e-4. Code-outs: 4.2e-4. The replay read 2e-4.
- Where the difference comes from: the engine's critical value sits lower than the replay's (median 7.1 against 8.1 to
  8.2 MAD). The engine's cross-section is the rows of the solve, not the trace's; its pool carries each epoch's last
  pass; and a re-solve changes the cross-section. Most code-outs (64 %) are at v under 10, just past the critical
  value: the field's code tail beyond the 99.9 % point is heavier still.
- The stated rate is therefore not held by the letter: about 3 times 1e-4 by episode. The cost measured here is
  neutral to positive (marks back at the reference's count, the built-in user and four of five held-out users equal
  or better, POHN's hour 3 worse by 1.8 cm).

**Reading.** The second round does what the item was for. On days 145 to 147 the gross code rows of CUSV00THA G06 no
longer move G06's product, and no mark is emitted for them, which is what card SMK's users needed.

## 2026-12-22: one scale for GPS and Galileo in the held-link monitor, read and kept

**Occasion.** The order for the first row on two systems (`gates/week_1221/orders/forgotten_three_rows.md`) stopped at a line of the port inventory of 2026-12-06: the monitor and the settle test put both constellations into one scale.

**What the code does.** `RingFixPostfit.cpp` groups the held links by elevation band only; `RingFixMonitorRow` carries no system. The settle test (`RingFix.cpp`) takes all candidates of an epoch into one cross-section, each over its own stated sigmas.

**What it costs, measured on day 146 of 2026** (`gates/forgotten_1222/pooled_scale.py`, the record of round 50f): Galileo's residual scatters 0.83 to 0.93 times as much as GPS's by band (one epoch), 0.75 to 0.88 times (mean of ten epochs).
Beyond six spreads, per 1,000 values: GPS 9.9, Galileo 5.1 in one scale; 8.3 and 6.9 each in its own.

**A split does not mend it.** The card census replayed the monitor on the record's nine two-system runs (`gates/week_1221/reports/cards-census_13.md`): split by system it releases four right holds on the simulator, in one scale none; on the eight
mornings 8 releases against 6; today's fixed 30 mm makes 25. The run lengths of 4 and 7 epochs were derived with one scale. So the test runs as coded.

**State, 2026-12-22: runs missing.** In the run gate's line with a forecast frozen (`gates/forgotten_1222/FORECAST_BC_FROZEN_20261222_150805.md`): nine networks on two systems, nine on GPS alone, twelve planted wrong holds with their own
controls, stations that creep without being opened, the network's stop of day 154. The two keys are read together, never one alone. It is a new test: the author arms it or not.

## 2026-12-23: both keys on two systems, on GPS alone, on planted holds, at creeping stations and at a stop

Engine m1222r50f; forecast `gates/forgotten_1222/FORECAST_BC_FROZEN_20261222_163417.md`; controls the record of round 50f and runs of their own for the planted cases. Read by one reader.

| read | result | forecast |
|---|---|---|
| eleven planted wrong holds, two systems | nine released as soon as by the fixed rule (2.0 minutes); **S08 E07 after 7.5 and S12 G11 after 6.0 minutes**, the fixed rule after 2.0 each. All decided again rightly, no other link wrong | **missed** (within 4 minutes) |
| planted hold D, GPS alone | released after 2.0 minutes, 4 wrong link-epochs. The fixed rule: 33.5 minutes, 8,071 wrong link-epochs on 68 links | better than forecast |
| clean simulator | 0 wrong; one right hold released on each set (S29 G27; S27 G15) | two systems missed (none) |
| the eight days | releases by the monitor on two systems 0, 0, 1, 1, 5, 0, 0, 3, on GPS alone 0, 0, 0, 0, 2, 0, 0, 1; the fixed rule 25 and 16 | the first of each met, four more than forecast |
| held share; contradicted holds | within 0.19 point; two systems 126 against 131, GPS alone 52 against 51 | met |
| held integers unlike the record's | two systems 0; GPS alone 5 and 54 link-epochs on one link each (days 147, 155) | met |
| three stations that creep (40 mm up, 25 mm east, 20 mm down in half an hour to an hour) | no right hold released, 0 wrong; the station verdict acts at none of them | missed, on the good side |
| the stop of day 154 | nothing unlike the control | met |
| 120 receivers on each set | middle of the changes 0.00 mm, none worse by over 5 mm | met |

**What speaks against an arming, by the frozen forecast:** two planted holds stand four and five and a half minutes longer than today. **What speaks for it:** plant D, which ruins the network for two hours under the fixed rule.

**State, 2026-12-26: with the author.** The two belong on one page: whether a rule that waits for its own statistics in two of twelve cases is worth the one case the fixed rule cannot see.

## 2026-12-27: read by the author's adoption rule: not as it is, proposed beside the fixed rule

The rule of 2026-12-27: a key is adopted when it addresses a problem and does not overall harm the network at a few millimetres; a wrong held integer is harm. Read from the kept outputs of 2026-12-23 and on rerun F (`gates/forgotten_1222/TEST_B_by_the_new_rule.md`, `sgoc.py`, `releases_worth.py`; read once).

- **It addresses a problem:** planted hold D (section above).
- **It fails the second line on day 155 with GPS alone.** The 54 link-epochs of the table above are SGOC00LKA G24, 04:57:30 to 05:24:00, and the record is right: the fixed rule lets the hold (170, 46) go at 04:41, its residual at 84 mm; the link is fixed again at 04:57 at (171, 47), fraction 0.002 to 0.003, in reruns B, E and F alike; no slip lies between, and the phase contradicts the old hold in both runs. With the test the old integer stays to the end of the pass at 05:24.
- **What the fixed rule is worth on rerun F:** 42 releases on thirteen of the sixteen field networks; 29 links not held again, 10 again at the same integer, 3 at another one: SGOC G24, MAJU00MHL G01 (day 147, one cycle, 15 minutes later) and SGOC E23 (day 146, an hour later, a new arc). At MAJU00MHL G01 no integer differs with the test.
- **Not named in the section above:** POHN on day 146 with two systems, a receiver listed apart, goes from 63 to 80 mm with the test. The cause was not looked at. MAJU00MHL G30, 5 link-epochs on day 147, is not judged.

**Proposed, not built:** the test beside the fixed 30 mm rule, either lets a hold go. In `ringFixDecideStep` the fixed rule stands as the test's fallback already. It would keep the needed releases and 2.0 minutes on all eleven planted holds, and gain planted hold D; at most 54 releases in sixteen networks in place of 41. Runs: the planted holds and D with and without, the record's 18 networks, the receivers.

**State, 2026-12-27: in hand, not to be armed as it is.** The runs `_rap_FB*` were deleted on 2026-12-27 with the author's word on the cleanup; their arm files are in `gates/week_1221/cleanup_1227/kept_arms/netstop-next/`.

## 2026-12-27: the settle test alone at a drifting station (SYOG00ATA, day 146): it does not hold the wrong decisions

Run and read by the session regional-loss (`gates/full_network_1227/beidou/RESULT_S1.md`, `s1_read.py`, `s1_read.txt`; run `runs_gec/_rap_S1_n146_3`), not counted a second time. The network of 2026 day 146 with BeiDou in the integer fixing, 00:00 to 03:00, on the settings of its first run (before `network.cycle_slip.gf_arc_jump_hybrid_m` 4), `network.ring_fix.settle_test` true and nothing else, against the same run without it on the same 354 epochs.

- **The wrong decisions at SYOG00ATA pass the test.** C34, E06 and G16 are decided at 00:46:30, 00:49:30 and 00:51:30 with the integers they have without it, and the same 276 GPS and Galileo link-epochs differ from the control with two systems.
- **Why:** the test compares a float over its persistence run, 10 epochs or 5 minutes. The floats of SYOG drift over 30 minutes and more; over the 5 minutes they stand at 2.5 to 4.2 MAD of the epoch's candidates, inside the bar.
- **What it holds back:** 19 links in the network, 229 link-epochs. 16 are decided 1 to 12 epochs later with the same integers. Three are not decided again by 03:00: SYOG00ATA C34 and G29, both the right second decisions, and URUM00CHN C26.
- **Elsewhere nothing moves:** no integer differs in 238,304 link-epochs held in both. Held in the third hour: GPS -0.13 %, Galileo 0.00 %, BeiDou -0.50 % of the held link-epochs.

**What it says:** the test does not see a slow drift of a whole station. It is no evidence on MAJU00MHL G30 of day 147, the case it was built for. The cause at SYOG00ATA is gone on the settings of today. The state of the key does not change.
