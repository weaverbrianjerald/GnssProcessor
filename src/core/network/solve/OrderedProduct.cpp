/**
 * @file OrderedProduct.cpp
 * @brief Implementation of the ordered product (network/solve/OrderedProduct.hpp).
 */

#include "network/solve/OrderedProduct.hpp"

#include <algorithm>
#include <array>

#if defined(EIGEN_VECTORIZE_AVX2) && defined(EIGEN_VECTORIZE_FMA) && !defined(EIGEN_VECTORIZE_AVX512)
#define GNSS_ORDERED_PRODUCT 1
#include <immintrin.h>
#endif

namespace GnssProcessor {

bool orderedProductOnThisBuild() {
#ifdef GNSS_ORDERED_PRODUCT
    using Traits = Eigen::internal::gebp_traits<double, double>;
    return Traits::mr == 12 && Traits::nr == 4 && Traits::LhsProgress == 4;
#else
    return false;
#endif
}

namespace {

constexpr Eigen::Index kTile = 12;   ///< rows of the kernel's tile
constexpr Eigen::Index kCols = 4;    ///< columns of the kernel's tile

/// Eigen's cutting of a product (rows x depth) * (depth x cols) on one thread: false when it does not run its blocked
/// kernel, or cuts the rows or the columns inside a tile.  @p panel receives its depth panel.
bool wholeTiles(Eigen::Index rows, Eigen::Index cols, Eigen::Index depth, Eigen::Index& panel) {
    if (rows < 2 || cols < 2 || depth < 1) return false;
    if (rows + cols + depth < EIGEN_GEMM_TO_COEFFBASED_THRESHOLD) return false;
    Eigen::Index kc = depth, mc = rows, nc = cols;
    Eigen::internal::computeProductBlockingSizes<double, double>(kc, mc, nc, Eigen::Index(1));
    panel = std::min(kc, depth);
    return (mc >= rows || mc % kTile == 0) && (nc >= cols || nc % kCols == 0);
}

/// The last columns of A whose rows of the product Eigen forms: the rest below a tile, and one tile more when a single
/// column would remain (Eigen forms a product of a single row by another kernel).
Eigen::Index tailCols(const OrderedRows& r) {
    const Eigen::Index rest = r.cols - r.top;
    return rest == 1 && r.top >= kTile ? rest + kTile : rest;
}

#ifdef GNSS_ORDERED_PRODUCT
/// Continues the chains of one tile (12 rows, 4 columns of the product) over @p depth rows of packed factors.
void continueTile(const double* a, const double* x, Eigen::Index depth, double* c, Eigen::Index ld) {
    std::array<__m256d, 12> r;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 3; ++i) r[3 * j + i] = _mm256_loadu_pd(c + j * ld + 4 * i);
    __m256d r00 = r[0], r01 = r[1], r02 = r[2], r10 = r[3], r11 = r[4], r12 = r[5];
    __m256d r20 = r[6], r21 = r[7], r22 = r[8], r30 = r[9], r31 = r[10], r32 = r[11];
    for (Eigen::Index k = 0; k < depth; ++k, a += kTile, x += kCols) {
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
    r = {r00, r01, r02, r10, r11, r12, r20, r21, r22, r30, r31, r32};
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 3; ++i) _mm256_storeu_pd(c + j * ld + 4 * i, r[3 * j + i]);
}

/// c <- fma(a, x, c), one element.
inline void continueOne(double a, double x, double& c) {
    c = _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(a), _mm_set_sd(x), _mm_set_sd(c)));
}
#else
void continueTile(const double*, const double*, Eigen::Index, double*, Eigen::Index) {}
inline void continueOne(double, double, double&) {}
#endif

}  // namespace

