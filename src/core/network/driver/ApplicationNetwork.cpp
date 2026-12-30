/**
 * @file ApplicationNetwork.cpp
 * @brief Implementation of Application::runNetwork (minimum-constraint
 *        S-system PPP-RTK network producer).
 *
 * A joint multi-station estimator: per-station local normals are reduced onto a
 * shared satellite-parameter block by an exact Schur complement, which estimates
 * the estimable satellite clock and phase bias under an explicitly declared
 * minimum-constraint S-basis.  The products are emitted in IGS-SSR convention for
 * the companion PPP_RTK_User consumer.  The other modes' translation units,
 * ApplicationBaseline.cpp and ApplicationRealtime.cpp, are in src/core/app.
 *
 * runNetwork is a thin orchestrator: the epoch loop is glue around calls into
 * single-concern seams.  New network code goes in the matching seam, not here:
 *   Setup / run end     network/driver/SetupStages.hpp (the stages, their files) · network/runend/Teardown (walks
 *                       the run-end table of network/runend/RunEnd)
 *   Setup builders      one per concern, in that concern's file, called in order from
 *                       runNetwork
 *   Assembly (PASS A/B) network/driver/ApplicationNetworkAssembly.cpp
 *   Datum / solve       network/solve/Sbasis · ChainDatum · PhaseDatum · SolveGlue ·
 *                       network/carry/InstallCarry · DdPriorBuild · network/ar/ProducerAr
 *   Per-epoch QC        network/qc/Raim · ClockQc · Relevel · network/slip/SlipQc ·
 *                       network/carry/Coupling
 *   Emit / store        network/emit/SolPrep · EmitStore
 *   Diag / stash        network/diag/IonoDiag · DdFrac · ShDevVtec · ShHealth · Leveling ·
 *                       StashStatus
 *   Context / logging   network/state/RunContext · network/diag/RunTraces
 *   Run-loop types      network/driver/RunTypes · WlRunTypes
 *
 * Each solution epoch runs the arrowhead estimator end to end:
 *
 *   PASS A (layout)  Per station, PppModel::computeModels, then
 *       networkAdmitSharedStates pre-allocates the shared
 *       satellite states (per-satellite clock, per-(sat, signal) phase bias)
 *       behind the same usability gate the measurement build uses.  In the default
 *       pin datum the datum (pivot) station goes first, so its usable phase-signal
 *       set restricts the phase-bias columns to those backed by a pivot-receiver
 *       ambiguity pin.  The shared column layout is then registered: a clock for
 *       every satellite at least two stations see, and a phase bias for each signal in the
 *       pivot's set.
 *
 *   PASS B (assembly)  networkStationRows produces each station's undifferenced rows: the
 *       innovation, the variance and the Jacobian entries of each row (no dense H).  Their
 *       columns split three ways: satellite clock (−1) and phase bias (+1) scatter into the
 *       shared border A_s; the three receiver-position columns are dropped (coordinates are
 *       fixed) or, under network.station_position_prior, become east, north and up offsets in
 *       A_r; the rest form the station's private nuisance block A_r.  In the pin datum the pivot
 *       also folds tight-prior pins on its own ambiguities.  These pins are the
 *       local half of the S-basis, so the emitted phase bias carries that
 *       pivot-receiver ambiguity lump (Odijk Eq. 4).
 *
 *   Solve  NetworkSbasis builds the shared minimum-constraint datum (in the pin
 *       datum, one satellite-clock pin per constellation); the null-space rank gate checks
 *       that the reduced shared system has exactly that deficiency; then
 *       NetworkEstimator::solve produces the shared estimate.
 *       NetworkProductEmitter serializes it into an owned SsrCorrectionStore, not
 *       the process-wide singleton the user side reads, which keeps the closed
 *       loop isolated.
 *
 *   Between epochs  the shared posterior (value, variance) carries forward as a
 *       diagonal prior on the next epoch's shared border, inflated by the
 *       per-parameter process noise over the gap.  With
 *       network.shared_carry_full_cov the carried prior is dense instead.
 *
 * Base scope: estimable satellite clock and phase bias, station coordinates and
 * orbits fixed, GPS and Galileo, per-band uncombined, float product.  Optional:
 * satellite code bias (network.estimate_sat_code_bias), post-fit network QC (RAIM,
 * satellite-clock QC), a streaming epoch source (network.streaming.enable) and a
 * producer-side AR (network.ambiguity_resolution) that is log-only unless its
 * fixed-cycle fold is set to emit.  The stations' slant ionosphere and wet delays reach the product file only under
 * network.emit_link_iono and network.emit_zwd.  The GLONASS FCN bias is not produced: GLONASS is admitted code-only
 * (network.estimate_glonass), with no FDMA phase bias.  Every station's coordinates must be known and its observation
 * RINEX path must be set explicitly in the config: the PathResolver network gate is
 * deferred, so resolveData() here serves only products and broadcast navigation.
 */

