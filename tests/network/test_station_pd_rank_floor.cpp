/**
 * @file test_station_pd_rank_floor.cpp
 * @brief The floor of the station rank test against rounding (network.station_pd_rank_floor).
 *
 * Covered:
 *   - the statistic (NetworkNormalEquations::pivotRounding): well-posed blocks stand far above 1,
 *     blocks singular up to the rounding of their own rows stay below 1, whatever the weights;
 *   - the test: a block that passes the pivot test (pin-aware, median scale) with a pivot a few
 *     times its rounding is refused by a floor above that and admitted by a floor below; the
 *     refusal throws, commits nothing and writes the record (by_floor, its ratio and column); a
 *     refusal by the pivot test itself is not counted as the floor's; off computes nothing;
 *   - the parallel formation: formStations / commitStation refuse and admit as the serial add does,
 *     with the same record and the same ratio;
 *   - the key: off by default, loaded, out-of-range values refused.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/solve/NormalEquations.hpp"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <random>
#include <string>
#include <vector>
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// The statistic of A^T W A, factorized as the kernel factorizes it.
NetworkNormalEquations::PivotRounding ratioOf(const Eigen::MatrixXd& A, const Eigen::VectorXd& w) {
    const Eigen::MatrixXd N = A.transpose() * w.asDiagonal() * A;
    const Eigen::LDLT<Eigen::MatrixXd> f(N);
    return NetworkNormalEquations::pivotRounding(f, N);
}

/// Random rows over @p n columns, weights over eight decades (the network's spread of sigmas).
void randomRows(std::mt19937_64& rng, int m, int n, Eigen::MatrixXd& A, Eigen::VectorXd& w) {
    std::uniform_real_distribution<double> U(-1.0, 1.0), E(-4.0, 4.0);
    A.resize(m, n);
    w.resize(m);
    for (int r = 0; r < m; ++r) {
        for (int c = 0; c < n; ++c) A(r, c) = U(rng);
        w(r) = std::pow(10.0, E(rng));
    }
}

/// One station of one shared column and three local ones; local columns 0 and 1 are collinear but
/// for @p eps2 of information (rows [1e3, 1e3, 0], [0, sqrt(eps2), 0], [0, 0, 1], and a shared row).
struct NearCollinear {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
    explicit NearCollinear(double eps2) : A_s(Eigen::MatrixXd::Zero(4, 1)), A_r(Eigen::MatrixXd::Zero(4, 3)),
                                          w(Eigen::VectorXd::Ones(4)), y(Eigen::VectorXd::Zero(4)) {
        A_r(0, 0) = 1e3;
        A_r(0, 1) = 1e3;
        A_r(1, 1) = std::sqrt(eps2);
        A_r(2, 2) = 1.0;
        A_s(3, 0) = 1.0;
        y(2) = 0.5;
    }
    std::size_t addTo(NetworkNormalEquations& neq) const {
        const Eigen::MatrixXd W = w.asDiagonal();
        return neq.addStation(A_s.transpose() * W * A_s, A_s.transpose() * W * A_r, A_r.transpose() * W * A_r,
                              A_s.transpose() * W * y, A_r.transpose() * W * y);
    }
};

/// Arm a kernel with the pin-aware pivot test (the reference files' posture) and the given floor.
void arm(NetworkNormalEquations& neq, double floor) {
    neq.setStationPdMedianScale(true);
    neq.setStationPdRankFloor(floor);
}

bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_rankfloor_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

// ===========================================================================
// The statistic
// ===========================================================================

TEST(StationPdRankFloorStatistic, WellPosedBlocksStandFarAboveOne) {
    std::mt19937_64 rng(20261221);
    for (int t = 0; t < 200; ++t) {
        const int n = 5 + static_cast<int>(rng() % 40);
        Eigen::MatrixXd A;
        Eigen::VectorXd w;
        randomRows(rng, 3 * n, n, A, w);
        const auto pr = ratioOf(A, w);
        EXPECT_GT(pr.ratio, 1e3) << "trial " << t << ", n " << n;
        EXPECT_GE(pr.column, 0);
        EXPECT_LT(pr.column, n);
    }
}

TEST(StationPdRankFloorStatistic, BlocksSingularUpToRoundingStayBelowOne) {
    std::mt19937_64 rng(4242);
    for (int t = 0; t < 400; ++t) {
        const int n = 5 + static_cast<int>(rng() % 40);
        Eigen::MatrixXd A;
        Eigen::VectorXd w;
        randomRows(rng, 3 * n, n, A, w);
        // One column is a combination of two others (a clock and a bias that shift together):
        // the block is singular up to the rounding of its own rows.
        const Eigen::Index a = static_cast<Eigen::Index>(rng() % n), b = (a + 1) % n, c = (a + 2) % n;
        A.col(c) = 0.7 * A.col(a) - 1.3 * A.col(b);
        const auto pr = ratioOf(A, w);
        EXPECT_LT(pr.ratio, 1.0) << "trial " << t << ", n " << n;
    }
}

TEST(StationPdRankFloorStatistic, EmptyBlockHasNoVerdict) {
    const Eigen::MatrixXd N(0, 0);
    const Eigen::LDLT<Eigen::MatrixXd> f(N);
    const auto pr = NetworkNormalEquations::pivotRounding(f, N);
    EXPECT_TRUE(std::isinf(pr.ratio));
    EXPECT_EQ(pr.column, -1);
}

// ===========================================================================
// The test in addStation
// ===========================================================================

TEST(StationPdRankFloorTest, RefusesABlockThePivotTestAdmits) {
    // Local columns 0 and 1 hold 2e-8 of information along their difference: the pivot is about
    // 7.5 times the rounding it can carry and 2e-14 of the largest pivot (the pivot test with the
    // largest-pivot scale would refuse it; with the median scale, 1, it passes).
    const NearCollinear s(2e-8);
    {   // Off: admitted, nothing computed.
        NetworkNormalEquations neq(1);
        arm(neq, 0.0);
        const std::size_t k = s.addTo(neq);
        EXPECT_EQ(neq.numStations(), 1u);
        EXPECT_TRUE(std::isnan(neq.stationPivotRoundingRatio(k)));
    }
    double admitted_ratio = 0.0;
    {   // A floor below the ratio: admitted, the ratio recorded.
        NetworkNormalEquations neq(1);
        arm(neq, 1.0);
        const std::size_t k = s.addTo(neq);
        admitted_ratio = neq.stationPivotRoundingRatio(k);
        EXPECT_GT(admitted_ratio, 2.0);
        EXPECT_LT(admitted_ratio, 30.0);
    }
    {   // A floor above it: refused, nothing committed, the record names the floor.
        NetworkNormalEquations neq(1);
        arm(neq, 1e3);
        EXPECT_THROW(s.addTo(neq), std::exception);
        EXPECT_EQ(neq.numStations(), 0u);
        const auto& f = neq.lastStationPdFailure();
        EXPECT_TRUE(f.by_floor);
        EXPECT_TRUE(sameBits(f.floor_ratio, admitted_ratio));
        EXPECT_TRUE(f.floor_col == 0 || f.floor_col == 1);
        EXPECT_FALSE(f.valid);   // the spectral read is the null trace's, not armed here
    }
}

TEST(StationPdRankFloorTest, APivotTestRefusalIsNotTheFloors) {
    // Exactly collinear: the pivot test refuses whatever the floor.
    const NearCollinear s(0.0);
    NetworkNormalEquations neq(1);
        arm(neq, 1.0);
    EXPECT_THROW(s.addTo(neq), std::exception);
    EXPECT_FALSE(neq.lastStationPdFailure().by_floor);
    EXPECT_EQ(neq.lastStationPdFailure().floor_col, -1);
}

TEST(StationPdRankFloorTest, TheNullTraceNamesAFloorRefusalToo) {
    const NearCollinear s(2e-8);
    NetworkNormalEquations neq(1);
        arm(neq, 1e3);
    neq.setStationPdNullTrace(true);
    EXPECT_THROW(s.addTo(neq), std::exception);
    const auto& f = neq.lastStationPdFailure();
    EXPECT_TRUE(f.valid);
    EXPECT_TRUE(f.by_floor);
    EXPECT_EQ(f.n_local, 3);
}

TEST(StationPdRankFloorTest, FormedAndCommittedEqualsTheSerialAdd) {
    const NearCollinear s(2e-8);
    const NetworkNormalEquations::StationPrior none;
    for (const double floor : {1.0, 1e3}) {
        NetworkNormalEquations serial(1), formed(1);
        arm(serial, floor);
        arm(formed, floor);
        std::vector<NetworkNormalEquations::StationObservations> in{{&s.A_s, &s.A_r, &s.w, &s.y, &none}};
        formed.formStations(in, 2);
        bool threw_a = false, threw_b = false;
        std::size_t a = 0, b = 0;
        try { a = serial.addStationObservations(s.A_s, s.A_r, s.w, s.y, none); } catch (const std::exception&) { threw_a = true; }
        try { b = formed.commitStation(0); } catch (const std::exception&) { threw_b = true; }
        ASSERT_EQ(threw_a, threw_b) << "floor " << floor;
        if (threw_a) {
            EXPECT_TRUE(serial.lastStationPdFailure().by_floor);
            EXPECT_TRUE(formed.lastStationPdFailure().by_floor);
            EXPECT_TRUE(sameBits(serial.lastStationPdFailure().floor_ratio, formed.lastStationPdFailure().floor_ratio));
            EXPECT_EQ(serial.lastStationPdFailure().floor_col, formed.lastStationPdFailure().floor_col);
        } else {
            EXPECT_TRUE(sameBits(serial.stationPivotRoundingRatio(a), formed.stationPivotRoundingRatio(b)));
        }
    }
}

// ===========================================================================
// The key
// ===========================================================================

TEST(StationPdRankFloorConfig, OffByDefaultLoadedAndBounded) {
    GnssConfig off, on, low, high, zero;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"].erase("station_pd_rank_floor"); }, off, "off"));
    EXPECT_EQ(off.getNetworkConfig().station_pd_rank_floor, 0.0);
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"]["station_pd_rank_floor"] = 1.0; }, on, "on"));
    EXPECT_EQ(on.getNetworkConfig().station_pd_rank_floor, 1.0);
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) { j["network"]["station_pd_rank_floor"] = 0.0; }, zero, "zero"));
    EXPECT_EQ(zero.getNetworkConfig().station_pd_rank_floor, 0.0);
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_pd_rank_floor"] = -1.0; }, low, "low"));
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_pd_rank_floor"] = 2000.0; }, high, "high"));
}
