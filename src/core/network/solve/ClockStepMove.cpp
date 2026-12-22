/**
 * @file ClockStepMove.cpp
 * @brief A satellite clock step the network's phase measured, applied to the clock itself (see
 *        network/solve/ClockStepMove.hpp).
 */

#include "network/solve/ClockStepMove.hpp"

#include "common/GnssIdentity.hpp"            // systemOfSat
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"        // LocalCarry, CoupledShared
#include "network/qc/Relevel.hpp"             // ephCutoverShiftCarry
#include "network/qc/RobustStats.hpp"         // medianMidMean
#include "network/solve/Estimator.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"           // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The terms of the stations' carried positions on one satellite's clock: they are kept beside the carry's site list.
/// @return The number of terms moved by minus @p step.
long long movePositionTerms(net::NetworkEntities& entities, const std::string& sat, double step) {
    long long moved = 0;
    net::forEach(entities.stations, &net::StationState::pos, [&](const StationId&, auto& pos) {
        for (std::optional<LocalCarry>& axis : pos.enu) {
            if (!axis) continue;
            for (CoupledShared& term : axis->coupling)
                if (term.kind == SharedParamKind::Clock && term.id.satText() == sat) {
                    term.s_prev -= step;
                    ++moved;
                }
        }
    });
    return moved;
}

/// Every reference to one satellite's clock, moved by minus its step.
/// @return The number of references moved; 0 when no clock of the satellite is kept yet.
long long moveClock(NetworkCarryState& carry, net::NetworkEntities& entities, const std::string& sat, double step) {
    if (double* before = net::getSat(entities.sats, sat, &net::SatelliteState::clm_prev_clk))
        *before -= step;   // the level monitor's previous clock: the step is no innovation of its level
    return ephCutoverShiftCarry(carry, entities, sat, step, /*cpl_cond=*/true, /*counts=*/nullptr, /*complete=*/true)
         + movePositionTerms(entities, sat, step);
}

/// What one more reading asks of a pivot's pinned value.
struct PivotAnswer {
    double gone_m{0.0};      ///< How far the clock has gone from the value (m, in the sense of the range).
    bool   move{false};      ///< The value goes there.
    bool   starts{false};    ///< The following begins with this reading.
    bool   settles{false};   ///< The following ends with it.
};

/// Add a reading to a pivot's level and say what it asks for; the caller moves the value.
PivotAnswer readPivot(net::PivotLevel& level, double step_m, bool large, double floor_m) {
    PivotAnswer a;
    a.starts = large && !level.followed;
    if (a.starts) {
        level.followed = true;
        level.moves    = 0;
        level.pinned_m = medianMidMean(level.sums);   // where the clock stood before the step
    }
    level.sums.push_back(level.sums.back() + step_m);
    if (level.sums.size() > kPivotSettledEpochs) level.sums.erase(level.sums.begin());
    if (!level.followed) return a;
    level.settled_ep = large ? 0 : level.settled_ep + 1;
    a.settles        = level.settled_ep >= static_cast<int>(kPivotSettledEpochs);
    if (a.settles) {   // a value that has had to move again goes to the middle of these epochs
        level.followed = false;
        a.gone_m       = medianMidMean(level.sums) - level.pinned_m;
        a.move         = level.moves > 1;
    } else {
        a.gone_m = level.sums.back() - level.pinned_m;
        a.move   = std::abs(a.gone_m) >= floor_m;
    }
    return a;
}

}  // namespace

