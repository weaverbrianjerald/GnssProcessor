/**
 * @file test_ar_wl_rounding_alpha.cpp
 * @brief Unit tests for the level of the wide-lane rounding test, set apart from the
 *        narrow-lane success-rate bar (@c estimation.ambiguity_resolution.wl_rounding_alpha).
 *
 * The level is resolved once, by GnssConfig::getArWlRoundingAlpha: unset, it is
 * 1 - min_success_rate (the coupled form, byte-identical); set, it is used as given and
 * min_success_rate no longer moves it; outside (0, 1) the key is refused with a warning and
 * counts as unset.  The resolved level reaches the resolver's config, the resolver reads that
 * field (its run-end line states it), and the loader's line names where the level came from.
 *
 * Suite name @c ArWlRoundingAlphaTest is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace GnssProcessor {
namespace {

namespace fs = std::filesystem;

struct Loaded {
    GnssConfig  cfg;
    std::string log_text;
    bool        ok{ false };
};

/// Loads a config whose estimation.ambiguity_resolution object is @p ar_body, keeping the
/// config logger's text.
Loaded loadWithLog(const std::string& ar_body, const std::string& tag) {
    Loaded out;
    const fs::path dir = gnss_test::tempDir() / ("ar_wl_rounding_alpha_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    std::ostringstream text;
    log.getLogger("gnss_config")->sinks().push_back(
        std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    const fs::path file = dir / "config.json";
    {
        std::ofstream f(file);
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS"] },
                  "estimation": { "ambiguity_resolution": { )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

/// The resolver's run-end line of the rounding form, built from @p cfg.
std::string runEndLine(const AmbiguityResolverConfig& cfg, const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("ar_wl_rounding_alpha_res_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("ambiguity_resolver");
    log.initialize(dir, LogLevel::Info);
    std::string line;
    {
        const AmbiguityResolver resolver(cfg, log);
        line = resolver.wlRoundingRunEndLine();
    }
    spdlog::drop("ambiguity_resolver");
    return line;
}

} // namespace

TEST(ArWlRoundingAlphaTest, UnsetTheLevelIsOneMinusMinSuccessRate) {
    EXPECT_FALSE(GnssConfig{}.isArWlRoundingAlphaSet());
    EXPECT_DOUBLE_EQ(GnssConfig{}.getArWlRoundingAlpha(), 1.0 - 0.999);
    EXPECT_NEAR(AmbiguityResolverConfig{}.wl_rounding_alpha, 1.0 - AmbiguityResolverConfig{}.min_success_rate, 1e-15);

    for (const double sr : { 0.999, 0.995, 0.99 }) {
        const Loaded l = loadWithLog(R"("mode": 3, "wl_admit_rounding_test": true, "min_success_rate": )" +
                                         std::to_string(sr), "unset");
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(l.cfg.isArWlRoundingAlphaSet());
        // The same expression the call sites used before the key: byte-identical.
        EXPECT_EQ(l.cfg.getArWlRoundingAlpha(), 1.0 - l.cfg.getArMinSuccessRate()) << sr;
        EXPECT_EQ(makeAmbiguityResolverConfig(l.cfg).wl_rounding_alpha, 1.0 - l.cfg.getArMinSuccessRate()) << sr;
        EXPECT_NE(l.log_text.find("(1 - min_success_rate), held 120 s"), std::string::npos) << l.log_text;
    }
}

TEST(ArWlRoundingAlphaTest, SetTheKeyWinsOverMinSuccessRate) {
    for (const double sr : { 0.999, 0.995, 0.99 }) {
        const Loaded l = loadWithLog(R"("mode": 3, "wl_admit_rounding_test": true, "wl_rounding_alpha": 0.001, )"
                                     R"("min_success_rate": )" + std::to_string(sr), "set");
        ASSERT_TRUE(l.ok);
        EXPECT_TRUE(l.cfg.isArWlRoundingAlphaSet());
        EXPECT_DOUBLE_EQ(l.cfg.getArMinSuccessRate(), sr);
        EXPECT_EQ(l.cfg.getArWlRoundingAlpha(), 0.001) << sr;
        const AmbiguityResolverConfig ar = makeAmbiguityResolverConfig(l.cfg);
        EXPECT_EQ(ar.wl_rounding_alpha, 0.001) << sr;
        EXPECT_DOUBLE_EQ(ar.min_success_rate, sr);
        EXPECT_NE(l.log_text.find("level 1.0e-03 (wl_rounding_alpha, apart from min_success_rate), held 120 s"),
                  std::string::npos) << l.log_text;
    }
}

TEST(ArWlRoundingAlphaTest, AValueOutsideTheUnitIntervalIsRefusedAndCountsAsUnset) {
    for (const std::string v : { "0", "1", "-0.01", "1.5" }) {
        const Loaded l = loadWithLog(R"("mode": 3, "wl_admit_rounding_test": true, "min_success_rate": 0.995, )"
                                     R"("wl_rounding_alpha": )" + v, "range");
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(l.cfg.isArWlRoundingAlphaSet()) << v;
        EXPECT_EQ(l.cfg.getArWlRoundingAlpha(), 1.0 - 0.995) << v;
        EXPECT_NE(l.log_text.find("is outside (0, 1); ignored"), std::string::npos) << v << "\n" << l.log_text;
    }
}

TEST(ArWlRoundingAlphaTest, SetWithTheRoundingTestOffIsInertAndSaysSo) {
    const Loaded l = loadWithLog(R"("mode": 3, "wl_rounding_alpha": 0.01)", "inert");
    ASSERT_TRUE(l.ok);
    EXPECT_FALSE(l.cfg.getArWlAdmitRoundingTest());
    EXPECT_TRUE(l.cfg.isArWlRoundingAlphaSet());
    EXPECT_NE(l.log_text.find("read only with wl_admit_rounding_test, which is off"), std::string::npos)
        << l.log_text;
}

TEST(ArWlRoundingAlphaTest, TheResolverReadsTheFieldNotMinSuccessRate) {
    AmbiguityResolverConfig c;
    c.wl_admit_rounding_test = true;
    c.min_success_rate       = 0.99;
    c.wl_rounding_alpha      = 1e-3;
    EXPECT_NE(runEndLine(c, "a").find("(level 1.0e-03, held"), std::string::npos) << runEndLine(c, "a");
    c.min_success_rate  = 0.999;
    c.wl_rounding_alpha = 1e-2;
    EXPECT_NE(runEndLine(c, "b").find("(level 1.0e-02, held"), std::string::npos) << runEndLine(c, "b");
}

} // namespace GnssProcessor
