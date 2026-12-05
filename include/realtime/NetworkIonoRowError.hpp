#pragma once

/**
 * @file NetworkIonoRowError.hpp
 * @brief The time-correlated error of the user's plane ionosphere rows (card IOS section 9, form 4): the model of a
 *        first-order Gauss-Markov error per satellite pass, with its correlation time estimated in the run.
 *
 * Why. Each satellite's plane prediction is right for one row (card IOS section 8.3) but its error at the user
 * persists for tens of minutes (autocorrelation 1.00 at 30 s, 0.87 at 5 min, 0.52 at 15 min, card IOS section 9.2).
 * Re-applied every epoch as if independent, the rows state 0.5 cm after 30 minutes against a true error near 4 cm.
 * Carried as a Gauss-Markov state, the same rows are calibrated over passes and keep 3.8 cm at 30 minutes.
 *
 * The model (all from the run, nothing from another day):
 *  1. The correction error e of a satellite s (its value against the plane reference r) is a state:
 *     e_k = phi_k e_(k-1) + w, phi_k = exp(-dt / tau), var w = sbar_k^2 (1 - phi_k^2), born at the first row's
 *     variance s_0^2. sbar_k is the RMS of the pass's row sigmas so far (the current one included): the error state's
 *     variance must not follow each epoch's sigma, whose noise (nu = 4 or 5) would let a filter separate the level
 *     from the error spuriously (card IOS section 9.3).
 *  2. A pass: consecutive row epochs of one satellite. It starts (an event, counted) at the satellite's first row and
 *     after a return (the satellite had no row at the constellation's previous row epoch); it ends (counted) when the
 *     satellite has no row. The states are kept in a frame: the frame satellite's error is zero by construction (the
 *     plane reference at the start, or after a restart). A change of the plane reference to r' keeps the frame when
 *     r' has an open pass: a row is a difference of two corrections of one frame, so the plane reference cancels, and
 *     each correction of the new frame is c'_s = c_s - c_r' in the old one when the site sets of (s, r'), (s, r) and
 *     (r', r) agree. Each satellite whose site set this epoch equals its own last one and r''s last one carries its
 *     pass (counted); any other ends and restarts (counted by cause, sites). The new reference keeps its own state,
 *     its running sigma frozen while it is the reference (its correction is zero). When r' has no open pass, every
 *     pass ends and restarts with r' as the frame (counted, by cause). Back to the frame satellite: every pass carries.
 *  3. The correlation time tau: at each epoch, the residuals of the sites against their planes (one series per site,
 *     satellite and reference, one estimator per constellation) with both points of a lag-L pair inside the
 *     preceding window [t - W, t]; rho = sum r_a r_b / sqrt(sum r_a^2 sum r_b^2); tau = -L / ln(rho), rho clipped to
 *     [kIonoTauRhoMin, kIonoTauRhoMax]; no estimate below kIonoTauMinPairs pairs. L = 10 min, W = 60 min.
 *  4. Until the constellation has a tau, a pass's rows after its first are not applied and its state is not
 *     propagated (it is then the level applied once, form 2). The estimate is primed at the run's start from the
 *     network file's own residuals over [start - W, start) (@c IonoRowErrorModel::prime); a file holding less than the
 *     window leaves the rule above, counted.
 *
 * Plain value types and one owner of the run state; no key, no call site (the engine wiring is a later step). The
 * offline reader is gates/iono_sigma/ios_forms.py; gates/iono_sigma/unit_case_gm.py gives the unit cases' values.
 */

#include <array>
#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The lag of the correlation-time estimate (seconds).
inline constexpr double kIonoTauLagSeconds = 600.0;
/// The window of the correlation-time estimate (seconds): both points of a pair inside [t - W, t].
inline constexpr double kIonoTauWindowSeconds = 3600.0;
/// Pairs the estimate needs.
inline constexpr std::size_t kIonoTauMinPairs = 200;
/// The lag correlation's clip (tau from 2.2 min to 10 h at L = 10 min).
inline constexpr double kIonoTauRhoMin = 0.01;
inline constexpr double kIonoTauRhoMax = 0.999;
/// Time matching tolerance of a lag pair and of consecutive epochs (seconds).
inline constexpr double kIonoTauTimeTolerance = 1e-3;

