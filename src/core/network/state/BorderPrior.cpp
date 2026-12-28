/**
 * @file BorderPrior.cpp
 * @brief @internal The priors folded on the shared (border) columns of the solve, and the
 *        inputs of the exact coupling update, which shares the D2 fold's per-key decision.
 *
 * Folded by networkSolveGlue (network/solve/SolveGlue.cpp) before the null-space rank gate:
 *   networkInjectShVtecPrior      the SH-VTEC prior (Kaula bound and temporal random walk);
 *   networkInjectPinBridgePrior   the eq34 pin-bridge rows.
 * Folded by networkSolveGlue after the gate:
 *   networkInjectD2CarryPrior     the border carry fold (D2 diagonal or C1 dense), with
 *                                 its file-local READMIT helper readmitNoteSeed;
 *   networkInjectClockOscPrior    the two-state clock-model prior.
 * Called by the driver (network/driver/ApplicationNetworkEpoch.cpp) before PASS B:
 *   networkCouplingExactPrepare   the exact coupling update's inputs, built from
 *                                 the stash the D2 fold reads and the fold's own per-key
 *                                 decision.
 * File order: SH-VTEC, pin bridge, readmitNoteSeed, D2, coupling preparation, clock
 * model.  The stash the D2 fold reads is written by networkStashCarry
 * (BorderStash.cpp).
 *
 * networkInjectShVtecPrior and networkInjectClockOscPrior open
 * with an alias block (decomposition INC-4) that binds the
 * driver's former local names to members of the context, so the relocated code keeps those
 * names.
 *
 * networkInjectD2CarryPrior is a short ordered list of the stages of the fold, each a function of the
 * file-local namespace below (the d2 prefix): begin the epoch, fold the diagonal branch or the dense
 * branch (select the keys, count the exact update's re-expressed keys, build the effective
 * covariance, fold, fold the leftovers), end the epoch.  The stages share one scope, D2FoldEpoch, and
 * the dense branch's working set is D2DenseSet.  networkCouplingExactPrepare is the same: one stage
 * per step of building the exact update's inputs (the cxu prefix), called in order.  Order dependencies
 * of the fold: the epoch's begin stage sets the clocks the per-key read uses; the per-key read
 * (d2FoldKey) writes the re-expressed flag that the end stage reads; the dense branch's selection
 * runs before the count, the covariance and the fold, and the leftovers fold last because a failed
 * dense fold appends to them.
 *
 * One of the seven files that define the network run context's functions: they were split
 * out of the former app/NetworkRunContext.cpp by concern, each body
 * unchanged.  The declarations, each naming its file, and the map of the seven files are
 * in include/network/state/RunContext.hpp.
 */

#include "network/state/RunContext.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "common/GnssIdentity.hpp"         // systemOfSat, letterOfSat
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "network/solve/ClockAnchor.hpp"      // guarded temporal clock anchor
#include "network/state/CarryDisposition.hpp" // the decided-once fold disposition
#include "network/solve/PivotHandover.hpp"   // datumChangeAffectsKey (handover scope predicate)
#include "math/TimeUtils.hpp"                // TimeUtils::continuousGpsSeconds

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <optional>
#include <set>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

void networkInjectShVtecPrior(NetworkRunContext& ctx, EpochWorkspace& ws,
                              const GnssConfig& config_, NetworkEstimator& est,
                              const SphericalHarmonicIonosphere* sh_model,
                              const SphericalHarmonicIonosphere* sh_model2,
                              bool datum_changed, double dt, bool within_epoch_armed) {
    // Alias block (INC-4): the relocated body reads the former runNetwork() locals under
    // their original names.
    const GlobalVtecShConfig& shc = config_.getGlobalVtecShConfig();
    auto& prev_carry = ctx.carry.prev_carry;
    auto& cap_priors = ws.cap_priors;

    // --- SH-VTEC prior (Kaula + temporal), folded before the gate -----------
    // The SH coefficients are shared columns in the reduced normals.  Without a bound
    // on each one, a coefficient whose IPP support has rotated over an ocean or polar
    // gap is near-null and trips the all-or-nothing rank gate.  A degree-dependent
    // Kaula prior (σ_n = kaula_scale/n; a₀₀ gets a loose climatology prior, so the mean
    // VTEC stays data-determined and is not clamped to an external value) keeps every
    // coefficient PSD-bounded, so declared_dimension stays = #constellations regardless
    // of coverage.  The same prior carries the field forward in time as a bounded
    // random walk (anchor the previous estimate, inflate by the per-degree q, never
    // exceed the Kaula bound).  It is folded through addSharedPrior before the gate, so
    // the gate sees the regularized SH block; the clock/bias D2 carry-forward, by
    // contrast, stays after the gate, because it would otherwise fill the clock gauge
    // that the datum pins.
    if (config_.estimateNetworkIonoSh() && sh_model && est.numShared() > 0) {
        std::map<std::tuple<int, int, int, char>, const CarryPrior*> sh_carry;
        // Scope decision (RTA-2): the SH-VTEC carry skip stays global, on purpose, even
        // under network.scoped_handover_response.  The SH coefficients are shared
        // columns without a constellation, so no scoped subset exists for them; and
        // although the pure clock-gauge S-transform leaves the iono columns invariant in
        // exact arithmetic, the carried SH posterior was estimated jointly with the
        // old-datum clock/bias states.  The conservative response is therefore kept: on
        // any datum change the random-walk-toward-previous term is dropped for one epoch
        // and the coefficients fall back to the always-on Kaula climatology anchor below
        // (still PSD-bounded and gate-safe), a small, bounded cost that avoids scoping a
        // column that belongs to no constellation.
        if (!datum_changed)
            for (const CarryPrior& cp : prev_carry)
                if (cp.kind == SharedParamKind::VtecSh)
                    sh_carry.emplace(
                        std::make_tuple(cp.sh_layer, cp.sh_n, cp.sh_m, cp.sh_trig), &cp);
        // The carried SH entries this datum change leaves unfolded this
        // epoch (key-epochs; a skipped epoch keeps them for the next).
        if (datum_changed) {
            long long prm_n_sh = 0;
            for (const CarryPrior& cp : prev_carry)
                if (cp.kind == SharedParamKind::VtecSh) ++prm_n_sh;
            prmRespond(ctx.counters.prm_resp, ResponseSite::ShRetire, prm_n_sh);
        }

        // Dual-layer (Iono-2): the same mean-reverting prior recipe per shell, with a
        // per-layer Kaula scale, q and a₀₀ anchor.  The layer-2 a₀₀ anchor is tight on
        // purpose: the inter-layer split of the mean VTEC is nearly null from
        // ground-only geometry (only the mapping-function difference of the two shell
        // heights observes it), while the total mean stays data-determined through
        // layer 1's loose anchor.
        std::vector<NetworkEstimator::SharedPrior> sh_priors;
        for (const ShLayer& lay :
             shLayers(shc, sh_model, sh_model2)) {
            sh_priors.reserve(sh_priors.size() + lay.model->coeffs().size());
            for (const auto& c : lay.model->coeffs()) {
                const double kaula_sigma = (c.n == 0)
                    ? lay.mean_prior_sigma_tecu
                    : lay.kaula_scale_tecu / static_cast<double>(c.n);
                const double kaula_var = kaula_sigma * kaula_sigma;
                const double clim = (c.n == 0 && c.m == 0 && c.trig == 'C')
                    ? lay.mean_prior_tecu : 0.0;   // a₀₀ → mean VTEC; others → 0

                // Mean-reverting (first-order Gauss-Markov) prior: always apply the
                // Kaula climatology anchor (toward clim, σ = kaula_sigma) and, when a
                // posterior was carried forward, a random-walk anchor (toward the
                // previous estimate, inflated by the per-degree q).  Combining them in
                // information space pulls every coefficient back toward climatology
                // each epoch, so the field cannot random-walk away (the design's
                // "unobserved coefficients are pulled to their prior", §6.1), while the
                // random-walk term keeps temporal continuity for well-observed ones.  A
                // pure random walk toward the previous value, with no climatology
                // term, lets the global field drift to unphysical magnitudes; the
                // climatology term bounds it.
                double info  = 1.0 / kaula_var;       // climatology Tikhonov (always on)
                double sumiv = info * clim;
                const auto it =
                    sh_carry.find(std::make_tuple(lay.layer, c.n, c.m, c.trig));
                if (it != sh_carry.end() && std::isfinite(it->second->value)
                    && it->second->var > 0.0) {
                    const double q_deg = (c.n == 0)
                        ? lay.q_per_degree
                        : lay.q_per_degree / static_cast<double>(c.n * c.n);
                    const double var_rw = it->second->var + q_deg * std::max(0.0, dt);
                    if (var_rw > 0.0) {
                        const double info_rw = 1.0 / var_rw;
                        info  += info_rw;
                        sumiv += info_rw * it->second->value;
                    }
                }
                if (!(info > 0.0)) continue;
                NetworkEstimator::SharedPrior p;
                p.kind = SharedParamKind::VtecSh;
                p.sh_n = c.n; p.sh_m = c.m; p.sh_trig = c.trig; p.sh_layer = lay.layer;
                p.value = sumiv / info; p.info = info;
                sh_priors.push_back(p);
            }
        }
        est.contributionKind(ContributionKind::ShPrior);
        est.addSharedPrior(sh_priors);
        if (within_epoch_armed)
            networkCapturePriors(cap_priors, ws.cap_prior_kinds, sh_priors,
                                 ContributionKind::ShPrior);
    }
}

