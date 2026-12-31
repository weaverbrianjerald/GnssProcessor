#pragma once
/**
 * @file StationReturn.hpp
 * @brief The return of a station the verdict took out, after proof, at a position the network has
 *        learned itself (@c network.station_verdict_return).
 *
 * A station out (network/qc/StationVerdict.hpp) has no post-fit residuals, so the network's own
 * screens say nothing about it while it is out.  Its data are tested on their own instead: from the
 * first epoch its observations are withheld, a **station-user** processes them, a still user of the
 * network's own products (the built-in user's engine and configuration, the station's own RINEX
 * header, position process noise 0).  It is fed the station's observations as the network received
 * them (after the event injector, before the withhold), after the epoch's products are in the store.
 *
 * **Settled** (@ref StationUserRule), all five at one epoch:
 * (a) a lasting hold: held pairs at each of the last @ref StationUserRule::kHoldEpochs epochs;
 * (b) a stated sigma of at most @ref StationUserRule::kSigmaHM east and north and
 *     @ref StationUserRule::kSigmaUM up;
 * (c) the last @ref StationUserRule::kWindows window means (windows of
 *     @ref StationUserRule::kWindowEpochs epochs counted from the user's first solution) within
 *     @ref StationUserRule::kSpreadHM east and north and @ref StationUserRule::kSpreadUM up;
 * (d) the integer test: held pairs at every one of the last @ref StationUserRule::kIntegerEpochs
 *     epochs.  The fraction-refusal half of the design's test has no counterpart in the user's search
 *     and is not built (the run-end line says so);
 * (e) the variance test: over the same windows as (c), the station-user's between-satellite post-fit
 *     residuals against their stated sigma (the root of the row's measurement variance), code and
 *     phase apart: the mean of (residual / sigma)^2 at most @ref StationUserRule::kVarCodeMax and
 *     @ref StationUserRule::kVarPhaseMax.  A station whose data are noisier than its model does not
 *     settle.  The rows are the engine's per-satellite readout (@c RealTimeEngine::consumerSatRows,
 *     always armed on a station-user's engine; it changes nothing in its solve).  A kind with no
 *     between-satellite rows over the windows (an undifferenced user) is not tested (counted).
 *
 * **Moved or not.**  The offset is the settled position minus the held coordinate, both referred to
 * the antenna reference point.  The station has moved, and its settled position is adopted whole (its
 * up with it), when the horizontal offset exceeds @ref StationUserRule::kFloorHM and
 * @ref StationUserRule::kMovedSigmas stated sigmas.  An offset beyond the vertical floor
 * (@ref StationUserRule::kFloorUM and the same sigmas) with the horizontal inside its floor is never
 * adopted: the station returns at its held coordinate and the return is counted as antenna-like.  The
 * station-user's up is its weak component: at some field stations it settles centimetres off with a
 * stated sigma of 1 cm (9 cm at one Indian station on a day its coordinate was right to a few
 * millimetres), while a move worth adopting (an earthquake's) has a horizontal part.  A real move at
 * such a station is adopted with that station's error in its up.  The floors are about twice the
 * largest offset a healthy station's still user settled at on the field and the simulator.
 *
 * **The edges** (events of @c network.trace_topology with the station's identity, run-end counters):
 * - @c sta_adopted: moved (with @c network.station_verdict_question by the word of two proofs,
 *   network/qc/StationSecondProof.hpp); the held coordinate is replaced by the settled position
 *   (@ref moveStationHeldCoordinate), and the station returns;
 * - @c sta_returned: not moved; the station returns at its held coordinate;
 * - @c sta_unsettled: not settled @ref StationUserRule::kSettleLimitS after the out edge; the station
 *   stays out to the end of the run.  The event names the bars that failed at the last epoch with a
 *   solution and the variance ratios there (@ref stationUserBarsText).
 * - @c sta_back: the return time of a station planted out with one ("STATION@out@back" of
 *   @c network.station_verdict_plant).  Until then it is out by the operator's word: no station-user, so no
 *   return, and no settle limit (@ref stationPlantedBackWaits); from then on it is under proof as any station
 *   out, with its full settle limit (@ref stationPlantedBackStartProof).
 * Besides: @c sta_user_started (a station-user made, or its engine failed) and, measure only, @c sta_user_signals (the
 * signals its engine has taken, at the proof's first epoch), @c sta_antenna_like (an up-only offset not adopted) and
 * @c sta_user_window (a closed window's ratios, the last windows' and the failed bars).
 *
 * **The adoption in the station's record.**  At an adoption the station's verdict record
 * (@c net::StationVerdictRecord, the station table) is written at the epoch of the move: @c adoptions
 * counts it, @c adopted_s is its time, @c adopted_shift_ecef the move of the held coordinate and
 * @c adopted_sigma_enu the station-user's stated sigma at the settle.  No reader compares the count: the
 * position prior learns of every return, adopted or not, through the re-birth at the cold entry (below).
 * The move itself goes through @ref moveStationHeldCoordinate.
 * A return is cold: at the next epoch the station's observations enter and its carries and chain
 * memory are dropped (@ref networkStationVerdictColdReturn), so its states are born loose, and with
 * the position prior on its position is born again at 0 about the coordinate it comes back at, at
 * the station-user's stated sigma (@c return_sigma_enu of the record, written at both edges;
 * network/carry/StationPositionPrior.hpp, networkStationPositionRebirth); the
 * verdict's guard starts again, and the station is not elected datum receiver for
 * @ref StationUserRule::kRootBarS.  A station out for the third time stays out to the end
 * (@c sta_unstable, network/qc/StationVerdict.cpp).  The adopted coordinates are written at the run
 * end to @c station_adopted.csv beside the products.
 *
 * The station-users are run state, not snapshot state: a proof under way starts again after a warm
 * resume.  With @c network.station_verdict_retry a station out for good is proven again after a wait
 * (network/qc/StationWayBack.hpp).  Three additions with their own keys are in network/qc/StationReturnChecks.hpp: the up
 * check of a settled proof, the proof that goes on once past its settle limit, and the place test, without which a
 * settled proof alone moves a station (@c network.station_verdict_place_test).  Default off: build 1 of the
 * verdict (a station out stays out) to the byte.
 */

