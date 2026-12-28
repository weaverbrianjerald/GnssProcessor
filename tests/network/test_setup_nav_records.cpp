/**
 * @file test_setup_nav_records.cpp
 * @brief The network setup reads the broadcast navigation file once, and a stage that refuses an input ends the setup
 *        by its return value (network/driver/SetupStages.hpp).
 *
 * The cases:
 *   - the records are parsed at the first request and handed out again without the file; a file that is not there is
 *     asked for once too;
 *   - a phase-family table given to a streamed run, and a file that declares a member beside its identity, return 1 as
 *     every other refusal of the setup does.  Both used to throw.
 *
 * Suite name @c NetworkSetupNavRecords is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/driver/SetupStages.hpp"
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A navigation file of @p n GPS records, one satellite each.  Only the number and the names matter here.
void writeNav(const fs::path& p, int n) {
    std::ofstream f(p, std::ios::binary);
    f << "     3.04           N: GNSS NAV DATA    M: MIXED            RINEX VERSION / TYPE\n"
         "                                                            END OF HEADER\n";
    const auto line = [&f](double a, double b, double c, double d) {
        char s[96];
        std::snprintf(s, sizeof s, "    % .12E% .12E% .12E% .12E\n", a, b, c, d);
        f << s;
    };
    for (int prn = 1; prn <= n; ++prn) {
        char s[96];
        std::snprintf(s, sizeof s, "G%02d 2026 05 26 02 00 00% .12E% .12E% .12E\n", prn, 1.0e-4, 1.0e-12, 0.0);
        f << s;
        line(37.0, 10.0, 4.5e-9, 1.0);
        line(1.0e-6, 0.01, 1.0e-6, 5153.7);
        line(180000.0, 1.0e-8, 0.3, 1.0e-8);
        line(0.96, 200.0, 0.5, -8.0e-9);
        line(1.0e-10, 1.0, 2420.0, 0.0);
        line(2.0, 0.0, -5.0e-9, 37.0);
        line(172800.0, 4.0, 0.0, 0.0);
    }
}

/// A Galileo observation file that declares @p codes and holds no epoch.
void writeObs(const fs::path& p, const std::string& marker, const std::string& codes, int n_codes) {
    std::ofstream f(p, std::ios::binary);
    char s[96];
    f << "     3.04           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n";
    std::snprintf(s, sizeof s, "%-60sMARKER NAME\n", marker.c_str());
    f << s;
    std::snprintf(s, sizeof s, "E  %3d %-53sSYS / # / OBS TYPES\n", n_codes, codes.c_str());
    f << s;
    f << "    30.000                                                  INTERVAL\n"
         "  2026     5    26     3     0    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n"
         "> 2026 05 26 03 00  0.0000000  0  1\n"
         "E05  23000000.000   120000000.000   23000000.500   120000000.500\n";
}

/// What a stage reads, over the simulator's reference file with @p edit applied.
struct Bed {
    fs::path                             dir = gnss_test::tempDir();
    fs::path                             nav = dir / "nav.rnx";
    LogManager                           lm;
    GnssConfig                           cfg;
    std::unique_ptr<ProductParser>       parser;
    std::unique_ptr<GlobalIonosphereMap> gim;
    bool                                 loaded = false;

    explicit Bed(const std::function<void(nlohmann::json&)>& edit = {}) {
        std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
        nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
        j["files"]["navigation_path"] = nav.generic_string();
        if (edit) edit(j);
        const fs::path p = dir / "run.json";
        { std::ofstream out(p); out << j.dump(1); }
        loaded = cfg.loadFromJson(p, lm);
        parser = std::make_unique<ProductParser>(cfg, lm);
    }

    NetworkSetupEnv env() { return { cfg, lm, *parser, dir, gim, lm.getLogger("main_log") }; }
};

}  // namespace

TEST(NetworkSetupNavRecords, TheFileIsParsedOnce) {
    Bed bed;
    ASSERT_TRUE(bed.loaded);
    writeNav(bed.nav, 3);
    NetworkSetupResult setup;
    const NetworkSetupEnv env = bed.env();
    const std::vector<BroadcastEphemeris>& first = networkSetupNavRecords(env, setup);
    ASSERT_EQ(first.size(), 3u);
    EXPECT_EQ(first[2].satellite, "G03");
    ASSERT_TRUE(fs::remove(bed.nav));
    const std::vector<BroadcastEphemeris>& again = networkSetupNavRecords(env, setup);
    EXPECT_EQ(&again, &first);
    EXPECT_EQ(again.size(), 3u);
}

TEST(NetworkSetupNavRecords, AMissingFileIsAskedForOnce) {
    Bed bed;
    ASSERT_TRUE(bed.loaded);
    NetworkSetupResult setup;
    const NetworkSetupEnv env = bed.env();
    EXPECT_TRUE(networkSetupNavRecords(env, setup).empty());
    ASSERT_TRUE(setup.nav_records.has_value());
    writeNav(bed.nav, 1);
    EXPECT_TRUE(networkSetupNavRecords(env, setup).empty());   // the setup's stages all see the same records
}

TEST(NetworkSetupNavRecords, AStreamedRunWithPhaseFamiliesIsRefusedByItsReturn) {
    for (const bool streamed : {false, true}) {
        Bed bed([&](nlohmann::json& j) {
            j["network"]["streaming"]["enable"] = streamed;   // the loader wants a station with a transport then
            j["network"]["stations"][0]["transport"] = { { "input_type", "file" }, { "input_path", "lane.rtcm3" } };
        });
        ASSERT_TRUE(bed.loaded);
        ASSERT_FALSE(bed.cfg.getNetworkConfig().phase_families.empty());
        NetworkSetupResult setup;
        setup.sync = std::make_unique<MultiRinexSync>(bed.cfg, setup.roster, bed.lm, *bed.parser);
        int rc = -1;
        EXPECT_NO_THROW(rc = networkSetupPhaseFamilyIntake(bed.env(), setup));
        EXPECT_EQ(rc, streamed ? 1 : 0);
    }
}

TEST(NetworkSetupNavRecords, AFileWithMemberAndIdentityIsRefusedByItsReturn) {
    struct Case { const char* codes; int n; int rc; };
    for (const Case& c : {Case{"C1C L1C C5Q L5Q", 4, 0}, Case{"C1C L1C C1X L1X", 4, 1}}) {
        Bed bed;
        ASSERT_TRUE(bed.loaded);
        const fs::path obs = bed.dir / "AAAA.rnx";
        writeObs(obs, "AAAA", c.codes, c.n);
        NetworkSetupResult setup;
        setup.roster.reference.name       = "AAAA";
        setup.roster.reference.rinex_path = obs;
        setup.sync = std::make_unique<MultiRinexSync>(bed.cfg, setup.roster, bed.lm, *bed.parser);
        ASSERT_TRUE(setup.sync->load());
        setup.stations.resize(1);
        setup.stations[0].name = "AAAA";
        int rc = -1;
        EXPECT_NO_THROW(rc = networkSetupPhaseFamiliesAsArmed(bed.env(), setup));
        EXPECT_EQ(rc, c.rc) << c.codes;
    }
}
