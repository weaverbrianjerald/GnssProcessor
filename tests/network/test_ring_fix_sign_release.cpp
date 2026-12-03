/**
 * @file test_ring_fix_sign_release.cpp
 * @brief The sign release of held ring-fix links (network.ring_fix.sign_release; card HLA).
 *
 * RingFixSignRelease: the narrow-lane projection and the elevation bands; the median less a link's own entries
 * against a direct count; the statistic's step on six held links of one band (the trailing mean after 48 rows, z
 * against the other links' scale, the episode at the 20th consecutive epoch past the limit, once per hold, its
 * action by the decision fraction, the limit and the physical mark, a new hold starting afresh, the band buffer's
 * trailing hour); the release step (the sign's release bars the released integers and marks the next decision, the
 * residual's does not); the decision after a sign release (the bar, other integers, the released integers marking the
 * link physical, the mark ending with a re-level); the cuts re-expressing a bar or dropping it at an unknown step; the
 * loader's bound on the fraction limit.
 */
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWindow.hpp"
#include "ConfigLoadCapture.hpp"
#include "config/NetworkConfigTypes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kGpsL1 = 0.19029367279836487;
constexpr double kGpsL2 = 0.24421021342456825;
constexpr double kT0 = 300000.0;

/// One held GPS link of station @p station at elevation 40 degrees (band 2) with b of @p b_mm.
RingFixSignObs held(int station, double hold_s, double b_mm, double frac = 0.15, bool physical = false) {
    RingFixSignObs o;
    o.id = {station, "G05", "L1C", "L2W"};
    o.n1 = 10;
    o.n2 = 7;
    o.hold_s = hold_s;
    o.frac = frac;
    o.sigma = 0.1;
    o.physical = physical;
    o.have_b = true;
    o.b_m = b_mm * 1e-3;
    o.elev_deg = 40.0;
    return o;
}

/// One epoch of six links: link 0 carries @p bad_mm, links 1 to 5 small steady offsets of either sign.
std::vector<RingFixSignObs> epochOf(double bad_mm, double hold0_s = kT0, double frac0 = 0.15, bool physical0 = false) {
    std::vector<RingFixSignObs> v = {held(0, hold0_s, bad_mm, frac0, physical0)};
    const double small[5] = {0.4, -0.5, 0.6, -0.4, 0.5};
    for (int k = 0; k < 5; ++k) v.push_back(held(k + 1, kT0, small[k]));
    return v;
}

/// Runs epochs k0 to k1 (inclusive) and returns the epoch index of each episode with its action.
std::vector<std::pair<int, RingFixSignEpisode>> runEpochs(RingFixSignMonitor& S, int k0, int k1, double min_frac,
                                                          double bad_mm = 4.0, double hold0_s = kT0,
                                                          double frac0 = 0.15, bool physical0 = false) {
    std::vector<std::pair<int, RingFixSignEpisode>> out;
    for (int k = k0; k <= k1; ++k)
        for (const RingFixSignEpisode& e :
             ringFixSignStep(S, epochOf(bad_mm, hold0_s, frac0, physical0), kT0 + 30.0 * k, min_frac, nullptr))
            out.emplace_back(k, e);
    return out;
}

RingFixDecideObs gpsFloat(const RingFixLinkId& id, long long n1, long long n2) {
    RingFixDecideObs o;
    o.id = id;
    o.lambda1 = kGpsL1;
    o.lambda2 = kGpsL2;
    o.have_float = true;
    o.f1 = static_cast<double>(n1) + 0.02;
    o.f2 = static_cast<double>(n2) + 0.02 * (kGpsL2 / kGpsL1);
    o.q11 = 1e-5;
    o.q12 = 0.9e-5;
    o.q22 = 1e-5;
    o.ring = 2;
    o.candidate = true;
    o.root = "S30000SIM";
    o.carry_ok = true;
    o.relevel1_s = 1000.0;
    o.relevel2_s = 1000.0;
    return o;
}

}  // namespace

