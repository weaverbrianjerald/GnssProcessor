# SVD: the station verdict: a whole station named faulty is barred from the datum roles and, confirmed, taken out

**STATUS**

- **id:** SVD
- **topic:** raim-qc
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the managing session's order of that day (build 1 approved after the design of the station-fault study). A station whose data go wrong as a whole (an antenna moved, a clock or code stepped, noise grown) reaches the products through every satellite it serves. Build 1 joins two armed instruments: RAIM's attribution makes a station suspect (barred as datum receiver and satellite host, data kept), the congruence screen confirms it out (its observations withheld from the next epoch). The return edge is build 2, behind its own key (section 8; proofs in section 9; with the antenna moving in the data, section 10; round 43, the variance test and the engine of record m1218r43, section 11).
- **dates in the text:** 2026-12-17, 2026-12-18, 2026-12-21 (armed)
- **knobs / posture:** new, default off: `network.station_verdict`; the test hook `network.station_verdict_plant`; build 2's `network.station_verdict_return`. The verdict and its return are armed since 2026-12-21 in the GPS and Galileo reference files (last heading); unset in the GPS-only files.
- **code:** build 1: branch `qc/station-verdict-2026-12-17` from `int/2026-12-01` at `2691aa2` (merged as c7bd836); build 2: branch `qc/station-verdict-return-2026-12-17` from c7bd836; worktree `D:/GnssProcessorSupport/worktrees/verdict`.
- **run dirs:** proofs `D:/GnssProcessorSupport/runs_sv17/` (build 1), `runs_sv2/` (build 2), `runs_amv/` (build 2 with the antenna moving in the data), `runs_r43a/` and `runs_r43/` (round 43); the fault study `D:/GnssProcessorSupport/runs_sf17/`, `runs_sfq/`, `runs_fn17/`.
- **source:** the study and the design `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md` (sections 13 to 16 and their addenda); build records `D:/GnssProcessorSupport/gates/station_verdict_build1/`, `gates/station_verdict_build2/`, `gates/station_verdict_r43/`.

**Outcome.** Open; armed 2026-12-21 in the GPS and Galileo reference files (golden_field_refound, golden_sim_refound, golden_field_n143..n147_refound). The rule was read offline before any code: on 52 field networks (the networks of record and the rerun of 2026-12-17, days 143 to 147 and 153 to 155) it names no station; on the simulator it takes out a station moved by 20 cm or more within 1 to 6 minutes, and names none of the 5 cm moves. A 5 cm move at a host or the root holds wrong integers at the station and is named by nothing; that gap belongs to the station position prior (it is that instrument's size of error), not to a looser rule F. Open, not built: a code-only clock step (c2) and tenfold noise (d) hold wrong integers at the station and are named by neither rule; each needs an instrument of its own (section 7). It does not name a code step common to one signal (harmless), and it does not name a millisecond code clock jump or a tenfold noise burst, which hold wrong integers at the station: those need instruments of their own (STATION_FAULT_SPEC.md section 16.3). Build 1's proofs passed (section 3): the earthquake at a leaf and at the root is taken out 6 minutes after it starts with no wrong integer in the network or at the users and every user within 0.03 cm of the outage from 3.5 minutes; with no fault the products equal the reference to the byte on the simulator and on field day 146; a planted verdict equals the injector's outage. Build 2, the return (a still station-user proves the station's data; it returns cold at its held coordinate or at the position it settled at), is coded behind its own key (section 8) and its six proofs ran (section 9): a 20 cm earthquake at a leaf or at the root is adopted 118 to 141 minutes after the out edge, 0.9 to 1.0 cm high, with no wrong integer in the network or at the users; a second earthquake after the return is adopted again (count 2); a planted station with no move returns at its held coordinate; the adopted coordinate survives a warm resume, and a resume without the key is refused; with the key off the products equal build 1's to the byte. A station with tenfold noise passes the settle test and returns to hold wrong integers (item d again): the settle test reads stated sigmas, not the data. With the antenna moving in the data (section 10, the injector's `antenna_move`): the earthquake is adopted as the held-coordinate one (within 0.2 cm, one minute later); after a ramp or during a drift the return lands 1.6 to 1.9 cm short and 2.3 to 3.4 cm high; a station still drifting after its return holds wrong integers once the gap passes about 6 cm and is not named again (14 cm behind its antenna at the end of a 10-hour run). Round 43 (section 11): a variance test on the station-user's between-satellite post-fit residuals, its bounds set from nine runs (code 3.0, phase 0.38; the phase margin 1.28, from four field stations of one day, to be read again before the key is armed), keeps the tenfold-noise station out to the end with no wrong integer (build 2: 363); every other proof is unchanged. The variance test does not see a station drifting 2 to 4 cm an hour; whether a rate test is needed is left to the joint proof M3 with the position prior's re-birth.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The rule of build 1

| from | to | when | effect from the next epoch |
|---|---|---|---|
| in | suspect | RAIM's attribution names the station with a robust prominence over 40 | not elected as a component's datum receiver, not seeded or grown as a satellite's host; data kept |
| suspect | in | no naming over the bar for 30 minutes | eligible again |
| suspect | out | a calibrated congruence sweep gives the station t over 4 | observations withheld at the network's input to the end of the run |

Nothing is read before the congruence screen is calibrated for the station nor in its first 10 minutes of sweeps (a cold network names stations at its first epochs). A suspect episode over an hour is reported once. Rule S (a station's share of GPS link-epochs the ring fix refuses for fraction at 8 times the network's median, read hourly from the third hour) is measure only.

## 2. What build 1 does not do

The return of an out station (build 2), an explicit release of its holds (its rows stop, as in an outage), a record on the product wire (the reader refuses an unknown record tag), and a carried state across a warm restart without `network.state_snapshot_station_memory_capture` (the state rides in the station memory section only).

## 3. Results, 2026-12-17 20:14: build 1's proofs

Engine `gnss_processor_m1217sv1.exe` (commit 3412cce, sha256[:16] a1957cc15806c4fd); the reference files of record with only the verdict's keys and the run paths changed; 49 runs in `D:/GnssProcessorSupport/runs_sv17/`, every one exit 0 (`gates/station_verdict_build1/sv_make.py`, graded by `sv_grade.py`, `sv_grade_faults.txt`). Commit 8b5338f mends the run-end counter line (18 placeholders, 17 values: the log dropped it); its engine `gnss_processor_m1217sv1b.exe` (bbe6b5bc27b1405a) equals the first on all 41 product and trace files of the e7 network. Comparisons leave out the timing columns and the verdict's two epoch-status columns; a user replays the network's products, so equal products give equal users.

