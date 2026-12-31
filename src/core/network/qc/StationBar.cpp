// The bar on new integers at a station under a question, by constellation.
// The file comment of include/network/qc/StationBar.hpp states the rule.

#include "network/qc/StationBar.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/ar/RingFixHold.hpp"      // networkRingFixReleaseStationSince
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"    // StationUser, for the destructor of the setup's set
#include "network/qc/StationVerdict.hpp"   // StationVerdictRule, StationVerdictCounters
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/RealTimeEngine.hpp"     // the receiver's engine, for its destructor
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace GnssProcessor {

namespace {

/// The constellations a bar names, for the events: their letters, or "all".
std::string namedText(const net::StationAskState& q) { return q.bar_of.empty() ? std::string("all") : q.bar_of; }

}  // namespace

bool stationBarEvidence(const StationAskTally& tally, int station, const net::StationAskState& q) {
    const auto it = tally.window.find(station);
    if (it == tally.window.end()) return false;
    int left = 0, tested = 0;
    for (const auto& [sat, l] : it->second) {
        if (2 * l.rows < tally.epochs || sat.empty() || !q.names(sat.front()) || 2 * l.held >= l.rows) continue;
        ++left;
        if (2 * l.tested >= tally.epochs) ++tested;
    }
    return 2 * tested >= left;
}

void stationBarBegin(NetworkRun& run, const NetworkEpoch& ep, int station, const std::string& systems, const char* cause) {
    NetworkRunContext& ctx = run.ctx;
    if (!stationQuestionBars(ctx.knobs.station_question)) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    StationQuestionCounters& n = ctx.counters.question;     // written
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const GnssTime& time = ep.se.time;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    const std::string_view why(cause);
    const bool elsewhere = why == "elsewhere", again = why == "again";
    net::StationVerdictRecord& rec = net::put(sta_rows, StationId{station}, &net::StationState::verdict);
    net::StationAskState& q = rec.ask;
    // A first proof 2 to 4 cm off stands: the bar that is there stays as it is, a new one is not set and nothing is given back.
    if (q.open() && rec.first_proof.standsFor(q.open_s)) {
        const bool there = q.barred() && (q.bar_of.empty() || (!elsewhere && std::all_of(systems.begin(), systems.end(), [&q](char c) { return q.names(c); })));
        if (there) return;
        ++n.bars_spared;
        if (topo)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_bar_spared", "", name, (TimeUtils::continuousGpsSeconds(time) - rec.first_proof.settled_s) / 60.0,
                                 std::nullopt, "keep", fmt::format("cause={};asked={};barred={}", cause, systems.empty() ? "all" : systems,
                                                                   q.barred() ? q.bar_of : "none"));
        return;
    }
    // What the barred constellations decided since the last ordinary window; at the question itself it is given back already.
    const auto giveBack = [&]() {
        const long long given = again ? networkRingFixReleaseStationSince(run, ep, station, q.ordinary_s, systems) : 0;
        n.bar_given_up += given;
        return given;
    };
    if (q.barred()) {
        // A question that opens under a return's bar takes it over: its own ends count from here.
        if (elsewhere) q.bar_by = StationBarBy::Elsewhere;
        else if (q.bar_by == StationBarBy::Return) q.bar_by = StationBarBy::Question;
        q.holdsBack(q.bar_of);
        if (q.bar_of.empty()) return;   // the whole station already
        if (!elsewhere && std::all_of(systems.begin(), systems.end(), [&q](char c) { return q.names(c); })) return;
        const long long given = giveBack();
        const std::string before = q.bar_of;
        q.bar_of.clear();
        q.holdsBack({});
        ++n.bars_widened;
        if (topo)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_bar_widened", "", name, std::nullopt, std::nullopt, "decouple",
                                 fmt::format("cause={};systems=all;before={};asked={};given_up={}",
                                             elsewhere ? "elsewhere" : "another_system", before, systems, given));
        return;
    }
    const long long given = giveBack();
    q.barred_s = TimeUtils::continuousGpsSeconds(time);
    q.easing_s = -1.0;
    q.bar_of = elsewhere ? std::string() : systems;
    q.holdsBack(q.bar_of);
    q.bar_by = elsewhere ? StationBarBy::Elsewhere : StationBarBy::Question;
    ++n.bars;
    if (topo)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_barred", "", name, std::nullopt, std::nullopt, "decouple",
                             fmt::format("cause={};systems={};given_up={}", cause, namedText(q), given));
}

