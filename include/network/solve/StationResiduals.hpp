#pragma once
/**
 * @file StationResiduals.hpp
 * @brief Every station's post-fit residuals on one shared solution, formed once and read by the
 *        checks of the within-epoch tier.
 *
 * Three checks of stage 13 read @f$v = y - A_s x_s - A_r x_r@f$ of every station on the same solve:
 * the sigma0 assessment (network/qc/RaimWithinEpoch), the gross line-of-sight screen's declaring
 * epoch (@ref GnssProcessor::networkGrossLosDeclaringNow "networkGrossLosDeclaringNow") and RAIM's
 * station prominence (@ref GnssProcessor::networkRaimStationProminence "networkRaimStationProminence").
 * @ref GnssProcessor::networkFormStationResiduals "networkFormStationResiduals" forms the residuals
 * station by station, each in a task of its own and into the station's own slot; each check then walks
 * the stations in order, on one thread, and reads the slots.
 *
 * **Life of the value.**  The tier's working state owns the one object.  The replay, the only function
 * of the tier that writes the estimator, the station-slot map or a new shared solution, drops it in its
 * first statement, and the next check forms it again on the solve that stands then.  Reading a dropped
 * object is an error and throws.  The drop is the rule; behind it stands a second line of defence: the
 * object keeps the solution it was formed on, and
 * @ref GnssProcessor::networkStationResidualsOn "networkStationResidualsOn", through which the tier asks for
 * the residuals, forms them anew and counts it when the solution asked for has other bytes.
 */

#include <Eigen/Core>

#include <cstddef>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
class NetworkNormalEquations;

/// Every station's post-fit residuals on one shared solution.
struct StationResiduals {
    /// What the forming found at a station.
    enum class At : unsigned char {
        Absent = 0,   ///< Not in the solve, or its block is not of the solution's size: nothing was computed.
        NoSolution,   ///< Its local solution threw or has the wrong size: every check skips the station.
        Formed        ///< The residuals stand.
    };
    /// One station's slot, written by that station's task alone.
    struct Slot {
        At              at{At::Absent};   ///< What the forming found.
        Eigen::VectorXd v;                ///< y - A_s x_s - A_r x_r, one entry per row; empty unless @c Formed.
    };
    std::vector<Slot> slots;         ///< Per station, in station order.
    bool              held{false};   ///< The slots belong to the solve that stands.
    Eigen::VectorXd   x_s;           ///< The shared solution the slots were formed on.

    /// The solve has changed or is about to: the slots are not read again before the next forming.
    void drop() { held = false; }

    /**
     * @brief One station's residuals, as a check reads them.
     *
     * Counts one covariance-consumer call (with no time of its own) for a station whose solution was
     * asked for, as the check's own reconstruction did, so the run-end count of these calls stays.
     * @param i      The station index.
     * @param kernel The solve's kernel: its timers take the call when they are on.
     * @return The residuals, or null when the check has to skip the station.
     * @throws std::logic_error when nothing is held: the caller read past a re-solve.
     */
    const Eigen::VectorXd* read(std::size_t i, const NetworkNormalEquations& kernel) const;
};

/**
 * @brief Form every station's residuals on the shared solution @p x_s.
 *
 * In parallel over the stations with the run's station threads (@c setup.n_threads, when
 * @c setup.parallel_on), in station order on one thread otherwise: no value crosses stations, so the
 * residuals are the same bytes either way.  A local solution that throws marks its station
 * @c NoSolution; any other exception of a station is kept and rethrown in station order.
 *
 * @param run          The run (read: the estimator, the station table, the thread count).
 * @param ep           The epoch (read: assembly.asm_res).
 * @param est_index_of Station to slot of the current solve (< 0 = absent).
 * @param x_s          The current shared solution.
 * @param out          [out] The residuals, held on return; dropped when this throws.
 */
void networkFormStationResiduals(const NetworkRun& run, const NetworkEpoch& ep,
                                 const std::vector<int>& est_index_of, const Eigen::VectorXd& x_s,
                                 StationResiduals& out);

/**
 * @brief The residuals on the shared solution @p x_s: the held ones, formed first when none are held.
 *
 * Residuals held for a solution whose bytes are not those of @p x_s are formed anew and counted.  The
 * comparison sees the solution alone: a change of the estimator or of the station-slot map that leaves
 * the solution's bytes as they were is not seen, so whoever makes one drops the residuals.
 *
 * @param run          The run (read).
 * @param ep           The epoch (read: assembly.asm_res).
 * @param est_index_of Station to slot of the current solve (< 0 = absent).
 * @param x_s          The current shared solution.
 * @param resid        [in/out] The held residuals.
 * @param stale        [in/out] Raised by one when the residuals held were of another solution.
 * @return @p resid, held.
 */
const StationResiduals& networkStationResidualsOn(const NetworkRun& run, const NetworkEpoch& ep,
                                                  const std::vector<int>& est_index_of,
                                                  const Eigen::VectorXd& x_s, StationResiduals& resid,
                                                  long long& stale);

}  // namespace GnssProcessor
