/**
 * @file test_network_station_second_proof.cpp
 * @brief No station is adopted at a new place on one proof alone (network/qc/StationSecondProof.hpp, part of
 *        network.station_verdict_question).
 *
 * Covered:
 *   - agree: across and up within five of the two proofs' stated sigmas together; larger sigmas allow more; past either bar not;
 *   - the first proof away from the held place moves nobody: written down, a new receiver begins;
 *   - a second one at the same place adopts; at a third place it is written down in its turn and one more begins, whose word is
 *     read against the later of the two; at the held place what was written down is dropped;
 *   - a proof of an earlier removal is not agreed with;
 *   - the new receiver has a whole settle limit of its own, with the way back and without, and the question's one extension;
 *   - a question's own settled proof takes its station out with the proof written down, and begins no receiver where the out edge is final;
 *   - a word counts only while the estimate stands: read against the last half hour's closes with integers held, in the sigma stated then;
 *     a drift withholds a new place and ends the receiver; one that stands is taken; "held" does not wait;
 *   - the saved state: the proof crosses a warm resume to the bit, by station name; a station that is in has none; the receiver made
 *     after the resume is a second one;
 *   - the worst five minutes of codes: in the window's own sigmas, never below 0.
 *
 * Suite names StationSecondProofAgree, StationSecondProofRun, StationSecondProofStill and StationSecondProofState are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationQuestion.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationReturnChecks.hpp"
#include "network/qc/StationSecondProof.hpp"
#include "network/qc/StationVerdict.hpp"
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

#include <cmath>
#include <filesystem>
#include <fstream>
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
const Eigen::Vector3d kHeld(4164188.9032, 4590415.3450, 1506958.7567);
const Eigen::Vector3d kSigma(0.002, 0.0015, 0.010);

void load(GnssConfig& cfg, const std::string& tag, bool way_back, bool on = true, bool place_test = false) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
    j["network"]["station_verdict_question"] = on ? "quiet" : "off";
    if (way_back) j["network"]["station_verdict_retry"] = true;
    if (place_test) j["network"]["station_verdict_place_test"] = true;
    const fs::path p = gnss_test::tempDir() / ("gnss_second_proof_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    if (!ok) throw std::runtime_error("the second proof's posture did not load");
}

/// Four stations, station 2 out; receivers are made without a station's file, so none has an epoch.
struct ProofRun {
    GnssConfig cfg;
    LogManager lm;
    std::unique_ptr<ProductParser> parser;
    std::unique_ptr<NetworkTestRun> fx;
    double at_s = 0.0;   ///< Seconds since the out edge.

    explicit ProofRun(const std::string& tag, bool way_back = true, bool on = true, bool place_test = false) {
        load(cfg, tag, way_back, on, place_test);
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 4; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "ST" + std::to_string(10 + i);
            fx->setup().stations.back().ecef = kHeld;
        }
        parser = std::make_unique<ProductParser>(cfg, lm);
        fx->setup().sync = std::make_unique<MultiRinexSync>(cfg, BaselineConfig{}, lm, *parser);
        rec().state = S::Out;
        rec().out_s = kStart;
    }
    ~ProofRun() {
        fx->setup().station_users.users.clear();
        fx->setup().station_users.asked.clear();
        fx->setup().sync.reset();   // before what it was made of
    }
    GnssTime time() const {
        GnssTime t;
        t.week = 2444;
        t.tow = 261060.0 + at_s;
        return t;
    }
    net::StationVerdictRecord& rec(int s = 2) {
        return net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
    StationQuestionCounters& q() { return fx->ctx().counters.question; }
    std::map<int, std::unique_ptr<StationUser>>& users() { return fx->setup().station_users.users; }
    /// A receiver settled now, @p east and @p up from the held place.
    static std::unique_ptr<StationUser> settled(double east, double up = 0.0) {
        auto u = std::make_unique<StationUser>();
        u->held_arp = kHeld;
        u->start_s = kStart;
        u->proof.settled = true;
        u->proof.epochs = 240;
        u->proof.held_run = 200;
        u->proof.at.offset_enu = {east, 0.0, up};
        u->proof.at.sigma_enu = kSigma;
        u->proof.code_worst = 17.0;
        return u;
    }
    /// The word of a receiver that settles two hours after the last one.
    bool word(double east, double up = 0.0) {
        at_s += 7200.0;
        const std::unique_ptr<StationUser> u = settled(east, up);
        return stationSecondProofAgrees(fx->run(), time(), 2, rec(), *u);
    }
};

StationPlacesApart apart(double east, double up, const Eigen::Vector3d& s1 = kSigma, const Eigen::Vector3d& s2 = kSigma) {
    return stationPlacesAgree(kHeld, s1, kHeld + Coordinates::enuToEcef({east, 0.0, up}, Coordinates::ecefToLlh(kHeld)), s2);
}

}  // namespace

TEST(StationSecondProofAgree, AcrossAndUpInTheTwoProofsOwnSigmas) {
    const double bar = kStationQuestionFarSigmas * std::hypot(0.002, 0.002);   // the larger of east and north, twice
    EXPECT_NEAR(apart(0.0, 0.0).across_bar_m, bar, 1e-12);
    EXPECT_NEAR(apart(0.0, 0.0).up_bar_m, kStationQuestionFarSigmas * std::hypot(0.010, 0.010), 1e-12);
    EXPECT_TRUE(apart(bar - 1e-4, 0.0).agree());
    EXPECT_FALSE(apart(bar + 1e-4, 0.0).agree());
    EXPECT_NEAR(apart(0.012, -0.03).across_m, 0.012, 1e-6);
    EXPECT_NEAR(apart(0.012, -0.03).up_m, 0.03, 1e-6);
    EXPECT_FALSE(apart(0.0, 0.08).agree());                                         // across the same, up not
    EXPECT_TRUE(apart(0.02, 0.0, {0.004, 0.001, 0.01}, {0.001, 0.003, 0.01}).agree());   // proofs that state less allow more
}

TEST(StationSecondProofRun, OneProofMovesNobodyTwoAtOnePlaceDo) {
    ProofRun r("two");
    r.users()[2] = ProofRun::settled(0.12);
    EXPECT_FALSE(r.word(0.12));
    EXPECT_EQ(r.q().second_asked, 1);
    ASSERT_TRUE(r.rec().first_proof.standsFor(r.rec().out_s));
    EXPECT_EQ(r.rec().first_proof.proofs, 1);
    EXPECT_EQ(r.rec().first_proof.code_worst, 17.0);
    EXPECT_NEAR((Eigen::Vector3d(r.rec().first_proof.place_ecef.data()) - kHeld).norm(), 0.12, 1e-6);
    ASSERT_EQ(r.users().count(2), 1u);
    EXPECT_EQ(r.users().at(2)->proof.epochs, 0);                 // a new one, begun now
    EXPECT_EQ(r.users().at(2)->start_s, kStart + r.at_s);
    EXPECT_TRUE(r.users().at(2)->from_question);
    EXPECT_EQ(r.rec().state, S::Out);

    EXPECT_TRUE(r.word(0.126, 0.02));
    EXPECT_EQ(r.q().second_agreed, 1);
    EXPECT_NEAR(r.q().second_minutes, 120.0, 1e-9);
    EXPECT_EQ(r.q().second_asked, 1);
}

TEST(StationSecondProofRun, WithoutItsSigmaItMayAgreeAndNothingElse) {
    ProofRun r("early");
    const auto now = [&r](double east, double sigma, std::uint32_t fail = kStationUserBarSigma, bool closed = true) {
        const std::unique_ptr<StationUser> u = ProofRun::settled(east);
        u->proof.settled = false;
        u->proof.fail = fail;
        u->proof.window_closed = closed;
        StationUserEpoch e = u->proof.at;
        e.sigma_enu = {sigma, sigma, 0.017};
        return stationSecondProofAgreesNow(r.rec(), *u, e);
    };
    EXPECT_FALSE(now(0.05, 0.004));                 // nothing written down: nothing to agree with
    EXPECT_FALSE(r.word(0.05));
    EXPECT_TRUE(now(0.055, 0.004));
    EXPECT_FALSE(now(0.055, 0.004, 0u));            // settled: the other way
    EXPECT_FALSE(now(0.055, 0.004, kStationUserBarSigma | kStationUserBarSteady));
    EXPECT_FALSE(now(0.055, 0.004, kStationUserBarSigma, /*closed=*/false));
    EXPECT_FALSE(now(0.075, 0.004));                // 25 mm apart, 22 mm agree
    const double bar = R::kMovedSigmas * std::hypot(0.002, 0.002);   // across, two proofs like the first
    EXPECT_TRUE(now(0.05 + bar - 1e-4, 0.004));
    EXPECT_FALSE(now(0.05 + bar + 1e-4, 0.004));    // the antenna may be moving still: it goes on to settle
    EXPECT_TRUE(now(0.055, 0.0109));
    EXPECT_FALSE(now(0.055, 0.0111));               // agrees with the held place too: it cannot tell them apart
    EXPECT_FALSE(now(0.019, 0.003));                // under the floor of "moved"
    const StationAdoptedPlace p = stationFirstProofPlace(r.rec().first_proof, kHeld);   // the full proof's place is adopted
    EXPECT_NEAR(p.offset_enu.x(), 0.05, 1e-6);
    EXPECT_NEAR((p.arp - kHeld).norm(), 0.05, 1e-6);
    EXPECT_EQ(p.sigma_enu, kSigma);
}

