/**
 * @file test_small_call_scope.cpp
 * @brief The three scopes of the pair form's small-call rule (filter/FixingGateForms.hpp: testSmallCallOdds;
 *        key estimation.ambiguity_resolution.nl_pair_small_call_scope).
 *
 * The function first: the group scope is the rule per pivot group, the call scope the pooled rule, a one-group call is
 * the same in all three, and the conditional scope reads a small group given the integers of the other groups' new arcs:
 * it admits a right integer that the group scope refuses, refuses a fraction near the half cycle, and does not take one
 * arc of a small group as known for the other.  Its odds do not ask whether the fraction fits its sigma; the bound that
 * does (nl_pair_small_call_given_max_sigma) is read in that scope only.  Then the resolver, driven through resolveWlConstrained on a GPS and
 * Galileo state with one error common to both, with the lines of a refused call and the run-end counters.
 *
 * Suite names @c SmallCallScopes and @c SmallCallScopesResolver are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "support/ArPairScene.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const PairPivot kGps{ "G12", "L1C", "L2W" };
const PairPivot kGal{ "E05", "L1C", "L5Q" };

/// A call with the covariance the search ran on.
struct Call {
    std::vector<double>    frac, sigma;
    std::vector<PairPivot> pivot;
    Eigen::MatrixXd        Q;

    Call& add(const PairPivot& p, double f, double s = 0.10) {
        frac.push_back(f);
        sigma.push_back(s);
        pivot.push_back(p);
        return *this;
    }
    std::vector<PairGroup> groups() const { return groupPairsByPivot(frac, sigma, pivot); }
    GroupsSmallCallTest rule(SmallCallScope s, double given_max_sigma = 0.0) const {
        return testSmallCallOdds(s, groups(), Q, given_max_sigma);
    }
    /// The sigmas from Q's diagonal.
    Call& sigmasFromQ() {
        for (std::size_t k = 0; k < sigma.size(); ++k)
            sigma[k] = std::sqrt(Q(static_cast<Eigen::Index>(k), static_cast<Eigen::Index>(k)));
        return *this;
    }
};

/// What each arc keeps to itself [cycles].
constexpr double kOwnNoise = 0.025;
/// The GPS arc's share of the common error [cycles]: with kOwnNoise its sigma is 0.49.
const double kGpsShare = std::sqrt(0.49 * 0.49 - kOwnNoise * kOwnNoise);
/// The common error's value in the floats, in its sigmas: it puts the GPS float 0.3 cycle off its integer.
const double kCommon = 0.3 / kGpsShare;
constexpr std::size_t kGpsPlace = 3;

/// One GPS arc among six Galileo arcs, all moved by one common error (the geometry); @p own more on the GPS arc.
Call geometryCall(double own, double noise = kOwnNoise) {
    const std::vector<double> share{ 0.3, -0.3, 0.3, kGpsShare, -0.3, 0.3, -0.3 };
    Call c;
    for (std::size_t k = 0; k < share.size(); ++k)
        c.add(k == kGpsPlace ? kGps : kGal, share[k] * kCommon + (k == kGpsPlace ? own : 0.0));
    const Eigen::Map<const Eigen::VectorXd> b(share.data(), static_cast<Eigen::Index>(share.size()));
    c.Q = b * b.transpose() + noise * noise * Eigen::MatrixXd::Identity(b.size(), b.size());
    return c.sigmasFromQ();
}

/// Bit equality of two small-call outcomes.
void expectSame(const PairSmallCallTest& a, const PairSmallCallTest& b) {
    EXPECT_EQ(a.applies, b.applies);
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.n, b.n);
    EXPECT_EQ(a.min_log_odds, b.min_log_odds);
}

/// Bit equality of two call verdicts.
void expectSame(const GroupsSmallCallTest& a, const GroupsSmallCallTest& b) {
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.tested, b.tested);
    EXPECT_EQ(a.refused, b.refused);
    expectSame(a.worst, b.worst);
}

/// Calls of two pivot groups with every count of new arcs up to four on each side.
std::vector<Call> twoGroupCalls() {
    std::vector<Call> out;
    for (int ng = 1; ng <= 4; ++ng)
        for (int ne = 1; ne <= 4; ++ne)
            for (const double s : { 0.06, 0.124 }) {
                Call c;
                for (int k = 0; k < ng; ++k) c.add(kGps, 0.30 - 0.11 * k, s);
                for (int k = 0; k < ne; ++k) c.add(kGal, -0.25 + 0.13 * k, s + 0.01 * k);
                c.add(kGal, 0.001, 0.004);   // one held arc
                out.push_back(c);
            }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// The group and call scopes
// ---------------------------------------------------------------------------

TEST(SmallCallScopes, TheGroupScopeIsTheRulePerPivotGroup) {
    for (const Call& c : twoGroupCalls()) {
        const GroupsSmallCallTest a = c.rule(SmallCallScope::Group), b = testGroupsSmallCallOdds(c.groups());
        expectSame(a, b);
        ASSERT_EQ(a.by_group.size(), b.by_group.size());
        for (std::size_t g = 0; g < a.by_group.size(); ++g) expectSame(a.by_group[g], b.by_group[g]);
        EXPECT_TRUE(a.given.empty());
    }
}

TEST(SmallCallScopes, TheCallScopeIsThePooledRuleOnATwoGroupCall) {
    int refused = 0, untested = 0;
    for (const Call& c : twoGroupCalls()) {
        const GroupsSmallCallTest t = c.rule(SmallCallScope::Call);
        const PairSmallCallTest   p = testPairsSmallCallOdds(c.frac, c.sigma);   // the verdict before the groups
        expectSame(t.worst, p);
        EXPECT_EQ(t.refuse, p.refuse);
        EXPECT_EQ(t.tested, p.applies ? 1 : 0);
        refused += t.refuse ? 1 : 0;
        untested += t.tested == 0 ? 1 : 0;
    }
    EXPECT_GT(refused, 0);
    EXPECT_GT(untested, 0);
}

TEST(SmallCallScopes, AOneGroupCallIsTheSameInEveryScope) {
    for (int n = 1; n <= 4; ++n)
        for (const double s : { 0.004, 0.06, 0.124 }) {
            Call c;
            for (int k = 0; k < n; ++k) c.add(kGps, 0.30 - 0.11 * k, s);
            c.Q = Eigen::MatrixXd::Constant(n, n, 0.9 * s * s);
            c.Q.diagonal().setConstant(s * s);
            const PairSmallCallTest p = testPairsSmallCallOdds(c.frac, c.sigma);
            for (const SmallCallScope scope : kSmallCallScopes) {
                SCOPED_TRACE(smallCallScopeName(scope));
                const GroupsSmallCallTest t = c.rule(scope);
                expectSame(t.worst, p);
                EXPECT_EQ(t.refuse, p.refuse);
                EXPECT_EQ(t.tested, p.applies ? 1 : 0);
                EXPECT_TRUE(t.given.empty());
            }
        }
}

TEST(SmallCallScopes, AnEmptyCallIsNotRefused) {
    for (const SmallCallScope scope : kSmallCallScopes) {
        EXPECT_FALSE(Call{}.rule(scope).refuse);
        EXPECT_EQ(Call{}.rule(scope).tested, 0);
    }
}

// ---------------------------------------------------------------------------
// The conditional scope
// ---------------------------------------------------------------------------

TEST(SmallCallScopes, TheConditionalScopeAdmitsARightArcThatItsOwnSigmaRefuses) {
    const Call c = geometryCall(0.0);
    ASSERT_NEAR(c.frac[kGpsPlace], 0.30, 1e-12);
    ASSERT_NEAR(c.sigma[kGpsPlace], 0.49, 1e-12);
    EXPECT_TRUE(c.rule(SmallCallScope::Group).refuse);    // log-odds 0.8
    EXPECT_FALSE(c.rule(SmallCallScope::Call).refuse);    // seven new arcs
    const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.tested, 1);
    ASSERT_EQ(t.given.size(), 1u);
    EXPECT_EQ(t.given[0].place, kGpsPlace);
    EXPECT_NEAR(t.given[0].sigma, 0.030, 5e-4);
    EXPECT_NEAR(t.given[0].frac, 0.0, 1e-3);
    EXPECT_NEAR(t.worst.min_log_odds, t.given[0].log_odds, 1e-9);
}

TEST(SmallCallScopes, TheConditionalScopeRefusesAFractionNearTheHalfCycle) {
    const GroupsSmallCallTest near_half = geometryCall(0.49).rule(SmallCallScope::Conditional);
    ASSERT_EQ(near_half.given.size(), 1u);
    EXPECT_NEAR(near_half.given[0].frac, 0.49, 1e-3);
    EXPECT_TRUE(near_half.refuse);
    EXPECT_EQ(near_half.refused, 1);
    // Beyond it the arc's nearest integer is another one.
    EXPECT_TRUE(geometryCall(0.60).rule(SmallCallScope::Conditional).refuse);
    EXPECT_FALSE(geometryCall(0.40).rule(SmallCallScope::Conditional).refuse);
}

TEST(SmallCallScopes, AnArcKnownFarBetterThanAHeldOneIsStillRead) {
    // A conditional sigma under 0.01 cycle does not make the arc a held one: what is new is told by its own sigma.
    const GroupsSmallCallTest t = geometryCall(0.60, 0.004).rule(SmallCallScope::Conditional);
    ASSERT_EQ(t.given.size(), 1u);
    EXPECT_LT(t.given[0].sigma, kPairNewArcSigmaCyc);
    EXPECT_EQ(t.tested, 1);
    EXPECT_TRUE(t.refuse);
}

TEST(SmallCallScopes, TheConditionalNumbersAreThoseOfTheInverseForALoneArc) {
    // One arc in the small group: sigma^2 = 1 / W_kk and f = sum_j W_kj f_j / W_kk, W the inverse of the new arcs' Q.
    const Call c = geometryCall(0.21);
    const Eigen::MatrixXd W = c.Q.inverse();
    const Eigen::Map<const Eigen::VectorXd> f(c.frac.data(), static_cast<Eigen::Index>(c.frac.size()));
    const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
    ASSERT_EQ(t.given.size(), 1u);
    const auto k = static_cast<Eigen::Index>(kGpsPlace);
    EXPECT_NEAR(t.given[0].sigma, std::sqrt(1.0 / W(k, k)), 1e-9);
    EXPECT_NEAR(t.given[0].frac, W.row(k).dot(f) / W(k, k), 1e-9);
}

TEST(SmallCallScopes, OneArcOfASmallGroupIsNotTakenAsKnownForTheOther) {
    // Two GPS arcs, both 0.3 cycle off by their reference satellite, which the six Galileo arcs say nothing about.
    Call c;
    c.add(kGps, 0.30).add(kGps, 0.30);
    for (int k = 0; k < 6; ++k) c.add(kGal, k % 2 == 0 ? 0.02 : -0.02);
    Eigen::VectorXd geometry(8), reference = Eigen::VectorXd::Zero(8);
    geometry << 0.2, -0.2, 0.3, -0.3, 0.3, -0.3, 0.3, -0.3;
    reference(0) = reference(1) = 0.45;
    c.Q = geometry * geometry.transpose() + reference * reference.transpose()
        + kOwnNoise * kOwnNoise * Eigen::MatrixXd::Identity(8, 8);
    c.sigmasFromQ();
    const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
    ASSERT_EQ(t.given.size(), 2u);
    EXPECT_GT(t.given[0].sigma, 0.44);
    EXPECT_TRUE(t.refuse);
    // Given the other GPS arc as well, the first would look settled: the offset is in both.
    const Eigen::MatrixXd W = c.Q.inverse();
    const Eigen::Map<const Eigen::VectorXd> f(c.frac.data(), 8);
    const double f0 = W.row(0).dot(f) / W(0, 0);
    EXPECT_GT((1.0 - 2.0 * std::abs(f0)) * W(0, 0) / 2.0, kPairSmallCallMinLogOdds);
}

TEST(SmallCallScopes, TwoSmallGroupsAreEachReadGivenTheOther) {
    Call c;
    c.add(kGps, 0.30).add(kGal, 0.18).add(kGal, -0.18);
    Eigen::VectorXd b(3);
    b << kGpsShare, 0.3, -0.3;
    c.Q = b * b.transpose() + kOwnNoise * kOwnNoise * Eigen::MatrixXd::Identity(3, 3);
    c.sigmasFromQ();
    const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
    EXPECT_EQ(t.tested, 2);
    EXPECT_EQ(t.given.size(), 3u);
    ASSERT_EQ(t.by_group.size(), 2u);
    EXPECT_FALSE(t.refuse);
    EXPECT_TRUE(c.rule(SmallCallScope::Group).refuse);
}

TEST(SmallCallScopes, HeldArcsOfAnotherGroupAreNotConditionedOn) {
    // The only new arc of the call is the small group's: it reads as in the group scope.
    Call c = geometryCall(0.0);
    for (std::size_t k = 0; k < c.sigma.size(); ++k)
        if (k != kGpsPlace) c.sigma[k] = 0.005;
    const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
    EXPECT_TRUE(t.given.empty());
    expectSame(t, c.rule(SmallCallScope::Group));
}

TEST(SmallCallScopes, ACovarianceThatCannotBeReadLeavesTheGroupScope) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<Eigen::MatrixXd> bad{ Eigen::MatrixXd(), Eigen::MatrixXd::Identity(3, 3),
                                            Eigen::MatrixXd::Zero(7, 7), Eigen::MatrixXd::Constant(7, 7, nan) };
    Call c = geometryCall(0.0);
    for (std::size_t i = 0; i < bad.size(); ++i) {
        SCOPED_TRACE(i);
        c.Q = bad[i];
        const GroupsSmallCallTest t = c.rule(SmallCallScope::Conditional);
        EXPECT_TRUE(t.given.empty());
        expectSame(t, c.rule(SmallCallScope::Group));
    }
}

TEST(SmallCallScopes, TheOddsAdmitAFractionThatDoesNotFitItsSigmaAndTheBoundRefusesIt) {
    // 0.30 cycle at a sigma of 0.030 given the others: nearer to its integer than to the next, and ten sigmas off it.
    const Call c = geometryCall(0.30);
    const GroupsSmallCallTest odds = c.rule(SmallCallScope::Conditional);
    ASSERT_EQ(odds.given.size(), 1u);
    EXPECT_NEAR(odds.given[0].overSigma(), 10.0, 0.2);
    EXPECT_FALSE(odds.refuse);
    EXPECT_EQ(odds.refused_fit, 0);
    const GroupsSmallCallTest bound = c.rule(SmallCallScope::Conditional, 3.3);
    EXPECT_TRUE(bound.refuse);
    EXPECT_EQ(bound.refused, 1);
    EXPECT_EQ(bound.refused_fit, 1);
    EXPECT_EQ(bound.worst.min_log_odds, odds.worst.min_log_odds);
    EXPECT_FALSE(c.rule(SmallCallScope::Conditional, 12.0).refuse);
    EXPECT_FALSE(geometryCall(0.0).rule(SmallCallScope::Conditional, 3.3).refuse);   // the right integer fits
}

TEST(SmallCallScopes, AnArcTheOddsRefuseIsNotTheBoundsRefusal) {
    const GroupsSmallCallTest t = geometryCall(0.49).rule(SmallCallScope::Conditional, 3.3);
    EXPECT_EQ(t.refused, 1);
    EXPECT_EQ(t.refused_fit, 0);
}

TEST(SmallCallScopes, TheBoundReadsOnlyArcsReadGivenTheOthers) {
    for (const Call& c : twoGroupCalls())
        for (const SmallCallScope scope : { SmallCallScope::Group, SmallCallScope::Call })
            expectSame(c.rule(scope, 0.01), c.rule(scope));
    Call one;   // one group: nothing to condition on
    one.add(kGps, 0.10, 0.02).add(kGps, -0.10, 0.02);
    one.Q = 4e-4 * Eigen::MatrixXd::Identity(2, 2);
    EXPECT_EQ(one.rule(SmallCallScope::Conditional).tested, 1);
    expectSame(one.rule(SmallCallScope::Conditional, 3.3), one.rule(SmallCallScope::Conditional));
    EXPECT_FALSE(one.rule(SmallCallScope::Conditional, 3.3).refuse);
}

// ---------------------------------------------------------------------------
// Through the resolver
// ---------------------------------------------------------------------------

namespace {

using gnss_test::ArScene;
using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::resolve;

/// A carrier frequency of the scenes [Hz].
double frequencyOf(const std::string& signal) {
    return signal[1] == '1' ? gnss_test::kFL1 : signal[1] == '2' ? gnss_test::kFL2 : gnss_test::kFL5;
}

/// One GPS pair 0.3 cycle off at a sigma of 0.49 and six Galileo pairs, all moved by one error: a right integer set.
/// @p own_frac cycles more on the GPS pair alone.
ArScene commonErrorScene(double own_frac = 0.0) {
    const std::vector<double> gal{ 0.3, -0.3, 0.3, -0.3, 0.3, -0.3 };   // shares of the common error [cycles]
    std::vector<double> gal_frac;
    for (const double b : gal) gal_frac.push_back(b * kCommon);
    const double own = gnss_test::kVarTenthCycle * (kOwnNoise / 0.10) * (kOwnNoise / 0.10);
    ArScene s = gnss_test::joined(gnss_test::constellation(System::GPS, { kGpsShare * kCommon + own_frac }, own),
                                  gnss_test::constellation(System::Galileo, gal_frac, own));
    // The same cycles on both signals: the narrow lane moves by them and the wide lane does not.
    Eigen::VectorXd v = Eigen::VectorXd::Zero(s.x.size());
    for (std::size_t k = 0; k < s.pairs.size(); ++k) {
        const double share = k < 2 ? kGpsShare : gal[k / 2 - 1];
        v(s.pairs[k].state_idx_i) = share * Constants::SPEED_OF_LIGHT / frequencyOf(s.pairs[k].signal);
    }
    s.P += v * v.transpose();
    return s;
}

AmbiguityResolverConfig scopeConfig(SmallCallScope scope) {
    AmbiguityResolverConfig c   = gnss_test::pairFormConfig();
    c.nl_pair_small_call_scope = scope;
    return c;
}

/// The counts over the calls of more than one group, as the run-end line gives them for commonErrorScene.
const char* const kCounts = "(over the calls of more than one pivot group: group 1 calls tested, 1 refused; call 0 calls "
                            "tested, 0 refused; conditional 1 calls tested, 0 refused; the scope in force admits ";

} // namespace

TEST(SmallCallScopesResolver, TheDefaultRefusesAndNamesTheCandidateIntegers) {
    ASSERT_EQ(AmbiguityResolverConfig{}.nl_pair_small_call_scope, SmallCallScope::Group);
    ArStageRig rig(gnss_test::pairFormConfig());
    const AmbiguityResolution r = resolve(rig, commonErrorScene());
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.ending, ArEnding::PairFrac);
    const std::string log = rig.logText();
    EXPECT_TRUE(contains(log, "pair=G20-G12 signals=L1C/L2W float=7.3000 integer=7 frac=0.3000 sigma=0.49")) << log;
    EXPECT_TRUE(contains(log, "new=1 given_frac=")) << log;
    EXPECT_TRUE(contains(log, "given_sigma=0.030")) << log;
    EXPECT_TRUE(contains(log, "pair=E25-E05 signals=L1C/L5Q")) << log;
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "; small-call scope in force: group " + std::string(kCounts)
                                   + "0 calls that group refuses and refuses 0 that group admits)")) << line;
}

TEST(SmallCallScopesResolver, TheCallAndConditionalScopesFixTheSameCall) {
    for (const SmallCallScope scope : { SmallCallScope::Call, SmallCallScope::Conditional }) {
        SCOPED_TRACE(smallCallScopeName(scope));
        ArStageRig rig(scopeConfig(scope));
        const AmbiguityResolution r = resolve(rig, commonErrorScene());
        EXPECT_TRUE(r.success) << rig.logText();
        EXPECT_EQ(r.num_fixed, 7);
        EXPECT_FALSE(contains(rig.logText(), "PAIRREFUSED"));
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "; small-call scope in force: " + std::string(smallCallScopeName(scope)) + " " + kCounts
                                       + "1 calls that group refuses and refuses 0 that group admits)")) << line;
    }
}

TEST(SmallCallScopesResolver, AOneSystemCallIsTheSameInEveryScopeAndNamesNoScope) {
    std::string first_line;
    for (const SmallCallScope scope : kSmallCallScopes) {
        SCOPED_TRACE(smallCallScopeName(scope));
        ArStageRig rig(scopeConfig(scope));
        const double var = gnss_test::kVarTenthCycle * 1.24 * 1.24;
        const AmbiguityResolution r = resolve(rig, gnss_test::constellation(System::GPS, { 0.30, 0.26 }, var));
        EXPECT_FALSE(r.success);
        EXPECT_EQ(r.ending, ArEnding::PairFrac);
        EXPECT_FALSE(contains(rig.logText(), "given_frac"));
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "small-call odds on (1 calls tested, 1 refused")) << line;
        EXPECT_FALSE(contains(line, "scope")) << line;
        if (first_line.empty()) first_line = line;
        EXPECT_EQ(line, first_line);
    }
}

TEST(SmallCallScopesResolver, TheScopeWithoutTheRuleIsInert) {
    std::string first_line;
    for (const SmallCallScope scope : kSmallCallScopes) {
        SCOPED_TRACE(smallCallScopeName(scope));
        AmbiguityResolverConfig c  = scopeConfig(scope);
        c.nl_pair_small_call_odds = false;
        ArStageRig rig(c);
        const AmbiguityResolution r = resolve(rig, commonErrorScene());
        EXPECT_TRUE(r.success) << rig.logText();
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "small-call odds off (0 calls tested")) << line;
        EXPECT_FALSE(contains(line, "small-call scope")) << line;
        if (first_line.empty()) first_line = line;
        EXPECT_EQ(line, first_line);
    }
}

TEST(SmallCallScopesResolver, AnArcFarOverItsSigmaIsLoggedCountedAndRefusedByTheBoundOnly) {
    // The GPS pair 0.15 cycle further off: five of the sigmas it has given the Galileo integers.
    for (const double bound : { 0.0, 3.3 }) {
        SCOPED_TRACE(bound);
        AmbiguityResolverConfig c = scopeConfig(SmallCallScope::Conditional);
        c.nl_pair_small_call_given_max_sigma = bound;
        ArStageRig rig(c);
        const AmbiguityResolution r = resolve(rig, commonErrorScene(0.15));
        const std::string log = rig.logText(), line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_EQ(r.success, bound == 0.0) << log;
        EXPECT_TRUE(contains(log, "pair=G20-G12 signals=L1C/L2W integer=7 given_frac=0.1")) << log;
        EXPECT_TRUE(contains(log, bound == 0.0 ? " refuse=0" : " refuse=1")) << log;
        EXPECT_EQ(contains(line, "; 1 small-group arcs of admitted calls read given the other groups' integers, 1 of them "
                                 "over 3.3 sigma"), bound == 0.0) << line;
        EXPECT_EQ(contains(line, "; the bound of 3.3 sigma on those refused 1 calls that their odds admit"), bound > 0.0) << line;
    }
}

TEST(SmallCallScopesResolver, AnArcThatFitsIsCountedInEveryScopeThatAdmitsIt) {
    for (const SmallCallScope scope : { SmallCallScope::Call, SmallCallScope::Conditional }) {
        SCOPED_TRACE(smallCallScopeName(scope));
        ArStageRig rig(scopeConfig(scope));
        EXPECT_TRUE(resolve(rig, commonErrorScene()).success);
        EXPECT_TRUE(contains(rig.logText(), "PAIRGIVEN ")) << rig.logText();
        const std::string line = rig.resolver->pairConditionsRunEndLine();
        EXPECT_TRUE(contains(line, "; 1 small-group arcs of admitted calls read given the other groups' integers, 0 of them "
                                   "over 3.3 sigma")) << line;
        EXPECT_FALSE(contains(line, "the bound of")) << line;
    }
}
