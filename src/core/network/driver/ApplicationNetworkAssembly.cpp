/**
 * @file ApplicationNetworkAssembly.cpp
 * @brief The assembly stages of the epoch, called by Application::networkProcessEpoch_: the
 *        PASS-A head and slip scan, the observability prefilter, the shared-column
 *        registration and the PASS-B spine.  PASS B's parallel produce is in
 *        network/assembly/StationBuild.cpp, its consume in network/solve/SolveStations.cpp.
 *
 * The bodies originate in ApplicationNetwork.cpp and were moved here by the
 * network decomposition (docs/record/network_decomposition_plan.md, INC-7).  Former
 * run-TU [&] lambdas are private Application member functions.  Each takes the run, the
 * epoch and the groups of the epoch it writes, and binds the names it uses in its
 * opening block (the epoch form of scripts/nom_ep1_cut.py).  The include block came from
 * ApplicationNetwork.cpp with the bodies (INC-7); the two blocks have changed since, and
 * many of the headers here are unused.
 */

#include "app/Application.hpp"

#include "rinex/MultiRinexSync.hpp"
#include "products/ProductCache.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "network/emit/EmitRebase.hpp"   // emit-layer frame re-base
#include "products/NetworkProductIO.hpp"
#include "products/CombinedCorrectionSigma.hpp"   // combined-correction σ arithmetic (M4)
#include "products/NetworkStateSnapshot.hpp"   // atomic state snapshot + warm resume (RTB-7)
#include "products/LiveEphemerisStore.hpp"     // broadcast a-priori store for brdc_rts (RTF-1)
#include "products/RinexNavParser.hpp"         // RINEX-nav → LiveEphemerisStore loader (RTF-1)
#include "network/solve/ClockAnchor.hpp"   // clockAnchorTakeOwedSteps, clockAnchorOweSteps
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // producer-side network AR (Phase 2+): ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector (A1/A2)
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor (M2)
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands) + increment-2a decision (SD EWL)
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/SharedAdmission.hpp" // the shared satellite parameters of a station
#include "network/state/StationParams.hpp"
#include "network/state/Entities.hpp"      // net::satMap / channelMap (the single-leg known biases)
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // structural fuse (SPEC_prefit_census_observability, INC-2)
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track (PB1a)
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "filter/StateKeySchema.hpp"
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs (INC-2)
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers (INC-2)
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs (P1)
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate (INC-3)
#include "network/state/RunContext.hpp"    // ctx: knobs + Tier-1 carry state + service counters (INC-4)
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) + navAvailabilityGpsSeconds (INC-5)
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair (T0, Increment 2)
#include "slip/TurboEditResolver.hpp"   // per-signal MW+GF integer repair (Increment 2)
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/PassASlipScan.hpp"   // the PASS A scan stages
#include "network/slip/PassASlipDrains.hpp" // the PASS A response drain stages
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap / parseIfPairResetKey (INC-2)
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // identity reads (systemOfSat, ObservableId, ...), carriers
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic (B5)
#include "realtime/RealTimeEngine.hpp"
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"

#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads: Eigen is pinned to 1 thread inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic
#include <fmt/format.h>

#ifdef _OPENMP
#include <omp.h>               // per-station PASS A/B parallelism (gated on station count); pragmas degrade to no-ops when the toolchain lacks /openmp
#endif

#include <algorithm>
#include <cmath>
#include <chrono>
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
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/ProcessTime.hpp"   // processCpuMs (the assembly's processor time)
#include "network/driver/Run.hpp"     // NetworkRun
#include "config/NetworkConfigTypes.hpp"

namespace GnssProcessor {

/**
 * @brief Ends an epoch that PASS B cannot solve: no shared column was registered, or the
 *        consume gave the epoch up (the pivot station of the legacy datum was refused).
 *
 * Counts the epoch as skipped, writes its row of the network trace (week, time of week,
 * present stations, clock satellites, phase-bias columns, five zeros, pins) and a `sync_skip`
 * epoch-status row, and stamps the epoch so the next one's gap test sees it.
 *
 * @param traces           The run's trace streams (the network trace and the epoch status).
 * @param se               The epoch.
 * @param n_skipped        [in/out] The run's skipped-epoch count.
 * @param prev_week        [in/out] Week of the last stamped epoch.
 * @param prev_tow         [in/out] Time of week of the last stamped epoch.
 * @param n_present        Present stations (trace column and status row).
 * @param n_clock          Clock satellites (status row).
 * @param trace_n_clock    The trace row's clock-satellite column; the registration stage passes
 *                         zero, having registered no column.
 * @param trace_n_pb       The trace row's phase-bias column; zero as above.
 * @param trace_total_pins The trace row's pin column; zero as above.
 * @return EpochAction::SkipEpoch.
 */
static EpochAction networkSkipPassBEpoch(NetworkRunTraces& traces, const SyncedEpoch& se,
                                         std::size_t& n_skipped, int& prev_week, double& prev_tow,
                                         int n_present, int n_clock, int trace_n_clock,
                                         int trace_n_pb, int trace_total_pins) {
    ++n_skipped;
    auto& trace = traces.trace;
    if (trace) trace << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                     << ',' << n_present << ',' << trace_n_clock << ',' << trace_n_pb
                     << ',' << 0 << ",0,0,0,0," << trace_total_pins << '\n';
    { EpochStatusRow es; es.n_present = n_present; es.n_clock_sats = n_clock;
      traces.emitEpochStatus(se.time, "sync_skip", es); }
    prev_week = se.time.week; prev_tow = se.time.tow;
    return EpochAction::SkipEpoch;
}

EpochAction Application::networkPassAHead_(NetworkRun& run, const NetworkEpoch& ep,
                                           EpochPassA& pass_a) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    std::vector<std::vector<PppObservation>>& modeled = pass_a.modeled;  // written
    std::vector<bool>& present = pass_a.present;  // written
    std::set<std::string>& shared_phase_keys = pass_a.shared_phase_keys;  // written
    // ---- End of the bindings ----
    // Alias block (INC-7 migration mechanic): the body reads the former runNetwork()
    // locals under their original names, and the former epoch-loop `continue`s are
    // the EpochAction::SkipEpoch returns (their site-specific bookkeeping is kept
    // as it was).
    auto& stations = setup.stations;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    auto& n_skipped = ctx.counters.n_skipped;
    auto& trace                = traces.trace;
    auto emitEpochStatus = [&](const char* disposition, const EpochStatusRow& r) {
        traces.emitEpochStatus(se.time, disposition, r);
    };
    // The phase side of the code-bias admission (network.cb_admission): the run-latched set of
    // admitted code keys (null unless the key is on and the census ran).  It is passed into every
    // networkAdmitSharedStates call, so a signal whose code was quarantined also
    // allocates no phase-bias state, and shared_phase_keys (built from the states)
    // excludes it consistently.  Null: byte-identical.
    const std::set<std::string>* cbadm_admit =
        (config_.estimateNetworkSatCodeBias() && ctx.admission.active)
            ? &ctx.admission.admitted : nullptr;

