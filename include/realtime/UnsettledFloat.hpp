#pragma once
/**
 * @file UnsettledFloat.hpp
 * @brief The user keeps a float through a satellite's unsettled time (key
 *        @c network.closed_loop.unsettled_float: "off", "step_variance" or "fixed_variance").
 *
 * A network with @c network.ring_fix.unsettled_steps steps the phase counters of a satellite at
 * every emission while the two signals of its integer pair are not both flagged, and once more at
 * the emission where both flags rise.  On a regional network every pass opens with such a run
 * (2026 day 316, Oregon: 55 of 55 passes, median 56 epochs).  Without the key, the user's
 * phase-bias reset re-floats both ambiguities of the satellite at every one of those epochs, so a
 * newly risen satellite gives no phase information for about half an hour.
 *
 * What moves on the wire inside such a run is mostly the split of the satellite's bias between its
 * two signals: the first difference of b_L1 - b_L2 has a median of 5.8 mm an epoch and a p90 of
 * 41 mm, while the drift-corrected step of the ionosphere-free correction b_IF - c0 has a median of
 * 1.1 mm.  At the settle epoch the correction is continuous (no settle step rounds to a whole cycle
 * on four wires, 193 settle epochs).  So the user keeps the ionosphere-free combination of the
 * pair's two ambiguities as a float and re-floats only its null direction, the
 * ionosphere-like direction of the pair, at each unsettled epoch.  The integer barrier is the
 * existing row gate of @c network.require_signal_integer_for_ar: an unflagged bias is never
 * AR-eligible, so the kept float is never searched or held before its flags rise.  A pair that is
 * already held when its satellite turns unsettled is reset instead, as without the key: kept, its
 * ionosphere-free float would stand at the hold's variance, a fraction of a millimetre, while the
 * level it was fixed to is no longer tied.
 *
 * This file holds the decision and the covariance edit, as plain value functions tested without an
 * engine, and the run state the engine keeps for them (UnsettledFloatState).  The engine seam
 * (@c RealTimeEngine::keepUnsettledFloat_, RealTimeEngineKeepHolds.cpp) gathers one
 * @ref UnsettledFloatSample per observed satellite, calls @ref decideUnsettledFloat, edits the
 * covariance of a kept pair with @ref unsettledFloatCovarianceEdit and consumes its counter steps,
 * so the phase-bias reset leaves it alone; a pair the decision resets is left to the reset path, as
 * without the key.  Wire measurements: gates/unsettled_float/DESIGN.md.
 */

#include <Eigen/Dense>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The value of @c network.closed_loop.unsettled_float.
enum class UnsettledFloatMode {
    Off,            ///< "off": the reset of every unsettled step, as without the key.
    StepVariance,   ///< "step_variance": the kept float's variance follows each step (primary form).
    FixedVariance,  ///< "fixed_variance": a fixed bound and a fixed process noise (second form).
};

/// @brief Parse the key's value.
/// @param s "off", "step_variance" or "fixed_variance".
/// @return The mode, or nullopt for any other text.
std::optional<UnsettledFloatMode> parseUnsettledFloatMode(const std::string& s);

/// @brief The key's text of a mode.
/// @param m The mode.
/// @return "off", "step_variance" or "fixed_variance".
const char* unsettledFloatModeName(UnsettledFloatMode m);

/// Floor of the settled scale (m): the robust sigma of the drift-corrected ionosphere-free step of
/// the settled satellites.  Measured on the Oregon bed of record (2026 days 316 and 318, three
/// wires: 0.62 to 0.64 mm; the global wire of 2026 day 146: 0.90 mm).  The engine estimates the
/// scale at each epoch from the settled satellites and uses this value only as its floor.
inline constexpr double kUnsettledSigmaSettledFloorM = 0.63e-3;

/// Floor of the step form's process noise, as a standard deviation (m an epoch): the random walk of
/// the unsettled ionosphere-free level in excess of the settled scale, sqrt(sigma_u^2 -
/// sigma_settled^2) / sqrt(2), measured on the Oregon bed of record (1.09 to 1.13 mm).  The global
/// wire of 2026 day 146 gives 3.53 mm, a factor of 3: there every unsettled epoch is the network's
/// ignition, a different process from a satellite rising on a converged network.  The step form's
/// variance follows each step, so the floor binds only where a step happens to be near zero.
inline constexpr double kUnsettledQFloorM = 1.1e-3;

