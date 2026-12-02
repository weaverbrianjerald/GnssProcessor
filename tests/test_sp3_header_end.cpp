/**
 * @file test_sp3_header_end.cpp
 * @brief Where the SP3 reader's header ends: the first epoch of a file is data and is kept.
 *
 * The header loop once ended with `while (std::getline(file, line) && in_header)`, which reads one line
 * past the epoch line that ends the header, so each file lost its first epoch (its 00:00 node for a
 * day file).  Locked here: a header ending with comment lines, and one ending right after the
 * accuracy lines, keep the first epoch (three epochs give three nodes per satellite); of two files,
 * the first keeps its first epoch and still wins at an epoch both hold.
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

const char* kSp3Top =
    "#dP2024  5  8  0  0  0.00000000       3 ORBIT IGS20 FIT  TST\n"
    "## 2313 259200.00000000   300.00000000 60438 0.0000000000000\n"
    "+    2   G01G02  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
    "++         5  6  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n";

const char* kSp3Comments =
    "%c G  cc GPS ccc cccc cccc cccc cccc ccccc ccccc ccccc ccccc\n"
    "/* synthetic orbit for the reader-header test               \n";

/** Epochs at 00:00, 00:05 and 00:10 for G01 and G02; @p x0 (km) tells files apart. */
std::string sp3Epochs(double x0) {
    std::string s;
    const char* times[] = { " 0  0  0.00000000", " 0  5  0.00000000", " 0 10  0.00000000" };
    for (int k = 0; k < 3; ++k) {
        char buf[256];
        std::snprintf(buf, sizeof buf,
                      "*  2024  5  8 %s\n"
                      "PG01 %13.6f  20000.000000   5000.000000    100.000000\n"
                      "PG02 -15000.000000  10000.000000  18000.000000    -50.000000\n",
                      times[k], x0 + 100.0 * k);
        s += buf;
    }
    return s;
}

std::vector<double> nodesOf(const std::vector<OrbitData>& orbits, const std::string& sat) {
    std::vector<double> t;
    for (const auto& o : orbits)
        if (o.satellite == sat) t.push_back(o.time.tow);
    return t;
}

}  // namespace

TEST(Sp3HeaderEnd, TheFirstEpochOfAFileIsKept) {
    const fs::path f = writeFile("first.SP3", std::string(kSp3Top) + kSp3Comments + sp3Epochs(15000.0) + "EOF\n");
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<OrbitData> orbits;
    ASSERT_TRUE(parser.parseSp3({ f }, orbits));
    const std::vector<double> want = { tow(0, 0, 0.0), tow(0, 5, 0.0), tow(0, 10, 0.0) };
    EXPECT_EQ(nodesOf(orbits, "G01"), want);
    EXPECT_EQ(nodesOf(orbits, "G02"), want);
}

TEST(Sp3HeaderEnd, AHeaderEndingAfterTheAccuracyLinesKeepsTheFirstEpoch) {
    const fs::path f = writeFile("noc.SP3", std::string(kSp3Top) + sp3Epochs(15000.0) + "EOF\n");
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<OrbitData> orbits;
    ASSERT_TRUE(parser.parseSp3({ f }, orbits));
    EXPECT_EQ(nodesOf(orbits, "G01"), (std::vector<double>{ tow(0, 0, 0.0), tow(0, 5, 0.0), tow(0, 10, 0.0) }));
}

TEST(Sp3HeaderEnd, OfTwoFilesTheFirstKeepsItsFirstEpochAndWinsWhereBothHoldOne) {
    const fs::path a = writeFile("a.SP3", std::string(kSp3Top) + kSp3Comments + sp3Epochs(15000.0) + "EOF\n");
    const fs::path b = writeFile("b.SP3", std::string(kSp3Top) + kSp3Comments + sp3Epochs(16000.0) + "EOF\n");
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<OrbitData> orbits;
    ASSERT_TRUE(parser.parseSp3({ a, b }, orbits));
    std::vector<std::pair<double, double>> g01;
    for (const auto& o : orbits)
        if (o.satellite == "G01") g01.emplace_back(o.time.tow, o.position.x());
    const std::vector<std::pair<double, double>> want = {
        { tow(0, 0, 0.0), 15000000.0 }, { tow(0, 5, 0.0), 15100000.0 }, { tow(0, 10, 0.0), 15200000.0 } };
    EXPECT_EQ(g01, want);
}
