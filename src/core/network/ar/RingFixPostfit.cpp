/**
 * @file RingFixPostfit.cpp
 * @brief The held-link post-fit monitor (network.ring_fix.postfit_monitor): two tiers judged against the other held
 *        links of the same run (see RingFixPostfitMonitor in network/ar/RingFix.hpp).
 */

#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWindow.hpp"   // ringFixSignBand (the elevation bands)

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace GnssProcessor {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

double medianOf(std::vector<double> v) {
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    return v[h];
}

/// (median, 1.4826 MAD) of @p v; the scale is NaN when it is not positive.
std::pair<double, double> centreScale(const std::vector<double>& v) {
    const double med = medianOf(v);
    std::vector<double> a(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) a[i] = std::abs(v[i] - med);
    const double s = 1.4826 * medianOf(std::move(a));
    return {med, s > 0.0 ? s : kNaN};
}

/// Each value's distance from its band's centre over its band's scale: the band's own cross-section when it holds at
/// least kRingFixPostfitBandMin values, else every band together; NaN where neither is available.
std::vector<double> standardize(const std::vector<double>& x, const std::vector<int>& band) {
    std::vector<double> z(x.size(), kNaN);
    std::vector<double> all;
    std::vector<double> per[kRingFixSignBands];
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (!std::isfinite(x[i])) continue;
        all.push_back(x[i]);
        per[band[i]].push_back(x[i]);
    }
    if (all.size() < kRingFixPostfitBandMin) return z;
    const auto whole = centreScale(all);
    std::pair<double, double> cs[kRingFixSignBands];
    for (int b = 0; b < kRingFixSignBands; ++b)
        cs[b] = per[b].size() >= kRingFixPostfitBandMin ? centreScale(per[b]) : whole;
    for (std::size_t i = 0; i < x.size(); ++i)
        if (std::isfinite(x[i]) && std::isfinite(cs[band[i]].second))
            z[i] = std::abs(x[i] - cs[band[i]].first) / cs[band[i]].second;
    return z;
}

/// The reference of one tier: the previous epochs' values, the largest first (enough of them that leaving one link's
/// values out still leaves the (m + 1)-th largest), with m = floor(alpha N).
struct TierBar {
    std::vector<std::pair<double, RingFixLinkId>> top;
    std::size_t m{0};
    bool formed{false};

    /// The bar for @p id: the (m + 1)-th largest value of the other links; NaN when there are too few.
    double forLink(const RingFixLinkId& id) const {
        std::size_t k = 0;
        for (const auto& [z, lid] : top) {
            if (!(lid < id) && !(id < lid)) continue;   // the tested link's own values
            if (k++ == m) return z;
        }
        return kNaN;
    }
    /// The bar with no link left out (the course's record).
    double global() const { return top.size() > m ? top[m].first : kNaN; }
};

TierBar tierBar(const std::deque<RingFixPostfitEpoch>& hist, bool level) {
    TierBar t;
    if (hist.size() < kRingFixPostfitBarEpochs) return t;
    std::vector<std::pair<double, RingFixLinkId>> all;
    for (const RingFixPostfitEpoch& e : hist)
        for (const auto& v : (level ? e.level : e.gross)) all.push_back(v);
    if (all.empty()) return t;
    t.m = static_cast<std::size_t>(std::floor(kRingFixPostfitAlpha * static_cast<double>(all.size())));
    // One link contributes at most one value per epoch: the top m + 1 + span values always hold the bar for any link.
    const std::size_t keep = std::min(all.size(), t.m + 1 + kRingFixPostfitBarEpochs);
    std::partial_sort(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(keep), all.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });
    all.resize(keep);
    t.top = std::move(all);
    t.formed = true;
    return t;
}

}  // namespace

void ringFixPostfitMonitorStep(NetworkRingFix& rf, const std::vector<RingFixDecideObs>& links,
                               const std::set<RingFixLinkId>& reheld, double now_s) {
    RingFixPostfitMonitor& M = rf.postfit;
    struct Row {
        RingFixLink* L;
        RingFixPostfitLink* P;
        RingFixLinkId id;
        int band;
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
        rows.push_back({&L, &P, o.id, ringFixSignBand(o.elev_deg)});
        r.push_back(o.resid_if_m);
        lev.push_back(mean);
        band.push_back(rows.back().band);
    }
    M.prev_epoch_s = now_s;

    const std::vector<double> z1 = standardize(r, band);
    const std::vector<double> z10 = standardize(lev, band);
    const TierBar bar1 = tierBar(M.hist, false);
    const TierBar bar10 = tierBar(M.hist, true);
    M.formed = bar1.formed && bar10.formed;
    if (M.formed && now_s >= M.next_course_s) {
        M.course.emplace_back(now_s, bar1.global(), bar10.global());
        M.next_course_s = now_s + 3600.0;
    }

    RingFixPostfitEpoch next;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        Row& w = rows[i];
        if (!std::isfinite(z1[i])) ++M.no_cross;
        if (std::isfinite(z1[i])) next.gross.emplace_back(z1[i], w.id);
        if (std::isfinite(z10[i])) next.level.emplace_back(z10[i], w.id);
        if (!M.formed) continue;   // the fixed rule stands this epoch (ringFixDecideStep)
        const double b1 = std::isfinite(z1[i]) ? bar1.forLink(w.id) : kNaN;
        const double b10 = std::isfinite(z10[i]) ? bar10.forLink(w.id) : kNaN;
        if (std::isfinite(b1)) {
            ++M.tested_gross;
            w.P->gross_run = z1[i] > b1 ? w.P->gross_run + 1 : 0;
        } else {
            w.P->gross_run = 0;
        }
        if (std::isfinite(b10)) {
            ++M.tested_level;
            w.P->level_run = z10[i] > b10 ? w.P->level_run + 1 : 0;
        } else {
            w.P->level_run = 0;
        }
        const bool gross = w.P->gross_run >= kRingFixPostfitGrossRun;
        const bool level = w.P->level_run >= kRingFixPostfitLevelRun;
        if ((gross || level) && !w.L->monitor_trip) {
            w.L->monitor_trip = true;
            w.L->monitor_trigger = gross ? RingFixMonitorTrigger::PostfitGross : RingFixMonitorTrigger::PostfitLevel;
            if (gross) {
                ++M.trips_gross;
                M.max_z_gross = std::max(M.max_z_gross, z1[i]);
            } else {
                ++M.trips_level;
                M.max_z_level = std::max(M.max_z_level, z10[i]);
            }
        }
    }
    // This epoch's values, every one (those that tripped included), join the reference of the next epochs.
    M.hist.push_back(std::move(next));
    while (M.hist.size() > kRingFixPostfitBarEpochs) M.hist.pop_front();
}

}  // namespace GnssProcessor
