/**
 * @file Coupling.cpp
 * @brief Conditional coupling-row builder (see the header).
 *
 * At decomposition step INC-7b the coupling code was moved unchanged from
 * Application::networkPassB_ (ApplicationNetworkAssembly.cpp): the six former [&]
 * lambdas became CouplingRowBuilder member functions whose captures are const
 * reference or value members, and the serial counter fold and the debug
 * dump became foldAndDumpCouplingRows.  The capture-to-member map is in the INC-7b
 * cut spec.
 */

#include "network/carry/Coupling.hpp"
#include "network/carry/PhaseBiasQClass.hpp"   // networkPhaseBiasQ

#include "network/solve/Estimator.hpp"   // est.clockColumn / phaseBiasColumn / codeBiasColumn / vtecCoeffColumn
#include "network/carry/SharedHistory.hpp"   // sharedHistoryRowTerms
#include "config/GnssConfigTypes.hpp"    // GlobalVtecShConfig::q_per_degree (couplingQ)
#include "filter/StateKeySchema.hpp"     // StateKeys::parseSatPhaseBiasKey (coupling-row dump)
#include "common/GnssIdentity.hpp"       // SatId, SignalId, ObsType: a term's typed identity

#include <spdlog/spdlog.h>               // debug dump of the coupling rows (log->info)
#include <fmt/format.h>                  // gauge-sum formatting in the coupling-row dump

#include <cassert>
#include <cmath>
#include <limits>            // NaN sentinel for a missing harvest pair (F3 buildLocalBlock)
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The run-end reports, the PASS B serial stages and the station steps below:
#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/assembly/Contributions.hpp"
#include "network/assembly/ParamInventory.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <tuple>
#include "network/carry/LevelingCarry.hpp"   // the ambiguity-carry helpers

namespace GnssProcessor {

namespace {

/// The row of a term in the satellite-signal table, by the rule @c net::satSignalKey applies to
/// the term's texts: an absent satellite is the no-satellite @c SatId{}, @p sat_wide or an absent
/// signal is the satellite-wide @c SignalId{}, and a signal has a row only when it is a phase
/// observable with a frequency digit and an upper-case attribute.
/// @param id       The term's identity.
/// @param sat_wide True for the satellite-wide row.
/// @return The row's identity, or @c std::nullopt when the signal has none.
std::optional<SatSignalId> sigRowOf(const CarriedId& id, bool sat_wide) {
    const SatId s = id.sat ? *id.sat : SatId{};
    if (sat_wide || !id.signal) return SatSignalId{s, SignalId{}};
    const SignalId& g = id.signal->signal;
    if (id.signal->type != ObsType::Phase || g.digit < '0' || g.digit > '9' || g.attribute < 'A'
        || g.attribute > 'Z')
        return std::nullopt;
    return SatSignalId{s, SignalId{s.sys, g.digit, g.attribute}};
}

/// The constellation letter of a term's satellite, or '\0' when it has none.
/// @param cs The term.
/// @return The letter.
char letterOfTerm(const CoupledShared& cs) { return cs.id.sat ? cs.id.sat->letter() : '\0'; }

/// The column of a term whose key is already built (@p key: carryKeyOf(cs.kind, cs.id), or none), as
/// CouplingRowBuilder::resolveSharedCol gives it: a satellite term with a key through the estimator's
/// typed index; SH-VTEC and a term without a key by text; -1 when the column is not registered.
Eigen::Index sharedColOfKeyed(const NetworkEstimator& est, const CoupledShared& cs,
                              const std::optional<CarryKey>& key) {
    // A satellite term with a typed key: the estimator's typed index, no key text and no throw
    // (-1 exactly where the text lookup below throws).
    if (cs.kind != SharedParamKind::VtecSh && key) return est.sharedColumnOf(key->packed);
    try {
        // SH-VTEC, and a term without a key (no identity): the lookups by text, as before.
        switch (cs.kind) {
            case SharedParamKind::Clock:     return est.clockColumn(cs.id.satText());
            case SharedParamKind::PhaseBias: return est.phaseBiasColumn(cs.id.satText(), cs.id.signalText());
            case SharedParamKind::CodeBias:  return est.codeBiasColumn(cs.id.satText(), cs.id.signalText());
            case SharedParamKind::VtecSh:
                return est.vtecCoeffColumn(cs.n, cs.m, cs.trig, cs.sh_layer);
        }
    } catch (...) {}
    return -1;  // departed (unregistered this epoch)
}

}  // namespace

Eigen::Index CouplingRowBuilder::resolveSharedCol(const CoupledShared& cs) const {
    // SH-VTEC never takes a key: it is looked up by its coefficient (n, m, trig, layer).
    const std::optional<CarryKey> key =
        cs.kind != SharedParamKind::VtecSh ? carryKeyOf(cs.kind, cs.id) : std::optional<CarryKey>{};
    return sharedColOfKeyed(est, cs, key);
}

double CouplingRowBuilder::couplingQ(const CoupledShared& cs) const {
    switch (cs.kind) {
        case SharedParamKind::Clock:     return q_clock;
        case SharedParamKind::CodeBias:  return q_cb;
        case SharedParamKind::PhaseBias:
            return (pb_q_classes != nullptr && pb_q_sats != nullptr)
                       ? networkPhaseBiasQ(*pb_q_classes, *pb_q_sats, cs.id.satText(), cs.id.signalText(), q_pb)
                       : q_pb;   // both set when a class or the band-5 drift estimate is armed
        case SharedParamKind::VtecSh: {
            // Per-layer q ladder.  It must stay consistent with the injector's
            // random-walk-toward-previous q (networkInjectShVtecPrior), which is the
            // same model expressed driver-side.
            const double q0 = (cs.sh_layer > 0) ? shc.layer2_q_per_degree
                                                : shc.q_per_degree;
            return (cs.n == 0) ? q0 : q0 / static_cast<double>(cs.n * cs.n);
        }
    }
    return 0.0;
}

void CouplingRowBuilder::tuGaugeRestore(
        std::vector<TuEnt>& ents,
        const std::map<std::pair<char, int>, double>* trunc_sum) const {
    std::map<std::pair<char, int>, std::pair<double, int>> deficit;
    for (const TuEnt& e : ents)
        if (e.cc && e.kind != SharedParamKind::VtecSh) {
            auto& d = deficit[{e.cc, static_cast<int>(e.kind)}];
            d.first += e.m_un - e.m_shr;
            ++d.second;
        }
    // A truncated column's coefficient was deleted, so its family's sum is
    // short by that coefficient.  This is the same kind of deficit the κ shrink opens
    // and is corrected the same way: seeding the deficit map with the truncated sums,
    // in addition to the present entries' shrink, restores Σ_family M to its harvest
    // value instead of to the surviving-present value.  A family with truncated mass
    // and no present recipient cannot be corrected this epoch; the row stays
    // gauge-variant for that family, and the miss is counted (cpl_gauge_orphan,
    // cpl_orphan_fam) rather than partially fixed (invariant #4).
    if (trunc_sum)
        for (const auto& [fam, s] : *trunc_sum) {
            if (s == 0.0) continue;
            const auto it = deficit.find(fam);
            if (it == deficit.end() || it->second.second == 0) {
                ++R.cpl_gauge_orphan;
                auto& o = R.cpl_orphan_fam[fam];
                ++o.first;
                o.second += std::abs(s);
                continue;
            }
            it->second.first += s;
            ++R.cpl_gauge_held;
        }
    for (TuEnt& e : ents)
        if (e.cc && e.kind != SharedParamKind::VtecSh) {
            const auto it = deficit.find({e.cc, static_cast<int>(e.kind)});
            if (it != deficit.end() && it->second.second > 0)
                e.m_shr += it->second.first
                         / static_cast<double>(it->second.second);
        }
}

bool CouplingRowBuilder::tuReinitSince(const CoupledShared& cs, double since_s) const {
    // The κ time update is not the only gate.  A column re-realized since
    // this row's harvest carries an unknown frame step in its stashed ŝ_prev, so
    // folding it as a full-weight present term injects that step as row bias,
    // whether or not the border time update is armed.
    if (!carry_cpl_tu && !carry_cpl_reinit) return false;
    const auto hit = [&](bool sat_wide) {
        const std::optional<SatSignalId> row = sigRowOf(cs.id, sat_wide);
        if (!row) return false;
        const std::map<SharedParamKind, double>* h =
            net::get(sat_signals, *row, &net::SatSignalState::tu_reinit);
        if (!h) return false;
        const auto it = h->find(cs.kind);
        return it != h->end() && it->second > since_s;
    };
    // On-path telemetry for the realization-step reinit widening (invariant #4).  The run's departed-term total
    // moves for many reasons and cannot show whether the per-signal widening acts;
    // this counter counts only the terms this rule diverts, i.e. where the exact
    // (kind, sat, signal) probe fires and the sat-wide probe would not.
    if (carry_cpl_reinit && cs.id.signal && hit(false) && !hit(true))
        ++R.cpl_reinit_diverted;
    // The clock-QC and datum-slip feeds mark a whole satellite (empty signal = sat-wide wildcard);
    // the other realization-step feeds mark one (sat, signal) family.  Probing the exact
    // key first and the wildcard second reproduces the sat-wide matching when only
    // the sat-wide feeds are populated.
    if (!carry_cpl_reinit) return hit(true);
    return hit(false) || (cs.id.signal && hit(true));
}

bool CouplingRowBuilder::readmitDiverted(const CoupledShared& cs) {
    // Re-admission re-coupling edge: a satellite-side column inside its
    // post-re-admission window takes the departed (q = ∞) route regardless of the
    // row's harvest time.  The column exists and is bound, but its realization is
    // still settling from the cold seed, so conditioning a stiff carried row on it
    // injects that settling as row bias (and F3's dense L⁻¹ then mixes it into every
    // ambiguity of the station block).
    if (!sats || cs.kind == SharedParamKind::VtecSh || !cs.id.sat) return false;
    const long long* until = net::get(*sats, *cs.id.sat, &net::SatelliteState::readmit_marg);
    if (!until || loop_ep >= *until) return false;
    ++R.cpl_readmit_diverted;
    return true;
}

ContributionKind localBlockColKind(const LocalBlockCol& c) {
    if (c.is_zwd)    return ContributionKind::BlockZwdCarry;
    if (c.is_iono)   return ContributionKind::BlockIonoCarry;
    if (c.is_rx_clk) return ContributionKind::BlockRxClockCarry;
    if (c.is_rx_cb)  return ContributionKind::BlockRxCbCarry;
    if (c.is_rx_pb)  return ContributionKind::BlockRxPbCarry;
    if (c.is_pc)     return ContributionKind::BlockPhaseColourCarry;
    if (c.is_rx_pos) return ContributionKind::BlockRxPositionCarry;
    return ContributionKind::BlockAmbiguityCarry;
}

void CouplingRowBuilder::buildCplRow(Eigen::Index col, double x_lin_val,
                                     const LocalCarry& lc, double var_eff,
                                     double gap, const SatId& sat, const SignalId& signal,
                                     RowVarParts* parts) {
    // Scalar path.  The loop body lives in scalarRowIngredients so that the
    // F3 block path shares it; the operations and their order are those of the
    // former inline sequence, so the scalar path is byte-identical to it.
    PendCplRow row;
    double sigma2 = 0.0;
    if (!scalarRowIngredients(col, x_lin_val, lc, var_eff, gap, row, sigma2, parts)) return;
    row.w = 1.0 / sigma2;
    row.tag = RowTag{ContributionKind::CouplingScalar, sat, signal};
    crows.push_back(std::move(row));
}

bool CouplingRowBuilder::takesExactRoute(const LocalCarry& lc) {
    // A row harvested at the stash the dense block belongs to takes the exact
    // route; any other row (harvested earlier, so its regression is on an older border
    // than P describes) keeps the time update's, counted.  Off: cxu is null.
    if (!cxu) return false;
    if (!cxu->ok) {
        ++R.cxu.rows_unfactored;
        return false;
    }
    if (std::abs(lc.last_seen_s - cxu->stash_s) <= 1e-6) return true;
    ++R.cxu.rows_stale;
    return false;
}

bool CouplingRowBuilder::scalarRowIngredients(Eigen::Index col, double x_lin_val,
                                              const LocalCarry& lc, double var_eff,
                                              double gap, PendCplRow& row, double& sigma2,
                                              RowVarParts* parts) {
    return takesExactRoute(lc) ? exactRowIngredients(col, x_lin_val, lc, var_eff, gap, row, sigma2, parts)
                               : timeUpdateRowIngredients(col, x_lin_val, lc, var_eff, gap, row, sigma2, parts);
}

bool CouplingRowBuilder::timeUpdateRowIngredients(Eigen::Index col, double x_lin_val,
                                                  const LocalCarry& lc, double var_eff,
                                                  double gap, PendCplRow& row, double& sigma2,
                                                  RowVarParts* parts) {
    row.local_col = col;
    double rhs = lc.value_abs - x_lin_val;   // (r̂_prev − r_lin)
    double dep_var = 0.0;                    // Σ_departed M_rj²·P_prev,jj
    double tu_var  = 0.0;                    // Σ_present M_rj²·κ_j·q_j·Δt
    std::vector<TuEnt> ents;                 // buffered present terms
    // With the gauge projection armed, every present term is emitted through
    // the buffer, so the restore also runs with the κ time update off.  The iteration
    // order is unchanged and departed terms never touch `rhs`, so the off path is
    // bit-identical.
    const bool buffer_all = carry_cpl_tu || carry_cpl_gauge;
    std::map<std::pair<char, int>, double> trunc;              // (cc,kind) → Σ truncated coeff
    // All three truncation branches below feed this map.  A column dropped
    // because it left the layout and a column forced onto the departed route (by a
    // reinit or frame step, or by the re-admission window) perturb the coefficient
    // vector in the same way.
    const auto note_trunc = [&](const CoupledShared& cs) {
        if (carry_cpl_gauge && cs.id.sat && cs.kind != SharedParamKind::VtecSh)
            trunc[{letterOfTerm(cs), static_cast<int>(cs.kind)}] += cs.coeff;
    };
    for (const CoupledShared& cs : lc.coupling) {
        const Eigen::Index c = resolveSharedCol(cs);
        if (c < 0) {                          // departed → marginalize into σ²
            dep_var += cs.coeff * cs.coeff * cs.p_prev;
            ++R.cpl_terms_departed;
            note_trunc(cs);
            continue;
        }
        // Re-admission re-coupling edge (network.readmit_coupling_marg_ep): the
        // returned satellite's columns take the departed route for K epochs (a column
        // re-registered after a gap is still settling).
        if (readmitDiverted(cs)) {
            dep_var += cs.coeff * cs.coeff * cs.p_prev;
            ++R.cpl_terms_departed;
            note_trunc(cs);
            continue;
        }
        // A column reinit-folded since this row's harvest is the q = ∞
        // limit of the time update and is fully marginalized (κ = 0), mirroring the
        // dense fold's decorrelation rule.
        if (tuReinitSince(cs, lc.last_seen_s)) {
            dep_var += cs.coeff * cs.coeff * cs.p_prev;
            ++R.cpl_terms_departed;
            note_trunc(cs);
            continue;
        }
        ++R.cpl_terms_present;
        if (carry_cpl_tu) {
            // Time update: the row observed u = r + M_rᵀs at harvest; the border has
            // since moved to s⁺ = s + w, w ~ N(0,Q).  Exact re-independence against
            // s⁺: shrink M' = κ·M_r (the coefficient and its ŝ_prev RHS term) and
            // inflate σ² by M²·κ·q·Δt = Mᵀ(P⁻¹+Q⁻¹)⁻¹M per column.
            const double qj = couplingQ(cs) * gap;
            double m = cs.coeff;
            if (qj > 0.0 && cs.p_prev > 0.0) {
                const double kap = cs.p_prev / (cs.p_prev + qj);
                tu_var += cs.coeff * cs.coeff * kap * qj;
                m = kap * cs.coeff;
                ++R.cpl_terms_shrunk;
            }
            ents.push_back(TuEnt{c, m, cs.coeff, cs.s_prev, letterOfTerm(cs), cs.kind});
            continue;
        }
        if (buffer_all) {   // unshrunk, but routed through the buffer
            ents.push_back(TuEnt{c, cs.coeff, cs.coeff, cs.s_prev, letterOfTerm(cs), cs.kind});
            continue;
        }
        row.shared.emplace_back(c, cs.coeff);
        rhs += cs.coeff * cs.s_prev;          // + M_rj·ŝ_prev,j
    }
    if (buffer_all) {
        tuGaugeRestore(ents, carry_cpl_gauge ? &trunc : nullptr);
        for (const TuEnt& e : ents) {
            row.shared.emplace_back(e.c, e.m_shr);
            rhs += e.m_shr * e.s_prev;
        }
    }
    // Off the exact route the history columns are not this row's
    // generation, so its history terms are marginalized at their harvest variance.
    if (shx) sharedHistoryRowTerms(*shx, lc, nullptr, dep_var, R.cxu);
    const RowVarParts vp{dep_var, tu_var, 0.0, false};
    sigma2 = rowVarSigma2(var_eff, vp);
    if (!(sigma2 > 0.0) || !std::isfinite(rhs)) return false;  // skip: σ² ≤ 0 or non-finite RHS
    row.y = rhs;
    if (parts) *parts = vp;
    return true;
}

namespace {

/// Per-constellation sums of one coupling row (a handful of letters), ascending by letter;
/// each sum is formed from 0.0 in the order its additions were made, as a std::map<char, double>
/// filled with operator[] += would hold it.
struct RowLetterSums {
    std::vector<std::pair<char, double>> sums;   ///< (letter, sum), ascending by letter