    // Legacy single-pivot datum: the pivot is modelled first, so its usable phase
    // signals restrict the shared phase-bias columns to those with a pivot-receiver
    // ambiguity pin, and an absent pivot skips the epoch (no datum).  Prioritized
    // mode treats the pivot as an ordinary station (modelled in the tail loop from
    // i_lo = 0, with no special skip) and elects the per-(sat,signal) anchors after
    // the cross-station prune, so this block is skipped and a missing pivot does not
    // cost the whole epoch (the pivot is not a single point of failure).
    if (!phase_datum_prioritized) {
        NetStation& piv = stations.front();
        auto it = se.by_station.find(piv.name);
        if (it == se.by_station.end() || it->second.empty()) {
            // No datum station this epoch, so no clean phase-bias gauge: skip.
            ++n_skipped;
            if (trace) trace << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                             << ",0,0,0,0,0,0,0,0,0\n";
            emitEpochStatus("sync_skip", {});   // only week/tow available
            return EpochAction::SkipEpoch;
        }
        piv.pstate.epoch_time = se.time;
        // The pivot's own elevation-mask / no-model writer.
        // Reached only on the legacy (non-prioritized) datum, where station 0 is
        // modelled here instead of in the parallel tail.  Both reference files run the eq34
        // chain, which sets the prioritized knob too (Knobs.cpp), so this block is inert there
        // and the parallel tail (passAScanStations) covers the whole population.
        std::map<std::string, DropReason> piv_drops;
        if (!piv.model->computeModels(it->second, piv.pstate, modeled.front(),
                                      ctx.reasons.armed ? &piv_drops : nullptr)
            || modeled.front().empty()) {
            ++n_skipped;
            if (trace) trace << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                             << ",0,0,0,0,0,0,0,0,0\n";
            emitEpochStatus("sync_skip", {});   // only week/tow available
            return EpochAction::SkipEpoch;
        }
        // allow all pivot phase signals (minus those the code-bias admission census quarantined)
        networkAdmitSharedStates(rowContextOf(config_, piv), piv.params, modeled.front(), {}, cbadm_admit);
        present.front() = true;
        for (const auto& [sat, why] : piv_drops) {
            if (why == DropReason::None) continue;
            arcReasonExpand(ctx.reasons, ctx.arc_ledger, 0, sat, "",
                            why == DropReason::BelowMask ? kArcReasonMask
                                                         : kArcReasonNoModel);
        }
    }

    if (!phase_datum_prioritized)
        for (const auto& kv : stations.front().params.shared.sat_phase_bias)
            shared_phase_keys.insert(satPhaseBiasText(kv.first));
    return EpochAction::Proceed;
}

