/**
 * @file NetworkRegionalWire.cpp
 * @brief The user's regional pair from the product file (cards NIW and RGW): see realtime/NetworkRegionalWire.hpp.
 */

#include "realtime/NetworkRegionalWire.hpp"

#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"   // NetworkProducerStatus

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// Seconds in a GPS week (the trace readers' own constant).
constexpr double kWireWeekSeconds = 604800.0;

/// The continuous GPS seconds of a record's epoch, as the trace readers form a row's epoch.
double recordSeconds(const NetworkProductRecord& rec) {
    return static_cast<double>(rec.epoch.epoch_time.week) * kWireWeekSeconds + rec.epoch.epoch_time.tow;
}

/// The end of the pair (once): no L or W row is used from the record at @p seconds on.
void endPair(RegionalWireFill& fill, double seconds, std::string what) {
    RegionalWireEvents& ev = fill.events;
    if (ev.pair_ended) return;
    ev.pair_ended = true;
    ev.pair_ended_s = seconds;
    ev.pair_end_what = std::move(what);
}

/// The S refresh of a record: zwd=1 declared, the posture kept, a change counted and the W records stopped; an S
/// posture (liono, zwd, tropo) that differs from the first ends the pair.
void addContract(const NetworkProductRecord& rec, double seconds, RegionalWireFill& fill) {
    const SbasisContract& c = rec.contract_refresh;
    if (!c.present) return;
    if (c.zwd) fill.zwd_declared = true;
    if (c.link_iono) fill.iono_declared = true;
    const std::string posture = fmt::format("liono={} zwd={} tropo={}", c.link_iono ? 1 : 0, c.zwd ? 1 : 0,
                                            c.tropo.empty() ? "-" : c.tropo);
    if (!fill.s_posture_set) {
        fill.s_posture = posture;
        fill.s_posture_set = true;
    } else if (posture != fill.s_posture) {
        endPair(fill, seconds, "S posture " + fill.s_posture + " became " + posture);
    }
    if (c.tropo.empty()) return;
    RegionalWireEvents& ev = fill.events;
    if (ev.tropo.empty()) {
        ev.tropo = c.tropo;
    } else if (c.tropo != ev.tropo) {
        if (ev.posture_changes == 0) ev.posture_changed_s = seconds;
        ++ev.posture_changes;
        fill.posture_frozen = true;
    }
}

/// The first K block is kept; a later one that differs from it (a station gone, new, or moved by more than
/// kRegionalSiteMoveM) ends the pair.
void compareSites(const NetworkProductRecord& rec, double seconds, RegionalWireFill& fill) {
    if (rec.link_sites.empty()) return;
    if (!fill.k_first_set) {
        for (const NetworkProductSite& s : rec.link_sites) fill.k_first[s.name] = s.ecef;
        fill.k_first_set = true;
        return;
    }
    std::string what;
    std::set<std::string> named;
    for (const NetworkProductSite& s : rec.link_sites) {
        named.insert(s.name);
        const auto it = fill.k_first.find(s.name);
        if (it == fill.k_first.end()) {
            what += fmt::format("{}{} new", what.empty() ? "" : "; ", s.name);
            continue;
        }
        const double d = std::sqrt(std::pow(s.ecef[0] - it->second[0], 2) + std::pow(s.ecef[1] - it->second[1], 2)
                                   + std::pow(s.ecef[2] - it->second[2], 2));
        if (d > kRegionalSiteMoveM) what += fmt::format("{}{} moved {:.2f} m", what.empty() ? "" : "; ", s.name, d);
    }
    for (const auto& [name, p] : fill.k_first)
        if (!named.count(name)) what += fmt::format("{}{} gone", what.empty() ? "" : "; ", name);
    if (!what.empty()) endPair(fill, seconds, "K: " + what);
}