TEST(StationSecondProofRun, AThirdPlaceIsWrittenDownAndReadAgainst) {
    ProofRun r("third");
    EXPECT_FALSE(r.word(0.12));
    EXPECT_FALSE(r.word(0.05));   // neither there nor at the held place
    EXPECT_EQ(r.q().second_differed, 1);
    EXPECT_EQ(r.q().second_asked, 2);
    EXPECT_EQ(r.rec().first_proof.proofs, 2);
    EXPECT_EQ(r.users().at(2)->start_s, kStart + r.at_s);
    EXPECT_FALSE(r.word(0.12));   // the first of the three no longer counts: no two in a row
    EXPECT_TRUE(r.word(0.121));
    EXPECT_EQ(r.q().second_agreed, 1);
    EXPECT_EQ(r.q().second_differed, 2);
}

TEST(StationSecondProofRun, AtTheHeldPlaceWhatWasWrittenDownIsDropped) {
    ProofRun r("held");
    const std::unique_ptr<StationUser> u = ProofRun::settled(0.004);
    stationSecondProofHeld(r.fx->run(), r.time(), 2, r.rec(), *u);   // nothing written down: nothing said
    EXPECT_EQ(r.q().second_held, 0);
    EXPECT_FALSE(r.word(0.12));
    stationSecondProofHeld(r.fx->run(), r.time(), 2, r.rec(), *u);
    EXPECT_EQ(r.q().second_held, 1);
    EXPECT_FALSE(r.rec().first_proof.standsFor(r.rec().out_s));
}

