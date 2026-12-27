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

/// What one epoch says of one constellation at a station, by the triggers that are on.
struct EpochJudgement {
    EpochReading     doppler;   ///< The Doppler trigger's reading.
    ThirdBandStation bands;     ///< The third-band trigger's.
    ThirdBandVerdict third;     ///< What that one says of the two modelled bands.
};

/// Judges a constellation's records of one epoch.  @p store is null where the third-band trigger does not judge.
EpochJudgement judgeEpoch(const std::vector<const RinexObservation*>& recs, const std::vector<std::string>& phases,
                          double now_s, const NetworkBandIdentityConfig& cfg, ThirdBandStore* store) {
    EpochJudgement j;
    if (cfg.doppler) j.doppler = readEpoch(recs, phases, cfg);
    if (store == nullptr) return j;
    j.bands = thirdBandStation(*store, recs, phases, now_s, cfg);
    j.third = thirdBandVerdict(j.bands, j.doppler.judged, j.doppler.failed);
    return j;
}

/// True when the third-band trigger fires at the station, whatever the witnesses say.
bool firing(const EpochJudgement& j) {
    return j.third.says == BandIdentityThird::Fire || j.third.says == BandIdentityThird::Cleared;
}

/// Adds one epoch's third-band reading to the report's row.
void tallyThird(ThirdBandTally& y, const EpochJudgement& j, double tow) {
    const ThirdBandReading& r = j.bands.main;
    if (r.digit != 0) y.digit = r.digit;
    y.epochs_judged += r.judged >= NetworkBandIdentityConfig::kThirdSats ? 1 : 0;
    if (r.d3 > y.d3_max) {
        y.d3_max = r.d3;
        y.d3_max_tow = tow;
    }
    if (!firing(j)) return;
    ++y.epochs_fired;
    y.epochs_cleared += j.third.says == BandIdentityThird::Cleared ? 1 : 0;
    if (y.first_fire_tow < 0.0) y.first_fire_tow = tow;
    y.last_fire_tow = tow;
}

