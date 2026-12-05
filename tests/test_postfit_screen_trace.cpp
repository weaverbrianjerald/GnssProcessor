/**
 * @file test_postfit_screen_trace.cpp
 * @brief The post-fit screen's trace (filter/PostFitScreenTrace): the row format, the re-admission edge of a code
 *        exclusion with its streak, the run-end line, the three filter keys (defaults, parse, refusals) and the
 *        resolver's counter of hold releases by the screen.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/PostFitScreenTrace.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

PostFitScreenRow codeOut(const std::string& sat, const std::string& sig, double sres) {
    PostFitScreenRow r;
    r.sat = sat;
    r.sig = sig;
    r.action = PostFitScreenAction::CodeExcluded;
    r.rule = "worst-row";
    r.sres = sres;
    r.residual_m = 2.5;
    r.sigma_m = 0.4;
    return r;
}

PostFitCommittedRow carried(const std::string& sat, const std::string& sig) {
    return PostFitCommittedRow{ sat, sig, 0.8, 0.31, 0.39 };
}

/// A network producer config whose filter object body is @p filter_body.
std::string configJson(const std::string& filter_body) {
    return R"({
      "processing": { "mode": "ppp-rtk-network", "active_systems": ["GPS"],
                      "signal_priorities": { "GPS": "WC" } },
      "filter": { )" + filter_body + R"( },
      "network": {
        "clock_datum_station": "AAAA",
        "stations": [
          { "name": "AAAA", "position_ecef": [ -2493304.99, -4655214.79, 3565497.67 ] },
          { "name": "BBBB", "position_ecef": [ -2281621.75, -1453585.08, 5756964.89 ] }
        ]
      }
    })";
}

/// Loads @p filter_body; a refusal (false or a throw) reads false.
bool loadFilter(const std::string& filter_body, GnssConfig& cfg) {
    LogManager log;
    const fs::path dir = gnss_test::tempDir() / "postfit_screen_trace_logs";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    const fs::path path = dir / "postfit_screen_trace.json";
    {
        std::ofstream f(path);
        f << configJson(filter_body);
    }
    bool ok = false;
    try {
        ok = cfg.loadFromJson(path, log);
    } catch (const std::exception&) {
        ok = false;
    }
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    return ok;
}

} // namespace

// The row is stamped like closed_loop_trace.csv; a number not known is written empty.
TEST(PostFitScreenTrace, RowFormatAndEmptyUnknowns) {
    PostFitScreenRow r = codeOut("G24", "C2W", 7.1234);
    r.held = true;
    r.streak = 3;
    EXPECT_EQ(formatPostFitScreenRow(2421, 302400.0, r),
              "2421,302400.000,G24,C2W,code_excluded,worst-row,7.123,2.5000,0.4000,1,3\n");
    PostFitScreenRow reset;
    reset.sat = "*";
    reset.action = PostFitScreenAction::CompleteReset;
    reset.rule = "backstop n/total > share";
    reset.sres = reset.residual_m = reset.sigma_m = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(formatPostFitScreenRow(2421, 30.0, reset), "2421,30.000,*,,complete_reset,backstop n/total > share,,,,0,0\n");
    EXPECT_EQ(std::string(kPostFitScreenTraceHeader), "week,tow,sat,sig,action,rule,sres,residual_m,sigma_m,held,streak\n");
}

// Every action has its own name.
TEST(PostFitScreenTrace, ActionNames) {
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::CodeExcluded), "code_excluded");
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::CodeReadmitted), "code_readmitted");
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::PhaseReset), "phase_reset");
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::PhaseExcluded), "phase_excluded");
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::HuberInflated), "huber_inflated");
    EXPECT_STREQ(postFitScreenActionName(PostFitScreenAction::CompleteReset), "complete_reset");
}

// A code row out at two epochs, absent at the third (not back), carried at the fourth: one re-admission with the
// run's length and the committed statistic.
TEST(PostFitScreenTrace, ReadmissionEdgeWithStreak) {
    PostFitScreenLedger led;
    auto e1 = led.closeEpoch({ codeOut("G24", "C2W", 7.0) }, { carried("G10", "C1C") });
    ASSERT_EQ(e1.size(), 1u);
    EXPECT_EQ(e1[0].streak, 1);
    auto e2 = led.closeEpoch({ codeOut("G24", "C2W", 6.5) }, { carried("G10", "C1C") });
    ASSERT_EQ(e2.size(), 1u);
    EXPECT_EQ(e2[0].streak, 2);
    auto e3 = led.closeEpoch({}, { carried("G10", "C1C") });
    EXPECT_TRUE(e3.empty()) << "absent from the update is not back";
    EXPECT_EQ(led.pending.size(), 1u);
    auto e4 = led.closeEpoch({}, { carried("G10", "C1C"), carried("G24", "C2W") });
    ASSERT_EQ(e4.size(), 1u);
    EXPECT_EQ(e4[0].action, PostFitScreenAction::CodeReadmitted);
    EXPECT_EQ(e4[0].rule, "re-test");
    EXPECT_EQ(e4[0].sat, "G24");
    EXPECT_EQ(e4[0].sig, "C2W");
    EXPECT_EQ(e4[0].streak, 2);
    EXPECT_DOUBLE_EQ(e4[0].sres, 0.8);
    EXPECT_TRUE(led.pending.empty());
    EXPECT_EQ(led.counts[static_cast<std::size_t>(PostFitScreenAction::CodeExcluded)], 2);
    EXPECT_EQ(led.counts[static_cast<std::size_t>(PostFitScreenAction::CodeReadmitted)], 1);
    EXPECT_EQ(led.epochs_with_rows, 3);
}

// Two exclusions of one row in one epoch (two passes) extend its run once; a row excluded again is not re-admitted.
TEST(PostFitScreenTrace, OneStreakStepPerEpochAndNoReadmissionWhileOut) {
    PostFitScreenLedger led;
    auto e1 = led.closeEpoch({ codeOut("G05", "C1C", 9.0), codeOut("G05", "C1C", 6.1) }, { carried("G05", "C1C") });
    ASSERT_EQ(e1.size(), 2u);
    EXPECT_EQ(e1[0].streak, 1);
    EXPECT_EQ(e1[1].streak, 1);
    EXPECT_EQ(led.pending.at("G05_C1C"), 1);
    EXPECT_EQ(led.counts[static_cast<std::size_t>(PostFitScreenAction::CodeReadmitted)], 0);
}

// Phase rows pass through counted; the run-end line names every count and the rows still out.
TEST(PostFitScreenTrace, RunEndLine) {
    PostFitScreenLedger led;
    PostFitScreenRow ph;
    ph.sat = "G07";
    ph.sig = "L2W";
    ph.action = PostFitScreenAction::PhaseReset;
    ph.rule = "identification";
    led.closeEpoch({ ph, codeOut("G24", "C2W", 7.0) }, {});
    led.held_releases = 1;
    EXPECT_EQ(led.runEndLine(),
              "Post-fit screen trace (filter.trace_postfit_screen): 2 rows in 1 epochs: code excluded 1, code "
              "re-admitted 0, phase reset 1, phase excluded 0, Huber inflated 0, complete resets 0; code rows still "
              "out at the end 1; hold releases by the post-fit screen 1 (telemetry only: the held memory is kept)");
}

// The keys at their defaults are today's constants and the trace is off.
TEST(PostFitScreenConfig, DefaultsAreTodaysValues) {
    GnssConfig cfg;
    ASSERT_TRUE(loadFilter("\"stochastic_model\": \"elevation\"", cfg));
    EXPECT_DOUBLE_EQ(cfg.getResidualThreshold(), 6.0);
    EXPECT_DOUBLE_EQ(cfg.getBadMeasPercent(), 0.5);
    EXPECT_FALSE(cfg.tracePostfitScreen());
    EXPECT_FALSE(cfg.deriveClosedLoopConsumerConfig().tracePostfitScreen());
}

// The keys parse and reach the consumer's config (the replay's user reads it).
TEST(PostFitScreenConfig, KeysParseAndReachTheConsumer) {
    GnssConfig cfg;
    ASSERT_TRUE(loadFilter("\"postfit_residual_threshold\": 4.5, \"postfit_bad_share\": 0.25, "
                           "\"trace_postfit_screen\": true", cfg));
    EXPECT_DOUBLE_EQ(cfg.getResidualThreshold(), 4.5);
    EXPECT_DOUBLE_EQ(cfg.getBadMeasPercent(), 0.25);
    EXPECT_TRUE(cfg.tracePostfitScreen());
    const GnssConfig consumer = cfg.deriveClosedLoopConsumerConfig();
    EXPECT_TRUE(consumer.tracePostfitScreen());
    EXPECT_DOUBLE_EQ(consumer.getResidualThreshold(), 4.5);
}

// Out-of-range values are refused.
TEST(PostFitScreenConfig, OutOfRangeIsRefused) {
    for (const char* body : { "\"postfit_residual_threshold\": 0.0", "\"postfit_residual_threshold\": -1.0",
                              "\"postfit_residual_threshold\": 2000.0", "\"postfit_bad_share\": 0.0",
                              "\"postfit_bad_share\": 1.5" }) {
        GnssConfig cfg;
        EXPECT_FALSE(loadFilter(body, cfg)) << body;
    }
}

// The resolver counts the screen's hold releases apart from its own kinds.
TEST(PostFitScreenTrace, ResolverCountsTheScreensReleasesApart) {
    LogManager log;
    AmbiguityResolverConfig c;
    c.ar_mode = 0;
    AmbiguityResolver resolver(c, log);
    EXPECT_EQ(resolver.postFitScreenReleaseCount(), 0);
    resolver.notePostFitScreenRelease();
    resolver.notePostFitScreenRelease();
    EXPECT_EQ(resolver.postFitScreenReleaseCount(), 2);
    EXPECT_EQ(resolver.holdReleaseCount(), 0);
    EXPECT_EQ(resolver.partnerReleaseCount(), 0);
}
