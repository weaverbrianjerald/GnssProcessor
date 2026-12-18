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
 *   @ref StationVerdictRule::kSuspectProminence makes the station **SUSPECT**.  From the next epoch a
 *   suspect station is neither the datum receiver of a component nor the host of a satellite in the
 *   chain's election; its observations stay in, because the confirmation reads its own residuals.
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
 * coordinate or at the position it settled at; a third out edge keeps it out to the end
 * (@c sta_unstable).  Without that key a station out stays out to the end of the run, and the run-end
 * report says so.  Its cost, measured on the field and the simulator: a station lost for the rest of
 * the run, under half a centimetre at every user.
 *
 * A slower rule of the integer level, **rule S**, is measure only: a station whose share of GPS
 * link-epochs the ring fix refuses for fraction (from the run's start) is at least
 * @ref StationVerdictRule::kRuleSFactor times the network's median share at a whole hour from
 * @ref StationVerdictRule::kRuleSFirstHour is counted and written as an event.  It acts on nothing.
 *
 * **The network variance ratio** is measure only too: each station's post-fit rows in the network (the
 * rows networkPostfitSigma0 forms, so it reads only with @c network.trace_postfit), as the mean of
 * @f$w v^2@f$ over a window of @ref StationVerdictRule::kNetVarWindowS (code and phase apart), against the
 * median of the station's own first @ref StationVerdictRule::kNetVarBaseWindows windows.  A phase ratio at
 * or over @ref StationVerdictRule::kNetVarPhaseBar is written as an event (@c sta_var_net).  It names a
 * station whose data grew noisier than they were while it is still in, before RAIM's attribution or the
 * congruence screen see a fault of position.  It acts on nothing.
 *
 * Every edge is an event with the station's identity under @c network.trace_topology
 * (@c sta_suspect, @c sta_cleared, @c sta_chronic, @c sta_out, @c sta_integer_flag) and a run-end
 * counter (@ref GnssProcessor::StationVerdictCounters "StationVerdictCounters").  The state is the
 * station entity's @c verdict field, carried across a warm resume in the station memory section
 * (@c SV lines).  Default off: byte-identical.
 */

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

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
    static constexpr double kRuleSFactor = 8.0;         ///< Rule S: a station's fraction-refusal share against the network's median share.
    static constexpr int    kRuleSFirstHour = 3;        ///< Rule S: the first whole hour from the run's start it is read at.
    static constexpr double kRuleSAfterReturnS = 3600.0; ///< Rule S: a returned station's link-epochs are not tallied for this long after its return (s).
    static constexpr double kNetVarWindowS = 1800.0;     ///< The network variance ratio (measure only): window length (s), from the verdict's first epoch.
    static constexpr int    kNetVarBaseWindows = 4;      ///< The network variance ratio: a station's first windows with rows that set its reference (their median).
    static constexpr double kNetVarPhaseBar = 7.5;       ///< The network variance ratio: phase ratio over the reference at or over which the event is written (d 11.3, c2 24.7; field day 146's largest 4.93).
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

/**
 * @brief The run-end counters of the station verdict (a base of @c NetworkServiceCounters).  Nothing in the
 *        solve reads them; the rule S tallies are read only by rule S, which is measure only.
 */
