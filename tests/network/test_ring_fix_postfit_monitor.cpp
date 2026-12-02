/**
 * @file test_ring_fix_postfit_monitor.cpp
 * @brief The ring fix's held-link post-fit monitor (network.ring_fix.postfit_monitor), through the decide step: two
 *        robust tests of every held link against the other held links of the same epoch (Student's t with the
 *        degrees of freedom from the cross-section). A standing gross residual trips the single-epoch tier at its 4th
 *        epoch; a standing small level under alternating noise trips the level tier, not the single-epoch one; a cold
 *        cross-section (8 to 99 links) tests at t(3) with the fixed rule beside it; below 8 links the fixed rule
 *        alone; off, the fixed rule throughout.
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

/// A run state with @p n held links (stations 0 .. n - 1), one hold each.
NetworkRingFix heldState(int n, bool monitor) {
    NetworkRingFix rf;
    rf.postfit_monitor = monitor;
    for (int s = 0; s < n; ++s) {
        RingFixLink& L = rf.links[linkOf(s)];
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
        L.decided_s = 299970.0;
    }
    return rf;
}

/// Epoch @p k: every other station carries an alternating residual of its own amplitude (1 to 10 mm) on a small
/// offset of its own (its level, within 0.5 mm); station 0 carries @p r0_m.
std::vector<RingFixDecideObs> epochObs(int n, int k, double r0_m) {
    std::vector<RingFixDecideObs> v;
    for (int s = 0; s < n; ++s) {
        const double amp = 0.001 * (1.0 + (s * 37 % 10));
        const double off = 0.0005 * std::sin(1.3 * s);
        v.push_back(heldObs(s, s == 0 ? r0_m : off + ((k + s) % 2 == 0 ? amp : -amp)));
    }
    return v;
}

int firstTrip(NetworkRingFix& rf, int n, double (*r0)(int), int epochs) {
    double t = 300000.0;
    for (int k = 0; k < epochs; ++k, t += 30.0) {
        ringFixDecideStep(rf, epochObs(n, k, r0(k)), t);
        if (rf.links.at(linkOf(0)).monitor_trip) return k;
    }
    return -1;
}

}  // namespace

TEST(RingFixPostfitMonitor, AStandingGrossResidualTripsTheSingleEpochTierAtItsFourthEpoch) {
    NetworkRingFix rf = heldState(120, true);
    const int k = firstTrip(rf, 120, [](int) { return 0.060; }, 20);
    EXPECT_EQ(k, kRingFixPostfitGrossRun - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::PostfitGross);
    EXPECT_EQ(rf.postfit.trips_gross, 1);
    EXPECT_EQ(rf.postfit.cold_epochs, 0);
    EXPECT_EQ(rf.postfit.fallback_link_epochs, 0);
    for (int s = 1; s < 120; ++s) EXPECT_FALSE(rf.links.at(linkOf(s)).monitor_trip) << s;
}

TEST(RingFixPostfitMonitor, AStandingSmallLevelUnderNoiseTripsTheLevelTierNotTheSingleEpochOne) {
    // Station 0: +/-8 mm alternating on a 4 mm level: its single-epoch values stay inside the others' spread, its
    // level stands out of the others' levels (within 0.5 mm).
    NetworkRingFix rf = heldState(120, true);
    const int k = firstTrip(rf, 120, [](int k) { return 0.004 + (k % 2 == 0 ? 0.008 : -0.008); }, 40);
    EXPECT_EQ(k, static_cast<int>(kRingFixPostfitLevelEpochs) - 1 + kRingFixPostfitLevelRun - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::PostfitLevel);
    EXPECT_EQ(rf.postfit.trips_gross, 0);
    EXPECT_EQ(rf.postfit.trips_level, 1);
    for (int s = 1; s < 120; ++s) EXPECT_FALSE(rf.links.at(linkOf(s)).monitor_trip) << s;
    EXPECT_FALSE(rf.postfit.course.empty());
}

TEST(RingFixPostfitMonitor, AColdCrossSectionTestsAtThreeDegreesOfFreedomWithTheFixedRuleBesideIt) {
    // 10 held links: until the pool holds 100 values (the 10th epoch), t(3), critical 36.6 MAD (about 0.2 m here).
    // 60 mm is under it: the fixed rule trips it.
    NetworkRingFix rf = heldState(10, true);
    EXPECT_EQ(firstTrip(rf, 10, [](int) { return 0.060; }, 10), kRingFixMonitorEpochs - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::Residual);
    EXPECT_GT(rf.postfit.cold_epochs, 0);
    EXPECT_EQ(rf.postfit.trips_fallback, 1);
    // 0.5 m is beyond it: the single-epoch tier trips it first.
    NetworkRingFix rf2 = heldState(10, true);
    EXPECT_EQ(firstTrip(rf2, 10, [](int) { return 0.500; }, 10), kRingFixPostfitGrossRun - 1);
    EXPECT_EQ(rf2.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::PostfitGross);
    EXPECT_EQ(rf2.postfit.trips_fallback, 0);
}

TEST(RingFixPostfitMonitor, ALevelSharedByAStationsLinksIsNamedAStationEventNotReleased) {
    // 30 stations x 6 satellites. Station 3's links all carry a common 6 mm level (a fast wet-delay change): without
    // the station test its six links would stand out of the others' levels; named, they are tested on the level less
    // the station's median and none is released.
    NetworkRingFix rf;
    rf.postfit_monitor = true;
    auto id = [](int s, int k) { return RingFixLinkId{s, (k < 10 ? "G0" : "G") + std::to_string(k), "L1C", "L2W"}; };
    for (int s = 0; s < 30; ++s)
        for (int k = 1; k <= 6; ++k) {
            RingFixLink& L = rf.links[id(s, k)];
            L.held = true;
            L.decided_s = 299970.0;
        }
    double t = 300000.0;
    for (int e = 0; e < 40; ++e, t += 30.0) {
        std::vector<RingFixDecideObs> v;
        for (int s = 0; s < 30; ++s)
            for (int k = 1; k <= 6; ++k) {
                const int n = s * 6 + k;
                const double amp = 0.001 * (1.0 + (n * 37 % 10));
                const double off = 0.0005 * std::sin(1.3 * n) + (s == 3 ? 0.006 : 0.0);
                RingFixDecideObs o = heldObs(0, off + ((e + n) % 2 == 0 ? amp : -amp));
                o.id = id(s, k);
                v.push_back(o);
            }
        ringFixDecideStep(rf, v, t);
    }
    for (const auto& [lid, L] : rf.links) EXPECT_FALSE(L.monitor_trip) << lid.station << " " << lid.sat;
    EXPECT_GT(rf.postfit.station_named, 0);
    EXPECT_GT(rf.postfit.named_by_station.count(3), 0u);
    EXPECT_GT(rf.postfit.tested_level_c, 0);
}

TEST(RingFixPostfitMonitor, BelowEightHeldLinksTheFixedRuleStandsAlone) {
    NetworkRingFix rf = heldState(5, true);
    EXPECT_EQ(firstTrip(rf, 5, [](int) { return 0.040; }, 10), kRingFixMonitorEpochs - 1);
    EXPECT_EQ(rf.links.at(linkOf(0)).monitor_trigger, RingFixMonitorTrigger::Residual);
    EXPECT_FALSE(rf.postfit.formed);
    EXPECT_EQ(rf.postfit.tested_gross, 0);
}

TEST(RingFixPostfitMonitor, OffTheFixedRuleStands) {
    NetworkRingFix rf = heldState(120, false);
    EXPECT_EQ(firstTrip(rf, 120, [](int) { return 0.025; }, 20), -1);
    EXPECT_EQ(rf.postfit.link_epochs, 0);
}
