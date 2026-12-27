#pragma once
/**
 * @file NetworkRegionalWire.hpp
 * @brief The user's regional pair from the product file (cards NIW and RGW): the network ionosphere's table
 *        (@c network.closed_loop.iono_source "wire") and the wet-delay seed's table
 *        (@c network.closed_loop.zwd_prior_source "wire"), filled by one filler, and the producer's events the wire
 *        carries beyond the values.
 *
 * The trace readers take a network run's log folder; this source takes the product records the user replays.  The
 * records carry the traces' numbers at the traces' rounding (@c K positions 4 decimals; @c L elevation 2, slant 6 and
 * each link's integer flag formed by the trace reader's own rule; @c W wet delay 6 decimals and its sigma as
 * @c {:.6e}), so each piece's table holds the same doubles from either source.  The tables are filled through the
 * insertion functions the trace readers call (@c NetworkIonoFile::addLink and @c setPosition;
 * @c NetworkZwdFile::setStations and @c addRow); the plane, its sigma, its error state and the seed read only the
 * tables and do not know which source filled them.
 *
 * One filler, @ref regionalAddEpoch, turns one product record into rows of both tables and into the events below.  The
 * replay calls it for every record at engine start (version 1); the live tail of version 2 is one more call site.
 *
 * The events (standing invariant 7, card RGW section 1), counted by the user:
 *  - the epochs the producer's @c H heartbeat declares withheld, so that a missing network epoch is split into
 *    withheld and not in the product;
 *  - the producer's re-anchor marks of a satellite: an @c R record, a step of one of its code-bias discontinuity
 *    counters (@c B records), an @c E line's @c datum_changed (for the constellations it names, or all), counted
 *    against the plane's active corrections (measure only);
 *  - a change of the posture token @c tropo= in a re-broadcast S line: no @c W record is used from that epoch on;
 *  - the end of the pair: a @c K block that differs from the first (a station gone, new, or moved by more than
 *    @ref kRegionalSiteMoveM), or an S line whose posture differs from the first (@c liono=, @c zwd=, @c tropo=: the
 *    fields that fix what the pair's numbers mean; the other S fields change in normal running and are not read
 *    here).  No @c L or @c W record is used from that record on, for the rest of the run: the plane, without rows,
 *    releases its satellites and the seed has no epoch, so the user goes on without the pair.  One event, named in
 *    one log line.  The full response (the station events of a changed @c K) is open, field-blocking only once a
 *    producer can change its station list without a restart.
 *
 * Differences by design: a withheld epoch has no product, so no @c L or @c W records, where the traces still have
 * rows; and the seed's file source keeps a @c held_out row of @c network_stations.csv in its frame (and as a station
 * without rows), which @c K does not list.
 */

#include "realtime/NetworkIonoFile.hpp"
#include "realtime/NetworkZwdPrior.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkProductRecord;
struct NetworkProducerStatus;

/// What the wire source of the plane kept, for its run-start line.
struct NetworkIonoWireCounts {
    std::size_t records{ 0 };        ///< Product records (epochs) read.
    std::size_t records_linked{ 0 }; ///< ...that carry L records.
    std::size_t rows{ 0 };           ///< L records of the listed receivers.
    std::size_t rows_integer{ 0 };   ///< ...with the integer flag set.
    std::size_t epochs{ 0 };         ///< Distinct epochs with a row of a listed receiver.
    std::size_t sites{ 0 };          ///< Listed receivers with a K record (a position).
    std::size_t rows_after_end{ 0 }; ///< L records of the listed receivers not used: the pair had ended.
};

