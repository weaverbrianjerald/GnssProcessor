#pragma once
/**
 * @file StationOpen.hpp
 * @brief The earthquake response (@c network.station_open_response): a group of stations that moved together is
 *        opened, its positions released from the position prior to the response's own sigmas.
 *
 * Under the position prior (network/carry/StationPositionPrior.hpp) every station's coordinate is held at a few
 * millimetres.  When an earthquake moves a region, the moved stations' residuals are absorbed by the states they
 * share with the rest of the network (clocks, wet delays, integers) unless their positions are let go in the epoch
 * that sees the move.  A move of one station is the station verdict's (network/qc/StationVerdict.hpp): it is taken
 * out and returned.  What marks an earthquake is a group, three or more stations (@c network.station_open_group_min)
 * in one epoch or one sweep.  Three routes open a station, and a fourth with @c network.station_open_move:
 *
 * | route | when | what is done | held integers |
 * |---|---|---|---|
 * | A | a group at RAIM's station prominence (@ref networkRaimStationProminence) of @c prominence_bar or more on the epoch's solve | opened, the epoch solved again in the in-epoch step | kept |
 * | B | route A opened a group: the congruence screen, run in full at route A's epoch and the next @c route_b_epochs - 1, names a station beyond A's group at @c screen_bar or more | opened from the next epoch | kept |
 * | C | outside route B's epochs, one sweep of the screen names a group at @c screen_bar or more, each member's horizontal offset past 2 cm | opened from the next epoch; at that epoch every arc of the station enters PASS A's free-epoch latch under its own cause (@c RelevelEpochState::kCauseStationOpen), the response a detected slip gets; a station of the same sweep at the bar under the horizontal floor is opened with them, its arcs not restarted | restarted (the members), kept (the rest) |
 *
 * Route D (@c network.station_open_move, off by default; @ref networkStationOpenRouteD) opens a station whose
 * displacement since the epoch before the slip test's values show (network/slip/StationMove.hpp).  It acts in PASS A,
 * before any arc is restarted: the opening is written at the epoch's time, so the epoch's own carry takes the variance
 * step, and every integer is kept.  Its reading is of one station's own phase and names the displacement, so one station
 * alone suffices, a station whose opening stands is opened again when it reads another move, and a station the verdict
 * has out is left to it.  Its stations count toward route
 * A's group at the same epoch, and @c network.station_open_group_min of them open route B's window as route A does.
 * Stations read as one smooth field over a stop (@c network.station_open_move_field) do not: that reading has asked every
 * station of the network at once, and the screen, run a moment later on a frame that part of the moved stations still hold,
 * asks the same question again and opens the ones at rest.  A window opens beside them only when enough other stations stand.
 *
 * A group counts the stations at the bar whose positions are held and that are past their first 600 s: an open
 * station is not counted again, and a station in its first 600 s is not counted (its prominence on entry says
 * nothing about a move; it is seen and counted apart).  With @c network.station_misfit_test route A counts a station
 * only when its phase residuals are larger than their own stated noise allows (@ref stationMisfitStands): a prominence
 * says how far a station stands from the others, not that anything is wrong with it.  Route C's group counts a station only when the
 * screen's own estimate of its horizontal offset is also past 2 cm (@ref stationOpenPastFloor, the station return's
 * adoption form of the moved floors): a bar in stated sigmas alone names stations that are loud by habit, three of them in one
 * sweep on observed days with no move, and the up is the screen's weak component.  A station at the bar under that
 * floor is counted apart and, when a group stands, opened with it without the restart.  A regional move that is up
 * only, under 2 cm across, never makes a late group: a sudden one is route A's at its epoch, a slow one the pull's.
 * Route B reads the statistic alone: route A has established the event, and B answers which other stations moved.
 * Guards, each a refusal with its cause and an event when a
 * group of other stations forms: a station in its
 * first 600 s (from its first carried position or its last re-birth), a station already open, and the frame floor
 * (at least @c frame_floor of the stations that hold the coordinate frame stay in it; beyond it the most prominent are
 * opened).
 *
 * An opening is the station's position record's @c opening (net::StationPositionOpening): from its time on, the station
 * is at the opened sigmas, out of the frame set, and its pull is not read; the variance step is taken once.  Route A
 * writes it after its re-solve lands, at the epoch's time (the re-solve already holds the step, so the next epoch adds
 * nothing); routes B and C write it just after the epoch's time, so the next epoch's carry takes the step by the
 * prior's own path.  An opened station rejoins the frame on the stability test: at the end of a 5-minute window, its
 * estimate at each of the 6 earlier window ends within max(sigma, 1 mm) of its estimate now on every estimated axis,
 * the first of them 5 minutes after the opening (the earliest rejoin is 35 minutes after it).  After the rejoin the
 * station is in the frame set at the network's sigmas, its pull read about the offset it rejoined at, with the sigma
 * stated there (it may be centimetres, and the estimate goes on converging) until the station is known well enough
 * to be read about its own estimate (@ref stationOpenOriginStep).  An opening
 * stands until the rejoin or for 2 hours at the most: then it is closed whatever its state, in the same way, with a
 * STATION_OPEN @c pos_open_closed event (cause @c limit), and counted apart (a station the response did not settle).
 * For one hour from an opening's start, whatever its state (@ref stationOpenShields), the station verdict reads the
 * station as any other, rule F's suspect state and its bar on the chain's datum roles included, but none of its
 * rules takes it out: each such out edge is withheld and counted.  After that hour the verdict acts on it as on any
 * other station: an out edge closes an opening that stands (@ref stationOpenCloseByVerdict; STATION_OPEN
 * @c pos_open_closed, cause @c verdict, counted apart), and the station goes to its proof.  An operator's plant
 * outranks the shield: it takes the station out and closes the opening (cause @c plant).  Routes A, B and C do not
 * open a station again while its opening stands.
 *
 * Arcs born since the event.  At an opening by route B, or by route C other than a restart, the station's arcs whose
 * carried entries were born or re-levelled at or after the event's epoch (net::StationPositionOpening::event_s) are
 * born again at the opening's first epoch, through the same latch and cause as route C's restart, and every hold at
 * the station decided since the event is released at the decision (the ring fix's cause @c opening; its float
 * re-opened by the ring fix's own release path).  Arcs older than the event keep their integers.  The event's epoch:
 * that of the route that opened the window (A or D) for route B; for route C just after the last sweep whose t for the
 * station was over @c network.congruence_report_sigma and under the bar, at most @ref kStationOpenEventBackS back
 * (@ref stationOpenEventS).  Route C's form (@c network.station_open_route_c_form): @c restart, every arc of its
 * group's members past the floor latched; @c since_event, they too take the rule for arcs born since the event.
 *
 * Off (the default) nothing is read or written and every output is unchanged to the byte.
 */
