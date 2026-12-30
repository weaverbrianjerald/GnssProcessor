/**
 * @file test_ring_fix_level_guard.cpp
 * @brief The guard of the level agreement against a datum receiver in question (network/ar/RingFixLevelGuard.hpp): whose votes
 *        count while the levels that receiver gave the network are in doubt.
 *
 * The network of every case is the one of the simulator in which the rule once moved a satellite that stood right: station 0
 * is the datum receiver and ties E02, E05, E10, E18 and E25 itself.  Four more satellites hang on E02 through station 1, and
 * E24 on E10 through station 2.  Stations 5 to 14 hold E05, E10, E18 and E25 alone, stations 20 to 26 satellites of E02's branch.
 *
 * RingFixLevelGuardCut: the branches.  RingFixLevelGuardVotes: whose vote counts, and the rule on those that do.
 * RingFixLevelGuardStep: how a satellite leaves the guard.  RingFixLevelGuardMemory: the snapshot's lines.
 * RingFixLevelGuardSeam: a request at the epoch of the question and after it, refused or moved, with its events; without a
 * question the rule is as it was.
 */
#include "common/GnssTypes.hpp"
#include "config/GnssConfig.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixDecide.hpp"
#include "network/ar/RingFixLevelGuard.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const std::string kFamily = "E:L1C/L5Q";

/// The tree of the file comment, parents first, on both bands.
std::vector<ChainEdgeObs> tree() {
    std::vector<ChainEdgeObs> out;
    for (const char* sig : {"L1C", "L5Q"}) {
        const auto add = [&](int station, const std::string& sat, bool sat_is_child) {
            ChainEdgeObs e;
            e.station = station;
            e.sat = sat;
            e.signal = sig;
            e.sat_is_child = sat_is_child;
            out.push_back(e);
        };
        for (const char* sat : {"E02", "E05", "E10", "E18", "E25"}) add(0, sat, true);
        add(1, "E02", false);
        for (const char* sat : {"E03", "E07", "E08", "E13"}) add(1, sat, true);
        add(2, "E10", false);
        add(2, "E24", true);
        for (int s = 5; s <= 14; ++s) add(s, s % 2 == 0 ? "E05" : "E18", false);
        for (int s = 20; s <= 26; ++s) add(s, s % 2 == 0 ? "E03" : "E07", false);
    }
    return out;
}

/// The ties of the file comment.
RingFixLevelTies ties() {
    RingFixLevelTies t;
    for (int s = 5; s <= 14; ++s) t.held[s] = {"E05", "E10", "E18", "E25"};
    for (int s = 20; s <= 26; ++s) t.held[s] = {"E03", "E13"};
    for (const ChainEdgeObs& e : tree()) {
        t.sats.insert(e.sat);
        if (!e.sat_is_child) t.parent[e.station] = e.sat;
    }
    return t;
}

RingFixLevelGuard cut() { return ringFixLevelGuardCut(tree(), 0, 'E', "L1C"); }

/// The free links of the stations @p from to @p to at the fraction @p f.
std::vector<RingFixLevelLink> votes(int from, int to, double f) {
    std::vector<RingFixLevelLink> v;
    for (int s = from; s <= to; ++s) v.push_back({s, f + 0.001 * (s - from), 0.01, 0.05, 100 + s, 90, true});
    return v;
}

using Names = std::set<std::string>;

/// A run with the rule on and the network of the file comment.
struct GuardRun {
    TestSupport::LoadedConfig       loaded;
    std::unique_ptr<NetworkTestRun> fx;
    NetworkEpoch*                   ep{nullptr};
    double                          now_s{0.0};
    std::filesystem::path           dir;

