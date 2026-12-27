/**
 * @file test_station_open_return.cpp
 * @brief Route A of the earthquake response at the first epoch after a stop of the whole network: every held station is
 *        asked for its position (network.station_open_return_position; network/qc/StationOpenReturn.hpp).
 *
 * The readings of the cases are those of four runs on the simulator, an hour's stop with 20 of 60 stations moved in it by
 * up to 0, 2.5, 13 and 52 cm, and of two observed days with a stop and nothing moved.
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "filter/InnovationIdentification.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/qc/StationOpenReturn.hpp"
#include "network/slip/StationMove.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kKnown = 0.20;    // network.station_open_sigma_h_m
constexpr double kHourS = 3630.0;  // the first epoch after an hour's stop

/// The epoch's part of the accepted rate, 0.0288 false openings a day.
const double kShare = stationMoveLevel(0.0288, kHourS, 1);

StationReturnReading reading(int station, double stat, int directions) {
    StationReturnReading r;
    r.station    = station;
    r.stat       = stat;
    r.directions = directions;
    r.in_frame   = true;
    return r;
}

/// 60 stations: the given statistics first, the others at a common value of a station at rest.
std::vector<StationReturnReading> network(const std::vector<std::pair<double, int>>& first, int n = 60) {
    std::vector<StationReturnReading> out;
    for (int i = 0; i < n; ++i)
        out.push_back(static_cast<std::size_t>(i) < first.size()
                          ? reading(i, first[static_cast<std::size_t>(i)].first, first[static_cast<std::size_t>(i)].second)
                          : reading(i, 0.8, 3));
    return out;
}

StationReturnDecision decide(const std::vector<StationReturnReading>& r) { return stationReturnDecide(r, kShare, 3, 60, 0.5); }

bool load(GnssConfig& cfg, const std::function<void(nlohmann::json&)>& set) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]       = true;
    n["station_position_sigma_h_m"]   = 0.001;
    n["station_position_sigma_u_m"]   = 0.002;
    n["station_open_response"]        = true;
    n["stop_windup_walk"]             = true;
    n["station_open_return_position"] = true;
    set(n);
    const fs::path p = gnss_test::tempDir() / "gnss_station_open_return.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// Eight lines of sight, some low: the direction of each satellite in ENU.
Eigen::MatrixXd sky() {
    Eigen::MatrixXd u(8, 3);
    const double el[] = {75, 60, 50, 42, 35, 28, 20, 15}, az[] = {10, 100, 200, 290, 45, 150, 245, 330};
    for (int i = 0; i < 8; ++i) {
        const double e = el[i] * 3.14159265358979 / 180.0, a = az[i] * 3.14159265358979 / 180.0;
        u.row(i) << std::cos(e) * std::sin(a), std::cos(e) * std::cos(a), std::sin(e);
    }
    return u;
}

/// Stations with eight phases of known integer and a clock each, held at positions the antennas have moved from by @p moved,
/// at the first epoch after an hour's stop.
struct Net {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;
    NetworkEstimator::Datum         datum{};
    Eigen::VectorXd                 x_s;
    double                          sigma_m;

    Net(const std::vector<Eigen::Vector3d>& moved, double sigma, const std::function<void(nlohmann::json&)>& set = [](nlohmann::json&) {})
        : sigma_m(sigma) {
        EXPECT_TRUE(load(cfg, set));
        fx = std::make_unique<NetworkTestRun>(cfg);
        NetworkEstimator& est = fx->renewEstimator();
        est.beginEpoch();
        NetworkEpoch& e  = fx->newEpoch(GnssTime{2421, 270000.0});
        const double now = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{kHourS, now, true};
        fx->ctx().counters.n_loop_epochs = 240;
        fx->ctx().carry.stop_return.last_stop_s = now;
        fx->ctx().carry.stop_return.last_gap_s  = kHourS;
        e.assembly.asm_res.resize(moved.size());
        e.assembly.est_index_of.assign(moved.size(), -1);
        for (std::size_t s = 0; s < moved.size(); ++s) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "STA" + std::to_string(s);
            fx->setup().stations.back().ecef = Eigen::Vector3d(4027893.70, 307045.80, 4919475.10);
            StationAssembly& R = e.assembly.asm_res[s];
            R.ok          = true;
            R.A_s         = Eigen::MatrixXd::Zero(8, est.numShared());
            R.A_r         = Eigen::MatrixXd::Ones(8, 1);   // the receiver's clock
            R.row_pos_enu = -sky();                        // what a move of the antenna does to a range
            R.y           = R.row_pos_enu * moved[s];
            R.w           = Eigen::VectorXd::Constant(8, 1.0 / (sigma * sigma));
            for (int k = 0; k < 8; ++k) R.row_tags.push_back(makeRowTag(ContributionKind::DataPhase, "G0" + std::to_string(k + 1), "L1C"));
            e.assembly.est_index_of[s] = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
            net::StationPositionCarry& pc =
                net::put(fx->ctx().entities.stations, StationId{static_cast<int>(s)}, &net::StationState::pos);
            for (std::optional<LocalCarry>& a : pc.enu) a = LocalCarry{0.0, 1e-6, now - kHourS};
            pc.first_s = now - 4.0 * 3600.0;
        }
        x_s = est.solve(datum);
    }
    StationReturnDecision ask() {
        return networkStationOpenAtReturn(fx->run(), fx->ep(), fx->ep().assembly.est_index_of, x_s, datum);
    }
    const StationOpenCounters& count() { return fx->ctx().carry.station_open.counters; }
};

/// The information of a station's offset on that sky with the clock taken out, formed by hand.
Eigen::Matrix3d informationOf(double sigma) {
    Eigen::MatrixXd u = sky();
    u.rowwise() -= u.colwise().mean().eval();
    return u.transpose() * u / (sigma * sigma);
}

}  // namespace

// The sum runs over the directions in which the position is known better than the limit, and only over them.
TEST(StationOpenReturn, AWeakDirectionIsNotAskedAbout) {
    CongruenceSolve s;
    s.ok = true;
    const double c = std::cos(0.4), d = std::sin(0.4);
    s.evec << 0.0, c, -d,  0.0, d, c,  1.0, 0.0, 0.0;       // the weakest is the up
    s.eval << 1.0 / (0.6 * 0.6), 1.0 / (0.02 * 0.02), 1.0 / (0.01 * 0.01);
    s.delta = 0.03 * s.evec.col(1) - 0.02 * s.evec.col(2) + 2.87 * s.evec.col(0);   // metres of code noise in the up
    double stat = 0.0;
    EXPECT_EQ(stationReturnStatistic(s, kKnown, stat), 2);
    EXPECT_NEAR(stat, 1.5 * 1.5 + 2.0 * 2.0, 1e-9);
    EXPECT_EQ(stationReturnStatistic(s, 1.0, stat), 3) << "known to 0.6 m counts at a limit of a metre";
    EXPECT_NEAR(stat, 1.5 * 1.5 + 2.0 * 2.0 + std::pow(2.87 / 0.6, 2), 1e-9);
    EXPECT_EQ(stationReturnStatistic(s, 0.005, stat), 0);
    EXPECT_EQ(stat, 0.0);
    s.ok = false;
    EXPECT_EQ(stationReturnStatistic(s, kKnown, stat), 0);
}

// The two bars share the epoch's rate: 14.2 in a group and 25.9 alone for 60 stations after an hour, at three directions.
TEST(StationOpenReturn, TheTwoBarsShareTheRate) {
    const StationReturnDecision d = decide(network({}));
    EXPECT_EQ(d.asked, 60);
    EXPECT_NEAR(chiSquareUpperQuantile(d.level_group, 3), 14.2, 0.05);
    EXPECT_NEAR(chiSquareUpperQuantile(d.level_alone, 3), 25.9, 0.05);
    EXPECT_NEAR(1.0 - std::pow(1.0 - d.level_alone, 60), 0.5 * kShare, 1e-9);
    EXPECT_FALSE(d.open.group);
    EXPECT_NEAR(d.needed.at(0), 14.2, 0.05);
    const StationReturnDecision none = stationReturnDecide(network({{99.0, 3}, {99.0, 3}, {99.0, 3}}), 0.0, 3, 60, 0.5);
    EXPECT_FALSE(none.open.group) << "an epoch without a share of the rate opens nobody";
}

// The run with moves of up to 52 cm: six moved stations over the group's bar, the largest value at rest (8.4) under it.
TEST(StationOpenReturn, AGroupIsOpenedTogether) {
    const StationReturnDecision d =
        decide(network({{49.3, 3}, {35.9, 2}, {24.0, 2}, {21.0, 2}, {16.5, 3}, {14.6, 2}, {8.4, 2}, {8.2, 2}}));
    EXPECT_TRUE(d.open.group);
    EXPECT_FALSE(d.alone);
    EXPECT_EQ(d.open.held_at_bar, 6);
    std::vector<int> open = d.open.open;
    std::sort(open.begin(), open.end());
    EXPECT_EQ(open, (std::vector<int>{0, 1, 2, 3, 4, 5}));
    EXPECT_NEAR(d.needed.at(1), 11.8, 0.05) << "two directions";
}

// The run with moves of up to 13 cm: two stations over the group's bar are no group; the one far over is opened by itself.
TEST(StationOpenReturn, OneStationFarOverIsOpenedByItself) {
    const StationReturnDecision d = decide(network({{87.0, 2}, {14.6, 2}, {11.9, 3}, {7.4, 2}}));
    EXPECT_TRUE(d.open.group);
    EXPECT_TRUE(d.alone);
    EXPECT_EQ(d.open.open, std::vector<int>{0});
    EXPECT_NEAR(d.needed.at(0), 23.0, 0.05) << "the bar of a station alone, two directions";
    const StationReturnDecision under = decide(network({{22.9, 2}, {14.6, 2}, {11.9, 3}}));
    EXPECT_FALSE(under.open.group);
    EXPECT_TRUE(under.open.open.empty());
    EXPECT_EQ(under.open.held_at_bar, 2);
}

// Two observed days with an hour's stop and nothing moved.  On day 155 the screen's own variance ratio had three stations
// over its bar; in the stated noise they are at 6.4, 5.2 and 4.4.  On day 154 the largest is left out: its position is
// known to 0.6 m in the direction that stands out.
TEST(StationOpenReturn, AStopWithNothingMovedOpensNobody) {
    EXPECT_FALSE(decide(network({{6.4, 3}, {5.2, 3}, {4.4, 3}, {4.0, 3}, {3.0, 3}}, 53)).open.group);
    std::vector<StationReturnReading> day154 = network({{0.0, 0}, {2.9, 3}, {2.5, 3}, {2.5, 3}}, 53);
    const StationReturnDecision d = decide(day154);
    EXPECT_FALSE(d.open.group);
    EXPECT_EQ(d.asked, 52);
    EXPECT_EQ(d.stat.count(0), 0u);
}

// The guards are the response's: a station in its first minutes neither counts nor opens, one that is open is refused,
// and at least half of the frame's stations stay in it.
TEST(StationOpenReturn, TheGuardsAreTheResponses) {
    std::vector<StationReturnReading> r = network({{40.0, 3}, {40.0, 3}, {40.0, 3}});
    r[0].guarded = true;
    StationReturnDecision d = decide(r);
    EXPECT_TRUE(d.alone) << "two are left, each over the bar of a station alone";
    EXPECT_EQ(d.asked, 59);
    r[0].guarded = false;
    r[3] = reading(3, 40.0, 3);
    r[3].open = true;
    d = decide(r);
    EXPECT_EQ(d.open.open, (std::vector<int>{0, 1, 2}));
    ASSERT_EQ(d.open.refused.size(), 1u);
    EXPECT_EQ(d.open.refused[0].second, StationOpenRefusal::AlreadyOpen);
    std::vector<std::pair<double, int>> most(4, {40.0, 3});
    most[1].first = 50.0;
    most[3].first = 45.0;
    const StationReturnDecision floor = stationReturnDecide(network(most, 5), kShare, 3, 5, 0.5);
    EXPECT_EQ(floor.open.open, (std::vector<int>{1, 3})) << "two of five may leave the frame, the largest first";
}

// On a solve: the offset read is the antenna's move, and the statistic is the move in the information of the station's own
// phases with its clock taken out.
TEST(StationOpenReturn, ThePositionIsReadOnTheSolve) {
    const Eigen::Vector3d move(0.10, -0.06, 0.03);
    Net n({move, Eigen::Vector3d::Zero()}, 0.01);
    const Eigen::MatrixXd cov = n.fx->run().engines.est.datumFrameSharedCov(n.datum);
    const CongruenceSolve s = networkCongruenceSolveStation(n.fx->run().engines.est, 0, n.fx->ep().assembly.asm_res[0], n.x_s, cov);
    ASSERT_TRUE(s.ok);
    EXPECT_LT((s.delta + move).norm(), 1e-9) << "the held coordinate's error is the move turned round";
    const Eigen::Matrix3d M = informationOf(0.01);
    double stat = 0.0;
    EXPECT_EQ(stationReturnStatistic(s, kKnown, stat), 3);
    EXPECT_NEAR(stat / move.dot(M * move), 1.0, 1e-6);
    EXPECT_NEAR(s.mdb(0) / std::sqrt(M.inverse()(0, 0)), 1.0, 1e-6) << "the stated sigma of the offset";
}

// The whole step: moved stations and stations at rest, one epoch after a stop.
TEST(StationOpenReturn, MovedStationsAreOpenedAtTheReturn) {
    std::vector<Eigen::Vector3d> moved(12, Eigen::Vector3d::Zero());
    moved[2] = {0.12, 0.05, 0.0};
    moved[5] = {-0.09, 0.08, 0.02};
    moved[9] = {0.03, -0.14, 0.0};
    Net n(moved, 0.01);
    ASSERT_TRUE(networkStationOpenAsksPosition(n.fx->run(), n.fx->ep()));
    const StationReturnDecision d = n.ask();
    EXPECT_FALSE(d.alone);
    std::vector<int> open = d.open.open;
    std::sort(open.begin(), open.end());
    EXPECT_EQ(open, (std::vector<int>{2, 5, 9}));
    EXPECT_EQ(n.count().r_epochs, 1);
    EXPECT_EQ(n.count().r_asked, 12);
    EXPECT_EQ(n.count().r_groups, 1);

    networkStationOpenRouteALanded(n.fx->run(), n.fx->ep(), d.open, d.stat, d.needed, !d.alone);
    const net::StationPositionCarry* pc = net::get(n.fx->ctx().entities.stations, StationId{2}, &net::StationState::pos);
    ASSERT_TRUE(pc != nullptr && pc->opening.has_value());
    EXPECT_EQ(pc->opening->route, 'A');
    EXPECT_EQ(pc->opening->stat, d.stat.at(2));
    EXPECT_FALSE(pc->opening->restart) << "the integers are kept";
    EXPECT_TRUE(n.fx->ctx().carry.station_open.screenOnDemand(240)) << "a group opens route B's window";
}

// One station alone is opened without route B's window; a position known no better than the opened sigma asks nobody.
TEST(StationOpenReturn, AloneOpensNoWindowAndAWeakPositionAsksNobody) {
    std::vector<Eigen::Vector3d> moved(12, Eigen::Vector3d::Zero());
    moved[4] = {0.13, 0.0, 0.0};
    Net n(moved, 0.01);
    const StationReturnDecision d = n.ask();
    EXPECT_TRUE(d.alone);
    EXPECT_EQ(d.open.open, std::vector<int>{4});
    EXPECT_EQ(n.count().r_alone, 1);
    networkStationOpenRouteALanded(n.fx->run(), n.fx->ep(), d.open, d.stat, d.needed, !d.alone);
    EXPECT_FALSE(n.fx->ctx().carry.station_open.screenOnDemand(240));
    EXPECT_EQ(n.count().opened_a, 1);

    std::vector<Eigen::Vector3d> far(6, Eigen::Vector3d(30.0, 0.0, 0.0));
    Net weak(far, 3.0);
    const StationReturnDecision w = weak.ask();
    EXPECT_EQ(w.asked, 0);
    EXPECT_FALSE(w.open.group);
    EXPECT_EQ(weak.count().r_no_direction, 6);
}

// It asks at the first epoch after a stop and at no other, with the key on.
TEST(StationOpenReturn, OnlyTheFirstEpochBackIsAsked) {
    const std::vector<Eigen::Vector3d> rest(4, Eigen::Vector3d::Zero());
    Net n(rest, 0.01);
    NetworkRunContext& ctx = n.fx->ctx();
    const double now = n.fx->ep().clock.pl_now_s;
    EXPECT_TRUE(networkStationOpenAsksPosition(n.fx->run(), n.fx->ep()));
    ctx.carry.stop_return.last_stop_s = now - 30.0;
    EXPECT_FALSE(networkStationOpenAsksPosition(n.fx->run(), n.fx->ep())) << "the second epoch back";
    ctx.carry.stop_return.last_stop_s = -1.0;
    EXPECT_FALSE(networkStationOpenAsksPosition(n.fx->run(), n.fx->ep())) << "a run without a stop";

    Net off(rest, 0.01, [](nlohmann::json& j) { j.erase("station_open_return_position"); });
    EXPECT_FALSE(off.fx->ctx().knobs.open_return);
    EXPECT_FALSE(networkStationOpenAsksPosition(off.fx->run(), off.fx->ep()));
}

// A station that is not in the epoch's solve is not asked, whether it is not back yet or taken out: those that are in it
// share the level, and the absent one is counted if its position was held before the stop.
TEST(StationOpenReturn, AStationThatIsNotBackIsCounted) {
    std::vector<Eigen::Vector3d> moved(8, Eigen::Vector3d::Zero());
    moved[1] = moved[6] = {0.12, 0.05, 0.0};
    Net n(moved, 0.01);
    n.fx->ep().assembly.est_index_of[6] = -1;
    n.fx->ep().assembly.est_index_of[7] = -1;
    net::put(n.fx->ctx().entities.stations, StationId{7}, &net::StationState::pos).first_s = -1.0;   // never held
    const StationReturnDecision d = n.ask();
    EXPECT_EQ(d.asked, 6);
    EXPECT_EQ(d.open.open, std::vector<int>{1});
    EXPECT_EQ(d.stat.count(6), 0u);
    EXPECT_EQ(n.count().r_absent, 1);
}

// No later epoch can open the stations, so a spent budget of re-solves does not stop the opening; a failed one does, and
// the event says that the group was left.
TEST(StationOpenReturn, TheReturnHasAReSolveOfItsOwn) {
    EXPECT_TRUE(stationOpenMaySolve(4, 5, false));
    EXPECT_FALSE(stationOpenMaySolve(5, 5, false));
    EXPECT_TRUE(stationOpenMaySolve(5, 5, true));
    std::vector<Eigen::Vector3d> moved(12, Eigen::Vector3d::Zero());
    moved[2] = moved[5] = moved[9] = {0.12, 0.05, 0.0};
    Net n(moved, 0.01);
    const StationReturnDecision d = n.ask();
    ASSERT_TRUE(d.open.group);
    networkStationOpenReturnLost(n.fx->run(), n.fx->ep(), d);
    EXPECT_EQ(n.count().r_lost, 1);
    EXPECT_EQ(n.count().opened_a, 0);
    EXPECT_FALSE(net::get(n.fx->ctx().entities.stations, StationId{2}, &net::StationState::pos)->opening.has_value());
}

TEST(StationOpenReturn, TheLoadersRefusals) {
    GnssConfig ok, no_response, no_walk, up_held, integers_alone, both;
    EXPECT_TRUE(load(ok, [](nlohmann::json&) {}));
    EXPECT_FALSE(load(no_response, [](nlohmann::json& j) { j["station_open_response"] = false; }));
    EXPECT_FALSE(load(no_walk, [](nlohmann::json& j) { j["stop_windup_walk"] = false; })) << "nothing marks the epoch";
    EXPECT_FALSE(load(up_held, [](nlohmann::json& j) {
        j["station_position_sigma_u_m"] = 0.0;
        j["station_open_sigma_u_m"]     = 0.0;
    }));
    const auto test_on = [](nlohmann::json& j) {
        j["ring_fix"]["network_stop_s"]          = 300.0;
        j["ring_fix"]["network_stop_test_level"] = 0.001;
    };
    EXPECT_TRUE(load(integers_alone, [&](nlohmann::json& j) { test_on(j); j.erase("station_open_return_position"); }));
    EXPECT_FALSE(load(both, test_on)) << "with both on nobody asks whether a station moved";
}
