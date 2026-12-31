/**
 * @file test_station_move_place.cpp
 * @brief Stations opened about the places that a field gives them, and the judge of that reading (network/slip/StationMovePlace.hpp;
 *        network.station_open_field_place).
 *
 * Twelve stations 60 to 250 km apart with real slip detectors and an hour without an epoch, as in test_station_move_field.cpp.
 *   - the count: over a multiple of the stated sigma, a share of the stations read, those beside the field or alone never;
 *   - the shape: the common part out, one station far off capped; the judge: old, given, undecided, too few stations;
 *   - nine of twelve moved: every station opened about its new place, without the floor, nobody held; under the share: as without the key;
 *   - the judge in the run: asked at its times and once at each, keeps a right reading, gives back a wrong one planted by network.inject,
 *     stays undecided; who takes no part; a reading overtaken by a new one;
 *   - a give-back hands the whole frame back: the unread stations go back too, seen or not; one opened for a reason of its own leaves the
 *     frame or waits, and enters after the last one that went back; so does one away since an earlier stop; one read while still open from an
 *     earlier stop goes back at the sigma its place had then, after a restart too;
 *   - one station held: the least moved in its stated sigmas, if it is under the limit; the others opened;
 *   - a station that could not be read is opened about its old place, and its opening waits until it is seen again;
 *   - the floor still holds for route D's own stations beside them;
 *   - the saved state keeps the question, and the judge answers it after a restart;
 *   - the key off: nothing; the loader: the defaults and the refusals.
 */
#include "network/slip/StationMovePlace.hpp"

#include "../support/StationMoveNet.hpp"

#include "config/StationOpenConfig.hpp"
#include "network/carry/Inject.hpp"
#include "network/ar/RingFix.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/slip/StationMoveField.hpp"
#include "network/state/StationPositionMemory.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test::station_move;

namespace {

using Say = std::map<std::string, long long>;

/// The unit that forms the values over a stop, the field's key and the key under test.
Edit placeKeys(bool on) {
    return [on](nlohmann::json& j) {
        nlohmann::json& n = j["network"];
        n["stop_windup_walk"] = true;
        n["ring_fix"]["network_stop_s"] = 300.0;
        n["ring_fix"]["network_stop_test_level"] = 0.001;
        n["ring_fix"]["network_stop_test_stations"] = true;
        n["cycle_slip"]["if_phase_td_wet_delay"] = true;
        n["station_open_move_field"] = true;
        n["station_open_field_place"] = on;
    };
}

/// Twelve stations in four columns of three, under 100 km from the next.
std::vector<Eigen::Vector3d> region() {
    std::vector<Eigen::Vector3d> out;
    for (int i = 0; i < 12; ++i) out.push_back(placeAt(43.0 + 0.7 * (i % 3), -123.0 + 0.9 * (i / 3)));
    return out;
}

const Eigen::Vector3d kMove(0.070, -0.060, 0.010);

Moves firstMoved(int count) {
    Moves m;
    for (int i = 0; i < count; ++i) m[i] = kMove;
    return m;
}

void quietThenStop(MoveNet& n, const Moves& moves) {
    for (int k = 0; k < 3; ++k) n.epoch();
    n.stop(moves);
}

/// The reading of a stop is falsified as a network.inject event does it.
void plant(MoveNet& n, int station, const Eigen::Vector3d& d) {
    NetworkInjectState& inject = n.fx->ctx().inject;
    NetworkInjectEvent e;
    e.kind    = "field_misread";
    e.station = "STA" + std::to_string(station);
    inject.armed = true;
    inject.field_misread_now.push_back({e.station, {d.x(), d.y(), d.z()}, 0.0095, inject.events.size()});
    inject.events.push_back(e);
    inject.n_applied.push_back(0);
    inject.onset_logged.push_back(false);
    inject.release_logged.push_back(false);
}

/// A wrong field where nothing moved: 7 cm at the first column, less with each.
const double kWrong[4] = {0.07, 0.05, 0.02, 0.0};
void stopWithAWrongField(MoveNet& n) {
    for (int k = 0; k < 3; ++k) n.epoch();
    for (int i = 0; i < 12; ++i) plant(n, i, {kWrong[i / 3], 0.0, 0.0});
    n.stop();
}

/// Every station stands at the share @p at of the way from its old place to the given one, and off by the common @p shift.
void standAt(MoveNet& n, double at, double shift = 0.0) {
    for (int i = 0; i < n.n_stations; ++i) {
        net::StationPositionCarry& pc = n.pos(i);
        if (!pc.opening || !pc.opening->given) continue;
        const net::StationPositionGiven& g = *pc.opening->given;
        for (std::size_t a = 0; a < 3; ++a) pc.enu[a]->value_abs = g.old_enu[a] + at * g.move_enu[a] + shift;
    }
}

void judgeAt(MoveNet& n, double minutes) {
    networkStationPlaceJudge(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s + 60.0 * minutes);
}
/// Epoch by epoch, half a minute each, from the last one the judge has counted to @p minutes after the stop.
void judgeAfter(MoveNet& n, double minutes) {
    double from = 0.0;
    for (int i = 0; i < n.n_stations; ++i)
        if (const auto& o = n.pos(i).opening; o && o->given && o->given->pending) from = std::max(from, (o->given->last_s - n.now_s) / 60.0);
    for (double t = from + 0.5; t < minutes - 1e-6; t += 0.5) judgeAt(n, t);
    judgeAt(n, minutes);
}

FieldStationRead readAs(int station, FieldStationVerdict v, double east, double sigma) {
    FieldStationRead s;
    s.station = station;
    s.verdict = v;
    s.move = Eigen::Vector3d(east, 0.0, 0.0);
    s.sigma_across_m = sigma;
    return s;
}

}  // namespace

TEST(StationMovePlace, AStationCountsOverAMultipleOfItsStatedSigmaAndTheShareIsOfTheNetwork) {
    using V = FieldStationVerdict;
    FieldReading r;
    r.verdict = FieldVerdict::Moved;
    r.read = {readAs(0, V::Moved, 0.05, 0.010),  readAs(1, V::Between, 0.017, 0.010), readAs(2, V::Between, 0.017, 0.012),
              readAs(3, V::AtRest, 0.001, 0.010), readAs(4, V::Alone, 0.50, 0.0)};
    const FieldPlaceCount c = fieldPlaceCount(r, 1.6, 0.40, static_cast<int>(r.read.size()));
    EXPECT_EQ(c.read, 5);
    EXPECT_EQ(c.moved, 2) << "17 mm is over 1.6 times 10 mm and under 1.6 times 12 mm; the one alone never counts";
    EXPECT_EQ(c.needed, 2);
    EXPECT_TRUE(c.acts);
    EXPECT_FALSE(fieldPlaceCount(r, 1.8, 0.40, static_cast<int>(r.read.size())).acts);
    EXPECT_FALSE(fieldPlaceCount(r, 1.6, 0.41, static_cast<int>(r.read.size())).acts);
    r.verdict = FieldVerdict::Satellites;
    EXPECT_FALSE(fieldPlaceCount(r, 1.6, 0.40, static_cast<int>(r.read.size())).acts);
    EXPECT_FALSE(fieldPlaceCount(FieldReading{}, 1.6, 0.40, 0).acts);
    FieldReading of45;
    of45.verdict = FieldVerdict::Moved;
    for (int i = 0; i < 45; ++i) of45.read.push_back(readAs(i, V::Moved, i < 18 ? 0.05 : 0.0, 0.010));
    EXPECT_EQ(fieldPlaceCount(of45, 1.6, 0.40, static_cast<int>(of45.read.size())).needed, 18) << "a share that is a whole number is not rounded up";
    EXPECT_TRUE(fieldPlaceCount(of45, 1.6, 0.40, static_cast<int>(of45.read.size())).acts);
}

