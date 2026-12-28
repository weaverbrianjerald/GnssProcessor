/**
 * @file test_network_station_position_pull.cpp
 * @brief The pull of a station's carried position (network/carry/StationPositionPrior.hpp,
 *        stationPositionPull): the number a naming rule of the station verdict reads.
 *
 * Cases:
 *  - The pull is the trigger study's: sqrt((e^2 + n^2) / sigma_h^2 + u^2 / sigma_u^2) at the
 *    network's birth sigmas, readable and in the frame set for a station carried at the last
 *    harvest.
 *  - A station re-born at the verdict's return divides by the station-user's stated sigma, per
 *    axis; it is readable and out of the frame set, and the time since the re-birth is given.
 *  - After an earthquake opening has ended the sigma stated at that end counts beside the birth sigma.
 *  - An axis stamped before the network's last harvest (the station out of the solve then), or an
 *    axis without an entry, makes the pull not readable.
 *  - An open station (network.station_position_sigma_by_station with a start time) is read before
 *    its start time and is in its rejoin period after it: not readable, the time since the opening
 *    given.
 *  - With the up held (sigma_u 0) the pull reads east and north only.
 *  - The run's form equals the form without the run; with the prior off nothing is readable.
 */

#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kSigH  = 0.003;   // the prior's keys of these cases
constexpr double kSigU  = 0.010;
constexpr double kNow   = 1.0e9;   // continuous GPS seconds, the epoch of the reading
constexpr double kTowOf = 1.0e9 - 604800.0 * 1653.0;   // kNow's second of the week (GPS week 1653)

bool loadPrior(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag,
               bool prior_on = true) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    if (prior_on) {
        j["network"]["station_position_prior"]     = true;
        j["network"]["station_position_sigma_h_m"] = kSigH;
        j["network"]["station_position_sigma_u_m"] = kSigU;
        j["network"]["station_position_q_h_m2_s"]  = 0.0;
        j["network"]["station_position_q_u_m2_s"]  = 0.0;
        j["network"]["station_position_frame"]     = "rate_nnt";
    }
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_spl_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

LocalCarry carried(double value, double sigma, double last_seen_s) {
    LocalCarry lc{};
    lc.value_abs   = value;
    lc.var         = sigma * sigma;
    lc.last_seen_s = last_seen_s;
    return lc;
}

/// A station carried on all three axes at the last harvest @p seen_s.
net::StationPositionCarry three(double e, double n, double u, double seen_s) {
    net::StationPositionCarry pc;
    pc.enu[0] = carried(e, 0.001, seen_s);
    pc.enu[1] = carried(n, 0.001, seen_s);
    pc.enu[2] = carried(u, 0.002, seen_s);
    return pc;
}

}  // namespace

TEST(StationPositionPull, ThePullIsTheTriggersAtTheNetworksBirthSigma) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "formula"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    const net::StationPositionCarry pc = three(0.006, 0.008, 0.010, kNow);
    const StationPositionPull p = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_TRUE(p.carried);
    EXPECT_TRUE(p.fresh);
    EXPECT_TRUE(p.readable);
    EXPECT_TRUE(p.in_frame_set);
    EXPECT_FALSE(p.opened);
    EXPECT_FALSE(p.reborn);
    EXPECT_EQ(p.axes, 3);
    EXPECT_EQ(p.since_birth_s, -1.0);
    const double want = std::sqrt((0.006 * 0.006 + 0.008 * 0.008) / (kSigH * kSigH) + 1.0);
    EXPECT_NEAR(p.pull, want, 1e-12);
    EXPECT_NEAR(p.offset_enu[1], 0.008, 1e-15);
    EXPECT_NEAR(p.sigma_enu[2], 0.002, 1e-15);
    EXPECT_EQ(p.birth_sigma_enu[0], kSigH);
    EXPECT_EQ(p.birth_sigma_enu[2], kSigU);
}

