#pragma once
/**
 * @file PhaseBiasDrift.hpp
 * @brief The in-run estimate of each GPS satellite's band-5 phase-bias drift (@c network.sat_phase_bias_drift.*).
 *
 * The satellite phase bias carries one stiff random walk by default (@c filter.process_noise.sat_phase_bias_q,
 * 1e-12 m^2/s).  The Block IIF L5 phase moves against L1/L2 along the orbit (up to 47 mm in 90 minutes on 2026 day
 * 146, card GL5C step 0), so a held L5 integer on such a satellite puts the motion into the pair's post-fit phase.
 * This estimator frees the band-5 phase-bias column of a satellite only while the satellite's own data show the
 * motion, with a rate that follows the measured change; a satellite that shows none (GPS III, the simulator) keeps
 * the stiff rate, so its run is unchanged by construction.
 *
 * ## The statistic
 *
 * Per (station, satellite) arc with phases on bands 1, 2 and 5, the combination free of geometry and first-order
 * ionosphere, in L5-equivalent metres (an error e on the L5 phase alone reads as e):
 *     D = (a1 P1 + a2 P2 + a5 P5) / a5,
 *     a1 = f1^2/(f1^2 - f2^2) - f1^2/(f1^2 - f5^2),  a2 = -(f1^2/(f1^2 - f2^2) - 1),  a5 = f1^2/(f1^2 - f5^2) - 1
 * (0.2851, -1.5457, 1.2606).  Its 30 s step y is screened against the satellite's median step over its stations at
 * the epoch: |y - median| over its scale (the stated step sigma, or 1.4826 MAD of the epoch's deviations when
 * larger) beyond the two-sided normal quantile at @ref GnssProcessor::kPbDriftStepAlpha "kPbDriftStepAlpha" ends the
 * arc (a slip or a spike: never summed).  A loss of lock on any of the three phases, a missed epoch, a signal change
 * or an epoch with fewer than kPbDriftMinLinks steps of the satellite ends it too.  An arc continuous over the whole
 * window gives its change, the sum of its steps inside the window (D(now) - D(now - W): the station noise telescopes).
 *
 * Per satellite, with n >= @ref GnssProcessor::kPbDriftMinLinks "kPbDriftMinLinks" such arcs: C the mean change over
 * them.  Null: white phase noise at the stated sigma, sigma_D = phase_std_m sqrt(a1^2 + a2^2 + a5^2) / a5 per epoch,
 * so the change of one arc has sigma sqrt(2) sigma_D and C has se0 = sqrt(2) sigma_D / sqrt(n); z = C / se0 against
 * N(0,1).  The scatter over stations is the null's check: when its standard error s / sqrt(n) exceeds se0, C / (s /
 * sqrt(n)) is read against Student's t with n - 1 degrees of freedom instead.  The satellite rejects at the two-sided
 * level @c network.sat_phase_bias_drift.level.
 *
 * ## The rate and the state
 *
 * A rejecting satellite enters the drifting state (an event with its identity, counted).  While drifting, its band-5
 * phase-bias column takes q = max(q_stiff, (|C| + se)^2 / W), the measured change at its one-sigma upper bound over
 * the window, re-read every epoch the window forms (networkPhaseBiasQ, network/carry/PhaseBiasQClass.hpp: the shared
 * carry's time update and the coupling rows).  It leaves the state (an event, counted) once no epoch of the last W
 * rejected.  Standing invariant 7: a satellite entering the state has its held band-5 cascade integers released for
 * re-decision in the same epoch (network.ring_fix cascade release cause "drift", RingFixHold.cpp), never carried
 * blind across the change of model.
 *
 * ## State
 *
 * Per line of sight @c net::LosState::pb_drift_arc, per satellite @c net::SatelliteState::pb_drift (both ColdStart,
 * not snapshotted: a resumed run starts every arc and every satellite stiff), run counters
 * @ref GnssProcessor::PhaseBiasDriftCounters "PhaseBiasDriftCounters".  One serial seam before the ring fix's hold
 * stage, in station order (deterministic).  Off (the default) the seam returns at once and nothing is formed:
 * byte-identical.
 */

