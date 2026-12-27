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
    const std::set<std::string> held{"E08_C1C", "G02_L1C"};
    std::set<std::string>       carry{"E05_L1C", "E05_L5Q", "E08_C1C", "E11_L1C", "G02_L1C", "G07_L1C", ""};
    EXPECT_EQ(exclusionsAtPivotChange('E', held, carry), 3u);
    EXPECT_EQ(carry, (std::set<std::string>{"E08_C1C", "G02_L1C", "G07_L1C", ""}));
    EXPECT_EQ(exclusionsAtPivotChange('G', held, carry), 1u);
    EXPECT_EQ(carry, (std::set<std::string>{"E08_C1C", "G02_L1C", ""}));
    EXPECT_EQ(exclusionsAtPivotChange('E', {}, carry), 1u) << "nothing held: as before";
}

/// G05 is the reference and its code has no stream bias: the row stood in the update because every difference needs it.  Once
/// another satellite is the reference the row goes out like any other held one.
TEST(EpochUpdateSupport, TheFormerReferencesHeldRowGoesOut) {
    const std::set<std::string> held{"G05_C1C", "G12_C2W"};
    std::set<std::string>       carry{"G09_C1C", "G12_C2W"};
    EXPECT_EQ(exclusionsAtPivotChange('G', held, carry), 1u);
    EXPECT_EQ(carry, held);
}

/// The satellites the election avoids while another one will do (tests/test_pivot_avoided_satellites.cpp).
TEST(EpochUpdateSupport, SatellitesWithAHeldRowAreNamedByConstellation) {
    const std::set<std::string> held{"G05_C1C", "G05_C2W", "G12_C2W", "E08_C1C", ""};
    EXPECT_EQ(satellitesWithHeldRows('G', held), (std::set<std::string>{"G05", "G12"}));
    EXPECT_EQ(satellitesWithHeldRows('E', held), (std::set<std::string>{"E08"}));
    EXPECT_TRUE(satellitesWithHeldRows('C', held).empty());
    EXPECT_TRUE(satellitesWithHeldRows('G', {}).empty());
}
