/**
 * @file test_clock_anchor_q_class.cpp
 * @brief The satellite clock anchor's rate classes by block or by satellite (network.clock_anchor_q_classes;
 *        network/solve/ClockAnchorQClass).
 *
 * The loader reads the list, refuses a malformed or repeated entry and refuses the key without the anchor; the rate
 * of a satellite is its list's, else its block's, else network.clock_anchor_q, so with no class every satellite keeps
 * the one rate.  The anchored fold and the pinned pivot's walk in the pivot frame take the satellite's own rate, and
 * a block class that covers no satellite is a warning at setup.
 */

#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"   // the run the setup builder takes
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockAnchorQClass.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "../support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p extra network members (each ending with ",\n").
std::string configText(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"filter\": { \"process_noise\": { \"sat_clock_q\": 1e-3 } },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// A loaded network configuration (the file removed after the load).
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path p = gnss_test::tempDir() / ("ctaqc_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(extra);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

/// The anchor armed at the narrow default rate.
const char* const kAnchor =
    "    \"clock_temporal_anchor\": true,\n"
    "    \"clock_anchor_q\": 2.9e-8,\n"
    "    \"clock_anchor_max_gap_s\": 120.0,\n";

/// Two classes: G02 named at 2e-5, and GPS Block IIR at 6e-5.
const char* const kClasses =
    "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G02\" ], \"q\": 2e-5 }, "
    "{ \"system\": \"G\", \"block\": \"BLOCK IIR\", \"q\": 6e-5 } ],\n";

}  // namespace

// ---------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------

TEST(ClockAnchorQClassLoader, DefaultIsEmpty) {
    Loaded L("default", kAnchor);
    ASSERT_TRUE(L.ok);
    EXPECT_TRUE(L.cfg.getNetworkConfig().clock_anchor_q_classes.empty());
}

TEST(ClockAnchorQClassLoader, ParsesABlockAndAListClass) {
    Loaded L("both", std::string(kAnchor) + kClasses);
    ASSERT_TRUE(L.ok);
    const auto& c = L.cfg.getNetworkConfig().clock_anchor_q_classes;
    ASSERT_EQ(c.size(), 2u);
    ASSERT_EQ(c[0].sats.size(), 1u);
    EXPECT_EQ(c[0].sats[0], "G02");
    EXPECT_TRUE(c[0].block.empty());
    EXPECT_DOUBLE_EQ(c[0].q_m2ps, 2e-5);
    EXPECT_EQ(c[1].system, 'G');
    EXPECT_EQ(c[1].block, "BLOCK IIR");
    EXPECT_TRUE(c[1].sats.empty());
    EXPECT_DOUBLE_EQ(c[1].q_m2ps, 6e-5);
}

TEST(ClockAnchorQClassLoader, RefusesAMalformedOrRepeatedEntry) {
    const std::string a(kAnchor);
    EXPECT_FALSE(Loaded("noq", a + "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G02\" ] } ],\n").ok);
    EXPECT_FALSE(Loaded("zeroq", a + "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G02\" ], \"q\": 0 } ],\n").ok);
    EXPECT_FALSE(Loaded("both", a + "    \"clock_anchor_q_classes\": [ { \"system\": \"G\", \"block\": \"BLOCK IIR\", "
                                    "\"sats\": [ \"G02\" ], \"q\": 1e-5 } ],\n").ok);
    EXPECT_FALSE(Loaded("nosys", a + "    \"clock_anchor_q_classes\": [ { \"block\": \"BLOCK IIR\", \"q\": 1e-5 } ],\n")
                     .ok);
    EXPECT_FALSE(Loaded("badsat", a + "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G2\" ], \"q\": 1e-5 } ],\n").ok);
    EXPECT_FALSE(Loaded("emptylist", a + "    \"clock_anchor_q_classes\": [ { \"sats\": [ ], \"q\": 1e-5 } ],\n").ok);
    EXPECT_FALSE(Loaded("satwice", a + "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G02\" ], \"q\": 1e-5 }, "
                                       "{ \"sats\": [ \"E19\", \"G02\" ], \"q\": 2e-5 } ],\n").ok);
    EXPECT_FALSE(Loaded("blocktwice", a + "    \"clock_anchor_q_classes\": [ "
                                          "{ \"system\": \"G\", \"block\": \"BLOCK IIR\", \"q\": 1e-5 }, "
                                          "{ \"system\": \"G\", \"block\": \"BLOCK IIR\", \"q\": 2e-5 } ],\n").ok);
    EXPECT_FALSE(Loaded("notarray", a + "    \"clock_anchor_q_classes\": { },\n").ok);
}

TEST(ClockAnchorQClassLoader, RefusesTheClassesWithoutTheAnchor) {
    EXPECT_FALSE(Loaded("noanchor", kClasses).ok);
}

// ---------------------------------------------------------------------------
// The per-satellite rate
// ---------------------------------------------------------------------------

TEST(ClockAnchorQClassRate, AListBeforeABlockBeforeTheDefault) {
    const double q0 = 2.9e-8;
    const std::vector<NetworkClockQClass> classes{{'G', "", {"G02", "E19"}, 2e-5}, {'G', "BLOCK IIR", {}, 6e-5}};
    net::SatTable sats;
    net::put(sats, *net::satIdKey("G02"), &net::SatelliteState::block) = "BLOCKIIR";   // named and of the block
    net::put(sats, *net::satIdKey("G03"), &net::SatelliteState::block) = "BLOCKIIR";
    net::put(sats, *net::satIdKey("G04"), &net::SatelliteState::block) = "BLOCKIIF";
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "G02", q0), 2e-5);    // the list wins over the block
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "E19", q0), 2e-5);    // named, no block needed
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "G03", q0), 6e-5);    // "BLOCK IIR" matches "BLOCKIIR"
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "G04", q0), q0);      // another block
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "G05", q0), q0);      // no resolved block
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "E03", q0), q0);      // another constellation
    EXPECT_DOUBLE_EQ(networkClockAnchorQ(classes, sats, "", q0), q0);
}

