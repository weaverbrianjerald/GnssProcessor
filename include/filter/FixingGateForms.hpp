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

#include "config/GnssConfigTypes.hpp"   // CommonFractionScope, SmallCallScope

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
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

/// The floor of the pair test for settled arcs (@c nl_pair_test_floor_cyc, @c nl_pair_test_floor_min_age_s).
struct PairTestFloor {
    double cyc{ 0.0 };         ///< The floor [cycles]; 0: none.
    double min_age_s{ 600.0 }; ///< How long every arc of a pair must have stood for the pair to get it [s].
};

/// The narrow-lane pair test of one call with the floor for settled arcs (@ref testPairsWithFloor).
struct PairFloorTest {
    PairSigmaTest    plain;              ///< The test without the floor.
    PairSigmaTest    test;               ///< The test with it: the verdict in force.
    int              floored{ 0 };       ///< Pairs the floor applies to.
    std::vector<int> over;               ///< The pairs over the bound without the floor, by index.
    double           youngest_s{ 0.0 };  ///< The age of the youngest arc among those pairs [s].
    bool             young_over{ false };///< One of those pairs is under the age limit.

    /// The floor lets the call through: refused without it, not refused with it.
    bool admits() const { return plain.refuse && !test.refuse; }
};

/**
 * @brief The narrow-lane pair test with a floor on the sigma of the pairs whose arcs are settled.
 *
 * The formal sigma of an arc falls as if the phase errors of its epochs were independent.  Over an hour they are not
 * (multipath, troposphere): the float stays some hundredths of a cycle from its right integer while the sigma goes on
 * falling, and @ref testPairsBySigma refuses the pair for as long as it is up.  The floor is the part of the error that
 * does not average.  It is added to the variance a pair is tested on, (scale * sigma)^2 + floor^2: the class scale corrects
 * the formal sigma and does not multiply the floor.
 *
 * A pair under the age limit is tested exactly as without the floor.  Just after a slip the fraction may be that of a
 * wrong integer, still moving, and the sigma is wide enough for a floor to hide it.  Nor does the floor give a scale to a
 * pair that has none.
 *
 * @param frac       Per pair, the distance of the float from the fixed integer [cycles].
 * @param sigma      Per pair, the formal sigma of the float without any error floor [cycles].
 * @param age_s      Per pair, how long the youngest of its arcs has stood [s].
 * @param floor      The floor and its age limit; with a floor of 0 the two tests are one.
 * @param scale      The receiver class's error scale, >= 1.
 * @param alpha_call False-refusal rate per call, in (0, 1).
 * @return The test with the floor and without it.
 */
PairFloorTest testPairsWithFloor(const std::vector<double>& frac, const std::vector<double>& sigma,
                                 const std::vector<double>& age_s, const PairTestFloor& floor, double scale,
                                 double alpha_call);

/**
 * @brief The log-odds of a pair's nearest integer against the next one, given where its float sits:
 *        (1 - 2|f|) / (2 sigma^2), the log of exp((1 - 2|f|) / (2 sigma^2)) (a Gaussian float of sd sigma at
 *        distance |f| from its integer and 1 - |f| from the next).
 * @param frac  The float minus the fixed integer [cycles].
 * @param sigma The pair's stated sd [cycles]; not positive gives +infinity (no information to weigh).
 * @return The natural log of the odds.
 */
double pairIntegerLogOdds(double frac, double sigma);

/// The verdict of the per-pair odds gate (@ref testPairsByOdds).
struct PairOddsTest {
    int    worst{ -1 };       ///< The pair with the smallest odds; -1 for no pair.
    double min_log_odds{ 0.0 };   ///< Its log-odds.
    double log_level{ 0.0 };  ///< ln(1 / (1 - min_success_rate)): the level each pair must reach.
    bool   refuse{ false };   ///< The smallest odds fall below the level.
};

/**
 * @brief The per-pair odds gate (@c estimation.ambiguity_resolution.nl_pair_odds_gate): a fix whose whole set
 *        reaches the success-rate bar must also have each pair reach it, given where its float sits: odds of the
 *        nearest integer against the next of at least 1 / (1 - min_success_rate) (1e3 at a bar of 0.999).  The level
 *        follows the bar; it is not a constant of its own.
 * @param frac             Per pair, the float minus the fixed integer [cycles].
 * @param sigma            Per pair, its stated sd [cycles].
 * @param min_success_rate The fix's success-rate bar, in (0, 1).
 * @return The verdict and the worst pair.
 */
