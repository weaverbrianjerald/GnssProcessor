/**
 * @file test_rinex3_event_record_skip.cpp
 * @brief RINEX 3 and 4 event records: the observation parser skips each by its own count.
 *
 * An event record (epoch flag 2 to 5) is followed by as many header-style lines as its count says.  Its time
 * may be blank: some daily files end with a header-information record such as
 *
 *     ">                              4210"      (flag 4 in column 32, 210 lines in columns 33 to 35)
 *
 * Read word by word, that line yields 4210 as the year and nothing else, which once left the flag and the count
 * unassigned and the number of lines skipped after it undefined.  At the end of a file this did no harm; in the
 * middle of one (two days spliced, a receiver's header change) it could swallow the records that follow.  The
 * parser now reads the flag and the count of a record without a time from their fixed columns and skips exactly
 * that many lines, and every field of the word-by-word read starts with a value.
 *
 * Checked here:
 *   (a) a record without a time in the middle of the file: every epoch after it is read, with its own values,
 *       and the result equals the same file without the record (RINEX 3.04 and 4.01);
 *   (b) the same record closing the file: the epochs before it are all read;
 *   (c) an event record with a time (flag 3) in the middle of the file is skipped by its count as before;
 *   (d) an epoch line that ends before its flag and count is passed over without reading any line after it,
 *       so the next epoch is read.
 *
 * Suite: Rinex3EventRecordSkipTest (one suite per file, per the suite ownership rule).
 */

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

/// One observation slot: F14.3 value, blank LLI, blank SNR (16 characters).
std::string fld(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%14.3f  ", v);
    return std::string(b);
}

/// The header of a minimal GPS observation file (four observation types), version @p version.
std::string header(const std::string& version) {
    return "     " + version + "           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n"
           "EVNT                                                        MARKER NAME\n"
           "unit test           unit test                               OBSERVER / AGENCY\n"
           "00000               TESTRX              0.0                 REC # / TYPE / VERS\n"
           "00000               TESTANT     NONE                        ANT # / TYPE\n"
           "  3967283.1000   996406.2000  4970111.4000                  APPROX POSITION XYZ\n"
           "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N\n"
           "G    4 C1C L1C C2W L2W                                      SYS / # / OBS TYPES\n"
           "    30.000                                                  INTERVAL\n"
           "  2024     5     8    19    25    0.0000000     GPS         TIME OF FIRST OBS\n"
           "                                                            END OF HEADER\n";
}

/// One epoch at 19:25 plus @p sec seconds, two satellites whose values depend on the epoch, so a record read
/// under the wrong epoch or the wrong satellite shows in its values.
std::string epoch(int sec, int k) {
    char line[64];
    std::snprintf(line, sizeof line, "> 2024 05 08 19 %02d %10.7f  0  2\n", 25 + sec / 60, double(sec % 60));
    std::string s = line;
    const double v = 20000000.0 + 1000.0 * k;
    s += "G05" + fld(v) + fld(v * 5.0) + fld(v + 6.0) + fld(v * 4.0) + "\n";
    s += "G07" + fld(v + 500.0) + fld((v + 500.0) * 5.0) + fld(v + 506.0) + fld((v + 500.0) * 4.0) + "\n";
    return s;
}

/// The header-information record of the kind that closes some daily files: no time, flag 4, three lines.  The
/// third line starts like a satellite record, so it would show as an observation if it were read as one.
std::string blankTimeEvent() {
    return ">                              4  3\n"
           "     2                                                      # OF SATELLITES\n"
           "   G05     3     3     3     3                              PRN / # OF OBS\n"
           "G07  20000000.000  100000000.000                            COMMENT\n";
}

/// An event record with a time: flag 3 (new site occupation), two lines.
std::string timedEvent() {
    return "> 2024 05 08 19 25 15.0000000  3  2\n"
           "EVNT                                                        MARKER NAME\n"
           "G07  20000000.000  100000000.000                            COMMENT\n";
}

std::filesystem::path testDir() {
    const auto dir = gnss_test::tempDir() / "gnss_rinex3_event_record_skip";
    std::filesystem::create_directories(dir);
    return dir;
}

std::filesystem::path write(const std::string& name, const std::string& text) {
    const auto path = testDir() / name;
    std::ofstream f(path);
    f << text;
    return path;
}

/// (satellite, week, tow, C1C, L2W) of every observation, in the parser's order.
using Row = std::tuple<std::string, int, double, double, double>;

