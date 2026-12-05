#pragma once

/**
 * @file CovarianceAudit.hpp
 * @brief Measure-only audit of the filter covariance after each writer (processing.cov_audit).
 *
 * A diagnostic for a covariance that stops being positive definite.  After each step of the real-time epoch that
 * may write the covariance (the predict, each datum-break reaction, each pass of the measurement update, each
 * pseudo-observation, the integer search, the level check), the audit records the step's name with the smallest
 * variance, the largest asymmetry |P - P'|, and the smallest and largest eigenvalue of the whole matrix.  For a
 * measurement update and a pseudo-observation it also records the number of rows, the smallest and largest diagonal
 * of R, and the smallest eigenvalue and the condition number of the innovation covariance S = H P H' + R.
 *
 * Inside a configured window of epoch times it also writes the matrices to text files at full precision: P after
 * every step, and for an update P before, H, R, the innovation and P after, with the state labels.  An offline
 * script then recomputes the update from (P before, H, R) and compares it with P after: agreement means the loss
 * is conditioning, disagreement means a writer does something else.
 *
 * With the audit on, each ambiguity the measurement model seeds (a new state or a re-seed after a reset) also gets one
 * line in logs/amb_birth.csv (AmbiguityBirthTrace): the seed as installed, its absolute value and the pivot's seed it
 * was differenced against, and its prior sigma.  The arc's later values and its rows' innovations are in the closed-loop
 * satellite trace, so an offline reader can measure the seed's error against the arc's settled value.
 *
 * Off (the default), nothing is computed or written and the output is byte-identical.  On, the audit reads the
 * covariance and writes only its own files and its run-end line; it never changes the state.
 */

#include <Eigen/Dense>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Health figures of one covariance matrix.
 */
struct CovStats {
    int    n         = 0;     ///< Matrix dimension.
    double min_var   = 0.0;   ///< Smallest diagonal entry.
    int    min_var_i = -1;    ///< Its index (-1 for an empty matrix).
    int    n_nonpos  = 0;     ///< Diagonal entries that are zero, negative or not a number.
    double max_asym  = 0.0;   ///< Largest |P(i,j) - P(j,i)|.
    double min_eig   = 0.0;   ///< Smallest eigenvalue of the symmetric part (P + P') / 2.
    double max_eig   = 0.0;   ///< Largest eigenvalue of the symmetric part.
    /// Smallest eigenvalue of the scaled matrix D^-1/2 P D^-1/2 (D = diag(P)) over the states with a positive
    /// variance; 1 for a diagonal matrix, 0 at the edge of positive semidefiniteness, negative for a matrix that is not a
    /// covariance.  Free of the units and of the largest entries, so it tells a loss from round-off where the raw
    /// eigenvalue cannot.
    double min_eig_scaled = 1.0;
};

/**
 * @brief Health figures of one measurement update's noise and innovation covariance.
 */
struct UpdateStats {
    int    rows      = 0;     ///< Number of rows of the update.
    double r_min     = 0.0;   ///< Smallest diagonal of R.
    double r_max     = 0.0;   ///< Largest diagonal of R.
    double r_min_eig = 0.0;   ///< Smallest eigenvalue of the symmetric part of R.
    double s_min_eig = 0.0;   ///< Smallest eigenvalue of S = H P H' + R (symmetric part).
    double s_cond    = 0.0;   ///< Condition number of S: largest over smallest absolute eigenvalue.
};

/**
 * @brief Computes the health figures of a covariance matrix.
 * @param P Square matrix (an empty matrix gives n = 0 and zeros).
 * @return The figures; eigenvalues from a self-adjoint solver on (P + P') / 2, the scaled one on the states with a
 *         positive variance.
 */
CovStats covStats(const Eigen::MatrixXd& P);

/**
 * @brief Computes the health figures of one update.
 * @param P_before Covariance the update read.
 * @param H        Design matrix (rows by states).
 * @param R        Measurement noise (rows by rows).
 * @return The figures; S is formed here as H P_before H' + R.
 */
UpdateStats updateStats(const Eigen::MatrixXd& P_before, const Eigen::MatrixXd& H, const Eigen::MatrixXd& R);

/**
 * @brief A trace file name unique within the process: @p stem.csv for the first caller, then @p stem_2.csv, ...
 *
 * Two filters of one process (a network run with a built-in user, two consumers) each get their own file instead of
 * truncating each other's.
 * @param log_dir Folder of the file.
 * @param stem    File name without the extension.
 * @return The full path.
 */
std::string uniqueTracePath(const std::string& log_dir, const std::string& stem);

/**
 * @class AmbiguityBirthTrace
 * @brief One line per ambiguity seed (new state or re-seed after a reset), written with processing.cov_audit on.
 */
