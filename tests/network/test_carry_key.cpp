/**
 * @file test_carry_key.cpp
 * @brief The typed key of the exact update's key maps (@ref GnssProcessor::CarryKey "CarryKey",
 *        network/carry/CouplingExact.hpp) names the same identities as the string of
 *        @c sharedCarryKey (network/driver/RunTypes.hpp) it replaced.
 *
 * The cases:
 *   - over the real kinds (clock, code bias, phase bias), every satellite of the five
 *     constellations the network can carry and their observation codes, distinct strings give
 *     distinct keys and equal strings equal keys (a bijection on the strings the network writes);
 *     the typed overload equals the string overload;
 *   - a clock's key ignores the signal, as its string does; a bias with an empty signal is its own
 *     key, apart from the clock and from every signal;
 *   - a writer counts an entry whose text is not an identity and leaves it out of the map;
 *   - no key for a text that is not a canonical rendering ("G1", "G 1", "g01", "G100", "L1",
 *     "l1c", "L1C_L2W") or for SH-VTEC, so no two different strings can share a key.
 *
 * Suite name @c CarryKeyIdentity is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"
#include "network/driver/RunTypes.hpp"   // sharedCarryKey, the string the key replaced
#include "network/solve/Estimator.hpp"   // SharedParamKind

#include <cstdint>
#include <map>
#include <optional>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

/// (letter, PRNs, observation codes) of the constellations the network carries.
struct Constellation {
    char letter;
    int  prn_max;
    std::vector<std::string> codes;
};

std::vector<Constellation> constellations() {
    return {{'G', 32, {"C1C", "C1W", "C2W", "C2L", "C5Q", "C5X", "L1C", "L1W", "L2W", "L2L", "L5Q", "L5X"}},
            {'E', 36, {"C1C", "C1X", "C5Q", "C5X", "C7Q", "C6C", "L1C", "L1X", "L5Q", "L5X", "L7Q", "L6C"}},
            {'C', 63, {"C2I", "C6I", "C7I", "C1P", "C5P", "L2I", "L6I", "L7I", "L1P", "L5P"}},
            {'R', 27, {"C1C", "C1P", "C2C", "C2P", "L1C", "L1P", "L2C", "L2P"}},
            {'J', 10, {"C1C", "C2L", "C5Q", "L1C", "L2L", "L5Q"}}};
}

std::string satText(char letter, int prn) {
    return std::string(1, letter) + (prn < 10 ? "0" : "") + std::to_string(prn);
}

}  // namespace

TEST(CarryKeyIdentity, DistinctStringsGiveDistinctKeysOverTheRealIdentities) {
    std::map<std::string, std::uint64_t> by_string;
    std::map<std::uint64_t, std::string> by_key;
    const SharedParamKind kinds[3] = {SharedParamKind::Clock, SharedParamKind::CodeBias,
                                      SharedParamKind::PhaseBias};
    for (const Constellation& c : constellations()) {
        for (int prn = 1; prn <= c.prn_max; ++prn) {
            const std::string sat = satText(c.letter, prn);
            for (const SharedParamKind kind : kinds) {
                std::vector<std::string> sigs = c.codes;
                sigs.emplace_back();   // an empty signal (a clock's, and a bias's "sat|CB|")
                for (const std::string& sig : sigs) {
                    const std::optional<CarryKey> k = carryKeyOf(kind, sat, sig);
                    ASSERT_TRUE(k.has_value()) << sat << " " << sig;
                    const std::string s = sharedCarryKey(kind, sat, sig);
                    const auto [is, fresh_s] = by_string.emplace(s, k->packed);
                    EXPECT_EQ(is->second, k->packed) << "one string, two keys: " << s;
                    const auto [ik, fresh_k] = by_key.emplace(k->packed, s);
                    EXPECT_EQ(ik->second, s) << "one key, two strings: " << ik->second << " and " << s;
                    // The typed overload gives the same key.
                    const std::optional<SatId> id = SatId::parse(sat);
                    ASSERT_TRUE(id.has_value());
                    std::optional<ObservableId> o;
                    if (!sig.empty()) o = ObservableId::parse(id->sys, sig);
                    const std::optional<CarryKey> kt = carryKeyOf(kind, *id, o);
                    ASSERT_TRUE(kt.has_value());
                    EXPECT_EQ(kt->packed, k->packed) << s;
                }
            }
        }
    }
    EXPECT_EQ(by_string.size(), by_key.size());
    // The count from the table: per constellation, one clock key per satellite (a clock ignores the
    // signal) and, for each of the two bias kinds, one key per code and one for the empty signal.
    std::size_t expected = 0;
    for (const Constellation& c : constellations())
        expected += static_cast<std::size_t>(c.prn_max) * (1 + 2 * (c.codes.size() + 1));
    EXPECT_EQ(by_key.size(), expected);
}

TEST(CarryKeyIdentity, AClockIgnoresTheSignalAndAnEmptyBiasSignalIsItsOwnKey) {
    const auto key = [](SharedParamKind k, const char* sat, const char* sig) { return carryKeyOf(k, sat, sig)->packed; };
    EXPECT_EQ(key(SharedParamKind::Clock, "G05", ""), key(SharedParamKind::Clock, "G05", "L1C"));
    EXPECT_NE(key(SharedParamKind::CodeBias, "G05", ""), key(SharedParamKind::Clock, "G05", ""));
    EXPECT_NE(key(SharedParamKind::CodeBias, "G05", ""), key(SharedParamKind::CodeBias, "G05", "C1C"));
    EXPECT_NE(key(SharedParamKind::CodeBias, "G05", "C1C"), key(SharedParamKind::PhaseBias, "G05", "C1C"));
    EXPECT_NE(key(SharedParamKind::PhaseBias, "G05", "L1C"), key(SharedParamKind::PhaseBias, "E05", "L1C"));
}

TEST(CarryKeyIdentity, NoKeyForATextThatIsNotACanonicalRendering) {
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, "G1", "").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, "G 1", "").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, "g01", "").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, "G100", "").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, "", "").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::PhaseBias, "G01", "L1").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::PhaseBias, "G01", "l1c").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::CodeBias, "G01", "C1C_C2W").has_value());
    EXPECT_FALSE(carryKeyOf(SharedParamKind::VtecSh, "G01", "").has_value());
    EXPECT_TRUE(carryKeyOf(SharedParamKind::Clock, "G01", "anything").has_value());   // a clock reads no signal
}

TEST(CarryKeyIdentity, AWriterCountsAnEntryWithoutAnIdentityAndLeavesItOut) {
    // The writers of the key maps (state/BorderPrior.cpp) write an entry through carryKeyCounted.
    CouplingExactRunCounters c;
    std::unordered_map<CarryKey, int, CarryKeyHash> p_of_key;
    const auto write = [&](SharedParamKind kind, const char* sat, const char* sig, int p) {
        if (const std::optional<CarryKey> k = carryKeyCounted(kind, sat, sig, c, nullptr)) p_of_key[*k] = p;
    };
    write(SharedParamKind::Clock, "G01", "", 0);
    write(SharedParamKind::PhaseBias, "G01", "L1C", 1);
    EXPECT_EQ(c.cxu_keys_no_identity, 0);
    EXPECT_EQ(p_of_key.size(), 2u);

    write(SharedParamKind::PhaseBias, "G01", "L1", 2);   // a two-character placeholder: not an identity
    write(SharedParamKind::Clock, "G1", "", 3);          // a non-canonical satellite
    EXPECT_EQ(c.cxu_keys_no_identity, 2);
    EXPECT_EQ(p_of_key.size(), 2u);                      // neither written
    EXPECT_FALSE(c.cxu_keys_no_identity_warned);         // no logger: counted, not warned
    EXPECT_EQ(p_of_key.at(*carryKeyOf(SharedParamKind::PhaseBias, "G01", "L1C")), 1);
}
