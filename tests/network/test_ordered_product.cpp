/**
 * @file test_ordered_product.cpp
 * @brief Tests for the ordered product (network/solve/OrderedProduct.hpp) and for the station forming that uses it
 *        (`NetworkNormalEquations::formStations`, `commitStation`, `addDueBorders`).
 *
 * The product leaves out the zero terms of @f$A^\top X@f$ and may not change a bit.  Its order is a property of
 * Eigen's kernel, so it is compared with Eigen's own product:
 *
 *  1. every remainder of the product's rows modulo 12 and of its columns modulo 4, depths on both sides of the
 *     8-row unrolling and of Eigen's depth panel, sparse and dense rows in every order, whole and cut into blocks;
 *  2. the shapes it declines, and the network's own shape, which it must accept;
 *  3. a kernel whose stations are all committed before their shared blocks are added, against the serial add; a
 *     station that is not plain (a negative weight) in between takes the dense product and keeps its place;
 *  4. a rejected station, stations deeper than one depth panel, and stations with values that are not finite or
 *     too large, each between stations that owe their blocks: the same results and the same messages;
 *  5. the shared normals cannot be read while blocks are due.
 *
 * On a build without fused multiply-add the product declines every shape: cases 1 and 2 are skipped there.
 */

#include <gtest/gtest.h>
#include <Eigen/Dense>

#include <algorithm>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "network/solve/NormalEquations.hpp"
#include "network/solve/OrderedProduct.hpp"