TEST(StationSecondProofRun, AnotherRemovalBeginsAnew) {
    ProofRun r("removal");
    EXPECT_FALSE(r.word(0.12));
    r.rec().out_s = kStart + r.at_s + 3600.0;
    EXPECT_FALSE(r.word(0.12));
    EXPECT_EQ(r.q().second_agreed, 0);
    EXPECT_EQ(r.q().second_differed, 0);
    EXPECT_EQ(r.rec().first_proof.proofs, 1);
    EXPECT_TRUE(r.word(0.12));
}

TEST(StationSecondProofRun, TheNewReceiverHasAWholeLimitOfItsOwn) {
    for (const bool way_back : {true, false}) {
        ProofRun r(way_back ? "limit_way" : "limit_out", way_back);
        ASSERT_EQ(r.fx->ctx().knobs.station_way_back, way_back);
        r.at_s = R::kSettleLimitS - 7200.0 - 30.0;
        EXPECT_FALSE(r.word(0.12));   // written down one epoch before the first one's limit
        const double begun = kStart + r.at_s;
        EXPECT_FALSE(stationUserSettleLimitReached(r.rec(), begun + R::kSettleLimitS - 30.0, way_back));
        EXPECT_TRUE(stationUserSettleLimitReached(r.rec(), begun + R::kSettleLimitS, way_back));
        EXPECT_FALSE(stationUserSettleLimitReached(r.rec(), begun + R::kSettleLimitS, way_back, R::kSettleLimitS));
    }
}

