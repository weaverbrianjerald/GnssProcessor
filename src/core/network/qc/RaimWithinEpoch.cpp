/**
 * @file RaimWithinEpoch.cpp
 * @brief Stages 13 and 14 of the network solve: the within-epoch RAIM tier
 *        T2, the A4 sigma0 ceiling and the sigma0 exit's tail; the tier's run-end report.
 */

#include "network/qc/RaimWithinEpoch.hpp"
#include "network/solve/SolveGlue.hpp"   // SolveDatum and the other typed values of the solve
#include "network/solve/SolveStations.hpp"   // networkCarriedPriorsInstalled, networkStationsFormedAhead
#include "network/solve/StationResiduals.hpp"   // every station's residuals on the solve that stands
#include "network/runend/RunEnd.hpp"     // NetworkRunEndView (the run-end report)

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // systemOfSat, letterOfSat, constellationKey, SignalId
#include "config/GnssConfig.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ClockAnchor.hpp"   // guarded temporal clock anchor
#include "network/carry/ClockClone.hpp"    // the one-epoch clock clone
#include "network/carry/SharedHistory.hpp" // the shared history
#include "network/solve/DatumGraph.hpp"   // datum graph census: the per-epoch spectral hand-off
#include "network/diag/FrameDiag.hpp"   // networkDatumInfoRatio (invariant #7)
#include "network/solve/HandoverStransform.hpp"   // the clock-pivot handover S-transform (queue 1(b))
#include "network/solve/PhaseDatum.hpp"
#include "network/solve/PivotHandover.hpp"
#include "network/qc/PrefitCensus.hpp"   // networkPrefitSigma0, the census-fed H σ̂₀ (H-rider)
#include "network/qc/Raim.hpp"           // RaimPoolAdmissionTally: the within-epoch pool's admission tally
#include "network/qc/PostFitSlip.hpp"    // the post-fit slip flag (network.raim_postfit_slip)
#include "network/qc/CrossSectionTest.hpp"   // kCrossSectionColdNu (the flag's run-end line)
#include "network/qc/PostFitCode.hpp"    // the post-fit code test (network.raim_postfit_code)
#include "network/qc/GrossLos.hpp"       // the gross line-of-sight screen's declaring epoch (network.gross_los_tested_edges)
#include "network/qc/StationOpen.hpp"    // the earthquake response's route A (network.station_open_response)
#include "network/carry/StationPositionPrior.hpp"   // stationPositionOpenEdit (route A's rows)
#include "network/state/Entities.hpp"    // the station's position record (route A's opening)
#include "network/ar/RingFix.hpp"        // NetworkRingFix (the post-fit flag reads which links are held)
#include "network/ar/RingFixStopStation.hpp"   // whether the test after a stop asked the stations (route A then does not)
#include "network/ar/RingFixStopTest.hpp"   // kRingFixStopPinSigmaM
#include "network/solve/ChainChordTable.hpp"   // chainWavelengthM (the projection's wavelengths)
#include "network/qc/Relevel.hpp"
#include "network/qc/RhsAttrib.hpp"   // flight-recorder trip latch and inline A4 dump (INC-5)
#include "network/qc/RobustStats.hpp"
#include "network/qc/Vcf.hpp"        // the stage-2 phase scale of the pool (network.vcf_apply_phase)
#include "network/assembly/RowClassify.hpp"   // the row tags' readers: the pools' admission rule
#include "network/solve/Sbasis.hpp"
#include "filter/StateKeySchema.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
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
#include "network/carry/DdPriorBuild.hpp"   // the replay's builders (T-F)

namespace GnssProcessor {

// ---- T2's constants and working state (hand-written) ----

/// The within-epoch adaptation budget (re-solves per epoch), and the undo's station-drop budget.
constexpr int    kMaxAdapt   = 5;
/// A WE-CI de-weighted code row: w x 1e-2 = sigma x 10.
constexpr double kWeCiCodeWeightScale = 1e-2;   // de-weighted code row: w×1e-2 = σ×10

/// The within-epoch tier's working state for one epoch: the locals the
/// frozen T2 block shared between its assessment, its replay and its adaptation loop.
struct WeEpochState {
    bool   we_ci{false};                         ///< network.raim_we_code_iono
    std::vector<char> ci_cb_col;                 ///< WE-CI: shared columns that are satellite code biases
    std::vector<char> orig_added;                ///< stations the primary solve admitted
    bool   data_rows_only{false};                ///< admission rule (network.raim_pool_data_rows_only)
    double s0_code_we{0.0};                      ///< the last assessment's WE-CI code-pool sigma0
    double s0_iono_we{0.0};                      ///< the last assessment's WE-CI iono-pool sigma0
    std::map<std::string, double> ci_sat_code_max;   ///< sat -> max standardized code row (last assessment)
    std::map<int, double>         ci_sta_max;        ///< station -> max standardized code/iono row (last assessment)
    std::set<std::string>         dw_code_sats;      ///< chosen satellite code-row de-weights
    std::string    replay_fail_at;               ///< the station being re-added when a replay threw
    int            replay_fail_idx{-1};          ///< its index; -1 for the shared system and the solve
    std::set<int>  undo_dropped;                 ///< stations an undo could not re-add
    long long      we_free_replay{0};            ///< carried arcs whose prior the current replay withholds
    StationResiduals resid;                      ///< every station's residuals on the solve that stands (weResiduals); dropped by weReplay
};

/// Every station's residuals on the solve that stands: formed by the first check after a solve, read by the
/// later ones.  While they are held, @p x_s is only compared with the solution they were formed on.
/// Every change of the solve runs through weReplay, which drops them first.  Any new writer of the estimator, of
/// the station-slot map or of the standing solution in this tier has to drop them too: the comparison is a second
/// line of defence, which forms them anew and counts it, and it does not see a change that leaves the solution's
/// bytes as they were.
/// @param run          The run (read), but for the counter we_resid_stale.
/// @param ep           The epoch (read: assembly).
/// @param est_index_of The station-slot map (read).
/// @param x_s          The solution that stands (read).
/// @param st           [in/out] T2's state: resid.
/// @return The held residuals, valid until the next replay.
static const StationResiduals& weResiduals(NetworkRun& run, const NetworkEpoch& ep,
                                           const std::vector<int>& est_index_of, const Eigen::VectorXd& x_s,
                                           WeEpochState& st) {
    return networkStationResidualsOn(run, ep, est_index_of, x_s, st.resid, run.ctx.counters.we_resid_stale);
}

// ---- The post-fit slip flag's samples (network.raim_postfit_slip; network/qc/PostFitSlip.hpp) ----
/// Every station's links with two phase bands of distinct wavelength: the projection of their post-fit residuals at
/// @p xs on the direction the slant ionosphere cannot absorb, the link's elevation, and whether a detector freed one
/// of its ambiguities this epoch (the free-epoch latch).
static std::vector<PostFitSlipSample> psfSamples(NetworkRun& run, const NetworkEpoch& ep,
                                                 const std::vector<int>& est_index_of, const Eigen::VectorXd& xs) {
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const RelevelEpochState& relevel = ep.events.slip.relevel;
    const std::size_t n_sta = run.setup.stations.size();
    std::vector<PostFitSlipSample> out;
    for (std::size_t i = 0; i < n_sta && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (!R.ok || R.A_s.cols() != xs.size() || R.y.size() == 0) continue;
        Eigen::VectorXd x_r;
        try { x_r = est.reconstructStation(static_cast<std::size_t>(est_index_of[i]), xs); }
        catch (...) { continue; }
        if (x_r.size() != R.A_r.cols()) continue;
        const Eigen::VectorXd v = R.y - R.A_s * xs - R.A_r * x_r;
        std::map<std::string, std::map<std::string, double>> phase;   // sat -> code -> residual (m)
        for (Eigen::Index row = 0; row < v.size(); ++row) {
            const RowTag& tag = rowTagAt(R, row);
            const double w = (row < R.w.size()) ? R.w(row) : 1.0;
            if (rowClassOfKind(tag.kind, w) != NetRowClass::ObsPhase || !tag.sat.valid()) continue;
            const std::string code = rowObservationCode(tag);
            if (!code.empty() && std::isfinite(v(row))) phase[tag.sat.str()][code] = v(row);
        }
        std::map<std::string, double> elev;
        if (i < modeled.size())
            for (const PppObservation& o : modeled[i]) elev[o.satellite] = o.elevation;
        for (const auto& [sat, codes] : phase) {
            if (codes.size() < 2) continue;
            std::string c1, c2;
            double l1 = 0.0, l2 = 0.0;
            for (const auto& [code, r] : codes) {
                const double lam = chainWavelengthM(sat, code);
                if (!(lam > 0.0)) continue;
                if (c1.empty() || lam < l1) { c1 = code; l1 = lam; }
                if (c2.empty() || lam > l2) { c2 = code; l2 = lam; }
            }
            if (c1.empty() || c2.empty() || !(l2 > l1 * 1.01)) continue;
            const auto el = elev.find(sat);
            PostFitSlipSample s;
            s.sta = static_cast<int>(i);
            s.sat = sat;
            s.elev_deg = el != elev.end() ? el->second : 0.0;
            s.p_m = postFitSlipProjection(codes.at(c1), codes.at(c2), l1, l2);
            s.freed = relevel.free_ambs.count({static_cast<int>(i), StateKeys::makeAmbiguityKey(sat, c1)}) > 0
                   || relevel.free_ambs.count({static_cast<int>(i), StateKeys::makeAmbiguityKey(sat, c2)}) > 0;
            out.push_back(std::move(s));
        }
    }
    return out;
}

// ---- The post-fit code test's rows (network.raim_postfit_code; network/qc/PostFitCode.hpp) ----
/// Every code row's post-fit residual at the solve @p xs, with its signal, elevation and weight.
static std::vector<PostFitCodeRow> pfcRows(NetworkRun& run, const NetworkEpoch& ep,
                                           const std::vector<int>& est_index_of, const Eigen::VectorXd& xs) {
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const std::size_t n_sta = run.setup.stations.size();
    std::vector<PostFitCodeRow> out;
    for (std::size_t i = 0; i < n_sta && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (!R.ok || R.A_s.cols() != xs.size() || R.y.size() == 0) continue;
        Eigen::VectorXd x_r;
        try { x_r = est.reconstructStation(static_cast<std::size_t>(est_index_of[i]), xs); }
        catch (...) { continue; }
        if (x_r.size() != R.A_r.cols()) continue;
        const Eigen::VectorXd v = R.y - R.A_s * xs - R.A_r * x_r;
        std::map<std::string, double> elev;
        if (i < modeled.size())
            for (const PppObservation& o : modeled[i]) elev[o.satellite] = o.elevation;
        for (Eigen::Index row = 0; row < v.size(); ++row) {
            const RowTag& tag = rowTagAt(R, row);
            if (!isCodeObservationKind(tag.kind) || !tag.sat.valid() || !std::isfinite(v(row))) continue;
            const std::string code = rowObservationCode(tag);
            if (code.empty()) continue;
            const auto el = elev.find(tag.sat.str());
            PostFitCodeRow r;
            r.sta = static_cast<int>(i);
            r.sat = tag.sat.str();
            r.signal = code;
            r.elev_deg = el != elev.end() ? el->second : 0.0;
            r.r_m = v(row);
            r.w = (row < R.w.size()) ? R.w(row) : 1.0;
            out.push_back(std::move(r));
        }
    }
    return out;
}

// ---- The code leave-out of the re-add (declared in network/qc/RaimWithinEpoch.hpp) ----
int networkWeCodeLeaveOut(const StationAssembly& R, const std::set<std::string>& sats, Eigen::VectorXd& w) {
    int n = 0;
    for (Eigen::Index row = 0; row < R.w.size(); ++row) {
        const RowTag& tag = rowTagAt(R, row);
        if (!isCodeObservationKind(tag.kind) || !tag.sat.valid() || !sats.count(tag.sat.str())) continue;
        if (w.size() == 0) w = R.w;
        w(row) *= kWeCodeLeaveOutWeightScale;
        ++n;
    }
    return n;
}

// ---- Solve stages (generated by scripts/nom_sg_cut.py) ----
/// One row's WE-CI role, from its tag (the former ci_classify lambda).
/// @param ci_cb_col The shared columns that are satellite code biases (read).
/// @param R         The station's assembly (read).
/// @param row       The row.
/// @param sh_row    [out] An SH tie row.
/// @param code_row  [out] A code observation row with a satellite code-bias partial.
/// @param row_sat   [out] The satellite the tag names, for a code row only.
static void weClassifyCiRow(const std::vector<char>& ci_cb_col, const StationAssembly& R, Eigen::Index row,
                            bool& sh_row, bool& code_row, std::string& row_sat) {
    const RowTag& tag = rowTagAt(R, row);
    sh_row = (tag.kind == ContributionKind::ShIonoTie);
    code_row = false;
    row_sat.clear();
    if (sh_row || !isCodeObservationKind(tag.kind)) return;
    for (Eigen::Index c = 0; c < R.A_s.cols(); ++c) {
        const std::size_t u = static_cast<std::size_t>(c);
        if (u < ci_cb_col.size() && ci_cb_col[u] && R.A_s(row, c) != 0.0) {
            code_row = true;
            if (tag.sat.valid()) row_sat = tag.sat.str();
            return;
        }
    }
}

/// The within-epoch assessment of a shared solution (the former assess lambda):
/// the robust sigma0 over the carried-ambiguity phase pool, the median-polish effects
/// and, with WE-CI armed, the code and ionosphere pools.
/// @param run          The run: the pool tally (ctx counters) is written.
/// @param ep           The epoch, read: assembly (asm_res).
/// @param datum        The clock datum (read: plan).
/// @param est_index_of The station-slot map (read).
/// @param st           [in/out] T2's state: the held residuals, and the WE-CI pools' outputs are written.
/// @param we           [in/out] The outcome: the per-constellation pools are refilled.
/// @param xs           The solution assessed (read).
/// @param sigma0_out   [out] The robust sigma0.
/// @param sat_eff      [out] The per-satellite effects.
/// @param sta_eff      [out] The per-station effects.
/// @param arc_eff      [out] The per-arc interactions.
static void weAssess(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                     const std::vector<int>& est_index_of, WeEpochState& st, WithinEpochOutcome& we,
                     const Eigen::VectorXd& xs, double& sigma0_out, std::map<std::string, double>& sat_eff,
                     std::map<int, double>& sta_eff,
                     std::map<std::pair<int, std::string>, double>& arc_eff) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    auto& stations = setup.stations;
    const double raim_s0_floor = ctx.knobs.raim_s0_floor; // floor on the robust a-posteriori σ̂0 (1.0 default; lower lets σ̂0 < 1)
    const bool   raim_redun    = ctx.knobs.raim_redun; // Baarda per-row r_i normalization of the RAIM residual (B2)
    const bool   perconst_on       = ctx.knobs.perconst_on;          // per-constellation carve-out of the A4 σ̂0 withhold (RTA-10)
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    const NetworkSbasis::Plan& plan = datum.plan;
    const bool& we_ci = st.we_ci;
    std::map<std::string, double>& ci_sat_code_max = st.ci_sat_code_max;   // written
    std::map<int, double>& ci_sta_max = st.ci_sta_max;   // written
    double& s0_code_we = st.s0_code_we;   // written
    double& s0_iono_we = st.s0_iono_we;   // written
    const std::vector<char>& orig_added = st.orig_added;
    const bool& we_data_rows_only = st.data_rows_only;
    std::map<char, std::vector<double>>& we_sigma0_pool_c = we.sigma0_pool_c;   // written
    auto ci_classify = [&](const StationAssembly& R, Eigen::Index row,
                           bool& sh_row, bool& code_row, std::string& row_sat) {
        weClassifyCiRow(st.ci_cb_col, R, row, sh_row, code_row, row_sat);
    };
    // ---- End of the bindings ----
    auto& pool_tally = ctx.counters.raim_pool_within;
    ++pool_tally.walks;
    // The pool's unit: 1 (the a priori model) unless network.vcf_apply and network.vcf_apply_phase are on and a
    // phase scale is identifiable, which then divides the phase pool's statistics, so sigma0, the trigger, raim_k,
    // the floor and the withhold ceiling read in calibrated sigma.
    const double vcf_unit =
        ctx.knobs.vcf_apply_phase ? networkVcfApplyScale(ctx.carry.vcf, VcfKind::Phase) : 1.0;
    if (ctx.knobs.vcf_apply) {
        if (vcf_unit != 1.0) ++ctx.counters.vcf_we_applied;
        if (!ctx.counters.vcf_we_logged && vcf_unit != 1.0) {
            ctx.counters.vcf_we_logged = true;
            run.log->info("Network (VCF apply): the within-epoch RAIM pool reads the phase scale "
                          "{:.4f} (pooled statistics divided by it) from TOW {:.1f}.",
                          vcf_unit, ep.se.time.tow);
        }
    }
    std::vector<double> r_pool;
    std::vector<double> ci_code_pool, ci_iono_pool;   // per-pool standardized rows (WE-CI)
    if (we_ci) { ci_sat_code_max.clear(); ci_sta_max.clear(); }
    if (perconst_on) we_sigma0_pool_c.clear();   // re-partition per assess (RTA-10)
    std::map<std::pair<int, std::string>, double> cell_max;
    const StationResiduals& residuals = weResiduals(run, ep, est_index_of, xs, st);
    for (size_t i = 0; i < stations.size(); ++i) {
        // Prioritized datum: keep the legacy pivot station in the σ̂0 pool, as
        // it carries fault-testable non-anchored arcs; its anchored (pinned)
        // keys are already absent from R.pl_amb (per-(sat, signal) partition).
        if (!orig_added[i] || est_index_of[i] < 0
            || (!phase_datum_prioritized && stations[i].is_pivot)) continue;
        const StationAssembly& R = asm_res[i];
        if (R.A_s.cols() != xs.size()) continue;
        // WE-CI also screens stations with no carried ambiguity (their code
        // and iono rows are data too); with it off, such stations are skipped.
        if (R.pl_amb.empty() && !we_ci) continue;
        const Eigen::VectorXd* held = residuals.read(i, est.normals());
        if (held == nullptr) continue;
        const Eigen::VectorXd& resid = *held;
        Eigen::VectorXd row_r;   // per-row Baarda redundancy, empty when off (B2)
        if (raim_redun) {
            try {
                row_r = est.rowRedundancy(static_cast<std::size_t>(est_index_of[i]),
                                          R.A_s, R.A_r, R.w, plan.shared_datum);
            } catch (...) { row_r.resize(0); }
        }
        std::vector<char> pool_row_seen(static_cast<std::size_t>(R.A_r.rows()), 0);
        for (const auto& pa : R.pl_amb) {
            if (pa.col < 0 || pa.col >= R.A_r.cols()) continue;
            // The column's subject, read with the knob on only.
            const RowTag pa_subject = we_data_rows_only
                                          ? raimPoolColumnSubject(pa.sat, pa.signal)
                                          : RowTag{};
            double r_max = 0.0;
            for (Eigen::Index row = 0; row < R.A_r.rows(); ++row) {
                const bool clears = std::abs(R.A_r(row, pa.col)) > 0.5;
                if (!clears && !we_data_rows_only) continue;
                const RowTag& row_tag = rowTagAt(R, row);
                const ContributionKind row_kind = row_tag.kind;
                const bool admitted =
                    raimPoolAdmitsRow(row_tag, clears, pa_subject, we_data_rows_only);
                if (we_data_rows_only) {
                    // For a phase row, admitted is "its tag names this column".
                    pool_tally.noteOwnColumn(row_kind, clears, admitted);
                    if (!clears && !admitted) continue;   // not a visit of this column
                }
                const bool first =
                    admitted && !pool_row_seen[static_cast<std::size_t>(row)];
                if (first) pool_row_seen[static_cast<std::size_t>(row)] = 1;
                pool_tally.note(row_kind, admitted, first);
                if (!admitted) continue;   // a kind the rule does not admit (0 expected when off)
                const double w = (row < R.w.size()) ? R.w(row) : 1.0;
                double r = std::abs(resid(row)) * std::sqrt(std::max(0.0, w));
                if (raim_redun && row < row_r.size()) {   // standardize v/(σ·√r_i) (B2)
                    constexpr double kRedFloor = 1e-6;
                    const double ri = row_r(row);
                    if (ri <= kRedFloor) continue;   // uncheckable row: exclude from σ̂0 pool + r_max
                    r /= std::sqrt(ri);
                }
                if (vcf_unit != 1.0) r /= vcf_unit;   // calibrated units (network.vcf_apply_phase)
                r_pool.push_back(r);
                // The same standardized row (weighting and B2 √r_i normalization
                // included; redundancy-floored rows excluded by the continue
                // above), partitioned by constellation (RTA-10).
                if (perconst_on && !pa.sat.empty())
                    we_sigma0_pool_c[letterOfSat(pa.sat)].push_back(r);
                if (r > r_max) r_max = r;
            }
            const auto key = std::make_pair(static_cast<int>(i), pa.sat);
            auto it = cell_max.find(key);
            if (it == cell_max.end() || r_max > it->second) cell_max[key] = r_max;
        }
        // --- Pool this station's code and iono-constraint rows (WE-CI) -------
        if (we_ci) {
            double sta_max = 0.0;
            for (Eigen::Index row = 0; row < resid.size(); ++row) {
                bool sh_row = false, code_row = false;
                std::string row_sat;
                ci_classify(R, row, sh_row, code_row, row_sat);
                if (!sh_row && !code_row) continue;   // not a WE-CI row (the phase pool's rows stay its own)
                const double w = (row < R.w.size()) ? R.w(row) : 1.0;
                double r = std::abs(resid(row)) * std::sqrt(std::max(0.0, w));
                if (raim_redun && row < row_r.size()) {    // B2, same as the phase pool
                    constexpr double kRedFloor = 1e-6;
                    const double ri = row_r(row);
                    if (ri <= kRedFloor) continue;
                    r /= std::sqrt(ri);
                }
                if (!std::isfinite(r)) continue;
                (sh_row ? ci_iono_pool : ci_code_pool).push_back(r);
                if (r > sta_max) sta_max = r;
                if (!sh_row && !row_sat.empty()) {
                    double& m = ci_sat_code_max[row_sat];
                    if (r > m) m = r;
                }
            }
            if (sta_max > 0.0) ci_sta_max[static_cast<int>(i)] = sta_max;
        }
    }
    sigma0_out = 1.0;
    if (!r_pool.empty()) {
        std::nth_element(r_pool.begin(), r_pool.begin() + r_pool.size() / 2, r_pool.end());
        sigma0_out = std::max(raim_s0_floor, 1.4826 * r_pool[r_pool.size() / 2]);
    }
    std::vector<std::tuple<int, std::string, double>> tbl;
    tbl.reserve(cell_max.size());
    for (const auto& [k, v] : cell_max) tbl.emplace_back(k.first, k.second, v);
    const MedianPolish mp = medianPolish2Way(tbl);
    sat_eff = mp.col_eff;
    sta_eff = mp.row_eff;
    arc_eff.clear();
    for (std::size_t k = 0; k < tbl.size(); ++k)
        arc_eff[std::make_pair(std::get<0>(tbl[k]), std::get<1>(tbl[k]))] = mp.interaction[k];
    if (we_ci) {   // per-pool robust σ̂0, same estimator as the phase pool (WE-CI)
        auto pool_s0 = [](std::vector<double>& p) -> double {
            if (p.empty()) return 0.0;
            std::nth_element(p.begin(),
                             p.begin() + static_cast<std::ptrdiff_t>(p.size() / 2),
                             p.end());
            return 1.4826 * p[p.size() / 2];
        };
        s0_code_we = pool_s0(ci_code_pool);
        s0_iono_we = pool_s0(ci_iono_pool);
    }
}

