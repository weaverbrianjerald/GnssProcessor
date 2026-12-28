/**
 * @file StopReturn.cpp
 * @brief The first epoch after a stop of the whole network: the wind-up walk and the slip detectors' fresh start
 *        (include/network/slip/StopReturn.hpp).
 */
#include "network/slip/StopReturn.hpp"

#include "common/GnssIdentity.hpp"       // systemOfSat
#include "config/GnssConfig.hpp"
#include "model/ModelGeometry.hpp"       // Geometry::getLookBackState, computeTopocentric
#include "model/PppModel.hpp"
#include "network/ar/RingFix.hpp"        // NetworkRingFix, ringFixTruthWalked
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch
#include "slip/IfPhaseSlipDetector.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace GnssProcessor {

namespace {

constexpr double kWeekS = 604800.0;

/// The GPS week and time of week of a continuous time.
GnssTime timeOf(double s) {
    GnssTime t;
    t.week = static_cast<int>(std::floor(s / kWeekS));
    t.tow = s - kWeekS * std::floor(s / kWeekS);
    return t;
}

/// Moves one accumulator of a station to a time: the satellite's elevation first, then the walk.
StopWalkStep walkTo(NetStation& st, const std::string& sat, double t_s) {
    const GnssTime t = timeOf(t_s);
    Eigen::Vector3d sat_pos, sat_vel, sun_pos;
    if (!st.model->getGeometry().getLookBackState(sat, t, st.ecef, sat_pos, sat_vel, sun_pos)) return StopWalkStep::NoOrbit;
    // The elevation is held at 0 for a satellite below the horizon.
    if (!(Model::Geometry::computeTopocentric(st.ecef, sat_pos).elevation_deg > 0.0)) return StopWalkStep::BelowHorizon;
    return st.model->walkWindUp(sat, systemOfSat(sat), t, st.ecef) ? StopWalkStep::Walked : StopWalkStep::NoOrbit;
}

}  // namespace

double stopWalkStepS(double horizon_s) { return std::min(kStopWalkStepS, 0.5 * horizon_s); }

StopWalkOutcome stopWalkArc(double from_s, double now_s, double step_s,
                            const std::function<StopWalkStep(double)>& at) {
    constexpr double kSameEpochS = 1e-3;   // a step this close to the epoch is the epoch itself
    StopWalkOutcome out;
    out.last_s = from_s;
    for (long long k = 1;; ++k) {
        const double t_s = from_s + static_cast<double>(k) * step_s;
        if (!(t_s < now_s - kSameEpochS)) return out;
        out.end = at(t_s);
        if (out.end != StopWalkStep::Walked) return out;
        out.last_s = t_s;
        ++out.steps;
    }
}

std::string stopReturnRunEndText(double horizon_s, const StopReturnState& s) {
    if (s.stops == 0)
        return fmt::format("no time of {:g} s or more without an epoch: no accumulator walked.", horizon_s);
    return fmt::format("{} stop{} of {:g} s or more without an epoch (the longest {:.0f} s): of {} arc(s) live before {}, {} "
                       "walked through, {} ended at the horizon, {} without an orbit; {} step(s); {} slip detector(s) "
                       "started anew.",
                       s.stops, s.stops == 1 ? "" : "s", horizon_s, s.longest_s, s.arcs, s.stops == 1 ? "it" : "them",
                       s.arcs_through, s.arcs_set, s.arcs_no_orbit, s.steps, s.detectors_cleared);
}

