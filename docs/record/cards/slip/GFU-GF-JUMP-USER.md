# GFU: the two-carrier geometry-free jump test at the user (cards GFI and GFI2 carried to the user)

**STATUS**

- **id:** GFU
- **topic:** slip
- **status:** closed
- **summary:** Pre-registered 2026-12-03 (night) at the managing session's order. The two-band reference user
  (`agu3_rpbx`) misses a one-cycle slip on GPS L1C of a setting float satellite (card HWL: WUH2, G25, days 144 and 145,
  31.5 and 58.1 cm for 5 to 20 minutes) because its only slip detector, Melbourne-Wubbena at 8 sigma, cannot see a
  wide-lane cycle at 16 degrees. The remedy built here is the network's hybrid geometry-free jump test (card GFI2) at
  one receiver, two carriers, in the user's slip seam beside the three-carrier test, with a reset of both carriers as
  the response. One key, default off. Built the same night; stage 1 stopped on the cold form's missing MW unit;
  corrected (the MW term in the user's own model unit, commit 3c26ecf), stage 1 passed again and the 85 starts run
  against `agu3_rpbx`: 0 held integers changed, field catches 3 of 11. Form chosen the same night (the exact law, m =
  8, the MW floor; a GF floor read offline and withdrawn), built (2682f96), stage 1 of record on a current simulator
  network passed (the earlier simulator tables were on a stale pre-DHH network) and the 85 starts run: 0 held
  integers changed, catches 7 of 11. Armed
  2026-12-04 in the GPS-only reference files and 2026-12-06 in the GPS + Galileo ones; GPS L1/L2 only.
- **dates:** 2026-12-03 (pre-registration; build, stage 1, correction (a), reading (b) and stage 2 the same night).
- **knobs / posture:** `estimation.cycle_slip.gf_jump_m` = 8 armed 2026-12-04 in the GPS-only lineage (the
  author's "Yes, arm it"; section in card GFU2) and 2026-12-06 in the GPS + Galileo reference files; ledger ARMED;
  loader default 0, off and byte-identical.
- **code:** branch `qc/gfu-user-gf-jump-2026-12-03`, worktree `D:/GnssProcessorSupport/worktrees/gfu`, from
  `int/2026-12-01` at d9bd141 (the merge round of 2026-12-03 evening, which holds cards NIW and L5T2).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gfu*`; scripts `D:/GnssProcessorSupport/gates/gfu/`.
- **source:** the managing session's order of 2026-12-03 evening (`local_b007c645`): "the ionosphere-aware 30-second
  geometry-free jump test of your cards GFI and GFI2 ... for TWO carriers at the user, in the user's slip seam beside
  your three-carrier test"; card HWL section 2.1 (`docs/cards/user-ar/HWL-HOLDS-THAT-GO-WRONG-LATER.md` on branch
  `user/iono-row-gm-r2-2026-12-03` at 7453a97, not yet on the integration branch).

**Outcome.** Closed: the chosen form (the exact null law, m = 8 by the key, a floor on the MW term at one model unit; no GF floor, since the model's phase sigma is a safe weight, not the receiver's noise) is built and run. Stage 1 of record, on a current simulator network: single-carrier slips 18 of 18, (1,1) 8 of 9, 2 flags on the clean file, 0 wrong held; a pivot flag costs every hold for about 21 minutes at 1 to 3.5 cm (the response's stated cost). On the 85 starts: 0 held integers changed, 7 of 11 jumps caught (felt still: 1 of 7), 56 flags on held satellites, 32 pivot flags, hold share after minute 60 down 1.9 points, at a cost of 0.6 cm in the median at the epochs concerned, while the epochs above 50 cm fall from 39 to 0. Level ruled 1e-3 (12-04); the engine row at m 12 failed its pre-registered rule (card [GFU2](../../../cards/slip/GFU2-GF-JUMP-USER-M12-ROW.md)): the form of record is m 8 at 1e-3, closed. Armed 2026-12-04 in the GPS-only reference files at 8 (card GFU2, section of the arming); the user reference row is now `agu3_r5j`. Armed in the GPS + Galileo reference files on 2026-12-06; no Galileo satellite is tested.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. The test (pre-registered)

Per GPS or Galileo satellite with phase on two bands (GPS L1/L2, Galileo E1/E5a: the first two phase signals of
different bands the user models), with GF = lambda1 L1 - lambda2 L2 and MW the Melbourne-Wubbena combination of the
same two bands with their codes, at each 30 s epoch:

- **Terms.**
  - Geometry-free: r = d(t) - d(t_c), d the one-epoch GF step and t_c the arc's last clean step (card GFI's arc,
    continuity and re-seed rules, the same functions `gfArcJumpAdvance` and `gfArcJumpSettle`). The receiver clock,
    geometry and troposphere cancel in GF; the linear part of the ionosphere's change cancels in r.
  - Wide lane: the one-epoch MW step.
  - Ionosphere-free: absent (the user has no ionosphere-free time-difference detector).
- **Scale of each term.**
  - Warm (the satellite holds m unflagged values of the term): its own mean square, r over the thin-shell slant factor
    M and then times today's M; Student t with m degrees of freedom. Flagged values never enter it.
  - Cold (fewer than m values): the receiver's small cross-section (`crossSectionSmallTest`, the cold form of the
    user's three-carrier test): the term over its unit against the mean of the receiver's other satellites' values,
    scaled by their pooled spread over the last 10 epochs with the tested satellite left out, Student t at the pool's
    degrees of freedom; at least 3 values in the epoch.
- **Decision.** The p-value of the joint statistic T over the 24 integer pairs nearest no slip
  (`gfArcJumpHybridPValue`, the network's function), alpha = 1e-3 (`kGfArcJumpHybridAlpha`, not fitted). A flag is
  p < alpha with T > 0: a slip explains the step better than no slip. With one term (no code, or no MW history), every
  step is explained by some pair to a few millimetres, so the rule is then p < alpha.
- **m.** The network's derived value, m = 4 (card GFI2), is the one graded. No other m is tried unless the grade below
  fails on detection or on the null.

## 2. The response (pre-registered)

Reset, not repair. The geometry-free change cannot say which carrier slipped, so both ambiguities of the pair are reset
(`StateManager::resetAmbiguity`, the slip detectors' own response). A satellite's other phase signals (L5) are not
touched by this test.
- **A held satellite.** Its holds leave with the reset (the decoupling edge), counted per satellite with identity
  (satellite, epoch, the held pairs it belonged to). The re-coupling edge is its return to the held set, counted with
  the epochs it took.
- **The partner rule** (`refloat_partner_signal`): both primary keys restart together, so the rule does not answer for
  that satellite on two bands; on three bands the third signal's age requests a refloat of that satellite only. The
  resolver forgets the held pairs that name the reset satellite (as sat_i or as the reference). A reset of a float
  satellite that is not the resolver's reference therefore releases no other satellite's hold: checked by run, from the
  held set before and after each flag.
- **The pivot** (the between-satellite pivot) and the resolver's reference are reset like any satellite (the MW
  mandate's practice); such flags are counted separately with identity.

## 3. The grade (pre-registered)

Stop on one wrong held integer.
1. **Unit cases.** Slips (1,0), (0,1), (1,1) flagged; the null not flagged; the warm and cold forms; the response
   (both carriers reset); key off byte-identical.
2. **Truth bed** (SZZ000SIM on the simulator, the GPS-only network `_rap_gps0_s_6`, the reference user's keys): RINEX
   copies with persistent, unflagged slips of each class on chosen satellites at separated epochs, and the null copy.
   Per class: which injections are flagged at their epoch; every held integer right against the truth; the false-alarm
   rate per 1,000 tested satellite-epochs on the null.
3. **The two WUH2 starts** of card HWL (days 144 and 145, the reference row's keys): the slip flagged at 05:23:30 on day
   144 and 05:38:30 on day 145; the 3D error under 20 cm through the event; the held integers unchanged.
4. **The 85 reference starts** (17 receivers, days 143 to 147) against `agu3_rpbx`, same engine for the control:
   flags per 1,000 tested satellite-epochs by receiver and elevation band; wrong-looking holds (3 in the reference);
   first hold; time to 10 cm; hold share; 0 differing held integers; UTQI00USA and the day-146 ionospheric burst named
   separately.

## 2026-12-03 (night): stage 1, the truth bed fails the decision rule; the 85 starts are not run

**Build.** Branch `qc/gfu-user-gf-jump-2026-12-03` over d9bd141; one Release engine (unity),
`D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_gfu1.exe`, sha256[:16] 2db8fad278f23864. The key
`estimation.cycle_slip.gf_jump_m` (0 off; the arms use 4). The user test is **GPS L1/L2 only**: the joint grid of card
GFI2 (`gfArcJumpJointGrid`) holds the GPS L1/L2 wavelengths, so Galileo E1/E5a is not tested (section 1 named both).
Code in `src/core/realtime/RealTimeEngineSlipQc.cpp` (`gfJumpTest_`, `gfJumpRespond_`), counters in
`include/realtime/GfJumpUser.hpp`, the run-end line "Geometry-free jump test" in the replay, closed-loop and real-time
reports.

**How the threshold is set.** Per GPS satellite with L1 and L2 phase and code: the GF term r = d(t) - d(t_c) (the 30 s
GF step against the arc's last clean step) and the one-epoch MW step. A term's scale is the satellite's own RMS of its
last m = 4 unflagged values (the GF values divided by the thin-shell slant factor M at 350 km and multiplied by today's
M), with Student t at m degrees of freedom as its null law; before an arc has m values the term is scaled by the
receiver's small cross-section of the epoch's other satellites (card GFI2's `crossSectionSmallTest`, at least 3 others
over 10 epochs, its fitted Student law and the leave-one-out factor). The statistic is card GFI2's: the union bound over
the 24 nearest integer pairs (n1, n2), with the terms' Welch-Satterthwaite law; a flag is p < alpha = 1e-3 with a
positive pair statistic. With 4 degrees of freedom a single term needs |t| above 8.61 at 1e-3 two-sided; the union
bound over the pairs raises the effective bar to about 13 (the truth bed's misses and catches place it between 12.0
and 15.5).

**The 30 s ionosphere at low elevation.** On the simulator's clean file (`stat_offline.py`, no flag removed) the
median |r_GF| grows from 0.12 cm at 70 to 90 degrees to 0.45 cm at 10 to 20 degrees (95th percentile 1.51 cm), and the
own GF scale follows it (median 0.60 cm, 5th percentile 0.22 cm at 10 to 20 degrees). One (1,1) slip moves GF by
lambda1 - lambda2 = -5.39 cm and MW by nothing, so at 10 to 20 degrees it stands at t of about 9 against a bar of about
13: below the size this test detects with m = 4. One (1,0) or (0,1) slip moves GF by +19.03 or -24.42 cm and MW by
86.2 cm, far above the bar. On the real WUH2 arc of G25 (15 degrees, a tracking-disturbed satellite) the own GF scale
reaches 2.3 to 3.0 cm, and HWL's one-cycle L1 jump (21.5 cm in GF) stands at t = 9.4 (`wuh2_offline.py`).

**Truth bed** (SZZ000SIM, 03:00 to 06:00, the GPS-only network `_rap_gps0_s_6`, the reference user's keys; nine
unflagged persistent slips per class at separated epochs, signs alternating; key 4 against key 0 on the same engine;
`grade_gfu.py sim`, `grade_sim.txt`):

| class | caught at the epoch | held link-epochs (key 4 / key 0) | wrong against truth |
|---|---|---|---|
| (1,0) | 9 of 9 | 362 / 0 | 0 |
| (0,1) | 9 of 9 | 362 / 0 | 0 |
| (1,1) | 5 of 9; missed G19 (14.7 deg, warm t_GF -12.0), G15 (14.5, +9.7), G29 (37.2, -11.0), G23 (13.0, +7.5) | 0 / 0 | 0 |
| null | (no slip) 6 flags in 2,928 tests | 836 / 834 | 0 |

The six flags on the clean file (the same six in every key-4 arm) are all in the **cold form** on arcs younger than
m + 1 epochs, all at 10 to 19 degrees (G10 03:01:30 at the run start, G29 04:12:30, G28 04:51:30, G01 05:40:00,
05:40:30 and 05:41:30 on rising arcs), with pairs in the wide-lane direction ((+18,+14), (+9,+7), (-14,-11), (+4,+3):
GF near zero, 2 to 4 wide-lane cycles). The rising satellite's MW step (1.5 to 3.5 m at 10 to 11 degrees, code
noise) is judged in the cross-section scale that the higher satellites set (their MW steps are 0.2 to 0.5 m): the
cross-section treats the satellites as exchangeable and the MW term carries no elevation unit. Every flag was of a
float satellite; none released a hold.

**WUH2 starts** (`grade_gfu.py wuh2`, `grade_wuh2.txt`; card HWL's reader `hwl_grade.py`):

- Day 144: G25 flagged at 05:23:30 (r +0.1905 m on a 1.17 cm own scale, p 2.7e-05), both carriers reset; 3D maximum
  over the next 20 minutes 15.5 cm (key 0: 40.9 cm over -5 to +30 minutes, key 4: 21.7 cm over the same span); one
  wrong-hold episode left (card HWL's rule: from minute 71.5 for 7.5 minutes); held integers equal to key 0 (3,218
  link-epochs in both, 0 differing). 31 flags in 2,905 tests, 27 of them at 10 to 20 degrees; 2 on held satellites
  (G05 04:34:00, G17 04:39:00), each leaving the held set with its identity.
- Day 145: the jump at 05:38:30 is **not flagged** (own GF scale 2.27 cm from G25's disturbed arc, t 9.4), but G25 was
  reset six times between 04:37:30 and 05:21:30 by real GF steps of 0.11 to 0.78 m, and the 3D maximum over the next 20
  minutes is 10.2 cm (key 0: 58.1 cm); no wrong-hold episode; held integers equal to key 0 (3,162, 0 differing). 17
  flags in 3,006 tests, all at 10 to 20 degrees.
- HWL's second day-144 jump (05:46:00) stands at t -7.8 offline: not flagged.

**Decision.** The managing session's rule for stage 1 ("every injected jump of one cycle caught at the epoch, no
detection on the clean bed. If a jump is missed or the clean bed fires, stop and report with the statistic's values; do
not loosen a constant") is not met on both counts: four (1,1) slips missed and six detections on the clean bed. No
constant was changed and the 85 starts (`_rap_gfu4_<doy>_<site>`, made) were not queued. Two structural causes, each
named for the author's or the manager's ruling rather than fixed here: (a) the cold form's MW term has no elevation
unit, so a low rising arc is judged against high satellites' code noise; (b) with m = 4 the Student tail and the union
bound put the bar near t = 13, above a (1,1) slip at low elevation and above a one-cycle jump on a disturbed arc. No
wrong held integer appeared in any run.

## 2026-12-03 (night, later): correction (a), the reading of the bar (b), the field flags (c), stage 1 again

**The managing session's ruling (20:10).** The single-carrier class the field shows is caught; the (1,1) class was an
addition and its misses do not fail the order; the clean-bed rule becomes: a count consistent with the level (here the
binomial 99 % bound at alpha 1e-3) and not gathered in one form or one elevation class. (a) The MW term is compared in
the unit of the user's own stochastic model; (b) no change of m or of the level in the engine, first a reading of the
alternatives offline; (c) the field flags split by form and against the nearest pair.

**(a) The model unit of the MW term.** The unit of the MW term is now the standard deviation of one MW value under the
user's stochastic model at the satellite's elevation, propagated from the four signals' variances that PppModel
writes (`PppObservation::variances`: elevation-amplified; a code signal the user does not model takes the variance of
its band's modelled code); without the variances the MW term is left out. The same absence was in the warm form (its
MW history kept metres across elevations), and the one change covers both: the MW values in the arc's history and in
the cross-section are unit-free, as the GF values are in the slant factor. Commit 3c26ecf; engine
`gnss_processor_gfu2.exe` (sha256[:16] 05438c144943fb51, unity Release). Unit cases: the (1,1) case runs on a quiet
arc (0.5 mm phase noise; at 2 mm it stands at t of about 8, below the bar, which (b) reads); a new case raises a
satellite with ten times the others' code noise 20 times: with a true model variance its cold tests flag at the level
(at most 2 of about 60), with a variance claiming the others' sigma (every satellite in one unit, the form before
(a)) they flag at least 10 times. The named Debug suite (gf_jump, three_carrier, config dump, retired keys): 31 of 31 passed.

**Stage 1 again (engine after (a)).** Simulator, key 4, same files and grader as above (`grade_sim2.txt`):

| class | caught at the epoch | flags not at an injection | held link-epochs | wrong |
|---|---|---|---|---|
| (1,0) | 9 of 9 | 1 (G28 04:51:30, 10 deg, cold, p 8.5e-4) | 362 | 0 |
| (0,1) | 9 of 9 | 1 (the same) | 362 | 0 |
| (1,1) | 5 of 9 (G19, G15, G29, G23 missed, as before) | 1 (the same) | 0 | 0 |
| null | (no slip) 0 flags in 2,929 tests | 0 | 834 | 0 |

The clean file meets the corrected rule (0 against a bound of 8; no class or form gathers flags). The flag of G28 at
04:51:30 appears only in the slipped files: removing a flagged satellite from the cross-section pool of that epoch
changes the pool that G28's young arc is judged in (p 8.5e-4, a float satellite, no hold touched).

WUH2 (`grade_wuh2b.txt`, card HWL's reader): day 144, G25 flagged at 05:23:30 as before, 26 flags (31 before (a)), the
3D maximum over the next 20 minutes 15.8 cm (key 0: 40.9 cm over -5 to +30 minutes), one wrong-hold episode left
(minute 71.5, 7.5 minutes), held integers equal to key 0 (3,218, 0 differing). Day 145, the 05:38:30 jump still not
flagged, 14 flags (17 before), the 3D maximum 9.7 cm (key 0: 58.1 cm), no wrong-hold episode, held integers equal to
key 0 (3,162, 0 differing).

**(c) The field flags after (a)** (`field_flags.py`, `field_flags.txt`). A flag is called slip-like when the GF step
stands beyond 3 scales and the best pair explains both terms within 3 scales, tail otherwise. Day 144: 26 flags, 19
in the cold form (all slip-like) and 7 in the own variance (5 slip-like, 2 tail). The 2 tail flags are G05 at 04:34:00
and 04:34:30 (32 degrees, held, holds released with identity): GF steps of 0.4 and 0.8 cm (t 1.6 and 3.0), MW steps of
+70 and -64 cm against an own MW scale of 3.1 cm, a code jump of a satellite whose recent MW steps were nearly
constant (the code of this receiver looks smoothed: four one-epoch MW steps with an RMS of 3 cm at 32 degrees, where
the model gives tens of cm). That is a null law too thin in the field: the own MW variance of a time-correlated code is
not the variance of a code jump. Day 145: 14 flags, 7 cold and 7 own, all slip-like (GF steps of 5.4 to 77.6 cm on
G25, G17, G09 and G04, the arcs card HWL names as disturbed). Every flag on both days but the two of G05 is at or below 21.2
degrees. The split is weak evidence: on the simulator's clean file, 1 or 2 of each form's false flags also look
slip-like (the pair lattice is dense when the MW scale is near one metre), so it bounds the tail, it does not prove
the slips.

**Other instruments of the reference user at a (1,1) slip.** The pre-update innovation screen
(`processing.innovation_screen`) is not armed in `agu3_rpbx`. The post-fit test with innovation identification
(`estimation.innovation_identification`) is armed and in the (1,1) run acted at no epoch: "360 epochs tested, 0 with
a satellite clear; post-fit actions on the named satellite 0". Melbourne-Wubbena is blind to (1,1) by construction.
No instrument of the reference user sees the four missed (1,1) slips (10.7 cm in the ionosphere-free phase each).

**(b) The reading of the bar** (`forms_offline.py`, `forms_offline.txt`, `power_offline.py`, `power_offline.txt`; no
build). The engine is ported in Python (arcs, references, re-seed, own scales, the small cross-section and its rounds,
the union-bound p); the port reproduces the engine as built on all four simulator files and both WUH2 days (the same
catches and misses, the same 31 and 17 WUH2 flags; on the simulator one extra cold flag in the run's first minute) and
the engine after (a) exactly (form F1 below). Forms:

- F1: m = 4, the union bound over the 24 nearest pairs (the shipped form, after (a));
- F2: m = 4, the exact null law of the largest pair statistic (Monte Carlo of the two Student terms, 40,000 draws,
  where the union bound gives p < 0.05);
- F3a, F3b: m = 8 and 12 under F2;
- F4: m = 4, the own values pooled with the epoch's cross-section of the other satellites in the units of (a) (sum of
  squares about zero, m + others degrees of freedom; no separate cold form), p as in F2.

Catches and flags (clean-file bound 8 for about 2,937 tests; per elevation class the bound is 3 or 4):

| form | null flags (classes 10/20/30/50) | (1,0) | (0,1) | (1,1) | WUH2 144 flags (slip-like / tail), HWL caught | WUH2 145 flags, HWL caught |
|---|---|---|---|---|---|---|
| F1 | 0 (0/0/0/0) | 9/9 | 9/9 | 5/9 | 26 (24/2), 1 of 2 | 14 (14/0), 0 of 2 |
| F2 | 6 (2/1/3/0) | 9/9 | 9/9 | 8/9 | 30 (24/6), 1 of 2 | 17 (16/1), 0 of 2 |
| F3a | 3 (1/1/1/0) | 9/9 | 9/9 | 8/9 | 29 (27/2), 2 of 2 | 26 (24/2), 2 of 2 |
| F3b | 5 (2/1/1/1) | 9/9 | 9/9 | 8/9 | 34 (31/3), 2 of 2 | 32 (29/3), 2 of 2 |
| F4 | 4 (3/1/0/0) | 9/9 | 9/9 | 9/9 | 35 (32/3), 2 of 2 | 32 (32/0), 2 of 2 |

The bar (the |y / s| of a GF-only step with the MW step at zero at which p = 1e-3) and the detectable GF step at power
0.8 (a GF-only jump, the (1,1) direction), by elevation class, at the noise measured on each bed (robust sigma of the
GF term: simulator 0.69 / 0.43 / 0.27 / 0.21 cm, WUH2 about 2.2 / 0.84 / 0.50 / 0.34 cm for 10-20 / 20-30 / 30-50 /
50-90 degrees):

| form | bar in t (sim, by class) | detectable GF step, sim (cm) | detectable GF step, WUH2 144 (cm) | power of (1,0) at WUH2 10-20 deg |
|---|---|---|---|---|
| F1 | 11.6 / 13.1 / 14.9 / 14.3 | 9.6 / 6.9 / 4.6 / 3.8 | 25.5 / 12.1 / 8.7 / 5.6 | 0.47 |
| F2 | 9.7 / 10.1 / 10.5 / 10.3 | 8.1 / 5.1 / 3.6 / 2.6 | 27.2 / 10.2 / 6.8 / 4.1 | 0.45 |
| F3a | 5.8 / 5.6 / 6.2 / 7.4 | 4.8 / 2.8 / 2.0 / 1.7 | 15.5 / 5.7 / 3.6 / 2.4 | 0.97 |
| F3b | 4.9 / 4.8 / 5.8 / 7.1 | 4.0 / 2.4 / 1.8 / 1.7 | 13.0 / 4.7 / 3.1 / 2.1 | 1.00 |
| F4 | 5.0 / 4.8 / 5.8 / 7.1 | 4.2 / 2.4 / 1.8 / 1.6 | 12.9 / 4.8 / 3.1 / 2.1 | 1.00 |

(The power reading draws the scales from their chi-square law and uses the exact law's critical value at the class's
nominal scales; F4 is read with 12 degrees of freedom, m plus 8 others, which makes it equal to F3b in this idealized
reading: the two differ where the arcs are not exchangeable, as at WUH2's disturbed arcs.) A (1,1) slip is 5.39 cm:
detectable under F3a, F3b and F4 above 20 degrees on both beds, under F1 only above 30 degrees on the simulator; at
WUH2's 10-20 degree noise no form detects it (12.9 cm at best). A one-cycle L1 slip (19 cm in GF, 86 cm in MW) at
WUH2's low elevation is caught about half the time by F1 and F2 and nearly always by F3a, F3b and F4: the shipped form's
field misses (HWL's 05:46:00 on day 144, 05:19:30 and 05:38:30 on day 145) are this power, not an anomaly of one arc.

**What the 30 s ionosphere does at low elevation.** It sets the GF term's noise, not its law: on the simulator the
robust sigma of r grows from 0.21 cm above 50 degrees to 0.69 cm at 10 to 20 degrees; at WUH2 from 0.34 to about 2.2 cm.
The bar in t is a property of the law (degrees of freedom and level) and does not move with elevation; the detectable
size in metres grows with the noise, by a factor 3 (simulator) to 7 (WUH2) from the zenith band to the lowest band.

**Read for the choice.** The union bound costs about 30 % in t over the exact law (F1 against F2), and the exact law
alone keeps the clean file inside the level (6 against 8, but 3 of the 6 in the 30-50 degree class against a bound of
4). Degrees of freedom are the larger lever: m = 8 halves the bar (about 6) and m = 12 or the pooled scale bring it
near 5. With them the field flags at WUH2 rise from 26 / 14 (F1) to 29 to 35 / 26 to 32, about nine in ten of them
slip-like on the weak test above, and every HWL jump at WUH2 is caught; on the clean file F3a holds 3 flags, F4 4 (3 of
them at 10 to 20 degrees, the class's bound). No choice is made here.

## 2026-12-03 (night, last): stage 2, the 85 starts after (a)

**Runs.** The 85 starts of `agu3_rpbx` with the key at 4 on the engine after (a) (`gnss_processor_gfu2.exe`), tags
`_rap_gfu4_<doy>_<site>` under `D:/GnssProcessorSupport/runs_gps`, one-slot tickets at priority 06
(`queue_stage2.sh`, `queue_stage2.txt`: 85 of 85 exit 0). A first batch failed at once (every command path held a
carriage return from a shell here-document) and was queued again; the line also waited behind a one-slot unit
ticket ahead of it (the queue runs one build-class ticket at a time, so the head of the line holds the rest). The
control is `agu3_rpbx` itself (same build lineage, key 0). Grader `grade_gfu.py set gfu4 agu3_rpbx`, output
`grade_set.txt`.

**The row against `agu3_rpbx`** (medians over the 85 starts; hold share pooled after minute 60):

| | wrong-looking holds | first hold (min) | to 10 cm (min) | to 5 cm (min) | settled (cm) | hold share after minute 60 |
|---|---|---|---|---|---|---|
| `agu3_rpbx` | 3 (144_wuh2 04:11:30, 15 ep; 144_wuh2 05:23:30, 11 ep; 145_wuh2 05:38:30, 15 ep) | 59.5 | 40.8 | 55.0 | 2.40 | 78.2 % |
| `gfu4` | 1 (144_wuh2 04:11:30, 15 ep, also in the control) | 59.5 | 41.5 | 56.5 | 2.41 | 77.0 % |

**Integers.** Held integers in both runs: 241,923 link-epochs, 0 differing in the frame-free comparison
(`g2_integrity.compare`). No wrong held integer the reference does not have: the stop rule did not trigger. The two
wrong-looking holds the arm removes are the two HWL jumps at WUH2 (day 144 05:23:30, caught at its epoch; day 145
05:38:30, not caught at its epoch, the hold avoided by the earlier resets of the same arc).

**Catches against the 11 jumps of `scan_jumps.csv`** (card HWL's scan of the field set): 3 of 11.

| start | satellite, carrier | epoch | elevation (deg) | jump (cycles) | GFU |
|---|---|---|---|---|---|
| 145_utqi | G19 L2W | 04:05:00 | 13.9 | -1.05 | caught, p 5.2e-21, pair (+0,-1) |
| 143_wuh2 | G25 L1C | 05:48:00 | 15.2 | +1.04 | missed |
| 144_wuh2 | G25 L1C | 05:23:30 | 16.5 | +0.96 | caught, p 2.7e-05, pair (+10,+7) |
| 144_wuh2 | G25 L1C | 05:46:00 | 15.0 | -0.96 | missed |
| 145_wuh2 | G09 L1C | 05:19:30 | 18.2 | +0.86 | missed |
| 145_wuh2 | G25 L1C | 05:38:30 | 15.3 | +1.03 | missed |
| 146_wuh2 | G09 L1C | 05:22:00 | 16.2 | +1.02 | caught, p 2.3e-04, pair (+5,+3) |
| 146_wuh2 | G22 L2W | 04:03:00 | 10.7 | -1.16 | missed |
| 146_wuh2 | G25 L1C | 05:37:30 | 15.0 | -0.99 | missed |
| 146_wuh2 | G25 L1C | 05:39:30 | 14.8 | +0.96 | missed |
| 147_wuh2 | G14 L2W | 03:17:30 | 11.5 | -0.88 | missed |

All 11 sit at 10.7 to 18.2 degrees. Ten are on WUH2, whose GF term at 10 to 20 degrees has a robust sigma of about
2.2 cm (reading (b)): the power of the shipped form F1 for a one-cycle L1 slip there is 0.47, and 3 of 11 is inside
what that power and the noise of single estimates allow. Two of the three catches report a far pair ((+10,+7),
(+5,+3)): the MW term at 15 degrees on this receiver is metres wide in the model's unit, so the pair lattice does not
name the carrier; the response (reset both carriers) does not depend on it. Under the forms F3a, F3b and F4 of reading
(b) the power at this class is 0.97 to 1.00.

**Flags** (367 in 279,924 tests, 1.31 per 1,000; 21 on held satellites, every release an event with identity):

- By elevation class (flags / tests, per 1,000): 10-20 deg 247 / 61,409 (4.02); 20-30 53 / 59,003 (0.90); 30-40 18 /
  49,382 (0.36); 40-50 22 / 42,865 (0.51); 50-60 15 / 31,187 (0.48); 60-70 9 / 19,907 (0.45); 70-80 3 / 11,956 (0.25);
  80-90 0 / 4,215.
- By receiver (per 1,000): wuh2 6.12, scrz 2.34, utqi 2.30, chti 1.46, bake 1.43, cedu 1.41, arht 1.36, kokb 1.35, pohn
  1.30, stpm 1.19, ascg 1.01, dav1 0.47, wtzz 0.45, badg 0.38, cibg 0.24, quin 0.20, harb 0.00.

Above 30 degrees the rate is below the level (0.25 to 0.51 per 1,000 against 1.0); at 10 to 20 degrees it is four
times the level, and WUH2 alone carries a quarter of the flags. This is the finding named in the ruling: the null law
of the own scale (m = 4 unflagged values of a time-correlated low-elevation GF and MW series) is too thin at low
elevation in the field, as the two tail flags of G05 at WUH2 already showed for the MW term (section (c) above). Part
of the low-elevation excess is slips (the 11 above and the disturbed arcs card HWL names); the split below bounds it.

**False detections, bounded.** A flag is counted false here when the control's single-difference phase innovation
(`sd_innov_phase_m` of the `agu3_rpbx` user, `_rap_ufcr_<k>`) has no step of 0.5 cycle or more at that satellite and
epoch: 301 of 367. The count is an upper bound, not a rate of false alarms: the control's innovation does not see a
GF-only (1,1) slip or a slip below half a cycle in the ionosphere-free phase, a flag after a reset compares a re-seeded
arc in the arm with an unreset one in the control (consecutive flags on one arc, for example scrz G08 05:07:00 to
05:13:00, count each epoch), and a step is unknown (nan) where the control has no row. By receiver: wuh2 74, scrz 30,
cedu 23, chti 24, pohn 23, utqi 23, kokb 20, stpm 18, arht 17, ascg 14, bake 11, wtzz 7, badg 6, cibg 5, dav1 3, quin 3.
Their cost is in the row: 1.2 points of hold share after minute 60 and 0.7 minute to 10 cm, with no integer changed.

**Named sets.** UTQI00USA (5 starts, 39 flags): 0 wrong-looking holds in both, to 10 cm 54.5 against 70.0 minutes (the
G19 L2W jump of day 145 caught). Day 146 with the reference posture (17 starts, 72 flags): 0 wrong-looking holds in
both, to 10 cm 41.5 against 41.0 minutes.

**Reading.** The test as built and corrected (F1 after (a)) is safe on the field set (0 integers changed, the two HWL
wrong-hold episodes removed, one equal episode left) and costs a little availability, but it catches only 3 of the 11
field jumps, all of which sit where its power is about one half. The choice of form from reading (b) (m, the exact law,
or the pooled scale) is the managing session's; any of F3a, F3b or F4 raises that power to near one and would also
raise the low-elevation flag rate, which this stage measures at four times the level already. No key armed.

## 2026-12-03 (late night): the form chosen (m = 8, the exact law, the MW floor) and its offline reading

**The choice** (the managing session, 21:06, after re-computing stage 2; the GF floor withdrawn at 22:05 after the
offline reading below): from table (b), the exact null law in place of the union bound, m = 8 (the key's value), and
a floor on the MW term's own scale. The engine change lands in the same commit as this section.

- **The exact law.** `gfArcJumpExactPValue` (`network/slip/GfArcJump.hpp`): where the union bound gives p below 0.05,
  the probability under no slip that the joint statistic reaches its value, integrated over the complement of the
  acceptance region of the 80 nearest integer pairs (one term: a closed interval of the Student t; two terms: the
  plane mapped by z0 = tan(theta), 4,096 nodes). Deterministic. With the IF term present (the network's three-term
  form) the union bound stands. Against a Monte Carlo of 40,000 to 60,000 draws of the statistic itself, the
  quadrature agrees within the sampling error at T from 25 to 69 (p from 2.3e-3 to 6.6e-5; the union bound 1.2 to 2.4
  times larger).
- **m = 8.** The shortest own history whose detectable GF step at 10 to 20 degrees lies below one L1 cycle in GF
  (19.0 cm): at power 0.8 and level 1e-3 (alpha of the test), at WUH2's measured noise of the GF term at that class
  (robust sigma about 2.2 cm), the exact law with m = 4 (F2) detects 27.2 cm and with m = 8 (F3a) 15.5 cm (table (b)).
  m = 12 (13.0 cm) is the next step and buys 2.5 cm more for a history half again as long.
- **The MW floor** (no number introduced; from the user's stochastic model, PppModel's variances as the user's
  observations carry them): the MW term's own scale in the model unit is at least 1 (in metres, at least the model's
  sigma of one MW value). A floored term shows form 'F' in the trace and counts in the run-end line.
- **No GF floor (proposed, read offline, withdrawn).** A floor on the GF term's own scale at the sigma of r under the
  user's phase model (six GF variances against the previous step, four after a flag) was ordered and withdrawn before
  the build. The user's phase sigma is a weight chosen to be safe, not the receiver's noise level: a floor taken from
  it sits above the real noise of r in every elevation class and blinds the test. Offline (table below) it binds in
  every own-scale test on the simulator, the single-carrier catches fall to 14 of 18 and the (1,1) class to 0 of 9;
  on the field it lies above even WUH2's measured noise of r (2.7 / 1.6 / 1.1 / 0.8 cm by class against 2.2 / 0.84
  / 0.50 / 0.34 cm) and catches 6 of the 11 jumps against 7 without it. Not to be proposed again in this form: a floor
  on the GF term needs a measured noise level of the receiver, not the model's weight.
- **(1,1) slips, a limit.** Under this form the simulator's (1,1) class is caught 8 of 9 (offline port, MW floor only; the
  shipped form 5 of 9). A (1,1) slip is 5.39 cm in GF and 0 in MW; at WUH2's 10 to 20 degree noise no form of table (b)
  detects it (12.9 cm at best). A finding for the author, not a build: the pre-update innovation screen of the user
  (`processing.innovation_screen`) is not armed in `agu3_rpbx` (absent from its `arm.json`, loader default off), so
  the GF test is the only per-satellite screen ahead of the update; the post-fit test with the innovation
  identification (`estimation.innovation_identification`, armed) acts after the update, and whether it sees a (1,1)
  slip is not measured here.

**The offline reading before the build** (`gates/gfu/form8_offline.py`, output `form8_offline.txt`, flags in
`form8_flags_gf_mw.json` and `form8_flags_mw.json`; the Python port of the engine, which reproduces the engine as built,
section (b), with the exact law, m = 8 and the floors).

Simulator (phase 0.003 m, code 0.3 m; four files of 2,937 tests; bound on flags not at an injection 8):

| floors | null flags | (1,0) | (0,1) | (1,1) | tests with the GF term at its floor |
|---|---|---|---|---|---|
| GF and MW | 2 | 6 of 9 | 8 of 9 | 0 of 9 | 2,832 of 2,937 own-scale tests (every one) |
| MW only | 2 | 9 of 9 | 9 of 9 | 8 of 9 | none (GF floor not applied) |

On the simulator the GF floor binds in every own-scale test: the user's model states 3 mm of phase noise over
sin(el) on each carrier (floor of r about 4.0 / 2.4 / 1.6 / 1.2 cm at 15 / 25 / 40 / 60 degrees), while the measured
noise of r on the simulator is 0.69 / 0.43 / 0.27 / 0.21 cm by class (table (b)), a factor five or more below. The
floor then sets the scale, and the Student law still counts eight degrees of freedom. The single-carrier catches fall to 14 of 18 (stage 1's bar is 18 of 18) and the (1,1) class to 0.

The 85 starts (field phase 0.002 m, code 0.3 m; 281,959 to 281,996 tests):

| floors | flags (per 1,000) | on held satellites | 10-20 deg: slip-like + tail (tail per 1,000) | tail at 10-20 deg off WUH2 (rule: 3 per 1,000) | catches of the 11 |
|---|---|---|---|---|---|
| GF and MW | 730 (2.59) | 46 | 410 + 62 (0.99) | 61 / 60,852 = 1.00: pass | 6 |
| MW only | 897 (3.18) | 110 | 456 + 72 (1.15) | 71 / 60,845 = 1.17: pass | 7 |
| shipped (F1, m = 4) | 367 (1.31) | 21 | | | 3 |

(A flag is slip-like when the pair it names explains the GF step within three of its sigma and the step exceeds three
sigma; tail otherwise.) The decision rule of the order passes under both; the build is the MW floor only. On the
field the GF floor (2.7 / 1.6 / 1.1 / 0.8 cm by class at 0.002 m phase) lies above WUH2's measured noise of r
(2.2 / 0.84 / 0.50 / 0.34 cm), so it raises the scale at most receivers and elevations and takes power: 6 of 11
against 7. Missed under both: 146_wuh2 G22 L2W 04:03:00 (10.7 deg), 146_wuh2 G25 L1C 05:37:30 and 05:39:30 (15.0 and
14.8 deg), 147_wuh2 G14 L2W 03:17:30 (11.5 deg); the GF floor also misses 144_wuh2 G25 L1C 05:46:00. SCRZ's tail at 10
to 20 degrees (12.6 to 13.0 per 1,000) is the one receiver far above the level.

## 2026-12-03 (late night, later): stage 1 of record on a current simulator network, the response's stated cost, stage 2 of the chosen form, the level read offline, SCRZ's tail

Engine `gnss_processor_gfu8.exe` (Release, `-Unity`, the sources of 2682f96 and 7a4e9b6; unit cases of the exact law and
the MW floor 38 of 38 passed). Every arm is the reference user's with only `estimation.cycle_slip.gf_jump_m` changed (8;
the control 0, same engine). Tools and outputs: `D:/GnssProcessorSupport/gates/gfu/` (`grade_gfu.py`, `make_stage1r.sh`,
`stage1r_*.txt`, `level_offline.py`, `scrz_tail.txt`).

**Note on the earlier simulator tables (appended; nothing above is changed).** Every truth-bed and pivot table of this
card before this section, including those of the section "the form chosen", was replayed on `_rap_gps0_s_6`, a network
written before card DHH was armed (`network.datum_change_mark_scope` at its default "all"). At 04:42:30 its GPS clock
pivot hands over and the wire marks every phase bias of every GPS satellite; the user resets every ambiguity, as the
wire declares, and holds nothing for about 67 minutes after. Those tables are therefore read on a stale base: their
detections stand (the test reads only the user's own observations), their hold counts and 3D errors after 04:42:30 do
not. The stage 1 of record is the one below.

**Stage 1 of record.** The simulator network `_rap_usd_s_6` (scope "clock"; it differs from the GPS-only reference file
only in user keys and thread counts), whose `products.txt` is byte-identical to that of `_rap_sb1203_m1203r3_s_6`
(sha256 1e7fd4633b73b86defc4...), so the grade holds for either name. The user arms replay it through
`network.closed_loop.replay_products_path` (16 arms: three slip classes and the clean file, four pivot cases, each at key
8 and key 0).

Grading rule for "wrong held". The earlier grader picked, for each satellite and epoch, the ambiguity of least variance
as the held one. On this bed every single-difference ambiguity carries the same variance (2.24e-4 m^2), so the tie rule
counted float ambiguities as held: in the (1,1) arm it counted 42 samples of G23, which carries the one missed (1,1)
slip, left the held set at 05:03 and never rejoined it. The grade below counts only the satellites in the resolver's
own held set (its HELDSET join and leave lines). Both rules are listed.

| arm | GF flags | held link-epochs (held set) | wrong (held set) | wrong (variance rule) |
|---|---|---|---|---|
| clean, key 8 | 2 (bound 8) | 2,246 | 0 | 0 |
| clean, key 0 | 0 | 2,296 | 0 | 0 |
| (1,0), key 8 | 11; 9 of 9 at the injection | 1,784 | 0 | 0 |
| (0,1), key 8 | 11; 9 of 9 | 1,784 | 0 | 0 |
| (1,1), key 8 | 10; 8 of 9 (G23 05:25:00 missed) | 1,782 | 0 | 42 (the tie artifact) |
| (1,0), (0,1), (1,1), key 0 | 0 | 0 | 0 | 0 |

Single-carrier catches 18 of 18; the clean file consistent with the level and not gathered (2 flags in 2,929 tests,
G28 04:51:30 at 10 degrees and G24 05:32:00 at 31 degrees); 0 wrong held. With the key at 0 the three slip classes
hold nothing at any epoch: the undetected slips keep the ambiguities from passing the fixing tests, and the 3D error
after each injection reaches 47 to 132 cm.

**The pivot case** (gps-user's card GL5U3 section 8: G12, the BSSD pivot, +1 / -1 on L1C and on L2W at 04:15:00):

| case | key 8: flag | key 8: held set | key 8: 3D max 30 min, at end | key 0: held set, wrong | key 0: 3D max 30 min, at end |
|---|---|---|---|---|---|
| L1 +1 | 04:15:00, pair (+1,+0) | 1,786, 0 wrong | 3.5 cm, 2.3 cm | 1,558, 46 wrong | 85.0 cm, 26.1 cm |
| L1 -1 | 04:15:00, (-1,+0) | 1,786, 0 | 3.5, 2.3 | 10, 0 | 129.8, 28.7 |
| L2 +1 | 04:15:00, (+0,+1) | 1,786, 0 | 3.5, 2.3 | 10, 0 | 105.5, 29.1 |
| L2 -1 | 04:15:00, (+0,-1) | 1,786, 0 | 3.5, 2.3 | 700, 3 | 87.9, 22.5 |

With the key at 8 the flag resets G12's rows and the BSSD pivot hands over to G25 in the same epoch; every hold was
differenced against G12, so all four leave at once and return after about 21 minutes (26 epochs), while the error
stays at 1 to 3.5 cm and is back under 5 cm within one minute. With the key at 0 the pivot stays G12 until 05:32:30,
the error is never back under 5 cm, and in two of the four cases the user holds wrong integers (46 and 3 held
samples against truth).

**The response's stated cost** (the managing session, 22:40). A flag on the pivot costs every hold for about 21
minutes, at 1 to 3.5 cm of 3D error, against 80 to 130 cm for at least 27 minutes, and wrong held samples, without the
test. For a response that resets rather than repairs, this is the accepted trade: the pivot's slip cannot be repaired
in place without knowing its size, and every pair differenced against it inherits it.

**04:42:30 on the earlier base** (from the integration session's note `sim_holddrop_0442_2026-12-03.md`, read only):
the drop of every hold at 04:42:30 in the gps0-based arms is the pre-DHH wire's over-declaration (scope "all") at the GPS
clock-pivot handover, not the GF test; on scope "clock" networks no user drops there, and the rebased arms above hold
through that epoch.

**WUH2, days 144 and 145** (field, `agu3_rpbx` base, unaffected by the simulator base): day 144 caught at 05:23:30
(G25, pair (+10,+7)), 3D max from 5 minutes before to 30 minutes after 20.8 cm against 40.9 cm in `agu3_rpbx`, 27
flags (25 of them at 10 to 20 degrees); day 145 caught at 05:38:30, 9.7 cm against 58.1 cm, 25 flags. No differing
held integer against the reference on either day.

**Stage 2: the 85 starts** (`_rap_gfu8_<doy>_<site>`, 16 sites on 2026 days 143 to 147, the reference user `agu3_rpbx`
with the key at 8; graded against `agu3_rpbx` and against the shipped form's arms `_rap_gfu4_*`; `set8_gfu8.txt`). Every
start exits 0 (144_harb failed once at launch, 0xC0000142 before any output, and was re-run).

| | `gfu8` (m 8, exact law, MW floor) | `gfu4` (shipped F1) | `agu3_rpbx` (key 0) |
|---|---|---|---|
| settled 3D (median) | 2.48 cm | 2.41 cm | 2.40 cm |
| time to 10 cm / 5 cm (median) | 41.5 / 57.2 min | 41.5 / 56.5 min | 40.8 / 55.0 min |
| first hold (median) | 63.0 min | 59.5 min | 59.5 min |
| hold share after minute 60, pooled | 76.3 % | 77.0 % | 78.2 % |
| wrong-looking holds | 1 (144_wuh2 04:11:30) | 1 (the same) | 3 (the same, 144_wuh2 05:23:30, 145_wuh2 05:38:30) |
| held integers differing from the control | 0 of 227,882 (against `agu3_rpbx`), 0 of 226,625 (against `gfu4`) | | |
| GF flags | 759 | 367 | |
| flags on held satellites (slip-like + tail) | 56 (42 + 14) | 21 (5 + 16) | |
| flags on the pivot | 32 | 10 | |
| other satellites leaving the held set after a flag of a held / float satellite | 72 / 49 | 11 / 25 | |
| catches of the 11 | 7 | 3 | |
| of the 7 felt in `agu3_rpbx`, still felt | 1 (146_wuh2 G25 05:37:30) | 3 | |

No wrong held integer the reference does not have: the stop rule is not met. The one wrong-looking hold (144_wuh2
04:11:30, 15 epochs) is in all three; the chosen form removes the two others of the reference.

Hold share after minute 60 by start, arm minus `agu3_rpbx` (points): median 0.0; the ten lowest 143_utqi -61.2,
145_dav1 -57.5, 143_bake -33.8, 143_dav1 -30.0, 147_arht -26.7, 146_bake -22.9, 147_bake -21.7, 147_dav1 -19.6,
144_bake -14.2, 144_badg -12.5; the five highest 147_ascg +11.7, 143_wuh2 +20.8, 147_chti +25.0, 145_bake +51.7,
147_utqi +52.5. Against `gfu4` the median is also 0.0 (lowest 143_utqi -61.2, 145_dav1 -57.5; highest 145_quin +58.3,
147_utqi +52.5).

Where the losses come from. Flags on the pivot rise from 10 to 32, and a pivot flag costs every hold of the start
for about 21 minutes (the stated cost above); the other satellites leaving the held set after a flag of a held one rise
from 11 to 72. 145_dav1 (100 % to 42.5 %): the pivot G20 is flagged at 69.8 degrees (GF -4.8 cm at a scale of 0.74 cm,
pair (+1,+1)) together with G22, and every hold leaves at the census. 143_utqi (61.2 % to 0): the control's first hold
is at 04:46:00; the arm flags float satellites at 04:08:00 (the pivot G04, 57.7 degrees, GF 0.75 cm at a scale of
0.27 cm with an MW step of 5.4 scales), 04:15:00 and 04:46:00 (G31 at 43 and 36 degrees, GF -1.6 and -3.1 cm at 0.24
and 0.30 cm) and holds nothing before the run ends at 06:00. Whether these are real slips at UTQI and DAV1 is not
known (no truth on the field); they are slip-like by the classifier (the named pair explains the GF step).

Flags on held satellites (56): 42 slip-like, 14 tail; held again after a median 8.5 minutes (10 % to 90 %: 5.5 to 29.0),
15 not held again before the run ends (the shipped form: 21, 5 slip-like and 16 tail, median 6.5 minutes, 6 not held
again). The 14 tail flags on held satellites: 143_bake G26, 143_cedu G20, 143_chti G02, 143_harb G05, 144_ascg G23,
144_badg G11 and G25, 144_chti G08, 144_harb G23, 145_cedu G17, 146_badg G09, 147_badg G21, 147_scrz G02, 147_cibg G21;
12 of them name the pair (+9,+7) or (-9,-7) (the others (+5,+4) and (+14,+11)). That pair moves GF by 3.3 mm and the
wide lane by 2 cycles (1.72 m): these flags are carried by the MW term, that is by the code, with no phase step to
speak of. The full list with the re-hold times is in `set8_gfu8.txt`.

Catches of the 11 (the engine agrees with the offline port): caught 145_utqi G19 L2W 04:05:00, 143_wuh2 G25 05:48:00,
144_wuh2 G25 05:23:30 and 05:46:00, 145_wuh2 G09 05:19:30, 145_wuh2 G25 05:38:30, 146_wuh2 G09 05:22:00; missed 146_wuh2
G22 L2W 04:03:00 (10.7 degrees), 146_wuh2 G25 05:37:30 and 05:39:30, 147_wuh2 G14 L2W 03:17:30 (11.5 degrees). Of the 7
felt in `agu3_rpbx`, 146_wuh2 G25 05:37:30 is still felt.

For the managing session's question (whether 4 more catches are worth the added flags on held satellites): against the
shipped form, 4 more catches (7 against 3) and 2 fewer felt jumps still felt (1 against 3) cost 35 more flags on held
satellites (56 against 21), 22 more pivot flags, 0.7 point of pooled hold share after minute 60 and 3.5 minutes of
first hold; no integer differs. The engine's flag counts sit below the offline port of the same form (759 against
892 flags, 56 against 104 on held satellites): after a reset the engine's own history restarts, which the port, run on
the reference's history, does not reproduce.

**Item 3, offline only: m and the level** (`gates/gfu/level_offline.py`, output `level_offline.txt`, flags in
`form8_flags_mw_m<m>a<level>.json`; the port of the built form, MW floor only, with the exact law computed by the
engine's quadrature (80 nearest pairs, 4,096 nodes) instead of a Monte Carlo, so that a level of 1e-4 is resolved).
Simulator: four files of 2,937 tests each; the 85 starts: about 282,000 tests. "Felt" is card HWL's: 3D under 20 cm
before the jump and above 20 cm within two epochs in `agu3_rpbx` (7 of the 11).

| m | level | sim null flags (bound) | sim (1,0) / (0,1) / (1,1) | 85 starts: flags (per 1,000) | on held satellites | tail at 10-20 deg off WUH2 (per 1,000) | catches of the 11 | of the 7 felt |
|---|---|---|---|---|---|---|---|---|
| 8 | 1e-3 | 2 (8) | 9 / 9 / 8 | 892 (3.16) | 104 | 1.08 | 7 | 6 |
| 12 | 1e-3 | 3 (8) | 9 / 9 / 8 | 1,196 (4.24) | 131 | 1.27 | 8 | 7 |
| 8 | 1e-4 | 0 (2) | 9 / 9 / 7 | 489 (1.73) | 29 | 0.84 | 5 | 4 |
| 12 | 1e-4 | 0 (2) | 9 / 9 / 8 | 669 (2.37) | 33 | 0.92 | 6 | 5 |
| shipped F1 (m 4, union, 1e-3; engine) | | 0 | 9 / 9 / 5 | 367 (1.31) | 21 | | 3 | 4 |

(The shipped form's row is from its engine runs: stage 1 and `grade_set.txt`. Its 4 of 7 felt are the felt jumps no
longer felt in its runs, not catches: 2 of its catches are felt jumps, and 144_wuh2 G25 05:46:00 and 145_wuh2 G25
05:38:30 are no longer felt after earlier resets of the same arc. For the offline rows "of the 7 felt" counts catches. The m 8, 1e-3 row by quadrature differs
from the Monte Carlo reading of the same form (897 flags, 110 on held) by the Monte Carlo's resolution near the level.)

By elevation class at m 8 (flags per 1,000 tests, of them tail): 1e-3: 10-20 deg 8.38 (1.07), 20-30 2.31 (0.45), 30-50
1.38 (0.19), 50-90 1.51 (0.10); 1e-4: 5.68 (0.83), 1.25 (0.25), 0.34 (0.02), 0.41 (0.04). Above 30 degrees the 1e-4 rate
sits near four times its level while the 1e-3 rate sits near its level; most flags at both levels are slip-like (the
named pair explains both terms) and lie at 10 to 20 degrees.

Catches by jump: all four rows catch 143_wuh2 G25 05:48:00, 144_wuh2 G25 05:23:30, 145_utqi G19 L2W, 145_wuh2 G25
05:38:30 and 146_wuh2 G09 05:22:00. The level 1e-3 adds 144_wuh2 G25 05:46:00 (both m) and 145_wuh2 G09 05:19:30 (both
m; at 1e-4 only m 12 keeps it); m 12 at 1e-3 adds 146_wuh2 G25 05:37:30. No row catches 146_wuh2 G22 L2W 04:03:00 (10.7
deg), 146_wuh2 G25 05:39:30 or 147_wuh2 G14 L2W 03:17:30 (11.5 deg).

Read for the level: from 1e-3 to 1e-4 at m 8 the flags fall from 892 to 489 and those on held satellites from 104 to 29
(the shipped form: 21), the simulator keeps its single-carrier catches (18 of 18) and
loses one (1,1), and the field catches fall from 7 to 5 (felt 6 to 4). m 12 at 1e-4 sits between: 669 flags, 33 on held,
6 catches (felt 5). No choice is made here.

**SCRZ's tail at 10 to 20 degrees** (offline, `form8_flags_mw.json`, listing `scrz_tail.txt`): 31 of its flags at 10 to
20 degrees are tail by the classifier, over the five days (6 / 5 / 5 / 7 / 8). They are not a thin tail of the null
law: 28 of the 31 are geometry-free steps of 0.37 to 27.5 m (|y / s| of 40 to 2,976 in the GF term), carrier phase
discontinuities beyond the pair grid (|n| up to 30 cycles; the best pair sits at the grid's edge, 27 to 30 cycles, in
all 28), which the classifier calls tail only because no pair in the grid explains them. The phase term carries them:
in 13 of the 28 the MW step is within 2.5 of its scale (equal-cycle jumps on both carriers, for example about 64
cycles at -3.45 m, leave the wide lane unmoved), in the rest both terms are gross. Three are small (GF 1.2 to 2.4 cm
with an MW step of 1.2 to 1.3 m, 3.8 to 6.0 MW scales): code, through the MW term. 28 of 31 are decided in the cold form ('cc'): the arcs are young, restarted
by gaps shortly before. By satellite: G02 16, G01 6, G16 4, G03 and G29 2 each, G08 1. G02 flags every day between
04:27 and 05:00 at 16 to 20 degrees, about 4 minutes earlier each day than the day before (the sidereal repeat), the
signature of the site's horizon at that azimuth (G16 at 19 degrees about 05:40 likewise on days 144 to 146). The
response (reset of both carriers) is the right one for these: they are real phase breaks without a loss-of-lock bit.

## 2026-12-04 (early): what the lost holds cost in position, and why 146_wuh2 G25 05:37:30 is still felt

**Hold cost by epoch class** (the managing session's tool `gates/manager_tools/hold_cost.py`, re-run here, output
`gates/gfu/hold_cost_gfu.txt`). The 85 starts, 20,399 epochs after minute 60. Each epoch is put in one class by which
row holds at least one integer there, and the 3D error of both rows is read at those same epochs (median, 90 %).

`agu3_rpbx` (A) against `gfu8` (B):

| class | epochs | A median / 90 % | B median / 90 % |
|---|---|---|---|
| hold in both | 15,119 (74.1 %) | 2.2 / 6.4 cm | 2.2 / 6.3 cm |
| hold in A only (holds the test loses) | 831 (4.1 %) | 1.9 / 4.1 cm | 2.5 / 6.9 cm |
| hold in B only (holds the test gains) | 438 (2.1 %) | 6.6 / 17.2 cm | 2.1 / 5.1 cm |
| hold in neither | 4,011 (19.7 %) | 6.4 / 13.5 cm | 6.2 / 12.7 cm |
| all epochs: 50 / 90 / 99 % | | 2.8 / 8.6 / 22.1 cm | 2.7 / 8.2 / 17.4 cm |
| epochs above 20 cm / above 50 cm | | 253 / 39 | 157 / 0 |

`agu3_rpbx` (A) against `gfu4` (B), the shipped form:

| class | epochs | A median / 90 % | B median / 90 % |
|---|---|---|---|
| hold in both | 15,460 (75.8 %) | 2.2 / 6.2 cm | 2.2 / 6.2 cm |
| hold in A only | 490 (2.4 %) | 4.4 / 9.5 cm | 5.1 / 10.0 cm |
| hold in B only | 248 (1.2 %) | 6.6 / 12.9 cm | 1.9 / 5.3 cm |
| hold in neither | 4,201 (20.6 %) | 6.4 / 14.0 cm | 6.6 / 13.2 cm |
| all epochs: 50 / 90 / 99 % | | 2.8 / 8.6 / 22.1 cm | 2.7 / 8.6 / 18.2 cm |
| epochs above 20 cm / above 50 cm | | 253 / 39 | 164 / 0 |

`gfu4` (A) against `gfu8` (B):

| class | epochs | A median / 90 % | B median / 90 % |
|---|---|---|---|
| hold in both | 14,908 (73.1 %) | 2.2 / 6.2 cm | 2.2 / 6.2 cm |
| hold in A only | 800 (3.9 %) | 2.0 / 4.5 cm | 2.5 / 6.9 cm |
| hold in B only | 649 (3.2 %) | 5.9 / 10.0 cm | 3.8 / 8.3 cm |
| hold in neither | 4,042 (19.8 %) | 6.6 / 13.3 cm | 6.2 / 12.7 cm |
| all epochs: 50 / 90 / 99 % | | 2.7 / 8.6 / 18.2 cm | 2.7 / 8.2 / 17.4 cm |
| epochs above 20 cm / above 50 cm | | 164 / 0 | 157 / 0 |

Read: the 1.9 points of hold share the chosen form gives up are 831 epochs at which the position is 0.6 cm worse in
the median (2.5 against 1.9 cm) and 2.8 cm worse at 90 %; at the 438 epochs it gains, the reference is 4.5 cm worse in
the median and 12.1 cm at 90 %. Over all epochs the 99th percentile falls from 22.1 to 17.4 cm and the epochs above 50
cm from 39 to 0. Against the shipped form the chosen form trades 800 lost epochs (0.5 cm in the median) for 649 gained
(2.1 cm), and lowers the 90th and 99th percentiles by 0.4 and 0.8 cm. No other level or m has engine runs: the rows of
m 12 and of the level 1e-4 are offline only (the level table above), and no hold-cost table exists for them.

**146_wuh2 G25 L1C at 05:37:30, still felt after 14 resets of G25 that morning.** The offline port (`gates/gfu/g25/
g25_146.py`, output `g25_146.txt`: every test of G25 from 04:30 to 05:50 under the chosen form) reproduces the engine's
14 flags of G25 that morning, the last two (05:31:00 and 05:32:00) with the engine's p to three digits. The reason
the 05:37:30 jump is not flagged is the GF term's own scale at that epoch, not the resets.
- A reset re-floats G25's two ambiguities. It does not restart the test's own history, and a flagged value never
  enters that history. Unflagged values do, near-misses included.
- From 05:32:30 G25's GF steps grow at 15 degrees: 05:34:00 r +10.0 cm (p 1.1e-3, just above the level, not flagged),
  05:35:00 -7.8 cm, then smaller ones. Each enters the eight-value history, and the GF own scale rises from 1.35 cm at
  05:31:00 to 1.94 cm at 05:33:30, 3.98 cm at 05:35:00 and 5.07 cm at 05:37:30.
- At 05:37:30 the GF step r is -22.5 cm (one L1 cycle is 19.0 cm in GF), MW -0.56 m (0.34 of its scale). Against the
  inflated scale the GF term is 4.4 scales: p 4.6e-3, above the level 1e-3. After it the scale reaches 9.4 to 13.3 cm,
  and the test is blind on G25 until the arc ends.
- The longer history of m 12 at 1e-3 dilutes the near-misses and catches this jump offline (the level table above).
  The weakness is that one unflagged near-miss enters an eight-value own scale in full; a robust scale (a median or a
  trimmed RMS) would keep it out. No change is proposed here; it would be a new form.

## 2026-12-04 (00:40): the level ruled, the engine row at m 12 pre-registered, a look-here note

**Dating note (appended).** The section above headed "2026-12-04 (early)" was written on 2026-12-03 at 23:54.

**The level** (the managing session, 2026-12-04 00:30): 1e-3 stays. The level 1e-4 gives up two of the seven field
catches and one (1,1) slip on the truth bed to save holds whose loss costs 0.6 cm in the median. The form of record stays
m = 8 at 1e-3, unless the row below replaces it.

**Look here (it becomes the ledger row's note when the key is armed).** The own scale takes an unflagged near-miss in
full, so an arc with repeated small jumps blinds the test on itself: on 146_wuh2 G25 the GF own scale went from 1.35 cm
to 13.3 cm within ten minutes and a one-cycle L1 jump at 05:37:30 passed at p 4.6e-3. A robust scale (a median or a
trimmed RMS of the history) is a new form with its own null law, not built now.

**Pre-registered: the engine row at m 12, level 1e-3.** The same engine (`gnss_processor_gfu8.exe`; m is the key's
value, no build), key `estimation.cycle_slip.gf_jump_m` = 12, priority 06: the 16 truth-bed arms `_rap_gfu12r_*` (the
three slip classes and the clean file, the four pivot cases, each at key 12 and key 0, on `_rap_usd_s_6`, products
identical to `_rap_sb1203_m1203r3_s_6`) and the 85 starts `_rap_gfu12_<doy>_<site>` (each `agu3_rpbx` start with only
the key changed).

m 12 replaces m 8 only if ALL of the following hold; otherwise m 8 stands and the form is closed.

- (a) Truth bed: single-carrier slips 18 of 18; (1,1) at least 8 of 9; flags on the clean file within the bound (8);
  0 wrong held by the resolver's held set; the pivot arms not worse than at m 8: in each of the four, the largest 3D
  error in the 30 minutes after 04:15:00 not above 3.5 cm, the error at the end not above 2.3 cm, 0 wrong held.
- (b) The 85 starts: 0 held integers differing from the control `agu3_rpbx`; wrong-looking holds not above 1.
- (c) Over the 20,399 epochs after minute 60: epochs above 20 cm not above 157, above 50 cm 0, the all-epoch 99th
  percentile not above 17.4 cm (the m 8 row's values).
- (d) 146_wuh2 G25 L1C 05:37:30 flagged by the engine.
- (e) Within the paired spread of m 8. The numbers come from the paired spread by start of the change from the
  shipped form to m 8 (`gfu4` against `gfu8`; `gates/gfu/m12/paired_spread.py`, 2,000 bootstrap resamples of the 85
  starts, output `paired_spread.txt`): the half-width of the 95 % interval of each reading. With `gfu8` as A and `gfu12`
  as B, B minus A must not exceed:

  | reading (tool) | m 8 value | bound on m 12 minus m 8 | from (half-width, `gfu4` to `gfu8`) |
  |---|---|---|---|
  | settled 3D, pooled median of starts (`mgr_e26_check.py pair`) | 2.48 cm | +0.28 cm | 0.280 |
  | minutes to 5 cm, pooled median (`mgr_e26_check.py pair`) | 57.2 min | +4.5 min | 4.500 |
  | all-epoch median after minute 60 (`hold_cost.py gfu8 gfu12`) | 2.7 cm | +0.08 cm | 0.075 |
  | all-epoch 90 % after minute 60 (`hold_cost.py`) | 8.2 cm | +0.38 cm | 0.375 |
  | class "hold in gfu8 only": median of m 12 minus median of m 8 (`hold_cost.py`) | | +0.94 cm | 0.940 |

  The class "hold in gfu12 only" sets no bound (it can only favour m 12). The spread of the same readings against the
  reference (`agu3_rpbx` to `gfu8`) is wider (0.282 cm, 4.9 min, 0.12 cm, 0.72 cm, 1.02 cm); the narrower spread is the
  one used.

Offline expectation (the level table above; not part of the rule): m 12 at 1e-3 flags 1,196 against 892 on the 85
starts, 131 against 104 on held satellites, catches 8 of the 11 against 7, the added one being 146_wuh2 G25 05:37:30.

## 2026-12-04 (01:20): continued in card GFU2

This file is at the 60 KB bar. The m 12 row's results against the rule above and the null of "slip-like" are in card
[GFU2](../../../cards/slip/GFU2-GF-JUMP-USER-M12-ROW.md): m 12 fails conditions (b), (c) and (e); m 8 at 1e-3 stands and the form is closed.
