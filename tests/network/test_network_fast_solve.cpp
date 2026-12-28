/**
 * @file test_network_fast_solve.cpp
 * @brief Unit tests of the fast solve (network/solve/FastSolve.hpp) against one dense adjustment in which every unknown is
 *        written out: the clocks and their variances, the stations' own values, values held exactly, a young arc's
 *        ambiguity, the level, satellites nobody links.
 */
#include <gtest/gtest.h>

#include "network/solve/FastSolve.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <random>
#include <vector>

using namespace GnssProcessor;
using namespace GnssProcessor::FastSolve;

namespace {

constexpr int kSats = 6;

/// A network of @p n_sta stations, each seeing some of the satellites on two signals, with random data and variances.
/// Station-wide held values: a wet delay (0), an inter-system bias that half of the satellites read (1).
std::vector<Station> network(int n_sta, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> noise(0.0, 1.0);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    std::vector<Station> out;
    for (int i = 0; i < n_sta; ++i) {
        Station s;
        s.wide_var = {4e-6, 1e-4};
        for (int k = 0; k < kSats; ++k) {
            if ((i + k) % 4 == 0) continue;   // not every station sees every satellite
            LineOfSight l;
            l.clock = k;
            const double sin_e = 0.3 + 0.7 * u(rng);
            // Two ambiguities (0, 1), correlated as a float solution leaves them, and the phase colour (2), known better in
            // sum with each of them than by itself.
            const double common = 1e-4 * (1.0 + u(rng)), own = 1e-6, colour = 2.5e-5 / (sin_e * sin_e);
            l.cov = Eigen::Matrix3d::Zero();
            l.cov.topLeftCorner<2, 2>().setConstant(0.9 * common + 0.8 * colour);
            l.cov(0, 0) = l.cov(1, 1) = common + own + 0.8 * colour;
            l.cov(2, 2) = colour;
            l.cov(0, 2) = l.cov(2, 0) = l.cov(1, 2) = l.cov(2, 1) = -0.8 * colour;
            for (int band = 0; band < 2; ++band) {
                const double f = band == 0 ? 1.0 : 1.647;
                for (const bool phase : {false, true}) {
                    Row r;
                    r.clock = -1.0;
                    r.iono = phase ? -f : f;
                    r.w = sin_e * sin_e / (phase ? 4e-6 : 0.09);
                    r.y = noise(rng) * (phase ? 0.004 : 0.4);
                    if (phase) r.own = {{band, 1.0}, {2, 1.0}};
                    r.wide.emplace_back(0, 1.0 / sin_e);
                    if (k >= kSats / 2) r.wide.emplace_back(1, 1.0);
                    l.rows.push_back(r);
                }
            }
            s.los.push_back(l);
        }
        out.push_back(s);
    }
    return out;
}

/// Every unknown written out: the clocks, then per station the receiver clock and its held values, then per line of
/// sight the ionosphere and its held states.  The clocks' mean change is held at zero.
struct Dense {
    Eigen::VectorXd x;
    Eigen::MatrixXd C;
    std::vector<int> station_at;                ///< First unknown of each station.
    std::vector<std::vector<int>> los_at;       ///< First unknown of each line of sight.
    explicit Dense(const std::vector<Station>& net, int n_clocks) {
        int n = n_clocks;
        for (const Station& s : net) {
            station_at.push_back(n);
            n += 1 + static_cast<int>(s.wide_var.size());
            los_at.emplace_back();
            for (const LineOfSight& l : s.los) {
                los_at.back().push_back(n);
                n += 1 + static_cast<int>(l.cov.rows());
            }
        }
        Eigen::MatrixXd N = Eigen::MatrixXd::Zero(n, n);
        Eigen::VectorXd b = Eigen::VectorXd::Zero(n);
        N.topLeftCorner(n_clocks, n_clocks).array() += 1e4;
        for (std::size_t i = 0; i < net.size(); ++i) {
            const Station& s = net[i];
            for (std::size_t k = 0; k < s.wide_var.size(); ++k) {
                const int at = station_at[i] + 1 + static_cast<int>(k);
                N(at, at) += 1.0 / s.wide_var[k];
            }
            for (std::size_t j = 0; j < s.los.size(); ++j) {
                const LineOfSight& l = s.los[j];
                const int at = los_at[i][j];
                const Eigen::Index na = l.cov.rows();
                N.block(at + 1, at + 1, na, na) += l.cov.inverse();
                for (const Row& r : l.rows) {
                    Eigen::VectorXd a = Eigen::VectorXd::Zero(n);
                    a(l.clock) = r.clock;
                    a(station_at[i]) = r.receiver;
                    for (const auto& [k, v] : r.wide) a(station_at[i] + 1 + k) = v;
                    a(at) = r.iono;
                    for (const auto& [k, v] : r.own) a(at + 1 + k) = v;
                    N += r.w * a * a.transpose();
                    b += r.w * r.y * a;
                }
            }
        }
        C = N.ldlt().solve(Eigen::MatrixXd::Identity(n, n));
        x = N.ldlt().solve(b);
    }
};

std::vector<StationNormals> reduced(const std::vector<Station>& net) {
    std::vector<StationNormals> out;
    for (const Station& s : net) out.push_back(reduceStation(s));
    return out;
}

/// Each clock's part in the level: what the stations' normals know of it.
Eigen::VectorXd shares(const std::vector<StationNormals>& n, int n_clocks) {
    Eigen::VectorXd p = Eigen::VectorXd::Zero(n_clocks);
    for (const StationNormals& s : n)
        for (std::size_t j = 0; j < s.clock.size(); ++j) p(s.clock[j]) += s.N(static_cast<Eigen::Index>(j), static_cast<Eigen::Index>(j));
    return p / p.sum();
}

}  // namespace

