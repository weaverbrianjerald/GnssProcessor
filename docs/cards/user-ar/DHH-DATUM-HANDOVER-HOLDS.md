# DHH: the user keeps its holds through a pure datum change of the network

**STATUS**

- **id:** DHH
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-01 before any run. A pivot handover of the network's clock datum is a common
  clock step of one constellation, but the stream marks every channel of every satellite of it, so a user resets
  every ambiguity of that constellation; a GPS-only user restarts (simulator 04:42:30: 6 holds dropped, 0.98 m).
  Build, default off: the network marks a pure datum change on the clock channel only (key
  `network.datum_change_mark_scope`), with a common-step purity check per satellite; the user checks the step, keeps
  its holds, re-validates them and counts (key `network.closed_loop.datum_change_keep_holds`). Bars 0 to 6 and
  reading 7 registered below.
- **dates in the text:** 2026-12-01
- **knobs / posture:** two new keys, both default off, ledger UNVALIDATED: `network.datum_change_mark_scope`
  ("all" default, "clock") and `network.closed_loop.datum_change_keep_holds` (false default). Nothing armed in any
  generated file.
- **code:** branch `user/datum-handover-holds-2026-12-01` from `int/2026-11-30` (`8a645bb`), worktree
  `D:/GnssProcessorSupport/worktrees/dhh`; engine `gnss_processor_dhh1201.exe`. Identity reference
  `gnss_processor_int1130.exe` (sha256[:16] 75974136344ed64e).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_dhh_*`; tools and readings in
  `D:/GnssProcessorSupport/runs_gps/_user/` (the diagnosis that led here: `REPORT_gps_user.md`,
  `DESIGN_handover_hold.md`, `q6_handover.py`).
- **source:** the managing session (`local_b007c645`), build order of 2026-12-01 02:15 in the author's absence, on the
  accepted design note; the GPS-only roadmap of 2026-11-30 (card [GOR](../../refound/GOR_gps_only_reference_2026-11-30.md)).

**Outcome.** Pre-registered; no result yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What happens today (simulator, GPS-only, 04:42:30, tow 276150)

The network's GPS clock pivot G01 sets; the network hands the pivot to G02 and applies an S-transform to the GPS carry
(`network_events.csv`: `PIVOT handover G:G01->G02;adjacent;sts=applied;c0=-1.894956`, 31 `CLK_ANCHOR cta_decouple`
"retired clock frame", 31 `cta_disc_landed`).

What the products change (`_rap_gps0_s_6/products.txt`, each step drift-corrected: step 276120 to 276150 minus step
276090 to 276120): every GPS clock +1.8958 m in common (median of 31, spread about it at most 8.4 mm); phase biases at
most 4.9 mm (L1C) and 6.3 mm (L2W); code biases at most 0.02 mm. For each pair the E26 GPS-only user holds (G10, G12
reference, G15, G23, G24, G25, G32) the step of the between-satellite (clock + phase bias) is at most 0.068 cycle on
L1C and 0.064 on L2W. The GPS + Galileo network: +1.8976 m common, spread 8.7 mm. No step is a whole cycle: the
handover is a common clock shift and the phase-bias integer frame does not move.

What the stream signals at 276150: the E line `datum_changed` 1 with constellation G; an R line with all 31 GPS
satellites; every GPS C, P and B counter stepped. The emitter marks every channel of the constellation for a datum
change (`NetworkProductEmitter::pendingMarkChannels`), and the clock-anchor decouple marks of the same epoch
(`markSatDiscontinuity(..., kDiscChanClock)`) widen to every channel under the default satellite scope
(`network.disc_mark_scope` "sat"). A user cannot tell this from 31 genuine phase discontinuities.

What the user does: it resets every GPS ambiguity (`reset_disc`), re-inflates its code biases (`reinflate_disc`) and the
inter-system term (`reinflate_isb`); its holds go (`held_left` 6) and the float restarts (0.98 m, sigma 1.10 m).

The reset was unnecessary: the GPS + Galileo users (`_rap_arm_h_s_6`, `_rap_gusr_e26s_gege`) re-fix their GPS
satellites by 05:00 to the same between-satellite integers they held at 04:42:00 (5,014 of 5,038 and 4,428 of 4,440
pair-epochs, largest change 0.29 cycle); truth finds 0 wrong held samples in them.

## 2. Why a between-satellite differenced user can keep its holds

A step common to every satellite of a constellation cancels in each between-satellite difference; the receiver clock
(and with two constellations the inter-system term) absorbs it. The phase-bias frame is unchanged. So the held
between-satellite integers stay valid provided (1) the step is common (residual about the median far below a cycle:
8.4 mm on the simulator, 11.5 mm on 2024 day 129, against 190 mm) and (2) no satellite carries its own discontinuity in
the same epoch, or such a satellite is marked apart.

## 3. The stream (network side): scheme A

Under `network.datum_change_mark_scope` = "clock", a datum change of constellation X bumps only the clock counters of
X's C records; the E line keeps `datum_changed` and the constellation. The phase- and code-bias counters step only for
a satellite whose own biases moved (the emitter's value-jump tests and any per-satellite mark, unchanged), and a
clock-only satellite mark landing on X in the same epoch stays clock-only.

**Purity check (the stream stays safe for a user without the user key).** In the same emit, for each satellite of X
the drift-corrected clock step (step to this epoch minus the step to the previous one) is compared with the median of
X. A satellite whose residual exceeds 0.03 m, or that lacks the two previous clock records, keeps today's every-channel
mark. Bound: 0.03 m is 2.6 times the largest datum-epoch residual measured (11.5 mm, 2024 day 129; 8.4 mm simulator)
and below a quarter cycle of the shortest wavelength (0.25 x 0.1903 = 0.048 m); normal epochs have a heavy tail
(p99 30 to 61 mm, `q7_clock_dd_out.txt`), which is why the check runs only at a datum change. The clock history is not
part of the warm-resume snapshot: after a resume the first two epochs have no history and a datum change there keeps
today's marks (safe).

The scope travels in the S contract (`dmscope=clock`, written only when armed) so that a replay reader's emitter
applies the same rule, and it is fingerprinted. Counters at run end: datum changes scoped, satellites kept to the clock
channel, satellites refused by the purity check (and why). Events: one `DATUM_SCOPE` row per scoped constellation and
epoch, one per refused satellite.

## 4. The user (one key, default off)

`network.closed_loop.datum_change_keep_holds`, read only by a between-satellite differenced user (an undifferenced user
logs that the key is inert). The datum change reaches the user as a step of the clock counter of satellites of X whose
phase counter did not step (under scheme A). In the seam where the user's datum reactions live
(`RealTimeEngineSsrBreaks.cpp`, after `reactToGenerationChange`, before the per-signal handlers):

1. **Decoupling edge, check.** For every satellite of X with such a clock step: the drift-corrected step of the applied
   correction (clock c0 plus the phase bias, per signal it uses) minus the median over those satellites. Residual below
   0.03 m: kept. Otherwise its ambiguities are reset (the existing reset), counted as refused.
2. **Decoupling edge, act.** Kept satellites keep their states; the clock reaction already in place takes the common
   step (`reinflateOnClockDisc`, the receiver clock).
3. **Re-coupling edge.** For 20 epochs after the change, the existing hold release rule (`hold_release_cyc`) acts as
   before; the user counts the holds that leave in that window (re-validation releases).
4. **Counters at run end** (rt_engine and the closed-loop run-end report): datum changes met, satellites kept, refused,
   holds held at the change, holds released in the re-validation window, largest residual.

**A user without the key on a clock-scoped stream** sees only the clock counter step: `reinflateOnClockDisc` notes it
(and re-inflates the inter-system term when that option is set), the receiver clock takes the common step, and the
ambiguities are kept, with no check and no counters. Decision: the stream stays safe for such a user rather than the
network key requiring the user key, because a producer cannot know its consumers (the network serves external
real-time users). Safety rests on the network side: the purity check marks apart any satellite whose clock did not take
the common step, and the value-jump tests still mark a satellite whose phase or code bias moved. Tested below (bar 2b).

## 5. Bars and readings (registered before any run)

Bed: the E26 simulator user (`_rap_e26u_s_x`: SZZ000SIM cold at 03:00:00, 10 degrees) on a 6 h GPS-only simulator
network; it holds 6 GPS satellites when the handover lands at 04:42:30. Arms: a network arm with
`network.datum_change_mark_scope` "clock" (`_rap_dhh_s_net`), and the E26 simulator user replayed on its products with
the user key on (`_rap_dhh_s_ux`) and off (`_rap_dhh_s_u0`).

- **Bar 0, identity.** Both keys off: products and traces of the 2 h simulator arm and the 2 h day-145 arm identical to
  `gnss_processor_int1130.exe` (`scripts/nom_td_gate.py --whole`).
- **Bar 1, truth.** `brp_sim_pairfree.py`, read against the user's own `n_held`: 0 wrong held samples over 03:00 to
  06:00, in particular after 04:42:30 (`_rap_dhh_s_ux`).
- **Bar 2, holds kept.** The holds of 04:42:00 are held at 04:43:00 (kept 6, released 0); no float restart: 3D error
  from 04:42:30 to 05:30 within 1 cm of its 04:30 to 04:42 level.
  **Bar 2b (the user without the key):** `_rap_dhh_s_u0` on the same products: truth 0 wrong, holds kept.
- **Bar 3, counters.** The run-end counters show the handover (1 met, 6 kept).
- **Bar 4, key off.** User key off on the int1130-identical products: byte-identical to `_rap_e26u_s_x` (same build);
  covered with bar 0 for the network key.
- **Bar 5, negative control.** At 04:42:30 one held satellite also gets a genuine per-satellite phase step, declared by
  its own mark: the user resets that satellite only, the others stay held, truth 0 wrong. **Method:** a unit case of
  the user's reaction plus one replay on a doctored products file (`_rap_dhh_s_neg`: the clock-scoped products with one
  held satellite's L1C and L2W phase biases moved by one cycle each and their counters stepped at 276150). The event
  harness injects observation events, not product steps at a chosen epoch, so it cannot place this step. A second
  doctored replay moves one held satellite's clock by 0.10 m at 276150 without a phase mark (a non-common step the
  network's purity check would have marked): the user key refuses it (that satellite reset), truth 0 wrong.
- **Bar 6, two constellations.** The GPS + Galileo E26 simulator user (`_rap_gusr_e26s_gege` form) with both keys on a
  GPS + Galileo simulator network: its Galileo holds unchanged, its GPS holds kept through 04:42:30, truth 0 wrong.
- **Reading 7, the field.** No 2026 E26 window contains a handover, so with both keys on the field must not move: day 145
  only, the 6 h GPS-only network with the network key on and its 17 fixing starts with the user key on, against the
  E26 baseline (`_rap_e26c0_n145`, `_rap_agu3_re26c0x_145_*`). No 24 h run.

A miss stays a miss. Unit cases, then the full Debug suite (`python scripts/unit_shards.py run`), 0 failed, before any
data run. Data runs Release only, through `D:/GnssProcessorSupport/gates/run_queue/slots.py`.
