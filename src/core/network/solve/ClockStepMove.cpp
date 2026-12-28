/**
 * @file ClockStepMove.cpp
 * @brief A satellite clock step the network's phase measured, applied to the clock itself (see
 *        network/solve/ClockStepMove.hpp).
 */

#include "network/solve/ClockStepMove.hpp"
#include "network/solve/ClockFollow.hpp"      // clockFollowActs

#include "common/GnssIdentity.hpp"            // systemOfSat
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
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

long long moveSatelliteClock(NetworkCarryState& carry, net::NetworkEntities& entities, const std::string& sat, double step) {
    if (double* before = net::getSat(entities.sats, sat, &net::SatelliteState::clm_prev_clk))
        *before -= step;   // the level monitor's previous clock: the step is no innovation of its level
    return ephCutoverShiftCarry(carry, entities, sat, step, /*cpl_cond=*/true, /*counts=*/nullptr, /*complete=*/true);
}

std::map<std::string, long long> moveSatelliteClocks(NetworkCarryState& carry, net::NetworkEntities& entities,
                                                     const std::map<std::string, double>& steps) {
    for (const auto& [sat, step] : steps)
        if (double* before = net::getSat(entities.sats, sat, &net::SatelliteState::clm_prev_clk)) *before -= step;   // as for one
    return shiftCarriedClocks(carry, entities, steps, /*cpl_cond=*/true, /*complete=*/true);
}

namespace {

/// What one more reading asks of a pivot's pinned value.
struct PivotAnswer {
    double gone_m{0.0};      ///< How far the clock has gone from the value (m, in the sense of the range).
    bool   move{false};      ///< The value goes there.
    bool   starts{false};    ///< The following begins with this reading.
    bool   settles{false};   ///< The following ends with it.
};

/// Add a reading to a pivot's level and say what it asks for; the caller moves the value.
/// @param bar_m What a single reading has to exceed to be more than its noise (m).
PivotAnswer readPivot(net::PivotLevel& level, double step_m, bool large, double bar_m) {
    PivotAnswer a;
    a.starts = large && !level.followed;
    if (a.starts) {
        level.followed = true;
        level.moves    = 0;
        level.pinned_m = medianMidMean(level.sums);   // where the clock stood before the step
        level.bar_m2   = 0.0;
    }
    level.sums.push_back(level.sums.back() + step_m);
    if (level.sums.size() > kPivotSettledEpochs) level.sums.erase(level.sums.begin());
    if (!level.followed) return a;
    level.bar_m2 += bar_m * bar_m;   // noise adds up by its squares
    level.settled_ep = large ? 0 : level.settled_ep + 1;
    a.settles        = level.settled_ep >= static_cast<int>(kPivotSettledEpochs);
    if (a.settles) {   // a value that has had to move again goes to the middle of these epochs
        level.followed = false;
        a.gone_m       = medianMidMean(level.sums) - level.pinned_m;
        a.move         = level.moves > 1;
    } else {
        a.gone_m = level.sums.back() - level.pinned_m;
        a.move   = large || std::abs(a.gone_m) > std::sqrt(level.bar_m2);
    }
    if (a.move) level.bar_m2 = 0.0;
    return a;
}

}  // namespace

const char* clockStepMoveOffReason(const GnssConfig& config) {
    const NetworkConfig& nc = config.getNetworkConfig();
    if (!config.networkClockTemporalAnchor() || config.networkClockModel())
        return "no satellite clock is held (network.clock_temporal_anchor is off, or network.clock_model disarms it)";
    if (!config.networkCarryCouplingExactUpdate())
        return "the value a pivot is pinned at is kept by network.carry_coupling_exact_update, which is off";
    if (!config.networkCycleSlipIfPhaseTd())
        return "the steps are read from the detectors of network.cycle_slip.if_phase_td, which is off";
    if (!nc.slip_qc.if_phase_td_reseed_on_flag && !nc.slip_qc.if_phase_td_sat_clock_event
        && nc.slip_qc.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::None)
        return "a step over the slip threshold erases the gradients it is read from (network.cycle_slip."
               "if_phase_td_reseed_on_flag, if_phase_td_sat_clock_event and if_phase_td_sat_centre are all off)";
    if (config.networkAprioriSource() == NetworkAprioriSource::BrdcRts)
        return "with network.apriori_source brdc_rts a change of broadcast record reads as a clock step, and the "
               "re-level at the cut-over answers it";
    if (config.networkAprioriClockTrack())
        return "network.apriori_clock_track has taken the steps out of the modelled range";
    if (config.networkHandoverStransformBeforeRows())
        return "with network.handover_stransform_before_rows a change of pivot detected again after a skipped epoch "
               "would leave the new pivot's step out";
    if (nc.emit_pb_hold)
        return "network.emit_pb_hold would carry a pivot's step into its held phase biases";
    if (!nc.state_snapshot_path.empty() && !clockFollowActs(nc.clock_anchor_follow))
        return "a snapshot (network.state_snapshot_path) has no place for the value a pivot was moved to";
    if (!nc.state_snapshot_path.empty() && (!config.networkStateSnapshotStationMemoryCapture() || !config.networkResumeStationMemoryRestore()))
        return "a snapshot (network.state_snapshot_path) keeps the value a pivot was moved to in its station memory alone "
               "(network.state_snapshot_station_memory_capture and network.resume_station_memory_restore)";
    return nullptr;
}

