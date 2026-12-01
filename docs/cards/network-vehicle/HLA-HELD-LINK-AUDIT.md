# HLA: do the network's held integers fit the phase? The held-link audit and its two lines of defence

**STATUS**

- **id:** HLA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-23 on the managing session's order A1, after report 0 of the held-link audit (accepted in full the same day). The audit found that a float's stated sigma is not its uncertainty where the post-fit rows are correlated in time and the station or the satellite is weakly tied, and that a steady post-fit phase mean on a held link separates a wrong run from the right one but cannot release a hold alone. Two existing keys are tried, nothing built: `network.ring_fix.sigma_scale` 1.5 (the decision side) and `network.ring_fix.window_monitor` true (measure only). Readings S15-a to S15-e, WM-a and WM-b fixed before the first run. 2026-11-30, on the GPS-only base (card GOR) with the build of the sign release (`3159283`) on the integration engine `gnss_processor_int1130.exe`: bar I identical, the simulator bars met (the plants are released by the existing residual monitor, not the sign), and on four observed days neither limit meets every bar: limit 0 cuts the minutes standing contradicted to 0.28 of the control but misses R4 and R7; limit 0.10 misses R4 by one hold, R5 (0.64) and the user by 0.5 mm in one hour. Users unchanged by 1 cm.
- **dates in the text:** 2026-11-23 (pre-registration; results of stage A1; order A2's measurement; the release's specification registered before any code; addendum 3, the managing session's decision on R4 before any run of the build order); 2026-11-24 (paused on the author's word); 2026-11-30 (the GPS-only base: engine, adaptations, list in force, results)
- **knobs / posture:** existing keys only. `network.ring_fix.sigma_scale` (ledger RECOMMEND_SCOPED, default 1, reference value 1.0) at 1.5; `network.ring_fix.window_monitor` (ledger UNVALIDATED, default false) true. Base: the reference files without the CODE bias file of `int/2026-11-23` (`f71bba2`), as in the adoption's control arms `runs_irm/_rap_nbf_h_{f129,f130,f132,s}_6`. 2026-11-30: `network.ring_fix.sign_release` true with `network.ring_fix.sign_release_min_frac` 0 and 0.10 (ledger UNVALIDATED, default off), on the GPS-only reference lineage; nothing armed.
- **code:** none. Engine `gnss_processor_nbf1123.exe` (sha256[:16] 4799852583448865, `D:/GnssProcessorSupport/gates/exe/x64-Release`). This card on branch `qc/held-link-audit-2026-11-23` from `int/2026-11-23` (`e4b051d`), worktree `D:/GnssProcessorSupport/worktrees/held_link`. 2026-11-30: branch `int/2026-11-30` (worktree `D:/GnssProcessorSupport/worktrees/int1130`), engine `gnss_processor_int1130.exe` (sha256[:16] 75974136344ed64e).
- **run dirs:** `D:/GnssProcessorSupport/runs_hl/_rap_hl_*`; report 0, the order and the tools in `D:/GnssProcessorSupport/gates/held_link_audit/` (`REPORT_0.md`, `scripts/`, `out/`). 2026-11-30: `D:/GnssProcessorSupport/runs_gps/_rap_gsr_*` (controls, third runs, plants, key-on runs, users), tools and outputs in `runs_gps/_tools_gsr/`.
- **source:** the managing session's orders `manager_ORDER.md` (report 0) and `manager_ORDER_A1.md` (these arms) of 2026-11-23, on the author's words of that morning ("Continue working, prioritize the most meaningful improvements first"). 2026-11-30: the managing session (`local_b007c645`) on the author's depth-first roadmap of that day.

**Outcome.** Report 0 found that the stated sigma of a float is not its uncertainty at weakly tied links and that a steady post-fit phase mean marks a contradicted hold; the gate's sigma factor was not proposed and a sign release was specified and built (keys off). Measured 2026-11-30 on the GPS-only base: identity and the simulator bars met, but no limit meets every observed-day bar. Limit 0 releases 23 to 28 holds per 6 h and cuts the contradicted minutes to 0.28 of the control at a cost in held share and user error; limit 0.10 halves the cost but leaves 0.64. Users unchanged.

