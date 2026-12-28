# GCB part 2: the trace of the GPS + BeiDou user and stage 4 (card GCB from 2026-11-23)

**STATUS**

- **id:** GCB-part2
- **topic:** network-vehicle
- **status:** open
- **summary:** Card GCB continued from [part 1](GCB-GPS-BEIDOU-REFERENCE.md) (split by rule 4 as part 1 approached 60 KB). Part 1 holds the question, step 0, the plan with its readings (section 3, stage 4's readings R4.1 to R4.6 included) and the results of stages 1, 2, 3 and 5. This part holds the trace the managing session ordered before stage 4, a side reading on the clock pivot handover, the results of stage 4, why its user holds no BeiDou pair, the second fixture seed, the pairs that refuse the user's fix, a design note on fixing per constellation and stage 6 (2026-11-23), and later stages.
- **dates:** 2026-11-23.
- **code:** branch `net/gps-beidou-2026-11-22`; stage 4's keys in `4de24c4` (`network.ring_fix.nn_families`, `network.inject.events[].delta2_cycles`, receiver centring per family).
- **run dirs:** `D:/GnssProcessorSupport/runs_bds/` (`RAPID_RUNS_ROOT`): the replays `_rap_gcb3r_*`, stage 4 `_rap_gcb4_*`. Tools and grades: `D:/GnssProcessorSupport/gates/gps_beidou/`.
- **source:** [part 1](GCB-GPS-BEIDOU-REFERENCE.md); the managing session's word of 2026-11-23 on stage 4 ("compile now, run after one trace").

**Outcome.** Open. On the simulator, BeiDou B1I/B3I is held with 0 wrong on two fixture seeds, and under the user coverage rule the user's BeiDou holds are right. The user's limit is the full-set fix: one low BeiDou pair off the integer refuses the whole set, GPS included (a note proposes fixing per constellation; nothing built). On the observed days of 2024, G+C misses R6.2, R6.3 and R6.4. On day 129, leaving BDS-2 out (31 % of the BeiDou code rows) closes the gap: BDS-3 is held at 79 to 80 %, and the user is within +10 mm of G+E from hour 3.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-11-23: the trace of the GPS + BeiDou user before stage 4

The managing session's order: before stage 4, trace why the built-in user of `_rap_gcb3_s_gc_6` is +120.5, +92.2,
+88.6, +16.6, +124.7, +27.1 mm worse than the control `_rap_gcb3_s_ge_6` by hour; first by analysis, then at most
three light replays, and say which it is: BeiDou rows the user cannot yet use at phase weight because the network
holds no BeiDou integers, too few pairs for a full-set fix, or a fault in what the network emits for BeiDou.

**1. The user's rows.** The user's per-satellite trace (`closed_loop_sat_trace.csv`) carries no residual columns in
this posture (the innovation and residual fields are empty), but it carries the user's reaction to each record. Of
10,352 BeiDou satellite-signal rows, 10,322 carry `ev_pb = reset_disc`: the user restarts every BeiDou phase key at
almost every epoch (by hour: 1,536, 1,580, 1,532, 1,620, 1,904, 2,150 resets in 1,550, 1,582, 1,534, 1,626, 1,906,
2,154 rows). GPS resets fall from 1,772 in hour 1 to 4 in hour 6, as in the control (1,738 to 4); Galileo in the
control resets 1,148 times in hour 1 and 0 to 100 times an hour after it.

**The cause of the restarts is a declared rule, not a fault.** On the wire every BeiDou phase bias carries
`signal_integer` 0 and a discontinuity counter that rises by one at every emission (C24 L2I: 300, 301, 302, ...),
while the bias itself moves by millimetres (2.2018, 2.2029, 2.1977 m). The emitter steps the counter of a phase signal
that belongs to no family of `network.ring_fix.pairs` at every emission
(`network.ring_fix.unsettled_steps_unheld`, RECOMMEND_SCOPED, armed in the reference file; card NRF part 8: "the user
restarts such a key at every epoch instead of following a level that moves under constant counters"). In stage 3 no
BeiDou pair is configured, so BeiDou phase reaches the user as a fresh ambiguity at every epoch and only BeiDou code
carries information across epochs. The BeiDou satellite clocks are within 0.0225 m RMS of truth by hour 6 (part 1,
R3.3); the BeiDou code-bias and clock records show no event at the user in any hour (the code-bias and clock events of
the run are all GPS).

**Hour 5.** At 4.192 h (TOW 276150) the GPS clock pivot hands over from G01 to G02: the network steps every GPS
clock, code-bias and phase-bias counter, and the user re-inflates its system time offset and resets all 16 GPS
signal rows. In the control the user's 3D sigma stays at 0.034 m through that epoch (Galileo phase, held and
continuous, carries the position; error 0.005 m). In the GPS + BeiDou run nothing carries phase across it: the sigma
goes from 0.035 to 0.813 m and the user re-converges (0.147 m median in hour 5). It is the only sigma jump of that
kind in either run (a search for any epoch where the sigma grows 2.5 times and passes 0.1 m). Hours 2 and 3 are slow
convergence, not resets: median sigma 0.442 and 0.104 m against 0.065 and 0.030 m in the control.

**2. Why the user never fixes.** Gate outcomes in hours 2 to 6 (600 epochs): GPS + BeiDou: position-sigma gate 505,
pair fraction 55, ratio above the bound 30, no candidates 8, fixed 2; control: ratio above the bound 354, pair
fraction 115, position-sigma gate 88, fixed 22, ratio below 21. The refusing gate is the position-sigma gate
(`estimation.ambiguity_resolution.max_position_sigma_m` 0.05 m): with GPS phase alone the user's sigma stays at 0.05
to 0.08 m from hour 3, while the control's is 0.024 to 0.034 m. The 3 to 5 pairs (control 6 to 9) follow from the
same cause: pairs form on settled signals, and BeiDou has none.

**3. Two replays** (consumer replay of `_rap_gcb3_s_gc_6/products.txt`, engine gcb1, ticket
`tools/ticket_replay_gc.py`; the replay starts at TOW 262890, 30 min after the built-in user):

| hour | built-in user (GPS + BeiDou) | replay as built | replay GPS-only |
| --- | --- | --- | --- |
| 3 | 0.1225 m | 0.1219 m | 0.1323 m |
| 4 | 0.0443 m | 0.0442 m | 0.0454 m |
| 5 | 0.1471 m | 0.1479 m | 0.1378 m |
| 6 | 0.0432 m | 0.0440 m | 0.0417 m |

The replay as built follows the built-in user within 1 mm from hour 3. The GPS-only user is within 1 cm of the GPS +
BeiDou user from hour 3, with the same hour-5 re-convergence; BeiDou code helps early (hour 2: 0.197 against 0.285 m)
and pulls nothing. The other two replays the order allowed were not needed: leaving BeiDou phase out is what the
restarts already do, and a never-fixing user is what the user already is.

**Answer: the first case.** The network holds no BeiDou integers in stage 3, so by its declared rule it restarts BeiDou
phase at the user every epoch; the GPS + BeiDou user is a GPS-only float user, slower to converge than one with a
second held constellation, kept above the position-sigma gate and re-converging at the GPS pivot handover. It is not a
fault of what the network emits for BeiDou (smooth biases, clocks within 2.3 cm of truth, no BeiDou code pull), and not
a pair setting. Stage 4 makes B1I/B3I a held pair, so BeiDou phase becomes continuous at the user; R4.3 (the user within
+10 mm of the control from hour 3) is the right test of it. Stage 4 runs on the managing session's word (build ticket
4: the keys-off identity on both reference files first).

## 2026-11-23: side reading, the clock pivot handover in the reference setup (analysis only)

