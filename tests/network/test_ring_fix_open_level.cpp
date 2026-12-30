/**
 * @file test_ring_fix_open_level.cpp
 * @brief The word to receivers on an open satellite level (network.ring_fix.open_level_unsettled).
 *
 * RingFixOpenLevelLinks: what the free links have to say, and for how long.  RingFixOpenLevelWord: whose word counts, from a
 * move on, under a guard and without one, and how it ends.  RingFixOpenLevelMemory: the snapshot's lines.  RingFixOpenLevelSeam:
 * the decision seam over many epochs: the flag is lowered at both bands and rises after the wait, the settled rule's own set
 * and every other satellite stay as without the key, both edges have their events and counts, a word that outlives a guard, a
 * satellite that loses its ties or leaves the tree.  RingFixOpenLevelKey: the loader.
 */
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixDecide.hpp"
#include "network/ar/RingFixLevelAgreement.hpp"
#include "network/ar/RingFixOpenLevel.hpp"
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

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const std::string kFamily = "G:L1C/L2W";
using Key = std::pair<std::string, std::string>;

/// A reading of @p n free links at the common fraction @p common with the scatter @p spread.
RingFixLevelVerdict reading(std::size_t n, double common, double spread = 0.05) {
    RingFixLevelVerdict v;
    v.n_free = n;
    v.common_if = common;
    v.spread_if = spread;
    v.sigma_if = 0.05;
    return v;
}

/// Eight satellites on the receiver of station 0, held by the stations 1 to 4 as well: one settled set.
const std::vector<std::string> kSats{"G01", "G02", "G03", "G04", "G05", "G06", "G07", "G08"};

/// A run with the key and the settled flags of the reference files (rule largest, a wait of 10 emissions).
struct OpenRun {
    TestSupport::LoadedConfig       loaded;
    std::unique_ptr<NetworkTestRun> fx;
    NetworkEpoch*                   ep{nullptr};
    double                          now_s{0.0};
    std::set<std::string>           absent;     ///< Satellites out of the tree and without links.
    std::set<std::string>           untied;     ///< Satellites in the tree that nobody holds.
    std::filesystem::path           dir;