## 1. The words and the decision

The author, 2026-11-23 morning: "Continue working, prioritize the most meaningful improvements first." The managing
session ordered the audit (report 0) and, after accepting it in full, these arms (order A1): measurement with keys that
exist on the integration branch's engine; nothing built, merged, pushed or armed. Arming either key is the author's
decision; the ledger records that `network.ring_fix.sigma_scale` was set to the formal sigma (1) on the author's
instruction of 2026-11-15.

## 2. What report 0 found

Report 0 (`D:/GnssProcessorSupport/gates/held_link_audit/REPORT_0.md`) read every hold of the adopted reference and of
the reference without the bias file on 2024 days 129, 130 and 132, of the poster's five 24 h networks of 2026 and of
the simulator's reference runs:

- **The statistic.** A held link's post-fit phase pair projected on the narrow-lane signature (1, -gamma),
  b = (r1 - gamma r2)/(1 + gamma^2); its trailing 30-minute mean against the window-mean scatter of all held links of
  the elevation band. The ratio of about -0.6 between the two signals is in every post-fit residual (the free slant
  ionosphere takes the other direction); a wrong hold is marked by a steady mean.
- **The known cases.** The rule "30-minute mean past 5 null scales for 10 minutes" catches four of five known wrong
  holds 33 to 75 minutes after their decisions and flags no hold on the simulator.
- **The observed days.** The same rule flags 40 to 53 holds per 6 h run; read in the other network of the day, 257 of
  the 267 flags of 2024 hold the same integers with the same mean (physical); the two contradicted holds are the known
  ones of day 130 without the bias file. The sign alone cannot release.
- **The decision side.** No single property of a decision separates the unsound ones at a useful cost. The fraction
  catches the two confirmed wrong decisions. Both cases (day 130; MAC100AUS on 2026 day 145) show the same defect: the
  stated sigma is not the float's uncertainty where the rows are correlated in time and the tie is weak. The odds gate
  with the stated sigma taken 1.5 times refuses both wrong decisions at their epoch.

## 3. The arms

Each arm is a copy of the adoption's control arm of its bed (`runs_irm/_rap_nbf_h_<bed>_6/arm.json`, 6 h, 4 threads)
with only the key under test and the run paths changed, run on `gnss_processor_nbf1123.exe`:

- **S15:** `network.ring_fix.sigma_scale` 1.5. Day 130 first (`hl_s15_f130_6`), then days 129 and 132 and the
  simulator (`hl_s15_f129_6`, `hl_s15_f132_6`, `hl_s15_s_6`).
- **WM:** `network.ring_fix.window_monitor` true, day 130 and the simulator (`hl_wm_f130_6`, `hl_wm_s_6`).
- A 300 s smoke of S15 on day 130 first (`hl_s15_f130_smk`). Queue: label `stt-hl-...`, priority 3,
  `--wait-min 1440`, one slot per ticket, two engines at most.
- The controls are compared as same-engine runs only if their manifest's build time equals the smoke's; otherwise a
  same-engine control is run before any grade.

## 4. Readings, fixed before the first run

- **S15-a, day 130.** KOKV00USA G31 and GAMB00PYF G08 have no decision at 04:02 and 03:03 (`network_ring_fix.csv`);
  the held integers of the arm against the adopted reference `runs_irm/_rap_a22h_f130_6` in the cycle form of the run
  session's `brp_n5b.py` (read-only, called through a wrapper that points each tag at its run folder), its positive
  control passing: 0 different. Bar: 0.
- **S15-b, the other beds.** The same check against `_rap_a22h_f129_6`, `_rap_a22h_f132_6` and `_rap_a22h_s_6`:
  0 different (0 today without the factor); the simulator's truth audit (held, right, wrong): 0 wrong.
- **S15-c, the cost (reported, no bar).** Decisions made and refusals by cause (`network_ring_fix.csv` and the run-end
  line); held share by hour and family against the control (held rows over all rows, hours from 00:00 of the day);
  the time from an arc's start (the link's first ring-fix row after a gap of more than 90 s) to its decision, median and
  90th percentile, against the control.
