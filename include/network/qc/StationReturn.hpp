#pragma once
/**
 * @file StationReturn.hpp
 * @brief The return of a station the verdict took out, after proof, at a position the network has
 *        learned itself (@c network.station_verdict_return).
 *
 * A station out (network/qc/StationVerdict.hpp) has no post-fit residuals, so the network's own
 * screens say nothing about it while it is out.  Its data are tested on their own instead: from the
 * first epoch its observations are withheld, a **station-user** processes them, a still user of the
 * network's own products (the built-in user's engine and configuration, the station's own RINEX
 * header, position process noise 0).  It is fed the station's observations as the network received
 * them (after the event injector, before the withhold), after the epoch's products are in the store.
 *
 * **Settled** (@ref StationUserRule), all four at one epoch:
 * (a) a lasting hold: held pairs at each of the last @ref StationUserRule::kHoldEpochs epochs;
 * (b) a stated sigma of at most @ref StationUserRule::kSigmaHM east and north and
 *     @ref StationUserRule::kSigmaUM up;
 * (c) the last @ref StationUserRule::kWindows window means (windows of
 *     @ref StationUserRule::kWindowEpochs epochs counted from the user's first solution) within
 *     @ref StationUserRule::kSpreadHM east and north and @ref StationUserRule::kSpreadUM up;
 * (d) the integer test: held pairs at every one of the last @ref StationUserRule::kIntegerEpochs
 *     epochs.  The fraction-refusal half of the design's test has no counterpart in the user's search
 *     and is not built (the run-end line says so).
 *
 * **Moved or not.**  The offset is the settled position minus the held coordinate, both referred to
 * the antenna reference point.  The station has moved when the horizontal offset exceeds
 * @ref StationUserRule::kFloorHM or the vertical @ref StationUserRule::kFloorUM, and exceeds
 * @ref StationUserRule::kMovedSigmas stated sigmas.  The floors are about twice the largest offset a
 * healthy station's still user settled at on the field and the simulator.
 *
 * **The edges** (events of @c network.trace_topology with the station's identity, run-end counters):
 * - @c sta_adopted: moved; the held coordinate is replaced by the settled position
 *   (@ref moveStationHeldCoordinate), and the station returns;
 * - @c sta_returned: not moved; the station returns at its held coordinate;
 * - @c sta_unsettled: not settled @ref StationUserRule::kSettleLimitS after the out edge; the station
 *   stays out to the end of the run.
 * A return is cold: at the next epoch the station's observations enter and its carries and chain
 * memory are dropped (@ref networkStationVerdictColdReturn), so its states are born loose; the
 * verdict's guard starts again, and the station is not elected datum receiver for
 * @ref StationUserRule::kRootBarS.  A station out for the third time stays out to the end
 * (@c sta_unstable, network/qc/StationVerdict.cpp).  The adopted coordinates are written at the run
 * end to @c station_adopted.csv beside the products.
 *
 * The station-users are run state, not snapshot state: a proof under way starts again after a warm
 * resume.  Default off: build 1 of the verdict (a station out stays out) to the byte.
 */

#include <Eigen/Dense>

#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
class GnssConfig;
class LogManager;
class RealTimeEngine;
struct RinexObservation;

/// The proof's numbers (STATION_FAULT_SPEC.md section 16.7, L2, L3, L5, L6).
struct StationUserRule {
    static constexpr int    kHoldEpochs = 20;        ///< (a) Held pairs at each of this many last epochs (10 minutes at 30 s).
    static constexpr int    kIntegerEpochs = 60;     ///< (d) Held pairs at every one of this many last epochs (30 minutes at 30 s).
    static constexpr double kSigmaHM = 0.003;        ///< (b) Stated sigma east and north at most this (m).
    static constexpr double kSigmaUM = 0.010;        ///< (b) Stated sigma up at most this (m).
    static constexpr int    kWindowEpochs = 10;      ///< (c) Epochs of a window (5 minutes at 30 s).
    static constexpr int    kWindows = 6;            ///< (c) Windows compared (30 minutes).
    static constexpr double kSpreadHM = 0.005;       ///< (c) Spread of the window means east and north at most this (m).
    static constexpr double kSpreadUM = 0.020;       ///< (c) Spread of the window means up at most this (m).
    static constexpr double kFloorHM = 0.020;        ///< Moved: horizontal offset over this (m).
    static constexpr double kFloorUM = 0.040;        ///< Moved: vertical offset over this (m).
    static constexpr double kMovedSigmas = 3.0;      ///< Moved: and the offset over this many stated sigmas.
    static constexpr double kSettleLimitS = 10800.0; ///< Not settled this long after the out edge: out to the end (s).
    static constexpr double kRootBarS = 3600.0;      ///< A returned station is not elected datum receiver for this long (s).
    static constexpr int    kUnstableOutEdges = 3;   ///< Out this many times in a run: out to the end.
};