Ordered by the managing session from the runs above; it concerns the reference setup, not BeiDou, and proposes no fix.
Tool: `gates/gps_beidou/tools/pivot_handover.py` (clock minus phase bias on L1C, the per-epoch change split into the
median over the constellation's satellites and each satellite's remainder).

1. The control `gcb3_s_ge_6` at TOW 276150 (4.192 h; GPS clock pivot G01 to G02; the E record carries
   `datum_changed` 1 for G): every GPS counter steps (31 clocks, 62 code biases, 62 phase biases), no Galileo counter.
   Clock change +1.8979 m common, remainder 3.4 mm RMS (max 9.1 mm); L1C phase bias -0.9 mm common, remainder 1.4 mm
   RMS (as at any epoch); clock minus phase bias +1.8986 m common, remainder 3.0 mm RMS (max 6.6 mm), against 0.6 mm
   (max 1.3 mm) at the epoch before and 1.7 mm (max 3.4 mm) at the epoch after.
2. The control's user restarts all 16 GPS rows at that epoch. Held pairs: 9 before, 3 at the epoch, 5 at +7.5 min, 8
   at +15 min. GPS rows at the hold variance: 190 to 316 per 15 min from 3 h 15 min to the handover, none after it to
   the end of the run (1.8 h); Galileo rows reach the hold variance from 5 h. 3D median over the 15 min before and
   after: 0.0152 and 0.0285 m, largest 0.045 m.
3. The adopted 6 h baselines `runs_irm/_rap_a22h_{f129,f130,f132,s}_6` hold 7 handovers, at most one per
   constellation per run: GPS 4 (day 129 at 4.71 h, day 130 at 4.65 h, day 132 at 3.21 h, sim at 4.19 h; common
   shift 1.69 to 1.90 m), Galileo 3 (day 129 at 3.34 h, day 132 at 1.75 h, sim at 2.83 h; common 0.03 to 0.08 m).
   Remainders 2.2 to 3.8 mm RMS (max 5.5 to 11.8 mm), against 0.5 to 1.1 mm RMS at the epoch before.

Reading: the remainders are 3 to 6 times the epoch-to-epoch scatter and 1/16 to 1/50 of an L1 cycle, below the user's
0.25-cycle hold release; each mark restarts every user's holds on that constellation for a change common to within a
few millimetres.

## 2026-11-23: stage 4 results (B1I/B3I as a held pair; R4.1 to R4.6 and R5.2)

Build ticket 4 (`gates/gps_beidou/tools/ticket_build4.ps1`, then `ticket_gcb4_post.py`): Release engine at `8cc3d9b`,
copy `gates/gps_beidou/exe/gcb4/x64-Release/gnss_processor_gcb4.exe`, sha256
ffba689cc2f41e222cb2ef57635a611558cfc3e0b666871fedd067cdccc697d9. Runs in `D:/GnssProcessorSupport/runs_bds/`, every
one exit 0 with every epoch emitted. Grades: `gates/gps_beidou/grades/stage4_gcb4.txt` (all readings),
`stage3_gcb4_s_gc_6.txt` (the stage-3 grader on the stage-4 pair) and `r53_gcb4_s_gc_6t.txt` (R5.2).

**Keys off.** The new engine with `network.ring_fix.nn_families` empty and no `delta2_cycles` equals build 1's engine
on the reference sim file and the reference field file, 2 h (`_rap_gcb4_{s,f}_off_2` against
`_rap_gcb5_{s,f}_off_2_n`, `nom_td_gate.py --whole`: products, every trace and the whole logs identical).

**Arm and control.** `_rap_gcb4_s_gc_6`: stage 3 plus `network.ring_fix.pairs` with `"C:L2I/L6I"`,
`form_configured_pairs` true, `network.disc_step_class_pairs` with `"C:L2I/L6I"` and `network.ring_fix.nn_families`
= ["C:L2I/L6I"]. Control `_rap_gcb4_s_ge_6`, the GE reference sim file on the same engine (its user equals stage 3's
control by hour).

- **R4.1 pass.** BeiDou held link-epochs 317,650 right, 0 wrong; decisions 1,018 right, 0 wrong. GPS 223,811 right,
  0 wrong; decisions 943 right, 0 wrong.
- **R4.2 pass.** BeiDou held share by hour 1 to 6: 30.9, 92.4, 94.3, 94.8, 94.7, 94.1 %. GPS 21.7, 85.7, 90.8, 92.0,
  91.4, 89.8 %, against the control worst +0.00 and mean +0.14 points from hour 3.
- **R4.3 fails at hour 3, passes in hours 4 to 6.** SZZ000SIM 3D median by hour, arm against control: 0.7455 and
  0.6839, 0.1605 and 0.0973, 0.0568 and 0.0339 (+22.9 mm), 0.0221 and 0.0278 (-5.6 mm), 0.0299 and 0.0224 (+7.5 mm),
  0.0145 and 0.0161 m (-1.6 mm). BeiDou satellites fixed at the user: 0 (no BeiDou row of `closed_loop_sat_trace.csv`
  at an ambiguity variance of 1e-6 or less in the run; the hold variance is 1e-7). The user's held pairs, median by
  hour: 0, 0, 0, 4, 4, 4 against 0, 0, 0, 8, 8, 8 in the control; fixed epochs 0, 0, 0, 3, 6, 2 against 0, 0, 4, 7, 7,
  4. Hour 3's gate outcomes: arm ratio below the bound 108, pair fraction 12; control pair fraction 99, ratio above the
  bound 17, fixed 4. The GPS rows at the hold variance from hour 5 are the same in number in both runs (234 at 1e-8, 46 at
  1e-7).
- **R4.4 pass.** BeiDou family counters: 377,890 chord link-epochs considered, 1,018 decisions, 317,650 held
  link-epochs, 69,840 chain edges per band, 5,656 unsettled steps and 76 at the settling.
- **R4.5 pass.** The near-null monitor read 267,383 held BeiDou chord-epochs with a signature (the arm has no Galileo
  and GPS is not listed), 0 at a whole step, on 0 chords; with 0 wrong holds in the audit, 0 false alarms and 0
  misses. For scale, the control's Galileo E1/E5a monitor: 146,103 signatures, 92 step epochs on 22 chords, all on
  holds the audit counts right (22 chords of false alarms, measure-only).

**What stage 4 changed at the user.** BeiDou phase reaches the user continuous: BeiDou phase resets by hour 1,184, 2,
0, 0, 0, 0 (stage 3: 1,532 to 2,150 an hour). The wire flags B1I and B3I settled (`signal_integer` 1) on 24,494 of
27,360 records each. The user's 3D median against stage 3: hour 2 0.161 against 0.190 m, hour 3 0.057 against 0.123
m, hour 5 0.030 against 0.147 m (the GPS clock pivot handover at 4.19 h no longer re-converges the user). The user
still forms no BeiDou pair it holds; why is not traced here.

**R4.6 is not met as registered: the monitor never sees the plant, because the carried ambiguity's prior test
releases it first.** Legs: `_rap_gcb4_s_gc_pl`, (13, 16) on S01000SIM C21 L2I/L6I, ring 3, held integers (-137, 48)
moved to (-124, 64); `_rap_gcb4_s_ge_pl`, (3, 4) on S01000SIM E04 L1C/L5Q, ring 5, (86, -108) moved to (89, -104).
Both at TOW 271860, 3 h after the first emitted epoch, on chords their null legs hold at all 181 epochs from 2 h 30
min to 4 h. Each plant leg equals its null leg before the plant epoch in products (149,798 and 156,100 lines),
`network_ring_fix.csv`, `network_solution.csv`, `closed_loop_trace.csv`, `network_raim.csv` and
`network_block_baarda.csv`.