/// What the wire source of the seed kept, for its run-start line.
struct NetworkZwdWireCounts {
    std::size_t records{ 0 };          ///< Product records (epochs) read.
    std::size_t records_with_w{ 0 };   ///< ...that carry W records.
    std::size_t stations{ 0 };         ///< Stations of the table (the first K block, the user's own left out).
    std::size_t rows{ 0 };             ///< W records kept.
    std::size_t rows_dropped{ 0 };     ///< W records not kept: the user's own station, a station without a K record or a sigma not above 0.
    std::size_t rows_after_posture{ 0 };///< W records not used because the posture changed before them.
    std::size_t k_blocks{ 0 };         ///< Records carrying K records (the first is read; a later one is compared).
    std::size_t rows_after_end{ 0 };   ///< W records not used: the pair had ended.
};

/// The distance (m) by which a station of a later K block may differ from the first block before the pair ends.
constexpr double kRegionalSiteMoveM = 1.0;

/// Causes of a re-anchor mark (bits of RegionalWireEvents::reanchor).
enum RegionalReanchorCause : unsigned {
    kReanchorRetro = 1u,   ///< An R record names the satellite.
    kReanchorCode  = 2u,   ///< A code-bias discontinuity counter of the satellite (a B record) steps.
    kReanchorDatum = 4u,   ///< The E line's datum_changed, for the satellite's constellation (or all).
};

/// The producer's events the wire carries beyond the values.
struct RegionalWireEvents {
    /// Epoch (continuous GPS seconds to 0.1 s) -> satellite -> causes (RegionalReanchorCause bits).
    std::map<std::int64_t, std::map<std::string, unsigned>> reanchor;
    std::set<std::int64_t> withheld;   ///< Epochs (0.1 s) the producer's H heartbeat declares withheld.
    std::string tropo;                 ///< The posture of the first tropo= token (empty before one).
    int posture_changes{ 0 };          ///< tropo= tokens that differ from the first.
    double posture_changed_s{ 0.0 };   ///< Continuous GPS seconds of the first epoch after the first change.
    bool pair_ended{ false };          ///< A K block or an S posture differed from the first: the pair ended.
    double pair_ended_s{ 0.0 };        ///< Continuous GPS seconds of the record that ended it.
    std::string pair_end_what;         ///< What differed ("K: MTCL00USA moved 10.00 m; ARLN00USA gone").

    /// The key of an epoch: continuous GPS seconds to 0.1 s, as the seed's table keys it.
    static std::int64_t keyOf(double gps_seconds);
    /// True when the producer's heartbeat declared the epoch withheld.
    bool withheldAt(double gps_seconds) const;
    /// The re-anchor marks of the epoch (satellite -> causes); null without any.
    const std::map<std::string, unsigned>* reanchorAt(double gps_seconds) const;
};

/// The tables one product epoch fills, and the filler's state across records.
struct RegionalWireFill {
    NetworkIonoFile* iono{ nullptr };          ///< The plane's table (iono_source "wire"), or null.
    std::set<std::string> iono_stations;       ///< The plane's listed receivers.
    NetworkIonoWireCounts iono_counts;         ///< What the plane's table kept.
    NetworkZwdFile* zwd{ nullptr };            ///< The seed's table (zwd_prior_source "wire"), or null.
    std::string zwd_exclude;                   ///< The user's own station, left out of the seed's table.
    NetworkZwdWireCounts zwd_counts;           ///< What the seed's table kept.
    bool zwd_declared{ false };                ///< An S line declared zwd=1.
    bool iono_declared{ false };               ///< An S line declared liono=1.
    RegionalWireEvents events;                 ///< The producer's events.
    // The filler's own state across records.
    std::set<std::string> iono_with_rows;      ///< Listed receivers with an L record.
    std::set<std::string> iono_with_site;      ///< Listed receivers with a K record.
    std::set<double> iono_epochs;              ///< Epochs with an L record of a listed receiver.
    bool zwd_stations_set{ false };            ///< The seed's table has its stations (the first K block).
    bool posture_frozen{ false };              ///< A posture change was seen: no W record is used after it.
    bool k_first_set{ false };                 ///< The first K block is known.
    std::map<std::string, std::array<double, 3>> k_first;   ///< The first K block's stations and positions.
    bool s_posture_set{ false };               ///< The first S posture is known.
    std::string s_posture;                     ///< The first S posture ("liono=1 zwd=1 tropo=gpt3/nmf/off").
    std::map<std::string, int> code_disc_last; ///< "sat|signal" -> its last code-bias discontinuity counter.
};