    /// @brief Forget every sum (a new row).
    void clear() { sums.clear(); }

    /// @brief Add @p d to letter @p cc.
    /// @param cc The constellation letter ('\0' for none).
    /// @param d  The addend.
    void add(char cc, double d) {
        auto it = std::lower_bound(sums.begin(), sums.end(), cc,
                                   [](const auto& e, char k) { return e.first < k; });
        if (it == sums.end() || it->first != cc) it = sums.insert(it, {cc, 0.0});
        it->second += d;
    }
};

}  // namespace

struct CouplingRowBuilder::ExactRowGather {
    std::vector<std::pair<Eigen::Index, double>> emit;   ///< (shared column, coefficient), no dense row
    RowLetterSums out_clk_def;   ///< Clock-family deficit of the terms outside the block.
    double rhs{0.0};             ///< The right-hand side so far.
    double dep_var{0.0};         ///< Σ M²·P_prev over the marginalized terms with no dense row.
    double tu_var{0.0};          ///< Σ M²·κ·q over the scalar terms (no dense row; SH).
};

bool CouplingRowBuilder::exactRowIngredients(Eigen::Index col, double x_lin_val,
                                             const LocalCarry& lc, double var_eff,
                                             double gap, PendCplRow& row, double& sigma2, RowVarParts* parts) {
    // The thread's storage, reused row to row; each piece is written whole before it is read.
    thread_local ExactRowGather w;
    thread_local std::vector<std::pair<int, double>> pterms;
    thread_local CouplingExactRow xr;
    thread_local Eigen::VectorXd coeffs;
    exactRowGather(x_lin_val, lc, gap, w, pterms);
    couplingExactRow(*cxu, pterms, xr);
    coeffs.setZero(est.numShared());
    row.local_col = col;
    if (!exactRowEmit(lc, var_eff, w, xr, coeffs, row.y, sigma2, parts)) return false;
    row.shared.clear();
    for (Eigen::Index c = 0; c < coeffs.size(); ++c)
        if (coeffs(c) != 0.0) row.shared.emplace_back(c, coeffs(c));
    return true;
}

void CouplingRowBuilder::exactRowGather(double x_lin_val, const LocalCarry& lc, double gap, ExactRowGather& w,
                                        std::vector<std::pair<int, double>>& pterms) {
    const CouplingExactEpoch& xe = *cxu;
    CouplingExactCounters& X = R.cxu;
    w.emit.clear();
    w.out_clk_def.clear();
    pterms.clear();
    RowLetterSums& out_clk_def = w.out_clk_def;
    double rhs = lc.value_abs - x_lin_val;   // (r̂_prev − r_lin)
    double dep_var = 0.0;
    double tu_var  = 0.0;
    for (const CoupledShared& cs : lc.coupling) {
        if (cs.kind == SharedParamKind::VtecSh) {
            // Never in the dense block: the time-update treatment, unchanged.
            ++X.terms_out_sh;
            const Eigen::Index c = resolveSharedCol(cs);
            if (c < 0 || tuReinitSince(cs, lc.last_seen_s)) {
                dep_var += cs.coeff * cs.coeff * cs.p_prev;
                ++R.cpl_terms_departed;
                continue;
            }
            ++R.cpl_terms_present;
            const double qj = couplingQ(cs) * gap;
            double m = cs.coeff;
            if (qj > 0.0 && cs.p_prev > 0.0) {
                const double kap = cs.p_prev / (cs.p_prev + qj);
                tu_var += cs.coeff * cs.coeff * kap * qj;
                m = kap * cs.coeff;
                ++R.cpl_terms_shrunk;
            }
            w.emit.emplace_back(c, m);
            rhs += m * cs.s_prev;
            continue;
        }
        // The term's carried key, from its typed identity (no parse); a term without a satellite
        // has no stashed row and no fold inflation.
        const std::optional<CarryKey> key = carryKeyOf(cs.kind, cs.id);
        const auto pit = key ? xe.p_of_key.find(*key) : xe.p_of_key.end();
        if (pit != xe.p_of_key.end()) {
            // A stashed dense key: the one rule (S updated, D re-attributed).
            pterms.emplace_back(pit->second, cs.coeff);
            const int s = xe.s_of_p[static_cast<std::size_t>(pit->second)];
            if (s >= 0) {
                ++X.terms_s;
                ++R.cpl_terms_present;
                if (std::abs(cs.s_prev - xe.shat_s(s)) > 1e-9) ++X.sprev_mismatch;
            } else {
                const int route = xe.route_p[static_cast<std::size_t>(pit->second)];
                if (route >= 0 && route < kCouplingExactRoutes) ++X.terms_d[route];
                ++R.cpl_terms_departed;
            }
            continue;
        }
        const char cc      = letterOfTerm(cs);
        const bool is_clk  = (cs.kind == SharedParamKind::Clock);
        const Eigen::Index c = sharedColOfKeyed(est, cs, key);   // the key built above (never SH-VTEC here)
        if (!(cs.p_prev > 0.0)) {
            // Datum-pinned: exactly known, kept as harvested.
            if (c < 0) {
                if (is_clk) out_clk_def.add(cc, cs.coeff);
                ++X.terms_out_departed;
                ++R.cpl_terms_departed;
                continue;
            }
            ++X.terms_pinned;
            ++R.cpl_terms_present;
            w.emit.emplace_back(c, cs.coeff);
            rhs += cs.coeff * cs.s_prev;
            continue;
        }
        if (c < 0 || tuReinitSince(cs, lc.last_seen_s) || readmitDiverted(cs)) {
            // No dense row and not carried into this epoch: marginalized, as the scalar path does.
            dep_var += cs.coeff * cs.coeff * cs.p_prev;
            if (is_clk) out_clk_def.add(cc, cs.coeff);
            ++X.terms_out_departed;
            ++R.cpl_terms_departed;
            continue;
        }
        // Present with no dense row (the fold's diagonal leftover): the time update's kappa at the
        // inflation the fold applies to that key, where the mirror has it.
        const auto qo = key ? xe.q_outside.find(*key) : xe.q_outside.end();
        const double qj = (qo != xe.q_outside.end()) ? qo->second : couplingQ(cs) * gap;
        double m = cs.coeff;
        if (qj > 0.0) {
            const double kap = cs.p_prev / (cs.p_prev + qj);
            tu_var += cs.coeff * cs.coeff * kap * qj;
            m = kap * cs.coeff;
            ++R.cpl_terms_shrunk;
        }
        if (is_clk) out_clk_def.add(cc, cs.coeff - m);
        ++X.terms_out_scalar;
        ++R.cpl_terms_present;
        w.emit.emplace_back(c, m);
        rhs += m * cs.s_prev;
    }
    w.rhs = rhs;
    w.dep_var = dep_var;
    w.tu_var = tu_var;
}

bool CouplingRowBuilder::exactRowEmit(const LocalCarry& lc, double var_eff, const ExactRowGather& w,
                                      const CouplingExactRow& xr, Eigen::Ref<Eigen::VectorXd> coeffs, double& y,
                                      double& sigma2, RowVarParts* parts) {
    const CouplingExactEpoch& xe = *cxu;
    CouplingExactCounters& X = R.cxu;
    if (!xr.ok) {
        ++X.rows_unfactored;
        return false;                        // non-finite update: the row is not emitted
    }
    double rhs = w.rhs;
    double dep_var = w.dep_var;
    // Every coefficient is added onto its column: the dense spread over S, a pinned term
    // and the pivot's deficit can land on one column.
    for (const auto& [c, m] : w.emit) coeffs(c) += m;
    for (Eigen::Index s = 0; s < xe.nS(); ++s) {
        const double m = xr.m_new(s);
        if (m == 0.0) continue;
        coeffs(xe.col_of_s[static_cast<std::size_t>(s)]) += m;
        rhs += m * xe.shat_s(s);
        X.shrink_abs_sum += std::abs(xr.m_s(s) - m);
    }
    // The row's terms on the clock clones (the rows' copy of the epoch has the
    // cloned clocks in S on their clones, at Q = 0).  Empty, and nothing counted, off.
    if (!xe.clone_s.empty()) {
        long long nt = 0;
        for (Eigen::Index s = 0; s < xe.nS(); ++s)
            if (xe.clone_s[static_cast<std::size_t>(s)] && xr.m_new(s) != 0.0) ++nt;
        X.terms_clone += nt;
        if (nt > 0) ++X.rows_clone;
    }
    // The clock-family deficit onto the constellation's pinned pivot: the row keeps its
    // harvest identity along the declared clock gauge (the only null direction the rank
    // gate declares here), so the gate sees the same null space as without the projection.
    // def starts each letter at 0.0 + d where it was a copy of d: the two differ only for d = -0.0,
    // which the d == 0.0 test below skips either way and whose sum with a non-zero addend is equal,
    // so no output moves.
    thread_local RowLetterSums def;
    def.clear();
    for (const auto& [cc, d] : xr.clk_deficit) def.add(cc, d);
    for (const auto& [cc, d] : w.out_clk_def.sums) def.add(cc, d);
    for (const auto& [cc, d] : def.sums) {
        if (d == 0.0) continue;
        const auto pv = xe.pivot.find(cc);
        if (pv == xe.pivot.end()) {
            // No clock column for the stash's pivot this epoch, or none recorded (a handover alone keeps the column):
            // spread the deficit evenly over the constellation's present clock columns in S,
            // which keeps the row's clock-family sum at its harvest value and so its
            // blindness to the declared gauge (the gauge restore, used only here).  With no
            // present clock of the constellation the row stays gauge-variant (counted).
            std::vector<Eigen::Index> cs;
            for (Eigen::Index s = 0; s < xe.nS(); ++s) {
                const int p = xe.p_of_s[static_cast<std::size_t>(s)];
                if (xe.clk_p[static_cast<std::size_t>(p)] && xe.cc_p[static_cast<std::size_t>(p)] == cc)
                    cs.push_back(s);
            }
            if (cs.empty()) {
                ++X.gauge_orphan;
                continue;
            }
            const double share = d / static_cast<double>(cs.size());
            for (Eigen::Index s : cs) {
                coeffs(xe.col_of_s[static_cast<std::size_t>(s)]) += share;
                rhs += share * xe.shat_s(s);
            }
            ++X.gauge_spread;
            continue;
        }
        coeffs(pv->second.first) += d;
        rhs += d * pv->second.second;
        ++X.gauge_held;
    }
    // The row's terms on the shared-history columns (constant, no walk, prior
    // mean 0, so the right-hand side does not move; no gauge member, so no deficit); a stale
    // generation or a column not registered marginalizes them.  No-op off.
    // The history adds come after every other addition; it takes the map form of the sums.
    if (shx) {
        std::map<Eigen::Index, double> emit_map;
        for (Eigen::Index c = 0; c < coeffs.size(); ++c)
            if (coeffs(c) != 0.0) emit_map.emplace(c, coeffs(c));
        sharedHistoryRowTerms(*shx, lc, &emit_map, dep_var, X);
        for (const auto& [c, m] : emit_map) coeffs(c) = m;
    }
    if (xr.var_raw < 0.0) ++X.var_negative;
    X.var_add_sum += xr.var_add;
    ++X.rows_exact;
    X.terms_emitted += static_cast<long long>((coeffs.array() != 0.0).count());
    const RowVarParts vp{dep_var, w.tu_var, xr.var_add, true};
    sigma2 = rowVarSigma2(var_eff, vp);
    if (!(sigma2 > 0.0) || !std::isfinite(rhs)) return false;
    y = rhs;
    if (parts) *parts = vp;
    return true;
}

void couplingRowBuilderArm(CouplingRowBuilder& cb, const NetworkRunContext& ctx) {
    // Re-admission re-coupling edge (network.readmit_coupling_marg_ep): the
    // open marginalization windows (written serially at the stash, read-only
    // here).
    if (ctx.knobs.readmit_marg_ep > 0 && net::present(ctx.entities.sats, &net::SatelliteState::readmit_marg) > 0) {
        cb.sats = &ctx.entities.sats;   // readmit_marg
        cb.loop_ep      = static_cast<long long>(ctx.counters.n_loop_epochs);
    }
    // The exact time update's epoch inputs (built serially before PASS B
    // by networkCouplingExactPrepare; read-only here).
    if (ctx.knobs.carry_cpl_exact) {
        // The rows read the copy with each cloned clock on its clone
        // when it was built this epoch (rows_on is false off and on any epoch it
        // was not); the exact time update's own epoch otherwise.
        cb.cxu       = ctx.carry.ccl.rows_on ? &ctx.carry.ccl.rows_epoch
                                             : &ctx.carry.cxu_epoch;
        cb.cxu_cross = ctx.knobs.carry_cpl_exact_cross;
        if (ctx.knobs.carry_cpl_shx) cb.shx = &ctx.carry.shx;
    }
    // The phase-bias process-noise classes (network.sat_phase_bias_q_classes): the coupling rows read each
    // phase-bias term's rate by its satellite's block (written at setup, read-only here).  Unarmed: q_pb.
    if (!ctx.knobs.pb_q_classes.empty() || ctx.knobs.pb_drift.enable) {   // the classes, or the band-5 drift
        cb.pb_q_classes = &ctx.knobs.pb_q_classes;
        cb.pb_q_sats    = &ctx.entities.sats;
    }
}

struct CouplingRowBuilder::BlockRow {
    const LocalBlockCol* c{nullptr};   ///< The column.
    double y{0.0};                     ///< The row's right-hand side.
    double sigma2{0.0};                ///< Its variance, Σ's diagonal.
    RowVarParts parts;                 ///< The parts of sigma2 besides the column's variance.
    CouplingExactRow xr;               ///< Its exact update, kept only for the pair term (ok false otherwise).
};

void CouplingRowBuilder::blockRows(const std::vector<LocalBlockCol>& cols, bool keep_update,
                                   std::vector<BlockRow>& rows, Eigen::MatrixXd& shared) {
    // The rows on the exact route are gathered first and updated together.  The storage is the thread's.
    struct Scratch {
        std::vector<ExactRowGather> gather;
        std::vector<std::vector<std::pair<int, double>>> pterms;
        std::vector<CouplingExactRow> xr;
    };
    thread_local Scratch w;
    std::vector<int> slot(cols.size(), -1);   // the column's place among the exact rows
    std::size_t n_exact = 0;
    for (std::size_t i = 0; i < cols.size(); ++i) {
        if (!takesExactRoute(*cols[i].lc)) continue;
        // Each grown by its own size: an allocation that fails here leaves lengths the next station can use.
        if (w.gather.size() <= n_exact) w.gather.resize(n_exact + 1);
        if (w.pterms.size() <= n_exact) w.pterms.resize(n_exact + 1);
        if (w.xr.size() <= n_exact) w.xr.resize(n_exact + 1);
        slot[i] = static_cast<int>(n_exact);
        exactRowGather(cols[i].x_lin, *cols[i].lc, cols[i].gap, w.gather[n_exact], w.pterms[n_exact]);
        ++n_exact;
    }
    if (n_exact > 0) couplingExactRows(*cxu, w.pterms, w.xr, n_exact);

    shared.setZero(est.numShared(), static_cast<Eigen::Index>(cols.size()));
    rows.clear();
    rows.reserve(cols.size());
    for (std::size_t i = 0; i < cols.size(); ++i) {
        const LocalBlockCol& c = cols[i];
        auto coeffs = shared.col(static_cast<Eigen::Index>(rows.size()));
        BlockRow g;
        g.c = &c;
        bool built = false;
        if (slot[i] >= 0) {
            const std::size_t k = static_cast<std::size_t>(slot[i]);
            built = exactRowEmit(*c.lc, c.var_eff, w.gather[k], w.xr[k], coeffs, g.y, g.sigma2, &g.parts);
            if (built && keep_update) g.xr = w.xr[k];
        } else {
            PendCplRow row;
            built = timeUpdateRowIngredients(c.col, c.x_lin, *c.lc, c.var_eff, c.gap, row, g.sigma2, &g.parts);
            g.y = row.y;
            for (const auto& [col, m] : row.shared) coeffs(col) = m;   // assigned, as at the append
        }
        if (!built) {
            coeffs.setZero();
            ++R.pl_blk_col_refused;
            if (c.is_pc) R.pc_refused.push_back(c.col);   // the injector backstops it
            if (c.is_rx_cb) R.rxcb_refused.push_back(c.col);   // not a fold
            if (c.is_rx_pos) R.pos_refused.push_back(c.col);   // the backstop row covers it
            continue;
        }
        // The ZWD column (B9-in-block) is counted only after it survives the scalar
        // screen, i.e. once it is a row of this block.  The caller cannot know that,
        // and counting at push time would report a refused ZWD as carried.
        if (c.is_zwd) ++R.pl_blk_zwd_cols;
        // A per-LOS iono column (I-in-block) follows the same rule for the same
        // reason: it is counted once it is a row of this block, not at push time.
        if (c.is_iono) ++R.pl_blk_iono_cols;
        // A receiver-clock-family column (RX-CLK-in-block) follows the same rule.
        // The ISB count is a sub-count, not a partition: an ISB column increments
        // both counters.
        if (c.is_rx_clk) {
            ++R.pl_blk_rxclk_cols;
            if (c.is_rx_isb) ++R.pl_blk_rxclk_isb_cols;
        }
        if (c.is_rx_cb) ++R.pl_blk_rxcb_cols;   // RXCB-IN-BLOCK, same rule
        if (c.is_rx_pb) ++R.pl_blk_rxpb_cols;   // the receiver phase bias in the block, same rule
        if (c.is_rx_pos) ++R.pl_blk_pos_cols;   // the station position offsets, same rule
        rows.push_back(std::move(g));
    }
    if (rows.size() < cols.size()) shared.conservativeResize(Eigen::NoChange, static_cast<Eigen::Index>(rows.size()));
}

bool CouplingRowBuilder::buildLocalBlock(const std::vector<LocalBlockCol>& cols) {
    // Local block (F3: the float vehicle, or network.phase_leveling_local_block; SPEC_amb_iono_split_overcount).
    //
    // (1) Per column, the row buildCplRow would have emitted for it (scalarRowIngredients): +1/local,
    //     the present shared terms (re-expressed by the exact update, or on the scalar route
    //     κ-shrunk by the time update and gauge-restored), the RHS, and σ² = var_eff +
    //     Σ_departed M²P_prev + Σ_present M²κqΔt, on the exact route plus its addend M'BM.  The
    //     departed terms stay per row, on Σ's diagonal, as on the scalar path.  A column refused
    //     by the scalar screen is dropped from the block and counted.
    assert(block.Hr.rows() == 0 && "one block per builder");
    const bool wsx = cxu_cross && cxu != nullptr && cxu->ok;
    std::vector<BlockRow> ing;
    PlBlockRaw blk;
    blockRows(cols, wsx, ing, blk.shared);
    const Eigen::Index n = static_cast<Eigen::Index>(ing.size());
    if (n == 0) return true;   // nothing to emit; the per-column route would emit nothing either
    // (2) Σ: the diagonal from (1); off the diagonal, the harvested conditional
    //     cross covariances (N_rr⁻¹)_{c_i c_j}, valid only when both entries were
    //     stashed at the same harvest (pointer-equal PlHarvestBlock: the same
    //     posterior at the same epoch).  Otherwise the pair is zeroed and counted.
    //     Σ is then block-diagonal by harvest stamp, each block a principal
    //     sub-matrix of one posterior, so Σ is PD by construction.  The M2 v2 VCE
    //     factor α² is already in var_eff (the diagonal), so the cross term scales
    //     by √(α_i²·α_j²); this is a congruence with a diagonal matrix and preserves
    //     PD.  The variance floor was applied to the diagonal only (raising a
    //     diagonal also preserves PD).  The q·gap term is on the diagonal only (a
    //     per-column random walk has no cross term).
    blk.rows.reserve(static_cast<std::size_t>(n));
    blk.Sigma = Eigen::MatrixXd::Zero(n, n);
    for (Eigen::Index i = 0; i < n; ++i) {
        const BlockRow& g = ing[static_cast<std::size_t>(i)];
        CplRowRaw r;
        r.local_col = g.c->col;
        r.rhs       = g.y;
        r.var_eff   = g.sigma2;
        r.tag       = RowTag{localBlockColKind(*g.c), g.c->sat, g.c->signal};
        blk.rows.push_back(std::move(r));
        blk.Sigma(i, i) = g.sigma2;
    }
    for (Eigen::Index i = 0; i < n; ++i) {
        const LocalBlockCol& ci = *ing[static_cast<std::size_t>(i)].c;
        const LocalCarry& li = *ci.lc;
        for (Eigen::Index j = i + 1; j < n; ++j) {
            const LocalBlockCol& cj = *ing[static_cast<std::size_t>(j)].c;
            const LocalCarry& lj = *cj.lc;
            double v = std::numeric_limits<double>::quiet_NaN();
            if (li.blk && li.blk == lj.blk && li.blk_idx >= 0 && lj.blk_idx >= 0
                && li.blk_idx < li.blk->C.rows() && lj.blk_idx < li.blk->C.cols()) {
                v = li.blk->C(li.blk_idx, lj.blk_idx);          // n_{c_i}(c_j)
                if (!std::isfinite(v)) v = li.blk->C(lj.blk_idx, li.blk_idx);   // n_{c_j}(c_i), the transpose read
            }
            if (!std::isfinite(v)) {
                ++R.pl_blk_pair_missing;
                // The ZWD's own missing pairs, split out of the aggregate
                // (B9-in-block).  A ZWD stashed without a harvest block (its harvest
                // threw, or the pl loop built none for this station) makes every
                // pair with it miss.  That is the signature of a carried ZWD that is
                // not coupled, and it is not visible in pl_blk_pair_missing alone.
                if (ci.is_zwd || cj.is_zwd) ++R.pl_blk_zwd_missing_cross;
                // The iono columns' own share, split out for the same reason
                // (I-in-block).  An iono entry stashed without a harvest block (its
                // per-column harvest threw, or the station built no block that
                // epoch) makes every pair with it miss.  A pair that is both
                // (iono, zwd) counts in both splits by design: neither counter
                // partitions pl_blk_pair_missing.
                if (ci.is_iono || cj.is_iono) ++R.pl_blk_iono_missing_cross;
                // The clock family's own share, split out for the same reason
                // (RX-CLK-in-block).  A clock entry stashed without a harvest block makes
                // every pair with it miss, which leaves a diagonal prior on the most
                // station-common direction.  A pair that is both (clock, zwd) or
                // (clock, iono) counts in both splits by design: no counter here
                // partitions pl_blk_pair_missing.
                if (ci.is_rx_clk || cj.is_rx_clk) ++R.pl_blk_rxclk_missing_cross;
                if (ci.is_rx_cb || cj.is_rx_cb) ++R.pl_blk_rxcb_missing_cross;   // RXCB-IN-BLOCK
                if (ci.is_rx_pb || cj.is_rx_pb) ++R.pl_blk_rxpb_missing_cross;   // the receiver phase bias
                continue;
            }
            if (ci.vce_fac != 1.0 || cj.vce_fac != 1.0) v *= std::sqrt(ci.vce_fac * cj.vce_fac);
            // A Gauss-Markov column's cross covariance transitions with it.
            if (ci.phi != 1.0 || cj.phi != 1.0) v *= ci.phi * cj.phi;
            blk.Sigma(i, j) = v;
            blk.Sigma(j, i) = v;
        }
    }
    // (2a) Cross terms (network.carry_coupling_exact_cross): the exact update's bracket
    //      between two rows that both took the exact route, M_i' B M_k (couplingExactCross,
    //      the term the per-row form drops; the cross-station half stays out).  Added after
    //      the harvested cross covariances; not scaled by the VCE factor, as the
    //      diagonal's own addend is not.  B is positive semi-definite, so the added matrix
    //      is a Gram matrix over the exact rows, and its diagonal is already on Σ's diagonal
    //      (each row's var_add).  A pair with a row on the time-update route takes nothing.
    if (wsx && n > 1) {
        CouplingExactCounters& X = R.cxu;
        bool any = false;
        for (Eigen::Index i = 0; i < n; ++i) {
            const BlockRow& gi = ing[static_cast<std::size_t>(i)];
            for (Eigen::Index k = i + 1; k < n; ++k) {
                const BlockRow& gk = ing[static_cast<std::size_t>(k)];
                if (!gi.xr.ok || !gk.xr.ok) {
                    ++X.cross_pairs_skipped;
                    continue;
                }
                const double v = couplingExactCross(*cxu, gi.xr, gk.xr);
                if (!std::isfinite(v)) {
                    ++X.cross_pairs_skipped;
                    continue;
                }
                blk.Sigma(i, k) += v;
                blk.Sigma(k, i) += v;
                any = true;
                ++X.cross_pairs;
                X.cross_abs_sum += std::abs(v);
                const double den = std::sqrt(gi.sigma2 * gk.sigma2);
                const double rho = den > 0.0 ? std::abs(v) / den : 0.0;
                const int cls = (gi.c->is_rx_cb || gk.c->is_rx_cb) ? 1 : 0;
                ++X.cross_rho_hist[cls][CouplingExactCounters::crossRhoBin(rho)];
                if (rho > X.cross_rho_max[cls]) X.cross_rho_max[cls] = rho;
            }
        }
        if (any) ++X.cross_blocks;
    }
    // (3) Whiten: Σ = LLᵀ (ridge retry inside), rows L⁻¹·[I | M | y] at unit weight.
    //     A non-SPD factor after the retry (or a kept-row count other than n)
    //     buffers nothing and returns false; the caller then emits the per-column
    //     rows and counts the fallback (invariant #4).
    PendCplBlock rows;
    std::vector<Eigen::Index> kept;
    if (!whitenLocalBlock(blk, /*skip=*/{}, R.A_r.cols(), R.A_s.cols(), rows.Hr, rows.Hs, rows.z, kept)
        || static_cast<Eigen::Index>(kept.size()) != n)
        return false;
    // (4) The n whitened rows wait in `block`, behind the scalar rows pending so far.  L⁻¹ is lower
    //     triangular, so row k has local entries on block columns 0..k; its primary column is block column k.
    blk.row0 = static_cast<Eigen::Index>(crows.size());
    block = std::move(rows);
    // The position columns' variance parts, for an opening in the in-epoch re-solve (the rows of a block
    // that was not positive definite are not kept: their fallback records its own).
    for (const BlockRow& g : ing)
        if (g.c->is_rx_pos) R.pos_var_parts.emplace_back(g.c->col, g.parts);
    R.pl_blk = std::move(blk);
    ++R.pl_blk_blocks;
    R.pl_blk_rows += n;
    ++R.pl_blk_hist[n < 10 ? 0 : n < 25 ? 1 : n < 50 ? 2 : n < 75 ? 3 : 4];
    if (n > R.pl_blk_max_dim) R.pl_blk_max_dim = n;
    return true;
}

void CouplingRowBuilder::appendCouplingRows() {
    // Batch-append the coupling rows to this station's block (grown once, as in networkAppendShIonoRows).
    // The coupling lives entirely in R.A_s/R.A_r, consumed by addStation, and adds nothing to
    // R.carry_cols: that channel holds the diagonal priors only (ring-fix holds, an oracle pin, the
    // receiver code-bias rows outside the block), which the serial consume folds with addStationPrior.
    const Eigen::Index n_block = block.Hr.rows();
    const Eigen::Index add = static_cast<Eigen::Index>(crows.size()) + n_block;
    if (add == 0) return;
    const Eigen::Index m0 = R.A_s.rows();
    networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, add);
    R.cpl_row_start = m0;                       // within-epoch-RAIM refloat handle
    R.cpl_row_local_cols.clear();
    R.cpl_row_local_cols.reserve(static_cast<std::size_t>(add));
    const auto named = [&](Eigen::Index local_col, const RowTag& tag) {   // in the order of the rows
        R.cpl_row_local_cols.push_back(local_col);
        R.row_tags.push_back(tag);
    };
    const auto append_scalar = [&](std::size_t from, std::size_t to, Eigen::Index at) {
        for (std::size_t k = from; k < to; ++k, ++at) {
            const PendCplRow& row = crows[k];
            R.A_r(at, row.local_col) = 1.0;
            for (const auto& [c, m] : row.shared) R.A_s(at, c) = m;
            R.w(at) = row.w;
            R.y(at) = row.y;
            named(row.local_col, row.tag);
        }
    };
    // The block stands behind the scalar rows that were pending when it was built.
    const std::size_t before = n_block > 0 ? static_cast<std::size_t>(R.pl_blk.row0) : crows.size();
    append_scalar(0, before, m0);
    if (n_block > 0) {
        const Eigen::Index at = m0 + R.pl_blk.row0;
        R.A_r.middleRows(at, n_block) = block.Hr;
        R.A_s.middleRows(at, n_block) = block.Hs;
        R.w.segment(at, n_block).setOnes();     // unit-information whitened rows
        R.y.segment(at, n_block) = block.z;
        for (const CplRowRaw& r : R.pl_blk.rows) named(r.local_col, r.tag);
    }
    append_scalar(before, crows.size(), m0 + static_cast<Eigen::Index>(before) + n_block);
}