#include <Eigen/Dense>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;          // network/driver/Run.hpp
struct NetworkEpoch;        // network/driver/Epoch.hpp
struct NetworkRunEndView;   // network/runend/RunEnd.hpp
struct NetworkKnobs;        // network/state/RunContext.hpp
struct NetworkRunContext;   // network/state/RunContext.hpp
struct NetworkRunTraces;    // network/diag/RunTraces.hpp
struct NetStation;          // network/driver/RunTypes.hpp
namespace net { struct StationPositionCarry; struct StationPositionOpening; }   // network/state/Entities.hpp
struct CongruenceHit;       // network/qc/Congruence.hpp
struct StationPositionPull;  // network/carry/StationPositionPrior.hpp
struct GnssTime;            // math/TimeUtils.hpp
struct StationMovePlace;    // network/slip/StationMove.hpp
struct StationPhaseMisfit;  // network/qc/Raim.hpp

/// Why a station at the bar was not opened.
enum class StationOpenRefusal : std::uint8_t {
    Guard,        ///< In its first 600 s (from its first carried position or its last re-birth).
    FrameFloor,   ///< Opening it would leave fewer than the floor's share of the frame's stations in the frame.
    AlreadyOpen,  ///< Its opening stands (by the response or by configuration).
    StationOut,   ///< Route D: the station verdict has the station out.
};

/// @return The refusal's name for events and the run end ("guard", "frame_floor", "already_open", "station_out").
const char* stationOpenRefusalName(StationOpenRefusal r);

/// One station read by a route: its statistic and what the guards need to know.
struct StationOpenCandidate {
    int    station{-1};      ///< Station index.
    double stat{0.0};        ///< RAIM's prominence (route A), the screen's statistic (B and C) or the move's (D).
    bool   guarded{false};   ///< In its first 600 s.
    bool   open{false};      ///< Its opening stands.
    bool   in_frame{false};  ///< In the frame set (opening it takes one station out of the frame).
    /// Counts toward the group (route C: its horizontal offset past the floor; the other routes: always).  One that
    /// does not is opened with a group that stands, after the ones that count.
    bool   counts{true};
};

