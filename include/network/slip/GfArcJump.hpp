#pragma once
/**
 * @file GfArcJump.hpp
 * @brief The arc-scoped geometry-free jump trigger (slip-ladder defect 1): a
 *        pre-solve slip test per (station, satellite) dual-frequency arc, drained in
 *        PASS A beside the IF-phase triple-difference driver.
 *
 * ## The blind spot it closes
 *
 * The network's pre-solve slip layer has two time-difference detectors, MW and the
 * pooled IF-phase triple difference (IF-TD), plus the receiver's LLI.  Three slip
 * classes pass all of them (docs/record/refound/ARL_integer_ambiguity_ladder_2026-10-09.md,
 * section 12, the slip ladder):
 *   - an equal count on both bands, (1,1): MW does not move, and the IF step,
 *     0.1070 m, sits exactly on the IF-TD floor (rung S4b, detected about half the
 *     time);
 *   - the 60/77 family, (4,5), (3,4), (7,9), (8,10): one wide-lane cycle or two, an IF
 *     step of a few centimetres, and a geometry-free step of 0.41 to 0.92 m that the
 *     free slant ionosphere absorbs (rung S8, the only rung that produced wrong
 *     integers);
 *   - the epoch after an IF-TD flag: the detector restarts the satellite's chain, so a slip repeated one epoch later
 *     has no sample (rung S7, repetition 2), unless network.cycle_slip.if_phase_td_reseed_on_flag keeps the chain.
 * The one pre-fit witness of all three is the raw geometry-free phase step.
 *
 * ## The test
 *
 * Per arc, with GF = lambda1 L1 - lambda2 L2 in metres (@c RawSlipObs::gf_m) and the
 * one-epoch step d(t) = GF(t) - GF(t-1):
 *
 *     r(t) = d(t) - d(t_c),   t_c the arc's last CLEAN step,
 *     flag when |r(t)| > max(floor_m, k * 1.4826 * MAD(the arc's recent clean r)).
 *
 * The reference is the last clean step, not the previous one.  A flagged step never
 * becomes the reference, so a slip repeated at the next epoch still differs from it
 * (rung S7), while an isolated slip flags once: the step after it is ordinary and
 * matches the reference again.  The scale term is off for k = 0, and while the arc
 * holds fewer than @ref GnssProcessor::GfArcJumpParams::min_count "GfArcJumpParams::min_count" clean values.
 *
 * An arc is consecutive processed epochs on the same primary pair with the same step
 * span.  A gap, a pair change or a span change restarts it: the restart sample opens
 * the arc, the next step seeds the reference untested, and testing begins at the third
 * sample.  A slip inside the seed step becomes part of the reference, so the ordinary
 * step after it departs from the reference by the slip (opposite sign) and flags one
 * epoch late.
 *
 * A persistent change of the GF rate (an ionospheric front) is indistinguishable from
 * a repeated slip for one epoch, and against a locked reference it would flag every
 * epoch.  After @ref GnssProcessor::kGfArcJumpMaxFlagRun "kGfArcJumpMaxFlagRun" consecutive flags the reference is therefore
 * re-seeded from the next step, which bounds a rate change at that many flags.
 *
 * ## The response
 *
 * A flag with a warm carry frees the pair's two bands as the IF-TD pair refloat does:
 * the pending-reseed mark, the free-epoch latch (@c RelevelEpochState::free_ambs with
 * the cause bit @c kCauseGfJump), the invariant-carry funnel insert under carry_invariant, and
 * the void of any outstanding bridge pend of that (station, satellite).  A band the
 * common-band verdict refuses stays pinned (the MW, loss-of-lock, IF-TD and three-carrier drains ask it too, re-entries
 * and restarts do not).  A band an earlier drain already freed this epoch takes only the cause bit, so the
 * record names every tier that saw the slip while the response, and any pend that
 * drain created, is left as it was.  A cold carry makes the flag diagnostic.
 *
 * ## The joint form (network.cycle_slip.gf_arc_jump_joint_bar)
 *
 * At 30 s a disturbed ionosphere moves the geometry-free phase by up to tens of
 * centimetres per epoch, so a bar on |r| alone either fires on the ionosphere or misses
 * small slips.  The joint form keeps the arc's reference, its re-seed and its response,
 * and replaces the decision.  For each tested line of sight it forms three residuals of
 * this epoch's step, each in a scale measured from the data:
 *   - geometry-free: r (above), in the station's disturbance scale
 *     s_GF = M(el) x max(s_epoch, s_trail): s_epoch is 1.4826 x MAD over the station's
 *     OTHER arcs at this epoch of their one-epoch second difference over M, s_trail the
 *     median of the station's all-arc scale over its previous
 *     @ref GnssProcessor::kGfArcJumpJointTrailEpochs "kGfArcJumpJointTrailEpochs" epochs, and M the
 *     ionospheric slant factor of a thin shell at
 *     @ref GnssProcessor::kGfArcJumpJointShellHeightM "kGfArcJumpJointShellHeightM";
 *   - wide lane: MW minus the median of the arc's previous
 *     @ref GnssProcessor::kGfArcJumpJointMwWindow "kGfArcJumpJointMwWindow" MW values, in their
 *     interquartile range over 1.349;
 *   - ionosphere-free: the link's own step in the IF-TD detector's pool
 *     (@ref GnssProcessor::satelliteStepLinkOwn "satelliteStepLinkOwn"), in the detector's scale (s_eff
 *     times the elevation map).  The detector's value holds more than the link's step: a step of a
 *     satellite's clock reaches every station alike, a slip of the station's reference satellite all
 *     its others, and neither moves the other two residuals; left in, they would read as slips of
 *     links that did not slip.  The reference satellite has a step of its own.
 * A slip (n1, n2) moves them by n1 lambda1 - n2 lambda2, lambda_WL (n1 - n2) and its
 * ionosphere-free step, each at the line of sight's own two carriers
 * (@ref GnssProcessor::gfSlipSteps "gfSlipSteps"); the ionosphere moves the geometry-free
 * phase alone.  The statistic is the log-likelihood ratio
 *   T = sum_k y_k^2 / s_k^2 - min over (n1, n2) != (0, 0) of sum_k (y_k - Delta_k)^2 / s_k^2
 * over |n1|, |n2| <= @ref GnssProcessor::kGfArcJumpJointMaxCycles "kGfArcJumpJointMaxCycles"; a term
 * with no scale is left out, and with no term left the line of sight is not tested
 * (counted).  A flag is T above the bar, the one parameter: the (1 - alpha) quantile of
 * T on clean data at a stated false-trip rate alpha (34.8 is alpha = 1e-3 on
 * day 144 of 2026).  The present trigger's floor and multiplier decide nothing; its verdict is still formed, for the
 * comparison at the run end and in the event row.  Off (0, the default) the trigger is the present one, byte-identical.
 *
 * ## The hybrid form (network.cycle_slip.gf_arc_jump_hybrid_m)
 *
 * The same three residuals and the same statistic T, with every scale and its law stated, so the flag is
 * a p-value at alpha = @ref GnssProcessor::kGfArcJumpHybridAlpha "kGfArcJumpHybridAlpha" and no bar is fitted
 * to a day.  The geometry-free term is r, the wide-lane term the one-epoch MW step, the ionosphere-free term
 * the joint form's.  Each term is scaled in one of two ways:
 *   - warm (the line of sight holds m unflagged values of the term): its own variance, the mean square of
 *     those m values (r over the slant factor M, the MW step, the IF-TD sample over the elevation map, then
 *     times today's M or map), so the standardized term is Student t with m degrees of freedom; flagged
 *     values never enter it;
 *   - cold (fewer than m values; a new station from its third epoch): the station's other tested lines of
 *     sight at this epoch, leave-one-out median and 1.4826 MAD times sqrt(1 + pi / (2n)) with at least
 *     @ref GnssProcessor::kGfArcJumpHybridMinOthers "kGfArcJumpHybridMinOthers" others, and Student t whose
 *     degrees of freedom and scale factor are fitted to the network's pool of these standardized values at
 *     the epoch (network/qc/CrossSectionTest: nu from the 95 % point over the median).
 * The p-value is the union bound over the @ref GnssProcessor::kGfArcJumpHybridNear "kGfArcJumpHybridNear"
 * integer pairs nearest no slip: for pair n the event is a'u > z, u_i the standardized terms, a_i their
 * weights in the direction of the pair (sum a_i^2 = 1), z = (T + d_n^2) / (2 d_n); its tail is the larger of
 * Student t with Welch-Satterthwaite degrees of freedom and the single-big-jump sum of the terms' tails.
 * A flag is p < alpha with T > 0 (the likelihood ratio's decision point: a slip explains the step better than no
 * slip); a step that rejects no slip but fits no integer pair better is not a slip (counted, not flagged).
 *
 * The ionosphere-free term's own scale can fail (@c network.cycle_slip.gf_arc_jump_own_scale_check).  Its value is what a
 * line of sight keeps after its satellite's and its station's common steps are taken out by medians, and the one in the
 * middle keeps nothing.  Where that happens m epochs running the own scale is some micrometres, and the next ordinary step
 * stands thousands of scales out, on a pair such as (7, 9) that hardly moves this term.  The flagged value does not enter
 * the memory, so the same scale flags the line of sight again, epoch after epoch.  With the key an own scale that is
 * impossible beside the station's other lines of sight and beside the network's typical station is not believed, and the
 * cold scale stands in (@ref gfArcJumpOwnScaleBelieved): the ratio of the variances lies under the lower quantile, at
 * alpha, of the F law with m and nu degrees of freedom, nu being the cold term's (@ref gfArcJumpLeastOwnShare).  Both,
 * because a receiver that loses track throws all its lines of sight about: beside those a sound own scale looks
 * impossible, and it is the one that finds the slip.  The other two terms are no remainders of a fit.  Where the others'
 * scale is nothing the own one stands unchecked (about one reading in a thousand at a station with one constellation).
 *
 * The cold
 * fit needs every station's values, so the drain steps every station first
 * and decides after.  Off (0, the default) the trigger is unchanged, byte-identical.
 *
 * ## State and threading
 *
 * The knob snapshot is @c SlipQcParams::gf_jump, the per-arc state @c RawSlipHistory::gf_arcs, the run counters
 * @c SlipQcCounters::gf_jump.  The stations step in parallel, form the hybrid form's terms in parallel and, under the
 * joint and the hybrid form, decide in parallel, each its own lines of sight (network/slip/GfArcJumpStages.hpp).  The fit
 * of the cold terms runs on one thread, on a pool joined in station order, and the flags are answered in station order, so the output is the same at any thread count.  A resumed run starts every arc cold, unless network.resume_station_memory_restore puts back each arc's last sample, reference, flag run and
 * clean r values (network/state/StationMemory.hpp); the other fields of an arc start empty either way.
 */

