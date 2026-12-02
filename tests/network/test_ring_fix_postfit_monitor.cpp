/**
 * @file test_ring_fix_postfit_monitor.cpp
 * @brief The ring fix's held-link post-fit monitor (network.ring_fix.postfit_monitor), through the decide step: two
 *        tiers judged against the other held links of the same run. A standing gross residual trips the single-epoch
 *        tier at its 4th epoch past the bars' forming; a standing small level under alternating noise trips the level
 *        tier and not the single-epoch one; the tested link never enters its own bar; before the bars exist the
 *        fixed 30 mm rule stands; off, the fixed rule stands throughout.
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
constexpr int kStations = 60;

RingFixLinkId linkOf(int sta) { return {sta, "G05", "L1C", "L2W"}; }

/// One held GPS link of station @p sta with an ionosphere-free residual of @p r_m at 40 degrees.
RingFixDecideObs heldObs(int sta, double r_m) {
    RingFixDecideObs o;
    o.id = linkOf(sta);
    o.lambda1 = kL1;
    o.lambda2 = kL2;
    o.carry_ok = true;
    o.have_resid = true;
    o.resid_if_m = r_m;
    o.have_b = true;
    o.elev_deg = 40.0;
    return o;
}

/// A run state with kStations held links (stations 0 .. kStations - 1), one hold each.
NetworkRingFix heldState(bool monitor) {
    NetworkRingFix rf;
    rf.postfit_monitor = monitor;
    for (int s = 0; s < kStations; ++s) {
        RingFixLink& L = rf.links[linkOf(s)];
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
        L.decided_s = 299970.0;
    }
    return rf;
}

/// Epoch @p k: every other station carries an alternating residual of its own amplitude (1 to 10 mm) on a small
/// offset of its own (its level, near zero); station 0 carries @p r0_m.
std::vector<RingFixDecideObs> epochObs(int k, double r0_m) {
    std::vector<RingFixDecideObs> v;
    for (int s = 0; s < kStations; ++s) {
        const double amp = 0.001 * (1.0 + (s * 37 % 10));
        const double off = 0.0005 * std::sin(1.3 * s);
        v.push_back(heldObs(s, s == 0 ? r0_m : off + ((k + s) % 2 == 0 ? amp : -amp)));
    }
    return v;
}

int firstTrip(NetworkRingFix& rf, double (*r0)(int), int epochs, int sta = 0) {
    double t = 300000.0;
    for (int k = 0; k < epochs; ++k, t += 30.0) {
        ringFixDecideStep(rf, epochObs(k, r0(k)), t);
        if (rf.links.at(linkOf(sta)).monitor_trip) return k;
    }
    return -1;
}

}  // namespace

TEST(RingFixPostfitMonitor, AStandingGrossResidualTripsTheSingleEpochTierAtItsFourthEpochPastTheBars) {
    // 25 mm standing: under the fixed 30 mm, beyond every other link's single-epoch value (at most 10.5 mm). Its own
    // values never enter its bar: were they in, its 30 copies would set the bar at its own value and it could not trip.
    NetworkRingFix rf = heldState(true);
    const int k = firstTrip(rf, [](int) { return 0.025; }, 60);
    ASSERT_GE(k, 0);
    EXPECT_EQ(k, static_cast<int>(kRingFixPostfitBarEpochs) + kRingFixPostfitGrossRun - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::PostfitGross);
    EXPECT_EQ(rf.postfit.trips_gross, 1);
    for (int s = 1; s < kStations; ++s) EXPECT_FALSE(rf.links.at(linkOf(s)).monitor_trip) << s;
    EXPECT_EQ(rf.postfit.fallback_link_epochs, static_cast<long long>(kRingFixPostfitBarEpochs) * kStations);
}

TEST(RingFixPostfitMonitor, AStandingSmallLevelUnderNoiseTripsTheLevelTierNotTheSingleEpochOne) {
    // Station 0: +/-8 mm alternating on a 4 mm level. Its single-epoch values (12 and -4 mm) fall back under the other
    // links' every other epoch, so the single-epoch tier never runs 4 epochs; its level stands out of the others'.
    NetworkRingFix rf = heldState(true);
    const int k = firstTrip(rf, [](int k) { return 0.004 + (k % 2 == 0 ? 0.008 : -0.008); }, 80);
    ASSERT_GE(k, 0);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::PostfitLevel);
    EXPECT_EQ(k, static_cast<int>(kRingFixPostfitBarEpochs) + kRingFixPostfitLevelRun - 1);
    EXPECT_EQ(rf.postfit.trips_gross, 0);
    EXPECT_EQ(rf.postfit.trips_level, 1);
    for (int s = 1; s < kStations; ++s) EXPECT_FALSE(rf.links.at(linkOf(s)).monitor_trip) << s;
    EXPECT_FALSE(rf.postfit.course.empty());
}

TEST(RingFixPostfitMonitor, BeforeTheBarsExistTheFixedRuleStands) {
    // 40 mm standing from the first epoch: the fixed rule trips it at its 4th epoch, long before the bars exist.
    NetworkRingFix rf = heldState(true);
    const int k = firstTrip(rf, [](int) { return 0.040; }, 10);
    EXPECT_EQ(k, kRingFixMonitorEpochs - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::Residual);
    EXPECT_FALSE(rf.postfit.formed);
}

TEST(RingFixPostfitMonitor, OffTheFixedRuleStands) {
    // 25 mm stays under the fixed 30 mm: no trip with the key off, and the monitor reads nothing.
    NetworkRingFix rf = heldState(false);
    EXPECT_EQ(firstTrip(rf, [](int) { return 0.025; }, 60), -1);
    EXPECT_EQ(rf.postfit.link_epochs, 0);
}