TEST(StationSecondProofRun, AQuestionsSettledProofTakesItsStationOutAndIsWrittenDown) {
    for (const bool final_out : {false, true}) {
        ProofRun r(final_out ? "asked_final" : "asked");
        r.rec().state = S::In;
        r.rec().out_s = -1.0;
        r.rec().returned_held = final_out;   // named again after a return at its held place: final
        r.rec().ask.open_s = kStart;
        r.at_s = 7200.0;
        r.fx->setup().station_users.asked[2] = ProofRun::settled(0.05);
        const StationUserEpoch e = r.fx->setup().station_users.asked.at(2)->proof.at;
        stationQuestionOut(r.fx->run(), r.time(), 2, r.rec(), e, StationQuestionLeaves::SettledAway);
        EXPECT_EQ(r.rec().state, S::Out);
        EXPECT_FALSE(r.rec().ask.open());
        EXPECT_EQ(r.fx->setup().station_users.asked.count(2), 0u);
        EXPECT_EQ(r.q().settled_out, 1);
        EXPECT_EQ(r.q().far_out, 0);
        ASSERT_TRUE(r.rec().first_proof.standsFor(r.rec().out_s));
        EXPECT_NEAR((Eigen::Vector3d(r.rec().first_proof.place_ecef.data()) - kHeld).norm(), 0.05, 1e-6);
        EXPECT_EQ(r.users().count(2), final_out ? 0u : 1u);
        EXPECT_TRUE(r.word(0.052));          // a retry's receiver, where the edge was final, is a second one too
    }
}

/// A station that is in with an open question; its receiver stands @p east from the held place, for half an hour or just now.
bool standsNear(ProofRun& r, double east, bool half_an_hour, double north = 0.0, double sigma_up = 0.010) {
    r.at_s += 5400.0;
    r.fx->setup().station_users.asked[2] = ProofRun::settled(east);
    r.fx->setup().station_users.asked.at(2)->proof.at.offset_enu.y() = north;
    r.fx->setup().station_users.asked.at(2)->proof.at.sigma_enu.z() = sigma_up;
    StationUser& u = *r.fx->setup().station_users.asked.at(2);
    u.proof.settled = false;
    u.proof.fail = kStationUserBarSigma;
    u.near_epoch = u.proof.epochs - (half_an_hour ? kStationPlaceEveryEpochs : 0);
    SyncedEpoch se;
    se.time = r.time();
    NetworkEpoch ep(se);
    ep.clock.pl_now_s = kStart + r.at_s;
    return stationQuestionNear(r.fx->run(), ep, 2, r.rec());
}

TEST(StationQuestionNear, TwoReceiversAtOnePlaceAdoptItAtAThirdPlaceItStaysWhereItIsHeld) {
    for (const bool agree : {true, false}) {
        ProofRun r(agree ? "near_agree" : "near_differ");
        r.rec().state = S::In;
        r.rec().out_s = -1.0;
        r.rec().ask.open_s = kStart;
        r.rec().ask.barred_s = kStart;
        r.rec().p_window_max = 0.03;
        r.rec().p_over = 1;
        r.rec().k_present = 40;
        EXPECT_FALSE(standsNear(r, 0.026, false));   // not yet for half an hour: nothing is written down
        EXPECT_EQ(r.q().near_asked, 0);
        EXPECT_TRUE(standsNear(r, 0.026, true));
        EXPECT_EQ(r.q().near_asked, 1);
        EXPECT_EQ(r.q().second_asked, 0);
        ASSERT_TRUE(r.rec().first_proof.standsFor(kStart));
        EXPECT_TRUE(r.rec().ask.open() && r.rec().ask.barred());   // one receiver moves nobody
        EXPECT_EQ(r.fx->setup().station_users.asked.count(2), 0u);
        EXPECT_EQ(r.fx->setup().stations[2].ecef, kHeld);
        long long n = 0;   // it crosses a restart with its question
        EXPECT_NE(networkStationMemoryWrite(r.fx->run(), n).find("SF,ST12,"), std::string::npos);

        EXPECT_FALSE(standsNear(r, -0.026, false));   // elsewhere, just now: it goes on
        EXPECT_FALSE(standsNear(r, 0.030, false));    // where the first one stood, just now: one window is no half hour
        EXPECT_TRUE(r.rec().ask.open());
        EXPECT_TRUE(standsNear(r, agree ? 0.030 : -0.026, true));
        EXPECT_EQ(r.q().near_adopted, agree ? 1 : 0);
        EXPECT_EQ(r.q().near_differed, agree ? 0 : 1);
        EXPECT_FALSE(r.rec().ask.open());
        EXPECT_EQ(r.fx->setup().station_users.asked.count(2), 0u);
        EXPECT_FALSE(r.rec().first_proof.standsFor(kStart));
        EXPECT_EQ(r.rec().state, S::In);
        EXPECT_EQ(r.rec().out_edges, 0);
        EXPECT_EQ(r.rec().adoptions, agree ? 1 : 0);
        EXPECT_EQ(r.rec().return_pending, agree);
        EXPECT_NEAR((r.fx->setup().stations[2].ecef - kHeld).norm(), agree ? 0.028 : 0.0, 1e-6);   // the mean of the two
        EXPECT_EQ(r.rec().p_over, agree ? 0 : 1);
        EXPECT_EQ(r.rec().k_present, agree ? 0 : 40);   // not asked again within the hour of its cold entry
        EXPECT_EQ(r.rec().ask.barred(), agree);   // the bar of a return; else its links come back
        EXPECT_EQ(r.rec().ask.again_s > 0.0, !agree);
        EXPECT_EQ(r.rec().ask.unproven, !agree);   // closed without a proof of the held place
    }
}

