/**
 * @file Run.cpp
 * @brief The engines' constructor arguments (networkEngineSpec), the sub-block timer
 *        brackets (networkSubBegin, networkSubEnd), the epoch's section-timer frame and the
 *        setup arms (networkSectionTimersArm, networkRunArm) of the network run.
 */
#include "network/driver/Run.hpp"
#include "network/state/ChainMemory.hpp"   // networkChainMemoryRestore (network.resume_chain_restore)
#include "network/state/ClockStepMemory.hpp" // networkClockStepMemoryRestore
#include "network/state/StationPositionMemory.hpp" // networkStationPositionMemoryRestore
#include "network/state/StationJointMemory.hpp" // networkStationJointMemoryRestore
#include "network/state/StationMemory.hpp" // networkStationMemoryRestore (network.resume_station_memory_restore)
#include "network/driver/Epoch.hpp"          // NetworkEpoch (the readout's epoch)
#include "network/driver/ProcessTime.hpp"    // processCpuMs (beside the wall of each sub-block)
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "network/state/RunContext.hpp"     // NetworkRunContext, NetworkKnobs
#include "config/GnssConfig.hpp"         // the configuration getters called below
#include "config/NetworkConfigTypes.hpp"
#include "network/carry/CarryVce.hpp"    // NetworkCarryVce::parseComponents
#include "network/solve/Estimator.hpp"   // NetworkEstimator::sectionTimers

#include <chrono>
#include <set>
#include <string>
#include <vector>
#include "network/driver/SetupResult.hpp"
#include "network/diag/RunTraces.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/Inject.hpp"
#include "network/assembly/CanonicalPairAdmission.hpp"
#include "network/assembly/SignalRoster.hpp"
#include "network/emit/LedgerEmit.hpp"
#include "network/carry/InvariantCarryDriver.hpp"

