/**
 * @file RingFixTreeEdge.cpp
 * @brief The tree-edge test of the chain (network.ring_fix.tree_edge_test).  The statistic, the flag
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

#include <algorithm>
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

const char* ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome o) {
    switch (o) {
        case RingFixTreeEdgeCutOutcome::Pending:  return "pending";
        case RingFixTreeEdgeCutOutcome::Deseated: return "deseated";
        case RingFixTreeEdgeCutOutcome::InPlace:  return "in_place";
        case RingFixTreeEdgeCutOutcome::Gone:     return "gone";
    }
    return "?";
}

double ringFixTreeEdgeQuantile(bool wide_lane, int n) {
    // Bins of n: 5 to 7, 8 to 11, 12 to 19, 20 to 39, 40 and more (the null: at this function's declaration).
    static constexpr double kNarrow[5] = {1.000, 1.000, 0.933, 0.850, 0.729};
    static constexpr double kWide[5] = {1.000, 1.000, 0.889, 0.897, 0.700};
    const int bin = n < 8 ? 0 : n < 12 ? 1 : n < 20 ? 2 : n < 40 ? 3 : 4;
    return wide_lane ? kWide[bin] : kNarrow[bin];
}

int ringFixTreeEdgeStep(double m, double lambda1, double lambda2) {
    if (!(lambda2 > lambda1) || !(lambda1 > 0.0)) return 0;
    // The first k in -2..2 that minimises |wrap(m + k K)|, K = f2 / (f1 - f2) = lambda1 / (lambda2 - lambda1).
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

std::vector<std::size_t> ringFixTreeEdgeChooseCuts(const RingFixTreeEdgeTest& T,
                                                   const std::vector<RingFixTreeEdgeObs>& scored) {
    std::set<std::string> pending;
    for (const auto& [edge, req] : T.requests) pending.insert(req.group);
    std::map<std::string, std::size_t> best;
    const auto weight = [&](std::size_t i) { return static_cast<double>(scored[i].score.n) * scored[i].score.s; };
    for (std::size_t i = 0; i < scored.size(); ++i) {
        const RingFixTreeEdgeObs& o = scored[i];
        if (pending.count(o.group) != 0) continue;
        const auto it = T.edges.find(o.edge);
        if (it == T.edges.end() || !it->second.flagged) continue;
        const auto b = best.find(o.group);
        if (b == best.end() || weight(i) > weight(b->second)) best[o.group] = i;
    }
    std::vector<std::size_t> out;
    for (const auto& [group, i] : best) out.push_back(i);
    std::sort(out.begin(), out.end());
    return out;
}

namespace {

/// The family of a pair: its second band, its wavelengths and its reading (kept by its first band's group key).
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
    const auto name = [&](int i) {
        return (i >= 0 && static_cast<std::size_t>(i) < stations.size()) ? stations[static_cast<std::size_t>(i)].name
                                                                           : std::string("#") + std::to_string(i);
    };
    // Under "cut", every epoch: each cut link's return as a chord and its next decision.
    if (rf.tree_edge_mode == RingFixTreeEdgeMode::Cut && !T.cut.empty()) {
        std::set<net::ArcTuple> tree_now;
        for (const ChainEdgeObs& e : obs->edges) tree_now.insert({e.station, e.sat, e.signal});
        std::map<net::ArcTuple, const RingFixDecideObs*> read_of;
        for (const RingFixDecideObs& o : links) read_of[{o.id.station, o.id.sat, o.id.sig1}] = &o;
        for (auto it = T.cut.begin(); it != T.cut.end();) {
            const net::ArcTuple& edge = it->first;
            RingFixTreeEdgeCut& c = it->second;
            const int station = std::get<0>(edge);
            const std::string& sat = std::get<1>(edge);
            const std::string& sig1 = std::get<2>(edge);
            const auto r = read_of.find(edge);
            const RingFixDecideObs* reading = r == read_of.end() ? nullptr : r->second;
            if (!c.returned && reading != nullptr && reading->have_float && tree_now.count(edge) == 0) {
                c.returned = true;
                ++T.returned;
                traces.emitEvent(t, "TREE_EDGE", "chord", sat, name(station), std::nullopt, std::nullopt,
                                 ringFixTreeEdgeCutOutcomeName(c.outcome),
                                 fmt::format("sig1={} sig2={} after_cut_s={:.0f}", sig1, c.sig2, now_s - c.cut_s));
            }
            const RingFixLink* L = nullptr;
            for (const auto& [id, link] : rf.links)
                if (id.station == station && id.sat == sat && id.sig1 == sig1) { L = &link; break; }
            if (L == nullptr || !L->held || !(L->decided_s > c.cut_s)) { ++it; continue; }
            const bool same = c.have_bar && L->n1 == c.bar_n1 && L->n2 == c.bar_n2;
            ++(same ? T.decided_same : T.decided_new);
            std::string truth = "unknown";
            if (reading != nullptr && reading->have_truth) {
                const bool right = reading->trueAt(L->n1, L->n2);
                ++(right ? T.decided_right : T.decided_wrong);
                truth = right ? std::string("right") : fmt::format("wrong ({}/{})", reading->truth1 + reading->tree_off1,
                                                                       reading->truth2 + reading->tree_off2);
            }
            traces.emitEvent(t, "TREE_EDGE", "decide", sat, name(station), std::nullopt, std::nullopt,
                             same ? "barred_integers" : "new_integers",
                             fmt::format("sig1={} sig2={} n1={} n2={} bar={} after_cut_s={:.0f} inherited={} truth={}",
                                         sig1, c.sig2, L->n1, L->n2,
                                         c.have_bar ? fmt::format("{}/{}", c.bar_n1, c.bar_n2) : std::string("none"),
                                         L->decided_s - c.cut_s, L->inherited ? 1 : 0, truth));
            it = T.cut.erase(it);
        }
    }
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
        for (std::size_t i = 0; i < sc.size(); ++i) scored.push_back({keys[i], fam.wide_lane, sc[i], group});
    }

    std::vector<RingFixTreeEdgeEvent> events = ringFixTreeEdgeFlagStep(T, scored, now_s);
    // Under "cut": per family, the flagged edge with the largest n x s, cut at the next election; every edge of the
    // family restarts its standing count, and a standing flag clears with cause "cut".
    if (rf.tree_edge_mode == RingFixTreeEdgeMode::Cut) {
        std::map<net::ArcTuple, arcgraph::CrossingScore> score_of;
        for (const RingFixTreeEdgeObs& x : scored) score_of[x.edge] = x.score;
        for (const std::size_t i : ringFixTreeEdgeChooseCuts(T, scored)) {
            const RingFixTreeEdgeObs& o = scored[i];
            const TreeEdgeFamily& fam = families[o.group];
            const int station = std::get<0>(o.edge);
            const std::string& sat = std::get<1>(o.edge);
            RingFixTreeEdgeCut c;
            c.group = o.group;
            c.sig2 = fam.sig2;
            c.wide_lane = fam.wide_lane;
            c.n = o.score.n;
            c.m = o.score.m;
            c.s = o.score.s;
            c.k = fam.wide_lane ? 0 : ringFixTreeEdgeStep(o.score.m, fam.lambda1, fam.lambda2);
            c.flag_s = T.edges[o.edge].flag_s;
            c.request_s = now_s;
            // The integers the cut bars: the edge's pins on both bands, from this election's record.
            std::optional<double> k1, k2;
            for (const ChainEdgeObs& e : obs->edges) {
                if (e.station != station || e.sat != sat || !(e.lambda_m > 0.0)) continue;
                if (e.signal == std::get<2>(o.edge)) k1 = e.target_m / e.lambda_m;
                if (e.signal == fam.sig2) k2 = e.target_m / e.lambda_m;
            }
            if (k1 && k2) {
                c.have_bar = true;
                c.bar_n1 = std::llround(*k1);
                c.bar_n2 = std::llround(*k2);
            }
            T.requests[o.edge] = c;
            ++T.requested;
            for (auto& [edge, L] : T.edges) {
                if (std::get<1>(edge).substr(0, 1) + "|" + std::get<2>(edge) != o.group) continue;
                L.standing = 0;
                if (!L.flagged) continue;
                RingFixTreeEdgeEvent e;
                e.raised = false;
                e.edge = edge;
                e.score = score_of[edge];
                e.cause = "cut";
                e.flagged_s = now_s - L.flag_s;
                events.push_back(e);
                ++T.clears;
                L.flagged = false;
                L.flag_s = -1.0;
            }
        }
    }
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
