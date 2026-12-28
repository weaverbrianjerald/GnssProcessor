#pragma once
/**
 * @file ClosedLoopUser.hpp
 * @brief The user of a network-mode file's held-out station, one build for both of its drivers: the replay of a
 *        finished product file (@c Application::runConsumerReplay) and the live user
 *        (@c Application::runClosedLoopLive, @c network.closed_loop.live).
 *
 * Both drivers go through the functions of this file, so the two users cannot drift apart: the configuration
 * (@ref closedLoopUserConfig: @c GnssConfig::deriveClosedLoopConsumerConfig, with the station's RINEX file as the
 * source of the header), the check of the product's S line, the engine and its wiring (the owned correction store and
 * its emitter, the regional pair, the wire chain, the per-satellite readout), the trace files, the handover of the
 * network records (realtime/NetworkEpochHandover.hpp), the observation window (the start offset and the maximum
 * duration, the producer's rule), one epoch through the filter with its trace rows, and the run end.  Only the input
 * differs:
 *
 *   input             | the replay                                 | the live user
 *   ------------------|--------------------------------------------|----------------------------------------------
 *   observations      | the station's RINEX file (MultiRinexSync)  | the receiver's SBF stream (realtime section)
 *   network records   | the whole file, staged at the start        | the file as the producer writes it, appended
 *                     |                                            | at each poll of its tail
 *   the regional pair | every record at the start (wait 0), or the | the first record at the start, then each
 *                     | first record and then each handover        | handover (epoch_wait_s above 0)
 *
 * An epoch the handover skips (off the network's grid, missed or withheld) never reaches the filter.  Its loss-of-lock
 * flags reach the next epoch that runs, by one owner for each cadence (network.closed_loop.cadence): under
 * "every_epoch" this file carries them, OR-ed, into the same satellite's same observable at the next epoch that runs
 * where that observable holds a value (@ref closedLoopLliCarry, @ref closedLoopLliApply), the rule of the 30 s files
 * decimated from 1 s ones (os_decimate.py); under "network_epochs" the skipped epoch goes to the engine, whose buffer
 * folds its flags into the next update while the carry gives the seconds between (card U1S).  With a wait of 0 no
 * epoch is skipped.
 */

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "products/BrdcClockApriori.hpp"
#include "products/BrdcRecordFeed.hpp"
#include "products/ContractRunningCheck.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/ArObserve.hpp"
#include "realtime/NetworkEpochHandover.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>

#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

/// One observation epoch of the user's receiver.
struct ClosedLoopUserEpoch {
    GnssTime time;                         ///< The epoch.
    std::vector<RinexObservation> obs;     ///< The receiver's observations; empty when the epoch has none of them.
    /// Under the cadence "network_epochs" with a wait: the carry already gave this epoch at its arrival, and its
    /// network epoch's update or skip follows when the handover decides it.
    bool carried_on_arrival{ false };
};

/// What the user is given of the network's product file at its start.
struct ClosedLoopUserWire {
    SbasisContract contract;                                         ///< The file's S line (present false: a v1 wire).
    const std::vector<NetworkProductRecord>* records{ nullptr };     ///< The replay: every record (outlives the user).
    const std::vector<NetworkProducerStatus>* statuses{ nullptr };   ///< The replay: every heartbeat (outlives it).
    std::vector<NetworkProductRecord> head;                          ///< The live user: the first record.
    std::unique_ptr<BrdcClockApriori> nbp_feed;                      ///< The replay of a native broadcast-clock wire.
    std::unique_ptr<BrdcRecordFeed> brdc_feed;                       ///< The replay of a broadcast orbit and clock wire.
};

/// One hour's position errors, reported as level bands (a slope fitted over the series is not a valid summary).
struct ClosedLoopHourBand {
    std::size_t n{ 0 };                                          ///< Rows.
    double sum{ 0.0 };                                           ///< Sum of the values.
    double min{ std::numeric_limits<double>::max() };            ///< Smallest value.
    double max{ -std::numeric_limits<double>::max() };           ///< Largest value.
    std::vector<double> vals;                                    ///< The values, for the median and the 95th percentile.
    /// Add one value.
    void add(double v);
    /// The mean (0 without rows).
    double mean() const;
    /// The quantile @p q in [0, 1], interpolated (0 without rows); sorts the values.
    double quantile(double q);
};

/// The loss-of-lock flags of skipped epochs, by satellite and observable, not yet given to an epoch that ran.
using ClosedLoopLliCarry = std::map<std::pair<std::string, std::string>, int>;

