/**
 * @file RxClockCarry.cpp
 * @brief The receiver-clock carry family (network.carry_rx_clock_in_block): the in-block columns.
 *
 * The harvest half is the family's post-solve harvest, stash and prune, called by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.hpp, its table of contents).
 */

#include "network/carry/RxClockCarry.hpp"
#include "network/runend/RunEnd.hpp"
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
#include "filter/IlsCore.hpp"                 // producer-side network AR: ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands) + the SD-EWL decision
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // structural fuse
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate
#include "network/state/RunContext.hpp"    // ctx: knobs + Tier-1 carry state + service counters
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

// ---- PASS B station steps ----

void networkRxClockBlockColumns(StationCarryFrame& carry) {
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
    const double pl_max_gap_s  = ctx.knobs.pl_max_gap_s;
    // Live predicate for RX-CLK-in-block (network.carry_rx_clock_in_block): the
    // station's receiver clock column (and its ISBs) join the F3 whitened block.
    // Conjoined with pl_blk_on, load-bearing for the same reason as the iono carry's:
    // there is no diagonal fallback row (a diagonal prior on the most station-common
    // direction is the n_LOS over-count that falsified the diagonal ZWD carry), so
    // off the block path there is nothing to do.  The loader already switches the key off
    // without phase_leveling and a station block (the float vehicle's, or that of
    // phase_leveling_local_block); this is the live half of that gate.
    const bool   rxclk_blk_on  = ctx.knobs.rxclk_blk_on;
    const double rxclk_q       = ctx.knobs.rxclk_q_m2;       // m², per epoch
    const double rxclk_gap_s   = ctx.knobs.rxclk_max_gap_s;
    const double rxclk_rate_var0 = ctx.knobs.rxclk_rate_var0; // m²/s², the unknown-drift prior
    const bool   rxclk_isb     = ctx.knobs.rxclk_isb;
    // RX-CLK-in-block: the produce phase reads the clock carry and its drift half only (a
    // const table: net::get is a find, concurrency-safe; an insert would not be).
    const net::StationTable& sta_rows = ctx.entities.stations;
    // ---- End of the bindings ----

    if (!(legacy_local_inject && do_amb_carry)) return;
    // --- RX-CLK-in-block (network.carry_rx_clock_in_block): collect this
    //     station's carried receiver-clock-family columns (the primary clock
    //     and, under network.carry_rx_clock_isb, its per-system ISBs) for the
    //     same block.  Walked here, before the block build, because the
    //     harvest reads R.pl_rxclk to decide which columns joined `cols`, and
    //     R.pl_rxclk is recorded for every present column, folded or not, so
    //     the carry keeps tracking the solution through epochs it cannot act
    //     on (the pl_zwd_present pattern).
    //
    //     Why the clock belongs in the block: the receiver clock is the most
    //     station-common direction there is.  Every carried ambiguity row of
    //     the station already asserts it implicitly, so an independent
    //     diagonal prior would assert it n_LOS more times (the over-count that
    //     falsified the diagonal ZWD carry).  Inside the block the harvested (N_rr⁻¹) cross terms
    //     subtract the overlap exactly.  There is no diagonal fallback row, by
    //     design.
    //
    //     Why the mean is a prediction, not the last value: the producer never
    //     writes its solution back into the station's parameter set, so
    //     x_lin(clock) is constant over the run and x_r carries the whole
    //     clock, including a ~0.3 m/s drift, i.e. 9 m per 30 s epoch (0.29994
    //     m/s on the sim truth bed, against 0.299 m of RW jitter).  A
    //     bias-only carry would inject a mean about 30 σ wrong every epoch.
    //     The carried pair is therefore (bias, drift): the injected mean is
    //     value_abs + rate·gap, and the injected variance carries the drift's
    //     own uncertainty over the gap, rate_var·gap².  Until the harvest has
    //     folded one increment, rate_var is the deliberately large
    //     carry_rx_clock_rate_var0_m2ps2 (σ 1 m/s, so σ_prior ≈ 30 m at 30 s), and a
    //     station whose drift is unknown injects a nearly free prior rather
    //     than a stiff wrong one.  An ISB has no drift by construction (a
    //     near-constant bias; the sim injects a fixed 8.000 m) and takes a pure
    //     random walk.
    //
    //     Differences from an ambiguity column, as for the ZWD: no
    //     networkAmbCarryFinishVar tail (the var floor and the VCE factor are keyed to
    //     the phase-leveling ambiguity family, α² being a per-satellite
    //     lookup), and vce_fac 1.0, so the cross terms are unscaled.
    std::vector<LocalBlockCol>& rxclk_bc = carry.rxclk_bc;
    // The drift-predicted copies that the pushed columns point at.  A copy
    // rather than a mutation of the carry map, because PASS B's contract is
    // read-only on the carry (it runs inside the parallel station produce);
    // the copy keeps blk / blk_idx / coupling, so pairing by harvest-block
    // pointer is unaffected.  Reserved to its maximum size before the first
    // push: a reallocation would leave every LocalBlockCol::lc already in
    // rxclk_bc dangling.
    std::vector<LocalCarry>& rxclk_pred = carry.rxclk_pred;
    if (rxclk_blk_on) {
        // q is per epoch, so the gap needs an epoch length, taken from the
        // run itself exactly as in the iono carry.
        const double dt_ep = networkEpochSpacingS(pl_now_s, ctx.carry.pl_prev_now_s, pl_max_gap_s);
        struct RxCand { std::string kind; int sidx; };
        std::vector<RxCand> rx_cand;
        const StationParams& params = st.params;
        if (params.clock >= 0)
            rx_cand.push_back(RxCand{std::string{}, params.clock});
        if (rxclk_isb)
            for (const auto& [sys, isb_slot] : params.isb)
                rx_cand.push_back(RxCand{systemName(sys), isb_slot});
        rxclk_pred.reserve(rx_cand.size());
        for (const RxCand& rc : rx_cand) {
            if (rc.sidx < 0 || rc.sidx >= x_lin.size()) continue;
            if (!std::isfinite(x_lin(rc.sidx))) continue;
            const auto rhit = h2local.find(rc.sidx);
            if (rhit == h2local.end()) continue;  // column not in A_r this epoch
            const Eigen::Index rcol =
                static_cast<Eigen::Index>(rhit->second);
            R.pl_rxclk.push_back(PlRxClk{rcol, x_lin(rc.sidx), rc.kind});
            const auto rkey = std::make_pair(static_cast<int>(i), rc.kind);
            const auto* rit = net::get(sta_rows, StationId{rkey.first}, &net::StationState::signals,
                                       rkey.second, &net::StationSignalState::rx_clk);
            if (rit == nullptr) continue;  // first sighting / post-jump: cold by design
            const double rgap = pl_now_s - rit->last_seen_s;
            if (carryPastHorizon(pl_now_s, rit->last_seen_s, rxclk_gap_s)) {
                // Absent-station edge: a stale carry is refused, never aged into a
                // fold.  This epoch's harvest writes a fresh entry over it.
                ++R.pl_blk_rxclk_gap_drop;
                ++R.prm_rxclk_gap_skip;
                continue;
            }
            const double gap_ep =
                (dt_ep > 0.0) ? std::max(1.0, rgap / dt_ep) : 1.0;
            double rate = 0.0, rate_var = 0.0;
            if (rc.kind.empty()) {   // the primary clock: the drift half
                const auto* rtit = net::get(sta_rows, StationId{rkey.first},
                                            &net::StationState::signals, rkey.second, &net::StationSignalState::rx_clk_rate);
                rate_var = rxclk_rate_var0;
                if (rtit != nullptr) {
                    rate = rtit->rate;
                    if (rtit->rate_var >= 0.0)
                        rate_var = rtit->rate_var;
                }
            }
            // The shared (bias, drift) kernel: the harvest's jump gate forms
            // its innovation against this same prediction, so the two edges
            // cannot drift apart (network/driver/RunTypes.hpp).
            const RxClkPred rp = rxClockPredict(
                rit->value_abs, rit->var, rate, rate_var,
                std::max(0.0, rgap), gap_ep, rxclk_q);
            const double mean_pred = rp.mean;
            const double rvar_eff  = rp.var;
            if (!(rvar_eff > 0.0) || !std::isfinite(rvar_eff)
                || !std::isfinite(mean_pred))
                continue;
            rxclk_pred.push_back(*rit);        // copy of the carry …
            rxclk_pred.back().value_abs = mean_pred;  // … with the predicted mean
            rxclk_bc.push_back(LocalBlockCol{
                rcol, x_lin(rc.sidx), &rxclk_pred.back(), rvar_eff,
                std::max(0.0, rgap), /*vce_fac=*/1.0, /*is_zwd=*/false,
                /*is_iono=*/false, /*is_rx_clk=*/true,
                /*is_rx_isb=*/!rc.kind.empty()});
        }
    }
}

