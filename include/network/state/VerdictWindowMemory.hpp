#pragma once
/**
 * @file VerdictWindowMemory.hpp
 * @brief The station verdict's windows (rule K, the pull, rule V) in the saved state, as lines of the station section.
 *
 * The three rules read closed windows of ten minutes and longer, rule K only at a station that has had rows in six windows in a row and in a
 * network that was fit before.  A resumed network that began them anew named no station by rule K for an hour.
 *
 *  - @c VN,<windows' origin>,<open window>,<first fit window>,<first window read>,<last epoch read>,<origin of the variance windows>: the network's;
 *  - @c VW,<station>, the record's fields of the three rules in their order (net::StationVerdictRecord, @c k_rows to @c v_max_tow);
 *  - @c VV,<station>, the fields of its network variance ratio (StationNetVar) up to its counts, the two reference lists each behind its length.
 *
 * The verdict's own state stands in the lines @c SV, which these follow.  A resume after a gap that starts the verdict again
 * (stationVerdictRestartDue) starts the windows again as the run that waited does, for the last epoch read comes back too.
 */

#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "network/qc/StationVerdict.hpp"   // StationVerdictWindows, StationNetVar
#include "network/state/Entities.hpp"      // net::StationVerdictRecord

namespace GnssProcessor {

struct NetworkRun;

/// The lines, read, before they are put back.
struct VerdictWindowMemory {
    std::optional<StationVerdictWindows>             windows;            ///< The network's line; without it nothing is put back.
    double                                           last_epoch_s{-1.0}; ///< The last epoch the verdict read.
    double                                           variance_t0_s{-1.0};///< The origin of the variance windows.
    std::map<std::string, net::StationVerdictRecord> stations;           ///< By station: the fields of the three rules alone.
    std::map<std::string, StationNetVar>             variance;           ///< By station.
};

/**
 * @brief Writes the lines (none without the station verdict).
 * @param run The run, after an epoch.
 * @param os  The section being written.
 * @return The lines written.
 */
long long verdictWindowMemoryWrite(const NetworkRun& run, std::ostream& os);

/// @brief Whether a line is one of them.
/// @param tag The line's first field.
/// @return True for @c VN, @c VW and @c VV.
bool isVerdictWindowLine(const std::string& tag);

/**
 * @brief Reads one line.
 * @param f The line's fields.
 * @param m Written: what is read so far, untouched by a malformed line.
 * @return False when the line is malformed.
 */
bool verdictWindowMemoryRead(const std::vector<std::string>& f, VerdictWindowMemory& m);

/**
 * @brief Puts the windows back, after the verdict's states.
 * @param run Written: the windows, the stations' fields of the three rules, the variance ratios.
 * @param m   What was read.
 * @return The stations put back; 0 without the network's line or the station verdict.
 */
long long verdictWindowMemoryRestore(NetworkRun& run, const VerdictWindowMemory& m);

}  // namespace GnssProcessor