    explicit OpenRun(const std::string& tag, bool key = true)
        : loaded(TestSupport::loadNetworkConfigCapturing("rfol_" + tag, "    \"trace_events\": true,\n")) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const auto log = std::make_shared<spdlog::logger>("open_quiet", std::make_shared<spdlog::sinks::null_sink_mt>());
        dir = gnss_test::tempDir() / ("rfol_" + tag);
        std::filesystem::create_directories(dir);
        fx = std::make_unique<NetworkTestRun>(loaded.config, log, dir);
        fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                             /*sh_model=*/nullptr, /*cl_trace_armed=*/false, log);
        fx->setup().stations.resize(20);
        for (int i = 0; i < 20; ++i) fx->setup().stations[static_cast<std::size_t>(i)].name = "S" + std::to_string(100 + i);
        fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().level.on = true;
        rf().open_level.on = key;
        rf().pairs = {{"G", "L1C", "L2W"}};
        rf().settled_flags_on = true;
        rf().settled_largest = true;
        rf().settled_wait = 10;
    }
    ~OpenRun() {
        fx.reset();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    RingFixOpenLevel& O() { return rf().open_level; }
    bool flag(const std::string& sat, const std::string& signal = "L1C") {
        const auto f = rf().settled.find({sat, signal});
        return f != rf().settled.end() && f->second;
    }
    /// A move of the family's satellite G08 that an election applied @p ago seconds before epoch @p k.
    void moved(int k, double ago = 30.0) {
        rf().level.last_move_s[{kFamily, "G08"}] = TimeUtils::continuousGpsSeconds(GnssTime{2313, 302400.0 + 30.0 * k}) - ago;
    }
    /// Epoch @p k: six stations without an integer read the satellite @p off at the fraction @p f ("" : none).
    void epoch(int k, const std::string& off = "", double f = 0.0) {
        ep = &fx->newEpoch(GnssTime{2313, 302400.0 + 30.0 * k});
        now_s = TimeUtils::continuousGpsSeconds(ep->se.time);
        ep->clock = EpochClock{30.0, now_s, true};
        auto obs = std::make_shared<ChainEpochObs>();
        obs->armed = true;
        RingFixDecideReadings readings;
        const auto link = [&](int station, const std::string& sat, bool held, double frac) {
            RingFixDecideObs o;
            o.id = RingFixLinkId{station, sat, "L1C", "L2W"};
            o.have_float = true;
            o.f1 = 5.0 + station;
            o.f2 = -7.0;
            RingFixGate g;
            g.valid = true;
            g.wl = 12 + station;
            g.n1 = 5 + station;
            g.n_if = static_cast<double>(g.n1) + frac;
            g.sigma_if = 0.05;
            rf().links[o.id].held = held;
            readings.gate_of[o.id] = g;
            readings.links.push_back(o);
        };
        for (const std::string& sat : kSats) {
            if (absent.count(sat) != 0) continue;
            for (const char* sig : {"L1C", "L2W"}) {
                ChainEdgeObs e;
                e.station = 0;
                e.sat = sat;
                e.signal = sig;
                e.sat_is_child = true;
                e.r1 = "S100";
                obs->edges.push_back(e);
            }
            for (int s = 1; s <= 4; ++s) link(s, sat, untied.count(sat) == 0, 0.0);
        }
        if (!off.empty())
            for (int s = 10; s <= 15; ++s) link(s, off, false, f + 0.01 * (s - 12));
        ep->events.phase_datum.chain = obs;
        networkRingFixLevelAgreement(fx->run(), *ep, readings);
        networkRingFixOpenLevel(fx->run(), *ep);
        networkRingFixDecideSettled(fx->run(), *ep, RingFixDecideChain{}, readings, RingFixDecideCascades{});
        networkRingFixOpenLevelRaise(fx->run(), *ep);
    }
    /// Epochs @p from to @p to.
    void epochs(int from, int to, const std::string& off = "", double f = 0.0) {
        for (int k = from; k <= to; ++k) epoch(k, off, f);
    }
    /// A guard against station 0 with @p open on its open list, begun at the last epoch.
    void guard(const std::set<std::string>& open) {
        RingFixLevelGuard g;
        g.receiver = 0;
        g.since_s = now_s;
        for (const std::string& s : kSats) (open.count(s) != 0 ? g.open : g.firm).insert(s);
        rf().level.guards[kFamily] = g;
    }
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

// ---- The free links ----

TEST(RingFixOpenLevelLinks, FiveLinksOnAFractionOverTheBoundThatScatterLessThanIt) {
    EXPECT_TRUE(ringFixOpenLevelAgree(reading(5, 0.20)));
    EXPECT_TRUE(ringFixOpenLevelAgree(reading(9, -0.20, 0.14)));   // a scatter that a move would not allow
    EXPECT_FALSE(ringFixOpenLevelAgree(reading(4, 0.40)));
    EXPECT_FALSE(ringFixOpenLevelAgree(reading(9, 0.14)));
    EXPECT_FALSE(ringFixOpenLevelAgree(reading(9, 0.40, 0.15)));
}

TEST(RingFixOpenLevelLinks, TheyStandForTwoMinutesAndABreakBeginsAgain) {
    RingFixOpenLevel s;
    const Key key{kFamily, "G05"};
    for (int k = 0; k < 4; ++k) EXPECT_FALSE(ringFixOpenLevelStands(s, key, true, 30.0 * k)) << k;
    EXPECT_TRUE(ringFixOpenLevelStands(s, key, true, 120.0));
    EXPECT_FALSE(ringFixOpenLevelStands(s, key, false, 150.0));
    EXPECT_TRUE(s.agree_s.empty());
    EXPECT_FALSE(ringFixOpenLevelStands(s, key, true, 180.0));
    EXPECT_TRUE(ringFixOpenLevelStands(s, key, true, 300.0));     // two minutes without a reading are no break ...
    EXPECT_FALSE(ringFixOpenLevelStands(s, key, true, 450.0));    // ... and more are
}

// ---- The word ----

TEST(RingFixOpenLevelWord, WithoutAGuardTheFreeLinksSpeakForNinetyMinutesAfterAMove) {
    RingFixLevelAgreement level;
    const RingFixLevelVerdict off = reading(6, 0.30);
    const auto word = [&](double now_s, bool stands = true, bool told = false) {
        return ringFixOpenLevelWord(level, kFamily, "G05", &off, stands, told, now_s);
    };
    EXPECT_FALSE(word(1000.0));                             // no move yet: the constellation stands together
    level.last_move_s[{"E:L1C/L5Q", "E05"}] = 900.0;
    EXPECT_FALSE(word(1000.0));                             // another family's move
    level.last_move_s[{kFamily, "G08"}] = 900.0;
    level.moves["G08"].family = kFamily;
    EXPECT_FALSE(word(1000.0));                             // asked for, and no election has answered
    level.moves.clear();
    EXPECT_EQ(word(1000.0), RingFixOpenLevelBy::FreeLinks);
    EXPECT_FALSE(word(1000.0, false));                      // not for long enough
    EXPECT_EQ(word(900.0 + kRingFixLevelHoldoffS), RingFixOpenLevelBy::FreeLinks);
    EXPECT_FALSE(word(901.0 + kRingFixLevelHoldoffS));
    EXPECT_FALSE(ringFixOpenLevelWord(level, kFamily, "G05", nullptr, true, true, 1000.0));
}

TEST(RingFixOpenLevelWord, ATellingGoesOnUntilTheCommonFractionIsBackOrTooFewLinksAreLeft) {
    RingFixLevelAgreement level;
    level.last_move_s[{kFamily, "G08"}] = 900.0;
    const auto goesOn = [&](const RingFixLevelVerdict& v) {
        return ringFixOpenLevelWord(level, kFamily, "G05", &v, false, true, 1000.0).has_value();
    };
    EXPECT_TRUE(goesOn(reading(6, 0.30, 0.25)));   // links that disagree do not end it
    EXPECT_TRUE(goesOn(reading(5, -0.16)));
    EXPECT_FALSE(goesOn(reading(6, 0.15)));
    EXPECT_FALSE(goesOn(reading(4, 0.30)));
}

TEST(RingFixOpenLevelWord, AGuardsOpenListSpeaksFromTheFirstMoveSinceItBeganAndAloneWhileItStands) {
    RingFixLevelAgreement level;
    RingFixLevelGuard g;
    g.since_s = 1000.0;
    g.open = {"G05"};
    g.firm = {"G06"};
    level.guards[kFamily] = g;
    level.last_move_s[{kFamily, "G08"}] = 970.0;   // before the guard
    const RingFixLevelVerdict off = reading(6, 0.30);
    const auto word = [&](const std::string& sat, bool told = false) {
        return ringFixOpenLevelWord(level, kFamily, sat, &off, true, told, 1200.0);
    };
    EXPECT_FALSE(word("G05"));
    EXPECT_EQ(word("G05", true), RingFixOpenLevelBy::Guard);   // told before: what was open stays so
    level.last_move_s[{kFamily, "G07"}] = 1000.0;              // the request read again at the guard's first epoch
    EXPECT_EQ(word("G05"), RingFixOpenLevelBy::Guard);
    EXPECT_EQ(ringFixOpenLevelWord(level, kFamily, "G05", nullptr, false, false, 1200.0), RingFixOpenLevelBy::Guard);
    EXPECT_FALSE(word("G06"));                                 // firm: its free links may rest on the receiver in question
    EXPECT_FALSE(word("G06", true));
}

// ---- The snapshot's lines ----

TEST(RingFixOpenLevelMemory, TheLinesRoundTripAndARunWithoutTheKeyWritesNoneAndDropsThem) {
    NetworkRingFix a;
    a.open_level.on = true;
    a.open_level.told[{kFamily, "G05"}] = {1399167630.25, RingFixOpenLevelBy::Guard, true};
    a.open_level.told[{kFamily, "G07"}] = {1399167660.0, RingFixOpenLevelBy::FreeLinks, false};
    a.open_level.agree_s[{kFamily, "G07"}] = {1399167540.0, 1399167660.0};
    std::ostringstream os, os2, none;
    ringFixWriteOpenLevelMemory(a.open_level, os);
    NetworkRingFix b, off;
    b.open_level.on = true;
    std::istringstream in(os.str());
    int n = 0;
    for (std::string line; std::getline(in, line); ++n) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string x; std::getline(ss, x, ',');) f.push_back(x);
        EXPECT_TRUE(ringFixReadMemoryLine(b, f)) << line;
        EXPECT_TRUE(ringFixReadMemoryLine(off, f)) << line;
    }
    EXPECT_EQ(n, 3);
    ringFixWriteOpenLevelMemory(b.open_level, os2);
    EXPECT_EQ(os.str(), os2.str());
    EXPECT_TRUE(off.open_level.told.empty() && off.open_level.agree_s.empty());
    EXPECT_FALSE(ringFixReadMemoryLine(b, {"RAT", kFamily, "G05", "x", "1", "1"}));
    ringFixWriteOpenLevelMemory(NetworkRingFix{}.open_level, none);
    EXPECT_TRUE(none.str().empty());
}

