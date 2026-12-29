#pragma once
/**
 * @file VarianceFactorMemory.hpp
 * @brief The residual classes' running scales and the census's phase in the saved state, as lines of the station section.
 *
 * The code class's scale multiplies every stated clock accuracy (network.vcf_apply).  It moves at the census's sweeps, every tenth epoch counted
 * from the start.  A resumed network that began both anew stated accuracies up to 1.8 times those of the network that did not stop, for half an
 * hour on an observed day, and swept at other epochs for good.
 *
 *  - @c VF,<census passes>,<time of the first sweep>: the network's;
 *  - @c VC,<class>,<kind>,<constellation>,<signal, - for none>,<running factor>,<running robust factor>,<sweeps>,<redundancy a row>,<identifiable>: a class.
 *
 * The tables by hour and the counts of rows serve the report at a run's end and begin anew.
 */

#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "network/qc/Vcf.hpp"   // NetworkVcfClassState

namespace GnssProcessor {

struct NetworkRun;

/// The lines, read, before they are put back.
struct VarianceFactorMemory {
    std::optional<long long>                    census_passes;        ///< The census's passes so far; without the network's line nothing is put back.
    double                                      first_sweep_s{-1.0};  ///< The time of the first sweep, the origin of the hours.
    std::map<std::string, NetworkVcfClassState> classes;              ///< By class key.
};

/**
 * @brief Writes the lines (none without the redundancy census).
 * @param run The run, after an epoch.
 * @param os  The section being written.
 * @return The lines written.
 */
long long varianceFactorMemoryWrite(const NetworkRun& run, std::ostream& os);

/// @brief Whether a line is one of them.
/// @param tag The line's first field.
/// @return True for @c VF and @c VC.
bool isVarianceFactorLine(const std::string& tag);

/**
 * @brief Reads one line.
 * @param f The line's fields.
 * @param m Written: what is read so far, untouched by a malformed line.
 * @return False when the line is malformed.
 */
bool varianceFactorMemoryRead(const std::vector<std::string>& f, VarianceFactorMemory& m);

/**
 * @brief Puts the census's phase and the scales back.
 * @param run Written: the census's pass counter and the classes' scales.
 * @param m   What was read.
 * @return The classes put back; 0 without the network's line or the census.
 */
long long varianceFactorMemoryRestore(NetworkRun& run, const VarianceFactorMemory& m);

}  // namespace GnssProcessor
