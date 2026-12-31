/**
 * @file StationMovePlace.cpp
 * @brief Stations opened about the places that a field gives them, and the judge of that reading (network/slip/StationMovePlace.hpp).
 */
#include "network/slip/StationMovePlace.hpp"

#include "math/TimeUtils.hpp"
#include "network/carry/SharedHistory.hpp"          // sharedHistoryMarginalVar
#include "network/carry/StationPositionPrior.hpp"   // stationPositionOpeningVar
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"    // NetStation
#include "network/slip/StationMove.hpp"   // StationMovePlace
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace GnssProcessor {

namespace {

/// The upper of the two middle values, so that it is one station's own number.
double middle(std::vector<double> v) {
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    return v[h];
}

/// Whether the judge still waits for its answer about this station's place.
bool waits(const net::StationPositionCarry* pc) {
    return pc != nullptr && pc->opening && pc->opening->given && pc->opening->given->pending;
}

/// Whether a station still stands for the reading that gave it its place: carried across, not re-born since, not out by the verdict.
bool takesPart(const NetworkRunContext& ctx, int station, const net::StationPositionCarry& pc) {
    const net::StationVerdictRecord* rec = net::get(ctx.entities.stations, StationId{station}, &net::StationState::verdict);
    return pc.enu[0] && pc.enu[1] && !(pc.reborn_s >= pc.opening->open_s) && (rec == nullptr || rec->state != net::StationVerdictState::Out);
}

/// Whether a station was opened only because of the field: nobody could say anything about it over the stop, not the field and not its own
/// values (a station that route D read as moved by itself has a statistic over its bar), and its place was known until then (it was not
/// still open from before).
bool openedUnread(const net::StationPositionOpening& o) {
    return o.given && !o.given->placed && !(o.stat > 0.0) && o.given->sigma_across_m > 0.0;
}

/// Whether a station is out by somebody else's word since its opening: an operator's plant, the station verdict, a re-birth.
bool outByAnother(const NetworkRunContext& ctx, int station, const net::StationPositionCarry& pc) {
    const net::StationVerdictRecord* rec = net::get(ctx.entities.stations, StationId{station}, &net::StationState::verdict);
    return pc.opening->closed_by_plant || pc.opening->closed_by_verdict || pc.reborn_s >= pc.opening->open_s
           || (rec != nullptr && rec->state == net::StationVerdictState::Out);
}

/// The station stands at its old place again, at the prior's own sigmas, as a new opening: it settles and joins the frame by the response's
/// own test.  @return How far it was put back (east, north, up; m).
std::array<double, 3> openAtOldPlace(const NetworkKnobs& k, net::StationPositionCarry& pc, double now_s) {
    const net::StationPositionOpening was = *pc.opening;
    net::StationPositionOpening o;
    o.open_s    = now_s;
    o.sigma_h_m = k.pos_sigma_h_m;
    o.sigma_u_m = k.pos_sigma_u_m;
    o.route     = was.route;
    o.group     = was.group;
    o.stat      = was.stat;
    o.count     = was.count + 1;
    o.given     = was.given;
    o.given->back = true;
    // What the station learned since the return it learned at the place it was given: that begins anew at the old one
    // (passAStationOpenRestartStage, in this epoch's PASS A).
    o.restart   = true;
    pc.opening  = o;   // written
    std::array<double, 3> moved{0.0, 0.0, 0.0};
    for (std::size_t a = 0; a < 3; ++a) {
        if (!pc.enu[a]) continue;
        moved[a] = was.given->old_enu[a] - pc.enu[a]->value_abs;
        pc.enu[a]->value_abs = was.given->old_enu[a];
    }
    return moved;
}

/// The carried place is one known to @p across_m (one axis across; up in the prior's own ratio) again, and no better than before where it was
/// known less well.  Its ties to the station's other parameters go: they belong to the place it stood at until now.
void knownAgainTo(const NetworkKnobs& k, net::StationPositionCarry& pc, double across_m) {
    for (std::size_t a = 0; a < 3; ++a) {
        if (!pc.enu[a]) continue;
        LocalCarry& e = *pc.enu[a];
        const double old_m = a < 2 ? across_m : across_m * k.pos_sigma_u_m / k.pos_sigma_h_m;
        if (old_m > 0.0) e.var = std::min(e.var, old_m * old_m);
        e.coupling.clear();
        e.blk.reset();
        e.blk_idx = -1;
    }
}

/// A station that was read while still open from an earlier stop had a half-settled place: it is known to what it was then, on each axis where
/// that is looser than the prior's own sigma.  What it has settled to since belongs to the given place.  @return Whether it was such a station.
bool asLooseAsAtTheOpening(const NetworkKnobs& k, net::StationPositionCarry& pc) {
    bool any = false;
    for (std::size_t a = 0; a < 3; ++a) {
        const double then_m = pc.opening->given->old_sigma_enu[a];
        if (!pc.enu[a] || !(then_m > (a < 2 ? k.pos_sigma_h_m : k.pos_sigma_u_m))) continue;
        pc.enu[a]->var = then_m * then_m;   // written
        any = true;
    }
    return any;
}

void backEvent(NetworkRunTraces& traces, const GnssTime& time, const std::string& name, const net::StationPositionOpening& o,
               const std::array<double, 3>& moved, const char* action, const std::string& after) {
    traces.emitEvent(time, "STATION_OPEN", "field_place_back", "", name, std::hypot(moved[0], moved[1]), std::nullopt, action,
                     fmt::format("moved_enu_m={:.4f},{:.4f},{:.4f};sigma_h_m={:g};sigma_u_m={:g};count={}{}", moved[0], moved[1], moved[2],
                                 o.sigma_h_m, o.sigma_u_m, o.count, after));
}

/// The stations nobody could read go back with the given ones.  They were opened only because of the field, and the judge has just said that
/// nobody moved.  Opened at decimetres they know nothing of their place yet: the old one counts again at the sigma it had, and the carried
/// position's ties to the station's other parameters go, since they belong to the loose place.
void handBackTheUnread(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time, double now_s,
                       double return_s) {
    net::StationTable& sta_rows = ctx.entities.stations;        // written: stations
    StationOpenCounters& c = ctx.carry.station_open.counters;   // written
    const NetworkKnobs& k = ctx.knobs;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int s = static_cast<int>(i);
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos);
        if (pc == nullptr || !pc->opening || !openedUnread(*pc->opening) || pc->opening->given->back || outByAnother(ctx, s, *pc)) continue;
        if (pc->opening->joined_s >= 0.0 && pc->opening->joined_s < return_s) continue;   // of a stop before this one
        double sigma_m = 0.0;
        for (std::size_t a = 0; a < 2; ++a)
            if (pc->enu[a]) sigma_m = std::max(sigma_m, std::sqrt(std::max(0.0, pc->enu[a]->var)));
        const double open_min = (now_s - pc->opening->open_s) / 60.0;
        const std::array<double, 3> moved = openAtOldPlace(k, *pc, now_s);
        net::StationPositionGiven& g = *pc->opening->given;
        g.placed = true;   // it has a place from here on: the old one
        knownAgainTo(k, *pc, g.sigma_across_m);
        ++c.place_back;
        ++c.place_back_unread;
        backEvent(traces, time, stations[i].name, *pc->opening, moved, "back_unread",
                  fmt::format(";old_sigma_m={:.4f};sigma_before_m={:.4f};open_min={:.1f}", g.sigma_across_m, sigma_m, open_min));
    }
}

