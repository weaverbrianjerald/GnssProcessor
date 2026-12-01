/**
 * @file test_ring_fix_postfit_monitor.cpp
 * @brief The ring fix's held-link post-fit monitor (network.ring_fix.postfit_monitor, card PSF), through the decide
 *        step: a held link with a standing level beyond the other held links' scale trips the monitor once its
 *        5-minute level is formed; the other links, at the noise level, do not; off, the fixed 30 mm rule stands.
 */

#include <gtest/gtest.h>

#include "network/ar/RingFix.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.19029367279836487;
constexpr double kL2 = 0.24421021342456825;

/// One held GPS link of station @p sta, satellite G05, with an ionosphere-free residual of @p r_m at 40 degrees.
RingFixDecideObs heldObs(int sta, double r_m) {
    RingFixDecideObs o;
    o.id = {sta, "G05", "L1C", "L2W"};
    o.lambda1 = kL1;
    o.lambda2 = kL2;
    o.carry_ok = true;
    o.have_resid = true;
    o.resid_if_m = r_m;
    o.have_b = true;
    o.elev_deg = 40.0;
    return o;
}

/// A run state with @p n held links at stations 0 .. n-1.
NetworkRingFix heldState(int n, bool monitor) {
    NetworkRingFix rf;
    rf.postfit_monitor = monitor;
    for (int s = 0; s < n; ++s) {
        RingFixLink& L = rf.links[{s, "G05", "L1C", "L2W"}];
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
    }
    return rf;
}

/// Epoch @p k's residuals: station 0 carries @p offset_m on top of the common small wobble.
std::vector<RingFixDecideObs> epochObs(int n, int k, double offset_m) {
    std::vector<RingFixDecideObs> v;
    for (int s = 0; s < n; ++s)
        v.push_back(heldObs(s, (s == 0 ? offset_m : 0.0) + 0.002 * std::sin(0.7 * k + 1.3 * s)));
    return v;
}

}  // namespace

TEST(RingFixPostfitMonitor, AStandingLevelTripsOnceItsLevelIsFormedAndTheOthersDoNot) {
    NetworkRingFix rf = heldState(60, true);
    double t = 300000.0;
    for (int k = 0; k < 12; ++k, t += 30.0) ringFixDecideStep(rf, epochObs(60, k, 0.012), t);
    EXPECT_TRUE(rf.links.at({0, "G05", "L1C", "L2W"}).monitor_trip);
    for (int s = 1; s < 60; ++s) EXPECT_FALSE(rf.links.at({s, "G05", "L1C", "L2W"}).monitor_trip) << s;
    EXPECT_GT(rf.postfit.tested, 0);
    EXPECT_EQ(rf.postfit.tripped, 1);
    EXPECT_GT(rf.postfit.normal_epochs, 0);   // a cold start: the normal-theory bar
}

TEST(RingFixPostfitMonitor, OffTheFixedBoundStands) {
    // 12 mm stays under the fixed 30 mm: no trip with the key off.
    NetworkRingFix rf = heldState(60, false);
    double t = 300000.0;
    for (int k = 0; k < 12; ++k, t += 30.0) ringFixDecideStep(rf, epochObs(60, k, 0.012), t);
    EXPECT_FALSE(rf.links.at({0, "G05", "L1C", "L2W"}).monitor_trip);
    EXPECT_EQ(rf.postfit.link_epochs, 0);
}