PairOddsTest testPairsByOdds(const std::vector<double>& frac, const std::vector<double>& sigma,
                             double min_success_rate);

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
 * @brief The probability that rounding a float wide lane to its nearest integer is wrong.
 *
 * For a Gaussian float @p w with the stated sigma @p sigma_w and a flat prior over the
 * integers, the posterior of integer k is proportional to phi((k - w) / sigma_w); with
 * W0 = round(w) and d = w - W0,
 *
 *     P_wrong = 1 - phi(d / sigma_w) / sum_k phi((k - d) / sigma_w)
 *             = S / (1 + S),  S = sum_{k != 0} exp(-(k^2 - 2 k d) / (2 sigma_w^2)),
 *
 * k over the integers relative to W0.  The second form keeps the tiny values exact (no
 * cancellation against 1).  The sum runs over |k| <= max(4, ceil(6 sigma_w) + 2), capped
 * at 200: beyond that every term is below 1e-300 of the k = 1 term or the float is so wide
 * that the probability is near 1 anyway.  Both neighbours (k = 1 and k = -1) and the next
 * ones (k = 2, k = -2) are always kept.
 *
 * @param w       Float wide lane [cycles].
 * @param sigma_w Its stated sigma [cycles] (from the full covariance: every state's
 *                variance that reaches the wide lane is in it).
 * @return The probability in [0, 1]; 1 when @p w or @p sigma_w is not finite or the sigma
 *         is not positive (nothing can be claimed).
 */
double wlRoundingFailureProbability(double w, double sigma_w);

/**
 * @brief The wide-lane code admission as a test with a level: the nearest integer W0 is
 *        admitted when the probability that rounding is wrong does not exceed @p alpha.
 *
 * Null hypothesis: W0 is the right integer.  The statistic is
 * @ref wlRoundingFailureProbability, so the neighbours' share of the posterior decides and no
 * second condition on W1 is needed.  The verdict is that of one epoch; the resolver requires
 * it to hold over @c wl_branch_persist_s with one integer before it admits (a guard against a
 * single-epoch excursion, not a multiplication of evidence: consecutive floats are
 * correlated in time).
 *
 * @param w       Float wide lane [cycles].
 * @param sigma_w Its stated sigma [cycles].
 * @param alpha   The level, in (0, 1): the resolver passes 1 - min_success_rate.
 * @return true when P_wrong <= @p alpha; false otherwise or for non-finite input.
 */
bool wlCodeAdmitsByRounding(double w, double sigma_w, double alpha);

/**
 * @brief Half the gap between the narrow-lane fractions that two neighbouring wide lanes of a signal pair leave.
 *
 * On the ionosphere-free row one cycle of wide lane moves the float N_1 by s = f2 / (f1 - f2) cycles, f1 > f2, so its
 * fraction moves by |s - round(s)|, the gap.  A phase within half of it of an integer speaks for one of the two wide
 * lanes; a small gap leaves the phase the same on both.  GPS L1/L2 0.235, Galileo E1/E5a 0.026, BeiDou B1I/B3I 0.168.
 *
 * @param f_a One carrier frequency of the pair, in any unit.
 * @param f_b The other, in the same unit; the order does not matter.
 * @return Half the gap [cycles], in [0, 0.25]; 0 for equal or non-positive frequencies.
 */
double wlPhaseHalfGap(double f_a, double f_b);

/**
 * @brief Whether the narrow-lane phase of a signal pair can contradict a wrong wide lane at all.
 *
 * The wide-lane decision (@c decideWlBranch) calls the phase decisive at |r| + 3 sigma_n <= half the gap, and sigma_n is
 * never under the error floor of the N_1 search, so half a gap of 3 floors or less is never decisive, however long the
 * arc.  On such a pair a wide lane the code admitted wrongly stands until the code itself says otherwise.
 *
 * @param f_a, f_b           The pair's carrier frequencies (@ref wlPhaseHalfGap).
 * @param nl_sigma_floor_cyc The error floor [cycles] (@c estimation.ambiguity_resolution.nl_sigma_floor_cyc).
 * @return true when half the gap exceeds 3 floors.
 */
bool wlPhaseDecidable(double f_a, double f_b, double nl_sigma_floor_cyc);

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

/**
 * @brief The upper quantile of Student's t distribution: the t with P(T > t) = @p p for
 *        @p nu degrees of freedom.
 *
 * Bisection on the tail 0.5 * I_{nu / (nu + t^2)}(nu / 2, 1 / 2) (the regularized incomplete
 * beta function, by its continued fraction) to 1e-10 in t.
 *
 * @param p  Upper-tail probability, in (0, 0.5].
 * @param nu Degrees of freedom, >= 1.
 * @return t >= 0; 0 for @p p >= 0.5; +inf for @p p <= 0 or @p nu < 1.
 */
double studentUpperQuantile(double p, int nu);

/**
 * @brief The upper tail of Student's t distribution, P(T > t) for @p nu degrees of freedom: what
 *        @ref studentUpperQuantile inverts.
 *
 * @param t  The statistic, >= 0.
 * @param nu Degrees of freedom, >= 1.
 * @return The probability: 0.5 at @p t = 0, 0 at an infinite one.
 */
double studentUpperTail(double t, int nu);

/**
 * @brief Fisher's rule: how likely independent tests are to come out as extreme together as they did, when the null of
 *        every one of them holds.
 *
 * With G probabilities p_g, X = -2 sum ln p_g is then chi-square with 2 G degrees of freedom; the result is its upper
 * tail, e^(-X/2) sum_{i < G} (X/2)^i / i!.  One probability is returned as it is.
 *
 * @param p The probabilities of the tests.
 * @return The combined probability; 1 without a test, 0 when one of them is 0.
 */
double fisherCombinedProbability(const std::vector<double>& p);

