/**
 * @file VerdictWindowMemory.cpp
 * @brief The station verdict's windows in the saved state (network/state/VerdictWindowMemory.hpp).
 */

#include "network/state/VerdictWindowMemory.hpp"

#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <cstddef>
#include <deque>
#include <ostream>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

/// Copies the fields of rule K, the pull and rule V, and no other.
void copyWindowFields(const net::StationVerdictRecord& from, net::StationVerdictRecord& to) {
    to.k_rows       = from.k_rows;
    to.k_fraction   = from.k_fraction;
    to.k_held       = from.k_held;
    to.k_present    = from.k_present;
    to.k_over       = from.k_over;
    to.k_max_signal = from.k_max_signal;
    to.k_max_tow    = from.k_max_tow;
    to.p_window_max = from.p_window_max;
    to.p_window_enu = from.p_window_enu;
    to.p_over       = from.p_over;
    to.p_max_signal = from.p_max_signal;
    to.p_max_tow    = from.p_max_tow;
    to.v_over        = from.v_over;
    to.v_last_window = from.v_last_window;
    to.v_max_signal  = from.v_max_signal;
    to.v_max_tow     = from.v_max_tow;
}

}  // namespace

long long verdictWindowMemoryWrite(const NetworkRun& run, std::ostream& os) {
    const NetworkRunContext&       ctx      = run.ctx;
    const std::vector<NetStation>& stations = run.setup.stations;
    if (!ctx.knobs.station_verdict) return 0;
    const StationVerdictWindows&  w = ctx.carry.verdict_windows;
    const StationVerdictCounters& c = ctx.counters;
    os << fmt::format("VN,{},{},{},{},{},{}\n", w.t0_s, w.open, w.k_fit, w.k_first_read, c.sv_last_s, c.sv_nv_t0);
    long long n = 1;
    net::forEach(ctx.entities.stations, &net::StationState::verdict, [&](const StationId& id, const net::StationVerdictRecord& r) {
        if (id.index < 0 || static_cast<std::size_t>(id.index) >= stations.size()) return;
        os << fmt::format("VW,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", stations[static_cast<std::size_t>(id.index)].name, r.k_rows,
                          r.k_fraction, r.k_held, r.k_present, r.k_over, r.k_max_signal, r.k_max_tow, r.p_window_max, r.p_window_enu[0], r.p_window_enu[1],
                          r.p_window_enu[2], r.p_over, r.p_max_signal, r.p_max_tow, r.v_over, r.v_last_window, r.v_max_signal, r.v_max_tow);
        ++n;
    });
    for (std::size_t i = 0; i < c.sv_nv.size() && i < stations.size(); ++i) {
        const StationNetVar& s = c.sv_nv[i];
        os << fmt::format("VV,{},{},{},{},{},{}", stations[i].name, s.window, s.code_z2, s.phase_z2, s.code_n, s.phase_n);
        putList(os, std::deque<double>(s.base_code.begin(), s.base_code.end()));
        putList(os, std::deque<double>(s.base_phase.begin(), s.base_phase.end()));
        os << fmt::format(",{},{},{},{},{}\n", s.max_code, s.max_phase, s.max_phase_window, s.windows_read, s.over);
        ++n;
    }
    return n;
}

bool isVerdictWindowLine(const std::string& tag) { return tag == "VN" || tag == "VW" || tag == "VV"; }

bool verdictWindowMemoryRead(const std::vector<std::string>& f, VerdictWindowMemory& m) {
    if (f.size() < 2 || f[1].empty()) return false;
    if (f[0] == "VN") {
        FieldReader           r(f, 1);
        StationVerdictWindows w;
        w.t0_s         = r.number();
        w.open         = r.whole();
        w.k_fit        = r.whole();
        w.k_first_read = r.whole();
        const double last = r.number(), t0 = r.number();
        if (!r.atEnd()) return false;
        m.windows       = w;
        m.last_epoch_s  = last;
        m.variance_t0_s = t0;
        return true;
    }
    FieldReader r(f, 2);
    if (f[0] == "VW") {
        net::StationVerdictRecord s;
        s.k_rows       = r.whole();
        s.k_fraction   = r.whole();
        s.k_held       = r.whole();
        s.k_present    = static_cast<int>(r.whole());
        s.k_over       = static_cast<int>(r.whole());
        s.k_max_signal = r.number();
        s.k_max_tow    = r.number();
        s.p_window_max = r.number();
        for (double& x : s.p_window_enu) x = r.number();
        s.p_over        = static_cast<int>(r.whole());
        s.p_max_signal  = r.number();
        s.p_max_tow     = r.number();
        s.v_over        = static_cast<int>(r.whole());
        s.v_last_window = static_cast<int>(r.whole());
        s.v_max_signal  = r.number();
        s.v_max_tow     = r.number();
        if (!r.atEnd()) return false;
        m.stations[f[1]] = s;
        return true;
    }
    if (f[0] != "VV") return false;
    StationNetVar s;
    s.window   = static_cast<int>(r.whole());
    s.code_z2  = r.number();
    s.phase_z2 = r.number();
    s.code_n   = r.whole();
    s.phase_n  = r.whole();
    const std::deque<double> code = r.list(), phase = r.list();
    s.base_code.assign(code.begin(), code.end());
    s.base_phase.assign(phase.begin(), phase.end());
    s.max_code         = r.number();
    s.max_phase        = r.number();
    s.max_phase_window = static_cast<int>(r.whole());
    s.windows_read     = static_cast<int>(r.whole());
    s.over             = static_cast<int>(r.whole());
    if (!r.atEnd()) return false;
    m.variance[f[1]] = std::move(s);
    return true;
}

long long verdictWindowMemoryRestore(NetworkRun& run, const VerdictWindowMemory& m) {
    NetworkRunContext&             ctx      = run.ctx;
    const std::vector<NetStation>& stations = run.setup.stations;
    if (!m.windows || !ctx.knobs.station_verdict) return 0;
    StationVerdictCounters& c = ctx.counters;               // written: the variance windows and the last epoch read
    net::StationTable&      rows = ctx.entities.stations;   // written: the fields of the three rules
    ctx.carry.verdict_windows = *m.windows;
    c.sv_last_s = m.last_epoch_s;
    c.sv_nv_t0  = m.variance_t0_s;
    c.sv_nv.resize(stations.size());
    long long n = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (const auto v = m.variance.find(stations[i].name); v != m.variance.end()) c.sv_nv[i] = v->second;
        const auto it = m.stations.find(stations[i].name);
        if (it == m.stations.end()) continue;
        copyWindowFields(it->second, net::put(rows, StationId{static_cast<int>(i)}, &net::StationState::verdict));
        ++n;
    }
    return n;
}

}  // namespace GnssProcessor