    explicit GuardRun(const std::string& tag) : loaded(TestSupport::loadNetworkConfigCapturing("rflg_" + tag, "    \"trace_events\": true,\n")) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const auto log = std::make_shared<spdlog::logger>("guard_quiet", std::make_shared<spdlog::sinks::null_sink_mt>());
        dir = gnss_test::tempDir() / ("rflg_" + tag);
        std::filesystem::create_directories(dir);
        fx = std::make_unique<NetworkTestRun>(loaded.config, log, dir);
        fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                             /*sh_model=*/nullptr, /*cl_trace_armed=*/false, log);
        fx->setup().stations.resize(30);
        for (int i = 0; i < 30; ++i) fx->setup().stations[static_cast<std::size_t>(i)].name = "S" + std::to_string(100 + i);
        fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().level.on = true;
        rf().pairs = {{"E", "L1C", "L5Q"}};
        for (const auto& [station, sats] : ties().held)
            for (const std::string& sat : sats) rf().links[RingFixLinkId{station, sat, "L1C", "L5Q"}].held = true;
    }
    ~GuardRun() {
        fx.reset();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    RingFixLevelAgreement& L() { return rf().level; }
    /// Epoch @p k of the rule: the stations @p from to @p to have a free link of @p sat at the fraction @p f.
    void epoch(int k, const std::string& sat, int from, int to, double f) {
        ep = &fx->newEpoch(GnssTime{2313, 303000.0 + 30.0 * k});
        now_s = TimeUtils::continuousGpsSeconds(ep->se.time);
        ep->clock = EpochClock{30.0, now_s, true};
        auto obs = std::make_shared<ChainEpochObs>();
        obs->armed = true;
        obs->edges = tree();
        for (const char* sig : {"L1C", "L5Q"}) {
            ChainComponentObs c;
            c.sys = "E";
            c.signal = sig;
            c.r1 = "S100";
            c.r1_station = 0;
            c.stations = {0, 1, 2};
            obs->comps.push_back(c);
        }
        ep->events.phase_datum.chain = obs;
        RingFixDecideReadings readings;
        for (int s = from; s <= to; ++s) {
            RingFixDecideObs o;
            o.id = RingFixLinkId{s, sat, "L1C", "L5Q"};
            o.have_float = true;
            o.f1 = 5.0 + s;
            o.f2 = -7.0;
            RingFixGate g;
            g.valid = true;
            g.wl = 12 + s;
            g.n1 = 5 + s;
            g.n_if = static_cast<double>(g.n1) + f + 0.001 * (s - from);
            g.sigma_if = 0.05;
            rf().links[o.id];
            readings.gate_of[o.id] = g;
            readings.links.push_back(o);
        }
        networkRingFixLevelAgreement(fx->run(), *ep, readings);
    }
    void ask(double asked_s) { networkRingFixLevelGuardBegin(fx->run(), *ep, 0, asked_s); }
    /// The rows of the event table that hold every one of @p parts; closes the tables.
    int rows(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }
};

}  // namespace

// ---- The cut ----

TEST(RingFixLevelGuardCut, TheLargestBranchIsFirmAndEveryOtherIsOpen) {
    const RingFixLevelGuard g = cut();
    EXPECT_EQ(g.receiver, 0);
    EXPECT_EQ(g.firm, (Names{"E02", "E03", "E07", "E08", "E13"}));
    EXPECT_EQ(g.open, (Names{"E05", "E10", "E18", "E24", "E25"}));
}

