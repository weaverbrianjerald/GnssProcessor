/**
 * @file test_settings_in_effect.cpp
 * @brief The settings in effect beside the ones a file asks for (config/SettingsInEffect.hpp).
 *
 * The table of settings and members is generated from the loader's source (scripts/gen_settings_in_effect.py;
 * scripts/ledger_render.py --check fails when it lags behind).  The cases:
 *   - what counts as the same value;
 *   - a value the loader bounds or switches off is named with both values, one it keeps is not, by either name;
 *   - a setting the file does not name is judged by its default;
 *   - a text that is not UTF-8 gives a row and no exception;
 *   - the reference files: every setting in the table is found with a value, and the built-in user's replaced settings
 *     are named;
 *   - no password, no account name and no address, in which a login can stand, is in the table.
 *
 * Suite name @c SettingsInEffect is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "app/ClosedLoopUser.hpp"
#include "config/GnssConfig.hpp"
#include "config/SettingsInEffect.hpp"
#include "logging/LogManager.hpp"

#include "support/ReferenceConfigCache.hpp"
#include "support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using nlohmann::json;

namespace {

/// The configuration of @p file, loaded; the load must succeed.
std::unique_ptr<GnssConfig> loaded(const json& file, const std::string& tag) {
    const fs::path p = gnss_test::tempDir() / ("in_effect_" + tag + ".json");
    { std::ofstream f(p); f << file.dump(1); }
    LogManager log;
    auto c = std::make_unique<GnssConfig>();
    EXPECT_TRUE(c->loadFromJson(p, log)) << tag;
    return c;
}

/// The row of @p setting, or null.
const ReplacedSetting* rowOf(const std::vector<ReplacedSetting>& rows, const std::string& setting) {
    const auto it = std::find_if(rows.begin(), rows.end(),
                                 [&](const ReplacedSetting& r) { return r.setting == setting; });
    return it == rows.end() ? nullptr : &*it;
}

std::string text(const std::vector<ReplacedSetting>& rows) {
    std::string s;
    for (const ReplacedSetting& r : rows)
        s += std::string(r.setting) + ": " + r.asked + " -> " + r.in_effect + (r.in_file ? "\n" : " (default)\n");
    return s;
}

}  // namespace

TEST(SettingsInEffect, WhatCountsAsTheSameValue) {
    EXPECT_TRUE(sameSettingValue(json(3), json(3.0)));
    EXPECT_TRUE(sameSettingValue(json(0.1), json(static_cast<double>(0.1f))));
    EXPECT_FALSE(sameSettingValue(json(0.1), json(0.1001)));
    EXPECT_TRUE(sameSettingValue(json(0.0), json(0)));
    EXPECT_FALSE(sameSettingValue(json(0.0), json(1e-12)));   // a value next to nothing is not nothing
    EXPECT_TRUE(sameSettingValue(json("Priority"), json("priority")));
    EXPECT_TRUE(sameSettingValue(json("D:\\data\\x"), json("D:/data/x")));
    EXPECT_FALSE(sameSettingValue(json(true), json(false)));
    EXPECT_FALSE(sameSettingValue(json(true), json("true")));
    const double unset = std::numeric_limits<double>::quiet_NaN(), endless = std::numeric_limits<double>::infinity();
    EXPECT_TRUE(sameSettingValue(json(unset), json(unset)));
    EXPECT_FALSE(sameSettingValue(json(unset), json(1.0)));
    EXPECT_TRUE(sameSettingValue(json(endless), json(endless)));
    EXPECT_FALSE(sameSettingValue(json(endless), json(1.0)));
}

TEST(SettingsInEffect, AReplacedValueIsNamedByEitherName) {
    const std::vector<SettingInEffect> now = {
        { "a.kept", "", json(5), "1" },          { "a.bounded", "", json(10), "1" },
        { "a.short_one", "old_one", json(false), "false" }, { "a.armed", "", json(true), "false" },
        { "b.moved", "old_b.moved b.earlier old_b.earlier", json(4), "1" },
        { "a.unnamed", "", json(7), "" },        { "a.default_kept", "", json("x"), "\"x\"" },
    };
    const json file = { { "a", { { "kept", 5 }, { "bounded", 99 } } }, { "old_one", true }, { "old_b", { { "earlier", 4 } } } };
    const std::vector<ReplacedSetting> rows = settingsReplacedByLoader(file, now);
    ASSERT_EQ(rows.size(), 3u) << text(rows);
    EXPECT_EQ(rows[0].setting, "a.bounded");
    EXPECT_EQ(rows[0].asked, "99");
    EXPECT_EQ(rows[0].in_effect, "10");
    EXPECT_TRUE(rows[0].in_file);
    EXPECT_EQ(rows[1].setting, "a.short_one");
    EXPECT_TRUE(rows[1].in_file);
    EXPECT_EQ(rows[2].setting, "a.armed");       // the file does not name it, and the loader armed it
    EXPECT_FALSE(rows[2].in_file);
}

TEST(SettingsInEffect, ATextOfAnotherCodePageEndsNothing) {
    // The table is printed inside the load: a path with a character in the system's own code page must not end it.
    const std::vector<SettingInEffect> from = { { "a.path", "", json("C:/M\xFCnchen"), "" } };
    const std::vector<SettingInEffect> now = { { "a.path", "", json("C:/else"), "" } };
    std::vector<ReplacedSetting> rows;
    ASSERT_NO_THROW(rows = settingsThatDiffer(from, now));
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_NE(rows[0].asked.find("nchen"), std::string::npos) << rows[0].asked;
}

TEST(SettingsInEffect, TheLoaderSwitchesOneOff) {
    // The phase-color state needs uncombined observations: without them settleCombinations_ switches it off.
    const json file = { { "processing", { { "mode", "PPP" }, { "uncombined_enabled", false } } },
                        { "estimation", { { "phase_colour_state", true } } } };
    const auto cfg = loaded(file, "colour");
    const std::vector<ReplacedSetting> rows = settingsReplacedByLoader(file, cfg->settingsInEffect());
    const ReplacedSetting* row = rowOf(rows, "estimation.phase_colour_state");
    ASSERT_NE(row, nullptr) << text(rows);
    EXPECT_EQ(row->asked, "true");
    EXPECT_EQ(row->in_effect, "false");
    EXPECT_EQ(rowOf(rows, "processing.uncombined_enabled"), nullptr);
}

TEST(SettingsInEffect, AnEarlierNameOfASettingIsTheSameSetting) {
    // acceleration_psd_q has the earlier name velocity_q, and its section an old name; the three files ask for one value.
    const json by_name[] = { { { "filter", { { "process_noise", { { "acceleration_psd_q", 1.0 } } } } } },
                             { { "filter", { { "process_noise", { { "velocity_q", 1.0 } } } } } },
                             { { "process_noise", { { "acceleration_psd_q", 1.0 } } } } };
    for (const json& file : by_name) {
        const auto cfg = loaded(file, "acceleration");
        const std::vector<ReplacedSetting> rows = settingsReplacedByLoader(file, cfg->settingsInEffect());
        for (const char* name : { "filter.process_noise.acceleration_psd_q", "filter.process_noise.velocity_q" })
            EXPECT_EQ(rowOf(rows, name), nullptr) << file.dump() << "\n" << text(rows);
    }
}

TEST(SettingsInEffect, TheReferenceFileAndItsBuiltInUser) {
    const json file = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json");
    const auto cfg = loaded(file, "field");
    const std::vector<SettingInEffect> network = cfg->settingsInEffect();
    EXPECT_GT(network.size(), 1000u);
    std::set<std::string_view> paths;
    for (const SettingInEffect& s : network) EXPECT_TRUE(paths.insert(s.setting).second) << s.setting << " twice";
    std::cout << "---- by the loader\n" << text(settingsReplacedByLoader(file, network));

    const std::vector<ReplacedSetting> user =
        settingsThatDiffer(network, closedLoopUserConfig(*cfg).settingsInEffect());
    std::cout << "---- the built-in user\n" << text(user);
    const ReplacedSetting* weight = rowOf(user, "estimation.no_bia_code_downweight");
    ASSERT_NE(weight, nullptr) << text(user);
    EXPECT_EQ(weight->asked, "1.0");
    EXPECT_EQ(weight->in_effect, "100.0");
    EXPECT_TRUE(settingsThatDiffer(network, network).empty());
}

TEST(SettingsInEffect, NoSecretIsInTheTable) {
    for (const SettingInEffect& s : GnssConfig().settingsInEffect())
        for (const char* word : { "password", "passwd", "secret", "token", "ntrip_user", "username", "login",
                                  "credential", "netrc", "_host", "_url" })
            EXPECT_EQ(s.setting.find(word), std::string_view::npos) << s.setting;
}
