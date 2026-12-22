#pragma once
/**
 * @file RingFixStopTest.hpp
 * @brief The held integers tested together at the first epoch after a stop of the whole network
 *        (@c network.ring_fix.network_stop_test_level).
 *
 * The second answer to a stop (network/ar/RingFixStop.hpp has the first, which releases every held link and starts the
 * network from code).  The held integers are kept through the stop and tested before the epoch uses them:
 *
 *   1. the epoch is solved without the hold rows of the links under test (they are suspended);
 *   2. the links' floats and their joint covariance are formed.  A link's own float says nothing there, since the wet
 *      delays start afresh, but given all the other held integers it is known to a fraction of a cycle;
 *   3. each alternative "this arc is off by whole cycles" is tested against "nothing is wrong"
 *      (@ref ringFixStopJointTest), the worst one above the level's bound is removed, and the test repeats without it;
 *   4. the epoch is solved again with the rows of the accepted links, and that solution is the epoch's.
 *
 * An alternative is an arc, not a link: a slip on a chord moves that chord's own loop, a slip on a tree edge moves every
 * loop that runs through the edge.  Removing a tree edge's alternative releases the held links whose loops run through it;
 * the edge stays, as part of the frame.
 *
 * The test needs the wind-up walked through the stop (network/slip/StopReturn.hpp; the loader refuses the key without
 * it): restarted accumulators put whole cycles on dozens of arcs at once, which no test of this kind can sort out.
 *
 * What it cannot see is counted: an arc is "unproven" when one cycle on both of its bands would have been found with a
 * probability under @ref kRingFixStopProvenPower.  Its links are held all the same, and the residual monitors watch them.
 *
 * One case needs no test.  A held link's loop may run through a tree edge whose own arc ended inside the stop (its
 * accumulator was not walked through: the satellite set there and rose again).  The edge's integer is then a new one, the
 * loop's old sum is worth nothing, and the link is released before the test.
 *
 * A station that comes back later than the first epoch has its links tested at the epoch they are seen again; until
 * then they wait (NetworkRingFix::stop_pending), and the response to a single link's tracking gap leaves them to this
 * test as long as their wind-up is carried.  When the solve without the rows cannot be formed the integers are kept and
 * the event says so.  An epoch withheld or skipped before the test is done leaves it to the next epoch.
 *
 * Events: RINGFIX @c stop_test (one per test: the links, the accepted, the released, the unproven, those still waiting),
 * RINGFIX @c stop_test_released (one per released link: the statistic, its bound and the arc) beside the release's own row
 * (cause resume); the counters are in RingFixStopState and on the stop's run-end line.
 */

#include "network/driver/RunTypes.hpp"   // EpochAction, EpochWorkspace

#include <Eigen/Core>

#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct EpochDdBuild;   // network/driver/Epoch.hpp
struct SolveDatum;     // network/solve/SolveGlue.hpp

/// An arc is proven when one cycle on both of its bands is found with at least this probability.
inline constexpr double kRingFixStopProvenPower = 0.8;

/// One term of a link's loop on one band: the arc it runs through and its integer coefficient.
struct RingFixStopTerm {
    int link{0};    ///< The link (index into the test's links).
    int band{0};    ///< 0: the pair's first signal; 1: its second.
    int arc{0};     ///< The arc, a (station, satellite) (index into the test's arcs).
    int coeff{0};   ///< Its coefficient in the loop (the link's integer moves by this times the arc's slip).
};

/// The joint test's input for m links: entry 2 j is link j's first signal, 2 j + 1 its second.
struct RingFixStopTestInput {
    Eigen::VectorXd w;                    ///< Float minus held integer (cycles).
    Eigen::MatrixXd Q;                    ///< The floats' formal joint covariance (cycles^2).
    double          sigma_scale{1.0};     ///< The factor on the formal sigmas (network.ring_fix.sigma_scale).
    double          level{1e-3};          ///< The level of each test.
    int             n_arcs{0};            ///< The number of arcs.
    std::vector<RingFixStopTerm> terms;   ///< Every loop's terms.
};

/// One alternative found and removed.
struct RingFixStopRemoval {
    int              arc{-1};    ///< The arc.
    double           T{0.0};     ///< Its statistic at the round it was removed.
    int              dof{0};     ///< Its degrees of freedom (the bands the arc is in).
    std::vector<int> links;      ///< The links removed with it.
};

/// What the joint test decided.
struct RingFixStopTestResult {
    bool                            valid{false};       ///< False when the covariance is not positive definite: nothing decided.
    std::vector<char>               kept;               ///< Per link: 1 accepted, 0 removed.
    std::vector<RingFixStopRemoval> removed;            ///< The removals, in order.
    double                          max_T_kept{0.0};    ///< The largest statistic left when the test ended.
    /// Per arc, the probability that one cycle on both of its bands is found at the level, on the accepted links (-1 for
    /// an arc in none of their loops).
    std::vector<double>             power;
};

/**
 * @brief The logarithm of the upper tail of a chi-square of one or two degrees of freedom.
 * @param T   The statistic.
 * @param dof 1 or 2.
 * @return log P(chi-square > T); finite for any finite T.
 */
double ringFixStopLogTail(double T, int dof);

/**
 * @brief The probability that a non-central chi-square of one or two degrees of freedom exceeds the bound of a level.
 * @param level  The level: the probability that a central one exceeds the bound.
 * @param dof    1 or 2.
 * @param lambda The non-centrality.
 * @return The probability.
 */
double ringFixStopPower(double level, int dof, double lambda);

/**
 * @brief The joint test of held integers against single-arc alternatives, with the worst removed until none is left.
 *
 * With P the inverse of the scaled covariance and C an arc's columns (its coefficient in each loop, one column per band),
 * the statistic of the arc is (C' P w)' (C' P C)^-1 (C' P w): chi-square with one degree of freedom per band when nothing
 * is wrong.  The arc of the smallest tail probability under the level is removed with every link whose loop runs through
 * it, and the remaining links are tested again on their own covariance.  Two arcs in the same loops have the same
 * statistic; the one of the lower index is named.
 *
 * @param in The links' misfits, covariance and loops.
 * @return The accepted links, the removals and the power left.
 */
RingFixStopTestResult ringFixStopJointTest(const RingFixStopTestInput& in);

/**
 * @brief The stage of the solve that suspends, tests and takes back the held integers after a stop.
 *
 * After the primary solve and before the clock anchor's guard, so every later stage reads the solution with the accepted
 * integers.  Gate: the ring fix's state, @c network.ring_fix.network_stop_test_level above 0 and a link waiting.
 *
 * @param run          The run. Written: the estimator (rebuilt by the replays), the ring fix's links, waiting set and
 *                     counters, the released links' carried entries, run.traces (events). Read: the stations.
 * @param ep           The epoch: se, clock, assembly (asm_res), the chain's record.
 * @param datum        The clock datum (read: plan).
 * @param ws           [in/out] The replay's capture (read) and the hold rows left out (written: the released links').
 * @param est_index_of [in/out] The station-slot map, rebuilt by each replay.
 * @param dd_build     [in/out] The DD carry build, rewritten by each replay.
 * @param x_s          [in/out] The shared solution, replaced by the final replay's.
 * @return SkipEpoch when the epoch could not be solved again (the links then wait for the next one), else Proceed.
 */
EpochAction networkRingFixStopTest(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                                   std::vector<int>& est_index_of, EpochDdBuild& dd_build, Eigen::VectorXd& x_s);

}  // namespace GnssProcessor
