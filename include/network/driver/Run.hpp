#pragma once
/**
 * @file Run.hpp
 * @brief The network run as the epoch loop sees it: the run's references and the groups it
 *        owns.
 *
 * Application::runNetwork builds one NetworkRun right after the trace owner, in place, and
 * passes it to Application::networkProcessEpoch_ for every epoch.  It holds:
 *   - seven references to objects runNetwork declares before it and keeps alive to the run
 *     end: the run context, the configuration and its network block, the main logger, the
 *     trace owner, the setup result and the log directory;
 *   - the four driver-owned groups of network/driver/RunGroups.hpp, by value: the estimation
 *     engines (NetworkRunEngines, the owner since EP1), the emit engines, the run timing and
 *     the closed-loop tally.
 *
 * Passed as NetworkRun&, never const: C++ does not carry const through a reference member,
 * so a const run would still hand out a writable context, traces and setup, and most seams
 * write run state by design (counters, carry, traces, engines).  What a seam may not write
 * is stated by the epoch (network/driver/Epoch.hpp) and by each seam's preamble, whose lines keep
 * the frozen declarators (`const NetworkEstimator& est = run.engines.est;`).
 *
 * Neither copyable nor movable: two corroborators that runNetwork installs (the
 * prior-residual and the block-Baarda resolvers) capture the address of engines.slip_qc, and
 * the run end binds const references to the groups.
 */
#include "network/driver/RunGroups.hpp"   // NetworkRunEngines, NetworkEngineSpec, the TD1a groups
#include "network/driver/WlRunTypes.hpp"  // SubBlock
#include "config/NetworkConfigTypes.hpp"
#include <chrono>
#include <filesystem>
#include <memory>
#include <type_traits>

namespace spdlog { class logger; }

namespace GnssProcessor {

class GnssConfig;
struct NetworkConfig;
struct NetworkKnobs;
struct NetworkRunContext;
struct NetworkRunTraces;
struct NetworkSetupResult;

/**
 * @brief The network run as the epoch loop sees it: the run's references and the groups it
 *        owns (engines, emit engines, timing, closed-loop tally).
 *
 * Passed as @c NetworkRun& to every seam; neither copyable nor movable (see the file banner).
 */
struct NetworkRun {
    /**
     * @brief Binds the references and builds the owned groups from @p spec, each member at its
     * final address (no engine is copied or moved).
     *
     * @param ctx     The run context (knobs, cross-epoch carry state, service counters); must outlive the run.
     * @param config  The configuration; never written during the run.
     * @param nc      The configuration's network block (@c config.getNetworkConfig()).
     * @param log     The main logger.
     * @param traces  The trace owner: every trace stream and the run manifest.
     * @param setup   The setup result (stations, sync, emitter, product writer, consumer).
     * @param log_dir The log directory (@c Application::log_dir_): the folder of the run's logs and traces.
     * @param spec    The engines' constructor arguments, from @c networkEngineSpec.
     */
    NetworkRun(NetworkRunContext& ctx, const GnssConfig& config, const NetworkConfig& nc,
               const std::shared_ptr<spdlog::logger>& log, NetworkRunTraces& traces,
               NetworkSetupResult& setup, const std::filesystem::path& log_dir,
               const NetworkEngineSpec& spec)
        : ctx(ctx), config(config), nc(nc), log(log), traces(traces), setup(setup),
          log_dir(log_dir), engines(spec),
          emit{ NetworkEmitRebase{}, NetworkClockEmitRebase(spec.clk_rebase_cfg) } {}
    /** @brief Deleted: the run holds references and address-captured engines (see the file banner). */
    NetworkRun(const NetworkRun&) = delete;
    /** @brief Deleted: the run is not copy-assignable (reference members).
     *  @return Not applicable: the operator is deleted. */
    NetworkRun& operator=(const NetworkRun&) = delete;
    /** @brief Deleted: the run must stay at its address, so it is not movable. */
    NetworkRun(NetworkRun&&) = delete;
    /** @brief Deleted: the run is not move-assignable.
     *  @return Not applicable: the operator is deleted. */
    NetworkRun& operator=(NetworkRun&&) = delete;

