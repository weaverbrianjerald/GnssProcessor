/**
 * @file LatchCauses.hpp
 * @brief The causes of the free-epoch latch (@c RelevelEpochState::free_cause): their number, their names, and the
 *        counts by cause that the run-end lines print.
 *
 * One table holds the causes.  The bits of @c RelevelEpochState (network/driver/RunTypes.hpp) are looked up in it by
 * name when the code compiles, and the counts, the names and the words are the table's: a constant that names a cause
 * without a row does not compile.  A bit written as a number would; a unit case searches the declarations for one.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace GnssProcessor {

/// One cause of the free-epoch latch.
struct LatchCauseRow {
    const char* name;    ///< Its name in the latch table and in the run manifest.
    const char* words;   ///< Its words in a run-end line (@c latchCauseWords).
};

/// The causes in the order of their bits: row i is bit 1 << i of @c RelevelEpochState::free_cause.  A new cause is a
/// row here and a constant at @c RelevelEpochState that names it.
inline constexpr LatchCauseRow kLatchCauseRows[] = {
    {"mw", "MW"},
    {"lli", "LLI"},
    {"if_td", "IF-TD"},
    {"t4_attrib", "injected by a test event"},
    {"t3_consensus", "RAIM consensus"},
    {"windup", "wind-up restart"},
    {"gap_reentry", "gap re-entry"},
    {"gf_jump", "GF jump"},
    {"station_open", "earthquake response"},
};
static_assert(std::size(kLatchCauseRows) <= 16, "RelevelEpochState::free_cause holds 16 bits");

/**
 * @brief The row of a cause in @ref kLatchCauseRows.
 * @param name The cause's name.
 * @return Its row, from 0.  A name without a row throws, which ends the compile where a constant is asked.
 */
constexpr int latchCausePlace(std::string_view name) {
    for (std::size_t i = 0; i < std::size(kLatchCauseRows); ++i)
        if (name == kLatchCauseRows[i].name) return static_cast<int>(i);
    throw std::logic_error("a cause of the free-epoch latch has no row in kLatchCauseRows");
}

/**
 * @brief The bit of a cause in @c RelevelEpochState::free_cause.
 * @param name The cause's name in @ref kLatchCauseRows.
 * @return 1 << its row.
 */
constexpr std::uint16_t latchCauseBit(std::string_view name) {
    return static_cast<std::uint16_t>(1u << latchCausePlace(name));
}

/**
 * @brief The free-epoch latch's causes, counted (the float-ambiguity design, section 1.5: "free-epoch latches
 *        not individually traced").
 *
 * One row per cause bit of @c RelevelEpochState::free_cause, plus the latched keys with no
 * cause recorded: the (station, ambiguity) keys latched this epoch with the bit set, and of
 * those the ones that held a carried entry at the response (the float vehicle's drop pass;
 * the leveling vehicle's inject reads the same set).
 */
inline constexpr int kLatchCauses = static_cast<int>(std::size(kLatchCauseRows)) + 1;  ///< the causes and "none"
/// The latch table's row of the earthquake response's restarts (@c RelevelEpochState::kCauseStationOpen):
/// written to the run manifest only when the response is on or the row has counts.
inline constexpr int kLatchCauseStationOpen = latchCausePlace("station_open");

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
