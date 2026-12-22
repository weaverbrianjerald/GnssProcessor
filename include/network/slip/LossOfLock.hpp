/**
 * @file LossOfLock.hpp
 * @brief What the loss-of-lock digit of a phase observation means to the network: one function, called at every place.
 *
 * The digit holds three bits.  Bit 0 says that lock was lost since the last epoch, bit 1 that the half cycle is not
 * resolved.  Bit 2 is no loss of lock: in RINEX 3 it says that a Galileo signal is tracked as BOC, which some receivers
 * write at every epoch of E1, and in RINEX 2.11 that the receiver works under anti-spoofing.
 *
 * The bits that count are those of @c estimation.cycle_slip.lli_slip_mask, which the Melbourne-Wubbena detector reads,
 * without bit 2.  A configuration whose mask still holds bit 2 (7, the mask before 2026-12-05) keeps it for that
 * detector alone: a receiver that writes the bit at every epoch would lose its signal's ambiguities at every epoch.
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
 * @brief Whether a digit says that lock was lost.
 * @param digit The RINEX loss-of-lock digit (0 to 7), or several digits joined with a bitwise or.
 * @param bits  The bits that count (@ref lossOfLockBits).
 * @return True when the digit has one of them.
 */
constexpr bool lossOfLock(int digit, int bits) { return (digit & bits) != 0; }

} // namespace GnssProcessor
