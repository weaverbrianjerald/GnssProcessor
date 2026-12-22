/**
 * @file LinkIono.cpp
 * @brief The network's slant ionosphere on the wire (@c network.emit_link_iono, card NIW): see
 *        network/emit/LinkIono.hpp.
 */

#include "network/emit/LinkIono.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/driver/Epoch.hpp"         // NetworkEpoch
#include "network/driver/Run.hpp"           // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/ChainFrame.hpp"     // ChainEpochObs, ChainEdgeObs
#include "network/state/RunContext.hpp"
#include "products/NetworkProductIO.hpp"
#include "rinex/MultiRinexSync.hpp"         // SyncedEpoch

#include <spdlog/spdlog.h>

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The bands the chain pins this epoch, per (station name, satellite): the rows of network_chain_edges.csv that
/// carry a pin target (an edge of a group with a carrier wavelength).
std::map<std::pair<std::string, std::string>, std::set<std::string>> chainPinnedBands(const ChainEpochObs* chain) {
    std::map<std::pair<std::string, std::string>, std::set<std::string>> out;
    if (chain == nullptr || !chain->armed) return out;
    for (const ChainEdgeObs& e : chain->edges)
        if (e.lambda_m > 0.0) out[{ e.station_name, e.sat }].insert(e.signal);
    return out;
}

}  // namespace

double linkIonoEpochSeconds(int week, double tow) {
    return static_cast<double>(week) * 604800.0 + tow;
}

void linkIonoOpenEpoch(NetworkLinkIonoWire& wire, double epoch_s) {
    if (wire.epoch_s == epoch_s) return;
    wire.epoch_s = epoch_s;
    wire.ring_integer.clear();
    wire.withdrawn.clear();
    wire.values.clear();
    wire.zwd.clear();
}

void networkEmitLinkIono(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const bool armed = run.ctx.knobs.emit_link_iono;
    const bool zwd_armed = run.ctx.knobs.emit_zwd;   // the W records (card RGW)
    const bool flush_per_epoch = run.config.getNetworkConfig().product_flush_per_epoch;
    const bool epoch_end = run.config.getNetworkConfig().emit_epoch_end;   // the Z record, K again (card RGW v2)
    NetworkSetupResult& setup = run.setup;                       // written: link_iono, the product file
    NetworkLinkIonoWire& wire = setup.link_iono;                 // written
    const std::vector<NetStation>& stations = setup.stations;
    const GnssTime& t = ep.se.time;
    const bool emitted = ep.emitted;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    // ---- End of the bindings ----
    if (!armed && !zwd_armed) return;
    const double now_s = linkIonoEpochSeconds(t.week, t.tow);
    linkIonoOpenEpoch(wire, now_s);
    if (!emitted || !setup.product_writer) {
        if (!wire.values.empty() || !wire.ring_integer.empty()) ++wire.counters.withheld;
        // The trace stage notes wet delays only on an emitted epoch, so the count is of the armed epochs themselves.
        if (zwd_armed) ++wire.zwd_counters.withheld;
        wire.values.clear();
        wire.ring_integer.clear();
        wire.withdrawn.clear();
        wire.zwd.clear();
        return;
    }
    std::vector<NetworkProductSite> sites;
    if (!wire.sites_written) {
        for (const NetStation& st : stations)
            sites.push_back({ st.name, { st.ecef.x(), st.ecef.y(), st.ecef.z() } });
        wire.sites_written = true;
        wire.counters.sites += static_cast<long long>(sites.size());
        wire.zwd_counters.sites += static_cast<long long>(sites.size());
    } else if (epoch_end && wire.sites_again) {   // after a periodic re-broadcast, for a tail joined mid-file
        for (const NetStation& st : stations)
            sites.push_back({ st.name, { st.ecef.x(), st.ecef.y(), st.ecef.z() } });
        ++wire.k_rebroadcasts;
    }
    wire.sites_again = false;
    const auto pinned = chainPinnedBands(chain);
    std::vector<NetworkProductLinkIono> links;
    links.reserve(wire.values.size());
    for (const auto& [i, v] : wire.values) {   // filled only under network.emit_link_iono
        const std::string& name = stations[static_cast<std::size_t>(i)].name;
        const bool withdrawn = wire.withdrawn.count({ i, v.sat }) > 0;   // off its neighbours: no integer mark
        const bool by_ring = !withdrawn && wire.ring_integer.count({ i, v.sat }) > 0;
        const auto p = pinned.find({ name, v.sat });
        const bool by_chain = !withdrawn && p != pinned.end() && p->second.size() >= 2;
        links.push_back({ name, v.sat, v.elevation_deg, v.x_lin + v.x_r, by_ring || by_chain });
        if (by_ring) ++wire.counters.from_ring_fix;
        else if (by_chain) ++wire.counters.from_chain;
        if (by_ring || by_chain) ++wire.counters.links_integer;
    }
    setup.product_writer->writeLinkIono(sites, links);
    if (zwd_armed) {   // the W records, after the L records (card RGW)
        std::vector<NetworkProductZwd> rows;
        rows.reserve(wire.zwd.size());
        for (const auto& [i, z] : wire.zwd) rows.push_back({ stations[static_cast<std::size_t>(i)].name, z.zwd_m, z.std_m });
        setup.product_writer->writeZwd(rows);
        if (!rows.empty()) ++wire.zwd_counters.epochs;
        wire.zwd_counters.rows += static_cast<long long>(rows.size());
    }
    if (epoch_end) {   // the epoch's last record (card RGW version 2)
        setup.product_writer->writeEpochEnd(t.week, t.tow);
        ++wire.epoch_ends;
    }
    if (flush_per_epoch) setup.product_writer->flush();
    if (armed) {
        ++wire.counters.epochs;
        wire.counters.links += static_cast<long long>(links.size());
    }
    wire.values.clear();
    wire.ring_integer.clear();
    wire.zwd.clear();
}