// ---- The seam ----

TEST(RingFixOpenLevelSeam, TheFlagIsLoweredAtBothBandsAndRisesAfterTheWaitAndNothingElseMoves) {
    OpenRun on("flag"), off("flag_off", false);
    for (OpenRun* r : {&on, &off}) {
        r->epochs(0, 11);
        for (const std::string& s : kSats) EXPECT_TRUE(r->flag(s)) << s;
        r->moved(12);
        r->epochs(12, 15, "G05", 0.24);
        EXPECT_TRUE(r->flag("G05"));                          // the free links have not stood for two minutes
        r->epochs(16, 30, "G05", 0.24);
    }
    EXPECT_FALSE(on.flag("G05") || on.flag("G05", "L2W"));
    EXPECT_TRUE(off.flag("G05") && off.flag("G05", "L2W"));
    for (const std::string& s : kSats) {
        if (s == "G05") continue;
        EXPECT_TRUE(on.flag(s) && on.flag(s, "L2W")) << s;
    }
    EXPECT_EQ(on.rf().settled_incumbent, off.rf().settled_incumbent);   // the rule's own set keeps it
    EXPECT_TRUE(on.rf().level.moves.empty());
    // The level is back at epoch 31: ten emissions of the wait, and the flag stands at the eleventh.
    on.epochs(31, 40, "G05", 0.02);
    EXPECT_FALSE(on.flag("G05"));
    EXPECT_EQ(on.O().told.size(), 1u);
    on.epoch(41, "G05", 0.02);
    EXPECT_TRUE(on.flag("G05") && on.flag("G05", "L2W"));
    EXPECT_TRUE(on.O().told.empty());
    const RingFixOpenLevelCounters& C = on.O().counters;
    EXPECT_EQ(C.by_free_links, 1);
    EXPECT_EQ(C.by_guard, 0);
    EXPECT_EQ(C.lowered, 1);
    EXPECT_EQ(C.raised, 1);
    EXPECT_EQ(C.sat_epochs, 15);
    EXPECT_EQ(C.kept_down, 15);
    EXPECT_NEAR(C.minutes, 12.5, 1e-9);
    EXPECT_EQ(on.rf().counters.settled_wait_held - off.rf().counters.settled_wait_held, 2 * 10);
    EXPECT_NE(ringFixOpenLevelRunEndText(on.O()).find("1 satellite(s) told open, 0 by a guard and 1 by their free links; 1 standing"),
              std::string::npos);
    EXPECT_EQ(on.rows({"level_open_on", "G05", "by=free_links flag_stood=1 n_free=6"}), 1);
    EXPECT_EQ(on.rows({"level_open_off", "G05", "cause=raised"}), 1);
    EXPECT_EQ(off.rows({"level_open"}), 0);
    EXPECT_EQ(off.O().counters.sat_epochs + static_cast<long long>(off.O().free_links.size() + off.O().agree_s.size()), 0);
}

