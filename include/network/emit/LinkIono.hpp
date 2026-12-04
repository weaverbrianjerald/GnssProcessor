#pragma once
/**
 * @file LinkIono.hpp
 * @brief The network's slant ionosphere on the wire (@c network.emit_link_iono, card NIW): the facts one epoch
 *        gathers for the product file's @c K and @c L records, and the seam that writes them.
 *
 * Three stages of the epoch supply the facts, each where it already forms them, so the wire carries exactly what the
 * traces carry:
 *  - the ring fix's decision stage (network/ar/RingFixDecide.cpp) notes each link it holds or decides this epoch,
 *    by the rule that writes the @c state column of network_ring_fix.csv;
 *  - the ionosphere trace stage (network/diag/IonoDiag.cpp) notes each link's slant value from the solved kernel,
 *    the values that network_ionosphere.csv writes;
 *  - the chain election's record of this epoch (@c EpochEvents::PhaseDatum::chain) gives the pinned bands, the rows
 *    of network_chain_edges.csv with a pin target.
 * The seam @ref networkEmitLinkIono then writes, after an emitted epoch's records, the stations once and one @c L
 * record per link, with the integer flag the user's file source forms from those traces: the ring fix holds or
 * decides the link, or the chain pins two of its bands.  A withheld epoch writes nothing (it has no product).
 *
 * Standing condition: a live stream gets @c network.emit_link_iono only when every reader of that stream is of a
 * build that knows the @c K and @c L records; a reader of an older build flags them as unknown records and its live
 * tail turns unhealthy.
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

/// Run counters of the link-ionosphere records (the run-end line).
struct NetworkLinkIonoCounters {
    long long epochs{0};          ///< Emitted epochs that carried L records.
    long long links{0};           ///< L records written.
    long long links_integer{0};   ///< ...with the integer flag set.
    long long from_ring_fix{0};   ///< ...set by the ring fix (held or decided).
    long long from_chain{0};      ///< ...set by two chain-pinned bands (and not by the ring fix).
    long long sites{0};           ///< K records written.
    long long withheld{0};        ///< Epochs whose facts were dropped because the epoch reached no product.
};

/// The facts of one epoch on their way to the wire, and the run's counters (run state in the setup's product sinks,
/// beside the product writer).
struct NetworkLinkIonoWire {
    bool   sites_written{false};                                    ///< The K records are in the file.
    double epoch_s{std::numeric_limits<double>::quiet_NaN()};       ///< Continuous GPS seconds of the facts below.
    std::set<std::pair<int, std::string>> ring_integer;             ///< (station, satellite) the ring fix holds or decides this epoch.
    std::vector<std::pair<int, NetworkLinkIonoValue>> values;       ///< (station, value) in the trace's order.
    NetworkLinkIonoCounters counters;                               ///< Run counters.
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
 * @brief Write this epoch's link-ionosphere records (file banner) and drop the epoch's facts.
 *
 * Self-gated on @c network.emit_link_iono.  Runs after the ionosphere trace stage.  On an emitted epoch with an open
 * product file: the @c K records of every station at the first such epoch, then one @c L record per noted link with
 * its integer flag, then a flush under @c network.product_flush_per_epoch.  On any other epoch nothing is written.
 *
 * @param run  The run: the setup's product writer and facts (written), the stations, the knobs.
 * @param ep   The epoch: its time, whether it was emitted, the chain election's record.
 */
void networkEmitLinkIono(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report: the link-ionosphere records written (epochs, links, the integer share by source, stations).
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkLinkIonoRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
