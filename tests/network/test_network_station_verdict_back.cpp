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
 *   - the return seam: before the return time the station stays out; at it the station is back at its held
 *     coordinate without a station-user, its cold entry pending, the re-birth sigma the station's own birth sigma
 *     (opened from a start time here), counted once; a plant without a return time is not brought back;
 *   - the cold entry the next epoch drops the station's carried states and re-births its position at that sigma.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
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

TEST(StationVerdictBack, AtItsReturnTimeTheStationIsBackColdAtItsOwnBirthSigma) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        verdictWith({"S48000SIM@266580@266610"})(j);
        j["network"]["station_position_prior"] = true;
        j["network"]["station_position_sigma_h_m"] = 0.001;
        j["network"]["station_position_sigma_u_m"] = 0.002;
        j["network"]["station_position_frame"] = "rate_nnt";
        j["network"]["station_position_sigma_by_station"] =
            nlohmann::json::array({{{"station", "S48000SIM"}, {"sigma_h_m", 0.20}, {"sigma_u_m", 0.20},
                                    {"from_tow", kOut}}});   // the list checks the roster: a station of the file
    }, cfg, "back"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"S05000SIM", "S48000SIM"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    (void)net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::zwd);   // one carried state
    plantOut(fx, kBack);
    const StationVerdictWithheld withheld;   // no withheld data: no station-user could start
    // Before the return time: still out.
    networkStationReturn(fx.run(), epochAt(fx, kOut), withheld);
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(r, nullptr);
    EXPECT_EQ(r->state, net::StationVerdictState::Out);
    EXPECT_FALSE(r->return_pending);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 0);
    // At it: back at the held coordinate, cold entry pending, the station's own birth sigma kept for the re-birth.
    networkStationReturn(fx.run(), epochAt(fx, kBack), withheld);
    r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    EXPECT_EQ(r->state, net::StationVerdictState::In);
    EXPECT_TRUE(r->return_pending);
    EXPECT_EQ(r->adoptions, 0);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 1);
    EXPECT_EQ(fx.ctx().counters.sv_settled, 0);
    EXPECT_EQ(fx.ctx().counters.sv_users_started, 0);
    for (std::size_t a = 0; a < 3; ++a) EXPECT_EQ(r->return_sigma_enu[a], 0.20) << a;
    // The next epoch: the cold entry drops the carried states and re-births the position at that sigma.
    networkStationVerdictColdReturn(fx.run(), epochAt(fx, kBack + 30.0));
    EXPECT_EQ(fx.ctx().counters.sv_cold_returns, 1);
    EXPECT_GE(fx.ctx().counters.sv_cold_carries, 1);
    EXPECT_EQ(fx.ctx().counters.n_pos_rebirths, 1);
    const net::StationPositionCarry* pc = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::pos);
    ASSERT_NE(pc, nullptr);
    for (std::size_t a = 0; a < 3; ++a) {
        EXPECT_FALSE(pc->enu[a]) << a;
        EXPECT_EQ(pc->reborn_sigma[a], 0.20) << a;
    }
    // Back once: a later epoch does nothing more.
    networkStationReturn(fx.run(), epochAt(fx, kBack + 60.0), withheld);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 1);
}

TEST(StationVerdictBack, APlantWithoutAReturnTimeIsNotBroughtBack) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(verdictWith({"BBBB@266580"}), cfg, "noback"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    plantOut(fx, -1.0);
    const StationVerdictWithheld withheld;
    for (double t = kBack; t < kBack + 600.0; t += 30.0) networkStationReturn(fx.run(), epochAt(fx, t), withheld);
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    EXPECT_EQ(r->state, net::StationVerdictState::Out);
    EXPECT_FALSE(r->return_pending);
    EXPECT_EQ(fx.ctx().counters.sv_planted_backs, 0);
}
