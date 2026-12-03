/**
 * @file CrossSectionTest.cpp
 * @brief The network's same-epoch cross-sectional outlier test (see network/qc/CrossSectionTest.hpp).
 */

#include "network/qc/CrossSectionTest.hpp"

#include "math/StudentT.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace GnssProcessor {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

double quantileOf(std::vector<double> v, double q) {
    const std::size_t k = std::min(v.size() - 1, static_cast<std::size_t>(std::floor(q * static_cast<double>(v.size() - 1))));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

/// (median, MAD) of @p v (the raw median absolute deviation, no Gaussian factor).
std::pair<double, double> medianMad(const std::vector<double>& v) {
    const double med = quantileOf(v, 0.5);
    std::vector<double> a(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) a[i] = std::abs(v[i] - med);
    return {med, quantileOf(std::move(a), 0.5)};
}

}  // namespace

std::vector<double> crossSectionStandardize(const std::vector<double>& x, const std::vector<int>& band, int n_bands,
                                            std::size_t band_min) {
    std::vector<double> v(x.size(), kNaN);
    std::vector<double> all;
    std::vector<std::vector<double>> per(static_cast<std::size_t>(n_bands));
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (!std::isfinite(x[i])) continue;
        all.push_back(x[i]);
        per[static_cast<std::size_t>(band[i])].push_back(x[i]);
    }
    if (all.size() < kCrossSectionMin) return v;
    const auto whole = medianMad(all);
    std::vector<std::pair<double, double>> cs(static_cast<std::size_t>(n_bands), whole);
    for (int b = 0; b < n_bands; ++b)
        if (per[static_cast<std::size_t>(b)].size() >= band_min) cs[static_cast<std::size_t>(b)] = medianMad(per[static_cast<std::size_t>(b)]);
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (!std::isfinite(x[i])) continue;
        const auto& [med, mad] = cs[static_cast<std::size_t>(band[i])];
        if (mad > 0.0) v[i] = std::abs(x[i] - med) / mad;
    }
    return v;
}

CrossSectionTail crossSectionTail(const std::vector<double>& v, double p2_fit, double alpha) {
    CrossSectionTail t;
    std::vector<double> f;
    f.reserve(v.size());
    for (double x : v)
        if (std::isfinite(x)) f.push_back(x);
    t.n = f.size();
    if (t.n < kCrossSectionMin) return t;
    t.formed = true;
    if (t.n < kCrossSectionNuMin) {
        t.cold = true;
        t.nu = kCrossSectionColdNu;
    } else {
        const std::size_t fit_min = std::max(kCrossSectionFitMin,
                                             static_cast<std::size_t>(std::ceil(2.0 / std::max(p2_fit, 1e-9))));
        const double p2 = t.n >= fit_min ? p2_fit : 0.05;
        const double med = quantileOf(f, 0.5);
        const double hi = quantileOf(f, 1.0 - p2);
        t.nu = med > 0.0 ? StudentT::nuFromQuantileRatio(hi / med, p2) : kCrossSectionColdNu;
        // The floor: a tail heavier than t(3) is not believed (a few bad values in the upper tail are enough to
        // make it so), so the critical value never exceeds the gross test's.
        t.nu = std::max(t.nu, kCrossSectionColdNu);
    }
    t.crit = StudentT::criticalOverMedian(alpha, t.nu);
    return t;
}

CrossSectionTail crossSectionTailPooled(CrossSectionPool& pool, const std::vector<double>& v, double p2_fit,
                                        double alpha, std::size_t epochs, bool replace_last) {
    if (replace_last && !pool.epochs.empty()) pool.epochs.pop_back();
    std::vector<double> now;
    now.reserve(v.size());
    for (double x : v)
        if (std::isfinite(x)) now.push_back(x);
    const bool usable = now.size() >= kCrossSectionMin;
    pool.epochs.push_back(std::move(now));
    while (pool.epochs.size() > std::max<std::size_t>(1, epochs)) pool.epochs.pop_front();
    if (!usable) return CrossSectionTail{};
    std::vector<double> all;
    for (const auto& e : pool.epochs) all.insert(all.end(), e.begin(), e.end());
    return crossSectionTail(all, p2_fit, alpha);
}

