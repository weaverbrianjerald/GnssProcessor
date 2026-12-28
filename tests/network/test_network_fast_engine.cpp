/**
 * @file test_network_fast_engine.cpp
 * @brief Unit tests of the fast process's own part (network/solve/FastEngine.hpp): its keys, what it notes of its epochs,
 *        and how it matches a hand-over file with them.  The solve on the matched values is in test_network_fast_rows.cpp.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "common/PppObservation.hpp"
#include "network/assembly/LatchCauses.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/FastEngine.hpp"
#include "network/solve/SolveHandOverFile.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceConfigCache.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// The simulator's reference configuration with @p keys written over its network section.
bool load(const nlohmann::json& keys, GnssConfig& out) {
    nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_sim_refound.json");
    j["network"].merge_patch(keys);
    const fs::path p = gnss_test::tempDir() / "fast_engine_config.json";
    { std::ofstream f(p); f << j.dump(); }
    LogManager log;
    return out.loadFromJson(p, log);
}

/// One folder for every case: the shared configuration names it, and each case empties it.
const fs::path& folder() {
    static const fs::path p = gnss_test::tempDir() / "fast_engine_hand_over";
    return p;
}

const GnssConfig& fastConfig() {
    static const GnssConfig cfg = [] {
        GnssConfig c;
        EXPECT_TRUE(load({{"fast_engine", {{"hand_over_dir", folder().generic_string()}, {"age_s", 30.0}, {"max_age_s", 120.0}}}}, c));
        return c;
    }();
    return cfg;
}

const SatId kG05 = *SatId::parse("G05"), kG12 = *SatId::parse("G12");
const SignalId kL1C = *SignalId::fromObsCode(System::GPS, "L1C"), kL2W = *SignalId::fromObsCode(System::GPS, "L2W");

/// Two stations; the slow engine's hand-overs are written as files, the fast process's epochs by hand.
class FastEngineTest : public ::testing::Test {
protected:
    NetworkTestRun fx{fastConfig()};

    void SetUp() override {
        fs::remove_all(folder());
        fs::create_directories(folder());
        fx.setup().stations.resize(2);
        fx.setup().stations[0].name = "ALGO00CAN";
        fx.setup().stations[1].name = "WTZZ00DEU";
        networkFastEngineArm(fx.run());
        ASSERT_TRUE(networkFastEngineOn(fx.run()));
    }

    NetworkFastEngineState& state() { return *fx.ctx().carry.fast_engine; }

    NetworkEpoch& epoch(double tow) {
        NetworkEpoch& ep = fx.newEpoch(GnssTime{2419, tow});
        ep.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(ep.se.time), true, 30.0};
        ep.pass_a.present = {true, true};
        return ep;
    }

    /// A hand-over of the epoch at @p tow: station 1 sees G05, its wind-up counted as @p windup_cyc.
    void slowSolve(double tow, double windup_cyc, double arc_start_tow = -1.0) {
        SolveHandOver h;
        h.valid = h.complete = true;
        h.t_s = TimeUtils::continuousGpsSeconds(GnssTime{2419, tow});
        h.shared_label = {"CLK:G05"};
        h.shared_value = {1.5};
        h.shared_place = {{"CLK:G05", 0}};
        h.local.resize(2);
        h.sights.resize(2);
        h.local[1][rxPhaseBiasRef(System::GPS, kL1C)] = HandOverValue{0.03, 0.0, 0.001};
        HandOverSight s;
        s.arcs = {HandOverArc{kL1C, arc_start_tow >= 0.0 ? at(arc_start_tow) : h.t_s - 600.0, false}};
        s.phase = {kL1C};
        s.windup_cyc = windup_cyc;
        s.windup_s = h.t_s;
        h.sights[1][kG05] = s;
        std::string why;
        ASSERT_TRUE(writeSolveHandOver(folder() / solveHandOverFileName(h.t_s), h, {"ALGO00CAN", "WTZZ00DEU"}, why)) << why;
    }

    /// A file with the name of the hand-over at @p tow that is none.
    void unreadable(double tow) {
        std::ofstream f(folder() / solveHandOverFileName(at(tow)));
        f << "not a hand-over";
    }

    static double at(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{2419, tow}); }

    /// An epoch at which station 1 tracks G05 on the phase signals @p phases, @p dt_s after the one before; L1C breaks when @p slip.
    void note(double tow, const std::vector<std::string>& phases, bool slip = false, double dt_s = 30.0) {
        NetworkEpoch& ep = epoch(tow);
        ep.clock.dt = dt_s;
        PppObservation o;
        o.satellite = "G05";
        for (const std::string& p : phases) o.raw_observed[p] = 1.1e8;
        o.raw_observed["C1C"] = 2.1e7;
        ep.pass_a.modeled = {{}, {}};
        if (!phases.empty()) ep.pass_a.modeled[1] = {o};
        if (slip) {
            const std::pair<int, std::string> key{1, net::ambKey(SatSignalId{kG05, kL1C})};
            ep.events.slip.relevel.free_ambs.insert(key);
            ep.events.slip.relevel.free_cause[key] = latchCauseBit("mw");
        }
        networkFastEngineNote(fx.run(), ep);
    }

    const FastTracked& tracked(const SignalId& signal) { return state().tracked[1].at(SatSignalId{kG05, signal}); }

    FastSolveInUse take(double tow) { return networkFastEngineTake(fx.run(), epoch(tow)); }

    const FastEngineCounters& counters() { return fx.ctx().counters; }

    /// This process's own count of station 1 at the epoch at @p tow.
    void counted(double tow, const std::map<SatId, double>& cycles) {
        FastWindUpCounts w;
        w.t_s = TimeUtils::continuousGpsSeconds(GnssTime{2419, tow});
        w.cycles = {{}, cycles};
        state().windup.push_front(w);
    }
};

}  // namespace

TEST(FastEngineKeys, OffByDefaultAndRefusedWhenTheyMakeNoSense) {
    GnssConfig off, zero, both, narrow, back;
    ASSERT_TRUE(load(nlohmann::json::object(), off));
    EXPECT_TRUE(off.getNetworkConfig().fast_engine.hand_over_dir.empty());
    EXPECT_FALSE(load({{"fast_engine", {{"hand_over_dir", "x"}, {"age_s", 0.0}}}}, zero));
    EXPECT_FALSE(load({{"fast_engine", {{"hand_over_dir", "x"}}}, {"solve_hand_over_dir", "y"}}, both));
    EXPECT_FALSE(load({{"fast_engine", {{"hand_over_dir", "x"}, {"age_s", 60.0}, {"max_age_s", 59.0}}}}, narrow));
    EXPECT_FALSE(load({{"fast_engine", {{"hand_over_dir", "x"}, {"mw_wait_s", -1.0}}}}, back));
    EXPECT_EQ(off.getNetworkConfig().fast_engine.max_age_s, 300.0);
    NetworkTestRun slow(off);
    networkFastEngineArm(slow.run());
    EXPECT_FALSE(networkFastEngineOn(slow.run()));
}

TEST(FastEngine, WholeTurnsAndWhatIsLeft) {
    double part = -1.0;
    EXPECT_EQ(fastWholeTurns(3.25, 1.25, part), 2);
    EXPECT_NEAR(part, 0.0, 1e-12);
    EXPECT_EQ(fastWholeTurns(-0.75, 0.24, part), -1);
    EXPECT_NEAR(part, 0.01, 1e-12);
}

TEST_F(FastEngineTest, ABreakIsKeptWithItsEpochAndTheCountsOnlyAsLongAsTheyAreNeeded) {
    NetworkEpoch& ep = epoch(86400.0);
    ep.events.slip.relevel.free_ambs.insert({1, net::ambKey(SatSignalId{kG05, kL1C})});
    networkFastEngineNote(fx.run(), ep);
    const double t0 = ep.clock.pl_now_s;
    ASSERT_EQ(state().broken[1].size(), 1u);
    EXPECT_EQ(state().broken[1].at(SatSignalId{kG05, kL1C}), t0);
    EXPECT_TRUE(state().broken[0].empty());
    for (int k = 1; k <= 200; ++k) networkFastEngineNote(fx.run(), epoch(86400.0 + k));
    EXPECT_EQ(state().broken[1].at(SatSignalId{kG05, kL1C}), t0);
    EXPECT_EQ(state().windup.size(), 122u);   // back to the oldest solve that may be taken up, this one, and one to spare
    EXPECT_EQ(fx.ctx().counters.fe_breaks, 1);
}

TEST_F(FastEngineTest, TakesTheHandOverOfItsAgeAndMatchesTheTurns) {
    slowSolve(86400.0, 4.30);
    slowSolve(86430.0, 4.40);
    counted(86400.0, {{kG05, 2.30}, {kG12, 0.10}});
    counted(86430.0, {{kG05, 2.40}, {kG12, 0.20}});
    const FastSolveInUse in_use = take(86430.0);
    EXPECT_EQ(in_use.use, FastSolveUse::TakenUp);
    EXPECT_EQ(in_use.t_s, at(86400.0));
    EXPECT_TRUE(in_use.passed_s.empty());
    ASSERT_TRUE(state().held.ok);
    ASSERT_TRUE(state().same.ok);
    EXPECT_EQ(state().held.values.t_s, at(86400.0));
    EXPECT_EQ(state().held.turns[1], (std::map<SatId, int>{{kG05, -2}}));   // G12 is not in the solve
    EXPECT_NEAR(fx.ctx().counters.fe_max_part_turn, 0.0, 1e-9);
    // The receiver phase bias of the solve is there now, once.
    const StationParams& set = fx.setup().stations[1].params;
    EXPECT_GE(findParam(set, rxPhaseBiasRef(System::GPS, kL1C)), 0);
    EXPECT_LT(findParam(fx.setup().stations[0].params, rxPhaseBiasRef(System::GPS, kL1C)), 0);
    networkFastEngineTake(fx.run(), epoch(86430.0));
    EXPECT_EQ(fx.ctx().counters.fe_phase_biases, 1);
}

TEST_F(FastEngineTest, AStretchOfTrackingEndsWithTheFirstMissingEpoch) {
    note(86400.0, {"L1C", "L2W"});
    note(86430.0, {"L1C", "L2W"});
    EXPECT_EQ(tracked(kL1C).since_s, at(86400.0));
    note(86460.0, {"L1C"});                 // the second band is away for one epoch
    note(86490.0, {"L1C", "L2W"});
    EXPECT_EQ(tracked(kL1C).since_s, at(86400.0));
    EXPECT_EQ(tracked(kL2W).since_s, at(86490.0));
    note(86520.0, {});                      // the satellite
    note(86550.0, {"L1C", "L2W"});
    EXPECT_EQ(tracked(kL1C).since_s, at(86550.0));
    EXPECT_EQ(tracked(kL1C).last_s, at(86550.0));
    EXPECT_EQ(state().tracked[1].size(), 2u);   // phases only
}

TEST_F(FastEngineTest, ABreakGetsItsVerdictFromTheFirstSolveThatCanSpeakOfIt) {
    slowSolve(86400.0, 4.30);
    slowSolve(86430.0, 4.30);                   // its arc is ten minutes old: the slow engine saw nothing
    note(86430.0, {"L1C"}, true);
    take(86430.0);
    take(86459.0);
    EXPECT_EQ(state().unjudged[1].size(), 1u);  // the solve in use is from before the break
    take(86460.0);
    EXPECT_EQ(counters().fe_breaks_alone, 1);
    EXPECT_EQ(counters().fe_breaks_shared, 0);
    EXPECT_TRUE(state().unjudged[1].empty());
    // The next one the slow engine cuts too, one epoch later in its own time.
    note(86470.0, {"L1C"}, true);
    slowSolve(86490.0, 4.30, 86490.0);
    take(86520.0);
    EXPECT_EQ(counters().fe_breaks_alone, 1);
    EXPECT_EQ(counters().fe_breaks_shared, 1);
    EXPECT_EQ(counters().fe_breaks, 2);
}

TEST_F(FastEngineTest, AnArcThatBreaksAtEveryEpochGetsAVerdictForEachBreak) {
    slowSolve(86430.0, 4.30);                   // the slow engine saw nothing
    for (double tow : {86410.0, 86420.0, 86430.0, 86440.0, 86450.0, 86460.0}) note(tow, {"L1C"}, true);
    take(86460.0);
    EXPECT_EQ(counters().fe_breaks_alone, 3);   // those up to the solve's epoch
    EXPECT_EQ(state().unjudged[1].size(), 3u);
    slowSolve(86460.0, 4.30, 86460.0);          // now it cut the arc
    take(86490.0);
    EXPECT_EQ(counters().fe_breaks_alone, 3);
    EXPECT_EQ(counters().fe_breaks_shared, 3);
    EXPECT_EQ(counters().fe_breaks, 6);
}

TEST_F(FastEngineTest, ABreakWhoseArcTheNextSolveDoesNotHaveStaysWithoutAVerdict) {
    note(86430.0, {"L1C", "L2W"});
    NetworkEpoch& ep = epoch(86440.0);
    ep.events.slip.relevel.free_ambs.insert({1, net::ambKey(SatSignalId{kG05, kL2W})});   // the solve has L1C only
    networkFastEngineNote(fx.run(), ep);
    slowSolve(86460.0, 4.30);
    take(86490.0);
    EXPECT_TRUE(state().unjudged[1].empty());
    EXPECT_EQ(counters().fe_breaks, 1);
    EXPECT_EQ(counters().fe_breaks_alone + counters().fe_breaks_shared, 0);
}

TEST_F(FastEngineTest, TheWideLaneTestWaitsTheSameTimeAtAnyInterval) {
    const int ep = 5;                           // the default 150 s
    ASSERT_EQ(fastConfig().getNetworkConfig().fast_engine.mw_wait_s, 30.0 * ep);
    int& left = fx.ctx().carry.resume_slip_warmup_left;
    EXPECT_EQ(left, ep);                        // the first epoch's scan
    note(86400.0, {"L1C"}, false, 30.0);
    EXPECT_EQ(left, ep - 1);                    // that many epochs of 30 s are left
    note(86401.0, {"L1C"}, false, 1.0);
    EXPECT_EQ(left, 30 * ep - 2);               // and as much time in epochs of 1 s
    note(86400.0 + 30.0 * ep - 2.0, {"L1C"}, false, 1.0);
    EXPECT_EQ(left, 1);
    note(86400.0 + 30.0 * ep - 1.0, {"L1C"}, false, 1.0);
    EXPECT_EQ(left, 0);
}

TEST_F(FastEngineTest, WithoutItsOwnCountNothingIsMatched) {
    slowSolve(86400.0, 4.30);
    EXPECT_TRUE(take(86430.0).usable());   // no count was kept of the epoch at 86400
    ASSERT_TRUE(state().held.ok);
    EXPECT_TRUE(state().held.turns[1].empty());
    EXPECT_FALSE(state().same.ok);
}

TEST_F(FastEngineTest, AtOneSecondASolveGoesOnUntilTheNextIsOldEnough) {
    for (const double tow : {86400.0, 86430.0, 86460.0}) slowSolve(tow, 4.30);
    counted(86400.0, {{kG05, 2.30}});
    counted(86430.0, {{kG05, 1.30}});
    EXPECT_EQ(take(86429.0).use, FastSolveUse::None);
    for (double tow = 86430.0; tow < 86490.0; tow += 1.0) {
        const FastSolveInUse in_use = take(tow);
        const double solve = tow < 86460.0 ? 86400.0 : 86430.0;
        EXPECT_EQ(in_use.use, tow == 86430.0 || tow == 86460.0 ? FastSolveUse::TakenUp : FastSolveUse::GoesOn) << tow;
        EXPECT_EQ(in_use.t_s, at(solve)) << tow;
        EXPECT_TRUE(in_use.passed_s.empty()) << tow;
        // The turns belong to the solve and go on with it.
        EXPECT_EQ(state().held.turns[1].at(kG05), tow < 86460.0 ? -2 : -3) << tow;
    }
    EXPECT_EQ(counters().fe_none, 1);
    EXPECT_EQ(counters().fe_taken, 2);
    EXPECT_EQ(counters().fe_goes_on, 58);
    EXPECT_EQ(counters().fe_missing, 0);
    EXPECT_EQ(counters().fe_oldest_s, 59.0);
}

TEST_F(FastEngineTest, AMissingOrUnreadableSolveLetsTheLastGoOnAndIsSaid) {
    slowSolve(86370.0, 4.30);
    slowSolve(86400.0, 4.30);
    EXPECT_EQ(take(86430.0).t_s, at(86400.0));
    EXPECT_EQ(take(86460.0).use, FastSolveUse::Missing);   // nothing was written at 86430
    EXPECT_TRUE(state().held.ok);
    unreadable(86460.0);
    EXPECT_EQ(take(86490.0).use, FastSolveUse::Missing);
    EXPECT_EQ(take(86491.0).use, FastSolveUse::Missing);
    EXPECT_EQ(state().held.values.t_s, at(86400.0));
    EXPECT_EQ(counters().fe_refused, 1);   // looked at once
    EXPECT_FALSE(counters().fe_refused_why.empty());
    // Older than one that cannot be read, but newer than the one in use: it is taken up.
    slowSolve(86490.0, 4.30);
    unreadable(86500.0);
    const FastSolveInUse in_use = take(86530.0);
    EXPECT_EQ(in_use.use, FastSolveUse::TakenUp);
    EXPECT_EQ(in_use.t_s, at(86490.0));
    EXPECT_EQ(in_use.passed_s, (std::vector<double>{at(86460.0)}));
}

TEST_F(FastEngineTest, ASolveThatComesLateIsTakenUpWhenItIsThere) {
    slowSolve(86370.0, 4.30);
    slowSolve(86400.0, 4.30);
    EXPECT_EQ(take(86430.0).t_s, at(86400.0));
    EXPECT_EQ(take(86460.0).use, FastSolveUse::Missing);
    slowSolve(86430.0, 4.30);
    const FastSolveInUse in_use = take(86465.0);
    EXPECT_EQ(in_use.use, FastSolveUse::TakenUp);
    EXPECT_EQ(in_use.t_s, at(86430.0));
    EXPECT_EQ(counters().fe_missing, 1);
}

TEST_F(FastEngineTest, SolvesFinishedAndNeverUsedAreNamed) {
    for (const double tow : {86400.0, 86430.0, 86460.0, 86490.0}) slowSolve(tow, 4.30);
    EXPECT_TRUE(take(86430.0).passed_s.empty());
    const FastSolveInUse in_use = take(86525.0);   // the epochs between were not there
    EXPECT_EQ(in_use.t_s, at(86490.0));
    EXPECT_EQ(in_use.passed_s, (std::vector<double>{at(86430.0), at(86460.0)}));
    EXPECT_EQ(counters().fe_passed, 2);
    EXPECT_TRUE(take(86526.0).passed_s.empty());
}

TEST_F(FastEngineTest, ASolveBeyondTheLimitIsNotUsedAndTheNextOneIs) {
    slowSolve(86370.0, 4.30);
    slowSolve(86400.0, 4.30);
    EXPECT_EQ(take(86430.0).use, FastSolveUse::TakenUp);
    const FastSolveInUse last = take(86520.0);
    EXPECT_EQ(last.use, FastSolveUse::Missing);
    EXPECT_TRUE(last.usable());
    const FastSolveInUse beyond = take(86521.0);
    EXPECT_EQ(beyond.use, FastSolveUse::TooOld);
    EXPECT_FALSE(beyond.usable());
    EXPECT_EQ(beyond.t_s, at(86400.0));
    slowSolve(86550.0, 4.30);
    EXPECT_EQ(take(86579.0).use, FastSolveUse::TooOld);
    EXPECT_EQ(take(86580.0).use, FastSolveUse::TakenUp);
    EXPECT_EQ(counters().fe_too_old, 2);
    EXPECT_EQ(counters().fe_missing, 1);
    EXPECT_EQ(counters().fe_oldest_s, 120.0);
}

TEST_F(FastEngineTest, AFirstSolveBeyondTheLimitIsNoneAtAll) {
    slowSolve(86400.0, 4.30);
    const FastSolveInUse in_use = take(86700.0);
    EXPECT_EQ(in_use.use, FastSolveUse::None);
    EXPECT_FALSE(in_use.usable());
    EXPECT_EQ(in_use.t_s, -1.0);
    EXPECT_FALSE(state().held.ok);
}

TEST_F(FastEngineTest, EveryPhaseBiasOfAPresentStationIsShared) {
    NetworkEpoch& ep = epoch(86400.0);
    fx.setup().stations[0].params.shared.sat_phase_bias[SatSignalId{kG05, kL1C}] = 0;
    fx.setup().stations[1].params.shared.sat_phase_bias[SatSignalId{kG12, kL2W}] = 0;
    ep.pass_a.shared_phase_keys = {"left from before"};
    networkFastEngineLayout(fx.run(), ep, ep.pass_a);
    EXPECT_EQ(ep.pass_a.shared_phase_keys, (std::set<std::string>{satPhaseBiasText(SatSignalId{kG05, kL1C}), satPhaseBiasText(SatSignalId{kG12, kL2W})}));
    ep.pass_a.present = {true, false};
    networkFastEngineLayout(fx.run(), ep, ep.pass_a);
    EXPECT_EQ(ep.pass_a.shared_phase_keys, (std::set<std::string>{satPhaseBiasText(SatSignalId{kG05, kL1C})}));
}
