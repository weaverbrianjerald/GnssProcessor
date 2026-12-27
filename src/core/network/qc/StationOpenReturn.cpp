// Route A at the first epoch after a stop of the network (network.station_open_return_position): see
// network/qc/StationOpenReturn.hpp.

#include "network/qc/StationOpenReturn.hpp"

#include "filter/InnovationIdentification.hpp"   // chiSquareUpperQuantile
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"           // NetStation, StationAssembly
#include "network/driver/SetupResult.hpp"
#include "network/qc/Congruence.hpp"             // CongruenceSolve, networkCongruenceSolveStation
#include "network/qc/Raim.hpp"                   // stationMisfitLevel
#include "network/slip/StationMove.hpp"          // stationMoveLevel
#include "network/state/Entities.hpp"             // the station's position record
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"              // SyncedEpoch (the event's time)

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace GnssProcessor {

namespace {

/// The stations an event lists: the largest statistics over their bars.
constexpr std::size_t kListed = 12;

}  // namespace

int stationReturnStatistic(const CongruenceSolve& solve, double known_m, double& stat) {
    stat = 0.0;
    if (!solve.ok || !(known_m > 0.0)) return 0;
    const double least = 1.0 / (known_m * known_m);
    int n = 0;
    for (int k = 0; k < 3; ++k) {
        const double info = solve.eval(k);
        if (!(info > least) || !std::isfinite(info)) continue;
        const double along = solve.evec.col(k).dot(solve.delta);
        stat += info * along * along;
        ++n;
    }
    return n;
}

StationReturnDecision stationReturnDecide(const std::vector<StationReturnReading>& readings, double share, int group_min,
                                          int frame_stations, double frame_floor) {
    StationReturnDecision out;
    for (const StationReturnReading& r : readings)
        if (r.directions > 0 && !r.guarded && !r.open) ++out.asked;
    if (out.asked == 0 || !(share > 0.0)) return out;
    out.level_group = stationMisfitLevel(0.5 * share, out.asked, group_min);
    out.level_alone = stationMisfitLevel(0.5 * share, out.asked, 1);

    // Each statistic over its own bar: a value of 1 and more is over it, whatever the number of directions.
    const auto against = [&](double level, std::map<int, double>& needed) {
        std::vector<StationOpenCandidate> cands;
        needed.clear();
        for (const StationReturnReading& r : readings) {
            if (r.directions <= 0) continue;
            const double bar = level < 1.0 ? chiSquareUpperQuantile(level, r.directions) : 0.0;
            StationOpenCandidate c;
            c.station  = r.station;
            c.stat     = bar > 0.0 ? r.stat / bar : 0.0;
            c.guarded  = r.guarded;
            c.open     = r.open;
            c.in_frame = r.in_frame;
            cands.push_back(c);
            needed[r.station] = bar;
        }
        return cands;
    };
    for (const StationReturnReading& r : readings)
        if (r.directions > 0) out.stat[r.station] = r.stat;
    out.open = stationOpenDecide(against(out.level_group, out.needed), 1.0, group_min, frame_stations, frame_floor);
    if (out.open.group) return out;

    std::map<int, double> needed_alone;
    const StationOpenDecision one =
        stationOpenDecide(against(out.level_alone, needed_alone), 1.0, 1, frame_stations, frame_floor);
    if (!one.group) return out;   // the group's reading stands for the counts: nobody is opened
    out.open   = one;
    out.alone  = true;
    out.needed = std::move(needed_alone);
    return out;
}

bool networkStationOpenAsksPosition(const NetworkRun& run, const NetworkEpoch& ep) {
    const NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_open || !ctx.knobs.open_return) return false;
    const double last_stop_s = ctx.carry.stop_return.last_stop_s;
    return last_stop_s >= 0.0 && std::abs(last_stop_s - ep.clock.pl_now_s) <= 1e-6;
}

