#pragma once
/**
 * @file StationPositionPrior.hpp
 * @brief The stochastic constraint on the station positions (network.station_position_prior):
 *        each station's east, north and up offsets about its roster coordinate, carried in the
 *        station's whitened block, and the no-net-translation condition that holds the frame.
 *
 * Without the prior every coordinate is held: a coordinate error of a few centimetres has
 * nowhere to go but the station's floats, its clock and its atmosphere, and a hold decided while
 * the floats carry it is a wrong hold (the 2024 reference file holds 9 stations 2 to 6 cm off
 * the IGS daily solutions; three of the five stations whose holds the post-fit phase contradicts
 * are among them).  With the prior each station's coordinate slots become local columns, rotated
 * to east, north and up, born at 0 (the roster coordinate) under the birth sigmas and carried in
 * the station's block like every other station-local carry, so the offset is learned once and
 * kept, and the floats stop absorbing it.  The geometry is evaluated at the held coordinate (the roster's until
 * moveStationHeldCoordinate moves it); the offset is linear and never moves the point the rows are linearized at.
 *
 * The pieces, in the epoch's order:
 *   1. The split (network/assembly/StationSplit.cpp) makes the three slots EstimatedLocal (up
 *      only with a birth sigma above 0) and rotates their entries to east, north and up.
 *   2. Carry step `rx_position_block` (@ref networkStationPositionBlockCols) pushes each axis
 *      with a carried offset into the block, at its carried value and variance plus q times the
 *      gap.  A position outlives a data gap: there is no horizon.
 *   3. The block (network/carry/Coupling.cpp) folds them; on a block that is not positive
 *      definite each takes the scalar coupling row.  The fold is recorded per axis.
 *   4. Build step `rx_position_rows` (@ref networkStationPositionRows) records the station's
 *      position columns for the harvest and writes one row on each axis that folded nothing: the
 *      birth row (0 at the birth sigma) where no carry exists, else the backstop row (the carried
 *      offset at its variance, without its cross terms).  A station listed in
 *      network.station_position_sigma_by_station is born at its own sigmas
 *      (@ref stationPositionBirthSigma).  A listed station with a start time ("from_tow") is
 *      opened at the first epoch at or after it: each carried axis's variance grows once by the
 *      own sigma squared (@ref stationPositionOpeningVar), in the block column and in the
 *      backstop row alike.
 *      **A return from a gap** (an axis whose carry missed the network's last harvest of a
 *      position, @ref stationPositionReturning) is not pushed into the block at step 2: it enters
 *      here as the backstop row, the offset it had at
 *      min(carried variance + q gap, birth sigma squared).  No coupling row reaches it, so the
 *      marginalization of the coupling carry cannot widen the position at the return, and its
 *      sigma after the return is at most its birth sigma.  The cross terms with the station's other
 *      carried states are dropped at that epoch only.
 *   5. The harvest (@ref networkHarvestRxPosition) stashes each axis's posterior with its border
 *      regression and its row of the station's harvest block, then applies the frame condition:
 *      the mean change, in ECEF, of the stations carried before this harvest is removed from
 *      every station harvested now (network.station_position_frame "rate_nnt").  The roster's
 *      mean stays the frame, and a station leaving or joining steps nothing.  A station that is open (by its own
 *      entry or by the earthquake response, @ref stationPositionIsOpen) or re-born is not in the frame set: its
 *      learning moves the others not at all, and the mean is still removed from it.  Each axis opened at an
 *      entry's start time is counted and the station's opening is recorded for the run end.
 *   6. The trace (@ref networkStationPositionTrace, network_station_position.csv, every 10
 *      epochs) and the run-end report (@ref networkStationPositionRunEnd).
 *
 * **The re-birth** (@ref networkStationPositionRebirth), the prior's re-coupling edge at the
 * station verdict's return (network.station_verdict_return): at the cold entry of a station the
 * verdict returned (adopted at its settled position or returned at its held coordinate), its three
 * entries are dropped and its birth sigma becomes the station-user's stated sigma at the settle
 * (@ref stationPositionStationBirthSigma), so the offset is born again at 0 about the coordinate the
 * station comes back at.  It is out of the frame set from then to the end of the run (the rejoin
 * rule of the specification, section 11.2, is not built).  The hook is the cold entry, never the
 * move of the held coordinate (moveStationHeldCoordinate), which the event injector's station_step
 * also calls: an injected jump re-births nothing.
 *
 * Not built: the snapshot record (the carry is ColdStart: a warm resume rebirths every station at its held
 * coordinate), a rejoin for a station re-born or open by its own entry, and the innovation test.
 *
 * Off (the default): the split pins the slots, every step, the harvest, the observer and the
 * report return at once, and the run is byte-identical.
 */

