# RFB: the ring fix gate's fixed fraction bound of 0.20 cycle against the odds test alone (GPS-only lineage, E26)

**STATUS**

- **id:** RFB
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-01. The ring fix refuses a chord whose ionosphere-free N1 lies more than 0.20
  cycle from its integer, under both gate rules and before the odds test, a frozen constant. A reading of the five E26
  days (`gates/fixed_thresholds_gps_2026-12-01/BINDING.md`, row 7) counts 61,567 chord link-epochs refused by it, of
  which 16,005 pass the odds gate alone. The bound becomes the key `network.ring_fix.max_frac_cyc` (default 0.20,
  identical), and the bound off (0.5) is measured on the armed GPS-only lineage against bars registered here. Nothing
  armed.
- **dates in the text:** 2026-12-01 (registration)
- **knobs / posture:** `network.ring_fix.max_frac_cyc` (new, PARAM, default 0.20; 0.5 is no bound). Base: the GPS-only
  lineage of `int/2026-12-01` at `7b65268` (no decision cap, the two pivot-change keys, the sign release with no
  limit).
- **code:** branch `int/2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/int1201`); the key and unit suite
  `RingFixFracBound` in the commit after `7b65268`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_rfb_*` (registered below); tools in `runs_gps/_tools_gsr/`.
- **source:** the managing session (`local_b007c645`), task A5 of 2026-12-01, on the author's word of that day: "I
  prefer if we can move away from the fixed threshold approach where reasonable."

**Outcome.** Pre-registered. The 0.20 bound is put behind one key whose default reproduces the frozen rule; the bound
off is run on the simulator, the planted simulators, the five 2026 days and the 85 E26 starts, against the armed
lineage as control, with bars B1 to B7 and reading R1 fixed before any run.

---

## 2026-12-01: registration, before any run (task A5)

### Why

The gate's fraction bound `kRingFixMaxFracCyc` 0.20 (`include/network/ar/RingFix.hpp`) is a fixed number with no
source in the data's scale. Under the odds gate (`network.ring_fix.gate` "odds", the reference's) the link is refused
on the fraction first (`RingFix.cpp`, refusal `fraction`), and `pass_odds` repeats the bound; the odds themselves
(log-odds of N1 and of the wide lane's own float at least ln 1e6, from the formal sigma times
`network.ring_fix.sigma_scale` 1.0) already weigh the fraction against its sigma. The reading of row 7 (counts to be
checked as they are used): 61,567 refused link-epochs on the five days, 16,005 (26 %) passing the odds alone; the
inventory of 2026-11-19 measured 33 % more right decisions at the same wrong rate on the simulator without the bound;
on the simulator every decision behind the gate is right (916, 0 wrong), so the bound costs waiting there.

### The key (step 1)

`network.ring_fix.max_frac_cyc`, default 0.20, in (0, 0.5]; 0.5 is no bound. It replaces the constant in the gate's
`pass` and `pass_odds` and in both rules' fraction refusal; the chain memory names it only when it is not 0.20.
Identity proof: the armed lineage file with the key absent, on the new engine, against the same file on engine
`int1201d` (simulator 6 h `_rap_gps2_s_6`, day 146 `_rap_gps2_n146`): products and every trace identical, the logs
apart from engine-only lines named.

### Arms (step 2)

On the armed GPS-only lineage files of `7b65268`, plus only `network.ring_fix.max_frac_cyc` 0.5, 6 h, 4 threads,
through the run gate:
- `_rap_rfb_s_6` (simulator), the eight planted simulators of card HLA2 `_rap_rfb_p<code>_s_6`, the five days
  `_rap_rfb_n143..n147_6`, and the 85 E26 fixing starts with their never-fixing twins `_rap_agu3_rrfb{x,f}_<doy>_<site>`
  and the simulator start `_rap_rfbul_s_{x,f}`.
- Control: the armed lineage as it stands, the networks `_rap_gsr_l00_{s,n143..n147}_6` (or their re-runs on the new
  engine where an identity check names a difference), the plants at limit 0.00 `_rap_gsr_lp<code>_l00_s_6`, the starts
  `agu3_rgsrl00{x,f}`.

### Bars (the managing session's, registered as written)

- **B1 simulator:** 0 wrong decisions and 0 wrong held link-epochs (truth audit).
- **B2 planted errors:** each released no later than in the control.
- **B3 five days, reversals:** no more decisions that the release or the residual monitor later reverses than in the
  control (counted over the five days; reading R1 gives them by decision fraction).
- **B4 five days, contradicted holds:** contradicted held minutes per 1,000 held link-epochs (`contra.py` against the
  day's third run `_rap_gsr_e_s15_n<doy>_6`) not above the control.
- **B5 frame-free integers** on links both runs hold (`manager_integer_frames2.py`, self-test each): every difference
  listed, with which run the post-fit phase supports (the link's narrow-lane post-fit mean over the span, the run with
  the smaller absolute mean supported).
- **B6 held share** of hours 3 to 6: reported (no bar).
- **B7 the 85 fixing starts** against `agu3_rgsrl00x`: settled 3D median not above 3.14 cm; hold-check flags not above
  the control's; time to 10 cm and the share of epochs with a hold reported.

### Reading R1 and the question of step 4

- R1: decisions made and decisions reversed (released by the sign or the residual monitor while still held), by
  decision fraction in bins of 0.025, for the arm and the control; the decisions the arm adds (fraction above 0.20)
  shown apart, with their stated sigma.
- Step 4: what the odds gate rests on once the bound is gone (the stated sigma and its scale 1.0, row 8 of the
  ranking), and whether the decisions it adds sit where the formal sigma is known to be optimistic (card HLA's report 0:
  2.6 to 3.4 times too small over 30 minutes where post-fit rows are time-correlated and the tie is weak).