void Application::networkPassASlipScan_(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a,
                                        NetworkSlipFunnel& funnel, EpochEvents& events) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    double dt = ep.clock.dt;
    double pl_now_s = ep.clock.pl_now_s;
    bool carry_warm = ep.clock.carry_warm;
    std::vector<std::vector<PppObservation>>& modeled = pass_a.modeled;  // written
    std::vector<bool>& present = pass_a.present;  // written
    const std::set<std::string>& shared_phase_keys = ep.pass_a.shared_phase_keys;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = funnel.carry_slipped_raw;  // written
    SlipQcChannel& qc = run.engines.slip_qc;
    EpochEvents::Slip& slip_ev = events.slip;   // written
    // ---- End of the bindings ----
    // Alias block (INC-7 migration mechanic).
    auto log = log_manager_.getLogger("main_log");
    auto& stations = setup.stations;
    const int n_sta_total = setup.n_sta_total;
    const bool parallel_on = setup.parallel_on;
    const int n_threads = setup.n_threads;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    const bool carry_invariant         = ctx.knobs.carry_invariant;
    const bool trace_flag_rates = ctx.knobs.trace_flag_rates;
    // The producer AR search's suspect-corner mask is armed (the MW admission
    // records its unknown-integer identities only then).
    const bool ar_suspect_armed = ctx.knobs.ar_suspect_epochs > 0;
    net::ArcTable& arc_rows = ctx.entities.arcs;   // the leveling carry
    net::NetworkEntities& entities = ctx.entities;   // written: los
    auto& fr_if_slip = ctx.counters.fr_if_slip;
    // The same set of admitted code keys (see networkPassAHead_): null unless network.cb_admission is
    // on and the census ran.  Withholds a quarantined signal's phase-bias state.
    const std::set<std::string>* cbadm_admit =
        (config_.estimateNetworkSatCodeBias() && ctx.admission.active)
            ? &ctx.admission.admitted : nullptr;

    const int i_lo = phase_datum_prioritized ? 0 : 1;

    // PASS-A slip-scan seam (INC-6): the per-station buffers that the parallel loop
    // below fills and the serial slip-QC drains (network/slip/SlipQc.cpp) consume.
    PassABuffers pa(stations.size());
    // The elevation-mask and no-model writers.  The refusal
    // is taken inside computeSatelliteGeometry, which carries no station identity,
    // so it is captured through the model's own per-satellite drop-reason map and
    // folded here, where the station index is known.  One map per station index:
    // the loop below is OpenMP-parallel, so a shared buffer would race (the same
    // reason present[] is folded through a per-index char buffer).  Allocated only
    // while the writers are armed, so an unarmed run pays one bool test.
    const bool sid_screens = ctx.reasons.armed;
    std::vector<std::map<std::string, DropReason>> pa_drops(
        sid_screens ? stations.size() : 0);

    // The handles the stages read, built once per epoch.
    const PassAView v{se, ctx, traces, config_, log, dt, pl_now_s, carry_warm, stations,
        modeled, present, shared_phase_keys, carry_slipped_ambs, qc, slip_ev, n_sta_total,
        parallel_on, n_threads, phase_datum_prioritized, carry_invariant, trace_flag_rates,
        ar_suspect_armed, arc_rows, fr_if_slip, cbadm_admit, i_lo, pa, sid_screens, pa_drops};

    // The stages, in epoch order. Each binds the names it uses from the view.
    passAScanStations(v);       // models, shared states, MW and IF-phase detection (parallel)
    passALogSignalNotes(v);     // the lines on the models' choice of signals, serial
    passAFoldPresent(v);        // present[] and the thrown-station log, serial
    passAFoldDropReasons(v);    // elevation-mask and no-model reasons into the arc ledger
    passASecondCode(v);         // second code channel cells, edges and counters
    passASecondPhase(v);        // second phase channel cells, edges, counters and witness
    passARawObservables(v);     // shared raw slip observables, qualification, CS-GF authority
    const bool datum_detect_on = !phase_datum_prioritized
                                 && config_.networkCycleSlipDatumStationDetect()
                                 && config_.networkCycleSlipMwDetect();
    passADatumStationMwDetect(v, datum_detect_on);
    passAFoldMwAdmission(v);    // MW admission census into the run counters

    // Simulation only (network.ring_fix.mask_slip_*): the masked arc's carried entries before the drains.
    const SlipMaskSnapshot slip_mask = passASlipMaskSnapStage(v);
    // The serial response drains start here.  The first is the phase-leveling T0 repair
    // (network/slip/SlipQc.cpp); the others stand among the passA*Stage calls below
    // (network/slip/PassASlipDrains.cpp), in the order they run.
    networkSlipDrainT0Repairs(pa, config_, stations, present, i_lo, n_sta_total,
                              arc_rows, se, log);

    // Per-epoch re-level response state (SPEC_slip_relevel_walk §6): an epoch event, empty when
    // the epoch starts, filled by the response stages below that take relevel_ptr (the MW refloat,
    // IF-TD, GF jump, three-carrier, wind-up restart, gap re-entry, injected and station-opening
    // stages; the simulation's slip mask takes entries out) and read by many later stages, among them
    // the inject, the float's drop, the chain election, the ring fix and the harvest guard.  nullptr when
    // the knob is off, so the stages' inserts are never reached (byte-identical; the refsat_mark_sats pattern).
    RelevelEpochState* relevel_ptr =
        config_.networkCycleSlipRelevelFreeEpoch() ? &slip_ev.relevel : nullptr;

    bool mw_carry_warm = carry_warm;
    passAResumeSlipWarmup(v, mw_carry_warm);
    passAThreeCarrierTestStage(v);  // the three-carrier test: read by the verdict's code-outlier rule
    // The first epoch after a stop whose held integers are tested: the moves over the stop.
    passAStopMoveStage(v);
    // The stations' own moves since the epoch before (network.station_open_move), read first: a moved
    // station is left out of the satellites' steps.
    StationMoveEpoch moves = passAStationMoveReadStage(v);
    // The satellites' own between-epoch steps, read once: the preview inside the common-band
    // verdict, the IF-TD driver and the jump test take the same numbers.  Null for the slip test unless
    // network.cycle_slip.if_phase_td_sat_centre is "satellite".  The clocks and the release of the clock
    // anchor have a reading of their own, over the span each clock's value stands for.
    const SlipQcConfig& sq_centre = config_.getNetworkConfig().slip_qc;
    const SatelliteStepEpoch satellite_steps = passASatelliteStepStage(v, moves.displaced);
    const std::map<std::string, SatelliteStepRead> clock_steps =
        passAClockStepReadStage(v, satellite_steps, moves.displaced);
    const SatelliteStepEpoch* slip_test_steps =
        sq_centre.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::Satellite ? &satellite_steps
                                                                                : nullptr;
    // The moved stations are opened at this epoch, and the preview and the IF-TD driver read what their
    // moves left of their arcs' values.
    passAStationMoveSettleStage(v, slip_test_steps, moves);
    const StationMoveEpoch* station_moves = moves.armed ? &moves : nullptr;
    // The first scan after a warm resume: the four slip answers below, and the verdict that scopes them, find their arcs in
    // the stations' live columns, and there are none yet.
    const int lent = passALendResumedArcs(ctx, stations);
    CommonBandEpoch common_band;
    passACommonBandVerdict(v, common_band, slip_test_steps, station_moves);
    const CommonBandEpoch* common_band_ptr = common_band.armed ? &common_band : nullptr;

    std::map<net::ArcTuple, RelevelPend> relevel_pend =
        passAMwRefloatStage(v, mw_carry_warm, datum_detect_on, relevel_ptr, common_band_ptr);
    // The satellite clock event sink (the epoch's event map and the slip-QC counters):
    // nullptr when the knob is off, so the driver's classification is never reached
    // (byte-identical).
    IfTdSatClockSink sat_clock_sink{slip_ev.sat_clock_step, qc.counters};
    IfTdSatClockSink* sat_clock_ptr =
        config_.getNetworkConfig().slip_qc.if_phase_td_sat_clock_event ? &sat_clock_sink : nullptr;
    // The two-way centring sink (its parameter, the slip-QC counters, the columns the tracked a priori reads and the
    // satellites' steps): nullptr when the knob is off, so the driver centres nothing (byte-identical).
    IfTdSatCentreSink sat_centre_sink{sq_centre.if_phase_td_sat_centre_min_stations, qc.counters,
                                      ctx.knobs.apriori_track_on ? &slip_ev.sat_centre_col : nullptr,
                                      slip_test_steps};
    IfTdSatCentreSink* sat_centre_ptr =
        sq_centre.if_phase_td_sat_centre != SlipQcConfig::IfTdCentre::None ? &sat_centre_sink
                                                                           : nullptr;
    passAIfTdStage(v, relevel_ptr, relevel_pend, common_band_ptr, sat_clock_ptr, sat_centre_ptr,
                   station_moves, &satellite_steps);
    passAClockStepReleaseStage(v, clock_steps);   // after the driver: see the stage
    passAGfArcJumpStage(v, relevel_ptr, relevel_pend, common_band_ptr);
    passAThreeCarrierStage(v, relevel_ptr, relevel_pend, common_band_ptr);
    if (lent > 0) passATakeBackResumedArcs(stations);
    passAWindupRestartStage(v, relevel_ptr, relevel_pend);
    passAGapReentryStage(v, relevel_ptr, relevel_pend);
    passAInjectedFreeStage(v, relevel_ptr, relevel_pend);
    passAStationOpenRestartStage(v, relevel_ptr, relevel_pend);   // the earthquake response's restarts (routes B and C)
    passAStationAskRestartStage(v, relevel_ptr, relevel_pend);    // a wrong first link opened after a question's answer
    passASlipMaskApplyStage(v, relevel_ptr, relevel_pend, slip_mask);
    passAClockFollowReadStage(v, moves.displaced);   // the clocks' steps once more, without the arcs flagged above
    net::assignRelevelPend(entities, relevel_pend);
    // The clock events of an epoch that ended before the anchor's guard, for the fold and the guard.  After the slip
    // stages: the IF-TD driver keeps the arcs of a reference satellite that is in this map, a real slip included.
    clockAnchorTakeOwedSteps(ctx, slip_ev.sat_clock_step);
}