namespace GnssProcessor {

NetworkEngineSpec networkEngineSpec(const GnssConfig& config_, const NetworkConfig& nc,
                                    const NetworkRunContext& ctx) {
    NetworkEngineSpec spec;
    // ---- The knob copies the statements below read ----
    const bool carry_invariant         = ctx.knobs.carry_invariant;
    const bool carry_innov_gate = ctx.knobs.carry_innov_gate;
    // ---- End of the declarations ----

    const double pl_q_amb      = ctx.knobs.pl_q_amb;
    const double pl_var_floor  = ctx.knobs.pl_var_floor;  // lock-in guard; 0 = off
    // Variance-component monitor for the carry rows (LS-VCE carry-q).  It
    // accumulates the post-fit carry innovations (carried − solved) into a
    // residual-form LS-VCE estimator and logs σ̂ (floor in m², rate in m²/s) per
    // family and constellation against the hand-set floors.  It feeds the solve only under
    // network.carry_vce_apply, which scales the fold variances by its estimates.  The whole path is gated on
    // carry_vce: with it off the output is byte-identical.  The estimator is seeded with the PL floor and q
    // as a weak a-priori worth about one row, which is immaterial against the
    // thousands of carry rows per epoch; the pb and cb families share that
    // PL-scale prior, which only sets the regularisation and the no-data fallback.
    const bool   carry_vce     = ctx.knobs.carry_vce;
    spec.vce_families =
        carry_vce ? NetworkCarryVce::parseComponents(config_.networkCarryVceComponents())
                  : std::vector<std::string>{};
    // The VCE monitor's constructor arguments (NetworkRunEngines::carry_vce is built from these fields).
    spec.vce_window_epochs = static_cast<double>(config_.networkCarryVceWindowEpochs());
    spec.vce_seed_floor = pl_var_floor;
    spec.vce_seed_rate = pl_q_amb;
    // The prior-residual census's constructor arguments (NetworkRunEngines::prires is built from
    // these fields).
    spec.prires_families = ctx.knobs.prires_on
            ? NetworkCarryVce::parseComponents(nc.prior_residual_families)
            : std::vector<std::string>{};
    spec.prires_window_epochs = static_cast<double>(nc.prior_residual_window_epochs);
    spec.prires_min_rows = static_cast<double>(nc.prior_residual_min_rows);
    spec.prires_report_sigma = ctx.knobs.prires_report_sigma;
    spec.prires_corrob = ctx.knobs.prires_corrob;
    // The constraint-aware global variance component uses this accumulator:
    // its prior side is the census's folded rows, and its data side comes
    // from SB_RAIM, ahead of the SB_STASH_STATUS drain.
    spec.prires_s0g = ctx.knobs.prires_s0g;
    NetworkInvariantCarryDriver::Config& carry_cfg = spec.carry_cfg;
    carry_cfg.qz = config_.networkCarryInvariantQz();
    carry_cfg.innov_gate = carry_innov_gate;
    carry_cfg.innov_k    = config_.networkCarryInvariantInnovK();
    // LS-VCE calibration of the gate threshold (σ̂₀²); requires innov_gate, rejected at
    // config load otherwise.
    carry_cfg.innov_calibrate        = carry_innov_gate && config_.networkCarryInvariantInnovCalibrate();
    // Corroboration gate on the re-tap.  The loader already forces the
    // knob false when the innovation gate is off; the && here keeps the driver Cfg
    // self-consistent on any load path.
    carry_cfg.innov_corroborate      = carry_innov_gate && config_.networkCarryInvariantInnovCorroborate();
    carry_cfg.innov_corroborate_backstop_k = config_.networkCarryInvariantInnovCorroborateBackstopK();
    carry_cfg.innov_carried_only     = carry_innov_gate && config_.networkCarryInvariantInnovCarriedOnly();
    carry_cfg.innov_calibrate_window = config_.networkCarryInvariantInnovCalibrateWindow();
    // PD-safe DD fold.  The driver half owns the install-time degenerate-block rebirth
    // and the warm-resume restore guard; the kernel half (est.setDdFoldPdSafe) owns the
    // arithmetic.  The loader already disarms it without carry_invariant; the && here
    // keeps the driver Cfg self-consistent on any load path.
    carry_cfg.pd_safe = carry_invariant && config_.networkCarryInvariantPdSafe();
    // Linearization-frame carry: carry_lin captures Σ c·x_lin per chord at every
    // harvest (write side, snapshot only).  The loader disarms it without
    // state_snapshot_carry; it is ANDed with carry_invariant here so the driver Cfg is
    // self-consistent on any load path.
    carry_cfg.carry_lin    = carry_invariant
                             && config_.getNetworkConfig().state_snapshot_carry_lin;
    NetworkClockEmitRebase::Config& clk_rebase_cfg = spec.clk_rebase_cfg;
    clk_rebase_cfg.frame_hold = ctx.knobs.clk_frame_hold;
    clk_rebase_cfg.leash_m    = config_.networkClockFrameLeashM();
    clk_rebase_cfg.jump_test  = ctx.knobs.clk_jump_test;
    clk_rebase_cfg.jump_m     = config_.networkClockDiscJumpM();
    clk_rebase_cfg.gap_jump_m = config_.networkClockDiscGapJumpM();
    return spec;
}

// === Sub-block timers: attributing the "other" bucket (network.trace_section_timers) ==
// "other" = loop wall − assembly − reduce − solve − cov-inverse − cov-consumers.  It
// was measured at ~81 % of the epoch on the 300 s GPS-only tier and scales with LOS
// count.  These per-block driver-side wall timers attribute it.  For each block,
// net = wall − Δ(reduce + solve + cov-inverse + cov-consumers) incurred inside it, so
// recon and solve time already counted in the five section timers is not counted twice:
// net is the block's own contribution to "other" (a block that reconstructs N
// stations shows its driver glue as net and its O(nₛ²) recon as cov-consumers).  The brackets are disjoint: the
// roster build, the slip scans and the pre-assembly stand before the assembly wall, the others after it.  What no
// bracket covers (other − Σ net) is logged as "unattributed".
// With the toggle off, networkSubBegin / networkSubEnd return early (no clock reads, no
// est.sectionTimers() calls), so the output is byte-identical to an untimed run.
// The sub-blocks (enum SubBlock) and their printed names (kSubBlockNames) are declared
// beside SubBlockTimer in network/driver/WlRunTypes.hpp; their run totals are
// timing.sub_blocks.
void networkSubBegin(NetworkRun& run, SubBlock b) {
    // ---- From the run ----
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTiming& timing = run.timing;
    NetworkEstimator& est = run.engines.est;
    auto& sub_wall0 = timing.sub_wall0;
    auto& sub_tmr0 = timing.sub_tmr0;
    // ---- End of the bindings ----
    if (!ctx.knobs.sec_timers_on) return;
    sub_wall0[b] = std::chrono::steady_clock::now();
    sub_tmr0[b]  = est.sectionTimers();
    timing.sub_cpu0[b] = processCpuMs();
}

void networkSubEnd(NetworkRun& run, SubBlock b) {
    // ---- From the run ----
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTiming& timing = run.timing;
    NetworkEstimator& est = run.engines.est;
    auto& sub_wall0 = timing.sub_wall0;
    auto& sub_tmr0 = timing.sub_tmr0;
    // ---- End of the bindings ----
    if (!ctx.knobs.sec_timers_on) return;
    const auto& t = est.sectionTimers();
    timing.sub_blocks[b].wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - sub_wall0[b]).count();
    timing.sub_blocks[b].timed_ms +=
        (t.reduce_ms        - sub_tmr0[b].reduce_ms)
      + (t.solve_ms         - sub_tmr0[b].solve_ms)
      + (t.cov_inverse_ms   - sub_tmr0[b].cov_inverse_ms)
      + (t.cov_consumers_ms - sub_tmr0[b].cov_consumers_ms);
    timing.sub_blocks[b].covcon_ms += t.cov_consumers_ms   - sub_tmr0[b].cov_consumers_ms;
    timing.sub_blocks[b].covcalls  += t.cov_consumer_calls - sub_tmr0[b].cov_consumer_calls;
    timing.sub_blocks[b].cpu_ms    += processCpuMs() - timing.sub_cpu0[b];
}