TEST(StationMovePlace, StationsThatCouldNotBeReadCountInTheShare) {
    const auto of44 = [](int read, int over) {
        FieldReading r;
        r.verdict = FieldVerdict::Moved;
        for (int i = 0; i < read; ++i) r.read.push_back(readAs(i, FieldStationVerdict::Moved, i < over ? 0.05 : 0.0, 0.010));
        return fieldPlaceCount(r, 1.6, 0.40, 44);
    };
    const FieldPlaceCount few = of44(17, 14);   // a natural stop of three hours: over 40 % of the 17 read, and nobody had moved
    EXPECT_EQ(few.needed, 18);
    EXPECT_EQ(few.read, 17);
    EXPECT_FALSE(few.acts);
    EXPECT_EQ(few.needed_of_read, 7);
    EXPECT_TRUE(few.unconfirmed) << "wide among those read, not in the network";
    EXPECT_TRUE(of44(17, 7).unconfirmed);
    EXPECT_FALSE(of44(17, 6).unconfirmed) << "a local move";
    EXPECT_FALSE(of44(17, 6).acts);
    EXPECT_FALSE(of44(44, 17).unconfirmed) << "everybody read: one count";
    EXPECT_FALSE(of44(44, 30).unconfirmed);
    EXPECT_TRUE(of44(44, 30).acts);
    EXPECT_TRUE(of44(30, 30).acts) << "unread stations do not forbid it";
    EXPECT_TRUE(of44(18, 18).acts);
}

namespace {

/// Eight stations of twelve can be read over the stop, and the first @p count of them moved.
void stopWithEightRead(MoveNet& n, int count) {
    for (int k = 0; k < 3; ++k) n.epoch();
    for (const auto* sats : {&kGps, &kGal})
        for (const Sat& s : *sats)
            for (const int i : {8, 9, 10, 11}) n.unseen.insert({i, s.id});
    n.stop(firstMoved(count));
}

Edit withShare(double share) {
    return [share](nlohmann::json& j) { placeKeys(true)(j); j["network"]["station_open_field_place_share"] = share; };
}

int openStations(MoveNet& n) {
    int c = 0;
    for (int i = 0; i < 12; ++i) c += n.pos(i).opening ? 1 : 0;
    return c;
}

}  // namespace

TEST(StationMovePlace, AWideReadingThatTheNetworkCannotConfirmOpensNobody) {
    MoveNet n("place_few_read", withShare(0.375), region()), off("place_few_read_off", placeKeys(false), region());
    MoveNet today("place_few_read_today", [](nlohmann::json& j) { placeKeys(false)(j); j["network"]["station_open_move_field"] = false; }, region());
    for (MoveNet* m : {&n, &off, &today}) stopWithEightRead(*m, 3);   // three of the eight read are enough of those, five are needed of the twelve
    EXPECT_EQ(n.count().place_stops, 1);
    EXPECT_EQ(n.count().place_acted, 0);
    EXPECT_EQ(n.rows({"field_place,", ",unconfirmed,", "read=8;of=12;over_the_limit=3;needed=5;needed_of_read=3;"}), 1);
    EXPECT_EQ(n.count().place_unconfirmed, 1);
    EXPECT_EQ(n.count().field_opened, 0);
    EXPECT_GT(off.count().field_opened, 0) << "the field alone opens on the same reading";
    EXPECT_GT(openStations(today), 0) << "route D reads these by their own values";
    for (int i = 0; i < 12; ++i) {
        ASSERT_EQ(n.pos(i).opening.has_value(), today.pos(i).opening.has_value()) << i << ": as without the field";
        if (!n.pos(i).opening) continue;
        EXPECT_FALSE(n.pos(i).opening->given) << i;
        EXPECT_DOUBLE_EQ(n.pos(i).opening->stat, today.pos(i).opening->stat) << i << ": by its own reading";
    }
}

TEST(StationMovePlace, AReadingUnderBothSharesOpensItsStationsAsWithoutTheKey) {
    MoveNet n("place_local", placeKeys(true), region()), off("place_local_off", placeKeys(false), region());
    for (MoveNet* m : {&n, &off}) stopWithEightRead(*m, 3);
    EXPECT_EQ(n.rows({"field_place,", ",too_few,", "over_the_limit=3;needed=5;needed_of_read=4;"}), 1);
    EXPECT_EQ(n.count().place_unconfirmed, 0);
    EXPECT_GT(n.count().field_opened, 0);
    for (int i = 0; i < 12; ++i) EXPECT_EQ(n.pos(i).opening.has_value(), off.pos(i).opening.has_value()) << i;
}

TEST(StationMovePlace, AReadingOverTheShareOfTheNetworkActsWithStationsUnread) {
    MoveNet n("place_wide", withShare(0.25), region());
    stopWithEightRead(n, 3);
    EXPECT_EQ(n.rows({"field_place,", ",acts,", "read=8;of=12;over_the_limit=3;needed=3;needed_of_read=2;"}), 1);
    EXPECT_EQ(n.count().place_unconfirmed, 0);
    EXPECT_EQ(openStations(n), 12);
    EXPECT_EQ(n.count().place_unread, 4);
}

TEST(StationMovePlace, OnlyAStationThatTheFieldBearsHasAPlace) {
    using V = FieldStationVerdict;
    for (const V v : {V::Moved, V::Between, V::AtRest}) EXPECT_TRUE(fieldPlaceOf(readAs(0, v, 0.05, 0.010)).known);
    for (const V v : {V::MovedBeside, V::Alone}) EXPECT_FALSE(fieldPlaceOf(readAs(0, v, 0.05, 0.010)).known);
    EXPECT_FALSE(fieldPlaceOf(readAs(0, V::Moved, 0.05, 0.0)).known);
}

TEST(StationMovePlace, TheShapeHasTheCommonPartOutAndOneStationDoesNotDecide) {
    std::vector<Eigen::Vector2d> off(9, Eigen::Vector2d(0.020, -0.010));
    EXPECT_NEAR(placeShape(off).rms_m, 0.0, 1e-12);
    EXPECT_NEAR(placeShape(off).common.x(), 0.020, 1e-12);
    off[0] += Eigen::Vector2d(3.0, 0.0);
    EXPECT_NEAR(placeShape(off).rms_m, kPlaceShapeCapM / 3.0, 1e-12);
    EXPECT_NEAR(placeShape(off).common.x(), 0.020, 1e-12);
    EXPECT_EQ(placeShape({}).rms_m, 0.0);
}

TEST(StationMovePlace, TheJudgeDecidesByTheMarginAndNotUnderEightStations) {
    const auto spread = [](int n, double size) {   // half to the east, half to the west, one in the middle
        std::vector<Eigen::Vector2d> out;
        for (int i = 0; i < n; ++i) out.emplace_back(i == 0 ? 0.0 : i % 2 ? size : -size, 0.0);
        return out;
    };
    const auto ask = [&](int n, double old_m, double given_m) { return placeJudge(spread(n, old_m), spread(n, given_m), std::vector<double>(static_cast<std::size_t>(n), 0.010), 0.50); };
    EXPECT_EQ(ask(9, 0.005, 0.020).verdict, PlaceVerdict::Old);
    EXPECT_EQ(ask(9, 0.020, 0.005).verdict, PlaceVerdict::Given);
    EXPECT_EQ(ask(9, 0.0100, 0.0105).verdict, PlaceVerdict::Undecided);
    EXPECT_EQ(ask(7, 0.005, 0.020).verdict, PlaceVerdict::Undecided);
    const PlaceJudgement j = ask(9, 0.005, 0.020);
    EXPECT_NEAR(j.noise_m, 0.010 * std::sqrt(2.0), 1e-12);
    EXPECT_NEAR(j.lead, (4e-4 - 0.25e-4) * (8.0 / 9.0) / 2e-4, 1e-9);
}

