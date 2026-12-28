/**
 * @file test_sbasis_bds_tgd1.cpp
 * @brief The B1I/B3I group-delay pin (network.sat_gf_bds_tgd1).
 *
 * BeiDou's D1/D2 broadcast clock refers to B3I and TGD1 is the B1I group delay against it, so in the producer's sign
 * convention d_B1I = c*TGD1 and d_B3I = 0.  The geometry-free pin row of a pair (sig1, sig2) realizes
 * (b_2 - b_1) / (mu_2 - 1), mu_2 = (f_sig1 / f_sig2)^2, so under the key the target of a (B1I, B3I) pair is that
 * combination of the two delays, in the pair's own order.  Without the key BeiDou keeps the band-digit (1, 2) rule,
 * which these tests pin as unchanged together with the GPS and Galileo rules.
 */

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "common/Constants.hpp"
#include "network/solve/Sbasis.hpp"

using namespace GnssProcessor;

namespace {
constexpr double kTgd1M = 2.0;   // c*TGD1 of the latched satellite, metres (about 6.7 ns)

double mu(double f_a, double f_b) { return (f_a / f_b) * (f_a / f_b); }
}  // namespace

// Off: the band-digit rule for BeiDou, unchanged; GPS (1, 2) and Galileo (1, 5) unchanged either way.
TEST(SbasisBdsTgd1, OffKeepsTheBandDigitRule) {
    EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C2I", "C6I"));
    EXPECT_TRUE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C1P", "C2I"));   // the latent (B1C, B1I) case
    for (bool on : { false, true }) {
        EXPECT_TRUE(NetworkSbasis::broadcastGroupDelayDescribesPair("G05", "C1C", "C2W", on));
        EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("G05", "C1C", "C5Q", on));
        EXPECT_TRUE(NetworkSbasis::broadcastGroupDelayDescribesPair("E11", "C1C", "C5Q", on));
        EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("E11", "C1C", "C7Q", on));
    }
    const std::map<std::string, double> tgd{ { "C19", kTgd1M } };
    const auto t = NetworkSbasis::satGfBroadcastTarget("C19", "C2I", "C6I", tgd);
    EXPECT_EQ(t.kind, NetworkSbasis::SatGfTargetKind::NoGroupDelay);
    EXPECT_EQ(t.target_m, 0.0);
}

// On: (B1I, B3I) in either order is described, and the (B1C, B1I) pair no longer is.
TEST(SbasisBdsTgd1, OnDescribesB1iB3iOnly) {
    EXPECT_TRUE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C2I", "C6I", true));
    EXPECT_TRUE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C6I", "C2I", true));
    EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C1P", "C2I", true));
    EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C1P", "C5P", true));
    EXPECT_FALSE(NetworkSbasis::broadcastGroupDelayDescribesPair("C19", "C2I", "C7I", true));
}

// On: the target is the pin row's combination of d_B1I = c*TGD1 and d_B3I = 0, in the pair's order.
TEST(SbasisBdsTgd1, TargetIsTheGeometryFreeCombinationOfTheB3iClockDelays) {
    const std::map<std::string, double> tgd{ { "C19", kTgd1M } };
    const double fB1 = Constants::BDS_B1_FREQ, fB3 = Constants::BDS_B3_FREQ;

    const auto a = NetworkSbasis::satGfBroadcastTarget("C19", "C2I", "C6I", tgd, true);
    ASSERT_EQ(a.kind, NetworkSbasis::SatGfTargetKind::BroadcastHit);
    EXPECT_NEAR(a.target_m, (0.0 - kTgd1M) / (mu(fB1, fB3) - 1.0), 1e-12);
    EXPECT_NEAR(a.target_m, -kTgd1M / 0.51450, 2e-4 * kTgd1M);   // (1561.098 / 1268.52)^2 - 1 = 0.51450

    const auto b = NetworkSbasis::satGfBroadcastTarget("C19", "C6I", "C2I", tgd, true);
    ASSERT_EQ(b.kind, NetworkSbasis::SatGfTargetKind::BroadcastHit);
    EXPECT_NEAR(b.target_m, (kTgd1M - 0.0) / (mu(fB3, fB1) - 1.0), 1e-12);

    // The two orders state one physical combination: b_B3I - b_B1I recovered from either equals -c*TGD1.
    EXPECT_NEAR(a.target_m * (mu(fB1, fB3) - 1.0), -kTgd1M, 1e-12);
    EXPECT_NEAR(-b.target_m * (mu(fB3, fB1) - 1.0), -kTgd1M, 1e-12);
}

// On: the order of the cases is unchanged (missing record, broadcast zero), and GPS keeps c*T_GD as the target.
TEST(SbasisBdsTgd1, CasesAndOtherConstellationsUnchanged) {
    const std::map<std::string, double> tgd{ { "C20", 0.0 }, { "G05", 1.5 } };
    EXPECT_EQ(NetworkSbasis::satGfBroadcastTarget("C19", "C2I", "C6I", tgd, true).kind,
              NetworkSbasis::SatGfTargetKind::Missing);
    EXPECT_EQ(NetworkSbasis::satGfBroadcastTarget("C20", "C2I", "C6I", tgd, true).kind,
              NetworkSbasis::SatGfTargetKind::BroadcastZero);
    for (bool on : { false, true }) {
        const auto g = NetworkSbasis::satGfBroadcastTarget("G05", "C1C", "C2W", tgd, on);
        ASSERT_EQ(g.kind, NetworkSbasis::SatGfTargetKind::BroadcastHit);
        EXPECT_EQ(g.target_m, 1.5);
    }
}