struct StationVerdictCounters {
    long long sv_namings = 0;              ///< Station-epochs RAIM named over the suspect bar and the verdict read.
    long long sv_guarded = 0;              ///< Station-epochs named over the bar, or swept over the out bar, that the guard did not read.
    long long sv_suspect_episodes = 0;     ///< in -> suspect edges.
    long long sv_cleared = 0;              ///< suspect -> in edges (no naming for the clearing time).
    long long sv_chronic = 0;              ///< Suspect episodes reported for lasting over an hour.
    long long sv_out = 0;                  ///< suspect -> out edges by the rule.
    long long sv_out_planted = 0;          ///< Stations taken out by a planted verdict.
    long long sv_planted_backs = 0;        ///< Stations brought back at a planted return time ("STATION@out@back").
    long long sv_withheld_station_epochs = 0;  ///< Station-epochs whose observations the withhold removed.
    long long sv_withheld_records = 0;     ///< Observation records it removed.
    long long sv_root_barred = 0;          ///< Component elections whose datum receiver was chosen with a barred station passed over.
    long long sv_host_barred = 0;          ///< Satellite host incumbencies at a barred station not carried into the election.
    long long sv_rule_s_names = 0;         ///< Stations rule S named (measure only).
    double    sv_first_tow = -1.0;         ///< The first epoch the verdict read (rule S's hours count from it).
    int       sv_rule_s_hours = 0;         ///< Whole hours rule S has read.
    std::vector<long long> sv_rs_links;    ///< Rule S: GPS ring-fix link-epochs by station index, from the run's start.
    std::vector<long long> sv_rs_fraction; ///< Rule S: of them, refused for fraction.
    std::vector<char>      sv_rs_named;    ///< Rule S: the stations it has named (each is named once).
    std::vector<double>    sv_rs_quiet_until_s;   ///< Rule S: by station index, not tallied before this (continuous GPS seconds; set at a return).
    long long sv_rs_quiet_links = 0;       ///< Rule S: link-epochs not tallied, in a station's first hour after its return.
    std::vector<std::string> sv_report;    ///< One line per station out or named by rule S, for the run-end report.
    // The return (network.station_verdict_return; network/qc/StationReturn.hpp).
    long long sv_users_started = 0;        ///< Station-users made (one per out edge under proof).
    long long sv_user_init_failed = 0;     ///< Of them, whose engine failed to initialize.
    long long sv_user_epochs = 0;          ///< Station-user epochs with a solution.
    long long sv_settled = 0;              ///< Proofs that settled.
    long long sv_adopted = 0;              ///< Of them, a move: the held coordinate replaced by the settled position.
    long long sv_returned_held = 0;        ///< Of them, no move: returned at the held coordinate.
    long long sv_unsettled = 0;            ///< Stations out to the end: not settled within the settle limit.
    long long sv_unstable = 0;             ///< Stations out to the end: out for the third time.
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

/// One station's evidence at one epoch.
struct StationVerdictInput {
    double                tow = 0.0;          ///< The epoch's time of week (s).
    std::optional<double> prominence;         ///< RAIM attribution's station prominence this epoch (absent: not attributed).
    bool                  swept = false;      ///< The congruence screen swept the station this epoch.
    bool                  calibrated = false; ///< ...against a calibrated sigma0 (not raw formal).
    double                t = 0.0;            ///< ...its t.
    bool                  planted = false;    ///< A planted verdict takes the station out at this epoch.
    double                planted_back_tow = -1.0;   ///< That verdict's return time (time of week; -1 none).
};

/// The edges one step crossed.
struct StationVerdictEdges {
    bool suspect = false;   ///< in -> suspect.
    bool cleared = false;   ///< suspect -> in.
    bool chronic = false;   ///< The suspect episode passed an hour (reported once).
    bool out = false;       ///< -> out (by the rule, or planted).
    bool named = false;     ///< RAIM named the station over the suspect bar and the verdict read it.
    bool guarded = false;   ///< The epoch named the station over a bar and the guard did not read it.
};

/**
 * @brief One station's verdict at one epoch: the state machine of the file's comment.  Within the epoch
 *        the clearing is read first, then RAIM's naming, then the congruence sweep, so a station named
 *        and confirmed at one epoch goes out at it.  An out station does not change (no return edge).
 * @param rec The station's record (written).
 * @param in  The station's evidence at this epoch.
 * @return The edges crossed.
 */
StationVerdictEdges stationVerdictStep(net::StationVerdictRecord& rec, const StationVerdictInput& in);

/**
 * @brief The return edge (network.station_verdict_return): the station is in again from the next epoch,
 *        its cold entry pending, its guard started again (the verdict reads it only after its first
 *        sweeps back), its suspect episode closed, and its return time kept (no datum receiver for an hour).
 * @param rec   The station's record (written).
 * @param now_s The epoch of the return (continuous GPS seconds).
 */
void stationVerdictReturned(net::StationVerdictRecord& rec, double now_s);

/**
 * @brief Rule S's quiet time of a returned station (measure only): its link-epochs are not tallied before
 *        @p until_s, so its first hour back (cold states, first fixes) does not enter its share.
 * @param c       The counters (written: the quiet times).
 * @param station The station (roster index).
 * @param until_s Continuous GPS seconds (the return plus @ref StationVerdictRule::kRuleSAfterReturnS).
 */
void stationVerdictRuleSQuiet(StationVerdictCounters& c, int station, double until_s);

/**
 * @brief Rule S at one whole hour (measure only): the stations whose fraction-refusal share is at least
 *        @p factor times the network's median share.  A station with no link-epoch has no share and is
 *        not in the median; a median of 0 names nobody.
 * @param links    GPS ring-fix link-epochs by station index, from the run's start.
 * @param fraction Of them, refused for fraction.
 * @param factor   The factor (@ref StationVerdictRule::kRuleSFactor).
 * @return The station indices named, ascending.
 */
std::vector<std::size_t> stationVerdictRuleS(const std::vector<long long>& links,
                                             const std::vector<long long>& fraction, double factor);

/**
 * @brief Rule S's tally of one ring-fix link row (measure only): a GPS link-epoch, refused for fraction or not.
 * @param c        The counters (written: the tallies).
 * @param station  The link's station (roster index).
 * @param sat      The link's satellite ("G05"); other constellations are not counted.
 * @param fraction The row is refused for fraction.
 * @param now_s    The epoch (continuous GPS seconds): a station in its quiet time is not tallied (counted).
 */
void stationVerdictTallyLink(StationVerdictCounters& c, int station, const std::string& sat, bool fraction,
                             double now_s);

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
 *        edge as an event and a counter; at a whole hour, rule S (measure only).  Runs after the FrameDiag
 *        observers, which hold the congruence sweep, and before the epoch-status row; it acts from the next
 *        epoch (the withhold at the input, the bar in the chain's election).  Gated on
 *        @c ctx.knobs.station_verdict.
 * @param run The run: the station entity table (written: each station's verdict), the counters, the traces.
 * @param ep  The epoch, read: se, solve.handoff, events.census.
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
///        datum roles, rule S, the network variance ratio, one line per station out; and that the return edge
///        is not built.
/// @param v The run-end view.
/// @return 0.
int networkStationVerdictRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