TEST(StationMovePlace, WhereMostMovedEveryStationIsOpenedAboutItsNewPlaceAndNobodyIsHeld) {
    MoveNet n("place_most", placeKeys(true), region());
    quietThenStop(n, firstMoved(9));   // the frame's floor would let six leave
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.place_stops, 1);
    EXPECT_EQ(c.place_acted, 1);
    EXPECT_EQ(c.place_opened, 12);
    EXPECT_EQ(c.place_opened_loose + c.place_refused, 0);
    EXPECT_EQ(c.field_stood_back, 0);
    EXPECT_EQ(c.opened_d, 12);
    for (int i = 0; i < 12; ++i) {
        const net::StationPositionCarry& pc = n.pos(i);
        ASSERT_TRUE(pc.opening && pc.opening->given) << i;
        const net::StationPositionGiven& g = *pc.opening->given;
        EXPECT_TRUE(g.pending);
        EXPECT_GT(g.sigma_across_m, 0.0);
        EXPECT_DOUBLE_EQ(pc.opening->sigma_h_m, g.sigma_across_m);
        EXPECT_DOUBLE_EQ(pc.opening->sigma_u_m, kPlaceSigmaUpM);
        for (std::size_t a = 0; a < 3; ++a) {
            EXPECT_DOUBLE_EQ(g.old_enu[a], 0.001);
            EXPECT_DOUBLE_EQ(pc.enu[a]->value_abs, 0.001 + g.move_enu[a]);
            EXPECT_DOUBLE_EQ(pc.enu[a]->var, 1e-6) << "the opening's variance is added by the next block";
        }
        const Eigen::Vector2d truth = i < 9 ? Eigen::Vector2d(kMove.head<2>()) : Eigen::Vector2d(0.0, 0.0);
        EXPECT_LT((Eigen::Vector2d(g.move_enu[0], g.move_enu[1]) - truth).norm(), 0.03) << i;
    }
    EXPECT_TRUE(n.slipped.empty()) << "no arc is restarted";
    EXPECT_EQ(n.response().b_first_ep, -1) << "route B's window is not started";
    EXPECT_EQ(n.rows({"field_place,", ",acts,", "read=12;"}), 1);
    EXPECT_EQ(n.rows({"field_place_open", ",place,"}), 12);
    EXPECT_EQ(n.rows({"field_stands_back"}), 0);
}

TEST(StationMovePlace, TheOneHeldIsTheLeastMovedInItsStatedSigmasAndUnderTheLimit) {
    using V = FieldStationVerdict;
    FieldReading r;
    r.verdict = FieldVerdict::Moved;
    r.read = {readAs(0, V::Moved, 0.050, 0.010), readAs(1, V::AtRest, 0.004, 0.010), readAs(2, V::AtRest, 0.005, 0.020), readAs(3, V::Alone, 0.0, 0.0)};
    const auto all = [](int) { return true; };
    EXPECT_EQ(fieldPlaceLeastMoved(r, 1.6, all), 2) << "5 mm over 20 mm is less than 4 over 10; the one alone has no estimate";
    EXPECT_EQ(fieldPlaceLeastMoved(r, 1.6, [](int k) { return k != 2; }), 1);
    EXPECT_EQ(fieldPlaceLeastMoved(r, 1.6, [](int k) { return k == 0; }), -1) << "over the limit";
    EXPECT_EQ(fieldPlaceLeastMoved(FieldReading{}, 1.6, all), -1);
}

TEST(StationMovePlace, WithTheKeyForItOneStationStaysHeldAndTheOthersAreOpened) {
    MoveNet n("place_hold", [](nlohmann::json& j) { placeKeys(true)(j); j["network"]["station_open_field_place_hold_one"] = true; }, region());
    quietThenStop(n, firstMoved(9));
    EXPECT_EQ(n.count().place_opened, 11);
    EXPECT_EQ(n.count().place_held, 1);
    int held = -1;
    for (int i = 0; i < 12; ++i)
        if (!n.pos(i).opening) held = i;
    ASSERT_GE(held, 9) << "one that did not move";
    EXPECT_DOUBLE_EQ(n.pos(held).enu[0]->value_abs, 0.001);
    EXPECT_EQ(n.rows({"field_place_held", "STA" + std::to_string(held) + ",", ",hold,"}), 1);
    standAt(n, 0.0);
    judgeAfter(n, 30.0);
    EXPECT_EQ(n.count().place_back, 11) << "the one held stands at its old place";
}

TEST(StationMovePlace, AStationThatCouldNotBeReadIsOpenedAboutItsOldPlaceAndWaitsUntilItIsSeen) {
    MoveNet n("place_unread", placeKeys(true), region());
    for (int k = 0; k < 3; ++k) n.epoch();
    for (const auto* sats : {&kGps, &kGal})
        for (const Sat& s : *sats) n.unseen.insert({11, s.id});
    n.stop(firstMoved(9));
    const StationOpenCounters& c = n.count();
    EXPECT_EQ(c.place_opened, 11);
    EXPECT_EQ(c.place_unread, 1);
    EXPECT_EQ(c.place_opened_loose, 0);
    EXPECT_EQ(n.rows({"field_place_open", "STA11,", ",unread,"}), 1);
    net::StationPositionCarry& pc = n.pos(11);
    ASSERT_TRUE(pc.opening && pc.opening->given);
    EXPECT_FALSE(pc.opening->given->placed);
    EXPECT_FALSE(pc.opening->given->pending);
    EXPECT_DOUBLE_EQ(pc.opening->sigma_h_m, 0.20);
    EXPECT_DOUBLE_EQ(pc.enu[0]->value_abs, 0.001);
    EXPECT_EQ(n.response().b_first_ep, -1);

    // Three hours without it: the opening still stands when it comes back, and its variance is added once.
    const double left_s = pc.enu[0]->last_seen_s, stop_s = n.now_s;
    const auto afterSolve = [&](double at_s) {
        n.fx->ep().clock.pl_now_s = at_s;
        networkStationOpenAfterSolve(n.fx->run(), n.fx->ep());
    };
    for (double t = 0.0; t <= 10800.0; t += 30.0) afterSolve(stop_s + t);
    EXPECT_DOUBLE_EQ(pc.opening->open_s, stop_s + 10800.0);
    EXPECT_LT(pc.opening->joined_s, 0.0);
    const double back_s = stop_s + 10830.0;
    EXPECT_NEAR(stationPositionOpeningVar(n.fx->ctx().knobs, &pc, "STA11", 0, left_s, back_s), 0.04, 1e-12);
    EXPECT_DOUBLE_EQ(stationPositionStationBirthSigma(n.fx->ctx().knobs, &pc, "STA11", 0, back_s), 0.20);
    for (std::size_t a = 0; a < 3; ++a) pc.enu[a]->last_seen_s = back_s;
    afterSolve(back_s);
    afterSolve(back_s + 30.0);
    EXPECT_DOUBLE_EQ(pc.opening->open_s, stop_s + 10800.0) << "seen: its time runs";
}

TEST(StationMovePlace, UnderTheShareTheFieldAnswersAsWithoutTheKey) {
    MoveNet on("place_few", [](nlohmann::json& j) { placeKeys(true)(j); j["network"]["station_open_field_place_share"] = 1.0; }, region());
    MoveNet off("place_few_off", placeKeys(false), region());
    for (MoveNet* n : {&on, &off}) quietThenStop(*n, firstMoved(3));
    EXPECT_EQ(on.count().place_stops, 1);
    EXPECT_EQ(on.count().place_acted, 0);
    EXPECT_EQ(on.rows({"field_place,", ",too_few,"}), 1);
    EXPECT_EQ(on.count().field_opened, off.count().field_opened);
    EXPECT_GE(off.count().field_opened, 3);
    for (int i = 0; i < 12; ++i) {
        EXPECT_EQ(on.pos(i).opening.has_value(), off.pos(i).opening.has_value()) << i;
        EXPECT_DOUBLE_EQ(on.pos(i).enu[0]->value_abs, off.pos(i).enu[0]->value_abs);
        if (on.pos(i).opening) EXPECT_FALSE(on.pos(i).opening->given.has_value());
    }
    judgeAfter(on, 60.0);
    EXPECT_TRUE(on.count().place_judged.empty()) << "nothing to ask";
}

