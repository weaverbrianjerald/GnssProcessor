/**
 * @file RingFixLevelGuard.cpp
 * @brief The guard of the level agreement against a datum receiver in question: the cut of the tree, the votes that count, the
 *        guard's epoch and its edges (network.ring_fix.level_agreement).
 */
#include "network/ar/RingFixLevelGuard.hpp"

#include "common/GnssTypes.hpp"
#include "network/ar/RingFix.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/RunContext.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <iterator>
#include <optional>

namespace GnssProcessor {

namespace {

std::string namesOf(const std::set<std::string>& sats) {
    std::string out;
    for (const std::string& s : sats) out += (out.empty() ? "" : " ") + s;
    return out;
}

}  // namespace

RingFixLevelGuard ringFixLevelGuardCut(const std::vector<ChainEdgeObs>& edges, int receiver, char system, const std::string& signal) {
    RingFixLevelGuard g;
    g.receiver = receiver;
    // A branch is named by the satellite the receiver ties itself.  Parents come first, so one pass reaches every vertex.
    std::map<int, std::string> station_branch;
    std::map<std::string, std::string> sat_branch;
    std::map<std::string, std::size_t> size;   // branch -> its satellites
    for (const ChainEdgeObs& e : edges) {
        if (e.signal != signal || e.sat.empty() || e.sat[0] != system) continue;
        if (!e.sat_is_child) {
            if (const auto b = sat_branch.find(e.sat); b != sat_branch.end()) station_branch[e.station] = b->second;
            continue;
        }
        const auto b = station_branch.find(e.station);
        if (e.station != receiver && b == station_branch.end()) {   // another component, or another root
            g.firm.insert(e.sat);
            continue;
        }
        const std::string branch = e.station == receiver ? e.sat : b->second;
        sat_branch[e.sat] = branch;
        ++size[branch];
    }
    // The largest branch; of equal ones max_element gives the first, by name.
    const auto largest = std::max_element(size.begin(), size.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    for (const auto& [sat, branch] : sat_branch) (branch == largest->first ? g.firm : g.open).insert(sat);
    return g;
}

bool ringFixLevelVoteCounts(const RingFixLevelGuard& g, const RingFixLevelTies& ties, int station, const std::string& sat) {
    if (station == g.receiver) return false;
    bool holds = false;
    if (const auto h = ties.held.find(station); h != ties.held.end())
        for (const std::string& s : h->second) {
            if (s == sat) continue;
            if (g.firm.count(s) != 0) return true;
            holds = true;
        }
    if (holds) return false;
    const auto p = ties.parent.find(station);
    return p != ties.parent.end() && p->second != sat && g.firm.count(p->second) != 0;
}

RingFixLevelGuarded ringFixLevelGuardRead(const RingFixLevelGuard& g, const RingFixLevelTies& ties, const std::string& sat,
                                          const std::vector<RingFixLevelLink>& links, const std::vector<int>& held_stations) {
    RingFixLevelGuarded out;
    for (const RingFixLevelLink& l : links)
        if (ringFixLevelVoteCounts(g, ties, l.station, sat)) out.links.push_back(l);
    for (const int station : held_stations)
        if (ringFixLevelVoteCounts(g, ties, station, sat)) out.held.push_back(station);
    out.verdict = ringFixLevelVerdict(out.links, out.held.size());
    return out;
}

std::vector<RingFixLevelGuardOff> ringFixLevelGuardStep(RingFixLevelGuard& g, const RingFixLevelTies& ties,
                                                        const std::set<std::string>& moved, double now_s) {
    std::vector<RingFixLevelGuardOff> off;
    for (const std::string& sat : ties.sats)
        if (g.firm.count(sat) != 0 || g.open.count(sat) != 0) g.seen_s[sat] = now_s;
    // A satellite without a place in the tree keeps no level: it is no one's reference and in nobody's doubt.
    for (auto it = g.seen_s.begin(); it != g.seen_s.end();) {
        if (now_s - it->second <= kRingFixLevelBreakS) { ++it; continue; }
        if (g.open.erase(it->first) != 0) off.push_back({it->first, "left"});
        g.firm.erase(it->first);
        it = g.seen_s.erase(it);
    }
    for (const std::string& sat : moved)
        if (g.open.erase(sat) != 0) {
            off.push_back({sat, "moved"});
            g.firm.insert(sat);
        }
    // Every satellite of the tree that is not firm: the open ones, and those that rose or came back since the guard began.  One
    // that became firm may make the next one so: until nothing changes.
    for (bool more = true; more;) {
        more = false;
        for (const std::string& sat : ties.sats) {
            if (g.firm.count(sat) != 0) continue;
            std::size_t n = 0;
            for (const auto& [station, sats] : ties.held)
                if (station != g.receiver && sats.count(sat) != 0
                    && std::any_of(sats.begin(), sats.end(), [&](const std::string& s) { return g.firm.count(s) != 0; }))
                    ++n;
            if (n < kRingFixLevelMinLinks) continue;
            off.push_back({sat, g.open.erase(sat) != 0 ? "held" : "risen"});
            g.firm.insert(sat);
            g.seen_s[sat] = now_s;
            more = true;
        }
    }
    return off;
}

RingFixLevelTies ringFixLevelTies(const NetworkRingFix& rf, const std::vector<ChainEdgeObs>& edges, const std::string& ck,
                                  const std::string& sig1, const std::string& sig2) {
    RingFixLevelTies ties;
    for (const auto& [id, link] : rf.links)
        if (link.held && id.sig1 == sig1 && id.sig2 == sig2 && constellationKey(systemOfSat(id.sat)) == ck) ties.held[id.station].insert(id.sat);
    for (const ChainEdgeObs& e : edges) {
        if (e.signal != sig1 || e.sat.empty() || constellationKey(systemOfSat(e.sat)) != ck) continue;
        ties.sats.insert(e.sat);
        if (!e.sat_is_child) ties.parent[e.station] = e.sat;
    }
    return ties;
}

void networkRingFixLevelGuardEpoch(NetworkRun& run, const NetworkEpoch& ep, const std::string& family, const RingFixLevelTies& ties) {
    // ---- From the run and the epoch ----
    RingFixLevelAgreement& L = run.ctx.carry.ring_fix->level;   // written: the guard, its counters
    NetworkRunTraces& traces = run.traces;                      // written: the RINGFIX level_guard events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    const auto it = L.guards.find(family);
    if (it == L.guards.end()) return;
    RingFixLevelGuard& g = it->second;
    std::set<std::string> moved;
    for (const RingFixLevelOutcome& o : L.outcomes)
        if (o.applied && o.family == family) moved.insert(o.sat);
    const std::string receiver = ringFixStationName(stations, g.receiver);
    for (const RingFixLevelGuardOff& o : ringFixLevelGuardStep(g, ties, moved, now_s))
        traces.emitEvent(t, "RINGFIX", "level_guard_off", o.sat, receiver, (now_s - g.since_s) / 60.0, std::nullopt, "chain",
                         fmt::format("family={} cause={} open={}", family, o.cause, g.open.size()));
    if (!g.open.empty()) return;
    L.counters.guard_minutes += (now_s - g.since_s) / 60.0;
    traces.emitEvent(t, "RINGFIX", "level_guard_end", std::string(), receiver, (now_s - g.since_s) / 60.0, std::nullopt, "chain",
                     fmt::format("family={} cause=none_open", family));
    L.guards.erase(it);
}

void networkRingFixLevelOutvoted(NetworkRun& run, const NetworkEpoch& ep, const std::string& sat, const RingFixLevelMove& all, bool agree,
                                 const RingFixLevelGuarded& guarded) {
    // ---- From the run and the epoch ----
    RingFixLevelAgreement& L = run.ctx.carry.ring_fix->level;   // written: the guard's clock
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    auto& clock = L.guards.at(all.family).outvoted_s;
    const auto last = L.last_move_s.find({all.family, sat});
    const bool held_off = last != L.last_move_s.end() && now_s - last->second < kRingFixLevelHoldoffS;
    auto it = clock.find(sat);
    if (it != clock.end() && now_s - it->second.second > kRingFixLevelBreakS) {
        clock.erase(it);
        it = clock.end();
    }
    if (!agree || held_off || guarded.verdict.cause == RingFixLevelCause::Agree) {
        clock.erase(sat);
        return;
    }
    if (it == clock.end()) it = clock.emplace(sat, std::make_pair(now_s, now_s)).first;
    it->second.second = now_s;
    if (now_s - it->second.first < kRingFixLevelStandS) return;
    clock.erase(it);
    networkRingFixLevelRefuse(run, ep, sat, all, guarded, all.votes.size());
}

void networkRingFixLevelRefuse(NetworkRun& run, const NetworkEpoch& ep, const std::string& sat, const RingFixLevelMove& m,
                               const RingFixLevelGuarded& guarded, std::size_t n_free) {
    // ---- From the run and the epoch ----
    RingFixLevelAgreement& L = run.ctx.carry.ring_fix->level;   // written: the counters
    NetworkRunTraces& traces = run.traces;                      // written: the RINGFIX level_refused event
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    const RingFixLevelGuard& g = L.guards.at(m.family);
    ++L.counters.refused;
    ++L.counters.refused_of[sat];
    traces.emitEvent(t, "RINGFIX", "level_refused", sat, ringFixStationName(stations, m.station), m.common_if,
                     kRingFixLevelMinOffsetCyc, "keep",
                     fmt::format("family={} cause=datum_receiver_in_question receiver={} votes={} counting={} held_counting={} "
                                 "common={:+.3f} satellite={}",
                                 m.family, ringFixStationName(stations, g.receiver), n_free, guarded.links.size(),
                                 guarded.held.size(), m.common_if,
                                 g.open.count(sat) != 0 ? "open" : g.firm.count(sat) != 0 ? "firm" : "new"));
}

void networkRingFixLevelGuardBegin(NetworkRun& run, const NetworkEpoch& ep, int station, double asked_s) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->level.on) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the rule's state (rf.level)
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX level_guard events
    const std::vector<NetStation>& stations = run.setup.stations;
    const ChainEpochObs* obs = ep.events.phase_datum.chain.get();
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (obs == nullptr || !obs->armed) return;
    RingFixLevelAgreement& L = rf.level;
    const std::string name = ringFixStationName(stations, station);
    for (const auto& [ck, s1, s2] : rf.pairs) {
        const bool datum = std::any_of(obs->comps.begin(), obs->comps.end(), [&, &ck = ck, &s1 = s1](const ChainComponentObs& c) {
            return c.sys == ck && c.signal == s1 && c.r1 == name && c.stations.size() > 1;
        });
        if (!datum) continue;
        const std::string family = ck + ":" + s1 + "/" + s2;
        if (const auto q = L.guarded_question.find(family); q != L.guarded_question.end() && q->second == std::make_pair(station, asked_s))
            continue;   // this question has had its guard
        L.guarded_question[family] = {station, asked_s};
        const RingFixLevelTies ties = ringFixLevelTies(rf, obs->edges, ck, s1, s2);
        RingFixLevelGuard g = ringFixLevelGuardCut(obs->edges, station, ck.front(), s1);
        g.since_s = now_s;
        if (const auto old = L.guards.find(family); old != L.guards.end()) {
            // What an earlier receiver left in doubt stays so, unless that is the whole of the new largest branch.
            std::set<std::string> kept;
            std::set_difference(g.firm.begin(), g.firm.end(), old->second.open.begin(), old->second.open.end(), std::inserter(kept, kept.end()));
            if (!kept.empty()) {
                std::set_difference(g.firm.begin(), g.firm.end(), kept.begin(), kept.end(), std::inserter(g.open, g.open.end()));
                g.firm = std::move(kept);
            }
            const double minutes = (now_s - old->second.since_s) / 60.0;
            L.counters.guard_minutes += minutes;
            traces.emitEvent(t, "RINGFIX", "level_guard_end", std::string(), ringFixStationName(stations, old->second.receiver), minutes,
                             std::nullopt, "chain", fmt::format("family={} cause=replaced by={} open={}", family, name, old->second.open.size()));
            L.guards.erase(old);
        }
        ringFixLevelGuardStep(g, ties, {}, now_s);
        if (g.open.empty()) {   // every satellite is held beside a firm one: nothing is in doubt
            ++L.counters.guard_idle;
            continue;
        }
        ++L.counters.guard_begun;
        traces.emitEvent(t, "RINGFIX", "level_guard_on", std::string(), name, static_cast<double>(g.open.size()), std::nullopt, "chain",
                         fmt::format("family={} firm={} open={}: {}", family, g.firm.size(), g.open.size(), namesOf(g.open)));
        L.guards[family] = std::move(g);
        // The rule ran before the question: its requests of this epoch are read again.
        for (auto it = L.moves.begin(); it != L.moves.end();) {
            RingFixLevelMove& m = it->second;
            if (m.family != family) { ++it; continue; }
            const RingFixLevelGuarded r = ringFixLevelGuardRead(L.guards.at(family), ties, it->first, m.votes, m.held_stations);
            if (r.verdict.cause == RingFixLevelCause::Agree) {
                ringFixLevelHang(m, r.links[static_cast<std::size_t>(r.verdict.host)], r.verdict.common_if);
                ++it;
                continue;
            }
            networkRingFixLevelRefuse(run, ep, it->first, m, r, m.votes.size());
            ringFixLevelGiveBack(L, m, it->first);
            --L.counters.requested;   // taken back before the election saw it: asked = applied + missed stays true
            if (const auto n = L.counters.moves_of.find(it->first); n != L.counters.moves_of.end() && --n->second <= 0) L.counters.moves_of.erase(n);
            it = L.moves.erase(it);
        }
    }
}

void networkRingFixLevelGuardProven(NetworkRun& run, const NetworkEpoch& ep, int station) {
    if (!run.ctx.carry.ring_fix || run.ctx.carry.ring_fix->level.guards.empty()) return;   // the gate
    // ---- From the run and the epoch ----
    RingFixLevelAgreement& L = run.ctx.carry.ring_fix->level;   // written: the guards, their counters
    NetworkRunTraces& traces = run.traces;                      // written: the RINGFIX level_guard_end events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    for (auto it = L.guards.begin(); it != L.guards.end();) {
        const RingFixLevelGuard& g = it->second;
        if (g.receiver != station) { ++it; continue; }
        L.counters.guard_minutes += (now_s - g.since_s) / 60.0;
        traces.emitEvent(t, "RINGFIX", "level_guard_end", std::string(), ringFixStationName(stations, station),
                         (now_s - g.since_s) / 60.0, std::nullopt, "chain",
                         fmt::format("family={} cause=proven open={}", it->first, g.open.size()));
        it = L.guards.erase(it);
    }
}

}  // namespace GnssProcessor