| leg | at the plant epoch | next epoch | monitor | truth audit | user |
| --- | --- | --- | --- | --- | --- |
| BeiDou (13, 16) | carry prior test 2,267.7 against 6.0, refloat; RAIM attribution inflates the line of sight 0.020 m; block Baarda 0 reported (largest 1.15) | released, cause refloat (held 8,340 s) | 0 step epochs | 1 wrong held link-epoch (null 0) | at most 0.1 mm from null |
| Galileo (3, 4) | carry prior test 1,139.3 against 6.0, refloat; RAIM attribution inflates 0.020 m; block Baarda 0 reported (largest 1.44) | released, cause refloat (held 2,400 s) | 0 step epochs | 1 wrong held link-epoch (null 0) | at most 0.1 mm from null |

The prior test is the T4 prior-arc check on the row `block_ambiguity_carry`. The Galileo reading of its own: 0 epochs
to a monitor verdict (none), the carry prior test reports first, at the plant epoch, and the audit counts 1 wrong
link-epoch. The plant shifts the integers of a link that is already held and carried, so the phase-leveling carry
contradicts the new hold at once. A near-null wrong hold that arises at the decision has the carried ambiguity on the
wrong integers as well; only the code rows then see it, and that is the case the monitor exists for. The window the
monitor needs therefore stays unmeasured on both families. Measuring it needs a plant that also moves the arc's carried
ambiguity by the same cycles. That is new code beyond the small kind `ring_fix_plant`, so it is not built here.

**R5.2 pass.** `_rap_gcb4_s_gc_6t` (the stage-4 arm plus `network.sat_gf_bds_tgd1`) against `_rap_gcb4_s_gc_6`: the
user by hour within 0.100 mm (hour 1; 0 from hour 2); the wire's B(C2I) - B(C6I) = +c TGD1 within 0.0005 ns over
27,360 satellite-epochs, 38 of 38 satellites.

**Cost.** Arm 1,786 ms per epoch, control 1,128 ms (4 threads).

**Open for the managing session.** The registered next step after R4.1 passes is the same pair on a second fixture
seed. Two questions are left open. The first is the hour-3 gap: the user holds no BeiDou pair. The second is a plant
that moves the carry, so that R4.6 can read the monitor.

## 2026-11-23: why the user holds no BeiDou pair (the managing session's item (b))

Ordered by the managing session after stage 4: the user's list of fixing pairs and whether B1I/B3I can be in it, what
the search does with BeiDou candidates, whether the product's settled flag reaches the user's rule, and, if a key
exists, one light replay with it and the truth of the user's BeiDou integers in the pair form. Grades:
`gates/gps_beidou/grades/b_pairfree_replays.txt`; tools `gates/gps_beidou/tools/ticket_replay_cov.py`,
`ticket_replay_covlog.py`, `pairfree_bds.py`.

**1. BeiDou never reaches the user's search.** The user's candidate list in `_rap_gcb4_s_gc_6` is the GPS-only list:
its candidate count and satellite pairs equal those of the GPS-only replay of stage 3 (`_rap_gcb3r_g_only`) at 641 of
659 common epochs; the other 18 lie in the first hour of the replay. The resolver forms its pairs in
`AmbiguityResolver::buildDdPairs` (`AmbiguityResolver.cpp:333`), which skips a key marked unresolvable. Every BeiDou
phase key is marked so at every epoch by `MeasurementModel` (`MeasurementModelStates.cpp:775-788`), because
`phaseBiasCoveredForAr` (`MeasurementModelRow.cpp:104-146`) applies two clauses:
- the settled-flag clause (`network.require_signal_integer_for_ar`, armed), which reads the store's
  `signal_integer` for the signal. It is reached: the wire flags B1I and B3I settled on 24,494 of 27,360 records each.
- then, with `model_corrections.bias_coverage_requires_apply` false (the default, and the value in every reference
  file), the presence of the signal in the a priori `.BIA` file. The file the simulator runs load,
  `data/2024-129/products/COD0MGXFIN_20241290000_01D_01D_OSB.BIA`, holds BeiDou code biases (C2I, C6I, 38
  satellites) and no BeiDou phase bias, while GPS L1C/L2W and Galileo L1C/L5Q phase biases are there. So the user
  refuses BeiDou before any gate of the search sees it; no gate count applies.

This is the URE finding B5 (`docs/refound/URE_user_reaction_edges_2026-11-18.md`): the default coverage gate reads the
`.BIA` file, which corrects nothing in these users. Card CRP section 3d asks the author to arm the key in the
user-integer posture after 29 + 29 night replays and one held-out day.

**2. The key, one light replay.** Consumer replays of `_rap_gcb4_s_gc_6/products.txt` on the same engine:
`_rap_gcb4r_asis` (as built) and `_rap_gcb4r_cov` (plus `model_corrections.bias_coverage_requires_apply` true). The
replay starts 30 min after the built-in user. The as-built replay is within 1 mm of the built-in user in hour 2 and equal to the digit from hour 3;
grades stop at the product's last epoch (TOW 282660).

| hour | built-in | replay as built | replay, key on | GE control |
| --- | --- | --- | --- | --- |
| 3 | 0.0568 m | 0.0568 m | 0.0568 m | 0.0339 m |
| 4 | 0.0221 m | 0.0221 m | 0.0227 m | 0.0278 m |
| 5 | 0.0299 m | 0.0299 m | 0.0295 m | 0.0224 m |
| 6 | 0.0145 m | 0.0145 m | 0.0152 m | 0.0161 m |

With the key, BeiDou enters the search: satellite pairs by hour 2 to 6 are 8, 7, 7, 10, 10 against 4, 3, 4, 5, 4, and
candidates are 14 to 20 against 6 to 10. Truth in the pair form, from hour 2 to the product's end:
- BeiDou: 1,477 held samples on 7 satellites, 1,460 right, 0 wrong.
- GPS: 864 held samples, 864 right, 0 wrong.

The user does not get better. The search's endings over the replay (its last 30 min, past the product, included) are:
- key on: pair fraction 294, ratio above the bound 124, no candidates 86, ratio below 79, sigma gate 121, fixed 6.
- as built: pair fraction 28, ratio above the bound 324, no candidates 43, ratio below 130, sigma gate 164, fixed 11.

The epochs with a held pair fall from 335 to 292; the held pair-epochs rise from 1,305 to 1,623. Of the 294 refusals
by the per-pair fraction gate (`nl_max_per_pair_frac` 0.15 cycle, full-set fixing: `enable_partial_ar` false), 268
fall at epochs where the as-built user's GPS-only set passed that gate: 199 ended at the ratio's upper bound (the
held set kept), 51 ratio below, 9 fixed, 9 no narrow-lane candidate. Those refusals come from the candidates the key
adds, or from the GPS floats that BeiDou moves. The pair that refuses each fix is named only in an info-level line of
the resolver; a replay with `logging.levels.ambiguity_resolver` "info" (`_rap_gcb4r_cov_log`, its user trace equal
to `_rap_gcb4r_cov`) wrote nothing to `ambiguity_resolver.log`, so the satellites are not named here.

**Answer.** The user holds no BeiDou pair because of a coverage rule, not because of the search: the default coverage
gate takes integer eligibility from the a priori `.BIA` file, which has no BeiDou phase bias. The existing key opens
it with no code, and the user's BeiDou holds are then right (0 wrong in the pair form). It does not close the hour-3
gap: once BeiDou is in, the full set fails the 0.15-cycle per-pair fraction gate at most epochs of hours 3 to 6, where
the GPS-only set passed it. Arming the key is the author's ruling (card CRP 3d: it also moves code rows to a lower weight and makes 42
phase rows of the field user runs graded there ineligible). Partial fixing is not offered (it held wrong integers at 3 of 85 field
starts, 2026-11-21). The next step, not taken here, is to name the refusing pairs and find why their narrow-lane
floats sit more than 0.15 cycle from the integer.

