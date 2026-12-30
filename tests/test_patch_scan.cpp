/**
 * @file test_patch_scan.cpp
 * @brief Which stations moved alike during a stop and which were at rest (math/PatchScan.hpp, math/PatchModel.hpp).
 *
 * A made-up region: 30 stations on a grid of 80 km under seventeen satellites of two constellations.  A value holds the station's
 * move, an offset of station and constellation, a part of the satellite, wet growth and noise that grows towards the horizon.
 *   - nothing moved: nobody; also with satellites' parts of 8 mm, with slips and with a satellite's clock step;
 *   - a block by 5 cm: its stations and no other, its displacement to 1 cm; its mirror image, the other side at rest;
 *   - a block with stations at rest inside it: these are not named;
 *   - a station that moved alone, a block by 1.5 cm: nobody;
 *   - stations 2,000 km apart: a group is found, and nobody is named for want of a neighbour;
 *   - satellites' parts of decimetres (broadcast clocks): the side stays open;
 *   - the averaged system against a least-squares solve of the whole model, written out here;
 *   - the distance to a ball against closed forms.
 */
#include "math/PatchScan.hpp"

#include "support/MadeStop.hpp"

#include <gtest/gtest.h>

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <set>
#include <vector>

using namespace GnssProcessor;
using namespace gnss_test::made_stop;

namespace {

std::set<int> named(const PatchReading& r) {
    std::set<int> out;
    for (const PatchStationRead& s : r.read)
        if (s.verdict == PatchStationVerdict::Moved) out.insert(s.station);
    return out;
}
int missed(const std::set<int>& moved, const std::set<int>& got) {
    return static_cast<int>(std::count_if(moved.begin(), moved.end(), [&](int s) { return got.count(s) == 0; }));
}
int false_ones(const std::set<int>& moved, const std::set<int>& got) { return missed(got, moved); }

const Eigen::Vector3d kFive(0.035, -0.034, 0.010);

}  // namespace

TEST(PatchScan, NothingMovedNamesNobody) {
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Made w;
        w.seed = seed;
        w.part_m = seed % 2 ? 0.004 : 0.008;
        if (seed % 3 == 0) w.slips = {{3, 2}, {11, 5}, {11, 12}, {20, 9}};
        if (seed % 5 == 0) w.stepped = 4;
        const PatchReading r = patchScan(make(w), 0.001, 3);
        EXPECT_TRUE(named(r).empty()) << "seed " << seed;
        ASSERT_FALSE(r.groups.empty());
        EXPECT_EQ(r.groups.front().verdict, PatchVerdict::AtRest);
        EXPECT_GE(r.stations, 28) << "a slipped arc does not cost its station";
    }
}

TEST(PatchScan, ABlockIsFoundWithItsSideAndItsMirrorImageToo) {
    int lost = 0, all = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        for (const bool mirror : {false, true}) {
            Made w;
            w.seed = seed;
            w.move = kFive;
            w.moved = corner(w, 3, 4);   // 12 of 30
            if (mirror) w.moved = without(w, w.moved);
            const PatchReading r = patchScan(make(w), 0.001, 3);
            const std::set<int> got = named(r);
            EXPECT_EQ(false_ones(w.moved, got), 0) << "seed " << seed << (mirror ? " mirror" : "");
            lost += missed(w.moved, got);
            all += static_cast<int>(w.moved.size());
            for (const PatchGroup& g : r.groups)
                if (g.verdict == PatchVerdict::Moved) EXPECT_LT((g.move - w.move).head<2>().norm(), 0.010) << "seed " << seed;
        }
    }
    EXPECT_LT(lost, all / 10) << lost << " of " << all;
}

