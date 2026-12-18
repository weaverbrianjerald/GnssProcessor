// The station verdict (network.station_verdict): RAIM's attribution makes a station suspect, the congruence
// screen confirms it out; a suspect station is barred from the chain's datum roles (ChainDatum.cpp), an out
// station's observations are withheld at the network's input.  The file comment of
// include/network/qc/StationVerdict.hpp states the rule and its numbers.

#include "network/qc/StationVerdict.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/Congruence.hpp"  // CongruenceHit
#include "network/qc/StationReturn.hpp"  // StationUserRule (the return's limit on out edges)
#include "network/runend/RunEnd.hpp"
#include "network/solve/SolveGlue.hpp"  // NetworkPostFitHandoff
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The time of week of a planted verdict for @p name at @p tow, if one of @p plants names it ("STATION@tow").
bool plantedAt(const std::vector<std::string>& plants, const std::string& name, double tow) {
    for (const std::string& p : plants) {
        const std::size_t at = p.find('@');
        if (at == std::string::npos || p.compare(0, at, name) != 0 || at != name.size()) continue;
        if (std::abs(std::strtod(p.c_str() + at + 1, nullptr) - tow) < 0.5) return true;
    }
    return false;
}

/// The return time of the planted verdict for @p name at @p tow ("STATION@out@back"); -1 for none.
double plantedBackTow(const std::vector<std::string>& plants, const std::string& name, double tow) {
    for (const std::string& p : plants) {
        const std::size_t at = p.find('@');
        if (at == std::string::npos || p.compare(0, at, name) != 0 || at != name.size()) continue;
        char* end = nullptr;
        if (std::abs(std::strtod(p.c_str() + at + 1, &end) - tow) >= 0.5) continue;
        return end != nullptr && *end == '@' ? std::strtod(end + 1, nullptr) : -1.0;
    }
    return -1.0;
}

/// The median of @p v (the mean of the two middle values for an even count); 0 for none.
double medianOf(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

}  // namespace

StationVerdictEdges stationVerdictStep(net::StationVerdictRecord& r, const StationVerdictInput& in) {
    using S = net::StationVerdictState;
    using R = StationVerdictRule;
    StationVerdictEdges e;
    if (r.state == S::Out) return e;   // the return edge is the station-user's (network/qc/StationReturn.cpp)
    if (in.swept) {
        if (r.first_swept_tow < 0.0) r.first_swept_tow = in.tow;
        if (in.calibrated) r.calibrated = true;
    }
    if (in.planted) {
        r.state = S::Out;
        r.out_tow = in.tow;
        r.out_t = 0.0;
        r.planted = true;
        r.planted_back_tow = in.planted_back_tow;
        ++r.out_edges;
        e.out = true;
        return e;
    }
    // The guard: nothing is read before the screen is calibrated for the station, nor in its first sweeps.
    const bool readable = r.calibrated && r.first_swept_tow >= 0.0 && in.tow >= r.first_swept_tow + R::kStationGuardS;
    const bool named = in.prominence && *in.prominence > R::kSuspectProminence;
    const bool over_t = in.swept && in.calibrated && in.t > R::kOutT;
    if (!readable) {
        e.guarded = named || over_t;
        return e;
    }
    // The clearing first: a naming at this epoch opens a new episode rather than extending a stale one.
    if (r.state == S::Suspect && in.tow - r.last_named_tow >= R::kClearQuietS) {
        r.state = S::In;
        r.chronic_reported = false;
        e.cleared = true;
    }
    if (named) {
        e.named = true;
        if (r.state != S::Suspect) {
            r.state = S::Suspect;
            r.suspect_since_tow = in.tow;
            e.suspect = true;
        }
        r.last_named_tow = in.tow;
        r.last_prominence = *in.prominence;
        if (!r.chronic_reported && in.tow - r.suspect_since_tow > R::kChronicS) {
            r.chronic_reported = true;
            e.chronic = true;
        }
    }
    if (r.state == S::Suspect && over_t) {
        r.state = S::Out;
        r.out_tow = in.tow;
        r.out_t = in.t;
        ++r.out_edges;
        e.out = true;
    }
    return e;
}

