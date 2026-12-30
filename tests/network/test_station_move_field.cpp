/**
 * @file test_station_move_field.cpp
 * @brief A smooth field of displacements read over a stop of the network (network/slip/StationMoveField.hpp;
 *        network.station_open_move_field): its place in route D.
 *
 * Twelve stations 60 to 250 km apart with real slip detectors, an hour without an epoch, satellites whose own parts differ by some
 * millimetres.  The model itself is tested in tests/test_field_read.cpp.
 *   - a field that falls off: the stations it moved by over 4 cm are opened by route D, each with its own displacement;
 *   - nothing moved: one row, nobody opened;
 *   - an ordinary epoch does not read the key; the key off: no row of its own, no counter;
 *   - a network that is not dense: a warning at the run's start, one row and a counter at the stop, and nothing else than without
 *     the key;
 *   - most of the network moved: the frame's floor refuses the rest, by cause;
 *   - the loader: off by default, the knob, the refusals, the block beside it among them.
 */
#include "network/slip/StationMoveField.hpp"

#include "../support/StationMoveNet.hpp"

#include "config/StationOpenConfig.hpp"
#include "math/FieldRead.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/ostream_sink.h>

#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test::station_move;

namespace {

/// The unit that forms the values over a stop, and the key under test.
Edit fieldKeys(bool on) {
    return [on](nlohmann::json& j) {
        nlohmann::json& n = j["network"];
        n["stop_windup_walk"] = true;
        n["ring_fix"]["network_stop_s"] = 300.0;
        n["ring_fix"]["network_stop_test_level"] = 0.001;
        n["ring_fix"]["network_stop_test_stations"] = true;
        n["cycle_slip"]["if_phase_td_wet_delay"] = true;
        n["station_open_move_field"] = on;
    };
}

/// Twelve stations in four columns of three, under 100 km from the next.
std::vector<Eigen::Vector3d> region() {
    std::vector<Eigen::Vector3d> out;
    for (int i = 0; i < 12; ++i) out.push_back(placeAt(43.0 + 0.7 * (i % 3), -123.0 + 0.9 * (i / 3)));
    return out;
}

/// 10 cm at the first column, less with each: 10, 6, 2 and 0 cm.
Moves fallsOff() {
    Moves m;
    const double share[4] = {1.0, 0.6, 0.2, 0.0};
    for (int i = 0; i < 9; ++i) m[i] = share[i / 3] * Eigen::Vector3d(0.080, -0.060, 0.010);
    return m;
}

/// A quiet quarter of a minute, then an hour without an epoch in which the stations go by @p moves and the satellites' own parts
/// change by up to 6 mm.
void quietThenStop(MoveNet& n, const Moves& moves) {
    for (int k = 0; k < 3; ++k) n.epoch();
    const std::vector<double> part = {0.004, -0.003, 0.006, -0.005, 0.002, -0.006, 0.003, 0.005, -0.004, -0.002, 0.005, -0.004, 0.003, 0.006, -0.005};
    std::size_t k = 0;
    for (const auto* sats : {&kGps, &kGal})
        for (const Sat& s : *sats) n.step[s.id] += part[k++];
    n.stop(moves);
}

std::set<int> openStations(MoveNet& n) {
    std::set<int> out;
    for (int i = 0; i < n.n_stations; ++i)
        if (n.pos(i).opening.has_value()) out.insert(i);
    return out;
}

}  // namespace

TEST(StationMoveField, AFieldThatFallsOffIsOpenedByRouteDEachStationWithItsOwnDisplacement) {
    MoveNet n("field_on", fieldKeys(true), region());
    quietThenStop(n, fallsOff());
    const std::set<int> open = openStations(n);
    for (int i = 0; i < 6; ++i) EXPECT_EQ(open.count(i), 1u) << i << " moved by 6 or 10 cm";
    for (int i = 9; i < 12; ++i) EXPECT_EQ(open.count(i), 0u) << i << " did not move";
    EXPECT_TRUE(n.slipped.empty()) << "no arc is restarted";
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.field_verdicts, (std::map<std::string, long long>{{"moved", 1}}));
    EXPECT_EQ(c.field_named, static_cast<long long>(open.size()));
    EXPECT_EQ(c.field_opened, c.field_named);
    EXPECT_TRUE(c.field_refused.empty());
    EXPECT_EQ(c.opened_d, c.field_named);
    EXPECT_EQ(c.block_stops, 0);
    long long stations = 0;
    for (const auto& [verdict, count] : c.field_stations) stations += count;
    EXPECT_EQ(stations, 12) << "every station has its verdict, the ones that stay among them";
    EXPECT_EQ(n.rows({"field_read", ",moved,", "in_reach=12;out_of_reach=0;"}), 1);
    EXPECT_EQ(n.rows({"field_station", ",moved,"}), static_cast<int>(open.size()));
    EXPECT_EQ(n.rows({"station_move", "read=field"}), static_cast<int>(open.size()));
    EXPECT_EQ(n.rows({"pos_open", "route=D"}), static_cast<int>(open.size()));
}

