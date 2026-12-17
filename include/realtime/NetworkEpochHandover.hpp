#pragma once
/**
 * @file NetworkEpochHandover.hpp
 * @brief The handover of network epochs to the user (card RGW version 2): the network records not yet handed over,
 *        the state of the user's epoch t_n against them, what the user does with t_n, and the one function that hands
 *        the records over.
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
 *  - @c Between: t_n is not on the network's grid of epochs (a user faster than the network, or no grid known yet);
 *    the carry between network epochs is the observation buffer's (form (i));
 *  - @c Missed: the newest observation is more than the wait past t_n, or a later network epoch is visible and t_n
 *    has none (the producer moved on);
 *  - @c Waiting: none of these yet.
 * Complete is tested first, so an epoch that completes exactly at the bound is complete.  The grid is the first
 * record's epoch and the shortest spacing of the records known, before and after the first record.  Before two
 * records are known it is the network interval the user is told (@c network.closed_loop.network_interval_s), from the
 * first record if one is known, else from the start of GPS time; without one no epoch is on it, so nothing but a
 * complete epoch runs until the records set the grid.
 *
 * What the user does with a decided t_n (@ref NetworkEpochQueue::decide, which also counts it):
 *  - Complete: @c Run, the filter runs t_n with the network's rows;
 *  - Between: @c Skip, at any time, in an outage too.  The filter never sees an epoch off the network's grid: fed at
 *    the receiver's rate without the network, its white weighting makes the float overconfident (the 1 s user's
 *    test, the managing session's order of 2026-12-16); the carry takes the epoch;
 *  - Missed or Withheld before the first complete epoch: @c Skip.  A user that never had a network epoch has nothing
 *    to carry and nothing to fix;
 *  - Missed or Withheld while the last complete epoch is at most the outage bound older than t_n: @c Skip.  The user
 *    does not run t_n: nothing is released and nothing decays but time (the next complete epoch propagates the filter
 *    and the error state over the whole step, and a pass of the plane goes on if its sites and reference do); the
 *    carry goes on;
 *  - Missed or Withheld past the bound (an outage): @c RunWithoutPair, the user runs t_n with what the store holds, as
 *    before version 2 (the store's age rule; the plane, without rows, releases its satellites, which return after its
 *    return count of network epochs).  So in an outage the user runs at the network's interval, never faster.
 * Both edges are counted: a skip and the complete epoch that resumes after it; the start of an outage and the complete
 * epoch that ends it.  The next handover passes the records in file order, a late one included (counted; in file
 * order it comes before the record of the epoch being run, which replaces it in the store).  A record or heartbeat
 * older than one already handed over (an out-of-order source: a producer writes in order) is dropped and counted:
 * the store keeps the last record pushed, so it would replace the newer one and the user would read an older epoch.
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
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The state of the user's epoch t_n against the network records (see the file comment).
enum class NetworkEpochState { Complete, Withheld, Between, Waiting, Missed };

/// The state's name for run lines and traces ("complete", "withheld", "between", "waiting", "missed").
const char* networkEpochStateName(NetworkEpochState state);

/// What the user does with a decided epoch t_n (see the file comment).
enum class NetworkEpochAction { Run, Skip, RunWithoutPair };

/// What the handover did over the run (its run-end line).
struct NetworkHandoverCounters {
    long long complete{ 0 };          ///< User epochs run with their network epoch.
    long long skipped_withheld{ 0 };  ///< Not run: the producer withheld the network epoch (within the outage bound).
    long long skipped_missed{ 0 };    ///< Not run: the network epoch did not come within the wait (within the bound).
    long long skipped_between{ 0 };   ///< Never run: off the network's grid, or no grid known (the carry's).
    long long skipped_before_first{ 0 };   ///< Not run: missed or withheld before the first complete epoch.
    long long outage_withheld{ 0 };   ///< Run without the pair in an outage: a withheld network epoch.
    long long outage_missed{ 0 };     ///< Run without the pair in an outage: a missed network epoch.
    long long resumes{ 0 };           ///< Complete epochs after one or more skipped epochs (the re-coupling edge).
    double longest_skip_s{ 0.0 };     ///< Longest step from a complete epoch to the complete epoch that resumed after it.
    long long outages{ 0 };           ///< Outages begun (the decoupling edge).
    long long outage_ends{ 0 };       ///< Complete epochs that ended an outage (the re-coupling edge).
    double longest_outage_s{ 0.0 };   ///< Longest step from the last complete epoch before an outage to its end.
    long long late{ 0 };              ///< Records handed over after their epoch was missed (in file order, before the
                                      ///< record of the epoch being run).
    long long out_of_order{ 0 };      ///< Records older than one already handed over: dropped, never read.
    long long statuses_out_of_order{ 0 };   ///< Heartbeats older than one already handed over: dropped.
    long long records{ 0 };           ///< Records handed over.
    long long statuses{ 0 };          ///< Heartbeats handed over.
    long long decided_at_end{ 0 };    ///< Complete epochs decided at the end of the observations (no wait figure).
    std::vector<double> waits_s;      ///< Receiver seconds from t_n to its decision, one per complete epoch decided
                                      ///< while observations still came.
};

/**
 * @class NetworkEpochQueue
 * @brief The network records and heartbeats not yet handed to the user, in file order, with the five states, the
 *        decision and the handover (see the file comment).
 *
 * The replay path stages the whole file (pointers into the reader's vectors, which outlive the queue); a live path
 * appends each record its tail completes (owned here).  A plain value type: one per user.
 */
