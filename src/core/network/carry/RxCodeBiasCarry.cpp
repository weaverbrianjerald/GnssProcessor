/**
 * @file RxCodeBiasCarry.cpp
 * @brief The receiver code-bias carry family: the IFB re-coupling edge, the in-block columns, the diagonal priors and the RXCB-DATUM rows.
 *
 * The harvest half is the family's post-solve harvest, stash and prune, called by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.hpp).
 */

#include "network/carry/RxCodeBiasCarry.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/driver/Epoch.hpp"
#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "network/state/StationParams.hpp"   // the station's parameter set
#include "rinex/MultiRinexSync.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "rinex/MultiRinexSync.hpp"
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // ils::ilsFix, the producer-side network AR
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands)
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // prefit census, structural fuse
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate
#include "network/state/RunContext.hpp"    // ctx: knobs + carry state + service counters
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) + navAvailabilityGpsSeconds
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair
#include "slip/TurboEditResolver.hpp"   // per-signal MW+GF integer repair
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap / parseIfPairResetKey
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // identity reads (systemOfSat, ObservableId, ...), carriers
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"
#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads: Eigen is pinned to 1 thread inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <ctime>
#include <deque>
#include <random>
#include <limits>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/carry/LocalCarryHarvest.hpp"   // HarvestBorder, StationHarvestBlock
#include "network/diag/AmbStateTrace.hpp"   // AmbStateRow / ambStateNoteErase
#include "network/ar/AmbFloat.hpp"       // ambFloatBirthFloor
#include "network/qc/PriorResidual.hpp"    // prior-residual census
#include "network/solve/NormalEquations.hpp"
#include <spdlog/spdlog.h>

