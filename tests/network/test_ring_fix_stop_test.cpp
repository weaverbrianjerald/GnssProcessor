/**
 * @file test_ring_fix_stop_test.cpp
 * @brief The held integers kept through a stop of the whole network and tested together
 *        (network.ring_fix.network_stop_test_level; network/ar/RingFixStopTest.hpp, network/ar/RingFixStop.hpp).
 *
 * RingFixStopJointTest, the pure test: the tails and the power against independent values (a numerical integral of the
 * Rice density, made outside the code), nothing wrong, a slip on a link's own arc, on a tree edge shared by several loops,
 * on two arcs, an arc in one band alone, a covariance that is not positive definite, the scale, the power per arc.
 * RingFixStopSuspend, the seam before the election: which links wait, which are released, what is left out and re-opened,
 * and the hold step that leaves a waiting link alone.
 * RingFixStopTestStage, the stage of the solve on a small network with a real estimator: the wrong link leaves the
 * solution and the right ones stay in it, a loop through an ended arc, a link nobody sees, the two failures.
 * The run-end line and the loader's refusals.
 */
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/ar/RingFixStop.hpp"
#include "network/ar/RingFixStopTest.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/slip/StopReturn.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveGlue.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)
constexpr double kLevel = 1e-3;

/// m links with independent floats of sigma @p s (cycles), each on an arc of its own (arc j = link j).
RingFixStopTestInput ownArcs(int m, double s) {
    RingFixStopTestInput in;
    in.w = Eigen::VectorXd::Zero(2 * m);
    in.Q = s * s * Eigen::MatrixXd::Identity(2 * m, 2 * m);
    in.level = kLevel;
    in.n_arcs = m;
    for (int j = 0; j < m; ++j) {
        in.own_link.push_back(j);
        for (int b = 0; b < 2; ++b) in.terms.push_back({j, b, j, 1});
    }
    return in;
}

/// @ref ownArcs plus one tree edge (arc m) that the loops of the links in @p coeffs run through, on both bands.
RingFixStopTestInput withTreeEdge(int m, double s, const std::vector<std::pair<int, int>>& coeffs) {
    RingFixStopTestInput in = ownArcs(m, s);
    in.n_arcs = m + 1;
    in.own_link.push_back(-1);
    for (const auto& [link, coeff] : coeffs)
        for (int b = 0; b < 2; ++b) in.terms.push_back({link, b, m, coeff});
    return in;
}

}  // namespace

// ---- The tails and the power ----

TEST(RingFixStopJointTest, TheLogTailIsTheChiSquaresOfOneAndTwoDegrees) {
    EXPECT_DOUBLE_EQ(ringFixStopLogTail(-2.0 * std::log(kLevel), 2), std::log(kLevel));
    EXPECT_NEAR(ringFixStopLogTail(4.0, 1), -3.090037153122087, 1e-9);
    EXPECT_NEAR(ringFixStopLogTail(1200.0, 1), -603.7708297705328, 2e-3);        // past the reach of erfc
    EXPECT_NEAR(ringFixStopLogTail(1000.0, 1), ringFixStopLogTail(1000.0 + 1e-6, 1), 2e-3);   // the two forms meet
    EXPECT_DOUBLE_EQ(ringFixStopLogTail(0.0, 2), 0.0);
    EXPECT_DOUBLE_EQ(ringFixStopLogTail(-1.0, 1), 0.0);
    EXPECT_TRUE(std::isfinite(ringFixStopLogTail(1e9, 1)));
}

TEST(RingFixStopJointTest, ThePowerIsTheNonCentralTail) {
    const double two[3][2] = {{1.0, 0.006852}, {10.0, 0.342063}, {25.0, 0.919205}};
    const double one[3][2] = {{1.0, 0.011004}, {10.0, 0.448976}, {25.0, 0.956318}};
    for (const auto& c : two) EXPECT_NEAR(ringFixStopPower(kLevel, 2, c[0]), c[1], 2e-6) << c[0];
    for (const auto& c : one) EXPECT_NEAR(ringFixStopPower(kLevel, 1, c[0]), c[1], 2e-6) << c[0];
    EXPECT_DOUBLE_EQ(ringFixStopPower(kLevel, 2, 0.0), kLevel);
    EXPECT_NEAR(ringFixStopPower(kLevel, 2, 5000.0), 1.0, 1e-12);
    EXPECT_NEAR(ringFixStopPower(kLevel, 2, 130.0), 1.0, 1e-9);   // the series, near where it hands over
}

// ---- The joint test ----

TEST(RingFixStopJointTest, NothingWrongReleasesNothing) {
    RingFixStopTestInput in = withTreeEdge(4, 0.15, {{0, 1}, {1, -1}, {2, 1}});
    in.w << 0.10, -0.12, 0.05, 0.14, -0.2, 0.1, 0.0, 0.08;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    EXPECT_TRUE(r.named.empty());
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1, 1, 1}));
    EXPECT_GT(r.max_T_kept, 0.0);
    EXPECT_LT(r.max_T_kept, -2.0 * std::log(kLevel));
}

TEST(RingFixStopJointTest, ASlipOnALinksOwnArcReleasesThatLinkAlone) {
    RingFixStopTestInput in = withTreeEdge(4, 0.15, {{0, 1}, {1, -1}, {2, 1}});
    in.w(2 * 1) += 1.0;   // link 1, its first band alone
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    ASSERT_EQ(r.named.size(), 1u);
    EXPECT_EQ(r.named[0].arc, 1);
    EXPECT_EQ(r.named[0].dof, 2);
    EXPECT_EQ(r.named[0].link, 1);
    EXPECT_NEAR(r.named[0].T, 1.0 / (0.15 * 0.15), 1e-9);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 0, 1, 1}));
    EXPECT_NEAR(r.max_T_kept, 0.0, 1e-12);
}

// The edge's slip moves the three loops through it, each by its own coefficient: one arc explains them.  The edge is named and
// no link is released: with the edge's shift unknown, the three agree with each other.
TEST(RingFixStopJointTest, ASlipOnATreeEdgeNamesTheEdgeAndKeepsItsLinks) {
    RingFixStopTestInput in = withTreeEdge(4, 0.15, {{0, 1}, {1, -1}, {2, 1}});
    for (const auto& [link, coeff] : std::vector<std::pair<int, int>>{{0, 1}, {1, -1}, {2, 1}})
        for (int b = 0; b < 2; ++b) in.w(2 * link + b) += coeff;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    ASSERT_EQ(r.named.size(), 1u);
    EXPECT_EQ(r.named[0].arc, 4);
    EXPECT_EQ(r.named[0].link, -1);
    EXPECT_EQ(r.named[0].links_through, 3);
    EXPECT_NEAR(r.named[0].T, 6.0 / (0.15 * 0.15), 1e-9);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1, 1, 1}));
    EXPECT_NEAR(r.max_T_kept, 0.0, 1e-9);
    EXPECT_DOUBLE_EQ(r.power[4], -1.0);   // the edge is out of the test
    for (int a = 0; a < 4; ++a) EXPECT_GE(r.power[static_cast<std::size_t>(a)], 0.0);
}

// A link that slipped beside the edge is still found among the edge's links, against the two others.
TEST(RingFixStopJointTest, ALinkThatSlippedBesideItsTreeEdgeIsReleasedAlone) {
    RingFixStopTestInput in = withTreeEdge(4, 0.15, {{0, 1}, {1, -1}, {2, 1}});
    for (const auto& [link, coeff] : std::vector<std::pair<int, int>>{{0, 1}, {1, -1}, {2, 1}})
        for (int b = 0; b < 2; ++b) in.w(2 * link + b) += 3 * coeff;
    in.w(2 * 2) += 2.0;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    ASSERT_EQ(r.named.size(), 2u);
    EXPECT_EQ(r.named[0].arc, 4);
    EXPECT_EQ(r.named[0].links_through, 2);
    EXPECT_EQ(r.named[1].link, 2);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1, 0, 1}));
}

