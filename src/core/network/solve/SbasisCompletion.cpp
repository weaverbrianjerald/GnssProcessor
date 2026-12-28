/**
 * @file SbasisCompletion.cpp
 * @brief Stage 7 of the network solve: S-basis completion (SBC) and its
 *        run-end report.
 */

#include "network/solve/SbasisCompletion.hpp"
#include "network/solve/SolveGlue.hpp"   // SolveDatum and the other typed values of the solve
#include "network/runend/RunEnd.hpp"     // NetworkRunEndView (the run-end report)

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // systemOfSat, letterOfSat, constellationKey, SignalId
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ClockAnchor.hpp"   // guarded temporal clock anchor
#include "network/carry/ClockClone.hpp"    // the one-epoch clock clone
#include "network/carry/SharedHistory.hpp" // the shared history
#include "network/solve/DatumGraph.hpp"   // datum graph census: the per-epoch spectral hand-off
#include "network/diag/FrameDiag.hpp"   // networkDatumInfoRatio
#include "network/solve/HandoverStransform.hpp"   // the clock-pivot handover S-transform
#include "network/solve/PhaseDatum.hpp"
#include "network/solve/PivotHandover.hpp"
#include "network/qc/PrefitCensus.hpp"   // networkPrefitSigma0, the census-fed σ̂₀ for the H record
#include "network/qc/Raim.hpp"           // RaimPoolAdmissionTally: the within-epoch pool's admission tally
#include "network/qc/Relevel.hpp"
#include "network/qc/RhsAttrib.hpp"   // flight-recorder trip latch and inline dump
#include "network/qc/RobustStats.hpp"
#include "network/assembly/RowClassify.hpp"   // the row tags' readers: the pools' admission rule
#include "network/solve/Sbasis.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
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
#include "network/carry/DdPriorBuild.hpp"   // the replay's builders

