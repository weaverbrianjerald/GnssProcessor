/**
 * @file ClockFollow.cpp
 * @brief The held satellite clock follows the step that the network reads from its phases (network/solve/ClockFollow.hpp).
 */

#include "network/solve/ClockFollow.hpp"

#include "common/GnssIdentity.hpp"            // systemOfSat, rinexLetter
#include "math/StudentT.hpp"                  // logIncompleteBeta (the tail of F)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/qc/RobustStats.hpp"         // medianMidMean
#include "network/runend/RunEnd.hpp"
#include "network/solve/ClockStepMove.hpp"    // moveSatelliteClocks
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"           // SyncedEpoch

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace GnssProcessor {

ClockOwnMotion clockOwnMotion(const std::vector<net::ClockFollowPast>& past, double level) {
    ClockOwnMotion out;
    double se2 = 0.0, free = 0.0, epochs = 0.0;
    std::vector<double> sizes;
    for (const net::ClockFollowPast& p : past) {
        se2    += p.se_m * p.se_m;
        free   += p.se_free;
        epochs += p.epochs;
        sizes.push_back(std::abs(p.step_m) / std::sqrt(p.epochs));
    }
    if (past.empty() || !(se2 > 0.0) || !(free > 0.0)) return out;
    const double m = static_cast<double>(past.size());
    out.reading_m2 = se2 / m;
    const double held = 3.0 * std::max(1.4826 * medianMidMean(sizes), std::sqrt(out.reading_m2));
    double sum2 = 0.0;
    for (const net::ClockFollowPast& p : past) {
        const double size = std::min(std::abs(p.step_m), held * std::sqrt(p.epochs));
        sum2 += size * size;
    }
    const double ratio = sum2 / se2;
    // The upper tail of F with m and `free` degrees of freedom.
    out.tail     = std::exp(StudentT::logIncompleteBeta(0.5 * free, 0.5 * m, free / (free + m * ratio)));
    out.restless = out.tail < level && ratio > 1.0;
    if (out.restless) out.var_m2 = (sum2 - se2) / epochs;
    return out;
}

double clockFollowCenter(const std::vector<ClockFollowReading>& readings) {
    std::vector<std::pair<double, double>> value;   // step, weight
    double total = 0.0;
    for (const ClockFollowReading& r : readings) {
        const double size = std::sqrt(r.own.var_m2 * r.epochs + r.se_m * r.se_m);
        if (!(size > 0.0)) continue;
        value.emplace_back(r.step_m, 1.0 / size);
        total += value.back().second;
    }
    if (value.empty()) return 0.0;
    std::sort(value.begin(), value.end());
    double below = 0.0;
    for (std::size_t k = 0; k < value.size(); ++k) {
        below += value[k].second;
        if (below > 0.5 * total) return value[k].first;
        if (below == 0.5 * total) return 0.5 * (value[k].first + value[std::min(k + 1, value.size() - 1)].first);
    }
    return value.back().first;
}

ClockFollowAnswer clockFollowAnswer(const ClockFollowReading& reading, ClockFollowForm form) {
    ClockFollowAnswer out;
    const double own2 = reading.own.var_m2 * reading.epochs;
    if (!reading.own.restless || !(own2 > 0.0) || !clockFollowActs(form)) return out;
    if (form == ClockFollowForm::Own) {
        out.tie_m2 = own2;
        return out;
    }
    const double s2   = reading.se_m * reading.se_m;
    const double gain = own2 / (own2 + s2);
    out.move_m = gain * reading.step_m;
    out.tie_m2 = gain * s2;
    return out;
}

double clockTieNoise(double today_m2, const net::SatTable& sats, const std::string& sat) {
    const double* const own = net::getSat(sats, sat, &net::SatelliteState::clock_follow_tie_m2);
    return own != nullptr ? std::max(today_m2, *own) : today_m2;
}

void networkClockFollow(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written
    NetworkRunTraces& traces = run.traces;
    ClockFollowCounters& cnt = ctx.counters;          // written
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double dt = ep.clock.dt;
    const std::map<std::string, SatelliteStepRead>& read = ep.events.slip.clock_follow_read;
    const std::map<std::string, EpochEvents::Slip::SatelliteStepSeen>& seen = ep.events.slip.sat_step_seen;
    // ---- End of the bindings ----
    const ClockFollowForm form = ctx.knobs.clock_follow;
    if (form == ClockFollowForm::Off) return;
    const bool acts = clockFollowActs(form);
    net::dropAll(entities.sats, &net::SatelliteState::clock_follow_tie_m2);   // last epoch's
    net::dropAll(entities.sats, &net::SatelliteState::clock_follow_moved);
    net::dropAll(entities.constellations, &net::ConstellationState::clock_follow_pivot_m2);
    const std::optional<double> before_s = ctx.carry.clock_steps_s;
    const double before_dt  = ctx.carry.clock_steps_dt_s;
    const double regular_dt = before_dt > 0.0 ? std::min(dt, before_dt) : dt;   // across a stop of the network this epoch's is longer
    std::map<System, std::string> pivot_of;
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pinned) { pivot_of[sys] = pinned.first; });

    std::map<System, std::vector<ClockFollowReading>> by_system;
    for (const auto& [sat, s] : read) {
        ClockFollowReading r;
        r.sat      = sat;
        r.step_m   = s.step_m;
        r.se_m     = s.se_m;
        r.se_free  = s.se_free;
        r.since_s  = s.since_s;
        r.stations = s.n;
        r.epochs   = regular_dt > 0.0 ? std::max(1.0, (now_s - s.since_s) / regular_dt) : 1.0;
        if (const auto* past = net::getSat(entities.sats, sat, &net::SatelliteState::clock_follow_past))
            r.own = clockOwnMotion(*past, kClockFollowLevel);
        by_system[systemOfSat(sat)].push_back(std::move(r));
    }
    if (!by_system.empty()) ++cnt.cfs_epochs;

    std::map<std::string, double> move;           // the steps the held values move by, all in one walk below
    std::set<std::string>         late, moved_pivots;
    const auto tie = [&](System sys, const std::string& sat, double tie_m2) {   // the reference clock's goes into all the others
        const auto pit = pivot_of.find(sys);
        if (pit != pivot_of.end() && pit->second == sat) net::put(entities.constellations, sys, &net::ConstellationState::clock_follow_pivot_m2) = tie_m2;
        else                                             net::putSat(entities, sat, &net::SatelliteState::clock_follow_tie_m2) = tie_m2;
    };
    for (auto& [sys, readings] : by_system) {
        const double center = clockFollowCenter(readings);
        const auto   pit    = pivot_of.find(sys);
        for (ClockFollowReading& r : readings) {
            r.step_m -= center;
            ++cnt.cfs_read;
            if (r.own.restless) ++cnt.cfs_restless;
            const bool* const was = net::getSat(entities.sats, r.sat, &net::SatelliteState::clock_follow_restless);
            if ((was != nullptr && *was) != r.own.restless) {   // an edge
                ++cnt.cfs_edges;
                traces.emitEvent(t, "CLK_ANCHOR", r.own.restless ? "clock_restless" : "clock_quiet", r.sat, "", std::sqrt(r.own.var_m2),
                                 std::sqrt(r.own.reading_m2), acts ? "tie" : "noted", fmt::format("tail={:.2e};stations={}", r.own.tail, r.stations));
            }
            net::putSat(entities, r.sat, &net::SatelliteState::clock_follow_restless) = r.own.restless;

            // A step that its stations do not share is theirs, not the clock's: no value moves by it.
            const auto              at       = seen.find(r.sat);
            const bool              split    = r.own.restless && at != seen.end() && at->second.split;
            const ClockFollowAnswer a        = clockFollowAnswer(r, split && acts ? ClockFollowForm::Own : form);
            const bool              is_pivot = pit != pivot_of.end() && pit->second == r.sat;
            if (split) ++cnt.cfs_split;
            if (a.tie_m2 > 0.0) tie(sys, r.sat, a.tie_m2);
            if (a.move_m != 0.0) {
                move[r.sat] = a.move_m;
                net::putSat(entities, r.sat, &net::SatelliteState::clock_follow_moved) = true;
                if (before_s && r.since_s < *before_s) late.insert(r.sat);
                if (is_pivot) moved_pivots.insert(r.sat);
            }
            if (traces.clock_follow_trace.is_open())
                traces.clock_follow_trace << fmt::format("{},{:.3f},{},{},{},{:.6f},{:.6f},{:.2f},{:.6f},{:.6f},{:.3e},{},{:.6f},{:.6f},{:.1f}\n", t.week, t.tow,
                                                         r.sat, is_pivot ? "pivot" : "carried", r.stations, r.step_m, r.se_m, r.se_free, center,
                                                         std::sqrt(r.own.var_m2), r.own.tail, r.own.restless ? 1 : 0, a.move_m, std::sqrt(a.tie_m2),
                                                         r.epochs);
            // The history, for the next epochs: a reading is judged by the earlier ones alone.
            auto& past = net::putSat(entities, r.sat, &net::SatelliteState::clock_follow_past);
            past.push_back({r.step_m, r.se_m, r.se_free, r.epochs});
            if (past.size() > kClockFollowWindow) past.erase(past.begin());
        }
    }
    for (const auto& [sat, refs] : moveSatelliteClocks(ctx.carry, entities, move)) {
        if (refs == 0) continue;   // no clock of this satellite is kept yet
        // The users' phases took the clock's step too, so the emitter reads across it; not across one read late, after an outage,
        // which their phases took at an epoch that is on the wire already.
        if (late.count(sat) == 0) net::putSat(entities, sat, &net::SatelliteState::clock_stepped_m) -= move.at(sat);
        ++cnt.cfs_moved;
        if (moved_pivots.count(sat) > 0) ++cnt.cfs_pivot_moved;
        cnt.cfs_max_move_m = std::max(cnt.cfs_max_move_m, std::abs(move.at(sat)));
    }
    // Held clocks that were not read.  A quiet one keeps today's tie.  What a restless one did is not known, only how much it moves in
    // an epoch: its tie takes that.
    const double span = before_s && regular_dt > 0.0 ? std::max(1.0, (now_s - *before_s) / regular_dt) : 1.0;
    const auto unread = [&](const std::string& sat) {
        ++cnt.cfs_few;
        const auto* const past = net::getSat(entities.sats, sat, &net::SatelliteState::clock_follow_past);
        const ClockOwnMotion own = past != nullptr ? clockOwnMotion(*past, kClockFollowLevel) : ClockOwnMotion{};
        if (!own.restless) return;
        ++cnt.cfs_few_restless;
        if (!acts) return;
        tie(systemOfSat(sat), sat, own.var_m2 * span);
        // The solve takes what the clock did from the stations that are there, so the next reading must not run from before this epoch.
        net::putSat(entities, sat, &net::SatelliteState::clock_read_s) = now_s;
    };
    for (const auto& [sat, st] : ctx.carry.clk_anchor.sat) {
        const auto pit = pivot_of.find(systemOfSat(sat));
        if (!st.anchored || read.count(sat) > 0 || (pit != pivot_of.end() && pit->second == sat)
            || (ctx.knobs.cta_max_gap_s > 0.0 && now_s - st.t_last > ctx.knobs.cta_max_gap_s)) continue;
        unread(sat);
    }
    for (const auto& [sys, pivot] : pivot_of)
        if (read.count(pivot) == 0) unread(pivot);
}

