/**
 * @file test_band_identity_config.cpp
 * @brief The keys of the band identity check (network.band_identity.*), what arming them has the parser read, and the
 *        third band's phase, which it reads already.
 *
 * Suites: BandIdentityConfig, BandIdentityParser (one file owns both).
 */
#include <gtest/gtest.h>

#include "config/BandIdentityConfig.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
using TestSupport::contains;
using TestSupport::loadNetworkConfigCapturing;
namespace fs = std::filesystem;

namespace {

std::string block(const std::string& body) { return "    \"band_identity\": { " + body + " },\n"; }

const NetworkBandIdentityConfig& settings(const TestSupport::LoadedConfig& c) {
    return bandIdentityConfig(c.config.getNetworkConfig().band_identity);
}

}  // namespace

TEST(BandIdentityConfig, WithoutTheKeysItIsOffAndNoDopplerIsRead) {
    const auto c = loadNetworkConfigCapturing("bidc_default", "");
    ASSERT_TRUE(c.ok) << c.text;
    const NetworkBandIdentityConfig& b = settings(c);
    EXPECT_FALSE(b.armed());
    EXPECT_FALSE(b.parks());
    EXPECT_DOUBLE_EQ(b.doppler_bound, 0.03);
    EXPECT_DOUBLE_EQ(b.min_doppler_hz, 300.0);
    EXPECT_DOUBLE_EQ(b.fail_span_s, 90.0);
    EXPECT_DOUBLE_EQ(b.return_span_s, 600.0);
    EXPECT_TRUE(b.doppler);
    EXPECT_FALSE(b.third_band);
    EXPECT_DOUBLE_EQ(b.third_band_bound, 0.12);
    EXPECT_FALSE(b.readsDoppler());
    EXPECT_EQ(c.config.getRinexTypes(), "CL");
    EXPECT_FALSE(contains(c.text, "band_identity")) << c.text;
}

TEST(BandIdentityConfig, EitherKeyArmsItAndHasTheDopplerRead) {
    for (const char* body : {"\"trace\": true", "\"response\": \"park\""}) {
        const auto c = loadNetworkConfigCapturing("bidc_arm", block(body));
        ASSERT_TRUE(c.ok) << c.text;
        EXPECT_TRUE(settings(c).armed());
        EXPECT_EQ(settings(c).parks(), contains(body, "park"));
        EXPECT_EQ(c.config.getRinexTypes(), "CLD") << body;
        EXPECT_TRUE(contains(c.text, "The Doppler columns are read for it.")) << c.text;
    }
}

TEST(BandIdentityConfig, TheThirdBandAloneLeavesTheDopplerInTheFile) {
    const auto c = loadNetworkConfigCapturing(
        "bidc_third", block("\"trace\": true, \"doppler\": false, \"third_band\": true, \"third_band_bound\": 0.1"));
    ASSERT_TRUE(c.ok) << c.text;
    EXPECT_FALSE(settings(c).doppler);
    EXPECT_TRUE(settings(c).third_band);
    EXPECT_DOUBLE_EQ(settings(c).third_band_bound, 0.1);
    EXPECT_EQ(c.config.getRinexTypes(), "CL");
    EXPECT_TRUE(contains(c.text, "Third band:")) << c.text;
    EXPECT_FALSE(contains(c.text, "Doppler")) << c.text;
}

TEST(BandIdentityConfig, AnArmedCheckWithoutATriggerIsRefused) {
    EXPECT_FALSE(loadNetworkConfigCapturing("bidc_none", block("\"trace\": true, \"doppler\": false")).ok);
    EXPECT_FALSE(loadNetworkConfigCapturing("bidc_none", block("\"response\": \"park\", \"doppler\": false")).ok);
    EXPECT_TRUE(loadNetworkConfigCapturing("bidc_none", block("\"doppler\": false")).ok) << "off anyway";
}

TEST(BandIdentityConfig, TheSettingsAlone) {
    const auto c = loadNetworkConfigCapturing(
        "bidc_set", block("\"response\": \"off\", \"doppler_bound\": 0.02, \"min_doppler_hz\": 500, \"fail_span_s\": 0, "
                          "\"return_span_s\": 120"));
    ASSERT_TRUE(c.ok) << c.text;
    const NetworkBandIdentityConfig& b = settings(c);
    EXPECT_FALSE(b.armed());
    EXPECT_DOUBLE_EQ(b.doppler_bound, 0.02);
    EXPECT_DOUBLE_EQ(b.min_doppler_hz, 500.0);
    EXPECT_DOUBLE_EQ(b.fail_span_s, 0.0);
    EXPECT_DOUBLE_EQ(b.return_span_s, 120.0);
    EXPECT_EQ(c.config.getRinexTypes(), "CL");
}

