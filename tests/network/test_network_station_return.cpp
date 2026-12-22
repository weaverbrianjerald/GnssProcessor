/**
 * @file test_network_station_return.cpp
 * @brief The return of a station the verdict took out (network.station_verdict_return,
 *        network/qc/StationReturn.hpp).
 *
 * Covered:
 *   - the key: off by default; on with the verdict; refused without the verdict;
 *   - the proof: a still series settles at the first epoch all four bars allow (61 epochs: 60 of
 *     held pairs, six complete windows before the open one); a series drifting 2 cm an hour never
 *     settles in 3 hours (the window means spread); a stated sigma over the bar does not settle; a
 *     break in the hold starts the count again;
 *   - the floors: 1.9 cm east is no move, 2.1 cm is, 1.5 cm east and north together (2.1 cm) is,
 *     4.1 cm up is, 2.1 cm east with a stated sigma of 1 cm is not (under 3 sigmas);
 *   - the edges: the return puts the station in with its cold entry pending, its guard started again
 *     and its suspect episode closed; every out edge is counted, by the rule and planted;
 *   - the held coordinate: one move shifts the coordinate, the model state and the position slots'
 *     linearization points by the same vector;
 *   - the withhold keeps what it takes out for the station-users only with the return armed;
 *   - the cold return drops the returned station's carries once and clears its pending mark;
 *   - the snapshot: an adopted coordinate round-trips through the station memory section (matched by
 *     name), and a run without the return refuses the section.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svr_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// One epoch of a still station-user: @p offset (m), the sigmas, held pairs or not.
StationUserEpoch still(const Eigen::Vector3d& offset, bool held = true, double sig_h = 0.002, double sig_u = 0.008) {
    StationUserEpoch e;
    e.offset_enu = offset;
    e.sigma_enu = Eigen::Vector3d(sig_h, sig_h, sig_u);
    e.held = held;
    return e;
}

/// Step @p p with @p n epochs from @p make (epoch index in); the 1-based epoch it settled at, or 0.
long long settleAt(StationUserProof& p, int n, const std::function<StationUserEpoch(int)>& make) {
    for (int k = 0; k < n; ++k)
        if (stationUserProofStep(p, make(k))) return k + 1;
    return 0;
}

}  // namespace

TEST(StationReturnKey, OffByDefaultOnWithTheVerdictRefusedWithoutIt) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_verdict_return);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_verdict_return);
    GnssConfig alone;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_return"] = true; }, alone, "alone"));
}

TEST(StationReturnProof, AStillSeriesSettlesAtTheFirstEpochAllFourBarsAllow) {
    StationUserProof p;
    const long long at = settleAt(p, 400, [](int k) {
        return still(Eigen::Vector3d(0.004 + 0.0005 * std::sin(k), -0.002, 0.010 + 0.002 * std::cos(k)));
    });
    EXPECT_EQ(at, StationUserRule::kIntegerEpochs + 1);
    EXPECT_TRUE(p.settled);
    EXPECT_NEAR(p.at.offset_enu.y(), -0.002, 1e-12);
}

TEST(StationReturnProof, ASeriesDriftingTwoCentimetresAnHourNeverSettlesInThreeHours) {
    StationUserProof p;
    const double per_epoch = 0.02 / 120.0;   // 2 cm an hour at 30 s
    EXPECT_EQ(settleAt(p, 360, [&](int k) { return still(Eigen::Vector3d(per_epoch * k, 0.0, 0.0)); }), 0);
    EXPECT_FALSE(p.settled);
    // At 1 cm an hour the six windows span under 0.5 cm: it settles.
    StationUserProof slow;
    EXPECT_GT(settleAt(slow, 360, [&](int k) { return still(Eigen::Vector3d(0.5 * per_epoch * k, 0.0, 0.0)); }), 0);
}

TEST(StationReturnProof, AStatedSigmaOverTheBarDoesNotSettle) {
    StationUserProof p;
    EXPECT_EQ(settleAt(p, 300, [](int) { return still(Eigen::Vector3d(0.0, 0.0, 0.0), true, 0.002, 0.011); }), 0);
    StationUserProof h;
    EXPECT_EQ(settleAt(h, 300, [](int) { return still(Eigen::Vector3d(0.0, 0.0, 0.0), true, 0.0031, 0.008); }), 0);
}

TEST(StationReturnProof, ABreakInTheHoldStartsTheCountAgain) {
    StationUserProof p;
    const long long at = settleAt(p, 400, [](int k) { return still(Eigen::Vector3d(0.0, 0.0, 0.0), k != 49); });
    EXPECT_EQ(at, 50 + StationUserRule::kIntegerEpochs);
}

TEST(StationReturnFloors, TheFloorsAndTheStatedSigma) {
    const Eigen::Vector3d s(0.002, 0.002, 0.008);
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(0.019, 0.0, 0.0), s).adopt);
    EXPECT_TRUE(stationUserMoveOf(Eigen::Vector3d(0.021, 0.0, 0.0), s).adopt);
    EXPECT_TRUE(stationUserMoveOf(Eigen::Vector3d(0.015, 0.015, 0.0), s).adopt);
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(0.021, 0.0, 0.0), Eigen::Vector3d(0.01, 0.01, 0.01)).adopt);
    // Inside the vertical floor, or within its stated sigmas: neither adopted nor antenna-like.
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(0.0, 0.0, 0.039), s).up_only);
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(0.0, 0.0, 0.045), Eigen::Vector3d(0.002, 0.002, 0.02)).up_only);
}

TEST(StationReturnFloors, AnUpOnlyOffsetIsReturnedNeverAdoptedAHorizontalMoveIsAdoptedWhole) {
    // The station-user's height at an Indian field station on a day its coordinate was right to millimetres:
    // 9 cm low at a stated 1 cm.  Up only: returned at the held coordinate, counted antenna-like.
    const StationUserMove lck4 = stationUserMoveOf(Eigen::Vector3d(0.0032, -0.0040, -0.0897),
                                                   Eigen::Vector3d(0.0021, 0.0020, 0.0100));
    EXPECT_FALSE(lck4.adopt);
    EXPECT_TRUE(lck4.up_only);
    const StationUserMove up9 = stationUserMoveOf(Eigen::Vector3d(0.0, 0.0, 0.09), Eigen::Vector3d(0.002, 0.002, 0.008));
    EXPECT_FALSE(up9.adopt);
    EXPECT_TRUE(up9.up_only);
    // An earthquake's move: 20 cm horizontal with 5 cm up, adopted (whole: the settled position replaces the
    // held coordinate, its up with it), and not antenna-like.
    const StationUserMove quake = stationUserMoveOf(Eigen::Vector3d(0.20, 0.0, 0.05), Eigen::Vector3d(0.002, 0.002, 0.008));
    EXPECT_TRUE(quake.adopt);
    EXPECT_FALSE(quake.up_only);
    EXPECT_TRUE(stationUserMoveOf(Eigen::Vector3d(0.20, 0.0, -0.05), Eigen::Vector3d(0.002, 0.002, 0.008)).adopt);
}

TEST(StationReturnEdge, TheReturnPutsTheStationInColdWithItsGuardStartedAgain) {
    net::StationVerdictRecord r;
    r.first_swept_s = 0.0;
    r.calibrated = true;
    StationVerdictInput named;
    named.now_s = 1000.0;
    named.prominence = 70.0;
    stationVerdictStep(r, named);
    StationVerdictInput swept;
    swept.now_s = 1030.0;
    swept.swept = true;
    swept.calibrated = true;
    swept.t = 15.0;
    EXPECT_TRUE(stationVerdictStep(r, swept).out);
    EXPECT_EQ(r.out_edges, 1);
    stationVerdictReturned(r, 604800.0 + 5000.0);
    EXPECT_EQ(r.state, net::StationVerdictState::In);
    EXPECT_TRUE(r.return_pending);
    EXPECT_DOUBLE_EQ(r.returned_s, 604800.0 + 5000.0);
    EXPECT_LT(r.first_swept_s, 0.0);
    EXPECT_LT(r.suspect_since_s, 0.0);
    // Its first sweeps back are guarded: a naming at once is not read.
    StationVerdictInput back = swept;
    back.now_s = 5030.0;
    back.prominence = 70.0;
    const StationVerdictEdges e = stationVerdictStep(r, back);
    EXPECT_TRUE(e.guarded);
    EXPECT_FALSE(e.suspect);
    // A planted out edge is counted too.
    StationVerdictInput plant;
    plant.now_s = 6000.0;
    plant.planted = true;
    EXPECT_TRUE(stationVerdictStep(r, plant).out);
    EXPECT_EQ(r.out_edges, 2);
}

TEST(StationReturnCoordinate, OneMoveShiftsTheThreeCopies) {
    NetStation sta;
    sta.ecef = Eigen::Vector3d(-2700000.0, -4300000.0, 3850000.0);
    sta.pstate.position = sta.ecef;
    sta.params.slots.resize(4);
    sta.params.position = {1, 2, 3};
    for (int a = 0; a < 3; ++a) sta.params.slots[static_cast<std::size_t>(a + 1)].x_lin = sta.ecef(a);
    const Eigen::Vector3d d(0.12, -0.05, 0.08);
    const Eigen::Vector3d before = sta.ecef;
    moveStationHeldCoordinate(sta, d);
    for (int a = 0; a < 3; ++a) {
        EXPECT_DOUBLE_EQ(sta.ecef(a), before(a) + d(a));
        EXPECT_DOUBLE_EQ(sta.pstate.position(a), sta.ecef(a));
        EXPECT_DOUBLE_EQ(sta.params.slots[static_cast<std::size_t>(a + 1)].x_lin, before(a) + d(a));
    }
    EXPECT_DOUBLE_EQ(sta.params.slots[0].x_lin, 0.0);
}

TEST(StationReturnWithhold, WhatTheWithholdTakesOutIsKeptOnlyWithTheReturn) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, cfg, "withhold"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    SyncedEpoch se;
    se.by_station["AAAA"].resize(9);
    se.by_station["BBBB"].resize(7);
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict).state = net::StationVerdictState::Out;
    SyncedEpoch scratch;
    StationVerdictWithheld withheld;
    const SyncedEpoch& out = networkStationVerdictWithhold(fx.run(), se, scratch, withheld);
    EXPECT_TRUE(out.by_station.at("BBBB").empty());
    ASSERT_EQ(withheld.count("BBBB"), 1u);
    EXPECT_EQ(withheld.at("BBBB").size(), 7u);
    EXPECT_EQ(withheld.count("AAAA"), 0u);
}

TEST(StationReturnCold, TheColdReturnRunsOnceAndClearsTheMark) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, cfg, "cold"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    (void)net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::zwd);   // one carried state
    net::StationVerdictRecord& r = net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    stationVerdictReturned(r, 1000.0);
    SyncedEpoch se;
    NetworkEpoch ep(se);
    networkStationVerdictColdReturn(fx.run(), ep);
    EXPECT_EQ(fx.ctx().counters.sv_cold_returns, 1);
    EXPECT_GE(fx.ctx().counters.sv_cold_carries, 1);
    EXPECT_FALSE(net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict)->return_pending);
    networkStationVerdictColdReturn(fx.run(), ep);
    EXPECT_EQ(fx.ctx().counters.sv_cold_returns, 1);
}

TEST(StationReturnSnapshot, TheAdoptedCoordinateRoundTripsAndARunWithoutTheReturnRefusesIt) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, cfg, "snap"));
    const Eigen::Vector3d a0(-2493304.99, -4655214.79, 3565497.67), b0(-2281621.75, -1453585.08, 5756964.89);
    const Eigen::Vector3d moved = b0 + Eigen::Vector3d(0.1234567891, -0.0456789012, 0.0789012345);
    NetworkTestRun writer(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        writer.setup().stations.emplace_back();
        writer.setup().stations.back().name = name;
    }
    writer.setup().stations[0].ecef = a0;
    writer.setup().stations[1].ecef = moved;
    net::StationVerdictRecord r;
    r.adoptions = 1;
    r.out_edges = 1;
    r.returned_s = 604800.0 * 2444 + 270000.0;
    net::put(writer.ctx().entities.stations, StationId{1}, &net::StationState::verdict) = r;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.run(), n);
    EXPECT_NE(text.find("SA,BBBB,"), std::string::npos) << text;
    EXPECT_EQ(text.find("SA,AAAA,"), std::string::npos) << text;

    NetworkTestRun leg(cfg);
    for (const char* name : {"BBBB", "AAAA"}) {   // another roster order: matched by name
        leg.setup().stations.emplace_back();
        leg.setup().stations.back().name = name;
    }
    leg.setup().stations[0].ecef = b0;
    leg.setup().stations[0].pstate.position = b0;
    leg.setup().stations[1].ecef = a0;
    leg.ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.run());
    EXPECT_EQ(leg.ctx().counters.station_memory_adoptions_restored, 1);
    EXPECT_EQ(leg.ctx().counters.station_memory_refused_malformed, 0);
    for (int a = 0; a < 3; ++a) {
        EXPECT_DOUBLE_EQ(leg.setup().stations[0].ecef(a), moved(a));
        EXPECT_DOUBLE_EQ(leg.setup().stations[0].pstate.position(a), moved(a));
        EXPECT_EQ(leg.setup().stations[1].ecef(a), a0(a));
    }
    const net::StationVerdictRecord* back = net::get(leg.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->adoptions, 1);
    EXPECT_EQ(back->returned_s, r.returned_s);

    // A run with the verdict but without the return refuses the section (its fingerprint differs).
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict"] = true; }, off, "snap_off"));
    EXPECT_FALSE(networkStationMemorySectionRefusal(text, off).empty());
    EXPECT_TRUE(networkStationMemorySectionRefusal(text, cfg).empty());
}
