/**
 * @file test_wander_term.cpp
 * @brief The satellites' wander term: the network's token (products/WanderTerm, the emitter's stamp, the C record's
 *        wnd= token, the store's copy) and the user's carry variance (network.emit_wander_term,
 *        network.closed_loop.carry.wander_term).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/WanderTerm.hpp"
#include "realtime/PhaseCarry.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kStartS = 2400.0 * 604800.0 + 3600.0;
const char* const kMarks = "L1C:1:0:0|L2W:1:0:0|0";

/// A run of emissions 30 s apart: each satellite's level moves by a common step plus its own deviation.
struct Bed {
    WanderTerm term;
    std::map<std::string, double> level;
    double t_s = kStartS;
    bool   started = false;

    /// The next emission's samples (the first emission moves nothing).
    std::vector<WanderSample> next(const std::map<std::string, double>& dev, double common = 0.0) {
        if (started) t_s += kWanderStepS;
        started = true;
        std::vector<WanderSample> v;
        for (const auto& [sat, d] : dev) {
            auto it = level.find(sat);
            if (it == level.end()) it = level.emplace(sat, 100.0).first;
            else it->second += common + d;
            WanderSample s;
            s.sat     = sat;
            s.level_m = it->second;
            s.record  = 7;
            s.marks   = kMarks;
            v.push_back(s);
        }
        return v;
    }

    std::map<std::string, double> feed(const std::map<std::string, double>& dev, double common = 0.0) {
        const std::vector<WanderSample> v = next(dev, common);
        return term.update(t_s, v);
    }
};

/// Five GPS satellites whose deviations are symmetric about G03 (the median is 0 at every epoch), alternating in sign.
std::map<std::string, double> five(double big, double small, int k) {
    const double s = (k % 2 == 0) ? 1.0 : -1.0;
    return { { "G01", big * s }, { "G02", small * s }, { "G03", 0.0 }, { "G04", -small * s }, { "G05", -big * s } };
}

/// Eight GPS satellites, symmetric about 0 (the median of the eight is 0 at every epoch).
std::map<std::string, double> eight(int k) {
    const double s = (k % 2 == 0) ? 1.0 : -1.0;
    return { { "G01", 0.020 * s }, { "G02", 0.010 * s }, { "G03", 0.004 * s }, { "G04", 0.0 },
             { "G05", -0.004 * s }, { "G06", -0.010 * s }, { "G07", -0.020 * s }, { "G08", 0.0 } };
}

WanderSample& of(std::vector<WanderSample>& v, const std::string& sat) {
    for (WanderSample& s : v)
        if (s.sat == sat) return s;
    throw std::runtime_error("no sample of " + sat);
}

std::string readAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::size_t countOf(const std::string& hay, const std::string& needle) {
    std::size_t n = 0;
    for (std::size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) ++n;
    return n;
}

/// A GPS satellite with a clock and constant L1C / L2W phase biases.
NetworkSatSolution gpsSat(const std::string& sat, double c0) {
    NetworkSatSolution s;
    s.sat        = sat;
    s.has_clock  = true;
    s.clock_c0_m = c0;
    s.phase_bias["L1C"] = NetworkPhaseBias{ 0.31, true, 1 };
    s.phase_bias["L2W"] = NetworkPhaseBias{ -0.12, true, 1 };
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The term
// ---------------------------------------------------------------------------------------------------------------

TEST(WanderTerm, TheMedianAndThePairOfALevel) {
    EXPECT_DOUBLE_EQ(wanderMedian({}), 0.0);
    EXPECT_DOUBLE_EQ(wanderMedian({ 3.0, 1.0, 2.0 }), 2.0);
    EXPECT_DOUBLE_EQ(wanderMedian({ 4.0, 1.0, 3.0, 2.0 }), 2.5);

    WanderPairSignals p = wanderPair('G', { "L1C", "L2W", "L5Q" });
    EXPECT_EQ(p.s1, "L1C");
    EXPECT_EQ(p.s2, "L2W");
    p = wanderPair('G', { "L1C", "L5Q" });                         // no L2W: no level
    EXPECT_TRUE(p.s1.empty() && p.s2.empty());
    p = wanderPair('E', { "L1X", "L5X" });
    EXPECT_EQ(p.s1, "L1X");
    EXPECT_EQ(p.s2, "L5X");
    p = wanderPair('E', { "L1C", "L1X", "L5Q" });                  // the first of each band's list
    EXPECT_EQ(p.s1, "L1C");
    EXPECT_EQ(p.s2, "L5Q");
    p = wanderPair('C', { "L2I", "L6I" });                         // other constellations have none
    EXPECT_TRUE(p.s1.empty() && p.s2.empty());
}

// Ten kept steps give the token: the rms of each satellite's steps less the constellation's median, whatever the
// common step.  A satellite whose steps equal the median gives none (a token is positive).
TEST(WanderTerm, TheTokenIsTheRmsOfTheStepsLessTheConstellationsMedian) {
    Bed b;
    for (int k = 0; k < 10; ++k)
        EXPECT_TRUE(b.feed(five(0.020, 0.003, k), 0.5 + 0.1 * k).empty()) << "emission " << k;   // 9 steps
    const std::map<std::string, double> tok = b.feed(five(0.020, 0.003, 10), 1.5);
    ASSERT_EQ(tok.size(), 4u);
    EXPECT_NEAR(tok.at("G01"), 0.020, 1e-9);
    EXPECT_NEAR(tok.at("G02"), 0.003, 1e-9);
    EXPECT_NEAR(tok.at("G04"), 0.003, 1e-9);
    EXPECT_NEAR(tok.at("G05"), 0.020, 1e-9);
    EXPECT_EQ(tok.count("G03"), 0u);

    const WanderCounters& c = b.term.counters();
    EXPECT_EQ(c.epochs, 11);
    EXPECT_EQ(c.samples, 55);
    EXPECT_EQ(c.first, 5);
    EXPECT_EQ(c.kept, 50);
    EXPECT_EQ(c.tokens, 4);
    EXPECT_NEAR(c.max_token_m, 0.020, 1e-9);
    EXPECT_NEAR(c.last_token_m.at("G02"), 0.003, 1e-9);
}

// A step under a declaration, across a change of marks, across a record change without its step or over a gap is not
// formed; the next step after each is (a mark change compares against the new marks).
TEST(WanderTerm, StepsTheWireDeclaresAreLeftOut) {
    Bed b;
    b.feed(eight(0));
    std::vector<WanderSample> v = b.next(eight(1));
    of(v, "G01").declared = true;
    of(v, "G02").marks    = "L1C:0:0:0|L2W:1:0:0|0";
    of(v, "G04").record   = 8;                                   // a record change without a known step
    of(v, "G04").level_m += 0.25;
    v.erase(v.begin() + 5);                                      // G06 absent at this emission
    b.term.update(b.t_s, v);
    const WanderCounters& c = b.term.counters();
    EXPECT_EQ(c.declared, 1);
    EXPECT_EQ(c.marks, 1);
    EXPECT_EQ(c.record_unknown, 1);
    EXPECT_EQ(c.kept, 4);                                        // G03, G05, G07, G08

    std::vector<WanderSample> w = b.next(eight(2));
    of(w, "G02").marks  = "L1C:0:0:0|L2W:1:0:0|0";               // the new marks hold: a step again
    of(w, "G04").record = 8;
    of(w, "G04").level_m += 0.25;
    b.term.update(b.t_s, w);
    EXPECT_EQ(c.gap, 1);                                         // G06: 60 s since its last emission
    EXPECT_EQ(c.kept, 4 + 7);
    EXPECT_EQ(c.declared, 1);
    EXPECT_EQ(c.marks, 1);
    EXPECT_EQ(c.record_unknown, 1);
}

// A record change with its step is read across: the level's move less the record's step.
TEST(WanderTerm, AStepIsReadAcrossARecordChange) {
    Bed b;
    for (int k = 0; k < 11; ++k) {
        std::vector<WanderSample> v = b.next(eight(k));
        if (k >= 3) {
            of(v, "G05").record   = 8;
            of(v, "G05").level_m += 0.25;                        // the clock moves by the record's step
        }
        if (k == 3) of(v, "G05").record_step_m = 0.25;
        const std::map<std::string, double> tok = b.term.update(b.t_s, v);
        if (k == 10) {
            ASSERT_EQ(tok.count("G05"), 1u);
            EXPECT_NEAR(tok.at("G05"), 0.004, 1e-9);
            EXPECT_NEAR(tok.at("G01"), 0.020, 1e-9);
        }
    }
    EXPECT_EQ(b.term.counters().rebased, 1);
    EXPECT_EQ(b.term.counters().record_unknown, 0);
}

TEST(WanderTerm, FewerThanFourSatellitesGiveNoToken) {
    Bed b;
    for (int k = 0; k < 20; ++k) {
        const double s = (k % 2 == 0) ? 1.0 : -1.0;
        EXPECT_TRUE(b.feed({ { "E11", 0.01 * s }, { "E12", 0.0 }, { "E13", -0.01 * s } }).empty());
    }
    EXPECT_EQ(b.term.counters().kept, 0);
    EXPECT_EQ(b.term.counters().few_sats, 3 * 19);
}

// The token reads the steps of the trailing 30 minutes only.
TEST(WanderTerm, OldStepsLeaveTheWindow) {
    Bed b;
    std::map<std::string, double> tok;
    for (int k = 0; k <= 120; ++k) {
        tok = b.feed(five(k <= 60 ? 0.020 : 0.002, 0.001, k));
        if (k == 90)
            EXPECT_NEAR(tok.at("G01"), std::sqrt((30 * 0.020 * 0.020 + 30 * 0.002 * 0.002) / 60.0), 1e-9);
    }
    EXPECT_NEAR(tok.at("G01"), 0.002, 1e-9);
    EXPECT_NEAR(tok.at("G05"), 0.002, 1e-9);
}

// ---------------------------------------------------------------------------------------------------------------
// The producer: the emitter's stamp on the solution and the store
// ---------------------------------------------------------------------------------------------------------------

TEST(WanderTermEmitter, TheStampReachesTheRecordAndTheStoreOnlyWhenArmed) {
    SsrCorrectionStore    store, store_off;
    NetworkProductEmitter armed, off;
    armed.armWanderTerm();
    EXPECT_TRUE(armed.wanderTermArmed());
    EXPECT_FALSE(off.wanderTermArmed());

    std::map<std::string, double> clock = { { "G01", 1.0 }, { "G02", 2.0 }, { "G03", 3.0 }, { "G04", 4.0 },
                                            { "G05", 5.0 } };
    NetworkSolutionEpoch last, last_off;
    for (int k = 0; k <= 10; ++k) {
        if (k > 0)
            for (const auto& [sat, d] : five(0.020, 0.003, k)) clock[sat] += 0.01 + d;
        NetworkSolutionEpoch sol;
        sol.epoch_time = GnssTime{ 2400, 3600.0 + 30.0 * k };
        sol.iod_ssr    = 3;
        for (const auto& [sat, c0] : clock) sol.sats.push_back(gpsSat(sat, c0));
        NetworkSolutionEpoch sol_off = sol;
        armed.emitToStore(sol, store);
        armed.stampWanderTerm(sol, store, false, {}, {});
        off.emitToStore(sol_off, store_off);
        off.stampWanderTerm(sol_off, store_off, false, {}, {});
        last = sol;
        last_off = sol_off;
    }
    for (const NetworkSatSolution& s : last.sats) {
        const double want = s.sat == "G01" || s.sat == "G05" ? 0.020 : s.sat == "G03" ? 0.0 : 0.003;
        EXPECT_NEAR(s.wander_m, want, 1e-9) << s.sat;
        EXPECT_NEAR(store.getClockWander(s.sat), want, 1e-9) << s.sat;
    }
    for (const NetworkSatSolution& s : last_off.sats) {
        EXPECT_EQ(s.wander_m, 0.0);
        EXPECT_EQ(store_off.getClockWander(s.sat), 0.0);
    }
    EXPECT_EQ(armed.wanderCounters().kept, 50);
    EXPECT_EQ(off.wanderCounters().epochs, 0);

    // A global datum change declares every satellite: no step kept at that emission.
    for (const auto& [sat, d] : five(0.020, 0.003, 11)) clock[sat] += d;
    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{ 2400, 3600.0 + 30.0 * 11 };
    sol.iod_ssr    = 3;
    for (const auto& [sat, c0] : clock) sol.sats.push_back(gpsSat(sat, c0));
    armed.emitToStore(sol, store);
    armed.stampWanderTerm(sol, store, true, {}, {});
    EXPECT_EQ(armed.wanderCounters().declared, 5);
    EXPECT_EQ(armed.wanderCounters().kept, 50);
}

TEST(WanderTermStore, TheTokenNeedsAClockRecord) {
    SsrCorrectionStore store;
    store.setClockWander("G01", 0.01);                           // no clock record: nothing happens
    EXPECT_EQ(store.getClockWander("G01"), 0.0);
    EXPECT_EQ(store.getClockWander("G02"), 0.0);
}

// ---------------------------------------------------------------------------------------------------------------
// The wire
// ---------------------------------------------------------------------------------------------------------------

TEST(WanderTermWire, TheTokenRoundTripsAndAWireWithoutTheKeyIsUnchanged) {
    const std::string path = (gnss_test::tempDir() / "wander_wire_on.txt").string();
    const std::string path_off = (gnss_test::tempDir() / "wander_wire_off.txt").string();
    std::filesystem::remove(path);
    std::filesystem::remove(path_off);

    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{ 2400, 3600.0 };
    sol.iod_ssr    = 3;
    sol.sats.push_back(gpsSat("G01", 12.5));
    sol.sats.push_back(gpsSat("G02", -8.75));
    NetworkSolutionEpoch sol_off = sol;
    sol.sats[0].wander_m = 0.0123;

    SbasisContract c;
    c.present     = true;
    c.wander_term = true;
    SbasisContract c_off;
    c_off.present = true;
    {
        NetworkProductWriter w(path, c);
        ASSERT_TRUE(w.good());
        w.write(sol);
        NetworkProductWriter w_off(path_off, c_off);
        ASSERT_TRUE(w_off.good());
        w_off.write(sol_off);
    }

    const std::string on = readAll(path);
    EXPECT_EQ(countOf(on, "[,wnd=<m>]"), 1u);                    // the legend's C line
    EXPECT_EQ(countOf(on, "[,wnd=1]"), 1u);                      // the legend's S line
    EXPECT_EQ(countOf(on, ",wnd=0.0123"), 1u);                   // G01's record only
    std::size_t s_lines = 0;
    for (std::size_t p = 0; p < on.size();) {
        const std::size_t e = on.find('\n', p);
        const std::string line = on.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (line.rfind("S,", 0) == 0) {
            ++s_lines;
            EXPECT_NE(line.find(",wnd=1"), std::string::npos) << line;
        }
        p = e == std::string::npos ? on.size() : e + 1;
    }
    EXPECT_EQ(s_lines, 1u);
    EXPECT_EQ(readAll(path_off).find("wnd"), std::string::npos);

    bool ok = false;
    SbasisContract parsed;
    const std::vector<NetworkProductRecord> recs = NetworkProductReader::read(path, &parsed, &ok);
    ASSERT_TRUE(ok);
    ASSERT_EQ(recs.size(), 1u);
    EXPECT_TRUE(parsed.wander_term);
    ASSERT_EQ(recs[0].epoch.sats.size(), 2u);
    EXPECT_DOUBLE_EQ(recs[0].epoch.sats[0].wander_m, 0.0123);
    EXPECT_EQ(recs[0].epoch.sats[1].wander_m, 0.0);

    SbasisContract parsed_off;
    NetworkProductReader::read(path_off, &parsed_off, &ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(parsed_off.wander_term);

    // The replay's emission carries the wire's token into the store's clock record.
    SsrCorrectionStore    store;
    NetworkProductEmitter replay;
    replay.emitToStore(recs[0].epoch, store);
    EXPECT_DOUBLE_EQ(store.getClockWander("G01"), 0.0123);
    EXPECT_EQ(store.getClockWander("G02"), 0.0);
}

// ---------------------------------------------------------------------------------------------------------------
// The user's carry and the keys
// ---------------------------------------------------------------------------------------------------------------

// The variance is the token's excess over the floor, in quadrature, times the span over 30 s.
TEST(WanderTermCarry, TheVarianceIsTheTokensExcessOverTheFloorTimesTheSpanOverThirtySeconds) {
    UserCarryConfig cfg;
    EXPECT_DOUBLE_EQ(cfg.wander_floor_m, 0.002);
    EXPECT_EQ(carryWanderVariance(cfg, 0.01, 30.0), 0.0);       // key off
    cfg.wander_term = true;
    EXPECT_EQ(carryWanderVariance(cfg, 0.0, 30.0), 0.0);        // no token
    EXPECT_EQ(carryWanderVariance(cfg, std::nan(""), 30.0), 0.0);
    EXPECT_EQ(carryWanderVariance(cfg, 0.0015, 30.0), 0.0);     // under the floor
    EXPECT_EQ(carryWanderVariance(cfg, 0.002, 30.0), 0.0);      // at the floor
    const double excess = 0.01 * 0.01 - 0.002 * 0.002;
    EXPECT_NEAR(carryWanderVariance(cfg, 0.01, 30.0), excess, 1e-15);
    EXPECT_NEAR(carryWanderVariance(cfg, 0.01, 15.0), 0.5 * excess, 1e-15);
    EXPECT_NEAR(carryWanderVariance(cfg, 0.01, -5.0), excess / 6.0, 1e-15);   // a span back from a later anchor
    cfg.wander_floor_m = 0.0;                                    // no floor: the bare token
    EXPECT_NEAR(carryWanderVariance(cfg, 0.01, 30.0), 1.0e-4, 1e-15);
}

TEST(WanderTermConfig, BothKeysAreOffByDefaultAndLoad) {
    using TestSupport::loadNetworkConfigCapturing;
    // The carry's settings exist only with a closed_loop object (null without one), so the default case gives an
    // empty one.
    const auto def = loadNetworkConfigCapturing("wnd_default", "    \"closed_loop\": {},\n");
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_FALSE(def.config.getNetworkConfig().emit_wander_term);
    ASSERT_TRUE(def.config.getNetworkConfig().closed_loop.carry);
    EXPECT_FALSE(def.config.getNetworkConfig().closed_loop.carry->wander_term);
    EXPECT_DOUBLE_EQ(def.config.getNetworkConfig().closed_loop.carry->wander_floor_m, 0.002);

    const auto on = loadNetworkConfigCapturing(
        "wnd_on", "    \"emit_wander_term\": true,\n"
                  "    \"closed_loop\": { \"carry\": { \"wander_term\": true, \"wander_floor_m\": 0.003 } },\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().emit_wander_term);
    ASSERT_TRUE(on.config.getNetworkConfig().closed_loop.carry);
    EXPECT_TRUE(on.config.getNetworkConfig().closed_loop.carry->wander_term);
    EXPECT_DOUBLE_EQ(on.config.getNetworkConfig().closed_loop.carry->wander_floor_m, 0.003);

    bool refused = false;
    try {
        refused = !loadNetworkConfigCapturing(
                       "wnd_neg", "    \"closed_loop\": { \"carry\": { \"wander_floor_m\": -0.001 } },\n").ok;
    } catch (const std::exception&) {
        refused = true;
    }
    EXPECT_TRUE(refused);
}