TEST(NetworkFastSolve, TheClocksAreThoseOfOneAdjustmentOfEverything) {
    const std::vector<Station> net = network(7, 3);
    const Dense d(net, kSats);
    const std::vector<StationNormals> normals = reduced(net);
    const Clocks c = solveClocks(normals, kSats);
    ASSERT_TRUE(c.ok);
    const Eigen::VectorXd p = shares(normals, kSats);
    const Eigen::MatrixXd C = d.C.topLeftCorner(kSats, kSats);
    const double level = p.dot(d.x.head(kSats));
    for (int k = 0; k < kSats; ++k) {
        EXPECT_NEAR(c.change(k), d.x(k) - level, 1e-7) << k;
        const double v = C(k, k) - 2.0 * C.row(k).dot(p) + p.dot(C * p);   // the variance against the level
        EXPECT_NEAR(c.sigma(k), std::sqrt(v), 1e-5 * std::sqrt(v)) << k;
        EXPECT_TRUE(c.solved[static_cast<std::size_t>(k)]);
    }
    EXPECT_NEAR(c.change.dot(p), 0.0, 1e-9);   // the level: no mean change
}

TEST(NetworkFastSolve, TheStationsValuesAreThoseOfTheSameAdjustment) {
    const std::vector<Station> net = network(6, 9);
    const Dense d(net, kSats);
    const std::vector<StationNormals> normals = reduced(net);
    const Clocks c = solveClocks(normals, kSats);
    const double level = shares(normals, kSats).dot(d.x.head(kSats));
    for (std::size_t i = 0; i < net.size(); ++i) {
        const StationStates st = stationStates(net[i], normals[i], c);
        const int at = d.station_at[i];
        EXPECT_NEAR(st.receiver, d.x(at) - level, 1e-7);   // every partial of a clock is -1: the level moves both alike
        ASSERT_EQ(st.wide.size(), 2u);
        EXPECT_NEAR(st.wide[0], d.x(at + 1), 1e-7);
        EXPECT_NEAR(st.wide[1], d.x(at + 2), 1e-7);
        for (std::size_t j = 0; j < net[i].los.size(); ++j) {
            const LineOfSight& l = net[i].los[j];
            const int la = d.los_at[i][j];
            EXPECT_NEAR(st.iono[j], d.x(la), 1e-7);
            ASSERT_EQ(st.own[j].size(), 3);
            for (int k = 0; k < 3; ++k) EXPECT_NEAR(st.own[j](k), d.x(la + 1 + k), 1e-7) << k;
            EXPECT_EQ(st.freedom[j], 3);
            // The residual of a row: its noise and the errors of its held states together, everything else taken off.
            for (std::size_t r = 0; r < l.rows.size(); ++r) {
                const Row& row = l.rows[r];
                double v = row.y - row.clock * d.x(l.clock) - row.receiver * d.x(at) - row.iono * d.x(la);
                for (const auto& [k, p] : row.wide) v -= p * d.x(at + 1 + k);
                EXPECT_NEAR(st.residual[j][r], v, 1e-7) << i << " " << j << " " << r;
            }
        }
    }
}

