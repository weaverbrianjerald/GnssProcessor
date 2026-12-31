/**
 * @file RingFixOpenLevel.cpp
 * @brief The word to receivers on an open satellite level: whose word counts, the two edges, their lines in the snapshot
 *        (network.ring_fix.open_level_unsettled).
 */
#include "network/ar/RingFixOpenLevel.hpp"

#include "network/ar/RingFix.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/state/RunContext.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>

namespace GnssProcessor {

namespace {

const char* byName(RingFixOpenLevelBy by) { return by == RingFixOpenLevelBy::Guard ? "guard" : "free_links"; }

/// Whether the family's settled flag of a satellite stood when the flags were last formed; empty when it was in no tree.
std::optional<bool> flagOf(const NetworkRingFix& rf, const std::string& sat, const std::string& signal) {
    const auto f = rf.settled.find({sat, signal});
    return f == rf.settled.end() ? std::nullopt : std::optional<bool>(f->second);
}

/// The first signal of a family "<constellation key>:<signal 1>/<signal 2>".
std::string firstSignalOf(const std::string& family) {
    const std::size_t a = family.find(':'), b = family.find('/');
    return a == std::string::npos || b == std::string::npos || b < a ? std::string() : family.substr(a + 1, b - a - 1);
}

}  // namespace

bool ringFixOpenLevelAgree(const RingFixLevelVerdict& v) {
    return v.n_free >= kRingFixLevelMinLinks && std::abs(v.common_if) > kRingFixLevelMinOffsetCyc
           && v.spread_if < kRingFixLevelMinOffsetCyc;
}

bool ringFixOpenLevelStands(RingFixOpenLevel& s, const std::pair<std::string, std::string>& key, bool agree, double now_s) {
    auto it = s.agree_s.find(key);
    if (it != s.agree_s.end() && (!agree || now_s - it->second.second > kRingFixLevelBreakS)) {
        s.agree_s.erase(it);
        it = s.agree_s.end();
    }
    if (!agree) return false;
    if (it == s.agree_s.end()) it = s.agree_s.emplace(key, std::make_pair(now_s, now_s)).first;
    it->second.second = now_s;
    return now_s - it->second.first >= kRingFixOpenLevelStandS;
}

std::optional<RingFixOpenLevelBy> ringFixOpenLevelWord(const RingFixLevelAgreement& level, const std::string& family,
                                                       const std::string& sat, const RingFixLevelVerdict* free_links,
                                                       bool stands, bool told, double now_s) {
    // A move of the family since a time; a request that no election has answered yet has moved nothing.
    const auto movedSince = [&](double from_s) {
        return std::any_of(level.last_move_s.begin(), level.last_move_s.end(), [&](const auto& move) {
            const auto& [key, at_s] = move;
            if (key.first != family || at_s < from_s) return false;
            const auto asked = level.moves.find(key.second);
            return asked == level.moves.end() || asked->second.family != family;
        });
    };
    if (const auto g = level.guards.find(family); g != level.guards.end()) {
        if (g->second.open.count(sat) == 0 || !(told || movedSince(g->second.since_s))) return std::nullopt;
        return RingFixOpenLevelBy::Guard;
    }
    if (free_links == nullptr || free_links->n_free < kRingFixLevelMinLinks) return std::nullopt;
    if (!stands && !(told && std::abs(free_links->common_if) > kRingFixLevelMinOffsetCyc)) return std::nullopt;
    if (!movedSince(now_s - kRingFixLevelHoldoffS)) return std::nullopt;
    return RingFixOpenLevelBy::FreeLinks;
}

std::set<std::string> ringFixWithoutOpenLevels(const std::set<std::string>& rule_set, const std::set<std::string>& open) {
    std::set<std::string> out;
    std::set_difference(rule_set.begin(), rule_set.end(), open.begin(), open.end(), std::inserter(out, out.end()));
    return out;
}

void ringFixWriteOpenLevelMemory(const RingFixOpenLevel& s, std::ostream& os) {
    for (const auto& [key, t] : s.told)
        os << fmt::format("RAT,{},{},{},{},{}\n", key.first, key.second, t.since_s, t.by == RingFixOpenLevelBy::Guard ? 1 : 0,
                          t.lowered ? 1 : 0);
    for (const auto& [key, t] : s.agree_s) os << fmt::format("RAO,{},{},{},{}\n", key.first, key.second, t.first, t.second);
}

bool ringFixReadOpenLevelLine(RingFixOpenLevel& s, const std::vector<std::string>& f) {
    try {
        if (f.size() == 5 && f[0] == "RAO") {
            s.agree_s[{f[1], f[2]}] = {std::stod(f[3]), std::stod(f[4])};
            return true;
        }
        if (f.size() != 6 || f[0] != "RAT") return false;
        s.told[{f[1], f[2]}] = {std::stod(f[3]), f[4] == "1" ? RingFixOpenLevelBy::Guard : RingFixOpenLevelBy::FreeLinks, f[5] == "1"};
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

void networkRingFixOpenLevel(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->open_level.on) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the open levels (rf.open_level)
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX level_open_on events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    RingFixOpenLevel& O = rf.open_level;
    O.word.clear();
    O.sats.clear();
    // Whom the word can reach: a guard's open satellites, and those whose free links were read.
    std::set<std::pair<std::string, std::string>> asked;
    for (const auto& [key, v] : O.free_links) asked.insert(key);
    for (const auto& [family, g] : rf.level.guards)
        for (const std::string& sat : g.open) asked.emplace(family, sat);
    for (const auto& [key, times] : O.agree_s) { (void)times; asked.insert(key); }
    for (const auto& key : asked) {
        const auto& [family, sat] = key;
        const auto links = O.free_links.find(key);
        const RingFixLevelVerdict* v = links == O.free_links.end() ? nullptr : &links->second;
        const bool stands = ringFixOpenLevelStands(O, key, v != nullptr && ringFixOpenLevelAgree(*v), now_s);
        const auto told = O.told.find(key);
        const std::optional<RingFixOpenLevelBy> by = ringFixOpenLevelWord(rf.level, family, sat, v, stands, told != O.told.end(), now_s);
        if (!by) continue;
        O.word[key] = *by;
        O.sats.insert(sat);
        ++O.counters.sat_epochs;
        if (told != O.told.end()) continue;
        const bool stood = flagOf(rf, sat, firstSignalOf(family)).value_or(false);
        O.told[key] = {now_s, *by, stood};
        ++(*by == RingFixOpenLevelBy::Guard ? O.counters.by_guard : O.counters.by_free_links);
        O.counters.lowered += stood ? 1 : 0;
        const auto g = rf.level.guards.find(family);
        const std::string receiver = g == rf.level.guards.end() ? std::string() : ringFixStationName(stations, g->second.receiver);
        traces.emitEvent(t, "RINGFIX", "level_open_on", sat, receiver, v == nullptr ? std::nullopt : std::optional<double>(v->common_if),
                         kRingFixLevelMinOffsetCyc, "unsettled",
                         fmt::format("family={} by={} flag_stood={} n_free={} spread={:.3f} sigma={:.3f}", family, byName(*by), stood ? 1 : 0,
                                     v == nullptr ? std::size_t{0} : v->n_free, v == nullptr ? 0.0 : v->spread_if,
                                     v == nullptr ? 0.0 : v->sigma_if));
    }
    O.free_links.clear();   // the next epoch's reading fills it again
}

void networkRingFixOpenLevelRaise(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->open_level.on) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the open levels (rf.open_level)
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX level_open_off events
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    RingFixOpenLevel& O = rf.open_level;
    for (auto it = O.told.begin(); it != O.told.end();) {
        const auto& [family, sat] = it->first;
        const std::optional<bool> flag = flagOf(rf, sat, firstSignalOf(family));
        // Without the word a satellite of the rule's set waits for its flag, and one outside it has no claim to one.
        const auto runs = rf.settled_run.find(family);
        const bool waits = O.sats.count(sat) != 0 || (runs != rf.settled_run.end() && runs->second.count(sat) != 0 && !flag.value_or(false));
        if (O.word.count(it->first) != 0 || (waits && flag.has_value())) { ++it; continue; }
        const char* cause = !flag.has_value() ? "left" : *flag ? "raised" : "untied";
        ++(!flag.has_value() ? O.counters.left : *flag ? O.counters.raised : O.counters.untied);
        const double minutes = (now_s - it->second.since_s) / 60.0;
        O.counters.minutes += minutes;
        traces.emitEvent(t, "RINGFIX", "level_open_off", sat, std::string(), minutes, std::nullopt, "unsettled",
                         fmt::format("family={} cause={} by={} flag_stood={}", family, cause, byName(it->second.by), it->second.lowered ? 1 : 0));
        it = O.told.erase(it);
    }
}

std::string ringFixOpenLevelRunEndText(const RingFixOpenLevel& s) {
    const RingFixOpenLevelCounters& C = s.counters;
    return fmt::format(
        "{} satellite(s) told open, {} by a guard and {} by their free links; {} standing flag(s) lowered; {} raised again, {} satellite(s) "
        "untied and {} out of the tree before that, {} told open at the end; {} satellite-epoch(s) of the word, {} of them kept "
        "unsettled by it alone; {:.0f} min in those that ended.",
        C.by_guard + C.by_free_links, C.by_guard, C.by_free_links, C.lowered, C.raised, C.untied, C.left, s.told.size(), C.sat_epochs,
        C.kept_down, C.minutes);
}

}  // namespace GnssProcessor
