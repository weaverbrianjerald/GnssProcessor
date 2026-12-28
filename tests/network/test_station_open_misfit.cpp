/**
 * @file test_station_open_misfit.cpp
 * @brief Route A of the earthquake response counts a station only when its phase residuals are larger than their own
 *        stated noise allows (stationMisfitStands, network/qc/Raim.hpp).
 *
 * RAIM's station prominence, which route A reads, is a ratio over the spread of all stations' effects.  At the first epoch
 * after an hour's stop of every station (2026 day 154) nearly every row fits by itself, the spread is 0.0004 sigma, and
 * twelve stations with a misfit of 0.02 to 1.7 stood at 11 to 187 against the bar of 10.  Three stations moved by the
 * simulated earthquake have misfits of 65 to 155.
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/Raim.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/slip/StationMove.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int    kWeek     = 2421;
constexpr double kTow      = 270000.0;
constexpr double kEpochS   = 30.0;
constexpr int    kStations = 53;   // the network of day 154

/// The simulator's reference file with the position prior on, the response as @p on says and the misfit test as @p test.
bool load(GnssConfig& cfg, bool on, bool test) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.001;
    n["station_position_sigma_u_m"] = 0.002;
    n["station_open_response"]      = on;
    n["station_open_frame_floor"]   = 0.1;
    n["station_verdict"]            = true;   // the misfit test needs one of the two that ask it
    n["station_misfit_test"]        = test;
    const fs::path p = gnss_test::tempDir() / "gnss_station_open_misfit.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

StationPhaseMisfit misfit(double m, double redundancy) { return StationPhaseMisfit{m, redundancy, 30}; }

/// The network of 53 stations two hours past their first epoch, their positions carried.
struct Net {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;

    explicit Net(bool response = true, bool test = true) {
        EXPECT_TRUE(load(cfg, response, test));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < kStations; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "STA" + std::to_string(i);
            fx->setup().stations.back().ecef = Eigen::Vector3d(4027893.70, 307045.80, 4919475.10);
        }
        NetworkEpoch& e  = fx->newEpoch(GnssTime{kWeek, kTow});
        const double now = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock          = EpochClock{kEpochS, now, true};
        fx->ctx().counters.n_loop_epochs = 240;
        for (int i = 0; i < kStations; ++i) {
            net::StationPositionCarry& pc = net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
            for (std::optional<LocalCarry>& a : pc.enu) a = LocalCarry{0.001, 1e-6, now - kEpochS};
            pc.first_s = now - 7200.0;
        }
    }

    /// Route A on @p prominence (every other station at 1) with the misfits of @p of; asking a station without one throws.
    StationOpenDecision routeA(std::map<int, double> prominence, const std::map<int, StationPhaseMisfit>& of) {
        for (int i = 0; i < kStations; ++i) prominence.emplace(i, 1.0);
        return networkStationOpenRouteA(fx->run(), fx->ep(), prominence, [&](int s) { return of.at(s); });
    }
    net::StationPositionCarry& pos(int i) {
        return net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
    }
    const StationOpenCounters& count() { return fx->ctx().carry.station_open.counters; }
};

/// Day 154, 03:00:00: SVTL, PARK, KRGG and WROC with their prominences and misfits.
const std::map<int, double>             kReturn{{0, 98.0}, {1, 187.0}, {2, 59.0}, {3, 28.6}};
const std::map<int, StationPhaseMisfit> kReturnMisfit{
    {0, misfit(1.73, 2.0)}, {1, misfit(1.26, 2.0)}, {2, misfit(0.93, 0.01)}, {3, misfit(0.89, 0.0)}};

/// The simulated earthquake, 02:00:00: S43, S56 and S27, every row counted as a full degree of freedom.
const std::map<int, double>             kQuake{{0, 11.5}, {1, 10.8}, {2, 10.2}};
const std::map<int, StationPhaseMisfit> kQuakeMisfit{
    {0, misfit(155.0, 30.0)}, {1, misfit(112.0, 22.0)}, {2, misfit(64.9, 28.0)}};

}  // namespace

// The one case the test changes: without it the four were opened as a group.  The epoch comes an hour after the one before
// and has the hour's share of the false openings: the bar is lower than at 30 s, 8.3 at one degree of freedom.
TEST(StationOpenMisfit, TheReturnFromAStopMakesNoGroup) {
    Net n;
    n.fx->ep().clock.dt = 3600.0 + kEpochS;
    double bar = 0.0;
    stationMisfitStands(misfit(1.73, 1.0),
                            stationMisfitLevel(stationMoveLevel(0.0288, 3600.0 + kEpochS, 1), kStations, 3), &bar);
    EXPECT_NEAR(bar, 8.3, 0.1);
    std::map<int, double> ratio_alone = kReturn;
    for (int i = 0; i < kStations; ++i) ratio_alone.emplace(i, 1.0);
    EXPECT_EQ(networkStationOpenRouteA(n.fx->run(), n.fx->ep(), ratio_alone).open.size(), 4u) << "by the ratio alone";
    EXPECT_EQ(n.count().a_tested, 0);
    const StationOpenDecision d = n.routeA(kReturn, kReturnMisfit);
    EXPECT_FALSE(d.group);
    EXPECT_TRUE(d.open.empty());
    EXPECT_TRUE(d.refused.empty());
    EXPECT_EQ(d.held_at_bar, 0);
    EXPECT_EQ(n.count().a_tested, 1);
    EXPECT_EQ(n.count().a_fit, 4);
    EXPECT_EQ(n.count().a_fit_groups, 1);
}

TEST(StationOpenMisfit, TheEarthquakeStandsWhateverTheRedundancy) {
    Net n;
    const StationOpenDecision d = n.routeA(kQuake, kQuakeMisfit);
    EXPECT_EQ(d.open, (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(n.count().a_tested, 1);
    EXPECT_EQ(n.count().a_fit, 0);
    EXPECT_EQ(n.count().a_fit_groups, 0);
}

// Four at the bar, one of them only by the ratio: the group of the other three stands, and it is not opened with them.
TEST(StationOpenMisfit, AStationThatFitsIsNotOpenedWithTheGroup) {
    Net n;
    std::map<int, double>             p = kQuake;
    std::map<int, StationPhaseMisfit> m = kQuakeMisfit;
    p[7] = 40.0;
    m[7] = misfit(2.0, 3.0);
    EXPECT_EQ(n.routeA(p, m).open, (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(n.count().a_fit, 1);
    EXPECT_EQ(n.count().a_fit_groups, 0);
    m[2] = misfit(2.0, 3.0);
    EXPECT_FALSE(Net().routeA(p, m).group) << "two are no group";
}

// Without the key RAIM's ratio alone decides and nobody is asked: the four healthy stations of that return are opened.
TEST(StationOpenMisfit, WithoutTheKeyTheRatioAloneDecides) {
    Net off(true, /*test=*/false);
    EXPECT_EQ(off.routeA(kReturn, {}).open, (std::vector<int>{1, 0, 2, 3}));   // the most prominent first
    EXPECT_EQ(off.count().a_tested, 0);
    EXPECT_EQ(off.count().a_groups, 1);
}

