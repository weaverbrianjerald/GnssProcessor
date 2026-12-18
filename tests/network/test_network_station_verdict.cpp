/**
 * @file test_network_station_verdict.cpp
 * @brief The station verdict (network.station_verdict, network/qc/StationVerdict.hpp).
 *
 * Covered:
 *   - the keys: off by default; on with planted entries; a malformed planted entry and a verdict
 *     without the congruence screen are refused;
 *   - the guard: a station named at a cold start (before the congruence screen is calibrated, and
 *     in its first minutes of sweeps) is not named; the same station named later is; a station that
 *     joins late is not read in its own first minutes;
 *   - the edges: in -> suspect on a naming over the bar; suspect -> out on a sweep over the bar;
 *     named and confirmed at one epoch goes out at it; a sweep over the bar with no naming does not
 *     make a station suspect; suspect -> in after the clearing time, and a sweep over the bar after
 *     the clearing does not take it out; a chronic episode is reported once; an out station never
 *     returns by the rule (the return is the station-user's, test_network_station_return.cpp); a planted
 *     verdict takes a station out at once;
 *   - rule S: the share against the median, the factor, a median of zero, stations without links;
 *     its tally counts GPS rows only;
 *   - the withhold: nothing out returns the epoch itself; an out station's records leave the epoch,
 *     the others stay, and the counters say how many;
 *   - the run-end report: its counter line is written (every placeholder has its value), names the
 *     stations out and says the return edge is not built; off, it prints nothing.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/qc/StationReturn.hpp"   // StationVerdictWithheld
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svd_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

using S = net::StationVerdictState;
using R = StationVerdictRule;

/// A naming of RAIM's attribution at @p tow with @p prominence, no sweep.
StationVerdictInput naming(double tow, double prominence) {
    StationVerdictInput in;
    in.tow = tow;
    in.prominence = prominence;
    return in;
}

/// A congruence sweep at @p tow with @p t (calibrated unless @p raw).
StationVerdictInput sweep(double tow, double t, bool raw = false) {
    StationVerdictInput in;
    in.tow = tow;
    in.swept = true;
    in.calibrated = !raw;
    in.t = t;
    return in;
}

/// A record past the guard: swept from @p first, calibrated.
net::StationVerdictRecord ready(double first = 0.0) {
    net::StationVerdictRecord r;
    r.first_swept_tow = first;
    r.calibrated = true;
    return r;
}

}  // namespace

TEST(StationVerdictKeys, OffByDefaultOnWithPlantsAndRefusedWithoutItsInstruments) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_verdict);
    EXPECT_TRUE(off.getNetworkConfig().station_verdict_plant.empty());

    GnssConfig on;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_plant"] = {"GAMB00PYF@179970", "S48000SIM@266430.0"};
    }, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_verdict);
    ASSERT_EQ(on.getNetworkConfig().station_verdict_plant.size(), 2u);
    EXPECT_EQ(on.getNetworkConfig().station_verdict_plant[0], "GAMB00PYF@179970");

    GnssConfig bad;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_plant"] = {"GAMB00PYF"};
    }, bad, "bad_plant"));
    GnssConfig blind;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["congruence_screen"] = false;
    }, blind, "blind"));
}

TEST(StationVerdictStep, AStationNamedAtAColdStartIsNotNamedTheSameStationLaterIs) {
    // A cold network's ignition: RAIM names stations with prominences in the thousands in its first minutes,
    // while the congruence screen is not calibrated (t against a sigma of 1).
    net::StationVerdictRecord r;
    const double t0 = 172800.0;
    for (int k = 0; k <= 50; ++k) {   // 25 minutes of uncalibrated sweeps every 30 s, a naming of 1663 at minute 3
        StationVerdictInput in = sweep(t0 + 30.0 * k, 50.0, /*raw=*/true);
        if (k == 6) in.prominence = 1663.0;
        const StationVerdictEdges e = stationVerdictStep(r, in);
        EXPECT_FALSE(e.suspect || e.out);
        if (k == 6) EXPECT_TRUE(e.guarded);
    }
    EXPECT_EQ(r.state, S::In);
    EXPECT_FALSE(r.calibrated);
    // Calibrated from minute 26 on: a naming over the bar at minute 31 is read.
    EXPECT_FALSE(stationVerdictStep(r, sweep(t0 + 26 * 60.0, 1.0)).suspect);
    EXPECT_TRUE(r.calibrated);
    const StationVerdictEdges e = stationVerdictStep(r, naming(t0 + 31 * 60.0, 70.2));
    EXPECT_TRUE(e.suspect);
    EXPECT_TRUE(e.named);
    EXPECT_EQ(r.state, S::Suspect);
}

TEST(StationVerdictStep, AStationThatJoinsLateIsNotReadInItsFirstMinutes) {
    net::StationVerdictRecord r;
    const double join = 200000.0;
    EXPECT_FALSE(stationVerdictStep(r, sweep(join, 1.0)).suspect);   // its first sweep, calibrated
    const StationVerdictEdges early = stationVerdictStep(r, naming(join + R::kStationGuardS - 30.0, 300.0));
    EXPECT_FALSE(early.suspect);
    EXPECT_TRUE(early.guarded);
    EXPECT_TRUE(stationVerdictStep(r, naming(join + R::kStationGuardS, 300.0)).suspect);
}