/// One site's residual against a satellite's plane at one epoch.
struct IonoSiteResidual {
    std::string site;       ///< The site (its first listed station).
    std::string sat;        ///< The satellite s.
    std::string reference;  ///< The plane reference r.
    double residual_m{ 0.0 };   ///< y_site - prediction at the site, metres.
};

/**
 * @class IonoCorrelationTime
 * @brief The causal correlation-time estimate of one constellation from its sites' plane residuals.
 */
class IonoCorrelationTime {
public:
    /**
     * @brief Add one epoch's residuals (call once per epoch, in time order, before reading @c tau for it).
     * @param t  Continuous GPS seconds of the epoch.
     * @param residuals  The sites' residuals of this epoch's valid planes.
     */
    void add(double t, const std::vector<IonoSiteResidual>& residuals);

    /// The estimate at the last added epoch (no value below kIonoTauMinPairs pairs), seconds.
    std::optional<double> tau() const { return tau_; }

    /// Pairs in the window at the last added epoch.
    std::size_t pairs() const { return pairs_; }

private:
    /// Pair sums of one epoch (the epoch is the later point of its pairs).
    struct EpochSums {
        double t{ 0.0 };
        double ab{ 0.0 }, aa{ 0.0 }, bb{ 0.0 };
        std::size_t n{ 0 };
    };
    std::deque<std::pair<double, std::map<std::string, double>>> history_;   ///< (t, series -> residual), last L.
    std::deque<EpochSums> sums_;     ///< Per epoch, the later points within the window.
    std::optional<double> tau_;      ///< The last estimate.
    std::size_t pairs_{ 0 };         ///< Pairs behind it.
};

/// Why a pass started.
enum class IonoPassStart { None, First, Return, ReferenceChange, LocalTerm };

/// Why a pass ended.
enum class IonoPassEnd { Left, ReferenceChange };

/// One satellite whose correction enters this epoch's rows.
struct IonoRowSigma {
    std::string sat;        ///< The satellite s.
    double sigma_m{ 0.0 };  ///< The row's sigma s = scale sqrt(nu / (nu - 2)); zero for the plane reference.
    std::string sites;      ///< The correction's site set (sorted names joined); empty for the plane reference.
    /// The local term (network.closed_loop.iono_file_local) switched on or off for the satellite this epoch: the
    /// row's variance changes scale, so its pass restarts (never carried).
    bool restart{ false };
};

/// What the filter does with one satellite's error state this epoch.
struct IonoRowErrorStep {
    std::string sat;                            ///< The satellite.
    IonoPassStart start{ IonoPassStart::None }; ///< A pass starts: (re)birth of the state at @c birth_var_m2.
    double birth_var_m2{ 0.0 };                 ///< At a start: the first row's variance s_0^2.
    bool propagate{ false };                    ///< Propagate the state by @c phi and @c q_m2 before the row.
    double phi{ 1.0 };                          ///< exp(-dt / tau).
    double q_m2{ 0.0 };                         ///< sbar^2 (1 - phi^2).
    double sbar_m{ 0.0 };                       ///< RMS of the pass's sigmas so far.
    bool apply{ false };                        ///< Apply the row (the pass's first, or a tau exists).
    int k{ 0 };                                 ///< Index of the row in its pass (0 at a start).
};

/// Counters of one constellation (the run-end line; events at both edges).
struct IonoRowErrorCounters {
    long starts_first{ 0 };          ///< Passes started at a satellite's first row of the run.
    long starts_return{ 0 };         ///< Passes started after a return.
    long starts_reference{ 0 };      ///< Passes started at a change of the plane reference (restarts).
    long ends_left{ 0 };             ///< Passes ended because the satellite had no row.
    long ends_reference{ 0 };        ///< Passes ended at a change of the plane reference.
    long reference_changes{ 0 };     ///< Changes of the plane reference.
    long carried{ 0 };               ///< Passes carried across a change of the plane reference (frame kept).
    long ends_sites{ 0 };            ///< Of ends_reference: the site sets differed (that satellite restarts).
    long frame_restarts{ 0 };        ///< Changes at which every pass restarted with a new frame (no state for r').
    long primed_epochs{ 0 };         ///< Network-file epochs before the start that primed the correlation time.
    long rows_applied{ 0 };          ///< Rows applied.
    long rows_without_tau{ 0 };      ///< Rows withheld: after a pass's first, before the run had a tau.
    long epochs_with_tau{ 0 };       ///< Epochs with a tau.
    long epochs_without_tau{ 0 };    ///< Epochs without one.
    long starts_local{ 0 };          ///< Passes restarted because the local term switched on or off (printed when nonzero).
};

