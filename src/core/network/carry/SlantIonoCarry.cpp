/**
 * @file SlantIonoCarry.cpp
 * @brief The slant-ionosphere carry family (I-in-block): the in-block columns.
 *
 * The harvest half is the family's post-solve harvest, stash and prune, called by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.hpp, its table of contents).
 */

#include "network/carry/SlantIonoCarry.hpp"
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
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands) + the SD EWL decision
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
#include <numeric>             // std::iota (netar ILS-cap subset ordering)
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

void networkSlantIonoBlockColumns(StationCarryFrame& carry) {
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
    // Live predicate for I-in-block (network.carry_iono_in_block): the station's
    // carried per-LOS slant-iono columns join the F3 jointly whitened local block.  Conjoined with
    // pl_blk_on as for the ZWD, and here the conjunction is load-bearing: the carry has
    // no diagonal fallback row (a diagonal per-LOS iono prior over-counts the band
    // priors), so off the block path there is nothing to do.  The loader already disables the arm without
    // phase_leveling, a local block (phase_leveling_local_block or the float_kf vehicle) and the conditional
    // coupling, or with carry_invariant; this is the live half of that gate.
    const bool   iono_blk_on   = ctx.knobs.iono_blk_on;
    const double iono_blk_q    = ctx.knobs.iono_blk_q_m2;      // m² at L1, per epoch
    const double iono_blk_gap_s = ctx.knobs.iono_blk_max_gap_s;
    const net::LosTable& los_rows = ctx.entities.los;  // I-in-block: produce phase reads only (const: no row insert)
    // ---- End of the bindings ----

    if (!(legacy_local_inject && do_amb_carry)) return;
    // --- I-in-block (network.carry_iono_in_block): collect this station's
    //     carried per-LOS slant-iono columns for the same block the
    //     ambiguities are about to build.  Walked here, before the block
    //     build, because the harvest reads R.pl_iono to decide which columns
    //     joined `cols`, and R.pl_iono is recorded for every present LOS,
    //     folded or not, so the carry keeps tracking the solution through the
    //     epochs it cannot act on (the pl_zwd_present pattern).
    //
    //     Why the per-LOS iono belongs in the block and not on a diagonal row:
    //     the station's B carried band priors already assert this LOS's iono
    //     direction implicitly (one per band), so an independent diagonal iono
    //     prior asserts it once more.  Inside
    //     the block the harvested (N_rr⁻¹) cross terms subtract that overlap
    //     exactly.  Consequently there is no inject-side var floor (the floor
    //     bounded how far a double-counted prior could out-stiffen the code
    //     channel; exactness replaces it); a first sighting already carries
    //     nothing.
    std::vector<LocalBlockCol>& iono_bc = carry.iono_bc;
    if (iono_blk_on) {
        // q is per epoch (m² at L1), so the gap needs an epoch length, taken
        // from the run itself (the current PASS-B time minus the previous
        // harvest stamp is this epoch's spacing), so the knob means the same
        // thing at 1 s and 30 s cadence and no nominal-rate config is needed.
        // Floored at one epoch: a same-epoch re-fold still pays one q.
        const double dt_ep = networkEpochSpacingS(pl_now_s, ctx.carry.pl_prev_now_s, pl_max_gap_s);
        for (const auto& [isat_id, iidx] : st.params.iono) {
            if (iidx >= x_lin.size()) continue;
            if (!std::isfinite(x_lin(iidx))) continue;
            const auto ihit = h2local.find(iidx);
            if (ihit == h2local.end()) continue;  // iono column not in A_r this epoch
            const Eigen::Index icol = static_cast<Eigen::Index>(ihit->second);
            R.pl_iono.emplace_back(net::satKey(isat_id), icol, x_lin(iidx));
            const LocalCarry* iit =
                net::get(los_rows, LosId{StationId{i}, isat_id}, &net::LosState::iono_blk);
            if (iit == nullptr) continue;  // first sighting / post-erase: cold by design
            const double igap = pl_now_s - iit->last_seen_s;
            if (carryPastHorizon(pl_now_s, iit->last_seen_s, iono_blk_gap_s)) {
                // Absent-satellite edge: a stale LOS is refused,
                // never aged into a fold.  The harvest prune erases it.
                ++R.pl_blk_iono_gap_drop;
                ++R.prm_iono_gap_skip;
                continue;
            }
            const double gap_ep =
                (dt_ep > 0.0) ? std::max(1.0, igap / dt_ep) : 1.0;
            const double ivar_eff = iit->var + iono_blk_q * gap_ep;
            if (!(ivar_eff > 0.0) || !std::isfinite(ivar_eff)) continue;
            iono_bc.push_back(LocalBlockCol{
                icol, x_lin(iidx), iit, ivar_eff,
                std::max(0.0, igap), /*vce_fac=*/1.0,
                /*is_zwd=*/false, /*is_iono=*/true});
            iono_bc.back().sat = isat_id;   // its block row's tag
        }
    }
}

// ---- End of the PASS B station steps ----

// ---- Harvest half ----