- **S15-d, users.** The built-in user's 3D median by hour (`closed_loop_trace.csv`, hours from the user's first epoch)
  against the control: hours 3 to 6 at most +5 mm on every bed.
- **S15-e, the sign afterwards.** Report 0's rule on the S15 runs: on day 130 the two candidates the second witness
  called wrong are gone; the candidates and their outcomes against the adopted reference of the day are counted.
- **WM-a.** Products and every trace other than the monitor's own (`network_ring_fix_window.csv`, its event rows and
  log lines) identical to the control (`nom_td_gate.py --whole --mask-time --no-arm-check`, the monitor's lines
  dropped).
- **WM-b.** The monitor's episodes on day 130: whether KOKV00USA G31 and GAMB00PYF G08 open one, of which form and
  how many minutes after the decision; the other links that open one in 6 h; the episodes on the simulator; beside
  them report 0's statistic on the same run, link by link.

## 5. The outcome rule

Nothing is armed by this card. If S15-a and S15-b are met, the factor and its cost go to the author; if they are not,
the results say what the factor did not reach. The window monitor stays measure only; its comparison with report 0's
statistic informs the second line of the design note in report 0.

## Results, 2026-11-23: stage A1

Report `D:/GnssProcessorSupport/gates/held_link_audit/REPORT_1.md`; outputs `out/A1_*.txt` there. All seven runs exit
0 (the smoke and the six 6 h arms); the engine's build time equals the controls' ("Nov 23 2026 07:45:05").

- **S15-a, not met.** KOKV00USA G31 and GAMB00PYF G08 are decided 24 and 23 minutes later than in the control (04:26
  and 03:26), not at 04:02 and 03:03. Against the adopted reference in the cycle form: 1,538 different link-epochs
  (the control: 1,025); positive controls pass.
- **S15-b, not met on days 129 and 132.** 98 and 1,389 different link-epochs (the controls: 0); the simulator 0, its
  truth audit 0 wrong.
- **S15-c.** Decisions 1,132, 1,376, 1,545 and 1,462 against 1,424, 1,536, 1,770 and 1,624 (days 130, 129, 132, the
  simulator); held share 4 to 36 points lower in hours 3 to 6; the median time from an arc's start to its decision
  10 to 18 minutes later.
- **S15-d, not met.** The built-in user in hours 3 to 6 against the control: day 130 +82.0, +31.0, +21.9, +13.5 mm;
  day 132 +23.6 mm at hour 3; the simulator +21.5 mm at hour 3; day 129 -3.4 to -5.2 mm.
- **S15-e.** Day 130: 22 candidates of report 0's rule (the control 53); the control's two wrong candidates are gone in
  their old form.
- **WM-a, met** on day 130 and on the simulator: products and every trace identical apart from the monitor's own trace
  and its 208 and 6 event rows; the manifest equal but for the run paths.
- **WM-b.** Day 130: KOKV00USA G31 opens at 38 minutes after its decision and GAMB00PYF G08 at 51 (report 0's rule:
  33 and 56); 129 openings on 40 links in 6 h, 35 of them on links the rule flags. The simulator: 3 openings on 2
  links (o1 at 96 and 224 minutes, scaled_station at 222); the rule none.
- **Outcome by the rule.** The factor delays the decisions but does not stop wrong ones at weak links, at a large
  cost; it is not proposed and the key stays at 1 (the managing session, order A2). What it did not reach: a float
  that is sound rather than a stated sigma that has shrunk; 1.5 times a sigma that carries no time correlation is
  still not the float's uncertainty at a weakly tied link.
- **The yardstick.** Where the arm holds other integers than the adopted reference on a hold with a steady mean, the
  reference carries the mean in 7 of 9 decisive cases: the comparison against the adopted reference charges the arm
  for holds of the reference that the phase contradicts (order A2, item 1).

## Results, 2026-11-23: order A2, items 1 to 3

Order `manager_ORDER_A2.md`; outputs `out/A2_*.txt` and `.csv`; existing traces only.

