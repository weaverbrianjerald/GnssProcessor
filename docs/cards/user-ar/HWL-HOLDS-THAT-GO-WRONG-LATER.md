# HWL: the holds that go wrong later at WUH2 (the two-band reference's remaining integrity defect)

**STATUS**

- **id:** HWL
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order (evening). The reference row `agu3_rpbx` has two
  wrong holds at WUH2 that no noise model of card UFC removes. wuh2 day 144: decided at 100.0 min, its 3D error above
  20 cm from 143.5 min. wuh2 day 145: decided at 69.0 min, error from 158.5 min. Both were admitted at a success rate of
  1.00000 with worst fractions of 0.007 and 0.003, hold integers equal to the reference's in every arm, and go wrong 44
  and 90 minutes after the decision. Something happens to a hold. From disk only: no build, no run.
  Result (section 2): an undetected one-cycle slip on GPS L1C of G25 at WUH2 (setting, about 16 degrees, float), on both
  days, which the Melbourne-Wubbena detector (8 sigma) cannot see and the geometry-free detector (off) would. It is a
  receiver matter: the wire is smooth and the other receivers see nothing.
- **dates:** 2026-12-03 (pre-registration; results, section 2; the 85-start scan, section 3; the user GF jump test on the two WUH2 starts, section 4.1; the threshold 8 form at the 11 jumps, section 4.2; the day-145 onset reset named, section 4.3, 2026-12-04).
- **knobs / posture:** none (reading only); the reference row `agu3_rpbx` of the GPS-only lineage.
- **code:** none. Readers in `D:\GnssProcessorSupport\gates\holds_wrong_later\`.
- **run dirs:** read only:
  - `D:\GnssProcessorSupport\runs_gps\_rap_ufcr_144_wuh2` and `_rap_ufcr_145_wuh2`: the reference row rerun with the
    differenced code and phase residuals traced (card UFC 3.1, closed loop byte-identical to `agu3_rpbx`);
  - the reference networks `_rap_sfc_n144_6` and `_rap_sfc_n145_6`;
  - the other receivers' `_rap_ufcr_<doy>_<site>` runs of those days.
- **source:** the managing session's order of 2026-12-03 (evening); card [UFC](UFC-USER-FLOAT-CALIBRATION.md)
  sections 4.1 to 4.3.

**Outcome.** Open. The two holds that go wrong later at WUH2 are one event, seen on two days: an undetected one-cycle slip on
GPS L1C of G25, setting through about 16 degrees and not held. The user's only active slip detector,
Melbourne-Wubbena at 8 sigma, cannot see a one-cycle L1 slip at that elevation; the geometry-free detector is off. The
held integers stay right, and the slip goes through the float into the position for 5 to 20 minutes. The wire is smooth
and other receivers tracking G25 see nothing, so it is a receiver matter. Over the 85 starts (section 3), 10 of the 11
one-carrier cycle jumps of a float satellite are at WUH2, all below 19 degrees, none flagged, 7 felt by the position.
The remedy ordered is the ionosphere-aware 30-s geometry-free jump test at the user (cards GFI, GFI2). Built default off (`estimation.cycle_slip.gf_jump_m`) and run on the two WUH2 starts (section 4.1), it removes both episodes, keeps the 3D error under 20 cm (15.5 and 10.2 cm against 31.5 and 58.1) and leaves the held integers unchanged; it flags the onset on day 144, and on day 145 innovation identification catches it, with its line only in the kalman_filter log, which user runs leave off (section 4.3). At threshold 8 (section 4.2) the test catches 7 of the 11 jumps of section 3.1 and 1 of the 7 felt stays felt (WUH2 day 146 G25), with held integers unchanged; false alarms and the hold-share cost are for the 85 starts.

> Results are appended TO THIS FILE, below the text.

## 1. Questions and method (pre-registered)

For each of the two events, at the epoch the 3D error first passes 20 cm and in the ten minutes before it:
1. **Which satellite moves.** Per satellite and signal, the differenced post-fit phase residual and its innovation
   (`sd_res_phase_m`, `sd_innov_phase_m` of `closed_loop_sat_trace.csv`, against the pivot named in `sd_pivot`), in
   cycles of that signal (L1C 0.1903 m, L2W 0.2442 m), and the code row beside it.
   - Statistic: the satellite whose phase residual changes most, and the size of the change, against the epoch's other
     satellites. A move of 0.25 cycle or more that persists is a candidate event.
2. **What the user logged** for that satellite in that window: a slip flag or its absence (the slip detectors' logs), a
   change of pivot, a refloat of a partner, the innovation screen's action, a held-set change (`HELDSET`), the
   satellite's ambiguity state (`amb_m`) and its events (`ev_pb`, `ev_cb`, `ev_clk`).
3. **What the wire carried** for that satellite, as the user read it (`pb_m`, `clk_m`, `cb_m` and the discontinuity
   counters `pb_disc`, `cb_disc`, `clk_disc` of the satellite trace). Also whether the reference network re-decided an
   integer on a link of that satellite then (`network_ring_fix.csv`, `network_chain_edges.csv` of `_rap_sfc_n<doy>_6`),
   and its emit marks.
4. **Product or receiver.** The same satellite at the other 16 receivers of that day (`_rap_ufcr_<doy>_<site>`):
   whether its phase residual moves at the same epoch. At several receivers, a product matter; only at WUH2, a receiver
   matter (a slip the user's detectors miss).

The report's first line states what the event is.

## 2. Results (2026-12-03, night)

**The event is an undetected one-cycle slip on GPS L1C of G25 at WUH2, on both days.** G25 is setting through about 16
degrees and is a float satellite, not held. The user's only active slip detector (Melbourne-Wubbena, 8 sigma) cannot see
a one-cycle L1 slip at that elevation, and the geometry-free detector is off. The integers held on the other satellites
are right. The slip is absorbed in one epoch by G25's float ambiguity and slant ionosphere and by the position, which the
held solution then carries wrong for 5 to 20 minutes. It is a receiver matter, not a product matter.

Readers in `D:\GnssProcessorSupport\gates\holds_wrong_later\`: `hwl_residuals.py` (`residuals.txt`) and
`hwl_cross_receivers.py`.

**1. Which satellite moves.** The onsets are single-epoch jumps of the 3D error: day 144 at 143.5 min (05:23:30 UT), 12.0
to 31.5 cm; day 145 at 158.5 min (05:38:30 UT), 0.2 to 58.1 cm. At both onsets G25 has the largest move.

| Day | G25 elevation | L1C innovation, -30 s / onset / +30 s (cycles) | L2W innovation | Post-fit residual change at the onset |
|---|---|---|---|---|
| 144 | 16.5 deg, setting | -0.18 / +0.78 / +0.03 | -0.23 / -0.27 / -0.28 | L1C +0.217, L2W -0.103 cycle |
| 145 | 15.3 deg, setting | -0.29 / +0.73 / -0.03 | -0.35 / -0.41 / -0.38 | L1C +0.207, L2W -0.098 cycle |

- The L1C innovation jumps by +0.96 and +1.02 cycles in one epoch, and L2W does not move: an L1-only one-cycle slip.
- G25's float L1 ambiguity moves by about one cycle over the window (-1.42 cycles on day 144), and its slant ionosphere
  state steps by +0.11 and +0.23 m at the onset epoch.
- Every other satellite's innovation stays at its level of the epoch before. The other rows' post-fit residuals move by
  0.03 to 0.18 cycle at the onset, as the update spreads G25's step through the position.

**2. What the user logged.**
- No slip flag for G25: `mw_slip_detector.log` and `rt_engine.log` hold no G25 line in either run. The run's detectors
  are `mw=on, graphic=off, ewl=off, gf=off, if=off, turbo_edit=off` with the Melbourne-Wubbena gate at 8 sigma.
- No pivot change at the onset (G21 on day 144; the day-145 window holds G05 and G21 earlier, steady at the onset).
- No event on G25's channels (`ev_pb`, `ev_cb`, `ev_clk` none).
- The held set is steady through the onset; its last changes are 5.5 and 4.5 minutes before.
- **Why the detector misses it.** A one-cycle L1 slip changes the Melbourne-Wubbena combination by exactly one wide-lane
  cycle. At 16 degrees the code noise is about 0.3 m / sin(16 deg), roughly 1.1 m, so the combination's noise is near a
  wide-lane cycle per epoch and the 8-sigma gate is several cycles. The geometry-free combination, which would jump by
  0.19 m, is not watched.

**3. What the wire carried.**
- G25's phase biases, clock and code biases are smooth through both onsets (the satellite trace: changes of 0.1 to 1 mm
  between epochs), and their discontinuity counters (`pb_disc` 60 and 76, `cb_disc` 0, `clk_disc` 0) do not change.
- The reference network re-decided no integer on a G25 link in the ten minutes before either onset. Day 144 has two
  first decisions on other stations' G25 links (CUSV00THA 6.5 minutes before, WIND00NAM 0.5 minutes after), with
  integers unchanged; day 145 has none.

**4. Product or receiver.** At the other receivers that track G25 at the onset epochs, its innovations are small, with
L1 and L2 of the same sign:
- day 144: badg -0.10 / -0.15 cycle, harb +0.15 / +0.19;
- day 145: ascg -0.01 / -0.03, badg -0.09 / -0.09, cibg -0.22 / -0.25, harb +0.11 / +0.14, wtzz -0.13 / -0.17.
Only WUH2 shows the opposite-signed jump. A receiver matter: G25 setting through about 16 degrees at WUH2. The two days'
onsets are 15 minutes apart in time of day, at nearly the same elevation. That suggests the same part of WUH2's horizon
(an obstruction or diffraction edge) rather than a time-correlated product effect.

**What would remove it** (not built):
- the geometry-free slip test at the user (the detector exists, `gf=off` in the reference), or the time-differenced
  ionosphere-free test, gated in the quantity's own scale;
- or a release of the float satellite's ambiguity on an innovation of a cycle on one carrier, which the innovation screen
  could name (its run-end line: "77 epochs with a satellite clear; post-fit actions 8").
Test on these two starts first: the error must stay under 20 cm with the same held integers. Then on the 85 starts:
the same integers, no new refloats of held satellites, and slip flags counted.

### 2.1 Addendum: the remedy against the project's slip rules

The project's slip rules restrict the plain geometry-free and TurboEdit tests to 1-second data. At 30 s the slant
ionosphere moves between epochs by amounts comparable to a cycle at low elevation, which is why the reference leaves
`gf` off. The first remedy of section 2 therefore means a geometry-free jump test that accounts for the ionosphere in
its own scale, as the network's 30-s trigger does (cards GFI and GFI2: the jump test from the epoch's cross-section and
the link's own variance), carried to the user. Otherwise the second remedy applies: the release of a float satellite's
ambiguity on a one-carrier innovation of a cycle, a "reset, not repair" response. Either is tested on these two starts
first, as stated above.

## 3. WUH2 alone, or general? The one-carrier cycle jumps of the 85 starts (pre-registered 2026-12-03, night)

The managing session's order: is the event a WUH2 matter, or a general one that WUH2 shows most? Reader
`hwl_scan.py`, over the 85 reference reruns `_rap_ufcr_<doy>_<site>` that carry the differenced residual columns.
- **A jump:** at epoch t, for a satellite and one carrier, the differenced pre-fit phase innovation (`sd_innov_phase_m`
  in cycles of that signal) changes from t-1 by 0.8 to 1.2 cycles in absolute value, starting from an innovation under
  0.5 cycle (so the absorption step back is not counted). At the same epoch the other carrier's innovation changes by
  less than 0.25 cycle.
- **Float:** the satellite is not in the held set at t (the `HELDSET` lines of the resolver's log).
- **Flagged:** the satellite's ambiguity on either carrier is reset at t or t+1 (its `amb_var` rises above 10 times its
  previous value or above 1 m^2). The Melbourne-Wubbena detector does not log its flags at this verbosity, and a flag
  resets the ambiguity, so this counts a flag (or any other reset) by its effect.
- **Reported:** jumps by receiver, elevation band and satellite; how many flagged; and how many are followed by a 3D
  error above 20 cm within two epochs (the user's position felt it).
- Expected from section 2: at least the two G25 L1C jumps at WUH2, unflagged.

### 3.1 Results (2026-12-03, night)

**A WUH2 matter.** Over the 85 starts (154,405 float satellite-epochs on the L1C side), the reader finds 11 one-carrier
jumps of about a cycle: 10 at WUH2, on all five days, and 1 at UTQI. None is flagged (no ambiguity reset at the jump
epoch or the next). Seven are felt: the 3D error passes from under 20 cm to above it within two epochs, all seven at
WUH2. Output: `scan.txt` and `scan_jumps.csv` beside the reader.

| Receiver | Day | Satellite | Carrier | Tow | Elevation (deg) | Jump (cycles) | Other carrier | Felt |
|---|---|---|---|---|---|---|---|---|
| utqi | 145 | G19 | L2W | 101100 | 13.9 | -1.05 | -0.11 | no |
| wuh2 | 143 | G25 | L1C | 539280 | 15.2 | +1.04 | +0.01 | yes |
| wuh2 | 144 | G25 | L1C | 19410 | 16.5 | +0.96 | -0.04 | yes |
| wuh2 | 144 | G25 | L1C | 20760 | 15.0 | -0.96 | -0.11 | yes |
| wuh2 | 145 | G09 | L1C | 105570 | 18.2 | +0.86 | +0.00 | yes |
| wuh2 | 145 | G25 | L1C | 106710 | 15.3 | +1.03 | -0.06 | yes |
| wuh2 | 146 | G22 | L2W | 187380 | 10.7 | -1.16 | +0.08 | no |
| wuh2 | 146 | G09 | L1C | 192120 | 16.2 | +1.02 | -0.08 | yes |
| wuh2 | 146 | G25 | L1C | 193050 | 15.0 | -0.99 | +0.12 | yes |
| wuh2 | 146 | G25 | L1C | 193170 | 14.8 | +0.96 | +0.04 | no |
| wuh2 | 147 | G14 | L2W | 271050 | 11.5 | -0.88 | +0.05 | no |

- **Where:** every jump is below 19 degrees (4 below 15, 7 from 15 to 19). At WUH2, 8 of the 10 are on L1C, and 6 on G25
  (on four of the five days, between 14.8 and 16.5 degrees), 2 on G09 (16 to 18 degrees). The three L2W jumps (WUH2 G22
  and G14, UTQI G19) are lower (10.7 to 13.9 degrees) and none is felt.
- **Pairs:** G25 slips back by a cycle on day 144 (22.5 minutes after the onset) and on day 146 (two minutes after). A
  slip and its return on the same carrier point to WUH2's L1C tracking of a setting satellite through one part of its
  horizon, not to the products.
- **Not flagged: 11 of 11.** The Melbourne-Wubbena detector at 8 sigma catches none of them, as section 2 explains for
  G25.
- **The expected catch of the new test** is therefore these 11 jumps, 7 of them felt by the position, and the size of
  the problem is one receiver: the 16 other receivers carry 1 unfelt jump in about 140,000 float satellite-epochs.
- **Not explained here:** WUH2 day 144's other wrong-hold episode (from 71.5 minutes, tow about 15090) has no jump of
  this kind; it stays outside the card.
- Limits of the reader: a slip on a held satellite, a slip on both carriers, or a slip the float absorbs in under one
  epoch (an innovation already above 0.5 cycle at t-1) is not counted.

## 4. The user's geometry-free jump test on the two WUH2 starts (pre-registered 2026-12-03, night)

The remedy ordered by the managing session: the ionosphere-aware 30-s geometry-free jump test of cards GFI and GFI2 at
the user, built in another session as engine `gnss_processor_gfu1.exe` (sha256[:16] 2db8fad278f23864; integration
d9bd141 plus the key `estimation.cycle_slip.gf_jump_m`). Four arms from `_rap_agu3_rpbx_<doy>_wuh2`, differing in that
key only (and the run paths and the parse cache): `gfu_<doy>_wuh2_4` (key 4) and the same-engine controls
`gfu_<doy>_wuh2_0` (key 0), days 144 and 145.

Reader `hwl_grade.py <tag> <control tag>`. Bars, for each day:
1. **Flagged at the onset:** a `GF jump` line for G25 in `rt_engine.log` at the onset epoch (tow 19410, 106710) or the
   next, and G25's ambiguity reset there; the control not.
2. **The position:** the 3D error stays under 20 cm from the onset over the next 20 minutes; the WUH2 wrong-hold episode
   of section 2 is gone.
3. **Integrity:** held integers equal to the control's at every common epoch (`g2_integrity.py`, differ 0), and no new
   wrong-hold episode.
4. **Reported beside it:** the run's total `GF jump` lines (false alarms are judged on the 85 starts, not here), and the
   control against the reference row `agu3_rpbx` (same engine generation or not).

### 4.1 Results (2026-12-03, night): the position bar and integrity pass on both days; the onset is flagged by the GF test on day 144 only

Four arms run by another session on engine `gnss_processor_gfu1.exe`, every exit code 0. Reader output:
`D:\GnssProcessorSupport\gates\holds_wrong_later\grade_gfu.txt` (arms against their controls) and
`grade_gfu_ctrl.txt` (controls alone and against `agu3_rpbx`).

| Bar | Day 144 (onset tow 19410, 143.5 min) | Day 145 (onset tow 106710, 158.5 min) |
|---|---|---|
| 1. Flagged at the onset | **yes in substance**: a `GF jump G25` line at the onset epoch (r +0.1905 m, scale 0.0117, el 16.5, float, 2 ambiguities reset); G25 L1C variance after the update 0.0225 -> 0.173 m^2 (L2W 0.061 -> 0.468), the control flat. The reader's rule (10 times, or above 1 m^2) reports "no": the reset is pre-update and the epoch's own update brings the variance back to 7.7 times | **no, as written**: no `GF jump` line for G25 at the onset or the next epoch. G25 is nevertheless reset at the onset (variance 1e6 m^2 after the update, a post-update reset; the reader reports "yes"), by a path that writes no log line at the run's levels; the control is not reset. The GF test had reset G25 eight times from 04:37:30 to 05:21:30 before it |
| 2. Position: 3D under 20 cm over the onset and 20 min | **pass**: 10.8 cm at the onset, 15.5 cm maximum (control 31.5 and 31.5) | **pass**: 1.9 cm, 10.2 cm (control 58.1 and 58.1) |
| 2. The section 2 wrong-hold episode gone | **gone** (control: from 143.5 min for 5.5 min). The episode from 71.5 min for 7.5 min stays, as in the control: section 3.1 placed it outside the card | **gone** (control: from 158.5 min for 7.5 min); no episode left |
| 3. Integrity | held integers against the control: 3218 common, differ 0, 13 epochs held by the control only; no new episode | 3162 common, differ 0, only arm 54, only control 55; no new episode |
| 4. GF lines in the run | 33: G25 8, G17 12, G22 4, G04 2, G05 2, G09 2, G20 1; 31 on float satellites, 2 on held | 17: G25 8, G17 4, G22 2, G04 1, G09 1, G20 1; all on float satellites, one "with a mandate" |
| 4. Control against `agu3_rpbx` | identical: same 3D figures and episodes, held integers 3294 common, differ 0, none on one side only | identical: 3382 common, differ 0 |

- G25 is float at both onsets in every arm (the held set before the onset: G05, G06, G12, G19, G20 against G11 on day
  144; against G21 on day 145, with G11 in place of G05 in the day-145 control). The jump therefore reaches the
  position through the float in the controls, and the arms remove it by a reset at the onset.
- Day 145's onset reset is not the GF test. Its likely cause is the post-fit phase response acting on a G25 ambiguity
  17 minutes old (reset at 05:21:30): an inference from the trace's post-update variance. It is not confirmed by a log
  line.
- False alarms (G17 12 and G22 4 on day 144) are judged on the 85 starts, as section 4 states, not here.

### 4.2 Results (2026-12-03, night): the threshold 8 form at the 11 jumps of section 3.1

Arms run by another session on engine `gnss_processor_gfu8.exe` (branch `qc/gfu-user-gf-jump-2026-12-03`, 2682f96 and
7a4e9b6): `_rap_gfu8_<doy>_<site>`, each `_rap_agu3_rpbx_<doy>_<site>` with `estimation.cycle_slip.gf_jump_m` 8 only,
every exit code 0; beside them the shipped form's arms `_rap_gfu4_<doy>_<site>`. Reader `hwl_grade_jumps.py` (new: the
11 jumps of `scan_jumps.csv` in every run, section 3.1's felt rule), output `grade_jumps_gfu4_gfu8.txt` beside it.

| Jump (site, day, satellite, carrier, tow, el) | agu3_rpbx: felt, max 3D (cm) | gfu4: GF line, felt, max | gfu8: GF line, felt, max |
|---|---|---|---|
| utqi 145 G19 L2W 101100, 13.9 | no, 19.8 | yes, no, 11.5 | yes, no, 12.8 |
| wuh2 143 G25 L1C 539280, 15.2 | **yes**, 25.7 | no, **yes**, 29.8 | yes, no, 10.7 |
| wuh2 144 G25 L1C 19410, 16.5 | **yes**, 31.5 | yes, no, 15.8 | yes, no, 16.6 |
| wuh2 144 G25 L1C 20760, 15.0 | **yes**, 40.9 | no (post-update reset), no, 22.0 | yes, no, 20.8 |
| wuh2 145 G09 L1C 105570, 18.2 | **yes**, 58.1 | no, **yes**, 22.4 | yes, no, 9.6 |
| wuh2 145 G25 L1C 106710, 15.3 | **yes**, 58.1 | no (post-update reset), no, 9.7 | yes, no, 9.7 |
| wuh2 146 G09 L1C 192120, 16.2 | **yes**, 37.8 | yes, no, 35.3 | yes, no, 31.5 |
| wuh2 146 G22 L2W 187380, 10.7 | no, 17.0 | no, no, 17.1 | no, no, 16.8 |
| wuh2 146 G25 L1C 193050, 15.0 | **yes**, 36.7 | no, **yes**, 35.3 | no, **yes**, 31.5 |
| wuh2 146 G25 L1C 193170, 14.8 | no, 15.6 | no, no, 15.4 | no, no, 14.5 |
| wuh2 147 G14 L2W 271050, 11.5 | no, 65.6 | no, no, 65.6 | no, no, 65.6 |

| Over the 11 | agu3_rpbx | gfu4 | gfu8 |
|---|---|---|---|
| GF line at the jump epoch or the next | 0 | 3 | 7 |
| Felt | 7 | 3 | 1 |
| Max 3D over 20 min above 20 cm | 8 | 6 | 4 |

- **Caught:** gfu8 writes a GF line at 7 of the 11 jumps: six of the seven felt jumps (all but day 146's first G25
  jump) and UTQI's G19. None of the three L2W jumps at WUH2 and neither day-146 G25 jump is caught.
- **Felt:** one jump is still felt, WUH2 day 146 G25 at 05:37:30. The test had reset G25 fourteen times on that day from
  04:41:30 to 05:32:00, the last 5.5 minutes before the jump. Why it writes no line at the jump is not read here.
- **Max above 20 cm:** day 146 G09's 20-minute window holds the G25 jump 15.5 minutes later. Day 144's second G25 jump
  peaks at 20.8 cm. Day 147's 65.6 cm is not felt: it does not start from under 20 cm.
- **Wrong-hold episodes:** both G25 episodes of section 2 are gone in gfu8 (as in gfu4). Day 144's episode from 71.5
  min stays in all three, as section 3.1 placed it. No new episode appears.
- **Integrity:** held integers against agu3_rpbx differ 0 in every gfu8 and gfu4 run of the six starts.
- **GF lines in the run** (gfu4 / gfu8): 143 wuh2 13 / 20; 144 wuh2 28 / 28; 145 wuh2 14 / 25; 146 wuh2 19 / 31;
  147 wuh2 21 / 32; 145 utqi 7 / 16.
- **Over the 85 starts** (the other session's reading, `gates/gfu/set8_gfu8.txt`, not re-graded here):
  - held integers equal to agu3_rpbx (227,882 common, 0 differ);
  - one wrong-looking hold against three;
  - hold share after minute 60 of 76.3 % against 78.2 % (agu3_rpbx) and 77.0 % (gfu4);
  - first hold at 63.0 minutes against 59.5;
  - 759 flags, 56 of them on held satellites.
  The cost in hold share is for the false-alarm grading on the 85 starts.

### 4.3 The day-145 onset reset named (2026-12-04, the managing session's order)

Rerun `_rap_gfuk_145_wuh2_4`: `gfu_145_wuh2_4` with `logging.enable_kalman_filter` true and nothing else (engine
gfu1, Release, one slot). It is identical to `gfu_145_wuh2_4`: held integers 3377 common, differ 0, none on one side
only; the same 3D figures.

- **The path:** innovation identification (`estimation.innovation_identification`, true in the reference row). At
  the onset epoch it names G25 (T = 163.1 against 18.0, runner-up G06 at 1.6), and the post-fit screen resets G25's
  phase rows through `KalmanFilter::resetInnovationNamedSatellite_` (`src/core/filter/KalmanPostFitQc.cpp`, called from
  stage S6 `dispatchWorstRow_` in place of the worst-row rule). It excludes them from the rebuilt update, so G25's
  variance after that epoch's update is the initial 1e6 m^2. Its line:
  `Innovation identification: post-fit action resets G25 (T=163.1 > 18.0, runner-up G06 T_cond=1.6 <= 18.0; slip estimate L1C -0.630 m L2W -1.363 m) instead of the worst post-fit row`.
- **Why no line appeared:** the line is a warning on the `kalman_filter` logger. In the user arms that logger's file
  is off (`logging.enable_kalman_filter` defaults to false; the level `warn` is set but the sink is not enabled), so the
  line goes nowhere. `rt_engine.log` carries only the run-end tally ("post-fit actions on the named satellite 7"). In
  this run the seven actions are G25 three times, G09 twice and G17 twice, from 04:37:00 to 05:38:30. The worst-row
  path of the same stage (`respondToPhaseOutlier_`) logs to the same logger and is silent in the same way.
- **The missing line:** an event line in the closed loop's own log (`rt_engine.log`, beside the `GF jump` lines) for
  every post-fit reset or exclusion of a phase row, by innovation identification or by the worst-row rule. It should
  carry the satellite, the signals, the rule, the statistic against its bound and the slip estimate, and a matching line
  when the satellite's rows next return. That is an event at both edges, with its identity. Not built here: a later
  round.
- **The bar** "a GF line at the onset" stays failed as written on day 145. The event is caught at the onset by
  innovation identification, which writes its line only when the `kalman_filter` file is on.

## 5. The last wrong-looking hold of the armed reference row is no hold defect (2026-12-04, late evening)

In the armed reference row (`agu3_r5j`, and `ugr_r8x` and `hsb` alike), the one wrong-looking hold left in the count is
wuh2 day 144: it starts at minute 71.5, lasts 7.0 to 7.5 min, worst 25.3 cm. It is not a defect of a hold. The fix at
03:59:00 (G09, G11, G17, G21 against G06, ratio 7.43) has no integer shown wrong without truth: the held pairs' post-fit
phase stays at a few millimetres. The error is vertical and stands with or without a hold. Minutes 71 to 80
(`closed_loop_trace.csv`, re-computed by the managing session): the reference row 3D median 0.229 m with 5 to 6 held,
Up -0.228 m; the code-bias row with its key on (`rsu_on`) 0.218 m with nothing held, Up -0.218 m; a float row of
`rehost-frame` 0.218 m with nothing held. After minute 120 the reference row still stands at Up -0.104 m (3D 0.108 m).
The count of wrong-looking holds of this card therefore carries this start as a standing Up error of the site, not as
a hold that went wrong; the site's Up offset is read in its own item.
