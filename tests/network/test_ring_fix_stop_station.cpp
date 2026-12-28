/**
 * @file test_ring_fix_stop_station.cpp
 * @brief A station that moved inside a stop of the whole network, asked by the test of the held integers
 *        (network.ring_fix.network_stop_test_stations; network/ar/RingFixStopStation.hpp, network/ar/RingFixStopTest.hpp).
 *
 * RingFixStopStation, the pure test on a small network after an hour's stop: its expected values come from the same test
 * written apart from the engine (numpy).  A move alone, a move with a slip at the same station, three moves, slips that no
 * move explains, a receiver that restarted, a station of four arcs, a tree edge whose only stand-in goes with its station, and
 * the known limit, a region of which more than half moves as one block.
 * RingFixStopAsked, who is asked and at which level.  RingFixStopStationStage, the stage of the solve: the station opened in
 * the epoch's last solve with its integers kept.  The run-end line and the loader's refusals.
 */
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "filter/InnovationIdentification.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixStop.hpp"
#include "network/ar/RingFixStopStation.hpp"
#include "network/ar/RingFixStopTest.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/slip/StopReturn.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveGlue.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kLambda[2] = {0.19029367279836487, 0.24421021342456825};   // GPS L1, L2 (m)
constexpr double kIono[2] = {-1.0, -(0.24421021342456825 / 0.19029367279836487) * (0.24421021342456825 / 0.19029367279836487)};
constexpr double kNoiseM = 0.003, kIonoM = 0.1, kWetM = 0.95;
const Eigen::Vector3d kPositionM(0.015, 0.018, 0.04);
constexpr double kStationLevel = 2.0e-5, kKnownM = 0.20;

struct Sky { double el; Eigen::Vector3d e; };
Sky sky(int s, int k) {
    constexpr double deg = 3.14159265358979323846 / 180.0;
    const double el = (18.0 + (37 * k + 11 * s) % 67) * deg, az = ((40 * k + 23 * s) % 360) * deg;
    return {el, {std::cos(el) * std::sin(az), std::cos(el) * std::cos(az), std::sin(el)}};
}

/// S stations and K satellites after an hour's stop, every arc held at its integer before it.  The tree: every arc of station
/// 0, and each other station's arc to satellite 0; the other arcs are the links.  Phases of 3 mm at the zenith, slant
/// ionosphere and wet delay loose, the positions known to centimetres.
struct Net {
    std::vector<std::pair<int, int>>   arcs, links;
    std::map<std::pair<int, int>, int> at;
    RingFixStopTestInput               in;

    /// @param seen    The satellites a station sees (all without an entry).
    /// @param one_sky Every station sees the sky of station 0, as in a regional network.
    Net(int S, int K, const std::map<int, std::vector<int>>& seen = {}, bool one_sky = false) {
        for (int s = 0; s < S; ++s) {
            std::vector<int> sats;
            for (int k = 0; k < K; ++k) sats.push_back(k);
            if (const auto v = seen.find(s); v != seen.end()) sats = v->second;
            for (const int k : sats) {
                at[{s, k}] = static_cast<int>(arcs.size());
                arcs.push_back({s, k});
                if (s > 0 && k > 0) links.push_back({s, k});
            }
        }
        const int m = static_cast<int>(links.size()), n = static_cast<int>(arcs.size());
        Eigen::MatrixXd C = Eigen::MatrixXd::Zero(2 * n, 2 * n), D = Eigen::MatrixXd::Zero(2 * m, 2 * n);
        in.move.resize(n, 3);
        for (int a = 0; a < n; ++a) {
            const auto [s, k] = arcs[static_cast<std::size_t>(a)];
            const Sky u = sky(one_sky ? 0 : s, k);
            in.move.row(a) = -u.e.transpose();
            in.station.push_back(s);
            for (int b = 0; b < 2; ++b) {
                C(2 * a + b, 2 * a + b) += std::pow(kNoiseM / std::sin(u.el), 2);
                for (int c = 0; c < 2; ++c) C(2 * a + b, 2 * a + c) += kIonoM * kIono[b] * kIonoM * kIono[c];
            }
            for (int a2 = 0; a2 < n; ++a2) {
                if (arcs[static_cast<std::size_t>(a2)].first != s) continue;
                const Sky v = sky(one_sky ? 0 : s, arcs[static_cast<std::size_t>(a2)].second);
                const double common = kWetM / std::sin(u.el) * kWetM / std::sin(v.el)
                                      + u.e.cwiseProduct(kPositionM.cwiseAbs2()).dot(v.e);
                for (int b = 0; b < 2; ++b)
                    for (int c = 0; c < 2; ++c) C(2 * a + b, 2 * a2 + c) += common;
            }
        }
        in.own_link.assign(arcs.size(), -1);
        in.lambda.resize(2 * m);
        for (int j = 0; j < m; ++j) {
            const auto [s, k] = links[static_cast<std::size_t>(j)];
            in.own_link[static_cast<std::size_t>(at.at({s, k}))] = j;
            for (int b = 0; b < 2; ++b) {
                in.lambda(2 * j + b) = kLambda[b];
                for (const auto& [arc, c] : {std::pair{at.at({s, k}), 1}, {at.at({s, 0}), -1}, {at.at({0, 0}), 1}, {at.at({0, k}), -1}}) {
                    in.terms.push_back({j, b, arc, c});
                    D(2 * j + b, 2 * arc + b) += c / kLambda[b];
                }
            }
        }
        in.w = Eigen::VectorXd::Zero(2 * m);
        in.Q = D * C * D.transpose();
        in.level = 1e-3;
        in.n_arcs = n;
        for (int s = 0; s < S; ++s) in.asked.push_back(s);
        in.station_level = kStationLevel;
        in.known_m = kKnownM;
    }
    Net& slip(int s, int k, int n1, int n2) {
        for (const RingFixStopTerm& t : in.terms)
            if (t.arc == at.at({s, k})) in.w(2 * t.link + t.band) += t.coeff * (t.band == 0 ? n1 : n2);
        return *this;
    }
    Net& shift(int s, const Eigen::Vector3d& d) {
        for (const RingFixStopTerm& t : in.terms)
            if (in.station[static_cast<std::size_t>(t.arc)] == s)
                in.w(2 * t.link + t.band) += t.coeff * in.move.row(t.arc).dot(d) / kLambda[t.band];
        return *this;
    }
    RingFixStopTestResult test() const { return ringFixStopJointTest(in); }
    std::vector<std::pair<int, int>> of(const std::vector<int>& j) const {
        std::vector<std::pair<int, int>> out;
        for (const int x : j) out.push_back(links[static_cast<std::size_t>(x)]);
        return out;
    }
    std::vector<std::pair<int, int>> named(const RingFixStopTestResult& r) const {
        std::vector<std::pair<int, int>> out;
        for (const RingFixStopNamed& e : r.named) out.push_back(arcs[static_cast<std::size_t>(e.arc)]);
        return out;
    }
    std::vector<std::pair<int, int>> edges(const RingFixStopTestResult& r) const {
        std::vector<std::pair<int, int>> out;
        for (const int a : r.edges_with_station) out.push_back(arcs[static_cast<std::size_t>(a)]);
        return out;
    }
    int keptAt(const RingFixStopTestResult& r, int s) const {
        int n = 0;
        for (std::size_t j = 0; j < links.size(); ++j) n += links[j].first == s && r.kept[j] != 0;
        return n;
    }
};

