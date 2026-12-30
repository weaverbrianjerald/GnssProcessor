/**
 * @file ApplicationNetworkEpoch.cpp
 * @brief Application::networkProcessEpoch_: one synced epoch through the PPP-RTK network
 *        producer.
 *
 * The epoch's locals live in a NetworkEpoch (network/driver/Epoch.hpp) built after the
 * injector and the record-level admission seams; the run's objects are reached through a
 * NetworkRun (network/driver/Run.hpp); the section-timer brackets are networkSubBegin /
 * networkSubEnd; a seam takes (run, ep[, kept...][, outputs...]) and binds the names it uses
 * in its own preamble.
 *
 * Maintenance.  Each concern's code lives in its own seam (the admission, the slip funnel's
 * drains, the phase datum, the gap-resume census, the float drop, the DD-carry predict, the
 * section-timer frame), and the measure-only instruments are called through six
 * networkObserveEpoch slot calls; the rows, their slots and their order constraints are
 * network/driver/EpochObservers.hpp.  Two checks guard every change: `python
 * scripts/nom_epoch_lint.py` (the epoch function's reading, the post-solve write discipline,
 * each group read only after its first writer, the writer banner of network/driver/Epoch.hpp),
 * run before any commit that touches this file, a seam signature or CMakeLists.txt; and
 * tests/network/test_network_epoch_contract.cpp, whose casts pin the spine seams' epoch forms at compile time
 * (a new seam gets its cast there).  Do not add code here; "Where new code goes" in
 * docs/onboarding/07_network_tour.md names the seam for each concern.
 */

#include "app/Application.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/EpochAdmission.hpp"     // networkFastForward, networkAdmitEpoch
#include "network/slip/SlipFunnel.hpp"       // the slip funnel's drains
#include "network/slip/StopReturn.hpp"       // the wind-up walked through a stop of the network
#include "network/emit/FastProduct.hpp"      // the one product, written by the fast process
#include "network/solve/FastEngine.hpp"      // the fast process's seams
#include "network/solve/PhaseAnchorEpoch.hpp" // the phase datum of the epoch
#include "network/slip/GapResumeCensus.hpp"    // the arc-resumption bridge census
#include "network/driver/EpochObservers.hpp"  // the measure-only instruments, a declared table

#include "rinex/MultiRinexSync.hpp"
#include "products/ProductCache.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "network/emit/EmitRebase.hpp"   // emit-layer frame re-base
#include "network/emit/ClockEmitRebase.hpp" // clock emission re-base + per-sat step marks
#include "products/NetworkProductIO.hpp"
#include "products/CombinedCorrectionSigma.hpp"   // combined-correction σ arithmetic
#include "products/NetworkStateSnapshot.hpp"   // atomic state snapshot + warm resume
#include "network/solve/Estimator.hpp"
#include "network/solve/ClockLevel.hpp"         // satellite-clock level monitor and restore raise
#include "filter/IlsCore.hpp"                 // producer-side network AR: ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/carry/CarryVce.hpp"        // LS-VCE variance-component monitor for carry rows
#include "network/qc/PriorResidual.hpp"   // prior-residual census
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "filter/StateKeySchema.hpp"
#include "common/GnssIdentity.hpp"         // systemOfSat, letterOfSat, rinexLetter, systemName
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation, StationAssembly, carry PODs
#include "network/driver/WlRunTypes.hpp" // RAII and section-timer types
#include "network/driver/RunGroups.hpp"  // the driver-owned run groups: engines, emit engines, timing, closed-loop tally
#include "network/qc/RobustStats.hpp"   // median / MAD helpers for robust attribution
#include "network/diag/AmbStateTrace.hpp" // per-arc carry-state trace: drain and erase capture
#include "network/ar/AmbFloat.hpp"      // floored birth prior and bounded drop
#include "network/solve/ClockFollow.hpp"        // the held clocks that follow their own measured steps
#include "network/solve/ClockStepMove.hpp"      // a measured satellite clock step on the clock itself
#include "network/solve/HandoverStransform.hpp" // kStsExactTolM, the S-transform exactness tolerance
#include "network/solve/ChainDatum.hpp"    // eq34 single-receiver-chain datum
#include "network/solve/StationEntry.hpp"  // the cold entry of a refused station
#include "network/assembly/SignalIntegrity.hpp" // flicker/gap: band-state classifier + unvetted phase demotion
#include "network/assembly/AprioriClockTrack.hpp" // the broadcast a priori tracked by the IF-TD columns
#include "network/assembly/MeasurementAdmission.hpp" // product-referenced admission: the corrupt-channel screen
#include "network/qc/GrossLos.hpp"    // gross line-of-sight screen
#include "network/qc/Raim.hpp"        // post-fit network RAIM
#include "network/qc/ClockQc.hpp"     // post-solve satellite-clock QC
#include "network/diag/FrameDiag.hpp"   // frame-guard trigger instrumentation
#include "network/diag/StationBlock.hpp"  // per-station local-block audit, measure-only
#include "network/qc/RhsAttrib.hpp"   // reduced-RHS class attribution
#include "network/qc/Mdb.hpp"               // Baarda reliability numbers / MDB
#include "network/qc/RedundancyCensus.hpp"  // redundancy / testability census
#include "network/qc/PrefitCensus.hpp"      // prefit census / fuse / birth check / topology
#include "network/solve/DatumGraph.hpp"        // structural S-basis dimension census
#include "network/emit/SolPrep.hpp"    // emit-side solution prep and discontinuity signalling
#include "network/emit/EmitStore.hpp"    // emit, store, product write and closed loop
#include "network/emit/LinkIono.hpp"    // the network's slant ionosphere on the wire
#include "network/runend/Teardown.hpp"
#include "network/diag/PhaseVisibleDiag.hpp"  // phase-visible consistency instrument
#include "network/emit/PbHoldClone.hpp"       // the smoothed hold's clock clones
#include "network/state/CarryDisposition.hpp"  // the decided-once fold disposition
#include "network/ar/ProducerAr.hpp" // log-only producer AR and NEQ export
#include "network/ar/FixedCycles.hpp" // the fixed-cycle fold and its ledger of fixed cycles: a detached held solve only the emission reads
#include "network/carry/Inject.hpp"
#include "network/qc/StationVerdict.hpp"   // networkStationVerdict, networkStationVerdictWithhold
#include "network/qc/StationAsk.hpp"      // networkStationAsk
#include "network/qc/StationQuestion.hpp"   // networkStationQuestion
#include "network/qc/StationReturn.hpp"    // networkStationReturn, networkStationVerdictColdReturn
#include "network/qc/StationWayBack.hpp"   // networkStationWayBackOpen, networkStationWayBackClose
#include "network/qc/StationCommands.hpp"  // networkStationCommands
#include "network/qc/StationOpen.hpp"      // networkStationOpenAfterSolve
#include "network/carry/PhaseBiasDrift.hpp"   // networkPhaseBiasDriftEpoch
#include "network/assembly/CanonicalPairAdmission.hpp" // canonical-pair admission seam
#include "network/assembly/SecondBandAdmission.hpp"    // second-band admission seam
#include "network/assembly/SignalRoster.hpp"  // signal roster and arc-ledger observatory
#include "network/assembly/SecondPhaseScope.hpp"  // second phase channel, epoch tail
#include "network/assembly/ChannelAll.hpp"      // all-channel census
#include "network/emit/LedgerEmit.hpp"  // emitter read against the ledger, declared roster
#include "network/carry/InstallCarry.hpp" // installPosterior, the fold telemetry and the innovation-flag drain
#include "network/carry/DdPriorBuild.hpp" // networkBuildCarryDdPriors
#include "network/solve/SolveGlue.hpp" // datum, solve and within-epoch RAIM
#include "network/solve/HeldStationSolutions.hpp" // every station's local solution, held once after the solve
#include "network/diag/IonoDiag.hpp"    // iono / ZWD / anchor-info viz traces
#include "network/diag/DdFrac.hpp"    // cross-station DD fractional-residual trace
#include "network/ar/SdEwlAr.hpp"   // SD EWL Route B integer decision
#include "network/diag/ShDevVtec.hpp"    // SH-deviation carry KF and VTEC-coefficient trace
#include "network/diag/ShHealth.hpp"    // SH-field health probe, carry LS-VCE
#include "network/carry/LevelAuthority.hpp"  // per-epoch level-authority census
#include "network/diag/Leveling.hpp"    // phase-leveling carry harvest and stash
#include "network/diag/StashStatus.hpp"    // carry re-stash, LS-VCE fold, epoch-status QC row
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs
#include "network/diag/RunTraces.hpp" // trace-stream ownership, open logic, roster, FlagRate
#include "network/state/RunContext.hpp"    // knobs, carry state and service counters, as ctx
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) and navAvailabilityGpsSeconds
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair
#include "slip/TurboEditResolver.hpp"   // MW+GF per-signal integer repair
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // pure slip-QC helpers: ifElevMap, parseIfPairResetKey
#include "network/slip/SlipOracle.hpp"   // simulation-only oracle slip response (level-preserving ceiling)
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/PppUtils.hpp"        // the slip-QC wavelength provider (GLONASS slots)
#include "realtime/RealTimeEngine.hpp"
#include "network/driver/StreamFrontEnd.hpp"  // multi-station streaming epoch source
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"
#include "config/NetworkConfigTypes.hpp"

