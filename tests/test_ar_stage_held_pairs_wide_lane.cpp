/**
 * @file test_ar_stage_held_pairs_wide_lane.cpp
 * @brief Unit tests of stages S2 (the held-pair test) and S3 (the wide-lane decision) of the WL-constrained user
 *        resolver (@ref kWlcStages), on the paths no data run of the reference configurations takes.
 *
 * Everything is driven through @c AmbiguityResolver::resolveWlConstrained, so a case says what the resolver does and not
 * which function does it.  The scenes are float states built from chosen integers: three GPS satellites against G12, every
 * float a hundredth of a cycle off its integer.  The cases:
 *   - a hold the float contradicts: its satellite is refloated, its hold forgotten, and its pair sits out the search (W3, W4);
 *   - a hold on another reference satellite is not tested and stays (W3a);
 *   - satellites the partner rule refloats sit out the search, whether or not holds are tested (W4);
 *   - the float wide lane without the branch check, by the fixed rule and by the sigma rule (W5b);
 *   - the wide lane from the Melbourne-Wubbena detector's map (W5c).
 *
 * Suite names @c ArStageHeldPairs and @c ArStageWideLane are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "support/ArPairScene.hpp"
#include "support/ArWlcStageAccess.hpp"

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArSceneSat;
using gnss_test::ArStageRig;
using gnss_test::contains;
using Access = ArWlcStageTestAccess;
using Sats   = std::vector<std::string>;

namespace {

const ArSceneSat kG05{ "G05", 7.01, 2.01 };    // wide lane 5
const ArSceneSat kG15{ "G15", 3.01, 1.01 };    // wide lane 2
const ArSceneSat kG20{ "G20", 11.01, 8.01 };   // wide lane 3

/// The three satellites against G12.
ArScene threeSatellites() { return ArScene("G12", { kG05, kG15, kG20 }); }

/// The wide lane from the float by the fixed rule, with holds tested at @p hold_release_cyc (0: never).
AmbiguityResolverConfig floatConfig(double hold_release_cyc) {
    AmbiguityResolverConfig c;
    c.ar_mode              = 1;
    c.wl_from_float        = true;
    c.no_ratio_upper_bound = true;
    c.hold_release_cyc     = hold_release_cyc;
    return c;
}

/// A hold on the satellite's own integers, its wide lane @p wl_error cycles off.
AmbiguityResolution::HeldPairFix holdOf(const ArSceneSat& s, int wl_error = 0, const std::string& ref = "G12") {
    const double c  = Constants::SPEED_OF_LIGHT;
    const int    n1 = static_cast<int>(std::lround(s.n_hi));
    const int    n2 = static_cast<int>(std::lround(s.n_lo));
    AmbiguityResolution::HeldPairFix h;
    h.sat_i   = s.sat;
    h.sat_ref = ref;
    h.sig_hi  = "L1C";
    h.sig_lo  = "L2W";
    h.f1      = gnss_test::kFL1;
    h.f2      = gnss_test::kFL2;
    h.lam1    = c / h.f1;
    h.lam2    = c / h.f2;
    h.n1      = n1;
    h.wl      = n1 - n2 + wl_error;
    return h;
}

bool holds(const ArStageRig& rig, const std::string& sat, const std::string& ref = "G12") {
    return Access::isHeld(*rig.resolver, sat + "|" + ref + "|L1C|L2W");
}

/// The resolver on a scene, with the detector's wide-lane map where one is given.
AmbiguityResolution run(ArStageRig& rig, const ArScene& s, const std::map<std::string, int>& wl_map = {}) {
    return Access::runWithMap(*rig.resolver, s.pairs, s.x, s.P, wl_map, s.obs);
}

/// The satellites whose float wide lane was evaluated: those that did not sit out.
std::set<std::string> evaluated(ArStageRig& rig) {
    const std::string text = rig.logText();
    std::set<std::string> out;
    for (const ArSceneSat& s : { kG05, kG15, kG20 })
        if (contains(text, "WLFLOAT tow=345600.0 sat_i=" + s.sat + " ")) out.insert(s.sat);
    return out;
}

/// The satellites of the fix.
std::set<std::string> fixedSatellites(const AmbiguityResolution& r) {
    std::set<std::string> out;
    for (const auto& h : r.held_pairs) out.insert(h.sat_i);
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// S2: the held-pair test
// ---------------------------------------------------------------------------

TEST(ArStageHeldPairs, HoldsTheFloatAgreesWithAreKept) {
    ArStageRig rig(floatConfig(0.25));
    for (const ArSceneSat& s : { kG05, kG15, kG20 }) Access::hold(*rig.resolver, holdOf(s));
    const auto r = run(rig, threeSatellites());
    EXPECT_TRUE(r.release_satellites.empty());
    EXPECT_EQ(rig.resolver->holdReleaseCount(), 0);
    EXPECT_EQ(Access::heldCount(*rig.resolver), 3u);
    EXPECT_FALSE(contains(rig.logText(), "HOLDREL"));
    ASSERT_TRUE(r.success) << rig.logText();
    EXPECT_EQ(fixedSatellites(r), (std::set<std::string>{ "G05", "G15", "G20" }));
}

TEST(ArStageHeldPairs, AContradictedHoldRefloatsItsSatelliteAndItsPairSitsOut) {
    ArStageRig rig(floatConfig(0.25));
    Access::hold(*rig.resolver, holdOf(kG05));
    Access::hold(*rig.resolver, holdOf(kG15, 1));   // held on wide lane 3, the float says 2
    Access::hold(*rig.resolver, holdOf(kG20));
    const auto r = run(rig, threeSatellites());

    EXPECT_EQ(r.release_satellites, (Sats{ "G15" }));
    EXPECT_EQ(rig.resolver->holdReleaseCount(), 1);
    EXPECT_FALSE(holds(rig, "G15"));
    EXPECT_TRUE(holds(rig, "G05"));
    EXPECT_TRUE(holds(rig, "G20"));
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "HOLDREL tow=345600.0 pair=G15-G12 L1C/L2W held_n1=3 held_wl=3 d_wl=-1.000 d_if=-3.519 "
                               "threshold=0.250")) << text;
    EXPECT_TRUE(contains(text, "HOLDREL tow=345600.0 refloat sat=G15 (total 1)")) << text;

    EXPECT_EQ(evaluated(rig), (std::set<std::string>{ "G05", "G20" }));
    ASSERT_TRUE(r.success) << text;
    EXPECT_EQ(fixedSatellites(r), (std::set<std::string>{ "G05", "G20" }));
}

TEST(ArStageHeldPairs, MostHoldsOfOneReferenceContradictedRefloatTheReferenceAndNothingIsSearched) {
    ArStageRig rig(floatConfig(0.25));
    for (const ArSceneSat& s : { kG05, kG15, kG20 }) Access::hold(*rig.resolver, holdOf(s, 1));
    const auto r = run(rig, threeSatellites());
    EXPECT_EQ(r.release_satellites, (Sats{ "G12" }));
    EXPECT_EQ(rig.resolver->holdReleaseCount(), 1);
    EXPECT_EQ(Access::heldCount(*rig.resolver), 0u);
    EXPECT_TRUE(evaluated(rig).empty());
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

TEST(ArStageHeldPairs, AFrozenPivotIsNotRefloatedItsPairsSatellitesAre) {
    auto c = floatConfig(0.25);
    c.search_includes_pivot = true;
    ArStageRig rig(c);
    Access::freezePivots(*rig.resolver, { "G12" });
    for (const ArSceneSat& s : { kG05, kG15, kG20 }) Access::hold(*rig.resolver, holdOf(s, 1));
    const auto r = run(rig, threeSatellites());
    EXPECT_EQ(r.release_satellites, (Sats{ "G05", "G15", "G20" }));
    EXPECT_EQ(rig.resolver->holdReleaseCount(), 3);
    EXPECT_EQ(rig.resolver->searchPivotCounters().pivot_releases_redirected, 1);
    EXPECT_TRUE(contains(rig.logText(), "refloat sat=G20 (total 3)")) << rig.logText();
}

TEST(ArStageHeldPairs, AHoldOnAnotherReferenceIsNotTestedAndStays) {
    ArStageRig rig(floatConfig(0.25));
    Access::hold(*rig.resolver, holdOf(kG15, 1, "G07"));   // wrong, but no pair of this epoch has its key
    const auto r = run(rig, threeSatellites());
    EXPECT_TRUE(r.release_satellites.empty());
    EXPECT_TRUE(holds(rig, "G15", "G07"));
    EXPECT_FALSE(contains(rig.logText(), "HOLDREL"));
    EXPECT_EQ(evaluated(rig).size(), 3u);
}

TEST(ArStageHeldPairs, WithTheReleaseOffNoHoldIsTested) {
    ArStageRig rig(floatConfig(0.0));
    Access::hold(*rig.resolver, holdOf(kG15, 1));
    const auto r = run(rig, threeSatellites());
    EXPECT_TRUE(r.release_satellites.empty());
    EXPECT_TRUE(holds(rig, "G15"));
    EXPECT_FALSE(contains(rig.logText(), "HOLDREL"));
    EXPECT_EQ(evaluated(rig).size(), 3u);
}

// ---------------------------------------------------------------------------
// S2 and S3: the satellites the partner rule refloats
// ---------------------------------------------------------------------------

TEST(ArStageHeldPairs, APartnerRefloatedSatelliteSitsOutWithTheHoldReleaseOff) {
    ArStageRig rig(floatConfig(0.0));
    Access::sitOut(*rig.resolver, { "G15" });
    const auto r = run(rig, threeSatellites());
    EXPECT_EQ(evaluated(rig), (std::set<std::string>{ "G05", "G20" }));
    // The caller of the search adds them to the satellites to refloat; the search itself names only contradicted holds.
    EXPECT_TRUE(r.release_satellites.empty());
    EXPECT_EQ(rig.resolver->holdReleaseCount(), 0);
}

TEST(ArStageHeldPairs, APartnerRefloatedReferenceTakesEveryPairOutOfTheSearch) {
    ArStageRig rig(floatConfig(0.0));
    Access::sitOut(*rig.resolver, { "G12" });
    const auto r = run(rig, threeSatellites());
    EXPECT_TRUE(evaluated(rig).empty());
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

TEST(ArStageHeldPairs, APartnerRefloatedSatelliteSitsOutBesideAContradictedOneAndLosesItsHold) {
    ArStageRig rig(floatConfig(0.25));
    Access::sitOut(*rig.resolver, { "G20" });
    Access::hold(*rig.resolver, holdOf(kG05));
    Access::hold(*rig.resolver, holdOf(kG15, 1));
    Access::hold(*rig.resolver, holdOf(kG20));
    const auto r = run(rig, threeSatellites());
    EXPECT_EQ(r.release_satellites, (Sats{ "G15" }));
    EXPECT_TRUE(holds(rig, "G05"));
    EXPECT_FALSE(holds(rig, "G15"));
    EXPECT_FALSE(holds(rig, "G20"));
    EXPECT_EQ(evaluated(rig), (std::set<std::string>{ "G05" }));
}

TEST(ArStageHeldPairs, WithoutAContradictedHoldTheSearchForgetsNone) {
    // The hold of a satellite that sits out goes only with a contradicted one; here it stays (the partner rule itself
    // forgets it earlier in the epoch, in refreshArcAges_).
    ArStageRig rig(floatConfig(0.25));
    Access::sitOut(*rig.resolver, { "G20" });
    for (const ArSceneSat& s : { kG05, kG15, kG20 }) Access::hold(*rig.resolver, holdOf(s));
    const auto r = run(rig, threeSatellites());
    EXPECT_TRUE(r.release_satellites.empty());
    EXPECT_EQ(Access::heldCount(*rig.resolver), 3u);
    EXPECT_EQ(evaluated(rig), (std::set<std::string>{ "G05", "G15" }));
}

// ---------------------------------------------------------------------------
// S3: the float wide lane without the branch check
// ---------------------------------------------------------------------------

TEST(ArStageWideLane, ThePlainFloatFormAdmitsByTheFixedRule) {
    ArStageRig rig(floatConfig(0.25));
    const auto r = run(rig, ArScene("G12", { kG15 }));
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "WLFLOAT tow=345600.0 sat_i=G15 sat_ref=G12 sig_hi=L1C sig_lo=L2W w=2.0000 sigma=0.0009 "
                               "dd_wl=2 admitted=1")) << text;
    EXPECT_FALSE(contains(text, "WLBRANCH")) << text;
    EXPECT_FALSE(contains(text, "WLDUMP")) << text;
    ASSERT_TRUE(r.success) << text;
    ASSERT_EQ(r.held_pairs.size(), 1u);
    EXPECT_EQ(r.held_pairs[0].n1, 3);
    EXPECT_EQ(r.held_pairs[0].wl, 2);
}

TEST(ArStageWideLane, ThePlainFloatFormRefusesByTheFixedRuleAndTheLineSaysTheNearestInteger) {
    ArStageRig rig(floatConfig(0.25));
    const auto r = run(rig, ArScene("G12", { { "G15", 3.46, 1.0 } }));   // |d| 0.46 against wl_max_frac 0.40
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "w=2.4600 sigma=0.0009 dd_wl=2 admitted=0")) << text;
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

TEST(ArStageWideLane, ARefusedPairLeavesTheOthersInTheSearch) {
    ArStageRig rig(floatConfig(0.25));
    const auto r = run(rig, ArScene("G12", { kG05, { "G15", 3.46, 1.0 }, kG20 }));
    EXPECT_EQ(evaluated(rig).size(), 3u);
    ASSERT_TRUE(r.success) << rig.logText();
    EXPECT_EQ(fixedSatellites(r), (std::set<std::string>{ "G05", "G20" }));
}

TEST(ArStageWideLane, ThePlainFloatFormBySigmaCountsWhereItDiffersFromTheFixedRule) {
    auto c = floatConfig(0.25);
    c.wl_admit_sigma_test = true;   // level 0.01: within 2.58 sigma of the integer and of no other
    ArStageRig rig(c);

    // A wide lane of sigma 0.20 cycle, 0.05 off: refused by the fixed rule (0.05 + 3 x 0.20), within the sigma rule.
    const double per_m2 = 2.0 * (std::pow(gnss_test::kFL1 / Constants::SPEED_OF_LIGHT, 2)
                               + std::pow(gnss_test::kFL2 / Constants::SPEED_OF_LIGHT, 2));
    run(rig, ArScene("G12", { { "G15", 3.05, 1.0 } }, System::GPS, "L1C", "L2W", gnss_test::kFL1, gnss_test::kFL2,
                     0.04 / per_m2));
    EXPECT_TRUE(contains(rig.logText(), "w=2.0500 sigma=0.2000 dd_wl=2 admitted=1")) << rig.logText();
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_tests, 1);
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_admitted_cap_refuses, 1);
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_refused_cap_admits, 0);

    // A wide lane of sigma 0.001 cycle, 0.30 off: admitted by the fixed rule, hundreds of sigma out.
    const auto r = run(rig, ArScene("G12", { { "G15", 3.30, 1.0 } }));
    EXPECT_TRUE(contains(rig.logText(), "w=2.3000 sigma=0.0009 dd_wl=2 admitted=0")) << rig.logText();
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_tests, 2);
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_admitted_cap_refuses, 1);
    EXPECT_EQ(rig.resolver->fixingGateCounters().wl_refused_cap_admits, 1);
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

// ---------------------------------------------------------------------------
// S3: the wide lane from the Melbourne-Wubbena detector's map
// ---------------------------------------------------------------------------

namespace {

/// The wide lane from the detector's map, holds kept in the result.
AmbiguityResolverConfig mapConfig() {
    auto c = floatConfig(0.25);
    c.wl_from_float = false;
    return c;
}

} // namespace

TEST(ArStageWideLane, TheMapGivesThePairTheDifferenceOfItsSatellitesIntegers) {
    ArStageRig rig(mapConfig());
    const auto r = run(rig, ArScene("G12", { kG15 }), { { "G15_L1C_L2W", 5 }, { "G12_L1C_L2W", 3 } });
    const std::string text = rig.logText();
    EXPECT_TRUE(contains(text, "WLDUMP tow=345600.0 sat_i=G15 sat_ref=G12 sig_hi=L1C sig_lo=L2W wl_i=5 wl_ref=3 dd_wl=2"))
        << text;
    EXPECT_FALSE(contains(text, "WLFLOAT")) << text;
    ASSERT_TRUE(r.success) << text;
    ASSERT_EQ(r.held_pairs.size(), 1u);
    EXPECT_EQ(r.held_pairs[0].n1, 3);
    EXPECT_EQ(r.held_pairs[0].wl, 2);
}

TEST(ArStageWideLane, ASatelliteTheMapDoesNotNameSkipsItsPair) {
    ArStageRig rig(mapConfig());
    const auto r = run(rig, threeSatellites(), { { "G05_L1C_L2W", 5 }, { "G20_L1C_L2W", 3 }, { "G12_L1C_L2W", 0 } });
    EXPECT_FALSE(contains(rig.logText(), "sat_i=G15")) << rig.logText();
    ASSERT_TRUE(r.success) << rig.logText();
    EXPECT_EQ(fixedSatellites(r), (std::set<std::string>{ "G05", "G20" }));
}

TEST(ArStageWideLane, AReferenceTheMapDoesNotNameSkipsEveryPair) {
    ArStageRig rig(mapConfig());
    const auto r = run(rig, threeSatellites(), { { "G05_L1C_L2W", 5 }, { "G15_L1C_L2W", 2 }, { "G20_L1C_L2W", 3 } });
    EXPECT_FALSE(contains(rig.logText(), "WLDUMP")) << rig.logText();
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

TEST(ArStageWideLane, AMapEntryOfAnotherSignalPairIsNotUsed) {
    ArStageRig rig(mapConfig());
    const auto r = run(rig, ArScene("G12", { kG15 }), { { "G15_L1C_L5Q", 5 }, { "G12_L1C_L5Q", 3 } });
    EXPECT_FALSE(contains(rig.logText(), "WLDUMP")) << rig.logText();
    EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
}

TEST(ArStageWideLane, TheMaturityGateComesAfterTheFloatLineAndBeforeTheMapLine) {
    // No arc has any information here, so the gate drops every pair.  The float form has written its line by then; the
    // map form writes its line only for a pair that passes.
    {
        auto c = floatConfig(0.25);
        c.min_arc_info = 1.0;
        ArStageRig rig(c);
        const auto r = run(rig, ArScene("G12", { kG15 }));
        EXPECT_TRUE(contains(rig.logText(), "dd_wl=2 admitted=1")) << rig.logText();
        EXPECT_TRUE(contains(rig.logText(), "AR maturity gate: 1 NL candidate(s) below min_arc_info=1.0, 0 remain"))
            << rig.logText();
        EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
    }
    {
        auto c = mapConfig();
        c.min_arc_info = 1.0;
        ArStageRig rig(c);
        const auto r = run(rig, ArScene("G12", { kG15 }), { { "G15_L1C_L2W", 5 }, { "G12_L1C_L2W", 3 } });
        EXPECT_FALSE(contains(rig.logText(), "WLDUMP")) << rig.logText();
        EXPECT_TRUE(contains(rig.logText(), "AR maturity gate: 1 NL candidate(s) below min_arc_info=1.0, 0 remain"))
            << rig.logText();
        EXPECT_EQ(r.ending, ArEnding::NoNlCandidate);
    }
}
