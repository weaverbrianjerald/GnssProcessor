/**
 * @file test_gf_jump_witness.cpp
 * @brief What a GPS satellite's other phases say to a flag of the user's geometry-free jump test
 *        (slip/GfJumpWitness.hpp): what moves the three readings and what does not, when nothing can tell, the step the
 *        test compares the flagged one with, the second look, the counters, and the key.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "slip/GfJumpWitness.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

using Cycles = std::map<std::string, double>;   ///< By signal.

double frequency(const std::string& signal) {
    return signal[1] == '1' ? Constants::GPS_L1_FREQ : signal[1] == '2' ? Constants::GPS_L2_FREQ : Constants::GPS_L5_FREQ;
}
double wavelength(const std::string& signal) { return Constants::SPEED_OF_LIGHT / frequency(signal); }

class GfJumpWitnessTest : public ::testing::Test {
protected:
    GfJumpWitness witness;
    std::string   sat{ "G04" };
    Cycles        phase{ { "L1C", 116154098.648 }, { "L2W", 90509720.471 }, { "L2X", 90509708.805 },
                         { "L5Q", 86738484.312 } };
    std::map<std::string, int> bits;   ///< Loss-of-lock bits at the next epoch, by signal.
    double        t{ 100000.0 };

    /// The next epoch, with G04 alone.
    void epoch(double dt = 30.0, bool gap = false) {
        t += dt;
        PppObservation o{};
        o.satellite    = sat;
        o.elevation    = 35.0;
        o.raw_observed = phase;
        o.lli_flags    = bits;
        for (const char* signal : { "L1C", "L2W" })
            if (phase.count(signal)) o.observed[signal] = phase[signal];
        witness.advance({ o }, t, dt, gap, 3);
        bits.clear();
    }
    /// Every phase moves by a range or a clock (m).
    void moveRange(double metres) {
        for (auto& [signal, cycles] : phase) cycles += metres / wavelength(signal);
    }
    /// Every phase moves by a slant ionosphere (m on L1).
    void moveIonosphere(double metres) {
        for (auto& [signal, cycles] : phase)
            cycles -= metres * std::pow(Constants::GPS_L1_FREQ / frequency(signal), 2) / wavelength(signal);
    }
    void slip(const Cycles& cycles) {
        for (const auto& [signal, n] : cycles) phase[signal] += n;
    }
    /// The first two epochs: a quiet step, with which the test compares the next one.
    void start() {
        epoch();
        epoch();
    }
    /// The test flags the satellite at this epoch, against the step that ends @p back epochs before.
    GfJumpVerdict flag(int back = 1) { return witness.judge(sat, "L1C", "L2W", back, SlipReset{}); }
    /// What the other phases say to a step with a slip in it, flagged.
    GfJumpReading readingOf(const Cycles& cycles) {
        start();
        slip(cycles);
        epoch();
        return flag().reading;
    }
    /// Why nothing can tell at this epoch; empty when the flagged step is read.
    std::string unread() {
        const GfJumpVerdict v = flag();
        EXPECT_EQ(v.withheld, v.reading.quiet() && v.compared->quiet());
        EXPECT_EQ(v.compared.has_value(), v.reading.quiet());
        return v.reading.unread;
    }
};

// ---- What moves the readings ------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, NothingMovesAndAllIsQuiet) {
    start();
    moveRange(19500.0);
    epoch();
    const GfJumpVerdict v = flag();
    EXPECT_TRUE(v.withheld);
    EXPECT_NEAR(v.reading.l2_cyc, 0.0, 1e-6);
    EXPECT_NEAR(v.reading.carriers_m, 0.0, 1e-6);
    EXPECT_TRUE(std::isnan(v.reading.l1_cyc));                // no L1W
    EXPECT_EQ(witness.counters().withheld, 1);
}

TEST_F(GfJumpWitnessTest, AnIonosphericStepOfHalfAMetreIsQuiet) {
    start();
    moveIonosphere(0.5);                                      // to the test six cycles on each carrier
    epoch();
    EXPECT_TRUE(flag().withheld);
}

TEST_F(GfJumpWitnessTest, AReceiverClockStepOfAMillisecondIsQuiet) {
    start();
    moveRange(299792.458);                                    // UTQI, day 144, 04:06:00
    epoch();
    EXPECT_TRUE(flag().withheld);
}

TEST_F(GfJumpWitnessTest, OneCycleOfL1CIsSeen) {
    const GfJumpReading r = readingOf({ { "L1C", 1.0 } });
    EXPECT_TRUE(r.stepped());
    EXPECT_NEAR(r.carriers_m, 0.0543, 1e-4);
    EXPECT_NEAR(r.l2_cyc, 0.0, 1e-6);
    EXPECT_EQ(witness.counters().stepped, 1);
}

TEST_F(GfJumpWitnessTest, OneCycleOfL2WAndL2CIsSeen) {
    const GfJumpReading r = readingOf({ { "L2W", 1.0 }, { "L2X", 1.0 } });
    EXPECT_TRUE(r.stepped());
    EXPECT_NEAR(r.carriers_m, -0.3775, 1e-4);
    EXPECT_NEAR(r.l2_cyc, 0.0, 1e-6);
}

TEST_F(GfJumpWitnessTest, OneCycleOfL5IsSeen) {
    const GfJumpReading r = readingOf({ { "L5Q", 1.0 } });
    EXPECT_TRUE(r.stepped());
    EXPECT_NEAR(r.carriers_m, 0.3212, 1e-4);
}

TEST_F(GfJumpWitnessTest, HalfACycleOfL2WAloneIsSeen) {
    const GfJumpReading r = readingOf({ { "L2W", -0.5 } });
    EXPECT_TRUE(r.stepped());
    EXPECT_NEAR(r.l2_cyc, -0.5, 1e-6);
    EXPECT_NEAR(r.carriers_m, 0.0, 1e-6);                     // the three carriers are L1C, L2C and L5
}

/// Half a cycle on L1C moves the three carriers by 27.1 mm, which is at their bound.  Here 1 mm of noise holds against it.
const Cycles kHalfACycleOfL1C{ { "L1C", 0.5 }, { "L5Q", -0.001 / 1.2606 / wavelength("L5Q") } };

TEST_F(GfJumpWitnessTest, HalfACycleOfL1CIsSeenWithL1W) {
    phase["L1W"] = phase["L1C"] - 3.0;
    const GfJumpReading r = readingOf(kHalfACycleOfL1C);
    EXPECT_TRUE(r.stepped());
    EXPECT_NEAR(r.l1_cyc, 0.5, 1e-6);
    EXPECT_LT(r.carriers_m, kGfJumpWitnessCarriersM);
}

// ---- The limits -------------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, HalfACycleOfL1CIsNotSeenWithoutL1W) {
    const GfJumpReading r = readingOf(kHalfACycleOfL1C);
    EXPECT_TRUE(r.quiet());
    EXPECT_NEAR(r.carriers_m, 0.0261, 1e-4);
}

TEST_F(GfJumpWitnessTest, AnEqualSlipIsNotSeen) {
    const GfJumpReading r = readingOf({ { "L1C", 1.0 }, { "L2W", 1.0 }, { "L2X", 1.0 }, { "L5Q", 1.0 } });
    EXPECT_TRUE(r.quiet());
    EXPECT_NEAR(r.carriers_m, -0.002, 1e-4);
}

TEST_F(GfJumpWitnessTest, SevenOnL1COneOnL2IsNotSeen) {
    const GfJumpReading r = readingOf({ { "L1C", 7.0 }, { "L2W", 1.0 }, { "L2X", 1.0 } });
    EXPECT_TRUE(r.quiet());                                   // the wide-lane test sees its six cycles
    EXPECT_NEAR(r.carriers_m, 0.0023, 1e-4);
}

// ---- When nothing can tell --------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, WithoutL2COrL5NothingCanTell) {
    for (const char* signal : { "L2X", "L5Q" }) {
        SCOPED_TRACE(signal);
        const std::string name = signal[1] == '2' ? "L2C" : "L5";
        const double cycles = phase[signal];
        epoch();
        phase.erase(signal);
        epoch();
        EXPECT_EQ(unread(), "no " + name);
        phase[signal] = cycles;
        epoch();
        EXPECT_EQ(unread(), name + " not at both epochs");
        epoch();
        EXPECT_EQ(unread(), "");
        EXPECT_EQ(witness.counters().unread.at("no " + name), 1);
    }
    EXPECT_EQ(witness.counters().readable, 4);
}

TEST_F(GfJumpWitnessTest, AnotherL2COrL5SignalNothingCanTell) {
    epoch();
    phase["L2L"] = phase["L2X"];
    phase.erase("L2X");
    epoch();
    EXPECT_EQ(unread(), "L2C not at both epochs");
    phase["L5X"] = phase["L5Q"];
    phase.erase("L5Q");
    epoch();
    EXPECT_EQ(unread(), "L5 not at both epochs");
    epoch();
    EXPECT_EQ(unread(), "");
}

TEST_F(GfJumpWitnessTest, L1WAtOneEpochOnlyNothingCanTell) {
    epoch();
    phase["L1W"] = phase["L1C"];
    epoch();
    EXPECT_EQ(unread(), "L1W not at both epochs");
    epoch();
    EXPECT_EQ(unread(), "");
    phase.erase("L1W");
    epoch();
    EXPECT_EQ(unread(), "L1W not at both epochs");
}

TEST_F(GfJumpWitnessTest, ALockBitOnAPhaseReadNothingCanTell) {
    phase["L1W"] = phase["L1C"];
    epoch();
    for (const std::string signal : { "L1C", "L1W", "L2W", "L2X", "L5Q" }) {
        SCOPED_TRACE(signal);
        for (const int bit : { 1, 2 }) {
            bits[signal] = bit;
            epoch();
            EXPECT_EQ(unread(), "loss-of-lock bit on " + signal);
        }
        epoch();                                              // a bit at the epoch before does not count
        EXPECT_EQ(unread(), "");
    }
    bits = { { "L1C", 4 }, { "L1L", 1 } };                    // outside the mask; a phase that is not read
    epoch();
    EXPECT_EQ(unread(), "");
}

TEST_F(GfJumpWitnessTest, AGapForgetsTheEpochBefore) {
    epoch();
    EXPECT_EQ(unread(), "no epoch before");
    epoch(300.0, true);
    EXPECT_EQ(unread(), "no epoch before");
    t += 30.0;                                                // an epoch that ended before the slip tests
    epoch();
    EXPECT_EQ(unread(), "no epoch before");
    epoch();
    EXPECT_EQ(unread(), "");
}

TEST_F(GfJumpWitnessTest, OnlyGpsIsRead) {
    sat = "E04";
    epoch();
    epoch();
    EXPECT_EQ(unread(), "no L1C or L2W");
}

TEST_F(GfJumpWitnessTest, TheTestOnOtherPhasesNothingCanTell) {
    start();
    epoch();
    EXPECT_EQ(witness.judge(sat, "L1C", "L2X", 1, SlipReset{}).reading.unread, "the test is on L1C/L2X");
    EXPECT_EQ(witness.judge(sat, "L1W", "L2W", 1, SlipReset{}).reading.unread, "the test is on L1W/L2W");
    EXPECT_EQ(witness.counters().withheld, 0);
}

// ---- The step the test compares the flagged one with --------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, AFlagAgainstABrokenStepResets) {
    start();
    slip({ { "L1C", 1.0 } });                                 // a break that the test did not flag
    epoch();
    epoch();                                                  // nothing more moves: to the test, a cycle back
    const GfJumpVerdict v = flag();
    EXPECT_FALSE(v.withheld);
    EXPECT_TRUE(v.reading.quiet());
    ASSERT_TRUE(v.compared.has_value());
    EXPECT_TRUE(v.compared->stepped());
    EXPECT_NEAR(v.compared->carriers_m, 0.0543, 1e-4);
    EXPECT_EQ(v.comparedText(), "; compared step: L2W less L2C +0.000 cycle, three carriers +54.3 mm");
    EXPECT_EQ(witness.counters().compared_stepped, 1);
    epoch();
    EXPECT_TRUE(witness.secondLooks().empty());               // a reset that was made is not looked at again
    EXPECT_TRUE(flag().withheld);
}

TEST_F(GfJumpWitnessTest, AFlagAgainstAnUnreadStepResets) {
    start();
    bits["L5Q"] = 1;
    epoch();
    epoch();
    const GfJumpVerdict v = flag();
    EXPECT_FALSE(v.withheld);
    EXPECT_TRUE(v.reading.quiet());
    ASSERT_TRUE(v.compared.has_value());
    EXPECT_EQ(v.compared->unread, "loss-of-lock bit on L5Q");
    EXPECT_EQ(witness.counters().compared_unread.at("loss-of-lock bit on L5Q"), 1);
}

TEST_F(GfJumpWitnessTest, TheComparedStepIsOneOrTwoEpochsBack) {
    start();
    slip({ { "L1C", 1.0 } });
    epoch();
    for (const int broken : { 1, 2, 3 }) {                    // how many epochs back the broken step now ends
        SCOPED_TRACE(broken);
        epoch();
        EXPECT_EQ(flag(1).withheld, broken != 1);
        EXPECT_EQ(flag(2).withheld, broken != 2);
    }
}

TEST_F(GfJumpWitnessTest, AGapForgetsTheComparedStep) {
    start();
    epoch(300.0, true);
    epoch();
    const GfJumpVerdict gap = flag();
    EXPECT_FALSE(gap.withheld);
    ASSERT_TRUE(gap.compared.has_value());
    EXPECT_EQ(gap.compared->unread, "no epoch before");
    epoch();
    EXPECT_TRUE(flag(1).withheld);
    EXPECT_FALSE(flag(2).withheld);                           // that step ends at the gap
}

TEST_F(GfJumpWitnessTest, AFlaggedStepThatMovedIsNotComparedFurther) {
    const GfJumpReading r = readingOf({ { "L1C", 1.0 } });
    EXPECT_TRUE(r.stepped());
    EXPECT_FALSE(flag().compared.has_value());
    EXPECT_EQ(flag().comparedText(), "");
}

// ---- The second look --------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, TheSecondLookIsFromTheEpochBeforeTheFlag) {
    start();
    slip({ { "L1C", 0.26 } });                                // 14 mm, as G25 at WUH2, day 147, 05:29:00
    epoch();
    EXPECT_TRUE(flag().withheld);
    EXPECT_TRUE(witness.secondLooks().empty());
    slip({ { "L1C", 0.26 } });                                // 14 mm more: 28 since the epoch before the flag
    epoch();
    ASSERT_EQ(witness.secondLooks().size(), 1u);
    EXPECT_EQ(witness.secondLooks()[0].satellite, "G04");
    EXPECT_TRUE(witness.secondLooks()[0].reading.stepped());
    EXPECT_NEAR(witness.secondLooks()[0].reading.carriers_m, 0.0282, 1e-4);
    EXPECT_FALSE(flag().withheld);                            // not again, though this step alone is quiet
    EXPECT_EQ(witness.counters().later_stepped, 1);
    EXPECT_EQ(witness.counters().stepped, 1);
    epoch();
    EXPECT_TRUE(witness.secondLooks().empty());
}

TEST_F(GfJumpWitnessTest, ASecondLookThatCannotBeReadSaysWhy) {
    for (const std::string reason : { "no L1C or L2W", "no L5", "a gap" }) {
        SCOPED_TRACE(reason);
        const Cycles all = phase;
        epoch(300.0, true);
        start();
        EXPECT_TRUE(flag().withheld);
        if (reason == "no L1C or L2W") phase.erase("L2W");
        if (reason == "no L5") phase.erase("L5Q");
        epoch(reason == "a gap" ? 300.0 : 30.0, reason == "a gap");
        ASSERT_EQ(witness.secondLooks().size(), 1u);
        EXPECT_EQ(witness.secondLooks()[0].reading.unread, reason);
        EXPECT_EQ(witness.counters().later_unread.at(reason), 1);
        phase = all;
    }
}

// ---- The run-end line -------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessTest, TheSummaryAddsUp) {
    epoch();
    EXPECT_EQ(unread(), "no epoch before");
    slip({ { "L1C", 1.0 } });
    epoch();
    EXPECT_TRUE(flag().reading.stepped());
    epoch();
    EXPECT_FALSE(flag().withheld);                            // the compared step moved
    epoch();
    SlipReset met;
    met.held = met.pivot = true;
    EXPECT_TRUE(witness.judge(sat, "L1C", "L2W", 1, met).withheld);
    epoch();
    EXPECT_TRUE(flag().withheld);
    met            = SlipReset{};
    met.with_other = true;
    epoch();
    EXPECT_TRUE(witness.judge(sat, "L1C", "L2W", 1, met).withheld);
    bits["L5Q"] = 1;
    epoch();
    EXPECT_EQ(unread(), "loss-of-lock bit on L5Q");
    epoch();
    EXPECT_FALSE(flag().withheld);                            // the compared step cannot be read
    epoch();
    EXPECT_TRUE(flag().withheld);
    EXPECT_EQ(witness.summary(),
              "9 flag(s): 1 reset, another phase stepped; 2 reset, nothing could tell (loss-of-lock bit on L5Q 1, no epoch "
              "before 1); 1 reset, the compared step moved; 1 reset, the compared step not read (loss-of-lock bit on L5Q "
              "1); 4 reset(s) withheld (held 1, pivot 1, reset by another test at the epoch 1); of these one epoch later 2 "
              "quiet, 0 reset late, 1 not read (loss-of-lock bit on L5Q 1), 1 not reached");
    EXPECT_FALSE(witness.neverRead());
}

TEST_F(GfJumpWitnessTest, NothingEverReadIsToldOnlyIfItCouldHaveBeen) {
    EXPECT_FALSE(witness.neverRead());
    phase.erase("L5Q");
    epoch();
    EXPECT_EQ(unread(), "no epoch before");
    EXPECT_FALSE(witness.neverRead());                        // the satellite has no L5
    phase["L5Q"] = 86738484.312;
    epoch();
    EXPECT_EQ(unread(), "L5 not at both epochs");
    EXPECT_TRUE(witness.neverRead());
    epoch();
    EXPECT_EQ(unread(), "");
    EXPECT_FALSE(witness.neverRead());                        // the flagged step was read, the compared one not
    EXPECT_EQ(witness.counters().compared_unread.at("L5 not at both epochs"), 1);
}

// ---- The key ----------------------------------------------------------------------------------------------------------

/// The slip keys as loaded.
CycleSlipConfig loaded(const std::string& cycle_slip) {
    const auto path = gnss_test::tempDir() / "gf_jump_witness.json";
    {
        std::ofstream out(path);
        out << R"({"processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]}, "estimation": {"cycle_slip": )"
            << cycle_slip << "}}";
    }
    LogManager log;
    GnssConfig config;
    EXPECT_TRUE(config.loadFromJson(path, log));
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return config.getCycleSlipConfig();
}

TEST(GfJumpWitnessConfigTest, TheDefaultIsOff) {
    EXPECT_FALSE(CycleSlipConfig{}.gf_jump_witness);
    EXPECT_FALSE(GfJumpWitness::armed(loaded(R"({"gf_jump_m": 8})")));
    EXPECT_TRUE(GfJumpWitness::armed(loaded(R"({"gf_jump_m": 8, "gf_jump_witness": true})")));
}

TEST(GfJumpWitnessConfigTest, WithoutTheTestItWarns) {
    EXPECT_FALSE(loaded(R"({"gf_jump_witness": true})").gf_jump_witness);   // the loader warns and turns it off
}

} // namespace
} // namespace GnssProcessor
