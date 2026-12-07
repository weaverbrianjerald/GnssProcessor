/**
 * @file test_posture_user_colour_state.cpp
 * @brief The posture report asks for the user's phase-colour state where the user's success-rate bar is below 0.999.
 *
 * The bootstrap success rate of the user's integer search is computed from the float's stated sigma, which is too small
 * without @c estimation.phase_colour_state.  A lowered bar (@c estimation.ambiguity_resolution.min_success_rate) without
 * the state admits wrong integers, so the loader's posture table has one SCOPED row for the pair: in regime below the
 * default bar of 0.999, armed by the state.  The ledger's row holds the same predicate for the offline checks
 * (scripts/make_golden_config.py --selftest reads it).
 *
 * The report is log text.  A row that is armed and a row out of regime both print no gap, so the cases also read the
 * SCOPED tally, which tells the two apart.
 *
 * Suite @c PostureUserColourState is owned solely by this file.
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

/// Load the minimal network configuration with @p estimation as the body of its "estimation" section.
Posture postureOf(const std::string& tag, const std::string& estimation) {
    const LoadedConfig r = loadNetworkConfigCapturing("posture_colour_" + tag, "",
                                                      "  \"estimation\": { " + estimation + " },\n");
    EXPECT_TRUE(r.ok) << r.text;
    Posture p;
    p.gap = contains(r.text, "POSTURE OFF  [SCOPED] estimation.phase_colour_state");
    const std::string key = "SCOPED tier ";
    const std::size_t at = r.text.find(key);
    if (at == std::string::npos
        || std::sscanf(r.text.c_str() + at + key.size(), "%d/%d", &p.armed, &p.in_regime) != 2)
        ADD_FAILURE() << "no SCOPED tally in the posture report: " << r.text;
    return p;
}

}  // namespace

TEST(PostureUserColourState, ABarBelowTheDefaultWithoutTheStateIsAGap) {
    const Posture absent = postureOf("absent", R"("ambiguity_resolution": { "min_success_rate": 0.99 })");
    EXPECT_TRUE(absent.gap);
    const Posture off = postureOf("off",
        R"("phase_colour_state": false, "ambiguity_resolution": { "min_success_rate": 0.99 })");
    EXPECT_TRUE(off.gap);
    EXPECT_EQ(off.armed, absent.armed);
    EXPECT_EQ(off.in_regime, absent.in_regime);
}

TEST(PostureUserColourState, TheStateArmsTheRow) {
    const Posture without = postureOf("without", R"("ambiguity_resolution": { "min_success_rate": 0.99 })");
    const Posture with = postureOf("with",
        R"("phase_colour_state": true, "ambiguity_resolution": { "min_success_rate": 0.99 })");
    EXPECT_FALSE(with.gap);
    EXPECT_EQ(with.in_regime, without.in_regime);
    EXPECT_EQ(with.armed, without.armed + 1);
}

TEST(PostureUserColourState, TheDefaultBarAsksForNothing) {
    const Posture below = postureOf("below", R"("ambiguity_resolution": { "min_success_rate": 0.9989 })");
    EXPECT_TRUE(below.gap);
    // Out of regime: no gap, and the row leaves the tally.  The bound is strict, so the default written out is out too.
    const std::pair<const char*, const char*> out_of_regime[] = {
        {"neither_key", R"("seed_full_equation": false)"},
        {"default_bar", R"("ambiguity_resolution": { "min_success_rate": 0.999 })"},
        {"stricter_bar", R"("ambiguity_resolution": { "min_success_rate": 0.9999 })"},
        {"state_alone", R"("phase_colour_state": true)"},
    };
    for (const auto& [tag, estimation] : out_of_regime) {
        const Posture p = postureOf(tag, estimation);
        EXPECT_FALSE(p.gap) << tag;
        EXPECT_EQ(p.armed, below.armed) << tag;
        EXPECT_EQ(p.in_regime, below.in_regime - 1) << tag;
    }
}

}  // namespace GnssProcessor