using Arcs = std::vector<std::pair<int, int>>;
int kept(const RingFixStopTestResult& r) { return static_cast<int>(std::count(r.kept.begin(), r.kept.end(), 1)); }
std::vector<int> movedStations(const RingFixStopTestResult& r) {
    std::vector<int> out;
    for (const RingFixStopMoved& s : r.moved) out.push_back(s.station);
    return out;
}

}  // namespace

// ---- The tail and the bars ----

TEST(RingFixStopStation, TheLogTailOfThreeDegrees) {
    EXPECT_NEAR(ringFixStopLogTail(24.4, 3), -10.789781940283683, 1e-9);
    EXPECT_NEAR(ringFixStopLogTail(1200.0, 3), -596.6799199484528, 1e-3);
    EXPECT_NEAR(ringFixStopLogTail(1000.0, 3), ringFixStopLogTail(1000.0 + 1e-6, 3), 1e-3);   // the two forms meet
    EXPECT_NEAR(ringFixStopLogTail(chiSquareUpperQuantile(kStationLevel, 3), 3), std::log(kStationLevel), 1e-6);
    EXPECT_DOUBLE_EQ(ringFixStopLogTail(0.0, 3), 0.0);
}

// ---- The joint test with the stations asked ----

TEST(RingFixStopStation, NothingWrongNamesNobody) {
    const Net n(8, 9);
    EXPECT_NEAR(n.in.Q.sum() / 793391.789159161, 1.0, 1e-9) << "the network of the expected values";
    const RingFixStopTestResult r = n.test();
    ASSERT_TRUE(r.valid);
    EXPECT_TRUE(r.moved.empty());
    EXPECT_TRUE(r.named.empty());
    EXPECT_EQ(kept(r), 56);
}

// The station is named and keeps its integers but for two on which a slip could have been missed.  Without the question no arc
// reaches its bound here, and the old integers would hold the station where it no longer stands.
TEST(RingFixStopStation, AMoveAloneOpensTheStationAndKeepsItsIntegers) {
    Net n(8, 9);
    const Eigen::Vector3d d(0.12, -0.06, 0.0);
    n.shift(3, d);
    const RingFixStopTestResult r = n.test();
    ASSERT_EQ(r.moved.size(), 1u);
    EXPECT_EQ(r.moved[0].station, 3);
    EXPECT_EQ(r.moved[0].dof, 3);
    EXPECT_NEAR(r.moved[0].T / 46.904735, 1.0, 1e-6);
    EXPECT_NEAR(r.moved[0].bar, 24.4624, 1e-3);
    EXPECT_LT((r.moved[0].offset_enu - d).norm(), 1e-6);
    EXPECT_FALSE(r.moved[0].slipped);
    EXPECT_TRUE(r.named.empty());
    EXPECT_TRUE(r.edges_with_station.empty()) << "its tree edge is right and stays";
    EXPECT_EQ(n.of(r.moved_unproven), (Arcs{{3, 1}, {3, 3}}));
    EXPECT_TRUE(r.with_station.empty());
    EXPECT_EQ(kept(r), 54);
    EXPECT_LT(r.max_station, 1e-6);

    Net blind = n;
    blind.in.asked.clear();
    const RingFixStopTestResult b = blind.test();
    EXPECT_TRUE(b.moved.empty());
    EXPECT_TRUE(b.named.empty());
    EXPECT_NEAR(b.max_T_kept / 8.835, 1.0, 1e-3);
    EXPECT_EQ(kept(b), 56);
}

TEST(RingFixStopStation, ASmallMoveIsNotSeen) {
    Net n(8, 9);
    n.shift(3, {0.03, -0.02, 0.0});
    const RingFixStopTestResult r = n.test();
    EXPECT_TRUE(r.moved.empty());
    EXPECT_NEAR(r.max_station, 0.1348, 1e-4);
    EXPECT_EQ(kept(r), 56);
}

// With an arc of its own named beside it the station keeps no old integer.
TEST(RingFixStopStation, AMoveWithASlipThereGivesUpTheStationsLinks) {
    Net n(8, 9);
    n.shift(3, {0.20, -0.10, 0.0}).slip(3, 5, 2, 0);
    const RingFixStopTestResult r = n.test();
    EXPECT_EQ(movedStations(r), std::vector<int>{3});
    EXPECT_NEAR(r.moved[0].T / 105.750174, 1.0, 1e-6);
    EXPECT_TRUE(r.moved[0].slipped);
    EXPECT_EQ(n.named(r), (Arcs{{3, 5}}));
    EXPECT_EQ(n.keptAt(r, 3), 0);
    EXPECT_EQ(r.with_station.size(), 7u);
    EXPECT_EQ(kept(r), 48);
    EXPECT_EQ(n.edges(r), (Arcs{{3, 0}})) << "its tree edge goes with it";
}

TEST(RingFixStopStation, ThreeMovesAreFoundOneAfterTheOther) {
    Net n(8, 9);
    n.shift(2, {0.15, 0.10, 0.0}).shift(5, {-0.12, 0.12, 0.05}).shift(6, {0.03, -0.20, 0.0});
    const RingFixStopTestResult r = n.test();
    EXPECT_EQ(movedStations(r), (std::vector<int>{5, 6, 2}));
    ASSERT_EQ(r.moved.size(), 3u);
    EXPECT_NEAR(r.moved[0].T / 93.840306, 1.0, 1e-6);
    EXPECT_NEAR(r.moved[1].T / 74.226449, 1.0, 1e-6);
    EXPECT_NEAR(r.moved[2].T / 78.842126, 1.0, 1e-6);
    EXPECT_LT((r.moved[2].offset_enu - Eigen::Vector3d(0.15, 0.10, 0.0)).norm(), 1e-6) << "the last one, given the others";
    EXPECT_GT((r.moved[0].offset_enu - Eigen::Vector3d(-0.12, 0.12, 0.05)).norm(), 1e-3) << "the first, with the others still held";
    EXPECT_LT((r.moved[0].joint_enu - Eigen::Vector3d(-0.12, 0.12, 0.05)).norm(), 1e-6);
    EXPECT_LT((r.moved[1].joint_enu - Eigen::Vector3d(0.03, -0.20, 0.0)).norm(), 1e-6);
    EXPECT_LT((r.moved[2].joint_enu - Eigen::Vector3d(0.15, 0.10, 0.0)).norm(), 1e-6);
    EXPECT_TRUE(r.named.empty());
    EXPECT_EQ(n.of(r.moved_unproven), (Arcs{{2, 5}, {2, 7}, {5, 4}, {5, 6}, {5, 8}, {6, 2}, {6, 4}}));
    EXPECT_EQ(kept(r), 49);
}

