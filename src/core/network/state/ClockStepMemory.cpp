/**
 * @file ClockStepMemory.cpp
 * @brief The satellite clocks' measured steps in the saved state (network/state/ClockStepMemory.hpp).
 */

#include "network/state/ClockStepMemory.hpp"

#include "common/GnssIdentity.hpp"             // rinexLetter, systemFromLetter, systemOfSat
#include "config/GnssConfig.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/solve/ClockStepMove.hpp"     // clockStepMoveOffReason
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"     // networkRunEpochStepS

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

constexpr const char* kHeader = "CKMEM,v1,";   ///< The section's first line up to the epoch interval.

/// What the satellite clocks' measured steps leave behind (network/solve/ClockStepMove.hpp, network/solve/ClockFollow.hpp), as the lines
/// CK, CP, CL and CF hold it.
struct ClockStepMemory {
    struct Satellite {
        std::optional<bool>   restless;
        std::optional<double> read_s;      ///< Its last reading (continuous-GPS s).
        std::optional<double> stepped_m;   ///< Its clock's own steps that the emission has not been told yet (m).
        std::vector<net::ClockFollowPast> past;
        std::vector<double>   sizes;       ///< Its last steps, from which its ordinary one is judged (m).
    };
    std::optional<double>            steps_s;      ///< The last epoch whose steps were applied.
    double                           steps_dt_s{0.0};
    std::map<std::string, double>    pinned;       ///< Reference clock to the value it is pinned at (m).
    std::map<System, net::PivotLevel> level;
    std::map<std::string, Satellite> sat;
};

/// Take one of the clocks' lines; false when it is malformed.
bool parseClockStepLine(const std::vector<std::string>& f, ClockStepMemory& m) {
    FieldReader r(f, 1);
    if (f[0] == "CK") {
        const double at = r.number(), dt = r.number();
        if (!r.atEnd()) return false;
        m.steps_s    = at;
        m.steps_dt_s = dt;
        return true;
    }
    if (f[0] == "CL") {
        const std::string letter = r.text();
        const System      sys    = letter.size() == 1 ? systemFromLetter(letter[0]) : System::Unknown;
        net::PivotLevel   l;
        l.sat      = r.text();
        l.loose_s  = r.number();
        l.pinned_m = r.number();
        l.told_m   = r.number();
        l.bar_m2   = r.number();
        l.settled_ep = static_cast<int>(r.whole());
        l.moves      = static_cast<int>(r.whole());
        l.followed   = r.flag();
        const std::deque<double> sums = r.list();
        l.sums.assign(sums.begin(), sums.end());
        if (!r.atEnd() || sys == System::Unknown || l.sums.empty()) return false;
        m.level[sys] = std::move(l);
        return true;
    }
    const std::string sat = r.text();
    if (systemOfSat(sat) == System::Unknown) return false;
    if (f[0] == "CP") {
        const double value = r.number();
        if (!r.atEnd()) return false;
        m.pinned[sat] = value;
        return true;
    }
    ClockStepMemory::Satellite s;
    const long long restless = r.whole();   // -1: never read
    if (restless >= 0) s.restless = restless != 0;
    const bool   has_read = r.flag();
    const double read_s   = r.number();
    const bool   has_step = r.flag();
    const double step_m   = r.number();
    if (has_read) s.read_s = read_s;
    if (has_step) s.stepped_m = step_m;
    s.past.resize(r.length(4));
    for (net::ClockFollowPast& p : s.past) {
        p.step_m  = r.number();
        p.se_m    = r.number();
        p.se_free = r.number();
        p.epochs  = r.number();
    }
    const std::deque<double> sizes = r.list();
    s.sizes.assign(sizes.begin(), sizes.end());
    if (!r.atEnd()) return false;
    m.sat[sat] = std::move(s);
    return true;
}

