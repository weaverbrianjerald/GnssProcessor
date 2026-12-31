// The earthquake response (network.station_open_response): see network/qc/StationOpen.hpp.

#include "network/qc/StationOpen.hpp"

#include "network/ar/RingFixHold.hpp"               // networkRingFixReleaseStationSince (holds since the event)
#include "network/carry/StationPositionPrior.hpp"   // the position records, the pull, the open test
#include "network/diag/RunTraces.hpp"
#include "network/qc/Congruence.hpp"      // CongruenceHit (the screen's statistic)
#include "network/qc/Raim.hpp"            // StationPhaseMisfit and its test
#include "network/qc/StationReturn.hpp"   // stationPastMovedFloors (the floors of moved)
#include "network/qc/StationVerdict.hpp"  // the pull's bar
#include "network/slip/StationMove.hpp"   // stationMoveLevel, StationMovePlace
#include "network/slip/StationMovePlace.hpp"   // stationPlaceTake
#include "network/driver/RunTypes.hpp"    // NetStation, StationAssembly
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"   // SyncedEpoch (the events' time)

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <tuple>

namespace GnssProcessor {

namespace {

constexpr double kGuardS        = 600.0;   ///< A station's first seconds (from its first carried position or re-birth).
constexpr double kWindowS       = 300.0;   ///< The rejoin's window.
constexpr std::size_t kRejoinMarks = 6;    ///< The earlier window ends the rejoin compares.
constexpr double kRejoinFloorM  = 1e-3;    ///< The rejoin's tolerance floor (m).
constexpr double kOpenAfterS    = 1e-3;    ///< Routes B and C: the opening's time after the epoch's (the next epoch's).
constexpr double kOpenLimitS    = 7200.0;  ///< An opening stands at most this long, then it is closed.
constexpr double kShieldS       = 3600.0;  ///< The verdict leaves a station alone this long from its opening's start.

/// Whether a station is in its first seconds (no carried position yet counts as guarded).
bool stationOpenGuarded(const net::StationPositionCarry* pc, double now_s) {
    if (pc == nullptr || pc->first_s < 0.0) return true;
    const double from = pc->reborn_s >= 0.0 ? std::max(pc->first_s, pc->reborn_s) : pc->first_s;
    return now_s - from < kGuardS;
}

/// An opening ends at @p now_s: the point the pull is read about from here on is the station's estimate now, with its
/// stated sigmas.
/// @return The offsets of that point (east, north, up; m).
std::array<double, 3> stationOpenEnds(net::StationPositionCarry& pc, double now_s) {
    net::StationPositionOpening& o = *pc.opening;   // written
    o.joined_s = now_s;
    o.joined_enu = {0.0, 0.0, 0.0};
    o.joined_sigma_enu = {0.0, 0.0, 0.0};
    for (std::size_t a = 0; a < 3; ++a) {
        if (!pc.enu[a]) continue;
        o.joined_enu[a] = pc.enu[a]->value_abs;
        o.joined_sigma_enu[a] = std::sqrt(std::max(0.0, pc.enu[a]->var));
    }
    o.marks.clear();
    return o.joined_enu;
}

/// The phase arcs of a station the slip test restarted this epoch, and its arcs.
std::pair<int, int> stationOpenRestartedArcs(const NetworkEpoch& ep, int s) {
    int n = 0;
    for (const auto& k : ep.events.slip.relevel.free_ambs)
        if (k.first == s) ++n;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const int m = (s >= 0 && static_cast<std::size_t>(s) < asm_res.size())
                  ? static_cast<int>(asm_res[static_cast<std::size_t>(s)].pl_amb.size()) : 0;
    return {n, m};
}

/// An opening's record at the response's sigmas, the station's openings counted.
net::StationPositionOpening stationOpenRecord(const NetworkKnobs& k, const net::StationPositionCarry& pc, char route,
                                              double open_s, int group, double stat) {
    net::StationPositionOpening o;
    o.open_s = open_s;
    o.sigma_h_m = k.open_sigma_h_m;
    o.sigma_u_m = k.open_sigma_u_m;
    o.route = route;
    o.group = group;
    o.stat = stat;
    o.count = pc.opening ? pc.opening->count + 1 : 1;
    return o;
}

/// Route B's window: from loop epoch @p loop_ep, the event's, over the next epochs; an open window is extended.
void stationOpenStartWindow(const NetworkKnobs& k, StationOpenState& sos, long long loop_ep, double now_s) {
    if (!sos.screenOnDemand(loop_ep)) {
        sos.a_group.clear();
        sos.b_first_ep = loop_ep;
        sos.a_event_s = now_s;
    }
    sos.b_last_ep = loop_ep + std::max(1, k.open_b_epochs) - 1;
}

/// Writes one opening into the station's position record and its event.  @p restart: every arc of the station is
/// latched at its first epoch (route C's members, form restart).  @p member: a route C station that counts toward its
/// group.  @p event_s: the event's epoch (-1: route A); routes B and C other than a restart take the rule for arcs
/// born since it, and the station's holds decided since it are released here.
void stationOpenWrite(NetworkRun& run, const NetworkEpoch& ep, int s, char route, double open_s, int group,
                      double stat, double bar, bool restart, bool member, double event_s, bool position = false) {
    NetworkRunContext& ctx = run.ctx;
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    StationOpenCounters& c = ctx.carry.station_open.counters;
    net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos);
    if (pc == nullptr) return;   // no carried position: guarded, never reaches here
    net::StationPositionOpening o = stationOpenRecord(ctx.knobs, *pc, route, open_s, group, stat);
    o.restart = restart;
    o.since_event = route != 'A' && !restart;
    o.event_s = route != 'A' ? event_s : -1.0;
    pc->opening = o;
    if (route == 'A') ++c.opened_a;
    else if (route == 'B') ++c.opened_b;
    else if (restart) ++c.opened_c;
    else if (member) ++c.opened_c_since;
    else ++c.opened_c_kept;
    long long holds = 0;
    if (o.since_event) {
        ++c.since_openings;
        holds = networkRingFixReleaseStationSince(run, ep, s, o.event_s);
        c.since_holds += holds;
    }
    const auto [n_free, n_arcs] = stationOpenRestartedArcs(ep, s);
    run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open", "", stations[static_cast<std::size_t>(s)].name, stat, bar,
                         restart ? "open_restart" : "open",
                         fmt::format("route={};stat={:.2f};group={};sigma_h_m={:.3f};sigma_u_m={:.3f};"
                                     "from={};arcs_restarted={}/{};count={}",
                                     route, stat, group, o.sigma_h_m, o.sigma_u_m,
                                     route == 'A' ? "this_epoch" : "next_epoch", n_free, n_arcs, o.count)
                         + (position ? ";read=position" : "")
                         + (o.since_event ? fmt::format(";since_event=1;event_tow={:.1f};holds_released={}",
                                                        std::fmod(o.event_s, 604800.0), holds)
                                          : std::string()));
}

