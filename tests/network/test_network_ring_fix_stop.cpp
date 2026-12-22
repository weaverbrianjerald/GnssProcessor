/**
 * @file test_network_ring_fix_stop.cpp
 * @brief The held integers across a stop of the whole network (network.ring_fix.network_stop_s,
 *        network/ar/RingFixStop.hpp).
 *
 * RingFixStopLength: the length above the key is a stop, from the stage's own clock (an epoch skipped before the stage
 * does not hide it) or, on its first epoch, from the step since the last processed epoch.
 * RingFixNetworkStop: at the first epoch back a held link is released by the resume response (class unmeasured) before
 * the hold table is built, present in the epoch or not; the held cascade link goes with it; the last tree targets are
 * forgotten; an ordinary step, a missed epoch below the key and the key off leave everything; "revalidate" suspends.
 */
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/ar/RingFixStop.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)
constexpr double kL5 = 0.25482804879085386;   // GPS L5 (m)
constexpr double kTow = 259200.0;             // the epoch before the stop
const RingFixLinkId kLink{0, "G05", "L1C", "L2W"};
const RingFixLinkId kThird{0, "G05", "L2W", "L5Q"};

/// One station with a held pair link, a held cascade link on it, both bands' carried entries and one tree target; the
/// stage's clock stands at kTow.
struct StopRun {
    TestSupport::LoadedConfig        loaded;
    fs::path                         trace_dir;
    std::unique_ptr<NetworkTestRun>  fx;
    double                           t0_s{0.0};

    StopRun(const std::string& tag, double stop_s, RingFixResumeResponse response = RingFixResumeResponse::Release)
        : loaded(TestSupport::loadNetworkConfigCapturing("rfstop_" + tag, "    \"trace_events\": true,\n")) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const auto log =
            std::make_shared<spdlog::logger>("rfstop_" + tag, std::make_shared<spdlog::sinks::null_sink_mt>());
        trace_dir = gnss_test::tempDir() / ("rfstop_" + tag);
        fs::create_directories(trace_dir);
        fx = std::make_unique<NetworkTestRun>(loaded.config, log, trace_dir);
        fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                             /*sh_model=*/nullptr, /*cl_trace_armed=*/false, log);
        fx->setup().stations.resize(1);
        fx->setup().stations[0].name = "AAAA00SIM";
        t0_s = TimeUtils::continuousGpsSeconds(GnssTime{2313, kTow});
        fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().network_stop_s = stop_s;
        rf().resume_response = response;
        rf().stop.last_epoch_s = t0_s;
        RingFixLink& L = rf().links[kLink];
        L.lambda1 = kL1;
        L.lambda2 = kL2;
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
        L.ring = 2;
        L.decided_s = t0_s - 3000.0;
        L.stamp1 = L.stamp2 = t0_s - 3000.0;
        RingFixCascade c;
        c.name = "G:L5Q";
        c.letter = 'G';
        c.ck = "G";
        c.s1 = "L1C";
        c.s2 = "L2W";
        c.ref = "L2W";
        c.s3 = "L5Q";
        rf().cascades.push_back(c);
        RingFixCascadeLink& K = rf().cascade_links[kThird];
        K.held = true;
        K.n3 = 6;
        K.n_ref = 7;
        K.lambda3 = kL5;
        K.decided_s = t0_s - 2000.0;
        K.stamp3 = t0_s - 2000.0;
        rf().prev_targets[{0, "G07", "L1C"}] = 3.0;
        rf().prev_targets[{0, "G07", "L2W"}] = 2.0;
        for (const char* sig : {"L1C", "L2W"}) {
            LocalCarry lc;
            lc.value_abs = 1.0;
            lc.var = lc.var_first = lc.var_birth = 1.0;
            lc.last_seen_s = t0_s;
            lc.relevel_s = t0_s - 3000.0;
            net::put(fx->ctx().entities.arcs,
                     ArcId{StationId{0}, *SatId::parse("G05"), *SignalId::fromObsCode(System::GPS, sig)},
                     &net::ArcState::amb) = lc;
        }
    }
    ~StopRun() {
        fx->traces().closeAll();
        std::error_code ec;
        fs::remove_all(trace_dir, ec);
    }

    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    /// The stage at @p later_s after kTow, with @p dt_s since the last processed epoch.
    void at(double later_s, double dt_s) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{2313, kTow + later_s});
        e.clock = EpochClock{dt_s, TimeUtils::continuousGpsSeconds(e.se.time), true};
        networkRingFixNetworkStop(fx->run(), e);
        networkRingFixHoldTable(fx->run());
    }
    /// The rows of the event trace whose text holds every one of @p parts.
    int events(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(trace_dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            if (line.find("RINGFIX") == std::string::npos) continue;
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }
};

}  // namespace

// ---- The length of a stop ----

