#pragma once
/**
 * @file CovarianceIdentityCounters.hpp
 * @brief The run tallies of the covariance identity check (network/diag/CovarianceIdentity.hpp), a
 *        base of NetworkServiceCounters.
 *
 * Kept apart from CovarianceIdentity.hpp so that the run context, which every network translation
 * unit includes, carries only these tallies: the check's memory of the last kept epoch is held
 * through a pointer to a type the run context never needs complete.
 */

#include <limits>
#include <memory>
#include <string>

namespace GnssProcessor {

struct CovarianceIdentityMemory;   // network/diag/CovarianceIdentity.hpp

/// Run-scope counters and memory of the covariance identity check, a base of NetworkServiceCounters
/// (network/state/RunContext.hpp).  All zero, and no memory, unless
/// network.trace_covariance_identity is armed.
struct CovarianceIdentityCounters {
    std::shared_ptr<const CovarianceIdentityMemory> cvi_memory;   ///< What the last kept epoch left (null before the first).
    long long cvi_epochs{0};             ///< Epochs the check ran on.
    long long cvi_epochs_compared{0};    ///< ...of which it formed the honest step.
    long long cvi_epochs_no_memory{0};   ///< ...with no memory of the epoch the border stash belongs to, or no exact update formed (the first epoch, a stash that was not valid or did not factor, the epoch after an exception).
    long long cvi_epochs_no_rows{0};     ///< ...with a memory and no carried row that continues it (the carry's warm-up, the first epoch after a stop).
    long long cvi_epochs_replayed{0};    ///< ...whose stations were rebuilt inside the solve, so their assembled rows are not the solved ones: not compared.
    long long cvi_epochs_failed{0};      ///< ...whose common step or border normals did not factor, or that threw.
    long long cvi_stations{0};           ///< Station-epochs compared (a wet-delay column and a formed honest step).
    long long cvi_below_08{0};           ///< ...with a ratio below 0.8.
    long long cvi_below_05{0};           ///< ...with a ratio below 0.5.
    long long cvi_above_125{0};          ///< ...with a ratio above 1.25 (information lost).
    long long cvi_rows{0};               ///< Carried rows matched with what the last epoch left.
    long long cvi_epochs_other_border{0};   ///< Epochs whose border prior was not the last epoch's covariance plus the noise (a change of the clock pivot, a diagonal fallback, a clock prior the clock guard took back): not compared.
    long long cvi_fallbacks_seen{0};     ///< The dense fold's fallbacks and the clock guard's second solves already counted by the engine.
    long long cvi_rows_absent{0};        ///< States a station left at the last epoch that have no row now (erased, refused, past their horizon): not read.
    long long cvi_rows_cut{0};           ///< Carried rows an event response had cut loose from the border: compared through their whole variance.
    long long cvi_rows_older{0};         ///< Carried rows of a station that returns, left at an older epoch: taken as they entered.
    long long cvi_rows_unmatched{0};     ///< Carried rows with no counterpart in what the station left: taken as they entered.
    long long cvi_rows_shrunk{0};        ///< Matched rows that entered with less variance than the last epoch left them.
    long long cvi_station_failed{0};     ///< Station-epochs whose honest rows did not factor: taken as they entered.
    long long cvi_loose_epochs{0};       ///< Compared epochs with at least one clock folded loose.
    double    cvi_older_ratio_min{std::numeric_limits<double>::infinity()};   ///< A returning station's smallest ratio of its covariance given the border to the one it had left.
    double    cvi_ratio_min{std::numeric_limits<double>::infinity()};   ///< The lowest ratio of the run.
    std::string cvi_ratio_min_station;   ///< Its station.
    double    cvi_ratio_min_tow{0.0};    ///< Its time of week (s).
    double    cvi_held_ratio_min{std::numeric_limits<double>::infinity()};   ///< The lowest ratio over the epochs with every clock held.
    std::string cvi_held_ratio_min_station;   ///< Its station.
    double    cvi_held_ratio_min_tow{0.0};    ///< Its time of week (s).
    double    cvi_engine_diff_max{0.0};  ///< The largest relative difference between the check's own reading of the engine's variance and the estimator's.
    double    cvi_wall_ms{0.0};          ///< Wall time spent in the check (ms).
};

}  // namespace GnssProcessor