/// The earthquake response's route A at one station of a replay: when the station is opened in this re-solve
/// (ws.we_culprits.pos_open; ws.positions_opened, by the test after a stop), its position rows as an opening from this epoch makes them (the build's own functions
/// with the opening's record set, stationPositionOpenEdit).
/// @param run           The run, read (the knobs, the station table).
/// @param ep            The epoch (its clock).
/// @param ws            The workspace (the stations opened in this re-solve).
/// @param i             The station index.
/// @param w_in          The station's row weights as the re-add would take them.
/// @param[out] blk      The block with the opening's variances, when @p blk_edited.
/// @param[out] blk_edited A block row was edited.
/// @param[out] w_out    The weights with the opening's scalar and prior rows edited.
/// @return The rows edited; 0 when the station is not opened in this re-solve.
static int weStationOpenEdit(const NetworkRun& run, const NetworkEpoch& ep, const EpochWorkspace& ws, std::size_t i,
                             const Eigen::VectorXd& w_in, PlBlockRaw& blk, bool& blk_edited, Eigen::VectorXd& w_out) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const auto& stations = run.setup.stations;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    blk_edited = false;
    auto oi = ws.we_culprits.pos_open.find(static_cast<int>(i));
    if (oi == ws.we_culprits.pos_open.end()) {
        oi = ws.positions_opened.find(static_cast<int>(i));
        if (oi == ws.positions_opened.end()) return 0;
    }
    const net::StationPositionCarry* pc =
        net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
    if (pc == nullptr) return 0;
    net::StationPositionCarry pc_open = *pc;
    net::StationPositionOpening rec;
    rec.open_s = now_s;
    rec.sigma_h_m = oi->second[0];
    rec.sigma_u_m = oi->second[1];
    pc_open.opening = rec;
    w_out = w_in;
    return stationPositionOpenEdit(ctx.knobs, pc_open, stations[i].name, asm_res[i], now_s,
                                   stationPositionLastHarvestS(ctx), blk, blk_edited, w_out);
}

/// One station's rows as a replay adds them: the assembled block's own, or edited copies.  The edit is made ahead of
/// the add, so it counts here; the counts are booked when the station is added, and an exception of the edit is thrown
/// there.  A replay that ends at an earlier station then leaves what it left when each station was edited at its add.
struct WeStationRows {
    Eigen::MatrixXd A_s, A_r;       ///< the edited copies (read when @c own_block)
    Eigen::VectorXd y;              ///< the edited right-hand side (read when @c own_block)
    Eigen::VectorXd w;              ///< the edited weights (read when @c own_weights)
    bool own_block{false};          ///< the rows are the copies here, not the assembled block's
    bool own_weights{false};        ///< the weights are the copy here
    NetworkNormalEquations::StationPrior prior;   ///< the datum rows folded before the definiteness test
    std::set<Eigen::Index> refloat_cols;          ///< the ambiguity columns whose priors are withheld
    long long free_replay{0};       ///< carried arcs whose prior the re-solve withholds
    int open_rows_edited{0};        ///< route A: position rows at the opening's variances
    int refloat_rewhiten{0};        ///< the local block whitened again without the refloated columns
    int refloat_fail{0};            ///< ... and it was not positive definite
    int open_rewhiten{0};           ///< the local block whitened again for an opened position
    int open_fail{0};               ///< ... and it was not positive definite
    std::exception_ptr error;       ///< the edit threw

    /// The rows as the normals take them: of @p R, the station's assembled block, where nothing was edited.
    NetworkNormalEquations::StationObservations observations(const StationAssembly& R) const {
        return {own_block ? &A_s : &R.A_s, own_block ? &A_r : &R.A_r, own_weights ? &w : &R.w,
                own_block ? &y : &R.y, &prior};
    }
};

/// One station's rows as the replay adds them, with the epoch's culprits applied: code rows de-weighted (WE-CI) or left
/// out, named pins loosened, opened position rows, refloated columns withheld from the coupling rows.  Counts the carried
/// arcs whose prior it withholds.  Writes @p out alone.
/// @param run      The run, read.
/// @param ep       The epoch, read: assembly (asm_res), clock.
/// @param ws       The workspace, read: the culprit sets, the loosened pins, the opened positions.
/// @param st       T2's state, read: the code rows' columns and the de-weighted satellites.
/// @param i        The station index.
/// @param[out] out The rows and the edit's counts, from a default value.
static void weEditStationRows(const NetworkRun& run, const NetworkEpoch& ep, const EpochWorkspace& ws,
                              const WeEpochState& st, std::size_t i, WeStationRows& out) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    const NetworkRunContext& ctx = run.ctx;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond; // conditional local carry on the coupling rows; requires fullcov_on, enforced at load
    const std::set<std::string>&                drop_sats = ws.we_culprits.sats;      // refloat that sat's ambiguities network-wide
    const std::map<int, std::set<std::string>>& drop_arcs = ws.we_culprits.arcs;      // (station → sats) refloat at that station only
    const bool& we_ci = st.we_ci;
    const std::set<std::string>& dw_code_sats = st.dw_code_sats;
    auto ci_classify = [&](const StationAssembly& R, Eigen::Index row,
                           bool& sh_row, bool& code_row, std::string& row_sat) {
        weClassifyCiRow(st.ci_cb_col, R, row, sh_row, code_row, row_sat);
    };
    // ---- End of the bindings ----
    const StationAssembly& R = asm_res[i];
    // The station's own pre-PD datum rows.  The primary solve hands
    // addStation R.prior_* (network.station_prior_before_pd),
    // and those rows are in neither A_r nor R.carry_cols, so a re-add without
    // them drops every station's receiver-DCB datum row (RXCB-DATUM): a block
    // that needs the row to be positive-definite is then rejected and aborts the
    // whole replay, and the others solve without the datum the primary solve
    // had.  The rows sit on receiver-DCB columns only, never on an ambiguity
    // column, so the refloat edits below cannot touch them, and every branch
    // passes them unchanged.  Empty when the knob is off, so the call is then
    // the plain re-add.
    out.prior = NetworkNormalEquations::StationPrior{R.prior_cols, R.prior_dNrr, R.prior_dur};
    // De-weight the culprit satellites' code rows (σ×10) in a per-station
    // copy (WE-CI); `*wr` binds R.w itself when WE-CI is off and whenever no
    // row matches, so the default numbers are unchanged.
    Eigen::VectorXd w_ci;
    const Eigen::VectorXd* wr = &R.w;
    if (we_ci && !dw_code_sats.empty()) {
        for (Eigen::Index row = 0; row < R.w.size(); ++row) {
            bool sh_row = false, code_row = false;
            std::string row_sat;
            ci_classify(R, row, sh_row, code_row, row_sat);
            if (!code_row || row_sat.empty() || !dw_code_sats.count(row_sat))
                continue;
            if (w_ci.size() == 0) w_ci = R.w;
            w_ci(row) *= kWeCiCodeWeightScale;
        }
        if (w_ci.size() > 0) wr = &w_ci;
    }
    // The code leave-out (the post-fit code test's culprits, the gross line-of-sight screen's declaring
    // epoch): their code rows left out of this re-add (sigma x 1000), phase kept.
    const auto cli = ws.we_culprits.code_los.find(static_cast<int>(i));
    if (cli != ws.we_culprits.code_los.end() && !cli->second.empty()) {
        networkWeCodeLeaveOut(R, cli->second, w_ci);
        if (w_ci.size() > 0) wr = &w_ci;
    }
    // The pins of the tree edges the test after a stop of the network named (network/ar/RingFixStopTest.hpp): loosened, so
    // that the held links place what the edge had attached.
    for (Eigen::Index row = 0; !ws.pins_loosened.empty() && row < R.w.size(); ++row) {
        const RowTag& tag = rowTagAt(R, row);
        if (tag.kind != ContributionKind::AmbiguityPin || !tag.sat.valid()
            || ws.pins_loosened.count({static_cast<int>(i), net::satKey(tag.sat), net::signalKey(tag.signal)}) == 0) continue;
        if (w_ci.size() == 0) w_ci = R.w;
        w_ci(row) = 1.0 / (kRingFixStopPinSigmaM * kRingFixStopPinSigmaM);
        wr = &w_ci;
    }
    // A_r columns of this station's ambiguities to refloat (withhold their prior).
    // A satellite culprit refloats its ambiguities at every station tracking it: a
    // satellite-level contamination pulls the shared clock at all its stations,
    // and its arcs are contaminated to varying degrees.  A strict per-arc gate on
    // the (inflated) σ̂0 would miss the moderately slipped ones and leave a worse
    // mixed state, so the whole satellite is reinitialized consistently.  An arc
    // culprit refloats at one station only (a surgical response to an isolated
    // slip).
    std::set<Eigen::Index>& refloat_cols = out.refloat_cols;   // written
    const auto dai = drop_arcs.find(static_cast<int>(i));
    for (const auto& pa : R.pl_amb)
        if (drop_sats.count(pa.sat) ||
            (dai != drop_arcs.end() && dai->second.count(pa.sat)))
            refloat_cols.insert(pa.col);
    // A refloated column counts when it is a carried arc (a carried ambiguity,
    // net::ArcState::amb, under its (station, satellite, signal) key) whose prior
    // the branches below withhold: a diagonal carry_cols prior, or a coupling row
    // (the per-row columns of the coupling block, which include the local block's
    // rows).  The test for the carried ambiguity keeps a column whose
    // only diagonal prior is an oracle pin out of the count.  Read-only (find and
    // count only).
    if (!refloat_cols.empty()) {
        const bool rows_br = carry_cpl_cond && R.cpl_row_start >= 0;
        for (const auto& pa : R.pl_amb) {
            const Eigen::Index rc = pa.col;
            if (refloat_cols.count(rc) == 0) continue;
            if ((net::getArc(ctx.entities.arcs, std::make_tuple(
                    static_cast<int>(i), pa.sat, pa.signal), &net::ArcState::amb) != nullptr) == 0)
                continue;
            bool carried = std::find(R.carry_cols.begin(), R.carry_cols.end(), rc)
                           != R.carry_cols.end();
            if (!carried && rows_br)
                carried = std::find(R.cpl_row_local_cols.begin(),
                                    R.cpl_row_local_cols.end(), rc)
                          != R.cpl_row_local_cols.end();
            if (carried) ++out.free_replay;
        }
    }
    // The earthquake response's route A: an opened station's position rows at the opening's variances (on copies;
    // the station's block, when edited, is whitened again below with any refloated columns marginalized).
    PlBlockRaw open_blk;
    bool open_blk_edited = false;
    Eigen::VectorXd open_w;
    const bool pos_edit = (!ws.we_culprits.pos_open.empty() || !ws.positions_opened.empty())
                          && (out.open_rows_edited = weStationOpenEdit(run, ep, ws, i, *wr, open_blk, open_blk_edited, open_w)) > 0;
    // Under the conditional carry, a refloated ambiguity's carry is a coupling
    // row inside A_s/A_r (not a carry_cols diagonal prior), so withholding it
    // means zeroing that row before re-adding the block: the coupling-row
    // analogue of the diagonal-path prior withhold below.  The refloated
    // ambiguity keeps its full-weight data rows, so its local block stays PD.
    // The edit is made on a copy, so the primary R (and any later replay) is
    // unchanged.
    const bool rf_edit = carry_cpl_cond && !refloat_cols.empty() && R.cpl_row_start >= 0;
    if (rf_edit || pos_edit) {
        Eigen::MatrixXd& As = out.A_s;   // written
        Eigen::MatrixXd& Ar = out.A_r;   // written
        Eigen::VectorXd& rw = out.w;     // written
        Eigen::VectorXd& ry = out.y;     // written
        As = R.A_s; Ar = R.A_r; ry = R.y;
        rw = pos_edit ? open_w : *wr;
        out.own_block = out.own_weights = true;
        const std::set<Eigen::Index> no_skip;
        const std::set<Eigen::Index>& skip_cols = rf_edit ? refloat_cols : no_skip;
        const PlBlockRaw& blk_in = open_blk_edited ? open_blk : R.pl_blk;
        // Local leveling block (F3, network.phase_leveling_local_block): the
        // whitening mixes the block's rows (each output row is a row of L⁻¹ over
        // all block columns), so a refloated column cannot be withheld by zeroing
        // its own row.  The refloated columns are marginalized (dropped from Σ)
        // and the survivors re-whitened.  Survivors land in their own row slots;
        // the dropped columns' slots stay zero (the scalar loop below zeroes them again,
        // which is consistent because cpl_row_local_cols carries each block row's
        // primary column).  A non-SPD re-whiten drops the whole block for this
        // re-solve, a safe degradation since the refloated arcs float from data
        // anyway.  Both outcomes are counted: this is invariant #7's re-coupling
        // edge for the block.  An empty pl_blk (knob off or no block) leaves the
        // rows untouched (byte-identical).
        if (!blk_in.rows.empty()) {
            bool hit = open_blk_edited;
            if (rf_edit && !hit)
                for (const CplRowRaw& br : blk_in.rows)
                    if (refloat_cols.count(br.local_col)) { hit = true; break; }
            const Eigen::Index b0 = R.cpl_row_start + blk_in.row0;
            const Eigen::Index nb = static_cast<Eigen::Index>(blk_in.rows.size());
            if (hit && b0 >= 0 && b0 + nb <= As.rows()) {
                for (Eigen::Index k = 0; k < nb; ++k) {
                    As.row(b0 + k).setZero(); Ar.row(b0 + k).setZero();
                    rw(b0 + k) = 0.0; ry(b0 + k) = 0.0;
                }
                Eigen::MatrixXd Hr, Hs;
                Eigen::VectorXd z;
                std::vector<Eigen::Index> kept;
                if (whitenLocalBlock(blk_in, skip_cols, R.A_r.cols(),
                                     R.A_s.cols(), Hr, Hs, z, kept)) {
                    for (std::size_t k = 0; k < kept.size(); ++k) {
                        const Eigen::Index slot = b0 + kept[k];
                        const Eigen::Index kk = static_cast<Eigen::Index>(k);
                        As.row(slot) = Hs.row(kk);
                        Ar.row(slot) = Hr.row(kk);
                        rw(slot) = 1.0;
                        ry(slot) = z(kk);
                    }
                    if (rf_edit) ++out.refloat_rewhiten;
                    if (open_blk_edited) ++out.open_rewhiten;
                } else {
                    if (rf_edit) ++out.refloat_fail;
                    if (open_blk_edited) ++out.open_fail;
                }
            }
        }
        if (rf_edit) {
            for (std::size_t rr = 0; rr < R.cpl_row_local_cols.size(); ++rr)
                if (refloat_cols.count(R.cpl_row_local_cols[rr])) {
                    const Eigen::Index row =
                        R.cpl_row_start + static_cast<Eigen::Index>(rr);
                    As.row(row).setZero(); Ar.row(row).setZero();
                    rw(row) = 0.0; ry(row) = 0.0;
                }
            // A ring-fix hold is a diagonal prior in R.carry_cols, not a row of this block: the withheld columns
            // below keep it out with its column.
        }
    } else if (wr == &w_ci) {
        out.w = std::move(w_ci);
        out.own_weights = true;
    }
}