TEST(StationVerdictStep, ANamingMakesASuspectAndASweepOverTheBarConfirmsItOut) {
    net::StationVerdictRecord r = ready();
    EXPECT_FALSE(stationVerdictStep(r, naming(5000.0, R::kSuspectProminence)).suspect);   // at the bar: not over it
    EXPECT_TRUE(stationVerdictStep(r, naming(5030.0, 57.6)).suspect);
    EXPECT_FALSE(stationVerdictStep(r, sweep(5100.0, R::kOutT)).out);   // at the bar: not over it
    EXPECT_EQ(r.state, S::Suspect);
    const StationVerdictEdges e = stationVerdictStep(r, sweep(5400.0, 23.5));
    EXPECT_TRUE(e.out);
    EXPECT_EQ(r.state, S::Out);
    EXPECT_EQ(r.out_tow, 5400.0);
    EXPECT_EQ(r.out_t, 23.5);
    EXPECT_FALSE(r.planted);
}

TEST(StationVerdictStep, NamedAndConfirmedAtOneEpochGoesOutAtIt) {
    net::StationVerdictRecord r = ready();
    StationVerdictInput in = sweep(6000.0, 40.0);
    in.prominence = 120.0;
    const StationVerdictEdges e = stationVerdictStep(r, in);
    EXPECT_TRUE(e.suspect);
    EXPECT_TRUE(e.out);
    EXPECT_EQ(r.state, S::Out);
}

TEST(StationVerdictStep, ASweepOverTheBarAloneDoesNotMakeASuspect) {
    net::StationVerdictRecord r = ready();
    for (int k = 0; k < 20; ++k) {
        const StationVerdictEdges e = stationVerdictStep(r, sweep(7000.0 + 300.0 * k, 9.0));
        EXPECT_FALSE(e.suspect || e.out);
    }
    EXPECT_EQ(r.state, S::In);
}

TEST(StationVerdictStep, ASuspectNotNamedForTheClearingTimeIsClearedAndThenNotTakenOut) {
    net::StationVerdictRecord r = ready();
    ASSERT_TRUE(stationVerdictStep(r, naming(8000.0, 45.0)).suspect);
    EXPECT_FALSE(stationVerdictStep(r, sweep(8000.0 + R::kClearQuietS - 30.0, 1.0)).cleared);
    const StationVerdictEdges c = stationVerdictStep(r, sweep(8000.0 + R::kClearQuietS, 1.0));
    EXPECT_TRUE(c.cleared);
    EXPECT_EQ(r.state, S::In);
    EXPECT_FALSE(stationVerdictStep(r, sweep(8000.0 + R::kClearQuietS + 300.0, 30.0)).out);
    EXPECT_EQ(r.state, S::In);
    // A new naming opens a new episode.
    EXPECT_TRUE(stationVerdictStep(r, naming(8000.0 + R::kClearQuietS + 600.0, 45.0)).suspect);
}

TEST(StationVerdictStep, AChronicEpisodeIsReportedOnce) {
    net::StationVerdictRecord r = ready();
    int chronic = 0;
    for (int k = 0; k <= 200; ++k) {   // named every 30 s for 100 minutes, never confirmed
        const StationVerdictEdges e = stationVerdictStep(r, naming(9000.0 + 30.0 * k, 41.0));
        chronic += e.chronic ? 1 : 0;
    }
    EXPECT_EQ(chronic, 1);
    EXPECT_EQ(r.state, S::Suspect);
    EXPECT_TRUE(r.chronic_reported);
}

TEST(StationVerdictStep, AnOutStationNeverReturnsTheReturnEdgeIsNotBuilt) {
    net::StationVerdictRecord r = ready();
    StationVerdictInput in = sweep(10000.0, 9.0);
    in.prominence = 90.0;
    ASSERT_TRUE(stationVerdictStep(r, in).out);
    for (int k = 1; k < 500; ++k) {
        const StationVerdictEdges e = stationVerdictStep(r, sweep(10000.0 + 30.0 * k, 0.5));
        EXPECT_FALSE(e.cleared || e.suspect || e.out);
    }
    EXPECT_EQ(r.state, S::Out);
    EXPECT_EQ(r.out_tow, 10000.0);
}

TEST(StationVerdictStep, APlantedVerdictTakesTheStationOutAtOnce) {
    net::StationVerdictRecord r;   // not even calibrated
    StationVerdictInput in;
    in.tow = 179970.0;
    in.planted = true;
    const StationVerdictEdges e = stationVerdictStep(r, in);
    EXPECT_TRUE(e.out);
    EXPECT_EQ(r.state, S::Out);
    EXPECT_TRUE(r.planted);
    EXPECT_EQ(r.out_tow, 179970.0);
}

