# SPC: the stochastic constraint on the station positions: each station's east, north and up carried under a prior

**STATUS**

- **id:** SPC
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the author's order of that day (after the station verdict: "the tight stochastic constraint on the station positions"). Step 1 carries each station's east, north and up offset from its published coordinate in the station's block, born at 0 under a stated sigma, with a random walk and a no-net-translation rate condition over the stations. Default off. Before it, test 7 on the pin: the 2024 reference file's nine coordinates over 2 cm replaced by the IGS mean (the author's "Yes, replace them").
- **dates in the text:** 2026-12-17
- **knobs / posture:** new, default off: `network.station_position_prior`, `network.station_position_sigma_h_m`, `network.station_position_sigma_u_m`, `network.station_position_q_h_m2_s`, `network.station_position_q_u_m2_s`, `network.station_position_frame`. No reference file armed (arming is the author's). The coordinate change of test 7 is in the 2024 reference file (`golden_field_refound`, `golden_field_gps_refound`), commit adc2972.
- **code:** branch `net/station-position-2026-12-17` (step 1 at 2521e88, int c7bd836 merged as cd7177d, first compile d1743bd), worktree `D:/GnssProcessorSupport/worktrees/station_position`. The coordinates: branch `cfg/coords-2024-igs-2026-12-17` at adc2972, merged into int as 4bb9ef5.
- **run dirs:** `D:/GnssProcessorSupport/runs_t7/` (test 7), `D:/GnssProcessorSupport/runs_spp/` (round 41's simulator tests).
- **source:** the design `D:/GnssProcessorSupport/gates/station_position_2026-12-17/POSITION_PRIOR_SPEC.md` (sections 1 to 11); test 7's record `.../t7/RECORD.md`; round 41's build record `.../r41/ENGINE_m1217r41.json` and tests `.../ROUND41_TESTS.md`; the pinned baseline of the same planted errors, round22-prep's `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/sfp/SFP_RESULTS.md`.

**Outcome.** Open. On the pin, nine coordinates of the 2024 file wrong by 23 to 64 mm cost the network 4 to 12 points of held share and 13 to 22 contradicted holds a day; replaced, the author took them. Step 1 is built and byte-identical when off. On the simulator, with every coordinate right, a 1 mm prior costs nothing and a 1 cm prior 1.3 points of held share. With 2 and 4 cm rms planted at all 60 stations, which broke the pinned network, an honest prior gives 0 wrong integers and every user holding; users that start while the offsets are learned pay in time.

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