class AmbiguityBirthTrace {
public:
    /**
     * @brief Arms the trace.
     * @param enable  processing.cov_audit; false leaves record() a no-op.
     * @param log_dir Folder of amb_birth.csv.
     */
    void configure(bool enable, const std::string& log_dir);

    /// @brief True when the trace writes.
    bool armed() const { return enable_; }

    /**
     * @brief Records one seed.
     * @param tow_s         GPS seconds of week of the epoch.
     * @param key           Ambiguity state key.
     * @param kind          "new" (state added) or "reseed" (a reset state seeded again).
     * @param seed_m        Value installed (single difference under BSSD), metres.
     * @param abs_seed_m    The arc's own seed before differencing, metres.
     * @param pivot_seed_m  The pivot's seed it was differenced against (NaN when not differenced; 0 for the pivot).
     * @param prior_sigma_m Square root of the state's variance at installation, metres.
     */
    void record(double tow_s, const std::string& key, const char* kind, double seed_m, double abs_seed_m,
                double pivot_seed_m, double prior_sigma_m);

private:
    bool          enable_ = false;
    std::ofstream file_;
};

/**
 * @class CovarianceAudit
 * @brief The audit's state: the epoch it is in, its trace file, its dump window and its run-end counters.
 */
class CovarianceAudit {
public:
    /**
     * @brief Arms the audit.
     * @param enable      processing.cov_audit; false leaves every other call a no-op.
     * @param dump_from_s Start of the dump window, GPS seconds of week (processing.cov_audit_dump_from_s); a
     *                    negative value writes no matrices.
     * @param dump_to_s   End of the dump window, inclusive (processing.cov_audit_dump_to_s).
     * @param log_dir     Folder of the trace (cov_audit.csv) and of the dump folder (cov_audit_dump/).
     */
    void configure(bool enable, double dump_from_s, double dump_to_s, const std::string& log_dir);

    /// @brief True when processing.cov_audit is on.
    bool armed() const { return enable_; }

    /**
     * @brief Starts an epoch: the steps that follow are recorded under this time and epoch count.
     * @param tow_s GPS seconds of week of the epoch.
     */
    void beginEpoch(double tow_s);

    /**
     * @brief Records the covariance after a step that may have written it.
     * @param writer Name of the step (for example "predict", "applyNetworkZwdPrior_").
     * @param P      The covariance after the step.
     * @param labels State labels by index (written once per dumped epoch; may be empty).
     */
    void check(const std::string& writer, const Eigen::MatrixXd& P, const std::vector<std::string>& labels);

    /**
     * @brief Records an update: the covariance after it, and the update's own noise and innovation figures.
     * @param writer     Name of the update (for example "kf_update", "pseudo_obs").
     * @param P_before   Covariance the update read.
     * @param H          Design matrix.
     * @param R          Measurement noise.
     * @param innovation Innovation vector.
     * @param P_after    Covariance the update wrote.
     * @param labels     State labels by index (may be empty).
     */
    void checkUpdate(const std::string& writer, const Eigen::MatrixXd& P_before, const Eigen::MatrixXd& H,
                     const Eigen::MatrixXd& R, const Eigen::VectorXd& innovation, const Eigen::MatrixXd& P_after,
                     const std::vector<std::string>& labels);

    /**
     * @brief The run-end line: steps checked, the first step and epoch with a non-positive variance, with a
     *        negative eigenvalue and with a negative scaled eigenvalue (with the smallest of each seen), matrices
     *        dumped.
     * @return One line; empty when unarmed.
     */
    std::string runEndLine() const;

private:
    bool inWindow() const;
    void writeRow(const std::string& writer, const CovStats& c, const UpdateStats* u);
    void dumpMatrix(const std::string& stem, const Eigen::MatrixXd& M);
    void dumpLabels(const std::vector<std::string>& labels);
    void noteHealth(const std::string& writer, const CovStats& c);

    bool        enable_      = false;
    double      dump_from_s_ = -1.0;
    double      dump_to_s_   = -1.0;
    std::string log_dir_;
    std::string dump_dir_;
    std::ofstream trace_;

    double   tow_s_       = 0.0;
    int      epoch_       = 0;
    int      step_        = 0;
    bool     labels_done_ = false;

    std::uint64_t steps_checked_ = 0;
    std::uint64_t matrices_dumped_ = 0;
    std::uint64_t nonpos_steps_ = 0;
    std::uint64_t negeig_steps_ = 0;
    std::string   first_nonpos_;       ///< "writer@epoch" of the first step with a non-positive variance.
    std::string   first_negeig_;       ///< "writer@epoch" of the first step with a negative eigenvalue.
    std::uint64_t negscaled_steps_ = 0;
    std::string   first_negscaled_;    ///< "writer@epoch" of the first step with a negative scaled eigenvalue.
    double        min_scaled_seen_ = 1.0;
    double        min_eig_seen_ = 0.0;
    bool          any_seen_     = false;
};

}  // namespace GnssProcessor
