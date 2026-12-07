/**
 * @file test_common_fraction_scope.cpp
 * @brief The three scopes of the pair form's common-fraction condition (filter/FixingGateForms.hpp: testCommonFraction;
 *        key estimation.ambiguity_resolution.nl_pair_common_scope).
 *
 * The probabilities first (Student's tail, Fisher's rule).  Then the function: the group scope is the condition per pivot
 * group, the call scope the test over the whole call, a one-group call is the same in all three, and the Fisher scope
 * adds up two groups that each come close.  The case is the simulator start s31 (a two-system user, 03:23:30): seven
 * integers, four of them wrong, every fraction near -1.25 cycle, which each group alone lets through.  Last the resolver, driven
 * through resolveWlConstrained, with its log line and run-end counters.
 *
 * Suite names @c CommonFractionScopes and @c CommonFractionScopesResolver are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "support/ArPairScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kAlpha = kPairConditionAlpha;

const PairPivot kGps{ "G03", "L1C", "L2W" };
const PairPivot kGal{ "E21", "L1C", "L5Q" };

/// A call of narrow-lane pairs.
struct Call {
    std::vector<double>    frac, sigma;
    std::vector<PairPivot> pivot;

    Call& add(const PairPivot& p, const std::vector<double>& f, double s = 0.10) {
        for (const double v : f) {
            frac.push_back(v);
            sigma.push_back(s);
            pivot.push_back(p);
        }
        return *this;
    }
    std::vector<PairGroup> groups() const { return groupPairsByPivot(frac, sigma, pivot); }
    GroupsCommonTest test(CommonFractionScope s) const { return testCommonFraction(s, groups(), kAlpha); }
};

/// The fractions of s31's wrong call [cycles]: three Galileo pairs and four GPS ones.
const std::vector<double> kS31Gal{ -1.5258, -1.1745, -1.1089 };
const std::vector<double> kS31Gps{ -0.8431, -1.1341, -1.2782, -1.7167 };

/// @p f times @p by.
std::vector<double> scaled(std::vector<double> f, double by) {
    for (double& v : f) v *= by;
    return f;
}

/// Bit equality of two readings of one set of arcs.
void expectSame(const PairCommonTest& a, const PairCommonTest& b) {
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.stat, b.stat);
    EXPECT_EQ(a.threshold, b.threshold);
    EXPECT_EQ(a.n, b.n);
}

/// Bit equality of two call verdicts.
void expectSame(const GroupsCommonTest& a, const GroupsCommonTest& b) {
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.tested, b.tested);
    EXPECT_EQ(a.refused, b.refused);
    expectSame(a.worst, b.worst);
    ASSERT_EQ(a.by_group.size(), b.by_group.size());
    for (std::size_t g = 0; g < a.by_group.size(); ++g) expectSame(a.by_group[g], b.by_group[g]);
}

/// Calls of random fractions: @p n_gps and @p n_gal arcs, GPS and Galileo pairs in turn, one held pair at the end.
std::vector<Call> randomCalls(int n_gps, int n_gal, int calls, double offset = 0.0) {
    std::mt19937_64 rng(20261206);
    std::normal_distribution<double> noise(offset, 0.08);
    std::vector<Call> out;
    for (int i = 0; i < calls; ++i) {
        Call c;
        for (int k = 0; k < std::max(n_gps, n_gal); ++k) {
            if (k < n_gps) c.add(kGps, { noise(rng) });
            if (k < n_gal) c.add(kGal, { noise(rng) });
        }
        c.add(kGal, { 0.001 }, 0.004);
        out.push_back(c);
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// The probabilities
// ---------------------------------------------------------------------------

TEST(CommonFractionScopes, StudentsTailIsWhatTheQuantileInverts) {
    for (const int nu : { 2, 3, 6, 30 })
        for (const double p : { 0.4, 0.05, 0.005, 1e-5 })
            EXPECT_NEAR(studentUpperTail(studentUpperQuantile(p, nu), nu) / p, 1.0, 1e-7) << nu << " " << p;
    EXPECT_DOUBLE_EQ(studentUpperTail(0.0, 5), 0.5);
    EXPECT_EQ(studentUpperTail(std::numeric_limits<double>::infinity(), 5), 0.0);
    EXPECT_NEAR(studentUpperTail(9.81, 2), 0.5 * (1.0 - 9.81 / std::sqrt(9.81 * 9.81 + 2.0)), 1e-13);   // closed form
}

TEST(CommonFractionScopes, FishersRule) {
    EXPECT_EQ(fisherCombinedProbability({}), 1.0);
    EXPECT_NEAR(fisherCombinedProbability({ 0.03 }), 0.03, 1e-15);
    EXPECT_NEAR(fisherCombinedProbability({ 0.03, 0.2 }), 0.006 * (1.0 - std::log(0.006)), 1e-15);   // u (1 - ln u)
    const double u = 0.5 * 0.1 * 0.02, l = -std::log(u);
    EXPECT_NEAR(fisherCombinedProbability({ 0.5, 0.1, 0.02 }), u * (1.0 + l + 0.5 * l * l), 1e-15);
    EXPECT_EQ(fisherCombinedProbability({ 0.5, 0.0 }), 0.0);
    EXPECT_EQ(fisherCombinedProbability({ 1.0, 1.0 }), 1.0);
}

// ---------------------------------------------------------------------------
// The scopes
// ---------------------------------------------------------------------------

TEST(CommonFractionScopes, TheGroupScopeIsTheConditionPerPivotGroup) {
    for (const int n : { 2, 3, 6 })
        for (const Call& c : randomCalls(4, n, 20, 0.10)) {
            const GroupsCommonTest t = c.test(CommonFractionScope::Group);
            expectSame(t, testGroupsCommonFraction(c.groups(), kAlpha));
            EXPECT_EQ(t.joint_p, 1.0);
        }
}

TEST(CommonFractionScopes, TheCallScopeIsTheTestOverTheWholeCallBitForBit) {
    int refused = 0, differs = 0;
    for (const int n : { 1, 3, 6 })
        for (const Call& c : randomCalls(4, n, 20, 0.10)) {
            const GroupsCommonTest t = c.test(CommonFractionScope::Call);
            const PairCommonTest   p = testPairsCommonFraction(c.frac, c.sigma, kAlpha);
            expectSame(t.worst, p);
            EXPECT_EQ(t.refuse, p.refuse);
            EXPECT_EQ(t.tested, 1);
            EXPECT_EQ(t.by_group.size(), 2u);   // the groups' own readings stay in the log lines
            refused += t.refuse ? 1 : 0;
            differs += t.refuse != c.test(CommonFractionScope::Group).refuse ? 1 : 0;
        }
    EXPECT_GT(refused, 0);
    EXPECT_GT(differs, 0);
}

TEST(CommonFractionScopes, AOneGroupCallIsTheSameInEveryScope) {
    for (int n = 1; n <= 6; ++n)
        for (const double offset : { 0.0, 0.3 }) {
            std::vector<double> f;
            for (int k = 0; k < n; ++k) f.push_back(offset + 0.03 * k * (k % 2 == 0 ? 1.0 : -1.0));
            Call c;
            c.add(kGps, f).add(kGps, { 0.001 }, 0.004);
            for (const CommonFractionScope scope : kCommonFractionScopes) {
                SCOPED_TRACE(commonFractionScopeName(scope));
                expectSame(c.test(scope), c.test(CommonFractionScope::Group));
                expectSame(c.test(scope).worst, testPairsCommonFraction(c.frac, c.sigma, kAlpha));
            }
        }
}

TEST(CommonFractionScopes, AnEmptyCallIsNotRefused) {
    for (const CommonFractionScope scope : kCommonFractionScopes) {
        EXPECT_FALSE(Call{}.test(scope).refuse);
        EXPECT_EQ(Call{}.test(scope).tested, 0);
    }
}

TEST(CommonFractionScopes, TheWrongCallThatEachGroupAloneLetsThrough) {
    Call c;
    c.add(kGal, kS31Gal).add(kGps, kS31Gps);
    const GroupsCommonTest group = c.test(CommonFractionScope::Group);
    EXPECT_FALSE(group.refuse);
    ASSERT_EQ(group.by_group.size(), 2u);
    EXPECT_NEAR(group.by_group[0].stat, 9.811, 2e-3);         // as the run logged it
    EXPECT_NEAR(group.by_group[0].threshold, 14.089, 1e-3);
    EXPECT_NEAR(group.by_group[1].stat, 6.830, 2e-3);
    EXPECT_NEAR(group.by_group[1].threshold, 7.453, 1e-3);

    const GroupsCommonTest call = c.test(CommonFractionScope::Call);
    EXPECT_TRUE(call.refuse);
    EXPECT_GT(call.worst.stat, 3.0 * call.worst.threshold);   // 11.5 against 3.71

    const GroupsCommonTest fisher = c.test(CommonFractionScope::Fisher);
    EXPECT_TRUE(fisher.refuse);
    EXPECT_EQ(fisher.refused, 0);                             // no group by itself
    EXPECT_NEAR(fisher.joint_p, 7.0e-4, 0.2e-4);
    EXPECT_DOUBLE_EQ(fisher.joint_level, 0.005);
}

TEST(CommonFractionScopes, FisherAddsUpGroupsShiftedApartWhichTheCallScopeCancels) {
    Call c;
    c.add(kGal, kS31Gal).add(kGps, scaled(kS31Gps, -1.0));
    EXPECT_FALSE(c.test(CommonFractionScope::Group).refuse);
    EXPECT_FALSE(c.test(CommonFractionScope::Call).refuse);
    EXPECT_TRUE(c.test(CommonFractionScope::Fisher).refuse);
}

TEST(CommonFractionScopes, ACleanGroupDoesNotExcuseAShiftedOneInTheFisherScope) {
    // The group part alone carries it: over the two groups the joint probability is above its level.
    Call c;
    c.add(kGps, { 0.1500, 0.1800, 0.2100 }).add(kGal, { 0.06, -0.05, 0.02, -0.07, 0.04, -0.01 });
    const GroupsCommonTest t = c.test(CommonFractionScope::Fisher);
    ASSERT_EQ(t.by_group.size(), 2u);
    EXPECT_FALSE(t.by_group[0].refuse);          // t 10.4 against 14.1 in a pair of groups
    EXPECT_FALSE(t.refuse);
    EXPECT_GT(t.joint_p, t.joint_level);
    Call d;
    d.add(kGps, { 0.1600, 0.1800, 0.2000 }).add(kGal, { 0.06, -0.05, 0.02, -0.07, 0.04, -0.01 });
    const GroupsCommonTest s = d.test(CommonFractionScope::Fisher);
    EXPECT_TRUE(s.refuse);
    EXPECT_EQ(s.refused, 1);                     // t 15.6
    EXPECT_GT(s.joint_p, s.joint_level);
    EXPECT_FALSE(d.test(CommonFractionScope::Call).refuse);
}

TEST(CommonFractionScopes, AGroupTooSmallForTheTestTakesNoPartInFishersRule) {
    Call c;
    c.add(kGps, kS31Gps).add(kGal, { -1.2, -1.3 });
    const GroupsCommonTest t = c.test(CommonFractionScope::Fisher);
    EXPECT_EQ(t.tested, 1);
    EXPECT_EQ(t.joint_p, 1.0);
    EXPECT_EQ(t.joint_level, 0.0);
    expectSame(t, c.test(CommonFractionScope::Group));
}

TEST(CommonFractionScopes, TheLevelOfTheFisherScopeOnTwoIndependentGroups) {
    // 0.0113 of the calls in which nothing is wrong: 45 of 4,000, sd 6.7; some of them by the joint part alone.
    int refused = 0, joint_alone = 0;
    for (const Call& c : randomCalls(4, 6, 4000)) {
        const GroupsCommonTest t = c.test(CommonFractionScope::Fisher);
        refused += t.refuse ? 1 : 0;
        joint_alone += t.refuse && t.refused == 0 ? 1 : 0;
    }
    EXPECT_GE(refused, 22);
    EXPECT_LE(refused, 72);
    EXPECT_GT(joint_alone, 0);
    EXPECT_LT(joint_alone, refused / 2);
}

// ---------------------------------------------------------------------------
// Through the resolver
// ---------------------------------------------------------------------------

namespace {

using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::resolve;

/// s31's call at a sixth of its size: the same statistics, at fractions the pair test admits.
gnss_test::ArScene s31Scene() {
    return gnss_test::joined(gnss_test::constellation(System::GPS, scaled(kS31Gps, 1.0 / 6.0)),
                             gnss_test::constellation(System::Galileo, scaled(kS31Gal, 1.0 / 6.0)));
}

AmbiguityResolverConfig scopeConfig(CommonFractionScope scope) {
    AmbiguityResolverConfig c = gnss_test::pairFormConfig();
    c.nl_pair_common_scope   = scope;
    return c;
}

/// The counts over the calls of more than one group, as the run-end line gives them for s31Scene.
const char* const kCounts = "(over the calls of more than one pivot group: group 1 calls tested, 0 refused; call 1 calls "
                            "tested, 1 refused; fisher 1 calls tested, 1 refused; the scope in force admits 0 calls that "
                            "group refuses and refuses ";

} // namespace

TEST(CommonFractionScopesResolver, TheDefaultFixesTheCallAndTellsWhatTheOthersWouldSay) {
    ASSERT_EQ(AmbiguityResolverConfig{}.nl_pair_common_scope, CommonFractionScope::Group);
    ArStageRig rig(gnss_test::pairFormConfig());
    const AmbiguityResolution r = resolve(rig, s31Scene());
    const std::string log = rig.logText();
    EXPECT_TRUE(r.success) << log;
    EXPECT_EQ(r.num_fixed, 7);
    EXPECT_TRUE(contains(log, "scope=group groups=2 group_refuses=0 call_n=7 call_t=11.")) << log;
    EXPECT_TRUE(contains(log, "call_refuses=1 joint_p=6.98")) << log;
    EXPECT_TRUE(contains(log, "joint_level=0.0050 fisher_refuses=1")) << log;
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "; common-fraction scope in force: group " + std::string(kCounts) + "0 that group admits)"))
        << line;
}

TEST(CommonFractionScopesResolver, TheCallAndFisherScopesRefuseIt) {
    for (const CommonFractionScope scope : { CommonFractionScope::Call, CommonFractionScope::Fisher }) {
        SCOPED_TRACE(commonFractionScopeName(scope));
        ArStageRig rig(scopeConfig(scope));
        const AmbiguityResolution r = resolve(rig, s31Scene());
        EXPECT_FALSE(r.success);
        EXPECT_EQ(r.ending, ArEnding::PairFrac);
        EXPECT_TRUE(contains(rig.logText(), "PAIRREFUSED"));
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "common fraction on (1 calls tested, 1 refused")) << line;
        EXPECT_TRUE(contains(line, "; common-fraction scope in force: " + std::string(commonFractionScopeName(scope)) + " "
                                       + kCounts + "1 that group admits)")) << line;
    }
}

TEST(CommonFractionScopesResolver, AOneSystemCallIsTheSameInEveryScopeAndNamesNoScope) {
    std::string first_line;
    for (const CommonFractionScope scope : kCommonFractionScopes) {
        SCOPED_TRACE(commonFractionScopeName(scope));
        ArStageRig rig(scopeConfig(scope));
        const AmbiguityResolution r =
            resolve(rig, gnss_test::constellation(System::GPS, { 0.20, 0.21, 0.22, 0.19 }));
        EXPECT_FALSE(r.success);
        EXPECT_EQ(r.ending, ArEnding::PairFrac);
        EXPECT_FALSE(contains(rig.logText(), "PAIRCOMMON"));
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "common fraction on (1 calls tested, 1 refused")) << line;
        EXPECT_FALSE(contains(line, "scope")) << line;
        if (first_line.empty()) first_line = line;
        EXPECT_EQ(line, first_line);
    }
}

TEST(CommonFractionScopesResolver, TheScopeWithoutTheConditionIsInert) {
    for (const CommonFractionScope scope : kCommonFractionScopes) {
        SCOPED_TRACE(commonFractionScopeName(scope));
        AmbiguityResolverConfig c = scopeConfig(scope);
        c.nl_pair_common_test    = false;
        ArStageRig rig(c);
        EXPECT_TRUE(resolve(rig, s31Scene()).success) << rig.logText();
        EXPECT_FALSE(contains(rig.logText(), "PAIRCOMMON"));
    }
}
