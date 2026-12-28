/**
 * @file AmbiguityResolver.hpp
 * @brief LAMBDA/MLAMBDA integer ambiguity resolution for PPP-RTK.
 *
 * Implements the Modified LAMBDA (MLAMBDA) method for integer least-squares
 * estimation of carrier-phase ambiguities.  The resolver operates on the
 * between-satellite single-difference (SD) ambiguity sub-vector extracted
 * from the Kalman filter state, resolves integer values, and optionally
 * constrains the float solution via a fix-and-hold pseudo-observation update.
 *
 * References:
 *   [1] P.J.G. Teunissen, "The least-squares ambiguity decorrelation
 *       adjustment: a method for fast GPS ambiguity estimation",
 *       J. Geodesy, 70, 65-82, 1995.
 *   [2] X.-W. Chang, X. Yang, T. Zhou, "MLAMBDA: A modified LAMBDA method
 *       for integer least-squares estimation", J. Geodesy, 79, 552-565, 2005.
 */
#pragma once

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "filter/StateManager.hpp"
#include "common/PppTypes.hpp"
#include "filter/AmbiguityResolverStages.hpp"
#include "filter/FixingGateForms.hpp"
#include "filter/WlReceiverScale.hpp"
#include <Eigen/Dense>
#include <array>
#include <cstdint>
#include <deque>
#include <limits>
#include <utility>
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <set>

namespace GnssProcessor {

struct HeldMemory;   // filter/HeldMemory.hpp: the detached hold's memory

/**
 * @brief Quality of one MW-resolved wide-lane arc, as consumed by the WL-only
 *        acceptance gate (@ref AmbiguityResolverConfig::wl_only_ffr).
 *
 * Mirrors @c MwSlipDetector::WlLockQuality without coupling this header to the
 * detector; the caller converts.  @c count travels with σ because a 2-sample arc
 * whose samples happen to agree reports σ ≈ 0, i.e. a success rate of ≈ 1 on one
 * degree of freedom.
 */
struct WlArcQuality {
    double      sigma_cycles{ 0.0 };   ///< σ of the MW arc mean (cycles).
    std::size_t count{ 0 };            ///< Welford sample count backing that σ.
    bool        exact{ false };        ///< SD-vs-self pivot: 0 cycles by construction, no uncertainty.
};

/**
 * @brief Result of an integer ambiguity resolution attempt.
 */
struct AmbiguityResolution {
    bool success{ false };             ///< True if ambiguities were successfully fixed.
    /// True when @ref fixed_state and @ref fixed_covariance hold a state the caller installs although nothing was
    /// fixed in the narrow lane (the extra-wide lanes held first, ewl_decided_first).
    bool state_written{ false };
    /// Ratio test value (s2/s1).  Higher = more confident.
    /// @warning `+inf` is a sentinel meaning "no LAMBDA ratio test ran".  The WL-only
    /// and MW-WL-constraint paths set it, because they fix by applying MW integers
    /// directly.  It is not a large ratio and must not be graded as one; an ungated
    /// 35 m wrong fix passed review that way (`docs/record/SPEC_clock_temporal_anchor.md`
    /// §8.11).  Grade those fixes on @ref p_succ, and see
    /// @ref AmbiguityResolverConfig::wl_only_ffr.
    double ratio{ 0.0 };
    int num_fixed{ 0 };                ///< Number of SD ambiguities fixed.
    int num_candidates{ 0 };           ///< Number of SD ambiguity candidates.
    Eigen::VectorXd fixed_state;       ///< Full state vector with fixed ambiguities applied.
    Eigen::MatrixXd fixed_covariance;  ///< Covariance after ambiguity fixing.
    /// Which early gate stopped AR, so that a run that never fixes can be diagnosed
    /// (T2c).  Set only at the early-return gates ahead of MLAMBDA; 0 means no early
    /// gate fired.  On the LAMBDA paths MLAMBDA was then reached, and the outcome
    /// (fixed, rejected by the ratio battery, or MLAMBDA failure) is read from
    /// @ref success and @ref ratio.  Codes: 0 = no early gate, 1 = disabled
    /// (ar_mode = 0), 2 = min_epochs guard, 3 = position-σ gate (see @ref gate_sigma_3d),
    /// 4 = no candidates (empty DD pairs, or no WL integers this epoch), 5 = the WL
    /// acceptance guards rejected every MW constraint
    /// (@ref AmbiguityResolverConfig::wl_only_ffr / @c wl_only_max_innov_cyc).
    /// Code 5 exists because MLAMBDA never runs on those paths: without it a guard
    /// rejection would read as `mlambda_fail` and attribute the guard's decision to the
    /// search, the same misreading as the `ratio = +inf` sentinel.
    int gate_reason{ 0 };
    double gate_sigma_3d{ -1.0 };      ///< 3D position σ (m) recorded when the σ-gate (gate_reason=3) fired; −1 otherwise.
    /// Bootstrap success rate of the accepted fix (the FFR quantity).  It is the only
    /// confidence figure the WL-only paths can report, since their @ref ratio is the
    /// `+inf` sentinel.  0 when no fix was accepted or the path did not compute one.
    double p_succ{ 0.0 };
    /// True when the accepted fix came from a WL-only / MW-WL-constraint path
    /// (MW integers applied directly, no LAMBDA search).  Lets a trace
    /// distinguish "fixed by ILS" from "fixed by asserting MW integers", which
    /// @ref ratio alone cannot.
    bool wl_only_fix{ false };

    /**
     * @brief One single-signal double-difference ambiguity that an accepted fix
     *        constrained to an integer: the state indices of the non-pivot
     *        ambiguity and of the pivot it was differenced against.
     */
    struct FixedDdRow {
        int state_idx_i{ -1 };     ///< State index of the non-pivot satellite's ambiguity.
        int state_idx_ref{ -1 };   ///< State index of the pivot satellite's ambiguity.
    };

    /**
     * @brief The single-signal DD ambiguities the accepted fix constrained, one
     *        row per (non-pivot satellite, signal).
     *
     * Filled by the PPP / PPP-RTK paths that fix each signal's DD on its own: the
     * per-band LAMBDA search and the WL-constrained N_1 search, full set or partial
     * subset alike (the WL-constrained path adds both signals of each fixed pair).
     * Empty after a failed resolution, after the WL-only and NlWl paths (they
     * constrain the widelane combination, not any single-signal DD) and after
     * @c resolveDd (the baseline hold selects its own keys).  The rows carry the
     * epoch's candidate set with them: the elevation mask, the pivot election and
     * the exclusions were applied from the epoch's observations when the fix was
     * formed, so @ref AmbiguityResolver::holdAmbiguities needs neither the
     * observations nor a second pair election.
     */
    std::vector<FixedDdRow> fixed_dd_rows;

    /**
     * @brief Satellites whose ambiguities the caller refloats after this epoch's
     *        fix is applied (@ref AmbiguityResolver::refloatSatellites).
     *
     * Filled by @ref AmbiguityResolverConfig::hold_release_cyc (a held pair the
     * float contradicts) and @ref AmbiguityResolverConfig::refloat_partner_signal
     * (one signal of a satellite restarted while the other carried on), whether or
     * not a fix was accepted.  Empty with both off.
     */
    std::vector<std::string> release_satellites;

    /**
     * @brief Satellites whose receiver-satellite code-bias states the caller returns
     *        to their prior (@ref StateManager::resetRxSatCodeBiasStatesToPrior).
     *
     * Filled by the wide-lane decision of
     * @ref AmbiguityResolverConfig::wl_branch_check: a satellite pair on which the
     * code, with the bias states it carries, admitted one wide-lane integer while
     * the ionosphere-free phase was decisive for the neighbouring one is a
     * contradiction, and the satellites at fault are chosen as the held-pair
     * release does (the reference when it is contradicted in at least two pairs that
     * are the majority of its code-admitted pairs this epoch, else the other
     * satellite).  Filled whether or not a fix was accepted.  The callers act on it
     * only when the receiver-satellite code-bias family is on.  Empty with the key off.
     */
    std::vector<std::string> bias_reset_satellites;

    /// One extra signal of a held satellite pair
    /// (@ref AmbiguityResolverConfig::extra_signals): its integer and its extra-wide lane
    /// against the lower primary signal.
    struct HeldExtraFix {
        std::string signal;     ///< The extra signal (for example "L5Q").
        double lam{ 0.0 };      ///< Wavelength of the extra signal [m].
        int ewl{ 0 };           ///< Extra-wide-lane integer E = N_lo - N_x (cycles).
        int n{ 0 };             ///< DD integer of the extra signal, N_x = N_lo - E.
    };

    /// One satellite pair the accepted WL-constrained fix held, as the integers
    /// @ref AmbiguityResolver remembers for @ref AmbiguityResolverConfig::hold_release_cyc.
    struct HeldPairFix {
        std::string sat_i;      ///< Non-reference satellite.
        std::string sat_ref;    ///< Reference satellite.
        std::string sig_hi;     ///< Signal on the higher frequency.
        std::string sig_lo;     ///< Signal on the lower frequency.
        double f1{ 0.0 };       ///< Frequency of @c sig_hi [Hz].
        double f2{ 0.0 };       ///< Frequency of @c sig_lo [Hz].
        double lam1{ 0.0 };     ///< Wavelength of @c sig_hi [m].
        double lam2{ 0.0 };     ///< Wavelength of @c sig_lo [m].
        int n1{ 0 };            ///< DD integer on the higher frequency.
        int wl{ 0 };            ///< DD widelane integer (N_1 - N_2).
        /// The extra signals fixed with the pair (empty with @c extra_signals off).
        std::vector<HeldExtraFix> extras;
    };
    /// Pairs the accepted fix held (filled by the WL-constrained path only when
    /// @ref AmbiguityResolverConfig::hold_release_cyc > 0; committed to memory by
    /// @ref AmbiguityResolver::resolve once the fix is final).
    std::vector<HeldPairFix> held_pairs;