TEST(RingFixLevelGuardCut, OfBranchesOfFiveFiveFiveAndFourOneIsFirmAndTheDisplacedOneDoesNotVote) {
    // The simulator's network in which station 3 was asked: four branches of nearly one size, the last of them displaced.
    const std::vector<std::vector<std::string>> branches{{"E02", "E24", "E30", "E34", "E36"}, {"E07", "E13", "E14", "E26", "E27"},
                                                         {"E08", "E03", "E05", "E15", "E21"}, {"E10", "E04", "E09", "E31"}};
    std::vector<ChainEdgeObs> edges;
    const auto add = [&](int station, const std::string& sat, bool sat_is_child) {
        ChainEdgeObs e;
        e.station = station;
        e.sat = sat;
        e.signal = "L1C";
        e.sat_is_child = sat_is_child;
        edges.push_back(e);
    };
    RingFixLevelTies t;
    for (int b = 3; b >= 0; --b) {   // the order of the edges does not choose
        const auto& sats = branches[static_cast<std::size_t>(b)];
        add(0, sats[0], true);
        add(1 + b, sats[0], false);
        for (std::size_t k = 1; k < sats.size(); ++k) add(1 + b, sats[k], true);
        t.sats.insert(sats.begin(), sats.end());
    }
    for (int s = 10; s <= 15; ++s) t.held[s] = {"E04", "E09", "E31"};   // the displaced branch's holders, six votes on E12
    RingFixLevelGuard g = ringFixLevelGuardCut(edges, 0, 'E', "L1C");
    EXPECT_EQ(g.firm, Names(branches[0].begin(), branches[0].end()));
    EXPECT_EQ(g.open.size(), 14u);
    // The branches that stand right are held beside the firm one at five stations: firm at the same epoch, one after the other.
    for (int s = 20; s <= 24; ++s) t.held[s] = {"E02", "E07", "E13", "E14", "E26", "E27"};
    for (int s = 25; s <= 29; ++s) t.held[s] = {"E13", "E03", "E05", "E08", "E15", "E21"};
    ringFixLevelGuardStep(g, t, {}, 1000.0);
    EXPECT_EQ(g.open, Names(branches[3].begin(), branches[3].end()));
    EXPECT_EQ(ringFixLevelGuardRead(g, t, "E12", votes(10, 15, -0.44), {}).verdict.cause, RingFixLevelCause::Few);
    EXPECT_EQ(ringFixLevelGuardRead(g, t, "E10", votes(20, 29, -0.36), {}).verdict.cause, RingFixLevelCause::Agree);
}

TEST(RingFixLevelGuardCut, ASatelliteOfAnotherComponentIsFirm) {
    std::vector<ChainEdgeObs> two = tree();
    ChainEdgeObs e = two.front();
    e.station = 28;
    e.sat = "E31";
    two.push_back(e);
    EXPECT_EQ(ringFixLevelGuardCut(two, 0, 'E', "L1C").firm.count("E31"), 1u);
    EXPECT_TRUE(ringFixLevelGuardCut(two, 0, 'G', "L1C").firm.empty());
}

// ---- The votes ----

TEST(RingFixLevelGuardVotes, AStationCountsWhenItHoldsAFirmSatelliteBesidesTheOneVotedOn) {
    const RingFixLevelGuard g = cut();
    RingFixLevelTies t = ties();
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 7, "E24"));    // holds what the receiver ties itself
    EXPECT_TRUE(ringFixLevelVoteCounts(g, t, 20, "E24"));
    t.held[7].insert("E08");
    EXPECT_TRUE(ringFixLevelVoteCounts(g, t, 7, "E24"));     // one firm satellite is enough
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 7, "E08"));    // but not the one voted on
    t.held.erase(20);
    EXPECT_TRUE(ringFixLevelVoteCounts(g, t, 20, "E24"));    // holds none: hangs on E03
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 20, "E03"));
    t.held.erase(8);
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 8, "E24"));    // hangs on E05
    t.held[0] = {"E03"};
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 0, "E24"));    // the receiver itself never
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 29, "E24"));   // no tie at all
}

