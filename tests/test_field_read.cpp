/**
 * @file test_field_read.cpp
 * @brief A smooth field of displacements read over a stop (math/FieldRead.hpp).
 *
 * Suites @c FieldAnswer, @c FieldRead, @c FieldNetwork and @c FieldReadTime are owned solely by this file.
 *   - one answer against a solve of the whole model written out here: every value's covariance in one matrix, the offsets projected
 *     out, no average and no root: evidence, displacements, covariance, and the stations alone;
 *   - on a made-up region of 30 stations: a fault, a field that falls off, a block, one station alone, one alone beside a field,
 *     everybody moved, satellites' parts of decimetres, slips, nothing moved;
 *   - which networks are dense: a region, stations 2,000 km apart, a region with some stations far away, few stations;
 *   - the answer does not depend on the threads;
 *   - the time with 45, 100 and 300 stations (disabled; run with --gtest_also_run_disabled_tests).
 */
#include "math/FieldRead.hpp"

#include "support/MadeStop.hpp"

#include <gtest/gtest.h>

#include <Eigen/Dense>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test::made_stop;

namespace {

constexpr double kLevel = 0.001;
const double kNoOneAlone = std::numeric_limits<double>::infinity();

/// A displacement for every station of the grid, from its place along and across (m).
void moveAll(Made& w, const std::function<Eigen::Vector3d(double, double)>& field) {
    for (int s = 0; s < w.side * w.rows; ++s) w.moves[s] = field(w.step_m * (s % w.side), w.step_m * (s / w.side));
}
/// 12 cm at the corner, half of it 200 km away.
Eigen::Vector3d fallsOff(double along, double across) {
    const double r = std::hypot(along, across) / 2.0e5;
    return Eigen::Vector3d(0.085, -0.085, 0.02) / (1.0 + r * r * r);
}
/// An upright fault across the middle: its two sides go past each other, less further away.
Eigen::Vector3d fault(double along, double) {
    const double x = along - 2.0e5;
    return Eigen::Vector3d(0.0, 0.08, 0.0) * (x < 0.0 ? -1.0 : 1.0) * std::exp(-std::abs(x) / 2.0e5);
}

double across(const Eigen::Vector3d& d) { return d.head<2>().norm(); }
Eigen::Vector3d planted(const Made& w, int s) {
    const auto it = w.moves.find(s);
    return (it != w.moves.end() ? it->second : Eigen::Vector3d(Eigen::Vector3d::Zero())) + (w.moved.count(s) ? w.move : Eigen::Vector3d(Eigen::Vector3d::Zero()));
}

/// What a reading made of a made-up stop.
struct Count {
    int moved{0}, read{0};      ///< Stations moved by over 4 cm, and those of them that go to route D.
    int still{0}, opened{0};    ///< Stations moved by under 5 mm, and those of them that go there.
    int rest{0}, wrong_rest{0}; ///< Stations called at rest, and those of them that moved by over 2.5 cm.
    std::vector<double> off_m;  ///< The errors of the places that are handed on, across.
};
void add(Count& c, const Made& w, const FieldReading& r) {
    std::map<int, FieldStationRead> at;
    for (const FieldStationRead& s : r.read) at[s.station] = s;
    for (int s = 0; s < w.side * w.rows; ++s) {
        const Eigen::Vector3d d = planted(w, s);
        const auto it = at.find(s);
        const bool taken = it != at.end() && it->second.moved();
        if (across(d) > 0.04) { ++c.moved; c.read += taken; }
        if (across(d) < 0.005) { ++c.still; c.opened += taken; }
        if (it != at.end() && it->second.verdict == FieldStationVerdict::AtRest) { ++c.rest; c.wrong_rest += across(d) > 0.025; }
        if (taken) c.off_m.push_back(across(it->second.move - d));
    }
}

/// The whole model of a stop written out: the values' covariance beside the displacements, the offsets projected out.
struct Whole {
    Eigen::MatrixXd D;     ///< Values (projected) x (3 stations).
    Eigen::MatrixXd noise; ///< Their covariance beside the displacements.
    Eigen::VectorXd y;
    int             n{0};

