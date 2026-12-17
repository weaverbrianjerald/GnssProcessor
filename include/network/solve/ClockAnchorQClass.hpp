#pragma once
/**
 * @file ClockAnchorQClass.hpp
 * @brief The satellite clock anchor's rate classes by block or by satellite (@c network.clock_anchor_q_classes).
 *
 * One anchored random-walk rate, @c network.clock_anchor_q, serves every satellite clock by default.  The rate is
 * the walk the anchored carry allows in one step, sqrt(q dt), so it must match the clock's own quietness: a
 * satellite whose clock (or whose broadcast clock correction) walks 20 to 40 mm in 30 s against an anchor of 15 mm
 * trips the guard or bends the solution around the prior, while a quiet clock under a loose rate gives the anchor
 * nothing to do.  A class gives the satellites of one block, or the satellites it names, their own rate.
 *
 * Every reader of the anchored rate takes the satellite's own rate through @ref GnssProcessor::networkClockAnchorQ
 * "networkClockAnchorQ":
 *  - the anchored fold's increment (clockAnchorFoldDecide, network/solve/ClockAnchor.cpp), so the clock's own
 *    variance and the exact coupling rows, which re-form the same decision (carryFoldVarEff), see the same rate;
 *  - the pinned pivot's walk in the pivot frame (networkCarryPivotFrame, network/state/CarryDisposition.cpp): the
 *    walk every other clock of the constellation inherits is the pivot's own class rate;
 *  - the clock-level monitor's prior contrast (network/solve/ClockLevel.cpp).
 *
 * Precedence: a satellite named in a list class takes the first list naming it; else the first block class of its
 * constellation whose block it has; else @c network.clock_anchor_q.  The block of a satellite is its antenna file's
 * entry valid at the run's start, resolved once at setup into the satellite entity's @c block field by the same
 * function as the phase-bias classes (networkResolveSatelliteBlocks, network/carry/PhaseBiasQClass.hpp), and
 * compared without spaces and in upper case ("BLOCK IIR-M" matches the label "BLOCKIIR-M").  With the key empty
 * nothing is resolved, every lookup returns @c network.clock_anchor_q, and the run is byte-identical.
 */

#include "config/NetworkConfigTypes.hpp"   // NetworkClockQClass
#include "network/state/Entities.hpp"      // net::SatTable

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;

/**
 * @brief The anchored random-walk rate of one satellite clock (m^2/s).
 *
 * @param classes   The armed classes (@c NetworkKnobs::cta_q_classes); empty: @p q_default for every satellite.
 * @param sats      The satellite table (its @c block field, written at setup).
 * @param sat       The satellite ("G27").
 * @param q_default The rate of every other satellite (@c network.clock_anchor_q).
 * @return The rate of the first list class naming @p sat; else of the first block class of its constellation whose
 *         block it has; else @p q_default (no class, a satellite without a resolved block, an empty name).
 */
double networkClockAnchorQ(const std::vector<NetworkClockQClass>& classes, const net::SatTable& sats,
                           const std::string& sat, double q_default);

/**
 * @brief Setup builder: resolve the blocks the armed block classes need, and log every class as armed.
 *
 * For every constellation a block class names: the satellites' blocks (networkResolveSatelliteBlocks).  Logs one
 * line per class: its rate, the walk it allows in 30 s, and the satellites it covers.  A block class that covers no
 * satellite is a warning (a block name the antenna file does not use at the run's start); so is a satellite of a
 * list class that a block class also covers (the list wins, as documented, but the overlap is named).  Returns at
 * once with no class armed (the anchor off included: the knob snapshot leaves the classes empty).
 *
 * @param run The run (its context, configuration, setup and logger).
 */
void networkClockAnchorQClassArm(NetworkRun& run);

}  // namespace GnssProcessor
