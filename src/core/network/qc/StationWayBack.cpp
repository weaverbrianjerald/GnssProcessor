// The way back of a station the verdict holds out for good (network.station_verdict_retry): a final edge sets a wait,
// after it the station is proven again by the return's own proof, and after the third failed retry it is abandoned, or
// tried again after the same wait without end (network.station_verdict_retry_every_s).
// The file comment of include/network/qc/StationWayBack.hpp states the rule and its numbers.

#include "network/qc/StationWayBack.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"       // NetworkEpoch
#include "network/driver/Run.hpp"         // NetworkRun
#include "network/driver/RunTypes.hpp"    // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationVerdict.hpp"   // stationVerdictTowOf
#include "network/runend/RunEnd.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace GnssProcessor {

namespace {

/// A retry's number in the reports: "2 of 3" up to the last retry, "5" for a try past it.
std::string retryCountText(int n) {
    return n <= StationWayBackRule::kMaxFailed ? fmt::format("{} of {}", n, StationWayBackRule::kMaxFailed)
                                               : fmt::format("{}", n);
}

/// The limit beside a retry's number in the events: none for a try past the last retry.
std::optional<double> retryLimitOf(int n) {
    if (n > StationWayBackRule::kMaxFailed) return std::nullopt;
    return static_cast<double>(StationWayBackRule::kMaxFailed);
}

}  // namespace

const char* stationVerdictFinalText(net::StationVerdictFinal f) {
    switch (f) {
        case net::StationVerdictFinal::None: return "none";
        case net::StationVerdictFinal::Unsettled: return "unsettled";
        case net::StationVerdictFinal::Unstable: return "unstable";
        case net::StationVerdictFinal::NamedAgain: return "named_again";
        case net::StationVerdictFinal::Operator: return "operator";
        case net::StationVerdictFinal::OperatorRefused: return "operator_refused";
    }
    return "none";
}

int stationWayBackRecentOutEdges(const net::StationWayBack& way, double now_s) {
    return static_cast<int>(std::count_if(way.out_history_s.begin(), way.out_history_s.end(), [now_s](double t) {
        return t >= 0.0 && now_s - t < StationWayBackRule::kOutEdgeWindowS;
    }));
}

bool stationWayBackProven(net::StationVerdictRecord& rec, double now_s) {
    if (rec.state == net::StationVerdictState::Out || rec.returned_s < 0.0
        || now_s - rec.returned_s < StationWayBackRule::kProvenS)
        return false;
    rec.way.failed = 0;
    rec.way.trying = false;
    rec.returned_s = -1.0;
    rec.returned_held = false;
    return true;
}

bool stationWayBackRetryDue(const net::StationVerdictRecord& rec, double now_s) {
    return rec.state == net::StationVerdictState::Out && rec.final_out != net::StationVerdictFinal::None
           && rec.way.next_retry_s >= 0.0 && now_s >= rec.way.next_retry_s - 0.5;
}

void stationWayBackStartRetry(net::StationVerdictRecord& rec) {
    rec.final_out = net::StationVerdictFinal::None;   // under proof again: the return's step starts a station-user
    rec.planted = false;
    rec.planted_back_s = -1.0;
    rec.way.final_s = -1.0;
    rec.way.next_retry_s = -1.0;
    rec.way.trying = true;
    rec.way.proof_s = -1.0;
}

StationWayBackEdge stationWayBackEpochEnd(net::StationVerdictRecord& rec, double now_s, double retry_s,
                                          double every_s) {
    using F = net::StationVerdictFinal;
    StationWayBackEdge e;
    if (rec.state != net::StationVerdictState::Out) return e;
    if (rec.out_s == now_s) {
        // An out edge of this epoch, whatever wrote it.
        rec.way.proof_s = -1.0;
        // An operator's plant or command says nothing about the station: not in its history, no failed retry.
        if (!rec.planted) {
            std::rotate(rec.way.out_history_s.begin(), rec.way.out_history_s.begin() + 1, rec.way.out_history_s.end());
            rec.way.out_history_s.back() = now_s;
            // Out again inside its first day back: the retry failed, with no second proof.
            if (rec.way.trying && rec.final_out == F::None) rec.final_out = F::NamedAgain;
        }
    }
    // Out by the operator's word, or waiting for it: no retry.
    if (rec.final_out == F::None || rec.final_out == F::Operator || rec.final_out == F::OperatorRefused
        || rec.way.final_s >= 0.0)
        return e;
    e.newly_final = true;
    rec.way.final_s = now_s;
    e.retry_failed = rec.way.trying;
    if (rec.way.trying) ++rec.way.failed;
    rec.way.trying = false;
    const bool last_failed = rec.way.failed >= StationWayBackRule::kMaxFailed;
    if (last_failed && every_s <= 0.0) {
        e.abandoned = true;
        rec.way.next_retry_s = -1.0;
        return e;
    }
    e.every = last_failed && rec.way.failed == StationWayBackRule::kMaxFailed;
    e.wait_s = last_failed ? every_s : std::ldexp(retry_s, rec.way.failed);   // doubled at each failed retry up to the last
    rec.way.next_retry_s = now_s + e.wait_s;
    return e;
}

