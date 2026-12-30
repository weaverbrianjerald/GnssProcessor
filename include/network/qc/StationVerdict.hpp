#pragma once
/**
 * @file StationVerdict.hpp
 * @brief The station verdict: a whole station named faulty is barred from the chain's datum roles and,
 *        when the fault is confirmed, taken out of the network (@c network.station_verdict).
 *
 * A station whose data go wrong as a whole (its antenna moved, its clock or code stepped, its noise
 * grew) reaches the products through every satellite it serves.  Two armed instruments name it, each
 * at its own cadence, and the verdict joins them:
 *
 * - **RAIM's attribution** (@c network.raim_attribution) decomposes the epoch's post-fit phase
 *   residuals into station, satellite and arc effects; a station effect with a robust prominence over
 *   @ref StationVerdictRule::kSuspectProminence makes the station **SUSPECT**; with @c network.station_misfit_test only if
 *   its phase residuals are larger than their own stated noise allows (stationMisfitStands, network/qc/Raim.hpp).  A
 *   prominence is a ratio over the spread of all stations' effects, which goes to nothing where nearly every row fits by
 *   itself: when half a network came back from a gap, healthy stations stood over the bar with residuals well under their
 *   stated noise.  From the next epoch a
 *   suspect station is neither the datum receiver of a component nor the host of a satellite in the chain's
 *   election while another station can be; its observations stay in: the confirmation reads its own residuals.
 * - **The congruence screen** (@c network.congruence_screen) tests, at each swept epoch, whether the
 *   station's residuals are a position offset; a suspect station with @f$t@f$ over
 *   @ref StationVerdictRule::kOutT goes **OUT**: from the next epoch its observations are withheld at
 *   the network's input (networkStationVerdictWithhold), as if the station had stopped.
 *
 * A suspect station that RAIM does not name again for @ref StationVerdictRule::kClearQuietS is
 * cleared; a suspect episode longer than @ref StationVerdictRule::kChronicS is reported once.  Nothing
 * is read before the congruence screen is calibrated for the station nor in the station's first
 * @ref StationVerdictRule::kStationGuardS of sweeps: a cold network's ignition names stations at its
 * first epochs.  The numbers were read on 44 field networks (0 names) and 25 simulator networks of
 * station faults (a move of 5 cm and more named in 1 to 6 minutes).
 *
 * **The return** is behind its own key (@c network.station_verdict_return, network/qc/StationReturn.hpp):
 * a station out is proven as a still user of the network's products and returns cold, at its held
 * coordinate or at the position it settled at; a third out edge keeps it out to the end (@c sta_unstable; this
 * and every "to the end" below: until a retry with @c network.station_verdict_retry, network/qc/StationWayBack.hpp).
 * Without the return's key a station out stays out to the end of the run, and the run-end report says so.  Its cost,
 * measured on the field and the simulator: a station lost for the rest of the run, under 0.5 cm at every user.
 *
 * **Rule K**, the rule of the integer level, is behind its own key (@c network.station_verdict_fraction,
 * which needs the return): in windows of @ref StationVerdictRule::kFractionWindowS from the verdict's first
 * epoch, a station's share of the ring fix's rows refused for fraction (every system), less the median
 * share over the stations with rows in the window, at @ref StationVerdictRule::kFractionBar or more takes
 * the station out at the epoch that closes the window (the same out edge as the congruence screen's).  A
 * window is read only after the station has had rows in each of the
 * @ref StationVerdictRule::kFractionFirstWindows windows before it: its first hour in the run, after an entry
 * and after a return is not read.  Nor is any station read before the network itself is fit to be read
 * (@ref stationVerdictNetworkFit): from the run's first epoch, and again from the end of a network-wide gap, a window
 * is read only after an earlier one in which the median station had no row refused for fraction and at least half of
 * its rows held.  While the network converges the shares spread, and healthy stations stand 0.3 over the median (2026
 * day 153, five network-wide gaps: 17 out edges by this rule in 24 hours without the condition).  The epoch it begins
 * to read is an event (@c verdict_k_reads), and the windows it did not read are in the run-end report.  With
 * @c network.station_verdict_fraction_windows above 1, the signal must be at or over the bar in that many read windows
 * in a row (1, the default: one window names).  The numbers, read at the desk on existing runs: on the simulator one
 * station 5 cm off is named 10 to 20 minutes after its first hour and 50 cm in 1 to 3 hours, with no false
 * name in 710 right stations after the first hour; on the 2026 field networks 7 of 429 station-days are
 * named.
 *
 * **The pull**, the rule of the position prior, is behind its own key (@c network.station_verdict_pull, which
 * needs the return and @c network.station_position_prior): at each epoch a station's carried position offset
 * over its birth sigma, as the position prior gives it (stationPositionPullOf, network/carry/StationPositionPrior.hpp;
 * read only when it says the pull is readable); its largest value in a window (rule K's windows) at
 * @ref StationVerdictRule::kPullBar or more, with the carried offset at that pull beyond the return's floors of
 * "moved" (@ref stationPastMovedFloors: @ref StationUserRule::kFloorHM horizontal or
 * @ref StationUserRule::kFloorUM up), for @ref StationVerdictRule::kPullWindows windows in a row takes
 * the station out at the epoch that closes the last of them, by the same out edge.  A bar in sigmas alone names a
 * healthy station: at a 1 mm prior a field station's offset of 5 to 12 mm is 5 to 12 sigmas (2026 day 146, nothing
 * wrong: SGOC00LKA at 11, SOLO00SLB at 5.4).  A station's first
 * @ref StationVerdictRule::kPullRejoinS after its position's re-birth at a return is not read: its position is
 * learning again.  It names
 * what the prior follows and the ring fix accepts (a drift): on the simulator, 0 false names in 355 right
 * stations.
 *
 * Which rule names a returned station decides its end.  Named by rule K after a return at its held coordinate (no
 * adoption), it stays out to the end (@c sta_named_again): the proof found no move and the fault is back.  Named by
 * the pull after any return (adopted or at its held coordinate), it is moving steadily (the constraint dragged in one
 * direction against a coordinate just learned), which a still station-user cannot prove: its adoption lags a moving
 * antenna by construction.  That out edge is final for the run, with no second proof (@c sta_unstable, reason
 * moving).  Named again by rule F (a second jump), it keeps the built path: out, a proof, a second adoption, and out
 * for good at its third out edge.
 *
 * **The network variance ratio** is measure only: each station's post-fit rows in the network (the rows
 * networkPostfitSigma0 forms, so only with network.trace_postfit_sigma0, _keyed or _rows), as the mean of
 * @f$w v^2@f$ over a window of @ref StationVerdictRule::kNetVarWindowS (code and phase apart), against the
 * median of the station's own first @ref StationVerdictRule::kNetVarBaseWindows windows.  A phase ratio at
 * or over @ref StationVerdictRule::kNetVarPhaseBar is written as an event (@c sta_var_net).  It names a
 * station whose data grew noisier than they were while it is still in, before RAIM's attribution or the
 * congruence screen see a fault of position.  By itself it acts on nothing; rule V, below, reads its windows.
 *
 * **Rule V**, the rule of the station's own noise, is behind its own key (@c network.station_verdict_variance, which
 * needs the return and a post-fit trace): it reads the network variance ratio's windows as they close.  A window read
 * against the station's reference with the phase ratio at or over @ref StationVerdictRule::kVarPhaseBar and the code
 * ratio at or over @ref StationVerdictRule::kVarCodeBar counts; @ref StationVerdictRule::kVarWindows such windows in a
 * row (each following the last) take the station out at the epoch that closes the last of them, by the same out edge
 * as rule K.  A station out has its open window dropped (rows from before its out edge are never read) and its count
 * started again; an adoption or an operator's coordinate starts its reference again (the first windows after it).
 * Named by rule V after a return at its held coordinate, it stays out (@c sta_named_again), as with rule K.  The desk
 * (gates/station_verdict_r44/RULE_V_DESK.md): the smallest fault factor named over two windows is 6.4 on the
 * simulator's tenfold-noise case, and the 2026 field days stay 2.1 to 3.0 times below the bars.
 *
 * **A network-wide gap is a start for the verdict.**  When the network's own epochs resume after a gap longer than
 * @ref StationVerdictRule::kStationGuardS (the time since the last epoch the verdict read, @ref stationVerdictGapS:
 * an epoch whose solve was skipped counts as part of the gap), the verdict starts again as at
 * the run's first epoch (@ref stationVerdictRestart): rule F's guard runs anew for every station and a suspect
 * station is cleared (@c sta_cleared, cause verdict_restart); rule K's and the pull's windows are emptied and count
 * their windows of rows anew from that epoch; the network variance ratio drops every open window, so rule V's count
 * starts again (the references are kept).  A station out stays out and its station-user goes on; its settle limit
 * does not count the gap.  One event (@c verdict_restart) and counters.  A network that stops and resumes re-couples
 * every station at once: without this start the verdict read that re-coupling as station faults (2026 day 153 over
 * 24 hours, five gaps: 14 of 15 out edges at a gap's end or within 94 minutes of one, none of them a moved station).
 * A warm resume is not such a gap: its first epoch has no previous one.
 *
 * Every edge is an event with the station's identity under @c network.trace_topology
 * (@c sta_suspect, @c sta_cleared, @c sta_chronic, @c sta_out, @c sta_named_again, @c sta_unstable) and a run-end
 * counter (@ref GnssProcessor::StationVerdictCounters "StationVerdictCounters").  The state is the
 * station entity's @c verdict field, carried across a warm resume in the station memory section
 * (@c SV lines).  Default off: byte-identical.
 */

