# GL5C: GPS L5 integers through the cascade "G:L1C/L2W>L5Q" and ">L5X" (2026-12-02)

**STATUS**

- **id:** GL5C
- **topic:** network-vehicle
- **status:** open
- **summary:** The cascade takes GPS L5 from a float third band (card GL5) to held L5 integers, from the held L1C/L2W integers through L2W, for both tracking groups (L5Q and L5X). First, the two defects card GL5 found: the wire's counter for a held third signal, and the release cause when the pair link enters the tree. Then the cascade's tests as statistic, null and level, each scoped to the cascade's links by its own key (default off, identical when off): the odds over the formal sigma at the pair's level with no fraction bound, the settle test as the wait, and the held-link monitor in its t form as the release. Also the Block IIF L5 process-noise class in the arm. Order: simulator 2 h and 6 h, the relabelled simulator null, field day 146 with and without the IIF class, the 5Q/5X statistic.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none armed. The cascade's keys are default off; the pair (L1C/L2W) keeps the reference's posture, so the settle test and the t monitor do not act on its links through this work.
- **code:** branch `net/gps-l5-2026-12-02` (worktree `D:/GnssProcessorSupport/worktrees/gl5`), on the window fix `9282173` and the phase-bias q classes `b5b32a1`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gl5c*` (cascade arms); tools `D:/GnssProcessorSupport/gates/gl5/`.
- **source:** the managing session's word of 2026-12-02 12:08 for steps 1 to 5 of the plan in card [GL5](GL5_gps_l5_third_band_2026-12-02.md) (section "the cascade from log-only to deciding: the plan"), with three conditions: a card of its own, the pair unchanged, the window-fixed float arm on the same engine as every arm's control. The author's rulings: no fixed limits such as a 0.10 cycle fraction; the network uses only its own biases (2026-12-02). History: card NRF part 8 section 71, part 9 sections 76 to 79, parts 16 to 18; card XBD section 9.

**Outcome.** The cascade holds GPS L5 integers for both groups with no wrong one on the simulator (210,801 held L5 link-epochs at 6 h). On field day 146 the third band delayed the narrow lane between the two held satellite groups by about 25 minutes. The cause is the band-5 datum: L5Q and L5X as two one-band families, each with its own root. As one family (`network.phase_families` "G:L5X>L5Q", default off, not armed) the delay is gone: the pair's hour 2 is level with two bands (81.0 against 79.8 %), and hours 3 to 6 stay 3 to 6 points below. The Block IIF L5 drift is real (up to 47 mm in 90 minutes) but is not the cause. In hours 3 to 6 the remaining cost is on the Block IIF satellites (pair 12 points under the two bands there): the drift reaches the pair through the held L5 integers. A Block IIF band-5 process noise (diagnostic, from other days) brings hours 3 to 5 to the two bands but not hour 6, and leaves the two bands' integers at GUAM00GUM. The in-run estimate of each satellite's band-5 drift (`network.sat_phase_bias_drift`, default off, not armed; [part 2](GL5C_gps_l5_cascade_2026-12-02_part2.md)) selects only Block IIF satellites on two field days, leaves the simulator byte-identical and matches the class on day 146, hour 6 included.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Bars (registered before any cascade run)

**Control.** Every arm's control is the window-fixed float arm on the same engine: the float L5 band with the stand-in key, the cascade keys absent. Key-off identity first: the cascade keys off on the new engine against the window-fixed float arm of engine `gl5c` (products identical).

**Simulator** (2 h, then 6 h; cascade deciding for L5Q with `cascade_tree`):
- third-signal held link-epochs right against truth, with no wrong decision. A wrong L5 decision stops the order there.
- the pair's held share by hour not below the window-fixed float arm's, and its truth audit at zero.
- every epoch emitted.
- read, no bar: the share of L5 link-epochs held by hour, and the counts of what refused the rest, per test.

**Relabelled simulator null:** the 2 h simulator with 30 of its 60 stations relabelled 5X (both cascades deciding). It gives the null distribution of the per-satellite L5Q-minus-L5X fraction (`stat5qx.py`); the level is its two-sided 1 % quantile.

**Field day 146, 2 h** (both cascades), once with `network.sat_phase_bias_q_classes` {"G", "BLOCK IIF", "5", 6.0e-7} and once without. Readings by block (IIF, IIIA, the satellites without L5):
- the L5 post-fit residuals;
- the satellite clock against the control;
- the held L1/L2 share;
- the L5 holds released by the t monitor.

**The 5Q/5X statistic** on the field arm against the null.

**The user side:** the first deciding simulator products go to the gps-user worker (card GL5U) for its extra-wide-lane replay.

## 2026-12-02: steps 1 to 5 (code, simulator, null, field day 146, the 5Q/5X statistic)

**Code** (branch `net/gps-l5-2026-12-02`):
- `80a5287`: the two fixes and the cascade's own tests.
- `c92b9a4`: the IIF class reads the block label the attitude law reads (`b5b32a1` compared against the whole
  antenna type, "G08_BLOCKIIF_G048", and covered no satellite).
- Engines: `gnss_processor_gl5d.exe` (e6b9c1f8cea8e1bd, `80a5287`) and `gnss_processor_gl5e.exe` (8d74d87b7ecfc7dd,
  with `c92b9a4`).
- Suites: RingFixCascadeTests, RingFixWindowFamily, PhaseBiasQClass and the ring-fix, emitter and stream suites,
  188 cases pass.

**The fixes:**
- *The wire:* a deciding cascade's third signal is a held family of one in the emitter's unsettled steps. It steps
  while unflagged and once at its settling, and no longer at every emission as a signal of no held family.
- *The release:* a held cascade link whose third-signal arc enters its band's tree moves to the tree in the hold
  stage (counter `to_tree`, the edge certified, the carried entry kept). Before, the pair cause released it first.

**The tests,** each on the cascade's links only, default off:
- `network.ring_fix.cascade_gate` "odds";
- `network.ring_fix.cascade_settle_test`;
- `network.ring_fix.cascade_postfit_monitor`. The monitor's core is one function, `ringFixPostfitTiers`, which the
  pair's monitor now calls with unchanged arithmetic.

Key-off identity: the 6 h simulator float arm on engine `gl5d` is identical to engine `gl5c` (`_rap_gl5wd_s_6`
against `_rap_gl5w_s_6`, 6,045,766 bytes).

**Step 2, simulator** (cascade "G:L1C/L2W>L5Q", `cascade_tree`, the three tests; the class in the arm but covering
no satellite there; control `_rap_gl5wd_*`, the window-fixed float arm on the same engine):

| Run | Pair held share by hour (%) | Pair truth | L5Q held link-epochs right / WRONG; decisions wrong | L5Q held share by hour (%) |
|---|---|---|---|---|
| Control 2 h `_rap_gl5wd_s_2` | 18.49, 85.52 | 47,198 / 0 | | |
| Cascade 2 h `_rap_gl5k1_s_2` | 18.52, 85.53 | 47,218 / 0 | 38,678 / 0; 0 of 817 | 73.04, 86.13 |
| Control 6 h `_rap_gl5wd_s_6` | 18.49, 85.85, 91.56, 92.45, 91.90, 90.42 | 221,778 / 0 | | |
| Cascade 6 h `_rap_gl5k1_s_6` | 18.52, 85.86, 91.56, 92.54, 91.90, 90.44 | 221,855 / 0 | 181,779 / 0; 0 of 3,819 | 73.04, 86.23, 85.80, 84.42, 86.13, 77.68 |

- Every epoch emitted (720 of 720 at 6 h). The bars hold.
- What refused the rest over 6 h: persistence 36,157 link-epochs, the settle test 100 decisions (of 3,755 tested);
  odds, fraction and no-float 0.
- Releases: by a cut of the L5 band 3,275, with the pair 203, to the tree 147. The t monitor released none.
- The cuts are the churn: `cascade_rehost_keep` (off here) is the record's remedy (NRF section 82).
- The built-in user (triple, the producer's keys): hours 2 to 6 at 0.309, 0.146, 0.258, 0.232, 0.209 m against the
  float control's 0.748 to 0.859 m. It still trails the dual reference (0.03 m); that is the user side (card GL5U,
  given `_rap_gl5k1_s_2`).

**With the IIF class active** (engine `gl5e`, the class covering the 11 IIF satellites):
- Simulator 2 h `_rap_gl5k1c_s_2`: L5Q 37,821 / 0. The pair's held share 17.81, 83.92 % against the control's 18.49,
  85.52 %. The pair bar fails with the class (constant truth: the class only loosens a bias that does not move).
- Field below.

**Step 3, the relabelled null** (`_rap_gl5kq_s_2`: the 2 h simulator cascade arm with both cascades, 30 of 60 stations
relabelled 5X, one true bias in both groups):
- L5Q 17,365 held link-epochs right, 0 wrong. L5X has no truth (relabelled).
- The per-satellite L5Q-minus-L5X fraction after the common constant (`stat5qx.py`, hours 1 to 2, 31 satellites):
  |offset| median 0.001 cycle, largest 0.017; |z| median 0.03, largest 0.23.

**Step 4, field day 146, 2 h** (both cascades and the tests; control `_rap_gl5wd_n146_2` at 13.97 / 78.94 %):

| Run | Pair held share hour 1 / 2 (%) | L5Q / L5X held link-epochs | L5Q / L5X held share hour 1 / 2 (%) | Common pair integers differing from the control |
|---|---|---|---|---|
| Cascade, no class `_rap_gl5kn_n146_2` | 14.13 / 71.54 | 6,912 / 6,125 | 75.0 / 82.9; 65.7 / 84.0 | 163 |
| Cascade, IIF class `_rap_gl5kf2_n146_2` (engine `gl5e`) | 13.44 / 63.22 | 5,866 / 5,302 | 75.6 / 83.8; 63.6 / 85.6 | 126 |

`_rap_gl5kf_n146_2` on engine `gl5d` covered no satellite and equals `_rap_gl5kn_n146_2` byte for byte.

By block (`block_grade.py`, `block_kn_n146_2.txt`, `block_kf2_n146_2.txt`):

| Reading | Control | Cascade, no class | Cascade, IIF class |
|---|---|---|---|
| L5 phase residual RMS, IIF / IIIA (mm, from hour 1) | float: 1.7 / 1.5 | 1.9 / 1.6 | 1.4 / 1.5 |
| 10-minute residual drift over 2 h, G08 / G10 (mm) | | -2.9 / +2.3 | -1.2 / +0.1 |
| Satellite clock against the control, RMS IIF / IIIA / without L5 (mm) | | 12.1 / 15.4 / 15.2 | 22.6 / 17.8 / 39.7 |
| Held L1/L2 share IIF / IIIA / without L5 (%) | 49.51 / 44.95 / 38.96 | 45.27 / 40.19 / 37.46 | 38.81 / 36.84 / 34.63 |
| L5 holds released by the t monitor | | 0 | 0 |

**Readings:**
- *The pair loses on the field once L5 is held,* and only there (the simulator pair is unchanged). In hour 2 the
  pair's fraction refusals double (5,447 against 2,744 link-epochs). A held L5 integer constrains its link's slant
  ionosphere, so any systematic error in the held L5 phase moves the L1/L2 floats. The loss is on IIF and IIIA alike,
  smaller on the satellites without L5.
- *Integer consistency.* 38 of the field's 311 cascade decisions sit more than 3 formal sigma from their integer (up
  to 8). Their fractions are small (at most 0.072 cycle), so a fixed fraction bound would also pass them. The odds
  form has no test of a float's consistency with any integer: with sigma 0.02 cycle it passes even a 0.49 cycle
  fraction (suite RingFixCascadeTests documents it). The statistical form is the integer-consistency test (the
  fraction over its formal sigma against N(0,1) at a stated level). It is not built: open, for the managing session.
- *The IIF class.* As predicted, it takes the IIF L5 drift out of the residuals (G10's +2.3 mm drift becomes +0.1
  mm, G08's -2.9 mm becomes -1.2 mm). At the envelope q (6.0e-7 m2/s) it costs holds everywhere: the pair's hour 2
  falls to 63.22 % on the field, and below the control on the simulator. The envelope is the largest measured
  variance, the shadow hour of G08, applied to every IIF satellite at all times. The measured process is a rate out
  of the shadow and a bounded excursion in it (card L5T addendum 2), so a random walk at the envelope frees the bias
  far beyond what the data need, and the L1/L2 floats pay through the shared ionosphere. Not adopted. The rate form
  (bias plus rate) or a q by shadow state is the refinement.

**Step 5, the 5Q/5X statistic** (`_rap_gl5kn_n146_2`, hours 1 to 2, `stat_field_kn.txt`):
- The common L5Q-to-L5X constant is +0.141 cycle (the receiver groups' alignment; it belongs to the receivers'
  band-5 phase bias).
- After it, the per-satellite |offset| median is 0.025 cycle. 15 of 21 satellites lie beyond the null's largest
  (0.017): most by 0.02 to 0.04 cycle, two by about 0.2 cycle (G18, IIIA, -0.228, z -2.73; G26, IIF, -0.207, z
  -2.10).
- By the registered rule an offset that differs by satellite means two biases: the wire keeps L5Q and L5X apart.
- Caveat: the simulator null lacks the field's receiver-group error sources (multipath, tracking-loop differences).
  A field null is the next measurement: half of one group relabelled to an unused tracking code (5I), with its own
  cascade, so two field groups share one true bias.

**Stop rule:** no wrong L5 decision on the simulator. Steps 1 to 5 ran.

## 2026-12-02 (evening): the L5 wire restarts (the end-to-end blocker), order 1's readings, the consistency test

**The managing session's word of 14:41 and 14:50.** The field cost is a delay of about 20 minutes. Its re-computed
frame-free count is 79 link-epochs on one cycle around G08 between minutes 80 and 93; my 163 was a spanning-tree
closure count, another measure. Three orders: name the systematic error; the integer-consistency test; one 6 h field
pair. And ahead of them the end-to-end blocker: on the simulator cascade products the user restarts L5 on every
satellite about every half hour (98 restarts of the third signal on 18 satellites in 6 h in gps-user's replay
`_rap_ck6_t`), and cannot keep an L5 integer.

Branch `net/gps-l5-2026-12-02`:
- Merged integration's tip `9460044` (`d29a81b`; only the generated ledger view conflicted, regenerated).
- `f4e8ff9`: the consistency test.
- Engine `gnss_processor_gl5f.exe` (24b8adee81b05811).

### The wire restarts: cause and remedy

**Cause (question 1)** (`l5_restarts.py`: per epoch, L5 counter steps and settled-flag changes from `products.txt`,
beside the ring fix's events of that epoch). Each network-wide L5 wave of `_rap_gl5k1_s_6` coincides with:
- a re-host of the L5Q band's tree with a cut;
- `declared_keys` on L5Q equal to the counter steps (15 of 15 at minute 320, 14 of 14 at 251.5, 10 of 10 at 356);
- tens of cascade links released with cause cut (53 at 73.5, 142 at 129, 157 at 195, 195 at 251.5, 148 at 320,
  171 at 356; 3,275 over 6 h).

The re-hosts are uncertified (`RehostUncertified`, cause `rehost_cold`): the new L5 tree edge is pinned at a rounded
float, not at a held integer, so the family's level moves and the chain declares it. The user's restart minutes (84,
204, 226 to 228, 252, 286, 320 to 322, 356) sit on these waves or a few epochs after them, as the released links'
flags come down and back up.

**Why the third band's re-host did not carry like the pair's (question 2).** The pair re-hosts onto held links with
`network.ring_fix.rehost_keep_carry` (armed in the reference): the new edge takes the held integer, its carry moves by
integers, nothing is declared, and the user keeps its holds. The third band's twin, `network.ring_fix.cascade_rehost_keep`
(built at NRF section 82, off), was absent from the cascade arms. Without it every re-host of the third band is a cut
release.

**Remedy arm (question 3):** `cascade_rehost_keep` on, the IIF class off. Control: the same without the key, on the
same engine.

| Run | L5Q held link-epochs right / WRONG | L5Q held share by hour (%) | Cascade releases (cut / pair) | Pair held share by hour (%) | Built-in user 3D median hours 2 to 6 (m) |
|---|---|---|---|---|---|
| Control 6 h `_rap_gl5k0_s_6` | 181,779 / 0 | 73, 86, 86, 84, 86, 78 | 3,275 / 203 | 18.52, 85.86, 91.56, 92.54, 91.90, 90.44 | 0.309, 0.146, 0.258, 0.232, 0.209 |
| Re-host keep 6 h `_rap_gl5kr_s_6` | 210,801 / 0 | 74, 95, 97, 96, 97, 97 | 194 / 357 | 18.58, 85.85, 91.57, 92.58, 91.92, 90.44 | 0.368, 0.129, 0.043, 0.050, 0.034 |
| Control 2 h `_rap_gl5k0_s_2` | 38,678 / 0 | 73.0, 86.1 | 426 / 30 | 18.52, 85.53 | |
| Re-host keep 2 h `_rap_gl5kr_s_2` | 42,499 / 0 | 74.3, 94.8 | 9 / 50 | 18.58, 85.53 | |

The common held pair integers are equal (0 of 221,818 differ, exact frame test). Every held L5 integer is right.

**Waves of 5 or more L5 counter steps after the first hour, re-host keep 6 h:**
- Minutes 60 to 63.5: the last unsettled signals stepping at each emission until settled, by design. No chain event.
- Minutes 222 to 227.5: one wave of 5 to 6 satellites. G06 re-attached from S12000SIM to S15000SIM on all three bands
  (cause `rehost_carry`, an integer-known step). The new host's L5Q link was not a held cascade link, so the keep could
  not apply and 122 links across the cut were released. S12000SIM tracked G06 until minute 251, so this is the
  chain's election, not a physical event.
- The control's waves at 73.5, 104, 108.5, 125, 129 to 133.5, 194.5, 222 and later are gone.

So the bar (after the first hour no network-wide L5 restart without a physical event; every held L5 integer right;
the pair unchanged) holds except for that one wave. The remaining lever: carry held cascade links through a cut whose
integer step is known, as the pair's holds pass through cuts (`networkRingFixHoldThroughCuts`). Not built. The
products went to gps-user for its three-carrier rerun, the end-to-end reading.

### Order 1: the systematic error behind the field delay (from runs on disk)

**(a) Band-5 antenna calibrations** (`atx_g05.py`, `atx_g05_n146.csv`; `igs20.atx`):
- 7 of the 55 network antennas have no G05 receiver entry: JPLM00USA, STJO00CAN, KOKV00USA, CHUR00CAN, SYOG00ATA,
  PARK00AUS, SVTL00RUS. So do 3 of the 17 held-out receivers: BADG, KOKB, QUIN.
- The code then substitutes the nearest band (G02) under `model_corrections.enable_atx_frequency_fallback` (loader
  default true; the field files do not set it). The L5 phase centre is then the L2 one: the error is the antenna's
  L5-minus-L2 offset, not a missing offset.
- These stations are not over-represented: 5 of the 38 inconsistent cascade decisions (all decisions on them: 37 of
  311), and 455 of the pair's 3,446 late link-epochs in minutes 65 to 95 (7 of 55 stations).
- The inconsistent decisions lean to Block IIF (24 of 38: G06, G25, G24, G09, G32).

**(b) The float control's L5 residual against elevation** (`l5_resid_elev_n146.csv`): median low-minus-high (below
20 against above 40 degrees) 0.10 mm over stations, the largest VOIM00MDG -2.8 mm; the stations without G05 do not
differ (0.12 against 0.09 mm). No phase-centre signature.

**(c) The G08 cycle** (minutes 76 to 98, both runs):
- Every witness link's raw integers are equal in both runs except PARK00AUS G08. The control holds (398, 367) from
  minute 62. The cascade arm refuses it until minute 89, then decides (397, 366): one narrow-lane cycle on both
  bands, at fraction 0.106 and sigma 0.069.
- The other witnesses differ only because their cycles pass through that link.
- From minute 89.5 the post-fit ionosphere-free residual of that link is 4.8 mm median in the arm against 8.4 mm in
  the control. The phase favours the arm's integer; the control's hold is the likelier one off.

**(d) The day's delay, read with integration** (card HLA3, entries of the evening): the split held graph.
- Until minute 40 (control) or 45 (arm) the held L1C/L2W links form two satellite groups: A of 17 (G03 G05 G06 G07
  G09 G11 G12 G13 G14 G15 G17 G19 G20 G21 G22 G24 G30) and B of 12 (G01 G02 G04 G08 G10 G18 G23 G25 G27 G28 G31 G32),
  as on two bands (integration: `_rap_sfc_n146_6` is split until minute 60).
- Stations holding links of both groups after the join, arm / control, minutes 45 to 85: 1/2, 1/6, 1/15, 3/25,
  6/34, 13/33, 23/32, 30/34, 32/36.
- The cross-group floats not held (`cross_frame.py`, median |n_if - round|, minutes 50 to 85):
  - window-fixed float `_rap_gl5w_n146_2`: 0.40, 0.38, 0.34, 0.30, 0.23, 0.19, 0.16, 0.13;
  - cascade `_rap_gl5kn_n146_2`: 0.43, 0.42, 0.42, 0.40, 0.37, 0.31, 0.28, 0.23;
  - two-band `_rap_sfc_n146_6` (integration's figures): 0.20 at 45, 0.07 at 50;
  - integration's slip-rule arm `_rap_tc5B_n146_2`: 0.43 to 0.44 and never recovers.
- So the two groups' relative narrow-lane frame stays off an integer while they are apart. The float third band
  alone delays its resolution by about 25 minutes, the cascade delays it further and recovers by 85 to 90, and the
  slip key never resolves it.
- The systematic error is therefore in the float L5 content shared between the groups while they are apart. It is
  not an antenna calibration and not an elevation-dependent phase centre. Which L5 term carries it (the receivers'
  band-5 phase bias, the 5Q/5X group constant of +0.141 cycle, the IIF L5 drift) is the next reading, now common to
  both sessions.

### Order 2: the integer-consistency test (built, `f4e8ff9`)

`network.ring_fix.cascade_consistency_alpha`, default 0 (off). A gate-passing cascade float is refused (cause
`consistency`) when its fraction over its formal sigma exceeds the standard normal's upper alpha/2 quantile. Its arms
run on engine `gl5f` behind the blocker:
- simulator 2 h: `_rap_gl5ka_s_2` against `_rap_gl5k0_s_2`;
- field day 146, 2 h: `_rap_gl5ka_n146_2` against `_rap_gl5k0_n146_2`;
- order 3, field day 146, 6 h: `_rap_gl5ka_n146_6` against `_rap_gl5wd_n146_6`.

The level of the arms is 1e-3 (critical value 3.29). Their counts follow in the next entry.

## 2026-12-02 (night): order 2's cost and order 3's 6 h field pair

Engine `gnss_processor_gl5f.exe` (24b8adee81b05811). The level of the consistency test is 1e-3 (critical |frac|/sigma
3.291). No IIF class in any arm.

**Order 2, the integer-consistency test, its cost:**
- *Simulator 2 h* (`_rap_gl5ka_s_2` against `_rap_gl5k0_s_2`): identical runs. 0 of the 817 right decisions refused,
  no delay. Every simulator float lies within 1.2 formal sigma of its integer (largest |frac|/sigma 1.2 over the 6 h
  run's 3,819 decisions), so the test never acts there.
- *Field day 146, 2 h* (`_rap_gl5ka_n146_2` against `_rap_gl5k0_n146_2`):
  - refused link-epochs: L5Q 428, L5X 1,332;
  - L5 held share in hour 2: L5Q 78.1 against 82.9 %, L5X 66.2 against 84.0 %;
  - decisions: 272 against 311.
- *What the inconsistent decisions become.* 35 of the control's 311 decisions lie beyond 3.29 sigma. In the arm 2
  remain beyond it (read at the event, a step after the gate). 23 of their 33 links are decided later at consistent
  floats (|frac|/sigma median 1.75, largest 3.25); 10 stay undecided within the 2 h.
- *The pair's delay* is unchanged: hour 2 70.84 against 71.54 %, the common integers equal.
- *Reading:* the field's floats are inconsistent with the formal sigma on L5X far more than on L5Q (1,332 against 428
  refusals, a ratio near the 5Q/5X group offsets of the statistic). The test removes those decisions without moving
  the pair, so the pair's delay does not come through them.

**Order 3, field day 146, 6 h** (`_rap_gl5ka_n146_6`: both cascades, `cascade_tree`, the three tests and the
consistency test, no class, no re-host keep; control `_rap_gl5wd_n146_6`, the window-fixed float arm):

| Hour | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Pair held share, control (%) | 13.97 | 79.39 | 86.57 | 85.08 | 85.14 | 84.88 |
| Pair held share, arm (%) | 14.12 | 71.57 | 83.49 | 83.21 | 84.36 | 85.10 |
| L5Q held share, arm (%) | 72.4 | 78.4 | 82.5 | 76.5 | 83.2 | 84.5 |
| L5X held share, arm (%) | 57.7 | 67.2 | 77.3 | 69.2 | 75.2 | 71.4 |
| Built-in user WTZZ00DEU, control (m) | 2.082 | 1.058 | 0.860 | 0.826 | 0.645 | 0.506 |
| Built-in user WTZZ00DEU, arm (m) | 2.380 | 0.970 | 0.076 | 0.016 | 0.025 | 0.020 |

- *The pair:* delayed in hours 2 to 4 (-7.8, -3.1, -1.9 points) and level by hours 5 and 6. By block over the run:
  IIF 72.08 / 69.51, IIIA 74.75 / 71.78, without L5 69.77 / 68.74 %.
- *The integers* (exact frame test): 275 common held link-epochs do not close.
  - They concentrate on cycles through PARK00AUS G08, held one narrow-lane cycle apart for 132 epochs (minutes 90 to
    221, as at 2 h); its post-fit residual is 5.2 mm in the arm against 7.7 mm in the control, so the phase favours
    the arm.
  - The links most often among them: GUAM00GUM G07, G30, G19, MRO100AUS G09, CAS100ATA G07, PARK00AUS G07.
  - On GUAM00GUM G09 the two runs hold the same integer, and the control's residual there is 19.2 mm against the
    arm's 6.3 mm: the control's hold of section "Float + window fix" is the contradicted one.
- *The Block IIF L5 drift without a class, through G08's shadow hour:*
  - L5 residual RMS IIF 2.4 mm against IIIA 1.5 mm.
  - G08's 10-minute means drift to -2.8 mm through minutes 80 to 100 (its shadow) and to +4.0 mm at the end; G10
    reaches +4.5 mm near minute 160; G27 +2.9 mm.
  - The satellite clocks show no IIF-specific move (arm minus control RMS IIF 12.7, IIIA 17.0, without L5 11.3 mm).
  - The t monitor released no L5 hold, on any block.
- *Triage of the IIF drift: field-inert on this day at 6 h.* The drift stays in the residuals at a few millimetres,
  releases nothing, moves no clock, and the pair is level by hour 5. The rate form of the class is not needed for
  this day. The cost of the third carrier on the field is the pair's 2- to 4-hour delay, read in the evening entry as
  the split held graph's inter-group frame.
- *The user:* the built-in three-carrier user reaches 2 cm from hour 4 on the cascade products, against 51 to 83 cm
  on the float control's products, where L5 is unusable.

**Not in these arms:** `cascade_rehost_keep`, the remedy of the evening entry, was added after they were made. The 6
h field pair with both keys is the next field reading.

## 2026-12-02 (late): the field cost of the third band located in the band-5 phase rows

**Correction to the night entry** (the managing session's re-computation with
`gates/manager_tools/frame_free_pair.py`): the 6 h field pair's held integers differ free of frames on 238
link-epochs (my exact frame test: 275), in **two** episodes, not one:
- minutes 81 to 93, the cycle through PARK00AUS G08;
- minutes 236 to 272 at GUAM00GUM (witness links G07, G30, G19, G21).

None differ in hours 1, 3 and 6.

**The item** (managing session, 16:36; integration's finding in card HLA3, abd4b5a): the float third band alone
delays the narrow lane between the two held satellite groups of day 146 by about 25 minutes. Median |n_if - round| of
the cross-group links not held, minutes 50 / 65 / 85:

| Run | 50 | 65 | 85 |
|---|---|---|---|
| Two bands `_rap_sfc_n146_6` | 0.07 | 0.16 | 0.15 |
| Float third band `_rap_gl5w_n146_2` | 0.40 | 0.30 | 0.13 |
| Cascade `_rap_gl5kn_n146_2` | 0.43 | 0.40 | 0.23 |
| Slip rule `_rap_tc5B_n146_2` | 0.43 | 0.42 | 0.43 |

**Step 1, from disk** (`group_states.py`, `group_states_n146.txt`). Per state family, group B minus group A, its
change from minute 30, in the two-band run `_rap_gl5c_n146_2` against the float third band `_rap_gl5w_n146_2`:

| Family | Two bands, minutes 40 / 50 / 65 / 85 | Float third band, minutes 40 / 50 / 65 / 85 |
|---|---|---|
| Satellite clock (m) | 0.004 / 0.010 / 0.004 / 0.000 | 0.006 / 0.013 / 0.008 / -0.015 |
| Satellite code bias C1C, C2W (m) | 0 (the datum) | 0 |
| Satellite code bias C5Q (m) | | -0.005 / -0.015 / -0.170 / -0.143 |
| Satellite code bias C5X (m) | | 0.013 / 0.009 / -0.003 / -0.019 |
| Satellite phase bias L1C (cycles) | 0.113 / 0.034 / 0.141 / 0.121 | 0.110 / 0.198 / 0.004 / -0.308 |
| Satellite phase bias L2W (cycles) | 0.129 / -0.067 / 0.073 / 0.054 | 0.154 / 0.249 / 0.050 / -0.228 |
| Satellite phase bias L5Q (cycles) | | 0.201 / 1.115 / 0.701 / 0.833 |
| Satellite phase bias L5X (cycles) | | -0.152 / -0.048 / -0.287 / 0.293 |
| Slant ionosphere (m) | -0.201 / -0.285 / -0.295 / -0.783 | -0.210 / -0.303 / -0.275 / -0.803 |
| Receiver band-5 code delay, network median (m) | | -0.003 / -0.004 / 0.014 / 0.031 |

- The clocks and the slant ionosphere move between the groups alike in both runs.
- The L1/L2 phase biases' inter-group offset takes another path on three bands: 0.198 against 0.034 cycle on L1C at
  minute 50, then down to -0.31 by minute 85.
- The L5Q phase bias's inter-group offset swings 1.1 cycles by minute 50.
- The C5Q code bias's inter-group offset moves -0.17 m by minute 65, while C5X stays within 2 cm.
- The code residuals of C5Q are heavy-tailed (RMS 0.444 m against a robust scale of 0.154 m; C5X 0.241 against 0.166
  m; C1C 0.320 against 0.236 m), with the weight of C1C.

**Step 2: one-change arms against the window-fixed float arm** (2 h, engine `gnss_processor_gl5g.exe`, be4b5f4d7d82d206;
`5dd873a` lets the extra-band deweights act without a bias file through the stand-in pair, `ExtraBandScope`).
- Controls: `_rap_gl5b0_n146_2` is identical to `_rap_gl5w_n146_2`, and `_rap_gl5b0_s_2` to `_rap_gl5wd_s_2`.
- Graded on integration's table (`cross_frame.py`) and the pair's hour-2 held share.

| Arm (one change) | Cross-group \|d\| at 50 / 65 / 85 min | Pair held share hour 1 / 2 (%) | Simulator 2 h: held right / WRONG; common integers differing |
|---|---|---|---|
| Control `gl5b0` | 0.40 / 0.30 / 0.13 | 13.97 / 78.94 | |
| Band-5 code rows out (`network.extra_band_code_sigma_scale` 100) `gl5bc` | no cross links / none / 0.09 | 0.00 / 23.00 | 2,157 / 0; 0 |
| **Band-5 phase rows out** (`network.extra_band_phase_sigma_scale` 100) `gl5bp` | **0.08** / 0.17 / 0.25 | 12.99 / **80.59** | 45,867 / 0; 0 of 45,452 |
| Receiver band-5 code delay off (`estimation.receiver_code_bias_stand_in` false) `gl5bi` | 0.35 / 0.32 / 0.35 | 11.45 / 45.50 | 47,213 / 0; 0 of 47,197 |

- *Band-5 code rows out* collapses the network on both beds (the pair holds 23 % in hour 2 on the field and 2,157
  link-epochs on the simulator): the band-5 code biases lose their rows.
- *Receiver band-5 delay off* is far worse than the control: the column is needed.
- *Band-5 phase rows out* brings the minute-50 value to 0.08 cycle, within 0.10 of the two-band 0.07, and the pair's
  hour 2 to 80.59 % (two bands 78.9 to 79.4). On the simulator every held integer is right and the common held
  integers are equal.

**The cause: the band-5 phase rows' float content.** While the two satellite groups are apart, the band-5 phase rows
carry an inter-group term that the L1/L2 floats share, through the slant ionosphere of each line of sight, and it
keeps the inter-group narrow lane off an integer for about 25 minutes. It is not noise: the band-5 phase residuals
are 1.56 mm (L5Q) and 1.46 mm (L5X) RMS against 1.17 mm (L1C) and 1.27 mm (L2W), so a deweight at their measured noise
would be about 1.3, not 100. The C5Q code tail and the L5Q phase bias's 1.1 cycle inter-group swing are where it
shows; the L5Q and L5X one-band families each have their own tree and root, and the alignment constant between the
two receiver groups is +0.141 cycle.

**Step 3 not run, and why.** The arm that meets the decision rule leaves out the band-5 phase rows, which is what the
cascade decides L5 integers from. A 6 h cascade pair on it would test a cascade without L5 phase. The arm names the
cause; it is not a remedy for the L5 integers. The next lever has to keep the band-5 phase and remove the inter-group
term. Candidates, each a one-change arm against `gl5b0`:
- the two L5 families as one (`network.phase_families` "G:L5X>L5Q": one tree and one root for band 5);
- the receiver band-5 phase bias's prior or process noise (it absorbs a station's band-5 phase alignment, quarter
  cycles included, except at a family's root);
- the band-5 phase deweighted at its measured noise (scale about 1.3), as a control on the noise reading.

## 2026-12-02 (evening): step 0, the band-5 phase delay read by satellite block

**Corrections to the late entry** (the managing session, 19:05):
- *The 6 h pair's differing integers.* The count of 238 link-epochs quoted from the managing session is withdrawn: that
  tool's non-zero counts changed with Python's hash seed. The exact reading (`scripts/arm_reading.py`, integration's
  tool) of `_rap_gl5ka_n146_6` against `_rap_gl5wd_n146_6`:
  - 98 epochs with one open component each (hours 2, 4 and 5: 25, 8 and 65 epochs);
  - all at GUAM00GUM (minutes 81.5 to 93.5 and 236 to 272).
- *`gl5bp` against `gl5b0` on the field* also differ in 98 epochs of hour 2, again one open component each and again
  all at GUAM00GUM (G03, G09, G06, minutes 60.5 to 116.5). This is carried as a fact; integration is reading GUAM
  from disk.
- *Two definitions of minute.* The late entry's table (`cross_frame.py`) counts minutes from 00:00, the run's first
  epoch. `arm_reading.py --hour-origin ringfix` counts from the first ring-fix row, 00:03. Otherwise the two
  definitions are the same.
  - With the ring-fix origin, at minutes 50 / 65 / 85: `gl5bp` 0.07 / 0.13 / 0.14, `gl5b0` 0.39 / 0.26 / 0.12, the
    two bands (`_rap_gl5c_n146_2`) 0.07 / 0.12 / 0.13.
  - With the run origin: 0.08 / 0.17 / 0.25 against 0.40 / 0.30 / 0.13.
  - From minute 60 the cross links are few (5 to 27 per epoch at minutes 65 to 85), so those bins carry little
    weight.
  - The ring-fix origin is used from here on.

**Why step 0.** A phase row whose ambiguity is free carries only change over time. A band-5 phase row can therefore
move the pair's level only in two ways:
- through a band-5 term that changes in time while the model holds it stiff;
- through the datum (families, roots).

The simulator has the same structure and pays nothing, which points to a field-only term. The Block IIF satellites'
L5 phase drifts against L1/L2 along the orbit (Montenbruck et al. 2012).

**a. The simulator against the field.**
- The simulator fixture carries L5Q only: 32 satellites with an L5Q phase bias, no L5X, and every station on L5Q.
  It carries no Block IIF behaviour (no drift).
- The field carries both groups: L5Q at 27 stations and L5X at 28, on the 21 satellites with L5.
- The phase families are the same configuration on both beds (`phase_families` lists only Galileo; the eq34 pair is
  G:L1C/L2W). The field therefore has two GPS band-5 one-band families, and the simulator has one.

The datum branch (arm 1, one family) is not ruled out by (a). It is behind the rule below because of (c).

**b. As armed** (`_rap_gl5b0_n146_2`, the table of parameters as armed, `gnss_config.log`):
- Satellite phase bias, every signal: one random walk at `filter.process_noise.sat_phase_bias_q` 1e-12 m²/s, about
  0.06 mm in an hour. It is stiff, with an initial sigma of 10 m.
- Satellite band-5 phase bias: 144 L5Q and 149 L5X columns at 27 and 28 stations.
- Receiver phase bias: one per (station, signal), 27 L5Q and 28 L5X. It is carried inside the station's block
  (`phase_datum_eq34_rpb_in_block`) with the chain's receiver-bias process noise (`network.phase_datum_eq34_rpb_q_m2s`, default 3e-6 m²/s, about
  0.1 m in an hour: loose),
  with no prior floor (`phase_datum_eq34_rpb_prior_sigma_m` 0) and one datum receiver per family pinned.
- The phase-bias class key `network.sat_phase_bias_q_classes` (`b5b32a1`, block label `c92b9a4`) is empty.

**c. The raw combination by satellite** (`step0c_tcc.py`, `step0c_tcc_146.txt`).
- Method:
  - The quantity is D = a1 P1 + a2 P2 + a5 P5, free of geometry, clocks, troposphere and first-order ionosphere (card
    L5T part B). It is in L5-equivalent mm (D / a5), so an error on the L5 phase alone reads as itself.
  - It is computed from the raw phases of the 55 network stations with card L5T's step flags (hybrid, m = 4).
  - Per link, the change from minute 30 to 120 is the sum of its 30 s steps, counted only when every step of the
    window is tested and unflagged. The table gives the mean over stations, the scatter over stations and z (the mean
    over its standard error).
  - The column "rel" takes out each receiver's own band-5 drift: each link's change minus the median of the station's
    other links.
- What D contains:
  - The phase wind-up common to the three carriers (-2.0 mm in D per cycle, 1.6 mm L5-equivalent) and the band
    differences of the antenna phase centres are in it, not modelled.
  - No satellite is in the Earth's shadow in the window.

| Satellite | Block | Group | Mean (mm) | Scatter (mm) | z | rel mean (mm) | rel z |
|---|---|---|---|---|---|---|---|
| G08 | IIF | B | -47.4 | 5.3 | -21.9 | -46.0 | -8.3 |
| G06 | IIF | A | -36.2 | 5.9 | -13.8 | -31.2 | -8.6 |
| G27 | IIF | B | -33.6 | 5.3 | -12.8 | -23.0 | -13.7 |
| G32 | IIF | B | -18.6 | 4.2 | -13.9 | -23.8 | -14.5 |
| G10 | IIF | B | +15.9 | 4.9 | +9.2 | +15.2 | +7.1 |
| G24 | IIF | A | +8.8 | 5.7 | +3.8 | +7.3 | |
| G30 | IIF | A | -8.5 | 5.0 | -5.0 | -1.4 | -0.4 |
| G09 | IIF | A | -2.9 | 3.2 | -2.2 | +15.0 | +4.2 |
| G03 | IIF | A | +2.2 | 7.6 | +0.8 | +10.2 | |
| G25 | IIF | B | -1.4 | 4.4 | -0.9 | -6.4 | -1.4 |
| Block IIIA (9 satellites) | IIIA | | -3.6 to +4.2 | 2.2 to 12.1 | -1.5 to +2.2 | | |

- Block IIF: median |mean| 12.4 mm, median |z| 7.1.
- Block IIIA: median |mean| 2.6 mm, median |z| 1.2.
- Over minutes 30 to 85 the result is the same in kind: IIF median |mean| 12.8 mm (G06 -28.2 at z -33.7, G08 -25.6,
  G27 -22.7, G03 +17.6, G32 -17.3); IIIA 1.6 mm, median |z| 1.3.
- The IIF L5 phase moves against L1/L2 by up to 47 mm in 90 minutes, far beyond the station scatter; GPS III does not.

**d. The cross-group gap and the bias drift by block** (`step0de.py`, `step0de_146.txt`).

Cross-group median |d| at minute 50 (count of link-epochs):

| Run | IIF links | IIIA links | Links to satellites without L5 |
|---|---|---|---|
| Two bands | 0.07 (238) | 0.09 (231) | 0.04 (152) |
| `gl5b0` | 0.39 (267) | 0.36 (251) | 0.41 (199) |
| `gl5bp` | 0.07 (238) | 0.10 (233) | 0.04 (152) |

- The gap is the same on links to every block, the satellites without L5 included: it is a frame between the two
  groups, not a defect of the IIF links.
- The L1C phase-bias inter-group drift moves in every block: at minute 50, IIF +0.208 against -0.095 cycle, IIIA
  -0.039 against -0.192 and without L5 +0.153 against +0.232.
- Each group holds IIF satellites: group B G08, G10, G25, G27, G32; group A G03, G06, G09, G24, G30. Their L5 drift
  enters the group's frame through the shared ionosphere and the L1/L2 biases of every satellite the group's held
  links tie together.

**e. Where the change went in `gl5b0`** (`step0e2.py`, `step0e2_gl5b0.txt`).
- D cancels the satellite clock and the slant ionosphere. Inside the model, a satellite's D change can be carried only
  by its phase biases, its links' float ambiguities and the receivers' phase biases, or be left in the residuals.
- The post-fit phase residuals take about a tenth: the regression of their D change on the raw change has slope
  +0.10, correlation +0.57, over 19 satellites.
- The rest is in the states, but the traced states do not split it. Under the chain the satellite phase biases and the
  ambiguities step together by frame events, so their D moves by hundreds of mm in the window even after the jump
  steps are cut (robust z 3.29).
- With the satellite band-5 phase bias stiff, the drift has no column of its own.
- The class arm below answers (e) by intervention.

**The rule's first branch applies:** the change on the IIF satellites is beyond the station scatter, and GPS III shows
none. The arm is the satellite band-5 phase-bias process noise of Block IIF, under its own key (default off):
`network.sat_phase_bias_q_classes`, already on the branch.
- Source of the value (`q_iif_no146.py`, `q_iif_no146.txt`): card L5T addendum 2's statistic on the days other than
  146.
  - The days are 143, 144, 145 and 147; the series is the network median of D.
  - The quantity is the mean square change at a lag, Block IIF pooled over satellites and epochs, minus the Block IIIA
    floor, over the lag.
- The lag is 30 minutes, the computed lag nearest the item's measured delay of about 25 minutes. The q is 6.09e-8
  m²/s as L5 phase.
  - Day to day: 6.05e-8 to 6.14e-8; day 146 alone gives 6.11e-8.
  - At 15 min, 2.9e-8; at 1 h, 1.16e-7.
- This is a tenth of the envelope 6.0e-7 that cost holds in step 4 (the shadow hour of G08 applied to every satellite
  at all times).
- Arm `gl5bq`: `gl5b0` with `{"G", "BLOCK IIF", "5", 6.1e-8}`, one change (engine `gl5g`), on field day 146 and the
  simulator at 2 h.

**The two arms** (2 h, engine `gl5g`, each one change against `gl5b0`; `arm_reading.py --hour-origin ringfix`).

| Arm | Cross-group \|d\| at minutes 50 / 65 / 85 | Pair held share hour 1 / 2 (%) | Simulator 2 h |
|---|---|---|---|
| Two bands `_rap_gl5c_n146_2` (the target) | 0.07 / 0.12 / 0.13 | 12.10 / 79.43 (6 h run: 79.76) | |
| Control `gl5b0` | 0.39 / 0.26 / 0.12 | 13.97 / 78.94 | 47,198 right, 0 wrong |
| IIF class, q 6.1e-8 (`gl5bq`) | 0.28 / 0.17 / 0.13 | 14.24 / 82.87 | 46,631 right, 0 wrong; common integers equal free of frames (0 open components) |
| **One GPS band-5 family**, `phase_families` + "G:L5X>L5Q" (`gl5bf`) | **0.06** / 0.09 / 0.14 | 13.49 / **79.96** | identical estimation: ring fix, ambiguities and receiver states byte for byte; 47,198 right, 0 wrong |

- *The IIF class* acts on the pair (+3.9 points in hour 2). It narrows the cross-group gap at minute 50 from 0.39 to
  0.28, which is not within 0.10 of 0.07. It does not meet the rule. The IIF L5 drift is real (c) and the class
  carries it, but it is not what holds the two groups apart.
- *One family* meets the rule: 0.06 at minute 50 against the two bands' 0.07, and the pair at 79.96 %, at the two
  bands' level.
  - The simulator has no L5X, so the key changes nothing in its estimation. Its solution adds L5X and C5X rows equal
    to the L5Q and C5Q rows (the family member's name on the wire).
  - Field differing integers against the control: hour 1, 258 raw and 0 open components; hour 2, 9 epochs with one
    open component, all at GUAM00GUM (G06 at minutes 84.5 to 85.0, G03 at 85.5 to 88.5).
- **The cause is the datum, not the drift (branch ii).** With two one-band families on band 5, each satellite carries
  an L5Q and an L5X phase bias, each with its own tree and root. While the held graph is split into two satellite
  groups, the two band-5 families fix the frame of each group through different roots. Through the shared slant
  ionosphere this keeps the inter-group narrow lane off an integer. One family has one satellite bias per band and
  one root, and each receiver's group alignment (+0.141 cycle in step 5) goes to its receiver phase bias, which is
  loose (3e-6 m²/s).
- The key already exists (`network.phase_families`, default empty, ledger RECOMMEND_SCOPED for Galileo). No build is
  needed.

**Step 3, the 6 h pair on the one family** (field day 146 and the simulator, engine `gl5g`).
- Control `gl5kc`: the cascade (tree, odds gate, settle test, post-fit monitor, consistency test at 1e-3) with
  `cascade_rehost_keep`.
- Arm `gl5kf`: the same plus `phase_families` "G:L5X>L5Q".
- The earlier pair (`gl5ka` against `gl5wd`, engine `gl5f`) had no `cascade_rehost_keep`; it is not the control.
- Wall time and peak memory, field: 712 against 786 s, 4.04 GB both. Simulator: 753 against 794 s, 1.65 against
  1.63 GB.

| Field day 146, by hour 1 to 6 | Two bands `_rap_sfc_n146_6` | Control `gl5kc_n146_6` | One family `gl5kf_n146_6` |
|---|---|---|---|
| Pair held share (%) | 12.10 / 79.76 / 86.68 / 88.98 / 87.84 / 86.99 | 14.13 / 72.60 / 82.01 / 77.98 / 81.40 / 81.50 | 13.66 / 81.03 / 82.62 / 82.71 / 82.85 / 84.24 |
| L5 held share (%) | | 63.85 / 75.34 / 82.51 / 74.83 / 82.01 / 78.07 | 68.03 / 81.92 / 80.47 / 79.35 / 81.31 / 77.34 |
| Built-in user 3D median (cm) | 217 / 64.0 / 2.95 / 2.74 / 1.87 / 1.32 | 239 / 66.7 / 7.33 / 1.73 / 1.61 / 2.44 | 269 / 56.8 / 4.06 / 1.60 / 1.28 / 2.01 |
| Pair fraction refusals (link-epochs) | | 14,979 / 5,575 / 2,196 / 3,396 / 2,014 / 1,327 | 12,493 / 2,120 / 1,537 / 1,023 / 1,182 / 915 |
| Cascade cut releases | | 3 / 36 / 41 / 62 / 52 / 35 | 5 / 42 / 81 / 61 / 82 / 144 |

- *The family against the control.*
  - The pair holds more in every hour after the first: +8.4 points in hour 2, +4.7 in hour 4, +2.7 in hour 6.
  - The L5 share is higher in hours 1, 2 and 4 and within 2 points in the others.
  - The user is better in hours 2 to 6 (4.1 against 7.3 cm in hour 3, 2.0 against 2.4 cm in hour 6).
  - The pair's fraction refusals fall by more than half in hours 2 and 4.
  - The cascade's cut releases rise in hours 3, 5 and 6 (144 against 35 in hour 6): open, not read here.
- *Against the two bands.*
  - Hour 2 is level (81.03 against 79.76): the item's 25-minute delay is gone.
  - Hours 3 to 6 stay 2.8 to 6.3 points below the two bands (82.6 to 84.2 against 86.7 to 89.0 %).
  - The user is better than the two bands in hours 4 and 5 and worse in hours 3 and 6.
  - A later cost of the third band remains. It is outside this item (the delay in hour 2) and is not read here.
- *Held integers differing free of frames, arm against control* (exact):
  - Pair: hour 1, 7 epochs; hour 2, 68; hour 3, 46; hour 6, 22; hours 4 and 5, none. Each epoch has one open
    component.
  - Every one in hours 1 to 3 is at GUAM00GUM (witnesses G17 at minutes 49.5 to 52.5, G09 at 70.0 to 88.5 and 99.0
    to 113.5, G19 at 127.0 to 149.5). Those of hour 6 are at LMMF00MTQ (G04, minutes 346.0 to 356.5).
  - L5: 14 epochs of hour 2, GUAM00GUM G09:L5Q (minutes 75.0 to 81.5).
  - On the field neither run is graded right or wrong: there is no truth.
- *Simulator:* the arm is identical to the control in every reading (pair and L5 shares, user, refusals, releases).
  The held integers are equal free of frames in every hour on both families: 221,905 held link-epochs right, 0
  wrong; L5 210,801 right, 0 wrong.

**State.** The key is already on the branch and default off (`network.phase_families`; its ledger row stays as it
is: GPS was not in its verdict). It is not armed. GUAM00GUM is the one station where the two runs differ in hours 1
to 3 of every pair read this day; integration is reading it.

## 2026-12-02 (night 2): the cost in hours 3 to 6 is the Block IIF L5 drift

**The item** (managing session, 21:05). The one family is the base of every L5 arm from now on. The item covers two
things on the 6 h pair: the cost that remains in hours 3 to 6 (the pair 3 to 6 points under the two bands) and the
rising cut releases. Hours count from the first ring-fix row (172980).

**Step 1, from disk** (`loss36.py`, `loss36_n146.txt`). The runs are `gl5kf_n146_6` (one family), `gl5kc_n146_6`
(the control) and `_rap_sfc_n146_6` (two bands).

*A. The pair's held share in hours 3 to 6 by satellite block (%, and each hour):*

| Block | Two bands | Control | One family |
|---|---|---|---|
| IIF | 90.17 (93.4 90.3 84.9 91.1) | 74.86 (81.9 65.7 75.6 75.3) | 77.80 (82.4 72.0 73.6 82.8) |
| IIIA | 86.04 (80.4 90.7 87.7 85.1) | 83.03 (81.8 85.9 79.4 85.0) | 85.54 (81.0 91.0 84.4 85.6) |
| no L5 | 86.65 (84.6 85.8 90.5 85.5) | 84.52 (82.3 82.7 89.0 83.8) | 86.06 (84.7 85.3 89.8 84.3) |

- The cost is on the Block IIF satellites: 12.4 points under the two bands. IIIA is 0.5 under and the satellites
  without L5 are 0.6 under.

Pair refusals in hours 3 to 6 on IIF (link-epochs):

| Reason | Two bands | Control | One family |
|---|---|---|---|
| barred | 239 | 3,658 | 4,038 |
| fraction | 502 | 4,437 | 2,268 |
| window | 3,222 | 5,145 | 4,810 |

On IIIA and the satellites without L5 the refusals are near the two bands'.

- The bars follow the pair's releases on IIF. In hours 3 to 6 the post-fit monitor releases 68 pair links on IIF in
  the one family (control 85, two bands 4), each followed by a sign release (67; two bands 4). The pair then passes
  the gate again at the same integers and is barred. G25 alone has 1,370 barred link-epochs (two bands 239), then
  G03, G06, G32, G09 and G10.
- On IIIA there are 7 monitor releases (two bands 3).
- The held L5 integer on a satellite whose band-5 bias drifts (step 0 (c): up to 47 mm in 90 minutes) puts the drift
  into the pair's post-fit phase on that satellite's links.

*B. By station:* the loss is spread. The median station is 4.5 points under the two bands, 24 of 55 stations are more
than 5 points under, and the 12 worst carry 52 % of the loss. BOR100POL is 30.8 points under (73.9 against 43.1 %),
then BOGT00COL (-18.2) and MRC100USA (-14.2).

*C and D. The cascade's cut releases:*
- Counts in the one family by hour 1 to 6:
  - IIF cuts 5 / 25 / 39 / 28 / 54 / 54;
  - IIIA cuts 0 / 17 / 42 / 33 / 28 / 90 (control: IIIA 0 / 12 / 16 / 37 / 19 / 26).
- A cut costs the pair nothing directly. At each of the 415 cuts the pair link is held at the cut's epoch (395; the
  rest absent) and at the next (393), and no pair release falls in the same epoch.
- The L5 link is held again in 351 of the 415 cases, after a median of 5.0 minutes (the settle wait).
- A cut is churn of the L5 held graph: the band's single family, now one graph, splits more often.

*LMMF00MTQ G04 and GUAM00GUM* (integration's `gates/sign_release/guam_read.py`, imported unchanged with the step-3
runs and episodes: `guam_read_lmmf.py`, `guam_read_LMMF00MTQ.txt`, `guam_read_GUAM00GUM.txt`):
- *GUAM00GUM, hours 1 to 3:* the one family holds the two bands' integers in every episode. The control holds G03 at
  (-1, -1) against the two bands for all 38 epochs of minutes 73 to 116.5 and 4 of 7 at minutes 52.5 to 55.5, and the
  post-fit phase contradicts that hold (S0 above its level for 15 epochs, mean +1.0 mm). The control is the run off.
- *LMMF00MTQ, minutes 349 to 359.5 from 00:00:* both runs hold G04 at (-387, -283).
  - In the control the phase contradicts G04 (mean -4.8 mm, S0 above its level for 19 of 22 epochs).
  - In the one family G04 has no post-fit phase row in the window, so it gives no reading; there the phase
    contradicts G03 (mean -3.1 mm, 12 epochs).
  - Not settled: neither run is clean at that station in that window.

**Step 2, the diagnostic arm:** `gl5kq` = `gl5kf` plus the IIF class `{"G", "BLOCK IIF", "5", 6.1e-8}` (q from days
143 to 145 and 147, acceptable for this arm only), 6 h, engine `gl5g`.
- Wall time, field 321 s and simulator 341 s, on a lightly loaded gate; peak memory 4.04 and 1.64 GB.

| Field day 146, by hour 1 to 6 | Two bands | One family `gl5kf` | + IIF class `gl5kq` |
|---|---|---|---|
| Pair held share (%) | 12.10 / 79.76 / 86.68 / 88.98 / 87.84 / 86.99 | 13.66 / 81.03 / 82.62 / 82.71 / 82.85 / 84.24 | 13.09 / 82.95 / **87.48 / 89.51 / 87.44 / 85.28** |
| L5 held share (%) | | 68.03 / 81.92 / 80.47 / 79.35 / 81.31 / 77.34 | 66.36 / 82.23 / 92.05 / 92.35 / 90.65 / 87.30 |
| Built-in user 3D median (cm) | 217 / 64.0 / 2.95 / 2.74 / 1.87 / 1.32 | 269 / 56.8 / 4.06 / 1.60 / 1.28 / 2.01 | 266 / 56.5 / 4.15 / 1.90 / 1.13 / 1.76 |
| Pair monitor releases | | 0 / 8 / 23 / 26 / 10 / 16 | 0 / 5 / 2 / 0 / 4 / 2 |
| Pair barred refusals | | 0 / 230 / 991 / 1,830 / 1,336 / 549 | 0 / 246 / 210 / 0 / 73 / 100 |
| L5 consistency refusals | | 97 / 1,665 / 2,453 / 2,952 / 1,589 / 2,197 | 123 / 1,221 / 810 / 794 / 922 / 1,341 |
| Cascade cut releases | (control `gl5kc`: 3 / 36 / 41 / 62 / 52 / 35) | 5 / 42 / 81 / 61 / 82 / 144 | 6 / 73 / 21 / 33 / 16 / 64 |

- With the drift carried by the satellite band-5 bias:
  - The pair's monitor releases and bars fall to the two bands' level, and the pair in hours 3 to 5 is at or above
    the two bands (+0.80, +0.53, -0.40).
  - Hour 6 stays 1.71 points under (85.28 against 86.99).
  - The L5 share rises by 9 to 13 points in hours 3 to 6.
  - The cuts fall below the one family's in hours 3 to 6 and below the control's in hours 3 to 5. They rise in hour
    2 (73 against 42 and 36) and stand at 64 in hour 6 against the control's 35.
- Held integers against `gl5kf`, free of frames:
  - Hours 1 to 4 equal (0 open components).
  - Hour 5: 45 epochs; hour 6: 109 epochs, at GUAM00GUM (G30 at minutes 250 to 272, G19 at 302.5 to 317.5 and 327.5
    to 356.5, G20 at 318 to 327) and LMMF00MTQ (G04, minutes 346 to 356.5).
- The phase read (`guam_read_kq.py`, `guam_read_kq_GUAM00GUM.txt`, `guam_read_kq_LMMF00MTQ.txt`, minutes from 00:00):
  - At GUAM00GUM the arm leaves the two bands' integers on G30 ((1, 1), 42 of 45 epochs, contradicted by the phase:
    S0 above its level for 20 epochs, mean -3.2 mm) and on G19 ((-1, -1), 37 of 50 and 55 of 59 epochs, not
    contradicted), and holds 2 to 3 links where the one family and the two bands hold 6 to 7. The one family agrees
    with the two bands throughout.
  - At LMMF00MTQ the arm holds G04 at the one family's integers, and the phase contradicts it (mean -4.9 mm, max z
    11.6, 19 epochs).
- Simulator against `gl5kf`:
  - Pair hour 2 is 84.90 against 85.85, the other hours within 0.02 point; L5 within 0.32 point.
  - Held integers equal free of frames in every hour on both families.
  - Truth: pair 221,366 held link-epochs right, 0 wrong; L5 210,399 right, 0 wrong.

**The rule is not met.** Hours 3 to 5 come within 1 point of the two bands, but hour 6 does not (-1.71). The cuts
fall below the control in hours 3 to 5, but not in hour 6 (64 against 35). The simulator is 0 wrong with equal
integers. At GUAM00GUM the arm holds integers the phase contradicts where the one family does not. No third arm is
started, and the in-run estimate is not built. What the arm shows: the remaining cost of hours 3 to 5 is the IIF L5
drift landing on the pair through the held L5 integers. A stiff satellite band-5 bias is the wrong model for IIF, and
a bias that carries the drift removes the pair's monitor releases. The q here is a diagnostic value from other days.

## 2026-12-03: continued in part 2

This file reached the 60 KB bar. The results from 2026-12-03 on (hour 6 from disk, the in-run band-5 drift
estimate and its grade) are in [GL5C part 2](GL5C_gps_l5_cascade_2026-12-02_part2.md).
