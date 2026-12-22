/**
 * @file ApplicationNetworkSetup.cpp
 * @brief @internal Setup phases of Application::runNetwork: Phase-0 input
 *        validation, Phases 2-4, the owned product sink, the S-basis contract
 *        and the closed-loop consumer, split out of ApplicationNetwork.cpp
 *        (decomposition step INC-5).  Outputs land in NetworkSetupResult,
 *        filled in place; its header states the address-stability contract.
 *        Each function returns 0 on success; on a fatal setup error it logs the
 *        error and returns 1, which runNetwork returns unchanged.  The include
 *        block is the source TU's, copied whole (the INC-1 precedent); its
 *        pruning was left to the INC-12 cleanup and has not been done, so it
 *        lists unused headers.
 */

/**
 * @file ApplicationNetwork.cpp
 * @brief Implementation of Application::runNetwork (minimum-constraint
 *        S-system PPP-RTK network producer).
 *
 * This block is a copy of the file header of ApplicationNetwork.cpp; that file
 * holds the current version.
 *
 * runNetwork has its own translation unit, like the other per-mode pipelines
 * (ApplicationBaseline.cpp, ApplicationRealtime.cpp).  The network producer is
 * a joint multi-station estimator: per-station local normals are reduced onto a
 * shared satellite-parameter block by an exact Schur complement, which estimates
 * the estimable satellite clock and satellite phase bias under an explicitly
 * declared minimum-constraint S-basis.  The products are emitted in IGS-SSR
 * convention for the companion PPP_RTK_User consumer.
 *
 * See docs/record/SPEC_sbasis_realization_contract.md §F7 and the approved design plan
 * for the full architecture and the staged build-out (W1..W8).
 *
 * ===========================================================================
 * The live epoch driver (W4-S2b)
 * ===========================================================================
 *
 * Each solution epoch runs the arrowhead estimator end to end:
 *
 *   PASS A (layout)  For each present station, PppModel::computeModels, then
 *       networkAdmitSharedStates pre-allocates the shared
 *       satellite states (per-satellite clock, per-(sat, signal) phase bias)
 *       behind the same usability gate the measurement build uses.  The datum
 *       (pivot) station is processed first, so its usable phase-signal set
 *       restricts the phase-bias columns to those backed by a pivot-receiver
 *       ambiguity pin.  The estimator's shared column layout is then registered:
 *       a clock for every satellite any station sees, and a phase bias for each
 *       signal in the pivot's set.
 *
 *   PASS B (assembly)  For each present station,
 *       networkStationRows produces an undifferenced
 *       H / innovation / R block (no receiver-side differencing,
 *       DifferencingMode::None).  Its columns are split: the satellite clock (−1)
 *       and phase-bias (+1) columns scatter into the shared border A_s; the three
 *       receiver-position columns are dropped (coordinates are held fixed); the
 *       rest form the station's private nuisance block A_r.  The pivot station
 *       also folds tight-prior pins on its own ambiguities.  These pins are the
 *       local half of the S-basis, so the emitted phase bias carries that
 *       pivot-receiver ambiguity lump (Odijk Eq. 4).
 *
 *   Solve  NetworkSbasis builds the shared minimum-constraint datum (one
 *       satellite-clock pin per constellation); the null-space rank gate checks
 *       that the reduced shared system has exactly that deficiency; then
 *       NetworkEstimator::solve produces the shared estimate.
 *       NetworkProductEmitter serializes it into an owned SsrCorrectionStore,
 *       never the process-wide singleton the user side reads, which keeps the
 *       closed loop isolated.
 *
 *   Between epochs (D2)  The shared posterior (value, variance) is carried
 *       forward as a diagonal prior on the next epoch's shared border (dense
 *       with network.shared_carry_full_cov), inflated by the per-parameter
 *       process noise over the epoch gap.
 *
 * Base scope (V1): estimable satellite clock and phase bias, coordinates and
 * orbits fixed, GPS and Galileo, per-band uncombined, float (no network AR).
 * Satellite code bias, atmosphere products, the real-time branch, the GLONASS
 * FCN bias and network QC were planned as later slices (W6/W7/Phase 2); some
 * have landed since, among them satellite code-bias estimation (Phase 3b below)
 * and the broadcast a-priori of the real-time service mode (brdc_rts).  Each
 * station's coordinates must be known (they are held fixed) and its observation
 * RINEX path must be set explicitly in the config: the PathResolver network gate
 * is deferred, so resolveData() serves only products and broadcast navigation.
 */

#include "app/Application.hpp"