#include <Eigen/Dense>

#include <cstdint>
#include <deque>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct NetworkSolutionEpoch;   // products/NetworkProductEmitter.hpp
struct NetStation;             // network/driver/RunTypes.hpp
class GnssConfig;
class LogManager;
class RealTimeEngine;
struct RinexObservation;
struct GnssTime;          // math/TimeUtils.hpp
struct ConsumerSatRow;   // realtime/ConsumerSatTrace.hpp
namespace net { struct StationVerdictRecord; }   // network/state/Entities.hpp

/// The proof's numbers (gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md section 16.7, L2, L3, L5, L6).
struct StationUserRule {
    static constexpr int    kHoldEpochs = 20;        ///< (a) Held pairs at each of this many last epochs (10 minutes at 30 s).
    static constexpr int    kIntegerEpochs = 60;     ///< (d) Held pairs at every one of this many last epochs (30 minutes at 30 s).
    static constexpr double kSigmaHM = 0.003;        ///< (b) Stated sigma east and north at most this (m).
    static constexpr double kSigmaUM = 0.010;        ///< (b) Stated sigma up at most this (m).
    static constexpr int    kWindowEpochs = 10;      ///< (c) Epochs of a window (5 minutes at 30 s).
    static constexpr int    kWindows = 6;            ///< (c) Windows compared (30 minutes).
    static constexpr double kSpreadHM = 0.005;       ///< (c) Spread of the window means east and north at most this (m).
    static constexpr double kSpreadUM = 0.020;       ///< (c) Spread of the window means up at most this (m).
    static constexpr double kFloorHM = 0.020;        ///< Moved: horizontal offset over this (m).
    static constexpr double kFloorUM = 0.040;        ///< Moved: vertical offset over this (m).
    static constexpr double kMovedSigmas = 3.0;      ///< Moved: and the offset over this many stated sigmas.
    static constexpr double kSettleLimitS = 10800.0; ///< Not settled this long after the out edge: out to the end (s).
    static constexpr double kRootBarS = 3600.0;      ///< A returned station is not elected datum receiver for this long (s).
    static constexpr int    kUnstableOutEdges = 3;   ///< Out this often in the run (retry on: 7 days): out to the end.
    /// (e) The code rows' mean of (post-fit residual / stated sigma)^2 over the windows at most this.  Set from
    /// the data (2026-12-18, a measurement engine with the bar open): the largest value of seven healthy proofs
    /// (three on the simulator, four on 2026 day 146) is 1.10, the smallest of the tenfold-noise fault (d) 9.25;
    /// the bound is their geometric middle, rounded.
    static constexpr double kVarCodeMax = 3.0;
    /// (e) The phase rows' mean of (post-fit residual / stated sigma)^2 over the windows at most this.  From the
    /// same runs: the largest healthy value 0.297 (GAMB00PYF on day 146), the smallest of d 0.489; their
    /// geometric middle.  The margin is a factor of 1.28 each way, from four field stations of one day.
    static constexpr double kVarPhaseMax = 0.38;
};