int networkClockFollowRunEnd(const NetworkRunEndView& v) {
    const ClockFollowForm form = v.ctx.knobs.clock_follow;
    if (form == ClockFollowForm::Off) return 0;
    const ClockFollowCounters& c = v.ctx.counters;
    spdlog::logger& log = *v.log;
    const char* const name = form == ClockFollowForm::Read ? "read" : form == ClockFollowForm::Own ? "own" : "step";
    log.log(c.cfs_read > 0 ? spdlog::level::info : spdlog::level::warn,
            "Network (clocks that follow their measured step): form '{}'; {} epoch(s) with {} reading(s), {} of them of restless clocks; {} held value(s) "
            "moved, {} of them a reference clock's, the largest by {:.4f} m; {} clock-epoch(s) without a reading, {} of them of restless clocks, tied by "
            "their own motion; {} step(s) of a restless clock that its stations did not share, not followed; {} arc-epoch(s) left out for a slip flag; "
            "{} time(s) a clock began or ceased to count as restless{}",
            name, c.cfs_epochs, c.cfs_read, c.cfs_restless, c.cfs_moved, c.cfs_pivot_moved, c.cfs_max_move_m, c.cfs_few, c.cfs_few_restless,
            c.cfs_split, c.cfs_flagged_arcs, c.cfs_edges, c.cfs_read > 0 ? "." : ": INERT, no step was ever read.");
    // The clocks as they stand at the end, the restless ones by size.
    std::vector<std::pair<double, std::string>> restless;
    int quiet = 0;
    net::forEach(v.ctx.entities.sats, &net::SatelliteState::clock_follow_past, [&](const SatId& id, const std::vector<net::ClockFollowPast>& past) {
        const ClockOwnMotion own = clockOwnMotion(past, kClockFollowLevel);
        if (own.restless) restless.emplace_back(own.var_m2, fmt::format("{} {:.1f} (read to {:.1f})", net::satKey(id), 1.0e3 * std::sqrt(own.var_m2),
                                                                         1.0e3 * std::sqrt(own.reading_m2)));
        else ++quiet;
    });
    std::sort(restless.rbegin(), restless.rend());
    std::string list;
    for (const auto& [var, text] : restless) list += (list.empty() ? "" : ", ") + text;
    log.info("Network (clocks that follow their measured step): at the end {} quiet and {} restless clock(s), own motion an epoch in mm: {}", quiet,
             restless.size(), list.empty() ? "none" : list);
    return 0;
}

}  // namespace GnssProcessor
