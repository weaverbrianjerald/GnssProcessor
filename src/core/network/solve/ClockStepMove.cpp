/**
 * @file ClockStepMove.cpp
 * @brief A satellite clock step the network's phase measured, applied to the clock itself (see
 *        network/solve/ClockStepMove.hpp).
 */

#include "network/solve/ClockStepMove.hpp"

#include "common/GnssIdentity.hpp"            // systemOfSat
#include "common/PppObservation.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"        // LocalCarry, CoupledShared
#include "network/qc/Relevel.hpp"             // ephCutoverShiftCarry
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

/// The stations that see a satellite this epoch and have carried it, by what their between-epoch reading spans.
struct StepReaders {
    int steady{0};   ///< Carried it through the network's last kept epoch: the reading spans one interval.
    int back{0};     ///< Back from an absence: the reading holds every step since the station left.
    /// Whether the reading can hold a step that is applied already.
    bool late() const { return back > steady; }
};

/// @param last_kept_s The content time of the network's last kept epoch (continuous GPS seconds).
StepReaders stepReaders(const net::NetworkEntities& entities,
                        const std::vector<std::vector<PppObservation>>& modeled, const std::string& sat,
                        double last_kept_s) {
    std::set<int> steady, back;
    net::forEach(entities.arcs, &net::ArcState::amb, [&](const ArcId& id, const LocalCarry& arc) {
        const int i = id.station.index;
        if (net::satKey(id.sat) != sat || i < 0 || i >= static_cast<int>(modeled.size())) return;
        const std::vector<PppObservation>& seen = modeled[static_cast<std::size_t>(i)];
        if (std::none_of(seen.begin(), seen.end(),
                         [&](const PppObservation& o) { return o.satellite == sat; }))
            return;
        (arc.last_seen_s >= last_kept_s - 1e-6 ? steady : back).insert(i);
    });
    for (const int i : steady) back.erase(i);   // one band carried through is enough
    return {static_cast<int>(steady.size()), static_cast<int>(back.size())};
}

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
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    const std::map<std::string, EpochEvents::Slip::SatelliteStepSeen>& sat_step_seen = ep.events.slip.sat_step_seen;
    // ---- End of the bindings ----
    if (!ctx.knobs.cta_step_move) return;

    const auto row = [&](const std::string& sat, double step, const char* action, const std::string& detail) {
        traces.emitEvent(t, "CLK_ANCHOR", "cta_step_move", sat, "", std::abs(step), std::nullopt, action,
                         fmt::format("step={:.4f};{}", step, detail));
    };
    // A step that stations back from an absence read may be one that is applied already: it is left, and said so.
    const auto late = [&](const std::string& sat, double step) {
        const StepReaders readers = stepReaders(entities, modeled, sat, ctx.carry.cxu_stash_s);
        if (!readers.late()) return false;
        ++ctx.counters.cta_step_move_late;
        row(sat, step, "skip", fmt::format("read_by_steady={};read_by_returned={}", readers.steady, readers.back));
        return true;
    };

    // --- The pivots: each followed from its first large step on.
    std::vector<std::pair<System, std::string>> pivots;
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pinned) { pivots.emplace_back(sys, pinned.first); });
    std::set<std::string> is_pivot;
    for (const auto& [sys, pivot] : pivots) {
        is_pivot.insert(pivot);
        std::pair<std::string, double>* followed =
            net::get(entities.constellations, sys, &net::ConstellationState::pivot_followed);
        const bool following = followed != nullptr && followed->first == pivot;
        const auto seen = sat_step_seen.find(pivot);
        if (seen == sat_step_seen.end()) {
            if (following) ++ctx.counters.cta_step_move_unread;
            continue;
        }
        if (!following && !seen->second.large) continue;   // an ordinary step of a clock that has taken no large one
        if (late(pivot, seen->second.step_m)) continue;
        if (!following) {
            followed = &(net::put(entities.constellations, sys, &net::ConstellationState::pivot_followed) = {pivot, 0.0});
            ++ctx.counters.cta_step_move_followed;
        }
        // How far the clock has gone from its pinned value.  Under the floor the value stays: a quiet clock's
        // readings are noise of a few millimetres, and hours of them are not added up into it.
        followed->second += seen->second.step_m;
        if (std::abs(followed->second) < ctx.knobs.cta_step_move_floor_m) continue;
        const double    gone = std::exchange(followed->second, 0.0);
        const long long refs = moveClock(ctx.carry, entities, pivot, gone);
        ++ctx.counters.cta_step_move_pivot;
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(gone));
        row(pivot, gone, following ? "move" : "follow",
            fmt::format("role=pivot;refs={};pinned_at={:.4f}", refs,
                        net::get(entities.constellations, sys, &net::ConstellationState::cxu_pivot)->second));
    }

    // --- Any other satellite with a named step: its carried value moves, and it is let go besides.
    for (const auto& [sat, step] : sat_clock_step) {
        if (is_pivot.count(sat) > 0 || late(sat, step)) continue;
        const long long refs = moveClock(ctx.carry, entities, sat, step);
        if (refs == 0) {   // no clock of this satellite is kept yet: its first epoch reads the new level
            ++ctx.counters.cta_step_move_none;
            row(sat, step, "skip", "not_kept_yet=1");
            continue;
        }
        ++ctx.counters.cta_step_move_carried;
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(step));
        row(sat, step, "move", fmt::format("role=carried;refs={}", refs));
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
