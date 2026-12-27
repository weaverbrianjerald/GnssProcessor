#pragma once
/**
 * @file CouplingAbsent.hpp
 * @brief The absent update of a station's carried rows (network.coupling_absent_update) and the
 *        returning station's rows by route (network.trace_station_return).
 *
 * A station out of the solve misses every harvest.  Its carried rows keep the time of the last epoch
 * it was present, so at its return they are no longer on the stash the exact time update belongs to:
 * they take the scalar route, which marginalizes each departed term on its own and leaves out the
 * correlations of the datum-sharing columns (the returning station's wet delay came back up to 23
 * times wider in the 2026 field networks).
 *
 * The absent update keeps those rows on the stash in force.  At each epoch a station is absent, each of
 * its carried rows harvested at that stash takes the exact route
 * (@ref GnssProcessor::CouplingRowBuilder::exactRowIngredients "exactRowIngredients") as a present
 * station's row would, with no observation of the station: with only its prior row, the station's
 * block has the information 1/sigma^2 on the column and the regression on the border is the row's own
 * coefficients M, so the harvest of that station would give
 *
 *   value = x_lin + y - M x_s,   conditional variance = sigma^2,   coupling row = M,
 *
 * which is what this update writes back, stamped with this epoch.  The random walk of the family is
 * added at each epoch (sigma^2 starts from var + q gap).  The pairing of two rows of the station in
 * its local block (their harvest block and index) is kept: with no observation their conditional
 * covariance given the border is unchanged.
 *
 * Routes of one row at one absent epoch:
 *   - exact: on the stash in force, the epoch factored, the row built;
 *   - fallback: on the stash, but the factor was not formed or the exact route refused the row: the
 *     row's marginal variance on the stash (its conditional variance, the dense terms through the
 *     stash covariance with their correlations, the other terms on their own) plus q times the gap,
 *     its coupling cleared, its value kept;
 *   - left: harvested before the stash in force, or no stash covariance: untouched (the path without
 *     the key).
 *
 * The family horizon is unchanged: a row is written only while the next epoch of the absence is still
 * within the family's gap horizon from the last epoch the station was present; past it the row is
 * handed back with that present time, so the return refuses it and the prune erases it at the same
 * epochs as without the key.
 *
 * Families: the wet delay (network.carry_zwd), the in-block receiver code bias (network.carry_rx_code_bias_in_block).
 * Not updated: the phase colour, which reaches the return on an older stash (the scalar route); the position offsets,
 * which return by their own row (StationPositionPrior.hpp); the ambiguities and receiver phase biases, released by the
 * chain's returning-row rule; the slant ionosphere and receiver clock, whose carries no reference file arms.
 */

#include "network/carry/Coupling.hpp"            // CouplingRowBuilder, LocalCarry
#include "network/carry/CouplingAbsentCounters.hpp"

#include <Eigen/Dense>

#include <string>

