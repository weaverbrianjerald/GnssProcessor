#pragma once
/**
 * @file PendingCouplingRows.hpp
 * @brief The rows a coupling-row builder holds before it appends them, scalar rows and block rows in one list, for
 *        the cases that look at single rows (network/carry/Coupling.hpp).
 */

#include "network/carry/Coupling.hpp"
#include "network/driver/RunTypes.hpp"

#include <Eigen/Core>

#include <cstddef>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// @brief One pending row, as (column, coefficient) pairs of what is not zero.
struct PendingRow {
    Eigen::Index local_col{0};                             ///< The carried local column (a block row's primary column).
    std::vector<std::pair<Eigen::Index, double>> local;    ///< A block row's local coefficients; empty on a scalar row.
    std::vector<std::pair<Eigen::Index, double>> shared;   ///< The shared coefficients.
    double y{0.0};                                         ///< The right-hand side.
    double w{0.0};                                         ///< The weight.
    RowTag tag{};                                          ///< The tag.
};

/**
 * @brief The builder's pending rows in the order in which they will be appended.
 * @param cb The builder.
 * @return The rows.  A block row lists the local coefficients of the block columns up to its own.
 */
inline std::vector<PendingRow> pendingRows(const CouplingRowBuilder& cb) {
    std::vector<PendingRow> out;
    for (const PendCplRow& r : cb.crows) out.push_back({r.local_col, {}, r.shared, r.y, r.w, r.tag});
    std::vector<PendingRow> block;
    for (Eigen::Index k = 0; k < cb.block.Hr.rows(); ++k) {
        const std::vector<CplRowRaw>& rows = cb.R.pl_blk.rows;
        PendingRow r;
        r.local_col = rows[static_cast<std::size_t>(k)].local_col;
        r.tag = rows[static_cast<std::size_t>(k)].tag;
        for (Eigen::Index j = 0; j <= k; ++j) {
            const Eigen::Index c = rows[static_cast<std::size_t>(j)].local_col;
            r.local.emplace_back(c, cb.block.Hr(k, c));
        }
        for (Eigen::Index s = 0; s < cb.block.Hs.cols(); ++s)
            if (cb.block.Hs(k, s) != 0.0) r.shared.emplace_back(s, cb.block.Hs(k, s));
        r.y = cb.block.z(k);
        r.w = 1.0;
        block.push_back(std::move(r));
    }
    if (!block.empty()) out.insert(out.begin() + cb.R.pl_blk.row0, block.begin(), block.end());
    return out;
}

}  // namespace GnssProcessor