TEST(StationQuestionNear, AMeanWithinTwoCentimetersIsNoMoveAndTheHeightIsWaitedFor) {
    ProofRun r("near_mean");
    r.rec().state = S::In;
    r.rec().out_s = -1.0;
    r.rec().ask.open_s = kStart;
    EXPECT_TRUE(standsNear(r, 0.0195, true, 0.0065));    // 20.6 mm off, and the other 20.6 on the far side: 13 mm apart they agree
    EXPECT_TRUE(standsNear(r, 0.0195, true, -0.0065));   // their mean stands 19.5 mm off
    EXPECT_EQ(r.q().near_mean_held, 1);
    EXPECT_EQ(r.q().near_adopted + r.q().near_differed, 0);
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_TRUE(r.rec().ask.unproven);
    EXPECT_EQ(r.fx->setup().stations[2].ecef, kHeld);

    ProofRun h("near_height");
    h.rec().state = S::In;
    h.rec().out_s = -1.0;
    h.rec().ask.open_s = kStart;
    EXPECT_TRUE(standsNear(h, 0.030, true, 0.0, 0.016));
    EXPECT_FALSE(standsNear(h, 0.030, true, 0.0, 0.014));   // together 10.5 mm: the second one goes on
    EXPECT_TRUE(h.rec().ask.open());
    EXPECT_TRUE(standsNear(h, 0.030, true, 0.0, 0.012));    // 9.6 mm: as one full proof
    EXPECT_EQ(h.q().near_adopted, 1);
    EXPECT_LE(h.rec().adopted_sigma_enu[2], R::kSigmaUM);
}