// Three to four of ten stations moved, each its own way, under one sky.  No station at rest is named, no name is taken back, and
// where everyone who moved is named every displacement is the planted one.  A move of about 10 cm or less can stay under the
// bar: what the station moved then goes into the satellites' clocks and into the others' displacements.
TEST(RingFixStopStation, NoStationAtRestKeepsAName) {
    unsigned long long state = 1227;
    const auto next = [&state] { state = (state * 6364136223846793005ULL + 1442695040888963407ULL); return static_cast<double>(state >> 40) / static_cast<double>(1ULL << 24); };
    std::size_t taken_back = 0;
    for (int trial = 0; trial < 60; ++trial) {
        Net n(10, 9, {}, /*one_sky=*/true);
        std::map<int, Eigen::Vector3d> planted;
        while (static_cast<int>(planted.size()) < 3 + trial % 2) {
            const Eigen::Vector3d d(1.2 * next() - 0.6, 1.2 * next() - 0.6, 0.2 * next() - 0.1);
            planted[static_cast<int>(10.0 * next())] = d;
        }
        for (const auto& [s, d] : planted) n.shift(s, d);
        const RingFixStopTestResult r = n.test();
        taken_back += r.taken_back.size();
        for (const RingFixStopMoved& e : r.moved) {
            ASSERT_EQ(planted.count(e.station), 1u) << "trial " << trial << ", station " << e.station << " is at rest";
            if (r.named.empty() && r.moved.size() == planted.size())
                EXPECT_LT((e.joint_enu - planted.at(e.station)).norm(), 1e-6) << trial;
        }
        for (const auto& [s, d] : planted)
            if (d.head<2>().norm() > 0.20)
                EXPECT_EQ(std::count_if(r.moved.begin(), r.moved.end(), [s = s](const RingFixStopMoved& e) { return e.station == s; }), 1)
                    << "trial " << trial << ", station " << s;
    }
    EXPECT_EQ(taken_back, 0u) << "a displacement that is there was taken back";
}

// Slips are arcs still: a station is not named for one, nor for four at one station that no move explains.
TEST(RingFixStopStation, SlipsAreNamedAsArcs) {
    Net one(8, 9);
    one.slip(4, 3, 1, 1);
    const RingFixStopTestResult r = one.test();
    EXPECT_TRUE(r.moved.empty());
    EXPECT_EQ(one.named(r), (Arcs{{4, 3}}));
    EXPECT_EQ(one.of(r.doubted), (Arcs{{4, 1}, {4, 8}}));
    EXPECT_EQ(kept(r), 53);

    Net four(8, 9);
    four.slip(4, 1, 2, -1).slip(4, 3, -3, 1).slip(4, 5, 1, 3).slip(4, 7, -2, -3);
    const RingFixStopTestResult q = four.test();
    EXPECT_TRUE(q.moved.empty());
    EXPECT_EQ(four.named(q), (Arcs{{4, 3}, {4, 1}, {4, 5}, {4, 7}}));
    EXPECT_EQ(kept(q), 51);
}

// A receiver that restarted in the stop: every arc of the station is off.  Three numbers explain part of it, so it is named as
// moved; its arcs beside it say what it is, and none of its old integers stays.
TEST(RingFixStopStation, ARestartedReceiverKeepsNoInteger) {
    Net n(8, 9);
    const int slips[9][2] = {{1, 2}, {-3, 1}, {2, 2}, {-1, -2}, {3, 0}, {1, 1}, {-2, 3}, {0, -1}, {2, -3}};
    for (int k = 0; k < 9; ++k) n.slip(4, k, slips[k][0], slips[k][1]);
    const RingFixStopTestResult r = n.test();
    EXPECT_EQ(movedStations(r), std::vector<int>{4});
    EXPECT_TRUE(r.moved[0].slipped);
    EXPECT_EQ(n.keptAt(r, 4), 0);
    EXPECT_EQ(kept(r), 48) << "every link of the others stays";
    EXPECT_EQ(n.edges(r), (Arcs{{4, 0}}));
}

// The same at the station that holds the tree.  Six of its nine edges are named; the displacement explains the other three well
// enough, and they are as wrong.  They go with the station, and every link of the others stays to take their places.
TEST(RingFixStopStation, ARestartedReceiverGivesUpEveryTreeEdge) {
    Net n(8, 9);
    const int slips[9][2] = {{1, 2}, {-3, 1}, {2, 2}, {-1, -2}, {3, 0}, {1, 1}, {-2, 3}, {0, -1}, {2, -3}};
    for (int k = 0; k < 9; ++k) n.slip(0, k, slips[k][0], slips[k][1]);
    const RingFixStopTestResult r = n.test();
    ASSERT_EQ(movedStations(r), std::vector<int>{0});
    EXPECT_NEAR(r.moved[0].T / 28932.742087, 1.0, 1e-6);
    EXPECT_EQ(n.named(r), (Arcs{{0, 8}, {0, 7}, {0, 4}, {0, 6}, {0, 1}, {0, 3}}));
    EXPECT_EQ(n.edges(r), (Arcs{{0, 0}, {0, 2}, {0, 5}}));
    EXPECT_EQ(kept(r), 56);
}

// Four arcs: the displacement and the clock explain them all.  Slipped or moved, the station gives up every link.
TEST(RingFixStopStation, AStationOfFourArcsKeepsNoInteger) {
    const std::map<int, std::vector<int>> seen{{7, {0, 1, 2, 3}}};
    Net slipped(8, 9, seen);
    slipped.slip(7, 0, 2, 1).slip(7, 1, -1, 3).slip(7, 2, 3, -2).slip(7, 3, 1, 1);
    // It is named as moved first, for the largest part of the four slips; with two of its arcs named as well nothing speaks for a
    // displacement any more, and the name is taken back.
    const RingFixStopTestResult r = slipped.test();
    EXPECT_TRUE(r.moved.empty());
    EXPECT_EQ(r.taken_back, std::vector<int>{7});
    EXPECT_EQ(slipped.named(r), (Arcs{{7, 2}, {7, 1}})) << "without the name both arcs have both bands, and nothing is left over";
    EXPECT_EQ(slipped.keptAt(r, 7), 0);
    EXPECT_EQ(kept(r), 48);

    Net moved(8, 9, seen);
    moved.shift(7, {0.25, 0.20, 0.0});
    const RingFixStopTestResult q = moved.test();
    EXPECT_EQ(movedStations(q), std::vector<int>{7});
    EXPECT_EQ(q.moved[0].dof, 2) << "one direction is known no better than the opened sigma";
    EXPECT_NEAR(q.moved[0].T / 59.777661, 1.0, 1e-6);
    EXPECT_TRUE(q.named.empty());
    EXPECT_EQ(moved.of(q.moved_unproven), (Arcs{{7, 1}, {7, 2}, {7, 3}}));
}

