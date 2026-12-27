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