// b keeps the narrow-lane signature (1, -gamma) and drops the direction orthogonal to it.
TEST(RingFixSignRelease, NarrowLaneProjectionKeepsTheSignature) {
    const double g = (kGpsL1 / kGpsL2) * (kGpsL1 / kGpsL2);
    EXPECT_NEAR(g, 0.6071, 1e-4);
    EXPECT_NEAR(ringFixSignNarrowLane(0.003, -g * 0.003, kGpsL1, kGpsL2), 0.003, 1e-15);
    EXPECT_NEAR(ringFixSignNarrowLane(g * 0.002, 0.002, kGpsL1, kGpsL2), 0.0, 1e-15);
}

TEST(RingFixSignRelease, ElevationBands) {
    EXPECT_EQ(ringFixSignBand(-1.0), -1);
    EXPECT_EQ(ringFixSignBand(0.0), 0);
    EXPECT_EQ(ringFixSignBand(19.99), 0);
    EXPECT_EQ(ringFixSignBand(20.0), 1);
    EXPECT_EQ(ringFixSignBand(35.0), 2);
    EXPECT_EQ(ringFixSignBand(50.0), 3);
    EXPECT_EQ(ringFixSignBand(90.0), 3);
    EXPECT_EQ(ringFixSignBand(90.1), -1);
    EXPECT_EQ(ringFixSignBand(std::nan("")), -1);
}

// The median of the entries less a link's own, with ties, against removing them and taking the median directly.
TEST(RingFixSignRelease, MedianExcludingMatchesADirectCount) {
    EXPECT_DOUBLE_EQ(ringFixSignMedianExcluding({1, 2, 3, 4, 5, 6}, {2, 5}), 3.5);
    EXPECT_DOUBLE_EQ(ringFixSignMedianExcluding({1, 1, 2, 2, 2, 3}, {2, 2}), 1.5);
    EXPECT_DOUBLE_EQ(ringFixSignMedianExcluding({1, 2, 3}, {}), 2.0);
    EXPECT_TRUE(std::isnan(ringFixSignMedianExcluding({1, 2}, {1, 2})));
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> val(0, 9), len(1, 40);
    for (int trial = 0; trial < 500; ++trial) {
        std::vector<double> all(static_cast<std::size_t>(len(rng)));
        for (double& v : all) v = val(rng);
        std::sort(all.begin(), all.end());
        std::vector<double> own, rest;
        for (double v : all) ((rng() % 3 == 0) ? own : rest).push_back(v);
        if (rest.empty()) continue;
        std::sort(rest.begin(), rest.end());
        const std::size_t n = rest.size();
        const double direct = n % 2 == 1 ? rest[n / 2] : 0.5 * (rest[n / 2 - 1] + rest[n / 2]);
        EXPECT_DOUBLE_EQ(ringFixSignMedianExcluding(all, own), direct) << "trial " << trial;
    }
}

