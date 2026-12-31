/**
 * @file test_network_station_question.cpp
 * @brief The question to a station that stays in, answered by the return's own proof (network.station_verdict_question,
 *        network/qc/StationQuestion.hpp), and the count it shares with network/qc/StationAsk.hpp.
 *
 * Covered:
 *   - the key: "off" by default; "proof" with the verdict, its return and rule K, counting by constellation; refused
 *     without one of them, beside network.station_verdict_ask and for another word;
 *   - the count: a satellite that more than half of at least three links at other stations refuse is left out, not at
 *     half, not with two others, and a station's own refusal has no say; without the rule the count is the old one;
 *   - the proof's four words: held, taken past 4 cm or without the place test, elsewhere said once, open; a proof that
 *     falls back under the floors is held; the settle limit from the receiver's start;
 *   - the run: rule K and the missing answer take nobody out, no bar; the integers since the last ordinary window are
 *     given back; another out edge and an opening end the question; the settle limit and a stop of the whole network begin
 *     its proof again and leave it standing; off, nothing of it is read;
 *   - a closing at the held place leaves the station what it holds; asked again within the wait, it begins afresh at the next: every integer given back, its carries dropped at the next epoch, under
 *     the bar of a return, nobody's datum receiver for an hour, and it has not been out;
 *   - a datum receiver: whose a station is; one that asks, or becomes one while its question stands, goes out in the same
 *     epoch; another station, one whose roles are kept and the form without a bar stay in;
 *   - far: a receiver with its integers held past 4 cm and five stated sigmas, not without them; the proof after it begins with
 *     a new receiver, none where the out edge is final; that proof goes on once at its limit, another is unsettled;
 *   - the saved state: a standing question crosses a warm resume to the bit, by station name; a run without the key
 *     refuses the section and its own section has no such line.
 *
 * Suite names StationQuestionKey, StationQuestionCount, StationQuestionProof, StationQuestionRun, StationQuestionDatum,
 * StationQuestionFar and StationQuestionState are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/RingFix.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationAsk.hpp"
#include "network/qc/StationBar.hpp"
#include "network/qc/StationQuestion.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationReturnChecks.hpp"
#include "network/qc/StationSecondProof.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "products/ProductParser.hpp"
#include "realtime/ConsumerSatTrace.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using R = StationUserRule;
constexpr double kStart = 2444.0 * 604800.0 + 261060.0;

bool loadWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_question_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

void arm(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
    j["network"]["station_verdict_question"] = "proof";
}

/// Twelve stations with ten links each, stepped one 30 s epoch at a time; no observations, so no receiver has a solution.
struct QuestionRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int epoch = 0;
    std::shared_ptr<ChainEpochObs> chain;   // this epoch's chain record, when a case needs one

    explicit QuestionRun(const std::string& tag, const std::function<void(nlohmann::json&)>& edit = arm) {
        if (!loadWith(edit, cfg, tag)) throw std::runtime_error("the question's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 12; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "ST" + std::to_string(10 + i);
        }
    }
    double now() const { return kStart + 30.0 * epoch; }   // of the next epoch
    /// One epoch: station 3 has @p refused of its ten links refused for their fraction, the others none.
    void step(int refused) {
        StationVerdictCounters& c = fx->ctx().counters;
        const bool on = fx->ctx().knobs.station_ask != StationAskForm::Off;
        for (int s = 0; s < 12; ++s)
            for (int k = 0; k < 10; ++k) {
                const bool f = s == 3 && k < refused;
                stationVerdictTallyLink(c, s, f, !f);
                if (on) stationAskTallyLink(fx->ctx().carry.station_ask, s, "G" + std::to_string(10 + k), f, !f);
            }
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = now();
        if (chain) ep.events.phase_datum.chain = std::make_shared<ChainEpochObs>(*chain);
        networkStationVerdict(fx->run(), ep);
        networkStationAsk(fx->run(), ep);
        networkStationQuestion(fx->run(), ep);
        ++epoch;
    }
    void run(int epochs, int refused) {
        for (int i = 0; i < epochs; ++i) step(refused);
    }
    /// A proof under way at station 3, begun @p ago_s before the next epoch.
    void proofSince(double ago_s) {
        auto u = std::make_unique<StationUser>();
        u->start_s = now() - ago_s;
        fx->setup().station_users.asked[3] = std::move(u);
    }
    bool underProof() { return fx->setup().station_users.asked.count(3) > 0; }
    net::StationVerdictRecord& rec(int s = 3) {
        return net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
    StationAskCounters& n() { return fx->ctx().counters.ask; }
    StationQuestionCounters& q() { return fx->ctx().counters.question; }
};

/// A window of twenty epochs: a satellite's link is refused or held at every epoch at the stations named, else a float.
StationAskTally windowOf(const std::string& sat, const std::vector<int>& refused_at, const std::vector<int>& held_at,
                         const std::vector<int>& float_at = {}) {
    StationAskTally t;
    t.epochs = 20;
    for (const int s : refused_at) t.window[s][sat] = {20, 20, 0};
    for (const int s : held_at) t.window[s][sat] = {20, 0, 20};
    for (const int s : float_at) t.window[s][sat] = {20, 0, 0};
    return t;
}

void armQuiet(nlohmann::json& j);   // the form with a bar, below

/// The settled position of a still receiver, fed epoch by epoch until its bars hold.
StationUserEpoch settledAt(double north) {
    StationUserEpoch e;
    e.offset_enu = {0.0, north, 0.0};
    e.sigma_enu = {0.002, 0.002, 0.006};
    e.held = true;
    e.phase_n = e.code_n = 20;
    e.phase_z2 = e.code_z2 = 2.0;
    return e;
}

/// Reads @p epochs epochs at @p north and returns the last word.
StationProofWord read(const StationReturnCheckSinks& sinks, StationUser& u, double north, int epochs, bool place_test) {
    StationProofWord w = StationProofWord::Open;
    for (int i = 0; i < epochs; ++i) w = stationQuestionProofRead(sinks, "ST13", u, settledAt(north), {}, place_test);
    return w;
}

}  // namespace

TEST(StationQuestionKey, OffByDefaultProofCountsBySystemRefusedWithoutWhatItReads) {
    GnssConfig off, on, bad;
    ASSERT_TRUE(loadWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_EQ(off.getNetworkConfig().station_verdict_question, "off");
    EXPECT_EQ(NetworkTestRun(off).ctx().knobs.station_question, StationQuestionForm::Off);
    EXPECT_EQ(NetworkTestRun(off).ctx().knobs.station_ask, StationAskForm::Off);
    ASSERT_TRUE(loadWith(arm, on, "on"));
    EXPECT_EQ(NetworkTestRun(on).ctx().knobs.station_question, StationQuestionForm::Proof);
    EXPECT_EQ(NetworkTestRun(on).ctx().knobs.station_ask, StationAskForm::BySystem);
    const auto refused = [&](const char* tag, const std::function<void(nlohmann::json&)>& edit) {
        return !loadWith([&](nlohmann::json& j) { arm(j); edit(j); }, bad, tag);
    };
    EXPECT_TRUE(refused("word", [](nlohmann::json& j) { j["network"]["station_verdict_question"] = "yes"; }));
    EXPECT_TRUE(refused("no_k", [](nlohmann::json& j) { j["network"]["station_verdict_fraction"] = false; }));
    EXPECT_TRUE(refused("both", [](nlohmann::json& j) { j["network"]["station_verdict_ask"] = "links"; }));
    EXPECT_FALSE(loadWith([](nlohmann::json& j) { j["network"]["station_verdict_question"] = "proof"; }, bad, "alone"));
}

TEST(StationQuestionCount, ASatelliteMostOtherStationsRefuseIsLeftOut) {
    using Links = std::map<int, StationAskLinks>;
    long long left = 0;
    // Refused at stations 0 to 3, held at 4 and 5: of the others 3 of 5 refuse at a refusing station, 4 of 5 at a holding one.
    const StationAskTally most = windowOf("C38", {0, 1, 2, 3}, {4, 5});
    EXPECT_EQ(stationAskCount(most, true, &left), Links{});
    EXPECT_EQ(left, 6);
    const Links old = stationAskCount(most, false);
    ASSERT_EQ(old.size(), 6u);
    EXPECT_EQ(old.at(0), (StationAskLinks{{'C', {1, 1}}}));
    EXPECT_EQ(old.at(5), (StationAskLinks{{'C', {1, 0}}}));
    // Three refuse, two hold: a refusing station sees 2 of 4, which is not most; a holding one sees 3 of 4.
    const Links half = stationAskCount(windowOf("C38", {0, 1, 2}, {3, 4}), true);
    ASSERT_EQ(half.size(), 3u);
    EXPECT_EQ(half.at(1), (StationAskLinks{{'C', {1, 1}}}));
    // Two other links are too few to judge a satellite, and a float has no say.
    EXPECT_EQ(stationAskCount(windowOf("C38", {0, 1, 2}, {}), true).size(), 3u);
    EXPECT_EQ(stationAskCount(windowOf("C38", {0, 1, 2}, {}, {3, 4, 5}), true).size(), 3u);
}

TEST(StationQuestionCount, ALinkNeedsHalfOfTheWindowToHaveASay) {
    StationAskTally t = windowOf("C38", {0, 1, 2, 3}, {4, 5});
    t.window[2]["C38"] = {20, 9, 0};   // refused in under half of the epochs: no say, and not a refused link
    t.window[3]["C38"] = {20, 9, 0};
    const std::map<int, StationAskLinks> links = stationAskCount(t, true);
    // Four links have a say, two of them refuse: nowhere more than half of the others but at the two that hold (2 of 3).
    EXPECT_EQ(links.count(0), 1u);
    EXPECT_EQ(links.count(4), 0u);
    EXPECT_EQ(links.at(2), (StationAskLinks{{'C', {1, 0}}}));
    t.window[0]["G05"] = {9, 9, 0};   // rows in under half of the epochs: no counted link
    EXPECT_EQ(stationAskCount(t, true).at(0).count('G'), 0u);
}

TEST(StationQuestionProof, HeldTakenElsewhereAndOpen) {
    GnssConfig cfg;
    ASSERT_TRUE(loadWith([](nlohmann::json& j) { arm(j); j["network"]["station_verdict_place_test"] = true; }, cfg, "words"));
    NetworkTestRun fx(cfg);
    GnssTime time;
    time.week = 2444;
    time.tow = 261060.0;
    std::vector<std::string> report;
    const StationReturnCheckSinks sinks{fx.ctx().counters, report, fx.run().traces, time, false};
    const int settles = R::kWindowEpochs * R::kWindows + 1;   // the epoch that closes the sixth window

    StationUser held;
    EXPECT_EQ(read(sinks, held, 0.012, settles - 1, true), StationProofWord::Open);
    EXPECT_EQ(read(sinks, held, 0.012, 1, true), StationProofWord::Held);
    StationUser far;   // from 4 cm on it is taken without the place test
    EXPECT_EQ(read(sinks, far, 0.05, settles, true), StationProofWord::Adopt);
    StationUser alone;   // without the key the settled proof alone takes it
    EXPECT_EQ(read(sinks, alone, 0.025, settles, false), StationProofWord::Adopt);
    StationUser near;   // under 4 cm, and no satellite to read the place test from: said once, and the proof goes on
    EXPECT_EQ(read(sinks, near, 0.025, settles, true), StationProofWord::Elsewhere);
    EXPECT_EQ(read(sinks, near, 0.025, 1, true), StationProofWord::Open);
    EXPECT_NE(near.proof.fail & kStationUserBarPlace, 0u);
    EXPECT_EQ(read(sinks, near, 0.019, 1, true), StationProofWord::Held);   // back under the floor of "moved"

    EXPECT_FALSE(stationQuestionProofOver(held, 1e9));   // not begun
    held.start_s = kStart;
    EXPECT_FALSE(stationQuestionProofOver(held, kStart + R::kSettleLimitS - 30.0));
    EXPECT_TRUE(stationQuestionProofOver(held, kStart + R::kSettleLimitS));

    const double at = kStart + R::kSettleLimitS;
    EXPECT_FALSE(stationQuestionProofMayGoOn(held, at));   // it has had no epoch in the run
    held.last_epoch_s = at - kStationQuestionFreshS;
    EXPECT_TRUE(stationQuestionProofMayGoOn(held, at));    // held pairs at every epoch it has seen, the last ten minutes ago
    EXPECT_FALSE(stationQuestionProofMayGoOn(held, at + 30.0));   // older says nothing of now
    held.last_epoch_s = at;
    held.proof.fail = kStationUserBarSigma | kStationUserBarSteady | kStationUserBarIntegers;
    EXPECT_TRUE(stationQuestionProofMayGoOn(held, at));
    held.proof.fail |= kStationUserBarHold;
    EXPECT_FALSE(stationQuestionProofMayGoOn(held, at));
    held.proof.fail = kStationUserBarSigma;
    held.extended_s = R::kSettleLimitS;               // once
    EXPECT_FALSE(stationQuestionProofMayGoOn(held, at));
    EXPECT_FALSE(stationQuestionProofOver(held, kStart + 2.0 * R::kSettleLimitS - 30.0));
    EXPECT_TRUE(stationQuestionProofOver(held, kStart + 2.0 * R::kSettleLimitS));
    EXPECT_FALSE(stationQuestionProofMayGoOn(StationUser{}, at));   // no epoch with a solution
}

TEST(StationQuestionProof, StillElsewhereHalfAnHourLaterItIsAProof) {
    GnssConfig cfg;
    ASSERT_TRUE(loadWith([](nlohmann::json& j) { arm(j); j["network"]["station_verdict_place_test"] = true; }, cfg, "stands"));
    NetworkTestRun fx(cfg);
    GnssTime time;
    time.week = 2444;
    time.tow = 261060.0;
    std::vector<std::string> report;
    const StationReturnCheckSinks sinks{fx.ctx().counters, report, fx.run().traces, time, false};
    const int settles = R::kWindowEpochs * R::kWindows + 1, later = static_cast<int>(kStationPlaceEveryEpochs);

    // Fed at one place with a stated height sigma; whether it stands 2 to 4 cm off at the last epoch.
    const auto feed = [&sinks](StationUser& u, double north, double sigma_up, int epochs) {
        bool holds = false;
        for (int i = 0; i < epochs; ++i) {
            StationUserEpoch e = settledAt(north);
            e.sigma_enu.z() = sigma_up;
            (void)stationQuestionProofRead(sinks, "ST13", u, e, {}, true);
            holds = stationNearHolds(u, e, /*second=*/false);
        }
        return holds;
    };
    StationUser u;
    EXPECT_FALSE(feed(u, 0.026, 0.017, settles - 1));   // its windows are not full
    EXPECT_TRUE(feed(u, 0.026, 0.017, 1));              // the height's sigma alone is missing
    EXPECT_TRUE(feed(u, 0.026, 0.012, later - 1));
    EXPECT_FALSE(stationNearStands(u));
    EXPECT_TRUE(feed(u, 0.026, 0.009, 1));              // settled meanwhile, not taken by the place test: the same
    EXPECT_TRUE(stationNearStands(u));
    EXPECT_FALSE(feed(u, 0.0199, 0.012, 1));            // a station at rest comes back under 2 cm: the half hour begins anew
    EXPECT_FALSE(stationNearStands(u));
    EXPECT_TRUE(feed(u, 0.021, 0.012, 1));
    EXPECT_FALSE(stationNearStands(u));
    EXPECT_FALSE(feed(u, 0.041, 0.012, 1));             // from 4 cm on it is "far" or taken

    // A level sigma over 3 mm: no first proof, but a second one speaks up to 4 mm, five of which are the smallest move.
    StationUserEpoch wide = settledAt(0.034);
    wide.sigma_enu = {0.0036, 0.0036, 0.012};
    StationUser w;
    for (int i = 0; i < settles; ++i) (void)stationQuestionProofRead(sinks, "ST13", w, wide, {}, true);
    EXPECT_FALSE(stationNearHolds(w, wide, false));
    EXPECT_TRUE(stationNearHolds(w, wide, true));
    wide.sigma_enu.x() = 0.0041;
    EXPECT_FALSE(stationNearHolds(w, wide, true));
}

