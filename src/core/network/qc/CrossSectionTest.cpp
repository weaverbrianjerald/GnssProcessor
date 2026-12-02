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

}  // namespace GnssProcessor