void networkStationWayBackOpen(NetworkRun& run, const NetworkEpoch& ep,
                               const std::map<std::string, std::vector<RinexObservation>>& withheld) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_way_back) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    StationWayBackCounters& c = ctx.counters;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const StationId id{static_cast<int>(i)};
        if (net::get(sta_rows, id, &net::StationState::verdict) == nullptr) continue;
        net::StationVerdictRecord& rec = net::put(sta_rows, id, &net::StationState::verdict);
        const std::string& name = stations[i].name;
        rec.out_edges = stationWayBackRecentOutEdges(rec.way, now_s);
        const double returned_s = rec.returned_s;
        const int failed = rec.way.failed;
        if (stationWayBackProven(rec, now_s)) {
            ++c.wb_proven;
            c.wb_report.push_back(fmt::format("PROVEN {} at tow {:.1f}: in for {:g} s since its return; {} failed "
                                              "retr(y/ies) forgotten", name, se.time.tow, now_s - returned_s, failed));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_proven", "", name, now_s - returned_s,
                                 StationWayBackRule::kProvenS, "start_over",
                                 fmt::format("returned={:.1f};failed={}", stationVerdictTowOf(returned_s), failed));
            continue;
        }
        if (!stationWayBackRetryDue(rec, now_s)) continue;
        const auto w = withheld.find(name);
        if (w == withheld.end() || w->second.empty()) {
            ++c.wb_waiting;   // no data to prove: the retry waits for the station's first epoch with data
            continue;
        }
        const net::StationVerdictFinal why = rec.final_out;
        const double waited_s = now_s - rec.way.final_s;
        stationWayBackStartRetry(rec);
        ++c.wb_retries;
        if (rec.way.failed >= StationWayBackRule::kMaxFailed) ++c.wb_every_tries;
        c.wb_report.push_back(fmt::format("RETRY {} at tow {:.1f}: retry {}, {:.0f} s after its final edge ({}); "
                                          "a station-user proves it again", name, se.time.tow,
                                          retryCountText(rec.way.failed + 1), waited_s, stationVerdictFinalText(why)));
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_retry", "", name, static_cast<double>(rec.way.failed + 1),
                             retryLimitOf(rec.way.failed + 1), "prove",
                             fmt::format("final={};waited_s={:.0f};out_since={:.1f}", stationVerdictFinalText(why),
                                         waited_s, stationVerdictTowOf(rec.out_s)));
    }
}

