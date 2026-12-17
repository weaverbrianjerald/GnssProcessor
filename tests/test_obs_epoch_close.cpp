/**
 * @file test_obs_epoch_close.cpp
 * @brief When the live user closes a receiver's epoch (realtime/ObsEpochAssembly.hpp): on the end-of-epoch block, on
 *        the block kind that ends every epoch, or at the time-out when a block is lost.  On a fake clock: no case
 *        sleeps.
 *
 * The receiver of the cases: Meas3Ranges (4109) every second, MeasEpoch (4027) every fifth second before the
 * Meas3Ranges of the same second, as in COVL's SBF file of 2026 day 316; the fake clock is the data time.
 */
#include <gtest/gtest.h>

#include "math/TimeUtils.hpp"
#include "realtime/ObsEpochAssembly.hpp"
#include "realtime/PacedFrames.hpp"

#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr int kMeasEpoch = 4027;
constexpr int kMeas3Ranges = 4109;

GnssTime secondOf(int s) { return GnssTime{ 2444, 345600.0 + s }; }

/// One block of one satellite with one observable.
std::vector<RinexObservation> blockOf(int s, const std::string& sat, const std::string& code) {
    RinexObservation o;
    o.satellite = sat;
    o.system = sat[0] == 'E' ? System::Galileo : System::GPS;
    o.time = secondOf(s);
    o.measurements[code] = 1.0e7 + s;
    return { o };
}

}  // namespace

// Two blocks at every fifth second: Meas3Ranges ends every epoch and is never followed, so once three epochs have
// taught it the epoch closes on it, at its own second; MeasEpoch, followed at every fifth second, never closes one.
TEST(ObsEpochClose, AnEpochClosesOnTheBlockThatEndsEveryEpoch) {
    ObsEpochAssembly a;
    a.timeout_s = kObsEpochCloseTimeoutS;
    std::vector<double> closed_at;   // the second at which each epoch was handed on
    std::vector<ObsEpoch> epochs;
    for (int s = 0; s <= 12; ++s) {
        if (s % 5 == 0)
            for (ObsEpoch& e : obsEpochAdd(a, blockOf(s, "G01", "C1C"), kMeasEpoch, s)) {
                closed_at.push_back(s);
                epochs.push_back(std::move(e));
            }
        for (ObsEpoch& e : obsEpochAdd(a, blockOf(s, "G01", "L1C"), kMeas3Ranges, s)) {
            closed_at.push_back(s);
            epochs.push_back(std::move(e));
        }
        if (s >= 3) EXPECT_FALSE(obsEpochDue(a, s + 0.9).has_value()) << "second " << s;   // nothing left open
    }
    // Seconds 0, 1 and 2 are completed by the next second's block (the lesson); from second 3 on, each at its own.
    ASSERT_EQ(epochs.size(), 13u);
    for (int s = 0; s <= 12; ++s) {
        EXPECT_DOUBLE_EQ(epochs[s].time.tow, secondOf(s).tow);
        EXPECT_DOUBLE_EQ(closed_at[s], s <= 2 ? s + 1 : s) << "second " << s;
    }
    // The fifth and tenth seconds hold both blocks' observables.
    ASSERT_EQ(epochs[5].obs.size(), 1u);
    EXPECT_EQ(epochs[5].obs[0].measurements.count("C1C"), 1u);
    EXPECT_EQ(epochs[5].obs[0].measurements.count("L1C"), 1u);
    EXPECT_EQ(epochs[10].obs[0].measurements.size(), 2u);
    EXPECT_TRUE(obsBlockKindEndsEpochs(a, kMeas3Ranges));
    EXPECT_FALSE(obsBlockKindEndsEpochs(a, kMeasEpoch));
    EXPECT_EQ(a.closed_by_next, 3);
    EXPECT_EQ(a.closed_by_last_kind, 10);
    EXPECT_EQ(a.closed_by_timeout, 0);
    EXPECT_FALSE(a.open);
    EXPECT_FALSE(obsEpochFlush(a).has_value());
    EXPECT_NE(obsEpochClosingLine(a).find("no end-of-epoch block (SBF EndOfMeas, 5922)"), std::string::npos);
}

// A missing second block: the fifth second's Meas3Ranges is lost.  On a timed input the epoch closes at the time-out
// with MeasEpoch's observables, a few tenths late, and the next second closes at its own; on an unpaced file (no
// time-out) the next second's block completes it.  Either way no epoch waits for a block that never comes.
TEST(ObsEpochClose, ALostLastBlockCostsOneLateEpochNotAStuckOne) {
    for (const bool timed : { true, false }) {
        ObsEpochAssembly a;
        a.timeout_s = timed ? kObsEpochCloseTimeoutS : 0.0;
        for (int s = 0; s <= 4; ++s) {
            if (s == 0) (void)obsEpochAdd(a, blockOf(s, "G01", "C1C"), kMeasEpoch, s);
            (void)obsEpochAdd(a, blockOf(s, "G01", "L1C"), kMeas3Ranges, s);
        }
        ASSERT_TRUE(obsBlockKindEndsEpochs(a, kMeas3Ranges));
        ASSERT_FALSE(a.open);
        EXPECT_TRUE(obsEpochAdd(a, blockOf(5, "G01", "C1C"), kMeasEpoch, 5.0).empty());   // its Meas3Ranges is lost
        EXPECT_FALSE(obsEpochDue(a, 5.2).has_value());                                     // not yet
        if (timed) {
            const auto late = obsEpochDue(a, 5.4);   // past the time-out
            ASSERT_TRUE(late.has_value());
            EXPECT_DOUBLE_EQ(late->time.tow, secondOf(5).tow);
            EXPECT_EQ(late->obs[0].measurements.count("C1C"), 1u);
            EXPECT_EQ(late->obs[0].measurements.count("L1C"), 0u);
            const auto next = obsEpochAdd(a, blockOf(6, "G01", "L1C"), kMeas3Ranges, 6.0);
            ASSERT_EQ(next.size(), 1u);
            EXPECT_DOUBLE_EQ(next[0].time.tow, secondOf(6).tow);
            EXPECT_EQ(a.closed_by_timeout, 1);
        } else {
            EXPECT_FALSE(obsEpochDue(a, 1.0e6).has_value());   // no time-out on an unpaced file
            const auto both = obsEpochAdd(a, blockOf(6, "G01", "L1C"), kMeas3Ranges, 6.0);
            ASSERT_EQ(both.size(), 2u);   // the fifth second completed by the sixth, the sixth closed at once
            EXPECT_DOUBLE_EQ(both[0].time.tow, secondOf(5).tow);
            EXPECT_DOUBLE_EQ(both[1].time.tow, secondOf(6).tow);
            EXPECT_EQ(a.closed_by_timeout, 0);
        }
        // MeasEpoch ended the fifth second; it was followed at second 0, so it still closes nothing.
        EXPECT_FALSE(obsBlockKindEndsEpochs(a, kMeasEpoch));
        EXPECT_TRUE(obsBlockKindEndsEpochs(a, kMeas3Ranges));
        EXPECT_FALSE(a.open);
    }
}