TEST(ClockAnchorQClassRate, NoClassIsTheDefaultEverywhere) {
    net::SatTable sats;
    net::put(sats, *net::satIdKey("G03"), &net::SatelliteState::block) = "BLOCKIIR";
    EXPECT_DOUBLE_EQ(networkClockAnchorQ({}, sats, "G03", 2.9e-8), 2.9e-8);
}

// ---------------------------------------------------------------------------
// The readers: the anchored fold and the pinned pivot's walk
// ---------------------------------------------------------------------------

TEST(ClockAnchorQClassFold, AnAnchoredClockFoldsAtItsOwnRate) {
    Loaded L("fold", std::string(kAnchor) + kClasses);
    ASSERT_TRUE(L.ok);
    NetworkRunContext ctx(L.cfg, L.cfg.getNetworkConfig());
    ASSERT_TRUE(ctx.knobs.cta_on);
    ASSERT_EQ(ctx.knobs.cta_q_classes.size(), 2u);
    net::putSat(ctx.entities, "G03", &net::SatelliteState::block) = "BLOCKIIR";
    const double now = 100000.0, dt = 30.0;
    for (const char* s : {"G01", "G02", "G03"}) {
        ctx.carry.clk_anchor.sat[s].anchored = true;
        ctx.carry.clk_anchor.sat[s].t_last   = now - dt;
    }
    const auto fold = [&](const char* s) { return clockAnchorFoldDecide(ctx, s, 1e-3, dt, now); };
    // G01: no class, the anchor's own rate.
    EXPECT_TRUE(fold("G01").anchored);
    EXPECT_DOUBLE_EQ(fold("G01").inc_m2, ctx.knobs.cta_q * dt);
    EXPECT_DOUBLE_EQ(fold("G01").rate_m2ps, ctx.knobs.cta_q);
    // G02: named at 2e-5.  G03: Block IIR at 6e-5.
    EXPECT_DOUBLE_EQ(fold("G02").inc_m2, 2e-5 * dt);
    EXPECT_DOUBLE_EQ(fold("G02").rate_m2ps, 2e-5);
    EXPECT_DOUBLE_EQ(fold("G02").var_eff, 1e-3 + 2e-5 * dt);
    EXPECT_DOUBLE_EQ(fold("G03").inc_m2, 6e-5 * dt);
    // A LOOSE clock of a class folds at the legacy rate, as without the classes.
    ctx.carry.clk_anchor.sat["G02"].anchored = false;
    EXPECT_FALSE(fold("G02").anchored);
    EXPECT_DOUBLE_EQ(fold("G02").inc_m2, ctx.params.q(SharedParamKind::Clock) * dt);
}