// An edge with one link through it cannot be told from the link: the link is named, and the frame stays.
TEST(RingFixStopJointTest, ATieNamesTheLinkAndNotTheTreeEdge) {
    RingFixStopTestInput in = ownArcs(2, 0.15);
    in.n_arcs = 3;
    in.own_link = {-1, 0, 1};   // the edge has the lowest index
    in.terms = {{0, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}, {0, 1, 1, 1}, {1, 0, 2, 1}, {1, 1, 2, 1}};
    in.w(0) = in.w(1) = 1.0;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_EQ(r.named.size(), 1u);
    EXPECT_EQ(r.named[0].link, 0);
    EXPECT_EQ(r.kept, (std::vector<char>{0, 1}));
}

// On trees and slips drawn at random: every named edge keeps an accepted link, and the accepted links can place all of them
// (the edges' columns on them are independent).
TEST(RingFixStopJointTest, TheAcceptedLinksCanTakeThePlacesOfAllNamedEdges) {
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> sign(-1, 1), cycles(1, 3);
    int with_edges = 0;
    for (int draw = 0; draw < 200; ++draw) {
        const int m = 8, n_edges = 5;
        RingFixStopTestInput in = ownArcs(m, 0.15);
        in.n_arcs = m + n_edges;
        in.own_link.resize(static_cast<std::size_t>(m + n_edges), -1);
        Eigen::MatrixXd C = Eigen::MatrixXd::Zero(m, n_edges);
        for (int e = 0; e < n_edges; ++e)
            for (int j = 0; j < m; ++j) {
                const int c = sign(rng);
                C(j, e) = c;
                for (int b = 0; b < 2 && c != 0; ++b) in.terms.push_back({j, b, m + e, c});
            }
        for (int e = 0; e < 3; ++e) {   // three edges and one link slip
            const int k = cycles(rng);
            for (int j = 0; j < m; ++j)
                for (int b = 0; b < 2; ++b) in.w(2 * j + b) += k * C(j, e);
        }
        in.w(2 * (draw % m)) += 2.0;
        const RingFixStopTestResult r = ringFixStopJointTest(in);
        ASSERT_TRUE(r.valid);
        std::vector<int> edges;
        for (const RingFixStopNamed& e : r.named)
            if (e.link < 0) {
                edges.push_back(e.arc - m);
                EXPECT_GE(e.links_through, 1) << draw;
            }
        Eigen::MatrixXd D = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(edges.size()));
        for (std::size_t q = 0; q < edges.size(); ++q)
            for (int j = 0; j < m; ++j)
                if (r.kept[static_cast<std::size_t>(j)] != 0) D(j, static_cast<Eigen::Index>(q)) = C(j, edges[q]);
        if (edges.empty()) continue;
        ++with_edges;
        EXPECT_EQ(Eigen::ColPivHouseholderQR<Eigen::MatrixXd>(D).rank(), static_cast<Eigen::Index>(edges.size())) << draw;
    }
    EXPECT_GT(with_edges, 100);
}

TEST(RingFixStopJointTest, TwoArcsAreFoundOneAfterTheOtherOnCorrelatedFloats) {
    const int m = 6;
    RingFixStopTestInput in = ownArcs(m, 0.12);
    in.Q.array() += 9.0;   // a common part of three cycles: each float alone says nothing, the differences do
    in.w.setConstant(2.5);
    in.w(2 * 2) += 1.0;
    in.w(2 * 2 + 1) += 1.0;
    in.w(2 * 5 + 1) -= 2.0;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1, 0, 1, 1, 0}));
    ASSERT_EQ(r.named.size(), 2u);
    EXPECT_EQ(r.named[0].arc, 5);   // the larger one first
    EXPECT_EQ(r.named[1].arc, 2);
}

TEST(RingFixStopJointTest, AnArcInOneBandHasOneDegreeOfFreedom) {
    RingFixStopTestInput in = ownArcs(2, 0.1);
    in.n_arcs = 3;   // past the end of own_link: a tree edge
    in.terms.push_back({0, 1, 2, 1});   // a tree edge of the second band alone, in both loops
    in.terms.push_back({1, 1, 2, 1});
    in.w(1) = in.w(3) = 1.0;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    ASSERT_EQ(r.named.size(), 1u);
    EXPECT_EQ(r.named[0].arc, 2);
    EXPECT_EQ(r.named[0].dof, 1);
    EXPECT_NEAR(r.named[0].T, 200.0, 1e-9);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1}));
}

TEST(RingFixStopJointTest, TheScaleWidensTheTestAndTheUnprovenArcsAreSeen) {
    RingFixStopTestInput in = ownArcs(2, 0.2);
    in.w(0) = 1.0;
    EXPECT_EQ(ringFixStopJointTest(in).named.size(), 1u);
    in.sigma_scale = 2.0;   // 1 cycle is 2.5 sigma
    const RingFixStopTestResult wide = ringFixStopJointTest(in);
    ASSERT_TRUE(wide.valid);
    EXPECT_TRUE(wide.named.empty());
    EXPECT_NEAR(wide.power[0], ringFixStopPower(kLevel, 2, 2.0 / 0.16), 1e-12);   // one cycle on both bands
    EXPECT_LT(wide.power[0], kRingFixStopProvenPower);
}