/// What a route decides on one epoch or sweep.
struct StationOpenDecision {
    int  held_at_bar{0};    ///< Stations at the bar with their positions held, past their guard (the group's size).
    int  cold{0};           ///< Stations at the bar in their first 600 s, not open: seen, not counted.
    int  rest{0};           ///< Stations at the bar, held and past their guard, that do not count (route C: under the horizontal floor).
    bool group{false};      ///< The group stands (route B: one station suffices).
    std::vector<int> open;  ///< The stations to open: those that count, then the rest, each most prominent first.
    /// Whether an opening of it starts route B's window.  False for a group that stands only with stations read as one field.
    bool starts_window{true};
    std::vector<std::pair<int, StationOpenRefusal>> refused;   ///< The stations at the bar not opened, and why.
};

/**
 * @brief The scale of one regular sweep of the congruence screen: how much larger the stations' statistics are than their
 *        stated errors say, read from the stations that do not stand out.
 *
 * With nothing moved and the errors as stated, the statistic is chi-square with three degrees of freedom over 3.  At the
 * first sweep after a stop of the network the stated errors are short and every station's statistic is too large.  The
 * scale starts at the 20 % quantile of the statistics over the distribution's own.  Then the stations at @p bar times it
 * and more are left out and it is the median of the others over the distribution's median, until the stations left out stay
 * the same.  So stations that moved do not raise it, up to four in five of them.  With fewer than five stations left it
 * stays as it is.
 * @param t   The statistics of the swept stations (finite; a station without geometry left out).
 * @param bar The screen's bar.
 * @return The scale, at least 1; 1 without a station.
 */
double stationOpenSweepScale(const std::vector<double>& t, double bar);

/// The number of the frame's stations an opening may take out of it: @p frame_stations less the share
/// @p frame_floor of them, rounded up (at least that share stays).
/// @param frame_stations The stations in the frame set.
/// @param frame_floor    The share that stays, in (0, 1).
/// @return The budget (0 or more).
int stationOpenFrameBudget(int frame_stations, double frame_floor);

/**
 * @brief The group rule of one route on one epoch or sweep (a pure function, no state).
 *
 * The stations at @p bar or more are read.  Those whose positions are held (not @c open), that are not @c guarded and
 * that count (@c counts) make the group (the guarded ones are counted apart in @c cold, the held ones that do not
 * count in @c rest); it stands with
 * @p group_min or more of them, or with one when @p group_min is 0 (route B, whose group is route A's).  When it stands,
 * the stations at the bar are taken, those that count first, then most prominent first (ties by station index): an
 * open one is refused (already
 * open), a guarded one is refused (guard), one in the frame set is refused (frame floor) once the budget
 * (@ref stationOpenFrameBudget) is spent, and every other is opened (a station outside the frame set takes nothing from
 * the budget).  Without a group nothing is opened or refused.
 * @param cands          The stations read (any order; the ones under the bar are ignored).
 * @param bar            The statistic at or over which a station counts.
 * @param group_min      The group's size; 0: one station suffices.
 * @param frame_stations The stations in the frame set.
 * @param frame_floor    The share of them that stays in the frame.
 * @return The decision.
 */
StationOpenDecision stationOpenDecide(std::vector<StationOpenCandidate> cands, double bar, int group_min,
                                      int frame_stations, double frame_floor);

/**
 * @brief The stations of one reading at a bar, with what the guards need to know of them.
 * @param ctx            The run context (the station table, the knobs).
 * @param stations       The roster.
 * @param stat           Station index -> its statistic.
 * @param bar            The statistic at or over which a station is listed.
 * @param now_s          The epoch (continuous GPS seconds).
 * @param frame_stations Written: the stations in the frame set (0 when none is listed).
 * @param counts         The stations that count toward a group; null: all.
 * @return One candidate per station at the bar.
 */
std::vector<StationOpenCandidate> stationOpenCandidates(const NetworkRunContext& ctx, const std::vector<NetStation>& stations,
                                                        const std::map<int, double>& stat, double bar, double now_s,
                                                        int& frame_stations, const std::set<int>* counts = nullptr);