TEST(StationQuestionRun, NoAnswerWithinTheLimitItGoesOnAtItsHeldPlace) {
    QuestionRun r("no_answer", armQuiet);
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    r.rec().ask.open_s = r.now() - kStationQuestionLimitS + 30.0;
    r.proofSince(600.0);
    r.step(6);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_EQ(r.q().limit_closed, 0);
    r.step(6);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_FALSE(r.underProof());
    EXPECT_EQ(r.q().limit_closed, 1);
    EXPECT_EQ(r.rec().state, S::In);
    EXPECT_EQ(r.rec().adoptions, 0);
    EXPECT_GT(r.rec().ask.again_s, r.now());   // the wait after a closing at the held place
    EXPECT_TRUE(r.rec().ask.unproven);
}

TEST(StationQuestionRun, WhileAFirstProofStandsNoNewBarIsSetAndNothingIsGivenBack) {
    for (const bool first : {false, true}) {
        QuestionRun r(first ? "spared" : "barred_again", armQuiet);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
        r.run(7 * 20 + 1, 6);
        ASSERT_TRUE(r.rec().ask.open() && r.rec().ask.barred());
        if (first) {
            r.rec().first_proof.settled_s = r.now();
            r.rec().first_proof.of_out_s = r.rec().ask.open_s;
        }
        r.run(20, 6);
        EXPECT_TRUE(r.rec().ask.barred());   // the bar that was there stays
        EXPECT_EQ(r.q().bars_spared, 0);
        r.run(3 * 20, 0);
        ASSERT_FALSE(r.rec().ask.barred());   // and has its own end
        RingFixLink& L = rf.links[{3, "G05", "L1C", "L2W"}];
        L.held = true;
        L.decided_s = r.now() + 30.0;
        r.run(20, 6);
        EXPECT_TRUE(r.rec().ask.open());
        EXPECT_EQ(r.rec().ask.barred(), !first);
        EXPECT_EQ(rf.links.at({3, "G05", "L1C", "L2W"}).held, first);
        EXPECT_EQ(r.q().bars_spared > 0, first);
        SyncedEpoch se;   // its second receiver settles elsewhere
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * r.epoch;
        NetworkEpoch ep(se);
        stationBarBegin(r.fx->run(), ep, 3, {}, "elsewhere");
        EXPECT_EQ(r.rec().ask.barred(), !first);
        if (!first) { EXPECT_EQ(r.rec().ask.bar_by, StationBarBy::Elsewhere); }
    }
}

