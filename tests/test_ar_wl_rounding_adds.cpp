/**
 * @file test_ar_wl_rounding_adds.cpp
 * @brief The wide-lane rounding test added to the rule in force (@c estimation.ambiguity_resolution.wl_rounding_adds).
 *
 * The decision table with the added verdict; then the resolver epoch by epoch: the rule or the test, a lane whose run has
 * not yet held, the phase for and against, and the settle, scope and newcomer tests beside it; then the key.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "filter/FixingGateForms.hpp"
#include "logging/LogManager.hpp"
#include "support/ArPairScene.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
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
using gnss_test::kFL5;
namespace fs = std::filesystem;

namespace {

/// One epoch of a wide lane: time of week [s], float and stated sigma [cycles].
struct Epoch {
    double tow, w, sigma;
};

/// @p n epochs of 30 s at one float and sigma.
std::vector<Epoch> steady(double w, double sigma, int n, double tow = 1000.0) {
    std::vector<Epoch> out;
    for (int k = 0; k < n; ++k) out.push_back({ tow + 30.0 * k, w, sigma });
    return out;
}

/// A float 6 cycles off at 0.5 cycle, then @p n epochs at rest at @p w: the settle test refuses while the jump is in its
/// window of 20 epochs.
std::vector<Epoch> jumped(double w, double sigma, int n) {
    std::vector<Epoch> out = steady(w, sigma, n, 1030.0);
    out.insert(out.begin(), { 1000.0, w + 6.0, 0.5 });
    return out;
}

// Two floats: the cap of 0.40 admits the first (0.36) and refuses the second (0.46); the odds of both are far under 1e-6.
constexpr double kOnRule = 3.06, kOffRule = 3.25;
constexpr double kOnSigma = 0.10, kOffSigma = 0.07;

/// The wide-lane rules of the two-system reference user, with the rounding test added (or, @p adds false, in their place).
AmbiguityResolverConfig addsConfig(bool branch_check, bool adds = true) {
    AmbiguityResolverConfig c;
    c.ar_mode                = 3;
    c.wl_from_float          = true;
    c.nl_iono_free_row       = true;
    c.wl_branch_check        = branch_check;
    c.wl_branch_persist_s    = 120.0;
    c.wl_max_frac            = 0.40;
    c.nl_sigma_floor_cyc     = 0.04;
    c.hold_variance          = 1e-7;
    c.wl_admit_rounding_test = true;
    c.wl_rounding_alpha      = 1e-6;
    c.wl_rounding_adds       = adds;
    return c;
}

/// What the ionosphere-free phase says of a pair: nothing, that round(w) is right, or that its neighbour is.
enum class Phase { Silent, W0, W1 };

/// The pair G08-G10 (or E08-E10) with the wide lane of @p e.  Where the phase speaks (GPS), the N_1 that the
/// ionosphere-free row gives for that wide lane lies on an integer, with a sigma of 0.02 cycle.
ArScene scene(const Epoch& e, Phase phase = Phase::Silent, System sys = System::GPS) {
    const bool   gps = sys == System::GPS;
    const double f2  = gps ? kFL2 : kFL5;
    const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / f2;
    ArScene s(gps ? "G10" : "E10", { { gps ? "G08" : "E08", 100.0 + e.w, 100.0 } }, sys, "L1C", gps ? "L2W" : "L5Q", kFL1, f2,
              e.sigma * e.sigma / (1.0 / (l1 * l1) + 1.0 / (l2 * l2)), e.tow);
    s.P(0, 0) = s.P(1, 1) = 1e-12;   // the reference's two signals
    if (phase != Phase::Silent) {
        // The two rows (w, y) of the states (L1, L2): the wide lane, and the ionosphere-free row with N_1 = y + shift W.
        const double w0 = std::round(e.w);
        const double w_phase = phase == Phase::W0 ? w0 : e.w >= w0 ? w0 + 1.0 : w0 - 1.0;
        const double per_m = (kFL1 + f2) / Constants::SPEED_OF_LIGHT / (kFL1 * kFL1 - f2 * f2);
        const double shift = -f2 / (kFL1 - f2);
        Eigen::Matrix2d rows;
        rows << 1.0 / l1, -1.0 / l2, kFL1 * kFL1 * per_m, -f2 * f2 * per_m;
        const Eigen::Matrix2d inv = rows.inverse();
        s.x.segment<2>(2) = inv * Eigen::Vector2d(e.w, 100.0 - shift * w_phase);
        s.P.block<2, 2>(2, 2) = inv * Eigen::Vector2d(e.sigma * e.sigma, 0.02 * 0.02).asDiagonal() * inv.transpose();
    }
    return s;
}

/// The last line of @p text that has @p word.
std::string lineOf(const std::string& text, const std::string& word) {
    std::istringstream in(text);
    std::string out;
    for (std::string line; std::getline(in, line);)
        if (contains(line, word)) out = line;
    return out;
}

/// What the resolver said of the pair at one epoch.
struct Said {
    bool        admitted{ false };
    std::string round;    ///< The WLROUND line.
    std::string branch;   ///< The WLBRANCH line of the decision.
};

Said step(ArStageRig& rig, const Epoch& e, Phase phase = Phase::Silent, System sys = System::GPS) {
    rig.text.str("");
    gnss_test::resolve(rig, scene(e, phase, sys));
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "WLFLOAT")) << text;
    return { contains(lineOf(text, "WLFLOAT"), "admitted=1"), lineOf(text, "WLROUND"), lineOf(text, " phase=") };
}

/// The epochs of @p series at which the wide lane was admitted.
std::vector<double> admittedAt(ArStageRig& rig, const std::vector<Epoch>& series, Phase phase = Phase::Silent,
                               System sys = System::GPS) {
    std::vector<double> out;
    for (const Epoch& e : series)
        if (step(rig, e, phase, sys).admitted) out.push_back(e.tow);
    return out;
}

/// The times of @p series from @p from on.
std::vector<double> timesFrom(const std::vector<Epoch>& series, double from) {
    std::vector<double> out;
    for (const Epoch& e : series)
        if (e.tow >= from) out.push_back(e.tow);
    return out;
}

/// From here on the user holds a set (three GPS satellites tied at 3e-5 m).
void holdASet(ArStageRig& rig) {
    const ArScene s("G10", { { "G12", 7.0, 4.0 }, { "G27", 5.0, 3.0 } }, System::GPS, "L1C", "L2W", kFL1, kFL2, 1e-9);
    ArWlcStageTestAccess::census(*rig.resolver, s.pairs, s.P, s.obs);
    ASSERT_EQ(rig.resolver->heldSatellites().size(), 3u);
}

} // namespace

// ---------------------------------------------------------------------------
// The decision table
// ---------------------------------------------------------------------------

TEST(ArWlAddsDecision, TheAddedVerdictAdmitsWhereTheRuleDoesNot) {
    WlCodeForm form;
    EXPECT_EQ(decideWlBranch(3.25, 0.07, 0.4, 0.4, 0.02, 0.471, 0.40, form).reason, WlBranchReason::Undecided);
    form.added = true;
    const WlBranchDecision d = decideWlBranch(3.25, 0.07, 0.4, 0.4, 0.02, 0.471, 0.40, form);
    EXPECT_EQ(d.reason, WlBranchReason::Code);
    EXPECT_EQ(d.integer, WlBranchChoice::W0);
    EXPECT_TRUE(d.code_admits);
    EXPECT_FALSE(d.rule_admits);
    EXPECT_FALSE(d.cap_admits);
}

TEST(ArWlAddsDecision, ThePhaseAgainstAnAddedVerdictIsAContradiction) {
    WlCodeForm form;
    form.added = true;
    const WlBranchDecision d = decideWlBranch(3.25, 0.07, 0.4, 0.01, 0.02, 0.471, 0.40, form);   // decisive for W1
    EXPECT_EQ(d.phase, WlBranchChoice::W1);
    EXPECT_EQ(d.reason, WlBranchReason::Contradiction);
    EXPECT_EQ(d.integer, WlBranchChoice::None);
}

TEST(ArWlAddsDecision, TheRulesOwnVerdictIsReportedApart) {
    for (const bool added : { false, true }) {
        WlCodeForm form;
        form.added = added;
        const WlBranchDecision d = decideWlBranch(3.06, 0.10, 0.4, 0.4, 0.02, 0.471, 0.40, form);
        EXPECT_TRUE(d.rule_admits && d.code_admits && d.cap_admits);
    }
    WlCodeForm sigma;   // the sigma rule admits what the cap refuses
    sigma.by_sigma = true;
    const WlBranchDecision d = decideWlBranch(3.25, 0.12, 0.4, 0.4, 0.02, 0.471, 0.40, sigma);
    EXPECT_TRUE(d.rule_admits && d.code_admits);
    EXPECT_FALSE(d.cap_admits);
}

TEST(ArWlAddsDecision, TheReplacingFormReadsTheScaledSigma) {
    WlCodeForm form;
    form.by_rounding    = true;
    form.rounding_alpha = 1e-6;
    EXPECT_TRUE(decideWlBranch(3.1, 0.12, 0.4, 0.4, 0.02, 0.471, 0.40, form).code_admits);
    form.rounding_scale = 2.0;
    const WlBranchDecision d = decideWlBranch(3.1, 0.12, 0.4, 0.4, 0.02, 0.471, 0.40, form);
    EXPECT_FALSE(d.code_admits);
    EXPECT_DOUBLE_EQ(d.p_wrong, wlRoundingFailureProbability(3.1, 0.24));
}

// ---------------------------------------------------------------------------
// Through the resolver: the rule or the test
// ---------------------------------------------------------------------------

TEST(ArWlAddsResolver, WhatTheRuleAdmitsIsAdmittedAtOnce) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        const std::vector<Epoch> s = steady(kOnRule, kOnSigma, 8);
        ArStageRig adds(addsConfig(branch_check));
        EXPECT_EQ(admittedAt(adds, s), timesFrom(s, 1000.0));
        const WlRoundingCounters c = adds.resolver->wlRoundingCounters();
        EXPECT_EQ(c.by_rule.epochs, 4);      // until the test has passed for 120 s
        EXPECT_EQ(c.unripe.epochs, 4);
        EXPECT_EQ(c.by_both.epochs, 4);
        EXPECT_EQ(c.by_rounding.epochs, 0);
        EXPECT_EQ(c.waiting + c.admitted, 0);
        ArStageRig replaces(addsConfig(branch_check, false));
        EXPECT_EQ(admittedAt(replaces, s), timesFrom(s, 1120.0));
        EXPECT_EQ(replaces.resolver->wlRoundingCounters().waiting, 4);
        EXPECT_EQ(replaces.resolver->wlRoundingCounters().unripe.epochs, 0);
    }
}

TEST(ArWlAddsResolver, WhatTheRuleRefusesIsAdmittedOnceTheTestHasPassedForTwoMinutes) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        const std::vector<Epoch> s = steady(kOffRule, kOffSigma, 8);
        ArStageRig adds(addsConfig(branch_check));
        EXPECT_EQ(admittedAt(adds, s), timesFrom(s, 1120.0));
        const WlRoundingCounters c = adds.resolver->wlRoundingCounters();
        EXPECT_EQ(c.by_rounding.epochs, 4);
        EXPECT_EQ(c.by_rounding.satellites, std::set<std::string>{ "G08" });
        EXPECT_EQ(c.unripe.epochs, 4);
        EXPECT_EQ(c.by_rule.epochs + c.by_both.epochs, 0);
        AmbiguityResolverConfig rule = addsConfig(branch_check);
        rule.wl_admit_rounding_test = false;
        ArStageRig alone(rule);
        EXPECT_TRUE(admittedAt(alone, s).empty());
    }
}

TEST(ArWlAddsResolver, AFailedEpochAnotherIntegerOrAGapStartsTheTwoMinutesAnew) {
    std::vector<Epoch> failed = steady(kOffRule, kOffSigma, 10);
    failed[3].sigma = 0.3;
    std::vector<Epoch> other = steady(kOffRule, kOffSigma, 10);
    other[3].w = 4.25;
    std::vector<Epoch> gap = steady(kOffRule, kOffSigma, 10);
    for (std::size_t k = 4; k < gap.size(); ++k) gap[k].tow += 120.0;   // 150 s from the fourth to the fifth
    for (const bool branch_check : { false, true }) {
        for (const auto& s : { failed, other, gap }) {
            ArStageRig rig(addsConfig(branch_check));
            EXPECT_EQ(admittedAt(rig, s), timesFrom(s, s[4].tow + 120.0));
        }
    }
}

TEST(ArWlAddsResolver, WhereTheSigmaRuleIsInForceItIsTheOneAddedTo) {
    for (const bool branch_check : { false, true }) {
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_admit_sigma_test = true;   // |d| <= 2.58 sigma: admits 0.25 at 0.12, refuses it at 0.07
        ArStageRig wide(c);
        const std::vector<Epoch> s = steady(3.25, 0.12, 3);
        EXPECT_EQ(admittedAt(wide, s), timesFrom(s, 1000.0));
        EXPECT_EQ(wide.resolver->wlRoundingCounters().by_rule.epochs, 3);
        ArStageRig narrow(c);
        const std::vector<Epoch> n = steady(3.25, 0.07, 6);
        EXPECT_EQ(admittedAt(narrow, n), timesFrom(n, 1120.0));
        EXPECT_EQ(narrow.resolver->wlRoundingCounters().by_rounding.epochs, 2);
    }
}

TEST(ArWlAddsResolver, TheLinesSayWhichOfTheTwoItWas) {
    ArStageRig rig(addsConfig(true));
    const std::vector<Epoch> s = steady(kOffRule, kOffSigma, 5);
    const Said first = step(rig, s[0]);
    EXPECT_TRUE(contains(first.round, "code=admit cap=refuse run=0.0 ripe=0 decision=none reason=undecided")) << first.round;
    EXPECT_TRUE(contains(first.branch, "code=refuse")) << first.branch;
    for (int k = 1; k < 4; ++k) step(rig, s[k]);
    const Said last = step(rig, s[4]);
    EXPECT_TRUE(contains(last.round, "code=admit cap=refuse run=120.0 ripe=1 decision=w0 reason=code")) << last.round;
    EXPECT_TRUE(contains(last.branch, "code=admit")) << last.branch;
    EXPECT_FALSE(contains(last.round, "scale=")) << last.round;
}

TEST(ArWlAddsResolver, TheRunEndSaysWhatEachAdmitted) {
    ArStageRig rig(addsConfig(true));
    admittedAt(rig, steady(kOffRule, kOffSigma, 6));
    admittedAt(rig, steady(kOnRule, kOnSigma, 5, 5000.0));
    const std::string line = rig.resolver->wlRoundingRunEndLine();
    EXPECT_TRUE(contains(line, "Wide-lane admission by the fixed rule or the rounding failure probability (level 1.0e-06, held "
                               "120 s), in satellite-epochs (satellites): admitted by the rule alone 4 (1), by the odds alone "
                               "2 (1), by both 1 (1); the odds pass and have not yet held 8 (1), have held and are "
                               "contradicted by the phase 0 (0); 11 pair-epochs tested, 11 passed (wl_rounding_adds)")) << line;
    EXPECT_FALSE(contains(line, "scale")) << line;

    ArStageRig replaces(addsConfig(true, false));
    admittedAt(replaces, steady(kOffRule, kOffSigma, 6));
    EXPECT_EQ(replaces.resolver->wlRoundingRunEndLine(),
              "Wide-lane admission by the rounding failure probability (level 1.0e-06, held 120 s): 6 pair-epochs tested, 6 "
              "passed, 4 waiting for the run to hold, 2 admitted (2 of them refused by the fixed rule), 0 refused that the "
              "fixed rule admits (wl_admit_rounding_test)");
}

// ---------------------------------------------------------------------------
// Through the resolver: the phase
// ---------------------------------------------------------------------------

TEST(ArWlAddsResolver, AnUnripeLaneDoesNotBlockADecisionByThePhase) {
    // The phase says W0 from the first epoch; the odds pass from the fourth on.  The phase's two minutes are over at 1120.
    std::vector<Epoch> s = steady(kOffRule, kOffSigma, 9);
    for (int k = 0; k < 3; ++k) s[k].sigma = 0.3;
    ArStageRig adds(addsConfig(true));
    EXPECT_EQ(admittedAt(adds, s, Phase::W0), timesFrom(s, 1120.0));
    EXPECT_EQ(adds.resolver->wlBranchCounters().by_phase, 3);                  // 1120, 1150 and 1180: not yet ripe
    EXPECT_EQ(adds.resolver->wlRoundingCounters().by_rounding.epochs, 2);      // 1210 and 1240
    EXPECT_EQ(adds.resolver->wlRoundingCounters().unripe.epochs, 4);
    ArStageRig replaces(addsConfig(true, false));
    EXPECT_EQ(admittedAt(replaces, s, Phase::W0), timesFrom(s, 1210.0));       // blocked while the code waits
}

TEST(ArWlAddsResolver, ARipeLaneAgainstADecidedPhaseIsAContradiction) {
    ArStageRig rig(addsConfig(true));
    std::vector<std::string> reasons;
    for (const Epoch& e : steady(kOffRule, kOffSigma, 6)) {
        const Said said = step(rig, e, Phase::W1);
        EXPECT_FALSE(said.admitted);
        EXPECT_TRUE(contains(said.branch, "phase=w1")) << said.branch;
        reasons.push_back(said.branch.substr(said.branch.rfind('=') + 1));
    }
    for (std::size_t k = 0; k < reasons.size(); ++k)
        EXPECT_TRUE(contains(reasons[k], k < 4 ? "undecided" : "contradiction")) << k << " " << reasons[k];
    const WlRoundingCounters c = rig.resolver->wlRoundingCounters();
    EXPECT_EQ(c.contradicted.epochs, 2);
    EXPECT_EQ(c.contradicted.satellites, std::set<std::string>{ "G08" });
    EXPECT_EQ(c.by_rule.epochs + c.by_rounding.epochs + c.by_both.epochs, 0);
    EXPECT_EQ(rig.resolver->wlBranchCounters().contradictions, 1);   // an event, as with the rule
}

TEST(ArWlAddsResolver, AContradictionOfTheRuleAloneIsNotCountedAsTheTests) {
    ArStageRig rig(addsConfig(true));
    for (const Epoch& e : steady(kOnRule, kOnSigma, 4)) EXPECT_FALSE(step(rig, e, Phase::W1).admitted);
    EXPECT_EQ(rig.resolver->wlRoundingCounters().contradicted.epochs, 0);
    EXPECT_EQ(rig.resolver->wlRoundingCounters().by_rule.epochs, 0);
    EXPECT_FALSE(step(rig, { 1120, kOnRule, kOnSigma }, Phase::W1).admitted);
    EXPECT_EQ(rig.resolver->wlRoundingCounters().contradicted.epochs, 1);
}

// ---------------------------------------------------------------------------
// Through the resolver: the other tests
// ---------------------------------------------------------------------------

TEST(ArWlAddsResolver, TheSettleTestRefusesTheTestsAdmissionsOnly) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_rounding_settle_test = true;
        {
            ArStageRig rig(c);
            const std::vector<Epoch> s = jumped(kOnRule, kOnSigma, 8);
            EXPECT_EQ(admittedAt(rig, s), timesFrom(s, 1030.0));   // the rule's
            EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused, 8);
            EXPECT_EQ(rig.resolver->wlRoundingCounters().by_rule.epochs, 8);
        }
        ArStageRig rig(c);
        const std::vector<Epoch> s = jumped(kOffRule, kOffSigma, 28);
        // The jump leaves the window of 20 epochs at the 21st (1630), and the run holds 120 s later.
        EXPECT_EQ(admittedAt(rig, s), timesFrom(s, 1750.0));
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused, 20);
    }
}

TEST(ArWlAddsResolver, AnUnsettledLaneIsLeftToThePhase) {
    AmbiguityResolverConfig c = addsConfig(true);
    c.wl_rounding_settle_test = true;
    ArStageRig rig(c);
    const std::vector<Epoch> s = jumped(kOffRule, kOffSigma, 8);
    EXPECT_EQ(admittedAt(rig, s, Phase::W0), timesFrom(s, 1150.0));   // 120 s from 1030, the phase's
    EXPECT_EQ(rig.resolver->wlBranchCounters().by_phase, 4);
}

TEST(ArWlAddsResolver, WhereTheScopeLeavesASignalPairOutTheRuleDecidesAlone) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_rounding_scope = WlRoundingScope::PhaseDecidable;
        ArStageRig rig(c);
        const std::vector<Epoch> off = steady(kOffRule, kOffSigma, 6), on = steady(kOnRule, kOnSigma, 3, 5000.0);
        EXPECT_TRUE(admittedAt(rig, off, Phase::Silent, System::Galileo).empty());
        EXPECT_EQ(admittedAt(rig, on, Phase::Silent, System::Galileo), timesFrom(on, 5000.0));
        EXPECT_EQ(rig.resolver->wlRoundingCounters().tested, 0);
        EXPECT_EQ(admittedAt(rig, off), timesFrom(off, 1120.0));   // GPS: the rule or the test
        const std::string line = rig.resolver->wlRoundingRunEndLine();
        EXPECT_TRUE(contains(line, "E L1C/L5Q half gap 0.026, fixed rule, 3 of 9")) << line;
        EXPECT_TRUE(contains(line, "G L1C/L2W half gap 0.235, fixed rule or rounding test, 2 of 6")) << line;
        ArStageRig all(addsConfig(branch_check));
        EXPECT_EQ(admittedAt(all, off, Phase::Silent, System::Galileo), timesFrom(off, 1120.0));
    }
}

TEST(ArWlAddsResolver, TheNewcomerTestReadsTheTestsAdmissionsLikeAnyOther) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_newcomer_settle_test = true;
        const std::vector<Epoch> s = jumped(kOffRule, kOffSigma, 24);   // ripe from 1150 on, settled from 1630 on
        ArStageRig none(c);
        EXPECT_EQ(admittedAt(none, s, Phase::Silent, System::Galileo), timesFrom(s, 1150.0));
        ArStageRig held(c);
        holdASet(held);
        EXPECT_EQ(admittedAt(held, s, Phase::Silent, System::Galileo), timesFrom(s, 1630.0));
        EXPECT_EQ(held.resolver->wlNewcomerCounters().refused, 16);
        EXPECT_EQ(held.resolver->wlRoundingCounters().by_rounding.epochs, 20);   // the code's word, before it
    }
}

TEST(ArWlAddsResolver, BesideTheSettleTestTheNewcomerTestStaysInForceAndBothReadOneHistory) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_newcomer_settle_test = true;
        c.wl_rounding_settle_test = true;
        ArStageRig rig(c);
        EXPECT_TRUE(rig.resolver->wlNewcomerActive());
        holdASet(rig);
        // The rule admits at once; the newcomer test refuses for the 20 epochs of one window.
        const std::vector<Epoch> s = jumped(kOnRule, kOnSigma, 23);
        EXPECT_EQ(admittedAt(rig, s, Phase::Silent, System::Galileo), timesFrom(s, 1630.0));
        EXPECT_EQ(rig.resolver->wlNewcomerCounters().refused, 20);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused, 20);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_unmeasured, 4);   // the first, and the three after the window
        c.wl_rounding_adds = false;
        EXPECT_FALSE(ArStageRig(c).resolver->wlNewcomerActive());
    }
}

TEST(ArWlAddsResolver, WithoutTheRoundingTestItDoesNothing) {
    for (const bool branch_check : { false, true }) {
        AmbiguityResolverConfig c = addsConfig(branch_check);
        c.wl_admit_rounding_test = false;
        ArStageRig rig(c);
        for (const Epoch& e : steady(kOffRule, kOffSigma, 6)) {
            const Said said = step(rig, e);
            EXPECT_FALSE(said.admitted);
            EXPECT_TRUE(said.round.empty());
        }
        EXPECT_EQ(rig.resolver->wlRoundingCounters().tested, 0);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().unripe.epochs, 0);
    }
}

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

namespace {

struct Loaded {
    GnssConfig  cfg;
    std::string log_text;
    bool        ok{ false };
};

Loaded load(const std::string& ar_body) {
    Loaded out;
    const fs::path dir = gnss_test::tempDir() / "ar_wl_rounding_adds_cfg";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    std::ostringstream text;
    log.getLogger("gnss_config")->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    const fs::path file = dir / "config.json";
    {
        std::ofstream f(file);
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS", "Galileo"] },
                  "estimation": { "ambiguity_resolution": { "mode": 3, "wl_from_float": true, "nl_sigma_floor_cyc": 0.04 )"
          << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

} // namespace

TEST(ArWlAddsConfig, TheDefaultIsOffAndTheLoaderSaysTheTestReplacesTheRule) {
    EXPECT_FALSE(GnssConfig{}.getArWlRoundingAdds());
    EXPECT_FALSE(AmbiguityResolverConfig{}.wl_rounding_adds);
    for (const char* body : { R"(, "wl_admit_rounding_test": true)",
                              R"(, "wl_admit_rounding_test": true, "wl_rounding_adds": false)" }) {
        const Loaded l = load(body);
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_adds);
        EXPECT_FALSE(contains(l.log_text, "wl_rounding_adds")) << l.log_text;
        EXPECT_TRUE(contains(l.log_text, "wl_max_frac is not applied to the code's verdict")) << l.log_text;
    }
}

TEST(ArWlAddsConfig, OnTheLoaderSaysTheRuleOrTheTest) {
    const struct { const char *more, *rule; } cases[] = {
        { "", "the wide-lane code admission is wl_max_frac, or the rounding failure probability at the level 1.0e-06 "
              "(wl_rounding_alpha, apart from min_success_rate), held " },
        { R"(, "wl_admit_sigma_test": true)", "the wide-lane code admission is wl_admit_sigma_test, or the rounding" } };
    for (const auto& c : cases) {
        const Loaded l = load(std::string(R"(, "wl_admit_rounding_test": true, "wl_rounding_alpha": 1e-6, "wl_rounding_adds": true)")
                              + c.more);
        ASSERT_TRUE(l.ok);
        EXPECT_TRUE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_adds);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_receiver_scale);
        EXPECT_TRUE(contains(l.log_text, c.rule)) << l.log_text;
        EXPECT_FALSE(contains(l.log_text, "(wl_admit_rounding_test); ")) << l.log_text;   // the replacing form's line
    }
}

TEST(ArWlAddsConfig, TheScopesLineNamesBothForms) {
    const Loaded l = load(R"(, "wl_admit_rounding_test": true, "wl_rounding_adds": true, "wl_rounding_scope": "phase_decidable",
                              "primary_bands": { "GPS": "12", "Galileo": "15" })");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(contains(l.log_text, "GPS bands 1 and 2: half gap 0.235, fixed rule or rounding test")) << l.log_text;
    EXPECT_TRUE(contains(l.log_text, "Galileo bands 1 and 5: half gap 0.026, fixed rule")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "half gap 0.026, fixed rule or")) << l.log_text;
}

TEST(ArWlAddsConfig, WithoutTheRoundingTestItWarnsAndIsInert) {
    const Loaded l = load(R"(, "wl_rounding_adds": true)");
    ASSERT_TRUE(l.ok);
    EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_adds);
    EXPECT_TRUE(contains(l.log_text, "wl_rounding_adds is INERT without")) << l.log_text;
}

TEST(ArWlAddsConfig, WithALevelThatIsNoProbabilityTheLoaderSaysTheTestAddsNothing) {
    const Loaded l = load(R"(, "wl_admit_rounding_test": true, "wl_rounding_adds": true, "min_success_rate": 1.0)");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(contains(l.log_text, "so the rounding test adds no wide lane")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "the code admits no wide lane alone")) << l.log_text;
}

TEST(ArWlAddsConfig, BesideItTheNewcomerTestIsNotInert) {
    const std::string keys = R"(, "wl_newcomer_settle_test": true, "wl_admit_rounding_test": true, "wl_rounding_settle_test": true)";
    const Loaded with = load(keys + R"(, "wl_rounding_adds": true)");
    ASSERT_TRUE(with.ok);
    EXPECT_TRUE(makeAmbiguityResolverConfig(with.cfg).wl_newcomer_settle_test);
    EXPECT_FALSE(contains(with.log_text, "wl_newcomer_settle_test is INERT")) << with.log_text;
    const Loaded without = load(keys);
    ASSERT_TRUE(without.ok);
    EXPECT_FALSE(makeAmbiguityResolverConfig(without.cfg).wl_newcomer_settle_test);
    EXPECT_TRUE(contains(without.log_text, "wl_newcomer_settle_test is INERT")) << without.log_text;
}
