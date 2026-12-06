/**
 * @file test_station_info_scan_reuse.cpp
 * @brief The SIF registry's per-process kept scans (products/StationInfoFile, banner "Memory"): a load of a path
 *        whose text is the kept text takes the kept scan; any other text is scanned again.
 *
 * Locked here:
 *  1. A path rewritten in place with the same size, its write time put back, gives the new records (the key is
 *     the text, not a stamp).
 *  2. Repeated loads of one path give the records of a first load, and the same as a copy of the text at another
 *     path (a fresh scan).
 *  3. A file that fails the syntax check fails at every load; fixed in place, it loads.
 *  4. A file emptied of stations in place loads nothing, as a first load of that text would.
 *
 * Every record of the real SIF files after a repeated load against the whole-document load:
 * tests/test_station_info_lazy.cpp (it loads ncn20_SIF.json a second time).
 */
#include <gtest/gtest.h>

#include "logging/LogManager.hpp"
#include "products/StationInfoFile.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

LogManager& logs() {
    static LogManager lm;   // bare: getLogger falls back to a console logger
    return lm;
}

void writeFile(const fs::path& p, const std::string& bytes) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
}

const char* kTwoStations =
    R"({"METADATA":{"REFERENCE_EPOCH":2015.0,"REFERENCE_FRAME":"ITRF2014"},"STATIONS":[)"
    R"({"ID":"AAAA00XXX","DOMES":"12345M001","APPROXIMATE_COORDINATES":[4075580.0,931854.0,4801568.0]},)"
    R"({"ID":"BBBB00XXX","DOMES":"12345M002","APPROXIMATE_COORDINATES":[1.5e6,-2.5e6,5.5e6]}]})";

/// The fields a lookup of @p id reads, as one string ("absent" when not found).
std::string lookup(const StationInfoFile& r, const std::string& id) {
    const StationInfo* s = r.find(id);
    if (!s) return "absent";
    return s->id + "|" + s->domes + "|" + s->reference_frame + "|" + std::to_string(s->reference_epoch_year) + "|"
         + std::to_string(s->approximate_coordinates.x()) + "," + std::to_string(s->approximate_coordinates.y())
         + "," + std::to_string(s->approximate_coordinates.z());
}

}  // namespace

TEST(StationInfoScanReuse, ASameSizeRewriteInPlaceGivesTheNewRecords) {
    const fs::path p = gnss_test::tempDir() / "rewrite.json";
    const std::string a = R"({"STATIONS":[{"ID":"AAAA00XXX","APPROXIMATE_COORDINATES":[1e6,2e6,3e6]}]})";
    const std::string b = R"({"STATIONS":[{"ID":"BBBB00XXX","APPROXIMATE_COORDINATES":[4e6,5e6,6e6]}]})";
    ASSERT_EQ(a.size(), b.size());
    writeFile(p, a);
    const auto stamp = fs::last_write_time(p);
    {
        StationInfoFile r(logs());
        ASSERT_EQ(r.load(p), 1u);
        EXPECT_NE(r.find("AAAA00XXX"), nullptr);
    }
    writeFile(p, b);
    fs::last_write_time(p, stamp);
    ASSERT_EQ(fs::file_size(p), a.size());
    StationInfoFile r(logs());
    ASSERT_EQ(r.load(p), 1u);
    EXPECT_EQ(r.find("AAAA00XXX"), nullptr);
    const StationInfo* s = r.find("BBBB00XXX");
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->approximate_coordinates.x(), 4e6);
}

TEST(StationInfoScanReuse, RepeatedLoadsGiveTheRecordsOfAFirstLoad) {
    const fs::path p = gnss_test::tempDir() / "two.json";
    const fs::path copy = gnss_test::tempDir() / "two_copy.json";
    writeFile(p, kTwoStations);
    writeFile(copy, kTwoStations);
    StationInfoFile first(logs()), again(logs()), third(logs()), fresh(logs());
    ASSERT_EQ(first.load(p), 2u);
    ASSERT_EQ(again.load(p), 2u);
    ASSERT_EQ(third.load(p), 2u);
    ASSERT_EQ(fresh.load(copy), 2u);
    for (const char* key : { "AAAA00XXX", "bbbb00xxx", "12345M001", "AAAA", "CCCC00XXX" }) {
        EXPECT_EQ(lookup(again, key), lookup(first, key)) << key;
        EXPECT_EQ(lookup(third, key), lookup(first, key)) << key;
        EXPECT_EQ(lookup(fresh, key), lookup(first, key)) << key;
    }
    EXPECT_EQ(lookup(again, "AAAA00XXX").rfind("AAAA00XXX|12345M001|ITRF2014|2015", 0), 0u);

    // Both loads in one registry accumulate, as two loads always did.
    StationInfoFile twice(logs());
    EXPECT_EQ(twice.load(p), 2u);
    EXPECT_EQ(twice.load(p), 2u);
    EXPECT_EQ(twice.size(), 4u);
    EXPECT_EQ(lookup(twice, "BBBB00XXX"), lookup(first, "BBBB00XXX"));
}

TEST(StationInfoScanReuse, ABrokenFileFailsAtEveryLoadAndLoadsWhenFixed) {
    const fs::path p = gnss_test::tempDir() / "broken.json";
    writeFile(p, R"({"STATIONS":[{"ID":tru}]})");
    for (int k = 0; k < 2; ++k) {
        StationInfoFile r(logs());
        EXPECT_EQ(r.load(p), 0u) << k;
        EXPECT_EQ(r.size(), 0u) << k;
    }
    writeFile(p, R"({"STATIONS":[{"ID":"CCCC00XXX"}]})");
    StationInfoFile r(logs());
    EXPECT_EQ(r.load(p), 1u);
    EXPECT_NE(r.find("CCCC00XXX"), nullptr);
}

TEST(StationInfoScanReuse, AFileEmptiedInPlaceLoadsNothing) {
    const fs::path p = gnss_test::tempDir() / "emptied.json";
    writeFile(p, kTwoStations);
    {
        StationInfoFile r(logs());
        ASSERT_EQ(r.load(p), 2u);
    }
    writeFile(p, R"({"METADATA":{}})");
    StationInfoFile r(logs());
    EXPECT_EQ(r.load(p), 0u);
    EXPECT_EQ(r.find("AAAA00XXX"), nullptr);
}
