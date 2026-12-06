/**
 * @file test_antenna_coverage_index_identity.cpp
 * @brief The coverage queries' satellite entry (Antenna::hasFullAtxCoverage, Antenna::wasAtxSubstituted) found
 *        through the model's satellite index is the entry the scan of the whole list found, for every id.
 *
 * The coverage queries take the FIRST entry, in list order, whose type starts with "<satellite>_" or holds
 * "_<satellite>_", and read no validity window.  They now take, for an id without '_', the first entry the
 * index (Antenna::indexSatelliteEntries) lists under that id, and scan for an empty id or an id holding a '_'.
 * The list holds every case the index must reproduce: a prefix match, an interior match, a last token that
 * must not match, an id twice in one type, a leading '_', a trailing '_', a type without '_', a prefix of a
 * longer token, two entries of one id (the first must win whatever its validity), receiver types, and ids
 * the index cannot answer.
 *
 * Suite: AntennaCoverageIndexIdentity.
 */

#include <gtest/gtest.h>

#include "model/Antenna.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

AntennaData entry(const std::string& type, int from_week = 0, int until_week = 0) {
    AntennaData a;
    a.type = type;
    a.valid_from = GnssTime{ from_week, 0.0 };
    a.valid_until = GnssTime{ until_week, 0.0 };
    return a;
}

std::vector<AntennaData> sampleList() {
    return {
        entry("TRM59800.00     SCIS"),          // a receiver type, no '_'
        entry("G04_BLOCKIIF_G063", 1800, 2200), // G04, first in list order, window long past
        entry("G04_BLOCKIIIA_G074", 2200),      // G04 again: not the coverage queries' entry
        entry("BLOCK_G05_X", 2000, 2400),       // G05 between two '_'
        entry("G05"),                           // no '_': matches nothing
        entry("XG05_Y"),                        // prefix XG05: not G05
        entry("G06_G06_A", 2100),               // G06 twice in one type
        entry("G07_"),                          // trailing '_': prefix G07
        entry("_G08_Z"),                        // leading '_': interior G08
        entry("G09_T"),                         // no validity
        entry("G09_U", 2300, 2301),             // G09 again
        entry("A_G10"),                         // G10 as the last token: matches nothing
        entry("G_1_X"),                         // ids "G" and "1"
        entry("G1_Y"),                          // "G1": a prefix of none of the ids "G10", "G11"
        entry("LEIAR25.R3      LEIT"),          // a receiver type, no '_'
    };
}

/// The coverage queries' scan, as written before the index (the first match, no validity window read).
const AntennaData* scanFirst(const std::vector<AntennaData>& antennas, const std::string& satellite) {
    for (const auto& a : antennas) {
        if (a.type.find(satellite + "_") == 0 || a.type.find("_" + satellite + "_") != std::string::npos) {
            return &a;
        }
    }
    return nullptr;
}

/// The coverage queries' lookup now: the index's first entry under an id without '_', else the scan.
const AntennaData* indexFirst(const Antenna::SatelliteEntryIndex& index, const std::vector<AntennaData>& antennas,
                              const std::string& satellite) {
    if (satellite.empty() || satellite.find('_') != std::string::npos) return scanFirst(antennas, satellite);
    const auto it = index.find(satellite);
    return (it != index.end() && !it->second.empty()) ? it->second.front() : nullptr;
}

}  // namespace

TEST(AntennaCoverageIndexIdentity, TheIndexedFirstEntryEqualsTheScanForEveryId) {
    const std::vector<AntennaData> list = sampleList();
    const Antenna::SatelliteEntryIndex index = Antenna::indexSatelliteEntries(list);
    std::vector<std::string> ids = { "G04", "G05", "G06", "G07", "G08", "G09", "G10", "G11", "G1", "G", "1",
                                     "XG05", "BLOCK", "X", "Y", "T", "U", "A", "Z", "G063", "G074", "", "G_1",
                                     "_", "G04_BLOCKIIF", "TRM59800.00     SCIS", "LEIAR25.R3      LEIT" };
    // Every id the index holds is compared as well.
    for (const auto& kv : index) ids.push_back(kv.first);
    int found = 0;
    for (const std::string& id : ids) {
        const AntennaData* scan = scanFirst(list, id);
        EXPECT_EQ(indexFirst(index, list, id), scan) << "id '" << id << "'";
        if (scan) ++found;
    }
    EXPECT_GE(found, 12);
}

TEST(AntennaCoverageIndexIdentity, TheFirstEntryOfAnIdIsTheFirstInListOrder) {
    const std::vector<AntennaData> list = sampleList();
    const Antenna::SatelliteEntryIndex index = Antenna::indexSatelliteEntries(list);
    EXPECT_EQ(indexFirst(index, list, "G04"), &list[1]);
    EXPECT_EQ(indexFirst(index, list, "G09"), &list[9]);
    EXPECT_EQ(indexFirst(index, list, "G05"), &list[3]);
    EXPECT_EQ(indexFirst(index, list, "G10"), nullptr);
    EXPECT_EQ(indexFirst(index, list, "G04_BLOCKIIF"), &list[1]);   // an id with '_': the scan
    EXPECT_EQ(indexFirst(index, list, "_"), scanFirst(list, "_"));
}