// The steady 4 mm link: the mean from its 48th row, z = 4 / (1.4826 x 0.5) against the five others, the episode at
// the 20th epoch past 5, once; the five others never open one.
TEST(RingFixSignRelease, StepOpensOneEpisodeAtTheTwentiethEpochPastTheLimit) {
    RingFixSignMonitor S;
    std::vector<RingFixSignReading> readings;
    for (int k = 0; k < 47; ++k) {
        readings.clear();
        EXPECT_TRUE(ringFixSignStep(S, epochOf(4.0), kT0 + 30.0 * k, 0.10, &readings).empty());
        EXPECT_FALSE(readings[0].formed) << k;
    }
    readings.clear();
    EXPECT_TRUE(ringFixSignStep(S, epochOf(4.0), kT0 + 30.0 * 47, 0.10, &readings).empty());
    ASSERT_TRUE(readings[0].formed);
    ASSERT_TRUE(readings[0].have_z);
    EXPECT_NEAR(readings[0].mean_m, 0.004, 1e-12);
    EXPECT_NEAR(readings[0].scale_m, 1.4826 * 0.0005, 1e-12);
    EXPECT_NEAR(readings[0].z, 0.004 / (1.4826 * 0.0005), 1e-9);
    EXPECT_EQ(readings[0].scale_n, 5);
    EXPECT_EQ(readings[0].run, 1);
    EXPECT_LT(std::abs(readings[3].z), kRingFixSignZ);
    const auto eps = runEpochs(S, 48, 200, 0.10);
    ASSERT_EQ(eps.size(), 1u);
    EXPECT_EQ(eps[0].first, 47 + kRingFixSignEpochs - 1);
    const RingFixSignEpisode& e = eps[0].second;
    EXPECT_EQ(e.id.station, 0);
    EXPECT_EQ(e.action, RingFixSignAction::Trip);
    EXPECT_EQ(e.n1, 10);
    EXPECT_NEAR(e.frac, 0.15, 1e-12);
    EXPECT_NEAR(e.age_s, 30.0 * eps[0].first, 1e-9);
    EXPECT_EQ(S.opened, 1);
    EXPECT_EQ(S.tripped, 1);
    // The band buffer keeps the trailing hour: 120 epochs of six links.
    EXPECT_EQ(S.buf[2].size(), 6u * 120u);
    EXPECT_EQ(S.link_epochs, 6 * 201);
}

// The episode's action: under the limit, at it, with an unknown fraction, on a link marked physical.
TEST(RingFixSignRelease, EpisodeActionByFractionLimitAndPhysicalMark) {
    const auto actionOf = [](double frac, double min_frac, bool physical) {
        RingFixSignMonitor S;
        const auto eps = runEpochs(S, 0, 120, min_frac, 4.0, kT0, frac, physical);
        EXPECT_EQ(eps.size(), 1u);
        return eps.empty() ? RingFixSignAction::Trip : eps[0].second.action;
    };
    EXPECT_EQ(actionOf(0.05, 0.10, false), RingFixSignAction::BelowLimit);
    EXPECT_EQ(actionOf(0.10, 0.10, false), RingFixSignAction::Trip);
    EXPECT_EQ(actionOf(0.05, 0.0, false), RingFixSignAction::Trip);
    EXPECT_EQ(actionOf(-1.0, 0.0, false), RingFixSignAction::Trip);
    EXPECT_EQ(actionOf(-1.0, 0.10, false), RingFixSignAction::BelowLimit);
    EXPECT_EQ(actionOf(0.30, 0.10, true), RingFixSignAction::Physical);
    EXPECT_STREQ(ringFixSignActionName(RingFixSignAction::Trip), "release");
    EXPECT_STREQ(ringFixSignActionName(RingFixSignAction::BelowLimit), "below_limit");
    EXPECT_STREQ(ringFixSignActionName(RingFixSignAction::Physical), "physical");
}

// A new hold (another decision time) restarts the window, the run and the episode.
TEST(RingFixSignRelease, NewHoldStartsAfresh) {
    RingFixSignMonitor S;
    auto eps = runEpochs(S, 0, 59, 0.10);
    ASSERT_EQ(eps.size(), 0u);   // the run reached 13 by epoch 59
    eps = runEpochs(S, 60, 300, 0.10, 4.0, kT0 + 1800.0);
    ASSERT_EQ(eps.size(), 1u);
    EXPECT_EQ(eps[0].first, 60 + 47 + kRingFixSignEpochs - 1);
}

// A link that never departs from the others opens nothing.
TEST(RingFixSignRelease, QuietLinkOpensNothing) {
    RingFixSignMonitor S;
    EXPECT_TRUE(runEpochs(S, 0, 300, 0.0, 0.5).empty());
    EXPECT_GT(S.with_z, 0);
}