TEST(StationQuestionRun, AClosingWithoutAProofGivesBackWhatWasDecidedUnderTheFirstProof) {
    for (const int end : {0, 1, 2}) {   // the limit under a first proof; the limit without one; a proof at the held place
        QuestionRun r("under_first" + std::to_string(end), armQuiet);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
        r.run(7 * 20 + 1, 6);
        ASSERT_TRUE(r.rec().ask.open());
        r.run(3 * 20, 0);
        ASSERT_FALSE(r.rec().ask.barred());   // its bar has ended quiet
        r.rec().ask.open_s = r.now() - kStationQuestionLimitS + 30.0;
        r.rec().ask.held_back = "*";          // the whole station had been barred: the closing alone lets nothing go
        if (end != 1) {
            r.rec().first_proof.settled_s = r.now() - 1800.0;
            r.rec().first_proof.of_out_s = r.rec().ask.open_s;
        }
        RingFixLink& before = rf.links[{3, "G05", "L1C", "L2W"}];
        before.held = true;
        before.decided_s = r.now() - 3600.0;
        for (const char* sat : {"G07", "E11"}) {
            RingFixLink& L = rf.links[{3, sat, "L1C", sat[0] == 'E' ? "L5Q" : "L2W"}];
            L.held = true;
            L.decided_s = r.now() - 600.0;
        }
        if (end == 2) {
            SyncedEpoch se;
            se.time.week = 2444;
            se.time.tow = 261060.0 + 30.0 * r.epoch;
            NetworkEpoch ep(se);
            ep.clock.pl_now_s = r.now();
            stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.002, 0.009});
        } else {
            r.step(0);
            r.step(0);
        }
        ASSERT_FALSE(r.rec().ask.open());
        EXPECT_EQ(r.q().near_links, end == 0 ? 2 : 0);
        EXPECT_TRUE(rf.links.at({3, "G05", "L1C", "L2W"}).held);   // decided before the first proof: kept
        EXPECT_EQ(rf.links.at({3, "G07", "L1C", "L2W"}).held, end != 0);
        EXPECT_EQ(rf.links.at({3, "E11", "L1C", "L5Q"}).held, end != 0);
        EXPECT_FALSE(r.rec().first_proof.standsFor(r.rec().first_proof.of_out_s) && r.rec().first_proof.settled_s > 0.0);
    }
}

TEST(StationQuestionRun, NobodyGoesOutAndNobodyIsBarred) {
    QuestionRun r("run");
    r.run(7 * 20, 6);
    EXPECT_FALSE(r.rec().ask.open());
    r.step(6);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_FALSE(r.rec().ask.barred());
    EXPECT_EQ(r.n().opened, 1);
    const double asked_s = r.rec().ask.open_s;
    r.run(400, 6);   // over three hours without a solution, rule K naming all the while
    EXPECT_EQ(r.rec().state, S::In);
    EXPECT_EQ(r.rec().out_edges, 0);
    EXPECT_GE(r.n().k_not_acting, 1);
    EXPECT_EQ(r.n().no_answer, 0);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_DOUBLE_EQ(r.rec().ask.open_s, asked_s);
    EXPECT_EQ(r.n().opened, 1);
}

TEST(StationQuestionRun, WhatItDecidedSinceItsLastOrdinaryWindowIsGivenBack) {
    QuestionRun r("give_back");
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    r.run(7 * 20, 0);
    r.step(6);
    const double ordinary = r.rec().ask.ordinary_s;
    ASSERT_GT(ordinary, 0.0);
    for (const auto& [sat, decided_s] : {std::pair{"G05", ordinary - 600.0}, std::pair{"G07", ordinary + 60.0}}) {
        RingFixLink& L = rf.links[{3, sat, "L1C", "L2W"}];
        L.held = true;
        L.decided_s = decided_s;
    }
    r.run(20, 6);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_TRUE(rf.links.at({3, "G05", "L1C", "L2W"}).held);
    EXPECT_FALSE(rf.links.at({3, "G07", "L1C", "L2W"}).held);
    EXPECT_EQ(r.n().given_up, 1);
}

