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

// The owned correction store's emitter and its marks.
int networkSetupEmitter(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    // --- Owned product sink (closed-loop isolation) -------------------------
    SsrCorrectionStore& network_store = setup.network_store;
    // The clock-disc toggle makes the emitter maintain and stamp the per-satellite clock
    // discontinuity counter (A2).  The phase-bias disc threshold is the emitter's own
    // default constant, the single source of truth shared with the serialized contract's
    // disc_threshold_m (R9).  The staleness horizon (product-time seconds; 0 = off) turns
    // a key that returns after a longer gap into a first sighting, so no disc counter is
    // bumped against an hours-stale baseline (RTA-11).  Every construction parameter also
    // travels in the serialized contract (pending_contract below).
    setup.emitter.emplace(NetworkProductEmitter::kDefaultDiscThresholdM,
                          config_.networkEmitClockDisc(),
                          config_.networkEmitterStalenessHorizonS(),
                          config_.networkCodeBiasDiscJumpTest(),
                          config_.networkClockDiscOnSetChange(),
                          config_.networkDiscThresholdFracCycles(),
                          nc.disc_mark_scope == "channel",   // per-channel mark scope
                          config_.networkDiscPhaseVisible() ? kPhaseVisibleMinSats : 0);  // discpv=
    NetworkProductEmitter& emitter = *setup.emitter;
    emitter.setDatumMarkClockScope(nc.datum_change_mark_scope == "clock");   // card DHH, dmscope=
    emitter.setCodeDiscSkipSetChange(config_.networkCodeDiscSkipSetChange());  // cbsetskip=
    if (nc.emit_wander_term) {
        emitter.armWanderTerm();
        log->warn("Network: WANDER TERM on the wire (network.emit_wander_term): each C record carries wnd=, the rms of "
                  "the satellite's 30 s level step (clock less the ionosphere-free combination of the phase biases of "
                  "GPS L1C/L2W, Galileo L1C or L1X with L5Q or L5X) over the trailing {:g} minutes, the "
                  "constellation's median taken out, from {} steps; computed after the emission, the solve unchanged.",
                  kWanderWindowS / 60.0, kWanderMinSteps);
        if (nc.product_output_path.empty())
            log->warn("Network: network.emit_wander_term is set but network.product_output_path is empty: the token "
                      "reaches only the in-process store.");
    }
    if (nc.emit_brdc_records) {
        if (!setup.brdc_apriori)
            log->warn("Network: network.emit_brdc_records is set, but the a priori is not the native broadcast clock "
                      "(network.apriori_source sp3_brdc_clock): there is no stamped record to write; the key is "
                      "inert.");
        else if (nc.product_output_path.empty())
            log->warn("Network: network.emit_brdc_records is set but network.product_output_path is empty: no "
                      "product file, no A record.");
        else
            log->warn("Network: STAMPED BROADCAST RECORDS on the wire (network.emit_brdc_records): each record a C "
                      "record is stamped with is written as an A record before the first epoch that stamps it, the "
                      "epoch's records again after each periodic contract re-broadcast (every {:g} s of product "
                      "time{}), and all of them at the first emitted epoch; the solve unchanged.",
                      config_.networkContractRebroadcastS(),
                      config_.networkContractRebroadcastS() > 0.0 ? "" : ": none, network.contract_rebroadcast_s is "
                                                                         "0, so a user joining late waits for the next "
                                                                         "new record");
    }
    if (!nc.disc_step_class_pairs.empty()) {
        emitter.setStepClassTest(nc.disc_step_class_pairs, nc.disc_step_class_tol_cyc);
        std::string fams;
        for (const auto& f : nc.disc_step_class_pairs) fams += (fams.empty() ? "" : ", ") + f;
        log->warn("Network: STEP-CLASS DECLARATION on {} (tolerance {:.3f} cycle): a whole or fraction "
                  "step of a family's level declares its signals on the phase channel in place of the "
                  "value test; quiet and ionosphere-like steps declare nothing; every satellite signal the "
                  "chain releases is declared at its release epoch.", fams,
                  nc.disc_step_class_tol_cyc);
    }
    // The phase-family members' declarations follow their identities' (network.phase_families).
    {
        std::map<std::pair<char, std::string>, std::string> members;
        for (const PhaseFamilyRow& r : signalRosterPhaseFamilies(config_)) {
            members[{rinexLetter(r.member.sys), r.member.obsCode(ObsType::Phase)}] = r.identity.obsCode(ObsType::Phase);
            // The codes-shared form: a member's code-bias record follows its identity's too.
            if (nc.phase_family_codes)
                members[{rinexLetter(r.member.sys), r.member.obsCode(ObsType::Code)}] = r.identity.obsCode(ObsType::Code);
        }
        if (!members.empty()) emitter.setPhaseFamilyMembers(std::move(members));
    }
    if (nc.ring_fix.enable && nc.ring_fix.unsettled_steps) {
        emitter.setUnsettledSteps(nc.ring_fix.pairs);
        std::string fams;
        for (const auto& f : nc.ring_fix.pairs) fams += (fams.empty() ? "" : ", ") + f;
        log->warn("Network (ring fix): UNSETTLED STEPS on {}: while a held family's two signals are not both flagged "
                  "settled, both step their phase counters at every emission, and once more when both become "
                  "flagged.", fams);
        // A deciding cascade's third signal is a held family of one: it steps until settled, then only by the other
        // rules (in the log mode it is never held, so it stays a signal of no held family).
        if (!nc.ring_fix.cascade.empty() && !nc.ring_fix.cascade_log) {
            emitter.setUnsettledThirdSignals(nc.ring_fix.cascade);
            std::string th;
            for (const auto& c : nc.ring_fix.cascade) th += (th.empty() ? "" : ", ") + c;
            log->warn("Network (ring fix): UNSETTLED STEPS OF THE CASCADES' THIRD SIGNALS ({}): each a family of one, "
                      "stepping while not flagged settled and once more when its flag rises.", th);
        }
        if (nc.ring_fix.unsettled_steps_unheld) {
            emitter.setUnsettledStepsUnheld(true);
            log->warn("Network (ring fix): UNSETTLED STEPS OF THE SIGNALS OF NO HELD FAMILY: a phase signal that belongs "
                      "to none of {} is never settled, so its phase counter steps at every emission.", fams);
        }
        if (nc.ring_fix.continuity_guard_cyc > 0.0) {
            emitter.setContinuityGuard(nc.ring_fix.continuity_guard_cyc, nc.ring_fix.continuity_guard_hold,
                                       nc.ring_fix.continuity_guard_min_run);
            log->warn("Network (ring fix): CONTINUITY GUARD on {}: a satellite whose level moves more than {:.3f} "
                      "narrow-lane cycle while both its flags stay up and neither counter steps (after {} emissions "
                      "of the run) has both flags lowered for {} emissions; the unsettled steps step its counters.",
                      fams, nc.ring_fix.continuity_guard_cyc, nc.ring_fix.continuity_guard_min_run,
                      nc.ring_fix.continuity_guard_hold);
        }
    }
    return 0;
}