    /// How the call ended (@ref ArEnding): set on the paths that reach the WL-constrained
    /// search, @c None elsewhere.  A failed search keeps its ending although its other
    /// fields are those of an empty result.
    ArEnding ending{ ArEnding::None };
    /// The ratio s2/s1 the WL-constrained search computed, also when the search failed;
    /// 0 when no search computed one.  On a partial fix it is the full set's ratio, while
    /// @ref ratio is the accepted subset's.
    double search_ratio{ 0.0 };
    /// Satellite pairs among the epoch's DD pairs (held census; 0 when the census did not run).
    int n_sat_pairs{ 0 };
    /// Of them, held: at least two signals' DD ambiguities at hold scale (@ref isHeldDdVariance).
    int n_held_pairs{ 0 };
    /// Satellites that joined the held set at this call (held census).
    int held_joined{ 0 };
    /// Satellites that left the held set at this call, still observed or absent (held census).
    int held_left{ 0 };
    /// How each constellation came out of the search per constellation, in letter order
    /// (AmbiguityResolverConfig::fix_by_constellation); empty with the key off and when
    /// no search ran.
    std::vector<ConstellationEnding> split_endings;
    /// The edges of the constellations' held sets at this call's census
    /// (AmbiguityResolverConfig::fix_by_constellation); empty with the key off.
    std::vector<ConstellationHeldEvent> split_events;
    /// Held satellite pairs per constellation (RINEX letter) at this call's census, every
    /// constellation in the epoch's DD pairs listed, zero included
    /// (AmbiguityResolverConfig::fix_by_constellation); empty with the key off.
    std::map<char, int> held_by_system;
};

/**
 * @brief Configuration parameters for ambiguity resolution.
 */
struct AmbiguityResolverConfig {
    double ratio_threshold{ 3.0 };     ///< Minimum ratio test threshold for acceptance.
    double elevation_mask_ar{ 20.0 };  ///< Elevation mask for AR candidates (degrees).
    double hold_variance{ 0.001 };     ///< Pseudo-observation variance for fix-and-hold (m^2).
    int    ar_mode{ 0 };               ///< 0: float-only, 1: continuous, 2: instantaneous, 3: fix-and-hold.
    int    min_epochs{ 10 };           ///< Convergence guard: skip AR for the first N invocations.
    /**
     * @brief Per-candidate maturity gate: minimum accumulated @f$\Sigma\sin^2(el)@f$
     *        on both constituent arcs before a candidate may enter the search.
     *
     * @c min_epochs is a global filter-epoch counter and does not gate individual
     * candidates, so a satellite that rose one minute ago is searched alongside one
     * tracked for four hours, and one immature candidate can fail the ratio test for
     * the whole set.  On a 24 h ALGO run the youngest arc was the worst NL direction
     * in 85.5 % of epochs, and the full-set ratio test failed in 98 % of epochs.
     *
     * Read only by the WL-constrained N_1 search
     * (AmbiguityResolver::resolveWlConstrained (@c GnssProcessor::AmbiguityResolver::resolveWlConstrained)), on the higher-frequency arcs of
     * the non-pivot satellite and the pivot.  The per-band, baseline DD and WL-only
     * paths do not apply it.
     *
     * Units are epoch-equivalents at zenith (an epoch at 30 deg contributes
     * 0.25).  0 (default) disables the gate and is byte-identical to the
     * pre-gate behaviour.
     *
     * @warning The gate guards against wrong fixes; it does not speed convergence.
     * It admits a candidate only once its arcs are well determined, which is when
     * the float solution gains least from a fix.
     */
    double min_arc_info{ 0.0 };
    double max_position_sigma_m{ 0.05 };  ///< Convergence guard: skip AR when 3D position σ exceeds this (m).
    double ratio_upper_bound{ 1e4 };   ///< Reject fixes whose ratio exceeds this (degenerate covariance).
    bool   success_rate_replaces_sigma_gate{ false };  ///< The fixed position-sigma gate (max_position_sigma_m) refuses nothing; the search's success-rate test decides (counted). Main search path only.
    bool   no_ratio_upper_bound{ false };  ///< No upper bound on the ratio: a ratio above ratio_upper_bound refuses nothing (counted). The unheld search keeps its own degeneracy test.
    bool   nl_pair_sigma_test{ false };    ///< The pair test as |frac| over nl_sigma_scale times the unfloored formal sigma (testPairsBySigma) in place of nl_max_per_pair_frac.
    PairTestFloor nl_pair_test_floor;      ///< With nl_pair_sigma_test: the floor of that test for pairs whose arcs are settled, and the age that takes (testPairsWithFloor).
    bool   nl_pair_settle_test{ false };   ///< With nl_pair_sigma_test: a call the fit admits waits while a new arc's float moves more than its nested variance allows, or has no run yet (testPairsSettled).
    bool   nl_pair_held_through_reference{ false };  ///< With a condition of the pair form: a pair the resolver holds is no new arc to the conditions, also where a change of reference satellite has carried its sigma above their bound (AmbiguityResolver::candidateHeld_).
    bool   nl_pair_common_test{ false };   ///< With nl_pair_sigma_test: a call in which the new arcs of one pivot group share a common fraction (the pivot's own ambiguity off) is refused (testGroupsCommonFraction).
    CommonFractionScope nl_pair_common_scope{ CommonFractionScope::Group };  ///< With nl_pair_common_test: which new arcs that condition reads together (testCommonFraction).
    /// The per-pair odds gate (@c estimation.ambiguity_resolution.nl_pair_odds_gate, testPairsByOdds): with
    /// nl_pair_sigma_test, an admitted fix is refused when a pair's odds of its integer against the next fall below
    /// 1 / (1 - min_success_rate).  Off (default): byte-identical (the per-pair PAIRODDS lines are logged either way).
    bool   nl_pair_odds_gate{ false };
    bool   nl_pair_small_call_odds{ false };  ///< With nl_pair_sigma_test: a pivot group with fewer new arcs than the common test needs requires each arc's odds of its integer against the next (testGroupsSmallCallOdds).
    SmallCallScope nl_pair_small_call_scope{ SmallCallScope::Group };  ///< With nl_pair_small_call_odds: which new arcs that rule counts and what it reads their odds from (testSmallCallOdds).
    double nl_pair_small_call_given_max_sigma{ 0.0 };  ///< With that scope conditional: an arc read given the other groups' integers whose |frac| / sigma is over this refuses the call; 0: no bound.
    /// The search includes the pivot's own pair (@c estimation.ambiguity_resolution.search_includes_pivot): a group's
    /// frozen BSSD pivot that passes the AR elevation mask, the unresolvable flag and ar_active_systems is the group's
    /// search reference, so the pairs are the single-difference states themselves (one more integer per group).  At a
    /// change of the search reference the held-pair memory is re-keyed (rekeyHeldPairsToReference) and a frozen pivot is
    /// never refloated by the release rule (redirectPivotRelease).  Off (default): byte-identical.
    bool   search_includes_pivot{ false };
    bool   wl_admit_sigma_test{ false };   ///< The wide-lane code admission as |d| over wl_sigma_scale times sigma_w (wlCodeAdmitsBySigma) in place of |d| + 3 sigma_w <= wl_max_frac.
    double gate_alpha{ 0.01 };             ///< False-refusal rate of the two sigma forms (per call, per row).
    /**
     * @brief The wide-lane code admission as a test with a level
     *        (@c estimation.ambiguity_resolution.wl_admit_rounding_test).
     *
     * In place of |d| + 3 sigma_w <= wl_max_frac (and of @ref wl_admit_sigma_test, which it
     * overrides), the code admits the nearest integer W0 when the probability that rounding
     * is wrong (@ref wlRoundingFailureProbability, from the float's stated sigma) does not
     * exceed @ref wl_rounding_alpha (by default 1 - @ref min_success_rate, the failure budget the
     * search already states), at every epoch of the last @ref wl_branch_persist_s with one integer.  Applies to the wide-lane
     * decision (wl_branch_check) and to the plain float wide-lane test (wl_from_float).  The
     * fixed rule's verdict is still computed and counted.  Off (default): byte-identical.
     */
    bool   wl_admit_rounding_test{ false };
    /**
     * @brief The level of the rounding form (@ref wl_admit_rounding_test), as resolved by
     *        GnssConfig::getArWlRoundingAlpha (@c estimation.ambiguity_resolution.wl_rounding_alpha).
     *
     * Read as given: the resolver never derives it from @ref min_success_rate.  The default 1e-3
     * is 1 - 0.999, the level of the default min_success_rate; a config built by hand that sets
     * another min_success_rate and wants the coupled level sets this field to match.
     */
    double wl_rounding_alpha{ 1e-3 };
    /// The signal pairs the rounding form applies to (@c estimation.ambiguity_resolution.wl_rounding_scope): all of them
    /// (default, byte-identical), or those whose narrow-lane phase can contradict a wrong wide lane (@ref wlPhaseDecidable
    /// at @ref nl_sigma_floor_cyc); the others keep the rule that stands without @ref wl_admit_rounding_test.
    WlRoundingScope wl_rounding_scope{ WlRoundingScope::All };
    /**
     * @brief A settle test beside the rounding form's odds (@c estimation.ambiguity_resolution.wl_rounding_settle_test).
     *
     * The rounding form reads the float's stated sigma at one epoch, so a float that is far off and still drifting is
     * admitted on whatever integer it passes.  With the key, a pair's verdict also needs the float not to have moved,
     * over its last @ref kPairSettleWindowCalls epochs, by more than its falling variance allows
     * (@ref testWideLaneSettled at @ref kPairConditionAlpha).  The history is written at every epoch, whatever the odds
     * said, and starts anew at a discontinuity of any of the pair's four ambiguities, after a gap over
     * @ref kWlSettleMaxGapS and at a hold; a held pair is not tested and a pair without a measure passes.  Read only
     * with @ref wl_admit_rounding_test.  Off (default): byte-identical.
     */
    bool   wl_rounding_settle_test{ false };
    /**
     * @brief The settle test for a newcomer's wide lane (@c estimation.ambiguity_resolution.wl_newcomer_settle_test).
     *
     * On a signal pair whose narrow lane cannot tell a wrong wide lane (@ref wlPhaseDecidable is false at
     * @ref nl_sigma_floor_cyc: today Galileo E1/E5a), a wide lane that code errors carried to a wrong integer is held for
     * good and nothing sees it.  With the key, while the user holds a set (@ref AmbiguityResolver::heldSatellites), such a
     * pair that is not held itself is admitted only when its float has settled: the test, its history and what starts the
     * history anew are those of @ref wl_rounding_settle_test.  A refused pair is asked again at every epoch.
     *
     * Before the first set nothing is refused: there every right satellite refused weakens the search, and a smaller
     * search can pass on wrong integers.  Once a set is held a refused newcomer costs only itself.  Read only with
     * @ref wl_from_float.  Off (default): byte-identical.
     */
    bool   wl_newcomer_settle_test{ false };
    /**
     * @brief The rounding form's sigma enlarged by the receiver's own scale
     *        (@c estimation.ambiguity_resolution.wl_rounding_receiver_scale).
     *
     * The stated sigma of a wide lane takes the code errors to be as large as modelled and independent from epoch to epoch.
     * With the key the odds are read at that sigma times max(1, scale), the scale being what the post-fit residuals of the
     * receiver's last 20 minutes say (filter/WlReceiverScale.hpp).  The engine hands every epoch's update over ahead of the
     * search (@ref AmbiguityResolver::readPostFitRows).  Read only with @ref wl_admit_rounding_test.  Off (default):
     * byte-identical.
     */
    bool   wl_rounding_receiver_scale{ false };
    /**
     * @brief The rounding form added to the rule in force instead of replacing it
     *        (@c estimation.ambiguity_resolution.wl_rounding_adds).
     *
     * With the key the code admits a wide lane when the rule in force does (@ref wl_max_frac, or @ref wl_admit_sigma_test)
     * or when the rounding form has passed for @ref wl_branch_persist_s.  A lane that passes and has not yet done so is one
     * the code does not admit, no more: the phase may decide it.  @ref wl_rounding_settle_test then refuses the rounding
     * form's own admissions only, and where @ref wl_rounding_scope leaves a signal pair out the rule decides alone.
     *
     * One lane more can cost the whole set: the search tests its candidates together.  So a search that is refused is
     * repeated at the same epoch over the lanes that the rule in force, or the phase, lets in without the rounding form.
     * When that set passes, its pairs alone are held; the next epoch tries the larger set first again.  Read only with
     * @ref wl_admit_rounding_test.  Off (default): byte-identical.
     */
    bool   wl_rounding_adds{ false };
    double nl_sigma_scale{ 1.0 };          ///< The receiver class's narrow-lane error scale (>= 1), set by the engine from the receiver type.
    double wl_sigma_scale{ 1.0 };          ///< The receiver class's wide-lane error scale (>= 1), set by the engine from the receiver type.
    bool   log_search_spectrum{ false };   ///< Log-only: one SEARCHSPECTRUM line per narrow-lane search (the conditional variances with and without the floor).
    /**
     * @brief The ratio test as odds (@c estimation.ambiguity_resolution.ratio_odds_form).
     *
     * In the narrow-lane battery of the wide-lane-constrained search, the test s2 / s1 >= @ref ratio_threshold is
     * replaced by the log-odds of the best integer candidate against the second, (s2 - s1) / 2 >=
     * kPairSmallCallMinLogOdds (ln 1e6, the ring fix's level): s1 and s2 are the two smallest squared norms of the
     * search on its covariance, so under the Gaussian model the best candidate's likelihood is e^((s2 - s1) / 2) times
     * the second's.  It assumes the searched covariance is right; where the noise is coloured it is over-confident,
     * and the pair form's settle and common-fraction tests and the success-rate test stay in force behind it.  Off
     * (default): byte-identical.
     */
    bool   ratio_odds_form{ false };
    bool   log_search_candidates{ false }; ///< Log-only: one NLCAND line per narrow-lane search (each pair's float and best integer N_1, the wide lane, the two squared norms), so every refusal can be judged against a truth.
    /**
     * @brief Log only: one NLCOV line per narrow-lane search of the wide-lane-constrained path
     *        (@c estimation.ambiguity_resolution.log_search_covariance).
     *
     * The line carries the searched pairs in search order, their floats N_1 (cycles) and the upper triangle of the
     * searched covariance, both as searched (the error floor included) and formal (before the floor), so the joint
     * success rate and ratio of any subset of the set can be recomputed offline.  It is written after the search and
     * before the acceptance battery, at the same place as the NLCAND line.  No decision reads it.  Off (default):
     * nothing is written and the formal matrix is not kept.
     */
    bool   log_search_covariance{ false };
    bool   wl_only{ false };           ///< If true, AR only applies MW-resolved WL integers as Kalman pseudo-observations; no LAMBDA NL search.
    double wl_only_pseudo_var{ 1e-4 }; ///< Pseudo-observation variance (cycles²) for WL-only constraints.  ~0.01 cycle σ.
    double wl_max_frac{ 0.40 };        ///< Max worst-case fractional residual (|frac|+3σ_mean/λ, cyc) for an MW WL to enter AR.
    double min_success_rate{ 0.999 };  ///< Min bootstrap success rate (FFR-style; 0.999 = 0.1% target failure rate).
    /**
     * @brief Apply the bootstrap FFR gate to the WL-only and MW-WL-constraint
     *        paths, which have no success-rate gate without it.
     *
     * `wl_max_frac` is a point test on each arc's running residual: it says the
     * locked integer looks self-consistent this epoch.  It cannot bound
     * P(the integer is wrong), which is the quantity an acceptance decision has to
     * control.  With this on, AmbiguityResolver::resolveWlOnly (@c GnssProcessor::AmbiguityResolver::resolveWlOnly) and
     * AmbiguityResolver::applyMwWlConstraintsNlWl_ (@c GnssProcessor::AmbiguityResolver::applyMwWlConstraintsNlWl_) evaluate the same
     * `erf(1/(2√2·σ))` bootstrap product as the LAMBDA tier
     * (@ref ils::computeBootstrapSuccessRate) against @ref min_success_rate,
     * dropping the weakest arc until the set passes.
     *
     * The product is taken over distinct arcs, not over DD constraints: many DDs
     * share the pivot arc, so a wrong pivot makes all of them wrong together, and
     * multiplying per-DD terms would count that shared failure once per DD.
     *
     * On by default.  With it off, an ungated 5-constraint WL-only fix put a
     * held-out consumer 35 m off while `ratio` reported the "no LAMBDA ran"
     * sentinel `+inf` (`docs/record/SPEC_clock_temporal_anchor.md` §8.11).  Set false to
     * reproduce the ungated behaviour exactly.
     */
    bool   wl_only_ffr{ true };
    /// Minimum MW arc sample count for an arc to carry a WL constraint under
    /// @ref wl_only_ffr; an arc below it contributes 0 to the product.  A 2-sample
    /// arc has a σ estimate with about one degree of freedom, and admitting it would
    /// let an unreliable variance buy a fix.
    int    wl_only_min_arc_count{ 10 };
    /**
     * @brief Max |asserted WL integer − predicted DD widelane| (cycles) for a
     *        WL-only or MW-WL constraint to be applied.  0 disables the check.
     *
     * The analogue of @ref nl_max_per_pair_frac, which the LAMBDA tier applies per
     * entry.  Without it the WL-only paths assert MW integers at
     * `wl_only_pseudo_var` (σ ≈ 0.01 cycle) however far the current float
     * disagrees.
     *
     * The FFR gate cannot provide this check.  A bootstrap success rate bounds the
     * random failure of rounding an arc; it is computed from the arc's own
     * dispersion and correctly reports a mature arc's widelane as well known.  It
     * cannot see a systematic disagreement between that integer and the filter's
     * frame, because the arc's dispersion does not depend on the frame.  The MW
     * widelane is in the .BIA frame, while a network-bias consumer's ambiguities
     * are in the consumed phase-bias frame (the conflict `setArIgnoreMwWl` exists
     * to avoid).  Asserting across that gap put a held-out consumer 35 m off with
     * `p_succ = 1.0` (`docs/record/SPEC_clock_temporal_anchor.md` §8.11).
     *
     * Default 0.5 cycle: half a widelane is the largest disagreement that can
     * still be a rounding question rather than a frame question.
     */
    double wl_only_max_innov_cyc{ 0.5 };
    double nl_max_per_pair_frac{ 0.15 }; ///< Max |N_1_float − N_1_fixed| per NL pair / DD; rejects marginal fixes.
    bool   nl_iono_free_row{ false };
        ///< Search functional for the WL-constrained N_1 step (@c
        ///< AmbiguityResolver::resolveWlConstrained).  Both choices target the
        ///< same integer N_1 and differ only in which row of the (L1,L2) plane
        ///< is used to observe it:
        ///<
        ///< - @c false (default, legacy): the narrowlane row
        ///<   @f$(f_1,f_2)/(f_1{+}f_2)@f$.  Low noise, but not iono-free: its
        ///<   slant-iono sensitivity is @f$T\cdot\alpha = 5.907@f$ NL cycles per
        ///<   metre of L1 slant delay (0.959 cycles/TECU), so a 0.15-cycle
        ///<   @ref nl_max_per_pair_frac cap implicitly requires the ionosphere to
        ///<   0.156 TECU.
        ///< - @c true: the exact ionosphere-free row
        ///<   @f$(f_1^2,-f_2^2)/(f_1^2-f_2^2)@f$, for which
        ///<   @f$c_{IF}\cdot\alpha = 0@f$ exactly; the N_1 target carries no
        ///<   slant-iono error.
        ///<
        ///< @warning The iono-free row has a cost.  Both the row norm and the
        ///< widelane sensitivity grow by the factor
        ///< @f$(f_1{+}f_2)/(f_1{-}f_2) = 8.06@f$ (GPS L1/L2): a 1-cycle WL error
        ///< shifts the N_1 target by 3.53 cycles instead of 0.438, and the searched
        ///< covariance grows about 65× in variance.  The row trades an ionospheric
        ///< bias for amplified widelane error and noise, and pays off only with a
        ///< near-perfect widelane; arm it together with WL hardening, not alone.
        ///< Byte-identical to legacy when off.
    /**
     * @brief Take the WL-constrained search's widelane integers from the float
     *        states instead of the MW detector.
     *
     * With this off (default) @ref AmbiguityResolver::resolveWlConstrained imposes
     * the MW detector's DD widelane integer.  The MW detector works on raw
     * observables corrected only by the satellite biases, so it omits every term
     * that differs between the two frequencies and is not in the bias file: the
     * satellite antenna offset per frequency above all.  For a GPS Block III
     * satellite (L1 and L2 z offsets 1.116 m and 0.612 m in igs20.atx) that term
     * moves the MW widelane by about 2.3 cycles, so the imposed integer is 2
     * cycles wrong on every pair with such a satellite, and the narrow-lane search
     * cannot see it (a 2-cycle WL error moves the N_1 target by 7.06 cycles on the
     * iono-free row, a fraction of 0.06).
     *
     * With this on, each candidate's widelane is the float states' own
     * @f$w = DD_1/\lambda_1 - DD_2/\lambda_2@f$, with its formal sigma
     * @f$\sigma_w@f$ from the same covariance; it carries every model term the
     * filter applies.  A candidate enters only if
     * @f$|w - \mathrm{round}(w)| + 3\sigma_w \le@f$ @ref wl_max_frac (the same
     * worst-case form the MW path uses), and then with @f$\mathrm{round}(w)@f$.
     * The route also runs when the MW detector supplies no integers (no .BIA
     * file, as on correction streams).  Byte-identical when off.
     */
    bool   wl_from_float{ false };
    /**
     * @brief Let the ionosphere-free phase decide the wide-lane integer where the
     *        code cannot, and name the pairs on which the two disagree.  Off by
     *        default.
     *
     * Needs @ref wl_from_float and @ref nl_iono_free_row; the resolver treats the
     * key as off when either is missing.  For each satellite pair the float wide
     * lane @c w has a nearest integer W0 and a second nearest W1.  One wide-lane
     * cycle moves the N_1 target of the iono-free row by a shift whose distance
     * from an integer (the branch gap, 0.471 cycle for GPS L1/L2) says how far the
     * two integers are apart in the phase.  When the phase of the iono-free row,
     * with its formal sigma and the narrow-lane error floor, lies within half a gap
     * of an integer N_1 for one of the two wide-lane integers, it is decisive for
     * that one.  The decision of one pair at one epoch is:
     *
     * - three integers within reach of the code sigma (@c 1 + |d| <= 3 sigma_w):
     *   not admitted;
     * - the code admits W0 (@c |d| + 3 sigma_w <= @ref wl_max_frac) and the phase is
     *   decisive for W1: a contradiction.  Neither integer is taken and the pair is
     *   not admitted;
     * - the code admits and the phase is decisive for W0 or for neither: W0, as
     *   without the key;
     * - the code does not admit and the phase is decisive for W0: W0;
     * - the code does not admit, the phase is decisive for W1 and W1 is a candidate
     *   (@c 1 - |d| <= 3 sigma_w, the code cannot exclude the neighbour): W1;
     * - otherwise not admitted.
     *
     * A decision by the phase (W0 or W1) and a contradiction only take effect once
     * the phase has been decisive for the same integer of the same pair for at least
     * @ref wl_branch_persist_s.  A persisted contradiction is the event: the
     * satellites at fault are returned in
     * @ref AmbiguityResolution::bias_reset_satellites and the pair stays not admitted.
     *
     * For a frequency pair with a small gap (Galileo E1/E5a, 0.051 cycle) the phase
     * is never decisive and the decision is the one without the key.  A pair
     * admitted by any row enters the maturity gate, the N_1 search, the ratio test,
     * the per-pair cap and the hold as before.  Each evaluated pair logs a
     * @c WLBRANCH line.
     */
    bool   wl_branch_check{ false };
    /**
     * @brief Fix the signals of a satellite pair beyond its two primary signals.
     *        Off by default.
     *
     * Today a satellite pair tracked on more than two signals is skipped whole.  With
     * this on, the two signals of the pair on the constellation's @ref primary_bands go
     * through the wide-lane and N_1 step exactly as a two-signal pair does (admission,
     * wide-lane branch check, search, validation).  Every other signal x of the pair is
     * an extra signal: its extra-wide lane against the lower-frequency primary signal,
     * @f$e = n_{lo} - n_x@f$ in cycles of the float between-satellite ambiguities, is
     * admitted when @f$|e - \mathrm{round}(e)| + 3\sigma_e \le@f$ @ref wl_max_frac.
     * Extra signals do not enter the N_1 search.  When the primary pair is fixed by an
     * accepted search (full or partial), each admitted extra signal gets
     * @f$N_x = N_{lo} - \mathrm{round}(e)@f$ with @f$N_{lo} = N_1 - W@f$, and its
     * between-satellite ambiguity is held with the same pseudo-observation variance as
     * the primary signals.  With @ref hold_release_cyc the held extra-wide lane is
     * compared with the float as the wide lane is, and a contradiction releases the
     * pair's satellite through the existing path.  A constellation without a
     * @ref primary_bands entry keeps the rule that a pair needs exactly two signals.
     *
     * Needs @ref wl_from_float; the loader treats the key as off without it.  Each
     * evaluated extra signal logs an @c EWLFLOAT line.
     */
    bool   extra_signals{ false };
    /**
     * @brief A satellite pair with signals beyond its two primary bands is processed on its primary pair, its
     *        other signals left float (@c estimation.ambiguity_resolution.third_signal_float).
     *
     * Without it (and without @ref extra_signals) a pair is processed only when it has exactly two signals, so in
     * triple-frequency mode every GPS pair whose satellites both carry L5 is skipped.  With it the split of
     * @ref primary_bands applies, the wide lane and the narrow lane are decided on the primary pair as today, and the
     * extra signals are neither evaluated nor fixed (they stay float rows).  @ref extra_signals, when on, keeps its
     * own meaning.  Off (default): byte-identical.
     */
    bool   third_signal_float{ false };
    /**
     * @brief The extra-wide lane (GPS L2/L5, 5.86 m) decided before the wide lane and held on its own
     *        (@c estimation.ambiguity_resolution.ewl_decided_first).
     *
     * Read only with @ref extra_signals (and so with @c wl_from_float).  Every epoch, before the wide-lane and
     * narrow-lane steps, the float extra-wide lanes n_lo - n_x of the pairs not yet held form one call decided by
     * @ref decideExtraWideLaneCall (fit, odds at ln 1e6, settle, common fraction); an admitted call is held as one
     * pseudo-observation per row at @ref hold_variance, and the later steps see the held state.  The extras are then
     * no longer fixed with the narrow lane.  Release edges, each counted: the row contradicts its hold
     * (|e - E| > @ref hold_release_cyc, the satellite is refloated), the row leaves the pairs (absent), or its formal
     * sigma grows past a quarter cycle (the state was re-initialized).  Off (default): byte-identical.
     */
    bool   ewl_decided_first{ false };
    /**
     * @brief The response to a third-signal phase bias the product marks unsettled
     *        (@c estimation.ambiguity_resolution.band5_unsettled_response).
     *
     * The mark is the phase-bias record's integer flag (the network's @c signal_integer = 0, the same flag card
     * SMK reads as settled).  While a satellite's third-signal bias is unsettled: the engine leaves its third-signal
     * phase out of the update (its code kept; a float bias whose counter steps every epoch would otherwise reset that
     * ambiguity every epoch), and with @ref ewl_decided_first its extra-wide lanes are not decided and a hold on them
     * is released (counted "unsettled").  When the flag returns the phase re-enters with a fresh ambiguity and the
     * lane through the decision with a fresh run (the settle test's one-call wait).  The engine hands the set over
     * each epoch (@ref setUnsettledThirdSignal).  Off (default): byte-identical.
     */
    bool   band5_unsettled_response{ false };
    /**
     * @brief One forced pivot handover to a satellite carrying the third carrier
     *        (@c estimation.ambiguity_resolution.ewl_pivot_handover).
     *
     * Read only with @ref ewl_decided_first.  The extra-wide-lane rows are differenced against the constellation's
     * single-difference pivot, so a pivot without L5 leaves every pair without such a row until its next handover.
     * The first epoch at which some satellite of a constellation carries the third carrier and its pivot does not,
     * the engine asks the pivot manager for one forced handover excluding every satellite without it (the request
     * the post-fit detector uses); once per constellation per run, counted.  The request waits while no satellite
     * with the third carrier can take over (PivotManager::forcedHandoverCanLand).  Off (default): byte-identical.
     */
    bool   ewl_pivot_handover{ false };
    /**
     * @brief The scope of a third-signal restart (@c estimation.ambiguity_resolution.third_signal_restart_scope).
     *
     * Read by the release rules (@ref refloat_partner_signal and the forgetting of held pairs).  A key whose signal is a
     * third signal of its constellation (@ref primary_bands; @c isThirdSignal) that begins or ends while the
     * satellite's primary keys carry on is a restart of that signal alone: it requests no partner refloat and does not
     * forget the satellite's held pairs.  A primary key that begins while another key carries on still requests the
     * partner refloat of every signal, the third included.  Off (default): every key counts, byte-identical.
     */
    bool   third_signal_restart_scope{ false };
    /**
     * @brief The extra-wide-lane holds re-keyed at a change of the AR reference satellite
     *        (@c estimation.ambiguity_resolution.ewl_rekey_on_reference_change).
     *
     * Read with @ref ewl_decided_first.  Before a held lane is released as absent, the rows of the new reference
     * inherit their integers from the held lanes through the old reference (@c rekeyExtraWideLanes); an inherited row
     * stays held without a new call (no second pseudo-observation of the same constraint) and the old keys leave
     * without an absent release.  Counted as re-keyed on the run-end line.  Off (default): byte-identical.
     */
    bool   ewl_rekey_on_reference_change{ false };
    /**
     * @brief Per constellation, the two RINEX band digits of the primary signals.
     *
     * Key: constellation name as @c systemName spells it ("GPS", "Galileo", "BeiDou").
     * Value: two distinct digits, for example "15" for Galileo E1 and E5a.  The primary
     * signals are the signals of a satellite pair whose band digit (the second
     * character of the signal name) is one of the two; they carry the wide-lane and N_1
     * step, and are the bands the phase-bias products give biases for.  Read only with
     * @ref extra_signals.
     */
    std::map<std::string, std::string> primary_bands{ defaultArPrimaryBands() };
    /**
     * @brief Seconds the iono-free phase must stay decisive for one wide-lane integer
     *        of one satellite pair before @ref wl_branch_check acts on it.  Default 120.
     *
     * The float of a pair can leave its true value in one epoch (a change of
     * reference satellite, a hold on other pairs) with a formal sigma that does not
     * show it, and the phase then looks decisive for the wrong integer.  Requiring
     * the same integer over this time lets such a transient pass.  The run is kept
     * per pair (satellite, reference, higher and lower signal) and restarts when the
     * integer changes, when the phase is decisive for neither integer, or when the
     * time since the last decisive epoch exceeds the larger of this value and 1 s.
     * 0 acts at once.  Used only with @ref wl_branch_check; must be >= 0.
     */
    double wl_branch_persist_s{ 120.0 };
    /**
     * @brief Error floor (narrow-lane cycles) added to the covariance the
     *        WL-constrained N_1 search uses.  0 disables it (default).
     *
     * The filter's formal narrow-lane sigma keeps shrinking as if every epoch
     * brought independent information, while the actual miss levels off at the
     * size of the time-correlated phase errors (multipath, troposphere and
     * antenna mismodelling, product residuals).  On CODE final products the miss
     * levels at about 0.045 cycle with the position estimated while the formal
     * sigma falls to 0.022, so the ratio test, the bootstrap success rate and the
     * per-pair cap all see an over-confident covariance.
     *
     * With a floor f > 0 the searched covariance becomes
     * @f$Q + \tfrac{f^2}{2}(I + M)@f$, where @f$M_{kl} = 1@f$ when candidates k
     * and l share their reference satellite: one per-satellite error of variance
     * @f$f^2/2@f$, so each DD gets @f$f^2@f$ and DDs on a common reference
     * correlate as the reference's error does.  Applied to the search only; the
     * filter state and the fix's pseudo-observation are unchanged.
     */
    double nl_sigma_floor_cyc{ 0.0 };
    /**
     * @brief Release threshold for a held satellite pair [cycles].  0 disables it
     *        (default).
     *
     * An accepted WL-constrained fix is held: its pseudo-observation (variance
     * @ref hold_variance) stays in the filter state, and nothing released it when
     * the data later disagreed.  On BAKE00CAN, 25 May 2026, a pair fixed to the
     * wrong widelane after a single-signal refloat stayed held while the float sat
     * 0.7 to 0.9 widelane cycle from it for half an hour.
     *
     * With a threshold t > 0 the resolver remembers each held pair's integers
     * (N_1 and the widelane) and, every epoch the search runs, compares them with
     * the float state: the widelane DD_1/lambda_1 - DD_2/lambda_2 against the held
     * widelane, and the ionosphere-free combination against the held one in
     * narrow-lane cycles (lambda_NL = c/(f_1+f_2)).  Either difference above t
     * contradicts the hold.  The satellite at fault is refloated (both signals,
     * through @ref AmbiguityResolution::release_satellites): the reference when at
     * least two of its held pairs and more than half of them contradict, else the
     * pair's non-reference satellite.  Its pairs leave this epoch's search and their
     * holds are forgotten.  A hold is also forgotten when an arc of either
     * satellite on either signal restarts.  Each release is logged (HOLDREL) and
     * counted.
     */
    double hold_release_cyc{ 0.0 };

