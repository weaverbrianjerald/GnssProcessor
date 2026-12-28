#pragma once
/**
 * @file SetupStages.hpp
 * @brief @internal The stages of Application::networkSetup_ that have a file of their own, and what they read.
 *
 * The table kNetworkSetupStages (src/core/network/driver/ApplicationNetworkSetup.cpp) lists every stage in the order
 * it runs.  Each stage is a function of the type @ref GnssProcessor::NetworkSetupStage that fills its members of
 * NetworkSetupResult in place; what one stage hands to a later one is a member of that struct, or the loaded products:
 * networkSetupAprioriProducts fills the product parser and the process-wide product cache, from which the stations'
 * models take their clocks, biases and antennas, so no stage that reads products may stand before it.
 *
 * The files, by concern (src/core/network/driver/):
 *   - SetupIngest.cpp       the roster, the sources, the reader, the phase-family intake, the sync, the constellation
 *                           admission, the window and the broadcast satellite health
 *   - SetupProducts.cpp     the a priori orbits and clocks; the ionosphere and code-bias datum inputs
 *   - SetupStations.cpp     the coverage gates, the stations and what the roster was found to be
 *   - SetupProductSink.cpp  the emitter, the product file and its S-basis contract
 *   - SetupUser.cpp         the built-in user (the held-out closed-loop consumer)
 *
 * Adding a stage: its function in the file of its concern, its declaration here, one row of the table.
 */

#include <filesystem>
#include <memory>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

class GlobalIonosphereMap;
class GnssConfig;
class LogManager;
class ProductParser;
struct BroadcastEphemeris;
struct NetworkSetupResult;

/// @brief What every stage of the setup reads: the configuration, the application's managers and the log.
struct NetworkSetupEnv {
    const GnssConfig&                     config;          ///< The run's configuration.
    LogManager&                           log_manager;     ///< The application's log manager.
    ProductParser&                        product_parser;  ///< The product parser, loaded by the a priori stage.
    const std::filesystem::path&          log_dir;         ///< The directory of the logs and traces.
    std::unique_ptr<GlobalIonosphereMap>& gim;             ///< The external ionosphere map; written by @ref networkSetupIonoAndCodeBias only.
    std::shared_ptr<spdlog::logger>       log;             ///< The main log.
};

/**
 * @brief A stage of the network setup.
 * @param env   What the setup reads.
 * @param setup The setup's result; the stage writes its own members.
 * @return 0, or 1 after logging the error that ends the setup and the run.  A table that a helper below a stage refuses
 *         (a phase family or a class pair whose signals do not exist) throws there, and Application::run logs the text
 *         and returns 1.
 */
using NetworkSetupStage = int (*)(const NetworkSetupEnv& env, NetworkSetupResult& setup);

// ---- src/core/network/driver/SetupIngest.cpp ----

/// @brief The sync roster (@c setup.roster): the clock-datum station is its reference, the other stations its rovers.
///        Fails when the clock-datum station is not in the station list.
int networkSetupRoster(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Whether the built-in user runs (@c setup.closed_loop_on; it joins the sync roster) and whether the a priori
///        orbits and clocks are the broadcast ephemeris (@c setup.brdc_rts).  Fails when the built-in user is asked to
///        wait for its network epoch.
int networkSetupUserAndApriori(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Builds the multi-station reader (@c setup.sync) and sets its epoch schedule (@c network.epoch_schedule).
int networkSetupSync(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Sets the code renames of the phase families (@c network.phase_families) on the producer stations' parsers,
///        before the load.  Fails when a table is given to a streamed run.
int networkSetupPhaseFamilyIntake(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Clips the parse to the processing window, loads the observation files and aligns their epochs.
int networkSetupLoadAndSync(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Removes the constellations outside @c processing.active_systems from the synced epochs.
int networkSetupAdmitSystems(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief The processing window (@c setup.window_t0_s, @c setup.window_t1_s).  Fails when no epoch is synced.
int networkSetupWindow(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief The broadcast satellite health (@c setup.sat_health) and, under @c network.sat_health exclude, its door on
///        the synced epochs.
int networkSetupSatHealth(const NetworkSetupEnv& env, NetworkSetupResult& setup);

// ---- src/core/network/driver/SetupProducts.cpp ----

/**
 * @brief The records of the broadcast navigation file, for every stage that reads them: the satellite health, the a
 *        priori of the two broadcast sources and the group delays.  They are parsed once a run (the ionosphere
 *        coefficients of the file's header are read apart, by the product parser).
 * @param env   What the setup reads; @c files.navigation_path names the file, and the caller has refused an empty name.
 * @param setup Keeps the records (@c setup.nav_records) until the setup ends.
 * @return The records in file order, empty when the file cannot be read or holds none.  A stage that sorts or filters
 *         them takes a copy.
 */
const std::vector<BroadcastEphemeris>& networkSetupNavRecords(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Loads the product cache and, under @c brdc_rts, stages the broadcast records the epoch loop feeds (@c
///        setup.brdc_nav_staged).
int networkSetupAprioriProducts(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief The native broadcast clock a priori (@c setup.brdc_apriori; @c network.apriori_source sp3_brdc_clock).
int networkSetupBroadcastClock(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief What fixes the ionosphere and code-bias datum: the spherical-harmonic field (@c setup.sh_model), the
///        broadcast group delays (@c setup.sat_gf_target_m) or the external map (@c env.gim).
int networkSetupIonoAndCodeBias(const NetworkSetupEnv& env, NetworkSetupResult& setup);

// ---- src/core/network/driver/SetupStations.cpp ----

/// @brief Builds the stations (@c setup.stations), the clock-datum station first: parameters, model, row inputs and
///        slip detectors; then the roster's summaries.  Fails when the clock-datum station cannot be built.
int networkSetupStations(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Reports, per phase family, the receivers that track the identity, the member or both, and keeps each
///        station's tracking for its trace.  Fails when a file declares both.
int networkSetupPhaseFamiliesAsArmed(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Writes the station roster's table for the viewers (@c network.trace_stations).
int networkSetupStationRosterTrace(const NetworkSetupEnv& env, NetworkSetupResult& setup);

// ---- src/core/network/driver/SetupProductSink.cpp ----

/// @brief Builds the emitter of the owned correction store (@c setup.emitter) and arms its marks.
int networkSetupEmitter(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief The product file's path and the S-basis contract its head states (@c setup.pending_contract; @c
///        network.product_output_path).
int networkSetupProductFile(const NetworkSetupEnv& env, NetworkSetupResult& setup);

// ---- src/core/network/driver/SetupUser.cpp ----

/// @brief Logs the filter options that set only the built-in user's layout.
int networkSetupUserLayoutNotes(const NetworkSetupEnv& env, NetworkSetupResult& setup);

/// @brief Builds the built-in user (@c setup.consumer): the held-out station's real-time engine, fed from the owned
///        store (@c network.closed_loop.consume_network_products).  An engine that does not initialize is logged and
///        left out, and the run goes on without it.
int networkSetupClosedLoopUser(const NetworkSetupEnv& env, NetworkSetupResult& setup);

}  // namespace GnssProcessor