void networkInjectPinBridgePrior(NetworkRunContext& ctx, EpochWorkspace& ws,
                                 NetworkEstimator& est, bool within_epoch_armed,
                                 const std::shared_ptr<spdlog::logger>& log) {
    // --- eq34 reattach hygiene (INC-2): the time-linked phase datum ----------
    // The header explains why this is folded before the gate.  Inert (no allocation,
    // no row) unless a bridge is open, which requires network.phase_datum_time_linked.
    net::SatSignalTable& sigs = ctx.entities.sat_signals;   // pin_bridge
    const std::size_t n_bridges = net::present(sigs, &net::SatSignalState::pin_bridge);
    if (!ctx.knobs.pin_bridge_on || n_bridges == 0) return;
    std::vector<NetworkEstimator::SharedPrior> bp;
    bp.reserve(n_bridges);
    // In (satellite, signal) order, the order of the old "sat_signal" keys (O1).
    net::forEach(sigs, &net::SatSignalState::pin_bridge, [&](const SatSignalId& id, net::PinBridge& br) {
        if (!std::isfinite(br.value)) return;
        NetworkEstimator::SharedPrior p;
        p.kind   = SharedParamKind::PhaseBias;
        p.sat    = net::satKey(id.sat);
        p.signal = net::signalKey(id.signal);
        p.value  = br.value;
        p.info   = ctx.knobs.pin_bridge_info;
        bp.push_back(p);
        ++br.folds;                       // staleness clock (bounded by bridge_max_ep)
        ++ctx.counters.hyg.bridge_folds;
    });
    if (bp.empty()) return;
    est.contributionKind(ContributionKind::PinBridge);
    est.addSharedPrior(bp);   // skips keys absent from this epoch's layout
    if (within_epoch_armed)
        networkCapturePriors(ws.cap_priors, ws.cap_prior_kinds, bp,
                             ContributionKind::PinBridge);
    // Margin check, sampled once (the analogue of the physical-bound prior's K2): a datum row whose
    // information sits at the rank-gate cutoff either trips the gate or survives by
    // coincidence.  The bridge is a datum row, so it has to sit well above the cutoff;
    // the actual margin is reported rather than assumed from the default sigma.  The
    // reduced normals here already contain the row just folded, which is what the gate
    // is about to judge.
    if (!ctx.counters.hyg.bridge_margin_logged) {
        ctx.counters.hyg.bridge_margin_logged = true;
        const Eigen::MatrixXd& Nss = est.reducedSharedNormals();
        Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Nss, Eigen::EigenvaluesOnly);
        if (es.info() == Eigen::Success && es.eigenvalues().size() > 0) {
            const double lmax = es.eigenvalues()(es.eigenvalues().size() - 1);
            const double cutoff = est.rankGateTol() * std::max(lmax, 1.0);
            const double decades = (cutoff > 0.0 && ctx.knobs.pin_bridge_info > 0.0)
                ? std::log10(ctx.knobs.pin_bridge_info / cutoff) : 0.0;
            ctx.counters.hyg.bridge_margin_decades = decades;
            if (decades >= 2.0)
                log->info("Network (eq34 hygiene INC-2): bridge row info {:.3e} vs "
                          "rank-gate cutoff {:.3e} — margin {:.1f} decades ABOVE the "
                          "cutoff (sigma {:g} m).",
                          ctx.knobs.pin_bridge_info, cutoff, decades,
                          ctx.knobs.pin_bridge_sigma);
            else
                log->warn("Network (eq34 hygiene INC-2): bridge row info {:.3e} sits "
                          "only {:.1f} decades above the rank-gate cutoff {:.3e} — "
                          "BELOW the K2 minimum of 2.0.  A datum row at the "
                          "cutoff is counted as a NULL direction, so the gate will "
                          "withhold the very epochs the bridge exists to save.  "
                          "TIGHTEN network.phase_datum_bridge_sigma_m (currently {:g} "
                          "m) or re-place network.rank_gate_tol from this config's "
                          "estimability dump.",
                          ctx.knobs.pin_bridge_info, decades, cutoff,
                          ctx.knobs.pin_bridge_sigma);
        }
    }
}