#include <array>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct NetStation;
struct SyncedEpoch;
struct NetworkRunTraces;
struct RelevelEpochState;
struct RelevelPend;
struct CommonBandEpoch;
struct SlipQcChannel;
struct NetworkRunEndView;

/// Consecutive flags on one arc after which its reference is re-seeded from the next
/// step.  Two is the smallest cap that still catches a slip repeated at the next epoch
/// (ladder rung S7), and it bounds a persistent GF-rate change at two flags.
inline constexpr int kGfArcJumpMaxFlagRun = 2;

/// Tolerance (s) on the step span: a step whose span differs from the reference step's
/// by more than this (a skipped processed epoch, a decimation change) is not
/// comparable, and the arc restarts.
inline constexpr double kGfArcJumpSpanTolS = 1.0e-3;

/// The witness rule (network.cycle_slip.gf_arc_jump_witness_k): one-epoch GF steps kept per
/// arc for its own ionospheric scale (every step, flagged or not; 20 epochs = 10 min at 30 s).
inline constexpr std::size_t kGfArcJumpScaleSteps = 20;
/// Steps an arc needs before its scale enters the station's median.
inline constexpr std::size_t kGfArcJumpScaleMinSteps = 10;
/// Melbourne-Wubbena values kept per arc for the MW witness.
inline constexpr std::size_t kGfArcJumpMwWindow = 10;
/// MW values an arc needs before its MW witness is formed.
inline constexpr std::size_t kGfArcJumpMwMin = 5;
/// The MW witness: the MW more than this many wide-lane cycles from its recent median.
inline constexpr double kGfArcJumpMwWitnessCyc = 0.5;
/// The IF-TD witness: the IF-TD deviation above this fraction of its own threshold.
inline constexpr double kGfArcJumpIfTdWitnessFrac = 0.5;