TEST(StationMoveField, ItsStationsDoNotStartRouteBsWindow) {
    MoveNet n("field_window", fieldKeys(true), region());
    quietThenStop(n, fallsOff());
    ASSERT_GE(n.count().field_opened, 3) << "a group's stations";
    EXPECT_EQ(n.response().b_first_ep, -1);
    EXPECT_EQ(n.count().d_groups, 0);
    EXPECT_EQ(n.count().field_no_window, 1);
    EXPECT_EQ(n.rows({"field_window", ",not_started,"}), 1);
}

TEST(StationMoveField, RouteDsOwnGroupBesideItStartsTheWindowAndRouteBLeavesTheFieldsStations) {
    const std::map<int, double> moved = {{1, 500.0}, {2, 400.0}, {3, 300.0}, {4, 200.0}, {5, 100.0}};
    MoveNet n("field_window_own", fieldKeys(true), region());
    n.epoch();
    const auto routeD = [&](const std::set<int>& by_field) {
        return networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s, moved, by_field);
    };
    EXPECT_FALSE(routeD({1, 2, 3}).starts_window) << "two of its own";
    EXPECT_EQ(n.response().b_first_ep, -1);
    EXPECT_TRUE(routeD({1, 2}).starts_window) << "three of its own";
    EXPECT_GE(n.response().b_first_ep, 0);
    EXPECT_EQ(n.response().a_group, (std::set<int>{1, 2, 3, 4, 5}));
}

TEST(StationMoveField, RouteAOpensAStationBesideItAndStartsNoWindowOnItsAccount) {
    for (const bool field : {true, false}) {
        MoveNet n(field ? "field_and_a" : "own_and_a", fieldKeys(true), region());
        n.epoch();
        networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s, {{1, 500.0}, {2, 400.0}},
                                 field ? std::set<int>{1, 2} : std::set<int>{});
        const StationOpenDecision one = networkStationOpenRouteA(n.fx->run(), n.fx->ep(), {{5, 20.0}});
        EXPECT_EQ(one.open, std::vector<int>{5}) << "they count toward its group as before";
        EXPECT_EQ(one.starts_window, !field);
        EXPECT_TRUE(networkStationOpenRouteA(n.fx->run(), n.fx->ep(), {{5, 20.0}, {6, 20.0}, {7, 20.0}}).starts_window) << "a group by itself";
        networkStationOpenRouteALanded(n.fx->run(), n.fx->ep(), one, {{5, 20.0}});
        EXPECT_EQ(n.response().b_first_ep >= 0, !field);
    }
}

TEST(StationMoveField, NothingMovedOpensNobody) {
    MoveNet n("field_rest", fieldKeys(true), region());
    quietThenStop(n, {});
    EXPECT_TRUE(openStations(n).empty());
    EXPECT_EQ(n.count().field_verdicts, (std::map<std::string, long long>{{"nothing", 1}}));
    EXPECT_EQ(n.rows({"field_read", ",nothing,", "moved=none;at_rest=none;"}), 1);
    EXPECT_EQ(n.rows({"field_station"}), 0);
}

TEST(StationMoveField, AnOrdinaryEpochDoesNotReadTheKey) {
    MoveNet n("field_epoch", fieldKeys(true), region());
    for (int k = 0; k < 3; ++k) n.epoch();
    n.epoch(fallsOff());
    EXPECT_TRUE(n.count().field_verdicts.empty());
    EXPECT_EQ(n.rows({"field_"}), 0);
}