#include <Eigen/Dense>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;               // network/driver/Run.hpp
struct NetworkEpoch;             // network/driver/Epoch.hpp
struct NetworkRunContext;        // network/state/RunContext.hpp
struct NetworkKnobs;             // network/state/RunContext.hpp
struct NetworkStationPositionSigma;   // config/NetworkConfigTypes.hpp
struct NetworkRunEndView;        // network/runend/RunEnd.hpp
namespace net { struct StationPositionCarry; }   // network/state/Entities.hpp
struct StationAssembly;          // network/driver/RunTypes.hpp
struct LocalCarry;               // network/driver/RunTypes.hpp
struct PlBlockRaw;               // network/driver/RunTypes.hpp
struct StationBuild;             // network/assembly/StationBuild.hpp
struct StationCarryFrame;        // network/assembly/StationBuild.hpp
struct HarvestBorder;            // network/carry/LocalCarryHarvest.hpp
struct StationHarvestBlock;      // network/carry/LocalCarryHarvest.hpp
enum class StationStep : std::uint8_t;   // network/assembly/StationBuild.hpp

/// The run's counters of the station position prior (a base of NetworkServiceCounters).
struct StationPositionCounters {
    long long n_pos_birth_rows{0};       ///< Birth rows (0 at the birth sigma), axes with no carry.
    long long n_pos_own_birth_rows{0};   ///< Of those, rows of a station open then (its own entry or the earthquake response).
    long long n_pos_backstop_rows{0};    ///< Backstop rows (the carried offset), axes whose carry did not fold.
    long long n_pos_block_cols{0};       ///< Position columns folded as rows of the whitened block.
    long long n_pos_fallback_rows{0};    ///< Position columns folded by the scalar coupling row (block not positive definite).
    long long n_pos_not_folded{0};       ///< Position columns pushed to a block that was not positive definite.
    long long n_pos_stash{0};            ///< Axis entries harvested.
    long long n_pos_stash_fail{0};       ///< Axis harvests refused (non-finite value or variance): the axis is born again.
    long long n_pos_frame_epochs{0};     ///< Harvests at which the frame condition removed a mean (two or more stations in the frame set).
    long long n_pos_frame_over_01mm{0};  ///< Of those, harvests whose removed mean exceeded 0.1 mm.
    double    pos_frame_max_m{0.0};      ///< The largest removed mean (m, ECEF norm).
    std::vector<double> pos_frame_removed_m;   ///< Every removed mean (m, ECEF norm), for the median.
    long long n_pos_trace_rows{0};       ///< Rows written to network_station_position.csv.
    long long n_pos_open_axes{0};        ///< Carried axes whose variance grew by the own sigma at a start time (harvests).
    std::vector<std::string> pos_open_events;   ///< One line per station opened at a start time: the station, the epoch, the axes.
    long long n_pos_return_rows{0};      ///< Return rows: carried axes back from a gap, entered as the backstop row.
    long long n_pos_return_capped{0};    ///< Of those, rows whose variance was capped at the birth sigma squared.
    long long n_pos_gap_returns{0};      ///< Harvests of a station back from a gap (the return's re-coupling edge, harvested).
    double    pos_gap_return_ratio_max{0.0};   ///< The largest carried sigma after such a harvest over the birth sigma (any axis).
    std::string pos_gap_return_ratio_sta;      ///< Its station and axis.
    long long n_pos_rebirths{0};         ///< Re-births at the station verdict's return (stations).
    std::vector<std::string> pos_rebirth_events;   ///< One line per re-birth: the station, the epoch, the sigmas.
};

