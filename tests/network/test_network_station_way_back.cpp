/**
 * @file test_network_station_way_back.cpp
 * @brief The way back of a station the verdict holds out for good (network.station_verdict_retry,
 *        network/qc/StationWayBack.hpp).
 *
 * Covered:
 *   - the keys: off by default with a wait of a day; on with the verdict and its return; refused without the return and
 *     for a wait under 600 s;
 *   - the waits: 1, 2 and 4 times the first, then abandoned, once; a final edge read once;
 *   - the retry: not before its time; it waits for data; then the station is under proof with no settle limit before
 *     its station-user starts;
 *   - a failed return: out again within the first day after a retry's return, whatever named it, is final at once with
 *     the wait doubled; an operator's plant is not a failure;
 *   - proven: a day in after a return forgets the failed retries and the return; an hour less does not;
 *   - the third out edge ages: three in seven days, not three in the run;
 *   - the clocks across the week's roll;
 *   - the settle limit from the station-user's start, and from the out edge with the way back off;
 *   - the station memory: the waits and the out edges cross a warm resume; a section written without the key is refused;
 *   - the tries without end (network.station_verdict_retry_every_s): refused without the retry and for a short wait;
 *     after the third failed retry the station is said once and tried again after each failure; a day in ends them; a
 *     station out again within that day stays on them; the epochs' counters; the memory with and without the key.
 *
 * Suite names StationWayBackKey, StationWayBackRuleSteps, StationWayBackEpochs and StationWayBackMemory are owned
 * solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationWayBackConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/qc/StationWayBack.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using F = net::StationVerdictFinal;
using W = StationWayBackRule;

constexpr double kDay = 86400.0;
constexpr double kWeekS = 604800.0;
constexpr double kNow = 2444.0 * kWeekS + 261060.0;

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_swb_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The way back's posture, with a first wait of an hour.
void armWayBack(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_retry"] = true;
    j["network"]["station_verdict_retry_s"] = 3600.0;
}

/// A station out at @p out_s and final for @p why.
net::StationVerdictRecord finalAt(double out_s, F why) {
    net::StationVerdictRecord r;
    r.state = S::Out;
    r.out_s = out_s;
    r.out_edges = 1;
    r.final_out = why;
    return r;
}

/// A station that goes out at @p t (as every rule of the verdict writes it).
void goOut(net::StationVerdictRecord& r, double t) {
    r.state = S::Out;
    r.out_s = t;
    ++r.out_edges;
}

SyncedEpoch epochAt(double gps_s) {
    SyncedEpoch se;
    se.time.week = static_cast<int>(std::floor(gps_s / kWeekS));
    se.time.tow = gps_s - se.time.week * kWeekS;
    return se;
}

}  // namespace

TEST(StationWayBackKey, OffByDefaultRefusedWithoutTheReturnAndForAShortWait) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    ASSERT_NE(off.getNetworkConfig().station_way_back, nullptr);
    EXPECT_FALSE(off.getNetworkConfig().station_way_back->armed());
    EXPECT_DOUBLE_EQ(off.getNetworkConfig().station_way_back->retry_s, kDay);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(armWayBack, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_way_back->armed());
    EXPECT_DOUBLE_EQ(on.getNetworkConfig().station_way_back->retry_s, 3600.0);
    GnssConfig no_return;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_retry"] = true;
    }, no_return, "no_return"));
    GnssConfig short_wait;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armWayBack(j);
        j["network"]["station_verdict_retry_s"] = 599.0;
    }, short_wait, "short"));
}

TEST(StationWayBackRuleSteps, TheWaitsDoubleAndTheThirdFailedRetryAbandonsOnce) {
    net::StationVerdictRecord r = finalAt(kNow - 10800.0, F::Unsettled);
    double t = kNow;
    const double waits[] = {kDay, 2.0 * kDay, 4.0 * kDay};
    for (int k = 0; k < 3; ++k) {
        const StationWayBackEdge e = stationWayBackEpochEnd(r, t, kDay);
        EXPECT_TRUE(e.newly_final) << k;
        EXPECT_EQ(e.retry_failed, k > 0) << k;
        EXPECT_FALSE(e.abandoned) << k;
        EXPECT_DOUBLE_EQ(e.wait_s, waits[k]) << k;
        EXPECT_FALSE(stationWayBackEpochEnd(r, t + 30.0, kDay).newly_final) << "a final edge is read once";
        EXPECT_FALSE(stationWayBackRetryDue(r, t + waits[k] - 30.0)) << k;
        EXPECT_TRUE(stationWayBackRetryDue(r, t + waits[k])) << k;
        t += waits[k];
        stationWayBackStartRetry(r);
        EXPECT_EQ(r.final_out, F::None);
        EXPECT_EQ(r.state, S::Out) << "a retry is a proof: the station's data stay withheld";
        EXPECT_FALSE(stationWayBackRetryDue(r, t));
        r.final_out = F::Unsettled;   // the proof fails
        t += 10800.0;
    }
    const StationWayBackEdge last = stationWayBackEpochEnd(r, t, kDay);
    EXPECT_TRUE(last.newly_final);
    EXPECT_TRUE(last.retry_failed);
    EXPECT_TRUE(last.abandoned);
    EXPECT_EQ(r.way.failed, W::kMaxFailed);
    EXPECT_FALSE(stationWayBackRetryDue(r, t + 100.0 * kDay)) << "abandoned: out until an operator acts";
    EXPECT_FALSE(stationWayBackEpochEnd(r, t + 30.0, kDay).newly_final) << "said once";
}

TEST(StationWayBackKey, TheTriesWithoutEndAreOffByDefaultAndRefusedWithoutTheRetryOrForAShortWait) {
    GnssConfig without;
    ASSERT_TRUE(loadRefWith(armWayBack, without, "every_off"));
    EXPECT_DOUBLE_EQ(without.getNetworkConfig().station_way_back->every_s, 0.0);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        armWayBack(j);
        j["network"]["station_verdict_retry_every_s"] = kDay;
    }, on, "every_on"));
    EXPECT_DOUBLE_EQ(on.getNetworkConfig().station_way_back->every_s, kDay);
    GnssConfig no_retry;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_retry"] = false;
        j["network"]["station_verdict_retry_every_s"] = kDay;
    }, no_retry, "every_no_retry"));
    for (const double bad : {599.0, -kDay}) {
        GnssConfig refused;
        EXPECT_FALSE(loadRefWith([bad](nlohmann::json& j) {
            armWayBack(j);
            j["network"]["station_verdict_retry_every_s"] = bad;
        }, refused, "every_bad")) << bad;
    }
}

TEST(StationWayBackRuleSteps, AfterTheThirdFailedRetryTheStationIsTriedWithoutEnd) {
    net::StationVerdictRecord r = finalAt(kNow - 10800.0, F::Unsettled);
    double t = kNow;
    int said = 0;
    for (int k = 0; k < 40; ++k) {   // the first final edge, three retries, 36 tries past them
        const StationWayBackEdge e = stationWayBackEpochEnd(r, t, 7200.0, kDay);
        EXPECT_TRUE(e.newly_final) << k;
        EXPECT_EQ(e.retry_failed, k > 0) << k;
        EXPECT_FALSE(e.abandoned) << k;
        EXPECT_EQ(e.every, k == 3) << "said at the third failed retry, once: " << k;
        said += e.every ? 1 : 0;
        EXPECT_DOUBLE_EQ(e.wait_s, k < 3 ? std::ldexp(7200.0, k) : kDay) << k;
        EXPECT_FALSE(stationWayBackEpochEnd(r, t + 30.0, 7200.0, kDay).newly_final) << "a final edge is read once";
        EXPECT_FALSE(stationWayBackRetryDue(r, t + e.wait_s - 30.0)) << k;
        EXPECT_TRUE(stationWayBackRetryDue(r, t + e.wait_s)) << k;
        t += e.wait_s;
        stationWayBackStartRetry(r);
        r.final_out = F::Unsettled;   // the proof fails
        t += 10800.0;
    }
    EXPECT_EQ(said, 1);
    EXPECT_EQ(r.way.failed, 39);
}

TEST(StationWayBackRuleSteps, OutAgainAfterATryPastTheThirdGoesOnTheSameWayAndADayInEndsIt) {
    net::StationVerdictRecord r = finalAt(kNow, F::Unsettled);
    r.way.failed = 5;
    r.way.trying = true;
    EXPECT_FALSE(stationWayBackEpochEnd(r, kNow, 7200.0, kDay).every) << "said at the third, not again";
    ASSERT_EQ(r.way.failed, 6);
    stationWayBackStartRetry(r);
    stationVerdictReturned(r, kNow + kDay);
    goOut(r, kNow + kDay + 3600.0);   // named again within its first day back
    StationWayBackEdge e = stationWayBackEpochEnd(r, kNow + kDay + 3600.0, 7200.0, kDay);
    EXPECT_TRUE(e.retry_failed);
    EXPECT_EQ(r.way.failed, 7);
    EXPECT_DOUBLE_EQ(e.wait_s, kDay);
    stationWayBackStartRetry(r);
    stationVerdictReturned(r, kNow + 3.0 * kDay);
    ASSERT_TRUE(stationWayBackProven(r, kNow + 4.0 * kDay)) << "a day in";
    EXPECT_EQ(r.way.failed, 0);
    // Out much later and not settled: the first wait again.
    goOut(r, kNow + 20.0 * kDay);
    EXPECT_FALSE(stationWayBackEpochEnd(r, kNow + 20.0 * kDay, 7200.0, kDay).newly_final) << "under proof first";
    r.final_out = F::Unsettled;
    e = stationWayBackEpochEnd(r, kNow + 20.0 * kDay + 10800.0, 7200.0, kDay);
    EXPECT_DOUBLE_EQ(e.wait_s, 7200.0);
    EXPECT_FALSE(e.retry_failed);
}

TEST(StationWayBackRuleSteps, OutAgainWithinADayOfARetrysReturnIsAFailedRetry) {
    net::StationVerdictRecord r = finalAt(kNow, F::Unsettled);
    ASSERT_TRUE(stationWayBackEpochEnd(r, kNow, kDay).newly_final);
    stationWayBackStartRetry(r);
    stationVerdictReturned(r, kNow + kDay);   // adopted or held: a first naming after it would start a proof
    EXPECT_FALSE(stationWayBackEpochEnd(r, kNow + kDay, kDay).newly_final) << "in: nothing to read";
    goOut(r, kNow + kDay + 3600.0);           // any rule
    const StationWayBackEdge e = stationWayBackEpochEnd(r, kNow + kDay + 3600.0, kDay);
    EXPECT_TRUE(e.newly_final);
    EXPECT_TRUE(e.retry_failed);
    EXPECT_EQ(r.final_out, F::NamedAgain);
    EXPECT_DOUBLE_EQ(e.wait_s, 2.0 * kDay);
    // An operator's plant within that day says nothing about the station: under proof as any planted station.
    net::StationVerdictRecord p = finalAt(kNow, F::Unsettled);
    stationWayBackEpochEnd(p, kNow, kDay);
    stationWayBackStartRetry(p);
    stationVerdictReturned(p, kNow + kDay);
    goOut(p, kNow + kDay + 3600.0);
    p.planted = true;
    EXPECT_FALSE(stationWayBackEpochEnd(p, kNow + kDay + 3600.0, kDay).newly_final);
    EXPECT_EQ(p.final_out, F::None);
}

TEST(StationWayBackRuleSteps, ADayInAfterAReturnStartsTheStationOver) {
    net::StationVerdictRecord r;
    r.returned_s = kNow;
    r.returned_held = true;
    r.way.failed = 2;
    r.way.trying = true;
    EXPECT_FALSE(stationWayBackProven(r, kNow + kDay - 3600.0));
    EXPECT_EQ(r.way.failed, 2);
    EXPECT_TRUE(stationWayBackProven(r, kNow + kDay));
    EXPECT_EQ(r.way.failed, 0);
    EXPECT_FALSE(r.way.trying);
    EXPECT_FALSE(r.returned_held) << "a later naming by rule K is a first out edge, not a final one";
    EXPECT_LT(r.returned_s, 0.0) << "a later naming by the pull is not a moving station's";
    EXPECT_FALSE(stationWayBackProven(r, kNow + kDay + 30.0)) << "said once";
    // Its next out edge starts a proof.
    goOut(r, kNow + 2.0 * kDay);
    EXPECT_FALSE(stationWayBackEpochEnd(r, kNow + 2.0 * kDay, kDay).newly_final);
}

TEST(StationWayBackRuleSteps, TheOutEdgesCountForSevenDaysAcrossTheWeeksRoll) {
    const double roll = 2445.0 * kWeekS;
    net::StationVerdictRecord r;
    for (const double t : {roll - 3.0 * kDay, roll - 3600.0, roll + 2.0 * kDay}) {
        goOut(r, t);
        stationWayBackEpochEnd(r, t, kDay);
        r.state = S::In;
    }
    EXPECT_EQ(stationWayBackRecentOutEdges(r.way, roll + 2.0 * kDay), 3);
    EXPECT_EQ(stationWayBackRecentOutEdges(r.way, roll + 4.0 * kDay - 30.0), 3);
    EXPECT_EQ(stationWayBackRecentOutEdges(r.way, roll + 4.0 * kDay), 2) << "the first is seven days old";
    EXPECT_EQ(stationWayBackRecentOutEdges(r.way, roll + 20.0 * kDay), 0);
}

TEST(StationWayBackRuleSteps, ThePastRetryTimeAcrossTheWeeksRollIsKept) {
    const double roll = 2445.0 * kWeekS;
    net::StationVerdictRecord r = finalAt(roll - 14400.0, F::Unsettled);
    stationWayBackEpochEnd(r, roll - 3600.0, 7200.0);
    EXPECT_FALSE(stationWayBackRetryDue(r, roll + 3570.0));
    EXPECT_TRUE(stationWayBackRetryDue(r, roll + 3600.0));
}

TEST(StationWayBackRuleSteps, TheSettleLimitCountsFromTheStationUsersStartWithTheWayBack) {
    net::StationVerdictRecord r;
    r.state = S::Out;
    r.out_s = kNow;
    const double limit = StationUserRule::kSettleLimitS;
    EXPECT_TRUE(stationUserSettleLimitReached(r, kNow + limit)) << "off: from the out edge";
    EXPECT_FALSE(stationUserSettleLimitReached(r, kNow + 10.0 * limit, true)) << "no station-user yet: no limit";
    r.way.proof_s = kNow + 9000.0;   // a proof started again after a warm resume, 2.5 h into the first
    EXPECT_FALSE(stationUserSettleLimitReached(r, kNow + limit, true));
    EXPECT_FALSE(stationUserSettleLimitReached(r, kNow + 9000.0 + limit - 30.0, true));
    EXPECT_TRUE(stationUserSettleLimitReached(r, kNow + 9000.0 + limit, true));
}

TEST(StationWayBackEpochs, ARetryWaitsForDataThenPutsTheStationUnderProof) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(armWayBack, cfg, "epochs"));
    NetworkTestRun fx(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = name;
    }
    auto rec = [&]() -> net::StationVerdictRecord& {
        return net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    };
    auto step = [&](double t, bool data) {
        const SyncedEpoch se = epochAt(t);
        NetworkEpoch ep(se);
        std::map<std::string, std::vector<RinexObservation>> withheld;
        if (data) withheld["BBBB"] = std::vector<RinexObservation>(1);
        networkStationWayBackOpen(fx.run(), ep, withheld);
        networkStationWayBackClose(fx.run(), ep);
    };
    rec() = finalAt(kNow - 10800.0, F::Unsettled);
    const StationWayBackCounters& c = fx.ctx().counters;
    step(kNow, true);
    EXPECT_EQ(c.wb_finals, 1);
    EXPECT_DOUBLE_EQ(rec().way.next_retry_s, kNow + 3600.0);
    step(kNow + 3570.0, true);
    EXPECT_EQ(c.wb_retries, 0) << "not due";
    step(kNow + 3600.0, false);
    step(kNow + 3630.0, false);
    EXPECT_EQ(c.wb_retries, 0);
    EXPECT_EQ(c.wb_waiting, 2);
    EXPECT_EQ(rec().way.failed, 0) << "a station without data uses up no retry";
    step(kNow + 3660.0, true);
    EXPECT_EQ(c.wb_retries, 1);
    EXPECT_EQ(rec().state, S::Out);
    EXPECT_EQ(rec().final_out, F::None) << "under proof: the return's step starts its station-user";
    EXPECT_TRUE(rec().way.trying);
    // AAAA, never named, has no record made for it.
    EXPECT_EQ(net::get(fx.ctx().entities.stations, StationId{0}, &net::StationState::verdict), nullptr);
}

TEST(StationWayBackEpochs, TheTriesWithoutEndAreCountedAndNoStationIsAbandoned) {
    for (const bool every : {false, true}) {
        GnssConfig cfg;
        ASSERT_TRUE(loadRefWith([every](nlohmann::json& j) {
            armWayBack(j);
            if (every) j["network"]["station_verdict_retry_every_s"] = 900.0;
        }, cfg, every ? "tries" : "given_up"));
        NetworkTestRun fx(cfg);
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = "AAAA";
        net::StationVerdictRecord& r =
            net::put(fx.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
        r = finalAt(kNow - 10800.0, F::Unsettled);
        const StationWayBackCounters& c = fx.ctx().counters;
        // One epoch every 300 s for 24 hours; every proof fails an hour after its start.
        double proof_s = -1.0;
        for (double t = kNow; t <= kNow + kDay; t += 300.0) {
            if (proof_s >= 0.0 && t >= proof_s + 3600.0) {
                r.final_out = F::Unsettled;
                proof_s = -1.0;
            }
            const SyncedEpoch se = epochAt(t);
            NetworkEpoch ep(se);
            const long long before = c.wb_retries;
            networkStationWayBackOpen(fx.run(), ep, {{"AAAA", std::vector<RinexObservation>(1)}});
            networkStationWayBackClose(fx.run(), ep);
            if (c.wb_retries > before) proof_s = t;
        }
        // The waits of 1, 2 and 4 hours and three proofs of an hour: the third retry fails after 10 hours.
        if (every) {
            EXPECT_EQ(c.wb_abandoned, 0);
            EXPECT_EQ(c.wb_every, 1);
            EXPECT_EQ(c.wb_every_tries, 12) << "one every 75 minutes from 10 h 15 min to 24 h";
            EXPECT_EQ(c.wb_retries, 3 + c.wb_every_tries);
            EXPECT_GE(r.way.next_retry_s, -1.0);
        } else {
            EXPECT_EQ(c.wb_abandoned, 1);
            EXPECT_EQ(c.wb_every, 0);
            EXPECT_EQ(c.wb_every_tries, 0);
            EXPECT_EQ(c.wb_retries, 3);
            EXPECT_LT(r.way.next_retry_s, 0.0);
        }
    }
}

TEST(StationWayBackMemory, TheTriesWithoutEndCrossAWarmResumeAndTheirKeyIsNamedInTheRefusal) {
    const auto load = [](bool every, GnssConfig& cfg, const char* tag) {
        return loadRefWith([every](nlohmann::json& j) {
            armWayBack(j);
            j["network"]["station_verdict_fraction"] = true;
            if (every) j["network"]["station_verdict_retry_every_s"] = kDay;
        }, cfg, tag);
    };
    GnssConfig with, without;
    ASSERT_TRUE(load(true, with, "mem_every"));
    ASSERT_TRUE(load(false, without, "mem_retry"));
    const auto t_with = networkStationMemoryFingerprintTokens(with);
    const auto t_without = networkStationMemoryFingerprintTokens(without);
    EXPECT_NE(std::find(t_with.begin(), t_with.end(), "station_verdict_retry_every=1"), t_with.end());
    ASSERT_EQ(t_with.size(), t_without.size() + 1) << "without the key the tokens are the retry's alone";
    EXPECT_EQ(std::find(t_without.begin(), t_without.end(), "station_verdict_retry_every=1"), t_without.end());

    const auto resume = [](const GnssConfig& writes, const GnssConfig& reads, net::StationVerdictRecord& back) {
        NetworkTestRun writer(writes), reader(reads);
        for (NetworkTestRun* fx : {&writer, &reader}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "AAAA";
        }
        net::StationVerdictRecord r = finalAt(kNow - 10800.0, F::Unsettled);
        r.way.trying = true;
        r.way.failed = 6;
        stationWayBackEpochEnd(r, kNow, 7200.0, kDay);
        net::put(writer.ctx().entities.stations, StationId{0}, &net::StationState::verdict) = r;
        long long n = 0;
        reader.ctx().carry.resume.station_memory = networkStationMemoryWrite(writer.run(), n);
        networkStationMemoryRestore(reader.run());
        const net::StationVerdictRecord* b =
            net::get(reader.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
        if (b != nullptr) back = *b;
        return reader.ctx().counters.station_memory_verdicts_restored;
    };
    net::StationVerdictRecord b;
    EXPECT_EQ(resume(with, with, b), 1);
    EXPECT_EQ(b.way.failed, 7);
    EXPECT_EQ(b.way.next_retry_s, kNow + kDay) << "the restart does not start the wait again";
    EXPECT_EQ(resume(without, with, b), 0) << "a station given up there would wait for nothing here";
    EXPECT_EQ(resume(with, without, b), 0);
}

TEST(StationWayBackEpochs, InertWithTheKeyOff) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, cfg, "inert"));
    NetworkTestRun fx(cfg);
    fx.setup().stations.emplace_back();
    fx.setup().stations.back().name = "AAAA";
    net::put(fx.ctx().entities.stations, StationId{0}, &net::StationState::verdict) = finalAt(kNow, F::Unstable);
    const SyncedEpoch se = epochAt(kNow + 30.0 * kDay);
    NetworkEpoch ep(se);
    networkStationWayBackOpen(fx.run(), ep, {});
    networkStationWayBackClose(fx.run(), ep);
    const net::StationVerdictRecord* r = net::get(fx.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    EXPECT_EQ(r->final_out, F::Unstable);
    EXPECT_LT(r->way.final_s, 0.0);
    EXPECT_EQ(r->out_edges, 1);
    EXPECT_EQ(fx.ctx().counters.wb_finals, 0);
}

TEST(StationWayBackMemory, TheWaitsAndTheOutEdgesCrossAWarmResume) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        armWayBack(j);
        j["network"]["station_verdict_fraction"] = true;
    }, cfg, "mem"));
    const auto tokens = networkStationMemoryFingerprintTokens(cfg);
    EXPECT_NE(std::find(tokens.begin(), tokens.end(), "station_verdict_retry=1"), tokens.end());
    NetworkTestRun writer(cfg), reader(cfg);
    for (NetworkTestRun* fx : {&writer, &reader}) {
        fx->setup().stations.emplace_back();
        fx->setup().stations.back().name = "AAAA";
    }
    net::StationVerdictRecord r = finalAt(kNow - 10800.0, F::NamedAgain);
    r.way.trying = true;
    r.way.failed = 1;
    r.way.out_history_s = {-1.0, kNow - 90000.0, kNow - 10800.0};
    stationWayBackEpochEnd(r, kNow, 3600.0);
    ASSERT_EQ(r.way.failed, 2);
    net::put(writer.ctx().entities.stations, StationId{0}, &net::StationState::verdict) = r;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.run(), n);
    reader.ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(reader.run());
    EXPECT_EQ(reader.ctx().counters.station_memory_verdicts_restored, 1);
    EXPECT_EQ(reader.ctx().counters.station_memory_refused_malformed, 0);
    const net::StationVerdictRecord* b =
        net::get(reader.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->final_out, F::NamedAgain);
    EXPECT_EQ(b->way.final_s, r.way.final_s);
    EXPECT_EQ(b->way.next_retry_s, kNow + 4.0 * 3600.0) << "the restart does not start the wait again";
    EXPECT_EQ(b->way.failed, 2);
    EXPECT_FALSE(b->way.trying);
    EXPECT_EQ(b->way.out_history_s, r.way.out_history_s);
    EXPECT_LT(b->way.proof_s, 0.0) << "a proof starts again";
}