/// The last part of a give-back: the stations opened over the stop for another reason, without a place in the question, leave the frame with
/// those that went back, or go on waiting outside it.  Their offsets and variances stay: nobody knows their place better than their own data.
/// @param asked_of The stations that the judge asked about; @param return_s the return whose openings are handed back.
void handBackTheRest(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time, double now_s,
                     double return_s, const std::vector<int>& asked_of) {
    net::StationTable& sta_rows = ctx.entities.stations;        // written: stations
    StationOpenCounters& c = ctx.carry.station_open.counters;   // written
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int s = static_cast<int>(i);
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{s}, &net::StationState::pos);
        if (pc == nullptr || !pc->opening || std::find(asked_of.begin(), asked_of.end(), s) != asked_of.end()) continue;
        net::StationPositionOpening& o = *pc->opening;
        if (outByAnother(ctx, s, *pc) || stationPlaceWentBack(o)) continue;
        const bool joined = o.joined_s >= 0.0;
        if (joined && o.joined_s < return_s) continue;   // an opening that ended before the stop
        const double in_frame_min = joined ? (now_s - o.joined_s) / 60.0 : 0.0;
        if (joined) {   // the opening goes on: no variance is added, and the test for the frame begins anew
            o.joined_s = -1.0;
            o.joined_enu = {0.0, 0.0, 0.0};
            o.joined_sigma_enu = {0.0, 0.0, 0.0};
            o.closed_by_limit = false;
            o.window_end_s = -1.0;
            o.marks.clear();
        }
        if (!o.given) {
            o.given.emplace();
            o.given->pending = false;
            o.given->placed  = false;
            for (std::size_t a = 0; a < 3; ++a) o.given->old_enu[a] = pc->enu[a] ? pc->enu[a]->value_abs : 0.0;
        }
        if (!o.given->placed) o.given->back = true;
        ++(joined ? c.place_rest_left : c.place_rest_waits);
        const double sigma_m = pc->enu[0] && pc->enu[1] ? std::sqrt(std::max(0.0, pc->enu[0]->var) + std::max(0.0, pc->enu[1]->var)) : 0.0;
        traces.emitEvent(time, "STATION_OPEN", "field_place_rest", "", stations[i].name, sigma_m, std::nullopt, joined ? "leaves" : "waits",
                         fmt::format("route={};in_frame_min={:.1f};open_min={:.1f}", o.route, in_frame_min, (now_s - o.open_s) / 60.0));
    }
}

}  // namespace