TEST(StationMovePlace, WithTheKeyOffNothingOfItIsReadOrWritten) {
    MoveNet n("place_off", placeKeys(false), region());
    quietThenStop(n, firstMoved(9));
    judgeAfter(n, 30.0);
    EXPECT_EQ(n.count().place_stops, 0);
    EXPECT_EQ(n.count().field_stood_back, 1);
    EXPECT_EQ(n.rows({"field_place"}) + n.rows({"field_judge"}), 0);
}

TEST(StationMovePlace, TheJudgeKeepsAReadingThatTheNetworkBears) {
    MoveNet n("place_keep", placeKeys(true), region());
    quietThenStop(n, firstMoved(9));
    judgeAfter(n, 29.9);
    EXPECT_TRUE(n.count().place_judged.empty()) << "not before its first time";
    standAt(n, 1.0, 0.012);
    judgeAfter(n, 30.0);
    judgeAfter(n, 45.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"ask_again", 2}})) << "an early lead closes nothing";
    judgeAfter(n, 60.0);
    judgeAfter(n, 90.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"ask_again", 2}, {"keep", 1}})) << "said once, at the last time";
    EXPECT_EQ(n.count().place_back, 0);
    EXPECT_FALSE(n.pos(0).opening->given->pending);
    EXPECT_NEAR(n.pos(0).enu[0]->value_abs, n.pos(0).opening->given->old_enu[0] + n.pos(0).opening->given->move_enu[0] + 0.012, 1e-12);
    EXPECT_EQ(n.rows({"field_judge", ",keep,", "stations=12;left_out=0;minutes=60.0;stopped_min=0.0;asked=3/3;"}), 1);
}

TEST(StationMovePlace, AWrongFieldPlantedWhereNothingMovedIsGivenBack) {
    MoveNet n("place_back", placeKeys(true), region());
    stopWithAWrongField(n);
    ASSERT_EQ(n.count().place_opened, 12);
    EXPECT_EQ(n.count().field_verdicts, (Say{{"moved", 1}}));
    EXPECT_NEAR(n.pos(0).enu[0]->value_abs, 0.071, 1e-12);
    EXPECT_EQ(n.rows({"INJECT", "field_misread", "was_read=0"}), 12);
    EXPECT_EQ(networkInjectRunEnd(n.fx->ctx(), n.log), 0) << "every planted event fired";
    standAt(n, 0.0, 0.020);   // the integers drew the shape back; the whole network stands 2 cm off
    judgeAfter(n, 30.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"give_back", 1}}));
    EXPECT_EQ(n.count().place_back, 12);
    for (int i = 0; i < 12; ++i) {
        const net::StationPositionCarry& pc = n.pos(i);
        for (std::size_t a = 0; a < 3; ++a) EXPECT_DOUBLE_EQ(pc.enu[a]->value_abs, 0.001) << i;
        ASSERT_TRUE(pc.opening && pc.opening->given);
        EXPECT_DOUBLE_EQ(pc.opening->open_s, n.now_s + 1800.0);
        EXPECT_DOUBLE_EQ(pc.opening->sigma_h_m, 0.003) << "the prior's own";
        EXPECT_DOUBLE_EQ(pc.opening->sigma_u_m, 0.010);
        EXPECT_LT(pc.opening->joined_s, 0.0);
        EXPECT_TRUE(pc.opening->given->back);
        EXPECT_FALSE(pc.opening->given->pending);
        EXPECT_EQ(pc.opening->count, 2);
    }
    EXPECT_EQ(n.rows({"field_judge", ",give_back,"}), 1);
    EXPECT_EQ(n.rows({"field_place_back", ",back,"}), 12);
    judgeAfter(n, 60.0);
    EXPECT_EQ(n.count().place_back, 12) << "once";
}

TEST(StationMovePlace, AnAddedErrorMovesTheEstimateOfAStationThatWasRead) {
    MoveNet with_it("place_error", placeKeys(true), region()), without("place_no_error", placeKeys(true), region());
    for (MoveNet* n : {&with_it, &without}) for (int k = 0; k < 3; ++k) n->epoch();
    plant(with_it, 4, {0.0, 0.040, 0.0});
    plant(with_it, 99, {0.0, 0.040, 0.0});   // not in the network
    for (MoveNet* n : {&with_it, &without}) n->stop(firstMoved(9));
    EXPECT_NEAR(with_it.pos(4).opening->given->move_enu[1] - without.pos(4).opening->given->move_enu[1], 0.040, 1e-12);
    EXPECT_DOUBLE_EQ(with_it.pos(5).opening->given->move_enu[1], without.pos(5).opening->given->move_enu[1]);
    EXPECT_EQ(with_it.rows({"INJECT", "field_misread", "was_read=1"}), 1);
    EXPECT_EQ(networkInjectRunEnd(with_it.fx->ctx(), with_it.log), 1) << "the one without a station did not fire";
}

TEST(StationMovePlace, UndecidedItAsksAgainAndAtTheLastTimeTheGivenPlacesStand) {
    MoveNet n("place_undecided", placeKeys(true), region());
    stopWithAWrongField(n);
    standAt(n, 0.5);
    judgeAfter(n, 30.0);
    judgeAfter(n, 30.5);
    EXPECT_EQ(n.count().place_judged, (Say{{"ask_again", 1}})) << "once at each time";
    judgeAfter(n, 45.0);
    EXPECT_TRUE(n.pos(0).opening->given->pending);
    judgeAfter(n, 60.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"ask_again", 2}, {"undecided", 1}}));
    EXPECT_FALSE(n.pos(0).opening->given->pending);
    EXPECT_EQ(n.count().place_back, 0);
    EXPECT_EQ(n.rows({"field_judge", ",undecided,", "asked=3/3;"}), 1);
}

TEST(StationMovePlace, AWrongFieldThatLooksRightEarlyStillGoesBack) {
    MoveNet n("place_second_time", placeKeys(true), region());
    stopWithAWrongField(n);
    standAt(n, 1.0);
    judgeAfter(n, 30.0);
    EXPECT_EQ(n.rows({"field_judge", ",ask_again,", "lead=-"}), 1);
    standAt(n, 0.1);
    judgeAfter(n, 45.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"ask_again", 1}, {"give_back", 1}}));
    EXPECT_EQ(n.count().place_back, 12);
}

TEST(StationMovePlace, AFurtherStopDefersTheJudgesTimes) {
    MoveNet n("place_deferred", placeKeys(true), region());
    stopWithAWrongField(n);
    standAt(n, 1.0);
    judgeAfter(n, 20.0);
    judgeAt(n, 85.0);   // the first epoch after 65 minutes without one, past every time by the clock
    judgeAt(n, 94.5);
    EXPECT_TRUE(n.count().place_judged.empty()) << "20 minutes with data, then 9.5 more in one step over the bound";
    judgeAfter(n, 100.0);
    EXPECT_TRUE(n.count().place_judged.empty());
    standAt(n, 0.0);
    judgeAfter(n, 105.0);
    EXPECT_EQ(n.count().place_judged, (Say{{"give_back", 1}})) << "30 minutes with data: 20, and 10 after the second gap";
    EXPECT_EQ(n.rows({"field_judge", ",give_back,", "minutes=30.0;stopped_min=74.5;asked=1/3;"}), 1);
}