TEST(RingFixOpenLevelSeam, AGuardsOpenSatellitesAreToldFromTheFirstMoveOnAndUntilTheyLeaveIt) {
    OpenRun r("guard");
    r.epochs(0, 11);
    r.guard({"G03", "G05"});
    r.epochs(12, 14);
    EXPECT_TRUE(r.flag("G03") && r.flag("G05"));
    r.moved(15, 0.0);
    r.epoch(15);
    EXPECT_FALSE(r.flag("G03") || r.flag("G05"));
    EXPECT_TRUE(r.flag("G01") && r.flag("G06"));
    // Another question replaces the guard an epoch later: G05 is open still, and no move has come since.
    r.epoch(16);
    r.guard({"G05", "G06"});
    r.epoch(17);
    EXPECT_FALSE(r.flag("G05"));
    EXPECT_TRUE(r.flag("G06"));                    // open anew, told only from the next move on
    EXPECT_EQ(r.O().word.count(Key(kFamily, "G03")), 0u);
    r.epochs(18, 27);
    EXPECT_TRUE(r.flag("G03"));
    r.rf().level.guards.clear();                   // the guard ends
    r.epochs(28, 37);
    EXPECT_FALSE(r.flag("G05"));
    r.epoch(38);
    EXPECT_TRUE(r.flag("G05"));
    EXPECT_EQ(r.O().counters.by_guard, 2);
    EXPECT_EQ(r.O().counters.raised, 2);
    EXPECT_EQ(r.rows({"level_open_on", "S100", "by=guard flag_stood=1"}), 2);
    EXPECT_EQ(r.rows({"level_open_off", "cause=raised by=guard"}), 2);
}