    /**
     * @brief Search only the candidates that are not yet held, conditioned on the held
     *        ones (default false).
     *
     * Without it every WL-constrained search includes the pairs an earlier fix holds
     * (their DD variance at hold scale, @ref isHeldDdVariance): the search re-confirms
     * them, their floats sit on their integers, the best candidate's distance s1 shrinks
     * and the ratio upper bound refuses the search, also when a new satellite is in it.
     * With it the candidates split into the held set H (both primary signals at hold
     * scale) and the free set F.  F empty: no search (ending all_held), nothing written.
     * F not empty: the search, ratio test, success rate and per-pair cap run on F
     * conditioned on the nearest integers z_H of the held floats,
     * y_F|H = y_F - Q_FH Q_HH^-1 (y_H - z_H), Q_F|H = Q_FF - Q_FH Q_HH^-1 Q_HF, on the
     * floored covariance.  The ratio upper bound applies only when Q_F|H is degenerate
     * (its smallest eigenvalue at hold scale carried into the search's cycles); such a
     * search ends degenerate.  An accepted search writes rows for the free pairs only:
     * a held pair is never written again and never re-searched.  Counters and the
     * run-end line "Unheld search"; debug lines UNHELD.
     */
    bool search_unheld_only{ false };
    /**
     * @brief When the narrow-lane integers of all constellations are refused together, search and accept them for fewer
     *        constellations.  Off by default; with it off the WL-constrained path is unchanged.
     *
     * One search and one set of acceptance tests judge the candidates of every constellation together, so with partial
     * fixing off one pair off its integer refuses the whole set, also the pairs of the other constellations.  With this
     * on, a refused set is followed by its largest subset of whole constellations that passes (@ref
     * AmbiguityResolver::searchBySystem_): all but one, then all but two, down to two together.  Every subset is searched
     * on its block of the float and its covariance and judged by every test the whole set meets; the second search over
     * the rule's own lanes (@ref wl_rounding_adds) follows where these are of two constellations or more.  A
     * constellation is fixed whole or stays float, and those
     * outside the first subset that passes stay float: they were searched on the same float, so nothing would tell
     * whether their integers fit the position that subset has given.  A set that passes whole gives today's result.
     *
     * The whole set comes first because each constellation's floats sharpen the others': GPS and Galileo pass together
     * minutes before either passes alone.
     *
     * No smaller set of one constellation is searched, and a smaller set whose rule's own lanes are all of one
     * constellation gets no second search.  With two constellations the integers are therefore those with the key off.
     * (The second search over the rule's own lanes of the whole set can still accept lanes of one constellation alone,
     * with this on or off.)  At receivers with GPS and Galileo a first fix by one of them, against the refusal of both together,
     * was wrong far more often than the common one that comes minutes later, and it stayed held a quarter of a meter off.
     *
     * The call ends @c fixed when every constellation was fixed, @c fixed_split when some were, and otherwise as the
     * whole set did; its ratio and success rate are the accepted set's.  The run counters and log lines of the tests
     * count searches, several in an epoch whose whole set is refused.  Per constellation: @ref AmbiguityResolution::split_endings (trace column @c ar_gate_by_sys),
     * @ref AmbiguityResolution::split_events and the run-end line "Fix by constellation".  The loader refuses it with
     * @ref search_unheld_only and with @ref enable_partial_ar.
     */
    bool fix_by_constellation{ false };
    /**
     * @brief Refloat the other signal of a satellite when one signal's arc
     *        restarts while the other carries on.  Off by default.
     *
     * The filter's phase-outlier response refloats the flagged row only.  With a
     * free slant ionosphere and the satellite's other signal held tight, the next
     * epochs re-determine the refloated ambiguity through the ionosphere from the
     * kept signal, so a slip on the kept signal (or one common to both) lands in
     * the refloated ambiguity as a non-integer offset with a millimetre sigma.  On
     * BAKE00CAN, 25 May 2026 03:37, G31 L1W was refloated alone and re-settled
     * 0.155 m away at a 3 mm sigma one epoch later; both runs then fixed the pair
     * G06-G31 to widelane 3 against an independent widelane of 4.
     *
     * With this on, a signal of a satellite whose ambiguity begins anew (its
     * continuity generation changes: birth, a refloat, or a discontinuity that the
     * post-fit screen records on its own copies of the state) while another signal
     * of that satellite has kept its generation for at least three epochs puts the
     * satellite in
     * @ref AmbiguityResolution::release_satellites, so both signals restart
     * together.  Satellites whose signals start together (a rising satellite, the
     * start of the run) are untouched.  Each refloat is logged (PARTNERREL) and
     * counted.
     */
    bool   refloat_partner_signal{ false };
    bool   enable_partial_ar{ false };   ///< If true, when the full-set LAMBDA fix fails its
        ///< acceptance gates, retry by greedy backward elimination (drop the least
        ///< fixable ambiguity, re-validate ratio/bootstrap/frac) and accept the first
        ///< subset that passes, so a few noisy satellites do not force the whole
        ///< epoch back to float (@c AmbiguityResolver::selectFixableSubset_).
        ///< Complements (does not replace) the full-set FFR/ratio/Joseph-hold
        ///< validation; bit-identical to the legacy path when off.
    std::vector<std::string> ar_active_systems;
        ///< Constellations eligible for AR (e.g. {"GPS"}, {"GPS","Galileo"}).
        ///< Empty (default) = all active systems.  Keeps a constellation in the
        ///< float solution while excluding it from the LAMBDA candidate set, for
        ///< a system whose residual model bias lowers the ratio test even though
        ///< its float contribution is usable.
    StateAmbiguityBasis state_ambiguity_basis{ StateAmbiguityBasis::PerBand };
        ///< Ambiguity parameterization in the Kalman state.  Mirrors
        ///< @c GnssConfig::getStateAmbiguityBasis() and is read by
        ///< AR entry points to dispatch between per-band and NL/WL paths.
};

/// The wide-lane integer the decision of @ref AmbiguityResolverConfig::wl_branch_check chose.
enum class WlBranchChoice {
    None,   ///< The pair is not admitted.
    W0,     ///< The nearest integer of the float wide lane.
    W1      ///< The second nearest integer (one cycle away, on the side of the float).
};

/// Why @ref decideWlBranch chose what it chose (the @c reason word of the @c WLBRANCH line).
enum class WlBranchReason {
    NotFinite,      ///< The float wide lane or its sigma is not finite.
    Reach,          ///< Three integers lie within three sigma of the float wide lane.
    Code,           ///< The code admits and the phase does not contradict it: W0.
    Contradiction,  ///< The code admits W0 and the phase is decisive for W1: not admitted; a contradiction once persisted.
    PhaseW0,        ///< The code does not admit; the phase is decisive for W0.
    PhaseW1,        ///< The code does not admit; the phase is decisive for W1 and W1 is a candidate.
    Undecided,      ///< The code does not admit and the phase is not decisive (or decisive for a W1 that is no candidate).
    Waiting         ///< A decision by the phase is held back until it has persisted (never returned by @ref decideWlBranch).
};

/// The outcome of @ref decideWlBranch for one satellite pair.
/**
 * @brief The NLCOV line of one narrow-lane search (@ref AmbiguityResolverConfig::log_search_covariance).
 *
 * Format: @c "NLCOV tow=<s> n=<n> pairs=[<sat_i>-<sat_ref> ...] y=[<N_1> ...] q=[<upper triangle>]
 * qf=[<upper triangle>]", the triangles row by row (Q(0,0) Q(0,1) ... Q(0,n-1) Q(1,1) ... Q(n-1,n-1)),
 * n (n + 1) / 2 values each, in cycles^2 at six significant digits; @c qf=none when the formal matrix is not
 * of size n.
 *
 * @param tow     Epoch time [s].
 * @param labels  One "sat_i-sat_ref" label per searched pair, in search order (size n).
 * @param y       The searched floats N_1 [cycles] (size n).
 * @param q       The searched covariance, error floor included [cycles^2] (n x n).
 * @param q_formal The covariance before the floor [cycles^2] (n x n), or an empty matrix.
 * @return The line, without a trailing newline.
 */
std::string formatSearchCovarianceLine(double tow, const std::vector<std::string>& labels, const Eigen::VectorXd& y,
                                       const Eigen::MatrixXd& q, const Eigen::MatrixXd& q_formal);

struct WlBranchDecision {
    WlBranchChoice integer{ WlBranchChoice::None };   ///< The chosen integer.
    WlBranchReason reason{ WlBranchReason::Undecided }; ///< The row of the decision table that fired.
    bool           code_admits{ false };              ///< The code admits W0: the rule in force does, or WlCodeForm::added.
    bool           rule_admits{ false };              ///< The rule in force's own verdict.
    WlBranchChoice phase{ WlBranchChoice::None };     ///< The integer the phase is decisive for, or None.
    bool           w1_candidate{ false };             ///< The code does not admit and cannot exclude W1 (@c 1 - |d| <= 3 sigma_w).
    bool           cap_admits{ false };               ///< The fixed rule's verdict (|d| + 3 sigma_w <= wl_max_frac), whichever form decided.
    double         p_wrong{ std::numeric_limits<double>::quiet_NaN() }; ///< The rounding failure probability (computed with the rounding form only).
};

/**
 * @brief Which form the code's admission takes in @ref decideWlBranch
 *        (@ref AmbiguityResolverConfig::wl_admit_sigma_test).
 *
 * Default: the fixed rule |d| + 3 sigma_w <= wl_max_frac.  With @c by_sigma, the code admits
 * by @ref wlCodeAdmitsBySigma at the receiver class's @c scale and the rate @c alpha.
 */
struct WlCodeForm {
    bool   by_sigma{ false };   ///< The fraction over its scaled sigma in place of the fixed rule.
    double scale{ 1.0 };        ///< The receiver class's wide-lane error scale, >= 1.
    double alpha{ 0.01 };       ///< False-refusal rate per row.
    bool   by_rounding{ false };    ///< The rounding failure probability against @c rounding_alpha (overrides @c by_sigma).
    double rounding_alpha{ 1e-3 };  ///< The level of the rounding form (AmbiguityResolverConfig::wl_rounding_alpha).
    double rounding_scale{ 1.0 };   ///< What the rounding form multiplies the stated sigma by, >= 1 (AmbiguityResolverConfig::wl_rounding_receiver_scale).
    bool   added{ false };          ///< The code admits whatever the rule says (AmbiguityResolverConfig::wl_rounding_adds: the rounding form has held).
};

/**
 * @brief The wide-lane decision of one satellite pair by the code and the
 *        ionosphere-free phase (@ref AmbiguityResolverConfig::wl_branch_check).
 *
 * A pure function of the pair's numbers, so the decision table is testable without a
 * filter and without state.  With @c W0 = round(w), @c d = w - W0 and @c W1 = W0 + 1 for
 * d >= 0 (else W0 - 1), evaluated in this order:
 *
 *  1. @p w or @p sigma_w not finite: not admitted (@c NotFinite).
 *  2. @c 1 + |d| <= 3 sigma_w: not admitted (@c Reach).
 *  3. The code admits (@c |d| + 3 sigma_w <= @p wl_max_frac); W1 is then never a candidate:
 *     a. the phase is decisive for W1: no integer this epoch (@c Contradiction);
 *     b. otherwise W0 (@c Code).
 *  4. The code does not admit:
 *     a. the phase is decisive for W0: W0 (@c PhaseW0);
 *     b. the phase is decisive for W1 and W1 is a candidate (@c 1 - |d| <= 3 sigma_w):
 *        W1 (@c PhaseW1);
 *     c. otherwise not admitted (@c Undecided).
 *
 * The result is the provisional decision of one epoch.  Rows 3a, 4a and 4b take effect
 * only after the phase has persisted (@ref stepWlBranchPersistence).
 *
 * The phase is decisive for an integer when @c |r| + 3 sigma_n <= gap / 2, with @c r
 * the fraction of its N_1 float.  For fractions that belong to one float (they differ
 * by the wide-lane shift) it cannot be decisive for both integers; for inputs that
 * claim it is, the function treats the phase as decisive for neither.
 *
 * @param w           Float wide lane of the pair [cycles].
 * @param sigma_w     Formal sigma of @p w [cycles].
 * @param r0          Fraction (N_1 float minus its nearest integer) for W0 [cycles].
 * @param r1          The same for W1 [cycles].
 * @param sigma_n     Sigma of the N_1 float of the iono-free row, with the
 *                    narrow-lane error floor in quadrature [cycles].
 * @param gap         Branch gap, the distance of the wide-lane shift of the N_1
 *                    float from an integer [cycles].
 * @param wl_max_frac The code's admission limit (@ref AmbiguityResolverConfig::wl_max_frac).
 * @param form        The form of the code's admission in row 3 (default: the fixed rule with
 *                    @p wl_max_frac); the fixed rule's verdict is reported in @c cap_admits
 *                    either way.
 * @return The chosen integer, the reason, the code's own verdict and the phase's integer.
 */
WlBranchDecision decideWlBranch(double w, double sigma_w, double r0, double r1,
                                double sigma_n, double gap, double wl_max_frac,
                                const WlCodeForm& form = {});

/// The reason of a decision as the one short word of the @c WLBRANCH line.
const char* wlBranchReasonWord(WlBranchReason reason);

/// The run of one satellite pair over which the phase has been decisive for one integer.
struct WlBranchRun {
    long   integer{ 0 };    ///< The wide-lane integer the phase is decisive for.
    double began_s{ 0.0 };  ///< Epoch the current run began [s, continuous GPS seconds].
    double last_s{ 0.0 };   ///< Epoch of the last decisive evaluation [s, continuous GPS seconds].
};

/// The outcome of one @ref stepWlBranchPersistence.
struct WlBranchPersistStep {
    bool        keep{ false };       ///< False: erase the entry; true: store @ref run.
    WlBranchRun run;                 ///< The updated entry (valid when @ref keep).
    bool        ripe{ false };       ///< The run has reached the persistence time.
    double      persisted_s{ 0.0 };  ///< Seconds the phase has been decisive for this integer (0 when not).
};

/**
 * @brief One step of the persistence of the phase's decision for a satellite pair.
 *
 * A pure function of the stored run, this epoch's evaluation and the clock.  When the
 * phase is not decisive the entry is erased.  When it is decisive for @p integer the run
 * continues if the stored entry holds the same integer and the time since its last
 * decisive evaluation lies in [0, max(@p persist_s, 1 s)], otherwise it restarts at
 * @p now_s (a time that runs back restarts it too).  The clock is continuous GPS seconds,
 * so a run continues across the week's roll.  The step is ripe when the run has lasted
 * @p persist_s; 0 is ripe at once.
 *
 * @param entry     The pair's stored run, or none.
 * @param decisive  True when the phase is decisive for an integer this epoch.
 * @param integer   That integer (used only when @p decisive).
 * @param now_s     The epoch [s, continuous GPS seconds].
 * @param persist_s Persistence time [s], >= 0.
 * @return The updated entry or its erasure, whether it is ripe, and the run length.
 */
WlBranchPersistStep stepWlBranchPersistence(const std::optional<WlBranchRun>& entry,
                                            bool decisive, long integer,
                                            double now_s, double persist_s);

/// The run counters of the wide-lane decision (@ref AmbiguityResolverConfig::wl_branch_check).
struct WlBranchCounters {
    long long evaluated{ 0 };            ///< Pairs the decision evaluated.
    long long by_phase{ 0 };             ///< Pairs admitted only by the phase, after it persisted (rows PhaseW0 and PhaseW1).
    long long contradictions{ 0 };       ///< Persisted contradictions (the code admitted W0, the phase stayed decisive for W1).
    long long waiting{ 0 };              ///< Pair-epochs held back because the phase had not yet persisted.
    long long refused_reach{ 0 };        ///< Pairs refused because three integers lie within reach.
    long long satellites_returned{ 0 };  ///< Satellite returns for a code-bias reset (one per satellite per epoch).
};

/// Wide lanes counted two ways.
struct WlLaneCount {
    long long             epochs{ 0 };   ///< Satellite-epochs.
    std::set<std::string> satellites;    ///< The satellites, each once.

    /// Count one satellite at one epoch.
    void add(const std::string& sat) {
        ++epochs;
        satellites.insert(sat);
    }
};

/// The refused searches repeated over the lanes of the rule in force
/// (@ref AmbiguityResolverConfig::wl_rounding_adds; all zero with the key off).
struct WlSecondSearchCounters {
    long long searches{ 0 };                       ///< Second searches.
    std::map<std::string, long long> refused_by;   ///< Of them, by the test that had refused the larger set.
    long long passed{ 0 };                         ///< Of them, those accepted.
    long long first_set{ 0 };                      ///< Of the accepted, those with no satellite held before.
    long long added{ 0 };                          ///< Of the other accepted, those that fix a satellite not yet held.
};

/// The run counters of the wide-lane admission by the rounding failure probability
/// (@ref AmbiguityResolverConfig::wl_admit_rounding_test; all zero with the key off).
struct WlRoundingCounters {
    long long tested{ 0 };               ///< Pair-epochs tested (finite float and sigma).
    long long passed{ 0 };               ///< Pair-epochs with P_wrong <= alpha, and settled under wl_rounding_settle_test (the verdict of one epoch).
    long long waiting{ 0 };              ///< Pair-epochs that passed but had not yet held for wl_branch_persist_s.
    long long admitted{ 0 };             ///< Pair-epochs admitted by the code after the run had held.
    long long admitted_cap_refuses{ 0 }; ///< Of them, pair-epochs the fixed rule would have refused.
    long long refused_cap_admits{ 0 };   ///< Pair-epochs the fixed rule would have admitted and the test refused.
    // wl_rounding_settle_test (zero with that key off); a held pair is in none of them
    long long settle_tested{ 0 };        ///< Pair-epochs with an earlier epoch to compare with.
    long long settle_unmeasured{ 0 };    ///< Pair-epochs without one, which pass.
    long long settle_refused{ 0 };       ///< Of the tested, those whose float had not settled.
    long long settle_refused_odds{ 0 };  ///< Of the refused, those whose odds passed: what the settle test keeps out.
    // wl_rounding_adds (empty with that key off; waiting, admitted and admitted_cap_refuses are then zero).  Held pairs
    // are among the admitted, and an admission is the code's word: the newcomer test comes after it.
    WlLaneCount by_rule;                 ///< Admitted by the rule in force alone.
    WlLaneCount by_rounding;             ///< Admitted by the rounding form alone.
    WlLaneCount by_both;                 ///< Admitted by both.
    WlLaneCount unripe;                  ///< The rounding form passes and has not yet held for wl_branch_persist_s.
    WlLaneCount contradicted;            ///< It has held, and the phase is decisive for the neighbour: neither integer.
    WlLaneCount overruled;               ///< Let in by the rounding form alone, and the phase later settled on another integer.
    WlSecondSearchCounters second;       ///< The refused searches repeated over the lanes of the rule in force.
    // wl_rounding_receiver_scale (empty with that key off)
    WlLaneCount   refused_by_scale;      ///< The odds pass at the stated sigma and fail at the enlarged one.
    WlScaleCensus scale;                 ///< The receiver's scale over the run.
};

/// What the settle test did to the wide lanes of newcomers (@ref AmbiguityResolverConfig::wl_newcomer_settle_test; empty
/// with the key off).
struct WlNewcomerCounters {
    long long tested{ 0 };               ///< Satellite-epochs tested: the rule admitted the wide lane, a set was held.
    long long refused{ 0 };              ///< Of them, those refused.
    /// The satellites refused at least once, each with whether it was admitted later.
    std::map<std::string, bool> satellites;
};

/// The wide-lane rule of one signal pair, and what it did (@ref AmbiguityResolverConfig::wl_rounding_scope).
struct WlSignalPairRule {
    double    half_gap{ 0.0 };           ///< @ref wlPhaseHalfGap of its frequencies [cycles].
    bool      by_rounding{ false };      ///< It gets the rounding test.
    long long tested{ 0 };               ///< Satellite-pair epochs.
    long long admitted{ 0 };             ///< Of them, those whose wide lane the code admitted.
};

/// The outcome of the admission of one extra-wide lane (@ref admitExtraWideLane).
struct ExtraWideLaneAdmission {
    bool admitted{ false };   ///< The extra-wide lane is close enough to an integer.
    long integer{ 0 };        ///< round(e); meaningful only when @c admitted.
};

/**
 * @brief Admission of one extra-wide lane (@ref AmbiguityResolverConfig::extra_signals).
 *
 * The extra-wide lane @p e of a signal against the lower primary signal is a difference
 * of two cycle counts, so it is an integer in the absence of errors and needs no
 * division by a frequency difference: unlike the iono-free N_1 row, two nearby
 * frequencies cannot amplify an error here, and no amplification guard is applied.
 * Admitted when both numbers are finite and @c |e - round(e)| + 3 sigma_e <= wl_max_frac.
 *
 * @param e            Float extra-wide lane [cycles].
 * @param sigma_e      Its formal sigma [cycles].
 * @param wl_max_frac  The admission limit (@ref AmbiguityResolverConfig::wl_max_frac).
 * @return Whether it is admitted, and round(e).
 */
ExtraWideLaneAdmission admitExtraWideLane(double e, double sigma_e, double wl_max_frac);

/// What @ref rekeyHeldPairsToReference did to the held-pair memory at one change of the search reference.
struct HeldPairRekey {
    int  rekeyed{ 0 };     ///< Entries now keyed on the new reference (the old reference's own pair included).
    int  dropped{ 0 };     ///< Entries removed because the new reference had no remembered pair against the old one.
};

/**
 * @brief Re-key the held-pair memory at a change of the search reference
 *        (@ref AmbiguityResolverConfig::search_includes_pivot).
 *
 * The memory holds, per "sat_i|sat_ref|sig_hi|sig_lo", the integers of a held double difference (i - ref).  At a change
 * of one group's reference from @p r_old to @p r_new, every entry of that group against @p r_old (satellites of
 * @p constellation, higher signal @p sig_hi) is replaced:
 *  - when the bridge (r_new - r_old) with the same two signals is remembered, an entry (i - r_old) becomes
 *    (i - r_new) = (i - r_old) - (r_new - r_old): n1, wl and each extra signal's ewl and n are differences of two
 *    remembered integers (an extra signal the bridge lacks is left out), and the bridge itself becomes
 *    (r_old - r_new) with every integer negated.  No integer is asserted that was not held;
 *  - without the bridge, the entry is dropped: the pairs against r_new carry its float and are searched again.
 * Entries of other groups or other references are untouched.
 *
 * @param held           The held-pair memory (modified in place).
 * @param constellation  The group's constellation letter (the first character of a satellite id).
 * @param sig_hi         The group's signal (the held pair's higher-frequency signal).
 * @param r_old          The reference before the change.
 * @param r_new          The reference after the change.
 * @return The counts of re-keyed and dropped entries.
 */
HeldPairRekey rekeyHeldPairsToReference(std::map<std::string, AmbiguityResolution::HeldPairFix>& held,
                                        char constellation, const std::string& sig_hi,
                                        const std::string& r_old, const std::string& r_new);

/**
 * @brief Keep frozen pivots out of the release rule's choice
 *        (@ref AmbiguityResolverConfig::search_includes_pivot).
 *
 * The release rule may choose a reference that most of its held pairs contradict.  A frozen BSSD pivot has no float to
 * refloat (its column is 0 by construction with zero variance), so a chosen frozen pivot is replaced by the
 * non-reference satellites of the contradicted pairs it references.
 *
 * @param chosen        The satellites the release rule chose (@c chooseReleaseSatellites_).
 * @param contradicted  (sat_i, sat_ref) of the contradicted held pairs.
 * @param frozen        The frozen BSSD pivot satellites.
 * @return The satellites to refloat, sorted, without duplicates and without a frozen pivot.
 */
std::vector<std::string> redirectPivotRelease(const std::vector<std::string>& chosen,
                                              const std::vector<std::pair<std::string, std::string>>& contradicted,
                                              const std::set<std::string>& frozen);

/// The run counters of @ref AmbiguityResolverConfig::search_includes_pivot.
struct SearchPivotCounters {
    long long pivot_reference{ 0 };   ///< Group-epochs whose search reference is the frozen pivot.
    long long other_reference{ 0 };   ///< Group-epochs whose reference is another satellite (the pivot failed a filter).
    long long reference_changes{ 0 }; ///< Changes of a group's search reference.
    long long rekeyed{ 0 };           ///< Held-pair entries re-keyed to the new reference.
    long long dropped{ 0 };           ///< Held-pair entries dropped (no bridge to the new reference).
    long long pivot_releases_redirected{ 0 };  ///< Release choices of a frozen pivot replaced by its pairs' satellites.
};

/// One signal of a satellite pair, as @ref splitPrimaryAndExtra reads it.
struct PairSignal {
    std::string signal;   ///< Signal name; its second character is the RINEX band digit ("L5Q" is band 5).
    double      freq{ 0.0 }; ///< Carrier frequency [Hz].
};

/// How @ref splitPrimaryAndExtra divides the signals of one satellite pair.
struct PrimaryExtraSplit {
    bool             usable{ false };  ///< The pair has its primary two signals and is processed.
    int              hi{ -1 };         ///< Index (in the input) of the higher-frequency primary signal.
    int              lo{ -1 };         ///< Index of the lower-frequency primary signal.
    std::vector<int> extras;           ///< Indices of every other signal, in input order.
};

/**
 * @brief Split the signals of one satellite pair into its primary two and the extras
 *        (@ref AmbiguityResolverConfig::extra_signals).
 *
 * With a @p primary_bands entry for @p system_name, the primary signals are the first
 * signal on each of the entry's two band digits; every other signal is an extra.  The
 * pair is usable only when both primary signals exist.  Without an entry for the
 * constellation (or with an empty table, the key-off call) the pair is usable only when
 * it has exactly two signals, both primary, as before the key existed.  The higher
 * frequency of the two primary signals is @c hi (on equal frequencies the second input).
 *
 * @param system_name    Constellation name as @c systemName spells it.
 * @param signals        The pair's signals.
 * @param primary_bands  Constellation name to two band digits.
 * @return The split; @c usable false when the pair is skipped.
 */
PrimaryExtraSplit splitPrimaryAndExtra(const std::string& system_name,
                                       const std::vector<PairSignal>& signals,
                                       const std::map<std::string, std::string>& primary_bands);

/// The run counters of the extra signals (@ref AmbiguityResolverConfig::extra_signals).
struct ExtraSignalCounters {
    long long evaluated{ 0 };         ///< Extra-wide lanes evaluated (one per extra signal per pair-epoch).
    long long admitted{ 0 };          ///< Of those, admitted.
    long long fixed{ 0 };             ///< Extra signals given an integer by an accepted fix.
    long long releases_caused{ 0 };   ///< Held pairs contradicted by a held extra-wide lane (counted per pair-epoch).
    long long float_pairs{ 0 };       ///< Pair-epochs processed on their primary pair with float extra signals (third_signal_float).
    long long float_signals{ 0 };     ///< Extra signals left float in those pair-epochs.
};

// ---------------------------------------------------------------------------
// Conditioning of a search covariance (the QBCOND diagnostic)
// ---------------------------------------------------------------------------

/**
 * @brief Eigenvalue spread of a cycle-domain ambiguity covariance (the QBCOND line).
 *
 * Every fix site of the resolver evaluates it on the matrix MLAMBDA searches, before the
 * fix and on the matrix rebuilt from the fixed covariance.  The comparison shows whether
 * the Joseph-form pseudo-observation leaves the matrix well-conditioned for the next epoch
 * or collapses it as a back-substitution would.
 */
struct QbCond {
    double cond   = 0.0;   ///< lambda_max / lambda_min [-]; infinite when lambda_min <= 0.
    double lo     = 0.0;   ///< Smallest eigenvalue [cycles^2].
    double hi     = 0.0;   ///< Largest eigenvalue [cycles^2].
    double sig_lo = 0.0;   ///< sqrt(lo): sigma of the tightest direction [cycles]; 0 when lo <= 0.
    double sig_hi = 0.0;   ///< sqrt(hi): sigma of the loosest direction [cycles]; 0 when hi <= 0.
};

/**
 * @brief Eigen-decompose a cycle-domain ambiguity covariance (read through its symmetric part).
 *
 * Read-only: the eigenvalues are computed on a copy.
 *
 * @param Qb_cycles The covariance [cycles^2], n x n.
 * @return The spread; all zeros on an empty or non-finite matrix or a failed decomposition.
 */
QbCond qbCondition(const Eigen::MatrixXd& Qb_cycles);

/**
 * @brief Rebuild the cycle-domain DD ambiguity covariance from a full state covariance.
 *
 * The differencing and wavelength scaling of the per-band search: entry (i, j) is
 * @f$(P_{ii'} - P_{ir'} - P_{ri'} + P_{rr'}) / (\lambda_i \lambda_j)@f$ with i, r the two
 * state indices of pair i and i', r' those of pair j.  The result is symmetrized.
 *
 * @tparam PairVec      A sequence of items with @c state_idx_i and @c state_idx_ref.
 * @param P             Full state covariance [m^2].
 * @param pairs         The DD pairs.
 * @param pair_lambda   Wavelength of each pair [m].
 * @return The covariance [cycles^2], pairs.size() square.
 */
template <typename PairVec>
Eigen::MatrixXd rebuildQbCycles(const Eigen::MatrixXd& P,
                                const PairVec& pairs,
                                const std::vector<double>& pair_lambda) {
    const int nb = static_cast<int>(pairs.size());
    Eigen::MatrixXd Q(nb, nb);
    for (int i = 0; i < nb; ++i) {
        for (int j = 0; j < nb; ++j) {
            const int ii = pairs[i].state_idx_i,  ir = pairs[i].state_idx_ref;
            const int ji = pairs[j].state_idx_i,  jr = pairs[j].state_idx_ref;
            Q(i, j) = (P(ii, ji) - P(ii, jr) - P(ir, ji) + P(ir, jr))
                      / (pair_lambda[i] * pair_lambda[j]);
        }
    }
    return 0.5 * (Q + Q.transpose());
}

/**
 * @brief MLAMBDA integer ambiguity resolver.
 *
 * Workflow:
 *   1. Extract the SD ambiguity sub-vector and sub-covariance from the filter.
 *   2. Form DD ambiguities against one pivot per (constellation, signal) group,
 *      the highest-elevation satellite.
 *   3. Apply MLAMBDA (LDL decomposition + Z-decorrelation + ILS search).
 *   4. Validate: ratio s2/s1 >= threshold (and not above ratio_upper_bound),
 *      bootstrap success rate >= min_success_rate, and per-entry
 *      |float − fixed| <= nl_max_per_pair_frac.
 *   5. Compute the fixed-ambiguity state and covariance.
 *   6. Optionally apply fix-and-hold constraints (see @ref holdAmbiguities for
 *      what the SD path applies).
 */
class AmbiguityResolver {
public:
    /**
     * @brief Construct the resolver.
     * @param config    AR configuration parameters.
     * @param log_manager  Logging facility.
     */
    AmbiguityResolver(const AmbiguityResolverConfig& config, LogManager& log_manager);

