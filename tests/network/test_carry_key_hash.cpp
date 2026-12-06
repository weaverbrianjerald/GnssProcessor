/**
 * @file test_carry_key_hash.cpp
 * @brief The hash of the exact update's key maps (@ref GnssProcessor::CarryKeyHash "CarryKeyHash",
 *        network/carry/CouplingExact.hpp) separates the keys of an epoch of the network's shape.
 *
 * The table is an epoch of the GPS plus Galileo network: every satellite of the two
 * constellations, its clock, and a code and a phase bias of each observation code the network
 * carries for it.  The cases:
 *   - no two distinct keys of the table share one hash value (the hash is a bijection of the
 *     packed key; a shared value would only cost time, the test documents the mixing);
 *   - the low bits a bucket index reads are spread: over the table and over its clocks alone (a
 *     clock key has a zero low half), the number of distinct bucket indices at the power-of-two
 *     bucket counts the map takes for that many keys is at least half the number of keys.
 * Every count is computed from the table.
 *
 * Suite name @c CarryKeyHashMixing is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"
#include "network/solve/Estimator.hpp"   // SharedParamKind
#include "../support/CarryKeyIds.hpp"   // testCarryKey: a key of the exact update's maps

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// One constellation of the table: its letter, its PRN count and the observation codes carried.
struct ConstellationRows {
    char                     letter;
    int                      prns;
    std::vector<std::string> codes;
};

/// The constellations of an epoch of the GPS plus Galileo network.
const std::vector<ConstellationRows>& epochShape() {
    static const std::vector<ConstellationRows> t = {
        {'G', 32, {"C1C", "C1W", "C2W", "C5Q", "L1C", "L2W", "L5Q"}},
        {'E', 36, {"C1C", "C5Q", "C7Q", "L1C", "L5Q", "L7Q"}},
    };
    return t;
}

/// The keys of the table, and which of them are clocks.
struct EpochKeys {
    std::vector<CarryKey> all;
    std::vector<CarryKey> clocks;
};

EpochKeys epochKeys() {
    EpochKeys k;
    for (const ConstellationRows& c : epochShape()) {
        for (int prn = 1; prn <= c.prns; ++prn) {
            char sat[4];
            std::snprintf(sat, sizeof sat, "%c%02d", c.letter, prn);
            const CarryKey clk = gnss_test::testCarryKey(SharedParamKind::Clock, sat);
            k.all.push_back(clk);
            k.clocks.push_back(clk);
            for (const std::string& code : c.codes) {
                k.all.push_back(gnss_test::testCarryKey(SharedParamKind::CodeBias, sat, code));
                k.all.push_back(gnss_test::testCarryKey(SharedParamKind::PhaseBias, sat, code));
            }
        }
    }
    return k;
}

/// The smallest power of two not below @p n (at least 8, the map's smallest bucket count).
std::size_t bucketCountFor(std::size_t n) {
    std::size_t b = 8;
    while (b < n) b *= 2;
    return b;
}

/// The number of distinct bucket indices (hash modulo a power-of-two bucket count) of @p keys.
std::size_t distinctBuckets(const std::vector<CarryKey>& keys, std::size_t buckets) {
    const CarryKeyHash h;
    std::set<std::size_t> idx;
    for (const CarryKey& k : keys) idx.insert(h(k) & (buckets - 1));
    return idx.size();
}

}  // namespace

TEST(CarryKeyHashMixing, NoTwoKeysOfAnEpochShareAHash) {
    const EpochKeys k = epochKeys();
    std::size_t expected = 0;
    for (const ConstellationRows& c : epochShape())
        expected += static_cast<std::size_t>(c.prns) * (1 + 2 * c.codes.size());
    ASSERT_EQ(k.all.size(), expected);

    std::set<std::uint64_t> packed;
    std::set<std::size_t>   hashes;
    const CarryKeyHash h;
    for (const CarryKey& key : k.all) {
        packed.insert(key.packed);
        hashes.insert(h(key));
    }
    ASSERT_EQ(packed.size(), k.all.size());   // the table's keys are distinct
    EXPECT_EQ(hashes.size(), packed.size());  // and so are their hashes
}

TEST(CarryKeyHashMixing, BucketIndicesAreSpread) {
    const EpochKeys k = epochKeys();
    for (const std::vector<CarryKey>* keys : {&k.all, &k.clocks}) {
        const std::size_t base = bucketCountFor(keys->size());
        for (std::size_t buckets : {base, 2 * base, 4 * base}) {
            SCOPED_TRACE(std::to_string(keys->size()) + " keys, " + std::to_string(buckets) + " buckets");
            EXPECT_GE(2 * distinctBuckets(*keys, buckets), keys->size());
        }
    }
}