// A named tree edge (station 0's to satellite 8) with one link left through it, on which nothing is left to find a slip with.
// Such a link stays as the edge's stand-in, except at a station named as moved: there it goes, and no link is left through the
// edge.  The next election then answers in_place.
TEST(RingFixStopStation, AStandInWithoutPowerGoesWithAStationThatMoved) {
    std::map<int, std::vector<int>> seen;
    for (int s = 1; s < 5; ++s) seen[s] = {0, 1, 2, 3, 4, 5, 6, 7};
    Net rest(8, 9, seen);
    rest.slip(0, 8, 9, 7).slip(5, 8, 2, 1).slip(6, 8, -1, 2);
    Net moved = rest;
    moved.shift(7, {0.25, 0.20, 0.0});
    const std::size_t stand_in = static_cast<std::size_t>(rest.in.own_link[static_cast<std::size_t>(rest.at.at({7, 8}))]);

    const RingFixStopTestResult a = rest.test();
    EXPECT_TRUE(a.moved.empty());
    ASSERT_EQ(rest.named(a), (Arcs{{0, 8}, {6, 8}, {5, 8}}));
    EXPECT_DOUBLE_EQ(a.power[static_cast<std::size_t>(rest.at.at({7, 8}))], -1.0);
    EXPECT_EQ(a.kept[stand_in], 1);
    EXPECT_EQ(a.named[0].links_through, 1);

    const RingFixStopTestResult b = moved.test();
    EXPECT_EQ(movedStations(b), std::vector<int>{7});
    ASSERT_EQ(moved.named(b), (Arcs{{0, 8}, {6, 8}, {5, 8}}));
    EXPECT_FALSE(b.moved[0].slipped) << "the arcs named are other stations'";
    EXPECT_EQ(b.kept[stand_in], 0);
    EXPECT_EQ(moved.of(b.moved_unproven), (Arcs{{7, 2}, {7, 6}, {7, 7}, {7, 8}}));
    EXPECT_EQ(b.named[0].links_through, 0);
}

// The known limit.  Under one sky a move that all stations share goes into the satellites' clocks.  With three of nine
// stations moved as one block the three are named; with six of nine it is the three at rest.
TEST(RingFixStopStation, MoreThanHalfAsOneBlockNamesTheStationsAtRest) {
    const Eigen::Vector3d d(0.30, 0.10, 0.0);
    Net third(9, 9, {}, /*one_sky=*/true), most(9, 9, {}, /*one_sky=*/true);
    for (const int s : {3, 5, 7}) third.shift(s, d);
    for (int s = 3; s < 9; ++s) most.shift(s, d);
    std::vector<int> a = movedStations(third.test()), b = movedStations(most.test());
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    EXPECT_EQ(a, (std::vector<int>{3, 5, 7}));
    EXPECT_EQ(b, (std::vector<int>{0, 1, 2}));
}

// The same region with five of its six moved stations read by route D, which measures each station by itself.  Their displacement
// is unknown from the start, the sixth is in the minority now and is named, and nobody at rest is.
TEST(RingFixStopStation, WithRouteDsStationsTheRestOfABlockIsNamed) {
    Net n(9, 9, {}, /*one_sky=*/true);
    for (int s = 3; s < 9; ++s) n.shift(s, {0.30, 0.10, 0.0});
    n.in.opened = {3, 4, 5, 6, 7};
    n.in.asked  = {0, 1, 2, 8};
    const RingFixStopTestResult r = n.test();
    ASSERT_EQ(movedStations(r), (std::vector<int>{3, 4, 5, 6, 7, 8}));
    for (std::size_t i = 0; i < 6; ++i) EXPECT_EQ(r.moved[i].known, i < 5) << i;
    EXPECT_NEAR(r.moved[5].T / 217.19191, 1.0, 1e-6);
    EXPECT_LT((r.moved[5].offset_enu - Eigen::Vector3d(0.30, 0.10, 0.0)).norm(), 1e-6);
    EXPECT_TRUE(r.named.empty());
    EXPECT_EQ(kept(r), 52);
    for (const int s : {1, 2}) EXPECT_EQ(n.keptAt(r, s), 8) << s;
}

// A station of which an arc has no line of sight cannot be asked; without a level nobody is.
TEST(RingFixStopStation, WithoutALineOfSightOrALevelNobodyIsAsked) {
    Net n(8, 9);
    n.shift(3, {0.12, -0.06, 0.0});
    Net blind = n;
    blind.in.move(blind.at.at({3, 5}), 1) = std::numeric_limits<double>::quiet_NaN();
    EXPECT_TRUE(blind.test().moved.empty());
    Net level = n;
    level.in.station_level = 0.0;
    EXPECT_TRUE(level.test().moved.empty());
}

// ---- Which of the named are opened ----

TEST(RingFixStopStation, TheFramesFloorRefusesTheSmallest) {
    RingFixStopAsk ask;
    ask.frame_stations = 5;
    std::vector<RingFixStopMoved> moved;
    for (int s = 0; s < 4; ++s) {
        StationOpenCandidate c;
        c.station = s;
        c.in_frame = true;
        ask.facts[s] = c;
        RingFixStopMoved m;
        m.station = s;
        m.T = 30.0 + 10.0 * s;
        m.bar = 24.4;
        moved.push_back(m);
    }
    const StationOpenDecision d = ringFixStopOpenings(ask, moved, 0.5);
    EXPECT_EQ(d.open, (std::vector<int>{3, 2})) << "two of five may leave the frame, the largest first";
    ASSERT_EQ(d.refused.size(), 2u);
    for (const auto& [s, why] : d.refused) EXPECT_EQ(why, StationOpenRefusal::FrameFloor) << s;
    EXPECT_TRUE(ringFixStopOpenings(ask, {}, 0.5).open.empty());
}

// ---- A run with the key on ----