TEST(StationQuestionRun, AskedAgainAfterAClosingAtTheHeldPlaceItBeginsAfresh) {
    QuestionRun r("fresh", [](nlohmann::json& j) { arm(j); j["network"]["station_verdict_question"] = "quiet"; });
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    ASSERT_TRUE(r.rec().ask.barred());
    r.proofSince(6000.0);
    for (const int s : {3, 5}) {
        RingFixLink& L = rf.links[{s, "G05", "L1C", "L2W"}];
        L.held = true;
        L.decided_s = kStart;                         // long before the question: the question alone kept it
        r.fx->ctx().entities.arcs[ArcId{StationId{s}, SatId{System::GPS, 5}, SignalId{System::GPS, '1', 'C'}}].eq34_prev_target = 3.0;
    }
    r.rec().state = S::Suspect;
    SyncedEpoch se;
    se.time.week = 2444;
    se.time.tow = 261060.0 + 30.0 * r.epoch;
    NetworkEpoch ep(se);
    ep.clock.pl_now_s = r.now();
    // The first closing leaves the station what it holds.
    EXPECT_FALSE(r.rec().ask.again);
    stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_TRUE(r.rec().ask.easing());
    EXPECT_TRUE(rf.links.at({3, "G05", "L1C", "L2W"}).held);
    EXPECT_FALSE(r.rec().return_pending);
    EXPECT_EQ(r.q().fresh, 0);
    // A less probable count within the wait asks again; the station's state is not changed by its being asked.
    r.rec().state = S::In;
    r.rec().ask.p_ask = 1.0;
    r.rec().ask.easing_s = -1.0;   // an ordinary window came in between: a second question, not a fresh start at once
    r.run(2 * 20, 6);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_TRUE(r.rec().ask.again);
    ASSERT_TRUE(r.rec().ask.barred());
    EXPECT_EQ(r.q().fresh_at_once, 0);
    r.proofSince(6000.0);
    r.rec().state = S::Suspect;
    rf.links.at({3, "G05", "L1C", "L2W"}).held = true;
    se.time.tow = 261060.0 + 30.0 * r.epoch;
    ep.clock.pl_now_s = r.now();
    const long long before = r.n().given_up;
    stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_FALSE(r.underProof());
    EXPECT_FALSE(rf.links.at({3, "G05", "L1C", "L2W"}).held);
    EXPECT_TRUE(rf.links.at({5, "G05", "L1C", "L2W"}).held);
    EXPECT_EQ(r.n().given_up - before, 1);
    EXPECT_EQ(r.q().fresh_links, 1);
    EXPECT_EQ(r.q().fresh, 1);
    EXPECT_EQ(r.fx->ctx().carry.station_ask.window.count(3), 0u);   // what was refused before asks nothing
    EXPECT_TRUE(r.rec().ask.barred());                              // the bar of a return, until its first ordinary window
    EXPECT_EQ(r.rec().ask.bar_by, StationBarBy::Return);
    EXPECT_EQ(r.rec().state, S::In);
    EXPECT_TRUE(r.rec().return_pending);
    EXPECT_EQ(r.rec().return_sigma_enu[2], 0.009);
    // Not a return: a later naming is a first one, by the pull too.
    EXPECT_LT(r.rec().returned_s, 0.0);
    EXPECT_FALSE(r.rec().returned_held);
    EXPECT_EQ(r.rec().out_edges, 0);
    // Nobody's datum receiver for an hour.
    EXPECT_TRUE(r.rec().beganAfresh(r.now() + R::kRootBarS - 30.0, R::kRootBarS));
    EXPECT_FALSE(r.rec().beganAfresh(r.now() + R::kRootBarS, R::kRootBarS));
    EXPECT_FALSE(r.rec(5).beganAfresh(r.now(), R::kRootBarS));
    // The next epoch drops what the solve carried of it, once, and of nobody else.
    networkStationVerdictColdReturn(r.fx->run(), ep);
    EXPECT_FALSE(r.rec().return_pending);
    EXPECT_EQ(r.fx->ctx().counters.sv_cold_returns, 1);
    EXPECT_FALSE((r.fx->ctx().entities.arcs[ArcId{StationId{3}, SatId{System::GPS, 5}, SignalId{System::GPS, '1', 'C'}}].eq34_prev_target.has_value()));
    EXPECT_TRUE((r.fx->ctx().entities.arcs[ArcId{StationId{5}, SatId{System::GPS, 5}, SignalId{System::GPS, '1', 'C'}}].eq34_prev_target.has_value()));
}

namespace {

/// A chain record in which @p root is the datum receiver of GPS, with @p members stations in its component.
std::shared_ptr<ChainEpochObs> chainWithRoot(const std::string& root, int members = 12) {
    auto obs = std::make_shared<ChainEpochObs>();
    obs->armed = true;
    for (const char* signal : {"L1C", "L2W"}) {
        ChainComponentObs c;
        c.group = std::string("G|") + signal;
        c.sys = "G";
        c.signal = signal;
        c.r1 = root;
        for (int i = 0; i < members; ++i) c.stations.push_back(i);
        obs->comps.push_back(c);
    }
    return obs;
}

void armQuiet(nlohmann::json& j) {
    arm(j);
    j["network"]["station_verdict_question"] = "quiet";
}

}  // namespace

TEST(StationQuestionRun, RefusedAgainUnderItsEasingItBeginsAfreshAtOnceAndOnlyOnceInARow) {
    QuestionRun r("at_once", armQuiet);
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    const auto close = [&r]() {   // its proof settles at the held place at this epoch
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * r.epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = r.now();
        r.proofSince(6000.0);
        stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
        r.rec().ask.p_ask = 1.0;
    };
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    close();
    ASSERT_TRUE(r.rec().ask.easesSince(r.now()));
    EXPECT_FALSE(r.rec().ask.easesSince(r.now() + 30.0));
    RingFixLink& L = rf.links[{3, "G05", "L1C", "L2W"}];
    L.held = true;
    L.decided_s = r.now();
    r.run(20, 6);
    EXPECT_FALSE(r.rec().ask.open());   // no second question
    EXPECT_EQ(r.n().opened, 1);
    EXPECT_EQ(r.q().fresh, 1);
    EXPECT_EQ(r.q().fresh_at_once, 1);
    EXPECT_FALSE(rf.links.at({3, "G05", "L1C", "L2W"}).held);
    EXPECT_TRUE(r.rec().return_pending);
    EXPECT_EQ(r.rec().return_sigma_enu[2], R::kSigmaUM);
    EXPECT_TRUE(r.rec().ask.barred());
    EXPECT_EQ(r.rec().ask.bar_by, StationBarBy::Return);
    EXPECT_GT(r.rec().ask.again_s, r.now() + StationAskRule::kAgainS - 60.0);
    // Refused on: the next question is an ordinary one, and neither its closing nor the asking after it begins afresh.
    r.rec().return_pending = false;
    r.rec().ask.p_ask = 1.0;
    r.run(8 * 20, 6);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_FALSE(r.rec().ask.again);
    const double fresh_s = r.rec().ask.fresh_s;
    close();
    r.run(2 * 20, 6);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_EQ(r.q().fresh, 1);
    EXPECT_EQ(r.rec().ask.fresh_s, fresh_s);
    // Asked past the wait, a new row begins.
    close();
    r.rec().ask.again_s = r.now();
    r.rec().ask.fresh_s = r.now() - StationAskRule::kAgainS;
    r.run(2 * 20, 6);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_LT(r.rec().ask.fresh_s, 0.0);
}

TEST(StationQuestionRun, WhatWasDecidedInTheHourBeforeIsLetGoInEveryConstellation) {
    for (const bool bar : {true, false}) {
        QuestionRun r(bar ? "young" : "young_proof", bar ? std::function<void(nlohmann::json&)>(armQuiet) : arm);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        auto& links = r.fx->ctx().carry.ring_fix->links;
        r.run(7 * 20, 0);   // ordinary windows: nothing since them to give back
        const double asked_s = r.now() + 20 * 30.0;   // the question opens as the next window closes
        const auto put = [&](int station, const char* sat, const char* sig2, double age_s) {
            RingFixLink& L = links[{station, sat, "L1C", sig2}];
            L.held = true;
            L.decided_s = asked_s - age_s;
        };
        put(3, "E11", "L5Q", kStationQuestionYoungS - 60.0);   // the other constellation, before the last ordinary window
        put(3, "E12", "L5Q", kStationQuestionYoungS + 60.0);
        put(5, "E11", "L5Q", kStationQuestionYoungS - 60.0);   // another station
        r.run(21, 6);
        ASSERT_TRUE(r.rec().ask.open());
        EXPECT_EQ(links.at({3, "E11", "L1C", "L5Q"}).held, !bar);
        EXPECT_TRUE(links.at({3, "E12", "L1C", "L5Q"}).held);
        EXPECT_TRUE(links.at({5, "E11", "L1C", "L5Q"}).held);
        EXPECT_EQ(r.q().young_links, bar ? 1 : 0);
    }
}