namespace GnssProcessor {
namespace {

/// One Eigen thread for the scope of a test, as in the network's epoch loop.
struct PinnedEigen {
    int saved;
    PinnedEigen() : saved(Eigen::nbThreads()) { Eigen::setNbThreads(1); }
    ~PinnedEigen() { Eigen::setNbThreads(saved); }
};

bool sameBits(const Eigen::MatrixXd& a, const Eigen::MatrixXd& b) {
    return a.rows() == b.rows() && a.cols() == b.cols()
           && (a.size() == 0
               || std::memcmp(a.data(), b.data(), sizeof(double) * static_cast<std::size_t>(a.size())) == 0);
}

/// Rows of a station: @p kind gives each row's kind by its letter, repeated over the depth ('s' touches up to four
/// columns, 'd' all of them, 'h' about half, '0' none).
Eigen::MatrixXd rowsOf(std::mt19937_64& rng, Eigen::Index m, Eigen::Index n, const std::string& kind) {
    std::uniform_real_distribution<double> U(-1.0, 1.0);
    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(m, n);
    for (Eigen::Index k = 0; k < m; ++k) {
        const char c = kind[static_cast<std::size_t>(k) % kind.size()];
        for (int t = 0; c == 's' && t < 4; ++t) A(k, static_cast<Eigen::Index>(rng() % n)) = U(rng);
        for (Eigen::Index j = 0; (c == 'd' || c == 'h') && j < n; ++j)
            if (c == 'd' || U(rng) > 0.0) A(k, j) = U(rng);
    }
    return A;
}

/// The ordered product against Eigen's, whole and in blocks of @p width columns; false when it declines the shape.
bool compareProduct(std::mt19937_64& rng, Eigen::Index m, Eigen::Index n, Eigen::Index q, const std::string& kind,
                    Eigen::Index width) {
    const Eigen::MatrixXd A = rowsOf(rng, m, n, kind);
    Eigen::MatrixXd X = rowsOf(rng, m, q, "dsh");
    if (q > 5) X.col(5).setConstant(-0.0);
    const Eigen::MatrixXd start = rowsOf(rng, n, q, "d"), dense = A.transpose() * X;
    const Eigen::Index blocks = std::max<Eigen::Index>(1, q / width);
    const Eigen::Index last = q - (blocks - 1) * width;
    OrderedRows rows;
    if (!orderedRowsPrepare(A, {q, blocks > 1 ? width : q, last}, rows)) return false;
    const std::string shape = "depth " + std::to_string(m) + ", " + std::to_string(n) + " x " + std::to_string(q)
                              + ", rows " + kind;
    Eigen::MatrixXd whole = Eigen::MatrixXd::Zero(n, q), added = start;
    orderedProductAdd(rows, A, X, whole.data(), n);
    EXPECT_TRUE(sameBits(whole, dense)) << shape;
    for (Eigen::Index b = 0; b < blocks; ++b) {
        const Eigen::MatrixXd part = X.middleCols(b * width, b + 1 == blocks ? last : width);
        orderedProductAdd(rows, A, part, added.data() + b * width * n, n);
    }
    EXPECT_TRUE(sameBits(added, start + dense)) << shape << ", added in blocks of " << width;
    return true;
}

#define SKIP_UNLESS_ORDERED_PRODUCT_ON_THIS_BUILD() \
    if (!orderedProductOnThisBuild()) GTEST_SKIP() << "this build has no fused multiply-add"

TEST(OrderedProductTest, EqualsEigensProductBitForBit) {
    SKIP_UNLESS_ORDERED_PRODUCT_ON_THIS_BUILD();
    const PinnedEigen pin;
    std::mt19937_64 rng(3);
    int compared = 0;
    for (Eigen::Index n = 48; n < 60; ++n)                       // every remainder modulo 12
        for (const Eigen::Index q : {33, 34, 35, 36})            // every remainder modulo 4
            for (const Eigen::Index m : {7, 8, 9, 64, 101})
                for (const char* kind : {"s", "d", "ssd", "dds0", "sdh"})
                    compared += compareProduct(rng, m, n, q, kind, 16);   // narrower ones are too small
    EXPECT_EQ(compared, 12 * 4 * 5 * 5) << "a shape was declined";
}

TEST(OrderedProductTest, EqualsEigensProductBeyondOneDepthPanel) {
    SKIP_UNLESS_ORDERED_PRODUCT_ON_THIS_BUILD();
    const PinnedEigen pin;
    std::mt19937_64 rng(4);
    // Depths around one, two and three panels of 248 rows (a first-level cache of 32 KB); a larger cache moves the cut.
    for (const Eigen::Index m : {247, 248, 249, 256, 300, 495, 496, 497, 760})
        for (const Eigen::Index n : {60, 66, 73})
            EXPECT_TRUE(compareProduct(rng, m, n, 38, "sssddd0h", 12)) << m << " rows, " << n;
}

TEST(OrderedProductTest, AcceptsTheNetworksShapes) {
    SKIP_UNLESS_ORDERED_PRODUCT_ON_THIS_BUILD();
    const PinnedEigen pin;
    std::mt19937_64 rng(5);
    for (const Eigen::Index n : {339, 420, 489, 944}) {
        EXPECT_TRUE(compareProduct(rng, 178, n, n, "sssssddd", 124));   // the shared block, cut for four threads
        EXPECT_TRUE(compareProduct(rng, 178, n, 105, "sssssddd", 105)); // the cross block
    }
}

TEST(OrderedProductTest, DeclinesWhatEigenFormsOtherwise) {
    SKIP_UNLESS_ORDERED_PRODUCT_ON_THIS_BUILD();
    const PinnedEigen pin;
    std::mt19937_64 rng(6);
    OrderedRows rows;
    EXPECT_FALSE(orderedRowsPrepare(rowsOf(rng, 40, 60, "sd"), {1}, rows)) << "a single column";
    EXPECT_FALSE(orderedRowsPrepare(rowsOf(rng, 40, 11, "sd"), {30}, rows)) << "no whole tile";
    EXPECT_FALSE(orderedRowsPrepare(rowsOf(rng, 40, 60, "sd"), {}, rows)) << "no product";
    Eigen::setNbThreads(3);
    EXPECT_FALSE(orderedRowsPrepare(rowsOf(rng, 40, 60, "sd"), {30}, rows)) << "several Eigen threads";
}

/// A station's inputs with about @p dense carried rows behind its data rows.
struct Station {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
    NetworkNormalEquations::StationPrior prior;
};

Station stationOf(std::mt19937_64& rng, Eigen::Index n_shared, Eigen::Index n_local, int data, int dense) {
    std::uniform_real_distribution<double> U(-1.0, 1.0);
    Station s;
    s.A_s.resize(data + dense + 3, n_shared);
    s.A_s << rowsOf(rng, data, n_shared, "s"), rowsOf(rng, dense, n_shared, "d"), rowsOf(rng, 3, n_shared, "s");
    s.A_r = rowsOf(rng, s.A_s.rows(), n_local, "sssh");
    s.w = Eigen::VectorXd::NullaryExpr(s.A_s.rows(), [&] { return 0.01 + 100.0 * std::abs(U(rng)); });
    s.y = Eigen::VectorXd::NullaryExpr(s.A_s.rows(), [&] { return U(rng); });
    for (int c = 0; c < static_cast<int>(n_local); ++c) s.prior.cols.push_back(c);
    s.prior.dNrr = Eigen::VectorXd::Constant(n_local, 50.0);
    s.prior.dur = Eigen::VectorXd::Constant(n_local, 0.1);
    return s;
}

TEST(OrderedProductTest, DueBordersEqualTheSerialAdds) {
    const PinnedEigen pin;
    for (const int threads : {2, 4, 7, 20}) {
        std::mt19937_64 rng(70 + threads);
        const Eigen::Index ns = 139 + 7 * threads, nr = 31;
        std::vector<Station> st;
        for (int k = 0; k < 9; ++k) st.push_back(stationOf(rng, ns, nr, 40 + 5 * k, 25));
        st[4].w(2) = -1e-3;   // not plain: the dense product, between stations that owe their blocks
        std::vector<NetworkNormalEquations::StationObservations> in;
        for (const Station& s : st) in.push_back({&s.A_s, &s.A_r, &s.w, &s.y, &s.prior});
        NetworkNormalEquations serial(ns), formed(ns);
        const Eigen::MatrixXd first = 3.0 * Eigen::MatrixXd::Identity(ns, ns);
        const Eigen::MatrixXd between = Eigen::MatrixXd::Constant(ns, ns, 1e-3);
        const Eigen::VectorXd none = Eigen::VectorXd::Zero(ns);
        serial.addSharedInfo(first, none);
        formed.addSharedInfo(first, none);
        formed.formStations(in, threads);
        for (std::size_t k = 0; k < st.size(); ++k) {
            serial.addStationObservations(st[k].A_s, st[k].A_r, st[k].w, st[k].y, st[k].prior);
            formed.commitStation(k);
            if (k == 6) {   // shared information between two commits keeps its place too
                serial.addSharedInfo(between, none);
                formed.addSharedInfo(between, none);
            }
        }
        if (orderedProductOnThisBuild()) EXPECT_THROW(formed.sharedNormals(), std::logic_error);
        formed.addDueBorders();
        EXPECT_TRUE(sameBits(serial.sharedNormals(), formed.sharedNormals())) << threads << " threads";
        for (std::size_t k = 0; k < st.size(); ++k)
            EXPECT_TRUE(sameBits(serial.stationCrossBlock(k), formed.stationCrossBlock(k))) << "station " << k;
        serial.reduce();
        formed.reduce();
        EXPECT_TRUE(sameBits(serial.reducedSharedNormals(), formed.reducedSharedNormals())) << threads << " threads";
        EXPECT_EQ(formed.parallelStageCounts().by_columns, orderedProductOnThisBuild() ? 8 : 0);
    }
}

/// Adds @p st to a serial kernel and, formed together, to another; expects the same messages, blocks and counts.
/// @return The stations whose blocks were added by columns.
long long compareStations(const std::vector<Station>& st, Eigen::Index ns, const std::string& what) {
    std::vector<NetworkNormalEquations::StationObservations> in;
    for (const Station& s : st) in.push_back({&s.A_s, &s.A_r, &s.w, &s.y, &s.prior});
    NetworkNormalEquations serial(ns), formed(ns);
    formed.formStations(in, 4);
    for (std::size_t k = 0; k < st.size(); ++k) {
        std::string a, b;
        try { serial.addStationObservations(st[k].A_s, st[k].A_r, st[k].w, st[k].y, st[k].prior); }
        catch (const std::exception& e) { a = e.what(); }
        try { formed.commitStation(k); }
        catch (const std::exception& e) { b = e.what(); }
        EXPECT_EQ(a, b) << what << ", station " << k;
    }
    formed.addDueBorders();
    EXPECT_EQ(serial.numStations(), formed.numStations()) << what;
    EXPECT_TRUE(sameBits(serial.sharedNormals(), formed.sharedNormals())) << what;
    EXPECT_TRUE(sameBits(serial.sharedRhs(), formed.sharedRhs())) << what;
    for (std::size_t k = 0; k < std::min(serial.numStations(), formed.numStations()); ++k)
        EXPECT_TRUE(sameBits(serial.stationCrossBlock(k), formed.stationCrossBlock(k))) << what << ", station " << k;
    return formed.parallelStageCounts().by_columns;
}

TEST(OrderedProductTest, ARejectedStationBetweenOthersLeavesNoTrace) {
    const PinnedEigen pin;
    std::mt19937_64 rng(21);
    std::vector<Station> st;
    for (int k = 0; k < 5; ++k) st.push_back(stationOf(rng, 150, 24, 60, 20));
    st[2].A_r.col(3).setZero();
    st[2].prior = {};                 // a local column that nothing informs
    NetworkNormalEquations alone(150);
    EXPECT_THROW(alone.addStationObservations(st[2].A_s, st[2].A_r, st[2].w, st[2].y, st[2].prior),
                 std::invalid_argument);
    EXPECT_EQ(compareStations(st, 150, "a rejected station"), orderedProductOnThisBuild() ? 4 : 0);
}

TEST(OrderedProductTest, StationsDeeperThanOneDepthPanel) {
    const PinnedEigen pin;
    std::mt19937_64 rng(22);
    std::vector<Station> st;
    for (const int data : {150, 230, 300, 520}) st.push_back(stationOf(rng, 163, 24, data, 40));
    EXPECT_EQ(compareStations(st, 163, "deep stations"), orderedProductOnThisBuild() ? 4 : 0);
}

TEST(OrderedProductTest, ValuesThatAreNotPlainTakeTheDenseProduct) {
    const PinnedEigen pin;
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    for (const double v : {inf, -inf, nan, 1e120, 1e200}) {
        for (const int where : {0, 1, 2}) {   // a shared entry, a local entry, a weight
            std::mt19937_64 rng(23);
            std::vector<Station> st;
            for (int k = 0; k < 4; ++k) st.push_back(stationOf(rng, 130, 20, 50, 20));
            if (where == 0) st[1].A_s(3, 7) = v;
            if (where == 1) st[1].A_r(3, 7) = v;
            if (where == 2) st[1].w(3) = v;
            const std::string what = std::to_string(v) + " in place " + std::to_string(where);
            const long long by_columns = compareStations(st, 130, what);
            if (orderedProductOnThisBuild()) EXPECT_EQ(by_columns, 3) << what;
        }
    }
    // Products so small that they leave the range of a double: signed zeros and lost digits, the same on both ways.
    std::mt19937_64 rng(24);
    std::vector<Station> st;
    for (int k = 0; k < 3; ++k) st.push_back(stationOf(rng, 130, 20, 50, 20));
    for (Eigen::Index k = 0; k < st[1].A_s.rows(); k += 2) st[1].A_s.row(k) *= 1e-160;
    EXPECT_EQ(compareStations(st, 130, "underflow"), orderedProductOnThisBuild() ? 3 : 0);
}

TEST(OrderedProductTest, ANetworkWithoutSharedColumns) {
    const PinnedEigen pin;
    std::mt19937_64 rng(25);
    std::vector<Station> st(2);
    for (Station& s : st) {
        s.A_s.resize(9, 0);
        s.A_r = rowsOf(rng, 9, 12, "sssh");
        s.w = Eigen::VectorXd::Constant(9, 2.0);
        s.y = Eigen::VectorXd::Constant(9, 0.5);
        for (int c = 0; c < 12; ++c) s.prior.cols.push_back(c);
        s.prior.dNrr = Eigen::VectorXd::Constant(12, 50.0);
        s.prior.dur = Eigen::VectorXd::Constant(12, 0.1);
    }
    EXPECT_EQ(compareStations(st, 0, "no shared columns"), 0);
}

TEST(OrderedProductTest, WhatIsDueIsAddedByTheReductionAndDroppedByAReset) {
    const PinnedEigen pin;
    std::mt19937_64 rng(8);
    const Eigen::Index ns = 100, nr = 20;
    const std::vector<Station> st{stationOf(rng, ns, nr, 40, 20), stationOf(rng, ns, nr, 45, 20)};
    std::vector<NetworkNormalEquations::StationObservations> in;
    for (const Station& s : st) in.push_back({&s.A_s, &s.A_r, &s.w, &s.y, &s.prior});
    NetworkNormalEquations serial(ns), formed(ns);
    formed.formStations(in, 3);
    formed.commitStation(0);
    formed.reset(ns);
    EXPECT_TRUE(formed.sharedNormals().isZero(0.0)) << "nothing of the last epoch may stay";
    formed.formStations(in, 3);
    for (std::size_t k = 0; k < st.size(); ++k) {
        serial.addStationObservations(st[k].A_s, st[k].A_r, st[k].w, st[k].y, st[k].prior);
        formed.commitStation(k);
    }
    serial.reduce();
    formed.reduce();   // without a call of addDueBorders before it
    EXPECT_TRUE(sameBits(serial.reducedSharedNormals(), formed.reducedSharedNormals()));
    EXPECT_TRUE(sameBits(serial.sharedNormals(), formed.sharedNormals()));
}

}  // namespace
}  // namespace GnssProcessor