void stationVerdictReturned(net::StationVerdictRecord& r, double now_s) {
    r.state = net::StationVerdictState::In;
    r.return_pending = true;
    r.returned_s = now_s;
    r.first_swept_tow = -1.0;   // the guard starts again from the station's first sweep back
    r.suspect_since_tow = -1.0;
    r.last_named_tow = -1.0;
    r.chronic_reported = false;
    r.planted = false;
    r.planted_back_tow = -1.0;
}

std::vector<std::size_t> stationVerdictRuleS(const std::vector<long long>& links,
                                             const std::vector<long long>& fraction, double factor) {
    std::vector<double> share;
    for (std::size_t i = 0; i < links.size(); ++i)
        if (links[i] > 0)
            share.push_back(static_cast<double>(i < fraction.size() ? fraction[i] : 0)
                            / static_cast<double>(links[i]));
    const double med = medianOf(share);
    std::vector<std::size_t> named;
    if (!(med > 0.0)) return named;
    for (std::size_t i = 0; i < links.size(); ++i) {
        if (links[i] <= 0) continue;
        const double s = static_cast<double>(i < fraction.size() ? fraction[i] : 0) / static_cast<double>(links[i]);
        if (s >= factor * med) named.push_back(i);
    }
    return named;
}

void stationVerdictRuleSQuiet(StationVerdictCounters& c, int station, double until_s) {
    if (station < 0) return;
    const std::size_t i = static_cast<std::size_t>(station);
    if (c.sv_rs_quiet_until_s.size() <= i) c.sv_rs_quiet_until_s.resize(i + 1, -1.0);
    c.sv_rs_quiet_until_s[i] = until_s;
}

void stationVerdictTallyLink(StationVerdictCounters& c, int station, const std::string& sat, bool fraction,
                             double now_s) {
    if (station < 0 || sat.empty() || sat[0] != 'G') return;
    const std::size_t i = static_cast<std::size_t>(station);
    if (i < c.sv_rs_quiet_until_s.size() && now_s < c.sv_rs_quiet_until_s[i]) {
        ++c.sv_rs_quiet_links;
        return;
    }
    if (c.sv_rs_links.size() <= i) {
        c.sv_rs_links.resize(i + 1, 0);
        c.sv_rs_fraction.resize(i + 1, 0);
    }
    ++c.sv_rs_links[i];
    if (fraction) ++c.sv_rs_fraction[i];
}

namespace {

/// Closes a station's open window: its means, then into the reference or read against it.
StationNetVarWindow closeNetVarWindow(StationVerdictCounters& c, StationNetVar& s) {
    using R = StationVerdictRule;
    StationNetVarWindow w;
    w.window = s.window;
    w.code_n = s.code_n;
    w.phase_n = s.phase_n;
    w.code = s.code_n > 0 ? s.code_z2 / static_cast<double>(s.code_n) : 0.0;
    w.phase = s.phase_n > 0 ? s.phase_z2 / static_cast<double>(s.phase_n) : 0.0;
    const bool code_ref = static_cast<int>(s.base_code.size()) < R::kNetVarBaseWindows;
    const bool phase_ref = static_cast<int>(s.base_phase.size()) < R::kNetVarBaseWindows;
    if (code_ref && s.code_n > 0) s.base_code.push_back(w.code);
    if (phase_ref && s.phase_n > 0) s.base_phase.push_back(w.phase);
    if (code_ref || phase_ref) return w;   // a reference window: not read
    w.base_code = medianOf(s.base_code);
    w.base_phase = medianOf(s.base_phase);
    if (w.base_code > 0.0 && s.code_n > 0) w.ratio_code = w.code / w.base_code;
    if (w.base_phase > 0.0 && s.phase_n > 0) w.ratio_phase = w.phase / w.base_phase;
    w.read = true;
    ++s.windows_read;
    ++c.sv_nv_windows;
    s.max_code = std::max(s.max_code, w.ratio_code);
    if (w.ratio_phase > s.max_phase) {
        s.max_phase = w.ratio_phase;
        s.max_phase_window = w.window;
    }
    if (w.ratio_phase >= R::kNetVarPhaseBar) {
        ++s.over;
        ++c.sv_nv_over;
    }
    return w;
}

}  // namespace