#include "rinex/MultiRinexSync.hpp"
#include "products/ProductCache.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "network/emit/EmitRebase.hpp"   // emit-layer frame re-base
#include "products/NetworkProductIO.hpp"
#include "products/CombinedCorrectionSigma.hpp"   // combined-correction σ arithmetic (M4)
#include "products/NetworkStateSnapshot.hpp"   // atomic state snapshot and warm resume (RTB-7)
#include "products/LiveEphemerisStore.hpp"     // broadcast a-priori store for brdc_rts
#include "products/RinexNavParser.hpp"         // RINEX-nav → LiveEphemerisStore loader
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // producer-side network AR (Phase 2+): ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector (A1/A2)
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor (M2)
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "filter/StateKeySchema.hpp"
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation, StationAssembly, carry PODs (INC-2)
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers (INC-2)
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs (P1)
#include "network/diag/RunTraces.hpp" // trace-stream ownership, open logic, roster, FlagRate (INC-3)
#include "network/assembly/SignalRoster.hpp" // signalRosterPhaseFamilies (the phase-family intake)
#include "network/state/RunContext.hpp"    // ctx: knobs, Tier-1 carry state, service counters (INC-4)
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair (T0, Increment 2)
#include "slip/TurboEditResolver.hpp"   // MW+GF per-signal integer repair (Increment 2)
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap, parseIfPairResetKey (INC-2)
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // systemOfSat, letterOfSat, systemName, ObservableId, SignalId
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic (B5)
#include "realtime/RealTimeEngine.hpp"
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"

#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads: Eigen is pinned to one thread inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic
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
#include "network/driver/SetupResult.hpp"
#include "network/driver/SetupStages.hpp"   // the stages with a file of their own
#include "network/driver/EpochSchedule.hpp"   // networkEpochScheduleLine

// The run-end reports at the end of this file:
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include <spdlog/spdlog.h>
#include "network/driver/Run.hpp"
#include "network/state/RunContext.hpp"
#include "network/diag/RunTraces.hpp"

namespace GnssProcessor {

int Application::networkValidateInputs_() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();

    // --- Phase 0: validate inputs (explicit RINEX + fixed coordinates) ------
    // Every station needs an explicit observation RINEX path: the PathResolver
    // network gate (filling paths from the internal data tree by station name)
    // is deferred, because it would edit the resolve path shared with the other
    // modes in Application.cpp.  Coordinates are validated by
    // loadNetworkSection_ (every station needs a known position).
    for (const auto& s : nc.stations) {
        if (s.rinex_path.empty()) {
            log->error("Network: station '{}' has no observation rinex_path. V1 "
                       "requires an explicit network.stations[].rinex_path for "
                       "every station (PathResolver network auto-discovery is "
                       "deferred).", s.name);
            return 1;
        }
    }
    return 0;
}

// Names the filter options that set only the built-in user's layout.
int networkSetupUserLayoutNotes(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    // A network station has the layout of its own parameter set: the receiver clock, the wet
    // delay, one inter-system bias per constellation and the network's own optional columns
    // (network.estimate_tropo_gradients).  The single-receiver filter's optional columns set
    // only the consumer's layout: the consumer is configured by a copy of this configuration,
    // and the loader refuses a flag when no consumer runs
    // (GnssConfig::validateNetworkUserLayoutFlags_).
    {
        const auto consumerOnly = [&](bool on, const char* key, const char* network_key) {
            if (!on) return;
            log->info("Network: {} sets the closed-loop consumer's layout, not the stations'{}.",
                      key, network_key != nullptr
                               ? std::string(" (the stations' key is ") + network_key + ")"
                               : std::string());
        };
        consumerOnly(config_.estimateVelocity(), "estimation.estimate_velocity", nullptr);
        consumerOnly(config_.estimatePhaseClock(), "estimation.estimate_phase_clock", nullptr);
        consumerOnly(config_.estimateTropoGradients(), "estimation.estimate_tropo_gradients",
                     "network.estimate_tropo_gradients");
        consumerOnly(config_.enableImu(), "imu.enabled", nullptr);
        consumerOnly(config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl,
                     "estimation.state_ambiguity_basis nl_wl", nullptr);
        consumerOnly(config_.enableBetweenSatelliteSd(), "estimation.between_satellite_sd.enabled",
                     nullptr);
    }
    return 0;
}