class NetworkEpochQueue {
public:
    /**
     * @param wait_s          The longest wait on the receiver's clock (@c network.closed_loop.epoch_wait_s); 0: every
     *                        epoch is handed over at once.
     * @param latency_s       The replay's test delay (@c network.closed_loop.replay_latency_s): a staged record is
     *                        visible at its epoch + this; 0 on a live path (an appended record is visible).
     * @param sync_tol_s      The epoch matching tolerance (s): a record within it of t_n is the record of t_n.
     * @param outage_after_s  The outage bound: the longest step, on the receiver's clock, from the last complete epoch
     *                        to a network epoch the user skips (the carry's longest span); past it the user runs the
     *                        network's epochs without the pair.  Infinite: never an outage.
     * @param network_interval_s  The network interval the user is told (s), the grid before two records are known; 0:
     *                        none (no epoch is on the grid until two records are known).
     */
    NetworkEpochQueue(double wait_s, double latency_s, double sync_tol_s,
                      double outage_after_s = std::numeric_limits<double>::infinity(),
                      double network_interval_s = 0.0);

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
     * @brief What the user does with its decided epoch @p t_n_s, counted at both edges (see the file comment).  Call
     *        once per decided epoch, in time order, before its handover; never with @c Waiting.
     * @param t_n_s         The user's epoch.
     * @param state         Its state (not Waiting).
     * @param newest_obs_s  The newest observation epoch (for the wait's figure; infinite at the end of the
     *                      observations, which gives no figure and is counted apart).
     * @return Run (Complete), Skip (Between at any time; Missed or Withheld before the first complete epoch or within
     *         the bound), or RunWithoutPair (Missed or Withheld in an outage).
     */
    NetworkEpochAction decide(double t_n_s, NetworkEpochState state, double newest_obs_s);

    /**
     * @brief Hand over every record and heartbeat at or before @p t_n_s plus the tolerance, in file order: records
     *        first, then heartbeats, as the replay loop did; one older than one already handed over is dropped and
     *        counted (out of order).
     * @param t_n_s      The user's epoch about to run.
     * @param on_record  Called for each record (the store and its emitter, the regional pair's tables, ...).
     * @param on_status  Called for each heartbeat.
     * @return The number of records handed over.
     */
    std::size_t handOver(double t_n_s, const std::function<void(const NetworkProductRecord&)>& on_record,
                         const std::function<void(const NetworkProducerStatus&)>& on_status);

    /// True when the wait is armed (the handover decides; 0: every epoch at once).
    bool waits() const { return wait_s_ > 0.0; }
    /// True when the user is in an outage (from its first epoch run without the pair to the next complete epoch).
    bool inOutage() const { return outage_; }
    /// Records handed over so far (the replay's progress figure).
    std::size_t recordsHandedOver() const { return cursor_; }
    /// Records known (staged or appended).
    std::size_t recordsKnown() const { return records_.size(); }
    /// The network's epoch spacing (s): the shortest spacing of the records known; with fewer than two, the network
    /// interval the user is told (0: none).
    double networkInterval() const { return interval_s_ > 0.0 ? interval_s_ : told_interval_s_; }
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
    double outage_after_s_;
    double told_interval_s_;                               ///< The network interval the user is told (0: none).
    std::vector<const NetworkProductRecord*> records_;     ///< In file order.
    std::vector<const NetworkProducerStatus*> statuses_;   ///< In file order.
    std::deque<NetworkProductRecord> owned_records_;       ///< A live path's records (deque: stable addresses).
    std::deque<NetworkProducerStatus> owned_statuses_;     ///< A live path's heartbeats.
    std::size_t cursor_{ 0 };                              ///< Next record to hand over.
    std::size_t status_cursor_{ 0 };                       ///< Next heartbeat to hand over.
    double newest_record_s_{ -std::numeric_limits<double>::infinity() };   ///< Newest record epoch handed over.
    double newest_status_s_{ -std::numeric_limits<double>::infinity() };   ///< Newest heartbeat epoch handed over.
    double first_s_{ 0.0 };                                ///< The first record's epoch (the grid's origin).
    double last_s_{ 0.0 };                                 ///< The last record's epoch.
    double interval_s_{ 0.0 };                             ///< The grid's spacing; 0 until two records are known.
    bool have_complete_{ false };                          ///< A complete epoch was run.
    double last_complete_s_{ 0.0 };                        ///< The last complete epoch run.
    long long skipped_since_complete_{ 0 };                ///< Network epochs skipped since it (not Between).
    bool outage_{ false };                                 ///< In an outage.
    std::set<std::int64_t> missed_;                        ///< Epochs decided missed (0.1 s keys), for "late".
    NetworkHandoverCounters counters_;
};

}  // namespace GnssProcessor
