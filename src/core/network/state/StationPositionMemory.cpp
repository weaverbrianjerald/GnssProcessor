/**
 * @file StationPositionMemory.cpp
 * @brief The stations' learned positions in the saved state (network/state/StationPositionMemory.hpp).
 */

#include "network/state/StationPositionMemory.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/carry/SharedHistory.hpp"            // sharedHistoryMarginalVar
#include "network/carry/StationPositionPrior.hpp"     // stationPositionEnuOf
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"                // NetStation, LocalCarry, makeRestoredLocalCarry
#include "network/state/CouplingSnapshotTerm.hpp"
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

constexpr const char* kHeader = "PSMEM,v1";

/// One station's lines, read.
struct SavedPosition {
    Eigen::Vector3d            held{Eigen::Vector3d::Zero()};   ///< The coordinate the offsets are stated about (ECEF, m).
    net::StationPositionCarry  pos;
    /// Per axis the regression as numbers of the section's parameters and coefficients.
    std::array<std::vector<std::pair<int, double>>, 3> terms;
    bool                       has_station_line{false};
};

void putThree(std::ostream& os, const std::array<double, 3>& v) {
    for (const double x : v) os << fmt::format(",{}", x);
}

std::array<double, 3> readThree(FieldReader& r) {
    std::array<double, 3> v{};
    for (double& x : v) x = r.number();
    return v;
}

void putOpening(std::ostream& os, const std::string& station, const net::StationPositionOpening& o) {
    os << fmt::format("PO,{},{},{},{},{}", station, o.open_s, o.sigma_h_m, o.sigma_u_m, o.joined_s);
    putThree(os, o.joined_enu);
    putThree(os, o.joined_sigma_enu);
    os << fmt::format(",{},{},{},{},{},{},{},{},{},{},{},{}", o.restart ? 1 : 0, o.closed_by_limit ? 1 : 0, o.closed_by_plant ? 1 : 0,
                      o.closed_by_verdict ? 1 : 0, o.event_s, o.since_event ? 1 : 0, o.route, o.group, o.stat, o.count, o.window_end_s,
                      o.marks.size());
    for (const std::array<double, 3>& m : o.marks) putThree(os, m);
    os << '\n';
    if (!o.given) return;
    os << "PP," << station;
    putThree(os, o.given->old_enu);
    putThree(os, o.given->move_enu);
    os << fmt::format(",{},{},{},{},{},{},{}", o.given->sigma_across_m, o.given->asked, o.given->last_s, o.given->stopped_s, o.given->pending ? 1 : 0, o.given->back ? 1 : 0,
                      o.given->placed ? 1 : 0);
    // Only of a station that was still open from an earlier stop: every other line keeps its form.
    if (o.given->old_sigma_enu != std::array<double, 3>{}) putThree(os, o.given->old_sigma_enu);
    os << '\n';
}

bool readGiven(FieldReader& r, net::StationPositionGiven& g) {
    g.old_enu        = readThree(r);
    g.move_enu       = readThree(r);
    g.sigma_across_m = r.number();
    g.asked          = static_cast<int>(r.whole());
    g.last_s         = r.number();
    g.stopped_s      = r.number();
    g.pending        = r.flag();
    g.back           = r.flag();
    g.placed         = r.flag();
    if (r.ok && !r.atEnd()) g.old_sigma_enu = readThree(r);
    return r.atEnd() && (g.sigma_across_m > 0.0 || !g.placed);
}

bool readOpening(FieldReader& r, net::StationPositionOpening& o) {
    o.open_s            = r.number();
    o.sigma_h_m         = r.number();
    o.sigma_u_m         = r.number();
    o.joined_s          = r.number();
    o.joined_enu        = readThree(r);
    o.joined_sigma_enu  = readThree(r);
    o.restart           = r.flag();
    o.closed_by_limit   = r.flag();
    o.closed_by_plant   = r.flag();
    o.closed_by_verdict = r.flag();
    o.event_s           = r.number();
    o.since_event       = r.flag();
    const std::string route = r.text();
    if (route.size() != 1) return false;
    o.route             = route[0];
    o.group             = static_cast<int>(r.whole());
    o.stat              = r.number();
    o.count             = static_cast<int>(r.whole());
    o.window_end_s      = r.number();
    o.marks.resize(r.length(3));
    for (std::array<double, 3>& m : o.marks) m = readThree(r);
    return r.atEnd();
}