#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads (Eigen runs single-threaded inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic)
#include <fmt/format.h>

#ifdef _OPENMP
#include <omp.h>               // per-station PASS A/B parallelism (gated on station count); pragmas degrade to no-ops when the toolchain lacks /openmp
#endif

#include <algorithm>
#include <cmath>
#include <ctime>
#include <deque>
#include <random>
#include <limits>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>             // std::iota (netar ILS-cap subset ordering)
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace GnssProcessor {

// === One synced epoch through the full producer ===========================
// The per-epoch body, a member function over the run (network/driver/Run.hpp), which holds
// the loop-invariant setup and the ctx-carried run state, and the synced epoch.  Loop
// control: return Next goes on to the next epoch, return Stop (the max-duration stop) ends
// the run.  The function exists so a streaming epoch source (network.streaming, the
// multi-station front end) can drive the identical per-epoch body without a pre-built
// synced vector; both epoch sources are in runNetwork (ApplicationNetwork.cpp).
Application::LoopSignal Application::networkProcessEpoch_(NetworkRun& run,
                                                          const SyncedEpoch& se_raw) {
    // ---- The run under the names the remaining lines read ----
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const NetworkConfig& nc = run.nc;
    NetworkSetupResult& setup = run.setup;
    auto& stations = setup.stations;
    const int n_threads = setup.n_threads;
    const bool carry_par = setup.carry_par;
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    SlipQcChannel& slip_qc = run.engines.slip_qc;
    const std::map<std::string, std::string> last_pivot =
        net::letterMap(ctx.entities.constellations, &net::ConstellationState::last_pivot);
    auto& ura_sigma0_ewma = ctx.carry.ura_sigma0_ewma;
    auto& grade_metric_s = ctx.carry.grade_metric_s;
    const bool   pl_on         = ctx.knobs.pl_on;
    const int    pl_warmup     = ctx.knobs.pl_warmup;
    const bool   ura_on        = ctx.knobs.ura_on;
    const bool   raim_on       = ctx.knobs.raim_on;
    auto& prev_tow = ctx.counters.prev_tow;
    auto& prev_week = ctx.counters.prev_week;
    auto& n_emitted = ctx.counters.n_emitted;
    NetworkRunTiming& timing = run.timing;
    // ---- End of the run's names ----

    // The start-offset fast-forward (network/driver/EpochAdmission.cpp): before the injector, so
    // a fast-forwarded epoch cannot consume an event.
    if (networkFastForward(run, se_raw) == EpochAdmission::Skip) return LoopSignal::Next;
    // The log prefix is bound before the injector runs, so the injector's own
    // warnings carry this epoch's bracket, not the previous one.  se.time ==
    // se_raw.time always (the injector never touches the time tag), so the
    // position of this call affects log text only.
    LogManager::setCurrentEpochTime(se_raw.time);
    // Event-harness seam (network/carry/Inject.cpp), the single observation
    // injection site.  It is upstream of computeModels, every slip detector,
    // networkComputeRawObservables and assembly, so a one-scalar write
    // on the RinexObservation (phase in cycles) moves the metre-valued design row
    // and the cycle-valued MW/GF/IF-TD feed together.  It sits after the
    // start-offset gate so a fast-forwarded epoch cannot consume an event.
    // Unarmed, it returns se_raw itself (no copy, no branch, byte-identical).
    SyncedEpoch se_inject_scratch;
    const SyncedEpoch& se_injected = networkInjectEpoch(ctx, log, traces, se_raw,
                                                        se_inject_scratch);
    // The station verdict's withhold (network/qc/StationVerdict.cpp): a station the verdict took out leaves the
    // epoch here, at the injector's station-outage point, so everything downstream sees it as stopped.  Off, or with
    // no station out, it returns its input itself (no copy, byte-identical).
    // With the return armed, what it takes out is kept for the station-users (network/qc/StationReturn.cpp).
    SyncedEpoch se_verdict_scratch;
    StationVerdictWithheld verdict_withheld;
    const SyncedEpoch& se_admit = networkStationVerdictWithhold(run, se_injected, se_verdict_scratch,
                                                                verdict_withheld);
    // Canonical-pair admission seam (network/assembly/CanonicalPairAdmission.cpp).
    // It follows the injector and the station verdict's step above, on the same contract,
    // because this is the only site upstream of everything the withhold must be
    // absent from: computeModels, the slip detectors, networkComputeRawObservables,
    // assembly, the RAIM pools and the traces all derive from this
    // RinexObservation.  Dropping the record here is therefore equivalent to a
    // missing RINEX record, which lets the row-level gap re-entry tier read the
    // satellite's return as a re-entry.  It screens the producer roster only, so
    // the held-out closed-loop consumer is untouched.  Disarmed, it returns
    // se_admit itself (no copy, no walk, byte-identical).
    SyncedEpoch se_cpa_scratch;
    const SyncedEpoch& se_cpa = networkCanonicalPairAdmission(ctx, log, traces, stations,
                                                              se_admit, se_cpa_scratch);
    // Second-band admission seam (network/assembly/SecondBandAdmission.cpp).  On the same
    // contract and for the same reason as the canonical-pair admission above: a constellation
    // withheld at a station is absent from the record everything downstream derives from.
    // It follows the canonical-pair admission so a record that one rule has removed is not
    // counted by the other.  Disarmed, it returns se_cpa itself (no copy, no walk).
    SyncedEpoch se_sba_scratch;
    const SyncedEpoch& se_sba = networkSecondBandAdmission(run, se_cpa, se_sba_scratch);
    // Band identity seam (network/assembly/BandIdentity.cpp).  The last of the admissions, on
    // the same contract: a constellation parked at a station is absent from the record
    // everything downstream derives from, and this seam alone goes on reading it, so that it
    // can come back.  Disarmed, it returns se_sba itself (no copy, no walk).
    SyncedEpoch se_bid_scratch;
    const SyncedEpoch& se = networkBandIdentity(run, se_sba, se_bid_scratch);
    // The epoch: everything the stages below hand each other (network/driver/Epoch.hpp).
    NetworkEpoch ep(se);

    // Signal-roster seam (network/assembly/SignalRoster.cpp).  It sits
    // after the admission seams above, for the reason given there: this site is
    // upstream of computeModels, the slip detectors, networkComputeRawObservables,
    // assembly, the RAIM pools and the traces, so the roster answers "which signal
    // stands for this band at this station" from the same RinexObservation all of
    // them derive from.  It fills ctx.roster and advances ctx.arc_ledger on every epoch.
    // The disagreement census, the "signals as planned" table and the trace read
    // them.  The solve and the wire read them only in steps that a key arms, among them the raw slip tracker
    // (cycle_slip.tracker_modeled_first), the wind-up restart, the chain's kept edges, the ledger re-entry, the
    // anchor hygiene, the ledger emit and network.n3c_wire_per_signal; with none armed both are unchanged.
    networkSubBegin(run, SB_ROSTER);
    networkBuildSignalRoster(run, ep);
    networkSubEnd(run, SB_ROSTER);

    // The admission (network/driver/EpochAdmission.cpp): the one-epoch clears and the broadcast
    // feeds, which run on every synced epoch past the start offset, then the max-duration stop, the decimation skip
    // and the processed-epoch count.  After the roster, which advances on the same epochs.
    const EpochAdmission admission = networkAdmitEpoch(run, ep);
    if (admission == EpochAdmission::Stop) return LoopSignal::Stop;
    if (admission == EpochAdmission::Skip) return LoopSignal::Next;
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::Admitted, ep.events);

    // Per-epoch section-timer baseline (network/driver/Run.cpp); inert when the toggle is off.
    const EpochSectionTimers sec = networkSectionTimersBegin(run);

    // Rotation of the unbounded service CSVs; the body is in NetworkRunTraces.
    // Off: a byte-identical no-op.
    traces.rotateServiceCsvs(nc, log);

    // Health heartbeat; the body is in NetworkRunTraces, and the
    // window anchors and last_health_write_s live in ctx.counters.
    traces.writeHealthRow(se.time, nc, ctx.counters, timing.loop_begin,
                          ura_on, raim_on, pl_on, ura_sigma0_ewma,
                          last_pivot, grade_metric_s);

    const double dt = (prev_tow < 0.0) ? 0.0
        : ((se.time.week - prev_week) * 604800.0 + (se.time.tow - prev_tow));
    // The carried shared values are as old as the last stash; an epoch that ended without a solution did not move it.
    const double carry_dt = (ctx.counters.stash_tow < 0.0) ? 0.0
        : ((se.time.week - ctx.counters.stash_week) * 604800.0 + (se.time.tow - ctx.counters.stash_tow));

    // Phase-leveling carry timing: the continuous-GPS seconds of this
    // epoch (for the per-ambiguity inter-epoch gap) and whether the cold-start warmup
    // has elapsed.  The warmup counts emitted product epochs, not raw loop epochs, so
    // the carry waits for the clock/SH convergence horizon; locking an unconverged
    // ambiguity onto a contaminated cold-start value would propagate that value.
    // n_emitted here excludes the current epoch, which is not yet emitted.
    const double pl_now_s   = TimeUtils::continuousGpsSeconds(se.time);
    // The fast process (network/solve/FastEngine.hpp) emits nothing and holds a converged network's values from its first
    // epoch: it is warm from the start, or its slip scan would see breaks and not act on them.
    const bool   carry_warm = pl_on && (static_cast<int>(n_emitted) >= pl_warmup || networkFastEngineOn(run));
    ep.clock = EpochClock{ dt, pl_now_s, carry_warm, carry_dt };

    // The first epoch after a stop of the whole network: the wind-up accumulators walked through it, before any station
    // model of this epoch reads them (network/slip/StopReturn.hpp).
    networkStopReturn(run, ep);

    // The slip funnel opens (network/slip/SlipFunnel.hpp): the previous epoch's deferred
    // innovation-gate flags, and the retap-only drain in lockstep.
    networkSlipFunnelOpen(run, ep, ep.funnel, ep.events);

    // --- PASS A: per-station geometry + shared-state layout -------------
    ep.pass_a.modeled = std::vector<std::vector<PppObservation>>(stations.size());
    ep.pass_a.present = std::vector<bool>(stations.size(), false);
    // The pivot-first head and the scan's list of stages are in ApplicationNetworkAssembly.cpp; the stages (the PASS-A
    // parallel tail, the slip scans) are in network/slip/PassASlipScan and PassASlipDrains.  networkPassAHead_ models
    // the legacy pivot (with its skip bookkeeping; SkipEpoch ends the epoch) and seeds the legacy
    // shared set; the SB_SLIP wall times the scan.
    if (networkPassAHead_(run, ep, ep.pass_a) == EpochAction::SkipEpoch)
        return LoopSignal::Next;

    networkSubBegin(run, SB_SLIP);   // PASS-A slip scans, pre-assembly
    ++slip_qc.epoch_idx;   // monotonic processed-epoch index (gap arithmetic)
    networkPassASlipScan_(run, ep, ep.pass_a, ep.funnel, ep.events);
    networkSlipFunnelUnionRaw(run, ep, ep.funnel);   // the raw subset joins the funnel
    // The tracked broadcast a priori moves the modelled observations by each satellite's
    // track.  After the slip scans, whose IF-TD columns it reads and whose detectors must see
    // the untracked a priori; before every reader of `modeled` that feeds the solve.  No-op
    // unless network.apriori_clock_track.
    networkAprioriClockTrack(run, ep, ep.pass_a);
    networkSubEnd(run, SB_SLIP);       // close the slip scans
    networkSubBegin(run, SB_PREASM);   // pre-assembly measurement build, from the slip scans to the assembly wall

    // The trace rows of the raw slip observables (formed in PASS A, network/slip/RawObservables) and the cross-station
    // observability pre-filter are in ApplicationNetworkAssembly.cpp; the writer-before-prune ordering contract is
    // structural inside networkAssemblyPrefilter_.
    networkAssemblyPrefilter_(run, ep, ep.pass_a);

    // Flicker / gap signal integrity.  Classifies every present (station, satellite)
    // line of sight against its own band history, publishes the per-station phase
    // sigma-scale map that PASS B's fold reads, and refloats a line of sight whose
    // band flickered back with no producer-registered gap.
    //
    // The call has one valid position.  It must run after the PASS-A slip drains and
    // their union, because it inserts into carry_slipped_ambs / _raw and every
    // consumer must see those insertions; after networkAssemblyPrefilter_, so the
    // census counts only the LOS set that folds rows and a satellite erased by the
    // two-station observability gate is not reported as an event; and before the
    // phase-datum census and election, because a withhold prunes phase-bias states
    // the election might otherwise seat a datum pin on.
    //
    // It is not placed in the PASS-B serial pre-pass, which runs after the election.
    // The epoch unit is slip_qc.epoch_idx, the counter the gap instrument uses, so
    // their re-entry totals are directly comparable.  No-op unless
    // network.signal_integrity.census.
    networkSignalIntegrity(run, ep, ep.pass_a, ep.funnel);
    // Product-referenced measurement admission, the first layer of the defence in
    // depth (this screen, then the prefit fuse).  It is the absolute test for a
    // channel whose code and phase are displaced together, the class every
    // differential check passes by construction
    // (stations have been seen +198.2 km and +99.9 km off SP3+CLK).  The statistic is
    // `observed - modeled` on code alone, centred on the station median; `modeled` is
    // the state-free deterministic model, which lets the screen fire at a cell's
    // birth, where a prefit innovation structurally cannot.
    //
    // The call has one valid position.  After the PASS-A slip drains and their union,
    // because it inserts into carry_slipped_ambs / _raw for its onset, heal
    // (readmission) and station-guard refloats.  After networkAssemblyPrefilter_, so
    // a satellite erased by the observability gate cannot enter the median, raise a
    // verdict, or count as admitted.  After networkSignalIntegrity, because `modeled`
    // is rebuilt every epoch, and screening first would make the flicker classifier
    // read each withhold as a band loss and each heal as a FlickerRegain, creating
    // the events that census exists to measure (this seam only reads `observed` /
    // `modeled`, which the classifier does not write, so the later position costs
    // nothing).  And before the phase-datum election and
    // networkAssemblyRegisterColumns_, because a withhold prunes orphaned phase-bias /
    // code-bias / clock states the election could otherwise pin, and would otherwise
    // leave the ≥ 2-station code-bias coverage gate counting a station that feeds it
    // nothing.  No-op unless network.adm_screen or network.adm_trace.
    networkMeasurementAdmission(run, ep, ep.pass_a, ep.funnel, ep.events);

    // The fast process (network/solve/FastEngine.hpp): this epoch's satellite clocks alone, on another process's solve.
    // Here, where the station models, the slip scan and the screens are done and everything below belongs to a network
    // solve.  No-op unless network.fast_engine.hand_over_dir.
    if (networkFastEngineOn(run)) {
        networkFastEngineNote(run, ep);
        networkFastProductRead(run);   // what the slow process has written; the choice of the solve asks for it
        const FastSolveInUse in_use = networkFastEngineTake(run, ep);
        networkFastEngineLayout(run, ep, ep.pass_a);
        if (networkAssemblyRegisterColumns_(run, ep, ep.columns) == EpochAction::SkipEpoch) return LoopSignal::Next;
        networkFastEngineRows(run, ep, ep.assembly);
        const std::vector<FastClock> clocks = networkFastEngineSolve(run, ep, in_use);
        networkFastProductWrite(run, ep, in_use, clocks);   // no-op unless network.fast_engine.slow_product
        networkFastEngineClose(run, ep);
        networkSubEnd(run, SB_PREASM);
        networkSectionTimersReadout(run, ep, sec);
        return LoopSignal::Next;
    }

    // The phase datum (network/solve/PhaseAnchorEpoch.cpp): the final shared phase-bias set
    // and the station that anchors each (sat,signal).  After the admission screen, whose
    // withholds prune the states an election could otherwise pin.
    networkStationEntryCold(run, ep);   // a refused station's chain memory and carries; inert when off
    networkStationVerdictColdReturn(run, ep);   // a station the verdict returned: its cold entry; inert when off
    networkRingFixNetworkStop(run, ep);   // every held integer after a stop of the whole network; inert when off
    networkPhaseAnchorEpoch(run, ep, ep.pass_a, ep.events);

    networkReceiverPhaseBiasAllocation(run, ep);   // eq34 receiver phase-bias allocation; inert when eq34 is off

    // Shared-column registration, counts and estimability descriptors are in
    // ApplicationNetworkAssembly.cpp (networkAssemblyRegisterColumns_ below).  The
    // outputs are fresh per epoch; the empty-system skip keeps its bookkeeping inside
    // (SkipEpoch return), and the Next return below bypasses networkSubEnd(SB_PREASM).
    // est.beginEpoch() runs inside on Proceed.
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::BeforeColumns, ep.events);

    if (networkAssemblyRegisterColumns_(run, ep, ep.columns)
        == EpochAction::SkipEpoch)
        return LoopSignal::Next;

    // --- SD EWL Route B integer decision (network/ar/SdEwlAr) ----
    // Its position is fixed by four constraints: after networkAssemblyPrefilter_
    // (satellites seen by fewer than 2 stations are erased there, so an integer
    // decided for one that then vanishes is wasted), after the phase-datum election
    // and the eq34 RPB allocation (both mutate the stations' parameter sets), after
    // networkAssemblyRegisterColumns_ (so the epoch is committed; that site can still
    // SkipEpoch), and before networkPassB_, whose parallel produce loop reads the
    // published map read-only.  It runs inside the existing SB_PREASM bracket rather
    // than a new SubBlock, because a new timer slot would change the section-timing
    // artifact for every run, armed or not.  Off by default: clears the map and
    // returns, byte-identical.
    networkSdEwlAr(run, ep);

    // --- Oracle ambiguity pin, simulation only (network/slip/OraclePin) --------
    // Its position is fixed by three constraints: after networkElectPhaseAnchors
    // (the fit reads this epoch's anchors and their enforced pin targets; a handover
    // moves a family's frame term and the pin must follow it), after
    // networkAssemblyRegisterColumns_ (so the epoch is committed; that site can still
    // SkipEpoch), and before networkPassB_, whose parallel produce loop reads the
    // published table read-only.  It runs inside the existing SB_PREASM bracket rather
    // than a new SubBlock, because a new timer slot would change the section-timing
    // artifact for every run, armed or not (as for networkSdEwlAr above).  With no
    // `oracle_pin` event the pointer is null, no branch is reachable, and the output
    // is byte-identical.
    networkOraclePinEpoch(run, ep);
    // The in-run band-5 phase-bias drift (network/carry/PhaseBiasDrift): each GPS satellite's test and state, before
    // the ring fix's hold stage (which re-decides the held band-5 integers of a satellite entering the state) and
    // the carry decision (which reads the rate).  No-op unless network.sat_phase_bias_drift.enable.
    networkPhaseBiasDriftEpoch(run, ep);
    // The ring fix (network/ar/RingFix.hpp): this epoch's releases and the hold table PASS B
    // folds, serially, after the election (the chain record) and PASS A's slip latch and before
    // the vehicle's drop pass.  No-op without network.ring_fix.enable.
    networkRingFixHoldEpoch(run, ep);

    // The bounded drop (network/ar/AmbFloat.cpp): serially, after PASS A's
    // slip scans latched relevel.free_ambs and before the parallel PASS-B inject reads the carry.
    networkAmbFloatDropEpoch(run, ep, ep.events);
    // --- Exact coupling time update, per-epoch inputs ---------------
    // After the columns are registered (the layout the rows resolve against) and
    // before PASS B, whose parallel produce reads the result.  The rows read this
    // epoch's carry-prior fold decision, which is made once here (after the
    // restore raise has set its level noise) and the fold, later in networkSolveGlue, reads too.
    // Inside the SB_PREASM bracket for the reason networkSdEwlAr gives.  No-op off.
    networkClockLevelRestoreRaise(run);   // once, the first leg epoch after a warm resume
    // A satellite clock step the slip scan measured, on the clock itself (network/solve/ClockStepMove.hpp):
    // before everything that reads the carried clocks, the change of pivot included.  No-op off.
    // The held clocks that follow their own measured steps, first (network/solve/ClockFollow.hpp): it takes the place of the single
    // moves.  No-op off.
    networkClockFollow(run, ep);
    networkClockStepMove(run, ep);
    // Handover S-transform before the rows (network.handover_stransform_before_rows): a clock-pivot handover's
    // S-transform before the decision and PASS B, through the traversal of carried
    // references, so the fold decision, the exact update's prepare and the coupling rows
    // read the re-expressed carry; the solve glue's transform then does the bookkeeping.
    // After the restore raise, so the two compose in the order the solve glue applied
    // them.  No-op off (its record, ep.events.handover.sts_pre, is then empty).
    networkHandoverStransformBeforeRows(run, ep, ep.events);
    networkCarryDecide(run, ep);
    networkCouplingExactPrepare(run, ep);
    networkSubEnd(run, SB_PREASM);   // close pre-assembly; the assembly wall below is timed separately

    // --- PASS B (in ApplicationNetworkAssembly.cpp): networkPassB_ owns the
    // assembly wall (a raw chrono pair), the SH-deviation carry
    // aging, the reinit history, the parallel produce loop (including
    // the coupling-injection cluster, whose row builder is network/carry/Coupling),
    // and the serial consume.  The failed / empty-epoch skip keeps its
    // bookkeeping inside (SkipEpoch return).
    ep.assembly.asm_res = std::vector<StationAssembly>(stations.size());
    // est-station index per station (the order addStation was called) so the
    // post-solve back-substitution can recover each present station's local
    // slant-iono block; -1 for stations not added this epoch.
    ep.assembly.est_index_of = std::vector<int>(stations.size(), -1);
    if (networkPassB_(run, ep, ep.pass_a, ep.assembly) == EpochAction::SkipEpoch)
        return LoopSignal::Next;
    // The block ahead of the DD build.
    networkSubBegin(run, SB_GAUGEBUILD);


    // --- Arc-resumption bridge classification.  Instrumentation only: nothing
    //     below changes a decision.  Of the arcs that came back after a tracking
    //     break whose raw level shifted, it counts how many re-entered carrying
    //     state that bridged the break (the harmful case) and how many re-entered
    //     as a fresh float (benign).
    //
    //     The position matters: after the slip drains, so carry_slipped_ambs (the
    //     only thing that forces a chord to re-tap) is complete for this epoch; and
    //     before networkBuildCarryDdPriors re-keys the carry, so carriedChordValue,
    //     the satellites' carry_vertex and the channels' group_id (network/state/Entities.hpp) still describe the
    //     state the arc is returning to.  group_id is read with net::get, never written with net::put:
    //     minting a group id here would corrupt the driver's stable keying.
    //
    //     The unit is the (station, satellite, signal) arc, not the resumption.
    //     Chords are per arc, so a dual-band satellite returning once contributes
    //     two chords that can bridge independently.  The classification is armed
    //     by the instrument or by the response
    //     (network.cycle_slip.gap_reentry_relevel): with only the response armed,
    //     the ledger is the before/after measurement of what the response did, and
    //     gating it on the diagnostic would let a response-only arm report its own
    //     effect as a structural zero.  It reads the arm that collects its
    //     population (SlipQcParams::collectsResumptions).
    networkGapResumeCensus(run, ep);

    networkSubEnd(run, SB_GAUGEBUILD);   // close the block ahead of the DD build
    networkSubBegin(run, SB_DDBUILD);    // carry_driver.beginEpoch + networkBuildCarryDdPriors, W·Pᶻ·Wᵀ
    networkCarryDriverBeginEpoch(run, ep);   // the z-store predict, once per epoch (carry_invariant)
    // Builds this epoch's DD-prior blocks from the eq34 election tree and folds the
    // carried invariant DDs into the producer solve.  Each arc (receiver, satellite)
    // ambiguity on a (const,signal) is resolved to its estimator (station, local
    // ambiguity column); pinned_amb_targets marks the spanning-tree edges (the gauge),
    // and the rest are chords (the carried DDs).  GLONASS (FDMA) is excluded.  Vertex
    // and group ids are stable across epochs (anchored on the satellite label;
    // receiver = app index).  Re-invoked on the RAIM re-solve (est.beginEpoch there
    // clears the priors and rebuilds est_index_of).  A no-op, byte-identical, unless
    // carry_invariant.
    //
    // The slip feed is the PASS-A funnel (carry_slipped_ambs, above) and, on a
    // within-epoch RAIM re-solve, the tier's culprit sets (the culprit withhold),
    // read from the epoch workspace's ws.we_culprits.  The solve glue's within-epoch RAIM
    // block adapts that member while it runs and clears it when it ends, so the
    // primary build here reads it empty.
    { CarryEigenScope es(carry_par, n_threads); networkBuildCarryDdPriors(run, ep, ep.dd_build); }  // parallel_carry: thread W·Pᶻ·Wᵀ
    networkSubEnd(run, SB_DDBUILD);      // close networkBuildCarryDdPriors, the DD-cov projection
    networkSubBegin(run, SB_SOLVEGLUE);  // pre-solve prep + clock predict + solve + within-epoch re-solve
    ep.solve = networkSolveGlue(run, ep, ep.ws, ep.assembly.est_index_of, ep.dd_build, ep.events);
    if (ep.solve.action == EpochAction::SkipEpoch) return LoopSignal::Next;
    // Every station's local solution for ep.solve.x_s, computed once: the stages below ask the
    // estimator for it with these bytes and get the held vector (the same arithmetic's result).
    networkHoldStationSolutions(run, ep);
    networkSubEnd(run, SB_SOLVEGLUE);   // close solve glue; net excludes the internal solve/reduce
    networkSubBegin(run, SB_INSTALL);   // carry_driver.installPosterior, DD posterior mean/cov readback
    // Installs the DD posterior (mean and covariance) back into the carry from the
    // final accepted x_s and datum: the invariant DDs the next epoch projects forward.
    // It runs after acceptance (after the skip paths of the observability and σ̂0
    // withhold gates above), so a withheld or contaminated epoch never enters the
    // carry, and outside the within-epoch RAIM block, so it runs on every accepted
    // epoch, not only RAIM-armed ones.  A failure resets the carry (a safe cold
    // start).  No-op when off.
    networkInstallCarry(run, ep, ep.events);
    networkSubEnd(run, SB_INSTALL);     // close installPosterior, the posterior readback
    networkSubBegin(run, SB_NETAR);     // producer-side network AR, log-only
    ep.ar_fixes = networkProducerAr(run, ep);
    networkSubEnd(run, SB_NETAR);      // close producer AR / pre-emit tail
    networkSubBegin(run, SB_SOLPREP);  // toSolutionEpoch + per-satellite discontinuity signalling
    // Decision half of the gross-LOS screen.  It runs ahead of the emission,
    // so a declaration reaches the epoch it declares rather than the one after it.  The
    // response half stays at the post-harvest site below, where it must be.  It runs
    // inside this existing bracket rather than behind a new timer slot, because a new
    // slot would change the section-timing artifact for every run, armed or not (as
    // for networkSdEwlAr).  Unreachable unless network.gross_los_emit_exclude.
    networkGrossLosScreen(run, ep, GrossLosPhase::Decide, ep.events);
    // The fixed-cycle fold (network/ar/FixedCycles.hpp) and the ledger of
    // fixed cycles it steps (network/ar/ArLattice.hpp, the lattice):
    // the search's fixed L1/L2 pairs, or the pairs the ledger
    // implies, folded into a held solve beside the float one.  After the gross-LOS Decide,
    // so its declarations release this epoch, and inside this bracket for the reason given
    // above.  Under fold emit with an accepted held solve, solution prep and the emitter
    // read the held vector (x_emit); every other seam keeps the float x_s.  Unreachable
    // unless the fold is armed or network.ambiguity_resolution.trace_lattice.
    ep.fixed_cycles = networkFixedCycles(run, ep);
    // The ring fix's monitor, audit and decisions on this epoch's solve, after the lattice step
    // (its veto reads this epoch's lattice); a decision is held from the next epoch.  Inside
    // this bracket for the reason given above.  No-op without network.ring_fix.enable.
    networkRingFixDecide(run, ep);
    ep.prep = networkSolPrep(run, ep, ep.events);
    networkSubEnd(run, SB_SOLPREP);     // close sol-prep and discontinuity signalling
    // Whether this epoch's solution reached the wire.  Every whole-epoch withhold
    // (observability gate, raim_withhold_sigma0 ceiling) returns before
    // networkEmitStore's emit site, and n_emitted is incremented exactly there,
    // so comparing that counter across the call tests emission.  The tables
    // written once after the first emitted epoch (signals as planned, parameters as
    // armed, contributions as armed) key on it below.
    const std::size_t n_emitted_before = ctx.counters.n_emitted;
    // The smoothed hold's clock clones: advanced over this epoch before the
    // hold reads them at emit.  No-op off.
    networkPbHoldCloneUpdate(run, ep);
    networkSubBegin(run, SB_EMITSTORE); // re-base + store push + solution CSV
    networkEmitStore(run, ep, ep.prep.sol);
    networkSubEnd(run, SB_EMITSTORE);   // close emit/store, order-sensitive, serial
    ep.emitted = ctx.counters.n_emitted != n_emitted_before;
    networkSubBegin(run, SB_IONODIAG);  // iono / ZWD / anchor-info viz traces
    networkIonoDiag(run, ep);
    // The network's slant ionosphere and wet delays on the wire: the K, L and W records of an emitted epoch, from the
    // facts the ring fix and the ionosphere stage noted.  Inside this bracket: a new timer slot would change the
    // section-timing artifact of every run.  No-op without network.emit_link_iono or network.emit_zwd.
    networkEmitLinkIono(run, ep);
    networkSubEnd(run, SB_IONODIAG);   // close iono/ZWD/anchor traces
    networkSubBegin(run, SB_DDFRAC);   // cross-station DD fractional-residual trace
    networkDdFrac(run, ep);
    networkSubEnd(run, SB_DDFRAC);       // close dd-frac
    networkSubBegin(run, SB_SHDEV_VTEC); // SH-deviation carry KF + VTEC coefficient trace
    networkShDevVtec(run, ep);
    networkSubEnd(run, SB_SHDEV_VTEC);  // close sh-dev + VTEC trace
    networkSubBegin(run, SB_T1A);       // SH health probe
    networkShHealth(run, ep, ep.events);
    networkSubEnd(run, SB_T1A);        // close SH health
    networkSubBegin(run, SB_LEVELING); // phase-leveling carry harvest
    networkLeveling(run, ep, ep.events);
    networkSubEnd(run, SB_LEVELING);   // close leveling
    networkSubBegin(run, SB_RAIM);     // post-fit network RAIM + median-polish attribution
    // Post-fit RAIM arming: `carry_warm` requires network.phase_leveling, so gating on
    // it alone would leave post-fit RAIM unreachable on every carry_invariant lineage that
    // leaves leveling off (armed at load, never executed).  ctx.knobs.raim_ci_on is
    // the arming condition for that case (already ANDed with raim_on and the resolved
    // carry_invariant).
    if (raim_on && (carry_warm || ctx.knobs.raim_ci_on)) {
        networkPostFitRaim(run, ep, ep.solve.handoff);
    }
    // Gross line-of-sight screen: it screens the code rows, which the RAIM pass does not test (inside the solve the
    // within-epoch tier's post-fit code test, network.raim_postfit_code, screens them too).  It sits in this bracket,
    // immediately after the RAIM pass, for the ordering reason RAIM's own header
    // gives: erasing an arc's leveling carry (net::ArcState::amb) is the refloat, so it must run after the
    // carry harvest (SB_LEVELING) and before the epoch stash tail.  It has no arming
    // interlock on RAIM: it owns its own residual walk and its own state because
    // the RAIM pass tests no code row, and it must be able to run on a lineage that
    // arms no RAIM tier.  No-op (not even a state allocation) unless
    // network.gross_los_screen.
    // With network.gross_los_emit_exclude armed, the decision half already ran
    // above, before the emission, and this call is the deferred response half, which
    // belongs at this site for the ordering reason above.  Unarmed, this one call does
    // both halves.
    networkGrossLosScreen(run, ep,
                          ctx.knobs.gl_emit_exclude ? GrossLosPhase::Act : GrossLosPhase::Full, ep.events);
    networkSubEnd(run, SB_RAIM);       // close RAIM
    networkSubBegin(run, SB_CLOCKUPD); // two-state clock update + fault QC + retro-flag feed
    networkClockQc(run, ep, ep.solve.handoff, ep.events);
    networkSubEnd(run, SB_CLOCKUPD);       // close clock update + retro feed
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::AfterClockQc, ep.events);
    // Roster disagreement pass (network/assembly/SignalRoster.cpp).  It sits here
    // because this is the first point at which every input of the pass exists in one scope:
    // the arc-level tracker's rows were built in PASS A, the leveling carry (net::ArcState::amb) is post-harvest
    // (networkLeveling), the ambiguity states are post-assembly, the anchor
    // incumbents are post-election, the freed-ambiguity set carries this epoch's slip
    // responses, and `sol` is the solution the wire received.  Every class is a counter; the pass also advances the
    // arc ledger's admitted lifecycle, closes the epoch's decision-site census and, after the
    // first emitted epoch whose roster carries a modelled role, logs the "signals as
    // planned" table with its run-manifest record.
    networkSubBegin(run, SB_ROSTER);
    // The pass also reads `modeled` and `present`: the admitted row set that feeds the
    // admitted lifecycle.  They are in the same scope as every other input of the pass,
    // which is why the pass runs here and not at the build seam.
    networkSignalRosterAudit(run, ep);
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::RosterTail, ep.events);
    networkSubEnd(run, SB_ROSTER);
    // The frame diagnostics and the censuses run
    // before the stash/status block, because the epoch-status row written there reads
    // the post-fit sigma0 and the prefit scalars they fill in.  All off by default;
    // unarmed, each returns on its first line.
    networkSubBegin(run, SB_FRAMEDIAG);
    // Predict half of the block-Baarda census: each family's σ̂₀
    // through the previous epoch is frozen and the per-epoch ladders are cleared
    // before the census's rider feeds this epoch's blocks.  Predict-then-update is
    // the contract: a block standardized by a calibration it contributed to can
    // standardize itself away.
    networkBlockBaardaPredict(run, ep);
    // Station-congruence predict half, with the same contract and reason: σ̂₀ through
    // the previous epoch is frozen before the census's rider feeds this epoch's
    // stations, so a station cannot standardize its own coordinate fault away.
    networkCongruencePredict(run, ep);
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::FrameDiag, ep.events);
    networkSubEnd(run, SB_FRAMEDIAG);
    // The earthquake response after the solve: routes B and C on this epoch's screen, the rejoin's stability test.
    networkStationOpenAfterSolve(run, ep);
    networkStationCommands(run, ep);   // the operator's out and return commands
    networkStationWayBackOpen(run, ep, verdict_withheld);   // a station out for good: its retry, when due
    // The station-users of the stations out, on this epoch's products; a settled one returns from the next epoch.
    networkStationReturn(run, ep, verdict_withheld);
    networkStationVerdict(run, ep);   // RAIM's naming and the congruence sweep of this epoch; acts from the next
    networkStationAsk(run, ep);       // the questions that stand: a station's own receiver answers while it stays in
    networkStationQuestion(run, ep);  // the same, answered by the return's own proof beside the network
    networkStationWayBackClose(run, ep);   // this epoch's final edges, from the two steps above: the next wait
    networkSubBegin(run, SB_STASH_STATUS); // carry re-stash + VCE fold + epoch-status QC
    networkStashStatus(run, ep, ep.events);
    // Smoothed hold: the clones re-harvested on the stash just written, and the clones of
    // the generations that started at this epoch's emit born on it.  No-op off.
    networkPbHoldCloneHarvest(run, ep);
    // The level monitor of the exact coupling update reads the post-fit code and the block the stash
    // just wrote; with the bound raise armed it raises that block before the next
    // fold.  It runs only on a kept epoch, which is every epoch that reaches here.
    // No-op off.
    networkClockLevelMonitor(run, ep);
    // The measure-only instruments of this spine point (network/driver/EpochObservers.hpp).
    networkObserveEpoch(run, ep, NetworkObserverSlot::StashTail, ep.events);
    networkBufferedTraceDrains(run, ep);   // the buffered phase-colour and ambiguity-information trace rows
    networkSubEnd(run, SB_STASH_STATUS);   // close the stash and epoch-status tail, before the readout

    // Per-epoch section-timer readout, emitted-epoch path (network/driver/Run.cpp).
    networkSectionTimersReadout(run, ep, sec);

    // Periodic atomic snapshot; the body is in StateSnapshotWrite.cpp.
    // It stays after the prev_week/prev_tow advance, so the snapshot
    // captures this epoch.
    networkWriteStateSnapshot(run, ep);

    // The flight recorder's retained frame takes this epoch's station blocks by swap, in place
    // of a copy at its capture (FrameDiag).  Last, after every reader of the assemblies (the
    // clock-level monitor and the StashTail observers); no-op unless a frame is pending.
    networkRhsAttribHandOver(run, ep, ep.assembly);
    return LoopSignal::Next;
}

} // namespace GnssProcessor
