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
    std::map<std::string, double> slip_m;    ///< The slip estimate of the named satellite per phase signal [m].
};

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

/// Run counters of the identification (one line at run end when the key is on).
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
