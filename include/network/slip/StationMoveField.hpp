#pragma once
/**
 * @file StationMoveField.hpp
 * @brief A smooth field of displacements read over a stop of the network: its place in route D of the earthquake response
 *        (@c network.station_open_move_field).
 *
 * Route D reads each station by itself, and over an hour's stop one station does not show a move of 5 cm.  math/FieldRead.hpp has the
 * model: neighbours moved alike, each by its own amount.  It takes the place of the reading by groups
 * (network/slip/StationMoveBlock.hpp, whose input it shares): over a stop one of the two reads, never both.
 *
 * Read once for each stop, at the network's first epoch after it, on the values that the unit has formed
 * (@ref EpochEvents, @c slip.stop_values).  There is no response of its own.  A station shown to have moved enters route D's readings
 * as read, with the displacement the field gives it (@ref stationMoveTakeField); route D asks the guards and the frame's floor, opens
 * it and follows it until it settles.  These stations do not start route B's window (network/qc/StationOpen.hpp): the field has asked
 * every station already.
 *
 * Only in a dense network (@ref fieldNetwork).  Elsewhere nothing is read and routes A to D stay as they are: a line at the run's
 * start (@ref networkStationMoveFieldArm), an event and a counter at each stop say so.  The line judges the roster; each stop
 * judges again, from the stations that have values over it.  A stop after which nobody has one writes its event and its counter too.
 *
 * Where it names more stations than the frame's floor lets leave (@ref networkStationOpenFloorAsk) it stands back: nobody is handed over,
 * the routes answer as without the key, and an event (@c field_stands_back) and a counter say so.
 *
 * A stop is read when it is longer than the ring fix's bound for a held link's gap (900 s): route D's copies of the detectors are made
 * above it (network/slip/StopReturn.hpp).  A shorter one is not read; the run's first line names the length.
 *
 * The two edges: the opening is route D's event at this epoch, beside one @c field_read event and one @c field_station event for each
 * station that moved or stands alone; the way back is route D's own (the opened sigmas, the settling, the return into the frame).
 *
 * With @c network.station_open_field_place a stop that moved a large share of the stations is answered by opening every one of them about its
 * new place, without the floor (network/slip/StationMovePlace.hpp).
 *
 * The stations shown to stand at their places (@c FieldStationVerdict::AtRest) are named in the event and counted; the frame's floor
 * does not read them yet.
 */

#include "math/FieldRead.hpp"
#include "network/slip/StationMove.hpp"    // StationMoveReading

#include <Eigen/Dense>

#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkInjectState;
struct NetworkRunTraces;
struct NetStation;
struct StationMoveBlockInput;
struct GnssTime;

/**
 * @brief Puts the displacement that a field gives a station into its reading, as if route D had read it
 *        (@ref stationMoveTakeBlock).
 * @param r    Written: its decision.
 * @param ecef The station (m).
 * @param s    What was read of it.
 */
void stationMoveTakeField(StationMoveReading& r, const Eigen::Vector3d& ecef, const FieldStationRead& s);

/**
 * @brief Falsifies the reading of a stop as the staged @c field_misread events of @c network.inject say; no-op without one.
 *
 * Each event's vector is added to its station's estimate.  Where the station was not read (nothing moved: nobody is) it is taken as read and moved
 * by that vector, at the event's stated sigma, and the stop as one with a field.  An event of a station without values over the stop does not fire.
 * @param r        The reading; written.
 * @param in       What it was read from (the stations' places in the roster).
 * @param stations The roster.
 * @param inject   The injector's state: the staged events, their ledger (written).
 * @param traces   The event trace (INJECT @c field_misread).
 * @param time     The epoch's time.
 */
void stationMoveFieldMisread(FieldReading& r, const StationMoveBlockInput& in, const std::vector<NetStation>& stations, NetworkInjectState& inject,
                             NetworkRunTraces& traces, const GnssTime& time);

/**
 * @brief Says at the run's start whether the network is dense enough for @c network.station_open_move_field; no-op without the key.
 * @param run The run (its stations' coordinates).
 */
void networkStationMoveFieldArm(NetworkRun& run);

}  // namespace GnssProcessor
