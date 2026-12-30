/**
 * @file StationMoveField.cpp
 * @brief A smooth field of displacements read over a stop: the hand-over to route D and the run-start line
 *        (network/slip/StationMoveField.hpp).
 */
#include "network/slip/StationMoveField.hpp"

#include "math/Coordinates.hpp"
#include "network/ar/RingFix.hpp"           // the shortest stop that is read
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"   // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/slip/StationMoveBlock.hpp"
#include "network/state/RunContext.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <vector>

namespace GnssProcessor {

void stationMoveTakeField(StationMoveReading& r, const Eigen::Vector3d& ecef, const FieldStationRead& s) {
    const Coordinates::Llh llh = Coordinates::ecefToLlh(ecef);
    stationMoveTakeBlock(r, Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad) * s.move, s.evidence, s.needed, StationMoveReadBy::Field);
}

void networkStationMoveFieldArm(NetworkRun& run) {
    if (!run.ctx.knobs.open_move_field) return;
    std::vector<Eigen::Vector3d> position;
    for (const NetStation& s : run.setup.stations) position.push_back(s.ecef);
    const FieldNetwork network = fieldNetwork(position);
    if (network.dense)
        run.log->info("Network (a field read over a stop): the network is DENSE: {} of its {} stations have {} others within {:g} km and are "
                      "read.  Each stop judges this again, from the stations that have values over it.", network.count, position.size(), kFieldNear, kFieldReachM / 1000.0);
    else
        run.log->warn("Network (a field read over a stop): the network is NOT DENSE: {} of its {} stations have {} others within {:g} km "
                      "({} and {:g} percent are needed).  Each stop judges this again, from the stations that have values over it; where they "
                      "are not dense nothing is read, and the routes stay as without the key.",
                      network.count, position.size(), kFieldNear, kFieldReachM / 1000.0, kFieldStations, 100.0 * kFieldDenseShare);
    if (const NetworkRingFix* rf = run.ctx.carry.ring_fix.get())
        run.log->info("Network (a field read over a stop): a stop is read when it is longer than {:g} s; a shorter one is not read and leaves "
                      "no event.", std::max(rf->network_stop_s, rf->max_gap_s));
}

}  // namespace GnssProcessor
