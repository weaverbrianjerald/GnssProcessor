/**
 * @file test_network_ring_fix_lock.cpp
 * @brief The lock alarm of the ring fix (network.ring_fix.lock_alarm; measure only): the rule on
 *        one satellite's float links, the epoch update with its edges and counters, the run-end
 *        text and the key's load.
 */
#include <gtest/gtest.h>

#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/RingFixLock.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
#include <vector>

using namespace GnssProcessor;

namespace fs = std::filesystem;

namespace {

/// 2026 day 316 00:00 in continuous GPS seconds (GPS week 2444, TOW 345600).
constexpr double kDay316 = 1478476800.0;

/// @p n floats at the fraction @p frac with the sigma @p sigma.
std::vector<RingFixLockFloat> same(std::size_t n, double frac, double sigma) {
    return std::vector<RingFixLockFloat>(n, RingFixLockFloat{frac, sigma});
}

/// Half the floats at +@p frac and half at -@p frac, all with the sigma @p sigma.
std::vector<RingFixLockFloat> bothSides(std::size_t n, double frac, double sigma) {
    std::vector<RingFixLockFloat> v;
    for (std::size_t k = 0; k < n; ++k) v.push_back({k % 2 == 0 ? frac : -frac, sigma});
    return v;
}

/// A minimal network configuration of two stations; @p ring_fix is the ring_fix block's body.
std::string networkConfig(const std::string& ring_fix) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
          "  },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
          "    \"ring_fix\": { " + ring_fix + " },\n"
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// Loads @p body into @p cfg through a temporary file.
bool loadInto(const std::string& tag, const std::string& body, GnssConfig& cfg) {
    LogManager log;
    const fs::path p = gnss_test::tempDir() / ("ring_fix_lock_cfg_" + tag + ".json");
    {
        std::ofstream f(p);
        f << body;
    }
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

TEST(RingFixLockVerdict, ReadsASatelliteWithEightFloatLinksOrMore) {
    const RingFixLockVerdict seven = ringFixLockVerdict(same(7, 0.41, 0.05));
    EXPECT_FALSE(seven.read);
    EXPECT_FALSE(seven.locked);
    EXPECT_EQ(seven.n, 7u);
    const RingFixLockVerdict eight = ringFixLockVerdict(same(8, 0.41, 0.05));
    EXPECT_TRUE(eight.read);
    EXPECT_TRUE(eight.locked);
    EXPECT_NEAR(eight.mean_cyc, 0.41, 1e-12);
    EXPECT_DOUBLE_EQ(eight.near_share, 1.0);
    EXPECT_DOUBLE_EQ(eight.over_share, 1.0);
}

TEST(RingFixLockVerdict, ASpreadToBothSidesOfAnIntegerIsNoCommonFraction) {
    // +0.35 and -0.35: the circular mean is half a cycle, and no float lies within 0.1 cycle of it.
    const RingFixLockVerdict v = ringFixLockVerdict(bothSides(10, 0.35, 0.02));
    EXPECT_TRUE(v.read);
    EXPECT_FALSE(v.locked);
    EXPECT_NEAR(std::abs(v.mean_cyc), 0.5, 1e-12);
    EXPECT_DOUBLE_EQ(v.near_share, 0.0);
}

TEST(RingFixLockVerdict, BothSidesOfHalfACycleAreOneFraction) {
    // +0.46 and -0.46 are 0.08 cycle apart across the half cycle: one common fraction.
    const RingFixLockVerdict v = ringFixLockVerdict(bothSides(10, 0.46, 0.02));
    EXPECT_TRUE(v.locked);
    EXPECT_NEAR(std::abs(v.mean_cyc), 0.5, 1e-12);
}

TEST(RingFixLockVerdict, AFractionTheSigmaAllowsIsNotLocked) {
    // 0.3 cycle against a sigma of 0.2: 1.5 sigma, not beyond 3.
    const RingFixLockVerdict v = ringFixLockVerdict(same(9, 0.3, 0.2));
    EXPECT_TRUE(v.read);
    EXPECT_FALSE(v.locked);
    EXPECT_DOUBLE_EQ(v.over_share, 0.0);
}

TEST(RingFixLockVerdict, ASmallFractionIsNotLocked) {
    const RingFixLockVerdict v = ringFixLockVerdict(same(9, -0.15, 0.01));
    EXPECT_TRUE(v.read);
    EXPECT_FALSE(v.locked);
    EXPECT_NEAR(v.mean_cyc, -0.15, 1e-12);
}

TEST(RingFixLockVerdict, EightyPercentNearAndBeyondIsEnough) {
    // 8 of 10 at +0.41 (sigma 0.05), 2 elsewhere: both shares are 0.8.
    std::vector<RingFixLockFloat> v = same(8, 0.41, 0.05);
    v.push_back({-0.1, 0.05});
    v.push_back({0.05, 0.05});
    const RingFixLockVerdict r = ringFixLockVerdict(v);
    EXPECT_DOUBLE_EQ(r.near_share, 0.8);
    EXPECT_DOUBLE_EQ(r.over_share, 0.8);
    EXPECT_TRUE(r.locked);
}

TEST(RingFixLockAlarm, EdgesCountsAndEpisodes) {
    RingFixLockAlarm a;
    using Floats = std::map<std::string, std::vector<RingFixLockFloat>>;
    // Epoch 0: G12 locked, E31 with 7 float links (not read).
    std::vector<RingFixLockEdge> e = ringFixLockUpdate(a, kDay316, 30.0,
                                                       Floats{{"G12", same(8, 0.41, 0.05)}, {"E31", same(7, -0.48, 0.05)}});
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].sat, "G12");
    EXPECT_TRUE(e[0].on);
    EXPECT_EQ(e[0].n, 8u);
    ASSERT_EQ(a.now.size(), 1u);
    EXPECT_DOUBLE_EQ(a.now_s, kDay316);
    // Epoch 1: still locked, no edge.
    e = ringFixLockUpdate(a, kDay316 + 30.0, 30.0, Floats{{"G12", same(8, 0.41, 0.05)}});
    EXPECT_TRUE(e.empty());
    // Epoch 2: read and spread: the edge off.
    e = ringFixLockUpdate(a, kDay316 + 60.0, 30.0, Floats{{"G12", bothSides(8, 0.35, 0.02)}});
    ASSERT_EQ(e.size(), 1u);
    EXPECT_FALSE(e[0].on);
    EXPECT_EQ(e[0].n, 8u);
    EXPECT_TRUE(a.now.empty());
    // Epoch 3: locked again, a second episode.
    e = ringFixLockUpdate(a, kDay316 + 90.0, 30.0, Floats{{"G12", same(8, 0.41, 0.05)}});
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].on);
    // Epoch 4: absent: the edge off with no link read.
    e = ringFixLockUpdate(a, kDay316 + 120.0, 30.0, Floats{});
    ASSERT_EQ(e.size(), 1u);
    EXPECT_FALSE(e[0].on);
    EXPECT_EQ(e[0].n, 0u);
    EXPECT_EQ(a.epochs_read, 5);
    EXPECT_EQ(a.sat_epochs_read, 4);
    EXPECT_EQ(a.epochs_locked, 3);
    EXPECT_EQ(a.max_count, 1u);
    EXPECT_DOUBLE_EQ(a.max_count_s, kDay316);
    EXPECT_DOUBLE_EQ(a.step_s, 30.0);
    const RingFixLockSat& S = a.sats.at("G12");
    EXPECT_EQ(S.epochs, 3);
    EXPECT_EQ(S.episodes, 2);
    EXPECT_DOUBLE_EQ(S.first_s, kDay316);
    EXPECT_DOUBLE_EQ(S.last_s, kDay316 + 90.0);
    EXPECT_FALSE(S.now);
    EXPECT_EQ(a.sats.count("E31"), 0u);
    EXPECT_EQ(ringFixLockRunEndText(a),
              "5 epochs read (4 satellite-epochs with at least 8 float links); 3 epochs with a locked satellite "
              "(1.5 min); largest count 1 first at 00:00; at the end 0; satellites ever locked: G12 00:00 to 00:01 "
              "(3 epochs, 2 episodes, last fraction +0.41).");
}

TEST(RingFixLockAlarm, NothingReadSaysNone) {
    RingFixLockAlarm a;
    ringFixLockUpdate(a, kDay316, 30.0, {});
    EXPECT_EQ(ringFixLockRunEndText(a),
              "1 epochs read (0 satellite-epochs with at least 8 float links); 0 epochs with a locked satellite "
              "(0.0 min); largest count 0; at the end 0; satellites ever locked: none.");
}

TEST(RingFixLockAlarm, KeyLoadsDefaultOff) {
    GnssConfig off;
    ASSERT_TRUE(loadInto("off", networkConfig("\"enable\": false"), off));
    EXPECT_FALSE(off.getNetworkConfig().ring_fix.lock_alarm);
    GnssConfig on;
    ASSERT_TRUE(loadInto("on", networkConfig("\"lock_alarm\": true"), on));
    EXPECT_TRUE(on.getNetworkConfig().ring_fix.lock_alarm);
}