    Whole(const PatchInput& in, const PatchModel& m) : n(m.stations()) {
        const int rows = static_cast<int>(in.arcs.size()), q = m.satellites();
        Eigen::MatrixXd A = Eigen::MatrixXd::Zero(rows, 3 * n), O = Eigen::MatrixXd::Zero(rows, 2 * n), P = Eigen::MatrixXd::Zero(rows, q),
                        G = Eigen::MatrixXd::Zero(rows, n), F = Eigen::MatrixXd::Zero(rows, 2 * n);
        Eigen::VectorXd v(rows), var(rows);
        std::vector<int> place(static_cast<std::size_t>(n), 0);
        for (int k = 0; k < rows; ++k) {   // the grid's arcs come station by station, as the model has them
            const PatchArc& a = in.arcs[static_cast<std::size_t>(k)];
            const double w = m.station[static_cast<std::size_t>(a.station)].weight(place[static_cast<std::size_t>(a.station)]++);
            A.block<1, 3>(k, 3 * a.station) = a.design.transpose();
            O(k, 2 * a.station + a.constellation) = 1.0;
            P(k, a.satellite) = 1.0;
            G(k, a.station) = a.mapping;
            F.block<1, 2>(k, 2 * a.station) = a.design.head<2>().transpose();
            v(k) = a.value_m;
            var(k) = m.scale * a.sigma_m * a.sigma_m / w;
        }
        Eigen::MatrixXd C = var.asDiagonal();
        C += P * (m.part_spread_m * m.part_spread_m * m.part_weight.cwiseInverse()).asDiagonal() * P.transpose();
        C += G * (m.shared_growth_information.inverse() + m.growth_m * m.growth_m * Eigen::MatrixXd::Identity(n, n)) * G.transpose();
        C += m.floor_m * m.floor_m * F * F.transpose();
        const Eigen::MatrixXd Q = Eigen::HouseholderQR<Eigen::MatrixXd>(O).householderQ();
        const Eigen::MatrixXd N = Q.rightCols(rows - 2 * n);
        D = N.transpose() * A;
        noise = N.transpose() * C * N;
        y = N.transpose() * v;
    }

