#pragma once

/**
 * @file InnovationIdentification.hpp
 * @brief Which satellite slipped, named from the innovations of the update (key
 *        @c estimation.innovation_identification): the identification step ahead of the post-fit
 *        test's ambiguity reset.
 *
 * The post-fit test decides when to act, at its own rate.  When it acts on a phase row, the row it
 * picks is the largest standardized post-fit residual after its Huber softening, and that moves a
 * fault to whichever satellite is held tightest (WUH2, 2026 day 147, 05:10:00: the slipped G09 left
 * held, G06, G11 and G25 reset).  The innovations v = y - H x^- see the fault before the update spreads
 * it.  For each satellite s, the hypothesis of a slip on its phase signals has one column per signal
 * (+1 on the rows "s-ref", -1 on the rows "other-s"), C_s, and the statistic
 *
 *     T_s = b^T N^-1 b,   b = C_s^T S^-1 v,   N = C_s^T S^-1 C_s,
 *
 * with S = H P^- H^T + R; under H0 it is chi-square with q_s (its signal count) degrees of freedom.
 * The slip estimate is N^-1 b (metres per signal).
 *
 * The largest T names a satellite only when it stands clear by the conditional step of DIA: it
 * exceeds its chi-square point at alpha_0, and with its slip in the model no other satellite's added
 * statistic T_{B|A} = T_{AB} - T_A (chi-square with q_B degrees of freedom under "only A slipped")
 * exceeds its own chi-square point.  alpha_0 = alpha / (number of satellites), alpha the stated rate
 * per epoch.  No ratio and no number fitted to data.
 */

#include <Eigen/Dense>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The stated rate per epoch of the identification's two tests (split over the satellites).
inline constexpr double kInnovationIdentificationAlpha = 0.001;

/// The outcome of the identification at one epoch.
struct InnovationIdentity {
    bool        valid{ false };              ///< Computed (at least one satellite with a phase hypothesis).
    bool        clear{ false };              ///< The largest stands clear: over its point, every conditional under its own.
    std::string sat;                         ///< The satellite with the largest statistic.
    int         q{ 0 };                      ///< Its degrees of freedom (phase signals).
    double      stat{ 0.0 };                 ///< Its statistic T_A.
    double      crit{ 0.0 };                 ///< Its chi-square point at alpha_0.
    std::string runner_up;                   ///< The satellite with the largest conditional statistic over its point.
    double      runner_up_conditional{ 0.0 };///< That conditional statistic T_{B|A}.
    double      runner_up_crit{ 0.0 };       ///< Its chi-square point.
    std::string third;                       ///< The satellite with the next largest conditional ratio (logged only).
    double      third_conditional{ 0.0 };    ///< Its conditional statistic T_{C|A}.
    double      third_crit{ 0.0 };           ///< Its chi-square point.
    std::map<std::string, double> slip_m;    ///< The slip estimate of the named satellite per phase signal [m].
    double      runner_up_corr{ 0.0 };       ///< The largest canonical correlation rho of the named satellite's and
                                             ///< the runner-up's slip columns in the metric S^-1 (0 without a runner-up).
    double      misident_prob{ 0.0 };        ///< Phi(-sqrt(T_A) sqrt((1 - rho) / 2)): the probability that the runner-up's
                                             ///< statistic exceeds the named one's under "the named one slipped".
    int         phase_rows{ 0 };             ///< Phase rows that entered a hypothesis.
};

/// What the identification's response does with one identity (key @c estimation.innovation_identification_iterate).
enum class IdentityStep {
    Quiet,         ///< Nothing to act on: no identity, or the first candidate under its point.
    Act,           ///< Act on the first candidate: clear, or its significant runner-up separable from it.
    NotSeparable,  ///< The first and its significant runner-up are not separable: reset both (the pair reset).
};

/**
 * @brief The response an identity calls for under the iteration key.
 *
 * Clear (the first over its point, every conditional under its own): Act, as without the key.  The first over its
 * point with a runner-up over its point given the first: Act when the two are separable
 * (@c misident_prob <= @p alpha), NotSeparable otherwise.  Anything else: Quiet.
 *
 * @param id    The identity.
 * @param alpha The identification's stated rate per epoch (@ref kInnovationIdentificationAlpha).
 * @return The step.
 */
IdentityStep decideIdentityStep(const InnovationIdentity& id, double alpha = kInnovationIdentificationAlpha);

/**
 * @brief Whether a further candidate fits the iteration's bound: 2 (c + q) <= m.
 *
 * @param acted_columns Slip columns (signals) of the satellites already acted on at the epoch, c.
 * @param q             The candidate's own columns.
 * @param phase_rows    Phase rows of the epoch's first identity, m.
 * @return true when the acted hypotheses with the candidate take at most half of the phase rows.
 */
