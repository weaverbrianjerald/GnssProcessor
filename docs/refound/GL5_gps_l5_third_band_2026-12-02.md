# GL5: GPS L5 as a third band of the GPS-only lineage, under the chain and the ring fix (2026-12-02)

**STATUS**

- **id:** GL5
- **topic:** network-vehicle
- **status:** open
- **summary:** GPS L1/L2/L5, one channel per band, in the GPS-only network under the eq34 chain and the ring fix. Part 1 (code reading, no machine): each blocker of the earlier L5 cards checked against the chain posture; the inventory of what a third band needs (roster, satellite and receiver band-5 code biases, the satellite L5 phase bias, slip detectors, chain and ring-fix pairs, wire and built-in user); the simulator. Finding: the keys of a float third band exist, but without a bias file (the reference since card NBF) no receiver code-bias column is made, so the receiver band-5 delay is missing (the column is keyed on the bias file's clock-reference pair); also missing are a process-noise class for the Block IIF L5 phase, a time-varying IIF L5 phase in the simulator, and a second GPS pair under the chain. Part 2 ran the simulator's 2 h arms (identity identical; float arm 0 wrong against truth, held share up, built-in user worse) and stopped by the order's rule.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none armed. The arm's keys, all existing and default off: `processing.frequency_mode` triple, the band-5 types in `processing.signal_priorities.GPS`, `network.estimate_rx_extra_band_code_delay`, `network.sat_gf_extra_band_free`, `network.phase_datum_eq34_family_pairs` ["G:L1C/L2W"].
- **code:** branch `net/gps-l5-2026-12-02` from `int/2026-12-01` at 9b33eac, worktree `D:/GnssProcessorSupport/worktrees/gl5`; engine `gnss_processor_int1201u.exe` (sha256[:16] a07c5c4934ea3a51), the order's engine for this base.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gl5*`; tools `D:/GnssProcessorSupport/gates/gl5/`.
- **source:** the managing session's order of 2026-12-02 07:40 (the author: "Continue managing Opus in our rapid development style. Your choice is next, GPS L1/L2 with all channels, or GPS L1/L2/L5 single-channel"; the managing session chose L5 first). History: [L5P](../record/refound/L5P_l5_phase_posture_2026-09-21.md), [L5B](L5B_band5_receiver_delay_2026-10-10.md), [L5B6](L5B6_l5_six_hour_read_2026-11-10.md), [R1D](../record/refound/R1D_station_level_datum_2026-10-23.md), [ALD](../record/refound/ALD_anchor_level_datum_2026-10-23.md), [XBD](XBD_extra_band_datum_2026-11-19.md); coverage from card L5T (`D:/GnssProcessorSupport/gates/l5_three/out_a/`).

**Outcome.** Five existing keys turn on a float third band, and the chain keeps the L1C/L2W pair family when `network.phase_datum_eq34_family_pairs` names it. One piece is missing: without a bias file no receiver code-bias column exists, so the receiver band-5 delay has no state. On the simulator at 2 h the float band leaves the L1/L2 integers right and raises the held share, while the built-in user is worse. Of the earlier blockers, only the anchor election is gone under the chain. The IIF L5 phase has no process-noise class and no simulator truth.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The question

GPS L5 adds a third carrier and the strongest civil code. The step is aimed at the minutes to 10 cm of the fixing
user (40.8 min at the lineage's reference), which no item of the night of 2026-12-01 moved. A third carrier pays in
the integer layer: this card goes from the float third band (part 2) to a second GPS pair. The float arm does not
judge L5's value. All channels per band follow once, for three bands.

Coverage (card L5T, days 143 to 147, re-computed by the managing session): 21 of 32 GPS satellites carry L5 (Block
IIF G03 G06 G08 G09 G10 G24 G25 G26 G27 G30 G32; Block IIIA G01 G04 G11 G13 G14 G18 G20 G21 G23 G28), 11 have none
(G02 G05 G07 G12 G15 G16 G17 G19 G22 G29 G31). 63.8 % of the network's GPS link-epochs above 15 degrees are
three-band, 97.9 % on the L5 satellites. 27 network stations record 5Q, 28 record 5X, none 5I. Known gaps: the 15
JAVAD stations record no L5 on G13; PALM00ATA has L5 on about half of its epochs; HKSL00HKG has none on G20 and G21.
Coverage is flat within 0.8 % over the five days; field day 146 is taken. Eclipsing in the five days: IIF G03, G08,
G10, G27; IIIA G21, G23.

## 2. The earlier blockers under the chain

The earlier cards ran the float vehicle with the anchor datum and the held basis. Under the chain:

| Blocker (card) | Mechanism | Still there under the chain? | Code | Key in the GPS-only reference |
|---|---|---|---|---|
| MAJU00MHL G08 anchor-level event (R1D section 9, ALD section 3) | MAJU anchored several satellites' phase datum; its weakly held three-band station level, tied to the biases its pins define, moved the network at G08's re-entry re-seed | **Partly.** The anchor election does not run; a non-root receiver's free receiver phase bias decouples its level. At each chain root the receiver phase bias is pinned, so the coupling remains there on any number of bands (XBD section 5, "The roots") | `networkPhaseAnchorEpoch` (`network/solve/PhaseAnchorEpoch.cpp`): `networkElectPhaseAnchors` only under `!phase_datum_eq34`; the anchor level hold is off under eq34 (`driver/Knobs.cpp`, `anchored && !phase_datum_eq34`) and refused by the loader | `phase_datum_eq34` true, family "pair", `phase_datum_anchor_level_hold` absent |
| R-1b, receiver band-5 code delay (L5B sections 1 and 2) | With satellite code biases estimated, the receiver band-5 delay was held at a one-epoch seed, fixing the station's geometry-free level wrongly | **Yes**, independent of the datum; the key exists | `networkRxIfbRule`, `rxExtraBandDelayEffective` (`network/assembly/ParamInventory.cpp`); column `GPS_IFB5` (`measurement/ReceiverBias.cpp`) | `estimate_rx_extra_band_code_delay` absent (false) |
| R-1c, co-resumed share (L5B sections 6 and 8) | The per-signal re-entry bridged L1C on a geometry-free test blind to a jump common to a signal and its partner | **Yes**, slip layer | `network/slip/SlipQc.cpp` (share block, per-signal tier) | `cycle_slip.gap_reentry_coresumed_share` absent (false) |
| R-1d, robust ignition (L5B sections 8, 9, 13 to 15; L5B6 section 4.6) | A three-band station's young receiver code states are set by feedback; the station datum covers the DCB only; the 100 m2 freed-arc floor removed the event | **Yes.** The station datum is DCB-only; R1D's extra-form datum was never merged; the floor exists (`float_kf` only); XBD's `network.rx_gf_datum` is built, default `prior_refold` | `network/carry/RxCodeBiasCarry.cpp` (DCB form), `networkAmbFloatApplyDrops` (`network/ar/AmbFloat.cpp`) | `amb_float_drop_var_m2` absent (0), `rx_gf_datum` absent |
| R-2, Block IIF L5 phase (L5B section 7, L5B6 section 6.3) | A satellite-side drift of about 1 cm per 10 min on IIF L5 that a constant satellite phase bias cannot carry; the cost lands on the user | **Yes.** One random-walk q for every satellite phase bias; nothing in the network distinguishes IIF from III; the eclipse attitude models yaw, not this drift | `filter.process_noise.sat_phase_bias_q` (`config/GnssConfigLoad.cpp`); `NetworkParamRegistry::build`, `couplingQ` (`network/carry/Coupling.cpp`) | `sat_phase_bias_q` 1e-12 |

Also open from those cards: the clock-anchor guard's decouple bursts (L5B section 13, R1D section 9; the guard is
armed), the wide-lane pair detector's collateral L5Q refloat (L5B section 14), the step-erase rule at a band-5 family
re-reference (L5B section 2), SCRZ's three-band loss (L5B6 section 6.6) and the roof receiver's L5 under the strict
antenna check (L5B6 section 6.4). The MAJU event has not been re-run on the chain posture.

## 3. Inventory

| Item | Code | Key | State |
|---|---|---|---|
| Admitting a third band | band map `getAllowedBandDigits` (`model/PppModel.cpp`); `rxExtraBandTracked` (`ParamInventory.cpp`) | `processing.frequency_mode` "triple" | default off (the reference: "dual") |
| Band-5 signal choice | the station latch (`canonical_signal_rule` "priority") takes the first band-5 type of the list a station tracks | `processing.signal_priorities.GPS` | missing from the reference list (bands 1 and 2 only); the arm appends C5Q C5X C5I, L5Q L5X L5I, D and S likewise |
| Roster and arc ledger | `BandRoster` (`network/assembly/SignalRoster.hpp`), `signalRosterModelledOr`, `ArcLedger::Key` | none | works: keyed by (station, constellation, band) and (station, satellite, signal), no two-band limit |
| 5Q and 5X receivers together | `codeBiasColumn(sat, signal)`; receiver `<sys>_IFB<band>` (`ReceiverBias.cpp`) | `network.phase_families`, `network.phase_family_codes` | works, kept separate (section 4) |
| L1/L2 code datum | `NetworkSbasis::buildCodeBiasDatumRows` (`network/solve/Sbasis.cpp`) | `network.sat_gf_datum` "broadcast_tgd" | works (armed): the L1/L2 pair at c T_GD; rows on extra-band columns leave the pair untouched |
| Satellite band-5 code bias, not freed | the same function's extra-band branch | none | works but asserts ISC = 0 (T_GD's value on band 5): metres off; the misfit goes to band 2 |
| Satellite band-5 code bias, freed | `Sbasis.cpp`, `networkExtraBandRoster` (`network/solve/CodeBiasDatum.cpp`) | `network.sat_gf_extra_band_free` | default off: free where a station has code on L1, L2 and L5 of that satellite, else carried; level: one sum-to-zero row per (GPS, signal). The L1/L2 clock and code datum do not move |
| ISC L5 from CNAV, or an external DCB | `RinexNavParser.cpp` skips CNAV | none | missing: the band-5 level has no broadcast anchor; a user's own band-5 delay absorbs it |
| Third-band datum rows | `RxCodeBiasCarry.cpp` | `network.rx_gf_datum` (`prior_refold` / `birth_prior` / `hard`) | built, default `prior_refold`; `extra_band_level_datum` withdrawn before its build (XBD section 11: no graph splits on day 144) |
| Receiver band-5 code delay | `GPS_IFB5`; split `network/assembly/StationSplit.cpp`; carry `RxCodeBiasCarry.cpp` | `network.estimate_rx_extra_band_code_delay`; q `network.rx_extra_band_delay_q` (default 0: `rx_cb_carry_q` 1e-9 m2/s) | default off; inert with a warning on dual; its prerequisites armed |
| Satellite L5 phase bias, process noise | `NetworkParamRegistry::build`, `couplingQ`, `CarryDisposition.cpp` | `filter.process_noise.sat_phase_bias_q` | **missing** per signal or block: one q for all |
| Chain under a moving bias | `eq34ShiftCarry`, `releaseCutCarries` (`network/solve/ChainDatum.cpp`) | `network.phase_datum_eq34*` | assumes a near-constant bias: shifted only at events, no drift re-test |
| Settled flags | `settledSetOf` (`network/ar/RingFixDecide.cpp`), `ringFixStampSettledFlags` | `network.ring_fix.settled_flags` | topological, never tests a moving level; `continuity_guard_cyc` 0 |
| Near-null monitor | `ringFixNearNullInputs` (`RingFixSeams.cpp`) | `network.ring_fix.nn_monitor` | Galileo only (`sat[0]=='E'`); centred per (satellite, pair), so a satellite-wide drift is removed |
| Held-link checks | `networkRingFixHoldReleases` (`RingFixHold.cpp`) | `sign_release`, `postfit_monitor` | work on the held pair's ionosphere-free post-fit; an L5 drift does not reach an L1C/L2W hold |
| Phase-bias hold | `networkPbHold` (`network/emit/PbHold.cpp`) | `network.emit_pb_hold` | off; assumes a constant true bias; stays off for IIF L5 |
| MW detector | `collectUncombinedPairs` (`slip/MwSlipDetectorPairs.cpp`) | `network.cycle_slip.mw_detect_pairs` all | works: L1/L2, L1/L5, L2/L5 |
| IF-TD | `groupUncombinedRows` (`slip/IfPhaseSlipDetector.cpp`) | `network.cycle_slip.if_phase_td_pairs` all | works: adds L1C/L5Q and L2W/L5Q chains on L5 satellites |
| GF arc-jump trigger | `RawObservables.cpp`, `GfArcJump.cpp` | `network.cycle_slip.gf_arc_jump` | L1/L2 only: never forms or frees an L5 pair |
| LLI | `SlipQc.cpp` LLI drain | `estimation.cycle_slip.lli_slip_mask` | works per band; corroboration on the primary pair only |
| Chain pair family | `chainFamiliesOf`, `chainConfiguredFamilies` (`ChainDatum.cpp`) | `network.phase_datum_eq34_family_pairs` | **needed for three bands**: without it each GPS signal gets its own tree and L1C/L2W loses its shared tree |
| Ring-fix pairs | loader; `ringFixArmDecisionOptions` (`RingFixSeams.cpp`) | `network.ring_fix.pairs` | works: "G:L1C/L5Q" and "G:L2W/L5Q" parse |
| Chords for a configured pair | `chainPairFamilies`, `chainStationChordRows` (`ChainChordTable.cpp`) | `network.ring_fix.form_configured_pairs` | default off: the default pairs band 1 with the lowest other band (L1C/L2W); per arc, so the 11 satellites without L5 simply have no L5 chord |
| Cascade to a third signal | `ringFixArmCascades`, `ringFixCascadeGate` | `network.ring_fix.cascade` ("G:L1C/L2W>L5Q"), `cascade_tree`, `cascade_log` | built, default off, tested on the simulator (NRF part 17) |
| Two GPS pairs sharing L1C | `ringFixGroupOf` (`RingFixSeams.cpp`), `certified_edges` (`RingFixHold.cpp`, `RingFixDecide.cpp`), `RingFixTreeEdge.cpp` | none | **hazard**: keyed by (system, band-1 signal), so two pairs on L1C collide in rings, roots and certified edges |
| Held-first with a second pair | `chainHeldArcs` (`ChainDatum.cpp`) | `network.ring_fix.held_first` | **hazard**: keyed (station, satellite), true if either signal is held |
| Wire per signal | `networkWireFillModelledSignals` (`network/emit/SolPrep.cpp`) | `network.n3c_wire_per_signal` | works: band-5 code and phase biases per signal; a missing signal filled only from the same band and channel family |
| Wire continuity of a float band | `NetworkProductEmitter.cpp` | `network.ring_fix.unsettled_steps_unheld` (armed) | works as designed: a phase signal of no held family steps its discontinuity counter at every emission, so a user restarts its L5 ambiguity each epoch (L5 code and the float L1/L2 geometry still serve) |
| Built-in user | `deriveClosedLoopConsumerConfig` (`config/GnssConfigLoadNetwork.cpp`); `addSsrBias` (`measurement/ObservationEquation.cpp`) | inherits `processing.frequency_mode` and the list | works: the user goes triple with the producer (no separate key); a missing L5 phase bias drops the satellite (`drop_unrecorded_phase_bias`) |
| Recommended-setup checks | `GnssConfigNetworkPosture.cpp` | none | cover dual runs only |

