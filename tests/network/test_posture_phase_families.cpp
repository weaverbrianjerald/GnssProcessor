/**
 * @file test_posture_phase_families.cpp
 * @brief The posture report's row for network.phase_families asks for Galileo's two entries and allows others beside them.
 *
 * With GPS L5 in the network the table has a third entry, "G:L5X>L5Q".  The row asks whether Galileo's combined-mode
 * signals are read under the pilot names, so the third entry does not make it a gap, and a missing one of the two does.
 *
 * The report is log text; the cases read the row's gap line and the SCOPED tally, which tells an armed row from one out
 * of regime.
 *
 * Suite @c PosturePhaseFamilies is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "ConfigLoadCapture.hpp"

#include <cstdio>
#include <string>
#include <utility>

namespace GnssProcessor {
namespace {

using TestSupport::contains;
using TestSupport::LoadedConfig;
using TestSupport::loadNetworkConfigCapturing;

/// What one load's posture report says about the row.
struct Posture {
    bool gap{false};   ///< the row is listed as recommended and off
    int armed{-1};     ///< SCOPED rows in regime and armed
    int in_regime{-1}; ///< SCOPED rows in regime
};

/// Load a chain network with the ring fix on and @p families as the value of network.phase_families.
Posture postureOf(const std::string& tag, const std::string& families) {
    const LoadedConfig r = loadNetworkConfigCapturing(
        "posture_families_" + tag, "    \"phase_leveling\": true,\n    \"shared_carry_full_cov\": true,\n"
                                   "    \"carry_conditional_coupling\": true,\n    \"ambiguity_vehicle\": \"float_kf\",\n"
                                   "    \"phase_datum_eq34\": true,\n    \"ring_fix\": { \"enable\": true },\n"
                                   "    \"phase_families\": " + families + ",\n");
    EXPECT_TRUE(r.ok) << r.text;
    Posture p;
    p.gap = contains(r.text, "POSTURE OFF  [SCOPED] network.phase_families");
    const std::string key = "SCOPED tier ";
    const std::size_t at = r.text.find(key);
    if (at == std::string::npos
        || std::sscanf(r.text.c_str() + at + key.size(), "%d/%d", &p.armed, &p.in_regime) != 2)
        ADD_FAILURE() << "no SCOPED tally in the posture report: " << r.text;
    return p;
}

}  // namespace

TEST(PosturePhaseFamilies, GalileosTwoEntriesArmTheRowAloneOrBesideOthers) {
    const Posture two = postureOf("two", R"([ "E:L1X>L1C", "E:L5X>L5Q" ])");
    EXPECT_FALSE(two.gap);
    const Posture with_l5 = postureOf("with_l5", R"([ "E:L1X>L1C", "E:L5X>L5Q", "G:L5X>L5Q" ])");
    EXPECT_FALSE(with_l5.gap);
    EXPECT_EQ(with_l5.armed, two.armed);
    EXPECT_EQ(with_l5.in_regime, two.in_regime);
    EXPECT_FALSE(postureOf("order", R"([ "G:L5X>L5Q", "E:L5X>L5Q", "E:L1X>L1C" ])").gap);
}

TEST(PosturePhaseFamilies, AMissingOneOfTheTwoIsAGap) {
    const Posture two = postureOf("both", R"([ "E:L1X>L1C", "E:L5X>L5Q" ])");
    const std::pair<const char*, const char*> gaps[] = {
        {"one", R"([ "E:L1X>L1C" ])"},
        {"one_and_l5", R"([ "E:L5X>L5Q", "G:L5X>L5Q" ])"},
    };
    for (const auto& [tag, families] : gaps) {
        const Posture p = postureOf(tag, families);
        EXPECT_TRUE(p.gap) << tag;
        EXPECT_EQ(p.in_regime, two.in_regime) << tag;
        EXPECT_EQ(p.armed, two.armed - 1) << tag;
    }
}

}  // namespace GnssProcessor