TEST(RingFixOpenLevelSeam, ASatelliteThatAGuardLetsGoStaysToldWhileItsFreeLinksStandOff) {
    OpenRun r("outlives");
    r.epochs(0, 11);
    r.guard({"G05"});
    r.moved(12, 0.0);
    r.epochs(12, 20, "G05", 0.25);
    r.rf().level.guards.clear();
    r.epochs(21, 45, "G05", 0.25);
    EXPECT_FALSE(r.flag("G05"));
    EXPECT_EQ(r.O().told.size(), 1u);
    r.epochs(46, 56, "G05", 0.05);
    EXPECT_TRUE(r.flag("G05"));
    EXPECT_EQ(r.O().counters.by_guard + r.O().counters.by_free_links, 1);   // one telling, not two
    EXPECT_EQ(r.rows({"level_open_on"}), 1);
}

TEST(RingFixOpenLevelSeam, ASatelliteThatLosesItsTiesOrLeavesTheTreeEndsItsTelling) {
    OpenRun r("ends");
    r.epochs(0, 11);
    r.guard({"G03", "G05"});
    r.moved(12, 0.0);
    r.epoch(12);
    ASSERT_EQ(r.O().told.size(), 2u);
    r.rf().level.guards.clear();
    r.untied = {"G03"};
    r.absent = {"G05"};
    r.epoch(13);
    EXPECT_TRUE(r.O().told.empty());
    EXPECT_FALSE(r.flag("G03") || r.flag("G05"));
    EXPECT_EQ(r.O().counters.untied, 1);
    EXPECT_EQ(r.O().counters.left, 1);
    EXPECT_EQ(r.O().counters.raised, 0);
    EXPECT_EQ(r.rows({"level_open_off", "G03", "cause=untied"}), 1);
    EXPECT_EQ(r.rows({"level_open_off", "G05", "cause=left"}), 1);
}

TEST(RingFixOpenLevelSeam, AStampedRecordOfASatelliteToldOpenCarriesNoIntegerFlag) {
    OpenRun r("stamp");
    r.epochs(0, 11);
    r.guard({"G05"});
    r.moved(12, 0.0);
    r.epoch(12);
    NetworkSolutionEpoch sol;
    for (const char* sat : {"G05", "G06"}) {
        NetworkSatSolution s;
        s.sat = sat;
        for (const char* sig : {"L1C", "L2W"}) s.phase_bias[sig] = NetworkPhaseBias{};
        sol.sats.push_back(s);
    }
    ringFixStampSettledFlags(sol, r.rf());
    for (const char* sig : {"L1C", "L2W"}) {
        EXPECT_FALSE(sol.sats[0].phase_bias.at(sig).signal_integer) << sig;
        EXPECT_EQ(sol.sats[0].phase_bias.at(sig).wide_lane_integer, 1) << sig;   // a held family's record still
        EXPECT_TRUE(sol.sats[1].phase_bias.at(sig).signal_integer) << sig;
    }
}

// ---- The key ----

TEST(RingFixOpenLevelKey, LoadsAndNeedsTheLevelAgreementAndTheSettledFlags) {
    const auto load = [](const std::string& tag, const std::string& ring) {
        return TestSupport::loadNetworkConfigCapturing(
            "rfok_" + tag,
            "    \"phase_leveling\": true,\n    \"shared_carry_full_cov\": true,\n    \"carry_conditional_coupling\": true,\n"
            "    \"ambiguity_vehicle\": \"float_kf\",\n    \"phase_datum_eq34\": true,\n    \"phase_datum_eq34_receiver\": \"AAAA\",\n"
            "    \"phase_datum_eq34_family\": \"pair\",\n    \"phase_datum_eq34_carry_shift\": true,\n"
            "    \"phase_datum_eq34_event_rows\": [\"kept\", \"returning\", \"rehost\", \"root\", \"slip\", \"merge_split\"],\n"
            "    \"disc_step_class_pairs\": [\"G:L1C/L2W\"],\n    \"ring_fix\": { \"enable\": true, \"pairs\": [\"G:L1C/L2W\"], " + ring + " },\n");
    };
    const TestSupport::LoadedConfig on =
        load("on", "\"settled_flags\": true, \"level_agreement\": true, \"open_level_unsettled\": true");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().ring_fix.open_level_unsettled);
    const TestSupport::LoadedConfig off = load("off", "\"settled_flags\": true, \"level_agreement\": true");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_FALSE(off.config.getNetworkConfig().ring_fix.open_level_unsettled);
    EXPECT_FALSE(load("alone", "\"settled_flags\": true, \"open_level_unsettled\": true").ok);
    EXPECT_FALSE(load("flags", "\"level_agreement\": true, \"open_level_unsettled\": true").ok);
}
