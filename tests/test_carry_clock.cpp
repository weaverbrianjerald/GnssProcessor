/**
 * @file test_carry_clock.cpp
 * @brief The satellite clocks of the user's 1 s carry on a product that brings them every second
 *        (network.closed_loop.carry.clock_each_second): the shifts, their sign, what a position feels of them, and the
 *        solve's epoch on its way from the product to the clock record.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "corrections/GnssCorrections.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/CarryClock.hpp"
#include "realtime/PhaseCarry.hpp"
#include "rtcm/RtcmTypes.hpp"

#include <cmath>

using namespace GnssProcessor;

namespace {

constexpr double kAnchorS = 1000.0;   // the anchor: a full 30 s, at which the product took up a solve of 970
constexpr double kSolveS = 970.0;

/// A clock of the product at an epoch of its own, from the solve in use.
CarryClock clockAt(double c0_m, double record_s, double solve_s = kSolveS, int disc = 0) {
    CarryClock c;
    c.c0_m = c0_m;
    c.t0_s = c.record_s = record_s;
    c.solve_s = solve_s;
    c.disc = disc;
    return c;
}

/// Seven GPS and five Galileo satellites over the sky: their directions, by satellite.
std::map<std::string, Eigen::Vector3d> sky() {
    const double az[] = { 10, 55, 100, 150, 200, 250, 300, 340, 30, 130, 230, 320 };
    const double el[] = { 70, 25, 40, 15, 55, 30, 20, 45, 35, 60, 12, 50 };
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    std::map<std::string, Eigen::Vector3d> out;
    for (int i = 0; i < 12; ++i)
        out[(i < 7 ? "G0" : "E0") + std::to_string(i < 7 ? i + 1 : i - 6)] =
            Eigen::Vector3d(std::cos(el[i] * kDeg) * std::sin(az[i] * kDeg), std::cos(el[i] * kDeg) * std::cos(az[i] * kDeg), std::sin(el[i] * kDeg));
    return out;
}

std::map<std::string, char> letters() {
    std::map<std::string, char> out;
    for (const auto& [sat, los] : sky()) out[sat] = sat[0];
    return out;
}

/// The clocks at the anchor, metres apart from each other.
std::map<std::string, CarryClock> anchorClocks() {
    std::map<std::string, CarryClock> out;
    double c0 = -3.0;
    for (const auto& [sat, los] : sky()) out[sat] = clockAt(c0 += 0.7, kAnchorS);
    return out;
}

/// Each satellite's own motion since the anchor: up to 12 mm.
double motion(const std::string& sat) { return 0.003 * ((sat[2] * 7 + sat[0]) % 9 - 4); }

/// The carry's position (m) of a receiver that stands still while the satellite clocks move by @p moved: the phase shortens
/// by the clock's motion, and the model of both ends holds the second's correction, but for the shifts at the anchor's.
Eigen::Vector3d positionOf(const std::map<std::string, double>& moved, const CarryClockMoves& moves) {
    std::vector<CarryRow> rows;
    for (const auto& [sat, los] : sky()) {
        CarryRow r;
        r.satellite = sat;
        r.system_letter = sat[0];
        r.los = los;
        r.var_m2 = 1.0;
        const auto shift = moves.shift_m.find(sat);
        r.y_m = -moved.at(sat) + (shift != moves.shift_m.end() ? shift->second : 0.0);
        rows.push_back(r);
    }
    const CarrySolution s = solveCarry(rows, 4.0);
    EXPECT_TRUE(s.ok);
    return s.dx;
}

/// The store's clocks at a second: each satellite's moved by its own amount.
std::map<std::string, CarryClock> movedClocks(const std::map<std::string, double>& moved, double record_s) {
    std::map<std::string, CarryClock> out = anchorClocks();
    for (auto& [sat, c] : out) c = clockAt(c.c0_m + moved.at(sat), record_s);
    return out;
}

SsrClockCorrection record(double c0_m, double tow) {
    SsrClockCorrection c;
    c.sat = "G01";
    c.c0 = c0_m;
    c.received_time = c.epoch_time = GnssTime{ 2400, tow };
    c.iod_ssr = 1;
    return c;
}

void push(SsrCorrectionStore& store, const SsrClockCorrection& c) {
    SsrHeader h;
    h.epoch_time = c.epoch_time;
    h.iod_ssr = c.iod_ssr;
    h.system = System::GPS;
    store.pushClock(c, h);
}

}  // namespace

TEST(CarryClock, WithinOneSolveThePositionStaysWhileTheClocksMove) {
    std::map<std::string, double> moved;
    for (const auto& [sat, los] : sky()) moved[sat] = motion(sat) + (sat[0] == 'G' ? 0.35 : -0.08);   // and a common part a system
    const CarryClockMoves moves = carryClockMoves(anchorClocks(), movedClocks(moved, 1017.0), letters(), kAnchorS);
    EXPECT_EQ(moves.own.size(), 12u);
    EXPECT_GT(positionOf(moved, CarryClockMoves{}).norm(), 0.004);   // as by default the motion goes into the position
    EXPECT_LT(positionOf(moved, moves).norm(), 1e-12);
    EXPECT_GT(moves.largest_m, 0.005);
    EXPECT_LT(moves.largest_m, 0.030);
}

TEST(CarryClock, TheSameRecordAtBothEndsGivesExactlyZero) {
    const CarryClockMoves moves = carryClockMoves(anchorClocks(), anchorClocks(), letters(), kAnchorS);
    ASSERT_EQ(moves.shift_m.size(), 12u);
    for (const auto& [sat, shift] : moves.shift_m) EXPECT_EQ(shift, 0.0) << sat;
}

TEST(CarryClock, AcrossTwoSolvesNothingChanges) {
    std::map<std::string, CarryClock> now = anchorClocks();
    for (auto& [sat, c] : now) c = clockAt(c.c0_m + 0.01, 1030.0, /*solve_s=*/1000.0);
    const CarryClockMoves moves = carryClockMoves(anchorClocks(), now, letters(), kAnchorS);
    EXPECT_TRUE(moves.shift_m.empty());
    EXPECT_TRUE(moves.own.empty());
}

