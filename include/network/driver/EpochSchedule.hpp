#pragma once
/**
 * @file EpochSchedule.hpp
 * @brief The network's file-source schedule (@c network.epoch_schedule) at run time: the setup
 *        line, the two edge events of each span without the clock datum station, and the
 *        run-end line.
 *
 * The schedule is built once, at setup, by MultiRinexSync::synchronize (rinex/MultiRinexSync.hpp,
 * SyncSchedule).  Under the default (@c datum_station) it is the clock datum station's epochs,
 * and an epoch that station's file lacks is not processed whatever the other stations hold.
 * Under @c union the datum station's epochs are kept, built as before, and the grid epochs it
 * lacks are added when at least @c network.epoch_schedule_min_stations producer stations hold
 * them; such an epoch has no entry for the datum station in SyncedEpoch::by_station.
 *
 * The solve treats the datum station as an ordinary station under the eq34 chain and the
 * prioritized datum (the loader refuses the union without one of them), so its absence is that
 * station's decoupling and its return a re-coupling, answered where any station's are (the
 * topology trace's @c sta_readmitted, the eq34 root row when the station was a chain root).
 * This file only reports: each function is measure-only and acts under the union only.
 */
#include <string>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct SyncScheduleReport;

/// @brief Run-scope counters of the epoch schedule's edges, a base of NetworkServiceCounters
///        (network/state/RunContext.hpp).  Written only under @c network.epoch_schedule union.
struct EpochScheduleCounters {
    long long sched_datum_absent_epochs  = 0;  ///< processed epochs the union built without the clock datum station
    long long sched_datum_absent_spans   = 0;  ///< runs of such epochs, each opened by a SCHEDULE datum_absent event
    long long sched_datum_absent_longest = 0;  ///< the longest run, in processed epochs
    long long sched_datum_absent_streak  = 0;  ///< the open run's length; 0 while the datum station is scheduled
    long long sched_datum_returned       = 0;  ///< runs closed by the station's return (SCHEDULE datum_returned events)
};

/**
 * @brief The union schedule's line: what MultiRinexSync built (the setup line, repeated at the
 *        run end).  It counts the epochs inside the run, and names the stations whose files were read
 *        outside it.
 * @param r      The synchronizer's report (MultiRinexSync::scheduleReport).
 * @param datum  The clock datum station.
 * @param floor  @c network.epoch_schedule_min_stations.
 * @return One line, without a trailing newline.
 */
std::string networkEpochScheduleLine(const SyncScheduleReport& r, const std::string& datum, int floor);

/**
 * @brief The two edges of each span of epochs without the clock datum station (standing
 *        invariant 7); measure-only.
 *
 * A processed epoch the union built without the datum station (no entry in
 * SyncedEpoch::by_station, or an entry with no records), after one that had it or as the first, writes a @c SCHEDULE
 * @c datum_absent event; the first processed epoch with it again writes @c SCHEDULE
 * @c datum_returned, whose statistic is the number of processed epochs it was absent.  Both
 * are counted in EpochScheduleCounters.  Gate: @c network.epoch_schedule union and not
 * @c network.streaming (the file source only).
 *
 * @param run The run: reads the configuration; writes ctx.counters (EpochScheduleCounters)
 *            and the events trace.
 * @param ep  The epoch, read only (its synced epoch).
 */
void networkEpochScheduleEdges(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The run-end lines of the union schedule: the synchronizer's counts, then the
 *        processed epochs without the datum station, their spans and returns, and whether a
 *        span was open at the end.  Prints nothing under the default schedule, under
 *        @c network.streaming, or without a synchronizer.
 * @param v The run at its end.
 * @return 0.
 */
int networkEpochScheduleRunEnd(const NetworkRunEndView& v);

} // namespace GnssProcessor
