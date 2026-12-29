/**
 * @file ProductMemory.cpp
 * @brief The accuracy's scale and the marks still owed in the saved state (network/state/ProductMemory.hpp).
 */

#include "network/state/ProductMemory.hpp"

#include "network/driver/Run.hpp"
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <ostream>
#include <utility>

namespace GnssProcessor {

using namespace memory_lines;

long long productMemoryWrite(const NetworkRun& run, std::ostream& os) {
    const NetworkRunContext& ctx = run.ctx;
    long long n = 0;
    for (const auto& [id, s] : ctx.entities.sats) {
        if (s.disc_pending == 0 && !s.gl_mark_owed) continue;
        os << fmt::format("DP,{},{},{}\n", net::satKey(id), s.disc_pending, s.gl_mark_owed ? 1 : 0);
        ++n;
    }
    if (!ctx.knobs.redun_census_on) return n;
    const NetworkVcfState& st = ctx.carry.vcf;
    os << fmt::format("VF,{},{}\n", ctx.counters.redun_epochs, st.first_sweep_s);
    ++n;
    for (const auto& [key, c] : st.classes) {
        if (c.sweeps == 0) continue;   // seen, never in a running scale
        os << fmt::format("VC,{},{},{},{},{},{},{},{},{}\n", key, static_cast<int>(c.kind), c.sys, c.signal.empty() ? "-" : c.signal, c.ewma_f, c.ewma_g,
                          c.sweeps, c.rho_last, c.identifiable_last ? 1 : 0);
        ++n;
    }
    return n;
}

bool isProductMemoryLine(const std::string& tag) { return tag == "VF" || tag == "VC" || tag == "DP"; }

bool productMemoryRead(const std::vector<std::string>& f, ProductMemory& m) {
    FieldReader r(f, 1);
    if (!f.empty() && f[0] == "VF") {
        const long long passes = r.whole();
        const double    first  = r.number();
        if (!r.atEnd() || passes < 0) return false;
        m.census_passes = passes;
        m.first_sweep_s = first;
        return true;
    }
    if (!f.empty() && f[0] == "DP") {
        const std::string sat    = r.text();
        const long long   causes = r.whole();
        const bool        owed   = r.flag();
        if (!r.atEnd() || !SatId::parse(sat) || causes < 0 || causes >= 2 * static_cast<long long>(net::Disc::CbReseed)) return false;
        m.marks[sat] = {static_cast<unsigned>(causes), owed};
        return true;
    }
    if (f.empty() || f[0] != "VC") return false;
    const std::string    key  = r.text();
    const long long      kind = r.whole();
    const std::string    sys = r.text(), signal = r.text();
    NetworkVcfClassState c;
    c.ewma_f            = r.number();
    c.ewma_g            = r.number();
    c.sweeps            = r.whole();
    c.rho_last          = r.number();
    c.identifiable_last = r.flag();
    if (!r.atEnd() || key.empty() || kind < 0 || kind > static_cast<int>(VcfKind::PhaseSecond) || sys.size() != 1 || c.sweeps < 1) return false;
    c.kind   = static_cast<VcfKind>(kind);
    c.sys    = sys[0];
    c.signal = signal == "-" ? std::string{} : signal;
    m.classes[key] = std::move(c);
    return true;
}

long long productMemoryRestore(NetworkRun& run, const ProductMemory& m) {
    NetworkRunContext&    ctx      = run.ctx;        // written: the census's phase and the classes' scales
    net::NetworkEntities& entities = ctx.entities;   // written: the satellites' marks
    for (const auto& [sat, mark] : m.marks) {
        for (const net::Disc cause : {net::Disc::UraRetro, net::Disc::EphCutover, net::Disc::CbExcursion, net::Disc::ClockAnchor, net::Disc::CbReseed})
            if ((mark.first & static_cast<unsigned>(cause)) != 0) net::markSat(entities, sat, cause);
        if (mark.second) net::markSat(entities, sat, &net::SatelliteState::gl_mark_owed);
    }
    const long long n = static_cast<long long>(m.marks.size());
    if (!m.census_passes || !ctx.knobs.redun_census_on) return n;
    ctx.counters.redun_epochs = *m.census_passes;
    if (!ctx.knobs.vcf_on) return n;
    ctx.carry.vcf.first_sweep_s = m.first_sweep_s;
    ctx.carry.vcf.classes       = m.classes;
    return n + static_cast<long long>(m.classes.size());
}

}  // namespace GnssProcessor
