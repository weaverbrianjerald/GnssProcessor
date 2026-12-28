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
#include "network/slip/StopReturn.hpp"  // StopReturnState
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

std::optional<double> ringFixStopLength(double stop_s, const RingFixStopState& s, double now_s, double dt_s) {
    if (!(stop_s > 0.0)) return std::nullopt;
    const double gap_s = s.last_epoch_s >= 0.0 ? now_s - s.last_epoch_s : dt_s;
    if (!(gap_s > stop_s)) return std::nullopt;
    return gap_s;
}

std::string ringFixStopRunEndText(double stop_s, const RingFixStopState& s, double level, std::size_t waiting, bool stations) {
    if (s.stops == 0)
        return fmt::format("no stop of the whole network longer than {:g} s: nothing answered.", stop_s);
    const double tod = std::fmod(s.last_stop_s, 86400.0);
    const int minutes = static_cast<int>(std::floor((tod < 0.0 ? tod + 86400.0 : tod) / 60.0));
    const std::string answered =
        fmt::format("{} stop{} of the whole network longer than {:g} s (the longest {:.0f} s, the last ended at "
                    "{:02d}:{:02d}); {} held link(s) and {} held cascade link(s) answered as after a tracking gap, "
                    "{} tree target(s) forgotten.",
                    s.stops, s.stops == 1 ? "" : "s", stop_s, s.longest_s, minutes / 60, minutes % 60, s.links,
                    s.cascade_links, s.targets);
    if (!(level > 0.0)) return answered;
    return answered
         + fmt::format("  Test of the held integers at the level {:g}: {} link(s) suspended, {} carried phase bias(es) left "
                       "out; {} test(s): {} accepted, {} released ({} of them unproven at a station with a named arc), {} released with "
                       "a loop through an ended arc, {} kept "
                       "without a test; one cycle would have been missed too often on {} accepted link(s) and {} tree "
                       "edge(s); {} epoch(s) not solved again; {} link(s) still waiting.  Tree edges named {}: {} kept at the test "
                       "with their links released, {} unseated, {} kept in place with their links released, {} already gone, {} not "
                       "answered yet; of the unseated {} returned as links, {} held again at the old integers, {} at others, {} back in "
                       "the tree.",
                       level, s.suspended, s.phase_biases, s.tests, s.accepted, s.released, s.doubted, s.loops_ended, s.untested,
                       s.unproven_links, s.unproven_edges, s.not_solved, waiting, s.edges_named, s.edges_refused,
                       s.edges_unseated, s.edges_in_place, s.edges_gone,
                       s.edges_named - s.edges_refused - s.edges_unseated - s.edges_in_place - s.edges_gone, s.edges_returned,
                       s.edges_decided_same, s.edges_decided_other, s.edges_tree_again)
         + (stations ? fmt::format("  Stations taken as moved from route D {}.  Stations asked whether they moved {}: {} named ({} with an arc of their own named beside it; {} more had their name taken back), {} opened, "
                                   "{} refused by the frame's floor, {} left as they were with the stations that stayed held not shown at rest and "
                                   "{} with those shown to have moved; {} link(s) released with them, {} more unproven with the displacement "
                                   "unknown, {} tree edge(s) given up with them and {} still pinned; route A of the earthquake response did not ask at {} epoch(s).",
                                   s.stations_route_d, s.station_readings, s.stations_moved, s.stations_slipped, s.stations_taken_back, s.stations_opened, s.stations_refused,
                                   s.stations_undecided, s.stations_side_moved,
                                   s.moved_released, s.moved_unproven, s.moved_edges, s.moved_edges_staying, s.route_a_silent)
                     : std::string());
}

std::vector<RingFixResumeEdge> ringFixStopRelease(NetworkRingFix& rf, const std::vector<RingFixLinkId>& ids,
                                                  RingFixResumeClass cls, double now_s) {
    std::vector<RingFixResumeEdge> edges;
    RingFixCounters& C = rf.counters;
    for (const RingFixLinkId& id : ids) {
        const auto it = rf.links.find(id);
        if (it == rf.links.end() || !it->second.held) continue;
        RingFixLink& L = it->second;
        RingFixResumeEdge e;
        e.kind = RingFixResumeEdge::Kind::Release;
        e.id = id;
        e.cls = cls;
        e.n1 = L.n1;
        e.n2 = L.n2;
        ringFixUnholdLink(L, now_s, RingFixUnholdKind::Release);
        L.rebase_stamps = false;
        ++C.resume_released[static_cast<std::size_t>(cls)];
        ++C.released[static_cast<std::size_t>(RingFixRelease::Resume)];
        C.resume_links.add({id.station, id.sat, id.sig1 + "/" + id.sig2, L.ring});
        edges.push_back(std::move(e));
    }
    return edges;
}

bool ringFixStopEntryEnded(const NetworkRingFix& rf, double last_seen_s) {
    return rf.network_stop_test_level > 0.0 && last_seen_s < rf.stop.last_stop_s;
}

bool ringFixStopReleasedClock(const NetworkRingFix& rf, double last_fold_s, double now_s, double max_gap_s) {
    const RingFixStopState& S = rf.stop;
    if (!(rf.network_stop_test_level > 0.0) || !S.last_tested) return false;
    if (!(last_fold_s > 0.0) || last_fold_s > S.last_from_s || now_s < S.last_stop_s) return false;
    return (S.last_from_s - last_fold_s) + (now_s - S.last_stop_s) <= max_gap_s;
}

