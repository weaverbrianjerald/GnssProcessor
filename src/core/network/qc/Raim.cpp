/**
 * @file Raim.cpp
 * @brief Implementation of @ref networkPostFitRaim, the post-fit network RAIM
 *        pass moved out of Application::runNetwork at decomposition INC-9.
 *
 * The body came from the SB_RAIM block of ApplicationNetwork.cpp and has been edited since: the float vehicle's
 * bounded drop, the phase-colour erase, the wet delay's event response, the prior channel and the stations'
 * prominence were added, beside the measure-only additions marked where they appear.  The alias preamble keeps the
 * names the moved code read.  The file also holds the station-residual trace row, the pools' admission tally, the
 * isolated-arc scan, the maturity gate's telemetry, the run-end report, the PASS B column census
 * (networkRaimColumnCensus) and networkRaimStationProminence.  See Raim.hpp for the ordering contract.
 */

#include "network/qc/Raim.hpp"
#include "network/carry/ZwdCarry.hpp"   // zwdEventRespond: the wet delay's attribution response
#include "math/TimeUtils.hpp"              // continuousGpsSeconds (the wet delay's edge record)

#include "network/state/RunContext.hpp"          // ctx.knobs / ctx.carry / ctx.counters
#include "config/GnssConfig.hpp"              // config_ getters
#include "network/qc/Mdb.hpp"              // Baarda MDB rider on B2's r_i (SPEC_redundancy_census)
#include "network/qc/Vcf.hpp"              // the stage-2 scales (network.vcf_apply)
#include "network/assembly/RowClassify.hpp"      // raimPoolAdmitsKind, rowTagAt (the pool's admission rule)
#include "network/qc/RaimPriorChannel.hpp" // the prior channel (network.raim_prior_channel)
#include "network/qc/RobustStats.hpp"      // medianPolish2Way / robustProminence / medianCopy / MedianPolish
#include "network/qc/StationResidualTraceRow.hpp"   // the station-residual trace row (L13)
#include "network/diag/AmbStateTrace.hpp"    // ambStateNoteErase (the record of erased entries)
#include "network/ar/AmbFloat.hpp"          // ambFloatDropFloored (the bounded drop)
#include "network/ar/ArSuspect.hpp"         // arSuspectNote (the search's suspect-corner mask)
#include "network/diag/RunTraces.hpp"       // trace streams + emitEvent
#include "products/NetworkStateSnapshot.hpp"  // networkWarmupRampLifted

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include <memory>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/solve/Estimator.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "filter/StateKeySchema.hpp"
#include <Eigen/Dense>
#include <limits>
#include "network/solve/PhaseDatum.hpp"   // networkIsGaugePinned
#include "filter/InnovationIdentification.hpp"   // chiSquareUpperQuantile (the misfit test)
#include "math/StudentT.hpp"                      // logIncompleteBeta (its level: the binomial tail)

namespace GnssProcessor {

void networkPostFitRaim(NetworkRun& run, const NetworkEpoch& ep, NetworkPostFitHandoff& handoff) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<bool>& present = ep.pass_a.present;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkEstimator& est = run.engines.est;
    const NetworkEstimator::Datum& shared_datum = ep.solve.plan.shared_datum;
    std::set<std::string>& clock_refloat_sats = handoff.clock_refloat_sats;  // written
    std::set<std::string>& retro_flag_sats = handoff.retro_flag_sats;  // written
    bool retro_feed = ep.solve.retro_feed;
    int& n_arc_refloat_epoch = handoff.n_arc_refloat_epoch;  // written
    NetworkPriorResidual& prires = run.engines.prires;
    // ---- End of the bindings ----
    net::NetworkEntities& entities = ctx.entities;   // written: arcs los stations
    // --- Alias preamble: byte-copies of the former Application::runNetwork alias
    //     block, so the relocated SB_RAIM body below reads the original names. ---
    const bool   raim_on       = ctx.knobs.raim_on;            // post-fit network RAIM (Increment 3, T2)
    const double raim_k        = ctx.knobs.raim_k;      // standardized post-fit residual flag threshold
    const double raim_s0_floor = ctx.knobs.raim_s0_floor; // floor on the robust a-posteriori s0 (1.0 default; lower lets s0 < 1)
    const int    raim_min_sta  = ctx.knobs.raim_min_sta; // cross-station consensus count
    const int    raim_arc_persist = ctx.knobs.raim_arc_persist; // consecutive-epoch persistence gate for isolated-arc refloats (1 = act immediately, byte-identical)
    const bool   raim_maturity_gate   = ctx.knobs.raim_maturity_gate;   // gate isolated-arc refloats on maturity (T2d)
    const int    raim_maturity_epochs = ctx.knobs.raim_maturity_epochs;  // maturity horizon (T2d)
    const bool   raim_redun    = ctx.knobs.raim_redun; // Baarda per-row r_i normalization of the RAIM residual (B2)
    const bool   raim_redun_trace = ctx.knobs.raim_redun_trace; // compute r_i for the census without applying it (§7.1)
    // MDB rider on the B2 r_i (docs/record/SPEC_redundancy_census.md, MDB-INC-0): a
    // measure-only addition made after the move, reading the (w, r_i) pairs the
    // Pass-1 row walk already visits.  mdb_on is the master switch and
    // mdb_from_raim selects this seam as the feed site; both must be set.
    const bool   mdb_on        = ctx.knobs.mdb_on && ctx.knobs.mdb_from_raim;
    const double mdb_delta0    = baardaDelta0(config_.dataSnoopingCritical());
    // Data side of the constraint-aware global variance component
    // (docs/record/SPEC_prior_residual_census.md §14.2).  Also a measure-only addition made
    // after the move: it reads the same (w, v, r_i) triples the Pass-1 walk visits,
    // and nothing in this seam reads its result back.  globalOn() already requires
    // a live census, so one bool suffices here.
    const bool   s0g_on        = prires.globalOn();
    const bool   clk_mon_couple = ctx.knobs.clk_mon_couple;  // also refloat RAIM-flagged sats' clocks (opt-in)
    const bool   ura_on        = ctx.knobs.ura_on;                  // emit the per-sat URA quality channel (B1)
    const double ura_alpha     = ctx.knobs.ura_alpha;             // s0 EWMA smoothing factor (B1)
    const bool   pl_on         = ctx.knobs.pl_on;
    const int    pl_warmup     = ctx.knobs.pl_warmup;
    const bool   trace_flag_rates = ctx.knobs.trace_flag_rates;
    const bool   phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;

    // The walks below read each station's ambiguity columns through ambPool().
    // Under carry_invariant the phase-leveling list R.pl_amb is never filled, so
    // with network.raim_carry_invariant on, assembly builds R.qc_amb instead: every
    // ambiguity column present this epoch and not gauge-pinned, whichever carry
    // owns it.  (The continuous phase-datum handover also fills R.qc_amb.)  With
    // both off, R.qc_amb is empty and ambPool() returns R.pl_amb, so those runs are
    // unchanged.  Design: docs/record/SPEC_raim_pool_rehost.md.
    const bool raim_ci_on      = ctx.knobs.raim_ci_on;
    auto ambPool = [&](const StationAssembly& R) -> const std::vector<PlAmb>& {
        return R.qc_amb.empty() ? R.pl_amb : R.qc_amb;
    };

    // Elevation power of the code weights: the mapping in which both ambiguity
    // variance floors are stated (ambFloatBirthFloor).  Read once per pass.
    const double amb_elev_power_ = config_.getCodeElevationPower();
    // The drop floor in force this epoch (0 while the warm-up gate is closed), and a
    // flag set when the gate is what withholds it.  Both are resolved once per pass,
    // next to the elevation power, so the T4 and T3 sites below and the free-epoch
    // latch all read the same value.
    const double amb_drop_floor_now_ = ambFloatDropFloorNow(
        ctx.knobs.amb_drop_var_floor,
        static_cast<long long>(ctx.counters.n_loop_epochs),
        ctx.knobs.amb_drop_floor_after_ep);
    const bool   amb_drop_pre_gate_ =
        (ctx.knobs.amb_drop_var_floor > 0.0) && !(amb_drop_floor_now_ > 0.0);
    // Riders R2 and R4 (staf_on, rate_hygiene) are measure-only; the loader requires
    // network.raim for both (SPEC_t3_null_derivation §6, queue item 4).  R2 also
    // needs per-row r_i, taken from the same solve-neutral rowRedundancy read the
    // census uses (hence staf_on in the disjunct below).
    const bool staf_on      = ctx.knobs.staf_on;
    const bool rate_hygiene = ctx.knobs.rate_hygiene;
    auto&      staf_out     = traces.station_factor_trace;
    auto& raim_ci_tallies = ctx.counters.raim_ci;
    // Denominator #1 (standing invariant #4): "the seam never ran" must be
    // distinguishable from "it ran and screened nothing".
    if (raim_ci_on) ++raim_ci_tallies.epochs;
    auto& ura_sigma0_ewma = ctx.carry.ura_sigma0_ewma;

    auto& ura_ewma_updates = ctx.carry.ura_ewma_updates;
    // The stage-2 scales (1 = the a priori model).  Under network.vcf_apply the URA EWMA is fed the
    // code scale.  Only with network.vcf_apply_phase as well are the post-fit pool's statistics divided
    // by the phase scale, so that sigma0 and the T4 bar raim_k read in calibrated sigma.
    const bool   vcf_apply    = ctx.knobs.vcf_apply;
    const double vcf_unit     = ctx.knobs.vcf_apply_phase ? networkVcfApplyScale(ctx.carry.vcf, VcfKind::Phase) : 1.0;
    const double vcf_code_ura = vcf_apply ? networkVcfApplyScale(ctx.carry.vcf, VcfKind::Code) : 1.0;
    if (vcf_apply) {
        if (vcf_unit != 1.0) ++ctx.counters.vcf_pf_applied;
        if (!ctx.counters.vcf_pf_logged && vcf_unit != 1.0) {
            ctx.counters.vcf_pf_logged = true;
            log->info("Network (VCF apply): the post-fit RAIM pool (sigma0, the T4 bar) reads the "
                      "phase scale {:.4f} from TOW {:.1f}.", vcf_unit, se.time.tow);
        }
    }

    auto& n_emitted = ctx.counters.n_emitted;
    auto& fr_raim_cell = ctx.counters.fr_raim_cell;
    auto& fr_raim_sat = ctx.counters.fr_raim_sat;
    auto& fr_attrib = ctx.counters.fr_attrib;
    auto& fr_attrib_arc = ctx.counters.fr_attrib_arc;