TEST(StationQuestionRun, WhatWasDecidedWhileItStoodIsLetGoAtItsClosing) {
    QuestionRun r("closing_links", armQuiet);
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    auto& links = r.fx->ctx().carry.ring_fix->links;
    r.run(7 * 20, 0);
    r.run(21, 6);
    ASSERT_TRUE(r.rec().ask.open());
    const double open_s = r.rec().ask.open_s;
    for (const auto& [sat, at] : {std::pair{"E11", 60.0}, {"E12", -60.0}}) {
        RingFixLink& L = links[{3, sat, "L1C", "L5Q"}];
        L.held = true;
        L.decided_s = open_s + at;
    }
    links[{5, "E11", "L1C", "L5Q"}] = links.at({3, "E11", "L1C", "L5Q"});
    links[{3, "G25", "L1C", "L2W"}] = links.at({3, "E11", "L1C", "L5Q"});   // the constellation that asked, after its quiet window
    EXPECT_EQ(r.rec().ask.held_back, "G");
    SyncedEpoch se;
    se.time.week = 2444;
    se.time.tow = 261060.0 + 30.0 * r.epoch;
    NetworkEpoch ep(se);
    ep.clock.pl_now_s = r.now();
    r.proofSince(6000.0);
    stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
    EXPECT_FALSE(links.at({3, "E11", "L1C", "L5Q"}).held);
    EXPECT_TRUE(links.at({3, "E12", "L1C", "L5Q"}).held);
    EXPECT_TRUE(links.at({5, "E11", "L1C", "L5Q"}).held);
    EXPECT_TRUE(links.at({3, "G25", "L1C", "L2W"}).held);
    EXPECT_EQ(r.q().closing_links, 1);
    EXPECT_TRUE(r.rec().ask.held_back.empty());   // the next question's own
    net::StationAskState q;
    q.holdsBack("G");
    q.holdsBack("GE");
    EXPECT_EQ(q.held_back, "GE");
    q.holdsBack({});
    q.holdsBack("G");
    EXPECT_EQ(q.held_back, "*");
    EXPECT_EQ(r.q().fresh, 0);
    EXPECT_FALSE(r.rec().return_pending);
}

TEST(StationQuestionRun, RefusedAgainAfterAClosingWithoutAProofItIsAskedInFull) {
    QuestionRun r("unproven", armQuiet);
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    const auto close = [&r]() {
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * r.epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = r.now();
        r.proofSince(6000.0);
        stationQuestionCloseUnproven(r.fx->run(), ep, 3, r.rec());
        r.rec().ask.p_ask = 1.0;
    };
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    close();
    ASSERT_TRUE(r.rec().ask.easesSince(r.now()));   // as after a proof: only what was proven differs
    r.run(20, 6);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_EQ(r.n().opened, 2);
    EXPECT_EQ(r.q().fresh_at_once, 0);
    EXPECT_TRUE(r.rec().ask.unproven);   // kept while the question stands
    // Its second closing in a row without one begins it afresh, at what would be called a move and not at 3 mm, bar or no bar.
    r.rec().ask.barred_s = -1.0;
    close();
    EXPECT_EQ(r.q().fresh, 1);
    EXPECT_EQ(r.rec().return_sigma_enu[0], R::kFloorHM);
    EXPECT_EQ(r.rec().return_sigma_enu[2], R::kFloorUM);
}

TEST(StationQuestionRun, ALinkThatStillHoldsKeepsItFromAFreshStartAtOnce) {
    for (const bool older : {true, false}) {
        QuestionRun r(older ? "at_once_holds" : "at_once_gives", armQuiet);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        r.run(7 * 20, 0);   // ordinary windows first
        r.run(21, 6);
        ASSERT_TRUE(r.rec().ask.open());
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * r.epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = r.now();
        r.proofSince(6000.0);
        stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
        r.rec().ask.p_ask = 1.0;
        ASSERT_GE(r.rec().ask.ordinary_s, kStart);
        RingFixLink& L = r.fx->ctx().carry.ring_fix->links[{3, "G17", "L1C", "L2W"}];   // held at every epoch of the run
        L.held = true;
        L.decided_s = older ? kStart : r.now();   // before its last ordinary window, or since: then the question takes it back
        r.run(20, 6);
        EXPECT_EQ(r.q().fresh_at_once, older ? 0 : 1);
        EXPECT_EQ(r.rec().ask.open(), older);
        EXPECT_EQ(L.held, older);
        if (older) { EXPECT_TRUE(r.rec().ask.again); }   // it may still begin afresh when this question closes at its place
    }
}

TEST(StationQuestionRun, ItsBarEndedOrADatumReceiverNoFreshStartAtOnce) {
    for (const bool datum : {false, true}) {
        QuestionRun r(datum ? "at_once_datum" : "at_once_bar", armQuiet);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        r.run(7 * 20 + 1, 6);
        ASSERT_TRUE(r.rec().ask.open());
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * r.epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = r.now();
        r.proofSince(6000.0);
        if (!datum) {   // its bar had ended at a quiet window: the easing is older than the closing
            r.rec().ask.barred_s = -1.0;
            r.rec().ask.easing_s = r.now() - 600.0;
        }
        stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
        EXPECT_TRUE(r.rec().ask.easing());
        r.rec().ask.p_ask = 1.0;
        if (datum) r.chain = chainWithRoot("ST13");
        for (int i = 0; i < 40 && !r.rec().ask.open() && r.rec().state != S::Out; ++i) r.step(6);
        EXPECT_EQ(r.q().fresh_at_once, 0);
        EXPECT_EQ(r.n().opened, 2);
        if (datum) continue;
        // At the second closing: only while the bar stands.
        EXPECT_TRUE(r.rec().ask.again);
        r.rec().ask.barred_s = -1.0;
        r.proofSince(6000.0);
        stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});
        EXPECT_EQ(r.q().fresh, 0);
        EXPECT_FALSE(r.rec().return_pending);
    }
}

TEST(StationQuestionRun, TheLimitAndAStopBeginTheProofAgainAndTheQuestionStands) {
    QuestionRun r("again");
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    r.proofSince(R::kSettleLimitS - 30.0);
    r.step(6);
    EXPECT_TRUE(r.underProof());
    EXPECT_EQ(r.q().again_limit, 0);
    r.step(6);
    EXPECT_FALSE(r.underProof());   // the next one begins with the station's next observations
    EXPECT_EQ(r.q().again_limit, 1);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_EQ(r.rec().state, S::In);

    r.proofSince(600.0);
    r.epoch += 60;   // the whole network stops for half an hour
    r.step(0);
    EXPECT_FALSE(r.underProof());
    EXPECT_EQ(r.q().again_gap, 1);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_EQ(r.n().ended_gap, 0);
    r.proofSince(30.0);   // the stop is answered once
    r.step(0);
    EXPECT_TRUE(r.underProof());
    EXPECT_EQ(r.q().again_gap, 1);
}

TEST(StationQuestionRun, AtTheLimitAProofThatHoldsItsIntegersGoesOnOnce) {
    for (const bool holds : {true, false}) {
        QuestionRun r(holds ? "goes_on" : "no_integers");
        r.run(7 * 20 + 1, 6);
        ASSERT_TRUE(r.rec().ask.open());
        r.proofSince(R::kSettleLimitS - 30.0);
        const auto user = [&r]() -> StationUser& { return *r.fx->setup().station_users.asked.at(3); };
        user().proof.epochs = 360;
        user().proof.held_run = holds ? 305 : R::kHoldEpochs - 1;
        user().last_epoch_s = r.now();
        user().proof.fail = holds ? kStationUserBarSigma : kStationUserBarSigma | kStationUserBarHold;
        r.step(6);
        EXPECT_EQ(r.q().extended, 0);   // not before the limit
        r.step(6);
        EXPECT_EQ(r.q().extended, holds ? 1 : 0);
        EXPECT_EQ(r.q().again_limit, holds ? 0 : 1);
        EXPECT_EQ(r.underProof(), holds);
        EXPECT_TRUE(r.rec().ask.open());
        if (!holds) continue;
        EXPECT_EQ(user().proof.epochs, 360);   // the same proof
        user().start_s = r.now() - (2.0 * R::kSettleLimitS - 30.0);
        r.step(6);
        EXPECT_TRUE(r.underProof());
        r.step(6);   // the second limit: once is once, whatever it holds
        EXPECT_FALSE(r.underProof());
        EXPECT_EQ(r.q().extended, 1);
        EXPECT_EQ(r.q().again_limit, 1);
        EXPECT_TRUE(r.rec().ask.open());
        EXPECT_EQ(r.rec().state, S::In);
    }
}


