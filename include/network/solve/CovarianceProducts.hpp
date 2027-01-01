#pragma once
/**
 * @file CovarianceProducts.hpp
 * @brief The products with the shared covariance that the residual cofactors need, equal to Eigen's bit for bit.
 *
 * The redundancy numbers and the residual cofactors of a station's rows all multiply by one matrix, the shared
 * covariance @f$C@f$, which is several hundred columns wide and does not change between the calls.  Eigen reads it
 * from memory anew for every row, or packs it anew for every block.  The functions here read or pack it once for
 * many, and give the values Eigen gives:
 *  - @ref quadraticForms runs the chains of Eigen's matrix-vector kernel for many right sides over one reading of
 *    @f$C@f$.  That kernel cuts the columns of @f$C@f$ into groups (16 of them at the widths met here), forms each
 *    element of a group's product as one chain of fused multiply-adds from zero, and adds the groups up in order;
 *  - @ref subtractTransposedProduct leaves out the terms of @f$M^\top a@f$ whose factor in @f$a@f$ is zero, four at
 *    a time as the kernel takes them.  A zero term does not change a chain that began at zero, for a finite @f$M@f$,
 *    up to the sign of a zero: a chain whose terms all underflowed to a negative zero keeps its sign here, where
 *    Eigen's next zero term makes it positive.  The redundancies and cofactors formed from it are the same bits;
 *  - @ref PackedRightFactor holds Eigen's own packing of @f$C@f$, and @ref packedProduct runs Eigen's own tile
 *    kernel on it.
 *
 * On a build without fused multiply-add the first two take Eigen's products.
 * tests/network/test_covariance_products.cpp compares each with Eigen's product and fails when Eigen's kernels change.
 */

#include <Eigen/Core>

namespace GnssProcessor {

/**
 * @brief The values @f$g_j^\top (C\,g_j)@f$ for the columns @f$g_j@f$ of @p G.
 *
 * Each value has the bits of @c g.dot(C*g) with @c g and the product as vectors.
 *
 * @param C Square matrix; every entry of it is read, its symmetry is not used.
 * @param G One right side a column (@c C.rows() rows).
 * @return One value a column of @p G.
 */
Eigen::VectorXd quadraticForms(const Eigen::MatrixXd& C, const Eigen::MatrixXd& G);

/**
 * @brief Subtracts @f$M^\top a@f$ from @p g, with the bits of @c g-M.transpose()*a.
 *
 * After an underflow the sign of a zero in @p g can differ from Eigen's; a product with it has the same value.
 *
 * @param M        Left factor, transposed (@c a.size() rows, @c g.size() columns).
 * @param m_finite Whether every entry of @p M is finite; with false no term is left out.
 * @param a        Right factor, mostly zeros.
 * @param[in,out] g The vector subtracted from.
 */
void subtractTransposedProduct(const Eigen::MatrixXd& M, bool m_finite, const Eigen::VectorXd& a,
                               Eigen::VectorXd& g);

/**
 * @brief A matrix in the packed form in which Eigen's tile kernel reads a right factor.
 *
 * A copy: it does not follow later changes of the matrix.  Any number of threads may read it at once.
 */
class PackedRightFactor {
public:
    /// @brief Packs @p B.
    /// @param B The right factor of the products to come.
    explicit PackedRightFactor(const Eigen::MatrixXd& B);

    /// @return Rows of the packed matrix.
    Eigen::Index rows() const { return rows_; }
    /// @return Columns of the packed matrix.
    Eigen::Index cols() const { return cols_; }

private:
    friend bool packedProduct(const Eigen::MatrixXd& A, const PackedRightFactor& B, Eigen::MatrixXd& out);
    Eigen::Index    rows_{0};    ///< rows of the matrix, the depth of a product
    Eigen::Index    cols_{0};    ///< columns of the matrix
    Eigen::Index    panel_{0};   ///< Eigen's depth panel: the rows packed together
    Eigen::VectorXd values_;     ///< the panels one after the other, each in Eigen's order
};

/**
 * @brief The product @f$A\,B@f$ by Eigen's tile kernel, with the bits of @c A*B.
 *
 * @param A        Left factor (@c B.rows() columns).
 * @param B        The packed right factor.
 * @param[out] out The product; untouched when the function returns false.
 * @return False when Eigen would form this product by another way (a single row, a very small product, more than
 *         one Eigen thread); the caller then multiplies by the matrix itself.
 */
bool packedProduct(const Eigen::MatrixXd& A, const PackedRightFactor& B, Eigen::MatrixXd& out);

}  // namespace GnssProcessor
