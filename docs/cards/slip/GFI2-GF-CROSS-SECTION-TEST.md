# GFI2: the geometry-free jump test from the epoch's cross-section (continuation of card GFI)

**STATUS**

- **id:** GFI2
- **topic:** slip
- **status:** open
- **summary:** Continuation of card [GFI](GFI-GF-IONO-RESIDUAL.md) at the 60 KB bar. Stage 3, by replay (no engine code, no ticket, no new run): the joint test of card GFI with every location, scale and tail parameter taken from the epoch's cross-section (the author's ruling of 2026-12-01: new stations and real time, nothing learned from past days; a statistical, robust method). Form F2 (the station's other links, Student t fitted on the network's pool at the epoch) holds alpha 1e-3 on every quiet day and in the day-146 burst but flags 7 of the 9 ladder slips and detects (1,1) at 0.12 in the burst: not built. The variance the cross-section lacks is each link's own current variance; the hybrid H_m (the link's own last m squares, F2 before) restores detection and robustness, with high-latitude false trips 2 to 5 times alpha. 2026-12-02: the hybrid built behind `network.cycle_slip.gf_arc_jump_hybrid_m` (default off), m = 4 derived (the smallest m flagging the nine ladder slips and detecting (1,1) at power 0.8), a flag only where a slip explains the step better than no slip (T > 0); the network's slant-ionosphere change as an activity term does not reach the stated rate. Short checks S1 to S4 met on engine gfi1202j: identity, the ladder 9 of 9 with the audit equal to the control, the day-146 burst 1.44 per 1,000 [0.80, 2.58] against the present trigger's 444 flags at the five stations, MBAR00UGA's step flagged with the ionosphere-free term. The reference satellite without an IF-TD sample stays weak ((1,1) 0.07 to 0.41).
- **dates in the text:** 2026-12-01 (night); 2026-12-02 (the build, the derivation of m, the short checks); 2026-12-22 (two faults mended, the third reading in its final form); 2026-12-23 and 12-26 (its runs); 2026-12-27 (on the armed record; a wrong integer on day 146; armed; rerun G and a station it takes out); 2026-12-28 (an own scale of nothing; armed: card [GFI3](GFI3-OWN-SCALE-CHECK-2026-12-28.md))
- **knobs / posture:** `network.cycle_slip.gf_arc_jump_hybrid_m` (default 0), ARMED at 4 since 2026-12-27 in the 14 GPS and Galileo and GPS-only reference files, only beside `network.amb_float_drop_jump_by_signal`; `network.cycle_slip.gf_arc_jump_joint_bar` (card GFI) untouched.
- **code:** 2026-12-22: 34847ee, 627fc0c and 18246f7 on branch `net/gf-steps-by-pair-2026-12-22`. 2026-12-02: `69c32d5`, `9d25e55`, `ea1cdfb` on branch `qc/gf-iono-2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/gf_iono`), engine `gnss_processor_gfi1202j.exe` (sha256[:16] 22dd0f621ae25fab).
- **run dirs:** no new run. Read: `D:/GnssProcessorSupport/runs_gps/_rap_usd_n14{3..7}_6`, `_rap_usd_s_6`, `_rap_usd_lad_s_6`; `D:/GnssProcessorSupport/runs_nom/_rap_net305_n145_6`. Scripts and outputs: `D:/GnssProcessorSupport/gates/gf_iono/` (`s16_*`, `s17_*`, `s18_*` to `s21_*`, `grade_hyb.*`). 2026-12-02: `D:/GnssProcessorSupport/runs_gps/_rap_gfi5_*` (short checks; `_rap_gfi3_*` and `_rap_gfi4_*` are the void and superseded engines' runs).
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from the author's words of 18:10: "The jump trigger needs to be suitable for new stations and for real-time, so we don't get to learn from previous historical days, or decades. For the network, why not peek at the other station's ionosphere to decide if the current slant iono link is disturbed? For the user why not look at the behavior of other satellites?"

**Outcome.** The epoch's cross-section alone cannot carry the test. Seven to nine links of one station at one epoch are a mixture of links with different current variances, so the fitted Student t has about 2 degrees of freedom (on the clean simulator too). The test then holds alpha but needs a step of 44 to 62 scales: it flags 7 of the 9 ladder slips and (1,1) at 0.12 in the burst. Scaling each link by its own last ten values gives t(10) tails and restores detection (0.96 to 0.99) and robustness to two slips and station-wide breaks. Built 2026-12-02 with m = 4 derived and a flag only at T > 0; every replayed false-trip rate is then at or below alpha and the short checks are met.

**For the author's reading (2026-12-02).**

1. **The test.** Each 30 s step of a line of sight is tested for a cycle slip by the joint statistic T of its
   geometry-free, wide-lane and ionosphere-free steps against every integer pair (n1, n2). It flags when p < 1e-3 and
   T > 0, so a slip must explain the step better than no slip. Each term is scaled by the line of sight's own variance
   over its last m = 4 unflagged values (Student t, 4 degrees of freedom). Before a line of sight has 4 values, the term
   is scaled by the station's other lines of sight at that epoch, with Student t fitted on the network's pool. No past
   day is used; a new station is tested from its second epoch. Key `network.cycle_slip.gf_arc_jump_hybrid_m`, off by
   default; when set, it replaces the fixed-floor trigger's decision on the same arcs.
2. **Where the numbers come from.**
   - Derived: m = 4, the smallest m that flags the nine ladder slips and detects (1,1) at power 0.8. The decision point
     T > 0 is the likelihood ratio's own.
   - Fixed by hand: alpha 1e-3 (the stated false-trip level of stage 2). The 24 integer pairs nearest no slip in the
     p-value (96 pairs change 1 flag in 20,000). At least 3 other lines of sight for the cold scale (the smallest set
     whose MAD tolerates one other slipped line). The 95 % fit point of the shared routine
     `network/qc/CrossSectionTest`.
3. **The three forms** (day-146 burst at the five high-latitude stations; (1,1) planted on links with an
   ionosphere-free sample):

   | | false trips per 1,000 | flags in the 2 h window | (1,1) detected | ladder | needs |
   |---|---|---|---|---|---|
   | armed fixed-floor trigger | about 10 | 444 | 0.11 | 9 of 9 | nothing |
   | parked past-days bar | 0.785 | 61 | 0.97 | 9 of 9 | the station's own past days |
   | hybrid, m 4 | 1.44 (engine) | 24 | 0.81 | 9 of 9 | the run itself |

4. **The weak spot.** Lines of sight on the station's IF-TD reference satellite have no ionosphere-free sample.
   There (1,1) is detected at 0.07 to 0.41, against 0.16 to 0.23 for the other two forms.
5. **Tried and did not help.**
   - The epoch's cross-section alone (F2): it holds alpha but flags 7 of 9 ladder slips.
   - Set B (the same satellite at other stations): nothing on the 55-station network; on 265 stations, the reference
     links gain at twice the false trips.
   - The network's slant-ionosphere change as an activity term: it lowers the high-latitude rate by a tenth.
   - Qn, an elevation term, and station factors (plain or shrunk) do not lift the cross-section's degrees of freedom.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-01 (night, later): stage 3, the test from the epoch's cross-section, by replay; not built

Ordered by the managing session (`local_b007c645`) on the author's ruling of 18:10: the jump trigger has to suit new
stations and real time, so no bar learned from past days; set A the same station's other satellites, set B the same
satellite from other stations. The standard of the night (the author, on card PSF: "I prefer a statistical (robust)
method"): a statistic, its null distribution, the significance level and the smallest step detected at a stated power;
robust location and scale from the epoch's cross-section; heavy tails handled inside the statistics; no rolling order
statistic and no window length standing in for a distribution; present from the first epoch that has a cross-section.
Build rule: build only if the form meets that standard, holds alpha within its binomial interval on the quiet days and
in the day-146 burst, and flags the nine ladder slips. Replay only: no engine code, no ticket, no new run.

**Which tool counts the ladder against the injected integers.** `gates/gf_iono/grade_gfi_lib.py`, function `ladder()`
(the expected integers are the held integers before each slip plus its injected cycles), as `grade_nb.py` uses it for
S2. The run-end truth audit line does not: its truth does not carry the injected cycles, hence its 1,184 "wrong" on
every ladder run (card GFI, section of the turn).

Scripts and outputs (`gates/gf_iono/`): form F2 `xsec2_lib.py`, `s16_f2.py`, `s16_out.txt`, `s16_falsetrips.csv`,
`s16_detection.csv`; the hybrid `s17_hyb.py`, `s17_out.txt`, `s17_falsetrips.csv`, `s17_detection.csv`; the trials
`s16_qn_quick.py`, `s16_diag.py`, `s16_f4_quick.py`, `s17_hfit.py`, `s17_hsta.py`, `s17_heb.py`, `s17_hf.py`; helpers
`fastmed.py` (a sort-based nanmedian, identical to numpy's) and `tsf_table.py` (Student's t survival function tabulated
from the incomplete beta, relative error 0.2 % between 1e-3 and 1e-6). Controls `_rap_usd_n14{3..7}_6`, `_rap_usd_s_6`,
`_rap_usd_lad_s_6` (runs_gps); dense run `_rap_net305_n145_6` (runs_nom). alpha 1e-3. False trips are counted on card
GFI's population (b3c's exclusions: MW, IF-TD and loss of lock within 10 minutes, arc epochs under 20, day 146's real
clusters). The form of stage 3's first trial (a link's own 20-epoch interquartile scale centred on the station; replay
`s15_stage3.py`) is a rolling order statistic: set aside under the standard, its replay stopped.

