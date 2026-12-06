# ARCG: the resolver's arc age restarts on the ambiguity's continuity generation

**STATUS**

- **id:** ARCG
- **topic:** filter
- **status:** open
- **summary:** Pre-registered 2026-12-05 by the managing session's order after the lane instrument of card RSCBU3 joined
  two wide-lane integers across a slip storm at 145_bake. The resolver's per-ambiguity arc maturity
  (`AmbiguityResolver::arcs_`: epochs and the sum of sin^2(elevation), read by the ARCAGE line and by the maturity gate
  `estimation.ambiguity_resolution.min_arc_info`) restarted only on the pending-reseed mark or when the key left the
  state. On the user path the measurement build re-seeds a refloated key and clears that mark before the resolver
  runs, and the post-fit screen's single-row reset never sets it, so the arc never restarted on a refloat. The fix
  restarts the arc on a change of the key's continuity generation (`StateManager::getAmbiguityGeneration`), the signal
  the release rules already read. No key; built, not compiled on the branch.
- **dates:** 2026-12-05 (finding in the trace, pre-registration, build).
- **knobs / posture:** none of its own. The only reader that decides anything is `min_arc_info` (default 0, off in
  every golden and every arm of the posture). Its ledger row now states that the gate was unreadable before this fix.
- **code:** `src/core/filter/AmbiguityResolver.cpp` (`refreshArcAges_`), `include/filter/AmbiguityResolver.hpp`
  (`ArcState::generation`, the comment, the test seam), `tests/test_ar_arc_age.cpp` (suite ArArcAgeTest); branch
  `fix/arc-age-generation-2026-12-05` from `int/2026-12-01` at 9ceea02.
- **run dirs:** the finding: `D:/GnssProcessorSupport/runs_gps/_rap_agu3_r13_145_bake` (stdout.txt, the ARCAGE and
  `[RT]` lines); readers in `D:/GnssProcessorSupport/gates/user_float_cal/sr_bar/` (`wl_sites.py`, `wl_sites.txt`).
- **source:** the managing session's order of 2026-12-05 evening (merge round 15: code only, no build of the
  worker's own, nothing armed), after the check "which counter, and does any admission read it".

**Outcome.** Built, not yet compiled or run. The arc age of a refloated ambiguity ran on across the discontinuity: at
145_bake, G03's age goes from 63 (tow 99060) to 97 (tow 100080), exactly 34 epochs later, across about fifteen
refloats. The counter now restarts on the key's continuity generation. With every key off only the ARCAGE line's ages
and information change (a corrected diagnostic); the gate that reads the counter is off everywhere. The 2026-12-05
measurement of `min_arc_info` (values 20, 30, 45) read the stale counter and is to be repeated before any verdict.

> Results are appended TO THIS FILE, below the text.

---

## 1. The counter and why it did not restart

`AmbiguityResolver::refreshArcAges_` (called once per resolver call, before the `ar_mode` gate) keeps, per ambiguity
key, the epochs since the arc began and the accumulated sin^2(elevation). Before this card an arc ended in two ways:
the key left the state vector, or `StateManager::isAmbiguityPendingReseed(key)` was true at the call.

The pending mark does not survive to the resolver on the user path. A slip response or a release calls
`StateManager::resetAmbiguity`, which sets the mark; the measurement build (`MeasurementModelStates.cpp`, the re-seed
branch, and the NL and WL key branches) re-seeds the value and calls `clearPendingReseed` before the update, and the
resolver runs after the update. The post-fit screen's single-row reset edits its own copies of x and P and records the
discontinuity with `StateManager::noteAmbiguityDiscontinuity` only, which never sets the mark. The comment in
`refreshArcAges_` stated that the arc restarts on the mark; on this path it did not.

