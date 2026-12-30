/**
 * @file test_station_move_block.cpp
 * @brief Neighbours read together over a stop of the network (network/slip/StationMoveBlock.hpp;
 *        network.station_open_move_block): the bridge to the patch scan and the hand-over to route D.
 *
 * Twelve stations 60 to 250 km apart with real slip detectors, an hour without an epoch, satellites whose own parts differ by
 * some millimetres.  The rule itself is tested in tests/test_patch_scan.cpp.
 *   - a block by 4 cm: its stations are opened by route D with the group's displacement, no other, and no arc is restarted;
 *   - an ordinary epoch does not read the key;
 *   - the key off: no row of its own, no counter, and the same readings;
 *   - more than half of the network moved: the frame's floor refuses the rest, by cause;
 *   - nothing moved: one group at rest, one row, nobody opened;
 *   - the two edges: the opening is route D's record with its variance step at this epoch, and it shields the station; with
 *     its estimate steady the station settles and rejoins the frame by the response's own test;
 *   - a displacement put into a reading: what it leaves, an arc and a reference that slipped on top;
 *   - the loader: off by default, the knob, the refusals.
 */
#include "network/slip/StationMoveBlock.hpp"

#include "../support/StationMoveNet.hpp"

#include "config/StationOpenConfig.hpp"
#include "network/carry/StationPositionPrior.hpp"

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test::station_move;

namespace {

/// The unit that forms the values over a stop, and the key under test.
Edit blockKeys(bool on) {
    return [on](nlohmann::json& j) {
        nlohmann::json& n = j["network"];
        n["stop_windup_walk"] = true;
        n["ring_fix"]["network_stop_s"] = 300.0;
        n["ring_fix"]["network_stop_test_level"] = 0.001;
        n["ring_fix"]["network_stop_test_stations"] = true;
        n["cycle_slip"]["if_phase_td_wet_delay"] = true;
        n["station_open_move_block"] = on;
    };
}

/// Twelve stations in four columns of three, under 100 km from the next.
std::vector<Eigen::Vector3d> region() {
    std::vector<Eigen::Vector3d> out;
    for (int i = 0; i < 12; ++i) out.push_back(placeAt(43.0 + 0.7 * (i % 3), -123.0 + 0.9 * (i / 3)));
    return out;
}

const Eigen::Vector3d kMove(0.030, -0.026, 0.006);   ///< 4 cm.

/// A quiet quarter of a minute, then an hour without an epoch in which @p moved go by @ref kMove and the satellites' own parts
/// change by up to 6 mm.
void quietThenStop(MoveNet& n, const std::set<int>& moved) {
    for (int k = 0; k < 3; ++k) n.epoch();
    const std::vector<double> part = {0.004, -0.003, 0.006, -0.005, 0.002, -0.006, 0.003, 0.005, -0.004, -0.002, 0.005, -0.004, 0.003, 0.006, -0.005};
    std::size_t k = 0;
    for (const auto* sats : {&kGps, &kGal})
        for (const Sat& s : *sats) n.step[s.id] += part[k++];
    Moves m;
    for (const int i : moved) m[i] = kMove;
    n.stop(m);
}

std::set<int> openStations(MoveNet& n) {
    std::set<int> out;
    for (int i = 0; i < n.n_stations; ++i)
        if (n.pos(i).opening.has_value()) out.insert(i);
    return out;
}

}  // namespace

TEST(StationMoveBlock, ABlockIsOpenedByRouteDWithTheGroupsDisplacement) {
    MoveNet n("block_on", blockKeys(true), region());
    const std::set<int> moved = {0, 1, 2, 3, 4};
    quietThenStop(n, moved);
    EXPECT_EQ(openStations(n), moved);
    EXPECT_TRUE(n.slipped.empty());
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.block_stops, 1);
    EXPECT_EQ(c.block_groups, 1);
    EXPECT_EQ(c.block_named, 5);
    EXPECT_EQ(c.block_opened, 5);
    EXPECT_TRUE(c.block_refused.empty());
    EXPECT_EQ(c.opened_d, 5);
    EXPECT_EQ(n.rows({"block_read", ",moved,", "stations=5;", "members=STA0+STA1+STA2+STA3+STA4"}), 1);
    EXPECT_EQ(n.rows({"block_read", ",at_rest,"}), 1);
    EXPECT_EQ(n.rows({"block_station", ",moved,"}), 5);
    EXPECT_EQ(n.rows({"station_move", "read=block"}), 5);
    EXPECT_EQ(n.rows({"pos_open", "route=D"}), 5);
}

