# GFI3: the check of the jump test's own scale (continuation of card GFI2)

**STATUS**

- **id:** GFI3
- **topic:** slip
- **status:** open
- **summary:** Continuation of card [GFI2](GFI2-GF-CROSS-SECTION-TEST.md) at the 60 KB bar, for the check of the network jump test's own ionosphere-free scale (`network.cycle_slip.gf_arc_jump_own_scale_check`). The fault, both forms of the mend and the proofs are the last three sections of card GFI2. Here: the arming and what comes after it.
- **dates in the text:** 2026-12-28 (the arming)
- **knobs / posture:** `network.cycle_slip.gf_arc_jump_own_scale_check`, loader default false; ARMED since 2026-12-28 in the 14 GPS and Galileo and GPS-only reference files, beside `network.cycle_slip.gf_arc_jump_hybrid_m` 4.
- **code:** `net/gf-jump-own-scale-2026-12-28` (4ef0aa5, b28bea4, 7b9129c), in `int/2026-12-01` since round 55 (10941e0).
- **run dirs:** the cluster's `gates/hpc_1227/results/gf3_*` and `plant_*`; `D:/GnssProcessorSupport/runs_rK` (the record with the check).
- **source:** the managing session's order of 2026-12-28 after round 55; proof by the session netstop-next, second reader slipmove-r50b.

**Outcome.** Open; armed 2026-12-28. The jump test judges a step against the line of sight's own last four values. Where those came out as nothing, some micrometres, every ordinary step after them read as a slip: about nineteen false flags a network in six hours, mostly at high latitudes, and about seven held integers lost a network for a quarter of an hour. No wrong integer came of it. The check does not believe a scale that is impossible beside the station's other lines of sight and beside the network's typical station; the station's scale stands in.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-28: armed in the 14 reference files

`network.cycle_slip.gf_arc_jump_own_scale_check` true in golden_field_refound and golden_sim_refound and through them in the day files and the GPS-only files (14 files, each of which arms network.cycle_slip.gf_arc_jump_hybrid_m), by the managing session on the author's word of 2026-12-27 ("adopt everything that is helpful"). It mends a defect of a setting that is armed since 2026-12-27.

**What it does on the record's networks** (cluster, six hours, key on against off on one engine; every flag by name in `gates/hpc_1227/results/gf3_flags.txt`):

| | two systems | GPS alone |
|---|---|---|
| jump flags before | 1,056 | 661 |
| gone, new | 159, 5 | 29, 3 |
| integers unlike, free of frames; wrong on the simulator | 0; 0 | 0; 0 |
| held link-epochs | more in all eight field networks, by 150 to 479 | more in seven of eight, by 3 to 159; day 144 equal |
| products equal to the byte | the simulator | the simulator, day 144 |

**Known limits**

- **The weight of the proof lies on day 153.** Of the 120 places at which slips were planted because the check should act there, it acted at 112 on day 153 and at 31 on the simulator. All 240 slips were found.
- **It holds with `network.cycle_slip.if_phase_td_sat_centre` off alone,** as in the reference files. With that key on the jump test reads another ionosphere-free value.
- **It halves the fault's excess and does not remove it.** About ten of the 169 false flags of the fault stay. The term's readings beyond its own bar of 1 in 1,000 fall from 2.31, 2.44 and 1.85 per thousand to 1.63, 1.73 and 1.41 (days 143, 155, simulator). A finer form is noted at the end of card GFI2 and not built.

**The eight new flags, each looked at in the raw phases** (`gates/stop_form_d_1227/new_flags.py`). None is a real step.

| network | link | time | the slip named | what the phases do |
|---|---|---|---|---|
| day 154, two systems | DJIG00DJI G29, 30 degrees | 02:59:30, 03:00:00 | one cycle on both bands | the ionosphere turns: the ionosphere-free phase moves by 0.5 and 0.4 cm where the slip would make 10.7. The link held an integer and loses it |
| day 155, two systems and GPS alone | CHUR00CAN G03, 29 degrees | 01:20:00, 01:20:30 | minus one cycle on both bands | the ionosphere is disturbed, 5 to 25 cm between epochs in the geometry-free phase; the ionosphere-free phase moves by 1.3 and 0.2 cm |
| the same two | the same link | 01:23:30 | 3 and 4 cycles | ionosphere-free 0.8 cm, as at the station's other links; the wide lane does not move. Without the check the test flags this link six times in these minutes as well, and its integer was already released |

With a larger scale in place of nothing the ionosphere-free term no longer refuses such a slip as firmly, and the geometry-free phase of a disturbed ionosphere decides.

**What the fault had cost:** 61 held integers in the nine networks with two systems. 13 of them did not come back within the run, the others after 15 minutes in the middle (netstop-next).

## 2026-12-28: the record with the check, rerun K

18 networks of six hours, engine m1228r55 (3da756bd564b645b) on both sides, `runs_rK` against `runs_r55rec`; forecast frozen before any run (`gates/arm_r55/FORECAST_rK.md`, 472d88351f5dc9bb).

| | two systems: jump flags | held link-epochs | GPS alone: jump flags | held link-epochs |
|---|---|---|---|---|
| day 143 | 145 to 130 | +157 | 80 to 79 | +31 |
| day 144 | 106 to 92 | +160 | 84 to 84 | +0 |
| day 145 | 96 to 85 | +150 | 73 to 72 | +31 |
| day 146 | 130 to 113 | +273 | 105 to 94 | +76 |
| day 147 | 132 to 114 | +268 | 65 to 60 | +66 |
| day 153 | 155 to 123 | +442 | 62 to 61 | +159 |
| day 154 | 99 to 67 | +479 | 56 to 49 | +83 |
| day 155 | 184 to 169 | +277 | 133 to 133 | +3 |
| simulator | 9 to 9 | +0 | 3 to 3 | +0 |

- Every flag gone or new is one of the 196 named before the runs. **0 integers unlike, free of frames; 0 wrong on the simulator;** the same stations out at the same times.
- The products of the simulator's two rows and of day 144 with GPS alone are equal to the byte.
- The built-in receiver: the largest change of an hour after the first is 48.3 to 50.0 mm (day 153, GPS alone, hour 6).
- The simulator's hour without data with 20 stations moved inside it: products equal to the byte, 235,205 held link-epochs right, 0 wrong.
- The OSU cluster, Linux: the same 196 flags; 4,340 receiver starts, none worse by over 5 mm in the last hour, one better by 30 mm (POHN00FSM, day 146, a start known to tip). The key does nothing in a receiver itself.