/// Adds one station to the fresh arrowhead of a replay: its edited rows, then its diagonal carried priors without the
/// refloated columns and the left-out hold rows.  Books the edit's counts.
/// @param run          The run: the estimator and ctx counters are written.
/// @param ep           The epoch, read: assembly (asm_res), clock (carry_warm).
/// @param ws           The workspace, read: the hold rows left out.
/// @param est_index_of [in/out] The station's slot is written.
/// @param st           [in/out] T2's state: the replay's failure site and count of withheld arcs.
/// @param i            The station index.
/// @param rows         The station's rows (weEditStationRows).
/// @param form_slot    The slot its normals were formed in ahead (est.formStations), or -1: formed here.
static void weReaddStation(NetworkRun& run, const NetworkEpoch& ep, const EpochWorkspace& ws,
                           std::vector<int>& est_index_of, WeEpochState& st, std::size_t i,
                           const WeStationRows& rows, int form_slot) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    bool carry_warm = ep.clock.carry_warm;
    const auto& stations = run.setup.stations;
    std::string& replay_fail_at = st.replay_fail_at;   // written
    int& replay_fail_idx = st.replay_fail_idx;   // written
    long long& we_free_replay = st.we_free_replay;   // written
    // ---- End of the bindings ----
    replay_fail_at  = stations[i].name;
    replay_fail_idx = static_cast<int>(i);
    const StationAssembly& R = asm_res[i];
    we_free_replay                                    += rows.free_replay;
    ctx.counters.n_pl_blk_refloat_rewhiten            += rows.refloat_rewhiten;
    ctx.counters.n_pl_blk_refloat_fail                += rows.refloat_fail;
    ctx.carry.station_open.counters.a_rows_edited     += rows.open_rows_edited;
    ctx.carry.station_open.counters.a_rewhiten        += rows.open_rewhiten;
    ctx.carry.station_open.counters.a_rewhiten_fail   += rows.open_fail;
    if (rows.error) std::rethrow_exception(rows.error);
    const NetworkNormalEquations::StationObservations in = rows.observations(R);
    est_index_of[i] = static_cast<int>(form_slot >= 0 ? est.commitStation(static_cast<std::size_t>(form_slot))
                                                      : est.addStation(*in.A_s, *in.A_r, *in.w, *in.y, *in.prior));
    // The diagonal carried priors are injected again too, so the within-epoch re-solve matches
    // the primary solve (B9).  The pivot station has them as well: its wet delay (network.carry_zwd) and
    // receiver code biases, and under the prioritized or chain datum its unpinned ambiguities (carry prior,
    // ring-fix hold, oracle pin).  refloat_cols names only ambiguity columns, so no other prior is withheld by it.
    // The gate is the primary solve's install gate (networkCarriedPriorsInstalled), so
    // the re-solve folds the priors the primary one did.  In the within-epoch tier's own replays
    // carry_warm is true and the gate reduces to `!R.carry_cols.empty()`; networkReplayEpoch
    // (stage 11a) replays without asking for a warm carry, and there the other
    // disjuncts can decide.
    // Sharing the gate keeps the replay in step with
    // the solve it replays, rx-CB carry, RXCB-DATUM and oracle-pin rows included.
    // The hold rows left out of this epoch (the test of the held integers after a stop of the network,
    // network/ar/RingFixStopTest.hpp) leave with the refloated columns' priors: the entry of such a column goes whole, with
    // whatever the coalescing merged into it (the link's own carried float, just re-opened).
    std::set<Eigen::Index> withheld_cols = rows.refloat_cols;
    if (!ws.hold_rows_out.empty())
        for (const auto& [arc, column] : chainAmbColumns(R))
            if (ws.hold_rows_out.count({static_cast<int>(i), arc.first, arc.second}) != 0) withheld_cols.insert(column.first);
    if (networkCarriedPriorsInstalled(carry_warm, ctx.knobs.rx_cb_on, ctx.knobs.rx_cb_datum, R)) {
        if (withheld_cols.empty()) {
            est.addStationPrior(static_cast<std::size_t>(est_index_of[i]),
                                R.carry_cols, R.carry_dNrr, R.carry_dur);
        } else {
            // Inject the carry prior for every carried ambiguity except the
            // refloated ones (those are left free and re-estimated from data).
            std::vector<Eigen::Index> cc;
            Eigen::VectorXd cdn(R.carry_cols.size()), cdu(R.carry_cols.size());
            cc.reserve(R.carry_cols.size());
            Eigen::Index m = 0;
            for (std::size_t k = 0; k < R.carry_cols.size(); ++k)
                if (!withheld_cols.count(R.carry_cols[k])) {
                    cc.push_back(R.carry_cols[k]);
                    cdn(m) = R.carry_dNrr(static_cast<Eigen::Index>(k));
                    cdu(m) = R.carry_dur(static_cast<Eigen::Index>(k));
                    ++m;
                }
            if (!cc.empty()) {
                cdn.conservativeResize(m);
                cdu.conservativeResize(m);
                est.addStationPrior(static_cast<std::size_t>(est_index_of[i]),
                                    cc, cdn, cdu);
            }
        }
    }
}

/// Adds the replay's stations to the fresh arrowhead in station order.  With the build's stations formed ahead
/// (networkStationsFormedAhead) every station is edited first, all are formed in parallel by the build's own forming,
/// and the commits follow; otherwise each station is edited, formed and added in turn.  The sums are the same.
/// @param run          The run: the estimator and ctx counters are written.
/// @param ep           The epoch (read).
/// @param ws           The workspace, read (the culprit sets).
/// @param est_index_of [in/out] Rebuilt: -1 for a station left out.
/// @param st           [in/out] T2's state: the replay's failure site and count of withheld arcs.
static void weReaddStations(NetworkRun& run, const NetworkEpoch& ep, const EpochWorkspace& ws,
                            std::vector<int>& est_index_of, WeEpochState& st) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::size_t n_sta = run.setup.stations.size();
    const int n_threads = run.setup.n_threads;
    const std::set<int>& drop_stations = ws.we_culprits.stations;  // excluded entirely (bad-data case)
    const std::vector<char>& orig_added = st.orig_added;
    const std::set<int>& undo_dropped = st.undo_dropped;
    // ---- End of the bindings ----
    const auto taken = [&](std::size_t i) {
        return orig_added[i] && !drop_stations.count(static_cast<int>(i)) && !undo_dropped.count(static_cast<int>(i));
    };
    const auto edit = [&](std::size_t i, WeStationRows& out) {
        try {
            weEditStationRows(run, ep, ws, st, i, out);
        } catch (...) {
            out.error = std::current_exception();   // thrown where the station is added
        }
    };
    if (!networkStationsFormedAhead(run)) {
        for (std::size_t i = 0; i < n_sta; ++i) {
            if (!taken(i)) { est_index_of[i] = -1; continue; }
            WeStationRows rows;
            edit(i, rows);
            weReaddStation(run, ep, ws, est_index_of, st, i, rows, -1);
        }
        return;
    }
    std::vector<WeStationRows> rows(n_sta);   // the forming and the owed shared blocks read them: kept to the end
    std::vector<int> form_slot(n_sta, -1);
    std::vector<NetworkNormalEquations::StationObservations> form_in;
    for (std::size_t i = 0; i < n_sta; ++i) {
        if (!taken(i)) continue;
        edit(i, rows[i]);
        if (rows[i].error) continue;
        form_slot[i] = static_cast<int>(form_in.size());
        form_in.push_back(rows[i].observations(asm_res[i]));
    }
    est.formStations(form_in, n_threads);
    try {
        for (std::size_t i = 0; i < n_sta; ++i) {
            if (!taken(i)) { est_index_of[i] = -1; continue; }
            weReaddStation(run, ep, ws, est_index_of, st, i, rows[i], form_slot[i]);
        }
    } catch (...) {
        est.addDueBorders();   // what the stations before the refused one owe, while their rows stand
        throw;
    }
    est.addDueBorders();
}

/// Re-folds the captured shared system on a replay's fresh arrowhead, in the replay's order
/// (the gauge rows, the code-bias birth rows, the clock constraint rows, the
/// SBC rows, the captured priors, the dense D2 fold or the clone replay, the shared history).
/// @param run   The run: the estimator is folded.
/// @param ep    The epoch (unused but by the seam form's bindings).
/// @param datum The clock datum (read: plan).
/// @param ws    [in/out] The capture (read; the clone replay reads its own slots).
static void weRefoldShared(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                           EpochWorkspace& ws) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    NetworkEstimator& est = run.engines.est;
    auto& cap_H = ws.cap_H;
    auto& cap_z = ws.cap_z;
    auto& cap_constraint_weight = ws.cap_constraint_weight;
    auto& cap_has_constraint = ws.cap_has_constraint;
    auto& cap_priors = ws.cap_priors;
    auto& cap_dense_keys = ws.cap_dense_keys;
    auto& cap_dense_cov = ws.cap_dense_cov;
    auto& cap_sbc_H = ws.cap_sbc_H;
    auto& cap_sbc_z = ws.cap_sbc_z;
    const NetworkSbasis::Plan& plan = datum.plan;
    // ---- End of the bindings ----
    // Each re-fold names its kind as the primary fold did, so the
    // RHS attribution of a replayed epoch names the same classes (the replay's folds
    // are counted apart from the primary build's in the contributions table).  The
    // captured priors are of several kinds and re-fold in one call, which names one
    // kind per prior (the kind its primary site named, ws.cap_prior_kinds).
    if (cap_has_constraint) {
        est.contributionRowKinds(&ws.cap_row_kinds);
        est.addSharedConstraintRows(cap_H, cap_z, cap_constraint_weight);
    }
    // The first-sighting family prior rows, re-folded through the helper
    // the primary fold uses, at their own weight under CbFamilyBirth (captured apart
    // from the gauge rows; see the primary fold site).  0 rows unless the prior folded
    // this epoch: a no-op.
    NetworkSbasis::foldFamilyBirthRows(est, ws.cap_birth_H, ws.cap_birth_z,
                                       ws.cap_birth_weight);
    // Re-apply the constraint-realized clock gauge rows (sum-to-zero or
    // broadcast-anchored) on the fresh arrowhead.  plan is in scope, and its rows
    // are frozen with the layout for the epoch, so they match the primary solve.
    // In pin mode there are 0 rows and this is a no-op (byte-identical).
    if (plan.clock_constraint_H.rows() > 0) {
        est.contributionKind(ContributionKind::ClockConstraintRows);
        est.addSharedConstraintRows(plan.clock_constraint_H, plan.clock_constraint_z,
                                    plan.clock_constraint_weight);
    }
    // SBC completion rows, re-applied unchanged (EpochWorkspace writer-site
    // contract) so the replayed solve carries the same completed datum; the
    // weight is the compile-time constant, so no weight travels in the capture.
    if (cap_sbc_H.rows() > 0) {
        est.contributionKind(ContributionKind::SbasisCompletion);
        est.addSharedConstraintRows(cap_sbc_H, cap_sbc_z,
                                    NetworkSbasis::kSbasisCompleteWeight);
    }
    // The replay must fold the same prior the primary solve folded.  With the
    // gauge-free downdate armed, the plain accumulator would leave information
    // along the datum gauge that the primary solve removed, and the within-epoch
    // RAIM trip decision would be taken against a different system from the one
    // under test.  The within-epoch tier is in the standard armed set, so this
    // applies whenever the downdate is armed with the carry.
    if (!cap_priors.empty()) {
        est.contributionPriorKinds(&ws.cap_prior_kinds);
        if (ctx.knobs.carry_gauge_free)
            est.addSharedPriorClockGaugeFree(cap_priors);
        else
            est.addSharedPrior(cap_priors);
    }
    // Replay the dense D2 fold on the fresh arrowhead (C1).  The layout is frozen
    // for the epoch, so the key→column mapping and the LDLT are bit-reproducible
    // and the re-solve sees the identical shared system.  The capture is
    // non-empty only when the primary dense fold succeeded (its fallback went
    // through cap_priors above), so this cannot throw where the primary did not.
    // The joint fold over the stand-ins and the walk factors (and the idle
    // clones' isolated priors) when captured; cap_dense_* then hold its marginal for
    // their readers.  Off, the clone replay folds nothing and returns false.
    if (!networkClockCloneReplayFold(ctx, ws, est) && !cap_dense_keys.empty()) {
        est.contributionKind(ContributionKind::BorderCarryDense);
        est.addSharedPriorDense(cap_dense_keys, cap_dense_cov, nullptr,
                                ctx.knobs.carry_gauge_free);   // same fold as the primary solve
    }
    // The shared-history columns' N(0, 1) priors, as the primary fold
    // folded them after the clones'.  No-op off.
    networkSharedHistoryReplayFold(ctx, ws, est);
}