/// The limit comes while the second receiver stands: with the first one it is the answer, elsewhere or just now it is none.
TEST(StationQuestionNear, AtTheLimitASecondReceiverThatStandsWithTheFirstIsTheAnswer) {
    // Short: 58 of its 60 epochs, a break of its height's steadiness before them.  TwoWindows and Under: 20 and 19 epochs.  Elsewhere:
    // two windows at a third place, no answer either way.  Wide: its level sigma came over 4 mm, so it does not stand there.
    enum class Second { Stands, JustNow, ThirdPlace, Old, Short, TwoWindows, Under, Elsewhere, Wide };
    for (const Second second : {Second::Stands, Second::JustNow, Second::ThirdPlace, Second::Old, Second::Short, Second::TwoWindows, Second::Under,
                                Second::Elsewhere, Second::Wide}) {
        ProofRun r("near_limit" + std::to_string(static_cast<int>(second)), true, true, /*place_test=*/true);
        r.rec().state = S::In;
        r.rec().out_s = -1.0;
        r.rec().ask.open_s = kStart;
        ASSERT_TRUE(standsNear(r, 0.034, true, 0.0, 0.016));
        ASSERT_FALSE(standsNear(r, second == Second::ThirdPlace ? 0.034 : 0.033, second != Second::JustNow, 0.0, 0.015));   // the height is open
        StationUser& u = *r.fx->setup().station_users.asked.at(2);
        u.proof.at.sigma_enu.head<2>().setConstant(0.0036);
        if (second == Second::ThirdPlace || second == Second::Elsewhere) u.proof.at.offset_enu.x() = -0.034;
        if (second == Second::Short) u.near_epoch = u.proof.epochs - 58;
        if (second == Second::TwoWindows || second == Second::Elsewhere) u.near_epoch = u.proof.epochs - kStationNearAtLimitEpochs;
        if (second == Second::Under) u.near_epoch = u.proof.epochs - kStationNearAtLimitEpochs + 1;
        if (second == Second::Wide) {
            StationUserEpoch e = u.proof.at;
            e.sigma_enu.head<2>().setConstant(0.0041);
            EXPECT_FALSE(stationNearHolds(u, e, /*second=*/true));
        }
        const auto epoch = [&r]() {
            SyncedEpoch se;
            se.time = r.time();
            NetworkEpoch ep(se);
            ep.clock.pl_now_s = kStart + r.at_s;
            networkStationQuestion(r.fx->run(), ep);
        };
        r.at_s = kStationQuestionLimitS - 30.0;
        u.start_s = kStart + r.at_s - 5400.0;
        epoch();
        EXPECT_TRUE(r.rec().ask.open());
        r.at_s = kStationQuestionLimitS;
        u.last_epoch_s = kStart + r.at_s - (second == Second::Old ? kStationQuestionFreshS + 30.0 : 30.0);
        epoch();
        const bool adopted = second == Second::Stands || second == Second::Short || second == Second::TwoWindows;
        EXPECT_FALSE(r.rec().ask.open());
        EXPECT_EQ(r.q().near_adopted, adopted ? 1 : 0);
        EXPECT_EQ(r.rec().adoptions, adopted ? 1 : 0);
        EXPECT_EQ(r.rec().ask.unproven, !adopted);
        EXPECT_EQ(r.q().limit_closed, adopted || second == Second::ThirdPlace ? 0 : 1);
        EXPECT_NEAR((r.fx->setup().stations[2].ecef - kHeld).norm(), adopted ? 0.034 : 0.0, 1e-3);
        if (adopted) { EXPECT_GT(r.rec().adopted_sigma_enu[2], R::kSigmaUM); }   // the height as well known as it is
    }
}

/// The question's own epoch, fed: two receivers of the station, each with the same solution epoch by epoch.
TEST(StationQuestionNear, TheQuestionsEpochReachesTheRule) {
    ProofRun r("near_epochs", true, true, /*place_test=*/true);
    r.rec().state = S::In;
    r.rec().out_s = -1.0;
    r.rec().ask.open_s = kStart;
    auto& asked = r.fx->setup().station_users.asked;
    const int needed = R::kWindowEpochs * R::kWindows + 1 + static_cast<int>(kStationPlaceEveryEpochs);
    for (int receiver = 0; receiver < 2; ++receiver) {
        asked[2] = std::make_unique<StationUser>();
        asked.at(2)->held_arp = kHeld;
        asked.at(2)->start_s = kStart + r.at_s;
        for (int i = 0; i < needed; ++i) {
            ASSERT_EQ(asked.count(2), 1u) << "receiver " << receiver << " epoch " << i;
            StationUserEpoch e;
            e.offset_enu = {0.026, 0.0, 0.0};
            e.sigma_enu = {0.002, 0.002, 0.013};   // the height is not settled
            e.held = true;
            e.phase_n = e.code_n = 20;
            e.phase_z2 = e.code_z2 = 2.0;
            SyncedEpoch se;
            se.time = r.time();
            NetworkEpoch ep(se);
            ep.clock.pl_now_s = kStart + r.at_s;
            stationQuestionRead(r.fx->run(), ep, 2, r.rec(), *asked.at(2), e, {});
            r.at_s += 30.0;
        }
        EXPECT_EQ(asked.count(2), 0u);
        EXPECT_EQ(r.q().near_asked, 1);
        EXPECT_EQ(r.q().near_adopted, receiver);
        EXPECT_EQ(r.rec().ask.open(), receiver == 0);
    }
    EXPECT_NEAR((r.fx->setup().stations[2].ecef - kHeld).norm(), 0.026, 1e-6);
}