// The threads of the per-station compute, of the seam and of the carry's algebra.
static int networkSetupParallelism(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    LogManager& log_manager_ = env.log_manager;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const std::vector<NetStation>& stations = setup.stations;

    // === Per-station compute parallelism ====================================
    // PASS A (geometry) and the produce half of PASS B (measurement assembly) are
    // embarrassingly parallel across stations: each owns an independent
    // parameter set / PppModel / row inputs, and the audited call trees touch
    // no shared mutable state (product stores are const after load; the
    // per-instance model caches are thread-private; the live SSR/ephemeris
    // singletons are mutex-guarded, and in post-processing they are empty except
    // for the LiveEphemerisStore that brdc_rts fills from the serial part of the
    // epoch loop).  The shared-estimator scatter (est.addStation) and everything
    // downstream of it stay serial, in deterministic station order, so the float
    // solution is bit-identical to a serial run for any thread count.  Parallelism
    // is used only above the configured station-count threshold
    // (network.parallel_min_stations): small networks run serially, with no
    // fork-join cost, and the internal 3-station fixture is unchanged.
    int hw_max_threads = 1;
#ifdef _OPENMP
    hw_max_threads = omp_get_max_threads();
#endif
    setup.n_sta_total = static_cast<int>(stations.size());
    const int n_sta_total = setup.n_sta_total;
    setup.parallel_on =
        nc.parallel_stations
        && n_sta_total > nc.parallel_min_stations
        && hw_max_threads > 1;
    const bool parallel_on = setup.parallel_on;
    setup.n_threads = parallel_on
        ? (nc.parallel_max_threads > 0
               ? std::min(nc.parallel_max_threads, hw_max_threads)
               : hw_max_threads)
        : 1;
    const int n_threads = setup.n_threads;
    // Deterministic-parallel post-solve seam (network.parallel_seam): the per-block
    // DD carry fold and the D5 innovation-gate readouts.  It rides on the per-station
    // parallel path (same thread budget, Eigen already pinned to one thread for the
    // epoch) and is byte-identical at any thread count: blocks are computed in parallel and accumulated/installed serially in
    // fixed block order.  With seam_threads == 1 the seam runs its original serial
    // path, so with the knob off the run is byte-for-byte the run without the seam.
    const bool seam_on      = parallel_on && nc.parallel_seam;
    setup.seam_threads = seam_on ? n_threads : 1;
    const int  seam_threads = setup.seam_threads;
    if (seam_on)
        log->info("Network: post-solve carry-fold/D5 seam PARALLEL across {} threads "
                  "(deterministic — byte-identical to the serial fold)", n_threads);
    // network.parallel_carry: thread the invariant carry's dense per-block algebra
    // (buildDdPriors W·Pᶻ·Wᵀ, foldReducedDdPriors, installPosterior) through Eigen's
    // own multi-threaded GEMM.  The seam parallelizes the carry only over its few
    // blocks; this un-pins Eigen so each block's O(K²–K³) matmul spreads across
    // cores.  Those stages then run serially over blocks (n_threads = 1), so Eigen
    // threading does not nest inside the seam's OpenMP.  The dense products are
    // reassociated, which drifts from the serial result at the ~1e-X ULP level; the
    // default (off) keeps Eigen pinned and the seam/serial path byte-identical.
    setup.carry_par = parallel_on && nc.parallel_carry;
    const bool carry_par = setup.carry_par;
    if (carry_par)
        log->info("Network: Invariant-carry dense algebra Eigen-THREADED across {} threads "
                  "(buildDdPriors / foldReducedDdPriors / installPosterior; serial≡parallel "
                  "byte-identity intentionally relaxed to ~1e-X — physically null)", n_threads);
#ifndef _OPENMP
    if (nc.parallel_stations && n_sta_total > nc.parallel_min_stations)
        log->warn("Network: parallel_stations requested but this build has no OpenMP "
                  "support; per-station compute will run serially.");
#endif
    if (parallel_on)
        log->info("Network: per-station compute PARALLEL — {} stations across {} threads "
                  "(shared-estimator scatter stays serial; solution is thread-count-invariant)",
                  n_sta_total, n_threads);
    else
        log->info("Network: per-station compute SERIAL ({} stations)", n_sta_total);

    // Prewarm every logger the per-station model path can touch.  getLogger()'s
    // first-touch create path mutates a shared std::map; fetching an existing logger
    // is lock-free and data-race-safe.  Creating each one now, single-threaded,
    // ensures that no insert races a concurrent fetch inside the parallel region,
    // the only shared-mutable hazard the thread-safety audit found in the
    // per-station call tree.
    //
    // The slip detectors' loggers ("mw_slip_detector", "if_slip_detector") are not
    // on this list: the detector constructors create them in this serial setup
    // phase above, before any parallel region runs, so the create race cannot
    // occur.  If detector construction moves out of the serial setup, add them
    // here.  (INC-7 re-audit)
    if (parallel_on) {
        for (const char* lname : {
                "ppp_model", "geometry", "antenna", "antenna_model", "corrections",
                "planetary_model", "ocean_tide", "ppp_utils", "ionosphere",
                "troposphere", "stochastic_model", "measurement_model",
                "state_manager", "state_initializer", "bssd_transform",
                "ambiguity_resolver", "main_log" })
            (void)log_manager_.getLogger(lname);
    }
    return 0;
}

