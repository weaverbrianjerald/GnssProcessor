/**
 * @file test_ring_fix_window_family.cpp
 * @brief The pair link's event window opens on tree edges of its own bands only
 *        (NetworkRingFix::signalOfConsideredPair, the stamp of NetworkRingFix::last_tree_s).
 *
 * With a third band as its own one-band chain family (GPS L5Q under network.phase_datum_eq34_family_pairs
 * ["G:L1C/L2W"]), an arc can be a tree edge of the L5Q tree while it is a chord of the L1C/L2W pair.  Only the
 * pair's bands stamp the arc's last tree epoch, so the L5Q tree does not refuse the pair link with cause "window".
 */

#include <gtest/gtest.h>

#include "network/ar/RingFix.hpp"

using namespace GnssProcessor;

TEST(RingFixWindowFamily, OnlyTheConsideredPairsBandsOpenTheWindow) {
    NetworkRingFix rf;
    rf.pairs.insert({"G", "L1C", "L2W"});
    rf.pairs.insert({"E", "L1C", "L5Q"});
    EXPECT_TRUE(rf.signalOfConsideredPair("G", "L1C"));
    EXPECT_TRUE(rf.signalOfConsideredPair("G", "L2W"));
    EXPECT_FALSE(rf.signalOfConsideredPair("G", "L5Q"));   // the GPS third band's own tree
    EXPECT_FALSE(rf.signalOfConsideredPair("G", "L5X"));
    EXPECT_TRUE(rf.signalOfConsideredPair("E", "L5Q"));    // Galileo's pair band
    EXPECT_FALSE(rf.signalOfConsideredPair("E", "L7Q"));
}

TEST(RingFixWindowFamily, AnEmptyPairListStampsEveryBandAsBefore) {
    NetworkRingFix rf;
    EXPECT_TRUE(rf.signalOfConsideredPair("G", "L5Q"));
    EXPECT_TRUE(rf.signalOfConsideredPair("G", "L1C"));
}