/// Replays the epoch over a fresh arrowhead with the current culprits refloated or excluded
/// and re-solves (the former resolve_dropping lambda).  Rebuilds
/// est_index_of and, through networkBuildCarryDdPriors, the DD carry build.
/// @param run          The run: the estimator is rebuilt.
/// @param ep           The epoch (read).
/// @param datum        The clock datum (read: plan).
/// @param ws           [in/out] The capture and the culprit sets.
/// @param est_index_of [in/out] Rebuilt.
/// @param dd_build     [in/out] Rewritten by the DD rebuild.
/// @param st           [in/out] T2's state.
/// @return The replayed solution.
static Eigen::VectorXd weReplay(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                                EpochWorkspace& ws, std::vector<int>& est_index_of, EpochDdBuild& dd_build,
                                WeEpochState& st) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    NetworkEstimator& est = run.engines.est;
    const NetworkSbasis::Plan& plan = datum.plan;
    std::string& replay_fail_at = st.replay_fail_at;   // written
    int& replay_fail_idx = st.replay_fail_idx;   // written
    long long& we_free_replay = st.we_free_replay;   // written
    // ---- End of the bindings ----
    st.resid.drop();   // first: from here on the solve they belong to is gone, whether or not this replay lands
    replay_fail_at.clear();
    replay_fail_idx = -1;
    we_free_replay = 0;
    // The replay's re-folds are counted apart from the primary build's
    // contributions (switched off at the end, and by the callers' catch blocks).
    est.contributionReplay(true);
    est.beginEpoch();
    weReaddStations(run, ep, ws, est_index_of, st);
    replay_fail_at.clear();   // every station is in: a throw below is the shared system's
    replay_fail_idx = -1;
    weRefoldShared(run, ep, datum, ws);
    // Rebuild the DD-prior blocks on the fresh arrowhead (beginEpoch cleared
    // them, and est_index_of was rebuilt above).  The predict is not re-run;
    // only the fold is rebuilt.  No-op when off.  The rebuild
    // reads this re-solve's culprit sets from ws.we_culprits; the count
    // here is the writer's end of that hand-off, read against the rebuild's own count
    // at the run end.  It is gated on the knob the rebuild itself returns on, so the
    // two ends count on the same postures.
    if (ctx.knobs.carry_invariant && ws.we_culprits.namesAmbiguities())
        ++ctx.counters.we_culprit_withhold.resolves;
    networkBuildCarryDdPriors(run, ep, dd_build);
    Eigen::VectorXd x_replay = est.solve(plan.shared_datum);
    est.contributionReplay(false);
    return x_replay;
}

bool networkReplayEpoch(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                        std::vector<int>& est_index_of, EpochDdBuild& dd_build, Eigen::VectorXd& x_s, std::string& why) {
    // ---- From the run ----
    NetworkEstimator& est = run.engines.est;   // written: rebuilt
    const bool within_epoch_armed = run.ctx.knobs.within_epoch_armed;
    // ---- End of the bindings ----
    if (!within_epoch_armed) { why = "nothing captured (network.raim_within_epoch is off)"; return false; }
    WeEpochState st;
    st.orig_added.resize(est_index_of.size());
    for (std::size_t i = 0; i < est_index_of.size(); ++i) st.orig_added[i] = est_index_of[i] >= 0 ? 1 : 0;
    try {
        x_s = weReplay(run, ep, datum, ws, est_index_of, dd_build, st);
        return true;
    } catch (const std::exception& ex) {
        est.contributionReplay(false);
        why = (st.replay_fail_at.empty() ? std::string("the shared system") : st.replay_fail_at) + ": " + ex.what();
        return false;
    }
}

/// The culprit the adaptation loop drops next (pure) (Doxygen at the declaration).
WeChoice weChooseCulprit(const std::map<std::pair<int, std::string>, double>& arc_eff,
                         const std::map<std::string, double>& sat_eff, const std::map<int, double>& sta_eff,
                         const WithinEpochCulprits& culprits, double sigma0, bool surgical, double sta_bias,
                         double raim_k, int raim_min_sta) {
    // ---- From the culprits already dropped this epoch (the bindings, down to the marker that ends
    //      them; the function is pure and reads neither the run nor the epoch) ----
    const std::set<std::string>& drop_sats = culprits.sats;
    const std::set<int>& drop_stations = culprits.stations;
    const std::map<int, std::set<std::string>>& drop_arcs = culprits.arcs;
    using Kind = WeChoice::Kind;
    // ---- End of the bindings ----
    // Best new culprit per granularity (all gated on effect/σ̂0 > raim_k).  An
    // isolated arc is the finest and least destructive removal; a whole station is
    // the coarsest (it discards good arcs too) and is de-rated by sta_bias, so it
    // is chosen only when it dominates the best satellite or arc by that margin.
    // On an equal score the preference is arc, then satellite, then station
    // (surgical-first tie-break).
    std::string best_arc_sat; int best_arc_sta = -1; double best_arc_eff = 0.0;
    if (surgical)
        for (const auto& [key, eff] : arc_eff) {
            const int s = key.first; const std::string& sat = key.second;
            if (drop_stations.count(s) || drop_sats.count(sat)) continue;
            const auto it = drop_arcs.find(s);
            if (it != drop_arcs.end() && it->second.count(sat)) continue;
            if (eff > best_arc_eff) { best_arc_eff = eff; best_arc_sta = s; best_arc_sat = sat; }
        }
    std::string best_sat; double best_sat_eff = 0.0;
    for (const auto& [sat, eff] : sat_eff)
        if (!drop_sats.count(sat) && eff > best_sat_eff) { best_sat_eff = eff; best_sat = sat; }
    int best_sta = -1; double best_sta_eff = 0.0;
    for (const auto& [sta, eff] : sta_eff)
        if (!drop_stations.count(sta) && eff > best_sta_eff) { best_sta_eff = eff; best_sta = sta; }

    // Consensus escalation: a satellite with ≥ raim_min_sta arcs currently over the
    // gate is a network-wide problem (its shared clock or phase bias is corrupted),
    // not a stack of isolated arcs, so reinitialize the whole satellite in one
    // iteration (one re-solve) rather than arc by arc.  When the best arc belongs
    // to such a satellite, redirect to the satellite branch.  Reuses the RAIM
    // cross-station consensus count (§ post-fit RAIM).
    if (surgical && best_arc_sta >= 0 && !drop_sats.count(best_arc_sat)) {
        int n_bad = 0;
        for (const auto& [key, eff] : arc_eff) {
            if (key.second != best_arc_sat || drop_stations.count(key.first)) continue;
            const auto it = drop_arcs.find(key.first);
            if (it != drop_arcs.end() && it->second.count(key.second)) continue;
            if (eff / sigma0 > raim_k) ++n_bad;
        }
        if (n_bad >= raim_min_sta) {
            if (best_arc_eff > best_sat_eff) { best_sat = best_arc_sat; best_sat_eff = best_arc_eff; }
            best_arc_sta = -1;   // drop the whole satellite instead of this one arc
        }
    }

    Kind kind = Kind::None;
    double best_score = -1.0;   // strict '>' below → earlier (more surgical) wins ties
    if (best_arc_sta >= 0 && best_arc_eff / sigma0 > raim_k && best_arc_eff > best_score) {
        best_score = best_arc_eff; kind = Kind::Arc;
    }
    if (!best_sat.empty() && best_sat_eff / sigma0 > raim_k && best_sat_eff > best_score) {
        best_score = best_sat_eff; kind = Kind::Sat;
    }
    if (best_sta >= 0 && best_sta_eff / sigma0 > raim_k &&
        (best_sta_eff / sta_bias) > best_score) {
        best_score = best_sta_eff / sta_bias; kind = Kind::Sta;
    }
    return WeChoice{kind, best_arc_sta, best_arc_sat, best_sat, best_sta};
}

/// Undoes a re-solve that threw (the former catch body):
/// the culprit sets, the detail and the WE-CI counters return to the landed state, which
/// is replayed; a station the replay cannot re-add is dropped for the epoch, up to kMaxAdapt.
/// @param run                The run: the estimator, ctx counters, the log and the events.
/// @param ep                 The epoch (read).
/// @param datum              The clock datum (read: plan).
/// @param ws                 [in/out] The culprit sets, restored.
/// @param est_index_of       [in/out] Rebuilt by the undo's replay.
/// @param dd_build           [in/out] Rewritten by the undo's replay.
/// @param st                 [in/out] T2's state.
/// @param we                 The outcome (read: n_adapt).
/// @param x_s                [out] The landed solution, replayed.
/// @param ex                 The re-solve's exception.
/// @param iter               The adaptation iteration.
/// @param landed_sats        The landed satellite culprits.
/// @param landed_stations    The landed station culprits.
/// @param landed_arcs        The landed arc culprits.
/// @param landed_dw          The landed code de-weights.
/// @param landed_detail      The landed detail text.
/// @param landed_ci_sta_excl The landed WE-CI station-exclusion count.
/// @param landed_ci_sat_dw   The landed WE-CI satellite de-weight count.
/// @param sigma0             The current sigma0.
/// @param trig               The trigger.
/// @param adapt_detail       [in/out] Restored to the landed detail.
/// @param we_restore_failed  [out] The undo could not complete.
/// @param we_restore_what    [out] Why.
static void weUndo(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                   std::vector<int>& est_index_of, EpochDdBuild& dd_build,
                   WeEpochState& st, const WithinEpochOutcome& we, Eigen::VectorXd& x_s,
                   const std::exception& ex, int iter, const std::set<std::string>& landed_sats,
                   const std::set<int>& landed_stations,
                   const std::map<int, std::set<std::string>>& landed_arcs,
                   const std::set<std::string>& landed_dw, const std::string& landed_detail,
                   std::size_t landed_ci_sta_excl, std::size_t landed_ci_sat_dw, double sigma0, double trig,
                   std::string& adapt_detail, bool& we_restore_failed, std::string& we_restore_what) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    auto& stations = setup.stations;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };
    std::set<std::string>&                drop_sats     = ws.we_culprits.sats;      // refloat that sat's ambiguities network-wide
    std::set<int>&                        drop_stations = ws.we_culprits.stations;  // excluded entirely (bad-data case)
    std::map<int, std::set<std::string>>& drop_arcs     = ws.we_culprits.arcs;      // (station → sats) refloat at that station only
    std::set<std::string>& dw_code_sats = st.dw_code_sats;   // written
    const std::string& replay_fail_at = st.replay_fail_at;
    const int& replay_fail_idx = st.replay_fail_idx;
    std::set<int>& undo_dropped = st.undo_dropped;   // written
    const int& n_adapt = we.n_adapt;
    auto resolve_dropping = [&]() -> Eigen::VectorXd {
        return weReplay(run, ep, datum, ws, est_index_of, dd_build, st);
    };
    // ---- End of the bindings ----
    est.contributionReplay(false);   // the replay ended in a throw
    // A re-solve can fail where the primary solve did not: the replay re-adds
    // edited blocks, and a replay that rebuilds a block differently from the
    // primary rejects a station the primary admitted.  The throw
    // leaves est partly rebuilt, so the attempt is undone:
    // the culprit sets, the detail and the WE-CI choice counters return to the
    // last landed state, and that state is replayed.  For iter > 0 the replay
    // repeats one that already succeeded this epoch on the same inputs; for
    // iter == 0 it is the culprit-free replay, which reproduces the primary
    // solve.  The adaptation stops here, and the A4 ceiling below judges the
    // landed state.
    std::string tried =
        adapt_detail.substr(std::min(landed_detail.size(), adapt_detail.size()));
    if (!tried.empty() && tried.front() == ',') tried.erase(0, 1);
    const std::string at = replay_fail_at.empty() ? std::string("the shared system")
                                                  : "station " + replay_fail_at;
    drop_sats     = landed_sats;
    drop_stations = landed_stations;
    drop_arcs     = landed_arcs;
    dw_code_sats  = landed_dw;
    adapt_detail  = landed_detail;
    ctx.counters.we_ci_sta_excl = landed_ci_sta_excl;
    ctx.counters.we_ci_sat_dw   = landed_ci_sat_dw;
    if (ctx.counters.we_resolve_failed++ == 0) {   // the first failure's identity
        ctx.counters.we_resolve_fail_tow = se.time.tow;
        ctx.counters.we_resolve_fail_at  =
            replay_fail_at.empty() ? std::string("shared system") : replay_fail_at;
    }
    log->warn("Network[RAIM within-epoch]: TOW {:.1f} re-solve {} [{}] failed at {} "
              "({}); undone to the last landed state ({} re-solve(s) landed).",
              se.time.tow, iter + 1, tried, at, ex.what(), n_adapt);
    emitEvent("T2_within_epoch", "we_resolve_failed", "", replay_fail_at, sigma0, trig,
              "undo", fmt::format("attempt={};tried={};{}", iter + 1, tried, ex.what()));
    // The undo re-adds the landed state under the primary assembly's own
    // admission rule: a station the replay cannot re-add is dropped for the epoch
    // and the undo is repeated without it.  The legacy pivot carries the datum,
    // so its rejection is not survivable (as in the primary), and at most
    // kMaxAdapt stations are dropped.  A drop is scoped to this epoch: the next
    // primary solve rebuilds est with the station in it.  A throw in the shared
    // system or the solve, a rejected legacy pivot or the budget spent leaves est
    // partly rebuilt, which no consumer may read, and the epoch is skipped once
    // this block has cleared the epoch's culprit sets.  The undo fails only
    // through a replay that cannot rebuild a system the estimator held earlier in
    // the epoch, which is a defect of the replay.
    for (;;) {
        try {
            x_s = resolve_dropping();
            break;
        } catch (const std::exception& ex2) {
            est.contributionReplay(false);   // the replay ended in a throw
            const int bad = replay_fail_idx;
            if (bad >= 0 && (phase_datum_prioritized || !stations[bad].is_pivot)
                && static_cast<int>(undo_dropped.size()) < kMaxAdapt) {
                undo_dropped.insert(bad);
                ++ctx.counters.we_undo_sta_dropped;
                log->warn("Network[RAIM within-epoch]: TOW {:.1f} the undo could not "
                          "re-add station {} ({}); dropping it for this epoch.",
                          se.time.tow, stations[bad].name, ex2.what());
                emitEvent("T2_within_epoch", "we_undo_station_dropped", "",
                          stations[bad].name, sigma0, trig, "drop", ex2.what());
                continue;
            }
            we_restore_failed = true;
            we_restore_what = fmt::format(
                "{} at {}", ex2.what(),
                replay_fail_at.empty() ? std::string("the shared system")
                                       : "station " + replay_fail_at);
            ++ctx.counters.we_restore_failed;
            emitEvent("T2_within_epoch", "we_restore_failed", "", replay_fail_at,
                      sigma0, trig, "skip_epoch", we_restore_what);
            break;
        }
    }
}

