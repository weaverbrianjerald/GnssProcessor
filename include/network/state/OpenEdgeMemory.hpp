#pragma once
/**
 * @file OpenEdgeMemory.hpp
 * @brief The edges that stand open at the end of an epoch, in the saved state, as lines of the station section.
 *
 * Something has left and its return is awaited; what is held meanwhile, and since when, is known to the run alone.
 *
 *  - @c OP,<satellite>,<surviving signal>,<parked signal>,<held value>,<parked value>,<pair, first>,<pair, second>: a satellite whose pinned pair of
 *    code biases has one leg left (network.code_pin_single_leg_hold).  Without the line the surviving bias is not held and walks: 6.5 mm an epoch at
 *    E18 on day 146, 0.20 m after 18 minutes.
 *  - @c OA,<station>,<last epoch it was there>,<epochs away>: a station that is away (network.coupling_absent_update).  Without it the horizon of what
 *    is carried for the station is counted from the stop.
 *  - @c OB,<station>,<satellite>,<last epoch index>,<epochs since a change>,<ever two bands>,<ever steady>,<counted>,<lost a band>,<n>,<reference band>...,
 *    <n>,<present band>...,<n>,<missing band>,<since epoch index>...: the band history of a line of sight (network/assembly/SignalIntegrity.hpp), written
 *    at its last epoch.  Without it a band lost before the stop is no loss, and its return no return.
 */

#include <iosfwd>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "network/state/Entities.hpp"

namespace GnssProcessor {

struct NetworkRun;

/// The lines, read, before they are put back.
struct OpenEdgeMemory {
    std::map<std::string, NetworkSbasis::CodePinLegEdge>                    pin_legs;   ///< By satellite.
    std::map<std::string, net::StationAbsentCarry>                          absent;     ///< By station.
    std::map<std::pair<std::string, std::string>, SignalIntegrityArc>       bands;      ///< By station and satellite.
};

/**
 * @brief Writes the lines.
 * @param run The run, after an epoch.
 * @param os  The section being written.
 * @return The lines written.
 */
long long openEdgeMemoryWrite(const NetworkRun& run, std::ostream& os);

/// @brief Whether a line is one of them.
/// @param tag The line's first field.
/// @return True for @c OP, @c OA and @c OB.
bool isOpenEdgeMemoryLine(const std::string& tag);

/**
 * @brief Reads one line.
 * @param f The line's fields.
 * @param m Written: what is read so far, untouched by a malformed line.
 * @return False when the line is malformed.
 */
bool openEdgeMemoryRead(const std::vector<std::string>& f, OpenEdgeMemory& m);

/**
 * @brief Puts the open edges back, before the first epoch.
 * @param run Written: the satellites' single-leg edges, the stations' absences, the lines of sight's band histories (a station this run does not have
 *            is left out).
 * @param m   What was read.
 * @return The edges and histories put back.
 */
long long openEdgeMemoryRestore(NetworkRun& run, const OpenEdgeMemory& m);

}  // namespace GnssProcessor