// The product file and the S-basis contract its head states.
int networkSetupProductFile(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::filesystem::path& log_dir_ = env.log_dir;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const bool brdc_rts = setup.brdc_rts;

    // --- Optional on-disk product serialization -----------------------------
    // A reusable per-epoch dump of the emitted solution (the same pre-emit
    // NetworkSolutionEpoch the in-memory closed loop consumes, plus this epoch's
    // datum-change flag).  Consumer-side experiments, such as the consumer AR-frame
    // work, can replay the products without re-running the multi-station network:
    // NetworkProductReader::replay reproduces this store byte-for-byte
    // (discontinuity counters included).
    auto& product_writer = setup.product_writer;
    auto& prod_path = setup.prod_path;
    // The writer is opened at the first emit, not here, so that the realized
    // per-constellation clock pivots (auto-picked, unknown until the first solve) are
    // stamped into the v2 header, not only the config intent.  pending_contract holds
    // everything known up front; the realized pivots merge in at the first emit, and
    // contract_pending gates that one-shot construction.  (B6, P1-1)
    auto& pending_contract = setup.pending_contract;
    auto& contract_pending = setup.contract_pending;
    if (!nc.product_output_path.empty()) {
        // A relative path lands under the network trace dir, alongside
        // network_solution.csv etc.; an absolute path is used verbatim.
        prod_path = nc.product_output_path;
        if (prod_path.is_relative()) prod_path = log_dir_ / prod_path;
        // The S-basis contract is part of the wire and is always stamped.  A replay of a
        // wire without it rebuilds the default emitter (no clock-discontinuity channel,
        // the flat default phase-bias threshold) and misses every declared clock
        // re-reference, so the declaration cannot depend on an output option.  The
        // records are the same byte for byte as a contract-less writer's; only the
        // header gains the S line.
        {
            // Stamp the S-basis contract into a v2 header (B6).  The declaration semantics
            // are the A3-corrected per-constellation satellite-clock-pin basis.
            pending_contract.decl.reference_receiver_id = nc.clock_datum_station;
            pending_contract.decl.emit_code_bias        = config_.estimateNetworkSatCodeBias();
            // Self-describe the phase-bias gauge in the on-disk contract (T3b).  Under
            // phase_datum_eq34 the emitted bias references a single-receiver chain,
            // not a pivot receiver.  The per-solve decl in SolveGlue.cpp
            // makes the same choice, but that object feeds only buildSharedDatum: the
            // serialized declaration is this one.  Without this branch the product would declare
            // amb_datum = 0 (PivotReceiverZeroAmbiguity), the legacy single-pivot datum it
            // does not use, and an eq34 wire would contradict itself by also carrying pdr=
            // (stamped only under eq34) two fields later.  A consumer trusting field 5 would
            // build its between-satellite reference on the wrong frame; the enumerator
            // exists so that such a consumer can refuse on "amb_datum differs".  Older eq34
            // wires, written before the eq34 branch, carry that contradiction.  The branch
            // mirrors the isb_datum self-description that follows; with the knob off the
            // default stays (byte-identical).
            if (config_.networkPhaseDatumEq34())
                pending_contract.decl.amb_datum =
                    SbasisDeclaration::AmbDatum::SingleReceiverChain;
            if (config_.networkClockDatumBroadcastAnchored()) {
                // Broadcast-anchored clock datum (brdc_rts): declare the per-satellite
                // broadcast-anchor basis and leave clock_pivot_sat empty (no pivot; a
                // config pin is ignored, warned at load).  The anchor sigma is part of
                // the realized gauge, so record it in the declaration.
                pending_contract.decl.isb_datum =
                    SbasisDeclaration::IsbDatum::BroadcastAnchoredPerSatellite;
                pending_contract.decl.broadcast_anchor_sigma_m =
                    config_.resolveNetworkAprioriClockAnchorSigmaM();
            } else if (config_.networkClockDatumSumToZero()) {
                // Anchor-free clock datum: declare the sum-to-zero basis and leave
                // clock_pivot_sat empty (there is no pivot; a config pin is ignored).
                // The getter is read directly: the run-loop copy
                // (ctx.knobs.clock_sum_to_zero) is built after setup.
                pending_contract.decl.isb_datum =
                    SbasisDeclaration::IsbDatum::SumToZeroPerConstellation;
            } else if (!nc.clock_datum_satellite.empty()) {
                pending_contract.decl.clock_pivot_sat[
                    constellationKey(systemOfSat(nc.clock_datum_satellite))]
                    = nc.clock_datum_satellite;
            }
            // Resolve the a-priori orbit/clock identity to the resolved SP3 and CLK file
            // basenames (the baseline the emitted clock C0 is a delta against); the config
            // intent alone is "CODFIN00000000" under auto-detect.  (P1-1)
            const auto& dl = config_.getDownloadConfig();
            std::string apriori_id =
                fmt::format("{}{}{:04d}{:03d}", dl.product_source, dl.product_type, dl.year, dl.doy);
            if (config_.networkAprioriBrdcClock()) {
                // The SP3 files in force, the navigation file and the rule
                // ("sp3+brdc:<SP3>|<nav>|ttom").  A consumer (and the replay driver) reads
                // this prefix as "the clock refers to the stamped broadcast ephemeris" and
                // refuses a CLK-bearing root under it.
                bool named_all = false;
                std::string sp3 = aprioriIdentityForWindow(
                    config_.getProductPaths(), setup.window_t0_s, setup.window_t1_s, &named_all);
                // The helper names "<SP3>+<CLK>" with "?" for a kind that has no file; the
                // mode loads no CLK, so the CLK half ("+?") is dropped.
                if (sp3.size() >= 2 && sp3.compare(sp3.size() - 2, 2, "+?") == 0)
                    sp3.resize(sp3.size() - 2);
                const std::string nav = config_.getNavigationPath().filename().string();
                apriori_id = std::string(kNbpAprioriPrefix) + (sp3.empty() ? std::string("?") : sp3)
                           + "|" + (nav.empty() ? std::string("?") : nav) + "|ttom";
            } else if (brdc_rts) {
                // The a-priori is broadcast ephemeris, so the identity is the nav-file
                // basename ("brdc:<file>").  Once an RTS-orbit source is attached (plan D9
                // seam / RTF-3), this becomes "brdc+rts:<mount>".
                const std::string nav = config_.getNavigationPath().filename().string();
                apriori_id = std::string(kBrdcAprioriPrefix) + (nav.empty() ? std::string("?") : nav);
            } else {
                // Name the files in force during the processing window.  The resolver merges
                // the previous, the observation and the next day's products, and the first
                // merged SP3 / CLK (getProductPath) is the previous day's, so naming it would
                // declare the previous day's products (DOY-128 on a DOY-129 wire).
                bool named_all = false;
                const std::string in_force = aprioriIdentityForWindow(
                    config_.getProductPaths(), setup.window_t0_s, setup.window_t1_s, &named_all);
                if (!in_force.empty()) apriori_id = in_force;
                if (named_all)
                    log->info("Network: a product file name does not carry an IGS "
                              "long-name span (or none meets the processing window), so the S "
                              "contract's a-priori identity names every merged file of that "
                              "kind: '{}'.", apriori_id);
            }
            pending_contract.apriori_product_id = apriori_id;
            // The Galileo message of a broadcast orbit and clock a priori, named on the S line when it is F/NAV
            // (galsrc=fnav) so the users set their ephemeris store the same way; absent otherwise (byte-identical).
            if (brdc_rts && config_.networkBrdcGalileoFnav()) pending_contract.galileo_source = "fnav";
            // The feed rule, named only when it is not the default (toc), so every other S line is unchanged: the
            // users of the product feed their stores at the transmission time (with their own lag, never the switch
            // delay) and follow the stamps.
            if (brdc_rts && config_.networkBrdcFeedTransmission()) {
                pending_contract.brdc_feed           = brdcFeedRuleName(BrdcFeedRule::Transmission);
                pending_contract.brdc_switch_delay_s = config_.networkBrdcSwitchDelayS();
            }
            // Contract identity fields, each serialized as an optional key=value S-line
            // field only when non-empty (RTA-12):
            //  - frame_id / coord_epoch are config declarations (network.frame_id /
            //    network.coord_epoch; the SIF-coordinate path defaults coord_epoch to
            //    the propagation date), with no auto-detection.
            //  - atx_id is the resolved antenna-calibration file this run loaded (the
            //    basename of the merged product path).  When no .atx resolved,
            //    getProductPath returns an empty path and the atx= field is absent; a
            //    consumer that pins expect_atx_id then flags "file '' vs expected ...".
            pending_contract.frame_id    = nc.frame_id;
            pending_contract.coord_epoch = nc.coord_epoch;
            pending_contract.atx_id      = config_.getProductPath("ATX").filename().string();
            //  - orbit_ref: in sp3 mode, SP3 orbits and ATX satellite PCO/PCV mean the
            //    emitted clock C0 is referred to the satellite centre of mass.  The value
            //    is hardcoded, in every a-priori mode, until an SSR orbit source
            //    (APC-referred, per the RTCM SSR convention) lands; then it becomes a
            //    variable of the orbit path selection.
            pending_contract.orbit_ref   = "CoM";
            pending_contract.disc_threshold_m   = NetworkProductEmitter::kDefaultDiscThresholdM;  // same constant as the emitter above (R9)
            // The emitter's construction parameters (the disc threshold above, the
            // clock-disc channel flag, the RTA-11 staleness horizon, and the jump-test and
            // mark-scope options below) travel in the contract, so a consumer can replay
            // the file with byte-identical discontinuity counters and no out-of-band
            // knowledge of the producer's config.  The horizon serializes as an optional
            // stale= field only when non-zero, so a run with it off writes a
            // byte-identical v2 header.
            pending_contract.emit_clock_disc    = config_.networkEmitClockDisc();
            pending_contract.staleness_horizon_s = config_.networkEmitterStalenessHorizonS();
            pending_contract.code_bias_jump_test = config_.networkCodeBiasDiscJumpTest();
            pending_contract.clock_disc_on_set_change = config_.networkClockDiscOnSetChange();
            pending_contract.disc_threshold_frac_cycles = config_.networkDiscThresholdFracCycles();  // per-λ jump gate, discfrac= (H3)
            pending_contract.disc_mark_scope_channel = (nc.disc_mark_scope == "channel");  // per-channel mark scope, discscope=
            pending_contract.datum_mark_clock_scope = (nc.datum_change_mark_scope == "clock");  // datum-change mark scope, dmscope=
            pending_contract.code_disc_skip_set_change = config_.networkCodeDiscSkipSetChange();  // code set-change term dropped, cbsetskip=
            pending_contract.disc_phase_visible_min_sats =          // phase-visible step test, discpv=
                config_.networkDiscPhaseVisible() ? kPhaseVisibleMinSats : 0;
            pending_contract.emit_pb_hold = nc.emit_pb_hold;  // the phase-bias hold reading rule, pbhold=
            pending_contract.emit_pb_hold_phase_clock =       // pbhold=2: the phase-visible clock is held
                nc.emit_pb_hold && nc.emit_pb_hold_phase_clock;
            pending_contract.emit_pb_hold_smoothed =          // pbhold=3: the smoothed hold
                nc.emit_pb_hold && nc.emit_pb_hold_smoothed;
            // The wind-up mode this run applies (wumode=), so a replay or real-time
            // consumer on another mode is caught by checkContract instead of absorbing
            // the whole-cycle frame difference into its ambiguities.
            pending_contract.windup_mode = windUpModeOf(config_);
            // The product carries the network's slant ionosphere (liono=1, the K and L records; card NIW).
            pending_contract.link_iono = nc.emit_link_iono;
            // The product carries the station wet delays (zwd=1, the K and W records) and the troposphere posture they
            // are residuals to (tropo=<a priori>/<mapping>/<gradients>, the labels of gnss_config.log; card RGW).  The
            // gradients are the stations' own columns (network.estimate_tropo_gradients), not the single receiver's
            // key, which sets only the consumer's layout.
            pending_contract.zwd = nc.emit_zwd;
            // The product ends each emitted epoch with a Z record (zend=1; card RGW version 2).
            pending_contract.epoch_end = nc.emit_epoch_end;
            // The C records carry the satellites' wander term (wnd=1, the wnd= token).
            pending_contract.wander_term = nc.emit_wander_term;
            // The product carries the stamped broadcast records (brdcrec=1, the A records), only where there are
            // records to stamp (the native broadcast clock a priori).
            pending_contract.brdc_records = nc.emit_brdc_records && setup.brdc_apriori != nullptr;
            if (nc.emit_zwd)
                pending_contract.tropo = std::string(troposphereAprioriSourceLabel(config_.getTroposphereAprioriSource()))
                                         + "/" + troposphereMappingFunctionLabel(config_.getTroposphereMappingFunction())
                                         + "/" + (nc.estimate_tropo_gradients ? "on" : "off");
            // Advertise the combined-σ age-scaling coefficient on the S line only when the
            // combined-σ channel is on and a coefficient is set, so a run with the channel
            // off (or agek = 0) writes a byte-identical v2 header (no agek= token).
            // (M4, contract v2)
            if (config_.networkEmitCombinedSigma())
                pending_contract.age_scale_k = config_.networkCombinedSigmaAgek();
            // Advertise which statistic the H heartbeat's sigma0 carries, only when the
            // census feed is armed (otherwise no hsig= token, byte-identical).  The census
            // σ̂₀ is a different population from the within-epoch RAIM's, and a consumer
            // thresholding field 5 needs to know which one it reads.  (H-rider)
            if (config_.networkHSigma0PrefitCensus())
                pending_contract.h_sigma0_source = "pc";
            pending_contract.present            = true;
            contract_pending = true;
            // The deferred writer opens (and truncates) only at the first emit, so a run
            // that emits no epochs would leave a previous run's complete product file at
            // this path for a downstream consumer to replay unnoticed.  Remove any
            // existing file now, as a truncate at startup would.  Its run count is read first: at a resume, the
            // first emit numbers its run after the larger of it and the snapshot's (network.emit_generation_id).
            if (config_.networkEmitGenerationId())
                setup.prior_product_run_count = NetworkProductReader::headRunCount(prod_path.string());
            std::error_code stale_ec;
            std::filesystem::remove(prod_path, stale_ec);
            if (stale_ec && std::filesystem::exists(prod_path))
                log->warn("Network: could not remove a stale product file at '{}' ({}) — "
                          "if this run emits no epochs, a downstream consumer would replay "
                          "the PREVIOUS run's products from that path.",
                          prod_path.string(), stale_ec.message());
            log->info("Network: will serialize per-epoch products with a v2 S-basis contract "
                      "(realized pivots stamped at first emit, wind-up mode '{}') to '{}'",
                      pending_contract.windup_mode, prod_path.string());
        }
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