namespace {

constexpr double kHourS = 3630.0;
constexpr double kTow = 270000.0;   // the first epoch after the stop

bool load(GnssConfig& cfg, const std::function<void(nlohmann::json&)>& set, std::string* why = nullptr) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.001;
    n["station_position_sigma_u_m"] = 0.002;
    n["station_open_response"]      = true;
    n["stop_windup_walk"]           = true;
    n["ring_fix"]["network_stop_s"]             = 300.0;
    n["ring_fix"]["network_stop_test_level"]    = 0.001;
    n["ring_fix"]["network_stop_test_stations"] = true;
    n["cycle_slip"]["if_phase_td_wet_delay"]    = true;
    set(n);
    const fs::path p = gnss_test::tempDir() / "gnss_ring_fix_stop_station.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception& e) { ok = false; if (why != nullptr) *why = e.what(); }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

const std::string kSig[2] = {"L1C", "L2W"};
std::string satName(int k) { return "G0" + std::to_string(k + 1); }
RingFixLinkId linkId(int s, int k) { return {s, satName(k), "L1C", "L2W"}; }

/// Five stations and eight satellites at the first epoch after an hour's stop.  The shared border: the satellites' phase
/// biases on two bands.  Station 0's ambiguities are pinned (the tree); the others' are held at their integers from before the
/// stop.  Every station has its three position columns with the rows of the position prior.  Noise-free phases.
struct Bed {
    static constexpr int kSta = 5, kSat = 8;
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;
    SolveDatum                      datum;
    Eigen::VectorXd                 x_s;
    std::vector<Eigen::Vector3d>    moved;
    std::map<std::tuple<int, int, int>, int> slipped;   ///< Whole cycles added inside the stop, by (station, satellite, band).
    double                          now_s{0.0};

    static int col(int k, int b) { return 2 * k + b; }
    static double bias(int k, int b) { return 0.05 * k - 0.11 * b; }
    static long long integer(int s, int k, int b) { return 10 * s + k - 3 * b; }

    Bed(std::vector<Eigen::Vector3d> d, const std::function<void(nlohmann::json&)>& set = [](nlohmann::json&) {},
        std::map<std::tuple<int, int, int>, int> cycles = {}, int route_d = -1)
        : moved(std::move(d)), slipped(std::move(cycles)) {
        std::string why;
        EXPECT_TRUE(load(cfg, set, &why)) << why;
        fx = std::make_unique<NetworkTestRun>(cfg);
        moved.resize(kSta, Eigen::Vector3d::Zero());
        now_s = TimeUtils::continuousGpsSeconds(GnssTime{2313, kTow});
        NetworkRunContext& ctx = fx->ctx();
        ctx.carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().network_stop_s = 300.0;
        rf().network_stop_test_level = cfg.getNetworkConfig().ring_fix.network_stop_test_level;
        rf().network_stop_test_stations = cfg.getNetworkConfig().ring_fix.network_stop_test_stations;
        rf().max_gap_s = 900.0;
        rf().resume_response = RingFixResumeResponse::Release;
        rf().stop.last_epoch_s = now_s - kHourS;
        ctx.carry.stop_return.last_stop_s = now_s;
        ctx.carry.stop_return.last_gap_s = kHourS;
        for (int s = 0; s < kSta; ++s) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "STA" + std::to_string(s);
            fx->setup().stations.back().ecef = Eigen::Vector3d(4027893.70, 307045.80, 4919475.10);
            net::StationPositionCarry& pc = net::put(ctx.entities.stations, StationId{s}, &net::StationState::pos);
            for (std::optional<LocalCarry>& a : pc.enu) a = LocalCarry{0.0, 1e-6, now_s - kHourS};
            pc.first_s = now_s - 4.0 * 3600.0;
            if (s == route_d) {   // opened at this epoch, before the solve
                net::StationPositionOpening o;
                o.open_s = now_s;
                o.sigma_h_m = fx->ctx().knobs.open_sigma_h_m;
                o.sigma_u_m = fx->ctx().knobs.open_sigma_u_m;
                o.route = 'D';
                pc.opening = o;
            }
            for (int k = 0; k < kSat; ++k) {
                ctx.carry.stop_return.through.insert({s, satName(k)});
                if (s == 0) continue;
                RingFixLink& L = rf().links[linkId(s, k)];
                L.lambda1 = kLambda[0];
                L.lambda2 = kLambda[1];
                L.held = true;
                L.n1 = integer(s, k, 0);
                L.n2 = integer(s, k, 1);
                L.decided_s = L.stamp1 = L.stamp2 = now_s - 3.0 * 3600.0;
            }
        }
        epochAt(kTow, kHourS);
        networkRingFixNetworkStop(fx->run(), fx->ep());
        build();
        heldSide(Eigen::Vector3d::Zero());
    }
    /// The slip test's values over the stop at twenty more stations, which the bed does not solve: the side that stays held, moved
    /// by @p enu.
    void heldSide(const Eigen::Vector3d& enu) {
        std::vector<HeldSideValue>& values = fx->ep().events.slip.stop_values;
        values.clear();
        const auto llh = Coordinates::ecefToLlh(fx->setup().stations.front().ecef);
        for (int i = 0; i < 20; ++i) {
            net::put(fx->ctx().entities.stations, StationId{100 + i}, &net::StationState::pos).first_s = now_s - 4.0 * 3600.0;
            for (int k = 0; k < kSat; ++k) {
                const Eigen::Vector3d e = sky(1 + i % 4, k).e;
                values.push_back({100 + i, satName(k), -e.dot(enu) + 0.01 * i + 0.002 * std::sin(12.9898 * i + 78.233 * k),
                                  Coordinates::enuToEcef(e, llh), 1.0});
            }
        }
    }
    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    void epochAt(double tow, double dt) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{2313, tow});
        e.clock = EpochClock{dt, TimeUtils::continuousGpsSeconds(e.se.time), true};
        fx->ctx().counters.n_loop_epochs = 240;
    }
    void build() {
        NetworkEpoch& e = fx->ep();
        NetworkEstimator& est = fx->est();
        est.reset();
        for (int k = 0; k < kSat; ++k)
            for (int b = 0; b < 2; ++b) EXPECT_EQ(est.registerPhaseBias(satName(k), kSig[b]), col(k, b));
        est.beginEpoch();
        std::vector<StationAssembly>& A = e.assembly.asm_res;
        A.assign(kSta, StationAssembly{});
        e.assembly.est_index_of.assign(kSta, -1);
        const int na = 2 * kSat;
        for (int s = 0; s < kSta; ++s) {
            StationAssembly& R = A[static_cast<std::size_t>(s)];
            const int pins = s == 0 ? na : 0, rows = na + pins + 3;
            R.ok = true;
            R.A_s = Eigen::MatrixXd::Zero(rows, na);
            R.A_r = Eigen::MatrixXd::Zero(rows, na + 3);
            R.w = Eigen::VectorXd::Zero(rows);
            R.y = Eigen::VectorXd::Zero(rows);
            R.row_pos_enu = Eigen::MatrixXd::Zero(na, 3);
            R.n_data_rows = na;
            for (int k = 0; k < kSat; ++k)
                for (int b = 0; b < 2; ++b) {
                    const int c = col(k, b);
                    const Eigen::Vector3d u = -sky(s, k).e;
                    R.A_s(c, c) = R.A_r(c, c) = 1.0;
                    R.A_r.block(c, na, 1, 3) = u.transpose();
                    R.row_pos_enu.row(c) = u.transpose();
                    R.w(c) = 1.0 / (0.003 * 0.003);
                    const auto slip = slipped.find({s, k, b});
                    const long long n_now = integer(s, k, b) + (slip == slipped.end() ? 0 : slip->second);
                    R.y(c) = bias(k, b) + kLambda[b] * static_cast<double>(n_now) + u.dot(moved[static_cast<std::size_t>(s)]);
                    R.row_tags.push_back(makeRowTag(ContributionKind::DataPhase, satName(k), kSig[b]));
                    R.pl_amb.push_back({c, satName(k), kSig[b], 0.0, satName(k) + "_" + kSig[b]});
                    if (s == 0) {
                        R.A_r(na + c, c) = 1.0;
                        R.w(na + c) = 1e10;
                        R.y(na + c) = kLambda[b] * static_cast<double>(integer(s, k, b));
                    } else if (rf().links.at(linkId(s, k)).held) {
                        R.carry_cols.push_back(c);
                        R.carry_tags.push_back(makeRowTag(ContributionKind::PriorAmbiguityRingHold, satName(k), kSig[b]));
                    }
                }
            if (s == 0)
                for (int k = 0; k < kSat; ++k)
                    for (int b = 0; b < 2; ++b) R.row_tags.push_back(makeRowTag(ContributionKind::AmbiguityPin, satName(k), kSig[b]));
            const net::StationPositionCarry* pc = net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::pos);
            for (int a = 0; a < 3; ++a) {
                const int row = na + pins + a;
                R.pl_pos[static_cast<std::size_t>(a)] = na + a;
                R.pos_prior_row[static_cast<std::size_t>(a)] = row;
                R.A_r(row, na + a) = 1.0;
                R.w(row) = stationPositionPriorRow(fx->ctx().knobs, pc, "STA" + std::to_string(s), a, now_s, now_s - kHourS).w;
                R.row_tags.push_back(RowTag{});
            }
            const Eigen::Index n = static_cast<Eigen::Index>(R.carry_cols.size());
            R.carry_dNrr = Eigen::VectorXd::Constant(n, 1e8);
            R.carry_dur = Eigen::VectorXd::Zero(n);
            for (Eigen::Index i = 0; i < n; ++i) {
                const int c = static_cast<int>(R.carry_cols[static_cast<std::size_t>(i)]);
                R.carry_dur(i) = 1e8 * kLambda[c % 2] * static_cast<double>(integer(s, c / 2, c % 2));
            }
            const std::size_t slot = est.addStation(R.A_s, R.A_r, R.w, R.y);
            e.assembly.est_index_of[static_cast<std::size_t>(s)] = static_cast<int>(slot);
            if (!R.carry_cols.empty()) est.addStationPrior(slot, R.carry_cols, R.carry_dNrr, R.carry_dur);
        }
        x_s = est.solve(datum.plan.shared_datum);
    }
    EpochAction test() {
        NetworkEpoch& e = fx->ep();
        return networkRingFixStopTest(fx->run(), e, datum, e.ws, e.assembly.est_index_of, e.dd_build, x_s);
    }
    Eigen::Vector3d position(int s) {
        return fx->est().reconstructStation(static_cast<std::size_t>(fx->ep().assembly.est_index_of[static_cast<std::size_t>(s)]), x_s).segment<3>(2 * kSat);
    }
    double worstBias() const {
        double w = 0.0;
        for (int k = 0; k < kSat; ++k)
            for (int b = 0; b < 2; ++b) w = std::max(w, std::abs(x_s(col(k, b)) - bias(k, b)));
        return w;
    }
    int held(int s) {
        int n = 0;
        for (int k = 0; k < kSat; ++k) n += rf().links.at(linkId(s, k)).held;
        return n;
    }
    const net::StationPositionCarry* carry(int s) { return net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::pos); }
};