// The release step: the sign's trip releases with cause monitor and trigger sign, bars the released integers for an
// hour and marks the next decision; the residual's trip does neither.
TEST(RingFixSignRelease, SignReleaseBarsTheReleasedIntegers) {
    for (const RingFixMonitorTrigger trig : {RingFixMonitorTrigger::Sign, RingFixMonitorTrigger::Residual}) {
        NetworkRingFix rf;
        rf.sign_release = true;
        const RingFixLinkId id{3, "G05", "L1C", "L2W"};
        RingFixLink& L = rf.links[id];
        L.held = true;
        L.n1 = 11;
        L.n2 = 7;
        L.monitor_trip = true;
        L.monitor_trigger = trig;
        std::map<RingFixLinkId, RingFixHoldObs> obs;
        obs[id].present = true;
        obs[id].carry_ok = true;
        const auto ev = ringFixReleaseStep(rf, obs, kT0);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].release, RingFixRelease::Monitor);
        EXPECT_EQ(ev[0].trigger, trig);
        EXPECT_FALSE(L.held);
        const bool sign = trig == RingFixMonitorTrigger::Sign;
        EXPECT_EQ(L.sign_pending, sign);
        EXPECT_EQ(L.sign_bar, sign);
        EXPECT_DOUBLE_EQ(L.barred_until_s, sign ? kT0 + kRingFixSignBarS : -1.0);
        if (sign) {
            EXPECT_EQ(L.barred_n1, 11);
            EXPECT_EQ(L.barred_n2, 7);
        }
        EXPECT_EQ(rf.window.sign.released, sign ? 1 : 0);
        EXPECT_EQ(rf.window.sign.released_residual, sign ? 0 : 1);
    }
    EXPECT_STREQ(ringFixMonitorTriggerName(RingFixMonitorTrigger::Sign), "sign");
    EXPECT_STREQ(ringFixMonitorTriggerName(RingFixMonitorTrigger::Residual), "residual");
}

// After a sign release: the barred pair is refused until the bar's end; a decision on other integers is "other"; a
// later decision on the released integers is "same" and marks the link physical, until a re-level ends the arc.
TEST(RingFixSignRelease, DecisionAfterTheReleaseIsSameOrOther) {
    const RingFixLinkId id{3, "G05", "L1C", "L2W"};
    // Other integers during the bar.
    {
        NetworkRingFix rf;
        rf.sign_release = true;
        double now = kT0 + 900.0;
        RingFixLink& L = rf.links[id];
        L.chord_since_s = now - 2.0 * kRingFixWindowDefaultS;
        L.last_chord_s = now - 30.0;
        L.released_s = kT0;
        L.barred_until_s = kT0 + kRingFixSignBarS;
        L.barred_n1 = 11;
        L.barred_n2 = 7;
        L.sign_bar = true;
        L.sign_pending = true;
        auto ev = ringFixDecideStep(rf, {gpsFloat(id, 11, 7)}, now);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].refuse, RingFixRefuse::Barred);
        std::vector<RingFixEvent> last;
        for (int k = 0; k < kRingFixPersistDefaultEpochs; ++k) {
            now += 30.0;
            last = ringFixDecideStep(rf, {gpsFloat(id, 10, 7)}, now);
        }
        ASSERT_EQ(last.size(), 1u);
        EXPECT_EQ(last[0].kind, RingFixEvent::Kind::Hold);
        EXPECT_EQ(last[0].after_sign, RingFixAfterSign::Other);
        EXPECT_FALSE(L.sign_pending);
        EXPECT_FALSE(L.sign_physical);
        EXPECT_EQ(rf.window.sign.after_other, 1);
        EXPECT_NEAR(L.decided_frac, last[0].gate.frac_if, 1e-12);
        now += 30.0;
        ringFixDecideStep(rf, {gpsFloat(id, 10, 7)}, now);   // held, inside the bar
        EXPECT_EQ(rf.window.sign.held_in_bar, 1);
    }
    // The released integers after the bar.
    {
        NetworkRingFix rf;
        rf.sign_release = true;
        double now = kT0 + kRingFixSignBarS;
        RingFixLink& L = rf.links[id];
        L.chord_since_s = now - 2.0 * kRingFixWindowDefaultS;
        L.last_chord_s = now - 30.0;
        L.released_s = kT0;
        L.barred_until_s = kT0 + kRingFixSignBarS;
        L.barred_n1 = 11;
        L.barred_n2 = 7;
        L.sign_bar = true;
        L.sign_pending = true;
        std::vector<RingFixEvent> last;
        for (int k = 0; k < kRingFixPersistDefaultEpochs; ++k, now += 30.0) last = ringFixDecideStep(rf, {gpsFloat(id, 11, 7)}, now);
        ASSERT_EQ(last.size(), 1u);
        EXPECT_EQ(last[0].kind, RingFixEvent::Kind::Hold);
        EXPECT_EQ(last[0].after_sign, RingFixAfterSign::Same);
        EXPECT_TRUE(L.sign_physical);
        EXPECT_EQ(rf.window.sign.after_same, 1);
        // Held on: the mark stands; a later re-level of band 2 ends it.
        ringFixDecideStep(rf, {gpsFloat(id, 11, 7)}, now);
        EXPECT_TRUE(L.sign_physical);
        RingFixDecideObs relevelled = gpsFloat(id, 11, 7);
        relevelled.relevel2_s = 2000.0;
        ringFixDecideStep(rf, {relevelled}, now + 30.0);
        EXPECT_FALSE(L.sign_physical);
        EXPECT_EQ(rf.window.sign.physical_ended, 1);
    }
}

