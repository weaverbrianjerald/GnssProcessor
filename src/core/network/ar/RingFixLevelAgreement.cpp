/**
 * @file RingFixLevelAgreement.cpp
 * @brief The level agreement of the ring fix: the rule on one satellite, what hangs below it, the clocks, their lines in the
 *        snapshot, the decision seam's step and the hold stage of a move (network.ring_fix.level_agreement).
 */
#include "network/ar/RingFixLevelAgreement.hpp"

#include "common/GnssTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixDecide.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/ar/RingFixLevelGuard.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <exception>

namespace GnssProcessor {

namespace {

constexpr double kLevelTwoPi = 6.283185307179586;

/// The distance of @p x from the nearest integer, signed (cycles, [-0.5, 0.5]).
double levelWrap(double x) { return x - std::round(x); }

/// The circular mean and standard deviation of fractions of a cycle.
struct CircularStats {
    double mean{0.0};
    double spread{0.0};
};

template <typename Read>
CircularStats circularStats(const std::vector<RingFixLevelLink>& links, Read read) {
    double c = 0.0, s = 0.0;
    for (const RingFixLevelLink& l : links) {
        c += std::cos(kLevelTwoPi * read(l));
        s += std::sin(kLevelTwoPi * read(l));
    }
    const double n = static_cast<double>(links.size());
    const double r = std::hypot(c, s) / n;
    return {std::atan2(s, c) / kLevelTwoPi, std::sqrt(std::max(0.0, -2.0 * std::log(std::clamp(r, 1e-9, 1.0)))) / kLevelTwoPi};
}

/// The words of the causes, for the run-end line and the events.
constexpr std::array<const char*, kRingFixLevelCauseCount> kLevelCauseNames{
    "agree", "too few free links", "disagree", "within the bound", "wide lane off", "no link may carry it"};

}  // namespace

RingFixLevelVerdict ringFixLevelVerdict(const std::vector<RingFixLevelLink>& links, std::size_t n_held) {
    RingFixLevelVerdict v;
    v.n_free = links.size();
    v.n_held = n_held;
    if (links.size() < kRingFixLevelMinLinks || links.size() < kRingFixLevelFreePerHeld * n_held) return v;
    const CircularStats f = circularStats(links, [](const RingFixLevelLink& l) { return l.frac_if; });
    v.common_if = f.mean;
    v.spread_if = f.spread;
    v.common_wl = circularStats(links, [](const RingFixLevelLink& l) { return l.frac_wl; }).mean;
    std::vector<double> sigma;
    for (const RingFixLevelLink& l : links) sigma.push_back(l.sigma_if);
    std::sort(sigma.begin(), sigma.end());
    const std::size_t h = sigma.size() / 2;
    v.sigma_if = sigma.size() % 2 == 1 ? sigma[h] : 0.5 * (sigma[h - 1] + sigma[h]);
    if (!(v.spread_if < kRingFixLevelMaxSpreadCyc)) {
        v.cause = RingFixLevelCause::Spread;
        return v;
    }
    if (!(std::abs(v.common_if) > kRingFixLevelMinOffsetCyc && std::abs(v.common_if) > kRingFixLevelSigmas * v.sigma_if)) {
        v.cause = RingFixLevelCause::Small;
        return v;
    }
    if (!(std::abs(v.common_wl) <= kRingFixLevelMaxWlCyc)) {
        v.cause = RingFixLevelCause::WideLane;
        return v;
    }
    double best = 1.0;
    for (std::size_t k = 0; k < links.size(); ++k) {
        const RingFixLevelLink& l = links[k];
        if (!l.may_host || l.sigma_if > v.sigma_if || !(std::abs(l.frac_wl) <= kRingFixLevelMaxWlCyc)) continue;
        const double d = std::abs(levelWrap(l.frac_if - v.common_if));
        if (d < best - kRingFixLevelTieCyc) {   // links as near as each other: the lower index, on every platform
            best = d;
            v.host = static_cast<int>(k);
        }
    }
    v.cause = v.host >= 0 ? RingFixLevelCause::Agree : RingFixLevelCause::NoHost;
    return v;
}

RingFixLevelSide ringFixLevelSideOf(const std::vector<ChainEdgeObs>& edges, const std::string& sat, const std::string& signal) {
    RingFixLevelSide side;
    // The edges are recorded parents first, so one pass reaches every vertex below the satellite.
    for (const ChainEdgeObs& e : edges) {
        if (e.signal != signal || e.sat.empty() || sat.empty() || e.sat[0] != sat[0]) continue;
        if (!e.sat_is_child) {
            if (e.sat == sat) side.station_branch[e.station] = e.station;
            else if (const auto b = side.sat_branch.find(e.sat); b != side.sat_branch.end())
                side.station_branch[e.station] = b->second;
        } else if (const auto b = side.station_branch.find(e.station); b != side.station_branch.end()) {
            side.sat_branch[e.sat] = b->second;
        }
    }
    return side;
}

std::set<int> ringFixLevelUnseat(const RingFixLevelSide& side, const std::string& sat,
                                 const std::vector<std::pair<int, std::string>>& held) {
    std::set<int> tied;
    for (bool more = true; more;) {
        more = false;
        for (const auto& [station, s] : held) {
            if (s == sat) continue;
            const auto a = side.station_branch.find(station);
            const auto b = side.sat_branch.find(s);
            const bool a_in = a != side.station_branch.end(), b_in = b != side.sat_branch.end();
            const bool a_fixed = !a_in || tied.count(a->second) != 0;   // outside, or in a branch already tied
            const bool b_fixed = !b_in || tied.count(b->second) != 0;
            if (a_fixed == b_fixed) continue;
            tied.insert(a_fixed ? b->second : a->second);
            more = true;
        }
    }
    return tied;
}

bool RingFixLevelAgreement::movedNow(const std::string& sat, const std::string& signal) const {
    return std::any_of(outcomes.begin(), outcomes.end(), [&](const RingFixLevelOutcome& o) {
        return o.applied && o.sat == sat && o.signal == signal;
    });
}

bool ringFixLevelClock(RingFixLevelAgreement& s, const std::pair<std::string, std::string>& key, bool agree, double now_s,
                       bool& began, bool& ended) {
    began = ended = false;
    auto it = s.agree_s.find(key);
    if (it != s.agree_s.end() && (!agree || now_s - it->second.second > kRingFixLevelBreakS)) {
        s.agree_s.erase(it);
        it = s.agree_s.end();
        ended = true;
    }
    if (!agree) return false;
    if (it == s.agree_s.end()) {
        it = s.agree_s.emplace(key, std::make_pair(now_s, now_s)).first;
        began = true;
        ++s.counters.agreements;
    }
    it->second.second = now_s;
    if (now_s - it->second.first < kRingFixLevelStandS) return false;
    const auto last = s.last_move_s.find(key);
    if (last != s.last_move_s.end() && now_s - last->second < kRingFixLevelHoldoffS) {
        ++s.counters.held_off;
        return false;
    }
    s.last_move_s[key] = now_s;
    s.agree_s.erase(it);   // the moved level's agreement is a new one
    ended = true;
    return true;
}

void ringFixLevelGiveBack(RingFixLevelAgreement& s, const RingFixLevelMove& m, const std::string& sat) {
    s.counters.given_back += static_cast<long long>(s.last_move_s.erase({m.family, sat}));
}

void ringFixLevelHang(RingFixLevelMove& m, const RingFixLevelLink& host, double common_if) {
    m.station = host.station;
    m.n1 = host.n1;
    m.n2 = host.n2;
    m.common_if = common_if;
}

void ringFixWriteLevelMemory(const RingFixLevelAgreement& s, std::ostream& os) {
    for (const auto& [k, t] : s.agree_s) os << fmt::format("RAA,{},{},{},{}\n", k.first, k.second, t.first, t.second);
    for (const auto& [k, t] : s.last_move_s) os << fmt::format("RAL,{},{},{}\n", k.first, k.second, t);
    for (const auto& [sat, m] : s.moves) {
        os << fmt::format("RAM,{},{},{},{},{},{},{},{}\n", sat, m.family, m.sig1, m.sig2, m.station, m.n1, m.n2, m.common_if);
        for (int st : m.unseat) os << fmt::format("RAU,{},{}\n", sat, st);
    }
    for (const auto& [family, g] : s.guards) {
        os << fmt::format("RAG,{},{},{}\n", family, g.receiver, g.since_s);
        for (const auto* sats : {&g.firm, &g.open})
            for (const std::string& sat : *sats) {
                const auto seen = g.seen_s.find(sat);
                os << fmt::format("RAS,{},{},{},{}\n", family, sat, sats == &g.open ? 1 : 0, seen != g.seen_s.end() ? seen->second : g.since_s);
            }
    }
    for (const auto& [family, q] : s.guarded_question) os << fmt::format("RAQ,{},{},{}\n", family, q.first, q.second);
}

bool ringFixReadLevelLine(RingFixLevelAgreement& s, const std::vector<std::string>& f) {
    if (f.empty()) return false;
    try {
        if (f[0] == "RAA" && f.size() == 5) {
            s.agree_s[{f[1], f[2]}] = {std::stod(f[3]), std::stod(f[4])};
            return true;
        }
        if (f[0] == "RAL" && f.size() == 4) {
            s.last_move_s[{f[1], f[2]}] = std::stod(f[3]);
            return true;
        }
        if (f[0] == "RAM" && f.size() == 9) {
            RingFixLevelMove m;
            m.family = f[2];
            m.sig1 = f[3];
            m.sig2 = f[4];
            m.station = std::stoi(f[5]);
            m.n1 = std::stoll(f[6]);
            m.n2 = std::stoll(f[7]);
            m.common_if = std::stod(f[8]);
            s.moves[f[1]] = std::move(m);
            return true;
        }
        if (f[0] == "RAU" && f.size() == 3) {
            const auto m = s.moves.find(f[1]);
            if (m == s.moves.end()) return false;   // its move's line comes first
            m->second.unseat.insert(std::stoi(f[2]));
            return true;
        }
        if (f[0] == "RAG" && f.size() == 4) {
            RingFixLevelGuard g;
            g.receiver = std::stoi(f[2]);
            g.since_s = std::stod(f[3]);
            s.guards[f[1]] = std::move(g);
            return true;
        }
        if (f[0] == "RAS" && f.size() == 5) {
            const auto g = s.guards.find(f[1]);
            if (g == s.guards.end()) return false;   // its guard's line comes first
            (f[3] == "1" ? g->second.open : g->second.firm).insert(f[2]);
            g->second.seen_s[f[2]] = std::stod(f[4]);
            return true;
        }
        if (f[0] == "RAQ" && f.size() == 4) {
            s.guarded_question[f[1]] = {std::stoi(f[2]), std::stod(f[3])};
            return true;
        }
    } catch (const std::exception&) {
        return false;
    }
    return false;
}

void networkRingFixLevelAgreement(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->level.on) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the rule's state (rf.level), the free links' readings (rf.open_level)
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX level events
    const net::StationTable& sta_rows = run.ctx.entities.stations;
    const auto& knobs = run.ctx.knobs;
    const std::vector<NetStation>& stations = run.setup.stations;
    const ChainEpochObs& obs = *ep.events.phase_datum.chain;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    RingFixLevelAgreement& L = rf.level;
    for (const auto& [sat, m] : L.moves) {   // asked for, and the satellite's family was not elected
        L.counters.missed += 2;
        ringFixLevelGiveBack(L, m, sat);
        traces.emitEvent(t, "RINGFIX", "level_missed", sat, ringFixStationName(stations, m.station), std::nullopt, std::nullopt,
                         "chain", fmt::format("family={} sig={}/{} cause=not_elected", m.family, m.sig1, m.sig2));
    }
    L.moves.clear();
    // What the next election will ask of the host (ChainElection::barred), by the same rule: a station it would refuse is not
    // asked for, since the request would be lost and the agreement would have to stand again; one that it allows is.  The
    // station verdict runs after this step: a bar that begins at this very epoch is met by the election alone.
    const auto mayHost = [&](int station, char system) {
        if (!knobs.station_verdict) return true;
        const net::StationVerdictRecord* v = net::get(sta_rows, StationId{station}, &net::StationState::verdict);
        return v == nullptr || !v->rolesBarredFor(system, knobs.question_roles);
    };
    for (const auto& [ck, s1, s2] : rf.pairs) {
        const std::string family = ck + ":" + s1 + "/" + s2;
        std::map<std::string, std::pair<int, int>> host_of;   // satellite of the tree -> its parent station on each band (-1: none)
        for (const ChainEdgeObs& e : obs.edges) {
            if (!e.sat_is_child || constellationKey(systemOfSat(e.sat)) != ck || (e.signal != s1 && e.signal != s2)) continue;
            auto& h = host_of.emplace(e.sat, std::make_pair(-1, -1)).first->second;
            (e.signal == s1 ? h.first : h.second) = e.station;
        }
        std::vector<std::pair<int, std::string>> held;
        for (const auto& [id, link] : rf.links)
            if (link.held && id.sig1 == s1 && id.sig2 == s2 && constellationKey(systemOfSat(id.sat)) == ck)
                held.emplace_back(id.station, id.sat);
        const RingFixLevelTies ties = L.guards.count(family) != 0 ? ringFixLevelTies(rf, obs.edges, ck, s1, s2) : RingFixLevelTies{};
        networkRingFixLevelGuardEpoch(run, ep, family, ties);   // no-op without a guard
        std::map<std::string, std::vector<const RingFixDecideObs*>> free_of;
        for (const RingFixDecideObs& o : readings.links) {
            if (o.id.sig1 != s1 || o.id.sig2 != s2 || constellationKey(systemOfSat(o.id.sat)) != ck) continue;
            const auto link = rf.links.find(o.id);
            if (link == rf.links.end() || link->second.held) continue;
            const auto g = readings.gate_of.find(o.id);
            if (g != readings.gate_of.end() && g->second.valid) free_of[o.id.sat].push_back(&o);
        }
        for (const auto& [sat, host] : host_of) {
            const std::pair<std::string, std::string> key{family, sat};
            RingFixLevelVerdict v;
            std::vector<RingFixLevelLink> links;
            std::vector<int> held_stations;   // those that hold the satellite, those below it left out
            RingFixLevelSide side;
            const auto fr = free_of.find(sat);
            // One tree on both bands: an edge of one band alone is another kind of tie.
            if (fr != free_of.end() && fr->second.size() >= kRingFixLevelMinLinks && host.first >= 0 && host.first == host.second) {
                side = ringFixLevelSideOf(obs.edges, sat, s1);
                for (const RingFixDecideObs* o : fr->second) {
                    if (side.station_branch.count(o->id.station) != 0) continue;
                    const RingFixGate& g = readings.gate_of.at(o->id);
                    links.push_back({o->id.station, g.n_if - static_cast<double>(g.n1), (o->f1 - o->f2) - static_cast<double>(g.wl),
                                     g.sigma_if, g.n1, g.n1 - g.wl, mayHost(o->id.station, ck.front())});
                }
                for (const auto& [station, s] : held)
                    if (s == sat && side.station_branch.count(station) == 0) held_stations.push_back(station);
                v = ringFixLevelVerdict(links, held_stations.size());
                if (rf.open_level.on) rf.open_level.free_links[key] = ringFixLevelVerdict(links, 0);   // the word to receivers
            }
            RingFixLevelMove all;   // the request of all votes: what a guard that begins at this epoch reads again
            all.family = family;
            all.votes = links;
            all.held_stations = held_stations;
            const bool all_agree = v.cause == RingFixLevelCause::Agree;
            if (all_agree) ringFixLevelHang(all, links[static_cast<std::size_t>(v.host)], v.common_if);
            if (const auto g = L.guards.find(family); g != L.guards.end()) {   // a datum receiver is in question: its witnesses alone
                RingFixLevelGuarded r = ringFixLevelGuardRead(g->second, ties, sat, links, held_stations);
                networkRingFixLevelOutvoted(run, ep, sat, all, all_agree, r);
                v = r.verdict;
                links = std::move(r.links);
            }
            ++L.counters.sat_epochs;
            ++L.counters.by_cause[static_cast<std::size_t>(v.cause)];
            bool began = false, ended = false;
            const bool move = ringFixLevelClock(L, key, v.cause == RingFixLevelCause::Agree, now_s, began, ended);
            if (began || (ended && !move))
                traces.emitEvent(t, "RINGFIX", began ? "level_agree_on" : "level_agree_off", sat, std::string(), v.common_if,
                                 kRingFixLevelMinOffsetCyc, "watch",
                                 fmt::format("family={} n_free={} n_held={} common={:+.3f} spread={:.3f} sigma={:.3f} wl={:+.3f} {}",
                                             family, v.n_free, v.n_held, v.common_if, v.spread_if, v.sigma_if, v.common_wl,
                                             kLevelCauseNames[static_cast<std::size_t>(v.cause)]));
            if (!move) continue;
            RingFixLevelMove m = std::move(all);
            m.sig1 = s1;
            m.sig2 = s2;
            ringFixLevelHang(m, links[static_cast<std::size_t>(v.host)], v.common_if);
            const double host_frac = links[static_cast<std::size_t>(v.host)].frac_if;
            m.unseat = ringFixLevelUnseat(side, sat, held);
            ++L.counters.requested;
            ++L.counters.moves_of[sat];
            traces.emitEvent(t, "RINGFIX", "level_move", sat, ringFixStationName(stations, m.station), v.common_if,
                             kRingFixLevelMinOffsetCyc, "chain",
                             fmt::format("family={} from={} n1={} n2={} n_free={} n_held={} common={:+.3f} spread={:.3f} sigma={:.3f} "
                                         "wl={:+.3f} host_frac={:+.3f} unseat={}",
                                         family, ringFixStationName(stations, host.first), m.n1, m.n2, v.n_free, v.n_held, v.common_if,
                                         v.spread_if, v.sigma_if, v.common_wl, host_frac, m.unseat.size()));
            L.moves[sat] = std::move(m);
        }
    }
}