void networkStationWayBackClose(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_way_back) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    StationWayBackCounters& c = ctx.counters;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const StationId id{static_cast<int>(i)};
        const net::StationVerdictRecord* seen = net::get(sta_rows, id, &net::StationState::verdict);
        if (seen == nullptr || seen->state != net::StationVerdictState::Out) continue;
        net::StationVerdictRecord& rec = net::put(sta_rows, id, &net::StationState::verdict);
        const std::string& name = stations[i].name;
        const StationWayBackEdge e =
            stationWayBackEpochEnd(rec, now_s, ctx.knobs.way_back_retry_s, ctx.knobs.way_back_every_s);
        if (!e.newly_final) continue;
        ++c.wb_finals;
        const char* why = stationVerdictFinalText(rec.final_out);
        if (e.retry_failed) {
            ++c.wb_failed;
            c.wb_report.push_back(fmt::format("RETRY FAILED {} at tow {:.1f} ({}): {} in a row", name, se.time.tow,
                                              why, retryCountText(rec.way.failed)));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_retry_failed", "", name, static_cast<double>(rec.way.failed),
                                 retryLimitOf(rec.way.failed), "stay_out",
                                 fmt::format("final={}", why));
        }
        if (e.abandoned) {
            ++c.wb_abandoned;
            c.wb_report.push_back(fmt::format("ABANDONED {} at tow {:.1f}: {} failed retries in a row; out until an "
                                              "operator acts", name, se.time.tow, rec.way.failed));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_abandoned", "", name, static_cast<double>(rec.way.failed),
                                 static_cast<double>(StationWayBackRule::kMaxFailed), "stay_out",
                                 fmt::format("final={}", why));
            continue;
        }
        if (e.every) {
            ++c.wb_every;
            c.wb_report.push_back(fmt::format("TRIED WITHOUT END {} from tow {:.1f}: {} failed retries in a row; tried "
                                              "again {:g} s after each failure from here (an operator should look at "
                                              "it)", name, se.time.tow, rec.way.failed, e.wait_s));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_retry_every", "", name, static_cast<double>(rec.way.failed),
                                 static_cast<double>(StationWayBackRule::kMaxFailed), "wait",
                                 fmt::format("final={};every_s={:.0f}", why, e.wait_s));
        }
        c.wb_report.push_back(fmt::format("WAITS {} at tow {:.1f} (final: {}): proven again in {:.0f} s, at tow {:.1f}",
                                          name, se.time.tow, why, e.wait_s,
                                          stationVerdictTowOf(rec.way.next_retry_s)));
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_retry_set", "", name, e.wait_s, std::nullopt, "wait",
                             fmt::format("final={};failed={};next_retry={:.1f}", why, rec.way.failed,
                                         stationVerdictTowOf(rec.way.next_retry_s)));
    }
}

int networkStationWayBackRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_way_back) return 0;
    const StationWayBackCounters& c = ctx.counters;
    std::string waiting, abandoned, by_operator, refused, every;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec == nullptr || rec->state != net::StationVerdictState::Out
            || rec->final_out == net::StationVerdictFinal::None)
            continue;
        std::string& list = rec->final_out == net::StationVerdictFinal::Operator          ? by_operator
                            : rec->final_out == net::StationVerdictFinal::OperatorRefused ? refused
                            : rec->way.next_retry_s >= 0.0                                ? waiting
                                                                                          : abandoned;
        list += (list.empty() ? "" : " ") + v.setup.stations[i].name;
        if (rec->way.failed >= StationWayBackRule::kMaxFailed && rec->way.next_retry_s >= 0.0)
            every += (every.empty() ? "" : " ") + v.setup.stations[i].name;
    }
    v.log->info("Network (station verdict, the way back): ARMED (network.station_verdict_retry), the first wait {:g} s. "
                "{} final edge(s) read; {} retr(y/ies) started, {} failed, {} station-epoch(s) of a retry due without "
                "data; {} station(s) proven after {:g} s in; {} abandoned after {} failed retries in a row.  At the "
                "end: waiting for a retry: {}; abandoned: {}; out by the operator: {}.  0 final edges with stations unsettled, unstable or "
                "named again above is inert wiring.",
                ctx.knobs.way_back_retry_s, c.wb_finals, c.wb_retries, c.wb_failed, c.wb_waiting, c.wb_proven,
                StationWayBackRule::kProvenS, c.wb_abandoned, StationWayBackRule::kMaxFailed,
                waiting.empty() ? "none" : waiting, abandoned.empty() ? "none" : abandoned,
                by_operator.empty() ? "none" : by_operator);
    if (ctx.knobs.way_back_every_s > 0.0)
        v.log->info("Network (station verdict, the way back): the tries without end ARMED "
                    "(network.station_verdict_retry_every_s), {:g} s after each failure past the third.  {} station(s) "
                    "came to them; {} of the retries above are such; waiting for one at the end: {}.",
                    ctx.knobs.way_back_every_s, c.wb_every, c.wb_every_tries, every.empty() ? "none" : every);
    if (!refused.empty())
        v.log->info("Network (station verdict, the way back): out until the operator's next command, their given "
                    "coordinate refused by the up check: {}.", refused);
    for (const std::string& line : c.wb_report) v.log->info("Network (station verdict, the way back): {}", line);
    return 0;
}

}  // namespace GnssProcessor