TEST(NetworkFastSolve, ValuesHeldExactlyAreTheLimitOfASmallVariance) {
    std::vector<Station> exact = network(6, 5), small = exact;
    for (std::size_t i = 0; i < exact.size(); ++i) {
        exact[i].wide_var = {0.0, 0.0};
        small[i].wide_var = {1e-16, 1e-16};
        for (std::size_t j = 0; j < exact[i].los.size(); ++j) {
            exact[i].los[j].cov.setZero();
            small[i].los[j].cov = 1e-16 * Eigen::Matrix3d::Identity();
        }
    }
    const std::vector<StationNormals> n = reduced(exact);
    const Clocks a = solveClocks(n, kSats), b = solveClocks(reduced(small), kSats);
    ASSERT_TRUE(a.ok);
    for (int k = 0; k < kSats; ++k) EXPECT_NEAR(a.change(k), b.change(k), 1e-7);
    const StationStates st = stationStates(exact[0], n[0], a);
    EXPECT_EQ(st.wide[0], 0.0);
    EXPECT_EQ(st.wide[1], 0.0);
}

TEST(NetworkFastSolve, AYoungArcDoesNotPullTheClockByItsError) {
    // Clean data at zero, but one station holds one satellite's ambiguities a meter off.
    std::vector<Station> net = network(6, 1);
    for (Station& s : net)
        for (LineOfSight& l : s.los)
            for (Row& r : l.rows) r.y = 0.0;
    LineOfSight& young = net[1].los[0];
    for (Row& r : young.rows)
        if (!r.own.empty()) r.y = 1.0;
    const Clocks trusted = solveClocks(reduced(net), kSats);
    young.cov.topLeftCorner<2, 2>() += 4.0 * Eigen::Matrix2d::Identity();   // known to 2 m
    const Clocks weighed = solveClocks(reduced(net), kSats);
    EXPECT_GT(std::abs(trusted.change(young.clock)), 0.05);
    EXPECT_LT(std::abs(weighed.change(young.clock)), 0.001);
}

TEST(NetworkFastSolve, AnErrorCommonToBothAmbiguitiesIsWeighedAsWhatItIs) {
    // The same variances, once shared by the two ambiguities and once their own.  In the combination free of the
    // ionosphere the shared error enters once, the separate ones amplified: the correlation matters.
    std::vector<Station> shared = network(6, 2), apart = shared;
    for (std::size_t i = 0; i < shared.size(); ++i)
        for (std::size_t j = 0; j < shared[i].los.size(); ++j) {
            shared[i].los[j].cov.setZero();
            shared[i].los[j].cov.topLeftCorner<2, 2>().setConstant(1e-4);
            apart[i].los[j].cov.setZero();
            apart[i].los[j].cov.topLeftCorner<2, 2>() = 1e-4 * Eigen::Matrix2d::Identity();
        }
    const Clocks a = solveClocks(reduced(shared), kSats), b = solveClocks(reduced(apart), kSats);
    for (int k = 0; k < kSats; ++k) EXPECT_LT(a.sigma(k), 0.6 * b.sigma(k)) << k;
}