/// Settles the within-epoch tier: the count of arcs the landed replay withheld,
/// the clock-move meter, the run-end counters, the log line and the events, the clock
/// couple and the retro feed, the epoch-status observability, the landed culprits and the
/// final sigma0.
/// @param run               The run: ctx carry and counters, the log and the events.
/// @param ep                The epoch, read: se.
/// @param ws                The culprit sets (read).
/// @param st                T2's state (read).
/// @param we                [out] prm_free_landed, landed, sigma0_adapt.
/// @param handoff           [in/out] The refloat and retro-feed sets.
/// @param x_s               The landed solution (read).
/// @param we_clk_first      The primary solve's satellite clocks (read).
/// @param sigma0            The final sigma0.
/// @param sigma0_first      The first assessment's sigma0.
/// @param trig              The trigger.
/// @param adapt_detail      The culprit detail text.
/// @param we_restore_failed The undo could not complete.
static void weSettle(NetworkRun& run, const NetworkEpoch& ep, EpochWorkspace& ws, const WeEpochState& st,
                     WithinEpochOutcome& we, NetworkPostFitHandoff& handoff, const Eigen::VectorXd& x_s,
                     const std::map<std::string, double>& we_clk_first, double sigma0, double sigma0_first,
                     double trig, const std::string& adapt_detail, bool we_restore_failed, EpochEvents::Solve& solve_ev) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    auto& stations = setup.stations;
    auto& events_trace         = traces.events_trace;
    const bool   clk_mon_couple = ctx.knobs.clk_mon_couple;  // also refloat RAIM-flagged sats' clocks (opt-in)
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };
    std::set<std::string>&                drop_sats     = ws.we_culprits.sats;      // refloat that sat's ambiguities network-wide
    std::set<int>&                        drop_stations = ws.we_culprits.stations;  // excluded entirely (bad-data case)
    std::map<int, std::set<std::string>>& drop_arcs     = ws.we_culprits.arcs;      // (station → sats) refloat at that station only
    std::set<std::string>& clock_refloat_sats = handoff.clock_refloat_sats;   // written
    std::set<std::string>& retro_flag_sats = handoff.retro_flag_sats;   // written
    const bool retro_feed = ctx.knobs.retro_feed;
    const long long& we_free_replay = st.we_free_replay;
    const std::set<std::string>& dw_code_sats = st.dw_code_sats;
    long long& prm_we_free_landed = we.prm_free_landed;   // written
    const int& n_adapt = we.n_adapt;
    double& sigma0_adapt = we.sigma0_adapt;   // written
    // ---- End of the bindings ----
    // The landed replay's withheld carried priors.  The last replay
    // built the solve this epoch keeps (a replay that threw was replaced by the undo's own
    // replay); an undo that could not complete skips the epoch, so its partial count is
    // not a response.  0 when no replay ran.  Folded past the A4 ceiling below.
    if (!we_restore_failed) prm_we_free_landed = we_free_replay;
    // The settled clock displacement of this epoch's re-solves, (final − primary) per
    // satellite: the §5.07.2 impulse-channel meter (R0).  Identically 0 when no
    // re-solve ran (x_s is unchanged), so only adapted epochs pay for the comparison
    // loop.
    double      we_clk_move_max = 0.0;   // signed; compared by |·|
    std::string we_clk_move_sat;
    if (n_adapt > 0) {
        for (const auto& [s, v0] : we_clk_first) {
            double v1 = 0.0;
            try {
                const Eigen::Index c = est.clockColumn(s);
                if (!(c >= 0 && c < x_s.size())) continue;
                v1 = x_s(c);
            } catch (...) { continue; }
            const double dv = v1 - v0;
            if (std::abs(dv) > std::abs(we_clk_move_max)) {
                we_clk_move_max = dv;
                we_clk_move_sat = s;
            }
            // One trace row per satellite the tier moved measurably (> 1 mm): the
            // per-identity channel.  The epoch maximum goes to the status row.
            if (events_trace.is_open() && std::abs(dv) > 1e-3)
                emitEvent("T2_within_epoch", "we_clock_move", s, "", dv,
                          std::nullopt, "measure",
                          fmt::format("{:.4f}->{:.4f}", v0, v1));
        }
        // Run-end counters for the three response classes, and the run-maximum clock
        // move with its identity (R0).
        auto& sc = ctx.counters;
        sc.we_refloat_sat_total += static_cast<long long>(drop_sats.size());
        {
            std::size_t na = 0;
            for (const auto& kv : drop_arcs) na += kv.second.size();
            sc.we_refloat_arc_total += static_cast<long long>(na);
        }
        sc.we_exclude_sta_total += static_cast<long long>(drop_stations.size());
        if (std::abs(we_clk_move_max) > std::abs(sc.we_clk_move_max_m)) {
            sc.we_clk_move_max_m   = we_clk_move_max;
            sc.we_clk_move_max_tow = se.time.tow;
            sc.we_clk_move_max_sat = we_clk_move_sat;
        }
    }
    if (n_adapt > 0) {
        log->info("Network[RAIM within-epoch]: TOW {:.1f} re-conditioned in {} re-solve(s) — "
                  "refloated {} sat / {} arc, {} sta excluded [{}]; σ̂0 {:.2f} → {:.2f} (trigger {:.2f}).",
                  se.time.tow, n_adapt, drop_sats.size(),
                  [&] { size_t n = 0; for (const auto& kv : drop_arcs) n += kv.second.size(); return n; }(),
                  drop_stations.size(), adapt_detail, sigma0_first, sigma0, trig);
        // One event per settled culprit (whole-satellite drop, per-(sta, sat) arc drop,
        // excluded station, WE-CI code de-weight): statistic = final σ̂0,
        // threshold = trigger, detail = first->final (T2).
        if (events_trace.is_open()) {
            const std::string span = fmt::format("{:.2f}->{:.2f}", sigma0_first, sigma0);
            for (const auto& s : drop_sats)
                emitEvent("T2_within_epoch", "we_refloat_sat", s, "", sigma0, trig,
                          "refloat", span);
            for (const auto& kv : drop_arcs)
                for (const auto& s : kv.second)
                    emitEvent("T2_within_epoch", "we_refloat_arc", s,
                              stations[kv.first].name, sigma0, trig, "refloat", span);
            for (int sta : drop_stations)
                emitEvent("T2_within_epoch", "we_exclude_station", "",
                          stations[sta].name, sigma0, trig, "exclude", span);
            for (const auto& s : dw_code_sats)   // WE-CI response class
                emitEvent("T2_within_epoch", "we_deweight_sat_code", s, "",
                          sigma0, trig, "deweight", span);
        }
    }

    // A within-epoch satellite refloat reinitialized that satellite's ambiguity at
    // every station; its coupled shared clock is just as suspect, so refloat the
    // carried clock as well (the epoch stash loosens or skips it, network/state/BorderStash.cpp).  Opt-in
    // (clock_monitor_couple_raim).
    if (clk_mon_couple)
        for (const auto& s : drop_sats) clock_refloat_sats.insert(s);
    // A within-epoch whole-satellite drop means that satellite's emitted correction
    // is contaminated: feed the retro-bump regardless of the (numeric) couple opt-in
    // (P0-2).
    if (retro_feed)
        for (const auto& s : drop_sats) retro_flag_sats.insert(s);

    // Keep the tier's per-epoch observability for the epoch-status row (R0).  The
    // refloat count is the tier's own settled whole-satellite set (es.n_refloat_sats reads
    // clock_refloat_sats, which takes the tier's satellites only under clock_monitor_couple_raim, beside the
    // clock model's and the clock monitor's own flags; §5.07.4 defect 5).  The clock move is 0.0 on an
    // assessed but quiet epoch, which is a real measurement, not an absence.
    solve_ev.ep_we_refloat_sats = static_cast<int>(drop_sats.size());
    solve_ev.ep_we_clk_move_max = std::abs(we_clk_move_max);
    solve_ev.ep_we_clk_move_sat = we_clk_move_sat;

    // The landed replay's culprits, for the fixed-cycle ledger.  The sets hold the
    // landed state here (an undone replay restored them above); they are copied before the
    // clear below.
    we.landed = ws.we_culprits;

    sigma0_adapt = sigma0;   // publish the final within-epoch σ̂0 for the withhold gate (A4)
}

