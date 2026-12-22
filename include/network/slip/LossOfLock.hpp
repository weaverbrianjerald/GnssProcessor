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
 */
#pragma once

namespace GnssProcessor {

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

} // namespace GnssProcessor
