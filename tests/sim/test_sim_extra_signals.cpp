/**
 * @file test_sim_extra_signals.cpp
 * @brief The simulator's extra signals (signals.extra): their list, which satellites send them, and the loader's rules.
 *
 * That a fixture with extra signals holds every record of the one without them is graded on the files the simulator
 * writes; the streams are separate by construction (src/sim/main.cpp, ExtraStreams).
 */

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include "sim/ExtraSignals.hpp"
#include "sim/SimConfig.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {
bool loadBody(const std::string& body, sim::SimConfig& cfg, std::string& err) {
    static int seq = 0;
    const auto dir = gnss_test::tempDir() / "gnss_sim_test_extra";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto path = dir / ("cfg_" + std::to_string(seq++) + ".json");
    { std::ofstream f(path); f << body; }
    return sim::loadSimConfig(path, cfg, &err);
}
} // namespace

// Every name is its system and code, and no two share an integer draw or take a main band's.
TEST(SimExtraSignals, NamesAndBandIndicesAreDistinct) {
    std::set<int> idx;
    for (const sim::ExtraSignal& s : sim::kExtraSignals) {
        EXPECT_EQ(std::string(1, s.system) + ":" + s.code, s.key);
        EXPECT_EQ(std::string(s.code).substr(1), std::string(s.phase).substr(1));
        EXPECT_GT(s.band_idx, 2);
        EXPECT_TRUE(idx.insert(s.band_idx).second) << s.key;
        EXPECT_EQ(sim::findExtraSignal(s.key), &s);
    }
    EXPECT_EQ(sim::findExtraSignal("G:C1C"), nullptr);
}

// The block decides: one number of BeiDou has been a satellite of the second and of the third generation.
TEST(SimExtraSignals, TheBlockDecidesWhichSatelliteSendsIt) {
    const sim::ExtraSignal& b2a = *sim::findExtraSignal("C:C5P");
    EXPECT_FALSE(sim::satelliteSends(b2a, "C06_BEIDOU-2I_C005"));
    EXPECT_TRUE(sim::satelliteSends(b2a, "C06_BEIDOU-3M-CAST_C234"));
    EXPECT_TRUE(sim::satelliteSends(b2a, "C38_BEIDOU-3I_C220"));
    EXPECT_FALSE(sim::satelliteSends(b2a, "C59_BEIDOU-3G-CAST_C217"));
    EXPECT_FALSE(sim::satelliteSends(b2a, "C56_BEIDOU-3SI-SECM_C101"));
    EXPECT_FALSE(sim::satelliteSends(b2a, ""));

    const sim::ExtraSignal& l2c = *sim::findExtraSignal("G:C2L");
    EXPECT_FALSE(sim::satelliteSends(l2c, "G02_BLOCKIIR-B_G061"));
    EXPECT_TRUE(sim::satelliteSends(l2c, "G07_BLOCKIIR-M_G048"));
    EXPECT_TRUE(sim::satelliteSends(l2c, "G27_BLOCKIIF_G066"));
    EXPECT_TRUE(sim::satelliteSends(l2c, "G04_BLOCKIIIA_G074"));

    EXPECT_TRUE(sim::satelliteSends(*sim::findExtraSignal("E:C6C"), "E11_GALILEO-1_E101"));
}

TEST(SimExtraSignals, TheLoaderReadsTheListAndRefusesWhatCannotBeMade) {
    std::string    err;
    sim::SimConfig none, all;
    ASSERT_TRUE(loadBody("{}", none, err)) << err;
    EXPECT_TRUE(none.signals.extra.empty());

    ASSERT_TRUE(loadBody(R"({"corrections":{"sat_antenna":true},
                             "signals":{"beidou":true,"extra":["C:C5P","E:C6C","C:C1P","G:C2L"]}})", all, err)) << err;
    EXPECT_EQ(all.signals.extra.size(), 4u);

    // A fresh object each time: the loader leaves a key that is not named as it finds it.
    auto refused = [&err](const std::string& body, const char* why) {
        sim::SimConfig cfg;
        err.clear();
        EXPECT_FALSE(loadBody(body, cfg, err)) << body;
        EXPECT_NE(err.find(why), std::string::npos) << err;
    };
    refused(R"({"corrections":{"sat_antenna":true},"signals":{"extra":["G:C9Z"]}})", "no known signal");
    refused(R"({"corrections":{"sat_antenna":true},"signals":{"extra":["C:C5P"]}})", "signals.beidou");
    refused(R"({"signals":{"extra":["E:C6C"]}})", "corrections.sat_antenna");
    refused(R"({"corrections":{"sat_antenna":true},"signals":{"extra":["E:C6C","E:C6C"]}})", "twice");
}