/// The clocks' lines of this run.
std::string clockStepLines(const NetworkRun& run, long long& n_records) {
    const net::NetworkEntities& entities = run.ctx.entities;
    std::ostringstream os;
    if (run.ctx.carry.clock_steps_s) {
        os << fmt::format("CK,{},{}\n", *run.ctx.carry.clock_steps_s, run.ctx.carry.clock_steps_dt_s);
        ++n_records;
    }
    net::forEach(entities.constellations, &net::ConstellationState::cxu_pivot, [&](System, const std::pair<std::string, double>& pinned) {
        if (pinned.first.empty()) return;
        os << fmt::format("CP,{},{}\n", pinned.first, pinned.second);
        ++n_records;
    });
    net::forEach(entities.constellations, &net::ConstellationState::pivot_level, [&](System sys, const net::PivotLevel& l) {
        os << fmt::format("CL,{},{},{},{},{},{},{},{},{}", rinexLetter(sys), l.sat, l.loose_s, l.pinned_m, l.told_m, l.bar_m2, l.settled_ep,
                          l.moves, l.followed ? 1 : 0);
        putList(os, {l.sums.begin(), l.sums.end()});
        os << '\n';
        ++n_records;
    });
    std::map<std::string, ClockStepMemory::Satellite> sats;
    net::forEach(entities.sats, &net::SatelliteState::clock_follow_past,
                 [&](const SatId& id, const std::vector<net::ClockFollowPast>& past) { sats[net::satKey(id)].past = past; });
    net::forEach(entities.sats, &net::SatelliteState::clock_follow_restless, [&](const SatId& id, bool restless) { sats[net::satKey(id)].restless = restless; });
    net::forEach(entities.sats, &net::SatelliteState::clock_read_s, [&](const SatId& id, double read_s) { sats[net::satKey(id)].read_s = read_s; });
    net::forEach(entities.sats, &net::SatelliteState::clock_stepped_m, [&](const SatId& id, double step) { sats[net::satKey(id)].stepped_m = step; });
    net::forEach(entities.sats, &net::SatelliteState::clock_step_sizes, [&](const SatId& id, const std::vector<double>& sizes) { sats[net::satKey(id)].sizes = sizes; });
    for (const auto& [sat, s] : sats) {
        os << fmt::format("CF,{},{},{},{},{},{},{}", sat, s.restless ? (*s.restless ? 1 : 0) : -1, s.read_s ? 1 : 0, s.read_s.value_or(0.0),
                          s.stepped_m ? 1 : 0, s.stepped_m.value_or(0.0), s.past.size());
        for (const net::ClockFollowPast& p : s.past) os << fmt::format(",{},{},{},{}", p.step_m, p.se_m, p.se_free, p.epochs);
        putList(os, {s.sizes.begin(), s.sizes.end()});
        os << '\n';
        ++n_records;
    }
    return os.str();
}

}  // namespace

std::string networkClockStepMemoryWrite(const NetworkRun& run, long long& n_records) {
    n_records = 0;
    if (!run.ctx.knobs.cta_step_move) return {};
    const std::string lines = clockStepLines(run, n_records);
    return fmt::format("{}{:.3f}\n", kHeader, networkRunEpochStepS(run)) + lines + "CKEND\n";
}

std::string networkClockStepMemoryRefusal(const std::string& section, const GnssConfig& config) {
    if (section.empty()) return {};
    if (section.rfind(kHeader, 0) != 0) return fmt::format("its header '{}' is not this build's", section.substr(0, section.find('\n')));
    const char* const off = clockStepMoveOffReason(config);
    std::istringstream is(section);
    for (std::string line; std::getline(is, line);) {
        if (line.rfind("CP,", 0) != 0 && line.rfind("CL,", 0) != 0) continue;
        ClockStepMemory m;
        if (!parseClockStepLine(splitFields(line), m)) return fmt::format("where a reference clock stands cannot be read from it ('{}')", line);
        if (off != nullptr && !m.pinned.empty() && m.pinned.begin()->second != 0.0)
            return fmt::format("a reference clock in it is pinned at a moved value ('{}'), which this run cannot hold: {}", line, off);
    }
    return {};
}