#include <cstddef>
#include <deque>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;

/// Two-sided level of the step screen: the false-trip rate stated for the slip tests (card GFI, stage 2: 1 per 1,000
/// link-epochs), as the three-carrier slip test uses (network/slip/ThreeCarrier.hpp).
inline constexpr double kPbDriftStepAlpha = 1e-3;
/// Arcs a satellite needs for a window statistic and a screen median: the smallest set whose median tolerates one
/// slipped arc (the three-carrier test's kThreeCarrierMinOthers).
inline constexpr std::size_t kPbDriftMinLinks = 3;

/// One line of sight's arc of the combination (net::LosState::pb_drift_arc).
struct PbDriftArc {
    long long   last_epoch{-1};    ///< Processed-epoch index of the last D (-1 before the first).
    std::string sig1, sig2, sig5;  ///< The three phase signals D is formed on; a change restarts the arc.
    double      d_m{0.0};          ///< The last D (L5-equivalent m).
    double      start_s{0.0};      ///< Time of the arc's first D (continuous GPS seconds).
    /// The accepted steps inside the window, oldest first: (time of the step's later epoch, step in m).
    std::deque<std::pair<double, double>> steps;
};

/// One satellite's drift state (net::SatelliteState::pb_drift).
struct PbDriftSat {
    bool      drifting{false};      ///< In the drifting state.
    double    q_m2ps{0.0};          ///< The band-5 phase-bias rate while drifting (m^2/s, L5 phase).
    double    last_reject_s{-1.0};  ///< The last epoch whose test rejected (continuous GPS s; -1: never).
    double    entered_s{-1.0};      ///< The epoch of the last entry (continuous GPS s; -1: never).
    int       n{0};                 ///< Arcs of the last window statistic.
    double    change_m{0.0};        ///< ...its mean change (L5-equivalent m).
    double    se_m{0.0};            ///< ...its standard error (m).
    double    p{1.0};               ///< ...its two-sided p-value.
    int       entries{0};           ///< Entries into the state over the run (the run-end report).
    long long epochs_drifting{0};   ///< Epochs in the state over the run.
    double    q_max_m2ps{0.0};      ///< The largest rate it took (m^2/s).
};

/// The run's switch snapshot (from NetworkKnobs).
struct PbDriftParams {
    bool   enable{false};       ///< network.sat_phase_bias_drift.enable.
    double window_s{1800.0};    ///< network.sat_phase_bias_drift.window_s.
    double level{1e-6};         ///< network.sat_phase_bias_drift.level.
    double phase_std_m{0.002};  ///< filter.measurement_noise.phase_std_m (the null's stated sigma).
    double q_stiff{1e-12};      ///< filter.process_noise.sat_phase_bias_q (the rate outside the drifting state).
};

/// One satellite's window statistic.
struct PbDriftWindowStat {
    bool   formed{false};   ///< At least kPbDriftMinLinks arcs.
    int    n{0};            ///< Arcs.
    double change_m{std::numeric_limits<double>::quiet_NaN()};   ///< Mean change (m).
    double se_m{std::numeric_limits<double>::quiet_NaN()};       ///< The standard error the test used (m).
    double scatter_m{std::numeric_limits<double>::quiet_NaN()};  ///< Standard deviation over the arcs (m).
    bool   measured{false}; ///< The scatter's standard error replaced the stated one (Student's t).
    double p{1.0};          ///< Two-sided p-value.
};