/**
 * @brief The point the pull is read about after an opening has ended moves on, once an axis.
 *
 * The estimate at the rejoin may be off by centimetres, and its stated sigma widens the pull's bar.  On an axis where the
 * bar (StationVerdictRule::kPullBar) times the station's stated sigma has come within the floor of "moved"
 * (StationUserRule::kFloorHM, kFloorUM: 4 mm east and north, 8 mm up), the floor decides and no longer the sigma: the point
 * becomes the estimate of that epoch.  From then on the pull sees a station that moves as it does before any opening.
 *
 * No axis moves on while the pull is at its bar with the offset past the floors: the verdict needs two windows to name a
 * station, and a step before the second one closes would put a real move to nothing.
 * @param pc   The station's carried position, its opening ended (written: the opening's @c joined_enu and @c joined_sigma_enu
 *             of such an axis).
 * @param pull Its pull at this epoch (@ref stationPositionPull); nothing is done when it is not readable.
 */
void stationOpenOriginStep(net::StationPositionCarry& pc, const StationPositionPull& pull);

/**
 * @brief The rejoin's stability test at one window end.
 * @param marks     The estimates at the earlier window ends (east, north, up; m), the most recent last.
 * @param now       The estimate now.
 * @param sigma_now The stated sigma of each axis now (m).
 * @param axes      The estimated axes (2: east and north; 3: with the up).
 * @return True when there are 6 earlier marks and each of the 6 most recent lies within max(sigma, 1 mm) of the
 *         estimate now on every estimated axis.
 */
bool stationOpenRejoinStable(const std::vector<std::array<double, 3>>& marks, const std::array<double, 3>& now,
                             const std::array<double, 3>& sigma_now, int axes);