## 2026-11-23: open, the monitor's own window (R4.6; the managing session's item (c))

Recorded as open on the managing session's word; no build. The near-null monitor's own window is unmeasured on both
families. What R4.6 did show is that a wrong hold placed on a link already held and carried is contradicted by the
carried ambiguity's prior test at the plant epoch and released at the next, with 1 wrong link-epoch. Measuring the
monitor needs a plant that also moves the arc's carried ambiguity by the same cycles: new code, which waits for the
author's word.

## 2026-11-23: the user coverage rule in every further user arm of this card

On the managing session's word (the author's ruling of 2026-11-23 drops the code-bias file from the reference, and
the adoption arms `model_corrections.bias_coverage_requires_apply` in both reference files, `int/2026-11-23`
`f71bba2`): every user arm of this card from here on carries `model_corrections.bias_coverage_requires_apply` true, in
the arm and in its control alike. The second-seed pair and stage 6 below were queued without it and received it before
either started (`gates/gps_beidou/tools/ticket_seed2.py`, `ticket_stage6.py`, list `SETS_U`).

## 2026-11-23: stage 4 on a second fixture seed (registered; R4.1 passed on the first)

Fixture `C:/GnssProcessor/runs/simnet60_quiet_col_24h_bds_s2` (README there): the stage-2 children with every
station's `station.seed_salt` XORed by 0x5EED0002 (`scripts/gcb_bds_fixture.py children --seed-xor`, commit
`2400cb9`), so the white noise, multipath, slips and integer draws of every station are new while the satellites, the
atmosphere and the biases are the first fixture's. It was synthesised by the first fixture's SSE2 simulator copy
(sha256 8c69319e80e462d2640640d2ef69b6a95a291e623b1b2ea9e5d88e6d2da958f7), 61 stations, 0 failed; the fewest BeiDou
satellites at any epoch of any station is 5 (S08000SIM). Arms `_rap_gcb4s2_s_gc_6` and `_rap_gcb4s2_s_ge_6`: the
stage-4 arm and its GE control, as on the first fixture, plus the user coverage rule in both (section above). Engine
gcb4; both exit 0 with every epoch emitted. Grades: `gates/gps_beidou/grades/stage3_gcb4s2_s_gc_6.txt`,
`seed2_pairfree.txt`.

- **R4.1 pass.** BeiDou held link-epochs 316,833 right, 0 wrong; decisions 1,021 right, 0 wrong. GPS 222,373 right,
  0 wrong; decisions 936 right, 0 wrong.
- **R4.2 pass.** BeiDou held share by hour 1 to 6: 30.2, 91.7, 94.4, 94.7, 94.4, 94.4 %. GPS against the control:
  worst -0.11 points (hour 6), mean +0.05.
- **R4.3 pass (with the coverage rule on in both arms, so not the condition of the first fixture's reading).**
  SZZ000SIM 3D median by hour, arm against control: 0.9935 and 0.6877, 0.2328 and 0.1884, 0.0158 and 0.0225 (-6.7 mm),
  0.0155 and 0.0265 (-11.0 mm), 0.0349 and 0.0305 (+4.4 mm), 0.0156 and 0.0244 m (-8.8 mm). The user's holds in the
  pair form from hour 2: BeiDou 1,544 right, 0 wrong (6 satellites); GPS 3,016 right, 0 wrong. The control: Galileo
  3,162 right, GPS 3,260 right, 0 wrong. The user's search endings: arm pair fraction 98, ratio above the bound 390,
  fixed 14; control pair fraction 59, ratio above the bound 404, fixed 20.
- **R4.4 and R4.5.** The near-null monitor read 267,028 BeiDou chord-epochs, 0 at a step; the control's Galileo
  monitor 58 step epochs on 15 chords, all on holds the audit counts right.
- BeiDou satellite clocks between satellites, level RMS by hour 3 to 6: 0.0252, 0.0211, 0.0175, 0.0153 m.
- Cost: arm 1,472 ms per epoch, control 1,071 ms.

The per-pair fraction gate refuses 98 times at this run's built-in user against 294 at the first fixture's key-on
replay (a replay, starting 30 min later; not the same instrument): how often the full set is vetoed differs between
the realizations.

## 2026-11-23: registered, the first fixture's stage-4 pair under the user coverage rule

Registered before the run, on the managing session's word, so that both fixtures are read under one condition.
Stage 4's reading on the first fixture without the coverage rule stays as written above. Its key-on reading so far is
a consumer replay that starts 30 minutes later, which is not the same instrument.

Arms `_rap_gcb4k_s_gc_6` and `_rap_gcb4k_s_ge_6`: `_rap_gcb4_s_gc_6` and `_rap_gcb4_s_ge_6` exactly, plus
`model_corrections.bias_coverage_requires_apply` true in both. Fixture `runs/simnet60_quiet_col_24h_bds`, engine
gcb4, 6 h, one ticket (`gates/gps_beidou/tools/ticket_gcb4k.py`). The same readings as the second fixture, the same
way:
- R4.1, the truth audit by constellation;
- R4.2, the BeiDou held share in hours 3 to 6;
- R4.3, SZZ000SIM in hours 3 to 6 within +10 mm of the control, hour by hour;
- the user's holds in the pair form (`pairfree_bds.py`, from hour 2, with the samples neither right nor wrong named);
- the user's search endings, the per-pair fraction gate's refusals among them.

## 2026-11-23: the BeiDou samples neither right nor wrong in the pair form (first fixture's replays)

`grades/b_pairfree_replays.txt` counted 17 BeiDou samples checked and neither right nor wrong in each replay. They are
the same 17 in both: C14 L2I (8 samples) and C25 L2I (9 samples) from 03:04:30 to 03:09:30, each the other's partner,
with an error of 0.25 to 0.27 cycle. They are float rows, not holds:
- In the as-built replay no BeiDou key can be fixed (section on item (b)), so every BeiDou sample the held rule takes
  there is a float row. The rule takes a group's satellites within 1 % of its smallest positive variance when at least
  two are there, and the C14 and C25 variances (4.58e-4 to 4.65e-4 m²) sit within 1 % of each other in that window.
- A held pair sits at the integer. The pair-form error of every GPS sample in both replays is under 0.01 cycle. In the
  key-on replay 1,440 of the 1,477 BeiDou samples are under 0.01 cycle; the other 37 are float rows the rule takes
  (10 between 0.01 and 0.1 cycle, 10 between 0.1 and 0.25, the 17 between 0.25 and 0.27). The as-built replay's 89
  BeiDou samples spread from 0 to 0.27 cycle (2 under 0.01).
- The GE control shows the same misreading on Galileo: 46 of its 2,466 samples lie between 0.1 and 0.25 cycle.

So the first fixture's key-on user holds BeiDou on 1,440 samples, all at the true integer in the pair form, with no
wrong hold; 37 samples the rule counts are float rows. The rule (shared minimum variance) overcounts holds; a
pair-form error under 0.01 cycle separates them here.

## 2026-11-23: why G+C is slower than G+E in hours 1 and 2 (no new run)

Hours 1 and 2, G+C against G+E: +62 and +63 mm on the first fixture, +306 and +44 mm on the second. The bar starts at
hour 3, so this is no miss. From the traces of `_rap_gcb4_s_{gc,ge}_6` and `_rap_gcb4s2_s_{gc,ge}_6`:
- The network settles BeiDou as fast as Galileo. The first settled flag per satellite comes at a median of 37 and 35
  minutes for B1I against 40 for E1 (first ones at 23 to 28 minutes). The settled share of the records by the
  50 to 60 minute bin is 93 and 92 % against 95 and 91 %.
- The user's BeiDou phase restarts end a few minutes later: 34 and 44 restarts in the 50 to 60 minute bin against 0
  and 6 for Galileo; none for either after 60 minutes.
- The user's float converges more slowly with BeiDou. The formal 3D sigma is 0.574 against 0.412 m at 50 to 60
  minutes, 0.226 against 0.156 at 60 to 70, and 0.127 against 0.096 at 70 to 80 (first fixture; the second alike).
  That is 1.3 to 1.4 times the control's, with 6 to 7 BeiDou satellites against 4 to 6 Galileo
  in hour 2.
- The ratio is that of the ionosphere-free noise of the two pairs: B1I/B3I amplifies 3.53, E1/E5a 2.59 (ratio 1.36).
  With the ionosphere estimated per line of sight, a B1I/B3I row carries less position information than an E1/E5a
  row. The user's GPS ionosphere sigma in hour 2 is also larger with BeiDou: 0.081 against 0.062 m.

The cause is the narrower frequency pair, plus the restarts ending a few minutes later; neither is a fault. Stage 6
reads whether the observed days show it too.

## 2026-11-23: the pairs that refuse the user's full-set fix (key-on replay, first fixture)

Replay `_rap_gcb4r_cov_dbg`: `_rap_gcb4r_cov` with both of the resolver's log keys (`logging.enable_ambiguity_resolver`
true, level debug; the level alone writes nothing) and its log captured live (6,973,324 bytes, one rotation seen;
`gates/gps_beidou/replay_cov/ambiguity_resolver_capture.log`). Its user trace equals `_rap_gcb4r_cov`'s endings
(pair fraction 294). Tool `gates/gps_beidou/tools/refusing_pairs.py`, grade `grades/refusing_pairs_gcb4r_cov_dbg.txt`.
291 refusal lines name the pair; 243 are BeiDou pairs and 48 one GPS pair.