    /// ln of the values' likelihood with displacements of covariance @p K, less what does not depend on it.
    double likelihood(const Eigen::MatrixXd& K) const {
        const Eigen::LLT<Eigen::MatrixXd> S(noise + D * K * D.transpose());
        return -0.5 * y.dot(S.solve(y)) - S.matrixLLT().diagonal().array().log().sum();
    }
    /// The displacements given the values, of the part of @p K that is @p part.
    Eigen::VectorXd given(const Eigen::MatrixXd& K, const Eigen::MatrixXd& part) const {
        return part * D.transpose() * (noise + D * K * D.transpose()).llt().solve(y);
    }
    Eigen::MatrixXd covariance(const Eigen::MatrixXd& K, const Eigen::MatrixXd& part) const {
        const Eigen::MatrixXd DP = D * part;
        return part - DP.transpose() * (noise + D * K * D.transpose()).llt().solve(DP);
    }
};

Eigen::MatrixXd fieldCovariance(const PatchModel& m, double size_m, double length_m) {
    const int n = m.stations();
    Eigen::MatrixXd K = Eigen::MatrixXd::Zero(3 * n, 3 * n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            for (int k = 0; k < 3; ++k) K(3 * i + k, 3 * j + k) = size_m * size_m * (k == 2 ? 0.25 : 1.0) * std::exp(-m.distance_m(i, j) / length_m);
    return K;
}
/// The network's own place: 8 mm across and 16 up after an hour, one for all.
Eigen::MatrixXd placeCovariance(int n, double length_s) {
    Eigen::MatrixXd K = Eigen::MatrixXd::Zero(3 * n, 3 * n);
    const double v = 0.008 * 0.008 * length_s / 3600.0;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            for (int k = 0; k < 3; ++k) K(3 * i + k, 3 * j + k) = v * (k == 2 ? 4.0 : 1.0);
    return K;
}

}  // namespace

TEST(FieldAnswer, EqualsTheWholeSolve) {
    Made w;
    w.side = 3;
    w.rows = 3;
    w.part_m = 0.006;
    moveAll(w, fallsOff);
    const PatchInput in = make(w);
    PatchModel m = patchModel(in);
    m.station[4].weight(2) = 0.1;   // the noise as it may be read
    m.part_weight(5) = 1e-3;
    m.part_spread_m = 0.007;
    m.scale = 1.7;
    patchAverage(m);
    const Whole whole(in, m);
    const Eigen::MatrixXd place = placeCovariance(m.stations(), in.length_s);
    const double known = whole.likelihood(Eigen::MatrixXd::Zero(27, 27));
    for (const auto& [size, length] : {std::pair{0.0, 0.0}, std::pair{0.01, 5.0e4}, std::pair{0.04, 2.0e5}, std::pair{0.32, 8.0e5}}) {
        SCOPED_TRACE(size);
        const Eigen::MatrixXd field = size > 0.0 ? fieldCovariance(m, size, length) : Eigen::MatrixXd(Eigen::MatrixXd::Zero(27, 27));
        const Eigen::MatrixXd K = field + place;
        const FieldAnswer a = fieldAnswer(m, in.length_s, size, length, kNoOneAlone);
        EXPECT_TRUE(a.alone.empty());
        EXPECT_NEAR(a.evidence, whole.likelihood(K) - known, 1e-5);
        const Eigen::VectorXd x = whole.given(K, field), all = whole.given(K, K);
        const Eigen::MatrixXd C = whole.covariance(K, field);
        for (int i = 0; i < 9; ++i)
            for (int k = 0; k < 3; ++k) {
                EXPECT_NEAR(a.field(i, k), x(3 * i + k), 1e-7);
                EXPECT_NEAR(a.total(i, k), all(3 * i + k), 1e-7);
                for (int l = 0; l < 3 && size > 0.0; ++l) EXPECT_NEAR(a.covariance[static_cast<std::size_t>(i)](k, l), C(3 * i + k, 3 * i + l), 1e-9);
            }
    }
}

TEST(FieldAnswer, TheStationsAloneAreThoseWorthTheirPrice) {
    Made w;
    w.side = 3;
    w.rows = 3;
    moveAll(w, fallsOff);
    w.moves[4] += Eigen::Vector3d(-0.30, 0.10, 0.0);
    w.moves[8] += Eigen::Vector3d(0.10, 0.25, 0.05);
    const PatchInput in = make(w);
    PatchModel m = patchModel(in);
    patchAverage(m);
    const Whole whole(in, m);
    const double known = whole.likelihood(Eigen::MatrixXd::Zero(27, 27)), price = std::log(9.0 / kLevel);
    const Eigen::MatrixXd field = fieldCovariance(m, 0.04, 2.0e5);
    const FieldAnswer a = fieldAnswer(m, in.length_s, 0.04, 2.0e5, price);
    EXPECT_EQ(std::set<int>(a.alone.begin(), a.alone.end()), (std::set<int>{4, 8}));
    Eigen::MatrixXd K = field + placeCovariance(9, in.length_s);
    for (const int i : a.alone) K.diagonal().segment(3 * i, 3).array() += 1.0;
    EXPECT_NEAR(a.evidence, whole.likelihood(K) - known - 2.0 * price, 1e-5);
    const Eigen::VectorXd x = whole.given(K, field), all = whole.given(K, K);
    for (int i = 0; i < 9; ++i)
        for (int k = 0; k < 3; ++k) {
            EXPECT_NEAR(a.field(i, k), x(3 * i + k), 1e-7);
            EXPECT_NEAR(a.total(i, k), all(3 * i + k), 1e-7);
        }
    for (int i = 0; i < 9; ++i) {   // no other station is worth its price
        if (i == 4 || i == 8) continue;
        Eigen::MatrixXd more = K;
        more.diagonal().segment(3 * i, 3).array() += 1.0;
        EXPECT_LT(whole.likelihood(more) - whole.likelihood(K), price) << i;
    }
}

TEST(FieldRead, NothingMovedOpensNobody) {
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Made w;
        w.seed = seed;
        w.part_m = seed % 2 ? 0.004 : 0.008;
        if (seed % 3 == 0) w.slips = {{3, 2}, {11, 5}, {11, 12}, {20, 9}};
        if (seed % 5 == 0) w.stepped = 4;
        const FieldReading r = fieldRead(make(w), kLevel);
        EXPECT_EQ(r.verdict, FieldVerdict::Nothing) << "seed " << seed << ", gain " << r.gain;
        EXPECT_TRUE(r.read.empty());
        EXPECT_GE(r.stations, 28) << "a slipped arc does not cost its station";
        EXPECT_NEAR(r.needed, std::log(1000.0), 1e-9);
    }
}

