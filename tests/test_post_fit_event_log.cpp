/**
 * @file test_post_fit_event_log.cpp
 * @brief The post-fit phase-row events of the run's default log (filter/PostFitEventLog): one line per reset or
 *        exclusion with its rule, one line at the rows' return (either end of a between-satellite row), the plain
 *        lines in order, the hand-over of the pending lines, and the run-end counters by rule.
 */

#include <gtest/gtest.h>

#include "filter/PostFitEventLog.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

// A reset and an exclusion each write one line and key their signals as out; the counters split by rule and kind.
TEST(PostFitEventLog, NoteWritesOneLineAndKeysTheRows) {
    PostFitEventLog log;
    log.note(PostFitRule::Identification, true, "G09", { "L1C", "L2W" }, "T 206.0 > 21.1");
    log.note(PostFitRule::HeldLeftOut, false, "G06", { "L1C" }, "|s| 7.62 > 5.00, residual -0.0510 m");
    ASSERT_EQ(log.lines.size(), 2u);
    EXPECT_EQ(log.lines[0], "Post-fit phase reset by the identification rule: G09 L1C L2W; T 206.0 > 21.1");
    EXPECT_EQ(log.lines[1],
              "Post-fit phase exclusion by the held left out rule: G06 L1C; |s| 7.62 > 5.00, residual -0.0510 m");
    EXPECT_EQ(log.out.size(), 3u);
    EXPECT_EQ(log.resets[static_cast<std::size_t>(PostFitRule::Identification)], 1);
    EXPECT_EQ(log.exclusions[static_cast<std::size_t>(PostFitRule::HeldLeftOut)], 1);
    EXPECT_EQ(log.exclusions[static_cast<std::size_t>(PostFitRule::Identification)], 0);
}

// A row comes back when a later first pass carries it, as primary or as the pivot end; an absent row stays out.
TEST(PostFitEventLog, ReturnOnEitherEndOfTheRow) {
    PostFitEventLog log;
    log.note(PostFitRule::WorstRow, true, "G06", { "L1C" }, "");
    log.note(PostFitRule::PivotHandover, true, "G21", {}, "");
    log.note(PostFitRule::OldPivot, true, "G21", { "L2W" }, "");
    log.note(PostFitRule::Floor, false, "G11", { "L1C" }, "");
    log.take();
    log.noteReturns({ "G06-G12", "G05-G21", "G06-G12" }, { "L1C", "L2W", "L2W" });
    ASSERT_EQ(log.lines.size(), 2u);
    EXPECT_EQ(log.lines[0], "Post-fit phase row back: G06 L1C (out by the worst-row rule)");
    EXPECT_EQ(log.lines[1], "Post-fit phase row back: G21 L2W (out by the old pivot rule)");
    EXPECT_EQ(log.returns, 2);
    ASSERT_EQ(log.out.size(), 1u);
    EXPECT_EQ(log.out.begin()->first, "G11_L1C");
    log.noteReturns({ "G06-G12" }, { "L1C" });   // already back: no second line
    EXPECT_EQ(log.returns, 2);
}

// Plain lines keep their order; take hands them over once.
TEST(PostFitEventLog, TakeHandsOverOnce) {
    PostFitEventLog log;
    log.line("Innovation identification step 1: G09 T 206.0 > 21.1 (not clear)");
    log.note(PostFitRule::IdentificationPair, true, "G09", { "L1C" }, "");
    log.line("Code re-seed of ambiguity G09 L1C by the identification rule: floating");
    const std::vector<std::string> first = log.take();
    ASSERT_EQ(first.size(), 3u);
    EXPECT_EQ(first[1], "Post-fit phase reset by the identification pair rule: G09 L1C");
    EXPECT_TRUE(log.take().empty());
}

// The run-end line lists every rule with resets / exclusions, the returns and the rows still out.
TEST(PostFitEventLog, RunEndLineByRule) {
    PostFitEventLog log;
    log.note(PostFitRule::WorstRowCorrelated, true, "G25", { "L2W" }, "");
    log.note(PostFitRule::CoherentPivot, true, "G12", { "L1C" }, "");
    log.noteReturns({ "G25-G12" }, { "L2W" });
    const std::string line = log.runEndLine();
    EXPECT_NE(line.find("worst-row correlated 1 / 0"), std::string::npos) << line;
    EXPECT_NE(line.find("coherent pivot 1 / 0"), std::string::npos) << line;
    EXPECT_NE(line.find("non-pivot multi-band slip 0 / 0"), std::string::npos) << line;
    EXPECT_NE(line.find("rows back 1, still out at the end 1"), std::string::npos) << line;
    for (std::size_t r = 0; r < kPostFitRuleCount; ++r)
        EXPECT_STRNE(postFitRuleName(static_cast<PostFitRule>(r)), "?");
}