    /**
     * @brief Attempt to resolve integer ambiguities.
     *
     * With @c wl_only set, or under the NlWl ambiguity basis, the MW integers are
     * applied as pseudo-observations and no LAMBDA search runs.
     *
     * @param state_manager   Current filter state (provides ambiguity indices).
     * @param observations    Modeled observations for this epoch (for elevation, satellite info).
     * @param wl_ambiguities  Resolved SD WL integers from the MW detector.
     *                        Keys are "SAT_SIG1_SIG2" (e.g. "G01_L1C_L2W"),
     *                        values are the rounded SD WL integer.  When the map
     *                        is non-empty, the two-step WL/NL search is used: the
     *                        WL is fixed from MW and only N_1 is searched with
     *                        LAMBDA, one search dimension per satellite pair
     *                        instead of two.  If that search fails, the result
     *                        stays float; there is no fallback to the
     *                        unconstrained per-band search.
     * @param wl_fractions    Per-arc WL fractional residuals (same keys as
     *                        @p wl_ambiguities), used by the @c wl_max_frac gate.
     * @param wl_quality      Per-arc MW quality, used by the @c wl_only_ffr gate.
     * @return AmbiguityResolution result.
     */
    AmbiguityResolution resolve(const StateManager& state_manager,
                                const std::vector<PppObservation>& observations,
                                const std::map<std::string, int>& wl_ambiguities,
                                const std::map<std::string, double>& wl_fractions = {},
                                const std::map<std::string, WlArcQuality>& wl_quality = {});

    /**
     * @brief Attempt to resolve integer ambiguities (no WL constraint).
     *
     * @param state_manager   Current filter state (provides ambiguity indices).
     * @param observations    Modeled observations for this epoch (for elevation, satellite info).
     * @return AmbiguityResolution; @c success=false (the caller keeps the float
     *         state) when AR is disabled, a convergence guard is still active,
     *         there are no candidates, or an acceptance gate fails.
     */
    AmbiguityResolution resolve(const StateManager& state_manager,
                                const std::vector<PppObservation>& observations);

    /**
     * @brief Attempt to resolve integer ambiguities for baseline (DD) mode.
     *
     * Sister entry point to @c resolve() that consumes ambiguity states
     * keyed in DD form (@c "DD|cons|sat_i|rov_code|pivot") directly.
     * Unlike the PPP/PPP-RTK path, no SD subtraction is applied: the
     * state values are already DD-differenced floats in meters.  The
     * meter-valued floats are converted to integer cycles using the
     * per-pair carrier wavelength before MLAMBDA, then the integer fix
     * is multiplied back to meters for the back-substitution step.
     *
     * Only DDs whose four observations (rov_i, rov_p, ref_i, ref_p)
     * all use the same RINEX code are integer-cycle.  Anything else
     * carries a residual receiver IFB or satellite DCB term that
     * prevents the float from rounding to integer.  Those DD ambiguity
     * keys must be passed in @p exclude_keys and are skipped from the
     * candidate set.
     *
     * @param state_manager  Filter state holding DD ambiguity entries.
     * @param observations   Rover-side modeled observations (used for
     *                       elevation lookups; reference-side elevations
     *                       are nearly identical on short baselines).
     * @param exclude_keys   DD ambiguity keys to skip (typically
     *                       MeasurementModel::getNonIntegerCapableDdAmbiguityKeys()).
     * @return AmbiguityResolution; @c success=false when there are too
     *         few candidates, the ratio test fails, or MLAMBDA cannot
     *         decompose the covariance.
     */
    AmbiguityResolution resolveDd(const StateManager& state_manager,
                                  const std::vector<PppObservation>& observations,
                                  const std::set<std::string>& exclude_keys);

    /**
     * @brief Apply fix-and-hold constraints to the filter.
     *
     * Feeds the fixed DD ambiguities back as pseudo-observations (variance
     * @c hold_variance, Joseph-form update) to keep the float ambiguities from
     * drifting away from their integer values.  Runs only when @p resolution
     * succeeded and @c ar_mode is 3; a no-op under the NlWl basis.
     *
     * The held set is exactly @c resolution.fixed_dd_rows: the single-signal DD
     * ambiguities the fix constrained, formed from the epoch's observations with
     * their elevation mask and pivots.  A candidate the fix left out (below the
     * mask, outside a partial subset, without a widelane lock) stays float, and a
     * fix that constrained no single-signal DD (WL-only) holds nothing.
     *
     * The PPP callers install @c resolution.fixed_state in the filter before this
     * call, so the pseudo-observation innovation is zero and the hold tightens the
     * covariance of the fixed DD ambiguities without moving their means.
     *
     * @param state_manager   Filter state to update (modified in place).
     * @param resolution      Result from a previous successful resolve() call.
     */
    void holdAmbiguities(StateManager& state_manager,
                         const AmbiguityResolution& resolution);

    /**
     * @brief Baseline-mode (DD) variant of @c holdAmbiguities.
     *
     * The state ambiguities are already DD-valued, so the
     * pseudo-observation matrix is a simple selector
     * (@c H(k, dd_idx)=1) rather than the (i,-1,ref) row used by the
     * PPP / PPP-RTK SD path.  Every ambiguity whose key starts with
     * @c "DD|" and whose index falls within @c resolution.fixed_state is held
     * at its @c fixed_state value, including keys excluded from the fix.
     * Runs only when @p resolution succeeded and @c ar_mode is 3.
     *
     * @param state_manager   Filter state to update (modified in place).
     * @param resolution      Result from a previous successful @c resolveDd() call.
     */
    void holdAmbiguitiesDd(StateManager& state_manager,
                           const AmbiguityResolution& resolution);

    /**
     * @brief Refloat every ambiguity of the listed satellites.
     *
     * Calls @c StateManager::resetAmbiguity on each ambiguity key whose satellite is
     * in @p satellites (all signals), so the filter re-seeds them as new arcs.  The
     * PPP callers apply it to @ref AmbiguityResolution::release_satellites after
     * the epoch's fix is installed, so the refloat is not overwritten by
     * @c fixed_covariance.  A satellite without ambiguity states (a pivot) is
     * skipped.
     *
     * @param state_manager  Filter state (modified in place).
     * @param satellites     Satellites to refloat.
     * @param std_m          Ambiguity sigma after the refloat [m].
     * @return Number of ambiguity keys reset.
     */
    int refloatSatellites(StateManager& state_manager,
                          const std::vector<std::string>& satellites,
                          double std_m) const;

    /**
     * @brief Forget the held-pair memory of the listed satellites.
     *
     * A caller that re-floats a satellite outside @c resolve (the consumer's code-bias gap
     * response) calls this as well, so the next hold-release check does not read the
     * re-floated satellite against its old integers and release its partner instead.
     *
     * @param satellites Satellites whose held pairs (as either member) are dropped.
     * @return Number of held pairs dropped.
     */
    int forgetHeldPairs(const std::set<std::string>& satellites);

    /// Satellites refloated so far by @ref AmbiguityResolverConfig::hold_release_cyc.
    int holdReleaseCount() const { return n_hold_releases_; }
    /// Satellites refloated so far by @ref AmbiguityResolverConfig::refloat_partner_signal.
    int partnerReleaseCount() const { return n_partner_releases_; }
    /**
     * @brief Count one hold release by the filter's post-fit screen (filter.trace_postfit_screen).
     *
     * The screen resets a held satellite's phase row outside @c resolve.  The engine reports it here so the
     * release kinds sit together; telemetry only: the held pairs and the held memory are left as they are.
     */
    void notePostFitScreenRelease() { ++n_postfit_screen_releases_; }
    /// Held satellites whose phase row the post-fit screen reset (@ref notePostFitScreenRelease).
    int postFitScreenReleaseCount() const { return n_postfit_screen_releases_; }
    /// Restarts of a third signal alone that requested no partner refloat (@ref
    /// AmbiguityResolverConfig::third_signal_restart_scope).
    int thirdSignalOnlyRestartCount() const { return n_third_only_restarts_; }
    /// True when @ref AmbiguityResolverConfig::third_signal_restart_scope is armed.
    bool thirdSignalRestartScopeActive() const { return config_.third_signal_restart_scope; }

    /// Run counters of the wide-lane decision (all zero with the key off).
    const WlBranchCounters& wlBranchCounters() const { return wl_branch_counters_; }

    /// Run counters of the wide-lane admission by the rounding failure probability (zero with the key off).
    const WlRoundingCounters& wlRoundingCounters() const { return wl_rounding_counters_; }

    /// True when the wide-lane admission by the rounding failure probability is in force
    /// (@ref AmbiguityResolverConfig::wl_admit_rounding_test with @c wl_from_float).
    bool wlRoundingActive() const { return config_.wl_admit_rounding_test && config_.wl_from_float; }

    /// The run-end line of the wide-lane admission by the rounding failure probability; with
    /// @ref AmbiguityResolverConfig::wl_rounding_scope phase_decidable, also the rule of each signal pair and what it did,
    /// and with @ref AmbiguityResolverConfig::wl_rounding_receiver_scale the receiver's scale.
    std::string wlRoundingRunEndLine() const;

    /// True when the rounding form reads the stated sigma enlarged by the receiver's scale
    /// (@ref AmbiguityResolverConfig::wl_rounding_receiver_scale with the rounding form in force).
    bool wlReceiverScaleActive() const { return config_.wl_rounding_receiver_scale && wlRoundingActive(); }

    /**
     * @brief Take over the post-fit rows of the epoch's committed update, for the receiver's scale.
     *
     * Called by the engine once per epoch, ahead of @ref resolve.  Keeps the code and phase rows between two satellites
     * (an undifferenced user has none, and its scale stays 1) until the search of this epoch has read them.  Does nothing
     * unless @ref wlReceiverScaleActive.
     *
     * @param update  The update as applied: row names, post-fit residuals and their stated variances.
     */
    void readPostFitRows(const EpochMeasurement& update);

    /// True when the settle test for a newcomer's wide lane is in force (@ref
    /// AmbiguityResolverConfig::wl_newcomer_settle_test with @c wl_from_float).  Not where
    /// @ref AmbiguityResolverConfig::wl_rounding_settle_test reads every admission already.
    bool wlNewcomerActive() const {
        const bool all_read = config_.wl_admit_rounding_test && config_.wl_rounding_settle_test
                           && config_.wl_rounding_scope == WlRoundingScope::All && !config_.wl_rounding_adds;
        return config_.wl_newcomer_settle_test && config_.wl_from_float && !all_read;
    }

    /// Run counters of the settle test for a newcomer's wide lane (empty with the key off).
    const WlNewcomerCounters& wlNewcomerCounters() const { return wl_newcomer_counters_; }

    /**
     * @brief The run-end line of the settle test for a newcomer's wide lane.
     * @return One line with the satellite-epochs tested and refused, the satellites refused at least once, and how many
     *         of them were admitted later; the others by name.
     */
    std::string wlNewcomerRunEndLine() const;

    /**
     * @brief The run-end line of the wide-lane decision.
     * @return One line with the pairs evaluated, decided by the phase, persisted
     *         contradictions, pair-epochs waiting for persistence, pairs refused for reach
     *         and satellites returned for a reset.
     */
    std::string wlBranchRunEndLine() const;

    /// Run counters of the extra signals (all zero with the key off).
    const ExtraSignalCounters& extraSignalCounters() const { return extra_counters_; }

    /**
     * @brief The run-end line of the extra signals.
     * @return One line with the extra-wide lanes evaluated, admitted, fixed and the held
     *         pairs released because of one.
     */
    std::string extraSignalsRunEndLine() const;

    /// Run counters of the held census and of the endings (measure only).
    const FixQualityCounters& fixQualityCounters() const { return fix_quality_; }

    /**
     * @brief Count "held" from the detached hold's memory instead of a variance (key
     *        @c estimation.ambiguity_resolution.detached_hold).
     *
     * With a memory set, the split of search_unheld_only reads membership of the memory: a
     * double difference is held when both of its satellites are members of its (constellation,
     * signal) group.  The held census (@ref heldSatellites, the trace's n_held) reads the memory
     * per satellite, not per pair against the search's reference: a satellite is held when it
     * is a member (anchor included) of at least two signal groups that hold another satellite,
     * and n_held is the number of such satellites less one (the pairs against one of them).
     * The memory ties its members to each other whatever the search's reference, so a reset or
     * a change of that reference costs the census only the satellite that left the memory.
     * Null (default): the variance test @ref isHeldDdVariance on the search's pairs,
     * byte-identical.
     *
     * @param memory The engine's memory, which outlives the resolver's calls; nullptr to clear.
     */
    void setHeldMemory(const HeldMemory* memory) { held_memory_ = memory; }

    /**
     * @brief The satellites held at the last census: the one held set of the user.
     *
     * Without a memory, the satellites tied to another at the hold scale on two signals or more,
     * whatever the search's reference (see referenceFreeHeldSet_); with the detached hold's
     * memory, its members on two signal groups or more.  Read by the unrecorded rule's teardown
     * (its forget list), the float phase scale, the ionosphere file constraint and the jump
     * test's counters.
     */
    const std::set<std::string>& heldSatellites() const { return held_sats_prev_; }

    /// Run counters of the search over the not-yet-held candidates (zero with the key off).
    const UnheldSearchCounters& unheldSearchCounters() const { return unheld_counters_; }

    /// True when the search over the not-yet-held candidates is in force (search_unheld_only).
    bool unheldSearchActive() const { return config_.search_unheld_only; }

    /// True when any fixing-gate form is armed (no_ratio_upper_bound, nl_pair_sigma_test,
    /// wl_admit_sigma_test).
    bool fixingGateFormsActive() const {
        return config_.no_ratio_upper_bound || config_.nl_pair_sigma_test || config_.wl_admit_sigma_test
            || config_.success_rate_replaces_sigma_gate;
    }

    /// True when the pair test has its floor for settled arcs (nl_pair_test_floor_cyc, with nl_pair_sigma_test).
    bool pairTestFloorActive() const { return config_.nl_pair_sigma_test && config_.nl_pair_test_floor.cyc > 0.0; }

    /// True when the pair form's settle or common-fraction condition is in force (each needs
    /// nl_pair_sigma_test).
    bool pairConditionsActive() const {
        return config_.nl_pair_sigma_test
            && (config_.nl_pair_settle_test || config_.nl_pair_common_test || config_.nl_pair_small_call_odds);
    }

    /**
     * @brief The run-end line of the pair form's settle, common-fraction and small-call conditions: calls
     *        tested and refused by each, and the refusals of calls the fixed cap would have admitted.
     *
     * A call counts once per condition, however many pivot groups it has.  A run in which the common-fraction or the
     * small-call condition tested calls of more than one pivot group (two constellations) ends the line with the number
     * of those calls and, over them, the groups each of the two tested and refused; any other run has no such clause.
     * Two more clauses then give the verdict of the common-fraction condition and of the small-call rule on those calls
     * in each of their scopes (nl_pair_common_scope, nl_pair_small_call_scope), the one in force and the two that are not.
     * A run that admitted arcs which the conditional scope reads given the others' integers says how many, and how many of
     * them are over kGivenArcFarSigma of their sigmas; with a bound on that fit, how many calls it refused that the odds
     * admit.
     * With nl_pair_held_through_reference, a run in which a hold was carried through a change of reference satellite
     * (@ref candidateHeld_) says how often.  With the pair test's floor, the last clause says what it did.
     *
     * @return One line; written only when @ref pairConditionsActive or @ref pairTestFloorActive.
     */
    std::string pairConditionsRunEndLine() const;