bool networkStationPlaceSettlesBack(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, double now_s) {
    if (!ctx.knobs.open_field_place) return false;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const net::StationPositionCarry* pc = net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (pc != nullptr && pc->opening && stationPlaceWentBack(*pc->opening) && pc->opening->standsAt(now_s) && !(pc->reborn_s >= pc->opening->open_s))
            return true;
    }
    return false;
}

bool stationPlaceWentBack(const net::StationPositionOpening& o) { return o.given && o.given->placed && o.given->back; }

FieldPlaceCount fieldPlaceCount(const FieldReading& r, double sigmas, double share, int all) {
    FieldPlaceCount c;
    c.all   = all;
    c.read  = static_cast<int>(r.read.size());
    c.moved = static_cast<int>(std::count_if(r.read.begin(), r.read.end(), [&](const FieldStationRead& s) {
        return s.sigma_across_m > 0.0 && s.move.head<2>().norm() > sigmas * s.sigma_across_m;
    }));
    const auto share_of = [&](int n) { return static_cast<int>(std::ceil(share * static_cast<double>(n) - 1e-9)); };
    c.needed         = share_of(c.all);
    c.needed_of_read = share_of(c.read);
    const bool moved = r.verdict == FieldVerdict::Moved && c.moved > 0;
    c.acts           = moved && c.moved >= c.needed;
    c.unconfirmed    = moved && !c.acts && c.moved >= c.needed_of_read;
    return c;
}

