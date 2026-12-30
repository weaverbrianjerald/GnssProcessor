#pragma once
/**
 * @file StationMoveBlock.hpp
 * @brief Neighbours read together over a stop of the network: the bridge between the slip test's values and the patch scan, and
 *        the hand-over to route D of the earthquake response (@c network.station_open_move_block).
 *
 * A form for dense networks.  Route D reads each station by itself, and over an hour's stop one station does not show a move of
 * 5 cm.  Stations whose neighbours are at most 1,000 km away share the satellites' parts and much of the weather, and together
 * they do (math/PatchScan.hpp has the rule).  Where stations are further apart nothing is read, and routes A to D stay as they are.
 *
 * Read once for each stop, at the network's first epoch after it, on the values that the unit has formed
 * (@ref EpochEvents, @c slip.stop_values).  There is no response of its own.  A station named here enters route D's readings as read,
 * with its group's displacement in place of its own (@ref stationMoveTakeBlock); route D asks the guards and the frame's floor,
 * opens it and follows it until it settles.  What counts is who is opened: over a stop route D keeps and restarts no arc, the
 * values left with that displacement held are dropped, and the test of the held integers after the stop
 * (network/ar/RingFixStopTest.hpp) reads each opened station's move anew.
 *
 * The two edges: the opening is route D's event at this epoch, beside one @c block_read event a group and one @c block_station event
 * for each station of a group that is not the one at rest; the way back is route D's own (the opened sigmas, the settling, the
 * return into the frame).
 */

#include "math/PatchScan.hpp"
#include "network/slip/HeldSide.hpp"       // HeldSideValue
#include "network/slip/StationMove.hpp"    // StationMoveReading(s)

#include <Eigen/Dense>

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetStation;
struct PppObservation;

/// The patch scan's input, and what its numbers stand for.
struct StationMoveBlockInput {
    PatchInput       in;
    std::vector<int> station;   ///< Per station of the input its index in the roster.
};

/**
 * @brief The values over a stop as the patch scan takes them.
 *
 * The arc's noise is the slip test's own scale from route D's reading of the station.  An arc without one, without a line of
 * sight or without a mapping function takes no part.
 * @param values   The values over the stop, the known wet delay's change out.
 * @param read     Route D's readings of the same values.
 * @param modeled  The epoch's modelled rows by station (the wet mapping functions).
 * @param stations The roster (coordinates).
 * @param length_s The stop's length (s).
 * @return The input; empty without values.
 */
StationMoveBlockInput stationMoveBlockInput(const std::vector<HeldSideValue>& values, const StationMoveReadings& read,
                                            const std::vector<std::vector<PppObservation>>& modeled,
                                            const std::vector<NetStation>& stations, double length_s);

/**
 * @brief Puts a displacement read with its neighbours into a station's reading, as if route D had read it.
 *
 * The rows are read again with that displacement held; an arc or a reference that then stands over its own bar slipped as well
 * and is left out, the worst first, at most @ref kStationMoveMaxLeftOut.
 * @param r      Written: its decision.
 * @param d_ecef The displacement, Earth-fixed (m).
 * @param stat   The evidence, in powers of ten.
 * @param bar    What it had to reach.
 * @param by     What it was read from.
 */
void stationMoveTakeBlock(StationMoveReading& r, const Eigen::Vector3d& d_ecef, double stat, double bar,
                          StationMoveReadBy by = StationMoveReadBy::Block);

}  // namespace GnssProcessor