namespace GnssProcessor {

// ---- The process noise of a carried column ----

double rxCbCarryQ(const RxCbKey& key, double cb_q, double ebd_q) {
    return (ebd_q > 0.0 && RxIfbRule::governs(key)) ? ebd_q : cb_q;
}

double rxCbCarryQ(const std::string& key_text, double cb_q, double ebd_q) {
    if (!(ebd_q > 0.0)) return cb_q;
    const std::optional<RxCbKey> key = receiverCodeBiasKey(key_text);
    return key ? rxCbCarryQ(*key, cb_q, ebd_q) : cb_q;
}

// ---- PASS B station steps ----

StationStep networkRxIfbRecoupleEdge(StationBuild& build) {
    // ---- From the station build ----
    const NetworkRunContext& ctx = build.ctx;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----

    // The re-coupling edge of an estimated receiver IFB.  A
    // governed column back in the block after at least one loop epoch out of it,
    // with its carry entry still live, re-couples through that entry's stored
    // regression; counted, since its coupling row is gauge-restored per
    // (constellation, kind) and not per signal.  The carry map is read-only here.
    if (!ctx.param_inventory.rx_ifb.estimated_by_knob) return StationStep::Next;
    const long long ep = static_cast<long long>(ctx.counters.n_loop_epochs);
    for (const auto& [cb, cb_slot] : st.params.rx_cb) {
        if (!h2local.count(cb_slot)) continue;
        if (!RxIfbRule::governs(cb)) continue;
        const std::string cb_key = keyText(slotAt(st.params, cb_slot).ref);
        const auto lit = st.l5b.last_est_epoch.find(cb_key);
        if (lit != st.l5b.last_est_epoch.end() && lit->second < ep - 1
            && (net::get(ctx.entities.stations, StationId{static_cast<int>(i)},
                         &net::StationState::signals, cb_key, &net::StationSignalState::rx_cb) != nullptr))
            ++st.l5b.recouple;
        st.l5b.last_est_epoch[cb_key] = ep;
    }
    // The observation's own signal of every data row travels in its row tag
    // (R.row_tags, set by the split): the post-fit row writer reads it there.
    return StationStep::Next;
}

void networkRxCbBlockColumns(StationCarryFrame& carry) {
    // ---- From the station build ----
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
    const double rx_cb_q       = ctx.knobs.rx_cb_q;              // rx-CB carry RW process noise (m²/s)
    // RXCB-IN-BLOCK: the rx-CB columns ride the station's local
    // block with their border regression; the diagonal fold in networkRxCbPriors is then skipped for
    // every station-epoch (no diagonal fallback, as for the receiver clock).  The
    // loader guarantees the carry, the coupling rows and a local block; pl_blk_on is the
    // live half of that gate.
    const bool   rxcb_blk_on   = ctx.knobs.rxcb_blk_on;
    const net::StationTable& sta_rows = ctx.entities.stations;   // rx-CB carry: produce phase reads only
    // ---- End of the bindings ----

    if (!(legacy_local_inject && do_amb_carry)) return;
    // RXCB-IN-BLOCK: the station's carried receiver
    // code-bias columns as more columns of the same block.  The diagonal fold
    // at the conditional variance (N_rr^-1)_cc states the column given the
    // shared border as if it were known absolutely, so each epoch it
    // re-asserts the border along the column's regression on top of the dense
    // border carry that already holds that information (the level
    // information doubled per epoch on the sim bed).  Here the column is a
    // conditional coupling row (its regression on the border is harvested with
    // it) and its overlap with the station's ambiguities is the harvested
    // cross covariance.  The inject decision is the carry's gap bound
    // (rxCbInjectGate with the innovation test off): the diagonal route's
    // inject screen |value_abs - x_lin| compares the carry with a frozen
    // linearization point, so it withholds a station with a large bias for the
    // whole run (4 of 60 sim stations) and cannot see a jump between two
    // epochs.  The event response is the frame-invariant step between two
    // harvested absolutes, at the harvest (the receiver clock's rule).  The
    // carry map is read-only here; the columns point at the entries.
    std::vector<LocalBlockCol>& rxcb_bc = carry.rxcb_bc;
    // Which of rxcb_bc are receiver IFB columns, for the fold count
    // (filled only when network.estimate_rx_extra_band_code_delay is effective).
    std::vector<char>& rxcb_ifb = carry.rxcb_ifb;
    if (rxcb_blk_on) {
        for (const auto& [cb, cb_idx] : st.params.rx_cb) {
            if (cb.form == ParamForm::GloSlotIfb) continue;  // anchored family
            if (cb_idx >= x_lin.size()) continue;
            if (!std::isfinite(x_lin(cb_idx))) continue;
            const auto cbhit = h2local.find(cb_idx);
            if (cbhit == h2local.end()) continue;
            const std::string cb_key = keyText(slotAt(st.params, cb_idx).ref);
            const auto* cbit = net::get(sta_rows, StationId{static_cast<int>(i)},
                                        &net::StationState::signals, cb_key, &net::StationSignalState::rx_cb);
            if (cbit == nullptr) continue;   // cold: the harvest seeds it
            // An entry with no harvest-block row was not harvested on this
            // route (a warm resume restored it from a diagonal-carry
            // snapshot): without its regression it would state the border
            // absolutely, the double count this route removes.  It is left out
            // and re-harvested this epoch (counted).
            if (!cbit->blk) { ++R.pl_rxcb_restored_skip; continue; }
            double cb_var_eff = 0.0;
            const RxCbInjectAction act = rxCbInjectGate(
                pl_now_s - cbit->last_seen_s, /*max_gap_s=*/kRxCbMaxGapS,
                cbit->var, rxCbCarryQ(cb, rx_cb_q, ctx.knobs.rx_ebd_q), cbit->value_abs - x_lin(cb_idx),
                /*k_sigma=*/10.0, /*guard_var=*/0.25, cb_var_eff,
                /*innov_test=*/false);
            if (act != RxCbInjectAction::Fold) {
                // The horizon's skip only, not the gate's
                // variance guard (which returns the same action).
                if (carryPastHorizon(pl_now_s, cbit->last_seen_s, kRxCbMaxGapS))
                    ++R.prm_rxcb_gap_skip;
                continue;
            }
            rxcb_bc.push_back(LocalBlockCol{
                static_cast<Eigen::Index>(cbhit->second), x_lin(cb_idx),
                &*cbit, cb_var_eff,
                std::max(0.0, pl_now_s - cbit->last_seen_s),
                /*vce_fac=*/1.0, /*is_zwd=*/false, /*is_iono=*/false,
                /*is_rx_clk=*/false, /*is_rx_isb=*/false,
                /*is_rx_cb=*/true});
            rxcb_bc.back().signal = rxCodeBiasSignal(cb_key);   // its block row's tag
            if (ctx.param_inventory.rx_ifb.estimated_by_knob) {
                rxcb_ifb.resize(rxcb_bc.size(), 0);
                rxcb_ifb.back() = RxIfbRule::governs(cb) ? 1 : 0;
            }
        }
    }
}

namespace {

/**
 * @brief The receiver geometry-free datum row of one receiver DCB column
 *        (network.rx_gf_datum birth_prior or hard; never under prior_refold).
 *
 * Whether the column is carried this epoch is the carry's own decision: on the in-block route
 * the column is among carry.rxcb_bc (pushed by networkRxCbBlockColumns, which runs earlier in
 * kStationCarrySteps), on the diagonal route the inject gate folds it (the same call as the
 * fold below in networkRxCbPriors).  birth_prior folds the loose prior only on an uncarried column, so
 * one of {carried row, prior row} holds the receiver geometry-free direction (neither does when the block
 * refuses a pushed column or fails to factor); hard places a row of kRxGfHardWeight at the prior's target 0
 * on an uncarried column and at the carried value otherwise.  The rows travel in the datum's own channel and
 * tags (pre-PD under station_prior_before_pd), so the contribution and gauge censuses count them as before.
 * The record for the serial tally is written in every case.
 */
void networkRxGfDatumRow(StationCarryFrame& carry, const RxCbKey& cb, int cb_idx,
                         Eigen::Index cbcol, const std::string& cb_key) {
    // ---- From the station build ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    const double pl_now_s = build.clock.pl_now_s;
    const int i = build.i;
    StationAssembly& R = build.R;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj = carry.inj;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj_prior = carry.inj_prior;
    const NetworkRxGfDatum mode = ctx.knobs.rx_gf_datum;
    const net::StationTable& sta_rows = ctx.entities.stations;   // produce phase reads only
    // ---- End of the bindings ----

    // Is the column carried this epoch, and at what value?
    bool carried = false;
    double carried_value = 0.0;
    if (ctx.knobs.rxcb_blk_on) {
        for (const LocalBlockCol& bc : carry.rxcb_bc)
            if (bc.col == cbcol && bc.lc != nullptr) {
                carried = true;
                carried_value = bc.lc->value_abs;
                break;
            }
    } else if (ctx.knobs.rx_cb_on) {
        const auto* cbit = net::get(sta_rows, StationId{i}, &net::StationState::signals, cb_key,
                                    &net::StationSignalState::rx_cb);
        if (cbit != nullptr) {
            double var_eff = 0.0;
            const RxCbInjectAction act = rxCbInjectGate(
                pl_now_s - cbit->last_seen_s, /*max_gap_s=*/kRxCbMaxGapS, cbit->var,
                rxCbCarryQ(cb, ctx.knobs.rx_cb_q, ctx.knobs.rx_ebd_q),
                cbit->value_abs - x_lin(cb_idx), /*k_sigma=*/10.0, /*guard_var=*/0.25, var_eff);
            if (act == RxCbInjectAction::Fold) {
                carried = true;
                carried_value = cbit->value_abs;
            }
        }
    }

    RxGfDatumRecord rec;
    rec.sys = cb.sys;
    rec.carried = carried;
    rec.now_s = pl_now_s;
    double lam = 0.0;
    double target = 0.0;
    if (mode == NetworkRxGfDatum::Hard) {
        lam = kRxGfHardWeight;
        target = carried ? carried_value : 0.0;
        rec.hard = true;
        rec.target = target;
    } else if (!carried) {   // BirthPrior: the loose prior where nothing carries the direction
        lam = 1.0 / (ctx.knobs.rx_cb_datum_sigma * ctx.knobs.rx_cb_datum_sigma);
        rec.prior = true;
    }
    if (lam > 0.0) {
        const double eta = lam * (target - x_lin(cb_idx));
        if (std::isfinite(lam) && std::isfinite(eta)) {
            if (ctx.knobs.sta_prior_pre_pd)
                inj_prior.emplace_back(cbcol, lam, eta,
                                       RowTag{ContributionKind::PriorRxCbDatumPrePd, {}, {}});
            else
                inj.emplace_back(cbcol, lam, eta, RowTag{ContributionKind::PriorRxCbDatum, {}, {}});
            ++R.pl_cb_datum_rows;
        } else {
            rec.hard = false;
            rec.prior = false;
        }
    }
    R.rx_gf.push_back(rec);
}

}  // namespace

void networkRxCbPriors(StationCarryFrame& carry) {
    // ---- From the station build ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    double pl_now_s = build.clock.pl_now_s;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj = carry.inj;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj_prior = carry.inj_prior;
    const bool   rx_cb_on      = ctx.knobs.rx_cb_on;             // rx-CB carry
    const bool   rx_cb_datum  = ctx.knobs.rx_cb_datum;           // zero-mean-over-receivers DCB datum (RXCB-DATUM; shares the pl_cb walk with the carry)
    const double rx_cb_datum_sigma = ctx.knobs.rx_cb_datum_sigma; // loose physical-bound sigma of RXCB-DATUM (m)
    const bool   sta_prior_pre_pd = ctx.knobs.sta_prior_pre_pd;   // route the RXCB-DATUM rows to the pre-PD fold
    const double rx_cb_q       = ctx.knobs.rx_cb_q;              // rx-CB carry RW process noise (m²/s)
    // RXCB-IN-BLOCK: the rx-CB columns ride the station's local
    // block with their border regression; the diagonal fold below is then skipped for
    // every station-epoch (no diagonal fallback, as for the receiver clock).  The
    // loader guarantees the carry, the coupling rows and a local block; pl_blk_on is the
    // live half of that gate.
    const bool   rxcb_blk_on   = ctx.knobs.rxcb_blk_on;
    const net::StationTable& sta_rows = ctx.entities.stations;   // rx-CB carry: produce phase reads only
    // ---- End of the bindings ----

    // --- rx-CB carry: receiver code-bias
    //     columns as carried RW priors.  Outside the legacy gate of
    //     networkRxCbBlockColumns, so it is live on the carry_invariant /
    //     no-leveling lineage.  The
    //     carry map is read-only here (parallel produce phase); decisions
    //     are counted in R and the serial harvest applies every consequence
    //     (a stale-entry overwrite is the implicit drop).  Diagonal fold
    //     even under carry_cpl_cond, as for the receiver phase bias (the
    //     in-block route is the exception): a coupling row
    //     would hand a strictly local hardware state a shared-border
    //     footprint.
    // RXCB-DATUM shares this walk: the receiver code-bias datum needs the
    // same (key, A_r column) records the carry collects, so pl_cb is filled
    // whenever either is armed and only the carry-injection half below stays
    // behind rx_cb_on.  (The post-solve harvest that consumes pl_cb is itself
    // gated on rx_cb_on, so a datum-only run fills the vector and nothing
    // harvests it, as intended.)
    if (!(rx_cb_on || rx_cb_datum)) return;
    for (const auto& [cb, cb_idx] : st.params.rx_cb) {
        if (cb.form == ParamForm::GloSlotIfb) continue;  // anchored family
        if (cb_idx >= x_lin.size()) continue;
        if (!std::isfinite(x_lin(cb_idx))) continue;
        const auto cbhit = h2local.find(cb_idx);
        if (cbhit == h2local.end()) continue;
        const Eigen::Index cbcol = static_cast<Eigen::Index>(cbhit->second);
        const std::string cb_key = keyText(slotAt(st.params, cb_idx).ref);
        R.pl_cb.emplace_back(cb_key, cbcol, x_lin(cb_idx));
        // --- RXCB-DATUM: loose zero-mean prior on the receiver DCB ----
        // The receiver-side counterpart of the satellite code-bias
        // sum-to-zero, realized pre-reduce through the same diagonal
        // prior channel the satellite OSBs use, not as a
        // post-reduce cross-station SumZeroGauge: NetworkEstimator::solve
        // correctly refuses to compose a post-reduce Woodbury gauge with
        // the DD priors (both fold against the same cached local
        // factors; ambiguities and code biases are correlated through the
        // observation rows, so "disjoint columns" does not make it exact).
        //
        // Why a diagonal prior acts as a datum here: d_r ~ N(0, sigma^2)
        // on every station adds 1/sigma^2 along every direction of the
        // DCB subspace.  With a free slant ionosphere and no ionosphere
        // constraint the receiver DCB is not estimable at all, not even as a
        // difference between stations: each (receiver, constellation) has one
        // direction the data cannot see (its slant ionospheres, its DCB, an
        // extra-band IFB and its phase biases moving together), and this prior
        // is what holds it (an exact rank computation, the third-band datum
        // record XBD; JNM correction 12).  The prior is folded on every epoch on
        // top of the carried posterior, so its information grows with the epoch
        // count and the reported DCB sigma is 10/sqrt(n) (network.rx_gf_datum
        // birth_prior folds it once; hard replaces it by an exact row).  The
        // realized common-mode eigenvalue of one fold is 1/sigma^2, independent
        // of the station count (u = 1/sqrt(N) * 1 gives u^T (Lambda I) u =
        // Lambda), the same N-independence the broadcast-anchored clock
        // datum documents.
        //
        // The target is the absolute zero, so in the local block's
        // delta-around-x_lin coordinates the RHS is -Lambda * x_lin, the
        // same convention the rx-CB carry's innovation uses.
        if (rx_cb_datum && cb.form == ParamForm::Dcb
            && ctx.knobs.rx_gf_datum != NetworkRxGfDatum::PriorRefold) {
            // network.rx_gf_datum birth_prior or hard: the datum row decided against
            // whether the carry folds this column this epoch (the record XBD).
            networkRxGfDatumRow(carry, cb, cb_idx, cbcol, cb_key);
        } else if (rx_cb_datum && cb.form == ParamForm::Dcb) {
            const double lam = 1.0 / (rx_cb_datum_sigma * rx_cb_datum_sigma);
            const double eta = lam * (0.0 - x_lin(cb_idx));
            if (std::isfinite(lam) && std::isfinite(eta)) {
                // With station_prior_before_pd the datum
                // rows leave the carry vector entirely and go to the
                // pre-PD fold instead, so addStation's PD test sees the
                // row that gauges this station's receiver DCB.  They must
                // not appear in both: addStationPrior does not sum with
                // what addStation already folded.  Off, this is the
                // original emplace at the original point in the walk, so
                // the coalesce order and every byte downstream are
                // unchanged.
                if (sta_prior_pre_pd)
                    inj_prior.emplace_back(cbcol, lam, eta,
                                           RowTag{ContributionKind::PriorRxCbDatumPrePd, {}, {}});
                else
                    inj.emplace_back(cbcol, lam, eta,
                                     RowTag{ContributionKind::PriorRxCbDatum, {}, {}});
                ++R.pl_cb_datum_rows;
            }
        }
        if (!rx_cb_on) continue;   // datum-only: record the column, carry nothing
        // RXCB-IN-BLOCK: networkRxCbBlockColumns collected the column or left it out, and the
        // local-block step folded the collected ones; there is no diagonal row on this route.
        if (rxcb_blk_on) continue;
        const auto* cbit = net::get(sta_rows, StationId{static_cast<int>(i)},
                                    &net::StationState::signals, cb_key, &net::StationSignalState::rx_cb);
        if (cbit == nullptr) continue;   // cold: the harvest seeds it
        // A receiver IFB column's folds and withholds on this route,
        // counted at its own station (nothing is counted unless the knob is
        // effective).
        const bool cb_is_ifb =
            ctx.param_inventory.rx_ifb.estimated_by_knob && RxIfbRule::governs(cb);
        double cb_var_eff = 0.0;
        const double cb_innov = cbit->value_abs - x_lin(cb_idx);
        const RxCbInjectAction act = rxCbInjectGate(
            pl_now_s - cbit->last_seen_s, /*max_gap_s=*/kRxCbMaxGapS,
            cbit->var, rxCbCarryQ(cb, rx_cb_q, ctx.knobs.rx_ebd_q), cb_innov,
            /*k_sigma=*/10.0, /*guard_var=*/0.25, cb_var_eff);
        if (act == RxCbInjectAction::SkipInnov) {
            ++R.pl_cb_innov_skips;   // receiver-reset response: withhold, harvest re-seeds
            ++R.prm_rxcb_jump_skip;
            if (cb_is_ifb) ++st.l5b.diag_innov_skips;
            continue;
        }
        if (act != RxCbInjectAction::Fold) {
            // The horizon's skip only, not the gate's
            // variance guard (which returns the same action).
            if (carryPastHorizon(pl_now_s, cbit->last_seen_s, kRxCbMaxGapS))
                ++R.prm_rxcb_gap_skip;
            continue;
        }
        const double cb_lambda = 1.0 / cb_var_eff;
        const double cb_eta = cb_lambda * cb_innov;
        if (!std::isfinite(cb_eta)) continue;
        inj.emplace_back(cbcol, cb_lambda, cb_eta,
                         rxCodeBiasTag(ContributionKind::PriorRxCbCarry, cb_key));
        ++R.pl_cb_injected;
        if (cb_is_ifb) ++st.l5b.diag_folds;
    }
}

// ---- End of the PASS B station steps ----

// ---- Harvest half ----

void networkHarvestRxCbBlock(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                             const std::vector<StationHarvestBlock>& blocks) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    double pl_now_s = ep.clock.pl_now_s;
    // RXCB-IN-BLOCK (network.carry_rx_code_bias_in_block): the
    // receiver code-bias columns join the same harvest block and are stashed with their
    // border regression and block row here; the standalone diagonal harvest below then
    // skips its stash.  Off => `cols` is untouched (byte-identical).
    const bool   rxcb_blk_on   = ctx.knobs.rxcb_blk_on;
    SharedHistoryHarvest& shx_h = border.shx_h;
    const std::set<std::string>& this_epoch_cb_reseed_channels = ep.events.code_datum.this_epoch_cb_reseed_channels;
    // ---- End of the bindings ----
    // --- RXCB-IN-BLOCK: harvest the receiver code biases -
    //     with their border regression and their row of the station's harvest
    //     block, so next epoch's inject folds them as coupling rows of the same
    //     whitened block as the ambiguities.  The value is the posterior absolute
    //     (x_lin + x_r), the variance the pure conditional (N_rr^-1)_cc, exactly as
    //     for every other block column.  The standalone diagonal harvest further
    //     down skips its stash under this knob (it still sums the produce counters
    //     and runs the gap prune).
    if (!rxcb_blk_on) return;
    net::StationTable& sta_rows = ctx.entities.stations;   // the station carries
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (R.pl_cb.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        const std::shared_ptr<PlHarvestBlock> cblk = blocks[i].segmentBlock(BlockSegment::RxCodeBias);
        const std::vector<Eigen::Index>* ccross_cols =
            cblk ? &blocks[i].cols : nullptr;
        const Eigen::Index crow0 = cblk ? blocks[i].rowOf(BlockSegment::RxCodeBias) : Eigen::Index{-1};
        Eigen::VectorXd xr;
        try { xr = est.reconstructStation(est_idx, x_s); } catch (...) { continue; }
        for (std::size_t a = 0; a < R.pl_cb.size(); ++a) {
            const auto& [cb_key, ccol, cx_lin] = R.pl_cb[a];
            if (ccol < 0 || ccol >= xr.size()) continue;
            const double value_abs = cx_lin + xr(ccol);
            if (!std::isfinite(value_abs)) continue;
            Eigen::VectorXd ccross;
            auto hc = networkHarvestColumn(run, ep, border, est_idx, ccol, ccross_cols,
                                                            cblk ? &ccross : nullptr);
            const double var = hc.first;
            if (!(var > 0.0) || !std::isfinite(var)) {
                ++ctx.counters.n_rxcb_blk_harvest_fail;
                continue;
            }
            const auto key = std::make_pair(static_cast<int>(i), cb_key);
            // The satellite sum-to-zero of this receiver IFB's family
            // re-seeded this epoch (no veteran satellite), so the satellite side
            // realizes a new level of the family's null direction while a carried
            // entry holds the old one.  Erase it (reset, not repair; counted) and
            // skip this epoch's stash, whose posterior folded the old level: the
            // next harvest re-seeds from a solve the stale entry no longer reaches.
            // A column with no entry carried no old level and is stashed as usual
            // (the cold start, where every channel seeds, is that case).
            if (ctx.param_inventory.rx_ifb.estimated_by_knob
                && rxIfbFamilyReseeded(stations[i].l5b, cb_key,
                                       this_epoch_cb_reseed_channels)
                && net::drop(sta_rows, StationId{key.first}, &net::StationState::signals, key.second,
                             &net::StationSignalState::rx_cb) > 0) {
                ++stations[i].l5b.reseed_erase;
                continue;
            }
            // Event response: the step between this harvest's
            // absolute and the carried one, against both variances, the random
            // walk over the gap and the diagonal route's 0.5 m guard, at 10 sigma.
            // Frame-invariant (two absolute realizations), unlike the inject
            // screen it replaces.  A step erases the entry (reset, not repair):
            // this epoch folded the stale prior, so its posterior is suspect too,
            // and the next harvest re-seeds from a free solve.
            {
                const auto* sit = net::get(sta_rows, StationId{key.first}, &net::StationState::signals,
                                           key.second, &net::StationSignalState::rx_cb);
                if (sit != nullptr) {
                    const double sgap = pl_now_s - sit->last_seen_s;
                    if (sgap >= 0.0 && sgap <= kRxCbMaxGapS) {
                        const double sv = var + sit->var
                                          + rxCbCarryQ(key.second, ctx.knobs.rx_cb_q, ctx.knobs.rx_ebd_q) * sgap
                                          + 0.25;
                        if (std::abs(value_abs - sit->value_abs)
                            > 10.0 * std::sqrt(sv)) {
                            net::drop(sta_rows, StationId{key.first}, &net::StationState::signals,
                                      key.second, &net::StationSignalState::rx_cb);
                            ++ctx.counters.n_rxcb_blk_step_reset;
                            prmRespond(ctx.counters.prm_resp, ResponseSite::RxcbStepErase);
                            continue;
                        }
                    }
                }
            }
            LocalCarry ent{value_abs, var, pl_now_s, std::move(hc.second)};
            const auto* oit = net::get(sta_rows, StationId{key.first}, &net::StationState::signals,
                                       key.second, &net::StationSignalState::rx_cb);
            const LocalCarry* cprev = (oit != nullptr) ? &*oit : nullptr;
            ent.var_first = cprev ? cprev->var_first : var;
            localCarryStampBirth(
                ent, cprev, static_cast<long long>(ctx.counters.n_loop_epochs), pl_now_s);
            // Row crow0 + a of the station's harvest block is this column's n_c read
            // at every carried column of the station, so next epoch's block pairs
            // it with the ambiguities by pointer equality.
            bool in_blk = false;
            if (cblk && crow0 >= 0 && ccross.size() == cblk->C.rows()) {
                const Eigen::Index crow = crow0 + static_cast<Eigen::Index>(a);
                if (crow < cblk->C.rows()) {
                    cblk->C.row(crow) = ccross.transpose();
                    ent.blk     = cblk;
                    ent.blk_idx = static_cast<int>(crow);
                    in_blk = true;
                }
            }
            if (!in_blk) ++ctx.counters.n_rxcb_blk_no_block;
            net::put(sta_rows, StationId{key.first}, &net::StationState::signals, key.second,
                     &net::StationSignalState::rx_cb) = std::move(ent);
            networkSharedHistoryNoteEntry(shx_h, est_idx, ccol, SharedHistoryMap::RxCb,
                                          static_cast<int>(i), cb_key);   // shared history; no-op off
            ++ctx.counters.n_rxcb_blk_harvested;
            ++ctx.counters.rx_cb_harvested_total;
        }
    }
}