void networkClockStepMove(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    const std::map<std::string, EpochEvents::Slip::SatelliteStepSeen>& sat_step_seen = ep.events.slip.sat_step_seen;
    // ---- End of the bindings ----
    if (!ctx.knobs.cta_step_move) return;

    const auto row = [&](const std::string& sat, double step, const char* action, const std::string& detail) {
        traces.emitEvent(t, "CLK_ANCHOR", "cta_step_move", sat, "", std::abs(step), std::nullopt, action,
                         fmt::format("step={:.4f};{}", step, detail));
    };
    const auto noteMove = [&](double step) {
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(step));
    };
    // What the users' phases did too: the step of the clock, whatever its value does for it.
    const auto tellEmission = [&](const std::string& sat, double step) {
        net::putSat(entities, sat, &net::SatelliteState::clock_stepped_m) -= step;
    };
    const auto leaveSplit = [&](const std::string& sat, double step) {   // stations that moved together, not the clock
        ++ctx.counters.cta_step_move_split;
        row(sat, step, "skip", "split=1");
    };

    // --- The pivots: each is followed from its first large step until its clock has settled.
    std::vector<std::pair<System, std::string>> pivots;
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pinned) { pivots.emplace_back(sys, pinned.first); });
    std::set<std::string> is_pivot;
    for (const auto& [sys, pivot] : pivots) {
        is_pivot.insert(pivot);
        net::PivotLevel& level = net::put(entities.constellations, sys, &net::ConstellationState::pivot_level);
        if (level.sat != pivot) {   // another satellite has taken the role
            level     = net::PivotLevel{};
            level.sat = pivot;
        }
        const bool named = sat_clock_step.count(pivot) > 0;
        const auto it    = sat_step_seen.find(pivot);
        if (it == sat_step_seen.end()) {
            if (level.followed || named) ++ctx.counters.cta_step_move_unread;
            continue;
        }
        const EpochEvents::Slip::SatelliteStepSeen& seen = it->second;
        if (seen.split) {
            leaveSplit(pivot, seen.step_m);
            continue;
        }
        if (named && !seen.large && !level.followed) ++ctx.counters.cta_step_move_ordinary;
        const PivotAnswer a = readPivot(level, seen.step_m, seen.large, ctx.knobs.cta_step_move_floor_m);
        if (a.starts) ++ctx.counters.cta_step_move_followed;
        if (level.followed || a.settles) tellEmission(pivot, seen.step_m);
        if (a.move) {
            const long long refs = moveClock(ctx.carry, entities, pivot, a.gone_m);
            level.pinned_m += a.gone_m;
            ++level.moves;
            ++ctx.counters.cta_step_move_pivot;
            noteMove(a.gone_m);
            row(pivot, a.gone_m, a.starts ? "follow" : "move",
                fmt::format("role=pivot;refs={};pinned_at={:.4f}", refs,
                            net::get(entities.constellations, sys, &net::ConstellationState::cxu_pivot)->second));
        }
        if (a.settles) {
            ++ctx.counters.cta_step_move_settled;
            row(pivot, a.gone_m, "settle", fmt::format("role=pivot;moves={}", level.moves));
        }
    }

    // --- Any other satellite the slip layer names: its large step moves its carried value (the fold lets the clock go).
    for (const auto& [sat, named] : sat_clock_step) {
        (void)named;   // the size read by all its stations counts, not the pool's
        const auto it = sat_step_seen.find(sat);
        if (is_pivot.count(sat) > 0 || it == sat_step_seen.end()) continue;
        const EpochEvents::Slip::SatelliteStepSeen& seen = it->second;
        if (seen.split) leaveSplit(sat, seen.step_m);
        if (!seen.large) continue;
        const long long refs = moveClock(ctx.carry, entities, sat, seen.step_m);
        if (refs == 0) {   // no clock of this satellite is kept yet: its first epoch reads the new level
            ++ctx.counters.cta_step_move_none;
            row(sat, seen.step_m, "skip", "not_kept_yet=1");
            continue;
        }
        ++ctx.counters.cta_step_move_carried;
        noteMove(seen.step_m);
        tellEmission(sat, seen.step_m);
        row(sat, seen.step_m, "move", fmt::format("role=carried;refs={}", refs));
    }
}

int pinMovedPivots(const net::NetworkEntities& entities, const NetworkEstimator& est,
                   NetworkSbasis::Plan& plan) {
    int moved = 0;
    for (const auto& [constellation, sat] : plan.clock_pivot) {
        if (sat.empty()) continue;
        const std::pair<std::string, double>* pinned =
            net::get(entities.constellations, systemOfSat(sat), &net::ConstellationState::cxu_pivot);
        if (pinned == nullptr || pinned->first != sat || pinned->second == 0.0) continue;
        const Eigen::Index column = est.clockColumn(sat);
        for (NetworkEstimator::Pin& pin : plan.shared_datum)
            if (pin.column == column) {
                pin.value = pinned->second;
                ++moved;
            }
    }
    return moved;
}

void dropStashedClockPivots(net::ConstellationTable& rows,
                            const std::vector<std::string>& registered_clock_sats, bool keep_absent) {
    if (!keep_absent) {
        net::dropAll(rows, &net::ConstellationState::cxu_pivot);
        return;
    }
    for (const std::string& sat : registered_clock_sats)
        if (!sat.empty())
            net::drop(rows, systemOfSat(sat), &net::ConstellationState::cxu_pivot);
}

}  // namespace GnssProcessor