/// The K records: the plane's listed receivers' positions; the seed's stations from the first K block.
void addSites(const NetworkProductRecord& rec, RegionalWireFill& fill, bool count = true) {
    if (rec.link_sites.empty()) return;
    if (fill.iono != nullptr)
        for (const NetworkProductSite& s : rec.link_sites)
            if (fill.iono_stations.count(s.name) && fill.iono_with_site.insert(s.name).second)
                fill.iono->setPosition(s.name, s.ecef);
    if (fill.zwd == nullptr) return;
    if (count) ++fill.zwd_counts.k_blocks;
    if (fill.zwd_stations_set) return;   // version 1 reads the first block (the producer writes one)
    std::vector<std::pair<std::string, Eigen::Vector3d>> ecef;
    for (const NetworkProductSite& s : rec.link_sites)
        if (s.name != fill.zwd_exclude) ecef.emplace_back(s.name, Eigen::Vector3d(s.ecef[0], s.ecef[1], s.ecef[2]));
    if (!ecef.empty()) fill.zwd->setStations(ecef);   // none: regionalFinishZwd refuses the product
    fill.zwd_stations_set = true;
    fill.zwd_counts.stations = ecef.size();
}

/// The L records of the listed receivers into the plane's table.
void addLinks(const NetworkProductRecord& rec, double seconds, RegionalWireFill& fill) {
    if (fill.iono == nullptr || rec.link_iono.empty()) return;
    ++fill.iono_counts.records_linked;
    for (const NetworkProductLinkIono& l : rec.link_iono) {
        if (!fill.iono_stations.count(l.station)) continue;
        if (fill.events.pair_ended) {   // the pair ended: no row from that record on
            ++fill.iono_counts.rows_after_end;
            continue;
        }
        NetworkIonoLink link;
        link.iono_m = l.iono_m;
        link.elevation_deg = l.elevation_deg;
        link.integer = l.integer;
        fill.iono->addLink(seconds, l.station, l.sat, link);
        fill.iono_with_rows.insert(l.station);
        fill.iono_epochs.insert(seconds);
        ++fill.iono_counts.rows;
        if (link.integer) ++fill.iono_counts.rows_integer;
    }
}

/// The W records into the seed's table (none after a posture change).
void addWetDelays(const NetworkProductRecord& rec, double seconds, RegionalWireFill& fill) {
    if (fill.zwd == nullptr || rec.zwd.empty()) return;
    ++fill.zwd_counts.records_with_w;
    for (const NetworkProductZwd& w : rec.zwd) {
        if (fill.posture_frozen) {
            ++fill.zwd_counts.rows_after_posture;
            continue;
        }
        if (fill.events.pair_ended) {   // the pair ended: no row from that record on
            ++fill.zwd_counts.rows_after_end;
            continue;
        }
        if (fill.zwd_stations_set && fill.zwd->addRow(seconds, w.station, w.zwd_m, w.std_m))
            ++fill.zwd_counts.rows;
        else
            ++fill.zwd_counts.rows_dropped;
    }
}

/// The re-anchor marks of the record: R, a code-bias counter step, E datum_changed.
void addMarks(const NetworkProductRecord& rec, double seconds, RegionalWireFill& fill) {
    std::map<std::string, unsigned> marks;
    for (const std::string& sat : rec.retro_sats) marks[sat] |= kReanchorRetro;
    for (const auto& [key, value] : rec.serialized_disc.code) {
        const auto last = fill.code_disc_last.find(key);
        if (last != fill.code_disc_last.end() && last->second != value)
            marks[key.substr(0, key.find('|'))] |= kReanchorCode;
        fill.code_disc_last[key] = value;
    }
    if (rec.datum_changed)
        for (const NetworkSatSolution& s : rec.epoch.sats)
            if (rec.datum_consts.empty() || (!s.sat.empty() && rec.datum_consts.count(s.sat[0])))
                marks[s.sat] |= kReanchorDatum;
    if (!marks.empty()) fill.events.reanchor[RegionalWireEvents::keyOf(seconds)] = std::move(marks);
}

/// "a, b, c": names joined for a run line ("-" for none).
std::string joined(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names) out += (out.empty() ? "" : ", ") + n;
    return out.empty() ? "-" : out;
}