/// Writes the refusals of one decision (events and counts).
void stationOpenRefusals(NetworkRun& run, const NetworkEpoch& ep, const StationOpenDecision& d, char route,
                         const std::map<int, double>& stat) {
    StationOpenCounters& c = run.ctx.carry.station_open.counters;
    const std::vector<NetStation>& stations = run.setup.stations;
    for (const auto& [s, why] : d.refused) {
        if (why == StationOpenRefusal::Guard) ++c.refused_guard;
        else if (why == StationOpenRefusal::FrameFloor) ++c.refused_floor;
        else ++c.refused_open;
        const auto it = stat.find(s);
        run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_refused", "",
                             stations[static_cast<std::size_t>(s)].name,
                             it != stat.end() ? std::optional<double>(it->second) : std::nullopt, std::nullopt,
                             "refuse",
                             fmt::format("route={};cause={};group={}", route, stationOpenRefusalName(why),
                                         d.held_at_bar));
    }
}

}  // namespace

std::vector<StationOpenCandidate> stationOpenCandidates(const NetworkRunContext& ctx,
                                                        const std::vector<NetStation>& stations,
                                                        const std::map<int, double>& stat, double bar, double now_s,
                                                        int& frame_stations, const std::set<int>* counts) {
    std::vector<StationOpenCandidate> out;
    frame_stations = 0;
    bool any = false;
    for (const auto& [s, v] : stat)
        if (v >= bar && s >= 0 && static_cast<std::size_t>(s) < stations.size()) any = true;
    if (!any) return out;
    const double last_h = stationPositionLastHarvestS(ctx);
    std::vector<char> in_frame(stations.size(), 0);
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const net::StationPositionCarry* pc =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (stationPositionPull(ctx.knobs, pc, stations[i].name, now_s, last_h).in_frame_set) {
            in_frame[i] = 1;
            ++frame_stations;
        }
    }
    for (const auto& [s, v] : stat) {
        if (!(v >= bar) || s < 0 || static_cast<std::size_t>(s) >= stations.size()) continue;
        const std::size_t us = static_cast<std::size_t>(s);
        const net::StationPositionCarry* pc =
            net::get(ctx.entities.stations, StationId{s}, &net::StationState::pos);
        StationOpenCandidate c;
        c.station = s;
        c.stat = v;
        c.guarded = stationOpenGuarded(pc, now_s);
        c.open = stationPositionIsOpen(ctx.knobs, pc, stations[us].name, now_s);
        c.in_frame = in_frame[us] != 0;
        c.counts = counts == nullptr || counts->count(s) > 0;
        out.push_back(c);
    }
    return out;
}

bool stationOpenPastFloor(const Eigen::Vector3d& delta_enu) {
    return stationPastMovedFloors(std::hypot(delta_enu.x(), delta_enu.y()), std::abs(delta_enu.z())).horizontal;
}

std::map<int, double> stationOpenScreenStats(const std::vector<CongruenceHit>& cg_hits, const std::set<int>& skip,
                                             std::set<int>& past_floor) {
    std::map<int, double> out;
    past_floor.clear();
    for (const CongruenceHit& h : cg_hits) {
        if (h.station < 0 || !h.reported || h.null_geom || !std::isfinite(h.t) || skip.count(h.station)) continue;
        out[h.station] = h.t;
        if (stationOpenPastFloor(h.solve.delta)) past_floor.insert(h.station);
    }
    return out;
}

double stationOpenSweepScale(const std::vector<double>& t, double bar) {
    if (t.empty()) return 1.0;
    // The quantile of a sorted sample, linear between its members.
    const auto quantile = [](const std::vector<double>& sorted, double q) {
        const double at = q * static_cast<double>(sorted.size() - 1);
        const std::size_t i = static_cast<std::size_t>(at);
        const double hi = sorted[std::min(i + 1, sorted.size() - 1)];
        return sorted[i] + (at - static_cast<double>(i)) * (hi - sorted[i]);
    };
    const double fifth = chiSquareUpperQuantile(0.8, 3) / 3.0, median = chiSquareUpperQuantile(0.5, 3) / 3.0;
    std::vector<double> s = t;
    std::sort(s.begin(), s.end());
    double k = std::max(1.0, quantile(s, 0.2) / fifth);
    // The stations left out are the largest ones, so their number says which they are.
    std::vector<std::size_t> seen;
    for (int round = 0; round < 20; ++round) {
        const std::size_t kept = static_cast<std::size_t>(
            std::lower_bound(s.begin(), s.end(), bar, [k](double v, double b) { return v / k < b; }) - s.begin());
        if (std::find(seen.begin(), seen.end(), kept) != seen.end()) break;   // the same stations as in a round before
        seen.push_back(kept);
        if (kept >= 5)
            k = std::max(1.0, quantile(std::vector<double>(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(kept)), 0.5) / median);
    }
    return k;
}