void Application::networkAssemblyPrefilter_(NetworkRun& run, const NetworkEpoch& ep,
                                            EpochPassA& pass_a) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    const SlipQcChannel& qc = run.engines.slip_qc;
    std::vector<std::vector<PppObservation>>& modeled = pass_a.modeled;  // written
    const std::vector<bool>& present = ep.pass_a.present;
    int& n_dropped_sats = pass_a.n_dropped_sats;  // written
    // ---- End of the bindings ----
    // Alias block (INC-7 migration mechanic).
    auto& stations = setup.stations;
    const int n_sta_total = setup.n_sta_total;
    auto& slip_raw_trace       = traces.slip_raw_trace;

    // Raw cycle-slip observables (network.trace_slip_raw), written whether or not any
    // slip detector is armed.  Written before the observability pre-filter, so a
    // satellite about to be dropped is still captured.  For each present
    // station+satellite the primary dual-frequency pair (the two lowest distinct bands
    // whose phase and matching code "C"+sig[1:] are present) yields MW, GF (=L1−L2) and
    // first-signal phase-minus-code (all in m), plus the per-band RINEX LLI.  Absolute
    // values: the slip signature comes from differencing adjacent epochs offline.
    //
    // The arithmetic lives in network/slip/RawObservables.cpp (slip-QC hardening, spec
    // §1): every instrument and response that SlipQcParams::anyConsumer lists reads the same numbers as evidence, and a
    // single definition of "the raw step" keeps them from diverging.  This site is a pure
    // consumer walking qc.epoch.rows in the same order, so its rows are byte-unchanged
    // when the trace is the only consumer.
    if (slip_raw_trace.is_open() && qc.epoch.computed) {
        for (int i = 0; i < n_sta_total; ++i) {
            if (!present[i]) continue;
            for (const auto& r : qc.epoch.rows[static_cast<std::size_t>(i)]) {
                slip_raw_trace
                    << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                    << stations[i].name << ',' << r.satellite << ','
                    << r.sig1 << ',' << r.sig2 << ','
                    << fmt::format("{:.2f}", r.elev_deg) << ','
                    << (r.dual ? fmt::format("{:.4f}", r.mw_m) : std::string{}) << ','
                    << (r.dual ? fmt::format("{:.4f}", r.gf_m) : std::string{}) << ','
                    << fmt::format("{:.4f}", r.l1_c1_m) << ',' << r.lli1 << ',' << r.lli2 << '\n';
            }
        }
    }

    // --- Cross-station observability pre-filter -------------------------
    // A satellite clock is well determined for a network product only when at
    // least kMinStationsPerSat stations observe it: a single-station satellite
    // clock is tied to that one receiver clock and, at marginal geometry, becomes
    // the extra near-zero direction that trips the rank gate.  Such satellites are
    // dropped from the network entirely for this epoch, both the shared
    // clock/phase-bias states and the underlying observations.  The observations
    // must go too: a satellite kept in the design with no shared clock column would
    // pin its station's receiver clock absolutely and so remove the clock gauge the
    // datum is meant to pin (declared > observed, and the gate would then reject
    // every epoch).  Dropping the whole satellite keeps one weak satellite from
    // forcing the whole epoch to be withheld; the gate remains the final safety net
    // for a real residual deficiency.
    constexpr int kMinStationsPerSat = 2;
    n_dropped_sats = 0;
    {
        std::map<std::string, int> sat_station_count;
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            for (const auto& kv : stations[i].params.shared.sat_clock)
                ++sat_station_count[net::satKey(kv.first)];
        }
        std::set<std::string> dropped_sats;
        for (const auto& kv : sat_station_count)
            if (kv.second < kMinStationsPerSat) { dropped_sats.insert(kv.first); ++n_dropped_sats; }

        if (!dropped_sats.empty()) {
            for (size_t i = 0; i < stations.size(); ++i) {
                if (!present[i]) continue;
                // The cross-station observability gate is a coverage gate too:
                // the same rule as the phase-bias gate one level
                // up, applied to the satellite clock.  It is the one that removes
                // rows, so it opens admitted gaps where the phase-bias gate opens
                // none.  Both share the `gate` bit; the drop-edge counters keep them
                // separable at the readout.
                for (const std::string& ds : dropped_sats)
                    arcReasonExpand(ctx.reasons, ctx.arc_ledger,
                                    static_cast<int>(i), ds, "", kArcReasonGate);
                // Remove the dropped satellites' observations so their rows are
                // not built (and so cannot pin the receiver clock).
                auto& obs = modeled[i];
                obs.erase(std::remove_if(obs.begin(), obs.end(),
                              [&](const PppObservation& o) { return dropped_sats.count(o.satellite) != 0; }),
                          obs.end());
                // Prune the now-orphaned shared states.
                StationParams& set = stations[i].params;
                std::set<SatId> keep_clk_ids;
                std::set<SatSignalId> keep_pb_ids;
                for (const auto& kv : set.shared.sat_clock)
                    if (!dropped_sats.count(net::satKey(kv.first))) keep_clk_ids.insert(kv.first);
                for (const auto& kv : set.shared.sat_phase_bias)
                    if (!dropped_sats.count(net::satKey(kv.first.sat))) keep_pb_ids.insert(kv.first);
                pruneSatClockExcept(set, keep_clk_ids);
                pruneSatPhaseBiasExcept(set, keep_pb_ids);
            }
        }
    }
}

