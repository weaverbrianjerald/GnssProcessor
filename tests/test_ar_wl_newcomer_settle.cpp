/**
 * @file test_ar_wl_newcomer_settle.cpp
 * @brief The settle test for a newcomer's wide lane (@c estimation.ambiguity_resolution.wl_newcomer_settle_test).
 *
 * The resolver on wide-lane series epoch by epoch, with and without a set held.  One series is the float on which the
 * two-system reference user took a wrong integer at SCRZ on 2026 day 155, one epoch after it held its first set.  The
 * statistic itself is tested in test_ar_wl_rounding_settle.cpp.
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

/// SCRZ, 2026 day 155, E23 against E21: the right integer is 11; the cap of 0.40 cycle admits 12 at the last three
/// epochs.  The user held its first set from 351540 on.
const std::vector<Epoch> kE23{
    { 350640, 11.0783, 0.7204 }, { 350670, 11.4651, 0.5084 }, { 350700, 11.3313, 0.4142 }, { 350730, 11.1259, 0.3580 },
    { 350760, 11.0980, 0.3195 }, { 350790, 11.1905, 0.2911 }, { 350820, 11.2446, 0.2689 }, { 350850, 11.2585, 0.2510 },
    { 350880, 11.3174, 0.2361 }, { 350910, 11.3933, 0.2235 }, { 350940, 11.4812, 0.2126 }, { 350970, 11.5536, 0.2031 },
    { 351000, 11.5948, 0.1947 }, { 351030, 11.6130, 0.1872 }, { 351060, 11.5916, 0.1804 }, { 351090, 11.5889, 0.1743 },
    { 351120, 11.5887, 0.1687 }, { 351150, 11.6021, 0.1636 }, { 351180, 11.6207, 0.1588 }, { 351210, 11.6423, 0.1544 },
    { 351240, 11.7141, 0.1504 }, { 351270, 11.8158, 0.1466 }, { 351300, 11.9044, 0.1430 }, { 351330, 11.9686, 0.1397 },
    { 351360, 12.0314, 0.1365 }, { 351390, 12.0980, 0.1336 }, { 351420, 12.1293, 0.1308 }, { 351450, 12.1180, 0.1281 },
    { 351480, 12.1094, 0.1256 }, { 351510, 12.0906, 0.1232 }, { 351540, 12.0164, 0.1189 }, { 351570, 11.9903, 0.1167 },
    { 351600, 11.9524, 0.1148 } };
const std::vector<double> kE23Wrong{ 351540, 351570, 351600 };
constexpr double kFirstSet = 351540;

/// A float 6 cycles off at 0.5 cycle, then at rest at 0.1 cycle, where the cap admits it: the change is 12 of its sigmas.
std::vector<Epoch> jumped(int n, double tow = 1000.0) {
    std::vector<Epoch> out{ { tow, 9.0, 0.5 } };
    for (int k = 1; k <= n; ++k) out.push_back({ tow + 30.0 * k, 3.0, 0.1 });
    return out;
}

/// The wide-lane rules of the two-system reference user.
AmbiguityResolverConfig newcomerConfig(bool newcomer_test, bool branch_check = true) {
    AmbiguityResolverConfig c;
    c.ar_mode                 = 3;
    c.wl_from_float           = true;
    c.nl_iono_free_row        = true;
    c.wl_branch_check         = branch_check;
    c.wl_branch_persist_s     = 120.0;
    c.wl_max_frac             = 0.40;
    c.nl_sigma_floor_cyc      = 0.04;
    c.hold_variance           = 1e-7;
    c.wl_newcomer_settle_test = newcomer_test;
    return c;
}

/// A satellite pair and its two signals.
struct PairOf {
    std::string sat{ "E23" }, ref{ "E21" };
    System      sys{ System::Galileo };
    std::string sig_hi{ "L1C" }, sig_lo{ "L5Q" };
    double      f_hi{ kFL1 }, f_lo{ kFL5 };
};
const PairOf kE1E5a{};
const PairOf kL1L2{ "G08", "G10", System::GPS, "L1C", "L2W", kFL1, kFL2 };
const PairOf kL1L5{ "G08", "G10", System::GPS, "L1C", "L5Q", kFL1, kFL5 };

ArScene scene(const Epoch& e, const PairOf& p) {
    const double l1 = Constants::SPEED_OF_LIGHT / p.f_hi, l2 = Constants::SPEED_OF_LIGHT / p.f_lo;
    ArScene s(p.ref, { { p.sat, 100.0 + e.w, 100.0 } }, p.sys, p.sig_hi, p.sig_lo, p.f_hi, p.f_lo,
              e.sigma * e.sigma / (1.0 / (l1 * l1) + 1.0 / (l2 * l2)), e.tow);
    s.P(0, 0) = s.P(1, 1) = 1e-12;   // the reference's two signals
    return s;
}

/// From here on the user holds a set (three GPS satellites tied at 3e-5 m), or none.
void holdASet(ArStageRig& rig, bool held = true) {
    const ArScene s("G10", { { "G08", 7.0, 4.0 }, { "G27", 5.0, 3.0 } }, System::GPS, "L1C", "L2W", kFL1, kFL2,
                    held ? 1e-9 : 1.0);
    ArWlcStageTestAccess::census(*rig.resolver, s.pairs, s.P, s.obs);
    ASSERT_EQ(rig.resolver->heldSatellites().size(), held ? 3u : 0u);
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
    std::string newcomer;   ///< The WLNEWCOMER line.
    std::string branch;     ///< The WLBRANCH line.
};

Said step(ArStageRig& rig, const Epoch& e, const PairOf& p = kE1E5a) {
    rig.text.str("");
    gnss_test::resolve(rig, scene(e, p));
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "WLFLOAT")) << text;
    return { contains(lineOf(text, "WLFLOAT"), "admitted=1"), lineOf(text, "WLNEWCOMER"), lineOf(text, "WLBRANCH") };
}

/// The epochs of @p series at which the wide lane was admitted.  The set is held from @p set_from on.
std::vector<double> admittedAt(ArStageRig& rig, const std::vector<Epoch>& series, double set_from,
                               const PairOf& p = kE1E5a) {
    std::vector<double> out;
    for (const Epoch& e : series) {
        if (e.tow == set_from) holdASet(rig);
        if (step(rig, e, p).admitted) out.push_back(e.tow);
    }
    return out;
}

constexpr double kNever = -1.0;

} // namespace

// ---------------------------------------------------------------------------
// Through resolveWlConstrained
// ---------------------------------------------------------------------------

TEST(ArWlNewcomerResolver, E23AtScrzIsAdmittedWrongWithoutTheTestAndRefusedWithIt) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig off(newcomerConfig(false, branch_check));
        EXPECT_EQ(admittedAt(off, kE23, kFirstSet), kE23Wrong);
        ArStageRig on(newcomerConfig(true, branch_check));
        EXPECT_TRUE(admittedAt(on, kE23, kFirstSet).empty());
        EXPECT_EQ(on.resolver->wlNewcomerCounters().tested, 3);
        EXPECT_EQ(on.resolver->wlNewcomerCounters().refused, 3);
    }
}

TEST(ArWlNewcomerResolver, TheLineOfARefusalGivesTheStatistic) {
    ArStageRig rig(newcomerConfig(true));
    const std::vector<std::string> want{ "settle=3.80", "settle=3.44", "settle=3.02" };
    std::vector<std::string> lines;
    for (const Epoch& e : kE23) {
        if (e.tow == kFirstSet) holdASet(rig);
        const Said said = step(rig, e);
        if (!said.newcomer.empty()) {
            lines.push_back(said.newcomer);
            EXPECT_TRUE(contains(said.branch, "decision=w0 reason=code")) << said.branch;   // the rule's own word
        }
    }
    ASSERT_EQ(lines.size(), want.size());
    for (std::size_t k = 0; k < want.size(); ++k) {
        EXPECT_TRUE(contains(lines[k], "sat_i=E23 sat_ref=E21 sig_hi=L1C sig_lo=L5Q")) << lines[k];
        EXPECT_TRUE(contains(lines[k], want[k])) << lines[k];
        EXPECT_TRUE(contains(lines[k], "decision=refuse")) << lines[k];
    }
}

TEST(ArWlNewcomerResolver, BeforeASetIsHeldNothingIsRefused) {
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig rig(newcomerConfig(true, branch_check));
        EXPECT_EQ(admittedAt(rig, kE23, kNever), kE23Wrong);
        const WlNewcomerCounters& c = rig.resolver->wlNewcomerCounters();
        EXPECT_EQ(c.tested + c.refused, 0);
        EXPECT_TRUE(c.satellites.empty());
    }
}

TEST(ArWlNewcomerResolver, OnceTheSetIsLostNothingIsRefused) {
    ArStageRig rig(newcomerConfig(true));
    const std::vector<Epoch> s = jumped(3);
    step(rig, s[0]);
    holdASet(rig);
    EXPECT_FALSE(step(rig, s[1]).admitted);
    holdASet(rig, false);
    EXPECT_TRUE(step(rig, s[2]).admitted);
    holdASet(rig);
    EXPECT_FALSE(step(rig, s[3]).admitted);
    EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 2);
    EXPECT_EQ(rig.resolver->wlNewcomerCounters().refused, 2);
    EXPECT_TRUE(rig.resolver->wlNewcomerCounters().satellites.at("E23"));   // admitted after its first refusal
}

TEST(ArWlNewcomerResolver, ASettledFloatIsAdmittedAtTheSameEpochsWithAndWithoutIt) {
    std::vector<Epoch> s;   // a float whose sigma falls as that of an average
    for (int k = 0; k < 30; ++k) s.push_back({ 1000.0 + 30.0 * k, 3.1, 0.5 / std::sqrt(1.0 + k) });
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig off(newcomerConfig(false, branch_check)), on(newcomerConfig(true, branch_check));
        const std::vector<double> a = admittedAt(off, s, 1000.0);
        EXPECT_FALSE(a.empty());
        EXPECT_EQ(admittedAt(on, s, 1000.0), a);
        EXPECT_EQ(on.resolver->wlNewcomerCounters().tested, static_cast<long long>(a.size()));
        EXPECT_EQ(on.resolver->wlNewcomerCounters().refused, 0);
    }
}

TEST(ArWlNewcomerResolver, ARefusedNewcomerIsAskedAtEveryEpochAndAdmittedOnceItHasSettled) {
    // The jump leaves the window of 20 epochs at the 21st.
    ArStageRig rig(newcomerConfig(true));
    const std::vector<Epoch> s = jumped(kPairSettleWindowCalls + 3);
    const std::vector<double> a = admittedAt(rig, s, 1000.0);
    EXPECT_EQ(a, (std::vector<double>{ 1630, 1660, 1690 }));
    const WlNewcomerCounters& c = rig.resolver->wlNewcomerCounters();
    EXPECT_EQ(c.refused, kPairSettleWindowCalls);
    EXPECT_EQ(c.tested, kPairSettleWindowCalls + 3);
    ASSERT_EQ(c.satellites.count("E23"), 1u);
    EXPECT_TRUE(c.satellites.at("E23"));
    EXPECT_TRUE(contains(rig.resolver->wlNewcomerRunEndLine(),
                         "23 satellite-epochs tested, 20 refused; 1 satellites refused at least once, 1 of them admitted "
                         "later, 0 never (wl_newcomer_settle_test)")) << rig.resolver->wlNewcomerRunEndLine();
}

TEST(ArWlNewcomerResolver, TheAdmissionAfterARefusalIsSaidOnce) {
    ArStageRig rig(newcomerConfig(true));
    std::vector<std::string> admit;
    for (const Epoch& e : jumped(kPairSettleWindowCalls + 3)) {
        if (e.tow == 1000.0) holdASet(rig);
        const std::string line = step(rig, e).newcomer;
        if (contains(line, "decision=admit")) admit.push_back(line);
    }
    ASSERT_EQ(admit.size(), 1u);
    EXPECT_TRUE(contains(admit[0], "tow=1630.0 sat_i=E23")) << admit[0];
}

TEST(ArWlNewcomerResolver, ASatelliteNeverAdmittedIsNamedAtTheRunEnd) {
    ArStageRig rig(newcomerConfig(true));
    admittedAt(rig, kE23, kFirstSet);
    PairOf other = kE1E5a;
    other.sat = "E07";
    admittedAt(rig, jumped(2, 352000.0), kNever, other);
    EXPECT_TRUE(contains(rig.resolver->wlNewcomerRunEndLine(),
                         "5 satellite-epochs tested, 5 refused; 2 satellites refused at least once, 0 of them admitted "
                         "later, 2 never: E07 E23 (wl_newcomer_settle_test)")) << rig.resolver->wlNewcomerRunEndLine();
}

TEST(ArWlNewcomerResolver, APairWhoseNarrowLaneTellsAWrongWideLaneIsLeftAlone) {
    ArStageRig gps(newcomerConfig(true));
    EXPECT_EQ(admittedAt(gps, jumped(5), 1000.0, kL1L2).size(), 5u);
    EXPECT_EQ(gps.resolver->wlNewcomerCounters().tested, 0);

    AmbiguityResolverConfig fine = newcomerConfig(true);   // half the Galileo gap is 0.026 cycle
    fine.nl_sigma_floor_cyc = 0.005;
    ASSERT_TRUE(wlPhaseDecidable(kFL1, kFL5, fine.nl_sigma_floor_cyc));
    ArStageRig galileo(fine);
    EXPECT_EQ(admittedAt(galileo, jumped(5), 1000.0).size(), 5u);
    EXPECT_EQ(galileo.resolver->wlNewcomerCounters().tested, 0);
}

TEST(ArWlNewcomerResolver, TheScopeIsThePropertyNotTheConstellation) {
    ASSERT_FALSE(wlPhaseDecidable(kFL1, kFL5, 0.04));
    ArStageRig rig(newcomerConfig(true));   // GPS on L1 and L5, the frequencies of E1 and E5a
    EXPECT_TRUE(admittedAt(rig, jumped(5), 1000.0, kL1L5).empty());
    EXPECT_EQ(rig.resolver->wlNewcomerCounters().refused, 5);
}

TEST(ArWlNewcomerResolver, AHeldPairIsNotTested) {
    ArStageRig rig(newcomerConfig(true));
    holdASet(rig);
    step(rig, { 1000, 9.0, 0.5 });
    EXPECT_TRUE(step(rig, { 1030, 3.0, 0.002 }).admitted);
    EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 0);
}

TEST(ArWlNewcomerResolver, ASlipOrAResetOfAnyOfTheFourAmbiguitiesStartsAnew) {
    const struct { const char *sat, *signal; } arcs[] = { { "E23", "L1C" }, { "E21", "L1C" }, { "E23", "L5Q" }, { "E21", "L5Q" } };
    for (const auto& a : arcs) {
        SCOPED_TRACE(std::string(a.sat) + " " + a.signal);
        ArStageRig rig(newcomerConfig(true));
        holdASet(rig);
        step(rig, { 1000, 9.0, 0.5 });
        ArWlcStageTestAccess::restartArc(*rig.resolver, a.sat, a.signal);
        EXPECT_TRUE(step(rig, { 1030, 3.0, 0.1 }).admitted);   // no earlier epoch to compare with
        EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 1);
    }
}

TEST(ArWlNewcomerResolver, BesideTheRoundingSettleTestEachPairIsReadByOneOfTheTwo) {
    AmbiguityResolverConfig c = newcomerConfig(true);
    c.wl_admit_rounding_test  = true;
    c.wl_rounding_alpha       = 1e-3;
    c.wl_rounding_settle_test = true;
    c.wl_rounding_scope       = WlRoundingScope::PhaseDecidable;
    {
        ArStageRig rig(c);
        EXPECT_TRUE(rig.resolver->wlNewcomerActive());
        EXPECT_TRUE(admittedAt(rig, jumped(5), 1000.0).empty());         // Galileo: the cap, then the newcomer test
        EXPECT_EQ(rig.resolver->wlNewcomerCounters().refused, 5);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_tested, 0);
        EXPECT_TRUE(admittedAt(rig, jumped(5, 2000.0), kNever, kL1L2).empty());   // GPS: the rounding test's
        EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 5);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_tested, 5);
        EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused, 5);
    }
    c.wl_rounding_scope = WlRoundingScope::All;   // there every pair is read already
    ArStageRig rig(c);
    EXPECT_FALSE(rig.resolver->wlNewcomerActive());
    EXPECT_TRUE(admittedAt(rig, jumped(5), 1000.0).empty());
    EXPECT_EQ(rig.resolver->wlRoundingCounters().settle_refused, 5);
    EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 0);
}

TEST(ArWlNewcomerResolver, OffNothingIsSaidOrCounted) {
    for (const bool branch_check : { false, true }) {
        ArStageRig rig(newcomerConfig(false, branch_check));
        EXPECT_FALSE(rig.resolver->wlNewcomerActive());
        for (const Epoch& e : kE23) {
            if (e.tow == kFirstSet) holdASet(rig);
            EXPECT_TRUE(step(rig, e).newcomer.empty());
        }
        EXPECT_EQ(rig.resolver->wlNewcomerCounters().tested, 0);
        EXPECT_TRUE(rig.resolver->wlNewcomerCounters().satellites.empty());
    }
}

TEST(ArWlNewcomerResolver, WithoutTheFloatWideLaneItIsNotInForce) {
    AmbiguityResolverConfig c = newcomerConfig(true, false);
    c.wl_from_float = false;
    ArStageRig rig(c);
    EXPECT_FALSE(rig.resolver->wlNewcomerActive());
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
    const fs::path dir = gnss_test::tempDir() / "ar_wl_newcomer_settle_cfg";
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
                  "estimation": { "ambiguity_resolution": { "mode": 3, )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

} // namespace

TEST(ArWlNewcomerConfig, TheDefaultIsOffAndSaysNothing) {
    EXPECT_FALSE(GnssConfig{}.getArWlNewcomerSettleTest());
    EXPECT_FALSE(AmbiguityResolverConfig{}.wl_newcomer_settle_test);
    for (const char* body : { R"("wl_from_float": true, "nl_sigma_floor_cyc": 0.04)",
                              R"("wl_from_float": true, "nl_sigma_floor_cyc": 0.04, "wl_newcomer_settle_test": false)" }) {
        const Loaded l = load(body);
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_newcomer_settle_test);
        EXPECT_FALSE(contains(l.log_text, "wl_newcomer_settle_test")) << l.log_text;
    }
}

TEST(ArWlNewcomerConfig, WithTheFloatWideLaneAndAFloorItIsOnAndTheLoaderSaysSo) {
    for (const char* more : { "", R"(, "wl_admit_rounding_test": true, "wl_rounding_settle_test": true,
                                       "wl_rounding_scope": "phase_decidable")" }) {
        const Loaded l = load(std::string(R"("wl_from_float": true, "nl_sigma_floor_cyc": 0.04, "wl_newcomer_settle_test": true)") + more);
        ASSERT_TRUE(l.ok);
        EXPECT_TRUE(makeAmbiguityResolverConfig(l.cfg).wl_newcomer_settle_test);
        EXPECT_TRUE(contains(l.log_text, "0.120 cycle")) << l.log_text;
        EXPECT_FALSE(contains(l.log_text, "wl_newcomer_settle_test is INERT")) << l.log_text;
    }
}

TEST(ArWlNewcomerConfig, WhereItHasNothingToReadItWarnsAndIsInert) {
    const struct { const char *body, *why; } cases[] = {
        { R"("nl_sigma_floor_cyc": 0.04)", "without estimation.ambiguity_resolution.wl_from_float" },
        { R"("wl_from_float": true)", "without estimation.ambiguity_resolution.nl_sigma_floor_cyc" },
        { R"("wl_from_float": true, "nl_sigma_floor_cyc": 0.04, "wl_admit_rounding_test": true, "wl_rounding_settle_test": true)",
          "where estimation.ambiguity_resolution.wl_rounding_settle_test reads every signal pair" } };
    for (const auto& c : cases) {
        SCOPED_TRACE(c.why);
        const Loaded l = load(std::string(R"("wl_newcomer_settle_test": true, )") + c.body);
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_newcomer_settle_test);
        EXPECT_TRUE(contains(l.log_text, "wl_newcomer_settle_test is INERT")) << l.log_text;
        EXPECT_TRUE(contains(l.log_text, c.why)) << l.log_text;
    }
}
