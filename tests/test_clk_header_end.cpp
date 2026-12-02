/**
 * @file test_clk_header_end.cpp
 * @brief Where the clock reader's header ends: the first record after END OF HEADER is data and
 *        is kept.
 *
 * The header loop once ended with `while (std::getline(file, line) && in_header)`, which read and
 * dropped the line after END OF HEADER.  Locked here: a file whose first record is a satellite (AS)
 * record keeps it; a file whose first record is a receiver (AR) record gives the satellite records only.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/ProductParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

fs::path writeFile(const std::string& name, const std::string& text) {
    const fs::path p = gnss_test::tempDir() / name;
    std::ofstream(p, std::ios::binary) << text;
    return p;
}

double tow(int hh, int mm, double ss) { return TimeUtils::gregorianGpsToGpsTime(2024, 5, 8, hh, mm, ss).tow; }

const char* kClkHeader =
    "     3.00           C                                       RINEX VERSION / TYPE\n"
    "    30.000                                                  INTERVAL\n"
    "                                                            END OF HEADER\n";

const char* kClkSatellites =
    "AS G01  2024 05 08 00 00  0.000000  1    1.234567890123E-04\n"
    "AS G02  2024 05 08 00 00  0.000000  1   -2.300000000000E-05\n"
    "AS G01  2024 05 08 00 00 30.000000  1    1.234600000000E-04\n"
    "AS G02  2024 05 08 00 00 30.000000  1   -2.300100000000E-05\n";

std::vector<std::pair<std::string, double>> samplesOf(const std::vector<ClockData>& clocks) {
    std::vector<std::pair<std::string, double>> s;
    for (const auto& c : clocks) s.emplace_back(c.satellite, c.time.tow);
    return s;
}

}  // namespace

TEST(ClkHeaderEnd, TheFirstRecordAfterTheHeaderIsKept) {
    const fs::path f = writeFile("first.CLK", std::string(kClkHeader) + kClkSatellites);
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<ClockData> clocks;
    ASSERT_TRUE(parser.parseClk({ f }, clocks));
    const std::vector<std::pair<std::string, double>> want = {
        { "G01", tow(0, 0, 0.0) }, { "G01", tow(0, 0, 30.0) }, { "G02", tow(0, 0, 0.0) }, { "G02", tow(0, 0, 30.0) } };
    EXPECT_EQ(samplesOf(clocks), want);
}

TEST(ClkHeaderEnd, AReceiverRecordFirstGivesTheSatelliteRecordsOnly) {
    const fs::path f = writeFile("ar.CLK", std::string(kClkHeader) +
                                 "AR ABCD 2024 05 08 00 00  0.000000  1    1.000000000000E-09\n" + kClkSatellites);
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<ClockData> clocks;
    ASSERT_TRUE(parser.parseClk({ f }, clocks));
    EXPECT_EQ(clocks.size(), 4u);
    EXPECT_EQ(samplesOf(clocks).front(), (std::pair<std::string, double>{ "G01", tow(0, 0, 0.0) }));
}
