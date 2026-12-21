/**
 * @file test_network_station_verdict_week_roll.cpp
 * @brief The station verdict's clocks across the week's roll (network/qc/StationVerdict.hpp,
 *        network/qc/StationReturn.hpp): every clock in continuous GPS seconds.
 *
 * Covered, each with its times placed across second 604,800 of a week (the roll from Saturday to Sunday):
 *   - a suspect station named before the roll is cleared by the quiet time after it, and a chronic
 *     episode across the roll is reported at its length;
 *   - a station first swept in the week's last minutes is read after its guard, past the roll;
 *   - a station out in the week's last hours reaches its settle limit after the roll;
 *   - a planted return time under the out time is in the next week: not due at once, due at it;
 *   - the RETURNED report line's words for an offset under the floors, an up-only offset and an
 *     offset beyond a floor but within its stated sigmas.
 */

#include <gtest/gtest.h>

#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"

#include <Eigen/Dense>

using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using R = StationVerdictRule;

constexpr double kWeekS = 604800.0;
constexpr double kRoll = 2444.0 * kWeekS;   // second 0 of GPS week 2444, in continuous GPS seconds

/// A naming of RAIM's attribution at @p now_s with @p prominence, no sweep.
StationVerdictInput naming(double now_s, double prominence) {
    StationVerdictInput in;
    in.now_s = now_s;
    in.prominence = prominence;
    return in;
}

/// A calibrated congruence sweep at @p now_s with @p t.
StationVerdictInput sweep(double now_s, double t) {
    StationVerdictInput in;
    in.now_s = now_s;
    in.swept = true;
    in.calibrated = true;
    in.t = t;
    return in;
}

}  // namespace

TEST(StationVerdictWeekRoll, ASuspectNamedBeforeTheRollIsClearedByTheQuietAfterIt) {
    net::StationVerdictRecord r;
    r.first_swept_s = kRoll - 86400.0;   // past its guard
    r.calibrated = true;
    // Named 10 minutes before the roll, then quiet: cleared once the quiet time has passed, after the roll.
    ASSERT_TRUE(stationVerdictStep(r, naming(kRoll - 600.0, 57.0)).suspect);
    for (double t = kRoll - 570.0; t < kRoll - 600.0 + R::kClearQuietS; t += 30.0) {
        EXPECT_FALSE(stationVerdictStep(r, sweep(t, 0.5)).cleared) << t - kRoll;
        EXPECT_EQ(r.state, S::Suspect) << t - kRoll;
    }
    EXPECT_TRUE(stationVerdictStep(r, sweep(kRoll - 600.0 + R::kClearQuietS, 0.5)).cleared);
    EXPECT_EQ(r.state, S::In);
}

TEST(StationVerdictWeekRoll, AChronicEpisodeAcrossTheRollIsReportedAtItsLength) {
    net::StationVerdictRecord r;
    r.first_swept_s = kRoll - 86400.0;
    r.calibrated = true;
    ASSERT_TRUE(stationVerdictStep(r, naming(kRoll - 1800.0, 57.0)).suspect);
    // Named every 10 minutes (inside the quiet time) through the roll: one episode.
    for (double t = kRoll - 1200.0; t <= kRoll - 1800.0 + R::kChronicS; t += 600.0)
        EXPECT_FALSE(stationVerdictStep(r, naming(t, 57.0)).chronic) << t - kRoll;   // up to its length: not over
    EXPECT_TRUE(stationVerdictStep(r, naming(kRoll - 1800.0 + R::kChronicS + 30.0, 57.0)).chronic);
    EXPECT_EQ(r.suspect_since_s, kRoll - 1800.0);
}

TEST(StationVerdictWeekRoll, AStationFirstSweptBeforeTheRollIsReadAfterItsGuard) {
    net::StationVerdictRecord r;
    // First swept 5 minutes before the roll: its guard ends 5 minutes after it.
    EXPECT_FALSE(stationVerdictStep(r, sweep(kRoll - 300.0, 0.5)).guarded);
    EXPECT_EQ(r.first_swept_s, kRoll - 300.0);
    EXPECT_TRUE(stationVerdictStep(r, naming(kRoll + 270.0, 57.0)).guarded);
    const StationVerdictEdges e = stationVerdictStep(r, naming(kRoll + 300.0, 57.0));
    EXPECT_FALSE(e.guarded);
    EXPECT_TRUE(e.suspect);
    EXPECT_EQ(r.state, S::Suspect);
}