/**
 * @brief Keep the loss-of-lock flags of a skipped epoch's observations: each nonzero flag of an observable that holds
 *        a value is OR-ed into @p carry under its satellite and observable.
 * @param carry  The flags carried.
 * @param obs    The skipped epoch's observations.
 * @return The number of flags kept from this epoch.
 */
std::size_t closedLoopLliCarry(ClosedLoopLliCarry& carry, const std::vector<RinexObservation>& obs);

/**
 * @brief Give the carried flags to an epoch that runs: each observable that holds a value takes the flags carried
 *        under its satellite and observable, OR-ed into its own, and they leave @p carry; an observable without a
 *        value leaves them for a later epoch.
 * @param carry  The flags carried.
 * @param obs    The epoch's observations (written).
 * @return The number of observables that took carried flags.
 */
std::size_t closedLoopLliApply(ClosedLoopLliCarry& carry, std::vector<RinexObservation>& obs);

/**
 * @brief The loss-of-lock flags of an epoch the handover skips, by their one owner for each cadence
 *        (network.closed_loop.cadence).  Under "every_epoch" they are kept in @p carry for the next epoch that runs
 *        (@ref closedLoopLliCarry).  Under "network_epochs" the skipped epoch goes to the engine, whose buffer ORs its
 *        flags into the next update (card U1S), and @p carry is left alone: the flags are never OR-ed by both.
 * @param carry                      The flags carried by the shared user.
 * @param obs                        The skipped epoch's observations.
 * @param cadence_at_network_epochs  The engine runs the cadence "network_epochs".
 * @return The number of flags kept by the shared user (0 under "network_epochs").
 */
std::size_t closedLoopSkippedFlags(ClosedLoopLliCarry& carry, const std::vector<RinexObservation>& obs,
                                   bool cadence_at_network_epochs);

/**
 * @brief The user (see the file comment).  Built by @ref closedLoopUserOpen and held by pointer: the engine holds a
 *        reference to @ref config and a pointer to @ref store, so the object never moves.
 */
struct ClosedLoopUser {
    /// @param user_config The user's configuration (@ref closedLoopUserConfig).
    explicit ClosedLoopUser(GnssConfig user_config) : config(std::move(user_config)) {}
    ClosedLoopUser(const ClosedLoopUser&) = delete;              ///< Not copyable (the engine refers to members).
    ClosedLoopUser& operator=(const ClosedLoopUser&) = delete;   ///< Not assignable. @return Not applicable.

    std::string who;                           ///< The prefix of every log line ("Consumer replay", "Live user").
    std::string end_tag;                       ///< The tag of the engine's run-end summaries ("end of replay", ...).
    std::shared_ptr<spdlog::logger> log;       ///< The main log.
    const GnssConfig* file{ nullptr };         ///< The network-mode file's configuration (outlives the user).
    std::filesystem::path log_dir;             ///< Where the trace files go.
    GnssConfig config;                         ///< The user's configuration; the engine refers to it.
    std::vector<NetworkProductRecord> head;    ///< The live user's first record (the regional pair's head).
    SsrCorrectionStore store;                  ///< The owned correction store the engine reads.
    NetworkProductEmitter emitter;             ///< The replay emitter of the file's contract (fills the store).
    std::unique_ptr<BrdcClockApriori> nbp_feed;   ///< The native broadcast-clock wire's feed (the replay only).
    std::unique_ptr<BrdcRecordFeed> brdc_feed;    ///< The broadcast orbit and clock wire's feed (brdc_rts, the replay only).
    bool brdc_wire{ false };                      ///< The file's S line declares the broadcast orbit and clock ("brdc:").
    /// The file carries its stamped broadcast records (the A records, S line brdcrec=1).  The live user inserts them
    /// into the broadcast store at each handover; the replay, whose store the navigation file feeds, compares them
    /// with that file's records.
    bool brdc_records{ false };
    long long brdc_records_inserted{ 0 };         ///< A records inserted into the store (the live user).
    long long brdc_records_equal{ 0 };            ///< A records equal to the navigation file's record (the replay).
    long long brdc_records_differ{ 0 };           ///< A records unlike the file's record of their IODE and toc.
    long long brdc_records_missing{ 0 };          ///< A records with no record of their IODE and toc in the file.
    /// The navigation file's records by (satellite, IODE), for that comparison; built at the first A record.
    std::map<std::pair<std::string, int>, std::vector<int>> nbp_feed_index;
    std::unique_ptr<RealTimeEngine> engine;    ///< The user's engine.
    bool observe_on{ false };                  ///< The observe-mode integer search is armed.
    WireChainContext wire_chain;               ///< The wire's integer-frame declarations for that search.
    bool regional_growing{ false };            ///< The regional pair's tables grow at each handover.
    std::unique_ptr<NetworkEpochQueue> handover;   ///< The network records not yet handed over.
    double first_record_s{ 0.0 };              ///< The first record's epoch (nothing runs before it).
    std::size_t records_total{ 0 };            ///< Records staged or appended.
    std::size_t statuses_total{ 0 };           ///< Heartbeats staged or appended.