const std::vector<Eigen::Vector3d> kMoveAt2{{0, 0, 0}, {0, 0, 0}, {0.35, -0.22, 0.05}, {0, 0, 0}, {0, 0, 0}};

}  // namespace

// Station 2 moved by 41 cm inside the stop.  The primary solve, every integer in it, spreads the move over the biases.  The test
// names the station and no arc, the last solve opens its position and holds its integers: the move is read off at millimetres.
TEST(RingFixStopStationStage, TheStationIsOpenedInTheLastSolveWithItsIntegers) {
    Bed bed(kMoveAt2);
    const double before = bed.worstBias();
    EXPECT_GT(before, 0.02);
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const EpochWorkspace& ws = bed.fx->ep().ws;
    ASSERT_EQ(ws.positions_opened.size(), 1u);
    EXPECT_EQ(ws.positions_opened.begin()->first, 2);
    EXPECT_DOUBLE_EQ(ws.positions_opened.begin()->second[0], bed.fx->ctx().knobs.open_sigma_h_m);
    EXPECT_TRUE(ws.we_culprits.pos_open.empty()) << "the T2 block empties those when it starts";
    EXPECT_GE(bed.held(2), 5);
    for (const int s : {1, 3, 4}) EXPECT_EQ(bed.held(s), Bed::kSat) << s;
    EXPECT_LT((bed.position(2) - kMoveAt2[2]).norm(), 0.01);
    EXPECT_LT(bed.worstBias(), 0.1 * before);

    const RingFixStopState& S = bed.rf().stop;
    EXPECT_EQ(S.station_readings, Bed::kSta - 1) << "station 0 has no arc in a loop without the chain's record";
    EXPECT_EQ(S.stations_moved, 1);
    EXPECT_EQ(S.stations_slipped, 0);
    EXPECT_EQ(S.stations_opened, 1);
    EXPECT_EQ(S.stations_refused, 0);
    EXPECT_EQ(S.released, S.moved_unproven);
    ASSERT_NE(bed.carry(2), nullptr);
    ASSERT_TRUE(bed.carry(2)->opening.has_value());
    EXPECT_EQ(bed.carry(2)->opening->route, 'A');
    EXPECT_FALSE(bed.carry(2)->opening->restart);
    EXPECT_FALSE(bed.carry(1)->opening.has_value());
    // Route A does not ask at this epoch, whatever its form.
    EXPECT_TRUE(networkRingFixStopAskedStations(bed.fx->run(), bed.fx->ep()));
    // One station is no group: route B's window stays shut.
    EXPECT_FALSE(bed.fx->ctx().carry.station_open.screenOnDemand(240));
}