/// The response's run counts (run end; standing invariant 4: "0 opened" is told apart from "never read").
struct StationOpenCounters {
    long long a_epochs{0};          ///< Epochs route A read RAIM's prominence on.
    long long a_epochs_1{0};        ///< Of those, epochs with one held station at the bar (no group).
    long long a_epochs_2{0};        ///< ... with two (no group).
    long long a_cold{0};            ///< Station-epochs route A saw at the bar in their first 600 s (not counted).
    long long a_tested{0};          ///< Epochs with a group by RAIM's ratio alone: its stations were asked for their misfit.
    long long a_fit{0};             ///< Station-epochs of those groups whose phases fit their own stated noise: left out.
    long long a_fit_groups{0};      ///< Of the tested epochs, those in which no group was left.
    long long a_groups{0};          ///< Route A groups (station_open_group_min stations or more, route D's included).
    int       a_group_max{0};       ///< The largest route A group.
    long long a_resolves{0};        ///< Route A re-solves that landed.
    long long a_failed{0};          ///< Route A re-solves that failed (undone; nothing opened).
    long long a_rows_edited{0};     ///< Rows route A's re-solves edited (block rows and weights).
    long long a_rewhiten{0};        ///< Opened stations' blocks whitened again in route A's re-solves.
    long long a_rewhiten_fail{0};   ///< ... whose whitening failed (the block's rows were left out of the re-solve).
    long long a_budget_left{0};     ///< Route A groups not acted on: the in-epoch step's re-solve budget was spent.
    long long b_sweeps{0};          ///< Epochs the screen was run in full on demand for route B.
    long long b_named{0};           ///< Stations beyond route A's group the on-demand screen named at the bar.
    long long c_sweeps{0};          ///< Sweeps route C read (outside route B's epochs).
    long long c_sweeps_1{0};        ///< Of those, sweeps with one held station at the bar (no group).
    long long c_sweeps_2{0};        ///< ... with two (no group).
    long long c_cold{0};            ///< Stations route C's sweeps saw at the bar in their first 600 s (not counted).
    long long c_under_floors{0};    ///< Stations route C's sweeps saw at the bar, held and past their guard, under the horizontal floor (not counted; opened without the restart when a group stood).
    long long c_groups{0};          ///< Route C groups.
    int       c_group_max{0};       ///< The largest route C group.
    long long c_scaled{0};          ///< Route C groups at the bar read against the sweep's own scale (station_open_route_c_scale).
    long long c_scaled_out{0};      ///< Of them, those that did not stand at it: nobody opened.
    double    c_scale_max{0.0};     ///< The largest scale of those sweeps.
    long long opened_a{0};          ///< Stations opened by route A.
    long long opened_b{0};          ///< ... by route B.
    long long opened_c{0};          ///< ... by route C, members of its group (restarted).
    long long opened_c_kept{0};     ///< ... by route C, at the bar under the horizontal floor (integers kept, no restart).
    long long refused_guard{0};     ///< Refusals: in the first 600 s.
    long long refused_floor{0};     ///< Refusals: the frame floor.
    long long refused_open{0};      ///< Refusals: already open.
    long long restarts{0};          ///< Stations route C restarted at PASS A (every arc latched).
    long long restart_arcs{0};      ///< Their arcs latched (cause station_open).
    long long rejoined{0};          ///< Openings ended by the stability test.
    long long closed_limit{0};      ///< Openings closed by the 2-hour limit (stations the response did not settle).
    long long closed_plant{0};      ///< Openings closed by an operator's plant taking the station out.
    long long closed_verdict{0};    ///< Openings closed by the station verdict taking the station out (after the shield's hour).
    long long opened_c_since{0};    ///< Stations opened by route C, members of its group, in the form since_event.
    long long since_openings{0};    ///< Openings that took the rule for arcs born since the event (routes B and C).
    long long since_arcs{0};        ///< Their arcs born since the event, latched at the opening's first epoch (cause station_open).
    long long since_holds{0};       ///< Holds at their stations decided since the event, released at the decision.
    long long d_epochs{0};          ///< Epochs route D read the stations' moves on (the slip test's values).
    double    d_expected{0.0};      ///< False openings their levels allow for (@c network.station_open_move_false_per_day).
    long long d_station_epochs{0};  ///< Their station-epochs.
    long long d_read{0};            ///< Of those, read as a move of the station.
    long long d_read_steps_out{0};  ///< ... of them, on the values without the satellites' own steps.
    /// Station-epochs with 3 or more arcs over their bars that no move explains, by cause.
    std::map<std::string, long long> d_unexplained;
    std::map<std::string, long long> d_refused;   ///< Moves read and not taken, by cause.
    long long opened_d{0};          ///< Stations opened by route D.
    long long opened_d_again{0};    ///< ... of them, while an opening stood.
    long long d_groups{0};          ///< Epochs with enough stations read as moved to open route B's window.
    long long d_arcs_kept{0};       ///< Arcs at opened stations over their bars by the move alone: not restarted.
    long long d_arcs_slipped{0};    ///< Arcs at opened stations over their bars after the move is taken out.
    long long d_refs_kept{0};       ///< References the detector's gate fired on that the move explains: not reset.
    long long d_refs_slipped{0};    ///< References that slipped on top of a move: reset.
    long long d_stop_chains{0};       ///< Chains read over stops of the network.
    long long d_stop_refs_known{0};   ///< ... whose reference changed over the stop, with what that moved them by put back.
    long long d_stop_chains_free{0};  ///< ... whose offset stayed free (the new reference was not there before the stop).
    // Neighbours read together over a stop (@c network.station_open_move_block).
    long long block_stops{0};       ///< Stops read.
    long long block_groups{0};      ///< Groups found beside the one at rest.
    std::map<std::string, long long> block_verdicts;   ///< ... by verdict (@ref PatchVerdict).
    long long block_named{0};       ///< Stations handed to route D.
    long long block_named_too{0};   ///< ... that route D had read by itself as well.
    long long block_opened{0};      ///< ... that it opened.
    std::map<std::string, long long> block_refused;    ///< ... that it did not, by cause (the frame's floor among them).
    // A smooth field read over a stop (@c network.station_open_move_field).
    std::map<std::string, long long> field_verdicts;   ///< Stops by verdict (@ref FieldVerdict, "not_dense" and "no_values" among them).
    std::map<std::string, long long> field_stations;   ///< Stations of the stops with a field, by verdict (@ref FieldStationVerdict).
    long long field_named{0};       ///< Stations handed to route D.
    long long field_named_too{0};   ///< ... that route D had read by itself as well.
    long long field_opened{0};      ///< ... that it opened.
    long long field_stood_back{0};  ///< Stops at which it named more stations than the frame's floor lets leave: nobody handed over.
    long long field_no_window{0};   ///< Stops at which its stations alone would have started route B's window.
    std::map<std::string, long long> field_refused;    ///< ... that it did not, by cause.
    // Stations opened about the places a field gives them (@c network.station_open_field_place; network/slip/StationMovePlace.hpp).
    long long place_stops{0};          ///< Stops with a field, their stations counted.
    long long place_acted{0};          ///< ... at which it acted.
    long long place_unconfirmed{0};    ///< ... at which a wide reading was not confirmed by the network: the field opened nobody.
    long long place_opened{0};         ///< Stations opened about a given place.
    long long place_opened_loose{0};   ///< ... about the old place at the response's opened sigmas (beside the field or alone).
    long long place_unread{0};         ///< ... the same, because they could not be read at the first epoch after the stop.
    long long place_held{0};           ///< Stops at which one station stayed held (@c network.station_open_field_place_hold_one).
    long long place_refused{0};        ///< ... not opened (in their first 600 s, or out by the station verdict).
    std::map<std::string, long long> place_judged;   ///< The judge's answers ("keep", "give_back", "ask_again", "undecided").
    long long place_overtaken{0};      ///< Readings that a new one overtook before the judge had decided.
    long long place_back{0};           ///< Stations that went back to their old places.
    long long place_back_unread{0};    ///< Of those, stations that had been opened over the stop without having been read.
    long long place_back_half{0};      ///< Of those, stations read while still open from an earlier stop, put back at the sigma they had then.
    long long place_rejoined{0};       ///< Openings about a given place that ended by the stability test: the station holds the frame again.
    long long place_back_rejoined{0};  ///< ... of stations that had gone back.
    long long place_rest_left{0};      ///< Stations opened for another reason, without a given place, that left the frame at a give-back.
    long long place_rest_waits{0};     ///< ... that were still open then and go on waiting outside it.
    long long place_rest_rejoined{0};  ///< ... of either, in the frame again (by the test or the limit).
    long long place_closed_limit{0};   ///< ... of either, closed by the limit.
    long long prom_checks{0};       ///< Epochs whose route A reading was compared with the post-fit pass's (no re-solve).
    long long prom_mismatch{0};     ///< Of those, epochs where a station's two prominences differ.
    double    prom_max_diff{0.0};   ///< The largest difference seen (0 expected).
};