bool orderedRowsPrepare(const Eigen::MatrixXd& A, const std::vector<Eigen::Index>& product_cols,
                        OrderedRows& out) {
    if (!orderedProductOnThisBuild() || Eigen::nbThreads() != 1) return false;
    out.depth = A.rows();
    out.cols = A.cols();
    out.top = out.cols - out.cols % kTile;
    out.panel = 0;
    const Eigen::Index tail = tailCols(out);
    for (const Eigen::Index n : product_cols) {
        Eigen::Index whole = 0, last = 0;
        if (!wholeTiles(out.cols, n, out.depth, whole)) return false;
        if (tail > 0 && (!wholeTiles(tail, n, out.depth, last) || last != whole)) return false;
        if (out.panel != 0 && out.panel != whole) return false;
        out.panel = whole;
    }
    if (out.panel == 0 || out.top == 0) return false;

    // The entries of every row; a row filled to more than a quarter is a dense one.
    std::vector<Eigen::Index> filled(static_cast<std::size_t>(out.depth), 0);
    for (Eigen::Index j = 0; j < out.top; ++j) {
        const double* a = A.data() + j * out.depth;
        for (Eigen::Index k = 0; k < out.depth; ++k) filled[static_cast<std::size_t>(k)] += a[k] != 0.0;
    }
    const auto dense = [&](Eigen::Index k) { return 4 * filled[static_cast<std::size_t>(k)] > out.top; };
    out.runs.clear();
    std::size_t n_packed = 0, n_entries = 0;
    out.first.assign(static_cast<std::size_t>(out.depth) + 1, 0);
    for (Eigen::Index k = 0; k < out.depth; ++k) {
        const bool d = dense(k);
        if (out.runs.empty() || out.runs.back().panel_end || out.runs.back().dense != d)
            out.runs.push_back(OrderedRows::Run{k, 0, d, false, n_packed});
        OrderedRows::Run& run = out.runs.back();
        ++run.rows;
        run.panel_end = (k + 1) % out.panel == 0 || k + 1 == out.depth;
        out.first[static_cast<std::size_t>(k)] = n_entries;
        if (d) n_packed += static_cast<std::size_t>(out.top);
        else   n_entries += static_cast<std::size_t>(filled[static_cast<std::size_t>(k)]);
    }
    out.first[static_cast<std::size_t>(out.depth)] = n_entries;
    out.entries.resize(n_entries);
    out.packed.resize(n_packed);
    std::vector<std::size_t> next(out.first.begin(), out.first.end() - 1);
    for (Eigen::Index j = 0; j < out.top; ++j) {
        const double* a = A.data() + j * out.depth;
        for (const OrderedRows::Run& run : out.runs) {
            if (run.dense) {
                const Eigen::Index tile = j / kTile;
                double* p = out.packed.data() + run.at + tile * kTile * run.rows + j % kTile;
                for (Eigen::Index k = 0; k < run.rows; ++k) p[k * kTile] = a[run.row0 + k];
            } else {
                for (Eigen::Index k = run.row0; k < run.row0 + run.rows; ++k)
                    if (a[k] != 0.0) out.entries[next[static_cast<std::size_t>(k)]++] = {j, a[k]};
            }
        }
    }
    return true;
}

void orderedProductAdd(const OrderedRows& rows, const Eigen::MatrixXd& A, const Eigen::MatrixXd& X, double* out,
                       Eigen::Index ld) {
    const Eigen::Index n = X.cols(), depth = rows.depth, top = rows.top;
    thread_local std::vector<double> chain, sum, x4;     // four columns of the product, and of the right factor by rows
    chain.resize(static_cast<std::size_t>(kCols * top));
    x4.resize(static_cast<std::size_t>(kCols * depth));
    const bool one_panel = rows.panel >= depth;
    for (Eigen::Index j0 = 0; j0 < n; j0 += kCols) {
        const Eigen::Index nj = std::min(kCols, n - j0);
        std::fill(chain.begin(), chain.end(), 0.0);
        if (!one_panel) sum.assign(static_cast<std::size_t>(kCols * top), 0.0);
        for (const OrderedRows::Run& run : rows.runs) {
            if (run.dense) {
                for (Eigen::Index c = 0; c < kCols; ++c) {
                    const double* x = c < nj ? X.data() + (j0 + c) * depth + run.row0 : nullptr;
                    double* to = x4.data() + c;
                    for (Eigen::Index k = 0; k < run.rows; ++k) to[k * kCols] = x ? x[k] : 0.0;
                }
                const double* a = rows.packed.data() + run.at;
                for (Eigen::Index i = 0; i < top; i += kTile)
                    continueTile(a + i * run.rows, x4.data(), run.rows, chain.data() + i, top);
            } else {
                for (Eigen::Index c = 0; c < nj; ++c) {
                    const double* x = X.data() + (j0 + c) * depth;
                    double* to = chain.data() + c * top;
                    for (Eigen::Index k = run.row0; k < run.row0 + run.rows; ++k) {
                        if (x[k] == 0.0) continue;
                        const std::size_t end = rows.first[static_cast<std::size_t>(k) + 1];
                        for (std::size_t e = rows.first[static_cast<std::size_t>(k)]; e < end; ++e)
                            continueOne(rows.entries[e].value, x[k], to[rows.entries[e].col]);
                    }
                }
            }
            if (run.panel_end && !one_panel) {
                for (std::size_t t = 0; t < sum.size(); ++t) sum[t] += chain[t];
                std::fill(chain.begin(), chain.end(), 0.0);
            }
        }
        const double* formed = one_panel ? chain.data() : sum.data();
        for (Eigen::Index c = 0; c < nj; ++c) {
            double* to = out + (j0 + c) * ld;
            const double* from = formed + c * top;
            for (Eigen::Index i = 0; i < top; ++i) to[i] += from[i];
        }
    }
    const Eigen::Index tail = tailCols(rows), rest = rows.cols - top;
    if (rest == 0) return;
    thread_local Eigen::MatrixXd last;
    last.noalias() = A.rightCols(tail).transpose() * X;
    for (Eigen::Index j = 0; j < n; ++j)
        for (Eigen::Index i = 0; i < rest; ++i) out[j * ld + top + i] += last(tail - rest + i, j);
}

}  // namespace GnssProcessor