/**
 * @brief The mean change of a set of carried positions, in ECEF: the translation the frame
 *        condition removes.
 * @param d_ecef Each frame station's change of its carried position since the last harvest
 *               (ECEF, m).
 * @return The mean of @p d_ecef; zero for fewer than two stations (one station alone defines no
 *         common mode to remove: its change is its own).
 */
Eigen::Vector3d stationPositionFrameMean(const std::vector<Eigen::Vector3d>& d_ecef);

/**
 * @brief The east, north and up of an ECEF vector at a station, as the split rotates the rows.
 * @param d_ecef   The vector (ECEF, m).
 * @param ecef_sta The station's coordinate (ECEF, m).
 * @return R^T d_ecef, with R the ENU-to-ECEF rotation at the station's latitude and longitude.
 */
Eigen::Vector3d stationPositionEnuOf(const Eigen::Vector3d& d_ecef, const Eigen::Vector3d& ecef_sta);

/**
 * @brief A station's own birth sigmas (network.station_position_sigma_by_station), when it is
 *        listed: a station opened so that the data can move its coordinate.
 * @param k       The run's knobs (empty list with the prior off).
 * @param station The station's name.
 * @return The station's entry; nullptr when it is not listed.
 */
const NetworkStationPositionSigma* stationPositionOwnSigma(const NetworkKnobs& k, const std::string& station);

/**
 * @brief The time at which a listed station is opened (continuous GPS seconds): its start time
 *        ("from_tow") in the GPS week of the run's first epoch (@c k.pos_run_start_s).
 *
 * Like network.inject's events, the start time is a second of the week of the run's first epoch,
 * read once: the opening time is continuous seconds from there, so a station opened stays open
 * across the week's roll.  A start time before the run's first epoch in its week opens the
 * station from the start.  Without the run's first epoch (knobs built without it, as in the unit
 * tests) the week is that of @p now_s.
 * @param k     The run's knobs (the run's first epoch).
 * @param e     The station's entry.
 * @param now_s The epoch's time (continuous GPS seconds).
 * @return The opening time (continuous GPS seconds); minus infinity without a start time or with
 *         one before the run's first epoch (the station is open from the run's first epoch).
 */
double stationPositionOpenTimeS(const NetworkKnobs& k, const NetworkStationPositionSigma& e, double now_s);

/**
 * @brief A listed station's entry when it is open at @p now_s: listed without a start time, or
 *        listed with one that @p now_s has reached (within a quarter second).
 * @param k       The run's knobs.
 * @param station The station's name.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return The station's entry; nullptr when it is not listed or not open yet.
 */
const NetworkStationPositionSigma* stationPositionOpened(const NetworkKnobs& k, const std::string& station,
                                                         double now_s);

/**
 * @brief The birth sigma of one axis at one station (m): the station's own when it is open
 *        (@ref stationPositionOpened), else the network's (network.station_position_sigma_h_m,
 *        network.station_position_sigma_u_m).
 * @param k       The run's knobs.
 * @param station The station's name.
 * @param axis    0 east, 1 north, 2 up.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return The sigma (m).
 */
double stationPositionBirthSigma(const NetworkKnobs& k, const std::string& station, int axis, double now_s);

/**
 * @brief The variance an opening adds to one carried axis (m^2): the own sigma squared when the
 *        station has a start time that falls after the carry's last harvest and is reached at
 *        @p now_s, else 0.  The step happens once: the next harvest stamps the carry after it.
 * @param k           The run's knobs.
 * @param station     The station's name.
 * @param axis        0 east, 1 north, 2 up.
 * @param last_seen_s The carry's last harvest (continuous GPS seconds).
 * @param now_s       The epoch's time (continuous GPS seconds).
 * @return The added variance (m^2).
 */
double stationPositionOpeningVar(const NetworkKnobs& k, const std::string& station, int axis,
                                 double last_seen_s, double now_s);

/**
 * @brief Whether a station is open at @p now_s: listed and reached (@ref stationPositionOpened), or opened by
 *        the earthquake response with its opening standing (net::StationPositionOpening::standsAt).
 * @param k       The run's knobs.
 * @param pc      The station's carried positions (nullptr: none, so no opening by the response).
 * @param station The station's name.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return True when open.
 */
