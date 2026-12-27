/**
 * @file test_ar_arc_age.cpp
 * @brief Unit tests for the resolver's per-ambiguity arc age and information
 *        (@c AmbiguityResolver::refreshArcAges_, read by the ARCAGE line and by
 *        the maturity gate @c estimation.ambiguity_resolution.min_arc_info).
 *
 * The arc restarts on a change of the key's continuity generation.  Two refloat
 * paths are driven on a real StateManager: the refloat that the measurement build
 * re-seeds (the reset sets the pending-reseed mark and the build clears it before
 * the resolver runs, MeasurementModelStates.cpp), and the post-fit screen's
 * single-row reset, which is recorded with noteAmbiguityDiscontinuity only.  Before
 * the generation was read, neither restarted the arc: the age ran on across the
 * discontinuity.  The age and the information are read after each.
 *
 * Suite name @c ArArcAgeTest is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolver.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"

#include <string>
#include <vector>

namespace GnssProcessor {

/// Test seam for the arc age and information (friend in AmbiguityResolver.hpp).
struct ArArcAgeTestAccess {
    static int age(const AmbiguityResolver& r, const std::string& sat, const std::string& sig) {
        return r.arcAgeOf_(sat, sig);
    }
    static double info(const AmbiguityResolver& r, const std::string& sat, const std::string& sig) {
        return r.arcInfoOf_(sat, sig);
    }
    static double seconds(const AmbiguityResolver& r, const std::string& sat, const std::string& sig, double now_s) {
        return r.arcAgeSecondsOf_(sat, sig, now_s);
    }
};

} // namespace GnssProcessor

using namespace GnssProcessor;

namespace {

using Access = ArArcAgeTestAccess;

/// A resolver that only tracks arcs (fixing disabled; the arc ages update before the ar_mode gate).
AmbiguityResolverConfig arcOnlyConfig() {
    AmbiguityResolverConfig c;
    c.ar_mode = 0;
    return c;
}

/// One observation per satellite at 30 degrees elevation: each epoch adds sin^2(30) = 0.25 to the information.
std::vector<PppObservation> at30(const std::vector<std::string>& sats) {
    std::vector<PppObservation> obs;
    for (const auto& s : sats) {
        PppObservation o{};
        o.satellite = s;
        o.elevation = 30.0;
        obs.push_back(o);
    }
    return obs;
}

struct Bed {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    AmbiguityResolver resolver{ arcOnlyConfig(), log };
    const std::vector<PppObservation> obs = at30({ "G01", "G02" });
    const std::string k1 = StateKeys::makeAmbiguityKey("G01", "L1C");
    const std::string k2 = StateKeys::makeAmbiguityKey("G02", "L1C");

    Bed() {
        sm.addAmbiguity(k1, 0.0);
        sm.addAmbiguity(k2, 0.0);
    }
    void epochs(int n) {
        for (int i = 0; i < n; ++i) resolver.resolve(sm, obs);
    }
    int age(const char* sat) const { return Access::age(resolver, sat, "L1C"); }
    double info(const char* sat) const { return Access::info(resolver, sat, "L1C"); }
};

} // namespace

TEST(ArArcAgeTest, TheAgeInSecondsIsTheTimeSinceTheArcsFirstEpoch) {
    for (const double step : { 1.0, 30.0 }) {
        SCOPED_TRACE(step);
        Bed b;
        // Ten epochs across the end of a week, then a refloat of G01, then three more.
        GnssTime t{ 2300, 604800.0 - 5.0 * step };
        double now = 0.0;
        const auto epoch = [&] {
            std::vector<PppObservation> obs = b.obs;
            for (PppObservation& o : obs) o.time = t;
            b.resolver.resolve(b.sm, obs);
            now = TimeUtils::continuousGpsSeconds(t);
            t.tow += step;
            if (t.tow >= 604800.0) { t.tow -= 604800.0; ++t.week; }
        };
        const auto seconds = [&](const char* sat) { return Access::seconds(b.resolver, sat, "L1C", now); };
        epoch();
        EXPECT_DOUBLE_EQ(seconds("G01"), 0.0);
        for (int i = 0; i < 9; ++i) epoch();
        EXPECT_DOUBLE_EQ(seconds("G01"), 9.0 * step);
        ASSERT_TRUE(b.sm.resetAmbiguity(b.k1, 10.0));
        for (int i = 0; i < 3; ++i) epoch();
        EXPECT_DOUBLE_EQ(seconds("G01"), 2.0 * step);
        EXPECT_DOUBLE_EQ(seconds("G02"), 12.0 * step);
        EXPECT_DOUBLE_EQ(seconds("G03"), 0.0);   // unknown
    }
}

TEST(ArArcAgeTest, AgeCountsEpochsAndInformationSumsSinSquared) {
    Bed b;
    b.epochs(4);
    EXPECT_EQ(b.age("G01"), 4);
    EXPECT_NEAR(b.info("G01"), 4 * 0.25, 1e-12);
    EXPECT_EQ(b.age("G02"), 4);
}

TEST(ArArcAgeTest, OrdinaryStateUpdatesDoNotRestartTheArc) {
    Bed b;
    b.epochs(3);
    Eigen::VectorXd x = b.sm.getStateVector();
    x(b.sm.getAmbiguityIndex(b.k1)) += 0.37;   // a filter update writes the value, not the generation
    b.sm.setStateVector(x);
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 4);
    EXPECT_NEAR(b.info("G01"), 1.0, 1e-12);
}

TEST(ArArcAgeTest, RefloatReseededByTheMeasurementBuildRestartsTheArc) {
    Bed b;
    b.epochs(5);
    // The slip response refloats the key (pending-reseed mark set); the measurement build re-seeds the value and
    // clears the mark before the update, so the resolver never sees the mark.
    ASSERT_TRUE(b.sm.resetAmbiguity(b.k1, 10.0));
    ASSERT_TRUE(b.sm.isAmbiguityPendingReseed(b.k1));
    b.sm.clearPendingReseed(b.k1);
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 1);
    EXPECT_NEAR(b.info("G01"), 0.25, 1e-12);
    EXPECT_EQ(b.age("G02"), 6) << "the other satellite's arc runs on";
    b.epochs(2);
    EXPECT_EQ(b.age("G01"), 3);
    EXPECT_NEAR(b.info("G01"), 0.75, 1e-12);
}

TEST(ArArcAgeTest, RefloatWithTheMarkStillSetRestartsTheArcOnce) {
    Bed b;
    b.epochs(5);
    ASSERT_TRUE(b.sm.resetAmbiguity(b.k1, 10.0));
    b.epochs(1);   // the mark is still set at this call
    EXPECT_EQ(b.age("G01"), 1);
    b.epochs(2);   // a mark left standing does not restart the arc again: the generation has not moved
    EXPECT_EQ(b.age("G01"), 3);
}

TEST(ArArcAgeTest, DiscontinuityRecordedWithoutTheMarkRestartsTheArc) {
    Bed b;
    b.epochs(5);
    // The post-fit screen resets one row on its own copies of x and P and records it this way only.
    ASSERT_TRUE(b.sm.noteAmbiguityDiscontinuity(b.k1));
    ASSERT_FALSE(b.sm.isAmbiguityPendingReseed(b.k1));
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 1);
    EXPECT_NEAR(b.info("G01"), 0.25, 1e-12);
    EXPECT_EQ(b.age("G02"), 6);
}

TEST(ArArcAgeTest, DiscontinuityBetweenTwoResolverCallsIsNotMissed) {
    Bed b;
    b.epochs(5);
    // Two discontinuities with no resolver call between them: one restart at the next call.
    b.sm.noteAmbiguityDiscontinuity(b.k1);
    b.sm.noteAmbiguityDiscontinuity(b.k1);
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 1);
}

TEST(ArArcAgeTest, KeyThatLeavesAndReturnsStartsANewArc) {
    Bed b;
    b.epochs(5);
    ASSERT_TRUE(b.sm.removeAmbiguity(b.k1));
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 0) << "an absent key has no arc";
    b.sm.addAmbiguity(b.k1, 0.0);
    b.epochs(1);
    EXPECT_EQ(b.age("G01"), 1);
    EXPECT_NEAR(b.info("G01"), 0.25, 1e-12);
}
