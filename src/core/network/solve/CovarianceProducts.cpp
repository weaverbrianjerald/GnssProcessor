/**
 * @file CovarianceProducts.cpp
 * @brief Implementation of the products with the shared covariance (network/solve/CovarianceProducts.hpp).
 */

#include "network/solve/CovarianceProducts.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "network/solve/OrderedProduct.hpp"   // orderedProductOnThisBuild

#if defined(EIGEN_VECTORIZE_AVX2) && defined(EIGEN_VECTORIZE_FMA) && !defined(EIGEN_VECTORIZE_AVX512)
#define GNSS_COVARIANCE_PRODUCTS 1
#include <immintrin.h>
#endif

namespace GnssProcessor {

namespace {

constexpr Eigen::Index kStripRows = 12;   ///< rows formed together, three packets
constexpr Eigen::Index kStripSides = 4;    ///< right sides formed together

#ifdef GNSS_COVARIANCE_PRODUCTS
/// Adds the product of one tile (12 rows) and 4 right sides over one group of @p depth columns to @p res: the chains
/// start at zero and are added once, as Eigen's matrix-vector kernel does.
void addTile(const double* a, const double* x, Eigen::Index depth, double* res, Eigen::Index ld) {
    __m256d r00 = _mm256_setzero_pd(), r01 = r00, r02 = r00, r10 = r00, r11 = r00, r12 = r00;
    __m256d r20 = r00, r21 = r00, r22 = r00, r30 = r00, r31 = r00, r32 = r00;
    for (Eigen::Index k = 0; k < depth; ++k, a += kStripRows, x += kStripSides) {
        const __m256d a0 = _mm256_loadu_pd(a), a1 = _mm256_loadu_pd(a + 4), a2 = _mm256_loadu_pd(a + 8);
        __m256d b = _mm256_broadcast_sd(x);
        r00 = _mm256_fmadd_pd(a0, b, r00); r01 = _mm256_fmadd_pd(a1, b, r01); r02 = _mm256_fmadd_pd(a2, b, r02);
        b = _mm256_broadcast_sd(x + 1);
        r10 = _mm256_fmadd_pd(a0, b, r10); r11 = _mm256_fmadd_pd(a1, b, r11); r12 = _mm256_fmadd_pd(a2, b, r12);
        b = _mm256_broadcast_sd(x + 2);
        r20 = _mm256_fmadd_pd(a0, b, r20); r21 = _mm256_fmadd_pd(a1, b, r21); r22 = _mm256_fmadd_pd(a2, b, r22);
        b = _mm256_broadcast_sd(x + 3);
        r30 = _mm256_fmadd_pd(a0, b, r30); r31 = _mm256_fmadd_pd(a1, b, r31); r32 = _mm256_fmadd_pd(a2, b, r32);
    }
    const auto add = [](double* to, __m256d c) { _mm256_storeu_pd(to, _mm256_add_pd(c, _mm256_loadu_pd(to))); };
    add(res, r00);          add(res + 4, r01);          add(res + 8, r02);
    add(res + ld, r10);     add(res + ld + 4, r11);     add(res + ld + 8, r12);
    add(res + 2 * ld, r20); add(res + 2 * ld + 4, r21); add(res + 2 * ld + 8, r22);
    add(res + 3 * ld, r30); add(res + 3 * ld + 4, r31); add(res + 3 * ld + 8, r32);
}

/// C*G with the bits of C*G.col(j) for every column j.
Eigen::MatrixXd timesColumns(const Eigen::MatrixXd& C, const Eigen::MatrixXd& G) {
    const Eigen::Index n = C.rows(), q = C.cols(), m = G.cols();
    const Eigen::Index top = n - n % kStripRows, rest = n - top;
    // Eigen's own cut of the columns (GeneralMatrixVector.h, the column-major product).
    const Eigen::Index group = q < 128 ? q : (static_cast<std::size_t>(n) * sizeof(double) < 32000 ? 16 : 4);
    const Eigen::Index sets = (m + kStripSides - 1) / kStripSides;
    Eigen::MatrixXd out = Eigen::MatrixXd::Zero(n, sets * kStripSides);   // whole sets of right sides
    std::vector<double> x(static_cast<std::size_t>(group * sets * kStripSides), 0.0);
    std::vector<double> a(static_cast<std::size_t>(group * kStripRows));
    for (Eigen::Index j0 = 0; top > 0 && j0 < q; j0 += group) {
        const Eigen::Index depth = std::min(group, q - j0);
        for (Eigen::Index c = 0; c < m; ++c) {
            double* to = x.data() + (c / kStripSides) * group * kStripSides + c % kStripSides;
            const double* from = G.data() + c * q + j0;
            for (Eigen::Index k = 0; k < depth; ++k) to[k * kStripSides] = from[k];
        }
        for (Eigen::Index i = 0; i < top; i += kStripRows) {
            for (Eigen::Index k = 0; k < depth; ++k)
                std::copy_n(C.data() + (j0 + k) * n + i, kStripRows, a.data() + k * kStripRows);
            for (Eigen::Index s = 0; s < sets; ++s)
                addTile(a.data(), x.data() + s * group * kStripSides, depth, out.data() + s * kStripSides * n + i, n);
        }
    }
    if (rest > 0) {
        // The rows below the last tile are Eigen's: it forms the last of an odd count without packets.  A single
        // row would be taken as an inner product, so one tile goes with it.
        const Eigen::Index tail = rest == 1 && top > 0 ? rest + kStripRows : rest;
        Eigen::VectorXd last(tail);
        for (Eigen::Index c = 0; c < m; ++c) {
            last.noalias() = C.bottomRows(tail) * G.col(c);
            out.col(c).tail(rest) = last.tail(rest);
        }
    }
    return out;
}
#endif

/// Whether Eigen forms a matrix product on the calling thread alone.
bool eigenOnOneThread() {
#ifdef _OPENMP
    if (omp_get_num_threads() > 1) return true;
#endif
    return Eigen::nbThreads() == 1;
}

using Traits = Eigen::internal::gebp_traits<double, double>;
using Source = Eigen::internal::const_blas_data_mapper<double, Eigen::Index, Eigen::ColMajor>;
using Result = Eigen::internal::blas_data_mapper<double, Eigen::Index, Eigen::ColMajor, Eigen::Unaligned, 1>;
using PackLeft = Eigen::internal::gemm_pack_lhs<double, Eigen::Index, Source, Traits::mr, Traits::LhsProgress,
                                                Traits::LhsPacket4Packing, Eigen::ColMajor>;
using PackRight = Eigen::internal::gemm_pack_rhs<double, Eigen::Index, Source, Traits::nr, Eigen::ColMajor>;
using TileKernel =
    Eigen::internal::gebp_kernel<double, double, Eigen::Index, Result, Traits::mr, Traits::nr, false, false>;

}  // namespace

Eigen::VectorXd quadraticForms(const Eigen::MatrixXd& C, const Eigen::MatrixXd& G) {
    Eigen::VectorXd q(G.cols());
#ifdef GNSS_COVARIANCE_PRODUCTS
    if (orderedProductOnThisBuild() && C.rows() > 1) {
        const Eigen::MatrixXd CG = timesColumns(C, G);
        for (Eigen::Index j = 0; j < G.cols(); ++j) {
            const Eigen::VectorXd g = G.col(j), cg = CG.col(j);
            q(j) = g.dot(cg);
        }
        return q;
    }
#endif
    for (Eigen::Index j = 0; j < G.cols(); ++j) {
        const Eigen::VectorXd g = G.col(j);
        q(j) = g.dot(C * g);
    }
    return q;
}

void subtractTransposedProduct(const Eigen::MatrixXd& M, bool m_finite, const Eigen::VectorXd& a,
                               Eigen::VectorXd& g) {
#ifdef GNSS_COVARIANCE_PRODUCTS
    const Eigen::Index n = M.rows(), whole = n - n % 4;
    // Eigen takes the entries of a in packets of four and the last n % 4 one by one.
    if (m_finite && orderedProductOnThisBuild() && M.cols() > 1 && n > 1
        && a.tail(n - whole).cwiseEqual(0.0).all()) {
        thread_local std::vector<Eigen::Index> kept;
        kept.clear();
        for (Eigen::Index i = 0; i < whole; i += 4)
            if (a(i) != 0.0 || a(i + 1) != 0.0 || a(i + 2) != 0.0 || a(i + 3) != 0.0) kept.push_back(i);
        if (kept.empty()) return;
        constexpr Eigen::Index kAtOnce = 8;   // columns of M formed together
        for (Eigen::Index j0 = 0; j0 < M.cols(); j0 += kAtOnce) {
            const Eigen::Index nj = std::min(kAtOnce, M.cols() - j0);
            __m256d c[kAtOnce];
            for (__m256d& v : c) v = _mm256_setzero_pd();
            for (const Eigen::Index i : kept) {
                const __m256d b = _mm256_loadu_pd(a.data() + i);
                const double* col = M.data() + j0 * n + i;
                for (Eigen::Index j = 0; j < nj; ++j, col += n) c[j] = _mm256_fmadd_pd(_mm256_loadu_pd(col), b, c[j]);
            }
            for (Eigen::Index j = 0; j < nj; ++j) g(j0 + j) -= Eigen::internal::predux(c[j]);
        }
        return;
    }
#endif
    (void)m_finite;
    g.noalias() -= M.transpose() * a;
}

PackedRightFactor::PackedRightFactor(const Eigen::MatrixXd& B)
    : rows_(B.rows()), cols_(B.cols()), panel_(B.rows()), values_(B.size()) {
    if (B.size() == 0) return;
    Eigen::Index left_rows = 2, cols = cols_;   // the depth panel does not depend on them
    Eigen::internal::computeProductBlockingSizes<double, double>(panel_, left_rows, cols, Eigen::Index(1));
    const Source source(B.data(), rows_);
    PackRight pack;
    for (Eigen::Index k = 0; k < rows_; k += panel_)
        pack(values_.data() + k * cols_, source.getSubMapper(k, 0), std::min(panel_, rows_ - k), cols_);
}

bool packedProduct(const Eigen::MatrixXd& A, const PackedRightFactor& B, Eigen::MatrixXd& out) {
    const Eigen::Index rows = A.rows(), depth = B.rows(), cols = B.cols();
    if (A.cols() != depth || rows < 2 || cols < 2 || depth < 1 || !eigenOnOneThread()) return false;
    if (rows + cols + depth < EIGEN_GEMM_TO_COEFFBASED_THRESHOLD) return false;
    // Eigen's own cut of this product.  The packed columns serve every cut at whole tiles.
    Eigen::Index kc = depth, mc = rows, nc = cols;
    Eigen::internal::computeProductBlockingSizes<double, double>(kc, mc, nc, Eigen::Index(1));
    mc = std::min(mc, rows);
    nc = std::min(nc, cols);
    if (kc != B.panel_ || (nc < cols && nc % Traits::nr != 0)) return false;

    out.setZero(rows, cols);
    thread_local Eigen::VectorXd left;   // aligned, as the kernel reads it
    if (left.size() < kc * mc) left.resize(kc * mc);
    const Source source(A.data(), rows);
    const Result result(out.data(), rows, 1);
    PackLeft pack;
    TileKernel kernel;
    for (Eigen::Index i = 0; i < rows; i += mc) {
        const Eigen::Index ni = std::min(mc, rows - i);
        for (Eigen::Index k = 0; k < depth; k += kc) {
            const Eigen::Index nk = std::min(kc, depth - k);
            pack(left.data(), source.getSubMapper(i, k), nk, ni);
            for (Eigen::Index j = 0; j < cols; j += nc)
                kernel(result.getSubMapper(i, j), left.data(), B.values_.data() + k * cols + j * nk, ni, nk,
                       std::min(nc, cols - j), 1.0);
        }
    }
    return true;
}

}  // namespace GnssProcessor