TEST(PatchScan, StationsAtRestInsideABlockAreNotNamed) {
    for (unsigned seed = 1; seed <= 8; ++seed) {
        Made w;
        w.seed = seed;
        w.move = kFive;
        w.moved = corner(w, 4, 4);
        w.moved.erase(7);
        w.moved.erase(14);
        const std::set<int> got = named(patchScan(make(w), 0.001, 3));
        EXPECT_EQ(false_ones(w.moved, got), 0) << seed;
        EXPECT_LE(missed(w.moved, got), 4) << seed;
    }
}

TEST(PatchScan, SlipsAndASatellitesStepDoNotHideABlock) {
    Made w;
    w.move = kFive;
    w.moved = corner(w, 3, 5);
    w.slips = {{0, 1}, {6, 3}, {6, 11}, {13, 10}, {4, 2}, {22, 9}};
    w.stepped = 12;
    const PatchReading r = patchScan(make(w), 0.001, 3);
    EXPECT_EQ(false_ones(w.moved, named(r)), 0);
    EXPECT_LE(missed(w.moved, named(r)), 3);
    EXPECT_LT(r.part_spread_m, 0.02) << "one satellite's step does not widen the spread of the others";
}

TEST(PatchScan, WhatItDoesNotName) {
    Made alone;
    alone.move = 3.0 * kFive;
    alone.moved = {14};
    EXPECT_TRUE(named(patchScan(make(alone), 0.001, 3)).empty()) << "a station that moved alone stays with route D";

    Made small;
    small.move = 0.3 * kFive;
    small.moved = corner(small, 3, 5);
    EXPECT_TRUE(named(patchScan(make(small), 0.001, 3)).empty()) << "1.5 cm is under the tolerance";

    Made far;
    far.step_m = 2.0e6;
    far.move = kFive;
    far.moved = corner(far, 3, 5);
    const PatchReading r = patchScan(make(far), 0.001, 3);
    EXPECT_TRUE(named(r).empty());
    ASSERT_GE(r.groups.size(), 2u) << "the group itself is seen";
    EXPECT_TRUE(std::any_of(r.read.begin(), r.read.end(), [](const PatchStationRead& s) { return s.verdict == PatchStationVerdict::NoNeighbour; }));

    Made broadcast;
    broadcast.part_m = 0.10;
    broadcast.move = kFive;
    broadcast.moved = corner(broadcast, 3, 5);
    const PatchReading b = patchScan(make(broadcast), 0.001, 3);
    EXPECT_TRUE(named(b).empty()) << "with decimetres in the satellites' parts no side is at rest";
    EXPECT_TRUE(std::any_of(b.groups.begin(), b.groups.end(), [](const PatchGroup& g) { return g.verdict == PatchVerdict::SideOpen; }));
}

TEST(PatchScan, AnEmptyOrThinStopIsNoReading) {
    EXPECT_TRUE(patchScan({}, 0.001, 3).groups.empty());
    Made w;
    PatchInput in = make(w);
    in.arcs.erase(std::remove_if(in.arcs.begin(), in.arcs.end(), [](const PatchArc& a) { return a.satellite % 4 != 0; }), in.arcs.end());
    EXPECT_TRUE(patchScan(in, 0.001, 3).groups.empty()) << "no station has a value left over";
}