const char* stationOpenRefusalName(StationOpenRefusal r) {
    switch (r) {
        case StationOpenRefusal::Guard:       return "guard";
        case StationOpenRefusal::FrameFloor:  return "frame_floor";
        case StationOpenRefusal::AlreadyOpen: return "already_open";
        case StationOpenRefusal::StationOut:  return "station_out";
    }
    return "?";
}

int stationOpenFrameBudget(int frame_stations, double frame_floor) {
    if (frame_stations <= 0) return 0;
    const int stay = static_cast<int>(std::ceil(frame_floor * static_cast<double>(frame_stations) - 1e-9));
    return std::max(0, frame_stations - stay);
}

StationOpenDecision stationOpenDecide(std::vector<StationOpenCandidate> cands, double bar, int group_min,
                                      int frame_stations, double frame_floor) {
    StationOpenDecision d;
    cands.erase(std::remove_if(cands.begin(), cands.end(),
                               [bar](const StationOpenCandidate& c) { return !(c.stat >= bar); }),
                cands.end());
    for (const StationOpenCandidate& c : cands) {
        if (c.open) continue;
        if (c.guarded) ++d.cold;   // seen, not counted: a cold station's prominence says nothing about a move
        else if (c.counts) ++d.held_at_bar;
        else ++d.rest;             // at the bar, its size no move: opened with a group, not counted in it
    }
    d.group = group_min <= 0 ? d.held_at_bar >= 1 : d.held_at_bar >= group_min;
    if (!d.group) return d;
    std::sort(cands.begin(), cands.end(), [](const StationOpenCandidate& a, const StationOpenCandidate& b) {
        if (a.counts != b.counts) return a.counts;   // the group's members first
        return a.stat != b.stat ? a.stat > b.stat : a.station < b.station;
    });
    int budget = stationOpenFrameBudget(frame_stations, frame_floor);
    for (const StationOpenCandidate& c : cands) {
        if (c.open) {
            d.refused.emplace_back(c.station, StationOpenRefusal::AlreadyOpen);
        } else if (c.guarded) {
            d.refused.emplace_back(c.station, StationOpenRefusal::Guard);
        } else if (c.in_frame && budget <= 0) {
            d.refused.emplace_back(c.station, StationOpenRefusal::FrameFloor);
        } else {
            if (c.in_frame) --budget;
            d.open.push_back(c.station);
        }
    }
    return d;
}

void stationOpenOriginStep(net::StationPositionCarry& pc, const StationPositionPull& pull) {
    if (!pc.opening || !pull.readable) return;
    const StationMovedFloors past =
        stationPastMovedFloors(std::hypot(pull.offset_enu[0], pull.offset_enu[1]), std::abs(pull.offset_enu[2]));
    if (pull.pull >= StationVerdictRule::kPullBar && (past.horizontal || past.vertical)) return;   // the verdict's to name
    constexpr std::array<double, 3> kFloor{StationUserRule::kFloorHM, StationUserRule::kFloorHM, StationUserRule::kFloorUM};
    net::StationPositionOpening& o = *pc.opening;   // written
    for (std::size_t a = 0; a < 3; ++a) {
        const double known = kFloor[a] / StationVerdictRule::kPullBar, sigma = pull.sigma_enu[a];
        if (!pc.enu[a] || !(sigma > 0.0) || sigma > known || o.joined_sigma_enu[a] <= known) continue;
        o.joined_enu[a] = pc.enu[a]->value_abs;
        o.joined_sigma_enu[a] = sigma;
    }
}

bool stationOpenRejoinStable(const std::vector<std::array<double, 3>>& marks, const std::array<double, 3>& now,
                             const std::array<double, 3>& sigma_now, int axes) {
    if (marks.size() < kRejoinMarks) return false;
    for (std::size_t m = marks.size() - kRejoinMarks; m < marks.size(); ++m)
        for (int a = 0; a < axes && a < 3; ++a) {
            const std::size_t ua = static_cast<std::size_t>(a);
            const double tol = std::max(sigma_now[ua], kRejoinFloorM);
            if (!(std::abs(marks[m][ua] - now[ua]) <= tol)) return false;
        }
    return true;
}

