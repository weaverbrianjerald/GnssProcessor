/**
 * @file test_phase_bias_q_class.cpp
 * @brief The satellite phase bias's process-noise classes by (block, band) (network.sat_phase_bias_q_classes;
 *        network/carry/PhaseBiasQClass).
 *
 * The loader reads the list and refuses a malformed or repeated entry; the per-column rate is the class's only for a
 * phase-bias column of a satellite of the class's block on the class's band, and the default rate everywhere else,
 * so with no class every column keeps filter.process_noise.sat_phase_bias_q.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/PhaseBiasQClass.hpp"
#include "network/state/Entities.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p extra network members (each ending with ",\n").
std::string configText(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// A loaded network configuration (the file removed after the load).
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path p = gnss_test::tempDir() / ("pbqc_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(extra);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

const char* const kIifL5 =
    "    \"sat_phase_bias_q_classes\": [ { \"system\": \"G\", \"block\": \"BLOCK IIF\", \"band\": \"5\", "
    "\"q\": 6.0e-7 } ],\n";

}  // namespace

// ---------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------

TEST(PhaseBiasQClassLoader, DefaultIsEmpty) {
    Loaded L("default", "");
    ASSERT_TRUE(L.ok);
    EXPECT_TRUE(L.cfg.getNetworkConfig().sat_phase_bias_q_classes.empty());
}

TEST(PhaseBiasQClassLoader, ParsesTheIifBand5Class) {
    Loaded L("iif", kIifL5);
    ASSERT_TRUE(L.ok);
    const auto& c = L.cfg.getNetworkConfig().sat_phase_bias_q_classes;
    ASSERT_EQ(c.size(), 1u);
    EXPECT_EQ(c[0].system, 'G');
    EXPECT_EQ(c[0].block, "BLOCK IIF");
    EXPECT_EQ(c[0].band, '5');
    EXPECT_DOUBLE_EQ(c[0].q_m2ps, 6.0e-7);
}

TEST(PhaseBiasQClassLoader, RefusesAMalformedOrRepeatedEntry) {
    EXPECT_FALSE(Loaded("noq", "    \"sat_phase_bias_q_classes\": [ { \"system\": \"G\", \"block\": \"BLOCK IIF\", "
                               "\"band\": \"5\" } ],\n").ok);
    EXPECT_FALSE(Loaded("zeroq", "    \"sat_phase_bias_q_classes\": [ { \"system\": \"G\", \"block\": \"BLOCK IIF\", "
                                 "\"band\": \"5\", \"q\": 0 } ],\n").ok);
    EXPECT_FALSE(Loaded("band", "    \"sat_phase_bias_q_classes\": [ { \"system\": \"G\", \"block\": \"BLOCK IIF\", "
                                "\"band\": \"L5\", \"q\": 1e-7 } ],\n").ok);
    EXPECT_FALSE(Loaded("twice", "    \"sat_phase_bias_q_classes\": [ "
                                 "{ \"system\": \"G\", \"block\": \"BLOCK IIF\", \"band\": \"5\", \"q\": 1e-7 }, "
                                 "{ \"system\": \"G\", \"block\": \"BLOCK IIF\", \"band\": \"5\", \"q\": 2e-7 } ],\n").ok);
    EXPECT_FALSE(Loaded("notarray", "    \"sat_phase_bias_q_classes\": { },\n").ok);
}

// ---------------------------------------------------------------------------
// The per-column rate
// ---------------------------------------------------------------------------

TEST(PhaseBiasQClassRate, OnlyTheClassColumnsTakeTheClassRate) {
    const double q0 = 1e-12;
    const std::vector<NetworkPbQClass> classes{{'G', "BLOCK IIF", '5', 6.0e-7}};
    net::SatTable sats;
    net::put(sats, *net::satIdKey("G08"), &net::SatelliteState::block) = "BLOCK IIF";
    net::put(sats, *net::satIdKey("G01"), &net::SatelliteState::block) = "BLOCK IIIA";
    // The class: Block IIF, band 5, either tracking kind.
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L5Q", q0), 6.0e-7);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L5X", q0), 6.0e-7);
    // The same satellite's other bands keep the default.
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L1C", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L2W", q0), q0);
    // Another block, a satellite with no resolved block, a malformed signal: the default.
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G01", "L5Q", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G12", "L5Q", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L", q0), q0);
}

TEST(PhaseBiasQClassRate, NoClassIsTheDefaultEverywhere) {
    net::SatTable sats;
    net::put(sats, *net::satIdKey("G08"), &net::SatelliteState::block) = "BLOCK IIF";
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G08", "L5Q", 1e-12), 1e-12);
}
