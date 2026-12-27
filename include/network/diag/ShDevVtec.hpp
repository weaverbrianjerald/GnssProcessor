#pragma once
/**
 * @file ShDevVtec.hpp
 * @brief Network producer epoch block: spherical-harmonic (SH) deviation carry Kalman
 *        filter and the co-estimated VTEC-coefficient trace (network_vtec_sh.csv).
 *
 * Returns void and is self-contained (it produces no locals the caller reads
 * afterwards).  The caller keeps the networkSubBegin/End(SB_SHDEV_VTEC) brackets.
 */

#include "network/driver/SetupResult.hpp"
#include "common/PppObservation.hpp"
#include "common/PppUtils.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Sbasis.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <Eigen/Core>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

class GnssConfig;
class NetworkCarryVce;      // network/carry/CarryVce.hpp, included in the .cpp only
struct NetworkRunContext;   // network/state/RunContext.hpp, included in the .cpp only
struct NetworkRunTraces;    // network/diag/RunTraces.hpp, included in the .cpp only

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp

/**
 * @brief Advance the SH-deviation carry Kalman filter and emit the co-estimated
 *        VTEC-coefficient trace for this epoch.  Folds the shared solution's SH-field
 *        deviation into the persistent per-LOS (station|satellite) carry
 *        (net::LosState::sh_dev in @c ctx.entities); that update runs only when
 *        @c ctx.knobs.sh_dev_on, and is a no-op otherwise.  Independently of that switch,
 *        writes one row per SH coefficient to the VTEC-coefficient trace when that trace is
 *        open and an SH model exists.  The caller keeps the networkSubBegin/End(SB_SHDEV_VTEC) brackets.
 *
 * The definition binds each name it uses from the run and the epoch in its preamble.
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces). Read: run.setup (setup; its models and stations), run.config (config_),
 *            run.log (log), run.engines.est (est).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se), ep.solve.x_s
 *           (x_s), ep.solve.plan (plan), ep.assembly.asm_res (asm_res),
 *           ep.assembly.est_index_of (est_index_of), ep.pass_a.modeled (modeled).
 */
void networkShDevVtec(NetworkRun& run, const NetworkEpoch& ep);

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the SH deviation carry.
 *
 * The per-LOS SH deviation carry: warm harvests and its entries.
 *
 * Gate: returns 0 at once unless `sh_dev_on`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkShDevCarryRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

struct EpochPassA;              // network/driver/Epoch.hpp
struct EpochAssembly;           // network/driver/Epoch.hpp

// ---- PASS B serial stages, declarations ----

/**
 * @brief Ages the SH-deviation carry once per epoch, before PASS B's parallel produce reads it.
 *
 * Every (station, satellite) in this epoch's slip funnel is erased (a raw-confirmed slip) or,
 * under estimation.global_vtec_sh.rep_error_d5_keep, re-tapped to steady state (an entry no raw
 * detector confirmed); every entry is then GM-aged to this epoch and dropped past 5 tau; when
 * rep_error_demean is armed the de-mean removes the information-weighted common mode.
 * No-op unless NetworkKnobs::sh_dev_on.  Serial, called by networkPassB_.
 *
 * @param run The run (network/driver/Run.hpp). Bindings: run.ctx (ctx), run.setup (setup).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se),
 *           ep.funnel.carry_slipped_ambs (carry_slipped_ambs), ep.funnel.carry_slipped_raw
 *           (carry_slipped_raw).
 */
void networkShDevCarryAge(NetworkRun& run, const NetworkEpoch& ep);

// ---- End of the PASS B serial stages, declarations ----

/// @brief Run-scope counters of ShDevVtec, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct ShDevVtecCounters {
    // Run-end counters (inert wiring shows only through them): warm-prior harvests, cold seeds, slip-funnel
    // resets, and harvests without information (V̂ ≥ P_pred + f²: the variance stays, the level still moves).
    long long shdev_warm_total = 0,          ///< harvests that found a carried entry and updated it (entry time already set)
              shdev_cold_total = 0,          ///< harvests that seeded a fresh entry at steady state (no carried entry)
              shdev_slip_resets_total = 0,   ///< carried entries erased by a slip (raw-confirmed, or any funnel slip when the d5 keep is off)
              shdev_nodata_total = 0;        ///< harvests carrying no information (V-hat at or above the carried variance plus floor)
    // De-mean: epochs the global de-mean applied, station-mean removals, and
    // Σ|g| for the run-end mean |g|.
    long long shdev_demean_epochs_total = 0,  ///< epochs in which the global de-mean applied
              shdev_demean_sta_total = 0;     ///< station-mean removals summed over those epochs
    double    shdev_demean_abs_g_sum = 0.0;   ///< sum over de-mean epochs of |g| (global common mode, TECU); divide by the epoch count for the mean
    // Re-taps without a raw-confirmed slip that kept the level (variance re-tap) instead of
    // erasing it.  shdev_slip_resets_total then counts actual erases only.
    long long shdev_d5_keeps_total = 0;   ///< entries kept (variance re-tapped to steady state) after an unconfirmed re-tap
};

} // namespace GnssProcessor
