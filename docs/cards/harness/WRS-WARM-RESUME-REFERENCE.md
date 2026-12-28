# WRS: the warm network resume under the reference setup, as a development tool

**STATUS**

- **id:** WRS
- **topic:** harness
- **status:** open
- **summary:** Pre-registered 2026-11-21 on the author's order of that day (a warm resume "to quickly jump into a disturbed processing case"). Asks whether a network of today's reference setup (`config/golden/golden_{sim,field}_refound.json`: ring-by-ring integer fixing, the eq34 chain as phase datum, the float vehicle, the fixing built-in user) continues after a resume like the uninterrupted run, and what must cross the seam so that it does. Section 3 is the inventory of what crosses the seam today; section 4 fixes the seam test and its readings before any run; sections 5 and 6 name the fixes and the one-command start that follow. Result 2026-11-22 (step 2): not usable on both beds. The capture is side-effect free (the uninterrupted runs equal the reference baselines byte for byte) and every held link crosses the seam, but the resumed run then departs: 24 % of its held link-epochs wrong against truth on the simulator (the wind-up restart), 15 to 21 % fewer held links (cold slip detectors), clocks 4 to 11 mm median off, one code bias 0.45 m off on DOY 129 (a returning second code read as new), and the built-in fixing user cannot be saved at all. Steps 3 and 4 (2026-11-22): four saved memories built, default off (station memory section v4 with the wind-up accumulators, GF arcs, raw slip history and gross line-of-sight states; parked carries); the simulator reads equal after 30 minutes with two named exceptions, DOY 129 drifts from minute 50 through the uncarried per-station covariance (option C of card XRS), and the warm start proved sound on DOY 146 at 03:00 with the 03:11 event reproduced.
- **dates in the text:** 2026-11-21
- **knobs / posture:** the two reference files as they stand on `main` 52ae46e; the capture keys `network.state_snapshot_*` and restore keys `network.resume_*` that `scripts/event_leg.py` arms on a seed and a leg (section 4); no reference file, manifest or loader default changed.
- **code:** none at pre-registration; fixes on branch `net/warm-resume-2026-11-21` (worktree `D:/GnssProcessorSupport/worktrees/warmres`), every new key default off.
- **run dirs:** `D:/GnssProcessorSupport/runs_nom/` (`RAPID_RUNS_ROOT`; seeds `evseed_wr_<bed>`, legs `evleg_wr_<bed>_<arm>`); reports and tools `D:/GnssProcessorSupport/gates/warm_resume/` (`ORDER.md`, `REPORT_1.md`, `REPORT_2.md`, `tools/wr_grade.py`, `tools/field_table.py`).
- **source:** the author's words of 2026-11-21, relayed by the managing session (`D:/GnssProcessorSupport/gates/warm_resume/ORDER.md`); earlier resume records: cards [CRS](../../record/refound/CRS_leg_consumer_resume_2026-10-26.md), [CRS2](../../record/refound/CRS2_resume_hold_and_latches_2026-11-06.md), [NRF part 18](../../refound/NRF_network_ring_fixing_2026-11-14_part18.md) sections 125 to 125.5, [NRF part 19](../../refound/NRF_network_ring_fixing_2026-11-14_part19.md) sections 125.6 to 128, and the decision paper [XRS](../../record/refound/XRS_exact_resume_2026-11-19.md) (option A in stages, recommended, not yet ruled).

**Outcome.** A resumed network of the reference files departed at once (step 2: wrong-frame integers, cold slip detectors, satellites returning cold). With the wind-up accumulators, the slip channel's GF arcs and raw history, the gross line-of-sight screen and the parked carries saved (keys default off), the simulator's resumed run holds the uninterrupted run's integers from minute 30 apart from one satellite's frame, clocks within 1 mm; on DOY 129 it stays within a few millimetres for about 40 minutes, then the uncarried per-station covariance lets the clocks drift to about 6 mm. The one-command warm start (`scripts/warm_start.py`) gave a sound start on DOY 146 at 03:00 and reproduced the 03:11 E18 event exactly. Since 2026-12-27 a restarted network answers a slip in its first epoch and the receiver's own loss-of-lock flag from the first epoch on (no key): four slips planted there are answered at once, where the engine before put up to 21 mm into the product for ten minutes; the price is one or two good links let go for 15 minutes.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

A test of a response to a disturbance (an outage, a satellite clock step, a code-bias event) today starts from a cold network hours before the disturbance, because the network needs one to two hours to converge and to fix its integers. Does a run resumed from a snapshot written a few minutes before the disturbance continue like the uninterrupted run, under the reference setup as it stands, and if not, what must be captured and restored so that it does, within a stated time?

## 2. What exists

- **Snapshot and resume.** `networkWriteStateSnapshot` (`src/core/network/state/StateSnapshotWrite.cpp`) and `networkTryWarmResume` (`src/core/network/state/WarmResume.cpp`), cut into capture and restore groups with identical output (card NRF section 128); the order of the 25 restore groups is in `docs/onboarding/event_legs.md`.
- **The tool.** `scripts/event_leg.py`: `write-seed` arms every capture group (the chain section when the configuration runs the chain) and keeps a history copy of the snapshot every k emitted epochs; `null` and `make-leg` resume from one copy with every restore group armed; `chain-grade` compares a leg with its seed.
- **What the earlier records found.** Cards CRS and CRS2: the built-in consumer resumes at 1 to 7 cm once the phase-bias hold and the consumer's seed latches cross the seam. Card NRF sections 125 to 125.8, on beds near today's reference (the adopted configuration of NRF section 123, before `network.ring_fix.resume_response` and `network.code_pin_single_leg_hold` were armed): the chain section crosses the seam whole and every held link is held at the seam, but over the following hour the resumed run holds a turn-off integer on 8 to 15 links (16.6 % and 23.5 % of held link-epochs wrong on the two simulator beds, against 0 % and 8.2 % uninterrupted), because the wind-up accumulator restarts; the slip detectors start cold (a wide-lane burst at the second epoch, 208 geometry-free flags against 42 in 20 epochs). Card XRS (decision paper, open): option A, the exact discrete state in stages (wind-up accumulator, then slip history with the epoch clocks continued), is recommended; the chain keys stay off until it lands.
- **What is not known.** None of these runs used the reference files of 2026-11-19 and 2026-11-20, whose ring fix releases a held link at its own tracking break (`network.ring_fix.resume_response` = `release`), re-validates links entering the tree, and whose built-in user fixes integers.

## 3. Inventory: what crosses the seam under the reference setup (step 1)