/// T2: assess, drop the dominant culprit, replay and re-solve, undo a failed re-solve, settle (Doxygen at the declaration).
EpochAction networkWithinEpochAdapt(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                                    Eigen::VectorXd& x_s, EpochWorkspace& ws,
                                    std::vector<int>& est_index_of, EpochDdBuild& dd_build,
                                    NetworkPostFitHandoff& handoff, WithinEpochOutcome& we, EpochEvents& events) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    const std::vector<std::string>& registered_clock_sats = ep.columns.registered_clock_sats;
    bool carry_warm = ep.clock.carry_warm;
    const bool   within_epoch_armed = ctx.knobs.within_epoch_armed;   // network.raim_within_epoch
    auto& stations = setup.stations;
    const bool   pl_on         = ctx.knobs.pl_on;
    const double raim_k        = ctx.knobs.raim_k;      // standardized post-fit residual flag threshold
    const int    raim_min_sta  = ctx.knobs.raim_min_sta; // cross-station consensus count
    const bool trace_flag_rates = ctx.knobs.trace_flag_rates;
    using Kind = WeChoice::Kind;
    EpochEvents::Solve& solve_ev = events.solve;   // written
    // ---- End of the bindings ----
    // --- Within-epoch adaptation: drop the dominant culprits and re-solve ----------
    // When σ̂0 (the robust a-posteriori variance factor) shows that the joint solve is
    // contaminated, answer the single most prominent culprit: an isolated arc or a whole satellite has its
    // ambiguities refloated (at that station, or network-wide; its rows keep their full weight), a whole station
    // is excluded.  Re-solve this epoch over a fresh beginEpoch() replay of the captured shared system, and repeat
    // until σ̂0 falls below the trigger, nothing clears the gate or a cap is reached.  The classes after this
    // loop (post-fit code, gross line of sight, route A, post-fit slip) re-solve on tests of their own.  A re-solve
    // that fails is undone to the last landed state.  Attribution uses the same robust
    // median polish as the RAIM refloat.
    int& n_adapt = we.n_adapt;   // written
    bool we_adapt_attempted = false;   // a within-epoch re-solve was launched (est layout was rebuilt)
    double& sigma0_adapt = we.sigma0_adapt;   // written; final within-epoch σ̂0; 0 = adaptation did not run this epoch (A4)
    // A failed re-solve whose undo could not complete: est then holds a partial rebuild that
    // no consumer may read, so the epoch is skipped once the within-epoch block has closed.
    // Declared ahead of the block because the skip happens
    // after the block clears the epoch's culprit sets.
    bool we_restore_failed = false;
    std::string we_restore_what;       // why the undo could not complete, for the skip report
    // The landed replay's withheld carried priors, folded into the response
    // count once the epoch is past the A4 ceiling (a withheld epoch harvests nothing, so its
    // replay changed no carried instance).
    long long& prm_we_free_landed = we.prm_free_landed;   // written
    // Withhold-era continuity, resolved once per epoch (SPEC_withhold_era_release; the
    // census-freshness idiom): the era is live if and only if the immediately previous
    // loop epoch was the last A4-withheld decision, so any bypass or skip epoch breaks
    // it (C5, C7).  Kept in the outcome (WithinEpochOutcome), like sigma0_adapt, because the A4
    // decision is a stage of its own (networkSigma0Ceiling) and reads both.
    we.era_live = ctx.carry.wh_era_len > 0 &&
        ctx.carry.wh_last_loop_ep ==
            static_cast<long long>(ctx.counters.n_loop_epochs) - 1;
    const bool& wh_era_live = we.era_live;
    bool& wh_escalated = we.escalated;   // written; in effect this epoch: the budget escalation of §3(a)
    // Per-constellation partition of the last assess()'s standardized-residual pool
    // (RTA-10, network.per_const_withhold): the rows whose median is the global σ̂0 that
    // the A4 withhold compares, keyed by the RINEX letter of the ambiguity's satellite
    // (letterOfSat(pa.sat)).  Cleared and refilled on every assess() so that, like sigma0_adapt,
    // it describes the final within-epoch solve.  Populated only when the carve-out is
    // armed; otherwise empty, with no cost and no change on the default path.
    std::map<char, std::vector<double>>& we_sigma0_pool_c = we.sigma0_pool_c;   // written
    // The B8/T2 flag rate (first-solve σ̂0 > trigger) is decided here but committed at the
    // emit site, so an epoch withheld later is excluded from T2's denominator, as for
    // T3–T6, which accrue only on emitted epochs.  Counting withheld (contaminated) epochs
    // in T2 alone would make its alpha incomparable with the post-fit tiers' (R12).
    bool& we_t2_opp = we.t2_opp;     // written
    bool& we_t2_flag = we.t2_flag;   // written
    // The tier's per-epoch observability (R0, SPEC_pivot_visibility_gauge_defect §5.07.5) goes to
    // events.solve, which is built with the epoch at "not assessed" (< 0), so an epoch the tier does not
    // assess leaves the epoch-status columns blank instead of repeating the last
    // assessed epoch's numbers ("unavailable is not 0").
    if (within_epoch_armed && carry_warm) {
        WeEpochState st;
        const double trig      = config_.networkRaimSigma0Trigger();
        const bool   surgical  = config_.networkRaimSurgicalStation();
        const double sta_bias  = surgical ? config_.networkRaimStationDropBias() : 1.0;
        // Inside a live withhold era the adaptation budget escalates, per
        // SPEC_withhold_era_release §3(a), so the era can end through the sanctioned
        // route: a landed adaptation takes the normal accepted path, and the full
        // downstream recovery (harvest and post-fit RAIM commit) runs.  Nothing else
        // changes: same culprit scoring, same k-gate, same σ̂0, same ceiling.  Measured
        // motivation: in a withhold era, n_adapt sat at kMaxAdapt on every era epoch
        // with culprits still clearing the k-gate.  The loader guarantees that
        // wh_escalate is 0 or > kMaxAdapt.
        wh_escalated = wh_era_live && ctx.knobs.wh_escalate > kMaxAdapt;
        const int max_adapt_eff = wh_escalated ? ctx.knobs.wh_escalate : kMaxAdapt;
        // --- Code and iono-constraint row pools (WE-CI, network.raim_we_code_iono) ---
        // The pool below holds the carried-ambiguity phase rows.  Without WE-CI no RAIM pool holds the code rows or the
        // per-LOS↔SH iono-constraint rows (P1-4 skips SH-touching rows by design).  The code rows are also tested by
        // network.raim_postfit_code (below) and, after the solve, by the gross line-of-sight screen.
        // When armed, assess() also pools them into per-pool robust σ̂0 with their own
        // triggers, and the adaptation loop gains two response classes: epoch-scoped
        // station exclusion (for a fault concentrated at a few stations) and a
        // network-wide satellite code-row de-weight (σ×10, a fallback rather than a
        // drop).  The phase pool, σ̂0_adapt and the A4 ceiling are unchanged; every new
        // branch is behind we_ci, so with it off the run is byte-identical.
        st.we_ci = config_.networkRaimWeCodeIono();
        const bool& we_ci = st.we_ci;
        const double trig_code = config_.networkRaimWeCodeTrigger();
        const double trig_iono = config_.networkRaimWeIonoTrigger();
        // WE-CI's rows, read from the row tags (network/assembly/RowClassify.hpp):
        // the SH-VTEC to slant-ionosphere tie rows, and the code observation rows that carry a
        // satellite code-bias partial (the rows a satellite code-row de-weight acts on).  The
        // code-bias columns are marked once per epoch: the shared layout is frozen for the
        // epoch, so the map stays valid across within-epoch re-solves.  Before the tags the
        // rows were inferred from their shared columns (an SH column, a code-bias column) and
        // from a touch above 0.5 on an R.pl_amb ambiguity column (the phase rows kept out);
        // the code-bias partial is kept as WE-CI's declared scope, so a code row of a signal
        // with no code-bias column (the W6 datum signal, a signal tracked at one station) is
        // outside it, as it was.
        std::vector<char>& ci_cb_col = st.ci_cb_col;   // written
        if (we_ci) {
            const Eigen::Index nsh = est.numShared();
            ci_cb_col.assign(static_cast<std::size_t>(std::max<Eigen::Index>(nsh, 0)), 0);
            for (Eigen::Index c = 0; c < nsh; ++c)
                if (sharedColumnFamily(est, c) == NetColFam::Cb)
                    ci_cb_col[static_cast<std::size_t>(c)] = 1;
        }
        double& s0_code_we = st.s0_code_we;   // written; last assess()'s CI pool σ̂0
        double& s0_iono_we = st.s0_iono_we;   // written
        std::map<std::string, double>& ci_sat_code_max = st.ci_sat_code_max;   // written; sat → max standardized code row (last assess)
        std::map<int, double>& ci_sta_max = st.ci_sta_max;   // written; station → max standardized code/iono row (last assess)
        std::set<std::string>& dw_code_sats = st.dw_code_sats;   // written; chosen sat code-de-weight responses
        // One row's WE-CI role, from its tag: sh_row = an SH tie row; code_row = a code
        // observation row with a satellite code-bias partial; row_sat = the satellite the
        // tag names, written for a code row only (the key of the satellite code-row
        // de-weight and of ci_sat_code_max, which read no other row's satellite; empty
        // otherwise, and when the tag names none).
        auto ci_classify = [&](const StationAssembly& R, Eigen::Index row,
                               bool& sh_row, bool& code_row, std::string& row_sat) {
            weClassifyCiRow(ci_cb_col, R, row, sh_row, code_row, row_sat);
        };

        std::vector<char>& orig_added = st.orig_added;   // written
        orig_added.assign(stations.size(), 0);
        for (size_t i = 0; i < stations.size(); ++i)
            orig_added[i] = (est_index_of[i] >= 0) ? 1 : 0;

        // Culprit sets.  A bad ambiguity (a cycle slip, the dominant contamination the
        // carried-phase RAIM sees) needs reinitialization, not measurement de-weighting:
        // the re-solve refloats the culprit's ambiguities (withholds their stale carry
        // prior) so they re-estimate from full-weight data and absorb the slip locally.
        // A whole bad station (a data-quality problem, not a slip) is excluded, which is
        // the de-weight / exclude tool, the right one for a bad measurement.
        //
        // The sets are the epoch workspace's (ws.we_culprits; the hand-off is
        // described in network/qc/WithinEpochCulprits.hpp): the DD-carry rebuild of every
        // re-solve (networkBuildCarryDdPriors, called by weReplay) reads that member and treats a
        // culprit satellite's or arc's carried ambiguities as slipped, so their stale carry is
        // not folded again (C3c §3, H13 plus culprit withhold: refold from the unchanged
        // predicted state).  The block starts them empty and clears them when it ends, so the
        // withhold is active exactly while the block runs.
        ws.we_culprits.clear();
        std::set<std::string>&                drop_sats     = ws.we_culprits.sats;      // refloat that sat's ambiguities network-wide
        std::set<int>&                        drop_stations = ws.we_culprits.stations;  // excluded entirely (bad-data case)
        std::map<int, std::set<std::string>>& drop_arcs     = ws.we_culprits.arcs;      // (station → sats) refloat at that station only

        // σ̂0 and median-polish effects of the current shared solution.  The (station × sat)
        // residual table (carried-ambiguity phase rows only) decomposes additively into a
        // per-satellite column effect, a per-station row effect and an isolated-arc
        // interaction.  Computed over every present ambiguity: a refloated ambiguity fits
        // its own data (its residual collapses after the re-solve), so σ̂0 remains a
        // faithful measure of the remaining contamination without special cases; the
        // culprit is kept out of the next pick by the candidate-set exclusion, not by
        // hiding it here.
        // The phase pool's admission: the post-fit pool's declared rule (network/assembly/RowClassify.hpp).
        // With the data-rows-only pool off (raimPoolAdmitsKind) a row enters the pool of an
        // ambiguity column when its coefficient on the column exceeds 0.5 and it is an
        // observation phase row, a coupling or whitened block carried-prior row or an SD-EWL
        // constraint row, once per column it clears.  With it on (raimPoolAdmitsRow; network.raim_pool_data_rows_only,
        // or network.raim_prior_channel, which implies it) the observation phase rows only, each to the
        // pool of the column its tag names, with the post-fit pool's own-column check.  Counted per
        // kind over every assess call (ctx.counters.raim_pool_within).
        st.data_rows_only = ctx.knobs.raim_pool_data_rows_only;
        const bool& we_data_rows_only = st.data_rows_only;
        auto assess = [&](const Eigen::VectorXd& xs, double& sigma0_out,
                          std::map<std::string, double>& sat_eff,
                          std::map<int, double>& sta_eff,
                          std::map<std::pair<int, std::string>, double>& arc_eff) {
            weAssess(run, ep, datum, est_index_of, st, we, xs, sigma0_out, sat_eff, sta_eff, arc_eff);
        };

        // Replay the epoch over a fresh arrowhead (beginEpoch reopens the frozen layout;
        // only reset() would clear it), refloating the culprit ambiguities.  Rebuilds
        // est_index_of so reconstructStation / harvest stay valid on the final solve.  The measurements stay at full
        // weight (apart from the WE-CI code-row de-weight and the code rows ws.we_culprits.code_los leaves out):
        // de-weighting is the tool for a bad measurement, whereas a slipped ambiguity needs
        // a new value.  A satellite culprit refloats its ambiguities at every station, an
        // arc culprit at one station only; a whole-station culprit is excluded (its data,
        // not a single ambiguity, is bad).  A refloated ambiguity keeps its full-weight
        // data (so its local block stays positive-definite, with no singularity from a
        // drop) but withholds its carry prior, so the re-solve lets it find its new value
        // and absorb the slip locally; the harvest then stashes that corrected value (a
        // self-contained reinit that does not rely on the post-fit refloat).
        // replay_fail_at / replay_fail_idx name the station being re-added while the station
        // loop runs and are cleared after it, so a throw out of the replay can be attributed:
        // a station, or (empty, -1) the shared system and the solve.  The addStation
        // rejection message names no station.
        std::string& replay_fail_at = st.replay_fail_at;   // written
        int& replay_fail_idx = st.replay_fail_idx;   // written
        // Stations the undo of a failed re-solve could not re-add.  Filled by that undo and not
        // cleared after it: they stay out of every later replay of the epoch and of its final solve.
        std::set<int>& undo_dropped = st.undo_dropped;   // written
        // The carried arcs whose prior the current replay withholds.  Reset
        // by every replay, so after the adaptation loop it holds the landed replay's count.
        long long& we_free_replay = st.we_free_replay;   // written
        auto resolve_dropping = [&]() -> Eigen::VectorXd {
            return weReplay(run, ep, datum, ws, est_index_of, dd_build, st);
        };

        double sigma0 = 1.0;
        std::map<std::string, double> sat_eff;
        std::map<int, double> sta_eff;
        std::map<std::pair<int, std::string>, double> arc_eff;
        assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
        const double sigma0_first = sigma0;
        // Keep the pre-adaptation σ̂₀ for the epoch-status row (R0): it is the null sample
        // that queue item 4 needs on disk, and it is recorded on quiet epochs as well as
        // on those with a trip event.
        solve_ev.ep_sigma0_first = sigma0_first;
        // The primary solve's satellite clocks (R0, §5.07.2 impulse-channel meter),
        // captured before any within-epoch re-solve can move them.  The shared layout
        // is frozen for the epoch, so clockColumn stays valid across re-solves.
        std::map<std::string, double> we_clk_first;
        for (const std::string& s : registered_clock_sats) {
            try {
                const Eigen::Index c = est.clockColumn(s);   // throws if absent
                if (c >= 0 && c < x_s.size()) we_clk_first[s] = x_s(c);
            } catch (...) { /* no clock column: not in this epoch's layout */ }
        }
        if (trace_flag_rates) { we_t2_opp = true; we_t2_flag = (sigma0_first > trig); }  // B8/T2 (R12: committed at emit, below)
        if (we_ci) {   // invariant-#4 telemetry: first-assess trips + run maxima
            auto& sc = ctx.counters;
            if (s0_code_we > sc.we_ci_s0_code_max) sc.we_ci_s0_code_max = s0_code_we;
            if (s0_iono_we > sc.we_ci_s0_iono_max) sc.we_ci_s0_iono_max = s0_iono_we;
            if (s0_code_we > trig_code) ++sc.we_ci_code_trips;
            if (s0_iono_we > trig_iono) ++sc.we_ci_iono_trips;
        }
        std::string adapt_detail;
        for (int iter = 0;
             iter < max_adapt_eff
             && (sigma0 > trig
                 || (we_ci && (s0_code_we > trig_code || s0_iono_we > trig_iono)));
             ++iter) {
            // The last landed state: everything the culprit choice below changes, kept so
            // that a re-solve that fails can be undone exactly.  The
            // WE-CI choice counters are incremented at the choice, before the re-solve, so
            // they are part of it.
            const std::set<std::string>                landed_sats     = drop_sats;
            const std::set<int>                        landed_stations = drop_stations;
            const std::map<int, std::set<std::string>> landed_arcs     = drop_arcs;
            const std::set<std::string>                landed_dw       = dw_code_sats;
            const std::string                          landed_detail   = adapt_detail;
            const std::size_t landed_ci_sta_excl = ctx.counters.we_ci_sta_excl;
            const std::size_t landed_ci_sat_dw   = ctx.counters.we_ci_sat_dw;
            const WeChoice choice = weChooseCulprit(arc_eff, sat_eff, sta_eff, ws.we_culprits, sigma0,
                                                    surgical, sta_bias, raim_k, raim_min_sta);
            const Kind kind = choice.kind;
            const int best_arc_sta = choice.arc_sta;
            const std::string& best_arc_sat = choice.arc_sat;
            const std::string& best_sat = choice.sat;
            const int best_sta = choice.sta;
            bool ci_acted = false;
            if (kind == Kind::None && we_ci
                && (s0_code_we > trig_code || s0_iono_we > trig_iono)) {
                // WE-CI culprits, when the phase effects have nothing left to remove: the
                // worst station by its maximum code/iono row against the worst satellite
                // by its network-wide maximum code row, both gated on raim_k against the
                // larger of the two pools' σ̂0.  A station culprit is excluded (the
                // response to a fault concentrated at one station); a satellite culprit
                // has its code rows de-weighted (a fallback rather than a drop).
                const double s0_ci = std::max({s0_code_we, s0_iono_we, 1e-9});
                int best_ci_sta = -1; double best_ci_sta_v = 0.0;
                for (const auto& [sta, v] : ci_sta_max)
                    if (!drop_stations.count(sta) && v > best_ci_sta_v) {
                        best_ci_sta_v = v; best_ci_sta = sta;
                    }
                std::string best_ci_sat; double best_ci_sat_v = 0.0;
                for (const auto& [sat, v] : ci_sat_code_max)
                    if (!dw_code_sats.count(sat) && v > best_ci_sat_v) {
                        best_ci_sat_v = v; best_ci_sat = sat;
                    }
                if (best_ci_sta >= 0 && best_ci_sta_v >= best_ci_sat_v
                    && best_ci_sta_v / s0_ci > raim_k) {
                    drop_stations.insert(best_ci_sta);
                    ++ctx.counters.we_ci_sta_excl;
                    ci_acted = true;
                    adapt_detail += fmt::format("{}ci-sta:{}", adapt_detail.empty() ? "" : ",",
                                                stations[best_ci_sta].name);
                } else if (!best_ci_sat.empty() && best_ci_sat_v / s0_ci > raim_k) {
                    dw_code_sats.insert(best_ci_sat);
                    ++ctx.counters.we_ci_sat_dw;
                    ci_acted = true;
                    adapt_detail += fmt::format("{}ci-dwsat:{}",
                                                adapt_detail.empty() ? "" : ",", best_ci_sat);
                }
            }
            if (kind == Kind::None && !ci_acted) break;  // nothing bad enough left to drop

            if (kind == Kind::Arc) {
                drop_arcs[best_arc_sta].insert(best_arc_sat);
                adapt_detail += fmt::format("{}arc:{}/{}", adapt_detail.empty() ? "" : ",",
                                            stations[best_arc_sta].name, best_arc_sat);
            } else if (kind == Kind::Sat) {
                drop_sats.insert(best_sat);
                adapt_detail += fmt::format("{}sat:{}", adapt_detail.empty() ? "" : ",", best_sat);
            } else if (kind == Kind::Sta) {
                drop_stations.insert(best_sta);
                adapt_detail += fmt::format("{}sta:{}", adapt_detail.empty() ? "" : ",",
                                            stations[best_sta].name);
            }

            Eigen::VectorXd x_try;
            we_adapt_attempted = true;
            try { x_try = resolve_dropping(); }
            catch (const std::exception& ex) {
                weUndo(run, ep, datum, ws, est_index_of, dd_build, st, we, x_s, ex, iter,
                       landed_sats, landed_stations, landed_arcs, landed_dw, landed_detail,
                       landed_ci_sta_excl, landed_ci_sat_dw, sigma0, trig, adapt_detail,
                       we_restore_failed, we_restore_what);
                break;
            }
            x_s = x_try;
            ++n_adapt;
            assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
        }
        // --- The post-fit code test (network.raim_postfit_code; network/qc/PostFitCode.hpp) --------
        // Detection (each line of sight's code rows against the same epoch's code rows, Student's t from the pooled
        // cross-section), identification (the worst line of sight beyond the critical value), adaptation (its code
        // rows left out, its phase kept, the epoch re-solved), repeated within the tier's re-solve budget.  Before the
        // post-fit slip flag: a gross code row distorts the phase residuals the flag reads.
        if (ctx.knobs.postfit_code) {   // the previous epoch's code-outs, for the screen's quiet onsets
            ctx.carry.postfit_code.prev_left = std::move(ctx.carry.postfit_code.cur_left);
            ctx.carry.postfit_code.cur_left.clear();
        }
        if (ctx.knobs.postfit_code && !we_restore_failed) {
            PostFitCodeState& pcs = ctx.carry.postfit_code;
            std::set<std::pair<int, std::string>> left;
            std::vector<PostFitCodeRow> crows = pfcRows(run, ep, est_index_of, x_s);
            PostFitCodeCross last_cs;   // the epoch's last pass (the returns' re-validation reads it)
            for (int iter = n_adapt, pass = 0;; ++iter, ++pass) {
                const PostFitCodeCross cs = postFitCodeCrossSection(pcs, crows, left, pass == 0);
                last_cs = cs;
                if (pass == 0) {
                    pcs.counters.tested += static_cast<long long>(cs.los.size());
                    pcs.counters.screened += cs.screened;
                    if (!cs.formed) ++pcs.counters.no_cross;
                    if (cs.formed && cs.cold) ++pcs.counters.cold_epochs;
                }
                const auto pick = postFitCodeSelect(cs);
                if (!pick) break;
                if (iter >= max_adapt_eff) { ++pcs.counters.budget_left; break; }
                const std::set<std::string>                landed_sats     = drop_sats;
                const std::set<int>                        landed_stations = drop_stations;
                const std::map<int, std::set<std::string>> landed_arcs     = drop_arcs;
                const std::set<std::string>                landed_dw       = dw_code_sats;
                const std::string                          landed_detail   = adapt_detail;
                const std::map<int, std::set<std::string>> landed_code     = ws.we_culprits.code_los;
                const std::size_t landed_ci_sta_excl = ctx.counters.we_ci_sta_excl;
                const std::size_t landed_ci_sat_dw   = ctx.counters.we_ci_sat_dw;
                ws.we_culprits.code_los[pick->sta].insert(pick->sat);
                left.insert({pick->sta, pick->sat});
                adapt_detail += fmt::format("{}pfc:{}/{}", adapt_detail.empty() ? "" : ",",
                                            stations[pick->sta].name, pick->sat);
                run.traces.emitEvent(se.time, "T2_postfit_code", "code_out", pick->sat, stations[pick->sta].name,
                                     pick->v, cs.crit, "leave_out_code",
                                     fmt::format("signal={};r={:+.3f};n={};nu={:.2f};cold={}", pick->signal,
                                                 pick->r_m, cs.los.size(), cs.nu, cs.cold ? 1 : 0));
                ++pcs.counters.left_out;
                pcs.counters.max_v = std::max(pcs.counters.max_v, pick->v);
                Eigen::VectorXd x_try;
                we_adapt_attempted = true;
                try { x_try = resolve_dropping(); }
                catch (const std::exception& ex) {
                    ws.we_culprits.code_los = landed_code;   // the undo re-solves without this culprit
                    left.erase({pick->sta, pick->sat});
                    weUndo(run, ep, datum, ws, est_index_of, dd_build, st, we, x_s, ex, iter,
                           landed_sats, landed_stations, landed_arcs, landed_dw, landed_detail,
                           landed_ci_sta_excl, landed_ci_sat_dw, sigma0, trig, adapt_detail,
                           we_restore_failed, we_restore_what);
                    break;
                }
                x_s = x_try;
                ++n_adapt;
                ++pcs.counters.rebuilds;
                assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
                crows = pfcRows(run, ep, est_index_of, x_s);
            }
            // The return edge: a line of sight left out at the previous epoch and not at this one is taken back; it
            // is re-validated by this epoch's test (its value under the critical value at this epoch's last pass).
            for (const auto& los : pcs.prev_left) {
                if (ws.we_culprits.code_los.count(los.first) && ws.we_culprits.code_los.at(los.first).count(los.second))
                    continue;
                double v = std::numeric_limits<double>::quiet_NaN();
                for (const PostFitCodePick& p : last_cs.los)
                    if (p.sta == los.first && p.sat == los.second) { v = p.v; break; }
                ++pcs.counters.returned;
                run.traces.emitEvent(se.time, "T2_postfit_code", "code_back", los.second, stations[los.first].name,
                                     v, last_cs.crit, std::isfinite(v) ? "revalidated" : "absent",
                                     std::isfinite(v) ? "its value under the critical value at this epoch"
                                                      : "not in this epoch's cross-section");
            }
            // The epoch's culprits, for the gross line-of-sight screen (its declaration of one of them is unmarked).
            for (const auto& [sta, sats] : ws.we_culprits.code_los)
                for (const std::string& sat : sats) {
                    solve_ev.we_code_los.emplace_back(sta, sat);
                    pcs.cur_left.insert({sta, sat});
                }
        }
        // --- The gross line-of-sight screen's declaring epoch (network.gross_los_tested_edges;
        //     network/qc/GrossLos.hpp) ------------------------------------------------------------------
        // The screen acts after the carry harvest, so without this class its declaring epoch is solved,
        // emitted and harvested with the gross code rows at full weight.  The lines of sight it would declare
        // on this solve have every code row left out (the leave-out of the re-add: sigma x 1000 on both
        // bands, the phase rows kept with their carried prior) and the epoch is re-solved once, so the
        // emission, the carry posterior and the harvest read a solve without them.  The screen then declares
        // them on the verdict handed over here, and their onset owes no product mark.  After the post-fit
        // code test, whose left-out lines of sight are already out of this solve, and before the post-fit
        // slip flag, which reads phase residuals that a gross code row distorts.
        if (ctx.knobs.gl_tested_edges && !we_restore_failed) {
            NetworkGrossLosTallies& gtal = ctx.counters.gross_los;
            const std::vector<GrossLosLeftOut> declaring =
                networkGrossLosDeclaringNow(run, ep, weResiduals(run, ep, est_index_of, x_s, st));
            if (!declaring.empty() && n_adapt >= max_adapt_eff) {
                ++gtal.te_budget_left;
            } else if (!declaring.empty()) {
                const std::set<std::string>                landed_sats     = drop_sats;
                const std::set<int>                        landed_stations = drop_stations;
                const std::map<int, std::set<std::string>> landed_arcs     = drop_arcs;
                const std::set<std::string>                landed_dw       = dw_code_sats;
                const std::string                          landed_detail   = adapt_detail;
                const std::map<int, std::set<std::string>> landed_code     = ws.we_culprits.code_los;
                const std::size_t landed_ci_sta_excl = ctx.counters.we_ci_sta_excl;
                const std::size_t landed_ci_sat_dw   = ctx.counters.we_ci_sat_dw;
                std::vector<std::pair<int, std::string>> newly_out;   // not already out of this solve
                const double k_sigma = config_.getNetworkConfig().gross_los_k;
                for (const GrossLosLeftOut& g : declaring) {
                    if (ws.we_culprits.code_los[g.station].insert(g.sat).second)
                        newly_out.emplace_back(g.station, g.sat);
                    adapt_detail += fmt::format("{}gl:{}/{}", adapt_detail.empty() ? "" : ",",
                                                stations[g.station].name, g.sat);
                    run.traces.emitEvent(se.time, "GROSSLOS", "gross_los_leave_out", g.sat,
                                         stations[g.station].name,
                                         g.cold ? g.verdict.v_abs_max : g.verdict.r_max,
                                         g.cold ? ctx.knobs.gl_cold_bound_m : k_sigma, "leave_out_code",
                                         fmt::format("cold={};n_rows={};n_bands={};r_max={:.1f};"
                                                     "v_abs_max_m={:.3f};sigs={}",
                                                     g.cold ? 1 : 0, g.verdict.n_rows, g.verdict.n_bands,
                                                     g.verdict.r_max, g.verdict.v_abs_max,
                                                     g.verdict.signals.empty() ? "-" : g.verdict.signals));
                }
                bool landed = true;
                if (!newly_out.empty()) {
                    Eigen::VectorXd x_try;
                    we_adapt_attempted = true;
                    try { x_try = resolve_dropping(); }
                    catch (const std::exception& ex) {
                        ws.we_culprits.code_los = landed_code;   // the undo re-solves with the rows in
                        ++gtal.te_resolve_failed;
                        weUndo(run, ep, datum, ws, est_index_of, dd_build, st, we, x_s, ex, n_adapt,
                               landed_sats, landed_stations, landed_arcs, landed_dw, landed_detail,
                               landed_ci_sta_excl, landed_ci_sat_dw, sigma0, trig, adapt_detail,
                               we_restore_failed, we_restore_what);
                        landed = false;
                    }
                    if (landed) {
                        x_s = x_try;
                        ++n_adapt;
                        ++gtal.te_resolves;
                        assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
                    }
                }
                if (landed) {
                    // The hand-off: the screen declares these on the verdict of the solve that held
                    // their rows, and its emission edge counts their onset as quiet.
                    for (const auto& los : newly_out) solve_ev.we_code_los.push_back(los);
                    for (const GrossLosLeftOut& g : declaring) solve_ev.we_gross_los.push_back(g);
                    gtal.te_left_out += static_cast<long long>(declaring.size());
                }
            }
        }
        // --- The earthquake response's route A (network.station_open_response; network/qc/StationOpen.hpp) ---
        // RAIM's station prominence on this solve: a group of held stations at the bar (three or more) has its
        // positions opened and the epoch is re-solved once, so the emission, the carry posterior and the harvest read
        // a solve in which the moved stations' positions took the move.  After the gross line-of-sight class (its
        // code rows out of this solve) and before the post-fit slip flag (a moved station's phase residuals would
        // flag its links as slips).  The opening stays in every later re-solve of the epoch (ws.we_culprits.pos_open).
        if (ctx.knobs.station_open && !we_restore_failed) {
            StationOpenState& sos = ctx.carry.station_open;
            const std::map<int, double> prom =
                networkRaimStationProminence(run, ep, est_index_of, weResiduals(run, ep, est_index_of, x_s, st),
                                             datum.plan.shared_datum);
            sos.a_prom = prom;
            sos.a_prom_ep = static_cast<long long>(ctx.counters.n_loop_epochs);
            sos.a_prom_x = x_s;
            // Where the test of the held integers after a stop asked the stations itself, route A does not ask at all.
            const bool answered = networkRingFixStopAskedStations(run, ep);
            if (answered) ++ctx.carry.ring_fix->stop.route_a_silent;
            const StationOpenDecision d = answered ? StationOpenDecision{} : networkStationOpenRouteA(run, ep, prom, [&](int s) {
                return networkRaimStationMisfit(run, ep, est_index_of, x_s, datum.plan.shared_datum, s);
            });
            if (d.group && !d.open.empty() && n_adapt >= max_adapt_eff) {
                ++sos.counters.a_budget_left;
            } else if (d.group && !d.open.empty()) {
                const std::set<std::string>                landed_sats     = drop_sats;
                const std::set<int>                        landed_stations = drop_stations;
                const std::map<int, std::set<std::string>> landed_arcs     = drop_arcs;
                const std::set<std::string>                landed_dw       = dw_code_sats;
                const std::string                          landed_detail   = adapt_detail;
                const std::map<int, std::array<double, 2>> landed_open     = ws.we_culprits.pos_open;
                const std::size_t landed_ci_sta_excl = ctx.counters.we_ci_sta_excl;
                const std::size_t landed_ci_sat_dw   = ctx.counters.we_ci_sat_dw;
                for (const int s : d.open) {
                    ws.we_culprits.pos_open[s] = {ctx.knobs.open_sigma_h_m, ctx.knobs.open_sigma_u_m};
                    adapt_detail += fmt::format("{}open:{}", adapt_detail.empty() ? "" : ",", stations[s].name);
                }
                Eigen::VectorXd x_try;
                bool landed = true;
                we_adapt_attempted = true;
                try { x_try = resolve_dropping(); }
                catch (const std::exception& ex) {
                    ws.we_culprits.pos_open = landed_open;   // the undo re-solves with the positions held
                    ++sos.counters.a_failed;
                    weUndo(run, ep, datum, ws, est_index_of, dd_build, st, we, x_s, ex, n_adapt,
                           landed_sats, landed_stations, landed_arcs, landed_dw, landed_detail,
                           landed_ci_sta_excl, landed_ci_sat_dw, sigma0, trig, adapt_detail,
                           we_restore_failed, we_restore_what);
                    landed = false;
                }
                if (landed) {
                    x_s = x_try;
                    ++n_adapt;
                    ++sos.counters.a_resolves;
                    assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
                    networkStationOpenRouteALanded(run, ep, d, prom);
                }
            } else if (d.group) {
                networkStationOpenRouteALanded(run, ep, d, prom);   // every station at the bar refused: the events
            }
        }
        // --- The post-fit slip flag (network.raim_postfit_slip; network/qc/PostFitSlip.hpp) -------
        // A response class of its own after the sigma0 classes: detection (each link's post-fit step against the
        // same epoch's other links, Student's t from the pooled cross-section), identification (the worst link without
        // a hold beyond the critical value), adaptation (its ambiguities re-floated at its station, the epoch
        // re-solved), repeated until no link flags or the tier's re-solve budget is spent.
        if (ctx.knobs.postfit_slip && !we_restore_failed) {
            PostFitSlipState& pfs = ctx.carry.postfit_slip;
            const double t_s = static_cast<double>(se.time.week) * 604800.0 + se.time.tow;
            std::set<std::pair<int, std::string>> dispatched;
            // Held links stay in the reference and are left to the held-link monitor.
            std::set<std::pair<int, std::string>> held_links;
            if (ctx.carry.ring_fix)
                for (const auto& [lid, L] : ctx.carry.ring_fix->links)
                    if (L.held) held_links.insert({lid.station, lid.sat});
            const auto markHeld = [&](std::vector<PostFitSlipSample>& v) {
                for (PostFitSlipSample& x : v) x.held = held_links.count({x.sta, x.sat}) != 0;
            };
            std::vector<PostFitSlipSample> samples = psfSamples(run, ep, est_index_of, x_s);
            markHeld(samples);
            for (int iter = n_adapt, pass = 0;; ++iter, ++pass) {
                const PostFitSlipCross cs = postFitSlipCrossSection(pfs, samples, dispatched, t_s, pass == 0);
                if (pass == 0) {   // the epoch's census, its tail and its named cases, once
                    pfs.counters.tested += static_cast<long long>(cs.rows.size());
                    if (!cs.formed) ++pfs.counters.no_cross;
                    if (cs.formed && cs.cold) ++pfs.counters.cold_epochs;
                    if (cs.formed)
                        for (const PostFitSlipPick& r : cs.rows)
                            if (r.held && std::isfinite(r.v) && r.v > cs.crit) ++pfs.counters.held_beyond;
                    if (cs.formed && t_s >= pfs.next_course_s) {
                        pfs.course.emplace_back(t_s, cs.rows.size(), cs.nu, cs.crit);
                        pfs.next_course_s = t_s + 3600.0;
                    }
                    for (const auto& [sta, v] : cs.station_v) {
                        ++pfs.counters.station_events;
                        run.traces.emitEvent(se.time, "T2_postfit_slip", "station_wide", "", stations[sta].name, v,
                                             0.0, "named", "the station's links not flagged one by one");
                    }
                    for (const auto& [sat, v] : cs.sat_v) {
                        ++pfs.counters.sat_events;
                        run.traces.emitEvent(se.time, "T2_postfit_slip", "sat_wide", sat, "", v, 0.0, "named",
                                             "the satellite's links not flagged one by one");
                    }
                }
                const auto pick = postFitSlipSelect(cs);
                if (!pick) break;
                if (iter >= max_adapt_eff) { ++pfs.counters.budget_left; break; }
                const std::set<std::string>                landed_sats     = drop_sats;
                const std::set<int>                        landed_stations = drop_stations;
                const std::map<int, std::set<std::string>> landed_arcs     = drop_arcs;
                const std::set<std::string>                landed_dw       = dw_code_sats;
                const std::string                          landed_detail   = adapt_detail;
                const std::size_t landed_ci_sta_excl = ctx.counters.we_ci_sta_excl;
                const std::size_t landed_ci_sat_dw   = ctx.counters.we_ci_sat_dw;
                drop_arcs[pick->sta].insert(pick->sat);
                dispatched.insert({pick->sta, pick->sat});
                adapt_detail += fmt::format("{}psf:{}/{}", adapt_detail.empty() ? "" : ",",
                                            stations[pick->sta].name, pick->sat);
                run.traces.emitEvent(se.time, "T2_postfit_slip", "phase_reset", pick->sat, stations[pick->sta].name,
                                     pick->v, cs.crit, "refloat",
                                     fmt::format("dp={:+.4f};band={};n={};nu={:.2f};cold={}", pick->dp_m, pick->band,
                                                 cs.rows.size(), cs.nu, cs.cold ? 1 : 0));
                ++pfs.counters.flagged;
                pfs.counters.max_v = std::max(pfs.counters.max_v, pick->v);
                Eigen::VectorXd x_try;
                we_adapt_attempted = true;
                try { x_try = resolve_dropping(); }
                catch (const std::exception& ex) {
                    weUndo(run, ep, datum, ws, est_index_of, dd_build, st, we, x_s, ex, iter,
                           landed_sats, landed_stations, landed_arcs, landed_dw, landed_detail,
                           landed_ci_sta_excl, landed_ci_sat_dw, sigma0, trig, adapt_detail,
                           we_restore_failed, we_restore_what);
                    break;
                }
                x_s = x_try;
                ++n_adapt;
                ++pfs.counters.rebuilds;
                assess(x_s, sigma0, sat_eff, sta_eff, arc_eff);
                samples = psfSamples(run, ep, est_index_of, x_s);
                markHeld(samples);
            }
            postFitSlipCommit(pfs, samples, t_s);
        }
        // Route A's reading stands for the post-fit pass's comparison only when the epoch's solve is still the
        // one it read.
        if (ctx.knobs.station_open) {
            StationOpenState& sos = ctx.carry.station_open;
            sos.a_prom_final = sos.a_prom_ep == static_cast<long long>(ctx.counters.n_loop_epochs)
                               && sos.a_prom_x.size() == x_s.size() && sos.a_prom_x == x_s;
            sos.a_prom_x.resize(0);
        }
        weSettle(run, ep, ws, st, we, handoff, x_s, we_clk_first, sigma0, sigma0_first, trig, adapt_detail,
                 we_restore_failed, solve_ev);
    }
    // The T2 block has ended: its culprit sets withhold nothing from here on (C3c §3).
    // No DD-carry rebuild follows in this epoch (past the driver's primary build only weReplay calls it, here
    // and in stage 11a, which ran before) and the next epoch starts a fresh workspace; the clear
    // keeps the member empty outside the block, as its contract states.
    ws.we_culprits.clear();

    // --- A failed re-solve that could not be undone -------------------
    // The undo could not complete (a throw in the shared system or the solve, a rejected
    // legacy pivot, or more stations to drop than the budget allows), so est holds a partial
    // rebuild: the stations re-added before the throw, under indices that est_index_of no
    // longer matches.  Neither the emit nor the carry harvest may read it, so the epoch takes
    // the failed-solve disposition (no emit, no stash, epoch skipped); the counter and the
    // event were written at the failure.  The next epoch's primary assembly rebuilds est and
    // est_index_of from scratch.
    if (we_restore_failed) {
        log->error("Network[RAIM within-epoch]: TOW {:.1f} the undo of a failed re-solve could "
                   "not complete ({}); the estimator is partly rebuilt, skipping epoch.",
                   se.time.tow, we_restore_what);
        return EpochAction::SkipEpoch;
    }

    // Reduce-once invariant (design §3.5): the carried prior is injected before the gate,
    // so the single gate reduce() must be the only per-station Schur recompute this
    // epoch, unless the within-epoch adaptation re-solved (each drop and re-solve is
    // another reduce()).  Otherwise a second recompute means that a stray post-gate
    // local-block change doubled the serial path without notice.
    if (pl_on && !we_adapt_attempted && est.reduceRecomputeCount() != 1) {
        log->error("Network[phase-leveling]: reduce() recomputed {} times this epoch "
                   "(expected exactly 1) — a stray post-gate local-block change doubled "
                   "the serial Schur path.", est.reduceRecomputeCount());
    }
    return EpochAction::Proceed;
}

