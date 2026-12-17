/**
 * @file ClosedLoopRunEnd.cpp
 * @brief Run-end report of the closed-loop integer-recovery harness (the held-out consumer).
 *
 * The harness runs inside the emit store (network/emit/EmitStore.cpp) on a consumer the setup
 * builds (network/driver/ApplicationNetworkSetup.cpp); its tallies are the driver's ClosedLoopTally.
 *
 * The table that orders the reports is network/runend/RunEnd.cpp.
 */

#include "network/runend/ClosedLoopRunEnd.hpp"

#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/diag/RunTraces.hpp"
#include "math/Coordinates.hpp"

#include <algorithm>
#include <cstddef>
#include <fmt/format.h>
#include <map>
#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// ---- Run-end reports ----

// Run-end report: the closed-loop integer-recovery harness.
int networkClosedLoopRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const std::size_t cl_epochs = v.run.closed_loop.epochs;
    const std::size_t cl_ar_ran = v.run.closed_loop.ar_ran;
    const std::size_t cl_ar_fixed = v.run.closed_loop.ar_fixed;
    const long long cl_sum_fixed = v.run.closed_loop.sum_fixed;
    const double cl_first_fix_tow = v.run.closed_loop.first_fix_tow;
    const int cl_first_fix_week = v.run.closed_loop.first_fix_week;
    const std::deque<double>& cl_recent_err3d = v.run.closed_loop.recent_err3d;
    const Eigen::Vector3d& cl_truth = v.setup.cl_truth_arp;   // the consumer's truth
    const Coordinates::Llh cl_truth_llh =
        v.setup.closed_loop_on ? Coordinates::ecefToLlh(v.setup.cl_truth_arp) : Coordinates::Llh{};
    const std::filesystem::path& log_dir_ = v.traces.log_dir_;
    const ClosedLoopConfig& cl = v.config.getNetworkConfig().closed_loop;
    const bool closed_loop_on = v.setup.closed_loop_on;
    auto& consumer = v.setup.consumer;

    // --- Closed-loop integer-recovery summary -------------------------------
    if (!(closed_loop_on && consumer)) return 0;
    const double fix_rate = cl_ar_ran ? (100.0 * static_cast<double>(cl_ar_fixed)
                                         / static_cast<double>(cl_ar_ran)) : 0.0;
    const double mean_fixed = cl_ar_fixed ? (static_cast<double>(cl_sum_fixed)
                                             / static_cast<double>(cl_ar_fixed)) : 0.0;
    // Converged-window robust stats: median (typical accuracy, spike-immune)
    // + max (surfaces wrong-fix excursions the RMS would smear).
    double conv_med = 0.0, conv_max = 0.0;
    if (!cl_recent_err3d.empty()) {
        std::vector<double> w(cl_recent_err3d.begin(), cl_recent_err3d.end());
        std::sort(w.begin(), w.end());
        conv_med = w[w.size() / 2];
        conv_max = w.back();
    }
    const Eigen::Vector3d final_err = consumer->getPosition() - cl_truth;
    const Eigen::Vector3d final_enu = Coordinates::ecefToEnu(final_err, cl_truth_llh);

    const char* product_label = !cl.consume_network_products
        ? "BASELINE (precise products only — network store NOT consumed)"
        : (cl.consume_network_clock ? "FULL (network clock + phase bias)"
                                    : "BIAS-ONLY (precise clock + network phase bias)");
    const std::string mode_label =
        std::string(cl.consumer_undifferenced ? "UNDIFFERENCED" : "BSSD")
        + " user / " + product_label;

    // Verdict led by the fix rate.  WL-only AR does not fix the narrow lane, so the
    // post-fix position stays at the WL-float level (metres) even on a good product;
    // the WL fix rate, not the position, is the recovery metric.  A marginal result is
    // flagged with a pointer to the A/B baseline knob, so a degraded run is not read
    // as a clean pass.
    std::string verdict;
    if (cl_ar_fixed == 0)
        verdict = "NO integers recovered — inspect closed_loop_trace.csv / SSR coverage";
    else if (fix_rate >= 50.0)
        verdict = fmt::format("RECOVERED INTEGERS — {:.0f}% WL fix rate from our own "
                              "network products", fix_rate);
    else
        verdict = fmt::format("PARTIAL — {:.0f}% WL fix rate (marginal); compare with the "
                              "precise-products baseline (network.closed_loop."
                              "consume_network_products=false)", fix_rate);

    log->info("==== Closed-loop integer-recovery harness — held-out '{}' ====",
              cl.station.name);
    log->info("  mode                      : {}", mode_label);
    log->info("  consumer epochs processed : {}", cl_epochs);
    log->info("  AR invoked / accepted     : {} / {}  ({:.1f}% fix rate)",
              cl_ar_ran, cl_ar_fixed, fix_rate);
    log->info("  mean WL integers per fix  : {:.1f}", mean_fixed);
    if (cl_first_fix_tow >= 0.0)
        log->info("  first integer fix at      : week {} tow {:.1f}",
                  cl_first_fix_week, cl_first_fix_tow);
    else
        log->info("  first integer fix         : NONE — no epoch recovered integers");
    log->info("  position error (final)    : {:.3f} m 3D  (E {:.3f}, N {:.3f}, U {:.3f})",
              final_err.norm(), final_enu.x(), final_enu.y(), final_enu.z());
    log->info("  position (last {} ep)      : median {:.3f} m, max {:.3f} m 3D "
              "(max >> median ⇒ wrong-fix excursions)",
              cl_recent_err3d.size(), conv_med, conv_max);
    log->info("  VERDICT                   : {}", verdict);
    log->info("  closed-loop trace         : {}",
              (log_dir_ / "closed_loop_trace.csv").string());
    // ON-path telemetry of the per-satellite readout.
    // Printed only when armed, so a run with it off keeps a byte-identical summary.  A
    // run that reports 0 epochs has an instrument that never fired (the consumer
    // deferred every epoch), however clean the log reads.
    if (config_.getNetworkConfig().trace_consumer_sat) {
        log->info("  per-sat consumer trace    : {} rows over {} consumer epoch(s) -> {}",
                  ctx.counters.n_cst_rows, ctx.counters.n_cst_epochs,
                  (log_dir_ / "closed_loop_sat_trace.csv").string());
    }
    // The observe-mode integer search's files, named only when armed (its totals are the
    // engine's own line below, logArObserveSummary).
    if (cl.ar_observe && cl.trace_ar_fixes) {
        log->info("  observe-mode AR traces    : {} and {}",
                  (log_dir_ / "closed_loop_ar_fixes.csv").string(),
                  (log_dir_ / "closed_loop_ar_epoch.csv").string());
    }
    // Emit-side phase-bias hold: the ON-path telemetry and both edges, printed only
    // when armed so a run with it off keeps a byte-identical summary.  `held_emissions 0` means the hold never wrote, however
    // clean the wire reads.  The cost of the decoupling edge is the |estimate - held|
    // distribution (what the hold hides) and the coupled-mark clock step (the frame
    // move it does not transfer); the re-coupling edge is the generation starts, each
    // a PB_HOLD/gen_start event the consumer refloats on.
    if (config_.getNetworkConfig().emit_pb_hold) {
        const auto& k = ctx.counters;
        auto        dev = ctx.carry.pb_hold_dev_abs_m;      // copy: run-end readout
        auto        cpl = ctx.carry.pb_hold_coupled_step_m;
        auto q = [](std::vector<double>& v, double f) -> double {
            if (v.empty()) return 0.0;
            const std::size_t i = static_cast<std::size_t>(
                std::min<double>(f * static_cast<double>(v.size()),
                                 static_cast<double>(v.size()) - 1.0));
            std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(i), v.end());
            return v[i];
        };
        const double d50 = q(dev, 0.50), d90 = q(dev, 0.90);
        const double dmax = dev.empty() ? 0.0 : *std::max_element(dev.begin(), dev.end());
        const double c50 = q(cpl, 0.50), c90 = q(cpl, 0.90);
        const double cmax = cpl.empty() ? 0.0 : *std::max_element(cpl.begin(), cpl.end());
        // The trip generations (network.emit_pb_hold_trip_generation) join the clause only
        // when armed, so an unarmed run's summary is unchanged.
        const bool trip_gen = ctx.knobs.emit_pb_hold_trip_gen;
        log->info("  pb hold, emit (PBH)       : keys {} / generations {} (first {} / gap {}{}, "
                  "max_gap_s {:.1f}) / held emissions {}; |estimate - held| p50 {:.4f} / "
                  "p90 {:.4f} / max {:.4f} m over {} samples (what the hold HIDES)",
                  k.n_pbh_keys, k.n_pbh_gen_first + k.n_pbh_gen_gap + k.n_pbh_gen_trip,
                  k.n_pbh_gen_first, k.n_pbh_gen_gap,
                  !trip_gen ? std::string{}
                  : ctx.knobs.emit_pb_hold_trip_clock_event_only
                      ? fmt::format(" / trip {}, clock events only, {} test-trip key(s) held",
                                    k.n_pbh_gen_trip, k.n_pbh_trip_test_skipped)
                      : fmt::format(" / trip {}", k.n_pbh_gen_trip),
                  config_.getNetworkConfig().emit_pb_hold_max_gap_s,
                  k.n_pbh_held_emissions, d50, d90, dmax,
                  ctx.carry.pb_hold_dev_abs_m.size());
        log->info("  pb hold, coupled (PBH)    : {} coupled clock+phase-bias mark(s) reached a "
                  "held key; de-commoned satellite clock step at those epochs p50 {:.4f} / "
                  "p90 {:.4f} / max {:.4f} m over {} sample(s) -- the measured cost of NOT "
                  "transferring a coupled frame move",
                  k.n_pbh_coupled_marks, c50, c90, cmax,
                  ctx.carry.pb_hold_coupled_step_m.size());
        // The phase-clock mode (network.emit_pb_hold_phase_clock, also the smoothed
        // hold's fallback): its ON-path telemetry.  `moved 0` means the mode never wrote.  Under the mode the
        // |estimate - held| line above measures what the hold hides with the level
        // transferred (the phase-visible wander only).
        if (config_.getNetworkConfig().emit_pb_hold_phase_clock
            || config_.getNetworkConfig().emit_pb_hold_smoothed) {
            auto st = ctx.carry.pb_hold_frz_step_abs_m;   // copy: run-end readout
            auto tt = ctx.carry.pb_hold_frz_total_abs_m;
            const double s50 = q(st, 0.50), s90 = q(st, 0.90);
            const double smax = st.empty() ? 0.0 : *std::max_element(st.begin(), st.end());
            const double t50 = q(tt, 0.50), t90 = q(tt, 0.90);
            const double tmax = tt.empty() ? 0.0 : *std::max_element(tt.begin(), tt.end());
            std::string m_final;
            net::forEach(ctx.entities.constellations, &net::ConstellationState::pb_hold_frz_M,
                         [&](System sys, double m) {
                             m_final += fmt::format("{}{} {:.4f}", m_final.empty() ? "" : ", ",
                                                    rinexLetter(sys), m);
                         });
            log->info("  pb hold, phase clock (LAH): {} held emission(s) moved by the clock "
                      "transfer (> 1 um), {} on an epoch without the satellite's clock (last "
                      "transfer reused), {} of a generation started without one (held "
                      "plainly); M advanced on {} epoch(s), final per constellation [{}] m; "
                      "|transfer step| p50 {:.4f} / p90 {:.4f} / max {:.4f} m over {} "
                      "sample(s); |transfer| p50 {:.4f} / p90 {:.4f} / max {:.4f} m over {} "
                      "sample(s); {} coupled mark(s) transferred",
                      k.n_pbh_frz_moved, k.n_pbh_frz_noclock, k.n_pbh_frz_noref,
                      k.n_pbh_frz_epochs, m_final, s50, s90, smax,
                      ctx.carry.pb_hold_frz_step_abs_m.size(), t50, t90, tmax,
                      ctx.carry.pb_hold_frz_total_abs_m.size(), k.n_pbh_frz_coupled);
        }
        // The smoothed hold (network.emit_pb_hold_smoothed): its ON-path
        // telemetry.  `0 update(s)` means no clone was ever advanced (the mode wrote
        // only the phase-clock fallback).  r reads the passed motion against its
        // stated variance; under a consistent covariance it averages 1.
        // The phase-clock line above counts the fallback's emissions.
        if (config_.getNetworkConfig().emit_pb_hold_smoothed) {
            auto xa = k.smh_xfer_abs;   // copies: run-end readout
            auto da = k.smh_diff_abs;
            auto pa = k.smh_phi_abs;
            static const char* kDeath[] = {"none", "unfactored", "stale", "parent_outside",
                                           "row_failed", "no_stash", "missed", "unlinked",
                                           "withdrawn", "disengaged", "followed", "pair_lost"};
            static_assert(sizeof(kDeath) / sizeof(kDeath[0])
                              == static_cast<std::size_t>(PbHoldCloneDeath::kCount),
                          "one name per clone death cause");
            std::string deaths;
            for (int d = 1; d < static_cast<int>(PbHoldCloneDeath::kCount); ++d)
                deaths += fmt::format("{}{} {}", deaths.empty() ? "" : ", ", kDeath[d],
                                      k.smh_deaths[d]);
            std::string rs;
            std::map<char, std::pair<double, long long>> rc;
            for (const auto& [ch, acc] : k.smh_r) {
                rs += fmt::format("{}{} h{} {:.3f} ({})", rs.empty() ? "" : ", ", ch.first,
                                  ch.second, acc.second > 0 ? acc.first / acc.second : 0.0,
                                  acc.second);
                rc[ch.first].first  += acc.first;
                rc[ch.first].second += acc.second;
            }
            std::string rall;
            for (const auto& [cc, acc] : rc)
                rall += fmt::format("{}{} {:.3f} ({})", rall.empty() ? "" : ", ", cc,
                                    acc.second > 0 ? acc.first / acc.second : 0.0, acc.second);
            const double xmax = xa.empty() ? 0.0 : *std::max_element(xa.begin(), xa.end());
            const double dmax = da.empty() ? 0.0 : *std::max_element(da.begin(), da.end());
            auto we = k.smh_defer_ep;
            const double wmax = we.empty() ? 0.0 : *std::max_element(we.begin(), we.end());
            log->info("  pb hold, smoothed (SMH), the anchor's engagement (section 9): {} "
                      "birth(s) deferred (wait p50 {:.0f} / max {:.0f} epoch(s)), {} re-birth(s) "
                      "after a disengagement; pending births waited {} stash(es) on the anchor "
                      "and {} on a stashed clock, {} dropped with their generation; {} clone(s) "
                      "killed by a withdrawal and {} by a fold off the anchored variance; {} "
                      "switch(es) to the bridge; {} held emission(s) bridged on the phase-clock "
                      "transfer",
                      k.smh_births_deferred, q(we, 0.50), wmax, k.smh_rebirths,
                      k.smh_defer_loose, k.smh_defer_nostash, k.smh_pending_dropped,
                      k.smh_deaths[static_cast<int>(PbHoldCloneDeath::Withdrawn)],
                      k.smh_deaths[static_cast<int>(PbHoldCloneDeath::Disengaged)],
                      k.smh_bridges, k.smh_held_bridged);
            log->info("  pb hold, smoothed (SMH): {} clone(s) born ({} on a pinned clock); "
                      "{} clone-epoch update(s) (terms {} S / {} D / {} "
                      "outside the block; {} orphaned deficit(s)); deaths [{}]; {} key "
                      "revert(s) to the phase-clock transfer; held emissions {} smoothed / "
                      "{} bridged / {} phase-clock after a revert; {} epoch(s) restricted to the folded keys ({} key(s) unfolded); "
                      "|transfer| p50 {:.4f} / p90 {:.4f} / max {:.4f} m; "
                      "|transfer - phase-clock transfer| p50 {:.4f} / p90 {:.4f} / max {:.4f} "
                      "m over {}; |Phi| p50 {:.4f} / p90 {:.4f} m; r = Phi^2 / (W - V_post) "
                      "mean [{}], by hour [{}]; {} emission(s) with W void (the clock left S)",
                      k.smh_births, k.smh_births_pinned, k.smh_updates,
                      k.smh_terms_s, k.smh_terms_d, k.smh_terms_outside,
                      k.smh_deficit_orphan, deaths, k.smh_reverts, k.smh_held_smoothed,
                      k.smh_held_bridged, k.smh_held_lah, k.smh_epochs_restricted, k.smh_keys_unfolded, q(xa, 0.50), q(xa, 0.90), xmax, q(da, 0.50),
                      q(da, 0.90), dmax, k.smh_diff_abs.size(), q(pa, 0.50), q(pa, 0.90),
                      rall, rs, k.smh_w_invalid);
            if (k.smh_updates == 0)
                log->warn("Network: network.emit_pb_hold_smoothed is ARMED but no "
                          "clone was advanced: every held key wrote the phase-clock transfer.");
            // The smoothed hold's rows on the clone epoch.  `0
            // epoch(s)` with the clone armed means the rows read the exact update's epoch only.
            if (ctx.knobs.carry_cpl_clone) {
                const ClockCloneCounters& cc = k.ccl;
                log->info("  pb hold, smoothed (SMH) on the clock clones (SCL): {} epoch(s) on "
                          "the clone epoch ({} clock(s) moved, {} with fewer stand-ins than "
                          "the rows' clones, {} refloat-unfolded clock(s) kept on their clone, "
                          "{} unfactored); regression unavailable on {} epoch(s); {} row(s) "
                          "re-expressed: {} clone term(s) marginalized, {} new term(s), {} "
                          "coefficient(s) without an identity dropped (|m| {:.4e}), {} clock "
                          "deficit(s) onto the pinned clock ({} orphan), variance added "
                          "{:.4e} m^2; harvest regression identical to the hold's on {} of "
                          "{} epoch(s) (max |diff| {:.3e})",
                          cc.smh_epochs, cc.smh_moved, cc.smh_partial, cc.smh_kept_unfolded,
                          cc.smh_unfactored, cc.smh_noreg, cc.smh_rows, cc.smh_clone_terms,
                          cc.smh_moved_terms, cc.smh_dropped, cc.smh_mass_dropped,
                          cc.smh_gauge_held, cc.smh_gauge_orphan, cc.smh_var_add,
                          cc.smh_reg_checked - cc.smh_reg_mismatch, cc.smh_reg_checked,
                          cc.smh_reg_maxdiff);
            }
            // The block clones (carried whenever the smoothed hold is armed), an
            // instrument of the smoothed hold: the wire never reads them.
            {
                auto pa = k.smh_pv_phi_abs;   // copies: run-end readout
                auto la = k.smh_pv_lvl_abs;
                std::string pdeaths;
                for (int d = 1; d < static_cast<int>(PbHoldCloneDeath::kCount); ++d)
                    pdeaths += fmt::format("{}{} {}", pdeaths.empty() ? "" : ", ", kDeath[d],
                                           k.smh_pv_deaths[d]);
                std::string pairs;
                for (const auto& [nm, n] : k.smh_pv_pairs)
                    pairs += fmt::format("{}{} {}", pairs.empty() ? "" : ", ", nm, n);
                std::string rds;
                for (const auto& [ch, acc] : k.smh_pv_r)
                    rds += fmt::format("{}{} h{} {:.3f} ({})", rds.empty() ? "" : ", ", ch.first,
                                       ch.second, acc.second > 0 ? acc.first / acc.second : 0.0,
                                       acc.second);
                std::string ush;
                for (const auto& [h, n] : k.smh_pv_steps_unmarked_hour)
                    ush += fmt::format("{}h{} {}", ush.empty() ? "" : ", ", h, n);
                const auto fol = [&k](PbHoldFollow f) { return k.smh_pv_follow[static_cast<int>(f)]; };
                log->info("  pb hold, smoothed, block clones (SMD), instrument: {} born ({} on a pinned clock, "
                          "{} again within a generation); pending births waited {} stash(es) on the "
                          "anchor, {} on a stashed clock, {} for phase biases on two bands, {} "
                          "dropped with their generation; pairs [{}]; {} update(s); deaths [{}]; "
                          "steps followed: {} re-reference(s), {} new anchor tenure(s), {} emitter "
                          "mark(s); {} re-reference(s) with no phase-channel mark; {} unmarked "
                          "step(s) of D above the pair's smallest emitter bar (largest {:.4f} m; by "
                          "hour [{}]); "
                          "|Phi_D| p50 {:.4f} / p90 {:.4f} m, level part |Phi_c - Phi_D| "
                          "p50 {:.4f} / p90 {:.4f} m over {}; r_D by hour [{}]",
                          k.smh_pv_births + k.smh_pv_births_pinned, k.smh_pv_births_pinned,
                          k.smh_pv_rebirths, k.smh_pv_defer_anchor, k.smh_pv_defer_nostash,
                          k.smh_pv_defer_nopair, k.smh_pv_pending_dropped, pairs,
                          k.smh_pv_updates, pdeaths, fol(PbHoldFollow::Reref),
                          fol(PbHoldFollow::Tenure), fol(PbHoldFollow::Mark),
                          k.smh_pv_reref_unmarked, k.smh_pv_steps_unmarked,
                          k.smh_pv_step_unmarked_max, ush, q(pa, 0.50), q(pa, 0.90),
                          q(la, 0.50), q(la, 0.90), k.smh_pv_lvl_abs.size(), rds);
            }
        }
    }
    // Per-channel mark scope: the ON-path telemetry.  Printed
    // only when armed, so a `sat`-scope run keeps a byte-identical summary.
    // `suppressed` is the knob's effect: 0 there means the scope narrowed nothing,
    // however clean the run reads.
    if (config_.getNetworkConfig().disc_mark_scope == "channel") {
        const auto& k = ctx.counters;
        log->info("  disc mark scope (MS)      : applied n_mark_clk {} / n_mark_cb {} / "
                  "n_mark_pb {}; n_mark_suppressed_by_scope {} (clk {} / cb {} / pb {})",
                  k.n_mark_clk, k.n_mark_cb, k.n_mark_pb,
                  k.n_mark_suppressed_by_scope, k.n_mark_suppressed_by_scope_clk,
                  k.n_mark_suppressed_by_scope_cb, k.n_mark_suppressed_by_scope_pb);
    }
    // Clock scope of a datum change (card DHH): the ON-path telemetry, printed only when
    // armed.  "events 0" on a run with a pivot handover means inert wiring.
    if (config_.getNetworkConfig().datum_change_mark_scope == "clock") {
        const auto& k = ctx.counters;
        log->info("  datum change mark scope   : events {} (constellation-epochs); clock_only {} "
                  "(max residual {:.4f} m); kept on every channel: no_history {} / over_bound {} / "
                  "few_satellites {}",
                  k.n_dms_events, k.n_dms_clock_only, k.dms_max_residual_m, k.n_dms_refused_history,
                  k.n_dms_refused_bound, k.n_dms_refused_few);
    }
    // Declared-step carry counters, the consumer's ON-path telemetry.
    // Printed only when the knob is armed, so a run with it off keeps
    // a byte-identical summary.  Closure: carried + resets == events.
    if (consumer->pbDiscCarryArmed()) {
        const auto& c = consumer->pbDiscCarryCounters();
        log->info("  pb-disc carry   : events {} (disc bumps {} + freshness flips {}) "
                  "-> pb_disc_carried {} / pb_flip_carried {}; pb_disc_reset_first_sight {} / "
                  "pb_disc_reset_basis {} / pb_disc_reset_bssd {} / "
                  "pb_disc_reset_unknown_key {}; closure {}",
                  c.events, c.disc_bumps, c.flips, c.disc_carried, c.flip_carried,
                  c.reset_first_sight, c.reset_basis, c.reset_bssd, c.reset_unknown_key,
                  c.closureHolds() ? "HOLDS" : "BROKEN");
    }
    // Every-step translation counters, the consumer's ON-path telemetry,
    // printed only when the knob is armed so a run with it off keeps a
    // byte-identical summary.  Both edges: the decoupling edge is what the ambiguity
    // absorbed (declared + undeclared, with Sigma|delta|), the re-coupling edge is
    // every cell it refused or reset, and the declared-but-empty count is the
    // population the per-channel mark scope removes.
    if (consumer->pbStepTranslateArmed()) {
        const auto& t = consumer->pbStepTranslateCounters();
        log->info("  pb step translate (PBT)   : cells {} (declared {}) -> "
                  "n_pb_translate_declared {} / n_pb_translate_undeclared {}; "
                  "sum_abs_translate_m {:.3f} (max |d| {:.3f} m); "
                  "n_pb_translate_skipped_eps {} (declared-but-EMPTY {}); "
                  "declared resets first_sight {} / basis {} / bssd {} / unknown_key {}; "
                  "undeclared refused {}; no_pair {}; closure {}",
                  t.cells, t.declared_seen, t.translate_declared, t.translate_undeclared,
                  t.sum_abs_translate_m, t.max_abs_translate_m, t.skipped_eps,
                  t.skipped_eps_declared, t.reset_first_sight, t.reset_basis,
                  t.reset_bssd, t.reset_unknown_key, t.refused_undeclared, t.no_pair,
                  t.closureHolds() ? "HOLDS" : "BROKEN");
    }
    // Ambiguity level check counters, the consumer's ON-path telemetry at
    // the re-coupling edge, printed only when the knob is armed so a
    // run with it off keeps a byte-identical summary.  The two sets of totals are read
    // from different places on purpose: the left-hand ones are the engine's own ledger
    // and the right-hand ones are what the harness drained into network_events.csv, so
    // a mismatch means an epoch's events were lost between the two (which the absence
    // of a crash would not show).
    if (consumer->ambLevelCheckArmed()) {
        const auto& a = consumer->ambLevelCheckCounters();
        const auto& k = ctx.counters;
        const bool agree = (static_cast<long long>(a.checks)   == k.n_amb_level_checks)
                        && (static_cast<long long>(a.trips_wl) == k.n_amb_level_trips_wl)
                        && (static_cast<long long>(a.trips_if) == k.n_amb_level_trips_if)
                        && (static_cast<long long>(a.refloats) == k.n_amb_level_refloats);
        log->info("  amb level check (ALC)     : mode '{}' window {} ep k {:.2f}; sats {} "
                  "/ samples {} / window restarts {} -> n_amb_level_checks {}; "
                  "n_amb_level_trips_wl {} / n_amb_level_trips_if {}; "
                  "n_amb_level_refloats {}; drained {}/{}/{}/{} -> {}",
                  config_.getAmbLevelCheckMode(), config_.getAmbLevelCheckWindowEp(),
                  config_.getAmbLevelCheckK(), a.sats, a.samples, a.restarts,
                  a.checks, a.trips_wl, a.trips_if, a.refloats,
                  k.n_amb_level_checks, k.n_amb_level_trips_wl,
                  k.n_amb_level_trips_if, k.n_amb_level_refloats,
                  agree ? "AGREE" : "MISMATCH");
    }
    // The consumer's half of the hold contract.  Printed only when a held
    // entry was seen, so an unheld run keeps a byte-identical summary.  With the
    // producer's hold armed, the absence of this line (cells 0) means the generation
    // never reached the store, a failure a clean log would not otherwise show.
    {
        const auto& p = consumer->pbHoldCounters();
        if (p.cells > 0)
            log->info("  pb hold, consumer (PBH)   : cells {} over {} held key(s) -> "
                      "first_sight {} / held {} / refloats {}; disc-counter changes "
                      "IGNORED {} (no value step under a hold); closure {}",
                      p.cells, p.keys, p.first_sight, p.held, p.refloats, p.disc_ignored,
                      p.closureHolds() ? "HOLDS" : "BROKEN");
    }
    // The consumer's half of the declaration: the latch against the
    // declared roster and the attributed freshness flips.  The harness never calls
    // RealTimeEngine::flush(), so the census is printed here; silent on a wire that
    // carries no declaration.
    consumer->logRosterConsumerSummary("closed loop");
    consumer->logPbHoldPresenceSummary("closed loop");   // held-key presence edges, silent unless armed
    consumer->logInnovationScreenSummary("closed loop");   // pre-update innovation screen, silent unless armed
    consumer->logGrossRowTestSummary("closed loop");       // pre-update gross-error test, silent unless armed
    consumer->logCodeBiasGapSummary("closed loop");        // code-bias gap response, silent unless armed
    consumer->logCovAuditSummary("closed loop");           // covariance audit, silent unless armed
    consumer->logRxSatCodeBiasSummary("closed loop");      // receiver-satellite code bias, silent unless armed
    consumer->logThreeCarrierSummary("closed loop");       // three-carrier slip test, silent unless armed
    consumer->logGfJumpSummary("closed loop");             // geometry-free jump test, silent unless armed
    consumer->logPairStepSummary("closed loop");           // pair-step slip test, silent unless armed
    consumer->logWindUpRestartSummary("closed loop");      // wind-up restart response, silent unless armed
    consumer->logUnrecordedGateSummary("closed loop");     // satellites without a stream record, silent unless armed
    consumer->logArObserveSummary("closed loop");   // observe-mode integer search totals, silent unless armed
    consumer->logArFixQualitySummary("closed loop");   // resolver endings and held integers, silent without AR
    consumer->logReinflateSummary("closed loop");   // consumer re-inflation summary
    consumer->logDatumHoldSummary("closed loop");   // keep-holds reaction (card DHH); silent unarmed
    consumer->logMarkKeepSummary("closed loop");    // single-satellite mark keep (card SMK); silent unarmed
    consumer->logUnsettledFloatSummary("closed loop");   // the unsettled float; silent unarmed
    // Consumer snapshots written beside the network history copies;
    // 0 written on an armed seed means no warm start is on offer.
    if (cl.state_snapshot)
        log->info("  consumer snapshots (CC-B) : {} written beside network history copies "
                  "(matching tow), {} skipped (consumer had not processed that tow)",
                  ctx.counters.cl_snap_written, ctx.counters.cl_snap_skipped);
    log->info("==============================================================");
    return 0;
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
