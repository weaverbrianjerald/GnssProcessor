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

**Outcome.** The cascade holds GPS L5 integers for both groups with no wrong one on the simulator (181,779 held link-epochs at 6 h) and leaves the pair there unchanged. On field day 146 the pair loses 7 points in hour 2 once L5 is held, through the shared ionosphere, and 12 % of the decisions are inconsistent with any integer at their formal sigma, a test the odds gate lacks. The IIF class at the envelope q removes the IIF drift but costs holds everywhere. The field's L5Q and L5X biases differ by satellite: two biases on the wire.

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