#include "app/Application.hpp"
#include "network/driver/ProcessTime.hpp"   // processCpuMs (the run's timing)
#include "network/driver/Run.hpp"     // NetworkRun, networkEngineSpec
#include "network/carry/PhaseBiasQClass.hpp"   // networkPhaseBiasQClassArm
#include "network/solve/ClockAnchorQClass.hpp"  // networkClockAnchorQClassArm
#include "network/carry/ZwdBirthPrior.hpp"      // networkZwdBirthPriorArm
#include "network/driver/TimeWindows.hpp"   // networkTimeWindowsLog (the run-start table of time windows)
#include "network/driver/Pace.hpp"          // the shared clock of a live rehearsal (network.pace.*)
#include "network/emit/FastProduct.hpp"     // networkFastProductArm

#include "rinex/MultiRinexSync.hpp"
#include "products/ProductCache.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "network/emit/EmitRebase.hpp"   // emit-layer frame re-base
#include "network/emit/ClockEmitRebase.hpp" // clock emission re-base + per-sat step marks
#include "products/NetworkProductIO.hpp"
#include "products/CombinedCorrectionSigma.hpp"   // combined-correction σ arithmetic
#include "products/NetworkStateSnapshot.hpp"   // atomic state snapshot + warm resume
#include "products/LiveEphemerisStore.hpp"     // broadcast a-priori store for brdc_rts
#include "products/RinexNavParser.hpp"         // RINEX-nav → LiveEphemerisStore loader
#include "network/solve/Estimator.hpp"
#include "network/solve/ClockLevel.hpp"         // satellite-clock level monitor and restore raise
#include "filter/IlsCore.hpp"                 // producer-side network AR (Phase 2+): ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/solve/PivotElection.hpp"   // the coverage predictor of the clock pivot election
#include "network/carry/CarryVce.hpp"        // LS-VCE variance-component monitor for carry rows
#include "network/qc/PriorResidual.hpp"   // prior-residual census
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "filter/StateKeySchema.hpp"
#include "common/GnssIdentity.hpp"         // systemOfSat, letterOfSat, rinexLetter, systemName
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation, StationAssembly, carry PODs
#include "network/driver/WlRunTypes.hpp" // RAII and section-timer types
#include "network/driver/RunGroups.hpp"  // the driver-owned run groups: engines, emit engines, timing, closed-loop tally
#include "network/qc/RobustStats.hpp"   // median / MAD helpers for robust attribution
#include "network/solve/PhaseDatum.hpp"    // census, anchor election, drop-and-heal
#include "network/diag/AmbStateTrace.hpp" // per-arc carry-state trace: drain and erase capture
#include "network/ar/AmbFloat.hpp"      // floored birth prior and bounded drop
#include "network/solve/HandoverStransform.hpp" // kStsExactTolM (the declaration step test)
#include "network/solve/ChainDatum.hpp"    // eq34 single-receiver-chain datum
#include "network/solve/AnchorHygiene.hpp" // eq34 reattach hygiene: anchor-host eligibility + pin bridge
#include "network/assembly/SignalIntegrity.hpp" // flicker/gap: band-state classifier + unvetted phase demotion
#include "network/assembly/MeasurementAdmission.hpp" // product-referenced admission: the corrupt-channel screen
#include "network/qc/GrossLos.hpp"    // gross line-of-sight screen
#include "network/qc/Raim.hpp"        // post-fit network RAIM
#include "network/qc/ClockQc.hpp"     // post-solve satellite-clock QC
#include "network/diag/FrameDiag.hpp"   // frame-guard trigger instrumentation
#include "network/diag/LiveRecord.hpp"  // networkLiveRecordOpen: the live monitor's record
#include "network/diag/StationBlock.hpp"  // per-station local-block audit, measure-only
#include "network/qc/RhsAttrib.hpp"   // reduced-RHS class attribution (era-2 injector probe)
#include "network/qc/Mdb.hpp"               // Baarda reliability numbers / MDB
#include "network/qc/RedundancyCensus.hpp"  // redundancy / testability census
#include "network/qc/PrefitCensus.hpp"      // prefit census / fuse / birth check / topology
#include "network/solve/DatumGraph.hpp"        // structural S-basis dimension census
#include "network/emit/SolPrep.hpp"    // emit-side solution prep and discontinuity signalling
#include "network/emit/EmitStore.hpp"    // emit, store, product write and closed loop
#include "network/runend/Teardown.hpp"
#include "network/diag/PhaseVisibleDiag.hpp"  // phase-visible consistency instrument
#include "network/emit/PbHoldClone.hpp"       // the smoothed hold's clock clones
#include "network/state/CarryDisposition.hpp"  // the decided-once fold disposition
#include "network/ar/ProducerAr.hpp" // log-only producer AR and NEQ export
#include "network/ar/FixedCycles.hpp" // the fixed-cycle fold and its ledger of fixed cycles: a detached held solve only the emission reads
#include "network/carry/Inject.hpp"
#include "network/assembly/CanonicalPairAdmission.hpp" // canonical-pair admission seam
#include "network/assembly/SignalRoster.hpp"  // signal roster and arc-ledger observatory
#include "network/assembly/SecondPhaseScope.hpp"  // second phase channel, epoch tail
#include "network/assembly/ChannelAll.hpp"      // all-channel census
#include "network/emit/LedgerEmit.hpp"  // emitter read against the ledger, declared roster
#include "network/carry/InstallCarry.hpp" // installPosterior, the fold telemetry and the innovation-flag drain
#include "network/carry/DdPriorBuild.hpp" // networkBuildCarryDdPriors
#include "network/solve/SolveGlue.hpp" // datum, solve and within-epoch RAIM
#include "network/diag/IonoDiag.hpp"    // iono / ZWD / anchor-info viz traces
#include "network/diag/DdFrac.hpp"    // cross-station DD fractional-residual trace
#include "network/ar/SdEwlAr.hpp"   // SD EWL Route-B integer decision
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

