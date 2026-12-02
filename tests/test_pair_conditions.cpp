/**
 * @file test_pair_conditions.cpp
 * @brief The pair form's conditions across epochs and across pairs (filter/FixingGateForms.hpp):
 *        Student's quantile against its table; the settle condition (a settled float passes, a
 *        moving one waits, an arc without a run waits, a held arc is not tested); the
 *        common-fraction condition (a common part refuses, scattered fractions pass, fewer than
 *        three new arcs are not tested).
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"

#include <vector>

using namespace GnssProcessor;

TEST(PairConditions, StudentsQuantileMatchesItsTable) {
    EXPECT_NEAR(studentUpperQuantile(0.005, 1), 63.657, 1e-2);
    EXPECT_NEAR(studentUpperQuantile(0.005, 4), 4.604, 1e-3);
    EXPECT_NEAR(studentUpperQuantile(0.025, 10), 2.228, 1e-3);
    EXPECT_NEAR(studentUpperQuantile(0.005, 1000), 2.581, 2e-3);
    EXPECT_DOUBLE_EQ(studentUpperQuantile(0.5, 3), 0.0);
}

TEST(PairConditions, ASettledFloatPassesTheSettleCondition) {
    // Variance fell from 0.08^2 to 0.05^2: the float may move about 0.06 cycle at one sigma.
    const PairSettleTest t = testPairsSettled({ 10.02, 20.01 }, { 0.0025, 0.0025 }, { 10.00, 20.03 },
                                              { 0.0064, 0.0064 }, { true, true }, 0.01);
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.measured, 2);
    EXPECT_EQ(t.unmeasured, 0);
    EXPECT_LT(t.max_stat, t.threshold);
}

TEST(PairConditions, AMovingFloatWaits) {
    // SCRZ day 145, 05:33:30: the float moved 0.06 cycle while its variance barely fell.
    const PairSettleTest t = testPairsSettled({ 10.20 }, { 0.069 * 0.069 }, { 10.26 }, { 0.0708 * 0.0708 },
                                              { true }, 0.01);
    EXPECT_TRUE(t.refuse);
    EXPECT_GT(t.max_stat, t.threshold);
    EXPECT_EQ(t.worst, 0);
}

TEST(PairConditions, AnArcWithoutARunWaits) {
    // BAKE day 147, 03:58:00: the call in the epoch a hold was released, no earlier call of the run.
    const PairSettleTest t = testPairsSettled({ 10.18, 20.18 }, { 0.0107, 0.0107 }, { 0.0, 0.0 }, { 0.0, 0.0 },
                                              { false, false }, 0.01);
    EXPECT_TRUE(t.refuse);
    EXPECT_EQ(t.unmeasured, 2);
    EXPECT_EQ(t.measured, 0);
}

TEST(PairConditions, AHeldArcIsNotTestedBySettle) {
    // A held pair (formal sigma under kPairNewArcSigmaCyc) has no run and is not a new arc.
    const PairSettleTest t = testPairsSettled({ 5.0 }, { 1e-6 }, { 0.0 }, { 0.0 }, { false }, 0.01);
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.measured + t.unmeasured, 0);
}

TEST(PairConditions, ACommonFractionIsAPivotEvent) {
    // BAKE day 147, 03:58:00: five fractions of 0.176 to 0.179, one sign.
    const PairCommonTest t = testPairsCommonFraction({ 0.176, 0.179, 0.176, 0.178, 0.178 },
                                                     { 0.10, 0.10, 0.10, 0.10, 0.10 }, 0.01);
    EXPECT_EQ(t.n, 5);
    EXPECT_TRUE(t.refuse);
    EXPECT_GT(t.stat, t.threshold);
}

TEST(PairConditions, ScatteredFractionsPassTheCommonCondition) {
    const PairCommonTest t = testPairsCommonFraction({ 0.05, -0.08, 0.02, -0.03, 0.06 },
                                                     { 0.10, 0.10, 0.10, 0.10, 0.10 }, 0.01);
    EXPECT_FALSE(t.refuse);
    EXPECT_LT(t.stat, t.threshold);
}

TEST(PairConditions, ASmallCallNeedsEachArcsOdds) {
    // SCRZ day 145, 04:44:30: two new arcs, 0.302 at 0.124 and 0.259 at 0.151 cycle: log-odds 12.9 and 10.6.
    const PairSmallCallTest t = testPairsSmallCallOdds({ 0.302, 0.259 }, { 0.124, 0.151 });
    EXPECT_TRUE(t.applies);
    EXPECT_TRUE(t.refuse);
    EXPECT_NEAR(t.min_log_odds, 10.57, 0.05);
    // A well-determined lone arc passes.
    const PairSmallCallTest u = testPairsSmallCallOdds({ 0.05 }, { 0.06 });
    EXPECT_TRUE(u.applies);
    EXPECT_FALSE(u.refuse);
}

TEST(PairConditions, TheSmallCallRuleLeavesLargerCallsToTheCommonTest) {
    // Five new arcs at a large sigma (the simulator's first hold at 04:14): not a small call.
    const PairSmallCallTest t = testPairsSmallCallOdds({ -0.188, -0.263, -0.009, -0.311, -0.436 },
                                                       { 0.189, 0.159, 0.097, 0.156, 0.262 });
    EXPECT_FALSE(t.applies);
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.n, 5);
}

TEST(PairConditions, TheRatioReadAsOddsHasALevelTheRatioLacks) {
    // Ratio 15 with small norms: s1 = 1, s2 = 15 gives log-odds 7, under ln 1e6 (13.8): refused as odds.
    EXPECT_NEAR(searchLogOdds(1.0, 15.0), 7.0, 1e-12);
    EXPECT_LT(searchLogOdds(1.0, 15.0), kPairSmallCallMinLogOdds);
    // Ratio 3 with large norms: s1 = 20, s2 = 60 gives log-odds 20: admitted as odds, refused by a ratio of 5.
    EXPECT_GT(searchLogOdds(20.0, 60.0), kPairSmallCallMinLogOdds);
    EXPECT_LT(60.0 / 20.0, 5.0);
    EXPECT_EQ(searchLogOdds(std::numeric_limits<double>::infinity(), 1.0), -std::numeric_limits<double>::infinity());
}

TEST(PairConditions, FewerThanThreeNewArcsAreNotTestedForACommonPart) {
    // Two new arcs and two held ones: no test.
    const PairCommonTest t = testPairsCommonFraction({ 0.2, 0.2, 0.0, 0.0 }, { 0.07, 0.07, 0.001, 0.001 }, 0.01);
    EXPECT_EQ(t.n, 2);
    EXPECT_FALSE(t.refuse);
}