int fieldPlaceLeastMoved(const FieldReading& r, double sigmas, const std::function<bool(int)>& may) {
    int    least = -1;
    double best  = sigmas;
    for (const FieldStationRead& s : r.read) {
        if (!fieldPlaceOf(s).known || !may(s.station)) continue;
        const double size = s.move.head<2>().norm() / s.sigma_across_m;
        if (size > best || (size == best && least >= 0)) continue;
        best  = size;
        least = s.station;
    }
    return least;
}

StationMovePlace fieldPlaceOf(const FieldStationRead& s) {
    StationMovePlace p;
    p.known = s.verdict != FieldStationVerdict::MovedBeside && s.verdict != FieldStationVerdict::Alone && s.sigma_across_m > 0.0 && s.move.allFinite();
    if (!p.known) return p;
    p.move           = s.move;
    p.sigma_across_m = s.sigma_across_m;
    return p;
}

PlaceShape placeShape(const std::vector<Eigen::Vector2d>& off) {
    PlaceShape out;
    if (off.empty()) return out;
    for (Eigen::Index a = 0; a < 2; ++a) {
        std::vector<double> v;
        for (const Eigen::Vector2d& d : off) v.push_back(d(a));
        out.common(a) = middle(std::move(v));
    }
    double sum = 0.0;
    for (const Eigen::Vector2d& d : off) {
        const double r = std::min(kPlaceShapeCapM, (d - out.common).norm());
        sum += r * r;
    }
    out.rms_m = std::sqrt(sum / static_cast<double>(off.size()));
    return out;
}

PlaceJudgement placeJudge(const std::vector<Eigen::Vector2d>& from_old, const std::vector<Eigen::Vector2d>& from_given,
                          const std::vector<double>& sigma_m, double margin) {
    PlaceJudgement j;
    j.old_places   = placeShape(from_old);
    j.given_places = placeShape(from_given);
    double sum = 0.0;
    for (const double s : sigma_m) sum += 2.0 * s * s;
    if (sigma_m.size() < static_cast<std::size_t>(kFieldStations) || !(sum > 0.0)) return j;
    j.noise_m = std::sqrt(sum / static_cast<double>(sigma_m.size()));
    j.lead    = (j.given_places.rms_m * j.given_places.rms_m - j.old_places.rms_m * j.old_places.rms_m) / (j.noise_m * j.noise_m);
    if (j.lead >= margin) j.verdict = PlaceVerdict::Old;
    else if (j.lead <= -margin) j.verdict = PlaceVerdict::Given;
    return j;
}

void stationPlaceTake(const NetworkKnobs& k, net::StationPositionCarry& pc, const StationMovePlace& place,
                      const std::optional<std::array<double, 3>>& open_known_m) {
    if (!pc.opening || (place.read && !place.known)) return;
    net::StationPositionOpening& o = *pc.opening;   // written
    if (!place.read) {
        o.given.emplace();
        o.given->pending = false;
        o.given->placed  = false;
        for (std::size_t a = 0; a < 3; ++a) o.given->old_enu[a] = pc.enu[a] ? pc.enu[a]->value_abs : 0.0;
        if (open_known_m) return;             // its place was not known: the carried variance does not say so while it is away
        for (std::size_t a = 0; a < 2; ++a)   // how well it was known: a give-back puts it back at that
            if (pc.enu[a]) o.given->sigma_across_m = std::max(o.given->sigma_across_m, std::sqrt(std::max(0.0, pc.enu[a]->var)));
        return;
    }
    o.sigma_h_m = place.sigma_across_m;
    o.sigma_u_m = k.open_sigma_u_m > 0.0 ? kPlaceSigmaUpM : 0.0;
    net::StationPositionGiven g;
    g.sigma_across_m = place.sigma_across_m;
    if (open_known_m) g.old_sigma_enu = *open_known_m;
    for (std::size_t a = 0; a < 3; ++a) {
        g.move_enu[a] = place.move(static_cast<Eigen::Index>(a));
        if (!pc.enu[a]) continue;
        g.old_enu[a] = pc.enu[a]->value_abs;
        pc.enu[a]->value_abs += g.move_enu[a];
    }
    o.given = g;
}