void networkStopReturn(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.knobs.stop_windup_walk) return;   // the gate
    // ---- From the run and the epoch ----
    StopReturnState& S = run.ctx.carry.stop_return;             // written
    std::vector<NetStation>& stations = run.setup.stations;     // written: the accumulators, the slip detectors
    NetworkRingFix* const rf = run.ctx.carry.ring_fix.get();    // written: the truth's branches (simulation only)
    NetworkRunTraces& traces = run.traces;                      // written: the WINDUP events
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const double horizon_s = run.config.phaseWindUpMaxGapS();
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double dt_s = ep.clock.dt;
    // ---- End of the bindings ----
    if (dt_s > 0.0 && dt_s < horizon_s) return;   // an ordinary step; the run's first epoch (0) reads the accumulators
    std::vector<std::vector<GnssCorrections::WindUpRecord>> records(stations.size());
    double last_s = -1.0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (!stations[i].model) continue;
        records[i] = stations[i].model->windUpRecords();
        for (const GnssCorrections::WindUpRecord& r : records[i]) last_s = std::max(last_s, r.epoch_s);
    }
    const double gap_s = now_s - last_s;
    if (last_s < 0.0 || !(gap_s >= horizon_s)) return;

    // ---- The walk ----
    const double step_s = stopWalkStepS(horizon_s);
    S.through.clear();
    long long arcs = 0, set = 0, no_orbit = 0, steps = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int station = static_cast<int>(i);
        for (const GnssCorrections::WindUpRecord& r : records[i]) {
            if (!(last_s - r.epoch_s < horizon_s)) continue;   // it had ended before the stop
            ++arcs;
            const StopWalkOutcome w =
                stopWalkArc(r.epoch_s, now_s, step_s, [&](double s) { return walkTo(stations[i], r.sat, s); });
            steps += w.steps;
            if (rf != nullptr && rf->truth)
                ringFixTruthWalked(*rf->truth, station, r.sat, timeOf(r.epoch_s).tow, timeOf(w.last_s).tow);
            if (w.end == StopWalkStep::Walked) { S.through.insert({station, r.sat}); continue; }
            ++(w.end == StopWalkStep::BelowHorizon ? set : no_orbit);
            traces.emitEvent(t, "WINDUP", "stop_arc_ended", r.sat, stations[i].name, w.last_s - r.epoch_s, gap_s,
                             w.end == StopWalkStep::BelowHorizon ? "set" : "no_orbit", std::string());
        }
    }

    const long long through = static_cast<long long>(S.through.size());

    // ---- The slip detectors' fresh start, with the test of the held integers ----
    long long cleared = 0;
    const bool moves_read = rf != nullptr && rf->network_stop_test_stations;
    S.detectors_before.clear();
    if (rf != nullptr && rf->network_stop_test_level > 0.0 && gap_s > std::max(rf->network_stop_s, rf->max_gap_s))
        for (std::size_t i = 0; i < stations.size(); ++i) {
            if (!stations[i].if_slip) continue;
            if (moves_read)
                S.detectors_before[static_cast<int>(i)] = std::make_shared<IfPhaseSlipDetector>(*stations[i].if_slip);
            for (const GnssCorrections::WindUpRecord& r : records[i]) stations[i].if_slip->resetSatellite(r.sat);
            ++cleared;
        }

    // ---- The record ----
    S.last_stop_s = now_s;
    S.last_gap_s = gap_s;
    ++S.stops;
    S.longest_s = std::max(S.longest_s, gap_s);
    S.arcs += arcs;
    S.arcs_through += through;
    S.arcs_set += set;
    S.arcs_no_orbit += no_orbit;
    S.steps += steps;
    S.detectors_cleared += cleared;
    traces.emitEvent(t, "WINDUP", "stop_walk", std::string(), std::string(), gap_s, horizon_s, "walk",
                     fmt::format("arcs={} through={} set={} no_orbit={} steps={} detectors={}", arcs, through, set, no_orbit,
                                 steps, cleared));
    log->warn("Network (wind-up): TOW {:.1f} is the first epoch after {:.0f} s without one: {} of {} live accumulators "
              "walked through ({} ended at the horizon, {} without an orbit); {} slip detector(s) started anew.",
              t.tow, gap_s, through, arcs, set, no_orbit, cleared);
}

int networkStopReturnRunEnd(const NetworkRunEndView& v) {
    if (!v.ctx.knobs.stop_windup_walk) return 0;
    v.log->warn("Network (wind-up, walk through a stop): {}",
                stopReturnRunEndText(v.config.phaseWindUpMaxGapS(), v.ctx.carry.stop_return));
    return 0;
}

}  // namespace GnssProcessor
