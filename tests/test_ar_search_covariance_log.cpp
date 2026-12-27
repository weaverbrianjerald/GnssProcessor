/**
 * @file test_ar_search_covariance_log.cpp
 * @brief Unit tests for the NLCOV line of the narrow-lane search
 *        (@c estimation.ambiguity_resolution.log_search_covariance, log only).
 *
 * Three layers.  The line's text (@ref formatSearchCovarianceLine) is checked exactly: the pairs in search order,
 * the floats, the upper triangle row by row, and @c qf=none for a formal matrix of the wrong size.  The resolver is
 * driven through resolveWlConstrained on a constructed one-pair state (as in tests/test_ar_wl_rounding.cpp): with
 * the key on the line is written with the searched float and the floored and formal variances; with the key off
 * nothing is written.  The key and its loader close the file.
 *
 * Suite names @c ArSearchCovarianceLogFormatTest, @c ArSearchCovarianceLogResolverTest and
 * @c ArSearchCovarianceLogConfigTest are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Test seam for the narrow-lane search through resolveWlConstrained (friend in AmbiguityResolver.hpp).
struct ArSearchCovarianceTestAccess {
    using Pair = AmbiguityResolver::DdPair;
    static AmbiguityResolution run(AmbiguityResolver& r, const std::vector<Pair>& pairs,
                                   const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                   const std::vector<PppObservation>& obs) {
        return r.resolveWlConstrained(pairs, x, P, {}, obs);
    }
};

} // namespace GnssProcessor

using namespace GnssProcessor;
namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// The line
// ---------------------------------------------------------------------------

TEST(ArSearchCovarianceLogFormatTest, WritesThePairsTheFloatsAndBothUpperTrianglesRowByRow) {
    Eigen::VectorXd y(3);
    y << 12.25, -3.5, 7.0;
    Eigen::MatrixXd q(3, 3);
    q << 0.04, 0.01, 0.002,
         0.01, 0.09, 0.003,
         0.002, 0.003, 0.16;
    const Eigen::MatrixXd qf = q - 0.0016 * Eigen::MatrixXd::Identity(3, 3);
    const std::string line = formatSearchCovarianceLine(1234.0, { "G01-G16", "G04-G16", "G07-G16" }, y, q, qf);
    EXPECT_EQ(line,
              "NLCOV tow=1234.0 n=3 pairs=[G01-G16 G04-G16 G07-G16] y=[12.250000 -3.500000 7.000000] "
              "q=[0.04 0.01 0.002 0.09 0.003 0.16] qf=[0.0384 0.01 0.002 0.0884 0.003 0.1584]");
}

TEST(ArSearchCovarianceLogFormatTest, TheTriangleHoldsNTimesNPlusOneOverTwoValues) {
    for (const int n : { 1, 2, 5, 9 }) {
        const Eigen::VectorXd y = Eigen::VectorXd::Zero(n);
        const Eigen::MatrixXd q = Eigen::MatrixXd::Identity(n, n);
        std::vector<std::string> labels(static_cast<std::size_t>(n), "G01-G02");
        const std::string line = formatSearchCovarianceLine(0.0, labels, y, q, q);
        const auto open = line.find(" q=[") + 4;
        const std::string tri = line.substr(open, line.find(']', open) - open);
        std::istringstream in(tri);
        int count = 0;
        for (std::string tok; in >> tok;) ++count;
        EXPECT_EQ(count, n * (n + 1) / 2) << line;
    }
}

TEST(ArSearchCovarianceLogFormatTest, AFormalMatrixOfTheWrongSizeIsWrittenAsNone) {
    Eigen::VectorXd y(2);
    y << 1.0, 2.0;
    const Eigen::MatrixXd q = Eigen::MatrixXd::Identity(2, 2) * 0.25;
    const std::string line = formatSearchCovarianceLine(10.0, { "E01-E02", "E03-E02" }, y, q, Eigen::MatrixXd());
    EXPECT_NE(line.find("q=[0.25 0 0.25] qf=none"), std::string::npos) << line;
}

TEST(ArSearchCovarianceLogFormatTest, KeepsSixSignificantDigitsForSmallVariances) {
    Eigen::VectorXd y(1);
    y << 0.0;
    Eigen::MatrixXd q(1, 1);
    q << 1.23456789e-7;
    const std::string line = formatSearchCovarianceLine(0.0, { "G01-G02" }, y, q, q);
    EXPECT_NE(line.find("q=[1.23457e-07] qf=[1.23457e-07]"), std::string::npos) << line;
}

// ---------------------------------------------------------------------------
// Through resolveWlConstrained
// ---------------------------------------------------------------------------

namespace {

constexpr double kF1 = 1575.42e6, kF2 = 1227.60e6;

double lam(double f) { return Constants::SPEED_OF_LIGHT / f; }

std::vector<ArSearchCovarianceTestAccess::Pair> onePair() {
    return { { 0, 1, "G13", "G12", "L1C" }, { 2, 3, "G13", "G12", "L2W" } };
}

/// N_1 = 8.1, N_2 = 5.1 (wide lane 3 exactly), with a tight covariance: the plain float path admits the wide lane
/// and the narrow-lane search runs on one candidate.
Eigen::VectorXd stateNearIntegers() {
    Eigen::VectorXd x(4);
    x << 8.1 * lam(kF1), 0.0, 5.1 * lam(kF2), 0.0;
    return x;
}

AmbiguityResolverConfig searchConfig(bool covariance_log) {
    AmbiguityResolverConfig c;
    c.ar_mode               = 3;
    c.wl_from_float         = true;
    c.nl_iono_free_row      = true;
    c.ratio_upper_bound     = 1e30;
    c.hold_release_cyc      = 1.0;
    c.nl_sigma_floor_cyc    = 0.04;
    c.log_search_covariance = covariance_log;
    return c;
}

struct Fixture {
    LogManager         log;
    std::ostringstream text;
    std::unique_ptr<AmbiguityResolver> resolver;

    Fixture(const AmbiguityResolverConfig& cfg, const std::string& tag) {
        const fs::path dir = gnss_test::tempDir() / ("ar_search_cov_" + tag);
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        spdlog::drop("ambiguity_resolver");
        log.initialize(dir, LogLevel::Info);
        log.getLogger("ambiguity_resolver")->sinks().push_back(
            std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        resolver = std::make_unique<AmbiguityResolver>(cfg, log);
    }
    ~Fixture() { spdlog::drop("ambiguity_resolver"); }

    std::string run(double tow) {
        PppObservation o;
        o.satellite = "G13";
        o.system    = System::GPS;
        o.time.tow  = tow;
        const Eigen::MatrixXd P = Eigen::MatrixXd::Identity(4, 4) * 1e-8;
        ArSearchCovarianceTestAccess::run(*resolver, onePair(), stateNearIntegers(), P, { o });
        log.getLogger("ambiguity_resolver")->flush();
        return text.str();
    }
};

} // namespace

TEST(ArSearchCovarianceLogResolverTest, TheKeyOnWritesOneLineWithTheSearchedFloatAndBothVariances) {
    Fixture f(searchConfig(true), "on");
    const std::string out = f.run(5000.0);
    ASSERT_NE(out.find("NL ambs, ratio="), std::string::npos) << "the search did not run:\n" << out;
    const std::regex re(R"(NLCOV tow=5000\.0 n=1 pairs=\[G13-G12\] y=\[(-?[0-9.]+)\] q=\[([-0-9.e+]+)\] qf=\[([-0-9.e+]+)\])");
    std::smatch m;
    ASSERT_TRUE(std::regex_search(out, m, re)) << out;
    // The searched float is N_1 + noise: near the integer 8 given the admitted wide lane 3.
    EXPECT_NEAR(std::stod(m[1].str()), 8.0, 0.5);
    // The floor adds 0.04^2 to the variance: q - qf is the floor's share (the formal variance is tiny here).
    const double q = std::stod(m[2].str()), qf = std::stod(m[3].str());
    EXPECT_GT(q, qf);
    EXPECT_NEAR(q - qf, 0.04 * 0.04, 1e-6);
    // One line per search.
    EXPECT_EQ(out.find("NLCOV", out.find("NLCOV") + 1), std::string::npos) << out;
}

TEST(ArSearchCovarianceLogResolverTest, TheKeyOffWritesNothing) {
    Fixture f(searchConfig(false), "off");
    const std::string out = f.run(5000.0);
    ASSERT_NE(out.find("NL ambs, ratio="), std::string::npos) << "the search did not run:\n" << out;
    EXPECT_EQ(out.find("NLCOV"), std::string::npos) << out;
}

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

namespace {

bool loadAr(const std::string& ar_body, GnssConfig& cfg, const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("ar_search_cov_cfg_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    const fs::path file = dir / "config.json";
    {
        std::ofstream f(file);
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS"] },
                  "estimation": { "ambiguity_resolution": { )" << ar_body << R"( } } })";
    }
    const bool ok = cfg.loadFromJson(file, log);
    spdlog::drop("gnss_config");
    return ok;
}

} // namespace

TEST(ArSearchCovarianceLogConfigTest, TheDefaultIsOffInTheStructTheConfigAndTheLoadedFile) {
    EXPECT_FALSE(AmbiguityResolverConfig{}.log_search_covariance);
    EXPECT_FALSE(GnssConfig{}.getArLogSearchCovariance());
    GnssConfig cfg;
    ASSERT_TRUE(loadAr(R"("mode": 3)", cfg, "default"));
    EXPECT_FALSE(cfg.getArLogSearchCovariance());
    EXPECT_FALSE(makeAmbiguityResolverConfig(cfg).log_search_covariance);
}

TEST(ArSearchCovarianceLogConfigTest, TheKeyReachesTheResolver) {
    GnssConfig cfg;
    ASSERT_TRUE(loadAr(R"("mode": 3, "log_search_covariance": true)", cfg, "on"));
    EXPECT_TRUE(cfg.getArLogSearchCovariance());
    EXPECT_TRUE(makeAmbiguityResolverConfig(cfg).log_search_covariance);
}