/// The chain's record of the bed: the links' loops, each through station 0's edge of its satellite.
std::shared_ptr<ChainEpochObs> loopsThroughStation0() {
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    for (int s = 1; s < Bed::kSta; ++s)
        for (int k = 0; k < Bed::kSat; ++k)
            for (int b = 0; b < 2; ++b) {
                const auto arc = [&](int station) { return ArcId{StationId{station}, *SatId::parse(satName(k)), *SignalId::fromObsCode(System::GPS, kSig[b])}; };
                ChainChordCycle c;
                c.station = s;
                c.sat = satName(k);
                c.signal = kSig[b];
                c.cycle.terms = {{arc(s), 1}, {arc(0), -1}};
                chain->chords.push_back(c);
            }
    return chain;
}

// The receiver of station 0, which holds the tree, restarted in the stop: every edge is pinned at an integer that is wrong now.
// Each is loosened in the last solve and asked to leave at the next election; the other stations' links place the biases.
TEST(RingFixStopStationStage, EveryTreeEdgeOfARestartedReceiverLeaves) {
    const int slips[Bed::kSat][2] = {{1, 2}, {-3, 1}, {2, 2}, {-1, -2}, {3, 0}, {1, 1}, {-2, 3}, {0, -1}};
    std::map<std::tuple<int, int, int>, int> cycles;
    for (int k = 0; k < Bed::kSat; ++k)
        for (int b = 0; b < 2; ++b) cycles[{0, k, b}] = slips[k][b];
    Bed bed({}, [](nlohmann::json&) {}, cycles);
    bed.fx->ep().events.phase_datum.chain = loopsThroughStation0();
    EXPECT_GT(bed.worstBias(), 0.1);
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_EQ(S.edges_named, Bed::kSat);
    EXPECT_EQ(S.moved_edges_staying, 0);
    EXPECT_EQ(bed.rf().tree_edge.requests.size(), static_cast<std::size_t>(Bed::kSat));
    EXPECT_EQ(bed.fx->ep().ws.pins_loosened.size(), static_cast<std::size_t>(2 * Bed::kSat));
    for (int s = 1; s < Bed::kSta; ++s) EXPECT_EQ(bed.held(s), Bed::kSat) << s;
    EXPECT_LT(bed.worstBias(), 0.01);
}

// Station 0 moved and two of its edges slipped.  The test names the station and the two; the six others go with it, without a
// statistic of their own.
TEST(RingFixStopStationStage, TheTreeEdgesNotNamedGoWithTheirStation) {
    Bed bed(std::vector<Eigen::Vector3d>{Eigen::Vector3d(0.35, -0.22, 0.05)}, [](nlohmann::json&) {},
            {{{0, 1, 0}, 2}, {{0, 1, 1}, -1}, {{0, 4, 0}, -1}, {{0, 4, 1}, 3}});
    bed.fx->ep().events.phase_datum.chain = loopsThroughStation0();
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_EQ(S.stations_moved, 1);
    EXPECT_EQ(S.stations_slipped, 1);
    EXPECT_EQ(S.stations_opened, 1);
    EXPECT_EQ(S.edges_named, Bed::kSat);
    EXPECT_EQ(S.moved_edges, 6);
    EXPECT_EQ(S.moved_edges_staying, 0);
    EXPECT_EQ(bed.rf().tree_edge.requests.size(), static_cast<std::size_t>(Bed::kSat));
    EXPECT_EQ(bed.fx->ep().ws.pins_loosened.size(), static_cast<std::size_t>(2 * Bed::kSat));
    for (int s = 1; s < Bed::kSta; ++s) EXPECT_EQ(bed.held(s), Bed::kSat) << s;
    EXPECT_LT(bed.worstBias(), 0.01);
}

// The same stop without the question: nobody is opened, and links go.
TEST(RingFixStopStationStage, WithoutTheKeyNobodyIsOpened) {
    Bed bed(kMoveAt2, [](nlohmann::json& n) { n["ring_fix"].erase("network_stop_test_stations"); });
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_TRUE(bed.fx->ep().ws.positions_opened.empty());
    EXPECT_LT(bed.held(2), Bed::kSat);
    EXPECT_FALSE(bed.carry(2)->opening.has_value());
    EXPECT_EQ(bed.rf().stop.station_readings, 0);
    EXPECT_TRUE(bed.rf().stop.stations_asked.empty());
    EXPECT_FALSE(networkRingFixStopAskedStations(bed.fx->run(), bed.fx->ep()));
}

TEST(RingFixStopStationStage, NothingMovedChangesNothing) {
    Bed bed({});
    const Eigen::VectorXd primary = bed.x_s;
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_LT((bed.x_s - primary).cwiseAbs().maxCoeff(), 1e-9);
    EXPECT_TRUE(bed.fx->ep().ws.positions_opened.empty());
    EXPECT_EQ(bed.rf().stop.stations_moved, 0);
    EXPECT_EQ(bed.rf().stop.accepted, 4 * Bed::kSat);
}

// The other stations moved and station 2 is at rest: the integers are the same and name station 2 all the same.  The held side's own
// values say that it moved, so nobody is opened; station 2 keeps its position and gives up its links.
TEST(RingFixStopStationStage, WhereTheHeldSideMovedNobodyIsOpened) {
    Bed bed(kMoveAt2);
    bed.heldSide(-kMoveAt2[2]);
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_TRUE(S.held_side.solved);
    EXPECT_EQ(S.stations_moved, 1);
    EXPECT_EQ(S.stations_side_moved, 1);
    EXPECT_EQ(S.stations_undecided, 0);
    EXPECT_EQ(S.stations_opened, 0);
    EXPECT_EQ(S.stations_refused, 0) << "the floor did not refuse it";
    EXPECT_TRUE(bed.fx->ep().ws.positions_opened.empty());
    EXPECT_FALSE(bed.carry(2)->opening.has_value());
    EXPECT_EQ(bed.held(2), 0);
    for (const int s : {1, 3, 4}) EXPECT_EQ(bed.held(s), Bed::kSat) << s;
}

// Six of the twenty moved and are open already, with no arc under test: they are in no list of the test and are not held.  Counted
// as held they would mix the side.
TEST(RingFixStopStationStage, AStationThatIsOpenIsNotHeld) {
    Bed bed(kMoveAt2);
    std::vector<HeldSideValue>& values = bed.fx->ep().events.slip.stop_values;
    const auto llh = Coordinates::ecefToLlh(bed.fx->setup().stations.front().ecef);
    for (HeldSideValue& v : values)
        if (v.station >= 114) v.value_m -= v.los.dot(Coordinates::enuToEcef(-kMoveAt2[2], llh));
    for (int s = 114; s < 120; ++s) {
        net::StationPositionOpening o;
        o.open_s = bed.now_s - 7200.0;
        net::put(bed.fx->ctx().entities.stations, StationId{s}, &net::StationState::pos).opening = o;
    }
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_EQ(S.held_side.stations, 14);
    EXPECT_LT(S.held_side.move_m.norm(), 0.02);
    EXPECT_EQ(S.stations_opened, 1);
    EXPECT_EQ(S.stations_undecided, 0);
}

