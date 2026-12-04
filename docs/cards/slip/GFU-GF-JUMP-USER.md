# GFU: the two-carrier geometry-free jump test at the user (cards GFI and GFI2 carried to the user)

**STATUS**

- **id:** GFU
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-03 (night) at the managing session's order. The two-band reference user
  (`agu3_rpbx`) misses a one-cycle slip on GPS L1C of a setting float satellite (card HWL: WUH2, G25, days 144 and 145,
  31.5 and 58.1 cm for 5 to 20 minutes) because its only slip detector, Melbourne-Wubbena at 8 sigma, cannot see a
  wide-lane cycle at 16 degrees. The remedy built here is the network's hybrid geometry-free jump test (card GFI2) at
  one receiver, two carriers, in the user's slip seam beside the three-carrier test, with a reset of both carriers as
  the response. One key, default off. Built the same night and stopped at stage 1 (truth bed: (1,1) slips missed at low
  elevation, six cold-form detections on the clean file); the 85 starts not run.
- **dates:** 2026-12-03 (pre-registration; build and stage 1 the same night).
- **knobs / posture:** none armed. New key `estimation.cycle_slip.gf_jump_m` (int, default 0: off and byte-identical;
  ledger UNVALIDATED).
- **code:** branch `qc/gfu-user-gf-jump-2026-12-03`, worktree `D:/GnssProcessorSupport/worktrees/gfu`, from
  `int/2026-12-01` at d9bd141 (the merge round of 2026-12-03 evening, which holds cards NIW and L5T2).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gfu*`; scripts `D:/GnssProcessorSupport/gates/gfu/`.
- **source:** the managing session's order of 2026-12-03 evening (`local_b007c645`): "the ionosphere-aware 30-second
  geometry-free jump test of your cards GFI and GFI2 ... for TWO carriers at the user, in the user's slip seam beside
  your three-carrier test"; card HWL section 2.1 (`docs/cards/user-ar/HWL-HOLDS-THAT-GO-WRONG-LATER.md` on branch
  `user/iono-row-gm-r2-2026-12-03` at 7453a97, not yet on the integration branch).

**Outcome.** Open: built (GPS L1/L2 only; the joint grid holds GPS wavelengths) and stopped at stage 1. Single-carrier one-cycle slips on the simulator are all caught at their epoch (18 of 18) and let the user hold with 0 wrong integers where the control holds none; equal (1,1) slips are caught 5 of 9 (the four missed at t 7.5 to 12 against a bar near 13); the clean file fires 6 times, all in the cold form on rising arcs at 10 to 19 degrees. At WUH2 the day-144 jump is caught (3D 15.5 cm) and the day-145 jump is missed, though earlier resets keep the error at 10.2 cm. No wrong held integer; the 85 starts not run.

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