    // The trace files (closed_loop_trace.csv and its companions; unarmed ones are not opened).
    std::ofstream cl_trace, cl_sat_trace, cl_held_trace, cl_pfs_trace, cl_ar_fix_trace, cl_ar_epoch_trace;
    long long n_cst_rows{ 0 }, n_cst_epochs{ 0 }, n_held_rows{ 0 }, n_pfs_rows{ 0 };
    long long n_ar_trace_rows{ 0 }, n_ar_trace_epochs{ 0 };

    Eigen::Vector3d truth{ Eigen::Vector3d::Zero() };   ///< The station's coordinates at the antenna reference point.
    Coordinates::Llh truth_llh{};                       ///< The same, geodetic.

    // The observation window and the run's counters.
    double sync_tol{ 0.5 };
    double start_offset_s{ 0.0 }, max_duration_s{ 0.0 };
    double start_anchor_s{ -1.0 }, dur_anchor_s{ -1.0 };
    bool dur_anchored{ false };
    bool window_over{ false };
    std::size_t n_h_pushed{ 0 };
    double last_status_pushed_s{ -1.0 };
    std::size_t n_processed{ 0 }, n_no_products{ 0 }, n_ar_ran{ 0 }, n_ar_fixed{ 0 };
    long long sum_fixed{ 0 };
    double first_fix_tow{ -1.0 };
    int first_fix_week{ -1 };
    std::map<int, ClosedLoopHourBand> band_3d, band_up;
    std::deque<double> recent_err3d;
    double hour0_s{ -1.0 };
    std::size_t n_rx_missing{ 0 };                 ///< Epochs without the user's receiver (wait above 0).
    std::deque<ClosedLoopUserEpoch> pending;       ///< Epochs waiting for their network epoch (wait above 0).
    double newest_obs_s{ -std::numeric_limits<double>::infinity() };   ///< The newest observation epoch seen.
    ClosedLoopLliCarry lli_carry;                  ///< Loss-of-lock flags of skipped epochs.
    std::size_t n_lli_kept{ 0 }, n_lli_given{ 0 }; ///< Flags kept from skipped epochs; observables that took them.
    bool contract_check_on{ false };               ///< The running check of the S line (contract_check_running).
    ContractRunningCheck contract_check;           ///< Its state and counters.
    double last_record_s{ -1.0 };                  ///< Data time of the last record handed over (with the check).
};

/**
 * @brief Why the closed-loop station cannot serve a user (empty: it can): it needs a name, a RINEX file (the header:
 *        antenna, eccentricity, approximate position) and its coordinates (the truth the position is graded on).
 *        The live user of a receiver without a file takes the header from the station's keys instead (antenna,
 *        radome, antenna_delta_hen, approx_position_ecef, receiver_type), never both.
 * @param cl   The closed-loop settings.
 * @param live The live user (network.closed_loop.live), which may have no RINEX file.
 * @return The reason, or an empty string.
 */
std::string closedLoopUserStationProblem(const ClosedLoopConfig& cl, bool live = false);

/**
 * @brief The note that @c network.closed_loop.consume_network_iono is inert for a user that reads the network's records
 *        from a product (the SH-VTEC slant ionosphere is an in-process supply with no record on the wire): the user
 *        floats its own ionosphere.  Empty when the key is off.
 * @param cl      The closed-loop settings.
 * @param reader  What reads the product, in the sentence ("a file replay", "the live user").
 * @return The note, without the log prefix, or an empty string.
 */
std::string closedLoopUserInertIonoNote(const ClosedLoopConfig& cl, const std::string& reader);

/**
 * @brief The user's configuration: @c GnssConfig::deriveClosedLoopConsumerConfig of the network-mode file, with the
 *        station's RINEX file as its observation file (the engine reads only its header).  The one configuration of
 *        both users.
 * @param file The network-mode file's configuration.
 * @return The user's configuration.
 */
GnssConfig closedLoopUserConfig(const GnssConfig& file);