TEST(StationPositionPull, AReBornStationDividesByItsStatedSigma) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "reborn"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    net::StationPositionCarry pc = three(0.0, 0.0, 0.0, kNow - 30.0);
    stationPositionRebirth(pc, {0.0022, 0.0023, 0.0100}, kNow - 3600.0);   // M3's S48 at its adoption
    pc.enu[0] = carried(0.0110, 0.0017, kNow);
    pc.enu[1] = carried(0.0, 0.0017, kNow);
    pc.enu[2] = carried(-0.0100, 0.0088, kNow);
    const StationPositionPull p = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_TRUE(p.reborn);
    EXPECT_TRUE(p.readable);
    EXPECT_FALSE(p.in_frame_set);
    EXPECT_EQ(p.since_birth_s, 3600.0);
    EXPECT_NEAR(p.pull, std::sqrt(25.0 + 1.0), 1e-12);
    EXPECT_EQ(p.birth_sigma_enu[0], 0.0022);
    EXPECT_EQ(p.birth_sigma_enu[1], 0.0023);
    EXPECT_EQ(p.birth_sigma_enu[2], 0.0100);
}

// An earthquake opening ended while the position was known to centimetres (S03000SIM, restarted in an hour's stop and never
// moved): the station goes on to its true place, and that is no pull.  With a small sigma at that end the same way is one.
TEST(StationPositionPull, AfterAnOpeningTheSigmaStatedAtItsEndCounts) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "rejoined"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    net::StationPositionCarry pc = three(-0.0035, 0.0047, -0.0086, kNow);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s     = kNow - 4800.0;
    pc.opening->joined_s   = kNow - 1500.0;
    pc.opening->joined_enu = {0.0216, -0.0505, -0.0316};
    const std::array<double, 3> d{-0.0251, 0.0552, 0.0230}, birth{kSigH, kSigH, kSigU};
    const auto expected = [&](const std::array<double, 3>& s) {
        double sum = 0.0;
        for (std::size_t a = 0; a < 3; ++a) sum += d[a] * d[a] / (birth[a] * birth[a] + s[a] * s[a]);
        return std::sqrt(sum);
    };
    pc.opening->joined_sigma_enu = {0.0181, 0.0349, 0.0555};
    const StationPositionPull wide = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_TRUE(wide.readable);
    EXPECT_EQ(wide.since_birth_s, 1500.0);
    EXPECT_NEAR(wide.offset_enu[1], 0.0552, 1e-15);
    EXPECT_NEAR(wide.pull, expected({0.0181, 0.0349, 0.0555}), 1e-9);
    EXPECT_LT(wide.pull, 3.0);     // under it
    pc.opening->joined_sigma_enu = {0.002, 0.002, 0.004};
    const StationPositionPull narrow = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_NEAR(narrow.pull, expected({0.002, 0.002, 0.004}), 1e-9);
    EXPECT_GT(narrow.pull, 5.0);   // over the verdict's bar: named
    // A re-birth after the opening: the pull is read about the coordinate of the return, at its own sigmas.
    stationPositionRebirth(pc, {0.0022, 0.0023, 0.0100}, kNow - 600.0);
    pc.enu = three(0.0110, 0.0, 0.0, kNow).enu;
    const StationPositionPull reborn = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_NEAR(reborn.pull, 5.0, 1e-12);
}

TEST(StationPositionPull, AStaleOrMissingAxisIsNotRead) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "stale"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    // Out of the solve at the network's last harvest: every axis stamped one epoch earlier.
    const net::StationPositionCarry out = three(0.05, 0.0, 0.0, kNow - 30.0);
    const StationPositionPull po = stationPositionPull(k, &out, "AAAA", kNow, kNow);
    EXPECT_TRUE(po.carried);
    EXPECT_FALSE(po.fresh);
    EXPECT_FALSE(po.readable);
    EXPECT_FALSE(po.in_frame_set);
    // One axis stale.
    net::StationPositionCarry one = three(0.0, 0.0, 0.0, kNow);
    one.enu[2]->last_seen_s = kNow - 30.0;
    EXPECT_FALSE(stationPositionPull(k, &one, "AAAA", kNow, kNow).readable);
    // One axis without an entry (re-born and not harvested yet, or no column).
    net::StationPositionCarry gap = three(0.0, 0.0, 0.0, kNow);
    gap.enu[1].reset();
    const StationPositionPull pg = stationPositionPull(k, &gap, "AAAA", kNow, kNow);
    EXPECT_FALSE(pg.carried);
    EXPECT_FALSE(pg.readable);
    // No entry at all.
    EXPECT_FALSE(stationPositionPull(k, nullptr, "AAAA", kNow, kNow).readable);
}