/// A pair whose formal narrow-lane sigma is at most this is already held under the
/// pseudo-observation [cycles]: the settle and common-fraction conditions test only the
/// call's new arcs, above it.  With nl_pair_held_through_reference the resolver hands a pair it holds
/// over as variance 0, also where a change of reference satellite has carried its sigma above this bound.
inline constexpr double kPairNewArcSigmaCyc = 0.01;

/// The settle condition looks back at most this many consecutive calls of a pair's run
/// (ten minutes at 30 s): long enough to see a float that drifts by a tenth of a cycle over
/// several minutes, short enough that the nested-estimate variance still falls.
inline constexpr int kPairSettleWindowCalls = 20;

/// The level of the settle and common-fraction conditions: one call in a hundred that should
/// have fixed waits.  A wait costs a fix one or more epochs later (the median gain of the pair
/// form in settled error is about 1 cm); a wrong hold cost 10 to 50 cm for an hour on the 2026
/// field starts.  The ring fix's settle test uses the same level (kRingFixSettleAlpha).
inline constexpr double kPairConditionAlpha = 0.01;

/// The outcome of the settle condition on one call (@ref testPairsSettled).
struct PairSettleTest {
    bool   refuse{ false };      ///< A new arc moved more than its nested variance allows, or has no run yet.
    double max_stat{ 0.0 };      ///< max_k |s_k| over the measured new arcs.
    double threshold{ 0.0 };     ///< z = normalUpperQuantile(alpha / (2 m)) over the m measured arcs.
    int    worst{ -1 };          ///< Index of the arc with the largest |s|; -1 when none was measured.
    int    measured{ 0 };        ///< New arcs with a run and a falling variance.
    int    unmeasured{ 0 };      ///< New arcs without one (a first call, the call after a release).
};

/**
 * @brief The settle condition: no decision on a float that has not been seen to stay.
 *
 * For each new arc k (formal sigma above kPairNewArcSigmaCyc), the change of its float over its
 * current run against what two nested estimates of one constant allow,
 * s_k = (y_k - y0_k) / sqrt(q0_k - q_k), with (y0, q0) the float and formal variance at the run's
 * first call (at most kPairSettleWindowCalls back) and (y, q) now.  The call is refused when an
 * arc has no measure (no earlier call in its run, or a variance that did not fall: a new arc or
 * the call right after a release) or when max_k |s_k| > normalUpperQuantile(alpha / (2 m)) over
 * the m measured arcs.  The network's ring fix has the same test before its decisions
 * (network.ring_fix.settle_test).
 *
 * @param y       Per pair, the float now [cycles].
 * @param q       Per pair, the formal variance now, before any floor [cycles^2].
 * @param y0      Per pair, the float at its run's first call [cycles] (ignored without a run).
 * @param q0      Per pair, the formal variance then [cycles^2].
 * @param has_run Per pair, whether an earlier call of its run exists.
 * @param alpha   False-refusal rate per call, in (0, 1).
 * @return The verdict and its statistic; a call without a new arc is not refused.
 */
PairSettleTest testPairsSettled(const std::vector<double>& y, const std::vector<double>& q,
                                const std::vector<double>& y0, const std::vector<double>& q0,
                                const std::vector<bool>& has_run, double alpha);

/// The wide-lane settle test compares with an earlier epoch only when that epoch's variance was at least this many
/// times the present one: between two nearly equal variances the change allowed is near zero and the comparison no
/// measure.  Measured on the rounding test's pair-epochs of 2026-12-06: the test keeps 92 % of them at 1.05, 97 % at
/// 1.25 and 99 % at 1.5, and at 1.5 one of the two wrong holds it was built for passes at one epoch.
inline constexpr double kWlSettleVarianceRatio = 1.25;

/// A wide lane unseen for longer than this starts a new history in the settle test [s].
inline constexpr double kWlSettleMaxGapS = 120.0;

/// One epoch of a wide lane's float.
struct WlFloatSample {
    double w{ 0.0 };     ///< The float [cycles].
    double var{ 0.0 };   ///< Its stated variance [cycles^2].
};

/// The outcome of the wide-lane settle test at one epoch (@ref testWideLaneSettled).
struct WlSettleTest {
    bool   refuse{ false };      ///< The float moved more than its falling variance allows.
    double max_stat{ 0.0 };      ///< The largest statistic over the comparable earlier epochs; 0 without one.
    int    measured{ 0 };        ///< Earlier epochs it could be compared with; without one the pair passes.
};

/**
 * @brief Whether a wide lane's float has settled: its change since each earlier epoch against what two nested
 *        estimates of one constant allow.
 *
 * Against every earlier epoch whose variance was at least @ref kWlSettleVarianceRatio times the present one,
 * s = |w - w_then| / sqrt(var_then - var).  The pair is refused when one s exceeds normalUpperQuantile(alpha / 2).
 * Every earlier epoch is read, where @ref testPairsSettled reads the oldest alone: a float that drifts out and back
 * shows no change against the oldest.
 *
 * @param earlier The pair's earlier floats, in any order.
 * @param now     Its float at this epoch.
 * @param alpha   The level of one comparison, in (0, 1).
 * @return The verdict and its statistic.
 */