int networkLinkIonoRunEnd(const NetworkRunEndView& v) {
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const NetworkLinkIonoCounters& c = v.setup.link_iono.counters;
    const NetworkZwdWireCounters& z = v.setup.link_iono.zwd_counters;
    if (v.config.getNetworkConfig().emit_epoch_end)   // card RGW version 2
        log->info("Network live wire (network.emit_epoch_end, card RGW version 2): {} epochs ended by a Z record, {} "
                  "K blocks repeated after a periodic contract re-broadcast.",
                  v.setup.link_iono.epoch_ends, v.setup.link_iono.k_rebroadcasts);
    if (v.ctx.knobs.emit_zwd) {   // card RGW
        if (z.rows == 0)
            log->warn("Network wet delays on the wire (network.emit_zwd, card RGW): ARMED but no W record written ({} "
                      "stations, {} epochs dropped with no product): inert wiring, or no product file.",
                      z.sites, z.withheld);
        else
            log->info("Network wet delays on the wire (network.emit_zwd, card RGW): {} stations (K), {} epochs, {} "
                      "wet delays (W); {} epochs dropped with no product.",
                      z.sites, z.epochs, z.rows, z.withheld);
    }
    if (!v.ctx.knobs.emit_link_iono) return 0;
    const double share = c.links > 0 ? 100.0 * static_cast<double>(c.links_integer) / static_cast<double>(c.links) : 0.0;
    if (c.links == 0)
        log->warn("Network link ionosphere (network.emit_link_iono, card NIW): ARMED but no L record written ({} "
                  "stations, {} epochs dropped with no product): inert wiring, or no product file.",
                  c.sites, c.withheld);
    else
        log->info("Network link ionosphere (network.emit_link_iono, card NIW): {} stations (K), {} epochs, {} links "
                  "(L), {} with the integer flag ({:.1f} %: {} by the ring fix, {} by two chain-pinned bands); {} "
                  "epochs dropped with no product.",
                  c.sites, c.epochs, c.links, c.links_integer, share, c.from_ring_fix, c.from_chain, c.withheld);
    return 0;
}

}  // namespace GnssProcessor