/**
 * @class IonoRowPasses
 * @brief The passes of one constellation: starts and ends (events at both edges) and each row's step, given the
 *        epoch's correlation time.
 */
class IonoRowPasses {
public:
    /**
     * @brief One epoch of the constellation.
     * @param t  Continuous GPS seconds of the epoch.
     * @param reference  The constellation's plane reference this epoch.
     * @param rows  The satellites whose corrections enter the rows (the plane reference with sigma 0 when it does).
     * @param tau  The correlation time at this epoch (seconds), none before the run has one.
     * @return One step per satellite of @p rows but the frame satellite, in their order.
     */
    std::vector<IonoRowErrorStep> step(double t, const std::string& reference, const std::vector<IonoRowSigma>& rows,
                                       std::optional<double> tau);

    /// The counters.
    const IonoRowErrorCounters& counters() const { return counters_; }

    /// The frame satellite (zero error by construction).
    const std::string& frame() const { return frame_; }

    /// Count one network-file epoch that primed the correlation time.
    void countPrimed() { ++counters_.primed_epochs; }

private:
    /// One satellite's open pass.
    struct Pass {
        double last_t{ 0.0 };      ///< Time of its last row.
        double sum_s2{ 0.0 };      ///< Sum of the pass's row variances.
        int n_s2{ 0 };             ///< Variances in the sum (the plane reference's epochs add none).
        int k{ 0 };                ///< Rows in the pass so far, less one.
        std::string sites;         ///< The site set of its last correction with one.
    };
    /// End every open pass and take @p frame as the frame (counted at a change).
    void restartFrame_(const std::string& frame);
    std::string frame_;                   ///< The frame satellite.
    std::string reference_;               ///< The plane reference at the last epoch.
    std::optional<double> last_t_;        ///< The last epoch.
    std::map<std::string, Pass> passes_;  ///< Satellite -> its open pass.
    std::map<std::string, bool> seen_;    ///< Satellites that had a row in the run.
    IonoRowErrorCounters counters_;       ///< Counters.
};

/**
 * @class IonoRowErrorModel
 * @brief The run state of the error model: per constellation the correlation-time estimate and the passes.
 */
class IonoRowErrorModel {
public:
    /**
     * @brief Add one constellation's epoch: the residuals (the correlation time), then the passes.
     * @param t  Continuous GPS seconds of the epoch.
     * @param constellation  Constellation letter.
     * @param reference  The constellation's plane reference this epoch.
     * @param residuals  The sites' residuals of its valid planes.
     * @param rows  The satellites with a valid row (the reference excluded).
     * @return One step per row, in the order of @p rows.
     */
    std::vector<IonoRowErrorStep> step(double t, char constellation, const std::string& reference,
                                       const std::vector<IonoSiteResidual>& residuals,
                                       const std::vector<IonoRowSigma>& rows);

    /**
     * @brief Prime a constellation's correlation time with one network-file epoch before the run's start.
     * @param t  Continuous GPS seconds of that epoch (in time order, before the first @c step).
     * @param constellation  Constellation letter.
     * @param residuals  The sites' residuals of its valid planes at that epoch.
     */
    void prime(double t, char constellation, const std::vector<IonoSiteResidual>& residuals);

    /// The frame satellite of a constellation (empty before its first epoch).
    std::string frame(char constellation) const;

    /// The correlation time of a constellation at its last epoch, seconds.
    std::optional<double> tau(char constellation) const;

    /// Counters by constellation letter.
    std::map<char, IonoRowErrorCounters> counters() const;

    /// The run-end line: per constellation, passes started and ended by cause, rows applied and withheld.
    std::string runEndLine() const;

private:
    /// One constellation's run state.
    struct Constellation {
        IonoCorrelationTime tau;   ///< The estimate.
        IonoRowPasses passes;      ///< The passes.
    };
    std::map<char, Constellation> cons_;
};

/**
 * @brief The Gauss-Markov transition over @p dt: phi = exp(-dt / tau), q = sbar^2 (1 - phi^2).
 * @param dt  Seconds since the state's last row.
 * @param tau  Correlation time, seconds.
 * @param sbar  RMS of the pass's sigmas so far, metres.
 * @return (phi, q in m^2).
 */
std::pair<double, double> ionoRowErrorTransition(double dt, double tau, double sbar);

}  // namespace GnssProcessor