TEST(StationMoveBlock, TheOpeningIsRouteDsOwnRecordAtThisEpoch) {
    MoveNet n("block_edges", blockKeys(true), region());
    quietThenStop(n, {0, 1, 2, 3, 4});
    const NetworkKnobs& k = n.fx->ctx().knobs;
    const net::StationPositionCarry& pc = n.pos(1);
    ASSERT_TRUE(pc.opening.has_value());
    EXPECT_EQ(pc.opening->route, 'D');
    EXPECT_EQ(pc.opening->open_s, n.now_s);
    for (int a = 0; a < 3; ++a) {
        EXPECT_NEAR(stationPositionOpeningVar(k, &pc, "STA1", a, n.now_s - 30.0, n.now_s), 0.04, 1e-12) << a;
        EXPECT_EQ(stationPositionOpeningVar(k, &pc, "STA1", a, n.now_s, n.now_s + 30.0), 0.0) << "once";
    }
    EXPECT_TRUE(stationOpenShields(k, &pc, n.now_s));
    EXPECT_EQ(n.response().a_group, (std::set<int>{0, 1, 2, 3, 4})) << "route B's window sees the group as route D's own";
}

/// The way back is the response's own: with its estimate steady an opened station settles and is in the frame again.
TEST(StationMoveBlock, TheOpenedStationsSettleAndRejoinTheFrame) {
    MoveNet n("block_settle", blockKeys(true), region());
    const std::set<int> moved = {0, 1, 2, 3, 4};
    quietThenStop(n, moved);
    ASSERT_EQ(openStations(n), moved);
    const double opened_s = n.now_s;
    for (int k = 1; k <= 10 && n.count().rejoined < 5; ++k) {   // one epoch at the end of each window
        NetworkEpoch& ep = n.fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * (n.e - 1) + 330.0 * k});
        const double now_s = opened_s + 330.0 * k;
        ep.clock = EpochClock{30.0, now_s, true};
        ++n.fx->ctx().counters.n_loop_epochs;
        for (int i = 0; i < n.n_stations; ++i)
            for (std::size_t a = 0; a < 3; ++a) {
                LocalCarry lc;
                lc.value_abs   = moved.count(i) ? kMove(static_cast<Eigen::Index>(a)) : 0.001;
                lc.var         = 4e-6;
                lc.last_seen_s = now_s;
                n.pos(i).enu[a] = lc;
            }
        networkStationOpenAfterSolve(n.fx->run(), n.fx->ep());
    }
    EXPECT_EQ(n.count().rejoined, 5);
    EXPECT_EQ(n.rows({"position_settled", "route=D"}), 5);
    EXPECT_EQ(n.rows({"frame_joined", ",recouple,"}), 5);
}

TEST(StationMoveBlock, WithTheKeyOffNothingOfItIsReadOrWritten) {
    MoveNet n("block_off", blockKeys(false), region());
    quietThenStop(n, {0, 1, 2, 3, 4});
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.block_stops + c.block_groups + c.block_named + c.block_opened, 0);
    EXPECT_EQ(n.rows({"block_"}) + n.rows({"read=block"}), 0);
    EXPECT_EQ(c.d_read, c.opened_d) << "what route D reads by itself is answered as before";
}

TEST(StationMoveBlock, AnOrdinaryEpochDoesNotReadTheKey) {
    MoveNet n("block_epoch", blockKeys(true), region());
    for (int k = 0; k < 3; ++k) n.epoch();
    n.epoch({{0, kMove}, {1, kMove}, {2, kMove}, {3, kMove}});
    EXPECT_EQ(n.count().block_stops, 0);
    EXPECT_EQ(n.rows({"block_"}), 0);
}

TEST(StationMoveBlock, NothingMovedIsOneGroupAtRest) {
    MoveNet n("block_rest", blockKeys(true), region());
    quietThenStop(n, {});
    EXPECT_TRUE(openStations(n).empty());
    EXPECT_EQ(n.count().block_stops, 1);
    EXPECT_EQ(n.count().block_groups, 0);
    EXPECT_EQ(n.rows({"block_read", ",at_rest,", "members=the_others"}), 1);
    EXPECT_EQ(n.rows({"block_station"}), 0);
}

TEST(StationMoveBlock, TheFramesFloorRefusesAndIsCounted) {
    MoveNet n("block_floor", blockKeys(true), region());
    const std::set<int> moved = {0, 1, 2, 3, 4, 5, 6, 7};   // eight of twelve; six may leave the frame
    quietThenStop(n, moved);
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.block_named, 8);
    EXPECT_EQ(c.block_opened, 6);
    EXPECT_EQ(c.block_refused.at("frame_floor"), 2);
    EXPECT_EQ(n.rows({"station_move_refused", "cause=frame_floor"}), 2);
    for (const int i : openStations(n)) EXPECT_EQ(moved.count(i), 1u) << i;
}