- **Item 1: 7 holds of the adopted reference contradicted by the phase.** A hold with report 0's sign that the S15
  arm holds on another integer free of frames while flat there (|z| below 3; by the managing session's
  `manager_integer_frames.py` or by the double-difference pins), or that the run itself gives up and decides again in
  the same arc on integers changed free of frames with the sign gone after. Day 129: GCGO00USA G32 (decided 01:47,
  fraction 0.175, sigma 0.135, held 228 minutes, +4.37 mm, z 27.5). Day 130: SGOC00LKA G13 (01:52, 0.135, 0.109, 148
  minutes, +4.36 mm, z 12.2; also given up by the existing 30 mm monitor at 04:20 and decided again at 04:49 on n1 one
  cycle away, the sign gone), KOKV00USA G32 (01:02, 0.119, 0.113, 184 minutes, -4.01 mm, z 12.3; the satellite held by
  one station), GUAM00GUM G08 (held on from 01:13 after the chain re-expressed its integers, 216 minutes, +4.02 mm, z
  11.9), GUAM00GUM G04 (03:10, 0.115, 0.128, 170 minutes, -2.35 mm, z 5.2). Day 132: SOLO00SLB G27 (01:22, 0.101,
  0.134, 182 minutes, -3.33 mm, z 10.5), SOLO00SLB E19 (03:13, 0.192, 0.067, 166 minutes, +2.39 mm, z 16.2). Held
  link-epochs: 455, 1,438 and 696 (0.14, 0.49 and 0.22 % of the days'). Contradicted by the phase, not proven wrong.
- **Item 2: no tie strength separates them.** All seven were decided at a fraction of 0.10 or more (36.7 % of the
  4,730 other decisions also were); five at a weak tie (the satellite held by at most 7 stations and at most 5 links
  at the station: 15.6 % of the other decisions); the fraction and a weak tie together catch six (19.8 % of the
  others). Arc ages 15 to 59 minutes (one 190), elevations 17 to 49 degrees. The traces give no share of a float's
  information from code rows. MAC100AUS is not among the seven.
- **Item 3: two releases emulated (and a third).** (a) At every opening of report 0's rule: 40, 50 and 40 releases on
  days 129, 130 and 132, six of the seven contradicted holds among them (33 to 208 minutes after their decisions), 124
  releases of holds nothing contradicts; held link-epochs lost 6,961 to 21,087 of 931,992. (b) The restricted release
  of report 0's note: 26 releases, two of the seven, 24 others. (c) At an opening on a hold decided at a fraction of
  0.10 or more: 83 releases (25 to 30 per 6 h), six of the seven, 77 others; held link-epochs lost 4,316 to 11,825
  (0.5 to 1.3 %). The simulator: no release in any form (every one would be false); the window monitor's own openings
  there: 3 on 2 links.

## The sign release: specification registered 2026-11-23 before any code (order A2, item 4; for the author's decision)

1. Key `network.ring_fix.sign_release` (default false, byte-identical when off), with its ledger row (UNVALIDATED) in the same commit; constants frozen in `RingFix.hpp` beside the ring fix's others.
2. Owner: the existing window monitor (`RingFixWindow`), which the key arms. Per held link the narrow-lane projection b = (r1 - gamma r2)/(1 + gamma^2) of its post-fit phase rows, its trailing 30-minute mean (48 of 60 epochs present), the null scale 1.4826 x median |mean| of the other held links of its elevation band (0-20, 20-35, 35-50, 50-90 degrees) over the trailing hour, z = mean / scale.
3. Trigger: |z| above 5 for 20 consecutive epochs on a hold whose decision was taken at a fraction of 0.10 or more (a hold the chain re-expressed keeps its decision's record).
4. Release: through the ring fix's release step with the new cause `sign`; the hold row dropped and the carried entries re-opened by the vehicle's drop, as at every release.
5. Bar: the released integers of the link, followed through the chain's re-expressions as a hold is, are refused for 60 minutes (the contradicted decisions came 15 to 59 minutes into their arcs; a float's correlated error needs that long to move).
6. Decided again: after the bar, only through the gate as it stands. A new decision on the same integers marks the link physical for the rest of its arc, and the trigger no longer acts on it (a physical misfit's mean returns with its integer).
7. Events at both edges, with identities (standing invariant 7): `RINGFIX sign_open` (link, integers, z, mean, the decision's fraction and sigma), `RINGFIX release` cause `sign`, `RINGFIX bar_end`, `RINGFIX hold` with cause `after_sign` and `same` or `other`; run-end counters for each, links marked physical, held link-epochs inside bars.
8. Expected from the emulation: 25 to 30 releases per 6 h run on the observed days, six of the seven contradicted holds of item 1 released 33 to 208 minutes after their decisions, 0.5 to 1.3 % of held link-epochs lost; none on the simulator.
9. Simulator plant (part of what the author is asked: it moves a carried ambiguity): one hold planted one narrow-lane cycle off together with its carried ambiguity, once on a well-observed link and once on an edge link. Bar: released within 75 minutes of the plant and decided again on the true integer within 120 minutes of the release; the truth audit counts it wrong only until the release.
10. Simulator, the two reference runs with the key on: no release; products and every trace other than the monitor's own identical to the key off; truth audit 0 wrong.
11. Observed days 129, 130 and 132: the six contradicted holds the trigger reaches are released (bar: all six); no new decision that the S15 arm's integers and the sign contradict; the built-in user within +5 mm of the key off in hours 3 to 6; held share within 2 points per hour and constellation in hours 3 to 6.
12. Not covered: the decision side (report 0's first line). A stated sigma that carries the time correlation of the rows is a change of the stochastic model (card STT), not of this key.

## Addendum, 2026-11-23: the managing session's four points (the frame tool's second form, behaviour in time, first holds, the release path)

Outputs `out/A2_addendum.txt` and `A2_addendum_holds.csv`; script `a2_addendum.py`.

- **Evidence (i) from the frame tool's second form.** `manager_integer_frames2.py` (the managing session's; frames
  solved per epoch over the whole network; DIFFERENT or NOT ATTRIBUTABLE; its outputs
  `manager_check/manager_frames2_s15_<day>_vs_adopted.txt`), each link it names read by the sign in both runs over its
  span, and for a station of two links also the station's other link held in both runs. A reference hold counts when
  it carries the sign (|z| above 5) while the arm, holding the link on the other integer, is flat (|z| below 3). Six
  holds, superseding item 1's seven for evidence (i): day 129 GCGO00USA G32; day 130 SGOC00LKA G13, PARK00AUS G26
  (named for 9 epochs and the station-of-two partner of G16), and the station of two links KOKV00USA G21/G32 (both
  holds carry the sign in the reference, the arm is flat on both: one of the two, counted once); day 132 SOLO00SLB E19
  (the partner E31 carries the sign in both runs) and SOLO00SLB G27 (the partner G16's arm is not flat, z 3.3).
- **Not counted, and why.** GUAM00GUM G08: the frame tool's majority puts the satellite's difference on SOLO00SLB,
  GAMB00PYF, MAC100AUS and PARK00AUS, and the sign splits the two orientations (the reference carries it on GUAM, the
  arm on GAMB00PYF G08, z 6.0, and PARK00AUS G08, z 6.9); its sign grows in both runs. GUAM00GUM G04: not named by
  the frame tool. SOLO00SLB G08: the sign in both runs (z 15.8 and 7.5). SOLO00SLB G14/G17: the sign splits the pair
  (the reference on G14, z 14.6; the arm on G17, z 6.1). MAJU00MHL G14 (day 132): the arm not flat (z 4.2).
- **Behaviour in time** (the median z of the 30-minute mean in 15-minute blocks from the decision). Steady from the
  decision: GCGO00USA G32 (past 5 from minute 45), SGOC00LKA G13 (from minute 15), SOLO00SLB G27 (from minute 30; the
  arm's own hold carries a late sign, z 6.9, as the reference's turns in its last 20 minutes), KOKV00USA G21 (from
  minute 30, fading after 165 minutes). Emerging later: PARK00AUS G26 (from minute 75), SOLO00SLB E19 (from minute 90),
  KOKV00USA G32 (from minute 120, after crossing zero). Present in both runs (not counted): SOLO00SLB G08, GUAM00GUM G08.
- **First hold of its satellite** (no other link of the satellite held at the epoch before the decision): KOKV00USA G32
  only, its satellite held by no other station; the other five are not; 315 of the 4,727 other decisions of the three
  reference runs (6.7 %) are first holds. Two of the three emerging holds (PARK00AUS G26, SOLO00SLB E19) are not first
  holds.
- **Item 3, recounted on these six.** Form (c) (an opening on a hold decided at a fraction of 0.10 or more) releases
  all six (the station of two links through G32), 33 to 132 minutes after their decisions (SGOC00LKA G13 33,
  SOLO00SLB G27 42, GCGO00USA G32 57, PARK00AUS G26 88, SOLO00SLB E19 102, KOKV00USA G32 132), with 77 other releases
  on the three days; form (a) releases all six with 123 others.
- **Item 4, the release path.** The ring fix already releases on a residual: the residual monitor
  (`RingFixRelease::Monitor` in `ringFixReleaseStep`; the post-fit ionosphere-free residual above 30 mm at 4
  consecutive epochs), which released SGOC00LKA G13 after 148 minutes on day 130. The sign release is that release
  with a second trigger: the windowed sign sets the link's monitor trip, its events carry form=sign, and the run end
  splits the monitor's releases by trigger; no new release cause and no sibling path. This reading replaces the words
  "the new cause `sign`" in items 4 and 7 of the registered specification; the rest of it stands.

## Addendum 2, 2026-11-23: two changes to the specification, one emulation more and a record (registered before any code)

The managing session accepted REPORT_1 and the specification as the design it puts to the author, with the changes
below. No build before the author's word; the simulator plant is part of that word.

- **The trigger's fraction limit is a key value, not a frozen constant.** `network.ring_fix.sign_release_min_frac`
  (read only when `network.ring_fix.sign_release` is true; 0.10 where the release is armed), with its ledger row
  (UNVALIDATED) in the same commit as the code. 0.10 was read off the contradicted holds themselves (the lowest sits
  at 0.101): an in-sample value. The observed-day test of item 11 runs both values, 0 (form a) and 0.10 (form c), and
  the choice between them rests on the runs: the built-in user, the held share, and the releases that come back on
  the same and on other integers.
- **Two readings added to the observed-day test (item 11).** (1) The minutes for which holds stand contradicted, by
  item 1's rule with the day's S15 arm as the third run, against the reference's. Bar: at most 800 minutes (the
  managing session's, set on the seven holds of the first count, where the reference stands 1,294 minutes and the
  emulation of form c 744: the three steady holds 558 to 132, the four others 736 to 612). On the six holds of the
  first addendum's count the reference stands 1,065 minutes (GCGO00USA G32 228, SGOC00LKA G13 148, PARK00AUS G26 157,
  KOKV00USA G32 184, SOLO00SLB E19 166, SOLO00SLB G27 182) and the emulation 454 (57, 33, 88, 132, 102, 42).
  (2) The count of links marked physical, with the sign of each after its second decision.
- **The emulation on the poster's five 24 h networks of 2026** (days 143 to 147, from which no limit was read;
  `out/A2_2026.txt`): 629 openings of report 0's rule (31.8 per 6 h); 312 of them (50 %, 40 to 55 % per day) on holds
  decided at a fraction of 0.10 or more (15.8 per 6 h); held link-epochs lost between the two bounds 0.39 to 1.84 % for
  form (a) and 0.20 to 0.94 % for form (c) of 8,596,729 (the 2024 days: 0.5 to 1.3 % for form c).
- **For the record.** The release shortens a contradicted hold; it does not prevent the decision. On the seven holds
  of the first count, three are cut to under an hour (GCGO00USA G32 228 to 57 minutes, SGOC00LKA G13 148 to 33,
  SOLO00SLB G27 182 to 42) and four hardly move (KOKV00USA G32 184 to 132, GUAM00GUM G08 216 to 208, GUAM00GUM G04 170
  not released, SOLO00SLB E19 166 to 102). The decision side stays the stochastic model's (card STT); the managing
  session puts it to the author as a later step, not with this build.

**Correction, 2026-11-23 (the managing session, before any code).** The bar on the minutes for which holds stand
contradicted (addendum 2, reading 1) is a ratio on the list in force, not 800 minutes: at most 0.6 times the
reference's minutes by the same rule, both numbers stated. On the six holds of the first addendum: the reference 1,065
minutes, the bar 639, the emulation of form (c) 454 (0.43 of the reference). The managing session re-read the two new
entries of that list: KOKV00USA G21 carries +2.3 to +2.7 mm on L1C from 01:30 to 03:30 while G32 runs from +1.3 to
-5.8 mm (one of the pair is off, counted once); PARK00AUS G26 grows to -3.2 mm by 02:00 where the arm stays within
0.8 mm (emerging).

## Addendum 3, 2026-11-23: the managing session's decision on R4, before any run (the limit's reach on the test base)

The build order (`gates/held_link_audit/manager_ORDER_BUILD.md`, readings R1 to R8; the author's "Yes, build it")
runs the observed-day tests on the arms of `runs_irm/_rap_nbf_h_*_6` (the reference files without the bias file, as
they were before the day's arming of four keys). The contradicted holds were counted in the adopted reference with
the bias file (`runs_irm/_rap_a22h_*_6`, item 1 and the first addendum). Before any run of the order, the six holds of
the first addendum's count were looked up in `_rap_nbf_h_*_6` (`out/build_six_in_nbf.txt`): all six stand there with
the same spans and signs and report 0's rule opens on each; five are decided within 0.005 of their fraction in the
adopted reference (GCGO00USA G32 0.174, SGOC00LKA G13 0.140, PARK00AUS G26 0.106, KOKV00USA G32 0.119, SOLO00SLB E19
0.192; KOKV00USA G21 0.024, the pair counted once through G32), and SOLO00SLB G27 of day 132 is decided at 0.098
against 0.101. The six spans equal those of the 1,065 minutes; the controls' own count by item 1's rule is stated
with the results.

The managing session's decision on R4, registered here before any run exists:
- at a limit of 0 (`network.ring_fix.sign_release_min_frac` 0) the bar is all six;
- at a limit of 0.10 the bar is the five holds the trigger can reach on this base; SOLO00SLB G27 of day 132 is out of
  reach by 0.002 (decided at 0.098 here, 0.101 where the six were counted) and is expected to stand;
- R5 does not change with the limit: the stand time at most 0.6 times the control's (639 of 1,065 minutes) at both
  limits, so at 0.10 the minutes of the unreleased SOLO00SLB G27 count against it.

What it shows: a limit read from the seven holds does not carry even to a run that differs from theirs only by the
bias file. That bears on the choice between the two limits, which rests on R4 to R7 as ordered; no third limit and
no extra arm. R8 (integers free of frames against the control) is the order's addition; the rest of the order
follows this card. The builder's plants for R2 are not affected: the fraction at a planted decision is its own.

## 2026-11-24: paused on the author's word

Paused on the author's word, 2026-11-24 (relayed by the managing session at about 07:40: the week's usage is near its limit). Read: stage A1, order A2's items 1 to 3, the release's specification with its two addenda and the correction, and addendum 3's look-up of the six holds in `runs_irm/_rap_nbf_h_*_6` (`out/build_six_in_nbf.txt`). Withdrawn: nothing; no reader's run of the build order was ever queued (the chain session has not handed over its engine), and the stochastic table's lanes of the same session had all run (their results are in cards STT1 and STT3). Next step: the held-link readings R4 to R8, on arms of `runs_irm/_rap_nbf_h_*_6` with only `network.ring_fix.sign_release` true and `network.ring_fix.sign_release_min_frac` at 0.10 and at 0, tickets `stt-hl-...` at priority 5, once the chain session hands over its engine.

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
