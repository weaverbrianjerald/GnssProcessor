/**
 * @file RingFixPostfit.cpp
 * @brief The held-link post-fit monitor (network.ring_fix.postfit_monitor): two robust tests of every held link
 *        against the other held links of the same epoch, the station's common level named apart (see
 *        RingFixPostfitMonitor in network/ar/RingFix.hpp and the test in network/qc/CrossSectionTest.hpp).
 */

#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWindow.hpp"      // ringFixSignBand (the elevation bands)
#include "network/qc/CrossSectionTest.hpp"   // the robust standardization and Student's t tail

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <vector>

namespace GnssProcessor {

namespace {

double medianOf(std::vector<double> v) {
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    return v[h];
}

}  // namespace

std::vector<RingFixPostfitVerdict> ringFixPostfitTiers(RingFixPostfitMonitor& M, const std::vector<RingFixPostfitRow>& rows,
                                                       double now_s) {
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> r, lev;
    std::vector<int> band;
    for (const RingFixPostfitRow& w : rows) {
        r.push_back(w.r);
        lev.push_back(w.lev);
        band.push_back(w.band);
    }

    // The station's common level: the median level of its held links (at least kRingFixPostfitStationMin), and the
    // test of the stations' medians against each other.
    std::map<int, std::vector<double>> by_sta;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (std::isfinite(lev[i])) by_sta[rows[i].sta].push_back(lev[i]);
    std::map<int, double> common;
    std::vector<int> st_keys;
    std::vector<double> st_med;
    for (const auto& [s, v] : by_sta)
        if (v.size() >= kRingFixPostfitStationMin) {
            common[s] = medianOf(v);
            st_keys.push_back(s);
            st_med.push_back(common[s]);
        }
    const std::vector<double> vs = crossSectionStandardize(st_med, std::vector<int>(st_med.size(), 0), 1, 0);
    const CrossSectionTail ts = crossSectionTailPooled(M.pool_station, vs, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    std::set<int> named;
    if (ts.formed)
        for (std::size_t k = 0; k < st_keys.size(); ++k)
            if (std::isfinite(vs[k]) && vs[k] > ts.crit) {
                named.insert(st_keys[k]);
                ++M.station_named;
                ++M.named_by_station[st_keys[k]];
            }
    std::vector<double> lev_c(lev.size(), kNaN);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto c = common.find(rows[i].sta);
        if (std::isfinite(lev[i])) lev_c[i] = c != common.end() ? lev[i] - c->second : lev[i];
    }

    // Detection: each held link against the other held links of this epoch, in its elevation band; the degrees of
    // freedom on the pooled recent epochs.
    const std::vector<double> v1 = crossSectionStandardize(r, band, kRingFixSignBands, kRingFixPostfitBandMin);
    const std::vector<double> vl = crossSectionStandardize(lev, band, kRingFixSignBands, kRingFixPostfitBandMin);
    const std::vector<double> vc = crossSectionStandardize(lev_c, band, kRingFixSignBands, kRingFixPostfitBandMin);
    const CrossSectionTail t1 = crossSectionTailPooled(M.pool_gross, v1, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    const CrossSectionTail tl = crossSectionTailPooled(M.pool_level, vl, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    const CrossSectionTail tc = crossSectionTailPooled(M.pool_level_c, vc, kRingFixPostfitFitP2, kRingFixPostfitAlpha);
    M.formed = t1.formed;
    M.cold_now = t1.formed && t1.cold;
    if (!M.formed) {
        M.no_cross += static_cast<long long>(rows.size());
        return {};   // the fixed rule stands this epoch
    }
    if (t1.cold) ++M.cold_epochs;
    if (now_s >= M.next_course_s) {
        M.course.emplace_back(now_s, t1.nu, t1.crit, tl.formed ? tl.nu : kNaN, tl.formed ? tl.crit : kNaN);
        M.next_course_s = now_s + 3600.0;
    }

    // Identification and the runs: a link beyond its tier's critical value for the tier's run trips. At a station
    // named this epoch, the level test reads the level less the station's common part.
    std::vector<RingFixPostfitVerdict> out(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        RingFixPostfitLink& P = *rows[i].P;
        if (std::isfinite(v1[i])) {
            ++M.tested_gross;
            P.gross_run = v1[i] > t1.crit ? P.gross_run + 1 : 0;
        } else {
            P.gross_run = 0;
        }
        const bool at_named = named.count(rows[i].sta) != 0;
        const double vlev = at_named ? vc[i] : vl[i];
        const CrossSectionTail& tlev = at_named ? tc : tl;
        if (tlev.formed && std::isfinite(vlev)) {
            ++M.tested_level;
            if (at_named) ++M.tested_level_c;
            P.level_run = vlev > tlev.crit ? P.level_run + 1 : 0;
        } else {
            P.level_run = 0;
        }
        out[i].gross = P.gross_run >= kRingFixPostfitGrossRun;
        out[i].level = P.level_run >= kRingFixPostfitLevelRun;
        out[i].v1 = v1[i];
        out[i].vlev = vlev;
    }
    return out;
}

void ringFixPostfitMonitorStep(NetworkRingFix& rf, const std::vector<RingFixDecideObs>& links,
                               const std::set<RingFixLinkId>& reheld, double now_s) {
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    RingFixPostfitMonitor& M = rf.postfit;
    std::vector<RingFixLink*> held;
    std::vector<RingFixPostfitRow> rows;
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
        held.push_back(&L);
        rows.push_back({&P, o.id.station, o.resid_if_m, mean, ringFixSignBand(o.elev_deg)});
    }
    M.prev_epoch_s = now_s;
    const std::vector<RingFixPostfitVerdict> v = ringFixPostfitTiers(M, rows, now_s);
    for (std::size_t i = 0; i < v.size(); ++i) {
        RingFixLink& L = *held[i];
        if ((v[i].gross || v[i].level) && !L.monitor_trip) {
            L.monitor_trip = true;   // adaptation: the release at the next epoch (cause monitor)
            L.monitor_trigger = v[i].gross ? RingFixMonitorTrigger::PostfitGross : RingFixMonitorTrigger::PostfitLevel;
            if (v[i].gross) {
                ++M.trips_gross;
                M.max_v_gross = std::max(M.max_v_gross, v[i].v1);
            } else {
                ++M.trips_level;
                M.max_v_level = std::max(M.max_v_level, v[i].vlev);
            }
        }
    }
}

}  // namespace GnssProcessor