/// One station after a stop, as URUM00CHN on 2026 day 154: the tree edge G06 slipped by one cycle on L1, and G11 and G13 of
/// their own.  The links G12, G13, G11, G19 (0 to 3) hang on the edge (arc 4); the station's wet delay is loose (0.95 m) and the
/// links' mapping less the edge's is the one read from that run.  Link 4 is a poorly known one at another station (arc 5).
RingFixStopTestInput manySlipsAtOneStation() {
    constexpr double kPhaseM = 0.003, kIonoM = 0.1, kWetM = 0.95;
    const double mapping[4] = {0.036, 0.0, 0.178, 0.266};
    const double off[4][2] = {{1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {1.0, 0.0}};   // float less held integer
    const double lambda[2] = {kL1, kL2};
    const double iono[2] = {-1.0, -(kL2 * kL2) / (kL1 * kL1)};
    RingFixStopTestInput in;
    in.w = Eigen::VectorXd::Zero(10);
    in.Q = Eigen::MatrixXd::Zero(10, 10);
    for (int i = 0; i < 4; ++i)
        for (int a = 0; a < 2; ++a) {
            in.w(2 * i + a) = off[i][a];
            for (int j = 0; j < 4; ++j)
                for (int b = 0; b < 2; ++b)   // the link's own arc, the edge in every loop, the wet delay
                    in.Q(2 * i + a, 2 * j + b) = ((i == j ? 2.0 : 1.0) * ((a == b ? kPhaseM * kPhaseM : 0.0)
                                                                          + kIonoM * kIonoM * iono[a] * iono[b])
                                                  + kWetM * kWetM * mapping[i] * mapping[j])
                                                 / (lambda[a] * lambda[b]);
        }
    in.Q(8, 8) = in.Q(9, 9) = 1.0;   // cycles^2
    for (int j = 0; j < 4; ++j)
        for (int b = 0; b < 2; ++b) {
            in.terms.push_back({j, b, j, 1});
            in.terms.push_back({j, b, 4, -1});
        }
    for (int b = 0; b < 2; ++b) in.terms.push_back({4, b, 5, 1});
    in.n_arcs = 6;
    in.own_link = {0, 1, 2, 3, -1, 4};
    in.level = kLevel;
    return in;
}

// The arcs are named one at a time.  With three of a station's arcs slipped a right one (G12) is among the named, and one wrong
// link stays: the wet delay takes up the cycle between it and the edge, and its statistic is far under the bound.
TEST(RingFixStopJointTest, WithSeveralSlipsAtAStationAWrongLinkStaysUnlessItsStationCounts) {
    RingFixStopTestInput in = manySlipsAtOneStation();
    const RingFixStopTestResult blind = ringFixStopJointTest(in);
    ASSERT_TRUE(blind.valid);
    ASSERT_EQ(blind.named.size(), 3u);
    EXPECT_EQ(blind.named[0].arc, 2);
    EXPECT_EQ(blind.named[1].arc, 0) << "G12 did not slip";
    EXPECT_EQ(blind.named[2].arc, 1);
    EXPECT_EQ(blind.kept, (std::vector<char>{0, 0, 0, 1, 1}));
    EXPECT_LT(blind.max_T_kept, 13.8);
    EXPECT_GE(blind.power[3], 0.0);
    EXPECT_LT(blind.power[3], 0.05);
    EXPECT_TRUE(blind.doubted.empty());

    in.station = {7, 7, 7, 7, 7, 8};
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_EQ(r.named.size(), 3u);
    EXPECT_EQ(r.doubted, (std::vector<int>{3}));
    EXPECT_EQ(r.kept, (std::vector<char>{0, 0, 0, 0, 1}));
    EXPECT_LT(r.power[5], kRingFixStopProvenPower) << "unproven too, and kept: nothing was named at its station";
}

// A proven link of the same station stays.
TEST(RingFixStopJointTest, AProvenLinkOfANamedArcsStationStays) {
    RingFixStopTestInput in = ownArcs(3, 0.01);
    in.w(0) = 1.0;
    in.station = {1, 1, 1};
    in.Q(4, 4) = in.Q(5, 5) = 1.0;   // link 2: one cycle would be missed
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_EQ(r.named.size(), 1u);
    EXPECT_EQ(r.named[0].arc, 0);
    EXPECT_GE(r.power[1], kRingFixStopProvenPower);
    EXPECT_EQ(r.kept, (std::vector<char>{0, 1, 0}));
    EXPECT_EQ(r.doubted, (std::vector<int>{2}));
}

// A link the named arcs left without any information is no doubted one: it takes the named tree edge's place.
TEST(RingFixStopJointTest, ALinkThatTakesANamedEdgesPlaceIsNotDoubted) {
    RingFixStopTestInput in;   // two links through one edge (arc 2); the edge slipped, and one of the links by one cycle more
    in.w = Eigen::VectorXd(4);
    in.w << 5.0, 3.0, 6.0, 4.0;
    in.Q = Eigen::MatrixXd::Zero(4, 4);
    for (int b = 0; b < 2; ++b) {
        in.Q(b, b) = in.Q(2 + b, 2 + b) = 0.002;
        in.Q(b, 2 + b) = in.Q(2 + b, b) = 0.001;
        for (int j = 0; j < 2; ++j) {
            in.terms.push_back({j, b, j, 1});
            in.terms.push_back({j, b, 2, 1});
        }
    }
    in.n_arcs = 3;
    in.own_link = {0, 1, -1};
    in.station = {1, 1, 1};
    in.level = kLevel;
    const RingFixStopTestResult r = ringFixStopJointTest(in);
    ASSERT_TRUE(r.valid);
    ASSERT_EQ(r.named.size(), 2u);
    EXPECT_EQ(r.named[0].arc, 2);
    EXPECT_EQ(r.kept[0] + r.kept[1], 1);
    const std::size_t left = r.kept[0] != 0 ? 0 : 1;
    EXPECT_DOUBLE_EQ(r.power[left], -1.0);
    EXPECT_TRUE(r.doubted.empty());
    EXPECT_EQ(r.named[0].links_through, 1);
}

TEST(RingFixStopJointTest, WithoutAPositiveDefiniteCovarianceNothingIsDecided) {
    RingFixStopTestInput in = ownArcs(2, 0.1);
    in.w(0) = 5.0;
    in.Q(0, 0) = -1.0;
    RingFixStopTestResult r = ringFixStopJointTest(in);
    EXPECT_FALSE(r.valid);
    EXPECT_EQ(r.kept, (std::vector<char>{1, 1}));
    in.Q(0, 0) = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(ringFixStopJointTest(in).valid);
    EXPECT_FALSE(ringFixStopJointTest(RingFixStopTestInput{}).valid);
}

// ---- A run with the test armed ----

namespace {

constexpr double kTow = 259200.0;   // the last epoch before the stop
constexpr double kStopS = 3630.0;
const std::string kSats[2] = {"G05", "G07"};
const std::string kSigs[2] = {"L1C", "L2W"};
constexpr double kLambda[2] = {kL1, kL2};
/// The float ambiguity vehicle and what the loader asks for with it; without these lines the run has the level vehicle.
const std::string kFloatVehicle =
    "    \"phase_leveling\": true,\n"
    "    \"shared_carry_full_cov\": true,\n"
    "    \"carry_conditional_coupling\": true,\n"
    "    \"ambiguity_vehicle\": \"float_kf\",\n";

RingFixLinkId link(int station, const std::string& sat) { return {station, sat, "L1C", "L2W"}; }
ArcId arcId(int station, const std::string& sat, const std::string& sig) {
    return ArcId{StationId{station}, *SatId::parse(sat), *SignalId::fromObsCode(System::GPS, sig)};
}

/// Three stations; at stations 1 and 2 the links to G05 and G07 are held (station 0 holds the tree), every band's carried
/// entry present.  The stage's clock stands at the last epoch before the stop.
struct TestRun {
    TestSupport::LoadedConfig       loaded;
    fs::path                        trace_dir;
    std::unique_ptr<NetworkTestRun> fx;
    double                          t0_s{0.0};

    explicit TestRun(const std::string& tag, double level = kLevel, bool within_epoch = true, const std::string& keys = "")
        : loaded(TestSupport::loadNetworkConfigCapturing(
              "rfstoptest_" + tag, std::string("    \"trace_events\": true,\n")
                                       + (within_epoch ? "    \"raim_within_epoch\": true,\n" : "") + keys)) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const auto log =
            std::make_shared<spdlog::logger>("rfstoptest_" + tag, std::make_shared<spdlog::sinks::null_sink_mt>());
        trace_dir = gnss_test::tempDir() / ("rfstoptest_" + tag);
        fs::create_directories(trace_dir);
        fx = std::make_unique<NetworkTestRun>(loaded.config, log, trace_dir);
        fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                             /*sh_model=*/nullptr, /*cl_trace_armed=*/false, log);
        fx->setup().stations.resize(3);
        for (int i = 0; i < 3; ++i) fx->setup().stations[i].name = std::string(4, static_cast<char>('A' + i)) + "00SIM";
        t0_s = TimeUtils::continuousGpsSeconds(GnssTime{2313, kTow});
        fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().network_stop_s = 300.0;
        rf().network_stop_test_level = level;
        rf().max_gap_s = 900.0;
        rf().resume_response = RingFixResumeResponse::Release;
        rf().stop.last_epoch_s = t0_s;
        for (int st = 1; st < 3; ++st)
            for (int s = 0; s < 2; ++s) {
                RingFixLink& L = rf().links[link(st, kSats[s])];
                L.lambda1 = kL1;
                L.lambda2 = kL2;
                L.held = true;
                L.n1 = 10 * st + s;
                L.n2 = 7 * st - s;
                L.decided_s = t0_s - 3000.0;
                L.stamp1 = L.stamp2 = t0_s - 3000.0;
                for (const std::string& sig : kSigs) {
                    LocalCarry lc;
                    lc.value_abs = 1.0;
                    lc.var = lc.var_first = lc.var_birth = 1.0;
                    lc.last_seen_s = t0_s;
                    lc.relevel_s = t0_s - 3000.0;
                    net::put(fx->ctx().entities.arcs, arcId(st, kSats[s], sig), &net::ArcState::amb) = lc;
                }
            }
    }
    ~TestRun() {
        fx->traces().closeAll();
        std::error_code ec;
        fs::remove_all(trace_dir, ec);
    }
    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    bool held(int station, const std::string& sat) { return rf().links.at(link(station, sat)).held; }
    double now(double later_s) const { return t0_s + later_s; }
    /// The walk's record of the stop that ends @p later_s after the last epoch: every arc walked through but @p ended.
    void walked(double later_s, const std::set<std::pair<int, std::string>>& ended) {
        StopReturnState& w = fx->ctx().carry.stop_return;
        w.last_stop_s = now(later_s);
        w.through.clear();
        for (int st = 0; st < 3; ++st)
            for (const std::string& sat : kSats)
                if (ended.count({st, sat}) == 0) w.through.insert({st, sat});
    }
    NetworkEpoch& epoch(double later_s, double dt_s) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{2313, kTow + later_s});
        e.clock = EpochClock{dt_s, TimeUtils::continuousGpsSeconds(e.se.time), true};
        return e;
    }
    int events(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(trace_dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            if (line.find("RINGFIX") == std::string::npos) continue;
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }
};