    // --- The run's references ----------------------------------------------------------
    NetworkRunContext&                     ctx;      ///< Knobs (const), cross-epoch carry state, service counters.
    const GnssConfig&                      config;   ///< The configuration (Application::config_); never written during the run.
    const NetworkConfig&                   nc;       ///< Its network block, config.getNetworkConfig().
    const std::shared_ptr<spdlog::logger>& log;      ///< "main_log" (runNetwork's local `log`).
    NetworkRunTraces&                      traces;   ///< Every trace stream and the run manifest.
    NetworkSetupResult&                    setup;    ///< Stations, sync, emitter, product writer, consumer; one address for the run.
    const std::filesystem::path&           log_dir;  ///< Application::log_dir_: the folder of the logs and traces.
    // --- The groups the run owns (network/driver/RunGroups.hpp) ---------------------------
    NetworkRunEngines  engines;      ///< The estimation engines (est, carry_driver, carry_vce, prires, slip_qc).
    NetworkEmitEngines emit;         ///< Emit re-base, clock emission re-base.
    NetworkRunTiming   timing;       ///< Loop start, D0b totals, the bracket scratch, the assembly wall.
    /// The held-out consumer's integer-recovery tallies: accumulated by networkEmitStore
    /// and summarized at the run end.  The consumer is graded against the ARP-referenced truth
    /// setup.cl_truth_arp (setup owns the marker -> ARP reduction), so its ENU error is not
    /// offset by the station's antenna eccentricity.
    ClosedLoopTally    closed_loop;
};

static_assert(!std::is_copy_constructible_v<NetworkRun> && !std::is_move_constructible_v<NetworkRun>);
static_assert(!std::is_copy_assignable_v<NetworkRun> && !std::is_move_assignable_v<NetworkRun>);

/// @brief The engines' constructor arguments, a pure function of the configuration and the knobs
/// (no log line, no trace, no setup read).  Its body is the setup statements that built
/// them, cut from runNetwork; it is still one function for all the engines, which the setup
/// builders then configure.  Defined in src/core/network/driver/Run.cpp.
/// @param config_ The run's configuration (carry, variance-component and clock re-base settings).
/// @param nc      The configuration's network block (@c config_.getNetworkConfig()).
/// @param ctx     The run context; only its knob snapshot is read.
/// @return The spec that constructs @c NetworkRunEngines and the clock emission re-base: a plain
///         value, built fresh on each call.
NetworkEngineSpec networkEngineSpec(const GnssConfig& config_, const NetworkConfig& nc,
                                    const NetworkRunContext& ctx);

/// @brief Opens D0b sub-block @p b: records the wall clock and the estimator's section timers.
/// No-op unless network.trace_section_timers (NetworkKnobs::sec_timers_on).  Formerly the
/// driver closure subBegin; the body is unchanged.
/// @param run The run: the estimator's section timers are read and the sub-block's start stamps
///            in its timing group are written.
/// @param b   The sub-block being opened.
void networkSubBegin(NetworkRun& run, SubBlock b);
/// @brief Closes D0b sub-block @p b: adds its wall and timed deltas to NetworkRunTiming::sub_blocks.
/// Formerly the driver closure subEnd; the body is unchanged.
/// @param run The run: the sub-block's totals in its timing group are written.
/// @param b   The sub-block being closed; the one last passed to @c networkSubBegin.
void networkSubEnd(NetworkRun& run, SubBlock b);

struct NetworkEpoch;

/// One epoch's section-timer baseline (D0): the estimator's run-cumulative accumulators and the
/// wall clock at the epoch top.  Both members stay default (never read) when
/// network.trace_section_timers is off.  Written by networkSectionTimersBegin, read by
/// networkSectionTimersReadout; a value of one epoch.
struct EpochSectionTimers {
    NetworkNormalEquations::SectionTimers t0;        ///< est.sectionTimers() at the epoch top.
    std::chrono::steady_clock::time_point epoch_t0;  ///< The epoch wall's start.
};

/**
 * @brief The per-epoch section-timer baseline (D0): snapshots the estimator's accumulators, the
 *        wall clock and the D0b sub-block totals (timing.sec_sub_ep0).
 *
 * Inert (no clock read) unless network.trace_section_timers (NetworkKnobs::sec_timers_on).
 * The body is the frozen driver text, plus the return of the two values.
 *
 * @param run The run: reads the estimator's section timers; writes timing.sec_sub_ep0.
 * @return The baseline the readout differences against.
 */
EpochSectionTimers networkSectionTimersBegin(NetworkRun& run);

/**
 * @brief The per-epoch section-timer readout, emitted-epoch path (D0 and D0b): the epoch's
 *        kernel cost against @p sec and the per-sub-block attribution of the rest.
 *
 * Two log lines per epoch and one NetworkRunTiming::profiled_epochs count, only under
 * network.trace_section_timers (its first line).  The body is the frozen driver text.
 *
 * @param run The run: reads the estimator's section timers and timing.sub_blocks; writes
 *            timing.profiled_epochs; logs.
 * @param ep  The epoch, read: se, columns.n_present, assembly.sec_asm_ms_epoch.
 * @param sec This epoch's baseline, from networkSectionTimersBegin.
 */
void networkSectionTimersReadout(NetworkRun& run, const NetworkEpoch& ep,
                                 const EpochSectionTimers& sec);


/**
 * @brief Arms the D0 per-epoch section timers of the estimator and the carry driver, and resets them.
 *
 * Off (network.trace_section_timers unset): no clock reads, and no log line.  Setup builder:
 * called once from Application::runNetwork, in the order
 * scripts/nom3_designs/EP4_design.md section 2 states.
 *
 * @param run The network run; fills run.engines.est and run.engines.carry_driver (their timers).
 */
void networkSectionTimersArm(NetworkRun& run);

class LogManager;

/**
 * @brief Arms the run before its first epoch.
 *
 * In order: the snapshot path and fingerprint, the warm resume and its four restores (canonical signals,
 * code-bias linearization points, chain memory, station memory), the event injector, canonical-pair admission, the
 * signal roster and the ledger emit.  Setup builder: called once from
 * Application::runNetwork, in the order scripts/nom3_designs/EP4_design.md section 2 states.
 *
 * @param run The run; fills run.ctx, run.setup, run.emit and, of run.engines, carry_driver and slip_qc.
 * @param log_manager_ The application's logging manager (Application::log_manager_).
 */
void networkRunArm(NetworkRun& run, LogManager& log_manager_);

} // namespace GnssProcessor
