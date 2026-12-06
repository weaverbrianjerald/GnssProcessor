/**
 * @file test_ar_wl_rounding_scope.cpp
 * @brief The signal pairs the wide-lane rounding test applies to (@c estimation.ambiguity_resolution.wl_rounding_scope).
 *
 * The criterion on the constellations' signal pairs, the two wide-lane paths of the resolver with a GPS and a Galileo
 * pair at one float, and the key with its run-start line.
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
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
using gnss_test::kFL5;
namespace fs = std::filesystem;

namespace {
constexpr double kFloor = 0.04;                    // nl_sigma_floor_cyc of the reference files: the bound is 0.12 cycle
constexpr double kB1I = 1561.098e6, kB3I = 1268.52e6, kE5b = 1207.14e6;
} // namespace

// ---------------------------------------------------------------------------
// The criterion
// ---------------------------------------------------------------------------

TEST(ArWlRoundingScopeCriterion, TheHalfGapOfEachSignalPair) {
    EXPECT_NEAR(wlPhaseHalfGap(kFL1, kFL2), 0.2353, 1e-4);   // s = 60/17 = 3.5294
    EXPECT_NEAR(wlPhaseHalfGap(kFL1, kFL5), 0.0256, 1e-4);   // s = 115/39 = 2.9487, Galileo E1/E5a and GPS L1/L5
    EXPECT_NEAR(wlPhaseHalfGap(kFL1, kE5b), 0.1389, 1e-4);   // s = 118/36 = 3.2778
    EXPECT_NEAR(wlPhaseHalfGap(kB1I, kB3I), 0.1678, 1e-4);   // s = 620/143 = 4.3357
    EXPECT_NEAR(wlPhaseHalfGap(9.0, 7.0), 0.25, 1e-15);      // GLONASS G1/G2, the largest there is
}

TEST(ArWlRoundingScopeCriterion, IsThePhaseGapOfTheWideLaneDecision) {
    // The fraction of N_1 on the ionosphere-free row moves by the gap when the wide lane moves by one cycle.
    for (const auto& [f1, f2] : { std::pair{ kFL1, kFL2 }, { kFL1, kFL5 }, { kFL1, kE5b }, { kB1I, kB3I } }) {
        const double a = 0.1 + 5.0 * f2 / (f1 - f2), b = a + f2 / (f1 - f2);
        const double moved = (b - std::round(b)) - (a - std::round(a));
        EXPECT_NEAR(2.0 * wlPhaseHalfGap(f1, f2), std::abs(moved - std::round(moved)), 1e-9) << f1 << " " << f2;
    }
}

TEST(ArWlRoundingScopeCriterion, TheOrderAndTheUnitOfTheFrequenciesDoNotMatter) {
    EXPECT_DOUBLE_EQ(wlPhaseHalfGap(kFL1, kFL2), wlPhaseHalfGap(kFL2, kFL1));
    EXPECT_NEAR(wlPhaseHalfGap(kFL1, kFL2), wlPhaseHalfGap(1575.42, 1227.60), 1e-12);
}

TEST(ArWlRoundingScopeCriterion, FrequenciesThatMakeNoPairHaveNoGap) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const auto& [a, b] : { std::pair{ kFL1, kFL1 }, { 0.0, kFL1 }, { -1.0, kFL1 }, { 0.0, 0.0 }, { nan, kFL1 } }) {
        EXPECT_EQ(wlPhaseHalfGap(a, b), 0.0) << a << " " << b;
        EXPECT_FALSE(wlPhaseDecidable(a, b, 0.0)) << a << " " << b;
    }
}

TEST(ArWlRoundingScopeCriterion, AtTheReferenceFloorGpsIsInAndGalileoE1E5aIsOut) {
    EXPECT_TRUE(wlPhaseDecidable(kFL1, kFL2, kFloor));
    EXPECT_TRUE(wlPhaseDecidable(kFL1, kE5b, kFloor));
    EXPECT_TRUE(wlPhaseDecidable(kB1I, kB3I, kFloor));
    EXPECT_FALSE(wlPhaseDecidable(kFL1, kFL5, kFloor));
}

TEST(ArWlRoundingScopeCriterion, ReadsTheSignalPairAndNotTheConstellation) {
    // GPS on L1 and L5 has the frequencies of Galileo E1 and E5a, and their verdict; a small enough floor brings both in.
    EXPECT_FALSE(wlPhaseDecidable(nominalCarrierFrequencyOfDigitHz(System::GPS, '1'),
                                  nominalCarrierFrequencyOfDigitHz(System::GPS, '5'), kFloor));
    EXPECT_FALSE(wlPhaseDecidable(nominalCarrierFrequencyOfDigitHz(System::Galileo, '1'),
                                  nominalCarrierFrequencyOfDigitHz(System::Galileo, '5'), kFloor));
    EXPECT_TRUE(wlPhaseDecidable(kFL1, kFL5, 0.005));
    EXPECT_FALSE(wlPhaseDecidable(kFL1, kFL2, 0.08));
}

TEST(ArWlRoundingScopeCriterion, OutOfScopeMeansTheDecisionNeverCallsThePhaseDecisive) {
    // The best phase there can be: on an integer, with nothing but the floor for a sigma.
    const auto phaseOf = [](double f1, double f2) {
        const double gap = 2.0 * wlPhaseHalfGap(f1, f2);
        return decideWlBranch(3.45, 0.14, 0.0, gap, kFloor, gap, 0.40).phase;
    };
    for (const auto& [f1, f2] : { std::pair{ kFL1, kFL2 }, { kFL1, kFL5 }, { kFL1, kE5b }, { kB1I, kB3I } })
        EXPECT_EQ(phaseOf(f1, f2) != WlBranchChoice::None, wlPhaseDecidable(f1, f2, kFloor)) << f1 << " " << f2;
}

// ---------------------------------------------------------------------------
// Through resolveWlConstrained
// ---------------------------------------------------------------------------

namespace {

/// The wide-lane rules as the two-system rows run them, with the rounding test on.
AmbiguityResolverConfig roundingConfig(WlRoundingScope scope, bool branch_check) {
    AmbiguityResolverConfig c;
    c.ar_mode                = 3;
    c.wl_from_float          = true;
    c.nl_iono_free_row       = true;
    c.wl_branch_check        = branch_check;
    c.wl_branch_persist_s    = 120.0;
    c.wl_max_frac            = 0.40;
    c.nl_sigma_floor_cyc     = kFloor;
    c.wl_admit_rounding_test = true;
    c.wl_rounding_scope      = scope;
    return c;
}

/// One GPS L1/L2 and one Galileo E1/E5a pair, each with the float wide lane 3 + @p d at a sigma near @p sigma_w [cycles].
ArScene bothSystems(double d, double sigma_w, double tow) {
    const auto one = [&](System sys, const char* ref, const char* sat, const char* sig_lo, double f_lo) {
        const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / f_lo;
        const double var = sigma_w * sigma_w / (1.0 / (l1 * l1) + 1.0 / (l2 * l2));
        ArScene s(ref, { { sat, 10.3 + d, 7.3 } }, sys, "L1C", sig_lo, kFL1, f_lo, var, tow);
        s.P(0, 0) = s.P(1, 1) = 1e-12;   // the reference's two signals
        return s;
    };
    return gnss_test::joined(one(System::GPS, "G12", "G13", "L2W", kFL2), one(System::Galileo, "E05", "E09", "L5Q", kFL5));
}

/// The WLFLOAT line's verdict for @p sat in the log of one epoch.
bool admitted(const std::string& text, const std::string& sat) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
        if (contains(line, "WLFLOAT") && contains(line, "sat_i=" + sat)) return contains(line, "admitted=1");
    ADD_FAILURE() << "no WLFLOAT line for " << sat << "\n" << text;
    return false;
}

/// The resolver over the epochs @p tow of one scene; the log of the last epoch.
std::string runEpochs(ArStageRig& rig, double d, double sigma_w, const std::vector<double>& tow) {
    for (const double t : tow) {
        rig.text.str("");
        gnss_test::resolve(rig, bothSystems(d, sigma_w, t));
    }
    return rig.logText();
}

const std::vector<double> kPersisted{ 1000.0, 1060.0, 1120.0 };   // the rounding test has held 120 s at the last one

} // namespace

TEST(ArWlRoundingScopeResolver, GalileoKeepsTheFixedRuleWhereItRefuses) {
    // d 0.10 at sigma 0.14: the rounding test admits (P_wrong 1e-9), the fixed rule does not (0.52 > 0.40).
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig all(roundingConfig(WlRoundingScope::All, branch_check));
        const std::string a = runEpochs(all, 0.10, 0.14, kPersisted);
        EXPECT_TRUE(admitted(a, "G13"));
        EXPECT_TRUE(admitted(a, "E09"));

        ArStageRig scoped(roundingConfig(WlRoundingScope::PhaseDecidable, branch_check));
        const std::string s = runEpochs(scoped, 0.10, 0.14, kPersisted);
        EXPECT_TRUE(admitted(s, "G13"));
        EXPECT_FALSE(admitted(s, "E09"));
        EXPECT_TRUE(contains(s, "WLROUND tow=1120.0 sat_i=G13")) << s;
        EXPECT_FALSE(contains(s, "WLROUND tow=1120.0 sat_i=E09")) << s;
        EXPECT_EQ(scoped.resolver->wlRoundingCounters().tested, 3);   // the GPS pair alone
    }
}

TEST(ArWlRoundingScopeResolver, GalileoKeepsTheFixedRuleWhereItAdmitsAndDoesNotWait) {
    // d 0.05 at sigma 0.05: the fixed rule admits at once, the rounding test only after the persistence time.
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig all(roundingConfig(WlRoundingScope::All, branch_check));
        const std::string a = runEpochs(all, 0.05, 0.05, { 1000.0 });
        EXPECT_FALSE(admitted(a, "G13"));
        EXPECT_FALSE(admitted(a, "E09"));

        ArStageRig scoped(roundingConfig(WlRoundingScope::PhaseDecidable, branch_check));
        const std::string s = runEpochs(scoped, 0.05, 0.05, { 1000.0 });
        EXPECT_FALSE(admitted(s, "G13"));
        EXPECT_TRUE(admitted(s, "E09"));
    }
}

TEST(ArWlRoundingScopeResolver, TheSigmaRuleStandsWhereItIsArmed) {
    AmbiguityResolverConfig c = roundingConfig(WlRoundingScope::PhaseDecidable, false);
    c.wl_admit_sigma_test = true;   // d 0.10 is within 2.6 sigma at 0.14 and the neighbour is not
    ArStageRig rig(c);
    EXPECT_TRUE(admitted(runEpochs(rig, 0.10, 0.14, { 1000.0 }), "E09"));
    EXPECT_TRUE(contains(rig.resolver->wlRoundingRunEndLine(), "E L1C/L5Q half gap 0.026, sigma rule, 1 of 1"));
}

TEST(ArWlRoundingScopeResolver, TheRunEndLineGivesEachSignalPairItsRuleAndCounts) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig rig(roundingConfig(WlRoundingScope::PhaseDecidable, branch_check));
        runEpochs(rig, 0.10, 0.14, kPersisted);
        const std::string line = rig.resolver->wlRoundingRunEndLine();
        EXPECT_TRUE(contains(line, "(wl_admit_rounding_test); by signal pair (wl_rounding_scope phase_decidable): "
                                   "E L1C/L5Q half gap 0.026, fixed rule, 0 of 3 pair-epochs admitted by the code; "
                                   "G L1C/L2W half gap 0.235, rounding test, 1 of 3 pair-epochs admitted by the code")) << line;
    }
}

TEST(ArWlRoundingScopeResolver, ScopeAllNamesNoSignalPairAndAnUnarmedTestHasNoScope) {
    EXPECT_EQ(AmbiguityResolverConfig{}.wl_rounding_scope, WlRoundingScope::All);
    ArStageRig all(roundingConfig(WlRoundingScope::All, true));
    runEpochs(all, 0.10, 0.14, kPersisted);
    EXPECT_FALSE(contains(all.resolver->wlRoundingRunEndLine(), "by signal pair"));

    AmbiguityResolverConfig c = roundingConfig(WlRoundingScope::PhaseDecidable, true);
    c.wl_admit_rounding_test = false;
    ArStageRig off(c);
    const std::string text = runEpochs(off, 0.10, 0.14, kPersisted);
    EXPECT_FALSE(admitted(text, "G13"));   // the fixed rule on both
    EXPECT_FALSE(admitted(text, "E09"));
    EXPECT_FALSE(contains(off.resolver->wlRoundingRunEndLine(), "by signal pair"));
}

TEST(ArWlRoundingScopeResolver, WithoutAnErrorFloorEverySignalPairIsInScope) {
    AmbiguityResolverConfig c = roundingConfig(WlRoundingScope::PhaseDecidable, true);
    c.nl_sigma_floor_cyc = 0.0;
    ArStageRig rig(c);
    EXPECT_TRUE(admitted(runEpochs(rig, 0.10, 0.14, kPersisted), "E09"));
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

Loaded load(const std::string& ar_body, const std::string& systems = R"("GPS", "Galileo")") {
    Loaded out;
    const fs::path dir = gnss_test::tempDir() / "ar_wl_rounding_scope_cfg";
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
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": [)" << systems << R"(] },
                  "estimation": { "ambiguity_resolution": { "mode": 3, )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

const std::string kArmed = R"("wl_admit_rounding_test": true, "nl_sigma_floor_cyc": 0.04)";
const std::string kScoped = kArmed + R"(, "wl_rounding_scope": "phase_decidable")";

} // namespace

TEST(ArWlRoundingScopeConfig, TheDefaultIsEverySignalPairAndSaysNothing) {
    EXPECT_EQ(GnssConfig{}.getArWlRoundingScope(), WlRoundingScope::All);
    for (const std::string& body : { kArmed, kArmed + R"(, "wl_rounding_scope": "all")" }) {
        const Loaded l = load(body);
        ASSERT_TRUE(l.ok);
        EXPECT_EQ(makeAmbiguityResolverConfig(l.cfg).wl_rounding_scope, WlRoundingScope::All);
        EXPECT_FALSE(contains(l.log_text, "wl_rounding_scope")) << l.log_text;
    }
}

TEST(ArWlRoundingScopeConfig, TheRunStartLineListsEachSignalPairWithItsGapAndRule) {
    const Loaded l = load(kScoped, R"("GPS", "Galileo", "BeiDou", "GLONASS")");
    ASSERT_TRUE(l.ok);
    EXPECT_EQ(makeAmbiguityResolverConfig(l.cfg).wl_rounding_scope, WlRoundingScope::PhaseDecidable);
    EXPECT_TRUE(contains(l.log_text, "exceeds 3 x nl_sigma_floor_cyc = 0.120 cycle (wl_rounding_scope phase_decidable): "
                                     "GPS bands 1 and 2: half gap 0.235, rounding test; "
                                     "Galileo bands 1 and 5: half gap 0.026, fixed rule; "
                                     "BeiDou bands 2 and 6: half gap 0.168, rounding test")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "GLONASS bands")) << l.log_text;   // it has no primary bands
    EXPECT_FALSE(contains(l.log_text, "has no bound")) << l.log_text;
}

TEST(ArWlRoundingScopeConfig, TheRunStartLineFollowsThePrimaryBandsAndTheConstellationsFixed) {
    const Loaded l = load(kScoped + R"(, "primary_bands": { "GPS": "15", "Galileo": "17" }, "active_systems": ["Galileo"])");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(contains(l.log_text, "phase_decidable): Galileo bands 1 and 7: half gap 0.139, rounding test")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "GPS bands")) << l.log_text;
}

TEST(ArWlRoundingScopeConfig, WithoutAnErrorFloorTheLoaderSaysItIsTheSameAsAll) {
    const Loaded l = load(R"("wl_admit_rounding_test": true, "wl_rounding_scope": "phase_decidable")");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(contains(l.log_text, "without nl_sigma_floor_cyc has no bound")) << l.log_text;
}

TEST(ArWlRoundingScopeConfig, WithoutTheRoundingTestTheKeyIsInert) {
    const Loaded l = load(R"("nl_sigma_floor_cyc": 0.04, "wl_rounding_scope": "phase_decidable")");
    ASSERT_TRUE(l.ok);
    EXPECT_EQ(makeAmbiguityResolverConfig(l.cfg).wl_rounding_scope, WlRoundingScope::All);
    EXPECT_TRUE(contains(l.log_text, "wl_rounding_scope is INERT")) << l.log_text;
    EXPECT_FALSE(contains(l.log_text, "half gap")) << l.log_text;
}

TEST(ArWlRoundingScopeConfig, AnUnknownScopeIsRefused) {
    EXPECT_FALSE(load(kArmed + R"(, "wl_rounding_scope": "GPS")").ok);
}