/// The waiting links are exactly @p want.
::testing::AssertionResult waits(const NetworkRingFix& rf, const std::vector<RingFixLinkId>& want) {
    if (rf.stop_pending.size() != want.size())
        return ::testing::AssertionFailure() << rf.stop_pending.size() << " link(s) wait, not " << want.size();
    for (const RingFixLinkId& id : want)
        if (rf.stop_pending.count(id) == 0) return ::testing::AssertionFailure() << id.station << "-" << id.sat << " does not wait";
    return ::testing::AssertionSuccess();
}

}  // namespace

// ---- The seam before the election ----

// The links whose arc was walked through wait, still held, with their entries re-opened; the one whose arc ended is
// released.  Tree targets go with the ended arcs alone.  No carried phase bias is folded in this epoch.
TEST(RingFixStopSuspend, TheLivingArcsWaitAndTheEndedOnesAreReleased) {
    TestRun r("suspend", kLevel, true, kFloatVehicle);   // the float vehicle keeps an entry it re-opens
    ASSERT_TRUE(r.fx->ctx().knobs.amb_float_kf);
    const net::ArcTuple g07{2, "G07", "L1C"};
    LocalCarry* before = net::getArc(r.fx->ctx().entities.arcs, g07, &net::ArcState::amb);
    ASSERT_NE(before, nullptr);
    before->var = 1e-4;                      // converged before the stop
    r.walked(kStopS, {{1, "G07"}, {0, "G07"}});
    r.rf().prev_targets[{0, "G05", "L1C"}] = 3.0;
    r.rf().prev_targets[{0, "G07", "L1C"}] = 4.0;
    CarryPrior pb;
    pb.kind = SharedParamKind::PhaseBias;
    pb.sat = "G05";
    pb.signal = "L1C";
    CarryPrior cb = pb;
    cb.kind = SharedParamKind::CodeBias;
    cb.signal = "C1C";
    r.fx->ctx().carry.prev_carry = {pb, cb};
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    EXPECT_FALSE(r.held(1, "G07"));
    EXPECT_TRUE(r.held(1, "G05"));
    EXPECT_TRUE(waits(r.rf(), {link(1, "G05"), link(2, "G05"), link(2, "G07")}));
    EXPECT_TRUE(r.rf().links.at(link(2, "G07")).rebase_stamps);
    const LocalCarry* lc = net::getArc(r.fx->ctx().entities.arcs, g07, &net::ArcState::amb);
    ASSERT_NE(lc, nullptr);
    EXPECT_GE(lc->var, kRingFixReleaseFloorM2);
    EXPECT_EQ(r.rf().prev_targets.size(), 1u);
    EXPECT_EQ(r.rf().prev_targets.count({0, "G05", "L1C"}), 1u);
    EXPECT_EQ(r.fx->ctx().carry.phase_anchor_reref, (std::set<std::pair<std::string, std::string>>{{"G05", "L1C"}}));
    const RingFixStopState& S = r.rf().stop;
    EXPECT_EQ(S.stops, 1);
    EXPECT_EQ(S.links, 1);
    EXPECT_EQ(S.suspended, 3);
    EXPECT_EQ(S.phase_biases, 1);
    EXPECT_EQ(S.targets, 1);
    EXPECT_DOUBLE_EQ(S.last_from_s, r.now(0.0));
    EXPECT_DOUBLE_EQ(S.last_stop_s, r.now(kStopS));
    EXPECT_FALSE(S.last_tested);   // answered by the test, not by the seam before it
    EXPECT_EQ(r.rf().counters.resume_released[static_cast<std::size_t>(RingFixResumeClass::Unmeasured)], 1);
    EXPECT_EQ(r.events({",network_stop,", ",test,", "links=1", "suspended=3 phase_biases=1"}), 1);
    EXPECT_EQ(r.events({",release,", ",resume,", "class=unmeasured"}), 1);

    // On the level vehicle the entry is dropped instead, and the link waits all the same.
    TestRun level("suspend_level");
    ASSERT_FALSE(level.fx->ctx().knobs.amb_float_kf);
    level.walked(kStopS, {});
    networkRingFixNetworkStop(level.fx->run(), level.epoch(kStopS, kStopS));
    EXPECT_EQ(net::getArc(level.fx->ctx().entities.arcs, g07, &net::ArcState::amb), nullptr);
    EXPECT_EQ(level.rf().stop_pending.count(link(2, "G07")), 1u);
}

// The entries an arc carried from before the stop are not folded after it; one harvested since is, and none is held back
// without the test or without a stop.
TEST(RingFixStopSuspend, AnEntryFromBeforeTheStopIsNotFolded) {
    TestRun r("entries");
    EXPECT_FALSE(ringFixStopEntryEnded(r.rf(), r.now(0.0)));   // no stop yet
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    EXPECT_TRUE(ringFixStopEntryEnded(r.rf(), r.now(0.0)));
    EXPECT_FALSE(ringFixStopEntryEnded(r.rf(), r.now(kStopS)));
    EXPECT_FALSE(ringFixStopEntryEnded(r.rf(), r.now(kStopS + 30.0)));
    r.rf().network_stop_test_level = 0.0;
    EXPECT_FALSE(ringFixStopEntryEnded(r.rf(), r.now(0.0)));
}

// A stop the walk did not act on is shorter than the accumulators' horizon: no arc ended.
TEST(RingFixStopSuspend, WithoutAWalkInThisEpochEveryLinkWaits) {
    TestRun r("nowalk");
    r.rf().network_stop_s = 60.0;
    networkRingFixNetworkStop(r.fx->run(), r.epoch(120.0, 120.0));
    EXPECT_EQ(r.rf().stop_pending.size(), 4u);
    EXPECT_EQ(r.rf().stop.links, 0);
}

TEST(RingFixStopSuspend, WithoutTheLevelTheFirstAnswerStands) {
    TestRun r("level0", 0.0);
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    EXPECT_FALSE(r.held(1, "G05"));
    EXPECT_TRUE(r.rf().stop_pending.empty());
    EXPECT_TRUE(r.fx->ctx().carry.phase_anchor_reref.empty());
    EXPECT_EQ(r.events({",network_stop,", ",release,"}), 1);
}

// A waiting link's carried entries are gone when its station returns after the carry's horizon: that is no refloat.  A held
// link that does not wait is released by the same reading.
TEST(RingFixStopSuspend, TheHoldStepLeavesAWaitingLinkToTheTest) {
    TestRun r("hold");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    r.rf().stop_pending.erase(link(2, "G05"));
    r.rf().links.at(link(2, "G05")).rebase_stamps = false;
    for (int st = 1; st < 3; ++st)
        for (const std::string& sig : kSigs)
            net::drop(r.fx->ctx().entities.arcs, arcId(st, "G05", sig), &net::ArcState::amb);
    RingFixChainFacts facts;
    for (int st = 1; st < 3; ++st)
        for (const std::string& sat : kSats)
            for (const std::string& sig : kSigs) facts.chords.insert({st, sat, sig});
    networkRingFixHoldReleases(r.fx->run(), r.epoch(kStopS + 30.0, 30.0), facts, {});
    EXPECT_TRUE(r.held(1, "G05"));
    EXPECT_FALSE(r.held(2, "G05"));
    EXPECT_TRUE(r.held(1, "G07"));
}

// ---- The stage of the solve ----

namespace {

/// The shared border: the phase biases of two satellites on two bands.  Station 0's ambiguities are pinned (the tree), so
/// it gives the biases; stations 1 and 2 see them through ambiguities of their own, held at their integers by the hold
/// rows.  Every phase is noise free: phase = bias + wavelength times the true integer.
struct Bed {
    TestRun&        r;
    NetworkEpoch&   e;
    SolveDatum      datum;
    Eigen::VectorXd x_s;
    double          bias[4] = {0.31, -0.12, 0.07, 0.22};   ///< (satellite, band) in column order.

    static int col(int s, int b) { return 2 * s + b; }