// A receiver that sends the end-of-epoch block: it closes the epoch of its time from the first epoch on, with nothing
// to learn, and from then on no block kind closes an epoch on its own.  An end block of another time closes nothing.
TEST(ObsEpochClose, TheEndOfEpochBlockClosesTheEpochWhenTheReceiverSendsIt) {
    // The block number is the ID less its revision bits (EndOfMeas, revision 1).
    std::vector<uint8_t> raw(16, 0);
    raw[0] = 0x24;
    raw[1] = 0x40;
    const int id = kSbfEndOfMeas | (1 << 13);
    raw[4] = static_cast<uint8_t>(id & 0xFF);
    raw[5] = static_cast<uint8_t>(id >> 8);
    EXPECT_EQ(sbfBlockNumber(raw), kSbfEndOfMeas);
    EXPECT_EQ(sbfBlockNumber(std::vector<uint8_t>(raw.begin(), raw.begin() + 6)), 0);   // shorter than its header
    raw[0] = 0x00;
    EXPECT_EQ(sbfBlockNumber(raw), 0);   // no sync bytes

    ObsEpochAssembly a;
    a.timeout_s = kObsEpochCloseTimeoutS;
    const double t0 = TimeUtils::continuousGpsSeconds(secondOf(0));
    EXPECT_TRUE(obsEpochAdd(a, blockOf(0, "G01", "C1C"), kMeasEpoch, 0.0).empty());
    EXPECT_TRUE(obsEpochAdd(a, blockOf(0, "E11", "L1C"), kMeas3Ranges, 0.0).empty());
    EXPECT_FALSE(obsEpochEndBlock(a, t0 + 1.0).has_value());   // another time
    const auto first = obsEpochEndBlock(a, t0);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->obs.size(), 2u);
    for (int s = 1; s <= 6; ++s) {
        EXPECT_TRUE(obsEpochAdd(a, blockOf(s, "G01", "L1C"), kMeas3Ranges, s).empty()) << "second " << s;
        const auto e = obsEpochEndBlock(a, t0 + s);
        ASSERT_TRUE(e.has_value()) << "second " << s;
        EXPECT_DOUBLE_EQ(e->time.tow, secondOf(s).tow);
    }
    EXPECT_FALSE(obsBlockKindEndsEpochs(a, kMeas3Ranges));   // the end block decides
    EXPECT_EQ(a.closed_by_end_block, 7);
    EXPECT_EQ(a.closed_by_next + a.closed_by_last_kind + a.closed_by_timeout, 0);
    EXPECT_EQ(obsEpochClosingLine(a).find("no end-of-epoch block"), std::string::npos);
}

// A block of an epoch already closed (the receiver's set changed): dropped and counted, and the kind that closed the
// epoch no longer closes one; a block older than that is late.
TEST(ObsEpochClose, ABlockAfterItsEpochClosedIsDroppedAndItsKindNoLongerClosesOne) {
    ObsEpochAssembly a;
    for (int s = 1; s <= 4; ++s) (void)obsEpochAdd(a, blockOf(s, "G01", "L1C"), kMeas3Ranges, s);
    ASSERT_TRUE(obsBlockKindEndsEpochs(a, kMeas3Ranges));
    ASSERT_EQ(obsEpochAdd(a, blockOf(5, "G01", "L1C"), kMeas3Ranges, 5.0).size(), 1u);   // closed at once
    EXPECT_TRUE(obsEpochAdd(a, blockOf(5, "G02", "C1C"), kMeasEpoch, 5.0).empty());     // after its epoch closed
    EXPECT_EQ(a.after_close, 1);
    EXPECT_FALSE(obsBlockKindEndsEpochs(a, kMeas3Ranges));
    EXPECT_TRUE(obsEpochAdd(a, blockOf(4, "G02", "C1C"), kMeasEpoch, 5.0).empty());     // older
    EXPECT_EQ(a.late_blocks, 1);
    EXPECT_TRUE(obsEpochAdd(a, blockOf(6, "G01", "L1C"), kMeas3Ranges, 6.0).empty());   // open, waits for the next
    const auto next = obsEpochAdd(a, blockOf(7, "G01", "L1C"), kMeas3Ranges, 7.0);
    ASSERT_EQ(next.size(), 1u);
    EXPECT_DOUBLE_EQ(next[0].time.tow, secondOf(6).tow);
}
