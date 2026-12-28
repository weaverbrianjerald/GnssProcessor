#pragma once
/**
 * @file CovarianceIdentity.hpp
 * @brief The covariance identity check (@c network.trace_covariance_identity): what enters an epoch
 *        as prior must carry the joint covariance the last epoch left, plus the stated noise.
 *
 * The filter hands an epoch's posterior to the next one in two parts: the border (the satellite clocks and biases) as
 * one dense block, and the station's carried states, those the run arms (wet delay, float ambiguities, receiver phase
 * and code biases, phase colour, position offset, receiver clock, slant ionosphere), as rows conditional on the border.
 * When the border moves by its process noise, each row is moved to the new border by itself, exactly:
 * every single row keeps its variance and its covariance with every border state.  The covariance
 * between two rows is not kept, although every row of every station contains the same error of
 * the old border.  Where the clocks are folded with a large noise that common error is large, each
 * station counts it as an error of its own, and the network averages one error down as if it were
 * many: information nobody measured.
 *
 * A comparison of single states therefore reads 1 whatever is lost, and so does the wet delay beside
 * the clock differences of its satellites.  This check compares one honest step instead.  For
 * every kept epoch it forms, beside the engine's own normals, the normals the epoch would have had if
 * the prior were exactly the last epoch's joint covariance plus the noise the fold applied, with the
 * same data, pins and holds, and prints for every station
 *
 *     ratio = the engine's variance of the wet delay / its variance after the honest step.
 *
 * 1 is honest; below 1 the step invented information; above 1 it lost some.
 *
 * The honest step.  With P the border covariance the last epoch left, Q the noise the fold applied
 * and F = (P + Q)^-1 over the carried columns, the part of the old border's error that the new
 * border does not know has covariance B = P - P F P.  The honest step gives the rows of all stations
 * one common copy of it: at most one extra border column per border state (a clock or a bias) that took noise or left,
 * with covariance B, which the engine's form replaces by an independent copy per row.  Everything else is
 * the engine's own.  Noise at or below 1e-8 m^2 and steps at or below 1e-10 m^2 are left out: an honest fold
 * reads 1 within about 3 % at 30 s epochs, less exactly after a gap.
 *
 * It sees a loss or a double count between two epochs in the rows of the stations' whitened carried blocks,
 * where it changes a wet delay's variance: loose clocks after a stop, after a change of a clock pivot or in the
 * epochs after a satellite's return, a row whose covariance was scaled, a row that lost its border coefficients.
 * For a station that returns after a gap the last epoch left nothing; there it reads only that the station's
 * covariance given the border has not shrunk.  It does not see a wrong value, a stated noise that is too
 * small, a loss stated as variance (whatever a row states beyond what it was left with counts as its own noise:
 * a row raised, or cut loose at a large variance, reads 1), a row with no counterpart at the last epoch (an arc
 * back after a missed epoch, taken as it entered), a carried prior folded beside the block (a scalar coupling
 * row or a diagonal prior stays in both systems and reads 1; the run-end table of contributions counts those), a
 * state that has no row any more (counted at the run's end), or a statement folded again at every epoch as if it
 * were data (the integer holds, the code-bias datum rows).  The epoch of a pivot change is counted and not
 * compared, because its border prior is re-expressed after the rows are built.  It reads one step: a small gain
 * at every epoch reads as a ratio just below 1 and adds up over the epochs.
 *
 * Measure only: the seam writes its trace, events, counters and memory, nothing the solve or the wire
 * reads.
 */

#include "common/ParamRef.hpp"                 // ParamRef: the identity of a carried state
#include "network/carry/CouplingExact.hpp"   // CouplingExactEpoch, CarryKey

#include <Eigen/Dense>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;          // network/driver/Run.hpp
struct NetworkEpoch;        // network/driver/Epoch.hpp
struct NetworkRunEndView;   // network/runend/RunEnd.hpp

// ---- The arithmetic, free of the run ----

