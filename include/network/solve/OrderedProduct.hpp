#pragma once
/**
 * @file OrderedProduct.hpp
 * @brief The product @f$A^\top X@f$ of a station's rows, equal to Eigen's bit for bit, without its zero terms.
 *
 * A station's rows on the shared parameters are of two kinds: the data rows, which touch a handful of columns
 * each, and the carried rows, which touch all of them.  Eigen's product spends the same work on both.  On a
 * processor with fused multiply-add its blocked kernel forms each element of @f$C = A^\top X@f$ as one chain over
 * the rows @f$k@f$ in ascending order, @f$c \leftarrow \mathrm{fma}(a_{ki}, x_{kj}, c)@f$ from zero, and then adds
 * it to the result.  A term with a zero factor does not change the chain when both factors are finite, so it can be
 * left out, and the dense rows can continue a chain that the sparse rows before them began.
 *
 * Two parts of Eigen's result are formed otherwise, and are taken into account:
 *  - the last rows of @f$C@f$, fewer than the kernel's 12-row tile, whose chains Eigen splits: Eigen forms them;
 *  - a depth above Eigen's panel depth: the chain restarts at each panel, and the panels are added up.
 *
 * tests/network/test_ordered_product.cpp compares the result with Eigen's own product, and fails when Eigen's
 * kernel changes.
 */

#include <Eigen/Core>

#include <cstddef>
#include <vector>

namespace GnssProcessor {

/// The left factor @f$A@f$ of @ref orderedProductAdd, prepared once and read by any number of threads.
struct OrderedRows {
    /// Consecutive rows of @f$A@f$ of one kind, inside one depth panel.
    struct Run {
        Eigen::Index row0{0};          ///< first row
        Eigen::Index rows{0};          ///< number of rows
        bool         dense{false};     ///< the rows stand in @ref packed; otherwise their entries in @ref entries
        bool         panel_end{false}; ///< the last run of its depth panel
        std::size_t  at{0};            ///< dense: the run's first value in @ref packed
    };
    /// A nonzero entry of a sparse row.
    struct Entry {
        Eigen::Index col;     ///< column of @f$A@f$
        double       value;   ///< the entry
    };
    Eigen::Index             depth{0};   ///< rows of @f$A@f$
    Eigen::Index             cols{0};    ///< columns of @f$A@f$, the rows of the product
    Eigen::Index             top{0};     ///< columns in whole 12-row tiles of the product; Eigen forms the rest
    Eigen::Index             panel{0};   ///< Eigen's depth panel
    std::vector<Run>         runs;       ///< ascending
    std::vector<std::size_t> first;      ///< per row: its first entry in @ref entries (depth + 1 values)
    std::vector<Entry>       entries;    ///< the sparse rows' entries on the first @ref top columns, ascending
    std::vector<double>      packed;     ///< the dense runs: per run, per tile, per row its 12 values
};

/// @brief Whether this build runs the kernel described above (AVX2 with fused multiply-add, tiles of 12 by 4).
/// @return False on every other build; @ref orderedRowsPrepare then declines.
bool orderedProductOnThisBuild();

/**
 * @brief Prepares @p A as the left factor of @ref orderedProductAdd.
 *
 * @param A            The rows (depth x columns).  Every entry is finite: the caller has checked it.
 * @param product_cols The numbers of columns of the right factors to come, and of the whole products they are blocks
 *                     of: each is checked against the way Eigen cuts such a product.
 * @param[out] out     The prepared factor; its buffers are reused.
 * @return False when Eigen does not form such a product as described above (another build, more than one Eigen
 *         thread, a cut inside a tile); @p out is then not to be used.
 */
bool orderedRowsPrepare(const Eigen::MatrixXd& A, const std::vector<Eigen::Index>& product_cols, OrderedRows& out);

/**
 * @brief Adds @f$A^\top X@f$ to @p out: each element is formed as Eigen forms it, then added once.
 *
 * @p X may be a block of columns of a wider right factor: the values are those of the whole product when the block
 * starts at a multiple of 4, ends at one or at the last column, and has more than one column.  Several threads may
 * call it for different blocks.
 *
 * @param rows The prepared @p A.
 * @param A    The matrix @p rows was prepared from, unchanged.
 * @param X    The right factor (depth x columns), every entry finite.
 * @param[in,out] out The sum: @p rows.cols values for each column of @p X.
 * @param ld   Distance between two columns of @p out.
 */
void orderedProductAdd(const OrderedRows& rows, const Eigen::MatrixXd& A, const Eigen::MatrixXd& X, double* out,
                       Eigen::Index ld);

}  // namespace GnssProcessor