| proof | the verdict | network: held link-epochs WRONG against truth | users |
|---|---|---|---|
| e7 at the leaf S48 (shaken 3 minutes from 02:00, then 20 cm east and 5 cm down) | suspect 02:03:00 (prominence 70.2), out 02:06:00 (t 15.18); 530 station-epochs withheld | 0 (no response: 6,216) | 22 rows and the built-in user: 0 WRONG free of frames; settled within 0.03 cm of the outage from 02:03:30 (Q1) |
| e8 at the root S13 | suspect 02:03:00 (57.6), root handed to S59 at 02:03:30 and pinned at its carried bias as in the outage (2 pinned, 0 as built), out 02:06:00 (t 30.55) | 0 (no response: 57,454) | 0 WRONG; settled within 0.01 cm of the outage (Q3) |
| simulator, no fault, verdict on | nothing named | products and 37 of 37 network traces equal to the reference run | equal |
| field day 146, verdict on | no station suspect or out in 720 epochs | 37 of 37 equal to the reference run | equal |
| planted GAMB00PYF at 01:59:30 | out (planted), withheld from 02:00:00 | products and 36 of 37 traces equal to the injector's outage from 02:00:00; the events differ only by the verdict's and the injector's own lines and a measure-only rule S flag | equal to the outage rows |

Offline, the same state machine at the build's numbers names no station on 52 field networks (the 16 of record, GE9 and BA9 on days 143 to 147 and 153 to 155, and 36 more) and on the simulator takes out only the moved stations (e3 at 1 minute, e7 and e8 at 6). Unit suite on 3412cce: 6,679 cases, 6,572 passed, 107 skipped, 0 failed; `gnss_simulator_selftest` 99 of 99.

