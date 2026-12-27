#pragma once
/**
 * @file StationWayBack.hpp
 * @brief The way back of a station the verdict holds out for good (@c network.station_verdict_retry).
 *
 * The verdict's return (network/qc/StationReturn.hpp) proves a station out once.  It ends for good when the station
 * did not settle within the limit, was named again after a return at its held coordinate, went out for the third
 * time, or was named by the pull after a return (a moving station).  With the way back armed such a final edge is a
 * wait, not the end (the operator's word is final without a retry, network/qc/StationCommands.hpp):
 *
 * - **The retry.**  @c network.station_verdict_retry_s after the final edge the station is proven again on
 *   its withheld data, by the same proof under the same bars: it returns adopted for a horizontal move, or at its held
 *   coordinate.  A station without data at that time waits for its first epoch with data; no retry is used up.
 * - **A failed retry**: the station does not settle, or it is out again, whatever names it, within
 *   @ref StationWayBackRule::kProvenS of its return.  The next wait is twice the last (1, 2, 4 times the first).
 * - **Abandoned**: after @ref StationWayBackRule::kMaxFailed failed retries in a row the station is reported once
 *   (@c sta_abandoned) and stays out.
 * - **Tried without end** (@c network.station_verdict_retry_every_s, default 0: off; 86400: once a day): in place of
 *   being abandoned the station is reported once (@c sta_retry_every) and tried again that long after each failure, by
 *   the same proof under the same bars, until it is back and proven.  The wait counts from the failure, and a proof
 *   takes up to its three hours, so the tries wander through the day: a station disturbed at the same hours every day
 *   is not tried at those hours each time.
 * - **Proven**: in for @ref StationWayBackRule::kProvenS after a return, the station starts over: its failed retries
 *   and its last return are forgotten, so a later naming is a first out edge with its proof, not a final one.
 * - **The third out edge ages**: a station is unstable at its third out edge within
 *   @ref StationWayBackRule::kOutEdgeWindowS (7 days), not at its third in the life of the service.
 * - **The settle limit** counts from the station-user's start (at the first proof one epoch after the out edge), so a
 *   proof that starts again after a warm resume has its full limit.
 *
 * Every clock is in continuous GPS seconds.  A network-wide gap counts in the waits (the day has passed) and not in
 * the settle limit (network/qc/StationVerdict.hpp, the start at a gap).
 *
 * **Where it acts.**  Two steps of the epoch, around the verdict's own: @ref networkStationWayBackOpen before the
 * return's step (the ageing, the proven stations, the retries due), @ref networkStationWayBackClose after the
 * verdict's (the epoch's out edges and final edges, whatever wrote them).  The verdict and the return keep every edge
 * they own; this file decides only what a final edge means.
 *
 * **Edges** (events of @c network.trace_topology, run-end counters): @c sta_retry_set (final: the wait), @c sta_retry
 * (the proof starts again), @c sta_retry_failed, @c sta_proven, @c sta_abandoned or @c sta_retry_every.
 *
 * The state crosses a warm resume in the station memory (network/state/StationMemory.hpp).  Default off: the verdict
 * and its return to the byte.
 */

#include "network/state/Entities.hpp"   // net::StationVerdictRecord, net::StationWayBack

#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct RinexObservation;

/// The way back's numbers (the first wait is a key, @c network.station_verdict_retry_s).
struct StationWayBackRule {
    static constexpr int    kMaxFailed = 3;               ///< Failed retries in a row after which a station is abandoned, or tried without end.
    static constexpr double kProvenS = 86400.0;           ///< In this long after a return: proven, its count starts over (s).
    static constexpr double kOutEdgeWindowS = 604800.0;   ///< The out edges counted toward "unstable" are this recent (s).
};

/// What a station's final edge led to at this epoch.
struct StationWayBackEdge {
    bool newly_final{false};    ///< The station became final at this epoch.
    bool retry_failed{false};   ///< It ended a retry (its proof, or its first day back).
    bool abandoned{false};      ///< It was the last retry: out until an operator acts.
    bool every{false};          ///< It was the third failed retry: from here the station is tried without end (true once).
    double wait_s{0.0};         ///< Else the wait to the next retry (s).
};

