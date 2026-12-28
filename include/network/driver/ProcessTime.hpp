#pragma once
/**
 * @file ProcessTime.hpp
 * @brief The processor time of this process, for the run-end timing report (network/runend/RunTimingRunEnd.cpp).
 */

namespace GnssProcessor {

/**
 * @brief The processor time that all threads of this process have used since it began.
 *
 * Beside the wall time it tells what a stage costs when other programs share the machine or its threads wait.  It is not free of
 * the number of threads: the same matrix products took 14 to 19 % more of it with 20 threads than with 4 (measured on one PC), so
 * between runs with different thread counts a difference under about 20 % does not show a difference in work.
 * Windows counts it in ticks of about 16 ms: a single short stage reads 0 or a tick, a sum over some hundred epochs is good to a
 * fraction of a second.
 * @return Milliseconds, user and system time together; 0 where the system does not tell.
 */
double processCpuMs();

}  // namespace GnssProcessor