std::optional<StationNetVarWindow> stationVerdictNetVarianceEpoch(StationVerdictCounters& c, int station,
                                                                  int n_stations, double now_s, double code_z2,
                                                                  long long code_n, double phase_z2,
                                                                  long long phase_n) {
    if (station < 0 || station >= n_stations || (code_n <= 0 && phase_n <= 0)) return std::nullopt;
    if (c.sv_nv_t0 < 0.0) c.sv_nv_t0 = now_s;
    if (static_cast<int>(c.sv_nv.size()) < n_stations) c.sv_nv.resize(static_cast<std::size_t>(n_stations));
    StationNetVar& s = c.sv_nv[static_cast<std::size_t>(station)];
    const int w = static_cast<int>(std::floor((now_s - c.sv_nv_t0) / StationVerdictRule::kNetVarWindowS));
    std::optional<StationNetVarWindow> closed;
    if (w != s.window) {
        if (s.window >= 0 && (s.code_n > 0 || s.phase_n > 0)) closed = closeNetVarWindow(c, s);
        s.window = w;
        s.code_z2 = s.phase_z2 = 0.0;
        s.code_n = s.phase_n = 0;
    }
    s.code_z2 += code_z2;
    s.code_n += code_n;
    s.phase_z2 += phase_z2;
    s.phase_n += phase_n;
    return closed;
}

void networkStationVerdict(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<std::pair<int, double>>& prominence = ep.solve.handoff.station_prominence;
    const std::vector<CongruenceHit>& cg_hits = ep.events.census.cg_hits;
    const NetworkConfig& nc = run.config.getNetworkConfig();
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    const double tow = se.time.tow;
    const bool topo = nc.trace_topology;
    if (c.sv_first_tow < 0.0) c.sv_first_tow = tow;
    const std::map<int, double> prom_of(prominence.begin(), prominence.end());
    std::map<int, const CongruenceHit*> hit_of;
    for (const CongruenceHit& h : cg_hits)
        if (h.station >= 0 && !h.null_geom) hit_of[h.station] = &h;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const std::string& name = stations[i].name;
        StationVerdictInput in;
        in.tow = tow;
        if (const auto p = prom_of.find(si); p != prom_of.end()) in.prominence = p->second;
        if (const auto h = hit_of.find(si); h != hit_of.end()) {
            in.swept = true;
            in.calibrated = !h->second->raw_formal;
            in.t = h->second->t;
        }
        in.planted = plantedAt(nc.station_verdict_plant, name, tow);
        if (in.planted) in.planted_back_tow = plantedBackTow(nc.station_verdict_plant, name, tow);
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        const StationVerdictEdges e = stationVerdictStep(rec, in);
        if (e.guarded) ++c.sv_guarded;
        if (e.named) ++c.sv_namings;
        if (e.cleared) {
            ++c.sv_cleared;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_cleared", "", name, std::nullopt, std::nullopt, "recouple",
                                 fmt::format("suspect_since={:.1f};last_named={:.1f}", rec.suspect_since_tow,
                                             rec.last_named_tow));
        }
        if (e.suspect) {
            ++c.sv_suspect_episodes;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_suspect", "", name, rec.last_prominence,
                                 StationVerdictRule::kSuspectProminence, "bar_roles",
                                 "barred as datum receiver and satellite host from the next epoch; data kept");
        }
        if (e.chronic) {
            ++c.sv_chronic;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_chronic", "", name, tow - rec.suspect_since_tow,
                                 StationVerdictRule::kChronicS, "report",
                                 fmt::format("suspect_since={:.1f};prominence={:.1f}", rec.suspect_since_tow,
                                             rec.last_prominence));
        }
        if (e.out) {
            if (rec.planted) ++c.sv_out_planted;
            else ++c.sv_out;
            const std::string how = rec.planted
                ? std::string("planted")
                : fmt::format("rule: t={:.2f} (over {:g}), prominence {:.1f} (over {:g}), suspect since {:.1f}", rec.out_t,
                              StationVerdictRule::kOutT, rec.last_prominence, StationVerdictRule::kSuspectProminence,
                              rec.suspect_since_tow);
            const bool returns = ctx.knobs.station_verdict_return;
            c.sv_report.push_back(fmt::format("OUT {} at tow {:.1f} ({}); its observations withheld from the next "
                                              "epoch {}", name, tow, how,
                                              returns ? fmt::format("until its return (out edge {})", rec.out_edges)
                                                      : std::string("to the end of the run")));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_out", "", name,
                                 rec.planted ? std::optional<double>() : std::optional<double>(rec.out_t),
                                 rec.planted ? std::optional<double>() : std::optional<double>(StationVerdictRule::kOutT),
                                 "decouple",
                                 returns ? fmt::format("{};return=after_proof;out_edge={}", how, rec.out_edges)
                                         : fmt::format("{};return=not_built", how));
            // A station out for the third time is not a still point: out to the end, with no station-user.
            if (returns && rec.out_edges >= StationUserRule::kUnstableOutEdges) {
                rec.final_out = net::StationVerdictFinal::Unstable;
                ++c.sv_unstable;
                c.sv_report.push_back(fmt::format("UNSTABLE {} at tow {:.1f}: out for the {}rd time; out to the end of "
                                                  "the run", name, tow, rec.out_edges));
                if (topo)
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_unstable", "", name, static_cast<double>(rec.out_edges),
                                     static_cast<double>(StationUserRule::kUnstableOutEdges), "stay_out",
                                     fmt::format("adoptions={}", rec.adoptions));
            }
        }
    }
    // Rule S (measure only) at each whole hour from the third.
    const int hours = static_cast<int>(std::floor((tow - c.sv_first_tow) / 3600.0 + 1e-9));
    while (c.sv_rule_s_hours < hours) {
        const int h = ++c.sv_rule_s_hours;
        if (h < StationVerdictRule::kRuleSFirstHour) continue;
        for (const std::size_t i : stationVerdictRuleS(c.sv_rs_links, c.sv_rs_fraction, StationVerdictRule::kRuleSFactor)) {
            if (i >= stations.size()) continue;
            if (c.sv_rs_named.size() <= i) c.sv_rs_named.resize(i + 1, 0);
            if (c.sv_rs_named[i]) continue;
            c.sv_rs_named[i] = 1;
            ++c.sv_rule_s_names;
            const double share = static_cast<double>(c.sv_rs_fraction[i]) / static_cast<double>(c.sv_rs_links[i]);
            c.sv_report.push_back(fmt::format("RULE S (measure only) {} at hour {}: {:.4f} of {} GPS link-epochs "
                                              "refused for fraction", stations[i].name, h, share, c.sv_rs_links[i]));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_integer_flag", "", stations[i].name, share, std::nullopt,
                                 "measure_only", fmt::format("hour={};links={};fraction={}", h, c.sv_rs_links[i],
                                                             c.sv_rs_fraction[i]));
        }
    }
}

