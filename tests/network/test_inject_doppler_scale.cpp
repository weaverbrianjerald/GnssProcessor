/**
 * @file test_inject_doppler_scale.cpp
 * @brief The injector's kind `doppler_scale`: one band's Doppler multiplied by a factor, for one constellation at one
 *        station inside a window (the input of the band identity check).
 *
 * Suite: InjectDopplerScale (one file owns it).
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/Inject.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;
using TestSupport::loadNetworkConfigCapturing;

namespace {

constexpr double kFactor = 1.08696;   // E6 over E5a

std::string event(const std::string& fields) {
    return "    \"inject\": { \"events\": [ { \"kind\": \"doppler_scale\", \"tow\": 1000.0, " + fields + " } ] },\n";
}

const std::string kGood = event("\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"D5\", \"factor\": 1.08696, "
                                "\"duration_s\": 60");

RinexObservation obs(const std::string& sat, System sys) {
    RinexObservation o;
    o.satellite = sat;
    o.system = sys;
    o.measurements["L1C"] = 1.0e8;
    o.measurements["C5Q"] = 2.0e7;
    o.measurements["L5Q"] = 0.8e8;
    o.measurements["D1C"] = -1000.0;
    o.measurements["D5Q"] = -746.75;
    return o;
}

SyncedEpoch epochAt(double tow) {
    SyncedEpoch se;
    se.time = GnssTime{2313, tow};
    se.by_station["AAAA"] = {obs("E11", System::Galileo), obs("G11", System::GPS)};
    se.by_station["BBBB"] = {obs("E11", System::Galileo)};
    return se;
}

double value(const SyncedEpoch& se, const std::string& station, std::size_t k, const std::string& code) {
    return se.by_station.at(station).at(k).measurements.at(code);
}

}  // namespace

TEST(InjectDopplerScale, TheEventNeedsAStationAConstellationABandAFactorAndAWindow) {
    const auto ok = loadNetworkConfigCapturing("ids_ok", kGood);
    ASSERT_TRUE(ok.ok) << ok.text;
    ASSERT_EQ(ok.config.getNetworkConfig().inject.events.size(), 1u);
    EXPECT_DOUBLE_EQ(ok.config.getNetworkConfig().inject.events[0].factor, kFactor);
    const std::vector<std::string> bad = {
        "\"sat\": \"E\", \"signal\": \"D5\", \"factor\": 1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E11\", \"signal\": \"D5\", \"factor\": 1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"Z\", \"signal\": \"D5\", \"factor\": 1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"L5\", \"factor\": 1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"D5Q\", \"factor\": 1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"D5\", \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"D5\", \"factor\": -1.1, \"duration_s\": 60",
        "\"station\": \"AAAA\", \"sat\": \"E\", \"signal\": \"D5\", \"factor\": 1.1",
    };
    for (const std::string& fields : bad) EXPECT_FALSE(loadNetworkConfigCapturing("ids_bad", event(fields)).ok) << fields;
}

TEST(InjectDopplerScale, OnlyTheBandsDopplerOfTheConstellationAtTheStationMovesInsideTheWindow) {
    const auto c = loadNetworkConfigCapturing("ids_apply", kGood);
    ASSERT_TRUE(c.ok) << c.text;
    LogManager lm;
    const auto log = std::make_shared<spdlog::logger>("ids", std::make_shared<spdlog::sinks::null_sink_mt>());
    NetworkRunContext ctx(c.config, c.config.getNetworkConfig());
    NetworkRunTraces traces(gnss_test::tempDir());
    NetworkSetupResult setup;
    networkInjectArm(ctx, c.config, lm, log, &setup);
    SyncedEpoch scratch;

    const SyncedEpoch before = epochAt(970.0);
    EXPECT_EQ(&networkInjectEpoch(ctx, log, traces, before, scratch), &before);

    const SyncedEpoch in = epochAt(1000.0);
    const SyncedEpoch& out = networkInjectEpoch(ctx, log, traces, in, scratch);
    EXPECT_DOUBLE_EQ(value(out, "AAAA", 0, "D5Q"), -746.75 * kFactor);
    EXPECT_DOUBLE_EQ(value(out, "AAAA", 0, "D1C"), -1000.0);
    EXPECT_DOUBLE_EQ(value(out, "AAAA", 0, "L5Q"), 0.8e8);
    EXPECT_DOUBLE_EQ(value(out, "AAAA", 0, "C5Q"), 2.0e7);
    EXPECT_DOUBLE_EQ(value(out, "AAAA", 1, "D5Q"), -746.75) << "another constellation";
    EXPECT_DOUBLE_EQ(value(out, "BBBB", 0, "D5Q"), -746.75) << "another station";
    EXPECT_DOUBLE_EQ(value(in, "AAAA", 0, "D5Q"), -746.75) << "the caller's epoch is never changed";

    const SyncedEpoch after = epochAt(1060.0);
    EXPECT_EQ(&networkInjectEpoch(ctx, log, traces, after, scratch), &after);
    EXPECT_EQ(ctx.inject.n_window.at(0), 1);
    EXPECT_TRUE(ctx.inject.release_logged.at(0));
}

TEST(InjectDopplerScale, WithoutADopplerItNeverFires) {
    const auto c = loadNetworkConfigCapturing("ids_nodop", kGood);
    ASSERT_TRUE(c.ok) << c.text;
    LogManager lm;
    const auto log = std::make_shared<spdlog::logger>("ids_n", std::make_shared<spdlog::sinks::null_sink_mt>());
    NetworkRunContext ctx(c.config, c.config.getNetworkConfig());
    NetworkRunTraces traces(gnss_test::tempDir());
    NetworkSetupResult setup;
    networkInjectArm(ctx, c.config, lm, log, &setup);
    SyncedEpoch in, scratch;
    in.time = GnssTime{2313, 1000.0};
    RinexObservation o;
    o.satellite = "E11";
    o.system = System::Galileo;
    o.measurements["L5Q"] = 0.8e8;
    in.by_station["AAAA"] = {o};
    networkInjectEpoch(ctx, log, traces, in, scratch);
    EXPECT_FALSE(ctx.inject.onset_logged.at(0)) << "the run end fails it by name";
}
