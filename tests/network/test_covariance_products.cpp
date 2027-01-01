/**
 * @file test_covariance_products.cpp
 * @brief The products with the shared covariance (network/solve/CovarianceProducts.hpp) and the two reads of the
 *        solved station that use them, against the values formed by Eigen's own products.
 *
 * Every comparison is of the bytes.  What is pinned:
 *  1. the quadratic forms, for every remainder of the size modulo 12, on both sides of Eigen's change of the column
 *     group at 128 columns, and for every remainder of the number of right sides modulo 4;
 *  2. the transposed product without its zero terms: sparse, dense and empty vectors, zeros of either sign, a nonzero
 *     entry among the last ones that Eigen takes singly, and a matrix that is not finite, where no term may be
 *     left out;
 *  3. the product by a packed right factor, for block sizes of every tile of Eigen's kernel and depths on both sides
 *     of its depth panel, and the shapes it declines;
 *  4. NetworkNormalEquations::rowRedundancy and blockResidualCofactor, with and without the packed covariance, at 1,
 *     2, 4 and 10 threads reading one packed covariance, against the expressions they had before, written out here; a
 *     station without columns of its own and rows with negative zeros are among the stations;
 *  5. a packed covariance is a copy: it keeps the values it was made from, and one of another size is refused.
 */
#include <gtest/gtest.h>

#include "network/solve/CovarianceProducts.hpp"
#include "network/solve/NormalEquations.hpp"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace GnssProcessor;

