# SVD: the station verdict: a whole station named faulty is barred from the datum roles and, confirmed, taken out

**STATUS**

- **id:** SVD
- **topic:** raim-qc
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the managing session's order of that day (build 1 approved after the design of the station-fault study). A station whose data go wrong as a whole (an antenna moved, a clock or code stepped, noise grown) reaches the products through every satellite it serves. Build 1 joins two armed instruments: RAIM's attribution makes a station suspect (barred as datum receiver and satellite host, data kept), the congruence screen confirms it out (its observations withheld from the next epoch). The return edge is build 2, behind its own key (section 8; proofs in section 9).
- **dates in the text:** 2026-12-17, 2026-12-18
- **knobs / posture:** new, default off: `network.station_verdict`; the test hook `network.station_verdict_plant`; build 2's `network.station_verdict_return`. No reference file armed (arming is the author's).
- **code:** build 1: branch `qc/station-verdict-2026-12-17` from `int/2026-12-01` at `2691aa2` (merged as c7bd836); build 2: branch `qc/station-verdict-return-2026-12-17` from c7bd836; worktree `D:/GnssProcessorSupport/worktrees/verdict`.
- **run dirs:** proofs `D:/GnssProcessorSupport/runs_sv17/` (build 1), `runs_sv2/` (build 2); the fault study `D:/GnssProcessorSupport/runs_sf17/`, `runs_sfq/`, `runs_fn17/`.
- **source:** the study and the design `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md` (sections 13 to 16 and their addenda); build records `D:/GnssProcessorSupport/gates/station_verdict_build1/`, `gates/station_verdict_build2/`.

**Outcome.** Open. The rule was read offline before any code: on 52 field networks (the networks of record and the rerun of 2026-12-17, days 143 to 147 and 153 to 155) it names no station; on the simulator it takes out a station moved by 20 cm or more within 1 to 6 minutes, and names none of the 5 cm moves. A 5 cm move at a host or the root holds wrong integers at the station and is named by nothing; that gap belongs to the station position prior (it is that instrument's size of error), not to a looser rule F. Open, not built: a code-only clock step (c2) and tenfold noise (d) hold wrong integers at the station and are named by neither rule; each needs an instrument of its own (section 7). It does not name a code step common to one signal (harmless), and it does not name a millisecond code clock jump or a tenfold noise burst, which hold wrong integers at the station: those need instruments of their own (STATION_FAULT_SPEC.md section 16.3). Build 1's proofs passed (section 3): the earthquake at a leaf and at the root is taken out 6 minutes after it starts with no wrong integer in the network or at the users and every user within 0.03 cm of the outage from 3.5 minutes; with no fault the products equal the reference to the byte on the simulator and on field day 146; a planted verdict equals the injector's outage. Build 2, the return (a still station-user proves the station's data; it returns cold at its held coordinate or at the position it settled at), is coded behind its own key (section 8) and its six proofs ran (section 9): a 20 cm earthquake at a leaf or at the root is adopted 118 to 141 minutes after the out edge, 0.9 to 1.0 cm high, with no wrong integer in the network or at the users; a second earthquake after the return is adopted again (count 2); a planted station with no move returns at its held coordinate; the adopted coordinate survives a warm resume, and a resume without the key is refused; with the key off the products equal build 1's to the byte. A station with tenfold noise passes the settle test and returns to hold wrong integers (item d again): the settle test reads stated sigmas, not the data.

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