| pair | refusals | time | narrow-lane fraction (median) | fraction L2I / L6I (median) | elevation | as-built ending |
| --- | --- | --- | --- | --- | --- | --- |
| C43-C32 | 62 | 05:14 to 05:47 | 0.20 | -0.15 / -0.14 | 32 to 41 | ratio above the bound 61, fixed 1 |
| C43-C23 | 54 | 04:35 to 05:07 | 0.27 | +0.38 / +0.30 | 20 to 30 | above the bound 39, fixed 6, no candidate 9 |
| G13-G12 | 48 | 02:59 to 03:23 | 0.36 | L1C +0.27 / L2W +0.16 | 23 to 30 | ratio below 42, pair fraction 6 |
| C37-C43 | 36 | 05:47 to 06:05 | 0.20 | +0.43 / +0.41 | 26 to 29 | above the bound 36 |
| C14-C41 | 33 | 03:23 to 03:39 | 0.31 | -0.34 / -0.34 | 20 to 26 | pair fraction 20, ratio below 9, above 3, fixed 1 |
| C32-C25 | 28 | 03:42 to 03:56 | 0.18 | +0.15 / +0.21 | 21 to 25 | above the bound 27, fixed 1 |
| C43-C41 | 14 | 05:07 to 05:14 | 0.26 | -0.26 / -0.26 | 30 to 32 | above the bound 14 |
| C11-C23 | 10 | 04:36 to 04:41 | 0.28 | +0.30 / +0.27 | 20 to 22 | above the bound 10 |
| C34-C23 | 5 | 04:22 to 04:24 | 0.18 | +0.07 / +0.12 | 20 | above the bound 5 |

The elevation is that of the pair's first satellite; the as-built ending is the GPS-only user's at the same epochs.
- **A few satellites, low, all settled and held.** C43 is in 166 of the 243 BeiDou refusals. 216 of the 291 come at
  a first satellite under 30 degrees, and 54 within 30 minutes of its rising at the user. Every refusing satellite is
  flagged settled in the product at that epoch, and the network holds its links at 11 to 15 stations. None is
  unsettled or unheld in the network.
- **The same fraction on both signals.** Each BeiDou pair sits off the integer by about the same fraction on L2I and
  L6I (for example +0.43 and +0.41 cycle). That is a common error of the pair's two satellites at the user, not a
  wide-lane or ionosphere split.
- **A veto of a held GPS set.** At 195 of the 243 BeiDou refusals the GPS-only user ended at the ratio's upper bound,
  that is, its held set kept. The 48 GPS refusals (G13-G12) fall where the GPS-only set failed as well (ratio below 42,
  pair fraction 6), so they are not a BeiDou veto.

## 2026-11-23: design note, fixing by constellation at the user (no build)

Written for the managing session and the author; nothing is built before both have read it.
1. Today, `AmbiguityResolver::resolveWlConstrained` takes the satellite pairs of every constellation present into one
   narrow-lane search. The pairs are formed per constellation and signal against that group's highest satellite
   (`buildDdPairs`), but one MLAMBDA run and one battery judge the whole set: ratio at least 5, ratio under 1e4,
   bootstrap success at least 0.999, and every pair within 0.15 cycle. Held pairs are searched again
   (`search_unheld_only` off). GPS + Galileo is one set as well, and with partial fixing off one pair of any
   constellation refuses all.
2. The change: a new key `estimation.ambiguity_resolution.fix_by_constellation`, default false, today's path unchanged
   when off. After the narrow-lane candidates are built and before the joint search, the candidates are split by the
   constellation of their pair. Each part gets the same search and the same battery on its own block of the float and
   covariance (the marginal of that part).
3. A part that passes is written back as today (holds, hold release unchanged); a part that fails stays float with its
   own ending. A constellation is fixed whole or not at all; there is no choice among subsets, so none of the
   selection that made partial fixing unsafe. With one constellation present the result is today's.
4. The parts that pass enter one pseudo-observation update together, so the correlation between constellations stays
   in the state; the search ignores it, which is the conservative side.
5. Events and counters: a per-constellation ending beside `ar_gate` in `closed_loop_trace.csv`; a run-end line per
   constellation (searched, fixed, refused by ratio below, ratio above the bound, success rate, pair fraction); an
   event when a constellation's held set starts and when it ends.
6. Simulator test with truth in the pair form: the key-on replay of the first fixture's stage-4 product with the new
   key. Readings: never fewer GPS fixes than GPS alone (at every epoch where the GPS-only replay is fixed or held,
   GPS is fixed or held, counted); BeiDou holds right (pair-form error under 0.01 cycle, 0 wrong); the user's hours
   3 to 6 against the GE control; the GE pair with the key against without (moves only where one constellation
   fails). Unit test: two constellations with one pair of the second at 0.3 cycle; the joint set refuses, the split
   fixes the first and leaves the second float.

## 2026-11-23: stage 6, the observed days of 2024 (R6.1 to R6.3; the census R6.4 and R6.5 queued)

Ticket `gates/gps_beidou/tools/ticket_stage6.py`, engine gcb4. Arms: the reference field file with the stage-4 keys,
GPS + BeiDou, against GE (the reference field file), with the user coverage rule in both (section above). Days 130 and
132 use the day files of the adoption of 2026-11-22. A 2 h day-129 pair (`_rap_gcb6_f129_{gc,ge}_2`) came first,
clean, then the 6 h pairs `_rap_gcb6_f<day>_{gc,ge}_6`. Grade `gates/gps_beidou/grades/stage6.txt`
(`tools/grade_stage6.py`).