WlSettleTest testWideLaneSettled(const std::deque<WlFloatSample>& earlier, const WlFloatSample& now, double alpha);

/// New arcs the common-fraction condition needs: with two, the spread has one degree of freedom and Student's
/// critical value at 0.01 is 63.7, so the test could refuse nothing a call brings.
inline constexpr int kPairCommonMinArcs = 3;

/// The small-call rule's level on the log-odds of the nearest integer against the next one: ln 1e6, the ring
/// fix's level (kRingFixMinLogOdds), so that the user and the network decide a lone link alike.  On a formal sigma
/// optimistic by a factor 2 it still asks odds of about 30 to 1.
inline constexpr double kPairSmallCallMinLogOdds = 13.815510557964274;

/// The outcome of the small-call rule on one call (@ref testPairsSmallCallOdds).
struct PairSmallCallTest {
    bool   applies{ false };     ///< The call has new arcs, fewer than kPairCommonMinArcs.
    bool   refuse{ false };      ///< A new arc's log-odds is under kPairSmallCallMinLogOdds.
    double min_log_odds{ 0.0 };  ///< The smallest (1 - 2|f|) / (2 sigma^2) over the new arcs.
    int    n{ 0 };               ///< New arcs.
};

/**
 * @brief The small-call rule: where a call has too few new arcs for the common-fraction test, each new arc must tell
 *        its nearest integer from the next one.
 *
 * Over the new arcs (formal sigma above kPairNewArcSigmaCyc) of the pairs given: when there are 1 to
 * kPairCommonMinArcs - 1 of them, the call is refused if any arc's log-odds of the nearest integer against the next
 * one, (1 - 2|f|) / (2 sigma^2) (the ring fix's reading, ringFixCascadeGate), is under kPairSmallCallMinLogOdds.
 * More new arcs, or none, are not tested.  The pairs are those of one pivot: a call of several pivot groups goes
 * through @ref testGroupsSmallCallOdds.
 *
 * @param frac  Per pair, the signed fraction [cycles].
 * @param sigma Per pair, the formal sigma before any floor [cycles].
 * @return The verdict and the smallest log-odds.
 */
PairSmallCallTest testPairsSmallCallOdds(const std::vector<double>& frac, const std::vector<double>& sigma);

/// The outcome of the common-fraction condition on one call (@ref testPairsCommonFraction).
struct PairCommonTest {
    bool   refuse{ false };      ///< The fractions share a common part: the pivot's own ambiguity is off.
    double stat{ 0.0 };          ///< |mean| / (sd / sqrt(n)) of the new arcs' signed fractions.
    double threshold{ 0.0 };     ///< studentUpperQuantile(alpha / 2, n - 1).
    int    n{ 0 };               ///< New arcs tested (the test needs 3).
};

/**
 * @brief The common-fraction condition: a part common to every pair of one pivot is the pivot's own
 *        ambiguity off, not the pairs'.
 *
 * Over the new arcs (formal sigma above kPairNewArcSigmaCyc) of the pairs given, the signed fractions f_k
 * (float minus candidate integer) give t = |mean| / (sd / sqrt(n)); the call is refused when
 * t > studentUpperQuantile(alpha / 2, n - 1).  Fewer than 3 new arcs: not tested.  The pairs are those of one
 * pivot: a call of several pivot groups goes through @ref testGroupsCommonFraction.
 *
 * @param frac  Per pair, the signed fraction [cycles].
 * @param sigma Per pair, the formal sigma before any floor [cycles] (selects the new arcs).
 * @param alpha False-refusal rate per call, in (0, 1).
 * @return The verdict and its statistic.
 */
PairCommonTest testPairsCommonFraction(const std::vector<double>& frac, const std::vector<double>& sigma,
                                       double alpha);

/**
 * @brief The pivot of a narrow-lane pair: the satellite it is differenced against, on the pair's two signals.
 *
 * Each constellation and signal pair has its own reference satellite, so an error of the reference's ambiguity is
 * common to the pairs with this identity and to no other pair of the call.
 */
struct PairPivot {
    std::string sat_ref;   ///< The reference satellite.
    std::string sig_hi;    ///< The higher-frequency signal.
    std::string sig_lo;    ///< The lower-frequency signal.
};

/**
 * @brief Equality of two pivots.
 * @param a First pivot.
 * @param b Second pivot.
 * @return True when the reference satellite and both signals are equal.
 */
inline bool operator==(const PairPivot& a, const PairPivot& b) {
    return a.sat_ref == b.sat_ref && a.sig_hi == b.sig_hi && a.sig_lo == b.sig_lo;
}

/// One pivot group of a call: the pairs that share a pivot, in the call's order (@ref groupPairsByPivot).
struct PairGroup {
    PairPivot           pivot;   ///< What the group's pairs share.
    std::vector<double> frac;    ///< Per pair, the signed fraction [cycles].
    std::vector<double> sigma;   ///< Per pair, the formal sigma before any floor [cycles].
    std::vector<std::size_t> place;   ///< Per pair, its place in the call.
};