StationOpenDecision networkStationOpenRouteA(NetworkRun& run, const NetworkEpoch& ep,
                                             const std::map<int, double>& prominence,
                                             const std::function<StationPhaseMisfit(int)>& misfit_of) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_open) return {};
    // ---- From the run and the epoch ----
    const std::vector<NetStation>& stations = run.setup.stations;
    const double now_s = ep.clock.pl_now_s;
    StationOpenState& sos = ctx.carry.station_open;   // written
    StationOpenCounters& c = sos.counters;
    // ---- End of the bindings ----
    ++c.a_epochs;
    // The stations route D opened at this epoch are members of its group: they no longer stand at the bar.
    const bool d_here = sos.d_ep == static_cast<long long>(ctx.counters.n_loop_epochs);
    const int group_min = std::max(1, ctx.knobs.open_group_min - (d_here ? sos.d_opened : 0));
    int frame_n = 0;
    std::vector<StationOpenCandidate> cands =
        stationOpenCandidates(ctx, stations, prominence, ctx.knobs.open_prom_bar, now_s, frame_n);
    const auto decide = [&] {
        return stationOpenDecide(cands, ctx.knobs.open_prom_bar, group_min, frame_n, ctx.knobs.open_frame_floor);
    };
    StationOpenDecision d = decide();
    // The ratio alone makes a group: its stations are asked whether anything is wrong with them.
    if (ctx.knobs.station_misfit_test && d.group && misfit_of) {
        const double level = stationMisfitLevel(
            stationMoveLevel(ctx.knobs.open_move_false_per_day, ep.clock.dt, /*readings=*/1),
            static_cast<int>(prominence.size()), ctx.knobs.open_group_min);
        const int by_ratio = d.held_at_bar;
        std::string named;
        const auto fits = [&](const StationOpenCandidate& cand) {
            if (cand.open || cand.guarded) return false;   // not of the group: refused, with its cause, when one stands
            const StationPhaseMisfit m = misfit_of(cand.station);
            double needed = 0.0;
            const bool stands = stationMisfitStands(m, level, &needed);
            named += fmt::format("{}{}:{:.3g}/{:.3g}/{:.1f}{}", named.empty() ? "" : "+",
                                 stations[static_cast<std::size_t>(cand.station)].name, m.misfit, m.redundancy, needed,
                                 stands ? "*" : "");
            return !stands;
        };
        cands.erase(std::remove_if(cands.begin(), cands.end(), fits), cands.end());
        d = decide();
        ++c.a_tested;
        c.a_fit += by_ratio - d.held_at_bar;
        if (!d.group) ++c.a_fit_groups;
        run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_misfit", "", "", static_cast<double>(d.held_at_bar),
                             static_cast<double>(group_min), d.group ? "group" : "none",
                             fmt::format("route=A;by_ratio={};level={:.3g};misfit/redundancy/needed={}", by_ratio, level,
                                         named));
    }
    if (d_here && sos.d_by_field > 0)   // a group without the stations read as one field?
        d.starts_window = d.held_at_bar + sos.d_opened - sos.d_by_field >= ctx.knobs.open_group_min;
    c.a_cold += d.cold;
    if (d.held_at_bar == 1) ++c.a_epochs_1;
    if (d.held_at_bar == 2) ++c.a_epochs_2;
    if (d.group) {
        ++c.a_groups;
        c.a_group_max = std::max(c.a_group_max, d.held_at_bar);
    }
    return d;
}

void networkStationOpenRouteALanded(NetworkRun& run, const NetworkEpoch& ep, const StationOpenDecision& d,
                                    const std::map<int, double>& stat, const std::map<int, double>& needed, bool window) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_open) return;
    // ---- From the run and the epoch ----
    StationOpenState& sos = ctx.carry.station_open;   // written
    const double now_s = ep.clock.pl_now_s;
    const long long loop_ep = static_cast<long long>(ctx.counters.n_loop_epochs);
    // ---- End of the bindings ----
    for (const int s : d.open) {
        const auto it = stat.find(s);
        const auto bar = needed.find(s);
        stationOpenWrite(run, ep, s, 'A', now_s, d.held_at_bar, it != stat.end() ? it->second : 0.0,
                         bar != needed.end() ? bar->second : ctx.knobs.open_prom_bar, false, false, -1.0, !needed.empty());
    }
    stationOpenRefusals(run, ep, d, 'A', stat);
    if (d.open.empty() || !window || !d.starts_window) return;
    // Route B's window: this epoch and the next route_b_epochs - 1.  A's group: every station at the bar.  Route
    // A's epoch is the event's epoch of route B's openings in the window.
    stationOpenStartWindow(ctx.knobs, sos, loop_ep, now_s);
    for (const int s : d.open) sos.a_group.insert(s);
    for (const auto& r : d.refused) sos.a_group.insert(r.first);
}

StationOpenFloorAsk networkStationOpenFloorAsk(const NetworkRunContext& ctx, const std::vector<NetStation>& stations,
                                               const std::set<int>& set, double now_s) {
    std::map<int, double> asked;
    for (const int s : set) {
        const net::StationVerdictRecord* rec = net::get(ctx.entities.stations, StationId{s}, &net::StationState::verdict);
        if (rec == nullptr || rec->state != net::StationVerdictState::Out) asked[s] = 1.0;
    }
    int frame_n = 0;
    const std::vector<StationOpenCandidate> cands = stationOpenCandidates(ctx, stations, asked, 0.0, now_s, frame_n);
    StationOpenFloorAsk out;
    out.asked = static_cast<int>(std::count_if(cands.begin(), cands.end(), [](const StationOpenCandidate& c) { return c.in_frame && !c.guarded; }));
    out.may   = stationOpenFrameBudget(frame_n, ctx.knobs.open_frame_floor);
    return out;
}

