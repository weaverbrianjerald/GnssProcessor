#pragma once
/**
 * @file ZwdBirthPrior.hpp
 * @brief The wet delay's birth row (network.zwd_birth_prior_sigma_m) and the climatology alarm
 *        (network.zwd_climatology_alarm_m).
 *
 * Within 300 km every station sees a satellite at almost the same elevation, so the wet delay
 * common to all stations trades against the satellite clocks; only clocks known from outside fix
 * it at once.  Without them the common wet delay can walk by decimetres in the first half hour,
 * and the first integers, taken while it is off, hold it there for the rest of the day (Oregon,
 * day 316, broadcast clocks: 0.6 m against a climatology of 0.07 m, every integer set consistent
 * with its own atmosphere).
 *
 * The birth row brings in the missing physics: a wet delay is never 0.6 m.  A station whose wet
 * delay folds no carried value at an epoch (its first epochs, the carry's warm-up, an erased carry,
 * a gap past the carry's horizon, or every epoch without network.carry_zwd) gets one
 * pseudo-observation row on its wet delay: the GPT3 climatology at the station and the run's start
 * (Askne and Nordius, Gpt3::queryWet), at sigma = s x root(N), with s the climatology's error for the
 * whole network at once (the key) and N the stations of the run.  The N rows hold the network's
 * common wet delay to s and leave each station's own departure free.  The row sits in the station's
 * rows (A_r), like the phase colour's birth row, so the within-epoch RAIM replay keeps it.
 *
 * The alarm reads, at every epoch, each station's carried wet delay less its climatology: the
 * median and the largest departure, the time with the median beyond the bound and the first such
 * epoch, in the live record and at run end.  It writes nothing the solve reads.
 *
 * Off (both keys 0, the defaults): the setup builder, the step, the tally, the observer and the
 * run-end report return at once; the run is byte-identical.
 */

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;               // network/driver/Run.hpp
struct NetworkEpoch;             // network/driver/Epoch.hpp
struct NetworkRunContext;        // network/state/RunContext.hpp
struct NetworkRunEndView;        // network/runend/RunEnd.hpp
struct StationAssembly;          // network/driver/RunTypes.hpp
struct StationBuild;             // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;   // network/assembly/StationBuild.hpp
class LogManager;                // logging/LogManager.hpp

/**
 * @brief The birth row's sigma at one station: the network's error times the root of its stations.
 * @param network_sigma_m The climatology's error for the whole network at once (m).
 * @param n_stations      The stations of the run (taken as 1 when 0).
 * @return network_sigma_m x sqrt(n_stations), in metres.
 */
double zwdBirthStationSigmaM(double network_sigma_m, std::size_t n_stations);

/**
 * @brief The fractional day of the year of a continuous GPS time, as the troposphere model counts it.
 * @param t_s Continuous GPS seconds (week x 604800 + seconds of week).
 * @return The day of the year (1.0 = 1 January 00:00), from the calendar date of @p t_s.
 */
double zwdDayOfYear(double t_s);

/// One epoch's reading of the alarm: the stations' departures from their climatology.
struct ZwdAlarmReading {
    std::size_t n{0};          ///< Stations read.
    double median_m{0.0};      ///< The median departure (m).
    double max_m{0.0};         ///< The departure largest in size (m, signed).
    std::string max_station;   ///< Its station.
};

/**
 * @brief The median and the largest departure of a set of stations.
 * @param departures (station, carried wet delay less climatology in m), in any order.
 * @return The reading (n = 0 for an empty set; an even count takes the mean of the two middle values).
 */
ZwdAlarmReading zwdAlarmReading(const std::vector<std::pair<std::string, double>>& departures);

/**
 * @brief Setup builder: each station's GPT3 climatology of the wet delay at the run's start.
 *
 * Called once from runNetwork.  Returns at once unless network.zwd_birth_prior_sigma_m or
 * network.zwd_climatology_alarm_m is above 0.  Loads the GPT3 grid through Gpt3::shared (the
 * troposphere model's path: receiver.gpt3_grid_path, else the bundled grid under the internal data
 * root), sets NetStation::zwd_climatology_m for every station from its coordinates and the day of
 * the window's start, counts the stations given a value and logs the range.  Without a grid, the
 * birth row of every station takes network.zwd_birth_prior_mean_m and the alarm reads nothing (a
 * warning says so).
 * @param run     The run (writes setup.stations' climatology and the counters).
 * @param log_mgr The log manager the grid load reports to.
 */
void networkZwdBirthPriorArm(NetworkRun& run, LogManager& log_mgr);

/**
 * @brief The wet delay's birth row.
 *
 * Step `zwd_birth_rows` of kStationBuildSteps (network/assembly/StationBuild.hpp), after the
 * carried priors and the phase colour's rows; its kind: ZwdBirth.  Returns at once unless
 * `ctx.knobs.zwd_birth_sigma_m` is above 0.  Where the station's wet delay folded a carried value
 * this epoch (diagonal, coupled or in the local block) it adds nothing; else one row,
 * x = climatology at weight 1 / (s^2 N).  Records: zwd_birth_rows, zwd_birth_fallback_rows.
 * @param build One station's build: the station and its slot writable, the run read only.
 * @return StationStep::Next.
 */
StationStep networkZwdBirthRows(StationBuild& build);

/**
 * @brief PASS B serial tally: the birth rows of every station into the run's counters.
 * @param ctx     The run context (written: counters).
 * @param asm_res The epoch's station assemblies.
 */
void networkZwdBirthTally(NetworkRunContext& ctx, const std::vector<StationAssembly>& asm_res);

/**
 * @brief Observer: the wet-delay alarm (network.zwd_climatology_alarm_m).
 *
 * A row of kNetworkEpochObservers in the StashTail slot, before the live record.  Reads each
 * station's carried wet delay stashed at this epoch (net::StationState::zwd) less its climatology;
 * writes only its own counters (the epoch's median and largest departure for the live record, the
 * run's extremes, the time beyond the bound and the first epoch beyond).  Returns at once unless
 * the bound is above 0.
 * @param run The run (written: its own counters).
 * @param ep  The epoch.
 */
void networkZwdClimatologyAlarm(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report: the birth row's counts and the alarm's summary.
 * @param v The run-end view.
 * @return 0.
 */
int networkZwdBirthPriorRunEnd(const NetworkRunEndView& v);

} // namespace GnssProcessor
