/**
 * @file test_cross_section_small.cpp
 * @brief Unit tests for the small cross-section test of network/qc/CrossSectionTest (one value against the others of
 *        its epoch, the scale pooled over the last epochs without it).
 *
 * The null simulation: independent Gaussian values, 3 to 8 a epoch; the false-alarm rate at alpha 1e-3 is at or under
 * the level (within three binomial standard deviations of the trial count) with the pool full and while it fills. Also:
 * a pivot that is off by a few scales is refused once the pool has a few epochs; a value that stays off does not widen
 * its own scale; below the minimum there is no test.  The weighted form (relative variances per value): empty weights
 * are the equal-weight form bit for bit; with one loose value (0.8 m among 2.5 cm values) the rate is at or under the
 * level whichever value is tested, pool full and filling; a 10 cm fault on a converged value is still refused, where
 * the equal-weight form loses it in the loose value's spread.
 *
 * Suite @c CrossSectionSmall is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "math/StudentT.hpp"
#include "network/qc/CrossSectionTest.hpp"

#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kAlpha = 1e-3;

std::vector<std::string> idsOf(int n) {
    std::vector<std::string> ids;
    for (int i = 0; i < n; ++i) ids.push_back("G" + std::to_string(10 + i));
    return ids;
}

CrossSectionSmallEpoch gaussianEpoch(const std::vector<std::string>& ids, std::mt19937_64& rng, double sigma) {
    std::normal_distribution<double> g(0.0, sigma);
    CrossSectionSmallEpoch e;
    e.ids = ids;
    for (std::size_t i = 0; i < ids.size(); ++i) e.x.push_back(g(rng));
    return e;
}

/// The bound a false-alarm count of @p trials tests may reach: alpha plus three binomial standard deviations.
long bound(long trials) {
    const double mean = kAlpha * static_cast<double>(trials);
    return static_cast<long>(std::ceil(mean + 3.0 * std::sqrt(mean)));
}

}  // namespace

TEST(CrossSectionSmall, TheFalseAlarmRateIsAtOrUnderTheLevelWithThePoolFullForThreeToEightValues) {
    std::mt19937_64 rng(20261202);
    for (int n = 3; n <= 8; ++n) {
        const std::vector<std::string> ids = idsOf(n);
        CrossSectionSmallPool pool;
        long trials = 0, alarms = 0;
        for (int e = 0; e < 120000; ++e) {
            crossSectionSmallPush(pool, gaussianEpoch(ids, rng, 0.02));
            if (pool.epochs.size() < kCrossSectionPoolEpochs) continue;
            const CrossSectionSmallTest t = crossSectionSmallTest(pool, ids[0], kAlpha);
            ASSERT_TRUE(t.formed);
            EXPECT_DOUBLE_EQ(t.nu, static_cast<double>(kCrossSectionPoolEpochs * static_cast<std::size_t>(n - 2)));
            ++trials;
            alarms += t.refused;
        }
        EXPECT_LE(alarms, bound(trials)) << n << " values: " << alarms << " alarms in " << trials;
    }
}

TEST(CrossSectionSmall, TheFalseAlarmRateIsAtOrUnderTheLevelWhileThePoolFills) {
    std::mt19937_64 rng(20261203);
    for (int n : { 3, 5, 8 }) {
        const std::vector<std::string> ids = idsOf(n);
        for (std::size_t fill : { std::size_t{ 1 }, std::size_t{ 2 }, std::size_t{ 5 } }) {
            long trials = 0, alarms = 0;
            for (int k = 0; k < 40000; ++k) {
                CrossSectionSmallPool pool;
                for (std::size_t e = 0; e < fill; ++e) crossSectionSmallPush(pool, gaussianEpoch(ids, rng, 0.02));
                const CrossSectionSmallTest t = crossSectionSmallTest(pool, ids[0], kAlpha);
                ASSERT_TRUE(t.formed);
                ++trials;
                alarms += t.refused;
            }
            EXPECT_LE(alarms, bound(trials)) << n << " values, " << fill << " epochs: " << alarms << " in " << trials;
        }
    }
}

TEST(CrossSectionSmall, APivotOffBySeveralScalesIsRefusedOnceThePoolHasEpochs) {
    std::mt19937_64 rng(7);
    const std::vector<std::string> ids = idsOf(4);
    CrossSectionSmallPool pool;
    CrossSectionSmallTest t;
    for (int e = 0; e < 10; ++e) {
        CrossSectionSmallEpoch ep = gaussianEpoch(ids, rng, 0.02);
        ep.x[0] += 0.30;   // the tested value 15 scales off, every epoch
        crossSectionSmallPush(pool, ep);
        t = crossSectionSmallTest(pool, ids[0], kAlpha);
    }
    ASSERT_TRUE(t.formed);
    EXPECT_TRUE(t.refused) << "|T| " << t.t << " crit " << t.crit;
    EXPECT_LT(t.scale, 0.04);   // the offset value is in no epoch's scale
}

TEST(CrossSectionSmall, BelowTheMinimumOrWithoutTheTestedValueThereIsNoTest) {
    std::mt19937_64 rng(11);
    CrossSectionSmallPool pool;
    crossSectionSmallPush(pool, gaussianEpoch(idsOf(2), rng, 0.02));
    EXPECT_FALSE(crossSectionSmallTest(pool, "G10", kAlpha).formed);   // two values
    crossSectionSmallPush(pool, gaussianEpoch(idsOf(3), rng, 0.02));
    EXPECT_TRUE(crossSectionSmallTest(pool, "G10", kAlpha).formed);
    EXPECT_FALSE(crossSectionSmallTest(pool, "G99", kAlpha).formed);   // absent
    EXPECT_FALSE(crossSectionSmallTest(pool, "G10", kAlpha, 4).formed); // a caller's larger minimum
}

namespace {

/// Today's equal-weight statistic written out literally (the reference for the bit-for-bit case).
CrossSectionSmallTest equalWeightReference(const CrossSectionSmallPool& pool, const std::string& id, double alpha) {
    CrossSectionSmallTest r;
    const auto others = [&id](const CrossSectionSmallEpoch& e) {
        std::vector<double> o;
        for (std::size_t i = 0; i < e.x.size(); ++i)
            if (e.ids[i] != id && std::isfinite(e.x[i])) o.push_back(e.x[i]);
        return o;
    };
    const CrossSectionSmallEpoch& now = pool.epochs.back();
    double x_id = std::numeric_limits<double>::quiet_NaN();
    for (std::size_t i = 0; i < now.x.size(); ++i)
        if (now.ids[i] == id && std::isfinite(now.x[i])) x_id = now.x[i];
    const std::vector<double> o_now = others(now);
    r.n = o_now.size() + 1;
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

/// An epoch of n values: value 1 loose (sd 0.8 m), the others sd @p sd_tight; a common level; relative variances set
/// when @p weighted.
CrossSectionSmallEpoch looseEpoch(const std::vector<std::string>& ids, std::mt19937_64& rng, double sd_tight,
                                  bool weighted) {
    std::normal_distribution<double> g(0.0, 1.0);
    CrossSectionSmallEpoch e;
    e.ids = ids;
    const double level = 5.0 * g(rng);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const double sd = i == 1 ? 0.8 : sd_tight;
        e.x.push_back(level + sd * g(rng));
        if (weighted) e.w2.push_back(sd * sd);
    }
    return e;
}

}  // namespace

TEST(CrossSectionSmall, EmptyWeightsAreTheEqualWeightFormBitForBit) {
    std::mt19937_64 rng(31);
    for (int n = 3; n <= 8; ++n) {
        const std::vector<std::string> ids = idsOf(n);
        CrossSectionSmallPool pool;
        for (int e = 0; e < 14; ++e) {
            crossSectionSmallPush(pool, gaussianEpoch(ids, rng, 0.02));
            for (const auto& id : ids) {
                const CrossSectionSmallTest a = crossSectionSmallTest(pool, id, kAlpha);
                const CrossSectionSmallTest b = equalWeightReference(pool, id, kAlpha);
                ASSERT_TRUE(a.formed);
                EXPECT_EQ(a.t, b.t);
                EXPECT_EQ(a.scale, b.scale);
                EXPECT_EQ(a.nu, b.nu);
                EXPECT_EQ(a.crit, b.crit);
                EXPECT_EQ(a.refused, b.refused);
            }
        }
    }
}

TEST(CrossSectionSmall, WeightedTheRateIsAtOrUnderTheLevelWithOneLooseValuePoolFull) {
    std::mt19937_64 rng(41);
    for (int n = 3; n <= 8; ++n) {
        const std::vector<std::string> ids = idsOf(n);
        CrossSectionSmallPool pool;
        long trials = 0, alarms_tight = 0, alarms_loose = 0;
        for (int e = 0; e < 60000; ++e) {
            crossSectionSmallPush(pool, looseEpoch(ids, rng, 0.025, true));
            if (pool.epochs.size() < kCrossSectionPoolEpochs) continue;
            const CrossSectionSmallTest tight = crossSectionSmallTest(pool, ids[0], kAlpha);
            const CrossSectionSmallTest loose = crossSectionSmallTest(pool, ids[1], kAlpha);
            ASSERT_TRUE(tight.formed && loose.formed);
            ++trials;
            alarms_tight += tight.refused;
            alarms_loose += loose.refused;
        }
        EXPECT_LE(alarms_tight, bound(trials)) << n << " values, a tight value tested: " << alarms_tight;
        EXPECT_LE(alarms_loose, bound(trials)) << n << " values, the loose value tested: " << alarms_loose;
    }
}

TEST(CrossSectionSmall, WeightedTheRateIsAtOrUnderTheLevelWithOneLooseValueWhileThePoolFills) {
    std::mt19937_64 rng(43);
    for (int n : { 3, 5, 8 }) {
        const std::vector<std::string> ids = idsOf(n);
        for (std::size_t fill : { std::size_t{ 1 }, std::size_t{ 2 }, std::size_t{ 5 } }) {
            long trials = 0, alarms = 0;
            for (int k = 0; k < 20000; ++k) {
                CrossSectionSmallPool pool;
                for (std::size_t e = 0; e < fill; ++e) crossSectionSmallPush(pool, looseEpoch(ids, rng, 0.025, true));
                const CrossSectionSmallTest t = crossSectionSmallTest(pool, ids[1], kAlpha);
                ASSERT_TRUE(t.formed);
                ++trials;
                alarms += t.refused;
            }
            EXPECT_LE(alarms, bound(trials)) << n << " values, " << fill << " epochs: " << alarms << " in " << trials;
        }
    }
}

TEST(CrossSectionSmall, WeightedATenCentimetreFaultOnAConvergedValueIsStillRefused) {
    std::mt19937_64 rng(47);
    const std::vector<std::string> ids = idsOf(8);
    long trials = 0, weighted = 0, equal = 0;
    for (int k = 0; k < 2000; ++k) {
        CrossSectionSmallPool pw, pe;
        for (std::size_t e = 0; e < kCrossSectionPoolEpochs; ++e) {
            CrossSectionSmallEpoch ep = looseEpoch(ids, rng, 0.02, true);
            if (e + 1 == kCrossSectionPoolEpochs) ep.x[0] += 0.10;   // the fault, this epoch, on a converged value
            CrossSectionSmallEpoch eq = ep;
            eq.w2.clear();
            crossSectionSmallPush(pw, ep);
            crossSectionSmallPush(pe, eq);
        }
        ++trials;
        weighted += crossSectionSmallTest(pw, ids[0], kAlpha).refused;
        equal += crossSectionSmallTest(pe, ids[0], kAlpha).refused;
    }
    EXPECT_GE(weighted, trials * 8 / 10) << "weighted: " << weighted << " of " << trials;
    EXPECT_LE(equal, trials / 20) << "equal weights (the loose value widens the scale): " << equal;
}