bool stationPositionIsOpen(const NetworkKnobs& k, const net::StationPositionCarry* pc, const std::string& station,
                           double now_s);

/**
 * @brief The birth sigma of one axis at one station (m), with the earthquake response's opening: the
 *        station's own when it is listed and open, else the opening's while it stands, else the network's.
 * @param k       The run's knobs.
 * @param pc      The station's carried positions (nullptr: none).
 * @param station The station's name.
 * @param axis    0 east, 1 north, 2 up.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return The sigma (m).
 */
double stationPositionBirthSigma(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                 const std::string& station, int axis, double now_s);

/**
 * @brief The variance an opening adds to one carried axis (m^2), with the earthquake response's: the listed
 *        opening's (@ref stationPositionOpeningVar without the record) plus the record's, the opening's sigma
 *        squared when its time falls after the carry's last harvest and is reached at @p now_s.  Taken once:
 *        the next harvest stamps the carry at or after the opening's time.
 * @param k           The run's knobs.
 * @param pc          The station's carried positions (nullptr: none).
 * @param station     The station's name.
 * @param axis        0 east, 1 north, 2 up.
 * @param last_seen_s The carry's last harvest (continuous GPS seconds).
 * @param now_s       The epoch's time (continuous GPS seconds).
 * @return The added variance (m^2).
 */
double stationPositionOpeningVar(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                 const std::string& station, int axis, double last_seen_s, double now_s);

/**
 * @brief The prior variance of one carried axis at this epoch (m^2): its carried variance, the random walk
 *        over the gap since its harvest, and an opening's step.  The one expression of the block's column,
 *        the backstop row and the in-epoch re-solve after an opening.
 * @param k       The run's knobs.
 * @param pc      The station's carried positions (the opening's record is read here).
 * @param station The station's name.
 * @param axis    0 east, 1 north, 2 up.
 * @param ent     The axis's carry.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return var + q * gap + the opening's step (m^2).
 */
double stationPositionVarEff(const NetworkKnobs& k, const net::StationPositionCarry* pc, const std::string& station,
                             int axis, const LocalCarry& ent, double now_s);

/// One axis's row of the position prior outside the block: its form, weight and right-hand side.
struct StationPositionPriorRow {
    /// The form: the carry kept at its variance (backstop), back from a gap (return, its variance capped at
    /// the birth sigma squared when larger), or born at 0 (birth).
    enum class Form : std::uint8_t { Backstop, Return, ReturnCapped, Birth } form{Form::Birth};
    double w{0.0};   ///< The row's weight (1/m^2).
    double y{0.0};   ///< Its right-hand side (m): the carried offset, or 0 at a birth.
};

/**
 * @brief One axis's row of the position prior outside the block (the build step networkStationPositionRows
 *        and the in-epoch re-solve after an opening read the same function).
 * @param k              The run's knobs.
 * @param pc             The station's carried positions (nullptr: none).
 * @param station        The station's name.
 * @param axis           0 east, 1 north, 2 up.
 * @param now_s          The epoch's time (continuous GPS seconds).
 * @param last_harvest_s The network's last harvest of a position (@ref stationPositionLastHarvestS).
 * @return The row.
 */
StationPositionPriorRow stationPositionPriorRow(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                                const std::string& station, int axis, double now_s,
                                                double last_harvest_s);

/**
 * @brief The edit of one station's rows that an opening in the in-epoch re-solve makes (the earthquake response's
 *        route A): the rows the build step would have made had the opening been written before the build.
 *
 * Only the variances move.  A block row of a position column takes the variance @ref stationPositionVarEff with
 * the opening, plus the row's other parts as the build kept them (StationAssembly::pos_var_parts; rowVarSigma2), on
 * the block's diagonal: @p blk is then the block to whiten again.  A scalar coupling row of a position column (the
 * fallback of a block that was not positive definite) takes the weight 1/that variance, and an axis's backstop,
 * return or birth row the weight of @ref stationPositionPriorRow with the opening.  The same additions in the same
 * order as the build's, so the edited rows equal a build with the opening to the bit.
 * @param k              The run's knobs.
 * @param pc_open        The station's carried positions with the opening's record set.
 * @param station        The station's name.
 * @param R              The station's assembly (its block, rows and records; read).
 * @param now_s          The epoch's time (continuous GPS seconds).
 * @param last_harvest_s The network's last harvest of a position.
 * @param[out] blk        Set to the station's block with the opening's variances when @p blk_edited.
 * @param[out] blk_edited A block row was edited (@p blk is then to be whitened again).
 * @param[in,out] w       The station's row weights (a copy of R.w): the scalar and prior rows edited in place.
 * @return The rows edited (block rows and weights).
 */
