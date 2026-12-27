/**
 * @file test_pair_test_floor.cpp
 * @brief The floor of the narrow-lane pair test for settled arcs (filter/FixingGateForms.hpp: testPairsWithFloor;
 *        keys estimation.ambiguity_resolution.nl_pair_test_floor_cyc and nl_pair_test_floor_min_age_s).
 *
 * The function first: without a floor it is the plain test bit for bit; an old pair under its floored bound passes and
 * over it is refused; a pair under the age limit reads exactly as in the plain test; the one wrong integer the plain test
 * is known to have stopped on observed data (a slipped Galileo satellite, 2.5 to 5.5 minutes after the slip) is refused at
 * a floor of 0.04 and of 0.05 cycle, and without the age limit some of it would pass.  Then the resolver, driven through
 * resolveWlConstrained with arcs of chosen age: the line and the counters of a call the floor lets through.
 *
 * Suite names @c PairTestFloor and @c PairTestFloorResolver are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "support/ArPairScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test;

namespace {

constexpr double kAlpha = 0.01;
constexpr double kOld   = 3600.0;   ///< An arc of an hour [s].
constexpr double kYoung = 300.0;    ///< An arc of five minutes [s].

/// A call of the pair test.
struct Call {
    std::vector<double> frac, sigma, age_s;

    Call& add(double f, double s, double age) {
        frac.push_back(f);
        sigma.push_back(s);
        age_s.push_back(age);
        return *this;
    }
    PairSigmaTest plain(double scale = 1.0) const { return testPairsBySigma(frac, sigma, scale, kAlpha); }
    PairFloorTest floored(double cyc, double min_age_s = 600.0, double scale = 1.0) const {
        return testPairsWithFloor(frac, sigma, age_s, { cyc, min_age_s }, scale, kAlpha);
    }
};

/// Three quiet old pairs, then the one under test.  Four pairs: the bound is 3.02 sigmas.
Call withPair(double frac, double sigma, double age_s) {
    return Call().add(0.005, 0.02, kOld).add(-0.01, 0.03, kOld).add(0.002, 0.006, kOld).add(frac, sigma, age_s);
}

/// Bit equality of two outcomes.
void expectSame(const PairSigmaTest& a, const PairSigmaTest& b) {
    EXPECT_EQ(a.refuse, b.refuse);
    EXPECT_EQ(a.max_stat, b.max_stat);
    EXPECT_EQ(a.threshold, b.threshold);
    EXPECT_EQ(a.worst, b.worst);
    EXPECT_EQ(a.no_scale, b.no_scale);
}

} // namespace

// ---------------------------------------------------------------------------
// The function
// ---------------------------------------------------------------------------

TEST(PairTestFloor, WithoutAFloorItIsThePlainTest) {
    for (const double f : { 0.0, 0.05, 0.10, 0.30 })
        for (const double age : { 0.0, kYoung, kOld }) {
            const Call c = withPair(f, 0.02, age);
            const PairFloorTest t = c.floored(0.0);
            expectSame(t.test, c.plain());
            expectSame(t.plain, c.plain());
            EXPECT_FALSE(t.admits());
            EXPECT_EQ(t.floored, 0);
        }
}

TEST(PairTestFloor, AnOldPairPassesUnderTheFlooredBoundAndIsRefusedOverIt) {
    // hypot(0.02, 0.04) = 0.0447 cycle, times 3.02: the bound goes from 0.060 to 0.135 cycle.
    EXPECT_FALSE(withPair(0.055, 0.02, kOld).plain().refuse);
    EXPECT_TRUE(withPair(0.065, 0.02, kOld).plain().refuse);

    const PairFloorTest under = withPair(0.130, 0.02, kOld).floored(0.04);
    EXPECT_TRUE(under.plain.refuse);
    EXPECT_FALSE(under.test.refuse);
    EXPECT_TRUE(under.admits());
    EXPECT_NEAR(under.test.max_stat, 0.130 / std::hypot(0.02, 0.04), 1e-12);
    EXPECT_EQ(under.test.threshold, under.plain.threshold);
    EXPECT_EQ(under.floored, 4);
    EXPECT_EQ(under.over, std::vector<int>{ 3 });
    EXPECT_EQ(under.youngest_s, kOld);
    EXPECT_FALSE(under.young_over);

    const PairFloorTest over = withPair(0.140, 0.02, kOld).floored(0.04);
    EXPECT_TRUE(over.test.refuse);
    EXPECT_FALSE(over.admits());
    EXPECT_EQ(over.test.worst, 3);
}

TEST(PairTestFloor, APairThatIsHeldIsOldToo) {
    // Both satellites held: a sigma of the hold's own noise, over which two millimetres are four sigmas.
    EXPECT_TRUE(withPair(0.025, 0.006, kOld).plain().refuse);
    EXPECT_TRUE(withPair(0.025, 0.006, kOld).floored(0.04).admits());
}

TEST(PairTestFloor, AYoungPairReadsExactlyAsInThePlainTest) {
    for (const double f : { 0.03, 0.055, 0.065, 0.10, 0.30 }) {
        const Call c = withPair(f, 0.02, kYoung);
        const PairFloorTest t = c.floored(0.05);
        EXPECT_EQ(t.test.refuse, c.plain().refuse);
        EXPECT_FALSE(t.admits());
        EXPECT_EQ(t.floored, 3);   // the other three
        if (!c.plain().refuse) continue;
        expectSame(t.test, c.plain());   // the same pair, the same statistic
        EXPECT_TRUE(t.young_over);
        EXPECT_EQ(t.youngest_s, kYoung);
    }
}

TEST(PairTestFloor, OneYoungPairOverItsBoundRefusesACallTheFloorWouldHaveLetThrough) {
    Call c = withPair(0.10, 0.02, kOld);
    EXPECT_TRUE(c.floored(0.04).admits());
    c.add(0.10, 0.02, kYoung);
    const PairFloorTest t = c.floored(0.04);
    EXPECT_TRUE(t.test.refuse);
    EXPECT_EQ(t.test.worst, 4);
    EXPECT_EQ(t.over, (std::vector<int>{ 3, 4 }));
    EXPECT_EQ(t.youngest_s, kYoung);
    EXPECT_TRUE(t.young_over);
}

TEST(PairTestFloor, TheAgeLimitIsReachedAtItsValue) {
    EXPECT_FALSE(withPair(0.10, 0.02, 599.999).floored(0.04).admits());
    EXPECT_TRUE(withPair(0.10, 0.02, 600.0).floored(0.04).admits());
    EXPECT_TRUE(withPair(0.10, 0.02, 0.0).floored(0.04, 0.0).admits());   // a limit of 0: every pair
    EXPECT_FALSE(withPair(0.10, 0.02, kOld).floored(0.04, 7200.0).admits());
}

TEST(PairTestFloor, TheWrongIntegerAfterASlipIsRefused) {
    // Station BAKE, 2026 day 145, E19 after its slip of 03:37:30, in the 5 h and 3 h rows of the GPS and Galileo user: the
    // fraction, the formal sigma and the minutes since the slip of the calls the plain test refused.
    struct Refusal { double frac, sigma, minutes; };
    const std::vector<Refusal> e19{
        { 0.298, 0.062, 4.0 }, { 0.230, 0.068, 2.5 }, { 0.250, 0.066, 3.0 }, { 0.269, 0.064, 3.5 }, { 0.293, 0.062, 4.0 },
        { 0.307, 0.061, 4.0 }, { 0.279, 0.058, 4.5 }, { 0.268, 0.055, 5.0 }, { 0.245, 0.065, 4.0 }, { 0.275, 0.064, 4.5 },
        { 0.286, 0.063, 5.0 }, { 0.301, 0.062, 5.5 }, { 0.221, 0.068, 2.5 }, { 0.240, 0.066, 3.0 }, { 0.258, 0.065, 3.5 },
        { 0.223, 0.067, 3.0 }, { 0.261, 0.064, 4.0 },
    };
    int through_without_the_limit = 0;
    for (const Refusal& r : e19) {
        Call c;
        for (int k = 0; k < 5; ++k) c.add(0.003, 0.006, kOld);   // five held pairs: six in all, a bound of 3.14 sigmas
        c.add(r.frac, r.sigma, 60.0 * r.minutes);
        ASSERT_TRUE(c.plain().refuse) << r.frac;
        for (const double cyc : { 0.04, 0.05 }) {
            EXPECT_TRUE(c.floored(cyc).test.refuse) << r.frac << " at " << cyc;
            EXPECT_TRUE(c.floored(cyc).young_over);
            through_without_the_limit += c.floored(cyc, 0.0).admits() ? 1 : 0;
        }
    }
    EXPECT_GT(through_without_the_limit, 0);   // what the age limit is for
}

TEST(PairTestFloor, TheClassScaleDoesNotMultiplyTheFloor) {
    const PairFloorTest t = withPair(0.15, 0.02, kOld).floored(0.04, 600.0, 2.0);
    EXPECT_NEAR(t.test.max_stat, 0.15 / std::hypot(2.0 * 0.02, 0.04), 1e-12);
    EXPECT_TRUE(t.admits());
}

TEST(PairTestFloor, TheFloorGivesNoScaleToAPairWithoutOne) {
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    for (const double s : { 0.0, -1.0, inf, nan }) {
        const Call c = withPair(0.40, s, kOld);
        const PairFloorTest t = c.floored(0.04);
        EXPECT_EQ(t.test.no_scale, 1);
        EXPECT_EQ(t.test.no_scale, t.plain.no_scale);
        EXPECT_FALSE(t.test.refuse);
        EXPECT_EQ(t.floored, 3);
        EXPECT_TRUE(t.over.empty());
    }
}

TEST(PairTestFloor, ACallIsCountedByItsYoungestArcOverTheBound) {
    PairFloorCounts n;
    n.note(withPair(0.01, 0.02, kOld).floored(0.04));           // the plain test admits it: not counted
    for (const double age : { 600.0, 1799.0, 1800.0, 3600.0, 7199.0, 7200.0, 50000.0 })
        n.note(withPair(0.10, 0.02, age).floored(0.04));
    n.note(withPair(0.10, 0.02, 300.0).floored(0.04, 60.0));    // an age limit of one minute
    n.note(withPair(0.10, 0.02, kYoung).floored(0.04));
    n.note(withPair(0.20, 0.02, kOld).floored(0.04));
    n.note(withPair(0.30, 0.02, kOld).floored(0.04));
    n.passed = 6;
    EXPECT_EQ(n.admitted, (std::array<long long, 5>{ 1, 2, 1, 2, 2 }));
    EXPECT_EQ(n.refused_young, 1);
    EXPECT_EQ(n.refused_old, 2);
    EXPECT_EQ(n.clause({ 0.04, 600.0 }),
              "; pair-test floor 0.04 cycle from 600 s: 8 calls the plain test refuses let through (minutes of the youngest "
              "arc 0-10: 1, 10-30: 2, 30-60: 1, 60-120: 2, 120+: 2), 6 of them past every later gate; 3 still refused, 1 of "
              "them by a pair under that age");
    EXPECT_EQ(n.clause({ 0.0, 600.0 }), "");
}

// ---------------------------------------------------------------------------
// The resolver
// ---------------------------------------------------------------------------

namespace {

/// State variance [m^2] of a narrow-lane sigma of 0.02 cycle.
constexpr double kVarFiftiethCycle = kVarTenthCycle * 0.04;

/// The pair form with a floor and no condition after it.
AmbiguityResolverConfig floorConfig(double cyc, double min_age_s = 600.0) {
    AmbiguityResolverConfig c = pairFormConfig();
    c.nl_pair_common_test     = false;
    c.nl_pair_small_call_odds = false;
    c.nl_pair_test_floor      = { cyc, min_age_s };
    return c;
}

/// Five GPS pairs at a sigma of 0.02 cycle, the one of G20 a tenth of a cycle off its integer: five sigmas.
ArScene offScene() { return constellation(System::GPS, { 0.10, 0.004, -0.006, 0.008, -0.003 }, kVarFiftiethCycle); }

/// Every arc of the scene stands since @p age_s.
void startArcs(ArStageRig& rig, const ArScene& s, double age_s) {
    const double now = s.obs.front().time.tow;   // the scene's week is 0
    for (const auto& p : s.pairs)
        for (const std::string& sat : { p.sat_i, p.sat_ref })
            ArWlcStageTestAccess::startArc(*rig.resolver, sat, p.signal, now - age_s);
}

/// One arc of the scene stands since @p age_s.
void startArc(ArStageRig& rig, const ArScene& s, const std::string& sat, const std::string& signal, double age_s) {
    ArWlcStageTestAccess::startArc(*rig.resolver, sat, signal, s.obs.front().time.tow - age_s);
}

/// The first line of @p text that has @p word; empty without one.
std::string lineWith(const std::string& text, const std::string& word) {
    const std::size_t at = text.find(word);
    return at == std::string::npos ? std::string() : text.substr(at, text.find('\n', at) - at);
}

} // namespace

TEST(PairTestFloorResolver, WithoutTheKeyNothingOfItIsWritten) {
    ArStageRig rig(floorConfig(0.0));
    const ArScene s = offScene();
    startArcs(rig, s, kOld);
    EXPECT_FALSE(rig.resolver->pairTestFloorActive());
    EXPECT_FALSE(resolve(rig, s).success);
    const std::string log = rig.logText(), sigma = lineWith(log, "PAIRSIGMA");
    EXPECT_TRUE(contains(sigma, " refuse=1 cap_refuses=0")) << sigma;
    EXPECT_FALSE(contains(sigma, "plain_stat")) << sigma;
    EXPECT_FALSE(contains(log, "PAIRFLOOR")) << log;
    EXPECT_FALSE(contains(rig.resolver->pairConditionsRunEndLine(), "floor"));
    EXPECT_EQ(rig.resolver->fixingGateCounters().pair_floor.refused_old, 0);
}

TEST(PairTestFloorResolver, ACallOfOldArcsIsLetThroughLoggedAndCounted) {
    ArStageRig rig(floorConfig(0.04));
    const ArScene s = offScene();
    startArcs(rig, s, kOld);
    EXPECT_TRUE(rig.resolver->pairTestFloorActive());
    EXPECT_TRUE(resolve(rig, s).success) << rig.logText();

    const std::string log = rig.logText(), sigma = lineWith(log, "PAIRSIGMA"), floor = lineWith(log, "PAIRFLOOR");
    EXPECT_TRUE(contains(sigma, " refuse=0 cap_refuses=0 plain_stat=")) << sigma;
    EXPECT_TRUE(contains(sigma, " plain_refuse=1 floored=5")) << sigma;
    EXPECT_TRUE(contains(floor, "PAIRFLOOR tow=345600.0 n=5 plain_stat=")) << floor;
    EXPECT_TRUE(contains(floor, " passed=1 G20-G12:0.1000:0.0")) << floor;
    EXPECT_TRUE(contains(floor, ":3600")) << floor;
    EXPECT_FALSE(contains(floor, "G21-")) << floor;   // only the pairs over the plain bound

    const PairFloorCounts& n = rig.resolver->fixingGateCounters().pair_floor;
    EXPECT_EQ(n.admitted, (std::array<long long, 5>{ 0, 0, 0, 1, 0 }));
    EXPECT_EQ(n.passed, 1);
    EXPECT_EQ(rig.resolver->fixingGateCounters().pair_refused, 0);
    EXPECT_TRUE(contains(rig.resolver->pairConditionsRunEndLine(),
                         "; pair-test floor 0.04 cycle from 600 s: 1 calls the plain test refuses let through"))
        << rig.resolver->pairConditionsRunEndLine();
}

TEST(PairTestFloorResolver, ACallAtTheFlooredBoundIsStillRefused) {
    ArStageRig rig(floorConfig(0.04));
    const ArScene s = constellation(System::GPS, { 0.20, 0.004, -0.006, 0.008, -0.003 }, kVarFiftiethCycle);
    startArcs(rig, s, kOld);
    EXPECT_FALSE(resolve(rig, s).success);
    EXPECT_FALSE(contains(rig.logText(), "PAIRFLOOR"));
    EXPECT_EQ(rig.resolver->fixingGateCounters().pair_floor.refused_old, 1);
    EXPECT_EQ(rig.resolver->fixingGateCounters().pair_refused, 1);
}

TEST(PairTestFloorResolver, OneYoungArcOfThePairKeepsThePlainTest) {
    // Either satellite and either signal: the pair's youngest arc counts.  A pair that fits has no say.
    for (const char* sat : { "G20", "G12" })
        for (const char* signal : { "L1C", "L2W" }) {
            SCOPED_TRACE(std::string(sat) + " " + signal);
            ArStageRig rig(floorConfig(0.05));
            const ArScene s = offScene();
            startArcs(rig, s, kOld);
            startArc(rig, s, sat, signal, kYoung);
            EXPECT_FALSE(resolve(rig, s).success);
            EXPECT_EQ(rig.resolver->fixingGateCounters().pair_floor.refused_young, 1);
        }
    ArStageRig rig(floorConfig(0.05));
    const ArScene s = offScene();
    startArcs(rig, s, kOld);
    startArc(rig, s, "G23", "L1C", kYoung);
    EXPECT_TRUE(resolve(rig, s).success) << rig.logText();
}

TEST(PairTestFloorResolver, AnArcOfUnknownAgeIsYoung) {
    ArStageRig rig(floorConfig(0.05));
    EXPECT_FALSE(resolve(rig, offScene()).success);
    EXPECT_EQ(rig.resolver->fixingGateCounters().pair_floor.refused_young, 1);
}

TEST(PairTestFloorResolver, ACallALaterConditionRefusesIsCountedAsLetThroughAndNotAsPassed) {
    // Four arcs a tenth of a cycle off, all one way: the pivot's own ambiguity is off, and the common-fraction test says so.
    AmbiguityResolverConfig c = floorConfig(0.04);
    c.nl_pair_common_test = true;
    ArStageRig rig(c);
    const ArScene s = constellation(System::GPS, { 0.100, 0.101, 0.099, 0.102 }, kVarFiftiethCycle);
    startArcs(rig, s, kOld);
    EXPECT_FALSE(resolve(rig, s).success);
    EXPECT_TRUE(contains(lineWith(rig.logText(), "PAIRFLOOR"), " passed=0 G20-G12:")) << rig.logText();
    const PairFloorCounts& n = rig.resolver->fixingGateCounters().pair_floor;
    EXPECT_EQ(n.admitted[3], 1);
    EXPECT_EQ(n.passed, 0);
    EXPECT_EQ(rig.resolver->fixingGateCounters().common_refused, 1);
}
