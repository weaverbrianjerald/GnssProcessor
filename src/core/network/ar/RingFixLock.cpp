/**
 * @file RingFixLock.cpp
 * @brief The lock alarm of the ring fix (network.ring_fix.lock_alarm), measure only: the rule,
 *        the epoch update, the run-end text and the seam (include/network/ar/RingFixLock.hpp).
 */
#include "network/ar/RingFixLock.hpp"

#include "network/ar/RingFix.hpp"               // NetworkRingFix, RingFixGate, RingFixLinkId
#include "network/ar/RingFixDecide.hpp"         // RingFixDecideReadings, RingFixDecideAudit
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"          // NetStation
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace GnssProcessor {

namespace {

constexpr double kLockTwoPi = 6.283185307179586;

/// The distance of @p x from the nearest integer, signed (cycles, [-0.5, 0.5]).
double lockWrap(double x) { return x - std::round(x); }

/// The GPS time of day of continuous GPS seconds, as HH:MM.
std::string lockTimeOfDay(double s) {
    const double d = std::fmod(s, 86400.0);
    const int minutes = static_cast<int>(std::floor((d < 0.0 ? d + 86400.0 : d) / 60.0));
    return fmt::format("{:02d}:{:02d}", minutes / 60, minutes % 60);
}

}  // namespace

RingFixLockVerdict ringFixLockVerdict(const std::vector<RingFixLockFloat>& floats) {
    RingFixLockVerdict v;
    v.n = floats.size();
    if (floats.size() < kRingFixLockMinLinks) return v;
    v.read = true;
    double c = 0.0, s = 0.0;
    for (const RingFixLockFloat& f : floats) {
        c += std::cos(kLockTwoPi * f.frac_cyc);
        s += std::sin(kLockTwoPi * f.frac_cyc);
    }
    v.mean_cyc = std::atan2(s, c) / kLockTwoPi;
    std::size_t n_near = 0, n_over = 0;
    for (const RingFixLockFloat& f : floats) {
        if (std::abs(lockWrap(f.frac_cyc - v.mean_cyc)) <= kRingFixLockNearCyc) ++n_near;
        if (std::abs(f.frac_cyc) > kRingFixLockSigmas * std::max(f.sigma_cyc, 1e-9)) ++n_over;
    }
    const double n = static_cast<double>(floats.size());
    v.near_share = static_cast<double>(n_near) / n;
    v.over_share = static_cast<double>(n_over) / n;
    v.locked = std::abs(v.mean_cyc) >= kRingFixLockMinFracCyc && v.near_share >= kRingFixLockShare
            && v.over_share >= kRingFixLockShare;
    return v;
}

std::vector<RingFixLockEdge> ringFixLockUpdate(RingFixLockAlarm& a, double now_s, double step_s,
                                               const std::map<std::string, std::vector<RingFixLockFloat>>& floats) {
    std::vector<RingFixLockEdge> edges;
    if (step_s > 0.0 && (a.step_s <= 0.0 || step_s < a.step_s)) a.step_s = step_s;
    ++a.epochs_read;
    a.now_s = now_s;
    a.now.clear();
    std::set<std::string> locked_now;
    for (const auto& [sat, fl] : floats) {
        const RingFixLockVerdict v = ringFixLockVerdict(fl);
        if (!v.read) continue;
        ++a.sat_epochs_read;
        if (!v.locked) continue;
        locked_now.insert(sat);
        a.now.emplace_back(sat, v.mean_cyc);
        RingFixLockSat& S = a.sats[sat];
        if (S.first_s < 0.0) S.first_s = now_s;
        S.last_s = now_s;
        ++S.epochs;
        S.frac_cyc = v.mean_cyc;
        if (!S.now) {
            ++S.episodes;
            edges.push_back({sat, true, v.mean_cyc, v.n});
        }
        S.now = true;
    }
    // The edges off: a satellite locked at the last read epoch and not now (not read, or read and not locked).
    for (auto& [sat, S] : a.sats) {
        if (!S.now || locked_now.count(sat) > 0) continue;
        S.now = false;
        const auto it = floats.find(sat);
        edges.push_back({sat, false, S.frac_cyc, it != floats.end() ? it->second.size() : 0});
    }
    if (!a.now.empty()) ++a.epochs_locked;
    if (a.now.size() > a.max_count) {
        a.max_count = a.now.size();
        a.max_count_s = now_s;
    }
    return edges;
}

std::string ringFixLockRunEndText(const RingFixLockAlarm& a) {
    std::string sats;
    for (const auto& [sat, S] : a.sats)
        sats += fmt::format("{}{} {} to {} ({} epochs, {} episode{}, last fraction {:+.2f})", sats.empty() ? "" : "; ",
                            sat, lockTimeOfDay(S.first_s), lockTimeOfDay(S.last_s), S.epochs, S.episodes,
                            S.episodes == 1 ? "" : "s", S.frac_cyc);
    std::string now;
    for (const auto& [sat, f] : a.now) now += fmt::format("{}{} {:+.2f}", now.empty() ? "" : ", ", sat, f);
    return fmt::format(
        "{} epochs read ({} satellite-epochs with at least {} float links); {} epochs with a locked satellite "
        "({:.1f} min); largest count {}{}; at the end {}{}; satellites ever locked: {}.",
        a.epochs_read, a.sat_epochs_read, kRingFixLockMinLinks, a.epochs_locked,
        static_cast<double>(a.epochs_locked) * a.step_s / 60.0, a.max_count,
        a.max_count > 0 ? " first at " + lockTimeOfDay(a.max_count_s) : std::string(), a.now.size(),
        now.empty() ? std::string() : " (" + now + ")", sats.empty() ? std::string("none") : sats);
}

void networkRingFixLockAlarm(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                             const RingFixDecideAudit& audit) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->lock_alarm) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the alarm's state (rf.lock)
    NetworkRunTraces& traces = run.traces;          // written: RINGFIX lock_on / lock_off events
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double step_s = ep.clock.dt;
    const std::vector<RingFixDecideObs>& links = readings.links;
    const std::map<RingFixLinkId, bool>& held_before = audit.held_before;
    const std::map<RingFixLinkId, RingFixGate>& gate_of = readings.gate_of;
    // ---- End of the bindings ----
    std::map<std::string, std::vector<RingFixLockFloat>> floats;
    for (const RingFixDecideObs& o : links) {
        const auto hb = held_before.find(o.id);
        if (hb != held_before.end() && hb->second) continue;   // held: not a float
        const auto g = gate_of.find(o.id);
        if (g == gate_of.end() || !g->second.valid) continue;
        floats[o.id.sat].push_back({g->second.n_if - static_cast<double>(g->second.n1), g->second.sigma_if});
    }
    const std::vector<RingFixLockEdge> edges = ringFixLockUpdate(rf.lock, now_s, step_s, floats);
    for (const RingFixLockEdge& e : edges)
        traces.emitEvent(t, "RINGFIX", e.on ? "lock_on" : "lock_off", e.sat, std::string(), e.frac_cyc,
                         kRingFixLockMinFracCyc, "measure_only",
                         fmt::format("n_float={} locked_now={}", e.n, rf.lock.now.size()));
}

}  // namespace GnssProcessor
