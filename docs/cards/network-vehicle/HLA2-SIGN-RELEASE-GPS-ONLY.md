# HLA2: the sign release of held ring-fix links, measured on the GPS-only base (continuation of card HLA)

**STATUS**

- **id:** HLA2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [HLA](HLA-HELD-LINK-AUDIT.md) at the 60 KB bar. The sign release of card HLA's specification (build `3159283`, keys `network.ring_fix.sign_release` and `network.ring_fix.sign_release_min_frac`, off by default) measured on the GPS-only reference lineage of card GOR, on the integration engine `gnss_processor_int1130.exe`. Bar I identical; the simulator plants met (released by the existing residual monitor, not the sign); the clean simulator identical apart from the monitor's own lines. First order (2024 days 129, 130, 132): neither limit meets every bar. Second order, the author's ruling (2026 data only, E26): on days 143 to 147 the list holds 5 holds (660 minutes); both limits meet R5 (0.40, 0.45) and R6 and miss the built-in user on day 146; limit 0.10 releases every reachable list hold the run holds and misses the held share on day 146 by a gain; the 85 starts unchanged in the median; the hold check flags POHN00FSM day 146 on both sides. 2026-12-01: the day-146 user miss is a one-time decision flip of the built-in user (G24, 03:09 to 04:15); the users' gain is GUAM00GUM G09, whose wrong hold shifts the G09 phase bias by 0.1 cycle in the control; the POHN flags are the never-fixing start's offset (0 wrong by the truth position); the frame tool's self-test failure is its plant choice; the one simulator plant the 30 mm monitor misses (first holds of a satellite) is released by the sign at 33 minutes but has already spread to 14 other satellites. 2026-12-01, on the integration branch `int/2026-12-01` (three merges, identity met): the sum (release at 0.10 on the no-cap lineage with the datum-change scope and the user's keep-holds) equals the release arm on four days, keeps the simulator user's holds through the 04:42:30 handover (start 2.07 against 6.38 cm, truth 0 wrong), and on day 146 loses the release's catch of GUAM00GUM G09: without the cap its decision fraction is 0.098, below the limit.
- **dates in the text:** 2026-11-30 (engine, adaptations, list in force, results on 2024 days; the order changed to 2026 days, bar I and list); 2026-12-01 (results on 2026 days 143 to 147; moved here from card HLA); 2026-12-01 (the managing session's five questions: the day-146 user, the users' gain, the hold-check flags, the frame tool, a sign-path plant); 2026-12-01 (the integration branch int/2026-12-01 and the sum run on E26)
- **knobs / posture:** `network.ring_fix.sign_release` true with `network.ring_fix.sign_release_min_frac` 0 and 0.10 (ledger UNVALIDATED, default off), on `golden_field_gps_refound` (E26 bases `runs_gps/_tools/e26/`) and `golden_sim_gps_refound`; nothing armed.
- **code:** branch `int/2026-11-30` (worktree `D:/GnssProcessorSupport/worktrees/int1130`), engine `gnss_processor_int1130.exe` (sha256[:16] 75974136344ed64e). 2026-12-01: branch `int/2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/int1201`), engine `gnss_processor_int1201.exe` (sha256[:16] f653e65de35a6873).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gsr_*` and `_rap_agu3_rgsre*`; tools and outputs in `runs_gps/_tools_gsr/`. 2026-12-01: `_rap_gsr_id1201_*`, `_rap_gsr_sum_*`, `_rap_gsr_nc10_*`, `_rap_gsr_sumul_s_*`, `_rap_agu3_rgsrsum*`.
- **source:** the managing session (`local_b007c645`) on the author's depth-first roadmap of 2026-11-30 and his ruling of that evening on the 2026 data.

**Outcome.** On the GPS-only base, 2026 days 143 to 147 (E26): identity and the simulator bars met, though the plants test the residual monitor, not the sign. Limit 0.10 releases three of the four reachable contradicted holds by the sign 34 minutes after their decisions and cuts the contradicted minutes to 0.45 of the control; it misses the built-in user (+5.9 mm) and the held share (+2.4 points) on day 146. The 85 user starts are unchanged in the median; the hold check flags one receiver on both sides. Nothing armed. The sum run of 2026-12-01 shows the release's reach hangs on the limit: without the decision cap the contradicted GUAM00GUM G09 is decided at 0.098 and stands.

> The sections below were written in card HLA from 2026-11-30 and moved here byte for byte on 2026-12-01. Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-11-30: the sign release on the GPS-only base, its adaptations registered before any run

Order of the managing session (`local_b007c645`) of 2026-11-30, after the author's depth-first roadmap of that day
(card GOR): the build of the build order (commit `3159283`, keys `network.ring_fix.sign_release` and
`network.ring_fix.sign_release_min_frac`, off by default) is measured anew on the GPS-only base, its earlier run roots
having been deleted. Nothing is armed or adopted here; arming is the author's decision.

**Engine and branch.** Integration branch `int/2026-11-30` from `ref/gps-only-lineage-2026-11-30` (`e82a0b8`), with
`user/antenna-missing-warning-2026-11-30`, `chain/sign-release-2026-11-23` (which carries the tree-edge test, keys off)
and `qc/held-link-audit-2026-11-23` merged, and one test-only repair (`fd8043b`: two closing lines of
`RingFixPlant.ChordModeMovesBothCarriedEntries` lost in `392797c`). Release engine
`gates/exe/x64-Release/gnss_processor_int1130.exe`, sha256[:16] 75974136344ed64e. Bar I (identity, keys off): against
`gnss_processor_int1123k.exe` on the 2 h GPS-only simulator arm (`runs_gps/_rap_gps0_s_2h_k` against
`_rap_gsr_id_s_2h_n`) and a 2 h GPS-only day-129 arm (`_rap_gsr_id_f129_2h_{k,n}`), `nom_td_gate.py --whole`:
RESULT IDENTICAL on both (outputs `runs_gps/_tools_gsr/barI_{s,f129}.txt`).

**Adaptations to GPS-only (items 9 to 11 of the specification, readings R1 to R8 of the build order).** Every bar is
taken over as registered; only the runs it is read on change.

1. Base. Every GPS + Galileo run named by the specification, the build order and addendum 3 (`runs_irm/_rap_a22h_*_6`,
   `_rap_nbf_h_*_6`) is replaced by its GPS-only counterpart of card GOR: `runs_gps/_rap_gps0_{s,f129,f130,f132,n145}_6`.
   Every arm of this section is a copy of one of these arm files (`rapid_arm.py make --base <its arm.json>`) with only
   the keys named below changed (checked key by key, `runs_gps/_tools_gsr/make_arms.py`). Runs under
   `D:/GnssProcessorSupport/runs_gps`, prefix `_rap_gsr_`, 6 h, 4 threads, through the run gate at priority 3.
2. Engine on both sides. The control of each bed is the baseline arm unchanged, run on `gnss_processor_int1130.exe`
   (keys off): `_rap_gsr_ctl_{s,f129,f130,f132,n145}_6`. Every key-on run is read against it.
3. Days. 2024 days 129, 130, 132 as registered, and 2026 day 145 (the GPS-only day of card GOR, from which no limit was
   read) with the same bars.
4. The third run of the contradiction rule, re-made GPS-only: the S15 arm of stage A1 on the GPS-only base,
   `network.ring_fix.sigma_scale` 1.5 on each field arm, `_rap_gsr_s15_{f129,f130,f132,n145}_6`, on the same engine.
5. The contradiction rule (item 1, with the first addendum's evidence (i) by the second frame tool, and item 1's
   evidence (ii)), applied to GPS links: a hold of run R that carries report 0's sign (largest |z| of the 30-minute
   narrow-lane mean above 5) where `manager_integer_frames2.py` (R against the day's third run) names the link
   DIFFERENT or NOT ATTRIBUTABLE and the third run, on the other integer, is flat (largest |z| below 3), both holding
   it over half the named span or more (a station of two links: its other link read too, the pair counted once); or
   a hold R gives up and decides again in the same arc on integers changed free of frames, the sign gone. z against
   each run's own null (`hl_core.candidates`). The minutes of a hold are (last - first epoch) / 60 + 0.5. Tool
   `runs_gps/_tools_gsr/contra.py`; the frame tool's self-test must pass on each pair it reads.
6. Item 9 (simulator plants). GPS-only simulator (first epoch 00:31:00), `network.inject` kind `ring_fix_plant`, mode
   `chord`, `delta_cycles` 1 (both bands' held integers and carried entries one cycle up: one narrow-lane cycle, the
   wide lane unchanged), at 02:30:00 (second of week 268200, the settled network). Links chosen from the baseline's
   holds standing from before the plant to the run's end (`_tools_gsr/pick_plants.py`): well observed
   S34000SIM G31 (15 stations hold G31 and 8 links are held at the station at the plant epoch; decided at 01:57 at a
   fraction of 0.152); edge S19000SIM G29 (4 links held at the station, the fewest among such holds decided at 0.10 or
   more; decided 01:35 at 0.130). Both decisions sit above 0.10, so each plant runs at both limits, 0 and 0.10
   (`_rap_gsr_{plw,ple}_{on0,on10}_s_6`); the same plant with the keys off (`_rap_gsr_{plw,ple}_off_s_6`) is a reading
   without a bar (what the existing residual monitor does alone). Bar as registered: released within 75 minutes of the
   plant, decided again on the true integer within 120 minutes of the release, the truth audit (`audit` column of
   `network_ring_fix.csv`) WRONG only on the planted link and only from the plant to the release.
7. Item 10 (clean simulator). The GPS + Galileo base had two reference simulator runs; the GPS-only base has one, run
   at both limits instead (`_rap_gsr_{on0,on10}_s_6`). Bar as registered: no release with the sign as trigger;
   products and every trace other than the monitor's own identical to the control (`nom_td_gate.py --whole
   --no-arm-check` on copies of both runs with the monitor's own lines removed: `RINGFIX sign_open` rows of
   `network_events.csv` and the sign's log lines); truth audit 0 wrong.
8. Item 11 and R4 to R8 (observed days 129, 130, 132, 2026 day 145; limits 0 and 0.10:
   `_rap_gsr_{on0,on10}_{f129,f130,f132,n145}_6`).
   - R4: every hold of the list in force (below) that the trigger can reach is released (a monitor release of the
     link inside the hold's span; the trigger form stated). At limit 0 all of them; at 0.10 those decided at a
     fraction of 0.10 or more. Bar: all of them.
   - R5: the minutes for which holds stand contradicted (rule 5, the day's third run) at most 0.6 times the control's
     by the same rule, on the sum over the four days at each limit as registered (639 of 1,065 was a sum over days);
     both numbers stated, and each day's ratio.
   - R6: no new decision that the third run's integers and the sign contradict: no hold decided after a sign release
     (event `hold` with `after_sign`) is on the arm's list by rule 5. Readings without a bar: releases per run,
     releases that come back on the same and on other integers, links marked physical with the sign after the second
     decision, held link-epochs lost against the control.
   - R7: the built-in user's 3D median by hour (`closed_loop_trace.csv`, hours from the user's first epoch) within
     +5 mm of the control in hours 3 to 6 on each day; held share of G:L1C/L2W (held rows over all rows of the family,
     hours from the first emitted epoch) within 2 points of the control per hour in hours 3 to 6 (one constellation).
     The built-in user of day 145 is float and undifferenced (card GOR); the bar applies unchanged.
   - R8 (reading): GPS integers free of the frame against the control (`manager_integer_frames2.py`, self-test), each
     difference listed.
9. Users (readings without a bar, on the limit that reads better by R4 to R7): the 17 fixing starts of 2026 day 145
   (03:00, 3 h) and the 16-site census of day 129, each replayed on the key-on products and on the control's
   products, made as card GOR made them.

A miss of bar I or of a simulator bar (items 6, 7) stops that step; a miss stays a miss.

## 2026-11-30: the list in force on the GPS-only base, registered before any key-on run

Read from the baseline `runs_gps/_rap_gps0_<day>_6` (each control `_rap_gsr_ctl_<day>_6` reproduces it: products and
`network_ring_fix.csv` byte-identical on all five beds) against the GPS-only third run `_rap_gsr_s15_<day>_6` (all
four exit 0), by rule 5 of the adaptations (`runs_gps/_tools_gsr/contra.py`, outputs `_tools_gsr/out/list_<day>.txt`
and `.csv`). Fractions are those of each link's decision on this base; minutes are hold minutes.

| Day | Link | Held | Decided at fraction | Minutes | Evidence |
|---|---|---|---|---|---|
| 129 | GCGO00USA G08 | 01:26 to 03:44 | 0.039 | 138 | (i) DIFFERENT 02:43 to 03:44; baseline max abs z 9.3, third run 1.2 |
| 129 | GCGO00USA G02 | 01:51 to 05:59 | 0.097 | 248 | (i) DIFFERENT 04:42 to 05:59 (10.3 against 0.6) and NOT ATTRIBUTABLE 04:10 to 04:41 |
| 129 | MAJU00MHL G17 | 04:55 to 05:26 | 0.148 | 31 | (i) DIFFERENT 05:20 to 05:26, third run without a 30-minute mean; (ii) given up and decided again at 05:41 on (1, 1) |
| 129 | MAJU00MHL G22 | 05:12 to 05:57 | 0.138 | 46 | (i) DIFFERENT 05:42 to 05:57, third run without a 30-minute mean |
| 130 | NIUM00NIU G04 | 01:42 to 05:29 | 0.072 | 228 | (i) NOT ATTRIBUTABLE 03:30 to 03:54 (5.1 against 0.7) |
| 130 | SGOC00LKA G13 | 01:52 to 04:24 | 0.107 | 153 | (i) DIFFERENT 02:56 to 04:24 (5.2 against 1.6) |
| 130 | COCO00AUS G14 | 02:57 to 05:59 | 0.061 | 182 | (i) DIFFERENT 05:49 to 05:59 (9.3 against 1.2) |
| 130 | COCO00AUS G20 | 03:40 to 05:59 | 0.053 | 140 | (i) DIFFERENT 05:13 to 05:33 (6.1 against 2.5) |
| 130 | PARK00AUS G14 | 04:28 to 05:59 | 0.011 | 92 | (i) NOT ATTRIBUTABLE 05:26 to 05:29, third run without a mean |
| 130 | KOKV00USA G09 | 05:09 to 05:59 | 0.044 | 51 | (i) NOT ATTRIBUTABLE 05:41 to 05:43, third run without a mean |
| 132 | SOLO00SLB G08 | 01:31 to 05:59 | 0.061 | 269 | (i) NOT ATTRIBUTABLE 04:19 to 04:38 (14.2), third run without a mean |
| 2026 145 | none | | | 0 | |

By the rule: 11 holds, 1,579 minutes (day 129 464, day 130 846, day 132 269, day 145 0). This is the control's
number for R5 (bar: the key-on runs at most 947 minutes over the four days at each limit).

**The holds the order names (card GOR R5) and the rule on this base.** Report 0's sign stands on each in the
baseline (largest abs z, its trigger form past 5 for 20 epochs), but the GPS-only third run gives the rule no
evidence on three of them (`_tools_gsr/named.py`):

| Day | Link | Held | Decided at fraction | Minutes | Baseline z | Third run |
|---|---|---|---|---|---|---|
| 129 | GCGO00USA G32 | 01:47 to 05:42 | 0.153 | 236 | 23.6 | holds the same integers free of frames from 02:43, with the sign (9.3): a shared integer, judged by its own phase |
| 130 | SGOC00LKA G13 | 01:52 to 04:24 | 0.107 | 153 | 6.0 | on another integer, flat: on the rule's list above |
| 130 | KOKV00USA G21 | 02:07 to 05:59 | 0.162 | 233 | 9.4 | the same integers free of frames, not flat (3.8) |
| 132 | SOLO00SLB G27 | 01:25 to 04:36 | 0.046 | 192 | 9.8 | never held |

**The list in force** is the union: the rule's 11 holds and the three named holds outside it, 14 holds. R4 is read
on all 14. R5 stays as registered (rule 5, the third run): the three named holds outside the rule enter neither side
of it; their own minutes in the control and in each arm are a reading beside R5.

**Reach** (fixed here, before any key-on run): the trigger can reach a hold decided at a fraction at or above the
limit and held at least 34 minutes (the 30-minute mean needs 48 rows, 24 minutes, then 20 consecutive epochs past the
limit, 10 minutes). At limit 0: 13 of the 14 (MAJU00MHL G17, 31 minutes, is out of reach). At limit 0.10: 4 of the 14
(MAJU00MHL G22, SGOC00LKA G13, GCGO00USA G32, KOKV00USA G21). The others are expected to stand at 0.10 and count
against R5 there.

**Notes on the instrument.** (1) The frame tool's self-test fails on the day-130 pair (baseline against third run):
the planted link ULAB00MNG G17 is reported DIFFERENT at 150 of its 162 plant epochs and NOT ATTRIBUTABLE at 12, and
the plant moves the result of ULAB00MNG G24, another link of a station with few compared links. Its results at
stations with few links on day 130 carry that limit; the list keeps them as the rule finds them. (2) Five entries of
the rule's list rest on a third run that holds the link on the other integer too briefly for a 30-minute mean (no z);
the rule, as written in `a2_item1.py` and `a2_addendum.py`, counts that as flat.

## 2026-11-30: results on the GPS-only base

Every run below exit 0 with 720 of 720 epochs emitted, on `gnss_processor_int1130.exe` (sha256[:16]
75974136344ed64e) through the run gate at priority 3 (ticket log `runs_gps/_tools_gsr/ticket_log.txt`). Readings by
script from the run folders; tools and outputs in `runs_gps/_tools_gsr/` (`out/`). The simulator's key-on and plant
runs were queued after the adaptations were committed (`8d16240`) and before the list in force (`be3a97a`), which
concerns the observed days only; the observed-day key-on runs were queued after `be3a97a`.

**Branch and suite.** `int/2026-11-30`: three merge commits (`06b41d8`, `f5d30bf`, `e9f3c43`; one union conflict in
`docs/refound/CARDS.md`), the test repair `fd8043b`, `make_golden_config.py --verify` and `docs_record.py verify`
PASS. Debug `gnss_tests.exe` in six shards (`unit_shards.py run`): 5,227 cases in 717 suites, 5,133 passed, 94
skipped, 0 failed (661 s; `_tools_gsr/suite/`). Without `fd8043b` the Debug build fails at
`tests/network/test_ring_fix_plant.cpp`.

### Item 9: simulator plants (bar met on all four; the sign plays no part)

| Run | Plant | Released | Minutes to release | Decided again | Minutes to it | Truth audit |
|---|---|---|---|---|---|---|
| `_rap_gsr_plw_on0_s_6`, `plw_on10` | S34000SIM G31, (-55, 40) to (-54, 41) at 02:30:00 | 02:32:00, cause monitor, form residual | 2.0 | 02:46:30 on (-55, 40), right | 14.5 | WRONG 4 (the planted link, plant to release), right 215,951 |
| `_rap_gsr_ple_on0_s_6`, `ple_on10` | S19000SIM G29, (22, 19) to (23, 20) | 02:32:00, monitor, residual | 2.0 | 02:46:30 on (22, 19), right | 14.5 | WRONG 4 (the same), right 215,952 |

No WRONG held row on any other link or after the release; decisions WRONG 0. The same plants with the keys off
(`_rap_gsr_{plw,ple}_off_s_6`) give the same release at the same epoch (the existing residual monitor, 30 mm at 4
epochs) and the same truth counts. The sign statistic opens no episode in any plant run (run-end line: episodes 0,
releases by trigger sign 0, residual 1). A planted narrow-lane cycle with its carried entries moves the post-fit
ionosphere-free residual far past 30 mm at both a well-observed and an edge link, so this plant tests the residual
monitor, not the sign; the sign release's own path stays untested on the simulator.

### Item 10: clean simulator (bar met at both limits)

`_rap_gsr_on0_s_6` and `_rap_gsr_on10_s_6` against `_rap_gsr_ctl_s_6`: no release with the sign as trigger (episodes
0, releases sign 0, residual 0); `nom_td_gate.py --whole --no-arm-check` on copies with the monitor's own lines removed
(`_tools_gsr/clean_sim.py`): RESULT IDENTICAL at both limits. Removed: the four log lines naming the sign release
(run start and run end, in `stdout.txt` and `main_log`) and the count ", barred 0" that the key adds to the run-end
line of refusals (the bar's own counter); no event row. Truth audit 215,987 right, 0 wrong, decisions WRONG 0, as in
the control.

### Item 11 and R4 to R8: observed days (outputs `out/obs_<limit>_<day>.txt`)

| Reading | Limit 0 | Limit 0.10 |
|---|---|---|
| R4: holds of the list in reach released (bar: all) | 7 of 13: NOT MET | 3 of 4: NOT MET |
| R5: minutes standing contradicted, key on against control, sum of the four days (bar 0.6) | 440 against 1,579 = 0.28: met | 1,018 against 1,579 = 0.64: NOT MET |
| R5 by day (129, 130, 132; day 145 0 against 0) | 90/464 = 0.20, 282/846 = 0.33, 68/269 = 0.25 | 138/464 = 0.30, 672/846 = 0.79, 208/269 = 0.77 |
| R6: after-sign decisions on the arm's list (bar 0) | 0 on every day: met | 0: met |
| R7: built-in user, hours 3 to 6, worst hour (bar +5 mm) | 129 +6.9 (hour 6), 130 +6.0 (hour 5): NOT MET; 132 +1.9, 145 +2.3 | 129 +5.5 (hour 6): NOT MET; 130 +0.2, 132 +3.1, 145 +0.7 |
| R7: held share, hours 3 to 6, largest change (bar 2 points) | 129 -2.52, 130 -2.42 and +3.03, 132 -2.10: NOT MET; 145 -0.69 | within 1.91 on every day: met |

R4, link by link (minutes from the decision to the release; "arm" = the key-on run's own hold of the link):
- Limit 0. Day 129: GCGO00USA G08 released 02:57 (90), GCGO00USA G32 02:33 (46); GCGO00USA G02 not released (the
  arm holds it unchanged 01:51 to 05:59, largest abs z by the rule's null 5.1), MAJU00MHL G22 not released (the arm
  decides it only at 05:38, held 21 minutes: under the trigger's 34). Day 130: SGOC00LKA G13 02:26 (34), COCO00AUS G20
  05:44 (124), PARK00AUS G14 04:59 (32); not released: NIUM00NIU G04, COCO00AUS G14, KOKV00USA G21 (the arm holds
  each unchanged; largest abs z 5.0, 4.6, 4.0 by the rule's null: the engine's trigger, against the trailing hour of
  the other links of the band, does not hold past 5 for 20 epochs) and KOKV00USA G09 (the arm holds it 05:07 to 05:36,
  29 minutes). Day 132: SOLO00SLB G08 02:30 (60), SOLO00SLB G27 02:04 (39). MAJU00MHL G17 out of reach (31 minutes).
- Limit 0.10. GCGO00USA G32 02:34 (48), SGOC00LKA G13 02:26 (34), KOKV00USA G21 05:27 (200); MAJU00MHL G22 not
  released (decided at 05:40 in the arm, held 19 minutes). Out of reach and standing: the other 10.

The three named holds outside the rule (reading beside R5; minutes held on the contradicted integer, control against
limit 0 and 0.10): GCGO00USA G32 236 against 46 and 48, each arm deciding the link again at 03:53 to 03:54 on
integers one cycle up on both bands (free of frames against the control), which again carry the sign (largest abs z
6.3 with the trigger form at limit 0, 6.0 without it at 0.10); KOKV00USA G21 233 against 233 and 200 (at 0.10 decided again at 05:43 on other
integers); SOLO00SLB G27 192 against 39 and 178 (out of reach at 0.10).

Readings without a bar:

| Day | Releases, sign / residual (control: monitor) | Episodes below the limit | Decided again on the released / on other integers (= marked physical / not) | Held link-epochs lost |
|---|---|---|---|---|
| 129, limit 0 | 28 / 3 (5) | 0 | 9 / 1 | 3,484 (1.93 %) |
| 130, limit 0 | 24 / 1 (2) | 0 | 4 / 3 | 968 (0.89 %) |
| 132, limit 0 | 23 / 3 (3) | 0 | 8 / 3 | 2,752 (1.63 %) |
| 2026 145, limit 0 | 8 / 4 (4) | 0 | 5 / 0 | 477 (0.24 %) |
| 129, limit 0.10 | 13 / 3 (5) | 16 | 2 / 1 | 1,647 (0.91 %) |
| 130, limit 0.10 | 8 / 2 (2) | 15 | 1 / 3 | 1,047 (0.97 %) |
| 132, limit 0.10 | 17 / 2 (3) | 11 | 7 / 2 | 1,667 (0.99 %) |
| 2026 145, limit 0.10 | 3 / 4 (4) | 5 | 2 / 0 | 310 (0.16 %) |

The sign after each second decision (`out/phys.txt`; largest abs z of the new hold, the rule's null; holds under
about 34 minutes have none). Limit 0: of the 26 decisions on the released integers, 12 are flat (below 3), 5 lie
between 3 and 5, 3 above 5 (the trigger form fires on MAJU00MHL G03, 12.3, and SOLO00SLB G08, 5.7, both day 129;
LMMF00MTQ G26 of day 145 reaches 5.7 without it) and 6 are too short; of the 7 on other integers the trigger form
fires on 2 (GCGO00USA G32 day 129, 6.3; PARK00AUS G04 day 130, 7.3). Limit 0.10: of 12 on the released integers it
fires on 2 (SOLO00SLB G08 day 129, 6.6; MAJU00MHL G08 day 132, 11.3); of 6 on others on none (GCGO00USA G32 reaches
6.0).

R8, GPS integers free of the frame against the control (self-test PASS on all eight pairs), links DIFFERENT (link-epochs):
- Limit 0: day 129 GCGO00USA G32 (141), GCGO00USA G02 (14), not attributable 3 links; day 130 PARK00AUS G14 (56),
  SOLO00SLB G14 (54), WARK00NZL G30 (39), KOKV00USA G04 (30), MAJU00MHL G08 (19), DARW00AUS G14 (6), GUAM00GUM G04 (4),
  not attributable 14 links; day 132 MAJU00MHL G22 (37), MAJU00MHL G14 (33), not attributable 2; day 145 none.
- Limit 0.10: day 129 GCGO00USA G32 (166), MAJU00MHL G22 (14), GCGO00USA G02 (6), not attributable 4; day 130
  SOLO00SLB G14 (119), KOKV00USA G31 (31), not attributable 3; day 132 SOLO00SLB G14 (163, (+1, +1) from 04:38:30 to
  05:59:30); day 145 none.

**A release that moves a neighbour onto a contradicted integer (day 132, limit 0.10).** SOLO00SLB, a station of few
links: G16 is released by the sign at 03:28 (decided at 0.170), decided again at 03:47 on other integers and released
by a slip 30 s later; at 03:54:30 the run decides SOLO00SLB G14 at a fraction of 0.089 on integers one cycle above the
control's, the integer that card GOR R4 found contradicted in the GPS + Galileo run (z 24.5). The new hold carries the
sign at once (largest abs z 20.9, the trigger form fires; its episode opens below the limit) and stands to the end of
the run, 125 minutes. It is not an after-sign decision of its own link, so R6 as registered does not count it, and
the rule's third run (which holds the control's integer with a sign of 8.3) does not put it on the list.

**Which limit reads better.** Limit 0.10: it misses three bars (R4 by one hold the arm held only 19 minutes, R5 at
0.64 against 0.6, the user at +5.5 mm in hour 6 of day 129) and meets R7's held share on every day at half the cost in
held link-epochs; limit 0 meets R5 (0.28) but misses R4 on two days and R7 on three (user up to +6.9 mm, held share
down to -2.52 points). Neither limit meets every bar; the users of step 8 were read on limit 0.10.

### Step 8: users on the products of limit 0.10 against the control's products (readings without a bar)

User arms made as card GOR made them, each pair differing in the products path only (`_tools_gsr/make_users.py`),
all 100 exit 0. The control's users reproduce card GOR's GPS-only figures on the new engine (day 145 fixing: 47.5
minutes to 10 cm, 62.0 to 5 cm in 11 of 17, 2.945 cm over minutes 60 to 180).

- Census, day 129, 16 sites (`_rap_gsr_u{10,ctl}_129_<site>`, `out/ucensus.txt` by `ucensus.py`): median site p50 by hour
  1.100 0.295 0.091 0.058 0.044 0.073 m against 1.100 0.295 0.092 0.055 0.046 0.075 m; change over hours 2 to 6,
  median over sites 0.0 mm, per site -7.6 (QUIN00USA) to +3.3 mm (KOKB00USA); no site better or worse by 1 cm.
- 2026 day 145, the 17 fixing starts (`_rap_agu3_rgsr{10,ctl}{x,f}_145_<site>`, the poster's grader through
  `runs_gps/_tools/grade145.py`, outputs `out/u145_{10,ctl}/`): minutes to 10 cm 47.5 against 47.5 (ASCG00SHN 76.5
  against 71.5, every other start equal), to 5 cm 62.0 against 62.0 (11 of 17 both), 3D median over minutes 60 to
  180 2.945 against 2.945 cm (per start -0.03 to +0.06 cm), fixed share 33.9 against 34.7 % (50.8 % after the first
  hour both); hold check 11,339 held, 0 wrong (control 11,364, 0 wrong).

### What surprised

1. The simulator plant, as specified, never reaches the sign: the existing residual monitor releases the planted
   cycle after 2 minutes with or without the key, at both links. The sign path is tested on observed days only.
2. On the GPS-only base the third run gives the contradiction rule a different list: it shares GCGO00USA G32 and
   KOKV00USA G21 with the baseline (same integers free of frames, the sign on both) and never holds SOLO00SLB G27, so
   three of the four holds the order names are not on the rule's list; the rule's list is mostly holds decided below
   0.10 (8 of 11), out of the trigger's reach at that limit.
3. The engine's trigger does not reproduce the rule's z at four links of the list (largest abs z 4.0 to 5.1 by the
   rule's whole-run null where the engine's trailing-hour null does not stay past 5 for 20 epochs).
4. A release can move a neighbour onto a contradicted integer below the limit (SOLO00SLB G14, day 132, limit 0.10).
5. GCGO00USA G32, released at both limits after 46 to 48 minutes, is decided again an hour later on integers one
   cycle up that carry the sign too.

## 2026-11-30 (late): the order changed to 2026 days 143 to 147 under E26; bar I and the list in force, before any key-on run

The managing session changed the order on the author's ruling of about 22:00: "Let's only focus on the 2026 data
because the 2024 data were during a geomagnetic storm. We also need to use consistent configurations and evaluations,
like allowing the network to converge for an hour or two before the user validation begins." The observed days are
2026 days 143 to 147 only, graded by card GOR's standard E26 (`runs_gps/_tools/e26/`, its README and addendum 1,
used unchanged). The sections above on 2024 days 129, 130 and 132 stay as the record of the first order; they are not
part of this measurement. The simulator steps (items 9 and 10) stand as read above.

**Bar I on day 145.** A 2 h arm of `e26/base_gps_n145.json` on `gnss_processor_int1123k.exe` and on
`gnss_processor_int1130.exe` (`runs_gps/_rap_gsr_id_n145_2h_{k,n}`), `nom_td_gate.py --whole`: RESULT IDENTICAL
(`_tools_gsr/barI_n145.txt`).

**Arms.** Each network arm is `rapid_arm.py make --base e26/base_gps_n<doy>.json --hours 6` with only the keys under
test (checked key by key, `_tools_gsr/make_e26_arms.py`): controls `_rap_gsr_e_ctl_n<doy>_6` (keys off), third runs
`_rap_gsr_e_s15_n<doy>_6` (`network.ring_fix.sigma_scale` 1.5), key-on runs `_rap_gsr_e_{on0,on10}_n<doy>_6`. Every
other item of the adaptations above applies unchanged (rule 5, reach, R4 to R8 with the sum over the five days for
R5). Step 8 is the 85 E26 starts (below), not the 2024 census.

**The list in force** (rule 5 on each control against its third run; `out/list_e<doy>.txt`; all ten runs exit 0, 720
epochs):

| Day | Link | Held | Decided at fraction | Minutes | Evidence | Reach at 0 / 0.10 |
|---|---|---|---|---|---|---|
| 143 | none | | | 0 | | |
| 144 | KRGG00ATF G23 | 03:40 to 05:59 | 0.144 | 140 | (i) DIFFERENT 04:12 to 05:59; control max abs z 30.3, third run 2.0 | yes / yes |
| 145 | none | | | 0 | | |
| 146 | GUAM00GUM G09 | 01:05 to 05:37 | 0.102 | 272 | (i) DIFFERENT 02:54 to 04:16 and NOT ATTRIBUTABLE 03:22 to 04:18 (27.8 against 1.7) | yes / yes |
| 147 | MAJU00MHL G01 | 00:26 to 03:23 | 0.108 | 178 | (ii) given up, decided again at 03:38 on (1, 1) free of frames, the sign gone | yes / yes |
| 147 | BOGT00COL G03 | 03:56 to 04:25 | 0.070 | 30 | (ii) given up, decided again at 04:41 on (1, 1), the sign gone | no (30 minutes) / no |
| 147 | MAJU00MHL G06 | 03:56 to 04:37 | 0.180 | 41 | (i) DIFFERENT 04:26 to 04:37, third run without a 30-minute mean | yes / yes |

Five holds, 660 minutes (the control's number for R5; bar: at most 396 minutes over the five days at each limit). In
reach: 4 of 5 at both limits. The frame tool's self-test fails on the day-146 pair: the planted link ULAB00MNG G06 is
reported at 180 of its 190 plant epochs and the not-attributable result of the station's two other links changes (a
station with few links, as on 2024 day 130).

## 2026-12-01: results on 2026 days 143 to 147 (E26)

All twenty network runs (controls, third runs, both limits) exit 0 with 720 of 720 epochs, on
`gnss_processor_int1130.exe`; outputs `runs_gps/_tools_gsr/out/obs_<limit>_e<doy>.txt`, `out/phys_e26.txt`.

| Bar | Limit 0 | Limit 0.10 |
|---|---|---|
| R4: holds of the list in reach released (bar: all 4) | 3 of 4 as written: NOT MET (the fourth, KRGG00ATF G23, is never held on its integer in the arm) | 4 of 4: met, one of them by the residual monitor at the control's own epoch |
| R5: minutes standing contradicted over the five days (bar: 0.6 of 660 = 396) | 266 = 0.40: met | 300 = 0.45: met |
| R5 by day (144, 146, 147; days 143 and 145 0 against 0) | 0/140, 0/272, 266/248 | 34/140, 0/272, 266/248 |
| R6: after-sign decisions on the arm's list (bar 0) | 0: met | 0: met |
| R7: built-in user, hours 3 to 6, worst hour (bar +5 mm) | day 146 +7.0 (hour 4): NOT MET; 143 +4.4, 144 +0.6, 145 +2.7, 147 +0.9 | day 146 +5.9 (hour 4): NOT MET; 143 +1.9, 144 +0.1, 145 +0.6, 147 +0.4 |
| R7: held share, hours 3 to 6, largest change (bar 2 points) | within 1.89 on every day: met | day 146 +2.40 (hour 4, a gain): NOT MET; the other days within 0.86 |

R4, link by link (minutes from the decision to the release):
- KRGG00ATF G23 (day 144, decided 03:40 at 0.144). Limit 0.10: released by the sign at 04:14 (34), decided again
  at 04:39 on integers one cycle down on both bands, flat (largest abs z 1.3). Limit 0: the arm never decides the
  contradicted integer; it decides the link at 04:18 on the integers the limit-0.10 run reaches, flat (2.2). Written
  as "not released"; there is no such hold to release.
- GUAM00GUM G09 (day 146, 0.102): released by the sign at 01:39 (34) at both limits, decided again at 02:08 on
  integers one cycle down, flat (3.4), held to 05:37.
- MAJU00MHL G01 (day 147, 0.108): the engine opens no sign episode at either limit (no `sign_open` row; the rule's
  whole-run null gives 10.1); the residual monitor releases it at 03:24, 178 minutes after its decision, at the same
  epoch as in the control. Counted released by the registered check (a monitor release inside the hold's span), not
  by the sign.
- MAJU00MHL G06 (day 147, 0.180): released by the sign at 04:30 (34) at both limits, decided again at 04:48 to 04:49
  on other integers (largest abs z 4.2 to 4.4).
- BOGT00COL G03 (day 147, 30 minutes): out of reach, held 8 minutes in both arms.

R5 on day 147 rises above the control's at both limits (266 against 248): MAJU00MHL G01 stands unchanged (178) and the
arms add MAJU00MHL G14 (05:05 to 05:59, 54 minutes, decided at 0.040 to 0.043), a station whose other links were just
released.

Readings without a bar:

| Day | Releases, sign / residual (control: monitor), limit 0 | Same / other integers after the release, limit 0 | Held link-epochs lost, limit 0 | Releases, limit 0.10 | Same / other, limit 0.10 | Lost, limit 0.10 |
|---|---|---|---|---|---|---|
| 143 | 13 / 0 (0) | 9 / 0 | 1,085 (0.54 %) | 4 / 0 | 3 / 0 | 536 (0.27 %) |
| 144 | 7 / 2 (2) | 3 / 0 | 704 (0.35 %) | 3 / 2 | 1 / 1 | -105 (a gain) |
| 145 | 8 / 4 (4) | 5 / 0 | 477 (0.24 %) | 3 / 4 | 2 / 0 | 310 (0.16 %) |
| 146 | 9 / 0 (0) | 4 / 1 | -1,755 (a gain of 0.93 %) | 5 / 0 | 1 / 1 | -1,974 (a gain of 1.04 %) |
| 147 | 12 / 3 (3) | 8 / 1 | 1,132 (0.57 %) | 6 / 3 | 4 / 1 | 511 (0.26 %) |

Episodes below the limit at 0.10: 10, 5, 5, 3, 6. The sign after the second decision: of the decisions on the
released integers, the trigger form fires again on two at limit 0 (BOR100POL G25 day 147, 6.0; MAJU00MHL G17 day 147,
6.4) and one at 0.10 (BOR100POL G25); URUM00CHN G19 is released and decided again on the same integers on every day at
both limits (largest abs z 2.4 to 3.4 afterwards): a misfit the release does not mend. The three list holds released
by the sign are decided again on other integers and are then flat or nearly (1.3 to 4.4).

R8, GPS integers free of the frame against the control (self-test PASS on all ten pairs): at both limits KRGG00ATF G23
(day 144; 203 link-epochs at limit 0, 160 at 0.10, (-1, -1)) and GUAM00GUM G09 (day 146, 398, (-1, -1)), with
GUAM00GUM G19 not attributable (20, a station of two links); days 143, 145 and 147: none.

**Which limit reads better.** Limit 0.10: both limits meet R5 and R6 and miss the built-in user on day 146; limit 0.10
releases every list hold in reach that the arm holds (one by the residual monitor), costs half the releases and half
the held link-epochs, and misses the user by 0.9 mm instead of 2.0 mm, but misses the held share on day 146 by a gain
of 2.40 points. Step 8 was read on limit 0.10.

### Step 8 (E26): the 85 starts on the products of limit 0.10 against the control's products

Starts made by E26's README item 3 with addendum 1 (`_tools_gsr/make_e26_users.py`): `_rap_agu3_rgsre10{x,f}_<doy>_<site>`
on `_rap_gsr_e_on10_n<doy>_6` and `_rap_agu3_rgsrectl{x,f}_<doy>_<site>` on `_rap_gsr_e_ctl_n<doy>_6`, each pair
differing in the products path (and the network's sign keys, which a replay does not read); 340 users, all exit 0.
Graded with card GOR's `runs_gps/_tools/grade_e26.py` (the poster's `pf_grade.py`, pair list G L1C/L2W); outputs
`out/e26u_{10,ctl}/`.

| Fixing starts, 85 | Key on (limit 0.10) | Control |
|---|---|---|
| minutes to 10 cm, median (reached) | 40.75 (82) | 41.5 (82) |
| minutes to 5 cm, median (reached) | 60.5 (64) | 61.0 (64) |
| 3D median, minutes 60 to 180 | 3.27 cm | 3.315 cm |
| share of epochs fixed, median (after the first hour) | 42.8 % (64.2 %) | 39.2 % (58.8 %) |
| hold check: held, right, WRONG, unverified | 55,789, 50,665, **5**, 5,119 | 53,020, 47,941, **29**, 5,050 |

Paired by start: 3D median over minutes 60 to 180 smaller in 45, larger in 31, equal in 9 (median -0.005 cm; range
-5.00 cm at KOKB00USA day 146 to +1.55 cm; the five largest changes, all decreases, on days 146 and 147); minutes to
10 cm earlier in 10, later in 5, equal in 67; share fixed higher in 17, lower in 21, equal in 47.

**The hold check is not 0 on either side.** Every flagged epoch is at POHN00FSM on day 146, narrow lane one cycle,
wide lane 0: the control G20-G06 for 28 epochs and G07-G19 for 1 (the same 29 epochs as card GOR's own E26 set
`runs_gps/_tools/out/e26l`, made on `int1123k`); the key-on products G07-G06 for 3 and G07-G19 for 2. The order's
requirement (0 wrong) is missed on both; the flags are not examined here (a never-fixing user that wanders also
flags, `feedback_analysis_and_tooling_traps`), so they are neither confirmed nor dismissed.

### What surprised (E26)

1. On these five days the list in force is short (5 holds, 660 minutes), and the release catches the three it can
   reach in 34 minutes, the shortest the trigger allows, after which each link is decided again on integers that
   look right (flat); the sign never opens on the fourth (MAJU00MHL G01, largest abs z 10.1 by the rule's null).
2. On day 146 the release adds held link-epochs (+0.93 to +1.04 %) and the held share by up to 2.4 points, yet the
   built-in user is worse by 5.9 to 7.0 mm in hour 4 while the 17 starts of that day improve (the largest decreases
   of the 85, up to 5 cm at KOKB00USA).
3. Limit 0 on day 144 never decides the contradicted integer of KRGG00ATF G23 at all: an earlier release elsewhere
   changes the order of decisions.

## 2026-12-01: the managing session's five questions on the E26 measurement (from runs on disk, and simulator plants)

The managing session accepted the E26 measurement as measured (it re-computed held share, the built-in user and the
85 paired starts) and did not arm the key: two bars are missed by the letter on day 146, hour 4. It asked five
questions for the author. Tools and outputs in `runs_gps/_tools_gsr/` (`frames_selftest.py`, `pick_weak.py`,
`make_weak_plants.py`, `out/frames_selftest_e146.txt`, `out/plants_weak*.txt`).

**1. Day 146, the built-in user in hour 4 (WTZZ00DEU; +5.9 mm at 0.10, +7.0 at 0).** A one-time decision flip, not a
standing loss. The two runs' products first differ at 01:09, the first sign release of the day (URUM00CHN G19, decided
again on the same integers at 02:14), and again from 01:39 (GUAM00GUM G09, decided again one cycle down at 02:08); the
built-in user is 1.5 to 3 mm better in the key-on run until 03:00. At 03:09:30 the control's user fixes 4 ambiguities
at ratio 10.05 with G24 (elevation 18 degrees) in its set; at the same epoch the key-on user's pair-fraction gate
refuses, and it fixes 3 at 03:12:00 (ratio 15.61) on a set without G24, which stays float (`closed_loop_trace.csv`
columns `ar_gate`, `ratio`, `n_held`; `closed_loop_sat_trace.csv` shared variance 2.1e-4 m2 with G24 in the control,
2.9e-4 m2 without it at 0.10). The network holds G24 identically in both runs (25 to 8 links over 02:00 to 04:00). The
key-on user is then 6 to 10 mm worse until both users drop every hold at 03:52:30 (the same epoch in both), and the
two converge again by 04:15; from 04:30 the key-on user is 1.8 to 2.3 mm better. Limit 0 shows the same flip (+7.8
to +10.0 mm in 03:15 to 04:00).

**2. Day 146, the users' gain.** In the control, KOKB00USA and BAKE00CAN never fix in 3 h and POHN00FSM fixes only
from 04:45; on the key-on products KOKB fixes from 04:30 and BAKE from 03:45, and their 3D medians over minutes 60 to
180 fall by 5.0 and 3.9 cm (POHN fixes from 04:45 in both and falls by 2.7 cm). The applied phase bias of G09 differs between the two product sets by +0.09 to +0.10 cycle on both
signals (17 to 19 mm on L1C, 23 to 25 mm on L2W) at every one of these receivers, against under 8 mm for every other
satellite but G04 at POHN (`closed_loop_sat_trace.csv` pb_m, per epoch, the common value removed). In the control, the
network holds GUAM00GUM G09 from 01:05 to 05:37 one cycle on both bands from the integers that the third run and the
key-on runs hold flat (the list hold, largest abs z 30), and
the satellite phase bias of G09 that every user applies absorbs about a tenth of that cycle; a receiver with G09 in
view carries a 0.1-cycle error on every pair with G09, which the users' pair-fraction gate refuses (KOKB: pair G04-G09
at 0.24 cycle against the gate's 0.15, `ambiguity_resolver.log`) or the ratio test never passes (BAKE). The sign
releases GUAM00GUM G09 at 01:39, the run decides it one cycle down at 02:08, the G09 bias moves back, and the Pacific
receivers fix.

**3. The hold check's flags at POHN00FSM, day 146.** Spans from the hold check itself (`users_agu3.py both --runs`):
control G07-G19 at 05:10:00 (1 epoch) and G20-G06 05:33:30 to 05:47:00 (28); key-on G07-G19 05:09:30 to 05:10:00 (2)
and G07-G06 05:20:30 to 05:21:30 (3). In three of the four spans the fixing start is closer to the truth position than
the never-fixing start (control G20-G06 5.4 against 9.6 cm; key-on 6.9 against 8.1 cm and 6.0 against 9.4 cm); in the
fourth, one epoch, they are equal within 0.4 cm (9.8 against 9.4 cm). The never-fixing start sits 5 to 9 cm East of the truth over all four spans
and the ten minutes around them (+5.4 to +8.9 cm), the fixing start 0.4 to 2.5 cm. A narrow-lane cycle on one pair
(10.7 cm in range) is of that size in position, and it sits on the never-fixing start, not on the fixing one. Judged
by the truth position all four runs of flags are not wrong: 0 wrong in both product sets. They trace to no product
element: both starts of a run apply the same products, and the same 29 epochs appear in card GOR's own E26 set on
`int1123k`. The flags are the never-fixing start's own East offset at POHN00FSM, which the hold check reads as the
fixing start's error; what is left at 0.10 (5 epochs) is of the same kind.

**4. The frame tool's self-test on the day-146 pair (control against third run).** The cause is the tool's choice of
planted link, not the runs. The self-test plants the longest clean common link, ULAB00MNG G06; from 03:07:30 to
03:12:00 the plain comparison already finds ULAB00MNG G11 and G19 not attributable (the third run holds two other
ULAB links differently, the station has 4 to 6 links compared there), so the planted third difference takes the
station's majority for 10 of the 190 plant epochs and changes the label of G11 and G19. The same procedure with the
plant at clean stations (`frames_selftest.py`, the tool's own load and compare): LCK400IND G11, MRO100AUS G14 and
KIT300UZB G11 each reported DIFFERENT (-1, -1) at every plant epoch (180, 179, 179) with no other link changed. A valid
comparison at the list hold GUAM00GUM G09 is not the frame tool: GUAM has 3 links held in both runs, and a plant on
GUAM00GUM G19 is reported at only 58 of 145 epochs. The hold rests on the post-fit sign (27.8 against 1.7 in the third
run, independent of frames) and on the key-on run's own comparison with its control (GUAM00GUM G09 DIFFERENT (-1, -1)
at 398 epochs, self-test PASS on that pair).

**5. A simulator plant that exercises the sign path.** The GPS-only simulator network is uniform: after 01:30 no
satellite is held by fewer than 7 stations over a 20-minute window, and no station holds fewer than 2 links
(`pick_weak.py`). Plants of one narrow-lane cycle with the carried entries (mode chord, as in item 9), at limit 0
(`_rap_gsr_pw<code>_on0_s_6`):

| Plant | Where | Released | Truth audit |
|---|---|---|---|
| A, S12000SIM G11 at 01:32 | station of 2 links | residual monitor, 2 minutes | WRONG 4 (the planted link), decided again right after 18 minutes |
| B, S07000SIM G09 at 01:30 | station of 3 links, satellite of 8 stations | residual monitor, 2 minutes | WRONG 4, right after 16.5 minutes |
| C, S43000SIM G24 at 03:14:30 | satellite of 7 stations | residual monitor, 2 minutes | WRONG 4, right after 14.5 minutes |
| E, S33000SIM G17 at 01:37 | first holds of G17, 2 stations | residual monitor, 2 minutes | WRONG 4, right after 24.5 minutes |
| F, S20000SIM G07 at 01:30 | first holds of G07, 3 stations | residual monitor, 2 minutes | WRONG 4, right after 14.5 minutes |
| **D, S48000SIM G15 at 01:36** | first holds of G15, 2 stations; station of 2 links; decided at 0.029 | **not by the residual monitor** | see below |

Plant D is the one the monitor does not release, and it was run with the keys off and at both limits
(`_rap_gsr_pwD_{off,on0,on10}_s_6`):
- Keys off: never released (the planted link holds the wrong integers for 128 epochs, to the end of its hold). The
  error spreads before any other decision can contradict it: the stations that decide G15 next, and then links of 14
  other satellites (G13 on 14 links, G24 on 12, G23 on 6, G12 on 6, and nine more), hold wrong integers from 01:52;
  truth audit 7,712 WRONG held link-epochs, 61 wrong decisions. Every wrong hold ends at 03:44 except a few to 05:00,
  in all three runs, with no release or cut at that epoch (not examined).
- Limit 0: the sign releases the planted link at 02:09:30, 33.5 minutes after the plant (z -8.0, mean -2.2 mm), within
  the 75 minutes; the run decides it again 48 minutes later, on integers the audit calls wrong; six more sign releases
  follow (S53000SIM G15 and five links of S45000SIM). Truth audit 8,229 WRONG, 71 wrong decisions: the spread is not
  undone and the re-decisions add 517 wrong link-epochs to the keys-off run. Bar (released within 75 minutes, decided
  again right within 120, the audit wrong only until the release): NOT MET on the second and third parts.
- Limit 0.10: the planted decision (fraction 0.029) is out of reach and stands; four other sign releases; truth audit
  7,634 WRONG, 64 wrong decisions. NOT MET.
- The clean simulator has no release at either limit (item 10).

So the sign path works mechanically on the simulator (an episode opens 33 minutes after a planted cycle the 30 mm
monitor cannot see, and the release follows), but the only such plant the uniform fixture offers sits on a satellite's
first holds, where the wrong integer becomes the reference for the next decisions within 16 minutes; a release after
33 minutes is too late to keep the network right, and at the armed limit 0.10 the plant's low fraction puts it out of
reach. No plant was found that is both unseen by the monitor and isolated from other decisions.

The plant grader's check of WRONG rows on other links compared the audit column with "WRONG" where the trace writes
"wrong", so its "on other links 0" was vacuous in the item-9 grades; re-graded with the case fixed
(`out/plants_regrade.txt`), every item-9 plant and plants A, B, C, E, F keep 0 wrong rows outside the planted link, as
their audit totals (WRONG 4) already showed.

## 2026-12-01: the integration branch int/2026-12-01 and the sum run on E26

Order of the managing session (`local_b007c645`) of 2026-12-01 03:35: a new integration branch with three merges,
its checks and identity, then one run of the sum of three candidates on E26 against the baseline and the release arms.
Nothing armed; the arm is a copy, the lineage is not changed.

### The branch

`int/2026-12-01` from `int/2026-11-30` (8a645bb), worktree `D:/GnssProcessorSupport/worktrees/int1201`, three merge
commits in the order given, each diff read before it was merged:
1. `ref/gps-only-lineage-2026-11-30` at fdc9a3a (no decision cap in the GPS-only lineage, the five 2026 day files,
   the posture line; card GOR2): merge `8ca5cf4`.
2. `chain/ringfix-time-keys-2026-12-01` at 56d3738 (`network.ring_fix.event_window_s` 600 and
   `network.ring_fix.persist_epochs` 10, card RFT): merge `308bf76`.
3. `user/datum-handover-holds-2026-12-01` at 2f2c862 (`network.datum_change_mark_scope`,
   `network.closed_loop.datum_change_keep_holds`, default off, card DHH): merge `11d9b39`.

`docs/refound/CARDS.md` conflicted in each merge (entries added at the same place) and was resolved as the union. The
generated files were re-generated, not merged by hand: `tests/support/ConfigDumpGenerated.inc` (both later sides add
getters; `tests/support/gen_config_dump.py`, 579 getters, 1,408 dump statements) and
`docs/CONFIG_promotion_ledger.md` (`scripts/ledger_render.py`; the JSON merged without conflict). The golden files came
from one side only and `make_golden_config.py --verify` passes; `docs_record.py verify` passes.

Checks on the merged tree: Debug suite in six shards (`unit_shards.py run`), 5,246 cases in 720 suites, 5,152 passed,
94 skipped, 0 failed (`_tools_gsr/out/suite_int1201/summary.txt`); `nom_epoch_lint.py` PASS; `nom_n4_verify.py
--whole` PASS. Release engine `gnss_processor_int1201.exe` (AVX2), sha256
f653e65de35a687306daa67c6b679540f496f6996834553f6920b3af664e6c2c.

**Identity, same build rule** (`nom_td_gate.py --whole`, `_tools_gsr/out/id1201_{n145,sim}.txt`):
- (i) `golden_field_gps_n145_refound.json`, 2 h, int1201 against `gnss_processor_gps1201.exe`
  (`_rap_gsr_id1201_n145_2h_{a,b}`): products, every trace and the run manifest identical; stdout and the main log
  differ in 2 lines, the time-window table's rows "ring fix persistence" and "ring fix event window", whose source
  column names the new keys instead of "constant".
- (ii) `golden_sim_refound.json` (the simulator reference file, GPS + Galileo), 2 h, int1201 against
  `gnss_processor_int1130.exe` (`_rap_gsr_id1201_sim_2h_{a,b}`): the same two lines and nothing else. The two DHH
  keys print no line when off.

No other difference.

### The sum run

Arm = the GPS-only lineage file of the branch (no cap; `golden_field_gps_n<doy>_refound.json`,
`golden_sim_gps_refound.json`) plus only `network.ring_fix.sign_release` true, `sign_release_min_frac` 0.10,
`network.datum_change_mark_scope` "clock" and `network.closed_loop.datum_change_keep_holds` true; 6 h, 4 threads,
through the run gate, engine int1201 (`_rap_gsr_sum_{s,n143..n147}_6`; arms checked key by key,
`_tools_gsr/make_sum_arms.py`). Users by E26's README with addendum 1: the simulator start `_rap_gsr_sumul_s_{x,f}`
and the 85 field starts with their never-fixing twins `_rap_agu3_rgsrsum{x,f}_<doy>_<site>` (172 runs, every exit 0;
each differs from its network arm in the user keys only). Columns:
- **baseline** = card GOR2's no-cap arms `_rap_e26c0_n<doy>`, `_rap_gps0cap0_s_6`, users `_rap_agu3_re26c0l*`,
  `_rap_e26c0ul_s_*`;
- **release** = this card's arms at 0.10 on int1130, `_rap_gsr_e_on10_n<doy>_6`, `_rap_gsr_on10_s_6`, users
  `_rap_agu3_rgsre10*`; these carry the cap 12 of E26's base files;
- **sum** = the arm above.

Readers: `_tools_gsr/sum_grade.py` (`out/sum_grade.txt`), `sum_users.py` (`out/sum_users.txt`, from the E26 grader's
outputs `out/e26u_sum/`), card DHH's `grade_dhh.py` (`out/sum_simuser.txt`), grade_warm's rules for the simulator start
(`out/sum_simuser_warm.txt`). Contradicted minutes by this card's rule (`contra.py`) against the day's third run
`_rap_gsr_e_s15_n<doy>_6` for all three columns; integers free of the frame with `manager_integer_frames2.py`, every
self-test PASS.

| | baseline (no cap) | release 0.10 (cap 12) | sum |
|---|---|---|---|
| **Simulator network** truth audit, held link-epochs right / WRONG; decisions WRONG | 216,000 / 0; 0 | 215,987 / 0; 0 | 216,000 / 0; 0 |
| built-in user SZZ000SIM 3D median by hour 1 to 6 (cm) | 88.2 14.5 12.7 4.2 14.2 4.1 | the same | 88.2 14.5 12.7 4.2 **3.0 2.5** |
| held share hours 3 to 6 (%) | 90.6 91.5 90.6 89.8 | the same | the same |
| sign release: episodes, releases | (off) | 0, 0 | 0, 0 |
| datum-change scope: events, clock only, max residual, kept on every channel | (off) | (off) | 1, 31, 0.0084 m, 0 |
| built-in user held pairs 04:42:00 / 04:42:30 / 04:43:00; 3D error at 04:42:30 | 5 / 0 / 0; 0.989 m | (as baseline) | 5 / 5 / 5; 0.039 m |
| built-in user keep-holds run end | (off) | (off) | changes met 1; satellites kept 8 / refused 0; holds at change 5; released in the window 1; held at window end 5 |
| **E26 simulator start** (03:00:00), fixing: settled, to 10 cm, to 5 cm | 6.38 cm, 70.0, 78.5 min | (no start) | **2.07 cm**, 70.0, 78.5 min |
| its held pairs 04:42:00 / 04:42:30 / 04:43:00; truth held samples right / WRONG | 5 / 0 / 0; 546 / 0 | | 5 / 5 / 5; 1,862 / 0 |
| never-fixing start: settled, to 5 cm | 6.57 cm, 164.0 min | | 3.48 cm, 111.5 min |
| **Field days**, contradicted minutes 143 / 144 / 145 / 146 / 147 (sum) | 0 / 140 / 0 / 272 / 248 (660) | 0 / 34 / 0 / 0 / 266 (300) | 0 / 34 / 0 / **272** / 266 (572) |
| held share hours 3 to 6 (%), day 146 | 85.7 86.6 86.5 85.7 | 86.0 89.0 88.0 86.2 | 85.7 86.4 86.2 85.2 |
| built-in user hours 3 to 6 (cm), day 146 | 3.7 2.4 1.8 1.1 | 3.5 3.0 1.8 1.1 | 3.5 3.0 1.9 1.1 |
| integers free of the frame, sum against the column (link-epochs DIFFERENT) | day 144 KRGG00ATF G23 160 (-1, -1); others 0 | day 146 GUAM00GUM G09 290 (+1, +1), 107 not attributable; others 0 | |
| **85 fixing starts** settled 3D median (min 60 to 180) | 3.32 cm | 3.27 cm | 3.33 cm |
| per day 143 / 144 / 145 / 146 / 147 (cm) | 2.59 2.40 2.94 4.17 3.35 | 2.60 2.43 2.94 4.17 3.31 | 2.60 2.43 2.94 4.50 3.31 |
| minutes to 10 cm (reached); to 5 cm (reached) | 41.5 (82); 61.0 (64) | 40.75 (82); 60.5 (64) | 41.5 (81); 62.0 (61) |
| share of epochs with a hold, median (after the first hour) | 39.2 % (58.8 %) | 42.8 % (64.2 %) | 39.2 % (58.8 %) |
| hold check: held, WRONG flags | 53,023, 29 | 55,789, 5 | 52,131, 16 |

On days 143, 144, 145 and 147 the sum's held share (hours 3 to 6) and built-in user (hours 1 to 6) equal the release
arm's within 0.01 point and 0.1 mm, its integers equal the release arm's free of the frame (0 different link-epochs) and
its held GPS link-epochs differ by 3 to 13; the per-day rows not shown are in `out/sum_grade.txt`. Every flag of the
hold check is at POHN00FSM on day 146 (sum: G20-G06 15 epochs, G07-G19 1), the kind item 3 of the previous section
judged not wrong by the truth position. Paired by start, the sum against the release arm: settled equal in 68, smaller
in 6, larger in 11 (median 0.000 cm), the four largest changes all on day 146 and all increases (KOKB00USA +5.07,
BAKE00CAN +4.23, BADG00RUS +2.99, POHN00FSM +2.36 cm); against the baseline: smaller in 42, larger in 34, equal in 9
(median 0.000 cm, range -2.66 to +1.88 cm).

**Which key does what (attribution arms, the release alone on the no-cap lineage file, `_rap_gsr_nc10_*_6`, the same
engine).** On the five field days the two DHH keys are inert: the datum-change scope meets no pivot change (events
0), and the sum's `network_ring_fix.csv`, `network_events.csv` and `closed_loop_trace.csv` are byte-identical to the
release-alone arm's; its products differ in one line, the S contract's `dmscope=clock` token. On the simulator the
release is inert (no episode) and the DHH keys act at the 04:42:30 handover: ring fix identical to the release-alone
arm, products and user traces different after the handover. So on the field days the sum is the release on the
no-cap lineage, and its difference from the release arms is the cap: on day 146 the no-cap run decides GUAM00GUM G09
at 01:05:30 on the same integers as every other run (-9, -15) at a fraction of 0.098 where the cap-12 run decided it at
0.102 (the order of the epoch's decisions differs: G01 of the same station at 01:01:30 against 01:02:00); the hold is
below the limit, the sign opens at 01:39:00 "below_limit" and the hold stands to 05:37 as in the baseline. The sign
instead releases GUAM00GUM G19 at 03:09 (decided again on the same integers at 05:09, marked physical) and G21 at
04:29.

**The one line asked for.** The sum differs from the release arms beyond the neutral spread on day 146 only, through
the cap and the limit, not the two DHH keys: removing the cap moves the decision fraction of the contradicted
GUAM00GUM G09 from 0.102 to 0.098, below the 0.10 limit, so the hold the release caught stands 272 minutes, and the
day's users lose the release's gain (settled median 4.50 against 4.17 cm, up to +5.07 cm at a receiver); on the other
four days the sum equals the release arm within the neutral spread, and on the simulator it adds the DHH gain (built-in
user hours 5 and 6 at 3.0 and 2.5 against 14.2 and 4.1 cm; the E26 start 2.07 against 6.38 cm, truth 0 wrong).

## 2026-12-01: continued in card HLA3

The round-6 order's part B (the release's limit on the no-cap lineage: why 0.10, limits 0.05 and 0.00, bars b1 to b6
and the reading by decision fraction) is registered and recorded in card
[HLA3](HLA3-SIGN-RELEASE-LIMIT.md), opened at this card's 60 KB bar.