std::vector<Row> parseRows(const std::filesystem::path& obs) {
    const auto jpath = testDir() / (obs.stem().string() + ".json");
    {
        std::ofstream j(jpath);
        std::string obs_fwd = obs.string();
        for (char& c : obs_fwd) if (c == '\\') c = '/';
        j << "{\n"
          << "  \"processing\": { \"mode\": \"ppp\" },\n"
          << "  \"files\": { \"observation_path\": \"" << obs_fwd << "\" }\n"
          << "}\n";
    }
    LogManager lm;
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(jpath, lm)) << "config load failed";
    ProductParser pp(cfg, lm);
    RinexParser rp(cfg, lm, pp);
    EXPECT_TRUE(rp.parse()) << obs.string();
    std::vector<Row> out;
    for (const auto& o : rp.getObservations()) {
        out.emplace_back(o.satellite, o.time.week, o.time.tow,
                         o.measurements.count("C1C") ? o.measurements.at("C1C") : -1.0,
                         o.measurements.count("L2W") ? o.measurements.at("L2W") : -1.0);
    }
    return out;
}

/// Three epochs, 30 s apart, with @p between written after the first and @p after after the last.
std::string file(const std::string& version, const std::string& between, const std::string& after) {
    return header(version) + epoch(0, 0) + between + epoch(30, 1) + epoch(60, 2) + after;
}

} // namespace

// (a) a record without a time in the middle of the file
TEST(Rinex3EventRecordSkipTest, BlankTimeRecordMidFileIsSkippedByItsCountVersion3) {
    const auto clean = parseRows(write("clean_304_MO.rnx", file("3.04", "", "")));
    const auto mid = parseRows(write("mid_304_MO.rnx", file("3.04", blankTimeEvent(), "")));
    ASSERT_EQ(clean.size(), 6u) << "three epochs of two satellites";
    EXPECT_EQ(mid, clean) << "the record without a time changed what was read after it";
}

TEST(Rinex3EventRecordSkipTest, BlankTimeRecordMidFileIsSkippedByItsCountVersion4) {
    const auto clean = parseRows(write("clean_401_MO.rnx", file("4.01", "", "")));
    const auto mid = parseRows(write("mid_401_MO.rnx", file("4.01", blankTimeEvent(), "")));
    ASSERT_EQ(clean.size(), 6u) << "three epochs of two satellites";
    EXPECT_EQ(mid, clean) << "the record without a time changed what was read after it";
}

TEST(Rinex3EventRecordSkipTest, EpochsAfterTheRecordKeepTheirOwnValues) {
    const auto mid = parseRows(write("values_304_MO.rnx", file("3.04", blankTimeEvent(), "")));
    ASSERT_EQ(mid.size(), 6u);
    // The last epoch (k = 2): G05 C1C 20,002,000 m, G07 L2W (20,002,500 * 4) cycles.
    EXPECT_EQ(std::get<0>(mid[4]), "G05");
    EXPECT_NEAR(std::get<3>(mid[4]), 20002000.0, 1e-3);
    EXPECT_EQ(std::get<0>(mid[5]), "G07");
    EXPECT_NEAR(std::get<4>(mid[5]), 80010000.0, 1e-3);
    // The epochs are 30 s apart, the record between the first two takes no epoch of its own.  The default calendar
    // conversion (processing.exact_epoch_time off) goes through a Julian date whose last-bit spacing is 40.2
    // microseconds, so each time of week carries up to 20 microseconds of rounding, with or without an event record.
    constexpr double kJulianDateStep_s = 5e-5;
    EXPECT_NEAR(std::get<2>(mid[2]) - std::get<2>(mid[0]), 30.0, kJulianDateStep_s);
    EXPECT_NEAR(std::get<2>(mid[4]) - std::get<2>(mid[2]), 30.0, kJulianDateStep_s);
}

// (b) the same record closing the file
TEST(Rinex3EventRecordSkipTest, BlankTimeRecordAtTheEndLeavesTheEpochsBeforeIt) {
    const auto clean = parseRows(write("clean_end_304_MO.rnx", file("3.04", "", "")));
    const auto end = parseRows(write("end_304_MO.rnx", file("3.04", "", blankTimeEvent())));
    EXPECT_EQ(end, clean);
}

// (c) an event record with a time
TEST(Rinex3EventRecordSkipTest, TimedEventRecordMidFileIsSkippedByItsCount) {
    const auto clean = parseRows(write("clean_timed_304_MO.rnx", file("3.04", "", "")));
    const auto timed = parseRows(write("timed_304_MO.rnx", file("3.04", timedEvent(), "")));
    EXPECT_EQ(timed, clean);
}

// (d) an epoch line that ends before its flag and count
TEST(Rinex3EventRecordSkipTest, EpochLineWithoutFlagAndCountReadsNoLineAfterIt) {
    const std::string truncated = "> 2024 05 08 19 25 20.0000000\n";
    const auto clean = parseRows(write("clean_trunc_304_MO.rnx", file("3.04", "", "")));
    const auto trunc = parseRows(write("trunc_304_MO.rnx", file("3.04", truncated, "")));
    EXPECT_EQ(trunc, clean) << "the epoch after a line without a count was not read";
}