TEST(FieldRead, AFaultAFieldThatFallsOffAndABlock) {
    const std::map<std::string, std::function<void(Made&)>> kinds = {
        {"a fault", [](Made& w) { moveAll(w, fault); }},
        {"a field that falls off", [](Made& w) { moveAll(w, fallsOff); }},
        {"a block", [](Made& w) { w.move = Eigen::Vector3d(0.045, -0.040, 0.010); w.moved = corner(w, 3, 4); }}};
    for (const auto& [kind, plant] : kinds) {
        SCOPED_TRACE(kind);
        Count c;
        for (unsigned seed = 1; seed <= 12; ++seed) {
            Made w;
            w.seed = seed;
            plant(w);
            if (seed % 3 == 0) w.slips = {{0, 1}, {6, 3}, {6, 11}, {13, 10}, {22, 9}};
            if (seed % 4 == 0) w.stepped = 12;
            const FieldReading r = fieldRead(make(w), kLevel);
            EXPECT_EQ(r.verdict, FieldVerdict::Moved) << "seed " << seed;
            EXPECT_LT(r.part_spread_m, 0.03) << "one satellite's step does not widen the spread of the others";
            add(c, w, r);
        }
        // Over 60 batches of 12 other draws: 96 percent read at the least, nine in ten of the places within 19 mm, the farthest 37.
        EXPECT_GE(c.read, 0.90 * c.moved) << c.read << " of " << c.moved;
        EXPECT_EQ(c.opened, 0) << "of " << c.still;
        EXPECT_EQ(c.wrong_rest, 0) << "of " << c.rest;
        std::sort(c.off_m.begin(), c.off_m.end());
        ASSERT_FALSE(c.off_m.empty());
        EXPECT_LT(c.off_m[c.off_m.size() * 9 / 10], 0.025);
        EXPECT_LT(c.off_m.back(), 0.060);
    }
}

TEST(FieldRead, AStationAloneIsLeftToRouteD) {
    for (unsigned seed = 1; seed <= 12; ++seed) {
        Made w;
        w.seed = seed;
        w.moves[14] = Eigen::Vector3d(0.08, -0.06, 0.02);
        const FieldReading r = fieldRead(make(w), kLevel);
        for (const FieldStationRead& s : r.read) EXPECT_FALSE(s.moved()) << "seed " << seed << ", station " << s.station;
    }
}