TEST(RingFixStopLength, OnlyATimeAboveTheKeyIsAStop) {
    RingFixStopState s;
    s.last_epoch_s = 1000.0;
    EXPECT_FALSE(ringFixStopLength(0.0, s, 5000.0, 4000.0).has_value());   // the key off
    EXPECT_FALSE(ringFixStopLength(300.0, s, 1030.0, 30.0).has_value());
    EXPECT_FALSE(ringFixStopLength(300.0, s, 1300.0, 300.0).has_value());  // the key itself is no stop
    ASSERT_TRUE(ringFixStopLength(300.0, s, 1330.0, 330.0).has_value());
    EXPECT_DOUBLE_EQ(*ringFixStopLength(300.0, s, 1330.0, 330.0), 330.0);
}

TEST(RingFixStopLength, TheStagesOwnClockSeesAStopASkippedEpochWouldHide) {
    RingFixStopState s;
    s.last_epoch_s = 1000.0;
    // The first epoch back was skipped before the stage: the step since the last processed epoch is one interval.
    ASSERT_TRUE(ringFixStopLength(300.0, s, 4660.0, 30.0).has_value());
    EXPECT_DOUBLE_EQ(*ringFixStopLength(300.0, s, 4660.0, 30.0), 3660.0);
}

TEST(RingFixStopLength, TheFirstEpochOfALegReadsTheStepSinceTheLastProcessedEpoch) {
    const RingFixStopState s;   // no epoch seen: a run's start, or a resumed leg's
    EXPECT_FALSE(ringFixStopLength(300.0, s, 5000.0, 0.0).has_value());
    EXPECT_FALSE(ringFixStopLength(300.0, s, 5000.0, 30.0).has_value());
    ASSERT_TRUE(ringFixStopLength(300.0, s, 5000.0, 1200.0).has_value());
    EXPECT_DOUBLE_EQ(*ringFixStopLength(300.0, s, 5000.0, 1200.0), 1200.0);
}

// ---- The stage ----

// An hour without an epoch: the pair link is released in the first epoch back, before the hold table, by the resume
// response at the reading unmeasured; its carry is past the leveling carry's horizon (fresh).
TEST(RingFixNetworkStop, TheFirstEpochBackHoldsNothing) {
    StopRun r("hour", 300.0);
    r.at(3630.0, 3630.0);
    const RingFixCounters& C = r.rf().counters;
    EXPECT_FALSE(r.rf().links.at(kLink).held);
    EXPECT_EQ(r.rf().links.at(kLink).released_s, r.t0_s + 3630.0);
    EXPECT_TRUE(r.rf().table.empty());
    EXPECT_EQ(C.released[static_cast<std::size_t>(RingFixRelease::Resume)], 1);
    EXPECT_EQ(C.resume_released[static_cast<std::size_t>(RingFixResumeClass::Unmeasured)], 1);
    EXPECT_EQ(C.resume_fresh, 1);
    const RingFixStopState& S = r.rf().stop;
    EXPECT_EQ(S.stops, 1);
    EXPECT_DOUBLE_EQ(S.longest_s, 3630.0);
    EXPECT_EQ(S.links, 1);
    EXPECT_EQ(S.cascade_links, 1);
    EXPECT_EQ(S.targets, 2);
    EXPECT_EQ(r.events({",network_stop,", "links=1 cascade_links=1 targets=2"}), 1);
    EXPECT_EQ(r.events({",release,", ",resume,", "class=unmeasured", "carry=fresh"}), 1);
}

// The held cascade link goes with its pair link, cause resume, and the last tree targets are forgotten: a former tree
// edge would otherwise be held at them (networkRingFixHoldInherit).
TEST(RingFixNetworkStop, TheCascadeLinkAndTheOldTreeTargetsGoWithIt) {
    StopRun r("cascade", 300.0);
    r.at(3630.0, 3630.0);
    EXPECT_FALSE(r.rf().cascade_links.at(kThird).held);
    EXPECT_EQ(r.rf().cascade_counters.at("G:L5Q").released.at("resume"), 1);
    EXPECT_TRUE(r.rf().prev_targets.empty());
    EXPECT_EQ(r.events({",cascade_release,", ",resume,"}), 1);
}

// A stop between the key and the leveling carry's horizon: the carried entries live on, so the released link's are
// re-opened to the release floor.
TEST(RingFixNetworkStop, AStopTheCarryBridgesReopensTheCarriedEntries) {
    StopRun r("bridged", 300.0);
    r.at(600.0, 600.0);
    EXPECT_FALSE(r.rf().links.at(kLink).held);
    EXPECT_EQ(r.rf().counters.resume_fresh, 0);
    EXPECT_GT(r.rf().counters.carry_reopened, 0);
    EXPECT_EQ(r.events({",release,", ",resume,", "carry=bridged"}), 1);
}

