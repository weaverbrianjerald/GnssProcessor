#pragma once
/**
 * @file RingFixStopStation.hpp
 * @brief A station that moved inside a stop of the whole network, as an alternative of the test of the held integers
 *        (@c network.ring_fix.network_stop_test_stations; network/ar/RingFixStopTest.hpp has the test).
 *
 * The held integers from before a stop tie the phases to the old positions.  At the first epoch back they show a station that
 * an earthquake moved while nobody saw it; the test of the integers alone puts such a move down to slipped arcs and lets
 * wrong links stand.  This part says which stations the test asks, at which level, and what an opened station gets.
 *
 * ## Who is asked
 *
 * A station whose position is held, past its first 600 s and not open (the guards of the earthquake response,
 * network/qc/StationOpen.hpp), once for each stop: at the first epoch after it at which its own arcs are under test.  A station
 * whose data come back later than the network's is asked then.
 *
 * ## The level
 *
 * The stop's part of @c network.station_open_move_false_per_day (the time without an epoch over a day), shared by the stations
 * with a held position whether their data are back or not: with nothing moved, a stop opens any station falsely no more often than
 * that.  A direction is asked about when the integers know the displacement along it better than the opened sigma
 * (@c network.station_open_sigma_h_m): opening gains nothing in a direction known no better.
 *
 * ## What a station named as moved gets
 *
 * Its position rows take the opened sigmas in the epoch's last solve and in every later re-solve of the epoch
 * (@c EpochWorkspace::positions_opened), and the opening is written as route A's
 * (@ref networkStationOpenRouteALanded).  @c network.station_open_group_min stations opened together start route B's window.
 * The frame's floor holds: a station it refuses stays where it is held, and since the move is then not taken up, its links are
 * released and its tree edges are asked to leave the tree.
 *
 * Route A does not ask at an epoch at which this test asked a station (@ref networkRingFixStopAskedStations): one of them asks,
 * or the stated rate would not hold.  Route D reads the moves over the stop before the solve, with its own share of the rate
 * (@ref passAStopMoveStage).  The stations it opened are taken as moved from the start and are not asked: their displacement is
 * unknown in the test, and their integers follow the same two rules.  Route D measures each station by itself, so it knows which
 * side of a region moved as one block; the rest of the block is then the minority that the test can name.
 *
 * ## Which side is at rest
 *
 * The integers hold the move of one side against the other.  Of a region that moved as one block the test names the smaller
 * side, whichever it is.  So before a named station is opened, the stations that stay held are asked together, by the slip test's
 * values over the stop (network/slip/HeldSide.hpp): are they at rest, or did they move by the same the other way?  The station
 * is opened where the first is likelier by one over the test's level.  Where the second is by as much, or neither, nobody is
 * opened for it: it keeps its position and gives up its links, as where the floor refuses, and the response's other routes ask
 * it again from the next epoch.  The held side is read once for each stop, at the first epoch after it; a station whose data come
 * back later is compared with that reading.  The values are right only with the change of the wet delay taken out
 * (@c network.cycle_slip.if_phase_td_wet_delay, which the loader asks for).  With broadcast clocks the satellites' parts are
 * decimetres, and little is decided.
 *
 * Not seen: a move under about four stated sigmas of the displacement (6 to 8 cm after an hour's stop); with GPS alone, a
 * receiver that restarted at a station of four arcs or fewer in a few cases of a hundred.
 */

#include "network/ar/RingFixStopTest.hpp"   // RingFixStopTestInput, RingFixStopMoved
#include "network/qc/StationOpen.hpp"       // StationOpenDecision
#include "network/slip/HeldSide.hpp"         // HeldSideFit

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;     // network/driver/Run.hpp
struct NetworkEpoch;   // network/driver/Epoch.hpp

/// The stations the test may ask at one epoch, and what the guards know of them.
struct RingFixStopAsk {
    std::map<int, StationOpenCandidate> facts;   ///< The stations asked: guards and frame membership.
    std::set<int> opened;                        ///< The stations route D opened at this epoch, with an arc under test.
    int    frame_stations{0};                    ///< The stations in the frame set.
    int    share{0};                             ///< The stations that share the level.
    double level{0.0};                           ///< One station's level.
};