// The built-in user: the held-out station's real-time engine, fed from the owned store.
int networkSetupClosedLoopUser(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const ClosedLoopConfig& cl = env.config.getNetworkConfig().closed_loop;
    const bool closed_loop_on = setup.closed_loop_on;
    MultiRinexSync& sync = *setup.sync;
    SsrCorrectionStore& network_store = setup.network_store;
    const SbasisContract& pending_contract = setup.pending_contract;

    // --- Closed-loop consumer (held-out station) ----------------------------
    // The held-out station runs the user-side PPP-RTK and AR pipeline through a
    // RealTimeEngine fed epoch by epoch from RINEX replay, with its SSR consumption
    // pointed at the owned network_store, never the singleton (with
    // closed_loop.consume_network_products off it runs on precise products only, as
    // a baseline).  Each epoch the producer emits into network_store and the consumer
    // then reads that epoch, which tests whether the project's own user engine
    // recovers integers from the producer's products on an independent station.
    setup.consumer_config = config_.deriveClosedLoopConsumerConfig();
    GnssConfig& consumer_config = setup.consumer_config;
    auto& consumer = setup.consumer;
    setup.cl_truth_arp = Eigen::Vector3d(cl.station.position_ecef.data());
    if (closed_loop_on) {
        // Reduce the configured (monument-referenced) truth into the ARP frame the
        // consumer estimates in, using the held-out station's own RINEX header.  A
        // zero eccentricity leaves the value bit-identical, so the current fixture
        // stations (CIT1, NRMG: 0/0/0) grade exactly as without the reduction.
        if (const RinexParser* cl_parser = sync.parserOf(cl.station.name)) {
            setup.cl_truth_hen = cl_parser->getAntennaDeltaHen();
            setup.cl_truth_arp = Coordinates::markerToArp(setup.cl_truth_arp, setup.cl_truth_hen);
            if (setup.cl_truth_hen.norm() > 1e-6)
                log->info("Network closed-loop: truth for '{}' reduced marker -> ARP via "
                          "ANTENNA: DELTA H/E/N ({:.4f}, {:.4f}, {:.4f}) m — the consumer state "
                          "is antenna-referenced, the configured coordinate is the monument; "
                          "grading them directly would bias up_m by the eccentricity.",
                          cl.station.name, setup.cl_truth_hen(0),
                          setup.cl_truth_hen(1), setup.cl_truth_hen(2));
        } else {
            log->warn("Network closed-loop: no parser for held-out station '{}' — truth used "
                      "as configured (no marker -> ARP eccentricity reduction).", cl.station.name);
        }
        // Point the consumer's RinexParser at the held-out station so its header
        // (antenna type, approximate position) seeds the consumer correctly; the
        // per-epoch observations themselves come from the synced roster in the epoch
        // loop.
        consumer_config.setObservationPath(cl.station.rinex_path);
        consumer = std::make_unique<RealTimeEngine>(consumer_config, log_manager_);
        if (!consumer->initialize()) {
            log->error("Network closed-loop: consumer engine initialize() failed; "
                       "disabling the harness for this run.");
            consumer.reset();
        } else {
            // Direct LAMBDA on the network-bias-corrected float must not also take the
            // MW WL, which is in the .BIA frame (see setArIgnoreMwWl).  wl_only AR keeps
            // the MW WL by definition.
            consumer->setArIgnoreMwWl(!consumer_config.getArWlOnly());
            // Arm the per-satellite readout (network.trace_consumer_sat) before the
            // product-routing branch below, so the instrument also exists on the
            // baseline arm (consume_network_products = false): a consumer that consumes
            // no products still has ambiguities, iono states and residuals, and the A/B
            // between the two arms is one of the comparisons this trace serves.
            consumer->setConsumerSatTrace(nc.trace_consumer_sat);
            // The wire's phase-datum declaration for the observe-mode integer search, as the
            // producer stamps it on the S line: the pending contract's when a product file is
            // requested (the contract is built only then), else the choice the contract builder
            // makes from the configuration.  The chain components of the phase biases follow
            // with each emitted epoch (networkEmitStore).
            if (consumer_config.arObserve()) {
                WireChainContext chain;
                chain.amb_datum = static_cast<int>(
                    pending_contract.present
                        ? pending_contract.decl.amb_datum
                        : (config_.networkPhaseDatumEq34()
                               ? SbasisDeclaration::AmbDatum::SingleReceiverChain
                               : SbasisDeclaration::AmbDatum::PivotReceiverZeroAmbiguity));
                consumer->setWireChainContext(chain);
            }
            const bool undiff = cl.consumer_undifferenced;
            if (undiff)
                log->info("Network closed-loop: UNDIFFERENCED user model — direct per-band "
                          "LAMBDA on the network-bias float (no BSSD, no WL/NL cascade); the "
                          "resolver forms the between-satellite difference internally. AR fires "
                          "once the 3D position σ converges below the FORCE-CAPPED gate "
                          "({:.2f} m; undiff NL LAMBDA is clamped to ≤0.20 m at load — "
                          "GnssConfigLoad applyNetworkConsumerCouplings). T2c: the per-epoch "
                          "'ar_gate' column of closed_loop_trace.csv attributes which gate "
                          "(sigma_gate/min_epochs/no_candidates/ratio_battery) zeroed AR.",
                          consumer_config.getArMaxPositionSigma());
            else if (!consumer_config.getArWlOnly())
                log->warn("Network closed-loop: BSSD consumer with ar_wl_only=false runs PURE "
                          "full NL LAMBDA on the float — EXPERIMENTAL and slow on the v1 product "
                          "(the WL-float-level position makes the NL search ill-conditioned).  "
                          "Prefer ar_wl_only=true, or consumer_undifferenced=true.");
            if (cl.consume_network_products) {
                // Consume the producer's own products (never the singleton).
                // consume_network_clock gates the clock overlay: false keeps precise
                // SP3/CLK and consumes only the network phase bias (the clean
                // integer-recovery test).
                consumer->setSsrStore(&network_store, cl.consume_network_clock, /*bias=*/true);
                // Strong (ionosphere-corrected) user model: consume the network's SH-VTEC
                // slant iono as a tight per-satellite BLUP prior (the producer fills the
                // store's slant-iono channel each epoch in the run loop).  Off by default:
                // the consumer floats its own iono (byte-identical).
                consumer->setConsumeNetworkIono(cl.consume_network_iono);
                log->info("Network closed-loop: consumer '{}' initialized — AR mode {}, "
                          "wl_only {} — reading the OWNED network store ({}{}).",
                          cl.station.name, consumer_config.getArMode(),
                          consumer_config.getArWlOnly() ? "on" : "off",
                          cl.consume_network_clock
                              ? "full: network clock + phase bias"
                              : "bias-only: precise clock + network phase bias",
                          cl.consume_network_iono ? " + SH-VTEC slant iono" : "");
            } else {
                log->info("Network closed-loop: consumer '{}' initialized — AR mode {}, "
                          "wl_only {} — BASELINE mode (precise products only, network "
                          "store NOT injected).",
                          cl.station.name, consumer_config.getArMode(),
                          consumer_config.getArWlOnly() ? "on" : "off");
            }
        }
    }
    return 0;
}