/// The settle test's bars, as bits of @ref StationUserProof::fail.
enum StationUserBar : std::uint32_t {
    kStationUserBarHold = 1u,       ///< (a) a lasting hold.
    kStationUserBarSigma = 2u,      ///< (b) the stated sigma.
    kStationUserBarSteady = 4u,     ///< (c) the spread of the window means (or fewer complete windows).
    kStationUserBarIntegers = 8u,   ///< (d) held pairs at every epoch of the integer test.
    kStationUserBarVariance = 16u,  ///< (e) the variance ratios (or fewer complete windows).
    kStationUserBarStill = 64u,     ///< Settled away from the held place, or far from it, while the estimate still moves by more than it states (network/qc/StationSecondProof.hpp).
    kStationUserBarPlace = 32u,     ///< Settled past the floors of "moved" and not proven by the place test (network.station_verdict_place_test).
};

/**
 * @brief The bars of a mask, by name.
 * @param fail The bars (@ref StationUserBar bits).
 * @return "hold,sigma,steady,integers,variance,place,still" in that order for the bits set; "none" for 0.
 */
std::string stationUserBarsText(std::uint32_t fail);

/// One epoch of a station-user's solution, as the proof reads it.
struct StationUserEpoch {
    Eigen::Vector3d offset_enu{Eigen::Vector3d::Zero()};   ///< Its position minus the held coordinate, east, north, up (m).
    Eigen::Vector3d sigma_enu{Eigen::Vector3d::Zero()};    ///< Its stated sigma, east, north, up (m).
    bool            held = false;                          ///< Its search held at least one pair at this epoch.
    double          code_z2 = 0.0;    ///< Its between-satellite code rows: the sum of (post-fit residual / stated sigma)^2.
    long long       code_n = 0;       ///< Those rows.
    double          phase_z2 = 0.0;   ///< Its between-satellite phase rows: the sum of (post-fit residual / stated sigma)^2.
    long long       phase_n = 0;      ///< Those rows.
};

/// One window's sums of the variance test.
struct StationUserVarWindow {
    double    code_z2 = 0.0;    ///< Sum of the code rows' (residual / sigma)^2.
    long long code_n = 0;       ///< Code rows.
    double    phase_z2 = 0.0;   ///< Sum of the phase rows' (residual / sigma)^2.
    long long phase_n = 0;      ///< Phase rows.
};

