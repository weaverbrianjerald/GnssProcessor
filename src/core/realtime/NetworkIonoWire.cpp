/**
 * @file NetworkIonoWire.cpp
 * @brief The user's network ionosphere from the product file (card NIW): see realtime/NetworkIonoWire.hpp.
 */

#include "realtime/NetworkIonoWire.hpp"

#include "products/NetworkProductIO.hpp"

#include <fmt/format.h>

#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// Seconds in a GPS week (the trace reader's own constant).
constexpr double kWireWeekSeconds = 604800.0;

}  // namespace

NetworkIonoFile networkIonoFileFromProducts(const std::vector<NetworkProductRecord>& records,
                                            const std::vector<std::string>& stations, NetworkIonoWireCounts& counts,
                                            std::string& error) {
    NetworkIonoFile t;
    counts = NetworkIonoWireCounts{};
    error.clear();
    const std::set<std::string> listed(stations.begin(), stations.end());
    std::set<std::string> with_rows, with_site;
    std::set<double> epochs;
    for (const NetworkProductRecord& rec : records) {
        ++counts.records;
        for (const NetworkProductSite& s : rec.link_sites)
            if (listed.count(s.name) && with_site.insert(s.name).second) t.setPosition(s.name, s.ecef);
        if (rec.link_iono.empty()) continue;
        ++counts.records_linked;
        // The trace reader's epoch: the row's week times the week's seconds plus its time of week.
        const double seconds =
            static_cast<double>(rec.epoch.epoch_time.week) * kWireWeekSeconds + rec.epoch.epoch_time.tow;
        for (const NetworkProductLinkIono& l : rec.link_iono) {
            if (!listed.count(l.station)) continue;
            NetworkIonoLink link;
            link.iono_m = l.iono_m;
            link.elevation_deg = l.elevation_deg;
            link.integer = l.integer;
            t.addLink(seconds, l.station, l.sat, link);
            with_rows.insert(l.station);
            epochs.insert(seconds);
            ++counts.rows;
            if (link.integer) ++counts.rows_integer;
        }
    }
    for (const auto& s : stations)
        if (!with_rows.count(s)) {
            error = "receiver " + s + " has no L record in the product file (network.emit_link_iono off at the "
                    "producer, or the receiver not in the network)";
            counts = NetworkIonoWireCounts{};
            return {};
        }
    counts.epochs = epochs.size();
    counts.sites = with_site.size();
    return t;
}

std::string networkIonoWireRunStartLine(const std::vector<std::string>& stations, const NetworkIonoWireCounts& counts) {
    std::string names;
    for (const auto& s : stations) names += (names.empty() ? "" : " ") + s;
    const double share = counts.rows > 0 ? 100.0 * static_cast<double>(counts.rows_integer)
                                               / static_cast<double>(counts.rows)
                                         : 0.0;
    return fmt::format("Network iono from the product file (iono_source wire, card NIW): receivers {} ({} with a "
                       "position); {} records ({} with link records), {} epochs, {} links, {} with network integers "
                       "({:.1f} %)",
                       names, counts.sites, counts.records, counts.records_linked, counts.epochs, counts.rows,
                       counts.rows_integer, share);
}

}  // namespace GnssProcessor