    auto& raim_trace           = traces.raim_trace;
    auto& raim_attrib_trace    = traces.raim_attrib_trace;
    auto& events_trace         = traces.events_trace;
    auto& station_res_trace    = traces.station_res_trace;
    auto& raim_redun_out       = traces.raim_redun_trace;   // per-row r_i census (§7.1)

    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };

    // Pass 1: reconstruct each station once, form its post-fit phase residuals, and
    // record per (station, satellite) the largest v·√w (measurement-standardized),
    // pooling every phase-row value for the robust a-posteriori variance factor.
    struct AmbStat { std::string sat; int sta; double r_max; };
    std::vector<AmbStat> amb_stats;
    std::vector<double>  r_pool;
    // Prominence-attribution input, one cell per (station, satellite, signal) carried-ambiguity residual.  Collected
    // for the attribution's log or action, the flag rates, the station verdict or the earthquake response.
    const bool attrib_on   = raim_attrib_trace.is_open();       // log the decomposition
    const bool attrib_act  = config_.networkRaimAttribution();  // let it drive the refloat
    // The attribution table is also built under trace_flag_rates, so the T4 flag rate
    // can be measured on a baseline with network.trace_flag_rates as the only armed
    // knob (the documented empirical-α workflow), without raim_attribution or the
    // attribution trace.  The median polish then runs read-only (no refloat unless
    // attrib_act, no trace unless attrib_on) and feeds only the fr_attrib counter.
    // With trace_flag_rates off the output is byte-identical (B8/T4, P1-4).
    const bool need_attrib = attrib_on || attrib_act || trace_flag_rates || ctx.knobs.station_verdict
                             || ctx.knobs.station_open;
    struct Cell { int sta; std::string sat, sig; double r; };
    std::vector<Cell> cells;
    // The prior channel (network.raim_prior_channel, network/qc/RaimPriorChannel.hpp): with it
    // on, the pools below hold observation rows only (raim_pool_data_rows_only is resolved true),
    // and every carried-prior row is collected here once, against its own column, for the
    // channel's own table and isolated-arc test after the observation channel's.
    const bool prior_on = ctx.knobs.raim_prior_channel;
    RaimPriorChannelTally& prior_tally = ctx.counters.prior_channel;
    std::vector<RaimPriorRow> prior_rows;
    // Per-station factor rows (R2), collected during Pass 1 and reduced once σ̂₀
    // exists (the trim bar is k·σ̂₀, which is not known until the pool closes).
    std::vector<std::vector<StationFactorRow>> staf_rows;
    if (staf_on) staf_rows.resize(stations.size());
    ++ctx.counters.raim_pool_postfit.walks;   // one pool walk (admission tally)
    for (size_t i = 0; i < stations.size(); ++i) {
        // The pivot station is skipped only under the legacy single-pivot datum.  Under network.phase_datum_prioritized
        // or network.phase_datum_eq34 (the knob covers both) it is screened: its non-anchored arcs are in
        // R.pl_amb (anchored and pinned keys are excluded when the carry is built).
        if (est_index_of[i] < 0
            || (!phase_datum_prioritized && stations[i].is_pivot)) continue;
        const StationAssembly& R = asm_res[i];
        const std::vector<PlAmb>& pool = ambPool(R);   // pool re-host: qc_amb or pl_amb
        if (pool.empty() || R.A_s.cols() != x_s.size()) continue;
        if (raim_ci_on) {
            ++raim_ci_tallies.pool_stations;
            raim_ci_tallies.pool_cells += static_cast<long long>(pool.size());
        }
        Eigen::VectorXd x_r;
        try {
            x_r = est.reconstructStation(static_cast<std::size_t>(est_index_of[i]), x_s);
        } catch (...) { continue; }
        if (x_r.size() != R.A_r.cols()) continue;
        const Eigen::VectorXd resid = R.y - R.A_s * x_s - R.A_r * x_r;  // post-fit O − C
        Eigen::VectorXd row_r;   // per-row Baarda redundancy (B2; empty when off)
        // The census also needs r_i, without the standardization consuming it
        // (SPEC_t3_null_derivation §7.1).  Arming raim_redundancy_normalize is
        // solve-affecting (it drops rows at the floor), so a diagnostic that required it
        // could not run on a validated posture.  Computing row_r is a pure read of the
        // already-factored normal equations, so the disjunct below is solve-neutral: the
        // value is applied only where `raim_redun` itself is tested.
        if (raim_redun || raim_redun_trace || staf_on) {
            try {
                row_r = est.rowRedundancy(static_cast<std::size_t>(est_index_of[i]),
                                          R.A_s, R.A_r, R.w, shared_datum);
            } catch (...) { row_r.resize(0); }
        }
        // The station factor (R2) needs a full r_i vector.  A rowRedundancy throw
        // leaves the station unavailable this epoch (the trace writes the −1
        // sentinel, never 0).
        const bool staf_here = staf_on && row_r.size() == R.A_r.rows();
        const bool redun_trace_here = raim_redun_out.is_open();
        // --- MDB rider (docs/record/SPEC_redundancy_census.md MDB-INC-0) ------------
        // Every row this loop visits already has (w, r_i) in hand, so its minimal
        // detectable bias costs one division.  The loop below is keyed on ambiguity
        // columns, not rows, so a row touched by two carried ambiguities is visited
        // twice; the visited mask bins each row once, keeping the join against the
        // census free of duplicates.
        const bool mdb_here = mdb_on && raim_redun && row_r.size() == R.A_r.rows();
        std::vector<char> mdb_seen;
        std::optional<NetworkMdbStationFeed> mdb_feed;
        if (mdb_here) {
            mdb_seen.assign(static_cast<std::size_t>(R.A_r.rows()), 0);
            mdb_feed.emplace(ctx.carry.mdb, se.time.tow, mdb_delta0,
                             ctx.knobs.mdb_event_m, stations[i].name,
                             NetMdbSource::Raim, 0.0);
        }
        // --- constraint-aware global σ̂₀, data side (SPEC_prior_residual_census §14.2) --
        // This rider has its own visited mask, separate from the MDB one: MDB
        // requires `raim_redun`, this rider does not (without it, it uses r ≡ 1 and
        // flags the epoch), so the two row populations differ, and a shared mask
        // would give whichever rider ran second only a subset.  The mask is needed
        // for the same reason as MDB's: the loop is keyed on ambiguity columns, so a
        // row touched by two carried ambiguities would be counted twice, inflating
        // both sums while leaving their ratio plausible.
        const bool s0g_redun_here = raim_redun && row_r.size() == R.A_r.rows();
        std::vector<char> s0g_seen;
        if (s0g_on) s0g_seen.assign(static_cast<std::size_t>(R.A_r.rows()), 0);
        std::vector<char> staf_seen;   // row de-dup for R2 (column-keyed loop, as for MDB)
        if (staf_here) staf_seen.assign(static_cast<std::size_t>(R.A_r.rows()), 0);
        // Largest measurement-standardized post-fit phase residual per satellite at this
        // station (a carried ambiguity's phase rows carry +1 on its A_r column; uncombined).
        std::map<std::string, double> sat_rmax;
        // The pool's admission rule (network/assembly/RowClassify.hpp).  With the data-rows-only pool off, a row
        // enters the pool of an ambiguity column when its coefficient on the column
        // exceeds 0.5 and its kind is one raimPoolAdmitsKind declares: the observation
        // phase rows, the coupling and whitened block rows of the carried priors, and the
        // SD-EWL constraint rows.  A whitened block row is one row of L⁻¹, so it carries
        // coefficients on the ambiguity columns pushed before its own column and can clear
        // 0.5 on several of them; such a row enters the pool once per column it clears, as
        // a phase row would.  That is the population the coefficient test alone admitted
        // before the tags, stated as a rule, the prior and constraint rows included; the
        // data-rows-only pool below takes them out.
        // Every admission is
        // counted per kind (ctx.counters.raim_pool_postfit), and a row of any other kind
        // that clears 0.5 is refused and counted (0 expected).  The ZWD, ionosphere and
        // receiver-clock block rows keep their own run-end counts, now read from the tag.
        //
        // The data-rows-only pool (raimPoolAdmitsRow), on under network.raim_pool_data_rows_only and under
        // network.raim_prior_channel: a row enters a column's pool only when it is an observation phase row whose tag
        // names the column's satellite and signal, so the carried-prior and SD-EWL rows are
        // refused (and counted as refused), and every rider below (the MDB feed, the data
        // side of the global σ̂₀, the station factor, the redundancy census) sees the
        // observation rows only.  The walk then visits every row of the block, so each phase
        // row's own column can be checked against the column its coefficient clears
        // (noteOwnColumn, 0 disagreements expected).  Off, the walk visits the clearing rows only and the
        // rule is the one above.
        auto& pool_tally = ctx.counters.raim_pool_postfit;
        const bool data_rows_only = ctx.knobs.raim_pool_data_rows_only;
        std::vector<char> pool_row_seen(static_cast<std::size_t>(R.A_r.rows()), 0);
        for (const auto& pa : pool) {
            if (pa.col < 0 || pa.col >= R.A_r.cols()) continue;
            // The column's subject (its satellite and signal), read with the knob on only.
            const RowTag pa_subject =
                data_rows_only ? raimPoolColumnSubject(pa.sat, pa.signal) : RowTag{};
            double r_max = 0.0;
            for (Eigen::Index row = 0; row < R.A_r.rows(); ++row) {
                const bool clears = std::abs(R.A_r(row, pa.col)) > 0.5;
                if (!clears && !data_rows_only) continue;  // no coefficient on this ambiguity
                const RowTag& row_tag = rowTagAt(R, row);
                const ContributionKind row_kind = row_tag.kind;
                const bool admitted =
                    raimPoolAdmitsRow(row_tag, clears, pa_subject, data_rows_only);
                if (data_rows_only) {
                    // For a phase row, admitted is "its tag names this column".
                    pool_tally.noteOwnColumn(row_kind, clears, admitted);
                    if (!clears && !admitted) continue;   // not a visit of this column
                }
                const bool first = admitted && !pool_row_seen[static_cast<std::size_t>(row)];
                if (first) pool_row_seen[static_cast<std::size_t>(row)] = 1;
                pool_tally.note(row_kind, admitted, first);
                if (!admitted) continue;   // a kind the rule does not admit (0 expected when off)
                if (first) {   // the block rows' own run-end counts (once per row and walk)
                    if (row_kind == ContributionKind::BlockZwdCarry)
                        ++ctx.counters.n_raim_pool_zwd_rows;
                    else if (row_kind == ContributionKind::BlockIonoCarry)
                        ++ctx.counters.n_raim_pool_iono_rows;
                    else if (row_kind == ContributionKind::BlockRxClockCarry)
                        ++ctx.counters.n_raim_pool_rxclk_rows;
                }
                const double w = (row < R.w.size()) ? R.w(row) : 1.0;
                // MDB is fed here, ahead of the `continue` below that skips uncheckable
                // rows: a row RAIM drops from its σ̂0 pool because r_i ≤ 1e-6 is a row
                // whose MDB is +infinity, and that value is what the rider publishes.
                // Binning only the rows that survive the drop would report the network
                // as fully checkable by construction.
                // The row's class comes from its tag: an admitted
                // carried-prior row is a cpl_row, which the rider does not bin (it bins data
                // rows only), where it was filed as a phase row before the tags.
                if (mdb_here && !mdb_seen[static_cast<std::size_t>(row)]) {
                    mdb_seen[static_cast<std::size_t>(row)] = 1;
                    mdb_feed->add(pa.sat, rowClassOfKind(row_kind, w), w, row_r(row));
                }
                // The global variance component is also fed ahead of that `continue`.
                // Since E[w·v²] = r_i, an r_i ≈ 0 row contributes ~0 to both the
                // numerator and the denominator and cannot bias the ratio, whereas
                // dropping it would remove a real row from Σr_data and report the
                // pool as more redundant than it is.
                if (s0g_on && !s0g_seen[static_cast<std::size_t>(row)]) {
                    s0g_seen[static_cast<std::size_t>(row)] = 1;
                    prires.addDataRow(w, resid(row),
                                      s0g_redun_here ? row_r(row) : 1.0,
                                      /*r_is_approx=*/!s0g_redun_here);
                }
                double r = std::abs(resid(row)) * std::sqrt(std::max(0.0, w));
                // The R2 station factor is fed ahead of the same `continue`, for the
                // same reason as the global component (E[w·v²] = r_i: an r_i ≈ 0 row
                // contributes ~0 to both sums, while dropping it would overstate the
                // station's redundancy).  It has its own seen-mask because the loop is
                // keyed on ambiguity columns, so a row touched by two carried
                // ambiguities would otherwise inflate both sums (as for MDB and s0g).
                // The trim statistic is always |v|·√w; the B2 division is a pool
                // convention, not part of the §7.5 factor.
                if (staf_here && !staf_seen[static_cast<std::size_t>(row)]) {
                    staf_seen[static_cast<std::size_t>(row)] = 1;
                    staf_rows[i].push_back(
                        {w * resid(row) * resid(row), row_r(row), r});
                }
                // Redundancy census (§7.1), also written ahead of the `continue` below,
                // as for the MDB and global σ̂₀ feeds: the rows the normalization drops
                // are the ones the census exists to show, and a census of survivors
                // could not show a floor problem by construction.  One row per (sta,
                // sat, signal, row); the per-cell max discards the signal.
                if (redun_trace_here) {
                    const bool has_r = row < row_r.size();
                    const double ri  = has_r ? row_r(row) : 0.0;
                    raim_redun_out
                        << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                        << stations[i].name << ',' << pa.sat << ',' << pa.signal << ','
                        << row << ',' << fmt::format("{:.6e}", w) << ',';
                    if (has_r) raim_redun_out << fmt::format("{:.6e}", ri);
                    raim_redun_out
                        << ',' << fmt::format("{:.6e}", resid(row))
                        << ',' << fmt::format("{:.6e}", r) << ',';
                    if (has_r && ri > 0.0)
                        raim_redun_out << fmt::format("{:.6e}", r / std::sqrt(ri));
                    raim_redun_out
                        << ',' << ((has_r && ri <= kBaardaRedundancyFloor) ? 1 : 0) << '\n';
                }
                // Standardize v/(σ·√r_i) (B2), in calibrated units under network.vcf_apply_phase; an uncheckable row
                // (r_i at the floor) is excluded from the σ̂0 pool and r_max.
                const bool has_ri = row < row_r.size();
                if (!raimStandardizeRow(r, raim_redun, has_ri, has_ri ? row_r(row) : 0.0, vcf_unit)) continue;
                r_pool.push_back(r);
                if (r > r_max) r_max = r;
            }
            double& cur = sat_rmax[pa.sat];
            if (r_max > cur) cur = r_max;
            if (need_attrib) cells.push_back({static_cast<int>(i), pa.sat, pa.signal, r_max});
        }
        // The station's carried-prior rows, each once against its own column (the prior
        // channel), standardized as the pool's rows are.
        if (prior_on)
            raimPriorChannelCollect(R, static_cast<int>(i), stations[i].name, resid, row_r,
                                    raim_redun, kBaardaRedundancyFloor, se.time.tow,
                                    prior_rows, prior_tally);
        if (mdb_here) mdb_feed->finish();   // commit this station's event candidates
        for (const auto& [sat, rmax] : sat_rmax)
            amb_stats.push_back({sat, static_cast<int>(i), rmax});
    }

    // Robust a-posteriori variance factor for this epoch, network-wide (1.4826 × the
    // median of the pool).  Floored at raim_s0_floor (1.0 by default) so a clean network
    // is no more sensitive than the nominal stochastic model (σ̂0 = 1 gives the plain
    // standardized residual).  When the whole network misfits at cm level, σ̂0 rises and
    // the normalized residuals stay O(1), so RAIM flags only what stands out above the
    // ambient misfit.
    double sigma0 = 1.0;
    if (!r_pool.empty()) {
        std::nth_element(r_pool.begin(), r_pool.begin() + r_pool.size() / 2, r_pool.end());
        sigma0 = std::max(raim_s0_floor, 1.4826 * r_pool[r_pool.size() / 2]);
    }
    // Pool re-host telemetry.  With an empty pool, r_pool is empty and sigma0 keeps its
    // 1.0 initializer; σ̂0 is recorded only over epochs with a non-empty pool, so that
    // sentinel does not dilute the mean.
    if (raim_ci_on && !r_pool.empty()) {
        raim_ci_tallies.sigma0_max = std::max(raim_ci_tallies.sigma0_max, sigma0);
        raim_ci_tallies.sigma0_sum += sigma0;
        ++raim_ci_tallies.sigma0_n;
    }
    // Fold the network-wide σ̂0 into the URA EWMA (B1).  This seam runs after emission,
    // so the new scale applies to the URA emitted next epoch.  The update count feeds
    // the lift rule's "EWMA has stabilized" half, for the warm-up URA floor (RTB-7(b),
    // network/emit/SolPrep.cpp) and for the isolated-arc maturity gate below.
    if (ura_on) {
        // Under network.vcf_apply the scale folded is the calibrated code scale, not the
        // floored pool sigma0: the emitted clock's formal sigma is formed from the code law.
        const double ura_in = vcf_apply ? vcf_code_ura : sigma0;
        ura_sigma0_ewma = ura_alpha * ura_in + (1.0 - ura_alpha) * ura_sigma0_ewma;
        ++ura_ewma_updates;
        if (vcf_apply) {
            ++ctx.counters.vcf_ura_applied;
            if (!ctx.counters.vcf_ura_logged && vcf_code_ura != 1.0) {
                ctx.counters.vcf_ura_logged = true;
                log->info("Network (VCF apply): the URA EWMA is fed the code scale {:.4f} from "
                          "TOW {:.1f} (emitted unclamped).", vcf_code_ura, se.time.tow);
            }
        }
    }

    // --- Declared per-station variance factor (R2, queue item 4) ---------------
    // (SPEC_t3_null_derivation §6/§7.5.)  Measure-only: nothing below feeds any
    // denominator, gate or response.  Absorbing the factor is R1, which is held
    // because it would bury the measured per-station iono error (§7.8.2).  Runs
    // after σ̂₀ because the trim bar is k·σ̂₀.  The seam runs only on accepted
    // epochs, so the EWMA is frozen across withholds.
    if (staf_on) {
        net::StationTable& sta_rows = ctx.entities.stations;   // the station factor
        const double now_tow = se.time.tow;
        double dt = (ctx.carry.staf_prev_tow >= 0.0)
                        ? std::max(0.0, now_tow - ctx.carry.staf_prev_tow) : 0.0;
        const double alpha =
            (dt > 0.0) ? std::min(1.0, dt / std::max(1.0, ctx.knobs.staf_tau_s)) : 1.0;
        struct StafOut { int sta; double f, ewma; std::size_t n, n_trim; };
        std::vector<StafOut> outs;
        const double trim_above = raim_k * sigma0;
        for (size_t i = 0; i < staf_rows.size(); ++i) {
            if (staf_rows[i].empty()) continue;
            const double f = stationVarianceFactor(staf_rows[i], trim_above);
            std::size_t n_trim = 0;
            for (const auto& q : staf_rows[i]) if (q.r_std > trim_above) ++n_trim;
            double ewma = f;
            if (f >= 0.0) {
                const StationId sid{static_cast<int>(i)};
                double* it = net::get(sta_rows, sid, &net::StationState::staf_ewma);
                if (it == nullptr) {
                    net::put(sta_rows, sid, &net::StationState::staf_ewma) = f;   // seed
                } else {
                    *it += alpha * (f - *it);
                    ewma = *it;
                }
                ++net::put(sta_rows, sid, &net::StationState::staf_updates);
            }
            outs.push_back({static_cast<int>(i), f, ewma,
                            staf_rows[i].size(), n_trim});
        }
        if (!outs.empty()) {
            ++ctx.counters.n_staf_epochs;
            // The depart statistic: EWMA ratio to the network median of EWMAs.
            std::vector<double> ew;
            ew.reserve(net::present(sta_rows, &net::StationState::staf_ewma));
            net::forEach(sta_rows, &net::StationState::staf_ewma,
                         [&](const StationId&, double e) { ew.push_back(e); });
            const double med = std::max(1e-12, medianCopy(ew));
            for (const auto& o : outs) {
                const StationId osid{o.sta};
                const double* o_ewma = net::get(sta_rows, osid, &net::StationState::staf_ewma);
                const double ratio = o_ewma ? *o_ewma / med : 0.0;
                if (ratio > ctx.counters.staf_max_ratio)
                    ctx.counters.staf_max_ratio = ratio;
                const bool departed = net::has(sta_rows, osid, &net::StationState::staf_departed);
                // Declaration warm-up: no edge is declared before the EWMA has 10
                // updates (about 5 min at 30 s), so a new station does not trigger
                // off its seed value.
                const bool warm = net::put(sta_rows, osid, &net::StationState::staf_updates) >= 10;
                if (warm && !departed && ratio > ctx.knobs.staf_ratio) {
                    net::mark(sta_rows, osid, &net::StationState::staf_departed);
                    ++ctx.counters.n_staf_departs;
                    if (events_trace.is_open())
                        emitEvent("T3_stafactor", "depart", "", stations[o.sta].name,
                                  ratio, ctx.knobs.staf_ratio, "declare",
                                  fmt::format("ewma={:.3f};net_med={:.3f}",
                                              *o_ewma, med));
                } else if (departed && ratio < 0.8 * ctx.knobs.staf_ratio) {
                    net::unmark(sta_rows, osid, &net::StationState::staf_departed);
                    ++ctx.counters.n_staf_returns;
                    if (events_trace.is_open())
                        emitEvent("T3_stafactor", "return", "", stations[o.sta].name,
                                  ratio, 0.8 * ctx.knobs.staf_ratio, "declare",
                                  fmt::format("ewma={:.3f};net_med={:.3f}",
                                              *o_ewma, med));
                }
                if (staf_out.is_open())
                    staf_out << se.time.week << ','
                             << fmt::format("{:.3f}", now_tow) << ','
                             << stations[o.sta].name << ','
                             << fmt::format("{:.4f}", o.f) << ','
                             << fmt::format("{:.4f}", o.ewma) << ','
                             << fmt::format("{:.4f}", ratio) << ','
                             << o.n << ',' << o.n_trim << ','
                             << (net::has(sta_rows, osid, &net::StationState::staf_departed) ? 1 : 0)
                             << '\n';
            }
        }
        ctx.carry.staf_prev_tow = now_tow;
    }

    // Pass 2: normalize by σ̂0 and take the cross-station consensus per satellite.
    std::map<std::string, int> sat_flag_stations;  // satellite -> #stations whose normalized residual spiked
    struct RaimDetail { std::string sat; int sta; double s_raw, s_norm; bool spiked; };
    std::vector<RaimDetail> raim_details;           // per (station, sat); built only when tracing
    std::map<std::string, int> sat_cell_stations;  // per-sat cell count for R4 (unconditional)
    // The station-residual trace (L13): the epoch's constant cells formatted once, each row built
    // in one buffer reused across the cells and written whole.
    const bool res_trace_on = station_res_trace.is_open();
    const StationResidualTraceEpoch res_epoch =
        res_trace_on ? stationResidualTraceEpoch(se.time.week, se.time.tow, sigma0)
                     : StationResidualTraceEpoch{};
    std::string res_row;
    for (const auto& a : amb_stats) {
        const double s_norm = a.r_max / sigma0;
        const bool   spiked = (s_norm > raim_k);
        if (rate_hygiene) ++sat_cell_stations[a.sat];
        // Cell flag rate for tier T3 (B8/T3).  Under R4, a cell with s_raw exactly 0 (a carried
        // ambiguity with no phase row this epoch) is untestable: it can never flag,
        // and counting it as an opportunity deflates the reported rate (§4).
        if (trace_flag_rates) {
            if (rate_hygiene && a.r_max == 0.0) ++ctx.counters.n_t3_untestable_cells;
            else ++fr_raim_cell.opp;
            if (spiked) ++fr_raim_cell.flag;
        }
        if (res_trace_on) {   // L13: every cell (not just spikes)
            res_row.clear();
            stationResidualTraceRowAppend(res_row, res_epoch, stations[a.sta].name, a.sat,
                                          a.r_max, s_norm);
            station_res_trace.write(res_row.data(), static_cast<std::streamsize>(res_row.size()));
        }
        if (spiked) ++sat_flag_stations[a.sat];
        if (raim_trace.is_open())
            raim_details.push_back({a.sat, a.sta, a.r_max, s_norm, spiked});
    }
    std::vector<std::string> flagged;
    for (const auto& kv : sat_flag_stations)
        if (kv.second >= raim_min_sta) flagged.push_back(kv.first);
    const std::set<std::string> fset(flagged.begin(), flagged.end());
    if (raim_ci_on) raim_ci_tallies.sats_flagged += static_cast<long long>(flagged.size());
    if (trace_flag_rates) {   // B8/T3 consensus: rate of consensus among sats that spiked ≥1 station
        // Without R4 hygiene the opportunity count is conditional (only satellites that
        // spiked at some station), so implied_alpha compares a conditional rate with an
        // unconditional α (§1).  Under hygiene the opportunity is the unconditional
        // population: every satellite with cells at ≥ raim_min_sta stations this epoch
        // (the satellites structurally able to reach consensus).
        if (rate_hygiene) {
            long uncond = 0;
            for (const auto& kv : sat_cell_stations)
                if (kv.second >= raim_min_sta) ++uncond;
            fr_raim_sat.opp += uncond;
        } else {
            fr_raim_sat.opp += static_cast<long>(sat_flag_stations.size());
        }
        fr_raim_sat.flag += static_cast<long>(flagged.size());
    }

    // A consensus-flagged satellite's slip has leaked into its shared clock, which is why
    // stations without the slip spiked too.  With clk_mon_couple set, the carried clock is
    // refloated along with the ambiguity.
    if (clk_mon_couple)
        for (const auto& s : fset) clock_refloat_sats.insert(s);
    // Consensus-flagged sats have contaminated the emitted correction, so they feed the
    // retro-bump whether or not clk_mon_couple is set (P0-2).
    if (retro_feed)
        for (const auto& s : fset) retro_flag_sats.insert(s);

    // Trace the consensus context: every station of a refloated sat (to see the
    // guilty-hidden / innocent-spike pattern) plus any spiked near-miss.  Quiet
    // epochs emit nothing.  σ̂0 is logged so the all-move-together epochs (where σ̂0
    // itself spikes) are diagnosable.
    if (raim_trace.is_open()) {
        for (const auto& d : raim_details) {
            if (!(fset.count(d.sat) || d.spiked)) continue;
            raim_trace
                << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                << d.sat << ',' << stations[d.sta].name << ','
                << fmt::format("{:.3f}", d.s_raw) << ',' << fmt::format("{:.3f}", d.s_norm) << ','
                << fmt::format("{:.3f}", sigma0) << ',' << fmt::format("{:.1f}", raim_k) << ','
                << (d.spiked ? 1 : 0) << ',' << sat_flag_stations[d.sat] << ','
                << raim_min_sta << ',' << (fset.count(d.sat) ? 1 : 0) << '\n';
        }
    }

    // --- Prominence attribution + optional attribution-driven refloat -------------
    // A robust 2-way median polish of the (station × satellite) standardized-residual
    // table separates a bad satellite (whole column raised), a bad station (whole row)
    // and an isolated arc (interaction); a per-signal marginal on the polished leftover
    // flags a bad signal.  It is one pass over the residual cells already in hand, with
    // no re-solve (unlike the user-side iterative snoop).  Always logged when the
    // attribution trace is open; with network.raim_attribution on it also drives the refloat in place of the
    // per-satellite consensus (bad sat → network-wide, isolated arc → that (station,sat) only).  A bad station is not
    // refloated: its prominence goes to the station verdict and the earthquake response.
    bool attrib_acted = false;
    if (need_attrib && !cells.empty()) {
        constexpr double kAttribReportProm = 4.0;  // robust-z above which an entity is logged

        // (station × sat) table: cell = max standardized residual over that
        // station-sat's signals.
        std::map<std::pair<int, std::string>, double> cell_max;
        for (const auto& c : cells) {
            const auto key = std::make_pair(c.sta, c.sat);
            auto it = cell_max.find(key);
            if (it == cell_max.end() || c.r > it->second) cell_max[key] = c.r;
        }
        std::vector<std::tuple<int, std::string, double>> tbl;
        tbl.reserve(cell_max.size());
        for (const auto& [k, v] : cell_max) tbl.emplace_back(k.first, k.second, v);
        const MedianPolish mp = medianPolish2Way(tbl);

        // Attribution flag rate on the per-satellite median-polish column effect
        // (B8/T4, P1-4), with the criterion the acting path (bad_sats) uses: σ̂0 above
        // the within-epoch trigger and effect/σ̂0 above raim_k.  The rate is therefore
        // measurable on a clean baseline whether or not raim_attribution acts.
        if (trace_flag_rates) {
            const double trig_a = config_.networkRaimSigma0Trigger();
            for (const auto& [sat, eff] : mp.col_eff) {
                (void)sat;
                ++fr_attrib.opp;
                if (sigma0 > trig_a && sigma0 > 0.0 && eff / sigma0 > raim_k) ++fr_attrib.flag;
            }
            // Criterion rate of the arc sub-path (§9.7.10).  The satellite line above
            // requires the σ̂0 trigger, so it never flags on a clean epoch, while the
            // arc sub-path (the one that refloats isolated slips) fires at any σ̂0.
            // Without this line the summary would read "T4: N opp, 0 flag" on runs
            // where T4 refloated arcs (the §0 error class: an instrument that does not
            // record the acting sub-path).  Criterion only, before the persistence and
            // maturity gates, as the satellite line records the bad_sats criterion.
            for (std::size_t k = 0; k < mp.interaction.size(); ++k) {
                ++fr_attrib_arc.opp;
                if (sigma0 > 0.0 && mp.interaction[k] / sigma0 > raim_k)
                    ++fr_attrib_arc.flag;
            }
        }

        const auto sat_prom = robustProminence(mp.col_eff);
        const auto sta_prom = robustProminence(mp.row_eff);
        // The station verdict reads every station's prominence later in the epoch (network/qc/StationVerdict.hpp).
        // The earthquake response compares it with route A's own reading, when the final solve is the one route A read.
        if (ctx.knobs.station_verdict || ctx.knobs.station_open)
            for (const auto& [sta, pr] : sta_prom) handoff.station_prominence.emplace_back(sta, pr);

        // Signal marginal on the polished leftover (net of overall + station + sat).
        std::map<std::string, std::vector<double>> sig_left;
        for (const auto& c : cells)
            sig_left[c.sig].push_back(
                c.r - mp.overall - mp.row_eff.at(c.sta) - mp.col_eff.at(c.sat));
        std::map<std::string, double> sig_eff;
        for (auto& [sig, v] : sig_left) sig_eff[sig] = medianCopy(v);
        const auto sig_prom = robustProminence(sig_eff);

        // Isolated-arc interaction scale.
        std::vector<double> inter_abs;
        inter_abs.reserve(mp.interaction.size());
        for (double v : mp.interaction) inter_abs.push_back(std::abs(v));
        const double inter_mad = std::max(1e-9, 1.4826 * medianCopy(inter_abs));

        // Attribution-driven refloat set (scale-consistent: an effect is "bad" when it
        // stands raim_k robust baselines (σ̂0) above the additive model).  A bad
        // satellite is caught wholesale, a bad station never (see below); an isolated arc
        // counts only if its satellite was not already caught (no double attribution).
        std::set<std::string> bad_sats;
        std::set<int>         bad_stations;   // deliberately never populated; see below
        RaimIsolatedArcs      isolated;       // the isolated-arc scan, filled below
        auto&                 bad_arcs = isolated.refloat;   // the arcs T4 refloats (staged injections are appended)
        RaimPriorSelection    prior_sel;      // the prior channel's test, filled below with the key on
        if (attrib_act) {
            // Wholesale satellite refloat happens only when the network as a whole is
            // contaminated (σ̂0 above the within-epoch trigger).  At a robust-clean epoch
            // (σ̂0 ≈ 1) a high column effect is a median-polish artifact of a satellite
            // visible across a regional station cluster, not a network-wide slip;
            // refloating its carriers everywhere discards accumulated precision and
            // destabilizes the solution (a multi-hour lock-in at 305 stations).  The
            // isolated-arc path below still refloats real single slips at any σ̂0.
            if (sigma0 > config_.networkRaimSigma0Trigger())
                for (const auto& [sat, eff] : mp.col_eff)
                    if (eff / sigma0 > raim_k) bad_sats.insert(sat);
            // With clk_mon_couple set, the carried clock of an attribution-flagged
            // (network-wide) satellite is refloated too.  An isolated arc is a local slip
            // and does not implicate the shared clock, so only whole-satellite culprits
            // feed the clock refloat.
            if (clk_mon_couple)
                for (const auto& s : bad_sats) clock_refloat_sats.insert(s);
            // Whole-satellite attribution culprits have contaminated the emitted
            // correction, so they feed the retro-bump whether or not clk_mon_couple is
            // set (P0-2).  Isolated arcs are local slips that do not implicate the shared
            // per-sat correction, so they are excluded, as in the clock-refloat scoping.
            if (retro_feed)
                for (const auto& s : bad_sats) retro_flag_sats.insert(s);
            // Bad-station wholesale refloat is disabled on purpose; bad_stations stays
            // empty.  A regional cluster of stations raised by one shared satellite event
            // inflates their median-polish row effects, so this path refloated dozens of
            // unaffected stations at once, and the cascade diverged the solution.  A bad
            // station is handled by the within-epoch station exclude (σ̂0 > trigger), surfaces
            // as isolated arcs, or is named to the station verdict by its prominence
            // (network.station_verdict); a whole-station carrier wipe is not worth the mis-attribution risk.
            // Persistence gate (network.raim_arc_persist_epochs, K): an isolated arc is
            // refloated only after it trips the interaction gate on K consecutive epochs.  A
            // real slip persists as an integer step until refloated, so it trips every epoch,
            // reaches K and is refloated; a heavy-tail or model-error spike does not repeat on
            // the same arc and never reaches K.  K = 1 (default) takes the immediate path
            // below and is byte-identical.  For K > 1 the streak map is rebuilt from this
            // epoch's flagged set, so any arc not flagged now resets to 0 (absence means
            // non-consecutive), and an arc that reaches K is refloated and dropped from the
            // map (it must persist another K epochs before its next refloat, so a persistent
            // arc refloats at most once per K epochs).
            // Filter-maturity latch for the isolated-arc refloat gate (T2d).  It mirrors the
            // warm-up URA ramp: an emitted-epoch horizon and a σ̂0-EWMA update count, the
            // count waived when the EWMA is structurally unavailable.  Isolated arcs drive a
            // self-sustaining warm-up churn, so they are suppressed until the filter has
            // settled.  With the gate off, raim_mature is forced true and the output is
            // byte-identical.  Whole-sat bad_sats (network-wide contamination) are never
            // gated.  The update-count term applies only with emit_ura, raim and phase_leveling all
            // on (the test of the RTB-6 sentinel and of the URA-ramp lift rule); otherwise the horizon
            // alone decides.  Without emit_ura the EWMA is never updated.  On the re-hosted pool
            // without phase_leveling (raim_ci_on) it is updated, and the count is waived all the same.
            const bool raim_mature = !raim_maturity_gate || networkWarmupRampLifted(
                static_cast<long long>(n_emitted), raim_maturity_epochs, pl_warmup,
                static_cast<long long>(ura_ewma_updates), ura_on && raim_on && pl_on);
            // The two gates run in raimSelectIsolatedArcs (maturity first, then persistence);
            // a flag it holds for want of maturity is counted and written as an event below.
            isolated = raimSelectIsolatedArcs(
                tbl, mp.interaction, sigma0, raim_k, bad_sats, raim_mature, raim_arc_persist,
                [&](int sta, const std::string& sat) {
                    const int* it = net::getLos(ctx.entities.los, sta, sat,
                                                &net::LosState::arc_spike_streak);
                    return it != nullptr ? *it : 0;
                });
            if (raim_arc_persist > 1)
                net::assignLos(entities, &net::LosState::arc_spike_streak, isolated.next_streak);
            n_arc_refloat_epoch += static_cast<int>(bad_arcs.size());  // heartbeat churn metric (T2d)
            if (raim_maturity_gate)
                networkRaimMaturityGateNote(run, ep, isolated, raim_mature, sigma0);
            // The prior channel's test: its table of carried-prior rows (one cell per station
            // and own-column subject), its own robust scale, the same isolated-arc bar and the
            // same maturity verdict; the satellites caught wholesale above are not flagged
            // again, and an arc refloated above is not refloated twice.  Its responses run
            // after the observation channel's, at the end of this block.
            if (prior_on) {
                prior_sel = raimPriorChannelSelect(prior_rows, raim_s0_floor, raim_k, bad_sats,
                                                   bad_arcs, raim_mature);
                // With the wet delay's event response armed, a flag on its own block row takes that response (an
                // erase, or an added sigma with network.zwd_event_inflate_m), not the unwired count.
                if (ctx.knobs.zwd_event_on) raimPriorWireZwd(prior_sel, prior_rows);
                raimPriorChannelNoteSelection(prior_sel, !prior_rows.empty(), prior_tally);
                n_arc_refloat_epoch += static_cast<int>(prior_sel.arcs.size());
            }
        }

        if (attrib_on) {
            std::map<std::string, int> sat_n, sig_n;
            std::map<int, int> sta_n;
            for (const auto& c : cells) { ++sat_n[c.sat]; ++sig_n[c.sig]; ++sta_n[c.sta]; }
            auto emit = [&](const char* dim, const std::string& entity, double effect,
                            double prom, int n, int acted) {
                raim_attrib_trace
                    << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                    << dim << ',' << entity << ','
                    << fmt::format("{:.4f}", effect) << ',' << fmt::format("{:.2f}", prom) << ','
                    << n << ',' << fmt::format("{:.4f}", mp.overall) << ','
                    << fmt::format("{:.3f}", sigma0) << ',' << acted << '\n';
            };
            for (const auto& [sat, pr] : sat_prom)
                if (pr > kAttribReportProm)
                    emit("SAT", sat, mp.col_eff.at(sat), pr, sat_n[sat],
                         (attrib_act ? bad_sats.count(sat) : fset.count(sat)) ? 1 : 0);
            for (const auto& [sta, pr] : sta_prom)
                if (pr > kAttribReportProm)
                    emit("STA", stations[sta].name, mp.row_eff.at(sta), pr, sta_n[sta],
                         (attrib_act && bad_stations.count(sta)) ? 1 : 0);
            for (const auto& [sig, pr] : sig_prom)
                if (pr > kAttribReportProm)
                    emit("SIG", sig, sig_eff.at(sig), pr, sig_n[sig], 0);
            std::vector<std::size_t> order(mp.interaction.size());
            for (std::size_t k = 0; k < order.size(); ++k) order[k] = k;
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                return std::abs(mp.interaction[a]) > std::abs(mp.interaction[b]);
            });
            int arc_logged = 0;
            for (std::size_t k : order) {
                const double pr = std::abs(mp.interaction[k]) / inter_mad;
                if (pr <= kAttribReportProm || arc_logged >= 20) break;
                const int sta = std::get<0>(tbl[k]);
                const std::string& sat = std::get<1>(tbl[k]);
                // An arc reads acted when T4 refloated it, or refloated its satellite: an arc
                // over the bar that the maturity or the persistence gate held reads 0.
                const int acted = attrib_act
                    ? ((isolated.refloats(sta, sat) || bad_sats.count(sat)
                        || bad_stations.count(sta)) ? 1 : 0)
                    : (fset.count(sat) ? 1 : 0);
                emit("ARC", stations[sta].name + "/" + sat, mp.interaction[k], pr, 1, acted);
                ++arc_logged;
            }
            // The prior channel's cells (dim PCELL), as the ARC rows: the most prominent
            // interactions of its own table, with its own overall effect and scale.
            if (prior_on && !prior_sel.cells.empty()) {
                std::vector<double> p_abs;
                p_abs.reserve(prior_sel.interaction.size());
                for (double v : prior_sel.interaction) p_abs.push_back(std::abs(v));
                const double p_mad = std::max(1e-9, 1.4826 * medianCopy(p_abs));
                std::vector<std::size_t> p_order(prior_sel.interaction.size());
                for (std::size_t k = 0; k < p_order.size(); ++k) p_order[k] = k;
                std::sort(p_order.begin(), p_order.end(), [&](std::size_t a, std::size_t b) {
                    return std::abs(prior_sel.interaction[a]) > std::abs(prior_sel.interaction[b]);
                });
                int p_logged = 0;
                for (std::size_t k : p_order) {
                    const double pr = std::abs(prior_sel.interaction[k]) / p_mad;
                    if (pr <= kAttribReportProm || p_logged >= 20) break;
                    const int sta = std::get<0>(prior_sel.cells[k]);
                    const std::string& label = std::get<1>(prior_sel.cells[k]);
                    raim_attrib_trace
                        << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                        << "PCELL," << stations[sta].name << '/' << label << ','
                        << fmt::format("{:.4f}", prior_sel.interaction[k]) << ','
                        << fmt::format("{:.2f}", pr) << ",1,"
                        << fmt::format("{:.4f}", prior_sel.overall) << ','
                        << fmt::format("{:.3f}", prior_sel.scale) << ','
                        << (prior_sel.acted(sta, label) ? 1 : 0) << '\n';
                    ++p_logged;
                }
            }
        }

        // Execute the attribution-driven refloat (whole satellite or single arc, never a whole station).  Erasing
        // the carried ambiguity (net::ArcState::amb), or dropping it to its birth variance on the float vehicle,
        // and marking it pending-reseed is the same one-shot refloat the consensus path uses.
        // Event harness: a staged arc_erase runs the T4 path.  It is appended to bad_arcs, so the injected erase
        // and a real attribution execute the same code (the ambiguity, the iono and phase-colour carries, the wet
        // delay's event response, the pending-reseed mark); only its event row marks it
        // as injected.  It also opens the block on an epoch whose σ̂₀ never tripped,
        // which is what the harness is for.
        bool inject_arc_act = false;
        auto joinSet = [](const std::set<std::string>& v) {
            std::string o;
            for (const auto& x : v) o += (o.empty() ? "" : ";") + x;
            return o;
        };
        // Diagnostic sub-knob for Study 1 (docs/record/SPEC_event_harness.md SS9):
        // (station idx, sat) -> the injected mode.  Consulted only for arcs this
        // injector staged; a real attribution's arcs are absent from the map and
        // take the production path unchanged.
        std::map<std::pair<int, std::string>, std::string> inject_arc_mode;
        /// Band scope per injected arc (empty set => every signal, production).
        std::map<std::pair<int, std::string>, std::set<std::string>> inject_arc_sigs;
        std::vector<const InjectArcErase*> inject_arc_staged;
        if (ctx.inject.armed && !ctx.inject.arc_erase_now.empty()) {
            bool any_erase_mode = false;
            for (const auto& d : ctx.inject.arc_erase_now) {
                if (!d.isErase()) continue;   // free_epoch is the PASS-A drain's
                any_erase_mode = true;
                for (size_t i = 0; i < stations.size(); ++i)
                    if (stations[i].name == d.station && present[i]
                        && est_index_of[i] >= 0
                        && (phase_datum_prioritized || !stations[i].is_pivot)) {
                        bad_arcs.emplace_back(static_cast<int>(i), d.sat);
                        inject_arc_mode[{ static_cast<int>(i), d.sat }] = d.mode;
                        inject_arc_sigs[{ static_cast<int>(i), d.sat }] = d.signals;
                        inject_arc_staged.push_back(&d);
                        inject_arc_act = true;
                    }
            }
            if (any_erase_mode && !inject_arc_act)
                log->error("Network (fault inject): TOW {:.1f} arc_erase found no "
                           "eligible (station, satellite) — the station is absent, "
                           "un-indexed, or the legacy pivot.  The event will be "
                           "reported as NEVER FIRED at run-end.", se.time.tow);
        }
        // The arc response, shared by the observation channel's flags (drop cause t4_attrib) and the prior channel's
        // line-of-sight flags (drop cause t4_prior): the carried ambiguities of the satellite at the station, their
        // line of sight's slant-ionosphere and phase-colour carries and, for a per-arc call, the station's
        // carried wet delay (its event response).  Returns the ambiguities it reached.
        auto refloat_sat_at = [&](int i, const std::string& sat, bool statistical_arc,
                                  const char* drop_cause) -> int {
            int n = 0;
            // Study-1 sub-knob: production defaults unless this arc was
            // staged by the injector with a diagnostic mode.  Every flag
            // below is `true` on the production path, so an unarmed run
            // executes the same path as without the sub-knob.
            bool inj_reseed = true;
            const std::set<std::string>* inj_sigs = nullptr;
            if (!inject_arc_mode.empty()) {
                const auto mit = inject_arc_mode.find({ i, sat });
                if (mit != inject_arc_mode.end()) {
                    inj_reseed = (mit->second != "erase_no_reseed");
                    const auto sit = inject_arc_sigs.find({ i, sat });
                    if (sit != inject_arc_sigs.end() && !sit->second.empty())
                        inj_sigs = &sit->second;
                }
            }
            for (const auto& pa : ambPool(asm_res[i]))
                if (pa.sat == sat
                    && !(inj_sigs && inj_sigs->count(pa.signal) == 0)) {
                    {
                        // With pd_held_basis armed (network.phase_datum_held_basis), a T4 attribution flag
                        // stamps the arc, so an election within network.phase_anchor_flag_quiet_ep
                        // epochs refuses it the S-basis.  The holder of a basis is never stamped here:
                        // its column is pinned, and the pool holds no pinned column.
                        // The stamp is set here, at the flag, not at the
                        // response: the two are different edges.
                        if (ctx.knobs.pd_held_basis)
                            net::putAmbFlagEp(entities, static_cast<int>(i), pa.amb_key) =
                                static_cast<long long>(ctx.counters.n_loop_epochs);
                        // The producer AR search's suspect-corner mask: a
                        // T4 drop or erase stamps the corner.  This site runs after the
                        // epoch's search, so the stamp is the next epoch's, the first
                        // search that can act on it.
                        if (ctx.knobs.ar_suspect_epochs > 0)
                            arSuspectNote(ctx.carry.ar_suspect, static_cast<int>(i), pa.sat,
                                          arSuspectPostSearchEpoch(static_cast<long long>(
                                              ctx.counters.n_loop_epochs)),
                                          kArSuspectRaim, &ctx.counters.netar_suspect);
                        const auto lane_lk = std::make_tuple(i, pa.sat, pa.signal);
                        const auto lane_lit = net::getArc(ctx.entities.arcs, lane_lk, &net::ArcState::amb);
                        if (lane_lit != nullptr) {
                            // The entry is recorded before the erase: this is the
                            // class the float vehicle replaces with a bounded drop,
                            // and its variance before the event exists only here.
                            // Under the float_kf vehicle this is a bounded drop, not
                            // an erase.  An erase removes all
                            // information about the column; the anchor's w = 1e10 pin
                            // holds the phase bias, so the only shared parameter left
                            // to absorb the opened direction is the clock (R10
                            // attributed 88 % of a run's unsignalled satellite-clock
                            // steps at dt = 0 to this event).  A drop bounds what can
                            // move and keeps value_abs and the arc's identity (birth
                            // stamps, var_first, n_folds), so the next epoch
                            // re-couples against a stated prior instead of a first
                            // sighting.
                            if (ctx.knobs.amb_float_kf) {
                                // The drop is taken at both floors, each mapped at the pool entry's
                                // elevation, as the birth stash maps its floor.  The entry carries one
                                // only with network.amb_float_birth_var_m2 armed, and never in qc_amb;
                                // without it a floor is taken at zenith.  Both floors are 0 by
                                // default, so this matters only on a run that arms a floor.
                                const double e_pa = pa.elev_deg;
                                const auto o_t4 = ambFloatDropFloored(
                                    (*lane_lit),
                                    ambFloatBirthFloor(ctx.knobs.amb_birth_var_floor,
                                                       e_pa, amb_elev_power_),
                                    ambFloatBirthFloor(amb_drop_floor_now_,
                                                       e_pa, amb_elev_power_),
                                    se.time.week * 604800.0 + se.time.tow,
                                    static_cast<long long>(
                                        ctx.counters.n_loop_epochs),
                                    ctx.knobs.amb_drop_decouple_always);
                                if (o_t4.decoupled_idem)
                                    ++ctx.counters.n_amb_drop_decoupled_idem;
                                if (o_t4.from_drop_floor)
                                    ++ctx.counters.n_amb_drop_floored;
                                if (amb_drop_pre_gate_)
                                    ++ctx.counters.n_amb_drop_pre_gate;
                                // A drop that changed the prior (its
                                // variance moved, or the idempotent branch cleared the
                                // regression and the block row); a re-drop that changed
                                // nothing is not a response of this site.
                                if (o_t4.acted || o_t4.decoupled_idem)
                                    prmRespond(ctx.counters.prm_resp,
                                               ResponseSite::AmbRaimDrop);
                                ambStateNoteDrop(ctx, se.time.week, se.time.tow,
                                                 stations[i].name, pa.sat, pa.signal,
                                                 (*lane_lit), drop_cause);
                                ++ctx.counters.n_amb_drop;
                                ++ctx.counters.n_amb_drop_t4;
                            } else {
                            ambStateNoteErase(ctx, se.time.week, se.time.tow,
                                              stations[i].name, pa.sat, pa.signal,
                                              (*lane_lit), drop_cause);
                            net::dropArc(entities.arcs, lane_lk, &net::ArcState::amb);
                            prmRespond(ctx.counters.prm_resp,
                                       ResponseSite::AmbRaimErase);
                            }
                            ++ctx.counters.n_cr_raim_attrib;   // census (C): T4 attribution refloat
                        }
                    }
                    // Iono in the carried block (network.carry_iono_in_block,
                    // I-in-block): a T4 refloat means the arc's level is not trusted, and its
                    // wired response under invariant #1 (the consensus path below has none) erases
                    // the LOS's carried iono with it.  The T4 statistic reads level
                    // error and carried-iono error as a sum, so an arc whose level is
                    // no longer trusted cannot vouch for the iono estimated jointly
                    // with it.  Erasing here makes the LOS re-draw both from data (its
                    // next harvest re-creates the entry with a fresh birth_s).
                    if (ctx.knobs.iono_blk &&
                        net::dropLos(entities.los, i, pa.sat, &net::LosState::iono_blk)) {
                        ++ctx.counters.n_iono_blk_erased_t4;
                        prmRespond(ctx.counters.prm_resp,
                                   ResponseSite::IonoRaimErase);
                    }
                    // The line of sight's phase-colour entry with them.  The
                    // T4 statistic reads its error in the same sum, so a level that is
                    // no longer trusted cannot vouch for it either; it re-starts from
                    // its birth prior next epoch.
                    if (ctx.knobs.pc_on
                        && net::dropLos(entities.los, i, pa.sat, &net::LosState::pc)) {
                        ++ctx.counters.n_pc_erase_raim;
                        prmRespond(ctx.counters.prm_resp,
                                   ResponseSite::PcRaimErase);
                    }
                    // The receiver clock in the carried block (RX-CLK-in-block) has no
                    // T4 edge here, by a triaged decision rather than an omission.
                    // Invariant #1 requires a wired event response for every stiff
                    // time-linked quantity; this one's is the jump gate at the
                    // harvest, not the arc refloat.  A T4 refloat is a per-(station,
                    // satellite) arc event, while the receiver clock is station-wide
                    // and re-determined every epoch by every code and phase row of the
                    // station; erasing it on any one arc's refloat would erase the
                    // carry on most station-epochs of a slipped bed and leave the
                    // channel effectively unarmed.  A real clock displacement caused
                    // by a refloat appears as a one-step prediction innovation and is
                    // caught by network.carry_rx_clock_jump_k.
                    // Under carry_invariant this mark is bookkeeping, not the actuator:
                    // the producer forms every innovation against the linearization
                    // point and never writes the solution back, so moving x_lin leaves
                    // the reduced shared RHS b_red = u_s − N_sr N_rr⁻¹ u_r
                    // algebraically unchanged (SPEC_deweight_release_hygiene §7.2).  It
                    // is kept because it is the actuator on phase-leveling runs.
                    if (inj_reseed) {
                        markPendingReseed(stations[i].params, pa.amb_key);
                    }
                    ++n;
                }
            // The station's carried wet delay on the float vehicle's in-block route.  A
            // per-arc attribution says this station's solve held a misfit the estimate did not
            // explain, and the wet delay was estimated jointly with it, so the carried entry
            // cannot vouch for itself: it is erased, and the next epoch's column folds no prior (the harvest
            // re-creates the entry), or, with network.zwd_event_inflate_m positive, kept with that sigma added.
            // Once per flagged arc, whether or not the station's pool held an ambiguity of the satellite: the misfit
            // is the station's either way.  Per arc only: a satellite-wide call (a bad satellite refloated at every
            // station) is a satellite fault, and answering it with every tracking station's wet delay would be a
            // network-wide decoupling.  This site runs after the
            // harvest, so the next epoch is the first fold that can act on it.
            if (statistical_arc && ctx.knobs.zwd_event_on
                && zwdEventRespond(entities.stations, i, ZwdEdgeCause::RaimArc,
                                   TimeUtils::continuousGpsSeconds(se.time),
                                   ctx.knobs.zwd_event_inflate_m, ctx.counters, sat, drop_cause)) {
                ++ctx.counters.n_zwd_event_drop_raim;
                prmRespond(ctx.counters.prm_resp, ResponseSite::ZwdRaimErase);
                const bool kept = ctx.knobs.zwd_event_inflate_m > 0.0;
                traces.emitEvent(se.time, "ZWD", "raim_attribution", sat, stations[i].name,
                                 std::nullopt, std::nullopt, kept ? "inflate" : "erase",
                                 kept ? fmt::format("kept;sigma_added_m={:.3f}", ctx.knobs.zwd_event_inflate_m)
                                      : std::string("no_prior_next_epoch"));
            }
            return n;
        };
        if ((attrib_act || inject_arc_act)
            && (!bad_sats.empty() || !bad_stations.empty() || !bad_arcs.empty())) {
            int n_ref = 0;
            for (const auto& sat : bad_sats)
                for (size_t i = 0; i < stations.size(); ++i)
                    if (present[i] && est_index_of[i] >= 0
                        && (phase_datum_prioritized || !stations[i].is_pivot))
                        n_ref += refloat_sat_at(static_cast<int>(i), sat,
                                                /*statistical_arc=*/false,
                                                AmbDropCause::kT4Attrib);
            // (bad_stations is intentionally empty: the whole-station refloat path is
            //  disabled to avoid mass refloats from regional mis-attribution.)
            for (const auto& [sta, sat] : bad_arcs)
                n_ref += refloat_sat_at(sta, sat, /*statistical_arc=*/true,
                                        AmbDropCause::kT4Attrib);
            if (inject_arc_act) {
                // The injected pairs are the tail of bad_arcs (appended above).
                const std::size_t n_inj = inject_arc_staged.size();
                std::string modes;
                for (const InjectArcErase* d : inject_arc_staged) {
                    traces.emitEvent(se.time, "INJECT", "arc_erase", d->sat, d->station,
                                     std::nullopt, std::nullopt, "injected",
                                     fmt::format("t4_path;mode={};bands={};sigma0={:.3f};chords={}",
                                                 d->mode,
                                                 d->signals.empty() ? std::string("all")
                                                                    : joinSet(d->signals),
                                                 sigma0, n_ref));
                    ctx.inject.arc_erase_mode_acted[d->mode] += n_ref;
                    modes += (modes.empty() ? "" : ",") + d->mode;
                    const std::size_t k = d->ev_index;
                    if (k < ctx.inject.events.size() && !ctx.inject.onset_logged[k]) {
                        ++ctx.inject.n_applied[k];
                        ctx.inject.onset_logged[k] = true;
                        ++ctx.inject.fired_by_kind["arc_erase"];
                    }
                }
                ctx.inject.n_arc_erase_acted += n_ref;
                log->warn("Network (fault inject): TOW {:.1f} injected T4 erase on {} "
                          "arc(s) [mode={}] refloated {} carried chord(s) through the "
                          "ATTRIBUTION path (sigma0={:.3f}).",
                          se.time.tow, n_inj, modes, n_ref, sigma0);
            }
            attrib_acted = true;
            if (raim_ci_on) raim_ci_tallies.arcs_flagged += static_cast<long long>(bad_arcs.size());

            std::string detail;
            for (const auto& s : bad_sats)
                detail += (detail.empty() ? "" : ",") + std::string("sat:") + s;
            for (int s : bad_stations)
                detail += (detail.empty() ? "" : ",") + std::string("sta:") + stations[s].name;
            if (!bad_arcs.empty())
                detail += fmt::format("{}{} arc", detail.empty() ? "" : ",", bad_arcs.size());
            log->info("Network[RAIM-attrib]: TOW {:.1f} refloated {} carried ambiguity(ies) — "
                      "{} bad sat(s), {} bad station(s), {} isolated arc(s) "
                      "(σ̂0={:.2f}, gate {:.1f}) [{}]",
                      se.time.tow, n_ref, bad_sats.size(), bad_stations.size(),
                      bad_arcs.size(), sigma0, raim_k, detail);
            // One T4 event per acted entity (SAT with its column prominence; ARC keyed by
            // station).  The full per-entity attribution (including arc prominence) is in
            // network_raim_attrib.csv; only the refloated entities are logged here.
            if (events_trace.is_open()) {
                const std::string sd = fmt::format("sigma0={:.2f}", sigma0);
                for (const auto& s : bad_sats)
                    emitEvent("T4_attrib", "attrib_sat", s, "",
                              sat_prom.count(s) ? std::optional<double>(sat_prom.at(s))
                                                : std::nullopt,
                              raim_k, "refloat", sd);
                for (const auto& [sta, sat] : bad_arcs)
                    emitEvent("T4_attrib", "attrib_arc", sat, stations[sta].name,
                              std::nullopt, raim_k, "refloat", sd);
            }
        }

        // The prior channel's responses (network.raim_prior_channel), after the observation
        // channel's.  A line-of-sight flag takes the arc response above under the cause
        // t4_prior.  A receiver code-bias flag erases that carried code bias, the reset the
        // harvest's step test takes (reset, not repair: this epoch folded the suspect prior,
        // so the next harvest re-seeds the column from a solve without it); it is counted in
        // the channel's tally and written as an event, and is not a row of the
        // parameter-response table (a new site would change every run's manifest).  A flag on
        // an unwired subject, and one the maturity gate held, are written and change nothing.
        // One T4_prior event per flag, with the flag statistic (interaction over the channel's
        // scale), the bar, and the cell's row in the detail.
        if (prior_on && !prior_sel.cells.empty()) {
            const auto detail_of = [&](std::size_t c) {
                return raimPriorEventDetail(prior_rows[prior_sel.cell_row[c]], prior_sel.scale);
            };
            const auto prior_event = [&](const char* event, std::size_t c, const char* action,
                                         const std::string& extra) {
                if (!events_trace.is_open()) return;
                const RaimPriorRow& r = prior_rows[prior_sel.cell_row[c]];
                emitEvent("T4_prior", event, r.subject.sat, stations[r.station].name,
                          prior_sel.flagStatistic(c), raim_k, action, detail_of(c) + extra);
            };
            int n_ref_prior = 0;
            for (std::size_t a = 0; a < prior_sel.arcs.size(); ++a) {
                const auto& [sta, sat] = prior_sel.arcs[a];
                const int n = refloat_sat_at(sta, sat, /*statistical_arc=*/true,
                                             AmbDropCause::kT4Prior);
                n_ref_prior += n;
                ++prior_tally.arcs;
                prior_tally.arcs_ambiguities += n;
                if (n == 0) ++prior_tally.arcs_empty;
                prior_event("prior_arc", prior_sel.arc_cells[a], "refloat",
                            fmt::format(";ambiguities={}", n));
            }
            for (std::size_t c : prior_sel.arcs_both)
                prior_event("prior_arc", c, "obs_refloat", "");
            int n_rxcb_reset = 0;
            for (std::size_t c : prior_sel.rxcb) {
                const RaimPriorRow& r = prior_rows[prior_sel.cell_row[c]];
                const bool erased =
                    net::drop(entities.stations, StationId{r.station}, &net::StationState::signals,
                              r.subject.cb_key, &net::StationSignalState::rx_cb) > 0;
                if (erased) {
                    ++prior_tally.rxcb_resets;
                    ++n_rxcb_reset;
                } else {
                    ++prior_tally.rxcb_no_entry;
                }
                prior_event("prior_rxcb", c, erased ? "reset" : "no_entry",
                            ";key=" + r.subject.cb_key);
            }
            // A flag on the station wet delay's own block row (only with its event response armed) takes the
            // response of a RAIM per-arc attribution: the carried wet delay is erased, so the next epoch's column
            // folds no prior, or, with network.zwd_event_inflate_m positive, it is kept with that sigma added.
            for (std::size_t c : prior_sel.zwd) {
                const RaimPriorRow& r = prior_rows[prior_sel.cell_row[c]];
                const bool erased =
                    zwdEventRespond(entities.stations, r.station, ZwdEdgeCause::RaimPrior,
                                    TimeUtils::continuousGpsSeconds(se.time), ctx.knobs.zwd_event_inflate_m,
                                    ctx.counters);
                if (erased) {
                    ++prior_tally.zwd_erases;
                    ++ctx.counters.n_zwd_event_drop_prior;
                    prmRespond(ctx.counters.prm_resp, ResponseSite::ZwdRaimErase);
                    const bool kept = ctx.knobs.zwd_event_inflate_m > 0.0;
                    traces.emitEvent(se.time, "ZWD", "raim_prior", std::string(),
                                     stations[r.station].name, std::nullopt, std::nullopt,
                                     kept ? "inflate" : "erase",
                                     kept ? fmt::format("kept;sigma_added_m={:.3f}", ctx.knobs.zwd_event_inflate_m)
                                          : std::string("no_prior_next_epoch"));
                } else {
                    ++prior_tally.zwd_no_entry;
                }
                prior_event("prior_zwd", c, erased ? (ctx.knobs.zwd_event_inflate_m > 0.0 ? "inflate" : "erase")
                                                   : "no_entry", "");
            }
            for (std::size_t c : prior_sel.unwired)
                prior_event("prior_unwired", c, "none", "");
            for (std::size_t c : prior_sel.held_cells)
                prior_event("prior_held", c, "hold", "");
            if (!prior_sel.arcs.empty() || !prior_sel.rxcb.empty() || !prior_sel.unwired.empty())
                log->info("Network[RAIM-prior]: TOW {:.1f} {} line-of-sight flag(s) refloated {} "
                          "carried ambiguity(ies), {} more on arcs T4 refloated, {} receiver "
                          "code-bias reset(s) of {} flag(s), {} unwired flag(s), {} held "
                          "(scale {:.2f}, gate {:.1f})",
                          se.time.tow, prior_sel.arcs.size(), n_ref_prior,
                          prior_sel.arcs_both.size(), n_rxcb_reset, prior_sel.rxcb.size(),
                          prior_sel.unwired.size(), prior_sel.isolated.held.size(),
                          prior_sel.scale, raim_k);
        }
    }

    // --- "So bad" within-epoch adaptation trigger (detection + log) ---------------
    // When σ̂0 exceeds the trigger, the joint solve is contaminated enough that emitting
    // it would be wrong.  The within-epoch adaptation (network.raim_within_epoch) drops
    // the dominant culprit(s) and re-solves the epoch (a beginEpoch replay of the scatter
    // minus the culprit) in the solve glue, before this seam runs, and only on carry_warm
    // epochs.  This block fires when this seam's σ̂0 still exceeds the trigger: it logs a
    // warning and a T2 event, and the epoch is emitted anyway.  It is not carry_warm-gated,
    // so it also fires on epochs where no adaptation ran.
    if (config_.networkRaimWithinEpoch() && sigma0 > config_.networkRaimSigma0Trigger()) {
        log->warn("Network[RAIM within-epoch]: TOW {:.1f} σ̂0={:.2f} STILL > trigger {:.2f} after "
                  "adaptation — residual contamination the culprit-drop could not isolate "
                  "(emitted anyway; inspect network_raim_attrib.csv).",
                  se.time.tow, sigma0, config_.networkRaimSigma0Trigger());
        emitEvent("T2_within_epoch", "emitted_contaminated", "", "", sigma0,
                  config_.networkRaimSigma0Trigger(), "emit_anyway", "");
    }

    // Per-satellite consensus refloat, only when attribution is not driving the action.
    if (!attrib_act && !flagged.empty()) {
        int n_refloat = 0;
        for (size_t i = 0; i < stations.size(); ++i) {
            if (est_index_of[i] < 0
                || (!phase_datum_prioritized && stations[i].is_pivot)) continue;
            for (const auto& pa : ambPool(asm_res[i]))
                if (fset.count(pa.sat)) {
                    // Remove the contaminated carry outright (under float_kf, the
                    // bounded drop; see the attribution site).  The harvest has just
                    // re-stashed this ambiguity's contaminated value as its carried entry
                    // (net::ArcState::amb); erasing it means the next epoch finds no prior to
                    // inject, and the ambiguity refloats
                    // from data without depending on the deferred pending-reseed skip
                    // path.  The mark is also set (redundant; cleared by the next stash).
                    {
                        // Flag stamp; see the attribution site.
                        if (ctx.knobs.pd_held_basis)
                            net::putAmbFlagEp(entities, static_cast<int>(i), pa.amb_key) =
                                static_cast<long long>(ctx.counters.n_loop_epochs);
                        // Suspect-corner stamp, the next epoch's; see the
                        // attribution site.
                        if (ctx.knobs.ar_suspect_epochs > 0)
                            arSuspectNote(ctx.carry.ar_suspect, static_cast<int>(i), pa.sat,
                                          arSuspectPostSearchEpoch(static_cast<long long>(
                                              ctx.counters.n_loop_epochs)),
                                          kArSuspectRaim, &ctx.counters.netar_suspect);
                        const auto lane_lk =
                            std::make_tuple(static_cast<int>(i), pa.sat, pa.signal);
                        const auto lane_lit = net::getArc(ctx.entities.arcs, lane_lk, &net::ArcState::amb);
                        if (lane_lit != nullptr) {
                            // Entry record and bounded drop;
                            // see the attribution site.
                            if (ctx.knobs.amb_float_kf) {
                                // Elevation-mapped floors; see the attribution site.
                                const double e_pa = pa.elev_deg;
                                const auto o_t3 = ambFloatDropFloored(
                                    (*lane_lit),
                                    ambFloatBirthFloor(ctx.knobs.amb_birth_var_floor,
                                                       e_pa, amb_elev_power_),
                                    ambFloatBirthFloor(amb_drop_floor_now_,
                                                       e_pa, amb_elev_power_),
                                    se.time.week * 604800.0 + se.time.tow,
                                    static_cast<long long>(
                                        ctx.counters.n_loop_epochs),
                                    ctx.knobs.amb_drop_decouple_always);
                                if (o_t3.decoupled_idem)
                                    ++ctx.counters.n_amb_drop_decoupled_idem;
                                if (o_t3.from_drop_floor)
                                    ++ctx.counters.n_amb_drop_floored;
                                if (amb_drop_pre_gate_)
                                    ++ctx.counters.n_amb_drop_pre_gate;
                                // A drop that changed the prior; see
                                // the attribution site.
                                if (o_t3.acted || o_t3.decoupled_idem)
                                    prmRespond(ctx.counters.prm_resp,
                                               ResponseSite::AmbRaimDrop);
                                ambStateNoteDrop(ctx, se.time.week, se.time.tow,
                                                 stations[i].name, pa.sat, pa.signal,
                                                 (*lane_lit),
                                                 AmbDropCause::kT3Consensus);
                                ++ctx.counters.n_amb_drop;
                                ++ctx.counters.n_amb_drop_t3;
                            } else {
                            ambStateNoteErase(ctx, se.time.week, se.time.tow,
                                              stations[i].name, pa.sat, pa.signal,
                                              (*lane_lit), "t3_consensus");
                            net::dropArc(entities.arcs, lane_lk, &net::ArcState::amb);
                            prmRespond(ctx.counters.prm_resp,
                                       ResponseSite::AmbRaimErase);
                            }
                            ++ctx.counters.n_cr_raim_consensus;   // census (C): T3 consensus refloat
                        }
                    }
                    // Bookkeeping under carry_invariant (see refloat_sat_at above).
                    markPendingReseed(stations[i].params, pa.amb_key);
                    ++n_refloat;
                }
        }
        std::string flist;
        for (size_t e = 0; e < flagged.size(); ++e) { if (e) flist += ","; flist += flagged[e]; }
        log->info("Network[RAIM]: TOW {:.1f} refloated {} carried ambiguity(ies) on {} "
                  "satellite(s) [{}] — normalized post-fit residual > {:.1f} at >= {} "
                  "stations (σ̂0={:.2f}; a pre-processor-missed slip leaked into the shared "
                  "clock, caught by network redundancy).",
                  se.time.tow, n_refloat, flagged.size(), flist, raim_k, raim_min_sta, sigma0);
        // One T3 event per consensus-refloated sat.  statistic = the per-sat max
        // normalized post-fit residual (max r_max / σ̂0 over its stations), from amb_stats.
        if (events_trace.is_open()) {
            std::map<std::string, double> t3_norm;
            for (const auto& a : amb_stats) {
                const double sn = (sigma0 > 0.0) ? a.r_max / sigma0 : a.r_max;
                double& m = t3_norm[a.sat];
                m = std::max(m, sn);
            }
            for (const auto& s : flagged)
                emitEvent("T3_raim", "consensus_refloat", s, "",
                          t3_norm.count(s) ? std::optional<double>(t3_norm.at(s))
                                           : std::nullopt,
                          raim_k, "refloat",
                          fmt::format("sigma0={:.2f};min_sta={}", sigma0, raim_min_sta));
        }
    }
    (void)attrib_acted;
}