/// One epoch of a station-user's solution, as the proof reads it.
struct StationUserEpoch {
    Eigen::Vector3d offset_enu{Eigen::Vector3d::Zero()};   ///< Its position minus the held coordinate, east, north, up (m).
    Eigen::Vector3d sigma_enu{Eigen::Vector3d::Zero()};    ///< Its stated sigma, east, north, up (m).
    bool            held = false;                          ///< Its search held at least one pair at this epoch.
};

/// The proof's running state: pure arithmetic on the station-user's epochs.
struct StationUserProof {
    long long epochs = 0;     ///< Epochs with a solution.
    int       held_run = 0;   ///< Consecutive epochs with held pairs, ending at the last.
    int       window_n = 0;   ///< Epochs in the open window.
    Eigen::Vector3d window_sum{Eigen::Vector3d::Zero()};   ///< Their offsets' sum.
    std::deque<Eigen::Vector3d> window_means;              ///< The last complete windows' mean offsets (at most kWindows).
    bool      settled = false;                             ///< All four bars held at the last epoch.
    StationUserEpoch at;                                   ///< The epoch it settled at.
};

/**
 * @brief Step the proof by one epoch with a solution.
 * @param p The proof (written).
 * @param e The epoch.
 * @return True when all four bars hold at this epoch (the proof is then settled).
 */
bool stationUserProofStep(StationUserProof& p, const StationUserEpoch& e);

/**
 * @brief Whether a settled offset is a move (the floors and the stated sigma).
 * @param offset_enu The settled offset, east, north, up (m).
 * @param sigma_enu  Its stated sigma (m).
 * @return True for a move.
 */
bool stationUserMoved(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu);

/// One station's still user while it is out.
struct StationUser {
    StationUser();
    ~StationUser();
    StationUser(const StationUser&) = delete;
    StationUser& operator=(const StationUser&) = delete;
    std::unique_ptr<GnssConfig>     config;   ///< The engine's configuration (address-pinned: the engine holds a reference).
    std::unique_ptr<RealTimeEngine> engine;   ///< The user engine; null when its initialization failed.
    Eigen::Vector3d held_arp{Eigen::Vector3d::Zero()};   ///< The held coordinate at the antenna reference point (ECEF, m).
    double          start_tow = -1.0;         ///< Its first epoch.
    StationUserProof proof;                   ///< The settle test.
};

/// The run's station-users, by roster index, and what they need to be made.
struct StationUserSet {
    LogManager* log_manager = nullptr;        ///< The application's logging manager (set by networkStationUsersArm).
    std::filesystem::path csv_path;           ///< The run end's station_adopted.csv: beside the product file, else in the log directory.
    std::map<int, std::unique_ptr<StationUser>> users;   ///< One per station out under proof.
};

/// The observations the verdict's withhold took out of an epoch, by station name.
using StationVerdictWithheld = std::map<std::string, std::vector<RinexObservation>>;

/**
 * @brief Arms the station-users before the first epoch: keeps the logging manager their engines need.
 *        Setup builder, called once from Application::runNetwork; inert unless
 *        @c network.station_verdict_return.
 * @param run         The run (written: run.setup.station_users: the logging manager and the CSV's path).
 * @param log_manager The application's logging manager.
 */
void networkStationUsersArm(NetworkRun& run, LogManager& log_manager);

/**
 * @brief The return at one epoch: every station out under proof steps its station-user with the
 *        observations the withhold took out of this epoch, and the first that settles returns (at its
 *        held coordinate, or adopted at the settled position); a station not settled
 *        @ref StationUserRule::kSettleLimitS after its out edge stays out to the end.  Runs after the
 *        epoch's products are in the store and before the verdict reads the epoch.  Gated on
 *        @c ctx.knobs.station_verdict_return.
 * @param run      The run: the station table (written: each station's verdict), the stations' held
 *                 coordinates (written at an adoption), the station-users, the counters, the traces.
 * @param ep       The epoch, read: se, prep.sol.
 * @param withheld The observations the withhold took out of this epoch.
 */
void networkStationReturn(NetworkRun& run, const NetworkEpoch& ep, const StationVerdictWithheld& withheld);

/**
 * @brief The cold entry of a returned station, at the epoch after its return: its carries and the
 *        chain's memory of it dropped (networkStationColdDrop), so its states are born loose and its
 *        edges are elected as first sightings.  Runs where the cold entry of a refused station runs,
 *        before the chain's election.  Gated on @c ctx.knobs.station_verdict_return.
 * @param run The run: the entity tables (written: all).
 * @param ep  The epoch (unused but by the seam's form).
 */
void networkStationVerdictColdReturn(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end readout of the return (standing invariant 4): the station-users, the edges, the cold
 *        entries; and @c station_adopted.csv beside the products (a header only when nothing was adopted).
 * @param v The run-end view.
 * @return 0.
 */
int networkStationReturnRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