namespace {

/// One Eigen thread for the scope of a case, as in the network's epoch loop.
struct OneEigenThread {
    int saved = Eigen::nbThreads();
    OneEigenThread() { Eigen::setNbThreads(1); }
    ~OneEigenThread() { Eigen::setNbThreads(saved); }
};

bool sameBytes(const Eigen::MatrixXd& a, const Eigen::MatrixXd& b) {
    return a.rows() == b.rows() && a.cols() == b.cols()
           && (a.size() == 0
               || std::memcmp(a.data(), b.data(), sizeof(double) * static_cast<std::size_t>(a.size())) == 0);
}

Eigen::MatrixXd random(std::mt19937_64& rng, Eigen::Index rows, Eigen::Index cols) {
    std::normal_distribution<double> d(0.0, 1.0);
    Eigen::MatrixXd m(rows, cols);
    for (Eigen::Index j = 0; j < cols; ++j)
        for (Eigen::Index i = 0; i < rows; ++i) m(i, j) = d(rng);
    return m;
}

/// A covariance-like matrix with two zero columns and rows, as the gauges leave them.
Eigen::MatrixXd covarianceOf(std::mt19937_64& rng, Eigen::Index n, double scale = 1.0) {
    const Eigen::MatrixXd c = random(rng, n, n);
    Eigen::MatrixXd C = scale / static_cast<double>(n) * (c * c.transpose());
    for (const Eigen::Index z : {Eigen::Index(0), n / 2}) {
        C.row(z).setZero();
        C.col(z).setZero();
    }
    return C;
}

/// Rows with @p nonzeros entries each.
Eigen::MatrixXd sparseRows(std::mt19937_64& rng, Eigen::Index rows, Eigen::Index cols, int nonzeros) {
    std::normal_distribution<double> d(0.0, 1.0);
    Eigen::MatrixXd m = Eigen::MatrixXd::Zero(rows, cols);
    for (Eigen::Index i = 0; i < rows; ++i)
        for (int k = 0; k < nonzeros; ++k) m(i, static_cast<Eigen::Index>(rng() % static_cast<std::uint64_t>(cols))) = d(rng);
    return m;
}

/// @p m with every zero a negative one.
Eigen::MatrixXd withNegativeZeros(const Eigen::MatrixXd& m) {
    return m.unaryExpr([](double v) { return v == 0.0 ? -0.0 : v; });
}

/// The row redundancies as they were formed before: one row at a time, by Eigen's products.
Eigen::VectorXd redundancyAsBefore(const NetworkNormalEquations& neq, std::size_t k, const Eigen::MatrixXd& A_s,
                                   const Eigen::MatrixXd& A_r, const Eigen::VectorXd& w, const Eigen::MatrixXd& C) {
    Eigen::VectorXd r(A_s.rows());
    if (A_r.cols() == 0) {   // a station without columns of its own
        for (Eigen::Index i = 0; i < A_s.rows(); ++i) {
            const Eigen::VectorXd as_i = A_s.row(i).transpose();
            const double r_i = 1.0 - w(i) * as_i.dot(C * as_i);
            r(i) = std::isfinite(r_i) ? std::min(std::max(r_i, 0.0), 1.0) : 0.0;
        }
        return r;
    }
    const auto& factor = neq.stationLocalFactor(k);
    const Eigen::MatrixXd M = factor.solve(neq.stationCrossBlock(k).transpose());
    for (Eigen::Index i = 0; i < A_s.rows(); ++i) {
        const Eigen::VectorXd as_i = A_s.row(i).transpose();
        const Eigen::VectorXd ar_i = A_r.row(i).transpose();
        const Eigen::VectorXd nrr_ar = factor.solve(ar_i);
        const double lev_local = ar_i.dot(nrr_ar);
        const Eigen::VectorXd g = as_i - M.transpose() * ar_i;
        const double lev_shared = g.dot(C * g);
        const double lev = lev_shared + lev_local;
        double r_i = 1.0 - w(i) * lev;
        r_i = std::isfinite(r_i) ? std::min(std::max(r_i, 0.0), 1.0) : 0.0;
        r(i) = r_i;
    }
    return r;
}

/// The residual cofactor as it was formed before.
Eigen::MatrixXd cofactorAsBefore(const NetworkNormalEquations& neq, std::size_t k, const Eigen::MatrixXd& A_s,
                                 const Eigen::MatrixXd& A_r, const Eigen::VectorXd& w, const Eigen::MatrixXd& C) {
    const Eigen::Index b = A_s.rows();
    Eigen::MatrixXd L;
    if (A_r.cols() == 0) {
        L.noalias() = A_s * C * A_s.transpose();
    } else {
        const auto& factor = neq.stationLocalFactor(k);
        const Eigen::MatrixXd nrr_ar = factor.solve(A_r.transpose());
        L.noalias() = A_r * nrr_ar;
        const Eigen::MatrixXd M = factor.solve(neq.stationCrossBlock(k).transpose());
        const Eigen::MatrixXd G = A_s - A_r * M;
        L.noalias() += G * C * G.transpose();
    }
    Eigen::MatrixXd Q(b, b);
    for (Eigen::Index i = 0; i < b; ++i)
        for (Eigen::Index j = i; j < b; ++j) {
            const double lev = 0.5 * (L(i, j) + L(j, i));
            const double v = (i == j) ? (1.0 / w(i) - lev) : -lev;
            Q(i, j) = v;
            Q(j, i) = v;
        }
    return Q;
}

struct Rows {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
};

/// Stations with sparse data rows and dense coupling rows, one local entry each, as the network's.
std::vector<Rows> stationsOf(std::mt19937_64& rng, int count, Eigen::Index n_shared) {
    std::vector<Rows> out;
    for (int s = 0; s < count; ++s) {
        const Eigen::Index n_local = 41 + s, data = 90 + s;   // every remainder modulo 4, more rows than one block of 48
        Rows r;
        r.A_s = Eigen::MatrixXd::Zero(data + n_local, n_shared);
        r.A_r = Eigen::MatrixXd::Zero(data + n_local, n_local);
        r.A_s.topRows(data) = sparseRows(rng, data, n_shared, 3);
        r.A_r.topRows(data) = sparseRows(rng, data, n_local, 4);
        r.A_s.bottomRows(n_local) = 0.1 * random(rng, n_local, n_shared);
        r.A_r.bottomRows(n_local).setIdentity();
        r.w = random(rng, data + n_local, 1).cwiseAbs() + Eigen::VectorXd::Constant(data + n_local, 0.5);
        r.y = random(rng, data + n_local, 1);
        out.push_back(std::move(r));
    }
    return out;
}

}  // namespace

