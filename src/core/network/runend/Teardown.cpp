/**
 * @file Teardown.cpp
 * @brief Implementation of @ref networkTeardown, the network producer's run end: the walk of
 *        the declared run-end reports (network/runend/RunEnd.hpp) and the exit code.
 *
 * This file once held the whole run end, one function of 7 189 lines;
 * its sections now live beside the subsystems they report, and this function only orders
 * them.  scripts/nom_td_cut.py wrote the function below; it is edited by hand since, and the
 * proof scripts/nom_td_verify.py names files of the older layout, so it no longer applies.
 */

#include "network/runend/Teardown.hpp"

#include "config/NetworkConfigTypes.hpp"
#include "network/state/RunContext.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/ProcessTime.hpp"   // processCpuMs
#include "network/driver/RunGroups.hpp"

#include <spdlog/spdlog.h>

#include <chrono>

namespace GnssProcessor {

// ---- Written by scripts/nom_td_cut.py; the row call edited by hand in step TD2 ----

int networkTeardown(const NetworkRunContext& ctx,
                    const GnssConfig& config_,
                    const std::shared_ptr<spdlog::logger>& log,
                    NetworkRunTraces& traces,
                    NetworkSetupResult& setup,
                    const NetworkRunEndInputs& run) {
    // The epoch-loop wall, from run.timing.loop_begin (taken just before the estimator is configured, so the warm
    // resume and the code-bias census are in it), measured once before any report runs.  The timing report, the
    // manifest's complete record and the run-summary CSV read this one value.
    const double loop_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - run.timing.loop_begin).count();
    const double loop_cpu_ms = processCpuMs() - run.timing.loop_begin_cpu_ms;
    const NetworkRunEndView view{ctx, config_, log, traces, setup, run, loop_ms, loop_cpu_ms};

    // Every report, in the declared order.  A report returns 0, or a verdict for the exit
    // code; a later non-zero verdict replaces an earlier one, so the table's order is the
    // precedence (the injection verdict over the joint-block PD-fallback bar).
    int verdict = 0;
    for (const NetworkRunEndRow& row : kNetworkRunEndReports) {
        const int rc = networkRunEndCallRow(row, view);   // with its heading line (TD2)
        if (rc != 0) verdict = rc;
    }

    // A run that emitted nothing failed, whatever the reports returned.  Checked after the
    // walk, so every report, the injection clause and the other tail reports among them, is
    // on record for a run that produced nothing.  The fast process emits no epoch: its measure is the clocks it solved.
    if (ctx.carry.fast_engine != nullptr) {
        if (ctx.counters.fe_solved > 0) return verdict;
        log->error("Network (fast process): no epoch had its satellite clocks solved.  Is {} the folder a run wrote with "
                   "network.solve_hand_over_dir, over the same epochs and stations?",
                   config_.getNetworkConfig().fast_engine.hand_over_dir);
        return 1;
    }
    if (ctx.counters.n_emitted == 0) {
        log->error("Network: produced ZERO solution epochs. Common causes: stations "
                   "do not overlap in time; the local nuisance block is rank-"
                   "deficient (disable receiver code-bias / phase-clock estimation "
                   "for the network config); or the shared datum is under-specified — "
                   "a near-null W6 code-bias direction withholds every epoch when sparse "
                   "(often BeiDou) satellites register OSB columns with < 2 IF-pinnable "
                   "signals.  Arm the run-latched admission census (network.cb_admission; "
                   "tune network.cb_admission_min_stations / _census_epochs) so those "
                   "pairs stay station-local sponges, and confirm >= 2 overlapping stations.");
        return 1;
    }
    return verdict;
}

// ---- End of the generated region ----

} // namespace GnssProcessor
