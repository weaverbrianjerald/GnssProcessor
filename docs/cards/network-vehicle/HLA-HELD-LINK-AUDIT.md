# HLA: do the network's held integers fit the phase? The held-link audit and its two lines of defence

**STATUS**

- **id:** HLA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-23 on the managing session's order A1, after report 0 of the held-link audit (accepted in full the same day). The audit found that a float's stated sigma is not its uncertainty where the post-fit rows are correlated in time and the station or the satellite is weakly tied, and that a steady post-fit phase mean on a held link separates a wrong run from the right one but cannot release a hold alone. Two existing keys are tried, nothing built: `network.ring_fix.sigma_scale` 1.5 (the decision side) and `network.ring_fix.window_monitor` true (measure only). Readings S15-a to S15-e, WM-a and WM-b fixed before the first run.
- **dates in the text:** 2026-11-23
- **knobs / posture:** existing keys only. `network.ring_fix.sigma_scale` (ledger RECOMMEND_SCOPED, default 1, reference value 1.0) at 1.5; `network.ring_fix.window_monitor` (ledger UNVALIDATED, default false) true. Base: the reference files without the CODE bias file of `int/2026-11-23` (`f71bba2`), as in the adoption's control arms `runs_irm/_rap_nbf_h_{f129,f130,f132,s}_6`.
- **code:** none. Engine `gnss_processor_nbf1123.exe` (sha256[:16] 4799852583448865, `D:/GnssProcessorSupport/gates/exe/x64-Release`). This card on branch `qc/held-link-audit-2026-11-23` from `int/2026-11-23` (`e4b051d`), worktree `D:/GnssProcessorSupport/worktrees/held_link`.
- **run dirs:** `D:/GnssProcessorSupport/runs_hl/_rap_hl_*`; report 0, the order and the tools in `D:/GnssProcessorSupport/gates/held_link_audit/` (`REPORT_0.md`, `scripts/`, `out/`).
- **source:** the managing session's orders `manager_ORDER.md` (report 0) and `manager_ORDER_A1.md` (these arms) of 2026-11-23, on the author's words of that morning ("Continue working, prioritize the most meaningful improvements first").

**Outcome.** Pre-registered. Report 0 (existing traces only) showed that the two wrong network holds of 2024 day 130 without the bias file (KOKV00USA G31, GAMB00PYF G08) were decided on stable floats at a fraction of 0.193 and 0.199 whose stated sigma ignored the time correlation of the rows (2.6 to 3.4 times too small over 30 minutes), and that a steady post-fit mean flags them in 33 and 56 minutes but also flags 40 to 53 physical holds per 6 h run. The arms try the gate's sigma factor 1.5 and the existing window monitor. No result yet.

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