namespace {

// READMIT continuity: whether a parked entry's shared column is registered in this epoch's
// layout is carryColumnPresent (network/state/CarryDisposition), the one
// predicate the fold's decision and the stash's park share.

/// READMIT continuity: bookkeeping and the re-coupling-edge event for one column seeded
/// from a parked pre-gap realization at the D2 install (standing invariant #7: the event
/// records the edge's identity, its evidence gap, and the variance it re-coupled at).
void readmitNoteSeed(NetworkRunContext& ctx, NetworkRunTraces& traces, const GnssTime& t,
                     const CarryPrior& cp, double seed_gap, double horizon_s,
                     double var_eff, bool anchored, EpochEvents& events) {
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    const bool clk = cp.kind == SharedParamKind::Clock;
    if (clk) {
        ++ctx.counters.n_readmit_seeded_clk;
        if (anchored) ++ctx.counters.n_readmit_seeded_anch;
        net::putSat(entities, cp.sat, &net::SatelliteState::readmit_seeded_s) = ctx.carry.readmit_now_s;
    } else {
        ++ctx.counters.n_readmit_seeded_cb;
    }
    events.solve.readmit_seed_check.push_back({cp.kind, cp.sat, cp.signal, cp.value, var_eff});
    traces.emitEvent(t, "READMIT", clk ? "seed_clock" : "seed_code_bias", cp.sat, cp.signal,
                     seed_gap, horizon_s, "seed",
                     fmt::format("value={:.4f};var_eff={:.3e};anchored={}", cp.value, var_eff,
                                 anchored ? 1 : 0));
}

/// What the stages of the D2 carry fold share for one epoch: the inputs of networkInjectD2CarryPrior, the
/// knobs it reads, the epoch clocks its begin stage sets, and the flag its per-key read writes.
struct D2FoldEpoch {
    NetworkRunContext& ctx;
    EpochWorkspace& ws;
    NetworkRunTraces& traces;
    const GnssTime& t;
    NetworkEstimator& est;
    bool datum_changed;                      ///< A clock-pivot handover this epoch.
    const std::set<char>& changed_consts;    ///< The constellations the handover changed.
    double dt;                               ///< Inter-epoch interval.
    bool within_epoch_armed;                 ///< The within-epoch RAIM tier is armed (priors are captured for its replay).
    const std::shared_ptr<spdlog::logger>& log;
    EpochEvents& events;
    bool scoped_handover;                    ///< network.scoped_handover_response.
    bool cta_on;                             ///< The guarded temporal clock anchor is armed.
    double cta_now_s;                        ///< Continuous GPS seconds of the epoch when cta_on (set by the begin stage), else 0.
    double readmit_h;                        ///< network.readmit_seed_horizon_s.
    double now_s;                            ///< Continuous GPS seconds of the epoch when readmit_h > 0 (set by the begin stage), else 0.
    bool prm_reexpressed_epoch = false;      ///< Written by d2FoldKey: a key's carried value or variance moved since its decision.
};

/// The dense branch's working set: the keys with a row in the stashed block, the per-key data the covariance
/// and the fold read, and the keys that fold through the diagonal route.
struct D2DenseSet {
    std::vector<NetworkEstimator::SharedPrior> dkeys;     ///< dense-eligible set
    std::vector<std::size_t> drow;                        ///< row in prev_carry_cov.P
    std::vector<double> dvar_eff;                         ///< per-key var_eff (diag + fallback)
    std::vector<char> dinflate;                           ///< inflate_q per dense key
    std::vector<char> dreexp;                             ///< re-expressed since the decision
    std::vector<double> dpfq_rate, dpfq_dt;               ///< the pivot's rate and the key's interval
    std::vector<NetworkEstimator::SharedPrior> leftovers; ///< no matrix row: diagonal fold
};

/// Whether this epoch's clock-pivot handover retired the datum of @p sat's constellation (scope predicate), over the explicit
/// (datum_changed, changed_consts) of the scope.
bool d2HandoverAffects(const D2FoldEpoch& d, const std::string& sat) {
    return d.datum_changed
        && datumChangeAffectsKey(sat, d.changed_consts, d.scoped_handover);
}

/// The half of the S-transform that changes the solve.  When the transform re-expressed this constellation's carry
/// (events.handover.sts_consts, filled by networkHandoverStransform earlier this epoch), the prior is valid in the incoming
/// datum and folds: the retired-datum skip is released for exactly those keys, and the retained rows are counted (transforms
/// applied with sts_rows_retained == 0 mean this release is mis-wired).  The set is empty on every epoch without a handover
/// and whenever the knob is off, so the off path is byte-identical.
bool d2StsReleased(const D2FoldEpoch& d, const std::string& sat) {
    return !d.events.handover.sts_consts.empty() && !sat.empty()
        && d.events.handover.sts_consts.count(letterOfSat(sat)) > 0;
}

/// Records the disposition the fold applied to @p cp and tallies it per kind (and the departed folds).
void d2Tally(D2FoldEpoch& d, CarryPrior& cp, CarryDisposition disp) {
    NetworkRunContext& ctx = d.ctx;
    cp.fold.disposition = disp;
    const int kk = static_cast<int>(cp.kind);
    ++ctx.counters.prm_disp[kk][static_cast<int>(disp)];
    if (carryDispositionFolds(disp) && cp.fold.departed) ++ctx.counters.prm_departed[kk];
}

/**
 * @brief The per-key read of the decision made once before PASS B, plus the clauses no earlier point can know (a clock-pivot handover) and the
 *        tally of what the fold applied.  Commits the anchor's per-satellite bookkeeping when the key folds.
 * @param fe The epoch's fold scope (written: prm_reexpressed_epoch).
 * @param cp The carried entry (its decision is read; written when undecided, and when the fold retires or screens it).
 * @param dense true for the dense branch.
 * @param var_eff Out: the variance to fold.
 * @param seed_anchored Out: whether a re-admission seed was anchored.
 * @return true with the variance to fold; false when the entry does not fold.
 */
bool d2FoldKey(D2FoldEpoch& fe, CarryPrior& cp, bool dense, double& var_eff, bool& seed_anchored) {
    NetworkRunContext& ctx = fe.ctx;
    NetworkEstimator& est = fe.est;
    EpochEvents& events = fe.events;
    const double dt = fe.dt;
    const bool cta_on = fe.cta_on;
    const double cta_now_s = fe.cta_now_s;
    const double now_s = fe.now_s;

    // Both branches read each entry's fold decision, made once before
    // PASS B by networkCarryDecide (network/state/CarryDisposition) and read by the coupling
    // rows too: the clauses in the fold's order (the SH prior folds its keys elsewhere; a
    // frame re-reference, the clock oscillator and a park do not fold; a
    // flagged entry of any kind folds at the reinit variance; a seed at q over the gap since its
    // park; a clock under the Q3 anchor at the anchor's increment), the B4 floors, the VCE
    // factor and the switch-on seam's level noise (dense branch).  The fold adds the clause
    // no earlier point can know: a clock-pivot handover retires the changed constellations'
    // datum unless the S-transform re-expressed their carry (recorded as Retired).  It forms
    // the variance on the carried variance it holds, which the S-transform has changed since
    // the rows were built (counted as re-expressed), commits the anchor's per-satellite
    // bookkeeping, records a non-positive variance as Screened, and tallies what it applied.
    // Returns true with the variance to fold; false when the entry does not fold.
    if (cp.fold.disposition == CarryDisposition::Undecided) {   // no pass this epoch
        ++ctx.counters.prm_undecided_at_fold;
        cp.fold = carryFoldDecide(ctx, est, cp, dt, cta_now_s, now_s, events);
    }
    const CarryFoldDecision& d = cp.fold;
    // The SH prior: folded elsewhere, before the gate.
    if (d.disposition == CarryDisposition::Held) {
        d2Tally(fe, cp, CarryDisposition::Held);
        return false;
    }
    if (d2HandoverAffects(fe, cp.sat)) {
        if (!d2StsReleased(fe, cp.sat)) {               // retired-datum key, scoped mode only (RTA-2)
            if (dense && ctx.knobs.carry_cpl_exact && ctx.carry.cxu_epoch.ok) {
                const CouplingExactEpoch& xe = ctx.carry.cxu_epoch;
                const std::optional<CarryKey> key = carryKeyOf(cp.kind, cp.sat, cp.signal);
                const auto pk = key ? xe.p_of_key.find(*key) : xe.p_of_key.end();
                if (pk != xe.p_of_key.end()
                    && xe.s_of_p[static_cast<std::size_t>(pk->second)] >= 0)
                    ++ctx.counters.cxu_fold_retired_in_s;   // the rows carried it in S
            }
            d2Tally(fe, cp, CarryDisposition::Retired);
            return false;
        }
        ++ctx.counters.sts_rows_retained;          // re-expressed => folds instead (queue 1(b))
    }
    // A re-referenced phase-bias frame (eq34 D4 hygiene; the anchored election,
    // queue item 1(d)): marginalized for one epoch, its prior belongs to the retired
    // frame.  A clock on the clock oscillator; a parked entry (column absent, or past
    // the seed horizon).
    if (!carryDispositionFolds(d.disposition)) {
        d2Tally(fe, cp, d.disposition);
        return false;
    }
    // The satellite clock's temporal constraint commits here, at the fold, so an epoch
    // that ends earlier advances nothing; a monitor-driven reinit is excluded (a stiff
    // anchor would re-freeze what the monitor just loosened).
    ClockAnchorFold cf;
    var_eff = carryFoldVarEff(ctx, cp, d, cp.var, dense, &cf);
    seed_anchored = false;
    if (cta_on && cp.kind == SharedParamKind::Clock
        && d.disposition != CarryDisposition::Reinit) {
        clockAnchorFoldCommit(ctx, cp.sat, cf, cta_now_s, cp.value);
        seed_anchored = cf.anchored;
    }
    if (cp.var != d.var_decided_m2 || cp.value != d.value_decided_m) {
        ++ctx.counters.prm_reexpressed;
        fe.prm_reexpressed_epoch = true;
        ctx.counters.prm_reexpressed_max_dvar = std::max(
            ctx.counters.prm_reexpressed_max_dvar, std::abs(cp.var - d.var_decided_m2));
    }
    if (!(var_eff > 0.0)) {
        d2Tally(fe, cp, CarryDisposition::Screened);
        return false;
    }
    d2Tally(fe, cp, d.disposition);
    return true;
}

/**
 * @brief READMIT continuity: at a clock-datum change, drops and counts the parked entries whose datum it retired (a park cannot be stashed
 *        fresh), except where the S-transform released the constellation: those are kept, their value unchanged here.
 * @param d The epoch's fold scope.
 */
void d2DropParkedAtDatumChange(D2FoldEpoch& d) {
    NetworkRunContext& ctx = d.ctx;
    auto& prev_carry = ctx.carry.prev_carry;

    const auto before = prev_carry.size();
    const auto parked_retired = [&](const CarryPrior& cp) {
        return cp.t_park_s > 0.0
            && d2HandoverAffects(d, cp.sat)
            && !d2StsReleased(d, cp.sat);
    };
    // The parked entries the drop below removes, per kind (the
    // same pure predicate, read-only, ahead of the erase).
    for (const CarryPrior& cp : prev_carry) {
        if (!parked_retired(cp)) continue;
        if (cp.kind == SharedParamKind::Clock)
            prmRespond(ctx.counters.prm_resp, ResponseSite::ClkParkDiscardDatum);
        else if (cp.kind == SharedParamKind::CodeBias)
            prmRespond(ctx.counters.prm_resp, ResponseSite::CbParkDiscardDatum);
    }
    prev_carry.erase(std::remove_if(prev_carry.begin(), prev_carry.end(),
                                    parked_retired),
                     prev_carry.end());
    ctx.counters.n_readmit_dropped_datum +=
        static_cast<long long>(before - prev_carry.size());
}

/**
 * @brief The diagonal D2 carry-forward prior: every entry that folds is anchored to its previous-epoch estimate at its decided variance.
 * @param d The epoch's fold scope.
 */
void d2FoldDiagonal(D2FoldEpoch& d) {
    NetworkRunContext& ctx = d.ctx;
    EpochWorkspace& ws = d.ws;
    NetworkRunTraces& traces = d.traces;
    const GnssTime& t = d.t;
    NetworkEstimator& est = d.est;
    EpochEvents& events = d.events;
    const bool within_epoch_armed = d.within_epoch_armed;
    const double readmit_h = d.readmit_h;
    auto& prev_carry = ctx.carry.prev_carry;
    auto& cap_priors = ws.cap_priors;
    auto& clk_prior_info = ws.clk_prior_info;
    auto& anchor_info_trace = traces.anchor_info_trace;

    // --- Diagonal D2 carry-forward prior (inflated over the gap) --------
    // Applied after the gate (which has to see the data-only gauge structure) and before
    // the solve.  The prior anchors each non-datum shared parameter to its
    // previous-epoch estimate; it is skipped on a pivot handover, when the carried values
    // belong to a retired datum.  Under network.scoped_handover_response (RTA-2) only the
    // changed constellations' datum is retired: a per-constellation clock gauge is
    // independent of its siblings, so carries of unaffected constellations remain valid
    // and fold normally, and the per-key skip below drops exactly the retired-datum keys.
    // Off reproduces the legacy all-or-nothing skip byte for byte (the outer gate reduces
    // to !datum_changed, and the per-key skip cannot trigger inside it).
    std::vector<NetworkEstimator::SharedPrior> priors;
    priors.reserve(prev_carry.size());
    for (CarryPrior& cp : prev_carry) {
        // The entry's decision (d2FoldKey above), which holds the
        // clauses this loop applied before it.  READMIT (E2 seed-first re-admission): a
        // parked entry is a departed satellite's pre-gap realization; with its column
        // re-registered it seeds the column at var + q*gap, the Q3 anchor folds over its
        // own per-satellite elapsed time bounded by the seed horizon, and the guard
        // re-validates.  A clock-monitor-flagged satellite folds with the large reinit
        // variance (a soft large-q reinitialization): the weak prior still anchors the
        // parameter at its previous value, which limits the collective datum drift a hard
        // refloat causes, but is loose enough for the data to move a frozen clock back
        // toward truth.  The B4 floor of the phase-bias / code-bias carry caps the
        // information so a stiff zero-q carry cannot lock in a biased product.
        double var_eff = 0.0;
        bool seed_anchored = false;
        if (!d2FoldKey(d, cp, /*dense=*/false, var_eff, seed_anchored)) continue;
        const double seed_gap = cp.fold.seed_gap_s;
        NetworkEstimator::SharedPrior p;
        p.kind = cp.kind; p.sat = cp.sat; p.signal = cp.signal;
        p.value = cp.value; p.info = 1.0 / var_eff;
        if (anchor_info_trace.is_open() && cp.kind == SharedParamKind::Clock)
            clk_prior_info[cp.sat] = p.info;   // scalar clock carry info on this column (B7)
        priors.push_back(p);
        if (seed_gap > 0.0)
            readmitNoteSeed(ctx, traces, t, cp, seed_gap, readmit_h, var_eff, seed_anchored, events);
    }
    // With the gauge-free fold armed, the clock entries are folded
    // with the per-constellation common direction marginalized out, so the anchor
    // constrains the estimable between-satellite differences and leaves the gauge to
    // the S-basis datum.  Non-clock entries fold identically either way, and the off
    // path is the original single call.
    const ContributionKind carry_kind = ctx.knobs.carry_gauge_free
                                            ? ContributionKind::BorderCarryGaugeFree
                                            : ContributionKind::BorderCarryDiagonal;
    est.contributionKind(carry_kind);
    if (ctx.knobs.carry_gauge_free) {
        const std::size_t gf = est.addSharedPriorClockGaugeFree(priors);
        ctx.counters.cta_gf_keys += static_cast<long long>(gf);
        if (gf == 0) ++ctx.counters.cta_gf_inert;
    } else {
        est.addSharedPrior(priors);  // skips params absent from this epoch's layout
    }
    if (within_epoch_armed)
        networkCapturePriors(cap_priors, ws.cap_prior_kinds, priors, carry_kind);
}

/**
 * @brief Dense branch, selection: runs each entry through its fold decision and sorts the folding ones into the dense set (a row in the
 *        stashed block) and the leftovers (no row: the legacy diagonal route).
 * @param d The epoch's fold scope.
 * @param set Out: the dense set and the leftovers.
 */
void d2DenseSelect(D2FoldEpoch& d, D2DenseSet& set) {
    NetworkRunContext& ctx = d.ctx;
    EpochWorkspace& ws = d.ws;
    NetworkRunTraces& traces = d.traces;
    const GnssTime& t = d.t;
    EpochEvents& events = d.events;
    const double readmit_h = d.readmit_h;
    auto& prev_carry = ctx.carry.prev_carry;
    auto& prev_carry_cov = ctx.carry.prev_carry_cov;
    auto& clk_prior_info = ws.clk_prior_info;
    auto& anchor_info_trace = traces.anchor_info_trace;
    auto& dkeys = set.dkeys;
    auto& drow = set.drow;
    auto& dvar_eff = set.dvar_eff;
    auto& dinflate = set.dinflate;
    auto& dreexp = set.dreexp;
    auto& dpfq_rate = set.dpfq_rate;
    auto& dpfq_dt = set.dpfq_dt;
    auto& leftovers = set.leftovers;

    // Dense carry (C1, network.shared_carry_full_cov): fold the carried block as one
    // dense information prior Λ = (P_prev + Q)⁻¹, the information-form KF time update
    // on the shared border, which keeps the cross-covariances (most importantly
    // clock↔phase-bias) that the diagonal branch above discards.  Entry selection,
    // per-key skip rules and the per-key var_eff adjustments (inflate_q reinit, q·dt
    // inflation, B4 floors) are identical to the diagonal branch; the additions are the retained off-diagonals, a
    // switch-on seam's level noise and the pairwise half of the pivot-frame clock noise.  Keys with no matrix row (a
    // re-admission seed; the first fold after a warm resume without the border restore, or after a non-finite screen
    // at the stash) take the legacy diagonal path, so the mode degrades per key and does not fail.  Keys skipped by
    // rule are marginalized (their rows and columns of P are not selected), which is
    // the exact treatment for a departed or retired parameter.
    dkeys.reserve(prev_carry.size());
    drow.reserve(prev_carry.size());
    dvar_eff.reserve(prev_carry.size());
    dinflate.reserve(prev_carry.size());
    dreexp.reserve(prev_carry.size());
    for (CarryPrior& cp : prev_carry) {
        // The entry's decision (d2FoldKey above), the same per-key
        // rules as the diagonal branch, so the marginal prior on any one state is
        // identical on both branches (the property that makes the guard statistic
        // path-independent; the dense fold's off-diagonals are kept on purpose, so the
        // anchor does not re-create the independence assumption C1 removed on the state
        // it makes stiffest, SPEC section 2.1).  A READMIT seed has no dense row (it was
        // never in the stashed block), so it folds through the diagonal leftovers below.
        // A switch-on seam's level noise is on the diagonal (inside the
        // decision's variance) and between the satellite's clock and phase-bias keys
        // below.
        double var_eff = 0.0;
        bool seed_anchored = false;
        if (!d2FoldKey(d, cp, /*dense=*/true, var_eff, seed_anchored)) continue;
        const double seed_gap = cp.fold.seed_gap_s;
        NetworkEstimator::SharedPrior p;
        p.kind = cp.kind; p.sat = cp.sat; p.signal = cp.signal;
        p.value = cp.value; p.info = 1.0 / var_eff;  // used on the diagonal paths only
        if (seed_gap > 0.0)
            readmitNoteSeed(ctx, traces, t, cp, seed_gap, readmit_h, var_eff, seed_anchored, events);
        const auto rit = prev_carry_cov.row.find(sharedCarryKey(cp.kind, cp.sat, cp.signal));
        if (rit == prev_carry_cov.row.end()) {
            if (anchor_info_trace.is_open() && cp.kind == SharedParamKind::Clock)
                clk_prior_info[cp.sat] = p.info;   // diagonal-carry info, no dense row (B7)
            leftovers.push_back(p);
            continue;
        }
        dkeys.push_back(p);
        drow.push_back(rit->second);
        dvar_eff.push_back(var_eff);
        dinflate.push_back(cp.inflate_q ? 1 : 0);
        dreexp.push_back((cp.var != cp.fold.var_decided_m2 || cp.value != cp.fold.value_decided_m) ? 1 : 0);
        dpfq_rate.push_back(cp.fold.pfq_rate_m2ps);
        dpfq_dt.push_back(cp.fold.dt_applied_s);
    }
}

/**
 * @brief Counts the keys of the dense set that a handover or an ephemeris cut-over moved after the exact rows were built.  Read-only.
 * @param d The epoch's fold scope.
 * @param set The dense set.
 */
void d2DenseNoteExactCoupling(D2FoldEpoch& d, const D2DenseSet& set) {
    NetworkRunContext& ctx = d.ctx;
    const bool datum_changed = d.datum_changed;
    auto& dkeys = set.dkeys;
    auto& drow = set.drow;
    auto& dreexp = set.dreexp;
    const std::size_t kd = dkeys.size();

    // The coupling rows were built in PASS B from the same decision
    // (networkCouplingExactPrepare reads it).  A key in S that a clock-pivot handover re-expressed, or an
    // ephemeris cut-over re-leveled, after the rows were built folds here on its moved value or variance,
    // while its rows were conditioned on the decided one; it is
    // counted (the retired ones are counted in d2FoldKey).  Read-only.
    if (ctx.knobs.carry_cpl_exact && ctx.carry.cxu_epoch.ok) {
        const CouplingExactEpoch& xe = ctx.carry.cxu_epoch;
        if (datum_changed) ++ctx.counters.cxu_fold_handover_epochs;
        for (std::size_t a = 0; a < kd; ++a) {
            const std::size_t p = drow[a];
            if (p < xe.s_of_p.size() && xe.s_of_p[p] >= 0 && dreexp[a])
                ++ctx.counters.cxu_fold_reexpressed_in_s;
        }
    }
}

/**
 * @brief Builds the effective covariance of the dense set: the stashed block with its diagonal replaced by the decided variances, the
 *        decorrelated rows of reinitialized keys, the off-diagonal half of the switch-on seam's level noise and the
 *        pairwise half of the pivot-frame clock noise.
 * @param d The epoch's fold scope.
 * @param set The dense set.
 * @return The covariance over the dense set.
 */
Eigen::MatrixXd d2DenseEffectiveCovariance(D2FoldEpoch& d, const D2DenseSet& set) {
    NetworkRunContext& ctx = d.ctx;
    auto& prev_carry_cov = ctx.carry.prev_carry_cov;
    auto& dkeys = set.dkeys;
    auto& drow = set.drow;
    auto& dvar_eff = set.dvar_eff;
    auto& dinflate = set.dinflate;
    auto& dpfq_rate = set.dpfq_rate;
    auto& dpfq_dt = set.dpfq_dt;
    const std::size_t kd = dkeys.size();

    // P_eff over the dense set: the subset of the stashed posterior covariance,
    // with diagonal := var_eff (the stashed diagonal equals cp.var by
    // construction, so this is the legacy q·dt inflation plus the B4 floor).  A
    // clock-monitor-flagged key is decorrelated before its diagonal becomes the
    // reinit variance: its old cross-covariances are stale once the variance is
    // replaced, and a swapped diagonal under live off-diagonals could make P_eff
    // indefinite.
    Eigen::MatrixXd cov_eff(kd, kd);
    for (std::size_t a = 0; a < kd; ++a)
        for (std::size_t b = 0; b < kd; ++b)
            cov_eff(a, b) = prev_carry_cov.P(drow[a], drow[b]);
    for (std::size_t a = 0; a < kd; ++a) {
        if (dinflate[a]) {
            cov_eff.row(static_cast<Eigen::Index>(a)).setZero();
            cov_eff.col(static_cast<Eigen::Index>(a)).setZero();
        }
        cov_eff(a, a) = dvar_eff[a];
    }
    // The off-diagonal half of the seam's level noise (its diagonal is
    // in dvar_eff): v between every pair of the satellite's clock and phase-bias
    // keys, so the phase-visible combinations get no noise.
    if (!ctx.carry.clm_seam_q.empty()) {
        const auto lvl = [&](std::size_t a) {
            const auto& k = dkeys[a];
            return !dinflate[a] && (k.kind == SharedParamKind::Clock
                                    || k.kind == SharedParamKind::PhaseBias);
        };
        for (std::size_t a = 0; a < kd; ++a) {
            if (!lvl(a)) continue;
            const auto sq = ctx.carry.clm_seam_q.find(dkeys[a].sat);
            if (sq == ctx.carry.clm_seam_q.end()) continue;
            for (std::size_t b = 0; b < kd; ++b)
                if (b != a && lvl(b) && dkeys[b].sat == dkeys[a].sat)
                    cov_eff(static_cast<Eigen::Index>(a), static_cast<Eigen::Index>(b)) += sq->second;
        }
    }
    // The pairwise half of the pivot-frame clock noise.  The diagonal half
    // is inside dvar_eff through the decision; two clocks of one constellation that
    // took it share the pivot's walk over the overlap of their intervals.  A reinit
    // key took no term (its rate is 0), so its decorrelated row stays zero.
    if (ctx.knobs.pfq_on) {
        for (std::size_t a = 0; a < kd; ++a) {
            if (!(dpfq_rate[a] > 0.0) || dkeys[a].kind != SharedParamKind::Clock) continue;
            for (std::size_t b = a + 1; b < kd; ++b) {
                if (!(dpfq_rate[b] > 0.0) || dkeys[b].kind != SharedParamKind::Clock
                    || systemOfSat(dkeys[b].sat) != systemOfSat(dkeys[a].sat))
                    continue;
                const double v = pivotFrameCross(dpfq_rate[a], dpfq_dt[a], dpfq_dt[b]);
                const auto ia = static_cast<Eigen::Index>(a), ib = static_cast<Eigen::Index>(b);
                cov_eff(ia, ib) += v;
                cov_eff(ib, ia) += v;
                ++ctx.counters.pfq.dense_pairs;
            }
        }
    }
    return cov_eff;
}

/**
 * @brief Folds the dense set as one information prior (or through the clock clones), and falls back to the diagonal route for this epoch
 *        when the dense fold fails numerically.
 * @param d The epoch's fold scope.
 * @param set The dense set (written: leftovers, on a fallback).
 * @param cov_eff The effective covariance over the dense set.
 */
void d2DenseFold(D2FoldEpoch& d, D2DenseSet& set, const Eigen::MatrixXd& cov_eff) {
    NetworkRunContext& ctx = d.ctx;
    EpochWorkspace& ws = d.ws;
    NetworkRunTraces& traces = d.traces;
    const GnssTime& t = d.t;
    NetworkEstimator& est = d.est;
    EpochEvents& events = d.events;
    const std::shared_ptr<spdlog::logger>& log = d.log;
    const bool within_epoch_armed = d.within_epoch_armed;
    auto& cap_dense_keys = ws.cap_dense_keys;
    auto& cap_dense_cov = ws.cap_dense_cov;
    auto& clk_prior_info = ws.clk_prior_info;
    auto& anchor_info_trace = traces.anchor_info_trace;
    auto& dkeys = set.dkeys;
    auto& drow = set.drow;
    auto& dvar_eff = set.dvar_eff;
    auto& dinflate = set.dinflate;
    auto& dreexp = set.dreexp;
    auto& leftovers = set.leftovers;
    const std::size_t kd = dkeys.size();

    try {
        Eigen::VectorXd lam;
        // The joint fold over the stand-ins (each cloned clock stood in for
        // by its clone) and the clones' walk factors when a clone stands in this
        // epoch, which also writes the B7 information; the exact update's fold otherwise.
        // Off, the clone fold returns false at once and the fold below is unchanged.
        const bool ccl_fold = networkClockCloneDenseFold(
            ctx, ws, est, dkeys, drow, dvar_eff, dinflate, dreexp, cov_eff,
            within_epoch_armed, anchor_info_trace.is_open() ? &clk_prior_info : nullptr, events);
        if (!ccl_fold) {
            est.contributionKind(ContributionKind::BorderCarryDense);
            est.addSharedPriorDense(dkeys, cov_eff,
                                    anchor_info_trace.is_open() ? &lam : nullptr,
                                    ctx.knobs.carry_gauge_free);
            if (anchor_info_trace.is_open())
                for (std::size_t a = 0; a < kd; ++a)
                    if (dkeys[a].kind == SharedParamKind::Clock)
                        clk_prior_info[dkeys[a].sat] = lam(static_cast<Eigen::Index>(a));  // folded Λ(c,c) (B7)
        }
        if (ctx.knobs.carry_gauge_free) {
            std::size_t nclk = 0;
            for (std::size_t a = 0; a < kd; ++a)
                if (dkeys[a].kind == SharedParamKind::Clock) ++nclk;
            ctx.counters.cta_gf_keys += static_cast<long long>(nclk);
            if (nclk < 2) ++ctx.counters.cta_gf_inert;
        }
        if (within_epoch_armed) {
            cap_dense_keys = dkeys;      // replayed in resolve_dropping
            cap_dense_cov  = cov_eff;
        }
    } catch (const std::exception& e) {
        // Numerical fallback: fold the same keys as independent diagonal priors
        // with 1/var_eff, the legacy semantics for this epoch.  The next emit
        // re-stashes a fresh block, so the fallback lasts one epoch.
        log->warn("Network (C1): dense carried-covariance fold failed ({}) — "
                  "falling back to the diagonal carry for this epoch.",
                  e.what());
        traces.emitEvent(t, "D2_DENSE", "fallback_diagonal", "", "",
                  static_cast<double>(kd), std::nullopt, "fallback",
                  e.what());   // non-PD, non-finite or conditioning budget; emitEvent sanitizes commas
        // The rows of this epoch were updated against the dense block.
        if (ctx.knobs.carry_cpl_exact) ++ctx.counters.cxu_fold_diag_fallback;
        networkClockCloneNoteFallback(ctx);   // the clones are then free or isolated
        for (std::size_t a = 0; a < kd; ++a) {
            if (anchor_info_trace.is_open() &&
                dkeys[a].kind == SharedParamKind::Clock)
                clk_prior_info[dkeys[a].sat] = dkeys[a].info;
            leftovers.push_back(dkeys[a]);
        }
    }
}

/**
 * @brief Folds the keys the dense fold could not take (a re-admission seed, no row in the stashed block after a warm resume or a
 *        non-finite screen, a failed dense fold) as diagonal priors, and latches the first post-resume census count.
 * @param d The epoch's fold scope.
 * @param set The dense set and the leftovers.
 */
void d2FoldLeftovers(D2FoldEpoch& d, const D2DenseSet& set) {
    NetworkRunContext& ctx = d.ctx;
    EpochWorkspace& ws = d.ws;
    NetworkEstimator& est = d.est;
    const bool within_epoch_armed = d.within_epoch_armed;
    auto& cap_priors = ws.cap_priors;
    auto& leftovers = set.leftovers;

    // First post-resume fold (SPEC_synthetic_minimum_network §18.12, invariant #7): unless the dense border was
    // restored from the snapshot's QK/QP records (network.resume_border_restore or
    // network.resume_coupling_restore; resumeDenseBorder in WarmResume.cpp), every carried key misses
    // prev_carry_cov.row here and folds through the legacy diagonal path while the restored coupling rows are
    // already conditional.  That asymmetry lasts one epoch; the census measures its size instead of assuming
    // it.  It is read here, before the gauge-free / plain addSharedPrior branch
    // below, so the count covers the same population on both fold routes.
    if (ctx.carry.resume.cpl_census)
        ctx.counters.n_resume_cpl_diag_border =
            static_cast<long long>(leftovers.size());
    // Leftovers are the keys the dense fold could not take (a re-admission seed, no matrix row after a
    // warm resume or a non-finite screen, a failed dense fold).  Under the gauge-free fold
    // they form their own group, and a constellation that contributes one leftover
    // clock is entirely gauge, so nothing is folded for it.  This is conservative by
    // construction: the fallback can under-anchor but cannot re-introduce gauge
    // information.
    // The leftovers are the border carry folded diagonally.
    const ContributionKind leftover_kind = ctx.knobs.carry_gauge_free
                                               ? ContributionKind::BorderCarryGaugeFree
                                               : ContributionKind::BorderCarryDiagonal;
    est.contributionKind(leftover_kind);
    if (ctx.knobs.carry_gauge_free)
        ctx.counters.cta_gf_keys +=
            static_cast<long long>(est.addSharedPriorClockGaugeFree(leftovers));
    else
        est.addSharedPrior(leftovers);  // no-op when empty; skips absent keys
    if (within_epoch_armed)
        networkCapturePriors(cap_priors, ws.cap_prior_kinds, leftovers, leftover_kind);
}

/**
 * @brief Begins the epoch's fold: reads which clones carry row information, sets the epoch clocks, and (under READMIT continuity)
 *        sets the clock the stash and the guard read and drops the parked entries a datum change retires.
 * @param d The epoch's fold scope (written: cta_now_s, now_s).
 */
void d2BeginEpoch(D2FoldEpoch& d) {
    NetworkRunContext& ctx = d.ctx;
    // Which clones carry row information, read before any prior is folded on a
    // clone column (network/carry/ClockClone).  No-op off.
    networkClockCloneFoldBegin(ctx, d.est);
    // The guarded temporal clock anchor sets the clock rows' fold variance in both
    // branches below.  The per-satellite elapsed time it inflates over is continuous
    // GPS seconds, not the driver's inter-epoch dt (see the seam header: every skip path
    // advances dt while the carry survives).  Untouched and unallocated when off.
    d.cta_now_s = d.cta_on ? TimeUtils::continuousGpsSeconds(d.t) : 0.0;
    if (d.cta_on) clockAnchorBeginEpoch(ctx);
    // READMIT continuity (E2 seed-first re-admission, network.readmit_seed_horizon_s).
    // Set up the epoch clock that the stash (which has none of its own) and the guard read, and apply the frame
    // drop: a clock-datum change retires a parked entry's frame as it skips the live carry of the changed
    // constellations, but a parked entry cannot be re-stashed fresh next epoch, so it is dropped (and counted)
    // rather than skipped, unless the handover's S-transform released its constellation
    // (network.handover_stransform).  This epoch's seed list (events.solve) is built empty with the epoch.
    d.now_s = (d.readmit_h > 0.0) ? TimeUtils::continuousGpsSeconds(d.t) : 0.0;
    if (d.readmit_h > 0.0) {
        ctx.carry.readmit_now_s = d.now_s;
        if (d.datum_changed) d2DropParkedAtDatumChange(d);
    }
}

/**
 * @brief The dense carry fold (C1): selects the keys with a row in the stashed block, counts what moved after the rows, folds the
 *        dense set as one information prior, and folds the leftovers diagonally.
 * @param d The epoch's fold scope.
 */
void d2FoldDense(D2FoldEpoch& d) {
    D2DenseSet set;
    d2DenseSelect(d, set);
    d2DenseNoteExactCoupling(d, set);
    if (!set.dkeys.empty()) {
        const Eigen::MatrixXd cov_eff = d2DenseEffectiveCovariance(d, set);
        d2DenseFold(d, set, cov_eff);
    }
    d2FoldLeftovers(d, set);
}

/**
 * @brief Closes the epoch's fold: tallies the entries a legacy-mode handover retired, counts the re-expressed epoch, clears the seam's level
 *        noise, and folds the clock clones' and the shared history's priors.
 * @param d The epoch's fold scope.
 */
void d2EndEpoch(D2FoldEpoch& d) {
    NetworkRunContext& ctx = d.ctx;
    EpochWorkspace& ws = d.ws;
    NetworkEstimator& est = d.est;
    const bool within_epoch_armed = d.within_epoch_armed;
    const bool datum_changed = d.datum_changed;
    const bool scoped_handover = d.scoped_handover;
    auto& prev_carry = ctx.carry.prev_carry;

    // A clock-pivot handover in legacy (unscoped) mode skips both fold
    // branches, retiring every carried entry for the epoch; tallied here (counters only, the
    // entries' records are not written).  A held entry keeps its Held tally.
    if (datum_changed && !scoped_handover)
        for (const CarryPrior& cp : prev_carry) {
            const bool held = cp.fold.disposition == CarryDisposition::Held;
            ++ctx.counters.prm_disp[static_cast<int>(cp.kind)][static_cast<int>(
                held ? CarryDisposition::Held : CarryDisposition::Retired)];
        }
    if (d.prm_reexpressed_epoch) ++ctx.counters.prm_reexpressed_epochs;
    // The seam's level noise is one epoch's process noise.
    ctx.carry.clm_seam_q.clear();
    // A clone that did not stand in is free when rows reference it and takes an
    // isolated prior when none does (a solve no-op on every other state), whichever branch
    // above ran, including none.  No-op off.
    networkClockCloneFoldEnd(ctx, ws, est, within_epoch_armed);
    // The registered shared-history columns' N(0, 1) priors, independent of
    // the border (network/carry/SharedHistory).  No-op off.
    networkSharedHistoryFold(ctx, ws, est, within_epoch_armed);
}

// ---- The exact coupling update's inputs: one stage per step ----

/**
 * @brief The rows' view of one key: the fold's own decision.  A key the fold folds is in S at the variance the decision forms on its stashed
 *        variance (the dense fold's chain, the switch-on seam's level noise included); a key the fold does not carry goes to D
 *        with its route.
 * @param ctx The run context.
 * @param cp The carried entry.
 * @param route Out: the route of the key when it does not enter S.
 * @return The variance the fold forms, or NaN when the key is not in S.
 */
double cxuRowsVar(NetworkRunContext& ctx, const CarryPrior& cp, CouplingExactDRoute& route) {
// --- The rows' view of each key: the fold's own decision ------
// Decided once before PASS B (networkCarryDecide) and read here and by the fold.  A key
// the fold folds is in S at the variance the decision forms on its stashed variance
// (the dense fold's chain, the switch-on seam's level noise included); a key the fold
// does not carry goes to D with its route, and one whose column left the layout as
// departed.  The one clause no point before PASS B can know, a clock-pivot handover,
// is applied by the fold, which counts the keys the handover re-expressed after these
// rows were built.  VtecSh never enters the dense block, and a parked or seeding
// entry has no dense row.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    switch (cp.fold.disposition) {
        case CarryDisposition::Reref:     // a re-referenced phase-bias frame
            route = CouplingExactDRoute::Reref;
            return nan;
        case CarryDisposition::Reinit:    // decorrelated by the fold: q = infinity
            route = CouplingExactDRoute::Reinit;
            return nan;
        case CarryDisposition::Folded:
        case CarryDisposition::Anchored:
        case CarryDisposition::Loose:
            break;
        default:                          // held, on the oscillator, parked, seeding
            route = CouplingExactDRoute::Skipped;
            return nan;
    }
    const double var_eff = carryFoldVarEff(ctx, cp, cp.fold, cp.var, /*dense=*/true);
    if (!(var_eff > 0.0)) {
        route = CouplingExactDRoute::Skipped;
        return nan;
    }
    route = CouplingExactDRoute::Present;
    return var_eff;
}

