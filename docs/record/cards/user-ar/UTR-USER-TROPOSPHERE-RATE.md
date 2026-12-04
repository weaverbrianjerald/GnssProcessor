# UTR: the user's troposphere rate (the user's ZWD process noise against the network's)

**STATUS**

- **id:** UTR
- **topic:** user-ar
- **status:** closed
- **summary:** Pre-registered 2026-12-04 at the managing session's order. The user filter carries its zenith wet delay
  at `filter.process_noise.troposphere_q` 1e-9 m^2/s on the truth bed and in the field reference `agu3_rpbx`, while
  the network of the same lineage carries the same quantity at `network.zwd_carry_q` 5e-8. On the bed (card UNE 4.13)
  the user's ZWD state is over-confident by 2.8 to 4.3 at 1e-9 and honest (rms z 1.2 to 1.3) at the fixture's 5.6e-8,
  with integers unchanged and no effect on the float position's ratio. This card runs the field row at the network's
  5e-8 to test "not harmful".
- **dates:** 2026-12-04 (pre-registration; results the same day, section 3; closed the same day after the managing session's re-computation, section 4).
- **knobs / posture:** `filter.process_noise.troposphere_q` (user filter; 1e-9 today, 5e-8 in the arm); the reference
  row `agu3_rpbx` of the GPS-only lineage as the base.
- **code:** none (a configuration value).
- **run dirs:** `runs_gps/_rap_agu3_rpbt_<doy>_<site>` (85 starts), `_rap_agu3_rpbr_<start>` (the control reproduced on
  the arm's engine, three starts), `_rap_agu3_e26l5cdt_146_wuh2` (the three-band dual start with the key).
- **source:** the managing session's order of 2026-12-04; card [UNE](../../../cards/user-ar/UNE-USER-NOISE-ESTIMATOR.md) sections 4.11 to
  4.13; card [UFC](../../../cards/user-ar/UFC-USER-FLOAT-CALIBRATION.md).

**Outcome.** Closed: harmful; the user's `troposphere_q` stays at 1e-9. At the network's 5e-8 over the 85 field starts, the settled 3D median is worse by +4.15 mm (95 % interval +2.89 to +5.70). Three new wrong-looking holds appear (144_scrz twice, 144_wuh2), and the pooled error after minute 60 is worse by 4.4 mm at the median and 15.7 mm at the 90th percentile. The times to 10 and 5 cm, the hold share and the held integers (0 differing) are unchanged. At the one site with a co-located network station (KOKB), the faster rate lets the user's ZWD drift 10 to 43 mm from the network's by the third hour. The bed's over-confidence of the stiff state follows from the fixture's own troposphere rate (5.6e-8, about 14 mm an hour), which the field does not show: a property of the bed, from which no user key follows.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. Arms

- **Engine:** `gates/merge_1203r3/x64-Release/gnss_processor_m1203r3.exe` (sha256[:16] 81897a77999c64b1). One slot
  each, priority 06.
- **Arm:** `agu3_rpbt_<doy>_<site>`, the 85 starts of `agu3_rpbx_<doy>_<site>` (days 143 to 147, 17 sites) with
  `filter.process_noise.troposphere_q` 5e-8 and nothing else.
- **Control:** `agu3_rpbx` reproduced on the arm's engine as `agu3_rpbr_<start>` for 146_wuh2, 144_badg and
  143_utqi. If all three `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` are byte-identical to `agu3_rpbx`'s,
  the control is `agu3_rpbx`. Otherwise the control row is run in full on the arm's engine (`agu3_rpbr_*`, 85 starts)
  and the card says what differs.
- **One more start:** the 146_wuh2 dual start on the three-band products, `agu3_e26l5cd_146_wuh2` (replaying
  `_rap_e26l5c_n146_6`) with the same key, as `agu3_e26l5cdt_146_wuh2`. Question: does its fix at 03:49:30 with the
  float 26 cm off still happen? Its ZWD sat 5 cm from the reference's.

## 2. The rule (fixed now)

Paired by start (arm minus control), over the 85 starts:

| Quantity | Harm if |
|---|---|
| settled 3D (median from minute 60, per start) | the median of the paired differences is above +1.0 mm and its bootstrap 95 % interval (2,000 resamples of starts) excludes 0 |
| time to 10 cm, time to 5 cm (first epoch from which the error stays under the bound for 30 epochs) | the median paired difference is above +2.0 min and its interval excludes 0 |
| hold share after minute 60 (epochs with a hold) | the median paired difference is below -1.0 point and its interval excludes 0, or the pooled share falls by more than 1.0 point |
| wrong-looking holds (a hold with the 3D error above 20 cm for more than 5 minutes) | any new one in the arm |
| the 3D error after minute 60, all epochs of all starts pooled | worse by more than 0.5 mm at the median, 1.0 mm at the 90th percentile, 5.0 mm at the 99th, or more epochs above 20 cm or above 50 cm than the control by more than 2 % of the control's count (and at least 10 epochs) |
| held integers differing from the control's on common held link-epochs | listed by start, satellite and time, and judged by the 3D error at those epochs (a differing integer with a 3D error above 20 cm counts as a wrong hold) |

The floors (1.0 mm, 2.0 min, 1.0 point, 0.5 / 1.0 / 5.0 mm) are stated in the quantities' own scales. No measured
neutral spread exists for this row: the floors are a judgement written before the run, not a measured null. A move
inside a floor, or one whose interval holds 0, is neutral.

**Honesty.** There is no ZWD truth in the field. The arm's stated ZWD sigma and its z are not graded here; the
troposphere state's honesty rests on the bed (card UNE 4.13). The field row reports the stated ZWD sigma and the ZWD's
spread between arm and control per start, for information only.

**The three-band start:** the time and the 3D error of its first hold, and whether a hold is taken at 03:49:30 with
the float more than 20 cm off, against `agu3_e26l5cd_146_wuh2`.

**Decision.** Not harmful by every row of the table: the proposal to the author is "the user's troposphere rate
equals the network's" (5e-8, one number for one quantity), with the bed's honesty as the gain. Harmful by any row:
1e-9 stays, and the card states which row and why.

The managing session re-computes the row with its own tools (`mgr_e26_check.py`, `wrong_holds.py`, `hold_cost.py
agu3_rpbx agu3_rpbt`).

## 3. Results (2026-12-04): harmful; 1e-9 stays

Runs: 85 arm starts `agu3_rpbt_*`, the full control row `agu3_rpbr_*` on the arm's engine, and
`agu3_e26l5cdt_146_wuh2`; every exit code 0. Readers in `D:/GnssProcessorSupport/gates/user_noise/utr/`:
`utr_grade.py` (section 2's rule, output `grade.txt`) and `utr_zwd_net.py` (`zwd_net.txt`).

**The control.** The three reproductions gave `closed_loop_trace.csv` byte-identical to `agu3_rpbx`'s, but
`closed_loop_sat_trace.csv` not: the arm's engine appends seven columns (`sd_pivot`, `sd_innov_code_m`,
`sd_res_code_m`, `sd_sigma_code_m`, `sd_innov_phase_m`, `sd_res_phase_m`, `sd_sigma_phase_m`). By the rule the
control row was run in full. Over the 85 starts the position trace is byte-identical and every shared column of the
satellite trace equal. The control is `agu3_rpbr`, the same as `agu3_rpbx`.

| Row of the rule | Control | Arm | Paired median [95 %] or change | Verdict |
|---|---|---|---|---|
| settled 3D, median per start (mm) | 23.95 | 30.50 | +4.15 [+2.89, +5.70] | **harm** |
| time to 10 cm (min) | 41.0 | 41.0 | +0.00 [+0.00, +0.50] | neutral |
| time to 5 cm (min) | 61.0 | 62.5 | +0.00 [+0.00, +1.50] | neutral |
| hold share after minute 60, per start | 95.0 % | 96.3 % | +0.00 [+0.00, +0.00] | neutral |
| pooled hold share after minute 60 | 78.19 % | 78.55 % | +0.36 point | neutral |
| wrong-looking holds | 3 | 5 | 3 new: 144_scrz 05:14:30 and 05:22:30 (6.5 min each), 144_wuh2 05:41:30 (17.0 min) | **harm** |
| pooled 3D after minute 60, p50 / p90 / p99 (mm) | 27.5 / 85.9 / 220.3 | 31.9 / 101.6 / 214.2 | +4.4 / +15.7 / -6.1 | **harm** (p50, p90) |
| epochs above 20 / 50 cm | 253 / 39 | 254 / 7 | +1 / -32 | ok |
| held integers differing on common held link-epochs | | | 0 of 240,613 | ok |

- 57 starts are worse in settled error by more than 1 mm and 23 better. The largest moves are 144_scrz (+114 mm),
  144_cibg (+72 mm), 147_wtzz (+50 mm) and 145_bake (-110 mm).
- The new wrong-looking holds carry the control's integers (none differ). The position moves under them: in
  144_scrz's window the arm's 3D median is 21.4 cm against 2.6 cm, and in 144_wuh2's 25.6 cm against 12.1 cm.
- The ZWD state (information only): its stated sigma after minute 60 is 5.6 to 5.8 mm against 2.1 to 2.2 mm. The
  arm's ZWD moves from the control's by a median of 5.7 to 7.6 mm rms per day (maximum 41 mm, day 144).

**The field's only outside reference for the ZWD** (the network's ZWD at the nearest network station, `network_zwd.csv`
of `_rap_sfc_n<doy>_6`; the user starts are 3 hours, so hours 1 to 3):
- Meaningful by the bound written in the reader before reading (100 km and 100 m) at one site only: KOKB against
  KOKV00USA at the same place. By day, the arm's hour-3 difference is +19.6, +22.9, +10.9, +9.3 and +42.9 mm, against
  the control's +11.4, +8.6, -9.6, -7.4 and +16.9. Pooled, hours 2 and 3: control +3.4 and +4.0 mm (rms 9.8, 12.3),
  arm +2.0 and +21.1 mm (rms 9.6, 28.4). At the one site with a reference, the faster rate lets the user's ZWD drift
  away from the network's by its third hour.
- ARHT: nearest SCTB00ATA, 3 km but 154 m higher (outside the bound). Both rows sit -2 to -8 mm from it in hours 2
  and 3.
- WTZZ: WTZZ00DEU is in the network's station table but held out, with no ZWD rows.
- The 14 other sites: nearest station 280 to 1,450 km away, too far to mean anything.

**The three-band dual start** (`agu3_e26l5cdt_146_wuh2` against `agu3_e26l5cd_146_wuh2`):

| | Control | Arm |
|---|---|---|
| first hold | 03:50:00 (fixed at 03:49:30 with the float 31 cm off), 50.0 min, 3D 31.0 cm | 04:43:00, 103.0 min, 3D 13.4 cm (float 15.2 cm the epoch before) |
| held epochs | 260, 3D median 50.8 cm, all above 20 cm | 154, 3D median 13.1 cm, 5 % above 20 cm |
| settled 3D median / hold share after minute 60 | 521 mm / 100 % | 130 mm / 64.2 % |

The fix at 03:49:30 does not happen with the faster rate. That is one start, and it does not weigh against the row.

**Decision (section 2's rule): harmful**, by the settled median, three new wrong-looking holds and the pooled median
and 90th percentile. `troposphere_q` stays at 1e-9 for the user. Why, as far as these runs show: in the field the
looser ZWD state takes up error that the stiff state leaves to the other states and to the residuals. The ZWD moves
5 to 8 mm rms from the control's, the settled position is 4 mm worse at the median, and at the one site with a
co-located network station the ZWD drifts 10 to 43 mm from the network's in the third hour. On the truth bed (card UNE
4.13) the same change made the state honest at no cost to the position. The bed's troposphere is a pure 10 mm,
3600 s Gauss-Markov process with nothing else for the state to absorb, which the field is not. The over-confidence of
the user's ZWD on the bed stands as a finding; its remedy is not the network's rate.

## 4. Close (2026-12-04)

The managing session's re-computation (`mgr_e26_check.py`, `hold_cost.py`) agrees: `agu3_rpbr` equals `agu3_rpbx` in
every figure, and the arm is harmful in the bulk (settled +0.415 cm at the paired median, 61 starts larger, 24
smaller). Its one gain is in the tail above 50 cm (39 to 7 epochs), which the user's jump test removes on its own (39
to 0, card HWL).

The bed's finding, that the stiff state is over-confident, follows from the fixture's troposphere rate. All 61 station
files of `runs/simnet60_quiet_col_24h` carry a ZWD Gauss-Markov process of 10 mm and 3600 s, a driving variance
2 sigma^2 / tau of 5.6e-8 m^2/s, about 14 mm in an hour. The field row says the field does not move like that: the
faster rate costs the position, and at KOKB it drifts from the co-located network station. So the over-confidence is a
property of the bed, and no user key follows from it. `troposphere_q` stays at 1e-9; nothing of this card goes to a
merge round but the card.