**What blocks a float third band:** nothing in code. The arm sets five existing keys (the knobs line of the STATUS
block). **What blocks a second GPS pair:** the chain cannot host two pair families sharing a signal, and two ring-fix
pairs on L1C collide; the built path is the cascade "G:L1C/L2W>L5Q" with `cascade_tree`, today log-only. A pair
L2W/L5Q would need `form_configured_pairs` and puts its two bands in different trees, which nothing checks. **What
blocks the field read of IIF L5:** the missing process-noise class (an IIF L5 drift goes to the L5 residuals and the
float L5 ambiguities) and, on the simulator, the missing truth.

## 4. Receivers on 5Q and on 5X

Two forms exist:

1. **Two signal identities** (the default, no key). C5Q/L5Q and C5X/L5X are separate signals: each satellite has a
   band-5 code bias and a band-5 phase bias per signal, each with its own sum-to-zero level row per (GPS, signal) when
   `sat_gf_extra_band_free` is on. The receiver band-5 code delay is one column per (receiver, GPS, band), whatever
   the code. On the wire each satellite carries C5Q, L5Q, C5X and L5X records, each estimated from its own group
   (about 27 and 28 stations); a missing signal is filled only from its own channel family, so a 5X user never reads
   a 5Q bias. Nothing is assumed about the two groups' biases being equal.
