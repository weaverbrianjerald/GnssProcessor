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
 *      (@ref ringFixStopJointTest), the worst one above the level's bound is named, and the test repeats without it;
 *   4. the epoch is solved again with the rows of the accepted links, and that solution is the epoch's.
 *
 * An alternative is an arc, not a link: a slip on a chord moves that chord's own loop, a slip on a tree edge moves every
 * loop that runs through the edge.  A named chord is the link itself, and it is released.  A named tree edge leaves the tree
 * alone and its links stay: they still hold each other, and only the edge's own integer is in doubt, whose pin is a choice of
 * frame.  (Releasing every link through it costs up to 37 right links for one edge named just above the bound.)
 *
 * The two edges of that event:
 *   - at the test, the edge's pins are loosened to @ref kRingFixStopPinSigmaM for the rest of the epoch, so that the held links
 *     place the vertices the edge had attached, and a request (NetworkRingFix::tree_edge, its cuts) asks the next election to
 *     take the edge's seat on both bands;
 *   - the next election hangs the edge's child on another arc, a held link first.  The arc then is an ordinary link without a
 *     carried entry: it is not held at its old target, and it is held again only through the ring fix's own gate.
 *
 * When the edge cannot be unseated, the held links through it are released, and each way is an event with a counter:
 *   - at the test, an edge that is in the loops of one band alone: a request unseats the edges of a pair family, on both bands.
 *     The edge stays and every accepted link through it is released (the event's action @c links_released).  The links released
 *     may be the ones that were to take another named edge's place, so the edges named with it are answered the same way;
 *   - at the next election, no other route to its child, as when the links through it have set or slipped since: the chain's slip
 *     row keeps the edge in place and releases it, and the cut releases every held link across it (the answer @c in_place).
 * Without @c network.ring_fix.held_first the child may hang on a link that is not held; the chain's rehost row then releases the
 * links across it as well.
 *
 * The test needs the wind-up walked through the stop (network/slip/StopReturn.hpp; the loader refuses the key without
 * it): restarted accumulators put whole cycles on dozens of arcs at once, which no test of this kind can sort out.
 *
 * What it cannot see is counted and named: an arc is "unproven" when one cycle on both of its bands would have been found with a
 * probability under @ref kRingFixStopProvenPower.  Its link is held all the same, and the residual monitors watch it.
 *
 * Not at a station of a named arc.  The arcs are named one at a time, each as if the others were right, so when several arcs of
 * one station slipped a right one may be named first and a wrong one stay: the station's wet delay, loose after the stop, takes
 * up what is left between the last two, and no statistic shows it.  There an accepted link whose own arc is unproven is released
 * as well (@ref RingFixStopTestResult::doubted).  A link whose own arc carries no information at all is not: it takes the place
 * of a named tree edge, and at any integer it only places a vertex.
 *
 * With @c network.ring_fix.network_stop_test_stations a second kind of alternative stands beside the arcs: "this station
 * has moved".  Without it an earthquake inside the stop is put down to slipped arcs, four to eight a station, and nobody is
 * opened.  A displacement shifts every arc of its station by the line of sight times the displacement, the same metres on
 * both bands, so its three columns are sums of the columns the arcs have already.  Round by round the alternative of the
 * smallest probability is named, arc or station, each under its own level.  A station named as moved is opened as route A of
 * the earthquake response opens one, in the epoch's last solve, and keeps its integers with two exceptions
 * (@ref RingFixStopTestResult::with_station, @ref RingFixStopTestResult::moved_unproven).  With the first of them its tree
 * edges go as the named ones do (@ref RingFixStopTestResult::edges_with_station): a receiver that restarted has every arc off,
 * and three free numbers hide some of them.  Which stations are asked, their level and the opening:
 * network/ar/RingFixStopStation.hpp.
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
 * RINGFIX @c stop_test_released (one per released link: statistic, bound and arc, action @c test; power, power asked for and
 * arc, action @c unproven; the ended arc, @c arc_ended) beside its release (cause resume); RINGFIX @c stop_unproven (one per
 * unproven arc that stays: the power, the power asked for, @c link or @c edge); RINGFIX @c stop_edge_named (one per named tree edge: the statistic, its bound, the pair, @c unseat or
 * @c links_released), @c stop_edge_unseated (the election's answer: @c deseated, @c in_place or @c gone), @c stop_edge_returned
 * (the arc seen again as an ordinary link) and @c stop_edge_decided (held again through the ring fix's gate, at the old integers or
 * others, or taken back into the tree by a later election).  For stations: RINGFIX @c stop_station_moved (one per station named
 * as moved: the statistic, its bar, @c open or the refusal) and @c stop_test_released with the actions @c moved_slipped and
 * @c moved_unproven; a tree edge that goes with its station is a @c stop_edge_named without a statistic (with_station=1),
 * one that no request can unseat a @c stop_edge_stays.  The
 * counters are in RingFixStopState and on the stop's run-end line.
 */

#include "network/driver/RunTypes.hpp"   // EpochAction, EpochWorkspace

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct EpochDdBuild;   // network/driver/Epoch.hpp
struct SolveDatum;     // network/solve/SolveGlue.hpp
enum class RingFixTreeEdgeCutOutcome : std::uint8_t;   // network/ar/RingFix.hpp

/// An arc is proven when one cycle on both of its bands is found with at least this probability.  0.8 is the conventional power of
/// reliability testing (one miss in five).  It was fixed before the test was run on any observed day and is fitted to none.
inline constexpr double kRingFixStopProvenPower = 0.8;

/// The sigma a named tree edge's pins are loosened to for the rest of the epoch (m).  Not taken away: a station attached by the
/// edge alone would lose its positive definite block, whose receiver phase biases the pins fix.
inline constexpr double kRingFixStopPinSigmaM = 10.0;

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
    std::vector<int> own_link;            ///< Per arc, the link whose own arc it is; -1 (and past the end): a tree edge.
    std::vector<RingFixStopTerm> terms;   ///< Every loop's terms.
    std::vector<int> station;             ///< Per arc, its station.  Empty: no link is doubted for its station's sake.
    // The stations asked whether they moved (network.ring_fix.network_stop_test_stations).  Without one the test is that
    // of the arcs alone.
    std::vector<int> asked;               ///< The stations asked, by the numbers in @ref station.
    /// Stations that moved, read elsewhere (route D of the earthquake response): their displacement is unknown from the start.
    std::vector<int> opened;
    Eigen::VectorXd  lambda;              ///< Per entry of @ref w, the wavelength (m).
    Eigen::MatrixXd  move;                ///< Per arc a row: what its station's move east, north and up adds to its range (m per m).
    double           station_level{0.0};  ///< One station's level.
    double           known_m{0.0};        ///< A direction is asked about when the displacement is known better along it (sigma, m).
};

/// One arc the test named.
struct RingFixStopNamed {
    int    arc{-1};          ///< The arc.
    double T{0.0};           ///< Its statistic at the round it was named.
    int    dof{0};           ///< Its degrees of freedom (the bands the arc is in).
    int    link{-1};         ///< The link whose own arc it is, released; -1: a tree edge.
    int    links_through{0}; ///< A tree edge: the accepted links whose loops run through it.
    bool   with_station{false};   ///< A tree edge given up with its station and not named itself (no statistic).
};

/// One station the test named as moved.
struct RingFixStopMoved {
    int             station{-1};   ///< The station, by the numbers in RingFixStopTestInput::station.
    double          T{0.0};        ///< Its statistic at the round it was named.
    int             dof{0};        ///< The directions asked about, its degrees of freedom.
    double          bar{0.0};      ///< The value it had to exceed.
    Eigen::Vector3d offset_enu{Eigen::Vector3d::Zero()};   ///< The displacement along them, given what was named before it (m).
    /// The displacement from one estimate with everything named unknown (m).  The one above is off where other stations that
    /// moved were still held at the station's round.
    Eigen::Vector3d joint_enu{Eigen::Vector3d::Zero()};
    bool            slipped{false};   ///< An arc of its own is named as well.
    bool            known{false};     ///< Not named here: one of @ref RingFixStopTestInput::opened.
};

/// What the joint test decided.
struct RingFixStopTestResult {
    bool                            valid{false};       ///< False when the covariance is not positive definite: nothing decided.
    std::vector<char>               kept;               ///< Per link: 1 accepted, 0 released.
    std::vector<RingFixStopNamed>   named;              ///< The arcs named, in order.
    double                          max_T_kept{0.0};    ///< The largest statistic left when the test ended.
    /// Per arc, the probability that one cycle on both of its bands is found at the level, on the accepted links (-1 for
    /// a named arc and one in none of their loops).
    std::vector<double>             power;
    /// Links released without being named, in the links' order: their own arc is unproven and an arc of their station was named.
    std::vector<int>                doubted;
    std::vector<RingFixStopMoved>   moved;              ///< The stations named as moved, in order.
    /// Stations named while others that moved were still held, and not over their bar any more with everything named unknown: at
    /// rest as far as the integers know.
    std::vector<int>                taken_back;
    /// Every other link of a station named as moved with an arc of its own named beside it.  A receiver that restarted in the
    /// stop looks like a move, three numbers explaining part of its slips; such a station keeps no old integer.
    std::vector<int>                with_station;
    /// The links of a station named as moved, none of its arcs named, on whose own arc one cycle on both bands would be found
    /// with a probability under @ref kRingFixStopProvenPower with the displacement unknown, or on which nothing is left to find
    /// it with (a station of few arcs: the displacement and the clock explain them all).
    std::vector<int>                moved_unproven;
    /// The tree edges of a station named as moved with an arc of its own named beside it that are not named themselves.  Three
    /// numbers can explain a wrong one, and beside a second edge of the same system it would stay pinned at an integer that is
    /// no frame.  They go the way of the named ones; the last of a system has no stand-in and is answered @c in_place.
    std::vector<int>                edges_with_station;
    double                          max_station{0.0};   ///< The largest statistic of a station over its bar when the test ended.
};

/**
 * @brief The logarithm of the upper tail of a chi-square of one to three degrees of freedom.
 * @param T   The statistic.
 * @param dof 1, 2 or 3.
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
 * @brief The joint test of held integers against single-arc alternatives, the worst named until none is above the level.
 *
 * With P the inverse of the scaled covariance and C an arc's columns (its coefficient in each loop, one column per band),
 * the statistic of the arc is (C' P w)' (C' P C)^-1 (C' P w): chi-square with one degree of freedom per band when nothing
 * is wrong.  The arc of the smallest tail probability under the level is named, its shift becomes an unknown (P loses the
 * arc's columns), and the remaining arcs are tested again.  A link's own arc releases that link and no other; a tree edge
 * releases none.  Two arcs in the same loops have the same statistic: a link's own arc is named before a tree edge, else the
 * one of the lower index.
 *
 * When the naming ends every named tree edge has a link through it that was not named, and the named edges are independent of each
 * other on those links: an arc whose columns the arcs named before it have used up carries no information and is not named.  So the
 * links left can take the places of all of them.  The links doubted for their station's sake go after that (with @c in.station);
 * where one of them was the only one to take an edge's place, the next election answers @c in_place.
 *
 * With @c in.asked a displaced station is an alternative as well.  Its columns D are the sum over its arcs of their columns,
 * each times the arc's row of @c in.move over the wavelength.  D' P D is the information of the displacement; along the
 * eigen-directions known better than @c in.known_m the statistic is chi-square with their number of degrees.  Naming takes these
 * directions out as it takes an arc's columns out, so what follows, the powers included, holds with that displacement unknown.
 *
 * @param in The links' misfits, covariance and loops.
 * @return The accepted links, the arcs named and the power left.
 */
RingFixStopTestResult ringFixStopJointTest(const RingFixStopTestInput& in);

/**
 * @brief The stage of the solve that suspends, tests and takes back the held integers after a stop.
 *
 * After the primary solve, before the clock anchor's guard: later stages read the solution of the accepted integers.
 * Gate: the ring fix's state and the level above 0; the test needs a link waiting, following unseated edges does not.
 *
 * @param run          The run. Written: the estimator (rebuilt by the replays), the ring fix's links, waiting set and
 *                     counters, the released links' carried entries, the named tree edges with their requests to the next
 *                     election, run.traces (events). Read: the stations.
 * @param ep           The epoch: se, clock, assembly (asm_res), the chain's record.
 * @param datum        The clock datum (read: plan).
 * @param ws           [in/out] The replay's capture (read) and the hold rows left out and the pins loosened (written: the released
 *                     links', the leaving tree edges').
 * @param est_index_of [in/out] The station-slot map, rebuilt by each replay.
 * @param dd_build     [in/out] The DD carry build, rewritten by each replay.
 * @param x_s          [in/out] The shared solution, replaced by the final replay's.
 * @return SkipEpoch when the epoch could not be solved again (the links then wait for the next one), else Proceed.
 */
EpochAction networkRingFixStopTest(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                                   std::vector<int>& est_index_of, EpochDdBuild& dd_build, Eigen::VectorXd& x_s);

/**
 * @brief The election's answer to a request of the stop test: the named tree edge unseated, kept in place or already gone.
 *
 * Called by the hold epoch's stage that reads the cuts' outcomes (networkRingFixHoldTreeEdgeCuts), in the epoch of the election.
 *
 * @param run     The run. Written: the named edges' record, the counters, run.traces (the RINGFIX stop_edge_unseated event).
 * @param ep      The epoch: se, clock, the chain's record (the child's new parent).
 * @param edge    The edge: (station, satellite, band-1 signal).
 * @param outcome What the election did.
 */
void networkRingFixStopEdgeAnswered(NetworkRun& run, const NetworkEpoch& ep, const std::tuple<int, std::string, std::string>& edge,
                                    RingFixTreeEdgeCutOutcome outcome);

}  // namespace GnssProcessor