TEST(FieldRead, AStationTheFieldDoesNotBearGoesWithItsOwnDisplacementBesideOnesThatMoved) {
    Made w;
    moveAll(w, fallsOff);
    w.moves[7] = Eigen::Vector3d(-0.20, 0.15, 0.0);       // among stations moved by 8 to 12 cm
    w.moves[28] = Eigen::Vector3d(0.25, 0.20, 0.0);       // where the field is under 1 cm
    const FieldReading r = fieldRead(make(w), kLevel);
    ASSERT_EQ(r.verdict, FieldVerdict::Moved);
    for (const FieldStationRead& s : r.read) {
        if (s.station == 7) {
            EXPECT_EQ(s.verdict, FieldStationVerdict::MovedBeside);
            EXPECT_LT(across(s.move - w.moves[7]), 0.03);
        }
        if (s.station == 28) EXPECT_EQ(s.verdict, FieldStationVerdict::Alone);
        if (s.station == 7 || s.station == 28) {
            EXPECT_GE(s.evidence, s.needed);
            EXPECT_NEAR(s.needed, std::log10(r.stations / kLevel), 1e-9);
        }
    }
}

/// The limit of the reading: a displacement that all stations share is the satellites' own to say.
TEST(FieldRead, EverybodyMovedByFourCentimetresIsNotRead) {
    int read = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        Made w;
        w.seed = seed;
        moveAll(w, [](double, double) { return Eigen::Vector3d(0.03, -0.027, 0.005); });
        const FieldReading r = fieldRead(make(w), kLevel);
        read += r.verdict == FieldVerdict::Moved;
        for (const FieldStationRead& s : r.read) EXPECT_NE(s.verdict, FieldStationVerdict::AtRest) << "seed " << seed << ", station " << s.station;
    }
    EXPECT_LE(read, 1) << "of 12; none of 720 other draws";
}

TEST(FieldRead, BrokenSatellitesLeaveNothingToRead) {
    for (const double part_m : {0.30, 1.0}) {
        Made w;
        w.part_m = part_m;
        moveAll(w, fallsOff);
        const FieldReading r = fieldRead(make(w), kLevel);
        EXPECT_EQ(r.verdict, FieldVerdict::Satellites) << part_m;
        EXPECT_GT(r.part_spread_m, kFieldPartSpreadM);
        EXPECT_TRUE(r.read.empty());
    }
}

TEST(FieldRead, WhereTheNetworkIsNotDenseNothingIsRead) {
    Made w;
    w.step_m = 2.0e6;
    moveAll(w, [](double, double) { return Eigen::Vector3d(0.10, -0.10, 0.0); });
    const FieldReading r = fieldRead(make(w), kLevel);
    EXPECT_EQ(r.verdict, FieldVerdict::NotDense);
    EXPECT_EQ(r.in_reach, 0);
    EXPECT_EQ(r.out_of_reach, 30);
    EXPECT_EQ(r.stations, 0);
    EXPECT_TRUE(r.read.empty());
    EXPECT_EQ(fieldRead({}, kLevel).verdict, FieldVerdict::NoValues);
}

TEST(FieldRead, AStationFarFromTheOthersIsLeftOutAndTheRestAreRead) {
    Made w;
    moveAll(w, fallsOff);
    PatchInput in = make(w);
    in.position[29] += Eigen::Vector3d(0.0, 4.0e6, 0.0);
    const FieldReading r = fieldRead(in, kLevel);
    EXPECT_EQ(r.verdict, FieldVerdict::Moved);
    EXPECT_EQ(r.out_of_reach, 1);
    EXPECT_EQ(r.stations, 29);
    for (const FieldStationRead& s : r.read) EXPECT_NE(s.station, 29);
}

