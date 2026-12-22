/**
 * @file RealTimeEngineWindUpRestart.cpp
 * @brief The wind-up accumulator across a skipped epoch, and the response to a restart of it.
 *
 * The walk keeps the accumulator continuous through epochs the waiting queue skips; the response re-floats the
 * ambiguities a restart leaves wrong by whole cycles (estimation.cycle_slip.windup_restart_refloat).  Which ambiguities
 * those are is decided in realtime/WindUpRestartResponse.hpp, without an engine.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"
#include "realtime/WindUpRestartResponse.hpp"   // the ambiguities a wind-up restart re-floats

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

// =====================================================================
// The wind-up accumulator across a skip, and the response to its restart
// (estimation.cycle_slip.windup_restart_refloat; armed without the key by the waiting queue)
// =====================================================================
//
// In accumulated mode the modelled wind-up of a satellite is unwrapped from the last epoch the model saw it.  A
// satellite unseen for more than estimation.phase_windup_max_gap_s restarts from the raw angle, and the model steps by
// whole cycles on every band while the phase goes on: no loss-of-lock bit, no slip test, and every integer held on
// the satellite wrong by that number (a reference satellite's step reaches every pair of its system).  Two parts:
//  - the walk: a network epoch the waiting queue skips still advances the accumulator (geometry only), so a skip of
//    any length unwraps at the network interval as an unbroken run does;
//  - the response: what restarts anyway (a gap of the receiver itself, a satellite unseen through the skip) re-floats
//    the restarted satellite, a reference satellite its system (realtime/WindUpRestartResponse.hpp).
// The ledger is cleared at each drain: every entry it holds was recorded after the last drain, and a restart at an
// epoch that never reached the update steps the arc the filter carries all the same.

std::size_t RealTimeEngine::walkWindUpThrough(const std::vector<RinexObservation>& obs) {
    if (obs.empty() || !config_.accumulatePhaseWindUp() || !config_.getModelCorrections().enable_phase_windup) return 0;
    // From the filter's own position only: before the first processed epoch the position is the seed of
    // seedInitialState (configured, RINEX or the Earth-centred fallback), not one to walk from.
    if (epoch_count_ == 0) return 0;
    const Eigen::Vector3d rx = ppp_state_.position;
    if (!rx.allFinite() || rx.norm() < 1.0e6) return 0;
    const auto& active = config_.getActiveSystems();
    std::size_t walked = 0;
    for (const RinexObservation& o : obs) {
        const char* name = o.system == System::Unknown ? nullptr : systemName(o.system);   // the active systems only
        if (!name || std::find(active.begin(), active.end(), name) == active.end()) continue;
        bool has_phase = false;   // the accumulator is advanced where a modelled epoch would advance it
        for (const auto& kv : o.measurements)
            if (kv.first.size() >= 3 && obsTypeOf(kv.first) == ObsType::Phase && std::isfinite(kv.second)
                && kv.second != 0.0) { has_phase = true; break; }
        if (has_phase && ppp_model_->walkWindUp(o.satellite, o.system, o.time, rx)) ++walked;
    }
    ++wu_restart_counters_.walk_epochs;
    wu_restart_counters_.walk_satellites += static_cast<long long>(walked);
    return walked;
}

/**
 * @brief The response to a restart of the wind-up accumulator (RealTimeEngineWindUpRestart.cpp): every ambiguity of a
 *        restarted satellite is reset, every ambiguity of a restarted reference satellite's system
 *        (@ref windUpRestartTargets); one line per restart with the satellite named, one consumer-trace event per
 *        ambiguity, and the ledger cleared.  Runs after the slip tests and before the network's step reactions.
 *        Its arming gate is its first statement: off, the ledger is left as before.
 * @param ctx The epoch context (the epoch prefix).
 */
void RealTimeEngine::respondToWindUpRestarts_(RtEpochContext& ctx) {
    if (!windUpRestartResponseArmed()) return;   // arming gate: off, the ledger is left as before
    const auto& ledger = ppp_model_->antenna().wuRestarts();
    if (ledger.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    std::vector<WindUpRestartEntry> restarted;
    restarted.reserve(ledger.size());
    for (const auto& [sat, rec] : ledger) restarted.push_back({ sat, rec.gap_s });
    // The reference satellites: the state's live pivot set and the measurement model's map, whichever names one.
    std::set<std::string> references = state_manager_->getFrozenPivotSatellites();
    for (const auto& [cons, sat] : meas_model_->getBssdPivotSatellites()) references.insert(sat);
    std::vector<std::string> keys;
    keys.reserve(state_manager_->getAmbiguities().size());
    for (const auto& [key, idx] : state_manager_->getAmbiguities()) keys.push_back(key);
    const double reset_std = config_.getAmbiguityStd();
    WindUpRestartCounters& C = wu_restart_counters_;
    for (const WindUpRestartTarget& t : windUpRestartTargets(restarted, references, keys)) {
        ++C.restarts;
        if (t.reference) ++C.reference_restarts;
        if (t.within_system) ++C.within_system;
        int n = 0;
        for (const std::string& key : t.keys) {
            if (!state_manager_->resetAmbiguity(key, reset_std)) continue;
            ++n;
            const auto parts = StateKeys::parseAmbiguityKey(key);
            noteConsumerSatEvent_(parts->satellite + "|" + parts->signal, "wu_restart");   // no-op unarmed
            noteAmbLevelDisturbed_(parts->satellite);                                       // no-op unarmed
        }
        C.refloated += n;
        if (n == 0 && !t.within_system) ++C.none_live;
        const char* what = t.reference ? (t.within_system ? ", a reference of a system re-floated already"
                                                           : ", a reference satellite: its system re-floated")
                                       : (t.within_system ? ", its system re-floated by its reference" : "");
        log->info("{}Wind-up restart: {} after {:.0f} s{}: {} ambiguit{} re-floated", ctx.epoch_prefix, t.sat,
                  t.gap_s, what, n, n == 1 ? "y" : "ies");
    }
    ppp_model_->antenna().clearWuRestarts();
}

/**
 * @brief The run-end line of the restart response and of the accumulator's walk.  Silent unless armed.  Called
 *        at the same tails as @c logPairStepSummary.
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logWindUpRestartSummary(const char* tag) const {
    if (!windUpRestartResponseArmed()) return;   // silent unless armed (byte-identical)
    const WindUpRestartCounters& C = wu_restart_counters_;
    log_manager_.getLogger("rt_engine")->info(
        "[RT] Wind-up restart response ({}, armed by {}): {} restart(s), {} of a reference satellite (its system "
        "re-floated), {} within a re-floated system; {} ambiguit(ies) re-floated, {} restart(s) with none live; the "
        "accumulator walked through {} skipped network epoch(s), {} satellite-epoch(s){}",
        tag, config_.getCycleSlipConfig().windup_restart_refloat ? "estimation.cycle_slip.windup_restart_refloat"
                                                                 : "the waiting queue",
        C.restarts, C.reference_restarts, C.within_system, C.refloated, C.none_live, C.walk_epochs,
        C.walk_satellites,
        config_.accumulatePhaseWindUp() ? ""
                                        : "; inert: the wind-up is not accumulated (estimation.accumulate_phase_windup off)");
}

}  // namespace GnssProcessor
