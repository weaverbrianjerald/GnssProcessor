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

**Outcome.** Pre-registered. The plan, its keys, the three defects and the tests as statistic, null and level are in card GL5's plan section; the window-stamp defect is fixed there (`9282173`). The bars are below.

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