// ---- The epoch's section-timer frame ----
EpochSectionTimers networkSectionTimersBegin(NetworkRun& run) {
    // ---- From the run ----
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTiming& timing = run.timing;
    NetworkEstimator& est = run.engines.est;
    std::vector<SubBlockTimer>& sec_sub_ep0 = timing.sec_sub_ep0;
    // ---- End of the bindings ----
    // Per-epoch section-timer baseline.  Deltas of the estimator's run-cumulative
    // accumulators against this snapshot give this epoch's reduce, solve, cov-inverse
    // and cov-consumer cost; sec_epoch_t0 anchors the epoch wall, and
    // sec_asm_ms_epoch is filled at the assembly wall.  Inert (no clock read)
    // when the toggle is off.
    NetworkNormalEquations::SectionTimers sec_t0;
    std::chrono::steady_clock::time_point sec_epoch_t0;
    if (ctx.knobs.sec_timers_on) {
        sec_t0 = est.sectionTimers();
        sec_epoch_t0 = std::chrono::steady_clock::now();
        sec_sub_ep0 = timing.sub_blocks;   // per-epoch deltas of the sub-block run totals
    }
    return EpochSectionTimers{ sec_t0, sec_epoch_t0 };
}

void networkSectionTimersReadout(NetworkRun& run, const NetworkEpoch& ep,
                                 const EpochSectionTimers& sec) {
    // ---- From the run and the epoch: reads bind through `ep`; writes bind through the
    //      output parameters and are marked `// written`. ----
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTiming& timing = run.timing;
    NetworkEstimator& est = run.engines.est;
    std::vector<SubBlockTimer>& sec_sub_ep0 = timing.sec_sub_ep0;
    const SyncedEpoch& se = ep.se;
    const int& n_present = ep.columns.n_present;
    const double& sec_asm_ms_epoch = ep.assembly.sec_asm_ms_epoch;
    const NetworkNormalEquations::SectionTimers& sec_t0 = sec.t0;
    const std::chrono::steady_clock::time_point& sec_epoch_t0 = sec.epoch_t0;
    // ---- End of the bindings ----
    // Per-epoch section-timer readout, emitted-epoch path.  Deltas of the
    // estimator's run-cumulative accumulators against the loop-top snapshot give this
    // epoch's kernel cost.  The driver assembly wall (sec_asm_ms_epoch) covers the
    // primary produce + scatter section; reduce, solve, cov-inverse and cov-consumers
    // happen after the wall, so `other` (QC decision logic, emit, I/O, any within-epoch
    // RAIM re-solve) = total − assembly − reduce − solve − cov-inverse − cov-consumers.
    // d_estadd is the kernel est.addStation delta, a cross-cutting figure: it also
    // captures re-solve adds after the wall, so it is not a strict part of the
    // assembly wall, and it is reported separately rather than nested under it.
    if (ctx.knobs.sec_timers_on) {
        const auto& stmr = est.sectionTimers();
        const double d_total  = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - sec_epoch_t0).count();
        const double d_reduce = stmr.reduce_ms        - sec_t0.reduce_ms;
        const double d_solve  = stmr.solve_ms         - sec_t0.solve_ms;
        const double d_covinv = stmr.cov_inverse_ms   - sec_t0.cov_inverse_ms;
        const double d_covcon = stmr.cov_consumers_ms - sec_t0.cov_consumers_ms;
        const double d_estadd = stmr.add_station_ms   - sec_t0.add_station_ms;
        const std::size_t d_covcalls =
            stmr.cov_consumer_calls - sec_t0.cov_consumer_calls;
        const double d_other = d_total - sec_asm_ms_epoch - d_reduce - d_solve
                               - d_covinv - d_covcon;
        ++timing.profiled_epochs;
        log->info("Network (D0) TOW {:.1f}: total {:.1f} ms | assembly-wall {:.1f} "
                  "| reduce {:.1f} | solve {:.1f} | cov-inv {:.1f} | cov-consumers {:.1f} "
                  "({} calls) | other {:.1f} | est.addStation {:.1f} (cross-cutting) | "
                  "{} shared cols, {} stations",
                  se.time.tow, d_total, sec_asm_ms_epoch, d_reduce, d_solve,
                  d_covinv, d_covcon, d_covcalls, d_other, d_estadd,
                  static_cast<long long>(est.numShared()), n_present);

        // Per-epoch sub-block attribution of `other`.  net = wall − Δ(timed
        // sections) inside each block; Σ net should approach d_other, and the residual
        // is logged as "unattributed" (loop regions this instrument does not bracket).
        std::string d0b;
        double d0b_net_sum = 0.0;
        for (int b = 0; b < SB_COUNT; ++b) {
            const double net = (timing.sub_blocks[b].wall_ms  - sec_sub_ep0[b].wall_ms)
                             - (timing.sub_blocks[b].timed_ms - sec_sub_ep0[b].timed_ms);
            d0b_net_sum += net;
            d0b += fmt::format("{}={:.1f} ", kSubBlockNames[b], net);
        }
        log->info("Network (D0b) TOW {:.1f}: other-net ms [ {}] Σnet {:.1f} | other {:.1f} "
                  "| unattributed {:.1f}",
                  se.time.tow, d0b, d0b_net_sum, d_other, d_other - d0b_net_sum);
    }
}