/**
 * @brief The estimator column of a carried shared key in this epoch's layout.
 * @param est The estimator.
 * @param cp The carried entry.
 * @return The column, or -1 when the key has none (a departed key, or a kind that is not a border column).
 */
Eigen::Index cxuColumnOf(const NetworkEstimator& est, const CarryPrior& cp) {
    try {
        switch (cp.kind) {
            case SharedParamKind::Clock:     return est.clockColumn(cp.sat);
            case SharedParamKind::PhaseBias: return est.phaseBiasColumn(cp.sat, cp.signal);
            case SharedParamKind::CodeBias:  return est.codeBiasColumn(cp.sat, cp.signal);
            default:                         return -1;
        }
    } catch (...) {}
    return -1;
}

/**
 * @brief Indexes the carried entries by their row in the stashed block, and records the scalar inflation of the entries that have no row.
 * @param ctx The run context.
 * @param ep The epoch's exact coupling inputs (written: P, p_of_key, s_of_p, route_p, clk_p, cc_p, q_outside).
 * @param pcc The stashed block.
 * @param log Logger for the one warning of a carried entry without a typed identity.
 * @return The carried entry of each row of the block (null for a row with no carried entry).
 */
std::vector<const CarryPrior*> cxuIndexCarriedKeys(NetworkRunContext& ctx, CouplingExactEpoch& ep, const SharedCarryCov& pcc,
                                                   spdlog::logger& log) {
    const int np = static_cast<int>(pcc.P.rows());
    ep.P = pcc.P;
    ep.p_of_key.clear();
    ep.s_of_p.assign(static_cast<std::size_t>(np), -1);
    ep.route_p.assign(static_cast<std::size_t>(np), static_cast<int>(CouplingExactDRoute::Skipped));
    ep.clk_p.assign(static_cast<std::size_t>(np), 0);
    ep.cc_p.assign(static_cast<std::size_t>(np), '\0');
    std::vector<const CarryPrior*> cp_of_p(static_cast<std::size_t>(np), nullptr);
    for (const CarryPrior& cp : ctx.carry.prev_carry) {
        if (cp.kind == SharedParamKind::VtecSh) continue;
        const std::string key = sharedCarryKey(cp.kind, cp.sat, cp.signal);
        const auto rit = pcc.row.find(key);
        if (rit == pcc.row.end() || static_cast<int>(rit->second) >= np) {
            // A leftover (the fold's diagonal route): its inflation is the scalar fallback
            // of the rows' terms on it.
            CouplingExactDRoute r;
            const double v = cxuRowsVar(ctx, cp, r);
            // A text that is not a typed identity gets no entry: counted and warned once, and the
            // rows then treat the term as not stashed (its default inflation).
            if (std::isfinite(v)) {
                const std::optional<CarryKey> ck = carryKeyCounted(cp.kind, cp.sat, cp.signal, ctx.counters, &log);
                if (ck) ep.q_outside[*ck] = std::max(0.0, v - cp.var);
            }
            continue;
        }
        cp_of_p[rit->second] = &cp;
    }
    return cp_of_p;
}

