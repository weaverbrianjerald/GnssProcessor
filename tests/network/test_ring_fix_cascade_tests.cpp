/**
 * @file test_ring_fix_cascade_tests.cpp
 * @brief The cascade's own tests and the wire of a held third signal (card GL5C): the odds gate without the fraction
 *        bound (network.ring_fix.cascade_gate "odds"), the keys' loader, and the emitter's one-signal family of a
 *        deciding cascade's third signal (NetworkProductEmitter::setUnsettledThirdSignals).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/RingFix.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p extra ring_fix members (each ending with ",\n"); the ring fix itself
/// stays off (it needs the eq34 chain), and its keys are read and checked all the same.
std::string configText(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
          "    \"ring_fix\": {\n"
        + extra +
          "      \"enable\": false\n"
          "    },\n"
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path p = gnss_test::tempDir() / ("rfct_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(extra);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

const char* const kCascade =
    "      \"pairs\": [ \"G:L1C/L2W\" ],\n"
    "      \"cascade\": [ \"G:L1C/L2W>L5Q\" ],\n";

/// One emission: G05 with L1C, L2W (flagged, a held family) and L5Q flagged @p l5_flag.
NetworkSolutionEpoch emission(int k, bool l5_flag) {
    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{2313, 259200.0 + 30.0 * k};
    NetworkSatSolution s;
    s.sat = "G05";
    s.has_clock = true;
    s.clock_c0_m = 1.0;
    s.phase_bias["L1C"] = NetworkPhaseBias{1.0, true, 1};
    s.phase_bias["L2W"] = NetworkPhaseBias{2.0, true, 1};
    s.phase_bias["L5Q"] = NetworkPhaseBias{3.0, l5_flag, l5_flag ? 1 : 0};
    sol.sats.push_back(s);
    return sol;
}

}  // namespace

// ---------------------------------------------------------------------------
// The gate
// ---------------------------------------------------------------------------

TEST(RingFixCascadeTests, TheOddsGateHasNoFractionBound) {
    // A float difference 0.15 cycle off an integer with a formal sigma of 0.02 cycle: the frozen gate refuses it for
    // the fraction, the odds form decides it (its log-odds, (1 - 0.3) / (2 * 0.0004) = 875, far above ln 1e6).
    const double q11 = 0.0002, q22 = 0.0002, q12 = 0.0;   // var 4e-4, sigma 0.02
    const RingFixCascadeGate frozen = ringFixCascadeGate(5.15, 1.0, q11, q12, q22, 1.0);
    const RingFixCascadeGate odds = ringFixCascadeGate(5.15, 1.0, q11, q12, q22, 1.0, false);
    ASSERT_TRUE(frozen.valid && odds.valid);
    EXPECT_FALSE(frozen.pass);
    EXPECT_TRUE(odds.pass);
    EXPECT_EQ(odds.d, 4);
    // A fraction near one half with a sigma of 0.1 cycle has no odds ((1 - 0.98) / 0.02 = 1): refused.  (With a
    // sigma of 0.02 the odds alone would pass it, a float 25 sigma off any integer: the integer-consistency test that
    // would refuse it is card GL5C's open point, not this gate.)
    const RingFixCascadeGate half = ringFixCascadeGate(5.49, 1.0, 0.005, 0.0, 0.005, 1.0, false);
    EXPECT_FALSE(half.pass);
    // A wide sigma has no odds either, whatever its fraction.
    const RingFixCascadeGate wide = ringFixCascadeGate(5.02, 1.0, 0.2, 0.0, 0.2, 1.0, false);
    EXPECT_FALSE(wide.pass);
}

// ---------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------

TEST(RingFixCascadeTests, TheKeysDefaultOffAndNeedACascade) {
    Loaded off("off", kCascade);
    ASSERT_TRUE(off.ok);
    const auto& rf = off.cfg.getNetworkConfig().ring_fix;
    EXPECT_EQ(rf.cascade_gate, "fraction");
    EXPECT_FALSE(rf.cascade_settle_test);
    EXPECT_FALSE(rf.cascade_postfit_monitor);
    Loaded on("on", std::string(kCascade) + "      \"cascade_gate\": \"odds\",\n      \"cascade_settle_test\": true,\n"
                                            "      \"cascade_postfit_monitor\": true,\n");
    ASSERT_TRUE(on.ok);
    const auto& r2 = on.cfg.getNetworkConfig().ring_fix;
    EXPECT_EQ(r2.cascade_gate, "odds");
    EXPECT_TRUE(r2.cascade_settle_test);
    EXPECT_TRUE(r2.cascade_postfit_monitor);
    EXPECT_FALSE(Loaded("bad", std::string(kCascade) + "      \"cascade_gate\": \"sigma\",\n").ok);
    // The integer-consistency test's level: 0 (off) by default, a level in (0, 1), and it needs a cascade.
    EXPECT_DOUBLE_EQ(rf.cascade_consistency_alpha, 0.0);
    Loaded lev("alpha", std::string(kCascade) + "      \"cascade_consistency_alpha\": 0.001,\n");
    ASSERT_TRUE(lev.ok);
    EXPECT_DOUBLE_EQ(lev.cfg.getNetworkConfig().ring_fix.cascade_consistency_alpha, 0.001);
    EXPECT_FALSE(Loaded("alpha1", std::string(kCascade) + "      \"cascade_consistency_alpha\": 1.5,\n").ok);
    EXPECT_FALSE(Loaded("alphanc", "      \"pairs\": [ \"G:L1C/L2W\" ],\n"
                                   "      \"cascade_consistency_alpha\": 0.001,\n").ok);
    EXPECT_FALSE(Loaded("nocascade", "      \"pairs\": [ \"G:L1C/L2W\" ],\n      \"cascade_settle_test\": true,\n").ok);
}

// ---------------------------------------------------------------------------
// The wire: a deciding cascade's third signal is a held family of one
// ---------------------------------------------------------------------------

TEST(RingFixCascadeTests, AFlaggedThirdSignalStopsSteppingAfterItsSettlingStep) {
    NetworkProductEmitter em(0.05);
    em.setUnsettledSteps({"G:L1C/L2W"});
    em.setUnsettledStepsUnheld(true);
    em.setUnsettledThirdSignals({"G:L1C/L2W>L5Q"});
    SsrCorrectionStore store;
    std::vector<int> counter;
    // Three unflagged emissions, then five flagged ones.
    for (int k = 0; k < 8; ++k) {
        em.emitToStore(emission(k, k >= 3), store);
        counter.push_back(store.getPhaseBias("G05", "L5Q")->discontinuity_counter);
    }
    // Unflagged: it steps at each emission after the first sighting; at the first flagged emission it steps once more
    // (the settling step); flagged after that, it stays.
    EXPECT_LT(counter[0], counter[1]);
    EXPECT_LT(counter[1], counter[2]);
    EXPECT_LT(counter[2], counter[3]);
    EXPECT_EQ(counter[3], counter[4]);
    EXPECT_EQ(counter[4], counter[7]);
    ASSERT_EQ(em.unsettledStepCounts().count("G:L5Q (cascade)"), 1u);
}

TEST(RingFixCascadeTests, WithoutTheCascadeTheThirdSignalStepsAsNoHeldFamily) {
    NetworkProductEmitter em(0.05);
    em.setUnsettledSteps({"G:L1C/L2W"});
    em.setUnsettledStepsUnheld(true);
    SsrCorrectionStore store;
    int prev = -1;
    for (int k = 0; k < 6; ++k) {
        em.emitToStore(emission(k, true), store);
        const int c = store.getPhaseBias("G05", "L5Q")->discontinuity_counter;
        if (k >= 1) EXPECT_GT(c, prev) << "emission " << k;   // flagged or not, a signal of no held family steps
        prev = c;
    }
}
