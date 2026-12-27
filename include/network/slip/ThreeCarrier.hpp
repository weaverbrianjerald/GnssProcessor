#pragma once
/**
 * @file ThreeCarrier.hpp
 * @brief The three-carrier slip test: the epoch step of the GPS phase combination free of geometry and of
 *        the first-order ionosphere, D = IF(L1,L2) - IF(L1,L5), per (station, satellite) arc with code and phase on
 *        bands 1, 2 and 5, drained in PASS A after the geometry-free jump trigger.
 *
 * ## The combination
 *
 * With the phases in metres, D = a1 P1 + a2 P2 + a5 P5,
 *     a1 = f1^2 / (f1^2 - f2^2) - f1^2 / (f1^2 - f5^2),  a2 = -f2^2 / (f1^2 - f2^2),  a5 = f5^2 / (f1^2 - f5^2)
 * (0.2851, -1.5457, 1.2606 for GPS).  a1 + a2 + a5 = 0 removes the geometry, the clocks and the troposphere; the
 * first-order ionosphere cancels by construction.  What remains on an arc is a constant (ambiguities, phase biases),
 * the satellite's and the receiver's L5 phase bias variation, multipath and noise.  A slip (n1, n2, n5) moves D by
 * a1 lambda1 n1 + a2 lambda2 n2 + a5 lambda5 n5: 54 mm for (1,0,0), -378 mm for (0,1,0), 321 mm for (0,0,1), and
 * -2.0 mm for (1,1,1): an equal slip on the three carriers is invisible to D (the response below covers it).
 *
 * ## The test
 *
 * Per tested arc, y = D(t) - D(t-1) on adjacent processed epochs, and v = y - med, med the station's leave-one-out
 * median of the other tested arcs' steps at this epoch (at least @ref GnssProcessor::kThreeCarrierMinOthers
 * "kThreeCarrierMinOthers" others; fewer: the step is not tested).  The centre takes out the receiver's common term
 * (its L5 phase bias variation).  Each step is scaled in one of two ways, the jump trigger's hybrid form
 * (GfArcJump.hpp, "The hybrid form"):
 *   - warm (the arc holds m unflagged values): its own variance, the mean square of its last m values of v, so
 *     v / s is Student t with m degrees of freedom;
 *   - cold (fewer than m values): the station's cross-section, (y - med) / s_cs with s_cs = 1.4826 MAD of the others
 *     times sqrt(1 + pi / (2n)), Student t with nu and scale factor k fitted to the network's pool of these values at
 *     the epoch (network/qc/CrossSectionTest, the 95 % point over the median).  The raw cross-section, not a
 *     standardized one: on the arcs' first steps (rising satellites at low elevation) it catches more than the forms
 *     standardized by elevation or by signal strength.
 * A flag is p < @ref GnssProcessor::kThreeCarrierAlpha "kThreeCarrierAlpha".  A flagged value never enters the own
 * history.  m is the key's value; derived on 2026 day 144: m = 4 is the smallest m that detects (1,0,0)
 * at power 0.8 with the one-epoch spike rate's interval reaching alpha.
 *
 * A satellite-wide move of D (the Block IIF L5 bias, largest in the Earth's shadow hour) is common to every station
 * of the satellite and is not removed by the station centre.  It stays under the test: its largest 30 s change was
 * 7 mm against a smallest detectable step of 45 mm, it enters the arc's own variance over the last m values, and
 * the flag rate on the eclipsing IIF links in the shadow window was 2.06 per 1,000 against 1.72 outside
 * (measured 2026-12-02).
 *
 * ## The response: identification, then a spike is not a step
 *
 * D says that the arc moved, not which carrier.  The rule is a lookup of which detectors fired on the arc this
 * epoch.  MW carries code; D and IF-TD are phase only:
 *
 *   - **Code outlier** (common-band scope, network/slip/CommonBandScope.hpp): D tested the arc's step this epoch, an MW
 *     pair flagged and no phase-only test confirms (no D flag, no IF-TD flag, no loss of lock).  No phase band is
 *     implicated, so no drain refloats the arc; the code signal common to the flagged pairs is named (MW(1,2) and
 *     MW(1,5): C1; MW(1,2) and MW(2,5): C2; MW(1,5) and MW(2,5): C5; one pair or all three: undecided).  The verdict
 *     means no phase refloat and nothing else: the code row keeps its weight and the existing code screens deal with
 *     a real outlier (leaving the code rows out failed at ignition, where the ambiguities carry no information yet:
 *     17 station blocks rejected at the second epoch of the simulator run).
 *   - **L1/L2 detector free of the ionosphere** (loss of lock, or IF-TD on any pair with an L1 or L2 signal: such a
 *     signal freed this epoch with that cause).  The geometry-free trigger is not one: its flag with D quiet is
 *     what an ionospheric change looks like ((1,1,1), the lattice point nearest the ionosphere's direction, is the
 *     one D cannot see), and after it the L5 follow-up refloated L5 at every one of the armed trigger's flags (440 in
 *     two field hours on the first run, the held L1/L2 share down 4.4 points).  A GF flag with a D flag is a D flag:
 *     held and decided like D alone.
 *       with a D flag (or a held step, or an unresolved hold): refloat L1, L2 and L5 now   pattern "D+L12";
 *       without: refloat L5 now (an equal slip on the three carriers is invisible to D)   pattern "L12".
 *   - **Loss of lock on the band-5 signal** with no L1/L2 phase detector: an L5 detector fired, so L5 alone is
 *     refloated now (pattern "D", edge lli5).  With an L1/L2 phase detector the row above applies (L5 is refloated
 *     with the pair).
 *   - **D alone**: HOLD.  At the flagged epoch t the arc's L5 phase row folds with a sigma of at least the L5 phase
 *     step D implies (|v| / a5), so it is effectively out of the update; the ambiguity is kept.  At t + 1 the
 *     two-epoch change D(t+1) - D(t-1), centred by the station's centres of the two steps and scaled with the law of
 *     the flagged step (white noise in D: the same variance), decides at alpha:
 *       level back (not significant): a SPIKE; nothing is refloated, the hold ends;
 *       level moved (significant): a STEP; L5 is refloated                       pattern "D";
 *       no step at t + 1 (gap, loss of lock, signal change, too few others): UNRESOLVED; L5 is refloated.
 *     The return step of a spike is not tested (it is the spike's other half) and neither half enters the own
 *     history.  Latency: a step is refloated one epoch late (30 s), with its L5 row deweighted at the flagged epoch.
 *
 * Reset, not repair: a freed signal is re-floated, never corrected by an integer.  On the replay (2026 days 144 and
 * 146) the identification releases a clean L1/L2 pair for an L5-only slip in 0.04 to 0.22 % of cases (the L1/L2
 * detectors' false fires) and leaves a slipped carrier in for (1,1,0), (1,1,1) and the (4,5) family in 0.4 to 2 % of
 * cases on a quiet day and 5 to 14 % in the day-146 burst: a (1,1,0) slip differs from (0,0,-1) by the (1,1,1) that
 * D cannot see, so only the L1/L2 detectors can tell them apart.  About 0.95 of the 1.75 D flags per 1,000
 * link-epochs are one-epoch spikes, which the hold keeps from releasing a held link.
 *
 * A freed signal follows the jump trigger's refloat (pending-reseed mark, the free-epoch latch with the cause bit
 * @c kCauseGfJump, the invariant-carry funnel under carry_invariant, the void of the (station, satellite)'s bridge
 * pends); a signal an earlier drain already freed takes only the cause bit; the common-band verdict can keep a band;
 * a cold carry or a gauge-pinned station makes the response diagnostic.  Every edge is an event row
 * (@c T1_three_carrier: hold, spike, step, unresolved and the immediate patterns; @c T0_band_scope with action
 * code_outlier) with the station, satellite, pattern, the signals freed, the step, the scale and the p-value, and is
 * counted (standing invariant 7).
 *
 * ## Scope
 *
 * GPS arcs whose primary pair is on bands 1 and 2 and which carry a band-5 phase with its code in the raw row's
 * per-signal list (@c RawSlipObs::sigs: the first band-5 signal of the raw observables' own lowest-band-first order).
 * Every other arc is left to today's detectors.  The per-signal list is filled while
 * @c network.cycle_slip.gap_reentry_per_signal or this test is armed.
 *
 * ## State and threading
 *
 * Knob snapshot @c SlipQcParams::three_carrier, per-arc state @c RawSlipHistory::tc_arcs, this epoch's per-link
 * results @c RawSlipEpoch::three_carrier, the hold sigmas @c NetStation::tc_hold_phase_sigma_m (read by the split's
 * row weights), run counters @c SlipQcCounters::three_carrier.  Two serial stages in station order (deterministic):
 * the test (@ref GnssProcessor::networkSlipTestThreeCarrier "networkSlipTestThreeCarrier", before the common-band
 * verdict) and the response (@ref GnssProcessor::networkSlipDrainThreeCarrier "networkSlipDrainThreeCarrier", after
 * the GF jump trigger).  Not snapshotted (the snapshot's station memory section leaves
 * @c tc_arcs out): a resumed run starts every arc cold.  Off (m = 0, the default) the drain returns at once and
 * nothing is formed: byte-identical.
 */