/**
 * @brief Selects the keys that enter S (present in the layout, at a positive decided variance) and routes the others to D; forms the
 *        variance increment q of each S key against the stashed diagonal.
 * @param ctx The run context.
 * @param est The estimator.
 * @param ep The epoch's exact coupling inputs (written: p_of_key, clk_p, cc_p, route_p, s_of_p, p_of_s, col_of_s).
 * @param pcc The stashed block.
 * @param cp_of_p The carried entry of each row of the block.
 * @param qs Out: the variance increment of each S key.
 * @param sh Out: the carried value of each S key.
 * @param log Logger for the one warning of a carried entry without a typed identity.
 */
void cxuSelectS(NetworkRunContext& ctx, const NetworkEstimator& est, CouplingExactEpoch& ep, const SharedCarryCov& pcc,
               const std::vector<const CarryPrior*>& cp_of_p, std::vector<double>& qs, std::vector<double>& sh,
               spdlog::logger& log) {
    const int np = static_cast<int>(pcc.P.rows());

    for (int p = 0; p < np; ++p) {
        const CarryPrior* cp = cp_of_p[static_cast<std::size_t>(p)];
        if (!cp) continue;                   // a dense row with no carried entry: D (Skipped)
        // A text that is not a typed identity gets no entry: counted and warned once, and the rows
        // and the readers then treat the key as not stashed.
        const std::optional<CarryKey> key = carryKeyCounted(cp->kind, cp->sat, cp->signal, ctx.counters, &log);
        if (key) ep.p_of_key[*key] = p;
        ep.clk_p[static_cast<std::size_t>(p)] = (cp->kind == SharedParamKind::Clock) ? 1 : 0;
        // The constellation letter is read for clock rows only (their sat is a satellite).
        ep.cc_p[static_cast<std::size_t>(p)]  =
            cp->sat.empty() ? '\0' : letterOfSat(cp->sat);
        CouplingExactDRoute route;
        const double var_eff = cxuRowsVar(ctx, *cp, route);
        if (!std::isfinite(var_eff)) {
            ep.route_p[static_cast<std::size_t>(p)] = static_cast<int>(route);
            continue;
        }
        const Eigen::Index col = cxuColumnOf(est, *cp);
        if (col < 0) {
            ep.route_p[static_cast<std::size_t>(p)] = static_cast<int>(CouplingExactDRoute::Departed);
            continue;
        }
        double q = var_eff - pcc.P(p, p);    // the fold sets the diagonal of P to var_eff
        // (the seam's level noise is inside var_eff through the decision, like the fold's)
        if (q < 0.0) {
            ++ctx.counters.cxu_q_negative;
            q = 0.0;
        }
        ep.route_p[static_cast<std::size_t>(p)] = static_cast<int>(CouplingExactDRoute::Present);
        ep.s_of_p[static_cast<std::size_t>(p)] = static_cast<int>(ep.p_of_s.size());
        ep.p_of_s.push_back(p);
        ep.col_of_s.push_back(col);
        qs.push_back(q);
        sh.push_back(cp->value);
    }
}

