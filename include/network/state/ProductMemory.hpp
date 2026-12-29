#pragma once
/**
 * @file ProductMemory.hpp
 * @brief What the product states beside its corrections, in the saved state, as lines of the station section: the scale of the clocks' accuracy
 *        with the census's phase, and the marks the product still owes.
 *
 * The code class's scale multiplies every stated clock accuracy (network.vcf_apply).  It moves at the census's sweeps, every tenth epoch counted
 * from the start.  A resumed network that began both anew stated accuracies up to 1.8 times those of the network that did not stop, for half an
 * hour on an observed day, and swept at other epochs for good.
 *
 *  - @c VF,<census passes>,<time of the first sweep>: the network's;
 *  - @c VC,<class>,<kind>,<constellation>,<signal, - for none>,<running factor>,<running robust factor>,<sweeps>,<redundancy a row>,<identifiable>: a class.
 *
 *  - @c DP,<satellite>,<queued marks' causes, net::Disc>,<a mark owed after a gross line of sight's re-seed>: a satellite with a mark still to come.
 *    The records R and X hold two of the five causes.  Without the line a receiver goes over the step of such a satellite unwarned.
 *
 * The tables by hour and the counts of rows serve the report at a run's end and begin anew.  The two clocks behind the scope of a datum change stand
 * among the emitter's held values (NetworkProductEmitter::writeHeldValueState).
 */

#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "network/qc/Vcf.hpp"   // NetworkVcfClassState

namespace GnssProcessor {

struct NetworkRun;

/// The lines, read, before they are put back.
struct ProductMemory {
    std::optional<long long>                    census_passes;        ///< The census's passes so far; without the network's line nothing is put back.
    double                                      first_sweep_s{-1.0};  ///< The time of the first sweep, the origin of the hours.
    std::map<std::string, NetworkVcfClassState> classes;              ///< By class key.
    std::map<std::string, std::pair<unsigned, bool>> marks;           ///< By satellite: the queued causes, and whether one more is owed.
};

/**
 * @brief Writes the lines (the scales with the redundancy census alone).
 * @param run The run, after an epoch.
 * @param os  The section being written.
 * @return The lines written.
 */
long long productMemoryWrite(const NetworkRun& run, std::ostream& os);

/// @brief Whether a line is one of them.
/// @param tag The line's first field.
/// @return True for @c VF, @c VC and @c DP.
bool isProductMemoryLine(const std::string& tag);

/**
 * @brief Reads one line.
 * @param f The line's fields.
 * @param m Written: what is read so far, untouched by a malformed line.
 * @return False when the line is malformed.
 */
bool productMemoryRead(const std::vector<std::string>& f, ProductMemory& m);

/**
 * @brief Puts the census's phase, the scales and the marks back.
 * @param run Written: the census's pass counter, the classes' scales, the satellites' marks.
 * @param m   What was read.
 * @return The classes and marks put back.
 */
long long productMemoryRestore(NetworkRun& run, const ProductMemory& m);

}  // namespace GnssProcessor
