/**
 * @file test_ring_fix_settle.cpp
 * @brief The settle test before a ring-fix decision (network.ring_fix.settle_test): a link whose float still moves
 *        over its persistence run waits (refusal Settle, its count kept) while the same epoch's settled candidates are
 *        decided; off, it is decided with them.
 */

#include <gtest/gtest.h>

#include "network/ar/RingFix.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)
constexpr int kLinks = 30;

RingFixLinkId linkOf(int s) { return {s, "G05", "L1C", "L2W"}; }

/// Epoch @p k's float of link @p s at (10, 7): its variance shrinking as 1/(k+1) (a converging filter); link 0's float
/// drifts by 0.012 cycle an epoch on both bands, the others carry a small jitter of their own.
RingFixDecideObs obs(int s, int k) {
    RingFixDecideObs o;
    o.id = linkOf(s);
    o.lambda1 = kL1;
    o.lambda2 = kL2;
    o.have_float = true;
    const double d = s == 0 ? 0.012 * k : 0.0015 * std::sin(1.7 * s + 0.9 * k);
    o.f1 = 10.0 + d;
    o.f2 = 7.0 + d;
    const double q = 4e-4 / (k + 1.0);
    o.q11 = q;
    o.q12 = 0.95 * q;
    o.q22 = q;
    o.ring = 2;
    o.candidate = true;
    o.root = "S30000SIM";
    o.carry_ok = true;
    o.relevel1_s = 1000.0;
    o.relevel2_s = 1000.0;
    return o;
}

NetworkRingFix state(bool settle, double now_s) {
    NetworkRingFix rf;
    rf.settle_test = settle;
    for (int s = 0; s < kLinks; ++s) {
        RingFixLink& L = rf.links[linkOf(s)];
        L.chord_since_s = now_s - 7200.0;
        L.last_chord_s = now_s - 30.0;
    }
    return rf;
}

void runEpochs(NetworkRingFix& rf, double t0, int n) {
    for (int k = 0; k < n; ++k) {
        std::vector<RingFixDecideObs> v;
        for (int s = 0; s < kLinks; ++s) v.push_back(obs(s, k));
        ringFixDecideStep(rf, v, t0 + 30.0 * k);
    }
}

}  // namespace

TEST(RingFixSettle, AMovingFloatWaitsWhileTheSettledCandidatesAreDecided) {
    const double t0 = 300000.0;
    NetworkRingFix rf = state(true, t0);
    runEpochs(rf, t0, rf.persist_epochs);   // the decision epoch
    EXPECT_FALSE(rf.links.at(linkOf(0)).held);
    int held = 0;
    for (int s = 1; s < kLinks; ++s) held += rf.links.at(linkOf(s)).held ? 1 : 0;
    EXPECT_EQ(held, kLinks - 1);
    EXPECT_GT(rf.counters.refused[static_cast<std::size_t>(RingFixRefuse::Settle)], 0);
    EXPECT_GT(rf.settle.held, 0);
    EXPECT_GT(rf.settle.tested, 0);
    EXPECT_STREQ(ringFixRefuseName(RingFixRefuse::Settle), "settle");
}

TEST(RingFixSettle, OffTheMovingFloatIsDecidedWithTheOthers) {
    const double t0 = 300000.0;
    NetworkRingFix rf = state(false, t0);
    runEpochs(rf, t0, rf.persist_epochs);   // the decision epoch
    EXPECT_TRUE(rf.links.at(linkOf(0)).held);
    EXPECT_EQ(rf.counters.refused[static_cast<std::size_t>(RingFixRefuse::Settle)], 0);
    EXPECT_EQ(rf.settle.tested, 0);
}