/**
 * @brief The pivot groups of a call, in the order of their first pair; each group keeps its pairs in the call's order.
 *
 * A call of one pivot gives one group that holds the input unchanged.
 *
 * @param frac  Per pair, the signed fraction [cycles].
 * @param sigma Per pair, the formal sigma before any floor [cycles].
 * @param pivot Per pair, its pivot (as long as the two others; a surplus entry of any of the three is ignored).
 * @return The groups; empty for an empty call.
 */
std::vector<PairGroup> groupPairsByPivot(const std::vector<double>& frac, const std::vector<double>& sigma,
                                         const std::vector<PairPivot>& pivot);

/// The outcome of the common-fraction condition on one call (@ref testGroupsCommonFraction, @ref testCommonFraction).
struct GroupsCommonTest {
    bool           refuse{ false };         ///< The call is refused: by a group, or by the groups together (the Fisher scope).
    int            tested{ 0 };             ///< G: groups with kPairCommonMinArcs new arcs or more (the call scope: the call, as one group).
    int            refused{ 0 };            ///< Tested groups above their threshold (pivot events).
    PairCommonTest worst;                   ///< The group with the largest statistic over its threshold; the group itself on a one-group call; the whole call in the call scope.
    std::vector<PairCommonTest> by_group;   ///< Per group, in the order of the groups (in every scope).
    double         joint_p{ 1.0 };          ///< The tested groups' probabilities combined (the Fisher scope, two tested groups or more; else 1).
    double         joint_level{ 0.0 };      ///< What @c joint_p is refused under; 0 where it was not formed.
};

/**
 * @brief The common-fraction condition of a call, one test per pivot group (@ref testPairsCommonFraction).
 *
 * A pivot's offset reaches its own group only.  Pooled with the pairs of another pivot it is diluted: the other
 * group's fractions pull the mean towards zero and widen the spread, and two opposite offsets cancel.
 *
 *  - Statistic: t_g = |mean| / (sd / sqrt(n_g)) over the signed fractions of the n_g new arcs of group g, for each
 *    group with n_g >= kPairCommonMinArcs.
 *  - Null distribution: no pivot offset, the group's fractions independent with mean zero and one variance; t_g is then
 *    |T|, T Student's t with n_g - 1 degrees of freedom.  An error that the reference's float shares with every pair of
 *    its group is an offset in this sense.
 *  - Level: with G groups tested, each at alpha / G, so its threshold is studentUpperQuantile(alpha / (2 G), n_g - 1).
 *    The call is refused when any group is; under the null that has probability at most alpha, whatever the dependence
 *    between the groups.
 *
 * With one group this is testPairsCommonFraction on the whole call at @p alpha.
 *
 * @param groups The call's pivot groups (@ref groupPairsByPivot).
 * @param alpha  False-refusal rate per call, in (0, 1).
 * @return The verdict, the group counts and each group's outcome.
 */
GroupsCommonTest testGroupsCommonFraction(const std::vector<PairGroup>& groups, double alpha);

/**
 * @brief The common-fraction condition of a call in one of its three scopes
 *        (@c estimation.ambiguity_resolution.nl_pair_common_scope).
 *
 *  - @c Group: each pivot group by itself (@ref testGroupsCommonFraction).
 *    Null: this group has no offset.  It answers to a wrong pivot, which shifts its own group and no other.
 *    Level: alpha over the call's G tested groups, alpha / G each.
 *  - @c Call: the new arcs of the whole call as one group (@ref testPairsCommonFraction).
 *    Null: the call has no offset common to all of its arcs.  It answers to a shift of one sign and about one size in
 *    every group; two groups shifted apart cancel, and one shifted group is diluted by the others.
 *    Level: alpha.
 *  - @c Fisher: two parts, either of which refuses.  The first is @c Group, unchanged.  The second is read with two
 *    tested groups or more: p_g = P(|T| > t_g) of each, combined (@ref fisherCombinedProbability), refused under
 *    alpha / G, the level of one group.
 *    Null of the second part: no group has an offset.  It answers to a bias of the float itself (position, wet delay),
 *    which shifts every group at once and each perhaps too little to convict it alone.  The p_g are two-sided, so the
 *    groups may be shifted in different directions.
 *    Level of the two together: at most alpha (1 + 1 / G), 0.015 on two groups at alpha = 0.01.  For independent groups it
 *    is 0.0113 there, because a call the second part refuses is often one the first refuses too.  The second part's share
 *    rests on that independence; the groups of one call share the receiver's position and wet delay, so a float wrong
 *    within its own sigma reaches both, and the share is larger than that then.
 *
 * A call of one group reads the same in all three, and so does a call with no group of kPairCommonMinArcs new arcs in
 * @c Group and in @c Fisher.
 *
 * @param scope  The scope.
 * @param groups The call's pivot groups (@ref groupPairsByPivot).
 * @param alpha  The level above, in (0, 1).
 * @return The verdict, the counts and each group's outcome.
 */
GroupsCommonTest testCommonFraction(CommonFractionScope scope, const std::vector<PairGroup>& groups, double alpha);

/// The name of a scope of the common-fraction condition, as the configuration spells it.
const char* commonFractionScopeName(CommonFractionScope scope);

