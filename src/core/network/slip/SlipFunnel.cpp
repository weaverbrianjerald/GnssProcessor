/**
 * @file SlipFunnel.cpp
 * @brief The slip funnel's two driver-side drains: its opening and the raw subset's union
 *        (the type and its producers and readers: network/slip/SlipFunnel.hpp).
 *
 * The bodies below the "From ..." preambles were cut from Application::networkProcessEpoch_ (main 7141240) by
 * scripts/nom_ep2_cut.py and have changed since (scripts/nom_ep2_verify.py checks the commit of the
 * cut only).
 */
#include "network/slip/SlipFunnel.hpp"

#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/state/RunContext.hpp"   // ctx.knobs, ctx.carry

#include <set>
#include <string>
#include <utility>

namespace GnssProcessor {

void networkSlipFunnelOpen(NetworkRun& run, const NetworkEpoch& ep, NetworkSlipFunnel& funnel, EpochEvents& events) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const bool carry_innov_gate = ctx.knobs.carry_innov_gate;
    auto& carry_innov_pending = ctx.carry.carry_innov_pending;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = funnel.carry_slipped_ambs;  // written
    EpochEvents::Slip& slip_ev = events.slip;   // written
    // ---- End of the bindings ----
    // This epoch's slip event feed for the DD invariant carry: the (app station index,
    // ambiguity key) pairs this epoch's producers flagged (listed in network/slip/SlipFunnel.hpp).  It is filled
    // at the detection site (PASS A's responses and the two assembly stages after them) rather than read from
    // pending-reseed at fold time, because PASS-B networkBirthLocalStates re-seeds
    // and clears the pending-reseed flag before networkBuildCarryDdPriors runs (the flag is a
    // one-shot the assembly consumes).  It is recorded regardless of carry_warm (the
    // detectors run cold, and the DD carry is live from epoch 1), so the carry is
    // slip-protected through the whole warmup and not only after the SH field's
    // convergence gate releases.  carry_invariant only.
    // The innovation gate's flags from the previous epoch seed this epoch's slip set (a
    // fine slip caught after last epoch's solve re-taps its arc fresh here, via the same
    // C3c membership-exclusion path the coarse detectors feed).  One-shot: consumed now.
    if (carry_innov_gate && !carry_innov_pending.empty()) {
        carry_slipped_ambs.insert(carry_innov_pending.begin(), carry_innov_pending.end());
        carry_innov_pending.clear();
    }
    // Retap-only drain (D5 v4, network.carry_invariant_innov_retap_only): the
    // corroborated-flat subset of those flags is drained in lockstep.  It is a strict
    // subset of what just went into the funnel (the entries stay in the funnel and
    // every side consumer is untouched), and it names the arcs whose raw MW/GF level
    // was measured and did not step, that is, the arcs with no integer jump for a
    // refloat to complete.  networkBuildCarryDdPriors spares exactly those from the
    // A_old membership exclusion, so a DD the gate re-tapped in-epoch keeps its history
    // instead of being reborn from a diffuse prior every epoch.  The epoch's set starts
    // empty, so a disarmed run cannot inherit a stale set.
    if (!ctx.carry.carry_innov_pending_flat.empty()) {
        slip_ev.carry_innov_flat_now.swap(ctx.carry.carry_innov_pending_flat);
        ctx.carry.carry_innov_pending_flat.clear();
    }
}

void networkSlipFunnelUnionRaw(NetworkRun& run, const NetworkEpoch& ep, NetworkSlipFunnel& funnel) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = funnel.carry_slipped_ambs;  // written
    const std::set<std::pair<int, std::string>>& carry_slipped_raw = funnel.carry_slipped_raw;
    // ---- End of the bindings ----
    // The union preserves the funnel's previous contents: the PASS-A drains in
    // SlipQc.cpp only insert, so routing their writes through
    // carry_slipped_raw changes nothing downstream.
    carry_slipped_ambs.insert(carry_slipped_raw.begin(), carry_slipped_raw.end());
}

} // namespace GnssProcessor