// ---- End of the PASS B station steps ----

// ---- Harvest half ----

void networkHarvestRxClock(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                           const std::vector<StationHarvestBlock>& blocks) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    double pl_now_s = ep.clock.pl_now_s;
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond;
    // Receiver clock in the local block (network.carry_rx_clock_in_block): the
    // receiver-clock (and ISB) columns join the same harvest block, on the same live
    // predicate, for the same reason.  Off: `cols` is untouched and PlHarvestBlock::C
    // keeps its dimension (byte-identical).
    const bool   rxclk_blk_on  = ctx.knobs.rxclk_blk_on;
    const double rxclk_gap_s   = ctx.knobs.rxclk_max_gap_s;
    const double rxclk_q       = ctx.knobs.rxclk_q_m2;
    const double rxclk_rate_q  = ctx.knobs.rxclk_rate_q;
    const double rxclk_rate_var0 = ctx.knobs.rxclk_rate_var0;
    const double rxclk_jump_k  = ctx.knobs.rxclk_jump_k;
    SharedHistoryHarvest& shx_h = border.shx_h;
    // ---- End of the bindings ----
    // --- In-block receiver-clock carry (network.carry_rx_clock_in_block): harvest
    //     each station's receiver-clock (and ISB) posteriors through the same
    //     per-column solve the ambiguities used, write their rows of the station's
    //     harvest block, run the (bias, drift) filter, and prune the stale entries.
    //
    //     The drift is central to the design.  The producer never writes its
    //     solution back into the station's parameter set, so x_lin(clock) is set once
    //     (0, or the latched cold_clock_seed median) and is constant for the run:
    //     x_r carries the entire clock, including a ramp of about 0.3 m/s, i.e. 9 m
    //     per 30 s epoch (0.29994 m/s on the sim truth bed, with 0.299 m random-walk
    //     increments about it).  A bias-only random walk at q = 0.09 m² would be
    //     about 30 σ wrong every epoch.  The carry is therefore the (bias, drift)
    //     pair: the block column holds the bias, and the drift is a per-station
    //     scalar Kalman state updated here from the harvested increments, the same
    //     state that supplies the one-step prediction whose innovation is the
    //     clock-jump detector.
    //
    //     Independent loop (as for the ZWD and iono), so it runs for stations whose
    //     ambiguity harvest produced nothing.  ISB columns share the loop but not
    //     the drift: an inter-system bias is a near-constant offset (the sim
    //     injects a fixed 8.000 m), so it takes a pure random walk.
    if (!rxclk_blk_on) return;
    net::StationTable& sta_rows = ctx.entities.stations;   // the station carries
    // The run's own observed harvest-to-harvest spacing, kept here rather than
    // read from ctx.carry.pl_prev_now_s, because that field has already been
    // advanced to pl_now_s when this loop runs.  Used only to convert a gap into
    // epochs for the per-epoch q, so the knob means the same thing at 1 s and at
    // 30 s.
    const double dt_ep_run =
        (ctx.carry.rxclk_prev_now_s > 0.0)
            ? networkEpochSpacingS(pl_now_s, ctx.carry.rxclk_prev_now_s, rxclk_gap_s) : 0.0;
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (R.pl_rxclk.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        const std::shared_ptr<PlHarvestBlock> rblk = blocks[i].segmentBlock(BlockSegment::RxClock);
        const std::vector<Eigen::Index>* rcross_cols =
            rblk ? &blocks[i].cols : nullptr;
        const Eigen::Index rrow0 = rblk ? blocks[i].rowOf(BlockSegment::RxClock) : Eigen::Index{-1};
        std::vector<Eigen::Index> rcols;
        rcols.reserve(R.pl_rxclk.size());
        for (const auto& t : R.pl_rxclk) rcols.push_back(t.col);
        Eigen::VectorXd xr, vard;
        try {
            xr = est.reconstructStation(est_idx, x_s);
            if (!carry_cpl_cond)   // the coupling carry uses the pure conditional (N_rr⁻¹)_cc
                vard = est.conditionalLocalVarianceDiag(est_idx, rcols,
                                                        plan.shared_datum);
        } catch (...) { continue; }
        for (std::size_t a = 0; a < R.pl_rxclk.size(); ++a) {
            const PlRxClk& pr = R.pl_rxclk[a];
            if (pr.col < 0 || pr.col >= xr.size()) continue;
            const double value_abs = pr.x_lin + xr(pr.col);
            if (!std::isfinite(value_abs)) continue;
            double var;
            std::vector<CoupledShared> coupling;
            Eigen::VectorXd rcross;
            if (carry_cpl_cond) {
                auto hc = networkHarvestColumn(run, ep, border, est_idx, pr.col, rcross_cols,
                                                                rblk ? &rcross : nullptr);
                var = hc.first; coupling = std::move(hc.second);
            } else {
                var = (a < static_cast<std::size_t>(vard.size())) ? vard(a) : -1.0;
            }
            if (!(var > 0.0) || !std::isfinite(var)) continue;
            const auto key = std::make_pair(static_cast<int>(i), pr.kind);
            // --- (bias, drift) filter and the clock-jump response, for the primary
            //     clock only (pr.kind empty); an ISB has no rate by construction.
            if (pr.kind.empty()) {
                auto& rt = net::put(sta_rows, StationId{key.first}, &net::StationState::signals,
                                    key.second, &net::StationSignalState::rx_clk_rate);   // default-constructs on first sighting
                if (rt.prev_s > 0.0) {
                    const double dt = pl_now_s - rt.prev_s;
                    if (dt > 0.0 && dt <= rxclk_gap_s) {
                        const double gap_ep = (dt_ep_run > 0.0)
                                                  ? std::max(1.0, dt / dt_ep_run) : 1.0;
                        // rate_var < 0 = "never updated": the drift is unknown, so
                        // the prediction is bias-only with an uninformative rate.
                        // This also keeps the jump gate correct on the first
                        // increment: with σ_d = 1 m/s the 30 s prediction band is
                        // about 30 m, which a 9 m/epoch drift passes at 0.3 σ and a
                        // 1 ms receiver step (3e5 m) fails by four orders of
                        // magnitude.
                        const double rvar_eff =
                            (rt.rate_var >= 0.0) ? rt.rate_var : rxclk_rate_var0;
                        // The same kernel PASS B injected with, so the innovation
                        // is tested against the prediction that was used.
                        const RxClkPred rp = rxClockPredict(
                            rt.prev_abs, rt.prev_var, rt.rate, rvar_eff, dt,
                            gap_ep, rxclk_q);
                        const double var_pred = rp.var;
                        const double innov    = value_abs - rp.mean;
                        // Gate-scale census: the gate is
                        // k*sqrt(var_pred) metres and var_pred is per
                        // station-epoch, so a report can quote the size an event
                        // has to exceed rather than only k.  Measure-only.
                        if (var_pred > 0.0 && std::isfinite(innov)) {
                            auto& C = ctx.counters;
                            const double gate_m = rxclk_jump_k * std::sqrt(var_pred);
                            if (C.n_rxclk_gate_tests == 0) {
                                C.min_rxclk_gate_m = gate_m;
                                C.max_rxclk_gate_m = gate_m;
                            } else {
                                C.min_rxclk_gate_m = std::min(C.min_rxclk_gate_m, gate_m);
                                C.max_rxclk_gate_m = std::max(C.max_rxclk_gate_m, gate_m);
                            }
                            ++C.n_rxclk_gate_tests;
                            C.sum_rxclk_gate_m += gate_m;
                            C.max_rxclk_innov_m =
                                std::max(C.max_rxclk_innov_m, std::abs(innov));
                        }
                        if (var_pred > 0.0 && std::isfinite(innov)
                            && std::abs(innov) > rxclk_jump_k * std::sqrt(var_pred)) {
                            // The receiver (or the solve) stepped.  Decoupling
                            // edge: erase both halves, so nothing crosses the jump.  Re-coupling edge: the next
                            // sighting is a cold rebirth whose rate prior is
                            // uninformative again, so after a jump one epoch injects no
                            // clock prior and the next a nearly free one.
                            const std::size_t prm_n_clk = net::drop(sta_rows, StationId{key.first},
                                                                    &net::StationState::signals, key.second, &net::StationSignalState::rx_clk);
                            net::drop(sta_rows, StationId{key.first}, &net::StationState::signals,
                                      key.second, &net::StationSignalState::rx_clk_rate);
                            ++ctx.counters.n_rxclk_carry_refused;
                            // The carried clock the jump erased.
                            prmRespond(ctx.counters.prm_resp, ResponseSite::RxclkJumpErase,
                                       static_cast<long long>(prm_n_clk));
                            continue;
                        }
                        // Scalar Kalman update of the drift from this increment.
                        // R_rate is the increment's own noise: two harvested
                        // variances plus the bias process noise, over Δt².
                        const double obs_rate = (value_abs - rt.prev_abs) / dt;
                        const double r_rate =
                            (var + rt.prev_var + rxclk_q * gap_ep) / (dt * dt);
                        double rate_var_in = rvar_eff;
                        if (rxClockRateUpdate(rt.rate, rate_var_in, obs_rate,
                                              r_rate, rxclk_rate_q * gap_ep)) {
                            rt.rate_var = rate_var_in;
                            ++rt.n_incr;
                        }
                    } else if (dt > rxclk_gap_s) {
                        // Past the horizon the drift extrapolation is not trusted
                        // either: reset the rate filter to its uninformative prior.
                        // The carry entry itself is replaced by this epoch's stash below.
                        rt = {};
                    }
                }
                rt.prev_abs = value_abs;
                rt.prev_s   = pl_now_s;
                rt.prev_var = var;
            }
            LocalCarry ent{value_abs, var, pl_now_s, std::move(coupling)};
            // birth_ep / birth_s / var_first survive a re-stash and restart only on an
            // erase-and-rebirth (a jump response, a gap prune, a station's cold drop or its
            // return from a single-band park): the ambiguity carry's rule, applied through
            // its own helper, so the age of a clock carry means the same thing.  (Like the
            // iono carry, this map is not snapshotted.)
            const auto* oit = net::get(sta_rows, StationId{key.first}, &net::StationState::signals,
                                       key.second, &net::StationSignalState::rx_clk);
            const LocalCarry* rprev =
                (oit != nullptr) ? &*oit : nullptr;
            ent.var_first = rprev ? rprev->var_first : var;
            localCarryStampBirth(
                ent, rprev,
                static_cast<long long>(ctx.counters.n_loop_epochs), pl_now_s);
            // Row rrow0 + a of the station's harvest block is this clock-family
            // column's n_c read at every carried column of the station (its own
            // entry equals `var`, the pure conditional).  The entry then points at
            // the same PlHarvestBlock as the ambiguity / iono / ZWD entries, so
            // next epoch's inject pairs clock↔ambiguity, clock↔iono and clock↔ZWD
            // by pointer equality, as it pairs ambiguity↔ambiguity.
            if (rblk && rrow0 >= 0 && rcross.size() == rblk->C.rows()) {
                const Eigen::Index rrow = rrow0 + static_cast<Eigen::Index>(a);
                if (rrow < rblk->C.rows()) {
                    rblk->C.row(rrow) = rcross.transpose();
                    ent.blk     = rblk;
                    ent.blk_idx = static_cast<int>(rrow);
                }
            }
            net::put(sta_rows, StationId{key.first}, &net::StationState::signals, key.second,
                     &net::StationSignalState::rx_clk) = std::move(ent);
            networkSharedHistoryNoteEntry(shx_h, est_idx, pr.col, SharedHistoryMap::RxClk,
                                          static_cast<int>(i), pr.kind);   // no-op off
        }
    }
    // Decoupling edge: a station unseen past the horizon
    // is dropped, not aged into a fold, and its drift state goes with it, because
    // extrapolating a rate across an unobserved hour is the stale-prior failure
    // the carry is designed to avoid.  Counted.  The horizon is the registry's
    // (network.carry_rx_clock_max_gap_s, the same double as rxclk_gap_s).
    carryGapPrune(sta_rows, &net::StationState::signals, &net::StationSignalState::rx_clk, pl_now_s,
                  ctx.params.spec(NetworkParamKind::RxClock).gap_horizon_s,
                  [&](const StationId& id, const std::string& kind, const LocalCarry&) {
                      net::drop(sta_rows, id, &net::StationState::signals, kind,
                                &net::StationSignalState::rx_clk_rate);
                      ++ctx.counters.n_rxclk_carry_gap_drop;
                      prmRespond(ctx.counters.prm_resp, ResponseSite::RxclkGapPrune);
                  });
    ctx.carry.rxclk_prev_now_s = pl_now_s;
}

