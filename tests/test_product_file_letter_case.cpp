/**
 * @file test_product_file_letter_case.cpp
 * @brief A product file is taken in any letter case of its extension.
 *
 * PathResolver finds a file named ".sp3" as well as ".SP3".  The parser's lists, the
 * configuration's lookup by type and the a priori identity of a network product read the
 * resolved list, so each must take the same files: a file one of them passes over leaves the
 * run without orbits, and no line says so.
 *
 * Suite name @c ProductFileLetterCase is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/FileExtension.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/ProductParser.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

namespace fs = std::filesystem;

/// An empty file of that name in the test's folder.
fs::path touch(const std::string& name) {
    const fs::path p = gnss_test::tempDir() / name;
    std::ofstream(p) << "";
    return p;
}

}  // namespace

TEST(ProductFileLetterCase, TheExtensionIsComparedWithoutItsCase) {
    EXPECT_TRUE(hasFileExtension("a/b.SP3", ".SP3"));
    EXPECT_TRUE(hasFileExtension("a/b.sp3", ".SP3"));
    EXPECT_TRUE(hasFileExtension("a/igs20.ATX", ".atx"));
    EXPECT_FALSE(hasFileExtension("a/b.sp3.gz", ".SP3"));
    EXPECT_FALSE(hasFileExtension("a/b.sp33", ".SP3"));
    EXPECT_FALSE(hasFileExtension("a/sp3", ".SP3"));
}

TEST(ProductFileLetterCase, ALowerCaseOrbitAndClockFileIsRead) {
    const fs::path sp3 = touch("cod0mgxfin_20261430000_01d_05m_orb.sp3");
    const fs::path clk = touch("cod0mgxfin_20261430000_01d_30s_clk.clk");
    const fs::path upper = touch("COD0MGXFIN_20261440000_01D_05M_ORB.SP3");
    GnssConfig config;
    config.setProductPaths({ sp3, clk, upper });

    // Another test in the binary may have registered these names; initialize() throws on a duplicate.
    spdlog::drop("gnss_processor");
    spdlog::drop("product_parser");
    LogManager log;
    log.initialize(gnss_test::tempDir(), LogLevel::Info);
    const ProductParser parser(config, log);
    EXPECT_EQ(parser.getOrbitPaths(), (std::vector<fs::path>{ sp3, upper }));
    EXPECT_EQ(parser.getClockPaths(), (std::vector<fs::path>{ clk }));

    EXPECT_EQ(config.getProductPath("SP3"), sp3);
    EXPECT_EQ(config.getProductPath("CLK"), clk);
    EXPECT_TRUE(config.getProductPath("ERP").empty());
}

TEST(ProductFileLetterCase, TheNetworkProductNamesALowerCaseFile) {
    const double t0 = TimeUtils::continuousGpsSeconds(TimeUtils::gregorianGpsToGpsTime(2026, 5, 23, 0, 0, 0.0));
    const std::string id = aprioriIdentityForWindow(
        { "COD0MGXFIN_20261430000_01D_05M_ORB.sp3", "COD0MGXFIN_20261430000_01D_30S_CLK.clk" }, t0, t0 + 3600.0);
    EXPECT_EQ(id, "COD0MGXFIN_20261430000_01D_05M_ORB.sp3+COD0MGXFIN_20261430000_01D_30S_CLK.clk");
}

}  // namespace GnssProcessor
