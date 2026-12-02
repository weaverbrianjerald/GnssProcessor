/**
 * @file RingFixPostfit.cpp
 * @brief The held-link post-fit monitor (network.ring_fix.postfit_monitor): two robust tests of every held link
 *        against the other held links of the same epoch (see RingFixPostfitMonitor in network/ar/RingFix.hpp and the
 *        test in network/qc/CrossSectionTest.hpp).
 */

#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWindow.hpp"      // ringFixSignBand (the elevation bands)
#include "network/qc/CrossSectionTest.hpp"   // the robust standardization and Student's t tail

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace GnssProcessor {

void ringFixPostfitMonitorStep(NetworkRingFix& rf, const std::vector<RingFixDecideObs>& links,
                               const std::set<RingFixLinkId>& reheld, double now_s) {
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    RingFixPostfitMonitor& M = rf.postfit;
    struct Row {
        RingFixLink* L;
        RingFixPostfitLink* P;
    };
    std::vector<Row> rows;
    std::vector<double> r, lev;
    std::vector<int> band;
    for (const RingFixDecideObs& o : links) {
        const auto it = rf.links.find(o.id);
        if (it == rf.links.end() || !it->second.held) continue;
        if (!reheld.empty() && reheld.count(o.id) != 0) continue;
        if (!o.have_resid || !o.have_b || !std::isfinite(o.resid_if_m)) continue;
        ++M.link_epochs;
        RingFixLink& L = it->second;
        RingFixPostfitLink& P = M.links[o.id];
        // A new hold, or a missed epoch, restarts the link's level and its runs.
        if (P.hold_s != L.decided_s || P.last_s < 0.0 || P.last_s != M.prev_epoch_s) {
            P.r.clear();
            P.gross_run = 0;
            P.level_run = 0;
            P.hold_s = L.decided_s;
        }
        P.last_s = now_s;
        P.r.push_back(o.resid_if_m);
        while (P.r.size() > kRingFixPostfitLevelEpochs) P.r.pop_front();
        double mean = kNaN;
        if (P.r.size() == kRingFixPostfitLevelEpochs) {
            mean = 0.0;
            for (double x : P.r) mean += x;
            mean /= static_cast<double>(P.r.size());
        }
        rows.push_back({&L, &P});
        r.push_back(o.resid_if_m);
        lev.push_back(mean);
        band.push_back(ringFixSignBand(o.elev_deg));
    }
    M.prev_epoch_s = now_s;

    // Detection: each held link against the other held links of this epoch, in its elevation band.
    const std::vector<double> v1 = crossSectionStandardize(r, band, kRingFixSignBands, kRingFixPostfitBandMin);
    const std::vector<double> vl = crossSectionStandardize(lev, band, kRingFixSignBands, kRingFixPostfitBandMin);
    const CrossSectionTail t1 = crossSectionTail(v1, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    const CrossSectionTail tl = crossSectionTail(vl, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    M.formed = t1.formed;
    M.cold_now = t1.formed && t1.cold;
    if (!M.formed) {
        M.no_cross += static_cast<long long>(rows.size());
        return;   // the fixed rule stands this epoch (ringFixDecideStep)
    }
    if (t1.cold) ++M.cold_epochs;
    if (now_s >= M.next_course_s) {
        M.course.emplace_back(now_s, t1.nu, t1.crit, tl.formed ? tl.nu : kNaN, tl.formed ? tl.crit : kNaN);
        M.next_course_s = now_s + 3600.0;
    }

    // Identification and the runs: a link beyond its tier's critical value for the tier's run trips.
    for (std::size_t i = 0; i < rows.size(); ++i) {
        RingFixPostfitLink& P = *rows[i].P;
        RingFixLink& L = *rows[i].L;
        if (std::isfinite(v1[i])) {
            ++M.tested_gross;
            P.gross_run = v1[i] > t1.crit ? P.gross_run + 1 : 0;
        } else {
            P.gross_run = 0;
        }
        if (tl.formed && std::isfinite(vl[i])) {
            ++M.tested_level;
            P.level_run = vl[i] > tl.crit ? P.level_run + 1 : 0;
        } else {
            P.level_run = 0;
        }
        const bool gross = P.gross_run >= kRingFixPostfitGrossRun;
        const bool level = P.level_run >= kRingFixPostfitLevelRun;
        if ((gross || level) && !L.monitor_trip) {
            L.monitor_trip = true;   // adaptation: the release at the next epoch (cause monitor)
            L.monitor_trigger = gross ? RingFixMonitorTrigger::PostfitGross : RingFixMonitorTrigger::PostfitLevel;
            if (gross) {
                ++M.trips_gross;
                M.max_v_gross = std::max(M.max_v_gross, v1[i]);
            } else {
                ++M.trips_level;
                M.max_v_level = std::max(M.max_v_level, vl[i]);
            }
        }
    }
}

}  // namespace GnssProcessor
