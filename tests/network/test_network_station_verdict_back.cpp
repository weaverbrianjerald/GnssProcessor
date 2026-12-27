/**
 * @file test_network_station_verdict_back.cpp
 * @brief A planted verdict with a return time (network.station_verdict_plant "STATION@out@back"): the operator's
 *        out-and-back (network/qc/StationVerdict.hpp, network/qc/StationReturn.hpp).
 *
 * Covered:
 *   - the key: "STATION@tow" and "STATION@out@back" load, a return time under the out time as the next week's; a
 *     return time equal to the out time, one of 604,800 s or more, an empty one, or one without
 *     network.station_verdict_return is refused;
 *   - the out edge keeps the return time, the return clears it;
 *   - the return seam: before the return time the station is out by the operator's word: no station-user though its
 *     data arrive, no return, no settle limit; at it the proof starts, as any return's, with the full settle limit
 *     from there, counted once; a plant without a return time never starts one by itself;
 *   - a warm resume: the station memory keeps the station out, its return time read from the plants again.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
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

#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int    kWeek = 2313;
constexpr double kOut  = 266580.0;   // 02:03:00 of the simulator's day
constexpr double kBack = 266610.0;   // one epoch later

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svb_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The verdict and its return on, with @p plants.
std::function<void(nlohmann::json&)> verdictWith(const nlohmann::json& plants, bool with_return = true) {
    return [plants, with_return](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        if (with_return) j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_plant"] = plants;
    };
}

/// The epoch at @p tow, its clock set.
NetworkEpoch& epochAt(NetworkTestRun& fx, double tow) {
    NetworkEpoch& e = fx.newEpoch(GnssTime{kWeek, tow});
    const double now_s = TimeUtils::continuousGpsSeconds(e.se.time);
    e.clock = EpochClock{30.0, now_s, true};
    return e;
}

/// Two stations, AAAA and BBBB.
void twoStations(NetworkTestRun& fx) {
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
}

/// Station 1 out on a planted verdict at kOut, with @p back as its return time.
net::StationVerdictRecord& plantOut(NetworkTestRun& fx, double back) {
    net::StationVerdictRecord& r = net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    StationVerdictInput in;
    in.now_s = kWeek * 604800.0 + kOut;
    in.planted = true;
    in.planted_back_s = stationVerdictPlantedBackS(in.now_s, back);
    const StationVerdictEdges e = stationVerdictStep(r, in);
    EXPECT_TRUE(e.out);
    return r;
}

}  // namespace

TEST(StationVerdictBack, TheKeyTakesAReturnTimeAnotherTimeOfWeekWithTheReturnOn) {
    GnssConfig one, both;
    ASSERT_TRUE(loadRefWith(verdictWith({"S48000SIM@266580"}), one, "one"));
    ASSERT_TRUE(loadRefWith(verdictWith({"S48000SIM@266580@266610", "S05000SIM@266400"}), both, "both"));
    EXPECT_EQ(both.getNetworkConfig().station_verdict_plant.size(), 2u);
    // A return time under the out time is the next week's (the roll between them).
    GnssConfig next_week;
    ASSERT_TRUE(loadRefWith(verdictWith({"S48000SIM@604200@600"}), next_week, "nextweek"));
    GnssConfig early, empty, no_return, junk, past_week;
    EXPECT_FALSE(loadRefWith(verdictWith({"S48000SIM@266580@266580"}), early, "early"));
    EXPECT_FALSE(loadRefWith(verdictWith({"S48000SIM@266580@604800"}), past_week, "pastweek"));
    EXPECT_FALSE(loadRefWith(verdictWith({"S48000SIM@266580@"}), empty, "empty"));
    EXPECT_FALSE(loadRefWith(verdictWith({"S48000SIM@266580@266610"}, false), no_return, "noret"));
    EXPECT_FALSE(loadRefWith(verdictWith({"S48000SIM@266580@26661x"}), junk, "junk"));
}

TEST(StationVerdictBack, TheOutEdgeKeepsTheReturnTimeAndTheReturnClearsIt) {
    net::StationVerdictRecord r;
    StationVerdictInput in;
    in.now_s = kWeek * 604800.0 + kOut;
    in.planted = true;
    in.planted_back_s = stationVerdictPlantedBackS(in.now_s, kBack);
    EXPECT_TRUE(stationVerdictStep(r, in).out);
    EXPECT_EQ(r.state, net::StationVerdictState::Out);
    EXPECT_TRUE(r.planted);
    EXPECT_EQ(r.planted_back_s, kWeek * 604800.0 + kBack);
    stationVerdictReturned(r, kWeek * 604800.0 + kBack);
    EXPECT_FALSE(r.planted);
    EXPECT_EQ(r.planted_back_s, -1.0);
    EXPECT_TRUE(r.return_pending);
}

TEST(StationVerdictBack, OutByTheOperatorsWordItHasNoStationUserAndCannotReturnBeforeItsTime) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(verdictWith({"BBBB@266580@284580"}), cfg, "waits"));   // back five hours later
    NetworkTestRun fx(cfg);
    twoStations(fx);
    const double back = kOut + 18000.0;
    plantOut(fx, back);
    // Its data arrive at every epoch, as they do for a healthy station out: a station-user would settle within the
    // hour and return it (the first failure), and past the settle limit at three hours it would be final and its
    // return time never read (the second).
    StationVerdictWithheld withheld;
    withheld["BBBB"] = std::vector<RinexObservation>(1);
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(r, nullptr);
    for (double t = kOut + 30.0; t < back - 1.0; t += 300.0) {
        networkStationReturn(fx.run(), epochAt(fx, t), withheld);
        ASSERT_EQ(r->state, net::StationVerdictState::Out) << t;
        ASSERT_EQ(r->final_out, net::StationVerdictFinal::None) << t;
        ASSERT_TRUE(r->planted) << t;
    }
    EXPECT_TRUE(fx.setup().station_users.users.empty());
    EXPECT_EQ(fx.ctx().counters.sv_users_started, 0);
    EXPECT_EQ(fx.ctx().counters.sv_unsettled, 0);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 0);
}

TEST(StationVerdictBack, AtItsReturnTimeItsProofStartsWithItsFullSettleLimit) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(verdictWith({"BBBB@266580@284580"}), cfg, "proof"));
    NetworkTestRun fx(cfg);
    twoStations(fx);
    const double back = kOut + 18000.0;
    plantOut(fx, back);
    const StationVerdictWithheld none;   // no data: the proof waits for them, as any return does
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(r, nullptr);
    networkStationReturn(fx.run(), epochAt(fx, back), none);
    EXPECT_EQ(r->state, net::StationVerdictState::Out) << "not in without its proof";
    EXPECT_FALSE(r->return_pending);
    EXPECT_EQ(r->final_out, net::StationVerdictFinal::None);
    EXPECT_FALSE(r->planted);
    EXPECT_EQ(r->planted_back_s, -1.0);
    EXPECT_EQ(r->out_s, kWeek * 604800.0 + kOut);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 1);
    // Three hours from the return time, not from the out edge.
    networkStationReturn(fx.run(), epochAt(fx, back + StationUserRule::kSettleLimitS - 30.0), none);
    EXPECT_EQ(r->final_out, net::StationVerdictFinal::None);
    networkStationReturn(fx.run(), epochAt(fx, back + StationUserRule::kSettleLimitS), none);
    EXPECT_EQ(r->final_out, net::StationVerdictFinal::Unsettled);
    EXPECT_EQ(fx.ctx().counters.sv_unsettled, 1);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 1) << "its proof starts once";
}

TEST(StationVerdictBack, AWarmResumeReadsTheReturnTimeFromThePlantsAgain) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(verdictWith({"AAAA@266580", "BBBB@266580@284580"}), cfg, "resume"));
    NetworkTestRun writer(cfg), reader(cfg);
    twoStations(writer);
    twoStations(reader);
    plantOut(writer, kOut + 18000.0);
    net::StationVerdictRecord& a = net::put(writer.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    a = *net::get(writer.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    a.planted_back_s = -1.0;   // AAAA: planted out with no return time
    long long n = 0;
    reader.ctx().carry.resume.station_memory = networkStationMemoryWrite(writer.run(), n);
    networkStationMemoryRestore(reader.run());
    ASSERT_EQ(reader.ctx().counters.station_memory_verdicts_restored, 2);
    const net::StationTable& rows = reader.ctx().entities.stations;
    EXPECT_TRUE(net::get(rows, StationId{1}, &net::StationState::verdict)->planted);
    EXPECT_EQ(net::get(rows, StationId{1}, &net::StationState::verdict)->planted_back_s,
              kWeek * 604800.0 + kOut + 18000.0);
    EXPECT_EQ(net::get(rows, StationId{0}, &net::StationState::verdict)->planted_back_s, -1.0);
}

TEST(StationVerdictBack, APlantWithoutAReturnTimeIsNotBroughtBack) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(verdictWith({"BBBB@266580"}), cfg, "noback"));
    NetworkTestRun fx(cfg);
    twoStations(fx);
    plantOut(fx, -1.0);
    const StationVerdictWithheld withheld;
    for (double t = kBack; t < kBack + 600.0; t += 30.0) networkStationReturn(fx.run(), epochAt(fx, t), withheld);
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    EXPECT_EQ(r->state, net::StationVerdictState::Out);
    EXPECT_FALSE(r->return_pending);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 0);
}
