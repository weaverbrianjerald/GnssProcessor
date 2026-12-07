/**
 * @file BandIdentity.cpp
 * @brief The check of a station's band identity (see the header for the judgement, the response and the byte-identity
 *        contract).
 */
#include "network/assembly/BandIdentity.hpp"

#include "common/GnssIdentity.hpp"
#include "config/BandIdentityConfig.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "model/PppModel.hpp"
#include "network/ar/RingFixHold.hpp"   // networkRingFixForgetStation
#include "network/diag/RunTraces.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/ChainChordTable.hpp"   // chainWavelengthM
#include "network/solve/StationEntry.hpp"      // networkStationColdDrop
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace GnssProcessor {

namespace {

/// Two epoch times closer than this (s) are one: the spans are reached at the epoch that names them.
constexpr double kSpanTolS = 1e-3;

/// What one epoch says of one constellation at a station.
struct EpochReading {
    int         judged{ 0 };       ///< Satellites judged.
    int         failed{ 0 };       ///< Of them, those that failed.
    double      worst{ 0.0 };      ///< The difference of the largest absolute value.
    std::string worst_sat;         ///< Its satellite.
    std::map<std::string, double> sats;   ///< Each judged satellite's difference (its worst band's).
};

/// The phase signals a station's model has chosen for a constellation, by RINEX band digit: the lowest is the
/// reference.  Fewer than two until the model has formed its first epoch of the constellation.
std::vector<std::string> modelledPhases(const NetStation& st, System sys) {
    std::vector<std::string> out;
    if (!st.model) return out;
    for (char digit = '1'; digit <= '9'; ++digit) {
        std::string sig = st.model->latchedCanonicalPhaseOnBandDigit(systemName(sys), digit);
        if (!sig.empty()) out.push_back(std::move(sig));
    }
    return out;
}

/// Judges a constellation's records of one epoch.
EpochReading readEpoch(const std::vector<const RinexObservation*>& recs, const std::vector<std::string>& phases,
                       const NetworkBandIdentityConfig& cfg) {
    EpochReading r;
    for (const RinexObservation* obs : recs) {
        std::optional<double> sat_worst;
        for (std::size_t k = 1; k < phases.size(); ++k) {
            const std::optional<double> d = bandIdentityResidual(*obs, phases.front(), phases[k], cfg.min_doppler_hz);
            if (d && (!sat_worst || std::abs(*d) > std::abs(*sat_worst))) sat_worst = d;
        }
        if (!sat_worst) continue;
        ++r.judged;
        r.sats[obs->satellite] = *sat_worst;
        if (std::abs(*sat_worst) > cfg.doppler_bound) ++r.failed;
        if (r.worst_sat.empty() || std::abs(*sat_worst) > std::abs(r.worst)) {
            r.worst = *sat_worst;
            r.worst_sat = obs->satellite;
        }
    }
    return r;
}

/// Adds one epoch's reading to the report's row.  The memory is read after its step; a failing epoch has one.
void tallyEpoch(BandIdentityTally& y, const EpochReading& r, const net::BandIdentityMemo* memo, double bound,
                double now_s, double tow) {
    ++y.epochs;
    y.los_judged += r.judged;
    y.los_failed += r.failed;
    if (std::abs(r.worst) > y.max_abs) {
        y.max_abs = std::abs(r.worst);
        y.max_sat = r.worst_sat;
    }
    if (r.failed == 0 || memo == nullptr) return;
    for (const auto& [sat, d] : r.sats)
        if (std::abs(d) > bound) y.sats_failed.insert(sat);
    if (y.first_fail_tow < 0.0) y.first_fail_tow = tow;
    y.last_fail_tow = tow;
    y.longest_fail_s = std::max(y.longest_fail_s, now_s - memo->fail_from_s);
    y.longest_fail_epochs = std::max(y.longest_fail_epochs, memo->fail_epochs);
}

/// Writes an event where a satellite starts or stops failing.
void traceSatellites(NetworkRunTraces& traces, const GnssTime& t, const std::string& station, System sys,
                     const EpochReading& r, double bound, std::set<std::string>& failing) {
    for (const auto& [sat, d] : r.sats) {
        const bool fails = std::abs(d) > bound;
        if (fails == (failing.count(sat) != 0)) continue;
        if (fails) failing.insert(sat);
        else failing.erase(sat);
        traces.emitEvent(t, "ADMISSION", fails ? "band_identity_fail" : "band_identity_pass", sat, station,
                         std::abs(d), bound, "noted",
                         fmt::format("cons={};ratio_off={:+.4f}", systemName(sys), d));
    }
}

/// The active constellations of the run, the time reference first.
std::vector<System> screenedSystems(const GnssConfig& config) {
    std::vector<System> out;
    for (const std::string& name : config.getActiveSystems()) {
        const System sys = systemFromName(name);
        if (sys == System::Unknown) continue;
        if (isTimeReference(sys)) out.insert(out.begin(), sys);
        else out.push_back(sys);
    }
    return out;
}

/// A constellation's memory at a station.  It is made at the first failing epoch, so a constellation that never fails
/// owns none (null).
net::BandIdentityMemo* memoOf(net::StationTable& rows, int station, System sys, bool make) {
    if (make) return &rows[StationId{ station }].band_identity[sys];
    const auto it = rows.find(StationId{ station });
    if (it == rows.end()) return nullptr;
    const auto mit = it->second.band_identity.find(sys);
    return mit == it->second.band_identity.end() ? nullptr : &mit->second;
}

/// What leaves the network with a constellation, in words: the time reference takes the whole station with it.
std::string leaves(System sys) { return isTimeReference(sys) ? std::string("the whole station") : std::string(systemName(sys)); }

/// The parking edge: erases what the station carries for the constellation, so that nothing crosses the park, and
/// records the edge.
void parkEdge(NetworkRun& run, net::NetworkEntities& entities, const GnssTime& t, double now_s, int station, System sys,
              const EpochReading& r, double bound, net::BandIdentityMemo& memo, BandIdentityTally& y) {
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const std::optional<System> only = isTimeReference(sys) ? std::nullopt : std::optional<System>(sys);
    const StationColdDrop dropped = networkStationColdDrop(entities, station, "", only);
    const long long erased = dropped.carries + dropped.chain_cells;
    const long long links = networkRingFixForgetStation(run, t, station, only);
    memo.failing.clear();
    ++y.parks;
    y.carries_erased += erased;
    y.links_released += links;
    run.traces.emitEvent(t, "ADMISSION", "band_identity_park", std::string(), name, std::abs(r.worst), bound, "withhold",
                         fmt::format("cons={};whole_station={};judged={};failed={};worst={};fail_s={:.0f};fail_epochs={};"
                                     "erased={};links={}",
                                     systemName(sys), only ? 0 : 1, r.judged, r.failed, r.worst_sat,
                                     now_s - memo.fail_from_s, memo.fail_epochs, erased, links));
    if (run.log)
        run.log->warn("Network (band identity): TOW {:.1f}: station '{}' PARK {}: the Doppler ratio of two {} bands is not "
                      "the frequencies' for {} of {} satellite(s) (worst {} by {:+.4f}), for {:.0f} s; {} carried "
                      "value(s) erased, {} held integer(s) released.",
                      t.tow, name, leaves(sys), systemName(sys), r.failed, r.judged, r.worst_sat, r.worst,
                      now_s - memo.fail_from_s, erased, links);
}

/// The returning edge: records it.
void returnEdge(NetworkRun& run, const GnssTime& t, double now_s, int station, System sys, const EpochReading& r,
                double bound, const net::BandIdentityMemo& memo, BandIdentityTally& y) {
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    ++y.returns;
    run.traces.emitEvent(t, "ADMISSION", "band_identity_return", std::string(), name, std::abs(r.worst), bound, "readmit",
                         fmt::format("cons={};whole_station={};judged={};clean_s={:.0f}", systemName(sys),
                                     isTimeReference(sys) ? 1 : 0, r.judged, now_s - memo.clean_from_s));
    if (run.log)
        run.log->info("Network (band identity): TOW {:.1f}: station '{}' RETURN {}: {} {} satellite(s) judged, none failing "
                      "for {:.0f} s.",
                      t.tow, name, leaves(sys), r.judged, systemName(sys), now_s - memo.clean_from_s);
}

}  // namespace

std::optional<double> bandIdentityResidual(const RinexObservation& obs, const std::string& ref_phase,
                                           const std::string& phase, double min_doppler_hz) {
    if (ref_phase.size() < 2 || phase.size() < 2) return std::nullopt;
    const double lambda_ref = chainWavelengthM(obs.satellite, ref_phase);
    const double lambda = chainWavelengthM(obs.satellite, phase);
    if (!(lambda_ref > 0.0 && lambda > 0.0)) return std::nullopt;
    const auto ref_it = obs.measurements.find("D" + ref_phase.substr(1));
    const auto it = obs.measurements.find("D" + phase.substr(1));
    if (ref_it == obs.measurements.end() || it == obs.measurements.end()) return std::nullopt;
    const double d_ref = ref_it->second;
    const double d = it->second;
    if (!std::isfinite(d_ref) || !std::isfinite(d) || d == 0.0 || std::abs(d_ref) < min_doppler_hz)
        return std::nullopt;
    return d / d_ref - lambda_ref / lambda;   // the ratio of the frequencies is the wavelengths' the other way round
}

BandIdentityEdge bandIdentityStep(net::BandIdentityMemo& memo, int judged, int failed, double now_s,
                                  const NetworkBandIdentityConfig& cfg) {
    const bool parked = memo.parked_from_s >= 0.0;
    if (failed > 0) {
        if (memo.fail_from_s < 0.0) memo.fail_from_s = now_s;
        ++memo.fail_epochs;
        memo.clean_from_s = -1.0;
        if (!cfg.parks() || parked || now_s - memo.fail_from_s < cfg.fail_span_s - kSpanTolS)
            return BandIdentityEdge::None;
        memo.parked_from_s = now_s;
        return BandIdentityEdge::Park;
    }
    if (judged > 0) {
        memo.fail_from_s = -1.0;
        memo.fail_epochs = 0;
    }
    if (judged < kBandIdentityCleanSats) {
        memo.clean_from_s = -1.0;
        return BandIdentityEdge::None;
    }
    if (memo.clean_from_s < 0.0) memo.clean_from_s = now_s;
    if (!parked || now_s - memo.clean_from_s < cfg.return_span_s - kSpanTolS) return BandIdentityEdge::None;
    memo.parked_from_s = -1.0;
    return BandIdentityEdge::Return;
}

const SyncedEpoch& networkBandIdentity(NetworkRun& run, const SyncedEpoch& se_in, SyncedEpoch& scratch) {
    const NetworkBandIdentityConfig& cfg = bandIdentityConfig(run.config.getNetworkConfig().band_identity);
    if (!cfg.armed()) return se_in;   // off: no walk, no copy, no row
    // ---- From the run ----
    net::NetworkEntities& entities = run.ctx.entities;   // written: all (the memory; at a park, the station's carries)
    const std::vector<NetStation>& stations = run.setup.stations;
    std::map<std::pair<int, System>, BandIdentityTally>& tallies = run.ctx.counters.bid;   // written
    const GnssTime& t = se_in.time;
    const double now_s = TimeUtils::continuousGpsSeconds(t);
    // ---- End of the bindings ----
    const double bound = cfg.doppler_bound;
    const std::vector<System> systems = screenedSystems(run.config);

    std::map<std::size_t, std::set<System>> withhold;   // station index -> the constellations that leave the epoch
    for (std::size_t k = 0; k < stations.size(); ++k) {
        const auto sit = se_in.by_station.find(stations[k].name);
        if (sit == se_in.by_station.end() || sit->second.empty()) continue;
        const int i = static_cast<int>(k);
        std::map<System, std::vector<const RinexObservation*>> by_cons;
        for (const RinexObservation& obs : sit->second) by_cons[obs.system].push_back(&obs);

        // Every constellation is judged, a parked one too: that is how it comes back.
        bool station_out = false;   // the time reference is parked, and the whole station with it
        std::set<System> out;       // the constellations parked by themselves
        for (const System sys : systems) {
            net::BandIdentityMemo* memo = memoOf(entities.stations, i, sys, false);
            const bool was_parked = memo != nullptr && memo->parked_from_s >= 0.0;
            if (const auto rit = by_cons.find(sys); rit != by_cons.end()) {
                const EpochReading r = readEpoch(rit->second, modelledPhases(stations[k], sys), cfg);
                if (memo == nullptr && r.failed > 0) memo = memoOf(entities.stations, i, sys, true);
                BandIdentityTally& y = tallies[{ i, sys }];
                const BandIdentityEdge edge = memo == nullptr ? BandIdentityEdge::None
                                                              : bandIdentityStep(*memo, r.judged, r.failed, now_s, cfg);
                tallyEpoch(y, r, memo, bound, now_s, t.tow);
                if (cfg.trace && memo != nullptr && !was_parked && !station_out)
                    traceSatellites(run.traces, t, stations[k].name, sys, r, bound, memo->failing);
                if (edge == BandIdentityEdge::Park) parkEdge(run, entities, t, now_s, i, sys, r, bound, *memo, y);
                if (edge == BandIdentityEdge::Return) returnEdge(run, t, now_s, i, sys, r, bound, *memo, y);
            }
            if (memo == nullptr || memo->parked_from_s < 0.0) continue;
            if (isTimeReference(sys)) station_out = true;
            else out.insert(sys);
        }
        if (!station_out && out.empty()) continue;
        for (const auto& [sys, recs] : by_cons) {
            if (!station_out && out.count(sys) == 0) continue;
            withhold[k].insert(sys);
            const auto yit = tallies.find({ i, sys });
            if (yit == tallies.end()) continue;   // a constellation the run does not use leaves with its station, uncounted
            ++yit->second.epochs_parked;
            yit->second.records_withheld += static_cast<long long>(recs.size());
        }
    }
    if (withhold.empty()) return se_in;   // nothing withheld: no copy this epoch

    // The single copy, then the erase: whole records leave, so that everything downstream sees what it would see had
    // the RINEX records been missing.
    scratch = se_in;
    for (const auto& [k, gone] : withhold) {
        const auto sit = scratch.by_station.find(stations[k].name);
        const std::set<System>& systems_out = gone;
        std::vector<RinexObservation>& v = sit->second;
        v.erase(std::remove_if(v.begin(), v.end(),
                               [&systems_out](const RinexObservation& o) { return systems_out.count(o.system) != 0; }),
                v.end());
        if (v.empty()) scratch.by_station.erase(sit);
    }
    return scratch;
}

// ---- Run-end report: one row of kNetworkRunEndReports ----

int networkBandIdentityRunEnd(const NetworkRunEndView& v) {
    const NetworkBandIdentityConfig& cfg = bandIdentityConfig(v.config.getNetworkConfig().band_identity);
    if (!cfg.armed() || !v.log) return 0;
    const std::vector<NetStation>& stations = v.setup.stations;
    const auto stationName = [&stations](int i) {
        return i >= 0 && i < static_cast<int>(stations.size()) ? stations[static_cast<std::size_t>(i)].name
                                                               : fmt::format("#{}", i);
    };
    // The run as one row per constellation.
    struct Total { int stations{ 0 }, judged{ 0 }, failed{ 0 }; long long los{ 0 }; double max_abs{ 0.0 }; std::string at; };
    std::map<System, Total> totals;
    for (const auto& [key, y] : v.ctx.counters.bid) {
        Total& o = totals[key.second];
        ++o.stations;
        o.judged += y.los_judged > 0 ? 1 : 0;
        o.failed += y.los_failed > 0 ? 1 : 0;
        o.los += y.los_judged;
        if (y.max_abs > o.max_abs) {
            o.max_abs = y.max_abs;
            o.at = stationName(key.first) + " " + y.max_sat;
        }
    }
    if (totals.empty())
        v.log->warn("Network (BAND IDENTITY): ARMED AND INERT: no record of an active constellation reached the check.");
    for (const auto& [sys, o] : totals)
        v.log->info("Network (BAND IDENTITY, {}): {}: {} of {} station(s) judged on {} line(s) of sight, {} failed "
                    "(bound {}); largest departure of the Doppler ratio {}; {} station(s) not judged (no Doppler on two "
                    "modelled bands).",
                    cfg.parks() ? "response park" : "measure only", systemName(sys), o.judged, o.stations, o.los,
                    o.failed, cfg.doppler_bound, o.at.empty() ? std::string("none") : fmt::format("{:.4f} ({})", o.max_abs, o.at),
                    o.stations - o.judged);
    for (const auto& [key, y] : v.ctx.counters.bid) {
        if (y.los_failed == 0 && y.parks == 0) continue;
        v.log->warn("Network (BAND IDENTITY): {} {} FAILED on {} of {} line(s) of sight judged, {} satellite(s), TOW "
                    "{:.0f} to {:.0f}; longest run of failing epochs {:.0f} s ({} epoch(s)); largest departure {:.4f} "
                    "({}). EDGES: {} park, {} return; {} epoch(s) withheld ({} record(s)), {} carried value(s) erased, "
                    "{} held integer(s) released.",
                    stationName(key.first), systemName(key.second), y.los_failed, y.los_judged, y.sats_failed.size(),
                    y.first_fail_tow, y.last_fail_tow, y.longest_fail_s, y.longest_fail_epochs, y.max_abs, y.max_sat,
                    y.parks, y.returns, y.epochs_parked, y.records_withheld, y.carries_erased, y.links_released);
    }
    return 0;
}

}  // namespace GnssProcessor
