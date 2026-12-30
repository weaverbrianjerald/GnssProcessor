#pragma once
/**
 * @file RingFixTruthTree.hpp
 * @brief The truth audit's judgement of the tree's links (network.ring_fix.truth_root, simulation only).
 *
 * Why: the truth of a held link is formed through the tree (@ref ringFixTruthFrameInteger), so a tree link pinned at a
 * wrong integer moves the truth of every link that closes through it.  Judged in that frame alone, each of them reads
 * wrong, and the one link that is wrong is not named.
 *
 * The rule: a pinned or held integer less the true integer of its arc is a whole-cycle shift of the station plus one of
 * the satellite, for every link that is right: such shifts are the network's free choice of datum.  The links off are
 * the fewest that no choice of shifts explains.  Each signal of a pair is judged by itself, over the tree's links and
 * the held links together.
 *
 * What it does not see: a link that no held link closes (its shift explains any integer); these tree links are counted
 * apart.  Where two answers name equally few links, the shifts of the last epoch decide, and the name is partly a choice:
 * these link-epochs are counted (@ref ringFixTruthTies).  Which links are named is then open; that some are wrong is not.
 *
 * No integer is wrong only where the held links' WRONG and the tree's are both 0: a wrong tree link with right links
 * behind it leaves the held links' count at 0.
 *
 * A decision is judged with the links decided beside it: where a satellite has one link of the tree so far, and that one
 * is wrong, the first right decisions on it disagree with everything held before them.
 */

#include "network/ar/RingFix.hpp"   // RingFixTruthShifts

#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct RingFixDecideChain;      // network/ar/RingFixDecide.hpp
struct RingFixDecideReadings;   // network/ar/RingFixDecide.hpp

/**
 * @brief The links of one signal that are off the truth by themselves.
 *
 * Starts from the last epoch's shifts: a new station or satellite takes the shift most of its links ask for, the surest
 * first, and one that is there changes its shift while fewer links are left off by it.  Where a link is still off, the
 * shifts are grown anew from the station with the most links, and the answer with fewer links off is kept.
 *
 * @param links  The signal's links of this epoch, tree and held.
 * @param shifts The shifts of the last epoch (read), and those of this one (written: the stations and satellites of
 *               @p links alone).
 * @return Each link's own error (cycles), in the order of @p links; 0 for a link that is right.
 */
std::vector<long long> ringFixTruthSettle(const std::vector<RingFixTruthLink>& links, RingFixTruthShifts& shifts);

/**
 * @brief The links off that are named on a tie: an answer with as few links off leaves the link right.
 *
 * Each link off is held right in turn (its station's shift moved, its satellite's moved, all shifts grown anew from the
 * two), the others settle, and the links off are counted again.  A tie counted is one; the search can miss one.  Above 24
 * links off the question is not asked, and each counts as named on a tie.
 *
 * @param links  The signal's links of this epoch.
 * @param shifts Their shifts, as @ref ringFixTruthSettle leaves them.
 * @return In the order of @p links: true for a link that is off under @p shifts and named on a tie.
 */
std::vector<bool> ringFixTruthTies(const std::vector<RingFixTruthLink>& links, const RingFixTruthShifts& shifts);

/**
 * @brief Judges the tree's links and frees the held links' truth from the tree's errors.
 *
 * Runs after the readings and before the audit.  No-op without the truth.
 *
 * @param run      The run.  Written: the truth's shifts and wrong tree links, the counters of the tree's links,
 *                 run.traces (RINGFIX truth_tree events: a tree link that turns wrong, changes its error or ends).
 *                 Read: the ring fix's links, run.setup.stations.
 * @param ep       The epoch: ep.events.phase_datum.chain (the tree's targets), ep.se.time, ep.clock.pl_now_s.
 * @param chain    The chain this epoch (the links' cycles).
 * @param readings Written: each link's @ref RingFixDecideObs::tree_off1, @ref RingFixDecideObs::tree_off2 and
 *                 @ref RingFixDecideObs::truth_tied.
 */
void networkRingFixTruthTree(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideChain& chain,
                             RingFixDecideReadings& readings);

/**
 * @brief Judges this epoch's decisions, each with the links held before and those decided beside it.
 * @param rf       The ring fix (its truth and the last shifts; read).
 * @param readings This epoch's readings, after @ref networkRingFixTruthTree.
 * @param events   The decision step's events.
 * @return Each hold with true integers -> whether it is right by itself; empty without the truth.  A decision that is only logged is judged
 *         against the links held.
 */
std::map<RingFixLinkId, bool> ringFixTruthDecisions(const NetworkRingFix& rf, const RingFixDecideReadings& readings,
                                                    const std::vector<RingFixEvent>& events);

/**
 * @brief The run-end line of the tree's links.
 * @param rf    The ring fix (its counters and truth).
 * @param names The stations' names by roster index.
 * @return The line, empty without the truth.
 */
std::string ringFixTruthTreeLine(const NetworkRingFix& rf, const std::vector<std::string>& names);

}  // namespace GnssProcessor