TEST(CovarianceProducts, TheQuadraticFormsAreEigens) {
    const OneEigenThread pin;
    std::mt19937_64 rng(11);
    std::vector<Eigen::Index> sizes{1, 2, 3, 11, 126, 127, 128, 129, 143, 144, 145, 342, 471};
    for (Eigen::Index n = 12; n <= 36; ++n) sizes.push_back(n);
    for (const Eigen::Index n : sizes) {
        const Eigen::MatrixXd C = random(rng, n, n);   // not symmetric: the order of the factors shows
        for (const Eigen::Index m : {1, 2, 3, 4, 5, 48}) {
            Eigen::MatrixXd G = random(rng, n, m);
            if (n > 20) G.middleRows(5, 9).setZero();
            Eigen::VectorXd want(m);
            for (Eigen::Index j = 0; j < m; ++j) {
                const Eigen::VectorXd g = G.col(j);
                want(j) = g.dot(C * g);
            }
            EXPECT_TRUE(sameBytes(quadraticForms(C, G), want)) << n << " columns, " << m << " right sides";
        }
    }
    EXPECT_EQ(quadraticForms(random(rng, 20, 20), Eigen::MatrixXd(20, 0)).size(), 0);
}

TEST(CovarianceProducts, TheTransposedProductLeavesNoBitOut) {
    const OneEigenThread pin;
    std::mt19937_64 rng(12);
    for (const Eigen::Index n : {1, 2, 3, 4, 5, 40, 41, 42, 43, 91}) {
        for (const Eigen::Index cols : {1, 2, 7, 8, 9, 30, 342}) {
            const Eigen::MatrixXd M = random(rng, n, cols);
            for (const int nonzeros : {0, 1, 4, 200}) {
                for (const bool last : {false, true}) {
                    Eigen::VectorXd a = sparseRows(rng, 1, n, nonzeros).transpose();
                    if (last) a(n - 1) = 0.7;
                    const Eigen::VectorXd start = sparseRows(rng, 1, cols, 3).transpose();
                    for (const bool negative : {false, true}) {   // the sign of the zeros of a
                        if (negative) a = withNegativeZeros(a);
                        const Eigen::VectorXd want = start - M.transpose() * a;
                        Eigen::VectorXd got = start;
                        subtractTransposedProduct(M, true, a, got);
                        EXPECT_TRUE(sameBytes(got, want))
                            << n << " x " << cols << ", " << nonzeros << " nonzeros, negative zeros " << negative;
                    }
                }
            }
        }
    }
    Eigen::MatrixXd M = random(rng, 40, 30);
    M(0, 3) = std::numeric_limits<double>::infinity();   // times a zero: not a number, and the sum with it
    Eigen::VectorXd a = Eigen::VectorXd::Zero(40), got = Eigen::VectorXd::Zero(30);
    a(20) = 1.0;
    subtractTransposedProduct(M, M.allFinite(), a, got);
    EXPECT_TRUE(std::isnan(got(3)));
    EXPECT_TRUE(std::isfinite(got(4)));
}

