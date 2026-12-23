#pragma once
/**
 * @file CouplingAbsentCounters.hpp
 * @brief Run-scope counters of the absent update of a station's carried rows and of the returning
 *        station's rows by route, a base of NetworkServiceCounters (network/state/RunContext.hpp).
 *
 * Written by network/carry/CouplingAbsent.cpp (the update) and network/solve/SolveStations.cpp (the
 * returns).  RunContext.hpp does not include network/carry/CouplingAbsent.hpp, so the counters have a
 * header of their own.
 */

namespace GnssProcessor {

/// @brief Run-scope counters of network.coupling_absent_update and network.trace_station_return.
struct CouplingAbsentCounters {
    // The absent update (network.coupling_absent_update): one count per carried row and absent epoch.
    long long abs_station_epochs  = 0;  ///< (station, epoch) pairs with the update run on carried rows
    long long abs_rows_exact      = 0;  ///< rows written back by the exact route
    long long abs_rows_fb_unfactored = 0;  ///< rows written by the fallback: the epoch's factor not formed
    long long abs_rows_fb_refused = 0;  ///< rows written by the fallback: the exact route refused the row
    long long abs_rows_left_stale = 0;  ///< rows left as they are: harvested before the stash in force
    long long abs_rows_left_nostash = 0;  ///< rows left as they are: no exact epoch or no stash covariance
    long long abs_rows_expired    = 0;  ///< rows handed back with their present time at the family horizon
    long long abs_unsupported_epochs = 0;  ///< epochs the update stood aside (clock clones or shared history armed)
    // The returns (network.trace_station_return): one count per return, then per carried row at it.
    long long ret_events          = 0;  ///< returns of a station to the solve with the trace on
    long long ret_rows            = 0;  ///< the returning stations' rows through the coupling route at the return
    long long ret_rows_exact      = 0;  ///< of them, on the exact route (fallback rows not counted here)
    long long ret_rows_scalar     = 0;  ///< of them, on the scalar route (stale or on an unbuilt epoch)
    long long ret_rows_fallback   = 0;  ///< of them, written by the absent update's fallback in the absence
    long long ret_absent_updates  = 0;  ///< absent updates written over the absences that ended in a return
};

} // namespace GnssProcessor