// ---- End of the harvest half ----

// ---- Run-end report ----

// Run-end report: the receiver-clock carry's jump gate (network.carry_rx_clock_in_block).
int networkRxClockCarryRunEnd(const NetworkRunEndView& v) {
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const auto& C = v.ctx.counters;

    // The jump gate's scale in metres, printed only with network.carry_rx_clock_in_block
    // armed (with it off the log is byte-identical).  `refused` above is a count, and
    // k alone does not say whether a given event is above or below the gate.  var_pred
    // is per station-epoch (harvested variance + drift extrapolation + q), so the gate
    // is a distribution, reported as mean, min and max.  The largest |innovation| is
    // the largest step the gate saw; on a quiet bed with no injected event it is the
    // noise ceiling, and an injected rx_clock_step must clear the gate at its own
    // station to be refused.
    if (config_.networkCarryRxClockInBlock())
        log->info("Network (F3 carry, rx-clock JUMP GATE): k = {:.1f} sigma over {} "
                  "station-epoch test(s) ⇒ gate mean {:.4f} m, min {:.4f} m, max {:.4f} m; "
                  "largest |innovation| seen {:.4f} m; {} refusal(s).  An injected or real "
                  "step BELOW the gate is absorbed by the carried prior (it FIGHTS the "
                  "step); above it the carry is erased and re-born cold.",
                  config_.networkCarryRxClockJumpK(), C.n_rxclk_gate_tests,
                  C.n_rxclk_gate_tests ? C.sum_rxclk_gate_m / C.n_rxclk_gate_tests : 0.0,
                  C.min_rxclk_gate_m, C.max_rxclk_gate_m, C.max_rxclk_innov_m,
                  C.n_rxclk_carry_refused);
    return 0;
}

} // namespace GnssProcessor