/**
 * @brief The stations the test asks at this epoch.
 * @param run  The run (the knobs, the station table, the ring fix's record of the stop).
 * @param ep   The epoch (its clock).
 * @param arcs The arcs of the links under test, (station, satellite).
 * @return The stations; none with the key off, without the earthquake response or when all were asked at this stop.
 */
RingFixStopAsk networkRingFixStopStationsToAsk(const NetworkRun& run, const NetworkEpoch& ep,
                                               const std::vector<std::pair<int, std::string>>& arcs);

/**
 * @brief Completes the test's input for the stations asked: their lines of sight, their level and the known limit.
 *
 * The line of sight of an arc is that of the satellite's rows in its station's assembly.  An arc without one leaves its station
 * unasked.
 * @param run  The run (the knobs).
 * @param ep   The epoch (the stations' assemblies).
 * @param ask  The stations.
 * @param arcs The arcs, as the input numbers them.
 * @param in   The input. Written: asked, move, station_level, known_m.
 */
void networkRingFixStopAskStations(const NetworkRun& run, const NetworkEpoch& ep, const RingFixStopAsk& ask,
                                   const std::vector<std::pair<int, std::string>>& arcs, RingFixStopTestInput& in);

/// What the held side says of one station named as moved.
enum class RingFixStopSide {
    HeldSideAtRest,   ///< The held side is at rest: the station moved.
    HeldSideMoved,    ///< The held side moved by the same the other way: the station is at rest.
    Undecided,        ///< Neither answer is likelier by one over the level, or nothing could be asked.
};

/// The held side's answers at one epoch.
struct RingFixStopSides {
    std::map<int, std::pair<RingFixStopSide, double>> verdict;   ///< Station -> the answer and log10 of the ratio.
    /// Whether the held side is at rest against @p station.
    bool cleared(int station) const {
        const auto it = verdict.find(station);
        return it != verdict.end() && it->second.first == RingFixStopSide::HeldSideAtRest;
    }
    /// log10 of the ratio for @p station (0: not asked).
    double lg(int station) const {
        const auto it = verdict.find(station);
        return it == verdict.end() ? 0.0 : it->second.second;
    }
    /// The answer's name in the event of a station that is not cleared.
    const char* name(int station) const {
        const auto it = verdict.find(station);
        return it != verdict.end() && it->second.first == RingFixStopSide::HeldSideMoved ? "held_side_moved" : "undecided";
    }
    /// How many stations got the answer @p side.
    long long count(RingFixStopSide side) const {
        long long n = 0;
        for (const auto& [station, v] : verdict) n += v.first == side ? 1 : 0;
        return n;
    }
};

/**
 * @brief Asks the stations that stay held whether they are at rest, against each station the test named.
 *
 * At the first epoch after the stop the held side is read from the epoch's values over the stop, without the stations in
 * @p moved and without any other whose position is open, and kept in @p held for the stations that come back later.
 * @param run   The run (the stations' coordinates, their carried positions).
 * @param ep    The epoch (@c events.slip.stop_values).
 * @param moved The stations named, and those route D read, which are not asked about.
 * @param level The test's level.
 * @param held  The held side's displacement at this stop.  Written at the first epoch.
 * @return An answer for every station named; Undecided for all while the held side could not be read.
 */
RingFixStopSides networkRingFixStopAskSides(const NetworkRun& run, const NetworkEpoch& ep, const std::vector<RingFixStopMoved>& moved,
                                            double level, HeldSideFit& held);

/**
 * @brief Which of the stations named as moved are opened (a pure function).
 *
 * The response's own decision (@ref stationOpenDecide) on each statistic over its bar, without a least number of stations.
 * @param ask         The stations asked.
 * @param moved       Those named.
 * @param frame_floor The share of the frame's stations that stays in it.
 * @return The stations to open, the largest first, and the refusals.
 */
StationOpenDecision ringFixStopOpenings(const RingFixStopAsk& ask, const std::vector<RingFixStopMoved>& moved, double frame_floor);

/**
 * @brief Whether the test of the held integers asked a station at this epoch whether it moved.
 * @param run The run.
 * @param ep  The epoch.
 * @return True when it did: route A of the earthquake response then does not ask.
 */
bool networkRingFixStopAskedStations(const NetworkRun& run, const NetworkEpoch& ep);

}  // namespace GnssProcessor