/// The fixed form's bound on the referenced ionosphere-free step (m): at 10 mm, 92.5 to 93.7 % of
/// the unsettled epochs of the Oregon wires pass and the kept float is 49 to 51 epochs old at the
/// settle epoch (median); on the global wire 81.8 % pass.  A constant fitted to wires, kept as the
/// second form to beat.
inline constexpr double kUnsettledFixedBoundM = 10.0e-3;

/// The fixed form's process noise, as a standard deviation (m an epoch), the Oregon excess random
/// walk (@ref kUnsettledQFloorM).
inline constexpr double kUnsettledFixedQM = 1.1e-3;

/// Minimum number of settled, unstepped satellites of a constellation with a step for the epoch's
/// reference median and scale; with fewer, the step is used unreferenced (larger, so more variance
/// or a reset: the safe side) and the satellite is counted as having no reference.
inline constexpr int kUnsettledMinRefSats = 4;

/// Epochs after a pair settles in which its first search outcomes are counted (the re-coupling
/// edge), as the mark-keep window.
inline constexpr int kUnsettledWindowEpochs = 20;

/// One observed satellite's integer pair at this epoch.
struct UnsettledFloatSample {
    std::string sat;                  ///< RINEX satellite id, e.g. "G27".
    char        constellation{'G'};   ///< RINEX constellation letter.
    bool        stepped{false};       ///< A phase counter of the pair changed this epoch.
    bool        flagged_now{false};   ///< Both signals carry the integer flag now.
    bool        flagged_before{false};///< Both signals carried it at the previous epoch.
    bool        has_step{false};      ///< Two earlier corrections at the same spacing exist.
    double      step_m{0.0};          ///< Drift-corrected step of the applied correction b_IF - c0 (m).
    double      reset_scale_m{0.0};   ///< The step form's reset scale: a fresh float's first-epoch IF sigma (m).
    bool        is_reference{false};  ///< The user's between-satellite reference of its constellation.
    bool        is_held{false};       ///< One of its two ambiguities is held (@ref unsettledFloatPairHeld).
};

/// @brief Whether a pair is this seam's: its counter stepped while its flags are not both up, or rose.
/// @param s The pair at this epoch.
/// @return true when @ref decideUnsettledFloat gives it a verdict.
bool unsettledFloatDecides(const UnsettledFloatSample& s);

/// The decision for one pair.
enum class UnsettledFloatAction {
    None,            ///< Not an unsettled or settling pair with a step: not this seam's.
    Keep,            ///< Unsettled: keep the IF float, re-float the null direction, add q.
    Settle,          ///< The settle epoch: keep the IF float, add q, leave the unsettled state.
    ResetOverBound,  ///< The step exceeds the form's bound: reset, as today.
    ResetNoHistory,  ///< No drift-corrected step yet: reset, as today.
    ResetReference,  ///< The pair is the user's reference satellite: reset, as today.
    ResetHeld,       ///< One of the pair's ambiguities is held: reset, as today.
};

/// @brief Name of an action for log lines and trace events.
/// @param a The action.
/// @return "none", "keep", "settle", "reset_over_bound", "reset_no_history", "reset_reference" or "reset_held".
const char* unsettledFloatActionName(UnsettledFloatAction a);

/// The verdict for one pair.
struct UnsettledFloatVerdict {
    std::string          sat;                 ///< RINEX satellite id.
    UnsettledFloatAction action{UnsettledFloatAction::None};
    bool                 referenced{false};   ///< The step was referenced to the settled satellites.
    double               step_m{0.0};         ///< The step tested (referenced when possible) (m).
    double               bound_m{0.0};        ///< The bound it was tested against (m).
    double               q_m2{0.0};           ///< Variance added on the IF functional (m^2) when kept.
};