int stationPositionOpenEdit(const NetworkKnobs& k, const net::StationPositionCarry& pc_open, const std::string& station,
                            const StationAssembly& R, double now_s, double last_harvest_s, PlBlockRaw& blk,
                            bool& blk_edited, Eigen::VectorXd& w);

/**
 * @brief The birth sigma of one axis at one station, with its re-birth (m): the station-user's stated sigma of the
 *        last re-birth when the station has one on that axis and no later opening by the earthquake response
 *        stands, else @ref stationPositionBirthSigma.
 * @param k       The run's knobs.
 * @param pc      The station's carried positions (nullptr: none).
 * @param station The station's name.
 * @param axis    0 east, 1 north, 2 up.
 * @param now_s   The epoch's time (continuous GPS seconds).
 * @return The sigma (m).
 */
double stationPositionStationBirthSigma(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                        const std::string& station, int axis, double now_s);

/**
 * @brief The network's last harvest of a position (continuous GPS seconds): the latest stamp of
 *        any station's carried axis; minus infinity before the first.
 * @param ctx The run context (reads the station table).
 * @return The time.
 */
double stationPositionLastHarvestS(const NetworkRunContext& ctx);

/**
 * @brief Whether a carried axis returns from a gap: its carry missed the network's last harvest
 *        of a position (the station was out of the solve at one epoch or more), the same test the
 *        frame set uses.
 * @param last_seen_s    The axis's last harvest (continuous GPS seconds).
 * @param last_harvest_s The network's last harvest (@ref stationPositionLastHarvestS).
 * @return True for a return.
 */
bool stationPositionReturning(double last_seen_s, double last_harvest_s);

/**
 * @brief The pull of one station's carried position: its offset, in the frame, over its birth sigma.  The station
 *        verdict reads it at every epoch; its rule takes the largest value of each window.
 *
 * pull = sqrt of the sum, over the estimated axes, of (offset / birth sigma)^2.  The offset is the carried value as
 * the last harvest left it, after the frame condition (the frame set's mean change removed), less its value at the end
 * of an earthquake opening.  The birth sigma is @ref stationPositionStationBirthSigma: the network's, a
 * station's own once it is open, the station-user's stated sigma after a re-birth at the
 * verdict's return.  After an earthquake opening has ended the pull divides by the root of the squares of the birth
 * sigma and the sigma stated at that end: the offset is then the difference of a late estimate and an early one, and
 * without the early one's sigma a station is taken for a moving one while it converges.  With equal east and north
 * sigmas and no opening it is the trigger study's
 * sqrt((e^2 + n^2) / sigma_h^2 + u^2 / sigma_u^2).  The estimated axes are east and north, and up
 * when network.station_position_sigma_u_m is above 0 (the split's test).
 *
 * A station whose coordinate stays where it was born keeps a pull of about 1 or less; one that
 * keeps moving climbs against its birth sigma, while its stated sigma keeps falling (q 0).  The
 * value is read only when @ref readable: every estimated axis carried and stamped at the
 * network's last harvest of a position (the station was in the solve then), and the station not
 * in its rejoin period.  The rejoin period is the time an open station is let move: its birth sigma is the opened
 * one and its pull says nothing.  A station open by its own entry (network.station_position_sigma_by_station) stays
 * in it to the end of the run; one opened by the earthquake response (network.station_open_response) leaves it
 * when its opening ends (network/qc/StationOpen.hpp).  A station re-born at the
 * verdict's return is not in a rejoin period: its pull is read about the coordinate it came back
 * at, from its first harvest after the re-birth; @ref since_birth_s lets a rule wait longer.
 */
