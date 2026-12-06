#pragma once
/**
 * @file HeldStationSolutions.hpp
 * @brief The hold of every station's local solution for the epoch's shared estimate, taken once
 *        right after the solve.
 *
 * Every stage after the solve that reads a station's local estimate asks the estimator for
 * @c reconstructStation(slot, ep.solve.x_s), and nothing after the solve writes what that
 * computation reads (the stations' local blocks, the two folds' lists).  The seam computes each
 * station's vector once, with the same function the stages call, and the estimator returns the
 * held vector to a later call whose shared estimate has the held bytes
 * (@c NetworkNormalEquations::holdStationSolutions).  Any other shared estimate, and any call
 * after a write of the normals, is computed as before, so the stages read the same values.
 */

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;

/**
 * @brief Hold every active station's local solution for @c ep.solve.x_s in the estimator.
 *
 * Called on the spine right after @c networkSolveGlue, on an epoch that proceeds.  Nothing is
 * held when the epoch has no shared estimate of the estimator's size.
 *
 * @param run The run; written: the estimator's held station solutions.
 * @param ep  The epoch (reads @c ep.solve.x_s).
 */
void networkHoldStationSolutions(NetworkRun& run, const NetworkEpoch& ep);

}  // namespace GnssProcessor