/// The joint form (network.cycle_slip.gf_arc_jump_joint_bar): height of the ionosphere's thin shell (m)
/// in the slant factor of the station scale.  The standard single-layer value; not fitted.
inline constexpr double kGfArcJumpJointShellHeightM = 350.0e3;
/// Mean Earth radius (m) of the slant factor.
inline constexpr double kGfArcJumpJointEarthRadiusM = 6371.0e3;
/// The joint form's integer set: |n1|, |n2| up to this many cycles (every wide-lane step up to 30
/// cycles; a larger slip still fits some pair better than no slip).
inline constexpr int kGfArcJumpJointMaxCycles = 30;
/// MW values kept per arc for the joint form's wide-lane residual and scale (20 epochs = 10 min at
/// 30 s, the present trigger's window).
inline constexpr std::size_t kGfArcJumpJointMwWindow = 20;
/// MW values an arc needs before the wide-lane term enters (the present trigger's minimum count).
inline constexpr std::size_t kGfArcJumpJointMwMin = 10;
/// Other arcs of the station a leave-one-out station scale needs (a structural minimum).
inline constexpr std::size_t kGfArcJumpJointStaMinOthers = 4;
/// Station-epochs the trailing station scale spans (10 epochs = 5 min at 30 s).
inline constexpr std::size_t kGfArcJumpJointTrailEpochs = 10;
/// Finite station scales the trailing median needs.
inline constexpr std::size_t kGfArcJumpJointTrailMin = 3;
/// The hybrid form's significance level per tested line of sight: the false-trip rate set for the GF
/// trigger (1 per 1,000 link-epochs).
inline constexpr double kGfArcJumpHybridAlpha = 1.0e-3;
/// Integer pairs of the hybrid form's union bound: the pairs nearest no slip, which carry the bound (farther
/// pairs add tails orders of magnitude smaller).
inline constexpr std::size_t kGfArcJumpHybridNear = 24;
/// Other tested lines of sight of the station a cold term needs: the smallest set whose MAD still tolerates
/// one other slipped line of sight.
inline constexpr std::size_t kGfArcJumpHybridMinOthers = 3;
/// The two-sided tail probability of the cold fit's quantile point (the 95 % point over the median).
inline constexpr double kGfArcJumpHybridFitP2 = 0.05;