bool iterationBoundAllows(int acted_columns, int q, int phase_rows);

/// What becomes of a satellite that the innovations name while no post-fit row is over its limit (key
/// @c estimation.innovation_identification_unprompted_slip_m).  Where several reasons to leave it in hold, the first in
/// this order is the one that is logged and counted.
enum class UnpromptedReset {
    No,         ///< Nothing to decide: no satellite stands clear, or the key is off.
    Pivot,      ///< Left in: it is the pivot, which has no ambiguity to reset.
    NoSize,     ///< Left in: its slip has no ionosphere-free size (@ref ionosphereFreeSlip).
    Held,       ///< Left in: its ambiguities are held.
    NoStep,     ///< Left in: it has no residuals at the epoch before, so its step is not known.
    SmallStep,  ///< Left in: the step is under the limit.
    Small,      ///< Left in: the size is under the limit.
    NoSpare,    ///< Left in: too few other satellites (@ref kUnpromptedOthers).
    Reset,      ///< Reset.
};

/// The other satellites that a reset asks for (@ref otherSatellites).  Three measure the displacement of the receiver.
/// With those three alone, each of the four satellites explains the misfit as well as the named one does.  The fourth is
/// to spare: it tells which.
inline constexpr int kUnpromptedOthers = 4;

/// What the decision on a named satellite reads.
struct UnpromptedEvidence {
    /// It is the pivot.
    bool pivot{ false };
    /// The ambiguities of all its phases are held, before the update.
    bool held{ false };
    /// The size of its slip (m, @ref ionosphereFreeSlip); NaN: none.
    double slip_m{ std::numeric_limits<double>::quiet_NaN() };
    /// What the residuals of the epoch before already hold of that size (m); NaN: it had none.
    double before_m{ std::numeric_limits<double>::quiet_NaN() };
    /// The other satellites that measure the displacement (@ref otherSatellites).
    int others{ 0 };

    /**
     * @brief The step: the part of the size that came at this epoch.
     * @return The step (m, signed); NaN without a size, or without residuals at the epoch before.
     */
    double stepM() const { return slip_m - before_m; }
};

/**
 * @brief What becomes of the named satellite when no post-fit row is over its limit.
 *
 * The update may take a slip in: the position, the wet delay and the satellite's own ambiguity move, and no residual is
 * left to be over the limit.  The size decides, not the statistic: at a quiet receiver a step of a few centimetres is
 * significant too, and resetting the satellite costs more than it.
 *
 * - The step must reach the limit as the size does.  A break comes in one epoch.  A phase that has drifted from a
 *   settled ambiguity over minutes is as large, but it stood in the residuals of the epoch before.
 * - A held satellite is left in: where it really breaks, the other tests reset it.
 * - One other satellite must be to spare (@ref kUnpromptedOthers).
 *
 * @param id       The identity.
 * @param evidence What is known of the named satellite.
 * @param limit_m  The key (m); 0 is off.
 * @return The decision.
 */
UnpromptedReset decideUnpromptedReset(const InnovationIdentity& id, const UnpromptedEvidence& evidence, double limit_m);

/**
 * @brief The evidence as text, for the default log.
 *
 * @param evidence What is known of the named satellite.
 * @return "ionosphere-free slip +0.107 m, before +0.012, step +0.095; 5 others, 2 to spare"; "none" for what is not
 *         known.
 */
std::string unpromptedEvidenceText(const UnpromptedEvidence& evidence);

/**
 * @brief The size of a slip: its two phases' estimates in the ionosphere-free combination.
 *
 * It is what the slip does to the position.  One cycle on both phases gives 10.7 cm for GPS L1/L2 and 10.9 cm for
 * Galileo E1/E5a; a step of the ionosphere gives 0.
 *
 * @param slip_m   The estimate (m) per phase signal of one satellite.
 * @param lambda_m Wavelength [m] per phase signal (keys as in @p slip_m).
 * @return The size (m, signed); NaN unless the slip is on two phases of two wavelengths.
 */
double ionosphereFreeSlip(const std::map<std::string, double>& slip_m, const std::map<std::string, double>& lambda_m);

/// Post-fit phase residuals of one epoch (m), by satellite and signal.
using PhaseResiduals = std::map<std::string, std::map<std::string, double>>;

/**
 * @brief The post-fit phase residuals of an update, by satellite.
 *
 * A between-satellite row is a difference, so the pivot stands at 0.  The difference of two satellites is then the same
 * whichever satellite was the pivot.
 *
 * @param row_ids     Per row, the row id ("G24-G12" between satellites, "G24" undifferenced).
 * @param row_signals Per row, the signal; only phases are taken.
 * @param residuals   The post-fit residuals [m].
 * @return The residuals.
 */