TEST(RingFixLevelGuardVotes, TheRuleIsReadOnTheVotesThatCount) {
    const RingFixLevelGuard g = cut();
    // The satellite that stands right, outvoted by ten stations that hold displaced satellites alone.
    const std::vector<RingFixLevelLink> ten = votes(5, 14, -0.41);
    EXPECT_EQ(ringFixLevelVerdict(ten, 0).cause, RingFixLevelCause::Agree);
    const RingFixLevelGuarded wrong = ringFixLevelGuardRead(g, ties(), "E24", ten, {});
    EXPECT_TRUE(wrong.links.empty());
    EXPECT_EQ(wrong.verdict.cause, RingFixLevelCause::Few);
    // Its mirror: a displaced satellite, seen by stations that hold firm ones.
    const RingFixLevelGuarded right = ringFixLevelGuardRead(g, ties(), "E05", votes(20, 26, 0.31), {});
    EXPECT_EQ(right.links.size(), 7u);
    EXPECT_EQ(right.verdict.cause, RingFixLevelCause::Agree);
    // Both kinds vote: the host is one of those that count, and a held link counts by the same test.
    std::vector<RingFixLevelLink> both = votes(5, 14, 0.31);
    const std::vector<RingFixLevelLink> firm = votes(20, 26, 0.31);
    both.insert(both.end(), firm.begin(), firm.end());
    const RingFixLevelGuarded mixed = ringFixLevelGuardRead(g, ties(), "E05", both, {7, 8, 9, 20, 21});
    ASSERT_EQ(mixed.verdict.cause, RingFixLevelCause::Agree);
    EXPECT_GE(mixed.links[static_cast<std::size_t>(mixed.verdict.host)].station, 20);
    EXPECT_EQ(mixed.verdict.n_held, 2u);
    // Four that count are one too few.
    EXPECT_EQ(ringFixLevelGuardRead(g, ties(), "E05", votes(20, 23, 0.31), {}).verdict.cause, RingFixLevelCause::Few);
}

TEST(RingFixLevelGuardVotes, TheFiveDisplacedSatellitesAskAndTheThreeThatStandRightDoNot) {
    // The counts of the simulator's network ten minutes after the question: free links of witnesses and of others, holders that are
    // witnesses and that are not.  All votes together refuse four of the five: too few free links for so many holders.
    struct Case { const char* sat; int free_firm, free_open, held_firm, held_open; double frac; bool asks; };
    const Case cases[] = {{"E05", 6, 2, 0, 2, 0.47, true},  {"E19", 8, 0, 0, 5, 0.34, true},  {"E21", 7, 0, 1, 5, 0.30, true},
                          {"E25", 9, 0, 0, 5, -0.46, true}, {"E33", 6, 0, 0, 7, 0.39, true},  {"E24", 0, 10, 0, 0, -0.41, false},
                          {"E31", 1, 14, 0, 0, -0.34, false}, {"E36", 0, 12, 3, 0, -0.30, false}};
    RingFixLevelGuard g = cut();
    for (const Case& c : cases) {
        SCOPED_TRACE(c.sat);
        RingFixLevelTies t;
        std::vector<RingFixLevelLink> v;
        std::vector<int> held;
        int s = 100;
        const auto add = [&](int n, bool firm, bool holds) {
            for (int k = 0; k < n; ++k, ++s) {
                t.held[s] = firm ? Names{"E03", "E18"} : Names{"E10", "E18"};
                if (holds) t.held[s].insert(c.sat);
                if (holds) held.push_back(s);
                else v.push_back({s, c.frac + 0.001 * k, 0.01, 0.05, 100 + s, 90, true});
            }
        };
        add(c.free_firm, true, false);
        add(c.free_open, false, false);
        add(c.held_firm, true, true);
        add(c.held_open, false, true);
        const RingFixLevelGuarded r = ringFixLevelGuardRead(g, t, c.sat, v, held);
        EXPECT_EQ(r.links.size(), static_cast<std::size_t>(c.free_firm));
        EXPECT_EQ(r.held.size(), static_cast<std::size_t>(c.held_firm));
        EXPECT_EQ(r.verdict.cause == RingFixLevelCause::Agree, c.asks);
    }
}

TEST(RingFixLevelGuardVotes, TheRulesOwnBarStandsOnTheVotesThatCount) {
    const RingFixLevelGuard g = cut();
    RingFixLevelTies t = ties();
    // Seven free links that count carry two holders that count and not three; five that do not count change nothing.
    for (const int s : {30, 31, 32}) t.held[s] = {"E03", "E05"};
    const std::vector<RingFixLevelLink> seven = votes(20, 26, 0.31);
    EXPECT_EQ(ringFixLevelGuardRead(g, t, "E05", seven, {5, 7, 9, 11, 13, 30, 31}).verdict.cause, RingFixLevelCause::Agree);
    EXPECT_EQ(ringFixLevelGuardRead(g, t, "E05", seven, {30, 31, 32}).verdict.cause, RingFixLevelCause::Few);
    // Four that count and ten that do not: no move, though all fourteen agree.
    std::vector<RingFixLevelLink> many = votes(20, 23, 0.31);
    const std::vector<RingFixLevelLink> open = votes(5, 14, 0.31);
    many.insert(many.end(), open.begin(), open.end());
    EXPECT_EQ(ringFixLevelVerdict(many, 0).cause, RingFixLevelCause::Agree);
    EXPECT_EQ(ringFixLevelGuardRead(g, t, "E05", many, {}).verdict.cause, RingFixLevelCause::Few);
}