void foldAndDumpCouplingRows(bool carry_cpl_cond,
                            const std::vector<StationAssembly>& asm_res,
                            const NetworkEstimator& est,
                            const std::vector<std::string>& registered_clock_sats,
                            const std::set<std::string>& shared_phase_keys,
                            const std::vector<std::pair<std::string, std::string>>& registered_code_keys,
                            double tow,
                            const std::shared_ptr<spdlog::logger>& log,
                            long long& n_cpl_terms_present,
                            long long& n_cpl_terms_departed,
                            long long& n_cpl_terms_shrunk,
                            long long& n_cpl_gauge_held,
                            long long& n_cpl_gauge_orphan,
                            long long& n_cpl_reinit_diverted,
                            long long& n_cpl_readmit_diverted,
                            int& n_cpl_row_dump,
                            std::map<std::pair<char,int>, std::pair<long long,double>>*
                                cpl_orphan_fam_total) {
    // Coupling observability: fold the per-station coupling-term
    // counts into the run totals.  Serial: the parallel produce writes only its own
    // slot.
    if (carry_cpl_cond) {
        std::map<std::pair<char,int>, std::pair<long long,double>> ep_orphans;
        for (const StationAssembly& Rc : asm_res) {
            n_cpl_terms_present  += Rc.cpl_terms_present;
            n_cpl_terms_departed += Rc.cpl_terms_departed;
            n_cpl_terms_shrunk   += Rc.cpl_terms_shrunk;
            n_cpl_gauge_held     += Rc.cpl_gauge_held;
            n_cpl_gauge_orphan   += Rc.cpl_gauge_orphan;
            n_cpl_reinit_diverted += Rc.cpl_reinit_diverted;
            n_cpl_readmit_diverted += Rc.cpl_readmit_diverted;
            for (const auto& [fam, o] : Rc.cpl_orphan_fam) {
                auto& e = ep_orphans[fam];
                e.first  += o.first;
                e.second += o.second;
            }
        }
        // Orphan attribution: one log line per epoch that has any orphans, naming
        // the (constellation, kind) families with their counts and Σ|m|, so that
        // the run log carries the per-epoch attribution the run total cannot.
        if (!ep_orphans.empty()) {
            std::string detail;
            for (const auto& [fam, o] : ep_orphans) {
                const char* kind_s =
                    fam.second == static_cast<int>(SharedParamKind::Clock)     ? "CLK" :
                    fam.second == static_cast<int>(SharedParamKind::PhaseBias) ? "PB"  :
                    fam.second == static_cast<int>(SharedParamKind::CodeBias)  ? "CB"  : "SH";
                detail += fmt::format("{}{}|{}:{} (Σ|m| {:.3g})", detail.empty() ? "" : ", ",
                                      fam.first, kind_s, o.first, o.second);
                if (cpl_orphan_fam_total) {
                    auto& t = (*cpl_orphan_fam_total)[fam];
                    t.first  += o.first;
                    t.second += o.second;
                }
            }
            log->info("Network (coupling orphan attribution) tow {:.0f}: {} family-sum "
                      "orphan(s) this epoch — {} — truncated mass with no present "
                      "same-constellation recipient; the row stays gauge-dirty for that "
                      "family (no cross-constellation fallback by design).",
                      tow, std::accumulate(ep_orphans.begin(), ep_orphans.end(), 0LL,
                                           [](long long a, const auto& kv) { return a + kv.second.first; }),
                      detail);
        }
    }
    // Debug dump: the first assembled coupling rows of the run (weight, RHS,
    // A_s sparsity and magnitude), i.e. what addStation receives, for A/B-arm
    // comparison.  The budget n_cpl_row_dump spans the run; log-only.
    std::map<Eigen::Index, CoupledShared> cpl_col2desc_dbg;
    if (carry_cpl_cond && n_cpl_row_dump > 0) {
        for (const std::string& sat : registered_clock_sats) {
            try { CoupledShared d; d.kind = SharedParamKind::Clock;
                  d.id = carriedIdOf(sat, {}).value_or(CarriedId{});
                  cpl_col2desc_dbg.emplace(est.clockColumn(sat), std::move(d)); } catch (...) {}
        }
        for (const auto& pk : shared_phase_keys) {
            const auto parts = StateKeys::parseSatPhaseBiasKey(pk);
            if (!parts) continue;
            try { CoupledShared d; d.kind = SharedParamKind::PhaseBias;
                  d.id = carriedIdOf(parts->satellite, parts->signal).value_or(CarriedId{});
                  cpl_col2desc_dbg.emplace(
                      est.phaseBiasColumn(parts->satellite, parts->signal), std::move(d)); } catch (...) {}
        }
        for (const auto& kv : registered_code_keys) {
            try { CoupledShared d; d.kind = SharedParamKind::CodeBias;
                  d.id = carriedIdOf(kv.first, kv.second).value_or(CarriedId{});
                  cpl_col2desc_dbg.emplace(
                      est.codeBiasColumn(kv.first, kv.second), std::move(d)); } catch (...) {}
        }
    }
    if (carry_cpl_cond && n_cpl_row_dump > 0)
        for (size_t i = 0; i < asm_res.size() && n_cpl_row_dump > 0; ++i) {
            const StationAssembly& Rc = asm_res[i];
            if (!Rc.ok || Rc.cpl_row_start < 0) continue;
            const auto nrows = static_cast<Eigen::Index>(Rc.cpl_row_local_cols.size());
            for (Eigen::Index r = 0; r < nrows && n_cpl_row_dump > 0; ++r, --n_cpl_row_dump) {
                const Eigen::Index row = Rc.cpl_row_start + r;
                if (row >= Rc.A_s.rows()) break;
                const Eigen::Index nnz =
                    (Rc.A_s.row(row).array() != 0.0).count();
                // Exact-vanishing probe: a coupling row on a local column with no
                // data rows is absorbed completely by the free local in the Schur
                // elimination (it adds nothing to the reduced border, at any weight).
                const Eigen::Index lc = Rc.cpl_row_local_cols[static_cast<size_t>(r)];
                const Eigen::Index data_rows_on_col =
                    (Rc.A_r.col(lc).head(Rc.cpl_row_start).array() != 0.0).count();
                // Gauge diagnostic: Σ of the row's A_s coefficients over each
                // constellation's {clk, pb, cb} columns (the structural null
                // direction has weight +1 on each).  A gauge-invariant row has this
                // sum equal to minus its local's gauge weight: 0 for a local with no
                // gauge weight, −1 for a local moved by +1 under that constellation's
                // gauge (docs/record/SPEC_card1_coupling_carry.md §1).
                std::map<char, double> gsum;
                for (const auto& [col, d] : cpl_col2desc_dbg)
                    if (d.kind != SharedParamKind::VtecSh && col < Rc.A_s.cols()
                        && d.id.sat)
                        gsum[letterOfTerm(d)] += Rc.A_s(row, col);
                std::string gs;
                for (const auto& [cch, v] : gsum) gs += fmt::format("{}:{:+.3e} ", cch, v);
                log->info("Network (coupling-carry debug): TOW {:.1f} sta {} cplrow {} local_col {}: "
                          "w={:.9e} y={:.9e} A_s nnz={} max|A_s|={:.9e} data_rows_on_local={} "
                          "gauge_sums[{}]",
                          tow, i, r, lc, Rc.w(row), Rc.y(row), nnz,
                          nnz > 0 ? Rc.A_s.row(row).cwiseAbs().maxCoeff() : 0.0,
                          data_rows_on_col, gs);
            }
        }
}