TEST(StationQuestionDatum, WhoseReceiverAStationIs) {
    const auto obs = chainWithRoot("ST13");
    EXPECT_EQ(chainDatumReceiverOf(obs.get(), "ST13"), "G");   // two bands, one letter
    EXPECT_EQ(chainDatumReceiverOf(obs.get(), "ST14"), "");
    ChainComponentObs e = obs->comps.front();
    e.sys = "E";
    obs->comps.push_back(e);
    EXPECT_EQ(chainDatumReceiverOf(obs.get(), "ST13"), "EG");
    EXPECT_EQ(chainDatumReceiverOf(chainWithRoot("ST13", 1).get(), "ST13"), "");   // alone in its component it is nobody else's
    obs->armed = false;
    EXPECT_EQ(chainDatumReceiverOf(obs.get(), "ST13"), "");
    EXPECT_EQ(chainDatumReceiverOf(nullptr, "ST13"), "");
}

TEST(StationQuestionDatum, ADatumReceiverThatAsksGoesOutInTheSameEpoch) {
    QuestionRun r("datum_out", armQuiet);
    r.chain = chainWithRoot("ST13");
    r.run(7 * 20, 6);
    ASSERT_EQ(r.rec().state, S::In);
    EXPECT_EQ(r.q().datum_out, 0);
    r.step(6);
    EXPECT_EQ(r.n().opened, 1);
    EXPECT_EQ(r.q().datum_out, 1);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_EQ(r.rec().out_edges, 1);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_FALSE(r.rec().ask.barred());
    EXPECT_FALSE(r.underProof());        // the return's receiver proves it, as after any out edge
    EXPECT_EQ(r.q().ended_other, 1);
}

TEST(StationQuestionDatum, TheQuestionReachesTheLevelAgreementsGuardWhetherTheRoleLeavesOrNot) {
    for (const char* form : {"quiet", "proof"}) {
        SCOPED_TRACE(form);
        QuestionRun r(std::string("datum_guard_") + form, [&](nlohmann::json& j) {
            arm(j);
            j["network"]["station_verdict_question"] = form;
        });
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        RingFixLevelAgreement& level = r.fx->ctx().carry.ring_fix->level;
        level.on = true;
        r.fx->ctx().carry.ring_fix->pairs = {{"G", "L1C", "L2W"}};
        r.chain = chainWithRoot("ST13");
        r.run(7 * 20, 6);
        EXPECT_EQ(level.counters.guard_idle, 0);
        r.run(3, 6);   // the question, and two epochs in which it stands or the station is out
        EXPECT_EQ(level.counters.guard_idle, 1);   // reached once; the record has no tree, so nothing is in doubt
    }
}

TEST(StationQuestionDatum, AnotherStationAndOneThatKeepsItsRoleStayIn) {
    QuestionRun other("datum_other", armQuiet);
    other.chain = chainWithRoot("ST14");
    other.run(7 * 20 + 1, 6);
    EXPECT_TRUE(other.rec().ask.open());
    EXPECT_EQ(other.rec().state, S::In);
    EXPECT_EQ(other.q().datum_out, 0);

    QuestionRun kept("datum_kept", [](nlohmann::json& j) {   // the role does not leave: nothing to take out for
        armQuiet(j);
        j["network"]["station_verdict_question_roles"] = false;
    });
    kept.chain = chainWithRoot("ST13");
    kept.run(7 * 20 + 1, 6);
    EXPECT_TRUE(kept.rec().ask.open());
    EXPECT_EQ(kept.rec().state, S::In);

    QuestionRun proof("datum_proof");   // the form without a bar takes no role
    proof.chain = chainWithRoot("ST13");
    proof.run(7 * 20 + 1, 6);
    EXPECT_TRUE(proof.rec().ask.open());
    EXPECT_EQ(proof.rec().state, S::In);
}

TEST(StationQuestionDatum, OneThatBecomesItWhileTheQuestionStandsGoesOut) {
    QuestionRun r("datum_later", armQuiet);
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    r.chain = chainWithRoot("ST13");
    r.step(6);
    EXPECT_EQ(r.q().datum_out, 1);
    EXPECT_EQ(r.rec().state, S::Out);
}

TEST(StationQuestionFar, HeldIntegersFarFromThePlaceAndPastTheirSigma) {
    StationUserProof p;
    StationUserEpoch e = settledAt(0.05);
    EXPECT_FALSE(stationQuestionFar(p, e));   // no epoch
    p.epochs = 60;
    p.fail = kStationUserBarSigma | kStationUserBarSteady;
    EXPECT_TRUE(stationQuestionFar(p, e));    // not settled, and far
    p.fail |= kStationUserBarHold;
    EXPECT_FALSE(stationQuestionFar(p, e));   // without its integers it says nothing
    p.fail = 0;
    EXPECT_FALSE(stationQuestionFar(p, settledAt(kStationQuestionFarM)));   // the place test's distances are the proof's
    e.sigma_enu = {0.011, 0.002, 0.006};
    EXPECT_FALSE(stationQuestionFar(p, e));   // 5 cm at 1.1 cm stated
    e.offset_enu = {-0.04, 0.04, 0.5};        // across, any direction
    EXPECT_TRUE(stationQuestionFar(p, e));
    p.var_phase = R::kVarPhaseMax;
    EXPECT_TRUE(stationQuestionFar(p, e));
    p.var_phase = R::kVarPhaseMax + 0.01;     // its phases do not fit where it stands: no word
    EXPECT_FALSE(stationQuestionFar(p, e));
}

namespace {

/// The question with the smooth field of moved stations, and what the field needs.
void armField(nlohmann::json& j) {
    armQuiet(j);
    auto& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.003;
    n["station_position_sigma_u_m"] = 0.010;
    n["station_open_response"]      = true;
    n["station_open_move"]          = true;
    n["stop_windup_walk"]           = true;
    n["ring_fix"]["network_stop_s"] = 300.0;
    n["ring_fix"]["network_stop_test_level"]    = 0.001;
    n["ring_fix"]["network_stop_test_stations"] = true;
    n["cycle_slip"]["if_phase_td_wet_delay"]    = true;
    n["station_open_move_field"]    = true;
}

}  // namespace

TEST(StationQuestionPlace, AReceiverReadFromAnotherPlaceKeepsWhatItDid) {
    StationUser u, w;
    u.held_arp = w.held_arp = {4164188.9032, 4590415.3450, 1506958.7567};
    const Eigen::Vector3d d(0.004, 0.040, -0.02);
    for (int i = 0; i < 95; ++i) {   // one is read from the new place from epoch 47 on, the other from the start
        StationUserEpoch e = settledAt(0.041 + 1e-5 * i);
        if (i == 47) stationUserMeasureFrom(u, d, {0.002, 0.002, 0.01});
        StationUserEpoch f = e;
        f.offset_enu -= d;
        stationUserProofStep(u.proof, i < 47 ? e : f);
        stationUserProofStep(w.proof, f);
    }
    EXPECT_EQ(u.proof.settled, w.proof.settled);
    EXPECT_TRUE(u.proof.settled);
    EXPECT_NEAR((u.proof.window_means.front() - w.proof.window_means.front()).norm(), 0.0, 1e-12);
    EXPECT_NEAR((u.proof.marks.front().offset_enu - w.proof.marks.front().offset_enu).norm(), 0.0, 1e-12);
    EXPECT_NEAR((u.held_arp - w.held_arp).norm(), d.norm(), 1e-6);
    const Eigen::Vector3d place = u.held_arp;
    const Eigen::Vector3d settled = u.proof.at.offset_enu;
    stationUserMeasureFrom(u, d, {0.001, 0.001, 0.01});   // the same place, better known: nothing moves
    EXPECT_EQ(u.held_arp, place);
    EXPECT_EQ(u.place_sigma_enu.x(), 0.001);
    stationUserMeasureFrom(u, Eigen::Vector3d::Zero(), Eigen::Vector3d::Zero());   // and back: the settled place is the same point
    EXPECT_NEAR((u.proof.at.offset_enu - settled - d).norm(), 0.0, 1e-12);
}