/// The A4 ceiling: carve-out, recorder edge, withhold-era edges, the withhold decision (Doxygen at the declaration).
EpochAction networkSigma0Ceiling(NetworkRun& run, const NetworkEpoch& ep, WithinEpochOutcome& we,
                                 Sigma0CeilingDecision& ceiling, EpochEvents& events) {
    // ---- From the run, the epoch and the solve's values (the bindings, down to the marker that
    //      ends them, which scripts/nom_epoch_lint.py reads) ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const double raim_s0_floor = ctx.knobs.raim_s0_floor; // floor on the robust a-posteriori σ̂0 (1.0 default; lower lets σ̂0 < 1)
    const double raim_withhold = ctx.knobs.raim_withhold; // > 0 withholds (does not emit) an epoch whose post-adaptation σ̂0 exceeds this ceiling; 0 = off (A4)
    const bool   perconst_on       = ctx.knobs.perconst_on;          // per-constellation carve-out of the A4 σ̂0 withhold (RTA-10)
    const int    perconst_min_rows = ctx.knobs.perconst_min_rows;   // minimum σ̂0-pool rows for a constellation to be judged (RTA-10)
    auto& n_sigma0_withheld = ctx.counters.n_sigma0_withheld;
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };
    const int& n_adapt = we.n_adapt;
    const double& sigma0_adapt = we.sigma0_adapt;
    const long long& prm_we_free_landed = we.prm_free_landed;
    const bool& wh_era_live = we.era_live;
    const bool& wh_escalated = we.escalated;
    std::map<char, std::vector<double>>& we_sigma0_pool_c = we.sigma0_pool_c;   // written
    std::string& rhs_trip_pending = events.qc.rhs_trip_pending;   // written
    // ---- End of the bindings ----
    // --- Within-epoch escape hatch: withhold rather than emit a still-contaminated epoch
    // The capped adaptation (up to kMaxAdapt re-solves, or the escalated budget in a withhold era) may not
    // fully isolate the fault; if σ̂0 still exceeds the withhold ceiling, the shared
    // solution is too corrupted to publish.  Reuse the observability-gate disposition
    // (no emit, no carry stash, epoch skipped, so the contaminated solve never enters
    // the store or the carry) instead of emitting it with only a log warning.  With the
    // ceiling off (raim_withhold ≤ 0) the epoch emits as usual (byte-identical).
    //
    // Gate on σ̂0 alone, not on we_adapt_attempted (P0-4).  A diffuse contamination that
    // leaves no single dominant culprit (kind == Kind::None) never launches a re-solve,
    // so we_adapt_attempted stays false while σ̂0 is high, which is the case the withhold
    // ceiling is meant to catch.  sigma0_adapt is set to the assessed σ̂0 whenever the
    // within-epoch RAIM block runs (whether or not a culprit was dropped) and stays 0
    // otherwise, so an epoch without the tier (sigma0_adapt == 0) cannot trip it.
    // Per-constellation carve-out of the σ̂0 withhold (RTA-10,
    // network.per_const_withhold).  When the ceiling trips, judge each constellation by
    // its own σ̂0_c:
    //
    //   σ̂0_c = max(raim_s0_floor, 1.4826 · median{ r_i : i ∈ constellation c's rows })
    //
    // over the same rows the global σ̂0 pools (the carried-ambiguity phase rows of every
    // present station, the pivot excluded unless the phase datum is prioritized;
    // r_i = |v_i|·√w_i, divided by √(redundancy r̄_i) under B2 with its uncheckable-row
    // exclusion), partitioned by the ambiguity's satellite constellation.  Same
    // statistic, same floor (raim_s0_floor, default 1.0), same ceiling, restricted
    // support.
    //
    // Approximation: the residuals are evaluated at the joint solution.  A contamination
    // in constellation A perturbs shared per-station nuisances (receiver clock, ZWD,
    // iono) that leak into B's residuals, and each row's B2 redundancy is its share of
    // the joint system's redundancy, not of a per-constellation solve.  σ̂0_c therefore
    // under-separates cross-constellation coupling.  The outcome "every constellation
    // individually clean while the global σ̂0 tripped" marks the limit of that
    // approximation; it is published with a warning and counted
    // (n_perconst_diffuse_published).  A constellation also needs at least
    // per_const_withhold_min_rows rows to be judged: fewer rows cannot establish that it
    // is clean in a contaminated epoch.
    //
    // The rank / observability gate (stage 8, networkRankGate) keeps its whole-epoch semantics: a rank
    // deficiency means the declared datum itself is invalid and the product would be an
    // arbitrary least-norm split, so there is no sound subset to carve out.  The
    // carve-out applies only to the σ̂0 (contamination) withhold.
    bool&           perconst_active = ceiling.active;   // written; a publishable subset exists this epoch
    std::set<char>& perconst_publish = ceiling.publish;   // written; constellations to keep in the emission
    std::set<char>& perconst_dec_withhold = ceiling.dec_withhold;   // written; constellations the decision withheld
    std::map<char, NetworkEstimator::PerConstSigma0>& perconst_stats = ceiling.stats;   // written; σ̂0_c + rows (events/log)
    if (perconst_on && raim_withhold > 0.0 && sigma0_adapt > raim_withhold) {
        for (auto& [cst, pool] : we_sigma0_pool_c) {
            NetworkEstimator::PerConstSigma0 st;
            st.rows = static_cast<int>(pool.size());
            if (!pool.empty()) {   // same median × 1.4826 and floor as the global σ̂0
                std::nth_element(pool.begin(), pool.begin() + pool.size() / 2, pool.end());
                st.sigma0_c = std::max(raim_s0_floor, 1.4826 * pool[pool.size() / 2]);
            }
            perconst_stats[cst] = st;
        }
        const NetworkEstimator::PerConstWithholdDecision dec =
            NetworkEstimator::decidePerConstWithhold(perconst_stats, raim_withhold,
                                                     perconst_min_rows);
        if (!dec.publish.empty()) {
            perconst_active       = true;
            perconst_publish      = dec.publish;
            perconst_dec_withhold = dec.withhold;
            std::string detail;
            for (const auto& [cst, st] : perconst_stats)
                detail += fmt::format("{}{}:{:.2f}/{}{}", detail.empty() ? "" : " ", cst,
                                      st.sigma0_c, st.rows,
                                      dec.publish.count(cst) ? "" : "(withheld)");
            log->info("Network (RTA-10): TOW {:.1f} global σ̂0={:.2f} > ceiling {:.2f} — "
                      "per-constellation carve-out publishes {} of {} judged "
                      "constellation(s) [σ̂0_c/rows: {}].",
                      se.time.tow, sigma0_adapt, raim_withhold, dec.publish.size(),
                      perconst_stats.size(), detail);
        }
        // An empty dec.publish means no constellation is individually publishable: fall
        // through to the whole-epoch withhold below, as without the toggle.
    }
    // Flight-recorder trigger (INC-5, docs/SPEC_prefit_census_observability.md §7).
    // Evaluated on every epoch that reaches this decision, whichever way it goes:
    // passing `false` clears the era and re-arms the latch, and the consultation count
    // shows that the site is wired (invariant #4).  The recorder's A4 era is the ceiling
    // breach, not the withhold action, so the per-constellation carve-out does not
    // suppress it: the epoch is still contaminated.
    const bool a4_over_ceiling = raim_withhold > 0.0 && sigma0_adapt > raim_withhold;
    networkRhsTripEdge(ctx, rhs_trip_pending, "sigma0", a4_over_ceiling);
    // --- Withhold-era bookkeeping for the A4 withhold (SPEC_withhold_era_release §3;
    // both edges, per invariant #7).  Gated on the policy knobs, so with them off no
    // events are emitted and every counter stays at zero (network_events.csv is in the
    // byte-cert set).  The era here is the withhold action (a carve-out-published epoch
    // exits it, the declared RTA-10 limitation); the recorder line above follows the
    // ceiling breach, a different edge on purpose, kept distinct by the n_wh_* names.
    if (ctx.knobs.wh_escalate > 0 || ctx.knobs.wh_free_erase) {
        const bool wh_withholding = a4_over_ceiling && !perconst_active;
        if (wh_escalated) {
            ++ctx.counters.n_wh_escalated_epochs;
            if (wh_withholding) ++ctx.counters.n_wh_escalate_exhausted;
            else                ++ctx.counters.n_wh_escalate_landed;
        }
        if (wh_withholding) {
            if (ctx.carry.wh_era_len > 0 && !wh_era_live) {
                // An era interrupted by a bypass path (datum_failed / gate_withheld /
                // solve_failed / head-skip) never reached an exiting decision: close it,
                // marked as interrupted, before opening the new one (C7).
                ++ctx.counters.n_wh_era_exits;
                emitEvent("SIGMA0", "era_exit", "", "",
                          static_cast<double>(ctx.carry.wh_era_len), 0.0,
                          "interrupted", "era broken by a non-decide epoch");
                ctx.carry.wh_era_len = 0;
            }
            if (ctx.carry.wh_era_len == 0) {
                ++ctx.counters.n_wh_era_entries;
                emitEvent("SIGMA0", "era_enter", "", "", sigma0_adapt, raim_withhold,
                          "withhold_era", fmt::format("{} re-solve(s)", n_adapt));
            }
            ++ctx.carry.wh_era_len;
            ctx.carry.wh_last_loop_ep = static_cast<long long>(ctx.counters.n_loop_epochs);
            if (ctx.carry.wh_era_len > ctx.counters.n_wh_era_max_len)
                ctx.counters.n_wh_era_max_len = ctx.carry.wh_era_len;
        } else if (ctx.carry.wh_era_len > 0) {
            ++ctx.counters.n_wh_era_exits;
            if (a4_over_ceiling) ++ctx.counters.n_wh_perconst_exits;
            emitEvent("SIGMA0", "era_exit", "", "",
                      static_cast<double>(ctx.carry.wh_era_len), sigma0_adapt,
                      !wh_era_live         ? "interrupted"
                      : a4_over_ceiling    ? "perconst_published"
                      : wh_escalated       ? "escalate_landed"
                                           : "cleared",
                      fmt::format("{} withheld epoch(s)", ctx.carry.wh_era_len));
            ctx.carry.wh_era_len = 0;
            ctx.carry.wh_last_loop_ep = -1;
        }
    }
    if (a4_over_ceiling && !perconst_active) {
        log->warn("Network[RAIM within-epoch]: TOW {:.1f} σ̂0={:.2f} > withhold ceiling {:.2f} "
                  "after {} re-solve(s) — WITHHOLDING epoch (too contaminated to publish).",
                  se.time.tow, sigma0_adapt, raim_withhold, n_adapt);
        emitEvent("SIGMA0", "withhold", "", "", sigma0_adapt, raim_withhold,
                  "skip_epoch", fmt::format("{} re-solve(s)", n_adapt));
        ++n_sigma0_withheld;   // dedicated count of σ̂0-ceiling withholds, reported in the summary (R8)
        return EpochAction::SkipEpoch;
    }
    // The epoch is kept, so the landed replay's withheld priors are responses.
    prmRespond(ctx.counters.prm_resp, ResponseSite::AmbT2ReplayFree, prm_we_free_landed);
    return EpochAction::Proceed;
}