// Without a value over the stop nothing decides, and nobody is opened on the size of a side.
TEST(RingFixStopStationStage, WithoutValuesOverTheStopNobodyIsOpened) {
    Bed bed(kMoveAt2);
    bed.fx->ep().events.slip.stop_values.clear();
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_FALSE(S.held_side.solved);
    EXPECT_EQ(S.stations_undecided, 1);
    EXPECT_EQ(S.stations_opened, 0);
    EXPECT_TRUE(bed.fx->ep().ws.positions_opened.empty());
    EXPECT_EQ(bed.held(2), 0);
}

// Station 2 is opened already at this epoch, as route D opens one before the solve.  It is taken as moved and not asked; its
// record is route D's and stays so.
TEST(RingFixStopStationStage, AStationRouteDOpenedIsTakenAsMoved) {
    Bed bed(kMoveAt2, [](nlohmann::json&) {}, {}, /*route_d=*/2);
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    const RingFixStopState& S = bed.rf().stop;
    EXPECT_EQ(S.stations_route_d, 1);
    EXPECT_EQ(S.stations_moved, 0);
    EXPECT_EQ(S.stations_opened, 0);
    EXPECT_EQ(S.stations_asked.count(2), 0u);
    EXPECT_TRUE(bed.fx->ep().ws.positions_opened.empty());
    EXPECT_EQ(bed.carry(2)->opening->route, 'D');
    EXPECT_GE(bed.held(2), 5);
    for (const int s : {1, 3, 4}) EXPECT_EQ(bed.held(s), Bed::kSat) << s;
    EXPECT_LT((bed.position(2) - kMoveAt2[2]).norm(), 0.01);
    EXPECT_LT(bed.worstBias(), 0.01);
}

// ---- Who is asked ----

TEST(RingFixStopAsked, HeldStationsOnceForEachStopAtTheStopsShare) {
    Bed bed({});
    NetworkRun& run = bed.fx->run();
    const NetworkEpoch& ep = bed.fx->ep();
    const std::vector<std::pair<int, std::string>> arcs{{0, "G01"}, {1, "G01"}, {2, "G02"}};
    RingFixStopAsk ask = networkRingFixStopStationsToAsk(run, ep, arcs);
    EXPECT_EQ(ask.facts.size(), 3u) << "those with an arc under test";
    EXPECT_EQ(ask.share, Bed::kSta) << "every held station shares the level";
    const double rate = run.ctx.knobs.open_move_false_per_day * kHourS / 86400.0;
    EXPECT_NEAR(1.0 - std::pow(1.0 - ask.level, Bed::kSta), rate, 1e-9);

    // A station in its first minutes and one that is open are not asked and share nothing.
    net::put(run.ctx.entities.stations, StationId{1}, &net::StationState::pos).first_s = bed.now_s - 60.0;
    ask = networkRingFixStopStationsToAsk(run, ep, arcs);
    EXPECT_EQ(ask.facts.count(1), 0u);
    EXPECT_EQ(ask.share, Bed::kSta - 1);

    // Asked once: a station that comes back later is asked then, at the level of the stop and not of the epoch's step.
    bed.rf().stop.stations_asked = {0, 2};
    ask = networkRingFixStopStationsToAsk(run, ep, {{0, "G01"}, {2, "G02"}, {3, "G03"}});
    EXPECT_EQ(ask.facts.size(), 1u);
    EXPECT_EQ(ask.facts.begin()->first, 3);

    bed.rf().network_stop_test_stations = false;
    EXPECT_TRUE(networkRingFixStopStationsToAsk(run, ep, arcs).facts.empty());
}

TEST(RingFixStopAsked, TheNextStopAsksAgain) {
    Bed bed({});
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_EQ(bed.rf().stop.stations_asked, (std::set<int>{1, 2, 3, 4}));
    bed.epochAt(kTow + kHourS, kHourS);
    networkRingFixNetworkStop(bed.fx->run(), bed.fx->ep());
    EXPECT_TRUE(bed.rf().stop.stations_asked.empty());
    EXPECT_FALSE(networkRingFixStopAskedStations(bed.fx->run(), bed.fx->ep()));
}

// ---- The run-end line and the loader ----

TEST(RingFixStopStationReport, TheRunEndLineAddsTheStations) {
    RingFixStopState s;
    s.stops = 1;
    s.stations_route_d = 7;
    s.station_readings = 54;
    s.stations_moved = 3;
    s.stations_slipped = 1;
    s.stations_opened = 2;
    s.stations_refused = 1;
    s.stations_taken_back = 4;
    s.stations_undecided = 3;
    s.stations_side_moved = 2;
    s.moved_released = 12;
    s.moved_unproven = 4;
    s.moved_edges = 5;
    s.moved_edges_staying = 1;
    s.route_a_silent = 1;
    const std::string off = ringFixStopRunEndText(300.0, s, 0.001, 0), on = ringFixStopRunEndText(300.0, s, 0.001, 0, true);
    EXPECT_EQ(off.find("Stations "), std::string::npos);
    EXPECT_EQ(on.substr(0, off.size()), off);
    EXPECT_EQ(on.substr(off.size()),
              "  Stations taken as moved from route D 7.  Stations asked whether they moved 54: 3 named (1 with an arc of their own named beside it; 4 more had their name taken back), 2 opened, 1 refused "
              "by the frame's floor, 3 left as they were with the stations that stayed held not shown at rest and 2 with those shown to have "
              "moved; 12 link(s) released with them, 4 more unproven with the displacement unknown, 5 tree edge(s) given up "
              "with them and 1 still pinned; route A of the "
              "earthquake response did not ask at 1 epoch(s).");
}

TEST(RingFixStopStationReport, WhatTheKeyNeeds) {
    GnssConfig ok, off, no_level, no_response, up_held, wet_left_in;
    EXPECT_TRUE(load(ok, [](nlohmann::json&) {}));
    EXPECT_TRUE(ok.getNetworkConfig().ring_fix.network_stop_test_stations);
    EXPECT_TRUE(load(off, [](nlohmann::json& n) { n["ring_fix"].erase("network_stop_test_stations"); }));
    EXPECT_FALSE(off.getNetworkConfig().ring_fix.network_stop_test_stations);
    EXPECT_FALSE(load(no_level, [](nlohmann::json& n) { n["ring_fix"].erase("network_stop_test_level"); }));
    EXPECT_FALSE(load(no_response, [](nlohmann::json& n) { n["station_open_response"] = false; }));
    EXPECT_FALSE(load(wet_left_in, [](nlohmann::json& n) { n["cycle_slip"].erase("if_phase_td_wet_delay"); }));
    EXPECT_FALSE(load(up_held, [](nlohmann::json& n) {
        n["station_position_sigma_u_m"] = 0.0;
        n["station_open_sigma_u_m"]     = 0.0;
    }));
}
