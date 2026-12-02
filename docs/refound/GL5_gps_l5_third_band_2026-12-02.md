# GL5: GPS L5 as a third band of the GPS-only lineage, under the chain and the ring fix (2026-12-02)

**STATUS**

- **id:** GL5
- **topic:** network-vehicle
- **status:** open
- **summary:** GPS L1/L2/L5, one channel per band, in the GPS-only network under the eq34 chain and the ring fix. Part 1 (code reading): the earlier L5 blockers under the chain, the inventory of a third band, the simulator; the receiver band-5 delay was missing without a bias file. Repaired by the shared key `estimation.receiver_code_bias_stand_in` (one rule with the user side, card GL5U): the band-5 delays match the simulator's truth to 7 mm (median, 6 h), identical on dual. The float third band leaves every common held L1/L2 integer equal (exact frame test, both beds) and 0 wrong against truth, but holds fewer links after hour 2 (simulator 2 to 4.5 points, field day 146 11.5 points in hour 2): band-5 wide-lane flags refloat L1/L2 through the common-band scope. The built-in user's loss is the triple user's own (replays). The Block IIF prediction does not show; the 5Q/5X statistic has no power on a float band (null as wide as the field).
- **dates in the text:** 2026-12-02
- **knobs / posture:** none armed. The arm's keys, all default off: `processing.frequency_mode` triple, the band-5 types in `processing.signal_priorities.GPS`, `network.estimate_rx_extra_band_code_delay`, `network.sat_gf_extra_band_free`, `network.phase_datum_eq34_family_pairs` ["G:L1C/L2W"], `estimation.receiver_code_bias_stand_in` (new, 0e1b163).
- **code:** branch `net/gps-l5-2026-12-02` from `int/2026-12-01` at 9b33eac, worktree `D:/GnssProcessorSupport/worktrees/gl5`; engines `gnss_processor_int1201u.exe` (sha256[:16] a07c5c4934ea3a51, the base) and `gnss_processor_gl5a.exe` (358f9688a0cf1243, with the stand-in).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gl5*`; tools `D:/GnssProcessorSupport/gates/gl5/`.
- **source:** the managing session's order of 2026-12-02 07:40 (the author: "Continue managing Opus in our rapid development style. Your choice is next, GPS L1/L2 with all channels, or GPS L1/L2/L5 single-channel"; the managing session chose L5 first). History: [L5P](../record/refound/L5P_l5_phase_posture_2026-09-21.md), [L5B](L5B_band5_receiver_delay_2026-10-10.md), [L5B6](L5B6_l5_six_hour_read_2026-11-10.md), [R1D](../record/refound/R1D_station_level_datum_2026-10-23.md), [ALD](../record/refound/ALD_anchor_level_datum_2026-10-23.md), [XBD](XBD_extra_band_datum_2026-11-19.md); coverage from card L5T (`D:/GnssProcessorSupport/gates/l5_three/out_a/`).

**Outcome.** The float third band is complete in code once the receiver band-5 delay exists without a bias file (the shared stand-in key; delays within 7 mm of truth, identical on dual). It changes no common held L1/L2 integer and causes no wrong one, but band-5 wide-lane flags, all false on the quiet simulator, refloat L1/L2 links through the common-band scope, so fewer links are held after hour 2. That scope is the next network fix before L5 integers. The user's loss is the triple user's own. The IIF prediction does not show at 2 h.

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

## 2026-12-02: the receiver band-5 code delay without a bias file (the managing session's item of 08:10)

**Rulings** (managing session, 2026-12-02 08:10):
- The narrow form: when no product names the clock-reference pair, the primary bands stand for it only to decide
  which bands lie outside the pair. So `GPS_IFB5` exists, and the pair's own DCB stays absent.
- One owner for the concept, shared with the user side (card GL5U).
- The event response of the stiff band-5 delay.
- A note on the carry that acts on nothing.

**The repair, one function for the network and the user.**
- Agreed with the gps-user worker and written by it as `0e1b163` (branch `user/rx-code-bias-stand-in-2026-12-02`; 45
  of 45 on its branch, including suite ReceiverBiasStandIn), merged here as `4ee5577`:
  - `ReceiverBiasResolver::referenceBandDigits(System, const ClockRefMap&) const` returns the product's band digits,
    or, with the key on, the constellation's entry of `estimation.ambiguity_resolution.primary_bands` (GPS "12").
  - Its `from_product` flag gives the narrow rule inside `resolveReceiverBias`.
  - One key, `estimation.receiver_code_bias_stand_in`, read with `estimation.estimate_ifb`, ledger row UNVALIDATED.
    The built-in user's configuration is a copy of the producer's, so one key arms both; a replay arms the user only.
- The network side, `37da0f1`: a snapshot fingerprint token (the key armed while the extra-band delay is effective),
  a `gnss_config` line, and suite RxCodeBiasStandInNetwork (parsed on the network path; the derived consumer
  inherits it). Debug: 151 of 152 related cases pass, 1 skipped (a data-dependent case).
- `networkPinBandsFor` (`network/assembly/ExtraBandScope.cpp`) keeps reading the product's pin pair. It is the
  product's pin bands for the wide-lane scope and the roster, a different question from the stand-in.
- Seed: the band-5 column is born at 0 without a first-epoch seed (the seed needs a product pair). It is linear in
  the station's local block, so the network needs none.

**The wire.** The products' S record states the code pin pair to an outside user (`cbpin=G:C1C-C2W` in these runs).
The stand-in pair equals it here: the primary bands 1 and 2, and C1C/C2W latched. A run whose primary bands differed
from the pin pair would leave the stand-in unstated on the wire; that case does not arise in the GPS lineage, and is
named here as missing.

**The event response of the band-5 delay** (standing invariant 1; q 1e-9 m2/s).
- The wired response is the harvest step test of the receiver code-bias carry (`RxCodeBiasCarry.cpp`, the harvest
  of the in-block route). It compares this epoch's harvested absolute with the carried one at 10 sigma, the
  variance including a 0.25 m2 guard, and erases the entry on a step (reset, not repair); the next harvest
  re-seeds from a free solve. A family re-seed erases it too.
- The guard puts its threshold at several metres, so a receiver-side band-5 code jump of decimetres to a metre is
  not responded to: it stays in that station's band-5 code residuals, where the block Baarda census and RAIM can
  flag rows but nothing re-seeds the column. **Missing** below about 5 m.
- Triage with data: field-inert on day 146. Between stations (each epoch's median step removed), from hour 2:
  - day 146: the largest 30 s step per station has a median of 8.0 mm and a maximum of 45.7 mm (STHL00GBR); 99 % of
    all steps are under 5.3 mm;
  - simulator: median 5.1 mm, maximum 8.4 mm.
  - One day at 2 h is the evidence; a longer field read is owed before L5 integers.

**The carry with nothing to carry (to record).** Since the bias file was dropped (card NBF), no receiver code-bias
column exists on dual. So the armed `network.carry_rx_code_bias` acts on nothing: the control's prior-residual census
reads "family 'rxcb' RAN over 240 epoch(s) and saw ZERO rows". The ledger to-do goes through integration.

**Checks** (engine `gnss_processor_gl5a.exe`, sha256[:16] 358f9688a0cf1243, built from `4ee5577` plus the
network pieces; priority 2; grades in `D:/GnssProcessorSupport/gates/gl5/`):
- **Identity on dual with the key on:** `_rap_gl5k_s_2` against `_rap_gl5c_s_2` (engine u). `products.txt`
  identical, 1,489,463 bytes.
- **(i) Receiver band-5 delays against truth** (`rx5_truth.py`; the estimable quantity b5 - a - mu5 c with
  a + c = b1, a + mu2 c = b2, after the common level). Truth spans 2.19 m over the stations.
  - 2 h `_rap_gl5r_s_2`: median 14.0 mm, largest 52.3 mm.
  - 6 h `_rap_gl5r_s_6`: median 7.1 mm, largest 44.1 mm.
- **(ii) Built-in user, hour 2:** 0.749 m against the control's 0.145 m. **Not repaired.** Replays from
  `_rap_pbul_s_x`'s arm (start at the products' start, 2 h; SZZ000SIM, 3D error and float sigma at 1.5 to 2 h)
  locate the loss in the triple-frequency user, not in the network's products:

  | Replay | 3D error | Float sigma |
  |---|---|---|
  | Dual user on the control's products (`_rap_gl5xc_s_2`) | 0.143 m | 0.165 m |
  | Dual user on the float network's products (`_rap_gl5xd_s_2`) | 0.128 m | 0.139 m |
  | Triple user with the key on the same products (`_rap_gl5xt_s_2`) | 0.635 m | 1.08 m |

  The triple user restarts L5Q at every epoch (its counter steps, L5Q being of no held family), with its L1/L2
  restarts as in the control, yet its float sigma stays near 1.1 m. Sent to card GL5U.
- **(iii) Truth audit and held share,** 2 h: 45,953 right, 0 wrong; held share in hour 2 82.94 against 80.20 %.

**The integers, exactly.** `int_frame_check.py` tests every common held L1C/L2W link-epoch for d = a_sat + b_sta on
each connected component of each epoch:
- 2 h simulator: 0 of 41,671 differ.
- 6 h simulator: 0 of 200,446 differ.
- Field day 146: 0 of 28,927 differ.

The "70 of 41,672" of the section above, from a median-based frame removal, was an artifact of that removal on small
groups; the exact test replaces it.

**Simulator 6 h** (`_rap_gl5r_s_6` against `_rap_gl5c_s_6`, same engine):

| | Control | Float third band, key on |
|---|---|---|
| Truth audit: held link-epochs right / WRONG | 216,000 / 0 | 213,018 / 0 |
| Held share by hour (%) | 15.29, 80.72, 90.61, 91.54, 90.68, 89.66 | 18.30, 83.26, 88.49, 88.91, 87.82, 85.20 |
| Built-in user 3D median by hour (m) | 0.882, 0.145, 0.127, 0.029, 0.029, 0.024 | 0.970, 0.749, 0.860, 0.729, 0.602, 0.802 |
| Wall time / peak working set | 304 s / 1.542 GB | 533 s / 1.636 GB |

**Field day 146, 2 h** (`_rap_gl5r_n146_2` against `_rap_gl5c_n146_2`):
- Held share hour 1 / hour 2: 10.92 / 67.97 % against 12.10 / 79.43 %.
- Held link-epochs: 28,927 in both (equal up to a frame), 8,416 in the control only, 3,282 in the arm only.
- Built-in user WTZZ00DEU hour 2: 1.031 against 0.816 m.
- 92.4 against 66.5 s; peak working set 1.621 against 1.526 GB.

**Why the float band loses held share after hour 2: band-5 wide-lane flags refloat L1/L2.**
- The common-band scope's events rise from 73 to 163 on the 6 h simulator. The arm has the control's 73 events with
  an L1C/L2W flag plus 90 whose only flag is on a pair with L5Q (for example `mw(L2W+L5Q)flag` with the L1C/L2W
  detectors silent or immature). Each of the 90 implicates L1C, L2W and L5Q, so the L1/L2 links are refloated on a
  band-5 flag.
- The quiet fixture has no slips at all (`truth_slips.csv` empty), so every one of these flags is false.
- On day 146: 65 events with only an L5-pair flag and 62 with no flag, all implicating L1C.
- The chain's own L1/L2 events (rehosts 414 against 412, cut releases 36 against 41 per signal) do not move.
- This is the collateral refloat card L5B section 14 recorded, now measured under the chain. The mechanism is in the
  common-band scope (`network/slip/`, the scope's implicated set), not in the third band's states.

**The Block IIF prediction (the managing session, 12-02 08:30)** does not show on day 146 at 2 h
(`block_grade.py`, `block_n146_2.txt`):
- L5 phase post-fit residual RMS: IIF 1.6 mm, IIIA 1.3 mm. The 10-minute means of G08, G03, G27 and G10 drift by at
  most 3 mm over the two hours.
- Satellite clock, arm minus control, datum-free RMS: IIF 25.6, IIIA 18.0, the satellites without L5 29.4 mm.
- Held L1/L2 share, control / arm: IIF 49.84 / 40.48, IIIA 40.57 / 32.42, without L5 39.90 / 38.91 %.

Both L5 blocks lose holding alike, as the refloat above predicts, and the satellites without L5 do not. IIF does not
stand apart, so the conditional item (a process-noise class for the IIF L5 phase bias) is not started.

**The 5Q/5X statistic and its null** (`stat5qx.py`, hours 1 to 2):
- Field day 146 (`_rap_gl5r_n146_2`): 21 satellites carry both. |offset| median 0.144 cycle, largest 0.463 (G10);
  |z| median 2.90, largest 8.75.
- Null (`_rap_gl5q_s_2`: the 2 h simulator float arm with 30 of its 60 stations relabelled 5X, so one true bias in
  both groups): 31 satellites. |offset| median 0.120 cycle, largest 0.316; |z| median 2.79, largest 16.6.

The null is as wide as the field, and the 10-minute block sigma understates the spread (|z| up to 16.6 under the
null). On a float band each group's L5 bias rides on float ambiguities, so the test has no power, and no level can
be read from it. Five field satellites exceed the null's largest offset (G10, G26, G23, G20, G24); that is a hint,
not a test. The registered test needs integer L5 in each group (the cascade). Until then the wire carries L5Q and
L5X apart, as the default form does.
