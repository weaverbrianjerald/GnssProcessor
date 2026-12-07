/**
 * @file test_ar_wl_rounding_settle.cpp
 * @brief The settle test of the wide-lane rounding form (@c estimation.ambiguity_resolution.wl_rounding_settle_test).
 *
 * The statistic alone, then the resolver on wide-lane series epoch by epoch (two of them the floats on which the GPS-only
 * reference user held a wrong integer at SCRZ on 2026 day 144), then the key.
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

#include <Eigen/Dense>

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::kFL1;
using gnss_test::kFL2;
namespace fs = std::filesystem;

namespace {

/// One epoch of a wide lane: time of week [s], float and stated sigma [cycles].
struct Epoch {
    double tow, w, sigma;
};

/// SCRZ, 2026 day 144, G08 against G10: the right integer is -4, the rounding test alone admits -5.
const std::vector<Epoch> kG08{
    { 14490, -8.12, 0.684 }, { 14520, -6.85, 0.567 }, { 14550, -6.45, 0.439 }, { 14580, -6.18, 0.372 },
    { 14610, -5.96, 0.330 }, { 14640, -5.71, 0.300 }, { 14670, -5.45, 0.277 }, { 14700, -5.26, 0.260 },
    { 14730, -5.10, 0.245 }, { 14760, -4.97, 0.233 }, { 14790, -4.89, 0.223 }, { 14820, -4.87, 0.214 },
    { 14850, -4.84, 0.207 }, { 14880, -4.81, 0.200 }, { 14910, -4.78, 0.194 } };

/// SCRZ, 2026 day 144, G02 against G27: the right integer is -8, the rounding test alone admits -9.  The float goes out
/// and comes back.
const std::vector<Epoch> kG02{
    { 18960, -8.44, 0.596 }, { 18990, -9.02, 0.426 }, { 19020, -9.22, 0.352 }, { 19050, -9.35, 0.308 },
    { 19080, -9.37, 0.279 }, { 19110, -9.39, 0.257 }, { 19140, -9.43, 0.241 }, { 19170, -9.43, 0.228 },
    { 19200, -9.42, 0.217 }, { 19230, -9.36, 0.208 }, { 19260, -9.28, 0.200 }, { 19290, -9.15, 0.193 },
    { 19320, -9.09, 0.188 }, { 19350, -9.02, 0.182 }, { 19380, -8.95, 0.178 }, { 19410, -8.88, 0.174 },
    { 19440, -8.84, 0.170 } };

/// A float at @p w whose sigma falls as that of an average, @p n epochs of 30 s.
std::vector<Epoch> steady(double w, int n, double tow = 1000.0) {
    std::vector<Epoch> out;
    for (int k = 0; k < n; ++k) out.push_back({ tow + 30.0 * k, w, 0.5 / std::sqrt(1.0 + k) });
    return out;
}

/// The wide-lane rules of the GPS-only reference user.
AmbiguityResolverConfig roundingConfig(bool settle_test, bool branch_check) {
    AmbiguityResolverConfig c;
    c.ar_mode                 = 3;
    c.wl_from_float           = true;
    c.nl_iono_free_row        = true;
    c.wl_branch_check         = branch_check;
    c.wl_branch_persist_s     = 120.0;
    c.wl_max_frac             = 0.40;
    c.nl_sigma_floor_cyc      = 0.04;
    c.wl_admit_rounding_test  = true;
    c.wl_rounding_alpha       = 1e-3;
    c.wl_rounding_settle_test = settle_test;
    return c;
}

/// The GPS pair G08-G10 with the wide lane of @p e.  With @p n1_sigma, the N_1 that the ionosphere-free row gives for the
/// wide lane round(w) lies on an integer with that sigma [cycles], independent of the wide lane: the phase says W0.
ArScene scene(const Epoch& e, double n1_sigma = 0.0) {
    const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / kFL2;
    ArScene s("G10", { { "G08", 100.0 + e.w, 100.0 } }, System::GPS, "L1C", "L2W", kFL1, kFL2,
              e.sigma * e.sigma / (1.0 / (l1 * l1) + 1.0 / (l2 * l2)), e.tow);
    s.P(0, 0) = s.P(1, 1) = 1e-12;   // the reference's two signals
    if (n1_sigma > 0.0) {
        // The two rows (w, y) of the states (L1, L2): the wide lane, and the ionosphere-free row with N_1 = y + shift W.
        const double per_m = (kFL1 + kFL2) / Constants::SPEED_OF_LIGHT / (kFL1 * kFL1 - kFL2 * kFL2);
        const double shift = -kFL2 / (kFL1 - kFL2);
        Eigen::Matrix2d rows;
        rows << 1.0 / l1, -1.0 / l2, kFL1 * kFL1 * per_m, -kFL2 * kFL2 * per_m;
        const Eigen::Matrix2d inv = rows.inverse();
        s.x.segment<2>(2) = inv * Eigen::Vector2d(e.w, 100.0 - shift * std::round(e.w));
        s.P.block<2, 2>(2, 2) = inv * Eigen::Vector2d(e.sigma * e.sigma, n1_sigma * n1_sigma).asDiagonal() * inv.transpose();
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
    std::string branch;   ///< The WLBRANCH line.
};

Said step(ArStageRig& rig, const Epoch& e, double n1_sigma = 0.0) {
    rig.text.str("");
    gnss_test::resolve(rig, scene(e, n1_sigma));
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "WLFLOAT")) << text;
    return { contains(lineOf(text, "WLFLOAT"), "admitted=1"), lineOf(text, "WLROUND"), lineOf(text, "WLBRANCH") };
}

/// The epochs of @p series at which the wide lane was admitted.
std::vector<double> admittedAt(ArStageRig& rig, const std::vector<Epoch>& series) {
    std::vector<double> out;
    for (const Epoch& e : series)
        if (step(rig, e).admitted) out.push_back(e.tow);
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// The statistic
// ---------------------------------------------------------------------------

TEST(ArWlSettleStatistic, IsTheChangeOverTheRootOfTheFallenVariance) {
    const WlSettleTest t = testWideLaneSettled({ { 5.0, 0.25 } }, { 5.8, 0.09 }, 0.01);
    EXPECT_EQ(t.measured, 1);
    EXPECT_NEAR(t.max_stat, 0.8 / 0.4, 1e-12);
    EXPECT_FALSE(t.refuse);   // 2.0 under 2.58
}

TEST(ArWlSettleStatistic, TheLevelIsTwoSidedAndOfOneComparison) {
    for (const double sign : { -1.0, 1.0 }) {
        EXPECT_FALSE(testWideLaneSettled({ { 0.0, 1.25 } }, { sign * 2.57 * 0.5, 1.0 }, 0.01).refuse);
        EXPECT_TRUE(testWideLaneSettled({ { 0.0, 1.25 } }, { sign * 2.58 * 0.5, 1.0 }, 0.01).refuse);
    }
}

TEST(ArWlSettleStatistic, AnEarlierEpochOfNearlyTheSameVarianceIsNoMeasure) {
    EXPECT_EQ(testWideLaneSettled({ { 0.0, 1.2 } }, { 9.0, 1.0 }, 0.01).measured, 0);
    EXPECT_FALSE(testWideLaneSettled({ { 0.0, 1.2 } }, { 9.0, 1.0 }, 0.01).refuse);
    EXPECT_EQ(testWideLaneSettled({ { 0.0, 0.5 } }, { 9.0, 1.0 }, 0.01).measured, 0);   // the variance has risen
    EXPECT_TRUE(testWideLaneSettled({ { 0.0, 1.25 } }, { 9.0, 1.0 }, 0.01).refuse);
}

TEST(ArWlSettleStatistic, WithoutAnEarlierEpochOrAUsableFloatThePairPasses) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(testWideLaneSettled({}, { 9.0, 1.0 }, 0.01).refuse);
    EXPECT_FALSE(testWideLaneSettled({ { 0.0, 4.0 } }, { nan, 1.0 }, 0.01).refuse);
    EXPECT_FALSE(testWideLaneSettled({ { 0.0, 4.0 } }, { 9.0, 0.0 }, 0.01).refuse);
    EXPECT_FALSE(testWideLaneSettled({ { nan, 4.0 } }, { 9.0, 1.0 }, 0.01).refuse);
}

TEST(ArWlSettleStatistic, AFloatThatGoesOutAndComesBackIsSeen) {
    // Against the oldest epoch alone there is no change at all.
    const std::deque<WlFloatSample> out_and_back{ { 3.0, 1.0 }, { 4.5, 0.5 } };
    EXPECT_FALSE(testWideLaneSettled({ out_and_back.front() }, { 3.0, 0.1 }, 0.01).refuse);
    const WlSettleTest t = testWideLaneSettled(out_and_back, { 3.0, 0.25 }, 0.01);
    EXPECT_EQ(t.measured, 2);
    EXPECT_NEAR(t.max_stat, 1.5 / 0.5, 1e-12);
    EXPECT_TRUE(t.refuse);
}

// ---------------------------------------------------------------------------
// Through resolveWlConstrained
// ---------------------------------------------------------------------------

TEST(ArWlSettleResolver, G08AtScrzIsAdmittedWrongWithoutTheTestAndRefusedWithIt) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig off(roundingConfig(false, branch_check));
        EXPECT_EQ(admittedAt(off, kG08), (std::vector<double>{ 14880, 14910 }));
        ArStageRig on(roundingConfig(true, branch_check));
        EXPECT_TRUE(admittedAt(on, kG08).empty());
        EXPECT_GT(on.resolver->wlRoundingCounters().settle_refused_odds, 0);
        EXPECT_EQ(on.resolver->wlRoundingCounters().admitted, 0);

        ArStageRig as_run(roundingConfig(true, branch_check));   // in the user's run the arc restarts after one epoch
        step(as_run, kG08.front());
        ArWlcStageTestAccess::restartArc(*as_run.resolver, "G08", "L1C");
        EXPECT_TRUE(admittedAt(as_run, { kG08.begin() + 1, kG08.end() }).empty());
    }
}

TEST(ArWlSettleResolver, G02AtScrzIsAdmittedWrongWithoutTheTestAndRefusedWithIt) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig off(roundingConfig(false, branch_check));
        const std::vector<double> wrong = admittedAt(off, kG02);
        ASSERT_FALSE(wrong.empty());
        EXPECT_EQ(wrong.front(), 19410);
        ArStageRig on(roundingConfig(true, branch_check));
        EXPECT_TRUE(admittedAt(on, kG02).empty());
    }
}

TEST(ArWlSettleResolver, TheLineOfARefusalGivesTheStatistic) {
    ArStageRig rig(roundingConfig(true, true));
    Said said;
    for (const Epoch& e : kG08)
        if (e.tow <= 14880) said = step(rig, e);
    // The largest is against the first epoch: 3.31 / sqrt(0.684^2 - 0.200^2) = 5.06.
    EXPECT_TRUE(contains(said.round, " ripe=0 settle=5.06 settle_n=")) << said.round;
    EXPECT_TRUE(contains(said.round, " settled=0 decision=none reason=undecided")) << said.round;
    EXPECT_TRUE(contains(said.branch, "code=admit")) << said.branch;   // the odds' word, as without the key
}

TEST(ArWlSettleResolver, ASteadyFloatIsAdmittedAtTheSameEpochsWithAndWithoutIt) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        const std::vector<Epoch> s = steady(3.1, 30);
        ArStageRig off(roundingConfig(false, branch_check)), on(roundingConfig(true, branch_check));
        const std::vector<double> a = admittedAt(off, s);
        EXPECT_FALSE(a.empty());
        EXPECT_EQ(admittedAt(on, s), a);
        const WlRoundingCounters& c = on.resolver->wlRoundingCounters();
        EXPECT_EQ(c.settle_refused, 0);
        EXPECT_EQ(c.settle_unmeasured, 1);   // the first epoch
        EXPECT_EQ(c.settle_tested, 29);
    }
}

TEST(ArWlSettleResolver, OffNothingIsSaidOrCounted) {
    for (const bool branch_check : { false, true }) {
        ArStageRig rig(roundingConfig(false, branch_check));
        for (const Epoch& e : kG08) EXPECT_FALSE(contains(step(rig, e).round, "settle"));
        const WlRoundingCounters& c = rig.resolver->wlRoundingCounters();
        EXPECT_EQ(c.settle_tested + c.settle_unmeasured + c.settle_refused + c.settle_refused_odds, 0);
        EXPECT_FALSE(contains(rig.resolver->wlRoundingRunEndLine(), "settle"));
    }
}

TEST(ArWlSettleResolver, TheRunEndLineCounts) {
    ArStageRig rig(roundingConfig(true, true));
    for (const Epoch& e : kG08) step(rig, e);
    const WlRoundingCounters& c = rig.resolver->wlRoundingCounters();
    EXPECT_EQ(c.settle_tested + c.settle_unmeasured, static_cast<long long>(kG08.size()));
    const std::string line = rig.resolver->wlRoundingRunEndLine();
    EXPECT_TRUE(contains(line, "; settle test (wl_rounding_settle_test): " + std::to_string(c.settle_tested) +
                                   " pair-epochs tested, " + std::to_string(c.settle_refused) + " refused, " +
                                   std::to_string(c.settle_refused_odds) + " of them passed by the odds, " +
                                   std::to_string(c.settle_unmeasured) + " without")) << line;
}

TEST(ArWlSettleResolver, ASlipOrAResetOfAnyOfTheFourAmbiguitiesStartsAnew) {
    const struct { const char *sat, *signal; } arcs[] = { { "G08", "L1C" }, { "G10", "L1C" }, { "G08", "L2W" }, { "G10", "L2W" } };
    for (const auto& a : arcs) {
        SCOPED_TRACE(std::string(a.sat) + " " + a.signal);
        ArStageRig rig(roundingConfig(true, true));
        step(rig, { 1000, 9.0, 0.5 });
        ArWlcStageTestAccess::restartArc(*rig.resolver, a.sat, a.signal);
        EXPECT_TRUE(contains(step(rig, { 1030, 3.0, 0.1 }).round, "settle=0.00 settle_n=0 settled=1"));
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_unmeasured, 2);
    }
    ArStageRig other(roundingConfig(true, true));   // an arc of another satellite or signal is not the pair's
    step(other, { 1000, 9.0, 0.5 });
    ArWlcStageTestAccess::restartArc(*other.resolver, "G09", "L1C");
    ArWlcStageTestAccess::restartArc(*other.resolver, "G08", "L5Q");
    EXPECT_TRUE(contains(step(other, { 1030, 3.0, 0.1 }).round, "settle_n=1 settled=0"));
}

TEST(ArWlSettleResolver, AGapOverTwoMinutesStartsAnew) {
    ArStageRig at(roundingConfig(true, true));
    step(at, { 1000, 9.0, 0.5 });
    EXPECT_TRUE(contains(step(at, { 1120, 3.0, 0.1 }).round, "settle_n=1 settled=0"));
    ArStageRig over(roundingConfig(true, true));
    step(over, { 1000, 9.0, 0.5 });
    EXPECT_TRUE(contains(step(over, { 1121, 3.0, 0.1 }).round, "settle_n=0 settled=1"));
    ArStageRig back(roundingConfig(true, true));   // the week's end
    step(back, { 604770, 9.0, 0.5 });
    EXPECT_TRUE(contains(step(back, { 0, 3.0, 0.1 }).round, "settle_n=0 settled=1"));
}

TEST(ArWlSettleResolver, AHeldPairIsNotTestedAndItsHistoryEnds) {
    ArStageRig rig(roundingConfig(true, true));
    step(rig, { 1000, 9.0, 0.5 });
    EXPECT_TRUE(contains(step(rig, { 1030, 3.0, 0.002 }).round, "settle=0.00 settle_n=0 settled=1"));   // held
    const WlRoundingCounters& c = rig.resolver->wlRoundingCounters();
    EXPECT_EQ(c.settle_tested + c.settle_unmeasured, 1);   // the first epoch alone
    EXPECT_TRUE(contains(step(rig, { 1060, 5.0, 0.1 }).round, "settle_n=0 settled=1"));                 // released
}

TEST(ArWlSettleResolver, AHeldPairStaysAdmitted) {
    ArStageRig rig(roundingConfig(true, true));
    std::vector<Epoch> s;
    for (int k = 0; k < 10; ++k) s.push_back({ 1000.0 + 30.0 * k, 3.0, 0.002 });
    EXPECT_EQ(admittedAt(rig, s).size(), 6u);   // from 120 s on, as without the test
}

TEST(ArWlSettleResolver, TheWindowIsTheNarrowLanesTwentyEpochs) {
    ArStageRig rig(roundingConfig(true, true));
    step(rig, { 1000, 9.0, 0.5 });
    Said said;
    for (int k = 1; k <= kPairSettleWindowCalls; ++k) said = step(rig, { 1000.0 + 30.0 * k, 3.0, 0.1 });
    EXPECT_TRUE(contains(said.round, "settle_n=1 settled=0")) << said.round;    // the first epoch is the twentieth back
    said = step(rig, { 1000.0 + 30.0 * (kPairSettleWindowCalls + 1), 3.0, 0.1 });
    EXPECT_TRUE(contains(said.round, "settle_n=0 settled=1")) << said.round;
}

TEST(ArWlSettleResolver, TheHistoryIsWrittenAtEpochsTheOddsRefuse) {
    ArStageRig rig(roundingConfig(true, true));
    for (const Epoch& e : kG08) {
        if (e.tow > 14730) break;   // the odds have passed at no epoch yet
        step(rig, e);
    }
    EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_tested, 8);
    EXPECT_GT(rig.resolver->wlRoundingCounters().settle_refused, 0);
    EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused_odds, 0);
}

TEST(ArWlSettleResolver, TheStayBeginsWhenTheFloatHasSettled) {
    // The float moves by 5 sigma at the third epoch and stays: 120 s after it has left the window the pair is admitted.
    ArStageRig rig(roundingConfig(true, true));
    std::vector<Epoch> s{ { 1000, 9.0, 0.5 } };
    for (int k = 1; k <= 40; ++k) s.push_back({ 1000.0 + 30.0 * k, 3.0, 0.1 });
    const std::vector<double> a = admittedAt(rig, s);
    ASSERT_FALSE(a.empty());
    EXPECT_EQ(a.front(), 1000.0 + 30.0 * (kPairSettleWindowCalls + 1) + 120.0);
}

TEST(ArWlSettleResolver, ThePhaseStillDecidesWhereTheFloatHasNotSettled) {
    // Where the phase is decisive for W0 over the persistence time, it decides W0 as it does where the odds refuse.
    ArStageRig rig(roundingConfig(true, true));
    step(rig, { 1000, 9.0, 0.5 });
    Said said;
    for (int k = 1; k <= 5; ++k) {
        said = step(rig, { 1000.0 + 30.0 * k, 3.1, 0.1 }, 0.02);
        ASSERT_TRUE(contains(said.round, "settled=0")) << said.round;
        ASSERT_TRUE(contains(said.branch, "phase=w0")) << said.branch;
        EXPECT_EQ(said.admitted, k == 5) << said.branch;   // 120 s of a decisive phase
    }
    EXPECT_TRUE(contains(said.branch, "decision=w0 reason=phase_w0")) << said.branch;
    EXPECT_EQ(rig.resolver->wlRoundingCounters().admitted, 0);   // not the code's
    EXPECT_EQ(rig.resolver->wlBranchCounters().by_phase, 1);
}

TEST(ArWlSettleResolver, APairOutsideTheRoundingScopeIsNotTested) {
    AmbiguityResolverConfig c = roundingConfig(true, true);
    c.wl_rounding_scope  = WlRoundingScope::PhaseDecidable;
    c.nl_sigma_floor_cyc = 0.08;   // GPS L1/L2 is then out of scope: its half gap 0.235 is under 0.24
    ArStageRig rig(c);
    step(rig, { 1000, 9.0, 0.5 });
    EXPECT_TRUE(step(rig, { 1030, 3.0, 0.1 }).round.empty());
    EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_tested, 0);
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
    const fs::path dir = gnss_test::tempDir() / "ar_wl_rounding_settle_cfg";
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
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS"] },
                  "estimation": { "ambiguity_resolution": { "mode": 3, )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

} // namespace

TEST(ArWlSettleConfig, TheDefaultIsOffAndSaysNothing) {
    EXPECT_FALSE(GnssConfig{}.getArWlRoundingSettleTest());
    EXPECT_FALSE(AmbiguityResolverConfig{}.wl_rounding_settle_test);
    for (const char* body : { R"("wl_admit_rounding_test": true)",
                              R"("wl_admit_rounding_test": true, "wl_rounding_settle_test": false)" }) {
        const Loaded l = load(body);
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_settle_test);
        EXPECT_FALSE(contains(l.log_text, "wl_rounding_settle_test")) << l.log_text;
    }
}

TEST(ArWlSettleConfig, WithTheRoundingTestItIsOnAndTheLoaderSaysSo) {
    const Loaded l = load(R"("wl_admit_rounding_test": true, "wl_rounding_settle_test": true)");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_settle_test);
    EXPECT_TRUE(contains(l.log_text, "each of its last 20 epochs")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "INERT")) << l.log_text;
}

TEST(ArWlSettleConfig, TheKeyAloneWarnsAndIsInert) {
    const Loaded l = load(R"("wl_rounding_settle_test": true)");
    ASSERT_TRUE(l.ok);
    EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_settle_test);
    EXPECT_TRUE(contains(l.log_text, "wl_rounding_settle_test is INERT")) << l.log_text;
}