TEST(StationMovePlace, AStationOutOfReachOrWithTooFewSatellitesIsUnreadAndOpened) {
    std::vector<Eigen::Vector3d> places = region();
    places.push_back(placeAt(20.0, 60.0));   // far from everybody, with every satellite
    MoveNet n("place_unread_ways", placeKeys(true), places);
    for (int k = 0; k < 3; ++k) n.epoch();
    for (const auto* sats : {&kGps, &kGal})   // station 10 sees two satellites of one constellation afterwards, station 11 none
        for (const Sat& s : *sats) {
            n.unseen.insert({11, s.id});
            if (std::string(s.id) != "G01" && std::string(s.id) != "G02") n.unseen.insert({10, s.id});
        }
    n.stop(firstMoved(9));
    EXPECT_EQ(n.count().place_acted, 1);
    EXPECT_EQ(n.count().place_opened, 10);
    EXPECT_EQ(n.count().place_unread, 3);
    for (const int i : {10, 11, 12}) {
        const net::StationPositionCarry& pc = n.pos(i);
        ASSERT_TRUE(pc.opening && pc.opening->given) << i;
        EXPECT_FALSE(pc.opening->given->placed) << i;
        EXPECT_DOUBLE_EQ(pc.opening->sigma_h_m, 0.20) << i;
        EXPECT_DOUBLE_EQ(pc.enu[0]->value_abs, 0.001) << i;
        EXPECT_EQ(n.rows({"field_place_open", "STA" + std::to_string(i) + ",", ",unread,"}), 1) << i;
    }
}

TEST(StationMovePlace, AStationOpenedAgainRebornOrOutTakesNoPartAndIsLeft) {
    MoveNet n("place_left_out", placeKeys(true), region());
    stopWithAWrongField(n);
    standAt(n, 0.0);
    n.pos(0).opening->given.reset();   // opened again by another event
    n.pos(1).reborn_s = n.now_s + 600.0;
    net::put(n.fx->ctx().entities.stations, StationId{2}, &net::StationState::verdict).state = net::StationVerdictState::Out;
    const double at1 = n.pos(1).opening->open_s, at2 = n.pos(2).opening->open_s;
    judgeAfter(n, 30.0);
    EXPECT_EQ(n.count().place_back, 9);
    EXPECT_EQ(n.rows({"field_judge", ",give_back,", "stations=9;left_out=2;"}), 1);
    EXPECT_DOUBLE_EQ(n.pos(1).opening->open_s, at1);
    EXPECT_DOUBLE_EQ(n.pos(2).opening->open_s, at2);
    EXPECT_FALSE(n.pos(1).opening->given->pending) << "nobody waits after the decision";
}

namespace {

/// The response after the solve, every five minutes from @p from to @p to minutes after the stop, each station seen and at rest.
void settle(MoveNet& n, double from, double to) {
    for (double t = from; t <= to + 1e-6; t += 5.0) {
        const double at_s = n.now_s + 60.0 * t;
        for (int i = 0; i < n.n_stations; ++i)
            for (auto& e : n.pos(i).enu) e->last_seen_s = at_s;
        n.fx->ep().clock.pl_now_s = at_s;
        networkStationOpenAfterSolve(n.fx->run(), n.fx->ep());
    }
}

/// Two stations of twelve could not be read; both openings about their old places are loose (7 cm).  With @p own route D had read them as
/// moved by themselves.
void stopWithTwoUnread(MoveNet& n, bool wrong, bool own = false) {
    for (int k = 0; k < 3; ++k) n.epoch();
    for (const auto* sats : {&kGps, &kGal})
        for (const Sat& s : *sats)
            for (const int i : {10, 11}) n.unseen.insert({i, s.id});
    if (wrong) {
        for (int i = 0; i < 12; ++i) plant(n, i, {kWrong[i / 3], 0.0, 0.0});
        n.stop();
    } else {
        n.stop(firstMoved(9));
    }
    for (const int i : {10, 11}) {
        ASSERT_TRUE(n.pos(i).opening && n.pos(i).opening->given && !n.pos(i).opening->given->placed) << i;
        EXPECT_DOUBLE_EQ(n.pos(i).opening->stat, 0.0) << i;
        if (own) n.pos(i).opening->stat = 8.0;
        for (auto& e : n.pos(i).enu) {
            e->value_abs = 0.12;
            e->var = 0.07 * 0.07;
        }
    }
}

bool holdsTheFrame(MoveNet& n, int i, double minutes) {
    const double at_s = n.now_s + 60.0 * minutes;
    return stationPositionPull(n.fx->ctx().knobs, &n.pos(i), "STA" + std::to_string(i), at_s, n.pos(i).enu[0]->last_seen_s).in_frame_set;
}

}  // namespace

TEST(StationMovePlace, AGiveBackPutsTheUnreadStationsBackToo) {
    MoveNet n("place_unread_back", placeKeys(true), region());
    for (int k = 0; k < 3; ++k) n.epoch();
    const double old_m = n.pos(10).enu[0]->value_abs;
    MoveNet m("place_unread_back2", placeKeys(true), region());
    stopWithTwoUnread(m, true);
    const double known_m = m.pos(10).opening->given->sigma_across_m;
    ASSERT_GT(known_m, 0.0);
    ASSERT_LT(known_m, 0.07) << "the sigma before the opening, not the loose one";
    standAt(m, 0.0);
    for (const int i : {10, 11})
        for (auto& e : m.pos(i).enu) {
            e->value_abs = 0.12;
            e->coupling.resize(2);
            e->blk_idx = 3;
        }
    m.pos(10).opening->joined_s = m.now_s + 1500.0;   // in the frame since minute 25; station 11 is still open
    judgeAfter(m, 30.0);
    ASSERT_EQ(m.count().place_judged, (Say{{"give_back", 1}}));
    EXPECT_EQ(m.count().place_back, 12);
    EXPECT_EQ(m.count().place_back_unread, 2);
    EXPECT_EQ(m.count().place_rest_left + m.count().place_rest_waits, 0);
    EXPECT_EQ(m.rows({"field_place_back", ",back_unread,"}), 2);
    const double now_s = m.now_s + 1800.0;
    for (const int i : {10, 11}) {
        const net::StationPositionCarry& pc = m.pos(i);
        EXPECT_TRUE(stationPlaceWentBack(*pc.opening)) << i;
        EXPECT_DOUBLE_EQ(pc.opening->open_s, now_s) << i;
        EXPECT_LT(pc.opening->joined_s, 0.0) << i;
        for (std::size_t a = 0; a < 3; ++a) {
            EXPECT_DOUBLE_EQ(pc.enu[a]->value_abs, old_m) << i;
            EXPECT_TRUE(pc.enu[a]->coupling.empty());
            EXPECT_EQ(pc.enu[a]->blk_idx, -1);
        }
        const double prior = m.fx->ctx().knobs.pos_sigma_h_m;
        EXPECT_NEAR(stationPositionVarEff(m.fx->ctx().knobs, &pc, "STA" + std::to_string(i), 0, *pc.enu[0], now_s), known_m * known_m + prior * prior, 1e-9) << i;
        EXPECT_FALSE(holdsTheFrame(m, i, 30.0)) << i;
    }
    settle(m, 30.0, 75.0);
    EXPECT_EQ(m.count().place_back_rejoined, 12);
    for (int i = 0; i < 12; ++i) EXPECT_TRUE(holdsTheFrame(m, i, 75.0)) << i;
}

