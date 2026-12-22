/**
 * @file LevelingCarry.cpp
 * @brief The leveling carry family: the ambiguity columns and the three ambiguity-carry helpers.
 *
 * The first half holds the family's step of the station build (kStationCarrySteps,
 * network/assembly/StationBuild.hpp) and the three helpers it shares with the local-block step.
 *
 * The harvest half is the family's post-solve harvest, stash and prune, called by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.hpp, its table of contents);
 * the serial tallies of the produce are at the end of the file.
 */

#include "network/carry/LevelingCarry.hpp"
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
#include "network/solve/PhaseDatum.hpp"   // networkIsGaugePinned
#include "network/ar/RingFixStop.hpp"     // ringFixStopEntryEnded
#include "rinex/MultiRinexSync.hpp"
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // producer-side network AR (Phase 2+): ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector (A1/A2)
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor (M2)
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands) + increment-2a decision (SD EWL)
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // structural fuse (SPEC_prefit_census_observability, INC-2)
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track (PB1a)
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs (INC-2)
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers (INC-2)
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs (P1)
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate (INC-3)
#include "network/state/RunContext.hpp"    // ctx: knobs + Tier-1 carry state + service counters (INC-4)
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) + navAvailabilityGpsSeconds (INC-5)
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair (T0, Increment 2)
#include "slip/TurboEditResolver.hpp"   // per-signal MW+GF integer repair (Increment 2)
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap / parseIfPairResetKey (INC-2)
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // identity reads (systemOfSat, ObservableId, ...), carriers
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic (B5)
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
#include "network/diag/AmbStateTrace.hpp"   // AmbStateRow / ambStateNoteErase (RF-1 §7.4)
#include "network/ar/AmbFloat.hpp"       // ambFloatBirthFloor (RF-1 step 4)
#include "network/qc/PriorResidual.hpp"    // prior-residual census (SPEC_prior_residual_census)
#include "network/solve/NormalEquations.hpp"
#include <spdlog/spdlog.h>