// --- The station-residual trace row (declared in StationResidualTraceRow.hpp) ---

StationResidualTraceEpoch stationResidualTraceEpoch(int week, double tow, double sigma0) {
    StationResidualTraceEpoch e;
    e.prefix = fmt::format("{},{:.3f},", week, tow);
    e.suffix = fmt::format(",{:.3f}\n", sigma0);
    return e;
}

void stationResidualTraceRowAppend(std::string& buf, const StationResidualTraceEpoch& e,
                                   std::string_view station, std::string_view sat, double r_max,
                                   double s_norm) {
    buf += e.prefix;
    buf += station;
    buf += ',';
    buf += sat;
    buf += ',';
    fmt::format_to(std::back_inserter(buf), "{:.3f},{:.3f}", r_max, s_norm);
    buf += e.suffix;
}

// --- The pools' admission tally (declared in Raim.hpp) ---

void RaimPoolAdmissionTally::note(ContributionKind k, bool admitted, bool first) {
    const std::size_t u = std::min<std::size_t>(static_cast<std::size_t>(k),
                                                kContributionKinds);
    if (!admitted) { ++refused[u]; return; }
    ++visits[u];
    if (first) ++rows[u];
}

std::string RaimPoolAdmissionTally::text() const {
    const auto name = [](std::size_t u) -> const char* {
        return contributionKindName(static_cast<ContributionKind>(u));
    };
    std::string adm, ref;
    for (std::size_t u = 0; u <= kContributionKinds; ++u) {
        if (visits[u] > 0)
            adm += fmt::format("{}{} visits {} rows {}", adm.empty() ? "" : ", ", name(u),
                               visits[u], rows[u]);
        if (refused[u] > 0)
            ref += fmt::format("{}{} visits {}", ref.empty() ? "" : ", ", name(u), refused[u]);
    }
    return fmt::format("walks {}; admitted: {}; refused by kind: {}", walks,
                       adm.empty() ? "none" : adm, ref.empty() ? "none" : ref);
}