StationOpenDecision networkStationOpenRouteD(NetworkRunContext& ctx, const std::vector<NetStation>& stations,
                                             NetworkRunTraces& traces, const GnssTime& time, double now_s,
                                             const std::map<int, double>& moved, const std::set<int>& by_field,
                                             const std::map<int, StationMovePlace>* places) {
    if (!ctx.knobs.open_move || moved.empty()) return {};
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    StationOpenState& sos = ctx.carry.station_open;        // written
    StationOpenCounters& c = sos.counters;
    const NetworkKnobs& k = ctx.knobs;
    const long long loop_ep = static_cast<long long>(ctx.counters.n_loop_epochs);

    // A station the verdict has out is the verdict's: its proof reads its arcs as they are.
    std::map<int, double> in;
    std::vector<int> out;
    for (const auto& [s, t] : moved) {
        const net::StationVerdictRecord* rec = net::get(sta_rows, StationId{s}, &net::StationState::verdict);
        if (rec != nullptr && rec->state == net::StationVerdictState::Out) out.push_back(s);
        else in[s] = t;
    }
    int frame_n = 0;
    std::vector<StationOpenCandidate> cands = stationOpenCandidates(ctx, stations, in, 0.0, now_s, frame_n);
    std::set<int> again;
    for (StationOpenCandidate& cand : cands)
        if (cand.open) {
            again.insert(cand.station);
            cand.open = false;   // another move: the new opening replaces the one that stands
        }
    if (places != nullptr)
        for (StationOpenCandidate& cand : cands)
            if (cand.in_frame && places->count(cand.station) > 0) {
                cand.in_frame = false;   // takes nothing from the budget of the others, which is counted without it
                --frame_n;
            }
    StationOpenDecision d = stationOpenDecide(cands, 0.0, /*group_min=*/1, frame_n, k.open_frame_floor);
    if (!d.group)   // every one of them in its first seconds
        for (const StationOpenCandidate& cand : cands) d.refused.emplace_back(cand.station, StationOpenRefusal::Guard);
    for (const int s : out) d.refused.emplace_back(s, StationOpenRefusal::StationOut);

    for (const int s : d.open) {
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos);
        const bool placed = places != nullptr && places->count(s) > 0;
        std::optional<std::array<double, 3>> open_known_m;   // read before the new opening replaces the one that stands
        if (placed && again.count(s) > 0) open_known_m = stationPlaceKnownTo(k, *pc, stations[static_cast<std::size_t>(s)].name, now_s);
        pc->opening = stationOpenRecord(k, *pc, 'D', now_s, d.held_at_bar, in.at(s));
        if (placed) stationPlaceTake(k, *pc, places->at(s), open_known_m);
        const net::StationPositionOpening& o = *pc->opening;
        ++c.opened_d;
        if (again.count(s)) ++c.opened_d_again;
        const NetStation& st = stations[static_cast<std::size_t>(s)];
        traces.emitEvent(time, "STATION_OPEN", "pos_open", "", st.name, o.stat, std::nullopt, "open",
                         fmt::format("route=D;stat={:.2f};group={};sigma_h_m={:.3f};sigma_u_m={:.3f};from=this_epoch;"
                                     "arcs_restarted=0/{};count={}",
                                     o.stat, o.group, o.sigma_h_m, o.sigma_u_m, st.params.amb.size(), o.count));
    }
    if (d.open.empty()) return d;
    sos.d_ep = loop_ep;
    sos.d_opened = static_cast<int>(d.open.size());
    sos.d_by_field = static_cast<int>(std::count_if(d.open.begin(), d.open.end(), [&](int s) { return by_field.count(s) > 0; }));
    // Route B's window asks for a group of stations that were not read as one field.
    const int own = d.held_at_bar - static_cast<int>(std::count_if(cands.begin(), cands.end(), [&](const StationOpenCandidate& cand) {
        return !cand.guarded && by_field.count(cand.station) > 0;
    }));
    d.starts_window = own >= k.open_group_min;
    if (!d.starts_window && d.held_at_bar >= k.open_group_min) {
        ++c.field_no_window;
        traces.emitEvent(time, "STATION_OPEN", "field_window", "", "", static_cast<double>(own), static_cast<double>(k.open_group_min),
                         "not_started", fmt::format("at_bar={};by_field={}", d.held_at_bar, d.held_at_bar - own));
    }
    if (d.starts_window) {
        ++c.d_groups;
        stationOpenStartWindow(k, sos, loop_ep, now_s);
        for (const int s : d.open) sos.a_group.insert(s);
        for (const auto& r : d.refused) sos.a_group.insert(r.first);
    }
    return d;
}

double stationOpenEventS(char route, double now_s, double a_event_s, double screen_under_s) {
    if (route == 'B') return a_event_s;
    if (route != 'C') return -1.0;
    const double after_under = screen_under_s >= 0.0 ? screen_under_s + kOpenAfterS : -1.0;
    return std::max(after_under, now_s - kStationOpenEventBackS);
}

bool stationOpenShields(const NetworkKnobs& k, const net::StationPositionCarry* pc, double now_s) {
    if (!k.station_open || pc == nullptr || !pc->opening) return false;
    const net::StationPositionOpening& o = *pc->opening;
    if (o.closed_by_plant) return false;   // the operator took the station over
    if (o.open_s < 0.0 || now_s < o.open_s - 1.0) return false;   // routes B and C write it just ahead of the epoch
    return now_s - o.open_s < kShieldS;   // an hour from the opening's start, whatever its state
}

bool stationOpenCloseByVerdict(NetworkRun& run, const GnssTime& time, int station, double now_s, bool planted) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_open) return false;
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    net::StationPositionCarry* pc = net::get(sta_rows, StationId{station}, &net::StationState::pos);
    if (pc == nullptr || !pc->opening) return false;
    net::StationPositionOpening& o = *pc->opening;
    if (planted) o.closed_by_plant = true;
    if (o.joined_s >= 0.0) return false;   // it had ended: nothing stands to close
    const std::array<double, 3> off = stationOpenEnds(*pc, now_s);
    o.restart = false;       // a latch not yet taken is dropped with the opening
    o.since_event = false;
    StationOpenCounters& c = ctx.carry.station_open.counters;
    if (planted) {
        ++c.closed_plant;
    } else {
        o.closed_by_verdict = true;
        ++c.closed_verdict;
    }
    const double minutes = (now_s - o.open_s) / 60.0;
    run.traces.emitEvent(time, "STATION_OPEN", "pos_open_closed", "",
                         run.setup.stations[static_cast<std::size_t>(station)].name, minutes, std::nullopt, "close",
                         fmt::format("cause={};route={};offset_enu_m={:.4f},{:.4f},{:.4f};minutes={:.1f}",
                                     planted ? "plant" : "verdict", o.route, off[0], off[1], off[2], minutes));
    return true;
}