/// Where a receiver stood at the close of a window, its integers held.
struct StationUserMark {
    Eigen::Vector3d offset_enu{Eigen::Vector3d::Zero()};   ///< Its offset then (m).
    double          sigma_across = 0.0;                    ///< Its stated sigma then, the larger of east and north (m).
};

/// The proof's running state: pure arithmetic on the station-user's epochs.
struct StationUserProof {
    long long epochs = 0;     ///< Epochs with a solution.
    int       held_run = 0;   ///< Consecutive epochs with held pairs, ending at the last.
    int       window_n = 0;   ///< Epochs in the open window.
    Eigen::Vector3d window_sum{Eigen::Vector3d::Zero()};   ///< Their offsets' sum.
    std::deque<Eigen::Vector3d> window_means;              ///< The last complete windows' mean offsets (at most kWindows).
    StationUserVarWindow window_var;                       ///< The open window's sums of the variance test.
    std::deque<StationUserVarWindow> window_vars;          ///< The last complete windows' sums (at most kWindows).
    double    var_code = std::numeric_limits<double>::quiet_NaN();    ///< Code ratio over the last complete windows (NaN: fewer than kWindows, or no code row).
    double    var_phase = std::numeric_limits<double>::quiet_NaN();   ///< Phase ratio over them (NaN likewise).
    std::deque<StationUserMark> marks;                     ///< The last window closes with integers held at each since (at most kWindows + 1, half an hour): what a word is read against (network/qc/StationSecondProof.hpp).
    double    code_worst = 0.0;                            ///< The largest closed window's code ratio above 1, in its own sigmas, (ratio - 1) sqrt(rows / 2); measured only.
    bool      window_closed = false;                       ///< The last step closed a window (its sums are window_vars.back()).
    std::uint32_t fail = 0;                                ///< The bars that failed at the last epoch (@ref StationUserBar).
    long long var_untested = 0;                            ///< Epochs whose variance bar had a kind with no row over the windows (that kind not tested).
    bool      settled = false;                             ///< All five bars held at the last epoch.
    StationUserEpoch at;                                   ///< The epoch it settled at.
    Eigen::Vector3d last_sigma_enu{Eigen::Vector3d::Zero()};   ///< The stated sigma at the last epoch (east, north, up; m).
};

/**
 * @brief One epoch's sums of the variance test from the station-user's per-satellite readout: every
 *        between-satellite code and phase row with a stated sigma above zero.
 * @param rows The engine's rows of the epoch (@c RealTimeEngine::consumerSatRows).
 * @param e    The epoch (written: code_z2, code_n, phase_z2, phase_n).
 */
void stationUserVarianceOfRows(const std::vector<ConsumerSatRow>& rows, StationUserEpoch& e);

/**
 * @brief Step the proof by one epoch with a solution.
 * @param p The proof (written).
 * @param e The epoch.
 * @return True when all five bars hold at this epoch (the proof is then settled).
 */
bool stationUserProofStep(StationUserProof& p, const StationUserEpoch& e);

/// Which of the return's floors of "moved" an offset is beyond.
struct StationMovedFloors {
    bool horizontal = false;   ///< The horizontal offset exceeds @ref StationUserRule::kFloorHM.
    bool vertical = false;     ///< The vertical offset exceeds @ref StationUserRule::kFloorUM.
    /// @return Beyond either floor.
    bool any() const { return horizontal || vertical; }
};

/**
 * @brief The floors of "moved" (@ref StationUserRule::kFloorHM, @ref StationUserRule::kFloorUM): the one
 *        definition of an offset large enough to be a move, read by the return's test
 *        (@ref stationUserMoveOf: the horizontal part required), by the station verdict's pull
 *        (network.station_verdict_pull: either part) and by the earthquake response's route C (the horizontal part).
 * @param horizontal_m The horizontal offset (m, not negative).
 * @param vertical_m   The vertical offset, its magnitude (m).
 * @return Which floors the offset is beyond (strictly).
 */