/// Run counters (a base of NetworkServiceCounters): nothing in the solve reads them.
struct PhaseBiasDriftCounters {
    long long pbd_entries{0};          ///< Satellites entering the drifting state.
    long long pbd_leaves{0};           ///< ...leaving it.
    long long pbd_sat_epochs_drift{0}; ///< Satellite-epochs in the state.
    long long pbd_sat_epochs_tested{0};///< Satellite-epochs with a window statistic.
    long long pbd_rejects{0};          ///< ...of which rejected.
    long long pbd_steps{0};            ///< Arc steps screened.
    long long pbd_steps_cut{0};        ///< ...of which cut (the arc restarts): beyond the screen, or too few steps.
    long long pbd_arcs_reset{0};       ///< Arcs restarted for a loss of lock, a gap or a signal change.
    long long pbd_revalidated{0};      ///< Held band-5 cascade links released at an entry (cause "drift").
};

/**
 * @brief The combination free of geometry and first-order ionosphere, in L5-equivalent metres.
 * @param p1_m Band-1 phase (m).
 * @param p2_m Band-2 phase (m).
 * @param p5_m Band-5 phase (m).
 * @return (a1 P1 + a2 P2 + a5 P5) / a5 for GPS L1, L2, L5.
 */
double pbDriftCombination(double p1_m, double p2_m, double p5_m);

/// @return The combination's coefficient norm over a5, sqrt(a1^2 + a2^2 + a5^2) / a5 (its noise per unit phase noise).
double pbDriftNoiseFactor();

/**
 * @brief The step screen of one satellite at one epoch: which arcs' steps are accepted.
 * @param dev_m       Each arc's step minus the satellite's median step (m).
 * @param scale_m     The screen's scale (m), > 0.
 * @return Per arc, true when |dev| / scale is within the two-sided normal quantile at kPbDriftStepAlpha.
 */
std::vector<bool> pbDriftScreen(const std::vector<double>& dev_m, double scale_m);

/**
 * @brief One satellite's window statistic.
 * @param changes_m    The changes over the window of the satellite's continuous arcs (m).
 * @param sigma_null_m The stated sigma of one arc's change, sqrt(2) phase_std_m pbDriftNoiseFactor() (m).
 * @return The statistic; formed false below kPbDriftMinLinks arcs.
 */
PbDriftWindowStat pbDriftWindowStat(const std::vector<double>& changes_m, double sigma_null_m);

/**
 * @brief The band-5 phase-bias rate from a window statistic.
 * @param s        The statistic (formed).
 * @param window_s The window (s).
 * @param q_stiff  The stiff rate (m^2/s).
 * @return max(q_stiff, (|change| + se)^2 / window).
 */
double pbDriftRate(const PbDriftWindowStat& s, double window_s, double q_stiff);

/**
 * @brief One satellite's state step at one epoch (pure; the seam's per-satellite rule).
 * @param[in,out] st    The satellite's state.
 * @param s             This epoch's statistic (formed or not).
 * @param P             The switches.
 * @param now_s         This epoch (continuous GPS s).
 * @return +1 when the satellite entered the state this epoch, -1 when it left, 0 otherwise.
 */
int pbDriftStep(PbDriftSat& st, const PbDriftWindowStat& s, const PbDriftParams& P, double now_s);

/**
 * @brief The per-epoch seam: forms each three-band arc's combination, screens its step, tests each GPS satellite's
 *        window and steps its state (events PBDRIFT enter / leave).  Serial, in station order.  Its arming gate is
 *        its first statement: off, it returns at once.
 * @param run The run (the entity tables, counters and traces are written).
 * @param ep  The epoch (PASS A's modelled observations, the clock, the time).
 */
void networkPhaseBiasDriftEpoch(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Whether satellite @p sat entered the drifting state at epoch @p now_s (the ring fix's re-validation reads it).
 * @param run   The run (the satellite table).
 * @param sat   The satellite ("G08").
 * @param now_s This epoch (continuous GPS s).
 * @return True when armed and the satellite's last entry is this epoch.
 */
bool networkPhaseBiasDriftEnteredNow(const NetworkRun& run, const std::string& sat, double now_s);

/**
 * @brief The run-end report: the switches, the counters and each satellite that entered the state.
 * @param v The run-end view.
 * @return 0.
 */
int networkPhaseBiasDriftRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
