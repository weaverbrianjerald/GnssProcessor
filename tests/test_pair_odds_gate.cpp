/**
 * @file test_pair_odds_gate.cpp
 * @brief Unit tests for the per-pair odds gate (@c estimation.ambiguity_resolution.nl_pair_odds_gate): suite
 *        PairOddsGate.
 *
 * Each pair of an admitted fix must reach the fix's own success-rate bar given where its float sits: odds of the nearest
 * integer against the next, exp((1 - 2|f|) / (2 s^2)), of at least 1 / (1 - min_success_rate).  Covered: the WUH2 case
 * of card GL5U3 (f 0.448 with s 0.219: odds about 3) is refused; a float near its integer (f 0.05, s 0.05) is admitted;
 * the level follows the bar (a pair at odds of about 245 passes a bar of 0.99 and fails 0.999); the worst pair is the
 * one named; a pair without a stated sd carries no information and does not refuse; the loader's default and parse.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/FixingGateForms.hpp"
#include "logging/LogManager.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <vector>
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

TEST(PairOddsGate, TheWuh2FixIsRefused) {
    const PairOddsTest t = testPairsByOdds({ 0.448 }, { 0.219 }, 0.999);
    EXPECT_TRUE(t.refuse);
    EXPECT_NEAR(std::exp(t.min_log_odds), 2.96, 0.05);
    EXPECT_NEAR(std::exp(t.log_level), 1000.0, 1e-6);
}

TEST(PairOddsGate, AFloatNearItsIntegerIsAdmitted) {
    const PairOddsTest t = testPairsByOdds({ 0.05 }, { 0.05 }, 0.999);
    EXPECT_FALSE(t.refuse);
    EXPECT_NEAR(t.min_log_odds, 180.0, 1e-9);
}

TEST(PairOddsGate, TheLevelFollowsTheSuccessRateBar) {
    // log-odds (1 - 0.6) / (2 * 0.2^2) = 5.0: odds about 148, above 1 / (1 - 0.99) = 100, below 1e3.
    EXPECT_FALSE(testPairsByOdds({ 0.3 }, { 0.2 }, 0.99).refuse);
    EXPECT_TRUE(testPairsByOdds({ 0.3 }, { 0.2 }, 0.999).refuse);
    EXPECT_NEAR(testPairsByOdds({ 0.3 }, { 0.2 }, 0.99).log_level, std::log(100.0), 1e-12);
}

TEST(PairOddsGate, TheWorstPairIsNamedAndAPairWithoutAnSdDoesNotRefuse) {
    const PairOddsTest t = testPairsByOdds({ 0.02, 0.41, 0.10, 0.30 }, { 0.05, 0.15, 0.0, 0.10 }, 0.999);
    EXPECT_EQ(t.worst, 1);   // (1 - 0.82) / (2 * 0.0225) = 4.0, the smallest; pair 2 has no sd (infinite odds)
    EXPECT_TRUE(t.refuse);
    EXPECT_TRUE(std::isinf(pairIntegerLogOdds(0.10, 0.0)));
}

TEST(PairOddsGate, LoaderDefaultsOffAndParsesOnWithThePairTest) {
    namespace fs = std::filesystem;
    const auto load = [](const char* json, const char* tag, GnssConfig& cfg, LogManager& log) {
        const fs::path p = gnss_test::tempDir() / (std::string("gnss_pair_odds_") + tag + ".json");
        {
            std::ofstream f(p);
            f << json;
        }
        EXPECT_TRUE(cfg.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
    };
    LogManager log;
    GnssConfig off, on, alone;
    load(R"({ })", "off", off, log);
    load(R"({ "estimation": { "ambiguity_resolution": { "nl_pair_sigma_test": true, "nl_pair_odds_gate": true } } })",
         "on", on, log);
    load(R"({ "estimation": { "ambiguity_resolution": { "nl_pair_odds_gate": true } } })", "alone", alone, log);
    EXPECT_FALSE(off.getArNlPairOddsGate());
    EXPECT_TRUE(on.getArNlPairOddsGate());
    EXPECT_FALSE(alone.getArNlPairOddsGate());   // read only with the pair test
}