Sources: the declared state tables (`net::kRunFields` in `src/core/network/state/RunFields.cpp`, the six entity field tables in `src/core/network/state/Entities.cpp`; 449 rows, parsed by `tools/field_table.py` into `tools/field_table.csv`), the capture and restore groups, the chain memory section (`include/network/state/ChainMemory.hpp`), the consumer snapshot (`include/realtime/RtStateSnapshot.hpp`) and card XRS section 3 for the per-station members that live in the station models outside the declared tables. "Seed" is what `event_leg.py write-seed` arms; every listed key is under `network.` unless named otherwise.

| # | State (owner) | Crosses the seam? | Write key / read key | If it starts cold after a resume: how long until it is back, and the products meanwhile |
|---|---|---|---|---|
| 1 | Shared carries: arc leveling carries, satellite records, constellation pivots, station wet-delay carries (records D, V, C, J, K, L, Z, Y, R, A, I, X) | yes, always | none | (carried) |
| 2 | Clock-anchor and phase-anchor frame, held clock frame | yes, with the keys (seed and leg arm them) | `state_snapshot_frame_capture` / `resume_frame_restore` | Re-election of anchors; a frame jump at the seam (records RESUME-FRAME-RESTORE) |
| 3 | Coupling regressors and dense border of the restored carries | yes, with the keys | `state_snapshot_coupling_capture` / `resume_coupling_restore` | A one-epoch diagonal fold, an unsignalled phase-bias re-realization the consumer integrated into about 2 m (RESUME-DENSE-BORDER-E2) |
| 4 | eq34 tree tables, code-bias datum memory | yes, with the keys | `state_snapshot_datum_capture` / `resume_datum_restore` | Re-referenced tree, code-bias datum re-decided (RS-3 to RS-5) |
| 5 | Emit re-base layer | yes, with the keys | `state_snapshot_emit_capture` / `resume_emit_restore` | Phase-bias levels re-based at the first emit |
| 6 | Station layer: receiver code-bias carry, per-line-of-sight deviation entries | yes, with the keys | `state_snapshot_station_capture` / `resume_station_restore` | Receiver code biases re-seeded from code |
| 7 | Canonical-signal latch per station | yes, with the keys | `state_snapshot_signal_capture` / `resume_signal_canon_restore` | Re-decided; inert under the reference's `priority` rule unless a station's signal set changed |
| 8 | Emit-side phase-bias hold | not armed in the reference files (`emit_pb_hold` false) | `state_snapshot_hold_capture` / `resume_hold_restore` | (not applicable) |
| 9 | Chain memory section: the chain's tree memory (vertices seen, roots, root receiver phase-bias targets, pinned lives of tree edges, anchor ages), leveling re-level stamps, satellites' code-reference events, the topology ledger; the ring fix's memory (links with held integers, streaks, decision stamps, monitor and near-null guard state, last tree times, certified edges, settled sets and waits, cascade links, untied moves, the two hand-offs); the emitter's held-value state (step baselines, unsettled flags, continuity guard); the broadcast group-delay latch | yes, with the keys; section fingerprinted on its own; ledger rows UNVALIDATED | `state_snapshot_chain_capture` / `resume_chain_restore` | Measured as the matched null of NRF 125.5: the first hold at the 31st epoch (the ring fix's 600 s window and 10 epochs of persistence), half the held count after about 1 h, 0.81 to 0.93 of it after 1 h; phase biases a median 2.9 to 7.4 m off the uninterrupted run from the first epoch (a new integer datum), 166 discontinuity counters bumped on DOY 147 |
| 10 | Ring fix run counters and the near-null monitor's measure-only state | no, by design | none | Reporting only: each leg counts its own |
| 11 | Accumulated phase wind-up per station and satellite (`GnssCorrections::prev_windup_` in each station's model) | **no** | none | Never comes back on a live arc: an arc whose accumulator passed half a cycle since it began sits a whole turn off until it restarts after a 300 s gap (3.2 % of arcs at hour 2 of DOY 147, 11.7 % on average after hour 2, peak 19 %). Restored held integers and carries are a turn off in the resumed run's frame (XRS section 2) |
| 12 | Slip detectors: wide-lane arc statistics and group memories, geometry-free jump arcs, raw slip history (previous epochs, gap evidence, step scales, LLI credibility), IF triple-difference chains | **no** | `resume_slip_warmup_ep` (UNVALIDATED, not armed by the legs) holds the wide-lane drain diagnostic-only for K epochs | 1 to about 22 epochs; meanwhile a wide-lane burst at the second epoch (58 slips and 48 re-hosts on a 60-station bed), the geometry-free jump test without its noise scale (208 flags against 42 in 20 epochs, each freeing a band pair), gap re-entries across the seam unseen |
| 13 | Processed-epoch clocks (`counters.n_loop_epochs`, the slip channel's epoch index, the roster's epoch count, each station's IF-detector call counter) | **no** | none | Restart at 0 for the whole leg: saved stamps counted in the writer's epochs read wrongly (the chain's pinned lives have a one-off rule for this; carries' birth stamps and the arc ledger's gap ages do not) |
| 14 | Per-station covariance block, column order, linearization points | **no** (only the receiver code-bias `x_lin`, KEEP_OFF) | `state_snapshot_rxcb_lin_capture` / `resume_rxcb_lin_restore` (refused under `rx_code_bias_datum`) | Rebuilt at the first harvest; the first fold runs per entry, not joint. Float differences of 0.3 to 0.8 mm median at the first epoch, growing to 7 to 35 mm over an hour, largest 0.6 m at the second epoch on the simulator beds (NRF 125.5, 125.6) |
| 15 | Network-level members on the solve path declared ColdStart: receiver phase-bias carry (`Station:rpb`), phase-colour carry (`Los:pc`), gross line-of-sight state, admission records, arc ledger (`Arc:ledger`, read by the chain's kept row) | **no** | none | Re-warm from the leg's own epochs; size of the effect not measured separately (XRS section 3) |
| 16 | Other ColdStart run memories (readmission bookkeeping, clock-level and URA windows, residual and census event memories, AR lattice and suspect lists of the retired lane layer) | no | none | Reporting, or rules not armed in the reference files |
| 17 | Built-in user: the float filter (state and full covariance), the four seed latches, the stream-continuity baselines | yes, with the keys | `closed_loop.state_snapshot` + `realtime.state_snapshot_latch_capture` / the leg's `realtime.state_snapshot_path`, scope `full`, `realtime.state_snapshot_latch_restore` | (carried; CRS2: resumes at 1 to 7 cm on float users) |
| 18 | Built-in user: the integer resolver's own state (the fixed set, hold bookkeeping, epoch counters) | **no** (the consumer snapshot has no such record) | none | The fixing user re-decides its integers from the restored float; measured in section 4 |

**A finding of the inventory.** The declared tables call the ring fix's memory (`carry.ring_fix.links` and the 14 rows after it) and nine chain fields (`SatSignal:eq34_tree_seen`, `eq34_tree_root`, `emitted_anchor`, `emitted_anchor_s`, `Station:eq34_tree_seen`, `eq34_tree_root`, `eq34_root_rpb_target`, `Arc:eq34_pin_life`, `anchor_arc_age`, `Satellite:code_ref_event_s`, `Station:topo_prev_tie`, `Los:topo_prev_kind`) `ColdStart`, "not in the snapshot", while the chain memory section writes and restores them when its two keys are armed. The run-end reach table therefore misreports them. The declaration needs a class for "carried by a fingerprinted section under a key"; section 5 owes it.

## 4. The seam test (step 2), fixed before any run

**Engine.** One Release build of `main` 52ae46e from the worktree (`gnss_processor_wr0.exe`, sha256 recorded with the result), run as a renamed copy. Every build and run through the machine's gate (`slots.py run --who resume --priority 5`).

**Beds.** Simulator first: `config/golden/golden_sim_refound.json` (60 stations, truth, built-in user SZZ000SIM, start 00:30:15). Then one observed day: `config/golden/golden_field_refound.json` (DOY 129, 58 stations, built-in user WTZZ00DEU).

**Runs, two per bed (four in all).**
- U, the uninterrupted run: `event_leg.py write-seed --name wr_<bed> --base <reference file> --hours 6 --interval-ep 360` (the simulator adds the 00:30:15 start). The seed configuration is the reference file plus every capture key, a snapshot history copy every 360 emitted epochs (3 h) and traces; the captures write files and change no product.
- L, the resumed run: `event_leg.py null --seed-run evseed_wr_<bed> --snapshot-ep 361 --epochs 359` (the snapshot at emitted epoch 361, about 3 h after the first emit, resumed to the end of U), every restore key the tool arms, the chain section included.
- The seam lies at hour 3 of 6, as the project's rule asks of a claim (hour 1 is start-up).

**Grading** (`tools/wr_grade.py`, over L's epochs, in 10-minute bins from L's first epoch, 18 bins):
- G1, products in datum-invariant terms: per epoch and per constellation, for the clocks, each code-bias signal and each phase-bias signal, the differences L minus U with their median over the satellites removed (a between-satellite difference against the median satellite, free of any one reference satellite); per bin, the median of the epoch medians and the largest value; phase biases also wrapped to the signal's wavelength (a whole-cycle offset is an integer-datum difference that a fixing user absorbs). Keys present in one run only are counted.
- G2, held links (ring fix trace, state `held`, keyed by station, satellite and pair): link-epochs held in both with the same integers, in both with other integers (the whole-turn class, an equal shift on both bands, apart), in U only, in L only.
- G3, the simulator's truth audit: held link-epochs `right` and `WRONG` in each run, as the trace grades them (each run in its own wind-up frame, which is the frame of its own products).
- G4, the built-in user: the median 3D error per bin in each run and the median number of fixed ambiguities.

**A bin is "equal" when all of these hold:** G1, clocks and code biases with an epoch median of at most 1 mm and a largest value of at most 10 mm, and phase biases wrapped the same; G2, link-epochs held in one run only at most 1 % of U's held link-epochs in the bin, and none held by both with other integers; G3, L's WRONG count not above U's; G4, the user's medians within 5 mm.

**Readings, fixed before the runs:**
- **"identical"**: `products.txt` byte for byte equal over L's epochs and the held sets equal at every epoch.
- **"equal after N minutes"**: every bin from minute N to the end of the leg is equal; N is reported with the states still converging before it. N at most 60 minutes makes a warm start usable as asked (a start one hour before a disturbance at worst).
- **"not usable"**: a bin in the last two hours of the leg (minutes 60 to 180) is not equal, or L ends with more truth-WRONG held link-epochs than U, or a run fails; the state that breaks is named from the traces.

**Expected from the earlier records, stated so the result can contradict it:** not usable on the simulator through G2 and G3 (the whole-turn class of the wind-up accumulator), and through G1 on the phase biases unless the wrapped values agree; the user (G4) unknown, since no earlier record resumed a fixing user.

## 5. The fixes (step 3), as planned before the result

Each fix is a capture key and a restore key, both default off, with ledger rows, unit tests, identical output when off, and counters at both edges of the seam (a returning receiver or link is a re-coupling, never a first sighting). In XRS's order, after the reading of section 4 names what breaks:
1. S1, the wind-up accumulator: a station memory section of the snapshot with its own fingerprint (`network.state_snapshot_station_memory_capture` / `network.resume_station_memory_restore`, the names XRS fixed), every saved entry restored verbatim so that the existing horizon and gap-bridge rules decide continue, bridge or restart as in the uninterrupted run, and a restart enters the restart ledger.
2. S2, the slip detectors' history and the processed-epoch clocks continued (XRS remedy R1), only as far as the reads after S1 still show their effect.
3. The declaration of the chain-carried fields (section 3, the finding), and any member the reads of section 4 show missing.

## 6. The one-command start (step 4), as planned

One command that takes a reference file, a day, a start time and an end time, finds or writes the seed snapshot just before the start, resumes from it with every restore key, and prints the checks that say the start is sound (the section counts restored and refused, held links at the seam against the seed's, no first sighting at the seam, the seam distances of section 4's G1 at the first epochs). Written up as a page under `docs/onboarding/`. First use: 26 May 2026 (DOY 146), a start at 03:00 UT for the event at 03:11 UT (the network holds E18's code bias while one of its signals is seen by a single receiver), from the network run `D:/GnssProcessorSupport/runs_nom/_rap_agu_final24_n146`.

## 2026-11-22: the seam test, step 2 (result)

**Runs.** Engine `gnss_processor_wr0.exe` (main 52ae46e built in the worktree; sha256 `ddec8fb2e9da2c341f84695b3d63092fd33cece89caa46e2a45e21108e26e04f`, in `D:/GnssProcessorSupport/gates/warm_resume/exe/`). U: `runs_nom/evseed_wr_s` and `evseed_wr_f` (6 h, every capture key, snapshot copies at emitted epochs 1 and 361). L: `runs_nom/evleg_wr_s_L` and `evleg_wr_f_L` (null legs from epoch 361 to U's end, 359 and 359 common epochs, every restore key the tool arms). Every run exit 0. Grades: `D:/GnssProcessorSupport/gates/warm_resume/grades/wr0_{s,f}.txt` (`tools/wr_grade.py`).

**Capture is side-effect free.** Both U runs write `products.txt` byte-identical to the reference baselines `runs_irm/_rap_n20_s_6` and `_rap_n20_f129_6`; the simulator's truth audit reads the baseline's counts (406 237 held link-epochs right, 0 wrong).

**At the seam.** The chain memory section is restored on both beds (fingerprint `00da7961adcb6b0c`; 3912 and 3823 entity lines). At L's first epoch every link U holds is held by L with the same integers (640 of 640 and 562 of 562), and the products' between-satellite differences are below a millimetre median (clocks 0.23 and 0.44 mm, largest 1.3 and 10 mm; phase biases 0.36 and 0.17 mm, largest 6.4 and 16 mm). On the simulator 158 of the 640 held links are already wrong in L's own wind-up frame.

**Over the leg** (10-minute bins, last hour): simulator clocks 3.1 to 4.6 mm median, 17 to 22 mm at the 95th percentile; phase biases wrapped 3.5 to 4.6 mm median; held link-epochs held by U only 15 %, held by both with other integers 660 to 740 per bin, all of the whole-turn class; truth audit over the leg, L 153 850 right and 48 896 wrong held link-epochs, 148 wrong decisions (U 406 237, 0, 0). DOY 129: clocks 10 to 11 mm median, 72 to 74 mm at the 95th percentile; phase biases wrapped 18 to 21 mm median; held by U only 21 %; held by both with other integers 790 to 810 per bin (570 whole-turn, 220 other); G25 C1W's code bias 0.451 m off from TOW 270930 to the end. The built-in user starts cold in every leg (below): 3D medians 3 to 33 cm against 1 to 4 cm (simulator) and 3 to 24 cm against 1 to 5 cm (DOY 129).

**Mechanisms.** (1) The wind-up accumulator restarts at the seam (section 3, row 11): the whole-turn class and the truth audit's wrong share. (2) The slip detectors start cold (row 12): in the first 10 minutes of the simulator leg 55 wide-lane slips, 179 common-band flags, 20 slip deseats and 133 ring fix releases against 0, 7, 0 and 32 in U; the released links do not all return. (3) A returning second code reads as a first sighting (a row the inventory missed): the per-station companion memory (`NetStation::scc_isc_seen`, `scc_cells_prev`, ColdStart) is not saved, so when G25's C1W companion rows open at minute 14 in both runs, L seeds the code bias as new and keeps a level 0.45 m away. (4) The built-in user cannot be saved under the reference setup (row 17 corrected): the consumer snapshot refuses the differenced user's state layout at every write ("dynamic index 4 ('G05') does not tile the dynamic block [20..70)"), so 0 consumer snapshots are written.

**Reading, as registered: not usable** on both beds. Every bin of minutes 60 to 180 misses G1, G2 and G4, and the simulator misses G3.

**Corrections to section 3.** Row 17: the built-in user does not cross the seam under the reference setup (the differenced user's layout is refused by the consumer snapshot). New row: per-station second-code companion memory (`scc_isc_seen`, `scc_cells_prev`), ColdStart; cost on DOY 129: a 0.45 m code-bias level on one satellite for the rest of the leg.

## 2026-11-22: correction to mechanism (3) of the step 2 result

Mechanism (3) above names the wrong state. The per-station second-code companion memory (`NetStation::scc_isc_seen`, `scc_cells_prev`) is measure-only: it writes edge events and a reseed counter and reaches no estimate. The traces of DOY 129 at TOW 270870 show the cause: G25 returns after a gap of 3330 s (it set 55 minutes before the seam). U re-admits it (`READMIT readmit gap_ep=111`) and seeds its clock and its three code biases from the carries parked at its departure (`seed_clock`, `seed_code_bias` C1C, C1W, C2W, all held by the seed check); L reads it as a first sighting (`TOPOLOGY col_added` for its clock, code-bias and phase-bias columns, then `cta_decouple`), because the snapshot leaves every parked carry out by design (`captureSharedCarry`, "a seam inside a satellite's absence loses its seed, and the satellite returns cold") and the satellites' re-admission memory (`readmit_last_seen_ep`) is ColdStart. Section 3 gains this row: parked clock and code-bias carries of departed satellites and their re-admission memory, not saved; cost: every satellite that sets before the seam and returns after it inside the 3900 s seed horizon returns cold, its code-bias levels free to settle elsewhere (0.45 m on G25 C1W on DOY 129). The companion row added above is withdrawn.

## 2026-11-22: step 3, the fixes and their seam tests

**What was built** (branch `net/warm-resume-2026-11-21`, commits 985125a and b2b4ac5; every key default off, ledger rows UNVALIDATED; unit cases in `tests/network/test_station_memory.cpp`):
- `network.state_snapshot_station_memory_capture` / `network.resume_station_memory_restore`: a station memory section of the snapshot (`network/state/StationMemory.hpp`, its own fingerprint) with every station's wind-up accumulator exactly as kept (S1), then the slip channel's processed-epoch counter and the GF arc-jump arcs (format v2), then the raw slip history (format v3, section below).
- `network.state_snapshot_park_capture` / `network.resume_park_restore`: the parked clock and code-bias carries of departed satellites (DP rows) with their park stamps, their satellites marked as seen before (the correction above).
- `scripts/event_leg.py` arms the captures on seeds and the restores on legs; the legs below also arm `network.resume_slip_warmup_ep` 5 (an existing key, UNVALIDATED) against the cold wide-lane burst.

**Capture side-effect free, keys off identical.** Every seed written with the new captures (engines `wr1`, `wr2`) writes `products.txt` byte-identical to the base seeds of step 2 (and so to the reference baselines). The unit suites of the snapshot, resume, chain, fingerprint pins and wind-up continuity pass on each engine (284, then 287 cases); the fingerprint pins are unchanged.

**Engines and runs.** `wr1` = S1 (sha256 `ce1dd76f…0e9e57`), `wr2` = S1 + GF arcs + slip counter + parked carries (sha256 `7ba3fcfe…c5a9a3`), both in `D:/GnssProcessorSupport/gates/warm_resume/exe/`. Seeds `runs_nom/evseed_wr{1,2}_{s,f}`, legs `evleg_wr{1,2}_{s,f}_L`, as in step 2. Grades `grades/wr{1,2}_{s,f}.txt`; the grader now also counts the whole-turn differences that shift every common link of one satellite alike (a difference of that satellite's integer frame, absorbed by its phase biases).

**The simulator.** Last hour of the leg (bins 12 to 17), step 2 against `wr1` against `wr2`: clocks median 3.1 to 4.3, 0.75 to 0.92 and 0.75 to 0.92 mm, 95th percentile 17 to 22, 2.3 to 2.5 and 2.2 to 2.5 mm, largest 24 to 27, 8.7 to 10 and 8.7 to 10 mm; phase biases (wrapped) median 3.5 to 4.6, 1.5 to 1.8 and 1.5 to 1.8 mm, largest 48 to 69, 16 to 19 and 16 to 19 mm. Held link-epochs held by one run only per bin: 1 860 to 2 050, 150 to 290 and 23 to 80; held by both with other integers: 660 to 740 (all the wind-up turn class), 220 to 275 and 200 to 275 (all one satellite's frame: E02, re-decided at its return at TOW 276750 in a frame one cycle away on both bands). With S1 every held link carries the uninterrupted run's integers until E02's return. The truth audit cannot grade a resumed leg: it opens its own truth branches at the leg's first sighting (`ringFixTruthObserve`), so with the accumulators restored it counts the uninterrupted run's integers as wrong (158 of 640 at the first epoch, the same integers the uninterrupted run holds, graded right there); read frame-free, the leg's held integers equal the uninterrupted run's, which the audit grades right, except the E02 frame. The built-in user starts cold in every leg and comes within about 2 cm of the uninterrupted run's user from minute 70.

**DOY 129.** Last hour, step 2 against `wr1` against `wr2`: clocks median 10 to 11, 5.8 to 6.9 and 4.8 to 6.1 mm, 95th percentile 73 to 77, 66 to 73 and 69 to 74 mm; phase biases (wrapped) median 17 to 21, 10.5 to 13.4 and 7.8 to 8.7 mm; G25 C1W 0.45 m, 0.45 m and gone (largest code-bias difference 52 mm under `wr2`); held by one run only 2 340 to 2 510, 870 to 1 030 and 130 to 220; held by both with other integers 720 to 810, 480 to 545 and 187 to 214. The remaining divergence starts at minute 50 at BSHM00ISR: at TOW 273240 the leg sees G13 re-enter after a gap it cannot measure (`arc_resume unmeas_fresh`, refloat), because each satellite's last raw row before a gap is not saved; the uninterrupted run measures the step across the gap. From minute 70 BSHM00ISR's links differ by a whole cycle on every satellite alike (a receiver frame). The built-in user (cold) is within 3 mm of the uninterrupted run's from minute 100.

**Reading so far, against section 4's bars:** not yet "equal after N minutes" on either bed. On the simulator under `wr2` the clocks meet G1 from minute 90 (median under 1 mm, largest under 10 mm) and the held links nearly meet G2, but the phase biases' median (1.5 to 1.8 mm) misses the 1 mm bar, E02's frame misses G2's "no other integers", G3 is unreadable on a resumed leg (the audit's frame), and G4 misses through the cold user. The raw slip history is the next state (section below).

## 2026-11-22: step 4, the warm start proved on DOY 146 at 03:00

`scripts/warm_start.py run --base runs_nom/_rap_agu_final24_n146/arm.json --start 03:00 --end 04:00 --name wr2_n146 --exe gnss_processor_wr2.exe --margin-min 30 --gate`: the seed `runs_nom/evseed_wr2_n146` (00:00 to 03:30, a snapshot copy at emitted epoch 360, 02:59:30; 7.5 min of wall on the shared machine) and the leg `evleg_wr2_n146` (03:00 to 04:00, 2.9 min). The checks: C1 to C4 PASS (657 of 657 held links with the same integers at the leg's first epoch, no topology event at the seam, the chain and station memory sections restored); C5 over the 60 epochs both runs hold (03:00 to 03:30): clocks median 0.77 mm, largest 16.6 mm; code biases median below 0.01 mm, largest 2.3 mm; phase biases (wrapped) median 1.28 mm, largest 37.5 mm. "start SOUND". The event the use case names happens in the leg as in the seed: at TOW 184290 (03:11:30) both open the single-station code pin for E18 with the same values ("C1C held; C5Q parked (pair C1C+C5Q); held at -1.1866 m; parked at -2.1279 m"), the same re-host PARK00AUS to MAC100AUS and the same held integers (149, 129).

## 2026-11-22: corrections to the step 2 result

Read against `grades/wr0_f.txt`, two ranges of the step 2 result for DOY 129's last hour are corrected: the clocks' 95th percentile is 73 to 77 mm (not 72 to 74), and the link-epochs held by both with other integers are 720 to 810 per bin (whole-turn 470 to 580, other 208 to 251), not 790 to 810. The simulator's clock median of the last hour is 3.1 to 4.3 mm (not 3.1 to 4.6). The reading is unchanged.

## 2026-11-22: step 3 continued, the raw slip history and the gross line-of-sight screen (engines wr3 and wr4)

**Built** (commit e539d11 and the commit of this section): the station memory section's format v3 carries each station's raw slip history (`RP` previous rows with their epoch, `RS` per-signal records, `RH` step scales and LLI credibility), and v4 adds the gross line-of-sight screen's states (`GL` per line of sight: streaks, declaration, cold-bound flag; `GT` per station). Unit cases with every member at a value of its own; 306 of 319 (v3, 13 fixture-gated skips) and 198 of 198 (v4) pass with the snapshot, resume, chain and fingerprint-pin suites; both lints pass. Engines `wr3` (sha256 `e373baab…a5b1dc`) and `wr4` (`bc994bcc…51c29d`). Seeds `runs_nom/evseed_wr{3,4}_{s,f}` write products byte-identical to step 2's; legs `evleg_wr{3,4}_{s,f}_L` with the slip warm-up of 5 epochs, as `wr2`'s.

**The raw slip history changes nothing on these beds.** Both `wr3` legs write `products.txt` byte-identical to the `wr2` legs, with 7001 raw history lines restored on DOY 129. The re-entry at BSHM00ISR at TOW 273240 named in the `wr2` reading happens in the uninterrupted run too (the same one-epoch gap with LLI, `arc_resume unmeas_fresh`): it was not the trigger, and that attribution is withdrawn.

**The gross line-of-sight screen.** On DOY 129 the seed carries 897 line-of-sight states at the snapshot, 8 of them declared. With them (`wr4`) the field leg's clock differences at the 95th percentile fall from 69 to 74 mm to 36 to 40 mm in the last hour; the medians stay at 5.5 to 6.6 mm (phase biases wrapped 7.5 to 8.8 mm), held link-epochs in one run only 186 to 244 per bin, held by both with other integers 168 to 199 per bin (BSHM00ISR's links shifted alike on every satellite from minute 60). The simulator leg is byte-identical to `wr3`'s (no line of sight declared at its snapshot).

**What remains, by the traces.** On DOY 129 the clock differences grow from the first bins without a discrete event (median 0.8, 1.8, 2.5, 2.8 and 3.5 mm over the first 50 minutes), which is card XRS's stated remainder of option A: the per-station covariance block and column order are not carried, so the first folds after the seam run per entry and the floats depart slowly; through them decisions near a gate's edge fall on other epochs. The other ColdStart members of the solve path (receiver phase-bias carry, phase colour, admission records, arc ledger) and the wide-lane detector's arc statistics and IF chains are also still cold.

## 2026-11-22: the reading of steps 3 and 4

**Simulator (engine `wr4`, the same as `wr2` and `wr3` there): "equal after 30 minutes" on the held links and the clocks, with two named exceptions.** From minute 30 to the end of the leg, link-epochs held in one run only are 0 to 80 per bin (at most 0.6 % of the uninterrupted run's, within G2's 1 %) except minutes 70 to 80 (291, 2.2 %), the clocks meet G1 from minute 110 (median 0.75 to 0.92 mm, largest 8.7 to 10.0 mm), and every held link carries the uninterrupted run's integers except E02's, whose frame is one cycle away on both bands after its return at minute 80 (G2's "no other integers" missed by that satellite, 200 to 282 link-epochs per bin). Missed as registered: the phase biases' median (1.4 to 1.8 mm against the 1 mm bar), G3 (the truth audit opens its own branches at the leg's first sighting and cannot grade a resumed leg; frame-free, the leg's integers are the uninterrupted run's), and G4 (the built-in user cannot be saved and starts cold; it comes within about 2 cm from minute 70).

**DOY 129 (engine `wr4`): not usable as a continuation beyond the first 40 minutes.** Held links agree to within about 2 % of link-epochs per bin, but the clocks drift to 5 to 7 mm median and 36 to 40 mm at the 95th percentile from minute 50 on, through the uncarried per-station covariance.

**DOY 146, the use case (engine `wr2`): a sound start.** Checks C1 to C4 pass, the 30 minutes both runs hold differ by 0.77 mm median in the clocks, and the 03:11 event reproduces in the leg with the same values (step 4 above).

**What this means for the tool.** A warm start from `scripts/warm_start.py` is a sound development start for a disturbance within about 30 minutes of the seam on observed data (the products then sit within a few millimetres of the uninterrupted run's and every held integer is the same), and within hours on the simulator. A test reads the event leg against a null leg from the same seed (repeatable), not against the uninterrupted run. Not carried and owed (option C of card XRS, the author's decision): the per-station covariance block and column order, and the solve-path memories listed above. The built-in fixing user's snapshot defect lies in the user engine.

## 2026-11-22: step 4 on the final engine wr4

The same command with `--name wr4_n146 --exe gnss_processor_wr4.exe` (seed `runs_nom/evseed_wr4_n146`, leg `evleg_wr4_n146`): C1 to C4 PASS (657 of 657 held links with the same integers at the first epoch, no topology event at the seam, chain and station memory sections restored); C5 over 03:00 to 03:30: clocks median 0.65 mm, largest 16.7 mm; code biases largest 2.3 mm; phase biases (wrapped) median 1.12 mm, largest 37.9 mm; "start SOUND". At TOW 184290 seed and leg open the E18 single-station pin with the same values ("C1C held at -1.1866 m; C5Q parked at -2.1279 m"). Reports: `D:/GnssProcessorSupport/gates/warm_resume/REPORT_1.md` and `REPORT_2.md`.

## 2026-11-22: the seed's group-delay latch (the managing session's note 2)

**The managing session's check** (`D:/GnssProcessorSupport/gates/warm_resume/manager_NOTE_2.md`, script `manager_check/manager_warm_check.py`): the resumed hour 03:00 to 04:00 of DOY 146 (`evleg_wr4_n146`) against the poster's day-long network `runs_nom/_rap_agu_final24_n146` holds the same 55 458 records; clocks differ by 0.40 to 1.60 mm in the median per 10-minute bin (largest 8 to 19 mm, G09); with each key's constant removed, phase biases 0.3 to 1.5 mm and code biases 0.0 mm in the median (3.3 mm at most). At 03:11:30 E18's C5Q and C5X code-bias records stop in both, C1C is -1.1866 m in both with the same counter step.

**Finding: a seed is the long run up to one ionosphere-like constant per satellite.** The seed's `products.txt` is not a prefix of the day-long run's (216 906 of 219 098 lines differ from the first record on). The broadcast group delay that pins each satellite's geometry-free code bias is latched once per run over its processing window (`ApplicationNetworkSetup.cpp`, `NetworkSbasis::latchBroadcastGroupDelays(nav, setup.window_t0_s, setup.window_t1_s)`), and Galileo's broadcast value changes within the day: E04 on 26 May 2026 carries -5.5879 ns until 05:20, -4.1910 ns from 05:30 to 17:10 and -5.3551 ns after; the day-long run latched -4.1910 ns (first C1C code bias -1.2564 m), the 3.5 h seed -5.5879 ns (-1.6752 m). 88 of 216 code-bias keys differ by a constant above 1 cm (up to 0.876 m), the phase biases by the opposite constant; the clocks agree to 0.1 mm over the 3.5 hours, and the biases to 0.1 mm (95th percentile, largest 2.6 mm) with each key's constant removed. A leg restores its seed's latch with the chain memory section (lines `GW`, `GD`), so a leg equals its seed and not the long run. Rules, also on `docs/onboarding/warm_start.md`: a user, an ionosphere file or a comparison stays inside one seed and its legs; a leg is compared with a long run in clocks as they are and in biases only with each key's constant removed.

**What a seed equal to the long run would take (not built).** The latch would have to be formed over the long run's window instead of the seed's own. One way: a key, for example `network.gf_latch_window_s` (default 0: the run's own processing window), read in `src/core/config/GnssConfigLoadNetwork.cpp` with its getter in `include/config/GnssConfig.hpp` and a ledger row, which `src/core/network/driver/ApplicationNetworkSetup.cpp` uses only for the latch call (`latchBroadcastGroupDelays(nav, window_t0_s, window_t0_s + gf_latch_window_s)`), leaving the processing window that the epoch loop, the coverage tallies and the broadcast clock a priori read unchanged; `scripts/event_leg.py write-seed` and `scripts/warm_start.py` would set it from the base configuration's own `processing.max_duration_s` (86 400 s for `_rap_agu_final24_n146`), and the chain memory section's `GW` line would then name the long run's window. The key would enter the snapshot's fingerprint (the latch shapes every code bias). The test: a 3.5 h seed with the key against the day-long run, `products.txt` identical over the seed's epochs. It is a look-ahead of the latch over the hours the seed does not process, the open question of card [CGL](../../record/refound/CGL_causal_group_delay_latch_2026-11-18.md) (a causal latch held from its first use), whose design extends the same `GD` lines; the choice between matching the long run and a causal latch is the author's.

## 2026-11-22: the four memory keys armed by default in the two tools (the author's adoption)

The author adopted the warm start on 2026-11-22 ("Nice work! Adopt all improvements.", relayed by the managing session). `scripts/event_leg.py` and through it `scripts/warm_start.py` arm the four memory keys by default, as they have since commit 985125a: on a seed, `network.state_snapshot_station_memory_capture` where `estimation.accumulate_phase_windup` is on and `network.state_snapshot_park_capture` where `network.readmit_seed_horizon_s` is above zero; on a leg, `network.resume_station_memory_restore` and `network.resume_park_restore` where the seed wrote the matching section, with `--no-station-memory-restore` and `--no-park-restore` for the null legs. The four keys stay off in the loader and in the reference files; their ledger rows are unchanged. The warm-start page says the same (`docs/onboarding/warm_start.md`, "What crosses the seam").

## 2026-12-27, 13:45: no slip test could answer in the first epoch after a resume; mended

**Found** by the library of saved states (`D:/GnssProcessorSupport/warm/47879cf`), whose check C3 refused day 143: at 03:00:00 the geometry-free phase of CAS100ATA G20 jumps by 0.54 m, 4 and 5 cycles on L1 and L2. The uninterrupted run releases the
held integers in that epoch. The start from 02:59:30 reports the same jump with the action `no_arc` and holds 94 and 73 cycles to its end (21 of 21 epochs). The two slips nearly cancel in the ionosphere-free phase, so the satellite's clock moves by
under 1 mm and nothing contradicts the hold later. Runs kept: `D:/GnssProcessorSupport/warm/findings/slip_at_the_first_epoch_GE_n143`.

**Cause.** The answers of the four slip tests (wide lane, ionosphere-free step, geometry-free jump, three carriers) walk the station's live ambiguity columns. The snapshot does not hold them and the epoch builds them only after the slip scan, so the walk
finds nothing. The wind-up restart and the gap re-entry look at the carried arcs when a column is missing and are not affected. A live restart has the same defect.

**Mended** (`passALendResumedArcs`, `network/slip/PassASlipDrains`). For the length of the four tests, the first scan after a resume borrows the arcs of the last epoch: those the leveling carry stashed then, and the pinned edges of the phase tree. They
are taken back before anything else reads the maps. No key: a run that was not resumed is not touched. Not covered: a restart of arcs that the earthquake response decided at the last epoch before the snapshot (routes B and C).

**The proof, and its forecast (before any run):**

| start of 30 minutes, engine before against after | forecast |
|---|---|
| day 143, two systems, from 02:59:30 | G20 at CAS1 released at 03:00:00 with cause slip, as in the uninterrupted run; E28 at CAS1 freed too, which the uninterrupted run does not do; links held at 03:00:00: 620, all among the twin's 621 |
| day 146, two systems | **one good arc freed:** SCTB00ATA E27, held. The start flags it and the uninterrupted run does not (below). Its hold comes back within 30 minutes; every integer common to both is the same |
| simulator, two systems | the same bytes (no slip flagged at 03:00:00) |
| day 146 with a stop of 10 minutes (start at 03:10) | the same bytes but for arcs a test flags at 03:10: at most 3 |
| simulator, not resumed, 20 minutes | the same bytes |

**What the mend does not cure: the jump test knows less in the first epoch.** Its ionosphere-free part needs the detector's values of the epoch before, which the snapshot does not hold, so it judges by the geometry-free phase alone (`if=0` in the event)
and flags a little too often: SCTB00ATA E27 on day 146. With the mend such an arc is freed. That is the safe side: a freed hold is decided again after its window, a wrong hold stays. Seen in three starts: three flags, of which the uninterrupted runs
confirm one (CAS100ATA G20) and not the other two (SCTB00ATA E27, CAS100ATA E28). The cure is the ionosphere-free step's memory in the snapshot's station section, a change of its format.

**A second hole, found before any run (day 145, refused by the same check).** At 03:00:00 the receiver at LEIJ00DEU reports a loss of lock on G25, G29 and G32. The uninterrupted run releases all three; the start holds them. The warm-up of
`network.resume_slip_warmup_ep` is there for the wide-lane test, whose reference is not saved, and it silenced the receiver's own flag with it, **for five epochs**. The live producer's configuration sets the same five. Mended: the wide-lane test
waits as before, the receiver's flag is answered from the first epoch (`lli_carry_warm` of `networkSlipDrainMwRefloat`).

Added to the forecast: **day 145, two systems, from 02:59:30: LEIJ G25, G29 and G32 released at 03:00:00 as in the uninterrupted run.** Two more jumps flagged there without the ionosphere-free part (CAS100ATA E09, CHUR00CAN E10) are not in the
uninterrupted run and will be freed too. So of five such flags in four starts one is right. In a restarted run the jump test frees about one or two good arcs in its first epoch, of about 1,750.

**The forecast completed for epochs 2 to 5** (17:57, before any run; read from the uninterrupted runs with `gates/restart_slip_1227/ahead.py`). The second mend lets the receiver's flag act in those epochs too:

- **Days 143, 145, 146 and the simulator, from 02:59:30:** the uninterrupted runs let no held link go for a slip in epochs 2 to 5, so no further link than those named above is let go there.
- **Day 146 with the stop of 10 minutes:** one, CUSV00THA G19 at 03:12:00. The start with the mend lets it go in that epoch as well.
- **What stays different from the uninterrupted run, with the mend or without it:** a start decides new links later, since the windows of the ring fix begin again. On day 143 it misses 4 links after one minute and 12 after three.

The runs use int 80f3eb2 (engine `gnss_processor_m1227r52_eq` before, `gnss_processor_restartslip1227` with the mend; the latter also holds the writing thread of card WTH, which leaves every byte as it is).

**Four true slips planted in the first epoch** (frozen 18:12, before the runs). The four starts from field days turned out to hold no true slip (results below), so they cannot show what the fault does. A start of the simulator's saved state gets four slips at 03:00:00 on held links, once with
each engine (`gates/restart_slip_1227/plant.py`):

| link | slip, cycles | right integers after it | forecast, engine before | forecast, with the mend |
|---|---|---|---|---|
| S09000SIM G05 | +1 on L1 | (-123, 68) | holds (-124, 68), wrong, in the first epoch; let go later by the residual tests | not held in the first epoch, held again after about 15 minutes with the right integers |
| S05000SIM E27 | +1 on L5 | (-52, -23) | holds (-52, -24), wrong, the same | the same |
| S04000SIM G29 | -4 on L1, -5 on L2: only 5 cm in the ionosphere-free phase | (-13, 71) | holds (-9, 76), wrong, **to the end** (80 %) | the same |
| S03000SIM G01 | +3 on L1, reported by the receiver | (-8, -55) | holds (-11, -55), wrong, in the first epoch; let go later | the same |

## 2026-12-27, 18:13: the twelve starts, read against the same starts without the mend

Six pairs from the saved states of int 47879cf, 30 minutes each, the run without a restart 20: engine `gnss_processor_m1227r52_eq` (int 80f3eb2) and `gnss_processor_restartslip1227`. **The latter is the mend joined with the writing thread of card WTH** (4687fb6, trial branch); the mend's own
branch does not hold the thread. Runs `gates/restart_slip_1227/runs`, read with `read.py` there. A restarted network's shared integers are the same in all of them.

| start | held links let go in the first epoch by the mend | as forecast | held again | shared integers that differ | largest change of a satellite's clock against the others |
|---|---|---|---|---|---|
| day 143 | CAS100ATA G20, E28 | yes: 620 held, all among the uninterrupted run's 621 | both after 15 to 15.5 minutes, the same integers | 0 of 38,238 | 1.2 mm |
| day 145 | LEIJ00DEU G25, G29, G32; CAS100ATA E09; CHUR00CAN E10 | yes, with a remark below | the first four after 15 to 15.5 minutes, the same integers | 0 of 37,381 | 0.4 mm |
| day 146 | SCTB00ATA E27 | yes | after 15 minutes, the same integers | 0 of 39,088 | 0.6 mm |
| simulator | none | yes, products the same bytes | | 0 of 38,735 | 0 |
| day 146 after a stop of 10 minutes | none at once; CUSV00THA G19 at 03:12:00, as in the uninterrupted run | yes | not by 03:40 | 0 of 37,186 | 0.4 mm |
| simulator, not restarted | none | yes, products the same bytes | | 0 of 102 | 0 |

- **Not foreseen on day 145:** CHUR00CAN E10 was an edge of the chain's tree and not an ordinary held link. When it is let go, E12, held at zero cycles, takes its place as the edge and so leaves the list of held links. No integer is lost by that, and no mark goes to a receiver.
- **Correction of what stands above ("Found", 13:45).** CAS100ATA G20 did not slip. Its geometry-free phase jumps by 0.55 m at 03:00:00 and is back within two minutes (-8.93, -8.38, -8.58, -8.75, -8.85 m), and the code minus phase moves the way an ionospheric delay moves it. The uninterrupted run
  decides 94 and 73 cycles again at 03:14:30, the integers it had let go. The three satellites at LEIJ00DEU with a reported loss of lock come back with their integers too. **So none of these starts held a wrong integer,** and "holds 94 and 73 cycles to its end" was no error of the start.
  What the four days show is that a restarted network does not answer what the uninterrupted one answers. What a true slip does is shown by the planted ones.

## 2026-12-27, 18:19: the four planted slips

Runs `evleg_old_plant` and `evleg_new_plant`, read with `plant.py` against the same start without a slip (`evleg_old_sim`):

| link | engine before | with the mend |
|---|---|---|
| S09000SIM G05 | the old integers, wrong, for four epochs; held again after 18.0 minutes, right but for one common cycle of its station (below) | let go at once; held after 15.0 minutes with the right integers |
| S05000SIM E27 | wrong for four epochs; right after 17.0 minutes | the same, right after 15.0 minutes |
| S04000SIM G29 | wrong for four epochs; right after 17.0 minutes | the same, right after 15.0 minutes |
| S03000SIM G01 | wrong for one epoch; right after 15.5 minutes | the same, right after 15.0 minutes |

| against the start without a slip | engine before | with the mend |
|---|---|---|
| satellite clocks between satellites, first 5 minutes, 95 % and largest | 7.6 and 33.9 mm | 0.3 and 0.5 mm |
| the same at 30 minutes | 7.8 and 16.3 mm | 0.1 and 0.1 mm |
| **clock and phase bias together, as a fixing receiver uses them,** first 10 minutes | **4.1 and 21.2 mm** | 0.4 and 0.7 mm |
| the same at 30 minutes | 0.5 and 1.4 mm | 0.1 and 0.1 mm |
| links held at 30 minutes, of 637 | 631 | 637 |
| built-in receiver, cold: largest change of an epoch's position | 11.7 mm | 1.6 mm |

- **The mend does what it is for:** all four slips are answered in the first epoch and all four integers come back right.
- **Forecast missed in one point:** G29 was expected to stay wrong to the end. The residual tests let it go after four epochs, like the two others without a report.
- **What the engine before does wrong is the product of the first ten minutes.** Most of the clock change that remains later is taken up by the phase biases and does not reach a fixing receiver.
- **No wrong integers after that:** from minute 18 all six GPS links held at S09000SIM differ by the same (+1, +1) from the truth of the other run. That is one common cycle, a shift of the station's own reference.
- The truth audit of a restarted run counts wrong links in both runs (9,796 and 9,637): it is not valid after a resume, since its wind-up counts begin with the run.

## 2026-12-28: the library of saved states is complete, and what the jump test does in a start's first epoch

The record's 18 networks now each have a saved state after 02:59:30 (`D:/GnssProcessorSupport/warm/`, `fef870c` with eleven rows and `47879cf` with seven; page `D:/GnssProcessorSupport/gates/full_network_1227/WARM_START.md`). The eleven new ones were written with round 53's engine, which answers slips in the first epoch.

**Seven of the eleven starts hold the same integers as the uninterrupted run, all of them** (3,315 links). In the other four the start lets one or two good links go in its first epoch; every other link is the same, and no integer differs:

| row | link let go | step of the geometry-free phase, m | step before | pair of cycles the test names |
|---|---|---|---|---|
| GE_n154, BA_n154 | CHUR00CAN G31, elevation 76 | -0.015 | +0.216 | 27, 22 |
| BA_n153 | CAS100ATA G15, 43 | +0.213 | -0.126 | -20, -17 |
| BA_n155 | REYK00ISL G06, 20 | -0.031 | +0.168 | 4, 4 |
| BA_n155 | PALM00ATA G16, 20 (an edge of the tree; LMMF00MTQ took its place) | +0.012 | +0.003 | 27, 21 |

**The cause is the one named above ("What the mend does not cure"):** in that epoch the test has no ionosphere-free part (`if=0`), because the state does not hold the detector's last value. Pairs such as 27 and 21 cycles move the geometry-free phase by a centimetre and the ionosphere-free one by metres, so that part alone rules them out. The uninterrupted run
has it and answers none of the five.

**How much it matters.** 5 of 4,842 links, about one in a thousand, at a restart; no wrong integer. Such a link is free for longer than the ten minutes read here. The library's tool names these links and enters the row, since the state itself is right. **Open:** the ionosphere-free step's last value in the state's station section, a change of its format.

## 2026-12-28: the slip tests' memory has a card of its own

A start still judged its first epochs, and single epochs a quarter of an hour later, otherwise than the run without a stop. What was missing in the saved state, its cure and the proof: card [SVM](SVM-SLIP-MEMORY-IN-THE-SAVED-STATE.md).
