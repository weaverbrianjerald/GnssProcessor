# FBC: the user's integer fixing per constellation

**STATUS**

- **id:** FBC
- **topic:** user-ar
- **status:** open
- **summary:** Built 2026-11-23 on the author's "Yes, build it" (the managing session's order of 15:43, `D:\GnssProcessorSupport\gates\gps_beidou\manager_ORDER_fix_by_constellation.md`). Card GCB found that with BeiDou the user searches every constellation's narrow-lane candidates as one set, so one BeiDou pair off its integer refuses the set and the user's held GPS goes with it. Key `estimation.ambiguity_resolution.fix_by_constellation` (default off). Its form of November searched each constellation alone from the start; read again on 2026-12-27 it delays the first lasting hold at twelve of twelve two-system starts (3.5 to 21 minutes) and is refuted. Since then the whole set is tried first, and only when it is refused the largest set of whole constellations that passes. Identity with the key off and readings F1 to F8 registered before any run (sections 3 and 4). Identity holds (I1 to I3, results of 2026-11-23). Simulator: F1 and F2 pass, F3 misses through the G + BeiDou float, the list stopped at F5 on a wrong Galileo hold present with the key off (2026-11-24). Taken up again on 2026-12-27 for the network with BeiDou: written anew on today's resolver stages, behind the same key, off; its proof on the 2026 receivers of the record is registered in the section of 2026-12-27. That proof failed the same day: on the record's 434 two-system starts one system alone made a wrong first fix at two, so the key is not to be armed in the form of round 53. The third form (last section) fixes a smaller set only when it holds at least two systems.
- **dates:** 2026-11-23 (built; identity and readings registered before any run). 2026-12-27 (on today's stages).
- **knobs / posture:** `estimation.ambiguity_resolution.fix_by_constellation`, default false, byte-identical off; refused by the loader with `search_unheld_only` or `enable_partial_ar`. Every user arm also carries `model_corrections.bias_coverage_requires_apply` true (the managing session's rule for card GCB's user arms).
- **code:** since 2026-12-27 branch `user/fix-by-system-2026-12-27` from int 5479a8b: `AmbiguityResolver::searchBySystem_`, `searchWithFallback_`, `partOfSystems_` (last two sections). Before: branch `user/fix-by-constellation-2026-11-23` from `int/2026-11-23` (`fe17c22`), worktree `D:\GnssProcessorSupport\worktrees\fix_by_const`: `AmbiguityResolver::resolveWlConstrained` (the split), `searchPart_`, `censusHeldByConstellation_`, `fixByConstellationRunEndLine` (`src/core/filter/AmbiguityResolver.cpp`); the types in `include/filter/AmbiguityResolverStages.hpp`; the estimate seam's events (`src/core/realtime/RealTimeEngineEstimate.cpp`); the trace columns (`src/core/realtime/ConsumerTrace.cpp`); unit tests `tests/test_ar_fix_by_constellation.cpp`. The BeiDou readings run on a test branch that joins this branch with card GCB's `net/gps-beidou-2026-11-22`.
- **run dirs:** `D:\GnssProcessorSupport\runs_bds\` (`RAPID_RUNS_ROOT`), tags `fbc_*`; tools, tickets and grades in `D:\GnssProcessorSupport\gates\gps_beidou\fbc\`.
- **source:** card GCB part 2 (on its branch, `docs/cards/network-vehicle/GCB-GPS-BEIDOU-REFERENCE-part2.md`): the sections "the pairs that refuse the user's full-set fix", "design note, fixing by constellation at the user" (`38b3e2d`) and "three additions to the design note" (`5d6e87b`).

**Outcome.** Open; in round 53 with the key off, and **not to be armed in that form**: on the record's 434 two-system starts three go badly wrong. The third form, a smaller set of at least two systems, is registered in the last section. A first fix that both systems together refused and one alone made was wrong at 2 of 16 starts, against 1 of 418 for a common first fix. What the short sets said before holds for their starts only: the second form (the whole set first) costs a two-system receiver nothing on twelve starts of 2026-12-27; after the second reader's word it stops at the first set that passes; the first is refuted for two systems the same day. In its own case, a bad BeiDou satellite planted at three simulated receivers, they hold 8 and 10 minutes sooner than today, and one that never held today holds. On day 146 with real BeiDou phases it costs nothing at six receivers on two networks and helps one receiver on each (last two sections). What follows is the first form's. The search per constellation is built behind its key, with its unit tests (two constellations with one BeiDou pair 0.3 cycle off: the joint set refuses, the split fixes GPS and leaves BeiDou float; one constellation: today's result to the last bit). With the key off the branch is identical to its parent: the unit suites 294 of 294, the real-time seam gate in its four arms and the two reference files at 2 h (results of 2026-11-23). The one-constellation test caught one defect of the first commit (a call refused in every part reported ratio 0), fixed in its own commit. The readings F1 to F8, with the hold check per constellation added on the observed days: on the simulator F1 and F2 pass (GPS held wherever the GPS-alone user holds it, 0 wrong holds), F3 misses through the G + BeiDou float (the split moves the user by under 1 mm), and the list stopped at F5 on a wrong Galileo hold of the second fixture that is there with the key off (results of 2026-11-24). The observed days and F8 wait.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

With GPS and BeiDou at the user, can a search that judges each constellation alone keep the user's GPS integers
where one BeiDou pair off its integer refuses the joint set today, with no wrong hold and no cost where the joint
set passes?

## 2. What is built

1. After the narrow-lane candidates are built and floored (`nl_sigma_floor_cyc`), they are split by the
   constellation of their satellite pair (`letterOfSat`). Each part is searched on its own block of the N_1-aligned
   float and its covariance (the marginal of the part) and meets the full-set battery in its order: ratio threshold,
   ratio upper bound, bootstrap success rate, per-pair cap.
2. A part that passes is fixed whole; a part that fails stays float with its own ending. No subset is chosen inside a
   part, so none of the selection that made partial fixing unsafe.
3. The parts that pass are written back in one pseudo-observation update (the full-set rows, in candidate order), so
   the correlation between constellations stays in the state; the search ignores it (the conservative side).
4. The call ends `fixed` when every part passed, `fixed_split` when some did, otherwise as its largest part (the
   first in letter order on a tie). The accepted ratio is the smallest of the parts that passed, the success rate
   their product. With one constellation the result is today's.
5. Events and counters at both edges:
   - `closed_loop_trace.csv` gains two columns with the key on only, appended last so positional readers are
     unchanged: `ar_gate_by_sys` (`C:pair_frac;G:fixed`) and `n_held_by_sys` (held pairs per constellation at the
     census, `C:0;G:5`). The order asked for the ending beside `ar_gate`; it is appended instead, by the file's rule
     for new columns.
   - The run-end line "Fix by constellation" per constellation: parts searched, fixed and refused by cause,
     candidates fixed, census epochs, held pair-epochs, held-set starts and ends (while present, by absence).
   - `rt_engine` lines "AR by constellation: held set of X STARTS (n held pair(s))" and "... ENDS (n held pair(s)
     before; the constellation is still in / absent from the DD pairs)", from the resolver's held census (a pair is
     held when two of its signals' DD variances are at hold scale).
6. The held-pair memory is unchanged: an accepted part adds its pairs, a refused part keeps the memory it had.

## 3. Registered: identity with the key off

Two engines built in one build tree of the worktree: the branch, and its parent `fe17c22` checked out in the same
tree. Release, AVX2.
- **I1, the real-time seam gate:** `scripts/rt_seam_gate.ps1` (four arms `sbf`, `sbf_bssd`, `sbf_te`, `cl`, root the
  worktree) on each engine, then `scripts/rt_seam_compare.py`: every artifact byte-identical.
- **I2, the two reference files' built-in user at 2 h,** key absent: `config/golden/golden_field_refound.json` and
  `config/golden/golden_sim_refound.json` with `network.start_offset_hours` 0.504167 added (the file carries none and
  20 threads), 2 h, both thread keys at 4, on each engine: `products.txt` and every file under `logs/`
  byte-identical (`scripts/nom_td_gate.py --whole`).
- **I3, unit suite:** Debug `gnss_tests` on the suites `ArFixByConstellation`, `ArFixQuality`, `ArUnheldSearch`,
  `ConsumerTrace*` and the other `Ar*` suites: 0 failed.
A failed identity stops the readings and is reported at once.

## 4. Registered: readings F1 to F8

Engine: the test branch `test/fbc-bds-2026-11-23` (this branch merged with `net/gps-beidou-2026-11-22`, nothing
else), worktree `D:\GnssProcessorSupport\worktrees\fbc_bds`, renamed copy `gates/gps_beidou/exe/fbc/gnss_processor_fbc.exe`;
F8 on this branch's own engine. Users are consumer replays (`network.closed_loop.replay_products_path`) of existing
products, 6 h, `--until` the product's last epoch, at most three per ticket (`bds-fbc...`, priority 4,
`--wait-min 1440`). Every user carries `model_corrections.bias_coverage_requires_apply` true. Hours count from the
product's first emitted epoch, as card GCB's graders count them, and every window ends at its last emitted epoch.
Grader: `gates/gps_beidou/fbc/grade_fbc.py` (modes `f1`, `f4`, `f6`, `hourly`; on `_rap_gcb4r_cov` it gives card
GCB's R4.3 hours 3 to 6 within 0.1 mm).

"Fixed or holds GPS" at an epoch, from `closed_loop_trace.csv`: with the key on, `ar_gate_by_sys` has `G:fixed` or
`n_held_by_sys` has a G count above 0; with the key off on a user that searches GPS alone, `ar_success` 1 or
`n_held` above 0; with the key off on a G+E user, `ar_success` 1 or `n_held` above 0 (its holds come from joint
fixes that include GPS, so a Galileo-only held set reads as GPS held: the control's count is an upper bound).

**Simulator** (truth in the pair form, `gates/gps_beidou/tools/pairfree_bds.py` against the fixture's
`SZZ000SIM/truth_ambiguities.csv`, three classes printed: right, wrong, neither, and every "neither" named). Products:
first fixture `_rap_gcb4k_s_gc_6` (G+C) and `_rap_gcb4k_s_ge_6` (G+E); second fixture `_rap_gcb4s2_s_{gc,ge}_6`.
Replays per fixture `<f>` (`s1`, `s2`): `fbc_<f>_gc_on`, `fbc_<f>_gc_off`, `fbc_<f>_gc_gps` (G+C product, key off,
`estimation.ambiguity_resolution.active_systems` ["GPS"]: GPS searched alone, BeiDou in the float),
`fbc_<f>_ge_off`, `fbc_<f>_ge_on`.
- **F1:** at every epoch where `fbc_s1_gc_gps` is fixed or holds GPS, `fbc_s1_gc_on` is fixed or holds GPS. Count of
  exceptions by hour; bar: none.
- **F2:** BeiDou and GPS holds of `fbc_s1_gc_on` from hour 2: 0 wrong, with held and checked counts.
- **F3:** `fbc_s1_gc_on` 3D median by hour 3 to 6 against `fbc_s1_ge_off`: within +10 mm each hour (card GCB's bar
  for R4.3).
- **F4:** `fbc_s1_ge_on` against `fbc_s1_ge_off`: epochs fixed jointly and not split, and the reverse, both counted;
  truth 0 wrong in both; 3D median by hour 3 to 6 within +5 mm of the key off.
- **F5:** F1 to F4 on the second fixture.

**Observed days 129, 130 and 132** (no truth). Products of card GCB stage 6 and part 3: `_rap_gcb6_f<day>_gc_6`
(all BeiDou), `_rap_gcb6_f<day>_gc3_6` (BDS-3 only), `_rap_gcb6_f<day>_ge_6` (G+E). Replays of WTZZ00DEU per day:
`fbc_f<day>_{gc,gc3,ge}_{on,off}`.
- **F6:** in hours 3 to 6, at every epoch where `fbc_f<day>_ge_off` holds or fixes GPS, whether `fbc_f<day>_gc_on`
  (and `_gc3_on`) holds or fixes GPS: the share of such epochs with its count, per day. Reported, no bar (with the
  key off the G+C user holds no GPS in hours 3 to 6 on any day, stage 6).
- **F7:** WTZZ00DEU 3D median by hour 3 to 6, `_gc_on` and `_gc_off` against `_ge_off`, and `_gc3_on` and `_gc3_off`
  the same, per day. The 16 receivers of each day (card GCB's lists: `scripts/clock_level/site_list_gcb_bds.json`
  with WTZZ00DEU, 10 receivers with the pair and G + BeiDou consumer knobs; `gates/gps_beidou/site_list_gcb_r65.json`,
  six without the pair plus ARHT00ATA, GPS only) on the `gc` products, key on against key off, paired
  (`scripts/clock_level/gcensus.py`): median change in hours 2 to 6 within 2 mm, every receiver worse by more than
  30 mm named; QUIN, STPM and HARB named whatever they read. The GPS-only users are expected identical (one
  constellation gives today's result).
- **F8:** the reference's own user: the two reference files of this branch (`golden_field_refound.json`,
  `golden_sim_refound.json` with the start offset 0.504167 added; first network epoch at second of week 261060 checked),
  6 h, both thread keys at 4, built-in user, key on against key off, on this branch's engine: 3D median by hour
  and held satellite-epochs by constellation (from `n_held_by_sys` with the key on, and the census `n_held` and the
  satellite trace with it off): what the split costs or gains where no BeiDou is present. On the simulator, the ring
  fix's truth audit and the user's holds in the pair form, 0 wrong.

Reading rule: a miss is a miss. A wrong hold in F2 (or F4, F5, F8) stops the list and is reported at once. Arming
the key anywhere is the author's decision.

## 5. What the split does not solve (card GCB, numbers from the first fixture's key-on replay)

Within one constellation a single low pair still refuses the whole part. At all 243 BeiDou refusals of
`_rap_gcb4r_cov_dbg` the BeiDou part would itself fail the 0.15-cycle test (C43 in 166 of them); at 172 of the 243
the GPS part passes that test (its ratio and success rate unknown from the capture). Where the BeiDou part fails, one
pair is beyond 0.15 cycle at 192 epochs, two at 49, three at 45, four at 1. So the split recovers GPS at most at the
epochs a BeiDou pair vetoes, and does not by itself bring the user's BeiDou holds.

## 2026-11-23: identity with the key off (section 3), results

- **I3** (Debug `gnss_tests --gtest_filter=Ar*:ConsumerTrace*`): at `7355d4d` 293 of 294, the one failure
  `ArFixByConstellation.OneConstellationGivesTodaysResultToTheLastBit`: with the key on and every part refused, the
  result carried the largest part's ending and search ratio but `ratio` 0, where the full-set path reports the search
  ratio on a refusal (`gates/gps_beidou/fbc/unit_i3.txt` of 21:05). Fixed in `0c50707` (the no-pass path sets `ratio`;
  the two-part refusal test checks it too); key off unchanged. At `0c50707`: 294 of 294.
- **I1** (`scripts/rt_seam_gate.ps1`, root the worktree, engines of `fe17c22` and `0c50707` built in one tree,
  sha256[:16] `6555cca3dbc21f78` and `c9146e9f908b49f6`): the first attempt (22:18) compared nothing in three of its
  four arms, which could not start on either engine ("PathResolver failed": the worktree's `data/` holds no dated
  folder and no `static/atx`); arm `cl` was identical in every file. Rerun with read-only junctions to the main tree's
  data (39 made, 39 removed after the gate): the four arms PASS, 138 files identical (`fbc/rtseam_compare2.log`).
- **I2** (the two reference files of the branch at 2 h, both thread keys at 4, the simulator file with
  `network.start_offset_hours` 0.504167): `scripts/nom_td_gate.py --whole` "RESULT IDENTICAL" on both
  (`runs_bds/_rap_fbc_id_{f,s}_{p,b}_2`; 240 user epochs each, endings `sigma_gate`, `pair_frac`, `ratio_low`,
  `no_candidates`; the trace keeps its 23 columns with the key off). The managing session's own check, sha256 file by
  file, agrees.
- The readings' engine: test branch `test/fbc-bds-2026-11-23` at `4162e9c` (this branch at `0c50707` joined with
  `net/gps-beidou-2026-11-22` at `37c9431`), `gates/gps_beidou/exe/fbc/x64-Release/gnss_processor_fbc.exe`, sha256[:16]
  `cde3ce203ccddc19` (`rapid_arm.py run` refuses an engine path without `x64-Release`; the copies are byte for byte
  the builds).

## 2026-11-23: addendum to section 4, registered before any observed run: the hold check per constellation

The managing session's rule of 2026-11-23: a constellation that fixes alone is a new way to end a search, so every
reading on the observed days (F6, F7 and F8 on the field file) states, per constellation, the holds started and ended
and the hold check's **verified**, **flagged** and **not checkable** counts, in that wording. A flag is examined against
the user's own held states and the raw data before it is called wrong (the poster's case of 2026-11-23,
`presentation/agu26/figures/v3_integer/READY_FOR_POSTER.md` section 1.1).

- **Method:** the poster's check, `scripts/grading/users.py both` of the graders worktree (`6393b45`), imported
  unchanged through `gates/gps_beidou/fbc/holdcheck_fbc.py` (two settings changed: the run names, and the BeiDou B1I /
  B3I frequencies, 1561.098 and 1268.52 MHz, which users.py does not list). Every hold of the fixing user (both signals
  of its single difference within 0.01 cycle of an integer, from the resolver's CLFRAC lines) is judged on both lanes
  against a never-fixing twin of the same products at the same epoch: verified (the twin agrees, both lanes converged
  within 0.2 cycle), flagged (the twin converged to another integer) or not checkable. Pairs: G L1C/L2W and C L2I/L6I
  (sets `gc`, `gc3`); G L1C/L2W and E L1X/L5X (set `ge`). On the poster's runs `_rap_agu3_rf1123{x,f}_144_{wtzz,cibg}`
  the tool gives the poster's counts exactly (WTZZ GPS 942 held, 687, 0, 255; Galileo 1,374, 1,374, 0, 0; CIBG GPS
  1,093, 661, 44, 388 with the G17-G05 runs).
- **Holds started and ended,** from the same held flags: the satellites of the held set at an epoch (each held
  satellite, and the epoch's reference satellite when at least one is held); a satellite that joins is a start, one
  that leaves (or whose epoch has no line) an end. With the key on, the user's run-end line (held set by constellation)
  is printed beside it.
- **Runs added:** the never-fixing twins `fbc_f<day>_<set>_flt` (key off,
  `estimation.ambiguity_resolution.ratio_threshold` 1e9, the poster's twin), and every observed replay (`_on`, `_off`,
  `_flt`) carries `logging.levels.ambiguity_resolver` debug and `logging.enable_ambiguity_resolver` true, as the
  poster's users (a log only: the CLFRAC lines). F8 on the field file: the products of its two network runs compared
  first (the key acts in the user only), then three replays of the key-off products, `fbc_f8f_{on,off,flt}`, with the
  same keys. Hours 3 to 6 and 1 to 6 are both printed; hours are the hours of the day (the observed products start at
  00:00:00).
- Every flagged run is listed with its satellites, lanes and hours, and examined before any reading is reported as a
  wrong hold.

## 2026-11-24: readings F1 to F5 (simulator), and the stop

- **Runs:** the ten replays of section 4 on the engine `gnss_processor_fbc.exe` (sha256[:16] `cde3ce203ccddc19`, test
  branch at `4162e9c`), each exit 0, the key's two trace columns present exactly in the key-on runs. 659 user epochs
  each: a replay made from a simulator arm starts at the product's minute 30.5 (the arm's start offset applied again
  from the product's first epoch), as card GCB's replays do; `fbc_s1_gc_off` gives card GCB's R4.3 hours 3 to 6 to
  0.1 mm. Hours count from the product's first emitted epoch (TOW 261060); grades are cut at its last (282630).
  Grades: `gates/gps_beidou/fbc/grades/sim_f1_f3_f4.txt` and `sim_f2_truth.txt`.
- **F1, PASS on both fixtures:** 0 exceptions. GPS is fixed or held by the key-on user at exactly the epochs of the
  GPS-alone user (seed 1: 106, 110, 120 epochs in hours 4 to 6; seed 2: 116, 120, 52, 120 in hours 3 to 6).
- **F2, PASS:** `fbc_s1_gc_on` from product hour 2 to its end, in the pair form against truth: BeiDou 1,541 held
  samples, 1,518 right, 0 wrong, 23 neither (C14 and C25, 02:56 to 03:09, |e| 0.25 to 0.29, the same samples in
  `_gc_off` and `_gc_gps`); GPS 2,434 held, 2,430 right, 0 wrong, 4 neither (G05 and G24, 02:31). With the key off the
  same user holds BeiDou 1,571 and GPS 862 samples, 0 wrong: the split brings the GPS holds back.
- **F3, MISS on both fixtures:** `_gc_on` against `_ge_off`, hours 3 to 6: seed 1 +22.9, -4.5, +7.5, -1.7 mm (hour 3
  comes before any GPS fix; `_gc_off` and `_gc_gps` read the same 0.0568 m); seed 2 -12.4, -5.8, +15.5, -5.8 mm (hour
  5; `_gc_off` 0.0349 m, `_gc_gps` 0.0375 m). `_gc_on` against `_gc_off` is within 0.8 mm in every hour: the miss is
  the G + BeiDou float, not the split.
- **F4, seed 1, PASS:** `_ge_on` and `_ge_off` 0 wrong (Galileo 2,960 and 2,578 held samples, GPS 3,386 and 3,234); the
  user -14.5, -4.8, -4.0, +0.1 mm against the key off. Hour 3: fixed only with the key off at 3 epochs, only with it
  on at 6; held only with it on at 64; hours 4 to 6 equal but for one epoch.
- **F5, seed 2:** F1 PASS (above); `_gc_on` 0 wrong (BeiDou 1,756, GPS 3,040, all right). F4: `_ge_off` AND `_ge_on`
  each hold 10 wrong Galileo samples, the same pair at the same epochs: E05 against E09, L1C 01:45:00 to 01:45:30 and
  L5Q 01:47:00 to 01:48:00, one cycle, in a group of two satellites (the pair form cannot name which). The network
  run's own built-in user (`_rap_gcb4s2_s_ge_6`) has the same pair at the same minutes, graded neither (|e| up to
  0.71). The wrong hold is there with the key off; it comes with the second fixture's G + Galileo products, outside
  the split. The user -3.2, -0.1, 0.0, +0.1 mm, PASS.
- **Stop.** By the reading rule (a wrong hold in F4 or F5 stops the list) the list stopped here and was reported to the
  managing session; F6, F7 and F8 have not run.

## 2026-11-24: the managing session's ruling on the stop, and the second fixture's wrong hold examined

- **Ruling (04:03):** the wrong Galileo hold of the second fixture is not the key's (identical with the key off and in
  the network run's own built-in user), so it does not stop the key's readings; the observed replays and F8 go ahead
  with the hold check of the addendum above. F3 stays a miss as registered; the reading that the two-constellation
  float, not the split, carries it (key on against key off within 0.8 mm in every hour) stands beside it.
- **The wrong hold, examined** (card GCB part 3 on its branch, section "the second fixture's 'wrong' Galileo hold is two
  floats, not a hold", `a402ee5`): at the ten samples the user made no fix (`sigma_gate`, `n_held` 0); the grader's held
  rule took two float satellites whose variances agreed within 1 % for a hold. With the user's own held count added
  (`gates/gps_beidou/fbc/pairfree_userheld.py`), all ten simulator replays read 0 wrong and 0 neither: F2 BeiDou 1,402
  held samples and GPS 2,412, all right; the second fixture's G + Galileo users 2,906 Galileo and 3,376 GPS, all right
  (`fbc/grades/sim_f2_truth_userheld.txt`). The registered counts above stand beside these.
- **Queued:** the nine observed tickets (`_on`, `_off`, `_flt` per day and set) and the two F8 tickets
  (`gates/gps_beidou/fbc/ticket_fbc_f8.py`: the reference files on the branch's engine `c9146e9f908b49f6`, key on
  against off, the simulator file with its start offset).

## 2026-11-24: the complete simulator check (every held single difference against truth) and F8

The managing session's order of 2026-11-24: the truth checks above use `pairfree_bds.py`, whose held rule (a satellite
at its group's smallest variance with another there, within 1 %) both takes equal-variance floats for holds and MISSES
holds whose satellites' variances differ (on the key-on field reference user it finds a held GPS satellite at 32 % of
the epochs the user holds GPS). A check that sees part of the holds is not a stop line.

- **Coverage of the earlier readings by that rule** (`gates/gps_beidou/fbc/grades/sharedmin_coverage.txt`; the share of
  the user's held epochs, by `n_held_by_sys`, at which the rule finds any held satellite of the constellation): F2
  (`fbc_s1_gc_on`) BeiDou 53 %, GPS 69 %; F4 (`fbc_s1_ge_on`) Galileo 74 %, GPS 76 %; F5 (`fbc_s2_gc_on`) BeiDou 45 %,
  GPS 75 %, (`fbc_s2_ge_on`) Galileo 76 %, GPS 78 %; F8 simulator (`fbc_f8s_on_6`) Galileo 75 %, GPS 76 %. The key-off
  users record no count per constellation; against `n_held` of any constellation the rule covers 64 to 100 % of their
  held epochs. So each "0 wrong" above holds for that share of the holds only.
- **Debug identity first** (`fbc/debug_identity.py`): the key-on replay of the first fixture rerun with
  `logging.levels.ambiguity_resolver` debug and `logging.enable_ambiguity_resolver` true against the plain replay:
  positions, the satellite trace and every log identical, the resolver's own log aside, with only wall-clock text masked
  (the run folder's name, one parse time, the backlog seconds) (`fbc/grades/debug_identity.txt`).
- **The check** (`fbc/truth_clfrac.py`): a pair is held when its single difference on both signals of the
  constellation's pair sits within 0.01 cycle of an integer in the resolver's CLFRAC lines (no variance rule). Its
  integer is compared with the truth difference N_i - N_ref. The products carry the network's integer datum (one
  whole-cycle offset per satellite and signal), so a right hold equals truth plus that frame difference; the frames are
  solved once per run from all held samples together (an integer least-squares fit, no window and no mode) and every
  sample's residual must be 0. In every run below each satellite needed one frame value only (no frame change), and
  every residual is 0.
- **Results, product hour 2 to its end, held samples (two signals per held pair-epoch), all right, 0 wrong:**
  - first fixture: `_gc_on` BeiDou 2,428 and GPS 2,608; `_gc_off` 1,828 and 1,402; `_gc_gps` GPS 2,606; `_ge_off`
    Galileo 2,694 and GPS 2,866; `_ge_on` 2,868 and 3,290;
  - second fixture: `_gc_on` BeiDou 4,238 and GPS 3,044; `_gc_off` 4,176 and 3,026; `_gc_gps` GPS 3,042; `_ge_off`
    Galileo 2,972 and GPS 3,264; `_ge_on` 3,042 and 3,530;
  - F8, the reference's built-in user on the simulator (replays of the key-off products from their first epoch, equal
    to the built-in users hour by hour): key on Galileo 2,910 and GPS 3,284; key off 2,696 and 2,868.
  - Coverage: 100 % of the user's held epochs in every run (by `n_held_by_sys` per constellation with the key on; by
    `n_held` over all constellations with it off).
  Files: `fbc/grades/truth_clfrac_s1_gc.txt`, `truth_clfrac_t2.txt` to `_t5.txt`, `truth_clfrac_keyoff_union.txt`.
- **F8** (the reference files of this branch, 6 h, key on against key off, the branch's engine `c9146e9f908b49f6`): the
  network products are identical with the key on and off on both files (`products.txt`, `network_solution.csv`,
  `network_ring_fix.csv`, `network_chain_edges.csv`). The built-in user, 3D median by hour 3 to 6: field 9.4, 9.2, 7.5,
  6.1 mm against 26.0, 11.7, 7.8, 6.6; simulator 19.5, 22.1, 18.0, 16.1 against 33.1, 26.8, 22.0, 16.0. The ring fix's
  truth audit is unchanged (406,385 right, 0 wrong). Field hold check (`fbc/grades/f8_field_holdcheck.txt`; replays of
  the key-off products equal to the built-in users hour by hour), hours 1 to 6: key on GPS 2,062 held, 1,594 verified,
  0 flagged and examined, 468 not checkable; Galileo 1,602, 1,548, 0, 54; key off GPS 1,468, 1,217, 0, 251; Galileo
  1,378, 1,378, 0, 0; with the user's own held count as the judge the same within 2 samples. Holds started and ended,
  hours 3 to 6: key on GPS 18 and 16, Galileo 13 and 10; key off GPS 30 and 23, Galileo 16 and 10. The key's run-end
  line: Galileo 505 searched, 12 fixed, refused ratio above the bound 478; GPS 501 searched, 12 fixed, ratio above the
  bound 473. The held counts by the shared-minimum rule in `fbc/grades/f8_held_by_constellation.txt` are withdrawn there
  (the rule missed the key-on GPS holds of hours 3 and 4).
- **The frame rule, kept in its strong form** (the managing session's acceptance, 2026-11-24): one frame value per
  satellite and signal for the whole run, and every held sample's residual 0. A second value for any satellite (a frame
  change inside a run) is a finding, not a fit: it shows as samples with a residual other than 0, which the grader
  counts wrong and names, and it is reported, never absorbed by a second fitted value.

## 2026-11-24: readings F6 and F7 (WTZZ00DEU) on the observed days, with the hold check

The 27 replays of section 4 and its addendum (`fbc_f<day>_<set>_{on,off,flt}`, days 129, 130 and 132, sets `gc`, `gc3`,
`ge`), each exit 0, 720 epochs. Hours from 00:00 (the products' first emitted epoch). Grades:
`gates/gps_beidou/fbc/grades/observed_f6_f7.txt`, `observed_holdcheck_table.txt`, `holdcheck/<day>_<set>[_userheld].txt`.

- **F6** (hours 3 to 6: of the epochs at which `_ge_off` holds or fixes GPS, the share at which the G + BeiDou user does).
  Key on, all BeiDou: day 129 77.7 % of 314 epochs, day 130 72.6 % of 463, day 132 95.8 % of 307; key off 0 % on every
  day. BDS-3 only, key on: 75.8, 30.2, 96.1 %; key off 100, 35.0, 95.8 %. With the key off "GPS held" is read from the
  all-constellation `n_held` (an upper bound: with BDS-3 only the key-off user's holds may be BeiDou alone); the hold
  check below counts GPS apart.
- **The hold check per constellation** (hours 3 to 6; held / verified / flagged and examined / not checkable; holds started
  and ended), the judge with the user's own held count (the registered form within 6 samples of it):
  - all BeiDou, key on: day 129 GPS 1,228 / 950 / 0 / 278 (13, 12), BeiDou none held; day 130 GPS 1,209 / 1,009 / 0 / 200
    (16, 10), BeiDou 172 / 172 / 0 / 0 (5, 1); day 132 GPS 1,710 / 1,252 / 0 / 458 (20, 13), BeiDou 412 / 412 / 0 / 0 (5, 3).
    Key off: nothing held on any day.
  - BDS-3 only, key on against off: GPS day 129 1,154 against 1,052, day 130 430 against 271, day 132 2,054 against 1,858;
    BeiDou 1,383 against 1,380, 1,087 against 414, 850 against 850; 0 flagged in all; GPS holds started and ended 13 and 12
    against 25 and 22 (day 129), 9 and 7 against 5 and 0 (130), 14 and 14 against 17 and 17 (132).
  - GPS + Galileo, key on against off: GPS 1,068 against 1,054, 1,790 against 1,746, 1,808 against 789; Galileo 1,044
    against 1,012, 1,138 against 1,078, 1,857 against 1,142; 0 flagged in all.
  - No flag on any day, set or key, so no flag needed examining.
- **F7, WTZZ00DEU 3D median by hour 3 to 6** (mm; the registered comparison against `_ge_off`):
  - day 129: `_gc_on` 9.0, 11.5, 17.0, 15.8; `_gc_off` 21.4, 16.8, 24.8, 19.3; `_gc3_on` 7.1, 15.5, 14.6, 9.2; `_gc3_off`
    7.1, 15.4, 14.6, 9.2; `_ge_off` 11.4, 32.8, 37.9, 5.2;
  - day 130: `_gc_on` 42.1, 29.7, 45.9, 20.6; `_gc_off` 42.1, 31.6, 51.2, 15.2; `_gc3_on` 35.2, 29.9, 46.0, 21.4; `_gc3_off`
    25.1, 53.4, 58.6, 26.5; `_ge_off` 19.8, 35.9, 43.9, 38.1;
  - day 132: `_gc_on` 33.0, 17.7, 20.3, 8.5; `_gc_off` 36.8, 39.3, 29.2, 16.5; `_gc3_on` 31.4, 11.2, 30.2, 15.7; `_gc3_off`
    30.9, 12.4, 30.9, 16.1; `_ge_off` 34.5, 26.9, 15.1, 6.2 (`_ge_on` 15.9, 10.0, 9.8, 8.3).
  - Key on minus off, all BeiDou: day 129 -12.4, -5.3, -7.8, -3.5; day 130 0.0, -1.9, -5.3, +5.4; day 132 -3.8, -21.6, -8.9,
    -8.0. BDS-3 only: day 129 within 0.1; day 130 +10.1, -23.5, -12.6, -5.1; day 132 +0.5, -1.2, -0.7, -0.4.
  - The census of the 16 receivers (F7's second part) has not run: its size waits on the managing session.

## 2026-11-24: paused on the author's word

Paused on the author's word, 2026-11-24 (the managing session's message of about 07:35). **State:** F1 to F8, the hold
check and the complete simulator check are recorded above; the 16-receiver census on the reference's armed GPS + Galileo
products (the managing session's order of 07:19: key on and a never-fixing twin per receiver against the existing key-off
replays `runs_irm/_rap_arm_<day>_<site>`, which stand: `fbc_c129_quin_off` is identical to `runs_irm/_rap_arm_129_quin`,
`gates/gps_beidou/fbc/grades/census_control_identity.txt`) is not graded: it is read whole or not at all. **Exist** (exit 0,
`runs_bds/_rap_fbc_c129_<site>_{on,flt}`): day 129 ANMG, ARHT, ASCG, BADG, BAKE, CEDU, QUIN (14 replays, plus
`fbc_c129_quin_off`). **Withdrawn before queuing** (82 replays): day 129 CHTI, DAV1, HARB, KOKB, POHN, SCRZ, STPM, UTQI, WUH2;
days 130 and 132, all 16 receivers; key on and twin each. **Next step:** queue the 82 (the ticket lists
`gates/gps_beidou/fbc/census_chain{A,B}_full.txt`, skipping every tag whose run folder has an exit code), then grade the
census whole with `gates/gps_beidou/fbc/census_fbc.py` (control `irm`); then, announced before queuing and only if the
queue allows, the same on the GPS + BeiDou products without twins.

## 2026-12-27: written anew on today's resolver, and the proof registered before any run

**Why now.** With BeiDou in the network one BeiDou pair off its integer would refuse GPS and Galileo at the receiver as well
(`D:/GnssProcessorSupport/gates/week_1221/orders/full_network_1227.md`; the key is needed when the receiver fixes BeiDou). The branch of November does not
fit any more: it judged each constellation by its own copy of the tests of that day, and the resolver has gained tests since (the pair test in the
fraction's own scale, the settle, common-fraction, small-call and odds conditions, the second search over the rule's own lanes).

**How it is built now.** No test is copied. A constellation's candidates are cut out of the epoch's search problem with their block of the covariance and their
runs of the settle condition (`partOfSystem_`), and the same search and acceptance that judge the joint set judge them (`searchWithFallback_`), the second
search included. A constellation that passes is written into the state first; the next one is searched on the filter's own float all the same and written
on top. Taken one after the other, independent rows give the update of all rows together (unit case with correlated constellations: state within 1e-12 m,
covariance within 1e-18 m2). With one constellation the joint search itself runs. Endings, events, counters and the two trace columns as in section 2;
the worst fraction of a part is no longer reported (the pair test's own lines have it).

**Beside the split, unchanged:** the gates ahead of the search (first ten epochs, position sigma) and the release of contradicted holds judge as before.

**Registered proof.** Controls: rerun F's receiver starts (`runs_rF`, int 5479a8b, engine m1227r51). Runs `runs_uszs/_rap_FB_*` with the key alone added.

1. **Key off:** 40 starts of every row on the new engine: the same bytes as the control in every trace and in the log but for wall times.
2. **Key on, GPS alone:** 20 starts: the same positions and holds to the byte (one constellation); two trace columns more.
3. **Key on, two systems:** all 434 starts of the record (`GL15q0l4`, `GS15q0l4`, `GL15hq0l4`, `GS15hq0l4`, the simulator's `GL15sq0r4`, `GS15sq0r4`, the regional
   `RL15`, `RS15`). Forecast:
   - held integers other than the control's, free of frames: 0 on the simulator and in the field; every held pair of the simulator's right;
   - the first lasting hold: the middle moves by at most 1 minute; more starts sooner than later;
   - the held share after the first hold not lower;
   - settled error: the middle within 0.3 mm, no start worse by over 1 cm.
4. **Harm,** by the rule of `orders/adopt_1227.md`: a wrong integer; a start worse by over 1 cm in its settled error that one named decision does not explain; the
   middle of hours 2 to 6 worse by over 1 mm; first lasting holds later by over 2 minutes at more starts than sooner by as much.
5. **Its case** needs BeiDou at the receiver: the simulator's BeiDou fixture on today's network (step 1 of the full-network program, the session regional-loss).
   Until then the old readings F1 to F5 stand for it.

**Short set first** (`D:/GnssProcessorSupport/gates/week_1221/orders/rapid_1227.md`, written before any run): lines 1 to 3 on 18 starts, about 3 minutes: key off 4 starts; key on 2
with GPS alone and twelve with two systems (145 BAKE and UTQI, 146 ARHT and ASCG, 143 WUH2 and POHN, 144 WTZZ, 153 WTZZ and 155 DAV1 of 5 h, the simulator's S10, S30 and SZZ).
Read on so few, "more starts sooner than later" is a sign and no result. The 434 starts come once, as the last check before an arming.

## 2026-12-27, 12:56: the short set refutes the form that searches each constellation alone from the start

Engine `gnss_processor_user53_eq.exe` (c660b99b1802846b), controls of rerun F; the simulator's three on rerun E's network, because rerun F's product file was damaged that hour. Reader
`D:/GnssProcessorSupport/gates/userside_1221/fbc/read_fb.py`.

- **Key off, four starts:** every trace the same bytes.
- **Key on, GPS alone, two starts:** positions, held pairs and stated errors the same digits; two trace columns more.
- **Key on, two systems, twelve starts: the first lasting hold is later at all twelve,** by 3.5 to 21 minutes (13.5 to 33.0 at WUH2 on day 143, 24.5 to 44.5 at the simulator's S30). Forecast was a middle within 1 minute,
  and more starts sooner than later. The harm line (later by over 2 minutes at more starts than sooner) is met: **refuted.**
- After the first hold nothing is lost: the last hour within 1 mm at every start, the stated error honest at every start.

**Why,** at WUH2 on day 143: at minute 13.5 the ten pairs of both systems pass the tests together, and the position error falls from 33 to 6 cm. Alone, each system fails the ratio test until minute 30. The floats of the two
share the receiver's position and wet delay, so each sharpens the other's; a search per constellation gives that away. "The conservative side", as section 2 has it, costs most where a receiver needs it: at its start.

### The second form: the whole set first

The key's purpose is that one bad pair of BeiDou does not refuse GPS and Galileo. For that the constellations need to be taken apart only when they are refused together. So:

1. All constellations together, as today. Passed: today's result, to the last bit.
2. Refused: the largest set of whole constellations that passes: all but one, then all but two, down to each alone. Among sets of one size the one with the most candidates.
3. Those left are judged again among themselves, on the state with the accepted ones in it.
4. Nothing passes: the call ends as today's.

With three systems and one bad BeiDou pair the receiver then has the common fix of GPS and Galileo, not two fixes apart. Every set meets every test of today; none is new, none is left out.

**Forecast, written before its build and any run** (same twenty runs, folders `_rap_FB2_*` with the key on, `_rap_FB3_*` with it off):

- key off: every trace the same bytes; key on with GPS alone: positions, held pairs and stated errors the same digits;
- key on, two systems, twelve starts: the first lasting hold later at none by over 1 minute (an epoch that passes whole gives today's fix), sooner at some, by one system alone;
- 0 held integers other than the control's, free of frames; the last hour within 1 mm; no start counts by card GJW's reading of the stated error (`GF_L5_SPEC.md`, reading 7 with A5).
- **Harm:** a wrong integer; a first lasting hold later by over 2 minutes at more starts than sooner; a start over 1 cm worse in its last hour; a start that counts by the stated error. A system that passes alone before the whole
  set could be wrong: that is where a wrong integer would come from.
- **Its case,** a bad BeiDou pair, still needs BeiDou at the receiver (step F of the full-network program). A unit case shows it: GPS and Galileo get the result they have together without BeiDou.

## 2026-12-27, 13:17: the second form on the short set: no cost

Engine `gnss_processor_user53b_eq.exe` (4e11f96a2303f31e, 225 of 225 named unit cases), the same eighteen starts and controls; readers `fbc/read_fb.py`, `adopt/ints2.py`, `adopt/honest.py` in `D:/GnssProcessorSupport/gates/userside_1221/`.

| | forecast | read |
|---|---|---|
| key off, four starts | every trace the same bytes | the same bytes |
| key on, GPS alone, two starts | the same digits | the same digits |
| key on, two systems: first lasting hold | later by over 1 minute at none, sooner at some | the same epoch at all twelve (**"sooner at some" missed**) |
| last hour | within 1 mm | within 0.1 mm |
| held integers, free of frames | 0 different | 0 different in the nine starts of the record's days (128,000 satellite-epoch-signals); the simulator's three were not compared this way: their network is another run |
| stated error | no start that counts | none; no minute more over three stated sigmas anywhere |

- **It acts:** at all twelve it fixes one system alone at epochs where the whole set is refused, 1 to 15 epochs at nine of them, 89 at WUH2 (GPS), 62 at BAKE and 147 at UTQI (mostly Galileo). At those three the other system is refused by `pair_frac` nearly
  every time (89, 61 and 143 epochs): one pair off its integer, the BeiDou case in small.
- **What it gives with two systems:** more pairs held on average at BAKE (10.8 to 11.3), UTQI (9.2 to 9.8) and WUH2 (9.4 to 9.5); the middle error from minute 60 on 0.9 mm larger at UTQI and 0.4 at WUH2, equal at the other ten.
- **Harm:** no line met.

**Proven so far:** no cost for GPS and Galileo. **Missing:** its case with BeiDou at the receiver (step F), and the full set once before an arming.

## 2026-12-27, 13:35: the second reader's point: stop at the first set that passes

Second reading by regional-loss (`D:/GnssProcessorSupport/gates/full_network_1227/beidou/fbc_review/SECOND_READING_FBC.md`): agree to the merge with the key off; before it is switched on, step 3 of the second form should go or get a test.

- **Correction to "The second form", step 3.** It says that those left are judged "on the state with the accepted ones in it". That was not so: their part was cut from the filter's own float, and only the write-back used the new state. Their integers could
  contradict the position the first set had just given, and no test compared the two.
- **In numbers** (the reader's model of one receiver epoch with a bad BeiDou pair): BeiDou passed alone after GPS and Galileo were fixed at 105 of 8,047 such epochs, at 51 of them with a wrong integer. In the twelve starts the step never acted (339 epochs
  with one system fixed alone, at none the other after it).
- **Changed as proposed:** the first set that passes is the last. The others stay float until the whole set, or a larger set with them in it, passes. The same set is no longer searched twice.
- **Of two sets with equally many pairs** the first in letter order is taken: BeiDou and Galileo before Galileo and GPS. Both have met every test.
- **The counters and log lines of the tests count searches,** several in an epoch whose whole set is refused.

**Forecast, before the build:** the same eighteen starts as in the section above, the same bytes as there in every trace, since the step never acted; the log lines of the repeated search are gone. Two unit cases more in all since the first form: two systems that
pass only alone give one fix; three systems with a bad BeiDou pair.

## 2026-12-27, 13:55: the shortened form, and its own case with BeiDou at the receiver

**The shortened form** (engine `gnss_processor_user53c_eq.exe`, e57c7247467a3163): the fourteen starts with the key on give every table of the longer form to the byte, as forecast. Unit cases 226 of 226 named (`gnss_processor_user53d_eq.exe`, 2bd724657be4db3d: the same code, one test scene mended).

**Its case.** The simulator's network with BeiDou's integers (regional-loss, `runs_gec/_rap_D1_sim_6`, 0 of 182,256 held link-epochs wrong), three receivers with three systems from 01:31, 74.5 minutes with the network. In a copy of the product file one BeiDou satellite of each
receiver gets 0.3 cycle more on L2I and on L6I: the wide lane stays whole, the narrow lane is off. Forecast `D:/GnssProcessorSupport/gates/userside_1221/fbc/FORECAST_beidou.md`, reader `fbc/read_bds.py`, runs `runs_uszs/_rap_{BD0,BD1,BP0,BP1,BG0}_*`.

| first lasting hold, minutes | S10 (C36) | S30 (C44) | SZZ (C25) |
|---|---|---|---|
| nothing planted, key off (BD0) and on (BD1) | 10.0 and 10.0 | 16.0 and 16.0 | 15.5 and 15.5 |
| planted, key off (BP0) | 33.5 | 26.5 | never |
| **planted, key on (BP1)** | **25.5** | **16.5** | **23.5** |
| planted, BeiDou switched off, key off (BG0) | 54.0 | 24.5 | 28.0 |
| middle error of the last half hour, cm: BD0, BP0, BP1, BG0 | 1.8, 1.3, 1.3, 2.6 | 2.7, 5.4, 5.4, 3.2 | 1.8, 3.7, 1.6, 1.9 |

- **The key does what it is for:** at all three the first set it accepts is GPS with Galileo, without the bad system. It is sooner than a receiver without BeiDou by 4.5 to 28.5 minutes, since BeiDou's floats still help. GPS and Galileo integers: 0 different from BD0's in every run (BP1: 3,441 satellite-epoch-signals).
- **Missed:** "within 3 minutes of BD0 at all three" (S30 alone). Without the bad system there are fewer satellites; BD0 was the wrong comparison.
- **Harm line 5 is met: the planted satellite is held with the key on,** at S10 from minute 25.5 and at S30 from 24.0. Today's code holds it as well, from 33.0 and 26.0. It is not the key's set that brings it in but the whole set, one or some epochs after GPS and Galileo are
  held (S10: ratio 4.98 for sixteen pairs, against 4.46 for the nine of GPS and Galileo the epoch before). 0.3 cycle rounds to the true integer, so a right integer is held on a biased phase; it costs S30 2.7 cm in both runs. The key brings that 2 to 7.5 minutes forward.
- **So it protects the other systems from a bad one; it does not find the bad one.** That stays with the pair tests, and with the network's settled flags where the phase biases come from.

**Proven: mends its case. Missing before an arming:** the full set of 434 two-system starts once, and day 146 with real BeiDou phases (regional-loss's network).

## 2026-12-27, 14:35: day 146 with real BeiDou phases, six receivers

Network with BeiDou's integers, 00:00 to 03:15 (regional-loss, `D:/GnssProcessorSupport/warm/gec_beidou1227b/evseed_D1_n146`; it missed its own bar at SYOG00ATA, 69 S, where GPS and Galileo links are a cycle off for an hour). Receivers from 01:00 for 2 h 15 min with three
systems, engine `gnss_processor_user53d_eq.exe` (the form of fb90214); runs `runs_uszs/_rap_B60_146_*` (key off) and `_rap_B61_146_*` (on); forecast at the end of `fbc/FORECAST_beidou.md`, reader `fbc/read_146.py`. BAKE, BADG, UTQI and SCRZ do not track both BeiDou signals.

| | ASCG | CIBG | WTZZ | WUH2 | KOKB | DAV1 |
|---|---|---|---|---|---|---|
| epochs of 270 with a smaller set fixed, key on | 171 | 6 | 24 | 70 | 36 | 66 |
| first lasting hold, min: two systems (rerun F), three with the key off, on | 16.5, 11.5, 11.5 | 10.5, 10.0, 10.0 | 14.5, 8.5, 8.5 | 13.5, 8.5, 8.5 | 15.5, 11.5, 11.5 | 10.5, 8.5, 8.5 |
| middle error of the last hour, mm: the same three | 15.8, 25.8, **14.9** | 9.3, 9.2, 9.2 | 11.3, 13.0, 13.0 | 33.2, 31.0, 31.0 | 34.1, 31.4, 31.4 | 9.6, 8.0, 8.1 |

- **The key acts at all six** (forecast three or more): on real data the three systems are refused together and fewer are fixed at 6 to 171 epochs of 270; the refusal comes mostly from the pair test and its conditions.
- **It costs nothing:** the same first lasting hold and the same share of epochs with a hold at all six; the last hour within 0.1 mm at five.
- **At ASCG it gives back what BeiDou took:** without the key the third system makes that receiver 10 mm worse than two systems do; with it, 1 mm better. There GPS and Galileo are fixed without BeiDou at 160 epochs.
- **GPS and Galileo integers:** 0 different between key on and off (35,900 satellite-epoch-signals), 0 against rerun F's two-system starts (17,900), DAV1 near SYOG among them.
- **Stated error:** the same minutes over three stated sigmas with and without the key.
- **Missed:** "a first lasting hold sooner by over 2 minutes at two or more": none is sooner. The planted case shows that gain, this day does not. **Harm:** no line met.

Beside the key: with BeiDou the first lasting hold comes 0.5 to 6 minutes sooner than with two systems at all six (the networks differ too).

**Missing before an arming:** the 434 two-system starts of the record once.

## 2026-12-27, 15:00: day 146 on the better network, and who causes the refusals

Network `runs_gec/_rap_E2_n146_3` (regional-loss, 00:00 to 03:00): rerun G's settings with BeiDou beside; SYOG00ATA's wrong links are gone, no GPS or Galileo integer differs from rerun G's network. The same six receivers from 01:00 for two hours, on rerun G's arms; runs `runs_uszs/_rap_E60_146_*`
(key off), `_rap_E61_146_*` (on), `_rap_E62_146_*` (off, without C24 and C25); readers `fbc/read_e2.py`, `fbc/who_refuses.py`; forecast at the end of `fbc/FORECAST_beidou.md`.

| | ASCG | CIBG | WTZZ | WUH2 | KOKB | DAV1 |
|---|---|---|---|---|---|---|
| epochs without a fix after the first hold: key off | 53 | 5 | 40 | 83 | 9 | 6 |
| the same without C24 and C25 | 53 | 5 | **6** | 83 | 9 | 6 |
| first lasting hold, min: key off, on | 11.0, 11.0 | 11.0, **8.0** | 9.0, 9.0 | 8.5, 8.5 | 10.5, 10.5 | 8.5, 8.5 |
| middle error of the last hour, mm: key off, on | 19.8, 19.8 | 8.9, 8.9 | 10.1, 10.1 | 39.4, **36.0** | 19.0, 19.0 | 9.8, 9.8 |

- **The key again costs nothing.** After the first hold every epoch has a fix with the key on. CIBG holds 3 minutes sooner; WUH2 gains 3.4 mm in its last hour and is over three stated sigmas for 4.0 minutes in place of 9.5.
- **GPS and Galileo integers:** 0 different between key on and off (32,000 satellite-epoch-signals); 0 against rerun G's receivers at the three that had run by then (ASCG, CIBG, DAV1).
- **Missed:** "ASCG better by over 5 mm". On this network ASCG is refused at 53 epochs in place of 167, and the key changes nothing in its last hour. **Harm:** no line met.

**The two satellites the network's lock alarm marks** (C24 +0.41 cycle from 00:48, C25 +0.47 from 01:28):

- **WTZZ:** they are the cause. Without them 6 of its 40 epochs without a fix are left. It has C24 in view all the time and C25 for 145 of 240 epochs.
- **ASCG:** they are not, though it sees both all the time: 53 epochs with and without them. Its refusals name the pair C14-C34 or come from the settle and common-fraction conditions.
- **The other four** do not see either satellite. WUH2 has the most refusals of all, by those same conditions.

So a mark on the two satellites at the receiver would help a receiver like WTZZ, and the key covers the rest.

## 2026-12-27, 15:20: the twelve common starts (three hours from 03:00)

buildtime's common list (`D:/GnssProcessorSupport/gates/warm_library/twelve.json`) on rerun G's arms, engine `gnss_processor_user53d_eq.exe`; control rerun G's own start or a twin with the key off. Forecast `fbc/FORECAST_twelve.md`, reader `fbc/read_twelve.py`, runs `runs_uszs/_rap_FC1_*` and `_rap_FC0_*`.

| two systems | first lasting hold, min | epochs without a fix after it | last hour, mm |
|---|---|---|---|
| simulator S36, S54 | 37.0, 26.0: the same | 6 to 0, 3 to 0 | 26.6, 21.6: the same |
| day 143 POHN, CEDU | 16.0, 11.0: the same | 1 to 0, 4 to 0 | 24.9, 8.8: the same |
| day 143 WUH2 | 18.5: the same | 194 to 83 | 41.8 to 41.7 |
| day 146 DAV1 | 8.5: the same | 6 to 0 | 8.2: the same |
| day 146 UTQI | 31.5 to **25.0** | 20 to 14 | 36.0 to 36.1 |

- **GPS alone, five starts:** positions, held pairs and stated errors the same digits; POHN still never fixes.
- **Integers:** 0 GPS or Galileo integers different at the seven. **Stated error:** the same minutes over three stated sigmas at all twelve.
- **Every line of the forecast met.** No line of harm.
- The minutes without a fix after the hold are not minutes without held integers: the hold goes on and new pairs wait.

**Missing before the offer:** the record's 434 two-system starts once, at 05 after round 52's bars (the managing session, 2026-12-27).

## 2026-12-27, 18:12: merged with round 52, the key off

Branch tip 0aba9b3 on int 80f3eb2; 227 of 227 named cases; engine `gnss_processor_user53e_eq.exe` (6c6154324b174f8e). Bar of the managing session (17:50): the key goes into round 53 switched off if twelve starts on the merged engine are equal with it off. Forecast `D:/GnssProcessorSupport/gates/userside_1221/fbc/FORECAST_434.md`, reader `fbc/read_434.py`, runs `runs_uszs/_rap_FD0_*` and `_rap_FD1_*`.

- **Key off, fourteen starts:** every CSV table the same bytes as rerun G's, 14 of 14. Two systems: day 143 WUH2, 145 BAKE, 146 ASCG and UTQI, 147 POHN, 154 WTZZ, 155 HARB, the simulator's S30, S36 and S10, and CHPI on the regional network twice. GPS alone: day 153 BAKE, 146 ASCG.
- **Key on, seven two-system starts of the common list:** the same bytes as the engine before the merge gave (section of 15:20).

**Ruling, 2026-12-27:** the 434 two-system starts are no condition of the merge. They decide the arming, with the group after round 53.

## 2026-12-27, 21:42: the 434 two-system starts: harm, not to be armed in this form

Engine `gnss_processor_user53e_eq.exe` (6c6154324b174f8e), control rerun G, forecast of 17:09 (`fbc/FORECAST_434.md`), 90 of 90 lines with exit 0. Readings `fbc/READ_434.txt`, `fbc/FIRST_434.txt`, page `fbc/PAGE_434.md`, readers `fbc/read_434.py`, `fbc/first434.py`,
all in `D:/GnssProcessorSupport/gates/userside_1221/`. Runs `runs_uszs/_rap_FD1_*` (key on) and `_rap_FD0_*` (twins, key off).

| | forecast | read |
|---|---|---|
| key off, twins | the same bytes | 14 of 14 |
| first lasting hold | the same at 400 or more | the same at 416, sooner at 16, later at none; one start gains a hold, **one loses it to the end** |
| last hour | within 1 mm at 420 or more | 427; the middle change 0.000 mm |
| last hour worse by over 5 mm | at two starts at most | **four** (better by over 5 mm: one): **harm** |
| stated error | no start that counts | **three that refute: harm** |
| epochs without a fix after the first lasting hold | fewer | 6,466 to 1,030 |

The integers against the control are not compared yet.

| start | first lasting hold, min | last hour, mm | more minutes over three stated sigmas |
|---|---|---|---|
| WUH2, day 144, three hours | 102.5 to 45.0 | 21.8 to **288.6** | 121.5 |
| UTQI, day 147, three hours | 37.5 to none | 13.4 to **250.5** | 145.5 |
| POHN, day 146, five hours | 25.5, the same | 109.4 to **141.2** | 98.5 |
| POHN, day 146, three hours | none to 41.5 | 81.1 to **109.1** | 12.0 fewer |

**The finding: a first fix that both systems together refused and one alone made was wrong at 2 of 16 starts; a common first fix was wrong at 1 of 418.** At the same sixteen starts the control's own first fix, 1 to 57.5 minutes later, is right wherever there is one (15 of 15).

- WUH2, day 144, minute 44.5: the position is 237 mm off, stated 73. Galileo alone passes with 3 of 13 pairs, the stated error falls to 29 mm, and the position does not come back.
- UTQI, day 147, minute 29.5: 198 mm off, stated 87. GPS alone passes with 5 of 13 pairs; 273 mm afterwards, stated 31.
- POHN, day 146, five hours: the common first fix is wrong with the key and without it. Without the key the refusals keep new pairs out. With it GPS passes alone while Galileo refuses for hours, and new pairs join the wrong position. There the refusal was the warning.

The section of 12:56 named the place ("a system that passes alone before the whole set could be wrong"); no start of the short sets had it.

**The gain on the other side is next to nothing with two systems:** at the 417 starts whose common first fix is right the last hour changes by over 1 mm at three, two better (6.7 and 1.2 mm) and one worse (2.8 mm).

**Also against the key, from day 143 with BeiDou** (`fbc/PAGE_C37_n143.md`, eleven replays of WTZZ): the key gives the fix back at 240 of 240 epochs where none passes without it. In the record's start the first lasting hold comes at 10.0 minutes for 21.0, but the last half
hour is at 18 mm for 9: once GPS and Galileo hold, BeiDou is refused to the end because of one satellite (C37) whose level is off.

## 2026-12-27, 21:44: the third form: a smaller set holds at least two systems (registered before its build and any run)

Branch `user/fix-by-system-two-2026-12-27`, code 4f62f85: one bound in `AmbiguityResolver::searchBySystem_`. The whole set first, as before. Refused, the sets of all but one, down to two systems. One system alone is never tried.

**Why this bound.** The key is for a receiver with three systems where one BeiDou satellite refuses GPS and Galileo together with it. There the smaller set is two whole systems. In the 21 runs with three systems that stand (`fbc/SIZES3.txt`) it was two systems at 1,199 epochs and
one alone at 17. A receiver with two systems has the integers of the key switched off, by construction: nothing gained, nothing lost.

**Unit cases:** one system alone is never fixed, though it passes every test by itself; with one BeiDou pair off, GPS and Galileo get the result they have together, and only their rows are written; of three of which any two pass, the first two in letter order are fixed.

**Registered,** twelve starts, engine `gnss_processor_user54_eq.exe`, runs `runs_uszs/_rap_FT_*`, forecast `D:/GnssProcessorSupport/gates/userside_1221/fbc/FORECAST_two.md`, reader `fbc/read_two.py`:

1. Two systems, six starts (the four of the section above and two that the second form fixed sooner and rightly): the record's bytes in every table, two trace columns more.
2. Three systems, three starts that never fixed one system alone: the digits of the earlier run with the key on.
3. Three systems, three starts that did: the last hour within 1 mm of the earlier run, no first fix later by over 1 minute; WTZZ on day 143 passes at 237 or more of 260 epochs.
4. At all twelve: **no fix by one system alone, first or later, where the whole set was refused.** With the second form it made the first fix of all at 16 of 434 starts.

**Harm:** a hold that is wrong where the earlier run or the record has it right; line 1 missed at one start; the first lasting hold of WTZZ on day 143 later than 15 minutes.

**Passing decides** whether round 54 may carry it, key off. The arming needs a full set on networks with BeiDou.