// The stages of the setup, in the order they run.  A stage that fails logs the error and returns 1, which ends the
// setup and the run.
static constexpr NetworkSetupStage kNetworkSetupStages[] = {
    networkSetupRoster,
    networkSetupUserAndApriori,
    networkSetupSync,
    networkSetupPhaseFamilyIntake,
    networkSetupLoadAndSync,
    networkSetupAdmitSystems,
    networkSetupWindow,
    networkSetupSatHealth,
    networkSetupAprioriProducts,
    networkSetupBroadcastClock,
    networkSetupIonoAndCodeBias,
    networkSetupUserLayoutNotes,
    networkSetupStations,
    networkSetupPhaseFamiliesAsArmed,
    networkSetupStationRosterTrace,
    networkSetupParallelism,
    networkSetupEmitter,
    networkSetupProductFile,
    networkSetupClosedLoopUser,
};

int Application::networkSetup_(NetworkSetupResult& setup) {
    auto log = log_manager_.getLogger("main_log");

    if (!product_parser_) {
        product_parser_ = std::make_unique<ProductParser>(config_, log_manager_);
    }

    const NetworkSetupEnv env{ config_, log_manager_, *product_parser_, log_dir_, gim_, log };
    for (const NetworkSetupStage stage : kNetworkSetupStages)
        if (const int rc = stage(env, setup); rc != 0) return rc;
    return 0;
}

} // namespace GnssProcessor
