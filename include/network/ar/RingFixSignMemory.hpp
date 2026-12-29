#pragma once
/**
 * @file RingFixSignMemory.hpp
 * @brief The sign statistic of the held links (network.ring_fix.sign_release) in the saved state, as lines of the chain memory section.
 *
 * The statistic lets a hold go whose phase contradicts it: per held link the trailing 30-minute mean of the narrow-lane projection of its
 * post-fit phases, against the trailing hour of the other links' means in its elevation band (RingFixSignMonitor).  A resumed network that
 * began it anew kept such a hold for up to 40 minutes longer than the network that never stopped, and could fix a link again on integers the
 * statistic had just released.
 *
 *  - @c RSB,<station>,<sat>,<signal 1>,<signal 2>,<bar's end>,<barred n1>,<barred n2>,<trigger>,<frac_if and sigma_if at the decision>,<bar by the
 *    sign>,<pending>,<physical>,<its two re-level stamps>: what a link keeps beside its @c RL line (RingFixLink); written where one of them is not
 *    at its initial value;
 *  - @c RSG,<station>,<sat>,<signal 1>,<signal 2>,<hold>,<frac>,<sigma>,<run>,<opened>,<times>,<b>,<elevations>,<times>,<bands>,<|mean|>: a
 *    link's window (time, b, elevation) and its own entries in the bands' trailing hour (time, band, |mean|).
 *
 * A list of times is written as pieces <first>:<step>:<number>, separated by semicolons; the other lists are the numbers' eight bytes each in
 * base64, the bands one digit each.  The band buffers are the links' own entries together, so the restore builds them from those.  Both lines are written only
 * with the key, and a run without it reads and drops them.
 */

#include <iosfwd>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRingFix;

/**
 * @brief Writes the lines of the sign statistic (none with network.ring_fix.sign_release off).
 * @param rf The ring fix's state, after an epoch.
 * @param os The section being written.
 */
void ringFixWriteSignMemory(const NetworkRingFix& rf, std::ostream& os);

/**
 * @brief Takes one line of the sign statistic back.
 * @param rf Written: the link's fields and the sign monitor (neither with the key off).
 * @param f  The line's fields; the first is its tag.
 * @return False when the line is not one of the two or is malformed: the link then begins its statistic anew, alone.
 */
bool ringFixReadSignLine(NetworkRingFix& rf, const std::vector<std::string>& f);

/**
 * @brief Builds the bands' trailing hour from the restored links' own entries, once, after the section's last line.
 * @param rf Written: the sign monitor's band buffers.
 */
void ringFixSignMemoryDone(NetworkRingFix& rf);

}  // namespace GnssProcessor
