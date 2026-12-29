/**
 * @file test_network_station_bar.cpp
 * @brief The bar on new integers at a station under a question, by constellation (network/qc/StationBar.hpp,
 *        network.station_verdict_question "closing", "quiet", "near").
 *
 * Covered:
 *   - the keys: the three values and the datum roles; refused without the ring fix's certain order; "proof" bars nobody;
 *   - whom: the constellations whose own count is not ordinary; another one asking widens it to the whole station and gives
 *     back what that one decided; the giving back at the question is by constellation;
 *   - the end: "closing" ignores a window without a refused link, "quiet" and "near" end there, not without evidence and
 *     not in the window the bar began in; the bar begins again at the next window that asks, with "near" not while the
 *     receiver excludes a far place; a proof settled elsewhere bars the whole station and no window ends that;
 *   - the receiver's word: offset and three stated sigmas together under 20 cm, nothing without a sigma;
 *   - after it: the easing keeps the datum roles given up to the first ordinary window with evidence;
 *   - a return: the whole station, to the first ordinary window with evidence, two hours at the latest; dropped at an out
 *     edge;
 *   - the ring fix: a barred constellation's link is refused, another's not; after the bar one new integer an epoch at the
 *     station, the most certain first, and the persistence count of those that wait is kept;
 *   - the saved state carries the bar.
 *
 * Suite names StationBarKey, StationBarWhom, StationBarEnds, StationBarNear, StationBarReturn, StationBarRingFix and
 * StationBarState are owned solely by this file.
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
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
constexpr double kStart = 2444.0 * 604800.0 + 261060.0;

bool loadWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_bar_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// Twelve stations with eight GPS and eight Galileo links each, stepped one 30 s epoch at a time.
struct BarRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int epoch = 0;

    explicit BarRun(const std::string& form, const std::string& tag) {
        if (!loadWith([&](nlohmann::json& j) { j["network"]["station_verdict_question"] = form; }, cfg, tag))
            throw std::runtime_error("the bar's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 12; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "ST" + std::to_string(10 + i);
        }
    }
    double now() const { return kStart + 30.0 * epoch; }
    /// One epoch: station 3 has @p gps and @p gal refused links; its others are floats that come to the fraction test or,
    /// with @p waiting, do not.  The other stations hold theirs.
    void step(int gps, int gal, bool waiting = false) {
        StationVerdictCounters& c = fx->ctx().counters;
        StationAskTally& tally = fx->ctx().carry.station_ask;
        for (int s = 0; s < 12; ++s)
            for (const char sys : {'G', 'E'})
                for (int k = 0; k < 8; ++k) {
                    const bool f = s == 3 && k < (sys == 'G' ? gps : gal);
                    stationVerdictTallyLink(c, s, f, s != 3);
                    const double frac = waiting ? std::numeric_limits<double>::quiet_NaN() : 0.05;
                    stationAskTallyLink(tally, s, std::string(1, sys) + std::to_string(10 + k), f, s != 3, f ? 0.4 : frac, 0.05);
                }
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = 261060.0 + 30.0 * epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = now();
        networkStationVerdict(fx->run(), ep);
        networkStationAsk(fx->run(), ep);
        networkStationQuestion(fx->run(), ep);
        ++epoch;
    }
    void run(int epochs, int gps, int gal, bool waiting = false) {
        for (int i = 0; i < epochs; ++i) step(gps, gal, waiting);
    }
    /// Seven windows and the epoch that closes the last: the question stands.
    void ask(int gps, int gal) { run(7 * 20 + 1, gps, gal); }
    net::StationVerdictRecord& rec(int s = 3) {
        return net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
    net::StationAskState& q() { return rec().ask; }
    StationQuestionCounters& n() { return fx->ctx().counters.question; }
    RingFixLink& hold(const std::string& sat, double decided_s) {
        if (!fx->ctx().carry.ring_fix) fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        RingFixLink& L = fx->ctx().carry.ring_fix->links[{3, sat, "L1C", sat.front() == 'G' ? "L2W" : "L5Q"}];
        L.held = true;
        L.decided_s = decided_s;
        return L;
    }
};

StationUserEpoch at(double east, double north, double sigma) {
    StationUserEpoch e;
    e.offset_enu = {east, north, 0.0};
    e.sigma_enu = {sigma, 0.5 * sigma, 2.0 * sigma};
    return e;
}

}  // namespace

TEST(StationBarKey, ThreeValuesNeedTheCertainOrderAndTheRolesAreGivenUp) {
    GnssConfig cfg;
    for (const auto& [name, form] : {std::pair{"closing", StationQuestionForm::Closing}, std::pair{"quiet", StationQuestionForm::Quiet},
                                     std::pair{"near", StationQuestionForm::Near}}) {
        const auto arm = [&, value = std::string(name)](nlohmann::json& j) { j["network"]["station_verdict_question"] = value; };
        GnssConfig on, ring;
        ASSERT_TRUE(loadWith(arm, on, name)) << name;
        NetworkTestRun fx(on);
        EXPECT_EQ(fx.ctx().knobs.station_question, form);
        EXPECT_TRUE(fx.ctx().knobs.question_roles);
        EXPECT_TRUE(stationQuestionBars(form));
        EXPECT_STREQ(stationQuestionFormName(form), name);
        EXPECT_FALSE(loadWith([&](nlohmann::json& j) { arm(j); j["network"]["ring_fix"]["order"] = "ring"; }, ring, "ring")) << name;
    }
    ASSERT_TRUE(loadWith([](nlohmann::json& j) {
        j["network"]["station_verdict_question"] = "quiet";
        j["network"]["station_verdict_question_roles"] = false;
    }, cfg, "roles"));
    EXPECT_FALSE(NetworkTestRun(cfg).ctx().knobs.question_roles);
    EXPECT_FALSE(stationQuestionBars(StationQuestionForm::Proof));
}

TEST(StationBarWhom, TheConstellationThatAsksAndTheWholeStationWhenAnotherDoes) {
    BarRun r("closing", "whom");
    r.run(7 * 20, 0, 0);
    r.step(5, 0);
    const double ordinary = r.q().ordinary_s;
    r.hold("G30", ordinary - 600.0);
    r.hold("G31", ordinary + 60.0);
    r.hold("E31", ordinary + 60.0);
    r.run(20, 5, 0);
    auto& links = r.fx->ctx().carry.ring_fix->links;
    ASSERT_TRUE(r.q().open());
    EXPECT_EQ(r.q().bar_of, "G");
    EXPECT_TRUE(r.q().barredFor('G'));
    EXPECT_TRUE(r.q().rolesBarredFor('G'));
    EXPECT_FALSE(r.q().barredFor('E'));
    EXPECT_FALSE(r.q().rolesBarredFor('E'));
    EXPECT_TRUE(links.at({3, "G30", "L1C", "L2W"}).held);    // older than the last ordinary window
    EXPECT_FALSE(links.at({3, "G31", "L1C", "L2W"}).held);
    EXPECT_TRUE(links.at({3, "E31", "L1C", "L5Q"}).held);    // the other constellation's
    EXPECT_EQ(r.n().bars, 1);

    r.run(20, 5, 5);   // now Galileo asks as well
    EXPECT_TRUE(r.q().bar_of.empty());
    EXPECT_TRUE(r.q().barredFor('E'));
    EXPECT_FALSE(links.at({3, "E31", "L1C", "L5Q"}).held);
    EXPECT_EQ(r.n().bars_widened, 1);
    EXPECT_EQ(r.n().bars, 1);
    EXPECT_EQ(r.n().bar_given_up, 1);
    EXPECT_EQ(r.rec().state, S::In);
}

TEST(StationBarWhom, TheOnesWhoseOwnCountIsNotOrdinaryAndNobodyWithProof) {
    std::vector<StationAskLinks> others;
    for (int i = 0; i < 12; ++i) others.push_back({{'E', {8, i == 0 ? 1 : 0}}, {'G', {8, i == 1 ? 1 : 0}}});
    EXPECT_EQ(stationAskSystems({{'E', {8, 0}}, {'G', {8, 4}}}, others), "G");
    EXPECT_EQ(stationAskSystems({{'E', {8, 4}}, {'G', {8, 4}}}, others), "EG");
    EXPECT_EQ(stationAskSystems({{'E', {8, 0}}, {'G', {8, 0}}}, others), "E");   // none: the least probable, the first of equals
    EXPECT_EQ(stationAskSystems({}, others), "");
    BarRun r("proof", "nobody");
    r.ask(5, 5);
    ASSERT_TRUE(r.q().open());
    EXPECT_FALSE(r.q().barred());
    EXPECT_EQ(r.n().bars, 0);
}

TEST(StationBarEnds, AWindowWithoutARefusalEndsItWithEvidenceAlone) {
    BarRun closing("closing", "end_closing");
    closing.ask(5, 0);
    ASSERT_TRUE(closing.q().barred());
    closing.run(3 * 20, 0, 0);
    EXPECT_TRUE(closing.q().barred());   // the closing alone ends it

    BarRun quiet("quiet", "end_quiet");
    quiet.ask(5, 0);
    ASSERT_TRUE(quiet.q().barred());
    quiet.run(19, 0, 0, true);
    EXPECT_TRUE(quiet.q().barred());
    quiet.run(21, 0, 0, true);           // two windows closed: nothing refused, and nothing came to the test
    EXPECT_TRUE(quiet.q().barred());
    quiet.run(20, 0, 1);                 // a refusal of the other constellation does not hold it, and asks nothing
    EXPECT_FALSE(quiet.q().barred());
    EXPECT_EQ(quiet.n().ended_quiet, 1);
    EXPECT_EQ(quiet.n().bars_widened, 0);

    BarRun again("quiet", "end_again");
    again.ask(5, 0);
    again.run(20, 0, 0);
    EXPECT_FALSE(again.q().barred());
    EXPECT_TRUE(again.q().open());       // its proof goes on
    EXPECT_TRUE(again.q().easing());
    EXPECT_TRUE(again.q().rolesBarredFor('G'));
    EXPECT_FALSE(again.q().barredFor('G'));
    EXPECT_EQ(again.n().ended_quiet, 1);
    again.run(20, 0, 0);                 // an ordinary window with evidence: the easing ends
    EXPECT_FALSE(again.q().easing());
    EXPECT_FALSE(again.q().rolesBarredFor('G'));
    EXPECT_EQ(again.n().eased, 1);
    again.run(20, 5, 0);                 // the trouble comes back while the question stands
    EXPECT_TRUE(again.q().barredFor('G'));
    EXPECT_EQ(again.n().bars, 2);
    EXPECT_EQ(again.fx->ctx().counters.ask.opened, 1);
}

TEST(StationBarEnds, AProofSettledElsewhereBarsTheWholeStationToTheClosing) {
    BarRun r("near", "elsewhere");
    r.ask(5, 0);
    ASSERT_EQ(r.q().bar_of, "G");
    SyncedEpoch se;
    se.time.week = 2444;
    se.time.tow = 261060.0 + 30.0 * r.epoch;
    NetworkEpoch ep(se);
    stationBarBegin(r.fx->run(), ep, 3, {}, "elsewhere");
    EXPECT_TRUE(r.q().bar_of.empty());
    EXPECT_EQ(r.q().bar_by, StationBarBy::Elsewhere);
    r.run(3 * 20, 0, 0);
    EXPECT_TRUE(r.q().barred());
    stationBarEnd(r.fx->run(), se.time, 3, r.q(), "closing", true);
    EXPECT_FALSE(r.q().barred());
    EXPECT_TRUE(r.q().easing());
    EXPECT_EQ(r.q().bar_by, StationBarBy::Question);
    EXPECT_EQ(r.n().ended_closing, 1);
}

TEST(StationBarNear, OffsetAndThreeSigmasUnderTwentyCentimeters) {
    EXPECT_TRUE(stationBarNear(at(0.03, 0.04, 0.0499)));    // 5 cm off and 14.97 cm
    EXPECT_FALSE(stationBarNear(at(0.03, 0.04, 0.0501)));
    EXPECT_FALSE(stationBarNear(at(0.20, 0.0, 0.001)));
    EXPECT_FALSE(stationBarNear(at(0.0, 0.0, 0.0)));        // no stated sigma, no word
    StationUserEpoch e = at(0.0, 0.0, 0.01);
    e.sigma_enu.x() = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(stationBarNear(e));
    // While the receiver excludes a far place the trouble does not bar again; when it no longer does, it bars.
    BarRun r("near", "near_again");
    r.ask(5, 0);
    stationBarEnd(r.fx->run(), GnssTime{}, 3, r.q(), "near", true);
    auto u = std::make_unique<StationUser>();
    u->start_s = r.now();
    u->near = true;
    r.fx->setup().station_users.asked[3] = std::move(u);
    r.run(20, 5, 0);
    EXPECT_FALSE(r.q().barred());
    r.fx->setup().station_users.asked.at(3)->near = false;
    r.run(20, 5, 0);
    EXPECT_TRUE(r.q().barred());
}

TEST(StationBarReturn, ToTheFirstOrdinaryWindowWithEvidenceOrTwoHours) {
    BarRun r("quiet", "back");
    r.run(20, 0, 0);
    GnssTime t;
    t.week = 2444;
    t.tow = 261060.0 + 30.0 * r.epoch;
    stationBarOfReturn(r.fx->run(), t, 3, r.rec());
    EXPECT_TRUE(r.q().barredFor('G') && r.q().barredFor('E'));
    EXPECT_EQ(r.n().bars_return, 1);
    r.run(41, 0, 0, true);               // its links wait: no window of theirs says anything
    EXPECT_TRUE(r.q().barred());
    r.run(20, 0, 0);
    EXPECT_FALSE(r.q().barred());
    EXPECT_TRUE(r.q().easing());
    EXPECT_EQ(r.n().ended_ordinary, 1);

    BarRun late("quiet", "back_late");
    late.run(20, 0, 0);
    t.tow = 261060.0 + 30.0 * late.epoch;
    stationBarOfReturn(late.fx->run(), t, 3, late.rec());
    late.run(240, 0, 0, true);
    EXPECT_TRUE(late.q().barred());
    late.run(1, 0, 0, true);
    EXPECT_FALSE(late.q().barred());
    EXPECT_EQ(late.n().ended_limit, 1);

    BarRun out("quiet", "back_out");
    out.run(20, 0, 0);
    t.tow = 261060.0 + 30.0 * out.epoch;
    stationBarOfReturn(out.fx->run(), t, 3, out.rec());
    out.rec().state = S::Out;
    out.step(0, 0);
    EXPECT_FALSE(out.q().barred() || out.q().easing());
    EXPECT_EQ(out.n().ended_other, 1);

    BarRun taken("closing", "back_asked");   // asked while that bar stands: the question's own end counts
    taken.run(7 * 20, 0, 0);
    t.tow = 261060.0 + 30.0 * taken.epoch;
    stationBarOfReturn(taken.fx->run(), t, 3, taken.rec());
    taken.run(21, 5, 0);
    ASSERT_TRUE(taken.q().open());
    EXPECT_TRUE(taken.q().bar_of.empty());
    EXPECT_EQ(taken.q().bar_by, StationBarBy::Question);
    taken.run(3 * 20, 0, 0);
    EXPECT_TRUE(taken.q().barred());

    BarRun none("proof", "back_none");   // a form without a bar: nothing
    stationBarOfReturn(none.fx->run(), t, 3, none.rec());
    EXPECT_FALSE(none.q().barred());
}

TEST(StationBarRingFix, OneNewIntegerAnEpochTheMostCertainFirst) {
    const double now = 100000.0;
    const auto observe = [&](int station, const std::string& sat, double frac, bool one) {
        RingFixDecideObs o;
        o.id = {station, sat, "L1C", "L2W"};
        o.lambda1 = 0.19029367279836487;
        o.lambda2 = 0.24421021342456825;
        o.have_float = true;
        o.f1 = 11.0 + frac;
        o.f2 = 7.0 + frac;   // the same on both bands: the ionosphere-free integer's own distance
        o.q11 = 1e-5;
        o.q12 = 0.9e-5;
        o.q22 = 1e-5;
        o.ring = 2;
        o.candidate = true;
        o.root = "S30000SIM";
        o.carry_ok = true;
        o.relevel1_s = o.relevel2_s = 1000.0;
        o.one_an_epoch = one;
        return o;
    };
    // Three links of a station whose bar has ended and two of another station, all with their count one epoch short.
    const std::vector<RingFixDecideObs> links = {observe(3, "G05", 0.03, true), observe(3, "G07", 0.01, true),
                                                 observe(3, "G09", 0.02, true), observe(4, "G05", 0.03, false),
                                                 observe(4, "G07", 0.01, false)};
    NetworkRingFix rf;
    rf.order = RingFixOrder::Certain;
    rf.max_decisions_per_epoch = 0;
    for (const RingFixDecideObs& o : links) {
        RingFixLink& L = rf.links[o.id];
        L.chord_since_s = now - 2.0 * kRingFixWindowDefaultS;
        L.last_chord_s = now - 30.0;
        L.streak = rf.persist_epochs - 1;
        L.streak_n1 = 11;
        L.streak_n2 = 7;
    }
    const auto held = [&](int station, const char* sat) { return rf.links.at({station, sat, "L1C", "L2W"}).held; };
    ringFixDecideStep(rf, links, now);
    EXPECT_TRUE(held(3, "G07"));
    EXPECT_FALSE(held(3, "G05") || held(3, "G09"));
    EXPECT_TRUE(held(4, "G05") && held(4, "G07"));
    EXPECT_EQ(rf.counters.refused_one_an_epoch, 2);
    EXPECT_GE(rf.links.at({3, "G09", "L1C", "L2W"}).streak, rf.persist_epochs);   // its count is kept
    ringFixDecideStep(rf, links, now + 30.0);
    EXPECT_TRUE(held(3, "G09"));
    EXPECT_FALSE(held(3, "G05"));
    ringFixDecideStep(rf, links, now + 60.0);
    EXPECT_TRUE(held(3, "G05"));
}

TEST(StationBarState, ARestartDoesNotForgetTheBar) {
    BarRun w("quiet", "state");
    w.ask(5, 0);
    ASSERT_EQ(w.q().bar_of, "G");
    stationBarOfReturn(w.fx->run(), GnssTime{}, 5, w.rec(5));
    w.rec(6).ask.easing_s = kStart + 1.0 / 3.0;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(w.fx->run(), n);
    BarRun r("quiet", "state_leg");
    r.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(r.fx->run());
    EXPECT_EQ(r.fx->ctx().counters.station_memory_refused_malformed, 0);
    EXPECT_EQ(r.q().barred_s, w.q().barred_s);
    EXPECT_EQ(r.q().bar_of, "G");
    EXPECT_EQ(r.q().bar_by, StationBarBy::Question);
    EXPECT_TRUE(r.q().open());
    EXPECT_TRUE(r.rec(5).ask.bar_of.empty());
    EXPECT_EQ(r.rec(5).ask.bar_by, StationBarBy::Return);
    EXPECT_EQ(r.rec(6).ask.easing_s, kStart + 1.0 / 3.0);
}
