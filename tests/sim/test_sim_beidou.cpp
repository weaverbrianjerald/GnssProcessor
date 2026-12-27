/**
 * @file test_sim_beidou.cpp
 * @brief The simulator's BeiDou switch (signals.beidou), product-free on temporary JSON.
 *
 * The synthesis itself (src/sim/main.cpp) is graded on the fixture it writes (
 * BeiDou off byte-identical, the GPS and Galileo records unchanged with it on, BeiDou visible at every epoch).
 * These tests pin the loader's side: the switch and its truth keys default to the fixture without BeiDou, they are
 * read when given, and the scripted events accept a BeiDou satellite and its B1I / B3I phases only while the switch
 * is on (an event on a signal the fixture does not emit would never fire, and could not be told apart from one a
 * detector missed).
 */

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "sim/SimConfig.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {
/// Loads @p body as a simulator configuration from a temporary file; the result and the error text are returned.
bool loadBody(const std::string& body, sim::SimConfig& cfg, std::string& err) {
    static int seq = 0;
    const auto dir = gnss_test::tempDir() / "gnss_sim_test_beidou";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto path = dir / ("cfg_" + std::to_string(seq++) + ".json");
    { std::ofstream f(path); f << body; }
    return sim::loadSimConfig(path, cfg, &err);
}

/// One scripted slip, with or without the BeiDou switch.
std::string slipCfg(const std::string& ev, bool beidou) {
    return std::string("{") + (beidou ? "\"signals\":{\"beidou\":true}," : "")
         + "\"cycle_slips\":{\"scripted\":[" + ev + "]}}";
}
} // namespace

// Absent: no BeiDou, and the truth keys at their documented defaults (inert without the switch).
TEST(SimBeiDouLoader, DefaultsAreTheFixtureWithoutBeiDou) {
    sim::SimConfig cfg;
    std::string err;
    ASSERT_TRUE(loadBody("{}", cfg, err)) << err;
    EXPECT_FALSE(cfg.signals.beidou);
    EXPECT_DOUBLE_EQ(cfg.biases.isb_gps_bds_m, 12.0);
    EXPECT_DOUBLE_EQ(cfg.multipath.code_amp_bds_b1i_m, 0.020);
    EXPECT_DOUBLE_EQ(cfg.multipath.code_amp_bds_b3i_m, 0.015);
}

// Given: the switch, the GPS->BeiDou ISB and the two multipath amplitudes are read.
TEST(SimBeiDouLoader, KeysAreRead) {
    sim::SimConfig cfg;
    std::string err;
    ASSERT_TRUE(loadBody("{\"signals\":{\"beidou\":true},\"biases\":{\"isb_gps_bds_m\":-7.5},"
                         "\"multipath\":{\"code_amp_bds_b1i_m\":0.03,\"code_amp_bds_b3i_m\":0.01}}",
                         cfg, err)) << err;
    EXPECT_TRUE(cfg.signals.beidou);
    EXPECT_DOUBLE_EQ(cfg.biases.isb_gps_bds_m, -7.5);
    EXPECT_DOUBLE_EQ(cfg.multipath.code_amp_bds_b1i_m, 0.03);
    EXPECT_DOUBLE_EQ(cfg.multipath.code_amp_bds_b3i_m, 0.01);
}

// A scripted slip on a BeiDou satellite loads only with the switch on, and only on L2I or L6I.
TEST(SimBeiDouLoader, ScriptedSlipOnBeiDouNeedsTheSwitch) {
    sim::SimConfig cfg;
    std::string err;
    const std::string b1 = "{\"sat\":\"C19\",\"signal\":\"L2I\",\"epoch\":20,\"delta_cycles\":3}";
    const std::string b3 = "{\"sat\":\"C40\",\"signal\":\"L6I\",\"epoch\":20,\"delta_cycles\":-2}";
    const std::string l5 = "{\"sat\":\"C19\",\"signal\":\"L5Q\",\"epoch\":20,\"delta_cycles\":3}";
    EXPECT_FALSE(loadBody(slipCfg(b1, false), cfg, err));        // BeiDou satellite without the switch
    ASSERT_TRUE(loadBody(slipCfg(b1, true), cfg, err)) << err;
    ASSERT_EQ(cfg.slips.scripted.size(), 1u);
    EXPECT_EQ(cfg.slips.scripted[0].sat, "C19");
    EXPECT_EQ(cfg.slips.scripted[0].signal, "L2I");
    EXPECT_TRUE(loadBody(slipCfg(b3, true), cfg, err)) << err;
    EXPECT_FALSE(loadBody(slipCfg(l5, true), cfg, err));         // not a BeiDou phase of the plan
    // A GPS event is unaffected by the switch.
    EXPECT_TRUE(loadBody(slipCfg("{\"sat\":\"G05\",\"signal\":\"L2W\",\"epoch\":20,\"delta_cycles\":3}", true),
                         cfg, err)) << err;
}

// A scripted satellite-clock step on a BeiDou satellite loads only with the switch on.
TEST(SimBeiDouLoader, ClockStepOnBeiDouNeedsTheSwitch) {
    sim::SimConfig cfg;
    std::string err;
    const std::string step = "\"sat_clock\":{\"steps\":[{\"sat\":\"C23\",\"epoch\":40,\"step_m\":1.5}]}";
    EXPECT_FALSE(loadBody("{" + step + "}", cfg, err));
    ASSERT_TRUE(loadBody("{\"signals\":{\"beidou\":true}," + step + "}", cfg, err)) << err;
    ASSERT_EQ(cfg.sat_clock.steps.size(), 1u);
    EXPECT_EQ(cfg.sat_clock.steps[0].sat, "C23");
}