TEST(FieldRead, TheAnswerDoesNotDependOnTheThreads) {
    Made w;
    moveAll(w, fault);
    const FieldReading one = fieldRead(make(w), kLevel, 1), eight = fieldRead(make(w), kLevel, 8);
    EXPECT_EQ(one.gain, eight.gain);
    ASSERT_EQ(one.read.size(), eight.read.size());
    for (std::size_t i = 0; i < one.read.size(); ++i) {
        EXPECT_EQ(one.read[i].move, eight.read[i].move);
        EXPECT_EQ(one.read[i].verdict, eight.read[i].verdict);
        EXPECT_EQ(one.read[i].evidence, eight.read[i].evidence);
    }
}

TEST(FieldRead, TheNamesOfItsVerdicts) {
    EXPECT_STREQ(fieldVerdictName(FieldVerdict::Moved), "moved");
    EXPECT_STREQ(fieldVerdictName(FieldVerdict::NotDense), "not_dense");
    EXPECT_STREQ(fieldVerdictName(FieldVerdict::NoValues), "no_values");
    EXPECT_STREQ(fieldStationVerdictName(FieldStationVerdict::MovedBeside), "moved_beside");
    EXPECT_STREQ(fieldStationVerdictName(FieldStationVerdict::AtRest), "at_rest");
}

TEST(FieldNetwork, WhichNetworksAreDense) {
    const auto grid = [](int n, double step_m) {
        std::vector<Eigen::Vector3d> out;
        for (int i = 0; i < n; ++i) out.emplace_back(step_m * (i % 6), step_m * (i / 6), 0.0);
        return out;
    };
    const FieldNetwork region = fieldNetwork(grid(30, 8.0e4));
    EXPECT_TRUE(region.dense);
    EXPECT_EQ(region.count, 30);
    EXPECT_FALSE(fieldNetwork(grid(7, 8.0e4)).dense) << "fewer than eight were never tried";
    EXPECT_TRUE(fieldNetwork(grid(8, 8.0e4)).dense);
    EXPECT_TRUE(fieldNetwork(grid(30, 2.9e5)).dense) << "at a corner the third station is 580 km away";
    EXPECT_FALSE(fieldNetwork(grid(30, 7.0e5)).dense);

    // A worldwide network with one region in it: 10 of 54.
    std::vector<Eigen::Vector3d> world = grid(10, 1.0e5);
    for (int i = 0; i < 44; ++i) world.emplace_back(1.0e7 + 1.5e6 * (i % 7), 1.5e6 * (i / 7), 0.0);
    const FieldNetwork wide = fieldNetwork(world);
    EXPECT_EQ(wide.count, 10);
    EXPECT_FALSE(wide.dense);

    // Stations left out are not counted as neighbours: a chain whose end has only two goes, and what hung on it.
    std::vector<Eigen::Vector3d> chain = grid(12, 1.0e5);
    chain.emplace_back(5.0e5 + 5.5e5, 0.0, 0.0);   // near the last column's two and one more
    chain.emplace_back(5.0e5 + 1.1e6, 0.0, 0.0);
    const FieldNetwork ends = fieldNetwork(chain);
    EXPECT_EQ(ends.in_reach[13], 0);
    EXPECT_EQ(ends.count, 12 + ends.in_reach[12]);
}

/// Not a condition: the times are printed.  A stop is read once, at the network's first epoch after it.
TEST(FieldReadTime, DISABLED_With45And100And300Stations) {
    for (const auto& [side, rows] : {std::pair{9, 5}, std::pair{10, 10}, std::pair{20, 15}})
        for (const int threads : {1, 8}) {
            Made w;
            w.side = side;
            w.rows = rows;
            w.step_m = 5.0e4;
            moveAll(w, fallsOff);
            const PatchInput in = make(w);
            double best = 1e9;
            for (int k = 0; k < 3; ++k) {
                const auto from = std::chrono::steady_clock::now();
                const FieldReading r = fieldRead(in, kLevel, threads);
                best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count());
                EXPECT_EQ(r.verdict, FieldVerdict::Moved);
            }
            std::cout << side * rows << " stations, " << threads << " thread(s): " << best << " s\n";
        }
}