void networkRingFixHoldLevelMoves(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.carry.ring_fix || run.ctx.carry.ring_fix->level.outcomes.empty()) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the rule's counters
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX release events
    const std::vector<NetStation>& stations = run.setup.stations;
    const ChainEpochObs* obs = ep.events.phase_datum.chain.get();
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    // What the election did with the request.
    for (const RingFixLevelOutcome& o : rf.level.outcomes)
        traces.emitEvent(t, "RINGFIX", o.applied ? "level_applied" : "level_missed", o.sat, ringFixStationName(stations, o.station),
                         o.applied ? std::optional<double>(o.step_m) : std::nullopt, std::nullopt, "chain",
                         o.applied ? fmt::format("family={} sig={} step_m={:+.4f}", o.family, o.signal, o.step_m)
                                   : fmt::format("family={} sig={} cause={}", o.family, o.signal, o.cause));
    if (obs == nullptr || !obs->armed) return;
    // The step of a link's carried float in this election (eq34ShiftCarry): less its satellite's and its receiver's, in cycles.
    const auto stepCyc = [&](const RingFixLinkId& id, const std::string& sig, double lambda) {
        double d = 0.0;
        if (const auto s = obs->shift_sat.find({id.sat, sig}); s != obs->shift_sat.end()) d -= s->second;
        const std::string rpb = StateKeys::makeReceiverPhaseBiasKey(systemName(systemOfSat(id.sat)), sig);
        if (const auto r = obs->shift_rpb.find({id.station, rpb}); r != obs->shift_rpb.end()) d -= r->second;
        return lambda > 0.0 ? d / lambda : 0.0;
    };
    const std::set<std::string> systems = [&] {
        std::set<std::string> out;
        for (const RingFixLevelOutcome& o : rf.level.outcomes)
            if (o.applied) out.insert(constellationKey(systemOfSat(o.sat)));
        return out;
    }();
    for (auto& [id, L] : rf.links) {
        if (!L.held || systems.count(constellationKey(systemOfSat(id.sat))) == 0) continue;
        const double d1 = stepCyc(id, id.sig1, L.lambda1), d2 = stepCyc(id, id.sig2, L.lambda2);
        if (std::abs(levelWrap(d1)) <= kRingFixLevelStepTolCyc && std::abs(levelWrap(d2)) <= kRingFixLevelStepTolCyc) continue;
        const double stamp1 = L.stamp1, stamp2 = L.stamp2, held_s = now_s - L.decided_s;
        ringFixUnholdLink(L, now_s, RingFixUnholdKind::Release);
        ++rf.level.counters.released;
        networkRingFixReopenCarry(run, ep, id, id.sig1, stamp1);
        networkRingFixReopenCarry(run, ep, id, id.sig2, stamp2);
        traces.emitEvent(t, "RINGFIX", "release", id.sat, ringFixStationName(stations, id.station), std::nullopt, std::nullopt, "level",
                         fmt::format("sig1={} sig2={} n1={} n2={} ring={} held_s={:.0f} d1={:+.3f} d2={:+.3f}", id.sig1, id.sig2, L.n1,
                                     L.n2, L.ring, held_s, d1, d2));
    }
}