/**
 * @brief Counts the routes of every key and sets the increment and value vectors of S and the stash stamp.
 * @param ctx The run context.
 * @param ep The epoch's exact coupling inputs (written: q_s, shat_s, stash_s).
 * @param pcc The stashed block.
 * @param qs The variance increment of each S key.
 * @param sh The carried value of each S key.
 */
void cxuFinishS(NetworkRunContext& ctx, CouplingExactEpoch& ep, const SharedCarryCov& pcc,
                  const std::vector<double>& qs, const std::vector<double>& sh) {
    const int np = static_cast<int>(pcc.P.rows());

    for (int p = 0; p < np; ++p) {
        const int r = ep.route_p[static_cast<std::size_t>(p)];
        if (r == static_cast<int>(CouplingExactDRoute::Present)) ++ctx.counters.cxu_keys_s;
        else if (r >= 0 && r < kCouplingExactRoutes) ++ctx.counters.cxu_keys_d[r];
    }
    ep.q_s    = Eigen::Map<const Eigen::VectorXd>(qs.data(), static_cast<Eigen::Index>(qs.size()));
    ep.shat_s = Eigen::Map<const Eigen::VectorXd>(sh.data(), static_cast<Eigen::Index>(sh.size()));
    ep.stash_s = ctx.carry.cxu_stash_s;
}