/**
 * @brief The line of the user's ten settings that matter, printed at the start so that a log shows them: the regional
 *        pair (ionosphere, wet-delay seed), the keep tests, the ratio, the station check, the cadence, the wait, the
 *        outage, the elevation mask and the fixing mask.
 * @param user_config The user's configuration (@ref closedLoopUserConfig).
 * @return The line, without the prefix.
 */
std::string closedLoopUserSettingsLine(const GnssConfig& user_config);

/**
 * @brief The line of four settings the user can have otherwise than its file states them, each beside the file's: the
 *        rule that picks a band's tracking signal, the variance of a code signal without a bias, the age limit on the
 *        network's code and phase biases, and the elevation mask.  @c GnssConfig::deriveClosedLoopConsumerConfig sets
 *        the first three, so a reader of the file alone would take the user for another receiver.
 * @param file        The network-mode file's configuration.
 * @param user_config The user's configuration, derived from it.
 * @return The line, without the prefix.
 */
std::string closedLoopUserReplacedLine(const GnssConfig& file, const GnssConfig& user_config);

/**
 * @brief Check the product's S line against what this user and this binary implement (the wind-up model revision and
 *        mode pinned, the clock pivot left out), and admit or refuse a wire without one
 *        (@c network.replay_allow_undeclared_wire).  A mismatch warns and does not refuse.
 * @param file      The network-mode file's configuration.
 * @param contract  The file's S line.
 * @param source    The product file's path (for the refusal).
 * @param who       The log prefix.
 * @param log       The logger.
 * @return False when the wire is refused.
 */
bool closedLoopUserCheckContract(const GnssConfig& file, const SbasisContract& contract, const std::string& source,
                                 const std::string& who, spdlog::logger& log);

/**
 * @brief Build the user: its configuration, the engine and its wiring, the trace files, the truth and the handover.
 *        Logs the settings line.  The live user (no @c wire.records) is refused a native broadcast-clock wire and a
 *        wire source of the regional pair with a wait of 0 (its tables are filled from the whole file at the start).
 * @param file         The network-mode file's configuration (outlives the user).
 * @param wire         The product file as known at the start (its feed is taken).
 * @param log_dir      Where the trace files go.
 * @param log_manager  The loggers.
 * @param who          The log prefix.
 * @param end_tag      The tag of the engine's run-end summaries.
 * @return The user, or null after a logged error.
 */
std::unique_ptr<ClosedLoopUser> closedLoopUserOpen(const GnssConfig& file, ClosedLoopUserWire& wire,
                                                   const std::filesystem::path& log_dir, LogManager& log_manager,
                                                   const std::string& who, const std::string& end_tag);

/**
 * @brief Append the records and heartbeats a live tail read, in file order, and decide the epochs they complete.
 * @param user      The user.
 * @param records   The records.
 * @param statuses  The heartbeats.
 */
void closedLoopUserAppend(ClosedLoopUser& user, std::vector<NetworkProductRecord> records,
                          const std::vector<NetworkProducerStatus>& statuses);

/**
 * @brief One observation epoch: before the first record it is passed over; then the window (the start offset and the
 *        maximum duration); then the handover and the filter, at once (wait 0) or when its network epoch is decided.
 * @param user   The user.
 * @param epoch  The epoch, in time order.
 * @return False once the window is over (the caller stops reading).
 */
bool closedLoopUserEpoch(ClosedLoopUser& user, ClosedLoopUserEpoch epoch);

/**
 * @brief The virtual station's epoch: the network's records up to it are handed over and the engine predicts; no filter
 *        runs.
 * @param user   The user.
 * @param time   The epoch, in time order.
 * @param wanted The satellites and signals asked for (@c RealTimeEngine::predictObservations).
 * @return What the engine predicts at the user's place.
 */
std::vector<PredictedSatellite> closedLoopUserPredict(ClosedLoopUser& user, const GnssTime& time,
                                                      const std::vector<RinexObservation>& wanted);

/**
 * @brief The virtual station's run end: the engine's own run-end lines (what the ionosphere and the wet delay gave).
 * @param user The user.
 */
void closedLoopUserPredictEnd(const ClosedLoopUser& user);

/**
 * @brief The run end: the waiting epochs decided on what the file holds, the trace files flushed, the run-end lines
 *        and the hourly bands (consumer_replay_hourly.csv).
 * @param user The user.
 * @return 0, or 1 for an inert run (no epoch processed, or no record handed over).
 */
int closedLoopUserEnd(ClosedLoopUser& user);

} // namespace GnssProcessor