    /// True when the search includes the pivot's own pair (search_includes_pivot).
    bool searchPivotActive() const { return config_.search_includes_pivot; }

    /// The run counters of search_includes_pivot.
    const SearchPivotCounters& searchPivotCounters() const { return search_pivot_counters_; }

    /**
     * @brief The run-end line of search_includes_pivot: group-epochs with the pivot as the search reference and with
     *        another reference, reference changes, held-pair entries re-keyed and dropped, release choices redirected.
     * @return One line; written only when @ref searchPivotActive.
     */
    std::string searchPivotRunEndLine() const;

    /// The run counters of the fixing-gate forms.
    const FixingGateCounters& fixingGateCounters() const { return fixing_gate_counters_; }

    /**
     * @brief The run-end line of the fixing-gate forms: searches passed on above the old
     *        ratio bound, pair-test calls and refusals against the fixed cap's verdicts, and
     *        wide-lane rows admitted or refused against the fixed rule's verdicts.
     * @return One line; written only when @ref fixingGateFormsActive.
     */
    std::string fixingGatesRunEndLine() const;

    /**
     * @brief The run-end line of the search over the not-yet-held candidates.
     * @return One line with the searches, those with every candidate held, the free
     *         searches, the fixes, the pairs installed, the held candidates that
     *         conditioned them, the would-have-fired count of the ratio upper bound and
     *         the degenerate refusals.
     */
    std::string unheldSearchRunEndLine() const;

    /// True when the search per constellation is in force (fix_by_constellation).
    bool fixByConstellationActive() const { return config_.fix_by_constellation; }

    /// Run counters of the search per constellation, by RINEX letter (empty with the key off).
    const std::map<char, ConstellationSplitCounters>& splitCounters() const { return split_counters_; }

    /**
     * @brief The run-end line of the search per constellation.
     * @return One line with, per constellation in letter order, the parts searched, fixed
     *         and refused by cause (non-zero endings), the candidates fixed, the census
     *         epochs and held pair-epochs, and the held set's starts and ends by cause;
     *         "no constellation searched" when there is none.
     */
    std::string fixByConstellationRunEndLine() const;

    /**
     * @brief The run-end line of the resolver's endings and of the held census.
     * @return One line with the resolver calls by ending (non-zero ones, in the order of
     *         @ref ArEnding), the census epochs with a held pair and their share, the held
     *         pair-epochs, and the held set's joins and leaves by cause.
     */
    std::string fixQualityRunEndLine() const;

    /**
     * @brief True when the extra signals are in force.
     * @return @c extra_signals together with @c wl_from_float, which the extra-wide lanes need.
     */
    bool extraSignalsActive() const { return config_.extra_signals && config_.wl_from_float; }

    /// True when a pair is split on @ref AmbiguityResolverConfig::primary_bands: with the extra signals, or with
    /// their float form (@ref AmbiguityResolverConfig::third_signal_float).
    bool primarySplitActive() const { return extraSignalsActive() || config_.third_signal_float; }

    /// True when the extra-wide lane is decided first (@ref AmbiguityResolverConfig::ewl_decided_first with the extra
    /// signals in force).
    bool ewlFirstActive() const { return extraSignalsActive() && config_.ewl_decided_first; }

    /**
     * @brief The satellites whose third-signal phase bias the product marks unsettled this epoch
     *        (@ref AmbiguityResolverConfig::band5_unsettled_response); replaced each epoch by the engine.
     * @param sats Satellite IDs.
     */
    void setUnsettledThirdSignal(std::set<std::string> sats) { unsettled_third_ = std::move(sats); }

    /**
     * @brief The run-end line of the extra-wide lane decided first: calls, admissions, held rows, refusals by test
     *        and releases by edge.
     * @return One line; written only when @ref ewlFirstActive.
     */
    std::string ewlFirstRunEndLine() const;

    /// True when the ratio test is read as odds (@ref AmbiguityResolverConfig::ratio_odds_form).
    bool ratioOddsActive() const { return config_.ratio_odds_form; }

    /// The run-end line of the ratio test as odds: searches tested, and admissions and refusals against the ratio's.
    std::string ratioOddsRunEndLine() const;

    /**
     * @brief True when the wide-lane decision is in force.
     * @return @c wl_branch_check together with @c wl_from_float and @c nl_iono_free_row,
     *         which the decision needs.
     */
    bool wlBranchActive() const {
        return config_.wl_branch_check && config_.wl_from_float && config_.nl_iono_free_row;
    }

    /**
     * @brief Get the current AR configuration.
     * @return Reference to the stored configuration; valid for the lifetime of this resolver.
     */
    const AmbiguityResolverConfig& getConfig() const { return config_; }

    /**
     * @brief Update the AR configuration.
     * @param config New AR configuration; copied, and used from the next resolve call on.
     */
    void setConfig(const AmbiguityResolverConfig& config) { config_ = config; }

private:
    // Test seam: the MLAMBDA unit tests (tests/test_estimation_core.cpp)
    // exercise the private static numerical kernels below in isolation with
    // synthetic matrices.  Befriending the access shim grants that access
    // without widening the public API; it has no effect on production
    // translation units (the type is only ever defined in the test binary).
    friend struct MlambdaTestAccess;
    /// Test seam for nlRowCoefficients (@c GnssProcessor::AmbiguityResolver::nlRowCoefficients) (tests/test_nl_search_row.cpp).
    friend struct NlRowTestAccess;
    /// Test seam for wlArcSuccessRate_ (@c GnssProcessor::AmbiguityResolver::wlArcSuccessRate_) (tests/test_wl_only_ffr.cpp).  A field
    /// run can show only that nothing went wrong, not that the WL-only acceptance
    /// gate fails safe, so a unit test pins that behaviour.
    friend struct WlFfrTestAccess;
    /// Test seam for @ref floatWidelane_ and @ref addSharedReferenceFloor_
    /// (tests/test_ar_float_widelane.cpp).
    friend struct ArFloatWlTestAccess;
    /// Test seam for the held-pair release (tests/test_ar_hold_release.cpp).
    friend struct ArHoldReleaseTestAccess;
    /// Test seam for the wide-lane decision through @ref resolveWlConstrained
    /// (tests/test_ar_wl_branch.cpp).
    friend struct ArWlBranchTestAccess;
    /// Test seam for the wide-lane admission by the rounding failure probability
    /// (tests/test_ar_wl_rounding.cpp).
    friend struct ArWlRoundingTestAccess;
    /// Test seam for the NLCOV line through @ref resolveWlConstrained
    /// (tests/test_ar_search_covariance_log.cpp).
    friend struct ArSearchCovarianceTestAccess;
    /// Test seam for the extra signals through @ref resolveWlConstrained
    /// (tests/test_ar_extra_signals.cpp).
    friend struct ArExtraSignalsTestAccess;
    /// Test seam for the stages of @ref resolveWlConstrained (tests/support/ArWlcStageAccess.hpp).
    friend struct ArWlcStageTestAccess;
    /// Test seam for the held census and the endings (tests/test_ar_fix_quality.cpp).
    friend struct ArFixQualityTestAccess;
    /// Test seam for the search over the not-yet-held candidates (tests/test_ar_unheld_search.cpp).
    friend struct ArUnheldSearchTestAccess;
    /// Test seam for the search per constellation (tests/test_ar_fix_by_constellation.cpp).
    friend struct ArFixByConstellationTestAccess;
    /// Test seam for the pair builder under search_includes_pivot (tests/test_ar_search_pivot.cpp).
    friend struct ArSearchPivotTestAccess;
    /// Test seam for the arc age and information (tests/test_ar_arc_age.cpp).
    friend struct ArArcAgeTestAccess;

    // -----------------------------------------------------------------------
    // WL-constrained N_1 search functional
    // -----------------------------------------------------------------------

    /**
     * @brief Coefficients that define which row of the (L1,L2) ambiguity plane
     *        observes the narrow-lane integer N_1, once the widelane is known.
     *
     * All four are exact functions of the frequency pair.  t_1 (@c GnssProcessor::AmbiguityResolver::NlRowCoefficients::t_1) / t_2 (@c GnssProcessor::AmbiguityResolver::NlRowCoefficients::t_2)
     * carry DD ambiguities from metres into search cycles; @c shift and
     * bt_2 (@c GnssProcessor::AmbiguityResolver::NlRowCoefficients::bt_2) undo the known-widelane displacement in each direction.
     */
    struct NlRowCoefficients {
        double t_1;    ///< Row entry on the higher-frequency DD [1/m].
        double t_2;    ///< Row entry on the lower-frequency DD [1/m].
        double shift;  ///< y_search = y_reduced + shift·WL ≡ N_1; also N_1 = y_reduced_fixed + shift·WL.
        double bt_2;   ///< N_2 = y_reduced_fixed + bt_2·WL.  Algebraically shift − 1.
    };

    /**
     * @brief Build the N_1 search-row coefficients for one dual-frequency pair.
     *
     * @param f1        Higher frequency [Hz].
     * @param f2        Lower frequency [Hz].
     * @param lam1      Wavelength on @p f1 [m].
     * @param lam2      Wavelength on @p f2 [m].
     * @param iono_free Select the exact iono-free row @f$(f_1^2,-f_2^2)/(f_1^2-f_2^2)@f$
     *                  instead of the narrowlane row @f$(f_1,f_2)/(f_1+f_2)@f$.
     *                  See @ref AmbiguityResolverConfig::nl_iono_free_row.
     * @return The four coefficients; both rows target the same integer N_1.
     *
     * @note Caller must reject a pair with @f$f_1 \le f_2@f$ before requesting
     *       the iono-free row, which divides by @f$f_1-f_2@f$.
     */
    static NlRowCoefficients nlRowCoefficients(double f1, double f2,
                                               double lam1, double lam2,
                                               bool iono_free);

    // -----------------------------------------------------------------------
    // MLAMBDA core routines
    // -----------------------------------------------------------------------

    /**
     * @brief LDL^T decomposition of a positive-definite matrix.
     * @param Q  Input covariance matrix (n x n).
     * @param L  Output lower-triangular unit matrix.
     * @param d  Output diagonal vector.
     * @return True on success, false if matrix is not positive definite.
     */
    static bool ldlDecompose(const Eigen::MatrixXd& Q,
                             Eigen::MatrixXd& L, Eigen::VectorXd& d);

    /**
     * @brief MLAMBDA lattice reduction (decorrelation).
     * @param[in,out] L  Lower-triangular matrix (modified in place).
     * @param[in,out] d  Diagonal vector (modified in place).
     * @param[out]    Z  Integer transformation matrix.
     */
    static void reduction(Eigen::MatrixXd& L, Eigen::VectorXd& d,
                          Eigen::MatrixXd& Z);

    /**
     * @brief Integer least-squares search (modified Schnorr-Euchner).
     * @param L     Reduced lower-triangular matrix.
     * @param d     Reduced diagonal vector.
     * @param zs    Float DD ambiguity in Z-transformed space.
     * @param zn    Output: best m integer candidates (n x m).
     * @param sq    Output: squared distances for each candidate.
     * @param m     Number of candidates to find (default 2 for ratio test).
     * @return Number of candidates found.
     */
    static int search(const Eigen::MatrixXd& L, const Eigen::VectorXd& d,
                      const Eigen::VectorXd& zs,
                      Eigen::MatrixXd& zn, Eigen::VectorXd& sq, int m = 2);

    /**
     * @brief Full MLAMBDA: decompose, reduce, search, back-transform.
     * @param a     Float DD ambiguity vector.
     * @param Q     DD ambiguity covariance matrix.
     * @param afix  Output: best integer candidate.
     * @param s     Output: squared distances [s1, s2] for ratio test.
     * @param d_out Optional output: post-reduction diagonal of the LDL
     *              decomposition (i.e. the variance of each ambiguity
     *              in the decorrelated basis).  Used by the caller to
     *              compute the bootstrap success rate via
     *              @c computeBootstrapSuccessRate.  Pass nullptr to
     *              skip.
     * @return True on success.
     */
    static bool mlambda(const Eigen::VectorXd& a, const Eigen::MatrixXd& Q,
                        Eigen::VectorXd& afix, Eigen::VectorXd& s,
                        Eigen::VectorXd* d_out = nullptr);

    /**
     * @brief Bootstrap-rounding success rate for an ILS problem.
     *
     * Given the post-reduction LDL diagonal @p d (one variance per
     * ambiguity in the decorrelated basis), returns the probability
     * that simple sequential rounding would land on the correct
     * integer set:
     *
     *     P_s,boot = Π_i  erf( 1 / (2·√(2 · d_i)) )
     *
     * This is a strict lower bound on the actual ILS success rate.
     * Used as a Fixed-Failure-Rate-style acceptance criterion: a fix
     * is rejected when @c P_s,boot is below a configured threshold
     * (e.g. 0.999 for 0.1% failure rate target), in addition to the
     * ratio test.  The criterion follows the actual problem geometry
     * rather than a heuristic ratio.
     *
     * @param d Post-reduction LDL diagonal (positive entries; n entries
     *          correspond to n decorrelated ambiguities).
     * @return Bootstrap success rate ∈ [0, 1].  Zero if @p d is empty or any
     *         d_i ≤ 0.
     */
    static double computeBootstrapSuccessRate(const Eigen::VectorXd& d);

    // -----------------------------------------------------------------------
    // DD index management
    // -----------------------------------------------------------------------

    /// Information about one DD ambiguity pair.
    struct DdPair {
        int    state_idx_i;    ///< State index of the non-pivot SD ambiguity.
        int    state_idx_ref;  ///< State index of the pivot (reference) SD ambiguity.
        std::string sat_i;     ///< Non-pivot satellite ID.
        std::string sat_ref;   ///< Pivot satellite ID.
        std::string signal;    ///< Signal type (e.g. "L1C").
    };

    /**
     * @brief Build DD ambiguity pairs from the current state.
     *
     * For each (constellation, signal) group, selects the highest-elevation
     * satellite as pivot and pairs all other ambiguities against it.
     * Ambiguities that are unseeded (value 0), frozen (variance 0), below
     * @c elevation_mask_ar, flagged unresolvable, or outside
     * @c ar_active_systems are excluded first.  A satellite absent from
     * @p observations gets elevation 0.
     *
     * @param state_manager  Filter state.
     * @param observations   Observations for elevation info.
     * @return Vector of DD pairs.
     */
    std::vector<DdPair> buildDdPairs(const StateManager& state_manager,
                                     const std::vector<PppObservation>& observations) const;

    // -----------------------------------------------------------------------
    // Float widelane and the N_1 search covariance floor
    // -----------------------------------------------------------------------

    /// The float states' DD widelane of one satellite pair and its formal sigma.
    struct FloatWidelane {
        double w;      ///< DD_1/λ_1 − DD_2/λ_2 [WL cycles].
        double sigma;  ///< Formal sigma of @ref w from the filter covariance [WL cycles].
    };

    /**
     * @brief Float DD widelane of one satellite pair
     *        (@ref AmbiguityResolverConfig::wl_from_float).
     *
     * @param p1    DD pair on the higher frequency.
     * @param p2    DD pair on the lower frequency (same satellites as @p p1).
     * @param lam1  Wavelength of @p p1's signal [m].
     * @param lam2  Wavelength of @p p2's signal [m].
     * @param x     Filter state (DD ambiguities in metres).
     * @param P     Filter covariance.
     * @return The widelane and its sigma; NaN in both when an index is out of
     *         range or the variance is negative.
     */
    static FloatWidelane floatWidelane_(const DdPair& p1, const DdPair& p2,
                                        double lam1, double lam2,
                                        const Eigen::VectorXd& x,
                                        const Eigen::MatrixXd& P);

    /// What the wide-lane decision collects over one epoch's satellite pairs.
    struct WlBranchEpoch {
        /// (sat_i, sat_ref) of every pair the code admitted this epoch.
        std::vector<std::pair<std::string, std::string>> code_admitted;
        /// (sat_i, sat_ref) of every pair with a persisted contradiction of the code by the phase.
        std::vector<std::pair<std::string, std::string>> contradicted;
    };

    /**
     * @brief Decide the wide-lane integer of one satellite pair by the code and the
     *        ionosphere-free phase (@ref AmbiguityResolverConfig::wl_branch_check).
     *
     * Builds the fractions and the sigma of the iono-free N_1 float for the two
     * candidate wide-lane integers (the row is always the iono-free one, whichever row
     * the search uses), calls @ref decideWlBranch, applies the persistence of the pair
     * (@ref stepWlBranchPersistence, state in @c wl_branch_runs_), counts the outcome, logs
     * one @c WLBRANCH line and records code-admitted pairs and persisted contradictions
     * in @p epoch.
     *
     * @param p_hi      DD pair on the higher frequency.
     * @param p_lo      DD pair on the lower frequency (same satellites).
     * @param lam1      Wavelength on the higher frequency [m].
     * @param lam2      Wavelength on the lower frequency [m].
     * @param f1        Higher frequency [Hz].
     * @param f2        Lower frequency [Hz].
     * @param fw        Float wide lane of the pair (@ref floatWidelane_).
     * @param x         Filter state.
     * @param P         Filter covariance.
     * @param tow       Epoch time of week, for the log lines [s].
     * @param now_s     The epoch, the persistence's clock [s, continuous GPS seconds].
     * @param[in,out] epoch  The epoch's code-admitted pairs and persisted contradictions.
     * @param[out] dd_wl     The chosen DD wide-lane integer (set when admitted).
     * @param[out] by_rule   Whether the pair is admitted without the rounding form too, by the rule in force or by the
     *                       phase (set when admitted; false only with @ref AmbiguityResolverConfig::wl_rounding_adds).
     * @return True when the pair is admitted with @p dd_wl.
     */
    bool decideWlBranchOfPair_(const DdPair& p_hi, const DdPair& p_lo,
                               double lam1, double lam2, double f1, double f2,
                               const FloatWidelane& fw,
                               const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                               double tow, double now_s, WlBranchEpoch& epoch, int& dd_wl, bool& by_rule);

    /// One extra signal of a satellite pair on its way to a fix
    /// (@ref AmbiguityResolverConfig::extra_signals).
    struct ExtraCandidate {
        int         pair_idx{ -1 };   ///< Index of the extra signal's DD pair in the epoch's pair list.
        std::string signal;           ///< The extra signal.
        double      lam{ 0.0 };       ///< Its wavelength [m].
        double      e{ 0.0 };         ///< Float extra-wide lane n_lo - n_x [cycles] (set by the evaluation).
        int         ewl{ 0 };         ///< round(e) (set by the evaluation).
    };

    /**
     * @brief Evaluate the extra-wide lanes of one satellite pair and keep the admitted.
     *
     * For each extra signal x the float extra-wide lane @c e = n_lo - n_x and its sigma
     * come from @ref floatWidelane_ (lower primary signal first), the admission from
     * @ref admitExtraWideLane.  Counts every evaluation and admission and logs one
     * @c EWLFLOAT line per evaluated signal when @p log_lines is true.
     *
     * @param pairs        The epoch's DD pairs.
     * @param lo_pair_idx  Index of the lower-frequency primary signal's DD pair.
     * @param lam_lo       Its wavelength [m].
     * @param extras       The pair's extra signals (pair index, signal and wavelength set).
     * @param x            Filter state.
     * @param P            Filter covariance.
     * @param tow          Epoch time of week, for the log line [s].
     * @param log_lines    Write the @c EWLFLOAT lines.
     * @return The admitted extra signals with @c e and @c ewl filled in.
     */
    std::vector<ExtraCandidate> evaluateExtraWideLanes_(
        const std::vector<DdPair>& pairs, int lo_pair_idx, double lam_lo,
        const std::vector<ExtraCandidate>& extras, const Eigen::VectorXd& x,
        const Eigen::MatrixXd& P, double tow, bool log_lines);

    /**
     * @brief Drop the persistence runs of the wide-lane decision that can no longer continue.
     *
     * Erases the entries of @c wl_branch_runs_ (and of the code runs, the settle runs and the
     * rounding lanes) whose last epoch is older than @c 10 * max(wl_branch_persist_s, 30 s) or
     * lies after @p now_s (time that runs back), so the maps hold only the pairs in play.
     *
     * @param now_s The epoch [s, continuous GPS seconds].
     */
    void pruneWlBranchRuns_(double now_s);

    /// The rounding form's verdict for one pair at one epoch (@ref roundingVerdict_).
    struct RoundingVerdict {
        double       p_wrong{ 1.0 };    ///< The rounding failure probability.
        bool         odds{ false };     ///< It is within the level.
        bool         passes{ false };   ///< And the float has settled: the verdict of this epoch.
        bool         ripe{ false };     ///< The run of passing epochs has held for wl_branch_persist_s.
        double       run_s{ 0.0 };      ///< How long that run has lasted [s].
        WlSettleTest settle;            ///< The settle test; never a refusal with wl_rounding_settle_test off.
    };

    /**
     * @brief The rounding form's verdict for one pair, with its persistence
     *        (@ref AmbiguityResolverConfig::wl_admit_rounding_test).
     *
     * Tests the pair's float, its stated sigma times the receiver's scale (1 without
     * @ref AmbiguityResolverConfig::wl_rounding_receiver_scale), with @ref wlCodeAdmitsByRounding at the level
     * @ref AmbiguityResolverConfig::wl_rounding_alpha (and, with
     * @ref AmbiguityResolverConfig::wl_rounding_settle_test, with @ref wideLaneSettled_) and
     * steps the pair's run in @c wl_code_runs_ (@ref stepWlBranchPersistence: the run of
     * epochs passing with one integer; a failing epoch, a change of integer or a gap over
     * the persistence time restarts it).  Counts the test against the fixed rule.
     *
     * @param p_hi The satellite pair on the higher frequency.
     * @param p_lo The same pair on the lower frequency.
     * @param fw   Its float wide lane and stated sigma [cycles], both finite.
     * @param cap   The fixed rule's verdict for the same float.
     * @param now_s The epoch [s, continuous GPS seconds].
     * @return The verdict.
     */
    RoundingVerdict roundingVerdict_(const DdPair& p_hi, const DdPair& p_lo, const FloatWidelane& fw, bool cap,
                                     double now_s);