namespace GnssProcessor {

struct NetworkRun;          // network/driver/Run.hpp
struct NetworkEpoch;        // network/driver/Epoch.hpp
struct HarvestBorder;       // network/carry/LocalCarryHarvest.hpp
namespace net { struct StationAbsentCarry; }  // network/state/Entities.hpp

/// @brief The route one carried row of an absent station took at one absent epoch.
enum class CouplingAbsentRoute : int {
    Exact = 0,            ///< On the stash in force: the exact route, written back as harvested at this epoch.
    FallbackUnfactored,   ///< On the stash, the epoch's factor not formed: marginal variance plus q gap, coupling cleared.
    FallbackRefused,      ///< On the stash, the exact route refused the row (sigma^2 <= 0, a non-finite value).
    LeftStale,            ///< Harvested before the stash in force: left as it is.
    LeftNoStash,          ///< No exact epoch, no stash covariance, or no positive finite marginal on it: left as it is.
};

/**
 * @brief The absent update of one carried row (the file comment states the update).
 *
 * @param cb      A builder armed for this epoch (@ref couplingRowBuilderArm); its counters go to its
 *                station assembly, which nothing appends.
 * @param[in,out] lc The carried row: written on the exact and fallback routes, untouched otherwise.
 * @param var_eff The row's variance at this epoch: its carried variance plus q times @p gap (m^2).
 * @param gap     Seconds since the row's last harvest (the time update's step).
 * @param border  This epoch's harvest border (the shared columns' identities and datum-frame covariance).
 * @param x_s     This epoch's shared solution.
 * @param now_s   This epoch (continuous GPS seconds): the row's new harvest time.
 * @return The route the row took.
 */
CouplingAbsentRoute couplingAbsentRow(CouplingRowBuilder& cb, LocalCarry& lc, double var_eff, double gap,
                                      const HarvestBorder& border, const Eigen::VectorXd& x_s, double now_s);

/**
 * @brief Whether an absent station's row is past its family horizon for the update at this epoch.
 *
 * Without the key a return at @c t_r folds the row when @c t_r minus the last present epoch is within
 * the horizon.  The update writes the row (gap one epoch at the return) only while the next regular
 * epoch is within the horizon, and otherwise hands it back with its present time, so the return
 * refuses it at the same epochs as without the key.
 * @param now_s     This epoch (continuous GPS seconds).
 * @param dt_s      This epoch's spacing (s): the next regular epoch is @p now_s + @p dt_s.
 * @param present_s The last epoch the station was harvested.
 * @param horizon_s The family's gap horizon (s).
 * @return True when the row is to be handed back (no update).
 */
bool couplingAbsentPastHorizon(double now_s, double dt_s, double present_s, double horizon_s);

/**
 * @brief The absent update of every absent station's carried rows at this epoch
 *        (network.coupling_absent_update; a step of networkHarvestLocalCarries, after the present
 *        stations' harvest and before the border's end).
 *
 * Closes the absence of every station present this epoch (the return's event read its record before the harvest, the
 * wet delay's re-coupling edge earlier in this harvest), then walks the absent stations in index
 * order and updates their wet delay and receiver code bias rows (@ref couplingAbsentRow), recording the
 * absence (@c StationAbsentCarry).  Stands aside, counted, when the clock clones or the shared history
 * are armed: their terms are not carried by this update.
 * @param run    The network run (knobs, the station table, the estimator, the counters).
 * @param ep     This epoch (the solution, the assembly's station indices, the clock).
 * @param border This epoch's harvest border.
 */
void networkCouplingAbsentUpdate(NetworkRun& run, const NetworkEpoch& ep, const HarvestBorder& border);

/// @brief The returning station's rows by route at its return epoch (network.trace_station_return).
struct StationReturnRows {
    long long epochs_absent{0};   ///< Consecutive epochs out of the solve.
    long long rows{0};            ///< Rows through the coupling route at the return: exact + scalar + fallback.
    long long exact{0};           ///< On the exact route, not written by the fallback in the absence.
    long long scalar{0};          ///< On the scalar route (harvested before the stash, or an unbuilt epoch).
    long long fallback{0};        ///< Written by the absent update's fallback in the absence (on the exact route now).
    long long absent_updates{0};  ///< Absent updates written over the absence.
};

/**
 * @brief The returning station's rows by route, from its PASS B counters and its absence record.
 * @param rows_exact      The station's rows on the exact route at the return.
 * @param rows_stale      Its rows on the scalar route, harvested before the stash in force.
 * @param rows_unfactored Its rows on the scalar route, the epoch's factor not formed.
 * @param absent          Its absence record, or null (the absent update off, or nothing written).
 * @param epochs_absent   Consecutive epochs it was out of the solve.
 * @return The tally; @c exact + @c scalar + @c fallback = @c rows.
 */
StationReturnRows stationReturnRows(long long rows_exact, long long rows_stale, long long rows_unfactored,
                                    const net::StationAbsentCarry* absent, long long epochs_absent);

/// @brief The event detail of a return: epochs_absent=k;rows=n;exact=a;scalar=b;fallback=c;absent_updates=u.
/// @param r The tally of the return.
/// @return The detail text.
std::string stationReturnRowsDetail(const StationReturnRows& r);

}  // namespace GnssProcessor