/**
 * @brief Add one product record to the tables of @p fill and to its events (the one filler of card RGW).
 *
 * In order: the S refresh the record carries (zwd=1; the first tropo= is the posture, a later different one is a
 * change that stops the W records from this record on; an S posture or a K block that differs from the first ends the
 * pair, file comment); the K records (the plane: the listed receivers' positions; the seed: the first K block sets
 * its stations, the user's own left out); the L records of the listed receivers (the epoch is the E line's week x
 * 604800 + tow); the W records; the re-anchor marks (R, a code-bias counter step against its value in an earlier
 * record, E datum_changed).
 * @param rec   One product record (NetworkProductReader::read).
 * @param fill  The tables, their counts and the events (written).
 */
void regionalAddEpoch(const NetworkProductRecord& rec, RegionalWireFill& fill);

/**
 * @brief Take the head of the product, its S line and the stations of its first K block, before any epoch's rows
 *        (card RGW version 2: the tables grow at each handover, and the engine's start needs the stations and the
 *        posture).  Counts nothing: the record's own @ref regionalAddEpoch at its handover counts it, and takes its
 *        S line and K block again as nothing new.
 * @param rec   The product's first record (the one carrying the header's S line and the first K block).
 * @param fill  The tables and the events (written).
 */
void regionalAddHead(const NetworkProductRecord& rec, RegionalWireFill& fill);

/**
 * @brief Check the head of the plane's growing table (card RGW version 2): the S line declares @c liono=1 and every
 *        listed receiver has a K position.  A listed receiver without an L record is counted at run end
 *        (@ref regionalGrowingRunEndLine), since the rows are not known at the start.
 * @param fill   The fill after @ref regionalAddHead.
 * @param error  Set to the reason on failure; empty on success.
 */
void regionalCheckIonoHead(const RegionalWireFill& fill, std::string& error);

/**
 * @brief Check the head of the seed's growing table (card RGW version 2): the S line declares @c zwd=1 and the first
 *        K block names a station other than the user's own.  The W rows are counted at run end.
 * @param fill   The fill after @ref regionalAddHead.
 * @param error  Set to the reason on failure; empty on success.
 */
void regionalCheckZwdHead(const RegionalWireFill& fill, std::string& error);

/**
 * @brief The growing tables' run-end line (card RGW version 2): what the handovers put in each armed table, and the
 *        listed receivers of the plane that never had an L record.
 * @param fill  The fill at run end.
 * @return The line.
 */
std::string regionalGrowingRunEndLine(const RegionalWireFill& fill);

/**
 * @brief Note one producer heartbeat: a withheld epoch is kept in the events.
 * @param status  One H heartbeat (NetworkProductReader::read collects them).
 * @param fill    The events (written).
 */
void regionalAddStatus(const NetworkProducerStatus& status, RegionalWireFill& fill);

/**
 * @brief Close the plane's table: every listed receiver must have an L record (as the trace reader needs a row).
 * @param fill   The fill (its plane counts completed).
 * @param error  Set to the reason on failure; empty on success.
 */
void regionalFinishIono(RegionalWireFill& fill, std::string& error);

/**
 * @brief Close the seed's table: the product must declare zwd=1, carry K records and keep at least one W record.
 * @param fill   The fill.
 * @param error  Set to the reason on failure; empty on success.
 */
void regionalFinishZwd(const RegionalWireFill& fill, std::string& error);