    /// @param off The true integers' departure from the held ones, by (station, satellite index, band).
    /// @param sigma_m The phase sigma of an arc, by (station, satellite index); 3 mm without an entry.
    Bed(TestRun& run, double later_s, const std::map<std::tuple<int, int, int>, long long>& off,
        const std::map<std::pair<int, int>, double>& sigma_m = {})
        : r(run), e(run.epoch(later_s, 30.0)) {
        NetworkEstimator& est = r.fx->est();
        est.reset();
        for (int s = 0; s < 2; ++s)
            for (int b = 0; b < 2; ++b) EXPECT_EQ(est.registerPhaseBias(kSats[s], kSigs[b]), col(s, b));
        std::vector<StationAssembly>& A = e.assembly.asm_res;
        A.resize(3);
        e.assembly.est_index_of.assign(3, -1);
        est.beginEpoch();
        for (int st = 0; st < 3; ++st) {
            StationAssembly& R = A[static_cast<std::size_t>(st)];
            const int rows = st == 0 ? 8 : 4;
            R.ok = true;
            R.A_s = Eigen::MatrixXd::Zero(rows, 4);
            R.A_r = Eigen::MatrixXd::Zero(rows, 4);
            R.w = Eigen::VectorXd::Constant(rows, 1.0 / (0.003 * 0.003));
            R.y = Eigen::VectorXd::Zero(rows);
            R.n_data_rows = 4;
            std::vector<RowTag> pins;
            for (int s = 0; s < 2; ++s)
                for (int b = 0; b < 2; ++b) {
                    const int c = col(s, b);
                    const RingFixLink* L = st == 0 ? nullptr : &r.rf().links.at(link(st, kSats[s]));
                    const long long held = L == nullptr ? 4 : (b == 0 ? L->n1 : L->n2);
                    const auto o = off.find({st, s, b});
                    const double truth = kLambda[b] * static_cast<double>(held + (o == off.end() ? 0 : o->second));
                    R.A_s(c, c) = 1.0;
                    R.A_r(c, c) = 1.0;
                    R.y(c) = bias[c] + truth;
                    if (const auto q = sigma_m.find({st, s}); q != sigma_m.end()) R.w(c) = 1.0 / (q->second * q->second);
                    R.row_tags.push_back(makeRowTag(ContributionKind::DataPhase, kSats[s], kSigs[b]));
                    R.pl_amb.push_back({c, kSats[s], kSigs[b], 0.0, kSats[s] + "_" + kSigs[b]});
                    if (st == 0) {
                        R.A_r(4 + c, c) = 1.0;   // the tree's pin, at the edge's old integer
                        R.w(4 + c) = 1e10;
                        R.y(4 + c) = kLambda[b] * static_cast<double>(held);
                        pins.push_back(makeRowTag(ContributionKind::AmbiguityPin, kSats[s], kSigs[b]));
                    } else if (L->held) {
                        R.carry_cols.push_back(c);
                        R.carry_tags.push_back(
                            makeRowTag(ContributionKind::PriorAmbiguityRingHold, kSats[s], kSigs[b]));
                    }
                }
            R.row_tags.insert(R.row_tags.end(), pins.begin(), pins.end());
            const Eigen::Index n = static_cast<Eigen::Index>(R.carry_cols.size());
            R.carry_dNrr = Eigen::VectorXd::Constant(n, 1e8);
            R.carry_dur = Eigen::VectorXd::Zero(n);
            for (Eigen::Index k = 0; k < n; ++k) {
                const int c = static_cast<int>(R.carry_cols[static_cast<std::size_t>(k)]);
                const RingFixLink& L = r.rf().links.at(link(st, kSats[c / 2]));
                R.carry_dur(k) = 1e8 * kLambda[c % 2] * static_cast<double>(c % 2 == 0 ? L.n1 : L.n2);
            }
        }
        for (int st = 0; st < 3; ++st) add(st);
        x_s = est.solve(datum.plan.shared_datum);
    }
    void add(int st) {
        const StationAssembly& R = e.assembly.asm_res[static_cast<std::size_t>(st)];
        const std::size_t slot = r.fx->est().addStation(R.A_s, R.A_r, R.w, R.y);
        e.assembly.est_index_of[static_cast<std::size_t>(st)] = static_cast<int>(slot);
        if (!R.carry_cols.empty()) r.fx->est().addStationPrior(slot, R.carry_cols, R.carry_dNrr, R.carry_dur);
    }
    EpochAction test() {
        return networkRingFixStopTest(r.fx->run(), e, datum, e.ws, e.assembly.est_index_of, e.dd_build, x_s);
    }
    /// The solved ambiguity of a station (cycles).
    double cycles(int st, int s, int b) {
        const Eigen::VectorXd xr = r.fx->est().reconstructStation(
            static_cast<std::size_t>(e.assembly.est_index_of[static_cast<std::size_t>(st)]), x_s);
        return xr(col(s, b)) / kLambda[b];
    }
    double worstBias() const {
        double w = 0.0;
        for (int c = 0; c < 4; ++c) w = std::max(w, std::abs(x_s(c) - bias[c]));
        return w;
    }
};

}  // namespace

// Station 1's G07 slipped by one cycle on the first band inside the stop.  The primary solve, with every row in it, puts
// the slip into the bias; the solution the stage leaves has the right links at their integers and the slipped one afloat.
TEST(RingFixStopTestStage, TheWrongLinkLeavesTheSolutionAndTheRightOnesStay) {
    TestRun r("stage");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{1, 1, 0}, 1}});
    ASSERT_GT(bed.worstBias(), 0.03);
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_FALSE(r.held(1, "G07"));
    EXPECT_TRUE(r.held(1, "G05"));
    EXPECT_TRUE(r.held(2, "G05"));
    EXPECT_TRUE(r.held(2, "G07"));
    EXPECT_TRUE(r.rf().stop_pending.empty());
    EXPECT_TRUE(r.rf().links.at(link(2, "G07")).rebase_stamps);
    EXPECT_FALSE(r.rf().links.at(link(1, "G07")).rebase_stamps);
    EXPECT_LT(bed.worstBias(), 1e-6);
    EXPECT_NEAR(bed.cycles(1, 1, 0), static_cast<double>(r.rf().links.at(link(1, "G07")).n1 + 1), 1e-4);
    EXPECT_NEAR(bed.cycles(2, 1, 0), static_cast<double>(r.rf().links.at(link(2, "G07")).n1), 1e-6);
    // Every later replay of the epoch leaves the same two rows out.
    EXPECT_EQ(bed.e.ws.hold_rows_out,
              (std::set<std::tuple<int, std::string, std::string>>{{1, "G07", "L1C"}, {1, "G07", "L2W"}}));
    const RingFixStopState& S = r.rf().stop;
    EXPECT_EQ(S.tests, 1);
    EXPECT_EQ(S.accepted, 3);
    EXPECT_EQ(S.released, 1);
    EXPECT_EQ(S.edges_named, 0);
    EXPECT_EQ(S.unproven_links, 0);
    EXPECT_EQ(S.untested, 0);
    EXPECT_TRUE(S.last_tested);
    EXPECT_EQ(r.rf().counters.resume_released[static_cast<std::size_t>(RingFixResumeClass::Shifted)], 1);
    EXPECT_EQ(r.events({",stop_test,", ",tested,", "links=4 accepted=3 released=1 edges_named=0"}), 1);
    EXPECT_EQ(r.events({",stop_test_released,", "G07", "BBBB00SIM", "arc=BBBB00SIM-G07 dof=2"}), 1);
}

// At the station of a named link, a link on which a slip would have been missed is released as well, by its own name; the
// unproven one at the other station stays, and is named in the trace.
TEST(RingFixStopTestStage, AnUnprovenLinkAtTheStationOfANamedOneIsReleased) {
    TestRun r("doubted");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{1, 1, 0}, 1}}, {{{1, 0}, 1.0}, {{2, 0}, 1.0}});   // G07 slipped at station 1; G05 is known to 1 m at both
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_FALSE(r.held(1, "G07"));
    EXPECT_FALSE(r.held(1, "G05"));
    EXPECT_TRUE(r.held(2, "G05"));
    EXPECT_TRUE(r.held(2, "G07"));
    const RingFixStopState& S = r.rf().stop;
    EXPECT_EQ(S.accepted, 2);
    EXPECT_EQ(S.released, 2);
    EXPECT_EQ(S.doubted, 1);
    EXPECT_EQ(S.unproven_links, 1);
    EXPECT_EQ(r.rf().counters.resume_released[static_cast<std::size_t>(RingFixResumeClass::Shifted)], 1);
    EXPECT_EQ(r.rf().counters.resume_released[static_cast<std::size_t>(RingFixResumeClass::Unmeasured)], 1);
    EXPECT_EQ(r.events({",stop_test_released,", "G07", "BBBB00SIM", ",test,"}), 1);
    EXPECT_EQ(r.events({",stop_test_released,", "G05", "BBBB00SIM", ",unproven,"}), 1);
    EXPECT_EQ(r.events({",stop_unproven,", "G05", "CCCC00SIM", ",link,"}), 1);
    EXPECT_EQ(r.events({",stop_unproven,", "BBBB00SIM"}), 0);
    EXPECT_EQ(r.events({",stop_test,", ",tested,", "links=4 accepted=2 released=2 edges_named=0", "doubted=1"}), 1);
}