/// Knob snapshot of the trigger (network.cycle_slip.gf_arc_jump*), taken once per run.
struct GfArcJumpParams {
    bool   armed{false};    ///< Master arm (network.cycle_slip.gf_arc_jump); default off, byte-identical.
    double floor_m{0.04};   ///< Physical floor on |r| (m) (gf_arc_jump_m).  0.04 m sits below the (1,1) GF step of 0.0539 m and above the sim control's largest clean |r|, 0.0343 m.
    double k{0.0};          ///< Multiplier on the arc's robust scale (gf_arc_jump_k); 0 turns the scale term off.
    int    window{20};      ///< Clean r values kept per arc for the scale (gf_arc_jump_window).
    int    min_count{10};   ///< Clean values an arc must hold before the scale term applies (gf_arc_jump_min_count).
    /// The witness rule (gf_arc_jump_witness_k): 0 off; k > 0 keeps a flag with |r| at most k times the
    /// station's ionospheric scale only with a second witness (IF-TD, loss of lock, MW).
    double witness_k{0.0};
    /// The joint form (gf_arc_jump_joint_bar; file banner, "The joint form"): 0 off (the present
    /// test); > 0 the bar on the log-likelihood ratio T, which then decides every flag in place of
    /// floor_m and k (not read while hybrid_m is set: the hybrid form decides).
    double joint_bar{0.0};
    /// The hybrid form (gf_arc_jump_hybrid_m; file banner, "The hybrid form"): 0 off; m > 0 the values of a
    /// line of sight's own variance, and every flag a p-value at kGfArcJumpHybridAlpha.
    int    hybrid_m{0};
    /// The hybrid form's ionosphere-free term takes the station's scale where its own is impossible beside it
    /// (gf_arc_jump_own_scale_check; file banner, "The hybrid form").
    bool   own_scale_check{false};
    /// The joint form or the hybrid form is armed (both form the three residuals).
    bool jointArmed() const { return joint_bar > 0.0 || hybrid_m > 0; }
};

/// Cross-epoch state of one (station, satellite) arc.
struct GfArcJumpArc {
    long long   last_epoch{-1};  ///< Processed-epoch index of the last GF sample; -1 before the first.
    double      last_t_s{0.0};   ///< Its time (continuous GPS seconds).
    std::string sig1,            ///< First signal of the primary pair the GF was formed on.
                sig2;            ///< Second signal of that pair.
    double      gf_m{0.0};       ///< The last GF level (m).
    bool        has_ref{false};  ///< A reference step exists (the arc's last clean step).
    double      ref_step_m{0.0}; ///< The reference step d(t_c) (m).
    double      ref_span_s{0.0}; ///< The reference step's span (s).
    int         flag_run{0};     ///< Consecutive flagged steps.
    std::deque<double> clean_r;  ///< The last @ref GfArcJumpParams::window clean r values (m), oldest first.
    /// The last @ref kGfArcJumpScaleSteps one-epoch GF steps (m), flagged or not, oldest first (the arc's
    /// own ionospheric scale for the witness rule; kept whatever the rule's arming, read only when armed).
    std::deque<double> steps;
    /// The last @ref kGfArcJumpMwWindow Melbourne-Wubbena values (m), oldest first (the MW witness).
    std::deque<double> mw;
    /// The joint form: the previous one-epoch GF step (m), for the second difference the station
    /// scale reads; valid when @ref has_prev_step.  Kept only while the joint or the hybrid form is armed.
    double prev_step_m{0.0};
    bool   has_prev_step{false};  ///< @ref prev_step_m holds a step of this arc.
    /// The joint form: the last @ref kGfArcJumpJointMwWindow MW values (m), oldest first.  Kept only while the
    /// joint or the hybrid form is armed; not in the station memory (a resumed arc starts it empty).
    std::deque<double> mw_joint;
    /// The hybrid form: the last MW value (m) and its processed-epoch index, for the one-epoch MW step.
    double    hyb_last_mw_m{0.0};
    long long hyb_last_mw_epoch{-1};
    /// The hybrid form: the last @ref GfArcJumpParams::hybrid_m unflagged values of each term, oldest first:
    /// r over the slant factor, the MW step (m), the IF-TD sample over the elevation map.
    std::deque<double> hyb_gf, hyb_mw, hyb_if;
};

/// What one call of @ref gfArcJumpStep decided.
struct GfArcJumpVerdict {
    bool   tested{false};     ///< r was formed and thresholded (an opportunity).
    bool   flagged{false};    ///< |r| exceeded the threshold; after gfArcJumpSettle, the armed form's decision.
    bool   restarted{false};  ///< Continuity broke (gap, pair change, span change) on an arc that had a sample; the arc restarted.
    bool   reseeded{false};   ///< This flag completed a run of @ref kGfArcJumpMaxFlagRun; the next step seeds a fresh reference.
    double step_m{0.0};       ///< d(t) (m); 0 when no step was formed.
    double ref_step_m{0.0};   ///< d(t_c) the step was compared with (m); valid when @ref tested.
    double r_m{0.0};          ///< r(t) (m); valid when @ref tested.
    double thr_m{0.0};        ///< The threshold applied (m); valid when @ref tested.
    double scale_m{0.0};      ///< The robust scale used (m); 0 when the scale term was off.
    int    n_clean{0};        ///< Clean values the scale was formed from; 0 when the scale term was off.
    /// The arc's own ionospheric scale before this step: 1.4826 times the MAD of its last
    /// @ref kGfArcJumpScaleSteps steps (m); NaN with fewer than @ref kGfArcJumpScaleMinSteps.
    double s_link_m{std::numeric_limits<double>::quiet_NaN()};
    /// |MW - median of the arc's last MW values| (m); 0 with fewer than @ref kGfArcJumpMwMin, or no MW given.
    double mw_dev_m{0.0};
    /// The joint form: the second difference d(t) - d(t-1) (m), the station scale's input; NaN
    /// without a previous step or with neither the joint nor the hybrid form armed.
    double y2_m{std::numeric_limits<double>::quiet_NaN()};
    /// The joint form: MW minus the median of the arc's previous MW values (m); NaN with fewer than
    /// @ref kGfArcJumpJointMwMin or with neither the joint nor the hybrid form armed.
    double mw_y_m{std::numeric_limits<double>::quiet_NaN()};
    /// The joint form: the interquartile range over 1.349 of those MW values (m); NaN as @ref mw_y_m.
    double mw_s_m{std::numeric_limits<double>::quiet_NaN()};
    /// The hybrid form: the one-epoch MW step (m); NaN without the previous epoch's MW or the form off.
    double mw_step_m{std::numeric_limits<double>::quiet_NaN()};
    /// The hybrid form: this epoch's term values for the own histories (r / M, the MW step, the IF-TD sample
    /// over the elevation map); NaN where absent.  Set by the drain before the arc settles.
    double hyb_val[3]{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(),
                      std::numeric_limits<double>::quiet_NaN()};
};