StationMovedFloors stationPastMovedFloors(double horizontal_m, double vertical_m);

/// What the return reads from a station-user's settled offset (@ref stationUserMoveOf).
struct StationUserMove {
    bool adopt = false;     ///< A horizontal move: beyond @ref StationUserRule::kFloorHM and kMovedSigmas sigmas; adopted whole.
    bool up_only = false;   ///< Not adopted: the horizontal inside its floor, the up beyond kFloorUM and kMovedSigmas sigmas (antenna-like).
};

/**
 * @brief The return's reading of a settled offset: adopted only with a horizontal move (the floors of
 *        @ref stationPastMovedFloors, horizontal part required, and the stated sigma); an up-only offset
 *        is reported, never adopted.
 * @param offset_enu The settled offset, east, north, up (m).
 * @param sigma_enu  Its stated sigma (m).
 * @return The reading.
 */
StationUserMove stationUserMoveOf(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu);

/**
 * @brief How the RETURNED report line names a settled offset returned at the held coordinate: under the floors of
 *        moved; an up-only offset (antenna-like, @ref StationUserMove::up_only); or beyond a floor but within its
 *        stated sigmas.
 * @param offset_enu The settled offset, east, north, up (m).
 * @param sigma_enu  Its stated sigma (m).
 * @return The words, without a leading or a closing mark.
 */
std::string stationReturnedOffsetText(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu);

/**
 * @brief Whether a station out under proof has reached the settle limit: @ref StationUserRule::kSettleLimitS after
 *        its out edge, both in continuous GPS seconds, so that the limit holds across the week's roll, less the
 *        network-wide gaps since the out edge (@c gap_s: each a start for the verdict, not the station-user's time).
 *        With the way back armed (network.station_verdict_retry) the limit counts from the station-user's start
 *        instead: a retry's, or a proof started again after a warm resume; no limit before one has started.
 * @param rec             The station's verdict record (its out edge, its station-user's start).
 * @param now_s           The epoch (continuous GPS seconds).
 * @param from_user_start Count from the station-user's start (the way back armed).
 * @param extended_s      The proof's extension (s; @ref StationUser::extended_s), added to the limit.
 * @return True at and after the limit.
 */
bool stationUserSettleLimitReached(const net::StationVerdictRecord& rec, double now_s, bool from_user_start = false,
                                   double extended_s = 0.0);

/**
 * @brief Whether a planted verdict's return time has come ("STATION@out@back"), half a second early counting.
 * @param rec   The station's verdict record (planted, its return time in continuous GPS seconds).
 * @param now_s The epoch (continuous GPS seconds).
 * @return True when the station was planted out with a return time and the epoch is at it or after it.
 */
bool stationPlantedBackDue(const net::StationVerdictRecord& rec, double now_s);

/**
 * @brief Whether a station out waits for its planted return time ("STATION@out@back"): it is out by the operator's
 *        word, so it has no station-user, cannot return through a proof and has no settle limit until that time.
 * @param rec   The station's verdict record.
 * @param now_s The epoch (continuous GPS seconds).
 * @return True before the return time of a station planted out with one.
 */
bool stationPlantedBackWaits(const net::StationVerdictRecord& rec, double now_s);

/**
 * @brief The planted return time has come: the station is under proof from here, as any station out (the return's step
 *        starts its station-user at the first epoch with data), its settle limit counted from this epoch.
 * @param rec   The station's verdict record (written: the plant and its return time cleared, the time out so far not
 *              counted by the settle limit).
 * @param now_s The epoch (continuous GPS seconds).
 */
void stationPlantedBackStartProof(net::StationVerdictRecord& rec, double now_s);

