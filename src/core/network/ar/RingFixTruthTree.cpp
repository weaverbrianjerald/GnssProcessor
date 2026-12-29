/**
 * @file RingFixTruthTree.cpp
 * @brief The truth audit's judgement of the tree's links (network/ar/RingFixTruthTree.hpp).
 */

#include "network/ar/RingFixTruthTree.hpp"

#include "common/GnssIdentity.hpp"        // SatId
#include "network/ar/ArcGraph.hpp"        // arcgraph::CycleTerm
#include "network/ar/RingFixDecide.hpp"   // RingFixDecideChain, RingFixDecideReadings
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"    // NetStation
#include "network/solve/ChainFrame.hpp"   // ChainEpochObs, ChainChordCycle
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"       // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>
#include <utility>

namespace GnssProcessor {

namespace {

/// The stations and satellites of a signal's links, numbered: the stations in roster order, then the satellites.
struct Ends {
    std::vector<int>                 station;   ///< Vertex -> roster index.
    std::vector<std::string>         sat;       ///< Vertex less the number of stations -> satellite.
    std::vector<std::pair<int, int>> of;        ///< Link -> its station's and its satellite's vertex.
    std::vector<std::vector<int>>    at;        ///< Vertex -> its links.
};

using Shifts = std::vector<std::optional<long long>>;   ///< By vertex.

Ends endsOf(const std::vector<RingFixTruthLink>& links) {
    Ends V;
    std::map<int, int>         station;
    std::map<std::string, int> sat;
    for (const RingFixTruthLink& l : links) {
        station.emplace(l.station, 0);
        sat.emplace(l.sat, 0);
    }
    int n = 0;
    for (auto& [s, v] : station) { v = n++; V.station.push_back(s); }
    for (auto& [s, v] : sat) { v = n++; V.sat.push_back(s); }
    V.at.resize(static_cast<std::size_t>(n));
    for (std::size_t i = 0; i < links.size(); ++i) {
        V.of.emplace_back(station.at(links[i].station), sat.at(links[i].sat));
        V.at[static_cast<std::size_t>(V.of[i].first)].push_back(static_cast<int>(i));
        V.at[static_cast<std::size_t>(V.of[i].second)].push_back(static_cast<int>(i));
    }
    return V;
}

/// Gives every vertex without a shift the one most of its links to shifted vertices ask for (the smaller on a tie), the
/// vertex with the most agreeing links first.  Where nothing is linked to a shift, the station with the most links takes 0.
void grow(const std::vector<RingFixTruthLink>& links, const Ends& V, Shifts& a) {
    std::vector<std::map<long long, int>> votes(V.at.size());
    const auto tell = [&](std::size_t u) {
        for (const int i : V.at[u]) {
            const auto [s, v] = V.of[static_cast<std::size_t>(i)];
            const std::size_t w = static_cast<std::size_t>(static_cast<std::size_t>(s) == u ? v : s);
            if (!a[w]) ++votes[w][links[static_cast<std::size_t>(i)].off - *a[u]];
        }
    };
    for (std::size_t u = 0; u < a.size(); ++u)
        if (a[u]) tell(u);
    for (;;) {
        std::optional<std::size_t> next;
        int       most  = 0;
        long long shift = 0;
        for (std::size_t u = 0; u < a.size(); ++u) {
            if (a[u]) continue;
            for (const auto& [m, n] : votes[u])
                if (n > most) { most = n; next = u; shift = m; }
        }
        if (!next)
            for (std::size_t u = 0; u < V.station.size(); ++u)
                if (!a[u] && (!next || V.at[u].size() > V.at[*next].size())) next = u;
        if (!next) return;   // a satellite left over would have a link to a station with a shift
        a[*next] = shift;
        tell(*next);
    }
}

/// Moves one vertex's shift at a time, the move that leaves the fewest links off, until none leaves fewer.
/// @param kept A link whose two ends stay where they are (-1: none).
/// @return Each link's error under the shifts.
std::vector<long long> settle(const std::vector<RingFixTruthLink>& links, const Ends& V, Shifts& a, int kept = -1) {
    const std::pair<int, int> fast = kept < 0 ? std::make_pair(-1, -1) : V.of[static_cast<std::size_t>(kept)];
    std::vector<long long> r(links.size());
    for (std::size_t i = 0; i < links.size(); ++i)
        r[i] = links[i].off - *a[static_cast<std::size_t>(V.of[i].first)] - *a[static_cast<std::size_t>(V.of[i].second)];
    while (std::any_of(r.begin(), r.end(), [](long long x) { return x != 0; })) {
        int         gain = 0;
        std::size_t best = 0;
        long long   move = 0;
        for (std::size_t u = 0; u < V.at.size(); ++u) {
            if (static_cast<int>(u) == fast.first || static_cast<int>(u) == fast.second) continue;
            std::map<long long, int> count;
            for (const int i : V.at[u]) ++count[r[static_cast<std::size_t>(i)]];
            const auto zero  = count.find(0);
            const int  right = zero == count.end() ? 0 : zero->second;
            for (const auto& [m, n] : count)
                if (m != 0 && n - right > gain) { gain = n - right; best = u; move = m; }
        }
        if (gain == 0) break;
        *a[best] += move;
        for (const int i : V.at[best]) r[static_cast<std::size_t>(i)] -= move;
    }
    return r;
}

/// @return How many links are off.
std::size_t off(const std::vector<long long>& r) {
    return r.size() - static_cast<std::size_t>(std::count(r.begin(), r.end(), 0LL));
}

/// @return The shifts by vertex; none where @p shifts has none.
Shifts byVertex(const Ends& V, const RingFixTruthShifts& shifts) {
    Shifts a(V.at.size());
    const std::size_t n_sta = V.station.size();
    for (std::size_t u = 0; u < n_sta; ++u)
        if (const auto it = shifts.station.find(V.station[u]); it != shifts.station.end()) a[u] = it->second;
    for (std::size_t u = 0; u < V.sat.size(); ++u)
        if (const auto it = shifts.sat.find(V.sat[u]); it != shifts.sat.end()) a[n_sta + u] = it->second;
    return a;
}

/// One tree link of the epoch, its signals together.
struct TreeLink {
    bool        closed{false};   ///< A held link closes through it in one of its signals.
    long long   err{0};          ///< The error of its first wrong signal (cycles).
    std::string wrong;           ///< "L1C -1 L5Q -1"; empty when it is right.
    bool        sure{false};     ///< Wrong in every shortest answer of one of its signals.
};

}  // namespace

std::vector<long long> ringFixTruthSettle(const std::vector<RingFixTruthLink>& links, RingFixTruthShifts& shifts) {
    const Ends V = endsOf(links);
    const std::size_t n_sta = V.station.size();
    Shifts a = byVertex(V, shifts);
    grow(links, V, a);
    std::vector<long long> r = settle(links, V, a);
    if (off(r) > 0) {
        Shifts b(V.at.size());
        grow(links, V, b);
        std::vector<long long> q = settle(links, V, b);
        if (off(q) < off(r)) {
            r = std::move(q);
            a = std::move(b);
        }
    }
    shifts = {};
    for (std::size_t u = 0; u < n_sta; ++u) shifts.station[V.station[u]] = *a[u];
    for (std::size_t u = 0; u < V.sat.size(); ++u) shifts.sat[V.sat[u]] = *a[n_sta + u];
    return r;
}

std::vector<bool> ringFixTruthTies(const std::vector<RingFixTruthLink>& links, const RingFixTruthShifts& shifts) {
    constexpr std::size_t kAsked = 24;   // links off in a signal above which the question is not asked: three searches a link
    std::vector<bool> tied(links.size(), false);
    const Ends   V = endsOf(links);
    const Shifts a = byVertex(V, shifts);
    if (std::any_of(a.begin(), a.end(), [](const auto& x) { return !x; })) return tied;   // shifts of other links
    std::vector<long long> r(links.size());
    for (std::size_t i = 0; i < links.size(); ++i)
        r[i] = links[i].off - *a[static_cast<std::size_t>(V.of[i].first)] - *a[static_cast<std::size_t>(V.of[i].second)];
    const std::size_t named = off(r);
    for (std::size_t i = 0; i < links.size(); ++i) {
        if (r[i] == 0) continue;
        const std::size_t s = static_cast<std::size_t>(V.of[i].first), v = static_cast<std::size_t>(V.of[i].second);
        Shifts by_station = a, by_sat = a, anew(a.size());
        *by_station[s] += r[i];
        *by_sat[v] += r[i];
        anew[s] = 0;
        anew[v] = links[i].off;
        tied[i] = named > kAsked;
        for (Shifts* b : {&by_station, &by_sat, &anew}) {
            if (tied[i]) break;
            grow(links, V, *b);   // the third start alone has shifts to find
            tied[i] = off(settle(links, V, *b, static_cast<int>(i))) <= named;
        }
    }
    return tied;
}

void networkRingFixTruthTree(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideChain& chain,
                             RingFixDecideReadings& readings) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->truth) return;   // the gate, before the bindings read the truth
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the truth's shifts and wrong tree links, the tree counters
    RingFixTruth& T = *rf.truth;
    NetworkRunTraces& traces = run.traces;          // written: RINGFIX truth_tree
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<ChainEdgeObs>& edges = ep.events.phase_datum.chain->edges;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    std::vector<RingFixDecideObs>& links = readings.links;   // written: tree_off1, tree_off2, truth_tied
    std::vector<RingFixTruthSignal>& signals = readings.truth_signals;   // written
    // ---- End of the bindings ----
    std::vector<std::vector<std::pair<int, SatId>>> closed;   // by signal: the tree links on a held link's cycle (station, satellite)
    const auto signalsOf = [&](const RingFixLinkId& id) {   // the first of the pair's two entries
        for (std::size_t g = 0; g < signals.size(); g += 2)
            if (signals[g].holds(id)) return g;
        for (const bool second : {false, true}) {
            RingFixTruthSignal s;
            s.sys = id.sat.substr(0, 1);
            s.sig1 = id.sig1;
            s.sig2 = id.sig2;
            s.second = second;
            signals.push_back(std::move(s));
            closed.emplace_back();
        }
        return signals.size() - 2;
    };
    const auto trueOf = [&](int station, const std::string& sat, const std::string& sig, long long& n) {
        return ringFixTruthN(T, station, sat, sig, now_s, t.tow, n);
    };
    // The held links, and the tree links their cycles close through.
    for (const RingFixDecideObs& o : links) {
        if (!o.have_truth) continue;
        const std::size_t g = signalsOf(o.id);
        const auto        held = rf.links.find(o.id);
        if (held == rf.links.end() || !held->second.held) continue;
        for (const std::size_t k : {g, g + 1}) {
            RingFixTruthSignal& s = signals[k];
            long long           n = 0;
            if (!trueOf(o.id.station, o.id.sat, s.signal(), n)) continue;
            s.links.push_back({o.id.station, o.id.sat, (s.second ? held->second.n2 : held->second.n1) - n});
            const auto cycle = chain.cyc_of.find({o.id.station, o.id.sat, s.signal()});
            if (cycle == chain.cyc_of.end()) continue;
            for (const arcgraph::CycleTerm& term : cycle->second->cycle.terms)
                closed[k].emplace_back(term.arc.station.index, term.arc.sat);
        }
    }
    // The tree's links with an integer target, then each signal's links that are off by themselves.
    std::map<std::pair<int, std::string>, TreeLink> tree;
    std::map<RingFixLinkId, bool> held_tied;   // a held link named wrong -> on a tie in every signal that names it
    for (std::size_t k = 0; k < signals.size(); ++k) {
        RingFixTruthSignal&                 s = signals[k];
        std::vector<std::pair<int, SatId>>& on_cycle = closed[k];
        s.n_held = s.links.size();
        std::sort(on_cycle.begin(), on_cycle.end());
        on_cycle.erase(std::unique(on_cycle.begin(), on_cycle.end()), on_cycle.end());
        for (const ChainEdgeObs& e : edges) {
            if (e.signal != s.signal() || e.sat.empty() || e.sat[0] != s.sys[0] || !(e.lambda_m > 0.0)) continue;
            const double target = e.target_m / e.lambda_m;
            long long    n = 0;
            if (!std::isfinite(target) || std::abs(target - std::round(target)) > 1e-6 || !trueOf(e.station, e.sat, e.signal, n)) continue;
            s.links.push_back({e.station, e.sat, std::llround(target) - n});
        }
        RingFixTruthShifts& shifts = T.shifts[s.key()];
        const std::vector<long long> err = ringFixTruthSettle(s.links, shifts);
        const std::vector<bool> tied = off(err) > 0 ? ringFixTruthTies(s.links, shifts) : std::vector<bool>(err.size(), false);
        for (std::size_t i = 0; i < s.n_held; ++i) {
            if (err[i] == 0) continue;
            const auto [it, first] = held_tied.try_emplace(RingFixLinkId{s.links[i].station, s.links[i].sat, s.sig1, s.sig2}, true);
            it->second = it->second && tied[i];
        }
        bool tree_wrong = false;
        for (std::size_t i = s.n_held; i < s.links.size(); ++i) {
            const RingFixTruthLink& l = s.links[i];
            TreeLink& L = tree[{l.station, l.sat}];
            const auto sat = SatId::parse(l.sat);
            L.closed = L.closed || (sat && std::binary_search(on_cycle.begin(), on_cycle.end(), std::make_pair(l.station, *sat)));
            if (err[i] == 0) continue;
            tree_wrong = true;
            L.sure = L.sure || !tied[i];
            if (L.wrong.empty()) L.err = err[i];
            L.wrong += fmt::format("{}{} {:+d}", L.wrong.empty() ? "" : " ", s.signal(), err[i]);
        }
        if (!tree_wrong) continue;
        // The tree's errors out of the truth of the links that close through them: the true integer by the shifts.
        for (RingFixDecideObs& o : links) {
            if (!o.have_truth || !s.holds(o.id)) continue;
            const auto a = shifts.station.find(o.id.station);
            const auto b = shifts.sat.find(o.id.sat);
            long long  n = 0;
            if (a == shifts.station.end() || b == shifts.sat.end() || !trueOf(o.id.station, o.id.sat, s.signal(), n)) continue;
            (s.second ? o.tree_off2 : o.tree_off1) = n + a->second + b->second - (s.second ? o.truth2 : o.truth1);
        }
    }
    for (RingFixDecideObs& o : links)
        if (const auto it = held_tied.find(o.id); it != held_tied.end()) o.truth_tied = it->second;
    // The counts, and an event at each edge of a wrong tree link.
    std::map<std::pair<int, std::string>, std::string> wrong;
    for (const auto& [key, L] : tree) {
        if (L.wrong.empty()) {
            ++(L.closed ? rf.counters.truth_tree_right : rf.counters.truth_tree_open);
            continue;
        }
        ++rf.counters.truth_tree_wrong;
        if (!L.sure) ++rf.counters.truth_tree_tied;
        ++T.tree_wrong_epochs[key];
        wrong[key] = L.wrong;
        const auto before = T.tree_wrong.find(key);
        if (before == T.tree_wrong.end() || before->second != L.wrong)
            traces.emitEvent(t, "RINGFIX", "truth_tree", key.second, ringFixStationName(stations, key.first),
                             static_cast<double>(L.err), std::nullopt, "wrong", L.wrong);
    }
    for (const auto& [key, text] : T.tree_wrong)
        if (wrong.count(key) == 0)
            traces.emitEvent(t, "RINGFIX", "truth_tree", key.second, ringFixStationName(stations, key.first), std::nullopt,
                             std::nullopt, "end", text + (tree.count(key) != 0 ? "; right now" : "; no link of the tree now"));
    T.tree_wrong = std::move(wrong);
}