/**
 * @brief Publishes, per station, the satellite code biases its rows take as known terms this
 *        epoch (@c network.code_pin_single_leg_hold; see networkCodePinLegKnownBiases).
 *
 * The parked signal of a single-leg edge is held by one station at most, so the two-station
 * rule removed its slot from that station's set and its code row would enter the solve
 * without the satellite bias.  The station's rows take the edge's parked value instead
 * (NetStation::pin_leg_known_cb, read by networkStationRows).  Every station's map is
 * cleared first, so a closed edge leaves nothing behind.
 *
 * @param ctx      The run context (read: the edges, pin pairs and previous values of the last
 *                 kept epoch; written: the counter cb_pin_leg.parked_station_epochs, counted
 *                 on every assembled epoch).
 * @param stations The stations (written: pin_leg_known_cb).
 * @param present  Presence of each station this epoch.
 * @param removed  Per station, the satellite code-bias slots the two-station rule removed.
 * @param registered_code_keys This epoch's registered code columns.
 */
static void networkPinLegPublishKnownBiases(
    NetworkRunContext& ctx, std::vector<NetStation>& stations, const std::vector<bool>& present,
    const std::vector<std::vector<SatSignalId>>& removed,
    const std::vector<std::pair<std::string, std::string>>& registered_code_keys) {
    for (NetStation& st : stations) st.pin_leg_known_cb.clear();
    // Carrier frequency of a (sat, signal) from any present station's model, as the code
    // datum rows read it.
    const auto freqOf = [&](const std::string& sat, const std::string& sig) -> double {
        for (size_t i = 0; i < stations.size(); ++i)
            if (present[i]) {
                const double f = stations[i].rows->freq.getFrequency(sig, systemOfSat(sat), sat);
                if (std::isfinite(f) && f > 0.0) return f;
            }
        return 0.0;
    };
    const auto edges = networkCodePinLegKnownBiases(
        registered_code_keys, freqOf,
        net::satMap(ctx.entities.sats, &net::SatelliteState::code_pin_leg_edge),
        net::satMap(ctx.entities.sats, &net::SatelliteState::code_bias_ifpin_pair),
        net::channelMap(ctx.entities.constellations, &net::ChannelState::code_bias_prev));
    if (edges.empty()) return;
    for (size_t i = 0; i < stations.size() && i < removed.size(); ++i) {
        if (!present[i]) continue;
        for (const SatSignalId& id : removed[i]) {
            const auto eit = edges.find(net::satKey(id.sat));
            if (eit == edges.end() || id.signal.obsCode(ObsType::Code) != eit->second.parked)
                continue;
            stations[i].pin_leg_known_cb[id] = eit->second.parked_m;
        }
        if (!stations[i].pin_leg_known_cb.empty()) ++ctx.counters.cb_pin_leg.parked_station_epochs;
    }
}

