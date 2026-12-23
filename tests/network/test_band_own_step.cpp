/**
 * @file test_band_own_step.cpp
 * @brief A band the common-band scope would keep beside a flagged one goes with it when its own phase minus code stepped
 *        (network.amb_float_drop_jump_by_signal; bandsWithOwnStep, network/slip/CommonBandScope.hpp).
 *
 * The case is RSBG00USA on 2026 day 317 at 10:01:00: the receiver flagged G08 on L1C alone, both phases had moved by
 * 144 m against their code, L2W was kept and folded at 0.28 m about its old level, and the satellite's phase bias went
 * 3 m off at every other station one epoch later.
 */
#include <gtest/gtest.h>

#include "../support/StationParamsBuilder.hpp"
#include "../support/TestTempDir.hpp"

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/CommonBandScope.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/Entities.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using Bands = std::set<std::string>;

const Bands       kTwo{"L1C", "L2W"};
const Bands       kThree{"L1C", "L2W", "L5Q"};
const std::string kSat = "G08";

BandBreak adjacent(double step_m) { return BandBreak{step_m, BandBreakKind::Adjacent, false}; }

/// The receiver flagged L1C at this epoch, so every wide-lane sample of the satellite is withheld.
CommonBandEvidence flaggedOnL1(const Bands& own_step = {}) {
    CommonBandEvidence ev;
    ev.lli_signals = {"L1C"};
    ev.own_step    = own_step;
    return ev;
}

/// One station with G08's arcs on @p bands, one epoch in which the receiver flags L1C: the verdict and the drain that
/// frees the flagged bands, as PASS A calls them.
struct FlaggedEpoch {
    LogManager              logs;
    GnssConfig              cfg;
    std::vector<NetStation> stations;
    CommonBandEpoch         scope;
    RelevelEpochState       relevel;
    SlipQcCounters          counters;

    FlaggedEpoch(const Bands& bands, const CommonBandSteps* steps) {
        const fs::path p = gnss_test::tempDir() / "gnss_band_own_step.json";
        {
            std::ofstream f(p);
            f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "signal_priorities": {"GPS": "WC"}},
                     "network": {"clock_datum_station": "AAAA",
                                 "cycle_slip": {"mw_detect": true, "common_band_scope": true},
                                 "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                              {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}]}})";
        }
        EXPECT_TRUE(cfg.loadFromJson(p, logs));
        std::error_code ec;
        fs::remove(p, ec);
        EXPECT_TRUE(cfg.networkCycleSlipCommonBandScope());

        stations.emplace_back();
        stations.back().name   = "AAAA";
        stations.back().params = startStationParams(cfg, Eigen::Vector3d::Zero());
        for (const std::string& b : bands) gnss_test::bornAmbiguity(stations.back().params, kSat, b);

        PassABuffers pa(1);
        pa.sta_cb_ev[0][kSat] = flaggedOnL1();
        PppObservation o{};
        o.satellite        = kSat;
        o.system           = System::GPS;
        o.elevation        = 17.0;
        o.lli_flags["L1C"] = 1;
        SyncedEpoch se;
        se.time = GnssTime{2444, 468060.0};
        const std::vector<bool> present(1, true);
        NetworkRunTraces        traces{gnss_test::tempDir() / "gnss_band_own_step_unused"};
        const auto log = std::make_shared<spdlog::logger>("band_own_step", std::make_shared<spdlog::sinks::null_sink_mt>());
        networkCommonBandVerdictEpoch(pa, cfg, stations, present, 0, 1, se, traces, log, nullptr, scope, nullptr, nullptr,
                                      nullptr, steps);
        std::set<std::pair<int, std::string>> funnel;
        RawSlipEpoch                          raw;   // not computed: the receiver's flag is decisive
        std::vector<RawSlipHistory>           hist(1);
        networkSlipDrainMwRefloat(pa, cfg, stations, present, {{o}}, 0, 1, /*carry_invariant=*/false, /*carry_warm=*/true,
                                  funnel, raw, SlipQcParams{}, hist, counters, se, traces, log, nullptr, nullptr, nullptr,
                                  nullptr, &relevel, nullptr, nullptr, nullptr, &scope, nullptr);
    }

    Bands freed() const {
        Bands out;
        for (const auto& [i, key] : relevel.free_ambs) out.insert(key.substr(key.find('_') + 1));
        return out;
    }
};

}  // namespace