std::map<RingFixLinkId, bool> ringFixTruthDecisions(const NetworkRingFix& rf, const RingFixDecideReadings& readings,
                                                    const std::vector<RingFixEvent>& events) {
    std::map<RingFixLinkId, bool> right;
    if (!rf.truth) return right;
    std::map<RingFixLinkId, const RingFixEvent*> hold;
    for (const RingFixEvent& ev : events)
        if (ev.kind == RingFixEvent::Kind::Hold) hold[ev.id] = &ev;
    if (hold.empty()) return right;
    std::map<RingFixLinkId, const RingFixDecideObs*> read;
    for (const RingFixDecideObs& o : readings.links)
        if (o.have_truth && hold.count(o.id) != 0) read[o.id] = &o;
    for (const auto& [id, o] : read) right[id] = o->trueAt(hold.at(id)->gate.n1, hold.at(id)->gate.n2);
    for (const RingFixTruthSignal& s : readings.truth_signals) {
        // The links with the decided ones, each decided link's integer less the true one: the true one in the epoch's frame holds the shifts of the
        // tree, so it is counted from them.
        std::vector<RingFixTruthLink> links = s.links;
        std::vector<RingFixLinkId>    decided;
        const auto it = rf.truth->shifts.find(s.key());
        if (it == rf.truth->shifts.end()) continue;
        RingFixTruthShifts shifts = it->second;
        for (const auto& [id, o] : read) {
            const RingFixEvent& ev = *hold.at(id);
            const auto a = shifts.station.find(id.station);
            const auto b = shifts.sat.find(id.sat);
            if (ev.log_only || !s.holds(id) || a == shifts.station.end() || b == shifts.sat.end()) continue;
            const long long own = s.second ? ev.gate.n2 - o->truth2 - o->tree_off2 : ev.gate.n1 - o->truth1 - o->tree_off1;
            links.push_back({id.station, id.sat, own + a->second + b->second});
            decided.push_back(id);
        }
        if (decided.empty()) continue;
        const std::vector<long long> err = ringFixTruthSettle(links, shifts);
        for (std::size_t i = 0; i < decided.size(); ++i) {
            const bool ok = err[s.links.size() + i] == 0;
            right[decided[i]] = s.second ? right[decided[i]] && ok : ok;
        }
    }
    return right;
}