/// One station's part of the comparison: its normals as solved, its carried rows as they entered,
/// and the same rows as an honest step states them.
struct CovarianceStepStation {
    Eigen::MatrixXd n_rr;   ///< Local normals of the accepted solve, every row and prior included (n_local x n_local).
    Eigen::MatrixXd n_sr;   ///< Their border-to-local block (n_shared x n_local).
    std::vector<Eigen::Index> cols;   ///< The local column of each carried row (n rows; empty: no row).
    Eigen::MatrixXd sigma_in;       ///< The rows' covariance given the border, as folded (n x n).
    Eigen::MatrixXd m_in;           ///< Their coefficients on the border, as folded (n_shared x n).
    Eigen::MatrixXd sigma_honest;   ///< The rows' covariance given the border and the common step (n x n).
    Eigen::MatrixXd m_honest;       ///< Their coefficients on the border, honest (n_shared x n).
    Eigen::MatrixXd load;           ///< Their loading on the common step's unit-variance columns (n x n_common).
    Eigen::Index target{-1};        ///< The local column whose variance is compared; -1 for none.
};

/// The share of one carried row in the difference between the honest variance and the engine's.
struct CovarianceStepShare {
    int    station{-1};   ///< Index into the stations handed in.
    int    row{-1};       ///< Row of that station's carried block.
    double share{0.0};    ///< Its part of (honest - engine) / honest; the parts of all rows sum to 1 - ratio.
};

/// The outcome of @ref covarianceStepCompare.
struct CovarianceStepResult {
    bool ok{false};                    ///< Both border normals factored.
    std::vector<double> var_engine;    ///< Per station: the target's variance as the engine states it (NaN without a target).
    std::vector<double> var_honest;    ///< Per station: the same after the honest step.
    std::vector<char>   as_entered;    ///< Per station: 1 when its honest rows did not factor and the rows were taken as they entered.
    Eigen::VectorXd border_engine;     ///< Per border column: the engine's variance (0 when pinned).
    Eigen::VectorXd border_honest;     ///< Per border column: the variance after the honest step (0 when pinned).
    /// The stations below the naming bar, lowest ratio first: the station and the share of every
    /// carried row that was exchanged.
    std::vector<std::pair<int, std::vector<CovarianceStepShare>>> named;
};

/**
 * @brief Compare the engine's step with the honest one on the same data.
 *
 * The honest normals are the engine's with each station's carried rows replaced: the block
 * @c sigma_in with coefficients @c m_in taken out, @c sigma_honest with @c m_honest and the loading on
 * @p n_common common unit-variance columns put in.  The common columns join the border with an
 * identity prior.  Pinned border columns are removed from both.
 *
 * @param reduced      The reduced border normals of the accepted solve, border priors included, pins
 *                     not applied (n_shared x n_shared).
 * @param pinned       The border columns the solve pinned.
 * @param n_common     The number of common columns (0: no border noise).
 * @param stations     The stations of the solve.  A station with no carried row is left as it is.
 * @param name_below   A station whose ratio is below this bar is named.
 * @param max_named    The largest number of stations named (0: none).
 * @return The variances, and the rows behind the lowest ratios.  @c ok false when a border does not
 *         factor.
 */
CovarianceStepResult covarianceStepCompare(const Eigen::MatrixXd& reduced,
                                           const std::vector<Eigen::Index>& pinned,
                                           Eigen::Index n_common,
                                           const std::vector<CovarianceStepStation>& stations,
                                           double name_below = 0.0, std::size_t max_named = 0);

/// The part of the old border's error that the new border does not know, as unit-variance columns.
struct CovarianceCommonStep {
    bool ok{false};                ///< The epoch's exact update was formed and factored.
    Eigen::MatrixXd g;             ///< Factor of B over the old border's rows: B = g g' (n_old x n_common).
    int n_loose_clocks{0};         ///< Carried clocks whose noise this epoch is above the loose bar.
    std::vector<int> departed;     ///< Rows of P the fold does not carry (departed, re-referenced, skipped).
    Eigen::MatrixXd p_sd;          ///< P between the carried and the departed columns (nS x n_departed).
    Eigen::MatrixXd p_dd;          ///< P over the departed columns.
};

