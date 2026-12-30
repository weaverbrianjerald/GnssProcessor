// The operator's commands to the station verdict (network.station_verdict_commands): a file read while the network
// runs, one command a line, each applied once and in order.  The file comment of
// include/network/qc/StationCommands.hpp states the format and what each command does.

#include "network/qc/StationCommands.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"       // NetworkEpoch
#include "network/driver/Run.hpp"         // NetworkRun
#include "network/driver/RunTypes.hpp"    // NetStation, moveStationHeldCoordinate
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"    // StationUserSet
#include "network/qc/StationVerdict.hpp"   // stationVerdictVarianceRestartReference
#include "network/qc/StationWayBack.hpp"   // stationVerdictFinalText
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace GnssProcessor {

namespace {

/// A finite number read from the whole of @p s, or false.
bool parseNumber(const std::string& s, double& out) {
    const char* first = s.data();
    const char* last = s.data() + s.size();
    const auto r = std::from_chars(first, last, out);
    return !s.empty() && r.ec == std::errc() && r.ptr == last && std::isfinite(out);
}

/// @p s without the blanks at its ends.
std::string trimmed(const std::string& s) {
    const std::size_t b = s.find_first_not_of(" \t\r");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r") - b + 1);
}

/// A line that is not a command, with what is wrong with it.
StationCommandLine refusedLine(std::string why) {
    StationCommandLine l;
    l.why = std::move(why);
    return l;
}

}  // namespace

StationCommandLine parseStationCommand(const std::string& line) {
    const std::string text = trimmed(line);
    StationCommandLine l;
    if (text.empty() || text.front() == '#') {
        l.skipped = true;
        return l;
    }
    std::vector<std::string> f;
    std::istringstream is(text);
    for (std::string field; std::getline(is, field, ',');) f.push_back(trimmed(field));
    StationCommand c;
    // The time, last when it is there.
    if (f.size() > 3 && f.back().rfind("at=", 0) == 0) {
        if (!parseNumber(f.back().substr(3), c.at_s) || c.at_s <= 0.0)
            return refusedLine("its time is not a number of continuous GPS seconds above 0");
        f.pop_back();
    }
    double number = 0.0;
    if (f.size() < 3) return refusedLine("it is not \"number,out|return,STATION\"");
    if (!parseNumber(f[0], number) || number < 1.0 || number != std::floor(number) || number > 1.0e15)
        return refusedLine("its number is not a whole number above 0");
    c.number = static_cast<long long>(number);
    if (f[1] != "out" && f[1] != "return") return refusedLine("its command is neither out nor return");
    c.out = f[1] == "out";
    if (f[2].empty()) return refusedLine("it names no station");
    c.station = f[2];
    if (f.size() == 7 && f.back() == "confirmed") {
        c.confirmed = true;
        f.pop_back();
    }
    if (f.size() != 3) {
        Eigen::Vector3d x;
        if (c.out) return refusedLine("an out takes a station and a time only");
        if (f.size() != 6 || !parseNumber(f[3], x.x()) || !parseNumber(f[4], x.y()) || !parseNumber(f[5], x.z()))
            return refusedLine("its coordinate is not three numbers x,y,z (ECEF, m)");
        if (x.norm() < 6.3e6 || x.norm() > 6.4e6) return refusedLine("its coordinate is not on the ground");
        c.ecef = x;
    }
    l.command = c;
    return l;
}

std::vector<std::string> stationCommandsRead(const std::string& text, StationCommandState& s) {
    std::vector<std::string> refused;
    s.pending.clear();
    long long last = s.last_number;
    std::size_t at = 0;
    // Only lines that end: the last one without its newline may still be being written.
    for (std::size_t end = text.find('\n', at); end != std::string::npos; at = end + 1, end = text.find('\n', at)) {
        const std::string line = trimmed(text.substr(at, end - at));
        const StationCommandLine l = parseStationCommand(line);
        if (l.skipped) continue;
        std::string why = l.why;
        if (l.command) {
            if (l.command->number <= s.last_number) continue;   // applied before
            if (l.command->number > last) {
                last = l.command->number;
                s.pending.push_back(*l.command);
                continue;
            }
            why = "its number does not grow";
        }
        if (s.refused_lines.insert(line).second) refused.push_back(fmt::format("'{}': {}", line, why));
    }
    return refused;
}

void networkStationCommands(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (ctx.knobs.station_command_path.empty()) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;       // written: stations
    std::vector<NetStation>& stations = run.setup.stations;    // written: the held coordinate a command gives
    StationUserSet& user_set = run.setup.station_users;        // written: a command ends the proof under way
    StationCommandState& s = ctx.carry.station_commands;       // written
    NetworkRunTraces& traces = run.traces;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const SyncedEpoch& se = ep.se;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    const double tow = se.time.tow;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    const auto refuse = [&](const std::string& what, const std::string& station) {
        ++s.n_refused;
        s.report.push_back(fmt::format("REFUSED at tow {:.1f}: {}", tow, what));
        log->warn("Network (station commands): REFUSED at tow {:.1f}: {}.", tow, what);
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_command_refused", "", station, std::nullopt, std::nullopt,
                             "refuse", what);
    };
    // The file, read again when its time or its size changed.  Absent: no command yet.
    std::error_code ec;
    const std::filesystem::path& path = ctx.knobs.station_command_path;
    const auto time = std::filesystem::last_write_time(path, ec);
    const std::uintmax_t size = ec ? 0 : std::filesystem::file_size(path, ec);
    if (!ec && (!s.read_once || time != s.read_time || size != s.read_size)) {
        std::ifstream in(path, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        if (in) {
            s.read_once = true;
            s.read_time = time;
            s.read_size = size;
            ++s.n_reads;
            for (const std::string& why : stationCommandsRead(text.str(), s)) refuse("line " + why, "");
        }
    }
    // The commands due, in order: one with a later time holds those after it.
    while (!s.pending.empty() && now_s >= s.pending.front().at_s - 0.5) {
        const StationCommand cmd = s.pending.front();
        s.pending.erase(s.pending.begin());
        s.last_number = cmd.number;
        const auto it = std::find_if(stations.begin(), stations.end(),
                                     [&](const NetStation& n) { return n.name == cmd.station; });
        const std::string said = fmt::format("command {} ({} {})", cmd.number, cmd.out ? "out" : "return", cmd.station);
        if (it == stations.end()) {
            refuse(said + ": the network holds no such station", cmd.station);
            continue;
        }
        NetStation& sta = *it;
        const int si = static_cast<int>(it - stations.begin());
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        const bool out = rec.state == net::StationVerdictState::Out;
        const std::string before = stationVerdictFinalText(rec.final_out);
        if (cmd.out) {
            if (out && rec.final_out == net::StationVerdictFinal::Operator) {
                refuse(said + ": it is out by the operator already", cmd.station);
                continue;
            }
            if (!out) {
                rec.state = net::StationVerdictState::Out;
                rec.out_s = now_s;
                rec.out_t = 0.0;
                rec.gap_s = 0.0;
                rec.planted = true;
                rec.planted_back_s = -1.0;
                ++rec.out_edges;
            }
            rec.final_out = net::StationVerdictFinal::Operator;   // no proof and no retry: out until a return
            rec.way.final_s = -1.0;
            rec.way.next_retry_s = -1.0;
            rec.way.failed = 0;
            rec.way.trying = false;
            rec.way.proof_s = -1.0;
            user_set.users.erase(si);
            ++s.n_out;
            s.report.push_back(fmt::format("OUT {} at tow {:.1f} by command {}{}; out until the operator's return",
                                           cmd.station, tow, cmd.number,
                                           out ? fmt::format(" (out already, final: {})", before) : std::string()));
            if (topo && !out)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_out", "", cmd.station, std::nullopt, std::nullopt,
                                 "decouple",
                                 fmt::format("operator command {};return=operator;out_edge={}", cmd.number,
                                             rec.out_edges));
        } else {
            if (!out) {
                refuse(said + ": the station is in", cmd.station);
                continue;
            }
            const bool proving = rec.final_out == net::StationVerdictFinal::None && !rec.planted;
            Eigen::Vector3d d = Eigen::Vector3d::Zero();   // the coordinate given less the held one
            if (cmd.ecef) {
                // The roster's convention: reduced to the antenna reference point as the roster's coordinates were.
                Eigen::Vector3d x = *cmd.ecef;
                const RinexParser* parser = run.setup.sync ? run.setup.sync->parserOf(sta.name) : nullptr;
                if (run.config.networkStationMarkerToArp() && parser != nullptr)
                    x = Coordinates::markerToArp(x, parser->getAntennaDeltaHen());
                d = x - sta.ecef;
            }
            const double moved_m = d.norm();
            // A confirmation is the operator's word on the coordinate the up check refused, and on no other.
            if (cmd.confirmed && rec.final_out != net::StationVerdictFinal::OperatorRefused) {
                refuse(said + ": the station has no refused coordinate to confirm", cmd.station);
                continue;
            }
            if (cmd.confirmed && moved_m > kStationSameCoordinateM) {
                refuse(fmt::format("{}: the coordinate to confirm is {:.4f} m from the refused one", said, moved_m),
                       cmd.station);
                continue;
            }
            if (cmd.ecef) {
                moveStationHeldCoordinate(sta, d);
                rec.way.operator_coord = true;   // the station memory writes the held coordinate (SA)
                rec.way.operator_check = !cmd.confirmed;   // the settle says whether the data agree with it
                if (ctx.knobs.station_verdict_variance)
                    stationVerdictVarianceRestartReference(ctx.counters, rec, si);
                ++s.n_coordinate;
            }
            if (!proving || cmd.ecef) {
                // A new proof from here: the count of failed retries and the settle limit start again.
                user_set.users.erase(si);
                rec.final_out = net::StationVerdictFinal::None;
                rec.planted = false;
                rec.planted_back_s = -1.0;
                rec.way.final_s = -1.0;
                rec.way.next_retry_s = -1.0;
                rec.way.failed = 0;
                rec.way.trying = false;
                rec.way.proof_s = -1.0;
                rec.first_proof = {};
            }
            if (cmd.confirmed) {
                ++ctx.counters.rc_operator_confirmed;
                ctx.counters.sv_report.push_back(
                    fmt::format("OPERATOR'S COORDINATE CONFIRMED {} at tow {:.1f} by command {}: the refused coordinate, "
                                "height {:.4f} m, is taken; proven once more, the station returns at it", cmd.station,
                                tow, cmd.number, Coordinates::ecefToLlh(sta.ecef).h_m));
                if (topo)
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_operator_confirmed", "", cmd.station,
                                     static_cast<double>(cmd.number), std::nullopt, "prove",
                                     fmt::format("held_h={:.4f};ecef={:.4f},{:.4f},{:.4f}",
                                                 Coordinates::ecefToLlh(sta.ecef).h_m, sta.ecef.x(), sta.ecef.y(),
                                                 sta.ecef.z()));
            }
            ++s.n_return;
            s.report.push_back(
                fmt::format("RETURN {} at tow {:.1f} by command {}: {}{}", cmd.station, tow, cmd.number,
                            proving && !cmd.ecef ? std::string("under proof already")
                                                 : fmt::format("its proof starts (final before: {})", before),
                            cmd.ecef ? fmt::format("; held at the operator's coordinate, {:.4f} m from the one held "
                                                   "before", moved_m)
                                     : std::string()));
        }
        log->warn("Network (station commands): {}", s.report.back());
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_command", "", cmd.station, static_cast<double>(cmd.number),
                             std::nullopt, cmd.out ? "out" : "prove",
                             cmd.ecef ? fmt::format("ecef={:.4f},{:.4f},{:.4f}", sta.ecef.x(), sta.ecef.y(),
                                                    sta.ecef.z())
                                      : std::string());
    }
}

int networkStationCommandsRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (ctx.knobs.station_command_path.empty()) return 0;
    const StationCommandState& s = ctx.carry.station_commands;
    v.log->info("Network (station commands): ARMED (network.station_verdict_commands '{}').  The file read {} time(s); "
                "{} out and {} return command(s) applied, {} of the returns with a coordinate; {} refused; the last "
                "command's number {}; {} still waiting for its time.  0 readings is an absent file.",
                ctx.knobs.station_command_path.string(), s.n_reads, s.n_out, s.n_return, s.n_coordinate, s.n_refused,
                s.last_number, s.pending.size());
    for (const std::string& line : s.report) v.log->info("Network (station commands): {}", line);
    return 0;
}

}  // namespace GnssProcessor
