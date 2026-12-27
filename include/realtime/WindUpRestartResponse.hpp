#pragma once
/**
 * @file WindUpRestartResponse.hpp
 * @brief The user's response to a restart of the phase wind-up accumulator: which ambiguities it re-floats
 *        (key @c estimation.cycle_slip.windup_restart_refloat; armed without the key by the waiting queue,
 *        @c network.closed_loop.epoch_wait_s above 0).
 *
 * In accumulated mode (@c estimation.accumulate_phase_windup) the wind-up of a satellite is unwrapped from the last
 * epoch the model saw it (GnssCorrections::computePhaseWindUp).  After more than
 * @c estimation.phase_windup_max_gap_s without it, the accumulator restarts from the raw angle, and the modelled
 * wind-up steps by a whole number of cycles, the same number on every band of the satellite.  The phase itself is
 * continuous: no loss-of-lock bit is raised and no slip test sees a step, but every integer the user holds on that
 * satellite is now wrong by that number.  A restart of a reference satellite of the between-satellite differences
 * steps every pair of its system.  The accumulator records each restart in its ledger (GnssCorrections::wuRestarts).
 *
 * The response re-floats (resets) every ambiguity of a restarted satellite, and every ambiguity of a restarted
 * reference satellite's system.  This file holds the choice of the ambiguities, as a plain value function tested
 * without an engine; the engine seam (@c RealTimeEngine::respondToWindUpRestarts_, RealTimeEngineWindUpRestart.cpp) reads
 * the ledger, resets what this function names, logs one line per restart with the satellite named, and clears the
 * ledger.  The network's own response to the same ledger is @c network.cycle_slip.windup_restart_refloat.
 */

#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// One restart of the accumulator, as the ledger records it.
struct WindUpRestartEntry {
    std::string sat;     ///< Satellite identifier ("G09").
    double gap_s{ 0.0 }; ///< Time since the accumulator last saw the satellite (s); negative for epochs out of order.
};

/// What the response does for one restart.
struct WindUpRestartTarget {
    std::string sat;                 ///< The restarted satellite.
    double gap_s{ 0.0 };             ///< Its gap (s).
    bool reference{ false };         ///< A reference satellite: its system is re-floated.
    bool within_system{ false };     ///< Its system was re-floated by a restarted reference of this epoch.
    std::vector<std::string> keys;   ///< Ambiguity keys to re-float, each named by one target only.
};

/// Run-end counters of the response and of the accumulator's walk through skipped epochs.
struct WindUpRestartCounters {
    long long restarts{ 0 };            ///< Restarts met (one per satellite and drain).
    long long reference_restarts{ 0 };  ///< Of those, of a reference satellite (its system re-floated).
    long long within_system{ 0 };       ///< Of those, of a satellite whose system a reference's restart re-floated.
    long long refloated{ 0 };           ///< Ambiguities re-floated.
    long long none_live{ 0 };           ///< Restarts that found no ambiguity in the state to re-float.
    long long walk_epochs{ 0 };         ///< Skipped network epochs the accumulator walked through.
    long long walk_satellites{ 0 };     ///< Satellite-epochs walked (a satellite whose orbit was found).
};

/**
 * @brief The ambiguities to re-float for this drain's restarts.
 *
 * The references are taken first, in the order given: each claims every key of its system (the system of a
 * satellite is its identifier's first letter).  Each other restart then claims the keys of its own satellite that no
 * target has claimed; a satellite whose system a reference claimed is marked @c within_system and claims nothing.
 * A key is named once.  A restart with no key in the state yields an empty list (counted as none live).
 *
 * @param restarted     This drain's restarts, in the ledger's order (by satellite).
 * @param references    The reference satellites of the between-satellite differences (empty for an undifferenced
 *                      user).
 * @param ambiguity_keys The ambiguity keys in the state (StateKeys::makeAmbiguityKey form).
 * @return One target per restart, references first, then the others in the given order.
 */
std::vector<WindUpRestartTarget> windUpRestartTargets(const std::vector<WindUpRestartEntry>& restarted,
                                                      const std::set<std::string>& references,
                                                      const std::vector<std::string>& ambiguity_keys);

} // namespace GnssProcessor