// ---- The guard's epochs ----

TEST(RingFixLevelGuardStep, ASatelliteLeavesTheGuardMovedOrHeldBesideFirmOnesOrWithTheTree) {
    RingFixLevelGuard g = cut();
    RingFixLevelTies t = ties();
    EXPECT_TRUE(ringFixLevelGuardStep(g, t, {}, 1000.0).empty());
    std::vector<RingFixLevelGuardOff> off = ringFixLevelGuardStep(g, t, {"E05"}, 1030.0);
    // E05 is firm now, and ten stations hold E10, E18 and E25 beside it: they follow.  E24 is held by nobody.
    ASSERT_EQ(off.size(), 4u);
    EXPECT_EQ(off[0].sat, "E05");
    EXPECT_STREQ(off[0].cause, "moved");
    for (std::size_t k = 1; k < 4; ++k) EXPECT_STREQ(off[k].cause, "held");
    EXPECT_EQ(g.open, (Names{"E24"}));
    t.sats.erase("E24");
    EXPECT_TRUE(ringFixLevelGuardStep(g, t, {}, 1030.0 + kRingFixLevelBreakS).empty());   // a gap, not a leave
    off = ringFixLevelGuardStep(g, t, {}, 1060.0 + kRingFixLevelBreakS);
    ASSERT_EQ(off.size(), 1u);
    EXPECT_STREQ(off[0].cause, "left");
    EXPECT_TRUE(g.open.empty());
}

TEST(RingFixLevelGuardStep, FiveStationsMakeASatelliteFirmAndFourDoNot) {
    RingFixLevelGuard g = cut();
    RingFixLevelTies t = ties();
    t.held[0] = {"E03", "E10"};   // the receiver's own holds say nothing
    for (int s = 20; s <= 23; ++s) t.held[s].insert("E24");
    EXPECT_TRUE(ringFixLevelGuardStep(g, t, {}, 1000.0).empty());
    t.held[24].insert("E24");
    const std::vector<RingFixLevelGuardOff> off = ringFixLevelGuardStep(g, t, {}, 1030.0);
    ASSERT_EQ(off.size(), 1u);
    EXPECT_EQ(off[0].sat, "E24");
    EXPECT_EQ(g.firm.count("E24"), 1u);
}

TEST(RingFixLevelGuardStep, ASatelliteThatRisesOrComesBackBecomesFirmAsAnOpenOneDoes) {
    RingFixLevelGuard g = cut();
    RingFixLevelTies t = ties();
    ringFixLevelGuardStep(g, t, {}, 1000.0);
    // E31 rises: stations 40 to 44 hold it alone, so they are no witnesses yet.
    t.sats.insert("E31");
    for (int s = 40; s <= 44; ++s) t.held[s] = {"E31"};
    for (int s = 20; s <= 23; ++s) t.held[s].insert("E31");
    EXPECT_TRUE(ringFixLevelGuardStep(g, t, {}, 1030.0).empty());   // four beside a firm one
    EXPECT_FALSE(ringFixLevelVoteCounts(g, t, 40, "E24"));
    t.held[24].insert("E31");
    std::vector<RingFixLevelGuardOff> off = ringFixLevelGuardStep(g, t, {}, 1060.0);
    ASSERT_EQ(off.size(), 1u);
    EXPECT_EQ(off[0].sat, "E31");
    EXPECT_STREQ(off[0].cause, "risen");
    EXPECT_TRUE(ringFixLevelVoteCounts(g, t, 40, "E24"));
    EXPECT_EQ(g.open, (Names{"E05", "E10", "E18", "E24", "E25"}));   // the open ones are as they were
    // It sets, and is no one's reference; it comes back, and has to be held beside a firm one again.
    t.sats.erase("E31");
    ringFixLevelGuardStep(g, t, {}, 1090.0 + kRingFixLevelBreakS);
    EXPECT_EQ(g.firm.count("E31"), 0u);
    t.sats.insert("E31");
    off = ringFixLevelGuardStep(g, t, {}, 1120.0 + kRingFixLevelBreakS);
    ASSERT_EQ(off.size(), 1u);
    EXPECT_STREQ(off[0].cause, "risen");
}