double phaseBiasShiftOf(const std::map<std::pair<std::string, std::string>, double>& shift_sat,
                        const std::string& sat, const std::string& sig) {
    const auto bs = shift_sat.find({sat, sig});
    if (bs == shift_sat.end() || !std::isfinite(bs->second) || bs->second == 0.0) return 0.0;
    return bs->second;
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

/**
 * @brief Run-end section: the coupling carry.
 *
 * The coupling carry: the carry volume.
 *
 * Gate: `carry_cpl_cond`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkCouplingCarryRunEnd(const NetworkRunEndView& v) {
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const bool carry_cpl_cond = v.ctx.knobs.carry_cpl_cond;
    const bool carry_cpl_tu = v.ctx.knobs.carry_cpl_tu;
    const auto& n_cpl_stash = v.ctx.counters.n_cpl_stash;
    const auto& n_cpl_stash_empty = v.ctx.counters.n_cpl_stash_empty;
    const auto& n_cpl_harvest_fail = v.ctx.counters.n_cpl_harvest_fail;
    const auto& n_cpl_terms_present = v.ctx.counters.n_cpl_terms_present;
    const auto& n_cpl_terms_departed = v.ctx.counters.n_cpl_terms_departed;
    const auto& n_cpl_terms_shrunk = v.ctx.counters.n_cpl_terms_shrunk;

    if (carry_cpl_cond)
        log->info("Network: coupling-carry volume — stashes: {} with a regression, "
                  "{} EMPTY-regression (diagonal degrade), {} harvest failures; injected terms: "
                  "{} present, {} departed, {} kappa-shrunk (time-update {}).",
                  n_cpl_stash, n_cpl_stash_empty, n_cpl_harvest_fail,
                  n_cpl_terms_present, n_cpl_terms_departed, n_cpl_terms_shrunk,
                  carry_cpl_tu ? "ON" : "OFF");
    return 0;
}

/**
 * @brief Run-end section: coupling reinit sources and gauge projection.
 *
 * The coupling rows' realization-step reinit sources and their datum-gauge
 * projection.
 *
 * Gate: each section under its own condition, as in the teardown: `carry_cpl_cond &&
 * ctx.knobs.carry_cpl_reinit`; `carry_cpl_cond && ctx.knobs.carry_cpl_gauge`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkCouplingProjectionRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const bool carry_cpl_cond = v.ctx.knobs.carry_cpl_cond;
    const auto& n_cpl_terms_departed = v.ctx.counters.n_cpl_terms_departed;

    // Realization-step reinit readout, with its own denominator: the run-total
    // departed count moves for many reasons and cannot tell armed-and-working from
    // armed-and-inert.
    if (carry_cpl_cond && ctx.knobs.carry_cpl_reinit) {
        log->info("Network: realization-step reinit sources — {} coupling term(s) "
                  "diverted to the departed route by the WIDENED (kind,sat,signal) probe "
                  "(terms the legacy sat-wide probe would have folded as PRESENT, in a "
                  "retired frame).", ctx.counters.n_cpl_reinit_diverted);
        if (ctx.counters.n_cpl_reinit_diverted == 0)
            log->warn("Network: armed but diverted ZERO terms — no realization-step "
                      "mark ever coincided with a live coupling term on the same "
                      "(kind,sat,signal).  The diversion is INERT for this run: either no "
                      "re-reference occurred, or the feeds are miswired.  Check the "
                      "PBGAUGE / eq34 / datum-slip event counts before reading an A/B as "
                      "'no effect'.");
    }
    // Coupling-row datum-gauge projection readout.  The projection acts only on truncated rows off the
    // exact route, while the departed total also counts the exact rows' terms: "0 held / 0 orphan" with
    // departed terms > 0 is a miswire without the exact update, and with it can be a run of exact rows.
    if (carry_cpl_cond && ctx.knobs.carry_cpl_gauge) {
        log->info("Network (coupling gauge): coupling-row datum-gauge projection — {} "
                  "(constellation,kind) family sum(s) HELD at their harvest value against a "
                  "truncated column, {} ORPHANED (truncated mass with no present recipient — "
                  "those rows stayed gauge-dirty).",
                  ctx.counters.n_cpl_gauge_held, ctx.counters.n_cpl_gauge_orphan);
        if (ctx.counters.n_cpl_gauge_held == 0 && ctx.counters.n_cpl_gauge_orphan == 0
            && n_cpl_terms_departed > 0)
            log->warn("Network (coupling gauge): {} departed coupling term(s) were injected but the "
                      "gauge projection held NOTHING — the gauge projection is armed and inert.  Expected "
                      "causes: every departed term was VtecSh or had an empty satellite id "
                      "(both excluded by design), or the rows never reached the restore.  "
                      "Investigate before reading an A/B as 'no effect'.",
                      n_cpl_terms_departed);
        if (ctx.counters.n_cpl_gauge_orphan > 0) {
            // Orphan attribution: per-(constellation, kind) totals, so the run-end line
            // names where the gauge-dirty residue lives; per-epoch lines are in the run log
            // (the orphan attribution lines).  There is no recipient fallback, by design:
            // the sums are realized per constellation.
            std::string fam_detail;
            for (const auto& [fam, o] : ctx.counters.cpl_orphan_fam_total) {
                const char* kind_s =
                    fam.second == static_cast<int>(SharedParamKind::Clock)     ? "CLK" :
                    fam.second == static_cast<int>(SharedParamKind::PhaseBias) ? "PB"  :
                    fam.second == static_cast<int>(SharedParamKind::CodeBias)  ? "CB"  : "SH";
                fam_detail += fmt::format("{}{}|{}: {} (Σ|m| {:.3g})",
                                          fam_detail.empty() ? "" : ", ",
                                          fam.first, kind_s, o.first, o.second);
            }
            log->warn("Network (coupling gauge): {} family(ies) had truncated coefficient mass with NO "
                      "present column to carry it — the whole family departed at once, so the "
                      "row cannot be made gauge-invariant this epoch and still observes the "
                      "datum gauge.  This is the residue the gauge projection cannot remove; if it is a "
                      "large fraction of `held`, the carry is outliving its border.  "
                      "Attribution: [{}].",
                      ctx.counters.n_cpl_gauge_orphan, fam_detail);
        }
    }
    return 0;
}

// Run-end report of this subsystem: its sections in print order (
// declared in network/carry/Coupling.hpp).
int networkCouplingRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkCouplingCarryRunEnd,
        networkCouplingProjectionRunEnd
    });
}

// ---- End of the run-end reports ----

// ---- PASS B serial stages (generated by scripts/nom_pb1_cut.py) ----

void networkCouplingReinitHistory(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (generated by scripts/nom_pb1_cut.py,
    //      each line checked by scripts/nom_pb1_verify.py). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    double pl_now_s = ep.clock.pl_now_s;
    const std::set<std::pair<std::string, std::string>>& eq34_reref = ep.events.phase_datum.eq34_reref;
    // ---- End of the bindings ----
    // The alias lines of networkPassB_ this stage reads, verbatim.
    const bool   carry_cpl_tu   = ctx.knobs.carry_cpl_tu;  // border time update of the coupling rows at injection, κ shrink + M²κq inflation; requires carry_cpl_cond (enforced at load)
    const bool   carry_cpl_reinit = ctx.knobs.carry_cpl_reinit; // widen the reinit feed to the realization-step sources and honour it with κ off; requires carry_cpl_cond (enforced at load)
    const double clk_mon_reinit_sig = ctx.knobs.clk_mon_reinit_sig;  // >0: inflate-q to this σ; ≤0: hard skip-stash refloat
    auto& prev_carry = ctx.carry.prev_carry;
    net::NetworkEntities& entities = ctx.entities;   // written: sat_signals (tu_reinit)

    // Coupling-row time update (network.carry_coupling_time_update): record
    // the (kind, sat) shared keys whose carried state folds this epoch with the loose
    // clock-monitor reinit variance (the D2 inflate_q path: the stash marks the
    // flagged sat's clock and its phase- and code-bias entries, and under
    // network.cb_excursion_reinit an excursion satellite's code biases alone, so
    // mirroring the stash flags entry by entry reproduces the fold's exact
    // per-kind treatment).  A coupling term on such a column must not shrink-carry:
    // the reinit decorrelates the border column from its stashed value, so the term
    // is fully marginalized (κ=0, σ² += M²·P_prev), mirroring the dense fold's
    // decorrelation rule.  Kept as a history map (key → content time of the last
    // reinit fold): a coupling row injects against its own harvest time, so a reinit
    // inside a multi-epoch carry gap still marginalizes (a q=∞ segment anywhere
    // inside the gap composes to κ=0).  The Clock entry also covers the clock_model
    // on oscillator reinit (the clock never rides prev_carry there) and the
    // hard-refloat mode (clk_mon_reinit_sig ≤ 0 skip-stashes the flagged sat
    // entirely, so there is no prev_carry entry to mirror; all three kinds
    // decorrelate, matching the skip-stash).  Updated serially; PASS B only reads it.
    //
    // network.carry_coupling_reinit_sources widens both halves of this: the
    // key gains a signal field (empty = the satellite-wide wildcard that these
    // clock-QC feeds write, since they decorrelate a whole satellite kind by kind),
    // and the realization-step sources below join it.  Those are a different
    // failure: not a decorrelated variance but a frame step.  A phase-anchor
    // handover, an eq34 chain re-reference or a datum-slip PB re-realization each
    // erase the re-referenced family's own carry, yet every other carried local
    // keeps a coupling[] entry on that column holding a retired-frame ŝ_prev; folded
    // at full weight, that injects the step as row bias at conditional-variance
    // confidence.  The step is unknown (unlike the eq34 D4 S-transform, which knows
    // its own shift and re-bases the carry exactly), so the departed route is the only correct treatment.
    // Both reref sets are complete before this serial write and hence before PASS B reads it: the phase-datum
    // election fills them, after a tested network stop has added every carried phase bias to the anchor set.
    if (carry_cpl_tu || carry_cpl_reinit) {
        for (const CarryPrior& cp : prev_carry)
            if (cp.inflate_q)
                net::putSig(entities, cp.sat, "", &net::SatSignalState::tu_reinit)[cp.kind] = pl_now_s;
        for (const std::string& sat : net::satSet(ctx.entities.sats, &net::SatelliteState::prev_clock_refloat)) {
            net::putSig(entities, sat, "", &net::SatSignalState::tu_reinit)[SharedParamKind::Clock] = pl_now_s;
            if (!(clk_mon_reinit_sig > 0.0)) {
                net::putSig(entities, sat, "", &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = pl_now_s;
                net::putSig(entities, sat, "", &net::SatSignalState::tu_reinit)[SharedParamKind::CodeBias] = pl_now_s;
            }
        }
    }
    if (carry_cpl_reinit) {
        // The anchored-election handovers, with the phase biases a tested network stop leaves out
        // (networkRingFixNetworkStop), and the eq34 chain datum's re-references: both are sets of
        // (sat, signal), which is exactly the granularity at which a phase-bias datum is realized.
        for (const auto& [sat, sig] : ctx.carry.phase_anchor_reref)
            net::putSig(entities, sat, sig, &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = pl_now_s;
        for (const auto& [sat, sig] : eq34_reref)
            net::putSig(entities, sat, sig, &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = pl_now_s;
        // The datum-slip re-realization marks whole satellites (the slip is on the
        // pin-holder's arc, not on one signal), so it uses the satellite-wide
        // wildcard.
        for (const std::string& sat : net::satSet(ctx.entities.sats, &net::SatelliteState::datum_reref_pb))
            net::putSig(entities, sat, "", &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = pl_now_s;
    }
}

void networkLocalBlockTally(NetworkRunContext& ctx,
                           const std::vector<StationAssembly>& asm_res) {
    const bool   pl_local_block = ctx.knobs.pl_local_block; // station-wide jointly whitened local block at inject (F3); off = byte-identical
    // Block telemetry (F3: the float vehicle, or network.phase_leveling_local_block): keyed on the
    // resolved knob, not the live predicate, so an armed but inert posture still prints its zeros
    // at run end (invariant #4).
    if (pl_local_block)
        for (const StationAssembly& Rc : asm_res) {
            ctx.counters.n_pl_blk_blocks       += Rc.pl_blk_blocks;
            ctx.counters.n_pl_blk_rows         += Rc.pl_blk_rows;
            ctx.counters.n_pl_blk_marg_cols    += Rc.pl_blk_marg_cols;
            ctx.counters.n_pl_blk_pair_missing += Rc.pl_blk_pair_missing;
            ctx.counters.n_pl_blk_col_refused  += Rc.pl_blk_col_refused;
            ctx.counters.n_pl_blk_fallback     += Rc.pl_blk_fallback;
            // B9-in-block: same discipline (counted in the parallel produce, reduced here).
            ctx.counters.n_pl_blk_zwd_cols          += Rc.pl_blk_zwd_cols;
            ctx.counters.n_pl_blk_zwd_fallback_diag += Rc.pl_blk_zwd_fallback_diag;
            ctx.counters.n_pl_blk_zwd_missing_cross += Rc.pl_blk_zwd_missing_cross;
            // I-in-block: same discipline (counted in the parallel produce, reduced here).
            ctx.counters.n_pl_blk_iono_cols          += Rc.pl_blk_iono_cols;
            ctx.counters.n_pl_blk_iono_not_folded    += Rc.pl_blk_iono_not_folded;
            ctx.counters.n_pl_blk_iono_missing_cross += Rc.pl_blk_iono_missing_cross;
            ctx.counters.n_iono_blk_gap_drop         += Rc.pl_blk_iono_gap_drop;
            // RX-CLK-in-block: same discipline (counted in the parallel produce,
            // reduced here).  n_rxclk_carry_refused is not folded here: the jump
            // response fires at the serial harvest, where the one-step prediction
            // innovation exists.
            ctx.counters.n_pl_blk_rxclk_cols          += Rc.pl_blk_rxclk_cols;
            ctx.counters.n_pl_blk_rxclk_isb_cols      += Rc.pl_blk_rxclk_isb_cols;
            ctx.counters.n_pl_blk_rxclk_not_folded    += Rc.pl_blk_rxclk_not_folded;
            ctx.counters.n_pl_blk_rxclk_missing_cross += Rc.pl_blk_rxclk_missing_cross;
            ctx.counters.n_pl_blk_rxcb_cols           += Rc.pl_blk_rxcb_cols;
            ctx.counters.n_pl_blk_rxcb_not_folded     += Rc.pl_blk_rxcb_not_folded;
            ctx.counters.n_pl_blk_rxcb_missing_cross  += Rc.pl_blk_rxcb_missing_cross;
            ctx.counters.n_rxcb_blk_restored_skip     += Rc.pl_rxcb_restored_skip;
            // The receiver phase bias in the block: the same discipline.
            ctx.counters.n_pl_blk_rxpb_cols           += Rc.pl_blk_rxpb_cols;
            ctx.counters.n_pl_blk_rxpb_not_folded     += Rc.pl_blk_rxpb_not_folded;
            ctx.counters.n_pl_blk_rxpb_missing_cross  += Rc.pl_blk_rxpb_missing_cross;
            ctx.counters.n_rxpb_blk_no_block_skip     += Rc.pl_rxpb_no_block_skip;
            ctx.counters.n_rxclk_carry_gap_drop       += Rc.pl_blk_rxclk_gap_drop;
            for (int b = 0; b < 5; ++b)
                ctx.counters.n_pl_blk_hist[b] += Rc.pl_blk_hist[b];
            if (Rc.pl_blk_max_dim > ctx.counters.n_pl_blk_max_dim)
                ctx.counters.n_pl_blk_max_dim = Rc.pl_blk_max_dim;
        }
}

void networkCouplingTermTally(NetworkRunContext& ctx, const NetworkEstimator& est,
                              const std::vector<StationAssembly>& asm_res,
                              const std::vector<std::string>& registered_clock_sats,
                              const std::set<std::string>& shared_phase_keys,
                              const std::vector<std::pair<std::string, std::string>>& registered_code_keys,
                              const SyncedEpoch& se,
                              const std::shared_ptr<spdlog::logger>& log) {
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond; // conditional local carry, coupling rows; requires fullcov_on (enforced at load)
    auto& n_cpl_terms_present = ctx.counters.n_cpl_terms_present;
    auto& n_cpl_terms_departed = ctx.counters.n_cpl_terms_departed;
    auto& n_cpl_terms_shrunk = ctx.counters.n_cpl_terms_shrunk;
    auto& n_cpl_row_dump = ctx.counters.n_cpl_row_dump;

    // Coupling observability, serial and post-produce: fold the per-station coupling-term
    // counts into the run totals, plus the one-shot debug dump of the first few assembled
    // coupling rows (see network/carry/Coupling.hpp).
    // Latch the first warm epoch's present/departed split across this fold (§18.12).
    // A restore that reads its rows and then marginalizes most of their terms has
    // softened the rows (σ² += Sum M²·P_prev), rung 3's mechanism by another route,
    // and must be read as a failure even though every "restored" counter looks
    // normal.  Both names are run-total aliases into ctx.counters (see the alias block
    // at the top of this function), so the seam value is a difference bracketing this
    // one call, not anything the call returns.
    const long long cpl_p0 = n_cpl_terms_present, cpl_d0 = n_cpl_terms_departed;
    foldAndDumpCouplingRows(carry_cpl_cond, asm_res, est,
                            registered_clock_sats, shared_phase_keys, registered_code_keys,
                            se.time.tow, log,
                            n_cpl_terms_present, n_cpl_terms_departed, n_cpl_terms_shrunk,
                            ctx.counters.n_cpl_gauge_held, ctx.counters.n_cpl_gauge_orphan,
                            ctx.counters.n_cpl_reinit_diverted,
                            ctx.counters.n_cpl_readmit_diverted,
                            n_cpl_row_dump,
                            &ctx.counters.cpl_orphan_fam_total);
    if (ctx.carry.resume.cpl_census && carry_cpl_cond) {
        ctx.counters.n_resume_cpl_seam_present  = n_cpl_terms_present  - cpl_p0;
        ctx.counters.n_resume_cpl_seam_departed = n_cpl_terms_departed - cpl_d0;
    }
}

// ---- End of the PASS B serial stages ----

// ---- PASS B station steps (generated by scripts/nom_pb1b_cut.py) ----

void networkStationLocalBlock(StationCarryFrame& carry) {
    // ---- From the station build (generated by scripts/nom_pb1b_cut.py,
    //      each line checked by scripts/nom_pb1b_verify.py). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    double pl_now_s = build.clock.pl_now_s;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    const bool legacy_local_inject = carry.legacy_local_inject;
    const bool do_amb_carry = carry.do_amb_carry;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    CouplingRowBuilder& cb = carry.cb;
    std::vector<PlPend>& pl_pend = carry.pl_pend;
    std::vector<LocalBlockCol>& iono_bc = carry.iono_bc;
    std::vector<LocalBlockCol>& rxclk_bc = carry.rxclk_bc;
    std::vector<LocalBlockCol>& rxcb_bc = carry.rxcb_bc;
    std::vector<char>& rxcb_ifb = carry.rxcb_ifb;
    std::vector<LocalBlockCol>& rpb_bc = carry.rpb_bc;
    std::vector<LocalBlockCol>& pc_bc = carry.pc_bc;
    std::vector<LocalBlockCol>& pos_bc = carry.pos_bc;
    // The alias lines of networkPassB_ this function reads, verbatim.
    const double pl_max_gap_s  = ctx.knobs.pl_max_gap_s;
    // Record, per folded ambiguity column, the variance the fold actually used and the
    // route it took, into this station's own StationAssembly
    // (network.trace_amb_state).  Measure-only; when off the map is never touched, so the produce loop
    // pays one bool test per folded column.
    const bool   amb_state_tr  = ctx.knobs.trace_amb_state;
    const auto&  vce_apply     = ctx.carry.vce_apply;     // carry variance factor α², unity when off (M2 v2)
    // Live predicate for F3: the block's rows are conditional coupling rows (A_s/A_r) (the
    // loader warns that the knob is inert without them).  A single const bool, so the
    // off path never reaches a block branch.
    const bool   pl_blk_on = ctx.knobs.pl_blk_on;
    // ZWD carry random-walk process noise (m²/s): the in-block column here and the diagonal
    // row of the later step networkZwdCarryPrior (ZwdCarry.cpp) both read NetworkKnobs::zwdQEff
    // rather than a bare `zwd_q` alias, so a seam window's own q cannot be missed at one of them.
    // zwd_seam_live: the post-resume inject window is open.  Here it only selects that q (the
    // in-block column is gated on zwd_blk_on).  Stable across the parallel produce phase (the
    // countdown decrements serially at the post-solve harvest).  The unconditional capture of
    // the ZWD record on a snapshot-armed run (zwd_capture) is a build step of its own,
    // networkZwdRowCapture.
    const bool   zwd_seam_live = ctx.carry.zwd_seam_ep_left > 0;
    // The ZWD carry's effective RW q for this epoch's folds (see
    // docs/record/SPEC_event_harness.md §21.21).  network.zwd_carry_q is in the warm-resume
    // fingerprint (a continuous carry q must cold-start), while the seam response
    // that borrows its weight is not, by design, so without a separate knob the seam
    // window's stiffness could not be tuned on a resume leg.
    // network.zwd_seam_reseed_q (default -1 = unset) replaces it, and only while the
    // window is live: a continuous carry_zwd row of a non-resumed epoch never sees
    // it, and an unset knob leaves this exactly `zwd_q` (byte-identical).  The diagonal
    // row, this in-block column and the harvest's prior-residual census each resolve it
    // through zwdQEff from the same countdown (zwd_seam_ep_left), so they cannot
    // disagree about which q was folded.
    const double zwd_q_eff     = ctx.knobs.zwdQEff(zwd_seam_live);
    // Live predicate for B9-in-block (network.carry_zwd_in_block): the carried ZWD
    // column joins the F3 whitened block instead of folding as a diagonal coupling row
    // outside it.  Conjoined with pl_blk_on, so a station-epoch that takes the
    // per-column route (F3 off, coupling rows off) is never touched; there the ZWD
    // keeps its B9 row.  The loader already switches the arm off without carry_zwd and a station block (the
    // float vehicle's, or network.phase_leveling_local_block's); this is the live half of that gate.
    const bool   zwd_blk_on    = ctx.knobs.zwd_blk_on;
    const net::StationTable& sta_rows = ctx.entities.stations;   // zwd: read-only in the parallel build
    // ---- End of the bindings ----

    if (!(legacy_local_inject && do_amb_carry)) return;
    // With every in-block family off the six column lists are empty, so this predicate reduces
    // to `if (!pl_pend.empty())` (byte-identical).  With one on, it also admits a station whose
    // ambiguity set is entirely stale or absent but which has a live carry of that family (iono,
    // receiver clock, code bias or phase bias, phase colour, position): those columns still
    // whiten jointly among themselves, which is the correct prior, and the pl_pend-driven code
    // below is a no-op on an empty pl_pend.
    if (!pl_pend.empty() || !iono_bc.empty() || !rxclk_bc.empty()
        || !rxcb_bc.empty() || !rpb_bc.empty() || !pc_bc.empty() || !pos_bc.empty()) {
        bool blk_done = false;
        if (pl_blk_on) {
            // Local block (F3: the float vehicle, or network.phase_leveling_local_block;
            // SPEC_amb_iono_split_overcount): the station's admitted columns as
            // one jointly whitened block.  The tail (var floor, VCE factor) is
            // applied per ambiguity column exactly as the per-row routes apply it, on the
            // diagonal only, and the builder reads the harvested conditional
            // cross covariances for the off-diagonals (see buildLocalBlock).
            // Every carried entry of this station that is not in pl_pend (departed, reseed,
            // non-finite x_lin; on the leveling vehicle also stale or freed) is thereby
            // marginalized out of the block: invariant #7's decoupling edge,
            // counted here and never conditioned on.  A non-SPD factor falls
            // through to the per-column route below and is counted.
            std::vector<LocalBlockCol> bc;
            bc.reserve(pl_pend.size());
            for (const PlPend& p : pl_pend) {
                bc.push_back(LocalBlockCol{
                    p.col, x_lin(p.amb_idx), p.lc,
                    networkAmbCarryFinishVar(carry, p.var_eff, p.sat), p.gap,
                    vce_apply.factor(NetworkCarryVceApply::kPl, p.sat),
                    /*is_zwd=*/false, /*is_iono=*/false});
                // The column's identity, for its block row's tag.
                if (const auto col_sat = SatId::parse(p.sat)) {
                    bc.back().sat = *col_sat;
                    if (const auto col_sig = SignalId::fromObsCode(col_sat->sys, p.signal))
                        bc.back().signal = *col_sig;
                }
            }
            long long n_sta_carry = 0;   // read-only walk of this station's entries
            for (auto it = net::arcsOfStation(ctx.entities.arcs, static_cast<int>(i));
                 it != ctx.entities.arcs.end() && it->first.station.index == static_cast<int>(i);
                 ++it)
                if (it->second.amb) ++n_sta_carry;   // O8: the station's carry entries
            R.pl_blk_marg_cols += std::max<long long>(
                0, n_sta_carry - static_cast<long long>(pl_pend.size()));
            // B9-in-block (network.carry_zwd_in_block): the station's carried
            // ZWD as one more column of this same block.  A diagonal B9 row
            // asserts the ZWD direction outside the block, while every
            // ambiguity row inside it asserts that same station-common
            // direction implicitly: the ~n_LOS over-count of
            // SPEC_amb_iono_split_overcount §7 item 17 (which calls for
            // blocking all carried local columns), and the structural reason
            // the diagonal carry was falsified on the quiet bed.  Inside the
            // block the joint Σ carries the harvested (N_rr⁻¹) cross terms,
            // so the ZWD's overlap with the ambiguities is subtracted exactly.
            //
            // The predicates are the diagonal injector's own (the later step
            // networkZwdCarryPrior, ZwdCarry.cpp), re-read here (the behaviour is not
            // duplicated: that step skips its row when the block holding this column
            // factorized).  Two deliberate differences from an ambiguity column:
            //   * No networkAmbCarryFinishVar tail: the var floor and the VCE factor
            //     are keyed to the phase-leveling ambiguity family (α² is a
            //     per-satellite lookup), so the block's ZWD diagonal is the
            //     same zvar_eff the diagonal row would have used; vce_fac 1.0 leaves
            //     the cross terms unscaled.
            //   * It is recorded (R.pl_zwd / R.pl_zwd_present) here as well as
            //     in that step; the values are identical, and the
            //     harvest needs the record whichever route folded.
            bool zwd_pushed = false;
            if (zwd_blk_on) {
                const int ztidx = st.params.zwd;   // -1: the station has no wet-delay column
                if (ztidx >= 0) {
                    if (ztidx < x_lin.size()
                        && std::isfinite(x_lin(ztidx))) {
                        const auto zhit = h2local.find(ztidx);
                        if (zhit != h2local.end()) {
                            const Eigen::Index zcol =
                                static_cast<Eigen::Index>(zhit->second);
                            R.pl_zwd_present = true;   // record for the post-solve stash
                            R.pl_zwd = PlZwd{zcol, x_lin(ztidx)};
                            const auto* zit = net::get(sta_rows, StationId{static_cast<int>(i)},
                                                       &net::StationState::zwd);
                            if (zit != nullptr) {
                                const double zgap = pl_now_s - zit->last_seen_s;
                                if (zgap <= pl_max_gap_s) {
                                    const double zvar_eff =
                                        zit->var
                                        + zwd_q_eff * std::max(0.0, zgap);
                                    if (zvar_eff > 0.0) {
                                        bc.push_back(LocalBlockCol{
                                            zcol, x_lin(ztidx), &*zit,
                                            zvar_eff, std::max(0.0, zgap),
                                            /*vce_fac=*/1.0, /*is_zwd=*/true});
                                        zwd_pushed = true;
                                    }
                                }
                                // A gap refusal here is counted at the gate of
                                // the later step networkZwdCarryPrior, which
                                // it always reaches (ZwdGapSkip, once per entry).
                            }
                        }
                    }
                }
            }
            // I-in-block: the station's carried per-LOS iono columns as more
            // columns of this same block, pushed after the ZWD, so the whole
            // station (ambiguities, ZWD, iono) folds through one Cholesky and
            // every local-local overlap is subtracted by the harvested cross
            // terms rather than asserted twice.  Push order does not matter to
            // the algebra (Σ is symmetric and the pairing is by harvest-block
            // pointer, not by position).
            for (const LocalBlockCol& ic : iono_bc) bc.push_back(ic);
            // RX-CLK-in-block: the station's receiver-clock family as more
            // columns of this same block, so the whole station (ambiguities,
            // ZWD, iono, clock) folds through one Cholesky and every
            // local-local overlap is subtracted by the harvested cross terms
            // rather than asserted twice.  Push order does not matter to the
            // algebra (Σ is symmetric and the pairing is by harvest-block
            // pointer, not by position).
            for (const LocalBlockCol& rc : rxclk_bc) bc.push_back(rc);
            // RXCB-IN-BLOCK: the receiver code-bias columns next.
            for (const LocalBlockCol& cc : rxcb_bc) bc.push_back(cc);
            // The eq34 receiver phase-bias columns after them (empty without
            // network.phase_datum_eq34_rpb_in_block).
            for (const LocalBlockCol& pb : rpb_bc) bc.push_back(pb);
            // The phase-colour columns.
            for (const LocalBlockCol& pc : pc_bc) bc.push_back(pc);
            // The station position offsets last (empty without network.station_position_prior).
            for (const LocalBlockCol& pp : pos_bc) bc.push_back(pp);
            blk_done = bc.empty() ? true : cb.buildLocalBlock(bc);
            if (!blk_done) {
                ++R.pl_blk_fallback;
                // Record the failed block's dimension so the serial scatter
                // can warn with identities.
                // Kept here (produce-phase local) rather than logged here:
                // this loop runs in parallel, and a log from it would come
                // out in thread order.
                R.pl_blk_fallback_dim =
                    static_cast<long long>(bc.size());
            }
            // The block route's fold record, only on success: a
            // fallback re-emits every pending column through networkAmbCarryEmitRow
            // below, which records the route it actually took.  That
            // distinction is design risk #3 (a non-SPD factor changing the
            // vehicle on one station-epoch without notice), made visible per
            // arc instead of only as a run total.
            if (amb_state_tr && blk_done)
                for (const PlPend& p : pl_pend)
                    networkAmbStateNote(carry, p.sat, p.signal,
                                        networkAmbCarryFinishVar(carry, p.var_eff, p.sat),
                                        AmbFoldRoute::Block);
            // I-in-block degrade edge (invariant #4/#7): a non-SPD block means
            // the iono carries did not act this station-epoch.  Unlike the ZWD
            // there is no diagonal row to fall back to, by design, so this is a
            // real "carried nothing", not "carried it the old way" (the counter
            // name says so).
            if (!blk_done && !iono_bc.empty()) {
                R.pl_blk_iono_not_folded +=
                    static_cast<long long>(iono_bc.size());
            }
            // RX-CLK-in-block degrade edge (invariant #4/#7), read the same
            // way: a non-SPD block means the clock carries did not act this
            // station-epoch.  There is no diagonal row to fall back to, by
            // design, so this is a real "carried nothing".
            if (!blk_done && !rxclk_bc.empty()) {
                R.pl_blk_rxclk_not_folded +=
                    static_cast<long long>(rxclk_bc.size());
            }
            // RXCB-IN-BLOCK degrade edge (invariant #4/#7): no diagonal row to
            // fall back to, by design, so a non-SPD block means the receiver
            // code-bias carry did not act this station-epoch.
            if (!blk_done && !rxcb_bc.empty()) {
                R.pl_blk_rxcb_not_folded +=
                    static_cast<long long>(rxcb_bc.size());
            } else if (blk_done) {
                R.pl_cb_injected += static_cast<int>(rxcb_bc.size());
                // The receiver IFB columns that became rows of this
                // factorized block (a column the scalar screen refused is not one).
                for (std::size_t k = 0; k < rxcb_ifb.size(); ++k)
                    if (rxcb_ifb[k]
                        && std::find(R.rxcb_refused.begin(), R.rxcb_refused.end(),
                                     rxcb_bc[k].col) == R.rxcb_refused.end())
                        ++st.l5b.blk_folds;
            }
            // The receiver phase bias's degrade edge: no diagonal row to fall back to,
            // by design, so a non-SPD block means its carry did not act this station-epoch.
            if (!blk_done && !rpb_bc.empty())
                R.pl_blk_rxpb_not_folded += static_cast<long long>(rpb_bc.size());
            // A phase-colour column folded through the block unless the
            // scalar screen refused it; on a non-SPD block each column takes the
            // per-column route with the same predicted copy.  A column that folds
            // on neither route gets a backstop birth row after the carry section,
            // so the station block never loses the column's only prior.
            if (!pc_bc.empty()) {
                for (const LocalBlockCol& pc : pc_bc) {
                    if (blk_done) {
                        if (std::find(R.pc_refused.begin(), R.pc_refused.end(),
                                      pc.col) != R.pc_refused.end())
                            continue;
                        R.pc_folded.push_back(pc.col);
                        ++R.pc_block_folds;
                    } else {
                        const std::size_t n0 = cb.crows.size();
                        cb.buildCplRow(pc.col, pc.x_lin, *pc.lc, pc.var_eff, pc.gap,
                                       pc.sat, pc.signal);
                        if (cb.crows.size() > n0) {
                            R.pc_folded.push_back(pc.col);
                            ++R.pc_fallback_folds;
                        }
                    }
                }
            }
            // The station position offsets: folded through the block unless the scalar screen
            // refused the column; on a block that is not positive definite each takes the scalar
            // coupling row.  The fold is recorded per axis, and an axis that folded on neither
            // route takes the backstop row in networkStationPositionRows.
            for (const LocalBlockCol& pp : pos_bc) {
                std::size_t axis = 3;
                for (std::size_t a = 0; a < 3; ++a) {
                    const auto ph = h2local.find(st.params.position[a]);
                    if (ph != h2local.end() && static_cast<Eigen::Index>(ph->second) == pp.col) axis = a;
                }
                if (axis == 3) continue;
                if (blk_done) {
                    if (std::find(R.pos_refused.begin(), R.pos_refused.end(), pp.col)
                        == R.pos_refused.end())
                        R.pl_pos_folded[axis] = true;
                } else {
                    ++R.pl_blk_pos_not_folded;
                    const std::size_t n0 = cb.crows.size();
                    RowVarParts parts;
                    cb.buildCplRow(pp.col, pp.x_lin, *pp.lc, pp.var_eff, pp.gap, SatId{}, SignalId{}, &parts);
                    if (cb.crows.size() > n0) {
                        R.pl_pos_folded[axis] = true;
                        ++R.pos_fallback_rows;
                        R.pos_var_parts.emplace_back(pp.col, parts);
                    }
                }
            }
            // B9-in-block: when the ZWD was pushed and the block factorized, the diagonal
            // row of the later step networkZwdCarryPrior (ZwdCarry.cpp) must not also fire
            // (that would be the double count the in-block route removes), and network_zwd.csv's
            // `carried` flag reads 1 (also for a ZWD column the scalar screen refused).  On a
            // non-SPD block the flag stays false and the diagonal row runs, counted as
            // pl_blk_zwd_fallback_diag at that site; the fallback is the plain
            // diagonal behaviour, never "no ZWD memory".
            if (zwd_pushed && blk_done) {
                R.pl_zwd_in_block = true;
                R.pl_zwd_injected = true;   // a carry was actually folded (L7)
            }
        }
        if (!blk_done) {
            // The F3 fallback: the plain per-column route, tail and build in
            // the original visiting order.
            for (const PlPend& p : pl_pend) {
                const double var_eff = networkAmbCarryFinishVar(carry, p.var_eff, p.sat);
                networkAmbCarryEmitRow(carry, p.col, p.amb_idx, *p.lc, var_eff, p.gap,
                                       p.sat, p.signal);
            }
        }
    }
}

void networkCouplingRegionRows(StationCarryFrame& carry) {
    // ---- From the station build (generated by scripts/nom_pb1b_cut.py,
    //      each line checked by scripts/nom_pb1b_verify.py). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    CouplingRowBuilder& cb = carry.cb;
    // The alias lines of networkPassB_ this function reads, verbatim.
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond; // conditional local carry, coupling rows; requires fullcov_on (enforced at load)
    // ---- End of the bindings ----

    if (!carry_cpl_cond) return;
    // Batch-append this station's conditional coupling rows into
    // R.A_s/R.A_r (scalar per row, and the F3 block's whitened rows).
    cb.appendCouplingRows();
}

// ---- End of the PASS B station steps ----

} // namespace GnssProcessor