// Below a group nobody is asked: an ordinary epoch forms no redundancy.  Nor is anybody with the response off.
TEST(StationOpenMisfit, WithoutAGroupAtTheBarNobodyIsAsked) {
    Net off(false);
    EXPECT_TRUE(off.routeA(kReturn, {}).open.empty());
    EXPECT_EQ(off.count().a_tested, 0);
    Net n;
    EXPECT_FALSE(n.routeA({{0, 30.0}, {1, 12.0}}, {}).group);
    EXPECT_EQ(n.count().a_tested, 0);
    // A run's first minutes: many stations stand at the bar, in their first 600 s, and make no group to ask about.
    Net young;
    for (int i = 0; i < kStations; ++i) young.pos(i).first_s = young.fx->ep().clock.pl_now_s - 60.0;
    EXPECT_EQ(young.routeA(kReturn, {}).cold, 4);
    EXPECT_EQ(young.count().a_tested, 0);
    // Two stations opened by route D at this epoch count: a third is asked alone.
    StationOpenState& sos = n.fx->ctx().carry.station_open;
    sos.d_ep     = static_cast<long long>(n.fx->ctx().counters.n_loop_epochs);
    sos.d_opened = 2;
    EXPECT_TRUE(n.routeA({{5, 20.0}}, {{5, misfit(1.5, 2.0)}}).open.empty());
    EXPECT_EQ(n.routeA({{5, 20.0}}, {{5, misfit(90.0, 5.0)}}).open, std::vector<int>{5});
    EXPECT_EQ(n.count().a_tested, 2);
}