namespace GnssProcessor {

// ---- PASS B station steps (generated by scripts/nom_pb1b_cut.py) ----

void networkAmbCarryEmitRow(StationCarryFrame& carry, Eigen::Index col, int amb_idx,
                            const LocalCarry& lc, double var_eff, double gap_clamped,
                            const std::string& sat, const std::string& signal) {
    // ---- From the station build (the bindings, down to the marker that ends them; the text
    //      below uses these names). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    CouplingRowBuilder& cb = carry.cb;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj = carry.inj;
    // The knob this function reads.
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond; // conditional local carry, coupling rows; requires fullcov_on (enforced at load)
    // ---- End of the bindings ----

    if (!(var_eff > 0.0)) return;
    // The column's identity, for the row's or the prior's tag.
    const RowTag amb_tag =
        makeRowTag(ContributionKind::PriorAmbiguityCarry, sat, signal);
    if (carry_cpl_cond) {
        cb.buildCplRow(col, x_lin(amb_idx), lc, var_eff, gap_clamped,
                       amb_tag.sat, amb_tag.signal);
        networkAmbStateNote(carry, sat, signal, var_eff, AmbFoldRoute::CouplingScalar);
        return;
    }
    const double lambda = 1.0 / var_eff;
    const double eta = lambda * (lc.value_abs - x_lin(amb_idx));
    if (!std::isfinite(eta)) return;            // guard: a non-finite η must not reach u_r
    inj.emplace_back(col, lambda, eta, amb_tag);
    networkAmbStateNote(carry, sat, signal, var_eff, AmbFoldRoute::Diag);
}

// Record how this column folded: called by networkAmbCarryEmitRow and, for
// each pending column, by the local-block step once its block has factored.  A
// column the diagonal route's non-finite-η guard stops gets no entry and reads
// as not folded.  The screens of the coupling row builder and of the block are
// not seen here: a column they refuse is recorded as folded.
void networkAmbStateNote(StationCarryFrame& carry, const std::string& sat,
                         const std::string& signal, double var_eff, AmbFoldRoute route) {
    // ---- From the station build (the bindings, down to the marker that ends them; the text
    //      below uses these names). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    StationAssembly& R = build.R;
    // The knob this function reads.
    // Record, per folded ambiguity column, the variance the fold actually used and the
    // route it took, into this station's own StationAssembly (network.trace_amb_state,
    // RF-1 §7.4).  Measure-only; when off the map is never touched, so the produce loop
    // pays one bool test per folded column.
    const bool   amb_state_tr  = ctx.knobs.trace_amb_state;
    // ---- End of the bindings ----

    if (!amb_state_tr) return;
    R.amb_state_fold[{sat, signal}] = {var_eff, route};
}

// Structure: the variance tail (var floor, then the VCE factor, here) and the
// row build (networkAmbCarryEmitRow) are one function each, shared by the inline
// route and the deferred block route so the two cannot drift.  Under the local block
// the injectable columns are collected first and then folded as one block, or built
// per column in the same visiting order on a factorization fallback.
//
// M2 v2 (docs/record/SPEC_carry_vce_apply.md §2): the LASER 5-95 variance
// factor, applied last ("the hand model evaluated as today, then × α²").
// Read-only O(1) array lookup, safe in this parallel produce phase; the
// table is refreshed once per epoch by the serial step at the end of
// SB_STASH_STATUS, so every station in this pass and the serial harvest
// that mirrors it read one value.  Exactly 1.0 when the apply path is off
// or `pl` is unarmed, so the output is then byte-identical.
double networkAmbCarryFinishVar(const StationCarryFrame& carry, double var_eff,
                                const std::string& sat) {
    // ---- From the station build (the bindings, down to the marker that ends them; the text
    //      below uses these names). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    // The knobs and tables this function reads.
    const double pl_var_floor  = ctx.knobs.pl_var_floor;  // lock-in guard; 0 = off
    const auto&  vce_apply     = ctx.carry.vce_apply;     // carry variance factor α², unity when off (M2 v2)
    // ---- End of the bindings ----

    if (pl_var_floor > 0.0) var_eff = std::max(var_eff, pl_var_floor);
    var_eff *= vce_apply.factor(NetworkCarryVceApply::kPl, sat);
    return var_eff;
}

void networkAmbiguityCarryColumns(StationCarryFrame& carry) {
    // ---- From the station build (the bindings, down to the marker that ends them; the text
    //      below uses these names). ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    const NetworkSetupResult& setup = build.setup;
    double pl_now_s = build.clock.pl_now_s;
    const std::vector<std::vector<PppObservation>>& modeled = build.pass_a.modeled;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    const bool legacy_local_inject = carry.legacy_local_inject;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    // The knobs and tables this function reads.
    auto& stations = setup.stations;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    const double pl_q_amb      = ctx.knobs.pl_q_amb;
    const double pl_max_gap_s  = ctx.knobs.pl_max_gap_s;
    // The ambiguity vehicle owns the slip response.  Under float_kf the free-epoch latch and the gap
    // cliff do not skip the inject: the serial pre-assembly pass (networkAmbFloatApplyDrops) has already
    // dropped those arcs to their birth variance, or to a larger one (a floor of the drop, the cover of a
    // measured break), and they fold at it.  The one skip left there is an entry from before a stop of the
    // whole network (below).  Off, both sites keep their `continue`.
    const bool   amb_float_kf  = ctx.knobs.amb_float_kf;
    const bool   amb_floor_on  = ctx.knobs.amb_birth_floor_on;   // amb_float_kf and a birth floor > 0
    // Read-only parallel consult of the latched free-epoch set
    // (SPEC_slip_relevel_walk; filled serially in PASS-A, const for the whole produce).
    const bool   relevel_free_on = ctx.knobs.relevel_free_on;
    // Live predicate for F3: the block's rows are conditional coupling rows (A_s/A_r) (the
    // loader warns that the knob is inert without them).  A single const bool, so the
    // off path never reaches a block branch.
    const bool   pl_blk_on = ctx.knobs.pl_blk_on;
    const RelevelEpochState& relevel_ev = carry.build.events.slip.relevel;
    // ---- End of the bindings ----

    if (!legacy_local_inject) return;
    // Ambiguity carry.  Legacy: the whole pivot station is skipped (all its
    // ambiguities are gauge pins).  Prioritized: every station carries the
    // arcs it does not anchor, so the skip is per (sat, signal): an anchored
    // ambiguity's 1e10 pin already defines the gauge, and a carried diagonal
    // there is redundant (networkIsGaugePinned).  Inject and harvest partition on
    // the same predicate, so a pinned amb never gets a spurious carry that
    // fights its pin.  The wet-delay carry (network/carry/ZwdCarry.cpp) stays out
    // of any pivot/anchor exclusion.  Under carry_invariant the DD carry is
    // the ambiguity time-link and replaces the phase-leveling ambiguity carry
    // as a solve input, so nothing is injected here; pl_amb then stays empty, so the
    // harvest stashes no ambiguity and feeds the VCE monitor no row.
    const bool do_amb_carry = carry.do_amb_carry;
    // The variance tail, the fold note and the row build are the three ambiguity-carry
    // helpers above (networkAmbCarryFinishVar, networkAmbStateNote, networkAmbCarryEmitRow).
    // PlPend is defined in network/assembly/StationBuild.hpp.
    std::vector<PlPend>& pl_pend = carry.pl_pend;  // stays empty when off
    // This station's LOS elevations by satellite, for the birth-prior
    // floor's elevation mapping.  Built only when the floor is armed
    // (network.amb_float_birth_var_m2 above 0 under float_kf), so an unarmed
    // run never walks the modeled set for this.
    std::map<std::string, double> amb_elev_of;
    if (amb_floor_on)
        for (const auto& mo : modeled[i]) amb_elev_of[mo.satellite] = mo.elevation;
    if (do_amb_carry) {
    const StationParams& params = st.params;
    for (const auto& [arc, amb_idx] : params.amb) {
        const LocalSlot& slot = slotAt(params, amb_idx);
        const std::string sat    = net::satKey(arc.sat);
        const std::string signal = net::signalKey(arc.signal);
        const std::string key    = keyText(slot.ref);
        const ArcId arc_id{StationId{i}, arc.sat, arc.signal};
        if (networkIsGaugePinned(stations, phase_datum_prioritized, i, sat, signal))
            continue;  // anchored (gauge-pinned): never carried
        if (amb_idx >= x_lin.size()) continue;
        const auto hit = h2local.find(amb_idx);
        if (hit == h2local.end()) continue;  // ambiguity column not in A_r this epoch
        const Eigen::Index col = static_cast<Eigen::Index>(hit->second);
        R.pl_amb.push_back(PlAmb{col, sat, signal, x_lin(amb_idx), key});
        // The LOS elevation the harvest maps the birth-prior floor with (RF-1
        // step 4).  Built only when the floor is armed; when off, the map is
        // never walked and PlAmb keeps its -1 sentinel (read as zenith).
        if (amb_floor_on) {
            const auto ev = amb_elev_of.find(sat);
            if (ev != amb_elev_of.end())
                R.pl_amb.back().elev_deg = ev->second;
        }

        // A pending re-seed marks the prior arc value as invalid (the
        // network's analogue of a slip): re-float from data this
        // epoch rather than clamp to the stale carry; the harvest then
        // captures the fresh value.
        // This check does not fire in a run: the PASS-B measurement
        // pre-pass (networkBirthLocalStates) consumes the mark of every
        // observed ambiguity, whoever set it, and prunes the others before this
        // line runs, so the check alone would let the stale pre-slip level
        // inject at converged weight for every detector-caught slip (the
        // root of the level walk).  The latched free set below is the same
        // predicate on state that survives to this read point.  The delta
        // bridge removes nothing from it: a slip it bridged at this epoch
        // is not marked again (networkSlipDrainMwRefloat).
        if (pendingReseed(params, arc)) {
            // Counted only for an arc with a carried entry
            // (read-only find; a new arc has no prior to skip).  Per station:
            // this is the parallel produce phase.
            if (net::get(ctx.entities.arcs, arc_id, &net::ArcState::amb) != nullptr)
                ++R.prm_amb_pending_reseed_skip;
            continue;
        }
        if (relevel_free_on
            && relevel_ev.free_ambs.count(
                   {static_cast<int>(i), key})) {
            ++R.relevel_free_skips;
            // Under the float_kf vehicle this arc's prior was already dropped by
            // the serial pre-assembly pass, to its birth variance or to a larger
            // one that covers the band's measured break, so it is not skipped: it
            // folds at that variance.  A free epoch removes all information about the
            // column and opens an unbounded direction that the shared
            // parameters re-balance into (88 % of the unsignalled clock
            // steps in R10); a bounded drop reduces it to a stated level.
            // The counter above still names the population, so the two
            // vehicles' response loads stay comparable.
            if (!amb_float_kf) {
                // The leveling vehicle's free epoch, counted
                // for an arc with a carried entry (read-only find), by what
                // latched it.  A recorded cause that is non-zero and has no bit
                // outside the re-entry responses (gap re-entry, wind-up
                // restart) is the re-entry row; any other cause, or none, is the
                // slip row.  free_cause is written only by the serial PASS A
                // drains, so this find reads a settled map.
                if (net::get(ctx.entities.arcs, arc_id, &net::ArcState::amb) != nullptr) {
                    constexpr unsigned kReentryBits =
                        RelevelEpochState::kCauseGap
                        | RelevelEpochState::kCauseWindup;
                    const auto fc = relevel_ev.free_cause.find(
                        {static_cast<int>(i), key});
                    const unsigned fbits =
                        (fc != relevel_ev.free_cause.end()) ? fc->second
                                                                   : 0u;
                    if (fbits != 0u && (fbits & ~kReentryBits) == 0u)
                        ++R.prm_amb_free_latch_reentry;
                    else
                        ++R.prm_amb_free_latch;
                }
                continue;
            }
        }
        if (!std::isfinite(x_lin(amb_idx))) continue;  // non-finite state → don't inject

        const auto cit = net::get(ctx.entities.arcs, arc_id, &net::ArcState::amb);
        if (cit == nullptr) continue;       // no carry yet (new arc)
        const double gap = pl_now_s - cit->last_seen_s;
        if (carryPastHorizon(pl_now_s, cit->last_seen_s, pl_max_gap_s)) {
            // The gap cliff (SPEC_withhold_era_release §8).  The entry is
            // not erased here, only not injected, so this arc solves free
            // this epoch and the harvest re-stashes it from one epoch of
            // code.  A whole fleet crossing in one epoch is the §1.3 mass
            // re-level; the post-harvest prune cannot see it, because the
            // harvest refreshes last_seen_s first.  Counted per station
            // (parallel produce) and folded serially below.
            ++R.inject_stale_skips;
            // Same treatment as the free-epoch latch: the serial pre-assembly pass has
            // already dropped this arc to its birth variance or a larger one, so the
            // column folds at that strength instead of losing its memory for an epoch.
            // The post-harvest prune still erases the arcs that are really gone; a datum
            // re-reference, a gross line of sight, a station's cold drop and a withheld
            // epoch (network.raim_withhold_free_erase) erase entries as well.
            // One case skips on both vehicles: an entry from before a stop of the whole
            // network whose held integers are tested together.  Its old value would draw
            // the floats towards the integers under test, and keep a rejected one as a prior
            // (network/ar/RingFixStop.hpp).
            const bool before_stop = ctx.carry.ring_fix && ringFixStopEntryEnded(*ctx.carry.ring_fix, cit->last_seen_s);
            if (!amb_float_kf || before_stop) {
                ++R.prm_amb_gap_skip;   // the leveling vehicle's skip, and the stop's
                continue;
            }
        }
        // var_eff = var + q·gap, floored by the optional lock-in guard
        // (var_floor>0 caps Λ so a slowly biasing ambiguity cannot become
        // a rigid prior the data cannot override).  Only present
        // (data-bearing) columns are injected, so a tiny Λ never leaves a
        // column PD-held by the prior alone; the §3.4 floor is not
        // load-bearing here, and this guards the opposite (lock-in)
        // direction.
        double var_eff = cit->var + pl_q_amb * std::max(0.0, gap);
        if (pl_blk_on) {
            // Deferred route (F3).  Membership uses the same positivity
            // predicate the inline route applies to the tail.  (F3 reads the
            // same finished tail as its Σ diagonal, and its scalar screen is
            // the row build's own.)
            if (!(networkAmbCarryFinishVar(carry, var_eff, sat) > 0.0)) continue;
            pl_pend.push_back(PlPend{col, amb_idx, cit, var_eff,
                                     std::max(0.0, gap), sat,
                                     signal});
            continue;
        }
        var_eff = networkAmbCarryFinishVar(carry, var_eff, sat);
        networkAmbCarryEmitRow(carry, col, amb_idx, (*cit), var_eff, std::max(0.0, gap),
                               sat, signal);
    }
    }
}

// ---- End of the PASS B station steps ----

// ---- Harvest half (generated by scripts/nom_hv1_cut.py) ----

namespace {

/// One station's two kernels of the handover ledger, computed ahead of its walk
/// (network.parallel_carry_harvest): the walk's own calls on the walk's own inputs.
struct LedgerStationAhead {
    bool ok{false};       ///< Both kernels returned (the walk skips the station otherwise).
    Eigen::VectorXd xr;   ///< The back-substituted locals.
    Eigen::VectorXd var;  ///< The border-exact variances of the station's census columns.
};

/// Fill @p a for one station.  Reads only its arguments; catches everything, as the walk does.
void ledgerStationAhead(const NetworkNormalEquations& kernel, const StationAssembly& R,
                        std::size_t est_idx, const Eigen::VectorXd& x_s,
                        LedgerStationAhead& a) noexcept {
    try {
        std::vector<Eigen::Index> cols;
        cols.reserve(R.qc_amb.size());
        for (const auto& pa : R.qc_amb) cols.push_back(pa.col);
        a.xr = kernel.reconstructStation(est_idx, x_s);
        a.var = kernel.stationConditionalVarianceDiag(est_idx, cols);
        a.ok = true;
    } catch (...) {
        a.ok = false;
    }
}

}  // namespace

void networkHarvestHandoverLedger(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run, the epoch and the harvest (the bindings, down to the marker that ends
    //      them; the text below uses these names). ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    // ---- End of the bindings ----
    // --- Two-edge continuous handover: ledger harvest --------------------------
    //
    // Record, for every anchor-candidate column, the station's absolute ambiguity
    // estimate in this epoch's realized frame, so that if the anchor for that key moves
    // next epoch the election can pin the successor at this value instead of at 0,
    // which makes the gauge change an S-transform rather than a re-realization.
    //
    // The election cannot read the ambiguity's value in `st.params` instead: that is
    // `x_lin`, a linearization frame.  The network solve is never written back into the
    // per-station parameter set (an ambiguity's value changes only at a birth or a reseed), and an `x_lin`
    // shift on a local column is an exact solve no-op, so pinning to it would carry no
    // information about where the arc sits.  The estimate is `x_lin + back-substituted
    // Δx`, which exists only here, after the solve.  Hence the one-epoch deferral:
    // harvested now, consumed by the next epoch's election, in the same way as
    // carry_innov_pending.
    //
    // The population is `R.qc_amb`, the carry-neutral census: columns present in A_r
    // and not pinned.  A station holding the pin is not a handover target, and its
    // pinned column carries no independent information.  Not gated on carry_warm, on
    // purpose: the ledger has to work on lineages where the phase-leveling carry does
    // not exist.
    if (!ctx.knobs.pd_handover_continuous) return;
    ctx.carry.handover.value_abs.clear();
    // network.parallel_carry_harvest: the walk's two kernels for every station it reaches, each
    // into its own slot; the walk below reads them in its own order and keeps every write.  The
    // variance's call-solve-first refusal is the wrapper's, so a run that would refuse stays serial.
    const NetworkNormalEquations& kernel = est.normals();
    const bool ahead = networkHarvestParallel(run)
                       && est.sharedCovariance().rows() == kernel.numShared()
                       && est.sharedCovariance().cols() == kernel.numShared();
    std::vector<LedgerStationAhead> ledger_ahead;
    if (ahead) {
        std::vector<std::size_t> sta;
        for (size_t i = 0; i < stations.size(); ++i)
            if (est_index_of[i] >= 0 && !asm_res[i].qc_amb.empty()) sta.push_back(i);
        ledger_ahead.resize(stations.size());
        ctx.counters.n_harvest_ahead_ledger += static_cast<long long>(sta.size());
        #pragma omp parallel for schedule(dynamic) num_threads(run.setup.n_threads)
        for (long long k = 0; k < static_cast<long long>(sta.size()); ++k) {
            const std::size_t i = sta[static_cast<std::size_t>(k)];
            ledgerStationAhead(kernel, asm_res[i], static_cast<std::size_t>(est_index_of[i]), x_s,
                               ledger_ahead[i]);
        }
    }
    for (size_t i = 0; i < stations.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (R.qc_amb.empty()) continue;
        const std::size_t est_idx_hv = static_cast<std::size_t>(est_index_of[i]);
        Eigen::VectorXd xr, vhv;
        if (ahead) {
            LedgerStationAhead& la = ledger_ahead[i];
            // Two consumer calls in the section timers' count; the region's wall stays in the
            // block's net (a sum of thread times would exceed the block's wall).
            if (kernel.perfTiming()) {
                kernel.accumulateCovConsumer(0.0);
                kernel.accumulateCovConsumer(0.0);
            }
            if (!la.ok) continue;
            xr  = std::move(la.xr);
            vhv = std::move(la.var);
        } else {
            std::vector<Eigen::Index> cols_hv;
            cols_hv.reserve(R.qc_amb.size());
            for (const auto& pa : R.qc_amb) cols_hv.push_back(pa.col);
            try {
                xr  = est.reconstructStation(est_idx_hv, x_s);
                // The pin is a hard constraint (weight ~1e10), so the re-coupling edge
                // has to re-validate the value before applying it (invariant #7).  This
                // uses the border-exact variance (the one the coupling carry stashes), not the
                // diagonal route's border-inclusive one: the shared phase-bias column's uncertainty
                // moves the pin target and the realized frame together (common mode in
                // the handover step), so including it gates the wrong quantity in both
                // directions, refusing settled successors while passing a large real
                // error (§5.0's G21 case).  The ceiling has to bound the successor's
                // error relative to the shared frame, which is what this returns.
                vhv = est.pureConditionalLocalVarianceDiag(est_idx_hv, cols_hv);
            } catch (...) { continue; }
        }
        for (std::size_t a = 0; a < R.qc_amb.size(); ++a) {
            const PlAmb& pa = R.qc_amb[a];
            if (pa.col < 0 || pa.col >= xr.size()) continue;
            const double value_abs = pa.x_lin + xr(pa.col);
            if (!std::isfinite(value_abs)) continue;
            const double var = (a < static_cast<std::size_t>(vhv.size()))
                                   ? vhv(static_cast<Eigen::Index>(a)) : -1.0;
            // Key on "sat_signal", byte-identical to the election's `amb`
            // (kAmbiguityDelimiter is '_'), so the lookup needs no translation.
            AnchorHandoverLedger::Entry hv_e{value_abs, var};
            // network.phase_datum_handover_max_var_ratio: the arc's first-stash
            // conditional variance (0 = never carried ⇒ the ratio test refuses it),
            // read from the previous epoch's carry (this harvest precedes the leveling
            // harvest).
            {
                const auto lcit = net::getArc(ctx.entities.arcs, std::make_tuple(static_cast<int>(i), pa.sat, pa.signal), &net::ArcState::amb);
                if (lcit != nullptr) hv_e.var_first = lcit->var_first;
            }
            ctx.carry.handover.value_abs[{static_cast<int>(i), pa.amb_key}] = hv_e;
        }
    }
    ctx.carry.handover.primed = true;
}

void networkHarvestAmbiguityStation(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                                    const StationHarvestBlock& sb, std::size_t i) {
    // ---- From the run, the epoch and the harvest (the bindings, down to the marker that ends
    //      them; the text below uses these names). ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    double pl_now_s = ep.clock.pl_now_s;
    auto& n_cpl_harvest_fail = ctx.counters.n_cpl_harvest_fail;
    auto& n_cpl_stash_empty = ctx.counters.n_cpl_stash_empty;
    auto& n_cpl_stash = ctx.counters.n_cpl_stash;
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond;
    const double pl_max_gap_s = ctx.knobs.pl_max_gap_s;
    // Birth-prior floor that the stash records in LocalCarry::var_birth (RF-1 §3.3(b)).
    // 0.0 (default) ⇒ var_birth == var_first to the ULP, so the floor has no effect.
    const double amb_birth_var_floor = ctx.knobs.amb_birth_var_floor;
    // The σ-power of the birth floor's elevation mapping is the code weights' power,
    // because the floor states what a code-determined level is worth (RF-1 step 4,
    // design §3.3(b)).
    const double amb_elev_power = config_.getCodeElevationPower();
    // Per-arc carry-state trace (network.trace_amb_state).  The stride gates trajectory rows
    // only; an event row (birth / drop / erase) is written on every epoch.  Erase rows come from
    // the gap prune, the leveling vehicle's RAIM refloats and the phase-anchor re-reference; an erase
    // at an eq34 re-reference or a gross line of sight writes none.  Off: no row (byte-identical).
    const bool amb_state_on = ctx.knobs.trace_amb_state;
    const bool amb_state_tr =
        amb_state_on
        && (ctx.knobs.trace_amb_state_every <= 1
            || (static_cast<long long>(ctx.counters.n_loop_epochs)
                % ctx.knobs.trace_amb_state_every) == 0);
    // Age in epochs for the trace's relevel clock uses the run's own observed
    // inter-epoch spacing, so the column means the same thing at 1 s and 30 s cadence
    // without a nominal rate.  ctx.carry.pl_prev_now_s still holds the previous harvest's
    // stamp here: networkHarvestLocalCarries advances it after the last station's call
    // (network/carry/LocalCarryHarvest.cpp).
    const double amb_state_dt_ep_s = [&] {
        const double dt = pl_now_s - ctx.carry.pl_prev_now_s;
        return (std::isfinite(dt) && dt > 0.0 && dt <= pl_max_gap_s) ? dt : 0.0;
    }();
    SharedHistoryHarvest& shx_h = border.shx_h;
    const StationAssembly& R = asm_res[i];
    const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
    const std::vector<Eigen::Index>& cols = sb.cols;
    const Eigen::VectorXd& xr = sb.xr;
    const Eigen::VectorXd& vard = sb.vard;
    const std::shared_ptr<PlHarvestBlock>& hblk = sb.blk;
    const RelevelEpochState& relevel_ev = ep.events.slip.relevel;
    // ---- End of the bindings ----
    net::NetworkEntities& entities = ctx.entities;   // written: arcs
    for (size_t a = 0; a < R.pl_amb.size(); ++a) {
        const PlAmb& pa = R.pl_amb[a];
        if (pa.col < 0 || pa.col >= xr.size()) continue;
        const double value_abs = pa.x_lin + xr(pa.col);
        if (!std::isfinite(value_abs)) continue;
        double var;
        std::vector<CoupledShared> coupling;
        Eigen::VectorXd cross;   // (N_rr⁻¹)_{c_a c_b} over the station's carried columns, empty when off (F3)
        if (carry_cpl_cond) {
            auto hc = networkHarvestColumn(run, ep, border, est_idx, pa.col, hblk ? &cols : nullptr,
                                                            hblk ? &cross : nullptr);
            var = hc.first; coupling = std::move(hc.second);
            // Coupling observability: a failed harvest stashes nothing (an
            // earlier entry stays and ages); an empty regression degrades the
            // row to a plain diagonal, which only this counter shows.
            if (!(var > 0.0) || !std::isfinite(var)) ++n_cpl_harvest_fail;
            else if (coupling.empty())               ++n_cpl_stash_empty;
            else                                     ++n_cpl_stash;
        } else {
            var = (a < static_cast<size_t>(vard.size())) ? vard(a) : -1.0;
        }
        if (!(var > 0.0) || !std::isfinite(var)) continue;
        networkAmbiguityMonitorFeeds(run, ep, i, pa, value_abs, var);
        // Observatory (§18.12, in the measure-first form of
        // SPEC_lane_slip_response §7.3): at the first post-resume harvest the
        // restored regressor and this epoch's freshly derived one are both in hand,
        // and their agreement is the only direct evidence that the restored row
        // was frame-valid.  In the algebra, a row with A_r = e_c, A_s = M
        // contributes α(M − M_d)(M − M_d)ᵀ to the reduced shared normals and
        // α(y − β)(M − M_d) to the shared RHS, so M == M_d makes the row exactly
        // shared-neutral, and rel ≪ 1 shows that it was.  M == 0 (the diagonal
        // restore) is the maximal deviation.  Nothing is written back:
        // byte-identical on every solve artifact.
        if (ctx.carry.resume.cpl_census && carry_cpl_cond
            && !coupling.empty()) {
            const auto old = net::getArc(ctx.entities.arcs, std::make_tuple(
                static_cast<int>(i), pa.sat, pa.signal), &net::ArcState::amb);
            if (old != nullptr && !old->coupling.empty()) {
                networkResumeCouplingCensusRow(run, (*old), coupling);
            }
        }
        {
            // First-stash conditional variance: set once at the arc's birth and
            // kept across re-stashes (the σ-scale denominator of the handover ratio
            // ceiling; an erase-and-rebirth starts it over, and a re-level keeps it,
            // so a refloated arc reads as unconverged until it re-earns the level).
            const auto lkey = std::make_tuple(static_cast<int>(i), pa.sat, pa.signal);
            const auto oldc = net::getArc(ctx.entities.arcs, lkey, &net::ArcState::amb);
            const double var_first =
                (oldc != nullptr && oldc->var_first > 0.0)
                    ? oldc->var_first : var;
            // The arc's birth, birth_ep (the clock of the candidacy bar, and of the
            // retired F3 block admission age gate) and its seconds twin birth_s (the hard
            // window floor of the sim-only slip oracle: a truth slip stamped at or
            // before the entry's creation is already absorbed by the level the
            // harvest created and is not re-applied), is stamped by
            // localCarryStampBirth below, the single definition of the
            // first-stash-wins rule (network/driver/RunTypes.hpp).  The first stash
            // wins, the stamp is kept across re-stashes, and an erase-and-rebirth
            // restarts it (with no extra clause: the entry is gone, so
            // `oldc` is null and this epoch is the stamp).
            // Its "already stamped" test is `!= 0`, not `> 0` (SPEC_event_harness
            // §15.4): a warm-resume-restored entry carries
            // LocalCarry::kBirthEpRestored / kBirthSRestored so the rule can tell
            // "restored, true age not snapshotted ⇒ mature" from "never stashed ⇒
            // stamp it now".  With `> 0`, the first post-resume harvest would
            // re-stamp every restored arc as born at the resume epoch, and every
            // age gate would then see a network of newborns for min_age epochs.
            // The re-level stamp (introduced for the retired young-arc inflation,
            // SPEC_amb_iono_split_overcount §6.17 and §6.18).  The harvest sets it on
            // two events, after which a level's value is code-quality while its
            // harvested variance is phase-stiff:
            //   * the entry is created: a first stash, or the re-stash after an erase
            //     or the gap prune deleted it (no separate clause is needed, because
            //     the entry is gone);
            //   * the arc was freed this epoch, so this harvest re-levelled it
            //     from one epoch of code.
            // The float vehicle's drop sets it too (ambFloatDrop, AmbFloat.cpp).  The
            // freed predicate is that of networkAmbiguityMonitorFeeds below:
            // `relevel.free_ambs` is the latched set the PASS-B inject consulted
            // (empty when network.cycle_slip.relevel_free_epoch is off, so no knob
            // guard is needed, the same rule the census uses).  Every other
            // re-stash preserves the stamp, so the age keeps growing while the arc
            // matures.  This is not birth_s: a re-level keeps birth_s (by design,
            // the slip oracle's floor), and it is the re-level, not the birth,
            // that resets what the level is worth.
            const bool yng_created = (oldc == nullptr);
            const bool yng_freed =
                relevel_ev.free_ambs.count(
                    {static_cast<int>(i), pa.amb_key}) > 0;
            LocalCarry nlc{value_abs, var, pl_now_s, std::move(coupling)};
            nlc.var_first = var_first;
            // The birth prior in force (RF-1 §3.3(b),
            // docs/record/refound/RF-1_float_ambiguities_design.md): var_first floored by
            // the posture's code-noise scale, set once at birth and kept across
            // every re-stash and re-level as var_first is (an erase-and-rebirth
            // restarts it, because the entry is gone).  The floor defaults to 0.0,
            // which makes this var_first to the ULP; the drop (AmbFloat.cpp) restores the largest of
            // var_birth, var_first, its floors and the cover of a measured break.  It is maintained here
            // rather than at the drop site because what the arc was worth at birth
            // is a property of the birth, and the harvest is the only place that
            // sees an arc's first stash.
            // The floor is elevation-mapped as the code row weights are
            // (σ²(e) = σ²_zen / sin^{2p}(e), RF-1 step 4): a flat zenith floor would
            // be optimistic at the low elevations that hold the metre-plus tail
            // (§24.13 finding 2).  pa.elev_deg is −1 when the floor is unarmed or
            // the station's modeled set had no elevation for this satellite, and
            // ambFloatBirthFloor reads that as zenith.
            const double amb_floor_los =
                ambFloatBirthFloor(amb_birth_var_floor, pa.elev_deg,
                                   amb_elev_power);
            nlc.var_birth =
                (oldc != nullptr && oldc->var_birth > 0.0)
                    ? oldc->var_birth
                    : std::max(var_first, amb_floor_los);
            if (oldc == nullptr && amb_floor_los > var_first)
                ++ctx.counters.n_amb_birth_floored;
            // The drop stamp (RF-1 §7.2) is written by the drop
            // (AmbFloat.cpp) and carried forward unchanged by the harvest.
            nlc.dropped_ep =
                (oldc != nullptr) ? oldc->dropped_ep : 0;
            // Walk metric (RF-3a, A2).  This is the one site that sees the
            // pre-fold carried value and the post-fold stash together, so it is
            // where the amount the first fold after a drop absorbed can be
            // measured.  Measure-only, maintained whenever the vehicle is armed and
            // in both states of network.amb_float_drop_var_m2: an off run has to
            // report its walk for the on run's number to be comparable (standing
            // invariant #4).
            nlc.drop_walk_ph =
                (oldc != nullptr) ? oldc->drop_walk_ph : 0;
            if (nlc.drop_walk_ph > 0 && oldc != nullptr) {
                const double dv = std::abs(value_abs - oldc->value_abs);
                if (std::isfinite(dv)) {
                    if (nlc.drop_walk_ph == 1)
                        ctx.counters.amb_walk_fold1_m.push_back(dv);
                    else
                        ctx.counters.amb_walk_fold2_m.push_back(dv);
                }
                nlc.drop_walk_ph = (nlc.drop_walk_ph == 1) ? 2 : 0;
            }
            localCarryStampBirth(
                nlc, (oldc != nullptr ? oldc : nullptr),
                static_cast<long long>(ctx.counters.n_loop_epochs), pl_now_s);
            nlc.relevel_s = localCarryStampRelevel(
                yng_created ? 0.0 : oldc->relevel_s,
                yng_created, yng_freed, pl_now_s);
            // The arc's trajectory row (network.trace_amb_state, RF-1 §7.4),
            // written from the one site that sees the pre-stash entry and the
            // post-stash value together.  Measure-only: nothing below is read back,
            // and when off the whole block is unreachable.
            //
            // `folded` / `route` / `fold_var` are not re-derived here: they are the
            // record PASS B wrote into R.amb_state_fold at the site that emitted
            // the row, so a joint-block fallback or a non-finite-RHS screen on u_r
            // reads as what happened, not as what the knob posture implies.
            // n_folds counts only the epochs in which a prior acted, so it cannot
            // be derived from birth_ep: on the leveling vehicle it skips the epochs of
            // the free-epoch latch and the gap cliff, which the trace exists to show
            // (under float_kf those epochs fold and count).
            long long nlc_n_folds =
                (oldc != nullptr) ? oldc->n_folds : 0;
            if (amb_state_on) {
                const auto ff = R.amb_state_fold.find({pa.sat, pa.signal});
                const bool did_fold = (ff != R.amb_state_fold.end());
                if (did_fold) ++nlc_n_folds;
                AmbStateRow row;
                row.week    = static_cast<long long>(std::floor(pl_now_s / 604800.0));
                row.tow     = std::fmod(pl_now_s, 604800.0);
                row.station = stations[i].name;
                row.sat     = pa.sat;
                row.signal  = pa.signal;
                row.value_abs_m  = value_abs;
                row.var_m2       = var;
                row.var_first_m2 = nlc.var_first;
                row.var_birth_m2 = nlc.var_birth;
                row.fold_var_m2  = did_fold ? ff->second.first : 0.0;
                row.folded       = did_fold;
                row.route        = did_fold ? ff->second.second : AmbFoldRoute::None;
                row.n_folds      = nlc_n_folds;
                // Age reads the stamps after localCarryStampBirth, so a restored
                // arc reports the −1 sentinel instead of being re-stamped as a
                // newborn (SPEC_event_harness §15.4), and an unstamped relevel
                // clock reports −1 = "mature", not "age 0".
                row.age_ep = (nlc.birth_ep > 0)
                    ? (static_cast<long long>(ctx.counters.n_loop_epochs) - nlc.birth_ep)
                    : nlc.birth_ep;
                row.age_since_relevel_ep =
                    (nlc.relevel_s > 0.0 && amb_state_dt_ep_s > 0.0)
                        ? static_cast<long long>(
                              std::llround((pl_now_s - nlc.relevel_s)
                                           / amb_state_dt_ep_s))
                        : -1;
                // The event vocabulary is also used on the level vehicle for its
                // response paths, so runs of the two vehicles compare row for row.
                // On the level vehicle a `drop:` here is an inject the response
                // skipped (folded 0); under float_kf it is an arc the drop had
                // loosened and that folded (folded 1).  Precedence follows the
                // inject's own order of tests.
                const bool reseed_now = pendingReseed(stations[i].params, pa.amb_key);
                const double gap_now = (oldc != nullptr)
                    ? (pl_now_s - oldc->last_seen_s) : 0.0;
                if (yng_created)          row.event = "birth";
                else if (reseed_now)      row.event = "drop:reseed";
                else if (yng_freed)       row.event = "drop:relevel_free";
                else if (gap_now > pl_max_gap_s) row.event = "drop:stale_gap";
                // The stride gates trajectory rows; an event row is always
                // written, so the stride hides no birth and no drop.
                if (amb_state_tr || !row.event.empty())
                    ctx.carry.amb_state_rows.push_back(std::move(row));
            }
            nlc.n_folds = nlc_n_folds;
            net::putArc(entities, lkey, &net::ArcState::amb) = std::move(nlc);
            networkSharedHistoryNoteEntry(shx_h, est_idx, pa.col, SharedHistoryMap::Amb,
                                          static_cast<int>(i), pa.sat, pa.signal);   // no-op off
        }
        if (hblk && cross.size() == hblk->C.rows()) {
            // Local block (F3): row a of the station's harvest block is this
            // column's n_c read at every carried column (its own entry equals
            // `var`); the entry points at the block and its index, so the next
            // inject can pair it with any sibling stashed at this harvest, and
            // with nothing else.
            hblk->C.row(static_cast<Eigen::Index>(a)) = cross.transpose();
            auto& ent = net::putArc(entities, std::make_tuple(static_cast<int>(i), pa.sat, pa.signal), &net::ArcState::amb);
            ent.blk = hblk;
            ent.blk_idx = static_cast<int>(a);
        }
        // The fresh value is now stashed, so no re-seed mark may outlive it and the
        // next epoch resumes normal carry on the new arc.  A guard: PASS B's pre-pass
        // (networkBirthLocalStates) already consumed the mark of every ambiguity recorded
        // here, so there is none to clear, and a value skipped above keeps none; the marks of
        // RAIM and the gross line-of-sight screen are set after this harvest.
        clearPendingReseed(stations[i].params, pa.amb_key);
    }
}

void networkAmbiguityMonitorFeeds(NetworkRun& run, const NetworkEpoch& ep, const std::size_t i,
                                  const PlAmb& pa, const double value_abs, const double var) {
    // ---- From the run, the epoch and the harvest (the bindings, down to the marker that ends
    //      them; the text below uses these names). ----
    NetworkRunContext& ctx = run.ctx;
    std::vector<NetStation>& stations = run.setup.stations;
    NetworkCarryVce& carry_vce_est = run.engines.carry_vce;
    NetworkPriorResidual& prires_est = run.engines.prires;
    double pl_now_s = ep.clock.pl_now_s;
    const std::set<std::pair<std::string, std::string>>& eq34_reref = ep.events.phase_datum.eq34_reref;
    const bool   carry_vce = ctx.knobs.carry_vce;
    const double pl_max_gap_s = ctx.knobs.pl_max_gap_s;
    const double pl_q_amb = ctx.knobs.pl_q_amb;
    const double pl_var_floor = ctx.knobs.pl_var_floor;
    // Prior-residual census: the pl family's feed arm, one of the per-family bools resolved
    // once at run start, so an off run pays one bool test per ambiguity and
    // nothing else.
    const bool   prires_pl   = ctx.knobs.prires_pl;
    const RelevelEpochState& relevel_ev = ep.events.slip.relevel;
    // ---- End of the bindings ----
    // LS-VCE monitor (M2): fold this ambiguity carry's post-fit innovation
    // (carried prior − freshly solved) into the monitor before the stash
    // overwrites the prior.  Only rows that carried a prior this epoch
    // qualify, mirroring the inject predicate: a live prior within max-gap,
    // not a slip or refloat (pending reseed), and not an eq34 re-referenced
    // arc (a frame step, not noise).
    // Prior-residual census: the same (prior − solved, gap, post_var,
    // fold_var) tuple the VCE monitor folds, but without its two exclusions,
    // which become the RESPONDED / FRAME labels; that population is what a
    // detector exists to find and what a variance component should drop.
    // Hoisted above the monitor so both read one qualification.
    //
    // `folded` is reproduced from the leveling vehicle's inject predicate, not
    // mirrored by hand: its clauses are pure functions of values still in scope
    // here (the carry entry, the gap, the latched free set, pa.x_lin and
    // var_eff).  Under float_kf a latched arc does fold, at the dropped variance,
    // while `folded` reads false for it.  An error here matters: the folded branch
    // on an unfolded row inflates |t| about 3000× through the ε clamp and would make
    // the positive control pass vacuously.  Two clauses cannot be reproduced here
    // and are assumed to hold, since the ambiguity reached R.pl_amb: the gauge-pin
    // exclusion and the h2local column lookup.  eq34_reref is a frame label for pl:
    // the election erased the carries of a re-referenced band before PASS B, so
    // such an arc has no entry here and the label does not occur.
    const bool prires_want = prires_pl && prires_est.enabled();
    if (carry_vce || prires_want) {
        const auto oc = net::getArc(ctx.entities.arcs, std::make_tuple(static_cast<int>(i), pa.sat, pa.signal), &net::ArcState::amb);
        const bool reseed_pending = pendingReseed(stations[i].params, pa.amb_key);
        const bool reref = eq34_reref.count({pa.sat, pa.signal}) > 0;
        // Harvest guard (SPEC_slip_relevel_walk): a freed or bridged arc's
        // (prior − solved) innovation is slip-scale, and without this guard
        // it would be ingested as a clean row (the PASS-B pre-pass consumed
        // the detector's own mark, so reseed_pending is false here for every
        // slip the detector caught).
        const bool relevel_freed =
            relevel_ev.free_ambs.count({static_cast<int>(i), pa.amb_key}) > 0;
        const bool relevel_bridged =
            relevel_ev.bridged.count(
                {static_cast<int>(i), pa.sat, pa.signal}) > 0;
        if (oc != nullptr) {
            const double gapv = pl_now_s - oc->last_seen_s;
            if (gapv >= 0.0 && gapv <= pl_max_gap_s) {
                const double fold_var_hand =
                    [&] {
                        double v = oc->var + pl_q_amb * std::max(0.0, gapv);
                        // Under F3 (phase_leveling_local_block) a column carried
                        // in a whitened block folded with the block's joint Σ,
                        // whose diagonal for this column is this hand value
                        // (plus the kappa-shrink / departed terms neither path
                        // mirrors), so the mirror reports Σ's diagonal, the
                        // column's marginal prior variance.  This is
                        // deliberate: the census standardizes e by the marginal
                        // prior σ the column carried.
                        if (pl_var_floor > 0.0) v = std::max(v, pl_var_floor);
                        return v;
                    }();
                // VCE apply (M2 v2): the PASS-B injector multiplies the same
                // hand value by the same α² (the factor table is refreshed once
                // per epoch, at the end, so inject and harvest read one value),
                // so `fold_var` here is the variance the fold used.  Both
                // consumers need that: the census standardizes by the used
                // weight, and the monitor's sigma_hat_post reads 1 at
                // convergence only if its denominator is the used weight too.
                // The hand value is passed alongside because it is the factor
                // iteration's own denominator and has to stay independent of
                // α².  The factor is 1 when off.
                const double fold_var =
                    fold_var_hand * ctx.carry.vce_apply.factor(
                                        NetworkCarryVceApply::kPl, pa.sat);
                // Open issue (separate work): the census numerator.  `innov`
                // is the raw carried-minus-solved difference.  Under the
                // conditional coupling the carried prior's RHS is not
                // `value_abs` alone: the coupling rows add Σ M_rj·ŝ_prev,j to
                // it (the `rhs += cs.coeff * cs.s_prev` accumulation in
                // Coupling.cpp), so on a coupled posture this ê and the
                // ê the fold saw differ by the regressor term.  The denominator
                // side of the same mismatch produces the r_negative population
                // (post_var > fold_var, because the harvested posterior is a
                // conditional variance), which the census re-partitions into
                // its own RNEG class instead of letting it head the ladder.
                // Aligning the numerator is not part of that change, on
                // purpose: it would move every coupled family's ê and therefore
                // its σ̂₀, which is solve-adjacent measurement work with its own
                // A/B.
                const double innov = oc->value_abs - value_abs;
                if (carry_vce && !reseed_pending && !reref
                    && !relevel_freed && !relevel_bridged)
                    carry_vce_est.addRow("pl", pa.sat, innov,
                                         gapv, var, fold_var, fold_var_hand);
                if (prires_want) {
                    NetworkPriorResidual::Input in;
                    in.family   = "pl";
                    in.sat      = pa.sat;
                    in.signal   = pa.signal;
                    in.station  = static_cast<int>(i);
                    in.e        = innov;
                    in.fold_var = fold_var;
                    in.post_var = var;
                    in.gap_s    = gapv;
                    // The leveling vehicle's inject predicate, reproduced (see above):
                    // there a freed arc's inject was skipped.  Under float_kf it folded,
                    // and this reads false all the same.  Nothing fills the bridged set.
                    in.folded   = !reseed_pending && !relevel_freed
                               && std::isfinite(pa.x_lin)
                               && fold_var > 0.0;
                    in.label = (reseed_pending || relevel_freed || relevel_bridged)
                                   ? PriorResidualLabel::Responded
                             : reref ? PriorResidualLabel::Frame
                                     : PriorResidualLabel::Clean;
                    in.mech  = reseed_pending   ? "reseed"
                             : relevel_bridged  ? "delta_bridge"
                             : relevel_freed    ? "relevel_free"
                             : reref            ? "eq34_reref" : "";
                    prires_est.addRow(in);
                }
            }
        }
    }
}

void networkPruneAmbiguities(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events) {
    // ---- From the run, the epoch and the harvest (the bindings, down to the marker that ends
    //      them; the text below uses these names). ----
    NetworkRunContext& ctx = run.ctx;
    std::vector<NetStation>& stations = run.setup.stations;
    double pl_now_s = ep.clock.pl_now_s;
    // Per-arc carry-state trace (network.trace_amb_state): each pruned entry writes its
    // `erase:gap_prune` row, at any stride.  Erases at an eq34 re-reference, a gross line of
    // sight or a station's cold drop write no row, so the file is no complete inventory.
    // Off, the capture below is unreachable (byte-identical).
    const bool amb_state_on = ctx.knobs.trace_amb_state;
    // ---- End of the bindings ----
    net::ArcTable& arc_rows = ctx.entities.arcs;   // written
    // Carry-retirement census: the departures.  The fleet-scale "cliff" of §1.3 is not this
    // prune but the inject-side stale skip (networkAmbiguityCarryColumns above): the harvest
    // has refreshed last_seen_s for every arc it stashed.  The prune reads only last_seen_s,
    // so any claim that it improves quality has to be measured, not assumed.
    // The fleet size is captured before the loop, so "fleet-scale" is a ratio.
    // The horizon is the registry's (network.phase_leveling_max_gap_s, the same double
    // as pl_max_gap_s).
    const long long fleet_before = static_cast<long long>(net::present(ctx.entities.arcs, &net::ArcState::amb));
    const long long n_pruned = carryGapPrune(
        arc_rows, &net::ArcState::amb, pl_now_s,
        ctx.params.spec(NetworkParamKind::Ambiguity).gap_horizon_s,
        [&](const ArcId& id, const LocalCarry& lc) {
            // Capture before the erase (RF-1 §7.4, D3).  This is the one
            // retirement path that design §3.4 keeps as an erase ("this is a
            // different arc"), so its inventory is the control against which
            // the three that become bounded drops are read.
            if (amb_state_on) {
                const int sidx = id.station.index;
                ambStateNoteErase(
                    ctx,
                    static_cast<long long>(std::floor(pl_now_s / 604800.0)),
                    std::fmod(pl_now_s, 604800.0),
                    (sidx >= 0 && sidx < static_cast<int>(stations.size()))
                        ? stations[sidx].name : std::string{},
                    net::satKey(id.sat), net::signalKey(id.signal),
                    lc, "gap_prune");
            }
            // The decoupling edge of the carry itself.
            // The key is buffered for the roster's audit pass, which owns the
            // trace bundle and the epoch time and writes the
            // `ARC arc_death reason=horizon` row (under its trace switch) and
            // counts it; without that, this retirement would leave no record.
            // The list is one of the epoch's events, so the next epoch starts with an
            // empty one.  The audit only reads it, and nothing in the solve reads it.
            if (ctx.roster.active)
                events.harvest.sid_carry_prune_deaths.push_back(net::arcTuple(id));
            // An arc the float vehicle's drop already dropped
            // this epoch (networkAmbFloatApplyDrops stamps dropped_ep with this
            // epoch's n_loop_epochs before PASS B; this harvest runs later in the
            // same epoch, and the counter does not move in between).
            if (lc.dropped_ep > 0
                && lc.dropped_ep
                       == static_cast<long long>(ctx.counters.n_loop_epochs))
                ++ctx.counters.prm_pruned_after_drop;
        });
    if (n_pruned > 0) {
        ctx.counters.n_cr_gap_prune += n_pruned;
        prmRespond(ctx.counters.prm_resp, ResponseSite::AmbGapPrune, n_pruned);
        ++ctx.counters.n_cr_gap_prune_epochs;
        if (n_pruned > ctx.counters.n_cr_gap_prune_max) {
            ctx.counters.n_cr_gap_prune_max       = n_pruned;
            // Week/TOW, not pl_now_s: every trace CSV and log line in the run is
            // keyed on TOW, so a continuous-GPS-seconds handle (~1.4e9) would not
            // match anything a reader can search for.
            ctx.counters.n_cr_gap_prune_max_week  =
                static_cast<long long>(std::floor(pl_now_s / 604800.0));
            ctx.counters.cr_gap_prune_max_tow     = std::fmod(pl_now_s, 604800.0);
            ctx.counters.n_cr_gap_prune_max_fleet = fleet_before;
        }
    }
}

// ---- End of the harvest half ----

// ---- PASS B serial tallies (the produce wrote each station's slot; these fold the slots into the run) ----

void networkAmbiguityFreeEpochTally(NetworkRunContext& ctx,
                                      const std::vector<StationAssembly>& asm_res) {
    const bool   relevel_free_on = ctx.knobs.relevel_free_on;
    // Free-epoch skips (slip re-leveling): fold the per-station counts (serial, post-produce,
    // the same discipline as the coupling fold).
    if (relevel_free_on)
        for (const StationAssembly& Rc : asm_res)
            ctx.counters.n_relevel_free_skips += Rc.relevel_free_skips;
}

void networkAmbiguityStaleSkipTally(NetworkRunContext& ctx,
                                     const std::vector<StationAssembly>& asm_res,
                                     const SyncedEpoch& se) {
    // Fold the inject-side stale skips (the cliff mechanism, SPEC_withhold_era_release
    // §8) and record the worst epoch with a handle a trace filter can use.
    {
        long long stale_ep = 0, stale_sta = 0;
        for (const StationAssembly& Rc : asm_res)
            if (Rc.inject_stale_skips > 0) { stale_ep += Rc.inject_stale_skips; ++stale_sta; }
        if (stale_ep > 0) {
            ctx.counters.n_cr_inject_stale += stale_ep;
            ++ctx.counters.n_cr_inject_stale_epochs;
            if (stale_ep > ctx.counters.n_cr_inject_stale_max) {
                ctx.counters.n_cr_inject_stale_max      = stale_ep;
                ctx.counters.n_cr_inject_stale_max_week = se.time.week;
                ctx.counters.cr_inject_stale_max_tow    = se.time.tow;
                ctx.counters.n_cr_inject_stale_max_sta  = stale_sta;
            }
        }
    }
}

// ---- End of the PASS B serial tallies ----

} // namespace GnssProcessor
