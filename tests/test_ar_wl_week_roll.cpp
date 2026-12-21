/**
 * @file test_ar_wl_week_roll.cpp
 * @brief The built-in user's wide-lane memory across the week's roll: its clock is continuous GPS
 *        seconds (AmbiguityResolver::WlcEpoch::now_s), so nothing in it restarts at second 604,800.
 *
 * Covered, each at 604,770 s of week W and then 0 s of week W + 1:
 *   - S1 sets the memory's clock beside the time of week the log lines print;
 *   - the persistence of the phase's decision (stepWlBranchPersistence) continues and ripens on time;
 *   - the pruning keeps a run across the roll and drops it at its age;
 *   - the settle test's history of floats continues.
 *
 * Suite name @c ArWlWeekRoll is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "support/ArWlcStageAccess.hpp"

#include <string>

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArStageRig;
using Access = ArWlcStageTestAccess;

namespace {

constexpr int    kWeek = 2419;                                   // 2026 day 143, a Saturday, ends week 2419
constexpr double kLastOfWeek = kWeek * 604800.0 + 604770.0;      // Saturday 23:59:30
constexpr double kFirstOfNext = (kWeek + 1) * 604800.0;          // Sunday 00:00:00

AmbiguityResolverConfig baseConfig() {
    AmbiguityResolverConfig c;
    c.ar_mode       = 1;
    c.wl_from_float = true;
    return c;
}

}  // namespace

TEST(ArWlWeekRoll, TheFirstStageSetsTheMemorysClockBesideTheTimeOfWeek) {
    ArStageRig rig(baseConfig());
    ArScene s("G12", { { "G15", 3.0, 1.0 } }, System::GPS, "L1C", "L2W", gnss_test::kFL1, gnss_test::kFL2, 1e-8, 0.0);
    for (PppObservation& o : s.obs) o.time.week = kWeek + 1;
    Access::Epoch ep;
    Access::group(*rig.resolver, s.pairs, s.obs, ep);
    EXPECT_DOUBLE_EQ(ep.tow, 0.0);
    EXPECT_DOUBLE_EQ(ep.now_s, kFirstOfNext);
}

TEST(ArWlWeekRoll, ThePersistenceOfThePhasesDecisionContinuesAcrossTheRoll) {
    // Decisive for 4 since 604,710 s, last at 604,770 s; the next epoch is 0 s of the next week.
    const WlBranchRun run{ 4, kLastOfWeek - 60.0, kLastOfWeek };
    const auto at_roll = stepWlBranchPersistence(run, true, 4, kFirstOfNext, 120.0);
    EXPECT_TRUE(at_roll.keep);
    EXPECT_DOUBLE_EQ(at_roll.run.began_s, kLastOfWeek - 60.0);
    EXPECT_DOUBLE_EQ(at_roll.persisted_s, 90.0);
    EXPECT_FALSE(at_roll.ripe);
    const auto after = stepWlBranchPersistence(at_roll.run, true, 4, kFirstOfNext + 30.0, 120.0);
    EXPECT_DOUBLE_EQ(after.persisted_s, 120.0);
    EXPECT_TRUE(after.ripe);
}

TEST(ArWlWeekRoll, ThePruningKeepsARunAcrossTheRollAndDropsItAtItsAge) {
    ArStageRig rig(baseConfig());   // wl_branch_persist_s 120: a run is dropped 1,200 s after its last epoch
    Access::addBranchRun(*rig.resolver, "G15|G12|L1C|L2W", WlBranchRun{ 4, kLastOfWeek - 60.0, kLastOfWeek });
    Access::prune(*rig.resolver, kFirstOfNext);
    EXPECT_EQ(Access::branchRunCount(*rig.resolver), 1u);
    Access::prune(*rig.resolver, kLastOfWeek + 1200.0);
    EXPECT_EQ(Access::branchRunCount(*rig.resolver), 1u);
    Access::prune(*rig.resolver, kLastOfWeek + 1201.0);
    EXPECT_EQ(Access::branchRunCount(*rig.resolver), 0u);
}

TEST(ArWlWeekRoll, TheSettleTestsHistoryContinuesAcrossTheRoll) {
    ArStageRig rig(baseConfig());
    const ArScene s("G12", { { "G15", 3.0, 1.0 } });
    const std::string key = "G15|G12|L1C|L2W";
    // A free float (sigma over the held 0.01 cycle), its sigma falling, at 604,710, 604,740 and 604,770 s, then at
    // 0 s of the next week: each earlier variance is over 1.25 times the last one, so each is comparable.
    const double sigma[] = { 0.10, 0.09, 0.08 };
    for (int k = 0; k < 3; ++k)
        ASSERT_TRUE(Access::settled(*rig.resolver, key, s.pairs[0], s.pairs[1], 2.0, sigma[k],
                                    kLastOfWeek - 60.0 + 30.0 * k).has_value());
    EXPECT_EQ(Access::settleFloats(*rig.resolver, key), 3u);
    const auto at_roll = Access::settled(*rig.resolver, key, s.pairs[0], s.pairs[1], 2.0, 0.06, kFirstOfNext);
    ASSERT_TRUE(at_roll.has_value());
    EXPECT_EQ(at_roll->measured, 3);   // tested against the three floats before the roll
    EXPECT_FALSE(at_roll->refuse);
    EXPECT_EQ(Access::settleFloats(*rig.resolver, key), 4u);
}