/// Take one line of a station; false when it is malformed.
bool readStationLine(const std::vector<std::string>& f, std::size_t n_params, SavedPosition& s) {
    FieldReader r(f, 2);
    if (f[0] == "PS") {
        for (int k = 0; k < 3; ++k) s.held(k) = r.number();
        s.pos.reborn_s       = r.number();
        s.pos.reborns        = static_cast<int>(r.whole());
        s.pos.first_s        = r.number();
        s.pos.screen_under_s = r.number();
        s.pos.reborn_sigma   = readThree(r);
        s.has_station_line   = r.atEnd();
        return s.has_station_line;
    }
    if (f[0] == "PO") return readOpening(r, s.pos.opening.emplace());
    if (f[0] == "PP") return s.pos.opening && readGiven(r, s.pos.opening->given.emplace());
    const long long axis = r.whole();   // PA
    const double value = r.number(), var = r.number(), seen_s = r.number(), var_first = r.number();
    if (!r.ok || axis < 0 || axis > 2 || !(var > 0.0)) return false;
    std::vector<std::pair<int, double>>& terms = s.terms[static_cast<std::size_t>(axis)];
    terms.resize(r.length(2));
    for (auto& [id, coeff] : terms) {
        const long long k = r.whole();
        coeff = r.number();
        if (k < 0 || static_cast<std::size_t>(k) >= n_params) return false;
        id = static_cast<int>(k);
    }
    s.pos.enu[static_cast<std::size_t>(axis)] = makeRestoredLocalCarry(value, var, seen_s, var_first);
    return r.atEnd();
}

bool readParameter(const std::vector<std::string>& f, NetworkStateSnapshot::CouplingCol& q) {
    FieldReader r(f, 1);
    q.kind     = static_cast<int>(r.whole());
    q.sat      = r.text();
    q.signal   = r.text();
    q.sh_n     = static_cast<int>(r.whole());
    q.sh_m     = static_cast<int>(r.whole());
    q.sh_trig  = static_cast<int>(r.whole());
    q.sh_layer = static_cast<int>(r.whole());
    q.s_prev   = r.number();
    q.p_prev   = r.number();
    return r.atEnd() && q.p_prev >= 0.0;
}

/// Whether this run moves the station's held coordinate by itself, a planted step: it then does so again, and the offsets are stated about
/// the coordinate after it.
bool heldCoordinateIsPlanted(const GnssConfig& config, const std::string& station) {
    const auto& inject = config.getNetworkConfig().inject;
    return inject.enable && std::any_of(inject.events.begin(), inject.events.end(), [&](const auto& e) {
        return e.kind == "station_step" && e.station == station;
    });
}

/// The offsets stated about a coordinate that lies @p d_enu further on.
void shiftOffsets(net::StationPositionCarry& pos, const Eigen::Vector3d& d_enu) {
    const auto shift = [&](std::array<double, 3>& v) { for (std::size_t a = 0; a < 3; ++a) v[a] += d_enu(static_cast<Eigen::Index>(a)); };
    for (std::size_t a = 0; a < 3; ++a)
        if (pos.enu[a]) pos.enu[a]->value_abs += d_enu(static_cast<Eigen::Index>(a));
    if (!pos.opening) return;
    if (pos.opening->joined_s >= 0.0) shift(pos.opening->joined_enu);
    if (pos.opening->given) shift(pos.opening->given->old_enu);
    for (std::array<double, 3>& m : pos.opening->marks) shift(m);
}

}  // namespace

std::string networkStationPositionMemoryWrite(const NetworkRun& run, long long& n_stations) {
    n_stations = 0;
    if (!run.ctx.knobs.pos_prior_on) return {};
    const std::vector<NetStation>& stations = run.setup.stations;
    CouplingSnapshotDict                           dict;
    std::vector<NetworkStateSnapshot::CouplingCol> params;
    std::vector<std::pair<int, double>>            terms;
    std::ostringstream                             lines;
    net::forEach(run.ctx.entities.stations, &net::StationState::pos, [&](const StationId& id, const net::StationPositionCarry& pos) {
        if (id.index < 0 || static_cast<std::size_t>(id.index) >= stations.size()) return;
        const NetStation& st = stations[static_cast<std::size_t>(id.index)];
        lines << fmt::format("PS,{},{},{},{},{},{},{},{}", st.name, st.ecef.x(), st.ecef.y(), st.ecef.z(), pos.reborn_s, pos.reborns, pos.first_s,
                             pos.screen_under_s);
        putThree(lines, pos.reborn_sigma);
        lines << '\n';
        for (std::size_t a = 0; a < 3; ++a) {
            if (!pos.enu[a]) continue;
            const LocalCarry& lc = *pos.enu[a];
            if (!couplingSnapshotPack(lc.coupling, dict, params, terms)) terms.clear();
            lines << fmt::format("PA,{},{},{},{},{},{},{}", st.name, a, lc.value_abs, sharedHistoryMarginalVar(lc), lc.last_seen_s, lc.var_first,
                                 terms.size());
            for (const auto& [k, coeff] : terms) lines << fmt::format(",{},{}", k, coeff);
            lines << '\n';
        }
        if (pos.opening) putOpening(lines, st.name, *pos.opening);
        ++n_stations;
    });
    std::ostringstream os;
    os << kHeader << '\n';
    for (const NetworkStateSnapshot::CouplingCol& q : params)
        os << fmt::format("PQ,{},{},{},{},{},{},{},{},{}\n", q.kind, q.sat, q.signal, q.sh_n, q.sh_m, q.sh_trig, q.sh_layer, q.s_prev, q.p_prev);
    os << lines.str() << "PSEND\n";
    return os.str();
}

