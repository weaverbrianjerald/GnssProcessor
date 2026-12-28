/**
 * @file test_third_signal_after_gap.cpp
 * @brief A satellite that comes back whole after a gap has its third signal answered with its pair.
 *
 * The row-level gap response frees the arcs of a satellite whose return is shifted, flagged or unmeasured.  It named the
 * two bands of the satellite's pair alone, and the per-signal response leaves such a satellite to it, so the arc of a
 * third signal (GPS L5, Galileo E5b) kept its old level across the break: at CUSV00THA G23 on 2026 day 144, 07:31, after
 * a break of 12 m, the wide lane of L1 and L2 stood six cycles off and crept back over two hours, and the pair was held
 * on a wrong integer for 90 minutes.
 *
 * The cases: the third signal is freed with the pair, whether it was lost before the pair, with it or after it; one that
 * is still missing keeps its level, and so does the L2 of a satellite that returns on L1 alone; a clean return frees
 * nothing; another channel of a band of the pair is not taken for a further band; a network of two bands answers as
 * before; no arc is named without the list of the signals that are back; the same for Galileo.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "math/TimeUtils.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/Entities.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kNow  = 113460.0;       // the epoch of the return (s)
constexpr double kSeen = kNow - 60.0;    // the last epoch before the gap (s)

/// One station and one satellite whose signals are carried from before the gap.
struct WholeReturn {
    GnssConfig                            config;
    std::vector<NetStation>               stations;
    std::vector<bool>                     present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    RawSlipEpoch                          raw;
    SlipQcParams                          params;
    SlipQcCounters                        counters;
    RelevelEpochState                     relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    net::ArcTable                         carry;
    ArcReentryOutcomeMap                  outcome;
    SyncedEpoch                           se;
    std::string                           sat;
    NetworkRunTraces                      traces{gnss_test::tempDir() / "gnss_third_signal_after_gap_unused"};
    std::shared_ptr<spdlog::logger>       log{std::make_shared<spdlog::logger>(
        "test_third_signal_after_gap", std::make_shared<spdlog::sinks::null_sink_mt>())};

    WholeReturn(std::string satellite, const std::vector<std::pair<std::string, double>>& carried)
        : sat(std::move(satellite)) {
        stations.resize(1);
        stations[0].name   = "CUSV00THA";
        stations[0].params = startStationParams(config, Eigen::Vector3d::Zero());
        for (const auto& [sig, seen_s] : carried) {
            net::putArcIn(carry, std::make_tuple(0, sat, sig), &net::ArcState::amb) = LocalCarry{1.0, 0.02, seen_s};
        }
        se.time = GnssTime{2420, kNow};
        raw.reset(1);
        params.gap_reentry = params.gap_reentry_per_signal = true;
    }

    /// The satellite returns with the signals @p back; @p shifted: the pair's level moved across the gap.
    void returns(const std::string& sig1, const std::string& sig2, bool shifted, const std::vector<std::string>& back) {
        RawSlipObs row;
        row.satellite = sat;
        row.sig1      = sig1;
        row.sig2      = sig2;
        for (const std::string& s : back) {
            RawSigObs o;
            o.sig = s;
            row.sigs.push_back(o);
        }
        raw.rows[0].push_back(row);
        GapResumption g;
        g.station    = 0;
        g.satellite  = sat;
        g.sig1       = sig1;
        g.sig2       = sig2;
        g.gap_epochs = 1;
        g.measurable = true;
        g.shifted    = shifted;
        g.d_gf       = shifted ? -12.2395 : 0.001;
        raw.resumptions.push_back(g);
        networkSlipDrainGapReentry(stations, present, 0, 1, false, true, carry_slipped_ambs, raw, params, carry, kNow,
                                   900.0, counters, se, traces, log, &relevel, &pends, nullptr, &outcome, nullptr);
    }

    bool freed(const std::string& sig) const { return relevel.free_ambs.count({0, sat + "_" + sig}) != 0; }
};

TEST(ThirdSignalAfterGap, ItIsFreedWithThePairItBrokeWith) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L5Q", kSeen}});
    r.returns("L1C", "L2W", /*shifted=*/true, {"L1C", "L2W", "L5Q"});
    for (const char* sig : {"L1C", "L2W", "L5Q"}) EXPECT_TRUE(r.freed(sig)) << sig;
    EXPECT_EQ(r.counters.gap_reentry_further_band, 1);
}