TEST(StationMovePlace, AStationThatGoesBackBeginsItsFloatsAnewAndKeepsItsHeldLinks) {
    MoveNet n("place_back_state", placeKeys(true), region());
    stopWithAWrongField(n);
    standAt(n, 0.0);
    // Station 0: G02 held, G03 an edge of the datum's tree as at station 1, the others floats; G09 has nothing carried;
    // E01 hangs from this station alone.
    net::ArcTable& arcs = n.fx->ctx().entities.arcs;
    for (const Sat& s : kGps)
        for (const std::string& sig : MoveNet::signals(s.id)) {
            net::ArcState& a = arcs[ArcId{StationId{0}, *SatId::parse(s.id), *SignalId::fromObsCode(System::GPS, sig)}];
            if (std::string(s.id) == "G03") a.eq34_prev_target = 7.0;
            if (std::string(s.id) != "G09") a.amb = LocalCarry{1.0, 1e-4, n.now_s};
        }
    for (const std::string& sig : MoveNet::signals("G03")) arcs[ArcId{StationId{1}, *SatId::parse("G03"), *SignalId::fromObsCode(System::GPS, sig)}].eq34_prev_target = 2.0;
    for (const std::string& sig : MoveNet::signals("E01")) arcs[ArcId{StationId{0}, *SatId::parse("E01"), *SignalId::fromObsCode(System::Galileo, sig)}].eq34_prev_target = 0.0;
    n.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    n.fx->ctx().carry.ring_fix->links[RingFixLinkId{0, "G02", "L1C", "L2W"}].held = true;
    n.fx->ctx().carry.ring_fix->links[RingFixLinkId{0, "G04", "L1C", "L2W"}].held = false;
    n.fx->ctx().carry.ring_fix->links[RingFixLinkId{1, "G05", "L1C", "L2W"}].held = true;   // another station's
    for (auto& e : n.pos(0).enu) {
        e->var = 0.019 * 0.019;   // as loose as the given place left it
        e->coupling.resize(2);
        e->blk_idx = 3;
    }
    net::put(n.fx->ctx().entities.stations, StationId{0}, &net::StationState::zwd) = LocalCarry{0.02, 3e-4, n.now_s};
    judgeAfter(n, 30.0);
    ASSERT_EQ(n.count().place_judged, (Say{{"give_back", 1}}));
    const net::StationPositionCarry& pc = n.pos(0);
    EXPECT_TRUE(pc.opening->restart);
    EXPECT_DOUBLE_EQ(std::sqrt(pc.enu[0]->var), 0.003) << "the prior's own";
    EXPECT_DOUBLE_EQ(std::sqrt(pc.enu[2]->var), 0.010);
    for (const auto& e : pc.enu) {
        EXPECT_TRUE(e->coupling.empty());
        EXPECT_EQ(e->blk_idx, -1);
    }
    const auto restart = [&n](RelevelEpochState& latch) {
        std::map<net::ArcTuple, RelevelPend> pend;
        PassABuffers pa(static_cast<std::size_t>(n.n_stations));
        const PassAView v{n.fx->ep().se, n.fx->ctx(), n.fx->traces(), n.cfg, n.log, 30.0, n.now_s + 1800.0, /*carry_warm=*/true,
                          n.fx->setup().stations, n.modeled, n.present, n.shared, n.slipped, n.qc, n.events.slip, n.n_stations, false, 1, true,
                          /*carry_invariant=*/true, false, false, n.fx->ctx().entities.arcs, n.fr, nullptr, /*i_lo=*/0, pa, false, n.drops};
        passAStationOpenRestartStage(v, &latch, pend);
    };
    RelevelEpochState latch;
    restart(latch);
    std::set<std::string> of0;
    for (const auto& [s, key] : latch.free_ambs)
        if (s == 0) of0.insert(key);
    std::set<std::string> want;
    for (const char* s : {"G01", "G04", "G05", "G06", "G07", "G08"})
        for (const char* sig : {"_L1C", "_L2W"}) want.insert(std::string(s) + sig);
    want.insert({"E01_L1C", "E01_L5Q"});
    EXPECT_EQ(of0, want);
    EXPECT_TRUE((n.fx->ctx().carry.ring_fix->links.at(RingFixLinkId{0, "G02", "L1C", "L2W"}).held));
    EXPECT_FALSE(n.pos(0).opening->restart);
    EXPECT_EQ(net::get(n.fx->ctx().entities.stations, StationId{0}, &net::StationState::zwd), nullptr) << "learned anew with the floats";
    EXPECT_EQ(n.rows({"pos_restart", "STA0,", "arcs=14;", "form=floats"}), 1);
    RelevelEpochState again;
    restart(again);
    EXPECT_TRUE(again.free_ambs.empty()) << "once";
}

TEST(StationMovePlace, AStationAwaySinceAnEarlierStopDoesNotGoBackToItsPlaceBeforeIt) {
    MoveNet n("place_two_stops", placeKeys(true), region());
    stopWithTwoUnread(n, /*wrong=*/false);   // a true stop; stations 10 and 11 are away
    ASSERT_EQ(n.count().place_unread, 2);
    const auto away = [&n] {
        for (auto& e : n.pos(11).enu) {   // what it carried before the first stop
            e->value_abs   = 0.001;
            e->var         = 1e-6;
            e->last_seen_s = n.pos(11).opening->open_s - 3630.0;
        }
    };
    n.pos(10).opening->joined_s = n.now_s + 30.0;   // station 10 came back and its opening ended; station 11 is still away
    for (int k = 0; k < 3; ++k) n.epoch();
    away();
    for (int i = 0; i < 12; ++i) plant(n, i, {kWrong[i / 3], 0.0, 0.0});
    n.stop();                                       // a second stop, misread
    ASSERT_EQ(n.count().place_acted, 2);
    ASSERT_EQ(n.count().place_unread, 4);
    EXPECT_GT(n.pos(10).opening->given->sigma_across_m, 0.0);
    EXPECT_DOUBLE_EQ(n.pos(11).opening->given->sigma_across_m, 0.0) << "its place was not known";
    const double open11 = n.pos(11).opening->open_s;
    standAt(n, 0.0);
    judgeAfter(n, 30.0);
    ASSERT_EQ(n.count().place_judged, (Say{{"give_back", 1}}));
    EXPECT_EQ(n.count().place_back, 11);
    EXPECT_EQ(n.rows({"field_place_back", "STA10,", ",back_unread,"}), 1);
    EXPECT_EQ(n.rows({"field_place_back", "STA11,"}), 0);
    EXPECT_EQ(n.rows({"field_place_rest", "STA11,", ",waits,"}), 1);
    const net::StationPositionCarry& pc = n.pos(11);
    EXPECT_DOUBLE_EQ(pc.opening->open_s, open11) << "the same opening goes on";
    EXPECT_FALSE(stationPlaceWentBack(*pc.opening));
    const double now_s = n.now_s + 1800.0;
    EXPECT_GE(std::sqrt(stationPositionVarEff(n.fx->ctx().knobs, &pc, "STA11", 0, *pc.enu[0], now_s)), 0.20) << "loose when it comes back";
    EXPECT_LT(std::sqrt(stationPositionVarEff(n.fx->ctx().knobs, &n.pos(10), "STA10", 0, *n.pos(10).enu[0], now_s)), 0.01);
}