std::string ringFixTruthTreeLine(const NetworkRingFix& rf, const std::vector<std::string>& names) {
    if (!rf.truth) return {};
    constexpr std::size_t kNamed = 12;
    std::vector<std::pair<long long, std::pair<int, std::string>>> most;
    for (const auto& [key, n] : rf.truth->tree_wrong_epochs) most.emplace_back(-n, key);
    std::sort(most.begin(), most.end());
    std::string named;
    for (std::size_t i = 0; i < most.size() && i < kNamed; ++i) {
        const auto& [station, sat] = most[i].second;
        named += fmt::format("{}{} {} at {} epoch(s)", i == 0 ? "; wrong: " : ", ",
                             station >= 0 && static_cast<std::size_t>(station) < names.size() ? names[static_cast<std::size_t>(station)] : "?",
                             sat, -most[i].first);
    }
    if (most.size() > kNamed) named += fmt::format(" and {} more", most.size() - kNamed);
    return fmt::format("Network (ring fix truth audit, the tree's links): link-epochs right {}, WRONG {}, closed by no held link {}; "
                       "{} of the WRONG named on a tie{}.", rf.counters.truth_tree_right, rf.counters.truth_tree_wrong,
                       rf.counters.truth_tree_open, rf.counters.truth_tree_tied, named);
}

}  // namespace GnssProcessor