const SyncedEpoch& networkStationVerdictWithhold(NetworkRun& run, const SyncedEpoch& se_in, SyncedEpoch& scratch,
                                                 std::map<std::string, std::vector<RinexObservation>>& withheld) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict) return se_in;
    // ---- From the run ----
    const net::StationTable& sta_rows = ctx.entities.stations;
    const std::vector<NetStation>& stations = run.setup.stations;
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    std::vector<const std::string*> out;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec != nullptr && rec->state == net::StationVerdictState::Out) out.push_back(&stations[i].name);
    }
    if (out.empty()) return se_in;
    scratch = se_in;
    for (const std::string* name : out) {
        const auto it = scratch.by_station.find(*name);
        if (it == scratch.by_station.end() || it->second.empty()) continue;
        ++c.sv_withheld_station_epochs;
        c.sv_withheld_records += static_cast<long long>(it->second.size());
        // The station-users read what the withhold takes out (network/qc/StationReturn.cpp).
        if (ctx.knobs.station_verdict_return) withheld[*name] = std::move(it->second);
        it->second.clear();
    }
    return scratch;
}

int networkStationVerdictRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_verdict) return 0;
    const StationVerdictCounters& c = ctx.counters;
    long long n_suspect = 0, n_out = 0;
    std::string out_now;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec == nullptr) continue;
        if (rec->state == net::StationVerdictState::Suspect) ++n_suspect;
        if (rec->state == net::StationVerdictState::Out) {
            ++n_out;
            out_now += (out_now.empty() ? "" : " ") + v.setup.stations[i].name;
        }
    }
    v.log->info("Network (station verdict): ARMED.  {} station-epoch(s) named by RAIM's attribution over a prominence "
                "of {:g} and read, {} named or swept over a bar and not read (before the congruence screen's "
                "calibration or in a station's first {:g} s of sweeps); {} suspect episode(s), {} cleared, {} reported "
                "chronic; {} station(s) out by the rule (t over {:g} while suspect), {} planted; the withhold removed {} "
                "station-epoch(s), {} observation record(s); the chain passed over a barred datum receiver in {} "
                "election(s) and dropped {} satellite host incumbenc(y/ies) at a barred station.  At the end: {} "
                "suspect, {} out{}{}.  {}  0 "
                "named with namings read is a network the rule found no station fault in; 0 namings read is inert "
                "wiring or a quiet network.",
                c.sv_namings, StationVerdictRule::kSuspectProminence, c.sv_guarded, StationVerdictRule::kStationGuardS,
                c.sv_suspect_episodes, c.sv_cleared,
                c.sv_chronic, c.sv_out, StationVerdictRule::kOutT, c.sv_out_planted, c.sv_withheld_station_epochs,
                c.sv_withheld_records, c.sv_root_barred, c.sv_host_barred, n_suspect, n_out,
                out_now.empty() ? "" : ": ", out_now,
                ctx.knobs.station_verdict_return
                    ? "The return is armed (network.station_verdict_return): its line follows."
                    : "THE RETURN EDGE IS NOT BUILT: a station out stays out to the end of the run.");
    v.log->info("Network (station verdict, rule S: measure only): a station whose share of GPS ring-fix link-epochs "
                "refused for fraction, from the run's start, is at least {:g} times the network's median share at a "
                "whole hour from the {}rd: {} station(s) named over {} whole hour(s); it acts on nothing.{}",
                StationVerdictRule::kRuleSFactor, StationVerdictRule::kRuleSFirstHour, c.sv_rule_s_names,
                c.sv_rule_s_hours,
                // The quiet time exists only with the return; without it the line is unchanged.
                ctx.knobs.station_verdict_return
                    ? fmt::format("  A returned station's link-epochs are not tallied for {:g} s after its return: {} "
                                  "link-epoch(s) not tallied.", StationVerdictRule::kRuleSAfterReturnS,
                                  c.sv_rs_quiet_links)
                    : std::string());
    {
        // The network variance ratio (measure only): the stations with the largest ratios.
        std::vector<std::pair<double, std::size_t>> by_phase, by_code;
        for (std::size_t i = 0; i < c.sv_nv.size() && i < v.setup.stations.size(); ++i) {
            if (c.sv_nv[i].windows_read == 0) continue;
            by_phase.emplace_back(c.sv_nv[i].max_phase, i);
            by_code.emplace_back(c.sv_nv[i].max_code, i);
        }
        auto top = [&](std::vector<std::pair<double, std::size_t>>& list) {
            std::sort(list.begin(), list.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            std::string s;
            for (std::size_t k = 0; k < list.size() && k < 6; ++k)
                s += fmt::format("{}{} {:.2f}", k ? ", " : "", v.setup.stations[list[k].second].name, list[k].first);
            return s.empty() ? std::string("none") : s;
        };
        v.log->info("Network (station verdict, the network variance ratio: measure only): each station's mean w v^2 "
                    "in the network's post-fit rows by window of {:g} s, against the median of its own first {} "
                    "windows; {} station-window(s) read, {} with a phase ratio at or over {:g} (events sta_var_net); "
                    "largest phase ratios: {}; largest code ratios: {}.  It reads only with network.trace_postfit; "
                    "it acts on nothing.",
                    StationVerdictRule::kNetVarWindowS, StationVerdictRule::kNetVarBaseWindows, c.sv_nv_windows,
                    c.sv_nv_over, StationVerdictRule::kNetVarPhaseBar, top(by_phase), top(by_code));
    }
    for (const std::string& line : c.sv_report) v.log->info("Network (station verdict): {}", line);
    return 0;
}

}  // namespace GnssProcessor
