/**
 * @file LatchCauses.hpp
 * @brief The causes of the free-epoch latch (@c RelevelEpochState::free_cause): their number, their names, and the
 *        counts by cause that the run-end lines print.
 *
 * The bits are declared at @c RelevelEpochState (network/driver/RunTypes.hpp).  A report that counts arcs by what
 * freed them takes its places and its words from here.  A new bit stops the compile until it is counted and named
 * (the checks are at @c latchCauseName and @c latchCauseWords, network/assembly/Responses.cpp).
 */
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace GnssProcessor {

/**
 * @brief The free-epoch latch's causes, counted (the float-ambiguity design, section 1.5: "free-epoch latches
 *        not individually traced").
 *
 * One row per cause bit of @c RelevelEpochState::free_cause, plus the latched keys with no
 * cause recorded: the (station, ambiguity) keys latched this epoch with the bit set, and of
 * those the ones that held a carried entry at the response (the float vehicle's drop pass;
 * the leveling vehicle's inject reads the same set).
 */
inline constexpr int kLatchCauses = 10;  ///< nine cause bits and "none"
/// The latch table's row of the earthquake response's restarts (bit 8, @c RelevelEpochState::kCauseStationOpen):
/// written to the run manifest only when the response is on or the row has counts.
inline constexpr int kLatchCauseStationOpen = 8;

/// @brief Short name of latch cause row @p i (bit order of @c RelevelEpochState, then "none").
/// @param i Cause row, 0 to @c kLatchCauses - 1 (the last row is "none").
/// @return The cause's table name (@c "mw", @c "lli", @c "if_td", @c "t4_attrib", @c "t3_consensus",
///         @c "windup", @c "gap_reentry", @c "gf_jump", @c "station_open", @c "none"); @c "?" for an index out of
///         range.
///         Points to a string literal; never null.
const char* latchCauseName(int i);

/// One count for each cause bit of the latch (every row of the table but "none"): what freed the arcs a run-end
/// line speaks of.
using LatchCauseCounts = std::array<long long, kLatchCauses - 1>;

/**
 * @brief Counts one freed arc under each cause its bits name.
 * @param bits The arc's cause bits (@c RelevelEpochState::free_cause).
 * @param n    [in,out] The counts, in bit order.
 */
void latchCauseCount(std::uint16_t bits, LatchCauseCounts& n);

/**
 * @brief The counts in words, for a run-end line: every cause in the order of its bit, a zero included.
 *
 * RAIM's consensus bit is named only when it counts: nothing sets it today, because RAIM's refloats act after the
 * solve and do not pass through the latch.  Its attribution bit is set by a test schedule's free of an arc
 * (@c arc_erase, mode @c free_epoch) and by nothing else.
 * @param n The counts.
 * @return "MW 1, LLI 2, IF-TD 3, injected by a test event 4, wind-up restart 6, gap re-entry 7, GF jump 8,
 *         earthquake response 9".
 */
std::string latchCauseWords(const LatchCauseCounts& n);

} // namespace GnssProcessor