void networkRxCbDatumGaugeCensus(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    // ---- End of the bindings ----
    // --- Receiver-DCB datum gauge census (RXCB-DATUM) --------------------------
    // The zero-mean receiver-DCB datum's fold count, in its own walk, gated on its own
    // knob.  network.rx_code_bias_datum and network.carry_rx_code_bias are independent
    // (the golden files arm both); counting this inside the carry harvest below would
    // leave n_rxcb_gauges at 0 on every run with the datum alone, and the run-end
    // RXCB-DATUM line would then warn that no row was folded against a working
    // gauge.
    //
    // This is the only accumulation site, so a run with both armed cannot double count.
    // It is also byte-identical on the carry-only posture: R.pl_cb_datum_rows is
    // incremented only under `rx_cb_datum` (the row build in networkRxCbPriors),
    // so it is 0 whenever this walk is skipped.
    if (!ctx.knobs.rx_cb_datum) return;
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        ctx.counters.n_rxcb_gauges +=
            static_cast<size_t>(asm_res[i].pl_cb_datum_rows);
    }
}

void networkRxGfDatumTally(NetworkRunContext& ctx, NetworkRunTraces& traces, const SyncedEpoch& se,
                           const std::vector<NetStation>& stations,
                           const std::vector<StationAssembly>& asm_res) {
    if (ctx.knobs.rx_gf_datum == NetworkRxGfDatum::PriorRefold) return;
    net::StationTable& sta_rows = ctx.entities.stations;   // written
    RxCodeBiasCarryCounters& C = ctx.counters;
    const long long now_ep = static_cast<long long>(ctx.counters.n_loop_epochs);
    const GnssTime& t = se.time;
    const char* mode = ctx.knobs.rx_gf_datum == NetworkRxGfDatum::Hard ? "hard" : "birth_prior";
    for (std::size_t i = 0; i < asm_res.size(); ++i) {
        const StationAssembly& R = asm_res[i];
        const std::string name = i < stations.size() ? stations[i].name : std::string("?");
        const StationId sid{static_cast<int>(i)};
        std::set<System, net::ByLetter> seen;
        // A station out of this epoch's solve contributes no record: its open memos release below.
        if (R.ok) {
            for (const RxGfDatumRecord& r : R.rx_gf) {
                seen.insert(r.sys);
                const char L = traitsOf(r.sys).letter;
                ++C.rxgf_records;
                if (r.carried) ++C.rxgf_carried;
                if (r.prior) ++C.rxgf_prior_rows;
                if (r.hard) {
                    ++C.rxgf_hard_rows;
                    if (r.carried) C.rxgf_max_abs_target = std::max(C.rxgf_max_abs_target, std::abs(r.target));
                }
                auto& cells = sta_rows[sid].rx_gf;
                const bool first = cells.find(r.sys) == cells.end();
                net::RxGfDatumMemo& memo = cells[r.sys];
                if (!r.carried) {
                    // An uncarried column: a placement (birth, return) or a re-seed within the
                    // horizon.  Only the edge raises an event; every column-epoch is counted.
                    const bool returned = !first && !memo.active
                                          && r.now_s - memo.last_s > kRxCbMaxGapS;
                    const char* cause = first ? "birth" : (returned ? "return" : "uncarried");
                    if (first || returned) {
                        if (first) ++C.rxgf_place_birth; else ++C.rxgf_place_return;
                        memo.since_ep = now_ep;
                        traces.emitEvent(t, "RX_GF_DATUM", "place", "", name, r.target, std::nullopt,
                                         mode,
                                         fmt::format("sys={};cause={};gap_s={:.0f}", L, cause,
                                                     first ? 0.0 : r.now_s - memo.last_s));
                    } else {
                        ++C.rxgf_reseed_uncarried;
                        if (memo.carried || !memo.active) {
                            ++C.rxgf_reseed_edges;
                            traces.emitEvent(t, "RX_GF_DATUM", "reseed", "", name, r.target,
                                             std::nullopt, mode,
                                             fmt::format("sys={};cause={};was_carried={};gap_s={:.0f}", L,
                                                         cause, memo.carried ? 1 : 0,
                                                         r.now_s - memo.last_s));
                        }
                    }
                }
                memo.active = true;
                memo.carried = r.carried;
                memo.last_s = r.now_s;
                if (r.hard) memo.target = r.target;
            }
        }
        // A (station, constellation) present last epoch and absent this epoch: the release edge.
        const auto it = sta_rows.find(sid);
        if (it == sta_rows.end()) continue;
        for (auto& [sys, memo] : it->second.rx_gf) {
            if (!memo.active || seen.count(sys)) continue;
            ++C.rxgf_releases;
            traces.emitEvent(t, "RX_GF_DATUM", "release", "", name, memo.target, std::nullopt, mode,
                             fmt::format("sys={};reason={};held_ep={}", traitsOf(sys).letter,
                                         R.ok ? "column_absent" : "station_absent",
                                         now_ep - memo.since_ep));
            memo.active = false;
            memo.carried = false;
        }
    }
}