The continuity generation (`StateManager::getAmbiguityGeneration`) advances on birth, on a reset or reseed request
(`markAmbiguityPendingReseed` notes it), on `noteAmbiguityDiscontinuity`, on a translation (`shiftAmbiguity`, the
consumer's phase-bias step and discontinuity carries) and on a rename. The release rules of the same function already
read it through `key_gen_`.

## 2. The trace proof (agu3_r13, start 145_bake, engine m1205r13)

ARCAGE lines of the pairs on reference G28 (age in epochs of 30 s):

| tow | pair | age_i | age_ref |
|---|---|---|---|
| 98700 | G04-G28 | 51 | 51 |
| 99060 | G03-G28 | 63 | 63 |
| 100080 | G03-G28 | 97 | 97 |
| 100410 | G04-G28 | 108 | 108 |

Between tow 99090 and 99500 the same run logs, for G03, G04 and G28: about fifteen `[RT] GF jump ... 2 ambiguities
reset` lines, `[RT] MW slip` on G03 (99120), G28 (99150) and G04 (99360, 99450), the post-fit worst-row resets of G03
L1C (99210) and G04 L1C (99330, 99420), and two `PARTNERREL` refloats of G04 (99330, 99420). G03's age 97 at tow
100080 is 63 plus 34, the number of epochs between the two lines: no restart.

The lane instrument of card RSCBU3 (`lane_z.py`) keyed a satellite's arc on tow minus 30 times its ARCAGE age, so it
joined the float before the storm with the integers held after it: G04-G28 sits at +10.03 cycles and G03-G28 at +7.98
cycles before the storm (fractional parts within 0.05 cycle, sigma 0.15 to 0.17) and on the later held value after it.
That one start carries 92 % of the sum of z^2 of the wide-lane table's first 30 minutes; without the five largest
starts the wide lane's RMS z is 0.65, 0.72 and 0.77 by 10-minute bin (`wl_sites.txt`).

## 3. Who reads the counter

- `arcAgeOf_`: the ARCAGE log line only.
- `arcInfoOf_`: the ARCAGE log line, and the maturity gate `min_arc_info` in the pair builder of the wide-lane
  constrained search (a candidate whose two satellites, on both signals, have less information than the bound is left
  out; counter `n_skipped_immature`). Default 0, off. Not set in the reference files, the frozen lineages, the
  GPS-only bases (agu3_r13, agu3_r13b) or any arm of the posture.
- The release and settle rules (`refloat_partner_signal`, `hold_release_cyc`, the held-pair forgetting, the settled
  flags) read `key_gen_`, not `arcs_`.

So no armed admission read the stale value. The gate would have been wrong if armed: a refloated arc counted its
pre-slip information as maturity. The measurement of 2026-12-05 (card RSCBU3, values 20, 30 and 45 on copies of wlr12)
ran with the stale counter.

## 4. The change

`ArcState` carries the generation the arc started at. Each call reads the key's generation; when it differs from the
stored one the arc restarts (epochs and information to zero) and stores the new generation. The pending-mark test is
removed. A key that leaves the state is still dropped, so a returning key starts a new arc. Two discontinuities between
two resolver calls give one restart at the next call. A mark left standing no longer restarts the arc at every call
(the generation has not moved). A translation by `shiftAmbiguity` restarts the arc, as it restarts the release rules'
count: the conservative reading.

## 5. What moves with every key off

By the code: the ARCAGE line's `age_i`, `age_ref`, `age_min`, `info_i`, `info_ref` and `info_min` after a refloat (a
corrected diagnostic value) and nothing else. No estimate, product, trace CSV or decision reads `arcs_` with
`min_arc_info` at 0. To be confirmed by the round's same-build comparison (the ARCAGE lines are in the resolver's log
and stdout).

## 6. Tests

`tests/test_ar_arc_age.cpp`, suite ArArcAgeTest, on a real StateManager with the resolver at `ar_mode` 0 (the arc ages
update before that gate), two satellites at 30 degrees (0.25 information per epoch): the age and information count;
an ordinary state write does not restart the arc; a refloat re-seeded as the measurement build does it (reset, then
the mark cleared before the call) restarts it, and the other satellite runs on; a refloat with the mark still set
restarts it once; a discontinuity recorded with `noteAmbiguityDiscontinuity` only restarts it; two discontinuities
between calls give one restart; a key that leaves and returns starts a new arc. The re-seeded refloat and the
noteAmbiguityDiscontinuity cases fail on the earlier code.

## 7. To do

- Merge round 15: compile, the unit suite, the same-build comparison with every key off (section 5).
- The lane instrument keys its truth on the same generation (worker side, no run).
- Before any verdict on `min_arc_info`: its measurement repeated on an engine with this fix.
