/**
 * @file test_known_config_keys.cpp
 * @brief The settings the program knows, those without their main switch, and the old short names (KnownConfigKeys.hpp).
 *
 * The table is generated from the loader's source.  One case reads that source and fails when the table lags behind it:
 * then scripts/gen_known_keys.py has to run again.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/GnssConfigJsonHelpers.hpp"
#include "config/KnownConfigKeys.hpp"
#include "logging/LogManager.hpp"
#include "support/ReferenceConfigCache.hpp"
#include "support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using Names = std::vector<std::string>;
using Pairs = std::vector<std::pair<std::string, std::string>>;

std::string readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}

/// A receiver's file with @p processing inside its section, loaded; the load must succeed.
GnssConfig loaded(const std::string& tag, const std::string& processing) {
    const fs::path p = gnss_test::tempDir() / ("known_keys_" + tag + ".json");
    { std::ofstream f(p); f << R"({"processing": {"mode": "PPP-RTK", )" << processing << "}}"; }
    LogManager log;
    log.initialize(gnss_test::tempDir() / "known_keys_logs", LogLevel::Error);
    GnssConfig c;
    EXPECT_TRUE(c.loadFromJson(p, log)) << tag;
    return c;
}

} // namespace

TEST(KnownConfigKeysTest, SettingsAreKnownInEveryWayTheLoaderReadsThem) {
    EXPECT_TRUE(isKnownConfigKey("network.raim_k_sigma"));                    // a whole path
    EXPECT_TRUE(isKnownConfigKey("filter.measurement_noise.code_std_m"));     // a section and a name below it
    EXPECT_TRUE(isKnownConfigKey("network.closed_loop.signal_rule"));         // a name below the function's own section
    // Tables whose names the user chooses.
    for (const char* key : { "logging.levels.any_logger", "processing.signal_priorities.GPS",
                             "estimation.ambiguity_resolution.wl_sigma_scale_by_receiver_class.geodetic",
                             "estimation.ambiguity_resolution.primary_bands.Galileo",
                             "filter.satellite_block.code.tracking_attr_scale.GPS.C",
                             "filter.satellite_block.phase.freq_band_scale.5",
                             "network.closed_loop.iono_file_sigma_m_by_system.E", "ar_primary_bands.Galileo",
                             "satellite_block.code.freq_band_scale.5" })
        EXPECT_TRUE(isKnownConfigKey(key)) << key;
    EXPECT_TRUE(isKnownConfigKey("baseline_fixture"));                        // at the top of the file
}

TEST(KnownConfigKeysTest, ATypingErrorIsNotKnown) {
    EXPECT_FALSE(isKnownConfigKey("network.raim_k_sigmaa"));
    EXPECT_FALSE(isKnownConfigKey("netwrok.raim_k_sigma"));
    EXPECT_FALSE(isKnownConfigKey("estimation.corrections_ready_gate.enabled"));   // the section has another name
    EXPECT_FALSE(isKnownConfigKey("logging.level"));                               // it is logging.levels
    EXPECT_FALSE(isKnownConfigKey("logging.levelsx"));
    EXPECT_FALSE(isKnownConfigKey(""));
}

TEST(KnownConfigKeysTest, TheTableHoldsEveryWholePathTheLoaderReads) {
    const std::regex read(R"re(j(?:val<[^>]*>|has|section)\(\s*json,\s*"([A-Za-z_]\w*(?:\.\w+)+)")re");
    int n = 0;
    for (const auto& e : fs::directory_iterator(fs::path(GNSS_PROJECT_ROOT) / "src" / "core" / "config")) {
        if (e.path().extension() != ".cpp") continue;
        const std::string text = readAll(e.path());
        for (std::sregex_iterator it(text.begin(), text.end(), read), end; it != end; ++it, ++n)
            EXPECT_TRUE(isKnownConfigKey((*it)[1].str()))
                << (*it)[1] << " in " << e.path().filename().string() << ": run scripts/gen_known_keys.py";
    }
    EXPECT_GT(n, 1000);
}

TEST(KnownConfigKeysTest, UnknownSettingsAreListedAndRemarksAreNot) {
    const auto j = nlohmann::json::parse(R"({"processing": {"mode": "PPP", "elevation_mask": 5, "_why": "a remark"},
                                             "_remarks": {"network.raim": 1}, "// note": 2, "filter": {}})");
    EXPECT_EQ(unknownConfigKeys(j), Names{ "processing.elevation_mask" });
}

TEST(KnownConfigKeysTest, TheReferenceFileHoldsTwoSettingsThatNothingReads) {
    const nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json");
    const Names found = unknownConfigKeys(j);
    EXPECT_EQ(std::set<std::string>(found.begin(), found.end()),
              (std::set<std::string>{ "network.min_stations", "network.redundancy_census" }));
}

TEST(KnownConfigKeysTest, ASettingIsIdleOnlyWithoutItsSwitch) {
    const auto idle = [](const char* text) { return settingsWithoutTheirSwitch(nlohmann::json::parse(text)); };
    const Pairs kaula{ { "network.cb_kaula_sigma_m", "network.cb_kaula_prior" } };
    EXPECT_EQ(idle(R"({"network": {"cb_kaula_sigma_m": 3.0}})"), kaula) << "the switch is absent";
    EXPECT_EQ(idle(R"({"network": {"cb_kaula_sigma_m": 3.0, "cb_kaula_prior": false}})"), kaula) << "the switch is off";
    EXPECT_TRUE(idle(R"({"network": {"cb_kaula_sigma_m": 3.0, "cb_kaula_prior": true}})").empty());
    EXPECT_TRUE(idle(R"({"network": {"cb_kaula_sigma_m": 10.0}})").empty()) << "the default asks nothing";
    EXPECT_TRUE(idle("{}").empty());
    // A switch given by its old short name counts, when the load has read it there.
    const auto j = nlohmann::json::parse(R"({"cb_kaula_prior": true, "network": {"cb_kaula_sigma_m": 3.0}})");
    EXPECT_EQ(settingsWithoutTheirSwitch(j), kaula);
    EXPECT_TRUE(settingsWithoutTheirSwitch(j, { { "cb_kaula_prior", "network.cb_kaula_prior" } }).empty());
    // A parent in the ledger is no proof: this one acts without it.
    EXPECT_TRUE(idle(R"({"network": {"rank_gate_tol": 1e-8}})").empty());
}

TEST(KnownConfigKeysTest, AShortNameIsNotedOnceWithItsFullPath) {
    takeShortConfigNames();
    const auto j = nlohmann::json::parse(R"({"max_duration_s": 600, "processing": {"mode": "PPP"}})");
    EXPECT_EQ(detail::jval<int>(j, "processing.max_duration_s", "max_duration_s", 0), 600);
    EXPECT_EQ(detail::jval<int>(j, "processing.max_duration_s", "max_duration_s", 0), 600);
    EXPECT_EQ(detail::jval<std::string>(j, "processing.mode", "processing_mode", std::string()), "PPP");
    EXPECT_EQ(takeShortConfigNames(), (Pairs{ { "max_duration_s", "processing.max_duration_s" } }));
    EXPECT_TRUE(takeShortConfigNames().empty());
}

TEST(KnownConfigKeysTest, AnUnknownSettingStopsTheRunOnRequestOnly) {
    const GnssConfig warned = loaded("warn", R"("elevation_mask": 5)");
    EXPECT_EQ(warned.unknownSettings(), Names{ "processing.elevation_mask" });
    EXPECT_TRUE(warned.refusedCombinations().empty());

    const GnssConfig refused = loaded("refuse", R"("elevation_mask": 5, "config_key_check": "refuse")");
    ASSERT_EQ(refused.refusedCombinations().size(), 1u);
    EXPECT_NE(refused.refusedCombinations().front().find("processing.elevation_mask"), std::string::npos);

    const GnssConfig clean = loaded("clean", R"("elevation_mask_deg": 5, "config_key_check": "refuse")");
    EXPECT_TRUE(clean.refusedCombinations().empty());
}