- **R6.1 pass.** Every run exits 0 with 720 of 720 epochs emitted, none withheld.
- **R6.2 fails on every day.** BeiDou held share, hours 3 to 6, against the 70 % bar:

  | day | BeiDou | BDS-2 (C01 to C16) | BDS-3 (C19 on) | GPS in G+C | Galileo in G+E | GPS in G+E |
  | --- | --- | --- | --- | --- | --- | --- |
  | 129 | 56.5 to 68.8 % | 48.6 to 64.1 % | 59.4 to 70.9 % | 82.2 to 83.5 % | 81.3 to 86.7 % | 80.7 to 84.0 % |
  | 130 | 59.2 to 60.7 % | 54.7 to 63.1 % | 58.5 to 62.5 % | 79.3 to 82.2 % | 69.9 to 79.9 % | 80.2 to 81.3 % |
  | 132 | 56.4 to 69.0 % | 55.5 to 60.1 % | 55.5 to 72.0 % | 75.4 to 78.5 % | 73.6 to 82.6 % | 76.3 to 79.9 % |

- **R6.3 fails on every day.** WTZZ00DEU, hours 3 to 6, arm against control: day 129 +10.05 (over the bar), -16.0, -13.1, +14.1 mm;
  day 130 +22.3, -4.3, +7.2, -22.9 mm; day 132 +2.3, +12.4, +14.1, +10.4 mm. The G+C user holds no pair in hours
  3 to 6 on any day:
  - G+C endings: ratio below the bound 287, 423 and 255; pair fraction 193, 57 and 225.
  - G+E user: held pairs median 4, 6 and 2, with 15, 15 and 11 fixes.

On the observed days the full set with BeiDou fails the ratio test or the per-pair fraction at every search from hour
3, and GPS goes unfixed with it, while the G+E user fixes. This is the limit that the design note above addresses.

## 2026-11-23: result, the first fixture's stage-4 pair under the user coverage rule (as registered above)

`_rap_gcb4k_s_gc_6` and `_rap_gcb4k_s_ge_6` (ticket `tools/ticket_gcb4k.py`, engine gcb4): both exit 0 with 720 epochs
emitted. Grades: `gates/gps_beidou/grades/stage3_gcb4k_s_gc_6.txt`, `gcb4k_pairfree.txt`.

- **R4.1 pass.** BeiDou held link-epochs 317,650 right, 0 wrong; decisions 1,018 right, 0 wrong. GPS 223,811 right,
  0 wrong. The network is unchanged by the key, and these are the counts of `_rap_gcb4_s_gc_6`.
- **R4.2 pass.** BeiDou held share by hour: 30.9, 92.4, 94.3, 94.8, 94.7, 94.1 %.
- **R4.3 fails at hour 3, passes in hours 4 to 6.** SZZ000SIM 3D median by hour, arm against control: 0.7473 and
  0.6853, 0.1605 and 0.0973, 0.0568 and 0.0339 (+22.9 mm), 0.0227 and 0.0278 (-5.1 mm), 0.0294 and 0.0224 (+7.0 mm),
  0.0152 and 0.0161 m (-0.9 mm). These are the hours of the key-on replay `_rap_gcb4r_cov` within 0.1 mm from hour 3.
- **The user's holds in the pair form, from hour 2.**
  - BeiDou: 1,571 samples taken by the held rule, of which 1,470 sit at the true integer (error under 0.01 cycle),
    0 are wrong, and 101 are float rows the rule takes (78 between 0.01 and 0.25 cycle, 23 between 0.25 and 0.29,
    the C14 and C25 rows named above among them).
  - GPS: 858 samples, 854 at the integer, 0 wrong, 4 float rows (G05 and G24, 02:31:30 to 02:32:00).
  - Control: Galileo 2,466 samples (2,420 at the integer, 46 float rows), GPS 3,138, 0 wrong.
  - On the second fixture: BeiDou 1,544 samples (1,542 at the integer), GPS 3,016 (3,012), 0 wrong.
- **The search's endings.** Arm: pair fraction 294, ratio above the bound 122, ratio below 79, sigma gate 121,
  fixed 6. Control: pair fraction 115, ratio above the bound 354, ratio below 21, fixed 22. By hour 3 to 6 the arm's
  held pairs are 0, 7, 3, 2 against 0, 8, 8, 8. In hour 3 the arm ends at the pair fraction 63 times and ratio below
  57; the control fixes 4 times.

Both fixtures under one condition: BeiDou held with 0 wrong at the network and at the user on both. The user meets
R4.3 on the second fixture and misses hour 3 on the first by +22.9 mm, where one BeiDou pair off the integer refuses
the full set (section on the refusing pairs) and the GPS holds of the user fall from 3,138 to 858 samples.

## 2026-11-23: three additions to the design note (the managing session's reading)

(a) **"Moves only where one constellation fails" is a reading, not a given.** A part has fewer pairs than the joint
set, so its ratio and its success rate differ from the joint ones in both directions. The test counts both directions:
epochs fixed jointly and not split, and epochs fixed split and not jointly. It counts them on the simulator (the
key-on replay of the first fixture's product, and the GE control) and on the three observed days (consumer replays of
the existing stage-6 products).

(b) **What the split does not solve.** From the live capture of `_rap_gcb4r_cov_dbg` (tool
`gates/gps_beidou/tools/split_counts.py`, grade `grades/split_counts.txt`). Each candidate's narrow-lane float fraction
comes from the `WLBRANCH` and `WLFLOAT` lines; it equals the logged worst fraction within 0.02 cycle at all 291
refusals. It is the float's distance to its nearest integer, not to the integer the search chose, so these counts are
an approximation.
- At all 243 BeiDou refusals the BeiDou part would itself fail the 0.15-cycle test: within one constellation a single
  low pair still refuses the whole part (C43 in 166 of them). At 172 of the 243 the GPS part passes that test; its
  ratio and success rate are not known from the capture.
- From 03:01:30 to the product's end (416 epochs with candidates), every BeiDou candidate is within 0.15 cycle at 129
  epochs, and every GPS candidate at 301 of 407.
- Where the BeiDou part fails, one pair is beyond 0.15 cycle at 192 epochs, two at 49, three at 45, four at 1.
- G13-G12 is the GPS counterpart: the GPS part fails on its own there (the GPS-only user too).

So the split would recover GPS at most at the epochs a BeiDou pair vetoes, and would not by itself bring the BeiDou
holds of the user.

(c) **The observed-day readings of the test.** At every epoch where the G+E user holds or fixes GPS, the G+C user with
the key holds or fixes GPS (counted, per day). Also the built-in WTZZ00DEU in hours 3 to 6 against G+E, per day.

## 2026-11-23: why the network holds less BeiDou on the observed days (existing traces, no run)

Stage-6 G+C arms `_rap_gcb6_f{129,130,132}_gc_6` against the first fixture's `_rap_gcb4k_s_gc_6`, hours 3 to 6.
Tools: `gates/gps_beidou/tools/bds_held_causes.py`. Grades: `grades/bds_held_causes.txt`,
`bds_held_causes_unheld.txt`, `bds_held_by_receiver.txt`, `bds_held_residuals.txt`, `bds_code_residuals.txt`.
Held share means rows of `network_ring_fix.csv` held over all rows. No BeiDou geostationary satellite is in the
traces.

| class | day 129 held | day 130 | day 132 | refused by "fraction" (3 days) | simulator held |
| --- | --- | --- | --- | --- | --- |
| BDS-2 inclined (7) | 61.7 % | 68.4 % | 65.8 % | 15.0 to 21.7 % | 96.4 % |
| BDS-2 medium orbit (3) | 47.1 % | 41.8 % | 25.0 % | 20.7 to 42.6 % | 94.5 % |
| BDS-3 inclined (3) | 70.2 % | 71.9 % | 64.4 % | 13.0 to 24.0 % | 97.0 % |
| BDS-3 medium orbit (25) | 66.0 % | 58.8 % | 65.7 % | 19.8 to 30.2 % | 93.6 % |
| GPS (32) | 82.8 % | 80.5 % | 77.4 % | 5.8 to 8.2 % | 91.0 % |

