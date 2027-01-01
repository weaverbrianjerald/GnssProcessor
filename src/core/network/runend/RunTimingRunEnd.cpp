/**
 * @file RunTimingRunEnd.cpp
 * @brief Run-end report of the run's wall clock: the epoch-loop wall and the section timers.
 *
 * The timing record is the driver's (NetworkRunTiming, network/driver/RunGroups.hpp) and
 * the section timers are the estimator's and the invariant-carry driver's, so the
 * report lives here, with the other run-end reports, rather than in the logging unit.
 *
 * The table that orders the reports is network/runend/RunEnd.cpp.
 */

#include "network/runend/RunTimingRunEnd.hpp"

#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/carry/InvariantCarryDriver.hpp"
#include "network/ar/RingFix.hpp"          // NetworkRingFix (the ring-fix readings' counter)
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"

#include <algorithm>
#include <memory>
#include <spdlog/spdlog.h>
#include <vector>

namespace GnssProcessor {

// ---- Run-end reports ----

// Run-end report: run timing: the epoch-loop wall and the section timers.
int networkRunTimingRunEnd(const NetworkRunEndView& v) {
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const double loop_ms = v.loop_ms;
    const std::vector<NetStation>& stations = v.setup.stations;
    const NetworkEstimator& est = v.run.engines.est;
    const NetworkInvariantCarryDriver& carry_driver = v.run.engines.carry_driver;
    const std::vector<SubBlockTimer>& sec_sub = v.run.timing.sub_blocks;
    const char* const* kSubNames = kSubBlockNames;
    const double sec_asm_wall_ms = v.run.timing.asm_wall_ms;
    const std::size_t sec_profiled_epochs = v.run.timing.profiled_epochs;
    const bool parallel_on = v.setup.parallel_on;
    const int n_threads = v.setup.n_threads;
    const bool carry_invariant = v.ctx.knobs.carry_invariant;
    const auto& n_loop_epochs = v.ctx.counters.n_loop_epochs;
    const bool sec_timers_on = v.config.getNetworkConfig().trace_section_timers;

    log->info("Network[timing]: epoch-loop wall {:.1f} ms over {} epochs = {:.2f} ms/epoch "
              "| {} stations | {} | threads {}",
              loop_ms, n_loop_epochs,
              n_loop_epochs ? loop_ms / static_cast<double>(n_loop_epochs) : 0.0,
              stations.size(), parallel_on ? "PARALLEL" : "SERIAL", n_threads);
    // What the loop cost whatever the number of threads: two runs with different thread counts compare by this.
    const double loop_cpu_ms = v.loop_cpu_ms;
    log->info("Network[timing]: processor time over the epoch loop {:.1f} s = {:.1f} ms/epoch, {:.2f} threads at work in the mean",
              1.0e-3 * loop_cpu_ms, n_loop_epochs ? loop_cpu_ms / static_cast<double>(n_loop_epochs) : 0.0,
              loop_ms > 0.0 ? loop_cpu_ms / loop_ms : 0.0);

    // === Section-timer run totals ============================================
    // Whole-run time breakdown that ranks the cost centres.  The accumulators
    // are run-cumulative: the driver's assembly wall and the kernel's reduce, solve,
    // cov-inverse and cov-consumers timers.  `other` is the epoch-loop wall minus all
    // five (QC decision logic, emit, I/O, tracers).  Only the ratios carry meaning;
    // absolute ms depend on the machine and the parallel settings.
    //
    // The RAIM, attribution and clock-monitor tiers have no D0 section: they are
    // interleaved with, and dominated by, covariance-consumer calls (rowRedundancy /
    // reconstructStation), which are timed under cov-consumers.  Their remaining decision
    // logic (median polish, standardization, thresholding) is cheap and falls into `other`, where the D0b sub-blocks
    // `raim` and `clock-upd` show it (the within-epoch tier's stands in `solve-glue`): each is the wall of
    // its bracket less the section time inside it, so no covariance call is counted twice.
    // The parallel stages, when armed: how often each one ran (invariant #4).
    {
        const NetworkConfig& pnc = v.config.getNetworkConfig();
        const auto& pc = est.normals().parallelStageCounts();
        if (pnc.parallel_station_normals)
            log->info("Network (PES) station normals: {} formed in parallel, {} formed serially, "
                      "{} committed; the shared blocks of {} added by columns",
                      pc.forms_parallel, pc.forms_serial, pc.commits, pc.by_columns);
        if (pnc.parallel_schur_columns)
            log->info("Network (PES) Schur reduce by columns: {} reduce(s) split, {} declined "
                      "(serial loop)", pc.schur_split, pc.schur_declined);
        if (pnc.parallel_coupling_prepare)
            log->info("Network (PES) coupling preparation: {} inverse(s) split over column blocks, "
                      "{} declined (the whole solve)",
                      v.ctx.counters.cxu_inverse_split, v.ctx.counters.cxu_inverse_declined);
        // The two inverses of the shared solve (no key): every run prints how many were split.  The second count holds the
        // primary solve and the held solves of the fixed cycles.
        const InverseColumnCounts& prior_inv = est.priorInverseCounts();
        const InverseColumnCounts& solve_inv = est.normals().inverseCounts();
        log->info("Network (shared inverse) carried prior: {} inverse(s) split over column blocks, {} taken whole",
                  prior_inv.split, prior_inv.whole);
        log->info("Network (shared inverse) primary and held solves: {} inverse(s) split over column blocks, {} taken whole",
                  solve_inv.split, solve_inv.whole);
        if (pnc.parallel_iono_traces)
            log->info("Network (PES) iono traces: {} station-epoch(s) of trace rows formed in parallel",
                      v.ctx.counters.n_iono_rows_parallel);
        if (pnc.parallel_carry_harvest)
            log->info("Network (PES) carry harvest: {} carried column(s) computed in parallel ahead "
                      "of the walk, {} read by it; {} station(s) of the handover ledger",
                      v.ctx.counters.n_harvest_ahead_cols, v.ctx.counters.n_harvest_ahead_read,
                      v.ctx.counters.n_harvest_ahead_ledger);
        if (pnc.parallel_ring_fix_readings) {
            if (v.ctx.carry.ring_fix)
                log->info("Network (PES) ring-fix readings: {} station-epoch(s) of chord readings computed ahead in "
                          "parallel (0: the per-station parallel path was not active)",
                          v.ctx.carry.ring_fix->counters.readings_ahead_stations);
            else
                log->info("Network (PES) ring-fix readings: the ring fix is off, so the key is inert");
        }
        // The sparse station normals, when armed: how many stations the nonzero-entry formation
        // formed and how many it declined.  A build with fused multiply-add declines every station
        // by design (NetworkNormalEquations::sparseFormationOnThisBuild); there the shared blocks are
        // added by columns (the first line above), or formed by the dense products.
        if (pnc.sparse_station_normals) {
            const auto& fc = est.normals().stationFormationCounts();
            log->info("Network station normals: {} formed sparse, {} declined by the sparse formation{}",
                      fc.sparse, fc.dense,
                      NetworkNormalEquations::sparseFormationOnThisBuild()
                          ? "" : " (this build has fused multiply-add: it declines every station)");
        }
    }
    if (sec_timers_on) {
        const auto& stmr = est.sectionTimers();
        const double other_ms = loop_ms - sec_asm_wall_ms - stmr.reduce_ms - stmr.solve_ms
                                - stmr.cov_inverse_ms - stmr.cov_consumers_ms;
        auto pct = [&](double ms) {
            return loop_ms > 0.0 ? 100.0 * ms / loop_ms : 0.0;
        };
        log->info("Network (D0) section-timer RUN TOTALS over {} profiled / {} loop epochs "
                  "(epoch-loop wall {:.0f} ms):", sec_profiled_epochs, n_loop_epochs, loop_ms);
        log->info("Network (D0)   assembly-wall {:>9.0f} ms ({:4.1f}%)  [primary produce+scatter]  | processor time {:.0f} ms",
                  sec_asm_wall_ms, pct(sec_asm_wall_ms), v.run.timing.asm_cpu_ms);
        log->info("Network (D0)   reduce        {:>9.0f} ms ({:4.1f}%)  [{} recomputes]",
                  stmr.reduce_ms, pct(stmr.reduce_ms), stmr.reduce_recomputes);
        log->info("Network (D0)   solve         {:>9.0f} ms ({:4.1f}%)  [{} solves]",
                  stmr.solve_ms, pct(stmr.solve_ms), stmr.solve_calls);
        log->info("Network (D0)   cov-inverse   {:>9.0f} ms ({:4.1f}%)  [D1 selected-inverse target]",
                  stmr.cov_inverse_ms, pct(stmr.cov_inverse_ms));
        log->info("Network (D0)   cov-consumers {:>9.0f} ms ({:4.1f}%)  [{} calls; D1 per-station target]",
                  stmr.cov_consumers_ms, pct(stmr.cov_consumers_ms), stmr.cov_consumer_calls);
        log->info("Network (D0)   other         {:>9.0f} ms ({:4.1f}%)  [QC / emit / I/O / tracers]",
                  other_ms, pct(other_ms));
        // Cross-cutting: kernel est.addStation (normal forming and N_rr factorization).  Mostly
        // inside the assembly wall, but it also captures within-epoch RAIM re-solve adds that
        // fall after the wall (in `other`), so it is not a strict sub-part of the assembly wall.
        log->info("Network (D0)   est.addStation {:>8.0f} ms ({:4.1f}%)  [{} adds; cross-cutting — "
                  "overlaps assembly-wall + any re-solve in other]",
                  stmr.add_station_ms, pct(stmr.add_station_ms), stmr.add_station_calls);
        // Internal breakdown of foldReducedDdPriors (serial-fold path only: under parallel_carry, or with one seam
        // thread, as with parallel_seam off): which sub-part of the DD fold dominates.
        if (stmr.fold_loop_ms + stmr.fold_minv_ms + stmr.fold_gmg_ms > 0.0)
            log->info("Network (D0)   foldDdPriors: per-station-loop {:>8.0f} ms ({:4.1f}%) | "
                      "M-inverse {:>8.0f} ms ({:4.1f}%) | GMGᵀ {:>7.0f} ms ({:4.1f}%)  [serial-fold path]",
                      stmr.fold_loop_ms, pct(stmr.fold_loop_ms),
                      stmr.fold_minv_ms, pct(stmr.fold_minv_ms),
                      stmr.fold_gmg_ms, pct(stmr.fold_gmg_ms));

        // === Invariant-carry driver: per-op split and census ===================
        // Splits the SB_DDBUILD / SB_INSTALL wall brackets, which lump the whole driver,
        // into its primitive ops: the dense-K² change-of-basis projection (buildDdPriors)
        // and the posterior read-back (installPosterior).  The census separates two cases
        // for a large carry that is never marginalized: marginalization has nothing to kill
        // (giant live components, case (a)), or the kill path is silent (case (b)).
        if (carry_invariant) {
            const auto& dp = carry_driver.perfTimers();
            log->info("Network (D0/INC-C0) carry-driver per-op over {} build / {} serial-install "
                      "epoch(s): basis-project {:>8.0f} ms ({:4.1f}%) | post-mean {:>7.0f} ms "
                      "({:4.1f}%) | post-cov {:>8.0f} ms ({:4.1f}%) | D5-gate {:>6.0f} ms ({:4.1f}%) "
                      "| time-update {:>5.0f} ms  [basis-project + post-cov = the dense-K² ops INC-C2 factors]",
                      dp.build_epochs, dp.install_epochs,
                      dp.basis_project_ms, pct(dp.basis_project_ms),
                      dp.post_mean_ms, pct(dp.post_mean_ms),
                      dp.post_cov_ms, pct(dp.post_cov_ms),
                      dp.d5_gate_ms, pct(dp.d5_gate_ms), dp.time_update_ms);
            const auto& cc = carry_driver.counters();
            const long long marg_total = cc.chords_marginalized + cc.chords_marg_perchord;
            const long long chords_folded = cc.chords_carried + cc.chords_born;
            log->info("Network (D0/INC-C0) carry census: max K_c {} (single largest component) | "
                      "peak z-dim {} | marginalizations {} ({} per-chord + {} whole-block) | "
                      "births/tap-offs {} | slip refloats {}.",
                      cc.max_component_kc, cc.max_z_dim, marg_total,
                      cc.chords_marg_perchord, cc.chords_marginalized,
                      cc.chords_born, cc.slip_kills);
            // Emitted-component fold-dim distribution.  The Amdahl ceiling of a
            // component-parallel fold is the heaviest component's work over the total: a
            // single tall high bucket means one giant G component dominates; a spread means
            // the fold balances.
            log->info("Network (D0/LF-1) K_c histogram (emitted components by fold-dim, log2 "
                      "buckets 0|1|2|4|8|16|32|64|128|256+): {} {} {} {} {} {} {} {} {} {}",
                      cc.comp_kc_hist[0], cc.comp_kc_hist[1], cc.comp_kc_hist[2], cc.comp_kc_hist[3],
                      cc.comp_kc_hist[4], cc.comp_kc_hist[5], cc.comp_kc_hist[6], cc.comp_kc_hist[7],
                      cc.comp_kc_hist[8], cc.comp_kc_hist[9]);
            // Viability screen: short fundamental cycles keep the cycle matrix G sparse,
            // which is necessary but not sufficient for a bounded exact information-form
            // carry.  The border term is Gᵀ Σ_ss G, so the binding condition is the
            // sparsity and rank of Σ_ss, not cycle length; this counter screens only G.
            log->info("Network (D0/INC-C0) D-c viability screen (G-side only): max "
                      "fundamental-cycle length {} | mean {:.1f} over {} folded chord(s) — {} "
                      "(short cycles ⇒ sparse G: NECESSARY, not sufficient — the binding probe "
                      "is Σ_ss sparsity/rank; long ⇒ dense per-block cost is intrinsic).",
                      cc.max_cycle_len,
                      chords_folded ? static_cast<double>(cc.sum_cycle_len)
                                      / static_cast<double>(chords_folded) : 0.0,
                      chords_folded,
                      cc.max_cycle_len <= 8 ? "SPARSE-G likely" : "DENSE-G risk");
            // Growth bound, also a robustness check on 12 h runs: a nonzero peak
            // carry with no marginalization over more than 100 driven epochs means dead chords
            // are being retained, the kill-path defect of case (b).  A large per-chord count
            // instead points to case (a).
            if (marg_total == 0 && cc.max_z_dim > 0 && cc.epochs > 100)
                log->warn("Network (INC-C1 growth bound): {} carried DD(s) at peak with ZERO "
                          "marginalization(s) over {} driven epoch(s) — dead chords are NOT being "
                          "killed (INC-C0 §0 case (b)); K grows unbounded.  Audit the kill path "
                          "(NetworkInvariantCarryDriver::buildDdPriors projection-W column drop).",
                          cc.max_z_dim, cc.epochs);
        }

        // === `other` sub-block run totals, ranked ==============================
        // net = wall − Δ(reduce + solve + cov-inverse + cov-consumers) inside each block, so
        // the recon/solve time already in the five sections above is not counted twice.
        // Σ net against the `other` figure above closes the accounting; "unattributed" is time that no bracket covers:
        // the warm resume and the code-bias census before the loop, and in the loop the admission seams, the PASS A
        // head, the station verdict's steps, the snapshot write, a skipped epoch's open bracket and small gaps.
        std::vector<int> d0b_order(SB_COUNT);
        for (int b = 0; b < SB_COUNT; ++b) d0b_order[b] = b;
        std::sort(d0b_order.begin(), d0b_order.end(), [&](int a, int c) {
            return (sec_sub[a].wall_ms - sec_sub[a].timed_ms)
                 > (sec_sub[c].wall_ms - sec_sub[c].timed_ms);
        });
        double d0b_sum_net = 0.0;
        for (const SubBlockTimer& s : sec_sub) d0b_sum_net += s.wall_ms - s.timed_ms;
        log->info("Network (D0b) `other` sub-block RUN TOTALS over {} profiled epoch(s) "
                  "(ranked by net; net excludes recon/solve already in the D0 sections, the processor time is that of the whole wall):",
                  sec_profiled_epochs);
        for (int b : d0b_order) {
            const SubBlockTimer& s = sec_sub[b];
            const double net = s.wall_ms - s.timed_ms;
            log->info("Network (D0b)   {:<13} net {:>9.0f} ms ({:4.1f}%)  | wall {:>9.0f} ms "
                      "| cov-consumers {:>8.0f} ms ({} calls) | processor time {:>9.0f} ms",
                      kSubNames[b], net, pct(net), s.wall_ms, s.covcon_ms, s.covcalls, s.cpu_ms);
        }
        log->info("Network (D0b)   {:<13} net {:>9.0f} ms ({:4.1f}%)  [Σ over blocks]",
                  "TOTAL", d0b_sum_net, pct(d0b_sum_net));
        log->info("Network (D0b)   {:<13} net {:>9.0f} ms ({:4.1f}%)  [D0 `other` − Σ; loop "
                  "regions no bracket covers]", "unattributed",
                  other_ms - d0b_sum_net, pct(other_ms - d0b_sum_net));
    }
    return 0;
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