// The steps are read by station, satellite and band, between adjacent epochs only: a return after a gap is the gap
// instrument's.
TEST(BandOwnStep, TheStepsOfOneLineOfSight) {
    CommonBandSteps steps;
    steps[{0, "G08_L2W"}] = adjacent(143.84);
    steps[{0, "G08_L5Q"}] = adjacent(kBandOwnStepM - 0.01);
    steps[{0, "G08_L1C"}] = BandBreak{50.0, BandBreakKind::Gap, true};
    steps[{1, "G08_L5Q"}] = adjacent(50.0);
    steps[{0, "G09_L5Q"}] = adjacent(50.0);
    EXPECT_EQ(bandsWithOwnStep(&steps, 0, kSat, kThree), Bands{"L2W"});
    steps[{0, "G08_L5Q"}] = adjacent(kBandOwnStepM);
    EXPECT_EQ(bandsWithOwnStep(&steps, 0, kSat, kThree), (Bands{"L2W", "L5Q"}));
    EXPECT_EQ(bandsWithOwnStep(&steps, 0, kSat, {"L1C"}), Bands{});
    EXPECT_EQ(bandsWithOwnStep(nullptr, 0, kSat, kThree), Bands{});
}

// The verdict on the receiver's flags alone: the band that stepped is implicated with the flagged one, a third stays.
TEST(BandOwnStep, TheReceiversFlagAndTheBandThatStepped) {
    const CommonBandVerdict without = networkCommonBandLliVerdict(kThree, flaggedOnL1());
    EXPECT_EQ(without.implicated, Bands{"L1C"});
    EXPECT_TRUE(without.own_step.empty());
    EXPECT_EQ(without.basis, "lli=L1C;mw=withheld");

    const CommonBandVerdict three = networkCommonBandLliVerdict(kThree, flaggedOnL1({"L2W"}));
    EXPECT_EQ(three.implicated, kTwo);
    EXPECT_EQ(three.own_step, Bands{"L2W"});
    EXPECT_TRUE(three.narrowed) << "L5Q is still kept";
    EXPECT_EQ(three.basis, "lli=L1C;mw=withheld;own_step=L2W");

    EXPECT_FALSE(networkCommonBandLliVerdict(kTwo, flaggedOnL1({"L2W"})).narrowed) << "nothing left to keep";
    const CommonBandVerdict same = networkCommonBandLliVerdict(kTwo, flaggedOnL1({"L1C"}));
    EXPECT_TRUE(same.own_step.empty()) << "the receiver named it";
    EXPECT_EQ(same.basis, without.basis);
}

// The verdict on the tested pairs: a silent pair does not clear a band that stepped.
TEST(BandOwnStep, ASilentPairDoesNotClearABandThatStepped) {
    CommonBandEvidence ev;
    ev.processed[{"L1C", "L2W"}] = CommonBandProcessed{87, true, 3.1};
    ev.processed[{"L1C", "L5Q"}] = CommonBandProcessed{87, true, 3.1};
    ev.processed[{"L2W", "L5Q"}] = CommonBandProcessed{87, false, 3.1};
    ev.flagged_pairs = {{"L1C", "L2W"}, {"L1C", "L5Q"}};
    EXPECT_EQ(networkCommonBandVerdict(kThree, ev, 10).implicated, Bands{"L1C"});
    ev.own_step = {"L5Q"};
    const CommonBandVerdict v = networkCommonBandVerdict(kThree, ev, 10);
    EXPECT_EQ(v.implicated, (Bands{"L1C", "L5Q"}));
    EXPECT_EQ(v.exonerated, Bands{"L2W"});
    EXPECT_EQ(v.own_step, Bands{"L5Q"});
}

// The epoch of RSBG00USA: the drain that frees the flagged band frees the other with it, under the same cause.
TEST(BandOwnStep, TheFlaggedEpochFreesTheBandThatStepped) {
    CommonBandSteps steps;
    steps[{0, "G08_L1C"}] = adjacent(143.6);
    steps[{0, "G08_L2W"}] = adjacent(143.84);
    const FlaggedEpoch with(kTwo, &steps);
    EXPECT_EQ(with.freed(), kTwo);
    EXPECT_EQ(with.scope.own_step_bands, 1);
    for (const auto& [key, cause] : with.relevel.free_cause)
        EXPECT_EQ(cause, RelevelEpochState::kCauseLli) << key.second;

    const FlaggedEpoch without(kTwo, nullptr);
    EXPECT_EQ(without.freed(), Bands{"L1C"}) << "the key off: the flagged band alone";
    EXPECT_EQ(without.scope.own_step_bands, 0);
    EXPECT_TRUE(without.scope.own_step_at.empty());
}

// A band whose code is only noisy stays, beside the flagged one and beside one that stepped.
TEST(BandOwnStep, ANoisyBandStays) {
    CommonBandSteps steps;
    steps[{0, "G08_L2W"}] = adjacent(3.2);
    EXPECT_EQ(FlaggedEpoch(kTwo, &steps).freed(), Bands{"L1C"});
    steps[{0, "G08_L5Q"}] = adjacent(80.0);
    EXPECT_EQ(FlaggedEpoch(kThree, &steps).freed(), (Bands{"L1C", "L5Q"}));
}
