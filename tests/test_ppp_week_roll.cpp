/**
 * @file test_ppp_week_roll.cpp
 * @brief The PPP pipeline across a GPS week's roll (Saturday to Sunday): the input-rate decimation, the time step of
 *        the predict and the smoother's transition, at second 604,770 of one week and second 0 of the next.
 *
 * The epoch stages take their time rules from app/PppEpochClock.hpp; these cases hold the rules at the roll and
 * inside a week.  Before the rules took the week, the time-of-week difference at the roll was about -604,770 s: the
 * decimation skipped every later epoch and the run ended without a message.
 *
 * Suite @c PppWeekRoll is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "app/PppEpochClock.hpp"
#include "math/TimeUtils.hpp"

#include <vector>

using namespace GnssProcessor;

namespace {

constexpr int kWeek = 2419;   // 2026-05-17 to 2026-05-23; its roll is day 143 (Saturday) to day 144 (Sunday) of 2026

/// 30 s epochs from second 604,710 of week kWeek to second 90 of the next week.
std::vector<GnssTime> epochsAcrossTheRoll() {
    return { {kWeek, 604710.0}, {kWeek, 604740.0}, {kWeek, 604770.0},
             {kWeek + 1, 0.0}, {kWeek + 1, 30.0}, {kWeek + 1, 60.0}, {kWeek + 1, 90.0} };
}

/// The epochs Application::skipDecimatedEpoch_ keeps at @p rate_s: the first epoch anchors the schedule, and an epoch
/// that is kept becomes the last processed one (Application::stepEpochClock_).
std::vector<GnssTime> keptAtRate(const std::vector<GnssTime>& epochs, double rate_s) {
    std::vector<GnssTime> kept;
    GnssTime last{0, 0.0};
    bool first = true;
    for (const GnssTime& t : epochs) {
        if (!first && pppDecimationSkips(t, last, rate_s)) continue;
        kept.push_back(t);
        last = t;
        first = false;
    }
    return kept;
}

} // namespace

TEST(PppWeekRoll, TheStepAcrossTheRollIsThirtySeconds) {
    EXPECT_EQ(pppEpochStepS({kWeek + 1, 0.0}, {kWeek, 604770.0}), 30.0);
    EXPECT_EQ(pppEpochStepS({kWeek + 1, 30.0}, {kWeek, 604770.0}), 60.0);
    EXPECT_EQ(pppEpochStepS({kWeek, 604770.0}, {kWeek + 1, 0.0}), -30.0);
}

TEST(PppWeekRoll, InsideAWeekTheStepIsTheTimeOfWeekDifferenceToTheBit) {
    // Epochs on fractions of a second keep their exact difference (no rounding through continuous seconds).
    const GnssTime a{kWeek, 345600.9999999};
    const GnssTime b{kWeek, 345630.9999999};
    EXPECT_EQ(pppEpochStepS(b, a), b.tow - a.tow);
    const GnssTime c{kWeek, 172800.0};
    const GnssTime d{kWeek, 172830.0};
    EXPECT_EQ(pppEpochStepS(d, c), 30.0);
    EXPECT_EQ(pppEpochStepS(c, d), -30.0);
}

TEST(PppWeekRoll, TheDecimationKeepsItsCadenceAcrossTheRoll) {
    // 30 s epochs at a 60 s processing rate: every second epoch, on both sides of the roll.
    const std::vector<GnssTime> kept = keptAtRate(epochsAcrossTheRoll(), 60.0);
    ASSERT_EQ(kept.size(), 4u);
    EXPECT_EQ(kept[0].week, kWeek);     EXPECT_EQ(kept[0].tow, 604710.0);
    EXPECT_EQ(kept[1].week, kWeek);     EXPECT_EQ(kept[1].tow, 604770.0);
    EXPECT_EQ(kept[2].week, kWeek + 1); EXPECT_EQ(kept[2].tow, 30.0);
    EXPECT_EQ(kept[3].week, kWeek + 1); EXPECT_EQ(kept[3].tow, 90.0);
}

TEST(PppWeekRoll, AtTheDataRateTheDecimationKeepsEveryEpoch) {
    const std::vector<GnssTime> epochs = epochsAcrossTheRoll();
    EXPECT_EQ(keptAtRate(epochs, 30.0).size(), epochs.size());
}

TEST(PppWeekRoll, TheFirstEpochAfterTheRollIsNotSkippedForAWeek) {
    // At the rate's spacing the first epoch of the new week is kept, where the time-of-week difference (-604,740 s)
    // would have skipped it and every later epoch.
    EXPECT_FALSE(pppDecimationSkips({kWeek + 1, 30.0}, {kWeek, 604770.0}, 60.0));
    EXPECT_TRUE(pppDecimationSkips({kWeek + 1, 0.0}, {kWeek, 604770.0}, 60.0));
    EXPECT_FALSE(pppDecimationSkips({kWeek + 1, 0.0}, {kWeek, 604740.0}, 60.0));
}
