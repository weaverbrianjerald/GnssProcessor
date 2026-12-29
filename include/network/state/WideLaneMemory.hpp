#pragma once
/**
 * @file WideLaneMemory.hpp
 * @brief The wide-lane slip test's memory of one station, as lines of the saved state's station section.
 *
 * The test compares each sample with its arc's own mean and scale (MwSlipDetector).  A resumed network whose test knew nothing judged the second
 * sample of every arc by scales it did not have yet, and let some thirty good links of sixty stations go at its second epoch.
 *
 *  - @c MS,<settings>,<epoch interval>: what the lines behind it depend on.  Under others they are left, and the test begins anew;
 *  - @c ML,<station>,<noise over all, - for none>, then five lists, each its length and its entries: <group>,<reference satellite>; satellites to avoid
 *    as a reference; <group>,<noise>; <constellation>,<noise>; <satellite>,<phases taken>; and the last epoch's loss of lock: <satellite>,<bands>;
 *    <arc>,<withheld sample>,<epoch>;
 *  - @c MA,<station>,<arc>, the fields of mw::MwArcStats in their order, its windows packed, a value that is none as -;
 *  - @c MD,<station>,<arc>, a demoted arc's level (mw::DemotedArcLevel); @c MB,<station>,<arc>, an in-house bias (mw::EstimatedBias).
 *
 * Names in one field are joined by +.
 */

#include "slip/MwSlipDetector.hpp"

#include <iosfwd>
#include <string>
#include <vector>

namespace GnssProcessor {

class GnssConfig;

/// @brief The settings that shape the test's memory: which statistic it keeps, over which pairs and phases.
/// @param config The run's configuration.
/// @return The settings as the line @c MS holds them, without the epoch interval.
std::string wideLaneMemorySettings(const GnssConfig& config);

/**
 * @brief Writes one station's lines.
 * @param os      The section being written.
 * @param station The station's name.
 * @param m       Its detector's memory.
 * @return The lines written.
 */
long long wideLaneMemoryWrite(std::ostream& os, const std::string& station, const MwSlipDetector::Memory& m);

/// @brief Whether a line is one of a station's.
/// @param tag The line's first field.
/// @return True for @c ML, @c MA, @c MD and @c MB.
bool isWideLaneMemoryLine(const std::string& tag);

/**
 * @brief Takes one of a station's lines back.
 * @param f The line's fields, the tag and the station first.
 * @param m Written: the memory being read, untouched by a line that does not fit.
 * @return False when the line is malformed.
 */
bool wideLaneMemoryRead(const std::vector<std::string>& f, MwSlipDetector::Memory& m);

}  // namespace GnssProcessor