void networkStationPositionMemoryRestore(NetworkRun& run) {
    const GnssConfig&              config   = run.config;
    const std::vector<NetStation>& stations = run.setup.stations;
    net::NetworkEntities&          entities = run.ctx.entities;                         // written: stations
    std::string&                   staged   = run.ctx.carry.resume.station_positions;   // written: consumed here
    auto&                          counters = run.ctx.counters;                         // written
    const std::shared_ptr<spdlog::logger>& log = run.log;
    // ---- End of the bindings ----
    const std::string section = std::exchange(staged, std::string{});
    if (section.empty() || !run.ctx.knobs.pos_prior_on) return;
    std::istringstream is(section);
    std::string        line;
    if (!std::getline(is, line) || line != kHeader) {
        ++counters.station_positions_refused;
        log->warn("Network (station positions restore): the section's header '{}' is not this build's: every station begins at the coordinate it is "
                  "held at.", line);
        return;
    }
    std::vector<NetworkStateSnapshot::CouplingCol> params;
    std::map<std::string, SavedPosition>           saved;
    std::set<std::string>                          damaged;
    bool                                           params_ok = true;
    while (std::getline(is, line) && line != "PSEND") {
        const std::vector<std::string> f = splitFields(line);
        if (f[0] == "PQ") {
            params_ok = readParameter(f, params.emplace_back()) && params_ok;
            continue;
        }
        const std::string station = f.size() > 1 ? f[1] : std::string{};
        const bool known = f[0] == "PS" || f[0] == "PA" || f[0] == "PO" || f[0] == "PP";
        if (!known || station.empty() || !readStationLine(f, params.size(), saved[station])) damaged.insert(station);
    }
    if (!params_ok) {   // the regressions' numbers count these lines
        ++counters.station_positions_refused;
        log->warn("Network (station positions restore): a line of the section's parameters is malformed: every station begins at the coordinate it "
                  "is held at.");
        return;
    }
    long long n = 0, n_moved = 0;
    double    largest_offset = 0.0, largest_move = 0.0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const NetStation& st = stations[i];
        const auto it = saved.find(st.name);
        if (it == saved.end()) continue;
        SavedPosition& s = it->second;
        if (!s.has_station_line) damaged.insert(st.name);
        if (damaged.count(st.name)) continue;
        for (std::size_t a = 0; a < 3; ++a) {
            if (!s.pos.enu[a]) continue;
            std::vector<CoupledShared>& coupling = s.pos.enu[a]->coupling;
            coupling.reserve(s.terms[a].size());
            for (const auto& [k, coeff] : s.terms[a])
                coupling.push_back(coupledSharedFromSnapshot(params[static_cast<std::size_t>(k)], coeff, counters, log.get()));
        }
        const Eigen::Vector3d d = s.held - st.ecef;
        if (d.norm() > 1.0e-6 && !heldCoordinateIsPlanted(config, st.name)) {
            shiftOffsets(s.pos, stationPositionEnuOf(d, st.ecef));
            ++n_moved;
            largest_move = std::max(largest_move, d.norm());
        }
        double sq = 0.0;
        for (const std::optional<LocalCarry>& e : s.pos.enu) sq += e ? e->value_abs * e->value_abs : 0.0;
        largest_offset = std::max(largest_offset, std::sqrt(sq));
        net::put(entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos) = std::move(s.pos);
        ++n;
    }
    counters.station_positions_restored   = n;
    counters.station_positions_damaged    = static_cast<long long>(damaged.size());
    counters.station_positions_moved_held = n_moved;
    log->info("Network (station positions restore): {} station(s) go on at the position they had learned, the largest offset {:.4f} m from the "
              "coordinate held.", n, largest_offset);
    if (n_moved > 0)
        log->warn("Network (station positions restore): {} station(s) are held at another coordinate than when the state was written, by up to "
                  "{:.4f} m: their offsets take up the difference, and the antennas stay where they were.", n_moved, largest_move);
    if (!damaged.empty())
        log->warn("Network (station positions restore): {} station(s) with a damaged line begin at the coordinate they are held at (the first: "
                  "'{}').", damaged.size(), *damaged.begin());
}

}  // namespace GnssProcessor
