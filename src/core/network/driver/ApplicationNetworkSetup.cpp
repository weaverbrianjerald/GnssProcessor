/**
 * @file ApplicationNetworkSetup.cpp
 * @brief @internal The setup of Application::runNetwork: the input validation, the table of the setup's stages and
 *        the per-station parallelism.
 *
 * networkSetup_ walks kNetworkSetupStages in order.  A stage fills its members of NetworkSetupResult in place (that
 * header states the address-stability contract).  It returns 0, or logs the error and returns 1, which runNetwork
 * returns unchanged; a helper below a stage may throw for a table it refuses, which Application::run logs.  The stages
 * stand in the files of their concern and are declared in network/driver/SetupStages.hpp, which lists the files.
 */

#include "app/Application.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/driver/SetupStages.hpp"
#include "products/ProductParser.hpp"

#include <spdlog/spdlog.h>

#ifdef _OPENMP
#include <omp.h>               // omp_get_max_threads: the per-station parallelism
#endif

#include <algorithm>
#include <memory>
#include <vector>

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
    // for the LiveEphemerisStore that brdc_rts and sp3_brdc_clock fill from the serial part of the
    // epoch loop).  The shared-estimator scatter (est.addStation) stays serial, in deterministic station order.  The
    // stages around and after it are threaded only by keys of their own (network.parallel_station_normals,
    // parallel_schur_columns, parallel_seam, ...), each built to give the serial result, so the float solution is
    // bit-identical to a serial run for any thread count; network.parallel_carry, below, is the exception.  Parallelism
    // is used only above the configured station-count threshold (network.parallel_min_stations): small networks run
    // serially, with no fork-join cost, and the internal 3-station fixture is unchanged.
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
    // network.parallel_carry: thread the invariant carry's dense per-block algebra.  The seam parallelizes the carry
    // only over its few blocks; here each block's dense work (up to O(K³)) spreads across cores and the blocks run one
    // after the other, so nothing nests inside the seam's OpenMP.  buildDdPriors (W·Pᶻ·Wᵀ) and installPosterior go
    // through Eigen's own multi-threaded GEMM, un-pinned around them; foldReducedDdPriors keeps Eigen pinned and
    // spreads its per-station reduction over OpenMP threads (networkEstimatorConfigure).  The dense products are
    // reassociated, so the solution differs from the serial one by more than round-off (config/NetworkConfigTypes.hpp,
    // parallel_carry); on the float vehicle the fold holds no block and the key changes no output.  The default (off)
    // keeps Eigen pinned and the seam/serial path byte-identical.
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
    // on this list: the detector constructors create them in an earlier stage of
    // this serial setup (networkSetupStations), before any parallel region runs, so the
    // create race cannot occur.  If detector construction moves out of the serial setup, add them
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

// The stages of the setup, in the order they run.  A stage that fails ends the setup and the run: it logs the error and
// returns 1, or a helper below it throws and Application::run logs the text.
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
    setup.nav_records.reset();   // read by the stages only
    return 0;
}

} // namespace GnssProcessor