TEST(RingFixStopTestStage, WithNothingWrongTheSolutionIsThePrimaryOne) {
    TestRun r("clean");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {});
    const Eigen::VectorXd primary = bed.x_s;
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_LT((bed.x_s - primary).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_EQ(r.rf().stop.accepted, 4);
    EXPECT_TRUE(bed.e.ws.hold_rows_out.empty());
    // The next epoch has nothing to test.
    Bed next(r, kStopS + 30.0, {});
    EXPECT_EQ(next.test(), EpochAction::Proceed);
    EXPECT_EQ(r.rf().stop.tests, 1);
}

namespace {

/// The chain's record of the bed: station 0's two edges with their pins, and the links' loops, each through station 0's edge of
/// its satellite.  @p one_band: G07's edge is in the first band's loops alone (the second band's run through no edge).
std::shared_ptr<ChainEpochObs> chainOfTheBed(bool one_band = false) {
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    for (const std::string& sat : kSats)
        for (int b = 0; b < 2; ++b) {
            ChainEdgeObs e;
            e.station = 0;
            e.sat = sat;
            e.signal = kSigs[b];
            e.group = "G|" + kSigs[b];
            e.lambda_m = kLambda[b];
            e.target_m = 4.0 * kLambda[b];
            chain->edges.push_back(e);
            for (int st = 1; st < 3; ++st) {
                ChainChordCycle c;
                c.station = st;
                c.sat = sat;
                c.signal = kSigs[b];
                if (!(one_band && b == 1 && sat == "G07")) c.cycle.terms.push_back({arcId(0, sat, kSigs[b]), -1});
                c.cycle.terms.push_back({arcId(st, sat, kSigs[b]), 1});
                chain->chords.push_back(c);
            }
        }
    return chain;
}

const net::ArcTuple kEdge{0, "G07", "L1C"};

/// The bed after the test has named station 0's edge to G07 (it slipped by one cycle on both bands).
void nameTheEdge(TestRun& r) {
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{0, 1, 0}, 1}, {{0, 1, 1}, 1}});
    bed.e.events.phase_datum.chain = chainOfTheBed();
    ASSERT_EQ(bed.test(), EpochAction::Proceed);
    ASSERT_EQ(r.rf().stop.edges_named, 1);
}

}  // namespace

// Station 0's edge to G07 slipped by one cycle on both bands: both links through it are off by it, and right against each
// other.  The edge is named and gives up its pins for the epoch; its links stay in the solution and place the satellite.
TEST(RingFixStopTestStage, ANamedTreeEdgeLeavesAloneAndItsLinksStay) {
    TestRun r("edge");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{0, 1, 0}, 1}, {{0, 1, 1}, 1}});
    bed.e.events.phase_datum.chain = chainOfTheBed();
    ASSERT_GT(bed.worstBias(), 0.03);
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    for (int st = 1; st < 3; ++st)
        for (const std::string& sat : kSats) EXPECT_TRUE(r.held(st, sat)) << st << " " << sat;
    EXPECT_LT(bed.worstBias(), 1e-5);
    EXPECT_NEAR(bed.cycles(0, 1, 0), 5.0, 1e-4);   // the edge's own arc is afloat, one cycle off its old integer
    EXPECT_NEAR(bed.cycles(1, 1, 0), static_cast<double>(r.rf().links.at(link(1, "G07")).n1), 1e-6);
    EXPECT_TRUE(bed.e.ws.hold_rows_out.empty());
    EXPECT_EQ(bed.e.ws.pins_loosened,
              (std::set<std::tuple<int, std::string, std::string>>{{0, "G07", "L1C"}, {0, "G07", "L2W"}}));
    const RingFixStopState& S = r.rf().stop;
    EXPECT_EQ(S.accepted, 4);
    EXPECT_EQ(S.released, 0);
    EXPECT_EQ(S.edges_named, 1);
    EXPECT_EQ(S.edges_refused, 0);
    // The request to the next election: the pair family's edge, nothing barred.
    ASSERT_EQ(r.rf().tree_edge.requests.count(kEdge), 1u);
    const RingFixTreeEdgeCut& cut = r.rf().tree_edge.requests.at(kEdge);
    EXPECT_EQ(cut.group, "G|L1C");
    EXPECT_EQ(cut.sig2, "L2W");
    EXPECT_TRUE(cut.stop_test);
    EXPECT_FALSE(cut.have_bar);
    ASSERT_EQ(r.rf().stop_edges.count(kEdge), 1u);
    EXPECT_TRUE(r.rf().stop_edges.at(kEdge).have_pins);
    EXPECT_EQ(r.rf().stop_edges.at(kEdge).n1, 4);
    EXPECT_EQ(r.events({",stop_edge_named,", "G07", "AAAA00SIM", ",unseat,", "sig1=L1C sig2=L2W dof=2 links_through=2 pins=4/4"}), 1);
    EXPECT_EQ(r.events({",stop_test_released,"}), 0);
}

// The edge is in the loops of one band alone: no request unseats it, so it stays and the links through it are released.
TEST(RingFixStopTestStage, ANamedEdgeOfOneBandStaysAndItsLinksAreReleased) {
    TestRun r("oneband");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{0, 1, 0}, 1}});
    bed.e.events.phase_datum.chain = chainOfTheBed(/*one_band=*/true);
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_FALSE(r.held(1, "G07"));
    EXPECT_FALSE(r.held(2, "G07"));
    EXPECT_TRUE(r.held(1, "G05"));
    EXPECT_TRUE(r.held(2, "G05"));
    EXPECT_TRUE(bed.e.ws.pins_loosened.empty());
    EXPECT_TRUE(r.rf().tree_edge.requests.empty());
    EXPECT_TRUE(r.rf().stop_edges.empty());
    EXPECT_EQ(r.rf().stop.edges_named, 1);
    EXPECT_EQ(r.rf().stop.edges_refused, 1);
    EXPECT_EQ(r.rf().stop.released, 2);
    EXPECT_EQ(r.events({",stop_edge_named,", ",links_released,"}), 1);
    EXPECT_EQ(r.events({",stop_test_released,", "arc=AAAA00SIM-G07"}), 2);
}

// A pair edge named beside an edge of one band alone: the links the second one releases might be those that were to take the
// first one's place, so both stay and the links through both are released.
TEST(RingFixStopTestStage, AnEdgeOfOneBandKeepsTheEdgesNamedWithIt) {
    TestRun r("mixed");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {{{0, 0, 0}, 1}, {{0, 0, 1}, 1}, {{0, 1, 0}, 1}});
    bed.e.events.phase_datum.chain = chainOfTheBed(/*one_band=*/true);
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_EQ(r.rf().stop.edges_named, 2);
    EXPECT_EQ(r.rf().stop.edges_refused, 2);
    EXPECT_EQ(r.rf().stop.released, 4);
    EXPECT_TRUE(bed.e.ws.pins_loosened.empty());
    EXPECT_TRUE(r.rf().tree_edge.requests.empty());
    EXPECT_EQ(r.events({",stop_edge_named,", ",links_released,"}), 2);
}