/**
 * @brief The median of @p v, the mean of the two middle values for an even count.
 * @param v The values (taken by value: sorted in place).
 * @return The median; NaN for an empty sample.
 */
double gfArcJumpMedian(std::vector<double> v);

/**
 * @brief An arc's own ionospheric scale: 1.4826 times the median absolute deviation of its
 *        recent GF steps about their median (@ref gfArcJumpMedian for both medians).
 * @param steps The arc's recent one-epoch GF steps (m).
 * @return The scale (m); NaN with fewer than @ref kGfArcJumpScaleMinSteps steps.
 */
double gfArcJumpStepScale(const std::deque<double>& steps);

/**
 * @brief The witness rule on one flag: whether a flag of the present test stands.
 * @param abs_r     |r| of the flag (m).
 * @param s_sta_m   The station's ionospheric scale at this epoch (m); NaN when no tested arc had one.
 * @param witness_k The rule's multiplier (0: the rule off, every flag stands).
 * @param witness   A second witness on the line of sight at this epoch (IF-TD, loss of lock, MW).
 * @return true when the flag stands.
 */
bool gfArcJumpWitnessKeeps(double abs_r, double s_sta_m, double witness_k, bool witness);

/**
 * @brief Robust scale of an arc's clean r values: 1.4826 times the median absolute
 *        deviation from their median.
 * @param r The clean values (m).
 * @return The scale (m); 0 for an empty sample.
 */
double gfArcJumpRobustScale(const std::deque<double>& r);

/**
 * @brief The ionospheric slant factor of a thin shell at @ref kGfArcJumpJointShellHeightM.
 * @param el_deg Elevation (deg).
 * @return 1 / sqrt(1 - (R cos(el) / (R + H))^2); 1 at the zenith.
 */
double gfArcJumpSlantFactor(double el_deg);

/**
 * @brief The @p q quantile of @p v with linear interpolation between order statistics (position
 *        q (n - 1)), as in the offline replay the joint form was designed on.
 * @param v The values (taken by value: sorted in place).
 * @param q The probability, in [0, 1].
 * @return The quantile; NaN for an empty sample.
 */
double gfArcJumpQuantile(std::vector<double> v, double q);

/**
 * @brief 1.4826 times the median absolute deviation of @p v about its median (@ref gfArcJumpMedian
 *        for both medians).
 * @param v The values.
 * @return The scale; NaN for an empty sample.
 */
double gfArcJumpMadScale(const std::vector<double>& v);

/// What every whole-cycle slip of one pair of carriers does to the three residuals.
struct GfSlipSteps {
    double f1_hz{0.0};   ///< The first carrier (Hz).
    double f2_hz{0.0};   ///< The second carrier (Hz).
    /// One row a slip (n1, n2) != (0, 0), |n1| and |n2| up to @ref kGfArcJumpJointMaxCycles: its geometry-free,
    /// wide-lane and ionosphere-free step (m), then n1 and n2.
    std::vector<std::array<double, 5>> rows;
};

/**
 * @brief The slip steps of a pair of carriers: L1/L2 and E1/E5a differ in all three (one cycle on both carriers is
 *        -54 mm of geometry-free phase on the first and -65 mm on the second).
 *
 * Built at a pair's first use and kept; the reference holds for the program's life.  Safe to call from any thread.
 *
 * @param f1_hz The first carrier (Hz), above 0.
 * @param f2_hz The second carrier (Hz), above 0 and not @p f1_hz.
 * @return The steps; no rows for carriers outside those bounds, on which no statistic is formed (NaN).
 */
const GfSlipSteps& gfSlipSteps(double f1_hz, double f2_hz);

/**
 * @brief The joint form's statistic (file banner, "The joint form").
 * @param steps   The slip steps of the residuals' own pair of carriers (@ref gfSlipSteps).
 * @param y       The residuals (m): geometry-free, wide lane, ionosphere-free.
 * @param s       Their scales (m); a non-finite or non-positive scale, or a non-finite residual,
 *                leaves the term out.
 * @param best_n1 If not null, receives n1 of the best-fitting pair.
 * @param best_n2 If not null, receives n2 of the best-fitting pair.
 * @return T = sum y^2/s^2 - min over the integer set (n1, n2) != (0, 0) of sum (y - Delta)^2/s^2;
 *         NaN when no term enters, or @p steps has no rows.
 */
