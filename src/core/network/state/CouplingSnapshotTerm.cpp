/**
 * @file CouplingSnapshotTerm.cpp
 * @brief A carried regression term and its warm-resume snapshot record
 *        (network/state/CouplingSnapshotTerm.hpp).
 */

#include "network/state/CouplingSnapshotTerm.hpp"

#include "network/driver/RunTypes.hpp"   // CoupledShared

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

}  // namespace GnssProcessor
