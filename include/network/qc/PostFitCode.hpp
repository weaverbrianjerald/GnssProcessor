#pragma once
/**
 * @file PostFitCode.hpp
 * @brief The post-fit code test of the within-epoch tier (network.raim_postfit_code):
 *        a line of sight whose code rows stand out of the same epoch's code rows has its code rows left out of the
 *        epoch's re-solve, so a gross code error never moves the product.  Leaving the rows out sets no mark, and the
 *        gross line-of-sight screen's later declaration of that line of sight owes none either.
 *
 * ## What it answers
 * A re-entering or band-losing line of sight can bring code rows tens of metres off into the solve at full weight:
 * the gross line-of-sight screen runs after the solve and needs two epochs to declare, so the product moves one epoch
 * with no mark and the mark lands on an epoch that does not move (CUSV00THA G06 on 2026 days 145 to 147).
 *
 * ## The test (network/qc/CrossSectionTest.hpp)
 * Detection: per code signal, each row's v = |r - median| / MAD over every row of that signal in the same elevation
 * band at the epoch (every band together below kPostFitCodeBandMin rows); rows the screen already deweights (weight
 * under kPostFitCodeScreenedW of the band's median weight) are left out.  A line of sight's statistic is the larger of
 * its rows' v, rescaled so that the epoch's median is 1.  The critical value is Student's t at kPostFitCodeAlpha with
 * the degrees of freedom on the pooled recent epochs, fitted on the 99.9 % point (code tails are heavy beyond the 99 %
 * point).  Identification: the worst line of sight beyond it.  Adaptation: its code rows left out (its phase stays),
 * the epoch re-solved; detection and identification repeat.  Leaving out a code row prevents a product step, so it
 * marks nothing; the screen's later declaration of a line of sight left out at that epoch or the one before marks
 * nothing either (counted as a quiet onset).  Both edges are events: `code_out` when a line of sight's code rows
 * leave, `code_back` when a line of sight left out at the previous epoch is not left out at this one; the return is
 * re-validated by that epoch's test (its value under the critical value, one epoch).
 */

#include "network/qc/CrossSectionTest.hpp"   // CrossSectionPool

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The stated false-flag probability per line-of-sight epoch, split over its two code rows.
inline constexpr double kPostFitCodeAlpha = 0.5e-4;
/// The fit point of the degrees of freedom (the 99.9 % point; at least 2 / p pooled values).
inline constexpr double kPostFitCodeFitP2 = 1.0e-3;
/// Rows a (signal, elevation band) needs for its own centre and scale (else every band of the signal together).
inline constexpr std::size_t kPostFitCodeBandMin = 20;
/// A row the gross line-of-sight screen deweights: weight under this share of its band's median weight.
inline constexpr double kPostFitCodeScreenedW = 0.01;

/// One code row of the epoch's post-fit residuals.
struct PostFitCodeRow {
    int         sta{-1};        ///< Station (roster) index.
    std::string sat;            ///< Satellite.
    std::string signal;         ///< Code signal ("C1C").
    double      elev_deg{0.0};  ///< Elevation (deg).
    double      r_m{0.0};       ///< Post-fit residual (m).
    double      w{1.0};         ///< Its weight in the solve.
};

/// The line of sight the test identified.
struct PostFitCodePick {
    int         sta{-1};        ///< Station index.
    std::string sat;            ///< Satellite.
    double      v{0.0};         ///< Its statistic (median 1).
    double      r_m{0.0};       ///< The residual of its worst row (m).
    std::string signal;         ///< That row's signal.
};

/// One pass's cross-section of lines of sight.
struct PostFitCodeCross {
    std::vector<PostFitCodePick> los;   ///< Every tested line of sight.
    bool        formed{false};          ///< At least 8 lines of sight.
    bool        cold{false};            ///< Fewer than 100 pooled values: nu fixed at 3.
    double      nu{0.0};                ///< Degrees of freedom.
    double      crit{0.0};              ///< Critical value.
    long long   screened{0};            ///< Rows left out as already deweighted by the screen.
};

/// Run counters (the T2 run-end report prints them).
struct PostFitCodeCounters {
    long long tested{0};        ///< Line-of-sight epochs tested (the first pass of each epoch).
    long long screened{0};      ///< Rows left out as already deweighted (first passes).
    long long no_cross{0};      ///< Epochs without a usable cross-section.
    long long cold_epochs{0};   ///< Epochs on the cold tail.
    long long left_out{0};      ///< Lines of sight whose code rows were left out.
    long long rebuilds{0};      ///< Re-solves the test launched.
    long long budget_left{0};   ///< Epochs left with a line of sight beyond the critical value, the budget spent.
    double    max_v{0.0};       ///< Largest statistic left out.
    long long quiet_onsets{0};  ///< Screen declarations of lines of sight already left out (their onset unmarked).
    long long returned{0};      ///< Lines of sight left out at one epoch and not at the next, whatever its test read.
};

/// The test's run state.
struct PostFitCodeState {
    CrossSectionPool pool;          ///< The recent epochs' line-of-sight statistics (the tail estimate).
    /// (station, satellite) whose code rows were left out at the previous epoch: the gross line-of-sight screen's
    /// declaration of one of them owes no mark (its code had already left without a product step).
    std::set<std::pair<int, std::string>> prev_left;
    std::set<std::pair<int, std::string>> cur_left;   ///< ...at this epoch (prev_left of the next).
    PostFitCodeCounters counters;   ///< Run counters.
};

/**
 * @brief One pass's cross-section and test.
 * @param st         The state (its pool written: the first pass appends, a later pass replaces the epoch's values).
 * @param rows       This pass's code rows.
 * @param excluded   Lines of sight already left out this epoch (not tested, not referenced).
 * @param first_pass The epoch's first pass.
 * @return The cross-section.
 */
PostFitCodeCross postFitCodeCrossSection(PostFitCodeState& st, const std::vector<PostFitCodeRow>& rows,
                                         const std::set<std::pair<int, std::string>>& excluded, bool first_pass);

/**
 * @brief Identification: the worst line of sight beyond the critical value.
 * @param cs The pass's cross-section.
 * @return The line of sight, if any.
 */
std::optional<PostFitCodePick> postFitCodeSelect(const PostFitCodeCross& cs);

}  // namespace GnssProcessor