#include <array>
#include <cstddef>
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

/// Significance level per tested step: the false-trip rate stated for the slip tests
/// (1 per 1,000 link-epochs).
inline constexpr double kThreeCarrierAlpha = 1e-3;
/// Other tested arcs of the station a centre and a cold scale need: the smallest set whose MAD still tolerates one
/// other slipped arc (as in the jump trigger's hybrid form).
inline constexpr std::size_t kThreeCarrierMinOthers = 3;
/// Two-sided tail probability of the cold fit's quantile point (the 95 % point over the median; the shared routine's
/// fit point, network/qc/CrossSectionTest).
inline constexpr double kThreeCarrierFitP2 = 0.05;

/// Knob snapshot (network.cycle_slip.three_carrier_m), taken once per run.
struct ThreeCarrierParams {
    /// Values of an arc's own variance; 0 (the default) turns the test off, byte-identical.
    int m{0};
    /// The test is armed.
    bool armed() const { return m > 0; }
};

/// Cross-epoch state of one (station, satellite) three-carrier arc.
struct ThreeCarrierArc {
    long long   last_epoch{-1};   ///< Processed-epoch index of the last D sample; -1 before the first.
    std::string sig1, sig2, sig5; ///< The three phase signals D was formed on; a change restarts the arc.
    double      d_m{0.0};         ///< The last D (m).
    /// The last @ref ThreeCarrierParams::m unflagged values of v^2 (m^2), oldest first.
    std::deque<double> own;
    /// A hold is open: D flagged the step at @ref held_epoch and the decision waits for the next epoch.
    bool      held{false};
    long long held_epoch{-1};      ///< The flagged epoch.
    double    held_d_before{0.0};  ///< D(t-1) (m), the level before the flagged step.
    double    held_centre{0.0};    ///< The station's centre of the flagged step (m).
    double    held_scale{0.0};     ///< The scale the flagged step was tested in (m).
    double    held_nu{0.0};        ///< ...and its degrees of freedom.
    /// The step at this epoch is a spike's return: not tested, not in the own history.
    bool      skip_next{false};
};