TEST(StationPositionPull, AnOpenStationIsInItsRejoinPeriod) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json& j) {
        j["network"]["station_position_sigma_by_station"] = nlohmann::json::array(
            {{{"station", "S48000SIM"}, {"sigma_h_m", 0.20}, {"sigma_u_m", 0.20}, {"from_tow", kTowOf - 600.0}}});
    }, cfg, "open"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    const net::StationPositionCarry pc = three(0.006, 0.0, 0.0, kNow);
    // Before the start time: the network's sigma, read.
    const StationPositionPull before = stationPositionPull(k, &pc, "S48000SIM", kNow - 900.0, kNow);
    EXPECT_FALSE(before.opened);
    EXPECT_EQ(before.birth_sigma_enu[0], kSigH);
    // After it: open, in its rejoin period, not read.
    const StationPositionPull after = stationPositionPull(k, &pc, "S48000SIM", kNow, kNow);
    EXPECT_TRUE(after.opened);
    EXPECT_FALSE(after.readable);
    EXPECT_FALSE(after.in_frame_set);
    EXPECT_EQ(after.birth_sigma_enu[0], 0.20);
    EXPECT_NEAR(after.since_birth_s, 600.0, 1e-6);
    // Another station is not affected.
    EXPECT_TRUE(stationPositionPull(k, &pc, "AAAA", kNow, kNow).readable);
}

TEST(StationPositionPull, WithTheUpHeldThePullReadsTheHorizontal) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json& j) { j["network"]["station_position_sigma_u_m"] = 0.0; }, cfg, "uphold"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    net::StationPositionCarry pc = three(0.003, 0.004, 0.0, kNow);
    pc.enu[2].reset();   // the split never estimates the up
    const StationPositionPull p = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_TRUE(p.readable);
    EXPECT_EQ(p.axes, 2);
    EXPECT_NEAR(p.pull, std::sqrt(1.0 + 16.0 / 9.0), 1e-12);
}

TEST(StationPositionPull, TheRunsFormEqualsTheFormWithoutTheRunAndNothingIsReadWithThePriorOff) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "ctx"));
    NetworkTestRun fx(cfg);
    net::put(fx.ctx().entities.stations, StationId{0}, &net::StationState::pos) = three(0.006, 0.0, 0.0, kNow);
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::pos) = three(0.0, 0.009, 0.0, kNow - 30.0);
    const StationPositionPull a = stationPositionPullOf(fx.ctx(), 0, "AAAA", kNow);
    EXPECT_TRUE(a.readable);
    EXPECT_NEAR(a.pull, 2.0, 1e-12);
    const StationPositionPull b = stationPositionPullOf(fx.ctx(), 1, "BBBB", kNow);   // out at the last harvest
    EXPECT_FALSE(b.readable);
    EXPECT_FALSE(stationPositionPullOf(fx.ctx(), 2, "CCCC", kNow).carried);         // no entry

    GnssConfig off;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, off, "off", /*prior_on=*/false));
    const NetworkKnobs k = NetworkKnobs::snapshot(off, off.getNetworkConfig());
    const net::StationPositionCarry pc = three(0.05, 0.0, 0.0, kNow);
    const StationPositionPull p = stationPositionPull(k, &pc, "AAAA", kNow, kNow);
    EXPECT_FALSE(p.readable);
    EXPECT_FALSE(p.carried);
    EXPECT_EQ(p.pull, 0.0);
}