/// The response's run state (a NetworkCarryState member): route B's window, route A's group, the prominence check.
struct StationOpenState {
    long long b_first_ep{-1};    ///< Route B's first epoch (route A's or D's; the loop-epoch index); -1: never opened.
    long long b_last_ep{-1};     ///< Route B's last epoch (inclusive).
    std::set<int> a_group;       ///< The stations at the bar in route A's groups of the open window, and in route D's.
    /// Route A's reading of this epoch (station -> prominence), for the comparison with the post-fit pass.
    std::map<int, double> a_prom;
    long long a_prom_ep{-1};     ///< The loop epoch of @ref a_prom.
    /// The epoch route A or D opened the window at (continuous GPS seconds): the event's epoch of route B's openings;
    /// -1 before the first.
    double    a_event_s{-1.0};
    Eigen::VectorXd a_prom_x;    ///< The shared solution route A read (kept within the in-epoch step only).
    bool      a_prom_final{false};   ///< The epoch's final solve is the one route A read.
    long long d_ep{-1};          ///< The last loop epoch route D opened a station at (-1: none).
    int       d_opened{0};       ///< The stations it opened there.
    int       d_by_field{0};     ///< ... of which read as one field over a stop.
    StationOpenCounters counters;

    /// @return True when the screen is run in full on demand at loop epoch @p loop_ep (route B's window).
    bool screenOnDemand(long long loop_ep) const {
        return b_first_ep >= 0 && loop_ep >= b_first_ep && loop_ep <= b_last_ep;
    }
};

