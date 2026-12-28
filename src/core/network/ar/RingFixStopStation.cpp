/**
 * @file RingFixStopStation.cpp
 * @brief A station that moved inside a stop of the whole network: who is asked, the level and the opening
 *        (include/network/ar/RingFixStopStation.hpp).
 */
#include "network/ar/RingFixStopStation.hpp"

#include "math/Coordinates.hpp"                // the axes of a station's move

#include "network/ar/RingFix.hpp"              // NetworkRingFix
#include "network/assembly/Contributions.hpp"  // RowTag, rowTagAt
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/Raim.hpp"                 // stationMisfitLevel
#include "network/slip/StationMove.hpp"        // stationMoveLevel
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <set>

namespace GnssProcessor {

RingFixStopAsk networkRingFixStopStationsToAsk(const NetworkRun& run, const NetworkEpoch& ep,
                                               const std::vector<std::pair<int, std::string>>& arcs) {
    RingFixStopAsk out;
    const NetworkRunContext& ctx = run.ctx;
    if (!ctx.carry.ring_fix || !ctx.carry.ring_fix->network_stop_test_stations || !ctx.knobs.station_open) return out;
    // ---- From the run and the epoch ----
    const RingFixStopState& S = ctx.carry.ring_fix->stop;
    const std::vector<NetStation>& stations = run.setup.stations;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    std::map<int, double> held;   // every station with a carried position
    for (std::size_t i = 0; i < stations.size(); ++i)
        if (net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos) != nullptr)
            held[static_cast<int>(i)] = 1.0;
    std::set<int> here;
    for (const auto& [station, sat] : arcs) here.insert(station);
    for (const StationOpenCandidate& c : stationOpenCandidates(ctx, stations, held, 0.0, now_s, out.frame_stations)) {
        if (c.open && here.count(c.station) != 0) {
            const net::StationPositionCarry* pc = net::get(ctx.entities.stations, StationId{c.station}, &net::StationState::pos);
            if (pc != nullptr && pc->opening && std::abs(pc->opening->open_s - now_s) <= 1e-6) out.opened.insert(c.station);
        }
        if (c.guarded || c.open) continue;
        ++out.share;
        if (here.count(c.station) != 0 && S.stations_asked.count(c.station) == 0) out.facts[c.station] = c;
    }
    // The stop's length and not the epoch's step: a station that comes back later is asked at the same level.
    out.level = stationMisfitLevel(stationMoveLevel(ctx.knobs.open_move_false_per_day, S.last_stop_s - S.last_from_s, /*readings=*/1),
                                   out.share, 1);
    return out;
}

void networkRingFixStopAskStations(const NetworkRun& run, const NetworkEpoch& ep, const RingFixStopAsk& ask,
                                   const std::vector<std::pair<int, std::string>>& arcs, RingFixStopTestInput& in) {
    if (ask.facts.empty() && ask.opened.empty()) return;
    // ---- From the run and the epoch ----
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    // ---- End of the bindings ----
    in.known_m = run.ctx.knobs.open_sigma_h_m;
    in.station_level = ask.level;
    in.move = Eigen::MatrixXd::Constant(static_cast<Eigen::Index>(arcs.size()), 3, std::numeric_limits<double>::quiet_NaN());
    for (std::size_t a = 0; a < arcs.size(); ++a) {
        const auto& [station, sat] = arcs[a];
        if ((ask.facts.count(station) == 0 && ask.opened.count(station) == 0) || static_cast<std::size_t>(station) >= asm_res.size()) continue;
        const StationAssembly& R = asm_res[static_cast<std::size_t>(station)];
        if (R.row_pos_enu.cols() != 3) continue;
        for (Eigen::Index row = 0; row < R.row_pos_enu.rows(); ++row) {
            const RowTag& tag = rowTagAt(R, row);
            if (tag.kind != ContributionKind::DataPhase || !tag.sat.valid() || net::satKey(tag.sat) != sat) continue;
            in.move.row(static_cast<Eigen::Index>(a)) = R.row_pos_enu.row(row);
            break;
        }
    }
    std::set<int> blind;   // a station of which an arc has no line of sight
    for (std::size_t a = 0; a < arcs.size(); ++a)
        if (!in.move.row(static_cast<Eigen::Index>(a)).allFinite()) blind.insert(arcs[a].first);
    for (const auto& [station, facts] : ask.facts)
        if (blind.count(station) == 0) in.asked.push_back(station);
    for (const int station : ask.opened)
        if (blind.count(station) == 0) in.opened.push_back(station);
}

RingFixStopSides networkRingFixStopAskSides(const NetworkRun& run, const NetworkEpoch& ep, const std::vector<RingFixStopMoved>& moved,
                                            double level, HeldSideFit& held) {
    // ---- From the run and the epoch ----
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<HeldSideValue>& values = ep.events.slip.stop_values;
    const net::StationTable& sta_rows = run.ctx.entities.stations;
    // ---- End of the bindings ----
    RingFixStopSides out;
    std::set<int> named;
    for (const RingFixStopMoved& s : moved) named.insert(s.station);
    if (!values.empty()) {
        std::vector<HeldSideValue> of_held;
        // Held: neither named nor open, whoever opened it and whenever, and with a carried position to be held at.
        std::copy_if(values.begin(), values.end(), std::back_inserter(of_held), [&](const HeldSideValue& v) {
            const net::StationPositionCarry* pc = net::get(sta_rows, StationId{v.station}, &net::StationState::pos);
            return named.count(v.station) == 0 && pc != nullptr && !pc->opening;
        });
        held = heldSideFit(of_held);
    }
    const double bar = -std::log10(level);
    for (const RingFixStopMoved& s : moved) {
        if (s.known) continue;
        const std::size_t i = static_cast<std::size_t>(s.station);
        double lg = 0.0;
        if (held.solved && i < stations.size())
            lg = heldSideLogRatio(held, -Coordinates::enuToEcef(s.joint_enu, Coordinates::ecefToLlh(stations[i].ecef)));
        out.verdict[s.station] = {lg >= bar    ? RingFixStopSide::HeldSideAtRest
                                  : lg <= -bar ? RingFixStopSide::HeldSideMoved
                                               : RingFixStopSide::Undecided, lg};
    }
    return out;
}

StationOpenDecision ringFixStopOpenings(const RingFixStopAsk& ask, const std::vector<RingFixStopMoved>& moved, double frame_floor) {
    std::vector<StationOpenCandidate> cands;
    for (const RingFixStopMoved& s : moved) {
        const auto f = ask.facts.find(s.station);
        if (f == ask.facts.end() || !(s.bar > 0.0)) continue;
        StationOpenCandidate c = f->second;
        c.stat = s.T / s.bar;
        c.counts = true;
        cands.push_back(c);
    }
    return stationOpenDecide(std::move(cands), 1.0, 1, ask.frame_stations, frame_floor);
}

bool networkRingFixStopAskedStations(const NetworkRun& run, const NetworkEpoch& ep) {
    const NetworkRingFix* rf = run.ctx.carry.ring_fix.get();
    return rf != nullptr && rf->network_stop_test_stations && rf->stop.last_asked_s >= 0.0
           && std::abs(rf->stop.last_asked_s - ep.clock.pl_now_s) <= 1e-6;
}

}  // namespace GnssProcessor