void networkClockStepMemoryRestore(NetworkRun& run) {
    net::NetworkEntities& entities = run.ctx.entities;   // written
    NetworkCarryState&    carry    = run.ctx.carry;      // written; the staged text is consumed
    auto&                 counters = run.ctx.counters;   // written
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const double          step_s   = networkRunEpochStepS(run);
    // ---- End of the bindings ----
    const std::string section = std::exchange(carry.resume.clock_steps, std::string{});
    if (section.empty() || !run.ctx.knobs.cta_step_move) return;
    ClockStepMemory m;
    double          saved_step_s = 0.0;
    long long       n_lines = 0;
    std::istringstream is(section);
    for (std::string line; std::getline(is, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f[0] == "CKEND") break;
        if (f[0] == "CKMEM") {
            if (!parseExact(f.back(), saved_step_s)) saved_step_s = 0.0;
            continue;
        }
        if ((f[0] == "CK" || f[0] == "CP" || f[0] == "CL" || f[0] == "CF") && parseClockStepLine(f, m)) {
            ++n_lines;
            continue;
        }
        if (counters.clock_step_records_malformed++ == 0)
            log->warn("Network (clock steps restore): a line of the state's clocks is malformed and not read: '{}'.", line);
    }
    const bool other_interval = saved_step_s > 0.0 && step_s > 0.0 && std::abs(saved_step_s - step_s) >= 1.0e-3;
    if (other_interval)
        for (auto& [sat, s] : m.sat)
            for (net::ClockFollowPast& p : s.past) p.epochs *= saved_step_s / step_s;
    if (m.steps_s) {
        carry.clock_steps_s    = m.steps_s;
        carry.clock_steps_dt_s = other_interval ? step_s : m.steps_dt_s;
    }
    double largest = 0.0;
    int    moved   = 0;
    for (const auto& [sat, value] : m.pinned) {
        // Without a restored stash a reference clock at 0 has no record, as after any start.
        if (value != 0.0 || net::get(entities.constellations, systemOfSat(sat), &net::ConstellationState::cxu_pivot) != nullptr)
            net::put(entities.constellations, systemOfSat(sat), &net::ConstellationState::cxu_pivot) = {sat, value};
        if (value != 0.0) ++moved;
        largest = std::max(largest, std::abs(value));
    }
    for (auto& [sys, level] : m.level) net::put(entities.constellations, sys, &net::ConstellationState::pivot_level) = std::move(level);
    std::size_t readings = 0;
    for (auto& [sat, s] : m.sat) {
        readings += s.past.size();
        if (s.restless)  net::putSat(entities, sat, &net::SatelliteState::clock_follow_restless) = *s.restless;
        if (s.read_s)    net::putSat(entities, sat, &net::SatelliteState::clock_read_s) = *s.read_s;
        if (s.stepped_m) net::putSat(entities, sat, &net::SatelliteState::clock_stepped_m) = *s.stepped_m;
        if (!s.past.empty()) net::putSat(entities, sat, &net::SatelliteState::clock_follow_past) = std::move(s.past);
        if (!s.sizes.empty() && !other_interval) net::putSat(entities, sat, &net::SatelliteState::clock_step_sizes) = std::move(s.sizes);
    }
    counters.clock_step_records_restored = n_lines;
    log->info("Network (clock steps restore): the held clocks continue: {} satellite(s) with {} reading(s) of their own motion; {} reference clock(s), "
              "{} of them pinned at a moved value, the largest {:.4f} m{}.", m.sat.size(), readings, m.pinned.size(), moved, largest,
              other_interval ? fmt::format("; written at {:.3f} s and read at {:.3f} s, so the readings are counted in this run's epochs and the "
                                           "ordinary steps begin anew", saved_step_s, step_s) : std::string{});
}

}  // namespace GnssProcessor
