/**
 * @file test_slip_after_restart.cpp
 * @brief Unit tests of the first slip scan after a warm resume (network/slip/PassASlipDrains.hpp, passALendResumedArcs): the
 *        live ambiguity columns do not come back with the snapshot, so a slip test found no arc to answer for and a held
 *        integer stayed, wrong by the slip (2026 day 143, CAS1 G20 at 03:00:00).
 */
#include <gtest/gtest.h>

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/carry/Inject.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceConfigCache.hpp"
#include "../support/TestTempDir.hpp"

#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

const GnssTime kFirst{2419, 529200.0};   // the first epoch after the resume
constexpr double kStepS = 30.0;

/// The simulator's reference configuration, loaded once.
const GnssConfig& referenceConfig() {
    static const GnssConfig cfg = [] {
        const nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_sim_refound.json");
        const std::filesystem::path p = gnss_test::tempDir() / "slip_after_restart_config.json";
        { std::ofstream f(p); f << j.dump(); }
        LogManager log;
        GnssConfig c;
        EXPECT_TRUE(c.loadFromJson(p, log));
        return c;
    }();
    return cfg;
}

SatSignalId arcOf(const char* sat, const char* code) {
    const SatId s = *SatId::parse(sat);
    return SatSignalId{s, *SignalId::fromObsCode(s.sys, code)};
}

/// Two stations after a warm resume: the arcs' carried entries and pins are back, their live columns are not.
class SlipAfterRestartTest : public ::testing::Test {
protected:
    NetworkTestRun fx{referenceConfig()};
    double last_s{0.0};   // the last epoch before the snapshot

    void SetUp() override {
        fx.newEpoch(kFirst);
        fx.setup().stations.resize(2);
        fx.setup().stations[0].name = "ALGO00CAN";
        fx.setup().stations[1].name = "CAS100ATA";
        fx.ctx().counters.prev_week = kFirst.week;
        fx.ctx().counters.prev_tow = kFirst.tow - kStepS;
        last_s = TimeUtils::continuousGpsSeconds(kFirst) - kStepS;
        fx.ctx().carry.resume.slip_arcs = true;
        carried("G20", "L1C", last_s);
        carried("G20", "L2W", last_s);
        carried("G07", "L1C", last_s - 300.0);   // set ten epochs ago: no column in an uninterrupted run either
        row("E11", "L1C").eq34_prev_target = 3.0;   // a pinned edge of the phase tree: never carried
    }

    net::ArcState& row(const char* sat, const char* code) {
        const SatSignalId a = arcOf(sat, code);
        return fx.ctx().entities.arcs[ArcId{StationId{1}, a.sat, a.signal}];
    }
    void carried(const char* sat, const char* code, double seen_s) {
        LocalCarry c{};
        c.last_seen_s = seen_s;
        row(sat, code).amb = c;
    }
    const std::map<SatSignalId, int>& live(int i) { return fx.setup().stations[static_cast<std::size_t>(i)].params.amb; }

    /// An answer that frees every live arc of (CAS1, @p sat), as the slip tests' answers do; the arcs it freed.
    std::set<std::string> answered(const char* sat) {
        InjectArcErase d;
        d.station = "CAS100ATA";
        d.sat = sat;
        d.mode = "free_epoch";
        NetworkInjectState inject;
        inject.events.resize(1);
        inject.n_applied.resize(1);
        inject.onset_logged.resize(1);
        RelevelEpochState relevel;
        std::set<std::pair<int, std::string>> funnel;
        const SyncedEpoch se = [] { SyncedEpoch e; e.time = kFirst; return e; }();
        networkSlipDrainInjectedFree({d}, fx.setup().stations, {true, true}, 2, false, true, funnel, inject, se, fx.traces(),
                                     spdlog::default_logger(), &relevel, nullptr);
        std::set<std::string> out;
        for (const auto& [station, key] : relevel.free_ambs) {
            EXPECT_EQ(station, 1);
            out.insert(key);
        }
        return out;
    }
};

}  // namespace

TEST_F(SlipAfterRestartTest, WithoutTheLoanNoAnswerFindsAnArc) {
    EXPECT_TRUE(answered("G20").empty());   // the defect, as it was
}