/// The averaged system gives the displacements that a least-squares solve of every unknown together gives.
TEST(PatchModel, TheAveragedSystemEqualsTheWholeSolve) {
    Made w;
    w.side = 3;
    w.rows = 2;
    w.move = kFive;
    w.moved = {0, 1, 3};
    const PatchInput in = make(w);
    PatchModel m = patchModel(in);
    patchAverage(m);
    const int n = 6, q = m.satellites();
    PatchSet set(6, 0);
    for (const int s : w.moved) set[static_cast<std::size_t>(s)] = 1;
    const PatchSolution sol = patchSolve(m, {set}, 0.2);

    // Unknowns: the displacement, the offsets, the parts, the shared growths, each station's own growth and floor.
    const int cols = 3 + 2 * n + q + n + n + 2 * n, rows = static_cast<int>(in.arcs.size());
    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(rows, cols);
    Eigen::VectorXd y(rows), p(rows);
    for (int k = 0; k < rows; ++k) {
        const PatchArc& a = in.arcs[static_cast<std::size_t>(k)];
        if (set[static_cast<std::size_t>(a.station)]) A.block<1, 3>(k, 0) = a.design.transpose();
        A(k, 3 + 2 * a.station + a.constellation) = 1.0;
        A(k, 3 + 2 * n + a.satellite) = 1.0;
        A(k, 3 + 2 * n + q + a.station) = a.mapping;
        A(k, 3 + 3 * n + q + a.station) = a.mapping;
        A.block<1, 2>(k, 3 + 4 * n + q + 2 * a.station) = a.design.head<2>().transpose();
        y(k) = a.value_m;
        p(k) = 1.0 / (m.scale * a.sigma_m * a.sigma_m);
    }
    Eigen::MatrixXd N = A.transpose() * p.asDiagonal() * A;
    N.diagonal().head(3).array() += 25.0;
    N.diagonal().segment(3 + 2 * n, q).array() += 1.0 / (m.part_spread_m * m.part_spread_m);
    N.block(3 + 2 * n + q, 3 + 2 * n + q, n, n) += m.shared_growth_information;
    N.diagonal().segment(3 + 3 * n + q, n).array() += 1.0 / (m.growth_m * m.growth_m);
    N.diagonal().tail(2 * n).array() += 1.0 / (m.floor_m * m.floor_m);
    const Eigen::VectorXd x = N.ldlt().solve(A.transpose() * p.cwiseProduct(y));
    const Eigen::MatrixXd C = N.ldlt().solve(Eigen::MatrixXd::Identity(cols, cols));
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(sol.x(0, k), x(k), 1e-6);
        EXPECT_NEAR(sol.covariance(k, k) / C(k, k), 1.0, 1e-5);
    }
    for (int j = 0; j < q; ++j) EXPECT_NEAR(sol.part_m(j), x(3 + 2 * n + j), 1e-6);
}

TEST(PatchModel, ASlippedArcIsPaidForAndNoMore) {
    Made w;
    PatchModel m = patchModel(make(w));
    patchScreen(m);
    patchAverage(m);
    PatchSolution rest = patchSolve(m, {}, 0.2);
    const double before = patchCostAt(m.station[8], patchAsk(m, rest, 8), Eigen::Vector3d::Zero());
    w.slips = {{8, 3}};
    PatchModel slipped = patchModel(make(w));
    patchScreen(slipped);
    EXPECT_LT(slipped.station[8].weight(3), 1e-3) << "the screen leaves the arc out";
    EXPECT_TRUE(slipped.station[8].counts);
    patchAverage(slipped);
    rest = patchSolve(slipped, {}, 0.2);
    const double after = patchCostAt(slipped.station[8], patchAsk(slipped, rest, 8), Eigen::Vector3d::Zero());
    EXPECT_LE(after, before + 2.0 * kPatchSlipPrice + 6.0);
    EXPECT_GT(after, before);
}

TEST(PatchBeyond, AgainstClosedForms) {
    const Eigen::Matrix3d round = 0.004 * 0.004 * Eigen::Matrix3d::Identity();
    EXPECT_EQ(patchBeyond({0.01, 0.0, 0.0}, round, 0.02), 0.0);
    EXPECT_NEAR(patchBeyond({0.03, 0.04, 0.0}, round, 0.02), 0.03 / 0.004, 1e-6);
    // Along an axis of the covariance the nearest point is on that axis when its own sigma is the largest.
    Eigen::Matrix3d longer = round;
    longer(2, 2) = 0.02 * 0.02;
    EXPECT_NEAR(patchBeyond({0.0, 0.0, 0.10}, longer, 0.02), 0.08 / 0.02, 1e-6);
    EXPECT_LT(patchBeyond({0.0, 0.05, 0.0}, longer, 0.02), 0.03 / 0.004 + 1e-9);
}
