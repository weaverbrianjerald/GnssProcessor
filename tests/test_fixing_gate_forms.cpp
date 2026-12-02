/**
 * @file test_fixing_gate_forms.cpp
 * @brief The user's fixing-gate forms in the scale of the quantity they test
 *        (filter/FixingGateForms.hpp): the normal quantile, the narrow-lane pair test, the
 *        wide-lane code admission, the receiver-class lookup, and the wide-lane decision with
 *        the form off (the fixed rule, as before) and on.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolver.hpp"
#include "filter/FixingGateForms.hpp"

#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {
constexpr double kInf = std::numeric_limits<double>::infinity();
}

TEST(FixingGateForms, TheNormalQuantileMatchesTheTable) {
    EXPECT_NEAR(normalUpperQuantile(0.025), 1.959964, 1e-6);
    EXPECT_NEAR(normalUpperQuantile(0.005), 2.575829, 1e-6);
    EXPECT_NEAR(normalUpperQuantile(0.001 / 20.0), 3.890592, 1e-6);
    EXPECT_DOUBLE_EQ(normalUpperQuantile(0.5), 0.0);
    EXPECT_DOUBLE_EQ(normalUpperQuantile(0.7), 0.0);
    EXPECT_EQ(normalUpperQuantile(0.0), kInf);
}

TEST(FixingGateForms, ThePairTestReadsEachFractionInItsOwnSigma) {
    // Two pairs, alpha 0.01 per call: z = quantile(0.01 / 4) = 2.807.
    const double z = normalUpperQuantile(0.01 / 4.0);
    // A 0.20 cycle fraction on a 0.05 cycle sigma at scale 2 is 2.0 sigmas: admitted,
    // although the fixed cap of 0.15 cycle would refuse it.
    PairSigmaTest t = testPairsBySigma({ 0.20, 0.01 }, { 0.05, 0.05 }, 2.0, 0.01);
    EXPECT_FALSE(t.refuse);
    EXPECT_NEAR(t.threshold, z, 1e-9);
    EXPECT_NEAR(t.max_stat, 2.0, 1e-12);
    EXPECT_EQ(t.worst, 0);
    // A 0.10 cycle fraction on a 0.01 cycle sigma at scale 2 is 5 sigmas: refused, although
    // the fixed cap would admit it.
    t = testPairsBySigma({ 0.01, -0.10 }, { 0.05, 0.01 }, 2.0, 0.01);
    EXPECT_TRUE(t.refuse);
    EXPECT_EQ(t.worst, 1);
    EXPECT_NEAR(t.max_stat, 5.0, 1e-12);
}

TEST(FixingGateForms, AThresholdGrowsWithTheNumberOfPairsInTheCall) {
    const PairSigmaTest two  = testPairsBySigma({ 0.0, 0.0 }, { 0.1, 0.1 }, 1.0, 0.01);
    const PairSigmaTest ten  = testPairsBySigma(std::vector<double>(10, 0.0), std::vector<double>(10, 0.1), 1.0, 0.01);
    EXPECT_LT(two.threshold, ten.threshold);
    EXPECT_NEAR(ten.threshold, normalUpperQuantile(0.01 / 20.0), 1e-9);
}

TEST(FixingGateForms, APairWithoutAScaleIsNotTestedAndIsCounted) {
    const PairSigmaTest t = testPairsBySigma({ 0.4, 0.01 }, { 0.0, 0.05 }, 1.0, 0.01);
    EXPECT_EQ(t.no_scale, 1);
    EXPECT_EQ(t.worst, 1);
    EXPECT_FALSE(t.refuse);
    const PairSigmaTest none = testPairsBySigma({ 0.4 }, { std::nan("") }, 1.0, 0.01);
    EXPECT_EQ(none.no_scale, 1);
    EXPECT_EQ(none.worst, -1);
    EXPECT_FALSE(none.refuse);
}

TEST(FixingGateForms, TheWideLaneFormAdmitsOnlyWhenItExcludesTheNeighbour) {
    const double z = normalUpperQuantile(0.005);   // alpha 0.01 per row: 2.576
    // |d| = 0.30, sigma 0.05, scale 1.5: reach 0.193; W0 at 4 reach-units: refused.
    EXPECT_FALSE(wlCodeAdmitsBySigma(3.30, 0.05, 1.5, 0.01));
    // |d| = 0.30, sigma 0.10, scale 1.5: reach 0.386 >= 0.30, and the neighbour at 0.70 >= 0.386:
    // admitted, although the fixed rule (0.30 + 0.30 > 0.40) refuses it.
    EXPECT_TRUE(wlCodeAdmitsBySigma(3.30, 0.10, 1.5, 0.01));
    EXPECT_GT(0.30 + 3.0 * 0.10, 0.40);
    // |d| = 0.45, sigma 0.10, scale 2.5: reach 0.644 covers W0, but the neighbour at 0.55 is
    // within reach too: refused.
    EXPECT_FALSE(wlCodeAdmitsBySigma(3.45, 0.10, 2.5, 0.01));
    EXPECT_GT(2.5 * 0.10 * z, 0.55);
    // At scale 2 the reach is 0.515: W0 covered, the neighbour (0.55) outside: admitted.
    EXPECT_TRUE(wlCodeAdmitsBySigma(3.45, 0.10, 2.0, 0.01));
    // No scale, no admission.
    EXPECT_FALSE(wlCodeAdmitsBySigma(3.0, 0.0, 1.0, 0.01));
    EXPECT_FALSE(wlCodeAdmitsBySigma(std::nan(""), 0.1, 1.0, 0.01));
}

TEST(FixingGateForms, TheReceiverClassIsTheFirstWordOfTheTypeInUpperCase) {
    EXPECT_EQ(receiverClassWord("JAVAD TRE_3 DELTA"), "JAVAD");
    EXPECT_EQ(receiverClassWord("  sept POLARX5"), "SEPT");
    EXPECT_EQ(receiverClassWord(""), "");
    const std::map<std::string, double> table{ { "JAVAD", 2.08 }, { "sept", 1.39 }, { "LEICA", 0.6 },
                                               { "BAD", -1.0 } };
    EXPECT_DOUBLE_EQ(receiverClassScale(table, "JAVAD TR_2S"), 2.08);
    EXPECT_DOUBLE_EQ(receiverClassScale(table, "SEPT POLARX5TR"), 1.39);
    EXPECT_DOUBLE_EQ(receiverClassScale(table, "LEICA GR10"), 1.0);       // max(0.6, 1)
    EXPECT_DOUBLE_EQ(receiverClassScale(table, "TRIMBLE ALLOY"), 0.0);    // no entry
    EXPECT_DOUBLE_EQ(receiverClassScale(table, "BAD RX"), 0.0);           // not a positive scale
    EXPECT_DOUBLE_EQ(receiverClassScale(table, ""), 0.0);
}

TEST(FixingGateForms, TheWideLaneDecisionKeepsTheFixedRuleWhenTheFormIsOff) {
    // d = 0.30, sigma 0.10: the fixed rule refuses (0.60 > 0.40); with no decisive phase the
    // decision is Undecided, as it always was; the fixed verdict is reported.
    const WlBranchDecision off = decideWlBranch(3.30, 0.10, 0.4, 0.4, 0.05, 0.47, 0.40);
    EXPECT_FALSE(off.code_admits);
    EXPECT_FALSE(off.cap_admits);
    EXPECT_EQ(off.reason, WlBranchReason::Undecided);
    // The same pair with the form on at scale 1.5: the code admits W0.
    const WlBranchDecision on = decideWlBranch(3.30, 0.10, 0.4, 0.4, 0.05, 0.47, 0.40,
                                               WlCodeForm{ true, 1.5, 0.01 });
    EXPECT_TRUE(on.code_admits);
    EXPECT_FALSE(on.cap_admits);
    EXPECT_EQ(on.reason, WlBranchReason::Code);
    EXPECT_EQ(on.integer, WlBranchChoice::W0);
}