void networkRingFixStopRelease(NetworkRun& run, const NetworkEpoch& ep, const std::vector<RingFixLinkId>& ids,
                               RingFixResumeClass cls) {
    if (!run.ctx.carry.ring_fix || ids.empty()) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the counters
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    const std::vector<RingFixResumeEdge> edges = ringFixStopRelease(rf, ids, cls, now_s);
    for (const RingFixResumeEdge& e : edges) {
        const RingFixLink& L = rf.links.at(e.id);
        networkRingFixReopenCarry(run, ep, e.id, e.id.sig1, L.stamp1);
        networkRingFixReopenCarry(run, ep, e.id, e.id.sig2, L.stamp2);
    }
    networkRingFixTraceResumeEdges(run, ep, edges);
}

void networkRingFixNetworkStop(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.carry.ring_fix || !(run.ctx.carry.ring_fix->network_stop_s > 0.0)) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the cascade links, the tree targets, the state
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX network_stop event
    std::set<std::pair<std::string, std::string>>& phase_bias_out =
        run.ctx.carry.phase_anchor_reref;           // written: the carried phase biases left out (with the test)
    const std::vector<CarryPrior>& prev_carry = run.ctx.carry.prev_carry;
    const StopReturnState& walk = run.ctx.carry.stop_return;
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
    const bool tested = rf.network_stop_test_level > 0.0;
    // An arc lives through the stop when its wind-up was walked through it.  A stop the walk did not act on is shorter
    // than the accumulator's own horizon, and no accumulator restarts in it.
    const bool walked = walk.last_stop_s == now_s;
    const auto arcLives = [&walk, walked](int station, const std::string& sat) {
        return !walked || walk.through.count({station, sat}) != 0;
    };
    // Every held link, and every suspended one ("revalidate"), at the reading of a tracking gap nothing measured.
    // Neither the latch nor the chain is asked: the epoch's election has not run, and the answer is the same.
    // With the test, a held link whose arc lives waits for it instead, and one whose arc ended is released.
    std::map<RingFixLinkId, RingFixHoldObs> obs;
    std::vector<RingFixLinkId> waiting, ended;
    for (const auto& [id, L] : rf.links) {
        if (!L.held && !L.crossing.active) continue;
        if (tested && L.held) {
            (arcLives(id.station, id.sat) ? waiting : ended).push_back(id);
            continue;
        }
        RingFixHoldObs o;
        const LocalCarry* c1 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, id.sig1}, &net::ArcState::amb);
        const LocalCarry* c2 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, id.sig2}, &net::ArcState::amb);
        // An entry past the leveling carry's horizon counts as missing: it folds at its birth variance or not at all.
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
    networkRingFixStopRelease(run, ep, ended, RingFixResumeClass::Unmeasured);
    answered += static_cast<long long>(ended.size());
    for (const RingFixLinkId& id : waiting) {
        // No float crosses the stop beside the integers: the carried entries re-open whatever re-levelled them, and the
        // release step takes their new stamps as the baseline instead of reading the re-open as a refloat.
        networkRingFixReopenCarry(run, ep, id, id.sig1, std::numeric_limits<double>::infinity());
        networkRingFixReopenCarry(run, ep, id, id.sig2, std::numeric_limits<double>::infinity());
        rf.links.at(id).rebase_stamps = true;
        rf.stop_pending.insert(id);
    }
    long long phase_biases = 0;
    if (tested)
        for (const CarryPrior& cp : prev_carry)
            if (cp.kind == SharedParamKind::PhaseBias && phase_bias_out.insert({cp.sat, cp.signal}).second) ++phase_biases;
    long long cascades = 0;
    for (auto& [id, CL] : rf.cascade_links) {
        if (!CL.held) continue;
        const RingFixCascade* c = rf.cascadeOf(id);
        if (c == nullptr) continue;
        networkRingFixReleaseCascadeLink(run, ep, id, *c, "resume");
        ++cascades;
    }
    // The last epoch's tree targets: a former tree edge is not held at them after the stop (networkRingFixHoldInherit).
    // With the test the targets of the living arcs stay: such an edge is held at them, and tested with the others.
    const std::size_t targets_before = rf.prev_targets.size();
    for (auto it = rf.prev_targets.begin(); it != rf.prev_targets.end();)
        it = tested && arcLives(std::get<0>(it->first), std::get<1>(it->first)) ? std::next(it) : rf.prev_targets.erase(it);
    const long long targets = static_cast<long long>(targets_before - rf.prev_targets.size());
    ++S.stops;
    S.longest_s = std::max(S.longest_s, *gap_s);
    S.last_stop_s = now_s;
    S.last_from_s = now_s - *gap_s;
    S.last_tested = false;
    S.stations_asked.clear();
    S.held_side = HeldSideFit{};
    S.links += answered;
    S.cascade_links += cascades;
    S.targets += targets;
    S.first_test_open = tested;
    S.suspended += static_cast<long long>(waiting.size());
    S.phase_biases += phase_biases;
    traces.emitEvent(t, "RINGFIX", "network_stop", std::string(), std::string(), *gap_s, rf.network_stop_s,
                     tested ? "test" : ringFixResumeResponseName(rf.resume_response),
                     fmt::format("links={} cascade_links={} targets={}", answered, cascades, targets)
                         + (tested ? fmt::format(" suspended={} phase_biases={}", waiting.size(), phase_biases)
                                   : std::string()));
    log->warn("Network (ring fix): TOW {:.1f} ends a stop of the whole network of {:.0f} s (above {:g} s): {} held "
              "link(s) and {} held cascade link(s) answered as after a tracking gap ({}).",
              t.tow, *gap_s, rf.network_stop_s, answered, cascades, ringFixResumeResponseName(rf.resume_response));
    if (tested)
        log->warn("Network (ring fix): {} held link(s) wait for the joint test; {} carried phase bias(es) left out of this "
                  "epoch.", waiting.size(), phase_biases);
}

}  // namespace GnssProcessor
