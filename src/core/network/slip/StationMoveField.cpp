/**
 * @file StationMoveField.cpp
 * @brief A smooth field of displacements read over a stop: the hand-over to route D and the run-start line
 *        (network/slip/StationMoveField.hpp).
 */
#include "network/slip/StationMoveField.hpp"

#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"           // the shortest stop that is read
#include "network/carry/Inject.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"   // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/slip/StationMoveBlock.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <vector>

namespace GnssProcessor {

void stationMoveTakeField(StationMoveReading& r, const Eigen::Vector3d& ecef, const FieldStationRead& s) {
    const Coordinates::Llh llh = Coordinates::ecefToLlh(ecef);
    stationMoveTakeBlock(r, Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad) * s.move, s.evidence, s.needed, StationMoveReadBy::Field);
}

void stationMoveFieldMisread(FieldReading& r, const StationMoveBlockInput& in, const std::vector<NetStation>& stations, NetworkInjectState& inject,
                             NetworkRunTraces& traces, const GnssTime& time) {
    for (const InjectFieldMisread& e : inject.field_misread_now) {
        const auto here = std::find_if(in.station.begin(), in.station.end(),
                                       [&](int i) { return stations[static_cast<std::size_t>(i)].name == e.station; });
        if (here == in.station.end()) continue;   // it did not fire: the run's end says so
        const int  k   = static_cast<int>(here - in.station.begin());
        const Eigen::Vector3d d(e.enu_m[0], e.enu_m[1], e.enu_m[2]);
        const auto own = std::find_if(r.read.begin(), r.read.end(), [k](const FieldStationRead& s) { return s.station == k; });
        const bool was_read = own != r.read.end();
        if (was_read) {
            own->move += d;
        } else {
            FieldStationRead s;
            s.station        = k;
            s.verdict        = FieldStationVerdict::Moved;
            s.move           = d;
            s.sigma_across_m = e.sigma_m;
            r.read.push_back(s);
            r.verdict = FieldVerdict::Moved;
        }
        ++inject.n_applied[e.ev_index];
        inject.onset_logged[e.ev_index] = true;
        ++inject.fired_by_kind["field_misread"];
        traces.emitEvent(time, "INJECT", "field_misread", "", e.station, d.norm(), std::nullopt, "injected",
                         fmt::format("east_m={:.4f};north_m={:.4f};up_m={:.4f};was_read={}", d.x(), d.y(), d.z(), was_read ? 1 : 0));
    }
    inject.field_misread_now.clear();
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
