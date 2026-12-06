/**
 * @file test_pair_pivot_groups.cpp
 * @brief The pair form's common-fraction and small-call conditions on a call of several pivot groups
 *        (filter/FixingGateForms.hpp: groupPairsByPivot, testGroupsCommonFraction, testGroupsSmallCallOdds).
 *
 * The functions first: a pivot's offset diluted or cancelled by another constellation's pairs is refused, two clean
 * groups pass, a group of one or two new arcs meets the small-call rule beside a large group, a one-group call gives the
 * pooled functions' numbers bit for bit, and G tested groups share the call's level.  Then the resolver, driven through
 * resolveWlConstrained on a GPS and Galileo state built from chosen integers and fractions, so that the pivots it hands
 * to the conditions are its own.
 *
 * Suite names @c PairPivotGroups and @c PairPivotGroupsResolver are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "support/ArWlcStageAccess.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kAlpha = 0.01;

const PairPivot kGps{ "G12", "L1C", "L2W" };
const PairPivot kGal{ "E05", "L1C", "L5Q" };

/// BAKE, 2026 day 147, 03:58:00: five fractions of one sign, a pivot event.
const std::vector<double> kOffset{ 0.176, 0.179, 0.176, 0.178, 0.178 };
/// Six fractions around zero.
const std::vector<double> kClean{ 0.05, -0.08, 0.02, -0.03, 0.06, -0.04 };

/// A call under construction: what the resolver hands to the conditions.
struct Call {
    std::vector<double>    frac, sigma;
    std::vector<PairPivot> pivot;

    Call& add(const PairPivot& p, const std::vector<double>& f, double s = 0.10) {
        frac.insert(frac.end(), f.begin(), f.end());
        sigma.insert(sigma.end(), f.size(), s);
        pivot.insert(pivot.end(), f.size(), p);
        return *this;
    }
    std::vector<PairGroup> groups() const { return groupPairsByPivot(frac, sigma, pivot); }
    GroupsCommonTest    common(double alpha = kAlpha) const { return testGroupsCommonFraction(groups(), alpha); }
    GroupsSmallCallTest odds() const { return testGroupsSmallCallOdds(groups()); }
    PairCommonTest      pooledCommon() const { return testPairsCommonFraction(frac, sigma, kAlpha); }
    PairSmallCallTest   pooledOdds() const { return testPairsSmallCallOdds(frac, sigma); }
};

/// Bit equality of two common-fraction outcomes.
void expectSame(const PairCommonTest& a, const PairCommonTest& b) {
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.n, b.n);
    EXPECT_EQ(a.stat, b.stat);
    EXPECT_EQ(a.threshold, b.threshold);
}

/// Bit equality of two small-call outcomes.
void expectSame(const PairSmallCallTest& a, const PairSmallCallTest& b) {
    EXPECT_EQ(a.applies, b.applies);
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.n, b.n);
    EXPECT_EQ(a.min_log_odds, b.min_log_odds);
}

} // namespace

// ---------------------------------------------------------------------------
// The groups
// ---------------------------------------------------------------------------

TEST(PairPivotGroups, TheReferenceAndBothSignalsMakeTheGroupAndTheCallsOrderIsKept) {
    const PairPivot other_signal{ "G12", "L1C", "L2L" };   // the same satellite on another lower signal
    const std::vector<PairGroup> g = groupPairsByPivot({ 0.1, 0.2, 0.3, 0.4, 0.5 }, { 0.01, 0.02, 0.03, 0.04, 0.05 },
                                                       { kGal, kGps, kGal, other_signal, kGps });
    ASSERT_EQ(g.size(), 3u);
    EXPECT_TRUE(g[0].pivot == kGal);
    EXPECT_TRUE(g[1].pivot == kGps);
    EXPECT_TRUE(g[2].pivot == other_signal);
    EXPECT_EQ(g[0].frac, (std::vector<double>{ 0.1, 0.3 }));
    EXPECT_EQ(g[0].sigma, (std::vector<double>{ 0.01, 0.03 }));
    EXPECT_EQ(g[1].frac, (std::vector<double>{ 0.2, 0.5 }));
    EXPECT_EQ(g[2].frac, (std::vector<double>{ 0.4 }));
}

TEST(PairPivotGroups, AnEmptyCallHasNoGroupAndIsNotRefused) {
    const Call c;
    EXPECT_TRUE(c.groups().empty());
    EXPECT_FALSE(c.common().refuse);
    EXPECT_FALSE(c.odds().refuse);
    EXPECT_EQ(c.common().tested, 0);
    EXPECT_EQ(c.odds().tested, 0);
}

// ---------------------------------------------------------------------------
// The common-fraction condition
// ---------------------------------------------------------------------------

TEST(PairPivotGroups, ACleanSecondConstellationDoesNotDiluteAPivotEvent) {
    Call c;
    c.add(kGps, kOffset).add(kGal, kClean);
    EXPECT_FALSE(c.pooledCommon().refuse);   // the defect: eleven arcs, t 2.6 against 3.17
    const GroupsCommonTest t = c.common();
    EXPECT_TRUE(t.refuse);
    EXPECT_EQ(t.tested, 2);
    EXPECT_EQ(t.refused, 1);
    ASSERT_EQ(t.by_group.size(), 2u);
    EXPECT_TRUE(t.by_group[0].refuse);
    EXPECT_FALSE(t.by_group[1].refuse);
    expectSame(t.worst, t.by_group[0]);
}

TEST(PairPivotGroups, TwoOppositePivotEventsDoNotCancel) {
    std::vector<double> down = kOffset;
    for (double& f : down) f = -f;
    Call c;
    c.add(kGps, kOffset).add(kGal, down);
    EXPECT_FALSE(c.pooledCommon().refuse);
    const GroupsCommonTest t = c.common();
    EXPECT_TRUE(t.refuse);
    EXPECT_EQ(t.refused, 2);
}

TEST(PairPivotGroups, TwoCleanGroupsPass) {
    Call c;
    c.add(kGps, { 0.04, -0.06, 0.03, -0.02, 0.05 }).add(kGal, kClean);
    const GroupsCommonTest t = c.common();
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.tested, 2);
    EXPECT_EQ(t.refused, 0);
    EXPECT_FALSE(c.odds().refuse);
    EXPECT_EQ(c.odds().tested, 0);
}

TEST(PairPivotGroups, TwoTestedGroupsShareTheCallsLevel) {
    Call c;
    c.add(kGps, kOffset).add(kGal, kClean);
    const GroupsCommonTest t = c.common();
    ASSERT_EQ(t.by_group.size(), 2u);
    EXPECT_EQ(t.by_group[0].threshold, studentUpperQuantile(kAlpha / 4.0, 4));   // alpha / 2 a group, two-sided
    EXPECT_EQ(t.by_group[1].threshold, studentUpperQuantile(kAlpha / 4.0, 5));
    EXPECT_GT(t.by_group[0].threshold, studentUpperQuantile(kAlpha / 2.0, 4));
}

TEST(PairPivotGroups, AStatisticBetweenTheTwoLevelsRefusesAloneAndPassesBesideAnotherTestedGroup) {
    // t = 5.20 with four degrees of freedom: above the 0.01 threshold (4.60), under the 0.005 one (5.60).
    const std::vector<double> f{ 0.10, 0.13, 0.06, 0.12, 0.04 };
    Call alone, beside;
    alone.add(kGps, f);
    beside.add(kGps, f).add(kGal, kClean);
    EXPECT_TRUE(alone.common().refuse);
    EXPECT_FALSE(beside.common().refuse);
    EXPECT_EQ(alone.common().worst.stat, beside.common().worst.stat);
}

TEST(PairPivotGroups, AGroupTooSmallForTheTestTakesNoShareOfTheLevel) {
    Call c;
    c.add(kGps, kOffset).add(kGal, { 0.05, -0.04 }).add({ "E05", "L1C", "L7Q" }, kClean, 0.005);   // the last: held arcs
    const GroupsCommonTest t = c.common();
    EXPECT_EQ(t.tested, 1);
    ASSERT_EQ(t.by_group.size(), 3u);
    EXPECT_EQ(t.by_group[0].threshold, studentUpperQuantile(kAlpha / 2.0, 4));
    EXPECT_EQ(t.by_group[1].n, 2);
    EXPECT_EQ(t.by_group[2].n, 0);
}

TEST(PairPivotGroups, TheCallOfTwoGroupsKeepsItsLevelUnderTheNull) {
    // 2,000 calls of two clean groups (five and seven arcs): 20 refusals expected, sd 4.5.
    std::mt19937_64 rng(20261206);
    std::normal_distribution<double> noise(0.0, 0.08);
    const auto draw = [&](int n) {
        std::vector<double> f(static_cast<std::size_t>(n));
        for (double& x : f) x = noise(rng);
        return f;
    };
    int refused = 0;
    for (int i = 0; i < 2000; ++i) {
        Call c;
        c.add(kGps, draw(5)).add(kGal, draw(7));
        if (c.common().refuse) ++refused;
    }
    EXPECT_GE(refused, 5);
    EXPECT_LE(refused, 40);
}

// ---------------------------------------------------------------------------
// The small-call rule
// ---------------------------------------------------------------------------

TEST(PairPivotGroups, TheSmallCallRuleReachesASmallGroupBesideALargeOne) {
    // SCRZ, 2026 day 145, 04:44:30: two new arcs with log-odds 12.9 and 10.6, under ln 1e6; here beside six of Galileo.
    Call c;
    c.add(kGps, { 0.302 }, 0.124).add(kGps, { 0.259 }, 0.151).add(kGal, kClean);
    EXPECT_FALSE(c.pooledOdds().applies);   // the defect: eight arcs, no small call
    const GroupsSmallCallTest t = c.odds();
    EXPECT_TRUE(t.refuse);
    EXPECT_EQ(t.tested, 1);
    EXPECT_EQ(t.refused, 1);
    EXPECT_TRUE(t.worst.applies);
    EXPECT_NEAR(t.worst.min_log_odds, 10.57, 0.05);
    EXPECT_EQ(c.common().tested, 1);        // the large group keeps its common-fraction test
}

TEST(PairPivotGroups, ALoneArcThatTellsItsIntegerPassesBesideALargeGroup) {
    Call c;
    c.add(kGal, kClean).add(kGps, { 0.05 }, 0.06);
    const GroupsSmallCallTest t = c.odds();
    EXPECT_FALSE(t.refuse);
    EXPECT_EQ(t.tested, 1);
    EXPECT_EQ(t.worst.n, 1);                // the group the rule applies to, not the first one
}

TEST(PairPivotGroups, TwoSmallGroupsAreNotOneCommonTest) {
    // One new GPS arc and two of Galileo: pooled they made a three-arc common test and no small call.
    Call c;
    c.add(kGps, { 0.30 }, 0.124).add(kGal, { 0.05, -0.04 }, 0.06);
    EXPECT_EQ(c.pooledCommon().n, 3);
    EXPECT_FALSE(c.pooledOdds().applies);
    EXPECT_EQ(c.common().tested, 0);
    const GroupsSmallCallTest t = c.odds();
    EXPECT_EQ(t.tested, 2);
    EXPECT_EQ(t.refused, 1);
    EXPECT_TRUE(t.refuse);
}

// ---------------------------------------------------------------------------
// One group
// ---------------------------------------------------------------------------

TEST(PairPivotGroups, AOneGroupCallGivesThePooledNumbersBitForBit) {
    std::vector<Call> calls(8);
    calls[0].add(kGps, kOffset);                                                        // a pivot event
    calls[1].add(kGps, kClean);                                                         // scattered
    calls[2].add(kGps, { 0.302 }, 0.124).add(kGps, { 0.259 }, 0.151);                   // a small call, refused
    calls[3].add(kGps, { 0.05 }, 0.06);                                                 // a small call, admitted
    calls[4].add(kGps, { 0.2, 0.2 }, 0.07).add(kGps, { 0.0, 0.0 }, 0.001);              // two new arcs, two held
    calls[5].add(kGps, { 0.0, 0.01, 0.0 }, 0.001);                                      // held arcs only
    calls[6].add(kGps, { 0.11, 0.11, 0.11 });                                           // no spread: infinite statistic
    calls[7].add(kGps, kClean).add(kGps, { std::numeric_limits<double>::quiet_NaN() }); // a fraction that is no number
    std::mt19937_64 rng(1);
    std::normal_distribution<double> noise(0.03, 0.09);
    for (int n = 1; n <= 12; ++n) {
        Call c;
        for (int k = 0; k < n; ++k) c.add(kGps, { noise(rng) }, 0.005 + 0.012 * k);
        calls.push_back(c);
    }
    for (std::size_t i = 0; i < calls.size(); ++i) {
        SCOPED_TRACE(i);
        const GroupsCommonTest    ct = calls[i].common();
        const GroupsSmallCallTest sc = calls[i].odds();
        const PairCommonTest      pc = calls[i].pooledCommon();
        const PairSmallCallTest   ps = calls[i].pooledOdds();
        ASSERT_EQ(ct.by_group.size(), 1u);
        ASSERT_EQ(sc.by_group.size(), 1u);
        expectSame(ct.worst, pc);
        expectSame(ct.by_group[0], pc);
        EXPECT_EQ(ct.refuse, pc.refuse);
        EXPECT_EQ(ct.tested > 0, pc.n >= kPairCommonMinArcs);   // the resolver's counting condition
        expectSame(sc.worst, ps);
        expectSame(sc.by_group[0], ps);
        EXPECT_EQ(sc.refuse, ps.refuse);
        EXPECT_EQ(sc.tested > 0, ps.applies);
    }
}

// ---------------------------------------------------------------------------
// Through the resolver
// ---------------------------------------------------------------------------

namespace {

using gnss_test::ArScene;
using gnss_test::ArSceneSat;
using gnss_test::ArStageRig;

/// State variance [m^2] of a narrow-lane sigma of 0.10 cycle (L1/L2 and, within 1 %, E1/E5a).
constexpr double kVarTenthCycle = 8.37e-4;

/// The pair form with its common-fraction and small-call conditions; wide gates ahead of them.
AmbiguityResolverConfig pairFormConfig() {
    AmbiguityResolverConfig c;
    c.ar_mode                 = 1;
    c.wl_from_float           = true;
    c.wl_max_frac             = 1.0;
    c.ratio_threshold         = 2.0;
    c.min_success_rate        = 0.99;
    c.no_ratio_upper_bound    = true;
    c.nl_pair_sigma_test      = true;
    c.nl_pair_common_test     = true;
    c.nl_pair_small_call_odds = true;
    return c;
}

/// One constellation's pairs at the given narrow-lane fractions (the wide lane on its integer), the reference known.
ArScene constellation(System sys, const std::vector<double>& frac, double var_m2 = kVarTenthCycle) {
    const bool gps = sys == System::GPS;
    std::vector<ArSceneSat> sats;
    for (std::size_t k = 0; k < frac.size(); ++k) {
        const double n = 7.0 + static_cast<double>(k);
        sats.push_back({ (gps ? "G2" : "E2") + std::to_string(k), n + frac[k], n - 3.0 + frac[k] });
    }
    ArScene s(gps ? "G12" : "E05", sats, sys, "L1C", gps ? "L2W" : "L5Q", gnss_test::kFL1,
              gps ? gnss_test::kFL2 : gnss_test::kFL5, var_m2);
    s.P(0, 0) = s.P(1, 1) = 1e-9;   // the reference's two signals
    return s;
}

/// Two constellations in one call, the second's states after the first's.
ArScene joined(const ArScene& a, const ArScene& b) {
    ArScene out = a;
    const int na = static_cast<int>(a.x.size()), nb = static_cast<int>(b.x.size());
    out.x.resize(na + nb);
    out.x << a.x, b.x;
    out.P = Eigen::MatrixXd::Zero(na + nb, na + nb);
    out.P.topLeftCorner(na, na)     = a.P;
    out.P.bottomRightCorner(nb, nb) = b.P;
    for (auto p : b.pairs) {
        p.state_idx_i += na;
        p.state_idx_ref += na;
        out.pairs.push_back(p);
    }
    out.obs.insert(out.obs.end(), b.obs.begin(), b.obs.end());
    return out;
}

AmbiguityResolution resolve(ArStageRig& rig, const ArScene& s) {
    return ArWlcStageTestAccess::run(*rig.resolver, s.pairs, s.x, s.P, s.obs);
}

bool contains(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

} // namespace

TEST(PairPivotGroupsResolver, AGpsPivotEventRefusesTheCallBesideACleanGalileo) {
    ArStageRig rig(pairFormConfig());
    const AmbiguityResolution r = resolve(rig, joined(constellation(System::GPS, kOffset),
                                                      constellation(System::Galileo, kClean)));
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.ending, ArEnding::PairFrac);
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "common fraction on (1 calls tested, 1 refused as pivot events")) << line;
    EXPECT_TRUE(contains(line, "; 1 tested calls with more than one pivot group (common fraction 2 groups tested, 1 refused; "
                               "small-call odds 0 groups tested, 0 refused)")) << line;
    const std::string log = rig.logText();
    EXPECT_TRUE(contains(log, "ref=G12 signals=L1C/L2W pairs=5 common_n=5")) << log;
    EXPECT_TRUE(contains(log, "ref=E05 signals=L1C/L5Q pairs=6 common_n=6")) << log;
}

TEST(PairPivotGroupsResolver, TwoCleanConstellationsFixTogether) {
    ArStageRig rig(pairFormConfig());
    const AmbiguityResolution r = resolve(rig, joined(constellation(System::GPS, { 0.04, -0.06, 0.03, -0.02, 0.05 }),
                                                      constellation(System::Galileo, kClean)));
    EXPECT_TRUE(r.success) << rig.logText();
    EXPECT_EQ(r.ending, ArEnding::Fixed);
    EXPECT_EQ(r.num_fixed, 11);
}

TEST(PairPivotGroupsResolver, ALoneGpsArcMeetsTheSmallCallRuleBesideGalileo) {
    // 0.30 cycle at a sigma of 0.124: log-odds 13.0, under ln 1e6; the fit and the success rate admit it.
    ArStageRig rig(pairFormConfig());
    const AmbiguityResolution r = resolve(rig, joined(constellation(System::GPS, { 0.30 }, kVarTenthCycle * 1.24 * 1.24),
                                                      constellation(System::Galileo, kClean)));
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.ending, ArEnding::PairFrac);
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "small-call odds on (1 calls tested, 1 refused")) << line;
    EXPECT_TRUE(contains(line, "common fraction on (1 calls tested, 0 refused")) << line;
    EXPECT_TRUE(contains(line, "small-call odds 1 groups tested, 1 refused)")) << line;
}

TEST(PairPivotGroupsResolver, ACallWithoutANewArcCountsNoGroup) {
    // Both constellations held: formal sigmas of about 0.0035 cycle, fractions near zero.
    ArStageRig rig(pairFormConfig());
    const double held = 1e-6;
    const AmbiguityResolution r = resolve(rig, joined(constellation(System::GPS, { 0.001, -0.002, 0.001 }, held),
                                                      constellation(System::Galileo, { -0.001, 0.002 }, held)));
    EXPECT_TRUE(contains(rig.logText(), "PAIRCOND")) << arEndingName(r.ending);
    EXPECT_FALSE(contains(rig.logText(), "PAIRGROUP"));
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_FALSE(contains(line, "pivot group")) << line;
}

TEST(PairPivotGroupsResolver, AOneConstellationRunNamesNoPivotGroup) {
    ArStageRig rig(pairFormConfig());
    const AmbiguityResolution r = resolve(rig, constellation(System::GPS, kOffset));
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.ending, ArEnding::PairFrac);
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "common fraction on (1 calls tested, 1 refused as pivot events")) << line;
    EXPECT_FALSE(contains(line, "pivot group")) << line;
    EXPECT_TRUE(contains(rig.logText(), "PAIRCOND"));
    EXPECT_FALSE(contains(rig.logText(), "PAIRGROUP"));
}
