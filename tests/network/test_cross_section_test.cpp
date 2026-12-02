/**
 * @file test_cross_section_test.cpp
 * @brief Student's t (math/StudentT) against tabulated values, and the network's same-epoch cross-sectional test
 *        (network/qc/CrossSectionTest): the robust standardization, the degrees of freedom of a light and a
 *        heavy-tailed cross-section, and the cold tail below 100 values.
 */

#include <gtest/gtest.h>

#include "math/StudentT.hpp"
#include "network/qc/CrossSectionTest.hpp"

#include <cmath>
#include <vector>

using namespace GnssProcessor;

TEST(StudentT, QuantilesMatchTheTables) {
    EXPECT_NEAR(StudentT::twoSidedQuantile(0.05, 1.0), 12.706, 1e-3);
    EXPECT_NEAR(StudentT::twoSidedQuantile(0.05, 3.0), 3.182, 1e-3);
    EXPECT_NEAR(StudentT::twoSidedQuantile(0.05, 10.0), 2.228, 1e-3);
    EXPECT_NEAR(StudentT::twoSidedQuantile(0.5, 3.0), 0.765, 1e-3);
    EXPECT_NEAR(StudentT::twoSidedQuantile(1e-4, StudentT::kStudentTNormalNu), 3.8906, 1e-3);
    EXPECT_NEAR(StudentT::twoSidedTail(2.228, 10.0), 0.05, 1e-4);
    EXPECT_NEAR(StudentT::criticalOverMedian(1e-4, 3.0), 36.6, 0.1);
}

TEST(StudentT, TheDegreesOfFreedomComeBackFromTheirQuantileRatio) {
    for (double nu : {1.5, 3.0, 4.5, 8.0, 25.0}) {
        const double r = StudentT::twoSidedQuantile(0.01, nu) / StudentT::twoSidedQuantile(0.5, nu);
        EXPECT_NEAR(StudentT::nuFromQuantileRatio(r, 0.01), nu, 1e-3 * nu) << nu;
    }
    EXPECT_EQ(StudentT::nuFromQuantileRatio(2.0, 0.05), StudentT::kStudentTNormalNu);   // lighter than the normal
}

TEST(CrossSectionTail, StandardizesByBandAndEstimatesTheTail) {
    // 300 values in one band: a heavy-tailed sample (deterministic t(3)-like quantiles) and three gross values.
    std::vector<double> x;
    std::vector<int> band;
    for (int i = 0; i < 300; ++i) {
        const double p = (i + 0.5) / 300.0;   // two-sided tail probabilities, spread over (0, 1)
        const double q = StudentT::twoSidedQuantile(p, 3.0);
        x.push_back(0.002 * (i % 2 == 0 ? q : -q));
        band.push_back(1);
    }
    x[10] = 1.0;
    const std::vector<double> v = crossSectionStandardize(x, band, 4, 20);
    const CrossSectionTail t = crossSectionTail(v, 0.01, 1e-4);
    ASSERT_TRUE(t.formed);
    EXPECT_FALSE(t.cold);
    EXPECT_GT(t.nu, 2.0);
    EXPECT_LT(t.nu, 5.0);
    EXPECT_GT(v[10], t.crit);   // the gross value is beyond the critical value
}

TEST(CrossSectionTail, TheEstimatedDegreesOfFreedomNeverFallBelowThree) {
    // A Cauchy-like cross-section of 300 values (t(1) quantiles): the estimate would be about 1; the floor holds it at
    // 3, so its critical value is the gross test's.
    std::vector<double> x;
    std::vector<int> band;
    for (int i = 0; i < 300; ++i) {
        const double q = StudentT::twoSidedQuantile((i + 0.5) / 300.0, 1.0);
        x.push_back(0.001 * (i % 2 == 0 ? q : -q));
        band.push_back(0);
    }
    const CrossSectionTail t = crossSectionTail(crossSectionStandardize(x, band, 4, 20), 0.01, 1e-4);
    ASSERT_TRUE(t.formed);
    EXPECT_FALSE(t.cold);
    EXPECT_DOUBLE_EQ(t.nu, kCrossSectionColdNu);
    EXPECT_NEAR(t.crit, 36.6, 0.1);
}

TEST(CrossSectionTail, ThePooledTailRestsOnTheLastEpochsAndOneHeavyEpochDoesNotMoveItFar) {
    // Nine light epochs (uniform-like values) and one heavy one (a t(1)-like tail): the pooled estimate stays near the
    // light one, the single-epoch estimate of the heavy epoch does not; the pool keeps at most its number of epochs.
    CrossSectionPool pool;
    std::vector<int> band(120, 0);
    auto light = [&]() {
        std::vector<double> x;
        for (int i = 0; i < 120; ++i) x.push_back(0.001 * ((i * 37) % 23 - 11));
        return crossSectionStandardize(x, band, 1, 0);
    };
    CrossSectionTail t;
    for (int e = 0; e < 9; ++e) t = crossSectionTailPooled(pool, light(), 0.05, 1e-4);
    const double c_light = t.crit;
    std::vector<double> xh;
    for (int i = 0; i < 120; ++i) {
        const double q = StudentT::twoSidedQuantile((i + 0.5) / 120.0, 1.0);
        xh.push_back(0.001 * (i % 2 == 0 ? q : -q));
    }
    const std::vector<double> vh = crossSectionStandardize(xh, band, 1, 0);
    const CrossSectionTail single = crossSectionTail(vh, 0.05, 1e-4);
    const CrossSectionTail pooled = crossSectionTailPooled(pool, vh, 0.05, 1e-4);
    EXPECT_GT(single.crit, 2.0 * c_light);
    EXPECT_LT(pooled.crit, single.crit);
    for (int e = 0; e < 20; ++e) crossSectionTailPooled(pool, light(), 0.05, 1e-4);
    EXPECT_EQ(pool.epochs.size(), kCrossSectionPoolEpochs);
}

TEST(CrossSectionTail, BelowOneHundredValuesTheTailIsFixedAtThreeAndBelowEightThereIsNoTest) {
    std::vector<double> x, x7;
    std::vector<int> band, band7;
    for (int i = 0; i < 50; ++i) {
        x.push_back(0.001 * std::sin(1.7 * i));
        band.push_back(0);
    }
    const CrossSectionTail t = crossSectionTail(crossSectionStandardize(x, band, 4, 20), 0.05, 1e-4);
    ASSERT_TRUE(t.formed);
    EXPECT_TRUE(t.cold);
    EXPECT_DOUBLE_EQ(t.nu, kCrossSectionColdNu);
    EXPECT_NEAR(t.crit, 36.6, 0.1);
    for (int i = 0; i < 7; ++i) {
        x7.push_back(0.001 * i);
        band7.push_back(0);
    }
    EXPECT_FALSE(crossSectionTail(crossSectionStandardize(x7, band7, 4, 20), 0.05, 1e-4).formed);
}