TEST(CovarianceProducts, ThePackedProductIsEigens) {
    const OneEigenThread pin;
    std::mt19937_64 rng(13);
    for (const Eigen::Index n : {17, 30, 47, 48, 49, 50, 51, 192, 247, 248, 249, 342, 471, 500, 621}) {
        const Eigen::MatrixXd C = random(rng, n, n);
        const PackedRightFactor packed(C);
        EXPECT_EQ(packed.rows(), n);
        EXPECT_EQ(packed.cols(), n);
        for (const Eigen::Index b : {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 23, 24, 70, 99}) {
            const Eigen::MatrixXd A = random(rng, b, n);
            const Eigen::MatrixXd want = A * C;
            Eigen::MatrixXd got;
            ASSERT_TRUE(packedProduct(A, packed, got)) << b << " x " << n;
            EXPECT_TRUE(sameBytes(got, want)) << b << " x " << n;
        }
        Eigen::MatrixXd untouched = Eigen::MatrixXd::Constant(1, 1, 3.0);
        EXPECT_FALSE(packedProduct(random(rng, 1, n), packed, untouched)) << "a single row is another kernel's";
        EXPECT_FALSE(packedProduct(random(rng, 4, n + 1), packed, untouched)) << "the sizes do not fit";
        EXPECT_EQ(untouched(0, 0), 3.0);
    }
    Eigen::MatrixXd out;
    EXPECT_FALSE(packedProduct(random(rng, 2, 5), PackedRightFactor(random(rng, 5, 5)), out)) << "a very small product";
    EXPECT_NO_THROW(PackedRightFactor(Eigen::MatrixXd(0, 0)));
    Eigen::setNbThreads(4);
    EXPECT_FALSE(packedProduct(random(rng, 4, 60), PackedRightFactor(random(rng, 60, 60)), out)) << "Eigen on four threads";
}

TEST(CovarianceProducts, TheStationReadsGiveTheEarlierBytesAtAnyThreadCount) {
    const OneEigenThread pin;
    for (const Eigen::Index n_shared : {40, 129, 342}) {
        std::mt19937_64 rng(14);
        std::vector<Rows> stations = stationsOf(rng, 6, n_shared);
        stations[1].A_s = withNegativeZeros(stations[1].A_s);
        stations[1].A_r = withNegativeZeros(stations[1].A_r);
        Rows bare;   // no columns of its own, and more rows than one block of 48
        bare.A_s = withNegativeZeros(sparseRows(rng, 90, n_shared, 3));
        bare.A_r = Eigen::MatrixXd(90, 0);
        bare.w = Eigen::VectorXd::Constant(90, 0.8);
        bare.y = random(rng, 90, 1);
        stations.push_back(std::move(bare));
        NetworkNormalEquations neq(n_shared);
        neq.addSharedInfo(0.5 * Eigen::MatrixXd::Identity(n_shared, n_shared), Eigen::VectorXd::Zero(n_shared));
        for (const Rows& s : stations) neq.addStationObservations(s.A_s, s.A_r, s.w, s.y);
        neq.reduce();
        const Eigen::MatrixXd C = covarianceOf(rng, n_shared, 0.01);
        const PackedRightFactor packed(C);

        struct Read {
            Eigen::VectorXd r;
            std::vector<Eigen::MatrixXd> plain, with;
        };
        const auto blocks = [](const Rows& s) {   // the sizes of satellites' blocks, and a station's whole set of rows
            std::vector<std::pair<Eigen::Index, Eigen::Index>> b;
            Eigen::Index at = 0;
            for (Eigen::Index size = 1; size <= 12; ++size) { b.emplace_back(at, size); at += size; }
            b.emplace_back(0, s.A_s.rows() - s.A_r.cols());
            return b;
        };
        std::vector<Read> want;
        for (std::size_t k = 0; k < stations.size(); ++k) {
            const Rows& s = stations[k];
            Read w;
            w.r = redundancyAsBefore(neq, k, s.A_s, s.A_r, s.w, C);
            ASSERT_GT(((w.r.array() > 0.0) && (w.r.array() < 1.0)).count(), w.r.size() / 2) << "the bounds hide the values";
            for (const auto& [at, size] : blocks(s))
                w.plain.push_back(cofactorAsBefore(neq, k, s.A_s.middleRows(at, size), s.A_r.middleRows(at, size),
                                                   s.w.segment(at, size), C));
            want.push_back(std::move(w));
        }
        for (const int threads : {1, 2, 4, 10}) {
            int team = 1;
#ifdef _OPENMP
            if (threads > 1 && omp_get_num_procs() < 2) GTEST_SKIP() << "one thread alone was compared: no second processor";
#else
            if (threads > 1) GTEST_SKIP() << "one thread alone was compared: no OpenMP";
#endif
            std::vector<Read> got(stations.size());
            #pragma omp parallel num_threads(threads)
            {
#ifdef _OPENMP
                #pragma omp single
                team = omp_get_num_threads();
#endif
                #pragma omp for schedule(dynamic)
                for (long long k = 0; k < static_cast<long long>(stations.size()); ++k) {
                    const std::size_t u = static_cast<std::size_t>(k);
                    const Rows& s = stations[u];
                    got[u].r = neq.rowRedundancy(u, s.A_s, s.A_r, s.w, C);
                    for (const auto& [at, size] : blocks(s)) {
                        const Eigen::MatrixXd Bs = s.A_s.middleRows(at, size), Br = s.A_r.middleRows(at, size);
                        const Eigen::VectorXd bw = s.w.segment(at, size);
                        got[u].plain.push_back(neq.blockResidualCofactor(u, Bs, Br, bw, C));
                        got[u].with.push_back(neq.blockResidualCofactor(u, Bs, Br, bw, C, &packed));
                    }
                }
            }
            if (threads > 1) ASSERT_GT(team, 1) << threads << " threads asked, one ran";
            for (std::size_t k = 0; k < stations.size(); ++k) {
                EXPECT_TRUE(sameBytes(got[k].r, want[k].r)) << n_shared << " shared, station " << k << ", " << threads;
                for (std::size_t j = 0; j < want[k].plain.size(); ++j) {
                    EXPECT_TRUE(sameBytes(got[k].plain[j], want[k].plain[j])) << n_shared << ", " << k << ", block " << j;
                    EXPECT_TRUE(sameBytes(got[k].with[j], want[k].plain[j])) << n_shared << ", " << k << ", packed " << j;
                }
            }
        }
    }
}

