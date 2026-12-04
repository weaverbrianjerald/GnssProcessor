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
  the response. One key, default off.
- **dates:** 2026-12-03 (pre-registration).
- **knobs / posture:** none armed. New key `estimation.cycle_slip.gf_jump_m` (int, default 0: off and byte-identical;
  ledger UNVALIDATED).
- **code:** branch `qc/gfu-user-gf-jump-2026-12-03`, worktree `D:/GnssProcessorSupport/worktrees/gfu`, from
  `int/2026-12-01` at d9bd141 (the merge round of 2026-12-03 evening, which holds cards NIW and L5T2).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gfu*`; scripts `D:/GnssProcessorSupport/gates/gfu/`.
- **source:** the managing session's order of 2026-12-03 evening (`local_b007c645`): "the ionosphere-aware 30-second
  geometry-free jump test of your cards GFI and GFI2 ... for TWO carriers at the user, in the user's slip seam beside
  your three-carrier test"; card HWL section 2.1 (`docs/cards/user-ar/HWL-HOLDS-THAT-GO-WRONG-LATER.md` on branch
  `user/iono-row-gm-r2-2026-12-03` at 7453a97, not yet on the integration branch).

**Outcome.** Open: pre-registered, not built. The test is the network's hybrid form with the ionosphere-free term
absent (the user has no IF-TD detector): per satellite, the geometry-free step against the arc's last clean step and the
one-epoch Melbourne-Wubbena step, each in the satellite's own variance over its last m unflagged values (Student t, m
degrees of freedom), or in the receiver's small cross-section before it has m values. A flag is p below 1e-3 where a
slip explains the step better than no slip. The response resets the satellite's two ambiguities; a held satellite's
holds leave, counted with identity at both edges.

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