    /**
     * @brief Count what the rounding form and the rule beside it made of one wide lane
     *        (@ref AmbiguityResolverConfig::wl_rounding_adds).
     *
     * @param sat           The satellite (the pair's @c sat_i).
     * @param rounding      The rounding form's verdict.
     * @param rule_admits   The verdict of the rule in force.
     * @param contradicted  The phase is decisive for the neighbour of the integer the code admits.
     */
    void countRoundingBesideRule_(const std::string& sat, const RoundingVerdict& rounding, bool rule_admits,
                                  bool contradicted);

    /**
     * @brief The settle test of one pair, with its history (@ref AmbiguityResolverConfig::wl_rounding_settle_test).
     *
     * Reads the pair's earlier floats in @c wl_settle_runs_ and adds this one.  The history starts anew when the
     * continuity generation of any of the pair's four ambiguities has moved (a slip, a reset), after a gap over
     * @ref kWlSettleMaxGapS, and when time runs back.  A pair whose stated sigma is at most @ref kPairNewArcSigmaCyc is
     * held (held wide lanes state 0.004 cycle or less, free ones over 0.02): it is not tested, and its history is
     * dropped.  A pair asked twice at one epoch (by @ref roundingVerdict_ and by @ref admitNewcomer_, with
     * @ref AmbiguityResolverConfig::wl_rounding_adds) gets one answer and adds one float.
     *
     * @param run_key The pair "sat_i|sat_ref|sig_hi|sig_lo".
     * @param p_hi    The satellite pair on the higher frequency.
     * @param p_lo    The same pair on the lower frequency.
     * @param fw      Its float wide lane and stated sigma [cycles], both finite.
     * @param now_s   The epoch [s, continuous GPS seconds].
     * @return The test, no refusal without a measure; none for a held pair.
     */
    std::optional<WlSettleTest> wideLaneSettled_(const std::string& run_key, const DdPair& p_hi, const DdPair& p_lo,
                                                 const FloatWidelane& fw, double now_s);

    /// The continuity generations of a pair's four arcs: sat_i and sat_ref on the higher signal, then on the lower.
    std::array<uint64_t, 4> arcGenerations_(const DdPair& p_hi, const DdPair& p_lo) const;

    /**
     * @brief Remember a wide lane that only the rounding form let in at this epoch
     *        (@ref AmbiguityResolverConfig::wl_rounding_adds), for @ref checkRoundingLane_.
     *
     * @param p_hi  The satellite pair on the higher frequency.
     * @param p_lo  The same pair on the lower frequency.
     * @param dd_wl The integer it was let in with.
     * @param now_s The epoch [s, continuous GPS seconds].
     */
    void noteRoundingLane_(const DdPair& p_hi, const DdPair& p_lo, int dd_wl, double now_s);

    /**
     * @brief Count the remembered epochs of a lane when the phase has settled on another integer (measure only).
     *
     * The lane is forgotten then, and at a slip or reset of one of its four arcs.
     *
     * @param p_hi   The satellite pair on the higher frequency.
     * @param p_lo   The same pair on the lower frequency.
     * @param phase  The integer the phase has been decisive for over the persistence time, if any.
     * @param now_s  The epoch [s, continuous GPS seconds].
     */
    void checkRoundingLane_(const DdPair& p_hi, const DdPair& p_lo, std::optional<long> phase, double now_s);

    /**
     * @brief The wide-lane rule of a signal pair under wl_rounding_scope phase_decidable, with this test counted.
     *
     * @param sat    A satellite of the pair: its constellation is part of the signal pair's name.
     * @param sig_hi The signal on the higher frequency.
     * @param sig_lo The signal on the lower frequency.
     * @param f1     The higher frequency [Hz].
     * @param f2     The lower frequency [Hz].
     * @return The entry of @c wl_signal_pairs_; null when every signal pair has one rule (scope all, or no rounding test).
     */
    WlSignalPairRule* wlSignalPairRule_(const std::string& sat, const std::string& sig_hi, const std::string& sig_lo,
                                        double f1, double f2);

    /**
     * @brief Add the error floor of @ref AmbiguityResolverConfig::nl_sigma_floor_cyc
     *        to a search covariance.
     *
     * Adds @f$\tfrac{f^2}{2}(I + M)@f$ with @f$M_{kl} = 1@f$ when entries k and l
     * share a reference satellite (including k = l): each entry's variance grows
     * by @f$f^2@f$, and entries on a common reference correlate by @f$f^2/2@f$.
     *
     * @param[in,out] Q        Search covariance [cycles²], n × n.
     * @param ref_of           Reference satellite of each entry (size n).
     * @param floor_cyc        The floor f [cycles], > 0.
     */
    static void addSharedReferenceFloor_(Eigen::MatrixXd& Q,
                                         const std::vector<std::string>& ref_of,
                                         double floor_cyc);

    /**
     * @brief The body of @ref resolve: gates, pair election and the searches.
     *
     * @ref resolve wraps it to commit an accepted fix to the held-pair memory and
     * to append the partner-refloat satellites, which every return path must carry.
     * Parameters as for @ref resolve.
     */
    AmbiguityResolution resolveCore_(const StateManager& state_manager,
                                     const std::vector<PppObservation>& observations,
                                     const std::map<std::string, int>& wl_ambiguities,
                                     const std::map<std::string, double>& wl_fractions,
                                     const std::map<std::string, WlArcQuality>& wl_quality);

    // -----------------------------------------------------------------------
    // Held-pair release (AmbiguityResolverConfig::hold_release_cyc)
    // -----------------------------------------------------------------------

    /// How far the float state of one satellite pair sits from its held integers.
    struct HoldMisfit {
        double d_wl;   ///< Float widelane minus the held widelane [WL cycles].
        double d_if;   ///< Float minus held ionosphere-free combination [NL cycles].
    };

    /**
     * @brief Misfit of a float DD pair against a held fix.
     *
     * @param h    The held fix (integers, frequencies, wavelengths).
     * @param dd1  Float DD on the higher frequency [m].
     * @param dd2  Float DD on the lower frequency [m].
     * @return Widelane and ionosphere-free differences; the held DDs are
     *         N_1 lambda_1 and (N_1 - WL) lambda_2.
     */
    static HoldMisfit holdMisfit_(const AmbiguityResolution::HeldPairFix& h,
                                  double dd1, double dd2);

    /**
     * @brief Choose the satellites to refloat from the contradicted held pairs.
     *
     * A reference is chosen when at least two of its held pairs and more than half
     * of them are contradicted; otherwise each contradicted pair's non-reference
     * satellite.
     *
     * @param held          (sat_i, sat_ref) of every held pair checked this epoch.
     * @param contradicted  (sat_i, sat_ref) of the contradicted ones.
     * @return The satellites to refloat, sorted, without duplicates.
     */
    static std::vector<std::string> chooseReleaseSatellites_(
        const std::vector<std::pair<std::string, std::string>>& held,
        const std::vector<std::pair<std::string, std::string>>& contradicted);

    /// Held pairs by "sat_i|sat_ref|sig_hi|sig_lo" (hold_release_cyc > 0 only).
    std::map<std::string, AmbiguityResolution::HeldPairFix> held_pairs_;
    /// search_includes_pivot: each group's ("G|L1C") search reference at its last search, for the re-keying.
    std::map<std::string, std::string> search_ref_of_group_;
    /// search_includes_pivot: the frozen BSSD pivots of the current call (read from the state at the call's start).
    std::set<std::string> frozen_pivots_;
    SearchPivotCounters search_pivot_counters_;   ///< Run counters of search_includes_pivot.

    /**
     * @brief search_includes_pivot: count each group's reference kind and re-key the held-pair memory where a group's
     *        search reference changed since its last search (one SPPREF line per change).
     * @param pairs  This call's pairs.
     * @param tow    Epoch time of week [s], for the log line.
     */
    void noteSearchReferences_(const std::vector<DdPair>& pairs, double tow);
    /// Satellites queued by refloat_partner_signal in this epoch's refreshArcAges_.
    std::vector<std::string> partner_release_;
    /// Per ambiguity key: the continuity generation seen last epoch and the epochs
    /// since it last changed (kept only while a release rule is on).
    std::map<std::string, std::pair<uint64_t, int>> key_gen_;
    int n_hold_releases_{ 0 };      ///< Satellites refloated by hold_release_cyc.
    int n_partner_releases_{ 0 };   ///< Satellites refloated by refloat_partner_signal.
    int n_postfit_screen_releases_{ 0 };  ///< Held satellites whose phase row the post-fit screen reset.
    int n_third_only_restarts_{ 0 }; ///< Satellite-epochs with a third-signal restart alone (third_signal_restart_scope).
    WlBranchCounters wl_branch_counters_;   ///< Run counters of the wide-lane decision.
    WlRoundingCounters wl_rounding_counters_;   ///< Run counters of the rounding form (wl_admit_rounding_test).
    /// Per signal pair "G L1C/L2W": its wide-lane rule (wl_rounding_scope phase_decidable only).
    std::map<std::string, WlSignalPairRule> wl_signal_pairs_;
    FixingGateCounters fixing_gate_counters_;   ///< Run counters of the fixing-gate forms.
    /// One narrow-lane candidate's float and formal variance at one call (the settle condition).
    struct PairRunSample {
        long long call{ 0 };   ///< The resolver call that recorded it.
        int    dd_wl{ 0 };     ///< The candidate's wide-lane integer then.
        double y{ 0.0 };       ///< The float N_1 [cycles].
        double q{ 0.0 };       ///< Its formal variance before the floor [cycles^2].
    };
    /// The settle condition's history of one set of candidates (nl_pair_settle_test only).
    struct PairRuns {
        long long calls{ 0 };   ///< The resolver's calls (@ref resolve), those without a candidate of the set included.
        /// Per candidate "sat_i-sat_ref/sig_hi/sig_lo": its current run of consecutive calls as a new
        /// arc with one wide-lane integer, at most kPairSettleWindowCalls + 1 samples.
        std::map<std::string, std::deque<PairRunSample>> runs;
    };
    PairRuns pair_runs_;           ///< Of every lane let in.
    PairRuns pair_runs_by_rule_;   ///< Of the lanes let in without the rounding form (wl_rounding_adds only).
    /// One held extra-wide lane (ewl_decided_first): its integer and the two wavelengths.
    struct EwlHold {
        std::string sat_i, sat_ref;   ///< The satellite pair.
        long        ewl{ 0 };         ///< The held n_lo - n_x [cycles].
    };
    /// Held extra-wide lanes by "sat_i|sat_ref|sig_lo|sig_x" (ewl_decided_first only).
    std::map<std::string, EwlHold> ewl_holds_;
    /// Satellites whose third-signal phase bias is unsettled this epoch (band5_unsettled_response; set by the engine).
    std::set<std::string> unsettled_third_;
    /// The extra-wide lanes' runs for the settle test, keyed as the holds (ewl_decided_first only).
    std::map<std::string, std::deque<PairRunSample>> ewl_runs_;
    long long ewl_run_call_{ 0 };     ///< Calls of the extra-wide-lane step (ewl_decided_first only).
    /// Run counters of the extra-wide lane decided first.
    struct EwlFirstCounters {
        long long calls{ 0 }, admitted{ 0 }, rows_held{ 0 };
        long long refused_fit{ 0 }, refused_odds{ 0 }, refused_settle{ 0 }, refused_common{ 0 };
        long long released_contradicted{ 0 }, released_absent{ 0 }, released_lost{ 0 }, released_unsettled{ 0 };
        long long rekeyed{ 0 };   ///< Lanes carried to a new reference (ewl_rekey_on_reference_change).
    } ewl_counters_;
    /// Run counters of the ratio test as odds (ratio_odds_form).
    struct RatioOddsCounters {
        long long tested{ 0 }, admitted_ratio_refuses{ 0 }, refused_ratio_admits{ 0 };
    } ratio_odds_counters_;
    ExtraSignalCounters extra_counters_;    ///< Run counters of the extra signals.
    /// Per pair "sat_i|sat_ref|sig_hi|sig_lo": the run of the phase's decisive integer (wl_branch_check only).
    std::map<std::string, WlBranchRun> wl_branch_runs_;
    /// Per pair "sat_i|sat_ref|sig_hi|sig_lo": the run of epochs the rounding form passed with one integer
    /// (wl_admit_rounding_test only).
    std::map<std::string, WlBranchRun> wl_code_runs_;
    /// The last floats of one pair's wide lane (the settle test of the rounding form).
    struct WlSettleRun {
        std::array<uint64_t, 4>   generations{};     ///< Of sat_i and sat_ref on sig_hi, then on sig_lo.
        double                    last_s{ 0.0 };     ///< Epoch of the newest float [s, continuous GPS seconds].
        std::deque<WlFloatSample> floats;            ///< Oldest first, at most kPairSettleWindowCalls.
        WlSettleTest              test;              ///< The answer for the newest float.
    };
    /// Per pair "sat_i|sat_ref|sig_hi|sig_lo": its wide-lane floats since the last discontinuity, gap or hold
    /// (wl_rounding_settle_test and wl_newcomer_settle_test only).
    std::map<std::string, WlSettleRun> wl_settle_runs_;
    /// A wide lane that only the rounding form let in (measure only).
    struct RoundingLane {
        int                     dd_wl{ 0 };        ///< The integer it was let in with.
        long long               epochs{ 0 };       ///< At how many epochs.
        std::array<uint64_t, 4> generations{};     ///< Of its arcs then (@ref arcGenerations_).
        double                  last_s{ 0.0 };     ///< Epoch at which the pair was last decided [s, continuous GPS seconds].
    };
    /// Per pair "sat_i|sat_ref|sig_hi|sig_lo" (wl_rounding_adds with wl_branch_check only).
    std::map<std::string, RoundingLane> rounding_lanes_;
    WlNewcomerCounters wl_newcomer_counters_;   ///< Run counters of the settle test for newcomers.
    /// One post-fit row between two satellites.
    struct PostFitRow {
        std::string pivot;             ///< The satellite the row is differenced against.
        double      residual{ 0.0 };   ///< Post-fit residual [m].
        double      sigma{ 0.0 };      ///< Stated sigma of the row [m].
    };
    /// By "sat|signal": the rows handed over for this epoch, until its search has read them
    /// (wl_rounding_receiver_scale only).
    std::map<std::string, PostFitRow> postfit_rows_;
    WlScaleWindow   wl_scale_window_;    ///< The residuals of the last 20 minutes (wl_rounding_receiver_scale only).
    WlReceiverScale wl_receiver_scale_;  ///< The receiver's scale at this epoch; 1 with wl_rounding_receiver_scale off.

    // -----------------------------------------------------------------------
    // Held census and endings (measure only)
    // -----------------------------------------------------------------------

    /**
     * @brief Count the epoch's held pairs and the held set's edges (measure only).
     *
     * Groups the DD pairs by satellite pair; a pair is held when at least two of its
     * signals' DD variances are at hold scale (@ref isHeldDdVariance).  Compares the held
     * satellites with those of the previous census epoch and counts each join and leave
     * (a leave while the satellite is still in the pairs, or by its absence); each edge is
     * a debug line `HELDSET`.  Writes nothing the solution reads.
     *
     * @param pairs         The epoch's DD pairs.
     * @param P             The state covariance (read only when @p pairs is not empty).
     * @param observations  The epoch's observations (epoch time of the debug lines).
     * @param[out] result   n_sat_pairs, n_held_pairs, held_joined and held_left are written.
     */
    void censusHeldPairs_(const std::vector<DdPair>& pairs, const Eigen::MatrixXd& P,
                          const std::vector<PppObservation>& observations,
                          AmbiguityResolution& result);

    FixQualityCounters fix_quality_;           ///< Run counters of the census and the endings.
    std::set<std::string> held_sats_prev_;     ///< Held satellites at the previous census epoch.
    const HeldMemory* held_memory_{ nullptr };   ///< The detached hold's memory (null: held by variance).
    /// A DD pair is held: both satellites members of the memory's group when one is set, else its variance at hold scale.
    bool ddPairHeld_(const DdPair& p, const Eigen::MatrixXd& P) const;
    /**
     * @brief The held set free of the search's reference, and its count (no memory).
     *
     * Per (constellation, signal) group of the search's pairs, the satellites tied by a double
     * difference at the hold scale (@ref isHeldDdVariance) form groups (connected components);
     * a satellite is held when it belongs to a group of two or more on two signals or more.
     * Held satellites sharing a group on two signals are joined, and the count is the sum over
     * those groups of the size less one (the variance census's count when the reference is held).
     *
     * @param pairs The search's double-difference pairs of the epoch.
     * @param P     The covariance the pairs index.
     * @param held  Written: the held satellites.
     * @return The count of held pairs (sum of group sizes less one).
     */
    int referenceFreeHeldSet_(const std::vector<DdPair>& pairs, const Eigen::MatrixXd& P,
                              std::set<std::string>& held) const;
    UnheldSearchCounters unheld_counters_;     ///< Run counters of search_unheld_only.
    /// Run counters of fix_by_constellation, by RINEX letter.
    std::map<char, ConstellationSplitCounters> split_counters_;
    /// Held satellite pairs per constellation at the previous census epoch (fix_by_constellation).
    std::map<char, int> held_by_system_prev_;

    /**
     * @brief The edges of each constellation's held set at one census epoch
     *        (fix_by_constellation only; measure only).
     *
     * Counts the held satellite pairs of each constellation, compares the counts with
     * those of the previous census epoch, and records a start (zero to more) or an end
     * (more to zero, the constellation present in the pairs or absent) as an event and in
     * the counters.  Writes nothing the solution reads.
     *
     * @param held_signals  Held signals per satellite pair of the epoch (the census's map).
     * @param[out] result   split_events and held_by_system are written.
     */
    void censusHeldByConstellation_(
        const std::map<std::pair<std::string, std::string>, int>& held_signals,
        AmbiguityResolution& result);

    // -----------------------------------------------------------------------
    // Partial ambiguity resolution (subset selection)
    // -----------------------------------------------------------------------

    /// Outcome of a partial-subset search over a cycle-domain integer set.
    struct PartialFix {
        bool success{ false };       ///< True if a subset (≥1 entry) passed every gate.
        std::vector<int> kept;       ///< Indices (into the caller's set) that survived and were fixed.
        Eigen::VectorXd afix_cycles; ///< Integer fix (cycles) for the kept entries, in @c kept order.
        double ratio{ 0.0 };         ///< Ratio test value of the accepted subset.
        double p_s{ 0.0 };           ///< Bootstrap success rate of the accepted subset.
        double max_frac{ 0.0 };      ///< Worst |float − fixed| (cycles) over the accepted subset.
    };

    /**
     * @brief Greedy backward-elimination partial ambiguity resolution.
     *
     * Starting from the full candidate set, repeatedly runs MLAMBDA on the
     * current subset and tests the same acceptance battery used by the
     * full-set fix: ratio (lower and upper bound), bootstrap success rate
     * (FFR), and per-entry |float − fixed| cap.  On any failure the least
     * fixable entry is dropped (the largest |float − fixed| when the fractional
     * cap is the failing gate, otherwise the largest formal float variance)
     * and the search retries on the smaller subset, down to a single entry.
     * The first subset that passes is accepted; it is not necessarily the
     * largest passing subset.
     *
     * The accepted subset is re-validated by the full gate battery on its own
     * covariance sub-block, so partial AR fixes fewer ambiguities than the full
     * set but never accepts a subset under weaker gates.  PAR therefore
     * complements the existing validation rather than weakening it: a poor
     * elimination order costs fixes, not integrity.
     *
     * Operates purely in the decorrelation-agnostic cycle domain, so it serves
     * the per-band SD, baseline DD, and WL-constrained NL paths uniformly; each
     * caller maps the returned @c kept indices back to its own state rows.
     *
     * @param y_cycles  Float ambiguity vector (cycles) for the full set.
     * @param Q_cycles  Covariance of @p y_cycles (cycles²); symmetric PD.
     * @return PartialFix; @c success=false if no subset down to size 1 passes.
     */
    PartialFix selectFixableSubset_(const Eigen::VectorXd& y_cycles,
                                    const Eigen::MatrixXd& Q_cycles) const;

    AmbiguityResolverConfig config_;
    LogManager& log_manager_;
    PppUtils ppp_utils_;   ///< For frequency/wavelength lookups in NL computation.
    int      epoch_count_{ 0 };  ///< Counts resolve()/resolveDd() invocations for the min-epochs convergence gate.

    /**
     * @brief Per-arc maturity for an ambiguity key (@c "SAT|SIGNAL").
     *
     * Nothing else in the tree tracks this: @c StateManager registers
     * ambiguities by (satellite, signal) with no birth epoch, and the MW
     * detector's arc state is per-(satellite, channel-pair) and private to the
     * slip layer.
     *
     * @c epochs is the raw age; @c info is the maturity measure the gate uses.
     * An ambiguity's precision is set by accumulated code information, and under
     * the elevation stochastic model each epoch contributes weight
     * @f$\sin^2(\mathrm{el})@f$, so two arcs of equal age are not equally mature:
     * one climbing from the mask and one at zenith differ by ~5x per epoch.
     * Measured: the hold-free log-log slope of sigma against raw age is -0.816
     * rather than the -0.5 of white-noise averaging, and an elevation-weighted
     * limb (@f$\Sigma \propto N^{1.4-1.5}@f$) predicts a slope of about -0.7,
     * most of that gap.  @c info is therefore the maturity axis and @c epochs
     * only a proxy.
     */
    struct ArcState {
        int      epochs{ 0 };       ///< Consecutive epochs since arc birth / last refloat.
        double   info{ 0.0 };       ///< Sum of sin^2(elevation) over those epochs.
        uint64_t generation{ 0 };   ///< The key's continuity generation the arc started at (StateManager::getAmbiguityGeneration).
        double   start_s{ -1.0 };   ///< The time of its first epoch [continuous GPS seconds]; negative while no epoch had one.
    };

    /// Per-ambiguity-key arc maturity, maintained by refreshArcAges_ (@c GnssProcessor::AmbiguityResolver::refreshArcAges_).
    std::map<std::string, ArcState> arcs_;