// Setup builder; documented at its declaration in network/driver/Run.hpp.
void networkSectionTimersArm(NetworkRun& run) {
    // ---- From the run ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkInvariantCarryDriver& carry_driver = run.engines.carry_driver;
    NetworkEstimator& est = run.engines.est;
    // ---- End of the bindings ----
    // === Per-epoch section timers (network.trace_section_timers) =====
    // Arms the estimator's wall-clock accumulators around assembly, reduce, solve, the
    // shared-covariance full inverse and the per-station covariance consumers, so a
    // profiling run shows which term dominates the per-epoch cost (and so which scaling
    // lever is worth pulling).  The estimator accumulates continuously across the
    // run; the driver snapshots it per epoch for the per-epoch delta line and reads the
    // run total at exit.  Off (default): no clock reads, byte-identical.  The toggle is
    // ctx.knobs.sec_timers_on.
    est.setPerfTiming(ctx.knobs.sec_timers_on);
    est.resetSectionTimers();
    // The carry driver's per-op timers are armed on the same toggle.  They split
    // the SB_DDBUILD and SB_INSTALL wall brackets into basis projection, posterior
    // read-back and innovation gate (the dense K² operations).
    // Byte-identical off.
    carry_driver.setPerfTiming(ctx.knobs.sec_timers_on);
    carry_driver.resetPerfTimers();
    // The run totals the driver keeps (the assembly wall and the profiled-epoch count)
    // are timing.asm_wall_ms and timing.profiled_epochs.
    if (ctx.knobs.sec_timers_on)
        log->info("Network (D0): per-epoch section timers ARMED "
                  "(assembly / reduce / solve / cov-inverse / cov-consumers).");
}