#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads (Eigen runs single-threaded inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic)
#include <fmt/format.h>

#ifdef _OPENMP
#include <omp.h>               // per-station PASS A/B parallelism (gated on station count); pragmas degrade to no-ops when the toolchain lacks /openmp
#endif

#include <algorithm>
#include <cmath>
#include <chrono>
#include <thread>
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
#include "network/qc/CongruenceSetup.hpp"
#include "network/slip/OraclePinSetup.hpp"
#include "network/ar/RingFix.hpp"           // networkRingFixArm
#include "network/solve/FastEngine.hpp"     // networkFastEngineArm
#include "network/qc/StationReturn.hpp"     // networkStationUsersArm
#include "network/slip/StationMoveField.hpp"  // networkStationMoveFieldArm
#include "config/NetworkConfigTypes.hpp"

namespace GnssProcessor {

int Application::runNetwork() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();

    // Consumer-only replay: an already-written product file replaces the
    // producer entirely.  The branch comes before input validation and setup, so
    // none of the producer machinery (roster, station build, emitter, snapshot
    // fingerprint) is touched and a replay run cannot perturb a producer artifact.
    // With network.closed_loop.live the same user runs live, on the receiver
    // stream and the product file as the producer writes it.
    if (!nc.closed_loop.replay_products_path.empty())
        return nc.closed_loop.live ? runClosedLoopLive() : runConsumerReplay();

    log->info("PPP-RTK Network producer (V1): {} stations, clock datum station '{}'{}",
              nc.stations.size(), nc.clock_datum_station,
              nc.clock_datum_satellite.empty()
                  ? std::string{}
                  : (" + datum sat '" + nc.clock_datum_satellite + "'"));

    // --- Phase 0: input validation (in ApplicationNetworkSetup.cpp) ------------
    if (const int rc = networkValidateInputs_(); rc != 0) return rc;

    // --- Phase 1: resolve products + broadcast nav --------------------------
    // Station RINEX is explicit, so resolveData() here only fills product /
    // navigation paths (orbits + clocks needed for per-station geometry).  A
    // failure is non-fatal: the product-cache load below surfaces a precise
    // "no orbits" diagnostic if products are genuinely missing.
    if (!resolveData()) {
        log->warn("Network: resolveData() failed; relying on explicit product / "
                  "navigation paths in the config (product-cache load will report "
                  "if orbits are missing).");
    }

