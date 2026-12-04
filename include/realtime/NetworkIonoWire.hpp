#pragma once
/**
 * @file NetworkIonoWire.hpp
 * @brief The user's network ionosphere from the product file (card NIW, @c network.closed_loop.iono_source "wire"):
 *        the same table as the trace reader (@c NetworkIonoFile::read), built from the @c K and @c L records that
 *        @c network.emit_link_iono writes.
 *
 * The trace reader takes four traces of a network run; this source takes the product records the consumer replays.
 * The records carry the traces' numbers at the traces' rounding (positions 4 decimals, elevation 2, slant 6) and each
 * link's integer flag formed by the reader's own rule (the ring fix holds or decides the link, or the chain pins two
 * of its bands), so both sources fill one table with the same doubles.  The constraint, its same-epoch sigma and its
 * error state read that table and do not know which source filled it.
 *
 * One difference by design: a withheld epoch has no product, so it has no @c L records, where the trace still has its
 * rows.  The user then meets a missing network epoch, the response it has for one.
 */

#include "realtime/NetworkIonoFile.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkProductRecord;

/// What the wire source kept, for its run-start line.
struct NetworkIonoWireCounts {
    std::size_t records{ 0 };        ///< Product records (epochs) read.
    std::size_t records_linked{ 0 }; ///< ...that carry L records.
    std::size_t rows{ 0 };           ///< L records of the listed receivers.
    std::size_t rows_integer{ 0 };   ///< ...with the integer flag set.
    std::size_t epochs{ 0 };         ///< Distinct epochs with a row of a listed receiver.
    std::size_t sites{ 0 };          ///< Listed receivers with a K record (a position).
};

/**
 * @brief Build the user's network-ionosphere table from product records.
 *
 * Keeps the @c L records of the listed receivers (epoch from the record's E line: week x 604800 + tow) and the
 * positions of their @c K records.  Fails, as the trace reader does, when a listed receiver has no row.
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
 * @brief One line for the run start: the receivers, the records read, the rows and their integer share.
 * @param stations  The listed receivers.
 * @param counts    What the build kept.
 * @return The line.
 */
std::string networkIonoWireRunStartLine(const std::vector<std::string>& stations, const NetworkIonoWireCounts& counts);

}  // namespace GnssProcessor