2. **One identity through a family mapping**, `network.phase_families` "G:L5X>L5Q" with `network.phase_family_codes`
   (as Galileo's "E:L5X>L5Q"). The 5X observations are read under the 5Q names: one band-5 code bias and one band-5
   phase bias per satellite from all 55 stations, and the wire carries the 5Q records only. This assumes the
   satellite's 5Q and 5X biases are equal on both phase and code; a difference goes to the receivers' band-5 delays
   (code) and to the float L5 ambiguities (phase), and later to the integers. The loader allows it in post-processing
   only and refuses a receiver whose file declares both.

The first arm carries form 1: it needs no assumption, and its output measures the assumption of form 2 (the
difference of the two groups' satellite biases over the common satellites). Form 2 is a one-key arm after it. The
simulator tracks 5Q only, so the two groups meet on field day 146 first.

## 5. The simulator

No separate L5 fixture exists or is needed. Both 60-station fixtures carry C5Q/L5Q on every GPS satellite
(`signals.gps_l5` true in both recipes): the reference fixture `C:/GnssProcessor/runs/simnet60_quiet_col_24h`
(recipe `config/sim/simnet60_quiet_col_24h.json`, 2026-10-01, accumulated wind-up in the `nominal-wu93` frame, before
the Sun frame and eclipse attitude truth keys) and the corrected `D:/GnssProcessorSupport/fixtures/simnet60_sfe_col_24h`
(the same recipe plus `corrections.eclipse_attitude` and `corrections.sun_frame_correction`; the switch to it is the
author's decision). The October cards ran on the reference fixture (the earlier triple arms `_rap_t3t_sim`,
`_rap_t3t45_sim` in `runs_nom/`). On the simulator every GPS satellite has L5, unlike the field's 21 of 32.

The satellite L5 phase bias is a constant per satellite (`synthOsb` in `src/sim/main.cpp`: the product bias, none for
GPS band 5, plus a per-PRN constant of `signals.synth_osb_amp_m`, 0.02 m on L5Q); the only time-varying satellite
term is the clock, common to all bands. A block-dependent L5 phase needs: a model per (satellite, band) with a block
switch (amplitude driven by the Sun angle for IIF, zero for III; the block is already read from the antenna file by
`Antenna::satelliteTurnLaw`), a recipe key and its loader in `SimConfig.cpp`, the wiring at the phase row, a truth
time series beside `truth_bias.csv`, and a self-test. Cost: about a day of code and review, then one 24 h generation
(20 to 53 minutes on the gate, 1.4 GB on D:). Not started.

## 6. Part 2: the float arm (registered before any result is read)

**Arms** (`D:/GnssProcessorSupport/gates/gl5/make_arms.py`, base the GPS-only reference file at 9b33eac, engine
int1201u, one run per ticket, `--n 1`, priority 2; wall time and peak working set by `gates/gl5/run_meas.py`):

- `gl5c_<bed>_<h>`: the reference file unchanged (same-engine control).
- `gl5i_<bed>_<h>`: identity: `phase_datum_eq34_family_pairs` ["G:L1C/L2W"], `estimate_rx_extra_band_code_delay`
  and `sat_gf_extra_band_free` true, on dual (the arm's keys that can act without a third band).
- `gl5f_<bed>_<h>`: float third band: `gl5i` plus `processing.frequency_mode` triple and the band-5 types appended to
  the GPS list. No L5 pair, no cascade.

**Order.** Simulator 2 h (all three), then simulator 6 h (control and float), then field day 146 at 2 h (control and
float). The simulator starts at 00:31:00.

**Bars and readings.**
- Identity: `gl5i` against `gl5c`: `products.txt` and the logs identical (`fl_compare.py same`). A difference stops the
  step before the float arm is read.
- Hypothesis: a float third band leaves the L1/L2 integers unchanged. Read (no threshold chosen by hand): the truth
  audit, right and wrong, against the control's (the control is 0 wrong at 6 h, `_rap_usd_s_6`); the held L1C/L2W
  integers free of frames against the control (number different over the common held link-epochs, and held
  link-epochs in one run only); the held share by hour; the built-in user at SZZ000SIM by hour (the user is triple
  in the float arm, so a user move is not attributed to the network alone).
- The band-5 states over hours 2 to 6: the satellite L5Q phase bias (between-satellite, each epoch's median removed)
  and the receiver band-5 delay, each with its spread and largest epoch-to-epoch step per satellite or receiver.
- Cost: run time and peak working set against the control.
- The float arm does not judge L5's value. The step continues to the second pair whatever the user shows.

## 2026-12-02: part 1 corrected (a missing piece for the float band); the simulator's 2 h arms; part 2 stopped

**The missing piece.** The 2 h float arm's run end reads "network.estimate_rx_extra_band_code_delay is armed and
effective, but no receiver IFB column was estimated over the whole run". The cause is in code, not in the arm: the
receiver code-bias column (`ReceiverBiasResolver::resolveReceiverBias`, `src/core/measurement/ReceiverBias.cpp`) is
keyed on the clock-reference pair of `ProductCache::getClockRefSignals()`, which only the bias file's DESCRIPTION
block fills (`ProductParser::clock_refs_`). The reference reads no bias file since card NBF (`files.use_bias_file`
false), so no receiver code-bias column exists on any band: no DCB (on dual this is absorbed by the free per-line
ionosphere and the float ambiguities) and no band-5 delay, which no other state absorbs (one slant ionosphere per line
of sight is fixed by the first two bands). The parameter table of the float arm lists satellite code biases C1C, C2W,
C5Q and receiver phase biases L1C, L2W, L5Q, and no receiver code bias. The simulator gives 58 of its 60 receivers a
nonzero C5Q delay (`truth_rx_bias.csv`), as the field has. Section 3's row "Receiver band-5 code delay" is therefore
**missing under the self-contained posture** (it worked in the earlier cards and in XBD's runs, which read the bias
file). The same map feeds `ExtraBandScope.cpp`, `SignalRosterSites.cpp`, `CodeBiasDatum.cpp`, `ModelGeometry.cpp` and
the user's `PppModel.cpp`. A repair: when no product names the pair, the network's own code datum pair (the
ionosphere-free pin's pair, C1C/C2W in these runs) stands as the clock-reference pair, under a default-off key;
on dual it creates the DCB column, so it is not identical when on.

**The 2 h simulator arms** (engine int1201u, priority 2; `D:/GnssProcessorSupport/gates/gl5/grade_s_2.txt`):
- Identity `_rap_gl5i_s_2` against `_rap_gl5c_s_2`: `products.txt` identical (1,489,463 bytes); 60 of 68 logs
  identical, the other 8 differ in timings, the run path and the order of lines written by parallel threads.
- Float `_rap_gl5f_s_2` against `_rap_gl5c_s_2`:

| | Control | Float third band |
|---|---|---|
| Truth audit: held link-epochs right / WRONG; decisions wrong | 43,270 / 0; 0 | 45,967 / 0; 0 |
| Held share G L1C/L2W, hour 1 / hour 2 | 15.29 / 80.20 % | 18.33 / 82.94 % |
| Built-in user SZZ000SIM, 3D median hour 1 / hour 2 | 0.882 / 0.145 m | 0.980 / 0.739 m |
| Wall time / peak working set | 67.3 s / 1.075 GB | 88.5 s / 1.165 GB |

- Held L1C/L2W link-epochs: 41,672 in both, 1,598 in the control only, 4,295 in the float arm only. After removing a
  satellite and a station shift per epoch, 70 of 41,672 differ; both runs are right against truth in each epoch's
  frame, so these 70 are left-overs of the median removal on small groups, not integer differences.
- Band-5 satellite states from hour 2 (between satellites, per-satellite steps with each epoch's median step
  removed): C5Q code bias step median 3.5 mm, largest 10.3 mm (G12), spread median 39 mm, largest 141 mm (G15); L5Q
  phase bias step median 19 mm, largest 125 mm (G12), spread median 155 mm, largest 473 mm (G21). The L5Q bias is
  not datum-invariant while L5 is float (its level is the float ambiguities' gauge), so it is not graded.
- Reading: the float third band leaves the L1C/L2W integers right on the simulator and raises the held share by 2.7
  points in hour 2. The user's hour 2 is worse by 0.59 m; the user is triple too, and with no receiver band-5 delay at
  the network the satellites' C5Q biases also carry the mean receiver delay of the stations that see them. Not
  attributed further before the repair.

**Part 2 stopped** after the 2 h simulator arms, by the order's rule (stop after part 1 when something is missing for
the float band): the 6 h simulator runs and field day 146 are not queued.

## 2026-12-02: the user-side requirement on L5Q and L5X (the managing session, from card GL5U)

**The requirement.** The user looks a satellite phase bias up by its exact signal and never borrows across signals. 11
of the 17 held-out receivers record L5X and 6 record L5Q; the network has 28 and 27 such stations. The network must
therefore emit an L5 phase bias under both names, and it is the only place that can test whether the two are one
value. The form accepted by the managing session:
- per satellite, the fractional part of the L5 phase bias from its 5Q stations alone against its 5X stations alone,
  as a test (statistic, null, level), on the float arm;
- equal: one estimate, emitted under L5Q and L5X. A constant offset common to all satellites belongs to the
  receiver's band-5 phase bias, not to the wire. An offset that differs by satellite or block means two biases.

**Header facts** (day 146, the `SYS / PHASE SHIFT` records for GPS in all 73 files, read by the managing session):
- JAVAD states L5X +0.25 cycle (21 files), L2X +0.25, and L1W and L1X -0.25.
- LEICA states L5Q -0.25 (3 files), and L2S or L2X -0.25.
- SEPT states L5Q 0.00000 (26 files) and L2L 0.00000.
- TRIMBLE states nothing for L5X (17 files state only L2X -0.25; 5 also state L1X +0.25).

The receiver families state no common L5 alignment, so a quarter cycle between groups is possible.

**What the code does today** (code at 9b33eac):
- **Both forms exist.** By default C5Q/L5Q and C5X/L5X are two signal identities, each fed by its own group. Each has
  its own satellite code bias and phase bias column, its own level row and its own wire record. A family
  `network.phase_families` "G:L5X>L5Q" makes one identity fed by both groups. The intake renames per constellation
  (`renames[r.member.sys]`, `ApplicationNetworkSetup.cpp`), so the Galileo families of the reference file do not
  touch GPS. The wire repeats the identity's P record under the member's name ("a member's P record repeats its
  identity's (value, flags, counter)"), so form 2 also emits both names. Codes merge only with
  `network.phase_family_codes`, one flag for every family. Form 2 is post-processing only, and a receiver whose file
  declares both is refused.
- **The receiver band-5 phase bias is free per station.** The parameter table of `_rap_gl5f_s_2` lists "receiver phase
  bias, GPS L5Q" estimated locally at all 60 stations; it is one column per (receiver, signal).
- **What the chain does with it.** With `network.phase_datum_eq34_family_pairs` ["G:L1C/L2W"], `chainConfiguredFamilies`
  (`ChainDatum.cpp`) forms the pair family and makes every other signal a family of its own. So L5Q and L5X are two
  one-band families, each with its own tree and root. The root's receiver phase bias is pinned (`PhaseDatum.cpp`, the
  1e10 root pin); elsewhere it is free.
  - Within a group, a station's quarter cycle (LEICA -0.25 against SEPT 0.00 on L5Q) is absorbed by that station's
    receiver bias, except at the family's root. There it goes into all of that family's satellite biases as one
    constant.
  - Between the groups, the two roots' alignments differ by whatever the two makes state. This gives an L5Q-to-L5X
    offset common to all satellites: the second case of the requirement. A user absorbs it in its own receiver L5
    phase bias.
- **What the float arm can measure.** Each one-band family's tree pins its edges at rounded integer targets. So each
  family's satellite L5 bias is the true bias plus a family constant plus whole cycles per satellite. The
  per-satellite difference L5Q minus L5X, wrapped to a cycle, minus its median over satellites (the constant), is the
  requirement's statistic, read from `products.txt`.
  - Its sigma comes from the scatter of 10-minute block means over hours 2 to 6; the 30 s epochs are time-correlated.
  - Its null: the same statistic on the simulator, whose 60 stations all track 5Q, with the RINEX of half of them
    relabelled 5X. Both groups then carry one true bias, so the null distribution comes from the same machinery.
  - Level: the null's two-sided 1 % quantile, per satellite, over the 21 satellites with L5.
  - Not built yet: the relabelled simulator arm and the grader. They follow the receiver band-5 code column's repair:
    without that column the 5Q and 5X code biases also carry their group's mean receiver delay.
- **The band-5 code bias: the choice is per signal.** C5Q and C5X keep their own satellite code bias, today's default,
  which assumes nothing about published C5Q/C5X differences at the decimetre level. The alternative, one satellite
  bias with a receiver-group term, would need the receiver band-5 code delay to absorb the group term, and that column
  does not exist without a bias file (the missing piece above). So per signal is the only form that is sound today.
  With the receiver column repaired, the one-bias form becomes testable on its own one-key arm (`phase_family_codes`).
