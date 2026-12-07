/**
 * @file test_ring_fix_forget.cpp
 * @brief A station's links forgotten by the ring fix (ringFixForgetStation): no integer decided before it can be used
 *        after it.
 *
 * Suite: RingFixForget (one file owns it).
 */
#include "network/ar/RingFix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const RingFixLinkId kGal{3, "E05", "L1C", "L5Q"};
const RingFixLinkId kGps{3, "G05", "L1C", "L2W"};
const RingFixLinkId kOther{4, "E05", "L1C", "L5Q"};

/// Station 3 holds a Galileo and a GPS link, station 4 the same Galileo satellite.
void hold(NetworkRingFix& rf) {
    for (const RingFixLinkId& id : {kGal, kGps, kOther}) {
        RingFixLink& L = rf.links[id];
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
        L.lambda1 = 0.19;
        L.lambda2 = 0.25;
        L.stamp1 = L.stamp2 = 4000.0;
        L.decided_s = 4500.0;
    }
}

/// The station's held links of the satellite: what the held-first election is offered there.
long long offered(const NetworkRingFix& rf, const RingFixLinkId& id) {
    return std::count_if(rf.links.begin(), rf.links.end(), [&id](const auto& kv) {
        return kv.first.station == id.station && kv.first.sat == id.sat && kv.second.held;
    });
}

std::size_t gap(const NetworkRingFix& rf) {
    return static_cast<std::size_t>(rf.counters.released[static_cast<std::size_t>(RingFixRelease::Gap)]);
}

}  // namespace

TEST(RingFixForget, OneConstellationOfOneStation) {
    NetworkRingFix rf;
    hold(rf);
    rf.links[RingFixLinkId{3, "E07", "L1C", "L5Q"}].streak = 4;   // not held: forgotten, and not counted as a release
    const std::vector<RingFixForgottenLink> out = ringFixForgetStation(rf, 3, System::Galileo);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].id.sat, "E05");
    EXPECT_EQ(out[0].link.n1, 10);
    EXPECT_EQ(out[0].link.decided_s, 4500.0);
    EXPECT_EQ(rf.links.size(), 2u);
    EXPECT_TRUE(rf.links.at(kGps).held);
    EXPECT_TRUE(rf.links.at(kOther).held);
    EXPECT_EQ(gap(rf), 1u);
}

TEST(RingFixForget, EveryConstellationOfOneStation) {
    NetworkRingFix rf;
    hold(rf);
    EXPECT_EQ(ringFixForgetStation(rf, 3, std::nullopt).size(), 2u);
    EXPECT_EQ(rf.links.size(), 1u);
    EXPECT_TRUE(rf.links.at(kOther).held);
    EXPECT_EQ(gap(rf), 2u);
}

TEST(RingFixForget, AStationWithoutLinks) {
    NetworkRingFix rf;
    hold(rf);
    EXPECT_TRUE(ringFixForgetStation(rf, 9, std::nullopt).empty());
    EXPECT_EQ(rf.links.size(), 3u);
    EXPECT_EQ(gap(rf), 0u);
}

// Why the release step is not enough.  The station leaves the tree at the park, so the chain's cut marks its held links
// to take their next re-level stamps as their baseline.  Ten minutes later the link comes back with new carried values,
// and the step that would read them as a refloat takes them as the baseline: the old integer is held again, and the
// held-first election, which reads the links that are held, would be offered it.
TEST(RingFixForget, ALinkTheCutMarkedHoldsNoIntegerAfterTheReturn) {
    RingFixCut cut;   // the station and its satellites leave together: the link is inside, kept and marked
    cut.signal = "L1C";
    cut.stations = {3};
    cut.sats = {"E05"};
    cut.known = true;
    cut.delta = 0;
    cut.row = "rehost";
    RingFixHoldObs back;   // the return, 600 s later: present, the carried values born in that epoch
    back.present = true;
    back.carry_ok = true;
    back.stamp1 = back.stamp2 = 5600.0;

    NetworkRingFix without;
    hold(without);
    ringFixApplyCuts(without, {cut}, 5000.0);
    ASSERT_TRUE(without.links.at(kGal).rebase_stamps);
    EXPECT_TRUE(ringFixReleaseStep(without, {}, 5030.0).empty()) << "absent, within the gap horizon";
    EXPECT_TRUE(ringFixReleaseStep(without, {{kGal, back}}, 5600.0).empty());
    EXPECT_TRUE(without.links.at(kGal).held) << "the case this function answers";
    EXPECT_EQ(offered(without, kGal), 1);

    NetworkRingFix with;
    hold(with);
    ringFixForgetStation(with, 3, System::Galileo);   // at the park, before the epoch's cut
    ringFixApplyCuts(with, {cut}, 5000.0);
    ringFixReleaseStep(with, {}, 5030.0);
    ringFixReleaseStep(with, {{kGal, back}}, 5600.0);
    EXPECT_EQ(with.links.count(kGal), 0u);
    EXPECT_EQ(offered(with, kGal), 0);
    EXPECT_EQ(offered(with, kOther), 1) << "another station's link to the satellite";
}