Causes, ranked:
1. **The "fraction" refusal, from a wide lane off its integer.** The ring fix refuses a link whose ionosphere-free N1,
   with the wide lane rounded, sits more than 0.20 cycle from an integer. On BeiDou that is 13 to 43 % of all
   link-epochs against 6 to 8 % for GPS (simulator 0.2 to 0.4 %).
   - Among the unheld BeiDou rows the float wide lane is off by more than 0.25 cycle at 16 to 83 % (by class and
     elevation) against 9 to 18 % for GPS, at every elevation. A wrong wide-lane integer shifts N1 by a non-integer:
     0.336 cycle on B1I/B3I.
   - It is spread over every receiver make: BeiDou held 46 to 76 % on Septentrio, Javad, Trimble and Leica alike,
     GPS 63 to 85 %.
   - The wide lane leans on code, and the network's B1I code residuals are 1.5 to 2.2 times B3I's at every elevation,
     above GPS C1C. At 30 to 45 degrees on day 129: BDS-3 medium orbit C2I 0.277 m, C6I 0.178 m; BDS-2 inclined C2I
     0.491 m, C6I 0.224 m; GPS C1C 0.230 m, C2W 0.199 m.
   - BDS-2 B1I does not fall with elevation: medium orbit C2I 0.624 m above 60 degrees. That is the satellite-induced
     code bias known on BDS-2.
   - The simulator draws every code signal from one model, so its residuals are equal across signals (0.49 to 0.50 m
     at 30 to 45 degrees for C2I, C6I, C1C and C2W): white noise and 2 cm multipath, with no satellite code bias.
     Its B1I code has no excess over B3I.
2. **"Persist" refusals** (10 epochs of the same integers): BeiDou 3 to 18 % against GPS 3 to 4 %; the same unstable
   floats.
3. **Elevation.** Every class holds less below 30 degrees, and BeiDou holds less in every band: BDS-3 medium orbit
   above 45 degrees 71 to 77 %, GPS 90 to 93 %. Elevation does not separate BeiDou from GPS.
4. **Stations per satellite.** No consistent effect: BDS-3 medium orbit holds 53 to 68 % with 1 to 3 stations and 54
   to 69 % with 11 or more. BDS-2 medium orbit is lowest at 7 to 10 stations (5 to 27 %). On the simulator 11 or more
   stations track 88 to 100 % of the rows by class; on the observed days 12 to 80 % by class (GPS 66 to 69 %).
5. **The network's BeiDou model.** Held BeiDou links fit to a median ionosphere-free residual of 2.6 to 3.5 mm,
   against 1.9 mm for GPS and 1.5 mm for Galileo. That is a millimetre-level model error (orbit, attitude or antenna
   offset), too small for a 0.2-cycle refusal. The event-window refusals are 3 to 21 % of BeiDou link-epochs against 7 to 12 % for GPS.

**Remedy for the first cause (not built).** Make the BeiDou float wide lane integer by weighting code as it is.
- B1I and B3I code each take their own measured noise, so the wide lane leans less on B1I code. These are rows by
  system, signal and elevation in the stochastic table by identity; its step 1 at today's values is approved, and
  later steps need the author's word.
- The BDS-2 satellite-induced code bias (an elevation-dependent correction per satellite type and signal) goes into the
  BDS-2 code rows.

The first acts on BDS-3 too; the second on BDS-2 only. The reading would be the "fraction" refusals and the wide-lane
fractions per class on day 129, and the held share against GPS.

## 2026-11-23: what the two remedies would need (for the author; nothing built here)