TEST(StationMoveField, WithTheKeyOffNothingOfItIsReadOrWritten) {
    MoveNet n("field_off", fieldKeys(false), region());
    quietThenStop(n, fallsOff());
    const StationOpenCounters& c = n.count();
    EXPECT_TRUE(c.field_verdicts.empty());
    EXPECT_TRUE(c.field_stations.empty());
    EXPECT_EQ(c.field_named + c.field_opened, 0);
    EXPECT_EQ(n.rows({"field_"}) + n.rows({"read=field"}), 0);
}

TEST(StationMoveField, ANetworkThatIsNotDenseIsNotReadAndIsAnsweredAsWithoutTheKey) {
    const Moves m = {{0, Eigen::Vector3d(0.30, -0.20, 0.0)}, {1, Eigen::Vector3d(0.25, -0.20, 0.0)}};
    MoveNet on("field_far_on", fieldKeys(true)), off("field_far_off", fieldKeys(false));   // eight over the Earth
    quietThenStop(on, m);
    quietThenStop(off, m);
    EXPECT_EQ(on.count().field_verdicts, (std::map<std::string, long long>{{"not_dense", 1}}));
    EXPECT_EQ(on.count().field_named, 0);
    EXPECT_EQ(on.rows({"field_read", ",not_dense,", "stations=0;"}), 1);
    EXPECT_EQ(openStations(on), openStations(off));
    EXPECT_EQ(on.count().opened_d, off.count().opened_d);
    EXPECT_EQ(on.rows({"station_move"}), off.rows({"station_move"}));
}

/// Nobody of @p stations sees a satellite after the stop.
void nothingSeenAt(MoveNet& n, int from) {
    for (int i = from; i < n.n_stations; ++i)
        for (const auto* sats : {&kGps, &kGal})
            for (const Sat& s : *sats) n.unseen.insert({i, s.id});
}

TEST(StationMoveField, AStopAfterWhichNobodyHasAValueSaysSo) {
    MoveNet on("field_no_values", fieldKeys(true), region()), off("field_no_values_off", fieldKeys(false), region());
    for (MoveNet* n : {&on, &off}) {
        for (int k = 0; k < 3; ++k) n->epoch();
        nothingSeenAt(*n, 0);
        n->stop(fallsOff());
    }
    EXPECT_EQ(on.count().field_verdicts, (std::map<std::string, long long>{{"no_values", 1}}));
    EXPECT_EQ(on.rows({"field_read", ",no_values,", "stations=0;"}), 1);
    EXPECT_EQ(on.rows({"field_station"}), 0);
    EXPECT_TRUE(openStations(on).empty());
    EXPECT_TRUE(off.count().field_verdicts.empty());
    EXPECT_EQ(off.rows({"field_"}), 0);
}

TEST(StationMoveField, EachStopJudgesTheDensityFromTheStationsThatHaveValues) {
    MoveNet n("field_part", fieldKeys(true), region());   // twelve near one another, six of them with values after the stop
    for (int k = 0; k < 3; ++k) n.epoch();
    nothingSeenAt(n, 6);
    n.stop(fallsOff());
    EXPECT_EQ(n.count().field_verdicts, (std::map<std::string, long long>{{"not_dense", 1}}));
    EXPECT_EQ(n.rows({"field_read", ",not_dense,", "in_reach=6;"}), 1);
    EXPECT_EQ(n.count().field_named, 0);
}

TEST(StationMoveField, TheRunSaysAtItsStartWhetherTheNetworkIsDense) {
    MoveNet dense("field_start", fieldKeys(true), region()), wide("field_start_wide", fieldKeys(true)), off("field_start_off", fieldKeys(false), region());
    const auto said = [](MoveNet& n) {
        std::ostringstream text;
        n.log->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        networkStationMoveFieldArm(n.fx->run());
        n.log->sinks().pop_back();
        return text.str();
    };
    EXPECT_NE(said(dense).find("DENSE: 12 of its 12 stations have 3 others within 600 km"), std::string::npos);
    EXPECT_NE(said(wide).find("NOT DENSE"), std::string::npos);
    for (MoveNet* n : {&dense, &wide}) EXPECT_NE(said(*n).find("Each stop judges this again"), std::string::npos);
    EXPECT_TRUE(said(off).empty());
}

