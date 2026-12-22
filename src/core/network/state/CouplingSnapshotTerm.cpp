/**
 * @file CouplingSnapshotTerm.cpp
 * @brief A carried regression term and its warm-resume snapshot record
 *        (network/state/CouplingSnapshotTerm.hpp).
 */

#include "network/state/CouplingSnapshotTerm.hpp"

#include "network/carry/CouplingExact.hpp"   // carriedIdCounted
#include "network/driver/RunTypes.hpp"         // CoupledShared

#include <cmath>

namespace GnssProcessor {

NetworkStateSnapshot::CouplingCol couplingSnapshotCol(const CoupledShared& cs) {
    NetworkStateSnapshot::CouplingCol q;
    q.kind     = static_cast<int>(cs.kind);
    q.sat      = cs.id.satText();      // the renderings: the texts, byte for byte
    q.signal   = cs.id.signalText();
    q.sh_n     = cs.n;
    q.sh_m     = cs.m;
    q.sh_trig  = static_cast<int>(cs.trig);
    q.sh_layer = cs.sh_layer;           // own field, not the D-record "L1" tag
    q.s_prev   = cs.s_prev;
    q.p_prev   = cs.p_prev;
    return q;
}

CoupledShared coupledSharedFromSnapshot(const NetworkStateSnapshot::CouplingCol& q, double coeff,
                                        CouplingExactRunCounters& c, spdlog::logger* log) {
    CoupledShared cs;
    cs.kind     = static_cast<SharedParamKind>(q.kind);
    cs.id       = carriedIdCounted(cs.kind, q.sat, q.signal, c, log);
    cs.n        = q.sh_n;
    cs.m        = q.sh_m;
    cs.trig     = static_cast<char>(q.sh_trig);
    cs.sh_layer = q.sh_layer;   // a layer-1 SH coeff must not resolve to the layer-0 column
    cs.coeff    = coeff;
    cs.s_prev   = q.s_prev;
    cs.p_prev   = q.p_prev;
    return cs;
}

bool couplingSnapshotPack(const std::vector<CoupledShared>& cpl, CouplingSnapshotDict& dict,
                          std::vector<NetworkStateSnapshot::CouplingCol>& cols,
                          std::vector<std::pair<int, double>>& ents) {
    // The value pair is part of the dictionary key, not only the payload, because
    // networkHarvestCouplingRow assigns cs.s_prev = x_s(j) and cs.p_prev = cov_df(j,j) from the
    // shared column alone (network/carry/LocalCarryHarvest.cpp): rows of
    // one harvest epoch agree, but a station whose harvest failed hits `continue`
    // before the stash and keeps an older coupling, so a file can hold L rows with an
    // older last_seen_s.  An identity-only hoist would restore those rows against the
    // wrong frame.
    //
    // Row atomicity: a row is written whole or not at all.  A truncated
    // coefficient vector loses the exact gauge identity Mᵀg_s = −g_r(c); every
    // coupling row then observes the clock gauge, and the null-space rank gate withholds
    // each epoch that carries rows, which is worse than the diagonal degrade an empty
    // vector already gives.  fmt writes "nan"/"inf", and the parser's strtod would
    // accept and consume them, so the finite screen here is required, not a second
    // guard.
    const auto keyOf = [](const CoupledShared& cs) {
        return CouplingSnapshotKey{static_cast<int>(cs.kind), cs.id.satText(), cs.id.signalText(),
                                   cs.n, cs.m, static_cast<int>(cs.trig), cs.sh_layer,
                                   cs.s_prev, cs.p_prev};
    };
    ents.clear();
    // Screen the whole row before hoisting anything.  Returning from inside the
    // build loop below would leave the columns already pushed for terms 0..k-1
    // in snap.coupling_dict as orphan QS records that no QL/QZ line references:
    // they inflate snap_cpl_dict_last (the '{}-column dictionary' the run-end
    // line prints), and if every row drops, hasCouplingState() stays true and a
    // v3 header is written for a file with a dictionary and zero rows, a shape
    // the format description rules out.  Row atomicity covers the
    // dictionary half as well.
    for (const CoupledShared& cs : cpl)
        if (!std::isfinite(cs.coeff) || !std::isfinite(cs.s_prev)
            || !std::isfinite(cs.p_prev) || cs.p_prev < 0.0)
            return false;               // omit the whole row, never part of it
    ents.reserve(cpl.size());
    for (const CoupledShared& cs : cpl) {
        const CouplingSnapshotKey k = keyOf(cs);
        auto it = dict.id_of.find(k);
        if (it == dict.id_of.end()) {
            // The record renders the term's identity: the texts, byte for byte.
            NetworkStateSnapshot::CouplingCol q = couplingSnapshotCol(cs);
            it = dict.id_of.emplace(
                     k, static_cast<int>(cols.size())).first;
            cols.push_back(std::move(q));
        }
        ents.emplace_back(it->second, cs.coeff);   // harvest order preserved
    }
    return !ents.empty();
}

}  // namespace GnssProcessor
