/**
 * @file test_pair_held_through_reference.cpp
 * @brief The pair form's conditions after the reference satellite of held pairs is lost: with the key
 *        estimation.ambiguity_resolution.nl_pair_held_through_reference, what the resolver holds stays held, whichever
 *        satellite it is expressed against (AmbiguityResolver::candidateHeld_).
 *
 * The case is BAKE, 2026 day 143: one call holds eight satellites at 03:15:30 (E08, E13, E16 and E32 against E03; G03,
 * G25 and G28 against G31); at 03:16:00 G31 is reset and G28 becomes the GPS reference.  G03-G28 and G25-G28 are then
 * differences of two holds, at 0.0123 cycle, above the 0.01 cycle under which the conditions know a held pair.  As new
 * arcs whose variance nothing lowers they keep the settle condition waiting, and every later call is refused.  The
 * variances are those the run logged.
 *
 * Suite name @c PairHeldThroughReference is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "support/ArPairScene.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

using gnss_test::ArScene;
using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::resolve;

/// The reference user's hold variance [m^2].
constexpr double kHoldVariance = 1e-7;
/// What one accepted call left on a satellite, per signal [m^2]: half of a difference of two holds as logged, 1.97e-7 (L1C)
/// and 1.989e-7 (L2W) with a covariance of 1.9e-9 for GPS, 2.04e-7 for Galileo.
constexpr double kGpsL1 = 0.985e-7, kGpsL2 = 0.9945e-7, kGpsL1L2 = 0.95e-9, kGal = 1.02e-7;

/// The pair form with all three conditions, on the iono-free row, as the reference user has it, and the key.
AmbiguityResolverConfig userConfig(double hold_variance = kHoldVariance) {
    AmbiguityResolverConfig c = gnss_test::pairFormConfig();
    c.nl_iono_free_row    = true;
    c.nl_pair_settle_test = true;
    c.hold_variance       = hold_variance;
    c.nl_pair_held_through_reference = true;
    return c;
}

/// BAKE after the change of reference: G03 and G25 against G28, each satellite one hold away from the lost G31; G31 as a
/// new arc at @p new_var on each signal; Galileo against E03 as it was held.
ArScene bake(double new_var) {
    ArScene gps("G28", { { "G03", 12.001, 9.001 }, { "G25", -4.001, -2.001 }, { "G31", 30.020, 25.020 } });
    for (const int l1 : { 0, 2, 4 }) {                    // G28, G03 and G25: the state of L1C, then of L2W
        gps.P(l1, l1)         = kGpsL1;
        gps.P(l1 + 1, l1 + 1) = kGpsL2;
        gps.P(l1, l1 + 1) = gps.P(l1 + 1, l1) = kGpsL1L2;
    }
    for (const int s : { 6, 7 }) gps.P(s, s) = new_var;   // G31
    ArScene gal("E03", { { "E08", 5.001, 1.001 }, { "E13", 8.001, 2.001 }, { "E16", -3.001, 4.001 }, { "E32", 7.001, 6.001 } },
                System::Galileo, "L1C", "L5Q", gnss_test::kFL1, gnss_test::kFL5, kHoldVariance);
    gal.P(0, 0) = gal.P(1, 1) = 0.0;                      // E03: the reference those holds were made against
    return gnss_test::joined(gps, gal);
}

/// The same on Galileo: E13, E16 and E32 against E08 after E03 is lost, and E03 as a new arc.
ArScene galileo(double new_var) {
    ArScene s("E08", { { "E13", 8.001, 2.001 }, { "E16", -3.001, 4.001 }, { "E32", 7.001, 6.001 }, { "E03", 5.020, 1.020 } },
              System::Galileo, "L1C", "L5Q", gnss_test::kFL1, gnss_test::kFL5, kGal);
    s.P(8, 8) = s.P(9, 9) = new_var;
    return s;
}

/// The new arc's variance on each signal [m^2] at call @p k: a float that converges from a narrow-lane sigma of 0.12 cycle.
double newArcVariance(int k) { return 1.86e-5 / (1.0 + 0.2 * k); }

/// How often @p what occurs in @p text.
int count(const std::string& text, const std::string& what) {
    int n = 0;
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
    return n;
}

/// BAKE as it ran: six calls, each refused by the settle condition for the two held pairs without a run.
void expectEveryCallRefused(const AmbiguityResolverConfig& config) {
    ArStageRig rig(config);
    for (int k = 0; k < 6; ++k) {
        SCOPED_TRACE(k);
        const AmbiguityResolution r = resolve(rig, bake(newArcVariance(k)));
        EXPECT_FALSE(r.success);
        EXPECT_EQ(r.ending, ArEnding::PairFrac);
    }
    EXPECT_EQ(count(rig.logText(), "settle_measured=0 settle_no_run=3 "), 1);   // the first call: G31 has no run either
    EXPECT_EQ(count(rig.logText(), "settle_measured=1 settle_no_run=2 "), 5);
    EXPECT_FALSE(contains(rig.resolver->pairConditionsRunEndLine(), "change of reference"));
}

} // namespace

TEST(PairHeldThroughReference, WithoutTheKeyEveryCallIsRefused) {
    ASSERT_FALSE(AmbiguityResolverConfig{}.nl_pair_held_through_reference);
    AmbiguityResolverConfig c = userConfig();
    c.nl_pair_held_through_reference = false;
    expectEveryCallRefused(c);
}

TEST(PairHeldThroughReference, AHoldSurvivesTheLossOfItsReferenceSatellite) {
    ArStageRig rig(userConfig());
    // The first call waits for G31 alone: a new arc has no run yet.
    EXPECT_FALSE(resolve(rig, bake(newArcVariance(0))).success);
    std::string log = rig.logText();
    EXPECT_EQ(count(log, "sat_ref=G28 sig=L1C"), 3) << log;
    EXPECT_EQ(count(log, "sig_k=0.0123"), 2) << log;        // G03 and G25, above the bound
    EXPECT_EQ(count(log, "sig_k=0.0075"), 4) << log;        // Galileo, under it
    EXPECT_TRUE(contains(log, "settle_measured=0 settle_no_run=1 ")) << log;
    EXPECT_TRUE(contains(log, "small_n=1 ")) << log;        // and G31 is the only new arc of the other two conditions
    // The second has seen G31's float stay, and fixes.
    const AmbiguityResolution r = resolve(rig, bake(newArcVariance(1)));
    log = rig.logText();
    EXPECT_TRUE(r.success) << log;
    EXPECT_EQ(r.num_fixed, 7);
    EXPECT_TRUE(contains(log, "settle_measured=1 settle_no_run=0 ")) << log;
    const std::string line = rig.resolver->pairConditionsRunEndLine();
    EXPECT_TRUE(contains(line, "; 4 pair-epochs read as held through a change of reference satellite")) << line;
}

TEST(PairHeldThroughReference, GalileosSurviveTheLossOfTheirs) {
    ArStageRig rig(userConfig());
    EXPECT_FALSE(resolve(rig, galileo(newArcVariance(0))).success);
    EXPECT_EQ(count(rig.logText(), "sig_k=0.0107"), 3) << rig.logText();
    EXPECT_TRUE(contains(rig.logText(), "settle_measured=0 settle_no_run=1 ")) << rig.logText();
    const AmbiguityResolution r = resolve(rig, galileo(newArcVariance(1)));
    EXPECT_TRUE(r.success) << rig.logText();
    EXPECT_EQ(r.num_fixed, 4);
}

TEST(PairHeldThroughReference, PairsAtThatSigmaWhichNobodyHeldStillWait) {
    // The same numbers where they are not hold scale (hold variance 1e-9 m^2).
    expectEveryCallRefused(userConfig(1e-9));
}

TEST(PairHeldThroughReference, APairHeldOnOneSignalOnlyIsNew) {
    // G03's L2W restarted: the hold on L1C alone does not make the pair held.
    ArStageRig rig(userConfig());
    ArScene s = bake(newArcVariance(0));
    s.P(3, 3) = 1e-5;
    EXPECT_FALSE(resolve(rig, s).success);
    EXPECT_TRUE(contains(rig.logText(), "settle_measured=0 settle_no_run=2 ")) << rig.logText();
}

TEST(PairHeldThroughReference, AHoldTooLooseToTellHeldFromFloatChangesNothing) {
    // At the loader's default of 1e-3 m^2 every float of the scene is inside ten hold variances.
    ArStageRig rig(userConfig(AmbiguityResolverConfig{}.hold_variance));
    EXPECT_FALSE(resolve(rig, bake(newArcVariance(0))).success);
    EXPECT_TRUE(contains(rig.logText(), "settle_measured=0 settle_no_run=3 ")) << rig.logText();
    EXPECT_FALSE(contains(rig.resolver->pairConditionsRunEndLine(), "change of reference"));
}