PhaseResiduals phaseResiduals(const std::vector<std::string>& row_ids, const std::vector<std::string>& row_signals,
                              const Eigen::VectorXd& residuals);

/**
 * @brief The residuals of one epoch on the rows of another.
 *
 * @param before      The residuals (@ref phaseResiduals).
 * @param row_ids     Per row of the other epoch, the row id; its pivot may be another one.
 * @param row_signals Per row, the signal.
 * @return Per row, the residual of its satellite less that of its pivot [m]; NaN on a code row, and where one of the two
 *         has none on that signal.
 */
Eigen::VectorXd residualsOnRows(const PhaseResiduals& before, const std::vector<std::string>& row_ids,
                                const std::vector<std::string>& row_signals);

/**
 * @brief The slip of one satellite that a vector on the rows shows: the estimate that @ref identifySlippedSatellite
 *        makes of the innovations.
 *
 * It is linear in the vector.  So with the residuals of the epoch before in place of the innovations, it is the part of
 * the estimate that stood already.
 *
 * @param sat         The satellite.
 * @param row_ids     Per row, the row id.
 * @param row_signals Per row, the signal.
 * @param v           The vector [m]; NaN counts as 0.
 * @param S_inv       The inverse of the innovations' covariance.
 * @return The estimate [m] per phase signal of the satellite; empty when one of its signals has only NaN, or when the
 *         estimate is singular.
 */
std::map<std::string, double> satelliteSlip(const std::string& sat, const std::vector<std::string>& row_ids,
                                            const std::vector<std::string>& row_signals, const Eigen::VectorXd& v,
                                            const Eigen::MatrixXd& S_inv);

/**
 * @brief How many other satellites measure the displacement of the receiver over the epoch: those with a residual at the
 *        epoch before on two phases.
 *
 * The pivots are not counted: they have no row of their own.
 *
 * @param sat     The named satellite.
 * @param row_ids Per row, the row id.
 * @param before  The residuals of the epoch before on the rows (@ref residualsOnRows); NaN: none.
 * @return The count.
 */
int otherSatellites(const std::string& sat, const std::vector<std::string>& row_ids, const Eigen::VectorXd& before);

/**
 * @brief The upper quantile of the chi-square distribution: the x with P(X > x) = @p p.
 * @param p   Upper-tail probability, in (0, 1).
 * @param dof Degrees of freedom, >= 1.
 * @return x > 0 (bisection on the regularized incomplete gamma function).
 */
double chiSquareUpperQuantile(double p, int dof);

/**
 * @brief Name the slipped satellite of an epoch from its innovations.
 *
 * @param row_ids     Per row, the row id ("G24-G12" between satellites, "G24" undifferenced).
 * @param row_signals Per row, the signal ("L1C" phase, "C1C" code); only rows whose signal starts with
 *                    'L' enter a slip hypothesis.
 * @param v           The innovations [m].
 * @param S_inv       The inverse of their covariance S = H P^- H^T + R.
 * @param alpha       The stated rate per epoch (@ref kInnovationIdentificationAlpha).
 * @return The identity; @c valid false without a phase row.
 */
InnovationIdentity identifySlippedSatellite(const std::vector<std::string>& row_ids,
                                            const std::vector<std::string>& row_signals,
                                            const Eigen::VectorXd& v, const Eigen::MatrixXd& S_inv,
                                            double alpha = kInnovationIdentificationAlpha);

/**
 * @brief The identity's line for the run's default log: the named satellite with T against its point, whether it
 *        stands clear, the runner-up and the third candidate with their conditional statistics against their
 *        points, and the separability (rho, p_mis) of the first two.
 *
 * @param id   The identity.
 * @param step The pass's step within the epoch (1 = the first pass; later steps under the iteration key).
 * @return The line ("Innovation identification step k: ...").
 */
std::string identityDefaultLogLine(const InnovationIdentity& id, int step);

/**
 * @brief The largest canonical correlation of two column spaces in a metric.
 *
 * @param CA    Columns of the first hypothesis (m x qa).
 * @param CB    Columns of the second (m x qb).
 * @param S_inv The metric (m x m), symmetric positive definite.
 * @return rho in [0, 1], the largest singular value of L_A^-1 N_AB L_B^-T with N = L L^T; 1 when a normal matrix is
 *         singular.
 */
double largestCanonicalCorrelation(const Eigen::MatrixXd& CA, const Eigen::MatrixXd& CB, const Eigen::MatrixXd& S_inv);