/// "A 3, B 1": counts by name joined for a run line ("-" for none).
std::string joined(const std::map<std::string, int>& counts) {
    std::string out;
    for (const auto& [name, n] : counts) out += fmt::format("{}{} {}", out.empty() ? "" : ", ", name, n);
    return out.empty() ? "-" : out;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The events
// ---------------------------------------------------------------------------------------------------------------

std::int64_t RegionalWireEvents::keyOf(double gps_seconds) {
    return static_cast<std::int64_t>(std::llround(gps_seconds * 10.0));
}

bool RegionalWireEvents::withheldAt(double gps_seconds) const {
    return withheld.count(keyOf(gps_seconds)) > 0;
}

const std::map<std::string, unsigned>* RegionalWireEvents::reanchorAt(double gps_seconds) const {
    const auto it = reanchor.find(keyOf(gps_seconds));
    return it == reanchor.end() ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------------------------------------------
// The filler
// ---------------------------------------------------------------------------------------------------------------

void regionalAddEpoch(const NetworkProductRecord& rec, RegionalWireFill& fill) {
    const double seconds = recordSeconds(rec);
    ++fill.iono_counts.records;
    ++fill.zwd_counts.records;
    addContract(rec, seconds, fill);
    compareSites(rec, seconds, fill);
    addSites(rec, fill);
    addLinks(rec, seconds, fill);
    addWetDelays(rec, seconds, fill);
    addMarks(rec, seconds, fill);
}

void regionalAddHead(const NetworkProductRecord& rec, RegionalWireFill& fill) {
    addContract(rec, recordSeconds(rec), fill);
    compareSites(rec, recordSeconds(rec), fill);
    addSites(rec, fill, /*count=*/false);
}

void regionalCheckIonoHead(const RegionalWireFill& fill, std::string& error) {
    error.clear();
    if (!fill.iono_declared) {
        error = "the product declares no L records (no liono=1 on its S line: network.emit_link_iono off at the "
                "producer)";
        return;
    }
    for (const auto& s : fill.iono_stations)
        if (!fill.iono_with_site.count(s)) {
            error = "receiver " + s + " has no K record in the product's first block (not in the network)";
            return;
        }
}

void regionalCheckZwdHead(const RegionalWireFill& fill, std::string& error) {
    error.clear();
    if (!fill.zwd_declared)
        error = "the product carries no wet delays (no zwd=1 on its S line: network.emit_zwd off at the producer)";
    else if (!fill.zwd_stations_set || fill.zwd_counts.stations == 0)
        error = "the product carries no K record of a station other than the user's own";
}

std::string regionalGrowingRunEndLine(const RegionalWireFill& fill) {
    std::string out = "Regional pair from the product, filled at each handover (card RGW version 2):";
    if (fill.iono != nullptr) {
        std::vector<std::string> without;
        for (const auto& s : fill.iono_stations)
            if (!fill.iono_with_rows.count(s)) without.push_back(s);
        out += fmt::format(" plane: {} records ({} with link records), {} epochs, {} links ({} with network "
                           "integers); listed receivers without an L record: {}.",
                           fill.iono_counts.records, fill.iono_counts.records_linked, fill.iono_epochs.size(),
                           fill.iono_counts.rows, fill.iono_counts.rows_integer, joined(without));
    }
    if (fill.zwd != nullptr)
        out += fmt::format(" seed: {} records ({} with W records), {} rows kept, {} dropped, {} after a posture "
                           "change; {} K blocks.",
                           fill.zwd_counts.records, fill.zwd_counts.records_with_w, fill.zwd_counts.rows,
                           fill.zwd_counts.rows_dropped, fill.zwd_counts.rows_after_posture,
                           fill.zwd_counts.k_blocks);
    if (fill.events.pair_ended)
        out += fmt::format(" The pair ended ({}): {} L rows and {} W rows after it not used.",
                           regionalPairEndLine(fill.events), fill.iono_counts.rows_after_end,
                           fill.zwd_counts.rows_after_end);
    return out;
}

void regionalAddStatus(const NetworkProducerStatus& status, RegionalWireFill& fill) {
    using State = NetworkProducerStatus::State;
    if (status.state != State::WithheldSigma0 && status.state != State::WithheldGate
        && status.state != State::WithheldShGate)
        return;
    fill.events.withheld.insert(
        RegionalWireEvents::keyOf(static_cast<double>(status.time.week) * kWireWeekSeconds + status.time.tow));
}

void regionalFinishIono(RegionalWireFill& fill, std::string& error) {
    error.clear();
    for (const auto& s : fill.iono_stations)
        if (!fill.iono_with_rows.count(s)) {
            error = "receiver " + s + " has no L record in the product file (network.emit_link_iono off at the "
                    "producer, or the receiver not in the network)";
            return;
        }
    fill.iono_counts.epochs = fill.iono_epochs.size();
    fill.iono_counts.sites = fill.iono_with_site.size();
}

void regionalFinishZwd(const RegionalWireFill& fill, std::string& error) {
    error.clear();
    if (!fill.zwd_declared)
        error = "the product carries no wet delays (no zwd=1 on its S line: network.emit_zwd off at the producer)";
    else if (!fill.zwd_stations_set || fill.zwd_counts.stations == 0)
        error = "the product carries no K record of a station other than the user's own";
    else if (fill.zwd_counts.rows == 0)
        error = "the product carries no W record of the listed stations";
}

NetworkIonoFile networkIonoFileFromProducts(const std::vector<NetworkProductRecord>& records,
                                            const std::vector<std::string>& stations, NetworkIonoWireCounts& counts,
                                            std::string& error) {
    NetworkIonoFile t;
    RegionalWireFill fill;
    fill.iono = &t;
    fill.iono_stations.insert(stations.begin(), stations.end());
    for (const NetworkProductRecord& rec : records) regionalAddEpoch(rec, fill);
    regionalFinishIono(fill, error);
    if (!error.empty()) {
        counts = NetworkIonoWireCounts{};
        return {};
    }
    counts = fill.iono_counts;
    return t;
}

NetworkZwdFile networkZwdFileFromProducts(const std::vector<NetworkProductRecord>& records,
                                          const std::string& exclude_station, NetworkZwdWireCounts& counts,
                                          std::string& error) {
    NetworkZwdFile t;
    RegionalWireFill fill;
    fill.zwd = &t;
    fill.zwd_exclude = exclude_station;
    for (const NetworkProductRecord& rec : records) regionalAddEpoch(rec, fill);
    regionalFinishZwd(fill, error);
    counts = fill.zwd_counts;
    if (!error.empty()) return {};
    return t;
}

bool regionalParseTropo(const std::string& token, ZwdTroposphere& out) {
    const std::size_t a = token.find('/');
    const std::size_t b = a == std::string::npos ? std::string::npos : token.find('/', a + 1);
    if (b == std::string::npos || token.find('/', b + 1) != std::string::npos) return false;
    out.apriori = token.substr(0, a);
    out.mapping = token.substr(a + 1, b - a - 1);
    out.gradients = token.substr(b + 1);
    out.gradients_from = "the product file's tropo= token";
    return !out.apriori.empty() && !out.mapping.empty() && !out.gradients.empty();
}

// ---------------------------------------------------------------------------------------------------------------
// The run lines
// ---------------------------------------------------------------------------------------------------------------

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

std::string networkZwdWireRunStartLine(const NetworkZwdWireCounts& counts, const RegionalWireEvents& events) {
    return fmt::format("zwd_prior from the product file (zwd_prior_source wire, card RGW): {} stations (K, the user's "
                       "own left out; {} K block(s)); {} records ({} with W records), {} rows kept, {} dropped (the "
                       "user's own, no K, sigma not above 0), {} after a posture change; posture tropo={} ({} "
                       "change(s))",
                       counts.stations, counts.k_blocks, counts.records, counts.records_with_w, counts.rows,
                       counts.rows_dropped, counts.rows_after_posture, events.tropo.empty() ? "-" : events.tropo,
                       events.posture_changes);
}

void regionalCountReanchor(const RegionalWireEvents& events, double gps_seconds,
                           const std::set<std::string>& active_before, const std::set<std::string>& active_after,
                           RegionalWireUserCounts& counts) {
    const std::map<std::string, unsigned>* marks = events.reanchorAt(gps_seconds);
    if (marks == nullptr) return;
    static constexpr std::array<unsigned, 3> kCauses = { kReanchorRetro, kReanchorCode, kReanchorDatum };
    for (const auto& [sat, causes] : *marks) {
        const bool active = active_before.count(sat) > 0;
        const bool left = active && active_after.count(sat) > 0;
        for (std::size_t c = 0; c < kCauses.size(); ++c) {
            if (!(causes & kCauses[c])) continue;
            ++counts.marks[c];
            if (active) ++counts.active[c];
            if (left) ++counts.left_active[c];
        }
        if (active) ++counts.active_any;
        if (left) ++counts.left_active_any;
    }
}

std::string regionalWireRunEndLine(const RegionalWireEvents& events, const RegionalWireUserCounts& counts,
                                   bool plane_wire, bool seed_wire) {
    std::string out = "Regional wire (card RGW):";
    if (plane_wire)
        out += fmt::format(" plane: epochs without a network epoch {} (withheld by the producer {}, not in the product "
                           "{}); re-anchor marks at its epochs {} (R {}, B {}, E {}), at an active correction {} (R "
                           "{}, B {}, E {}), of them left active {};",
                           counts.plane_missing, counts.plane_missing_withheld,
                           counts.plane_missing - counts.plane_missing_withheld,
                           counts.marks[0] + counts.marks[1] + counts.marks[2], counts.marks[0], counts.marks[1],
                           counts.marks[2], counts.active_any, counts.active[0], counts.active[1], counts.active[2],
                           counts.left_active_any);
    if (seed_wire)
        out += fmt::format(" seed: unseeded epochs without a network epoch {} (withheld by the producer {}, not in the "
                           "product {});",
                           counts.seed_missing, counts.seed_missing_withheld,
                           counts.seed_missing - counts.seed_missing_withheld);
    out += fmt::format(" product: {} withheld epoch(s) declared, {} re-anchor epoch(s), posture tropo={} ({} "
                       "change(s))",
                       events.withheld.size(), events.reanchor.size(), events.tropo.empty() ? "-" : events.tropo,
                       events.posture_changes);
    if (events.pair_ended)   // only then: a run without the event keeps its line
        out += fmt::format("; the pair ended ({}): plane epochs after it without a network epoch {}, seed {}",
                           regionalPairEndLine(events), counts.plane_after_end, counts.seed_after_end);
    return out;
}

std::string regionalPairEndLine(const RegionalWireEvents& events) {
    const double s = events.pair_ended_s;
    const long week = static_cast<long>(std::floor(s / kWireWeekSeconds));
    return fmt::format("card RGW: the regional pair ends at week {} tow {:.1f}, the user goes on without it; {}", week,
                       s - static_cast<double>(week) * kWireWeekSeconds, events.pair_end_what);
}

// ---------------------------------------------------------------------------------------------------------------
// The station events
// ---------------------------------------------------------------------------------------------------------------

RegionalStationEvents regionalStationEvents(const std::vector<std::string>& stations,
                                            const std::vector<std::vector<std::string>>& presence) {
    RegionalStationEvents ev;
    ev.epochs = presence.size();
    for (const std::string& name : stations) {
        bool seen = false, present_last = false;
        std::size_t first = 0, last = 0;
        int absent = 0, returns = 0;
        for (std::size_t e = 0; e < presence.size(); ++e) {
            const auto& at = presence[e];
            const bool present = std::find(at.begin(), at.end(), name) != at.end();
            if (present) {
                if (!seen) first = e;
                else if (!present_last) ++returns;
                seen = true;
                last = e;
            } else if (seen) {
                ++absent;
            }
            present_last = present;
        }
        if (!seen) {
            if (!presence.empty()) ev.never.push_back(name);
            continue;
        }
        if (absent > 0) ev.absent[name] = absent;
        if (returns > 0) ev.returns[name] = returns;
        if (first > 0) ev.entered.push_back(name);
        if (last + 1 < presence.size()) ev.left.push_back(name);
    }
    return ev;
}

std::string regionalStationEventsLine(const char* table, const RegionalStationEvents& ev) {
    return fmt::format("Regional stations ({} table, card RGW): {} epochs in the user's span; absent after a first "
                       "row: {}; returns: {}; entered after the start: {}; left before the end: {}; never present: {}",
                       table, ev.epochs, joined(ev.absent), joined(ev.returns), joined(ev.entered), joined(ev.left),
                       joined(ev.never));
}

}  // namespace GnssProcessor