TEST(StationMoveField, WhereItNamesMoreThanTheFramesFloorLetsLeaveItStandsBackAndTheRoutesAreTodays) {
    Moves m;
    for (int i = 0; i < 9; ++i) m[i] = Eigen::Vector3d(0.070, -0.060, 0.010);   // nine of twelve; six may leave the frame
    MoveNet on("field_floor", fieldKeys(true), region()), off("field_floor_off", fieldKeys(false), region());
    quietThenStop(on, m);
    quietThenStop(off, m);
    const StationOpenCounters& c = on.count();
    EXPECT_EQ(c.field_verdicts, (std::map<std::string, long long>{{"moved", 1}}));
    EXPECT_EQ(c.field_stood_back, 1);
    EXPECT_EQ(on.rows({"field_stands_back", ",none,", "in_frame=9;may_leave=6"}), 1);
    EXPECT_EQ(c.field_named + c.field_opened + c.field_no_window, 0);
    EXPECT_EQ(openStations(on), openStations(off));
    EXPECT_EQ(c.opened_d, off.count().opened_d);
    EXPECT_EQ(on.rows({"station_move"}), off.rows({"station_move"}));
    EXPECT_EQ(on.rows({"read=field"}), 0);
    EXPECT_EQ(on.response().b_first_ep, off.response().b_first_ep);
    EXPECT_EQ(off.count().field_stood_back, 0);
}

TEST(StationMoveField, AsManyAsTheFramesFloorLetsLeaveAreOpened) {
    MoveNet n("field_floor_six", fieldKeys(true), region());
    Moves m;
    for (int i = 0; i < 6; ++i) m[i] = Eigen::Vector3d(0.070, -0.060, 0.010);
    quietThenStop(n, m);
    EXPECT_EQ(n.count().field_opened, 6);
    EXPECT_EQ(n.count().field_stood_back, 0);
    EXPECT_EQ(n.rows({"field_stands_back"}), 0);
}

TEST(StationMoveField, TheFloorIsAskedForTheStationsThatHoldTheFrame) {
    MoveNet n("field_floor_ask", fieldKeys(true), region());
    n.epoch();
    const auto ask = [&](const std::set<int>& set) { return networkStationOpenFloorAsk(n.fx->ctx(), n.fx->setup().stations, set, n.now_s); };
    EXPECT_EQ(ask({0, 1, 2, 3, 4, 5, 6}).asked, 7);
    EXPECT_EQ(ask({0, 1, 2, 3, 4, 5, 6}).may, 6);
    EXPECT_TRUE(ask({0, 1, 2, 3, 4, 5, 6}).over());
    EXPECT_FALSE(ask({0, 1, 2, 3, 4, 5}).over());
    EXPECT_FALSE(ask({}).over());
    n.pos(1).first_s = n.now_s - 100.0;   // in its first 600 s: it would not be opened
    net::put(n.fx->ctx().entities.stations, StationId{2}, &net::StationState::verdict).state = net::StationVerdictState::Out;
    EXPECT_EQ(ask({0, 1, 2, 3, 4, 5, 6}).asked, 5);
}

TEST(StationMoveFieldLoader, OffByDefaultTheKnobAndTheRefusals) {
    const auto loaded = [](const std::string& tag, const Edit& edit, GnssConfig& cfg) {
        LogManager log;
        return loadMove("field_" + tag, edit, cfg, log);
    };
    GnssConfig plain, on, off;
    ASSERT_TRUE(loaded("plain", kOn, plain));
    EXPECT_FALSE(plain.getNetworkConfig().station_open->move_field);
    ASSERT_TRUE(loaded("on", fieldKeys(true), on));
    EXPECT_TRUE(NetworkKnobs::snapshot(on, on.getNetworkConfig()).open_move_field);
    EXPECT_FALSE(NetworkKnobs::snapshot(on, on.getNetworkConfig()).open_move_block);
    ASSERT_TRUE(loaded("off", fieldKeys(false), off));
    EXPECT_FALSE(NetworkKnobs::snapshot(off, off.getNetworkConfig()).open_move_field);

    const auto refused = [&](const std::string& tag, const Edit& then) {
        GnssConfig cfg;
        return !loaded(tag, [&](nlohmann::json& j) { fieldKeys(true)(j); then(j); }, cfg);
    };
    EXPECT_FALSE(refused("as_is", kOn));
    EXPECT_TRUE(refused("beside_the_block", with("station_open_move_block", true)));
    EXPECT_TRUE(refused("no_route_d", with("station_open_move", false)));
    EXPECT_TRUE(refused("no_values", [](nlohmann::json& j) { j["network"]["ring_fix"]["network_stop_test_stations"] = false; }));
    EXPECT_TRUE(refused("no_wet_delay", [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_wet_delay"] = false; }));
}
