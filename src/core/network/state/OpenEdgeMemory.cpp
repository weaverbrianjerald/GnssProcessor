/**
 * @file OpenEdgeMemory.cpp
 * @brief The edges open at the end of an epoch in the saved state (network/state/OpenEdgeMemory.hpp).
 */

#include "network/state/OpenEdgeMemory.hpp"

#include "network/driver/Run.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <cstddef>
#include <ostream>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

template <class Names>
std::string namesOf(const Names& names) {
    std::string s = fmt::format(",{}", names.size());
    for (const std::string& n : names) s += "," + n;
    return s;
}

std::set<std::string> readNames(FieldReader& r) {
    std::set<std::string> out;
    for (std::size_t n = r.length(1); n > 0; --n) out.insert(r.text());
    return out;
}

}  // namespace

long long openEdgeMemoryWrite(const NetworkRun& run, std::ostream& os) {
    const net::NetworkEntities&    entities = run.ctx.entities;
    const std::vector<NetStation>& stations = run.setup.stations;
    const auto nameOf = [&](int i) { return i >= 0 && static_cast<std::size_t>(i) < stations.size() ? stations[static_cast<std::size_t>(i)].name : std::string{}; };
    long long n = 0;
    for (const auto& [sat, e] : net::satMap(entities.sats, &net::SatelliteState::code_pin_leg_edge)) {
        os << fmt::format("OP,{},{},{},{},{},{},{}\n", sat, e.surviving, e.parked, e.held_m, e.parked_m, e.pair.first, e.pair.second);
        ++n;
    }
    net::forEach(entities.stations, &net::StationState::coupling_absent, [&](const StationId& id, const net::StationAbsentCarry& a) {
        if (nameOf(id.index).empty()) return;
        os << fmt::format("OA,{},{},{}\n", nameOf(id.index), a.present_s, a.epochs);
        ++n;
    });
    net::forEach(entities.los, &net::LosState::si_arc, [&](const LosId& id, const SignalIntegrityArc& a) {
        if (nameOf(id.station.index).empty()) return;
        os << fmt::format("OB,{},{},{},{},{},{},{},{}", nameOf(id.station.index), net::losPair(id).second, a.last_seen_ep, a.vet, a.ever_dual ? 1 : 0,
                          a.ever_stable ? 1 : 0, a.sf_counted ? 1 : 0, a.degraded_open ? 1 : 0)
           << namesOf(a.ref_bands) << namesOf(a.bands) << ',' << a.missing_since.size();
        for (const auto& [band, since] : a.missing_since) os << ',' << band << ',' << since;
        os << '\n';
        ++n;
    });
    return n;
}

bool isOpenEdgeMemoryLine(const std::string& tag) { return tag == "OP" || tag == "OA" || tag == "OB"; }

bool openEdgeMemoryRead(const std::vector<std::string>& f, OpenEdgeMemory& m) {
    if (f.empty()) return false;
    FieldReader r(f, 1);
    if (f[0] == "OP") {
        const std::string             sat = r.text();
        NetworkSbasis::CodePinLegEdge e;
        e.surviving   = r.text();
        e.parked      = r.text();
        e.held_m      = r.number();
        e.parked_m    = r.number();
        e.pair.first  = r.text();
        e.pair.second = r.text();
        const bool of_pair = (e.surviving == e.pair.first && e.parked == e.pair.second) || (e.surviving == e.pair.second && e.parked == e.pair.first);
        if (!r.atEnd() || !SatId::parse(sat) || !of_pair) return false;
        m.pin_legs[sat] = e;
        return true;
    }
    if (f[0] == "OA") {
        const std::string       station = r.text();
        net::StationAbsentCarry a;
        a.present_s = r.number();
        a.epochs    = static_cast<int>(r.whole());
        if (!r.atEnd() || station.empty() || a.epochs < 1) return false;
        m.absent[station] = a;
        return true;
    }
    if (f[0] != "OB") return false;
    const std::string  station = r.text(), sat = r.text();
    SignalIntegrityArc a;
    a.last_seen_ep  = r.whole();
    a.vet           = static_cast<int>(r.whole());
    a.ever_dual     = r.flag();
    a.ever_stable   = r.flag();
    a.sf_counted    = r.flag();
    a.degraded_open = r.flag();
    a.ref_bands     = readNames(r);
    a.bands         = readNames(r);
    for (std::size_t n = r.length(2); n > 0; --n) {
        const std::string band = r.text();
        a.missing_since[band]  = r.whole();
    }
    if (!r.atEnd() || station.empty() || !SatId::parse(sat)) return false;
    m.bands[{station, sat}] = std::move(a);
    return true;
}

long long openEdgeMemoryRestore(NetworkRun& run, const OpenEdgeMemory& m) {
    NetworkRunContext&             ctx      = run.ctx;
    net::NetworkEntities&          entities = ctx.entities;   // written: all
    const std::vector<NetStation>& stations = run.setup.stations;
    std::map<std::string, int> index;
    for (std::size_t i = 0; i < stations.size(); ++i) index[stations[i].name] = static_cast<int>(i);
    long long n = 0;
    for (const auto& [sat, e] : m.pin_legs) {
        net::putSat(entities, sat, &net::SatelliteState::code_pin_leg_edge) = e;
        ++n;
    }
    for (const auto& [station, a] : m.absent) {
        const auto it = index.find(station);
        if (it == index.end() || !ctx.knobs.coupling_absent) continue;
        entities.stations[StationId{it->second}].coupling_absent = a;
        ++n;
    }
    for (const auto& [key, a] : m.bands) {
        const auto it = index.find(key.first);
        if (it == index.end()) continue;
        net::putLos(entities, it->second, key.second, &net::LosState::si_arc) = a;
        ++n;
    }
    return n;
}

}  // namespace GnssProcessor