TEST(CovarianceProducts, APackedCovarianceIsACopyAndHasToFit) {
    const OneEigenThread pin;
    std::mt19937_64 rng(15);
    const std::vector<Rows> stations = stationsOf(rng, 1, 40);
    NetworkNormalEquations neq(40);
    neq.addSharedInfo(0.5 * Eigen::MatrixXd::Identity(40, 40), Eigen::VectorXd::Zero(40));
    neq.addStationObservations(stations[0].A_s, stations[0].A_r, stations[0].w, stations[0].y);
    neq.reduce();
    const Eigen::MatrixXd Bs = stations[0].A_s.topRows(4), Br = stations[0].A_r.topRows(4);
    const Eigen::VectorXd bw = stations[0].w.head(4);
    Eigen::MatrixXd C = covarianceOf(rng, 40, 0.01);
    const PackedRightFactor packed(C);
    const Eigen::MatrixXd first = neq.blockResidualCofactor(0, Bs, Br, bw, C);
    C *= 1.5;   // another solution's covariance
    const Eigen::MatrixXd second = neq.blockResidualCofactor(0, Bs, Br, bw, C);
    ASSERT_FALSE(sameBytes(first, second));
    EXPECT_TRUE(sameBytes(neq.blockResidualCofactor(0, Bs, Br, bw, C, &packed), first))
        << "a packed covariance is the one it was made from: a caller packs again for a new solution";
    const PackedRightFactor again(C), other(random(rng, 41, 41));
    EXPECT_TRUE(sameBytes(neq.blockResidualCofactor(0, Bs, Br, bw, C, &again), second));
    EXPECT_THROW(neq.blockResidualCofactor(0, Bs, Br, bw, C, &other), std::invalid_argument);
}
