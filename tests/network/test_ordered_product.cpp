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
 *  4. the shared normals cannot be read while blocks are due.
 *
 * On a build without fused multiply-add the product declines every shape: cases 1 and 2 are skipped there.
 */

#include <gtest/gtest.h>
#include <Eigen/Dense>

#include <algorithm>
#include <cstring>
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
                    compared += compareProduct(rng, m, n, q, kind, 8);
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