/**
 * @brief The out edges of the last @ref StationWayBackRule::kOutEdgeWindowS among the last three.
 * @param way   The station's way back.
 * @param now_s This epoch (continuous GPS seconds).
 * @return 0 to 3.
 */
int stationWayBackRecentOutEdges(const net::StationWayBack& way, double now_s);

/**
 * @brief Proven: in (or suspect) for @ref StationWayBackRule::kProvenS after its last return.  The station starts
 *        over: no failed retry, no return remembered.
 * @param rec   The station's verdict; written when proven.
 * @param now_s This epoch (continuous GPS seconds).
 * @return True at the epoch it becomes proven.
 */
bool stationWayBackProven(net::StationVerdictRecord& rec, double now_s);

/**
 * @brief True when a station's retry is due: out, final, not abandoned, its wait over.
 * @param rec   The station's verdict.
 * @param now_s This epoch (continuous GPS seconds).
 */
bool stationWayBackRetryDue(const net::StationVerdictRecord& rec, double now_s);

/**
 * @brief Starts a retry: the station is under proof again (the return's own state), its settle limit from its new
 *        station-user's start.
 * @param rec The station's verdict; written.
 */
void stationWayBackStartRetry(net::StationVerdictRecord& rec);

/**
 * @brief The end of the epoch for one station: an out edge by a rule enters its history (and, inside the first day
 *        after a retry's return, ends that retry), then a final edge not yet read, but for the operator's, sets a wait.
 * @param rec     The station's verdict; written.
 * @param now_s   This epoch (continuous GPS seconds).
 * @param retry_s The first wait (s).
 * @param every_s The wait before each further try once the last retry failed (s; 0: the station is abandoned).
 * @return What happened at this epoch.
 */
StationWayBackEdge stationWayBackEpochEnd(net::StationVerdictRecord& rec, double now_s, double retry_s,
                                          double every_s = 0.0);

/**
 * @brief A final reason in words.
 * @param f The reason.
 * @return "none", "unsettled", "unstable", "named_again", "operator" or "operator_refused".
 */
const char* stationVerdictFinalText(net::StationVerdictFinal f);

/// Run-end tallies of the way back (a base of @c NetworkServiceCounters).
struct StationWayBackCounters {
    long long wb_finals = 0;      ///< Final edges read (each sets a wait or abandons).
    long long wb_retries = 0;     ///< Retries started.
    long long wb_waiting = 0;     ///< Station-epochs of a retry due with no data to prove.
    long long wb_failed = 0;      ///< Retries failed (not settled, or out again within a day of the return).
    long long wb_proven = 0;      ///< Stations in for a day after a return (the count starts over).
    long long wb_abandoned = 0;   ///< Stations abandoned after the last failed retry.
    long long wb_every = 0;       ///< Stations that came to the tries without end (their third failed retry).
    long long wb_every_tries = 0;   ///< Of the retries started: those without end (past the third).
    std::vector<std::string> wb_report;   ///< One line per edge, for the run-end report.
};

/**
 * @brief The step before the return's: the out-edge count of each station aged to the last 7 days, the stations a day
 *        in after a return proven, and the retries due started for the stations with data at this epoch.
 *
 * Inert with @c network.station_verdict_retry off.  Writes the stations' verdict, its counters and events.
 *
 * @param run      The run.
 * @param ep       The epoch.
 * @param withheld The observations the verdict withheld at this epoch, by station.
 */
void networkStationWayBackOpen(NetworkRun& run, const NetworkEpoch& ep,
                               const std::map<std::string, std::vector<RinexObservation>>& withheld);

/**
 * @brief The step after the verdict's: this epoch's out edges and final edges read, whatever wrote them.
 *
 * Inert with @c network.station_verdict_retry off.  Writes the stations' verdict, its counters and events.
 *
 * @param run The run.
 * @param ep  The epoch.
 */
void networkStationWayBackClose(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The run-end report of the way back.
 * @param v The run-end view.
 * @return 0.
 */
int networkStationWayBackRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