TEST(StationSecondProofRun, TwoReceiversThatMoveTakeItsStationOutWithNothingWrittenDown) {
    ProofRun r("no_witness");
    r.rec().state = S::In;
    r.rec().out_s = -1.0;
    r.rec().ask.open_s = kStart;
    r.rec().ask.dropped = kStationQuestionReceivers;
    r.at_s = 7200.0;
    r.fx->setup().station_users.asked[2] = ProofRun::settled(0.03);
    const StationUserEpoch e = r.fx->setup().station_users.asked.at(2)->proof.at;
    stationQuestionOut(r.fx->run(), r.time(), 2, r.rec(), e, StationQuestionLeaves::NoWitness);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_EQ(r.q().no_witness_out, 1);
    EXPECT_EQ(r.q().far_out + r.q().settled_out, 0);
    EXPECT_FALSE(r.rec().first_proof.standsFor(r.rec().out_s));   // a moving receiver's place is no proof
    EXPECT_FALSE(r.rec().ask.open());
    EXPECT_EQ(r.rec().ask.dropped, 0);                            // the next question counts its own
    ASSERT_EQ(r.users().count(2), 1u);
    EXPECT_EQ(r.users().at(2)->proof.epochs, 0);
}

namespace {

/// One epoch of a receiver at @p east with integers held or not.
StationUserEpoch at(double east, double sigma, bool held = true) {
    StationUserEpoch e;
    e.offset_enu = {east, 0.0, 0.0};
    e.sigma_enu = {sigma, 0.5 * sigma, 0.006};
    e.held = held;
    e.phase_n = e.code_n = 20;
    e.phase_z2 = e.code_z2 = 2.0;
    return e;
}

}  // namespace

TEST(StationSecondProofStill, TheChangeOverHalfAnHourInTheSigmaStatedThen) {
    StationUserProof p;
    for (int i = 0; i < 40; ++i) stationUserProofStep(p, at(0.5, 0.05, /*held=*/false));   // a float: its closes do not count
    EXPECT_EQ(stationWordMoved(p, at(0.09, 0.002)), 0.0);
    // Day 153, KIT300UZB: 9 mm for half an hour, then to 41 mm within the next, 1.7 mm stated.
    const double mm[] = {8, 8, 9, 9, 9, 9, 12, 15, 21, 26, 30, 34, 37, 39, 41};
    StationUserEpoch e;
    for (const double x : mm)
        for (int i = 0; i < R::kWindowEpochs; ++i) stationUserProofStep(p, e = at(1e-3 * x, 0.0017));
    EXPECT_GT(stationWordMoved(p, e), 8.0);
    EXPECT_TRUE(stationQuestionFar(p, at(0.041, 0.0016)));       // far it says, and does not stand
    // Stood for half an hour: it counts.
    for (int i = 0; i < R::kWindowEpochs * (R::kWindows + 1); ++i) stationUserProofStep(p, at(0.041, 0.0016));
    EXPECT_EQ(stationWordMoved(p, at(0.041, 0.0016)), 0.0);
    stationUserProofStep(p, at(0.041, 0.0016, /*held=*/false));   // integers lost: nothing to read against
    EXPECT_TRUE(p.marks.empty());
}

TEST(StationSecondProofStill, AReceiverThatDriftsIsReadAtEveryCloseOnceItsIntegersStoodForTheHalfHour) {
    StationUserProof p;
    StationUserEpoch e;
    int first = 0;
    for (int i = 0; i < 200 && first == 0; ++i) {   // 1.5 mm in five minutes, 1 mm stated: over five of them after half an hour
        stationUserProofStep(p, e = at(1.5e-4 * i, 0.001));
        if (stationReceiverDrifts(p, e)) first = i + 1;
    }
    EXPECT_EQ(first, R::kIntegerEpochs + 1);         // the first close with the integers held at sixty epochs
    EXPECT_FALSE(stationQuestionFar(p, e));          // 9 mm off: it has no word
    stationUserProofStep(p, e);
    EXPECT_FALSE(stationReceiverDrifts(p, e));       // read at a close only
    StationUserProof q;
    for (int i = 0; i < 200; ++i) {                  // the same drift, stated: no more than it says of itself
        stationUserProofStep(q, e = at(1.5e-4 * i, 0.003));
        EXPECT_FALSE(stationReceiverDrifts(q, e));
    }
}

