# GL5C part 3: the closing E26 row of the L5 step (card GL5C, from 2026-12-03 night)

**STATUS**

- **id:** GL5C-part3
- **topic:** network-vehicle
- **status:** open
- **summary:** The results of card GL5C from the closing E26 row on, in a file of their own because part 2 reached the 60 KB bar. The row: the complete GPS L1/L2/L5 network posture with the cut certification on round 3's engine (days 143 to 147 and the simulator), 85 three-band users with the user's MW zero-estimate rule and 85 dual users on the same products, graded against the two-band reference row `agu3_rpbx`, with the wrong-looking holds beside the medians.
- **code:** `int/2026-12-01` at 9580e4b (round 3: `net/cut-certify-2026-12-03` at 2ba73ce merged as c6fc4ef); engine `gnss_processor_m1203r3.exe` (sha256[:16] 81897a77999c64b1).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_e26l5c_{s,n143,n144,n145,n146,n147}_6`, users `_rap_agu3_e26l5c_<doy>_<site>` and `_rap_agu3_e26l5cd_<doy>_<site>`; tools and readings `D:/GnssProcessorSupport/gates/gl5/e26c/`.
- **source:** [GL5C part 2](GL5C_gps_l5_cascade_2026-12-02_part2.md) (the drift estimate, the E26 row `e26l5`, the cut certification); the managing session's orders of 2026-12-03 21:13 (item B) and 23:40 (the reading of the wrong-looking holds).

**Outcome.** On the simulator the network side of L5 is sound: 221,925 held link-epochs right, 0 wrong. On every field day its integers are equal free of frames to the row before the certification. The certification raises the third band by 0.1 to 7.3 points in every hour of every field day and leaves the pair within 0.6 point. Users' paired medians against `agu3_rpbx`: three-band with the zero-estimate rule -0.025 cm, -0.5 and -1.0 min; dual on the same products -0.03 cm, 0, 0. Wrong-looking holds stand beside the medians: reference 2, three-band 5, dual 4. The 146_wuh2 three-band episode goes to the user side. Whether the posture is armed is the author's decision.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-03 (night): the closing E26 row

**The item** (managing session, 2026-12-03 21:13, item B): after round 3's engine, the closing E26 row of the L5
step. Networks `_rap_e26l5c_n<doy>_6` for days 143 to 147 and the simulator: the e26l5 network (cascade, re-host
keep, one L5 family, the drift estimate) plus `network.ring_fix.cascade_cut_certify`, nothing else. Then 85
three-band users with `estimation.cycle_slip.mw_zero_slip_is_outlier` on and 85 dual users on the same products as
the control, both through the standard arm maker.

Every run exited 0 (6 networks, 170 user starts), one-slot tickets at priority 05. The engine was copied unchanged
with its own DLLs into `gates/merge_1203r3/x64-Release/`, because `rapid_arm.py run` accepts only an `x64-Release`
path; the hash was checked after the copy. Each user config differs from its e26l5 or e26l5d twin only in the key
and the product path; the users were made with the arm maker of the round 3 checkout, whose loader reads the user
key.

### 1. Networks

`arm_reading.py --hour-origin ringfix`, against e26l5 (the same posture before the certification, engine gl5h) and
against the two-band networks that `agu3_rpbx` replays (`_rap_sfc_n<doy>_6`, simulator `_rap_usd_s_6`):

- *Pair (L1C/L2W) held share against e26l5:* within -0.21 to +0.60 points in every hour of every field day; the
  simulator within +0.03.
- *Third band (L2W/L5x) held share against e26l5, hours 1 to 6:*
  - day 143: +6.94, +0.85, +2.67, +3.92, +3.44, +3.94 points;
  - day 144: +6.90, +1.30, +1.08, +1.89, +2.05, +3.94;
  - day 145: +3.02, +0.51, +2.22, +2.09, +3.04, +5.30;
  - day 146: +1.93, +3.01, +3.25, +2.45, +3.21, +7.30;
  - day 147: +0.98, +1.90, +0.33, +0.70, +1.48, +5.03;
  - simulator: +0.19, +0.12, +1.06, +2.37, +0.29, 0.00.
  In hour 6 the third band holds 87.1 to 90.2 % on the field days and 97.1 % on the simulator.
- *Held integers differing free of frames against e26l5:* 0 for the pair and the third band, every hour, every day
  and the simulator.
- *Pair against the two-band networks:*
  - hour 1: +2.41, +2.80, +8.99, +1.35, +2.66 points (days 143 to 147), simulator +3.29;
  - hour 2: +1.09, +0.84, +2.06, +3.33, +1.40, simulator +5.14;
  - hour 6: +0.03, -0.62, -0.80, -1.67, -0.66, simulator +0.78.
  The integers are equal free of frames except on day 146, where 205 open components in hours 5 and 6 are the GUAM00GUM
  episode (G30, G20, G19 from minute 250). It already stood in the e26l5 row and is not added by the certification.
- *Simulator truth audit:* 221,925 held link-epochs right, 0 wrong, decisions wrong 0. The simulator's two-band base
  `_rap_usd_s_6` has products byte-identical to the replay base `_rap_sb1203_m1203r3_s_6` (integration, 2026-12-03).

### 2. Users

Pooled over 85 starts, paired by receiver, with the managing session's definitions (`mgr_e26_check.start`: settled
= 3D median from 3,600 s on; to 10 or 5 cm = the first epoch from which the error stays below for 30 epochs; hold
share after 60 min = epochs with a hold). The managing session re-computed every median from the same 255 traces and
found them equal.

| row | settled cm (paired) | to 10 cm min (paired; reached) | to 5 cm min (paired; reached) | hold after 60 min, median of starts / pooled |
|---|---|---|---|---|
| `agu3_rpbx` (reference) | 2.40 | 40.75 (84) | 55.00 (71) | 95.0 % / 78.2 % |
| three-band `e26l5c` with the zero-estimate rule | 2.58 (-0.025) | 40.0 (-0.5; 83) | 53.8 (-1.0; 68) | 95.8 % / 77.8 % |
| dual `e26l5cd` on the same products | 2.56 (-0.03) | 41.5 (0; 83) | 53.0 (0; 70) | 97.1 % / 76.5 % |
| three-band against dual | (-0.045) | (-0.5) | (-0.5) | |

- Starts worse or better by more than 1 cm settled, or more than 5 min to 10 or 5 cm, or reaching a threshold in one
  row only:
  - three-band against the reference, 30 worse and 33 better;
  - dual against the reference, 14 and 8;
  - three-band against dual, 27 and 33.
  The row before the certification (e26l5) had 30 and 33.
- The zero-estimate rule at work (`rt_engine.log`): 466 "MW outlier, no slip" lines in 53 of the 85 three-band starts,
  452 of them on the L2/L5 lane (L2W/L5Q 233, L2W/L5X 219).

### 3. Wrong-looking holds, beside the medians

The medians do not show the whole cost. A wrong-looking hold here is a hold with a 3D error above 20 cm, lasting
longer than 5 min (the managing session's count). The counts:

| row | episodes |
|---|---|
| reference `agu3_rpbx` | 2 |
| three-band closing row | 5 |
| dual on the three-band products | 4 |

- **146_wuh2.** The reference stays at 9 to 13 cm, with 4 to 5 satellites held from 04:44. On the three-band products:
  - *The dual user* fixes 5 satellites at 03:49:30 with its float at 26 cm and stays at 31 cm for 55 min. From there
    to the end it is 50 to 104 cm (129.5 min with a hold; ZWD 5 cm off). The same episode stands in the e26d row, so
    the certification did not add it. It is a user gate matter: the per-pair odds gate refuses that fix.
  - *The three-band user* logs at 05:13:30 "AR release: 1 satellite, 3 keys refloated (partner refloat 17)" and at
    05:14:00 "AR release: 2 satellites, 6 keys (partner refloat 19)". Every hold leaves, and the position steps
    0.9 m in one epoch, then stays 50 to 98 cm to the end of the run. In e26z the user has no hold there; in e26l5c it
    has one from 05:19:30, which is the fifth episode. The G06 single-satellite mark at 05:13:30 is in the reference's
    log too and costs nothing there, so the products are not the cause. The managing session sends this case to the
    user side.
- **146_pohn.** The dual user equals the reference. The three-band user holds nothing all run (5 to 12 cm against
  4 to 9 cm).

The sentence "the three-band network costs the two-band user nothing" holds for the medians only.

### 4. Where the L5 step stands

The network side of L5 is closed:
- sound on the simulator (221,925 held link-epochs right, 0 wrong);
- integers equal free of frames to the row before the certification on every field day;
- the third band raised by 0.1 to 7.3 points by the certification, with the pair unchanged.

The user side carries the two cases above (146_wuh2's three-band release, 146_pohn's three-band start without a
hold) and the dual user's fix that the per-pair odds gate refuses. The managing session brings this row to the author,
whose decision it is whether the posture is armed. Nothing armed.