TEST(StationMovePlace, AStationReadWhileStillOpenFromAnEarlierStopGoesBackAsLooselyAsItWasKnown) {
    MoveNet n("place_two_stops_read", placeKeys(true), region());
    quietThenStop(n, firstMoved(9));   // a true stop: every station read and opened
    ASSERT_EQ(n.count().place_opened, 12);
    const double open_s = n.now_s;
    for (int i = 0; i < 12; ++i)
        if (i != 4 && i != 5) n.pos(i).opening->joined_s = n.now_s + 30.0;   // the others are in the frame again
    for (int k = 0; k < 3; ++k) n.epoch();
    for (std::size_t a = 0; a < 3; ++a) {
        n.pos(5).enu[a]->value_abs   = 0.025;             // half settled
        n.pos(5).enu[a]->var         = 0.018 * 0.018;
        n.pos(4).enu[a]->last_seen_s = open_s - 30.0;     // not used since: the first opening's looseness is still to come
    }
    const double first_m = n.pos(4).opening->sigma_h_m;
    ASSERT_GT(first_m, 0.003);
    for (int i = 0; i < 12; ++i) plant(n, i, {kWrong[i / 3], 0.0, 0.0});
    n.stop();                          // a second stop, misread; every station read again
    ASSERT_EQ(n.count().place_acted, 2);
    ASSERT_EQ(n.count().place_opened, 24);
    ASSERT_EQ(n.count().place_unread, 0);
    for (std::size_t a = 0; a < 3; ++a) EXPECT_DOUBLE_EQ(n.pos(5).opening->given->old_sigma_enu[a], 0.018);
    EXPECT_NEAR(n.pos(4).opening->given->old_sigma_enu[0], std::hypot(0.001, first_m), 1e-12);
    EXPECT_EQ(n.pos(6).opening->given->old_sigma_enu, (std::array<double, 3>{})) << "no earlier opening stood";

    MoveNet r("place_two_stops_read2", placeKeys(true), region());   // the same after a restart
    long long written = 0;
    const std::string text = networkStationPositionMemoryWrite(n.fx->run(), written);
    r.fx->ctx().carry.resume.station_positions = text;
    networkStationPositionMemoryRestore(r.fx->run());
    EXPECT_EQ(networkStationPositionMemoryWrite(r.fx->run(), written), text);
    r.fx->newEpoch(n.fx->ep().se.time);
    r.now_s = n.now_s;

    for (MoveNet* m : {&n, &r}) {
        standAt(*m, 0.0);
        for (const int i : {5, 6})
            for (auto& e : m->pos(i).enu) e->var = 0.002 * 0.002;   // settled well at the given place meanwhile
        judgeAfter(*m, 30.0);
        ASSERT_EQ(m->count().place_judged, (Say{{"give_back", 1}}));
        EXPECT_EQ(m->count().place_back, 12);
        EXPECT_EQ(m->count().place_back_half, 2);
        EXPECT_EQ(m->rows({"field_place_back", "STA5,", ",back,", "old_sigma_enu_m=0.0180;0.0180;0.0180"}), 1);
        EXPECT_EQ(m->rows({"field_place_back", "old_sigma_enu_m="}), 2);
        const NetworkKnobs& k = m->fx->ctx().knobs;
        const double now_s = m->now_s + 1800.0;
        const auto known = [&](int i, int a) {
            return std::sqrt(stationPositionVarEff(k, &m->pos(i), "STA" + std::to_string(i), a, *m->pos(i).enu[static_cast<std::size_t>(a)], now_s));
        };
        EXPECT_DOUBLE_EQ(m->pos(5).enu[0]->value_abs, 0.025);
        for (std::size_t a = 0; a < 3; ++a) EXPECT_DOUBLE_EQ(std::sqrt(m->pos(5).enu[a]->var), 0.018) << a;
        EXPECT_NEAR(known(5, 0), std::hypot(0.018, 0.003), 1e-4) << "and the prior's own, as every station that goes back";
        EXPECT_GE(known(4, 0), first_m);
        EXPECT_DOUBLE_EQ(std::sqrt(m->pos(6).enu[0]->var), 0.002) << "as before: no looser than it stands";
        EXPECT_TRUE(m->pos(5).opening->restart);
        EXPECT_FALSE(holdsTheFrame(*m, 5, 30.0));
    }
}

TEST(StationMovePlace, AnUnreadStationThatIsNotSeenGoesBackAndHoldsNobodyUp) {
    MoveNet n("place_unseen_back", placeKeys(true), region());
    stopWithTwoUnread(n, true);
    standAt(n, 0.0);
    const double seen_s = n.pos(11).enu[0]->last_seen_s;
    judgeAfter(n, 30.0);
    ASSERT_EQ(n.count().place_back_unread, 2);
    for (double t = 30.0; t <= 155.0; t += 5.0) {
        const double at_s = n.now_s + 60.0 * t;
        for (int i = 0; i < 11; ++i)
            for (auto& e : n.pos(i).enu) e->last_seen_s = at_s;
        for (auto& e : n.pos(11).enu) e->last_seen_s = seen_s;
        n.fx->ep().clock.pl_now_s = at_s;
        networkStationOpenAfterSolve(n.fx->run(), n.fx->ep());
    }
    EXPECT_FALSE(networkStationPlaceSettlesBack(n.fx->ctx(), n.fx->setup().stations, n.now_s + 60.0 * 155.0));
    EXPECT_TRUE(n.pos(11).opening->closed_by_limit);
}

TEST(StationMovePlace, AGiveBackTakesAStationOpenedForItsOwnReasonOutOfTheFrame) {
    MoveNet n("place_rest", placeKeys(true), region());
    stopWithTwoUnread(n, true, /*own=*/true);
    standAt(n, 0.0);
    n.pos(10).enu[0]->value_abs = 0.12;   // it stands off, and not where the shape is asked
    net::StationPositionOpening& o10 = *n.pos(10).opening;   // in the frame since minute 25; station 11 is still open
    o10.joined_s = n.now_s + 1500.0;
    o10.joined_enu = {0.12, 0.12, 0.12};
    o10.joined_sigma_enu = {0.07, 0.07, 0.07};
    ASSERT_TRUE(holdsTheFrame(n, 10, 29.0));
    const double open10 = o10.open_s;
    judgeAfter(n, 30.0);
    ASSERT_EQ(n.count().place_judged, (Say{{"give_back", 1}}));
    EXPECT_EQ(n.count().place_back, 10);
    EXPECT_EQ(n.count().place_rest_left, 1);
    EXPECT_EQ(n.count().place_rest_waits, 1);
    EXPECT_EQ(n.rows({"field_place_rest", "STA10,", ",leaves,", "in_frame_min=5.0;"}), 1);
    EXPECT_EQ(n.rows({"field_place_rest", "STA11,", ",waits,"}), 1);
    for (int i = 0; i < 12; ++i) EXPECT_FALSE(holdsTheFrame(n, i, 30.0)) << i;
    EXPECT_DOUBLE_EQ(o10.open_s, open10) << "the same opening goes on, so its variance is not added again";
    EXPECT_DOUBLE_EQ(n.pos(10).enu[0]->value_abs, 0.12);
    EXPECT_DOUBLE_EQ(n.pos(10).enu[0]->var, 0.07 * 0.07);
}

TEST(StationMovePlace, AfterAGiveBackTheOthersEnterTheFrameOnlyAfterTheLastThatWentBack) {
    MoveNet n("place_rest_order", placeKeys(true), region());
    stopWithTwoUnread(n, true, /*own=*/true);
    standAt(n, 0.0);
    judgeAfter(n, 30.0);
    ASSERT_EQ(n.count().place_back, 10);
    // Station 0 does not come to rest: it moves by 5 mm between the windows.
    for (double t = 30.0; t <= 120.0; t += 5.0) {
        n.pos(0).enu[0]->value_abs += 0.005;
        settle(n, t, t);
    }
    EXPECT_EQ(n.count().place_back_rejoined, 9);
    EXPECT_EQ(n.count().place_rest_rejoined, 0) << "neither by the test nor by the two hours of their own opening";
    for (const int i : {0, 10, 11}) EXPECT_FALSE(holdsTheFrame(n, i, 120.0)) << i;
    for (int i = 1; i < 10; ++i) EXPECT_TRUE(holdsTheFrame(n, i, 120.0)) << i;
    // At its limit, two hours after the give-back, station 0 is closed; the two follow.
    settle(n, 125.0, 160.0);
    EXPECT_EQ(n.count().place_closed_limit, 1);
    EXPECT_EQ(n.count().place_rest_rejoined, 2);
    for (int i = 0; i < 12; ++i) EXPECT_TRUE(holdsTheFrame(n, i, 160.0)) << i;
}

TEST(StationMovePlace, WhereTheReadingIsKeptTheUnreadEnterTheFrameByTheirOwnTest) {
    MoveNet n("place_rest_kept", placeKeys(true), region());
    stopWithTwoUnread(n, false);
    standAt(n, 1.0);
    judgeAfter(n, 30.0);
    settle(n, 0.0, 45.0);
    EXPECT_EQ(n.count().place_rest_left + n.count().place_rest_waits + n.count().place_rest_rejoined, 0);
    EXPECT_EQ(n.rows({"field_place_rest"}), 0);
    for (int i = 0; i < 12; ++i) EXPECT_TRUE(holdsTheFrame(n, i, 45.0)) << i;
}

