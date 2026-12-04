# DHH: the user keeps its holds through a pure datum change of the network

**STATUS**

- **id:** DHH
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered and built 2026-12-01. A pivot handover of the network's clock datum is a common
  clock step of one constellation, but the stream marked every channel of it, so a user reset every ambiguity
  of it (a GPS-only user restarted: 6 holds dropped, 0.98 m). Built, default off: the network marks a pure
  datum change on the clock channel only, after a per-satellite purity check (`network.datum_change_mark_scope`),
  and the user checks, keeps, re-validates and counts (`network.closed_loop.datum_change_keep_holds`). Bars 0 to
  6 and reading 7 met: identity with both keys off; the simulator user keeps its 5 held pairs through 04:42:30
  (error median 1.5 cm, max 5.0 cm), truth 0 wrong; the field (2026 day 145) does not move. Before arming: step A
  (rt_seam_gate, keys off) PASS; step B found no GPS pivot change within 12 h on any 2026 day and stopped as registered. Armed in the
  GPS-only lineage and ledger RECOMMEND_ON (the author's word of 2026-12-01); the lineage's new baseline equals the
  runs it replaces but for the S-line token.
- **dates in the text:** 2026-12-01 (build, results, steps A and B, the eclipse fact, arming in the GPS-only lineage, default on, the lineage's new baseline)
- **knobs / posture:** two new keys, loader defaults off: `network.datum_change_mark_scope`
  ("all" default, "clock") and `network.closed_loop.datum_change_keep_holds` (false default). 2026-12-01: armed in
  the GPS-only lineage (`cb83433`), then ledger RECOMMEND_ON by the author's word "We should enable the fix as default
  on" (`bfd3b18`): the GPS + Galileo reference files carry a documented exception until their E26 re-baselining; the
  frozen and BeiDou lineages (undifferenced user) are outside the regime.
- **code:** branch `user/datum-handover-holds-2026-12-01` from `int/2026-11-30` (`8a645bb`), worktree
  `D:/GnssProcessorSupport/worktrees/dhh`; engine `gnss_processor_dhh1201.exe`. Identity reference
  `gnss_processor_int1130.exe` (sha256[:16] 75974136344ed64e).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_dhh_*`; tools and readings in
  `D:/GnssProcessorSupport/runs_gps/_user/` (the diagnosis that led here: `REPORT_gps_user.md`,
  `DESIGN_handover_hold.md`, `q6_handover.py`).
- **source:** the managing session (`local_b007c645`), build order of 2026-12-01 02:15 in the author's absence, on the
  accepted design note; the GPS-only roadmap of 2026-11-30 (card [GOR](../../refound/GOR_gps_only_reference_2026-11-30.md)).

**Outcome.** Every registered bar is met on build `98397a9` (engine `gnss_processor_dhh1201.exe`). With both
keys off the engine is identical to `int1130` (2 h simulator and day-145 arms). On the simulator the clock-scoped
stream lets the E26 user keep its holds through the 04:42:30 handover (5 held pairs kept, no restart, truth 0
wrong), with or without the user key; a genuine per-satellite phase step is still reset alone, and an undeclared
clock step is refused by the user key. The GPS + Galileo user keeps 9 of 9 holds (3 on the baseline). On 2026
day 145 the products and the 17 starts are unchanged. The real-time seam gate passes with the keys off. The field
check at a GPS pivot change could not be made: no 2026 day changes its GPS pivot within 12 h. Nothing armed.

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


---

## 2026-12-01: results

Build `98397a9` (code; the card `85c41fb`), Release engine `gnss_processor_dhh1201.exe` (sha256[:16] 1f3fa059244f9b6f,
`D:/GnssProcessorSupport/gates/exe/x64-Release/`). Every run through `slots.py` at priority 4, every exit 0. Tools and
readings: `D:/GnssProcessorSupport/runs_gps/_user/dhh_tools/` (arm makers `make_dhh.py`, `make_dhh_c0.py`, the doctored
products `doctor_products.py`, graders `grade_dhh.py`, `grade_ge.py`) and `_user/dhh_logs/` (build, suite, bar outputs).

**Tests.** 19 new cases (`tests/test_datum_change_hold.cpp`: suites DatumChangeMarkScope, DatumHoldDecision); the
stream-legend test arms the new token. Full Debug suite in the worktree (`unit_shards.py run --shards 2`): 5,239 cases in
719 suites, 5,145 passed, 94 skipped, 0 failed (1,311 s; `dhh_logs/suite1/summary.txt`). `nom_epoch_lint.py` and
`nom_n4_verify.py --whole` pass; `docs_record.py verify` passes. `rt_seam_gate.ps1` was not run: the new seam's arming
gate is its first statement, so with the key off it returns before any read or write, and bars 0 and 4 show the
built-in and the replayed user byte-identical.

**Bar 0, identity: met.** Both keys off, `nom_td_gate.py --whole`: the 2 h simulator arm (`_rap_dhh_id_s_k` on int1130
against `_rap_dhh_id_s_n` on dhh1201) and the 2 h day-145 arm (`_rap_dhh_id_n145_{k,n}`) RESULT IDENTICAL (products
45,438 lines on the simulator, every logs CSV, manifest, stdout, rt_engine.log, exit code; `dhh_logs/bar0_{s,n145}.txt`).
The legend declares `dmscope=clock` only on a stream whose contract arms it, which keeps an off stream byte-identical.

**The clock-scoped simulator network** (`_rap_dhh_s_net`, the E26 simulator network with
`network.datum_change_mark_scope` "clock"): run end "events 1, clock_only 31 (max residual 0.0084 m), kept on every
channel 0"; ring-fix truth audit 215,987 held link-epochs right, 0 wrong, decisions 0 wrong (the baseline's figures).

**Bars 1 to 5** (`grade_dhh.py`, `dhh_logs/grade_sim.txt`; the E26 simulator user, SZZ000SIM cold at 03:00:00):

| run | held pairs 04:42:00 / 04:42:30 (left) / 04:43:00 | 3D error 04:30-04:42 median; 04:42:30-05:30 median, max | events at 04:42:30 | truth (pair-free) |
|---|---|---|---|---|
| `_rap_e26u_s_x` (baseline, int1123k) | 5 / 0 (6) / 0 | 0.015; 0.097, 0.976 m | reset_disc, reinflate_disc, reinflate_isb on 8 | 0 wrong |
| `_rap_dhh_s_ux` (both keys) | 5 / 5 (0) / 5 | 0.015; 0.015, 0.050 m | reinflate_disc, reinflate_isb on 8 | 0 wrong (1,862 right of 1,876) |
| `_rap_dhh_s_u0` (network key only) | 5 / 5 (0) / 5 | identical to ux | identical | 0 wrong |
| `_rap_dhh_s_neg1` (G24 phase +1 cycle, own mark) | 5 / 4 (1) / 4 | 0.015; 0.014, 0.045 m | reset_disc on G24 alone | see below |
| `_rap_dhh_s_neg2` (G24 clock +0.10 m, no mark) | 5 / 4 (1) / 4 | 0.015; 0.019, 0.045 m | dhh_refused on G24 alone | 0 wrong |
| `_rap_dhh_s_neg2_u0` (the same, user key off) | 5 / 5 (0) / 5 | 0.015; 0.071, 0.100 m | none on G24 | 0 wrong |

- **Bar 1: met.** `_rap_dhh_s_ux`: 0 wrong held samples over 03:00 to 06:00 (14 in the tool's middle band, as 18 in
  the baseline).
- **Bar 2: met.** The held set of 04:42:00 (G10, G15, G23, G24, G25, G32 against the reference G12) is held at 04:43:00,
  none released; the holds last to 05:59:30 (baseline: to 04:42:00). 3D error from 04:42:30 to 05:30: median 1.5 cm,
  equal to the 04:30 to 04:42 median (1.5 cm); maximum 5.0 cm against 4.0 cm before.
  **Bar 2b: met.** The user without the key (`_rap_dhh_s_u0`) keeps the same holds; its two trace files are
  byte-identical to `_rap_dhh_s_ux`; truth 0 wrong.
- **Bar 3: met, with the counters' units stated.** Run end of `_rap_dhh_s_ux`: "changes met 1; satellites kept 8 /
  refused 0; max residual kept 0.0130 m; holds at change 5; released in the re-validation window 1; held at window end
  5". The counter counts the 8 satellites of the step (the 6 held, the reference G12 and the unheld G29) and the held
  pairs (5 = the 6 held satellites against the reference), which is the registered "1 met, 6 kept". The one window
  release is a hold that joined at 04:50:30 and left at 04:51:30 (pairs 5, 6, 5), not one of the kept holds.
- **Bar 4: met.** User key off on the int1130-identical products (`_rap_dhh_s_k0`): `closed_loop_trace.csv` and
  `closed_loop_sat_trace.csv` byte-identical to `_rap_e26u_s_x`. With the user key on, on the every-channel stream
  (`_rap_dhh_s_kx`): byte-identical to `_rap_dhh_s_k0`, counters "changes met 0" (inert, as designed: every phase
  counter stepped).
- **Bar 5: met, by a unit case and doctored replays.** Unit cases `DatumHoldDecision.ASatelliteWithItsOwnStepIsRefusedAlone`
  and `DatumChangeMarkScope.AClockOnlyMarkStaysClockOnlyAndAPhaseJumpIsStillDeclared`. Replay `_rap_dhh_s_neg1`
  (products of `_rap_dhh_s_net` with G24's L1C and L2W phase biases moved by one cycle each and their counters stepped
  from 04:42:30 on): G24 alone is reset (`reset_disc` on G24, the other 7 only `reinflate_*`), the other holds stay.
  The truth tool lists 92 samples of G24, all before 04:42:00, all with step +1: the planted cycle. It takes each
  pair's mode over the run, and after the change G24 is re-fixed one cycle away in the doctored products' frame by
  construction; no other satellite is listed, so 0 wrong in the doctored frame. Replay `_rap_dhh_s_neg2` (G24's clock
  +0.10 m from 04:42:30 on, no mark: the non-common step the network's purity check would have marked): the user key
  refuses G24 (over_bound) and resets it, keeps the other 7; truth 0 wrong. Its remaining holds end at 05:32:30 (2
  released, pair_frac refusing afterwards, with G24 carrying an uncorrected 0.53-cycle step); not analysed. With the
  user key off (`_rap_dhh_s_neg2_u0`) G24 stays held on the undeclared step and the error moves into the position:
  median 7.1 cm, max 10.0 cm after 04:42:30 (truth 0 wrong: the integers did not change). This is the case the
  network's purity check exists to prevent for a user without the key.

**Bar 6, two constellations: met** (`grade_ge.py`, `dhh_logs/grade_ge.txt`). The clock-scoped GPS + Galileo simulator
network (`_rap_dhh_ge_net`): "events 2 (Galileo 03:20:30, GPS 04:42:30), clock_only 55 (max residual 0.0087 m), kept on
every channel 0"; truth audit 406,385 right, 0 wrong (the baseline's). The GPS + Galileo E26 simulator user with both
keys (`_rap_dhh_ge_ux`): held pairs 9 at 04:42:00, 9 at 04:42:30 (0 left), 9 at 04:43:00, against 9, 3 (7 left), 3 on
the baseline network (`_rap_gusr_e26s_gege`); 3D error in the next 30 minutes at most 3.2 cm; its first hold comes after
the Galileo handover (no hold at 03:20:30); run end "changes met 2; satellites kept 15 / refused 0; max residual 0.0131
m"; truth 0 wrong. The tool counts 1,214 held samples against 4,562 on the baseline: its held rule reads the variances,
which take another form when holds are kept; not examined further. Without the user key (`_rap_dhh_ge_u0`): the same
holds, truth 0 wrong.

**Reading 7, the field (2026 day 145): the field does not move.**
- Same build: the 6 h network with the network key on (`_rap_dhh_n145_on`) against keys off (`_rap_dhh_n145_off`):
  159,781 product lines, 2 different (the S line's `dmscope=clock` and its legend line); of 38 logs CSV, 3 differ in
  their wall-time columns only (`network_datum_graph.csv`, `network_run_summary.csv`, `network_service_health.csv`);
  run end "events 0" (no datum change in the window). The 17 fixing starts with the user key on (`_rap_dhh_145x1_*`)
  against keys off (`_rap_dhh_145x0_*`): 34 of 34 trace files byte-identical; every run end "changes met 0".
- Against the E26 baseline itself: these arms took the E26 base file (`network.ring_fix.max_decisions_per_epoch` 12)
  while the E26 baseline network `_rap_e26c0_n145` carries 0 (card GOR step 8b), so the check was repeated on the
  baseline's own arm plus the network key (`_rap_dhh_c0n145`, dhh1201): products identical to `_rap_e26c0_n145`
  (int1123k) apart from the S line and its legend; the 17 starts with the user key (`_rap_dhh_c0x_*`) byte-identical to
  `_rap_agu3_re26c0x_145_*` (34 of 34 trace files).

Every registered bar is met. Nothing is armed in a generated file; the arming of either key is the author's decision.


---

## 2026-12-01: steps A and B before arming (order of the managing session, 03:35; step B registered before its runs)

The managing session accepted the build and decided, as the manager's decision, to arm both keys in the GPS-only
lineage only after two steps pass; the arming itself is done on the integration branch by the integration session.

### Step A, the real-time seam gate (keys off): PASS

`scripts/rt_seam_gate.ps1` in a scratch root (`D:/GnssProcessorSupport/worktrees/dhh_rtseam`: a copy of `config/`
with `files.internal_data_root` set to `C:/GnssProcessor/data` in `sbf_replay.json`, because the worktree build bakes
the worktree as its project root; a git repository that excludes everything), label `pre` on
`gnss_processor_int1130.exe` and `post` on `gnss_processor_dhh1201.exe`, then `scripts/rt_seam_compare.py pre post`:
`cl`, `sbf`, `sbf_bssd`, `sbf_te` PASS, OVERALL PASS (every arm exit 0; sbf arms 76 real-time epochs, cl 116
closed-loop epochs; `runs_gps/_user/dhh_logs/rtseam_compare.txt`). The four arms do not drive the new reaction (keys
off; the sbf arms carry no correction stream and the cl arm no datum change): the unit cases stand for it.

### Step B, the field check: registration

**Finding the day.** No E26 window (03:00 to 06:00) holds a GPS pivot change, and none of the five 6 h networks
(`_rap_e26c0_n143` to `_n147`) has a `PIVOT handover` row; the pivot is G01 on every day (S line). On the simulator G01
left the network solution at 04:42:30 when its tracking fell below 4 stations; on the 2026 network G01 stays above 15
degrees at 5 or more of the 55 stations all day (`dhh_tools/pivot_departure.py`, SP3 orbits), so the change, if any,
comes from tracking and cannot be predicted from geometry. Procedure, fixed now: the control network of each day 143
to 147 is run for 12 h from 00:00 (`_rap_dhh_fc_n<doy>`: the E26 baseline arm `_rap_e26c0_n<doy>/arm.json`, which is
the GPS-only lineage file with the day keys and `network.ring_fix.max_decisions_per_epoch` 0, "no cap", with
`--hours 12`, 4 threads, key off). Its `network_events.csv` gives the GPS `PIVOT handover` rows; the day whose first
GPS change after 04:30 comes soonest is chosen, and its clock-scoped twin (`_rap_dhh_fk_n<doy>`: the same arm plus
`network.datum_change_mark_scope` "clock", same length) is run. If no day has a GPS change between 04:30 and 12:00,
the step stops there and is reported (no 24 h run without a further order).

**Users.** The 17 E26 receivers, cold 150 minutes before the change to 60 minutes after it (`network.start_offset_hours`
= (change - 9,015 s) / 3,600, the half-epoch back-off kept; `processing.max_duration_s` and `network.max_duration_s`
12,600), the E26 user template otherwise (10 degrees, the station keys of `_rap_agu3_re26c0x_<doy>_<site>`), with the
logging switches of E26 addendum 1 (the hold check reads them). Four sets: on the control stream, fixing with the user
key off (`_rap_dhh_cx_<doy>_<site>`) and never fixing (`_rap_dhh_cf_...`); on the clock-scoped stream, fixing with the
user key on (`_rap_dhh_kx_...`) and never fixing with the user key on (`_rap_dhh_kf_...`).

**Bars, fixed by the order** (time 0 = the change epoch):
- **f1:** the two network runs equal in every trace and in the products apart from the marks (P, B, C discontinuity
  counters and R lines) and the S-line token.
- **f2:** run-end counters of the keys-on fixing users: changes met 1 or more in every start; satellites kept above 0
  in every start that holds a pair at the change; the largest residual about the median reported against 0.03 m.
- **f3:** every pair kept through the change equals, free of a common shift, the integer the control user holds once
  it has fixed that pair again (no pair a whole cycle apart); pairs the control never fixes again are counted, not
  failed. Read from `closed_loop_sat_trace.csv` (`amb_m` / wavelength, pair differences, held rule of `q6_handover.py`).
- **f4:** per start holding a pair at the change: 3D median of minutes 0 to 30 after the change not above the median of
  the 15 minutes before by more than 1 cm, and not above the control's median of minutes 0 to 30.
- **f5:** holds released in the 20-epoch re-validation window: count and cases listed (read, not failed).
- **f6:** starts with no hold at the change: minutes 0 to 30 median not worse than the control's by more than 0.5 cm.
- **f7:** hold-check flags (the poster's float checker, `worktrees/graders/scripts/grading/users.py`, fixing against
  the same stream's never-fixing user, pair G L1C/L2W) of the keys-on starts not above the control's.


### Step B, results: no GPS pivot change on any 2026 day within 12 h; the step stops as registered

The five 12 h control networks (`_rap_dhh_fc_n143` to `_n147`, dhh1201, keys off, the E26 baseline arm with
`--hours 12`): every run exit 0, 1,440 of 1,440 epochs emitted; `network_events.csv` has no `PIVOT` row on any day;
`products.txt` has no epoch with `datum_changed` 1 and one S line each. G01 stays the GPS clock pivot from 00:00 to
12:00 on all five days. Its tracking does fall low (`network_station_residuals.csv`: as few as 3 stations, day 143 at
08:30:30 and day 147 at 08:39:30; 4 on day 145 at 08:20:30), without leaving the network, so the simulator's departure
at 04:42:30 is not explained by the station count alone (the rule that removed G01 there is not determined).

As registered, no clock-scoped twin and no user starts were run (the choice of a day needs a GPS change between 04:30
and 12:00), and no 24 h run was started without a further order. Bars f1 to f7 are therefore not read; the field
evidence of card DHH stays reading 7 (no datum change in the E26 window: products and starts unchanged with both keys
on). A field check of the reaction itself needs a window that holds a GPS pivot change: a 24 h network of a 2026 day
(none of the five changes in its first 12 h), or another day or network whose pivot leaves.

**Readers of the products file checked against the S-line token `dmscope=clock`.**
- The replay driver (`ApplicationConsumerReplay` through `NetworkProductReader`): parses the token
  (`SbasisContract::datum_mark_clock_scope`), compares it in `checkContract` and sets the replay emitter's rule
  (`makeReplayEmitter`); unit case `DatumChangeMarkScope.ContractTokenRoundTripsAndOffIsByteIdentical`. With
  `network.serialize_disc_counters` (armed in the goldens) the replay takes the file's counters, so its consumer sees
  the producer's marks exactly; without serialized counters an R-line satellite is re-marked on every channel (the
  R record carries no channel set, the gap `discscope=` already has).
- `scripts/splice_wire.py`: copies header and epoch blocks verbatim and parses only the E and H tags; the token passes
  through untouched. Its own rule applies: check the two S lines before reading a splice across a config change (a
  clock-scoped wire spliced to an unscoped one differs in the S line and in the marks at a datum change).
- netview (`scripts/netview/nv_read.py` `read_products`): keeps the S fields as a list and reads only the C, B and P
  values; `nv_build.build_products` does not read the S fields; unaffected.
- Graders: the poster's start graders (`pf_grade.py`, `grade_warm.py`, `users.py`) and the census graders read
  `closed_loop_trace.csv`, `closed_loop_sat_trace.csv` and `state_trace.csv`, not the products file. Product-file
  scripts that compare S lines (`scripts/clock_level/pcmp.py` sets them apart; `ident2h.py` skips them) see one more
  token; none parses the trailing tokens positionally.

**An undifferenced user on a clock-only mark** (read from the code, not run): `reinflateOnClockDisc` notes the clock
counter step (`reinflate_isb` with `estimation.clock_disc_isb_reinflate_std` > 0, else `reinflate_isb_skipped`) and
re-inflates the inter-system terms on a GPS step; `resetOnPhaseBiasDisc` and `reinflateOnCodeBiasDisc` see no counter
step and do nothing; `reactToDatumChange_` with the user key logs once that it is inert and returns. Its undifferenced
ambiguities are kept; the common clock step enters every satellite's corrected phase and code alike and goes into the
receiver clock, which the code comments describe as estimated afresh each epoch. Whether a configuration with a
tightly constrained receiver clock would resist the step is not determined (not run).


### 2026-12-01: what removed G01 on the simulator (fact from the managing session)

The managing session (04:55) relays a fact from the GPS reference session's runs: with the eclipse exclusion off
(`_rap_ecl0_s`, `processing.exclude_eclipsing_satellites` false) the simulator network has no `PIVOT` event at all, so
the change at 04:42:30 is the eclipse rule dropping the pivot satellite G01 as it enters the Earth's shadow; on the
2026 field days the pivot does not cross the shadow. This answers the open question of step B. The keys are to be armed
in the GPS-only lineage on the simulator's evidence, by the integration session. **To do:** the field reaction stays
unexercised until a day on which the GPS pivot crosses the shadow inside a user window.

### 2026-12-01: the user side of the shadow (integration session, at the merge into int/2026-12-01)

The eclipse rule that moves the simulator's pivot has its user-side reading in card
[ECU](ECU-ECLIPSE-USER-READING.md) (GPS-only, E26, 2026 days 144, 146, 147): with the exclusion off the shadow
satellites' products are smooth and unmarked through the shadow, and the user's losses are its own gate decisions or
its own use of a satellite inside the shadow. A day on which the GPS pivot crosses the shadow inside a user window is
the field case this card's to-do names.

## 2026-12-01: armed in the GPS-only lineage, default on by the author's word, and the lineage's new baseline (integration session, round-6 order part A and task A2)

**Arming (part A, the managing session's decision 14 under the owner's absence grant).** On `int/2026-12-01`
(worktree `D:/GnssProcessorSupport/worktrees/int1201`): the docs-only tip of this card's branch merged (`3257076`; the
order named a commit 6eef6a3 that is not an object of the repository; the merge adds the paragraph above citing card
ECU, without which `docs_record.py verify` fails on a reference card no active file cites), then commit `cb83433`:
both ledger rows RECOMMEND_SCOPED in the GPS-only lineage with the note armed / verified by / to do, one posture-table
row per key (the loader's tally and `config_posture_check.py --verify-loader` agree), both keys pinned in
`golden_field_gps_refound` and `golden_sim_gps_refound` (the five 2026 day files follow). Regenerated: the seven
GPS-only files change in exactly these two keys; every other generated file changes in its header only (date, base
and ledger checksums), no key (`runs_gps/_tools_gsr/out/arm1201_lineage_check.txt`). Engine `gnss_processor_int1201b.exe`
(sha256 e92e4c17e43de89b37a190e8a82e64bb2d5043bd4c57d4e7933223ce7bfca791); the Debug tests of the posture, golden,
ledger, config dump and the two keys' suites 179 passed, 2 skipped.

**Default on (task A2).** The author, 2026-12-01: "Nice catch on the handover bug. We should enable the fix as
default on." Read by the managing session as armed in the reference lineages through the ledger and the generator,
loader defaults off. Commit `bfd3b18`: both rows RECOMMEND_ON, regime the closed-loop differenced user with the clock
disc channel (the frozen lineages `golden_{field,sim}_rf0hv18` and the BeiDou lineage run the undifferenced user and
are outside it, unchanged); both posture rows on the ON tier; a documented manifest exception in `golden_field_refound`
and `golden_sim_refound` naming the author's word and their E26 re-baselining. Regenerated: no key of any generated
file changes; every file differs in its header only. Engine `gnss_processor_int1201c.exe` (sha256
a9e87a42eb3f210ee25b8fc229e1c18aec6d12662ca31b5240872a2d01883d32), the same tests passing. The sentence for CLAUDE.md's
posture paragraph is prepared for the managing session (shared notes, `int1201_claude_md_sentence_2026-12-01.md`); it
reaches main only with a merge on the author's word.

**The lineage's new baseline (part A step 4), engine `int1201b`, 6 h, 4 threads, through the run gate.**
- Simulator `_rap_gps1_s_6` (the regenerated `golden_sim_gps_refound`, nothing set): products, every trace and the run
  manifest identical to `_rap_gsr_sum_s_6` (the same keys plus the sign release at 0.10, engine `int1201`, which acts
  nowhere on this bed); the logs differ in the posture tally (SCOPED 66/69 against 64/67, the two new rows) and the
  release's own lines (`_tools_gsr/out/gps1_s_vs_sum.txt`). Truth audit 216,000 held link-epochs right, 0 wrong;
  built-in user hours 1 to 6 88.2 14.5 12.7 4.2 3.0 2.5 cm.
- Its E26 starts `_rap_gps1ul_s_{x,f}` (03:00:00): every trace identical to `_rap_gsr_sumul_s_{x,f}`; the logs differ
  in the product path and the posture tally (`out/gps1ul_{x,f}.txt`). Fixing start settled 2.07 cm, to 10 cm 70.0
  min, to 5 cm 78.5 min, 5 held pairs kept through 04:42:30, truth 1,862 right / 0 wrong; never-fixing start 3.48 cm.
- Day 145 `_rap_gps1_n145`: every trace identical to `_rap_e26c0_n145`; products differ in two lines, the S line's
  `dmscope=clock` token and the products file's format comment; the logs add the two keys' lines, their run-end
  counters (events 0; changes met 0) and the time-window table's two source cells of card RFT
  (`out/gps1_n145_vs_e26c0.txt`).

Equal as expected on both beds. **Baseline of the GPS-only lineage from 2026-12-01:** `_rap_gps1_s_6` with
`_rap_gps1ul_s_{x,f}`, and on the field the E26 arms `_rap_e26c0_n143..n147` with their users (equal to the lineage
but for the S-line token: day 145 here, and the five days of card HLA2's attribution arms).

## 2026-12-03: a stale replay base showed the event again; the arm maker's guard (integration session)

The 24 simulator user arms of dense's jump test made on 2026-12-03 (`_rap_gfu_*`, `_rap_gfu2_*`, `_rap_gfu8_*`, 19:43 to
22:10) replayed `_rap_gps0_s_6`, the network of section 1 made before this card's fix was armed, and showed its event at
04:42:30 (n_held 5 to 0, 3D error 0.7 to 96.5 cm in `_rap_gfu_snull_0`). Across `runs_gps`, 48 of the 58 user arms on
`_rap_gps0_s_6` lose every hold there and none of the arms on a network with `network.datum_change_mark_scope` "clock"
does (tools and their outputs: `D:/GnssProcessorSupport/gates/pivot_0442/`).
Guard: commit b3ebedd on `tools/replay-base-guard-2026-12-03` (from int 9580e4b): `scripts/rapid_arm.py make` refuses a
replay arm whose base network run departs from its lineage's reference file on a ledger-armed key, printing the keys
(`--allow-base-departure` to mean it); a replay of `_rap_gps0_s_6` is refused on this card's scope key and two others.