/**
 * @brief Route A's decision on the epoch's solve (stage 13, the in-epoch step): the group rule on RAIM's prominence.
 *
 * A prominence is a ratio, a station's effect over the spread of all stations' effects.  Where nearly every row fits by
 * itself (the network has just given up its held integers, or half its stations came back from a gap) the spread goes to
 * nothing, and stations that fit well stand far over the bar.  So with @c network.station_misfit_test, where the ratio alone
 * makes a group, each of its stations is asked for its misfit, and one whose phases fit their own stated noise (@ref stationMisfitStands) neither counts nor
 * is opened.  At every other epoch nobody is asked.  An epoch at which they are is the event @c pos_open_misfit: every
 * station asked with its misfit, its redundancy and the bar it had to exceed, a star where it did.
 *
 * Writes nothing but the reading's counters and that event.  The caller re-solves with the decision's stations opened
 * (@c ws.we_culprits.pos_open) and calls @ref networkStationOpenRouteALanded when the re-solve lands.
 * @param run        The run (the knobs, the station table; the counters and the traces: written).
 * @param ep         The epoch (its clock and time).
 * @param prominence RAIM's station prominence on the epoch's solve (@ref networkRaimStationProminence).
 * @param misfit_of  The misfit of one station on that solve (@ref networkRaimStationMisfit).  Empty, or without the key:
 *                   the ratio alone decides.
 * @return The decision.
 */
StationOpenDecision networkStationOpenRouteA(NetworkRun& run, const NetworkEpoch& ep,
                                             const std::map<int, double>& prominence,
                                             const std::function<StationPhaseMisfit(int)>& misfit_of = {});

/**
 * @brief Route A's landing: each opened station's opening written at the epoch's time (the re-solve holds its
 *        variance step), its event, the refusals' events, route B's window opened.
 * @param run        The run (the station table, the traces, the state: written).
 * @param ep         The epoch (its clock and time, the slip test's latch for the events' counts).
 * @param d          Route A's decision.
 * @param stat       The statistic the decision read: RAIM's station prominence, or that of the test after a stop.
 * @param needed     From that test: station index -> the value it had to exceed.  Empty: the prominence's bar.
 * @param window     Whether route B's window opens (fewer than a group's stations opened by that test: false).
 */
void networkStationOpenRouteALanded(NetworkRun& run, const NetworkEpoch& ep, const StationOpenDecision& d,
                                    const std::map<int, double>& stat, const std::map<int, double>& needed = {},
                                    bool window = true);

/// Whether a set of stations can leave the coordinate frame together.
struct StationOpenFloorAsk {
    int asked{0};   ///< Those of the set that hold the frame and would be opened (past their first 600 s, not out).
    int may{0};     ///< How many the frame's floor lets leave (@ref stationOpenFrameBudget).
    /// @return Whether the floor would keep a part of them.
    bool over() const { return asked > may; }
};

/**
 * @brief Asks the frame's floor for a set of stations before anything is opened (@c network.station_open_move_field: a field that names
 *        more than may leave is not handed over).
 * @param ctx      The run context (the station table: read).
 * @param stations The roster.
 * @param set      Station indices.
 * @param now_s    The epoch (continuous GPS seconds).
 * @return How many would leave and how many may.
 */
StationOpenFloorAsk networkStationOpenFloorAsk(const NetworkRunContext& ctx, const std::vector<NetStation>& stations,
                                               const std::set<int>& set, double now_s);

/**
 * @brief Route D: the stations the slip test's values show to have moved since the epoch before are opened at this
 *        epoch, their integers kept (@c network.station_open_move).
 *
 * Called in PASS A, before any arc is restarted.  The guards are route A's (a station's first 600 s, the frame floor);
 * a standing opening is replaced by the new one, and a station the verdict has out is refused.
 * @param ctx      The run context (the station table, the response's state and counters: written).
 * @param stations The roster.
 * @param traces   The event trace (@c pos_open, route D).
 * @param time     The epoch's time (the event's).
 * @param now_s    The epoch (continuous GPS seconds).
 * @param moved    Station index -> the statistic of its move.
 * @param by_field Those of @p moved that were read as one field over a stop: they do not start route B's window.
 * @param places   Those opened about a new place, without asking the frame's floor; for the others the floor holds on the stations
 *                 that remain in the frame.  Null or empty: none.
 * @return The decision: the stations opened, and every other one of @p moved refused with its cause.
 */
StationOpenDecision networkStationOpenRouteD(NetworkRunContext& ctx, const std::vector<NetStation>& stations,
                                             NetworkRunTraces& traces, const GnssTime& time, double now_s,
                                             const std::map<int, double>& moved,
                                             const std::set<int>& by_field = {},
                                             const std::map<int, StationMovePlace>* places = nullptr);

/// The farthest back route C dates an event (s): the regular sweep's spacing.
inline constexpr double kStationOpenEventBackS = 300.0;