    /**
     * @brief Bump/expire @c arcs_ against the state vector.  Call once per
     *        epoch, before any candidate is built.
     *
     * An arc ends in two ways, and each resets the counter:
     *   - the key leaves the state vector (set-out / prune), detected by absence;
     *     the entry is dropped, so a re-acquired key starts a new arc;
     *   - the key's continuity generation changes
     *     (@c StateManager::getAmbiguityGeneration): a refloat in place by
     *     @c StateManager::resetAmbiguity (which zeroes the covariance row/col and
     *     re-inflates the variance but keeps the key), the post-fit screen's
     *     single-row reset recorded with @c StateManager::noteAmbiguityDiscontinuity
     *     only, a translation (@c StateManager::shiftAmbiguity) and a rename.
     *     Counting presence alone would report a freshly refloated arc as mature.
     *     The pending-reseed mark (@c StateManager::isAmbiguityPendingReseed) is
     *     not the marker: the measurement build re-seeds the key and clears it
     *     before the resolver runs, so an arc keyed on it never restarted.
     */
    void refreshArcAges_(const StateManager& state_manager,
                         const std::vector<PppObservation>& observations);

    /// Arc age (epochs) of @c "SAT|SIGNAL"; 0 if unknown.
    int arcAgeOf_(const std::string& sat, const std::string& signal) const;

    /// How long the arc of @c "SAT|SIGNAL" has stood at @p now_s [s, continuous GPS seconds in]; 0 if unknown.  The time
    /// since its first epoch, so it means the same at any data rate.
    double arcAgeSecondsOf_(const std::string& sat, const std::string& signal, double now_s) const;

    /// Accumulated sin^2(el) information of @c "SAT|SIGNAL"; 0 if unknown.
    double arcInfoOf_(const std::string& sat, const std::string& signal) const;
    /// Last DD WL integer applied per (sat_i, sat_ref, sig_hi, sig_lo) key.
    /// resolveWlOnly and applyMwWlConstraintsNlWl_ use it to detect when MW has
    /// re-locked at a different integer; the affected ambiguity covariance (the
    /// L1/L2 SD ambiguities, or the non-pivot WL columns under NlWl) is then
    /// inflated so the new constraint takes effect in a single epoch rather than
    /// drifting toward the new integer slowly.
    std::map<std::string, int> previous_dd_wl_;

    // -----------------------------------------------------------------------
    // WL-constrained resolution: what crosses its stages.  The stages, their
    // order and the rules each owns are listed in kWlcStages
    // (filter/AmbiguityResolverStages.hpp).
    // -----------------------------------------------------------------------

    /// One signal of a satellite pair, as stage S1 collects it.
    struct WlcSignal {
        int         pair_idx;     ///< Index of the signal's DD pair in the epoch's pair list.
        std::string signal;       ///< Signal name (e.g. "L1C").
        double      freq;         ///< Carrier frequency [Hz].
        double      wavelength;   ///< Wavelength [m].
    };

    /// One satellite pair of the epoch: its signals and their primary/extra split (stage S1).
    struct WlcGroup {
        std::string            key;       ///< "sat_i|sat_ref".
        std::vector<WlcSignal> signals;   ///< The pair's signals, in the order of the epoch's pair list.
        PrimaryExtraSplit      split;     ///< Its two primary signals and its extras (@ref splitPrimaryAndExtra).
    };

    /// The DD wide-lane integer of one satellite pair (stage S3).
    struct WlcWideLane {
        int dd_wl{ 0 };        ///< DD wide-lane integer N_1 - N_2 [cycles].
        int wl_int_i{ 0 };     ///< Per-satellite MW integer of sat_i (MW source only, else 0).
        int wl_int_ref{ 0 };   ///< Per-satellite MW integer of sat_ref (MW source only, else 0).
        bool by_rule{ true };  ///< Let in without the rounding form too (false only with wl_rounding_adds).
    };

    /// One narrow-lane candidate: a satellite pair on two primary signals with a known DD
    /// wide lane (stage S4), and the coefficients of its search row.
    struct NlCandidate {
        int dd_idx_1;         ///< Index of the higher-frequency DD in the epoch's pairs.
        int dd_idx_2;         ///< Index of the lower-frequency DD.
        double f1, f2;        ///< Frequencies [Hz].
        double lam1, lam2;    ///< Wavelengths [m].
        int dd_wl;            ///< DD wide-lane integer (known).
        double lambda_nl;     ///< Narrow-lane wavelength [m].
        // --- Search-functional coefficients (see the T-matrix block of the search problem) ---
        // Filled per candidate so every downstream expression keeps one form
        // whichever row (narrowlane or iono-free) is in force.
        double t_coef_1;      ///< T row entry on dd_idx_1 [1/m]: DD metres → search cycles.
        double t_coef_2;      ///< T row entry on dd_idx_2 [1/m].
        double shift_coef;    ///< y_for_mlambda = y_reduced + shift_coef·WL (≡ N_1),
                              ///< and, identically, N_1 = n_reduced_fixed + shift_coef·WL.
        double bt_coef_2;     ///< N_2 = n_reduced_fixed + bt_coef_2·WL (= shift_coef − 1).
        /// The pair's admitted extra signals (extra_signals); empty with the key off.
        std::vector<ExtraCandidate> extras;
        bool by_rule{ true };   ///< Its wide lane is let in without the rounding form too (@ref WlcWideLane).
    };

    /// The search problem of one set of narrow-lane candidates (stage S6); every entry per candidate, in their order.
    struct NlSearchProblem {
        std::vector<NlCandidate> candidates;   ///< The set.
        Eigen::MatrixXd T;              ///< Map from the DD vector [m] to the search variables [cycles].
        Eigen::VectorXd shift;          ///< The known wide lane's share of each float, so that @ref y = T DD + shift.
        Eigen::VectorXd y;              ///< The searched floats, N_1 plus noise [cycles].
        Eigen::MatrixXd Q;              ///< Their covariance, with the error floor [cycles^2].
        Eigen::VectorXd q_formal;       ///< Their variances before the floor [cycles^2].
        Eigen::MatrixXd Q_formal;       ///< The covariance before the floor, for log lines (empty without them).
        Eigen::VectorXd q_conditions;   ///< What the pair conditions read as variances: @ref q_formal, and with nl_pair_held_through_reference 0 for a held candidate (@ref candidateHeld_).
        // The settle condition's runs (@ref stepPairRuns_; empty without nl_pair_settle_test)
        std::vector<double> y0;         ///< The float at its run's first call [cycles].
        std::vector<double> q0;         ///< The variance then [cycles^2].
        std::vector<bool>   has_run;    ///< Whether an earlier call of its run exists.
    };

    /// What the search of one set came to (stages S7 to S9).
    struct WlcSearch {
        AmbiguityResolution result;       ///< Accepted with its write-back, or refused with the ending and the ratio.
        const char* pair_rule{ nullptr }; ///< The rule of the pair form that refused it, where the ending is PairFrac.
        /// Of a second search over the rule's own lanes: how the first, over every lane, was refused; else None.
        ArEnding refused_first{ ArEnding::None };

        /// How it ended, in a word: the pair form's rule that refused it, or @ref arEndingName.
        std::string word() const {
            return result.ending == ArEnding::PairFrac && pair_rule ? pair_rule : arEndingName(result.ending);
        }
    };

    /// What crosses the stages of @ref resolveWlConstrained in one epoch.
    struct WlcEpoch {
        std::shared_ptr<spdlog::logger> log;   ///< The ambiguity_resolver logger, fetched once by S1.
        double tow{ 0.0 };           ///< Epoch time of week [s]; 0 without observations.
        double now_s{ 0.0 };         ///< The same epoch in continuous GPS seconds: the wide-lane memory's clock.
        bool   log_lines{ false };   ///< Observations are present: the per-pair info lines are written.
        std::vector<WlcGroup> groups;               ///< S1: the satellite pairs, in key order.
        std::set<std::string> released;             ///< S2: satellites that sit out this epoch's search.
        bool branch_check{ false };                 ///< The wide-lane branch check is active this epoch.
        WlBranchEpoch branch;                       ///< S3: code-admitted pairs and persisted contradictions.
        std::vector<NlCandidate> candidates;        ///< S4: the narrow-lane candidates, in key order.
        int n_skipped_immature{ 0 };                ///< S4: candidates dropped by the min_arc_info gate.
    };

    /// The logger of the epoch's stages: WlcEpoch::log, or a fresh fetch when S1 did not run.
    std::shared_ptr<spdlog::logger> wlcLog_(const WlcEpoch& ep) const;

    /// Which outcome of the search stage S9 reports.
    enum class WlcFixPath {
        Full,      ///< The full candidate set passed the acceptance battery and was written back.
        Partial,   ///< A subset found by partial fixing was written back.
        Reject,    ///< Partial fixing found no subset: the epoch stays float.
        Unheld,    ///< search_unheld_only: the free candidates passed and were written back.
    };

    /// Outcome of the search over the not-yet-held candidates (search_unheld_only).
    struct UnheldSearch {
        ArEnding ending{ ArEnding::None };   ///< AllHeld, SearchFailed, Degenerate, RatioLow, SuccessRate, PairFrac or Fixed.
        std::vector<int> free;               ///< Candidate indices searched, in candidate order.
        std::vector<int> held;               ///< Candidate indices held (they condition the search only).
        Eigen::VectorXd y_cond;              ///< Conditioned float of each free candidate (N_1-aligned cycles).
        Eigen::VectorXd afix;                ///< Integer N_1 of each free candidate.
        double ratio{ 0.0 };                 ///< s2/s1 of the conditioned search (0 when none ran).
        double p_s{ 0.0 };                   ///< Bootstrap success rate of the conditioned search.
        double max_frac{ 0.0 };              ///< Worst |y_cond - afix| [cycles].
        double min_eig{ 0.0 };               ///< Smallest eigenvalue of the conditioned covariance [cycles^2].
        double hold_scale{ 0.0 };            ///< Hold scale in the search's cycles^2 (the degeneracy bar).
        bool bound_would_fire{ false };      ///< The ratio upper bound would have refused the search.
    };

    /**
     * @brief The search over the not-yet-held candidates, conditioned on the held ones
     *        (stage S7 under AmbiguityResolverConfig::search_unheld_only).
     *
     * A candidate is held when both its primary signals' DD variances are at hold scale
     * (@ref isHeldDdVariance).  With no free candidate the ending is all_held.  Otherwise
     * the free floats and covariance are conditioned on the held candidates' nearest
     * integers, y_F|H = y_F - Q_FH Q_HH^-1 (y_H - z_H) and
     * Q_F|H = Q_FF - Q_FH Q_HH^-1 Q_HF, and MLAMBDA searches them.  The battery: the
     * ratio threshold; the ratio upper bound only when Q_F|H is degenerate (smallest
     * eigenvalue at most @ref kHeldVarianceFactor times the largest hold variance of a
     * free row carried into the search's cycles through the row coefficients of @p T),
     * which ends degenerate; the bootstrap success rate; the per-pair cap.  Writes
     * nothing.
     *
     * @param cands  The narrow-lane candidates of the epoch (stage S4).
     * @param pairs  The epoch's DD pairs.
     * @param P      The state covariance (the held test).
     * @param T      Map from the DD vector [m] to the search variables [cycles].
     * @param y      The N_1-aligned floats of every candidate [cycles].
     * @param Q      Their covariance, floored [cycles^2].
     * @return The outcome, with the free candidates' integers when accepted.
     */
    UnheldSearch searchUnheld_(const std::vector<NlCandidate>& cands, const std::vector<DdPair>& pairs,
                               const Eigen::MatrixXd& P, const Eigen::MatrixXd& T,
                               const Eigen::VectorXd& y, const Eigen::MatrixXd& Q) const;

    /**
     * @brief Does the ratio upper bound refuse an accepted WL-constrained fix (rule W14,
     *        applied by @ref resolveCore_ after the search)?
     *
     * True when the fix's ratio exceeds ratio_upper_bound, except under
     * AmbiguityResolverConfig::search_unheld_only, whose search applied the bound itself
     * only where its conditioned covariance is degenerate (there it is always false).
     *
     * @param accepted The accepted fix of the WL-constrained search.
     * @return True when the fix is refused.
     */
    bool ratioBoundRejects_(const AmbiguityResolution& accepted) const;

    /**
     * @brief How long the youngest of each candidate's four arcs has stood: both satellites, both primary signals.
     * @param candidates   The narrow-lane candidates.
     * @param pairs        The epoch's DD pairs.
     * @param observations The epoch's observations (its time); without one every age is 0.
     * @return Per candidate, the age [s].
     */
    std::vector<double> candidateAges_(const std::vector<NlCandidate>& candidates, const std::vector<DdPair>& pairs,
                                       const std::vector<PppObservation>& observations) const;

    /**
     * @brief The narrow-lane pair test in the fraction's own scale on the full set
     *        (@ref AmbiguityResolverConfig::nl_pair_sigma_test), with its counters and with its floor for
     *        settled arcs (@ref AmbiguityResolverConfig::nl_pair_test_floor).
     *
     * @param y             The searched floats (N_1-aligned) [cycles].
     * @param afix          The best integer candidate [cycles].
     * @param q_formal_diag The diagonal of the searched covariance before the error floor [cycles^2].
     * @param n             Number of candidates.
     * @param age_s         Per candidate, how long its youngest arc has stood [s]; read only with the floor.
     * @param max_frac      Written: the refused pair's |frac| when refused, else the largest |frac|.
     * @param worst         Written: the index of the pair with the largest statistic.
     * @return The test; PairFloorTest::test holds the verdict.
     */
    PairFloorTest pairTestBySigma_(const Eigen::VectorXd& y, const Eigen::VectorXd& afix,
                                   const Eigen::VectorXd& q_formal_diag, int n, const std::vector<double>& age_s,
                                   double& max_frac, int& worst);

    /**
     * @brief True when the resolver holds a narrow-lane candidate, whichever satellite it is now expressed against:
     *        both of its DD pairs are at the hold's own scale (@ref ddPairHeld_).  Asked with
     *        nl_pair_held_through_reference.
     *
     * For the pair conditions a sigma of at most kPairNewArcSigmaCyc (0.01 cycle) means held.  That is so of a pair the
     * search has just written: at the reference user's hold variance of 1e-7 m^2 its row reads 0.0088 cycle on GPS
     * L1/L2.  When its reference satellite is then reset, the pairs that are left are expressed against another
     * satellite, each as the difference of two holds, and read 0.0123 cycle.  As new arcs they would lock the settle
     * condition: it waits for a variance to fall that nothing lowers any more, and it refuses the fix that would.
     *
     * The covariance is asked, not the memory of held pairs: that forgets every pair of a satellite at its reset, so all
     * of a reset reference's, while the covariance still ties the satellites that were held through it.
     *
     * Never true where hold_variance on both signals itself reads above kPairNewArcSigmaCyc (so loose a hold does not
     * tell a held pair from a float), nor with the detached hold (@ref setHeldMemory).
     *
     * @param candidate The candidate.
     * @param pairs     The epoch's DD pairs.
     * @param P         The covariance the search's problem is formed from.
     * @return True when the candidate is held.
     */
    bool candidateHeld_(const NlCandidate& candidate, const std::vector<DdPair>& pairs, const Eigen::MatrixXd& P) const;

    /**
     * @brief Stage S6: the search problem of one set of candidates (rules W10, W11), without the settle condition's runs.
     *
     * @param candidates The set, not empty.
     * @param pairs      The epoch's DD pairs.
     * @param x          Filter state.
     * @param P          Filter covariance.
     * @return The problem.
     */
    NlSearchProblem buildSearchProblem_(std::vector<NlCandidate> candidates, const std::vector<DdPair>& pairs,
                                        const Eigen::VectorXd& x, const Eigen::MatrixXd& P) const;

    /**
     * @brief Each candidate's run for the settle condition: its float and formal variance at the
     *        run's first call, read before this call is appended (nl_pair_settle_test; else nothing).
     *
     * A run is a candidate's consecutive calls as a new arc (formal sigma above
     * kPairNewArcSigmaCyc) with one wide-lane integer; a missed call, a held call or a new
     * wide-lane integer starts a new run.  At most kPairSettleWindowCalls calls back.
     *
     * A set is stepped once a call of @ref resolve, which counts the calls (@ref countPairCall_): one in which the set had
     * no candidate ends every run, so an arc that restarted meanwhile is not compared with the one before.  Each set has a
     * history of its own.
     *
     * @param[in,out] history The set's history.
     * @param[in,out] problem The set's problem; its y0, q0 and has_run are written.
     * @param pairs           The epoch's DD pairs.
     */
    void stepPairRuns_(PairRuns& history, NlSearchProblem& problem, const std::vector<DdPair>& pairs) const;

    /// Counts one call of the resolver for the runs of the settle condition, whether or not it finds a candidate
    /// (@ref stepPairRuns_; nothing without nl_pair_settle_test).
    void countPairCall_();

    /**
     * @brief Stages S7 to S9 on one set of candidates: the search, its acceptance tests and, when accepted, the
     *        write-back and the report lines (rules W12 to W18).
     *
     * A refused search changes nothing a later one reads: it writes counters and log lines only.
     *
     * @param ep           The epoch (time and logger).
     * @param problem      The set's problem.
     * @param pairs        The epoch's DD pairs.
     * @param x            The state the accepted integers are written into; the search reads @p problem.  The filter
     *                     state, or with fix_by_constellation the state with the constellations fixed before.
     * @param P            Its covariance.
     * @param observations The epoch's observations (the time).
     * @return The outcome; its release and reset lists are the caller's to fill.
     */
    WlcSearch searchAndAccept_(const WlcEpoch& ep, const NlSearchProblem& problem, const std::vector<DdPair>& pairs,
                               const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                               const std::vector<PppObservation>& observations);

    /**
     * @brief @ref searchAndAccept_ on a set and, when it is refused and lanes of the rounding form are in it, on the
     *        rule's own lanes at the same epoch (@ref AmbiguityResolverConfig::wl_rounding_adds).
     * @param ep           The epoch (time and logger).
     * @param all          The set's problem.
     * @param by_rule      The problem of its lanes that the rule in force lets in; nullptr or empty for none.
     * @param pairs        The epoch's DD pairs.
     * @param x            The state to write into.
     * @param P            Its covariance.
     * @param observations The epoch's observations (the time).
     * @return The first search, or the second where there was one.
     */
    WlcSearch searchWithFallback_(const WlcEpoch& ep, const NlSearchProblem& all, const NlSearchProblem* by_rule,
                                  const std::vector<DdPair>& pairs, const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                  const std::vector<PppObservation>& observations);

    /**
     * @brief Some constellations' part of a problem: their candidates, the block of the covariance and the runs.
     * @param problem The problem.
     * @param pairs   The epoch's DD pairs.
     * @param systems RINEX letters of the constellations.
     * @return The part, in the order of @p problem; empty when they have no candidate.
     */
    static NlSearchProblem partOfSystems_(const NlSearchProblem& problem, const std::vector<DdPair>& pairs,
                                          const std::set<char>& systems);

    /**
     * @brief The search per constellation (@ref AmbiguityResolverConfig::fix_by_constellation): @ref searchWithFallback_
     *        on the whole set and, when that is refused, on the largest set of two or more constellations that passes
     *        (such a set's second search needs lanes of two constellations as well).
     * @param ep           The epoch (time and logger).
     * @param all          The problem of every lane let in, not empty.
     * @param by_rule      The problem of the rule's own lanes; nullptr for none.
     * @param pairs        The epoch's DD pairs.
     * @param x            Filter state.
     * @param P            Filter covariance.
     * @param observations The epoch's observations (the time).
     * @return The outcome, with @c split_endings; accepted when at least one constellation is, else the whole set's.
     */
    WlcSearch searchBySystem_(const WlcEpoch& ep, const NlSearchProblem& all, const NlSearchProblem* by_rule,
                              const std::vector<DdPair>& pairs, const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                              const std::vector<PppObservation>& observations);

    /**
     * @brief Count a second search (@ref AmbiguityResolverConfig::wl_rounding_adds) and write its @c WLFALLBACK line.
     *
     * @param ep      The epoch (time and logger).
     * @param all     The larger set's problem.
     * @param first   Its search, refused.
     * @param by_rule The problem of the rule's own lanes.
     * @param second  Its search.
     * @param pairs   The epoch's DD pairs.
     */
    void noteSecondSearch_(const WlcEpoch& ep, const NlSearchProblem& all, const WlcSearch& first,
                           const NlSearchProblem& by_rule, const WlcSearch& second, const std::vector<DdPair>& pairs);

    /**
     * @brief The extra-wide lanes decided first (@ref AmbiguityResolverConfig::ewl_decided_first): the release edges
     *        of the held lanes, then one call of the lanes not yet held, held as pseudo-observations when admitted.
     *
     * @param pairs        The epoch's DD pairs.
     * @param observations The epoch's observations (for the pair grouping and the epoch time).
     * @param x            Filter state.
     * @param P            Filter covariance.
     * @param x_out        Written when the call is held: the state after the pseudo-observations.
     * @param P_out        Written with @p x_out.
     * @param release      Appended: satellites whose held lane the float contradicts.
     * @return True when the state was written (@p x_out, @p P_out).
     */
    bool decideExtraWideLanesFirst_(const std::vector<DdPair>& pairs, const std::vector<PppObservation>& observations,
                                    const Eigen::VectorXd& x, const Eigen::MatrixXd& P, Eigen::VectorXd& x_out,
                                    Eigen::MatrixXd& P_out, std::vector<std::string>& release);

    /**
     * @brief The pivot of each narrow-lane candidate: its reference satellite and its two signals.
     *
     * @param candidates The call's narrow-lane candidates.
     * @param pairs      The epoch's DD pairs.
     * @return One pivot per candidate, in their order.
     */
    static std::vector<PairPivot> pivotsOf_(const std::vector<NlCandidate>& candidates,
                                            const std::vector<DdPair>& pairs);

    /// One narrow-lane search as the pair form's conditions read it; every entry per candidate, in their order.
    struct PairCall {
        const std::vector<NlCandidate>& candidates;   ///< The call's narrow-lane candidates.
        const std::vector<DdPair>&      pairs;        ///< The epoch's DD pairs.
        const Eigen::VectorXd&          y;            ///< The searched floats (N_1-aligned) [cycles].
        const Eigen::VectorXd&          afix;         ///< The best integer candidate [cycles].
        const Eigen::VectorXd&          q;            ///< The formal variances before the floor [cycles^2]; with nl_pair_held_through_reference, 0 for a held candidate (@ref candidateHeld_).
        const Eigen::MatrixXd&          Q;            ///< The covariance the search ran on, with the floor [cycles^2].
        double                          tow;          ///< Epoch time of week [s], for the log lines.
    };

