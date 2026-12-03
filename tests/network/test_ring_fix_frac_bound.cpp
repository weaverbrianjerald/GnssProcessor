/**
 * @file test_ring_fix_frac_bound.cpp
 * @brief The ring fix gate's bound on the fraction of the ionosphere-free N1 as a key (network.ring_fix.max_frac_cyc;
 *        card RFB).
 *
 * RingFixFracBound: the default argument is the frozen 0.20 and gives the same reading as before; a float at a
 * fraction of 0.30 with a tiny sigma fails both gates at the default and passes the odds gate with no bound (0.5); the
 * sigma gate keeps its own sigma bound with the fraction bound lifted; the loader's default and its
 * range.
 */
#include "network/ar/RingFix.hpp"
#include "ConfigLoadCapture.hpp"
#include "config/NetworkConfigTypes.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <string>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.19029367279836487;
constexpr double kL2 = 0.24421021342456825;

/// A float whose ionosphere-free N1 sits @p d cycles above 10, with f1 - f2 = 3 (so n_if = f1), at variance @p v on
/// both bands and covariance 0.9 v.
RingFixGate gateAt(double d, double v, double max_frac) {
    const double f1 = 10.0 + d;
    return ringFixGate(f1, f1 - 3.0, v, 0.9 * v, v, kL1, kL2, 1.0, max_frac);
}

}  // namespace

TEST(RingFixFracBound, DefaultArgumentIsTheFrozenBound) {
    EXPECT_DOUBLE_EQ(kRingFixMaxFracCyc, 0.20);
    const RingFixGate a = ringFixGate(10.15, 7.15, 1e-6, 0.0, 1e-6, kL1, kL2);
    const RingFixGate b = ringFixGate(10.15, 7.15, 1e-6, 0.0, 1e-6, kL1, kL2, 1.0, kRingFixMaxFracCyc);
    EXPECT_EQ(a.pass, b.pass);
    EXPECT_EQ(a.pass_odds, b.pass_odds);
    EXPECT_DOUBLE_EQ(a.frac_if, b.frac_if);
    EXPECT_DOUBLE_EQ(a.log_odds_if, b.log_odds_if);
}

TEST(RingFixFracBound, FractionAboveTheFrozenBoundPassesTheOddsWithNoBound) {
    const RingFixGate frozen = gateAt(0.30, 1e-6, kRingFixMaxFracCyc);
    const RingFixGate open = gateAt(0.30, 1e-6, 0.5);
    ASSERT_TRUE(frozen.valid);
    EXPECT_NEAR(frozen.frac_if, 0.30, 1e-6);
    EXPECT_FALSE(frozen.pass_odds);
    EXPECT_FALSE(frozen.pass);
    EXPECT_TRUE(open.pass_odds);   // tiny sigma: both log-odds far above ln 1e6
    EXPECT_TRUE(open.pass);        // and the sigma bound holds
    EXPECT_DOUBLE_EQ(frozen.log_odds_if, open.log_odds_if);   // the odds themselves do not change
}

TEST(RingFixFracBound, SigmaGateKeepsItsSigmaBound) {
    // A float at 0.30 with a sigma above kRingFixMaxSigmaCyc fails the sigma gate with the fraction bound lifted.
    const RingFixGate g = gateAt(0.30, 0.04, 0.5);
    ASSERT_TRUE(g.valid);
    EXPECT_GT(g.sigma_if, kRingFixMaxSigmaCyc);
    EXPECT_FALSE(g.pass);
}

TEST(RingFixFracBound, LoaderDefaultAndRange) {
    const TestSupport::LoadedConfig def = TestSupport::loadNetworkConfigCapturing("rffb_def", "");
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_DOUBLE_EQ(def.config.getNetworkConfig().ring_fix.max_frac_cyc, 0.20);
    const TestSupport::LoadedConfig open = TestSupport::loadNetworkConfigCapturing(
        "rffb_open", "    \"ring_fix\": { \"max_frac_cyc\": 0.5 },\n");
    ASSERT_TRUE(open.ok) << open.text;
    EXPECT_DOUBLE_EQ(open.config.getNetworkConfig().ring_fix.max_frac_cyc, 0.5);
    for (const char* bad : {"0.6", "0.0", "-0.1"}) {
        const TestSupport::LoadedConfig b = TestSupport::loadNetworkConfigCapturing(
            "rffb_bad", std::string("    \"ring_fix\": { \"max_frac_cyc\": ") + bad + " },\n");
        EXPECT_FALSE(b.ok) << bad;
        EXPECT_NE(b.text.find("max_frac_cyc"), std::string::npos) << b.text;
    }
}