// Two tree edges of last epoch are chords now.  Each is held at its old pins, but not at a station a question has barred
// (network.station_verdict_ask): there the link keeps no integer and its float is opened.
TEST(RingFixStopTestStage, AnOldHostKeepsNoIntegerWhileItsStationIsAsked) {
    TestRun r("asked");
    for (int station : {0, 1}) {
        r.rf().links.erase(link(station, "G07"));
        for (const std::string& sig : kSigs) {
            r.rf().prev_targets[{station, "G07", sig}] = 4.0;
            LocalCarry lc;
            lc.value_abs = 1.0;
            lc.var = 1e-8;   // as a pinned edge leaves it
            lc.var_first = lc.var_birth = 1.0;
            lc.last_seen_s = r.t0_s;
            net::put(r.fx->ctx().entities.arcs, arcId(station, "G07", sig), &net::ArcState::amb) = lc;
        }
    }
    net::put(r.fx->ctx().entities.stations, StationId{0}, &net::StationState::verdict).ask.barred_s = r.t0_s;
    NetworkEpoch& e = r.epoch(30.0, 30.0);
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    e.events.phase_datum.chain = chain;
    RingFixChainFacts facts;
    for (int station : {0, 1})
        for (const std::string& sig : kSigs) facts.chords.insert({station, "G07", sig});
    networkRingFixHoldInherit(r.fx->run(), e, facts, {}, {});
    EXPECT_EQ(r.rf().links.count(RingFixLinkId{0, "G07", "L1C", "L2W"}), 0u);
    EXPECT_TRUE(r.held(1, "G07"));   // the station beside it is not asked
    EXPECT_EQ(r.fx->ctx().counters.ask.not_inherited, 1);
    EXPECT_EQ(r.rf().counters.inherited, 1);
    EXPECT_EQ(r.rf().counters.carry_reopened, 2);
    for (const std::string& sig : kSigs) {
        const LocalCarry* lc = net::getArc(r.fx->ctx().entities.arcs, net::ArcTuple{0, "G07", sig}, &net::ArcState::amb);
        EXPECT_TRUE(lc == nullptr || lc->var >= 0.01) << sig;   // no longer at the pin
    }
    EXPECT_EQ(r.events({",not_inherited,", "AAAA00SIM", "k1=4.000"}), 1);
}

// The next election unseats the edge: its child hangs on another arc.  The hold step counts the answer, leaves the arc out of
// the links it holds at their old pins, and bars nothing.  Seen again as a chord it has returned; held again by a decision of
// the ring fix after that, its story ends.
TEST(RingFixStopTestStage, TheElectionUnseatsTheEdgeAndItReturnsAsAnOrdinaryLink) {
    TestRun r("unseat");
    nameTheEdge(r);
    if (HasFatalFailure()) return;
    r.rf().prev_targets[{0, "G07", "L1C"}] = 4.0;
    r.rf().prev_targets[{0, "G07", "L2W"}] = 4.0;
    NetworkEpoch& e = r.epoch(kStopS + 30.0, 30.0);
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    for (const std::string& sig : kSigs) {
        ChainDeseatObs d;
        d.group = "G|" + sig;
        d.signal = sig;
        d.station = 0;
        d.sat = "G07";
        d.child = "S:G07";
        d.new_parent = "R:1";
        d.tree_edge_split = true;
        chain->deseats.push_back(d);
    }
    e.events.phase_datum.chain = chain;
    RingFixChainFacts facts;
    for (const std::string& sig : kSigs) facts.chords.insert({0, "G07", sig});
    networkRingFixHoldTreeEdgeCuts(r.fx->run(), e, facts);
    EXPECT_TRUE(r.rf().tree_edge.requests.empty());
    EXPECT_TRUE(r.rf().tree_edge.cut.empty());
    EXPECT_EQ(r.rf().tree_edge.deseated, 0);   // the tree-edge test's own counters are not touched
    EXPECT_EQ(r.rf().stop.edges_unseated, 1);
    ASSERT_EQ(r.rf().stop_edges.count(kEdge), 1u);
    networkRingFixHoldInherit(r.fx->run(), e, facts, {}, {});
    EXPECT_EQ(r.rf().links.count(RingFixLinkId{0, "G07", "L1C", "L2W"}), 0u);   // not held at its old pins

    const auto follow = [&r](double later_s, bool as_chord) {
        Bed bed(r, later_s, {});
        auto c = chainOfTheBed();
        c->edges.erase(c->edges.begin() + 2, c->edges.end());   // G07's two edges are gone from the tree
        if (as_chord)
            for (const std::string& sig : kSigs) {
                ChainChordCycle x;
                x.station = 0;
                x.sat = "G07";
                x.signal = sig;
                x.cycle.terms = {{arcId(0, "G07", sig), 1}};
                c->chords.push_back(x);
            }
        bed.e.events.phase_datum.chain = c;
        EXPECT_EQ(bed.test(), EpochAction::Proceed);
    };
    follow(kStopS + 30.0, true);
    follow(kStopS + 60.0, true);
    EXPECT_EQ(r.rf().stop.edges_returned, 1);
    EXPECT_EQ(r.rf().stop.edges_decided_same + r.rf().stop.edges_decided_other, 0);
    RingFixLink& L = r.rf().links[RingFixLinkId{0, "G07", "L1C", "L2W"}];   // the ring fix's gate decides it
    L.held = true;
    L.n1 = 5;
    L.n2 = 5;
    L.lambda1 = kL1;
    L.lambda2 = kL2;
    L.decided_s = r.now(kStopS + 60.0);
    follow(kStopS + 90.0, true);
    EXPECT_EQ(r.rf().stop.edges_decided_other, 1);
    EXPECT_TRUE(r.rf().stop_edges.empty());
    EXPECT_EQ(r.events({",stop_edge_unseated,", ",deseated,", "child=S:G07 new_parent=R:1"}), 1);
    EXPECT_EQ(r.events({",stop_edge_returned,", ",link,"}), 1);
    EXPECT_EQ(r.events({",stop_edge_decided,", ",other_integers,", "n1=5 n2=5 pins=4/4"}), 1);
}

// The election finds no other route to the edge's child: the chain releases the edge in place, its cut releases the links
// across it, and the answer says so.  An edge that has left the tree by itself is gone.
TEST(RingFixStopTestStage, AnEdgeTheElectionCannotUnseatIsAnsweredInPlace) {
    for (const bool in_place : {true, false}) {
        TestRun r(in_place ? "in_place" : "gone");
        nameTheEdge(r);
        if (HasFatalFailure()) return;
        NetworkEpoch& e = r.epoch(kStopS + 30.0, 30.0);
        auto chain = std::make_shared<ChainEpochObs>();
        chain->armed = true;
        RingFixChainFacts facts;
        for (const std::string& sig : kSigs)
            if (in_place) {
                ChainReleaseObs x;
                x.row = ChainReleaseRow::Slip;
                x.group = "G|" + sig;
                x.signal = sig;
                x.station = 0;
                x.sat = "G07";
                x.sats = {"G07"};
                x.tree_edge_split = true;
                chain->releases.push_back(x);
                facts.tree.insert({0, "G07", sig});
            }
        e.events.phase_datum.chain = chain;
        networkRingFixHoldTreeEdgeCuts(r.fx->run(), e, facts);
        EXPECT_EQ(r.rf().stop.edges_in_place, in_place ? 1 : 0);
        EXPECT_EQ(r.rf().stop.edges_gone, in_place ? 0 : 1);
        EXPECT_TRUE(r.rf().stop_edges.empty());
        EXPECT_TRUE(r.rf().tree_edge.requests.empty());
        EXPECT_EQ(r.events({",stop_edge_unseated,", in_place ? ",in_place," : ",gone,"}), 1);
    }
}

// G05's tree edge at station 0 set and rose again inside the stop: both loops through it have lost their integers, whatever
// their floats say.  G07's loops are tested.
TEST(RingFixStopTestStage, ALoopThroughAnEndedArcIsReleasedUntested) {
    TestRun r("loop");
    r.walked(kStopS, {{0, "G05"}});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {});
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    for (int st = 1; st < 3; ++st)
        for (const std::string& sat : kSats)
            for (const std::string& sig : kSigs) {
                ChainChordCycle c;
                c.station = st;
                c.sat = sat;
                c.signal = sig;
                c.cycle.terms = {{arcId(0, sat, sig), -1}, {arcId(st, sat, sig), 1}};
                chain->chords.push_back(c);
            }
    bed.e.events.phase_datum.chain = chain;
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_FALSE(r.held(1, "G05"));
    EXPECT_FALSE(r.held(2, "G05"));
    EXPECT_TRUE(r.held(1, "G07"));
    EXPECT_TRUE(r.held(2, "G07"));
    EXPECT_EQ(r.rf().stop.loops_ended, 2);
    EXPECT_EQ(r.rf().stop.accepted, 2);
    EXPECT_EQ(r.rf().stop.released, 0);
    EXPECT_EQ(r.events({",stop_test_released,", ",arc_ended,", "arc=AAAA00SIM-G05"}), 2);
}