double gfArcJumpJointStat(const GfSlipSteps& steps, const double y[3], const double s[3], int* best_n1 = nullptr,
                          int* best_n2 = nullptr);

/**
 * @brief The hybrid form's p-value of the joint statistic (file banner, "The hybrid form").
 * @param steps The slip steps of the residuals' own pair of carriers (@ref gfSlipSteps).
 * @param y  The three residuals (geometry-free, wide lane, ionosphere-free; m); a non-finite value drops its term.
 * @param s  Their scales (m); a non-finite or non-positive scale drops the term.
 * @param nu Their Student-t degrees of freedom (at least 1).
 * @param t_out If not null, receives T (NaN with no term).
 * @return The union-bound p-value over the kGfArcJumpHybridNear nearest integer pairs, in [0, 1]; NaN with no term or
 *         no rows in @p steps.
 */
double gfArcJumpHybridPValue(const GfSlipSteps& steps, const double y[3], const double s[3], const double nu[3],
                             double* t_out = nullptr);

/// The exact law is computed where the union bound is below this (it is an upper bound of the exact p).
inline constexpr double kGfArcJumpExactGate = 0.05;
/// The pairs nearest no slip that bound the exact law's acceptance region (farther pairs never bind under the null).
inline constexpr std::size_t kGfArcJumpExactPairs = 80;
/// Midpoint nodes of the exact law's outer integral (over the arctangent of the first term).
inline constexpr int kGfArcJumpExactNodes = 4096;

/**
 * @brief The exact null law of the joint statistic T (the largest pair statistic) for the geometry-free and wide-lane
 *        terms.  The user's jump test calls it (RealTimeEngineGfJump.cpp); the network's drain keeps the union bound.
 *
 * Under the null the standardized terms z_k = y_k / s_k are independent Student t with nu_k degrees of freedom, and
 * T = max over the integer pairs q of 2 a_q . z - |a_q|^2 with a_q = Delta_q / s.  The event T < T_obs is the convex
 * region {z : 2 a_q . z < T_obs + |a_q|^2 for every q}; the p-value is the null mass outside it, over the
 * @ref kGfArcJumpExactPairs pairs nearest no slip, computed by quadrature: one term, an interval (two Student tails);
 * two terms, the inner interval of z_1 at each node of a midpoint rule over arctan(z_0)
 * (@ref kGfArcJumpExactNodes nodes).  Deterministic.  Where the union bound (@ref gfArcJumpHybridPValue, an upper
 * bound) is at or above @ref kGfArcJumpExactGate, or the ionosphere-free term enters, the union bound is returned.
 *
 * @param steps The slip steps of the residuals' own pair of carriers (@ref gfSlipSteps).
 * @param y  The three residuals (geometry-free, wide lane, ionosphere-free; m); a non-finite value drops its term.
 * @param s  Their scales (m); a non-finite or non-positive scale drops the term.
 * @param nu Their Student-t degrees of freedom (at least 1).
 * @param t_out If not null, receives T (NaN with no term).
 * @return The p-value in [0, 1]; NaN with no term or no rows in @p steps.
 */
double gfArcJumpExactPValue(const GfSlipSteps& steps, const double y[3], const double s[3], const double nu[3],
                            double* t_out = nullptr);

/**
 * @brief Leave-one-out centre and scale of one value against the others of a cross-section.
 * @param x    The values (non-finite ones skipped).
 * @param k    The index of the value tested.
 * @param med  Receives the median of the others.
 * @param s    Receives 1.4826 times their MAD times sqrt(1 + pi / (2n)), n the others' count.
 * @return The count of others; @p med and @p s are NaN below kGfArcJumpHybridMinOthers.
 */
std::size_t gfArcJumpLooCentreScale(const std::vector<double>& x, std::size_t k, double& med, double& s);

/**
 * @brief The least own scale that can stand beside the others' scale, as a share of theirs.
 *
 * The own variance has m degrees of freedom and the others' has nu, those of the Student t fitted on the network's pool of
 * values over their stations' scales.  Of one noise their ratio follows the F law with (m, nu): the share is the square root
 * of its lower quantile at @ref kGfArcJumpHybridAlpha.  For m = 4 it is 0.133 at nu = 3 and 0.151 at a known scale, for
 * m = 20 0.35 and 0.54.
 * @param m  The values of an own scale (at least 1).
 * @param nu The degrees of freedom of the others' scale (at or above StudentT::kStudentTNormalNu: a known scale).
 * @return The share, in (0, 1); 0 (every own scale is believed) for an @p nu that is not a number.
 */
double gfArcJumpLeastOwnShare(int m, double nu);

/**
 * @brief Whether an own scale is believed: it is not when it is under the least share of both comparisons.
 * @param own       The own scale (any unit common to the three).
 * @param station   The scale of the station's other lines of sight.
 * @param network   The network's typical one: the median of @p station over the lines of sight of the epoch.
 * @param least     The least share (@ref gfArcJumpLeastOwnShare).
 * @return False when @p own is under @p least times the smaller of the two.
 */