/// What the test stage found for one three-band arc this epoch (read by the common-band verdict and the response).
struct ThreeCarrierLinkEpoch {
    std::string sig[3];           ///< The band-1, band-2 and band-5 signals.
    bool   tested{false};         ///< The step was tested this epoch.
    bool   d_flag{false};         ///< ...and flagged (a hold opens unless an L1/L2 phase detector fired).
    bool   step_resolved{false};  ///< A hold from the previous epoch resolved as a step.
    bool   spike_resolved{false}; ///< ...as a spike.
    bool   unresolved{false};     ///< ...without a step to decide on.
    bool   lli5{false};           ///< The receiver set loss of lock on the band-5 signal this epoch (an L5 detector).
    bool   lli12{false};          ///< ...on the band-1 or band-2 signal (read by the user's rule).
    bool   warm{false};           ///< The test used the arc's own variance.
    double y{std::numeric_limits<double>::quiet_NaN()};      ///< The step (m).
    double v{std::numeric_limits<double>::quiet_NaN()};      ///< The centred step (m).
    double scale{std::numeric_limits<double>::quiet_NaN()};  ///< The scale (m).
    double p{std::numeric_limits<double>::quiet_NaN()};      ///< The p-value of the step (or of the two-epoch change).
    double el{0.0};               ///< Elevation (deg).
};

