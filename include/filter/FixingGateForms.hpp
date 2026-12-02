#pragma once

/**
 * @file FixingGateForms.hpp
 * @brief The user's fixing gates in the scale of the quantity they test: the narrow-lane
 *        pair test and the wide-lane code admission as fractions over their sigma, scaled per
 *        receiver class, and the receiver-class lookup of that scale.
 *
 * Plain functions of numbers, so each form is testable without a filter.  They replace, each
 * behind its own key of @c estimation.ambiguity_resolution (default off, identical when off):
 *
 *  - the pair-fraction cap (@c nl_max_per_pair_frac, 0.15 cycle) by @ref testPairsBySigma
 *    (key @c nl_pair_sigma_test);
 *  - the wide-lane code admission (@c |d| + 3 sigma_w <= wl_max_frac, 0.40 cycle) by
 *    @ref wlCodeAdmitsBySigma (key @c wl_admit_sigma_test).
 *
 * The scale is the receiver class's ratio of empirical to formal error, measured against the
 * later integers of each arc and used as max(ratio, 1): it corrects a formal sigma that is too
 * small and never claims more precision than the filter's own model.  The values come from the
 * configuration (@c nl_sigma_scale_by_receiver_class, @c wl_sigma_scale_by_receiver_class),
 * never from the code; a receiver without an entry is tested on its formal sigma (scale 1) and
 * the engine says so.  The thresholds are quantiles of the normal distribution for a stated
 * false-refusal rate per call (@c gate_alpha), not fixed fractions.
 */

#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief The upper quantile of the standard normal distribution: the z with P(Z > z) = @p p.
 *
 * Bisection on std::erfc to 1e-12 in z; exact enough for a threshold.
 *
 * @param p Upper-tail probability, in (0, 0.5].
 * @return z >= 0; 0 for @p p >= 0.5 and +inf for @p p <= 0.
 */
double normalUpperQuantile(double p);

/// The outcome of the narrow-lane pair test of one call (@ref testPairsBySigma).
struct PairSigmaTest {
    bool   refuse{ false };    ///< The largest statistic exceeds the threshold.
    double max_stat{ 0.0 };    ///< max_k |frac_k| / (scale * sigma_k) over the tested pairs.
    double threshold{ 0.0 };   ///< z = normalUpperQuantile(alpha_call / (2 n)).
    int    worst{ -1 };        ///< Index of the pair with the largest statistic; -1 when none was tested.
    int    no_scale{ 0 };      ///< Pairs without a positive finite sigma: not tested, counted.
};

/**
 * @brief The narrow-lane pair test in the fraction's own scale.
 *
 * Refuses the call when max_k |frac_k| / (scale * sigma_k) > z, with
 * z = normalUpperQuantile(alpha_call / (2 n)) over the call's n pairs: for a correct candidate
 * under the scaled model, the call is refused with probability about @p alpha_call.  A pair
 * whose sigma is not positive and finite has no scale and is not tested (counted in
 * PairSigmaTest::no_scale); a call with no tested pair is not refused.
 *
 * @param frac       Per pair, the distance of the float from the fixed integer [cycles].
 * @param sigma      Per pair, the formal sigma of the float without any error floor [cycles].
 * @param scale      The receiver class's error scale, >= 1.
 * @param alpha_call False-refusal rate per call, in (0, 1).
 * @return The verdict, the statistic and the threshold.
 */
PairSigmaTest testPairsBySigma(const std::vector<double>& frac, const std::vector<double>& sigma,
                               double scale, double alpha_call);

/**
 * @brief The wide-lane code admission in the fraction's own scale.
 *
 * Admits the nearest integer W0 of the float wide lane @p w when the code places it within
 * z scaled sigmas and puts the neighbour W1 at least z scaled sigmas away:
 * |d| <= z * scale * sigma_w and 1 - |d| >= z * scale * sigma_w, with d = w - W0 and
 * z = normalUpperQuantile(alpha / 2).  The second condition keeps what the fixed rule gave by
 * construction (|d| + 3 sigma_w <= 0.40 puts W1 more than 0.6 + 3 sigma_w away): the code
 * admits one integer only when it excludes the other.
 *
 * @param w       Float wide lane [cycles].
 * @param sigma_w Formal sigma of @p w [cycles].
 * @param scale   The receiver class's wide-lane error scale, >= 1.
 * @param alpha   False-refusal rate per row, in (0, 1).
 * @return true when the code admits W0; false when @p w or @p sigma_w is not finite or the
 *         sigma is not positive (no scale: no admission by the code).
 */
bool wlCodeAdmitsBySigma(double w, double sigma_w, double scale, double alpha);

/**
 * @brief The error scale of a receiver from a table keyed by receiver class.
 *
 * The class is the first word of the receiver type of the RINEX header (or the station
 * description of a stream), in upper case: "JAVAD TRE_3 DELTA" is class "JAVAD", "SEPT
 * POLARX5" is "SEPT".  The table's keys are compared in upper case.
 *
 * @param table         Class word to scale.
 * @param receiver_type The receiver type as the header gives it.
 * @return max(table value, 1) when the class has a finite positive entry; 0 when it has none
 *         (the caller then tests on the formal sigma, scale 1, and says so).
 */
double receiverClassScale(const std::map<std::string, double>& table, const std::string& receiver_type);

/// The class word of a receiver type (first word, upper case; empty for an empty type).
std::string receiverClassWord(const std::string& receiver_type);

/// Run counters of the fixing-gate forms (one line at run end when any form is armed).
struct FixingGateCounters {
    long long sigma_gate_passed{ 0 };      ///< Calls whose 3D position sigma exceeded max_position_sigma_m and went on to the search (success_rate_replaces_sigma_gate).
    long long ratio_over_old_bound{ 0 };   ///< Searches whose ratio exceeded ratio_upper_bound and went on to the next gates (no_ratio_upper_bound).
    long long pair_tests{ 0 };             ///< Calls tested by the pair form.
    long long pair_refused{ 0 };           ///< Calls the pair form refused.
    long long pair_refused_cap_admits{ 0 };   ///< ... of which the fixed cap would have admitted.
    long long pair_admitted_cap_refuses{ 0 }; ///< Calls the pair form admitted that the fixed cap would have refused.
    long long pair_no_scale{ 0 };          ///< Pairs without a scale (not tested).
    long long wl_tests{ 0 };               ///< Wide-lane rows tested by the admission form.
    long long wl_admitted_cap_refuses{ 0 };   ///< Rows the form admitted that the fixed rule would have refused.
    long long wl_refused_cap_admits{ 0 };     ///< Rows the form refused that the fixed rule would have admitted.
};

} // namespace GnssProcessor
