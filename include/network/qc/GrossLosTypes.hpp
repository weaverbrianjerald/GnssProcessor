#pragma once
/**
 * @file GrossLosTypes.hpp
 * @brief The gross line-of-sight screen's value types: one code row as the decision rule sees it, the
 *        per-epoch verdict on one line of sight, and the hand-off of a line of sight whose code rows the
 *        within-epoch tier left out of the declaring epoch's solve.
 *
 * Plain values with no dependency beyond the standard library, so the epoch's event groups
 * (network/driver/Epoch.hpp) can carry a verdict without the screen's header.  The rules that make and
 * read them are in network/qc/GrossLos.hpp.
 */

#include <string>

namespace GnssProcessor {

/**
 * @brief One code row of a line of sight, as the pure decision rule sees it.
 */
struct GrossLosSample {
    std::string signal;      ///< The row's observation code, from its contribution tag; empty when the tag names no signal.
    double      r{0.0};      ///< @f$|v|\sqrt{w}@f$: the residual in units of the row's own σ.
    double      v_m{0.0};    ///< The signed residual, metres; its size feeds v_abs_max, which the cold bound tests.
};

/**
 * @brief The per-epoch verdict on one line of sight.  @see networkGrossLosAssess
 */
struct GrossLosVerdict {
    bool        over{false};     ///< The epoch's evidence clears the declaration bar.
    bool        under_clear{false}; ///< Every code row sits under the clear bar (the release evidence).
    int         n_rows{0};       ///< Code rows examined.
    int         n_over{0};       ///< Code rows above @c k.
    double      r_max{0.0};      ///< Largest standardized residual on the LOS.
    double      v_abs_max{0.0};  ///< Largest |v| (metres) on the LOS.
    std::string signals;         ///< ';'-joined distinct non-empty signal labels of the rows over @c k (event detail).
    /// The bar this verdict was taken at: @c min_rows under the fixed rule,
    /// @c min(min_rows, n_rows) under the available one.  Written to the
    /// event detail so a declaration states the bar it cleared rather than the
    /// configured constant.
    int         min_rows_eff{0};
    /// The evidence clears the available bar and the LOS has fewer code rows than the
    /// configured @c min_rows: the population the fixed rule cannot reach.
    /// Computed under either rule, so an arm with the fixed rule still reports it.
    bool        short_over{false};
    /// Distinct frequency bands among the code rows' signal labels (the digit of "C1C", "C5Q", "C2W").  A row
    /// whose label names no band adds none.
    int         n_bands{0};
    /// The epoch can test the line of sight's code: rows on at least two bands, and a largest |v| over
    /// @ref kGrossLosTestableMinAbsV_m.  Under the free slant ionosphere the code of one band can have no
    /// redundancy: on a cold line of sight the ionosphere takes the whole residual, which is then exactly 0.
    /// (On a warm one the carried phase pins the ionosphere and one band is tested; a clear reading cannot
    /// tell the two apart, a reading over the bar can.)  Read only under @c network.gross_los_tested_edges,
    /// and there only for a reading under the release bar: a clear reading counts toward a release only when
    /// it is a test, and a reading not under the bar resets the release on any band.
    bool        testable{false};
};

/// Below this largest |v| (metres) a line of sight's code is read as untested: the residual of a row with no
/// redundancy is 0 to rounding, and no real code residual is under a millimetre.
inline constexpr double kGrossLosTestableMinAbsV_m = 1.0e-3;

/**
 * @brief A line of sight whose code rows the within-epoch tier left out of the epoch it is declared in
 *        (@c network.gross_los_tested_edges): the screen declares it at this epoch on this verdict, the
 *        residuals of the solve that still held the rows.
 */
struct GrossLosLeftOut {
    int             station{-1};   ///< The station's roster index.
    std::string     sat;           ///< The satellite, e.g. "E33".
    bool            cold{false};   ///< Declared on the cold-start bound (else on the σ bar).
    GrossLosVerdict verdict;       ///< The verdict on the solve that held the rows.
};

}  // namespace GnssProcessor
