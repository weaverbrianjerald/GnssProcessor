/**
 * @file InverseColumns.cpp
 * @brief The inverse over column blocks and its guard; why the bits stay is in the header and at the guard.
 */

#include "network/solve/InverseColumns.hpp"

#include <algorithm>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace GnssProcessor {

namespace {

/// Whether the column blocks (@p width a multiple of 4, then @p last) get the panels of the whole
/// solve from Eigen's blocking heuristic for a triangular solve (see ldltInverseColumns).
///
/// Eigen's triangular solve with a matrix right-hand side walks the depth in panels of @c kc, solves
/// each panel's triangle in strips of max(@c mr, @c nr) rows, and updates the rows below with the
/// blocked kernel over row panels of @c mc and column tiles of @c nr.  Every one of those cuts is a
/// property of the rows (the order n and the panels), except the column tiles: a column's arithmetic
/// depends on the tile of @c nr columns it falls in, not on how many columns share the call.  The
/// blocks start at multiples of 4, so with @c nr = 4 each column keeps its tile, and the solve over a
/// block equals the whole solve's columns when the block gets the whole solve's @c kc and @c mc.  This
/// holds for either accepted tile: SSE2 doubles (@c mr = 4, `GNSS_ARCH=SSE2`) and AVX2 with fused multiply-add
/// (@c mr = 12, `/arch:AVX2`, the default build).  Two test files check it against the whole solve on the
/// tile of the build they run in: tests/network/test_harvest_coupling_parallel.cpp (the function itself)
/// and tests/network/test_shared_inverse_blocks.cpp (the two inverses of the shared solve).
bool inverseSplitExact(Eigen::Index n, Eigen::Index width, Eigen::Index last) {
    using Traits = Eigen::internal::gebp_traits<double, double>;
    if (Traits::nr != 4 || width % Traits::nr != 0 || width < 8 || last < 8) return false;
    const auto panels = [n](Eigen::Index cols, Eigen::Index& kc, Eigen::Index& mc) {
        kc = n;
        mc = n;
        Eigen::Index nc = cols;
        Eigen::internal::computeProductBlockingSizes<double, double, 4>(kc, mc, nc, Eigen::Index(1));
    };
    Eigen::Index kc0, mc0, kc1, mc1, kc2, mc2;
    panels(n, kc0, mc0);
    panels(width, kc1, mc1);
    panels(last, kc2, mc2);
    return kc0 == kc1 && kc0 == kc2 && mc0 == mc1 && mc0 == mc2;
}

}  // namespace

Eigen::MatrixXd ldltInverseColumns(const Eigen::LDLT<Eigen::MatrixXd>& f, Eigen::Index n,
                                   int n_threads, bool* split) {
    if (split) *split = false;
#ifdef _OPENMP
    if (n_threads > 1 && n >= 16 && Eigen::nbThreads() == 1 && !omp_in_parallel()) {
        // Column blocks: a width that is a multiple of 4 (at least 8) and gives about one block per
        // thread; a remainder narrower than 8 joins the last block.
        Eigen::Index width = (n + n_threads - 1) / n_threads;
        width = std::max<Eigen::Index>(8, (width + 3) & ~Eigen::Index(3));
        Eigen::Index n_blocks = (n + width - 1) / width;
        Eigen::Index last = n - (n_blocks - 1) * width;
        if (last < 8 && n_blocks > 1) {
            --n_blocks;
            last += width;
        }
        if (n_blocks >= 2 && inverseSplitExact(n, width, last)) {
            Eigen::MatrixXd out(n, n);
            std::vector<char> failed(static_cast<std::size_t>(n_blocks), 0);
            // The epoch's one team size, also when there are fewer blocks than threads: under
            // MSVC's OpenMP runtime a region of another size rebuilds the team (about 9 ms of wall
            // per change).
            #pragma omp parallel for schedule(dynamic) num_threads(n_threads)
            for (long long b = 0; b < static_cast<long long>(n_blocks); ++b) {
                const Eigen::Index c0 = static_cast<Eigen::Index>(b) * width;
                const Eigen::Index w = (static_cast<Eigen::Index>(b) + 1 < n_blocks) ? width : last;
                try {
                    out.middleCols(c0, w) = f.solve(Eigen::MatrixXd::Identity(n, n).middleCols(c0, w));
                } catch (...) {
                    failed[static_cast<std::size_t>(b)] = 1;
                }
            }
            if (std::find(failed.begin(), failed.end(), char(1)) == failed.end()) {
                if (split) *split = true;
                return out;
            }
        }
    }
#else
    (void)n_threads;
#endif
    return f.solve(Eigen::MatrixXd::Identity(n, n));
}

}  // namespace GnssProcessor