namespace {

/// The weighted small cross-section (relative variances w2 in every epoch that has them; an epoch without them counts
/// each value with weight 1).
CrossSectionSmallTest crossSectionSmallTestWeighted(const CrossSectionSmallPool& pool, const std::string& id,
                                                    double alpha, std::size_t min_values) {
    CrossSectionSmallTest r;
    struct Others { std::vector<double> x, w2; };
    const auto others = [&id](const CrossSectionSmallEpoch& e) {
        Others o;
        for (std::size_t i = 0; i < e.x.size(); ++i) {
            const double w2 = e.w2.empty() ? 1.0 : e.w2[i];
            if (e.ids[i] != id && std::isfinite(e.x[i]) && std::isfinite(w2) && w2 > 0.0) {
                o.x.push_back(e.x[i]);
                o.w2.push_back(w2);
            }
        }
        return o;
    };
    // The weighted centre of some values and the sum of their weights.
    const auto centre = [](const Others& o, double& sum_w) {
        double c = 0.0;
        sum_w = 0.0;
        for (std::size_t j = 0; j < o.x.size(); ++j) {
            c += o.x[j] / o.w2[j];
            sum_w += 1.0 / o.w2[j];
        }
        return c / sum_w;
    };
    const CrossSectionSmallEpoch& now = pool.epochs.back();
    double x_id = kNaN, w2_id = kNaN;
    for (std::size_t i = 0; i < now.x.size(); ++i)
        if (now.ids[i] == id && std::isfinite(now.x[i])) {
            x_id = now.x[i];
            w2_id = now.w2.empty() ? 1.0 : now.w2[i];
        }
    const Others o_now = others(now);
    r.n = o_now.x.size() + (std::isfinite(x_id) ? 1 : 0);
    if (!std::isfinite(x_id) || !(w2_id > 0.0) || r.n < std::max<std::size_t>(min_values, 3)) return r;
    double ss = 0.0, dof = 0.0;
    for (const auto& e : pool.epochs) {
        const Others o = others(e);
        if (o.x.size() < 2) continue;
        double sum_w = 0.0;
        const double c = centre(o, sum_w);
        for (std::size_t j = 0; j < o.x.size(); ++j) ss += (o.x[j] - c) * (o.x[j] - c) / o.w2[j];
        dof += static_cast<double>(o.x.size() - 1);
    }
    if (dof <= 0.0 || ss <= 0.0) return r;
    double sum_w_now = 0.0;
    const double c_now = centre(o_now, sum_w_now);
    r.formed = true;
    r.nu = dof;
    r.scale = std::sqrt(ss / dof);
    r.t = (x_id - c_now) / (r.scale * std::sqrt(w2_id + 1.0 / sum_w_now));
    r.crit = StudentT::twoSidedQuantile(alpha, r.nu);
    r.refused = std::abs(r.t) > r.crit;
    return r;
}

}  // namespace

void crossSectionSmallPush(CrossSectionSmallPool& pool, CrossSectionSmallEpoch epoch, std::size_t epochs) {
    pool.epochs.push_back(std::move(epoch));
    while (pool.epochs.size() > std::max<std::size_t>(1, epochs)) pool.epochs.pop_front();
}

CrossSectionSmallTest crossSectionSmallTest(const CrossSectionSmallPool& pool, const std::string& id, double alpha,
                                            std::size_t min_values) {
    CrossSectionSmallTest r;
    if (pool.epochs.empty()) return r;
    // The others of one epoch: every finite value whose identity is not the tested one.
    const auto others = [&id](const CrossSectionSmallEpoch& e) {
        std::vector<double> o;
        for (std::size_t i = 0; i < e.x.size(); ++i)
            if (e.ids[i] != id && std::isfinite(e.x[i])) o.push_back(e.x[i]);
        return o;
    };
    if (!pool.epochs.back().w2.empty()) return crossSectionSmallTestWeighted(pool, id, alpha, min_values);
    const CrossSectionSmallEpoch& now = pool.epochs.back();
    double x_id = kNaN;
    for (std::size_t i = 0; i < now.x.size(); ++i)
        if (now.ids[i] == id && std::isfinite(now.x[i])) x_id = now.x[i];
    const std::vector<double> o_now = others(now);
    r.n = o_now.size() + (std::isfinite(x_id) ? 1 : 0);
    if (!std::isfinite(x_id) || r.n < std::max<std::size_t>(min_values, 3)) return r;
    // The pooled variance of the others about their own epoch mean.
    double ss = 0.0, dof = 0.0;
    for (const auto& e : pool.epochs) {
        const std::vector<double> o = others(e);
        if (o.size() < 2) continue;
        double mean = 0.0;
        for (double v : o) mean += v;
        mean /= static_cast<double>(o.size());
        for (double v : o) ss += (v - mean) * (v - mean);
        dof += static_cast<double>(o.size() - 1);
    }
    if (dof <= 0.0 || ss <= 0.0) return r;
    double mean_now = 0.0;
    for (double v : o_now) mean_now += v;
    const double m = static_cast<double>(o_now.size());
    mean_now /= m;
    r.formed = true;
    r.nu = dof;
    r.scale = std::sqrt(ss / dof);
    r.t = (x_id - mean_now) / (r.scale * std::sqrt(1.0 + 1.0 / m));
    r.crit = StudentT::twoSidedQuantile(alpha, r.nu);
    r.refused = std::abs(r.t) > r.crit;
    return r;
}

}  // namespace GnssProcessor
