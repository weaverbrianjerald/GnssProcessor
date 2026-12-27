#pragma once
/**
 * @file StationOpenReturn.hpp
 * @brief The earthquake response at the first epoch after a stop of the whole network: route A asks every held station
 *        for its position (@c network.station_open_return_position).
 *
 * An earthquake inside a stop is seen at one epoch.  The integers held from before the stop still tie the phases to the
 * old positions in the first solve after it; the network gives them up at the next epoch, and with them goes what tells
 * a moved station from one at rest.  Route A's question at every other epoch does not serve there: RAIM's ratio names
 * stations that fit well, and leaves out some that moved.
 *
 * ## The question
 *
 * For each station the congruence screen's estimate of the error in its held coordinate is formed on the epoch's solve
 * (network/qc/Congruence.hpp).  Its weighted sum of squares, d' M d with M the information of the offset, is chi-square
 * in the stated noise when the station has not moved.  No factor learned at other epochs enters: such a factor holds for
 * ordinary epochs, where the noise is smaller than stated, and makes healthy stations stand out after a stop.
 *
 * The sum runs over the directions in which the position is known better than the opened sigma
 * (@c network.station_open_sigma_h_m), and has as many degrees of freedom.  Opening a station gains nothing in a
 * direction known no better, and the offset read there can be metres of code noise.  A station with no such direction is
 * not asked.
 *
 * ## The decision
 *
 * Two bars share the epoch's part of @c network.station_open_move_false_per_day, half each.  With nothing moved,
 * @c network.station_open_group_min stations are over the first one together no more often than its half allows, and any
 * single station is over the second one no more often than the other half.  A group is opened together, and route B's
 * sweeps follow as after any group of route A.  Without a group a station over the second bar is opened by itself.
 *
 * ## One epoch, one chance
 *
 * At other epochs route A can open a group an epoch later when the epoch's re-solves are spent.  Here there is no later
 * epoch, so the opening has a re-solve of its own beyond that budget (@ref stationOpenMaySolve).  When it fails nobody is
 * opened, and an event says so.
 *
 * The first epoch after a stop is the one the wind-up's walk marks (network/slip/StopReturn.hpp), so the key is refused
 * without @c network.stop_windup_walk.  The test of the held integers after a stop
 * (@c network.ring_fix.network_stop_test_level) runs before route A reads the solve and explains a move by slipped arcs, so
 * the key is refused beside it alone.  With @c network.ring_fix.network_stop_test_stations that test asks the stations
 * itself (network/ar/RingFixStopStation.hpp), and this question stands down at an epoch at which it did.
 *
 * Route D reads the slip test's values at the same epoch with a share of the accepted rate of its own, so the chance of a
 * false opening there is up to twice the epoch's part.
 *
 * ## What it does not see
 *
 *   - a move of less than about four stated sigmas of the position, 6 to 8 cm after an hour's stop;
 *   - a station whose arcs the slip test has taken, as it takes those of the largest moves;
 *   - a region of which more than half moves as one block: the stations at rest stand out in place of the others;
 *   - a station that is not back at the first epoch, and any station when that epoch is skipped.  The held stations absent
 *     from it are counted.
 *
 * Events: STATION_OPEN @c pos_open_return, one per epoch asked, with the largest statistics, each beside the value it had
 * to exceed, and a second one (@c group_left) when the re-solve failed; @c pos_open as at every opening of route A.  A
 * run-end line.  Off (default): nothing is read or written.
 */

#include "network/qc/StationOpen.hpp"      // StationOpenDecision
#include "network/solve/Estimator.hpp"     // NetworkEstimator::Datum

#include <Eigen/Core>

#include <map>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;        // network/driver/Run.hpp
struct NetworkEpoch;      // network/driver/Epoch.hpp
struct CongruenceSolve;   // network/qc/Congruence.hpp