void networkClockStepMove(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double dt = ep.clock.dt;
    const std::map<std::string, double>& sat_clock_step = ep.events.slip.sat_clock_step;
    const std::map<std::string, EpochEvents::Slip::SatelliteStepSeen>& sat_step_seen = ep.events.slip.sat_step_seen;
    // ---- End of the bindings ----
    if (!ctx.knobs.cta_step_move) return;
    const std::optional<double> before_s = ctx.carry.clock_steps_s;
    ctx.carry.clock_steps_s    = now_s;   // the next steps run from here, whatever becomes of the epoch
    ctx.carry.clock_steps_dt_s = dt;
    const auto followed = [&](const std::string& sat) {   // answered in this epoch by network/solve/ClockFollow.hpp
        const bool* const moved = net::getSat(entities.sats, sat, &net::SatelliteState::clock_follow_moved);
        return moved != nullptr && *moved;
    };

    const auto row = [&](const std::string& sat, double step, const EpochEvents::Slip::SatelliteStepSeen& seen, const char* action,
                         const std::string& detail) {   // the statistic beside the reading's own noise
        traces.emitEvent(t, "CLK_ANCHOR", "cta_step_move", sat, "", std::abs(step), seen.noise.size_m, action,
                         fmt::format("step={:.4f};{}", step, detail));
    };
    const auto noteMove = [&](double step) {
        ctx.counters.cta_step_move_max_m = std::max(ctx.counters.cta_step_move_max_m, std::abs(step));
    };
    // The users' phases took the clock's step too, so the emitter reads across it when the value moves by it.  Not across
    // one that was read late, after an outage: their phases took it at an epoch that is on the wire already.
    const auto isLate = [&](const EpochEvents::Slip::SatelliteStepSeen& seen) { return before_s && seen.since_s < *before_s; };
    const auto tellEmission = [&](const std::string& sat, double step) {
        if (step != 0.0) net::putSat(entities, sat, &net::SatelliteState::clock_stepped_m) -= step;
    };
    // Whether the other clocks of a pivot's constellation go into this epoch without being held, by their state after the last
    // one: a change of pivot lets them all go (unless network.clock_anchor_datum_keep holds them), a long stop as well.
    const auto othersLoose = [&](System sys, const std::string& pivot) {
        const double gap_s = ctx.knobs.cta_max_gap_s;
        int there = 0, held = 0;
        for (const auto& [sat, st] : ctx.carry.clk_anchor.sat) {
            if (sat == pivot || systemOfSat(sat) != sys || (gap_s > 0.0 && now_s - st.t_last > gap_s)) continue;
            ++there;
            if (st.anchored) ++held;
        }
        return 2 * held < there || there == 0;
    };
    const auto leaveSplit = [&](const std::string& sat, const EpochEvents::Slip::SatelliteStepSeen& seen) {
        ++ctx.counters.cta_step_move_split;   // stations that moved together, not the clock
        row(sat, seen.step_m, seen, "skip", "split=1");
    };

    // --- The pivots: each is followed from its first large step until its clock has settled.
    std::vector<std::pair<System, std::string>> pivots;
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pinned) { pivots.emplace_back(sys, pinned.first); });
    // A constellation that was away in the last epoch has no record of a pivot that stood at 0.  Its step meanwhile is read all
    // the same, and the record comes back with the value the step gives it; without a step nothing is written.
    std::set<System> away;
    net::forEach(entities.constellations, &net::ConstellationState::pivot_level, [&](System sys, const net::PivotLevel& level) {
        if (level.sat.empty() || net::get(entities.constellations, sys, &net::ConstellationState::cxu_pivot) != nullptr) return;
        pivots.emplace_back(sys, level.sat);
        away.insert(sys);
    });
    const double          level_of_one = clockStepLevel(dt, static_cast<int>(pivots.size()));
    std::set<std::string> is_pivot;
    for (const auto& [sys, pivot] : pivots) {
        is_pivot.insert(pivot);
        net::PivotLevel& level = net::put(entities.constellations, sys, &net::ConstellationState::pivot_level);
        const double loose_s = level.loose_s;   // before this epoch
        if (level.sat != pivot) {   // another satellite has taken the role
            level     = net::PivotLevel{};
            level.sat = pivot;
        }
        level.loose_s = othersLoose(sys, pivot) ? now_s : loose_s;
        if (followed(pivot)) {
            const double last_loose_s = level.loose_s;
            level         = net::PivotLevel{};   // its readings so far are in the value
            level.sat     = pivot;
            level.loose_s = last_loose_s;
            continue;
        }
        const bool named = sat_clock_step.count(pivot) > 0;
        const auto it    = sat_step_seen.find(pivot);
        if (it == sat_step_seen.end()) {
            ++ctx.counters.cta_step_move_unread;
            continue;
        }
        ++ctx.counters.cta_step_move_read;
        const EpochEvents::Slip::SatelliteStepSeen& seen = it->second;
        const double* const last_read = net::getSat(entities.sats, pivot, &net::SatelliteState::clock_read_s);
        if (last_read != nullptr && seen.since_s > *last_read) ++ctx.counters.cta_step_move_lost;
        // Loose clocks take what the pivot does, so a late reading that runs over an epoch in which they were would apply it
        // again.
        if (isLate(seen) && loose_s > seen.since_s) {
            ++ctx.counters.cta_step_move_loose;
            continue;
        }
        if (seen.split) {
            leaveSplit(pivot, seen);
            continue;
        }
        if (named && !seen.large && !level.followed) ++ctx.counters.cta_step_move_ordinary;
        const PivotAnswer a = readPivot(level, seen.step_m, seen.large, clockStepBar(seen.noise, level_of_one));
        if (a.starts) {
            ++ctx.counters.cta_step_move_followed;
            level.told_m = level.sums.back() - seen.step_m;
        }
        if (isLate(seen)) {
            level.told_m += seen.step_m;
            ++ctx.counters.cta_step_move_late;
            if (!seen.large) ++ctx.counters.cta_step_move_late_quiet;
        }
        if (a.move) {
            tellEmission(pivot, level.sums.back() - level.told_m);
            level.told_m = level.sums.back();
            if (away.count(sys) > 0) net::put(entities.constellations, sys, &net::ConstellationState::cxu_pivot) = {pivot, 0.0};
            const long long refs = moveSatelliteClock(ctx.carry, entities, pivot, a.gone_m);
            level.pinned_m += a.gone_m;
            ++level.moves;
            ++ctx.counters.cta_step_move_pivot;
            noteMove(a.gone_m);
            row(pivot, a.gone_m, seen, a.starts ? "follow" : "move",
                fmt::format("role=pivot;refs={};pinned_at={:.4f}", refs,
                            net::get(entities.constellations, sys, &net::ConstellationState::cxu_pivot)->second));
        }
        if (a.settles) {
            ++ctx.counters.cta_step_move_settled;
            row(pivot, a.gone_m, seen, "settle", fmt::format("role=pivot;moves={}", level.moves));
        }
    }

    // --- Any other satellite the slip layer names: its large step moves its carried value (the fold lets the clock go).
    for (const auto& [sat, named] : sat_clock_step) {
        (void)named;   // the size read by all its stations counts, not the pool's
        const auto it = sat_step_seen.find(sat);
        if (is_pivot.count(sat) > 0 || it == sat_step_seen.end() || followed(sat)) continue;
        const EpochEvents::Slip::SatelliteStepSeen& seen = it->second;
        if (seen.split) leaveSplit(sat, seen);
        if (!seen.large) continue;
        const long long refs = moveSatelliteClock(ctx.carry, entities, sat, seen.step_m);
        if (refs == 0) {   // no clock of this satellite is kept yet: its first epoch reads the new level
            ++ctx.counters.cta_step_move_none;
            row(sat, seen.step_m, seen, "skip", "not_kept_yet=1");
            continue;
        }
        ++ctx.counters.cta_step_move_carried;
        noteMove(seen.step_m);
        if (!isLate(seen)) tellEmission(sat, seen.step_m);
        row(sat, seen.step_m, seen, "move", fmt::format("role=carried;refs={}", refs));
    }
    for (const auto& [sat, seen] : sat_step_seen) {   // each is read on from here, applied or left
        (void)seen;
        net::putSat(entities, sat, &net::SatelliteState::clock_read_s) = now_s;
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
    std::vector<System> at_zero;
    net::forEach(rows, &net::ConstellationState::cxu_pivot, [&](System sys, const std::pair<std::string, double>& pinned) {
        if (pinned.second == 0.0) at_zero.push_back(sys);
    });
    for (const System sys : at_zero) net::drop(rows, sys, &net::ConstellationState::cxu_pivot);
}

}  // namespace GnssProcessor