void RaimPoolAdmissionTally::noteOwnColumn(ContributionKind k, bool clears, bool names) {
    if (!isPhaseObservationKind(k)) return;
    if (clears && names)       ++own_col_agree;
    else if (clears)           ++own_col_cleared_other;
    else if (names)            ++own_col_not_cleared;
}

std::string RaimPoolAdmissionTally::ownColumnText() const {
    return fmt::format("own column: tag and coefficient agree {}, coefficient > 0.5 on "
                       "another column {}, tag's column at or below 0.5 {}",
                       own_col_agree, own_col_cleared_other, own_col_not_cleared);
}

// --- The T4 isolated-arc scan and the maturity gate's telemetry (declared in Raim.hpp) ---

bool RaimIsolatedArcs::refloats(int station, const std::string& sat) const {
    return std::find(refloat.begin(), refloat.end(), std::make_pair(station, sat))
           != refloat.end();
}

RaimIsolatedArcs raimSelectIsolatedArcs(
    const std::vector<std::tuple<int, std::string, double>>& cells,
    const std::vector<double>& interaction, double sigma0, double k_sigma,
    const std::set<std::string>& caught_sats, bool mature, int persist_epochs,
    const std::function<int(int, const std::string&)>& prior_streak) {
    RaimIsolatedArcs out;
    for (std::size_t k = 0; k < cells.size(); ++k) {
        if (interaction[k] / sigma0 <= k_sigma) continue;
        const int sta = std::get<0>(cells[k]);
        const std::string& sat = std::get<1>(cells[k]);
        if (caught_sats.count(sat)) continue;   // caught wholesale; no double attribution
        ++out.flagged;
        if (!mature) {   // no isolated-arc refloat before maturity (T2d)
            out.held.push_back({sta, sat, interaction[k] / sigma0});
            continue;
        }
        if (persist_epochs <= 1) {
            out.refloat.emplace_back(sta, sat);   // byte-identical immediate refloat
            continue;
        }
        const int streak = prior_streak(sta, sat) + 1;
        if (streak >= persist_epochs)
            out.refloat.emplace_back(sta, sat);   // persisted K epochs: refloat, drop the streak
        else
            out.next_streak[{sta, sat}] = streak; // still building: carry forward
    }
    return out;
}