/// Run counters of the identification (one line at run end when the key is on).
///
/// The reset of the named satellite counts whoever calls it.  So @c acted_named holds the resets with no post-fit row over
/// the limit too (@c unprompted_reset; those after a row over it are the difference), and @c today_floor and
/// @c today_no_rows hold those that it refused (@c unprompted_refused), where no worst row was acted on.
struct InnovationIdentificationCounters {
    long long epochs_tested{ 0 };        ///< Epochs whose first update computed an identity.
    long long epochs_clear{ 0 };         ///< ... of which a satellite stood clear.
    long long acted_named{ 0 };          ///< Post-fit actions that reset the named satellite instead of the worst row.
    long long today_unclear{ 0 };        ///< Post-fit actions left to today's rule: no satellite stood clear.
    long long today_pivot{ 0 };          ///< ... the named satellite is the pivot.
    long long today_floor{ 0 };          ///< ... its slip estimate is under the sub-cycle floor on every signal.
    long long today_used{ 0 };           ///< ... the epoch's identity was already used once.
    long long today_no_rows{ 0 };        ///< ... the named satellite has no phase row as primary.
    long long pivot_handovers{ 0 };      ///< Named pivots: forced handovers requested (pivot-handover key).
    long long pivot_handed_over{ 0 };    ///< ... of which the pivot moved to another satellite on the next pass.
    long long pivot_no_partner{ 0 };     ///< ... of which no satellite took the pivot (re-zeroed in place; today's rule).
    long long old_pivot_reset{ 0 };      ///< Old pivots of such a handover reset by the identity on a later pass.
    long long pivot_coherent_first{ 0 }; ///< Epochs whose named pivot the coherent pivot detector handed over first.
    long long pivot_coherent_deferred{ 0 }; ///< Epochs in which the coherent pivot detector fired on the new pivot
                                            ///< after such a handover and gave way to the old pivot's reset.
    long long iter_retests{ 0 };         ///< Identities computed again on a later pass (iteration key).
    long long iter_acted_unclear{ 0 };   ///< Responses to a first candidate whose runner-up was significant and separable.
    long long iter_acted_later{ 0 };     ///< Responses given by an identity of a later pass (second step or beyond).
    long long iter_end_quiet{ 0 };       ///< Iterations ended with nothing significant on a later pass.
    long long iter_end_not_separable{ 0 }; ///< Not-separable identities (both candidates reset as a pair; the
                                           ///< iteration goes on).
    long long iter_acted_unprompted{ 0 };  ///< Later-pass identities acted on with no post-fit row over the threshold.
    long long iter_end_bound{ 0 };       ///< Iterations ended at the bound on the phase rows.
    long long iter_pair_resets{ 0 };     ///< Ambiguity resets of the two candidates of a not-separable ending (per row).
    long long iter_pair_pivot{ 0 };      ///< Not-separable endings with the pivot among the candidates (handover).
    long long iter_held_left_out{ 0 };   ///< Held rows the worst-row rule left out instead of a code re-seed.
    long long unprompted_reset{ 0 };     ///< Clearly named with no post-fit row over the limit (unprompted key): reset.
    long long unprompted_pivot{ 0 };     ///< ... left in (the first reason of @ref UnpromptedReset): the pivot.
    long long unprompted_no_size{ 0 };   ///< ... left in: not on two phases of two wavelengths.
    long long unprompted_held{ 0 };      ///< ... left in: held.
    long long unprompted_no_step{ 0 };   ///< ... left in: no residuals at the epoch before.
    long long unprompted_small_step{ 0 };///< ... left in: the step is under the key.
    long long unprompted_small{ 0 };     ///< ... left in: the slip's ionosphere-free size is under the key.
    long long unprompted_no_spare{ 0 };  ///< ... left in: no other satellite to spare.
    long long unprompted_refused{ 0 };   ///< ... left in by the reset itself: under the sub-cycle floor, or no row.
};

/**
 * @brief Whether the named satellite's slip estimate reaches the sub-cycle floor on at least one signal.
 *
 * The one floor term of the identification's post-fit response, for a non-pivot satellite (reset) and for the
 * pivot (forced handover, key @c estimation.innovation_identification_pivot_handover) alike.  It reads |estimate|
 * only, so it is symmetric in the sign of the slip.
 *
 * @param id         The epoch's identity (its @c slip_m).
 * @param lambda_m   Wavelength [m] per phase signal of the named satellite (keys as in @c id.slip_m); a signal
 *                   with no positive wavelength is skipped.
 * @param floor_frac The floor as a fraction of a wavelength; 0 or less means no floor (always true).
 * @return true when some |estimate| >= floor_frac * lambda, or when there is no floor.
 */
bool identitySlipReachesFloor(const InnovationIdentity& id, const std::map<std::string, double>& lambda_m,
                              double floor_frac);

} // namespace GnssProcessor