/// Adds one epoch's reading to the report's row.  The memory is read after its step; a failing epoch has one.
void tallyEpoch(BandIdentityTally& y, const EpochReading& r, const net::BandIdentityMemo* memo, double bound,
                double now_s, double tow) {
    ++y.epochs;
    y.epochs_judged += r.judged > 0 ? 1 : 0;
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

/// What the witnesses say of a fire, in the events: which band is wrong, and by whom.
std::string bandsWord(const ThirdBandVerdict& v) {
    if (v.says == BandIdentityThird::Cleared) return fmt::format("cleared_by_{}", v.witness);
    return std::string(v.witness) == "not_told" ? std::string("not_told") : fmt::format("wrong_by_{}", v.witness);
}

/// Writes an event where the third-band trigger starts or stops firing at a station.  None while the constellation is
/// parked: the park and the return are the record then.
void traceThird(NetworkRun& run, const GnssTime& t, const std::string& station, System sys, const EpochJudgement& j,
                double bound, bool was_parked, bool& was_firing) {
    const ThirdBandReading& r = j.bands.main;
    const bool starts = firing(j) && !was_firing;
    const bool stops = was_firing && j.third.says == BandIdentityThird::Pass;
    if (!starts && !stops) return;
    was_firing = starts;
    if (was_parked) return;
    run.traces.emitEvent(t, "ADMISSION", starts ? "band_identity_third_fire" : "band_identity_third_pass", std::string(),
                         station, r.d3, bound, "noted",
                         fmt::format("cons={};band3={};judged={};over={};bands={}", systemName(sys),
                                     thirdBandName(r.digit), r.judged, r.over, starts ? bandsWord(j.third) : "sound"));
    if (starts && j.third.says == BandIdentityThird::Cleared && run.log)
        run.log->warn("Network (band identity): TOW {:.1f}: station '{}': its {} column is not {} (third largest departure "
                      "{:.3f}); the two modelled bands are sound ({}), so nothing is withheld.",
                      t.tow, station, thirdBandName(r.digit), thirdBandName(r.digit), r.d3, j.third.witness);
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
/// owns none (null); the third-band trigger makes it at the first epoch, for its stretches.
net::BandIdentityMemo* memoOf(net::StationTable& rows, int station, System sys, bool make) {
    if (make) return &rows[StationId{ station }].band_identity[sys];
    const auto it = rows.find(StationId{ station });
    if (it == rows.end()) return nullptr;
    const auto mit = it->second.band_identity.find(sys);
    return mit == it->second.band_identity.end() ? nullptr : &mit->second;
}

/// What leaves the network with a constellation, in words: the time reference takes the whole station with it.
std::string leaves(System sys) { return isTimeReference(sys) ? std::string("the whole station") : std::string(systemName(sys)); }

/// The parking edge: erases what the station carries for the constellation and records the edge with the trigger that
/// made it.  One thing crosses the park of a whole station, the offset its position has learned: the position belongs
/// to the station, not to the measurements that left, so it comes back held plus learned, at no more than its birth
/// sigma.
void parkEdge(NetworkRun& run, net::NetworkEntities& entities, const GnssTime& t, double now_s, int station, System sys,
              const EpochJudgement& j, const NetworkBandIdentityConfig& cfg, net::BandIdentityMemo& memo,
              BandIdentityTally& y) {
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const std::optional<System> only = isTimeReference(sys) ? std::nullopt : std::optional<System>(sys);
    const StationColdDrop dropped = networkStationColdDrop(entities, station, "", only);
    const long long erased = dropped.carries + dropped.chain_cells;
    const long long links = networkRingFixForgetStation(run, t, station, only);
    memo.failing.clear();
    ++y.parks;
    y.carries_erased += erased;
    y.links_released += links;
    const EpochReading& r = j.doppler;
    const ThirdBandReading& b = j.bands.main;
    const bool by_doppler = r.failed > 0 && now_s - memo.fail_from_s >= cfg.fail_span_s - kSpanTolS;
    if (!by_doppler) ++y.third.parks;
    const std::string detail =
        by_doppler ? fmt::format("trigger=doppler;judged={};failed={};worst={};fail_s={:.0f};fail_epochs={}", r.judged,
                                 r.failed, r.worst_sat, now_s - memo.fail_from_s, memo.fail_epochs)
                   : fmt::format("trigger=third_band;band3={};judged={};over={};bands={}", thirdBandName(b.digit), b.judged,
                                 b.over, bandsWord(j.third));
    run.traces.emitEvent(t, "ADMISSION", "band_identity_park", std::string(), name, by_doppler ? std::abs(r.worst) : b.d3,
                         by_doppler ? cfg.doppler_bound : cfg.third_band_bound, "withhold",
                         fmt::format("cons={};whole_station={};{};erased={};links={}", systemName(sys), only ? 0 : 1, detail,
                                     erased, links));
    if (!run.log) return;
    const std::string why =
        by_doppler ? fmt::format("the Doppler ratio of two {} bands is not the frequencies' for {} of {} satellite(s) (worst {} "
                                 "by {:+.4f}), for {:.0f} s",
                                 systemName(sys), r.failed, r.judged, r.worst_sat, r.worst, now_s - memo.fail_from_s)
                   : fmt::format("its third band ({}) contradicts the two modelled ones for {} of {} satellite(s) (third "
                                 "largest departure {:.3f}; which band is wrong: {})",
                                 thirdBandName(b.digit), b.over, b.judged, b.d3,
                                 std::string(j.third.witness) == "not_told"
                                     ? std::string("not told")
                                     : fmt::format("a modelled one, by {}", j.third.witness));
    run.log->warn("Network (band identity): TOW {:.1f}: station '{}' PARK {}: {}; {} carried value(s) erased, {} held "
                  "integer(s) released.",
                  t.tow, name, leaves(sys), why, erased, links);
}

/// The returning edge: records it.
void returnEdge(NetworkRun& run, const GnssTime& t, double now_s, int station, System sys, const EpochJudgement& j,
                const NetworkBandIdentityConfig& cfg, const net::BandIdentityMemo& memo, BandIdentityTally& y) {
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    ++y.returns;
    const EpochReading& r = j.doppler;
    const int third_judged = j.bands.main.judged;
    const bool by_doppler = r.judged > 0;   // the figure in the event is the Doppler's where it judges
    run.traces.emitEvent(t, "ADMISSION", "band_identity_return", std::string(), name,
                         by_doppler ? std::abs(r.worst) : j.bands.main.d3,
                         by_doppler ? cfg.doppler_bound : cfg.third_band_bound, "readmit",
                         fmt::format("cons={};whole_station={};judged={};third_judged={};clean_s={:.0f}", systemName(sys),
                                     isTimeReference(sys) ? 1 : 0, r.judged, third_judged, now_s - memo.clean_from_s));
    if (run.log)
        run.log->info("Network (band identity): TOW {:.1f}: station '{}' RETURN {}: clean for {:.0f} s ({} {} satellite(s) "
                      "judged by the Doppler, {} by the third band).",
                      t.tow, name, leaves(sys), now_s - memo.clean_from_s, r.judged, systemName(sys), third_judged);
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
                                  const NetworkBandIdentityConfig& cfg, BandIdentityThird third) {
    const bool parked = memo.parked_from_s >= 0.0;
    const bool fires = third == BandIdentityThird::Fire;
    if (failed > 0) {
        if (memo.fail_from_s < 0.0) memo.fail_from_s = now_s;
        ++memo.fail_epochs;
    } else if (judged > 0) {
        memo.fail_from_s = -1.0;
        memo.fail_epochs = 0;
    }
    if (failed > 0 || fires) {
        memo.clean_from_s = -1.0;
        const bool due = fires || now_s - memo.fail_from_s >= cfg.fail_span_s - kSpanTolS;
        if (!cfg.parks() || parked || !due) return BandIdentityEdge::None;
        memo.parked_from_s = now_s;
        return BandIdentityEdge::Park;
    }
    const bool clean = judged >= kBandIdentityCleanSats || third == BandIdentityThird::Pass
                       || third == BandIdentityThird::Cleared;
    if (!clean) {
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
                const bool third_on = cfg.third_band && sys == kThirdBandSystem;
                if (memo == nullptr && third_on) memo = memoOf(entities.stations, i, sys, true);   // its stretches
                const EpochJudgement j = judgeEpoch(rit->second, modelledPhases(stations[k], sys), now_s, cfg,
                                                    third_on ? &memo->third : nullptr);
                const EpochReading& r = j.doppler;
                if (memo == nullptr && r.failed > 0) memo = memoOf(entities.stations, i, sys, true);
                BandIdentityTally& y = tallies[{ i, sys }];
                const BandIdentityEdge edge = memo == nullptr ? BandIdentityEdge::None
                                                              : bandIdentityStep(*memo, r.judged, r.failed, now_s, cfg, j.third.says);
                tallyEpoch(y, r, memo, bound, now_s, t.tow);
                if (third_on) tallyThird(y.third, j, t.tow);
                if (cfg.trace && memo != nullptr && !was_parked && !station_out)
                    traceSatellites(run.traces, t, stations[k].name, sys, r, bound, memo->failing);
                if (third_on)
                    traceThird(run, t, stations[k].name, sys, j, cfg.third_band_bound, was_parked || station_out,
                               memo->third_firing);
                if (edge == BandIdentityEdge::Park) parkEdge(run, entities, t, now_s, i, sys, j, cfg, *memo, y);
                if (edge == BandIdentityEdge::Return) returnEdge(run, t, now_s, i, sys, j, cfg, *memo, y);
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

namespace {

/// A part of a station's epochs, in percent.
double percentOf(long long part, long long epochs) {
    return epochs > 0 ? 100.0 * static_cast<double>(part) / static_cast<double>(epochs) : 0.0;
}

/// The third-band trigger's lines: the run's totals, and each station's share of judged epochs.
template <class StationName>
void reportThirdBand(const NetworkRunEndView& v, const NetworkBandIdentityConfig& cfg, const char* mode,
                     const StationName& stationName) {
    int stations = 0, judged = 0, fired = 0;
    const ThirdBandTally* largest = nullptr;
    std::string at, list;
    for (const auto& [key, y] : v.ctx.counters.bid) {
        if (key.second != kThirdBandSystem) continue;
        const ThirdBandTally& b = y.third;
        ++stations;
        judged += b.epochs_judged > 0 ? 1 : 0;
        fired += b.epochs_fired > 0 ? 1 : 0;
        if (b.d3_max > 0.0 && (largest == nullptr || b.d3_max > largest->d3_max)) {
            largest = &b;
            at = stationName(key.first);
        }
        list += fmt::format("{}{} {}", list.empty() ? "" : ", ", stationName(key.first),
                            b.digit == 0 ? std::string("none")
                                         : fmt::format("{} {:.0f}% {:.3f}", thirdBandName(b.digit),
                                                       percentOf(b.epochs_judged, y.epochs), b.d3_max));
    }
    v.log->info("Network (BAND IDENTITY, third band, {}): {}: {} of {} station(s) judged, {} fired (bound {}); largest departure "
                "of three satellites {}.",
                mode, systemName(kThirdBandSystem), judged, stations, fired, cfg.third_band_bound,
                largest == nullptr ? std::string("none") : fmt::format("{:.3f} ({}, TOW {:.0f})", largest->d3_max, at, largest->d3_max_tow));
    if (!list.empty())
        v.log->info("Network (BAND IDENTITY, third band): by station its band, its share of judged epochs and its largest "
                    "departure: {}.",
                    list);
}

/// What the check does not cover, by name: for each constellation the stations the Doppler trigger does not judge, and
/// those of them no trigger does.  A station is judged by a trigger that judges it at half of its epochs or more.
template <class StationName>
void reportCoverage(const NetworkRunEndView& v, const NetworkBandIdentityConfig& cfg, const StationName& stationName) {
    struct Row { int stations{ 0 }, not_by_doppler{ 0 }; std::string names, uncovered; };
    const auto add = [](std::string& list, const std::string& name, double percent) {
        list += (list.empty() ? "" : ", ") + name + (percent > 0.0 ? fmt::format(" {:.0f}%", percent) : std::string());
    };
    const auto readsThird = [&cfg](System sys) { return cfg.third_band && sys == kThirdBandSystem; };
    std::map<System, Row> rows;
    for (const auto& [key, y] : v.ctx.counters.bid) {
        Row& o = rows[key.second];
        ++o.stations;
        const double by_doppler = percentOf(y.epochs_judged, y.epochs);
        if (by_doppler >= 50.0) continue;
        ++o.not_by_doppler;
        add(o.names, stationName(key.first), by_doppler);
        const double by_third = readsThird(key.second) ? percentOf(y.third.epochs_judged, y.epochs) : 0.0;
        if (by_third < 50.0) add(o.uncovered, stationName(key.first), by_third);
    }
    for (const auto& [sys, o] : rows)
        v.log->info("Network (BAND IDENTITY, coverage): {}: the Doppler{} does not judge {} of {} station(s){}{}; NOT COVERED{}: "
                    "{}.  (Not judged: at under half of its epochs; a percentage is the share that is.)",
                    systemName(sys), cfg.doppler ? "" : " (off)", o.not_by_doppler, o.stations,
                    o.names.empty() ? "" : ": ", o.names,
                    readsThird(sys) ? " by the third band either" : "",
                    o.uncovered.empty() ? std::string("none") : o.uncovered);
}

}  // namespace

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
    const char* mode = cfg.parks() ? "response park" : "measure only";
    if (cfg.doppler)
        for (const auto& [sys, o] : totals)
            v.log->info("Network (BAND IDENTITY, {}): {}: {} of {} station(s) judged on {} line(s) of sight, {} failed "
                        "(bound {}); largest departure of the Doppler ratio {}; {} station(s) not judged (no Doppler on "
                        "two modelled bands).",
                        mode, systemName(sys), o.judged, o.stations, o.los, o.failed, cfg.doppler_bound,
                        o.at.empty() ? std::string("none") : fmt::format("{:.4f} ({})", o.max_abs, o.at), o.stations - o.judged);
    if (cfg.third_band) reportThirdBand(v, cfg, mode, stationName);
    reportCoverage(v, cfg, stationName);
    for (const auto& [key, y] : v.ctx.counters.bid) {
        const std::string who = fmt::format("{} {}", stationName(key.first), systemName(key.second));
        if (y.los_failed > 0)
            v.log->warn("Network (BAND IDENTITY): {} FAILED on {} of {} line(s) of sight judged, {} satellite(s), TOW {:.0f} "
                        "to {:.0f}; longest run of failing epochs {:.0f} s ({} epoch(s)); largest departure {:.4f} ({}).",
                        who, y.los_failed, y.los_judged, y.sats_failed.size(), y.first_fail_tow, y.last_fail_tow,
                        y.longest_fail_s, y.longest_fail_epochs, y.max_abs, y.max_sat);
        if (y.third.epochs_fired > 0)
            v.log->warn("Network (BAND IDENTITY): {} FIRED by its third band ({}) at {} of {} judged epoch(s), TOW {:.0f} to "
                        "{:.0f}; largest departure of three satellites {:.3f}; at {} of them the two modelled bands were "
                        "cleared (the third column is wrong: reported only).",
                        who, thirdBandName(y.third.digit), y.third.epochs_fired, y.third.epochs_judged, y.third.first_fire_tow,
                        y.third.last_fire_tow, y.third.d3_max, y.third.epochs_cleared);
        if (y.parks > 0)
            v.log->warn("Network (BAND IDENTITY): {} EDGES: {} park, {} return (parked by the Doppler {}, by the third band "
                        "{}); {} epoch(s) withheld ({} record(s)), {} carried value(s) erased, {} held link(s) released at "
                        "the park.",
                        who, y.parks, y.returns, y.parks - y.third.parks, y.third.parks, y.epochs_parked,
                        y.records_withheld, y.carries_erased, y.links_released);
    }
    return 0;
}

}  // namespace GnssProcessor