struct StationPositionPull {
    bool   carried{false};       ///< Every estimated axis has a carried entry.
    bool   fresh{false};         ///< ...and each was stamped at the network's last harvest of a position.
    bool   opened{false};        ///< Open, by its own entry or the earthquake response (the pull is not read).
    bool   reborn{false};        ///< Re-born at the station verdict's return (once or more in the run).
    bool   in_frame_set{false};  ///< Fresh, not open and never re-born: its change enters the frame mean.
    bool   readable{false};      ///< Fresh and not open: the pull is the verdict's to read.
    int    axes{0};              ///< The axes in the pull (2, or 3 with the up estimated).
    double pull{0.0};            ///< The pull (dimensionless).
    /// Seconds since the earthquake response's opening when it is later than any re-birth (since its end, once ended),
    /// else since the last re-birth, else since the opening at a start time; -1 when none (born at the first epoch).
    double since_birth_s{-1.0};
    std::array<double, 3> offset_enu{0.0, 0.0, 0.0};       ///< The offsets as the pull reads them (m), in the frame.
    std::array<double, 3> sigma_enu{0.0, 0.0, 0.0};        ///< Their carried sigmas (m).
    std::array<double, 3> birth_sigma_enu{0.0, 0.0, 0.0};  ///< The sigmas the pull divides by (m): at birth, with the stated ones at the end of an opening.
};

/**
 * @brief The pull of one station from its carried positions (the form without the run).
 * @param k              The run's knobs (nothing is readable with the prior off).
 * @param pc             The station's carried positions (nullptr: none).
 * @param station        The station's name.
 * @param now_s          The epoch's time (continuous GPS seconds).
 * @param last_harvest_s The network's last harvest of a position (@ref stationPositionLastHarvestS).
 * @return The pull and the flags that say whether it is read.
 */
StationPositionPull stationPositionPull(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                        const std::string& station, double now_s, double last_harvest_s);

/**
 * @brief The pull of one station of the run: @ref stationPositionPull on the station's carried
 *        positions and the network's last harvest.  Reads only; the station verdict calls it at every
 *        epoch for each station not out (the last harvest is a pass over the station table).
 * @param ctx     The run context (the knobs, the station table).
 * @param station The station's index.
 * @param name    The station's name.
 * @param now_s   The epoch's time (continuous GPS seconds, the epoch's clock pl_now_s).
 * @return The pull.
 */
StationPositionPull stationPositionPullOf(const NetworkRunContext& ctx, int station, const std::string& name,
                                          double now_s);

/**
 * @brief The re-birth of one station's position entries: the three entries dropped, the birth
 *        sigma set to @p sigma_enu (an axis at 0 or not finite keeps the network's), the time and
 *        the count recorded.  The station is out of the frame set from then on.
 * @param pc        The station's carried positions (written).
 * @param sigma_enu The birth sigmas (east, north, up; m).
 * @param now_s     The epoch's time (continuous GPS seconds).
 */
void stationPositionRebirth(net::StationPositionCarry& pc, const std::array<double, 3>& sigma_enu, double now_s);

/**
 * @brief The re-coupling edge of the station verdict's return: the station's position is born
 *        again at 0 about the coordinate it comes back at, at the station-user's stated sigma.
 * Called by the cold entry of a returned station (networkStationVerdictColdReturn,
 * network/qc/StationReturn.cpp), never by the move of the held coordinate.  Applies
 * @ref stationPositionRebirth, counts it, records the line for the run end and writes the event
 * @c sta_pos_reborn of network.trace_topology (the station, the sigmas).  Returns at once unless
 * the prior is on.
 * @param run       The run (written: the station's position entry, the counters, the trace).
 * @param ep        The epoch (its time).
 * @param station   The station's index.
 * @param sigma_enu The station-user's stated sigma at its settle (east, north, up; m).
 */
void networkStationPositionRebirth(NetworkRun& run, const NetworkEpoch& ep, int station,
                                   const std::array<double, 3>& sigma_enu);