void networkHarvestRxCbCarry(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    NetworkPriorResidual& prires_est = run.engines.prires;
    double pl_now_s = ep.clock.pl_now_s;
    const bool   prires_rxcb = ctx.knobs.prires_rxcb;
    const std::set<std::string>& this_epoch_cb_reseed_channels = ep.events.code_datum.this_epoch_cb_reseed_channels;
    // ---- End of the bindings ----
    // --- rx-CB carry: harvest, stash and prune -------------------------------
    // Outside the carry_warm bracket of networkHarvestLocalCarries on purpose: the receiver
    // code-bias carry has to be live on the carry_invariant lineage without phase leveling
    // (the carry_warm gate is what makes the ZWD carry inert there).  Mirrors the receiver
    // phase-bias (RPB) harvest: several
    // columns per station, conditional local variance, LocalCarry stash keyed
    // (station, CB key).  The produce phase only reads the map (find, never insert or
    // erase) and counts its decisions in R, which are summed here serially, so the whole
    // cycle is race-free by construction.
    if (!ctx.knobs.rx_cb_on) return;
    net::StationTable& sta_rows = ctx.entities.stations;   // the station carries
    // The horizon is kRxCbMaxGapS (network/driver/RunTypes.hpp), the one definition
    // the inject, this harvest and the registry read.
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        ctx.counters.rx_cb_injected_total += R.pl_cb_injected;
        // n_rxcb_gauges is not summed here: it belongs to the RXCB-DATUM knob, not
        // the carry, and has its own walk above.  Every counter left in this bracket
        // is carry-only: their producer-side increments sit below the `if (!rx_cb_on) continue;`
        // of networkRxCbPriors or, on the in-block route, in the local-block step
        // (network/carry/Coupling.cpp), so a datum-only run cannot populate them.
        ctx.counters.rx_cb_innov_skips_total += R.pl_cb_innov_skips;
        // The same two tallies, kept per station.  The pooled
        // "N folded, M withheld" line cannot tell a share of stations refused
        // occasionally from a similar share refused always; in the second case the set
        // is fixed from k = 1, and those stations carry no receiver-DCB memory for the
        // whole run while the line still counts them among the "N carried".  The
        // denominator is station-epochs with a decision; the numerator is
        // station-epochs in which every decision was a withhold ("carried nothing",
        // the multi-family generalization of the one-key field posture).  Serial, so
        // no race.
        if (R.pl_cb_injected > 0 || R.pl_cb_innov_skips > 0) {
            auto& tally = ctx.counters.rx_cb_sta_tally[stations[i].name];
            ++tally.first;
            if (R.pl_cb_injected == 0) ++tally.second;
        }
        // RXCB-IN-BLOCK: the stash happened in the block harvest above (with the
        // border regression), and only while the leveling carry is warm; a cold
        // entry must not be written here without one.
        if (ctx.knobs.rxcb_blk) continue;
        if (R.pl_cb.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        Eigen::VectorXd xr, vard;
        std::vector<Eigen::Index> cols;
        cols.reserve(R.pl_cb.size());
        for (const auto& t : R.pl_cb) cols.push_back(std::get<1>(t));
        try {
            xr = est.reconstructStation(est_idx, x_s);
            vard = est.conditionalLocalVarianceDiag(
                est_idx, cols, plan.shared_datum);
        } catch (...) { continue; }
        for (std::size_t a = 0; a < R.pl_cb.size(); ++a) {
            const auto& [cb_key, ccol, cx_lin] = R.pl_cb[a];
            if (ccol < 0 || ccol >= xr.size()) continue;
            const double value_abs = cx_lin + xr(ccol);
            const double var = (a < static_cast<std::size_t>(vard.size()))
                                   ? vard(a) : -1.0;
            if (!std::isfinite(value_abs) || !(var > 0.0)
                || !std::isfinite(var)) continue;
            // A re-seeded family's carried receiver IFB entries are erased and
            // not re-stashed this epoch, as in the block harvest above (reset, not
            // repair; counted).
            if (ctx.param_inventory.rx_ifb.estimated_by_knob
                && rxIfbFamilyReseeded(stations[i].l5b, cb_key,
                                       this_epoch_cb_reseed_channels)
                && net::drop(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::signals,
                             cb_key, &net::StationSignalState::rx_cb) > 0) {
                ++stations[i].l5b.reseed_erase;
                continue;
            }
            // Prior-residual census hook.  `folded` is re-derived by calling
            // rxCbInjectGate with the same arguments PASS B used: the gate is a pure
            // function, and every input is still in hand and unchanged at this point
            // (the stash below overwrites the entry), so this reproduces the
            // injector's own decision exactly rather than mirroring it.  The
            // SkipInnov branch is the event response to a receiver reset or firmware
            // bias jump (withhold the fold, let the harvest re-seed), so it is the
            // RESPONDED positive control for this family.
            if (prires_rxcb && prires_est.enabled()) {
                const auto* pit = net::get(sta_rows, StationId{static_cast<int>(i)},
                                           &net::StationState::signals, cb_key, &net::StationSignalState::rx_cb);
                if (pit != nullptr) {
                    const double cgap = pl_now_s - pit->last_seen_s;
                    const double cinnov = pit->value_abs - cx_lin;
                    double cvar_eff = 0.0;
                    const RxCbInjectAction cact = rxCbInjectGate(
                        cgap, kRxCbMaxGapS, pit->var, rxCbCarryQ(cb_key, ctx.knobs.rx_cb_q, ctx.knobs.rx_ebd_q),
                        cinnov, /*k_sigma=*/10.0, /*guard_var=*/0.25, cvar_eff);
                    // SkipGap leaves cvar_eff at 0 (the gate returns before setting
                    // it), so there is no fold variance to standardize against: fall
                    // back to the nominal recompute and mark the row as raw formal
                    // (var_nominal) rather than invent a scale.
                    const bool have_var = cvar_eff > 0.0;
                    NetworkPriorResidual::Input in;
                    in.family   = "rxcb";
                    in.signal   = cb_key;
                    in.station  = static_cast<int>(i);
                    in.e        = pit->value_abs - value_abs;
                    in.fold_var = have_var
                        ? cvar_eff
                        : pit->var
                            + rxCbCarryQ(cb_key, ctx.knobs.rx_cb_q, ctx.knobs.rx_ebd_q) * std::max(0.0, cgap);
                    in.post_var = var;
                    in.gap_s    = std::max(0.0, cgap);
                    in.folded   = (cact == RxCbInjectAction::Fold);
                    in.var_nominal = !have_var;
                    in.label = (cact == RxCbInjectAction::SkipInnov)
                                   ? PriorResidualLabel::Responded
                                   : PriorResidualLabel::Clean;
                    in.mech  = (cact == RxCbInjectAction::SkipInnov) ? "innov_withhold"
                             : (cact == RxCbInjectAction::SkipGap)   ? "gap" : "";
                    prires_est.addRow(in);
                }
            }
            net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::signals, cb_key,
                     &net::StationSignalState::rx_cb) =
                LocalCarry{value_abs, var, pl_now_s};
            ++ctx.counters.rx_cb_harvested_total;
        }
    }
    // The horizon is the registry's (kRxCbMaxGapS, the same constant).
    carryGapPrune(sta_rows, &net::StationState::signals, &net::StationSignalState::rx_cb, pl_now_s,
                  ctx.params.spec(NetworkParamKind::RxCodeBias).gap_horizon_s,
                  [&](const auto&, const auto&, const auto&) {
                      prmRespond(ctx.counters.prm_resp, ResponseSite::RxcbGapPrune);
                  });
}

// ---- End of the harvest half ----

} // namespace GnssProcessor