void stationBarEnd(NetworkRun& run, const GnssTime& time, int station, net::StationAskState& q, const char* cause, bool eases) {
    StationQuestionCounters& n = run.ctx.counters.question;   // written
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const std::string_view why(cause);
    if (q.barred()) {
        const double minutes = (now_s - q.barred_s) / 60.0;
        n.bar_minutes += minutes;
        ++(why == "closing"    ? n.ended_closing
           : why == "quiet"    ? n.ended_quiet
           : why == "ordinary" ? n.ended_ordinary
           : why == "limit"    ? n.ended_limit
                               : n.ended_other);
        if (run.config.getNetworkConfig().trace_topology)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_bar_ended", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                                 minutes, std::nullopt, "recouple",
                                 fmt::format("cause={};systems={};question={};eases={}", cause, namedText(q),
                                             q.open() ? "stands" : "none", eases ? 1 : 0));
        q.barred_s = -1.0;
        q.bar_by = StationBarBy::Question;
        if (eases) {
            q.easing_s = now_s;
            return;
        }
    }
    if (eases) return;   // an easing under way goes on
    q.easing_s = -1.0;
    q.bar_of.clear();
}

void stationBarWindow(NetworkRun& run, const NetworkEpoch& ep, int station, const StationAskLinks& own, double p) {
    NetworkRunContext& ctx = run.ctx;
    if (!stationQuestionBars(ctx.knobs.station_question)) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const StationAskTally& tally = ctx.carry.station_ask;
    const GnssTime& time = ep.se.time;
    // ---- End of the bindings ----
    net::StationAskState& q = net::put(sta_rows, StationId{station}, &net::StationState::verdict).ask;
    if (!q.barred() && !q.easing()) return;
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    if (now_s - (q.barred() ? q.barred_s : q.easing_s) < StationVerdictRule::kFractionWindowS - 1e-6) return;
    if (!stationBarEvidence(tally, station, q)) return;
    const bool ordinary = p > StationAskRule::kOrdinary;
    if (!q.barred()) {
        if (!ordinary) return;
        ++ctx.counters.question.eased;
        if (run.config.getNetworkConfig().trace_topology)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_bar_eased", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                                 (now_s - q.easing_s) / 60.0, std::nullopt, "recouple", fmt::format("systems={}", namedText(q)));
        q.easing_s = -1.0;
        q.bar_of.clear();
        return;
    }
    if (q.bar_by == StationBarBy::Return) {
        if (ordinary) stationBarEnd(run, time, station, q, "ordinary", true);
        return;
    }
    const bool refused_none = std::none_of(own.begin(), own.end(), [&q](const auto& c) { return q.names(c.first) && c.second.second > 0; });
    if (q.bar_by == StationBarBy::Question && ctx.knobs.station_question != StationQuestionForm::Closing && refused_none)
        stationBarEnd(run, time, station, q, "quiet", true);
}

void stationBarOfReturn(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec) {
    if (!stationQuestionBars(run.ctx.knobs.station_question)) return;
    StationQuestionCounters& n = run.ctx.counters.question;   // written
    net::StationAskState& q = rec.ask;
    q.barred_s = TimeUtils::continuousGpsSeconds(time);
    q.easing_s = -1.0;
    q.bar_of.clear();
    q.bar_by = StationBarBy::Return;
    ++n.bars;
    ++n.bars_return;
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_barred", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                             std::nullopt, std::nullopt, "decouple", "cause=return;systems=all;given_up=0");
}

}  // namespace GnssProcessor
