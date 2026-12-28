#pragma once
/**
 * @file LinkIono.hpp
 * @brief The network's slant ionosphere on the wire (@c network.emit_link_iono): the facts one epoch
 *        gathers for the product file's @c K and @c L records, and the seam that writes them.
 *
 * Four stages of the epoch supply the facts where they already form them, the first three as the traces carry them:
 *  - the ring fix's decision stage (network/ar/RingFixDecide.cpp): each link it holds or decides this epoch, by the
 *    rule that writes the @c state column of network_ring_fix.csv;
 *  - the ionosphere trace stage (network/diag/IonoDiag.cpp): each link's slant value, as network_ionosphere.csv has it;
 *  - the chain election's record of this epoch (@c EpochEvents::PhaseDatum::chain): the pinned bands, the rows of
 *    network_chain_edges.csv with a pin target;
 *  - the link ionosphere screen (network/ar/RingFixScreen.cpp, @c network.ring_fix.link_iono_screen): the links it
 *    names this epoch, whose integer flag it withdraws.  The user's file source, which reads the traces, keeps it.
 * The seam @ref networkEmitLinkIono then writes, after an emitted epoch's records, the stations' @c K records when due
 * (below) and one @c L record per link, its integer flag set when the ring fix holds or decides the link or the chain
 * pins two of its bands.  A withheld epoch writes nothing (it has no product).
 *
 * The station wet delays travel the same way (@c network.emit_zwd): the trace stage notes each station's
 * wet delay and its sigma, the two numbers network_zwd.csv writes, and the seam writes one @c W record per station
 * after the @c L records.  Either key writes the @c K records (again after a periodic re-broadcast with
 * @c network.emit_epoch_end); the @c L records need @c network.emit_link_iono, the @c W records @c network.emit_zwd.
 *
 * Standing condition: a live stream gets @c network.emit_link_iono or @c network.emit_zwd only when every reader of
 * that stream is of a build that knows the @c K, @c L and @c W records; a reader of an older build flags them as
 * unknown records and its live tail turns unhealthy.
 */

#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;

/// One (station, satellite) slant value of this epoch, as the ionosphere trace stage forms it.
struct NetworkLinkIonoValue {
    std::string sat;                  ///< Satellite identifier ("G05").
    double      elevation_deg{0.0};   ///< Elevation at the station (degrees).
    double      x_r{0.0};             ///< The solved correction to the slant state's seed (m, GPS L1).
    double      x_lin{0.0};           ///< The slant state's seed (m, GPS L1); the slant is x_lin + x_r.
};

/// One station's wet delay of this epoch for the wire, the two numbers of its network_zwd.csv row.
struct NetworkZwdWireValue {
    double zwd_m{0.0};   ///< The zenith wet delay (m): the ZWD column's x_lin plus its solved correction.
    double std_m{0.0};   ///< Its formal sigma (m): the square root of the reconstructed variance.
};

/// Run counters of the wet-delay records (the run-end line of network.emit_zwd).
struct NetworkZwdWireCounters {
    long long epochs{0};     ///< Emitted epochs that carried W records.
    long long rows{0};       ///< W records written.
    long long sites{0};      ///< Stations of the first K block (a repeated block counts in k_rebroadcasts).
    long long withheld{0};   ///< Emitted epochs with no open product file: no W records (withheld epochs end before).
};

/// Run counters of the link-ionosphere records (the run-end line).
struct NetworkLinkIonoCounters {
    long long epochs{0};          ///< Emitted epochs with an open product file while the key is armed, links or not.
    long long links{0};           ///< L records written.
    long long links_integer{0};   ///< ...with the integer flag set.
    long long from_ring_fix{0};   ///< ...set by the ring fix (held or decided).
    long long from_chain{0};      ///< ...set by two chain-pinned bands (and not by the ring fix).
    long long sites{0};           ///< Stations of the first K block (a repeated block counts in k_rebroadcasts).
    long long withheld{0};        ///< Emitted epochs without an open product file whose ring-fix marks were dropped.
};

/// The facts of one epoch on their way to the wire, and the run's counters (run state in the setup's product sinks,
/// beside the product writer).
struct NetworkLinkIonoWire {
    bool   sites_written{false};                                    ///< The K records are in the file.
    bool   sites_again{false};                                      ///< A periodic contract re-broadcast was written this epoch: K follows it (network.emit_epoch_end).
    long long epoch_ends{0};                                        ///< Z records written (network.emit_epoch_end).
    long long k_rebroadcasts{0};                                    ///< K blocks repeated after a periodic re-broadcast.
    double epoch_s{std::numeric_limits<double>::quiet_NaN()};       ///< Continuous GPS seconds of the facts below.
    std::set<std::pair<int, std::string>> ring_integer;             ///< (station, satellite) the ring fix holds or decides this epoch.
    std::set<std::pair<int, std::string>> withdrawn;                ///< (station, satellite) whose integer mark the link ionosphere screen withdraws this epoch.
    std::vector<std::pair<int, NetworkLinkIonoValue>> values;       ///< (station, value) in the trace's order.
    std::vector<std::pair<int, NetworkZwdWireValue>> zwd;           ///< (station, wet delay) in the trace's order.
    NetworkLinkIonoCounters counters;                               ///< Run counters.
    NetworkZwdWireCounters zwd_counters;                            ///< Run counters of the W records.
};

/**
 * @brief Make @p wire hold the facts of the epoch at @p epoch_s: the facts of any other epoch are dropped.
 * @param wire     The facts.
 * @param epoch_s  Continuous GPS seconds of the epoch the caller is about to note.
 */
void linkIonoOpenEpoch(NetworkLinkIonoWire& wire, double epoch_s);

/**
 * @brief Continuous GPS seconds of an epoch, as every stage of this module keys it.
 * @param week  GPS week.
 * @param tow   Seconds of the week.
 * @return week x 604800 + tow.
 */
double linkIonoEpochSeconds(int week, double tow);

/**
 * @brief Write this epoch's link-ionosphere and wet-delay records (file banner) and drop the epoch's facts.
 *
 * With @c network.emit_epoch_end the epoch ends with its @c Z record, and the stations' @c K records follow a periodic
 * contract re-broadcast of this epoch.
 *
 * Self-gated on @c network.emit_link_iono or @c network.emit_zwd.  Runs after the ionosphere trace stage.  On an
 * emitted epoch with an open product file: the @c K records of every station at the first such epoch, then one @c L
 * record per noted link with its integer flag (@c network.emit_link_iono), then one @c W record per noted station
 * (@c network.emit_zwd), then a flush under @c network.product_flush_per_epoch.  On any other epoch nothing is
 * written.
 *
 * @param run  The run: the setup's product writer and facts (written), the stations, the knobs.
 * @param ep   The epoch: its time, whether it was emitted, the chain election's record.
 */
void networkEmitLinkIono(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report, one line per armed key: the Z records and the repeated K blocks, the wet-delay records
 *        (stations, epochs, rows), the link-ionosphere records (stations, epochs, links, the integer share by source).
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkLinkIonoRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
