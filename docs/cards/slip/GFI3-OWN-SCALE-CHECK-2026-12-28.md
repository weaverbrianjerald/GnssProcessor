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

**To do:** the record with the check, `runs_rK`.
