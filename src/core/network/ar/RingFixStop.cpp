/**
 * @file RingFixStop.cpp
 * @brief The held integers across a stop of the whole network (network.ring_fix.network_stop_s): the length of the
 *        stop, the run-end text and the seam (include/network/ar/RingFixStop.hpp).
 */
#include "network/ar/RingFixStop.hpp"

#include "network/ar/RingFix.hpp"        // NetworkRingFix, ringFixResumeStep
#include "network/ar/RingFixHold.hpp"    // networkRingFixReopenCarry, networkRingFixReleaseCascadeLink, networkRingFixTraceResumeEdges
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

std::optional<double> ringFixStopLength(double stop_s, const RingFixStopState& s, double now_s, double dt_s) {
    if (!(stop_s > 0.0)) return std::nullopt;
    const double gap_s = s.last_epoch_s >= 0.0 ? now_s - s.last_epoch_s : dt_s;
    if (!(gap_s > stop_s)) return std::nullopt;
    return gap_s;
}

std::string ringFixStopRunEndText(double stop_s, const RingFixStopState& s) {
    if (s.stops == 0)
        return fmt::format("no stop of the whole network longer than {:g} s: nothing answered.", stop_s);
    const double tod = std::fmod(s.last_stop_s, 86400.0);
    const int minutes = static_cast<int>(std::floor((tod < 0.0 ? tod + 86400.0 : tod) / 60.0));
    return fmt::format("{} stop{} of the whole network longer than {:g} s (the longest {:.0f} s, the last ended at "
                       "{:02d}:{:02d}); {} held link(s) and {} held cascade link(s) answered as after a tracking gap, "
                       "{} tree target(s) forgotten.",
                       s.stops, s.stops == 1 ? "" : "s", stop_s, s.longest_s, minutes / 60, minutes % 60, s.links,
                       s.cascade_links, s.targets);
}

void networkRingFixNetworkStop(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.carry.ring_fix || !(run.ctx.carry.ring_fix->network_stop_s > 0.0)) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the cascade links, the tree targets, the state
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX network_stop event
    const net::ArcTable& arc_rows = run.ctx.entities.arcs;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double dt_s = ep.clock.dt;
    // ---- End of the bindings ----
    RingFixStopState& S = rf.stop;
    const std::optional<double> gap_s = ringFixStopLength(rf.network_stop_s, S, now_s, dt_s);
    S.last_epoch_s = now_s;
    if (!gap_s) return;
    // Every held link, and every suspended one ("revalidate"), at the reading of a tracking gap nothing measured.
    // Neither the latch nor the chain is asked: the epoch's election has not run, and the answer is the same.
    std::map<RingFixLinkId, RingFixHoldObs> obs;
    for (const auto& [id, L] : rf.links) {
        if (!L.held && !L.crossing.active) continue;
        RingFixHoldObs o;
        const LocalCarry* c1 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, id.sig1}, &net::ArcState::amb);
        const LocalCarry* c2 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, id.sig2}, &net::ArcState::amb);
        // A carried entry older than the leveling carry's horizon ends in this epoch's PASS B: the link starts fresh.
        const auto lives = [&rf, now_s](const LocalCarry* c) {
            return c != nullptr && now_s - c->last_seen_s <= rf.max_gap_s;
        };
        o.carry_ok = lives(c1) && lives(c2);
        o.resume.cls = RingFixResumeClass::Unmeasured;
        obs[id] = o;
    }
    const std::vector<RingFixResumeEdge> edges = ringFixResumeStep(rf, obs, now_s);
    long long answered = 0;
    for (const RingFixResumeEdge& e : edges) {
        if (e.kind == RingFixResumeEdge::Kind::Clear) continue;
        const RingFixLink& L = rf.links.at(e.id);
        networkRingFixReopenCarry(run, ep, e.id, e.id.sig1, L.stamp1);
        networkRingFixReopenCarry(run, ep, e.id, e.id.sig2, L.stamp2);
        ++answered;
    }
    networkRingFixTraceResumeEdges(run, ep, edges);
    long long cascades = 0;
    for (auto& [id, CL] : rf.cascade_links) {
        if (!CL.held) continue;
        const RingFixCascade* c = rf.cascadeOf(id);
        if (c == nullptr) continue;
        networkRingFixReleaseCascadeLink(run, ep, id, *c, "resume");
        ++cascades;
    }
    // The last epoch's tree targets: a former tree edge is not held at them after the stop (networkRingFixHoldInherit).
    const long long targets = static_cast<long long>(rf.prev_targets.size());
    rf.prev_targets.clear();
    ++S.stops;
    S.longest_s = std::max(S.longest_s, *gap_s);
    S.last_stop_s = now_s;
    S.links += answered;
    S.cascade_links += cascades;
    S.targets += targets;
    traces.emitEvent(t, "RINGFIX", "network_stop", std::string(), std::string(), *gap_s, rf.network_stop_s,
                     ringFixResumeResponseName(rf.resume_response),
                     fmt::format("links={} cascade_links={} targets={}", answered, cascades, targets));
    log->warn("Network (ring fix): TOW {:.1f} ends a stop of the whole network of {:.0f} s (above {:g} s): {} held "
              "link(s) and {} held cascade link(s) answered as after a tracking gap ({}).",
              t.tow, *gap_s, rf.network_stop_s, answered, cascades, ringFixResumeResponseName(rf.resume_response));
}

}  // namespace GnssProcessor