TEST(ClockAnchorQClassPivot, ThePinnedPivotsWalkIsItsOwnClassRate) {
    Loaded L("pivot", std::string(kAnchor) + kClasses
                          + "    \"shared_carry_full_cov\": true,\n"
                            "    \"clock_pivot_frame_q\": true,\n");
    ASSERT_TRUE(L.ok);
    NetworkRunContext ctx(L.cfg, L.cfg.getNetworkConfig());
    ASSERT_TRUE(ctx.knobs.pfq_on);
    net::putSat(ctx.entities, "G03", &net::SatelliteState::block) = "BLOCKIIR";
    CarryPrior ck;
    ck.kind  = SharedParamKind::Clock;
    ck.sat   = "G05";
    ck.value = 0.0;
    ck.var   = 1e-3;
    ck.fold.disposition  = CarryDisposition::Anchored;
    ck.fold.dt_applied_s = 30.0;
    ck.fold.q_applied_m2 = ctx.knobs.cta_q * 30.0;
    ctx.carry.prev_carry.push_back(ck);
    const auto pivot = [&](const char* s) {
        net::put(ctx.entities.constellations, System::GPS, &net::ConstellationState::pfq_pivot) = s;
        ctx.carry.prev_carry[0].fold.q_applied_m2 = ctx.knobs.cta_q * 30.0;
        networkCarryPivotFrame(ctx);
        return ctx.carry.prev_carry[0].fold;
    };
    // The pinned pivot of Block IIR: G05 inherits the class's walk.
    CarryFoldDecision d = pivot("G03");
    EXPECT_DOUBLE_EQ(d.pfq_rate_m2ps, 6e-5);
    EXPECT_DOUBLE_EQ(d.pfq_add_m2, 6e-5 * 30.0);
    EXPECT_DOUBLE_EQ(d.q_applied_m2, ctx.knobs.cta_q * 30.0 + 6e-5 * 30.0);
    // The pinned pivot named in a list.
    d = pivot("G02");
    EXPECT_DOUBLE_EQ(d.pfq_rate_m2ps, 2e-5);
    // A pivot of no class: the anchor's own rate, as without the classes.
    d = pivot("G01");
    EXPECT_DOUBLE_EQ(d.pfq_rate_m2ps, ctx.knobs.cta_q);
}

// ---------------------------------------------------------------------------
// The setup builder
// ---------------------------------------------------------------------------

TEST(ClockAnchorQClassArm, ABlockThatCoversNoSatelliteIsAWarning) {
    Loaded L("arm", std::string(kAnchor)
                        + "    \"clock_anchor_q_classes\": [ { \"sats\": [ \"G27\" ], \"q\": 2e-5 }, "
                          "{ \"system\": \"G\", \"block\": \"BLOCK NOSUCH\", \"q\": 6e-5 } ],\n");
    ASSERT_TRUE(L.ok);
    std::ostringstream text;
    auto log = std::make_shared<spdlog::logger>("ctaqc_arm", std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    log->set_level(spdlog::level::info);
    auto fx = std::make_unique<NetworkTestRun>(L.cfg, log);
    networkClockAnchorQClassArm(fx->run());
    log->flush();
    const std::string out = text.str();
    EXPECT_NE(out.find("satellites G27: q 2e-05"), std::string::npos) << out;
    EXPECT_NE(out.find("'BLOCK NOSUCH' covers NO satellite"), std::string::npos) << out;
}
