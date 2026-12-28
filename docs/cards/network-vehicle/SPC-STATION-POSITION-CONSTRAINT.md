# SPC: the stochastic constraint on the station positions: each station's east, north and up carried under a prior

**STATUS**

- **id:** SPC
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the author's order of that day (after the station verdict: "the tight stochastic constraint on the station positions"). Step 1 carries each station's east, north and up offset from its published coordinate in the station's block, born at 0 under a stated sigma, with a random walk and a no-net-translation rate condition over the stations. Default off. Before it, test 7 on the pin: the 2024 reference file's nine coordinates over 2 cm replaced by the IGS mean (the author's "Yes, replace them"). Step 2 (rounds 42 and 42b): a station opened through a sigma of its own, from the first epoch or from a start time. Step 3 (2026-12-18, section 14): the re-coupling edges, the position's return from a gap and its re-birth at the verdict's return, built (section 14), and their proofs read as forecast (section 16). The verdict's plant takes a return time (section 15), and the pull, the carried offset over its birth sigma, is a value the verdict reads (section 16); both go with round 44. Step 4 (round 46, section 17): the earthquake response, a group of three or more moved stations opened by itself, built and proven, default off; round 46b ordered.
- **dates in the text:** 2026-12-17, 2026-12-18, 2026-12-21 (the prior armed), 2026-12-22 (the response armed, card SPC2)
- **knobs / posture:** new, default off: `network.station_position_prior`, `network.station_position_sigma_h_m`, `network.station_position_sigma_u_m`, `network.station_position_q_h_m2_s`, `network.station_position_q_u_m2_s`, `network.station_position_frame`, `network.station_position_sigma_by_station` (round 42; its optional `from_tow` since round 42b); `network.station_open_response` and its seven values (round 46, section 17). The proofs of the re-coupling edge (built at ca7ebd6, section 14) read as forecast (section 16): the field-blocking item of section 12 is met, and whether the key is field-runnable is the managing session's call. The prior is armed since 2026-12-21 at 1 mm across and 2 mm up in the GPS and Galileo reference files (last heading); the earthquake response is armed there since 2026-12-22 (card [SPC2](SPC2-EARTHQUAKE-RESPONSE-46B.md), section 15); the opened stations are not. The coordinate change of test 7 is in the 2024 reference file (`golden_field_refound`, `golden_field_gps_refound`), commit adc2972.
- **code:** branch `net/station-position-2026-12-17` (step 1 at 2521e88, int c7bd836 merged as cd7177d, first compile d1743bd; round 42, the sigma per station, d69360c, int 4fba2bc merged as a298def; round 42b, the opening at a start time, e65b66b; round 43 merged as 468b029; the re-coupling edges ca7ebd6, engine m1218spr; the plant's return time 943734e and the pull d3f5a6b, for round 44; the earthquake response, branch `net/earthquake-response-2026-12-18` at a51387b, engine m1218r46, merged into round 47 at 305cdc6), worktree `D:/GnssProcessorSupport/worktrees/station_position`. The coordinates: branch `cfg/coords-2024-igs-2026-12-17` at adc2972, merged into int as 4bb9ef5.
- **run dirs:** `D:/GnssProcessorSupport/runs_t7/` (test 7), `D:/GnssProcessorSupport/runs_spp/` (round 41's simulator tests and the opened cases of rounds 42 and 42b), `D:/GnssProcessorSupport/runs_spc146/` (2026 day 146), `D:/GnssProcessorSupport/runs_rq/` (the regional earthquake and its responses RQ5 to RQ7), `D:/GnssProcessorSupport/runs_spr/` (the proofs of the re-coupling edge).
- **source:** the design `D:/GnssProcessorSupport/gates/station_position_2026-12-17/POSITION_PRIOR_SPEC.md` (sections 1 to 11); test 7's record `.../t7/RECORD.md`; round 41's build record `.../r41/ENGINE_m1217r41.json` and tests `.../ROUND41_TESTS.md`; the pinned baseline of the same planted errors, round22-prep's `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/sfp/SFP_RESULTS.md`; rounds 42 and 42b in the same gate folder: `ROUND42_OPEN.md`, `DESK_B_TRIGGER.md`, `ROUND42_DAY146.md`, `ROUND42B_ORACLE.md`, `ROUND42B_DESK.md`, `ADOPTION_EDGE_NOTES.md`, `RQ_EARTHQUAKE.md`, `spr/SPR_PROOFS.md`, `RQ5_RESPONSES.md`, `EARTHQUAKE_RESPONSE_SPEC.md`; round 46 in `D:/GnssProcessorSupport/gates/earthquake_r46/` (`R46_PROOFS.md`).

**Outcome.** Open; the prior armed 2026-12-21 and the earthquake response 2026-12-22 (card SPC2, section 15) in the GPS and Galileo reference files. The re-coupling edge is built (section 14) and its proofs read as forecast (section 16): a station with a wrong coordinate, taken out and adopted, is born again about its new coordinate with no wrong hold after its return and its users as with no fault, and a return from a gap enters at most at its birth sigma. A station that keeps moving after its adoption is not followed by the tight prior; the managing session's ruling is that the prior's pull names it, and the pull is built for the verdict to read. Step 1 is byte-identical when off, and with every coordinate right a 1 mm prior costs nothing. A station opened from the first epoch learns its error on the simulator, but on day 146 one locked a wrong position at its first holds, and an adoption can take an antenna misfit for a height (LCK4). A regional earthquake opened three minutes after the move is not learned (section 13); its responses are in section 15 and their results follow. The earthquake response (section 17) opens the simulator's earthquake with nothing listed by hand, 0 wrong integers and all 19 opened stations within the bar, and is silent on quiet data; on day 146 a station opened one epoch late keeps its move in its restarted arcs, and route C's restarted stations end outside the bar (round 46b).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What step 1 builds

| part | what it is |
|---|---|
| the state | each station's offset from its published coordinate in east, north and up, three local columns of the station's whitened block, carried from epoch to epoch (the wet delay's in-block route) |
| the birth | rows at 0 with weights 1/sigma_h^2, 1/sigma_h^2, 1/sigma_u^2; sigma_u 0 keeps up pinned |
| the time link | a random walk q_h, q_u (m^2/s) added on each diagonal; 0 is a static unknown |
| the frame | `rate_nnt`: at each harvest the mean change over the stations of the previous harvest is removed, so the set's mean stays at the published mean; `none` leaves the common mode free |
| the rows | the rows' ECEF partials rotated to east, north and up at the published coordinate |
| the record | the run-end row of `kNetworkRunEndReports` (rows folded, offsets over 1, 2 and 5 cm by axis, the largest, the frame condition's removed mean) and the trace `network_station_position.csv` |

With the switch off the three slots stay pinned and nothing is written: the 44 runs of record and the simulator's control equal those of the engine without it, but for one run-end line that lists the declared field `station.pos` (empty).

## 2. What step 1 does not do

- No response to a jump of a station's position. A carried offset at a millimetre is stiff, so a step is a time-linked event (standing invariant 1): the verdict's responses for the position ("open", step 3) and the innovation test (spec case 10) are not built. A field run with the switch on waits for that test.
- No birth sigma per station. Every station has the same sigmas.
- No snapshot record. The field is cold-started on a resume.

## 3. Test 7: the 2024 file with the nine coordinates corrected, on the pin (2026-12-17)

On the author's "Yes, this once" (2026-12-17, about 19:35): days 129, 130 and 132 of 2024, 6 h each, engine m1217r39, the 2024 reference file as held against a copy with the nine stations over 2 cm (3D) replaced by the mean of the IGS daily combined solutions of 2024 days 128 to 132. Day 132 has seven of the nine (MAC100AUS and LCK400IND have no observation file that day). Record: `t7/RECORD.md`.

| Day | held share, as held | corrected | change (points) | contradicted holds, as held | corrected |
|---|---|---|---|---|---|
| 129 | 79.98 % | 86.27 % | +6.29 | 27 | 15 |
| 130 | 72.30 % | 84.62 % | +12.32 | 32 | 10 |
| 132 | 76.05 % | 80.35 % | +4.30 | 23 | 10 |

- The contradicted holds named in the baseline at GCGO00USA, PARK00AUS and SOLO00SLB are not made with the corrected coordinates: each link is held instead for 2.6 to 3.9 hours, not contradicted. Those at SGOC00LKA and KOKV00USA, whose own coordinates are right, are made later and not contradicted (the forecast said they stay: wrong). Likely through the satellite levels they share with the corrected stations.
- The built-in user (WTZZ00DEU): on day 130 its first lasting hold 18.5 minutes earlier and hour 2 from 11.6 to 1.5 cm. Hours 3 to 6 within 3 mm on every day. One receiver, not a grade.
- The congruence screen read a small part of each error along its largest axis (GCGO00USA north 3.7 to 5.2 mm of 50.8). With nine stations wrong at once it could not have named them by size.

The author's answer (2026-12-17, 22:00, relayed by the managing session) to "Replace the nine stale coordinates in the 2024 reference file?": "Yes, replace them". Commit adc2972 changes the field reference file's pin (`golden_manifest.json`, goldens[3]) and the two files generated from it, `golden_field_refound.json` and `golden_field_gps_refound.json`, in the 27 numbers of the nine coordinates and their header lines only. Every other generated file is unchanged, the frozen lineages and the BeiDou lineage by standing rule. The 57 coordinates of the generated file equal those of the corrected run of day 129. The run of record on these days is not repeated (the author's "this once").

## 4. Round 41: the engine (2026-12-17)

Engine `gnss_processor_m1217r41.exe`, commit d1743bd (int c7bd836 merged), sha256[:16] f9991cd00482a005. Debug: the new and changed cases 123 of 123 (the station position cases 28 in 8 suites, spec cases 1 to 6 and 8), every network suite 2,995 cases with 0 failed, the whole suite 6,733 cases, 6,626 passed, 107 skipped, 0 failed, the simulator self-test 99 of 99. With the switch off: the 44 runs of record equal to engine m1217sv1c (read by round22-prep, 4,533,791 log lines, one run-end line of declared fields added), and the simulator control equal to round22-prep's control (the products file equal to the byte). Record: `r41/ENGINE_m1217r41.json`.

## 5. Round 41: tests 1 and 3 on the simulator (2026-12-17)

Copies of round22-prep's simulator cases (60 stations, two systems, 6 h from 00:31, 22 user rows plus the built-in user): the same planted errors (held less truth, by the injector's station step at the first epoch), only the prior's keys and the product paths changed. Users GS start at 03:00 (3 h), GL at 01:31 (5 h), the built-in user at 00:31. Graded by round22-prep's reader, hours 2 to 6. Q 0 and the rate condition in every case. Record: `ROUND41_TESTS.md`.

**Test 1, every coordinate right** (bar: equal to the pin within the neutral spread, first holds within 1 minute, 0 WRONG, held share within 0.5 point):

| | control | 1 and 2 mm | 3 and 6 mm | 10 and 20 mm |
|---|---|---|---|---|
| users WRONG free of frames, network integers different, truth audit WRONG | 0 | 0 | 0 | 0 |
| first lasting hold, median of 23 (min) | 25.5 | 25.5 | 25.5 | 25.5 |
| users later than the control by over 1 minute | | 0 | 2 (3.5, 2.0) | 5 (up to 16) |
| built-in user's first lasting hold (min) | 82.0 | 83.0 | 84.0 | 98.0 |
| settled 3D change per user, median (mm) | | -0.1 | +0.1 | +0.0 |
| network held share | 0.907 | 0.907 | 0.905 | 0.894 |
| learned offset at hour 6, rms east, north, up (mm) | | 0.5, 0.5, 0.4 | 0.9, 1.0, 2.3 | 1.3, 1.3, 5.3 |

Only 1 and 2 mm meets the bar. With the coordinates right the offsets wander 0.7 to 1.4 stated sigmas horizontally.

**Test 3, every station a little wrong, each with an honest prior** (bar: users equal or better than the pinned row, 0 WRONG):

| | control | 1, 1, 2 cm rms pinned | prior 1 and 2 cm | 2, 2, 4 cm rms pinned | prior 2 and 4 cm |
|---|---|---|---|---|---|
| users WRONG free of frames | 0 | 0 | 0 | 0 | 0 |
| users that never hold | 0 | 0 | 0 | 14 of 23 | 0 |
| first lasting hold, median: GS, GL, built-in (min) | 21.5, 26.5, 82.0 | 21.5, 29.5, 93.5 | 21.5, 31.5, 99.5 | never | 21.5, 48.5, 153.5 |
| settled 3D, median of 23 (cm) | 1.89 | 2.06 | 1.99 | 3.61 | 1.91 |
| network links with integers different, free of frames | | 0 | 0 | 52, plus 31 not attributable | 0 |
| truth audit, decisions WRONG | 0 | 0 | 0 | 186 | 0 |
| network held share | 0.907 | 0.879 | 0.890 | 0.656 | 0.797 |
| learned against planted at hour 6: slope east, north, up | | | 0.97, 0.96, 0.91 | | 0.98, 0.97, 0.96 |
| learned less planted at hour 6, rms east, north, up (mm) | | | 2.5, 2.5, 6.1 | | 4.2, 4.7, 6.7 |

Both rows meet the bar. What the cost is made of: users that start after the offsets have settled (GS, from 03:00) lose nothing in any case. Users that start while the offsets move pay in time: in the half hours from 01:01 to 03:01 the built-in user's phase-bias resets rise with the stated sigma and the planted error (1,466 in the control, 4,396 with 2 and 4 cm), and from 03:01 they equal the control's in every case (shown). Likely: the satellite phase biases move as the network learns the offsets, and a user takes each move for a discontinuity. About a fifth of the planted horizontal error is not learned by hour 6, and the stated sigma does not cover it (2.5 to 4.5 times it, against 1.3 to 1.4 with the coordinates right). Where it goes is not known.

## 6. Results, 2026-12-17 23:29: the jump (round 41)

Ordered by the managing session before any run on observed data with the switch on (standing invariant 1: a stiff carried quantity needs a tested response to a jump). Three faults of the station-fault study at sigma_h 3 mm and sigma_u 6 mm (the setting ordered for the next run on 2026 day 146), q 0, the rate condition, each a copy of the pinned run of record with only the prior's keys, the verdict's switch and the paths changed: e7 at the leaf S48 and e8 at the root S13 (shaken 3 minutes from 02:00, then 20 cm east and 5 cm down), each with `network.station_verdict` off and on; e6 at S48 (a drift of 1 cm an hour east). 115 runs, every exit 0, in `runs_spp`; read by `spp/spj_grade.py` against the pin without a response (SF), the pin with the verdict (SV) and the station out from 02:03:30 (Q1, Q3).

| | SF e7 | Q1 | SV e7 | prior e7 | prior and verdict e7 | SF e8 | Q3 | SV e8 | prior e8 | prior and verdict e8 |
|---|---|---|---|---|---|---|---|---|---|---|
| truth audit, held link-epochs WRONG | 6,216 at 28 stations | 0 | 0 | 1,560 at S48 only | 0 | 57,454 | 0 | 0 | 58,268 | 0 |
| network held share, from 02:00 | 0.901 | 0.910 | 0.910 | 0.902 | 0.910 | 0.902 | 0.910 | 0.909 | 0.903 | 0.909 |
| users WRONG free of frames | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| users' settled 3D, median of 23 (cm) | 1.95 | 1.90 | 1.89 | 2.07 | 1.89 | 1.99 | 1.92 | 1.92 | 1.92 | 1.94 |
| learned offset at the station at 06:30, east and up (cm, the move +20 and -5) | | | | +3.47, -2.53 | +1.32, -0.28 | | | | +5.51, -6.85 | +1.27, +4.02 |

- **With the verdict on:** suspect at 02:03:00 and out at 02:06:00 as with the pin. e7 is equal to Q1 (users per user median 0.0 mm). e8 has 0 WRONG and the users 0.3 mm worse than Q3 in median (range -0.6 to +1.2 mm), a narrow miss of the neutral spread. The users later than Q by over a minute (GL s56 +3.5, the built-in user +2.0) are those that test 1 at 3 and 6 mm made later with no fault: the prior's own cost.
- **A finding at the root:** with the verdict on, S13's carried up offset moves from -0.14 to +3.98 cm across the suspect state (02:03:00) and the root's handover (02:03:30), against the antenna's 5 cm drop, its stated sigma unchanged; with the verdict off the same window moves it +0.34 cm. Frozen once out. It did not pass through the rate condition (the other stations differ by 0.04 mm). The response of step 3 would decide this edge.
- **With the verdict off:** at the leaf the prior holds wrong integers at S48 alone (1,560 link-epochs) where the pin holds them at 28 stations (6,216); at the root it is as the pin. The carried position follows 20 cm by 3.5 cm (leaf) and 5.5 cm (root) in 4.5 hours, while S48's stated sigma falls to 1.1 mm: a carried position is no response to a step.
- **The drift (e6):** the offset follows about half of it all run (3.28 of 5.99 cm at the end), as for q 0. The station holds more than with the pin (0.716 against 0.523); the network and the users as the pin.

## 7. Results, 2026-12-17 23:49: one station off from the first epoch (round 41, test 2)

S48 (a leaf) or S05 (a host), 5 or 50 cm east from the first epoch, the pin against the prior at 1 and 2 mm (the setting test 1 passed), q 0, the rate condition, the verdict off. 184 runs, every exit 0, read by round22-prep's reader.

| | S48 5 cm, pin | prior | S48 50 cm, pin | prior | S05 5 cm, pin | prior | S05 50 cm, pin | prior |
|---|---|---|---|---|---|---|---|---|
| learned east at 06:31 (cm, of -5 or -50) | | -1.22 | | -2.71 | | +0.04 | | -0.85 |
| the station's held share (control 0.884, 0.909) | 0.342 | 0.449 | 0.430 | 0.450 | 0.435 | 0.455 | 0.476 | 0.482 |
| network held share (control 0.907) | 0.898 | 0.900 | 0.892 | 0.892 | 0.883 | 0.884 | 0.900 | 0.898 |
| network links with integers different free of frames | 0 | 0 | 5 (+14) | 4 (+15) | 1 | 2 | 7 (+21) | 8 (+21) |
| users WRONG free of frames | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| first lasting hold, median of 23 (min) | 25.5 | 25.5 | 25.5 | 25.5 | 28.5 | 28.5 | 27.0 | 28.0 |
| settled 3D, median of 23 (cm) | 1.92 | 1.90 | 2.48 | 2.45 | 2.13 | 2.12 | 1.96 | 2.15 |

At 1 mm the prior is the pin for one station 5 or 50 cm off: per user within 0.1 mm in median, the station holding up to 11 points more. It does not learn a single station's error of 5 cm or more in 6 hours. The error's own cost, in both: 5 cm at the host makes the three users near it hold 26 to 27 minutes later; 50 cm at the leaf brings 54 minutes over 3 sigma at the users. The users' integers stay right in every case. Whether the verdict names an error of 50 cm present from the first epoch was not run.

## 8. 2026-12-17: the verdict goes with the prior, and step 2 is a station opened on evidence (the managing session, after round 41)

The managing session's reading of sections 6 and 7, recorded as it was given:

- At a step the prior alone is as the pin, and the prior with the verdict equals the verdict (e7, e8). So `network.station_verdict` is on beside the prior on every run on observed data (the ledger row of `network.station_position_prior` says so since this date).
- At a drift (e6) the prior follows, and the users are back at the control.
- Test 2 is the design result: at the sigma that costs nothing (1 and 2 mm) the prior is the pin for one station 5 cm off. At the leaf it learned a quarter of it (12 birth sigmas, a signal), at the host nothing. Test 3 shows that an open prior learns 2 cm to within 4 to 5 mm. Step 2 is therefore a station opened on evidence: a station whose coordinate the data contradict has its prior opened, learns, and closes again by the rejoin rule of the design (section 11.2). For a station whose data are good and whose coordinate is wrong, "open" replaces "out".

Ordered next, each forecast before it runs: (A) the response by hand, test 2's four cases with the one station opened from the first epoch (5 and 10 cm for the 5 cm cases, 50 and 50 cm for the 50 cm cases) and the other 59 at 1 and 2 mm, through a per-station sigma under the same switch; (B) the trigger at the desk on runs that exist (the prior's own pull, the station's share of the ring fix's refusals for fraction, the station's held share): a rule of the verdict's table, the response "open" the prior's; (C) 2026 day 146 with the verdict on beside the prior. A learned coordinate adopted later by the verdict's build 2 re-births that station's offset at 0 about the new coordinate, with a birth sigma no smaller than the station-user's stated one: the same mechanism as the per-station sigma of (A).

## 9. Results, 2026-12-18 01:54: one station opened by hand (round 42, item A) and the trigger at the desk (item B)

**The key.** `network.station_position_sigma_by_station` (round 42, d69360c, merged with int 4fba2bc as a298def; engine
m1218r42, sha256[:16] 6e1b8c9b0583e9d9): a list of `{station, sigma_h_m, sigma_u_m}`, default empty, under the prior's
switch. A listed station is born at its own sigmas and is out of the frame condition's set (its change does not enter
the mean; the mean is still removed from it), as the managing session asked on 2026-12-18 00:16. Whole Debug suite 6,740
cases, 0 failed, 7 of them the new `StationPositionOwnSigma`; simulator self-test 99 of 99. With the list empty the
engine gives round 41's output (t2r48a again: products and 39 traces equal to the byte, the rest timing columns and
paths).

**Item A, on the simulator** (forecast and full tables: `D:/GnssProcessorSupport/gates/station_position_2026-12-17/ROUND42_OPEN.md`;
runs `runs_spp/_rap_SFP_{t2o48a,t2o48b,t2o05a,t2o05b,t1o48,t1o05}_sim_6` with 22 users each). Test 2's four cases again
with the wrong station opened from the first epoch (5 cm / 10 cm for 5 cm, 50 cm / 50 cm for 50 cm), the other 59 at 1
and 2 mm, and two right stations opened at 5 cm / 10 cm (the cost of a false alarm):

| | S48 5 cm | S48 50 cm | S05 5 cm | S05 50 cm | S48 right | S05 right |
|---|---|---|---|---|---|---|
| learned east less planted at 01:31 / 02:31 / 06:31 (cm) | -4.48 / +0.07 / -0.11 | -4.34 / -0.23 / -0.09 | -0.05 / +0.16 / -0.07 | +0.18 / +0.03 / -0.09 | -2.03 / -0.26 / -0.13 | +0.28 / +0.17 / -0.06 |
| up at 06:31 (cm) | -1.53 | -1.56 | +0.15 | +0.09 | -1.48 | +0.17 |
| the station's held share, hours 2 to 6 (t1a 0.885 at S48, 0.909 at S05) | 0.774 | 0.728 | 0.903 | 0.856 | 0.795 | 0.904 |
| test 2's prior alone | 0.449 | 0.450 | 0.455 | 0.482 | | |
| WRONG held link-epochs (test 2's prior alone) | 0 (0) | 0 (6,005) | 0 (160) | 0 (8,622) | 0 | 0 |
| network links different, users WRONG | 0, 0 | 0, 0 | 0, 0 | 0, 0 | 0, 0 | 0, 0 |
| users later than t1a by more than 1 min | none | none | 4 GL, 1.5 to 3.0 | 3 GL, 3.0 to 8.0 | none | 3 GL, 1.5 to 3.0 |
| the other 59 against t1a, largest (mm) | 0.14 | 0.14 | 0.16 | 0.20 | 0.16 | 0.24 |

Opening pays at both stations: every wrong hold of the prior alone is gone, the three GS users at S05 that held 20 to 27
minutes late hold as in t1a, the 53.5 minutes over 3 sigma of the 50 cm leaf are gone, and the other 59 stay within 0.24
mm of t1a (the prior alone pulled them up to 3.9 mm). The price is at the leaf: opened, S48 holds nothing until about
02:00 (in t1a it holds 83 % of its rows in hour 2), and its up settles 1.5 cm high in all three leaf cases, against a
stated 0.69 cm. The GS user at S48 has +1.67 cm of mean up error in the pinned control, so the up is likely one cause in
the simulated data around S48 (not read). At the host the cost is its first hour of holds and a few GL users 1.5 to 8
minutes later. The opened wrong leaf's fraction signal stays over 0.3 for two or three windows after its first hour and
then falls under it, the host's never reaches it, and neither right station's does: in these cases a station opened for
its coordinate would pass the proposed closing test within 30 minutes. Not run: opening at the time a trigger names the
station, and the closing.

**Item B, at the desk** (`.../DESK_B_TRIGGER.md`). On the simulator, the station's rate of ring-fix refusals for
fraction less the stations' median, at 0.3 in one window of 10 minutes read after the station's first hour, names one
station 5 cm off by 01:41 to 01:51 with 0 false alarms in 710 right stations, but misses a drift that the prior follows.
The prior's pull (offset over birth sigma) at 5 for two windows has 0 false alarms in 355 and names every case by 03:11
to 04:51, the drift at 2.7 cm. The held share against the stations' median names the same weak stations in every run.
None of the three sorts a network whose every station is off. On the 2026 networks of record (days 143 to 147 and 153
to 155, every coordinate the IGS mean of the same days), the fraction rule names 7 of 429 station-days with GPS and
Galileo and 28 of 429 with GPS only (without BOR100POL), no station on every day, and 6 of the 7 named station-days have
a hold the post-fit phase contradicts (0.15 of the others): on observed data it names stations whose data or model are
at fault, not their coordinates (likely). BOR100POL is the station named most in every network that has it (4 and 6 of 8
days). The managing session decided the rule (2026-12-18): the fraction signal at 0.3 in one window after a station's
first hour, or the pull at 5 for two windows, in the verdict's table; the response a sequence (opened, then closed when
the signal falls once the position has settled, else out); built only after item A and the false-alarm rate on observed
data.

### Addendum 2026-12-18 02:11: the leaf's up is the leaf's own, not the error

The managing session read section 9 (2026-12-18): the same carried up of about +1.5 cm at S48 appears when the station
is right and opened (t1o48, +1.48 cm at 06:31) as when it is 5 or 50 cm off in east (+1.53 and +1.56 cm). The up is
therefore the leaf's own weak height under an opening of 5 cm / 10 cm, not the planted error, which has no up component.
The GS user at S48 carries +1.67 cm of mean up error in the pinned control, so the cause is likely in the simulated data
around S48 (not read). The fraction signal's coincidence with contradicted holds on observed data (section 9, item B)
goes to the held-link audit (HLA) as a finding of its own. Next on the simulator, before the response is built: the station opened at
the time the rule speaks, at one setting that does not know the error's size, and a jump answered by opening in place of
taking the station out.

## 10. Results, 2026-12-18 04:25: 2026 day 146 on observed data, the verdict on beside the prior (round 42, item C)

Forecast and full tables: `D:/GnssProcessorSupport/gates/station_position_2026-12-17/ROUND42_DAY146.md`; runs
`D:/GnssProcessorSupport/runs_spc146/_rap_SPC_<case>_n146_6`, each a copy of the day 146 network of record
(`runs_rr17/_rap_GE9_n146_6`, GPS and Galileo, 54 stations) with `network.station_verdict` on, engine m1218r42, with the
34 user rows of record and the built-in user. Cases: v (the pin, the control), vp1 (1 mm and 2 mm), vp3 (3 mm and 6
mm), ve8 (the pin with eight coordinate errors of 2024 planted, 2 to 6 cm), ve8p1 (the prior with the eight planted),
ve8p1o (the eight planted and opened from the first epoch at 5 cm and 10 cm).

Against the bar written before the runs ("opening pays on observed data"), ve8p1o is within 1 point of v on held share
(0.99 point lower) and within 5 of its contradicted holds (22 against 21), and the users' median settled change is +0.40
and -0.05 mm. Three users are 4.5 to 11 minutes later, and the eight are within 1 cm at 02:59 at 6 of 8 (PARK00AUS 20
cm, LCK400IND 1.04 cm): the bar is missed by one station and three users. Against ve8, opening wins on every measure:
5.1 points of held share, 22 fewer contradicted holds, 10 links with different integers against 89, 3 later users
against 7.

1. The prior alone (1 mm and 2 mm, or 3 mm and 6 mm) costs the network and the users nothing on day 146.
2. With coordinates wrong by 2 to 6 cm the prior alone is a little better than the pin and learns the errors too slowly
   to repair them in a day.
3. Opening from the first epoch learns six of eight horizontal errors within 1 cm by 02:00, and locks a wrong position
   at a station that holds nothing yet (PARK00AUS). Its up learns poorly (five of eight still 1.6 to 15 cm off at 06:00).
4. A return of a station to the solve widens its carried position to its marginal (WIND00NAM, section 12).
5. The fraction rule names opened stations too (5 of 8 in ve8p1o): a rule that opens on it must not read an opened
   station as a new naming.

## 11. Results, 2026-12-18 05:13: a station opened when the rule speaks, and a jump answered by opening (round 42b)

**The key.** `network.station_position_sigma_by_station` entries take an optional `from_tow` (a second of the GPS
week). Until then the station is carried as every other. At the first epoch at or after it each carried axis's variance
grows once by the station's own sigma squared (the learned offset and its cross terms kept), and the station leaves the
frame set. Commit e65b66b, engine m1218r42b (sha256[:16] edee6020528ab60c); unit suite 6,747 cases, 0 failed, 7 of them
the new `StationPositionOpenFrom`; simulator self-test 99 of 99.

**The runs** (forecast and full tables: `.../ROUND42B_ORACLE.md`; runs `runs_spp/_rap_SFP_{t2t48a,t2t48b,t2t05a,t2t05b,
t1t48,t1t05}_sim_6` and `runs_spp/_rap_SPJO_{e7_s48,e8_s13}_sim_6`, 23 users each). The station opened at 20 cm and 20 cm
at the time the rule of section 9 names it (01:41 at S48, 01:51 and 03:31 at S05), the other 59 at 1 mm and 2 mm; the
same for two right stations (the cost of a false alarm); and the jumps e7 (S48, a leaf) and e8 (S13, the root) of
section 6, the station opened at 02:03 with the prior at 3 mm and 6 mm and the verdict off.

| | S48 5 cm | S48 50 cm | S05 5 cm | S05 50 cm | S48 right | S05 right |
|---|---|---|---|---|---|---|
| WRONG held link-epochs (the prior alone) | 0 (0) | 5,746 (6,005) | 1,757 (160) | 8,472 (8,622) | 0 | 0 |
| learned east less planted at +30 min / 06:31 (cm) | -2.32 / -0.29 | -50.59 / -38.96 | -5.50 / -8.24 | -45.04 / -41.29 | | |
| the station's held share, hours 2 to 6 (the prior alone) | 0.826 (0.447) | 0.343 (0.447) | 0.635 (0.458) | 0.477 (0.485) | 0.883 (t1a 0.885) | 0.911 (t1a 0.911) |
| network links different (the prior alone) | 0 (0) | 3 (4) | 8 (2) | 6 (8) | 0 | 0 |
| users WRONG, users later than t1a by more than 3 min | 0, 0 | 0, 1 | 0, 6 | 0, 3 | 0, 0 | 0, 0 |

| the jump of 20 cm east and 5 cm down, opened at 02:03 | e7 (S48, leaf) | e8 (S13, root) |
|---|---|---|
| learned offset at 02:05 / 06:30 (cm, east, north, up) | +20.38 +0.19 -3.19 / +20.14 -0.20 -3.54 | +20.27 +0.14 -4.58 / +20.11 -0.02 -4.86 |
| WRONG held link-epochs (the prior alone) | 0 (1,560) | 0 (58,268) |
| the station's held share by quarter hour from 02:03 (the prior alone) | 0.81 to 1.00 (0.19 to 0.53) | 0.60 to 1.00 (0.01 to 0.56) |
| users WRONG, settled 3D against the pin with the station out from 02:03:30, median of the 23 differences | 0, +0.02 mm | 0, -0.02 mm |

With the root open the frame condition removes no more than without the opening: per harvest a median of 0.008 mm and
a largest of 0.039 mm, 0 of 713 harvests over 0.1 mm (the prior alone: 0.009 and 0.039 mm). The mean offset of the
other 59 stays between -0.08 and +0.61 mm in every axis.

1. Opening answers a jump. A station that moves keeps right integers. Opened within minutes of the move, it learns the
   move to 0.4 cm horizontal within two minutes at a leaf and at the root, keeps its holds and makes no wrong hold, and
   the users see nothing.
2. Opening does not answer an error carried from the first epoch once holds have been made with it. At 50 cm the wrong
   holds stay and the opening adds up to 12 cm of up error. At 5 cm the leaf learns in about an hour, and the host does
   worse opened than not (8 links different against 2, six users later, three of them as late as with the prior alone).
   Why the host's learned east walks away from the truth is not known (likely the wet delay, which had taken about 2 cm).
3. A right station opened costs nothing measurable at 1 mm and 2 mm: 0 points of held share in the hour after, 0 wrong,
   the others within 0.14 mm, the up wandering at most 1.36 cm and coming back.

## 12. 2026-12-18: the two desk questions, and the re-coupling edge is field-blocking

**PARK00AUS** (ve8p1o, `.../ROUND42B_DESK.md` section 1). The position walked 17 cm while its stated sigma was 46 to
50 mm. One line of sight's code (E33, swinging -2.7 to +57.5 m at a stated 1 m) was solved at full weight on the epochs
the gross row screen declared it and between its releases, the free position took a share, and the first holds (01:45,
22.7 cm off) froze it: the 1.3 mm stated later is the precision of the phase given those integers. The same rows move
the position under 1 mm at 3 mm (vp3), so a re-birth at 3 mm (1 cm up) is safe against this event. The rows were the
same in v (no prior): the screen's behaviour is a defect of the reference network, reported to the screen's owner.
**Open:** whether the station-user's stated sigma stays honest at a station with such a line of sight (it meets the
same rows). Proof 3 of the adoption build (day 146, the eight planted out) has PARK00AUS in it.

**WIND00NAM** (vp1 and vp3, `.../ROUND42B_DESK.md` section 2). One epoch absent (00:19:30) across a re-realization of
the phase root widened every kept state of the station, in v too: the wet delay 7.6 to 171 mm, the Galileo
inter-system bias 173.7 to 605.8 mm, 36 ambiguities re-born; the position 0.97 to 8.44 mm (vp1) and 2.45 to 52.1 mm
(vp3), after which it walked up to 6.5 cm (vp3). No present station widened at the same handover. The line is likely
the coupling carry's marginalization of a term whose shared column was realized again while the row was stashed
(`network/carry/Coupling.cpp`, `dep_var += coeff * coeff * p_prev`); not counted per station. The widening of the
other kept states is a defect of the reference network, reported to the coupling carry's owner.

**Rulings of the managing session (2026-12-18).**

- 04:25: the prior tight (1 to 3 mm) at every station. A station named by the verdict's rules goes out, the station-user
  learns its position, and it is adopted or returned. At an adoption or a return the prior is re-born at 0 about the
  coordinate it comes back at, with the station-user's stated sigma (3 mm, 1 cm up), cold, out of the frame set until
  the rejoin rule.
- About 05:00, after e7 and e8 by opening: the 04:25 ruling stands for a standing error and a data fault. For a jump
  caught at the suspect edge, opening is the better response.
- After section 11: **the re-birth serves every return of a station to the solve**, a data gap like WIND00NAM's
  included, not only a return from the verdict. The position comes back at the coordinate it had (held plus learned),
  at a sigma no wider than its birth sigma, as a fresh row that no marginalization touches. The position is a property
  of the station and does not depend on which column is the phase root. Unit case: WIND00NAM's event (one epoch absent
  across a root handover), after which the carried position sigma is at most the birth sigma.

**Field-blocking (standing invariant 3).** This re-coupling edge (standing invariant 7) is not built. Until it is,
`network.station_position_prior` is not field-runnable: on observed data a station absent for one epoch across a
re-realization returns with its position at its marginal variance and walks (WIND00NAM above, and the same in v for the
states that are not the prior's). It is built with the adoption edge, after the verdict's round 43 merges: the hook at
the adoption (`network/qc/StationReturn.cpp`) and at every return edge, not in `moveStationHeldCoordinate`
(`network/driver/RunTypes.hpp`), whose other caller, the injector's `station_step` (`network/carry/Inject.cpp`), must
re-birth nothing (a unit case). Its proofs, each forecast first: the jump at the leaf with the prior and the return
(no wrong hold); test 2's four cases taken out at the rule's time with the prior on; day 146 with the eight planted
taken out at the times of the pull.

**Next, ordered before the build** (forecast and runs: `.../RQ_EARTHQUAKE.md`, `D:/GnssProcessorSupport/runs_rq`): a
regional earthquake on the simulator, the 20 stations nearest one point moved at 02:00 (50 cm to 2 cm, away from the
point, with subsidence), answered by the pin, the verdict, and the prior at 1 mm and 2 mm with the 20 (or all 60)
opened at 02:03 or 02:20.

### Addendum 2026-12-18 06:10 to section 11: the jumps were opened on the epoch of their step

The jumps e7 and e8 are planted as six shakes within 5 cm from 02:00:00 to 02:02:30 and a step of -23 cm east and +7
cm up in the held coordinate at 02:03:00, which makes the 20 cm (`network_events.csv`, station_step rows). The station
was opened at 02:03:00, the epoch of that step, so the prior never carried the step for one epoch. Section 11's
results stand as read, but they show an opening on the step's own epoch, not "within minutes of the move" (its
conclusion 1). The verdict acts from the epoch after the one it names. Section 13 shows an opening three minutes after
the move.

## 13. Results, 2026-12-18 06:05: a regional earthquake on the simulator (RQ0 to RQ4)

Forecast and full tables: `D:/GnssProcessorSupport/gates/station_position_2026-12-17/RQ_EARTHQUAKE.md`; runs
`D:/GnssProcessorSupport/runs_rq/_rap_RQ_RQ{0..4}_sim_6` with 22 users each (engine m1218r42b). At 02:00:00 the 20
network stations nearest one point (35 N, 20 W) move at once, 50 cm at the nearest (S48) to 2 cm at the twentieth,
away from the point, with an up of -0.3 times the horizontal (`network.inject` station_step, one epoch). RQ0 the pin;
RQ1 the pin with the verdict (build 1); RQ2 the prior at 1 mm and 2 mm with the 20 opened at 20 cm and 20 cm from
02:03:00; RQ3 the same from 02:20:00; RQ4 all 60 opened from 02:03:00. The users inside are those at four moved sites
and SZZ (11 users), outside those at six still sites (12).

| | RQ0 pin | RQ1 verdict | RQ2 20 open 02:03 | RQ3 20 open 02:20 | RQ4 60 open 02:03 |
|---|---|---|---|---|---|
| WRONG held link-epochs (ctl and t1a 0) | 21,420 | 13,879 | 8,135 | 11,696 | 7,879 |
| network held share, 03:00 to 06:31 (t1a 0.910) | 0.803 | 0.802 | 0.871 | 0.845 | 0.871 |
| the moved 20 within 1 cm horizontal at any time read | | | 0 | 0 | 0 |
| the largest moved station's error at 06:30, horizontal (cm) | | | 31.0 | 43.4 | 31.2 |
| users WRONG (free of frames) | 0 | 0 | 0 | 0 | 0 |
| inside: settled 3D median (ctl 2.15 cm) | 7.78 | 7.12 | 6.40 | 5.79 | 6.64 |
| inside: users that never hold | 6 | 3 | 0 | 3 | 0 |
| inside: the 5 GS users' first lasting hold, median (ctl 21.5 min) | never | never | 144.5 | never | 145.0 |
| outside: settled 3D median (ctl 1.64 cm) | 1.64 | 1.61 | 1.66 | 1.65 | 1.74 |

1. The earthquake breaks the region's users in every posture run, and the users outside are untouched. No user holds a
   wrong integer.
2. The verdict of build 1 names one station (S48, SUSPECT 02:00:00, OUT 02:01:00) and leaves the 19 others in.
3. Opened three minutes after the move, the 20 (or all 60) do not learn their moves and state 0.9 to 1.4 mm while
   wrong by up to 31 cm. Between the move and the opening the tight prior carried it for six epochs: at the moved
   stations 64 block outliers at 02:01:00 and 34 ring-fix releases at 02:02:00 (t1a: 17 and 13 over 15 minutes), so the
   holds were gone before the opening (shown) and the error shared out to other states (likely, not read).
4. Rule F's two signals name the region within one minute. RAIM's station attribution names 13 of the 20 at 02:00:00
   itself. At 02:01:00 the congruence screen estimates a coordinate offset at 17 of the 20 (and one still station), every
   one within 45 degrees of the true error, correlation 0.99, 58 % of its size. Attribution to one station is the wrong
   question in an earthquake. The screen already gives each station's error and direction.
5. Not known: whether an opening on the move's own epoch, or the next one, learns 20 moves at once, and whether e7
   opened one epoch after its step still learns.

## 14. 2026-12-18: the re-coupling edges built (the return from a gap, the re-birth at the verdict's return)

Commit ca7ebd6 on `net/station-position-2026-12-17` (on int 05a0c23, merged as 468b029). Engine
`gnss_processor_m1218spr.exe`, sha256[:16] 6ae0fa8016f68568, built 07:06 through one ticket of the run gate (Debug
06:29 to 06:46, cases to 06:57, Release to 07:06). Every key stays off: with `network.station_position_prior` off every
new path returns at once.

| edge | what is built |
|---|---|
| the return from a gap | a carried axis whose carry missed the network's last harvest of a position (`stationPositionReturning`, the test the frame set uses) is not put into the station's block, where the coupling rows' marginalization reaches it. It enters as the backstop row at the offset it had, at the variance min(carried plus the random walk of the gap, birth sigma squared). The harvest counts the return per station and the largest ratio of carried to birth sigma (event `pos_gap_return` under `network.trace_topology`) |
| the re-birth | the verdict's record keeps `return_sigma_enu`, the station-user's stated sigma at its settle, written at the adoption (`sta_adopted`) and at the return at the held coordinate (`sta_returned`). At the cold entry of the returned station (`networkStationVerdictColdReturn`), `networkStationPositionRebirth` drops the three entries and sets the birth sigma to that sigma: the offset is born again at 0 about the coordinate the station comes back at (event `sta_pos_reborn`) |
| the frame set | a station born again stays out of the frame set to the end of the run. A return from a gap is out of the mean at its return harvest only |
| not built | the rejoin rule (specification section 11.2) |
| the record | run-end lines for the returns from a gap and for the re-births |

The hook is at the cold entry of a returned station and in the position's own row step, never in
`moveStationHeldCoordinate`: the injector's `station_step` moves the held coordinate and re-births nothing.

Unit cases (`tests/network/test_network_station_position_return.cpp`, suites StationPositionReturn and
StationPositionRebirth, nine): the return test is the frame set's; an axis back from a gap is not put into the block;
the return row keeps the offset at most at the birth sigma; one epoch absent across a re-realization (WIND00NAM's event
of 2026 day 146: a coupling term of 1e4, the east variance widened 100 times) returns at most at the birth sigma with
the value kept; the birth sigma follows the record; an injected `station_step` re-births nothing; the cold entry of a
returned station re-births it out of the frame set (an adopted and a held return, a third station untouched); a re-born
station's change moves the others not at all; nothing with the prior off. Debug: the nine and the changed suites, 122
cases in 34 suites, all passed; every suite of `tests/network`, 3,050 cases, 3,005 passed, 45 skipped, 0 failed. The
whole suite ran beside the Release (its count in `.../spr/ENGINE_m1218spr.json`).

Checks before the commit: `nom_epoch_lint` PASS (V12: 127 writers, 127 rows), `nom_n4_verify --whole` PASS,
`gen_config_dump.py --check` current.

**Field-blocking (section 12).** The edge is built. `network.station_position_prior` stays not field-runnable until
its proofs read (`.../spr/SPR_PROOFS.md`, forecast written 06:33 before any run; runs `D:/GnssProcessorSupport/runs_spr`,
started 07:07): M3 with the prior (the jump at the leaf, then a drift of 2 cm an hour); test 2's four cases taken out
when the fraction rule names the station; day 146 with the eight planted taken out at the pull times; day 146 vp1 and
vp3 again (WIND00NAM's return).

**Open for the managing session.** (1) A return from a gap keeps its place in the frame set (as built: out of the mean
at its return harvest, back at the next). (2) The length that counts as a return: any missed harvest (as built). (3) The
rejoin rule: a re-born station stays out of the frame set to the end of the run. (4) The re-birth sigma is the
station-user's stated sigma, which may be under the birth sigma of the other stations (1 mm).

## 15. 2026-12-18: the earthquake's responses ordered (RQ5 to RQ7), and the plant's return time written

**The order (the managing session, after section 13).** Four responses to the regional earthquake, forecast first, on
the engine of section 14 (`.../RQ5_RESPONSES.md`, runs `D:/GnssProcessorSupport/runs_rq/_rap_RQ_<case>_sim_6`, started
07:07). Each is a copy of RQ2 (the prior at 1 mm and 2 mm) with only its keys changed. The station lists are RQ2's own
signals: RAIM's station attribution at 02:00:00 names 13 of the 20; the congruence screen at 02:01:00 names 18 of the 20
and one still station, S41 (on the pin 17 and S41); S24 and S38 are named by neither.

| case | the response |
|---|---|
| RQ2s | RQ2 again, paths only: the control on the same engine |
| RQ5 | the 20 opened at 0.20 m at 02:00:00, the move's own epoch |
| RQ5b | RAIM's 13 opened at 02:00:00, the screen's 6 more (S41 among them) at 02:01:00, S24 and S38 never |
| RQ6a | RQ2's opening at 02:03:00 and an outage of every satellite at the 20 for that one epoch, the phase flagged on return: the holds and floats are lost, the wet delay and the receiver biases kept |
| RQ6b | the 20 out at 02:03:00 and back one epoch later through the verdict's cold return (every carried state dropped), the position born again at 0.20 m: waits for the next build |
| RQ7 | the verdict and its return on, the screen's 19 planted out at 02:01:00: what is built |

No key gave RQ6 as ordered: the cold entry of `network.station_entry_cold` acts only on a station that had data and was
refused, not on a data gap, and the verdict lets a station back only after its station-user settles. The managing
session chose both routes (06:47): RQ6a at once, and the facility below for RQ6b, in the next build.

**The plant's return time** (commit 943734e, not yet built). `network.station_verdict_plant` takes "STATION@tow" as
before, or "STATION@out@back": out from the epoch after the first time, and at the second back at the held coordinate
without a station-user, cold (the verdict's cold return drops every carried state the next epoch), the position prior
born again at the station's own birth sigma (its `network.station_position_sigma_by_station` entry when open, else the
network's). Event `sta_back`, counter `sv_planted_backs`, a run-end line when any. The loader refuses a return time not
after the out time, and one without `network.station_verdict_return`. It is the operator's command to take a station
out and bring it back at a stated time (the ledger row says so), not a test hook. Unit cases:
`tests/network/test_network_station_verdict_back.cpp` (suite StationVerdictBack, four: the key's two forms and its
refusals; the out edge keeps the time and the return clears it; at the time the station is back cold at its own birth
sigma, counted once, its carried states dropped and its position re-born the next epoch; a plant without a time is not
brought back). Checks: `nom_epoch_lint` PASS, `nom_n4_verify --whole` PASS, `gen_config_dump.py --check` current,
`make_golden_config.py --verify` PASS, the ledger view re-rendered.

## 16. Results, 2026-12-18 08:05: the proofs of the re-coupling edge

Engine m1218spr (section 14), runs `D:/GnssProcessorSupport/runs_spr`, every run exit 0. The record:
`D:/GnssProcessorSupport/gates/station_position_2026-12-17/spr/SPR_PROOFS.md` (forecast 06:33, results below it). The
control (t1a again) equals t1a of record byte for byte in its products, its position trace and its ring fix trace.

| proof | the forecast | wrong held link-epochs (record) | users: wrong, first lasting hold and settled medians (record) |
|---|---|---|---|
| 1, M3 with the prior | met, the bar missed late (first wrong hold 09:11:30) | 209, all at S48 (1,055) | 0, 25.5 min, 1.90 cm (t1a 25.5, 1.88) |
| 2, S48 5 cm | met | 0 (0) | 0, 25.5 min, 1.87 cm (25.5, 1.90) |
| 2, S48 50 cm | met | 132: 129 before the out edge, 3 at it (6,005) | 0, 25.5 min, 1.87 cm (25.5, 2.45) |
| 2, S05 5 cm | met | 0 (160) | 0, 26.0 min, 1.88 cm (28.5, 2.12) |
| 2, S05 50 cm | met | 5,142: 5,123 before the out edge, 19 at it (8,622) | 0, 28.0 min, 1.90 cm (28.0, 2.15) |
| 3, day 146 | met but for two settle times and LCK4's up | contradicted 29 (37) | settled -0.15 and -0.20 mm, POHN +15 mm in GPS |
| 4, day 146 vp1, vp3 | met | contradicted 17 and 19 (17 and 19) | not run |

- Proof 1 (S48 out 02:06:00, adopted 04:01:30 at +22.36 cm, re-born 04:02:00 at 2.2, 2.3 and 10 mm). With q 0 the
  re-born offset follows the continuing drift at about 40 % of its rate. The stated east sigma falls to 0.88 mm while
  the error grows to 9.45 cm at 10:30. The managing session's ruling: no rate test in the settle test and no process
  noise for a re-born station; the prior's pull names such a station. It passes 5 at 04:55:30 and names S48 at 05:00:30
  by two readings, 2.2 cm off, four hours before the first wrong hold.
- Proof 2. Each station settles 120 to 132 minutes after its out edge and is adopted within 0.36 cm in the horizontal
  (the up -1.13 to +1.40 cm), with no wrong hold after any return. The 50 cm cases keep the record's wrong holds up to the
  out edge plus those of the out edge's own epoch (3 and 19).
- Proof 3 (day 146, the eight out at the pull times). Seven adopted, URUM not settled by 06:00, six within 1 cm in the
  horizontal. LCK4 is adopted 6.68 cm low: an adoption can take an antenna misfit for a height (LCK4's offset is in the
  up only, with an elevation pattern of about 3 mm on every satellite repeating on 8 days). Held share hours 3 to 6
  85.50 % against 84.32 %. POHN00FSM is 15 mm worse in GPS; its third-nearest station, SOLO00SLB (1,817 km), is one of
  the eight (the cause likely and not shown: no run takes SOLO out alone).
- Proof 4 (WIND00NAM's one-epoch gap at 00:20 on day 146). The return enters at most at the birth sigma (east, north,
  up: vp1 0.97, 0.96, 2.00 mm, vp3 2.45, 2.26, 5.90 mm, against 4 to 55 mm in the record). WIND's offset moves at most
  0.51 mm, every other station's at most 0.34 mm, held share and contradicted holds equal.

**The field-blocking item of section 12** is met by these proofs. Whether `network.station_position_prior` is
field-runnable is the managing session's call; arming is the author's.

**The pull** (commit d3f5a6b, after 943734e, in no engine yet). `stationPositionPull` and `stationPositionPullOf`
(`include/network/carry/StationPositionPrior.hpp`): the carried offset over the station's own birth sigma, in the frame,
over the estimated axes; readable when every estimated axis was harvested at the last harvest and the station is not in
an opening (its rejoin period); a re-born station readable and out of the frame set; the seconds since the birth. The
time is the run's continuous GPS seconds. Measure only: the verdict's rule beside rule K is its owner's. Debug: 96 cases
in 31 suites pass, among them StationPositionPull (6) and StationVerdictBack (4); `nom_epoch_lint`,
`nom_n4_verify --whole` and `gen_config_dump.py --check` pass. It goes with round 44, with the plant's return time.

**The round of the re-coupling edge** (the managing session's merge package): ca7ebd6 and this card's text, on int
05a0c23; the whole Debug suite 6,789 cases in 1,000 suites, 6,682 passed, 107 skipped, 0 failed;
`gnss_simulator_selftest` 99 of 99; engine m1218spr (sha256[:16] 6ae0fa8016f68568); the equality with every key off
against m1218r43 read by round22-prep.

## 17. Results, 2026-12-18 17:55: the earthquake response built and proven (round 46)

**What is built** (branch `net/earthquake-response-2026-12-18`, 4a81ef4 to a51387b, merged into round 47 at 305cdc6;
design `D:/GnssProcessorSupport/gates/station_position_2026-12-17/EARTHQUAKE_RESPONSE_SPEC.md`, sections 1 to 22).
The key `network.station_open_response` (default off) with `station_open_group_min` 3,
`station_open_prominence_bar` 10, `station_open_screen_bar` 10, `station_open_route_b_epochs` 3,
`station_open_sigma_h_m` and `station_open_sigma_u_m` 0.20 and `station_open_frame_floor` 0.5, each with its ledger row.
A group of three or more stations that moved together is opened under the position prior, with nothing listed by hand:

- Route A, at the move's epoch: three or more stations at RAIM's station prominence of 10 are opened and the epoch is
  solved again. Integers kept.
- Route B, at route A's epoch and the next two: the congruence screen in full, any further station at its statistic of
  10 opened from the next epoch. Integers kept.
- Route C, at a later regular sweep: three or more stations at 10 with the horizontal offset over 2 cm are opened from
  the next epoch and every arc of theirs enters PASS A's free-epoch latch (cause station_open). Any other station at 10
  in that sweep is opened with them, its integers kept. What it gives up: a regional move that is up only, under 2 cm
  across, never makes a late group. A sudden one is route A's at its epoch, a slow one the pull's.
- Guards: a station in its first 600 s neither counts nor opens, half of the frame's stations stay in it, an open
  station is not opened again, an opening lasts 2 hours at most. An opened station rejoins the frame when its estimate
  stays within its sigma at 6 window ends of 5 minutes in a row. The verdict's out edges on an opened station are
  withheld and counted (the shield). Rule F's suspect state and its bar on the chain's roles go on. A plant through a
  shield takes the station out and closes the opening. Every clock is in continuous seconds.
- The opening across a warm restart: the position record is ColdStart, so a restart drops an opening still in force
  (round 48, with the position state). Field-blocking for a restarted service, field-inert for the six-hour runs.

**Quiet data at the desk** (`gates/earthquake_r46/DESK_FLOORS_r46.md`): route C's group under its final rule 0 in 24
day-postures of the eight quiet days (the third largest offset at most 0.54 of the 2 cm floor). Route A: no epoch with
three stations at 10 in 16 day-runs, two at once at 6 epochs, so three at once will occur now and then on quiet data.

**The engine and its checks.** m1218r46 (sha256[:16] 1d3bb76da8a448d5) from a51387b. With every new key off it equals
m1218r44c on 44 runs, 4,533,793 log lines compared, 0 differ. The Debug suite 6,870 cases in 1,025 suites, 6,763
passed, 107 skipped, 0 failed; `gnss_simulator_selftest` 99 of 99.

**The proofs** (record `D:/GnssProcessorSupport/gates/earthquake_r46/R46_PROOFS.md`, forecasts 14:35 to 15:41, results
17:55; runs `D:/GnssProcessorSupport/runs_rq`, every one exit 0; integers by the simulator's truth audit and, on day
146, free of frames against D146r):

| proof | wrong held link-epochs | opened stations within 1 cm and 2 cm at the end | users inside, settled (cm) |
|---|---|---|---|
| the earthquake, R46a and R46v (bar RQ9a: 0, 18 of 19, 2.49) | 0, users 0 of 93,102 | 19 of 19, no still one | 2.22 |
| at 0.35, R46p35 (nothing opened: 1,456 and 5.40) | 0 | 0 of 6 (route C) | 3.21 |
| at 0.25, R46p25 (nothing opened: 1,192 and 4.44) | 0 | 3 of 6, S43 kept 0.93 and 1.80 cm | 2.57 |
| three still stations planted open, R46cf | 0 (control 0) | not moved: up to 3.2 cm up while open | 2.12 (control 2.14) |
| day 146, R46dv (D146o by hand 0, D146n 1,622) | 774 at LEIJ00DEU | 7 of 8, LEIJ 15.7 cm off | median change +0.01 |

One station jumping (e7, e8), the control and day 146 without the move: no event of the response, products and traces
equal to the key off, the only differences the key's log lines and one manifest row naming the latch cause. A false
route A costs no wrong integer and at most 0.06 cm at any user (R46cf). The three misses: route B opens LEIJ from the
epoch after the move, when the slip test has restarted 20 of its 32 arcs at the move and they have taken it in.
Route C's restarted stations end outside the bar (5 of 12 openings closed by the limit unsettled, the settled ones
taken out by the pull after the shield's hour and adopted). The shield withheld 23 and 24 outs (forecast 0 to 10) and
kept LEIJ in from 03:50 to 05:50.

**The managing session's ruling** (after these results): round 46 accepted for the integration branch, default off,
no arming asked. Round 46b: at an opening by any route, the station's arcs born at or after the event's epoch are born
again at the opening's epoch and its holds fixed since that epoch released (older arcs keep their integers), route C
built in both forms (`restart`, `since_event`) for the data to pick, the shield one hour from the opening's start, the
2-hour limit kept.

## 2026-12-21: continued in card SPC2

Round 46b and after (arcs born since the event, route C's form, the shield's hour, the proofs with the data moved, the
desk reading of the slip test's step and the fourth route ruled in principle) continue in card
[SPC2](SPC2-EARTHQUAKE-RESPONSE-46B.md), as this file approaches the 60 KB bar.

## 2026-12-21, 19:30: the prior armed in the GPS and Galileo reference files

`network.station_position_prior` true, `network.station_position_sigma_h_m` 0.001 and `network.station_position_sigma_u_m` 0.002, with the
station verdict's keys as one group; unset in the GPS-only files. By the author's words, "Yes, arm list A" (2026-12-21, 19:17, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/arming_A_1221/FOR_THE_AUTHOR_ARMING_A.md`. The group, its proofs
and what is left to do: card [SVD](../raim-qc/SVD-STATION-VERDICT.md), last heading. Of this card's own evidence: with every coordinate right a
prior of 1 and 2 mm costs nothing (round 41), and with the verdict the eight 2026 days move by 0.0 mm at the median of 256 receiver starts.