TEST(StationVerdictWeekRoll, AStationOutBeforeTheRollReachesItsSettleLimitAfterIt) {
    net::StationVerdictRecord r;
    r.state = S::Out;
    r.out_s = kRoll - 3600.0;   // out an hour before the roll
    EXPECT_FALSE(stationUserSettleLimitReached(r, kRoll - 3600.0 + StationUserRule::kSettleLimitS - 30.0));
    EXPECT_TRUE(stationUserSettleLimitReached(r, kRoll - 3600.0 + StationUserRule::kSettleLimitS));
    // No out edge: no limit.
    net::StationVerdictRecord none;
    EXPECT_FALSE(stationUserSettleLimitReached(none, kRoll + 1.0e6));
}

TEST(StationVerdictWeekRoll, APlantedReturnUnderTheOutTimeIsInTheNextWeek) {
    // Out at 604,200 s of the week, back at 600 s: 1,200 s later, across the roll.
    const double out_s = kRoll - 600.0;
    EXPECT_DOUBLE_EQ(stationVerdictPlantedBackS(out_s, 600.0), kRoll + 600.0);
    // A return time later in the same week stays in it.
    EXPECT_DOUBLE_EQ(stationVerdictPlantedBackS(out_s, 604500.0), kRoll - 300.0);
    EXPECT_DOUBLE_EQ(stationVerdictPlantedBackS(out_s, -1.0), -1.0);
    net::StationVerdictRecord r;
    StationVerdictInput in;
    in.now_s = out_s;
    in.planted = true;
    in.planted_back_s = stationVerdictPlantedBackS(out_s, 600.0);
    ASSERT_TRUE(stationVerdictStep(r, in).out);
    EXPECT_EQ(r.planted_back_s, kRoll + 600.0);
    // Not due at the next epochs, before or after the roll; due at its time.
    EXPECT_FALSE(stationPlantedBackDue(r, out_s + 30.0));
    EXPECT_FALSE(stationPlantedBackDue(r, kRoll + 30.0));
    EXPECT_FALSE(stationPlantedBackDue(r, kRoll + 570.0));
    EXPECT_TRUE(stationPlantedBackDue(r, kRoll + 600.0));
    // A plant without a return time is never due.
    r.planted_back_s = -1.0;
    EXPECT_FALSE(stationPlantedBackDue(r, kRoll + 1.0e6));
}

TEST(StationVerdictWeekRoll, TheVerdictsTimesPrintAsTimesOfWeek) {
    EXPECT_DOUBLE_EQ(stationVerdictTowOf(kRoll - 600.0), 604200.0);
    EXPECT_DOUBLE_EQ(stationVerdictTowOf(kRoll + 600.0), 600.0);
    EXPECT_DOUBLE_EQ(stationVerdictTowOf(-1.0), -1.0);
}

TEST(StationReturnedLine, ItNamesTheOffsetItReturnedAt) {
    const Eigen::Vector3d sig(0.002, 0.002, 0.008);
    EXPECT_EQ(stationReturnedOffsetText(Eigen::Vector3d(0.005, 0.0, 0.010), sig), "under the floors");
    EXPECT_EQ(stationReturnedOffsetText(Eigen::Vector3d(0.005, 0.0, 0.060), sig),
              "an up-only offset beyond the vertical floor, not adopted");
    // Beyond the horizontal floor but within its stated sigmas: not adopted, not up-only.
    EXPECT_EQ(stationReturnedOffsetText(Eigen::Vector3d(0.025, 0.0, 0.0), Eigen::Vector3d(0.02, 0.02, 0.02)),
              "beyond a floor but within its stated sigmas, not adopted");
}
