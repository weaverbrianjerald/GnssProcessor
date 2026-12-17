#pragma once
/**
 * @file NetworkEpochHandover.hpp
 * @brief The handover of network epochs to the user (card RGW version 2): the network records not yet handed over,
 *        the state of the user's epoch t_n against them, and the one function that hands them over.
 *
 * The user's filter runs at the network's epochs with the receiver's observations of t_n (form (i) of the user at one
 * second).  Each network row then enters at age 0, and only through @ref NetworkEpochQueue::handOver, which passes every
 * record and heartbeat at or before t_n, in file order, to the caller's two actions (the correction store and its
 * emitter, the regional pair's tables).  The user's correction store keeps the latest record of each satellite, so a
 * record that reached it early would leak a later epoch into t_n: the handover is what keeps the user at or before its
 * own epoch.
 *
 * Time is the receiver's own clock (the newest observation epoch the caller holds), never the wall clock, so a file
 * replay of a live path is deterministic.  The states of t_n:
 *  - @c Complete: the record of t_n is visible (on the replay path at t_n + the test latency; on a live path when the
 *    tail completed it);
 *  - @c Withheld: the producer's heartbeat of t_n declares it withheld, and no record of t_n is visible;
 *  - @c Between: t_n is not on the network's grid of epochs (a user faster than the network): the filter does not
 *    run it; the carry between network epochs is the observation buffer's (form (i));
 *  - @c Missed: the newest observation is more than the wait past t_n, or a later network epoch is visible and t_n
 *    has none (the producer moved on);
 *  - @c Waiting: none of these yet.
 * Complete is tested first, so an epoch that completes exactly at the bound is complete.  On Withheld or Missed the
 * caller skips the update of t_n (@ref NetworkEpochQueue::skip counts it); the next handover passes the records in
 * order, a late one included (counted, never read: the user reads only its own epoch).  The grid is the first
 * record's epoch and the shortest spacing of the records known; with fewer than two records known every epoch is on
 * it.
 *
 * With a wait of 0 (@c network.closed_loop.epoch_wait_s, the default) every epoch is Complete at once and the handover
 * passes the records at or before t_n: the replay loop as it was before this module (byte-identical).
 */

#include "products/NetworkProductIO.hpp"      // NetworkProductRecord (held by value for a live path)
#include "products/SsrCorrectionStore.hpp"    // NetworkProducerStatus

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The state of the user's epoch t_n against the network records (see the file comment).
enum class NetworkEpochState { Complete, Withheld, Between, Waiting, Missed };

/// The state's name for run lines and traces ("complete", "withheld", "between", "waiting", "missed").
const char* networkEpochStateName(NetworkEpochState state);

/// What the handover did over the run (its run-end line).
struct NetworkHandoverCounters {
    long long complete{ 0 };         ///< User epochs handed over with their network epoch.
    long long withheld{ 0 };         ///< User epochs skipped: the producer withheld the network epoch.
    long long missed{ 0 };           ///< User epochs skipped: the network epoch did not come within the wait.
    long long between{ 0 };          ///< User epochs off the network's grid (the carry's, never the filter's).
    long long late{ 0 };             ///< Records handed over after their epoch was skipped as missed (never read).
    long long records{ 0 };          ///< Records handed over.
    long long statuses{ 0 };         ///< Heartbeats handed over.
    std::vector<double> waits_s;     ///< Receiver seconds from t_n to its handover, one per complete epoch.
};

/**
 * @class NetworkEpochQueue
 * @brief The network records and heartbeats not yet handed to the user, in file order, with the four states and the
 *        handover (see the file comment).
 *
 * The replay path stages the whole file (pointers into the reader's vectors, which outlive the queue); a live path
 * appends each record its tail completes (owned here).  A plain value type: one per user.
 */
class NetworkEpochQueue {
public:
    /**
     * @param wait_s      The longest wait on the receiver's clock (@c network.closed_loop.epoch_wait_s); 0: every
     *                    epoch is handed over at once.
     * @param latency_s   The replay's test delay (@c network.closed_loop.replay_latency_s): a staged record is
     *                    visible at its epoch + this; 0 on a live path (an appended record is visible).
     * @param sync_tol_s  The epoch matching tolerance (s): a record within it of t_n is the record of t_n.
     */
    NetworkEpochQueue(double wait_s, double latency_s, double sync_tol_s);