void networkHarvestSlantIonoBlock(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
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
    // Iono in the local block (network.carry_iono_in_block): the per-LOS iono columns
    // join the same harvest block, on the same live predicate, for the same reason.
    // When off, `cols` is untouched and PlHarvestBlock::C keeps its dimension
    // (byte-identical).
    const bool   iono_blk_on = ctx.knobs.iono_blk_on;
    SharedHistoryHarvest& shx_h = border.shx_h;
    // ---- End of the bindings ----
    // --- In-block slant-iono carry (network.carry_iono_in_block): harvest each
    //     station's per-LOS iono posteriors through the same per-column solve the
    //     ambiguities used, write their rows of the station's harvest block, stash
    //     the absolute value, and prune the stale entries.
    //
    //     Independent loop (as for the ZWD), so it runs for stations whose
    //     ambiguity harvest produced nothing.  Three deliberate choices:
    //       * the cross terms are gathered (they subtract the band-prior over-count
    //         at inject), not the diagonal alone;
    //       * the coupling row is harvested: an in-block column is folded like an
    //         ambiguity, border regression included, which makes the prior exact
    //         given the border;
    //       * the value is absolute (x_lin + x_r), the iono_total_m column of
    //         network_ionosphere.csv and not its iono_m (x_r alone); a carry that is
    //         not frame-complete would re-inject a correction against a moved
    //         linearization point.
    //     A LOS whose harvest fails keeps its last entry, whose block is an older
    //     harvest's (or none), so every pair of it with a column stashed now is zeroed
    //     and counted (n_pl_blk_iono_missing_cross), which is the safe degrade.
    if (!iono_blk_on) return;
    net::LosTable& los_rows = ctx.entities.los;   // the I-in-block carries
    net::NetworkEntities& entities = ctx.entities;   // written: los
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (R.pl_iono.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        const std::shared_ptr<PlHarvestBlock> iblk = blocks[i].segmentBlock(BlockSegment::Iono);
        const std::vector<Eigen::Index>* icross_cols =
            iblk ? &blocks[i].cols : nullptr;
        const Eigen::Index irow0 = iblk ? blocks[i].rowOf(BlockSegment::Iono) : Eigen::Index{-1};
        std::vector<Eigen::Index> icols;
        icols.reserve(R.pl_iono.size());
        for (const auto& t : R.pl_iono) icols.push_back(std::get<1>(t));
        Eigen::VectorXd xr, vard;
        try {
            xr = est.reconstructStation(est_idx, x_s);
            if (!carry_cpl_cond)   // the coupling carry uses the pure conditional (N_rr⁻¹)_cc
                vard = est.conditionalLocalVarianceDiag(est_idx, icols,
                                                        plan.shared_datum);
        } catch (...) { continue; }
        for (std::size_t a = 0; a < R.pl_iono.size(); ++a) {
            const auto& [isat, icol, ix_lin] = R.pl_iono[a];
            if (icol < 0 || icol >= xr.size()) continue;
            const double value_abs = ix_lin + xr(icol);
            if (!std::isfinite(value_abs)) continue;
            double var;
            std::vector<CoupledShared> coupling;
            Eigen::VectorXd icross;
            if (carry_cpl_cond) {
                auto hc = networkHarvestColumn(run, ep, border, est_idx, icol, icross_cols,
                                                                iblk ? &icross : nullptr);
                var = hc.first; coupling = std::move(hc.second);
            } else {
                var = (a < static_cast<std::size_t>(vard.size())) ? vard(a) : -1.0;
            }
            if (!(var > 0.0) || !std::isfinite(var)) continue;
            const auto key = std::make_pair(static_cast<int>(i), isat);
            LocalCarry ent{value_abs, var, pl_now_s, std::move(coupling)};
            // birth_ep / birth_s / var_first survive a re-stash and restart only
            // on an erase-and-rebirth (a RAIM attribution, the gross line-of-sight screen, the
            // station's second band back or cold entry, a gap prune): the ambiguity carry's rule and helper, so
            // the age of an iono carry means the same thing.  (This map is not
            // snapshotted, so it never sees a restored sentinel; the shared helper
            // keeps the rule correct if it ever is.)
            const LocalCarry* iprev =
                net::getLos(los_rows, key.first, key.second, &net::LosState::iono_blk);
            ent.var_first = iprev ? iprev->var_first : var;
            localCarryStampBirth(
                ent, iprev,
                static_cast<long long>(ctx.counters.n_loop_epochs), pl_now_s);
            // Row irow0 + a of the station's harvest block is this iono column's
            // n_c read at every carried column of the station (its own entry
            // equals `var`, the pure conditional).  The entry then points at the
            // same PlHarvestBlock as the ambiguity and ZWD entries, so next
            // epoch's inject pairs iono↔ambiguity, iono↔ZWD and iono↔iono by
            // pointer equality, as it pairs ambiguity↔ambiguity.
            if (iblk && irow0 >= 0 && icross.size() == iblk->C.rows()) {
                const Eigen::Index irow = irow0 + static_cast<Eigen::Index>(a);
                if (irow < iblk->C.rows()) {
                    iblk->C.row(irow) = icross.transpose();
                    ent.blk     = iblk;
                    ent.blk_idx = static_cast<int>(irow);
                }
            }
            net::putLos(entities, key.first, key.second, &net::LosState::iono_blk) = std::move(ent);
            networkSharedHistoryNoteEntry(shx_h, est_idx, icol, SharedHistoryMap::Iono,
                                          static_cast<int>(i), isat);   // no-op off
        }
    }
    // A LOS unseen past the horizon is dropped, not aged into a fold.  It is
    // counted, because this is the eclipse / set edge, and a run whose count is 0
    // over a full day did not exercise it.  The horizon is the registry's: under
    // the block carry it is network.carry_iono_in_block_max_gap_s
    // (ctx.knobs.iono_blk_max_gap_s).
    carryGapPrune(los_rows, &net::LosState::iono_blk, pl_now_s,
                  ctx.params.spec(NetworkParamKind::SlantIono).gap_horizon_s,
                  [&](const auto&, const auto&) {
                      ++ctx.counters.n_iono_blk_gap_drop;
                      prmRespond(ctx.counters.prm_resp, ResponseSite::IonoGapPrune);
                  });
}

// ---- End of the harvest half ----

} // namespace GnssProcessor
