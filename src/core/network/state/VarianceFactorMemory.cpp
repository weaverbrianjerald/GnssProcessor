/**
 * @file VarianceFactorMemory.cpp
 * @brief The residual classes' running scales in the saved state (network/state/VarianceFactorMemory.hpp).
 */

#include "network/state/VarianceFactorMemory.hpp"

#include "network/driver/Run.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <ostream>
#include <utility>

namespace GnssProcessor {

using namespace memory_lines;

long long varianceFactorMemoryWrite(const NetworkRun& run, std::ostream& os) {
    const NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.redun_census_on) return 0;
    const NetworkVcfState& st = ctx.carry.vcf;
    os << fmt::format("VF,{},{}\n", ctx.counters.redun_epochs, st.first_sweep_s);
    long long n = 1;
    for (const auto& [key, c] : st.classes) {
        if (c.sweeps == 0) continue;   // seen, never in a running scale
        os << fmt::format("VC,{},{},{},{},{},{},{},{},{}\n", key, static_cast<int>(c.kind), c.sys, c.signal.empty() ? "-" : c.signal, c.ewma_f, c.ewma_g,
                          c.sweeps, c.rho_last, c.identifiable_last ? 1 : 0);
        ++n;
    }
    return n;
}

bool isVarianceFactorLine(const std::string& tag) { return tag == "VF" || tag == "VC"; }

bool varianceFactorMemoryRead(const std::vector<std::string>& f, VarianceFactorMemory& m) {
    FieldReader r(f, 1);
    if (!f.empty() && f[0] == "VF") {
        const long long passes = r.whole();
        const double    first  = r.number();
        if (!r.atEnd() || passes < 0) return false;
        m.census_passes = passes;
        m.first_sweep_s = first;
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

long long varianceFactorMemoryRestore(NetworkRun& run, const VarianceFactorMemory& m) {
    NetworkRunContext& ctx = run.ctx;   // written: the census's phase and the classes' scales
    if (!m.census_passes || !ctx.knobs.redun_census_on) return 0;
    ctx.counters.redun_epochs = *m.census_passes;
    if (!ctx.knobs.vcf_on) return 0;
    ctx.carry.vcf.first_sweep_s = m.first_sweep_s;
    ctx.carry.vcf.classes       = m.classes;
    return static_cast<long long>(m.classes.size());
}

}  // namespace GnssProcessor
