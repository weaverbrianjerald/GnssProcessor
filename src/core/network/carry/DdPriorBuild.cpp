/**
 * @file DdPriorBuild.cpp
 * @brief Implementation of the network DD-prior build steps (see the header banner).
 */

#include "network/carry/DdPriorBuild.hpp"

#include "network/state/RunContext.hpp"          // ctx.carry / ctx.counters / ctx.knobs
#include "config/GnssConfig.hpp"              // config_.getNetworkConfig()
#include "config/NetworkConfigTypes.hpp"
#include "common/GnssIdentity.hpp"            // SatId
#include "network/solve/NormalEquations.hpp"  // DdPriorBlock
#include "network/state/StationParams.hpp"   // the station's parameter set, keyText

#include <Eigen/Dense>

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

void networkBuildCarryDdPriors(NetworkRun& run, const NetworkEpoch& ep, EpochDdBuild& dd_build) {
    // ---- From the run and the epoch. Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkInvariantCarryDriver& carry_driver = run.engines.carry_driver;
    NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::set<std::string>& shared_phase_keys = ep.pass_a.shared_phase_keys;
    std::map<int, std::map<ArcKey, std::string>>& carry_arc_amb_key = dd_build.carry_arc_amb_key;  // written
    const std::set<std::pair<int, std::string>>& carry_slipped_ambs = ep.funnel.carry_slipped_ambs;
    const std::set<std::pair<int, std::string>>& carry_slipped_raw = ep.funnel.carry_slipped_raw;
    const WithinEpochCulprits& we_culprits = ep.ws.we_culprits;
    const std::set<std::pair<int, std::string>>& carry_innov_flat_now = ep.events.slip.carry_innov_flat_now;
    // ---- End of the bindings ----
    // --- Knobs, counters and entity tables the body reads. ---
    const bool carry_innov_gate = ctx.knobs.carry_innov_gate;
    auto& carry_glonass_warned = ctx.counters.carry_glonass_warned;
    net::ConstellationTable& cons_rows = ctx.entities.constellations;   // the carry group ids
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    const bool carry_invariant = ctx.knobs.carry_invariant;
    // Keep a funnel entry made only by the innovation gate out of the carry-membership
    // exclusion (see ambSlipped below).  The loader already forces the knob false
    // without carry_innov_gate; the && also covers a context not built by the loader.
    const bool retap_only =
        carry_innov_gate && config_.networkCarryInvariantInnovRetapOnly();

    if (!carry_invariant) return;
    // The reader's end of the culprit hand-off: a rebuild that reads a culprit
    // satellite or arc is a within-epoch re-solve's, and what it withholds is counted here, where the
    // withhold takes effect.  The arc ambiguities it marks slipped for a culprit (and not for
    // the slip funnel) are collected in a set, so each counts once per rebuild however often
    // ambSlipped below is asked about it; they are added after the station loop.  Every arc
    // of the carry graph is asked, tree edges (which carry no DD) and arcs born this epoch
    // included, so the count bounds the carried DDs withheld from above.
    const bool culprits_read = we_culprits.namesAmbiguities();
    std::set<std::pair<int, std::string>> culprit_marked;   // (station, ambiguity key)
    if (culprits_read) {
        auto& wcf = ctx.counters.we_culprit_withhold;
        ++wcf.rebuilds;
        wcf.sats += static_cast<long long>(we_culprits.sats.size());
        wcf.arcs += static_cast<long long>(we_culprits.arcCount());
    }
    constexpr int kSatBase = 1000000;   // satellite vertices sit above every receiver index
    std::map<int, NetworkInvariantCarryDriver::GroupInput> groups;
    if (carry_innov_gate) carry_arc_amb_key.clear();   // rebuilt with this call's arcs

    // The carry driver needs this arc's ambiguity linearization value when the
    // linearization-frame carry is armed: it stores Σ c·x_lin per chord.  Nothing else
    // reads it.
    const bool carry_lin_needed = config_.getNetworkConfig().state_snapshot_carry_lin;
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const auto& h2l = asm_res[i].h2local;
        const StationParams& params = stations[i].params;
        for (const auto& [arc, sidx] : params.amb) {
            const LocalSlot& slot = slotAt(params, sidx);
            const std::string sat    = net::satKey(arc.sat);
            const std::string signal = net::signalKey(arc.signal);
            const std::string key    = keyText(slot.ref);
            const System sys = arc.sat.sys;
            if (sys == System::GLONASS) {   // GLONASS FDMA: no common-λ integer DD
                if (!carry_glonass_warned) {
                    log->warn("Network[invariant carry]: GLONASS ambiguities are EXCLUDED from the "
                              "invariant carry (FDMA — no common wavelength for an integer "
                              "DD; IE-FDMA is a v2 item).  They keep their legacy treatment.");
                    carry_glonass_warned = true;
                }
                continue;
            }
            // The satellite phase-bias key is per satellite ("<sat>|<sig>|PB"), not the
            // per-system receiver-bias key.  Only ambiguities backing an ungated shared
            // phase bias (a vertex of the eq34 graph) become DD arcs.
            const std::string pbkey = keyText(satPhaseBiasRef(arc.sat, arc.signal));
            if (!shared_phase_keys.count(pbkey)) continue;   // not an eq34 arc (gated/legacy lump)
            const auto hit = h2l.find(sidx);
            if (hit == h2l.end() || hit->second < 0) continue;   // unresolvable ⇒ chord refloats
            // Slip feed: an entry in the slip funnel carry_slipped_ambs (a PASS-A
            // detection by MW wide-lane / LLI / IF-phase, recorded at the detector so the
            // PASS-B pending-reseed clear cannot hide it, or another funnel source) or a
            // within-epoch RAIM culprit invalidates this arc's carried DD.  The arc
            // is then re-tapped fresh this epoch instead of folding a stiff pre-slip prior.
            auto ambSlipped = [&](const std::string& amb_key) -> bool {
                const std::pair<int, std::string> sk{static_cast<int>(i), amb_key};
                bool funnel_spared = false;   // a funnel entry the retap-only exception spared
                if (carry_slipped_ambs.count(sk)) {
                    // Retap-only exception (network.carry_invariant_innov_retap_only).
                    // A funnel entry made by an innovation-gate flag, on an arc whose raw
                    // observables were measured as continuous, has no integer jump behind
                    // it, and the flag has already had its effect: installPosterior
                    // re-tapped the chord in-epoch at the previous epoch (mean ẑ+v,
                    // variance σ̂₀²·Cov(v)_ii, cross terms zeroed).  Excluding the arc from
                    // A_old here would discard that reset and refloat the DD from a diffuse
                    // prior.  Under a stable tree a chord arc lies in exactly one
                    // fundamental cycle, its own, so the exclusion protects no
                    // other carried DD; on this population it only shortens chord
                    // lifetimes and inflates dd_sigma_cyc.
                    //
                    // The refloat is kept for real slips, where it completes the reset.
                    // Membership in the flat set therefore requires
                    // positive evidence of continuity (measured and flat at flag time), and
                    // this test also re-checks the current epoch's raw funnel: a detector
                    // that fired since still excludes the arc.  Stepped and unmeasurable
                    // arcs are never in the set.
                    //
                    // The funnel entry itself is unchanged either way: anchor hygiene and
                    // the gap response read the same union.
                    if (!(retap_only && carry_innov_flat_now.count(sk)
                          && !carry_slipped_raw.count(sk)))
                        return true;
                    funnel_spared = true;
                }
                if (we_culprits.names(static_cast<int>(i), sat)) {
                    culprit_marked.insert(sk);
                    return true;
                }
                // The suppressed kill is counted only where the arc survives: on a within-epoch
                // re-solve a culprit kills a spared arc anyway, and that arc is
                // counted in we_culprit_withhold.ambs, not here.
                if (funnel_spared) ++ctx.counters.carry_innov_kill_suppressed;
                return false;
            };
            int& sv = net::putSat(entities, sat, &net::SatelliteState::carry_vertex);
            if (sv == 0)
                sv = kSatBase + static_cast<int>(net::present(ctx.entities.sats,
                                                              &net::SatelliteState::carry_vertex));

            int& gk = net::put(cons_rows, sys, &net::ConstellationState::channels, signal,
                               &net::ChannelState::group_id);
            if (gk == 0)
                gk = static_cast<int>(net::present(cons_rows, &net::ConstellationState::channels,
                                                   &net::ChannelState::group_id));
            NetworkInvariantCarryDriver::ArcInput a;
            a.rx_vertex   = static_cast<int>(i);
            a.sat_vertex  = sv;
            a.tree_edge   = stations[i].pinned_amb_targets.count(key) != 0;
            a.est_station = est_index_of[i];
            a.local_col   = static_cast<int>(hit->second);
            a.slipped     = ambSlipped(key);
            if (carry_lin_needed) a.x_lin = slot.x_lin;
            groups[gk].key = gk;
            groups[gk].arcs.push_back(a);
            // Record arcs for the innovation-flag reverse lookup.  Only chords can be
            // flagged, since tree edges carry no DD; tree edges are recorded too, which
            // has no effect.
            if (carry_innov_gate)
                carry_arc_amb_key[gk][ArcKey(static_cast<int>(i), sv)] = key;
        }
    }
    if (culprits_read)   // the reader's ambiguity count, once per ambiguity
        ctx.counters.we_culprit_withhold.ambs += static_cast<long long>(culprit_marked.size());
    std::vector<NetworkInvariantCarryDriver::GroupInput> glist;
    glist.reserve(groups.size());
    for (auto& [k, g] : groups) glist.push_back(std::move(g));
    auto blocks = carry_driver.buildDdPriors(glist);
    est.contributionKind(ContributionKind::DdPriorBlock);
    est.setDdPriors(std::move(blocks));
}

// ---- The DD carry's z-store predict ----
void networkCarryDriverBeginEpoch(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch. Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const bool carry_invariant         = ctx.knobs.carry_invariant;
    NetworkInvariantCarryDriver& carry_driver = run.engines.carry_driver;
    auto& carry_prev_tow = ctx.carry.carry_prev_tow;
    const SyncedEpoch& se = ep.se;
    // ---- End of the bindings ----
    if (carry_invariant) {
        // The z-store predict (q_z·Δt on the carried DD covariance) runs once per
        // epoch; the build and fold may re-run on the RAIM re-solve.  The call also takes the
        // epoch time (σ̂₀² reporting bucket) and a clean flag, always clean here: under
        // carry_invariant the eq34 datum re-realizes freely, so there is no re-level
        // burst to gate, and the robust geometric mean absorbs the event tail on its own.
        const double dt = std::isfinite(carry_prev_tow) ? (se.time.tow - carry_prev_tow) : 0.0;
        carry_driver.beginEpoch(dt > 0.0 ? dt : 0.0, se.time.tow, /*clean=*/true);
    }
}

} // namespace GnssProcessor