    // --- Phases 2-4, sinks, contract and consumer (the stages of ApplicationNetworkSetup.cpp)
    // `setup` stays at one address for the whole run: MultiRinexSync references
    // setup.roster, and the closed-loop engine holds &setup.network_store plus a
    // GnssConfig& to setup.consumer_config (see SetupResult.hpp).
    NetworkSetupResult setup;
    if (const int rc = networkSetup_(setup); rc != 0) return rc;
    // Local names for the setup outputs this function uses.
    MultiRinexSync& sync = *setup.sync;
    const auto& synced = sync.getSyncedEpochs();
    const bool closed_loop_on = setup.closed_loop_on;
    auto& sh_model = setup.sh_model;
    const GlobalVtecShConfig& shc = config_.getGlobalVtecShConfig();
    const bool parallel_on = setup.parallel_on;
    auto& consumer = setup.consumer;


    // ------------------------------------------------------------------
    // The network run context.  ctx.knobs holds the const config snapshots
    // (NetworkKnobs::snapshot); ctx.carry holds the cross-epoch run state;
    // ctx.counters holds the service counters and anchors.
    NetworkRunContext ctx(config_, nc, setup.window_t0_s);
    // The station names the entity tables convert name keys through.
    {
        net::StationNames& roster = ctx.entities.names;   // written
        std::vector<std::string> names;
        for (const auto& st : setup.stations) names.push_back(st.name);
        roster.assign(std::move(names));
    }
    // The marker -> ARP census of networkSetup_, into the counters the run end reads.
    networkMarkerArpCensusCopy(ctx, config_, setup);

    // --- Trace ----------------------------------------------------------------
    // Stream and path ownership and the startup open logic live in
    // network/diag/RunTraces; each stream's documentation (column semantics,
    // arming toggle, rotation policy) is on its member in that header.  The
    // per-epoch writers live in the seams, which receive `traces`.
    NetworkRunTraces traces(log_dir_);
    // The run (network/driver/Run.hpp): the references every epoch reads
    // and the engines and groups the run owns, each built here in place from the engines'
    // constructor arguments (networkEngineSpec, a pure function of the configuration and
    // the knobs).  The builders below configure the owned engines through references.
    const NetworkEngineSpec engine_spec = networkEngineSpec(config_, nc, ctx);
    NetworkRun run(ctx, config_, nc, log, traces, setup, log_dir_, engine_spec);
    // Setup builders: each in its concern's file, filling the run member
    // its name says, called in this order.  The two simulation oracles throw on a bad
    // fixture before any trace file opens; the wavelength provider follows openAll,
    // which opens one of its consumers.  The table of time windows goes to the text log only.
    networkTimeWindowsLog(run);
    networkSlipQcConfigure(run);
    networkSlipOracleArm(run, log_manager_);
    networkOraclePinArm(run, log_manager_);
    networkRingFixArm(run);
    networkFastEngineArm(run);   // the fast process's run state; null in a run that solves the network
    networkFastProductArm(run);  // the product it writes (network.fast_engine.slow_product)
    networkPhaseBiasQClassArm(run);   // the phase-bias q classes' blocks (network.sat_phase_bias_q_classes)
    networkClockAnchorQClassArm(run);   // the clock anchor's rate classes' blocks (network.clock_anchor_q_classes)
    networkZwdBirthPriorArm(run, log_manager_);   // the stations' wet-delay climatology (network.zwd_birth_prior_sigma_m, zwd_climatology_alarm_m)
    traces.openAll(config_, nc, shc, sh_model.get(), closed_loop_on && consumer, log);
    networkLiveRecordOpen(run);   // the live monitor's record and its header (needs the roster)
    networkSlipQcArmWavelengthProvider(run, log_manager_);
    // The arms of the carry-VCE apply step, the prior-residual corroborator, the
    // block-Baarda and congruence censuses, and the pivot coverage predictor.
    networkCarryVceApplyArm(run);
    networkPriorResidualArm(run);
    networkBlockBaardaArm(run);
    networkCongruenceArm(run);
    networkPivotCoverageArm(run, log_manager_);

    networkRunManifestStartup(run, config_path_);

