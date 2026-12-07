/**
 * @file test_pair_step_detector.cpp
 * @brief The slip test on GPS L2W against L2C (slip/PairStepDetector.hpp): every case of its table, the bound, the
 *        counters, and the key.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "slip/PairStepDetector.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {
namespace {

/// A GPS satellite with L1C, L2W and L2X, L2W less L2X being @p difference (cycles).
PppObservation satellite(const std::string& sat, double difference) {
    PppObservation o{};
    o.satellite = sat;
    o.elevation = 35.0;
    o.raw_observed["L1C"] = 116154098.648;
    o.raw_observed["L2W"] = 90509720.471;
    o.raw_observed["L2X"] = 90509720.471 - difference;
    o.observed["L1C"] = o.raw_observed["L1C"];
    o.observed["L2W"] = o.raw_observed["L2W"];
    return o;
}

class PairStepDetectorTest : public ::testing::Test {
protected:
    CycleSlipConfig  config;
    PairStepDetector detector;
    double           t{ 100000.0 };

    void SetUp() override {
        config.pair_step_cyc = 0.35;
        config.lli_slip_mask = 3;
    }

    /// The next epoch, @p dt seconds on.
    std::vector<PairStep> epoch(const std::vector<PppObservation>& observations, bool gap = false, double dt = 30.0) {
        t += dt;
        return detector.detect(observations, t, dt, gap, config);
    }
    /// The next epoch with G04 alone; whether it is flagged.
    bool flagged(double difference) { return !epoch({ satellite("G04", difference) }).empty(); }

    const PairStepCounters& counters() const { return detector.counters()[0]; }
    void expectCounts(long long tests, long long openings, long long lock_bits) const {
        EXPECT_EQ(counters().tests, tests);
        EXPECT_EQ(counters().openings, openings);
        EXPECT_EQ(counters().lock_bits, lock_bits);
    }
};

TEST_F(PairStepDetectorTest, AStepOfTheBoundIsFlaggedWithItsValues) {
    EXPECT_FALSE(flagged(11.666));
    const auto steps = epoch({ satellite("G04", 12.018) });   // G04 at BAKE, day 145, 03:39:00
    ASSERT_EQ(steps.size(), 1u);
    EXPECT_EQ(steps[0].satellite, "G04");
    EXPECT_STREQ(steps[0].row->phase, "L2W");
    EXPECT_EQ(steps[0].partner, "L2X");
    EXPECT_NEAR(steps[0].step_cyc, 0.352, 1e-6);
    EXPECT_EQ(steps[0].bound_cyc, 0.35);
    EXPECT_EQ(steps[0].elevation, 35.0);
    expectCounts(1, 1, 0);
    EXPECT_EQ(counters().flags.at("G04"), 1);
}

TEST_F(PairStepDetectorTest, AStepBelowTheBoundIsNot) {
    EXPECT_FALSE(flagged(21.894));
    EXPECT_FALSE(flagged(22.243));                            // G09 at BAKE, day 145, 04:12:00
    expectCounts(1, 1, 0);
    EXPECT_TRUE(counters().flags.empty());
}

TEST_F(PairStepDetectorTest, AStepDownIsFlaggedToo) {
    EXPECT_FALSE(flagged(0.0));
    EXPECT_TRUE(flagged(-2.877));
}

TEST_F(PairStepDetectorTest, TheStepIsAgainstTheEpochBeforeAlsoAfterAFlag) {
    EXPECT_FALSE(flagged(-4.111));                            // G09 at WUH2, day 146, from 02:26:00
    EXPECT_TRUE(flagged(-3.489));
    EXPECT_TRUE(flagged(-3.947));                             // the break comes back
    EXPECT_FALSE(flagged(-4.051));
    expectCounts(3, 1, 0);
    EXPECT_EQ(counters().flags.at("G04"), 2);
}

TEST_F(PairStepDetectorTest, ASlowDriftOfManyCyclesIsNotFlagged) {
    for (int k = 0; k <= 40; ++k) EXPECT_FALSE(flagged(0.2 * k));
    expectCounts(40, 1, 0);
}

TEST_F(PairStepDetectorTest, EachSatelliteIsTestedOnItsOwn) {
    epoch({ satellite("G03", 1.0), satellite("G31", 2.0), satellite("G04", 3.0) });
    const auto steps = epoch({ satellite("G03", 1.516), satellite("G31", 2.1), satellite("G04", 4.045) });
    ASSERT_EQ(steps.size(), 2u);
    EXPECT_EQ(steps[0].satellite, "G03");
    EXPECT_EQ(steps[1].satellite, "G04");
    expectCounts(3, 3, 0);
}

TEST_F(PairStepDetectorTest, AGapOpensAnew) {
    EXPECT_FALSE(flagged(0.0));
    EXPECT_TRUE(epoch({ satellite("G04", 1.0) }, true, 90.0).empty());
    EXPECT_TRUE(flagged(2.0));
    expectCounts(1, 2, 0);
}

TEST_F(PairStepDetectorTest, AnEpochThatDidNotComeHereOpensAnew) {
    EXPECT_FALSE(flagged(0.0));
    t += 30.0;                                                // an epoch that ended before the slip tests
    EXPECT_FALSE(flagged(1.0));
    EXPECT_TRUE(flagged(2.0));
    expectCounts(1, 2, 0);
}

TEST_F(PairStepDetectorTest, ASatelliteMissingOnceOpensAnew) {
    epoch({ satellite("G03", 0.0), satellite("G04", 0.0) });
    EXPECT_TRUE(epoch({ satellite("G03", 0.0) }).empty());
    EXPECT_TRUE(epoch({ satellite("G03", 0.0), satellite("G04", 1.0) }).empty());
    EXPECT_EQ(epoch({ satellite("G03", 0.0), satellite("G04", 2.0) }).size(), 1u);
    expectCounts(2 + 2, 2 + 1, 0);
}

TEST_F(PairStepDetectorTest, APhaseMissingOnceOpensAnew) {
    for (const char* signal : { "L1C", "L2W", "L2X" }) {
        SCOPED_TRACE(signal);
        EXPECT_FALSE(flagged(0.0));
        PppObservation o = satellite("G04", 0.0);
        o.raw_observed.erase(signal);
        o.observed.erase(signal);
        EXPECT_TRUE(epoch({ o }).empty());
        EXPECT_FALSE(flagged(1.0));
        EXPECT_TRUE(flagged(2.0));
        epoch({});
    }
    expectCounts(3, 6, 0);
    EXPECT_EQ(counters().no_partner, 1);
}

TEST_F(PairStepDetectorTest, APhaseTheUserDoesNotTakeOpensAnew) {
    EXPECT_FALSE(flagged(0.0));
    PppObservation o = satellite("G04", 0.0);
    o.observed.erase("L2W");                                  // in the file, not in the filter
    EXPECT_TRUE(epoch({ o }).empty());
    EXPECT_FALSE(flagged(1.0));
    expectCounts(0, 2, 0);
}

TEST_F(PairStepDetectorTest, AnotherPartnerOpensAnew) {
    const auto with = [](const char* partner, double difference) {
        PppObservation o = satellite("G04", difference);
        o.raw_observed[partner] = o.raw_observed["L2X"];
        if (std::string(partner) != "L2X") o.raw_observed.erase("L2X");
        return o;
    };
    epoch({ with("L2X", 0.0) });
    EXPECT_TRUE(epoch({ with("L2L", 1.0) }).empty());
    const auto steps = epoch({ with("L2L", 2.0) });
    ASSERT_EQ(steps.size(), 1u);
    EXPECT_EQ(steps[0].partner, "L2L");
    EXPECT_TRUE(epoch({ with("L2S", 5.0) }).empty());
    EXPECT_EQ(epoch({ with("L2S", 6.0) }).size(), 1u);
    expectCounts(2, 3, 0);
}

TEST_F(PairStepDetectorTest, ALossOfLockBitIsNotTestedAndTheNextEpochIsTestedAgainstIt) {
    for (const char* signal : { "L1C", "L2W", "L2X" }) {
        for (const int bits : { 1, 2, 3 }) {
            SCOPED_TRACE(signal + std::to_string(bits));
            EXPECT_FALSE(flagged(0.0));
            PppObservation o = satellite("G04", 1.0);
            o.lli_flags[signal] = bits;
            EXPECT_TRUE(epoch({ o }).empty());
            EXPECT_FALSE(flagged(1.1));
            EXPECT_TRUE(flagged(2.1));
            epoch({});
        }
    }
    expectCounts(18, 9, 9);
}

TEST_F(PairStepDetectorTest, ABitAtAnOpeningIsAnOpening) {
    PppObservation o = satellite("G04", 0.0);
    o.lli_flags["L2W"] = 1;
    EXPECT_TRUE(epoch({ o }).empty());
    expectCounts(0, 1, 0);
}

TEST_F(PairStepDetectorTest, ABitOfAnotherPhaseOrOutsideTheMaskIsNotRead) {
    EXPECT_FALSE(flagged(0.0));
    PppObservation o = satellite("G04", 1.0);
    o.lli_flags["L5Q"] = 1;
    o.lli_flags["L1C"] = 4;
    EXPECT_EQ(epoch({ o }).size(), 1u);
}

TEST_F(PairStepDetectorTest, ASatelliteWithoutL2CIsNeverTested) {
    for (int k = 0; k < 3; ++k) {
        PppObservation o = satellite("G04", 5.0 * k);
        o.raw_observed.erase("L2X");
        EXPECT_TRUE(epoch({ o }).empty());
    }
    expectCounts(0, 0, 0);
    EXPECT_EQ(counters().no_partner, 3);
    EXPECT_FALSE(detector.neverTested(config));               // the data have no L2C
}

TEST_F(PairStepDetectorTest, AnotherSystemIsNotTested) {
    EXPECT_TRUE(epoch({ satellite("E04", 0.0) }).empty());
    EXPECT_TRUE(epoch({ satellite("E04", 5.0) }).empty());
    expectCounts(0, 0, 0);
    EXPECT_TRUE(detector.neverTested(config));
}

TEST_F(PairStepDetectorTest, OneSecondDataIsTestedFromSecondToSecond) {
    epoch({ satellite("G04", 0.0) }, false, 1.0);
    EXPECT_EQ(epoch({ satellite("G04", 1.0) }, false, 1.0).size(), 1u);
}

TEST_F(PairStepDetectorTest, AtZeroNothingIsTestedOrKept) {
    config.pair_step_cyc = 0.0;
    EXPECT_FALSE(PairStepDetector::armed(config));
    EXPECT_FALSE(flagged(0.0));
    EXPECT_FALSE(flagged(9.0));
    expectCounts(0, 0, 0);
    EXPECT_EQ(detector.summary(config), "");
    EXPECT_FALSE(detector.neverTested(config));
}

TEST_F(PairStepDetectorTest, TheSummaryNamesTheFlaggedSatellites) {
    epoch({ satellite("G03", 0.0), satellite("G04", 0.0) });
    epoch({ satellite("G03", 1.0), satellite("G04", 1.0) });
    epoch({ satellite("G03", 1.0), satellite("G04", 2.0) });
    EXPECT_TRUE(PairStepDetector::armed(config));
    EXPECT_EQ(detector.summary(config),
              "L2W less L2S/L2L/L2X, bound 0.35 cycle: 4 test(s), 2 opening(s), 0 left to a loss-of-lock bit, 0 "
              "satellite-epoch(s) without the second phase, 3 flag(s): G03 1, G04 2");
    EXPECT_FALSE(detector.neverTested(config));
}

/// The key as loaded; NaN when the loader refuses it.
double loadedBound(const std::string& cycle_slip) {
    const auto path = gnss_test::tempDir() / "pair_step.json";
    {
        std::ofstream out(path);
        out << R"({"processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]}, "estimation": {"cycle_slip": )"
            << cycle_slip << "}}";
    }
    LogManager log;
    GnssConfig config;
    bool loaded = false;
    try {
        loaded = config.loadFromJson(path, log);
    } catch (const std::exception&) {
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return loaded ? config.getCycleSlipConfig().pair_step_cyc : std::nan("");
}

TEST(PairStepConfigTest, TheKeyIsOffByDefaultAndReadInCycles) {
    EXPECT_EQ(loadedBound("{}"), 0.0);
    EXPECT_EQ(loadedBound(R"({"pair_step_cyc": 0.35})"), 0.35);
}

TEST(PairStepConfigTest, ABoundOutsideItsRangeIsRefused) {
    EXPECT_TRUE(std::isnan(loadedBound(R"({"pair_step_cyc": -0.1})")));
    EXPECT_TRUE(std::isnan(loadedBound(R"({"pair_step_cyc": 101})")));
}

} // namespace
} // namespace GnssProcessor
