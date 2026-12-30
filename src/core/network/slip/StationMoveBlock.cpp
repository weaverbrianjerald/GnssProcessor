/**
 * @file StationMoveBlock.cpp
 * @brief Neighbours read together over a stop: the patch scan's input and the hand-over to route D
 *        (network/slip/StationMoveBlock.hpp).
 */
#include "network/slip/StationMoveBlock.hpp"

#include "common/PppObservation.hpp"
#include "math/Coordinates.hpp"
#include "network/driver/RunTypes.hpp"   // NetStation

#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

namespace GnssProcessor {

StationMoveBlockInput stationMoveBlockInput(const std::vector<HeldSideValue>& values, const StationMoveReadings& read,
                                            const std::vector<std::vector<PppObservation>>& modeled,
                                            const std::vector<NetStation>& stations, double length_s) {
    StationMoveBlockInput out;
    out.in.length_s = length_s;

    // The noise of every arc that route D has a row or a reference of.
    std::map<std::pair<int, std::string>, double> sigma;
    for (const auto& [s, r] : read.station) {
        for (const StationMoveChain& c : r.in.chains)
            if (c.first) sigma[{s, c.ref_sat}] = c.ref_sigma_m;
        for (const StationMoveRow& row : r.in.rows)
            if (r.in.chains[static_cast<std::size_t>(row.chain)].first) sigma[{s, row.sat}] = row.sigma_m;
    }

    std::map<int, int> place;           // roster index -> place in the input
    std::map<int, Eigen::Matrix3d> axes;   // east, north, up of a station as rows
    std::map<std::string, int> satellite;
    for (const HeldSideValue& v : values) {
        const std::size_t u = static_cast<std::size_t>(v.station);
        const auto sit = sigma.find({v.station, v.sat});
        if (u >= stations.size() || u >= modeled.size() || v.sat.empty() || sit == sigma.end() || !(sit->second > 0.0)) continue;
        double mapping = 0.0;
        for (const PppObservation& o : modeled[u])
            if (o.satellite == v.sat) { mapping = o.mf_w; break; }
        if (!(mapping > 0.0) || !std::isfinite(v.value_m) || !v.los.allFinite()) continue;
        const auto [pit, fresh] = place.try_emplace(v.station, static_cast<int>(out.station.size()));
        if (fresh) {
            const Coordinates::Llh llh = Coordinates::ecefToLlh(stations[u].ecef);
            axes[v.station] = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad).transpose();
            out.station.push_back(v.station);
            out.in.position.push_back(stations[u].ecef);
        }
        PatchArc a;
        a.station       = pit->second;
        a.satellite     = satellite.try_emplace(v.sat, static_cast<int>(satellite.size())).first->second;
        a.constellation = static_cast<unsigned char>(v.sat.front());
        a.value_m       = v.value_m;
        a.design        = -(axes.at(v.station) * v.los);
        a.mapping       = mapping;
        a.sigma_m       = sit->second;
        out.in.arcs.push_back(a);
    }
    return out;
}

void stationMoveTakeBlock(StationMoveReading& r, const Eigen::Vector3d& d_ecef, double stat, double bar, StationMoveReadBy by) {
    StationMoveFit f = stationMoveFitAt(r.in, d_ecef);
    for (int k = 0; k < kStationMoveMaxLeftOut && f.worst > 1.0; ++k) {
        StationMoveOut out = f.out;
        if (!stationMoveLeaveOneMore(r.in, f, out)) break;
        f = stationMoveFitAt(r.in, d_ecef, out);
    }
    r.say       = {};
    r.say.fit   = std::move(f);
    r.say.stat  = stat;
    r.say.bar   = bar;
    r.say.cause = StationMoveCause::None;
    r.say.by    = by;
}

}  // namespace GnssProcessor