void networkStationOpenAfterSolve(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_open) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<CongruenceHit>& cg_hits = ep.events.census.cg_hits;
    const std::vector<std::pair<int, double>>& post_prom = ep.solve.handoff.station_prominence;
    const double now_s = ep.clock.pl_now_s;
    StationOpenState& sos = ctx.carry.station_open;   // written
    // ---- End of the bindings ----
    StationOpenCounters& c = sos.counters;
    const long long loop_ep = static_cast<long long>(ctx.counters.n_loop_epochs);

    // Route A's reading against the post-fit pass's, when the epoch's solve is the one it read.
    if (sos.a_prom_ep == loop_ep && sos.a_prom_final) {
        ++c.prom_checks;
        const std::map<int, double> post(post_prom.begin(), post_prom.end());
        bool differ = post.size() != sos.a_prom.size();
        for (const auto& [s, v] : sos.a_prom) {
            const auto it = post.find(s);
            if (it == post.end()) {
                differ = true;
                continue;
            }
            const double dv = std::abs(it->second - v);
            if (dv > 0.0) differ = true;
            if (std::isfinite(dv)) c.prom_max_diff = std::max(c.prom_max_diff, dv);
        }
        if (differ) ++c.prom_mismatch;
    }
    sos.a_prom_final = false;

    // Route B (the screen on demand) or route C (a regular sweep).
    if (!cg_hits.empty()) {
        const bool b = sos.screenOnDemand(loop_ep);
        // Route B: the statistic alone, route A's group not read (A has established the event).  Route C: a group
        // counts its stations past the horizontal floor; the others at the bar are opened with it, not restarted.
        std::set<int> past;
        const std::map<int, double> stat =
            stationOpenScreenStats(cg_hits, b ? sos.a_group : std::set<int>{}, past);
        if (b) ++c.b_sweeps;
        else ++c.c_sweeps;
        int frame_n = 0;
        const std::vector<StationOpenCandidate> cands = stationOpenCandidates(
            ctx, stations, stat, ctx.knobs.open_screen_bar, now_s, frame_n, b ? nullptr : &past);
        StationOpenDecision d = stationOpenDecide(cands, ctx.knobs.open_screen_bar,
                                                  b ? 0 : ctx.knobs.open_group_min, frame_n,
                                                  ctx.knobs.open_frame_floor);
        // Route C's group against the sweep's own scale: it stands when enough of its members do at the bar times it.
        if (!b && d.group && ctx.knobs.open_c_scale) {
            std::vector<double> swept;
            for (const CongruenceHit& h : cg_hits)
                if (h.station >= 0 && !h.null_geom && std::isfinite(h.t)) swept.push_back(h.t);
            const double k = stationOpenSweepScale(swept, ctx.knobs.open_screen_bar);
            const int members = stationOpenDecide(cands, ctx.knobs.open_screen_bar * k, ctx.knobs.open_group_min, frame_n,
                                                  ctx.knobs.open_frame_floor).held_at_bar;
            const bool stands = members >= ctx.knobs.open_group_min;
            ++c.c_scaled;
            c.c_scale_max = std::max(c.c_scale_max, k);
            run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_scale", "", "", k,
                                 static_cast<double>(ctx.knobs.open_group_min), stands ? "group" : "none",
                                 fmt::format("route=C;swept={};at_bar={};at_bar_times_scale={}", swept.size(), d.held_at_bar,
                                             members));
            if (!stands) {
                ++c.c_scaled_out;
                d.group = false;
                d.open.clear();
                d.refused.clear();
            }
        }
        if (b) {
            c.b_named += d.held_at_bar;
        } else {
            c.c_cold += d.cold;
            c.c_under_floors += d.rest;
            if (d.held_at_bar == 1) ++c.c_sweeps_1;
            if (d.held_at_bar == 2) ++c.c_sweeps_2;
            if (d.group) {
                ++c.c_groups;
                c.c_group_max = std::max(c.c_group_max, d.held_at_bar);
            }
        }
        const char route = b ? 'B' : 'C';
        for (const int s : d.open) {
            const auto it = stat.find(s);
            const bool member = route == 'C' && past.count(s) > 0;
            const net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos);
            const double event_s =
                stationOpenEventS(route, now_s, sos.a_event_s, pc != nullptr ? pc->screen_under_s : -1.0);
            stationOpenWrite(run, ep, s, route, now_s + kOpenAfterS, d.held_at_bar,
                             it != stat.end() ? it->second : 0.0, ctx.knobs.open_screen_bar,
                             member && !ctx.knobs.open_c_since_event, member, event_s);
        }
        stationOpenRefusals(run, ep, d, route, stat);
        // The stations reported (over congruence_report_sigma) yet under the bar: route C dates a later event from now.
        for (const auto& [s, v] : stat) {
            if (v >= ctx.knobs.open_screen_bar) continue;
            if (net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos))
                pc->screen_under_s = now_s;
        }
    }

    // The rejoin's stability test, at each window end of a standing opening.
    const int axes = ctx.knobs.pos_sigma_u_m > 0.0 ? 3 : 2;
    const double last_harvest_s = stationPositionLastHarvestS(ctx);
    const bool settles_back = networkStationPlaceSettlesBack(ctx, stations, now_s);   // a given-back frame is not whole yet
    for (std::size_t i = 0; i < stations.size(); ++i) {
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (pc == nullptr || !pc->opening) continue;
        net::StationPositionOpening& o = *pc->opening;
        if (o.joined_s >= 0.0) {
            stationOpenOriginStep(*pc, stationPositionPull(ctx.knobs, pc, stations[i].name, now_s, last_harvest_s));
            continue;
        }
        if (o.open_s < 0.0 || now_s < o.open_s) continue;
        // Opened over a stop without having been read, and not seen since: its time begins when it is seen again.
        if (o.given && !o.given->placed
            && std::none_of(pc->enu.begin(), pc->enu.end(), [&](const std::optional<LocalCarry>& e) { return e && e->last_seen_s >= o.open_s - 1e-6; })) {
            o.open_s = now_s;
            continue;
        }
        const bool waits = settles_back && !stationPlaceWentBack(o);
        // The limit: an opening the stability test has not ended in 2 hours is closed whatever its state, as at a
        // rejoin, about the offsets carried now (the verdict's shield ended an hour after the opening's start).
        if (!waits && now_s >= o.open_s + kOpenLimitS - 1e-6) {
            const std::array<double, 3> off = stationOpenEnds(*pc, now_s);
            o.closed_by_limit = true;
            ++c.closed_limit;
            if (o.given && o.given->placed) ++c.place_closed_limit;
            else if (o.given && o.given->back) ++c.place_rest_rejoined;
            const double minutes = (now_s - o.open_s) / 60.0;
            run.traces.emitEvent(ep.se.time, "STATION_OPEN", "pos_open_closed", "", stations[i].name, minutes,
                                 kOpenLimitS / 60.0, "close",
                                 fmt::format("cause=limit;route={};offset_enu_m={:.4f},{:.4f},{:.4f};minutes={:.1f}",
                                             o.route, off[0], off[1], off[2], minutes));
            continue;
        }
        if (o.window_end_s < 0.0) o.window_end_s = o.open_s + kWindowS;
        if (!(now_s > o.window_end_s - 1e-6)) continue;
        // The estimate now: every estimated axis harvested at this epoch.
        std::array<double, 3> est{0.0, 0.0, 0.0}, sig{0.0, 0.0, 0.0};
        bool fresh = true;
        for (int a = 0; a < axes; ++a) {
            const std::size_t ua = static_cast<std::size_t>(a);
            if (!pc->enu[ua] || std::abs(pc->enu[ua]->last_seen_s - now_s) > 1e-6) {
                fresh = false;
                break;
            }
            est[ua] = pc->enu[ua]->value_abs;
            sig[ua] = std::sqrt(std::max(0.0, pc->enu[ua]->var));
        }
        if (!fresh) continue;   // the mark waits for the station's next harvest
        if (!waits && stationOpenRejoinStable(o.marks, est, sig, axes)) {
            stationOpenEnds(*pc, now_s);
            ++c.rejoined;
            if (o.given && o.given->placed) ++(o.given->back ? c.place_back_rejoined : c.place_rejoined);
            else if (o.given && o.given->back) ++c.place_rest_rejoined;
            const double minutes = (now_s - o.open_s) / 60.0;
            const double h = std::hypot(est[0], est[1]);
            run.traces.emitEvent(ep.se.time, "STATION_OPEN", "position_settled", "", stations[i].name, h, std::nullopt,
                                 "settle",
                                 fmt::format("route={};offset_enu_m={:.4f},{:.4f},{:.4f};sigma_enu_m={:.4f},{:.4f},"
                                             "{:.4f};minutes={:.1f}",
                                             o.route, est[0], est[1], est[2], sig[0], sig[1], sig[2], minutes));
            run.traces.emitEvent(ep.se.time, "STATION_OPEN", "frame_joined", "", stations[i].name, minutes,
                                 std::nullopt, "recouple",
                                 "in the frame set at the network's sigmas from the next epoch");
            continue;
        }
        o.marks.push_back(est);
        if (o.marks.size() > kRejoinMarks) o.marks.erase(o.marks.begin());
        o.window_end_s = now_s + kWindowS;
    }
}

int networkStationOpenRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_open) return 0;
    const StationOpenCounters& c = ctx.carry.station_open.counters;
    std::string open_now;
    double best = -1.0;
    std::string best_sta;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationPositionCarry* pc =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (pc == nullptr || !pc->opening) continue;
        const net::StationPositionOpening& o = *pc->opening;
        std::array<double, 3> off = o.joined_enu;
        if (o.joined_s < 0.0) {
            open_now += (open_now.empty() ? "" : " ") + v.setup.stations[i].name;
            for (std::size_t a = 0; a < 3; ++a) off[a] = pc->enu[a] ? pc->enu[a]->value_abs : 0.0;
        }
        const double h = std::hypot(off[0], off[1]);
        if (h > best) {
            best = h;
            best_sta = v.setup.stations[i].name;
        }
    }
    v.log->info("Network (earthquake response): ARMED (groups of {} or more; RAIM's prominence {:g}, the screen {:g}).  "
                "Route A read {} epoch(s): {} with one station at the bar, {} with two, {} group(s) (largest {}), {} "
                "station-epoch(s) at the bar in their first {:g} s seen and not counted; "
                "{} re-solve(s) landed, {} failed, {} group(s) left for the re-solve budget; {} row(s) edited, {} "
                "block(s) whitened again, {} failed.  Route B: {} on-demand sweep(s), {} station(s) beyond A's group "
                "at the bar.  Route C read {} sweep(s): {} with one station at the bar past the horizontal floor, {} "
                "with two, {} group(s) (largest {}), {} station(s) at the bar under the horizontal floor and {} in "
                "their first {:g} s seen and not counted; {} station(s) restarted ({} arc(s) latched, cause "
                "station_open); route C's form {}.",
                ctx.knobs.open_group_min, ctx.knobs.open_prom_bar, ctx.knobs.open_screen_bar, c.a_epochs,
                c.a_epochs_1, c.a_epochs_2, c.a_groups, c.a_group_max, c.a_cold, kGuardS, c.a_resolves, c.a_failed,
                c.a_budget_left,
                c.a_rows_edited, c.a_rewhiten, c.a_rewhiten_fail, c.b_sweeps, c.b_named, c.c_sweeps,
                c.c_sweeps_1, c.c_sweeps_2, c.c_groups, c.c_group_max, c.c_under_floors, c.c_cold, kGuardS,
                c.restarts, c.restart_arcs, ctx.knobs.open_c_since_event ? "since_event" : "restart");
    if (ctx.knobs.station_misfit_test)
        v.log->info("Network (earthquake response): route A asked at {} epoch(s) with a group by RAIM's ratio alone whether "
                    "its stations' phases misfit beyond their own stated noise: {} station-epoch(s) did not and were left "
                    "out, at {} epoch(s) no group was left.", c.a_tested, c.a_fit, c.a_fit_groups);
    v.log->info("Network (earthquake response): opened by route A {}, B {}, C {} (restarted), {} (members, form "
                "since_event) and {} (under the horizontal floor); refused: first {:g} s {}, frame "
                "floor {}, already open {}; {} rejoined, {} closed by the {:g}-hour limit (not settled), {} closed by "
                "a plant, {} closed by the verdict after the shield's {:g} s; open at the "
                "end: {}{}; largest learned offset {}.  "
                "Arcs born since the event: {} opening(s), {} arc(s) born again, {} hold(s) released.  "
                "Route A's prominence against the post-fit pass's: {} epoch(s) compared, {} differ (largest {:.3g}).  "
                "0 opened with epochs read is a network without a group at the bar; 0 epochs read is inert wiring.",
                c.opened_a, c.opened_b, c.opened_c, c.opened_c_since, c.opened_c_kept, kGuardS, c.refused_guard,
                c.refused_floor, c.refused_open,
                c.rejoined, c.closed_limit, kOpenLimitS / 3600.0, c.closed_plant, c.closed_verdict, kShieldS,
                open_now.empty() ? "none" : "", open_now,
                best >= 0.0 ? fmt::format("{:.4f} m horizontal at {}", best, best_sta) : std::string("none"),
                c.since_openings, c.since_arcs, c.since_holds,
                c.prom_checks, c.prom_mismatch, c.prom_max_diff);
    if (ctx.knobs.open_c_scale)
        v.log->info("Network (earthquake response, route C's scale): {} group(s) at the bar read against the sweep's own "
                    "scale (the largest {:.2f}), {} of them did not stand and opened nobody.",
                    c.c_scaled, c.c_scale_max, c.c_scaled_out);
    if (ctx.knobs.open_move) {
        const auto byCause = [](const std::map<std::string, long long>& m) {
            std::string out;
            for (const auto& [why, n] : m) out += fmt::format("{}{} {}", out.empty() ? "" : ", ", why, n);
            return out.empty() ? std::string("none") : out;
        };
        v.log->info("Network (earthquake response, route D): the stations' own moves read from the slip test at {} "
                    "epoch(s), {} station-epoch(s): {} read as a move ({} without the satellites' steps), {} "
                    "opened ({} again; {:.2g} false one(s) allowed for), not taken: {}; {} epoch(s) with a group.  At the "
                    "opened stations {} arc(s) over "
                    "their bar kept, {} slipped as well, {} reference reset(s) dropped, {} reference(s) slipped as well.  "
                    "Station-epochs with 3 or more arcs over their bar that no move explains: {}.  0 epochs read is inert "
                    "wiring; 0 opened with epochs read is a network at rest.",
                    c.d_epochs, c.d_station_epochs, c.d_read, c.d_read_steps_out, c.opened_d, c.opened_d_again, c.d_expected,
                    byCause(c.d_refused), c.d_groups, c.d_arcs_kept, c.d_arcs_slipped, c.d_refs_kept, c.d_refs_slipped,
                    byCause(c.d_unexplained));
        if (c.d_stop_chains > 0)
            v.log->info("Network (earthquake response, route D): over stops of the network {} chain(s) read; the reference of "
                        "{} changed and its own value was put back, {} had an offset without a prior.",
                        c.d_stop_chains, c.d_stop_refs_known, c.d_stop_chains_free);
        if (ctx.knobs.open_move_block)
            v.log->info("Network (earthquake response, neighbours read together): {} stop(s) of the network read; {} group(s) "
                        "beside the one at rest: {}.  {} station(s) handed to route D ({} of them it had read by itself), {} "
                        "opened, not taken: {}.  0 stops read with a stop in the run is inert wiring; 0 groups is a network at "
                        "rest.",
                        c.block_stops, c.block_groups, byCause(c.block_verdicts), c.block_named, c.block_named_too, c.block_opened,
                        byCause(c.block_refused));
        if (ctx.knobs.open_move_field)
            v.log->info("Network (earthquake response, a field read over a stop): stops of the network: {}; stations of those with a "
                        "field: {}.  {} station(s) handed to route D ({} of them it had read by itself), {} opened, not taken: {}; route B's "
                        "window not started by them at {} stop(s).  It stood back at {} stop(s), where it named more stations than the "
                        "frame's floor lets leave.  "
                        "none with a stop in the run is inert wiring; not_dense is a stop after which the stations with values are too far "
                        "apart, no_values one after which no station had any: neither is read.",
                        byCause(c.field_verdicts), byCause(c.field_stations), c.field_named, c.field_named_too, c.field_opened,
                        byCause(c.field_refused), c.field_no_window, c.field_stood_back);
        networkStationPlaceRunEnd(ctx, v.setup.stations, v.log);
    }
    return 0;
}

}  // namespace GnssProcessor