/**
 * @brief Carry step `rx_position_block`: the station's carried position offsets as columns of
 *        its block.
 * A row of kStationCarrySteps (network/assembly/StationBuild.hpp), before `local_block`.  For each
 * axis with a local column and a carried entry, pushes a LocalBlockCol (is_rx_pos, linearization
 * point 0, the entry itself as the carry, its variance @ref stationPositionVarEff) into
 * carry.pos_bc.  An axis without a carry is not pushed: its birth row follows in
 * @ref networkStationPositionRows.  Nor is an axis returning from a gap
 * (@ref stationPositionReturning): its backstop row follows there.  Returns at once unless the prior is on and the carry injects.
 * @param carry The station's carry frame (written: pos_bc).
 */
void networkStationPositionBlockCols(StationCarryFrame& carry);

/**
 * @brief Build step `rx_position_rows`: the record of the station's position columns and the
 *        rows on axes that folded nothing.
 * A row of kStationBuildSteps, after `zwd_birth_rows`; its kind: RxPositionPrior.  Records
 * R.pl_pos and R.pl_pos_present (the harvest's layout).  On each axis whose carry did not fold:
 * the backstop row (the carried offset at @ref stationPositionVarEff) where a carry exists, else the birth row
 * (0 at the axis's birth sigma, @ref stationPositionStationBirthSigma).  On an axis returning from
 * a gap the backstop row's variance is at most the birth sigma squared.  Records: pos_birth_rows,
 * pos_own_birth_rows, pos_backstop_rows, pos_return_rows, pos_return_capped, pos_prior_row.  Returns at once
 * unless the prior is on.
 * @param build One station's build.
 * @return StationStep::Next.
 */
StationStep networkStationPositionRows(StationBuild& build);

/**
 * @brief PASS B serial tally: the position prior's rows and folds of every station into the
 *        run's counters.
 * @param ctx     The run context (written: counters).
 * @param asm_res The epoch's station assemblies.
 */
void networkStationPositionTally(NetworkRunContext& ctx, const std::vector<StationAssembly>& asm_res);

/**
 * @brief Harvest the station position offsets and apply the frame condition.
 * Called by networkHarvestLocalCarries after the receiver phase bias and before the ZWD.  For
 * every harvested station with position columns: each axis's posterior (the carried value plus
 * the back-substituted offset; the linearization point is 0), its pure conditional variance and
 * its border regression, and its row of the station's harvest block.  Then, with
 * network.station_position_frame "rate_nnt", the mean ECEF change over the stations that had an
 * entry on every estimated axis at the last harvest (and are neither open, by their own entry or by the earthquake
 * response, nor re-born) is rotated to each harvested station's east, north and up and subtracted from its
 * estimated axes.  A station harvested back from a gap is counted, with the largest ratio of its
 * carried sigma to its birth sigma, and writes the event `pos_gap_return` of
 * network.trace_topology (the gap, the sigmas before and after, per axis).  Writes
 * net::StationState::pos and the counters.  Returns at once unless the prior is on.
 * @param run    The run.
 * @param ep     This epoch after the solve.
 * @param border This harvest's border.
 * @param blocks Every station's harvest layout.
 */
void networkHarvestRxPosition(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                              const std::vector<StationHarvestBlock>& blocks);

/**
 * @brief Observer: network_station_position.csv, one row per station with a carried position,
 *        every 10 epochs.
 * A row of kNetworkEpochObservers in the StashTail slot, before the live record.  Columns: week,
 * tow, station, the carried east, north and up offsets (m, empty for a held axis) and their
 * sigmas.  Writes only its own trace stream and counter.  Returns at once unless the prior is on.
 * @param run The run (written: its trace stream and counter).
 * @param ep  The epoch.
 */
void networkStationPositionTrace(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report: the rows folded, the learned offsets and the frame condition.
 * The stations with a learned offset over 1, 2 and 5 cm on each axis and the largest per axis with
 * its station, the removed mean (median, largest, harvests over 0.1 mm).  Warns INERT when offsets were
 * harvested and no carried one ever folded (invariant 4 of CLAUDE.md); a run that harvested none gets no warning.
 * @param v The run-end view.
 * @return 0.
 */
int networkStationPositionRunEnd(const NetworkRunEndView& v);

} // namespace GnssProcessor
