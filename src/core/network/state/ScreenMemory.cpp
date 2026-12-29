/**
 * @file ScreenMemory.cpp
 * @brief The coordinate screen's scale and the earthquake response's open window in the saved state (network/state/ScreenMemory.hpp).
 */

#include "network/state/ScreenMemory.hpp"

#include "network/driver/Run.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <cstddef>
#include <ostream>
#include <utility>

namespace GnssProcessor {

using namespace memory_lines;

long long screenMemoryWrite(const NetworkRun& run, std::ostream& os) {
    const NetworkRunContext& ctx = run.ctx;
    long long n = 0;
    if (ctx.knobs.cg_on && ctx.carry.cg.enabled()) {
        const NetworkCarryVce::Estimate e = ctx.carry.cg.scale();
        if (e.n_eff > 0.0 && e.robust_floor > 0.0) {
            os << fmt::format("KS,{},{},{}\n", e.robust_floor, e.n_eff, e.n_rows);
            ++n;
        }
    }
    const StationOpenState& s    = ctx.carry.station_open;
    const long long         left = s.b_last_ep - static_cast<long long>(ctx.counters.n_loop_epochs);
    if (s.b_first_ep >= 0 && left > 0) {
        const std::vector<NetStation>& stations = run.setup.stations;
        std::string names;
        long long   k = 0;
        for (const int i : s.a_group) {
            if (i < 0 || static_cast<std::size_t>(i) >= stations.size()) continue;
            names += "," + stations[static_cast<std::size_t>(i)].name;
            ++k;
        }
        os << fmt::format("KO,{},{},{}{}\n", left, s.a_event_s, k, names);
        ++n;
    }
    return n;
}

bool isScreenMemoryLine(const std::string& tag) { return tag == "KS" || tag == "KO"; }

bool screenMemoryRead(const std::vector<std::string>& f, ScreenMemory& m) {
    if (f.empty()) return false;
    FieldReader r(f, 1);
    if (f[0] == "KS") {
        ScreenMemory::Scale s;
        s.variance = r.number();
        s.n_eff    = r.number();
        s.n_rows   = r.whole();
        if (!r.atEnd() || !(s.variance > 0.0) || !(s.n_eff > 0.0) || s.n_rows < 1) return false;
        m.scale = s;
        return true;
    }
    if (f[0] != "KO") return false;
    ScreenMemory::Window w;
    w.left    = r.whole();
    w.event_s = r.number();
    w.group.resize(r.length(1));
    for (std::string& name : w.group) name = r.text();
    if (!r.atEnd() || w.left < 1) return false;
    m.window = std::move(w);
    return true;
}

long long screenMemoryRestore(NetworkRun& run, const ScreenMemory& m) {
    NetworkRunContext& ctx = run.ctx;   // written: the screen's scale, the response's window
    long long n = 0;
    if (m.scale && ctx.knobs.cg_on && ctx.carry.cg.enabled()) {
        ctx.carry.cg.seedScale(m.scale->variance, m.scale->n_eff, m.scale->n_rows);
        ++n;
    }
    if (m.window && ctx.knobs.station_open) {
        StationOpenState& s   = ctx.carry.station_open;
        const long long   now = static_cast<long long>(ctx.counters.n_loop_epochs);   // this run's own count: 0 before its first epoch
        s.b_first_ep = now;
        s.b_last_ep  = now + m.window->left;
        s.a_event_s  = m.window->event_s;
        s.a_group.clear();
        const std::vector<NetStation>& stations = run.setup.stations;
        for (const std::string& name : m.window->group)
            for (std::size_t i = 0; i < stations.size(); ++i)
                if (stations[i].name == name) s.a_group.insert(static_cast<int>(i));
        ++n;
    }
    return n;
}

}  // namespace GnssProcessor
