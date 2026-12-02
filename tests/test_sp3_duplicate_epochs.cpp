/**
 * @file test_sp3_duplicate_epochs.cpp
 * @brief ProductParser::parseSp3's duplicate rule: a P record within 1 s of a node already stored for
 *        its satellite is skipped (the first file read wins), whichever side of the stored node it
 *        falls on; a record 2 s away, and one between stored nodes, is kept.  Epoch times carry the
 *        calendar conversion's rounding (about 1e-5 s), so a record written exactly 1 s away can fall
 *        inside the window; the cases stay off that edge.
 *
 * The rule is answered from the two neighbours of the epoch in the satellite's time-ordered nodes, so
 * the cases put a duplicate after a stored node (its predecessor is within 1 s), before one (its
 * successor is), 2 s after one (kept), and between two nodes (kept), across two files.  Each file
 * starts with an epoch at a time no assertion reads, so the result does not depend on how the header
 * loop treats a file's first epoch.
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

const char* kHeader =
    "#dP2024  5  8  0  0  0.00000000       4 ORBIT IGS20 FIT  TST\n"
    "## 2313 259200.00000000   300.00000000 60438 0.0000000000000\n"
    "+    2   G01G02  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
    "++         5  6  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
    "%c G  cc GPS ccc cccc cccc cccc cccc ccccc ccccc ccccc ccccc\n"
    "/* synthetic orbit for the duplicate-epoch test             \n";

/** An epoch line and one G01 record whose X coordinate (km) tells the files apart. */
std::string epoch(int hh, int mm, const char* ss, const char* x_km) {
    char line[200];
    std::snprintf(line, sizeof line,
                  "*  2024  5  8 %2d %2d %s\nPG01 %13s  20000.000000   5000.000000    100.000000\n",
                  hh, mm, ss, x_km);
    return line;
}

fs::path writeSp3(const std::string& name, const std::string& body) {
    const fs::path p = gnss_test::tempDir() / name;
    std::ofstream(p, std::ios::binary) << kHeader << body << "EOF\n";
    return p;
}

double tow(int hh, int mm, double ss) { return TimeUtils::gregorianGpsToGpsTime(2024, 5, 8, hh, mm, ss).tow; }

}  // namespace

TEST(Sp3DuplicateEpochs, ARecordWithinOneSecondOfAStoredNodeIsSkippedOnEitherSide) {
    // File A: 01:00:00, 01:05:00, 01:10:00 (after the epoch at 00:00, which no assertion reads).
    const fs::path a = writeSp3("a.SP3",
        epoch(0, 0, " 0.00000000", "15000.000000") + epoch(1, 0, " 0.00000000", "15100.000000") +
        epoch(1, 5, " 0.00000000", "15200.000000") + epoch(1, 10, " 0.00000000", "15300.000000"));
    // File B (after its epoch at 02:00): 01:05:00.5 (0.5 s after a stored node: skipped), 00:59:59.5
    // (0.5 s before one: skipped), 01:10:02 (2 s after one: kept), 01:07:00 (between: kept).
    const fs::path b = writeSp3("b.SP3",
        epoch(2, 0, " 0.00000000", "16000.000000") + epoch(1, 5, " 0.50000000", "16100.000000") +
        epoch(0, 59, "59.50000000", "16200.000000") + epoch(1, 10, " 2.00000000", "16300.000000") +
        epoch(1, 7, " 0.00000000", "16400.000000"));

    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<OrbitData> orbits;
    ASSERT_TRUE(parser.parseSp3({ a, b }, orbits));

    // G01's nodes between 00:30 and 01:30, in time order, with their X coordinate (m).
    std::vector<std::pair<double, double>> got;
    for (const auto& o : orbits)
        if (o.satellite == "G01" && o.time.tow > tow(0, 30, 0.0) && o.time.tow < tow(1, 30, 0.0))
            got.emplace_back(o.time.tow, o.position.x());
    const std::vector<std::pair<double, double>> want = {
        { tow(1, 0, 0.0), 15100000.0 },    // file A
        { tow(1, 5, 0.0), 15200000.0 },    // file A kept; B's 01:05:00.5 skipped
        { tow(1, 7, 0.0), 16400000.0 },    // file B, between two nodes
        { tow(1, 10, 0.0), 15300000.0 },   // file A
        { tow(1, 10, 2.0), 16300000.0 },   // file B, 2 s away: not a duplicate
    };
    EXPECT_EQ(got, want);
}

TEST(Sp3DuplicateEpochs, TheNodesOfASatelliteAreInTimeOrderAndUnique) {
    // One file whose records arrive out of time order, with one repeat 0.2 s off.
    const fs::path a = writeSp3("c.SP3",
        epoch(0, 0, " 0.00000000", "15000.000000") + epoch(1, 20, " 0.00000000", "15100.000000") +
        epoch(1, 10, " 0.00000000", "15200.000000") + epoch(1, 15, " 0.00000000", "15300.000000") +
        epoch(1, 10, " 0.20000000", "15400.000000"));
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<OrbitData> orbits;
    ASSERT_TRUE(parser.parseSp3({ a }, orbits));
    std::vector<double> tows;
    for (const auto& o : orbits)
        if (o.satellite == "G01" && o.time.tow > tow(0, 30, 0.0)) tows.push_back(o.time.tow);
    EXPECT_EQ(tows, (std::vector<double>{ tow(1, 10, 0.0), tow(1, 15, 0.0), tow(1, 20, 0.0) }));
}
