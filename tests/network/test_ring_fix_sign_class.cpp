/**
 * @file test_ring_fix_sign_class.cpp
 * @brief The class scales of the sign statistic's trace (network.ring_fix.trace_sign; measure only).
 *
 * RingFixSignClassScale: after ringFixSignStep has formed the trailing means of b, ringFixSignClassStep gives each
 * link the robust scale of the other links of its station class and of its network receiver class (1.4826 times the
 * median |mean| over the trailing hour, the link's own entries left out); fewer than three other links form no scale;
 * entries leave after the trailing hour; and the step leaves the release's own state (the band buffers, the runs)
 * untouched.
 */
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWindow.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kT0 = 300000.0;

/// One held GPS link (station @p station, satellite @p sat) at elevation 40 degrees with b of @p b_mm.
RingFixSignObs held(int station, const std::string& sat, double b_mm) {
    RingFixSignObs o;
    o.id = {station, sat, "L1C", "L2W"};
    o.n1 = 10;
    o.n2 = 7;
    o.hold_s = kT0 - 3600.0;
    o.frac = 0.15;
    o.sigma = 0.10;
    o.have_b = true;
    o.b_m = b_mm * 1e-3;
    o.elev_deg = 40.0;
    return o;
}

/// Keys of one station class per station and one receiver class for every link.
std::vector<std::array<std::string, 2>> keysOf(const std::vector<RingFixSignReading>& r) {
    std::vector<std::array<std::string, 2>> k;
    for (const RingFixSignReading& x : r) k.push_back({std::to_string(x.id.station) + "|G|L1C/L2W", "RX|G|L1C/L2W"});
    return k;
}

/// Runs @p epochs epochs of 30 s over @p links (constant b), the class step after each; returns the last epoch's.
std::vector<RingFixSignClassScale> run(RingFixSignMonitor& S, const std::vector<RingFixSignObs>& links, int epochs,
                                       std::vector<RingFixSignReading>& last, double t0 = kT0) {
    std::vector<RingFixSignClassScale> out;
    for (int e = 0; e < epochs; ++e) {
        const double now = t0 + 30.0 * e;
        last.clear();
        ringFixSignStep(S, links, now, 0.0, &last);
        out = ringFixSignClassStep(S, last, keysOf(last), now);
    }
    return out;
}

}  // namespace

TEST(RingFixSignClassScale, NoScaleBeforeTheMeanIsFormed) {
    RingFixSignMonitor S;
    std::vector<RingFixSignObs> links;
    for (int s = 0; s < 5; ++s) links.push_back(held(s, "G05", 1.0 + s));
    std::vector<RingFixSignReading> last;
    const auto c = run(S, links, kRingFixSignMinRows - 1, last);
    ASSERT_EQ(c.size(), links.size());
    for (const auto& x : c) {
        EXPECT_FALSE(x.formed[0]);
        EXPECT_FALSE(x.formed[1]);
    }
}

TEST(RingFixSignClassScale, ReceiverClassScaleLeavesTheLinkOut) {
    // Five stations, one link each, constant b of 1 to 5 mm: the receiver class holds all five; each link's scale is
    // 1.4826 times the median of the other four |means|.
    RingFixSignMonitor S;
    std::vector<RingFixSignObs> links;
    for (int s = 0; s < 5; ++s) links.push_back(held(s, "G05", 1.0 + s));
    std::vector<RingFixSignReading> last;
    const auto c = run(S, links, kRingFixSignMinRows + 5, last);
    ASSERT_EQ(c.size(), 5u);
    const double others_median_mm[5] = {3.5, 3.5, 3.0, 2.5, 2.5};   // of {2,3,4,5}, {1,3,4,5}, {1,2,4,5}, ...
    for (int s = 0; s < 5; ++s) {
        ASSERT_TRUE(c[s].formed[1]) << s;
        EXPECT_EQ(c[s].n[1], 4);
        EXPECT_NEAR(c[s].scale_m[1], kRingFixWindowMadToSigma * others_median_mm[s] * 1e-3, 1e-12) << s;
        EXPECT_FALSE(c[s].formed[0]) << s;   // a station class of one link has no other links
    }
}

TEST(RingFixSignClassScale, StationClassNeedsThreeOtherLinks) {
    // Station 0 with four links (three others each: formed), station 1 with three (two others: not formed).
    RingFixSignMonitor S;
    std::vector<RingFixSignObs> links;
    const char* sats[] = {"G01", "G02", "G03", "G04"};
    for (int i = 0; i < 4; ++i) links.push_back(held(0, sats[i], 2.0 * (i + 1)));
    for (int i = 0; i < 3; ++i) links.push_back(held(1, sats[i], 1.0));
    std::vector<RingFixSignReading> last;
    const auto c = run(S, links, kRingFixSignMinRows + 2, last);
    ASSERT_EQ(c.size(), 7u);
    for (int i = 0; i < 4; ++i) {
        ASSERT_TRUE(c[i].formed[0]) << i;
        EXPECT_EQ(c[i].n[0], 3);
    }
    // Link G01 of station 0 (2 mm): the others are 4, 6, 8 mm -> median 6 mm.
    EXPECT_NEAR(c[0].scale_m[0], kRingFixWindowMadToSigma * 6e-3, 1e-12);
    for (int i = 4; i < 7; ++i) EXPECT_FALSE(c[i].formed[0]) << i;
}

TEST(RingFixSignClassScale, EntriesLeaveAfterTheTrailingHour) {
    // Four links held for 70 minutes, then only one of them: an hour later the class has no other links.
    RingFixSignMonitor S;
    std::vector<RingFixSignObs> four;
    for (int s = 0; s < 4; ++s) four.push_back(held(s, "G05", 1.0 + s));
    std::vector<RingFixSignReading> last;
    run(S, four, 140, last);
    const std::vector<RingFixSignObs> one = {four[0]};
    const auto c = run(S, one, 125, last, kT0 + 30.0 * 140);
    ASSERT_EQ(c.size(), 1u);
    EXPECT_FALSE(c[0].formed[1]);
    EXPECT_TRUE(S.cls_members[1].at("RX|G|L1C/L2W").size() == 1u);
}

TEST(RingFixSignClassScale, LeavesTheReleaseStateUnchanged) {
    // The same links with and without the class step: identical band buffers, runs and episodes.
    std::vector<RingFixSignObs> links;
    for (int s = 0; s < 6; ++s) links.push_back(held(s, "G05", s == 0 ? 20.0 : 1.0 + 0.1 * s));
    RingFixSignMonitor a, b;
    std::size_t ep_a = 0, ep_b = 0;
    for (int e = 0; e < 120; ++e) {
        const double now = kT0 + 30.0 * e;
        std::vector<RingFixSignReading> ra, rb;
        ep_a += ringFixSignStep(a, links, now, 0.0, &ra).size();
        ep_b += ringFixSignStep(b, links, now, 0.0, &rb).size();
        ringFixSignClassStep(b, rb, keysOf(rb), now);
        ASSERT_EQ(ra.size(), rb.size());
        for (std::size_t i = 0; i < ra.size(); ++i) {
            EXPECT_EQ(ra[i].have_z, rb[i].have_z);
            EXPECT_DOUBLE_EQ(ra[i].z, rb[i].z);
            EXPECT_EQ(ra[i].run, rb[i].run);
        }
    }
    EXPECT_EQ(ep_a, ep_b);
    EXPECT_GE(ep_a, 1u);   // the 20 mm link opens its episode
    for (int band = 0; band < kRingFixSignBands; ++band) EXPECT_EQ(a.buf[band].size(), b.buf[band].size());
}
