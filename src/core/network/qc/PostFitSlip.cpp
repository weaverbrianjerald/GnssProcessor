/**
 * @file PostFitSlip.cpp
 * @brief The post-fit slip flag's arithmetic (include/network/qc/PostFitSlip.hpp, card PSF): the projection, the
 *        frozen bar, the station-band scale, the gate selection and the epoch's commit.
 */

#include "network/qc/PostFitSlip.hpp"

#include "network/ar/RingFixWindow.hpp"   // ringFixSignBand (the elevation bands)

#include <algorithm>
#include <cmath>
#include <vector>

namespace GnssProcessor {

namespace {

double medianOf(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/// The link's step at @p t_s: p(t) - p(previous processed epoch), if it was seen there.
std::optional<double> stepOf(const PostFitSlipState& st, const PostFitSlipSample& s, double t_s) {
    const auto it = st.last_p.find({s.sta, s.sat});
    if (it == st.last_p.end()) return std::nullopt;
    const double dt = t_s - it->second.first;
    if (dt <= 0.0 || dt > 30.0 + kPostFitSlipStepTolS) return std::nullopt;
    return s.p_m - it->second.second;
}

bool inEpisode(const PostFitSlipState& st, int sta, const std::string& sat, double t_s) {
    const auto it = st.episode_until.find({sta, sat});
    return it != st.episode_until.end() && t_s < it->second;
}

}  // namespace

double postFitSlipProjection(double r1_m, double r2_m, double lam1_m, double lam2_m) {
    const double mu2 = (lam2_m / lam1_m) * (lam2_m / lam1_m);
    return (mu2 * r1_m - r2_m) / std::hypot(mu2, 1.0);
}

PostFitSlipBar postFitSlipBar(const std::deque<double>& pool, double alpha) {
    PostFitSlipBar b;
    b.pool_n = pool.size();
    if (!(alpha > 0.0)) return b;
    if (static_cast<double>(pool.size()) < kPostFitSlipPoolFactor / alpha) {   // a cold start: the normal-theory bar
        b.z_bar = kPostFitSlipNormalZ;
        b.formed = true;
        return b;
    }
    b.empirical = true;
    std::vector<double> v(pool.begin(), pool.end());
    const std::size_t k = std::min(v.size() - 1, static_cast<std::size_t>(std::floor((1.0 - alpha) * v.size())));
    std::nth_element(v.begin(), v.begin() + static_cast<long>(k), v.end());
    b.z_bar = v[k];
    b.formed = std::isfinite(b.z_bar) && b.z_bar > 0.0;
    return b;
}

double postFitSlipScale(const PostFitSlipState& st, int sta, int band, double t_s) {
    const auto it = st.sta_band_dp.find({sta, band});
    if (it == st.sta_band_dp.end()) return std::numeric_limits<double>::quiet_NaN();
    std::vector<double> v;
    for (const auto& [t, dp] : it->second)
        if (t < t_s && t >= t_s - kPostFitSlipScaleS) v.push_back(dp);
    if (v.size() < kPostFitSlipScaleMin) return std::numeric_limits<double>::quiet_NaN();
    const double med = medianOf(v);
    for (double& x : v) x = std::abs(x - med);
    const double s = 1.4826 * medianOf(std::move(v));
    return s > 0.0 ? s : std::numeric_limits<double>::quiet_NaN();
}

std::optional<PostFitSlipPick> postFitSlipSelectGateLink(const PostFitSlipState& st,
                                                         const std::vector<PostFitSlipSample>& samples,
                                                         const PostFitSlipBar& bar,
                                                         std::map<std::pair<int, int>, double>& scales,
                                                         const std::set<std::pair<int, std::string>>& dispatched,
                                                         double t_s) {
    if (!bar.formed) return std::nullopt;
    std::optional<PostFitSlipPick> best;
    for (const PostFitSlipSample& s : samples) {
        // A link in its episode is still tested (a slip repeated after a reset must be seen); it only stays out of
        // the pools that form the scale and the bar.
        if (s.freed || dispatched.count({s.sta, s.sat})) continue;
        const auto dp = stepOf(st, s, t_s);
        if (!dp) continue;
        const int band = ringFixSignBand(s.elev_deg);
        auto sit = scales.find({s.sta, band});
        if (sit == scales.end()) sit = scales.emplace(std::make_pair(s.sta, band), postFitSlipScale(st, s.sta, band, t_s)).first;
        const double sc = sit->second;
        if (!std::isfinite(sc)) continue;
        const double z = std::abs(*dp) / sc;
        if (z <= bar.z_bar) continue;
        if (!best || z > best->z) best = PostFitSlipPick{s.sta, s.sat, band, *dp, sc, z};
    }
    return best;
}

std::vector<std::pair<int, std::string>> postFitSlipCommit(PostFitSlipState& st,
                                                          const std::vector<PostFitSlipSample>& samples,
                                                          std::map<std::pair<int, int>, double>& scales,
                                                          const std::set<std::pair<int, std::string>>& dispatched,
                                                          double t_s, double alpha) {
    PostFitSlipCounters& C = st.counters;
    std::vector<std::pair<int, std::string>> recoupled;
    const std::size_t cap = static_cast<std::size_t>(std::ceil(kPostFitSlipPoolFactor / alpha));
    std::vector<std::pair<std::pair<int, int>, double>> new_dp;
    for (const PostFitSlipSample& s : samples) {
        ++C.samples;
        const std::pair<int, std::string> key{s.sta, s.sat};
        if (s.freed) ++C.freed_skip;
        const auto dp = stepOf(st, s, t_s);
        if (!dp) ++C.no_step;
        const bool episode = inEpisode(st, s.sta, s.sat, t_s);
        // An episode that ended: the link is back in the pools (the re-coupling edge).
        if (!episode) {
            const auto eit = st.episode_until.find(key);
            if (eit != st.episode_until.end()) {
                st.episode_until.erase(eit);
                ++C.recoupled;
                recoupled.push_back(key);
            }
        }
        if (dp && !s.freed && !episode && !dispatched.count(key)) {
            const int band = ringFixSignBand(s.elev_deg);
            auto sit = scales.find({s.sta, band});
            if (sit == scales.end())
                sit = scales.emplace(std::make_pair(s.sta, band), postFitSlipScale(st, s.sta, band, t_s)).first;
            if (std::isfinite(sit->second)) {
                ++C.tested;
                st.pool_z.push_back(std::abs(*dp) / sit->second);
            } else {
                ++C.no_scale;
            }
            new_dp.push_back({{s.sta, band}, *dp});
        }
        st.last_p[key] = {t_s, s.p_m};
    }
    for (const auto& [k, dp] : new_dp) st.sta_band_dp[k].push_back({t_s, dp});
    for (const auto& key : dispatched) st.episode_until[key] = t_s + kPostFitSlipEpisodeS;
    while (st.pool_z.size() > cap) st.pool_z.pop_front();
    // Prune: histories past their span, last projections of links gone for more than a span.
    for (auto it = st.sta_band_dp.begin(); it != st.sta_band_dp.end();) {
        auto& d = it->second;
        while (!d.empty() && d.front().first < t_s - kPostFitSlipScaleS) d.pop_front();
        it = d.empty() ? st.sta_band_dp.erase(it) : std::next(it);
    }
    for (auto it = st.last_p.begin(); it != st.last_p.end();)
        it = it->second.first < t_s - kPostFitSlipScaleS ? st.last_p.erase(it) : std::next(it);
    return recoupled;
}

}  // namespace GnssProcessor