/**
 * @brief Decide every unsettled or settling pair of an epoch.
 *
 * A pair is this seam's when its counter stepped and its flags are not both up now (unsettled) or
 * rose this epoch (the settle epoch: up now, not both up before).  Per constellation, the settled
 * reference is the satellites whose flags are up now and before, whose counter did not step and
 * which have a step: with at least @ref kUnsettledMinRefSats of them, a pair's step is referenced
 * to their median and the settled scale is max(@ref kUnsettledSigmaSettledFloorM, 1.4826 times
 * their median absolute deviation); with fewer (a network's ignition has none) the step is used
 * unreferenced and the scale is the floor.
 *
 * Then, in order: the user's reference satellite resets (its ambiguity enters every differenced
 * row, so a wandering level would reach every satellite); a held pair resets (its variance is that
 * of a fixed integer, which the unsettled level no longer supports); a pair without a step resets; the step
 * form keeps while |s| <= the pair's reset scale and adds q = max(@ref kUnsettledQFloorM^2,
 * s^2 - sigma_settled^2); the fixed form keeps while |s| <= @ref kUnsettledFixedBoundM and adds
 * q = @ref kUnsettledFixedQM^2; a larger step resets.  A kept pair at the settle epoch is a
 * Settle, otherwise a Keep.
 *
 * @param samples One row per observed satellite with an integer pair, any order.
 * @param mode    StepVariance or FixedVariance (Off returns no verdict).
 * @return One verdict per pair of this seam, sorted by satellite id.
 */
std::vector<UnsettledFloatVerdict> decideUnsettledFloat(const std::vector<UnsettledFloatSample>& samples,
                                                        UnsettledFloatMode mode);

/// @brief Whether the referenced step of a verdict had no settled reference (counted as no_reference).
/// @param samples The epoch's samples.
/// @param constellation RINEX constellation letter.
/// @return true when fewer than @ref kUnsettledMinRefSats settled reference satellites exist.
bool unsettledFloatLacksReference(const std::vector<UnsettledFloatSample>& samples, char constellation);

/**
 * @brief Why the seam is inert on this user, or nullptr when it can act.
 *
 * The referenced test removes a step common to the epoch because a between-satellite
 * differenced user cancels it against its reference satellite, so an undifferenced user is not
 * served.  Without @c network.require_signal_integer_for_ar an unflagged float could reach the
 * integer search.  The phase-bias step translation and the declared-step carry own the counter
 * reaction themselves.
 *
 * @param differenced  @c estimation.between_satellite_sd.enabled.
 * @param require_integer @c network.require_signal_integer_for_ar.
 * @param step_translate The phase-bias step translation is armed.
 * @param disc_carry   The declared-step carry is armed.
 * @return A short reason for the one warning line, or nullptr.
 */
const char* unsettledFloatInertReason(bool differenced, bool require_integer, bool step_translate,
                                      bool disc_carry);

/**
 * @brief The ionosphere-free coefficients of a pair of frequencies.
 * @param f1_hz First frequency (Hz).
 * @param f2_hz Second frequency (Hz).
 * @return (a1, a2) = (f1^2, -f2^2) / (f1^2 - f2^2); for GPS L1/L2 (2.546, -1.546).
 */
std::pair<double, double> ionoFreeCoefficients(double f1_hz, double f2_hz);

/**
 * @brief The step form's reset scale of a pair: the ionosphere-free sigma of a fresh float after
 *        its first epoch, set by the code, sqrt(a1^2 + a2^2) times the epoch's code sigma (2.98
 *        times it for GPS L1/L2, about 0.9 m at 0.3 m).  A step whose variance exceeds it leaves
 *        the kept float nothing over a fresh one.
 * @param a1 First IF coefficient.
 * @param a2 Second IF coefficient.
 * @param code_sigma_m The epoch's code sigma of the satellite (m).
 * @return The scale (m).
 */
double unsettledFloatResetScale(double a1, double a2, double code_sigma_m);

/**
 * @brief Whether one of a pair's two ambiguities is held.
 *
 * An ambiguity is held when its difference with the same signal's ambiguity of some other satellite
 * of its constellation stands at the hold's variance (@c isHeldByAnyPair).  One held ambiguity of the
 * two is enough: the reset is today's answer, and it is the safe one.
 *
 * @param P          Full covariance (n x n).
 * @param i1         Index of the first signal's ambiguity state.
 * @param partners1  Indices of the first signal's ambiguities at the constellation's other satellites.
 * @param i2         Index of the second signal's ambiguity state.
 * @param partners2  The same for the second signal.
 * @param hold_variance_m2 The hold's variance (m^2), @c GnssConfig::getArHoldVariance().
 * @return true when either ambiguity is held; false otherwise, and for an index outside @p P.
 */