// ---- The snapshot's lines ----

TEST(RingFixLevelGuardMemory, AGuardRoundTripsAndARunWithoutTheRuleDropsIt) {
    NetworkRingFix a;
    a.level.on = true;
    RingFixLevelGuard g = cut();
    g.since_s = 1399167630.25;
    ringFixLevelGuardStep(g, ties(), {}, 1399167660.0);
    a.level.guards[kFamily] = g;
    a.level.guarded_question[kFamily] = {0, 1399167630.0};
    std::ostringstream os, os2;
    ringFixWriteLevelMemory(a.level, os);
    NetworkRingFix b, off;
    b.level.on = true;
    std::istringstream in(os.str());
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string x; std::getline(ss, x, ',');) f.push_back(x);
        EXPECT_TRUE(ringFixReadMemoryLine(b, f)) << line;
        EXPECT_TRUE(ringFixReadMemoryLine(off, f)) << line;
    }
    ringFixWriteLevelMemory(b.level, os2);
    EXPECT_EQ(os.str(), os2.str());
    ASSERT_EQ(b.level.guards.count(kFamily), 1u);
    EXPECT_EQ(b.level.guards.at(kFamily).open, g.open);
    EXPECT_EQ(b.level.guards.at(kFamily).seen_s, g.seen_s);
    EXPECT_TRUE(off.level.guards.empty() && off.level.guarded_question.empty());
    EXPECT_FALSE(ringFixReadMemoryLine(b, {"RAS", "G:L1C/L2W", "G04", "1", "0"}));   // its guard's line comes first
}

// ---- The seam ----

TEST(RingFixLevelGuardSeam, AnotherQuestionReplacesAGuardWithAnEventAndKeepsWhatWasOpen) {
    GuardRun r("replaced");
    r.epoch(0, "E24", 5, 14, 0.0);
    r.ask(r.now_s);
    ASSERT_EQ(r.L().guards.count(kFamily), 1u);
    r.L().guards.at(kFamily).firm.erase("E08");
    r.L().guards.at(kFamily).open.insert("E08");
    r.epoch(4, "E24", 5, 14, 0.0);
    r.ask(r.now_s);   // two minutes later, a new question
    const RingFixLevelGuard& g = r.L().guards.at(kFamily);
    EXPECT_EQ(g.since_s, r.now_s);
    EXPECT_EQ(g.firm, (Names{"E02", "E03", "E07", "E13"}));
    EXPECT_EQ(g.open, (Names{"E05", "E08", "E10", "E18", "E24", "E25"}));
    EXPECT_NEAR(r.L().counters.guard_minutes, 2.0, 1e-9);
    // With the whole of the new largest branch in doubt already, the new cut stands.
    r.L().guards.at(kFamily).open = {"E02", "E03", "E07", "E08", "E13", "E24"};
    r.ask(r.now_s + 1.0);
    EXPECT_EQ(r.L().guards.at(kFamily).firm, (Names{"E02", "E03", "E07", "E08", "E13"}));
    EXPECT_EQ(r.rows({"level_guard_end", "S100", "cause=replaced by=S100"}), 2);
    EXPECT_EQ(r.L().counters.guard_begun, 3);
}