std::array<double, 3> stationPlaceKnownTo(const NetworkKnobs& k, const net::StationPositionCarry& pc, const std::string& station, double now_s) {
    std::array<double, 3> out{0.0, 0.0, 0.0};
    for (std::size_t a = 0; a < 3; ++a)
        if (const auto& e = pc.enu[a])
            out[a] = std::sqrt(std::max(0.0, sharedHistoryMarginalVar(*e))
                               + stationPositionOpeningVar(k, &pc, station, static_cast<int>(a), e->last_seen_s, now_s));
    return out;
}

void networkStationPlaceOvertake(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time) {
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    int n = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (!waits(pc)) continue;
        pc->opening->given->pending = false;
        ++n;
    }
    if (n == 0) return;
    ++ctx.carry.station_open.counters.place_overtaken;
    traces.emitEvent(time, "STATION_OPEN", "field_judge", "", "", std::nullopt, std::nullopt, "overtaken", fmt::format("stations={}", n));
}

void networkStationPlaceJudge(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time,
                              double now_s) {
    if (!ctx.knobs.open_field_place) return;
    net::StationTable& sta_rows = ctx.entities.stations;                  // written: stations
    StationOpenCounters& c = ctx.carry.station_open.counters;             // written
    const std::vector<double>& times = ctx.knobs.open_place_judge_s;
    // ---- End of the bindings ----
    std::vector<int> asked_of;
    double return_s = -1.0, stopped_s = 0.0;
    int    asked    = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (!waits(pc)) continue;
        net::StationPositionGiven& g = *pc->opening->given;
        const double step_s = now_s - (g.last_s >= 0.0 ? g.last_s : pc->opening->open_s);
        if (step_s > kPlaceStopS) g.stopped_s += step_s;
        g.last_s = now_s;
        asked_of.push_back(static_cast<int>(i));
        return_s  = std::max(return_s, pc->opening->open_s);
        stopped_s = std::max(stopped_s, g.stopped_s);
        asked     = std::max(asked, g.asked);
    }
    const int due = static_cast<int>(std::count_if(times.begin(), times.end(), [&](double t) { return now_s - stopped_s >= return_s + t - 1e-6; }));
    if (asked_of.empty() || due <= asked) return;

    std::vector<int>             of;
    std::vector<Eigen::Vector2d> from_old, from_given;
    std::vector<double>          sigma;
    for (const int s : asked_of) {
        const net::StationPositionCarry& pc = *net::get(sta_rows, StationId{s}, &net::StationState::pos);
        if (!takesPart(ctx, s, pc)) continue;
        const net::StationPositionGiven& g = *pc.opening->given;
        of.push_back(s);
        from_old.emplace_back(pc.enu[0]->value_abs - g.old_enu[0], pc.enu[1]->value_abs - g.old_enu[1]);
        from_given.emplace_back(from_old.back() - Eigen::Vector2d(g.move_enu[0], g.move_enu[1]));
        sigma.push_back(g.sigma_across_m);
    }
    const PlaceJudgement j     = placeJudge(from_old, from_given, sigma, ctx.knobs.open_place_judge_margin);
    const bool           last  = due >= static_cast<int>(times.size());
    const bool           again = j.verdict != PlaceVerdict::Old && !last;   // an early lead for the given places closes nothing
    const char*          say   = j.verdict == PlaceVerdict::Old ? "give_back" : again ? "ask_again" : j.verdict == PlaceVerdict::Given ? "keep" : "undecided";
    ++c.place_judged[say];
    traces.emitEvent(time, "STATION_OPEN", "field_judge", "", "", j.old_places.rms_m, j.given_places.rms_m, say,
                     fmt::format("stations={};left_out={};minutes={:.1f};stopped_min={:.1f};asked={}/{};noise_m={:.4f};lead={:.3f};margin={:g};from_old_e_m={:.4f};"
                                 "from_old_n_m={:.4f};from_given_e_m={:.4f};from_given_n_m={:.4f}",
                                 of.size(), asked_of.size() - of.size(), (now_s - stopped_s - return_s) / 60.0, stopped_s / 60.0, due, times.size(), j.noise_m, j.lead,
                                 ctx.knobs.open_place_judge_margin, j.old_places.common.x(), j.old_places.common.y(), j.given_places.common.x(),
                                 j.given_places.common.y()));
    for (const int s : asked_of) {
        net::StationPositionGiven& g = *net::get(sta_rows, StationId{s}, &net::StationState::pos)->opening->given;
        g.asked   = due;
        g.pending = again;
    }
    if (j.verdict != PlaceVerdict::Old) return;

    // Back to the old places at the prior's own sigmas, as a new opening: the station settles and joins the frame by the response's own test.
    for (const int s : of) {
        net::StationPositionCarry& pc = *net::get(sta_rows, StationId{s}, &net::StationState::pos);
        const std::array<double, 3> moved = openAtOldPlace(ctx.knobs, pc, now_s);
        knownAgainTo(ctx.knobs, pc, ctx.knobs.pos_sigma_h_m);
        const bool half = asLooseAsAtTheOpening(ctx.knobs, pc);
        ++c.place_back;
        if (half) ++c.place_back_half;
        const std::array<double, 3>& then_m = pc.opening->given->old_sigma_enu;
        backEvent(traces, time, stations[static_cast<std::size_t>(s)].name, *pc.opening, moved, "back",
                  half ? fmt::format(";old_sigma_enu_m={:.4f},{:.4f},{:.4f}", then_m[0], then_m[1], then_m[2]) : std::string());
    }
    handBackTheUnread(ctx, stations, traces, time, now_s, return_s);
    handBackTheRest(ctx, stations, traces, time, now_s, return_s, asked_of);
}

