/**
 * @file ClockAnchorQClass.cpp
 * @brief The satellite clock anchor's rate classes by block or by satellite: the per-satellite rate and the setup
 *        resolution of the blocks (see network/solve/ClockAnchorQClass.hpp).
 */

#include "network/solve/ClockAnchorQClass.hpp"

#include "network/carry/PhaseBiasQClass.hpp"   // networkBlockKey, networkResolveSatelliteBlocks
#include "network/driver/Run.hpp"
#include "network/state/RunContext.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

namespace GnssProcessor {

double networkClockAnchorQ(const std::vector<NetworkClockQClass>& classes, const net::SatTable& sats,
                           const std::string& sat, double q_default) {
    if (classes.empty() || sat.empty()) return q_default;
    for (const NetworkClockQClass& c : classes)
        if (std::find(c.sats.begin(), c.sats.end(), sat) != c.sats.end()) return c.q_m2ps;
    const std::string* block = net::getSat(sats, sat, &net::SatelliteState::block);
    if (block == nullptr) return q_default;
    for (const NetworkClockQClass& c : classes)
        if (c.sats.empty() && c.system == sat[0] && networkBlockKey(c.block) == networkBlockKey(*block))
            return c.q_m2ps;
    return q_default;
}

void networkClockAnchorQClassArm(NetworkRun& run) {
    NetworkRunContext& ctx = run.ctx;
    const std::vector<NetworkClockQClass>& classes = ctx.knobs.cta_q_classes;
    const double q_default = ctx.knobs.cta_q;
    const double window_t0_s = run.setup.window_t0_s;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    // ---- End of the bindings ----
    if (classes.empty()) return;
    std::map<char, bool> done;
    for (const NetworkClockQClass& c : classes) {
        if (!c.sats.empty() || done[c.system]) continue;
        done[c.system] = true;
        networkResolveSatelliteBlocks(entities.sats, c.system, window_t0_s);
    }
    const auto walk_mm = [](double q) { return 1000.0 * std::sqrt(std::max(0.0, q) * 30.0); };
    for (const NetworkClockQClass& c : classes) {
        if (!c.sats.empty()) {
            std::string members, overlap;
            for (const std::string& s : c.sats) {
                members += (members.empty() ? "" : " ") + s;
                const std::string* b = net::getSat(std::as_const(entities.sats), s, &net::SatelliteState::block);
                for (const NetworkClockQClass& o : classes)
                    if (o.sats.empty() && b != nullptr && o.system == s[0]
                        && networkBlockKey(o.block) == networkBlockKey(*b)) {
                        overlap += (overlap.empty() ? "" : " ") + s;
                        break;
                    }
            }
            log->info("Network (clock anchor q classes): satellites {}: q {:.3g} m^2/s (a walk of {:.1f} mm in "
                      "30 s; others {:.3g} m^2/s, {:.1f} mm).", members, c.q_m2ps, walk_mm(c.q_m2ps), q_default,
                      walk_mm(q_default));
            if (!overlap.empty())
                log->warn("Network (clock anchor q classes): {} also belong(s) to a block class; the list's rate "
                          "{:.3g} m^2/s applies (a named satellite takes its list before any block).",
                          overlap, c.q_m2ps);
            continue;
        }
        std::string members;
        int n = 0;
        for (int prn = 1; prn <= 63; ++prn) {
            const std::string sat = fmt::format("{}{:02d}", c.system, prn);
            const std::string* b = net::getSat(std::as_const(entities.sats), sat, &net::SatelliteState::block);
            if (b != nullptr && networkBlockKey(*b) == networkBlockKey(c.block)) {
                members += (members.empty() ? "" : " ") + sat;
                ++n;
            }
        }
        if (n == 0)
            log->warn("Network (clock anchor q classes): the class {} '{}' covers NO satellite: the antenna file "
                      "names no satellite of that block at the run's start, so its satellites keep "
                      "network.clock_anchor_q {:.3g} m^2/s.", c.system, c.block, q_default);
        else
            log->info("Network (clock anchor q classes): {} '{}': q {:.3g} m^2/s (a walk of {:.1f} mm in 30 s; "
                      "others {:.3g} m^2/s, {:.1f} mm) on {} satellite(s): {}", c.system, c.block, c.q_m2ps,
                      walk_mm(c.q_m2ps), q_default, walk_mm(q_default), n, members);
    }
}

}  // namespace GnssProcessor