TEST(BandIdentityConfig, AValueOutsideItsRangeIsRefused) {
    for (const char* body : {"\"response\": \"drop\"", "\"doppler_bound\": 0", "\"doppler_bound\": -0.03",
                             "\"min_doppler_hz\": 0", "\"fail_span_s\": -1", "\"return_span_s\": -30", "\"third_band_bound\": 0"}) {
        const auto c = loadNetworkConfigCapturing("bidc_bad", block(body));
        EXPECT_FALSE(c.ok) << body;
        EXPECT_TRUE(contains(c.text, "network.band_identity.")) << body << "\n" << c.text;
    }
}

// ---------------------------------------------------------------------------
// The parser
// ---------------------------------------------------------------------------

namespace {

/// One epoch of three Galileo satellites: E11 complete, E12 without its Doppler, E13 with Doppler alone.
fs::path writeRinex(const fs::path& dir) {
    const fs::path path = dir / "BAND00TST_R_20260010000_01D_30S_MO.rnx";
    const auto fld = [](double v) {
        char b[24];
        if (v == 0.0) return std::string(16, ' ');
        std::snprintf(b, sizeof b, "%14.3f  ", v);
        return std::string(b);
    };
    const auto line = [&](const char* sat, std::vector<double> v) {
        std::string s = sat;
        for (double x : v) s += fld(x);
        return s + "\n";
    };
    std::ofstream f(path);
    f << "     3.04           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n"
         "BAND                                                        MARKER NAME\n"
         "unit test           unit test                               OBSERVER / AGENCY\n"
         "00000               TESTRX              0.0                 REC # / TYPE / VERS\n"
         "00000               TESTANT     NONE                        ANT # / TYPE\n"
         "  3967283.1000   996406.2000  4970111.4000                  APPROX POSITION XYZ\n"
         "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N\n"
         "E    7 C1C L1C D1C C5Q L5Q D5Q L8Q                          SYS / # / OBS TYPES\n"
         "    30.000                                                  INTERVAL\n"
         "  2026     1     1     0     0    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n"
         "> 2026 01 01 00 00  0.0000000  0  3\n"
      << line("E11", {23000000.0, 120000000.0, -1500.0, 23000001.0, 89600000.0, -1120.13, 90800000.0})
      << line("E12", {24000000.0, 126000000.0, 0.0, 24000001.0, 94000000.0, 0.0, 0.0})
      << line("E13", {0.0, 0.0, 900.0, 0.0, 0.0, 672.08, 0.0});
    return path;
}

/// The satellites of the parsed file that carry @p code ("" for all of them).
std::set<std::string> satellites(const std::string& tag, const std::string& network_extra, const std::string& code) {
    const fs::path dir = gnss_test::tempDir() / ("bidc_rnx_" + tag);
    fs::create_directories(dir);
    const std::string path = writeRinex(dir).generic_string();
    auto c = loadNetworkConfigCapturing("bidc_rnx_" + tag, network_extra,
                                        "  \"files\": { \"observation_path\": \"" + path + "\" },\n");
    EXPECT_TRUE(c.ok) << c.text;
    LogManager lm;
    ProductParser pp(c.config, lm);
    RinexParser rp(c.config, lm, pp);
    EXPECT_TRUE(rp.parse());
    std::set<std::string> out;
    for (const RinexObservation& o : rp.getObservations())
        if (code.empty() || o.measurements.count(code) != 0) out.insert(o.satellite);
    return out;
}

using Sats = std::set<std::string>;

}  // namespace

TEST(BandIdentityParser, OffTheDopplerStaysInTheFile) {
    EXPECT_EQ(satellites("off", "", ""), (Sats{"E11", "E12"}));
    EXPECT_EQ(satellites("off", "", "D1C"), Sats{});
}

TEST(BandIdentityParser, TheThirdBandsPhaseIsInTheRecordAlready) {
    EXPECT_EQ(satellites("third_off", "", "L8Q"), Sats{"E11"});
    EXPECT_EQ(satellites("third_on", block("\"trace\": true, \"doppler\": false, \"third_band\": true"), "L8Q"), Sats{"E11"});
    EXPECT_EQ(satellites("third_on", block("\"trace\": true, \"doppler\": false, \"third_band\": true"), "D1C"), Sats{});
}

TEST(BandIdentityParser, ArmedTheDopplerIsReadAndNoSatelliteEntersByItAlone) {
    const std::string armed = block("\"trace\": true");
    EXPECT_EQ(satellites("on", armed, ""), (Sats{"E11", "E12"}));
    EXPECT_EQ(satellites("on", armed, "D1C"), Sats{"E11"});
    EXPECT_EQ(satellites("on", armed, "D5Q"), Sats{"E11"});
}