/**
 * @brief Build the user's network-ionosphere table from product records (the filler with the plane's table only).
 *
 * Keeps the @c L records of the listed receivers and the positions of their @c K records.  Fails, as the trace reader
 * does, when a listed receiver has no row.
 *
 * @param records   The product records, in file order (@c NetworkProductReader::read).
 * @param stations  Receivers to keep (nine-character names as the network writes them).
 * @param[out] counts  What was kept.
 * @param[out] error   Why the build failed (a listed receiver with no L record); empty on success.
 * @return The table; empty when @p error is set.
 */
NetworkIonoFile networkIonoFileFromProducts(const std::vector<NetworkProductRecord>& records,
                                            const std::vector<std::string>& stations, NetworkIonoWireCounts& counts,
                                            std::string& error);

/**
 * @brief Build the seed's table from product records (the filler with the seed's table only).
 * @param records          The product records, in file order.
 * @param exclude_station  The user's own station, left out of the table.
 * @param[out] counts      What was kept.
 * @param[out] error       Why the build failed (regionalFinishZwd); empty on success.
 * @return The table; empty when @p error is set.
 */
NetworkZwdFile networkZwdFileFromProducts(const std::vector<NetworkProductRecord>& records,
                                          const std::string& exclude_station, NetworkZwdWireCounts& counts,
                                          std::string& error);

/**
 * @brief The troposphere posture a product's @c tropo= token states ("<a priori>/<mapping>/<gradients>"; the gradients
 *        are the network stations' own, network.estimate_tropo_gradients).
 * @param token  The token's value.
 * @param[out] out  The posture (@c gradients_from names the token).
 * @return False when the token does not hold three non-empty fields.
 */
bool regionalParseTropo(const std::string& token, ZwdTroposphere& out);

/**
 * @brief One line for the run start: the receivers, the records read, the rows and their integer share.
 * @param stations  The listed receivers.
 * @param counts    What the build kept.
 * @return The line.
 */
std::string networkIonoWireRunStartLine(const std::vector<std::string>& stations, const NetworkIonoWireCounts& counts);

/**
 * @brief One line for the run start of the seed's wire source: stations, records, rows kept and dropped, posture.
 * @param counts  What the build kept.
 * @param events  The events (posture and its changes).
 * @return The line.
 */
std::string networkZwdWireRunStartLine(const NetworkZwdWireCounts& counts, const RegionalWireEvents& events);

/// The user's counts of the wire's events (the run-end line of card RGW).
struct RegionalWireUserCounts {
    long plane_missing{ 0 };            ///< Plane: user epochs without a network epoch.
    long plane_missing_withheld{ 0 };   ///< ...of them withheld by the producer.
    long seed_missing{ 0 };             ///< Seed: unseeded epochs without a network epoch.
    long seed_missing_withheld{ 0 };    ///< ...of them withheld by the producer.
    long plane_after_end{ 0 };          ///< Plane: user epochs without a network epoch after the pair ended.
    long seed_after_end{ 0 };           ///< Seed: unseeded epochs without a network epoch after the pair ended.
    std::array<long, 3> marks{};        ///< Re-anchor marks at the user's plane epochs (satellite-epochs) by cause: R, B, E.
    std::array<long, 3> active{};       ///< ...at a satellite whose plane correction was active at the previous epoch.
    std::array<long, 3> left_active{};  ///< ...of them, the correction still active after this epoch's decision.
    long active_any{ 0 };               ///< Satellite-epochs with a mark at an active correction (any cause).
    long left_active_any{ 0 };          ///< ...of them, the correction still active after the decision.
};

/**
 * @brief Count one plane epoch's re-anchor marks against the plane's active corrections (measure only).
 * @param events         The wire's events.
 * @param gps_seconds    The user's epoch.
 * @param active_before  Satellites whose correction was active at the user's previous plane epoch.
 * @param active_after   Satellites whose correction is active after this epoch's decision.
 * @param counts         The counts (written).
 */
void regionalCountReanchor(const RegionalWireEvents& events, double gps_seconds,
                           const std::set<std::string>& active_before, const std::set<std::string>& active_after,
                           RegionalWireUserCounts& counts);