bool unsettledFloatPairHeld(const Eigen::MatrixXd& P, int i1, const std::vector<int>& partners1, int i2,
                            const std::vector<int>& partners2, double hold_variance_m2);

/**
 * @brief The covariance edit of a kept pair: re-float the null direction, add q on the IF functional.
 *
 * With f = (a1, a2) the IF functional of the pair's two ambiguity states (metres) and d = (-a2, a1)
 * / |.| its unit null direction (d2 / d1 = f1^2 / f2^2, the ionosphere's signature on phase), and e
 * the state-space vector carrying d at the two indices:
 *
 *     P' = (I - e e^T) P (I - e e^T) + sigma_r^2 e e^T + (q / |f|^4) g g^T,
 *
 * where g carries f at the two indices.  Since f . d = 0, the projection leaves the IF functional's
 * value, variance and cross-covariances unchanged; the null direction loses its correlations and
 * takes sigma_r^2; the IF variance rises by exactly q.  The state values are not changed.  With
 * @p refloat false (the settle epoch) only q is added.  The reset sigma of the reference files is
 * 1000 m, so the stale value along d is covered (the largest wander on the wires is 2.3 m).
 *
 * @param P       Full covariance (n x n), edited in place.
 * @param i1      Index of the first signal's ambiguity state.
 * @param i2      Index of the second signal's ambiguity state.
 * @param a1      First IF coefficient.
 * @param a2      Second IF coefficient.
 * @param sigma_r Reset sigma of the null direction (m), @c GnssConfig::getAmbiguityStd().
 * @param q_m2    Variance added on the IF functional (m^2), >= 0.
 * @param refloat Re-float the null direction (unsettled epoch) or not (settle epoch).
 * @return false (and P untouched) for bad indices.
 */
bool unsettledFloatCovarianceEdit(Eigen::MatrixXd& P, int i1, int i2, double a1, double a2, double sigma_r,
                                  double q_m2, bool refloat);

/// Run-end counters of the unsettled float (both edges of invariant #7).
struct UnsettledFloatCounters {
    long long entered{0};            ///< Pairs that entered the kept unsettled state.
    long long epochs_kept{0};        ///< Unsettled pair-epochs kept (null direction re-floated).
    long long settled{0};            ///< Kept pairs that reached their settle epoch.
    long long age_at_settle_sum{0};  ///< Sum of the kept float's age (epochs) at the settle epoch.
    long long age_at_settle_max{0};  ///< Largest such age.
    long long reset_over_bound{0};   ///< Unsettled pair-epochs reset: the step exceeds the bound.
    long long reset_no_history{0};   ///< ...: no drift-corrected step yet.
    long long reset_reference{0};    ///< ...: the pair is the user's reference satellite.
    long long reset_held{0};         ///< ...: one of the pair's ambiguities is held.
    long long no_reference{0};       ///< Decided pair-epochs with too few settled satellites (step unreferenced).
    long long lost_unsettled{0};     ///< Kept pairs whose satellite left view before settling.
    double    max_abs_step_kept_m{0.0}; ///< Largest |step| of a kept pair-epoch (m).
    double    q_sum_m2{0.0};         ///< Variance added on IF functionals, summed (m^2).
    long long searched_in_window{0}; ///< Searches in the window after a settle.
    long long held_in_window{0};     ///< Held pairs reported by those searches, summed.
    long long released_in_window{0}; ///< Holds that left within the window.
};

/// Run state of the response; touched only when it is armed.
struct UnsettledFloatState {
    UnsettledFloatCounters counters{};           ///< Run-end counters.
    std::map<std::string, int>  last_ctr;        ///< "sat|signal" -> last phase discontinuity counter seen.
    std::map<std::string, bool> last_flag;       ///< sat -> both integer flags up at the last epoch seen.
    /// sat -> the last two applied ionosphere-free corrections (product time s, value m), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> hist;
    std::map<std::string, int> hist_n;           ///< sat -> records in hist (0 to 2).
    std::map<std::string, int> hist_rec;         ///< sat -> the broadcast record hist is read in (-1: none).
    std::map<std::string, long long> age;        ///< sat -> epochs kept in the current unsettled state.
    int  window_left{ 0 };                       ///< Epochs left in the window after a settle.
    bool inert_logged{ false };                  ///< The inert notice was logged.
    bool no_reference_logged{ false };           ///< The first no-reference notice was logged.
};

} // namespace GnssProcessor
