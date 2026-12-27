/**
 * @file test_epoch_update_support.cpp
 * @brief The rows a forced change of the reference satellite lets back into an epoch's update (app/EpochUpdateSupport.hpp).
 */

#include <gtest/gtest.h>

#include "app/EpochUpdateSupport.hpp"

#include <set>
#include <string>

using namespace GnssProcessor;

/// A pass left out E05 and E11 for the change; E08's code has no stream bias and G02's phase is bridged since before the first
/// pass.  Galileo's change lets E05 and E11 back in and nothing else.
TEST(EpochUpdateSupport, AChangeOfTheReferenceDoesNotLetHeldRowsIn) {
    const std::set<std::string> held_out{"E08|C1C", "G02|L1C"};
    std::set<std::string>       carry{"E05|L1C", "E05|L5Q", "E08|C1C", "E11|L1C", "G02|L1C", "G07|L1C", ""};
    EXPECT_EQ(releaseCarriedExclusions('E', held_out, carry), 3u);
    EXPECT_EQ(carry, (std::set<std::string>{"E08|C1C", "G02|L1C", "G07|L1C", ""}));
    EXPECT_EQ(releaseCarriedExclusions('G', held_out, carry), 1u);
    EXPECT_EQ(carry, (std::set<std::string>{"E08|C1C", "G02|L1C", ""}));
    EXPECT_EQ(releaseCarriedExclusions('E', {}, carry), 1u) << "nothing held out: as before";
}