    /// Stage a whole file (the replay path).  The vectors must outlive the queue.
    void stage(const std::vector<NetworkProductRecord>& records, const std::vector<NetworkProducerStatus>& statuses);
    /// Append one record a live tail completed (owned here).
    void append(NetworkProductRecord record);
    /// Append one heartbeat a live tail read (owned here).
    void appendStatus(const NetworkProducerStatus& status);

    /**
     * @brief The state of the user's epoch @p t_n_s with the newest observation at @p newest_obs_s.
     * @param t_n_s         The user's epoch (continuous GPS seconds).
     * @param newest_obs_s  The newest observation epoch the caller holds (continuous GPS seconds, at or after t_n).
     * @return Complete, Withheld, Between, Waiting or Missed.
     */
    NetworkEpochState state(double t_n_s, double newest_obs_s) const;

    /**
     * @brief Hand over every record and heartbeat at or before @p t_n_s plus the tolerance, in file order: records
     *        first, then heartbeats, as the replay loop did.  Counts a complete epoch and its wait when the wait is
     *        armed.
     * @param t_n_s         The user's epoch handed to the filter.
     * @param newest_obs_s  The newest observation epoch (for the wait's figure).
     * @param on_record     Called for each record (the store and its emitter, the regional pair's tables, ...).
     * @param on_status     Called for each heartbeat.
     * @return The number of records handed over.
     */
    std::size_t handOver(double t_n_s, double newest_obs_s,
                         const std::function<void(const NetworkProductRecord&)>& on_record,
                         const std::function<void(const NetworkProducerStatus&)>& on_status);

    /// Count the skip of the user's epoch @p t_n_s for @p why (Withheld, Between or Missed).
    void skip(double t_n_s, NetworkEpochState why);

    /// True when the wait is armed (the handover decides; 0: every epoch at once).
    bool waits() const { return wait_s_ > 0.0; }
    /// Records handed over so far (the replay's progress figure).
    std::size_t recordsHandedOver() const { return cursor_; }
    /// Records known (staged or appended).
    std::size_t recordsKnown() const { return records_.size(); }
    /// The network's epoch spacing (s): the shortest spacing of the records known; 0 with fewer than two.
    double networkInterval() const { return interval_s_; }
    /// The run counters.
    const NetworkHandoverCounters& counters() const { return counters_; }
    /// The run-end line (card RGW version 2).
    std::string runEndLine() const;

    /// Continuous GPS seconds of a record's epoch, as the replay loop forms it.
    static double recordSeconds(const NetworkProductRecord& rec);
    /// Continuous GPS seconds of a heartbeat's epoch.
    static double statusSeconds(const NetworkProducerStatus& st);

private:
    bool visible(double epoch_s, double newest_obs_s) const;
    bool onGrid(double t_n_s) const;
    void noteEpoch(double epoch_s);
    static std::int64_t keyOf(double seconds);

    double wait_s_;
    double latency_s_;
    double tol_s_;
    std::vector<const NetworkProductRecord*> records_;     ///< In file order.
    std::vector<const NetworkProducerStatus*> statuses_;   ///< In file order.
    std::deque<NetworkProductRecord> owned_records_;       ///< A live path's records (deque: stable addresses).
    std::deque<NetworkProducerStatus> owned_statuses_;     ///< A live path's heartbeats.
    std::size_t cursor_{ 0 };                              ///< Next record to hand over.
    std::size_t status_cursor_{ 0 };                       ///< Next heartbeat to hand over.
    double first_s_{ 0.0 };                                ///< The first record's epoch (the grid's origin).
    double last_s_{ 0.0 };                                 ///< The last record's epoch.
    double interval_s_{ 0.0 };                             ///< The grid's spacing; 0 until two records are known.
    std::set<std::int64_t> missed_;                        ///< Epochs skipped as missed (0.1 s keys), for "late".
    NetworkHandoverCounters counters_;
};

}  // namespace GnssProcessor
