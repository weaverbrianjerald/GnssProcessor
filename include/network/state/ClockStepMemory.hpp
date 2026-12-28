#pragma once
/**
 * @file ClockStepMemory.hpp
 * @brief What the satellite clocks' measured steps leave behind, as a section of its own in the saved state.
 *
 * Where measured steps move the held clocks (@c NetworkKnobs::cta_step_move, network/solve/ClockStepMove.hpp), a large step of a
 * reference clock moves the value it is pinned at, and the carried clocks of its constellation stand on that value.  A resumed run that
 * pinned it at 0 would move them all.  So every state of such a run holds this section, whatever else the state holds, and every resume
 * into such a run puts it back.  No key: a run without a saved state and one with it answer a clock step alike.
 *
 * The section, verbatim lines between @c CKMEM and @c CKEND:
 *  - @c CKMEM,v1,<epoch interval of the writer (s), 0 where it is not known>;
 *  - @c CK,<last epoch whose steps were applied>,<its length>;
 *  - per constellation @c CP,<satellite>,<value>, the reference clock and the value it is pinned at (m), and
 *    @c CL,<constellation>,<satellite>,<loose>,<pinned>,<told>,<bar>,<settled>,<moves>,<followed>,<n>,<sums>, its level (net::PivotLevel);
 *  - per satellite @c CF,<satellite>,<restless: 1, 0, -1 not known>,<read>,<epoch>,<stepped>,<step>,<n>,<n readings of four values each>,
 *    <k>,<k sizes>: its last reading, the steps the emission has not been told yet, its readings (@c network.clock_anchor_follow alone has
 *    them), and the sizes of its last steps, from which a large one is told.
 *
 * Another build that does not know the section does not parse the file and starts cold.  A run that applies no measured step refuses a
 * state whose reference clock has moved, and a damaged line of a reference clock refuses the state in every run.  At another epoch
 * interval each reading's epochs are counted in this run's, and the sizes begin anew.
 */

#include <string>

namespace GnssProcessor {

class GnssConfig;
struct NetworkRun;

/**
 * @brief The section of this run's clocks.
 * @param run       The run, after an epoch.
 * @param n_records Written: the lines between header and end.
 * @return The section; empty where no measured step is applied.
 */
std::string networkClockStepMemoryWrite(const NetworkRun& run, long long& n_records);

/**
 * @brief Why this run cannot stand on a state's reference clocks, or empty when it can.
 * @param section The state's section, or empty (a state without one has every reference clock at 0).
 * @param config  The configuration.
 * @return The reason, with the line: another version, a damaged line @c CP or @c CL, or a reference clock pinned at a moved value in a run
 *         that applies no measured step (clockStepMoveOffReason).
 */
std::string networkClockStepMemoryRefusal(const std::string& section, const GnssConfig& config);

/**
 * @brief Put the staged section back, before the first epoch (a no-op without one or where no measured step is applied).
 * @param[in,out] run The run; writes the constellations' pinned values and levels, the satellites' clock memories, the time of the last
 *                    applied steps and the counters, and consumes the staged text.
 */
void networkClockStepMemoryRestore(NetworkRun& run);

}  // namespace GnssProcessor