/// One station's answer at a return.
struct StationReturnReading {
    int             station{-1};    ///< Station index.
    double          stat{0.0};      ///< The offset's weighted sum of squares over the directions asked about.
    int             directions{0};  ///< Their number, the statistic's degrees of freedom; 0: not asked.
    Eigen::Vector3d offset_enu{Eigen::Vector3d::Zero()};   ///< Where the data put the station, less where it is held (m).
    bool            guarded{false};    ///< In its first 600 s.
    bool            open{false};       ///< Its opening stands.
    bool            in_frame{false};   ///< In the frame set.
};

/// What the readings of one return come to.
struct StationReturnDecision {
    StationOpenDecision   open;       ///< The stations to open and the refusals.
    bool                  alone{false};   ///< No group stands: the stations opened are over the bar of a station alone.
    int                   asked{0};       ///< Stations that share the level: held, past their first 600 s, asked.
    double                level_group{0.0};   ///< One station's level in a group.
    double                level_alone{0.0};   ///< One station's level alone.
    std::map<int, double> stat;       ///< Station index -> its statistic (those asked).
    std::map<int, double> needed;     ///< Station index -> the value it was opened for exceeding (the bar in force).
};

/**
 * @brief The offset's statistic over the directions in which the position is known well enough.
 * @param solve   The screen's estimate with the eigen-directions of its information.
 * @param known_m The limit (m): a direction counts when the position's stated sigma along it is below.
 * @param stat    Written: the sum over them of the eigenvalue times the squared offset.
 * @return Their number (0: none, @p stat 0).
 */
int stationReturnStatistic(const CongruenceSolve& solve, double known_m, double& stat);

/**
 * @brief The decision on the readings of one return (a pure function).
 *
 * The group rule, the guards and the frame's floor are the response's (@ref stationOpenDecide), read on each statistic
 * over its own bar.
 * @param readings       The stations' answers; those without a direction are ignored.
 * @param share          The chance of any false opening the epoch may take, over both bars.
 * @param group_min      The stations a group needs (2 or more).
 * @param frame_stations The stations in the frame set.
 * @param frame_floor    The share of them that stays in it.
 * @return The decision.
 */
StationReturnDecision stationReturnDecide(const std::vector<StationReturnReading>& readings, double share, int group_min,
                                          int frame_stations, double frame_floor);

/**
 * @brief Whether route A asks for positions at this epoch: the key is on, and the epoch is the first after a stop of the
 *        network.
 * @param run The run (the knobs, the wind-up's walk).
 * @param ep  The epoch (its clock).
 * @return True when it does.
 */
bool networkStationOpenAsksPosition(const NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Whether route A may solve the epoch again with its stations opened.
 * @param solves    The epoch's re-solves so far.
 * @param budget    The most an epoch may take.
 * @param at_return The epoch is one at which the positions were asked for.
 * @return Within the budget; at a return always, since no later epoch can open the stations.
 */
inline bool stationOpenMaySolve(int solves, int budget, bool at_return) { return at_return || solves < budget; }

/**
 * @brief Route A's decision at a return: every held station's position read on the epoch's solve.
 *
 * Changes no state: writes the response's counters and the event @c pos_open_return.  The caller solves the epoch again
 * with the stations opened, and calls @ref networkStationOpenRouteALanded with the decision's statistics and bars.
 * @param run          The run (the estimator after the solve, the knobs, the station table; counters and traces: written).
 * @param ep           The epoch (the stations' assemblies, its clock and time).
 * @param est_index_of Each station's slot in the solve (-1: not in it).
 * @param x_s          The shared solution.
 * @param shared_datum The shared datum.
 * @return The decision.
 */
StationReturnDecision networkStationOpenAtReturn(NetworkRun& run, const NetworkEpoch& ep, const std::vector<int>& est_index_of,
                                                 const Eigen::VectorXd& x_s, const NetworkEstimator::Datum& shared_datum);

/**
 * @brief The stations of a return's decision were not opened, since the epoch could not be solved again: the event
 *        (@c pos_open_return, @c group_left) and its count.
 * @param run The run (the counters, the traces: written).
 * @param ep  The epoch (its time).
 * @param d   The decision.
 */
void networkStationOpenReturnLost(NetworkRun& run, const NetworkEpoch& ep, const StationReturnDecision& d);

}  // namespace GnssProcessor