EpochAction Application::networkAssemblyRegisterColumns_(NetworkRun& run, const NetworkEpoch& ep,
                                                         EpochColumns& columns) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    NetworkEstimator& est = run.engines.est;
    const std::vector<bool>& present = ep.pass_a.present;
    const std::set<std::string>& shared_phase_keys = ep.pass_a.shared_phase_keys;
    std::vector<std::string>& registered_clock_sats = columns.registered_clock_sats;  // written
    std::vector<std::pair<std::string, std::string>>& registered_code_keys = columns.registered_code_keys;  // written
    std::vector<std::string>& col_desc = columns.col_desc;  // written
    int& n_clock = columns.n_clock;  // written
    int& n_pb = columns.n_pb;  // written
    int& n_cb = columns.n_cb;  // written
    int& n_present = columns.n_present;  // written
    const EpochEvents& events = ep.events;
    // ---- End of the bindings ----
    // Alias block (INC-7 migration mechanic).
    const auto& nc = config_.getNetworkConfig();
    auto& stations = setup.stations;
    auto& sh_model = setup.sh_model;
    auto& n_skipped = ctx.counters.n_skipped;
    auto& prev_tow = ctx.counters.prev_tow;
    auto& prev_week = ctx.counters.prev_week;
    auto& last_n_present = ctx.counters.last_n_present;
    auto& last_n_clock_sats = ctx.counters.last_n_clock_sats;
    auto& spectrum_diag_budget = ctx.counters.spectrum_diag_budget;

    // --- Register the shared column layout (reset the hoisted estimator) ---
    est.reset();
    std::set<std::string> clk_seen;
    for (size_t i = 0; i < stations.size(); ++i) {
        if (!present[i]) continue;
        for (const auto& kv : stations[i].params.shared.sat_clock) {
            const std::string sat = net::satKey(kv.first);
            est.registerClock(sat);
            if (clk_seen.insert(sat).second) registered_clock_sats.push_back(sat);
        }
    }
    // The registration of each epoch under network.cb_admission: an admitted code pair is
    // registered only when >= 2 present stations hold its state this epoch (the
    // per-epoch guard).  A single-station code column is confounded with that
    // receiver's clock and goes near-null; registering on window-latched admission
    // alone (at >= 1 station) brings those columns back (22 -> 43 near-null
    // directions on the 305-station arm).  The anti-flap property is kept because
    // the admitted set stays latched (census): only the per-epoch registration
    // follows coverage, and this stage prunes no station parameter, so a withheld column
    // re-registers as soon as >= 2 stations return.  cbadm_reg_code_keys holds the
    // (sat,signal) code columns registered this epoch.
    //
    // The phase co-gate is not applied here.  It sits upstream, at
    // phase-bias state allocation in networkAdmitSharedStates,
    // and it keys off the run-latched census-admitted set, not off
    // cbadm_reg_code_keys, the narrower per-epoch registered subset.  Two separate
    // reasons, both load-bearing:
    //  - Level: withholding a registerPhaseBias for a key still present in
    //    shared_phase_keys breaks the "every shared_phase_key is a registered
    //    column" invariant that eq34 / carry / snapshot rely on (a registration-site
    //    co-gate crashes the on path).  Allocating no phase-bias state at all keeps
    //    shared_phase_keys consistent everywhere by construction.
    //  - Granularity (a deliberate ruling): the co-gate stays at census
    //    granularity.  Following per-epoch code coverage would churn phase-state
    //    allocation every epoch, which the anti-flap design exists to prevent, and
    //    thrash eq34/carry/snapshot.  The accepted residue is a transient orphan
    //    window, counted by ctx.counters.n_cbadm_phase_orphan_key_epochs below.
    //
    // Why a sparse signal must leave the shared system on both bias families: that
    // phase column has no same-signal code co-anchor and, with two stations, no
    // reachable ambiguity pin, so it collapses to a pure-PB near-null gauge (89 such
    // directions on the 305-station arm, the phase counterparts L2X/L7X/L1I of the
    // quarantined code pairs C2X/C7X/C1I).  Withholding it folds the bias into each
    // station's float ambiguity, symmetric with the code sponge.  A per-satellite
    // co-gate is too coarse (a satellite admitted on its dense signals would keep
    // its sparse signals' phase columns); the granularity must match the code
    // admission unit, which is per-(sat,signal).
    std::set<std::string> cbadm_reg_code_keys;   // raw "sat|sig" code keys registered this epoch (admitted and >=2 present stations)
    const bool cbadm_on =
        config_.estimateNetworkSatCodeBias() && ctx.admission.active;
    if (cbadm_on) {
        std::map<std::string, int> code_epoch_count;   // admitted "sat|sig" -> #present stations this epoch
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            for (const auto& kv : stations[i].params.shared.sat_code_bias) {
                const std::string code_key = satCodeBiasText(kv.first);
                if (ctx.admission.isAdmitted(code_key)) ++code_epoch_count[code_key];
            }
        }
        for (const auto& [key, cnt] : code_epoch_count)
            if (cnt >= 2) cbadm_reg_code_keys.insert(key);
    }
    for (const auto& pk : shared_phase_keys) {
        const auto parts = StateKeys::parseSatPhaseBiasKey(pk);
        if (!parts) continue;
        // Register every shared_phase_key unconditionally: the admission's phase
        // co-gate sits upstream at phase-bias state allocation
        // (networkAdmitSharedStates, cbadm_admitted_code_keys),
        // so shared_phase_keys already excludes a quarantined signal's phase.
        // Gating here instead would break the "every shared_phase_key is a
        // registered column" invariant that eq34/carry/snapshot rely on (crash).
        est.registerPhaseBias(parts->satellite, parts->signal);
        // Measure the granularity seam's orphan window.  This loop is the
        // only place that sees all three sets at once: the census-admitted set
        // (ctx.admission), this epoch's registered code keys (cbadm_reg_code_keys)
        // and the shared phase set (shared_phase_keys).  An admitted code key that
        // fell below 2 present stations this epoch has its code column withheld
        // while its same-signal phase column stays shared: one (key, epoch) pair of
        // orphan window.  Expected 0 at 305-station density (every admitted
        // satellite has >= 2 present stations there); a sparse-tier run showing it
        // nonzero and coincident with withholds is the data that would reopen the
        // ruling.
        if (cbadm_on) {
            // Key-format asymmetry: phase-bias keys carry the phase observable
            // ("C26|L2X|PB"), while the admission census and cbadm_reg_code_keys
            // carry the code one ("C26|C2X").  The companion mapping is
            // L<band><attr> -> C<band><attr>, the same transform the state-alloc
            // co-gate applies (networkAdmitSharedStates).
            // Reusing the phase signal unchanged would match nothing and leave this
            // counter permanently 0, inert wiring that reads as "no orphans"
            // (standing invariant #4).
            const auto phase =
                SignalId::fromObsCode(systemOfSat(parts->satellite), parts->signal);
            if (phase) {
                const std::string code_key =
                    StateKeys::makeSatBiasKey(parts->satellite, phase->obsCode(ObsType::Code));
                if (ctx.admission.isAdmitted(code_key) && !cbadm_reg_code_keys.count(code_key))
                    ++ctx.counters.n_cbadm_phase_orphan_key_epochs;
            }
        }
    }
    // Register the satellite code-bias (OSB) columns (W6, full multi-band): every
    // (sat,signal), i.e. every frequency band and every tracking channel
    // (attribute), for which at least two present stations carry an OSB state.
    // Collected (deduplicated, first-seen order) for the code-bias datum
    // constraints, the D2 carry-forward and the solution trace.  Empty unless
    // estimate_sat_code_bias.
    //
    // The default admission gate (network.cb_admission off) is per-epoch >=2-station coverage: a
    // single-station code bias is fully confounded with that station's receiver
    // code bias and cannot be separated, so it stays a local nuisance (its sat-bias
    // state is pruned below, and its raw code row folds into the receiver clock /
    // slant iono, as without the code-bias columns).  Everything with >=2 stations is a
    // first-class shared OSB column, datumed in the solve (networkCodeBiasDatum,
    // network/solve/CodeBiasDatum.cpp): the inter-band DCBs need an ionosphere constraint (the
    // GIM or the SH field) or the per-satellite pins of network.sat_gf_datum, while same-band
    // channels (C1C vs C1W, C2W vs C2L, ...) need no iono at all (at equal frequency the receiver
    // and ionosphere terms cancel in the raw between-channel difference, leaving the satellite
    // inter-channel bias).  The datum rows cover the columns of a third band too.
    //
    // Under network.cb_admission (ctx.admission.active), registration
    // follows the run-latched census verdict and the per-epoch coverage: an
    // admitted pair registers when >= 2 present stations hold its state this epoch
    // (cbadm_reg_code_keys above), and its state is kept through coverage dips, so
    // it re-registers when coverage returns (the anti-flap property).  A
    // quarantined pair is not pruned here (this branch prunes nothing), so it
    // survives as a station-local sponge (Schur-eliminated station-side, never
    // registered, never datumed).  See network/assembly/BiasAdmission.hpp.
    if (config_.estimateNetworkSatCodeBias()) {
        std::set<std::string> cb_seen;
        NetworkBiasAdmission& adm = ctx.admission;
        if (!adm.active) {
            // --- network.cb_admission off: legacy per-epoch >=2-station gate (byte-identical) ---
            std::map<std::string, int> cb_station_count;   // "sat|signal" -> #stations
            for (size_t i = 0; i < stations.size(); ++i) {
                if (!present[i]) continue;
                for (const auto& kv : stations[i].params.shared.sat_code_bias)
                    ++cb_station_count[satCodeBiasText(kv.first)];
            }
            std::set<std::string> keep_keys;
            for (const auto& [key, cnt] : cb_station_count)
                if (cnt >= 2) keep_keys.insert(key);

            // The single-leg hold: the slots this rule removes, kept for the known biases
            // below (empty with the key off).
            const bool pin_leg_known = config_.networkCodePinSingleLegHold() && ctx.knobs.cb_time_linked;
            std::vector<std::vector<SatSignalId>> removed(pin_leg_known ? stations.size() : 0);
            for (size_t i = 0; i < stations.size(); ++i) {
                if (!present[i]) continue;
                StationParams& set = stations[i].params;
                std::set<SatSignalId> station_keep_ids;
                for (const auto& kv : set.shared.sat_code_bias) {
                    const std::string code_key = satCodeBiasText(kv.first);
                    if (!keep_keys.count(code_key)) {
                        if (pin_leg_known) removed[i].push_back(kv.first);
                        continue;
                    }
                    station_keep_ids.insert(kv.first);
                    const std::string sat = net::satKey(kv.first.sat);
                    const std::string signal = kv.first.signal.obsCode(ObsType::Code);
                    est.registerCodeBias(sat, signal);
                    if (cb_seen.insert(code_key).second)
                        registered_code_keys.emplace_back(sat, signal);
                }
                pruneSatCodeBiasExcept(set, station_keep_ids);
            }
            if (pin_leg_known)
                networkPinLegPublishKnownBiases(ctx, stations, present, removed, registered_code_keys);
        } else {
            // --- network.cb_admission on: run-latched admission, per-epoch >=2 registration and
            // station-local quarantine.  cbadm_reg_code_keys (computed above the
            // phase loop) is the admitted set restricted to keys with >= 2 present
            // stations this epoch; only those register a shared column.  No station
            // parameter is pruned here (the quarantined and the per-epoch-withheld
            // admitted ones stay), so a withheld one is a local column of its station
            // this epoch (networkSplitStation catches the throw of codeBiasColumn) and
            // registers again when coverage returns.
            for (size_t i = 0; i < stations.size(); ++i) {
                if (!present[i]) continue;
                StationParams& set = stations[i].params;
                for (const auto& kv : set.shared.sat_code_bias) {
                    // not pruned here, whatever its verdict
                    const std::string code_key = satCodeBiasText(kv.first);
                    const std::string sat = net::satKey(kv.first.sat);
                    const std::string signal = kv.first.signal.obsCode(ObsType::Code);
                    if (cbadm_reg_code_keys.count(code_key)) {
                        est.registerCodeBias(sat, signal);
                        if (cb_seen.insert(code_key).second)
                            registered_code_keys.emplace_back(sat, signal);
                    } else if (!adm.isAdmitted(code_key)
                               && !adm.seen.count(code_key)
                               && adm.late_tracked.insert(code_key).second) {
                        // A key the census never classified was first seen after the
                        // window and is implicitly quarantined (invariant #4
                        // telemetry).  An admitted key that is only below the
                        // per-epoch coverage this epoch is not late: it is kept and
                        // re-registers later.
                        ++ctx.counters.n_cb_late_quarantined;
                    }
                }
            }
        }
    }

    // Register the global SH-VTEC coefficient columns (estimate_iono_sh).  The
    // layout is fixed (all (N+1)² coefficients of every shell, every epoch,
    // independent of the satellite set), so the field is continuous across epochs
    // and the Kaula prior can keep every coefficient soft-pinned (the rank gate then
    // stays at #constellations regardless of coverage; design §6.1).  Dual layer
    // (Iono-2): the second shell registers under its own "SH2" keys after the
    // legacy layer, preserving the layer-0 column order.
    if (config_.estimateNetworkIonoSh() && sh_model) {
        for (const ShLayer& lay :
             shLayers(config_.getGlobalVtecShConfig(), sh_model.get(),
                      setup.sh_model2.get()))
            for (const auto& c : lay.model->coeffs())
                est.registerVtecCoeff(c.n, c.m, c.trig, lay.layer);
    }

    // Clones (network.carry_coupling_clock_clone, carry_coupling_bias_clone, carry_coupling_departed_clone): the
    // one-epoch clones of the previous border, after every other registration so that no existing column index moves
    // (only the shared history follows them), and before the label map and beginEpoch.  No-op off.
    networkClockCloneRegister(ctx, est, registered_clock_sats, events);
    // Shared history (network.carry_coupling_shared_history): the shared-history columns, after
    // the clones (network/carry/SharedHistory.hpp).  No-op off.
    networkSharedHistoryRegister(ctx, est);

    n_clock = static_cast<int>(registered_clock_sats.size());
    n_pb    = static_cast<int>(shared_phase_keys.size());
    n_cb    = static_cast<int>(registered_code_keys.size());
    n_present = static_cast<int>(std::count(present.begin(), present.end(), true));
    last_n_present    = n_present;   // most-recent station-presence count for the health heartbeat (RTB-6)
    last_n_clock_sats = n_clock;     // most-recent registered-clock-sat count for the health heartbeat (RTB-6, P4b)

    // Column -> human descriptor map (estimability diagnostic): lets the spectrum dump
    // name the shared parameters that span the near-zero eigen-directions (unpinned
    // gauges).  Populated only while the estimability trace (off by default) is armed and
    // its budget of dumps lasts (network.trace_estimability_budget, 6 by default); it feeds
    // nothing but that dump, so the other epochs skip the string-building entirely.
    col_desc.resize(static_cast<size_t>(est.numShared()));
    if (spectrum_diag_budget > 0 && nc.trace_estimability) {
        for (const std::string& sat : registered_clock_sats)
            col_desc[static_cast<size_t>(est.clockColumn(sat))] = "CLK|" + sat;
        for (const auto& pk : shared_phase_keys) {
            const auto p = StateKeys::parseSatPhaseBiasKey(pk);
            if (p) col_desc[static_cast<size_t>(est.phaseBiasColumn(p->satellite, p->signal))]
                       = "PB|" + p->satellite + "|" + p->signal;
        }
        for (const auto& kv : registered_code_keys)
            col_desc[static_cast<size_t>(est.codeBiasColumn(kv.first, kv.second))]
                = "CB|" + kv.first + "|" + kv.second;
        // Name the SH-VTEC columns (required, design §6.4): otherwise a missing SH
        // datum prints as an anonymous colNNN in the spectrum dump,
        // indistinguishable from a clock-datum fault.
        if (config_.estimateNetworkIonoSh() && sh_model) {
            for (const ShLayer& lay :
                 shLayers(config_.getGlobalVtecShConfig(), sh_model.get(),
                          setup.sh_model2.get()))
                for (const auto& c : lay.model->coeffs())
                    col_desc[static_cast<size_t>(
                        est.vtecCoeffColumn(c.n, c.m, c.trig, lay.layer))] =
                        fmt::format("{}|{}|{}|{}", lay.layer > 0 ? "SH2" : "SH",
                                    c.n, c.m, c.trig);
        }
        for (const auto& [sat, col] : ctx.carry.ccl.col)   // clock clones; empty off
            col_desc[static_cast<size_t>(col)] = "CLKC|" + sat;
        for (std::size_t j = 0; j < ctx.carry.shx.col.size(); ++j)   // shared history; empty off
            if (ctx.carry.shx.col[j] >= 0)
                col_desc[static_cast<size_t>(ctx.carry.shx.col[j])] = "HIST|" + std::to_string(j);
    }

    if (est.numShared() == 0) {
        clockAnchorOweSteps(ctx, events.slip.sat_clock_step);
        return networkSkipPassBEpoch(traces, se, n_skipped, prev_week, prev_tow,
                                     n_present, n_clock, /*trace_n_clock=*/0, /*trace_n_pb=*/0,
                                     /*trace_total_pins=*/0);
    }

    est.beginEpoch();
    return EpochAction::Proceed;
}

