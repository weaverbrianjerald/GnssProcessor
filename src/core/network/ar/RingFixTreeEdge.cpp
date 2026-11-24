/**
 * @file RingFixTreeEdge.cpp
 * @brief The tree-edge test of the chain (network.ring_fix.tree_edge_test; card TET).  The statistic, the flag
 *        and their order are documented in network/ar/RingFixTreeEdge.hpp.
 */
#include "network/ar/RingFixTreeEdge.hpp"

#include "common/GnssIdentity.hpp"              // ArcId, SatId, SignalId
#include "network/ar/RingFixDecide.hpp"         // RingFixDecideReadings, RingFixDecideAudit
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"          // NetStation
#include "network/solve/ChainFrame.hpp"         // ChainEpochObs, ChainEdgeObs, ChainChordCycle
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <chrono>
#include <cmath>
#include <map>
#include <optional>
#include <set>

namespace GnssProcessor {

const char* ringFixTreeEdgeModeName(RingFixTreeEdgeMode m) {
    switch (m) {
        case RingFixTreeEdgeMode::Off:  return "off";
        case RingFixTreeEdgeMode::Flag: return "flag";
        case RingFixTreeEdgeMode::Cut:  return "cut";
    }
    return "?";
}

double ringFixTreeEdgeQuantile(bool wide_lane, int n) {
    // Bins of n: 5 to 7, 8 to 11, 12 to 19, 20 to 39, 40 and more (card TET, results, "The null").
    static constexpr double kNarrow[5] = {1.000, 1.000, 0.933, 0.850, 0.729};
    static constexpr double kWide[5] = {1.000, 1.000, 0.889, 0.897, 0.700};
    const int bin = n < 8 ? 0 : n < 12 ? 1 : n < 20 ? 2 : n < 40 ? 3 : 4;
    return wide_lane ? kWide[bin] : kNarrow[bin];
}

int ringFixTreeEdgeStep(double m, double lambda1, double lambda2) {
    if (!(lambda2 > lambda1) || !(lambda1 > 0.0)) return 0;
    // As card TET's tool: the first k in -2..2 that minimises |wrap(m + k K)|, K = f2 / (f1 - f2) = lambda1 / (lambda2 - lambda1).
    const double g = lambda1 / (lambda2 - lambda1);
    int best = -2;
    double best_abs = 2.0;
    for (int k = -2; k <= 2; ++k) {
        const double x = m + static_cast<double>(k) * g;
        const double after = std::abs(x - std::floor(x + 0.5));
        if (after < best_abs) {
            best_abs = after;
            best = k;
        }
    }
    return best;
}

std::vector<RingFixTreeEdgeEvent> ringFixTreeEdgeFlagStep(RingFixTreeEdgeTest& T,
                                                          const std::vector<RingFixTreeEdgeObs>& scored,
                                                          double now_s) {
    std::vector<RingFixTreeEdgeEvent> events;
    std::set<net::ArcTuple> present;
    for (const RingFixTreeEdgeObs& o : scored) present.insert(o.edge);
    // An edge that left the tree clears its flag first.
    for (auto it = T.edges.begin(); it != T.edges.end();) {
        if (present.count(it->first) != 0) { ++it; continue; }
        if (it->second.flagged) {
            RingFixTreeEdgeEvent e;
            e.raised = false;
            e.edge = it->first;
            e.cause = "gone";
            e.flagged_s = now_s - it->second.flag_s;
            events.push_back(e);
            ++T.clears;
        }
        it = T.edges.erase(it);
    }
    for (const RingFixTreeEdgeObs& o : scored) {
        const arcgraph::CrossingScore& sc = o.score;
        if (sc.n >= kRingFixTreeEdgeMinChords) ++T.scored;
        const bool meets = sc.n >= kRingFixTreeEdgeMinChords && sc.s > ringFixTreeEdgeQuantile(o.wide_lane, sc.n)
                        && std::abs(sc.m) >= kRingFixTreeEdgeMinAbsMean;
        RingFixTreeEdgeLink& L = T.edges[o.edge];
        if (meets) {
            ++L.standing;
            if (!L.flagged && L.standing >= kRingFixTreeEdgeStanding) {
                L.flagged = true;
                L.flag_s = now_s;
                RingFixTreeEdgeEvent e;
                e.edge = o.edge;
                e.score = sc;
                events.push_back(e);
                ++T.flags;
            }
            continue;
        }
        L.standing = 0;
        if (L.flagged) {
            RingFixTreeEdgeEvent e;
            e.raised = false;
            e.edge = o.edge;
            e.score = sc;
            e.cause = "score";
            e.flagged_s = now_s - L.flag_s;
            events.push_back(e);
            ++T.clears;
            L.flagged = false;
            L.flag_s = -1.0;
        }
    }
    return events;
}

namespace {

/// The family of a pair: its first band's group key, its second band, its wavelengths and its reading.
struct TreeEdgeFamily {
    std::string sig2;
    double lambda1{0.0};
    double lambda2{0.0};
    bool wide_lane{false};
};

/// The band-tagged arc of (station, satellite, signal), or none when the satellite or signal does not parse.
std::optional<ArcId> arcOf(int station, const std::string& sat, const std::string& signal) {
    const std::optional<SatId> s = SatId::parse(sat);
    if (!s) return std::nullopt;
    const std::optional<SignalId> g = SignalId::fromObsCode(s->sys, signal);
    if (!g) return std::nullopt;
    return ArcId{StationId{station}, *s, *g};
}

/// The stations on the child's side of a tree edge, from the record's edges of its group and component.
int stationsBehind(const ChainEpochObs& obs, const ChainEdgeObs& edge) {
    std::map<std::string, int> id;
    const auto vid = [&](const std::string& key) {
        const auto it = id.find(key);
        if (it != id.end()) return it->second;
        const int v = static_cast<int>(id.size());
        id.emplace(key, v);
        return v;
    };
    arcgraph::IntTree tree;
    for (const ChainEdgeObs& e : obs.edges) {
        if (e.group != edge.group || e.comp != edge.comp) continue;
        const int a = vid(e.child), b = vid(e.parent);
        tree.adj[a].insert(b);
        tree.adj[b].insert(a);
        tree.vertices.insert(a);
        tree.vertices.insert(b);
    }
    const std::set<int> side = arcgraph::childSide(tree, vid(edge.child), vid(edge.parent));
    int n = 0;
    for (const auto& [key, v] : id)
        if (side.count(v) != 0 && key.rfind("R:", 0) == 0) ++n;
    return n;
}

}  // namespace

void networkRingFixTreeEdgeTest(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                                const RingFixDecideAudit& audit) {
    if (!run.ctx.carry.ring_fix || run.ctx.carry.ring_fix->tree_edge_mode == RingFixTreeEdgeMode::Off) return;
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the test's state and counters (rf.tree_edge)
    NetworkRunTraces& traces = run.traces;          // written: the TREE_EDGE events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const ChainEpochObs* obs = ep.events.phase_datum.chain.get();
    const std::vector<RingFixDecideObs>& links = readings.links;
    const std::map<RingFixLinkId, RingFixGate>& gate_of = readings.gate_of;
    const std::map<RingFixLinkId, bool>& held_before = audit.held_before;
    // ---- End of the bindings ----
    RingFixTreeEdgeTest& T = rf.tree_edge;
    if (obs == nullptr || !obs->armed) return;
    const bool sample = (T.epochs % kRingFixTreeEdgeStride) == 0;
    ++T.epochs;
    if (!sample) return;
    ++T.sampled;
    const auto t_start = std::chrono::steady_clock::now();

    // The pair families of this epoch's chords: group "<system>|<band-1 signal>".
    std::map<std::string, TreeEdgeFamily> families;
    for (const RingFixDecideObs& o : links) {
        TreeEdgeFamily& f = families[o.id.sat.substr(0, 1) + "|" + o.id.sig1];
        f.sig2 = o.id.sig2;
        if (o.lambda1 > 0.0) f.lambda1 = o.lambda1;
        if (o.lambda2 > 0.0) f.lambda2 = o.lambda2;
        f.wide_lane = o.id.sat[0] == 'E';
    }
    // The tree edges of each family's first band, and the record's chord cycles by arc.
    std::map<std::string, std::vector<const ChainEdgeObs*>> edges_of;
    std::set<net::ArcTuple> tree_arcs;
    for (const ChainEdgeObs& e : obs->edges) {
        tree_arcs.insert({e.station, e.sat, e.signal});
        if (e.family == "pair" && families.count(e.group) != 0) edges_of[e.group].push_back(&e);
    }
    std::map<net::ArcTuple, const ChainChordCycle*> cycle_of;
    for (const ChainChordCycle& c : obs->chords) cycle_of[{c.station, c.sat, c.signal}] = &c;

    std::vector<RingFixTreeEdgeObs> scored;
    std::map<net::ArcTuple, const ChainEdgeObs*> edge_obs;
    for (const auto& [group, fam] : families) {
        const auto eit = edges_of.find(group);
        if (eit == edges_of.end()) continue;
        std::vector<arcgraph::CrossingEdge> edges;
        std::vector<net::ArcTuple> keys;
        for (const ChainEdgeObs* e : eit->second) {
            const std::optional<ArcId> a = arcOf(e->station, e->sat, e->signal);
            if (!a) continue;
            edges.push_back({*a, e->sat_is_child});
            keys.push_back({e->station, e->sat, e->signal});
            edge_obs[keys.back()] = e;
        }
        std::vector<arcgraph::CrossingChord> chords;
        for (const RingFixDecideObs& o : links) {
            if (o.id.sat.substr(0, 1) + "|" + o.id.sig1 != group || !o.have_float) continue;
            const auto hb = held_before.find(o.id);
            if (hb != held_before.end() && hb->second) continue;          // a held link is held by construction
            const net::ArcTuple k1{o.id.station, o.id.sat, o.id.sig1};
            if (tree_arcs.count(k1) != 0) continue;                         // a tree edge is no chord
            const auto cit = cycle_of.find(k1);
            const auto git = gate_of.find(o.id);
            if (cit == cycle_of.end() || git == gate_of.end() || !git->second.valid) continue;
            const std::optional<ArcId> a = arcOf(o.id.station, o.id.sat, o.id.sig1);
            if (!a) continue;
            const RingFixGate& g = git->second;
            const double rho = fam.wide_lane ? (o.f1 - o.f2) - static_cast<double>(g.wl)
                                             : g.n_if - static_cast<double>(g.n1);
            chords.push_back({*a, &cit->second->cycle, rho});
        }
        const std::vector<arcgraph::CrossingScore> sc = arcgraph::crossingScores(edges, chords, kRingFixTreeEdgeNear);
        for (std::size_t i = 0; i < sc.size(); ++i) scored.push_back({keys[i], fam.wide_lane, sc[i]});
    }

    const std::vector<RingFixTreeEdgeEvent> events = ringFixTreeEdgeFlagStep(T, scored, now_s);
    const auto name = [&](int i) {
        return (i >= 0 && static_cast<std::size_t>(i) < stations.size()) ? stations[static_cast<std::size_t>(i)].name
                                                                           : std::string("#") + std::to_string(i);
    };
    for (const RingFixTreeEdgeEvent& e : events) {
        const int station = std::get<0>(e.edge);
        const std::string& sat = std::get<1>(e.edge);
        const std::string& sig = std::get<2>(e.edge);
        const TreeEdgeFamily& fam = families[sat.substr(0, 1) + "|" + sig];
        const int k = fam.wide_lane ? 0 : ringFixTreeEdgeStep(e.score.m, fam.lambda1, fam.lambda2);
        std::string where;
        if (const auto it = edge_obs.find(e.edge); it != edge_obs.end()) {
            const ChainEdgeObs& eo = *it->second;
            where = fmt::format(" child={} parent={} depth={} comp={} behind={}", eo.child, eo.parent, eo.depth, eo.comp,
                                stationsBehind(*obs, eo));
        }
        if (e.raised) T.flagged_links.add({station, sat, sig + "/" + fam.sig2, -1});
        traces.emitEvent(t, "TREE_EDGE", e.raised ? "flag" : "clear", sat, name(station), e.score.s,
                         e.raised ? std::optional<double>(ringFixTreeEdgeQuantile(fam.wide_lane, e.score.n))
                                  : std::nullopt,
                         ringFixTreeEdgeModeName(rf.tree_edge_mode),
                         fmt::format("sig1={} sig2={} lane={} n={} m={:.3f} s={:.3f} k={}{}{}", sig, fam.sig2,
                                     fam.wide_lane ? "wide" : "narrow", e.score.n, e.score.m, e.score.s, k, where,
                                     e.raised ? std::string()
                                              : fmt::format(" cause={} flagged_s={:.0f}", e.cause, e.flagged_s)));
    }
    T.score_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_start).count();
}

}  // namespace GnssProcessor