bool gfArcJumpOwnScaleBelieved(double own, double station, double network, double least);

/**
 * @brief The first half of @ref gfArcJumpStep: continuity, the step, the per-arc evidence and the present test's
 *        verdict, without moving a standing reference.  @ref gfArcJumpSettle completes it.
 * @param arc        The arc's state; updated in place (levels, evidence, and the reference where a step seeds it).
 * @param epoch_idx  Monotonic processed-epoch index of this sample.
 * @param t_s        Time of this sample (continuous GPS seconds).
 * @param sig1       Primary-pair signal 1 the GF was formed on.
 * @param sig2       Primary-pair signal 2.
 * @param gf_m       GF = lambda1 L1 - lambda2 L2 (m).
 * @param p          Knob snapshot.
 * @param mw_m       Melbourne-Wubbena combination (m) of this sample; NaN: none.
 * @return The verdict; @c flagged is the present test's decision.
 */
GfArcJumpVerdict gfArcJumpAdvance(GfArcJumpArc& arc, long long epoch_idx, double t_s,
                                  const std::string& sig1, const std::string& sig2,
                                  double gf_m, const GfArcJumpParams& p,
                                  double mw_m = std::numeric_limits<double>::quiet_NaN());

/**
 * @brief The second half of @ref gfArcJumpStep: a flagged step never becomes the reference or
 *        enters the scale, and a full flag run re-seeds the reference; a clean step does both.
 *        A no-op on a verdict that was not tested.
 * @param arc     The arc's state.
 * @param v       The verdict of @ref gfArcJumpAdvance for this sample; @c flagged and
 *                @c reseeded are set here.
 * @param flagged The decision that stands (the present test's, the joint form's or the hybrid form's).
 * @param p       Knob snapshot.
 */
void gfArcJumpSettle(GfArcJumpArc& arc, GfArcJumpVerdict& v, bool flagged, const GfArcJumpParams& p);

/**
 * @brief Advance one arc by one GF sample and test the step.  Pure: the arc state is
 *        the only thing it changes.
 *
 * @param arc        The arc's state; updated in place.
 * @param epoch_idx  Monotonic processed-epoch index of this sample.
 * @param t_s        Time of this sample (continuous GPS seconds).
 * @param sig1       Primary-pair signal 1 the GF was formed on.
 * @param sig2       Primary-pair signal 2.
 * @param gf_m       GF = lambda1 L1 - lambda2 L2 (m).
 * @param p          Knob snapshot.
 * @param mw_m       Melbourne-Wubbena combination (m) of this sample, for the MW witness; NaN: none.
 * @return The verdict for this sample.
 */
GfArcJumpVerdict gfArcJumpStep(GfArcJumpArc& arc, long long epoch_idx, double t_s,
                               const std::string& sig1, const std::string& sig2,
                               double gf_m, const GfArcJumpParams& p,
                               double mw_m = std::numeric_limits<double>::quiet_NaN());

/// Run-end counters of the trigger (standing invariant 4: armed with @ref tests at 0
/// is dead wiring, not a quiet run).  The flag closure:
///   flags == flags_freed + flags_coincident + flags_cb_kept + flags_no_arc
///            + flags_cold + flags_pivot.
struct GfArcJumpCounters {
    long long samples{0};          ///< Dual-band (station, satellite) rows seen.
    long long tests{0};            ///< Steps tested against a clean reference (the opportunities).
    long long flags{0};            ///< Tests flagged.
    long long flags_freed{0};      ///< Flags that freed at least one band (warm carry).
    long long flags_coincident{0}; ///< Flags that freed nothing and matched a band an earlier drain freed this epoch (cause bit added).
    long long flags_cb_kept{0};    ///< Flags whose matched bands the common-band verdict all refused.
    long long flags_no_arc{0};     ///< Warm flags that matched no live ambiguity of the pair.
    long long flags_cold{0};       ///< Flags with the carry cold: diagnostic only.
    long long flags_pivot{0};      ///< Flags at a gauge-pinned station index below i_lo: never refloated locally.
    long long flags_unwitnessed{0};///< Flags of the armed form the witness rule kept out (no response); not in @ref flags.
    long long flags_witnessed{0};  ///< Flags within the station's ionospheric scale that a second witness kept (in @ref flags).
    long long joint_tests{0};        ///< Joint or hybrid form (as every joint_* count): tests with at least one term.
    long long joint_no_term{0};      ///< Tested lines of sight with no scale for any term (no test, no flag).
    long long joint_tests_if{0};     ///< ...of @ref joint_tests, with the ionosphere-free term.
    long long joint_flags_if{0};     ///< Joint flags with the ionosphere-free term (in @ref flags).
    long long joint_flags_no_if{0};  ///< Joint flags without it (no sample; in @ref flags).
    long long joint_present_flag{0}; ///< Joint tests the present bar would have flagged.
    long long joint_both{0};         ///< ...of those, flagged by the joint form too.
    long long joint_only{0};         ///< Joint flags the present bar would not have raised.
    double    joint_max_t{0.0};      ///< Largest T over the joint tests (0 before any).
    long long hybrid_terms_warm{0};  ///< The hybrid form: terms scaled by the line of sight's own variance.
    long long hybrid_terms_cold{0};  ///< The hybrid form: terms scaled by the station's same-epoch cross-section.
    long long hybrid_terms_none{0};  ///< The hybrid form: terms absent (no value, or neither scale formed).
    long long hybrid_own_refused{0}; ///< Of @ref hybrid_terms_cold, the ionosphere-free terms whose own scale was not believed.
    long long hybrid_fits{0};        ///< The hybrid form: cold-term fits on the network's pool (term-epochs).
    long long hybrid_rejects_no_pair{0}; ///< The hybrid form: steps with p below alpha that no integer pair fits better than no slip (T <= 0): not flagged.
    long long hybrid_fits_cold_nu{0};///< Of @ref hybrid_fits, those with nu fixed (below kCrossSectionNuMin values).
    double    hybrid_nu_sum{0.0};    ///< Sum of the fitted nu over @ref hybrid_fits (their mean at the run end).
    std::string joint_max_t_id;      ///< "<station>|<satellite>@<tow>|el=<deg>" of @ref joint_max_t.
    long long bands_freed{0};      ///< Ambiguities freed.
    long long bands_coincident{0}; ///< Ambiguities already freed this epoch that took the cause bit.
    long long bands_cb_kept{0};    ///< Ambiguities the common-band verdict kept pinned.
    long long scale_tests{0};      ///< Tests on which the scale term was active.
    long long scale_bound{0};      ///< ...of those, where k times the scale exceeded the floor (the scale set the threshold).
    long long restarts{0};         ///< Arc restarts (gap, pair change, span change).
    long long reseeds{0};          ///< References re-seeded after a full flag run.
    double    max_abs_r_m{0.0};    ///< Largest |r| over all tests (m).
    std::string max_abs_r_id;      ///< "<station>|<satellite>@<tow>|el=<deg>" of it.
    double    max_clean_r_m{0.0};  ///< Largest |r| over the unflagged tests (m).
    std::string max_clean_r_id;    ///< Its identity, as above.
};