Two notes. Rule S keeps counting a station already out (GAMB's flag at hour 4 comes from its first two hours); it acts on nothing, and build 2 reads it over the stations in. The chain's election, when no recorded root is left, hands the root to the station of highest coverage even when it has no carry; with a station that has just returned this re-floats every user's held keys for up to half an hour (STATION_FAULT_SPEC.md section 16.6, a proposal of its own); the verdict's root bar goes through that same rule.

## 4. 2026-12-17 20:21: the author's ruling for build 2, and a correction

The author ruled (relayed by the managing session, about 19:45) that the network adopts a position it has learned itself, under the non-variable framework: in build 2 a station out for a move returns at its learned coordinate, which replaces the held one as a counted event that survives a restart. What "learned" must mean before it is adopted (a still station-user settled to 0.3 cm horizontal and 1.0 cm vertical stated sigma and stable over 30 minutes; a move only beyond a floor of 2 cm horizontal or 4 cm vertical, because a healthy field station's learned position stands 0.5 to 1.2 cm from its held coordinate at 3 to 9 stated sigmas; after-slip and restarts) is STATION_FAULT_SPEC.md section 16.7, measured on 4 field and 3 simulator stations.

Correction of section 3 above: "takes out only the moved stations (e3 at 1 minute, e7 and e8 at 6)" means the moves of 20 cm and more; the moves of 5 cm (e2 at S48 and S05, e4, f2 at the root) and the drifts (e5, e6) are not named. The Outcome above is revised to say so.

## 5. 2026-12-17 20:29: whose gap a 5 cm move is

The managing session's ruling on the gap of section 4: a move of 5 cm (e2 at S05: 157 wrong held link-epochs at the station; f2 at the root: 237 link-epochs different free of frames) is the size of error the station position prior (the tight stochastic constraint on the station positions, the next item of the program) is to catch; rule F is not loosened for it. Lowering rule F's prominence bar names ordinary field edge stations (at 12: 93 names on the 52 field networks; STATION_FAULT_SPEC.md section 16.3).

## 6. 2026-12-17 21:09: the round-40 candidate

The branch merged with `int/2026-12-01` at 2564cd4 (round 39, the injector's whole-station shapes) at a61d482; the merge's one conflict was the generated ledger view, re-rendered, and the config dump was regenerated (its count line). Engine `gnss_processor_m1217sv1c.exe` (sha256[:16] cfff4ec89ccea395, a61d482).

- Debug, the whole unit suite on a61d482: 6,705 cases in 971 suites, 6,598 passed, 107 skipped, 0 failed (two shards, 759 s); `gnss_simulator_selftest` 99 of 99.
- Key off, against m1217r39 on the 44 runs of the merge check (run by the session round22-prep, `gates/merge_1217r40c_eq/EQUALITY_r40c_vs_r39.md`): every run exit 0; products, traces and every user equal; one log line differs, the run-end census of declared entity fields, which counts the new `station.verdict` field (empty with the key off).
- Key on, the four faults of round 39 at S48 (b1 and b2: code steps of 0.5 and 2 m on C1C; c2: a 1 ms step on every code; d: ten times the noise), `runs_sv17/_rap_SVE_*`: rule F reads no naming in any (RAIM's prominence stays under 40), so nothing is suspect or out, and all 37 network files of each equal the same fault on m1217r39. Rule S names nothing in 5 whole hours; read from the ring fix's trace, S48's share of GPS link-epochs refused for fraction is the largest of the network in c2 at 4.2, 5.0 and 6.1 times the median at hours 3 to 5 (the bar is 8), and 1.4 to 3.1 times in b1, b2 and d. b1 and b2 are harmless; c2 and d hold wrong integers at S48 and need instruments of their own (STATION_FAULT_SPEC.md section 16.3).

## 7. 2026-12-17 21:12: open items kept on this card (the managing session's word)

Round 40 merged build 1 into `int/2026-12-01` at c7bd836. Two findings stay open here and are not built with the return (build 2):

1. **c2, a 1 ms clock step on the code only** (phase untouched): 2,493 wrong held link-epochs at S48 on 20 satellites from 02:15, users settled +0.35 to +0.88 cm at three receivers; RAIM's prominence peaks at 13.2, rule F reads no naming, rule S peaks at 6.1 times the median (bar 8). Proposed instrument (STATION_FAULT_SPEC.md section 16.3): a millisecond-jump repair at the input.
2. **d, ten times the noise on code and phase**: 511 wrong held link-epochs on 4 Galileo satellites from 04:43:30, users within 0.1 cm; prominence peaks at 14.0, no naming, rule S at 3.1 times. Proposed instrument: a per-station variance test with a deweight.

A 5 cm move (e2 at a host, f2 at the root) is the station position prior's gap (section 5).

## 8. 2026-12-17 21:53: build 2, the return (code)

The managing session's order of about 21:20 ("START BUILD 2, the return, as section 16.7 has it with the author's ruling"), on branch `qc/station-verdict-return-2026-12-17` from c7bd836. One new key, `network.station_verdict_return` (default off; requires `network.station_verdict` and `network.closed_loop.consume_network_products`); the code in `network/qc/StationReturn`.

| step | rule |
|---|---|
| out edge | a station-user starts on the station's withheld observations: the built-in user's engine and configuration, the station's own RINEX header, position process noise 0, the network's own store, fed after each epoch's products |
| settled | held pairs at each of the last 60 epochs; stated sigma at most 0.3 cm east and north, 1.0 cm up; the last six 5-minute window means within 0.5 cm east and north, 2.0 cm up |
| moved | settled offset over 2 cm horizontal or 4 cm vertical, and over three stated sigmas |
| `sta_adopted` | moved: the held coordinate is replaced by the settled position (the coordinate, the model's position and the position slots, by one function shared with the event injector); the station returns |
| `sta_returned` | not moved: the station returns at its held coordinate |
| return | cold at the next epoch (carries and chain memory dropped, as a refused station's entry); the verdict's guard starts again; no datum receiver for an hour |
| `sta_unsettled` | not settled 3 hours after the out edge: out to the end of the run |
| `sta_unstable` | a third out edge: out to the end of the run |

Adopted coordinates go to `station_adopted.csv` beside the product file and into the snapshot's station memory section (one `SA` line each); the return's fingerprint token refuses that section to a run without the return. Not built (named deferrals): the fraction-refusal half of the settle test (the user's search has no counterpart; held pairs at every one of 60 epochs stand for it); the status record on the wire (its own piece, with the position stream's work). The station-users are run state: a proof under way at a snapshot starts again in the resumed run. The forecasts of the six proofs are in `gates/station_verdict_build2/BUILD2_PLAN.md`; results follow here.

## 9. 2026-12-18 00:05: build 2's proofs

Engine `gates/exe/x64-Release/gnss_processor_m1217sv2.exe` (sha256[:16] 0ac301b394f3ecb8), the Release of 5767b9b. Runs `D:/GnssProcessorSupport/runs_sv2/`: the first batch (`cmds_sv2.txt`, 29 commands, 110 runs, every exit 0), the second (`cmds_sv2b.txt`, 6 runs, every exit 0), the warm resume (`evseed_svr_e7`, `evleg_svr_e7`, `evleg_svr_e7off`). Graders `gates/station_verdict_build2/sv2_grade.py` and `sv2_eq.py`, outputs in `gates/station_verdict_build2/out/`. Each proof against the forecast of `BUILD2_PLAN.md` section 2; offsets east, north, up in cm; "wrong" is the simulator's truth audit of held link-epochs.

| proof | forecast | result |
|---|---|---|
| 1. e7 at S48 | settled about 70 min after the start (about 03:15), offset about (+20.3, -0.3, -2.6), adopted, 0 wrong | out 02:06:00, station-user 02:06:30, `sta_adopted` 04:04:30 (118.0 min) at (+20.10, +0.03, -4.15), sigma (0.22, 0.23, 1.00); the adopted coordinate (+0.10, +0.03, +0.85) from truth; back 04:05:00; 404,075 right, 0 wrong; users 0 wrong, settled within 0.06 cm of build 1 (SV1) and of the outage Q1 |
| 2. e8 at the root S13 | settled about 82 min after the start (about 03:29), adopted, root S59 for an hour after | out 02:06:00, `sta_adopted` 04:27:30 (141.0 min) at (+19.87, -0.03, -4.03), sigma (0.19, 0.20, 1.00); the adopted coordinate (-0.13, -0.03, +0.97) from truth; the GPS root S59 from 02:03:30 to the end of the run; 402,782 right, 0 wrong; users 0 wrong, within 0.04 cm of SV1 and Q3 |
| 3. GAMB planted at 02:00, field day 146 | settled about 03:03 at (-0.73, 0.02, -1.46), under the floors, `sta_returned` | station-user 02:00:00, `sta_returned` 03:45:00 (105.0 min) at (-1.18, +0.41, +0.90), sigma (0.18, 0.14, 0.88), at the held coordinate; back 03:45:30; the 17 receivers' settled errors within 0.07 cm of the outage to the end (section 13's rows) |
| 4. a second earthquake | adoption 1, out again, adoption 2 with count 2 | as made (`SVR_e7x2`, the second earthquake at 04:00 to 04:03), the second earthquake fell inside the first proof and the adoption at 04:04:30 absorbed it: count 1, no second out edge (the same new coordinate as proof 1). Rerun `SVR_e7x2b_s48_sim_10` (the second earthquake 9,000 s after the first, at 04:30 to 04:33; a run of 10 h): out again 04:36:00 (t 13.66, prominence 43.3, `out_edge=2`), second station-user 04:36:30, `sta_adopted` 06:30:30 (114.0 min) at (+19.88, -0.21, -4.35), sigma (0.20, 0.22, 1.00), count 2; the second adopted coordinate (-0.02, -0.18, +1.50) from truth (the error of the first adoption carried into the second); 716,445 right, 0 wrong over 10 h; `station_adopted.csv` holds both rows |
| 5. d, tenfold noise at S48, planted out 02:06 | `sta_unsettled` at 05:06, or settled near the held coordinate and `sta_returned` | `sta_returned` 04:35:30 (149.0 min) at (+0.35, -0.55, +2.05), sigma (0.21, 0.21, 0.91), the second branch of the forecast. Back in with its noise, S48 holds wrong integers again: 363 wrong link-epochs at S48 from 04:55:00 (with no verdict, SF: 511 from 04:43:30; the outage Q1: 0); users 0 wrong, settled within 0.15 cm of SF and 0.03 cm of Q1 |
| 6. a warm resume after an adoption | the adopted coordinate survives; with the return off the resume is refused | seed: proof 1's file with snapshot capture, a copy at 04:30:00 holding S48's `SA` line; the leg 04:30:30 to 06:30:30 (240 epochs) logs "S48000SIM held at its ADOPTED coordinate ..., 0.0086 m from its configured one"; `warm_start.py` checks C1 to C4 pass (654 held links at the first epoch, the same integers); over the leg the frame-free audit against the truth (`gates/warm_resume/wrc/wrc_truth_frames.py`, the producer's branch) finds 154,314 held link-epochs and 0 off; S48's congruence over the leg clean (E -0.01 +- 0.39, N +0.14 +- 0.35, U -0.47 +- 0.91). The same leg with `network.station_verdict_return` false is refused before its first epoch: the station memory section's fingerprint b674f75de8c86a68 against the run's 5e3b2c3124571b14 (the leg runs with `network.state_snapshot_require`; without it the run starts cold) |

**The return off is build 1 to the byte.** On m1217sv2 with the key off: build 1's four simulator proofs of `runs_sv17` (`SVE_b1`, `b2`, `c2`, `d`, the verdict on) and the field network `runs_r40c/_rap_a_BA8N_n146_6` (both keys off), against the same files on m1217sv1c: every file that is not a log equal apart from three timing-only files each, every log line equal (times and run paths masked), `out/sv2_eq.txt`.

**Readings.**

1. **Later than forecast, bound by the vertical sigma.** Settling took 105 to 149 minutes, against 63 to 82 forecast from section 16.7's still users. In each proof the last bar met was the vertical sigma (1.00, 1.00, 0.88, 1.00 and 0.91 cm at the edge against 1.0 cm). The forecast read the time to a first lasting hold and a settled error, not the user's stated sigma.
2. **The adopted height carries about 1 cm.** An adopted coordinate is 0.85 to 0.97 cm high in the two single moves; after two adoptions it is 1.50 cm high. That is inside the vertical sigma bar and under the 4 cm floor, and no proof holds a wrong integer with it, but a second adoption starts from the first one's error.
3. **A still-noisy station returns.** The settle test reads the station-user's stated sigma and its window means, both set by the engine's own noise model, not by the data, so tenfold noise passes it and the station comes back to hold wrong integers (363 link-epochs from 04:55:00). This is item d of section 7 again: the return does not add the gap, it reopens it after 2.5 hours of outage. A variance test on the station-user's post-fit residuals, or the deferred fraction-refusal half of the settle test, is what would hold it out.
4. **Rule S after a cold return.** On day 146, GAMB's rule S line (measure only) names it at hour 4 (474 of 1,670 GPS link-epochs refused for fraction, 28 %): the 14.5 minutes after its cold return at 03:45:30, its new arcs not yet fixed. If rule S is ever armed, it should not read a station's first hour after a return.
5. **The cold return drops nothing.** Each `sta_readmitted` came after 105 to 149 minutes out; every carry of the station had aged out and every chain memory cell was gone, so the cold return dropped 0 carries and 0 cells in each proof. Its counter stays as the guard for a short outage.

**Two tool defects met on the way (not fixed here).** (a) `scripts/warm_start.py run --start 04:30` asks for a snapshot copy at 04:29:30; the seed held copies at 00:31:00 and 04:30:00 only, so it warned and built the leg from the 00:31:00 copy with an epoch count of 46,630,798; the leg was stopped within minutes and replaced by `--start 04:30:30`. A start with no copy at the epoch before it should stop the tool. (b) The resume's refusal text says that the wind-up keys differ when the station memory fingerprint differs; here the difference is the return's token. The text should name the token.

## 10. 2026-12-18 01:50: the return with the antenna moving in the data (the injector's antenna_move)

On the managing session's order of 2026-12-18 ("the honest form of a station that moves: the antenna moves, the held coordinate stays"), the injector gained the kind `antenna_move` (harness card [HARNESS-REF](../harness/HARNESS-REF.md), section of 2026-12-18): one station's code and phase observables shifted by the exact range change of a moved antenna, a step, a ramp or a table of rows, while its held coordinate stays. Commit 71375e3 on `qc/station-verdict-return-2026-12-17`; engine `gates/exe/x64-Release/gnss_processor_m1218amv.exe` (sha256[:16] 62bf42164ddf1f4b). Plan and forecast, written before the code: `gates/station_verdict_build2/ANTENNA_MOVE_PLAN.md`. Runs `D:/GnssProcessorSupport/runs_amv/` (`cmds_amv.txt`, 8 commands, 31 runs, every exit 0); grader `gates/station_verdict_build2/amv_grade.py`, outputs `out/amv_*.txt`. Each proof is proof 1's network (`runs_sv2/_rap_SVR_e7_s48_sim_6`, the verdict and the return on) with only the injector's events and (M2, M3) the run length changed. Offsets east, north, up in cm.

| proof | forecast | result |
|---|---|---|
| M1. e7 in the data: one table at S48 from 02:00, the antenna's path the negative of e7's held path (ending at (+20, 0, -5)) | the verdict as e7 to the epoch, adopted within minutes of 04:04:30, offset within 0.3 cm of e7's, the adopted coordinate within about 1 cm of the moved antenna, 0 wrong, users within 0.1 cm of e7's; the time-differenced phase test may flag S48 at the shaking | suspect 02:03:00, out 02:06:00 (t 15.53, prominence 56.5; e7: 15.18, 41.7), station-user 02:06:30, `sta_adopted` 04:05:30 (119.0 min; e7 04:04:30) at (+20.15, -0.02, -3.99), sigma (0.22, 0.23, 1.00): within 0.16 cm of e7's offset; the adopted coordinate (+0.15, -0.02, +1.01) from the moved antenna (e7: (+0.10, +0.03, +0.85) from truth); 404,018 right, 0 wrong; the 22 user rows (the 11 receivers, GS and GL) 0 wrong in 54,500 GPS and 44,468 Galileo user integers compared, every settled error within 0.01 cm of e7's, the built-in user 2.33 cm against 2.35. The time-differenced phase test (`if_phase_td`) saw the shaking: deviations at S48 of 4.7 to 11.2 cm at the first six steps and 33.4 cm at the seventh, the 23 cm step (02:03:00), one line of sight flagged there; e7 at the same epochs: under 1.6 cm, none |
| M2. M1, then a ramp of +8 cm east from 02:03 to 04:03 (4 cm/h); the antenna ends at (+28, 0, -5); 10 h | refused while the antenna moves (the station-user's running mean moves at about half the rate); settled about 165 minutes after its start (about 04:50), adopted at about +25 east, about 3 cm short; back in with that error, wrong integers possible | `sta_adopted` 05:01:30 (175.0 min) at (+26.13, +0.55, -2.74), sigma (0.19, 0.19, 0.80): 1.87 cm short east of the antenna and 2.26 cm high; back 05:02:00; not named again; 717,092 right, 0 wrong over 10 h; S48 held 0.76 to 0.90 of its links in hours 6 to 10 |
| M3. M1, then a drift of 2 cm/h east from 02:03 to the run end; 10 h | settled at about e7's time (04:05) at about +22 east against the antenna's +24; back in, the gap grows 2 cm/h; named again between a 5 cm gap (05:35) and a 20 cm gap (13:05), a second out edge before 10:31 possible, not certain | `sta_adopted` 04:01:30 (115.0 min) at (+22.38, +0.21, -1.63), sigma (0.22, 0.23, 1.00): 1.57 cm short east of the antenna and 3.37 cm high; back 04:02:00. Never named again: at the run end the antenna is 14.3 cm east of the held coordinate. From 06:21:30 (a gap of 6.2 cm) S48 holds wrong integers: 1,055 wrong link-epochs on 9 satellites (G01, G31, G26, E07, E08, G18, G29, G27, E15) to the end, 223 to 422 an hour in hours 7 to 9; S48's held share falls to 0.28 to 0.49 (M2: 0.76 to 0.90); its congruence median stays under 0.8 cm east (largest t 6.6, 7 epochs reported over hours 4 to 10, no suspect and no out edge); rule S names it once (hour 6, 830 of 3,112 links refused for fraction) |

**Key-off equality.** On m1218amv, build 2's five key-off equality runs (`OFF_SVE_b1`, `b2`, `c2`, `d`, `OFF_BA8N_n146_6`) and proof 1's network with `station_step` (`SVR_e7`), against the same runs on m1217sv2: every file that is not a log equal apart from three timing-only files each, every log line equal (`out/amv_eq.txt`). The kind changes nothing when no `antenna_move` is scheduled, and `station_step` through the same injector is unchanged.

**Readings.**

1. **The data-side earthquake equals the held-coordinate one for the network.** M1 and e7 differ by under 0.2 cm in the adoption and by one minute in its time: for a step, the network sees the same mismatch whichever side moves. What differs is what reads one station's data alone. The time-differenced phase test sees a shaking antenna and widens its own scale with it (the median bar at S48 rose from 10.7 cm to 39.3 cm at 02:03:30 and was still 19.4 cm at 02:06:00), so for a few minutes after a quake that test is blunter at the station.
2. **The return of a moving station lands short and high.** A still station-user with its integers held estimates about the running mean of the antenna's path: M2 adopted 1.87 cm short of the antenna after a 2-hour ramp, M3 1.57 cm short in a continuing drift, close to the forecasts' 3 and 2 cm. Both adopted heights are higher than in the single moves (2.26 and 3.37 cm against 0.85 to 1.01 cm), inside the 1.0 cm vertical sigma bar of the settle test only because that bar reads the stated sigma, not the error. The settle test passed in M3 at e7's time: a drift of 2 cm/h does not fail the window test.
3. **A drifting station after its return is the 5 cm gap of the fault study, made slowly.** Once the gap between antenna and held coordinate passes about 6 cm, S48's ring fix takes integers that absorb it, and the station holds wrong integers for four hours while nothing names it: the congruence screen reads the post-fit offset, which the wrong integers have already taken in. The built-in user (SZZ000SIM) is untouched in all three proofs (settled 2.31 to 2.36 cm, e7 2.35; never over 3 sigma after 02:00). This is the case the station position prior must follow (a drift, at the rate of the drift), and the one where a following prior and an integer-level instrument are needed together.

### 2026-12-18 02:40: the unit suite of the kind's commit

The Debug suite of 71375e3 in two shards failed one case, `StationReturnSnapshot` (an access violation, shard 1 only, passing alone). Cause, reproduced with two cases: `LogManagerInit.ReinitializeDoesNotThrow` initializes one log manager twice, which empties spdlog's registry and leaves its default logger null, and the test harness `NetworkTestRun` handed that null logger to the run, so the station memory restore's log call faulted whenever the snapshot case ran after it. Fixed in the harness (59ebc9d: `Logging::safeDefaultLogger`); then 6,727 cases, 6,620 passed, 107 skipped, 0 failed, and the simulator selftest 99 of 99. `LogManagerInit.ReinitializeDoesNotThrow` itself still leaves the registry without its default logger for later cases (not changed here).

## 11. 2026-12-18 06:10: round 43 on the return

The managing session's orders of 2026-12-17 23:53 and after. Branch `qc/station-verdict-return-2026-12-17`: int c8b8034 merged (3423f90; rounds 41 and 42, the station position prior and its per-station sigma), round 43's code in eb565b3 (bounds open), 9a769a5 (the run-end table's count after the merge: 98 rows, the merge kept 97), 8558e86 (the logger guard, the network variance ratio) and 81a9743 (the bounds); the tool fix of 11.5 and this section in the docs commit after them. Measurement engine `gates/exe/x64-Release/gnss_processor_m1218r43a.exe` (sha256[:16] b3a581fd3e3b2c3c, the Release of 9a769a5, bounds infinite, no network ratio, not of record); engine `gates/exe/x64-Release/gnss_processor_m1218r43.exe` (sha256[:16] 1614c11d0fcc59e8, the Release of 81a9743). Plan and forecasts, written before the code: `gates/station_verdict_r43/R43_PLAN.md`. Runs `D:/GnssProcessorSupport/runs_r43a/` and `D:/GnssProcessorSupport/runs_r43/`; graders `gates/station_verdict_r43/r43_grade.py`, outputs `gates/station_verdict_r43/out/`.

### 11.1 The variance test (bar e of the settle test)

Item 3 of section 9's readings: the settle test read only the station-user's stated sigma and its window means, both set by the engine's noise model, so tenfold noise (d) passed it. Bar (e) reads the data. The station-user's engine writes its per-satellite post-fit rows (measure only, byte-identical for its solve); per epoch, over its between-satellite rows, z is the post-fit residual over its stated sigma, code and phase apart; over the six windows the settle test compares (10 epochs each), the pooled mean of z^2 must be at most the bound (`StationUserRule::kVarCodeMax`, `kVarPhaseMax`). A station-user that fails bar (e) at the settle limit is `sta_unsettled` with the reason in the event (`reason=variance;var_code=..;var_phase=..`). A measure-only event per closed window (`sta_user_window`) carries the window's ratios and the bars.

**The bounds, from the data** (m1218r43a, bounds infinite; the six-window value over each proof, smallest / median / largest, and at its edge; `out/ratios_r43a.txt`):

| proof | station | code | phase | edge (m1218r43a) |
|---|---|---|---|---|
| e7 | S48 | 0.928 / 0.995 / 1.016 | 0.057 / 0.070 / 0.104 | adopted 04:04:30 at code 1.016, phase 0.104 |
| e8 | S13 | 0.909 / 0.978 / 1.037 | 0.052 / 0.081 / 0.107 | adopted 04:27:30 |
| e7x2b (10 h) | S48 | 0.923 / 0.997 / 1.103 | 0.057 / 0.073 / 0.104 | adopted 04:04:30 and 06:30:30 |
| M1 (e7 in the data) | S48 | 0.929 / 0.996 / 1.016 | 0.053 / 0.070 / 0.102 | adopted 04:05:30 |
| GAMB, day 146 | GAMB00PYF | 0.102 / 0.109 / 0.132 | 0.061 / 0.120 / 0.297 | returned 03:35:00 at phase 0.282 |
| LMMF, day 146 | LMMF00MTQ | 0.158 / 0.181 / 0.201 | 0.086 / 0.118 / 0.165 | returned 03:15:00 |
| POVE, day 146 | POVE00BRA | 0.425 / 0.449 / 0.461 | 0.047 / 0.070 / 0.077 | returned 03:10:00 |
| WTZR, day 146 | WTZR00DEU | 0.135 / 0.148 / 0.159 | 0.053 / 0.061 / 0.074 | returned 03:02:00 |
| d (tenfold noise) | S48 | 9.251 / 9.599 / 9.989 | 0.489 / 0.560 / 0.707 | returned 04:35:30 at code 9.83 |
| c2 (code clock step) | S48 | 0.962 / 1.039 / 1.089 | 0.136 / 0.539 / 1.855 | unsettled 05:06:00 (lasting hold) |
| M2 (4 cm an hour, 2 h) | S48 | 0.927 / 0.993 / 1.035 | 0.059 / 0.136 / 0.160 | adopted 05:01:30 |
| M3 (2 cm an hour) | S48 | 0.928 / 0.995 / 1.017 | 0.057 / 0.077 / 0.104 | adopted 04:01:30 |

The four field proofs come from one network of day 146 with the four stations planted out at 01:59:30 (`SVRL4_n146_6`, a new run: build 2's proof 3 planted GAMB alone). Every settle epoch of the simulator proofs on m1218r43a equals m1218amv's (e7 04:04:30, M1 04:05:30, M2 05:01:30, M3 04:01:30): the per-satellite readout changes no solve.

The bounds are the geometric middles of the gaps between the largest healthy value and the smallest of d, rounded: **code 3.0** (healthy at most 1.10 on the simulator and 0.46 on the field, d at least 9.25: a factor 2.7 and 3.1), **phase 0.38** (healthy at most 0.297, GAMB on day 146; d at least 0.489: a factor 1.28 each way). The code bound carries d's refusal by itself; the phase bound's margin rests on four field stations of one day and is the first number to revisit when more field proofs exist. c2's clock step does not show in the code ratio, as forecast: a step common to every code cancels in the between-satellite rows; its phase ratio rises to 1.86 (c2 did not settle in any case: its lasting hold was never met). The field's code ratios (0.10 to 0.46) are a fifth to a half of the simulator's (about 1.0): the field's stated code sigma is pessimistic, the simulator's noise follows its model.

**A moving station (M2, M3).** The manager's question, a station still moving must not settle: the variance test does not see a moving station at these rates. M3 (drifting 2 cm an hour through its proof) reads as e7 (phase 0.104 against 0.104; code 1.017 against 1.016), and M2 (a ramp of 4 cm an hour for two hours) at most 0.160 in phase, above the simulator's healthy 0.107 but under the field's healthy 0.297. The still user's float ambiguities and clock absorb a slow drift, so its residuals stay at their noise. What refuses a moving station is bar (c), the spread of the window means (the bars failing at each window close, `sta_user_window`): in M2 the window bar failed at every window close from 02:11 to 04:56, through the whole ramp (02:03 to 04:03) and 53 minutes after it, and the station settled at 05:01:30; in M3 it failed to 03:16, passed at 03:21, failed again from 03:26 to 03:41 and passed from 03:46 (in e7 from 03:16), so the station settled at 04:01:30, still drifting, when the vertical sigma bar was met. So a drift of 4 cm an hour is refused while it lasts and 2 cm an hour passes. **Open, with its condition (the managing session's word of 2026-12-18):** no rate test in round 43. After an adoption ge-port-rows re-births the station's position prior at the station-user's stated sigma, and the tight prior follows the rest; if M3 with both builds on holds no wrong integer, a short adoption of a still-drifting station is harmless and no rate test is built. M3 is the joint proof of the two builds. Its baseline, with round 43 alone (m1218r43, as on m1218amv): 1,055 wrong link-epochs and 7 wrong decisions, all after the return, when the gap between the still-drifting antenna and its adopted coordinate passes about 6 cm (section 10, reading 3); M2 (the ramp ended before its adoption) 0 wrong.

**The phase bound is read again before the return key is armed.** Its margin (1.28 each way) rests on four field stations of one day. Before `network.station_verdict_return` is ever armed, the phase bound is read again on more field station-users (the to-do of its ledger row). Every proof adds a point without a run of its own: each closed window writes `sta_user_window` with the window's ratios (`win_code`, `win_phase`) and the six-window values bar (e) compares (`var_code`, `var_phase`), and `sta_adopted`, `sta_returned` and `sta_unsettled` carry the six-window values at the edge; `r43_grade.py ratios <run dirs>` tabulates them.

**The same ratio for a station that is IN** (measure only, from the network's own post-fit residuals): each station's mean w v^2 in 30-minute windows against the median of its own first four windows (`gates/station_verdict_build2/var_net_self.py`, read with no build): d 11.3 (phase), c2 24.7 (phase); on field day 146 with no fault the largest is 4.93 (LMMF, phase); the code ratio does not separate (CUSV 28.1 in one window on day 146, d 23.8). In the engine since 8558e86 as `sta_var_net` events (phase ratio at or over 7.5) and a run-end line with the six largest ratios, only with `network.station_verdict` and `network.trace_postfit`; the solve does not read it.

On m1218r43 (the verdict on, the return off: `SVE_d`, `SVE_c2`, `SVE_b1`; the return on: e7, the day-146 networks), the largest phase ratios: d 10.03 at S48 (7 windows at or over 7.5 from window 4, 02:31 to 03:01), c2 19.42 at S48 (6 windows), b1 1.86, e7 1.68 (another station; S48 under it), field day 146 4.87 (LMMF00MTQ, with GAMB planted out alone and with the four); code: d 19.10, c2 1.21, field 15.05 (CUSV00THA) and 10.49 (PARK00AUS). The engine equals the desk reading window by window on the same runs (S48 in d: 8.39, 8.72, 10.03, 9.51, 9.43, 9.14, 9.97 in windows 4 to 10; in c2: 10.06, 5.53, 10.37, 10.99, 14.16, 19.42, 16.98), except the run's last window, which the engine never closes (no epoch follows it): the desk's 11.3 (d) and 24.7 (c2) are that window (11.26, 24.70). The phase bar of 7.5 separates the faults from every healthy station read: d is over it in every window from 4 (smallest 8.39), c2 in six of seven (window 5: 5.53), the largest healthy 4.87; the code ratio does not separate. It also reads a move: in e7x2b S48's window from 04:31 (the second earthquake at 04:30 to 04:33, before its out edge at 04:36) gives one `sta_var_net` at a ratio of about 92 (286 rows). A close of the last window at the run's end is a small follow-up, not built. Measure only: `sta_var_net` events and the run-end line; no edge reads it.

### 11.2 The vertical bar of 1.0 cm sets the settle time

In every proof of build 2 and of the antenna move the last bar met was the vertical sigma (section 9, reading 1; section 10): the station-user's stated up sigma falls under 1.0 cm 105 to 175 minutes after its start, while the window bars, the lasting hold and the integer test are met earlier. The settle time is the time for a still user's height sigma to reach 1.0 cm. On m1218r43a (the bars failing at each window close): on the simulator the sigma bar is the last met in e7, e8, e7x2b, M1 and M3; in M2 the window bar (the station was moving); in d the integer test (04:16 to 04:31) after the sigma bar at 04:16. On the field (day 146, four stations planted out at 01:59:30) the stations settle in 62 to 95 minutes: WTZR with the sigma bar last, GAMB, LMMF and POVE with the window bar last, 5 to 15 minutes after their sigma bar. So the 1.0 cm vertical bar sets the settle time of a still station on the simulator and is within a quarter of an hour of it on the field.

### 11.3 The adoption edge, for the position prior

The verdict record of a station carries its last adoption: `adopted_s` (continuous GPS seconds of the epoch of the move), `adopted_shift_ecef` (the move) and `adopted_sigma_enu` (the station-user's stated sigma), written at that epoch with the adoption count, in `StationVerdictRecord` (`include/network/qc/StationVerdict.hpp`). The rule for a reader: a carried state of the station stamped before `adopted_s` predates the move. The position prior's carry (ge-port-rows's side, not built here) reads it at that epoch and after. Not restored at a warm resume: the adopted coordinate is (section 8, L7), and a resumed run starts after the edge, so a carried state is re-born from the snapshot at the adopted coordinate.

### 11.4 Rule S skips a station's first hour after a return

Section 9's reading 4: each station's quiet time is set at its return to the return plus 3,600 s (`kRuleSAfterReturnS`), and the ring fix's tally of fraction refusals skips that station's link-epochs before it (counted on the run-end line, only with the return on). Measure only, as rule S.

**Result, and a correction to section 9's reading 4.** On m1218r43 (`SVR_gamb_n146_6`) the skip leaves 801 of GAMB's link-epochs untallied (03:45:30 to 04:45:30), yet rule S still names GAMB at hour 4 (`sta_integer_flag`, share 0.307 of 1,490 link-epochs; build 2: 0.284 of 1,670). The cause is not the cold return. Rule S's share is counted from the run's start: GAMB's 457 refusals for fraction are from its first two hours, before it was planted out (106, 182, 109 and 60 by half hour from 00:00), and while it is out its share stands still at 0.307 while the network's median share falls with every hour (0.060 at hour 2, 0.044 at hour 3, 0.035 at hour 4). The ratio passes 8 at hour 4 with no new GAMB data (`rules_gamb.py`, `out/rules_gamb.txt`, recounted from `network_ring_fix.csv`). So section 9's reading 4 ("the 14.5 minutes after its cold return ..., its new arcs not yet fixed") named the wrong cause; the first-hour skip is kept (it is right in itself), and a station out for hours is a second case that a share from the run's start reads wrongly. No build: rule S is measure only and retires when rule K is built; a rule that reads trailing windows instead of the run's start is the form a successor would take.

### 11.5 The two tool defects of section 9

(a) `scripts/warm_start.py run` refuses (exit 1, no leg) when the seed holds no snapshot copy at the epoch before `--start`, and names the copies it holds; it no longer builds a leg from a far copy. (b) The station memory section's refusal names the token that differs: the saved fingerprint is tried against this run's token list with one token removed and with each on/off token added; the token whose change matches is named.

On m1218r43 (`r43_ws.sh`, logs `r43_ws{1,2,3}.log`): (1) the warm resume of proof 6 from a fresh seed (`runs_r43/evseed_r43_e7`, copy at 04:30:00; leg `evleg_r43_e7`, 04:30:30 to 06:30:30, 240 epochs): "S48000SIM held at its ADOPTED coordinate ..., 0.0086 m from its configured one"; `warm_start.py` checks C1 to C4 pass (654 held links at the first epoch, the same integers); the frame-free audit against the truth (`gates/warm_resume/wrc/wrc_truth_frames.py`, the producer's branch) finds 154,314 held link-epochs and 0 off, as build 2's proof 6 (`out/ws_truth_frames.txt`). (2) `--start 04:30` on that seed: refused, "holds no snapshot copy at TOW 275370 (04:29:30), the epoch before --start; it holds copies at TOW 261060 (00:31:00), 275400 (04:30:00)". (3) The leg with `network.station_verdict_return` false from the same copy: refused before its first epoch, "the writer had 'station_verdict_return=1' and this run does not".

**A third defect, met and fixed on the way.** The first try of (1) was refused by fix (a) itself: the seed's copy fell at 04:30:30, one epoch late. `warm_start.py` took the configuration's first epoch to be its start time less the half-epoch back-off (00:30:30 for `start_offset_hours` 0.504167), while the engine's first epoch is the first observation epoch at or after the start time (00:31:00: the start is 00:30:45.0012); the copy's interval was one epoch too long. Build 2's proof 6 did not show it, because its seed had been written for `--start 04:30` and was reused. The tool now takes the first observation epoch at or after the start time (`math.ceil`); the first try is kept as `runs_r43/evseed_r43_e7_try1` and `evleg_r43_e7off_try1`. Script only: no engine change.

### 11.6 The null default logger of the unit suite

The managing session's word: "YES, in round 43". `LogManagerInit.ReinitializeDoesNotThrow` initializes a log manager twice; `LogManager::initialize` makes its logger the default and the second initialization drops the registry, so later cases met a null default logger. The guard `DefaultLoggerRegistryGuard` of that file now holds a `TestSupport::RegistrySnapshot` (`tests/SpdlogRegistryGuard.hpp`): the loggers and the default logger are saved at its construction and restored, the default last, at its destruction. A new case `LogManagerInit.GuardRestoresTheDefaultLogger` sets a probe default, runs the two initializations under the guard and expects the probe back.

The test files that call `spdlog::default_logger()`:

- `tests/test_eq34_reattach_hygiene.cpp`: 9 calls that pass it as a run's logger; now `Logging::safeDefaultLogger()`, which never returns null.
- `tests/support/NetworkTestRun.hpp`: fixed in 59ebc9d (section 10's addendum).
- `tests/test_rtcm_logger_lifetime.cpp` and `tests/test_safe_logger.cpp`: deliberate, each under `TestSupport::DroppedRegistry`, which now restores the registry as the snapshot does.
- `tests/SpdlogRegistryGuard.hpp`: the guard itself.

Open, not changed here: about ten test files drop the logger named `gnss_processor` by name (`tests/support/ConfigLoadCapture.hpp`, `test_codebias_network_config`, `test_config_asked_vs_in_effect_derived`, `test_config_asked_vs_in_effect_network`, `test_network_layout_flags`, `test_network_rx_extra_band_delay`, `test_resume_station_memory_gate`, `test_station_memory`, `test_active_system_admission`). When that logger is the default, the drop leaves the default null for later cases in the same process. None faults today; the guard above is the pattern for them.

### 11.7 Open observation: the time-differenced phase test after a quake

Section 10's reading 1, with its duration (M1, `runs_amv/_rap_AMV_e7d_s48_sim_6`, `logs/network_if_slip.csv`, S48's median bar over its lines of sight): 10.7 cm (its floor) to 02:00:30; 12.5 cm at 02:01:00, 20.1 cm at 02:03:00, 39.3 cm at 02:03:30 (the 23 cm step), 24.4 cm at 02:05:00; the test stops reading S48 at its out edge (rows to 02:06:00). The widened scale is kept through the two hours out: at the return (04:06:00) the bar is 18.5 cm, 25.8 cm at 04:06:30 when the station's 13 lines of sight are back, and it decays to 10.9 cm at 04:11:00. So the test is blunter at the station for the 5.5 minutes from the shaking to the out edge (up to 3.7 times its floor) and again for the first 5 minutes after the return (up to 2.4 times), the second from a scale learned two hours earlier. Open, no build: a re-coupling edge of the test's own scale (standing invariant 7).

### 11.8 Correction: section 16.7, L6, of the station fault spec

`gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md` section 16.7, L6 says that bar L2 (c) "refuses to settle a station drifting faster than about 1 cm an hour during its proof". M2 and M3 (section 10) contradict it: M3's station drifting 2 cm an hour settled 3 minutes before e7's, while still drifting, and M2's ramp of 4 cm an hour settled 58.5 minutes after the ramp ended. The window bar (0.5 cm over 30 minutes east and north) reads the window means of a still user whose estimate lags the antenna; a still user's running mean of a linear drift moves at about half the rate, so the window bar alone refuses a drift only from about 2 cm an hour, and 2 cm an hour is on its edge (0.5 cm in 30 minutes). On m1218r43a the window closes show where the bar fails: in M2 at every close from 02:11 to 04:56 (the ramp ran 02:03 to 04:03), in M3 to 03:16, again from 03:26 to 03:41, and not from 03:46. The corrected statement: the window bar refuses a drift of 4 cm an hour while it lasts and for about an hour after; a station drifting 2 cm an hour passes it from time to time and settles still drifting; the variance test (11.1) sees neither rate. The spec carries an annotation at L6 pointing here; its text is not changed.

### 11.9 Equality, suite and proofs on m1218r43

Engine `gates/exe/x64-Release/gnss_processor_m1218r43.exe` (sha256[:16] 1614c11d0fcc59e8), the Release of 81a9743; the measurement engine m1218r43a (b3a581fd3e3b2c3c) is the Release of 9a769a5 (bounds infinite, no network ratio). The manager named the engine m1217r43; it is m1218r43 by its build date.

**The unit suite** (Debug of 81a9743, `scripts/unit_shards.py run --shards 3`, `gates/station_verdict_r43/suite_r43/`): 6,773 cases in 997 suites, 6,666 passed, 107 skipped, 0 failed (538 s); `gnss_simulator_selftest` 99 of 99. Before it, the cases of the logger guard and the network ratio (Debug of the working tree before 8558e86): 50 of 50.

**Equality against m1218r42, every key off:** 44 runs (stage a: the field network `_rap_a_BA8N_n146_6` and 43 users), run by round22-prep from 05:30 to 06:02 on a named copy of m1218r43 (the same sha256) in `D:/GnssProcessorSupport/runs_r43eq`, against `runs_r42eq`: **44 runs, 0 differ**; the 235 files that are not logs equal (3 in timing columns only); all 4,533,791 log lines equal, run-end lines included (the same count as round 42). Page `gates/merge_1218r43_eq/EQUALITY_r43_vs_r42.md`, log `r43_check_a.log`.

**The proofs** (`runs_r43/`, 13 runs, every exit 0; graders `r43_grade.py`, `r43_d_user.py`, `r43_eq.py`; outputs in `gates/station_verdict_r43/out/`). Every proof of build 2 reran, none was skipped: bar (e) is in the settle test under each of them. Against m1218r43a on the same arms (round 32's compare, `out/r43_eq.txt`, `out/r43_eq_lines.txt`): every file that is not a log equal apart from three timing-only files, except d; the events differ only in the threshold column of `sta_user_window` (infinite before, 0.38 now), c2's failing-bar text (`variance` added), and the network ratio's new events (one in e7x2b, at the second earthquake); the logs only in the variance test's run-end line (the bounds), the network ratio's new line and c2's `UNSETTLED` line. The day-146 network with GAMB planted (`SVR_gamb_n146_6`) and the three build-1 networks (`SVE_b1`, `SVE_c2`, `SVE_d`, the return off) against their build-2 and build-1 sources: every file that is not a log equal apart from timing-only files; the new events and lines as above, plus the entity line of the merged int (`station.pos`, round 41) and rule S's count (11.4).

| proof | m1218r43 | against |
|---|---|---|
| e7 at S48 | out 02:06:00, `sta_adopted` 04:04:30 (118.0 min), 404,075 right, 0 wrong | build 2 and m1218r43a: the same |
| e8 at the root S13 | `sta_adopted` 04:27:30 (141.0 min), 402,782 right, 0 wrong | the same |
| GAMB planted, day 146 | `sta_returned` 03:45:00 (105.0 min), at the held coordinate | build 2: the same |
| four stations planted, day 146 (new) | WTZR 03:02:00, POVE 03:10:00, LMMF 03:15:00, GAMB 03:35:00, each `sta_returned` | m1218r43a: the same |
| a second earthquake (e7x2b, 10 h) | adopted 04:04:30 (count 1) and 06:30:30 (count 2), 716,445 right, 0 wrong | the same |
| **d kept out by the variance test (new)** | `sta_unsettled` 05:06:00, reason `variance` (code 9.12 against 3.0), out to the end; 401,270 right, **0 wrong**; SZZ000SIM settled 2.34 cm, largest from 02:00 6.0 cm, never over 3 sigma | build 2: returned 04:35:30, then 363 wrong at S48 from 04:55:00 (SZZ 2.34 cm); with no verdict (SF) 511 wrong (2.44 cm); the outage Q1 0 wrong (2.35 cm) |
| c2, code clock step | `sta_unsettled` 05:06:00 (the lasting hold; variance also failing), 0 wrong | the same edge |
| **M1, e7 in the data (new to this list)** | `sta_adopted` 04:05:30, 404,018 right, 0 wrong | m1218amv: the same |
| **M3, a station drifting in the data through its proof (new to this list)** | `sta_adopted` 04:01:30 while drifting, 713,969 right, 1,055 wrong (after the return, 11.1) | m1218amv: the same |
| M2, a ramp of 4 cm an hour | `sta_adopted` 05:01:30 (53 minutes after the ramp), 717,092 right, 0 wrong | the same |
| warm resume after an adoption | 11.5: C1 to C4 pass, 154,314 held link-epochs 0 off; both refusals name their cause | build 2: the same |

d, the proof the variance test exists for, is the one change in behaviour: kept out from 02:06:00 to the end, it holds no wrong integer, against build 2's 363, and the users are as with the station out (Q1).

## 2026-12-18: continued in card SVD2

Round 44 and after (the window rules: rule K and the pull; a moving station's end; rule K's counting windows; the
pull's floor of moved; the eight-day table) continue in card
[SVD2](SVD2-STATION-VERDICT-RULES-K-AND-PULL.md), as this file approaches the 60 KB bar.

## 2026-12-21, 19:30: the station group of list A armed in the GPS and Galileo reference files

**Armed**, as one group, in the GPS and Galileo reference files (golden_field_refound, golden_sim_refound, golden_field_n143..n147_refound):

| key | value |
|---|---|
| `network.station_position_prior`, `network.station_position_sigma_h_m`, `network.station_position_sigma_u_m` (card [SPC](../network-vehicle/SPC-STATION-POSITION-CONSTRAINT.md)) | true, 0.001, 0.002 |
| `network.station_verdict`, `network.station_verdict_return` (this card) | true |
| `network.station_verdict_fraction`, `network.station_verdict_fraction_windows` (rule K, card [SVD2](SVD2-STATION-VERDICT-RULES-K-AND-PULL.md)) | true, 2 |
| `network.station_verdict_pull` (card SVD2) | true |

Unset in the GPS-only reference files: never run with GPS alone (250 runs checked), and read from the traces rule K would name 9
station-days there against 3 with two systems. The proven runs also wrote `network.station_position_frame` rate_nnt and the two walk rates
(`network.station_position_q_h_m2_s`, `network.station_position_q_u_m2_s`) 0; the reference files write them too, explicit at the loader's defaults.

By the author's words, "Yes, arm list A" (2026-12-21, 19:17, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/arming_A_1221/FOR_THE_AUTHOR_ARMING_A.md`, section "List A".

**Verified by** `D:/GnssProcessorSupport/gates/arming_A_1221/A_station.md` (runs on record):

| proof | result |
|---|---|
| simulator, no fault | 0 wrong integers; receivers fixed after 25.5 min with and without the group's prior |
| simulator, a station moved by 20 cm | 0 wrong integers against 6,216 (57,454 at the main reference station); back after 118 and 141 min, the move found within 2 mm across and 1 cm in height |
| simulator, a clock error of 1 ms (rule K) | 76 wrong integers against 2,493 |
| simulator, a drift of 2 cm an hour (the pull) | 0 wrong integers against 209 |
| eight 2026 days (143 to 147, 153 to 155), 256 receiver starts | median change 0.0 mm, the largest 2.6 mm with POHN apart (two of its starts 2.9 to 7.8 cm) |
| the same days, stations named | one in 432 station-days: MAJU, day 147, by rule K, out 91 min, most likely a false alarm; no receiver moved by over 1 mm |

**What the proof cannot show.** The eight days had no real station fault, so the benefit is shown on the simulator only. LCK4's proven
height comes out 7 to 9 cm low; its old coordinate is kept unless it moves sideways by over 2 cm. The group has not run beside
`network.coupling_absent_update`.

**To do.** The one rerun of the record (`A_rerun.md` in the same folder); the check that reports such a height (round 50b); the group
with GPS alone.

The proof that nothing else moved: `D:/GnssProcessorSupport/gates/arming_A_1221/commit/scope_A.txt` (14 reference files changed by
list A's keys alone; the frozen, BeiDou and retired files byte-equal). Branch `arm/list-A-2026-12-21`. No code changes, no loader default moves.

**2026-12-22, a to-do closed: the proof's phase bound on more stations.** 39 different observed proofs at 23 stations on file: largest phase ratio 0.282 (GAMB00PYF, day 146) for the bound of 0.38, largest
code ratio 0.45 for 3.0 (card SVD3, sixteenth part).