namespace {

/// A station's reading: nine GPS arcs (the first the reference) and six of Galileo under @p d, with @p slips.
StationMoveReading readingUnder(const Eigen::Vector3d& d, const std::map<std::string, double>& slips) {
    StationMoveReading r;
    const auto slipOf = [&](const std::string& sat) { const auto it = slips.find(sat); return it == slips.end() ? 0.0 : it->second; };
    for (const auto* sats : {&kGps, &kGal}) {
        const Sat& ref = sats->front();
        StationMoveChain c;
        c.key = ref.id[0] == 'G' ? "GPS" : "Galileo";
        c.ref_sat = ref.id;
        c.pair = "pair";
        c.ref_sigma_m = 0.004;
        c.ref_thr_m = 0.054;
        for (std::size_t j = 1; j < sats->size(); ++j) {
            const Sat& s = (*sats)[j];
            StationMoveRow row;
            row.sat = s.id;
            row.pair = c.pair;
            row.chain = static_cast<int>(r.in.chains.size());
            row.design = unitEnu(ref.az_deg, ref.el_deg) - unitEnu(s.az_deg, s.el_deg);
            row.y_m = row.seen_m = row.design.dot(d) + slipOf(s.id) - slipOf(ref.id);
            row.sigma_m = 0.005;
            row.thr_m = 0.054;
            r.in.rows.push_back(row);
        }
        r.in.chains.push_back(c);
    }
    return r;
}

}  // namespace

TEST(StationMoveBlockTake, ADisplacementHeldLeavesNothingAndASlipOnTopIsLeftOut) {
    StationMoveReading clean = readingUnder(kMove, {});
    stationMoveTakeBlock(clean, kMove, 12.0, 4.7);
    EXPECT_TRUE(clean.say.moved());
    EXPECT_EQ(clean.say.by, StationMoveReadBy::Block);
    EXPECT_EQ(clean.say.stat, 12.0);
    EXPECT_EQ(clean.say.bar, 4.7);
    EXPECT_EQ(clean.say.fit.d, kMove);
    EXPECT_EQ(clean.say.fit.out.size(), 0);
    for (const double left : clean.say.fit.left_m) EXPECT_NEAR(left, 0.0, 1e-12);

    StationMoveReading arc = readingUnder(kMove, {{"G05", 0.48}});
    stationMoveTakeBlock(arc, kMove, 12.0, 4.7);
    EXPECT_EQ(arc.say.fit.out.arcs.size(), 1u);
    EXPECT_TRUE(arc.say.fit.out.refs.empty());
    for (std::size_t k = 0; k < arc.in.rows.size(); ++k)
        EXPECT_NEAR(arc.say.fit.left_m[k], arc.in.rows[k].sat == "G05" ? 0.48 : 0.0, 1e-9) << arc.in.rows[k].sat;

    StationMoveReading ref = readingUnder(kMove, {{"E01", 0.48}});
    stationMoveTakeBlock(ref, kMove, 12.0, 4.7);
    EXPECT_EQ(ref.say.fit.out.refs, std::set<std::string>{"E01"});
    for (const double left : ref.say.fit.left_m) EXPECT_NEAR(left, 0.0, 1e-9);
}

TEST(StationMoveBlockTake, AHeldDisplacementIsNotRead) {
    const StationMoveReading r = readingUnder(kMove, {});
    const StationMoveFit own = stationMoveFit(r.in), held = stationMoveFitAt(r.in, Eigen::Vector3d::Zero());
    EXPECT_LT((own.d - kMove).norm(), 1e-6);
    EXPECT_EQ(held.d, Eigen::Vector3d::Zero());
    EXPECT_EQ(held.dof, own.dof + 3);
    EXPECT_GT(held.left_sum, 10.0) << "at rest the move is left in the values";
}

TEST(StationMoveBlockLoader, OffByDefaultTheKnobAndTheRefusals) {
    const auto loaded = [](const std::string& tag, const Edit& edit, GnssConfig& cfg) {
        LogManager log;
        return loadMove("block_" + tag, edit, cfg, log);
    };
    GnssConfig plain, on, off;
    ASSERT_TRUE(loaded("plain", kOn, plain));
    EXPECT_FALSE(plain.getNetworkConfig().station_open->move_block);
    ASSERT_TRUE(loaded("on", blockKeys(true), on));
    EXPECT_TRUE(NetworkKnobs::snapshot(on, on.getNetworkConfig()).open_move_block);
    ASSERT_TRUE(loaded("off", blockKeys(false), off));
    EXPECT_FALSE(NetworkKnobs::snapshot(off, off.getNetworkConfig()).open_move_block);

    const auto refused = [&](const std::string& tag, const Edit& then) {
        GnssConfig cfg;
        return !loaded(tag, [&](nlohmann::json& j) { blockKeys(true)(j); then(j); }, cfg);
    };
    EXPECT_FALSE(refused("as_is", kOn));
    EXPECT_TRUE(refused("no_route_d", with("station_open_move", false)));
    EXPECT_TRUE(refused("no_values", [](nlohmann::json& j) { j["network"]["ring_fix"]["network_stop_test_stations"] = false; }));
    EXPECT_TRUE(refused("no_wet_delay", [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_wet_delay"] = false; }));
}