/// One station's still user while it is out.
struct StationUser {
    StationUser();
    ~StationUser();
    StationUser(const StationUser&) = delete;
    StationUser& operator=(const StationUser&) = delete;
    std::unique_ptr<GnssConfig>     config;   ///< The engine's configuration (address-pinned: the engine holds a reference).
    std::unique_ptr<RealTimeEngine> engine;   ///< The user engine; null when its initialization failed.
    Eigen::Vector3d held_arp{Eigen::Vector3d::Zero()};   ///< The place its offsets are read from, at the antenna reference point (ECEF, m): the held coordinate, moved on by @ref place_enu.
    Eigen::Vector3d place_enu{Eigen::Vector3d::Zero()};         ///< A question's receiver: how far from the held coordinate the network carries the station (east, north, up; m); 0 unless it was opened (@ref stationUserMeasureFrom).
    Eigen::Vector3d place_sigma_enu{Eigen::Vector3d::Zero()};   ///< And the sigma the network states of it (m).
    double          start_s = -1.0;           ///< Its first epoch (continuous GPS seconds).
    double          extended_s = 0.0;         ///< Its proof's extension past the settle limit (s; 0: none given; network.station_verdict_extend_s, or a question's proof that holds its integers: network/qc/StationQuestion.hpp).
    double          last_epoch_s = -1.0;      ///< Its last epoch with a solution (continuous GPS seconds; -1: none).
    bool            from_question = false;    ///< It was begun where a question's answer took its station out, or as a second proof: it has the question's one extension (network/qc/StationQuestion.hpp).
    std::string     signals_named;            ///< The signals its last sta_user_signals row named.
    StationUserProof proof;                   ///< The settle test.
    long long       place_tests = 0;          ///< Place tests read (network.station_verdict_place_test).
    long long       place_next_epoch = 0;     ///< The proof's epoch from which the next one may be read.
    double          place_chance = 1.0;       ///< The last one's chance.
    bool            elsewhere = false;        ///< A question's proof: settled at another place that is not taken, said once (network/qc/StationQuestion.hpp).
    long long       near_epoch = -1;          ///< A question's proof: its epoch since which it has stood 2 to 4 cm off without a break (-1: it does not; network/qc/StationSecondProof.hpp).
};

/**
 * @brief Reads a receiver's offsets from the place where the network carries its station: every offset the proof keeps is moved
 *        along, so its windows and marks say what the receiver did and nothing of the network's estimate.
 * @param u         The receiver (written).
 * @param place_enu That place, from the held coordinate (east, north, up; m).
 * @param sigma_enu The sigma the network states of it (m).
 */
void stationUserMeasureFrom(StationUser& u, const Eigen::Vector3d& place_enu, const Eigen::Vector3d& sigma_enu);

/// The run's station-users, by roster index, and what they need to be made.
struct StationUserSet {
    LogManager* log_manager = nullptr;        ///< The application's logging manager (set by networkStationUsersArm).
    std::filesystem::path csv_path;           ///< The run end's station_adopted.csv: beside the product file, else in the log directory.
    std::map<int, std::unique_ptr<StationUser>> users;   ///< One per station out under proof.
    std::map<int, std::unique_ptr<StationUser>> asked;   ///< One per station with a question, which stays in (network/qc/StationAsk.hpp).
};

/**
 * @brief Makes a station's own receiver of the network's products: the built-in user's engine and configuration with the
 *        station's RINEX header.
 * @param run   The run (its configuration, its product store).
 * @param sta   The station.
 * @param now_s Its first epoch (continuous GPS seconds).
 * @param still One position for the whole proof (the return); false: a new position at every epoch, whose stated sigma is
 *              what one epoch knows (network/qc/StationAsk.hpp).
 * @return The receiver; its engine is null when the initialization failed.
 */
std::unique_ptr<StationUser> makeStationUser(NetworkRun& run, const NetStation& sta, double now_s, bool still = true);

/**
 * @brief Steps a station's own receiver by one epoch.
 * @param u   The receiver (written).
 * @param obs The station's observations.
 * @param sol The epoch's products.
 * @return Its solution against the held coordinate; nothing without an engine or a solution.
 */
