/**
 * @file test_carried_id.cpp
 * @brief The typed identity of a carried regression term (@ref GnssProcessor::CarriedId "CarriedId",
 *        network/carry/CouplingExact.hpp) gives back the term's texts byte for byte and the same
 *        key as the strings it replaces.
 *
 * The cases:
 *   - over every satellite of the five constellations the network can carry and their
 *     observation codes, @c carriedIdOf of the texts renders the texts back, and its typed key
 *     equals the string key of the same texts for each real kind;
 *   - an empty text is an absent part (an SH-VTEC term, a clock, a bias whose signal is empty)
 *     and renders back as empty; a clock's key ignores the signal;
 *   - a text that is not a canonical rendering ("G1", "G 1", "g01", "G100", "L1", "l1c",
 *     "L1C_L2W", a signal without a satellite) gives no identity;
 *   - the identity is a plain value (trivially copyable and destructible).
 *
 * Suite name @c CarriedIdRendering is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"
#include "network/solve/Estimator.hpp"   // SharedParamKind

#include <optional>
#include <string>
#include <type_traits>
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

static_assert(std::is_trivially_copyable_v<CarriedId> && std::is_trivially_destructible_v<CarriedId>);

TEST(CarriedIdRendering, TheTextsComeBackAndTheKeyEqualsTheStringKey) {
    const SharedParamKind kinds[3] = {SharedParamKind::Clock, SharedParamKind::CodeBias,
                                      SharedParamKind::PhaseBias};
    std::size_t n = 0;
    for (const Constellation& c : constellations()) {
        for (int prn = 1; prn <= c.prn_max; ++prn) {
            const std::string sat = satText(c.letter, prn);
            std::vector<std::string> sigs = c.codes;
            sigs.emplace_back();   // a clock's signal, and a bias whose signal is empty
            for (const std::string& sig : sigs) {
                const std::optional<CarriedId> id = carriedIdOf(sat, sig);
                ASSERT_TRUE(id.has_value()) << sat << " " << sig;
                EXPECT_EQ(id->satText(), sat);
                EXPECT_EQ(id->signalText(), sig);
                EXPECT_EQ(id->signal.has_value(), !sig.empty());
                for (const SharedParamKind kind : kinds) {
                    const std::optional<CarryKey> ks = carryKeyOf(kind, sat, sig);
                    const std::optional<CarryKey> kt = carryKeyOf(kind, *id);
                    ASSERT_TRUE(ks.has_value() && kt.has_value()) << sat << " " << sig;
                    EXPECT_EQ(kt->packed, ks->packed) << sat << " " << sig;
                }
                ++n;
            }
        }
    }
    // The count from the table: per constellation, each satellite with each code and the empty signal.
    std::size_t expected = 0;
    for (const Constellation& c : constellations())
        expected += static_cast<std::size_t>(c.prn_max) * (c.codes.size() + 1);
    EXPECT_EQ(n, expected);
}

TEST(CarriedIdRendering, AnEmptyTextIsAnAbsentPart) {
    const std::optional<CarriedId> sh = carriedIdOf("", "");   // an SH-VTEC term
    ASSERT_TRUE(sh.has_value());
    EXPECT_FALSE(sh->sat.has_value());
    EXPECT_FALSE(sh->signal.has_value());
    EXPECT_EQ(sh->satText(), "");
    EXPECT_EQ(sh->signalText(), "");
    EXPECT_FALSE(carryKeyOf(SharedParamKind::Clock, *sh).has_value());
    EXPECT_EQ(*sh, CarriedId{});

    const std::optional<CarriedId> clk = carriedIdOf("G05", "");
    ASSERT_TRUE(clk.has_value());
    EXPECT_TRUE(clk->sat.has_value());
    EXPECT_FALSE(clk->signal.has_value());
    // A clock's key carries no signal; a bias with an empty signal is its own key.
    EXPECT_EQ(carryKeyOf(SharedParamKind::Clock, *clk)->packed,
              carryKeyOf(SharedParamKind::Clock, *carriedIdOf("G05", "L1C"))->packed);
    EXPECT_NE(carryKeyOf(SharedParamKind::CodeBias, *clk)->packed,
              carryKeyOf(SharedParamKind::CodeBias, *carriedIdOf("G05", "C1C"))->packed);
    EXPECT_NE(*clk, *carriedIdOf("G05", "L1C"));
    EXPECT_NE(*carriedIdOf("G05", "L1C"), *carriedIdOf("G05", "C1C"));   // phase and code differ
}

TEST(CarriedIdRendering, NoIdentityForATextThatIsNotACanonicalRendering) {
    EXPECT_FALSE(carriedIdOf("G1", "").has_value());
    EXPECT_FALSE(carriedIdOf("G 1", "").has_value());
    EXPECT_FALSE(carriedIdOf("g01", "").has_value());
    EXPECT_FALSE(carriedIdOf("G100", "").has_value());
    EXPECT_FALSE(carriedIdOf("G01", "L1").has_value());
    EXPECT_FALSE(carriedIdOf("G01", "l1c").has_value());
    EXPECT_FALSE(carriedIdOf("G01", "L1C_L2W").has_value());
    EXPECT_FALSE(carriedIdOf("", "L1C").has_value());   // a signal without a satellite
}
