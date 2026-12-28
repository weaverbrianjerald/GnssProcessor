/**
 * @file test_config_signal_priorities.cpp
 * @brief The report of a constellation named in processing.active_systems without a signal-priority list
 *        (the rule of the loader, and its warning).
 *
 * Without a list a constellation admits no signal: the user's model skips its satellites, on one path without a word,
 * so a GPS + BeiDou configuration that forgets the BeiDou list runs as GPS only.  The loader reports every such
 * constellation through @c detail::activeSystemsWithoutPriorities; these tests pin that rule.
 */

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

#include "config/GnssConfigJsonHelpers.hpp"

using namespace GnssProcessor;

namespace {
using Lists = std::map<std::string, std::vector<std::string>>;
}

// A named BeiDou without its list is reported; GPS with its list is not.
TEST(ConfigSignalPriorities, MissingBeiDouListIsReported) {
    const Lists lists{ { "GPS", { "C1C", "L1C", "C2W", "L2W" } } };
    EXPECT_EQ(detail::activeSystemsWithoutPriorities({ "GPS", "BeiDou" }, lists),
              (std::vector<std::string>{ "BeiDou" }));
}

// Every constellation with a non-empty list passes; the order of the report is the configuration's.
TEST(ConfigSignalPriorities, ReportFollowsActiveSystemsOrder) {
    const Lists lists{ { "GPS", { "C1C" } }, { "BeiDou", { "C2I", "L2I", "C6I", "L6I" } } };
    EXPECT_TRUE(detail::activeSystemsWithoutPriorities({ "GPS", "BeiDou" }, lists).empty());
    EXPECT_EQ(detail::activeSystemsWithoutPriorities({ "QZSS", "GPS", "Galileo" }, lists),
              (std::vector<std::string>{ "QZSS", "Galileo" }));
}

// An empty list admits nothing either and is reported; a list for an inactive constellation is not this report's.
TEST(ConfigSignalPriorities, EmptyListIsReportedInactiveListIgnored) {
    const Lists lists{ { "GPS", { "C1C" } }, { "BeiDou", {} }, { "Galileo", { "C1C" } } };
    EXPECT_EQ(detail::activeSystemsWithoutPriorities({ "GPS", "BeiDou" }, lists),
              (std::vector<std::string>{ "BeiDou" }));
}