StationReturnDecision networkStationOpenAtReturn(NetworkRun& run, const NetworkEpoch& ep, const std::vector<int>& est_index_of,
                                                 const Eigen::VectorXd& x_s, const NetworkEstimator::Datum& shared_datum) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const double now_s = ep.clock.pl_now_s;
    const double share = stationMoveLevel(ctx.knobs.open_move_false_per_day, ep.clock.dt, /*readings=*/1);
    StationOpenCounters& c = ctx.carry.station_open.counters;   // written
    // ---- End of the bindings ----
    ++c.r_epochs;
    std::vector<StationReturnReading> readings;
    std::map<int, double> stat;
    Eigen::MatrixXd cov_free;
    bool solved = true;   // the solve's covariance is at hand; without it no station can be asked
    try { cov_free = est.datumFrameSharedCov(shared_datum); }
    catch (...) { solved = false; }
    int absent = 0;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) {
            const net::StationPositionCarry* pc =
                net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
            if (pc != nullptr && pc->first_s >= 0.0) ++absent;   // held before the stop, and not in this epoch's solve
            continue;
        }
        if (!solved) continue;
        const CongruenceSolve s = networkCongruenceSolveStation(est, static_cast<std::size_t>(est_index_of[i]), asm_res[i],
                                                                x_s, cov_free);
        StationReturnReading r;
        r.station    = static_cast<int>(i);
        r.directions = stationReturnStatistic(s, ctx.knobs.open_sigma_h_m, r.stat);
        r.offset_enu = -s.delta;   // the screen's offset is the held coordinate's error
        if (r.directions == 0) {
            ++c.r_no_direction;
            continue;
        }
        readings.push_back(r);
        stat[r.station] = r.stat;
    }
    // Which of them are in their first minutes, open already or in the frame.
    int frame_n = 0;
    std::map<int, StationOpenCandidate> facts;
    for (const StationOpenCandidate& f : stationOpenCandidates(ctx, stations, stat, 0.0, now_s, frame_n)) facts[f.station] = f;
    for (StationReturnReading& r : readings) {
        const StationOpenCandidate& f = facts[r.station];
        r.guarded  = f.guarded;
        r.open     = f.open;
        r.in_frame = f.in_frame;
    }
    StationReturnDecision d =
        stationReturnDecide(readings, share, ctx.knobs.open_group_min, frame_n, ctx.knobs.open_frame_floor);
    c.r_asked += d.asked;
    c.r_absent += absent;
    c.a_cold += d.open.cold;
    if (d.open.group) {
        if (d.alone) {
            c.r_alone += static_cast<long long>(d.open.open.size());
        } else {
            ++c.r_groups;
            ++c.a_groups;
            c.a_group_max = std::max(c.a_group_max, d.open.held_at_bar);
        }
    }

    std::sort(readings.begin(), readings.end(), [&d](const StationReturnReading& a, const StationReturnReading& b) {
        const auto over = [&d](const StationReturnReading& r) {
            const auto it = d.needed.find(r.station);
            return it != d.needed.end() && it->second > 0.0 ? r.stat / it->second : 0.0;
        };
        const double x = over(a), y = over(b);
        return x != y ? x > y : a.station < b.station;
    });
    std::string listed;
    for (std::size_t k = 0; k < std::min(kListed, readings.size()); ++k) {
        const StationReturnReading& r = readings[k];
        const auto it = d.needed.find(r.station);
        const double needed = it != d.needed.end() ? it->second : 0.0;
        listed += fmt::format("{}{}:{:.1f}/{}/{:.1f}({:.3f},{:.3f},{:.3f}){}", listed.empty() ? "" : "+",
                              stations[static_cast<std::size_t>(r.station)].name, r.stat, r.directions, needed,
                              r.offset_enu.x(), r.offset_enu.y(), r.offset_enu.z(),
                              needed > 0.0 && r.stat >= needed ? "*" : "");
    }
    run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_return", "", "", static_cast<double>(d.open.held_at_bar),
                         static_cast<double>(ctx.knobs.open_group_min), !d.open.group ? "none" : d.alone ? "alone" : "group",
                         fmt::format("route=A;asked={};absent={};level_group={:.3g};level_alone={:.3g};"
                                     "statistic/directions/needed(offset_enu_m)={}",
                                     d.asked, absent, d.level_group, d.level_alone, listed));
    return d;
}

void networkStationOpenReturnLost(NetworkRun& run, const NetworkEpoch& ep, const StationReturnDecision& d) {
    ++run.ctx.carry.station_open.counters.r_lost;
    std::string names;
    for (const int s : d.open.open)
        names += (names.empty() ? "" : "+") + run.setup.stations[static_cast<std::size_t>(s)].name;
    run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_return", "", "", static_cast<double>(d.open.held_at_bar),
                         static_cast<double>(run.ctx.knobs.open_group_min), "group_left",
                         fmt::format("route=A;cause=solve_failed;stations={}", names));
}

}  // namespace GnssProcessor