namespace GnssProcessor {

// ---- Solve stages ----
/// The carried shared state mapped into this epoch's columns (zero for the clocks of a constellation whose pivot changed) (Doxygen at the declaration).
Eigen::VectorXd networkSbcContinuityTargets(const NetworkRunContext& ctx, const NetworkEstimator& est,
                                            const std::set<char>& changed_consts) {
    // ---- From the run (no bindings: the parameters are used directly) ----

    // ---- End of the bindings ----
    // Continuity targets: the carried shared state mapped into this epoch's
    // columns.  Phase biases come from pb_level_prev (prev_carry omits them under
    // carry_invariant, the same gap the pin bridge meets); code biases take
    // the time-linked kept-epoch map where it has a value.  At a change of a clock pivot the
    // carried clocks of that constellation stand against the former one, so theirs re-seed at 0.
    const auto former = [&changed_consts](const std::string& sat) { return !sat.empty() && changed_consts.count(sat[0]) > 0; };
    Eigen::VectorXd sbc_x_prev = Eigen::VectorXd::Zero(est.numShared());
    for (const auto& cp : ctx.carry.prev_carry) {
        try {
            switch (cp.kind) {
            case SharedParamKind::Clock:
                if (!former(cp.sat)) sbc_x_prev(est.clockColumn(cp.sat)) = cp.value;
                break;
            case SharedParamKind::CodeBias:
                sbc_x_prev(est.codeBiasColumn(cp.sat, cp.signal)) = cp.value; break;
            case SharedParamKind::PhaseBias:
                sbc_x_prev(est.phaseBiasColumn(cp.sat, cp.signal)) = cp.value; break;
            case SharedParamKind::VtecSh:
                sbc_x_prev(est.vtecCoeffColumn(cp.sh_n, cp.sh_m, cp.sh_trig,
                                               cp.sh_layer)) = cp.value; break;
            }
        } catch (...) { /* departed key: no target */ }
    }
    // A clock pivot is pinned and not carried: its target is the value it is pinned at, which a step of
    // its clock can have moved from 0.
    if (ctx.knobs.cta_step_move)
        net::forEach(ctx.entities.constellations, &net::ConstellationState::cxu_pivot,
                     [&](System, const std::pair<std::string, double>& pinned) {
            if (former(pinned.first)) return;
            try { sbc_x_prev(est.clockColumn(pinned.first)) = pinned.second; } catch (...) {}
        });
    net::forEach(ctx.entities.sat_signals, &net::SatSignalState::pb_level_prev,
                 [&](const SatSignalId& id, double v) {
        if (id.sat == SatId{} || id.signal == SignalId{} || !std::isfinite(v)) return;
        try {
            sbc_x_prev(est.phaseBiasColumn(net::satKey(id.sat), net::signalKey(id.signal))) = v;
        } catch (...) {}
    });
    net::forEach(ctx.entities.constellations, &net::ConstellationState::channels,
                 &net::ChannelState::code_bias_prev,
                 [&](System, const std::string& sig, const std::map<std::string, double>& sats) {
                     for (const auto& [sat, v] : sats) {
                         if (!std::isfinite(v)) continue;
                         try { sbc_x_prev(est.codeBiasColumn(sat, sig)) = v; } catch (...) {}
                     }
                 });
    return sbc_x_prev;
}

/// S-basis completion: each separated extra near-null direction held at its carried level (Doxygen at the declaration).
void networkSbasisCompletion(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                             EpochWorkspace& ws) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    const bool   within_epoch_armed = ctx.knobs.within_epoch_armed;   // network.raim_within_epoch
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };
    auto& cap_sbc_H = ws.cap_sbc_H;
    auto& cap_sbc_z = ws.cap_sbc_z;
    const NetworkSbasis::Plan& plan = datum.plan;
    NetworkSbasis sb;
    // ---- End of the bindings ----
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    // --- S-basis completion, SBC (network.sbasis_complete) -------------------
    // The declared dimension counts only the structural gauges (the per-constellation
    // clock in pin mode); a realized epoch can carry more.  Measured on GPS+Galileo:
    // per-satellite channel-family phase-bias↔iono trade directions (eigenvector
    // ∝ μ_σ over one Q/X receiver family's PB columns) that only the SH prior resists
    // once that family's code support thins.  Derive the realized dimension from the
    // same matrix state the gate inspects, and constrain each extra direction along
    // its own eigenvector at its carried level, so the unobservable combination holds
    // instead of stepping (engage edge) and the data re-determine it from the held
    // level when observability returns (release edge); both edges are evented.
    // A refusal (cap, marginal weight) folds nothing and falls through to the unchanged
    // gate, which withholds; the armed backstop stays in force.
    if (ctx.knobs.sbasis_complete_on) {
        Eigen::VectorXd sbc_x_prev = networkSbcContinuityTargets(ctx, est, datum.changed_consts);
        // With clock clones registered, the completion judges the border with the
        // clones marginalized (network/carry/ClockClone); the non-clone columns keep their
        // indices, so the targets are the leading part and the rows are padded below.  Off,
        // the view is not formed and the estimator's own reduced normals are used.
        Eigen::MatrixXd ccl_sbc_N;
        const bool ccl_sbc = networkClockCloneGateView(ctx, est, ccl_sbc_N);
        if (ccl_sbc) sbc_x_prev.conservativeResize(ccl_sbc_N.rows());
        const Eigen::MatrixXd* sbc_N = ccl_sbc ? &ccl_sbc_N : &est.reducedSharedNormals();
        const bool values_first = run.config.getNetworkConfig().sbasis_values_first;
        auto sbc = sb.completeSbasisDimension(
            *sbc_N, plan.declared_dimension, est.rankGateTol(), sbc_x_prev,
            [&est](Eigen::Index c) { return est.sharedColumnLabel(c); },
            ctx.knobs.sbasis_complete_max, values_first);
        if (values_first) ++(sbc.vectors_computed ? ctx.counters.n_sbc_vectors : ctx.counters.n_sbc_values_only);
        // Returned only on an epoch with nothing to fold, so the gate judges this same matrix.
        if (!ccl_sbc) ws.sbc_spectrum = std::move(sbc.eigenvalues);
        networkDatumGraphSpectralHandoff(ctx, sbc, plan);
        // A per-direction skip (a direction not separated from the declared-gauge
        // cluster: an orphaned exact gauge) does not end the epoch:
        // the separated extras still fold below, the gate then throws by exactly
        // n_skipped, and the drop-and-heal works on that remainder.  Skips are
        // counted per direction and each one is evented, so none goes unreported.
        if (sbc.n_skipped > 0) {
            ctx.counters.n_sbc_degenerate += static_cast<std::size_t>(sbc.n_skipped);
            log->debug("Network (SBC): TOW {:.1f} skipped {} unseparated extra "
                       "direction(s) (machine-zero orphan class — left to the "
                       "drop-and-heal); {} separated extra(s) proceed.",
                       se.time.tow, sbc.n_skipped, sbc.n_extra);
            // One attributed event per skipped direction: a skipped orphan that then
            // withholds the epoch must name its own columns, or the withhold cannot be
            // diagnosed from the trace.  The heal does not see this class (no PB span
            // ≥ 0.3), so this event is its only attribution.
            for (const auto& d : sbc.skipped)
                emitEvent("GATE", "sbc_skip",
                          d.sats.size() == 1 ? *d.sats.begin() : std::string{}, "",
                          d.ev, d.top_span, "leave_to_heal", d.detail);
        }
        if (sbc.capped || sbc.weight_marginal) {
            const char* why = sbc.capped ? "cap" : "weight";
            if (sbc.capped)          ++ctx.counters.n_sbc_capped;
            if (sbc.weight_marginal) ++ctx.counters.n_sbc_weight_marginal;
            log->warn("Network (SBC): TOW {:.1f} completion REFUSED ({}) — observed {} "
                      "vs declared {}; nothing folded, the gate decides the epoch.",
                      se.time.tow, why, sbc.observed, plan.declared_dimension);
            emitEvent("GATE", "sbc_refuse", "", "",
                      static_cast<double>(sbc.observed),
                      static_cast<double>(plan.declared_dimension), why, "");
            // The active set is left unchanged on purpose: nothing was constrained and
            // the epoch is headed for a withhold, so a release edge here would report a
            // re-coupling that did not happen.
        } else if (sbc.n_extra > 0) {
            // Rows formed over the clone-free view take zero clone columns (off, the
            // completion's own rows, value for value).
            const Eigen::MatrixXd sbc_H =
                ccl_sbc ? networkClockClonePadRows(sbc.H, est.numShared()) : sbc.H;
            est.contributionKind(ContributionKind::SbasisCompletion);
            est.addSharedConstraintRows(sbc_H, sbc.z,
                                        NetworkSbasis::kSbasisCompleteWeight);
            if (within_epoch_armed) {   // RAIM-replay capture (EpochWorkspace contract)
                cap_sbc_H = sbc_H;
                cap_sbc_z = sbc.z;
            }
            ++ctx.counters.n_sbc_epochs;
            ctx.counters.n_sbc_dirs += static_cast<std::size_t>(sbc.n_extra);
            ctx.counters.sbc_max_dirs = std::max(ctx.counters.sbc_max_dirs, sbc.n_extra);
            std::set<std::string> now_active;
            for (const auto& d : sbc.dirs) {
                now_active.insert(d.sats.begin(), d.sats.end());
                emitEvent("GATE", "sbc_engage",
                          d.sats.size() == 1 ? *d.sats.begin() : std::string{}, "",
                          d.ev, d.top_span, "gauge_row",
                          fmt::format("{};target={:.4f}", d.detail, d.target));
            }
            // Release edge (re-coupling): a satellite constrained last
            // epoch and in no direction now has been re-observed, and the data take
            // over from the held level.
            for (const auto& s : net::satSet(ctx.entities.sats, &net::SatelliteState::sbc_active))
                if (!now_active.count(s)) {
                    ++ctx.counters.n_sbc_release;
                    emitEvent("GATE", "sbc_release", s, "", std::nullopt, std::nullopt,
                              "reobserved", "held combination re-determined by data");
                }
            net::assignSatFlags(entities, &net::SatelliteState::sbc_active, now_active);
            if (ctx.counters.n_sbc_epochs == 1)
                log->info("Network (SBC): first completion at TOW {:.1f} — realized "
                          "S-basis dimension {} vs declared {}; {} extra direction(s) "
                          "constrained along their eigenvectors at the carried level "
                          "(events: sbc_engage/sbc_release, tier GATE).",
                          se.time.tow, sbc.observed, plan.declared_dimension,
                          sbc.n_extra);
            else
                log->debug("Network (SBC): TOW {:.1f} constrained {} extra "
                           "direction(s) (realized dim {} vs declared {}).",
                           se.time.tow, sbc.n_extra, sbc.observed,
                           plan.declared_dimension);
        } else if (net::present(ctx.entities.sats, &net::SatelliteState::sbc_active) > 0) {
            // Clean epoch (no extras): every satellite constrained on an earlier epoch
            // has been re-observed, so emit its release and clear the set.
            for (const auto& s : net::satSet(ctx.entities.sats, &net::SatelliteState::sbc_active)) {
                ++ctx.counters.n_sbc_release;
                emitEvent("GATE", "sbc_release", s, "", std::nullopt, std::nullopt,
                          "reobserved", "held combination re-determined by data");
            }
            net::assignSatFlags(entities, &net::SatelliteState::sbc_active, {});
        }
    }
}
// ---- End of the solve stages ----