// The cuts re-express a bar in force as they re-express a hold (the receiver on the moved side: plus the step), and
// end it at an unknown step; a link with no bar is left alone.
TEST(RingFixSignRelease, CutsFollowOrDropTheBar) {
    NetworkRingFix rf;
    const RingFixLinkId barred{3, "G05", "L1C", "L2W"};
    const RingFixLinkId plain{3, "G07", "L1C", "L2W"};
    RingFixLink& L = rf.links[barred];
    L.barred_until_s = kT0 + 100.0;
    L.barred_n1 = 11;
    L.barred_n2 = 7;
    L.sign_bar = true;
    L.sign_pending = true;
    rf.links[plain];
    RingFixCut c;
    c.signal = "L1C";
    c.stations = {3};
    c.known = true;
    c.delta = 2;
    c.row = "slip";
    ringFixApplyCuts(rf, {c}, kT0);
    EXPECT_EQ(L.barred_n1, 13);
    EXPECT_EQ(L.barred_n2, 7);
    EXPECT_EQ(rf.counters.bars_followed, 1);
    c.known = false;
    ringFixApplyCuts(rf, {c}, kT0 + 30.0);
    EXPECT_DOUBLE_EQ(L.barred_until_s, -1.0);
    EXPECT_FALSE(L.sign_pending);
    EXPECT_FALSE(L.sign_bar);
    EXPECT_EQ(rf.counters.bars_dropped, 1);
    EXPECT_EQ(rf.counters.reexpressed, 0);
}

// The loader keeps the fraction limit within [0, 0.5].
TEST(RingFixSignRelease, LoaderBoundsTheFractionLimit) {
    const TestSupport::LoadedConfig bad = TestSupport::loadNetworkConfigCapturing(
        "rfsr_frac", "    \"ring_fix\": { \"sign_release_min_frac\": 0.7 },\n");
    EXPECT_FALSE(bad.ok);
    EXPECT_NE(bad.text.find("sign_release_min_frac"), std::string::npos) << bad.text;
    const TestSupport::LoadedConfig good = TestSupport::loadNetworkConfigCapturing(
        "rfsr_ok", "    \"ring_fix\": { \"sign_release_min_frac\": 0.0 },\n");
    EXPECT_TRUE(good.ok) << good.text;
    EXPECT_DOUBLE_EQ(good.config.getNetworkConfig().ring_fix.sign_release_min_frac, 0.0);
    EXPECT_FALSE(good.config.getNetworkConfig().ring_fix.sign_release);
}