TEST(RingFixLevelGuardSeam, TheRequestAtTheEpochOfTheQuestionIsRefusedAndItsEndLetsTheRuleMoveAgain) {
    GuardRun r("refused");
    for (int k = 0; k <= 20; ++k) r.epoch(k, "E24", 5, 14, -0.41);
    ASSERT_EQ(r.L().moves.count("E24"), 1u);   // the rule ran first and asked
    r.ask(r.now_s);
    EXPECT_TRUE(r.L().moves.empty());
    EXPECT_TRUE(r.L().last_move_s.empty());    // the hold-off is given back
    EXPECT_EQ(r.L().counters.refused, 1);
    EXPECT_EQ(r.L().counters.requested, 0);    // asked = applied + missed holds without it
    ASSERT_EQ(r.L().guards.count(kFamily), 1u);
    r.ask(r.now_s);                            // the same question begins one guard
    EXPECT_EQ(r.L().counters.guard_begun, 1);
    // It agrees on, and is refused every ten minutes, not every epoch.
    for (int k = 21; k <= 62; ++k) r.epoch(k, "E24", 5, 14, -0.41);
    EXPECT_EQ(r.L().counters.refused, 3);
    EXPECT_TRUE(r.L().moves.empty());
    // The receiver proven at its place: the guard ends, and the next request is made.
    networkRingFixLevelGuardProven(r.fx->run(), *r.ep, 1);   // another station's proof ends nothing
    EXPECT_EQ(r.L().guards.size(), 1u);
    networkRingFixLevelGuardProven(r.fx->run(), *r.ep, 0);
    EXPECT_TRUE(r.L().guards.empty());
    for (int k = 63; k <= 83; ++k) r.epoch(k, "E24", 5, 14, -0.41);
    EXPECT_EQ(r.L().moves.count("E24"), 1u);
    EXPECT_NE(ringFixLevelRunEndText(r.L()).find("3 time(s) all votes asked for a move"), std::string::npos);
    EXPECT_EQ(r.rows({"level_guard_on", "S100", "firm=5 open=5: E05 E10 E18 E24 E25"}), 1);
    EXPECT_EQ(r.rows({"level_refused", "E24", "cause=datum_receiver_in_question receiver=S100 votes=10 counting=0", "satellite=open"}), 3);
    EXPECT_EQ(r.rows({"level_guard_end", "S100", "cause=proven"}), 1);
}

TEST(RingFixLevelGuardSeam, TheMirrorASatelliteThatHangsOnTheReceiverIsMovedByFirmVotes) {
    GuardRun r("mirror");
    for (int s = 5; s <= 14; ++s) r.rf().links.erase(RingFixLinkId{s, "E05", "L1C", "L5Q"});   // nobody holds it yet
    for (int k = 0; k <= 20; ++k) r.epoch(k, "E05", 20, 26, 0.31);
    ASSERT_EQ(r.L().moves.count("E05"), 1u);
    const int host = r.L().moves.at("E05").station;
    r.ask(r.now_s);
    ASSERT_EQ(r.L().moves.count("E05"), 1u);   // the request of the same epoch stands, as it was
    EXPECT_EQ(r.L().moves.at("E05").station, host);
    EXPECT_EQ(r.L().counters.refused, 0);
    r.L().moves.clear();
    r.L().last_move_s.clear();
    r.L().agree_s.clear();
    for (int k = 21; k <= 41; ++k) r.epoch(k, "E05", 20, 26, 0.31);   // and one while the guard stands is made
    EXPECT_EQ(r.L().moves.count("E05"), 1u);
    // The election moves it: it is firm, and the others stay in doubt.
    r.L().moves.clear();
    for (const char* sig : {"L1C", "L5Q"}) r.L().outcomes.push_back({kFamily, "E05", sig, host, true, 0.06, ""});
    r.epoch(42, "E05", 20, 26, 0.0);
    ASSERT_EQ(r.L().guards.count(kFamily), 1u);
    EXPECT_EQ(r.L().guards.at(kFamily).open, (Names{"E10", "E18", "E24", "E25"}));
    EXPECT_EQ(r.rows({"level_guard_off", "E05", "cause=moved"}), 1);
    EXPECT_EQ(r.rows({"level_guard_off"}), 1);
}