TEST(ThirdSignalAfterGap, ItIsFreedWhereItWasGoneLongerThanThePair) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L5Q", kSeen - 120.0}});
    r.returns("L1C", "L2W", true, {"L1C", "L2W", "L5Q"});
    EXPECT_TRUE(r.freed("L5Q"));
}

// WARK00NZL G25, 2026 day 144, 21:13:00: L1 and L2 were lost first, L5 an epoch later, and then the satellite was gone.
TEST(ThirdSignalAfterGap, ItIsFreedWhereItWasLostAfterThePair) {
    WholeReturn r("G25", {{"L1C", kSeen - 60.0}, {"L2W", kSeen - 60.0}, {"L5Q", kSeen}});
    r.returns("L1C", "L2W", true, {"L1C", "L2W", "L5Q"});
    for (const char* sig : {"L1C", "L2W", "L5Q"}) EXPECT_TRUE(r.freed(sig)) << sig;
    EXPECT_EQ(r.counters.gap_reentry_further_band, 1);
}

TEST(ThirdSignalAfterGap, OneThatIsStillMissingIsLeftToItsOwnReturn) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L5Q", kSeen}});
    r.returns("L1C", "L2W", true, {"L1C", "L2W"});
    EXPECT_TRUE(r.freed("L2W"));
    EXPECT_FALSE(r.freed("L5Q"));
}

TEST(ThirdSignalAfterGap, TheMissingL2OfAReturnOnL1AloneIsNoFurtherBand) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}});
    r.returns("L1C", "", true, {"L1C"});
    EXPECT_TRUE(r.freed("L1C"));
    EXPECT_FALSE(r.freed("L2W"));
    EXPECT_EQ(r.counters.gap_reentry_further_band, 0);
}

TEST(ThirdSignalAfterGap, WithoutTheListOfSignalsNoFurtherBandIsNamed) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L5Q", kSeen}});
    r.returns("L1C", "L2W", true, {});
    EXPECT_TRUE(r.freed("L1C"));
    EXPECT_FALSE(r.freed("L5Q"));
}

TEST(ThirdSignalAfterGap, ACleanReturnFreesNothing) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L5Q", kSeen}});
    r.returns("L1C", "L2W", /*shifted=*/false, {"L1C", "L2W", "L5Q"});
    for (const char* sig : {"L1C", "L2W", "L5Q"}) EXPECT_FALSE(r.freed(sig)) << sig;
}

TEST(ThirdSignalAfterGap, AnotherChannelOfThePairsBandIsNoFurtherBand) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}, {"L2L", kSeen}});
    r.returns("L1C", "L2W", true, {"L1C", "L2W", "L2L"});
    EXPECT_FALSE(r.freed("L2L"));
    EXPECT_EQ(r.counters.gap_reentry_further_band, 0);
}

TEST(ThirdSignalAfterGap, ANetworkOfTwoBandsAnswersAsBefore) {
    WholeReturn r("G23", {{"L1C", kSeen}, {"L2W", kSeen}});
    r.returns("L1C", "L2W", true, {"L1C", "L2W", "L5Q"});   // L5 is tracked and not carried
    EXPECT_TRUE(r.freed("L1C"));
    EXPECT_TRUE(r.freed("L2W"));
    EXPECT_EQ(r.relevel.free_ambs.size(), 2u);
    EXPECT_EQ(r.counters.gap_reentry_further_band, 0);
}

TEST(ThirdSignalAfterGap, GalileoE5bIsFreedWithE1AndE5a) {
    WholeReturn r("E10", {{"L1C", kSeen}, {"L5Q", kSeen}, {"L7Q", kSeen}});
    r.returns("L1C", "L5Q", true, {"L1C", "L5Q", "L7Q"});
    for (const char* sig : {"L1C", "L5Q", "L7Q"}) EXPECT_TRUE(r.freed(sig)) << sig;
    EXPECT_EQ(r.counters.gap_reentry_further_band, 1);
}

}  // namespace
