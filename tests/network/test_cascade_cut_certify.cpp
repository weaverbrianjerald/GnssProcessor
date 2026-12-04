/**
 * @file test_cascade_cut_certify.cpp
 * @brief The certification of a cascade's third-band cut from its crossing held links
 *        (network.ring_fix.cascade_cut_certify; ringFixCutCertify).
 *
 * The loader's default is off and the key is refused without a cascade or without the agreement level.  The test
 * certifies links whose departures sit at 0 within their sigmas, refuses a step of one cycle (the odds), refuses links
 * that disagree (the chi-square), refuses fewer than two links read, skips a link without a usable sigma, and reads the
 * sigma scale into the odds.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/RingFix.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p ring_fix as the network's ring_fix members (empty: no ring_fix).
std::string configText(const std::string& ring_fix) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + (ring_fix.empty() ? std::string() : "    \"ring_fix\": { " + ring_fix + " },\n") +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// A loaded network configuration (the file removed after the load).
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& ring_fix) {
        const fs::path p = gnss_test::tempDir() / ("ccc_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(ring_fix);
        }
        try {
            ok = cfg.loadFromJson(p, log);
        } catch (const std::exception&) {
            ok = false;
        }
        std::error_code ec;
        fs::remove(p, ec);
    }
};

constexpr double kAlpha = 0.001;

}  // namespace

// ---------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------

TEST(CascadeCutCertifyLoader, DefaultIsOff) {
    Loaded L("default", "");
    ASSERT_TRUE(L.ok);
    EXPECT_FALSE(L.cfg.getNetworkConfig().ring_fix.cascade_cut_certify);
}

TEST(CascadeCutCertifyLoader, RefusedWithoutCascadeOrLevel) {
    Loaded no_cascade("nocascade", "\"cascade_cut_certify\": true");
    EXPECT_FALSE(no_cascade.ok);
    Loaded no_level("nolevel", "\"cascade\": [ \"G:L1C/L2W>L5Q\" ], \"cascade_cut_certify\": true");
    EXPECT_FALSE(no_level.ok);
}

// ---------------------------------------------------------------------------
// The test
// ---------------------------------------------------------------------------

TEST(CascadeCutCertifyTest, CertifiesAStepOfZero) {
    const RingFixCutCertify v = ringFixCutCertify({0.02, -0.01, 0.00, 0.03}, {0.05, 0.05, 0.06, 0.05}, 1.0, kAlpha);
    EXPECT_TRUE(v.certified);
    EXPECT_EQ(v.n, 4);
    EXPECT_NEAR(v.k, (0.02 / 0.0025 - 0.01 / 0.0025 + 0.0 + 0.03 / 0.0025) / (3.0 / 0.0025 + 1.0 / 0.0036), 1e-12);
    EXPECT_GT(v.log_odds, kRingFixMinLogOdds);
    EXPECT_LE(v.chi2, v.chi2_crit);
    EXPECT_STREQ(v.reason, "");
}

TEST(CascadeCutCertifyTest, RefusesAStepOfOneCycle) {
    // Every link one cycle off its held integers: the step is 1, the odds of 0 are nil.
    const RingFixCutCertify v = ringFixCutCertify({1.01, 0.98, 1.02}, {0.05, 0.05, 0.05}, 1.0, kAlpha);
    EXPECT_FALSE(v.certified);
    EXPECT_STREQ(v.reason, "odds");
    EXPECT_NEAR(v.k, 1.0033333333333334, 1e-12);
}

TEST(CascadeCutCertifyTest, RefusesLinksThatDisagree) {
    // Two links at 0, one a cycle off: the mean sits at 1/3 with odds of 0 still above the level (log-odds 200), so
    // the disagreement refuses (chi-square 266.7 against chi2(2, 0.999) = 13.8); with tight sigmas and a mean at 0,
    // the disagreement alone refuses again.
    const RingFixCutCertify a = ringFixCutCertify({0.0, 0.0, 1.0}, {0.05, 0.05, 0.05}, 1.0, kAlpha);
    EXPECT_FALSE(a.certified);
    EXPECT_STREQ(a.reason, "consistency");
    EXPECT_NEAR(a.chi2, (2.0 / 9.0 + 4.0 / 9.0) / 0.0025, 1e-9);
    const RingFixCutCertify b = ringFixCutCertify({0.30, -0.30, 0.0, 0.0}, {0.02, 0.02, 0.02, 0.02}, 1.0, kAlpha);
    EXPECT_FALSE(b.certified);
    EXPECT_STREQ(b.reason, "consistency");
    EXPECT_NEAR(b.k, 0.0, 1e-12);
    EXPECT_GT(b.chi2, b.chi2_crit);
}

TEST(CascadeCutCertifyTest, RefusesFewerThanTwoLinksRead) {
    const RingFixCutCertify one = ringFixCutCertify({0.0}, {0.01}, 1.0, kAlpha);
    EXPECT_FALSE(one.certified);
    EXPECT_STREQ(one.reason, "few_links");
    // A link without a usable sigma or with a non-finite departure is not read.
    const RingFixCutCertify skip =
        ringFixCutCertify({0.0, std::numeric_limits<double>::quiet_NaN(), 0.01}, {0.02, 0.02, 0.0}, 1.0, kAlpha);
    EXPECT_EQ(skip.n, 1);
    EXPECT_STREQ(skip.reason, "few_links");
}

TEST(CascadeCutCertifyTest, TheSigmaScaleEntersTheOdds) {
    // Two links at 0.1 with sigma 0.1: certified at scale 1 (log-odds 0.8 / (2 * 0.005) = 80), refused at scale 3
    // (the standard error triples, the log-odds fall below ln 1e6).
    const RingFixCutCertify s1 = ringFixCutCertify({0.1, 0.1}, {0.1, 0.1}, 1.0, kAlpha);
    EXPECT_TRUE(s1.certified);
    EXPECT_NEAR(s1.log_odds, 80.0, 1e-9);
    const RingFixCutCertify s3 = ringFixCutCertify({0.1, 0.1}, {0.1, 0.1}, 3.0, kAlpha);
    EXPECT_NEAR(s3.log_odds, 80.0 / 9.0, 1e-9);
    EXPECT_FALSE(s3.certified);
    EXPECT_STREQ(s3.reason, "odds");
}