// ---- Run-end report ----

// Run-end report: S-basis completion (SBC).
int networkSbasisCompletionRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // SBC (network.sbasis_complete) run-end telemetry.  An armed completion that never
    // fired on a multi-constellation run means either that the deficiency it targets
    // never occurred (fine) or that the block is miswired.  The observed-count envelope (in the
    // warning below, and in the gate's own line when its tolerance is not the default) separates
    // the two: a max above the declared dimension with n_sbc_epochs == 0 is the miswire.
    // Refusals are counted per cause because each needs a different fix.
    if (!ctx.knobs.sbasis_complete_on) return 0;
    if (v.config.getNetworkConfig().sbasis_values_first)
        log->info("Network (SBC): eigenvalues first: {} epoch(s) decided on the eigenvalues alone, "
                  "{} computed the eigenvectors; {} rank gate evaluation(s) read those eigenvalues",
                  ctx.counters.n_sbc_values_only, ctx.counters.n_sbc_vectors,
                  ctx.counters.n_gate_known_spectrum);
    log->info("Network (SBC): S-basis completion constrained {} extra near-null "
              "direction(s) on {} epoch(s) (max {}/epoch); {} release edge(s) "
              "(satellite re-observed); {} unseparated direction(s) skipped to "
              "the drop-and-heal (machine-zero orphan class).  Refused: {} "
              "capped (> {} dirs — pathological epoch or rank_gate_tol counting "
              "real directions), {} weight-marginal (K2).  Per-direction "
              "attribution: network_events.csv tier GATE, events "
              "sbc_engage/sbc_release/sbc_skip/sbc_refuse (network.trace_events).",
              ctx.counters.n_sbc_dirs, ctx.counters.n_sbc_epochs,
              ctx.counters.sbc_max_dirs, ctx.counters.n_sbc_release,
              ctx.counters.n_sbc_degenerate,
              ctx.counters.n_sbc_capped, ctx.knobs.sbasis_complete_max,
              ctx.counters.n_sbc_weight_marginal);
    if (ctx.counters.n_sbc_epochs == 0 && ctx.counters.nullspace_obs_max
                                              > ctx.counters.nullspace_obs_min)
        log->warn("Network (SBC): ARMED but never fired while the observed "
                  "near-null count moved ({}..{}) — if the max exceeds the "
                  "declared dimension the completion is being bypassed "
                  "(miswire), not idle.",
                  ctx.counters.nullspace_obs_min,
                  ctx.counters.nullspace_obs_max);
    return 0;
}

} // namespace GnssProcessor