TEST(StationSecondProofStill, ADriftWithholdsANewPlaceAndHeldDoesNotWait) {
    ProofRun r("still");
    std::vector<std::string> report;
    const GnssTime t = r.time();
    const StationReturnCheckSinks sinks{r.fx->ctx().counters, report, r.fx->run().traces, t, false};
    const auto feed = [&](StationUser& u, double from, double per_window, int windows) {
        StationProofWord w = StationProofWord::Open;   // to the first word that ends the receiver
        for (int k = 0; k < windows; ++k)
            for (int i = 0; i < R::kWindowEpochs && w == StationProofWord::Open; ++i)
                w = stationQuestionProofRead(sinks, "ST12", u, at(from + per_window * k, 0.0005), {}, false);
        return w;
    };
    StationUser u;   // 0.7 mm in five minutes: within the settle test's 5 mm, and far over the 0.5 mm it states
    EXPECT_EQ(feed(u, 0.050, 0.0007, 8), StationProofWord::Moved);
    EXPECT_NE(u.proof.fail & kStationUserBarStill, 0u);
    EXPECT_FALSE(u.proof.settled);
    EXPECT_EQ(report.size(), 1u);
    EXPECT_EQ(r.fx->ctx().counters.rc_word_withheld, 1);
    StationUser stands;   // the next one stands: its word counts
    EXPECT_EQ(feed(stands, 0.0549, 0.0, 8), StationProofWord::Adopt);
    StationUser held;
    EXPECT_EQ(feed(held, 0.000, 0.0007, 8), StationProofWord::Held);
}

TEST(StationSecondProofState, TheProofCrossesAWarmResumeToTheBit) {
    ProofRun w("state");
    w.at_s = 1.0 / 3.0;
    EXPECT_FALSE(w.word(0.12));
    w.rec(1).first_proof = w.rec().first_proof;   // a station that is in: nothing to agree with
    w.rec(1).out_s = w.rec().out_s;
    const net::StationFirstProof a = w.rec().first_proof;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(w.fx->run(), n);
    ASSERT_NE(text.find("SF,ST12,"), std::string::npos) << text;
    EXPECT_EQ(text.find("SF,ST11,"), std::string::npos);

    ProofRun r("state_leg");
    r.rec() = {};
    std::swap(r.fx->setup().stations[2], r.fx->setup().stations[0]);   // another roster order: matched by name
    r.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(r.fx->run());
    EXPECT_EQ(r.fx->ctx().counters.station_memory_refused_malformed, 0);
    const net::StationFirstProof& b = r.rec(0).first_proof;
    ASSERT_TRUE(b.standsFor(r.rec(0).out_s));
    EXPECT_EQ(b.settled_s, a.settled_s);
    EXPECT_EQ(b.place_ecef, a.place_ecef);
    EXPECT_EQ(b.sigma_enu, a.sigma_enu);
    EXPECT_EQ(b.code_worst, a.code_worst);
    EXPECT_EQ(b.proofs, a.proofs);
    EXPECT_FALSE(r.rec(2).first_proof.standsFor(r.rec(2).out_s));

    ProofRun off("state_off", true, /*on=*/false);
    off.rec().first_proof = a;
    EXPECT_EQ(networkStationMemoryWrite(off.fx->run(), n).find("SF,"), std::string::npos);
}

TEST(StationSecondProofState, TheWorstFiveMinutesOfCodes) {
    StationUserProof p;
    StationUserEpoch e;
    e.sigma_enu = kSigma;
    e.held = true;
    e.code_n = 20;
    const auto window = [&](double ratio) {
        e.code_z2 = 20.0 * ratio;
        for (int i = 0; i < R::kWindowEpochs; ++i) stationUserProofStep(p, e);
    };
    window(0.5);
    window(2.0);
    EXPECT_EQ(p.code_worst, 0.0);        // the first window, closed by the second's first epoch: below 1 says nothing
    window(1.1);
    EXPECT_NEAR(p.code_worst, 10.0, 1e-9);   // (2 - 1) sqrt(200 / 2)
    window(1.1);
    EXPECT_NEAR(p.code_worst, 10.0, 1e-9);   // the largest is kept
}
