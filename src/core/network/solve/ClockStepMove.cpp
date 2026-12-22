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
#include <string>
#include <utility>

namespace GnssProcessor {

void networkClockStepMove(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    // ---- End of the bindings ----
    if (!ctx.knobs.cta_step_move) return;

    for (const auto& [sat, step] : sat_clock_step) {
        const std::pair<std::string, double>* pinned =
            net::get(entities.constellations, systemOfSat(sat), &net::ConstellationState::cxu_pivot);
        const bool pivot = pinned != nullptr && pinned->first == sat;
        // Every reference of this clock, the terms of the station carries on it included.
        const long long refs = ephCutoverShiftCarry(ctx.carry, entities, sat, step, /*cpl_cond=*/true,
                                                    /*counts=*/nullptr, /*complete=*/true);
        if (refs == 0) {   // no clock of this satellite is kept yet: its first epoch reads the new level
            ++ctx.counters.cta_step_move_none;
            continue;
        }
        ++(pivot ? ctx.counters.cta_step_move_pivot : ctx.counters.cta_step_move_carried);
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(step));
        traces.emitEvent(t, "CLK_ANCHOR", "cta_step_move", sat, "", std::abs(step), std::nullopt, "move",
                         fmt::format("role={};step={:.4f};refs={};pinned_at={:.4f}", pivot ? "pivot" : "carried",
                                     step, refs, pivot ? pinned->second : 0.0));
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

}  // namespace GnssProcessor