TEST(StationQuestionPlace, OnlyAStationWhoseOpeningHasEndedAndOnlyWithTheField) {
    QuestionRun r("place", armField);
    net::StationPositionCarry& pc = net::put(r.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    for (std::size_t a = 0; a < 2; ++a) {
        pc.enu[a].emplace();
        pc.enu[a]->value_abs = a == 0 ? 0.004 : 0.041;
        pc.enu[a]->var = 4e-6;
    }
    EXPECT_FALSE(stationCarriedPlace(r.fx->ctx(), 3));   // never opened: a carried offset of a held station is the network's own doubt
    pc.opening.emplace();
    pc.opening->open_s = kStart;
    EXPECT_FALSE(stationCarriedPlace(r.fx->ctx(), 3));   // it stands
    pc.opening->joined_s = kStart + 3600.0;
    const auto p = stationCarriedPlace(r.fx->ctx(), 3);
    ASSERT_TRUE(p);
    EXPECT_EQ(p->enu, Eigen::Vector3d(0.004, 0.041, 0.0));
    EXPECT_NEAR(p->sigma_enu.x(), 0.002, 1e-15);
    EXPECT_FALSE(stationCarriedPlace(r.fx->ctx(), 4));
    pc.opening->given.emplace();   // it went back to its old place at a give-back: the held coordinate is its own again
    pc.opening->given->back = true;
    pc.opening->given->old_enu = {0.004, 0.015, 0.0};
    EXPECT_FALSE(stationCarriedPlace(r.fx->ctx(), 3));
    pc.opening->given->old_enu = {0.004, 0.041, 0.0};   // an earlier move had carried it away from there
    EXPECT_TRUE(stationCarriedPlace(r.fx->ctx(), 3));
    pc.opening->given.reset();
    QuestionRun off("place_off", armQuiet);   // the same station without the field's key
    net::put(off.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos) = pc;
    EXPECT_FALSE(stationCarriedPlace(off.fx->ctx(), 3));
}

TEST(StationQuestionPlace, AStationBornAgainSinceItsOpeningIsReadFromItsHeldCoordinate) {
    QuestionRun r("place_reborn", armField);
    net::StationPositionCarry& pc = net::put(r.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    const auto carry = [&pc] {
        for (std::size_t a = 0; a < 2; ++a) {
            pc.enu[a].emplace();
            pc.enu[a]->value_abs = 0.003;
            pc.enu[a]->var = 4e-6;
        }
    };
    carry();
    pc.opening.emplace();
    pc.opening->open_s = kStart;
    pc.opening->joined_s = kStart + 3600.0;
    ASSERT_TRUE(stationCarriedPlace(r.fx->ctx(), 3));
    stationPositionRebirth(pc, {0.01, 0.01, 0.02}, kStart + 7200.0);   // it went out, was proven and came back
    carry();                                                           // and is carried again, about the proven coordinate
    ASSERT_TRUE(pc.opening);                                           // the opening's record outlives the return
    EXPECT_FALSE(stationCarriedPlace(r.fx->ctx(), 3));
    pc.opening->open_s = kStart + 9000.0;                              // opened anew after the return: the carried place counts again
    pc.opening->joined_s = kStart + 12600.0;
    EXPECT_TRUE(stationCarriedPlace(r.fx->ctx(), 3));
}

TEST(StationQuestionPlace, TheProofsWordIsSaidAgainstTheCarriedPlace) {
    QuestionRun r("place_word", armQuiet);
    std::vector<std::string> report;
    GnssTime t;
    const StationReturnCheckSinks sinks{r.fx->ctx().counters, report, r.fx->run().traces, t, false};
    const auto word = [&](double north, const Eigen::Vector3d& place, const Eigen::Vector3d& sigma) {
        StationUser u;
        u.held_arp = {4164188.9032, 4590415.3450, 1506958.7567};
        stationUserMeasureFrom(u, place, sigma);
        StationProofWord w = StationProofWord::Open;
        for (int i = 0; i < 80 && w == StationProofWord::Open; ++i) {
            StationUserEpoch e = settledAt(north);
            e.offset_enu -= u.place_enu;   // as the engine's epoch is read from held_arp
            w = stationQuestionProofRead(sinks, "ST13", u, e, {}, false);
        }
        return w;
    };
    const Eigen::Vector3d none = Eigen::Vector3d::Zero(), moved(0.0, 0.040, 0.0), known(0.002, 0.002, 0.01), unsure(0.028, 0.017, 0.06);
    EXPECT_EQ(word(0.040, none, none), StationProofWord::Adopt);      // from the held coordinate: away
    EXPECT_EQ(word(0.040, moved, known), StationProofWord::Held);     // where the network carries it
    EXPECT_EQ(word(0.000, moved, known), StationProofWord::Adopt);    // at the old place, which the network has left
    EXPECT_EQ(word(0.080, moved, unsure), StationProofWord::Held);    // 40 mm from a place known to 28
    EXPECT_EQ(word(0.160, moved, unsure), StationProofWord::Adopt);   // and 120
}

TEST(StationQuestionPlace, AStationCarriedElsewhereDoesNotBeginAfresh) {
    QuestionRun r("place_fresh", armField);
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    net::StationPositionCarry& pc = net::put(r.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    for (std::size_t a = 0; a < 2; ++a) pc.enu[a].emplace();
    pc.opening.emplace();
    pc.opening->open_s = kStart - 7200.0;
    pc.opening->joined_s = kStart - 3600.0;
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    SyncedEpoch se;
    se.time.week = 2444;
    se.time.tow = 261060.0 + 30.0 * r.epoch;
    NetworkEpoch ep(se);
    ep.clock.pl_now_s = r.now();
    r.rec().ask.again = true;
    r.proofSince(6000.0);
    stationQuestionCloseHeld(r.fx->run(), ep, 3, r.rec(), {0.002, 0.0015, 0.009});   // at the second closing
    r.rec().ask.p_ask = 1.0;
    r.run(20, 6);                                                                     // and at the asking
    EXPECT_EQ(r.q().fresh, 0);
    EXPECT_TRUE(r.rec().ask.open());
}

TEST(StationQuestionFar, TheProofBeginsWithANewReceiverAndTheOneThatSaidSoIsGone) {
    for (const bool final_out : {false, true}) {
        QuestionRun r(final_out ? "far_final" : "far_new", armQuiet);
        LogManager lm;
        ProductParser parser(r.cfg, lm);
        r.fx->setup().sync = std::make_unique<MultiRinexSync>(r.cfg, BaselineConfig{}, lm, parser);   // no station loaded
        r.run(7 * 20 + 1, 6);
        ASSERT_TRUE(r.rec().ask.open());
        r.proofSince(2100.0);
        StationUser& old = *r.fx->setup().station_users.asked.at(3);
        old.proof.epochs = 70;
        old.proof.held_run = 30;
        old.elsewhere = true;
        old.place_tests = 2;
        r.rec().returned_held = final_out;   // named again after a return at its held place: final
        GnssTime t;
        t.week = 2444;
        t.tow = 261060.0 + 30.0 * r.epoch;
        StationUserEpoch e = settledAt(0.08);
        stationQuestionOut(r.fx->run(), t, 3, r.rec(), e, StationQuestionLeaves::Far);
        EXPECT_EQ(r.rec().state, S::Out);
        EXPECT_EQ(r.q().far_out, 1);
        EXPECT_FALSE(r.rec().first_proof.standsFor(r.rec().out_s));   // "far" is no proof: nothing to agree with
        EXPECT_FALSE(r.rec().ask.open() || r.rec().ask.barred());
        EXPECT_FALSE(r.underProof());
        const auto& users = r.fx->setup().station_users.users;
        ASSERT_EQ(users.count(3), final_out ? 0u : 1u);
        EXPECT_EQ(r.fx->ctx().counters.sv_users_started, final_out ? 0 : 1);
        if (final_out) {
            r.fx->setup().sync.reset();
            continue;
        }
        const StationUser& u = *users.at(3);
        EXPECT_EQ(u.start_s, r.now());        // a full proof from here, not from the question
        EXPECT_EQ(u.proof.epochs, 0);
        EXPECT_EQ(u.proof.held_run, 0);
        EXPECT_EQ(u.place_tests, 0);
        EXPECT_FALSE(u.elsewhere);
        EXPECT_EQ(u.extended_s, 0.0);
        EXPECT_TRUE(u.from_question);         // and with the question's one extension
        r.fx->setup().sync.reset();           // before what it was made of
    }
}

TEST(StationQuestionFar, ItsProofKeepsTheOneExtensionWhereTheStationIsOut) {
    for (const bool from_question : {true, false}) {
        QuestionRun r(from_question ? "out_goes_on" : "out_unsettled", armQuiet);
        r.rec().state = S::Out;
        r.rec().out_s = r.now() - R::kSettleLimitS;   // the limit counts from the out edge without the way back
        auto u = std::make_unique<StationUser>();
        u->start_s = r.now() - R::kSettleLimitS;
        u->last_epoch_s = r.now() - 30.0;
        u->proof.epochs = 360;
        u->proof.fail = kStationUserBarSigma;
        u->from_question = from_question;
        r.fx->ctx().counters.sv_last_s = r.now() - 30.0;
        r.fx->setup().station_users.users[3] = std::move(u);
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = r.now();
        networkStationReturn(r.fx->run(), ep, {});
        EXPECT_EQ(r.q().extended, from_question ? 1 : 0);
        EXPECT_EQ(r.rec().final_out, from_question ? net::StationVerdictFinal::None : net::StationVerdictFinal::Unsettled);
    }
}

TEST(StationQuestionFar, ItsProofHasItsLimitWhereRetriesAreArmed) {
    QuestionRun r("out_clock", [](nlohmann::json& j) {
        armQuiet(j);
        j["network"]["station_verdict_retry"] = true;
    });
    ASSERT_TRUE(r.fx->ctx().knobs.station_way_back);
    r.rec().state = S::Out;
    r.rec().out_s = r.now() - 9000.0;
    r.rec().way.proof_s = -1.0;             // as the epoch's end leaves it at an out edge
    auto u = std::make_unique<StationUser>();
    u->start_s = r.now() - R::kSettleLimitS;
    u->proof.epochs = 360;
    u->proof.fail = kStationUserBarHold;    // no integers: it does not go on
    u->from_question = true;
    r.fx->setup().station_users.users[3] = std::move(u);
    SyncedEpoch se;
    se.time.week = 2444;
    se.time.tow = 261060.0;
    NetworkEpoch ep(se);
    ep.clock.pl_now_s = r.now();
    networkStationReturn(r.fx->run(), ep, {});
    EXPECT_EQ(r.rec().final_out, net::StationVerdictFinal::Unsettled);
}

TEST(StationQuestionRun, AnotherOutEdgeAndAnOpeningEndIt) {
    QuestionRun out("overtaken");
    out.run(7 * 20 + 1, 6);
    ASSERT_TRUE(out.rec().ask.open());
    out.proofSince(600.0);
    out.rec().state = S::Out;
    out.step(0);
    EXPECT_FALSE(out.rec().ask.open());
    EXPECT_FALSE(out.underProof());
    EXPECT_EQ(out.n().overtaken, 1);

    QuestionRun opened("opened");
    opened.run(7 * 20 + 1, 6);
    ASSERT_TRUE(opened.rec().ask.open());
    net::StationPositionCarry& pc = net::put(opened.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s = kStart;
    opened.step(6);
    EXPECT_FALSE(opened.rec().ask.open());
    EXPECT_EQ(opened.n().ended_opening, 1);
}

TEST(StationQuestionRun, OffRuleKActsAndNothingIsRead) {
    QuestionRun r("off_acts", [](nlohmann::json& j) { arm(j); j["network"]["station_verdict_question"] = "off"; });
    r.run(7 * 20 + 1, 6);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_TRUE(r.fx->ctx().carry.station_ask.window.empty());
    EXPECT_EQ(r.n().windows, 0);
    EXPECT_EQ(r.q().proofs + r.q().again_gap + r.q().again_limit, 0);
}

TEST(StationQuestionState, AStandingQuestionCrossesAWarmResumeAndAnotherRunRefusesIt) {
    QuestionRun w("state");
    w.run(7 * 20, 0);
    w.run(21, 6);
    ASSERT_TRUE(w.rec().ask.open());
    w.rec().ask.again_s = kStart + 7200.0 / 7.0;
    w.rec().ask.opened_first = true;
    w.rec().ask.fresh_s = kStart + 1.0 / 7.0;
    w.rec().ask.again = true;
    w.rec().ask.dropped = 1;
    w.rec().ask.held_back = "GC";
    w.rec().ask.unproven = true;
    w.rec().ask.restart_system = 'G';
    const net::StationAskState a = w.rec().ask;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(w.fx->run(), n);
    ASSERT_NE(text.find("SQ,ST13,"), std::string::npos) << text;

    QuestionRun r("state_leg");
    std::swap(r.fx->setup().stations[3], r.fx->setup().stations[8]);   // another roster order: matched by name
    r.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(r.fx->run());
    EXPECT_EQ(r.fx->ctx().counters.station_memory_refused_malformed, 0);
    EXPECT_EQ(r.q().restored, 12);   // the others' last ordinary windows with it
    const net::StationAskState& b = r.rec(8).ask;
    EXPECT_TRUE(b.open());
    EXPECT_EQ(b.open_s, a.open_s);
    EXPECT_EQ(b.barred_s, a.barred_s);
    EXPECT_EQ(b.again_s, a.again_s);
    EXPECT_EQ(b.p_ask, a.p_ask);
    EXPECT_EQ(b.asked, a.asked);
    EXPECT_EQ(b.ordinary_s, a.ordinary_s);
    EXPECT_EQ(b.fresh_s, a.fresh_s);
    EXPECT_TRUE(b.again);
    EXPECT_EQ(b.dropped, 1);
    EXPECT_EQ(b.held_back, "GC");
    EXPECT_TRUE(b.unproven);
    EXPECT_FALSE(r.rec(3).ask.unproven);
    EXPECT_TRUE(r.rec(3).ask.held_back.empty());
    EXPECT_FALSE(r.rec(3).ask.again);
    EXPECT_EQ(b.opened_first, a.opened_first);
    EXPECT_EQ(b.restart_system, a.restart_system);
    EXPECT_FALSE(r.rec(3).ask.open());
    EXPECT_EQ(r.rec(3).ask.ordinary_s, w.rec(8).ask.ordinary_s);

    // The line of a state from before the fresh start and the receivers dropped ends earlier: it is read as what it meant.
    const std::size_t from = text.find("SQ,ST13,"), to = text.find('\n', from);
    std::string line = text.substr(from, to - from);
    for (const int fields : {17, 16, 15, 13, 12}) {
        while (std::count(line.begin(), line.end(), ',') >= fields) line.resize(line.rfind(','));
        QuestionRun old("state_old");
        old.fx->ctx().carry.resume.station_memory = text.substr(0, from) + line + text.substr(to);
        networkStationMemoryRestore(old.fx->run());
        const net::StationAskState& o = old.rec(3).ask;
        EXPECT_EQ(old.fx->ctx().counters.station_memory_refused_malformed, fields == 12 ? 1 : 0);
        EXPECT_EQ(old.q().restored, fields == 12 ? 11 : 12);   // a damaged line costs its own station's question
        EXPECT_EQ(o.open_s, fields == 12 ? -1.0 : a.open_s);
        EXPECT_EQ(o.ordinary_s, fields == 12 ? -1.0 : a.ordinary_s);
        EXPECT_EQ(o.fresh_s, fields >= 15 ? a.fresh_s : -1.0);
        EXPECT_EQ(o.again, fields >= 15);
        EXPECT_EQ(o.dropped, fields >= 16 ? 1 : 0);
        EXPECT_FALSE(o.unproven);
        EXPECT_EQ(o.held_back, fields == 17 ? "GC" : "");   // not known: every constellation is let go at the closing
    }

    QuestionRun off("state_off", [](nlohmann::json& j) { arm(j); j["network"]["station_verdict_question"] = "off"; });
    EXPECT_FALSE(networkStationMemorySectionRefusal(text, off.cfg).empty());
    EXPECT_TRUE(networkStationMemorySectionRefusal(text, w.cfg).empty());
    off.run(2, 0);
    EXPECT_EQ(networkStationMemoryWrite(off.fx->run(), n).find("SQ,"), std::string::npos);
}