/**
 * @brief The event's epoch of an opening (continuous GPS seconds): the station's arcs born since it are born again
 *        and its holds decided since it released.
 * @param route          The route ('A', 'B' or 'C').
 * @param now_s          The decision's epoch.
 * @param a_event_s      Route A's epoch of the open window (route B's event).
 * @param screen_under_s The last sweep that read the station under the bar (-1: none).
 * @return Route B: @p a_event_s.  Route C: just after @p screen_under_s, and at most @ref kStationOpenEventBackS
 *         before @p now_s.  Route A: -1 (nothing to do).
 */
double stationOpenEventS(char route, double now_s, double a_event_s, double screen_under_s);

/**
 * @brief Whether the station verdict withholds its out edges from a station: the response is on and the station's
 *        opening by the response started (from the epoch it is written) less than an hour ago, whatever its state.
 *
 * An opening by configuration (network.station_position_sigma_by_station) is not the response's and shields nothing,
 * nor does an opening a plant closed (@ref stationOpenCloseByVerdict).
 * @param k     The run's knobs (the response's switch).
 * @param pc    The station's position record, or nullptr.
 * @param now_s The epoch (continuous GPS seconds).
 * @return True when the verdict takes the station out on none of its rules at @p now_s.
 */
bool stationOpenShields(const NetworkKnobs& k, const net::StationPositionCarry* pc, double now_s);

/**
 * @brief Whether the screen's estimate of a station's horizontal offset is past the moved floor (the horizontal part
 *        of @ref stationPastMovedFloors, the station return's adoption form): the size test a station at the
 *        screen's bar passes to count toward route C's group.
 * @param delta_enu The screen's estimate of the error in the held coordinate (m; east, north, up).
 * @return True when the horizontal part is over 2 cm (the up is not read).
 */
bool stationOpenPastFloor(const Eigen::Vector3d& delta_enu);

/**
 * @brief The screen's statistics of one reading of routes B and C: the stations swept with a reported statistic (not
 *        null geometry), and which of them are past the horizontal floor (@ref stationOpenPastFloor).
 * @param cg_hits    The screen's sweep of the epoch.
 * @param skip       Stations not read (route B: route A's group).
 * @param past_floor Written: the stations read whose horizontal offsets are past the floor.
 * @return Station roster index -> the screen's t.
 */
std::map<int, double> stationOpenScreenStats(const std::vector<CongruenceHit>& cg_hits, const std::set<int>& skip,
                                             std::set<int>& past_floor);

/**
 * @brief The station verdict took a station out (an operator's plant, or a rule after the shield's hour): its opening
 *        by the response, when it stands, is closed at @p now_s about the offsets carried now (as at a rejoin).
 *
 * A plant marks the opening @c closed_by_plant, so it shields nothing after, whether it stood or had ended.  A
 * standing opening closed is counted (@c closed_plant or @c closed_verdict, marked @c closed_by_verdict), with a
 * STATION_OPEN @c pos_open_closed event (cause @c plant or @c verdict); its pending latch is dropped.
 * @param run     The run (the station table, the traces, the response's counters: written).
 * @param time    The epoch's time (the event's).
 * @param station The station's roster index.
 * @param now_s   The epoch (continuous GPS seconds).
 * @param planted The out edge is an operator's plant.
 * @return True when a standing opening was closed.
 */
bool stationOpenCloseByVerdict(NetworkRun& run, const GnssTime& time, int station, double now_s, bool planted);

/**
 * @brief After the solve: route B on the on-demand screen, route C on a regular sweep, the rejoin's stability test,
 *        the 2-hour limit and the check of route A's prominence against the post-fit pass's.
 *
 * Runs after the congruence screen of the epoch (SB_FRAMEDIAG) and the carry harvest.  Openings by B and C take effect
 * just after the epoch's time.
 * @param run The run (the station table, the traces, the state: written).
 * @param ep  The epoch (the screen's sweep, the post-fit hand-off, the clock, the slip test's latch).
 */
void networkStationOpenAfterSolve(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report: groups and their sizes, openings by route, refusals by cause, re-solves landed and failed,
 *        the on-demand sweeps, the rejoins, the stations still open, the largest offset the pull is
 *        read about after an opening (or carried in a standing one) and its station.
 * @param v The run-end view.
 * @return 0 (this report does not set the exit code).
 */
int networkStationOpenRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