### 1. Form F2: everything from the epoch's cross-section

The statistic in five lines:
1. Per link, three samples: GF `y2 / M` (second difference over the thin-shell slant factor; `d / M` at an arc's second
   epoch), the one-epoch MW step, the IF-TD sample `(dd - med) / emap` (none on the IF-TD reference satellite).
2. Each is centred on the leave-one-out median of the station's other links at the epoch and scaled by their
   leave-one-out 1.4826 MAD, times `sqrt(1 + pi / (2n))`; at least 3 other links.
3. Null distribution: a scaled Student t per term, fitted at each epoch to the network's pool of standardized values by
   two robust quantiles (median and 95th percentile of |z|), giving nu and the scale factor k.
4. The joint statistic is D's, `T = max_n [2 y'W Delta_n - Delta_n'W Delta_n]` over |n1|, |n2| <= 30.
5. p is the union bound over the 24 nearest lattice points; each point's tail is the larger of a Welch-Satterthwaite t
   and the single-big-jump sum `sum_i P(t(nu_i) > z / |a_i|)`. Flag when p < alpha. (A Welch-Satterthwaite t alone
   gave 3.5 per 1,000: with nu near 2 the sum's tail is carried by one term.)

| reading | F2 (set A) |
|---|---|
| false trips, HL links with an IF sample, quiet days 143 to 147 | 0.94, 1.05, 0.47, 0.33, 0.54 per 1,000: all hold |
| day-146 burst, HL IF links / HL reference links | 0.13 / 0.91: hold; even with the quiet hours (0.33 / 0.00) |
| every station, five days | 0.47 to 0.57 per 1,000; one group outside: day 144 HL reference links 2.29 [1.16, 4.50] |
| clean simulator | 375 flags of 327,778 (1.14 per 1,000; D at 34.8: 6) |
| per-term calibration (beyond each term's own t critical value) | GF 0.60 to 0.72, MW 0.38 to 0.44, IF 0.94 to 1.11 per 1,000 |
| fitted nu (median per epoch) | GF 2.1, MW 2.1, IF 2.3 to 2.4 on the field; simulator GF 2.8 |
| ladder | **7 of 9**: missed S01000SIM G11 at 268200 (no IF sample, p 5.7e-3) and S15000SIM G11 at 273600 (p 3.2e-3) |
| planted, HL IF links, burst | (1,0) 0.88, (0,1) 0.76, (1,1) **0.12**, (2,2) 0.38, (4,5) **0.15** (D at 34.8: 0.97 to 0.99) |
| planted, HL IF links, quiet 144 / 145 | (1,1) 0.23 / 0.15, (4,5) 0.47 / 0.25 |
| smallest step at power 0.8 (HL, median scales, critical distance 44 to 62 scales) | GF alone 0.85 to 1.58 m, IF alone 0.24 to 0.31 m; (1,1) not detected |
| two slips at one station ((1,1) on both) | each 0.23 to 0.29 |
| station-wide break | random pairs: 10 % of links flagged; (1,1) on every link: 0 (it cancels in the station's centring) |
| satellite-side step on every station | (1,0) and (4,5) named a satellite event (binomial count at alpha) every time, (1,1) 0.95 |
| cold start | present from a station's second epoch (GF and MW on 99 to 100 % of links, IF 88 %); first ten epochs 0 to 0.92 per 1,000 |

F2 meets the letter of the standard and holds the rate, but fails the build rule on the ladder (7 of 9). Its detection
at high latitude is far below the present joint test's. **Not built.**

### 2. What the cross-section lacks: each link's own current variance

nu near 2 on every day, in the burst and on the clean simulator alike, puts the critical distance at 44 to 62 scales.
The trials, on 200 to 300 epochs of day 145 (`s16_diag.py`, `s16_qn_quick.py`, `s16_f4_quick.py`, `s17_hsta.py`,
`s17_heb.py`):
- Qn in place of the MAD (82 % efficiency against 37 %): nu 2.4. The scale estimator's own noise is not the cause.
- Elevation: the median |z| falls from 0.77 (15 to 20 degrees) to 0.51 (above 60) for GF and from 1.07 to 0.40 for MW,
  but links above 30 degrees alone still fit nu 2.2 (GF) and 2.5 (MW).
- Each link divided by its own mean square over its last 10 values (no cross-section): fitted nu 8.7 to 10.2 and k 1.01
  to 1.02 on all three terms, which is t(10), the law that scale implies. Cumulative over the arc: nu 6 to 15, but the
  extreme tail exceeds the t critical value 4 to 8 times. Last 20 values: nu 11 to 18.
- A station factor from the epoch's cross-section (median |u| of the station's other links) brings nu back to 3 and
  (1,1) to 0.53. Shrunk toward the network's by empirical Bayes (between-station variance from the epoch's stations):
  the between-station spread is within sampling noise (tau 0), so the shrinkage is full and nothing changes.

So the station's cross-section at one epoch is a scale mixture of links whose current variances differ. The variance
missing from the normal law is the link's own current variance, which seven to nine links at one epoch cannot supply.

### 3. The next form: the link's own variance, with F2 before it exists (hybrid H_m)

Per term, `u = x / s_own` with `s_own^2` the mean of the link's previous m squares, a scaled chi-square with m degrees
of freedom, so u ~ t(m) under a locally stationary Gaussian law; F2 until the arc holds m values (the whole of a
station's first ten epochs). Same joint statistic and p-value. Replay (`s17_out.txt`, `s17_hf.py`):

| reading | H10 (t(10)) | H20 (t(20)) | H10, t fitted on the epoch's pool |
|---|---|---|---|
| HL IF links, quiet days 143 to 147, per 1,000 | 2.8 to 4.7 | 3.6 to 7.9 | 2.1 (144), 3.2 (146 quiet) |
| day-146 burst, HL IF / HL reference | 4.7 / 9.1 | 6.8 / 10.9 | 2.9 / 10.0 |
| mid latitude, all links | 0.76 to 1.30: hold | 0.29 to 0.90: hold | |
| every station | 1.13 to 1.45 | 0.93 to 1.48 | 0.79 (144), 0.94 / 0.97 (146 burst / quiet) |
| clean simulator, of 327,778 | 491 | 284 | |
| ladder | 8 of 9 (missed 280830, one epoch after G12's first slip, whose spike is inside its last 10 values) | 9 of 9 | 8 of 9 (280830 at p 6.7e-3) |
| planted (1,1), HL IF links, burst / quiet | 0.99 / 0.98 to 0.99 | 0.98 / 0.98 | 0.96 / 0.98 |
| planted (1,1), HL reference links, burst / quiet | 0.26 / 0.34 to 0.58 | 0.29 / 0.40 to 0.60 | 0.21 / 0.46 |
| smallest step at power 0.8, HL (critical distance 7 scales) | GF alone 100 to 160 mm, IF alone 38 to 45 mm; (1,1) d 17 to 21 | | |
| two slips at one station / station-wide break | 0.97 to 1.00 each / 99 to 100 % of links | | |
| satellite-side step | (1,1), (1,0), (4,5) flagged at 99 to 100 % of stations and named every time | | |

The hybrid restores the power and the robustness, and its rate is even between the burst and the quiet hours (2.9
against 3.2 per 1,000 with the fitted tails). At the five high-latitude stations it runs 2 to 5 times alpha. An F test
on the station's other links (their mean u^2 against F(n, m) at alpha) never fires on these days, so the excess is not a
station-wide change of activity. Whether it is real small slips that MW, IF-TD and loss of lock do not mark, or tails
heavier in time than t(m), is not separable without truth; the clean simulator (1.5 and 0.9 per 1,000) shows no gross
miscalibration. The form also takes a window length m, stated as the t's degrees of freedom: whether that meets "no
window length standing in for a distribution" is the managing session's ruling. Not built.

### 4. Set B against set A; reference links

Set B (form C: the other stations' same satellite, offsets and weights from the measured spread over at least 5 common
satellites, combined with set A by inverse variance; F2's tail fit), day 145 (`s16_out.txt`, section 4):

| network | nearest station, median (90th percentile) | stations weighing in B | GF scale with B over A, median | false trips per 1,000, A / C | (1,1) IF links, A / C | (1,1) reference links, A / C | (2,2) reference links, A / C |
|---|---|---|---|---|---|---|---|
| 55 stations | 1,967 km (2,675) | 10 | 0.76 | 0.51 / 0.59 | 0.48 / 0.36 | 0.14 / 0.15 | 0.53 / 0.57 |
| 265 stations | 199 km (1,009) | 51 | 0.65 | 0.48 / 1.12 | 0.51 / 0.40 | 0.14 / 0.24 | 0.55 / 0.69 |

B narrows the GF scale by a quarter to a third, but its residuals are heavier tailed (fitted GF nu 1.6 against 2.1), so
on links with an IF sample it detects less. On the dense network it lifts the reference links ((1,1) 0.14 to 0.24, (2,2)
0.55 to 0.69) at twice the false trips. On the 55-station network (stations 2,000 km apart) it adds nothing. The
network's slant-ionosphere change (`network_ionosphere.csv`, `iono_total_m`) was not read in this replay: an open
item for the next form.

Reference links (no IF sample) are the weak point of every form: (1,1) 0.00 to 0.04 under F2, 0.21 to 0.60 under the
hybrid.

### 5. Fixed by hand, and how the two forms relate

Fixed by hand: alpha (1e-3); the 24 nearest lattice points of the union bound; at least 3 other links (the smallest set
whose MAD tolerates one other slipped link); the quantile pair of the tail fit (95th percentile over the median; the
99th gives rates within 0.6 per 1,000 of it and the same ladder, 7 of 9); for the hybrid, m. The thin-shell height and the 30-cycle lattice are
stage 1's.

Note on the two forms: the parked stage 2 bar learns a station's tail from its own past days; the hybrid takes each
link's variance from its own last minutes and the epoch's cross-section covers the cold start. Where a permanent
station has a history, its past days could fix the tail shape (nu) that the epoch's pool cannot, at high latitude in
particular.

**Shared routine.** F2's robust value with a t critical value whose degrees of freedom come from the epoch's
cross-section by a quantile ratio is the rehost-frame session's post-fit link test (`gates/gf_burst/e12/cs_replay7.py`:
nu from q99 over q50, the critical value `t(nu; 1 - alpha/2) / t(nu; 0.75)`). It holds the stated rate here as well
(F2). If either card is built, the two share one owner for that routine.

## 2026-12-02: the hybrid form built (default off), m derived, short checks S1 to S4

**The managing session's ruling** (`local_b007c645`, after reading stage 3): the hybrid is accepted. A line of sight's
own variance over its last m values with a Student t of m degrees of freedom is a statistical estimator, not a window
standing in for a distribution: the variance is the sample variance of the link's own recent values in the same run,
the degrees of freedom are the number of values it rests on, no earlier day is needed, and F2 covers the arc's first m
epochs, so a new station is tested from its second epoch. m is derived, not chosen: the smallest m that flags the nine
ladder slips and detects the planted (1,1) at the stated power.

**The build.** Key `network.cycle_slip.gf_arc_jump_hybrid_m` (int, default 0: off and identical; ledger UNVALIDATED),
on `qc/gf-iono-2026-12-01` after the merge of `int/2026-12-01` at `b99541c` (`68bb59d`): commits `69c32d5` (the form),
`9d25e55` (the IF-TD sample reaches the trigger under the hybrid key alone; engine `gfi1202h` ran without it, its short
checks void) and `ea1cdfb` (the decision point T > 0, below). Code: `include/network/slip/GfArcJump.hpp` (banner section
"The hybrid form", constants with their reasons, the arcs' own histories, counters), `src/core/network/slip/GfArcJump.cpp`
(`gfArcJumpHybridPValue`, `gfArcJumpLooCentreScale`, the drain in three steps: step every station, fit the cold terms on
the network's pool, decide and answer in station order), the cold fit through `network/qc/CrossSectionTest` and
`math/StudentT` (one owner with card PSF's post-fit monitor, no second copy). Engine `gnss_processor_gfi1202j.exe`
(sha256 22dd0f621ae25fab). Unit suites: GfArcJump*, CrossSectionTail, StudentT, RingFix*, PostFitSlip, ConfigMemberDump,
ConfigAskedVsInEffect* 232 passed, 25 skipped, 0 failed on `9d25e55`; GfArcJump*, CrossSectionTail, StudentT, PostFitSlip
56 passed on `ea1cdfb`, with the new suite GfArcJumpHybrid (8 cases).

### 1. The decision point T > 0

The first engine with the IF term (`gfi1202i`, m 4) met S1 to S4 by their letter, but 92 % of its flags had T <= 0:
steps that reject no slip at alpha but that no integer pair explains better (631 of 687 on the 6 h simulator ladder run,
165 of 207 in the day-146 burst window, 251 of 273 on day 147; at MBAR00UGA G05, 21 refloats in 15 minutes). Each was a
refloat, and on the simulator they took the wrong decisions from 8 to 33 (run-end truth audit, wrong held link-epochs
6,774 against the control's 1,184, which are the injected links' audit artifact). A slip is now declared only where the
likelihood ratio favours a slip (T > 0, its decision point, the same zero floor found for the learned bar in card GFI's
S5) and no slip is rejected at alpha; a step that fits no integer pair better than no slip is counted
(`hybrid_rejects_no_pair`), not flagged. The replay of the derivation repeated under this rule (`s21_m.py`) gives the
table below; the first derivation without it (`s18_m.py`, `s18_table.txt`) is kept as the record that led to it.

### 2. m, derived (`s21_m.py`, `s21_table.txt`)

Replay as the engine decides: flagged values stay out of the own history (two passes), F2 before m values, alpha 1e-3,
flag at p < alpha with T > 0. Planted pairs on 2,000 high-latitude links with an IF sample (1,000 reference links), day
144 and the day-146 burst. The analytic column is the critical distance at power 0.8 over the (1,1) pair's distance at
the burst's median scales (below 1: detected at power 0.8).

| m | ladder | (1,1) IF links, 144 / burst | (1,1) analytic | (2,2) IF, burst | (4,5) IF, burst | (1,1) reference, 144 / burst | HL IF false trips 144 / burst | every station 144 / burst | clean simulator |
|---|---|---|---|---|---|---|---|---|---|
| 3 | 8 (S01000SIM G11 missed) | 0.59 / 0.45 | 1.42 | 0.77 | 0.63 | 0.25 / 0.02 | 0.35 / 0.65 | 0.06 / 0.06 | 0.07 |
| **4** | **9** | **0.88 / 0.81** | **0.86** | 0.96 | 0.92 | 0.41 / 0.07 | 0.27 / 1.05 | 0.06 / 0.15 | 0.10 |
| 5 | 9 | 0.93 / 0.93 | 0.66 | 0.99 | 0.97 | 0.48 / 0.11 | 0.12 / 0.52 | 0.05 / 0.09 | 0.13 |
| 6 | 9 | 0.97 / 0.96 | 0.56 | 1.00 | 0.99 | 0.53 / 0.16 | 0.16 / 0.52 | 0.04 / 0.15 | 0.13 |
| 8 | 9 | 0.99 / 0.98 | 0.46 | 1.00 | 0.99 | 0.57 / 0.23 | 0.00 / 0.92 | 0.03 / 0.24 | 0.13 |
| 10 | 9 | 0.99 / 0.99 | 0.41 | 1.00 | 0.99 | 0.58 / 0.27 | 0.08 / 0.92 | 0.06 / 0.30 | 0.14 |

False trips per 1,000. Critical distance at power 0.8 for (1,1), in scales: 27.8 (m 3), 16.1 (4), 11.9 (5), 9.9 (6),
8.0 (8), 7.1 (10), against the pair's 17 to 20 scales (burst median scales GF 19 to 22 mm, MW 138 to 154 mm, IF 5.5 to
6.3 mm). **m = 4 is the smallest m that meets both conditions**; m 3 misses a ladder slip and detects (1,1) at 0.45 to
0.59. The margin at m 4 is narrow ((1,1) 0.81 in the burst); m 5 would detect it at 0.93. Under the decision point
every false-trip rate in the table is at or below alpha, on the quiet day, in the burst and on the clean simulator.
Without it (`s18_table.txt`) the same m ran 1.7 to 2.1 per 1,000 at the five high-latitude stations and 1.75 on the
simulator, and the rate at those stations grew with m (4.7 to 8.9 at m 20): the T <= 0 excursions were the excess.

### 3. The three forms side by side

| | armed fixed-floor trigger (0.04 m, multiplier 6) | parked bar from past days (joint test, 34.8) | hybrid, m 4 |
|---|---|---|---|
| needs | nothing | the station's own past days | the run itself; F2 from a station's second epoch |
| false trips, five high-latitude stations, day-146 burst | about 10 per 1,000 (stage 1: 10.5); 444 flags in the window against the parked bar's 61 | 0.785 per 1,000 | 1.05 per 1,000 (replay); engine below |
| false trips, same stations, quiet days | not measured on this population | 0.445 to 2.216 | 0.27 (day 144, replay) |
| ladder | 9 of 9 | 9 of 9 | 9 of 9 |
| planted (1,1), burst, IF links / reference links | 0.11 / 0.23 | 0.97 / 0.16 | 0.81 / 0.07 |
| planted (4,5), burst, IF links | 0.96 | 0.99 | 0.92 |
| clean simulator, per 1,000 | | 0.02 (6 flags) | 0.10 |

The reference links without an ionosphere-free sample stay the weak spot of every form: (1,1) at 0.07 to 0.41 under
the hybrid at m 4 (0.21 to 0.60 at m 10). Whether the remaining high-latitude flags are real small slips or heavier
tails cannot be told without truth.

### 4. Fixed by hand, each with its reason

- alpha 1e-3: the managing session's ruling 2 of stage 2, the one stated false-trip level (1 per 1,000 link-epochs).
- the 24 integer pairs nearest no slip in the union bound: 96 pairs flag 45 against 46 of 20,000 background
  link-epochs and detect (1,1) at 0.933 against 0.939 (day 144, m 4, before the decision point; `s20_knear.py`): the
  farther pairs do not carry the bound.
- at least 3 other lines of sight for a cold term: the smallest set whose MAD still tolerates one other slipped line of
  sight.
- the tail fit's quantile point, the 95 % point over the median: the shared routine's fit point (CrossSectionTest);
  the 99 % point gives rates within 0.6 per 1,000 and the same ladder (stage 3).
- the decision point T > 0 is not a chosen number: it is where the likelihood ratio favours a slip.

### 5. The network's slant-ionosphere change as the activity term (replay, `s19_iono.py`, `s19_out_m10.txt`)

The author's suggestion: the station's other lines of sight's one-epoch change of the network's slant ionosphere
(`network_ionosphere.csv`, `iono_total_m`, over the slant factor) as the activity at the epoch, against the same
activity over the link's own history window, scaling the GF term's own variance. At m 10, single pass, before the
decision point, inflation only: high-latitude IF links 2.83 to 2.52 (day 144), 4.71 to 4.19 (burst), 3.67 to 3.39 (day
146 quiet) per 1,000, the ladder and the detection unchanged. Scaling both ways deflates the quiet hours (13 to 21 per
1,000). It does not bring those stations to the stated rate; the decision point does (section 2). Not the next form.

### 6. Short checks on engine gfi1202j, m 4 (one run per ticket, priority 3)

Arms are copies of the control runs' own files (`_rap_usd_*`) with the key and the run paths changed
(`make_arms_hyb5.py`); grader `grade_hyb.py`, `grade_hyb.txt`, identity `s1h5_*.txt`. Every run exit 0, every epoch
emitted.

| # | check | result |
|---|---|---|
| S1 | identity, key off, against `int1201m` on the same files: 2 h simulator, 2 h day 145 | **met**: RESULT IDENTICAL as a whole on both pairs (40 of 40 products and traces) |
| S2 | ladder, 6 h simulator, slip-aware grader (`grade_gfi_lib.ladder`, against the injected integers) | **met**: 9 of 9 slips flagged at the present trigger's epoch, 0 wrong held link-epochs after them; the run-end audit equals the control's (wrong decisions 8 against 8; its 1,184 "wrong" are the injected links' artifact). 44 flags in the run against the present trigger's 23; the weakest slip S01000SIM G11 (1,1), no IF sample, p 9.0e-4 |
| S3 | day-146 burst, hours 1 and 2 | **met**: 11 flags in 7,642 high-latitude link-epochs with an IF sample = 1.44 per 1,000 [0.80, 2.58], its interval reaching the stated 1; 0 of 1,100 on the reference links. At the five stations 24 flags against the present trigger's 444; over the network 42 against 512 |
| S4 | day 147, MBAR00UGA G13 at 267660, 2.5 h | **met**: flagged with the ionosphere-free term (pair (30,-30), p 5.8e-19), beside MW and IF-TD; MBAR00UGA's only flags are G13 at the step and the next epoch |

Run-end lines (steps with p below alpha that no integer pair fits better than no slip, not flagged): ladder 44 flags
and 437 such steps; day 146 42 and 115; day 147 21 and 155. Cold terms are 1.4 to 2.8 % of the terms (mean fitted nu
2.2 to 2.6, never on a small pool). The row at integration waits for the managing session's word.

## 2026-12-22: two faults of the build, found before its first run on two systems, and the third reading in its final form

**Occasion.** The managing session's order of 2026-12-22 (`gates/week_1221/orders/forgotten_three_rows.md`, addendum of 14:11): the key had its row on GPS alone since 2026-12-02 (card
[GOR3](../../refound/GOR3_gps_only_reference_continued_2026-12-02.md)) and none on two systems. Two readers of the card census and this session read the code before a run was started.

**The two faults.**

1. **One table of whole-cycle steps for every pair of carriers.** The steps of a slip (n1, n2) in the three readings were those of GPS L1/L2, for Galileo E1/E5a as well. One cycle on both bands moves the geometry-free phase by
   -53.9 mm on GPS L1/L2 and by -64.5 mm on E1/E5a. The statistic T suffered little (at most a few per cent of it on slips of up to nine cycles), the slip it names was often another one: (4, 5) on E1/E5a read as (5, 6).
2. **The ionosphere-free reading held more than the link's own step.** It was the IF-TD detector's double difference, which holds the steps of the clocks of both its satellites, and the slips and the noise of the station's reference
   satellite. A step of +0.5 m of G22's clock on the simulator would have been called a slip at 13 of the 15 stations that see it, and on 18 links of other satellites at the two stations that have G22 as reference (replay).
   A reference satellite had no such reading at all: one cycle on both bands there was this card's weak case (section on the short checks: 0.07 to 0.41).

**The mend** (branch `net/gf-steps-by-pair-2026-12-22`, 34847ee, 627fc0c and 18246f7; both keys off, so no reference run changes).

- `gfSlipSteps(f1, f2)`: a table for each pair of carriers, GPS L1/L2 as before to the bit. The receiver's armed jump test reads that table through the same functions.
- `satelliteStepLinkOwn` (`network/slip/SatelliteStep.hpp`): the link's own step. The satellites' steps are taken out by the two-way reading that the clock anchor's release uses; then the middle of the station's OTHER satellites of the
  constellation is taken out, the reference with its 0. So the reference has a reading, and its slips are no other link's. The link itself stays out of the middle: with it in, the satellite in the middle read exactly 0 for epochs on
  end, its own scale fell to nothing, and 41 false flags were added on day 146 (tried and dropped the same day).
- The test makes the two-way reading itself; it needs `network.cycle_slip.if_phase_td`, and the loader says so where that is off.

**By replay on the record's own traces** (round 50f; the census's replay of the test, which gives 87 flags on day 143 where the engine gave 88 on 2026-12-02; `gates/forgotten_1222/replay_a.py`, `replay_station.py`):

| | today's armed test | as built, own tables, satellites' steps out | the final form |
|---|---|---|---|
| clean simulator, GPS alone: flags, all false | 14 | 40 | **4** |
| clean simulator, two systems | 30 | 104 | **11** |
| (1, 1) on a reference satellite, high latitude, day 146 | - | 19 % | **98 %** |
| the same, day 153 | - | 8 % | **93 %** |
| twelve such slips planted at CHUR, CAS1 and SCTB, day 146 | 1 of 12 | - | **12 of 12** |
| flags, GPS alone, days 143 to 147 | 397, 363, 621, 799, 919 | 91, 89, 77, 107, 80 | 81, 86, 80, 98, 72 |
| flags, GPS alone, days 153 to 155 | 958, 768, 1,148 | 66, 60, 148 | 64, 50, 144 |
| CHUR, day 153, 05:35 to 05:50, two systems | 55 | - | 3 |
| +0.5 m on G22's clock | 0 | 0 | 0 by construction (unit cases) |

- **One scale for both systems in the cold terms stays.** Galileo's geometry-free step scatters 1.23 times as much as GPS's at one station and epoch (the ratio of the two pairs' answers to the ionosphere, 1.226), its wide lane 0.74 times.
  A cross-section by system was tried in the replay: 114 false flags on the clean simulator against 104, no gain. Fewer links make a poorer scale.
- **What the replay cannot show:** the chains that the reference gate has moved (the unit cases do), and everything that follows a flag.

**State, 2026-12-22: in hand.** Next: the engine's build with its unit cases; the runs on two systems and on GPS alone, the clock step and the planted slips, with a forecast frozen from this table. It changes a test, so the author arms it or not.

## 2026-12-23 and 12-26: the runs of the final form

Engine `gnss_processor_ns1222b.exe` (dff46fb4260b8013, 18246f7 on int 515f052), m = 4. Forecasts `gates/forgotten_1222/FORECAST_A2_FROZEN_20261222_154357.md` and `FORECAST_A3_FROZEN_20261223_003800.md`; controls: the record of round 50f (GE11, BA11). Read by one reader.

| read | result | forecast |
|---|---|---|
| +0.5 m on G22's clock, simulator | the engine before the mend names G22 at 13 stations, the mended one at none, and no other satellite | met |
| twelve slips of one cycle on both bands on reference satellites, CHUR, CAS1, SCTB | day 146: 12 of 12 at their epoch, the armed jump test 1; day 153: 12 of 12, the armed test 3. Every link afterwards at its integer plus (1, 1) | met |
| 24 slips on the simulator, two systems | 24 of 24, none held wrongly; the armed tests the same | met |
| clean simulator | 0 wrong; flags 11 against 30 (two systems), 6 against 14 (GPS alone) | met |
| flags a day, days 143 to 147 and 153 to 155 | two systems 144, 109, 96, 129, 131, 150, 100, 184 against 758 to 2,090; GPS alone 80, 84, 73, 105, 65, 62, 56, 133 against 363 to 1,148 | three of sixteen outside the tenth |
| held share, last four hours | higher in all sixteen: two systems by 0.4 to 1.6 points, at high latitude by 2.4 to 9.0; GPS alone by 0.5 to 1.8 and 2.4 to 10.2 | met |
| held integers unlike the record's, free of frames | two systems 0 on eight days; GPS alone 12 link-epochs on one link (day 147) | met |
| holds the phase contradicts, eight days | two systems 137 against 131, GPS alone 52 against 51 | met |
| 120 receivers on each set | middle of the changes -0.03 mm (two systems) and +0.05 mm (GPS alone); worse by over 5 mm: none, and one: KOKB on day 146, +26 mm, it loses its holds from 04:00 on; no lasting hold lost or won | met |
| a stop of the whole network, 02:00 to 03:00, days 146, 147, 154, 155 | 0 to 5 flags in the first five minutes back against 78 to 181; no station taken out; link-epochs unlike the uncut day 305, 8, 0, 0 against 323, 82, 0, 0 without the key | met but for the first hour's share on day 155 (43.0 against 45.4 %) |

- **The planted slips did no harm without the key either.** The reference gate of the IF test had let all twenty-four links go at their epoch, and none was held at a wrong integer. The key names the slip; its gain on real data is the flags it does not raise.
- **Contradicted holds by day are not even** (day 147 19 against 14, day 153 11 against 8, day 154 19 against 15). Of the 15 new names on these three days the record holds 13 at the same integers for 91 to 100 % of the time: the audit sees them now and did not before. Two are holds the record does not have (SGOC E27, CHUR E11).
- **Key off:** products the same to the byte on the simulator and on a stop of day 146. Three traces differ, in columns of computing time only (`ms`, `loop_ms`, `ms_per_epoch`, `ms_per_epoch_window`; `three_traces.py`).
- **KOKB on day 146 (GPS alone, 26 mm worse), the cause, 2026-12-27:** one decision of the receiver at a threshold, no wrong integer. Until 04:09:00 both runs agree (two pairs held; 129 and 131 mm). At 04:09:30 the control passes the check on the pairs' fractions and fixes six pairs. With the key the check fails, and still does at 04:17:30, though the pairs' fractions differ by under 0.01 cycle. The two old pairs leave with their satellites at 04:20:30 and 05:02:30 (`kokb2.py`, `kokb3.py`). The table's words "loses its holds from 04:00 on" are to be read so.
- **Second reading, slipmove-r50b, 2026-12-26: agree** (`gates/forgotten_1222/SECOND_READING_key_A_slipmove.md`; the counts of planted slips, of the clock step and of the flags on three days and the simulator repeated with a script apart). **A limit it names:** slips of the same size on most satellites of a station at one epoch are left to the other slip tests, since the middle of the station's other satellites is then a slip itself. On days 146 and 153, 57 station-epochs have half a constellation named by some test; the one that other tests confirm (URUM00CHN, day 153, 04:28:00, 8 of 9) is flagged at all eight links with the key.

**State, 2026-12-26: with the author.** The test does what it was made for on both file sets; it is a change of a test, so he arms it or not. Merged onto int b306dd8 for round 51, key off; on the merged tip the build and its 189 unit cases pass (engine `gnss_processor_ns1227.exe`, 1ea38af5fe988614).

## 2026-12-27: on the armed record; a wrong integer on day 146 that the table above denies

**Correction to the table of 2026-12-26.** Its line "held integers unlike the record's, free of frames: two systems 0 on eight days" counted only the links off the tree. With the links of the tree counted, seven of the eight days have 0 and **day 146 has 614 link-epochs on one link**: MBAR00UGA E05, (-9, -12) cycles, 00:53:00 to 05:59:30. The line stood in the reader's output of 2026-12-22 (`gates/forgotten_1222/out/night/FA_n146.txt`) under the forecast's limit of 1,000 a day and was not looked at. The other results of that table stand.

**Which run is right: the record.**

| MBAR00UGA E05, day 146 | record (rerun E) | with the key |
|---|---|---|
| slant ionosphere at 00:53:00, 27 degrees of elevation | 2.34 m | 0.66 m |
| the same, with the key less the record, 00:45 to 05:30 | | -2.0 to -1.4 m |
| named by the block Baarda test, whose bar is 4 | once, at 5.6 | at 32 of 32 looks from 00:45 on, at 40 to 178 |
| E05's slants at 00:53:00 at 22 other stations, with the key less the record | | within 0.06 m (WTZR00DEU +0.32 m) |

**The chain of events** (`gates/forgotten_1222/mbar/`):

1. 00:33:00, with the key: E05 is hung in the tree on MBAR00UGA, at a target rounded from the link's float (`rehost_carry`, not known, one epoch after the ring fix had refused the same link for its odds). A free choice of a frame, since no link of E05 is decided yet.
2. 00:43:30: WTZR00DEU comes back on E05 after three epochs without it. The receiver flags the break; L1C comes back alone, so no pair of signals spans the gap. Its level had moved by 12.7 m (-7.99 to -20.65 m, the record's later value). The arc is reopened at the old level with its birth variance, a sigma of 0.17 m, and its slant reads 13.5 m where 4.3 m stood before. The prior test names the arc at this epoch and the next two (14.9, 25.1 and 6.9 for a bar of 6).
3. In the record 18 links of E05 are held at this epoch, MBAR00UGA's among them. WTZR00DEU's own link was held as well, so its release had reopened the arc to 1 m, not to 0.17 m; it reaches the new level in two epochs and no other link moves. With the key no link of E05 is held, and E05's phase level follows the bad arc. MBAR00UGA alone cannot follow, its integer being the tree's: its slant takes the step, -0.6 m at 00:43:30 and -2.0 m at 00:46:00.
4. 00:52:30 to 01:04:30: E05's other links are decided on the shifted level, all by the same (9, 12). On E1/E5a that pair is a near-null: 17 mm of the ionosphere-free phase, 1.35 m of the geometry-free. The phase cannot contradict it, the code does.

**Read so:** the key does not make the error. It changes which links are flagged and which tree is grown in the first hour, and on this day it left a satellite on one link at the minute of a bad return. The error itself is the return's: an arc folded at a level that its receiver had declared broken, the case of `network.amb_float_drop_jump_by_signal` (card RSW). Two runs of day 146 with that key and the two others armed after round 51, with and without this one, are made (`FORECAST_M51_FROZEN_20261227_061020.md`).

**On rerun E's files** (engine `gnss_processor_ns1227.exe`; `FORECAST_E51_FROZEN_20261227_000504.md`):

| read | forecast | simulator | day 146 | day 147 | day 153 |
|---|---|---|---|---|---|
| jump flags, record and key | within a tenth of 11, 129, 131, 150 | 30, 11 | 1,668, 130 | 1,863, 132 | 1,813, 155 |
| held share, last four hours, per cent | days +0.3 to +1.6 | 73.27, 73.31 | 71.91, 72.32 | 70.91, 72.49 | 70.72, 72.19 |
| held integers unlike the record's, free of frames, the tree's links counted | at most 100 link-epochs | 0 wrong against the truth | **614, missed** | 0 | 0 |
| holds the phase contradicts | within 4 | not read | 13, 16 | 16, 23, **missed** | 9, 12 |

The contradicted holds of the three days are 51 against 38; the same three days had 48 against 39 on the record of round 50f, all eight 137 against 131. With GPS alone the 12 link-epochs of day 147 (MAJU00MHL G14, (-1, -1), 05:54:00 to 05:59:30) were not judged.

**Two kept runs move with this branch and were not named in its offer.** The sentence "no run of record or of the equality set has either key" holds, but refactor-mnr's arms `_rap_net_joint` (`gf_arc_jump_joint_bar` 20) and `_rap_net_hybrid` (`gf_arc_jump_hybrid_m` 8; day 146, 60 epochs) have the forms on that the branch changes. In round 51 their products and traces move, the built-in receiver by 8.7 and 4.2 mm at most from the eighth epoch on (integ-r50, `gates/merge_r51/run_keya.log`: on this branch's own engine both equal the round's products to the byte). They were made to reach the code; whether the new decisions are the better ones was not read.

**State, 2026-12-27: not to be armed until the two runs of day 146 are read.** If the link is right there, the key is offered to the author as one to arm after `network.amb_float_drop_jump_by_signal`; if it is wrong there too, not before the cause is closed.

## 2026-12-27, 06:55: on the files with the slip mend armed the wrong integer is gone

Two runs of day 146 on engine `gnss_processor_m1227r51.exe` (b50ee597a135b7da) and the reference file as armed on 2026-12-27 (int 5479a8b): `runs_fr/_rap_FM_n146_t` without this key, `_tk` with it at 4. Forecast `gates/forgotten_1222/FORECAST_M51_FROZEN_20261227_061020.md`; reader `read_m51.py`, `mbar/m51.txt`, `mbar/m51_int.txt`, `mbar/m51_rows.json`. Read once.

| read | forecast | without the key | with it |
|---|---|---|---|
| WTZR00DEU E05, slant ionosphere at its return, 00:43:30 (4.3 m before the gap) | within 1.5 m of 4.2 m | 4.18 m | 4.18 m |
| MBAR00UGA E05, slant, with the key less without, from 00:44 | under 0.3 m | | -0.03 m at the largest |
| held integers unlike, free of frames, the tree's links counted | at most 100 link-epochs | | 0 of 503,747 |
| jump flags | within a tenth of 130 | 1,668 | 130 |
| held share, last four hours | +0.2 to +1.0 point | 71.91 % (high latitude 70.8) | 72.56 % (75.9) |
| holds the phase contradicts | at most 5 more | 14 | 15 |

Every line is met. With the key no link of E05 is held at 00:43:30, as in the run that went wrong: the satellite hangs on MBAR00UGA alone as before, and the return no longer pulls it, since `network.amb_float_drop_jump_by_signal` reopens the arc as wide as an unmeasured break may be.

**Every link of the sixteen networks of 2026-12-22 that stands at another integer than the record's** (the tree's links counted; `other_integers.py`): MBAR00UGA E05 on day 146 with two systems, 614 link-epochs, the record right; MAJU00MHL G14 on day 147 with GPS alone, 12, not known which is right (with the key held at (2, -23) from 05:06:30, in the record refused then and held at (3, -22) from 05:54:00, six minutes before the end). None in the other fourteen nor on the simulator. 6.76 million link-epochs are judged, 148,000 stand in no closed cycle. A link that is wrong in both runs, or held in one only, does not show.

**State, 2026-12-27: with the author, recommended on the condition that `network.amb_float_drop_jump_by_signal` is armed in the same file.** Nothing in the loader enforces the condition. The key was run together with that mend on day 146 only.

## 2026-12-27, 07:30: MAJU00MHL G14 judged by a later witness; where the condition can be checked

**MAJU00MHL G14, day 147, GPS alone** (`gates/forgotten_1222/mbar/maju_raw.py`, `maju_judge.py`, `maju_resid.py`; read once). The key's run holds (2, -23) from 05:06:30, the record (3, -22) from 05:54:00.

- **No slip lies between the two decisions.** From 04:48:00 to 05:59:30 the raw geometry-free phase has no step near the 54 mm of one cycle on both bands (the largest second difference of the whole file is 18 mm), the ionosphere-free step stays under 28 mm for 107, and no loss-of-lock bit is set. So one of the two integers is wrong.
- **The witness:** the 24-hour run of the day with two systems (`runs_r48p/_rap_K147_24`) decides the link at 06:27:00 and holds it to the end of the pass at 08:51:30, its residual at 1.2 mm at the most by half hour from 06:30 on, without a flag or a gap since 05:59:30. Compared through links held in both, at 06:28:00 and 06:30:00: equal to the key's integer, (-1, -1) from the record's.
- **It is a thin witness.** Four links of the station are in both runs. Two of them, G06 and G17, differ from the 24-hour run by (1, 1) and (-1, -1) in both six-hour runs. So with GPS alone this station holds two wrong links in the record as well.

**A check of the condition, proposed and not built:** one entry in `GnssConfig::refusedCombinations` (branch `refactor/small-rulings-2026-12-27`, 7e9472f): `network.cycle_slip.gf_arc_jump_hybrid_m` above 0 on the float vehicle without `network.amb_float_drop_jump_by_signal`. The application asks that list before it reads any data. The kept arm `_rap_net_hybrid` would then be refused until it carries both keys.

## 2026-12-27: armed

`network.cycle_slip.gf_arc_jump_hybrid_m` is 4 in golden_field_refound and golden_sim_refound and through them in the two-system day files golden_field_n143..n147_refound and in the GPS-only files golden_field_gps_refound, golden_sim_gps_refound and golden_field_gps_n143..n147_refound (14 files), by the managing session, on the author's rule of 2026-12-27 that a key which addresses a problem and does not overall harm the network at a few millimetres is adopted.

- **Verified by:** sixteen field networks and the simulator on both sets (alarms 720 to 2,090 a day down to 96 to 184 with two systems, 363 to 1,148 down to 56 to 133 with GPS alone; held share of the last four hours higher in all eighteen, at high latitudes by 2.4 to 10.2 points; 0 wrong on the simulator), 24 of 24 planted slips of one cycle on both bands named (4 without it), 240 receivers (middle of the changes -0.03 and +0.05 mm, one worse by over 5 mm: KOKB on day 146 with GPS alone, 26 mm, one decision at a threshold), and 2026 day 146 on the files with network.amb_float_drop_jump_by_signal armed (0 of 503,747 held link-epochs differ); gates/forgotten_1222/ARM_READY_keyA.md; second reader slipmove-r50b.
- **Known cost:** it stands only in a file with network.amb_float_drop_jump_by_signal: without that key a link of day 146 (MBAR00UGA E05) stood at a wrong integer for five hours; the loader does not check it.
- **Known cost:** slips of the same size on most satellites of a station at one epoch are left to the other slip tests.
- **To do:** the record's rerun G, the first run of both keys on every day; the refusal in GnssConfig::refusedCombinations.

## 2026-12-27, 12:07: rerun G is read, and a cost that this card did not name

Rerun G is the record's 18 networks on the files with the five keys adopted that day, read by verdict-up (`gates/week_1221/reports/verdict-up_15.md`) against rerun F.

- **The forecast's lines are met:** alarms with two systems 145, 106, 96, 130, 132, 155, 99 and 184 on days 143 to 147 and 153 to 155 (144, 109, 96, 130, 132, 155, 100 and 184 written); held links more in all 18 rows; 0 wrong on the simulator; no integer unlike rerun F's but MAJU00MHL G14 on day 147 with GPS alone, 12 link-epochs, as named. MBAR00UGA E05 on day 146 stands as in rerun F.
- **Not named here before: the key takes LCK400IND out for 61 minutes on day 155,** two systems, 02:10:00 to 03:11:00, by the station test's rule on refused links (a share of 0.41 over the bar of 0.30). The key's own run of 2026-12-22, `runs_fr/_rap_FA_n155_6`, shows it at the same epoch with 0.4103. It was not compared for stations taken out, and so it was missing from the page on which the key was offered.
- **How it comes about, as verdict-up read it:** the station loses lock on four satellites at 01:31 to 01:36, and five links cannot be fixed afterwards in either run. Without the key a jump alarm on E11 at 01:51:30 restarts that link, it is fixed again at 02:06, and the share stays under the bar in the next window. With the key the alarm is not raised.
- **Its price:** no integer changes, the network of the day holds 8,668 link-epochs more all the same, and the three nearest receivers change by 1 mm at the most in the median of that hour. The station came back 5.6 mm from its held coordinate.

The adoption stands with this cost named (int 47879cf).

## 2026-12-27: what the old trigger's false alarms did to a station's wet delay (SYOG00ATA, day 146)

Read on reruns F and G while tracing a wrong integer in the run with BeiDou (card [GCB part 3](../network-vehicle/GCB-GPS-BEIDOU-REFERENCE-part3.md); page `gates/full_network_1227/beidou/drift/WHY_THE_FLOAT_DRIFTS.md`).

| SYOG00ATA, two systems | old trigger (rerun F) | this key at 4 (rerun G) |
|---|---|---|
| arcs cut in the first 45 minutes | 224, the most of 429 station-days | 4 |
| wet delay at 10, 20, 30 minutes, mm (stated sd) | 250 (57), 172 (41), 112 (25) | -25 (46), -10 (21), -15 (6) |
| its settled value | -17 | -14 |
| first held link | 00:47 | 00:23 |

GPS alone: 574, 318, 228 mm against 24, 11, -4. The ionosphere flickered (steps of 5 to 50 cm in 30 s on many satellites); no slip was there. With its arcs cut the station's wet delay followed its GPS code, which is off by 0.3 m per unit of mapping. The floats drifted by up to a cycle in 25 minutes, and with BeiDou's integers in the network five GPS and Galileo links were fixed one cycle off. Rerun G changes five keys at once; that this one does it is read from the cuts, not from a run of its own.

## 2026-12-28: an own scale of nothing frees a healthy arc; mend built behind its own key

Found by the session newuser-fixes (`gates/full_network_1227/fast/clk/JUMP_SCALE.md`): in rerun G eight arcs of the nine networks with two systems are freed with T between 10,719 and 5,006,827 at steps of 0.3 to 20 mm, on pairs such as (3, 4) and (7, 9). The one on the simulator, S09000SIM G29 at second 276420, is proven false: the data set holds no slip.

**Cause.** The ionosphere-free value is the link's own step, what is left after the satellite's and the station's common steps are taken out by medians (`SatelliteStep.cpp`). The link in the middle keeps nothing. Rebuilt from `network_if_slip.csv` (`gates/stop_form_d_1227/own_zero.py`), micrometres:

| arc | its last four values | the next | own scale | in own scales |
|---|---|---|---|---|
| simulator, S09000SIM G29 | -4, 0, 0, 0 | -4,935 | 2 | 2,449 |
| day 143, GCGO00USA E15 | -13, 0, 0, 0 | 3,888 | 7 | 588 |
| day 144, JPLM00USA E36 | -6, 0, 0, 0 | 4,760 | 3 | 1,591 |
| day 145, COCO00AUS E05 | 0, -68, 0, -7 | 10,043 | 34 | 294 |
| day 145, CHUR00CAN G31 | 0, 117, -121, 0 | -13,847 | 83 | 166 |
| day 153, PTBB00DEU E10 | 0, 21, 0, 0 | 5,949 | 11 | 567 |
| day 155, CHUR00CAN G03 | 0, 0, 0, 91 | -5,966 | 45 | 132 |

SYOG00ATA E09 on day 153 is the same. About 2 per cent of all values are nothing; four in a row come about once in 300,000. With an own scale of micrometres the ionosphere-free term outweighs every other, and a pair that hardly moves it, (7, 9) by 6 mm, explains the step.

**Cost.** Six of the eight held an integer and lost it; all eight links hold again after 15 to 20 minutes. No wrong integer. At 1 s the case is more frequent (newuser-fixes: one arc in ten minutes).

**Mend** (`network.cycle_slip.gf_arc_jump_own_scale_check`, default off, byte-identical): an own ionosphere-free scale that the station's other lines of sight call impossible is not believed, and theirs stands in. Impossible: m times its variance over theirs is under the chi-square quantile of m degrees at the test's own level 0.001, for m = 4 a share under 0.151. Only this term is the remainder of a fit; the geometry-free and the wide-lane term keep their own scales. On the desk (`own_rule.py`, simulator, GPS pair) it acts at 0.58 per cent of the readings; readings beyond 100 scales fall from 1 to 0, beyond 20 from 37 to 9. No value changes, so nothing else moves at ordinary epochs.

**Second reading** (slipmove-r50b, `gates/stop_form_d_1227/SECOND_READING_slipmove_GFI2_own_scale.md`): agree. The term's stated chance was wrong in general and not in the eight arcs alone: readings beyond its own bar at 0.001 were 2.31, 2.44 and 1.85 per thousand (days 143 and 155, simulator) and are 1.22, 1.32 and 1.05 with the check. Two limits: the others' scale is an estimate, so about two sound own scales in a thousand are refused in place of one; and where it is nothing itself, the own scale stands unchecked (25, 11 and 0 of about 600,000 readings with both constellations, about 1 in 1,000 with one). At the readings where the check acts the term speaks more softly, against a slip as well as for one: flags gained are read as well as flags lost.

**To be read:** the record's networks at six hours, two systems and GPS alone (the eight flags gone, every other flag lost or gained), slips planted on the simulator, a run at 1 s.

## 2026-12-28, later: the first form of the mend is refuted, the second stands to be proven

**The cluster's 18 networks with the key on** (4ef0aa5; `gates/hpc_1227/results/gf_flags.txt`): off equal to the byte 18 of 18, no integer unlike, but 180 of 1,056 flags gone with two systems and 65 of 661 with GPS alone, where the forecast had said about twelve. Every one rebuilt from the traces of rerun G (`gates/stop_form_d_1227/WHAT_THE_180_ARE.md`, list `out/gone4_all.csv`).

| flags gone | two systems | GPS alone | own scale | the link's own noise over the half hour around | the station's others |
|---|---|---|---|---|---|
| the fault | 169 | 30 | 0.3 mm | 4 mm | 5 mm |
| an honest own scale, the others wild | 11 | 35 | 5 mm | 7 mm | 76 mm |

- **The fault is about nineteen false flags a network in six hours, not one.** A flagged value does not enter the memory, so a scale of nothing flags the link again, epoch after epoch (half of the 199). None of these links is a quiet one. The slip that the flag names is excluded by the wide lane at three standard errors in 195 of 196 (ten epochs a side), in the last by the geometry-free phase. The post-fit phase with the key on keeps no step in 187 of 194; in the other seven it keeps 3 to 8 mm, and the wide lane is 4 to 18 standard errors from the named pair. Cost: 61 held integers in nine networks, back after 15 minutes in the middle. No wrong integer.
- **The honest ones refute the first form.** URUM00CHN's receiver loses track of GPS on day 155 at 03:12 to 03:15. The steps of 10 to 15 cm on G06 and G25 at 03:14:30 were flagged only without the key: beside links thrown about by 6 cm and more a sound scale of 5 mm looked impossible.
- **Second fault, from a unit case that failed under GCC:** the bound took the others' scale for known.

**The form now** (7b9129c): an own ionosphere-free scale is refused only where it is impossible beside the station's others and beside the network's typical station of the epoch. Impossible: the ratio of the variances under the lower quantile, at the test's own level 0.001, of the F law with m and nu degrees of freedom, nu from the epoch's own fit. The least share of theirs follows from the level and is not tuned:

| m | 2 | 3 | **4** | 6 | 8 | 20 |
|---|---|---|---|---|---|---|
| nu = 3 | 0.032 | 0.084 | **0.133** | 0.205 | 0.251 | 0.351 |
| scale known | 0.032 | 0.090 | **0.151** | 0.252 | 0.327 | 0.543 |

**Why this form and not the satellite's step from the other stations only** (asked by the managing session: it would take the cause away and leave every scale alone). Both replayed over six networks, two hours around the known cases, 1.7 million tests, the whole decision (`two3.py`, `t2_read.py`; the replay finds nine in ten of the run's own flags):

| | as armed | this form | satellite's step from the others |
|---|---|---|---|
| flags | 313 | 271 | 287 |
| flags of the fault cleared, of 63 in the windows | | 39 | 33 |
| flags with T over 10,000 and a step under 2 cm | 13 | 1 | 1 |
| readings beyond the term's own bar of 1 in 1,000 | 2.27 | 1.61 | 1.36 |
| planted (1, 1) found, of 9,000: GPS, Galileo | 8,778, 8,859 | 8,778, 8,859 | 8,761, 8,844 |
| the eight other kinds planted | | no difference | 6 fewer of 72,000 |
| readings changed | | none (0.2 % of the scales) | 73 %, by 0.19 mm in the middle, 1.7 mm at 95 % |

A link that really lay in the middle keeps a tenth or two of a millimetre also with itself left out, so the small scales stay: of 51 first flags of the fault in four networks 26 still pass the bar. The other form is the better one for the term's stated chance; it would move nearly every reading of every network, and the record with it, for less of the fault. It stays open for a day when the readings are changed anyway.

**To be read, forecast frozen 05:21:19:** the unit cases under GCC, the 18 networks, 120 planted slips at 1 s.

## 2026-12-28, 06:30: the second form is proven

Engine 4c93eb09c6a1f913 (7b9129c on round 54's 9c2e988, Linux), key on against off on one engine; readings in `gates/hpc_1227/results/` (`gf3_*`, `plant_*`), forecast `gates/stop_form_d_1227/FORECAST_own_scale.md` with its addenda.

| line | forecast | found |
|---|---|---|
| key off: products of 18 networks | equal to the byte | equal, 18 of 18 |
| flags gone, two systems and GPS alone | 110 to 165, 15 to 45 | 159 of 1,056 (5 new), 29 of 661 (3 new) |
| URUM00CHN, day 155 | its flags there again | all of them, the same T, pair and action |
| seven of the eight first cases | gone | gone |
| integers unlike; wrong on the simulator | 0; 0 | 0; 0 |
| held link-epochs, 24 families of the observed networks | up in 20 or more | up in 22, the same in one, one link-epoch fewer in one |
| stations out | | the same |
| at 1 s: the two false cuts of S14000SIM E10; other cuts | gone; none | gone; none |

**Slips planted where the key acts** (240 on the simulator, 240 on day 153, half at readings whose own scale the desk said is refused, half on ordinary links of the same stations): the key changes the statistic at 31 and at 112 of the 120 places of the two lists; all 240 slips there are found at their own epoch, none only without the key; on ordinary links 239 of 240 on both sides (the one missed, SYOG00ATA G17, is a (1, 1) slip). An earlier set of 120 slips at 1 s had no slip where the key acts and could not have refuted anything.

**What it leaves:** three flags with T over 10,000 and a step under 2 cm (CUSV00THA G25 on day 155; PALM and SYOG00ATA with GPS alone), and about ten of the 169 that carry the fault. Own scales refused: 0.14 to 0.26 per cent of the terms.

**Second reading of the second form** (slipmove-r50b, same page, second part): agree. The counts under that name above are the first form's. Readings beyond the term's own bar of 1 in 1,000, days 143, 155 and the simulator: 2.31, 2.44, 1.85 without the check; 1.22, 1.32, 1.05 with the first form; **1.63, 1.73, 1.41 with the form offered, which halves the excess and does not remove it.** The rest is the price of the second witness. Open, not built: ask the network only where the station's scale is itself impossible beside it (the law's upper quantile, 7.3 times); on the desk 1.36, 1.45, 1.18, with nothing refused at URUM00CHN at 03:14:30.