TEST_F(SlipAfterRestartTest, TheLastEpochsArcsAnswerAndAreTakenBack) {
    EXPECT_EQ(passALendResumedArcs(fx.ctx(), fx.setup().stations), 3);
    EXPECT_EQ(live(1).size(), 3u);
    EXPECT_TRUE(live(0).empty());
    EXPECT_EQ(answered("G20"), (std::set<std::string>{"G20_L1C", "G20_L2W"}));
    EXPECT_EQ(answered("E11"), (std::set<std::string>{"E11_L1C"}));   // the pinned edge
    EXPECT_TRUE(answered("G07").empty());

    passATakeBackResumedArcs(fx.setup().stations);
    EXPECT_TRUE(live(1).empty());   // the epoch builds its columns as before
    // The reseed marks stay for the births of this epoch.
    EXPECT_TRUE(pendingReseed(fx.setup().stations[1].params, arcOf("G20", "L1C")));
    EXPECT_FALSE(pendingReseed(fx.setup().stations[1].params, arcOf("G07", "L1C")));
    EXPECT_EQ(fx.ctx().counters.n_resume_slip_arcs, 3);
}

// The wide-lane test waits for a reference of its own after a resume (network.resume_slip_warmup_ep); the receiver's own
// loss-of-lock flag needs none (2026 day 145, LEIJ G25, G29 and G32 at 03:00:00).
TEST_F(SlipAfterRestartTest, TheReceiversFlagIsAnsweredWhileTheWideLaneTestWaits) {
    ASSERT_TRUE(fx.config().networkCycleSlipMwDetect());
    const auto freed = [&](std::optional<bool> lli_carry_warm) {
        fx.ctx().carry.resume.slip_arcs = true;
        passALendResumedArcs(fx.ctx(), fx.setup().stations);
        PppObservation o{};
        o.satellite = "G20";
        o.system = System::GPS;
        o.elevation = 40.0;
        o.lli_flags["L1C"] = 1;
        const std::vector<std::vector<PppObservation>> modeled{{}, {o}};
        const std::vector<bool> present{true, true};
        SyncedEpoch se;
        se.time = kFirst;
        PassABuffers pa(2);
        std::set<std::pair<int, std::string>> funnel;
        std::vector<RawSlipHistory> hist(2);
        SlipQcCounters counters;
        RelevelEpochState relevel;
        const RawSlipEpoch raw;   // not computed: the receiver's flag is decisive
        networkSlipDrainMwRefloat(pa, fx.config(), fx.setup().stations, present, modeled, 0, 2, false, /*carry_warm=*/false, funnel, raw,
                                  SlipQcParams{}, hist, counters, se, fx.traces(), spdlog::default_logger(), nullptr, nullptr,
                                  nullptr, nullptr, &relevel, nullptr, nullptr, nullptr, nullptr, nullptr, lli_carry_warm);
        passATakeBackResumedArcs(fx.setup().stations);
        std::set<std::string> out;
        for (const auto& [station, key] : relevel.free_ambs) out.insert(key);
        return out;
    };
    EXPECT_TRUE(freed(std::nullopt).empty());   // as it was: silent with the wide-lane test
    EXPECT_EQ(freed(true), (std::set<std::string>{"G20_L1C"}));
}

TEST_F(SlipAfterRestartTest, OnlyTheFirstScanBorrows) {
    passALendResumedArcs(fx.ctx(), fx.setup().stations);
    passATakeBackResumedArcs(fx.setup().stations);
    EXPECT_EQ(passALendResumedArcs(fx.ctx(), fx.setup().stations), 0);
    EXPECT_TRUE(live(1).empty());
}

TEST_F(SlipAfterRestartTest, ARunThatWasNotResumedIsUntouched) {
    fx.ctx().carry.resume.slip_arcs = false;
    EXPECT_EQ(passALendResumedArcs(fx.ctx(), fx.setup().stations), 0);
    EXPECT_TRUE(live(1).empty());
}

TEST_F(SlipAfterRestartTest, ALiveColumnIsNeitherLentNorTakenBack) {
    fx.setup().stations[1].params.amb[arcOf("G20", "L1C")] = 4;
    EXPECT_EQ(passALendResumedArcs(fx.ctx(), fx.setup().stations), 2);
    passATakeBackResumedArcs(fx.setup().stations);
    ASSERT_EQ(live(1).size(), 1u);
    EXPECT_EQ(live(1).at(arcOf("G20", "L1C")), 4);
}