TEST(StationVerdictRuleS, TheShareAgainstTheMedianTimesTheFactor) {
    // Shares 0.01, 0.01, 0.02, 0.09, 0.08: median 0.02; 8 times it is 0.16: nobody.
    EXPECT_TRUE(stationVerdictRuleS({100, 100, 100, 100, 100}, {1, 1, 2, 9, 8}, 8.0).empty());
    // A station at 0.20 against a median of 0.02 is named; a station without links is not in the median.
    const std::vector<std::size_t> n = stationVerdictRuleS({100, 100, 0, 100, 100, 100}, {2, 2, 0, 20, 1, 3}, 8.0);
    ASSERT_EQ(n.size(), 1u);
    EXPECT_EQ(n[0], 3u);
    // A median of zero names nobody, however many refusals one station has.
    EXPECT_TRUE(stationVerdictRuleS({100, 100, 100}, {0, 0, 50}, 8.0).empty());
}

TEST(StationVerdictRuleS, TheTallyCountsGpsRowsOnly) {
    StationVerdictCounters c;
    stationVerdictTallyLink(c, 2, "G05", true, 0.0);
    stationVerdictTallyLink(c, 2, "G07", false, 0.0);
    stationVerdictTallyLink(c, 2, "E11", true, 0.0);
    stationVerdictTallyLink(c, 0, "C19", true, 0.0);
    stationVerdictTallyLink(c, -1, "G05", true, 0.0);
    ASSERT_EQ(c.sv_rs_links.size(), 3u);
    EXPECT_EQ(c.sv_rs_links[2], 2);
    EXPECT_EQ(c.sv_rs_fraction[2], 1);
    EXPECT_EQ(c.sv_rs_links[0], 0);
}

TEST(StationVerdictWithhold, NothingOutReturnsTheEpochItselfAnOutStationLeavesIt) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict"] = true; }, cfg, "withhold"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    SyncedEpoch se;
    se.by_station["AAAA"].resize(9);
    se.by_station["BBBB"].resize(7);
    SyncedEpoch scratch;
    StationVerdictWithheld withheld;
    EXPECT_EQ(&networkStationVerdictWithhold(fx.run(), se, scratch, withheld), &se);
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict).state = S::Suspect;
    EXPECT_EQ(&networkStationVerdictWithhold(fx.run(), se, scratch, withheld), &se);   // a suspect keeps its data
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict).state = S::Out;
    const SyncedEpoch& out = networkStationVerdictWithhold(fx.run(), se, scratch, withheld);
    EXPECT_EQ(&out, &scratch);
    EXPECT_EQ(out.by_station.at("AAAA").size(), 9u);
    EXPECT_TRUE(out.by_station.at("BBBB").empty());
    EXPECT_EQ(se.by_station.at("BBBB").size(), 7u);   // the input is untouched
    EXPECT_EQ(fx.ctx().counters.sv_withheld_station_epochs, 1);
    EXPECT_EQ(fx.ctx().counters.sv_withheld_records, 7);
    EXPECT_TRUE(withheld.empty());   // kept only for the return's station-users
}

TEST(StationVerdictRunEnd, TheCounterLineIsWrittenAndSaysTheReturnIsNotBuilt) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict"] = true; }, cfg, "runend"));
    std::ostringstream text;
    auto log = std::make_shared<spdlog::logger>("svd_runend", std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    log->set_level(spdlog::level::info);
    NetworkTestRun fx(cfg, log);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict).state = S::Out;
    fx.ctx().counters.sv_out = 1;
    fx.ctx().counters.sv_report.push_back("OUT BBBB at tow 266760.0 (rule)");
    NetworkRun& run = fx.run();
    const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
    const NetworkRunEndView view{fx.ctx(), fx.config(), log, fx.traces(), fx.setup(), inputs, /*loop_ms=*/0.0};
    EXPECT_EQ(networkStationVerdictRunEnd(view), 0);
    log->flush();
    const std::string out = text.str();
    EXPECT_NE(out.find("THE RETURN EDGE IS NOT BUILT"), std::string::npos) << out;
    EXPECT_NE(out.find("first 600 s of sweeps"), std::string::npos) << out;
    EXPECT_NE(out.find("0 suspect, 1 out: BBBB"), std::string::npos) << out;
    EXPECT_NE(out.find("OUT BBBB at tow 266760.0"), std::string::npos) << out;
    EXPECT_NE(out.find("rule S: measure only"), std::string::npos) << out;

    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "runend_off"));
    std::ostringstream quiet;
    auto qlog = std::make_shared<spdlog::logger>("svd_runend_off", std::make_shared<spdlog::sinks::ostream_sink_mt>(quiet));
    NetworkTestRun fo(off, qlog);
    NetworkRun& ro = fo.run();
    const NetworkRunEndInputs io{ro.engines, ro.emit, ro.timing, ro.closed_loop};
    const NetworkRunEndView vo{fo.ctx(), fo.config(), qlog, fo.traces(), fo.setup(), io, /*loop_ms=*/0.0};
    EXPECT_EQ(networkStationVerdictRunEnd(vo), 0);
    qlog->flush();
    EXPECT_TRUE(quiet.str().empty()) << quiet.str();
}