// Setup builder; documented at its declaration in network/driver/Run.hpp.
void networkRunArm(NetworkRun& run, LogManager& log_manager_) {
    // ---- From the run ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const NetworkConfig& nc = run.nc;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const std::filesystem::path& log_dir_ = run.log_dir;
    NetworkSetupResult& setup = run.setup;
    MultiRinexSync& sync = *run.setup.sync;
    std::vector<NetStation>& stations = run.setup.stations;
    NetworkProductEmitter& emitter = *run.setup.emitter;
    NetworkInvariantCarryDriver& carry_driver = run.engines.carry_driver;
    // The emit-layer engines (network/driver/RunGroups.hpp), run by networkEmitStore on every
    // emitted epoch:
    //  - the emit-layer frame re-base (ctx.knobs.emit_rebase_on).  It
    //    re-references the emitted per-(sat,σ) phase biases onto the previous emission
    //    frame, so the per-epoch gauge churn of the freely re-realized eq34 datum does not
    //    send the consumer spurious ambiguity resets; the integer step of a genuine
    //    reference-path slip is left intact, so the emitter jump test still fires.  On by
    //    default when carry_invariant is armed; the off path is
    //    carry_invariant=false, which never touches the engine (byte-identical).
    //  - the clock emission re-base: the common-mode frame hold (clk_frame_hold) and
    //    the per-satellite step marks (clk_jump_test).  Both knobs are off by default, so
    //    rebaseEpoch is never called (byte-identical).  It affects outputs only: the solve
    //    is byte-identical even when armed.
    NetworkEmitEngines& emit_engines = run.emit;
    // ---- End of the bindings ----
    // === State snapshot and warm resume ============================
    // Separate from the product-file replay path: the snapshot restores the producer's
    // in-memory cross-epoch state, while NetworkProductIO replay reproduces every
    // discontinuity counter without a snapshot.  With the path empty (default) the
    // snapshot and resume calls below do nothing, so the output is byte-identical.
    auto& snap_path = ctx.carry.snap_path;
    if (!nc.state_snapshot_path.empty()) {
        snap_path = nc.state_snapshot_path;
        if (snap_path.is_relative()) snap_path = log_dir_ / snap_path;
    }
    networkSnapshotFingerprint(ctx, config_, stations);
    networkTryWarmResume(ctx, config_, sync, emitter, carry_driver, log,
                         &emit_engines.clk_rebase,  // the clock re-base's held frame is restored too,
                         &emit_engines.rebase);     // as is the phase-bias emit re-base
    // Applies the canonical-signal latch the resume just staged.  This
    // happens here rather than inside networkTryWarmResume because the latch lives in
    // each station's PppModel and the roster is in scope only in the driver.  It must
    // precede the first epoch, which locks the latch.  Inert unless
    // network.resume_signal_canon_restore is armed and a warm resume staged rows.
    networkRestoreCanonicalSignals(ctx, config_, stations, log);
    // Hands the resume's stashed code-bias linearization points to the station
    // parameter sets.  This is the only window for it: the one-shot
    // first-epoch code-bias seed latch closes at each station's first
    // networkBirthLocalStates.  A no-op unless the resume stashed code-bias rows.
    networkApplyRxCbLinRestore(ctx, config_, stations, log);
    // Puts back the chain memory section the resume staged (network.resume_chain_restore), when its own fingerprint
    // matches this run's: the chain's tree memory, the ring fix's links and maps, the emitter's held-value state, and
    // the saved group-delay latch in place of this leg's own.  It needs the setup, so it runs here, before the first
    // epoch; a no-op when nothing was staged.
    networkChainMemoryRestore(run);
    // Puts back the station memory section the resume staged (network.resume_station_memory_restore), when its own
    // fingerprint matches this run's: the slip channel's epoch counter and, per station, the wind-up accumulator (the
    // first epoch continues the writer's unwrapped angles), slip history, gross line-of-sight states, verdict and
    // adopted coordinate.  The models are in scope only here, before the first epoch; a no-op when nothing was staged.
    networkStationMemoryRestore(run);
    // Puts back what the satellite clocks' measured steps left behind: the value each reference clock is pinned at, on which the restored
    // clocks stand.  A no-op when nothing was staged.
    networkClockStepMemoryRestore(run);
    // Puts back the position each station had learned, about the coordinate it is held at: after the station memory, which moves an
    // adopted station's.  A no-op when nothing was staged.
    networkStationPositionMemoryRestore(run);
    // Puts back the stations' joint covariances and the receiver phase biases and phase colours: last, for it gives the values the parts
    // before have put back their places in the matrices.  A no-op when nothing was staged.
    networkStationJointMemoryRestore(run);
    // Event harness: arms the scripted-fault schedule.  It
    // comes after the warm resume because the injector is outside the resume
    // fingerprint, and its "ARMED" banner must not be mistaken for restored state.
    // Unarmed (network.inject absent), the injection seams in the epoch loop do nothing.
    // The setup is handed over for the kinds that act on it (a station's held
    // coordinate, the broadcast health series).
    networkInjectArm(ctx, config_, log_manager_, log, &setup);
    // Canonical-pair admission: sizes the per-station canonical-latch cache from the
    // producer roster.  Disarmed, that cache stays empty and the seam is unreachable.
    networkCanonicalPairArm(ctx, config_, static_cast<int>(stations.size()));
    // Signal roster and arc ledger: sizes the roster's
    // per-station caches, resolves the arc ledger's horizon from the readers' own gap
    // windows, and records the station names.  Every network run sets them up;
    // network.signal_roster switches the ledger's trace only.
    networkSignalRosterArm(ctx, config_, log, stations);
    // Emitter read against the ledger, and the wire declaration.  Disarmed
    // (network.ledger_emit absent), the rest of ctx.ledger_emit is untouched and
    // all three seams are unreachable.
    networkLedgerEmitArm(ctx, config_, log);
}

} // namespace GnssProcessor