/**
 * @brief Factor B = P - P (P + Q)^-1 P of an epoch's border step.
 *
 * B is formed as Q - Q F Q over the carried columns, Q F P over a carried and a departed one, and
 * P - P F P over the departed ones, which keeps its small entries exact.  Carried columns whose
 * noise is at or below @p min_noise_m2 are left out, which moves an honest ratio by up to 3 % at 30 s epochs.
 * @param xe            The epoch of the exact coupling update (P, Q, F and the index maps).
 * @param min_noise_m2  The smallest noise that enters (m^2).
 * @param loose_m2      The noise above which a clock counts as loose (m^2).
 * @return The factor; @c ok false when @p xe is not.
 */
CovarianceCommonStep covarianceCommonStep(const CouplingExactEpoch& xe, double min_noise_m2,
                                          double loose_m2);

/// A station's rows moved to the new border, with their loading on the common step.
struct CovarianceMovedRows {
    Eigen::MatrixXd m_new;     ///< Coefficients on the carried columns (nS x n).
    Eigen::MatrixXd load;      ///< Loading on the common step (n x n_common).
    Eigen::VectorXd var_add;   ///< The variance the step adds to each row, over every border column (m^2).
};

/**
 * @brief Move conditional rows from the old border to the new one.
 * @param xe      The epoch of the exact coupling update.
 * @param common  Its common step.
 * @param m_left  The rows' coefficients on the old border, in the order of the rows of P (n_old x n).
 * @return The moved rows.
 */
CovarianceMovedRows covarianceMoveRows(const CouplingExactEpoch& xe, const CovarianceCommonStep& common,
                                       const Eigen::MatrixXd& m_left);

// ---- What the last kept epoch left ----

/// The carried states of one station after an epoch's solve.
struct CovarianceIdentityStationLeft {
    double stamp_s{0.0};           ///< The epoch that left them (continuous GPS s).
    std::vector<ParamRef> state;   ///< The identity of each carried column.
    Eigen::MatrixXd c;             ///< Their covariance given the border (n x n, m^2).
    Eigen::MatrixXd m;             ///< Their coefficients on that epoch's border (n_shared x n).
};

/// The last kept epoch: every station's carried states and the identity of the border columns.
struct CovarianceIdentityMemory {
    double stamp_s{0.0};            ///< Its time (continuous GPS s).
    std::vector<CarryKey> shared;   ///< Per border column: its identity (empty identity: none).
    /// Per roster station: what it left when it was last in the solve (null before that).
    std::vector<std::shared_ptr<const CovarianceIdentityStationLeft>> sta;
};

// ---- The seam and its run-end report ----

/**
 * @brief Observer: the covariance identity (network.trace_covariance_identity).
 *
 * A row of kNetworkEpochObservers in the AfterClockQc slot: the epoch's last solve stands, the
 * assembled rows are the ones it took, and the exact coupling epoch still holds the border the last
 * epoch left.  Forms the honest step from its memory of the last kept epoch, writes one trace
 * row per station with a wet-delay column, an event for the lowest ratios below the bar, and its
 * counters, then replaces its memory with what this epoch's solve leaves.  An epoch whose stations
 * were rebuilt inside the solve, or whose border stash belongs to another epoch than the memory, is
 * counted and not compared.  Returns at once unless the key is armed (it needs the station block and the
 * exact update, which the loader asks for).
 *
 * @param run The run (written: the check's counters and memory, its trace and event streams).
 * @param ep  The epoch, read only.
 */
void networkCovarianceIdentity(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report: the covariance identity.
 *
 * The epochs compared and why others were not, the station-epochs by ratio, the lowest ratio
 * with its station and time (over all epochs and over the epochs with every clock held), the rows, and the check's
 * agreement with the estimator's own variances.
 *
 * Gate: returns 0 at once unless `ctx.knobs.trace_cov_identity`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkCovarianceIdentityRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