TEST(RingFixLevelGuardSeam, HoldersThatRestOnTheReceiverSpeakAgainstAMoveOnlyUntilTheGuardBegins) {
    GuardRun r("holders");
    // Seven firm stations see E05 off.  Five stations outside its branch hold it, beside displaced satellites alone.
    for (int k = 0; k <= 25; ++k) r.epoch(k, "E05", 20, 26, 0.31);
    EXPECT_EQ(r.L().counters.agreements, 0);   // seven for five: too few
    r.ask(r.now_s);
    for (int k = 26; k <= 45; ++k) r.epoch(k, "E05", 20, 26, 0.31);
    EXPECT_TRUE(r.L().moves.empty());          // the standing time is the rule's own
    r.epoch(46, "E05", 20, 26, 0.31);
    ASSERT_EQ(r.L().moves.count("E05"), 1u);
    EXPECT_GE(r.L().moves.at("E05").station, 20);
    EXPECT_EQ(r.L().counters.refused, 0);
    EXPECT_EQ(r.rows({"level_move", "E05", "n_free=7 n_held=0"}), 1);
}

TEST(RingFixLevelGuardSeam, ARefusalIsNotWrittenWithinTheHoldOffOfAMoveAndTakesNoneBack) {
    GuardRun r("holdoff");
    r.epoch(0, "E24", 5, 14, -0.41);
    r.ask(r.now_s);
    r.L().last_move_s[{kFamily, "E24"}] = r.now_s;   // moved a moment ago: the rule would not ask again yet
    for (int k = 1; k <= 60; ++k) r.epoch(k, "E24", 5, 14, -0.41);
    EXPECT_EQ(r.L().counters.refused, 0);
    EXPECT_EQ(r.L().last_move_s.size(), 1u);
}

TEST(RingFixLevelGuardSeam, TheGuardEndsWithItsLastOpenSatelliteAndDoesNotBeginWithoutOne) {
    GuardRun r("ends");
    r.epoch(0, "E24", 5, 14, 0.0);
    r.ask(r.now_s);
    ASSERT_EQ(r.L().guards.size(), 1u);
    for (int s = 5; s <= 14; ++s) r.rf().links[RingFixLinkId{s, "E08", "L1C", "L5Q"}].held = true;
    for (int s = 5; s <= 9; ++s) r.rf().links[RingFixLinkId{s, "E24", "L1C", "L5Q"}].held = true;
    r.epoch(1, "E24", 10, 14, 0.0);
    EXPECT_TRUE(r.L().guards.empty());
    r.ask(r.now_s + 30.0);   // a later question: every satellite is held beside a firm one
    EXPECT_TRUE(r.L().guards.empty());
    EXPECT_EQ(r.L().counters.guard_begun, 1);
    EXPECT_EQ(r.L().counters.guard_idle, 1);
    EXPECT_EQ(r.rows({"level_guard_end", "cause=none_open"}), 1);
}

TEST(RingFixLevelGuardSeam, WithoutAQuestionToTheDatumReceiverTheRuleIsAsItWas) {
    GuardRun r("none");
    r.epoch(0, "E24", 5, 14, -0.41);
    networkRingFixLevelGuardBegin(r.fx->run(), *r.ep, 7, r.now_s);   // a question to another station
    EXPECT_TRUE(r.L().guards.empty());
    for (int k = 1; k <= 20; ++k) r.epoch(k, "E24", 5, 14, -0.41);
    EXPECT_EQ(r.L().moves.count("E24"), 1u);
    r.rf().level.on = false;                                          // and with the rule off nothing is read
    r.ask(r.now_s);
    EXPECT_TRUE(r.L().guards.empty());
    EXPECT_EQ(r.L().counters.guard_begun + r.L().counters.guard_idle, 0);
    EXPECT_NE(ringFixLevelRunEndText(r.L()).find("No question to a datum receiver."), std::string::npos);
    EXPECT_EQ(r.rows({"level_guard"}), 0);
}
