/**
 * @file PostFitSlip.cpp
 * @brief The post-fit slip flag's arithmetic (include/network/qc/PostFitSlip.hpp, card PSF): the projection, the
 *        pass's cross-section and test, the identification and the epoch's commit.
 */

#include "network/qc/PostFitSlip.hpp"

#include "network/ar/RingFix.hpp"            // kRingFixSignBands
#include "network/ar/RingFixWindow.hpp"      // ringFixSignBand (the elevation bands)
#include "network/qc/CrossSectionTest.hpp"   // the robust standardization and Student's t tail

#include <algorithm>
#include <cmath>
#include <vector>

namespace GnssProcessor {

namespace {

/// The link's step at @p t_s: p(t) - p(previous processed epoch), if it was seen there.
std::optional<double> stepOf(const PostFitSlipState& st, const PostFitSlipSample& s, double t_s) {
    const auto it = st.last_p.find({s.sta, s.sat});
    if (it == st.last_p.end()) return std::nullopt;
    const double dt = t_s - it->second.first;
    if (dt <= 0.0 || dt > 30.0 + kPostFitSlipStepTolS) return std::nullopt;
    return s.p_m - it->second.second;
}

double medianOf(std::vector<double> v) {
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    return v[h];
}

/// The named cases of one grouping: groups whose median v (at least @p nmin members) stands out of the other groups'
/// medians under the same robust t test; their standardized medians.
template <class Key>
std::map<Key, double> namedGroups(const std::map<Key, std::vector<double>>& groups, std::size_t nmin) {
    std::vector<Key> keys;
    std::vector<double> med;
    for (const auto& [k, vs] : groups) {
        if (vs.size() < nmin) continue;
        keys.push_back(k);
        med.push_back(medianOf(vs));
    }
    std::map<Key, double> out;
    const std::vector<int> one_band(med.size(), 0);
    const std::vector<double> vg = crossSectionStandardize(med, one_band, 1, 0);
    const CrossSectionTail tg = crossSectionTail(vg, kPostFitSlipFitP2, kPostFitSlipAlpha);
    if (!tg.formed) return out;
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (std::isfinite(vg[i]) && vg[i] > tg.crit) out[keys[i]] = vg[i];
    return out;
}

}  // namespace

double postFitSlipProjection(double r1_m, double r2_m, double lam1_m, double lam2_m) {
    const double mu2 = (lam2_m / lam1_m) * (lam2_m / lam1_m);
    return (mu2 * r1_m - r2_m) / std::hypot(mu2, 1.0);
}

PostFitSlipCross postFitSlipCrossSection(PostFitSlipState& st, const std::vector<PostFitSlipSample>& samples,
                                         const std::set<std::pair<int, std::string>>& dispatched, double t_s,
                                         bool first_pass) {
    PostFitSlipCross cs;
    std::vector<double> dp;
    std::vector<int> band;
    for (const PostFitSlipSample& s : samples) {
        if (s.freed || dispatched.count({s.sta, s.sat}) != 0) continue;
        const auto d = stepOf(st, s, t_s);
        if (!d) continue;
        const int b = ringFixSignBand(s.elev_deg);
        cs.rows.push_back({s.sta, s.sat, b, *d, 0.0, s.held});
        dp.push_back(*d);
        band.push_back(b);
    }
    const std::vector<double> v = crossSectionStandardize(dp, band, kRingFixSignBands, kPostFitSlipBandMin);
    const CrossSectionTail t = crossSectionTailPooled(st.pool, v, kPostFitSlipFitP2, kPostFitSlipAlpha,
                                                      kCrossSectionPoolEpochs, !first_pass);
    cs.formed = t.formed;
    cs.cold = t.cold;
    cs.nu = t.nu;
    cs.crit = t.crit;
    std::map<int, std::vector<double>> by_sta;
    std::map<std::string, std::vector<double>> by_sat;
    for (std::size_t i = 0; i < cs.rows.size(); ++i) {
        cs.rows[i].v = v[i];
        if (!std::isfinite(v[i])) continue;
        by_sta[cs.rows[i].sta].push_back(v[i]);
        by_sat[cs.rows[i].sat].push_back(v[i]);
    }
    if (!cs.formed) return cs;
    cs.station_v = namedGroups(by_sta, kPostFitSlipStationMin);
    cs.sat_v = namedGroups(by_sat, kPostFitSlipSatMin);
    for (const auto& [k, x] : cs.station_v) cs.station_wide.insert(k);
    for (const auto& [k, x] : cs.sat_v) cs.sat_wide.insert(k);
    return cs;
}

std::optional<PostFitSlipPick> postFitSlipSelect(const PostFitSlipCross& cs) {
    if (!cs.formed) return std::nullopt;
    std::optional<PostFitSlipPick> best;
    for (const PostFitSlipPick& r : cs.rows) {
        if (!std::isfinite(r.v) || r.v <= cs.crit || r.held) continue;
        if (cs.station_wide.count(r.sta) != 0 || cs.sat_wide.count(r.sat) != 0) continue;
        if (!best || r.v > best->v) best = r;
    }
    return best;
}

void postFitSlipCommit(PostFitSlipState& st, const std::vector<PostFitSlipSample>& samples, double t_s) {
    PostFitSlipCounters& C = st.counters;
    for (const PostFitSlipSample& s : samples) {
        ++C.samples;
        if (s.freed) ++C.freed_skip;
        else if (!stepOf(st, s, t_s)) ++C.no_step;
    }
    for (const PostFitSlipSample& s : samples) st.last_p[{s.sta, s.sat}] = {t_s, s.p_m};
    // Last projections of links gone for more than an hour are dropped.
    for (auto it = st.last_p.begin(); it != st.last_p.end();)
        it = it->second.first < t_s - 3600.0 ? st.last_p.erase(it) : std::next(it);
}

}  // namespace GnssProcessor
