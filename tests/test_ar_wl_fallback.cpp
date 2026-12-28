/**
 * @file test_ar_wl_fallback.cpp
 * @brief The second search of @c estimation.ambiguity_resolution.wl_rounding_adds: a search refused with the lanes that
 *        only the rounding test lets in is repeated over the lanes of the rule in force.
 *
 * The floats are built by hand, so a hold never feeds back: what a resolver does with the second search can be compared,
 * epoch by epoch, with one that never had the rounding test.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "support/ArPairScene.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::kFL1;
using gnss_test::kFL2;
using Access = ArWlcStageTestAccess;

namespace {

// Distance of a wide lane from its integer: the cap of 0.40 admits the first (0.06 + 3 x 0.07) and refuses the second; the
// odds of both are far under 1e-6.
constexpr double kOnRule = 0.06, kOffRule = 0.25, kSigmaW = 0.07;

/// The ionosphere-free row's share of the wide lane: N_1 = y + kShift W.
constexpr double kShift = -kFL2 / (kFL1 - kFL2);

/// One satellite against G10: its wide lane, and how far the N_1 of the ionosphere-free row lies from an integer.
struct Lane {
    std::string sat;
    double w_frac;            ///< Distance of the wide lane from its integer [cycles].
    double frac{ 0.01 };      ///< Distance of N_1 from its integer, with that wide lane [cycles].
    double sigma_n{ 0.05 };   ///< Sigma of N_1 [cycles].
};

ArScene scene(const std::vector<Lane>& lanes, double tow) {
    std::vector<gnss_test::ArSceneSat> sats;
    for (const Lane& l : lanes) sats.push_back({ l.sat, 0.0, 0.0 });
    ArScene s("G10", sats, System::GPS, "L1C", "L2W", kFL1, kFL2, 1e-12, tow);
    const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / kFL2;
    const double per_m = (kFL1 + kFL2) / Constants::SPEED_OF_LIGHT / (kFL1 * kFL1 - kFL2 * kFL2);
    Eigen::Matrix2d rows;   // of the two ambiguities [m]: the wide lane, and the ionosphere-free row [cycles]
    rows << 1.0 / l1, -1.0 / l2, kFL1 * kFL1 * per_m, -kFL2 * kFL2 * per_m;
    const Eigen::Matrix2d inv = rows.inverse();
    for (std::size_t k = 0; k < lanes.size(); ++k) {
        const Lane& l  = lanes[k];
        const double w = 3.0 + std::stoi(l.sat.substr(1));   // each satellite's own integers
        const int at = 2 + 2 * static_cast<int>(k);
        s.x.segment<2>(at) = inv * Eigen::Vector2d(w + l.w_frac, 100.0 + w + l.frac - kShift * w);
        s.P.block<2, 2>(at, at) =
            inv * Eigen::Vector2d(kSigmaW * kSigmaW, l.sigma_n * l.sigma_n).asDiagonal() * inv.transpose();
    }
    return s;
}

/// The rule in force (the cap) with the rounding test added, and a plain acceptance battery behind it.
AmbiguityResolverConfig addsConfig(bool branch_check = false) {
    AmbiguityResolverConfig c;
    c.ar_mode                = 3;
    c.wl_from_float          = true;
    c.nl_iono_free_row       = true;
    c.wl_branch_check        = branch_check;
    c.wl_branch_persist_s    = 120.0;
    c.wl_max_frac            = 0.40;
    c.hold_variance          = 1e-7;
    c.hold_release_cyc       = 0.3;   // the fix lists its held pairs
    c.ratio_threshold        = 2.0;
    c.no_ratio_upper_bound   = true;
    c.min_success_rate       = 0.999;
    c.nl_pair_sigma_test     = true;
    c.wl_admit_rounding_test = true;
    c.wl_rounding_alpha      = 1e-6;
    c.wl_rounding_adds       = true;
    return c;
}

/// The same with the rule in force alone.
AmbiguityResolverConfig ruleConfig(AmbiguityResolverConfig c = addsConfig()) {
    c.wl_admit_rounding_test = false;
    c.wl_rounding_adds       = false;
    return c;
}

int count(const std::string& text, const std::string& what) {
    int n = 0;
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
    return n;
}

/// One epoch: the result and what was logged.
struct Said {
    AmbiguityResolution result;
    std::string text;       ///< Every line.
    std::string fallback;   ///< The WLFALLBACK line from its first word on, or nothing.
};

Said step(ArStageRig& rig, double tow, const std::vector<Lane>& lanes) {
    rig.text.str("");
    Said out;
    out.result = gnss_test::resolve(rig, scene(lanes, tow));
    out.text   = rig.logText();
    if (const auto at = out.text.find("WLFALLBACK"); at != std::string::npos)
        out.fallback = out.text.substr(at, out.text.find_first_of("\r\n", at) - at);
    return out;
}

/// Four epochs of 30 s from 1000 on, so that at 1120 a lane only the rounding test admits has held for its two minutes.
void ripen(ArStageRig& rig, const std::vector<Lane>& lanes) {
    for (double tow = 1000.0; tow < 1120.0; tow += 30.0) {
        const Said said = step(rig, tow, lanes);
        EXPECT_TRUE(said.fallback.empty()) << said.fallback;   // the rounding test lets in nothing yet
    }
}

std::set<std::string> heldBy(const AmbiguityResolution& r) {
    std::set<std::string> out;
    for (const auto& h : r.held_pairs) out.insert(h.sat_i);
    return out;
}

/// Two results that fixed the same thing from the same floats.
void expectSame(const AmbiguityResolution& a, const AmbiguityResolution& b) {
    EXPECT_EQ(a.success, b.success);
    EXPECT_EQ(a.ending, b.ending);
    EXPECT_EQ(a.num_fixed, b.num_fixed);
    EXPECT_EQ(a.ratio, b.ratio);
    EXPECT_EQ(a.search_ratio, b.search_ratio);
    EXPECT_EQ(a.p_succ, b.p_succ);
    EXPECT_EQ(a.fixed_dd_rows.size(), b.fixed_dd_rows.size());
    EXPECT_EQ(heldBy(a), heldBy(b));
    EXPECT_EQ(a.release_satellites, b.release_satellites);
    EXPECT_EQ(a.bias_reset_satellites, b.bias_reset_satellites);
    ASSERT_EQ(a.fixed_state.size(), b.fixed_state.size());
    ASSERT_EQ(a.fixed_covariance.size(), b.fixed_covariance.size());
    if (a.fixed_state.size() > 0) {
        EXPECT_TRUE(a.fixed_state == b.fixed_state);
        EXPECT_TRUE(a.fixed_covariance == b.fixed_covariance);
    }
}

const std::vector<Lane> kRuleLanes = { { "G02", kOnRule }, { "G05", kOnRule }, { "G07", kOnRule } };

std::vector<Lane> with(std::vector<Lane> lanes, const Lane& more) {
    lanes.push_back(more);
    return lanes;
}

} // namespace

// ---------------------------------------------------------------------------
// When the second search runs, and over what
// ---------------------------------------------------------------------------

TEST(ArWlFallback, ARefusedSearchIsRepeatedOverTheRulesLanes) {
    const std::vector<Lane> lanes = with(kRuleLanes, { "G20", kOffRule, 0.45, 0.15 });   // refused by the ratio
    ArStageRig rig(addsConfig()), alone(ruleConfig());
    ripen(rig, lanes);
    const Said said = step(rig, 1120.0, lanes);
    EXPECT_TRUE(contains(said.fallback, "WLFALLBACK tow=1120.0 n_all=4 n_rule=3 refused_by=ratio_low ratio_all=1.4"))
        << said.fallback;
    EXPECT_TRUE(contains(said.fallback, " ending=fixed ratio_rule=")) << said.fallback;
    EXPECT_EQ(heldBy(said.result), (std::set<std::string>{ "G02", "G05", "G07" }));
    EXPECT_EQ(said.result.fixed_dd_rows.size(), 6u);
    expectSame(said.result, step(alone, 1120.0, lanes).result);   // the larger search has left nothing behind

    EXPECT_EQ(count(said.text, "WLFLOAT tow="), 4);               // the lanes are decided once
    EXPECT_EQ(count(said.text, "NL ambs, ratio="), 2);
    EXPECT_TRUE(contains(said.text, ": 4 NL ambs")) << said.text;
    EXPECT_TRUE(contains(said.text, ": 3 NL ambs")) << said.text;
}

TEST(ArWlFallback, AConstellationWithNoLaneOfTheRuleIsNotNamedFixed) {
    // The only Galileo lane is the rounding test's, and it refuses the first search: the second fixes GPS alone.  The
    // search per constellation changes nothing of that and says which constellation was left out, and why.
    const std::vector<Lane> lanes = with(kRuleLanes, { "E20", kOffRule, 0.45, 0.15 });
    AmbiguityResolverConfig by_constellation = addsConfig();
    by_constellation.fix_by_constellation    = true;
    ArStageRig off(addsConfig()), on(by_constellation);
    ripen(off, lanes);
    ripen(on, lanes);
    const long long before = on.resolver->splitCounters().at('G').candidates_fixed;   // of the epochs before, GPS alone
    const Said today = step(off, 1120.0, lanes), said = step(on, 1120.0, lanes);
    ASSERT_TRUE(said.result.success);
    EXPECT_EQ(heldBy(said.result), (std::set<std::string>{ "G02", "G05", "G07" }));
    expectSame(said.result, today.result);
    ASSERT_EQ(said.result.split_endings.size(), 2u);
    const ConstellationEnding &e = said.result.split_endings[0], &g = said.result.split_endings[1];
    EXPECT_EQ(e.system, 'E');
    EXPECT_EQ(e.ending, ArEnding::RatioLow);
    EXPECT_EQ(e.n_candidates, 1);
    EXPECT_EQ(e.n_fixed, 0);
    EXPECT_EQ(e.p_s, 0.0);
    EXPECT_EQ(g.system, 'G');
    EXPECT_EQ(g.ending, ArEnding::Fixed);
    EXPECT_EQ(g.n_fixed, 3);
    EXPECT_EQ(on.resolver->splitCounters().at('G').candidates_fixed - before, 3);
    EXPECT_EQ(on.resolver->splitCounters().at('E').fixed, 0);
}

TEST(ArWlFallback, ASmallerSetWithRuleLanesOfOneConstellationGetsNoSecondSearch) {
    // The rule's lanes are GPS's three good ones and a BeiDou one off its integer; Galileo's only lane is the rounding
    // test's and off as well.  Every set of two is refused.  Of GPS with Galileo the rule's lanes are GPS's alone: they
    // would pass by themselves and must not.
    std::vector<Lane> lanes = with(kRuleLanes, { "C30", kOnRule, 0.45, 0.15 });
    lanes = with(lanes, { "E20", kOffRule, 0.45, 0.15 });
    AmbiguityResolverConfig by_constellation = addsConfig();
    by_constellation.fix_by_constellation    = true;
    ArStageRig off(addsConfig()), on(by_constellation), alone(addsConfig());
    for (double tow = 1000.0; tow < 1120.0; tow += 30.0) {   // every epoch before is refused: nothing held yet
        step(off, tow, lanes);
        step(on, tow, lanes);
        step(alone, tow, kRuleLanes);
    }
    ASSERT_TRUE(step(alone, 1120.0, kRuleLanes).result.success);   // GPS by itself passes every test
    const Said today = step(off, 1120.0, lanes), said = step(on, 1120.0, lanes);
    EXPECT_FALSE(today.result.success);
    EXPECT_FALSE(said.result.success);
    EXPECT_TRUE(heldBy(said.result).empty());
    EXPECT_TRUE(said.result.fixed_dd_rows.empty());
    EXPECT_EQ(said.result.ending, today.result.ending);
    ASSERT_EQ(said.result.split_endings.size(), 3u);
    for (const ConstellationEnding& e : said.result.split_endings) EXPECT_NE(e.ending, ArEnding::Fixed) << e.system;
}

TEST(ArWlFallback, ASmallerSetWithRuleLanesOfTwoConstellationsKeepsItsSecondSearch) {
    // As above with a good Galileo lane of the rule beside the bad one: GPS and Galileo are fixed over the rule's lanes.
    std::vector<Lane> lanes = with(kRuleLanes, { "C30", kOnRule, 0.45, 0.15 });
    lanes = with(with(lanes, { "E11", kOnRule }), { "E20", kOffRule, 0.45, 0.15 });
    AmbiguityResolverConfig by_constellation = addsConfig();
    by_constellation.fix_by_constellation    = true;
    ArStageRig off(addsConfig()), on(by_constellation);
    for (double tow = 1000.0; tow < 1120.0; tow += 30.0) {
        step(off, tow, lanes);
        step(on, tow, lanes);
    }
    EXPECT_FALSE(step(off, 1120.0, lanes).result.success);
    const Said said = step(on, 1120.0, lanes);
    ASSERT_TRUE(said.result.success);
    EXPECT_EQ(said.result.ending, ArEnding::FixedSplit);
    EXPECT_EQ(heldBy(said.result), (std::set<std::string>{ "E11", "G02", "G05", "G07" }));
}

TEST(ArWlFallback, AnAcceptedSearchIsNot) {
    const std::vector<Lane> lanes = with(kRuleLanes, { "G20", kOffRule });
    ArStageRig rig(addsConfig());
    ripen(rig, lanes);
    const Said said = step(rig, 1120.0, lanes);
    EXPECT_EQ(heldBy(said.result), (std::set<std::string>{ "G02", "G05", "G07", "G20" }));
    EXPECT_TRUE(said.fallback.empty()) << said.fallback;
    EXPECT_EQ(count(said.text, "NL ambs, ratio="), 1);
}

TEST(ArWlFallback, NorIsOneWithoutALaneOfTheRuleOrWithNoOther) {
    const Lane bad{ "G20", kOffRule, 0.45, 0.15 };
    {
        ArStageRig rig(addsConfig());
        ripen(rig, { bad });
        const Said said = step(rig, 1120.0, { bad });   // every lane is the rounding test's
        EXPECT_FALSE(said.result.success);
        EXPECT_TRUE(said.fallback.empty()) << said.fallback;
        EXPECT_EQ(count(said.text, "NL ambs, ratio="), 1);
    }
    std::vector<Lane> lanes = kRuleLanes;               // every lane is the rule's
    lanes[0].frac    = 0.45;
    lanes[0].sigma_n = 0.15;
    ArStageRig rig(addsConfig());
    ripen(rig, lanes);
    const Said said = step(rig, 1120.0, lanes);
    EXPECT_FALSE(said.result.success);
    EXPECT_EQ(said.result.ending, ArEnding::RatioLow);
    EXPECT_TRUE(said.fallback.empty()) << said.fallback;
}

TEST(ArWlFallback, WhereBothAreRefusedTheSecondOnesEndingAndRatioAreReturned) {
    std::vector<Lane> lanes = with(kRuleLanes, { "G20", kOffRule, 0.45, 0.15 });
    lanes[1].sigma_n = 0.25;   // the rule's own set fails by the success rate
    ArStageRig rig(addsConfig()), alone(ruleConfig());
    ripen(rig, lanes);
    const Said said = step(rig, 1120.0, lanes);
    EXPECT_TRUE(contains(said.fallback, "refused_by=ratio_low")) << said.fallback;
    EXPECT_TRUE(contains(said.fallback, "ending=success_rate")) << said.fallback;
    EXPECT_FALSE(said.result.success);
    EXPECT_EQ(said.result.ending, ArEnding::SuccessRate);
    expectSame(said.result, step(alone, 1120.0, lanes).result);
}

TEST(ArWlFallback, AnyOfTheTestsStartsItAndIsNamed) {
    const struct { Lane lane; bool settle; const char* word; } cases[] = {
        { { "G20", kOffRule, 0.45, 0.15 }, false, "ratio_low" },
        { { "G20", kOffRule, 0.01, 0.25 }, false, "success_rate" },
        { { "G20", kOffRule, 0.25, 0.03 }, false, "pair_test" },
        { { "G20", kOffRule, 0.01, 0.05 }, true, "pair_conditions" },   // new to the settle condition
    };
    for (const auto& k : cases) {
        SCOPED_TRACE(k.word);
        AmbiguityResolverConfig c = addsConfig();
        c.nl_pair_settle_test = k.settle;
        ArStageRig rig(c);
        double shrink = 1.0;   // the settle condition wants falling variances
        const auto lanesNow = [&] {
            std::vector<Lane> lanes = with(kRuleLanes, k.lane);
            for (Lane& l : lanes) l.sigma_n *= shrink;
            shrink *= 0.99;
            return lanes;
        };
        for (double tow = 1000.0; tow < 1120.0; tow += 30.0) step(rig, tow, lanesNow());
        const Said said = step(rig, 1120.0, lanesNow());
        EXPECT_TRUE(contains(said.fallback, std::string("refused_by=") + k.word + " ")) << said.fallback;
        EXPECT_TRUE(contains(said.fallback, "ending=fixed ")) << said.fallback;
        EXPECT_EQ(heldBy(said.result), (std::set<std::string>{ "G02", "G05", "G07" }));
        EXPECT_EQ(rig.resolver->wlRoundingCounters().second.refused_by.at(k.word), 1);
    }
}

TEST(ArWlFallback, ThePhaseCountsAsTheRuleOnceItHasHeld) {
    // G15 is off the rule; the phase says its integer from 1090 on, so it is the rule's own from 1210 on.  G20 is the
    // rounding test's throughout (at 0.15 cycle the phase is silent) and fails the search.
    ArStageRig rig(addsConfig(true));
    for (int k = 0; k < 10; ++k) {
        const double tow = 1000.0 + 30.0 * k;
        std::vector<Lane> lanes = with(kRuleLanes, { "G15", kOffRule, 0.01, tow < 1090.0 ? 0.10 : 0.05 });
        lanes.push_back({ "G20", kOffRule, 0.45, 0.15 });
        const Said said = step(rig, tow, lanes);
        if (tow < 1120.0) {
            EXPECT_TRUE(said.fallback.empty()) << said.fallback;
        } else {
            EXPECT_TRUE(contains(said.fallback, tow < 1210.0 ? "n_all=5 n_rule=3 " : "n_all=5 n_rule=4 ")) << said.fallback;
            EXPECT_EQ(heldBy(said.result).count("G15"), tow < 1210.0 ? 0u : 1u) << tow;
        }
        EXPECT_EQ(heldBy(said.result).count("G20"), 0u);
    }
}

TEST(ArWlFallback, TheNextEpochTriesTheLargerSetFirst) {
    const Lane bad{ "G20", kOffRule, 0.45, 0.15 }, good{ "G20", kOffRule };
    ArStageRig rig(addsConfig());
    ripen(rig, with(kRuleLanes, bad));
    EXPECT_EQ(heldBy(step(rig, 1120.0, with(kRuleLanes, bad)).result).size(), 3u);
    const Said said = step(rig, 1150.0, with(kRuleLanes, good));
    EXPECT_TRUE(said.fallback.empty()) << said.fallback;
    EXPECT_EQ(heldBy(said.result).size(), 4u);
}

TEST(ArWlFallback, TheReleaseListGoesWithTheResult) {
    const std::vector<Lane> lanes = with(with(kRuleLanes, { "G20", kOffRule, 0.45, 0.15 }), { "G27", kOnRule });
    ArStageRig rig(addsConfig());
    ripen(rig, lanes);
    const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / kFL2;
    Access::hold(*rig.resolver, { "G27", "G10", "L1C", "L2W", kFL1, kFL2, l1, l2, 130, 35, {} });   // its wide lane is 30
    const Said said = step(rig, 1120.0, lanes);
    EXPECT_TRUE(contains(said.fallback, "n_all=4 n_rule=3 ")) << said.fallback;   // G27 sits out
    EXPECT_TRUE(said.result.success);
    EXPECT_EQ(said.result.release_satellites, std::vector<std::string>{ "G27" });
}

// ---------------------------------------------------------------------------
// The two histories of the settle condition
// ---------------------------------------------------------------------------

namespace {

/// The rule's lanes at epoch @p k, their variances falling.
std::vector<Lane> ruleLanesAt(int k) {
    std::vector<Lane> out = kRuleLanes;
    for (Lane& l : out) l.sigma_n = 0.05 * std::pow(0.98, k);
    return out;
}

AmbiguityResolverConfig settleConfig() {
    AmbiguityResolverConfig c = addsConfig();
    c.nl_pair_settle_test = true;
    return c;
}

} // namespace

TEST(ArWlFallback, ASecondSearchDoesNotEndTheRunOfALaneItLeavesOut) {
    // G20 comes in at the fourth epoch and is too loose for the success rate until the seventh.  By then the larger set's
    // history has seen it three times: it is settled, and the larger set passes at once.
    ArStageRig rig(settleConfig());
    const double sigma[] = { 0.30, 0.30, 0.30, 0.30, 0.30, 0.28, 0.26, 0.08 };
    for (int k = 0; k < 8; ++k) {
        const Said said = step(rig, 1000.0 + 30.0 * k, with(ruleLanesAt(k), { "G20", kOffRule, 0.01, sigma[k] }));
        EXPECT_EQ(heldBy(said.result).size(), k == 0 ? 0u : k < 7 ? 3u : 4u) << k;   // the first call has no run yet
        EXPECT_EQ(said.fallback.empty(), k < 4 || k == 7) << k << " " << said.fallback;
    }
    EXPECT_EQ(rig.resolver->wlRoundingCounters().second.searches, 3);
}

TEST(ArWlFallback, TheSmallerSetsHistoryIsSteppedAlsoWhenItIsNotSearched) {
    // G15 is the rounding test's up to the sixth epoch and the rule's from the seventh on; the larger set passes at both.
    // At the eighth G20 fails it.  The smaller set has seen G15 once, at the seventh, when it was not searched.
    ArStageRig rig(settleConfig()), alone(ruleConfig(settleConfig()));
    for (int k = 0; k < 9; ++k) {
        std::vector<Lane> lanes = ruleLanesAt(k);
        lanes.push_back({ "G15", k < 7 ? kOffRule : kOnRule, 0.01, 0.05 * std::pow(0.98, k) });
        lanes.push_back({ "G20", kOffRule, 0.01, k < 8 ? 0.05 * std::pow(0.98, k) : 0.30 });
        const Said said = step(rig, 1000.0 + 30.0 * k, lanes);
        const Said rule = step(alone, 1000.0 + 30.0 * k, lanes);
        if (k == 6 || k == 7) EXPECT_EQ(heldBy(said.result).size(), 5u) << k;
        if (k == 7) EXPECT_FALSE(rule.result.success);   // new to the rule's own set
        if (k < 8) continue;
        EXPECT_TRUE(contains(said.fallback, "n_all=5 n_rule=4 refused_by=success_rate")) << said.fallback;
        EXPECT_EQ(heldBy(said.result).size(), 4u);
        expectSame(said.result, rule.result);
    }
}

TEST(ArWlFallback, ALaneKnownToTheLargerSetsHistoryIsNewToTheSmallerOnes) {
    // G15 is the rounding test's up to the sixth epoch and the rule's from the seventh on.  G20 fails the larger set there:
    // the smaller set waits one epoch for G15, as the rule alone would.
    ArStageRig rig(settleConfig()), alone(ruleConfig(settleConfig()));
    for (int k = 0; k < 9; ++k) {
        std::vector<Lane> lanes = ruleLanesAt(k);
        lanes.push_back({ "G15", k < 7 ? kOffRule : kOnRule, 0.01, 0.05 * std::pow(0.98, k) });
        lanes.push_back({ "G20", kOffRule, 0.01, 0.30 });
        const Said said = step(rig, 1000.0 + 30.0 * k, lanes);
        const Said rule = step(alone, 1000.0 + 30.0 * k, lanes);
        if (k < 4) continue;
        EXPECT_TRUE(contains(said.fallback, k == 7 ? "ending=pair_conditions" : "ending=fixed")) << k << said.fallback;
        EXPECT_EQ(heldBy(said.result).size(), k < 7 ? 3u : k == 7 ? 0u : 4u) << k;
        expectSame(said.result, rule.result);
    }
}

TEST(ArWlFallback, OverALongSeriesEverySecondSearchIsTheRulesOwn) {
    std::mt19937 random(20261207);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        AmbiguityResolverConfig c = settleConfig();
        c.wl_branch_check = branch_check;
        ArStageRig rig(c), alone(ruleConfig(c));
        int second = 0, passed = 0, larger = 0, waited = 0;
        const char* const sats[] = { "G02", "G05", "G07", "G15", "G20", "G27" };
        for (int k = 0; k < 240; ++k) {
            const double tow = 1000.0 + 30.0 * k;
            std::vector<Lane> lanes;
            for (int j = 0; j < 6; ++j) {
                if ((k / 11 + 2 * j) % 9 == 0) continue;                         // not there
                const bool off = (k / 13 + j) % 3 == 0;                          // the rounding test's
                const bool bad = off && (k / 5 + j) % 4 < 2;                     // and one that fails the search:
                Lane l{ sats[j], off ? kOffRule : kOnRule };
                if (bad && j == 4) {                                             // by the ratio,
                    l.sigma_n = 0.15 * std::pow(0.999, k);
                    l.frac    = 0.42 + 0.05 * unit(random);
                } else {                                                         // or by the success rate
                    l.sigma_n = bad ? 0.30 * std::pow(0.999, k) : 0.05 * std::pow(0.995, k);
                    l.frac    = 0.05 * l.sigma_n * unit(random);
                }
                lanes.push_back(l);
            }
            const Said said = step(rig, tow, lanes);
            const Said rule = step(alone, tow, lanes);
            if (said.fallback.empty()) {
                if (said.result.success && said.result.num_fixed > rule.result.num_fixed) ++larger;
                continue;
            }
            ++second;
            if (said.result.success) ++passed;
            else if (contains(said.fallback, "ending=pair_conditions")) ++waited;
            expectSame(said.result, rule.result);
        }
        EXPECT_GT(second, 50);
        EXPECT_GT(passed, 20);
        EXPECT_GT(waited, 2);
        EXPECT_GT(larger, 10);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().second.searches, second);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().second.passed, passed);
        EXPECT_EQ(Access::ruleHistoryCalls(*rig.resolver), Access::historyCalls(*alone.resolver));
    }
}

// ---------------------------------------------------------------------------
// The run end
// ---------------------------------------------------------------------------

TEST(ArWlFallback, TheRunEndSaysWhatTheSecondSearchesBrought) {
    ArStageRig rig(addsConfig());
    const Lane bad{ "G20", kOffRule, 0.45, 0.15 }, loose{ "G20", kOffRule, 0.01, 0.25 };
    EXPECT_TRUE(contains(rig.resolver->wlRoundingRunEndLine(),
                         "let in by the odds alone and later contradicted by the phase 0 (0); refused searches repeated over "
                         "the lanes of the rule alone 0, 0 passed: 0 the first set, 0 with a satellite not yet held"))
        << rig.resolver->wlRoundingRunEndLine();
    ripen(rig, with(kRuleLanes, bad));
    step(rig, 1120.0, with(kRuleLanes, bad));                     // the first set
    const ArScene held("G10", { { "G02", 7.0, 4.0 }, { "G05", 5.0, 3.0 }, { "G07", 5.0, 3.0 } }, System::GPS, "L1C", "L2W",
                       kFL1, kFL2, 1e-9);
    Access::census(*rig.resolver, held.pairs, held.P, held.obs);
    ASSERT_EQ(rig.resolver->heldSatellites().size(), 4u);
    step(rig, 1150.0, with(kRuleLanes, loose));                   // the held ones again
    step(rig, 1180.0, with(with(kRuleLanes, bad), { "G30", kOnRule }));   // and one more
    std::vector<Lane> none = with(kRuleLanes, bad);
    none[0].sigma_n = 0.25;
    step(rig, 1210.0, none);                                      // refused again
    EXPECT_TRUE(contains(rig.resolver->wlRoundingRunEndLine(),
                         "refused searches repeated over the lanes of the rule alone 4 (the larger set refused by ratio_low 3, "
                         "success_rate 1), 3 passed: 1 the first set, 1 with a satellite not yet held"))
        << rig.resolver->wlRoundingRunEndLine();
}

TEST(ArWlFallback, AHoldThroughAChangeOfReferenceIsCountedOnceAnEpoch) {
    // G02 and G05 are held, through a reference that is gone: each is two holds from G10, 0.0123 cycle.  The fifth epoch is
    // searched twice.
    AmbiguityResolverConfig c = settleConfig();
    c.nl_pair_held_through_reference = true;
    ArStageRig rig(c);
    for (int k = 0; k < 5; ++k) {
        ArScene s = scene({ { "G02", 0.0, 0.0 }, { "G05", 0.0, 0.0 }, ruleLanesAt(k)[2], { "G20", kOffRule, 0.45, 0.15 } },
                          1000.0 + 30.0 * k);
        for (const int at : { 2, 4 }) s.P.block<2, 2>(at, at) << 1.97e-7, 1.9e-9, 1.9e-9, 1.989e-7;
        EXPECT_EQ(gnss_test::resolve(rig, s).success, k > 0) << k;   // at the first G07 has no run yet
    }
    EXPECT_EQ(rig.resolver->wlRoundingCounters().second.searches, 1);
    EXPECT_TRUE(contains(rig.resolver->pairConditionsRunEndLine(), "; 10 pair-epochs read as held through a change of reference"))
        << rig.resolver->pairConditionsRunEndLine();
}

TEST(ArWlFallback, ALaneOfTheRoundingTestThatThePhaseLaterContradictsIsCounted) {
    // The phase is silent to 1180, then says the neighbour (its N_1 lies on an integer with the wide lane one higher).
    const Lane silent{ "G20", kOffRule, 0.01, 0.10 }, against{ "G20", kOffRule, -0.471, 0.02 };
    const Lane agrees{ "G20", kOffRule, 0.0, 0.02 };
    const struct { Lane after; bool slip; long long epochs; } cases[] = { { against, false, 3 }, { agrees, false, 0 },
                                                                          { against, true, 0 } };
    for (const auto& c : cases) {
        ArStageRig rig(addsConfig(true));
        for (double tow = 1000.0; tow <= 1180.0; tow += 30.0) step(rig, tow, { silent });   // let in at 1120, 1150, 1180
        EXPECT_EQ(rig.resolver->wlRoundingCounters().by_rounding.epochs, 3);
        if (c.slip) Access::restartArc(*rig.resolver, "G20", "L1C");
        for (double tow = 1210.0; tow < 1330.0; tow += 30.0) step(rig, tow, { c.after });
        EXPECT_EQ(rig.resolver->wlRoundingCounters().overruled.epochs, 0);                  // not yet for two minutes
        step(rig, 1330.0, { c.after });
        EXPECT_EQ(rig.resolver->wlRoundingCounters().overruled.epochs, c.epochs);
        step(rig, 1360.0, { c.after });
        EXPECT_EQ(rig.resolver->wlRoundingCounters().overruled.epochs, c.epochs);           // once
        EXPECT_EQ(rig.resolver->wlRoundingCounters().overruled.satellites.size(), c.epochs > 0 ? 1u : 0u);
    }
}

/// All lanes leave for three epochs and come back with new arcs, their variances higher.  The first call back has no run to
/// compare with, the second one measures all of them; compared with the arcs of before they would be refused until their
/// variances were under the old ones.
TEST(ArWlFallback, ARunEndsWhenEveryCandidateLeaves) {
    ArStageRig rig(ruleConfig(settleConfig()));
    const auto lanes = [](double sigma) {
        std::vector<Lane> v;
        for (const char* sat : { "G05", "G09", "G12", "G17", "G20" }) v.push_back({ sat, kOnRule, 0.02 * sigma, sigma });
        return v;
    };
    double tow = 1000.0;
    for (int k = 0; k < 4; ++k, tow += 30.0) step(rig, tow, lanes(0.05 * std::pow(0.9, k)));
    const long long before = Access::historyCalls(*rig.resolver);
    for (int k = 0; k < 3; ++k, tow += 30.0) step(rig, tow, {});
    EXPECT_EQ(Access::historyCalls(*rig.resolver), before + 3) << "calls without a candidate count";
    const Said first  = step(rig, tow, lanes(0.12));
    const Said second = step(rig, tow + 30.0, lanes(0.11));
    EXPECT_TRUE(contains(first.text, "settle_measured=0 settle_no_run=5 ")) << first.text;
    EXPECT_TRUE(contains(second.text, "settle_measured=5 settle_no_run=0 ")) << second.text;
}

// ---------------------------------------------------------------------------
// The keys off
// ---------------------------------------------------------------------------

TEST(ArWlFallback, WithTheKeysOffNothingIsComputed) {
    AmbiguityResolverConfig replaces = settleConfig();
    replaces.wl_rounding_adds = false;
    AmbiguityResolverConfig inert = settleConfig();
    inert.wl_admit_rounding_test = false;
    for (const AmbiguityResolverConfig& c : { ruleConfig(settleConfig()), replaces, inert }) {
        ArStageRig rig(c);
        for (int k = 0; k < 8; ++k) {
            const Said said = step(rig, 1000.0 + 30.0 * k, with(ruleLanesAt(k), { "G20", kOffRule, 0.45, 0.15 }));
            EXPECT_TRUE(said.fallback.empty()) << said.fallback;
            EXPECT_LE(count(said.text, "NL ambs, ratio="), 1);
        }
        EXPECT_GT(Access::historyCalls(*rig.resolver), 0);
        EXPECT_EQ(Access::ruleHistoryCalls(*rig.resolver), 0);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().second.searches, 0);
        if (!c.wl_rounding_adds) EXPECT_FALSE(contains(rig.resolver->wlRoundingRunEndLine(), "repeated"));
    }
}
