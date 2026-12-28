/**
 * @file test_held_side.cpp
 * @brief Which side of a network moved during a stop (network/slip/HeldSide.hpp): the held side's common displacement and the
 *        ratio of the two answers.
 *
 * A made-up network of twenty stations under sixteen satellites of two constellations.  A value holds the station's move along
 * the line of sight, an offset of its station and constellation, a part of its satellite and noise that grows towards the
 * horizon.  The expected numbers come from the same fit written apart from the engine (numpy).
 */
#include "network/slip/HeldSide.hpp"

#include <gtest/gtest.h>

#include <Eigen/Dense>

#include <cmath>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

struct Made {
    int             stations{20};
    double          region_deg{2.0};
    Eigen::Vector3d move{Eigen::Vector3d::Zero()};
    double          sat_part_m{0.004};
    double          noise_m{0.003};
    int             slip_station{-1};   ///< A slip of 19 cm on G02 there.
};

std::vector<HeldSideValue> make(const Made& p) {
    const double deg = std::acos(-1.0) / 180.0;
    std::vector<HeldSideValue> out;
    for (int i = 0; i < p.stations; ++i) {
        const double lat = 0.7 + p.region_deg * deg * std::sin(2.1 * i), lon = 0.3 + p.region_deg * deg * std::cos(1.3 * i);
        const Eigen::Vector3d up(std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat));
        const Eigen::Vector3d x = 6371000.0 * up;
        for (const char c : {'G', 'E'}) {
            const bool gal = c == 'E';
            for (int k = 0; k < 8; ++k) {
                const double a = 0.55 + 0.33 * std::sin(1.7 * k + (gal ? 0.4 : 0.0)), b = 0.3 + 0.75 * std::cos(2.3 * k + (gal ? 0.9 : 0.0));
                const Eigen::Vector3d s = (gal ? 29600000.0 : 26560000.0) * Eigen::Vector3d(std::cos(a) * std::cos(b), std::cos(a) * std::sin(b), std::sin(a));
                const Eigen::Vector3d e = (s - x).normalized();
                const double sin_el = e.dot(up);
                if (sin_el < 0.2) continue;
                HeldSideValue v;
                v.station = i;
                v.sat = std::string(1, c) + "0" + std::to_string(k + 1);
                v.los = e;
                v.elev_map = 1.0 / sin_el;
                v.value_m = -e.dot(p.move) + 0.01 * i + (gal ? 0.02 : 0.0) + p.sat_part_m * std::sin(5.1 * k + (gal ? 2.0 : 0.0))
                            + p.noise_m * std::sin(12.9898 * i + 78.233 * k + (gal ? 3.0 : 0.0)) / sin_el;
                if (i == p.slip_station && v.sat == "G02") v.value_m += 0.19;
                out.push_back(v);
            }
        }
    }
    return out;
}

const Eigen::Vector3d kMove(0.03, -0.05, 0.02);   // 6 cm

void expectFit(const HeldSideFit& f, const Eigen::Vector3d& move, const Eigen::Vector3d& sd, double spread) {
    ASSERT_TRUE(f.solved);
    EXPECT_EQ(f.dof, 11);
    EXPECT_LT((f.move_m - move).norm(), 2e-4);
    EXPECT_LT((f.cov.diagonal().cwiseSqrt() - sd).norm(), 2e-4);
    EXPECT_NEAR(f.sat_spread_m, spread, 0.02 * spread);
}

}  // namespace

// Twenty stations of a region at rest: the common displacement is a centimetre of the satellites' parts, stated so, and a move of
// 6 cm is out of the question.
TEST(HeldSide, ARegionAtRest) {
    const HeldSideFit f = heldSideFit(make({}));
    expectFit(f, {0.009870, 0.002432, 0.003705}, {0.005955, 0.002345, 0.005061}, 0.002855);
    EXPECT_EQ(f.stations, 20);
    EXPECT_EQ(f.arcs, 320);
    EXPECT_NEAR(heldSideLogRatio(f, kMove), 14.23, 0.15);
    EXPECT_NEAR(heldSideLogRatio(f, -kMove), 14.31, 0.15);
}

// The same region moved: the answer turns round, and only against that move.
TEST(HeldSide, ARegionThatMoved) {
    Made p;
    p.move = kMove;
    const HeldSideFit f = heldSideFit(make(p));
    expectFit(f, {0.039870, -0.047568, 0.023705}, {0.005955, 0.002345, 0.005061}, 0.002855);
    EXPECT_NEAR(heldSideLogRatio(f, kMove), -14.31, 0.15);
    EXPECT_GT(heldSideLogRatio(f, -kMove), 3.0) << "at rest is still far better than a move the other way";
}

// Stations far apart, and an arc that slipped: it is weighed down and does not reach the answer.
TEST(HeldSide, ASlipIsWeighedDown) {
    Made p;
    p.region_deg = 40.0;
    p.move = kMove;
    p.slip_station = 4;
    const HeldSideFit f = heldSideFit(make(p));
    expectFit(f, {0.032708, -0.049900, 0.018217}, {0.004054, 0.001899, 0.003389}, 0.002912);
    EXPECT_NEAR(heldSideLogRatio(f, kMove), -14.39, 0.15);
}

// Broadcast clocks: the satellites' parts are decimetres, read as such, and neither answer is likelier by a thousand.
TEST(HeldSide, WithBroadcastClocksNothingIsDecided) {
    Made p;
    p.sat_part_m = 0.15;
    const HeldSideFit f = heldSideFit(make(p));
    ASSERT_TRUE(f.solved);
    EXPECT_GT(f.sat_spread_m, 0.05);
    EXPECT_LT(std::abs(heldSideLogRatio(f, kMove)), 3.0);
    EXPECT_LT(std::abs(heldSideLogRatio(f, -kMove)), 3.0);
}

// Eight stations, one of them off by 8 cm to one side of the sky: it pulls the fit to itself, and the scatter has to say so.
TEST(HeldSide, OneStationOfFewDoesNotDecide) {
    Made p;
    p.stations = 8;
    p.region_deg = 40.0;
    std::vector<HeldSideValue> values = make(p);
    const HeldSideFit clean = heldSideFit(values);
    for (HeldSideValue& v : values)
        if (v.station == 3) v.value_m -= v.los.dot(8.0 * Eigen::Vector3d(0.01, 0.0, 0.0));
    const HeldSideFit pulled = heldSideFit(values);
    ASSERT_TRUE(clean.solved);
    ASSERT_TRUE(pulled.solved);
    EXPECT_EQ(clean.stations, 8);
    EXPECT_GT(pulled.cov.trace(), 2.0 * clean.cov.trace());
    EXPECT_GT(heldSideLogRatio(pulled, pulled.move_m * 2.0), -3.0) << "at rest is not ruled out by one station";
}

// Too little to ask: no value, five stations, or satellites seen alone in their constellation.
TEST(HeldSide, TooLittleIsNotSolved) {
    EXPECT_FALSE(heldSideFit({}).solved);
    Made few;
    few.stations = 5;
    EXPECT_FALSE(heldSideFit(make(few)).solved);
    std::vector<HeldSideValue> alone;
    for (const HeldSideValue& v : make({}))
        if (v.sat == "G01" || v.sat == "E03") alone.push_back(v);
    EXPECT_FALSE(heldSideFit(alone).solved);
    EXPECT_EQ(heldSideLogRatio(HeldSideFit{}, kMove), 0.0);
}
