# SPC: the stochastic constraint on the station positions: each station's east, north and up carried under a prior

**STATUS**

- **id:** SPC
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the author's order of that day (after the station verdict: "the tight stochastic constraint on the station positions"). Step 1 carries each station's east, north and up offset from its published coordinate in the station's block, born at 0 under a stated sigma, with a random walk and a no-net-translation rate condition over the stations. Default off. Before it, test 7 on the pin: the 2024 reference file's nine coordinates over 2 cm replaced by the IGS mean (the author's "Yes, replace them").
- **dates in the text:** 2026-12-17
- **knobs / posture:** new, default off: `network.station_position_prior`, `network.station_position_sigma_h_m`, `network.station_position_sigma_u_m`, `network.station_position_q_h_m2_s`, `network.station_position_q_u_m2_s`, `network.station_position_frame`. No reference file armed (arming is the author's). The coordinate change of test 7 is in the 2024 reference file (`golden_field_refound`, `golden_field_gps_refound`), commit adc2972.
- **code:** branch `net/station-position-2026-12-17` (step 1 at 2521e88, int c7bd836 merged as cd7177d, first compile d1743bd; round 42, the sigma per station, d69360c, int 4fba2bc merged as a298def), worktree `D:/GnssProcessorSupport/worktrees/station_position`. The coordinates: branch `cfg/coords-2024-igs-2026-12-17` at adc2972, merged into int as 4bb9ef5.
- **run dirs:** `D:/GnssProcessorSupport/runs_t7/` (test 7), `D:/GnssProcessorSupport/runs_spp/` (round 41's simulator tests and round 42's opened cases).
- **source:** the design `D:/GnssProcessorSupport/gates/station_position_2026-12-17/POSITION_PRIOR_SPEC.md` (sections 1 to 11); test 7's record `.../t7/RECORD.md`; round 41's build record `.../r41/ENGINE_m1217r41.json` and tests `.../ROUND41_TESTS.md`; the pinned baseline of the same planted errors, round22-prep's `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/sfp/SFP_RESULTS.md`.

**Outcome.** Open. On the pin, nine coordinates of the 2024 file wrong by 23 to 64 mm cost the network 4 to 12 points of held share and 13 to 22 contradicted holds a day; replaced, the author took them. Step 1 is built and byte-identical when off. On the simulator, with every coordinate right, a 1 mm prior costs nothing and a 1 cm prior 1.3 points of held share. With 2 and 4 cm rms planted at all 60 stations, which broke the pinned network, an honest prior gives 0 wrong integers and every user holding; users that start while the offsets are learned pay in time. A carried position is no response to a 20 cm step (it learns 3.5 to 5.5 cm); with the verdict on, the faults equal the station taken out, but at the root the suspect edge moves the carried height 4 cm the wrong way. At 1 mm the prior does not learn one station 5 cm off. On observed data the prior runs with the verdict on. Step 2: a station whose coordinate the data contradict is opened, not taken out. Opened by hand from the first epoch (round 42, `network.station_position_sigma_by_station`), one wrong station learns 5 or 50 cm to 0.1 cm with 0 wrong holds and the other stations untouched; a leaf loses about an hour of holds while it learns. A right station opened costs that hour at a leaf and minutes for a few users at a host. On the 2026 networks the fraction trigger names stations whose holds the phase contradicts, not wrong coordinates.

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
