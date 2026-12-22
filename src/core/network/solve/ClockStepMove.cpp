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
#include "network/slip/SatelliteStep.hpp"     // kSatelliteStepWindow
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

}  // namespace

void networkClockStepMove(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double tag_tolerance_s = run.nc.epoch_sync_tolerance_s;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    const std::map<std::string, EpochEvents::Slip::SatelliteStepSeen>& sat_step_seen = ep.events.slip.sat_step_seen;
    // ---- End of the bindings ----
    if (!ctx.knobs.cta_step_move) return;

    const auto row = [&](const std::string& sat, double step, const char* action, const std::string& detail) {
        traces.emitEvent(t, "CLK_ANCHOR", "cta_step_move", sat, "", std::abs(step), std::nullopt, action,
                         fmt::format("step={:.4f};{}", step, detail));
    };
    // Whether a reading is left: stations that moved together, not the clock; or a step that is applied already, read
    // again by stations that were away when it was.  A reading runs from the stations' own time tags, which lie
    // within the sync tolerance of the epoch's.
    const auto left = [&](const std::string& sat, const EpochEvents::Slip::SatelliteStepSeen& seen) {
        if (seen.split) {
            ++ctx.counters.cta_step_move_split;
            row(sat, seen.step_m, "skip", "split=1");
            return true;
        }
        const double* used_s = net::getSat(entities.sats, sat, &net::SatelliteState::clock_step_used_s);
        if (used_s == nullptr || seen.since_s + tag_tolerance_s + 1e-6 >= *used_s) return false;
        ++ctx.counters.cta_step_move_late;
        row(sat, seen.step_m, "skip", fmt::format("read_over_s={:.0f};applied_s_ago={:.0f}", now_s - seen.since_s,
                                                  now_s - *used_s));
        return true;
    };
    const auto noteMove = [&](double step) {
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(step));
    };

    // --- The pivots: each followed from its first large step on, until its clock is quiet again.
    std::vector<std::pair<System, std::string>> pivots;
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pinned) { pivots.emplace_back(sys, pinned.first); });
    std::set<std::string> is_pivot;
    for (const auto& [sys, pivot] : pivots) {
        is_pivot.insert(pivot);
        net::PivotFollowed* followed = net::get(entities.constellations, sys, &net::ConstellationState::pivot_followed);
        if (followed != nullptr && followed->sat != pivot) {   // another satellite has the role: spent
            net::drop(entities.constellations, sys, &net::ConstellationState::pivot_followed);
            followed = nullptr;
        }
        const auto it = sat_step_seen.find(pivot);
        if (it == sat_step_seen.end()) {
            if (followed != nullptr || sat_clock_step.count(pivot) > 0) ++ctx.counters.cta_step_move_unread;
            continue;
        }
        const EpochEvents::Slip::SatelliteStepSeen& seen = it->second;
        if (followed == nullptr && !seen.large && !seen.split) {   // no more than this clock does anyway
            if (sat_clock_step.count(pivot) > 0) ++ctx.counters.cta_step_move_ordinary;
            continue;
        }
        if (left(pivot, seen)) continue;
        const bool starts = followed == nullptr;
        if (starts) {
            followed      = &net::put(entities.constellations, sys, &net::ConstellationState::pivot_followed);
            followed->sat = pivot;
            ++ctx.counters.cta_step_move_followed;
        }
        net::putSat(entities, pivot, &net::SatelliteState::clock_step_used_s) = now_s;
        // How far the clock has gone from its pinned value.  Under the floor the value stays: a quiet clock's
        // readings are noise of a few millimetres.
        followed->gone_m += seen.step_m;
        followed->quiet_ep = seen.large ? 0 : followed->quiet_ep + 1;
        if (std::abs(followed->gone_m) >= ctx.knobs.cta_step_move_floor_m) {
            const double    gone = std::exchange(followed->gone_m, 0.0);
            const long long refs = moveClock(ctx.carry, entities, pivot, gone);
            ++ctx.counters.cta_step_move_pivot;
            noteMove(gone);
            row(pivot, gone, starts ? "follow" : "move",
                fmt::format("role=pivot;refs={};pinned_at={:.4f}", refs,
                            net::get(entities.constellations, sys, &net::ConstellationState::cxu_pivot)->second));
        }
        // Quiet for the whole of its history: the noise of further readings would only add up.
        if (seen.quiet && followed->quiet_ep >= static_cast<int>(kSatelliteStepWindow)) {
            row(pivot, followed->gone_m, "rest", "role=pivot");
            net::drop(entities.constellations, sys, &net::ConstellationState::pivot_followed);
            ++ctx.counters.cta_step_move_rested;
        }
    }

    // --- Any other satellite: its large step, or the one the slip layer names, moves its carried value.
    std::map<std::string, double> carried = sat_clock_step;
    for (const auto& [sat, seen] : sat_step_seen)
        if (seen.large || seen.split) carried[sat] = seen.step_m;
    for (const auto& [sat, step] : carried) {
        if (is_pivot.count(sat) > 0) continue;
        const auto it = sat_step_seen.find(sat);
        if (it != sat_step_seen.end() && left(sat, it->second)) continue;
        const long long refs = moveClock(ctx.carry, entities, sat, step);
        if (refs == 0) {   // no clock of this satellite is kept yet: its first epoch reads the new level
            ++ctx.counters.cta_step_move_none;
            row(sat, step, "skip", "not_kept_yet=1");
            continue;
        }
        net::putSat(entities, sat, &net::SatelliteState::clock_step_used_s) = now_s;
        ++ctx.counters.cta_step_move_carried;
        noteMove(step);
        row(sat, step, "move", fmt::format("role=carried;refs={};named={}", refs, sat_clock_step.count(sat)));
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
