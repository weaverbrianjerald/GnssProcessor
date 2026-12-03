/**
 * @file test_cross_section_small.cpp
 * @brief Unit tests for the small cross-section test of network/qc/CrossSectionTest (one value against the others of
 *        its epoch, the scale pooled over the last epochs without it).
 *
 * The null simulation: independent Gaussian values, 3 to 8 a epoch; the false-alarm rate at alpha 1e-3 is at or under
 * the level (within three binomial standard deviations of the trial count) with the pool full and while it fills. Also:
 * a pivot that is off by a few scales is refused once the pool has a few epochs; a value that stays off does not widen
 * its own scale; below the minimum there is no test.
 *
 * Suite @c CrossSectionSmall is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/qc/CrossSectionTest.hpp"

#include <cmath>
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
