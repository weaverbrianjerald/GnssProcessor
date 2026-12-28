/**
 * @file test_network_station_ask.cpp
 * @brief The question to a station that stays in (network.station_verdict_ask, network/qc/StationAsk.hpp).
 *
 * Covered:
 *   - the key: "off" by default; "links" and "by_system" with the verdict, its return and rule K; refused without one of
 *     them and for another word;
 *   - the count: the other stations' rate by moments, the beta-binomial, both forms' probabilities, against values
 *     computed apart (numpy); no probability without a refused link or with too few other stations; a constellation
 *     refused more often everywhere does not hide the others;
 *   - the answer: "moved" after twenty contradicting epochs in a row with integers held, not after nineteen and never
 *     from a float; "not moved" needs integers held for sixty, a clear run of twenty and a stated sigma that would have
 *     seen a move of 5 cm; the variance factor widens and never narrows; no sigma, no word;
 *   - the run: rule K's own bar takes nobody out; the question opens at the close of the station's seventh window and
 *     bars its datum roles; within two hours of "not moved" only a less probable count asks again; no answer in three
 *     hours takes it out; another out edge, an earthquake opening and a
 *     network-wide gap end it; off, rule K acts and nothing is tallied;
 *   - the integers: at a question those decided since the station's last ordinary window are given up, older ones stay;
 *   - a wrong first link: the common shift of the free links of one constellation, over the half cycle too, not with two
 *     groups, nor about zero, nor while another constellation is refused or holds too little; after "not moved" it opens
 *     the constellation once after twenty epochs in a row;
 *   - the ring fix: a link of an asked station is refused with cause "asked" and one refused for its fraction keeps
 *     that cause.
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
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using A = StationAskRule;

bool loadAskWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"].erase("station_verdict_ask");
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_ask_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

void armAsk(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
    j["network"]["station_verdict_ask"] = "links";
}

const std::vector<std::pair<int, int>> kOthers = {{12, 0}, {11, 1}, {13, 0}, {10, 0}, {14, 2}, {12, 0},
                                                  {9, 0},  {15, 1}, {11, 0}, {12, 3}, {13, 0}, {10, 0}};
const std::vector<std::pair<int, int>> kOthersG = {{6, 0}, {5, 0}, {7, 0}, {5, 0}, {7, 1}, {6, 0},
                                                   {4, 0}, {8, 0}, {6, 0}, {6, 1}, {7, 0}, {5, 0}};

/// The other stations with the counts above split into GPS and BeiDou.
std::vector<StationAskLinks> othersBySystem() {
    std::vector<StationAskLinks> out;
    for (std::size_t i = 0; i < kOthers.size(); ++i)
        out.push_back({{'C', {kOthers[i].first - kOthersG[i].first, kOthers[i].second - kOthersG[i].second}},
                       {'G', kOthersG[i]}});
    return out;
}

StationUserEpoch at(double east, double north, double sigma, bool held, double factor = 0.1) {
    StationUserEpoch e;
    e.offset_enu = {east, north, 0.0};
    e.sigma_enu = {sigma, sigma, 2.0 * sigma};
    e.held = held;
    e.phase_n = 20;
    e.phase_z2 = 20.0 * factor;
    return e;
}

/// Twelve stations with ten links each, stepped one 30 s epoch at a time.
struct AskRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int epoch = 0;

    explicit AskRun(const std::string& tag, const std::function<void(nlohmann::json&)>& arm = armAsk) {
        if (!loadAskWith(arm, cfg, tag)) throw std::runtime_error("the question's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 12; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "ST" + std::to_string(10 + i);
        }
    }

    /// One epoch: station 3 has @p refused of its ten links refused for their fraction, the others none.
    void step(int refused) {
        StationVerdictCounters& c = fx->ctx().counters;
        const bool on = fx->ctx().knobs.station_ask != StationAskForm::Off;
        for (int s = 0; s < 12; ++s)
            for (int k = 0; k < 10; ++k) {
                const bool f = s == 3 && k < refused;
                stationVerdictTallyLink(c, s, f, !f);
                if (on) stationAskTallyLink(fx->ctx().carry.station_ask, s, "G" + std::to_string(10 + k), f);
            }
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = 2444.0 * 604800.0 + se.time.tow;
        networkStationVerdict(fx->run(), ep);
        networkStationAsk(fx->run(), ep);
        ++epoch;
    }
    /// One epoch of station 3's free GPS links with one shift, beside three held Galileo links, the others in order.
    void stepShift(double shift) {
        StationAskTally& tally = fx->ctx().carry.station_ask;
        for (int k = 0; k < 4; ++k) stationAskTallyLink(tally, 3, "G" + std::to_string(10 + k), true, false, shift + 0.01 * k, 0.08);
        for (int k = 0; k < 3; ++k) stationAskTallyLink(tally, 3, "E" + std::to_string(10 + k), false, true, 0.0, 0.001);
        step(0);
    }
    void run(int epochs, int refused) {
        for (int i = 0; i < epochs; ++i) step(refused);
    }
    net::StationVerdictRecord& rec(int s = 3) {
        return net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
    StationAskCounters& n() { return fx->ctx().counters.ask; }
};

}  // namespace

TEST(StationAskKey, OffByDefaultTwoFormsRefusedWithoutWhatItReads) {
    GnssConfig off, links, by_system, bad, no_k, no_return;
    ASSERT_TRUE(loadAskWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_EQ(off.getNetworkConfig().station_verdict_ask, "off");
    ASSERT_TRUE(loadAskWith(armAsk, links, "links"));
    EXPECT_EQ(links.getNetworkConfig().station_verdict_ask, "links");
    ASSERT_TRUE(loadAskWith([](nlohmann::json& j) { armAsk(j); j["network"]["station_verdict_ask"] = "by_system"; },
                            by_system, "by_system"));
    EXPECT_FALSE(loadAskWith([](nlohmann::json& j) { armAsk(j); j["network"]["station_verdict_ask"] = "yes"; }, bad, "bad"));
    EXPECT_FALSE(loadAskWith([](nlohmann::json& j) { armAsk(j); j["network"]["station_verdict_fraction"] = false; }, no_k,
                             "no_k"));
    EXPECT_FALSE(loadAskWith([](nlohmann::json& j) { j["network"]["station_verdict_ask"] = "links"; }, no_return, "alone"));
}

TEST(StationAskCount, RateAndTailsAgainstValuesComputedApart) {
    const StationAskRate r = stationAskRate(kOthers);
    EXPECT_EQ(r.stations, 12);
    EXPECT_NEAR(r.mean, 0.04929577464788732, 1e-14);
    EXPECT_NEAR(r.rho, 0.05793128702971406, 1e-14);
    const std::vector<double> pmf = stationAskPmf(4, r);
    ASSERT_EQ(pmf.size(), 5u);
    EXPECT_NEAR(pmf[0], 0.8306857506004629, 1e-12);
    EXPECT_NEAR(pmf[4], 0.0001557873262851931, 1e-14);
    std::vector<StationAskLinks> others;
    for (const auto& o : kOthers) others.push_back({{'G', o}});
    EXPECT_NEAR(stationAskProbability(StationAskForm::Links, {{'G', {13, 5}}}, others), 0.008186809806189577, 1e-12);
    EXPECT_NEAR(stationAskProbability(StationAskForm::Links, {{'G', {10, 4}}}, others), 0.010698037388700607, 1e-12);
    // No refused link anywhere else: the rate is half a link, never zero.
    const StationAskRate none = stationAskRate({{10, 0}, {12, 0}});
    EXPECT_NEAR(none.mean, 0.5 / 22.0, 1e-15);
    EXPECT_EQ(none.rho, 0.0);
}

TEST(StationAskCount, EachLinkAgainstItsOwnConstellation) {
    const std::vector<StationAskLinks> others = othersBySystem();
    const StationAskLinks mostly_gps{{'C', {6, 1}}, {'G', {7, 3}}}, mostly_bds{{'C', {6, 3}}, {'G', {7, 1}}};
    EXPECT_NEAR(stationAskProbability(StationAskForm::BySystem, mostly_gps, others), 0.00044590472420667554, 1e-14);
    EXPECT_NEAR(stationAskProbability(StationAskForm::BySystem, mostly_bds, others), 0.002420272496760243, 1e-13);
    // All links together do not see the difference: four of thirteen both times.
    EXPECT_EQ(stationAskProbability(StationAskForm::Links, mostly_gps, others),
              stationAskProbability(StationAskForm::Links, mostly_bds, others));
    EXPECT_EQ(stationAskProbability(StationAskForm::BySystem, {{'G', {7, 0}}}, others), 1.0);
    EXPECT_EQ(stationAskProbability(StationAskForm::Off, mostly_gps, others), 1.0);
    const std::vector<StationAskLinks> few(others.begin(), others.begin() + A::kMinOthers - 1);
    EXPECT_EQ(stationAskProbability(StationAskForm::Links, mostly_gps, few), 1.0);
    EXPECT_EQ(stationAskProbability(StationAskForm::BySystem, mostly_gps, few), 1.0);
}

TEST(StationAskAnswer, MovedAfterTwentyContradictingEpochsInARow) {
    net::StationAskState q;
    double p = 1.0;
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) ASSERT_EQ(stationAskStep(q, at(0.05, 0.0, 0.007, true), p), StationAskAnswer::None);
    EXPECT_NEAR(p, std::exp(-0.5 * (0.05 / 0.007) * (0.05 / 0.007)), 1e-15);
    EXPECT_EQ(stationAskStep(q, at(0.005, 0.0, 0.007, true), p), StationAskAnswer::None);   // one epoch that agrees
    for (int i = 0; i < 100; ++i) ASSERT_EQ(stationAskStep(q, at(0.50, 0.0, 0.030, false), p), StationAskAnswer::None);   // a float says nothing
    EXPECT_LT(p, A::kAnswerLevel);
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) ASSERT_EQ(stationAskStep(q, at(0.05, 0.0, 0.007, true), p), StationAskAnswer::None);
    EXPECT_EQ(stationAskStep(q, at(0.05, 0.0, 0.007, true), p), StationAskAnswer::Moved);
}

TEST(StationAskAnswer, NotMovedNeedsIntegersHeldAndAClearRun) {
    net::StationAskState q;
    double p = 1.0;
    for (int i = 0; i < 200; ++i) ASSERT_EQ(stationAskStep(q, at(0.005, 0.005, 0.2, false), p), StationAskAnswer::None);
    for (int i = 0; i < A::kHeldEpochs - 1; ++i) ASSERT_EQ(stationAskStep(q, at(0.005, 0.005, 0.007, true), p), StationAskAnswer::None);
    // The last held epoch contradicts: the clear run starts again, the held one goes on.
    ASSERT_EQ(stationAskStep(q, at(0.05, 0.0, 0.007, true), p), StationAskAnswer::None);
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) ASSERT_EQ(stationAskStep(q, at(0.005, 0.0, 0.007, true), p), StationAskAnswer::None);
    EXPECT_EQ(stationAskStep(q, at(0.005, 0.0, 0.007, true), p), StationAskAnswer::NotMoved);
    // A receiver that would not have seen a move of 5 cm never says it: 3.72 stated sigmas over the bound.
    net::StationAskState blind;
    for (int i = 0; i < 200; ++i) ASSERT_EQ(stationAskStep(blind, at(0.0, 0.0, 0.0136, true), p), StationAskAnswer::None);
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) ASSERT_EQ(stationAskStep(blind, at(0.0, 0.0, 0.0134, true), p), StationAskAnswer::None);
    EXPECT_EQ(stationAskStep(blind, at(0.0, 0.0, 0.0134, true), p), StationAskAnswer::NotMoved);
}

TEST(StationAskAnswer, TheVarianceFactorWidensAndNeverNarrows) {
    double p_small = 1.0, p_one = 1.0, p_large = 1.0;
    net::StationAskState a, b, c, d;
    stationAskStep(a, at(0.02, 0.0, 0.007, true, 0.05), p_small);
    stationAskStep(b, at(0.02, 0.0, 0.007, true, 1.0), p_one);
    stationAskStep(c, at(0.02, 0.0, 0.007, true, 4.0), p_large);
    EXPECT_EQ(p_small, p_one);
    EXPECT_NEAR(std::log(p_large), 0.25 * std::log(p_one), 1e-12);
    double p = 0.0;
    stationAskStep(d, at(1.0, 0.0, 0.0, true), p);   // no stated sigma: it says nothing
    EXPECT_EQ(p, 1.0);
    EXPECT_EQ(d.moved_run, 0);
}

TEST(StationAskRun, TheCountAsksAndRuleKTakesNobodyOut) {
    AskRun r("asks");
    r.run(7 * 20, 6);   // seven windows: the seventh is read at the epoch after it
    EXPECT_FALSE(r.rec().ask.open());
    r.step(6);
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_LE(r.rec().ask.p_ask, A::kAskLevel);
    EXPECT_EQ(r.rec().state, S::In);
    EXPECT_EQ(r.n().opened, 1);
    EXPECT_EQ(r.n().read, 12);
    r.run(3 * 20, 6);
    EXPECT_EQ(r.rec().state, S::In);
    EXPECT_EQ(r.rec().out_edges, 0);
    EXPECT_GE(r.n().repeated, 2);
    EXPECT_GE(r.n().k_not_acting, 1);
    EXPECT_EQ(r.n().opened, 1);
    // Station 4 has no refused link: never asked.
    EXPECT_FALSE(r.rec(4).ask.open());
}

TEST(StationAskRun, OffRuleKActsAndNothingIsTallied) {
    AskRun r("off_acts", [](nlohmann::json& j) { armAsk(j); j["network"]["station_verdict_ask"] = "off"; });
    r.run(7 * 20 + 1, 6);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_TRUE(r.fx->ctx().carry.station_ask.window.empty());
    EXPECT_EQ(r.n().windows, 0);
}

TEST(StationAskRun, WithinTheWaitOnlyALessProbableCountAsksAgain) {
    AskRun r("again");
    r.run(7 * 20 + 1, 4);
    ASSERT_TRUE(r.rec().ask.open());
    const double p_ask = r.rec().ask.p_ask;
    // Answered "not moved": the question closed, two hours to wait.
    r.rec().ask = net::StationAskState{};
    r.rec().ask.p_ask = p_ask;
    r.rec().ask.asked = 1;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    r.run(2 * 20, 4);   // the same count: no question
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_GE(r.n().repeated, 1);
    r.run(2 * 20, 8);   // a worse one asks at once
    EXPECT_TRUE(r.rec().ask.open());
    EXPECT_LT(r.rec().ask.p_ask, p_ask);
    EXPECT_EQ(r.n().asked_again, 1);
    EXPECT_EQ(r.rec().ask.asked, 2);
}

TEST(StationAskRun, NoAnswerInThreeHoursTakesItOut) {
    AskRun r("no_answer");
    r.run(7 * 20 + 1, 6);
    ASSERT_TRUE(r.rec().ask.open());
    r.run(359, 0);   // no observations reach a receiver: it has no solution
    EXPECT_EQ(r.rec().state, S::In);
    r.step(0);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_EQ(r.n().no_answer, 1);
    EXPECT_EQ(r.rec().out_edges, 1);
}

TEST(StationAskRun, OneActorAtATime) {
    AskRun out("overtaken");
    out.run(7 * 20 + 1, 6);
    ASSERT_TRUE(out.rec().ask.open());
    out.rec().state = S::Out;   // another rule's out edge
    out.step(0);
    EXPECT_FALSE(out.rec().ask.open());
    EXPECT_EQ(out.n().overtaken, 1);

    AskRun opened("opened");
    opened.run(7 * 20 + 1, 6);
    ASSERT_TRUE(opened.rec().ask.open());
    net::StationPositionCarry& pc = net::put(opened.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s = 2444.0 * 604800.0 + 261060.0;   // the earthquake response opened it
    opened.step(6);
    EXPECT_FALSE(opened.rec().ask.open());
    EXPECT_EQ(opened.n().ended_opening, 1);
    opened.run(20, 6);   // and none is opened while the opening stands
    EXPECT_FALSE(opened.rec().ask.open());
    EXPECT_GE(opened.n().not_asked_shield, 1);

    AskRun gap("gap");
    gap.run(7 * 20 + 1, 6);
    ASSERT_TRUE(gap.rec().ask.open());
    gap.epoch += 60;   // the whole network stops for half an hour
    gap.step(0);
    EXPECT_FALSE(gap.rec().ask.open());
    EXPECT_EQ(gap.n().ended_gap, 1);
    EXPECT_EQ(gap.rec().state, S::In);
}

TEST(StationAskRun, AtTheQuestionTheIntegersOfTheTroubleAreGivenUp) {
    AskRun r("give_up");
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    r.run(7 * 20, 0);   // seven ordinary windows
    r.step(6);
    const double ordinary = r.rec().ask.ordinary_s;
    ASSERT_GT(ordinary, 0.0);
    const auto hold = [&](int station, const char* sat, double decided_s) {
        RingFixLink& L = rf.links[{station, sat, "L1C", "L2W"}];
        L.held = true;
        L.decided_s = decided_s;
    };
    hold(3, "G05", ordinary - 600.0);
    hold(3, "G07", ordinary + 60.0);
    hold(4, "G07", ordinary + 60.0);   // another station's stays
    r.run(20, 6);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_TRUE(rf.links.at({3, "G05", "L1C", "L2W"}).held);
    EXPECT_FALSE(rf.links.at({3, "G07", "L1C", "L2W"}).held);
    EXPECT_TRUE(rf.links.at({4, "G07", "L1C", "L2W"}).held);
    EXPECT_EQ(r.n().given_up, 1);
}

TEST(StationAskFirstLink, TheCommonShiftOfOneConstellation) {
    using Row = StationAskTally::Row;
    const auto rows = [](const std::vector<double>& gps, int e_held, int e_refused) {
        std::vector<Row> out;
        for (std::size_t k = 0; k < gps.size(); ++k) out.push_back({3, "G" + std::to_string(10 + k), true, false, gps[k], 0.08});
        for (int k = 0; k < e_held; ++k) out.push_back({3, "E" + std::to_string(10 + k), false, true, 0.0, 0.001});
        for (int k = 0; k < e_refused; ++k) out.push_back({3, "E" + std::to_string(20 + k), true, false, 0.3, 0.08});
        return out;
    };
    const StationAskShift s = stationAskCommonShift(rows({0.25, 0.32, 0.30, 0.27}, 3, 0));
    EXPECT_EQ(s.system, 'G');
    EXPECT_EQ(s.links, 4);
    EXPECT_NEAR(s.shift, 0.285, 1e-12);
    const StationAskShift half = stationAskCommonShift(rows({0.48, -0.49, 0.47, -0.47}, 3, 0));   // over the half cycle
    EXPECT_EQ(half.system, 'G');
    EXPECT_NEAR(std::abs(half.shift), 0.4975, 1e-12);
    EXPECT_EQ(stationAskCommonShift(rows({0.30, 0.31, -0.25, -0.24}, 3, 0)).system, 0);   // two groups
    EXPECT_EQ(stationAskCommonShift(rows({0.02, -0.03, 0.01, 0.04}, 3, 0)).system, 0);     // no shift
    EXPECT_EQ(stationAskCommonShift(rows({0.25, 0.32, 0.30}, 3, 1)).system, 0);            // the other constellation refused too
    EXPECT_EQ(stationAskCommonShift(rows({0.25, 0.32, 0.30}, 1, 0)).system, 0);            // it holds too little
    EXPECT_EQ(stationAskCommonShift(rows({0.25, 0.32}, 3, 0)).system, 0);                  // two links
    std::vector<Row> one = rows({0.25, 0.32, 0.30, 0.27}, 3, 0);                           // one of them refused
    for (std::size_t k = 1; k < 4; ++k) one[k].refused = false;
    EXPECT_EQ(stationAskCommonShift(one).system, 0);
    one[1].refused = true;
    EXPECT_EQ(stationAskCommonShift(one).system, 'G');
}

// The bar on new integers and datum roles begins with the question.  While that stands it ends at the first window without a
// refused link; after "not moved" at the first with an ordinary count.
TEST(StationAskBar, EndsAtAWindowWithoutARefusalWhileTheQuestionStands) {
    AskRun r("bar_quiet");
    r.run(7 * 20 + 1, 4);
    ASSERT_TRUE(r.rec().ask.open());
    EXPECT_TRUE(r.rec().ask.barred());
    r.run(20, 4);
    EXPECT_TRUE(r.rec().ask.barred());   // refused as before
    r.run(19, 0);
    EXPECT_TRUE(r.rec().ask.barred());
    r.run(2, 0);                         // the window that is refused nowhere has closed
    EXPECT_FALSE(r.rec().ask.barred());
    EXPECT_TRUE(r.rec().ask.open());     // its receiver goes on
    EXPECT_EQ(r.n().bars_quiet, 1);
    EXPECT_EQ(r.n().bars_other, 0);
}

TEST(StationAskBar, OneRefusedLinkKeepsItWhileTheQuestionStandsAndNotAfter) {
    AskRun r("bar_one", [](nlohmann::json& j) { armAsk(j); });
    // Every station has one refused link of ten, so that one is an ordinary count.
    const auto step = [&r](int refused) {
        for (int s = 0; s < 12; ++s)
            if (s != 3) stationAskTallyLink(r.fx->ctx().carry.station_ask, s, "G30", true);
        r.step(refused);
    };
    for (int i = 0; i < 7 * 20 + 1; ++i) step(8);
    ASSERT_TRUE(r.rec().ask.open());
    ASSERT_TRUE(r.rec().ask.barred());
    for (int i = 0; i < 41; ++i) step(1);
    EXPECT_GT(r.rec().ask.ordinary_s, r.rec().ask.open_s);   // the count is ordinary
    EXPECT_TRUE(r.rec().ask.barred());                       // and the bar stands with the question
    r.rec().ask.open_s = -1.0;                               // answered "not moved"
    r.rec().ask.p_ask = 1e-12;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    for (int i = 0; i < 21; ++i) step(1);
    EXPECT_FALSE(r.rec().ask.barred());
}

TEST(StationAskBar, OutlivesTheAnswerWhileItsLinksAreRefused) {
    AskRun r("bar_answered");
    r.run(7 * 20 + 1, 4);
    ASSERT_TRUE(r.rec().ask.barred());
    const double barred_s = r.rec().ask.barred_s;
    r.rec().ask.open_s = -1.0;   // answered "not moved"
    r.rec().ask.p_ask = 1e-12;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    r.run(60, 4);
    EXPECT_TRUE(r.rec().ask.barred());
    EXPECT_DOUBLE_EQ(r.rec().ask.barred_s, barred_s);
    EXPECT_FALSE(r.rec().ask.open());
    r.run(41, 0);
    EXPECT_FALSE(r.rec().ask.barred());
    EXPECT_EQ(r.n().bars_quiet, 1);
}

TEST(StationAskBar, EndsTwoHoursAfterTheAnswerAndWithAnOpening) {
    AskRun late("bar_limit");
    late.run(7 * 20 + 1, 4);
    late.rec().ask.open_s = -1.0;
    late.rec().ask.p_ask = 1e-12;
    late.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * late.epoch + 90.0;   // the two hours are nearly over
    late.run(2, 4);
    EXPECT_TRUE(late.rec().ask.barred());
    late.run(3, 4);
    EXPECT_FALSE(late.rec().ask.barred());
    EXPECT_EQ(late.n().bars_other, 1);

    AskRun opened("bar_opening");
    opened.run(7 * 20 + 1, 4);
    opened.rec().ask.open_s = -1.0;
    opened.rec().ask.p_ask = 1e-12;
    opened.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * opened.epoch + A::kAgainS;
    net::StationPositionCarry& pc = net::put(opened.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s = 2444.0 * 604800.0 + 261060.0;
    opened.run(1, 4);
    EXPECT_FALSE(opened.rec().ask.barred());
    EXPECT_EQ(opened.n().bars_other, 1);
}

TEST(StationAskFirstLink, TheRestartStandsWhenTheWindowClosesAtTheSameEpoch) {
    AskRun r("first_link_edge");
    r.run(7 * 20 + 1, 0);
    for (int i = 0; i < 18; ++i) r.stepShift(0.30);   // to the first epoch of a window that is refused throughout
    r.rec().ask = net::StationAskState{};
    r.rec().ask.p_ask = 1.0;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    for (int i = 0; i < A::kAnswerEpochs; ++i) r.stepShift(0.30);   // the twentieth closes that window
    EXPECT_EQ(r.n().first_links, 1);
    EXPECT_EQ(r.n().opened, 0);
    EXPECT_EQ(r.rec().ask.restart_system, 'G');
}

TEST(StationAskFirstLink, AnEpochWithoutTheTestEndsItsRunOfEpochs) {
    AskRun r("first_link_gap");
    r.run(7 * 20 + 1, 0);
    r.rec().ask.p_ask = 1e-12;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) r.stepShift(0.30);
    net::StationPositionCarry& pc = net::put(r.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s = 2444.0 * 604800.0 + 261060.0;
    r.stepShift(0.30);
    EXPECT_EQ(r.rec().ask.shift_run, 0);
    pc.opening.reset();
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) r.stepShift(0.30);
    EXPECT_EQ(r.n().first_links, 0);
    r.stepShift(0.30);
    EXPECT_EQ(r.n().first_links, 1);
}

TEST(StationAskFirstLink, NotWhileTheEarthquakeResponseHasTheStationOpen) {
    AskRun r("first_link_opened");
    r.run(7 * 20 + 1, 0);
    r.rec().ask.p_ask = 1e-12;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;   // answered "not moved"
    net::StationPositionCarry& pc = net::put(r.fx->ctx().entities.stations, StationId{3}, &net::StationState::pos);
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s = 2444.0 * 604800.0 + 261060.0;
    for (int i = 0; i < 2 * A::kAnswerEpochs; ++i) r.stepShift(0.30);
    EXPECT_EQ(r.n().first_links, 0);
    pc.opening.reset();
    for (int i = 0; i < A::kAnswerEpochs; ++i) r.stepShift(0.30);
    EXPECT_EQ(r.n().first_links, 1);
}

TEST(StationAskFirstLink, OpenedOnceAfterNotMoved) {
    AskRun r("first_link");
    r.run(7 * 20 + 1, 0);
    for (int i = 0; i < 25; ++i) r.stepShift(0.30);   // no answer yet: nothing is opened
    EXPECT_EQ(r.n().first_links, 0);
    r.rec().ask = net::StationAskState{};   // answered "not moved", by a question that any later count undercuts
    r.rec().ask.p_ask = 1.0;
    r.rec().ask.again_s = 2444.0 * 604800.0 + 261060.0 + 30.0 * r.epoch + A::kAgainS;
    for (int i = 0; i < A::kAnswerEpochs - 1; ++i) r.stepShift(0.30);
    EXPECT_EQ(r.rec().ask.restart_system, 0);
    r.stepShift(0.30);
    EXPECT_EQ(r.rec().ask.restart_system, 'G');
    EXPECT_EQ(r.n().first_links, 1);
    EXPECT_EQ(r.n().opened, 0);     // a window closed in these twenty epochs: the shift explains it, no new question
    EXPECT_EQ(r.n().repeated, 1);   // and its count was one that asks
    r.rec().ask.restart_system = 0;   // PASS A took it
    r.rec().ask.p_ask = 1e-12;
    for (int i = 0; i < 40; ++i) r.stepShift(0.30);
    EXPECT_EQ(r.n().first_links, 1);   // once an answer
}

TEST(StationAskRingFix, AnAskedStationGetsNoNewInteger) {
    const RingFixLinkId id{3, "G05", "L1C", "L2W"};
    const auto observe = [&](double frac, bool asked) {
        RingFixDecideObs o;
        o.id = id;
        o.lambda1 = 0.19029367279836487;
        o.lambda2 = 0.24421021342456825;
        o.have_float = true;
        o.f1 = 11.0 + frac;
        o.f2 = 7.0 + frac * (o.lambda2 / o.lambda1);
        o.q11 = 1e-5;
        o.q12 = 0.9e-5;
        o.q22 = 1e-5;
        o.ring = 2;
        o.candidate = true;
        o.root = "S30000SIM";
        o.carry_ok = true;
        o.relevel1_s = o.relevel2_s = 1000.0;
        o.asked = asked;
        return o;
    };
    const double now = 100000.0;
    const auto refusal = [&](double frac, bool asked) {
        NetworkRingFix rf;
        RingFixLink& L = rf.links[id];
        L.chord_since_s = now - 2.0 * kRingFixWindowDefaultS;
        L.last_chord_s = now - 30.0;
        const auto ev = ringFixDecideStep(rf, {observe(frac, asked)}, now);
        return ev.empty() ? RingFixRefuse::NotCandidate : ev[0].refuse;
    };
    EXPECT_EQ(refusal(0.02, true), RingFixRefuse::Asked);
    EXPECT_NE(refusal(0.02, false), RingFixRefuse::Asked);
    EXPECT_STREQ(ringFixRefuseName(RingFixRefuse::Asked), "asked");
}