#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "network/qc/StationAskState.hpp"   // StationAskCounters

namespace GnssProcessor {

struct GnssTime;            // math/TimeUtils.hpp
struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct SyncedEpoch;
struct RinexObservation;
namespace net { struct StationVerdictRecord; }

/// The verdict's numbers.
struct StationVerdictRule {
    static constexpr double kSuspectProminence = 40.0;  ///< RAIM attribution prominence over which a station is suspect (the field's largest in a window where its t was over 4: 29.9).
    static constexpr double kOutT = 4.0;                ///< Congruence t (a variance ratio, 1 under no fault) over which a suspect station goes out.
    static constexpr double kClearQuietS = 1800.0;      ///< A suspect station RAIM has not named for this long is cleared (s).
    static constexpr double kStationGuardS = 600.0;     ///< A station's sweeps are not read before this long after its first one (s).
    static constexpr double kChronicS = 3600.0;         ///< A suspect episode this long is reported once (s).
    static constexpr double kFractionWindowS = 600.0;   ///< Rule K: window length (s), from the verdict's first epoch.
    static constexpr int    kFractionFirstWindows = 6;  ///< Rule K: windows with rows a station must have had, in a row, before one is read (its first hour).
    static constexpr double kFitHeldShare = 0.5;        ///< Rule K: the network is fit to be read when the median share refused for fraction is 0 and the median station holds at least this share of its rows (a start's first window: 0 to 0.29, no link can be decided yet; the first fit window: 0.70 to 0.89).
    static constexpr int    kFitWindowsBefore = 1;      ///< Rule K: a window is read this many windows or more after the first in which the network was fit.
    static constexpr double kFractionBar = 0.3;         ///< Rule K: the share less the window's median at or over which the station is named (no false name in 710 right simulator stations after the first hour).
    static constexpr double kPullBar = 5.0;             ///< The pull: a window's largest pull at or over which the window counts, with the offset at that pull beyond the return's floors of "moved" (0 false names in 355 right simulator stations).
    static constexpr int    kPullWindows = 2;           ///< The pull: windows in a row at or over the bar that name the station.
    static constexpr double kPullRejoinS = 3600.0;      ///< The pull: a station's time after its position's re-birth (at a return) that is not read (s).
    static constexpr double kNetVarWindowS = 1800.0;     ///< The network variance ratio (measure only): window length (s), from the verdict's first epoch.
    static constexpr int    kNetVarBaseWindows = 4;      ///< The network variance ratio: a station's first windows with rows that set its reference (their median).
    static constexpr double kNetVarPhaseBar = 7.5;       ///< The network variance ratio: phase ratio over the reference at or over which the event is written (d 11.3, c2 24.7; field day 146's largest 4.93).
    static constexpr double kVarPhaseBar = 4.0;          ///< Rule V: a read window's phase ratio at or over which, with the code ratio at its bar, the window counts.
    static constexpr double kVarCodeBar = 5.0;           ///< Rule V: a read window's code ratio at or over which, with the phase ratio at its bar, the window counts.
    static constexpr int    kVarWindows = 2;             ///< Rule V: windows in a row at both bars that name the station.
};

/// The windows of rule K and the pull (network.station_verdict_fraction, network.station_verdict_pull), for the whole
/// network: their origin and the open one.
struct StationVerdictWindows {
    double t0_s = -1.0;   ///< The origin: the verdict's first or restart epoch (continuous GPS seconds; -1: none yet).
    long long open = -1;  ///< The open window's index (-1: none yet).
    // Rule K's start, the same at the run's first epoch and after a network-wide gap (stationVerdictNetworkFit).
    long long k_fit = -1;         ///< The first window in which the network was fit to be read (-1: none yet).
    long long k_first_read = -1;  ///< The first window in which rule K read a station (-1: none yet).
};

/// Whether the network was fit for rule K to read, over one closed window.
struct StationNetworkFit {
    double share = 0.0;   ///< The median share of rows refused for fraction, over the stations with rows.
    double held = 0.0;    ///< The median share of rows held (or decided), over the same stations.
    bool   fit = false;   ///< @c share is 0 and @c held at or over @ref StationVerdictRule::kFitHeldShare.
};

/// One station's reading of rule K in a closed window.
struct StationFractionReading {
    bool   present = false;   ///< It had ring-fix rows in the window.
    double share = 0.0;       ///< Its share of them refused for fraction (present only).
    double signal = 0.0;      ///< That share less the window's median share (present only).
    bool   read = false;      ///< Present, present in each of the kFractionFirstWindows windows before, and the network fit before.
    bool   named = false;     ///< Read, and the signal at or over @ref StationVerdictRule::kFractionBar.
};

/// One station's reading of the pull in a closed window.
struct StationPullReading {
    bool read = false;    ///< The station had a pull read in the window.
    bool under_floor = false;   ///< Its largest pull was at or over the bar, its offset there within the floors of "moved" (not counted).
    int  over = 0;        ///< Closed windows in a row, this one the last, whose largest pull was at or over the bar with the offset beyond the floors.
    bool named = false;   ///< @c over reached @ref StationVerdictRule::kPullWindows.
};

/// A window the network variance ratio closed.
struct StationNetVarWindow {
    int       window = -1;              ///< Its index.
    double    code = 0.0;               ///< Mean @f$w v^2@f$ over its code rows (0 with none).
    double    phase = 0.0;              ///< The same over its phase rows.
    long long code_n = 0;               ///< Its code rows.
    long long phase_n = 0;              ///< Its phase rows.
    bool      read = false;             ///< Read against the reference (false: a reference window, or no reference yet).
    double    ratio_code = 0.0;         ///< Code mean over the reference (read only).
    double    ratio_phase = 0.0;        ///< Phase mean over the reference (read only).
    double    base_code = 0.0;          ///< The code reference.
    double    base_phase = 0.0;         ///< The phase reference.
};

/// One station's network variance ratio (measure only): the open window and the station's reference.
struct StationNetVar {
    int       window = -1;              ///< The open window's index (-1: none yet).
    double    code_z2 = 0.0;            ///< Sum of @f$w v^2@f$ over the open window's code rows.
    double    phase_z2 = 0.0;           ///< The same over its phase rows.
    long long code_n = 0;               ///< Code rows in the open window.
    long long phase_n = 0;              ///< Phase rows in it.
    std::vector<double> base_code;      ///< The reference windows' code means (the first kNetVarBaseWindows with code rows).
    std::vector<double> base_phase;     ///< The reference windows' phase means.
    double    max_code = 0.0;           ///< Largest code ratio over the reference, after it.
    double    max_phase = 0.0;          ///< Largest phase ratio over the reference, after it.
    int       max_phase_window = -1;    ///< The window of that phase ratio.
    int       windows_read = 0;         ///< Windows read against the reference.
    int       over = 0;                 ///< Of them, with a phase ratio at or over the bar.
    /// The window the last call closed, for rule V (network.station_verdict_variance): read and emptied by the
    /// verdict at the same epoch.
    bool      closed_now = false;
    StationNetVarWindow closed;         ///< That window (valid while @c closed_now).
};

/// One station's reading of rule V over a window the network variance ratio closed.
struct StationVarianceReading {
    bool   read = false;     ///< The window was read against the station's reference.
    bool   both = false;     ///< Read, with the phase ratio and the code ratio at or over their bars.
    int    over = 0;         ///< Windows in a row at both bars, this one the last (each following the one before).
    bool   named = false;    ///< @c over reached @ref StationVerdictRule::kVarWindows.
    double signal = 0.0;     ///< min(phase ratio / kVarPhaseBar, code ratio / kVarCodeBar): 1 or more at both bars.
};

/**
 * @brief The run-end counters of the station verdict (a base of @c NetworkServiceCounters).  Nothing in the
 *        solve reads them.  The exceptions are rule K's tally of the epoch (the ring fix's trace writes it, and the
 *        verdict moves it into each station's record and empties it at the same epoch), the window the network
 *        variance ratio closed at the epoch (networkPostfitSigma0 writes it, and rule V reads and empties it at the
 *        same epoch) and the last epoch the verdict read (sv_last_s: a gap since it starts the verdict again).
 */
struct StationVerdictCounters {
    // The question to a station that stays in (network.station_verdict_ask; network/qc/StationAsk.hpp).
    StationAskCounters ask;                ///< What the questions did.
    StationQuestionCounters question;      ///< What their proofs did (network.station_verdict_question; network/qc/StationQuestion.hpp).
    long long sv_namings = 0;              ///< Station-epochs RAIM named over the suspect bar and the verdict read.
    long long sv_guarded = 0;              ///< Station-epochs named over the bar, or swept over the out bar, that the guard did not read.
    long long sv_fit = 0;                  ///< Station-epochs over the suspect bar whose phases fit their noise: not named.
    long long sv_suspect_episodes = 0;     ///< in -> suspect edges.
    long long sv_cleared = 0;              ///< suspect -> in edges (no naming for the clearing time).
    long long sv_chronic = 0;              ///< Suspect episodes reported for lasting over an hour.
    long long sv_out = 0;                  ///< suspect -> out edges by the rule.
    long long sv_out_planted = 0;          ///< Stations taken out by a planted verdict.
    long long sv_planted_backs = 0;        ///< Proofs started at a planted return time ("STATION@out@back").
    long long sv_withheld_station_epochs = 0;  ///< Station-epochs whose observations the withhold removed.
    long long sv_withheld_records = 0;     ///< Observation records it removed.
    long long sv_root_barred = 0;          ///< Component elections whose datum receiver was chosen with a barred station passed over.
    long long sv_host_barred = 0;          ///< Satellite host incumbencies at a barred station not carried into the election.
    std::vector<std::string> sv_report;    ///< Run-end report lines, from the verdict, the return, its checks and the commands.
    // Rule K (network.station_verdict_fraction).
    std::vector<long long> sv_k_epoch_rows;       ///< This epoch's ring-fix rows by station index (written by the ring fix's trace, emptied by the verdict).
    std::vector<long long> sv_k_epoch_fraction;   ///< Of them, refused for fraction.
    std::vector<long long> sv_k_epoch_held;       ///< Of them, held or decided.
    long long sv_windows = 0;              ///< Windows of rule K and the pull closed.
    long long sv_k_read = 0;               ///< Station-windows read.
    long long sv_k_not_read = 0;           ///< Station-windows with rows not read (a station's first windows of rows, or the network not fit yet).
    long long sv_k_not_fit = 0;            ///< Of them, those of a station past its first windows: the network alone was not fit yet.
    long long sv_k_blind_windows = 0;      ///< Closed windows in which no station was read.
    long long sv_k_begins = 0;             ///< Times it began to read, once after each start (events verdict_k_reads).
    long long sv_k_starts_unread = 0;      ///< Starts that a network-wide gap ended before it had begun to read.
    long long sv_k_out = 0;                ///< Out edges by rule K.
    long long sv_k_named_not_in = 0;       ///< Namings of a station already out (by rule F at the same epoch; an out station has no rows).
    // The pull (network.station_verdict_pull).
    long long sv_p_read = 0;               ///< Station-windows read.
    long long sv_p_under_floor = 0;        ///< Of them, at or over the bar with the offset within the return's floors of "moved" (not counted).
    long long sv_p_rejoin = 0;             ///< Station-epochs not read: a station's first kPullRejoinS after its position's re-birth.
    long long sv_p_out = 0;                ///< Out edges by the pull.
    long long sv_p_named_not_in = 0;       ///< Namings of a station already out (by rule F at the same epoch, or by rule K at the same close).
    long long sv_p_moving = 0;             ///< Of the pull's out edges, those after a return: final for the run (a moving station; counted in sv_unstable too).
    // Rule V (network.station_verdict_variance).
    long long sv_v_read = 0;               ///< Station-windows of the network variance ratio rule V read against a reference.
    long long sv_v_both = 0;               ///< Of them, at or over both bars.
    long long sv_v_out = 0;                ///< Out edges by rule V.
    long long sv_v_named_not_in = 0;       ///< Namings of a station already out (by rule F, rule K or the pull at the same epoch).
    long long sv_v_dropped = 0;            ///< Open windows of a station out dropped (rows from before its out edge, never read).
    long long sv_v_ref_restarts = 0;       ///< References started again at an adoption or an operator's coordinate.
    // The verdict's start at a network-wide gap (stationVerdictRestartDue).
    double    sv_last_s = -1.0;            ///< The last epoch the verdict read (continuous GPS seconds; -1: none).  In the saved state (line VN).
    bool      sv_resumed = false;          ///< The verdict's states were put back by a warm resume from a state without its windows: they started again there.
    long long sv_restarts = 0;             ///< Epochs at which the network's epochs resumed after a gap longer than the guard.
    double    sv_restart_max_gap_s = 0.0;  ///< The longest of those gaps (s).
    long long sv_restart_cleared = 0;      ///< Suspect stations cleared at them.
    long long sv_restart_out_kept = 0;     ///< Stations out at them (kept out; their settle limits do not count the gap).
    long long sv_restart_nv_dropped = 0;   ///< Open windows of the network variance ratio dropped at them.
    // Both rules.
    long long sv_named_again = 0;          ///< Stations out to the end: named by rule K or V after a return at the held coordinate.
    long long sv_antenna_like = 0;         ///< Returns at the held coordinate whose settled offset was up-only beyond the vertical floor (never adopted).
    // The earthquake response's shield (network.station_open_response; network/qc/StationOpen.hpp).
    long long sv_open_shielded = 0;        ///< Station-epochs under the earthquake response's shield (its opening started less than an hour ago): read as any other, taken out by a plant only.
    long long sv_open_shield_starts = 0;   ///< Shields begun (a station's first shielded epoch).
    long long sv_open_withheld_f = 0;      ///< Rule F's out edges the shield withheld (the station stays suspect).
    long long sv_open_withheld_k = 0;      ///< Rule K's namings whose out edge the shield withheld.
    long long sv_open_withheld_p = 0;      ///< The pull's namings whose out edge the shield withheld.
    long long sv_open_withheld_v = 0;      ///< Rule V's namings whose out edge the shield withheld.
    long long sv_open_plant_closed = 0;    ///< Planted out edges at a shielded station (the plant outranks the shield and closes the opening).
    // The return (network.station_verdict_return; network/qc/StationReturn.hpp).
    long long sv_users_started = 0;        ///< Station-users made (one per proof; a retry makes another).
    long long sv_user_init_failed = 0;     ///< Of them, whose engine failed to initialize.
    long long sv_user_epochs = 0;          ///< Station-user epochs with a solution.
    long long sv_settled = 0;              ///< Proofs that settled.
    long long sv_adopted = 0;              ///< Of them, a move: the held coordinate replaced by the settled position.
    long long sv_returned_held = 0;        ///< Of them, no move: returned at the held coordinate.
    long long sv_unsettled = 0;            ///< Stations out to the end: not settled within the settle limit.
    long long sv_unstable = 0;             ///< Stations out to the end: out for the third time, or named by the pull after a return (moving).
    long long sv_cold_returns = 0;         ///< Cold entries of returned stations.
    long long sv_cold_carries = 0;         ///< Carried states they dropped.
    long long sv_cold_chain_cells = 0;     ///< Chain memory cells they forgot.
    long long sv_var_code_rows = 0;        ///< The variance test: between-satellite code rows read.
    long long sv_var_phase_rows = 0;       ///< The variance test: between-satellite phase rows read.
    long long sv_var_blocked_epochs = 0;   ///< Station-user epochs that held every bar of the settle test but the variance test.
    long long sv_unsettled_variance = 0;   ///< Of the unsettled, those failing the variance test at their last epoch.
    // The network variance ratio (measure only).
    double    sv_nv_t0 = -1.0;             ///< Its windows' origin: the first epoch it read (continuous GPS seconds).
    std::vector<StationNetVar> sv_nv;      ///< By station index.
    long long sv_nv_windows = 0;           ///< Station-windows read against a reference.
    long long sv_nv_over = 0;              ///< Of them, with a phase ratio at or over the bar (events written).
    std::vector<std::string> sv_adoption_rows;   ///< One CSV row per adoption (station_adopted.csv at the run end).
};

/**
 * @brief Whether the network's epochs resume after a gap that starts the verdict again: longer than
 *        @ref StationVerdictRule::kStationGuardS, rule F's start guard.
 * @param gap_s The time since the last epoch the verdict read (s; 0 at the run's first epoch: @ref stationVerdictGapS).
 * @return True for a gap longer than the guard.
 */
inline bool stationVerdictRestartDue(double gap_s) { return gap_s > StationVerdictRule::kStationGuardS; }

/// The time of week of a verdict clock, for the report lines and events (which print times of week).
/// @param s Continuous GPS seconds; negative (none) is returned as it is.
/// @return Its time of week (s).
inline double stationVerdictTowOf(double s) { return s < 0.0 ? s : std::fmod(s, 604800.0); }

/**
 * @brief The continuous time of a planted verdict's return: its time of week taken in the out edge's week, or in the
 *        next week when it is under the out edge's time of week ("STATION@604000@1000" returns 1,800 s later, across
 *        the roll).
 * @param out_s    The out edge (continuous GPS seconds).
 * @param back_tow The planted return's time of week; negative: none.
 * @return The return's continuous GPS seconds; -1 for none.
 */
double stationVerdictPlantedBackS(double out_s, double back_tow);

/**
 * @brief The return time the plants give a station they took out at @p out_s ("STATION@out@back"), at the out edge and
 *        again when a warm resume puts the station back out (the station memory holds the out edge, not this time).
 * @param plants @c network.station_verdict_plant.
 * @param name   The station.
 * @param out_s  Its out edge (continuous GPS seconds).
 * @return The return's continuous GPS seconds; -1 when no plant of that time gives one.
 */
double stationVerdictPlantedBackOf(const std::vector<std::string>& plants, const std::string& name, double out_s);

/// One station's evidence at one epoch.
struct StationVerdictInput {
    double                now_s = 0.0;        ///< The epoch (continuous GPS seconds, TimeUtils::continuousGpsSeconds).
    /// RAIM attribution's station prominence this epoch (absent: not attributed, or over the bar at a station that fits).
    std::optional<double> prominence;
    bool                  swept = false;      ///< The congruence screen swept the station this epoch.
    bool                  calibrated = false; ///< ...against a calibrated sigma0 (not raw formal).
    double                t = 0.0;            ///< ...its t.
    bool                  planted = false;    ///< A planted verdict takes the station out at this epoch.
    double                planted_back_s = -1.0;   ///< That verdict's return time (continuous GPS seconds; -1 none).
    /// The earthquake response shields the station (network/qc/StationOpen.hpp): rule F's out edge is withheld and
    /// the station stays suspect.  A plant goes through.
    bool                  out_withheld = false;
};

/// The edges one step crossed.
struct StationVerdictEdges {
    bool suspect = false;   ///< in -> suspect.
    bool cleared = false;   ///< suspect -> in.
    bool chronic = false;   ///< The suspect episode passed an hour (reported once).
    bool out = false;       ///< -> out (by the rule, or planted).
    bool named = false;     ///< RAIM named the station over the suspect bar and the verdict read it.
    bool guarded = false;   ///< The epoch named the station over a bar and the guard did not read it.
    bool out_withheld = false;   ///< Rule F would have taken the station out; the response's shield withheld it.
};

/**
 * @brief Whether rule F reads a station at an epoch: it is not out, the congruence screen is calibrated for it (a sweep of
 *        this epoch included), and it is past its first @ref StationVerdictRule::kStationGuardS of sweeps.
 * @param rec The station's record, before or after @ref stationVerdictStep took this epoch's sweep into it.
 * @param in  The station's evidence at this epoch.
 */
bool stationVerdictReads(const net::StationVerdictRecord& rec, const StationVerdictInput& in);

/**
 * @brief One station's verdict at one epoch: the state machine of the file's comment.  Within the epoch a plant is
 *        read first, then, past the guard, the clearing, RAIM's naming and the congruence sweep, so a station named
 *        and confirmed at one epoch goes out at it.  An out station does not change; stationVerdictReturned returns it.
 * @param rec The station's record (written).
 * @param in  The station's evidence at this epoch.
 * @return The edges crossed.
 */
StationVerdictEdges stationVerdictStep(net::StationVerdictRecord& rec, const StationVerdictInput& in);

/**
 * @brief The time since the last epoch the verdict read (s): the gap @ref stationVerdictRestartDue tests.  0 at the
 *        verdict's first epoch; after a warm resume the stop counts, but from a state without the verdict's windows
 *        (line VN) it is 0 there too.  Read before networkStationVerdict writes this epoch, by
 *        networkPostfitSigma0 and networkStationReturn, which run before it at the same epochs.
 * @param c     The counters (their last epoch).
 * @param now_s This epoch (continuous GPS seconds).
 */
inline double stationVerdictGapS(const StationVerdictCounters& c, double now_s) {
    return c.sv_last_s < 0.0 ? 0.0 : now_s - c.sv_last_s;
}

/**
 * @brief One station's start at a network-wide gap: a station not out starts as at the run's first epoch (its
 *        guard, its suspect episode, rule K's, the pull's and rule V's counts and open windows); a station out is
 *        left as it is.
 * @param rec The station's record (written).
 * @return True when the station was suspect (cleared by the start).
 */
bool stationVerdictRestart(net::StationVerdictRecord& rec);

/**
 * @brief The network variance ratio's start at a network-wide gap: every station's open window dropped (rows from
 *        before the gap are not read with rows after it), its references kept.  networkPostfitSigma0 calls it at the
 *        epoch of the gap's end, before that epoch's rows.
 * @param c The counters (written: the stations' open windows, the count of those dropped).
 */
void stationVerdictNetVarianceRestart(StationVerdictCounters& c);

/**
 * @brief The return edge (network.station_verdict_return): the station is in again from the next epoch,
 *        its cold entry pending, its guard started again (the verdict reads it only after its first
 *        sweeps back), its suspect episode closed, and its return time kept (no datum receiver for an hour).
 * @param rec   The station's record (written).
 * @param now_s The epoch of the return (continuous GPS seconds).
 */
void stationVerdictReturned(net::StationVerdictRecord& rec, double now_s);

/**
 * @brief Starts the pull's evidence again at a station whose held coordinate moves while it stays in (an adoption by a question's
 *        proof): its open window's largest pull and its windows in a row were read against the old coordinate.
 * @param rec The station's record (written).
 * @return Whether there was any.
 */
bool stationVerdictPullRestart(net::StationVerdictRecord& rec);

/**
 * @brief Rule K over one closed window: each station's share of ring-fix rows refused for fraction, less the
 *        median share over the stations with rows (the mean of the two middle ones for an even count), read
 *        when the station had rows in each of the @ref StationVerdictRule::kFractionFirstWindows windows
 *        before and the network was fit in an earlier window, named at or over
 *        @ref StationVerdictRule::kFractionBar.
 * @param rows           Ring-fix rows in the window, by station index.
 * @param fraction       Of them, refused for fraction (same size).
 * @param present_before Windows with rows, in a row, before this one, by station index (same size).
 * @param fit_before     The network was fit (@ref stationVerdictNetworkFit) in a window at least
 *                       @ref StationVerdictRule::kFitWindowsBefore before this one, since the verdict's last start.
 * @return One reading per station index.
 */
std::vector<StationFractionReading> stationVerdictFractionWindow(const std::vector<long long>& rows,
                                                                 const std::vector<long long>& fraction,
                                                                 const std::vector<int>& present_before,
                                                                 bool fit_before);

/**
 * @brief Whether the network was fit for rule K to read over one closed window: the median station (over those with
 *        rows) had no row refused for fraction, and held at least @ref StationVerdictRule::kFitHeldShare of its rows.
 *        The second half is needed because a start's first window has no row refused for fraction either: no link can
 *        be decided in it.
 * @param rows     Ring-fix rows in the window, by station index.
 * @param fraction Of them, refused for fraction (same size).
 * @param held     Of them, held or decided (same size).
 * @return The two medians and the answer (not fit with no rows).
 */
StationNetworkFit stationVerdictNetworkFit(const std::vector<long long>& rows, const std::vector<long long>& fraction,
                                           const std::vector<long long>& held);

/**
 * @brief The pull over one closed window for one station.
 * @param over_before Closed windows in a row counted before this one.
 * @param window_max  The station's largest pull in the window (negative: none read).
 * @param offset_enu  The carried offset at that pull (east, north, up; m).
 * @return The reading: read when @p window_max is 0 or more; @c over counts this window when it is at or over
 *         @ref StationVerdictRule::kPullBar and @p offset_enu is beyond the return's floors of "moved"
 *         (@ref stationPastMovedFloors), and is 0 otherwise; named when @c over reaches
 *         @ref StationVerdictRule::kPullWindows.
 */
StationPullReading stationVerdictPullClose(int over_before, double window_max, const std::array<double, 3>& offset_enu);

/**
 * @brief Rule V over one window the network variance ratio closed, for one station: read when the window was read
 *        against the station's reference; at both bars when its phase ratio is at or over
 *        @ref StationVerdictRule::kVarPhaseBar and its code ratio at or over @ref StationVerdictRule::kVarCodeBar;
 *        counted on when it follows the last window at both bars (any other window starts the count again); named
 *        when the count reaches @ref StationVerdictRule::kVarWindows (the count is then started again).
 * @param rec     The station's record (written: v_over, v_last_window, the largest reading).
 * @param w       The window.
 * @param now_tow The epoch that closed it (time of week), for the largest reading's report.
 * @return The reading.
 */
StationVarianceReading stationVerdictVarianceClose(net::StationVerdictRecord& rec, const StationNetVarWindow& w,
                                                   double now_tow);

/**
 * @brief Starts a station's reference of the network variance ratio again (rule V: at an adoption, at an operator's
 *        coordinate): its reference windows, its open window and rule V's count; its next windows are the reference.
 * @param c       The counters (written: the station's state, the restarts counted).
 * @param rec     The station's record (written: rule V's count).
 * @param station The station (roster index).
 */
void stationVerdictVarianceRestartReference(StationVerdictCounters& c, net::StationVerdictRecord& rec, int station);

/**
 * @brief Rule K's tally of one ring-fix row of this epoch (any system): a row, refused for fraction, held or neither.
 * @param c        The counters (written: the epoch's tally).
 * @param station  The row's station (roster index; a negative one is not counted).
 * @param fraction The row is refused for fraction.
 * @param held     The row is held or decided.
 */
void stationVerdictTallyLink(StationVerdictCounters& c, int station, bool fraction, bool held);

/**
 * @brief The network variance ratio's step for one station at one epoch (measure only): adds the station's
 *        post-fit rows of the epoch to its open window; a row of a later window closes the open one first.
 *        A closed window with rows goes into the station's reference while it has fewer than
 *        @ref StationVerdictRule::kNetVarBaseWindows windows (code and phase apart), and is read against
 *        the reference's median after that (the largest ratios and the windows over the bar counted).
 * @param c          The counters (written: the station's state, the window counts).
 * @param station    The station (roster index).
 * @param n_stations The roster's size.
 * @param now_s      The epoch (continuous GPS seconds); the first call sets the windows' origin.
 * @param code_z2    Sum of @f$w v^2@f$ over the station's code rows of the epoch.
 * @param code_n     Its code rows.
 * @param phase_z2   The same over its phase rows.
 * @param phase_n    Its phase rows.
 * @return The window this call closed, when it had rows; none otherwise.
 */
std::optional<StationNetVarWindow> stationVerdictNetVarianceEpoch(StationVerdictCounters& c, int station,
                                                                  int n_stations, double now_s, double code_z2,
                                                                  long long code_n, double phase_z2,
                                                                  long long phase_n);

/**
 * @brief The verdict at one epoch: reads RAIM's station attribution (@c ep.solve.handoff) and this epoch's
 *        congruence sweep (@c ep.events.census.cg_hits), steps every station's record, and writes each
 *        edge as an event and a counter; at the epoch that closes one of its windows, rule K (with
 *        @c network.station_verdict_fraction) and the pull (with @c network.station_verdict_pull, which reads each
 *        station's carried position at every epoch); and rule V (with @c network.station_verdict_variance) on the
 *        windows the network variance ratio closed at this epoch.  Runs after the FrameDiag
 *        observers, which hold the congruence sweep, and before the epoch-status row; it acts from the next
 *        epoch (the withhold at the input, the bar in the chain's election).  Gated on
 *        @c ctx.knobs.station_verdict.
 * At an epoch after a network-wide gap (@ref stationVerdictRestartDue on @ref stationVerdictGapS) every station not
 * out starts again first (@ref stationVerdictRestart), with the windows of rule K and the pull.
 * @param run The run (written: the verdicts, an opening an out edge closes, the rules' windows, counters, traces).
 * @param ep  The epoch, read: se, solve.handoff, events.census, clock.pl_now_s (the pull, the earthquake response).
 */
void networkStationVerdict(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The input half: a station out has its observations withheld from the epoch, at the point of the
 *        event harness's station outage (right after networkInjectEpoch), so everything downstream sees the
 *        station as stopped.  With no station out it returns @p se_in itself (no copy).
 * @param run     The run: the station entity table (read), the counters (written).
 * @param se_in   The epoch's synchronized observations.
 * @param scratch The copy the withhold writes when a station is out.
 * @param withheld The records removed, by station name (written only under network.station_verdict_return,
 *                 for the station-users).
 * @return @p se_in, or @p scratch with every out station's records removed.
 */
const SyncedEpoch& networkStationVerdictWithhold(NetworkRun& run, const SyncedEpoch& se_in, SyncedEpoch& scratch,
                                                 std::map<std::string, std::vector<RinexObservation>>& withheld);

/// @brief Run-end readout of the verdict (standing invariant 4): denominators, edges, the withhold, the
///        datum roles, the earthquake response's shield, rule K, the pull, the network variance ratio, rule V, the
///        starts again after a resume or a gap and the report's lines (sv_report); and whether the return is armed.
/// @param v The run-end view.
/// @return 0.
int networkStationVerdictRunEnd(const NetworkRunEndView& v);

/**
 * @brief Takes a station out by the answer to a question (network.station_verdict_ask), by the out edge of the window
 *        rules: withheld from the next epoch, under the return's proof; named after a return at its held coordinate, final.
 * @param run     The run (written: the station's verdict, the counters, the traces).
 * @param time    The epoch.
 * @param station The station's roster index.
 * @param how     The answer in words, for the report and the event.
 * @param value   The event's value.
 * @param bar     Its threshold.
 * @param rule    What named it, for the report of a station named again after a return at its held coordinate.
 */
void stationVerdictOutByAnswer(NetworkRun& run, const GnssTime& time, int station, const std::string& how, double value,
                               double bar, const char* rule = "its own position");

}  // namespace GnssProcessor
