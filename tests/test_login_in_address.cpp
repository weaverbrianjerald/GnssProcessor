/**
 * @file test_login_in_address.cpp
 * @brief A login inside a configured address ("user:secret@host") reaches neither the log nor the table of settings in
 *        effect (logging/HostForLog.hpp, config/SettingsInEffect.hpp).
 *
 * The cases:
 *   - the form of a host for the log;
 *   - a load in real-time mode, whose lines name the casters, and in post-processing, whose table once named them; with
 *     the section's present name and with its old one.  The log files on the disk are read, all of them.
 * That a client with such a host connects with the login and does not log it stands in test_ntrip_credentials.cpp.
 * Every login and host here is synthetic.
 *
 * Suite name @c LoginInAddress is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/SettingsInEffect.hpp"
#include "logging/HostForLog.hpp"
#include "logging/LogManager.hpp"

#include "support/TestTempDir.hpp"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using nlohmann::json;

namespace {

const std::string kHost = "someuser:topsecret@caster.example";

/// Everything the log files of @p dir hold.
std::string logText(const fs::path& dir) {
    std::string text;
    for (const auto& e : fs::recursive_directory_iterator(dir)) {
        if (e.path().extension() != ".log") continue;
        std::ifstream f(e.path(), std::ios::binary);
        text.append(std::istreambuf_iterator<char>(f), {});
    }
    return text;
}

}  // namespace

TEST(LoginInAddress, TheHostForTheLogHasNoLogin) {
    EXPECT_EQ(hostForLog("caster.example"), "caster.example");
    EXPECT_EQ(hostForLog(kHost), "caster.example");
    EXPECT_EQ(hostForLog("someuser@caster.example"), "caster.example");
    EXPECT_EQ(hostForLog("someuser:top@secret@caster.example"), "caster.example");   // an '@' in the password
    EXPECT_EQ(hostForLog("https://someuser:topsecret@caster.example"), "caster.example");
    EXPECT_EQ(hostForLog(""), "");
}

TEST(LoginInAddress, NeitherTheLogNorTheTableOfALoadHoldsIt) {
    int k = 0;
    for (const char* mode : { "realtime", "post" }) {
        for (const char* section : { "realtime", "realtime_config" }) {
            SCOPED_TRACE(std::string(mode) + ", section " + section);
            const json stream = { { "enabled", true }, { "input_type", "ntrip" }, { "ntrip_host", kHost },
                                  { "ntrip_mountpoint", "MOUNT0" }, { "tcp_host", kHost } };
            json file = { { "app_mode", mode }, { "processing", { { "mode", "PPP" } } } };
            file[section] = stream;
            file[section]["corrections"] = stream;
            file[section]["ephemeris"] = stream;

            const fs::path dir = gnss_test::tempDir() / ("login_in_address_" + std::to_string(k++));
            std::error_code ec;
            fs::remove_all(dir, ec);
            fs::create_directories(dir);
            { std::ofstream f(dir / "config.json"); f << file.dump(1); }
            for (const char* name : { "gnss_processor", "gnss_config" }) spdlog::drop(name);
            GnssConfig config;
            {
                LogManager log;
                log.initialize(dir / "logs", LogLevel::Debug);
                ASSERT_TRUE(config.loadFromJson(dir / "config.json", log));
                log.getLogger("gnss_config")->flush();
            }
            for (const char* name : { "gnss_processor", "gnss_config" }) spdlog::drop(name);

            // The load read the address as it stands, and its log was written.
            EXPECT_EQ(config.getRealTimeConfig().ntrip_host, kHost);
            EXPECT_EQ(config.getRealTimeConfig().corrections.ntrip_host, kHost);
            const std::string text = logText(dir / "logs");
            EXPECT_NE(text.find("Settings in effect otherwise than the file asks"), std::string::npos) << text;
            if (std::string(mode) == "realtime")
                for (const char* line : { "Real-time config: input=ntrip, ntrip=http://caster.example:",
                                          "Real-time corrections: ntrip=http://caster.example:",
                                          "Real-time ephemeris (nav): ntrip=http://caster.example:" })
                    EXPECT_NE(text.find(line), std::string::npos) << line;

            std::string table;
            for (const SettingInEffect& s : config.settingsInEffect())
                table += std::string(s.setting) + " "
                         + s.value.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
            for (const ReplacedSetting& r : settingsReplacedByLoader(file, config.settingsInEffect()))
                table += std::string(r.setting) + " " + r.asked + " " + r.in_effect + "\n";
            for (const char* part : { "someuser", "topsecret" }) {
                EXPECT_EQ(text.find(part), std::string::npos) << "in the log: " << part;
                EXPECT_EQ(table.find(part), std::string::npos) << "in the table: " << part;
            }
        }
    }
}