/// The response classes of the identification table (file banner, "The response").
enum class ThreeCarrierPattern : int {
    DAndL12 = 0,   ///< D flagged, or a hold ended as a step or unresolved, and an L1/L2 detector fired: L1, L2 and L5.
    L12Only = 1,   ///< An L1/L2 detector fired, D did not: L5 (the equal-slip family).
    DOnly   = 2,   ///< No L1/L2 detector: a hold ended as a step or unresolved, or band 5 lost lock: L5 only.
    kCount  = 3
};

/// The pattern's name in event rows and the run-end line.
const char* threeCarrierPatternName(ThreeCarrierPattern p);

/**
 * @brief The identification rule (file banner, "The response"): which bands to refloat for a detector pattern.
 * @param l12_fired An L1/L2 detector fired on the arc this epoch.
 * @param d_flag    The three-carrier test flagged the arc's step.
 * @param[out] pattern The pattern, when any band is refloated.
 * @return The bands to refloat, in the order L1, L2, L5 (each true to refloat); all false for no response.
 */
std::array<bool, 3> threeCarrierRefloatBands(bool l12_fired, bool d_flag, ThreeCarrierPattern* pattern);

/**
 * @brief D = IF(L1,L2) - IF(L1,L5) of three phases in metres.
 * @param p1_m Band-1 phase (m).
 * @param p2_m Band-2 phase (m).
 * @param p5_m Band-5 phase (m).
 * @param f1   Band-1 frequency (Hz).
 * @param f2   Band-2 frequency (Hz).
 * @param f5   Band-5 frequency (Hz).
 * @return D (m).
 */
double threeCarrierCombination(double p1_m, double p2_m, double p5_m, double f1, double f2, double f5);

/// Run counters (networkThreeCarrierRunEnd).
struct ThreeCarrierCounters {
    long long arcs_seen{0};        ///< Rows with a band-1/band-2 primary pair and a band-5 phase (opportunities).
    long long steps{0};            ///< Steps formed on adjacent epochs with the same signals.
    long long restarts{0};         ///< Arcs restarted (gap, signal change, loss of lock).
    long long untested{0};         ///< Steps with fewer than kThreeCarrierMinOthers others at the station, or no scale.
    long long tests{0};            ///< Steps tested.
    long long tests_warm{0};       ///< ...in the arc's own variance.
    long long tests_cold{0};       ///< ...in the station's cross-section.
    long long flags{0};            ///< D flags.
    long long fits{0};             ///< Epochs whose network pool fitted the cold Student t.
    long long fits_cold_nu{0};     ///< ...with nu fixed (a small pool).
    double    nu_sum{0.0};         ///< Sum of the fitted nu (mean = nu_sum / fits).
    std::array<long long, static_cast<std::size_t>(ThreeCarrierPattern::kCount)> responses{};  ///< By pattern.
    long long bands_freed{0};      ///< Ambiguities freed by this drain.
    long long bands_coincident{0}; ///< ...already freed this epoch by an earlier drain (cause bit added).
    long long bands_cb_kept{0};    ///< ...kept pinned by the common-band verdict.
    long long responses_no_arc{0}; ///< Responses with no live ambiguity of the bands.
    long long responses_cold{0};   ///< Responses while the carry was cold (diagnostic).
    long long responses_pivot{0};  ///< Responses at a gauge-pinned station index (diagnostic).
    long long holds{0};            ///< Holds opened (a D flag with no L1/L2 phase detector).
    long long spikes{0};           ///< Holds resolved as spikes (nothing refloated).
    long long steps_held{0};       ///< Holds resolved as steps (L5 refloated one epoch late).
    long long unresolved{0};       ///< Holds without a step to decide on (L5 refloated).
    long long holds_overtaken{0};  ///< Holds closed by an immediate D+L12 response.
    long long lli5_refloats{0};    ///< L5 refloated for loss of lock on the band-5 signal alone (no L1/L2 phase detector).
    long long code_outliers{0};    ///< Common-band verdicts that named a code outlier (acting under common_band_scope).
    std::map<std::string, long long> code_outlier_by_signal;  ///< ...by the named code signal ("C1C", "undecided").
    double      max_abs_z{0.0};    ///< The largest |standardized step| tested.
    std::string max_abs_z_id;      ///< Its identity ("STATION|SAT@<processed-epoch index>|el=").
};