/**
 * @brief The PASS-A drain: test every present station's dual-band arcs this epoch and
 *        answer each flag (file banner, "The response").
 *
 * Sited after the IF-TD driver and before the wind-up, gap re-entry and injected-free
 * drains, so a GF-freed pair enters this epoch's free-epoch latch before anything reads
 * it.  A no-op unless the knob is armed and the raw observables were computed this epoch.
 * One event row per flag (network_events.csv, tier @c T1_gf_jump, event @c gf_jump); its statistic and threshold are
 * |r| and the bar applied, under the joint form T and its bar, under the hybrid form the p-value and alpha.  A flag
 * the witness rule keeps out has its own row (event @c gf_jump_unwitnessed).
 *
 * @param qc                 The slip-QC channel: knobs, raw rows, per-arc state, counters;
 *                           every flagged line of sight is also recorded in
 *                           @c qc.epoch.gf_jump_flagged (whatever the flag's action).
 * @param stations           The network's stations (parameter set and name read; marks written).
 * @param present            Per-station PASS-A presence.
 * @param i_lo               First locally refloatable station index (1 on the legacy pivot datum).
 * @param n_sta_total        Station count.
 * @param carry_invariant    The invariant DD carry vehicle is on: feed its funnel.
 * @param carry_warm         The leveling carry is warm: a flag acts (otherwise diagnostic).
 * @param carry_slipped_ambs The invariant-carry funnel (inserted into under @p carry_invariant).
 * @param se                 This epoch (time).
 * @param traces             The trace bundle (event rows).
 * @param log                The main_log logger.
 * @param relevel            The free-epoch latch; null when relevel_free_epoch is off.
 * @param relevel_pend       Bridge pends to void on a fresh free; may be null.
 * @param common_band        This epoch's common-band verdicts; null when the scope is off.
 * @param parallel_on        The stations decide in parallel (gfDecideStations); the output is the same bytes at any
 *                           thread count.
 * @param n_threads          OpenMP thread count of the decisions.
 */
void networkSlipDrainGfArcJump(SlipQcChannel& qc,
                               std::vector<NetStation>& stations,
                               const std::vector<bool>& present,
                               int i_lo, int n_sta_total,
                               bool carry_invariant, bool carry_warm,
                               std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                               const SyncedEpoch& se, NetworkRunTraces& traces,
                               const std::shared_ptr<spdlog::logger>& log,
                               RelevelEpochState* relevel,
                               std::map<std::tuple<int, std::string, std::string>,
                                        RelevelPend>* relevel_pend,
                               const CommonBandEpoch* common_band,
                               bool parallel_on = false, int n_threads = 1);

/**
 * @brief Run-end report: the arc-scoped GF jump trigger.
 *
 * The counters with the flag closure, the largest |r| tested and the largest unflagged one with their identities, the
 * stations with the most flags, and, where armed, a line for the witness rule and one for the joint or hybrid form.
 *
 * Gate: @c network.cycle_slip.gf_arc_jump (returns 0 at once when off).
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkGfArcJumpRunEnd(const NetworkRunEndView& v);

} // namespace GnssProcessor