/// A new arc of a small group as the conditional scope reads it: given the integers of the other groups' new arcs.
struct ArcGivenOthers {
    std::size_t place{ 0 };       ///< The pair's place in the call.
    double      frac{ 0.0 };      ///< Its signed fraction, given those integers [cycles].
    double      sigma{ 0.0 };     ///< Its sigma, given those integers [cycles].
    double      log_odds{ 0.0 };  ///< (1 - 2|frac|) / (2 sigma^2).

    /// |frac| over sigma: how well the fraction fits, which the odds do not say.
    double overSigma() const { return std::abs(frac) / sigma; }
};

/// The run-end line counts the arcs of admitted calls whose fraction given the others' integers is over this many of its
/// sigmas (two-sided probability 1e-3).  A count only: it refuses nothing.
inline constexpr double kGivenArcFarSigma = 3.3;

/// The outcome of the small-call rule on one call (@ref testGroupsSmallCallOdds, @ref testSmallCallOdds).
struct GroupsSmallCallTest {
    bool              refuse{ false };         ///< A group refuses, so the call is refused.
    int               tested{ 0 };             ///< Groups the rule applies to: 1 to kPairCommonMinArcs - 1 new arcs (the call scope: the call, as one group).
    int               refused{ 0 };            ///< ... with a new arc under the level, or over the bound on its fit.
    int               refused_fit{ 0 };        ///< ... of which by the bound alone: every arc's odds are at the level.
    PairSmallCallTest worst;                   ///< The group with the smallest log-odds among those the rule applies to; the group itself on a one-group call.
    std::vector<PairSmallCallTest> by_group;   ///< Per group, in the order of the groups; empty in the call scope.
    std::vector<ArcGivenOthers>    given;      ///< The arcs read given the other groups' integers (the conditional scope only).
};

/**
 * @brief The small-call rule of a call, one test per pivot group (@ref testPairsSmallCallOdds).
 *
 * The rule stands in where the common-fraction test has too few new arcs, and that count is a group's: a group of one
 * or two new arcs is tested here however many new arcs the other groups bring.  The level is the log-odds of each arc
 * (kPairSmallCallMinLogOdds), so it does not depend on the number of groups.
 *
 * @param groups The call's pivot groups (@ref groupPairsByPivot).
 * @return The verdict, the group counts and each group's outcome.
 */
GroupsSmallCallTest testGroupsSmallCallOdds(const std::vector<PairGroup>& groups);

/**
 * @brief The small-call rule of a call in one of its three scopes
 *        (@c estimation.ambiguity_resolution.nl_pair_small_call_scope).
 *
 * The level is ln 1e6 per arc in all three; they differ in which arcs make a small set and in what an arc's odds are
 * read from.
 *
 *  - @c Group: each pivot group by itself (@ref testGroupsSmallCallOdds).
 *  - @c Call: the new arcs of the whole call together (@ref testPairsSmallCallOdds), so a call of three new arcs or more
 *    is not tested, whichever groups they are in.
 *  - @c Conditional: each pivot group by itself, but a small group in a call that also has new arcs in other groups is
 *    read given the integers of those.
 *
 * What is conditioned on what.  A narrow-lane float is uncertain mostly through the receiver's position and wet delay,
 * which every arc of the call shares: its own sigma is wide although the arcs agree closely with one another.  When the
 * search decides a call, it decides all of its arcs at once.  So the new arcs of the other groups are taken as known, at
 * the integers the search chose for them, and for an arc of the small group the question is what is left: its fraction
 * less the part that follows from the others' fractions, f_g - Q_go Q_oo^-1 f_o, and its variance less the part they
 * explain, Q_gg - Q_go Q_oo^-1 Q_og.  Q is the covariance the search ran on, with its error floor.
 *
 * Two kinds of arc are not conditioned on.  The held ones: what they say is already in the floats and in Q.  And the
 * other arc of the same small group: an offset of the group's reference satellite is in both, so given the one the other
 * would look settled however wrong the two are, and that offset is what the rule is there to catch.
 *
 * Odds and fit.  The odds say which of two integers is the nearer, not whether the fraction fits its sigma: at a sigma of
 * 0.02 cycle given the others they reach the level up to a fraction of 0.494, which is 25 sigmas.  With @p given_max_sigma
 * above 0 the conditional scope refuses besides an arc, read given the others, whose |frac| / sigma is over it.
 *
 * A one-group call, and a small group whose call has no new arc in another group, read the same in @c Group and in
 * @c Conditional; a one-group call reads the same in all three.  Where Q does not cover the call, or leaves no positive
 * variance, the group is read as in @c Group.
 *
 * @param scope  The scope.
 * @param groups The call's pivot groups (@ref groupPairsByPivot).
 * @param Q      The covariance the search ran on, in the order of the call [cycles^2] (read in @c Conditional only).
 * @param given_max_sigma The bound on |frac| / sigma of an arc read given the others (@c Conditional only); 0: no bound
 *        (@c estimation.ambiguity_resolution.nl_pair_small_call_given_max_sigma).
 * @return The verdict, the counts and, in @c Conditional, the arcs read given the others.
 */