// The ordinary step and a missed epoch below the key change nothing; the clock follows the epochs.
TEST(RingFixNetworkStop, AnOrdinaryStepAndAShortHoleKeepTheHold) {
    StopRun r("short", 300.0);
    r.at(30.0, 30.0);
    r.at(90.0, 60.0);
    r.at(390.0, 300.0);
    EXPECT_TRUE(r.rf().links.at(kLink).held);
    EXPECT_TRUE(r.rf().cascade_links.at(kThird).held);
    EXPECT_EQ(r.rf().prev_targets.size(), 2u);
    EXPECT_EQ(r.rf().table.size(), 3u);
    EXPECT_EQ(r.rf().stop.stops, 0);
    EXPECT_DOUBLE_EQ(r.rf().stop.last_epoch_s, r.t0_s + 390.0);
    EXPECT_EQ(r.events({",network_stop,"}), 0);
}

// The key off: an hour without an epoch leaves the hold, the targets and the stage's clock as they were.
TEST(RingFixNetworkStop, OffNothingIsReadOrWritten) {
    StopRun r("off", 0.0);
    r.at(3630.0, 3630.0);
    EXPECT_TRUE(r.rf().links.at(kLink).held);
    EXPECT_TRUE(r.rf().cascade_links.at(kThird).held);
    EXPECT_EQ(r.rf().prev_targets.size(), 2u);
    EXPECT_EQ(r.rf().stop.stops, 0);
    EXPECT_DOUBLE_EQ(r.rf().stop.last_epoch_s, r.t0_s);
    EXPECT_EQ(r.events({"RINGFIX"}), 0);
}

// Under "revalidate" the same reading suspends the link with its integers kept; a second stop ends the suspension.
TEST(RingFixNetworkStop, UnderRevalidateTheLinkIsSuspendedAndASecondStopEndsIt) {
    StopRun r("revalidate", 300.0, RingFixResumeResponse::Revalidate);
    r.at(3630.0, 3630.0);
    EXPECT_FALSE(r.rf().links.at(kLink).held);
    EXPECT_TRUE(r.rf().links.at(kLink).crossing.active);
    EXPECT_EQ(r.rf().links.at(kLink).crossing.n1, 10);
    EXPECT_TRUE(r.rf().table.empty());
    r.at(7260.0, 3630.0);
    EXPECT_FALSE(r.rf().links.at(kLink).crossing.active);
    EXPECT_EQ(r.rf().stop.stops, 2);
    EXPECT_EQ(r.rf().stop.links, 1);
    EXPECT_EQ(r.events({",resume_clear,", "ended:resume"}), 1);
}

TEST(RingFixNetworkStop, ReturnsAtOnceWithoutTheRingFix) {
    NetworkTestRun fx;
    ASSERT_FALSE(fx.ctx().carry.ring_fix);
    NetworkEpoch& e = fx.newEpoch(GnssTime{2313, kTow});
    networkRingFixNetworkStop(fx.run(), e);
    EXPECT_FALSE(fx.ctx().carry.ring_fix);
}

// ---- The run-end line ----

TEST(RingFixNetworkStop, TheRunEndLineSaysWhatWasAnswered) {
    RingFixStopState s;
    EXPECT_EQ(ringFixStopRunEndText(300.0, s), "no stop of the whole network longer than 300 s: nothing answered.");
    s.stops = 2;
    s.longest_s = 3630.0;
    s.last_stop_s = 86400.0 * 7.0 + 3.0 * 3600.0;
    s.links = 338;
    s.targets = 120;
    EXPECT_EQ(ringFixStopRunEndText(300.0, s),
              "2 stops of the whole network longer than 300 s (the longest 3630 s, the last ended at 03:00); 338 held "
              "link(s) and 0 held cascade link(s) answered as after a tracking gap, 120 tree target(s) forgotten.");
}

// ---- The loader ----

namespace {

/// A network config whose ring_fix section holds @p keys.
TestSupport::LoadedConfig stopConfig(const std::string& tag, const std::string& keys) {
    return TestSupport::loadNetworkConfigCapturing("rfstopcfg_" + tag, "    \"ring_fix\": { " + keys + " },\n");
}

}  // namespace

TEST(RingFixNetworkStop, TheKeyLoadsDefaultOffAndNeedsTheResumeResponse) {
    const TestSupport::LoadedConfig off = stopConfig("off", "\"resume_response\": \"release\"");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_DOUBLE_EQ(off.config.getNetworkConfig().ring_fix.network_stop_s, 0.0);
    const TestSupport::LoadedConfig on = stopConfig("on", "\"resume_response\": \"release\", \"network_stop_s\": 300.0");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_DOUBLE_EQ(on.config.getNetworkConfig().ring_fix.network_stop_s, 300.0);
    EXPECT_FALSE(stopConfig("alone", "\"network_stop_s\": 300.0").ok);
    EXPECT_FALSE(stopConfig("low", "\"resume_response\": \"release\", \"network_stop_s\": 30.0").ok);
    EXPECT_FALSE(stopConfig("high", "\"resume_response\": \"release\", \"network_stop_s\": 90000.0").ok);
    EXPECT_FALSE(stopConfig("negative", "\"resume_response\": \"release\", \"network_stop_s\": -1.0").ok);
}
