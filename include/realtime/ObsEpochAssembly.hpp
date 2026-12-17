#pragma once
/**
 * @file ObsEpochAssembly.hpp
 * @brief The observation blocks of one receiver joined into epochs by time, for the live user of a network-mode file
 *        (app/ClosedLoopUser.hpp).
 *
 * A Septentrio receiver logs one epoch in several blocks: Meas3Ranges every second (one per antenna; the auxiliary
 * antenna's decodes to nothing) and MeasEpoch at its own interval, at the same time as a Meas3Ranges block.  The blocks
 * of one time are joined into one epoch: a satellite's first block gives its values, a later block adds the
 * observables it lacks and ORs the loss-of-lock flags of the ones both hold (Meas3Ranges derives the loss of lock from
 * the lock time; MeasEpoch carries only the half-cycle flag).  A block of a later time completes the epoch.
 */

#include "rinex/RinexParser.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace GnssProcessor {

/// One epoch being joined, and the counts of the joins.
struct ObsEpochAssembly {
    bool open{ false };                     ///< An epoch is being joined.
    GnssTime time;                          ///< Its time.
    std::vector<RinexObservation> obs;      ///< Its observations, one per satellite.
    long long blocks{ 0 };                  ///< Blocks with observations added.
    long long epochs{ 0 };                  ///< Epochs completed.
    long long joined_blocks{ 0 };           ///< Blocks added to an epoch already open (the same time).
    long long joined_values{ 0 };           ///< Observables a later block of the same time added.
    long long repeated_values{ 0 };         ///< Observables both blocks held (the first value kept, flags OR-ed).
    long long late_blocks{ 0 };             ///< Blocks older than the open epoch (dropped).
};

/// One completed epoch.
struct ObsEpoch {
    GnssTime time;                          ///< The epoch.
    std::vector<RinexObservation> obs;      ///< Its observations.
};

/**
 * @brief Add one block's observations (all of one time).
 * @param a      The assembly.
 * @param block  The block's observations.
 * @return The epoch a block of a later time completed, else nothing.
 */
std::optional<ObsEpoch> obsEpochAdd(ObsEpochAssembly& a, std::vector<RinexObservation> block);

/**
 * @brief The epoch still open at the end of the stream.
 * @param a The assembly.
 * @return It, else nothing.
 */
std::optional<ObsEpoch> obsEpochFlush(ObsEpochAssembly& a);

} // namespace GnssProcessor
