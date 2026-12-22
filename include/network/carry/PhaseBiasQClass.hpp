#pragma once
/**
 * @file PhaseBiasQClass.hpp
 * @brief The satellite phase bias's process-noise classes by (block, band) (@c network.sat_phase_bias_q_classes).
 *
 * One random-walk rate, @c filter.process_noise.sat_phase_bias_q, serves every satellite phase-bias column by
 * default.  A class gives the columns of one block's satellites on one band their own rate: the first entry is GPS
 * Block IIF band 5, whose L5 phase bias moves with the orbit (card L5T addendum 2: a rate out of the shadow, larger
 * and bounded in the shadow hour, the envelope 6.0e-7 m^2/s as L5 phase), while Block III's is flat.  The rate
 * enters the shared carry's time update (the disposition's fold, network/state/CarryDisposition.cpp) and the
 * coupling rows' time update (CouplingRowBuilder::couplingQ), the two places the border phase bias is inflated.
 *
 * The block of a satellite is its antenna file's entry valid at the run's start (Antenna::selectSatelliteEntry, the
 * same selection as the satellite PCO), its block label read as the attitude law reads it
 * (SatAttitude::blockAttitudeLaw: "BLOCKIIF" from "G08_BLOCKIIF_G048"), resolved once at setup into the satellite
 * entity's @c block field; a class's block matches with spaces removed and in upper case ("BLOCK IIF").  With the key
 * empty, byte-identical: nothing is resolved here, and a lookup returns the default or a drifting satellite's rate.
 */

#include "config/GnssConfigTypes.hpp"   // NetworkPbQClass
#include "config/NetworkConfigTypes.hpp"
#include "network/state/Entities.hpp"   // net::SatTable

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;

/**
 * @brief The random-walk rate of one satellite phase-bias column (m^2/s).
 *
 * @param classes   The armed classes (@c NetworkKnobs::pb_q_classes); empty: the drift's rate or @p q_default.
 * @param sats      The satellite table (its @c block field, written at setup).
 * @param sat       The satellite ("G08").
 * @param signal    The phase signal of the column ("L5Q"); its second character is the band digit.
 * @param q_default The rate of every other column (@c filter.process_noise.sat_phase_bias_q).
 * @return The in-run rate when the satellite is in the band-5 drifting state and the column is on band 5
 *         (network.sat_phase_bias_drift, network/carry/PhaseBiasDrift.hpp); else the rate of the first class
 *         whose system, block and band match the column; @p q_default otherwise
 *         (no class, a satellite without a resolved block, a malformed signal).
 */
double networkPhaseBiasQ(const std::vector<NetworkPbQClass>& classes, const net::SatTable& sats,
                         const std::string& sat, const std::string& signal, double q_default);

/**
 * @brief A block name as compared: spaces removed, upper case ("BLOCK IIF" and the antenna label "BLOCKIIF" match).
 *
 * @param b A block name, from a class or from the satellite entity's @c block field.
 * @return The comparison key.
 */
std::string networkBlockKey(const std::string& b);

/**
 * @brief Resolve the block of every satellite of one constellation into the satellite entity's @c block field.
 *
 * PRN 1 to 63 of @p system: the antenna file's entry valid at @p window_t0_s (Antenna::selectSatelliteEntry, the
 * same selection as the satellite PCO), its block label read as the attitude law reads it
 * (SatAttitude::blockAttitudeLaw).  A satellite without an entry gets no block.  Shared by the phase-bias classes
 * and the clock anchor's classes (network/solve/ClockAnchorQClass.hpp); resolving a constellation twice writes the
 * same labels.
 *
 * @param sats        The satellite table (written: its @c block field).
 * @param system      The constellation letter ('G').
 * @param window_t0_s The processing window's start (continuous GPS seconds).
 */
void networkResolveSatelliteBlocks(net::SatTable& sats, char system, double window_t0_s);

/**
 * @brief Setup builder: resolve each satellite's block once, for the armed classes, and log the classes as armed.
 *
 * For every constellation a class names, PRN 1 to 63: the antenna file's entry valid at the processing window's
 * start (@c NetworkSetupResult::window_t0_s); a satellite with an entry gets its block label in the satellite entity's
 * @c block field.  Logs one line per class: its rate, the satellites it covers and the band.  A class that covers
 * no satellite is a warning (a block name the antenna file does not use).  Returns at once with no class armed.
 *
 * @param run The run (its context, configuration, setup and logger).
 */
void networkPhaseBiasQClassArm(NetworkRun& run);

}  // namespace GnssProcessor
