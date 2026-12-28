#pragma once
/**
 * @file RingFixTreeEdge.hpp
 * @brief The tree-edge test of the chain (network.ring_fix.tree_edge_test): a tree edge scored
 *        against the float chords that cross it.
 *
 * Why: a held link that enters the tree keeps its integer as the edge's pin; if that integer is wrong, the
 * edge fits its own phase by construction and nothing sees it, while every chord across it carries the error.
 * The score (arcgraph::crossingScores) reads, for each tree edge of a pair family's first band, the oriented
 * signed remainders of the chords whose fundamental cycle holds the edge: the narrow lane (the
 * ionosphere-free band-1 float with the wide lane rounded, minus its integer) for GPS and BeiDou, the wide lane
 * for Galileo E1/E5a, where a wide-lane cycle moves the narrow lane by only 0.05 cycle.  The chords are the
 * family's links with a float that are neither held nor tree edges.
 *
 * The flag, on n (the crossing chords), m (the circular mean of their remainders) and s (the share of them within
 * kRingFixTreeEdgeNear of m): n of kRingFixTreeEdgeMinChords or more, s above the null's 99.9 % quantile for n
 * (ringFixTreeEdgeQuantile), |m| of kRingFixTreeEdgeMinAbsMean or more, standing at kRingFixTreeEdgeStanding
 * consecutive sampled epochs; it clears at the first sampled epoch the condition fails or the edge has left the tree.
 * Sampled at every kRingFixTreeEdgeStride-th epoch the ring fix decides, as the null was.  Events TREE_EDGE flag and
 * clear (edge, n, m, s, the reconciling step k, the stations on the child's side); counters in the run-end report.
 *
 * Under "cut", at each sampled epoch and per family, the flagged edge with the largest n x s is cut at the next
 * election (ringFixTreeEdgeChooseCuts; the request is read by the chain's election through chainArcCut, and its
 * outcome by the hold epoch's stage networkRingFixHoldTreeEdgeCuts, which re-opens the link's carried entries and
 * bars its integers for kRingFixTreeEdgeBarS); every edge of that family restarts its standing count (a standing
 * flag clears with cause "cut"), so the next cut in the family needs a flag that stands its five sampled epochs
 * again.  The seam then follows each cut link to its return as a chord and its next decision (TREE_EDGE events
 * chord and decide).
 *
 * The limit: an integer shift common to a whole group moves no chord's remainder and is not seen.
 */

#include "network/ar/RingFix.hpp"    // NetworkRingFix, RingFixTreeEdgeTest, RingFixTreeEdgeMode
#include "network/ar/ArcGraph.hpp"   // arcgraph::CrossingScore

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct RingFixDecideReadings;   // network/ar/RingFixDecide.hpp
struct RingFixDecideAudit;      // network/ar/RingFixDecide.hpp

/// One scored tree edge at a sampled epoch, as the flag step reads it.
struct RingFixTreeEdgeObs {
    net::ArcTuple edge;             ///< (station, satellite, band-1 signal).
    bool          wide_lane{false}; ///< Its family is read in the wide lane (Galileo).
    arcgraph::CrossingScore score;  ///< Its crossing score.
    std::string   group;            ///< Its family's band-1 group ("G|L1C").
};

/// A flag's edge.
struct RingFixTreeEdgeEvent {
    bool          raised{true};     ///< True when the flag rises, false when it clears.
    net::ArcTuple edge;             ///< The edge.
    arcgraph::CrossingScore score;  ///< The score at the edge (zeros when the edge left the tree).
    const char*   cause{""};        ///< At a clearing: "score", "gone" or "cut" (its family's cut restarted the count).
    double        flagged_s{0.0};   ///< At a clearing: how long the flag stood (s).
};

/**
 * @brief The reconciling wide-lane step of an edge read in the narrow lane: the
 *        first k in -2..2 that minimises |wrap(m + k K)|, K = f2 / (f1 - f2) = lambda1 / (lambda2 - lambda1).
 * @param m       The edge's mean narrow-lane remainder (cycles).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m).
 * @return k (0 for wavelengths that do not form a pair).
 */
int ringFixTreeEdgeStep(double m, double lambda1, double lambda2);

/**
 * @brief One sampled epoch of the flag over this epoch's scored edges.
 * @param T      The test's state. Written: the edges' standing counts and flags, the counters.
 * @param scored This sampled epoch's scored edges (every tree edge of the families, any n).
 * @param now_s  The epoch (continuous GPS seconds).
 * @return The flags raised and cleared, the clearings of edges that left the tree first.
 */
std::vector<RingFixTreeEdgeEvent> ringFixTreeEdgeFlagStep(RingFixTreeEdgeTest& T,
                                                          const std::vector<RingFixTreeEdgeObs>& scored,
                                                          double now_s);

/**
 * @brief The cuts of one sampled epoch under "cut": per family, among this epoch's scored edges that stand flagged
 *        after the flag step, the one with the largest n x s (the first in @p scored on a tie); none in a family
 *        that already has a request pending.
 * @param T      The test's state after this epoch's flag step (read: the edges' flags, the pending requests).
 * @param scored This sampled epoch's scored edges.
 * @return Indices into @p scored, one per family that takes a cut, in the order of @p scored.
 */
std::vector<std::size_t> ringFixTreeEdgeChooseCuts(const RingFixTreeEdgeTest& T,
                                                   const std::vector<RingFixTreeEdgeObs>& scored);

/**
 * @brief The test's seam in the decide epoch (after the audit, before the decisions): at every sampled epoch,
 *        the score of every tree edge of the pair families from the epoch's chain record and chord readings,
 *        the flag step, the TREE_EDGE events and, under "cut", the cut requests; at every epoch, under "cut", each
 *        cut link's return as a chord and its next decision.  Returns at once with the test off.
 * @param run      The run. Written: run.ctx.carry.ring_fix->tree_edge, run.traces (TREE_EDGE events).
 *                 Read: the ring fix's links, run.setup.stations.
 * @param ep       The epoch: ep.se.time, ep.clock.pl_now_s, ep.events.phase_datum.chain (the chain record).
 * @param readings This epoch's chord readings (floats and gate readings).
 * @param audit    This epoch's audit (held_before: the links held before this epoch's decisions).
 */
void networkRingFixTreeEdgeTest(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                                const RingFixDecideAudit& audit);

}  // namespace GnssProcessor