/**
 * @brief The off-diagonal half of a switch-on seam's level noise (the fold adds the same between the satellite's clock and phase-bias keys).
 * @param ctx The run context.
 * @param ep The epoch's exact coupling inputs (written: q_off).
 * @param cp_of_p The carried entry of each row of the block.
 */
void cxuSeamNoise(NetworkRunContext& ctx, CouplingExactEpoch& ep, const std::vector<const CarryPrior*>& cp_of_p) {
    // Between a satellite's clock and phase-bias keys, as the dense fold adds it, from the decision's seam
    // noise (has_seam: a clock or phase bias of a seam satellite that is not a reinit).
    ep.q_off.clear();
    if (!ctx.carry.clm_seam_q.empty()) {
        const Eigen::Index nS = ep.nS();
        const auto seamCp = [&](Eigen::Index a) -> const CarryPrior* {
            const CarryPrior* c = cp_of_p[static_cast<std::size_t>(ep.p_of_s[static_cast<std::size_t>(a)])];
            return (c && c->fold.has_seam) ? c : nullptr;
        };
        for (Eigen::Index a = 0; a < nS; ++a) {
            const CarryPrior* ca = seamCp(a);
            if (!ca) continue;
            for (Eigen::Index b = 0; b < nS; ++b) {
                if (b == a) continue;
                const CarryPrior* cb2 = seamCp(b);
                if (cb2 && cb2->sat == ca->sat)
                    ep.q_off.emplace_back(static_cast<int>(a), static_cast<int>(b), ca->fold.seam_q_m2);
            }
        }
    }
}

/**
 * @brief The pairwise half of the pivot-frame clock noise, the same as the dense fold adds, so the rows are re-expressed with the fold's own Q_S.
 * @param ctx The run context.
 * @param ep The epoch's exact coupling inputs (written: q_off).
 * @param cp_of_p The carried entry of each row of the block.
 */
void cxuPivotFrameNoise(NetworkRunContext& ctx, CouplingExactEpoch& ep, const std::vector<const CarryPrior*>& cp_of_p) {
    // The pairwise half of the pivot-frame clock noise, the same as the dense fold
    // adds (its diagonal half is inside q_s through the decision), so the rows are
    // re-expressed with the fold's own Q_S.
    if (ctx.knobs.pfq_on) {
        const Eigen::Index nS = ep.nS();
        const auto pfqCp = [&](Eigen::Index a) -> const CarryPrior* {
            const CarryPrior* c = cp_of_p[static_cast<std::size_t>(ep.p_of_s[static_cast<std::size_t>(a)])];
            return (c && c->kind == SharedParamKind::Clock && c->fold.pfq_rate_m2ps > 0.0
                    && !c->sat.empty()) ? c : nullptr;
        };
        for (Eigen::Index a = 0; a < nS; ++a) {
            const CarryPrior* ca = pfqCp(a);
            if (!ca) continue;
            for (Eigen::Index b = 0; b < nS; ++b) {
                if (b == a) continue;
                const CarryPrior* cb2 = pfqCp(b);
                if (!cb2 || systemOfSat(cb2->sat) != systemOfSat(ca->sat)) continue;
                ep.q_off.emplace_back(static_cast<int>(a), static_cast<int>(b),
                                      pivotFrameCross(ca->fold.pfq_rate_m2ps, ca->fold.dt_applied_s,
                                                      cb2->fold.dt_applied_s));
                ++ctx.counters.pfq.cxu_pairs;
            }
        }
    }
}

/**
 * @brief Re-resolves the clock pivots in this epoch's layout; a pivot that left it keeps no entry, and the rows spread its deficit over present clocks.
 * @param ctx The run context.
 * @param est The estimator.
 * @param ep The epoch's exact coupling inputs (written: pivot).
 */
void cxuResolvePivots(NetworkRunContext& ctx, const NetworkEstimator& est, CouplingExactEpoch& ep) {
    const int np = static_cast<int>(ep.P.rows());

    // The pivots, re-resolved in this epoch's layout.  A pivot that left the layout keeps no entry: the rows
    // spread the deficit over the constellation's present clocks in S, and count an orphan when it has none.
    bool any_clk = false;
    for (int p = 0; p < np; ++p) any_clk = any_clk || ep.clk_p[static_cast<std::size_t>(p)];
    net::forEach(ctx.entities.constellations, &net::ConstellationState::cxu_pivot,
                 [&](System sys, const std::pair<std::string, double>& pv) {
                     try {
                         const Eigen::Index col = est.clockColumn(pv.first);
                         if (col >= 0) ep.pivot[rinexLetter(sys)] = {col, pv.second};
                     } catch (...) {}
                 });
    if (any_clk && ep.pivot.empty()) ++ctx.counters.cxu_pivot_missing;
}

/**
 * @brief Factors P_SS + Q_S, with the inverse over column blocks when network.parallel_coupling_prepare is armed (at identical bits).
 * @param run The run.
 * @param t The epoch time.
 * @param ep The epoch's exact coupling inputs (written: the factor).
 * @return true when the matrix factored; false after a warning (the rows take the coupling-carry route this epoch).
 */