- **Code weight per signal** (the stochastic table by identity, card STT, whose later steps need the author's word).
  Rows for B1I (C2I) and B3I (C6I) code by class (BDS-2 inclined, BDS-2 medium orbit, BDS-3 inclined, BDS-3 medium
  orbit) and elevation band, set from measured residuals: day 129 at 30 to 45 degrees, C2I 0.28 m on BDS-3 medium
  orbit and 0.49 m on BDS-2 inclined; C6I 0.18 and 0.22 m. They would replace the one `measurement_noise.code_std_m`
  (0.3 m, every signal) for those signals. The row's variance is set in the one observation equation that producer,
  user and seeds share.
- **The BDS-2 satellite-induced code bias** (not in the code today: no match in `src`). The published correction
  (Wanninger and Beer, 2015) is a piecewise-linear function of elevation with nodes every 10 degrees, one table per
  orbit type (inclined, medium orbit; none for geostationary) and per frequency (B1I, B2I, B3I). It would be
  subtracted from the BDS-2 code observation (C06 to C16) as a code-only term of the observation equation, behind a new
  default-off key; phase rows untouched.

## 2026-11-23: registered, day 129 with BDS-3 only (how much of the gap belongs to BDS-2)

Registered before the run, on the managing session's word. BDS-2 carries 31 % of the BeiDou code rows on day 129.
- **Arm:** `_rap_gcb6_f129_gc3_6`, which is `_rap_gcb6_f129_gc_6` exactly plus `processing.excluded_satellites`
  ["C01", ..., "C14", "C16"]. The list is an existing key, read in the satellite geometry step, which the network's
  station modelling and the user (whose configuration is derived from the producer's) both go through. So every BDS-2
  satellite is left out at the network and at the user.
- **Run:** 6 h, engine gcb4, one ticket (`gates/gps_beidou/tools/ticket_gc3.py`).
- **Control:** the same G+E control `_rap_gcb6_f129_ge_6` (same engine).
- **Readings:**
  - R6.2 (BeiDou held share, hours 3 to 6, 70 % or more, now BDS-3 alone) and R6.3 (WTZZ00DEU within +10 mm of the
    control, hour by hour), both as registered;
  - the "fraction" refusals and the wide-lane fractions by class, against the G+C arm with BDS-2;
  - the user's search endings and held pairs;
  - a check that the arm's traces and products carry no BDS-2 satellite.

## 2026-11-23: stage 6 census, day 129, read against the replays (R6.4 receivers worse by 30 mm; R6.5's two sides)

Census replays of the stage-6 wires (ticket `gates/gps_beidou/tools/ticket_census6.py`, `scripts/clock_level/gcensus.py`
on engine gcb4). Day 129 grades are in `gates/gps_beidou/census6/grade_r64_129.txt` and `grade_r65_129.txt`.

- **R6.4, day 129: median passes, worst receivers miss.** The 10 GPS + BeiDou receivers change by a median of -4.4 mm
  in hours 2 to 6, inside the +10 mm bar (4 better, 3 worse at 1 cm). Three are worse by more than 30 mm, so "no
  receiver worse by more than 30 mm" fails: QUIN +147, HARB +32, STPM +36 mm.
  - **QUIN** never holds a pair in the G+C replay. Its hours 3 to 6 end at ratio below the bound 104 to 120 times an
    hour. The +147 mm is a float that converges later: hour 2 is 0.790 against 0.098 m, with a formal sigma of 0.486
    against 0.184 m. In hours 3 to 6 the float sits at 16 to 36 mm, while the G+E replay holds from hour 4 at 17 to
    27 mm.
  - **HARB** is a float with a vertical offset: +0.10 to +0.11 m from 1.7 to 2.2 h, falling to +0.03 m by 3.0 h, at 3
    to 4 times its formal sigma. It is refused by the per-pair fraction gate, while the G+E replay holds 9 pairs at
    about 0.01 m from 1.9 h. HARB holds from hour 4 (BeiDou C12, C14, C21, C33, C39, C42, C43 and six GPS satellites)
    at 18 to 24 mm.
  - **STPM** is a hold on an offset float. Its float sits 0.05 to 0.10 m low in the vertical from 3.0 h. At 3.70 h it
    holds C25 and C32 with G10, G12, G24 and G32, and the error stays at 0.06 to 0.08 m (2.4 to 2.7 times sigma). It
    falls to 0.04 to 0.05 m as G10 and G24 leave, while the G+E replay sits at 0.02 to 0.04 m over the same minutes.
    Without truth a wrong integer is not proved. The set held at 3.70 h is the candidate (the BeiDou pair C25-C32
    among it).
- **R6.5, day 129: median passes; the spread is like with like.** The GPS-only users change by a median of -0.2 mm,
  inside the 1 mm bar, with single receivers from -88 to +118 mm.
  - Both sides are GPS-only users (`processing.active_systems` ["GPS"], 10,474 GPS rows of SCRZ in each). One reads
    the G+C network's products, the other the G+E network's. So the reading compares the same user on two networks'
    GPS products.
  - What moves single receivers is that those products differ (next section), and the user's fix decisions follow.
    SCRZ holds 5 pairs in hour 5 on the G+C products and none on the G+E ones; BADG holds 4 in hour 3 on the G+E
    products, then reaches 0.518 m in hour 4.

## 2026-11-23: how repeatable two networks' GPS phase products are, in the form a user's fix reads

Tool `gates/gps_beidou/tools/gps_product_repeat.py`, grade `grades/gps_product_repeat.txt`, from the product files
alone. Method:
- GPS satellites flagged settled on L1C and L2W in both runs; each pair of satellites at an epoch.
- The difference of the Melbourne-Wubbena-visible product, in wide-lane cycles, wrapped (w).
- The ionosphere-free phase-visible product, in narrow-lane cycles, after removing the rounded wide-lane difference
  (which moves it by f2/(f1-f2) cycles per wide-lane cycle), wrapped (x).
- Both combinations are free of the ionosphere, so the per-signal difference that a user's own slant ionosphere takes
  does not enter. Most of the 0.07 to 0.14 cycle per signal found earlier was that part.

| pair (day 129) | hour | \|w\| median / p90 | \|x\| median / p90 | pairs with \|x\| > 0.15 |
| --- | --- | --- | --- | --- |
| G+C against G+E networks (`_rap_gcb6_f129_{gc,ge}_6`) | 2 to 6 | 0.007 to 0.020 / 0.023 to 0.060 | 0.014 to 0.022 / 0.057 to 0.114 | 1.9 to 7.9 % |
| the reference with and without the code-bias file (`runs_irm/_rap_a22h_f129_6`, `_rap_nbf_h_f129_6`) | 2 to 6 | 0.000 to 0.003 / 0.002 to 0.010 | 0.001 to 0.004 / 0.002 to 0.015 | 0 % |

In the G+C against G+E comparison, the pairs beyond 0.15 cycle involve G16 above all (569 to 3,682 pairs an hour) and
G10 in hours 2 and 3. Two near-identical networks agree to a few thousandths of a cycle. The two networks with a
different second constellation agree to about 0.02 narrow-lane cycle (median), but their 90th percentile reaches 0.06
to 0.11 cycle, close to the user's 0.15-cycle per-pair limit, and one satellite (G16) exceeds it.

## 2026-11-23: stage 6 census, all three days (R6.4 and R6.5 as registered)

Grades `gates/gps_beidou/census6/grade_r64_<day>.txt` and `grade_r65_<day>.txt`. All 114 replays exit 0. Changes are
G+C against G+E over hours 2 to 6, paired per receiver.

| day | R6.4 median (bar +10 mm) | R6.4 receivers worse by more than 30 mm | R6.5 median (bar 1 mm) | R6.5 range |
| --- | --- | --- | --- | --- |
| 129 | -4.4 mm, pass | QUIN +147, HARB +32, STPM +36: fail | -0.2 mm, pass | -88 to +118 mm |
| 130 | +1.4 mm, pass | QUIN +58, STPM +173, ASCG +38: fail | +1.4 mm, fail | -4 to +49 mm |
| 132 | +15.8 mm, fail | QUIN +59, HARB +59, STPM +40, ASCG +40: fail | +3.2 mm, fail | -95 to +15 mm |

R6.4 fails on every day: on all three for receivers worse by more than 30 mm, on day 132 also for the median. QUIN and
STPM are among them every day. R6.5 passes on day 129 and fails on days 130 and 132. Both its sides are GPS-only users
on two networks' GPS products (section above), whose narrow-lane agreement reaches 0.06 to 0.11 cycle at the 90th
percentile.

## 2026-11-23: result, day 129 with BDS-3 only (as registered above)

`_rap_gcb6_f129_gc3_6` (ticket `tools/ticket_gc3.py`, engine gcb4): exit 0, 720 of 720 epochs emitted. The exclusion
holds: no BDS-2 satellite in the products, the ring-fix trace or the user's trace. Control `_rap_gcb6_f129_ge_6`; the
G+C arm with BDS-2 is `_rap_gcb6_f129_gc_6`. Grades: `gates/gps_beidou/grades/bds_held_causes_gc3.txt` and the lines
below.

- **R6.2 pass.** BeiDou (BDS-3 alone) held share by hour 1 to 6: 8.3, 68.2, 80.2, 78.8, 80.4, 79.2 %, against 56.5
  to 68.8 % from hour 3 with BDS-2 in. GPS 82.0 to 84.8 %, unchanged (82.2 to 83.5 % with BDS-2).
- **R6.3 pass.** WTZZ00DEU 3D median by hour 1 to 6:
  - BDS-3 only: 0.7709, 0.0301, 0.0071, 0.0154, 0.0146, 0.0092 m, against the control -4.3, -17.3, -23.3 and
    +4.0 mm in hours 3 to 6.
  - G+C with BDS-2: 0.0214, 0.0168, 0.0248, 0.0193 m in hours 3 to 6.
  - The user holds 3 to 7 pairs (median by hour) from hour 2, against none with BDS-2 in; 15 fixes, as many as the
    control. Its endings in hours 3 to 6 are ratio above the bound 386, pair fraction 79 and fixed 15, against ratio
    below 287 and pair fraction 193 with BDS-2 in.
- **BDS-3 itself improves when BDS-2 leaves.**
  - Held share: BDS-3 medium orbit 66.0 to 80.0 %, BDS-3 inclined 70.2 to 76.6 %.
  - "Fraction" refusals: BDS-3 medium orbit 19.8 to 9.6 % of link-epochs (GPS 5.4 %).
  - Unheld rows with a wide lane off by more than 0.25 cycle: BDS-3 medium orbit 28.3 to 16.7 %, BDS-3 inclined 55.8 to
    8.8 %, GPS 15.7 and 16.3 %.

  With BDS-2 out, BDS-3's wide lane is as often off its integer as GPS's. BDS-2's code error therefore reaches the
  BDS-3 links. The likely path is through quantities the two share at each station, such as the receiver's B1I and B3I
  code biases, but that is not shown here.

On day 129 the whole BeiDou gap of stage 6 (R6.2 and R6.3) belongs to BDS-2: with BDS-2 left out, the network holds
BDS-3 at 79 to 80 % and the built-in user meets R6.3 at every hour from 3 to 6.

## 2026-11-23: continued in part 3

From the BDS-3-only setup on the three observed days onwards, the results are in
[part 3](GCB-GPS-BEIDOU-REFERENCE-part3.md) (rule 4: this file approached 60 KB).