// Station 2 is not in the first epoch back: its links keep waiting, and are tested when it returns.
TEST(RingFixStopTestStage, AStationThatReturnsLaterIsTestedThen) {
    TestRun r("later");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    {
        Bed bed(r, kStopS, {});
        bed.e.assembly.est_index_of[2] = -1;   // the solve did not take it
        EXPECT_EQ(bed.test(), EpochAction::Proceed);
        EXPECT_EQ(bed.e.assembly.est_index_of[2], -1);
    }
    EXPECT_TRUE(waits(r.rf(), {link(2, "G05"), link(2, "G07")}));
    EXPECT_EQ(r.rf().stop.accepted, 2);
    Bed bed(r, kStopS + 60.0, {{{2, 0, 0}, 1}, {{2, 0, 1}, 1}});
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_TRUE(r.rf().stop_pending.empty());
    EXPECT_FALSE(r.held(2, "G05"));
    EXPECT_TRUE(r.held(2, "G07"));
    EXPECT_EQ(r.rf().stop.tests, 2);
}

// A link without a usable float (its second wavelength unknown): no joint covariance, every integer kept and counted.
TEST(RingFixStopTestStage, WithoutAFloatTheIntegersAreKeptAndCountedUntested) {
    TestRun r("untested");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {});
    const Eigen::VectorXd primary = bed.x_s;
    r.rf().links.at(link(1, "G05")).lambda2 = 0.0;
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_LT((bed.x_s - primary).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_EQ(r.rf().stop.untested, 4);
    EXPECT_FALSE(r.rf().stop.last_tested);   // the clocks are not held beside integers nothing has tested
    EXPECT_EQ(r.rf().stop.accepted, 0);
    EXPECT_TRUE(r.held(1, "G05"));
    EXPECT_TRUE(r.rf().stop_pending.empty());
    EXPECT_EQ(r.events({",stop_test,", ",not_tested,", "why=no column"}), 1);
}

// No capture to solve the epoch again from: the epoch is skipped and the links wait.
TEST(RingFixStopTestStage, WhenTheEpochCannotBeSolvedAgainItIsSkippedAndTheLinksWait) {
    TestRun r("nocapture", kLevel, /*within_epoch=*/false);
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    Bed bed(r, kStopS, {});
    EXPECT_EQ(bed.test(), EpochAction::SkipEpoch);
    EXPECT_EQ(r.rf().stop.not_solved, 1);
    EXPECT_EQ(r.rf().stop_pending.size(), 4u);
    EXPECT_TRUE(r.rf().stop.first_test_open);
    EXPECT_TRUE(r.held(1, "G05"));
}

// The first epoch back was withheld before the stage: a link the hold step took over from the old tree in it is in the
// test of the next epoch, though nothing put it among the waiting ones.
TEST(RingFixStopTestStage, AWithheldFirstEpochLeavesTheWholeTestToTheNext) {
    TestRun r("withheld");
    r.walked(kStopS, {});
    networkRingFixNetworkStop(r.fx->run(), r.epoch(kStopS, kStopS));
    EXPECT_TRUE(r.rf().stop.first_test_open);
    r.rf().stop_pending.erase(link(1, "G07"));
    Bed bed(r, kStopS + 30.0, {{{1, 1, 0}, 1}});
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_FALSE(r.held(1, "G07"));
    EXPECT_EQ(r.rf().stop.accepted, 3);
    EXPECT_EQ(r.rf().stop.released, 1);
    EXPECT_FALSE(r.rf().stop.first_test_open);
}

TEST(RingFixStopTestStage, ReturnsAtOnceWithTheKeyOffAndWithoutTheRingFix) {
    TestRun r("off", 0.0);
    r.rf().stop_pending.insert(link(1, "G05"));
    Bed bed(r, kStopS, {});
    const Eigen::VectorXd primary = bed.x_s;
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
    EXPECT_EQ(r.rf().stop.tests, 0);
    EXPECT_EQ(r.rf().stop_pending.size(), 1u);
    EXPECT_EQ(bed.x_s, primary);
    r.fx->ctx().carry.ring_fix.reset();
    EXPECT_EQ(bed.test(), EpochAction::Proceed);
}

// ---- The run-end line and the loader ----

TEST(RingFixStopTestReport, TheRunEndLineAddsTheTest) {
    RingFixStopState s;
    s.stops = 1;
    s.longest_s = 3630.0;
    s.last_stop_s = 86400.0 * 7.0 + 3.0 * 3600.0;
    s.links = 4;
    s.targets = 6;
    s.suspended = 230;
    s.phase_biases = 22;
    s.tests = 2;
    s.accepted = 226;
    s.released = 3;
    s.doubted = 1;
    s.edges_named = 5;
    s.edges_refused = 1;
    s.edges_unseated = 2;
    s.edges_in_place = 1;
    s.edges_returned = 2;
    s.edges_decided_same = 1;
    s.loops_ended = 1;
    s.unproven_links = 40;
    s.unproven_edges = 9;
    EXPECT_EQ(ringFixStopRunEndText(300.0, s, 0.001, 0),
              "1 stop of the whole network longer than 300 s (the longest 3630 s, the last ended at 03:00); 4 held link(s) and "
              "0 held cascade link(s) answered as after a tracking gap, 6 tree target(s) forgotten.  Test of the held integers "
              "at the level 0.001: 230 link(s) suspended, 22 carried phase bias(es) left out; 2 test(s): 226 accepted, 3 "
              "released (1 of them unproven at a station with a named arc), 1 released with a loop through an ended arc, 0 kept without a test; one cycle would have been missed too "
              "often on 40 accepted link(s) and 9 tree edge(s); 0 epoch(s) not solved again; 0 link(s) still waiting.  Tree edges "
              "named 5: 1 kept at the test with their links released, 2 unseated, 1 kept in place with their links released, 0 "
              "already gone, 1 not answered yet; of the unseated 2 returned as links, 1 held again at the old integers, 0 at "
              "others, 0 back in the tree.");
}

TEST(RingFixStopTestReport, TheLevelNeedsWhatTheTestStandsOn) {
    const auto load = [](const std::string& tag, const std::string& ring_fix, const std::string& network,
                         bool accumulate = true) {
        return TestSupport::loadNetworkConfigCapturing(
            "rfstoptestcfg_" + tag, "    \"ring_fix\": { \"resume_response\": \"release\"" + ring_fix + " },\n" + network,
            std::string("  \"estimation\": { \"accumulate_phase_windup\": ") + (accumulate ? "true" : "false") + " },\n");
    };
    const std::string stop = ", \"network_stop_s\": 300.0", level = ", \"network_stop_test_level\": 0.001";
    const std::string walk = "    \"stop_windup_walk\": true,\n", within = "    \"raim_within_epoch\": true,\n";
    const TestSupport::LoadedConfig off = load("off", stop, "");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_DOUBLE_EQ(off.config.getNetworkConfig().ring_fix.network_stop_test_level, 0.0);
    const TestSupport::LoadedConfig on = load("on", stop + level, walk + within);
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_DOUBLE_EQ(on.config.getNetworkConfig().ring_fix.network_stop_test_level, 0.001);
    EXPECT_FALSE(load("no_stop", level, walk + within).ok);
    EXPECT_FALSE(load("no_walk", stop + level, within).ok);
    EXPECT_FALSE(load("no_accumulation", stop + level, walk + within, false).ok);
    EXPECT_FALSE(load("no_within", stop + level, walk).ok);
    EXPECT_FALSE(load("high", stop + ", \"network_stop_test_level\": 0.2", walk + within).ok);
    EXPECT_FALSE(load("negative", stop + ", \"network_stop_test_level\": -0.001", walk + within).ok);
}
