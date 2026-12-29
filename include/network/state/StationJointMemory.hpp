#pragma once
/**
 * @file StationJointMemory.hpp
 * @brief The stations' joint covariances and the carried values that no other part of the saved state holds, as a section of its own.
 *
 * After every solve the values a station carries (its ambiguities, wet delay, receiver code and phase biases, phase colours, position)
 * share one matrix, their conditional cross covariance (PlHarvestBlock), and each has its regression on the satellites' parameters.  The
 * next epoch takes both as its prior.  Without the matrix every value comes back with its own variance and no tie to the others: a
 * station's ambiguities no longer know that they move together with its clock and biases, and the receiver clocks' stated accuracy falls
 * from centimetres to half a metre.  So every state of a run with that prior holds this section, and every resume into such a run puts it
 * back.  No key.
 *
 * The section, verbatim lines between @c JCMEM,v1 and @c JCEND; a packed list is the numbers' eight bytes each in base64:
 *  - @c JQ,<kind>,<sat>,<signal>,<n>,<m>,<trig>,<layer>,<value>,<variance>, the satellite parameters the regressions speak of, numbered from
 *    0 in the order of the lines;
 *  - @c JM,<number>,<station>,<epoch>,<n>,<n x n numbers, packed, row by row>, one matrix, cut to the values that still refer to it.  A
 *    station has several while an arc of a satellite that has set refers to an older one.  Two values belong together where they refer to
 *    the same matrix, so each comes back as one object that its values share;
 *  - @c JP,<A ambiguity, Z wet delay, P position>,<station>,<key>,<key>,<birth variance>,<matrix>,<row>, the place of a value that another
 *    part of the state holds;
 *  - @c JE,<T code bias, B phase bias, H phase colour>,<station>,<key>,<key>,<value>,<variance>,<last seen>,<first variance>,<birth
 *    variance>,<matrix, -1 none>,<row>,<parameters as ranges>,<coefficients, packed>, a value whole.
 *
 * What a carried value keeps besides (LocalCarry) begins anew: the epoch of its last drop, which counts the run's own epochs, and the
 * trace's counts.  The receiver clock and the slant ionosphere are not in the section: no reference file carries them in the block.
 *
 * A section of another version or with a damaged line is left whole, and the values come back without their ties.  A kind this run does not
 * carry, a station it does not have, and a place whose value is not of the matrix's epoch are left out and counted.
 */

#include <string>

namespace GnssProcessor {

struct NetworkRun;

/**
 * @brief The section of this run's stations.
 * @param run       The run, after an epoch.
 * @param n_records Written: the matrices, places and values in the section.
 * @param n_untied  Written, where given: the values that lost their place in a matrix, for their regression cannot be written.
 * @return The section; empty where the stations' values are not carried as a block (NetworkKnobs::pl_blk_on).
 */
std::string networkStationJointMemoryWrite(const NetworkRun& run, long long& n_records, long long* n_untied = nullptr);

/**
 * @brief Put the staged section back, before the first epoch and after every other part of the state that holds a station's values (a no-op
 *        without a section or without the block, and where the regressions of the ambiguities were not put back).
 * @param[in,out] run The run; writes the stations' and lines of sight's carried values, the ambiguities' places and the counters, and
 *                    consumes the staged text.
 */
void networkStationJointMemoryRestore(NetworkRun& run);

}  // namespace GnssProcessor