    // Eigen runs single-threaded for the duration of the (parallelized) epoch loop.
    // _OPENMP is defined project-wide, so Eigen threads its own dense kernels; nesting
    // those inside the per-station OpenMP region would oversubscribe threads and make the
    // reduction order of the per-station matrix products non-deterministic.
    // Single-threaded Eigen inside each station thread is thread-safe (separate
    // matrices) and deterministic.  The setting is restored after the loop, and it is
    // changed only when parallelism is active, so the serial path (and the small-network
    // case) is byte-identical.
    const int eigen_threads_saved = Eigen::nbThreads();
    if (parallel_on) Eigen::setNbThreads(1);

    // [TIMING] Wall clock from here to the run end: the estimator's configuration, the warm resume, the code-bias
    // census and the epoch loop (startup is excluded: product cache load and per-station RINEX parse).  It is the
    // scaling metric, the compute that grows with the station count; the run end divides it by the processed
    // epochs (n_loop_epochs).  The run's timing record
    // (network/driver/RunGroups.hpp) also holds the assembly wall, the profiled-epoch
    // count and the sub-block totals; the run end reports all of them.
    NetworkRunTiming& timing = run.timing;
    timing.loop_begin = std::chrono::steady_clock::now();
    timing.loop_begin_cpu_ms = processCpuMs();

    networkEstimatorConfigure(run, engine_spec);

    networkSectionTimersArm(run);
    networkRunArm(run, log_manager_);
    networkStationMoveFieldArm(run);   // whether the network is dense enough for network.station_open_move_field; a line
    networkStationUsersArm(run, log_manager_);   // the station verdict's station-users; inert unless the return is armed

    networkCbAdmissionCensus(run);

    // === One synced epoch through the full producer =========================
    // Application::networkProcessEpoch_ (ApplicationNetworkEpoch.cpp)
    // runs one synced epoch over the run built above; the epoch source below calls it.

    // === Epoch source =======================================================
    // Batch (default): iterates the pre-built synced vector.  Streaming
    // (network.streaming.enable): per-station live lanes → wait-budget aligner →
    // bounded epoch queue, popped here on the solve thread.  Only the iteration differs:
    // same per-epoch body, same order, same teardown.
    if (ctx.knobs.streaming_on) {
        auto frontend = std::make_unique<NetworkStreamFrontEnd>(config_, log_manager_);
        if (!frontend->start()) {
            if (parallel_on) Eigen::setNbThreads(eigen_threads_saved);
            log->error("Network (RTF-3): streaming front-end failed to start — no "
                       "epoch source.  Aborting the run (the batch path is not a "
                       "fallback here: an armed streaming run silently degrading to "
                       "stale files would be the quiet-failure mode).");
            return 1;
        }
        SyncedEpoch se_live;
        while (frontend->next(se_live)) {
            if (networkProcessEpoch_(run, se_live) == LoopSignal::Stop) break;
        }
        frontend->stop();
        frontend->logRunEndSummary(log);
    } else {
        // A live rehearsal (network.pace.*) waits for the shared clock before each epoch; off, nothing is read.
        // The run's own first epoch: the first synced epoch plus the start offset (a producer restarted in the window).
        const double run_start_s = synced.empty() ? 0.0
            : TimeUtils::continuousGpsSeconds(synced.front().time) + config_.networkStartOffsetHours() * 3600.0;
        NetworkPace pace = networkPaceOf(config_.getNetworkConfig().pace.get(), run_start_s);
        const auto sleep = [](double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); };
        for (const auto& se : synced) {
            const double epoch_s = TimeUtils::continuousGpsSeconds(se.time);
            networkPaceBefore(pace, epoch_s, paceWallNow, sleep);
            if (networkProcessEpoch_(run, se) == LoopSignal::Stop) break;
            if (pace.clock.armed()) networkPaceAfter(pace, epoch_s, paceWallNow());
        }
        if (pace.clock.armed()) log->info("{}", networkPaceRunEndLine(pace));
    }

    if (parallel_on) Eigen::setNbThreads(eigen_threads_saved);  // restore Eigen's own threading

    // The run end reads the run's groups through one const bundle.
    return networkTeardown(ctx, config_, log, traces, setup,
                           NetworkRunEndInputs{ run.engines, run.emit, run.timing, run.closed_loop });
}

} // namespace GnssProcessor