TEST(NetworkFastSolve, ACommonShiftOfTheDataIsTheReceiversClock) {
    std::vector<Station> net = network(5, 4);
    const Clocks before = solveClocks(reduced(net), kSats);
    for (LineOfSight& l : net[2].los)
        for (Row& r : l.rows) r.y += 300.0;   // a receiver clock may be anywhere
    const std::vector<StationNormals> n = reduced(net);
    const Clocks after = solveClocks(n, kSats);
    for (int k = 0; k < kSats; ++k) EXPECT_NEAR(after.change(k), before.change(k), 1e-4);   // the level's pull sees it at 1e-8
    EXPECT_NEAR(stationStates(net[2], n[2], after).receiver, 300.0, 1.0);
}

TEST(NetworkFastSolve, SatellitesNobodyLinksKeepTheirOwnLevel) {
    // Two groups of stations with no satellite in common: each group's clocks keep their mean.
    std::vector<Station> a = network(6, 6), b = network(6, 8);
    for (Station& s : b)
        for (LineOfSight& l : s.los) l.clock += kSats;
    std::vector<Station> net = a;
    net.insert(net.end(), b.begin(), b.end());
    const std::vector<StationNormals> normals = reduced(net);
    const Clocks both = solveClocks(normals, 2 * kSats);
    const Eigen::VectorXd p = shares(normals, 2 * kSats);
    const Clocks alone = solveClocks(reduced(a), kSats);
    ASSERT_TRUE(both.ok);
    EXPECT_NEAR(both.change.head(kSats).dot(p.head(kSats)), 0.0, 1e-7);
    EXPECT_NEAR(both.change.tail(kSats).dot(p.tail(kSats)), 0.0, 1e-7);
    for (int k = 0; k < kSats; ++k) {
        EXPECT_NEAR(both.change(k), alone.change(k), 1e-6);
        EXPECT_GT(both.sigma(k), 100.0 * alone.sigma(k));   // against the mean of all, which no row links
    }
}

TEST(NetworkFastSolve, WhatHasNoRowIsLeftOut) {
    std::vector<Station> net = network(5, 7);
    for (Station& s : net)
        for (LineOfSight& l : s.los)
            if (l.clock == 4) l.rows.clear();   // a satellite without a usable row
    net.emplace_back();                         // a station without a line of sight
    const std::vector<StationNormals> n = reduced(net);
    EXPECT_FALSE(n.back().used);
    const Clocks c = solveClocks(n, kSats + 1);
    ASSERT_TRUE(c.ok);
    EXPECT_FALSE(c.solved[4]);
    EXPECT_FALSE(c.solved[kSats]);
    EXPECT_EQ(c.change(4), 0.0);
    EXPECT_TRUE(c.solved[0]);
    EXPECT_TRUE(stationStates(net.back(), n.back(), c).iono.empty());
    EXPECT_FALSE(solveClocks({}, kSats).ok);
}

TEST(NetworkFastSolve, APhaseWithoutAHeldValueSaysNothingAndACodeStillDoes) {
    // One satellite seen on codes only: its clock is known at the codes' level.
    std::vector<Station> net = network(6, 12);
    for (Station& s : net)
        for (LineOfSight& l : s.los) {
            if (l.clock != 1) continue;
            std::vector<Row> codes;
            for (const Row& r : l.rows)
                if (r.own.empty()) codes.push_back(r);
            l.rows = codes;
        }
    const Clocks c = solveClocks(reduced(net), kSats);
    ASSERT_TRUE(c.ok);
    EXPECT_GT(c.sigma(1), 0.05);
    EXPECT_LT(c.sigma(0), 0.05);
    // Its codes a meter off: its own clock follows, the others and their level stay.
    for (Station& s : net)
        for (LineOfSight& l : s.los)
            if (l.clock == 1)
                for (Row& r : l.rows) r.y -= 1.0;
    const Clocks off = solveClocks(reduced(net), kSats);
    EXPECT_NEAR(off.change(1) - c.change(1), 1.0, 0.01);
    for (const int k : {0, 2, 3, 4, 5}) EXPECT_NEAR(off.change(k), c.change(k), 0.001) << k;
}