bool cxuFactor(NetworkRun& run, const GnssTime& t, CouplingExactEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;

    // network.parallel_coupling_prepare: the factor's inverse over column blocks, at identical bits.
    const int cxu_threads = (run.config.getNetworkConfig().parallel_coupling_prepare
                             && run.setup.parallel_on) ? run.setup.n_threads : 1;
    const bool cxu_factored = couplingExactFactor(ep, cxu_threads);
    if (cxu_threads > 1 && cxu_factored)
        ++(ep.inverse_split ? ctx.counters.cxu_inverse_split : ctx.counters.cxu_inverse_declined);
    if (!cxu_factored) {
        ++ctx.counters.cxu_epochs_unfactored;
        log->warn("Network: P_SS + Q_S over {} carried key(s) did not factor at "
                  "TOW {:.1f}; the coupling rows take the coupling-carry route this epoch.",
                  ep.nS(), t.tow);
        return false;
    }
    return true;
}

}  // namespace

void networkInjectD2CarryPrior(NetworkRunContext& ctx, EpochWorkspace& ws,
                               NetworkRunTraces& traces, const GnssTime& t,
                               NetworkEstimator& est, bool datum_changed,
                               const std::set<char>& changed_consts, double dt,
                               bool within_epoch_armed,
                               const std::shared_ptr<spdlog::logger>& log, EpochEvents& events) {
    D2FoldEpoch d{ctx, ws, traces, t, est, datum_changed, changed_consts, dt, within_epoch_armed, log, events,
                  ctx.knobs.scoped_handover, ctx.knobs.cta_on, 0.0, ctx.knobs.readmit_seed_horizon_s, 0.0};
    // The per-key rules (the eq34 and anchored-election re-reference sets, the clock
    // oscillator, the registry's process noise, the reinit variance, the B4 floors and the
    // VCE apply factor) are in the decision made before PASS B
    // (network/state/CarryDisposition), whose carryFoldVarEff is the one
    // chain both branches below fold through, so the diagonal and the C1 dense fold cannot
    // drift apart: the dense branch's diagonal is var_eff, and the marginal prior on any one
    // state has to be identical either way.
    d2BeginEpoch(d);
    // A pivot handover skips the fold, except under network.scoped_handover_response, where the carry of the
    // unaffected constellations still folds and the per-key skip drops exactly the retired-datum keys.
    // The fold applies after the rank gate and before the solve; without carried entries it does nothing.
    const bool carry_folds = (!datum_changed || d.scoped_handover) && !ctx.carry.prev_carry.empty();
    if (carry_folds && !ctx.knobs.fullcov_on) d2FoldDiagonal(d);
    else if (carry_folds) d2FoldDense(d);
    d2EndEpoch(d);
}

void networkCouplingExactPrepare(NetworkRun& run, const NetworkEpoch& nep) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    // The frozen body declares or uses `ep`, so this definition names the parameter nep
    // (specification 3.2).
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const GnssTime& t = nep.se.time;
    double dt = nep.clock.carry_dt;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    // ---- End of the bindings ----
    CouplingExactEpoch& ep = ctx.carry.cxu_epoch;
    ep = CouplingExactEpoch{};
    if (!ctx.knobs.carry_cpl_exact) return;
    // Forget the previous epoch's rows' copy (rebuilt at the end once this epoch's
    // inputs are built).  No-op off.
    networkClockClonePrepare(ctx, {});
    ++ctx.counters.cxu_epochs;
    const SharedCarryCov& pcc = ctx.carry.prev_carry_cov;
    if (!ctx.carry.cxu_stash_valid || pcc.P.rows() == 0 || pcc.row.empty()) {
        ++ctx.counters.cxu_epochs_nostash;
        return;
    }
    const std::vector<const CarryPrior*> cp_of_p = cxuIndexCarriedKeys(ctx, ep, pcc, *log);
    std::vector<double> qs, sh;
    cxuSelectS(ctx, est, ep, pcc, cp_of_p, qs, sh, *log);
    cxuFinishS(ctx, ep, pcc, qs, sh);
    cxuSeamNoise(ctx, ep, cp_of_p);
    cxuPivotFrameNoise(ctx, ep, cp_of_p);
    cxuResolvePivots(ctx, est, ep);
    if (!cxuFactor(run, t, ep)) return;
    ++ctx.counters.cxu_epochs_built;
    // The rows' copy of this epoch with each cloned clock on its clone at Q = 0
    // (network/carry/ClockClone).  This epoch itself stays as built: the smoothed hold and the fold's
    // counters read it.  No-op off.
    networkClockClonePrepare(ctx, cp_of_p);
}

void networkInjectClockOscPrior(NetworkRunContext& ctx, EpochWorkspace& ws,
                                NetworkRunTraces& traces, const GnssTime& t,
                                NetworkEstimator& est,
                                const std::vector<std::string>& registered_clock_sats,
                                bool clk_model_warm, bool datum_changed,
                                const std::set<char>& changed_consts,
                                double pl_now_s, double dt, bool within_epoch_armed) {
    // Alias block (INC-4): the relocated body reads the former runNetwork() locals under
    // their original names.
    const double clk_model_q1 = ctx.knobs.clk_model_q1;
    const double clk_model_q2 = ctx.knobs.clk_model_q2;
    const double clk_model_max_gap = ctx.knobs.clk_model_max_gap;
    const bool   scoped_handover = ctx.knobs.scoped_handover;
    auto& clk_pred = ws.clk_pred;
    auto& cap_priors = ws.cap_priors;
    auto& clk_prior_info = ws.clk_prior_info;
    auto& anchor_info_trace = traces.anchor_info_trace;
    // Scope predicate (RTA-2), re-declared over the explicit (datum_changed,
    // changed_consts) parameters, with the same read points.
    const auto handover_affects = [&](const std::string& sat) {
        return datum_changed
            && datumChangeAffectsKey(sat, changed_consts, scoped_handover);
    };

    // --- Two-state oscillator clock carry-forward prior (network.clock_model) -----------
    // The satellite clock's prior comes from the physical clock model: predict
    // [offset, drift] forward and fold the offset (mean = drift-following prediction,
    // info = 1/predicted var).  Because the prediction is tight (cm level), the
    // post-solve innovation exposes a lock-in that the scalar random walk would freeze.
    // Skipped on a pivot handover (retired datum) and for the first warm epoch of each
    // satellite (no prediction until it is seeded).  Under
    // network.scoped_handover_response (RTA-2) a handover retires only the changed
    // constellations' datum, so only their satellites skip the prediction (they re-seed
    // from this epoch's new-datum solve in the post-solve update); oscillators of
    // unaffected constellations predict normally.  Off is byte-identical (the outer
    // gate reduces to !datum_changed, and the per-satellite skip cannot trigger inside
    // it).
    if (clk_model_warm && (!datum_changed || scoped_handover)) {
        std::vector<NetworkEstimator::SharedPrior> clkp;
        clkp.reserve(net::present(ctx.entities.sats, &net::SatelliteState::clock_osc));
        for (const std::string& sat : registered_clock_sats) {
            if (handover_affects(sat)) continue;  // retired-datum satellite, scoped mode only (RTA-2)
            const ClockOsc* it = net::getSat(ctx.entities.sats, sat, &net::SatelliteState::clock_osc);
            if (!it || !it->init) continue;
            // Predict over this satellite's true elapsed time, not the global epoch dt
            // (P0-3).  A satellite absent for several epochs (eclipse exclusion is on in
            // the clock-model config) would otherwise get an hours-old state predicted
            // over one dt of Q, a falsely tight prior.  Past the gap bound its carried
            // state is stale: the prior is dropped (reseed), so the clock re-acquires from
            // data and the a-priori anchor instead of an old value.  (Within the bound,
            // the Q·dt inflation over the true gap de-weights the prior, which limits
            // itself.)
            const double sat_dt = (it->t_last > 0.0)
                                      ? (pl_now_s - it->t_last) : std::max(0.0, dt);
            if (!(sat_dt >= 0.0) || sat_dt > clk_model_max_gap) {
                // Event for the stale-carry reseed, which is otherwise not reported (T5,
                // V2 blind spot).  It is edge-triggered by construction: the update
                // reseeds t_last, so the next epoch is fresh.
                traces.emitEvent(t, "T5_clock_model", "stale_prior_reseed", sat, "", sat_dt,
                          clk_model_max_gap, "reseed", "carry past gap");
                continue;   // stale → no prior, reseed (R11)
            }
            const ClockOscPred pr = clockOscPredict(*it, sat_dt,
                                                    clk_model_q1, clk_model_q2);
            if (!(pr.p00 > 0.0) || !std::isfinite(pr.x0)) continue;
            clk_pred[sat] = pr;
            NetworkEstimator::SharedPrior p;
            p.kind = SharedParamKind::Clock; p.sat = sat; p.signal = "";
            p.value = pr.x0; p.info = 1.0 / pr.p00;
            if (anchor_info_trace.is_open()) clk_prior_info[sat] = p.info;  // two-state clock-model prior info (B7)
            clkp.push_back(p);
        }
        est.contributionKind(ContributionKind::ClockOscillator);
        est.addSharedPrior(clkp);
        if (within_epoch_armed)
            networkCapturePriors(cap_priors, ws.cap_prior_kinds, clkp,
                                 ContributionKind::ClockOscillator);
    }
}

} // namespace GnssProcessor