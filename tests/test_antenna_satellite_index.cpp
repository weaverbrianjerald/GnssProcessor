/**
 * @file test_antenna_satellite_index.cpp
 * @brief Antenna::indexSatelliteEntries and the indexed Antenna::selectSatelliteEntry: the same entry,
 *        count and summary as the scan of the whole antenna list, for every satellite id and epoch.
 *
 * The scan's rule: an entry matches a satellite id when its type starts with the id followed by '_' or
 * holds the id between two '_'; among the matches in list order, the first whose validity window covers
 * the epoch wins, and an entry without a validity start is used only when none covers it.  The list here
 * holds every case the index must reproduce: a prefix match, an interior match, a last token that must
 * not match, an id twice in one type, a leading '_', a trailing '_', a type without '_', entries with
 * and without validity windows, receiver types, and an id with a '_' (answered by the scan).
 */

#include <gtest/gtest.h>

#include "model/Antenna.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

AntennaData entry(const std::string& type, int from_week = 0, double from_tow = 0.0, int until_week = 0,
                  double until_tow = 0.0) {
    AntennaData a;
    a.type = type;
    a.valid_from = GnssTime{ from_week, from_tow };
    a.valid_until = GnssTime{ until_week, until_tow };
    return a;
}

std::vector<AntennaData> sampleList() {
    return {
        entry("TRM59800.00     SCIS"),                      // a receiver type, no '_'
        entry("G04_BLOCKIIF_G063", 1800, 0.0, 2200, 0.0),   // G04 until week 2200
        entry("G04_BLOCKIIIA_G074", 2200, 0.0),             // G04 from week 2200, open end
        entry("BLOCK_G05_X", 2000, 0.0, 2400, 0.0),         // G05 between two '_'
        entry("G05"),                                       // no '_': matches nothing
        entry("XG05_Y"),                                    // prefix XG05: not G05
        entry("G06_G06_A", 2100, 0.0),                      // G06 twice in one type: listed once
        entry("G07_"),                                      // trailing '_': prefix G07
        entry("_G08_Z"),                                    // leading '_': interior G08
        entry("G09_T"),                                     // no validity: the fallback
        entry("G09_U", 2300, 0.0, 2301, 0.0),               // G09 covering week 2300 only
        entry("A_G10"),                                     // G10 as the last token: matches nothing
        entry("G_1_X"),                                     // ids "G" and "1"
    };
}

}  // namespace

TEST(AntennaSatelliteIndex, TheIndexedSelectionEqualsTheScan) {
    const std::vector<AntennaData> list = sampleList();
    const Antenna::SatelliteEntryIndex index = Antenna::indexSatelliteEntries(list);
    const std::vector<std::string> ids = { "G04", "G05", "G06", "G07", "G08", "G09", "G10", "G11", "G", "1",
                                           "", "G_1", "TRM59800.00     SCIS", "BLOCK", "X" };
    const std::vector<GnssTime> times = { { 1700, 0.0 }, { 1900, 100.0 }, { 2199, 604000.0 }, { 2200, 0.0 },
                                          { 2300, 5.0 }, { 2350, 0.0 }, { 2500, 0.0 } };
    int compared = 0;
    for (const std::string& id : ids) {
        for (const GnssTime& t : times) {
            int n_scan = -1, n_index = -1;
            std::string s_scan, s_index;
            const AntennaData* scan = Antenna::selectSatelliteEntry(list, id, t, &n_scan, &s_scan);
            const AntennaData* indexed = Antenna::selectSatelliteEntry(index, list, id, t, &n_index, &s_index);
            EXPECT_EQ(indexed, scan) << "id '" << id << "' week " << t.week;
            EXPECT_EQ(n_index, n_scan) << "id '" << id << "' week " << t.week;
            EXPECT_EQ(s_index, s_scan) << "id '" << id << "' week " << t.week;
            ++compared;
        }
    }
    EXPECT_EQ(compared, static_cast<int>(ids.size() * times.size()));
}

TEST(AntennaSatelliteIndex, TheIndexListsAnEntryUnderItsMatchingIdsOnceEach) {
    const std::vector<AntennaData> list = sampleList();
    const Antenna::SatelliteEntryIndex index = Antenna::indexSatelliteEntries(list);
    ASSERT_EQ(index.count("G04"), 1u);
    EXPECT_EQ(index.at("G04"), (std::vector<const AntennaData*>{ &list[1], &list[2] }));   // list order
    EXPECT_EQ(index.at("G05"), (std::vector<const AntennaData*>{ &list[3] }));
    EXPECT_EQ(index.at("G06"), (std::vector<const AntennaData*>{ &list[6] }));             // once
    EXPECT_EQ(index.at("G07"), (std::vector<const AntennaData*>{ &list[7] }));
    EXPECT_EQ(index.at("G08"), (std::vector<const AntennaData*>{ &list[8] }));
    EXPECT_EQ(index.count("G10"), 0u);                                                   // last token
    EXPECT_EQ(index.count("XG05"), 1u);
    EXPECT_EQ(index.count("G063"), 0u);
    EXPECT_EQ(index.count(""), 0u);
}
