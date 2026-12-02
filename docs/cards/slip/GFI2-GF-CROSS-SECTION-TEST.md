# GFI2: the geometry-free jump test from the epoch's cross-section (continuation of card GFI)

**STATUS**

- **id:** GFI2
- **topic:** slip
- **status:** open
- **summary:** Continuation of card [GFI](GFI-GF-IONO-RESIDUAL.md) at the 60 KB bar. Stage 3, by replay (no engine code, no ticket, no new run): the joint test of card GFI with every location, scale and tail parameter taken from the epoch's cross-section (the author's ruling of 2026-12-01: new stations and real time, nothing learned from past days; a statistical, robust method). Form F2 (the station's other links, Student t fitted on the network's pool at the epoch) holds alpha 1e-3 on every quiet day and in the day-146 burst but flags 7 of the 9 ladder slips and detects (1,1) at 0.12 in the burst: not built. The variance the cross-section lacks is each link's own current variance; the hybrid H_m (the link's own last m squares, F2 before) restores detection and robustness, with high-latitude false trips 2 to 5 times alpha. Not built; the next form waits for the managing session.
- **dates in the text:** 2026-12-01 (night)
- **knobs / posture:** none changed. The existing key `network.cycle_slip.gf_arc_jump_joint_bar` (card GFI) is untouched.
- **code:** none. Branch `qc/gf-iono-2026-12-01`, worktree `D:/GnssProcessorSupport/worktrees/gf_iono`.
- **run dirs:** no new run. Read: `D:/GnssProcessorSupport/runs_gps/_rap_usd_n14{3..7}_6`, `_rap_usd_s_6`, `_rap_usd_lad_s_6`; `D:/GnssProcessorSupport/runs_nom/_rap_net305_n145_6`. Scripts and outputs: `D:/GnssProcessorSupport/gates/gf_iono/` (`s16_*`, `s17_*`).
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from the author's words of 18:10: "The jump trigger needs to be suitable for new stations and for real-time, so we don't get to learn from previous historical days, or decades. For the network, why not peek at the other station's ionosphere to decide if the current slant iono link is disturbed? For the user why not look at the behavior of other satellites?"

**Outcome.** The epoch's cross-section alone cannot carry the test. Seven to nine links of one station at one epoch are a mixture of links with different current variances, so the fitted Student t has about 2 degrees of freedom (on the clean simulator too). The test then holds alpha but needs a step of 44 to 62 scales: it flags 7 of the 9 ladder slips and (1,1) at 0.12 in the burst. Scaling each link by its own last ten values gives t(10) tails and restores detection (0.96 to 0.99) and robustness to two slips and station-wide breaks. At the five high-latitude stations it runs 2 to 5 times alpha. Nothing built.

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
