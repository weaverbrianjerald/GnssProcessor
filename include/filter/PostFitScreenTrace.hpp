#pragma once

/**
 * @file PostFitScreenTrace.hpp
 * @brief The post-fit screen's events as trace rows, and the re-admission edge of its code exclusions.
 *
 * The filter's post-fit screen (KalmanFilter::validatePostFitResiduals) peels the row with the largest
 * |standardized residual| above filter.postfit_residual_threshold: a code row is excluded for the epoch, a phase row
 * is reset, floored or left out, and the update is solved again.  Its phase events already reach the default log
 * (PostFitEventLog); its code exclusions do not, and nothing records the statistic each action answered.  Under
 * filter.trace_postfit_screen the filter collects one PostFitScreenRow per action, and the real-time engine closes
 * each epoch through a PostFitScreenLedger, which adds the second edge of every code exclusion: the first later
 * epoch whose committed update carries the row again (code_readmitted), with the length of the run of epochs it was
 * out.  The consumer replay writes the rows to logs/closed_loop_postfit_screen.csv.  Nothing here feeds the solution.
 *
 * Plain value types: the filter writes rows, the ledger counts and pairs them, a formatter prints them.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/// What the post-fit screen did to a row.
enum class PostFitScreenAction : std::uint8_t {
    CodeExcluded,    ///< A code row left out of the epoch's update (re-tested at the next epoch).
    CodeReadmitted,  ///< A code row excluded at an earlier epoch, carried again by a committed update.
    PhaseReset,      ///< A phase row whose ambiguity was reset (or whose pivot was handed over).
    PhaseExcluded,   ///< A phase row left out without a reset (sub-cycle floor, held left out, pivot group).
    HuberInflated,   ///< A row whose variance the Huber step raised before the next pass.
    CompleteReset,   ///< The complete-reset backstop: the filter covariance reset (one row, no satellite).
};

/// Number of @ref PostFitScreenAction values.
inline constexpr std::size_t kPostFitScreenActionCount = 6;

/**
 * @brief The action's name as the trace writes it.
 * @param action The action.
 * @return code_excluded, code_readmitted, phase_reset, phase_excluded, huber_inflated or complete_reset.
 */
const char* postFitScreenActionName(PostFitScreenAction action);

/// One event of the post-fit screen.
struct PostFitScreenRow {
    std::string sat;            ///< Satellite (the primary satellite of a between-satellite row); "*" for a complete reset.
    std::string sig;            ///< Signal (e.g. "C2W", "L1C"); empty for a complete reset.
    PostFitScreenAction action{ PostFitScreenAction::CodeExcluded };  ///< What was done.
    std::string rule;           ///< The rule that acted (the PostFitEventLog rule name, "worst-row", "huber", ...).
    double sres{ 0.0 };         ///< The row's standardized residual when it acted (NaN when not known).
    double residual_m{ 0.0 };   ///< Its post-fit residual [m] (NaN when not known).
    double sigma_m{ 0.0 };      ///< Its post-fit sigma sqrt((R - H P+ H^T)_ii) [m] (NaN when not known).
    bool held{ false };         ///< The satellite was in the ambiguity resolver's held set (set by the engine).
    int streak{ 0 };            ///< Code rows: consecutive epochs excluded including this one; re-admission: the run's length.
};

/// A code row of the epoch's committed update, as the ledger's re-admission test reads it.
struct PostFitCommittedRow {
    std::string sat;            ///< Primary satellite.
    std::string sig;            ///< Signal.
    double sres{ 0.0 };         ///< Final standardized residual.
    double residual_m{ 0.0 };   ///< Final post-fit residual [m].
    double sigma_m{ 0.0 };      ///< Final post-fit sigma [m].
};

/// The trace file's header line (with its newline).
inline constexpr const char* kPostFitScreenTraceHeader =
    "week,tow,sat,sig,action,rule,sres,residual_m,sigma_m,held,streak\n";

/**
 * @brief One trace line (with its newline), stamped like closed_loop_trace.csv.
 * @param week GPS week.
 * @param tow  Time of week [s].
 * @param row  The event.
 * @return The CSV line; NaN numbers are written empty.
 */
std::string formatPostFitScreenRow(int week, double tow, const PostFitScreenRow& row);

/// Counts and pairs the screen's events across epochs: the second edge of every code exclusion.
struct PostFitScreenLedger {
    /// Code rows out and not yet back: "<sat>_<sig>" -> consecutive epochs excluded so far.
    std::map<std::string, int> pending;
    /// Rows written, by action.
    std::array<long long, kPostFitScreenActionCount> counts{};
    /// Phase resets of held satellites (one per satellite and epoch): hold releases by the post-fit screen.
    long long held_releases{ 0 };
    /// Epochs with at least one row.
    long long epochs_with_rows{ 0 };

    /**
     * @brief Closes one epoch: the filter's rows of the epoch plus the re-admissions it completes.
     *
     * Every CodeExcluded row gets its streak (consecutive epochs out, this one included).  Every code row pending
     * from an earlier epoch that the epoch did not exclude again and whose (satellite, signal) the committed
     * update carries yields one CodeReadmitted row with the final statistic and the run's length; a pending row
     * the update does not carry stays pending (absent is not back).  Counts every row by action.
     *
     * @param filter_rows The filter's rows of the epoch, in order.
     * @param committed   The committed update's code rows.
     * @return The epoch's rows: the filter's, then the re-admissions.
     */
    std::vector<PostFitScreenRow> closeEpoch(std::vector<PostFitScreenRow> filter_rows,
                                             const std::vector<PostFitCommittedRow>& committed);

    /**
     * @brief The run-end line: rows by action, code rows still out, hold releases by the screen.
     * @return One line for the default log.
     */
    std::string runEndLine() const;
};

} // namespace GnssProcessor