    /**
     * @brief The pair form's settle, common-fraction and small-call conditions on a call the fit
     *        admitted, with their counters, a PAIRCOND debug line and, on a refused call, its pairs.
     *
     * The settle condition reads each candidate alone; the common-fraction condition and the
     * small-call rule read the candidates of one pivot at a time, unless their scopes say otherwise
     * (@ref testCommonFraction, @ref testSmallCallOdds).
     *
     * @param call     The call.
     * @param y0       Per candidate, the float at its run's first call (@ref stepPairRuns_).
     * @param q0       The formal variance then.
     * @param has_run  Whether an earlier call of the run exists.
     * @return True when an armed condition refuses the call.
     */
    bool pairConditionsRefuse_(const PairCall& call, const std::vector<double>& y0, const std::vector<double>& q0,
                               const std::vector<bool>& has_run);

    /**
     * @brief The common-fraction condition on one call in the scope in force; on a call of more than one pivot group,
     *        the counters of every scope and a PAIRCOMMON debug line with what each reads.
     *
     * @param groups The call's pivot groups.
     * @param tow    Epoch time of week [s], for the line.
     * @return The outcome in the scope in force.
     */
    GroupsCommonTest commonFractionRule_(const std::vector<PairGroup>& groups, double tow);

    /**
     * @brief The small-call rule on one call in the scope in force; on a call of more than one pivot group, the
     *        counters of every scope (they are equal on any other).
     *
     * @param groups The call's pivot groups.
     * @param Q      The covariance the search ran on [cycles^2].
     * @param given  Written: the arcs the conditional scope reads given the other groups' integers, whichever scope
     *               is in force.
     * @return The outcome in the scope in force.
     */
    GroupsSmallCallTest smallCallRule_(const std::vector<PairGroup>& groups, const Eigen::MatrixXd& Q,
                                       std::vector<ArcGivenOthers>& given);

    /**
     * @brief The PAIRREFUSED debug lines of a call the pair conditions refused, one per candidate: its float, the
     *        integer the search chose, its fraction and sigma, whether it is a new arc, and what the conditional
     *        scope of the small-call rule reads of it.
     *
     * @param call  The call.
     * @param given The arcs read given the other groups' integers (@ref smallCallRule_).
     */
    void logRefusedPairs_(const PairCall& call, const std::vector<ArcGivenOthers>& given) const;

    /**
     * @brief The arcs of a call that the conditional scope of the small-call rule reads given the other groups' integers:
     *        one PAIRGIVEN debug line each, and the run-end counts of those in an admitted call.
     *
     * @param call    The call.
     * @param given   Those arcs (@ref smallCallRule_).
     * @param refused Whether the pair conditions refuse the call.
     */
    void noteGivenArcs_(const PairCall& call, const std::vector<ArcGivenOthers>& given, bool refused);

    /**
     * @brief Count a call of more than one pivot group that the common-fraction or the small-call condition
     *        tested, and write one PAIRGROUP debug line per group.
     *
     * Any other call leaves no trace here: its PAIRCOND line says it all.
     *
     * @param groups The call's pivot groups.
     * @param common Their common-fraction outcome (empty when that condition is off).
     * @param odds   Their small-call outcome (empty when that rule is off).
     * @param tow    Epoch time of week [s], for the lines.
     */
    void notePivotGroups_(const std::vector<PairGroup>& groups, const GroupsCommonTest& common,
                          const GroupsSmallCallTest& odds, double tow);

    /// The run-end line's clauses on the scopes of the common-fraction condition and of the small-call rule, one for
    /// each that met a call of more than one pivot group.
    std::string pairScopesClauses_() const;

    /// Count one wide-lane row of the admission form against the fixed rule's verdict.
    void countWlForm_(bool form_admits, bool cap_admits);

    /**
     * @brief The SEARCHSPECTRUM line of one narrow-lane search (@ref AmbiguityResolverConfig::log_search_spectrum):
     *        the searched (floored) problem's ratio, distances, conditional variances and bootstrap success rate,
     *        and the same of the search repeated on the formal matrix without the floor.  Log only: the formal
     *        search's result is used nowhere else.
     *
     * @param tow      Epoch time [s].
     * @param y        The searched floats [cycles].
     * @param Q_formal The searched covariance before the error floor [cycles^2].
     * @param s        The searched problem's two best squared distances.
     * @param d        The searched problem's conditional variances after decorrelation [cycles^2].
     */
    void logSearchSpectrum_(double tow, const Eigen::VectorXd& y, const Eigen::MatrixXd& Q_formal,
                            const Eigen::VectorXd& s, const Eigen::VectorXd& d) const;

    /**
     * @brief Stage S1: gather the epoch's DD pairs by satellite pair (rules W1, W2).
     *
     * A pair is kept when its satellite is observed and its signal has a finite positive
     * frequency and wavelength; the kept pairs are grouped by "sat_i|sat_ref" in key order,
     * each group with its signals in pair order and their split into two primary signals and
     * extras (@ref splitPrimaryAndExtra; with the extra signals off, exactly two signals).
     * Also sets the epoch time and the log flag.
     *
     * @param pairs         The epoch's DD pairs.
     * @param observations  The epoch's observations (system, satellite, time).
     * @param[out] ep       Its groups, tow and log_lines are written.
     */
    void groupSatellitePairs_(const std::vector<DdPair>& pairs,
                              const std::vector<PppObservation>& observations,
                              WlcEpoch& ep) const;

    /**
     * @brief Stage S2: test the remembered holds against the float state (rules W3, W3a;
     *        @ref AmbiguityResolverConfig::hold_release_cyc).
     *
     * A hold is tested when this epoch has its satellites, its reference and its two primary signals; any other stays as
     * it is.  The satellites to refloat for the contradicted ones are chosen by @ref chooseReleaseSatellites_, never a
     * frozen pivot under search_includes_pivot (@ref redirectPivotRelease).  Nothing is tested with the key at 0.
     *
     * Writes of its own: @c held_pairs_ (the holds of the returned satellites are forgotten), @c n_hold_releases_,
     * @c search_pivot_counters_, the counter of @ref holdContradicted_, and the @c HOLDREL lines.
     *
     * @param ep     The epoch: its groups, and in @c released the satellites the partner rule already took out.
     * @param pairs  The epoch's DD pairs.
     * @param x      Filter state.
     * @return The satellites to refloat, sorted; they sit out this epoch's search.
     */
    std::vector<std::string> testHeldPairs_(const WlcEpoch& ep, const std::vector<DdPair>& pairs,
                                            const Eigen::VectorXd& x);

    /**
     * @brief Does the float contradict one hold: its wide lane, its ionosphere-free combination (@ref holdMisfit_) or a
     *        held extra-wide lane off by more than @ref AmbiguityResolverConfig::hold_release_cyc?
     *
     * Writes of its own: @c extra_counters_.releases_caused and one @c HOLDREL line for each thing that is off.
     *
     * @param hold   The hold.
     * @param g      Its satellite pair in this epoch, with a usable split.
     * @param pairs  The epoch's DD pairs; the pair's two primary ones lie inside @p x.
     * @param x      Filter state.
     * @param ep     The epoch (time and logger).
     * @return True when the hold is contradicted.
     */
    bool holdContradicted_(const AmbiguityResolution::HeldPairFix& hold, const WlcGroup& g,
                           const std::vector<DdPair>& pairs, const Eigen::VectorXd& x, const WlcEpoch& ep);

    /**
     * @brief The receiver's scale at this epoch (rule W5e), once, ahead of every pair's wide lane.
     *
     * Forms one value (@ref wlScaleValue) for each pair the wide-lane decision will read: a usable split, neither satellite
     * sitting out, held pairs included.  A pair one of whose four post-fit rows is missing, or is differenced against another
     * satellite than the pair's reference, is left out.  Does nothing unless @ref wlReceiverScaleActive.
     *
     * Writes of its own: @c wl_scale_window_, @c wl_receiver_scale_, the scale in @c wl_rounding_counters_, and one
     * @c WLSCALE line; it empties @c postfit_rows_.
     *
     * @param ep            The epoch, after S2.
     * @param pairs         Its DD pairs.
     * @param observations  Its observations (the time).
     */
    void stepReceiverScale_(const WlcEpoch& ep, const std::vector<DdPair>& pairs,
                            const std::vector<PppObservation>& observations);

    /// True when both ambiguities of a DD pair lie inside a state of @p nx entries.
    static bool pairInState_(const DdPair& p, int nx) {
        return p.state_idx_i >= 0 && p.state_idx_i < nx && p.state_idx_ref >= 0 && p.state_idx_ref < nx;
    }

    /**
     * @brief Stage S3: the DD wide-lane integer of one satellite pair (rules W4, W5a, W5b, W5c, W5d).
     *
     * A pair with a satellite that sits out (@c WlcEpoch::released) has none.  With
     * @ref AmbiguityResolverConfig::wl_from_float the integer comes from the float states, by the code and the
     * ionosphere-free phase together (@ref decideWlBranchOfPair_, when @c WlcEpoch::branch_check is set) or by the code
     * alone (@ref admitFloatWideLane_), a newcomer's is then tested for having settled (@ref admitNewcomer_), and one
     * @c WLFLOAT line says the outcome; without it, from the Melbourne-Wubbena detector's map.
     *
     * Writes of its own: none; those of the form that decides are named there.
     *
     * @param g               The satellite pair, with a usable split.
     * @param pairs           The epoch's DD pairs.
     * @param x               Filter state.
     * @param P               Filter covariance.
     * @param wl_ambiguities  The detector's integers by "SAT_SIGHI_SIGLO" (read without wl_from_float only).
     * @param[in,out] ep      The epoch; the branch check adds to its @c branch.
     * @return The wide lane, or nothing when the pair has none this epoch.
     */
    std::optional<WlcWideLane> decideWideLane_(const WlcGroup& g, const std::vector<DdPair>& pairs,
                                               const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                               const std::map<std::string, int>& wl_ambiguities, WlcEpoch& ep);

    /**
     * @brief Does the code admit the float wide lane of one pair, without the branch check?
     *
     * By the rule in force, which is the sigma rule (@ref AmbiguityResolverConfig::wl_admit_sigma_test) or the fixed rule
     * |d| + 3 sigma_w <= wl_max_frac.  Where @ref AmbiguityResolverConfig::wl_admit_rounding_test covers the signal pair,
     * by the rounding test (@ref roundingVerdict_) in the rule's place, or by either with
     * @ref AmbiguityResolverConfig::wl_rounding_adds.
     *
     * Writes of its own: @c wl_rounding_counters_ and the pair's run in @c wl_code_runs_ (with its settle history in
     * @c wl_settle_runs_) under the rounding test, @c fixing_gate_counters_ under the sigma rule, the signal pair's entry
     * of @c wl_signal_pairs_ under wl_rounding_scope, and the @c WLROUND line.
     *
     * @param p_hi  DD pair on the higher frequency.
     * @param p_lo  DD pair on the lower frequency (same satellites).
     * @param f1    Higher frequency [Hz].
     * @param f2    Lower frequency [Hz].
     * @param fw    Float wide lane of the pair (@ref floatWidelane_).
     * @param ep    The epoch (time and logger).
     * @param[out] by_rule  Whether the rule in force alone admits it (true where the rounding test stands in its place).
     * @return True when round(w) is admitted.
     */
    bool admitFloatWideLane_(const DdPair& p_hi, const DdPair& p_lo, double f1, double f2,
                             const FloatWidelane& fw, const WlcEpoch& ep, bool& by_rule);

    /**
     * @brief Whether a wide lane keeps its admission: the settle test for a newcomer
     *        (@ref AmbiguityResolverConfig::wl_newcomer_settle_test).
     *
     * Reads the pairs whose narrow lane cannot tell a wrong wide lane (@ref wlPhaseDecidable).  Their history is written at
     * every epoch, whatever the rule said and with no set held, so that it is there when the first set is.
     *
     * Writes of its own: the pair's settle history in @c wl_settle_runs_, @c wl_newcomer_counters_, and the @c WLNEWCOMER
     * line at each refusal and at a satellite's first admission after one.
     *
     * @param p_hi     The satellite pair on the higher frequency; its @c sat_i is the newcomer.
     * @param p_lo     The same pair on the lower frequency.
     * @param f1       The higher frequency [Hz].
     * @param f2       The lower frequency [Hz].
     * @param fw       Its float wide lane and stated sigma [cycles].
     * @param admitted Whether the wide-lane rule admitted it.
     * @param ep       The epoch (time and logger).
     * @return @p admitted, or false when the test refuses.
     */
    bool admitNewcomer_(const DdPair& p_hi, const DdPair& p_lo, double f1, double f2, const FloatWidelane& fw,
                        bool admitted, const WlcEpoch& ep);

    /**
     * @brief Stage S5: answer the epoch's persisted contradictions between the code and the phase (rule W9).
     *
     * Writes of its own: @c wl_branch_counters_.satellites_returned and one @c WLBRANCH line a satellite.
     *
     * @param ep  The epoch, after S3 has seen every pair.
     * @return The satellites whose receiver-satellite code-bias states the caller returns to their prior, sorted.
     */
    std::vector<std::string> settleContradictions_(const WlcEpoch& ep);

    /**
     * @brief Stage S9: write the summary line and the QBCOND line of a search outcome.
     *
     * @param ep        The epoch (its logger).
     * @param path      Full fix, partial fix or refused partial search.
     * @param n_nl      Number of narrow-lane candidates searched.
     * @param n_fixed   Number fixed (n_nl for a full fix, the kept count for a partial one).
     * @param ratio     The ratio reported (the full set's, or the accepted subset's).
     * @param p_s       Bootstrap success rate of the fix (unused for Reject).
     * @param max_frac  Worst |float - integer| of the fix [cycles] (unused for Reject).
     * @param qb_pre    Conditioning of the search covariance before the fix.
     * @param qb_post   Conditioning rebuilt from the fixed covariance (unused for Reject,
     *                  whose line carries literal zeros).
     */
    void reportFix_(const WlcEpoch& ep, WlcFixPath path, int n_nl, int n_fixed, double ratio, double p_s,
                    double max_frac, const QbCond& qb_pre, const QbCond& qb_post);

    /**
     * @brief Two-step WL/NL resolution using known WL integers.
     *
     * For each satellite pair that has DD pairs on two frequencies and a
     * known DD WL integer, the (L1, L2) DD pair is transformed to the
     * NL domain.  LAMBDA runs on the NL-only set: unpaired DD
     * ambiguities without a matching second frequency or WL integer are
     * excluded to avoid contaminating the ratio test.  The fixed NL
     * integers are back-transformed to the original signal domain.  The
     * @c min_arc_info maturity gate applies here.
     *
     * The wide lanes are decided once.  With @ref AmbiguityResolverConfig::wl_rounding_adds a refused search is repeated
     * over those that need no rounding form; the ending and the ratio returned are the last search's.
     *
     * @param pairs            DD pairs (from buildDdPairs).
     * @param x                Full state vector.
     * @param P                Full covariance matrix.
     * @param wl_ambiguities   Resolved SD WL integers from MW detector.
     * @param observations     Observations (for system/frequency info).
     * @return AmbiguityResolution result, or empty if the method is not applicable.
     */
    AmbiguityResolution resolveWlConstrained(
        const std::vector<DdPair>& pairs,
        const Eigen::VectorXd& x,
        const Eigen::MatrixXd& P,
        const std::map<std::string, int>& wl_ambiguities,
        const std::vector<PppObservation>& observations);

    /**
     * @brief WL-only resolution: apply MW-resolved WL integers as Kalman
     *        pseudo-observations on the SD ambiguity state, no LAMBDA NL search.
     *
     * For each pair of DD ambiguities (L1, L2) on the same satellite pair where
     * the DD WL integer is known from MW slip detection, constrains the cycle-
     * domain combination
     *     (DD_L1 / λ_L1) − (DD_L2 / λ_L2) = WL_int
     * via a Kalman update with @c wl_only_pseudo_var (cycles²) variance.  The
     * fixed_state and fixed_covariance returned reflect the WL-constrained
     * float, not a full integer fix.  Useful as a conservative AR mode
     * before enabling the full WL+NL LAMBDA pipeline: WL via MW is robust
     * even when float NL covariance hasn't converged enough for safe
     * integer rounding.
     *
     * Skipped under both convergence gates, as the LAMBDA paths are.
     *
     * Each DD WL integer combines two zero-difference MW arcs (N_i − N_ref);
     * the per-fix confidence gate @c wl_max_frac is applied to both arcs, so
     * a pair is left float this epoch if either arc's running fractional
     * residual exceeds the cap.  This mirrors the gate in
     * @c applyMwWlConstraintsNlWl_ but is stronger by construction (the NlWl
     * counterpart gates a single arc).  The @c wl_only_ffr gate and the
     * @c wl_only_max_innov_cyc screen follow when armed; if they reject every
     * constraint, the result stays float with @c gate_reason 5.
     *
     * @param pairs           DD pairs (from buildDdPairs).
     * @param x               Full state vector.
     * @param P               Full covariance matrix.
     * @param wl_ambiguities  Resolved SD WL integers from the MW detector.
     * @param wl_fractions    Per-arc WL fractional residuals (same keys as
     *                        @p wl_ambiguities); used by the @c wl_max_frac gate.
     * @param observations    Observations for system/frequency lookup.
     * @param wl_quality      Per-arc MW quality; used by the @c wl_only_ffr gate.
     * @return AmbiguityResolution with success=true if at least one WL
     *         constraint was applied; ratio is set to +∞ as a sentinel
     *         (no LAMBDA ratio test ran).
     */
    AmbiguityResolution resolveWlOnly(
        const std::vector<DdPair>& pairs,
        const Eigen::VectorXd& x,
        const Eigen::MatrixXd& P,
        const std::map<std::string, int>& wl_ambiguities,
        const std::map<std::string, double>& wl_fractions,
        const std::vector<PppObservation>& observations,
        const std::map<std::string, WlArcQuality>& wl_quality);

    /**
     * @brief Bootstrap FFR success rate of a set of MW WL constraints, taken
     *        over the distinct arcs backing them.
     *
     * The failure event belongs to the arc, not to the DD: many DD constraints
     * share the pivot arc, so a wrong pivot integer makes every one of them
     * wrong together.  Multiplying a per-DD term would count that shared
     * failure once per DD and understate the joint success, so the product
     * runs over distinct arcs.  Each arc contributes the same per-component
     * term the LAMBDA tier uses, `erf(1/(2√2·σ))`
     * (@ref ils::computeBootstrapSuccessRate), so the two tiers report one
     * comparable quantity.
     *
     * Fail-safe: an arc with no quality entry, an immature arc
     * (`count < wl_only_min_arc_count`), or a non-finite or negative σ
     * contributes 0, so an arc whose failure rate cannot be bounded never
     * reads as reliable.  A pivot marked @c exact contributes 1.  An empty
     * @p arc_keys returns 0.
     *
     * @param arc_keys  distinct MW arc keys backing the constraint set
     * @param wl_quality per-arc quality from the caller
     * @param worst_key  OUT (optional): the arc with the lowest contribution,
     *                   which backward elimination drops next
     * @return Π over arcs of the per-arc rounding success rate, in [0,1]
     */
    double wlArcSuccessRate_(const std::set<std::string>& arc_keys,
                             const std::map<std::string, WlArcQuality>& wl_quality,
                             std::string* worst_key) const;

    /**
     * @brief Apply MW-resolved WL integers in the @c StateAmbiguityBasis::NlWl
     *        basis: one Kalman pseudo-observation row per (sat, band-pair).
     *
     * The WL state column under NlWl is, by construction, the SD wide-lane
     * ambiguity (post-BSSD).  For each (constellation, band-pair) group, the
     * highest-elevation eligible satellite is the AR-internal pivot; for every
     * other satellite this method forms the DD WL integer
     * @c MW(sat_i) − MW(sat_pivot) and applies the constraint
     * @code{.unparsed}
     *     wl_state(sat_i) − wl_state(sat_pivot) = DD_WL_int  cycles
     * @endcode
     * with measurement noise @c config_.wl_only_pseudo_var (cycles²) on
     * a single Kalman row.  The row is expressed through the NL and WL state
     * columns and has 1 to 4 nonzero entries, depending on the band pair, the
     * reference band and whether the AR pivot's columns are BSSD-frozen.  When
     * the AR pivot coincides with the BSSD pivot, that pivot's WL column is
     * zero-covariance and the row reduces to a single state (the diagonal WL
     * constraint of the Phase 4 design).  The @c wl_max_frac gate (one arc),
     * the @c wl_only_ffr gate and the @c wl_only_max_innov_cyc screen apply as
     * in resolveWlOnly (@c GnssProcessor::AmbiguityResolver::resolveWlOnly).
     *
     * @param state_manager   Filter state holding NL/WL ambiguity entries.
     * @param x               Float state vector (working copy).
     * @param P               Float covariance matrix (working copy).
     * @param wl_ambiguities  MW-resolved SD WL integers keyed by
     *                        @c "<sat>_<sig_a>_<sig_b>" stats keys.
     * @param wl_fractions    Worst-case fractional WL residual (WL cycles) of each
     *                        locked arc, same keys; an arc without an entry reads as 0.
     *                        Compared with @c wl_max_frac by the single-arc gate.
     * @param observations    Per-satellite observations (for elevation
     *                        and constellation lookup).
     * @param wl_quality      Per-arc WL lock quality (sigma of the arc mean and sample
     *                        count) from the MW detector, same keys; bounds the joint
     *                        rounding success rate of the constraint set.
     * @return AmbiguityResolution containing the WL-constrained float
     *         state and covariance; @c success=true when at least one
     *         constraint was applied.  @c ratio is set to +∞ as a
     *         sentinel: no LAMBDA ratio test ran.
     */
    AmbiguityResolution applyMwWlConstraintsNlWl_(
        const StateManager& state_manager,
        const Eigen::VectorXd& x,
        const Eigen::MatrixXd& P,
        const std::map<std::string, int>& wl_ambiguities,
        const std::map<std::string, double>& wl_fractions,
        const std::vector<PppObservation>& observations,
        const std::map<std::string, WlArcQuality>& wl_quality);
};

} // namespace GnssProcessor