/**
 * @brief The run-end line of the wire's events: missing epochs by kind, re-anchor marks, posture changes.
 * @param events      The wire's events.
 * @param counts      The user's counts.
 * @param plane_wire  The plane reads the wire.
 * @param seed_wire   The seed reads the wire.
 * @return The line.
 */
std::string regionalWireRunEndLine(const RegionalWireEvents& events, const RegionalWireUserCounts& counts,
                                   bool plane_wire, bool seed_wire);

/**
 * @brief The one log line of the pair's end (card RGW): when, and what differed.
 * @param events  The wire's events (pair_ended set).
 * @return The line.
 */
std::string regionalPairEndLine(const RegionalWireEvents& events);

/// The stations' presence events of one regional table over the user's span (counted from the table, both sources).
struct RegionalStationEvents {
    std::size_t epochs{ 0 };                ///< Table epochs in the span.
    std::map<std::string, int> absent;      ///< Station -> epochs without a row after its first row in the span.
    std::map<std::string, int> returns;     ///< Station -> returns (a row again after epochs without one).
    std::vector<std::string> entered;       ///< Stations whose first row is after the span's first epoch.
    std::vector<std::string> left;          ///< Stations whose last row is before the span's last epoch.
    std::vector<std::string> never;         ///< Stations of the table without a row in the span.
};

/**
 * @brief The stations' presence events over a sequence of table epochs.
 * @param stations  The table's stations (the roster).
 * @param presence  Per table epoch in the span, in time order: the stations with a row.
 * @return The events.
 */
RegionalStationEvents regionalStationEvents(const std::vector<std::string>& stations,
                                            const std::vector<std::vector<std::string>>& presence);

/**
 * @brief The run-end text of one table's station events.
 * @param table  The table's name in the line ("plane", "seed").
 * @param ev     The events.
 * @return The line.
 */
std::string regionalStationEventsLine(const char* table, const RegionalStationEvents& ev);

/// The user's regional wire: the two tables before the engine takes them, the fill and the counts (engine run state).
struct RegionalWireUser {
    NetworkIonoFile iono;            ///< The plane's table until initNetworkIonoFile_ takes it.
    NetworkZwdFile zwd;              ///< The seed's table until initNetworkZwdPrior_ takes it.
    RegionalWireFill fill;           ///< The fill (its pointers aim at the two tables above; growing: at the engine's).
    bool growing{ false };           ///< The tables grow at each handover (network.closed_loop.epoch_wait_s > 0).
    RegionalWireUserCounts counts;   ///< The user's counts of the wire's events.
    bool pair_end_logged{ false };   ///< The pair's end was logged (once).
};

/// Run state of the user's regional pair, the plane and the seed.
struct RegionalWireState {
    /// The product records of the wire sources (network.closed_loop.iono_source and zwd_prior_source "wire", cards
    /// NIW, RGW): not owned, set by setRegionalWireRecords before initialize; null otherwise.
    const std::vector<NetworkProductRecord>* records{ nullptr };
    /// The producer's H heartbeats of those records (the withheld epochs): not owned; null otherwise.
    const std::vector<NetworkProducerStatus>* statuses{ nullptr };
    /// The wire sources' fill, events and the user's counts of them (card RGW); null unless a wire source is armed.
    std::unique_ptr<RegionalWireUser> wire;
    /// The satellites whose plane correction was active at the previous plane epoch (the re-anchor counter).
    std::set<std::string> plane_active;
    /// The user's span of plane and seed epochs, continuous GPS seconds (the station events; NaN before the first).
    double plane_first_s{ std::numeric_limits<double>::quiet_NaN() };
    double plane_last_s{ std::numeric_limits<double>::quiet_NaN() };
    double seed_first_s{ std::numeric_limits<double>::quiet_NaN() };
    double seed_last_s{ std::numeric_limits<double>::quiet_NaN() };
};

}  // namespace GnssProcessor