/**
 * @brief The code signal a code-outlier verdict names (file banner): the signal common to every flagged MW pair when
 *        exactly two pairs flagged, "undecided" otherwise.
 * @param flagged_pairs The flagged MW pairs (phase signal names, e.g. {"L1C", "L5Q"}).
 * @return The code signal ("C1C") or "undecided".
 */
std::string threeCarrierCodeOutlierSignal(const std::set<std::pair<std::string, std::string>>& flagged_pairs);

/**
 * @brief PASS A test stage of the three-carrier test (file banner): every three-band arc's D, its step and its test,
 *        the resolution of the holds opened at the previous epoch, the per-link results in @c qc.epoch.three_carrier
 *        and the hold sigmas.  Runs before the common-band verdict.  No-op unless @c qc.params.three_carrier is armed
 *        and the raw observables were computed.
 * @param qc          The slip-QC channel (raw rows, per-arc state, counters, this epoch's results).
 * @param stations    Network stations (their hold-sigma maps are rebuilt).
 * @param present     Per-station presence this epoch.
 * @param n_sta_total Stations in the run.
 */
void networkSlipTestThreeCarrier(SlipQcChannel& qc, std::vector<NetStation>& stations, const std::vector<bool>& present,
                                 int n_sta_total);

/**
 * @brief PASS A response stage of the three-carrier test (file banner): the identification response of every link
 *        the test stage reported.  No-op unless @c qc.params.three_carrier is armed.
 * @param qc                 The slip-QC channel (this epoch's results, per-arc state, counters).  The jump trigger's
 *                           flagged set is not read: its flag is no L1/L2 detector here.
 * @param stations           Network stations (ambiguities of the freed bands are marked pending-reseed).
 * @param present            Per-station presence this epoch.
 * @param i_lo               First station index whose ambiguities may be refloated (lower ones are gauge-pinned).
 * @param n_sta_total        Stations in the run.
 * @param carry_invariant    The invariant DD carry is armed (its funnel takes the freed keys).
 * @param carry_warm         The carry is warm (a cold carry makes every response diagnostic).
 * @param carry_slipped_ambs The invariant carry's funnel.
 * @param se                 The synced epoch (time).
 * @param traces             Trace sinks (event rows).
 * @param log                Logger.
 * @param relevel            This epoch's free-epoch latch (read for the L1/L2 detectors, written for the frees).
 * @param relevel_pend       Outstanding bridge pends (voided for a freshly freed (station, satellite)).
 * @param common_band        Common-band verdict (null: every band may be freed).
 */
void networkSlipDrainThreeCarrier(SlipQcChannel& qc,
                                  std::vector<NetStation>& stations,
                                  const std::vector<bool>& present,
                                  int i_lo, int n_sta_total,
                                  bool carry_invariant, bool carry_warm,
                                  std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                                  const SyncedEpoch& se, NetworkRunTraces& traces,
                                  const std::shared_ptr<spdlog::logger>& log,
                                  RelevelEpochState* relevel,
                                  std::map<std::tuple<int, std::string, std::string>, RelevelPend>* relevel_pend,
                                  const CommonBandEpoch* common_band);

/**
 * @brief Run-end report of the three-carrier test (one row of kNetworkRunEndReports).
 * @param v The run-end view.
 * @return 0.
 */
int networkThreeCarrierRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