std::optional<StationUserEpoch> stationUserEpoch(StationUser& u, const std::vector<RinexObservation>& obs,
                                                 const NetworkSolutionEpoch& sol);

/// The observations the verdict's withhold took out of an epoch, by station name.
using StationVerdictWithheld = std::map<std::string, std::vector<RinexObservation>>;

/**
 * @brief Arms the station-users before the first epoch: keeps the logging manager their engines need.
 *        Setup builder, called once from Application::runNetwork; inert unless
 *        @c network.station_verdict_return.
 * @param run         The run (written: run.setup.station_users: the logging manager and the CSV's path).
 * @param log_manager The application's logging manager.
 */
void networkStationUsersArm(NetworkRun& run, LogManager& log_manager);

/// A place that is adopted.
struct StationAdoptedPlace {
    Eigen::Vector3d arp;          ///< Antenna reference point (ECEF, m).
    Eigen::Vector3d offset_enu;   ///< Its offset from the held place (east, north, up; m).
    Eigen::Vector3d sigma_enu;    ///< The stated sigma of the proof that gave it (m).
};

/**
 * @brief Adopts the position a station's still receiver settled at: the held coordinate replaced
 *        (@ref moveStationHeldCoordinate), the adoption written into the station's record, the counters, the report and
 *        the event @c sta_adopted.  The station's return (@c stationVerdictReturned) is the caller's.
 * @param run     The run (written: the station's held coordinate, the counters, the traces).
 * @param time    The epoch.
 * @param si      The station's roster index.
 * @param rec     Its verdict record (written: the adoption).
 * @param u       Its receiver, settled or agreeing at this epoch.
 * @param place   The place: the receiver's own, or the first proof's where the second agreed before it had settled.
 * @param minutes Minutes since the receiver's start, for the report.
 * @param words   What the caller adds to the event (starting with ';', or empty).
 */
void stationReturnAdopt(NetworkRun& run, const GnssTime& time, int si, net::StationVerdictRecord& rec, const StationUser& u,
                        const StationAdoptedPlace& place, double minutes, const std::string& words);

/**
 * @brief The return at one epoch: every station out under proof steps its station-user with the
 *        observations the withhold took out of this epoch, and each one that settles returns (at its
 *        held coordinate, or adopted at the settled position); a station not settled
 *        @ref StationUserRule::kSettleLimitS after its out edge stays out to the end.  Runs after the
 *        epoch's products are in the store and before the verdict reads the epoch.  Gated on
 *        @c ctx.knobs.station_verdict_return.
 * @param run      The run: the station table (written: each station's verdict), the stations' held
 *                 coordinates (written at an adoption), the station-users, the counters, the traces.
 * @param ep       The epoch, read: se, prep.sol.
 * @param withheld The observations the withhold took out of this epoch.
 */
void networkStationReturn(NetworkRun& run, const NetworkEpoch& ep, const StationVerdictWithheld& withheld);

/**
 * @brief The cold entry of a returned station, at the epoch after its return: its carries and the
 *        chain's memory of it dropped (networkStationColdDrop), so its states are born loose and its
 *        edges are elected as first sightings.  Runs where the cold entry of a refused station runs,
 *        before the chain's election.  With the position prior on, the station's position is born
 *        again here (networkStationPositionRebirth) at the record's @c return_sigma_enu.  Gated on
 *        @c ctx.knobs.station_verdict_return.
 * @param run The run: the entity tables (written: all).
 * @param ep  The epoch (its time, for the position prior's re-birth).
 */
void networkStationVerdictColdReturn(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end readout of the return (standing invariant 4): the station-users, the edges, the cold
 *        entries; and @c station_adopted.csv beside the products (a header only when nothing was adopted).
 * @param v The run-end view.
 * @return 0.
 */
int networkStationReturnRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
