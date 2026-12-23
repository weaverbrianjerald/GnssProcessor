/**
 * @file LossOfLock.hpp
 * @brief What the loss-of-lock digit of a phase observation means to the network's slip scan: one function, called at
 *        every place of the network that reads the digit.
 *
 * The digit holds three bits.  Bit 0 says that lock was lost since the last epoch, bit 1 that the half cycle is not
 * resolved.  Bit 2 is no loss of lock: in RINEX 3 it says that a Galileo signal is tracked as BOC, which some receivers
 * write at every epoch of E1, and in RINEX 2.11 that the receiver works under anti-spoofing.
 *
 * The bits that count are those of @c estimation.cycle_slip.lli_slip_mask, which the Melbourne-Wubbena detector reads,
 * without bit 2: a receiver that writes that bit at every epoch would lose its signal's ambiguities at every epoch.  A
 * configuration whose mask still holds bit 2 (7, the mask before 2026-12-05) keeps it for the detectors of core/slip
 * and for the user's engine.  One reader outside the network folders takes any digit for a loss of lock: the integer
 * slip repair (network.cycle_slip.turbo_edit, pairHasLockLoss of slip/TurboEditEpochWork.hpp).
 *
 * Which phases are asked is the other half (@ref GnssProcessor::LossOfLockScope): every phase of the file, or those the
 * station's model takes (@c network.cycle_slip.lli_modelled_signals_only).
 */
#pragma once

#include "common/GnssIdentity.hpp"     // obsTypeOf
#include "common/PppObservation.hpp"

#include <map>
#include <set>
#include <string>

namespace GnssProcessor {

struct NetStation;

/**
 * @brief The bits of a digit that mean a loss of lock to the network.
 * @param slip_mask @c estimation.cycle_slip.lli_slip_mask.
 * @return Its bits 0 and 1.
 */
constexpr int lossOfLockBits(int slip_mask) { return slip_mask & 0x3; }

/**
 * @brief Of the bits that count, the one that marks an event at this epoch: lock lost (bit 0).
 *
 * An open half cycle (bit 1) is a state.  It stands at every epoch until it is resolved, so it frees its own signal but
 * is no evidence of a break on that band alone (the common-band scope would hold back another detector's free on it).
 * @param bits The bits that count (@ref lossOfLockBits).
 * @return Bit 0 of them.
 */
constexpr int lockLostNowBits(int bits) { return bits & 0x1; }

/**
 * @brief Whether a digit says that lock was lost.
 * @param digit The RINEX loss-of-lock digit (0 to 7), or several digits joined with a bitwise or.
 * @param bits  The bits that count (@ref lossOfLockBits).
 * @return True when the digit has one of them.
 */
constexpr bool lossOfLock(int digit, int bits) { return (digit & bits) != 0; }

/**
 * @brief The phases of a station's satellites whose digit is asked.
 *
 * Each tracking loop loses lock on its own, so a digit on a phase the network does not model (Galileo E6 beside E1 and
 * E5a) says nothing about the ambiguities it carries.  A phase counts as taken from the first epoch the station's model
 * observes it on the satellite, and stays so: a loss of lock while it is left out for some epochs still has to free the
 * ambiguity carried for it.
 */
struct LossOfLockScope {
    /// Satellite -> the phases taken so far, kept by the station's wide-lane detector; null: every phase is asked.
    const std::map<std::string, std::set<std::string>>* taken{nullptr};

    /// Whether the digit of @p phase on satellite @p sat is asked.
    bool asks(const std::string& sat, const std::string& phase) const {
        if (taken == nullptr) return true;
        const auto it = taken->find(sat);
        return it != taken->end() && it->second.count(phase) != 0;
    }
};

/// The scope of one station: the phases its model takes under @c network.cycle_slip.lli_modelled_signals_only, every
/// phase without the key or without a wide-lane detector.
LossOfLockScope lossOfLockScopeOf(const NetStation& station);

/**
 * @brief Whether the digit of one observable reports a loss of lock to the network: it belongs to a phase that is asked
 *        and has one of the bits.
 * @param obs   The observation the digit belongs to (its satellite).
 * @param code  The observable, e.g. "L1C".
 * @param digit Its loss-of-lock digit.
 * @param bits  The bits that count (@ref lossOfLockBits).
 * @param scope The phases asked at the station.
 * @return True when the digit counts.
 */
inline bool lossOfLockReported(const PppObservation& obs, const std::string& code, int digit, int bits,
                               const LossOfLockScope& scope) {
    return obsTypeOf(code) == ObsType::Phase && lossOfLock(digit, bits) && scope.asks(obs.satellite, code);
}

} // namespace GnssProcessor