/// The sigma0 exit's tail: the recorder dump of the withheld epoch, then the free erase (Doxygen at the declaration).
void networkSigma0WithholdTail(NetworkRun& run, const NetworkEpoch& ep, const SolveSkipFacts& f) {
    // ---- From the run, the epoch and the exit's facts (the bindings, down to the marker that
    //      ends them) ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkSbasis::Plan& plan = *f.plan;
    const std::vector<int>& est_index_of = *f.est_index_of;
    const RelevelEpochState& relevel_ev = ep.events.slip.relevel;
    // ---- End of the bindings ----
    net::ArcTable& arc_rows = ctx.entities.arcs;   // written
    // This epoch returns SkipEpoch (the driver then returns LoopSignal::Next), so it never reaches the
    // SB_FRAMEDIAG consumer.  The recorder has to fire here, or the A4 trigger would
    // never dump the epoch that tripped it (only the next one, which is a different
    // system).  The kernel and the captures still belong to this epoch, so the dump
    // is exact; the same call also keeps this epoch as the next trip's "before" frame
    // (INC-5).
    networkRhsAttribTripAt(run, ep, plan.shared_datum, est_index_of, nullptr);
    // Per SPEC_withhold_era_release §3(b), make the free-epoch response survive the
    // discarded epoch.  Detection ran before the solve on raw observables (a verdict
    // independent of the withhold); erasing the freed entries makes the missing carry
    // the free re-level at the next accepted epoch (assembly injects no carry for a
    // key with no carried ambiguity, net::ArcState::amb).  Reset class only: no value from this
    // contaminated solve is stored.  Bridged bands were already removed from the
    // latch, so a delta-bridged carry cannot be erased here; the pending-reseed mark
    // was consumed in PASS-B, so the erase is the half that takes effect.  Touches
    // nothing that the epoch-status, H and recorder writes above read (G5-safe
    // placement).
    if (ctx.knobs.wh_free_erase) {
        for (const auto& fa : relevel_ev.free_ambs) {
            const auto parts = StateKeys::parseAmbiguityKey(fa.second);
            if (!parts) continue;
            if (net::dropArc(arc_rows, std::make_tuple(fa.first, parts->satellite, parts->signal), &net::ArcState::amb)) {
                ++ctx.counters.n_wh_free_erases;
                prmRespond(ctx.counters.prm_resp,
                           ResponseSite::AmbWithholdErase);
            }
        }
    }
}
// ---- End of the solve stages ----

// ---- Run-end report ----

// Run-end report: within-epoch RAIM: the post-fit slip flag and code test, the WE-CI screen, the T2 responses.
int networkWithinEpochRaimRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    if (config_.networkRaimPostfitSlip()) {
        const PostFitSlipState& PS = ctx.carry.postfit_slip;
        const PostFitSlipCounters& P = PS.counters;
        std::string course;
        for (const auto& [t, n, nu, crit] : PS.course)
            course += fmt::format("{}{} links nu {:.1f} crit {:.1f}", course.empty() ? "" : ", ", n, nu, crit);
        log->info("Network (post-fit slip flag): {} link-epoch(s) with a projection, {} tested (Student's t from the "
                  "epoch's cross-section, alpha {:g}); {} without a step, {} freed by a detector; {} epoch(s) without "
                  "a cross-section, {} on the cold tail (nu {:g}); {} phase reset(s) (largest v {:.1f} MAD), {} "
                  "rebuild(s), {} left beyond the critical value at the re-solve budget; {} held link-epoch(s) beyond "
                  "it left to the held-link monitor; named cases: {} station-wide, {} satellite-wide; the tail by hour: {}.",
                  P.samples, P.tested, kPostFitSlipAlpha, P.no_step, P.freed_skip, P.no_cross, P.cold_epochs,
                  kCrossSectionColdNu, P.flagged, P.max_v, P.rebuilds, P.budget_left, P.held_beyond,
                  P.station_events, P.sat_events, course.empty() ? "none" : course);
        if (P.tested == 0)
            log->warn("Network (post-fit slip flag): network.raim_postfit_slip is armed and tested NOTHING (no link "
                      "with two phase bands and a step, or the within-epoch tier never ran): the flag is inert this "
                      "run (standing invariant 4).");
    }

    if (config_.networkRaimPostfitCode()) {
        const PostFitCodeCounters& Q = ctx.carry.postfit_code.counters;
        log->info("Network (post-fit code test): {} line-of-sight epoch(s) tested (Student's t from the epoch's code "
                  "rows, alpha {:g} per row), {} row(s) already deweighted by the gross line-of-sight screen; {} "
                  "epoch(s) without a cross-section, {} on the cold tail; {} line(s) of sight left out (largest v "
                  "{:.1f}), {} rebuild(s), {} left beyond the critical value at the re-solve budget; {} taken back (re-validated "
                  "by the next epoch's test); {} screen declaration(s) of lines of sight already left out, unmarked.",
                  Q.tested, kPostFitCodeAlpha, Q.screened, Q.no_cross, Q.cold_epochs, Q.left_out, Q.max_v, Q.rebuilds,
                  Q.budget_left, Q.returned, Q.quiet_onsets);
        if (Q.tested == 0)
            log->warn("Network (post-fit code test): network.raim_postfit_code is armed and tested NOTHING "
                      "(standing invariant 4).");
    }

    if (config_.networkRaimWeCodeIono()) {
        log->info("Network (WE-CI): within-epoch code/iono screening — {} code trip(s), "
                  "{} iono trip(s), {} station exclusion(s), {} satellite code de-weight(s); "
                  "max pool σ̂0 observed: code {:.2f} (trigger {:g}), iono {:.2f} (trigger {:g}).",
                  ctx.counters.we_ci_code_trips, ctx.counters.we_ci_iono_trips,
                  ctx.counters.we_ci_sta_excl, ctx.counters.we_ci_sat_dw,
                  ctx.counters.we_ci_s0_code_max, config_.networkRaimWeCodeTrigger(),
                  ctx.counters.we_ci_s0_iono_max, config_.networkRaimWeIonoTrigger());
        if (ctx.counters.we_ci_code_trips == 0 && ctx.counters.we_ci_iono_trips == 0)
            log->warn("Network (WE-CI): armed but never tripped — do NOT read this run as "
                      "evidence the screening works.  If the max-observed σ̂0 above is 0.00 "
                      "the pools never populated (phase_leveling off gates the whole "
                      "within-epoch block via carry_warm, or no CB/SH columns registered); "
                      "otherwise the window was quiet or the triggers sit above its misfit "
                      "scale (invariant #4).");
    }
    // --- Within-epoch tier response census (SPEC_pivot_visibility_gauge_defect
    // §5.07.5, R0).  Run counters for the tier's refloats and exclusions, which
    // otherwise appear only as per-epoch T2 event rows; the withhold has its own run
    // counter.  The clock move is the §5.07.2 impulse-channel meter: how far the tier's
    // re-solves moved a satellite clock off the primary solve, reported with the
    // satellite's identity (invariant #7: counters and identities).  Zero responses on
    // an armed run means a quiet run, not dead wiring: n_adapt trips are logged per
    // epoch, and the carry_warm gating noted on the WE-CI line above applies here too.
    if (config_.networkRaimWithinEpoch()) {
        const auto& sc = ctx.counters;
        log->info("Network (T2 within-epoch responses): {} whole-sat refloat(s), {} "
                  "isolated-arc refloat(s), {} station exclusion(s) settled over the "
                  "run; {} epoch(s) withheld at the A4 ceiling.  Largest primary→final "
                  "clock move {:.3f} m ({} @ TOW {:.1f}) — the impulse the tier itself "
                  "injected into the emitted clock channel.",
                  sc.we_refloat_sat_total, sc.we_refloat_arc_total,
                  sc.we_exclude_sta_total, sc.n_sigma0_withheld,
                  sc.we_clk_move_max_m,
                  sc.we_clk_move_max_sat.empty() ? "none" : sc.we_clk_move_max_sat,
                  sc.we_clk_move_max_tow);
        // Failed re-solves, on a line of their own so the line above
        // keeps the shape scripts/cm_grade.py parses.  A failure is a replay that could
        // not rebuild a system the primary solve admitted, so any count is a warning.
        if (sc.we_resolve_failed == 0)
            log->info("Network (T2 within-epoch re-solve failures): 0 re-solve(s) failed; "
                      "0 station-epoch(s) dropped by an undo; 0 undo(s) incomplete.");
        else
            log->warn("Network (T2 within-epoch re-solve failures): {} re-solve(s) failed and "
                      "were undone to the last landed state (first at TOW {:.1f}, {}); {} "
                      "station-epoch(s) the undo could not re-add were left out of the final "
                      "solve; {} undo(s) could not complete, each epoch skipped.",
                      sc.we_resolve_failed, sc.we_resolve_fail_tow, sc.we_resolve_fail_at,
                      sc.we_undo_sta_dropped, sc.we_restore_failed);
        // The second line of defence of the held station residuals: any count is a change of the solve that did
        // not drop them.  Nothing is printed at zero.
        if (sc.we_resid_stale > 0)
            log->warn("Network (T2 station residuals): {} time(s) the residuals held were of another solution than "
                      "the one that stood; they were formed anew.", sc.we_resid_stale);
    }
    return 0;
}

} // namespace GnssProcessor
