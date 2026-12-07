/**
 * @file test_slip_reset_watch.cpp
 * @brief The record of a slip test's resets (slip/SlipResetWatch.hpp): the others that leave the held set, the reset
 *        satellites held again, and the two texts.
 */

#include <gtest/gtest.h>

#include "slip/SlipResetWatch.hpp"

#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

using Held = std::set<std::string>;

SlipReset resetOf(const std::string& sat, bool held, int ambiguities = 2) {
    SlipReset r;
    r.satellite   = sat;
    r.held        = held;
    r.ambiguities = ambiguities;
    return r;
}

/// One epoch with @p held held and the resets of @p resets; what its start shows.
SlipResetWatch::Census epoch(SlipResetWatch& watch, const Held& held, const Held& resets = {}) {
    const SlipResetWatch::Census census = watch.begin(held);
    for (const std::string& sat : resets) watch.add(resetOf(sat, held.count(sat) > 0));
    watch.end(held);
    return census;
}

TEST(SlipResetWatchTest, AnOtherThatLeavesAfterAResetOfAHeldSatelliteIsCounted) {
    SlipResetWatch watch;
    epoch(watch, { "G03", "G04", "G31" }, { "G04" });
    const auto census = epoch(watch, { "G03" });
    EXPECT_EQ(census.reset, "G04");
    EXPECT_EQ(census.left, std::vector<std::string>{ "G31" });   // G04 was reset itself
    EXPECT_EQ(watch.counts().left_held, 1);
    EXPECT_EQ(watch.counts().left_float, 0);
}

TEST(SlipResetWatchTest, AfterAResetOfAFloatSatelliteItIsCountedApart) {
    SlipResetWatch watch;
    epoch(watch, { "G03", "G31" }, { "G04", "G26" });
    const auto census = epoch(watch, { "G03" });
    EXPECT_EQ(census.reset, "G04 G26");
    EXPECT_EQ(watch.counts().left_float, 1);
    EXPECT_EQ(watch.counts().left_held, 0);
}

TEST(SlipResetWatchTest, OnlyTheEpochAfterAResetIsRead) {
    SlipResetWatch watch;
    epoch(watch, { "G03", "G31" }, { "G04" });
    EXPECT_TRUE(epoch(watch, { "G03", "G31" }).left.empty());
    EXPECT_TRUE(epoch(watch, {}).left.empty());
    EXPECT_TRUE(epoch(watch, { "G03" }).left.empty());
    EXPECT_EQ(watch.counts().left_float + watch.counts().left_held, 0);
}

TEST(SlipResetWatchTest, AHeldSatelliteThatWasResetIsFollowedUntilItIsHeldAgain) {
    SlipResetWatch watch;
    epoch(watch, { "G03", "G04" }, { "G03", "G04" });
    epoch(watch, {});
    EXPECT_TRUE(epoch(watch, {}).back.empty());
    EXPECT_EQ(watch.counts().not_back, 2);
    const auto census = epoch(watch, { "G04" });
    ASSERT_EQ(census.back.size(), 1u);
    EXPECT_EQ(census.back.at("G04"), 3);
    EXPECT_EQ(watch.counts().back, 1);
    EXPECT_EQ(watch.counts().back_epochs, 3);
    EXPECT_EQ(watch.counts().not_back, 1);
}

TEST(SlipResetWatchTest, AFloatSatelliteThatWasResetIsNotFollowed) {
    SlipResetWatch watch;
    epoch(watch, { "G03" }, { "G04" });
    EXPECT_TRUE(epoch(watch, { "G03", "G04" }).back.empty());
    EXPECT_EQ(watch.counts().not_back, 0);
}

TEST(SlipResetWatchTest, TheCountsAreOfWhatTheResetsMet) {
    SlipResetWatch watch;
    watch.begin({ "G31" });
    SlipReset r = resetOf("G31", true);
    r.reference = r.pivot = r.with_other = true;
    watch.add(r);
    watch.add(resetOf("G04", false, 0));
    watch.end({ "G31" });
    EXPECT_EQ(watch.counts().text("another test"),
              "flags on held 1, reference 1, pivot 1, with another test 1; ambiguities reset 2, none live 1; others "
              "leaving the held set after a flag of a float satellite 0, of a held one 0; held again 0 (mean 0.0 "
              "epochs), not yet 1");
}

TEST(SlipResetWatchTest, AResetSaysWhatItMet) {
    SlipReset r = resetOf("G31", true);
    EXPECT_EQ(r.text("a mandate"), "held, 2 ambiguities reset");
    r.reference = r.pivot = r.with_other = true;
    EXPECT_EQ(r.text("a mandate"), "held, reference, pivot, with a mandate, 2 ambiguities reset");
    EXPECT_EQ(resetOf("G04", false, 1).text("a mandate"), "float, 1 ambiguity reset");
}

} // namespace
} // namespace GnssProcessor