GroupsSmallCallTest testSmallCallOdds(SmallCallScope scope, const std::vector<PairGroup>& groups,
                                      const Eigen::MatrixXd& Q, double given_max_sigma = 0.0);

/**
 * @brief The configuration's name of a scope of the small-call rule.
 * @param scope The scope.
 * @return "group", "call" or "conditional".
 */
const char* smallCallScopeName(SmallCallScope scope);

/**
 * @brief The log-odds of a search's best integer candidate against its second, (s2 - s1) / 2.
 *
 * s1 and s2 are the two smallest squared norms (y - a)^T Q^-1 (y - a) of the integer search; under the Gaussian model
 * the best candidate's likelihood is e^((s2 - s1) / 2) times the second's.  The ratio test reads the same two numbers
 * as s2 / s1, which has no stated level and no scale.
 *
 * @param s1 The best candidate's squared norm.
 * @param s2 The second candidate's squared norm.
 * @return (s2 - s1) / 2; -inf when either is not finite.
 */
double searchLogOdds(double s1, double s2);

/// The outcome of the extra-wide-lane decision of one call (@ref decideExtraWideLaneCall).
struct ExtraWideLaneCall {
    bool   admit{ false };          ///< Every test passed and the call has a row.
    int    n{ 0 };                  ///< Rows of the call (extra-wide lanes not yet held).
    bool   fit_refuses{ false };    ///< max |f| / sigma above z(alpha / (2 n)).
    bool   odds_refuse{ false };    ///< A row's log-odds of its nearest integer against the next under ln 1e6.
    bool   settle_refuses{ false }; ///< A row still moving, or without a run (@ref testPairsSettled).
    bool   common_refuses{ false }; ///< A part common to every row (@ref testPairsCommonFraction).
    double max_fit{ 0.0 };          ///< max |f| / sigma.
    double min_log_odds{ 0.0 };     ///< min (1 - 2|f|) / (2 sigma^2).
};

/**
 * @brief The decision of one call of extra-wide lanes (the L2/L5 lane of GPS, 5.86 m) by the pair form's four tests.
 *
 * Each row is a float extra-wide lane e_k = n_lo - n_x with formal sigma s_k; f_k = e_k - round(e_k).  The call is
 * admitted only when (1) the fit max_k |f_k| / s_k <= normalUpperQuantile(alpha / (2 n)), (2) every row's log-odds of its
 * nearest integer against the next, (1 - 2|f_k|) / (2 s_k^2), reaches kPairSmallCallMinLogOdds (the ring fix's level),
 * (3) the settle test passes on the rows' runs (@ref testPairsSettled at kPairConditionAlpha: a row without a run waits)
 * and (4) the common-fraction test passes (@ref testPairsCommonFraction at kPairConditionAlpha, three rows or more).
 * The whole call is decided, never a subset.
 *
 * @param e        Per row, the float extra-wide lane [cycles].
 * @param sigma    Per row, its formal sigma [cycles].
 * @param e0       Per row, the float at its run's first call [cycles].
 * @param q0       Per row, the formal variance then [cycles^2].
 * @param has_run  Per row, whether an earlier call of its run exists.
 * @param alpha    The fit's false-refusal rate per call (gate_alpha).
 * @return The verdict and its statistics; a call without rows is not admitted.
 */
ExtraWideLaneCall decideExtraWideLaneCall(const std::vector<double>& e, const std::vector<double>& sigma,
                                          const std::vector<double>& e0, const std::vector<double>& q0,
                                          const std::vector<bool>& has_run, double alpha);

/// One held extra-wide lane between two satellites on two signals (@ref rekeyExtraWideLanes).
struct HeldLane {
    std::string sat_i, sat_ref;   ///< The satellite pair: the lane is n_lo - n_x of sat_i minus that of sat_ref.
    std::string sig_lo, sig_x;    ///< The lower primary signal and the extra signal.
    long        ewl{ 0 };         ///< The held integer [cycles].
    std::string via_ref;          ///< In a returned row: the old reference its integer came through.
};

/**
 * @brief The held extra-wide lanes carried over to a new AR reference satellite.
 *
 * Extra-wide lanes are single differences against the reference of the epoch, so a change of reference turns every
 * held lane into a row the epoch no longer forms.  For each wanted row (i, n) on the same two signals, a held lane
 * (i, o) and the held lane of the new reference (n, o) against a common old reference o give
 * E(i, n) = E(i, o) - E(n, o); the old reference's own row (o, n) takes -E(n, o).  A row with no such pair is not
 * returned (it is decided afresh).  A returned row names the old reference in @c via_ref.
 *
 * @param held   The lanes held before the change.
 * @param wanted The rows of this epoch (their @c ewl is ignored).
 * @return The wanted rows that inherit an integer, with it set.
 */
std::vector<HeldLane> rekeyExtraWideLanes(const std::vector<HeldLane>& held, const std::vector<HeldLane>& wanted);

/// What a condition with scopes says, in each of them, of the calls of more than one pivot group; whichever is in force.
struct PairScopeCounts {
    /// The counts of one scope.
    struct InScope {
        long long tested{ 0 };             ///< Calls the condition applies to in this scope.
        long long refused{ 0 };            ///< ... of which refused.
    };
    std::array<InScope, 3> by_scope{};     ///< In the order of the scopes; the first is "group".
    long long admits{ 0 };                 ///< Calls the scope in force admits and the group scope refuses.
    long long refuses{ 0 };                ///< Calls the scope in force refuses and the group scope admits.
};