void networkStationPlaceRunEnd(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, const std::shared_ptr<spdlog::logger>& log) {
    if (!ctx.knobs.open_field_place) return;
    const StationOpenCounters& c = ctx.carry.station_open.counters;
    int waiting = 0;
    for (std::size_t i = 0; i < stations.size(); ++i)
        waiting += waits(net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos)) ? 1 : 0;
    std::string judged;
    for (const auto& [say, n] : c.place_judged) judged += fmt::format("{}{} {}", judged.empty() ? "" : ", ", say, n);
    log->info("Network (earthquake response, stations opened about their new places): {} stop(s) with a field, it acted at {}, a wide reading was not confirmed at {}; {} station(s) opened about "
              "a given place, {} at the response's opened sigmas, {} the same because they could not be read, {} not taken; one stayed held at {} stop(s).  The judge: {}; {} reading(s) overtaken by a new one, {} station(s) "
              "still waiting for it; {} station(s) went back to their old places.  Into the frame again: {} from a given place, {} after going back; "
              "{} closed by the limit.  0 stops with a field and a stop in the run is a network at rest or not dense.",
              c.place_stops, c.place_acted, c.place_unconfirmed, c.place_opened, c.place_opened_loose, c.place_unread, c.place_refused, c.place_held, judged.empty() ? "not asked" : judged, c.place_overtaken,
              waiting, c.place_back, c.place_rejoined, c.place_back_rejoined, c.place_closed_limit);
    if (c.place_back > 0)
        log->info("Network (earthquake response, the frame at a give-back): {} station(s) went back, {} of them opened unread, {} read while still open from an earlier stop; {} station(s) opened for "
                  "another reason left the frame with them, {} more waited outside it; {} of these hold it again.",
                  c.place_back, c.place_back_unread, c.place_back_half, c.place_rest_left, c.place_rest_waits, c.place_rest_rejoined);
}

}  // namespace GnssProcessor