bool RaimMaturityGateTally::noteScan(std::size_t n_flagged, std::size_t n_held, bool mature,
                                     const RaimScanStamp& at) {
    ++scans;
    if (first_scan_epoch < 0) first_scan_epoch = at.epoch;
    flags += static_cast<long long>(n_flagged);
    if (n_held > 0) {
        held += static_cast<long long>(n_held);
        ++held_epochs;
        if (first_held_epoch < 0) first_held_epoch = at.epoch;
        last_held_epoch = at.epoch;
    }
    if (!mature || lifted) return false;
    lifted = true;
    lift = at;
    return true;
}

void networkRaimMaturityGateNote(NetworkRun& run, const NetworkEpoch& ep,
                                 const RaimIsolatedArcs& isolated, bool mature, double sigma0) {
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    const NetworkKnobs& knobs = ctx.knobs;
    // The rule the verdict came from (networkWarmupRampLifted): emitted epochs of at least
    // max(horizon, carry warm-up), and horizon updates of the sigma0 EWMA when it is fed.
    const long long need_epochs = std::max(knobs.raim_maturity_epochs, knobs.pl_warmup);
    const bool      ewma_fed    = knobs.ura_on && knobs.raim_on && knobs.pl_on;
    const std::string ewma_need = ewma_fed ? std::to_string(knobs.raim_maturity_epochs) : "none";
    const RaimScanStamp at{static_cast<long long>(ctx.counters.n_loop_epochs), t.week, t.tow,
                           static_cast<long long>(ctx.counters.n_emitted),
                           static_cast<long long>(ctx.carry.ura_ewma_updates)};

    RaimMaturityGateTally& tally = ctx.counters.maturity_gate;
    const bool lifted_now = tally.noteScan(isolated.flagged, isolated.held.size(), mature, at);

    // The re-coupling edge: one row and one line, at the first scan with the gate open.
    if (lifted_now) {
        traces.emitEvent(t, "RAIM_MATURITY", "lift", "", "",
                         static_cast<double>(at.n_emitted), static_cast<double>(need_epochs),
                         "lift",
                         fmt::format("n_emitted={};need_epochs={};ewma_updates={};ewma_need={};"
                                     "held={};held_epochs={}",
                                     at.n_emitted, need_epochs, at.ewma_updates, ewma_need,
                                     tally.held, tally.held_epochs));
        log->info("Network (RAIM refloat maturity gate): LIFTED at TOW {:.1f} (processed epoch {}): "
                  "{} epoch(s) emitted (need {}), sigma0 EWMA {} update(s) (need {}); {} "
                  "isolated-arc flag(s) were held on {} epoch(s) before it.  From here T4 "
                  "refloats every isolated flag again.",
                  t.tow, at.epoch, at.n_emitted, need_epochs, at.ewma_updates, ewma_need,
                  tally.held, tally.held_epochs);
    }
    // The decoupling edge: one row per held flag, so the identities exist.
    for (const RaimHeldArc& h : isolated.held)
        traces.emitEvent(t, "RAIM_MATURITY", "arc_held", h.sat, stations[h.station].name,
                         h.statistic, knobs.raim_k, "hold",
                         fmt::format("sigma0={:.2f};n_emitted={};need_epochs={};ewma_updates={};"
                                     "ewma_need={}",
                                     sigma0, at.n_emitted, need_epochs, at.ewma_updates,
                                     ewma_need));
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

/**
 * @brief Run-end section: the carried-phase RAIM pools: admissions and the re-host.
 *
 * The carried-phase RAIM pools: their admissions per contribution kind
 * (a pool that never walked prints nothing) and the RAIM pool re-host on the
 * invariant carry (network.raim_carry_invariant).
 *
 * Gate: each section under its own condition, as in the teardown: always (a block);
 * `ctx.knobs.raim_ci_on`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkRaimPoolRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // --- The carried-phase RAIM pools' admissions, per contribution kind ---------
    // With the data-rows-only pool off, the pools admit
    // a row on an ambiguity column by a declared rule read from the row's tag
    // (raimPoolAdmitsKind): the observation phase rows, the coupling and block
    // carried-prior rows and the SD-EWL constraint rows whose coefficient on the column
    // exceeds 0.5.  The line says how
    // many prior rows enter beside the phase rows (visits: once per column the row clears,
    // the multiplicity the pool's sample has; rows: once per station and walk), and that
    // no row of another kind cleared the bar (refused, 0 expected).  A pool that never
    // walked prints nothing.  With it on (network.raim_pool_data_rows_only, or network.raim_prior_channel, which
    // implies it) the pools admit the observation phase rows only: the refused counts are then the
    // carried-prior and SD-EWL rows the rule keeps out (expected), the admitted prior kinds
    // must read 0, and the line closes with the own-column check, which warns on any
    // disagreement between a phase row's tag and its coefficient.
    {
        const bool data_rows_only = ctx.knobs.raim_pool_data_rows_only;
        const auto poolLine = [&](const char* which, const RaimPoolAdmissionTally& t) {
            if (t.walks == 0) return;
            if (data_rows_only) {
                const bool disagree = t.own_col_cleared_other > 0 || t.own_col_not_cleared > 0;
                log->log(disagree ? spdlog::level::warn : spdlog::level::info,
                         "Network (RAIM pool admission, {}, data rows only): {}; {}",
                         which, t.text(), t.ownColumnText());
                return;
            }
            long long refused = 0;
            for (const long long v : t.refused) refused += v;
            log->log(refused > 0 ? spdlog::level::warn : spdlog::level::info,
                     "Network (RAIM pool admission, {}): {}", which, t.text());
        };
        poolLine("post-fit", ctx.counters.raim_pool_postfit);
        poolLine("within-epoch assess", ctx.counters.raim_pool_within);
    }

    // --- RAIM pool re-host run-end telemetry -----------------------------------
    // (docs/record/SPEC_raim_pool_rehost.md).  Without the re-host, post-fit RAIM shows as
    // armed in the loader summary on a carry_invariant run while screening nothing, so
    // an inert tier is the failure this readout has to expose (invariant #4).  The
    // denominators come first so that four outcomes that otherwise look identical can
    // be told apart: seam never ran, census empty, nothing flagged, flagged but
    // measure-only.
    if (ctx.knobs.raim_ci_on) {
        const auto& rc = ctx.counters.raim_ci;
        const double s0_mean = (rc.sigma0_n > 0)
                                   ? rc.sigma0_sum / static_cast<double>(rc.sigma0_n)
                                   : 0.0;
        log->info("Network (RAIM pool re-host): {} seam pass(es), {} station-epoch(s) with a "
                  "live census, {} ambiguity cell(s) screened.",
                  rc.epochs, rc.pool_stations, rc.pool_cells);
        if (rc.epochs > 0 && rc.pool_cells == 0)
            log->warn("Network (RAIM pool re-host): DEAD WIRING — the seam ran {} time(s) and "
                      "the qc_amb census was EMPTY every time, so the screen still saw "
                      "nothing.  This is the defect the re-host exists to fix presenting itself "
                      "again: the census walk found no station with an unpinned ambiguity "
                      "column present in A_r, so check the gauge-pin partition and the "
                      "station/signal admission before trusting any RAIM verdict here.",
                      rc.epochs);
        if (rc.sigma0_n > 0)
            log->info("Network (RAIM pool re-host): σ̂0 over {} live-pool epoch(s) — mean "
                      "{:.3f}, max {:.3f}.  FIRST measurement of this statistic on the "
                      "invariant-carry lineage: with the pool empty σ̂0 never left its 1.0 "
                      "initializer, so any previously-quoted RAIM threshold on this lineage "
                      "was calibrated against a constant.",
                      rc.sigma0_n, s0_mean, rc.sigma0_max);
        log->info("Network (RAIM pool re-host): {} satellite-epoch(s) consensus-flagged, {} "
                  "isolated arc-epoch(s) attribution-flagged.",
                  rc.sats_flagged, rc.arcs_flagged);
        if (rc.pool_cells > 0 && rc.sats_flagged == 0 && rc.arcs_flagged == 0)
            log->info("Network (RAIM pool re-host): ZERO OPPORTUNITY — the screen ran on a "
                      "live census and nothing exceeded the gate.  That is a clean window, "
                      "NOT evidence the screen works: its POWER under the invariant carry is unproven "
                      "(the local ambiguity column is free each epoch and the time-link "
                      "lives in the DD chord's prior, so a slipped arc's tension may be "
                      "absorbed locally and never reach this residual).  Grade against a "
                      "known-slip population before crediting it.");
        if (rc.sats_flagged > 0 || rc.arcs_flagged > 0)
            log->warn("Network (RAIM pool re-host): the screen flagged {} sat-epoch(s) / {} "
                      "arc-epoch(s), and the re-host is measure-only — those flags reached NO "
                      "carry consumer (the seam's local_carry erase and pending-reseed mark "
                      "cannot move the invariant-carry solve).  This line exists so the run is never "
                      "mistaken for a protected one.",
                      rc.sats_flagged, rc.arcs_flagged);
    }
    return 0;
}

/**
 * @brief Run-end section: the withhold era, the R2 station factor, the R4 rate hygiene.
 *
 * The withhold-era release policy at both edges, the R2 station factor and the R4 rate
 * hygiene.
 *
 * Gate: each section under its own condition, as in the teardown:
 * `config_.networkRaimWithholdAdaptEscalate() > 0 ||
 * config_.networkRaimWithholdFreeErase()`; `config_.networkRaimStationFactor()`;
 * `config_.networkRaimRateHygiene()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkRaimWithholdRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // Withhold-era release policy (SPEC_withhold_era_release §3): era telemetry at both
    // edges (invariant #7).  An armed run whose eras never enter or exit, or whose
    // escalation counters stay 0 through a known degraded window, is a miswire
    // (invariant #4), not a quiet day.  landed + exhausted must sum to escalated.
    if (config_.networkRaimWithholdAdaptEscalate() > 0 ||
        config_.networkRaimWithholdFreeErase())
        log->info("Network (withhold-era release, escalate={} free_erase={}): {} era "
                  "entr{}, {} exit(s), longest {} withheld epoch(s); {} escalated "
                  "epoch(s) = {} landed (emitted through the accepted path) + {} "
                  "exhausted; {} detector-freed carry entr{} erased at the withhold "
                  "branch; {} era(s) ended by the RTA-10 carve-out publishing "
                  "(DECLARED limitation — no escalation ran there).",
                  config_.networkRaimWithholdAdaptEscalate(),
                  config_.networkRaimWithholdFreeErase(),
                  ctx.counters.n_wh_era_entries,
                  ctx.counters.n_wh_era_entries == 1 ? "y" : "ies",
                  ctx.counters.n_wh_era_exits,
                  ctx.counters.n_wh_era_max_len,
                  ctx.counters.n_wh_escalated_epochs,
                  ctx.counters.n_wh_escalate_landed,
                  ctx.counters.n_wh_escalate_exhausted,
                  ctx.counters.n_wh_free_erases,
                  ctx.counters.n_wh_free_erases == 1 ? "y" : "ies",
                  ctx.counters.n_wh_perconst_exits);
    // Run-end declaration telemetry for R2/R4 (queue item 4, SPEC_t3_null_derivation §6).
    // An armed R2 run with n_staf_epochs = 0 is a miswire (invariant #4): the seam never
    // produced a factor (possible causes: RAIM off, rowRedundancy throwing fleet-wide).
    if (config_.networkRaimStationFactor())
        log->info("Network (R2 station factor): {} epoch(s) computed over {} station(s); "
                  "{} depart(s) / {} return(s) at ratio {:.1f} (run-max ratio {:.2f}); "
                  "EWMA τ {:.0f} s, trim at k·σ̂₀.  DECLARED only — no denominator, no "
                  "gate, no response consumed this statistic.",
                  ctx.counters.n_staf_epochs,
                  net::present(ctx.entities.stations, &net::StationState::staf_ewma),
                  ctx.counters.n_staf_departs, ctx.counters.n_staf_returns,
                  config_.networkRaimStationFactorRatio(),
                  ctx.counters.staf_max_ratio,
                  config_.networkRaimStationFactorTauS());
    if (config_.networkRaimRateHygiene())
        log->info("Network (R4 rate hygiene): {} structurally-untestable T3 cell(s) "
                  "(s_raw = 0) excluded from the opportunity count; T3c opportunities "
                  "counted UNCONDITIONALLY (satellites with cells at >= {} stations).",
                  ctx.counters.n_t3_untestable_cells,
                  config_.networkRaimMinStations());
    return 0;
}

/**
 * @brief Run-end section: the isolated-arc refloat maturity gate.
 *
 * The arcs and epochs the gate held, the lift, and the denominators that tell apart a gate
 * that held (and then lifted), one that never lifted, one that was open from its first scan
 * and one that was never consulted (RaimMaturityGateTally).
 *
 * Gate: `ctx.knobs.raim_maturity_gate`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkRaimMaturityGateRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    if (!ctx.knobs.raim_maturity_gate) return 0;

    const RaimMaturityGateTally& g = ctx.counters.maturity_gate;
    const int       horizon     = ctx.knobs.raim_maturity_epochs;
    const long long need_epochs = std::max(horizon, ctx.knobs.pl_warmup);
    const bool      ewma_fed    = ctx.knobs.ura_on && ctx.knobs.raim_on && ctx.knobs.pl_on;
    const std::string ewma_clause =
        ewma_fed ? fmt::format("{} sigma0 EWMA updates", horizon)
                 : std::string("no EWMA term (emit_ura, raim and phase_leveling are not all on)");

    // Denominator #1 (standing invariant #4): a gate that never ran is not a gate that held
    // nothing.
    if (g.scans == 0) {
        log->warn("Network (RAIM refloat maturity gate, horizon {} epochs): ARMED but NEVER "
                  "CONSULTED - the isolated-arc scan did not run once, so no flag could reach "
                  "the gate ({}).  The gate changed nothing on this run.",
                  horizon,
                  config_.networkRaimAttribution()
                      ? "post-fit RAIM never ran or its cell table was empty on every pass"
                      : "network.raim_attribution is off, so the isolated-arc path the gate "
                        "guards never runs");
        return 0;
    }

    log->info("Network (RAIM refloat maturity gate, horizon {} epochs): the gate needs {} emitted "
              "epochs and {}.  {} isolated-arc scan(s), {} flag(s) reached the gate: {} HELD "
              "while it was closed ({} epoch(s), processed epochs {} to {}), {} passed.",
              horizon, need_epochs, ewma_clause, g.scans, g.flags, g.held, g.held_epochs,
              g.first_held_epoch, g.last_held_epoch, g.flags - g.held);

    if (!g.lifted) {
        log->warn("Network (RAIM refloat maturity gate): NEVER LIFTED - the run ended inside the "
                  "horizon, so every isolated-arc flag of the run ({}) was held and none was "
                  "refloated.  The gate acted as a switch that turned the isolated-arc refloat "
                  "off for the whole run.",
                  g.flags);
        return 0;
    }

    const int sec_of_day = static_cast<int>(std::fmod(g.lift.tow, 86400.0));
    log->info("Network (RAIM refloat maturity gate): lifted at GPS week {} TOW {:.1f} ({:02d}:{:02d}:{:02d} "
              "of the day), processed epoch {} (the first scan was epoch {}): {} epoch(s) "
              "emitted, sigma0 EWMA {} update(s).  From the lift T4 refloats every isolated "
              "flag; the held flags' identities are the RAIM_MATURITY arc_held rows of "
              "network_events.csv.",
              g.lift.week, g.lift.tow, sec_of_day / 3600, (sec_of_day / 60) % 60,
              sec_of_day % 60, g.lift.epoch, g.first_scan_epoch, g.lift.n_emitted,
              g.lift.ewma_updates);
    if (g.held == 0)
        log->warn("Network (RAIM refloat maturity gate): held NOTHING - the gate was open at "
                  "its first scan, so it changed no refloat on this run (horizon {} against a "
                  "carry warm-up of {} epochs).",
                  horizon, ctx.knobs.pl_warmup);
    return 0;
}

// Run-end report of this subsystem: its sections in print order (declared in
// network/qc/Raim.hpp).
int networkRaimRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkRaimPoolRunEnd,
        networkRaimWithholdRunEnd,
        networkRaimMaturityGateRunEnd,
        networkRaimPriorChannelRunEnd
    });
}

// ---- End of the run-end reports ----

// ---- PASS B station steps (generated by scripts/nom_pb1b_cut.py) ----

StationStep networkRaimColumnCensus(StationBuild& build) {
    // ---- From the station build (the bindings, down to the marker that ends
    //      them). ----
    const NetworkRunContext& ctx = build.ctx;
    const NetworkSetupResult& setup = build.setup;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // The alias lines of networkPassB_ this function reads, verbatim.
    auto& stations = setup.stations;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    // RAIM pool re-host (docs/record/SPEC_raim_pool_rehost.md): build the carry-neutral
    // checkable-column census `qc_amb` alongside (not instead of) the carry's pl_amb.
    // Already ANDed with raim_on and the resolved carry_invariant when the knobs were
    // snapshotted, so this is a single bool here.  With it and the handover below both off, qc_amb stays empty.
    const bool raim_ci_on              = ctx.knobs.raim_ci_on;
    // Two-edge continuous handover (docs/record/SPEC_pivot_visibility_gauge_defect.md): a
    // second consumer of the carry-neutral `qc_amb` census.  The handover ledger
    // needs each candidate anchor's absolute ambiguity estimate, and the census is
    // already the right population: columns present in A_r and unpinned, i.e. every
    // station that could receive a pin but does not hold one now.  Widening the
    // existing census rather than adding a third parallel one keeps a single answer
    // to "which columns are enumerable" (the same discipline that makes `pl_amb` a
    // subset of `qc_amb` instead of a sibling).
    const bool pd_handover_continuous  = ctx.knobs.pd_handover_continuous;
    // ---- End of the bindings ----

    // --- RAIM pool re-host (docs/record/SPEC_raim_pool_rehost.md) ----------------
    // The checkable-column census.  Its own block, above and outside
    // `legacy_local_inject` (carry_warm, which needs phase_leveling) and
    // outside `do_amb_carry` (which needs !carry_invariant): under
    // carry_invariant those two gates leave every post-fit QC tier with an
    // empty pool.  The enumeration is carry-agnostic: it asks which ambiguity
    // columns are present (in A_r via h2local) and unpinned (not a gauge
    // anchor), an observability question that does not depend on which carry
    // owns the time-link.
    //
    // It is a separate block rather than a relaxation of the two existing
    // gates, so `pl_amb` keeps its current contents and every reader of it
    // stays byte-identical (standing invariant #6).  The state vector is the
    // station's shared post-update copy (StationBuild::postUpdateState), made
    // once per station by the first step that reads it, and not made here on
    // the off path.
    if (!(raim_ci_on || pd_handover_continuous)) return StationStep::Next;
    const Eigen::VectorXd& x_lin_qc = build.postUpdateState();
    for (const auto& [arc, sidx] : st.params.amb) {
        const std::string satellite = net::satKey(arc.sat);
        const std::string signal    = net::signalKey(arc.signal);
        if (networkIsGaugePinned(stations, phase_datum_prioritized, i, satellite, signal))
            continue;  // anchored (gauge-pinned): its 1e10 pin defines the
                       // gauge, so its post-fit residual is not a fault test
        const int amb_idx = sidx;
        if (amb_idx < 0 || amb_idx >= x_lin_qc.size()) continue;
        const auto hit = h2local.find(amb_idx);
        if (hit == h2local.end()) continue;  // column not in A_r this epoch
        R.qc_amb.push_back(PlAmb{static_cast<Eigen::Index>(hit->second),
                                 satellite, signal,
                                 x_lin_qc(amb_idx), net::ambKey(arc)});
    }
    return StationStep::Next;
}

// ---- End of the PASS B station steps ----

std::map<int, double> networkRaimStationProminence(NetworkRun& run, const NetworkEpoch& ep,
                                                   const std::vector<int>& est_index_of, const Eigen::VectorXd& x_s,
                                                   const NetworkEstimator::Datum& shared_datum) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    // ---- End of the bindings ----
    const bool raim_redun = ctx.knobs.raim_redun;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    const bool data_rows_only = ctx.knobs.raim_pool_data_rows_only;
    const double vcf_unit =
        ctx.knobs.vcf_apply_phase ? networkVcfApplyScale(ctx.carry.vcf, VcfKind::Phase) : 1.0;
    // (station, satellite) -> the largest standardized residual over the satellite's signals: the post-fit
    // pass's cells (one per signal) reduced as its table reduces them.
    std::map<std::pair<int, std::string>, double> cell_max;
    for (std::size_t i = 0; i < stations.size() && i < est_index_of.size() && i < asm_res.size(); ++i) {
        if (est_index_of[i] < 0 || (!phase_datum_prioritized && stations[i].is_pivot)) continue;
        const StationAssembly& R = asm_res[i];
        const std::vector<PlAmb>& pool = R.qc_amb.empty() ? R.pl_amb : R.qc_amb;
        if (pool.empty() || R.A_s.cols() != x_s.size()) continue;
        Eigen::VectorXd x_r;
        try {
            x_r = est.reconstructStation(static_cast<std::size_t>(est_index_of[i]), x_s);
        } catch (...) { continue; }
        if (x_r.size() != R.A_r.cols()) continue;
        const Eigen::VectorXd resid = R.y - R.A_s * x_s - R.A_r * x_r;
        Eigen::VectorXd row_r;
        if (raim_redun) {
            try {
                row_r = est.rowRedundancy(static_cast<std::size_t>(est_index_of[i]), R.A_s, R.A_r, R.w, shared_datum);
            } catch (...) { row_r.resize(0); }
        }
        for (const PlAmb& pa : pool) {
            if (pa.col < 0 || pa.col >= R.A_r.cols()) continue;
            const RowTag pa_subject = data_rows_only ? raimPoolColumnSubject(pa.sat, pa.signal) : RowTag{};
            double r_max = 0.0;
            for (Eigen::Index row = 0; row < R.A_r.rows(); ++row) {
                const bool clears = std::abs(R.A_r(row, pa.col)) > 0.5;
                if (!clears && !data_rows_only) continue;
                if (!raimPoolAdmitsRow(rowTagAt(R, row), clears, pa_subject, data_rows_only)) continue;
                const double w = (row < R.w.size()) ? R.w(row) : 1.0;
                double r = std::abs(resid(row)) * std::sqrt(std::max(0.0, w));
                const bool has_ri = row < row_r.size();
                if (!raimStandardizeRow(r, raim_redun, has_ri, has_ri ? row_r(row) : 0.0, vcf_unit)) continue;
                if (r > r_max) r_max = r;
            }
            const auto key = std::make_pair(static_cast<int>(i), pa.sat);
            auto it = cell_max.find(key);
            if (it == cell_max.end() || r_max > it->second) cell_max[key] = r_max;
        }
    }
    if (cell_max.empty()) return {};
    std::vector<std::tuple<int, std::string, double>> tbl;
    tbl.reserve(cell_max.size());
    for (const auto& [k, v] : cell_max) tbl.emplace_back(k.first, k.second, v);
    const MedianPolish mp = medianPolish2Way(tbl);
    return robustProminence(mp.row_eff);
}

StationPhaseMisfit networkRaimStationMisfit(NetworkRun& run, const NetworkEpoch& ep, const std::vector<int>& est_index_of,
                                            const Eigen::VectorXd& x_s, const NetworkEstimator::Datum& shared_datum,
                                            int station) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    NetworkEstimator& est = run.engines.est;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    // ---- End of the bindings ----
    StationPhaseMisfit out;
    const std::size_t i = static_cast<std::size_t>(station);
    if (station < 0 || i >= est_index_of.size() || i >= asm_res.size() || est_index_of[i] < 0) return out;
    const StationAssembly& R = asm_res[i];
    if (R.A_s.cols() != x_s.size()) return out;
    const std::size_t slot = static_cast<std::size_t>(est_index_of[i]);
    Eigen::VectorXd x_r, r;
    try {
        x_r = est.reconstructStation(slot, x_s);
        if (x_r.size() != R.A_r.cols()) return out;
        r = est.rowRedundancy(slot, R.A_s, R.A_r, R.w, shared_datum);
    } catch (...) { return out; }
    const Eigen::VectorXd resid = R.y - R.A_s * x_s - R.A_r * x_r;
    const double scale = ctx.knobs.vcf_apply_phase ? networkVcfApplyScale(ctx.carry.vcf, VcfKind::Phase) : 1.0;
    for (Eigen::Index row = 0; row < resid.size() && row < r.size() && row < R.w.size(); ++row) {
        if (!isPhaseObservationKind(rowTagAt(R, row).kind)) continue;
        out.misfit += std::max(0.0, R.w(row)) * resid(row) * resid(row) / (scale * scale);
        out.redundancy += r(row);
        ++out.rows;
    }
    return out;
}

double stationMisfitLevel(double level, int stations, int group_min) {
    if (!(level > 0.0)) return 0.0;
    if (stations < group_min || level >= 1.0) return 1.0;
    const double target = std::log(level);
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 100; ++i) {
        const double p = 0.5 * (lo + hi);
        (StudentT::logIncompleteBeta(group_min, stations - group_min + 1, p) < target ? lo : hi) = p;
    }
    return 0.5 * (lo + hi);
}

bool stationMisfitStands(const StationPhaseMisfit& m, double level, double* bar) {
    const double b = chiSquareUpperQuantile(level, std::max(1, static_cast<int>(std::ceil(m.redundancy))));
    if (bar != nullptr) *bar = b;
    return m.rows > 0 && m.misfit > b;
}

} // namespace GnssProcessor
