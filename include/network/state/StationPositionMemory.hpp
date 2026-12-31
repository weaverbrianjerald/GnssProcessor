#pragma once
/**
 * @file StationPositionMemory.hpp
 * @brief The stations' learned positions, as a section of its own in the saved state.
 *
 * With @c network.station_position_prior every station carries the offset of its antenna from the coordinate it is held at
 * (net::StationPositionCarry).  In a quiet network the offsets are millimetres.  After an earthquake they are the move itself: a resumed
 * network that began them at 0 put every moved station back at its old place, held to a millimetre, and gave up the right integers that
 * spoke against it.  So every state of a run with the prior holds this section, whatever else the state holds, and every resume into such
 * a run puts it back.  No key.
 *
 * The section, verbatim lines between @c PSMEM,v1 and @c PSEND:
 *  - @c PQ,<kind>,<sat>,<signal>,<n>,<m>,<trig>,<layer>,<value>,<variance>, the satellite parameters the regressions speak of, numbered
 *    from 0 in the order of the lines (NetworkStateSnapshot::CouplingCol);
 *  - per station @c PS,<station>,<x>,<y>,<z>,<re-born at>,<re-births>,<first harvest>,<last under the screen's bar>,<re-birth sigmas e,n,u>:
 *    the coordinate the offsets are stated about (ECEF, m) and what the station keeps beside them;
 *  - per axis @c PA,<station>,<0 east, 1 north, 2 up>,<offset>,<variance>,<last seen>,<first variance>,<n>,<n pairs of a parameter's number
 *    and its coefficient>;
 *  - @c PO,<station>,<the fields of net::StationPositionOpening in their order>, its last opening by the earthquake response.
 *  - @c PP,<station>,<the fields of net::StationPositionGiven in their order>, after @c PO, only where that opening was about a given place;
 *    its last three (@c old_sigma_enu) only where an earlier opening still stood.
 *
 * The offset belongs to the coordinate: where this run holds the station elsewhere (its configured coordinate was corrected between the two
 * runs), the offsets take up the difference, so the antenna stays where it was.  A station with a damaged line begins anew, alone.
 */

#include <string>

namespace GnssProcessor {

struct NetworkRun;

/**
 * @brief The section of this run's stations.
 * @param run        The run, after an epoch.
 * @param n_stations Written: the stations in the section.
 * @return The section; empty without the position prior.
 */
std::string networkStationPositionMemoryWrite(const NetworkRun& run, long long& n_stations);

/**
 * @brief Put the staged section back, before the first epoch and after the station memory, which moves adopted coordinates (a no-op without
 *        a section or without the position prior).
 * @param[in,out] run The run; writes the stations' positions and the counters, and consumes the staged text.
 */
void networkStationPositionMemoryRestore(NetworkRun& run);

}  // namespace GnssProcessor