TEST(CarryClock, ACommonMotionDoesNotMoveThePositionWhenOneSatelliteCannotFollow) {
    std::map<std::string, double> moved;
    for (const auto& [sat, los] : sky()) moved[sat] = 0.35;
    std::map<std::string, CarryClock> now = movedClocks(moved, 1017.0);
    now.at("G03").disc = 1;          // its counter moved
    now.erase("E02");                // no clock at all
    now.at("G05").record_s = 1009.0; // eight seconds without a new one
    const CarryClockMoves moves = carryClockMoves(anchorClocks(), now, letters(), kAnchorS);
    EXPECT_EQ(moves.own.size(), 9u);
    EXPECT_EQ(moves.own.count("G03") + moves.own.count("E02") + moves.own.count("G05"), 0u);
    ASSERT_EQ(moves.shift_m.size(), 12u);
    EXPECT_LT(positionOf(moved, moves).norm(), 1e-12);
    CarryClockMoves alone = moves;   // what would happen without the common part
    alone.shift_m.erase("G03");
    EXPECT_GT(positionOf(moved, alone).norm(), 0.02);
}

TEST(CarryClock, ASystemWithFewerThanHalfIsCarriedAsByDefault) {
    std::map<std::string, double> moved;
    for (const auto& [sat, los] : sky()) moved[sat] = 0.01;
    std::map<std::string, CarryClock> now = movedClocks(moved, 1017.0);
    for (const char* sat : { "G01", "G02", "G03", "G04" }) now.at(sat).iode = 77;
    const CarryClockMoves moves = carryClockMoves(anchorClocks(), now, letters(), kAnchorS);
    for (const auto& [sat, letter] : letters()) EXPECT_EQ(moves.shift_m.count(sat), letter == 'E' ? 1u : 0u) << sat;
}

// The shift stands in for the anchor's own correction in the model, whose clock term is the correction with a minus sign.
TEST(CarryClock, TheShiftGivesTheAnchorsModelItsOwnCorrection) {
    LiveEphemerisStore::getInstance().clear();
    LogManager log;
    GnssCorrections corr(log);
    SsrCorrectionStore store;
    corr.setSsrStore(&store);
    const GnssCorrections::ScopedSsrAgeWindowFloor window(corr, 150.0);
    const GnssTime anchor{ 2400, 3600.0 };
    const double anchor_s = TimeUtils::continuousGpsSeconds(anchor);
    const auto model = [&] { return -Constants::SPEED_OF_LIGHT * corr.getSatelliteClockCorrection("G01", anchor); };

    SsrClockCorrection first = record(12.500, 3600.0), second = record(12.512, 3617.0);
    first.solve_time = second.solve_time = GnssTime{ 2400, 3570.0 };
    second.c1 = 1e-4;
    push(store, first);
    const double at_update = model();
    const std::map<std::string, CarryClock> a{ { "G01", carryClockOf(*store.getClockRecord("G01")) } };
    push(store, second);
    const std::map<std::string, CarryClock> now{ { "G01", carryClockOf(*store.getClockRecord("G01")) } };
    const CarryClockMoves moves = carryClockMoves(a, now, { { "G01", 'G' } }, anchor_s);
    EXPECT_GT(std::abs(model() - at_update), 0.01);
    EXPECT_NEAR(model() + moves.shift_m.at("G01"), at_update, 1e-6);
}

TEST(CarryClock, TheSolvesEpochReachesTheClockRecord) {
    SsrCorrectionStore store;
    NetworkProductEmitter emitter;
    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{ 2400, 3617.0 };
    sol.solve_time = GnssTime{ 2400, 3570.0 };
    sol.iod_ssr = 3;
    NetworkSatSolution s;
    s.sat = "G01";
    s.has_clock = true;
    s.clock_c0_m = 1.5;
    sol.sats.push_back(s);
    emitter.emitToStore(sol, store);
    const auto rec = store.getClockRecord("G01");
    ASSERT_TRUE(rec.has_value());
    const CarryClock c = carryClockOf(*rec);
    EXPECT_DOUBLE_EQ(c.record_s - c.solve_s, 47.0);
    EXPECT_DOUBLE_EQ(c.c0_m, 1.5);

    sol.epoch_time = GnssTime{ 2400, 3630.0 };   // a product of the network's own epochs names no solve: each is its own
    sol.solve_time = GnssTime{ 0, 0.0 };
    emitter.emitToStore(sol, store);
    const CarryClock own = carryClockOf(*store.getClockRecord("G01"));
    EXPECT_EQ(own.solve_s, own.record_s);

    SsrHighRateClock hr;                         // a second part of the clock: the record alone is not what a user applies
    hr.sat = "G01";
    hr.received_time = hr.epoch_time = sol.epoch_time;
    SsrHeader h;
    h.epoch_time = sol.epoch_time;
    h.system = System::GPS;
    store.pushHighRateClock(hr, h);
    EXPECT_FALSE(store.getClockRecord("G01").has_value());
    EXPECT_FALSE(store.getClockRecord("G02").has_value());
}