std::string ringFixLevelRunEndText(const RingFixLevelAgreement& s) {
    const RingFixLevelCounters& C = s.counters;
    std::string causes, sats;
    for (std::size_t k = 0; k < kRingFixLevelCauseCount; ++k)
        causes += fmt::format("{}{} {}", causes.empty() ? "" : ", ", kLevelCauseNames[k], C.by_cause[k]);
    for (const auto& [sat, n] : C.moves_of) sats += fmt::format("{}{} x{}", sats.empty() ? "" : ", ", sat, n);
    std::string guard = " No question to a datum receiver.";
    if (C.guard_begun + C.guard_idle > 0) {
        std::string refused;
        for (const auto& [sat, n] : C.refused_of) refused += fmt::format("{}{} x{}", refused.empty() ? "" : ", ", sat, n);
        guard = fmt::format(" A datum receiver in question: {} guard(s) begun, {} question(s) left no satellite in doubt, {} guard(s) stand "
                            "at the end, {:.0f} min in those that ended; {} time(s) all votes asked for a move and those that do not rest on it did not ({}).",
                            C.guard_begun, C.guard_idle, s.guards.size(), C.guard_minutes, C.refused, refused.empty() ? "none" : refused);
    }
    return fmt::format(
        "{} satellite-epochs read ({}); {} agreement(s) begun, {} satellite-epoch(s) within the {:.0f} s hold-off; {} move(s) asked "
        "for ({}); {} band-move(s) applied, {} missed, {} hold-off(s) given back; {} branch(es) unseated; {} held link(s) released, {} old tree edge(s) without "
        "an integer; {} satellite signal(s) marked for receivers.{}",
        C.sat_epochs, causes, C.agreements, C.held_off, kRingFixLevelHoldoffS, C.requested, sats.empty() ? "none" : sats, C.applied,
        C.missed, C.given_back, C.unseated, C.released, C.not_inherited, C.marked, guard);
}

}  // namespace GnssProcessor