TEST(StationMovePlace, ANewReadingEndsTheQuestionAboutTheOneBefore) {
    MoveNet n("place_overtaken", placeKeys(true), region());
    quietThenStop(n, firstMoved(9));
    networkStationPlaceOvertake(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time);
    EXPECT_EQ(n.count().place_overtaken, 1);
    EXPECT_EQ(n.rows({"field_judge", ",overtaken,", "stations=12"}), 1);
    judgeAfter(n, 60.0);
    EXPECT_TRUE(n.count().place_judged.empty());
    networkStationPlaceOvertake(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time);
    EXPECT_EQ(n.count().place_overtaken, 1) << "nothing waited";
}

TEST(StationMovePlace, BesideThemTheFloorHoldsOnTheStationsThatStay) {
    MoveNet n("place_floor", placeKeys(true), region());
    n.epoch();
    std::map<int, StationMovePlace> places;
    std::map<int, double> moved;
    for (int i = 0; i < 8; ++i) {
        places[i].known = i != 7;
        places[i].move = kMove;
        places[i].sigma_across_m = 0.010;
        moved[i] = 1.0;
    }
    for (int i = 8; i < 11; ++i) moved[i] = 50.0;   // route D's own: four stations are left in the frame, two may leave
    const StationOpenDecision d = networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s, moved,
                                                           {0, 1, 2, 3, 4, 5, 6, 7}, &places);
    EXPECT_EQ(d.open.size(), 10u);
    ASSERT_EQ(d.refused.size(), 1u);
    EXPECT_EQ(d.refused[0].second, StationOpenRefusal::FrameFloor);
    EXPECT_GE(d.refused[0].first, 8);
    EXPECT_DOUBLE_EQ(n.pos(0).opening->sigma_h_m, 0.010);
    EXPECT_FALSE(n.pos(7).opening->given.has_value()) << "no place given";
    EXPECT_DOUBLE_EQ(n.pos(7).opening->sigma_h_m, 0.20);
    EXPECT_DOUBLE_EQ(n.pos(7).enu[0]->value_abs, 0.001);
}

TEST(StationMovePlace, TheSavedStateKeepsTheQuestionAndItIsAnsweredAfterTheRestart) {
    MoveNet before("place_saved", placeKeys(true), region()), after("place_restored", placeKeys(true), region());
    stopWithAWrongField(before);
    standAt(before, 0.0);
    before.pos(3).opening->given->asked = 1;
    before.pos(11).opening->given = net::StationPositionGiven{};   // one that could not be read
    before.pos(11).opening->given->pending = before.pos(11).opening->given->placed = false;
    before.pos(11).opening->given->sigma_across_m = 0.001;         // its place was known until the stop
    long long written = 0;
    const std::string text = networkStationPositionMemoryWrite(before.fx->run(), written);
    EXPECT_EQ(written, 12);
    EXPECT_NE(text.find("\nPP,STA3,"), std::string::npos);
    after.fx->ctx().carry.resume.station_positions = text;
    networkStationPositionMemoryRestore(after.fx->run());
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(after.pos(i).opening && after.pos(i).opening->given) << i;
        const net::StationPositionGiven &a = *after.pos(i).opening->given, &b = *before.pos(i).opening->given;
        EXPECT_EQ(a.old_enu, b.old_enu);
        EXPECT_EQ(a.move_enu, b.move_enu);
        EXPECT_EQ(a.sigma_across_m, b.sigma_across_m);
        EXPECT_EQ(std::make_pair(a.asked, a.pending), std::make_pair(b.asked, b.pending));
        EXPECT_EQ(a.back, b.back);
        EXPECT_EQ(a.placed, b.placed);
    }
    long long again = 0;
    EXPECT_EQ(networkStationPositionMemoryWrite(after.fx->run(), again), text);
    after.fx->newEpoch(before.fx->ep().se.time);
    after.now_s = before.now_s;
    for (int i = 0; i < 12; ++i) after.pos(i).opening->given->last_s = after.now_s + 60.0 * 44.5;   // the restart was a moment ago
    judgeAfter(after, 45.0);   // the first time was asked before the restart
    EXPECT_EQ(after.count().place_judged, (Say{{"give_back", 1}}));
    EXPECT_EQ(after.count().place_back, 12);
    EXPECT_EQ(after.count().place_back_unread, 1) << "the one that could not be read goes back after a restart too";

    MoveNet off("place_saved_off", placeKeys(false), region());
    quietThenStop(off, firstMoved(3));
    EXPECT_EQ(networkStationPositionMemoryWrite(off.fx->run(), again).find("\nPP,"), std::string::npos);
}

TEST(StationMovePlaceLoader, OffByDefaultTheKnobsAndTheRefusals) {
    const auto loaded = [](const std::string& tag, const Edit& edit, GnssConfig& cfg) {
        LogManager log;
        return loadMove("place_" + tag, edit, cfg, log);
    };
    GnssConfig plain, on, off;
    ASSERT_TRUE(loaded("plain", kOn, plain));
    EXPECT_FALSE(plain.getNetworkConfig().station_open->field_place);
    ASSERT_TRUE(loaded("off", placeKeys(false), off));
    EXPECT_FALSE(NetworkKnobs::snapshot(off, off.getNetworkConfig()).open_field_place);
    ASSERT_TRUE(loaded("on", placeKeys(true), on));
    const NetworkKnobs k = NetworkKnobs::snapshot(on, on.getNetworkConfig());
    EXPECT_TRUE(k.open_field_place);
    EXPECT_EQ(k.open_place_share, 0.40);
    EXPECT_EQ(k.open_place_sigmas, 1.6);
    EXPECT_EQ(k.open_place_judge_s, (std::vector<double>{1800.0, 2700.0, 3600.0}));
    EXPECT_EQ(k.open_place_judge_margin, 0.50);
    EXPECT_FALSE(k.open_place_hold_one);
    GnssConfig hold;
    ASSERT_TRUE(loaded("hold", [](nlohmann::json& j) { placeKeys(true)(j); j["network"]["station_open_field_place_hold_one"] = true; }, hold));
    EXPECT_TRUE(NetworkKnobs::snapshot(hold, hold.getNetworkConfig()).open_place_hold_one);

    const auto refused = [&](const std::string& tag, const Edit& then) {
        GnssConfig cfg;
        return !loaded(tag, [&](nlohmann::json& j) { placeKeys(true)(j); then(j); }, cfg);
    };
    EXPECT_FALSE(refused("as_is", kOn));
    EXPECT_TRUE(refused("no_field", with("station_open_move_field", false)));
    EXPECT_TRUE(refused("the_block", [](nlohmann::json& j) { j["network"]["station_open_move_field"] = false; j["network"]["station_open_move_block"] = true; }));
    EXPECT_TRUE(refused("beside_the_block", with("station_open_move_block", true)));
    for (const double share : {0.0, 1.1}) EXPECT_TRUE(refused("share", with("station_open_field_place_share", share)));
    EXPECT_TRUE(refused("sigmas", with("station_open_field_place_sigmas", 0.0)));
    EXPECT_TRUE(refused("margin", with("station_open_field_place_judge_margin", 0.0)));
    for (const std::vector<double>& t : std::vector<std::vector<double>>{{}, {0.0, 30.0}, {45.0, 30.0}, {30.0, 30.0}, {30.0, 130.0}})
        EXPECT_TRUE(refused("times", with("station_open_field_place_judge_min", t)));

    const auto misread = [](double sigma) {
        return with("inject", {{"enable", true}, {"events", {{{"kind", "field_misread"}, {"tow", 345600.0}, {"station", "STA0"}, {"east_m", 0.05}, {"sigma_m", sigma}}}}});
    };
    EXPECT_FALSE(refused("misread", misread(0.0095)));
    EXPECT_TRUE(refused("misread_no_sigma", misread(0.0)));
    GnssConfig cfg;
    EXPECT_FALSE(loaded("misread_no_field", [&](nlohmann::json& j) { placeKeys(false)(j); j["network"]["station_open_move_field"] = false; misread(0.0095)(j); }, cfg));
}