EpochAction Application::networkPassB_(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a,
                                       EpochAssembly& assembly) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    NetworkEstimator& est = run.engines.est;
    int n_clock = ep.columns.n_clock;
    int n_pb = ep.columns.n_pb;
    int n_present = ep.columns.n_present;
    std::vector<StationAssembly>& asm_res = assembly.asm_res;  // written
    std::vector<int>& est_index_of = assembly.est_index_of;  // written
    int& total_pins = assembly.total_pins;  // written
    double& sec_asm_ms_epoch = assembly.sec_asm_ms_epoch;  // written
    double& sec_asm_wall_ms = run.timing.asm_wall_ms;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    // ---- End of the bindings ----
    const bool sec_timers_on = ctx.knobs.sec_timers_on;
    auto& n_skipped = ctx.counters.n_skipped;
    auto& prev_tow = ctx.counters.prev_tow;
    auto& prev_week = ctx.counters.prev_week;

    // --- PASS B: per-station assembly, then serial scatter -------------
    // Split into a parallel produce phase (pure per-station compute into
    // pre-sized slots, no shared write) and a consume phase that adds each block
    // to the shared arrowhead serially, in deterministic station order.
    // networkStationRows, networkSplitStation and the pivot pin fold touch only
    // station i's own state and const queries on `est` (its column layout is
    // frozen after registration; the blocks enter `est` in the consume below, which under
    // network.parallel_station_normals first forms their normals in parallel, each in its own
    // slot), so the produced blocks and their add order are identical for any thread count.
    //
    // The assembly wall-clock timer (D0) brackets the parallel produce
    // (per-station row build) and the serial scatter (est.addStation): the
    // "assembly" section.
    std::chrono::steady_clock::time_point sec_asm_t0;
    double sec_asm_cpu0 = 0.0;
    if (sec_timers_on) {
        sec_asm_t0   = std::chrono::steady_clock::now();
        sec_asm_cpu0 = processCpuMs();
    }

    // The serial stages before the parallel produce.
    networkShDevCarryAge(run, ep);
    networkCouplingReinitHistory(run, ep);

    // The parallel produce: one station's block per OpenMP iteration, the station steps of
    // kStationBuildSteps (network/assembly/StationBuild.hpp).
    networkAssemblyProduce(run, ep, gim_, assembly);

    // The serial stages after the parallel produce.
    networkAssemblyTally(run, ep, assembly);
    networkPrefitFuseEpoch(run, ep, assembly);
    const bool epoch_ok = networkAssemblyConsume(run, ep, pass_a, assembly);
    networkSolveStationsTrack(run, ep, assembly, epoch_ok);
    networkEq34PinAudit(run, ep, assembly, epoch_ok);

    // Close the assembly wall-clock timer (D0; produce + scatter).  Accumulated even
    // when the epoch skips below, because the assembly work was still spent.
    if (sec_timers_on) {
        sec_asm_ms_epoch = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - sec_asm_t0).count();
        sec_asm_wall_ms += sec_asm_ms_epoch;
        run.timing.asm_cpu_ms += processCpuMs() - sec_asm_cpu0;
    }

    // The station side of "contributions as armed" (the rows and diagonal
    // entries of the stations the estimator took, per kind), and every assembled station's
    // tags checked against its rows.  Serial, trace class; the epoch tail adds the shared
    // folds and writes the table.
    networkContributionsStationDrain(ctx.contributions, asm_res, est_index_of,
                                     se.time.week, se.time.tow);

    if (!epoch_ok || est.numShared() == 0) {
        clockAnchorOweSteps(ctx, sat_clock_step);
        return networkSkipPassBEpoch(traces, se, n_skipped, prev_week, prev_tow,
                                     n_present, n_clock, n_clock, n_pb, total_pins);
    }

    return EpochAction::Proceed;
}

} // namespace GnssProcessor