/// The upper ends [s] of the age bands in which PairFloorCounts::admitted counts the calls; the last band has none.
inline constexpr std::array<double, 4> kPairFloorAgeBandsS{ 600.0, 1800.0, 3600.0, 7200.0 };

/// What the floor of the pair test did (@ref testPairsWithFloor), over the calls the test refuses without it.
struct PairFloorCounts {
    std::array<long long, kPairFloorAgeBandsS.size() + 1> admitted{};  ///< Let through, by PairFloorTest::youngest_s.
    long long passed{ 0 };         ///< ... of which every later gate admitted too.
    long long refused_young{ 0 };  ///< Still refused: a pair over the bound is under the age limit.
    long long refused_old{ 0 };    ///< Still refused, by pairs that have the floor.

    /// Counts one call.
    void note(const PairFloorTest& t);
    /// The run-end clause; empty without a floor.
    std::string clause(const PairTestFloor& floor) const;
};

/// Run counters of the fixing-gate forms (one line at run end when any form is armed).
struct FixingGateCounters {
    long long sigma_gate_passed{ 0 };      ///< Calls whose 3D position sigma exceeded max_position_sigma_m and went on to the search (success_rate_replaces_sigma_gate).
    long long ratio_over_old_bound{ 0 };   ///< Searches whose ratio exceeded ratio_upper_bound and went on to the next gates (no_ratio_upper_bound).
    long long pair_tests{ 0 };             ///< Calls tested by the pair form.
    long long pair_refused{ 0 };           ///< Calls the pair form refused.
    long long pair_refused_cap_admits{ 0 };   ///< ... of which the fixed cap would have admitted.
    long long pair_admitted_cap_refuses{ 0 }; ///< Calls the pair form admitted that the fixed cap would have refused.
    long long pair_no_scale{ 0 };          ///< Pairs without a scale (not tested).
    PairFloorCounts pair_floor;            ///< The pair test's floor for settled arcs (nl_pair_test_floor_cyc).
    long long wl_tests{ 0 };               ///< Wide-lane rows tested by the admission form.
    long long wl_admitted_cap_refuses{ 0 };   ///< Rows the form admitted that the fixed rule would have refused.
    long long wl_refused_cap_admits{ 0 };     ///< Rows the form refused that the fixed rule would have admitted.
    long long settle_tests{ 0 };           ///< Calls the fit admitted that the settle condition tested.
    long long settle_refused{ 0 };         ///< ... refused: an arc still moving.
    long long settle_refused_no_run{ 0 };  ///< ... refused: an arc with no run yet (first call, or after a release).
    long long settle_refused_cap_admits{ 0 }; ///< Settle refusals of calls the fixed cap would have admitted.
    long long common_tests{ 0 };           ///< Calls the common-fraction condition tested (3 new arcs or more).
    long long common_refused{ 0 };         ///< ... refused (pivot events).
    long long common_refused_cap_admits{ 0 }; ///< Common refusals of calls the fixed cap would have admitted.
    long long small_tests{ 0 };            ///< Calls with fewer new arcs than the common test needs, tested by the small-call rule.
    long long small_refused{ 0 };          ///< ... refused: a new arc that cannot tell its integer from the next.
    long long small_refused_cap_admits{ 0 };  ///< Small-call refusals of calls the fixed cap would have admitted.
    long long odds_tests{ 0 };             ///< Fixes the per-pair odds gate tested (nl_pair_odds_gate).
    long long odds_refused{ 0 };           ///< ... refused: a pair under 1 / (1 - min_success_rate).
    long long group_calls{ 0 };            ///< Calls with more than one pivot group that the common-fraction or small-call condition tested; the four counts below are over these calls.
    long long group_common_tests{ 0 };     ///< ... their groups the common-fraction condition tested.
    long long group_common_refused{ 0 };   ///< ... of which refused (pivot events).
    long long group_small_tests{ 0 };      ///< ... their groups the small-call rule tested.
    long long group_small_refused{ 0 };    ///< ... of which refused.
    long long held_over_bound{ 0 };        ///< Pair-epochs the pair conditions read as held above kPairNewArcSigmaCyc: holds carried through a change of reference satellite (nl_pair_held_through_reference).
    PairScopeCounts common_scopes;         ///< The common-fraction condition's scopes (kCommonFractionScopes).
    PairScopeCounts small_scopes;          ///< The small-call rule's scopes (kSmallCallScopes).
    long long given_arcs{ 0 };             ///< Arcs the conditional scope reads given the others' integers, in calls the pair conditions admit; whichever scope is in force.
    long long given_arcs_far{ 0 };         ///< ... of which over kGivenArcFarSigma of their sigmas.
    long long given_fit_refused{ 0 };      ///< Calls the bound on that fit refuses whose odds the small-call rule admits (nl_pair_small_call_given_max_sigma).
};

} // namespace GnssProcessor
