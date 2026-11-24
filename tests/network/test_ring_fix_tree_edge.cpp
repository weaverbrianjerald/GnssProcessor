/**
 * @file test_ring_fix_tree_edge.cpp
 * @brief The tree-edge test of the chain (network.ring_fix.tree_edge_test; card TET).
 *
 * RingFixTreeEdge: the crossing score's orientation and statistics on a hand-built tree (each chord's cycle written
 * out, each orientation checked against the child side); the child side of an edge; the null's quantiles; the
 * reconciling step on the day-130 case; the flag step (raised after the standing count, cleared by the score, cleared
 * when the edge leaves the tree, never raised under 12 chords or below the mean bound) with its counters' closure.
 */
#include "network/ar/ArcGraph.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixTreeEdge.hpp"
#include "common/GnssIdentity.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

ArcId arc(int station, const char* sat) {
    return ArcId{StationId{station}, *SatId::parse(sat), *SignalId::fromObsCode(System::GPS, "L1C")};
}

arcgraph::Cycle cycle(std::vector<std::pair<ArcId, int>> terms) {
    arcgraph::Cycle c;
    for (const auto& [a, k] : terms) c.terms.push_back({a, k});
    std::sort(c.terms.begin(), c.terms.end(),
              [](const arcgraph::CycleTerm& x, const arcgraph::CycleTerm& y) { return x.arc < y.arc; });
    return c;
}

// The tree: R0 - G01 (A: G01 below R0), G01 - R1 (B: R1 below G01), R1 - G02 (C: G02 below R1), G02 - R2 (D: R2 below
// G02).  Chord X = R0-G02: X +1, then G02 -> R1 over C (satellite to station, -1), R1 -> G01 over B (+1), G01 -> R0
// over A (-1).  Chord Z = R2-G01: Z +1, G01 -> R1 over B (-1), R1 -> G02 over C (+1), G02 -> R2 over D (-1).
const std::vector<arcgraph::CrossingEdge> kEdges = {
    {arc(0, "G01"), true}, {arc(1, "G01"), false}, {arc(1, "G02"), true}, {arc(2, "G02"), false}};

}  // namespace

// X's station R0 is on no edge's child side (-1 on A, B, C); Z's station R2 is on the child side of B, C and D (+1).
TEST(RingFixTreeEdge, CrossingScoresOrientByTheChildSide) {
    const arcgraph::Cycle cx = cycle({{arc(0, "G02"), 1}, {arc(1, "G02"), -1}, {arc(1, "G01"), 1}, {arc(0, "G01"), -1}});
    const arcgraph::Cycle cz = cycle({{arc(2, "G01"), 1}, {arc(1, "G01"), -1}, {arc(1, "G02"), 1}, {arc(2, "G02"), -1}});
    const std::vector<arcgraph::CrossingChord> chords = {{arc(0, "G02"), &cx, 0.30}, {arc(2, "G01"), &cz, 0.30}};
    const std::vector<arcgraph::CrossingScore> sc = arcgraph::crossingScores(kEdges, chords, 0.1);
    ASSERT_EQ(sc.size(), 4u);
    // A: X alone, oriented -0.30.
    EXPECT_EQ(sc[0].n, 1);
    EXPECT_NEAR(sc[0].m, -0.30, 1e-12);
    EXPECT_DOUBLE_EQ(sc[0].s, 1.0);
    // B and C: X at -0.30 and Z at +0.30: the circular mean is the half cycle, neither within 0.1 of it.
    for (int i : {1, 2}) {
        EXPECT_EQ(sc[static_cast<std::size_t>(i)].n, 2);
        EXPECT_NEAR(std::abs(sc[static_cast<std::size_t>(i)].m), 0.5, 1e-9);
        EXPECT_DOUBLE_EQ(sc[static_cast<std::size_t>(i)].s, 0.0);
    }
    // D: Z alone, oriented +0.30.
    EXPECT_EQ(sc[3].n, 1);
    EXPECT_NEAR(sc[3].m, 0.30, 1e-12);
}

// A cycle traversed the other way (the chord at -1) gives the same orientations; a chord without a cycle, or whose
// cycle does not hold it, is skipped.
TEST(RingFixTreeEdge, CrossingScoresAreFreeOfTheCycleDirection) {
    const arcgraph::Cycle cx = cycle({{arc(0, "G02"), -1}, {arc(1, "G02"), 1}, {arc(1, "G01"), -1}, {arc(0, "G01"), 1}});
    const arcgraph::Cycle other = cycle({{arc(1, "G02"), 1}, {arc(1, "G01"), -1}});
    const std::vector<arcgraph::CrossingChord> chords = {
        {arc(0, "G02"), &cx, 0.25}, {arc(2, "G01"), nullptr, 0.4}, {arc(2, "G01"), &other, 0.4}};
    const std::vector<arcgraph::CrossingScore> sc = arcgraph::crossingScores(kEdges, chords, 0.1);
    EXPECT_EQ(sc[0].n, 1);
    EXPECT_NEAR(sc[0].m, -0.25, 1e-12);
    EXPECT_EQ(sc[1].n, 1);
    EXPECT_EQ(sc[3].n, 0);
}

// Many chords near one remainder: n, m and the share within 0.1 (one far chord).
TEST(RingFixTreeEdge, CrossingShareCountsTheChordsNearTheMean) {
    const arcgraph::Cycle cz = cycle({{arc(2, "G01"), 1}, {arc(1, "G01"), -1}, {arc(1, "G02"), 1}, {arc(2, "G02"), -1}});
    std::vector<arcgraph::CrossingChord> chords;
    for (double r : {0.36, 0.38, 0.40, 0.37, -0.10}) chords.push_back({arc(2, "G01"), &cz, r});
    const std::vector<arcgraph::CrossingScore> sc = arcgraph::crossingScores(kEdges, chords, 0.1);
    EXPECT_EQ(sc[3].n, 5);
    EXPECT_NEAR(sc[3].s, 0.8, 1e-12);
    EXPECT_GT(sc[3].m, 0.3);
    EXPECT_LT(sc[3].m, 0.38);
}

TEST(RingFixTreeEdge, ChildSideStopsAtTheEdge) {
    arcgraph::IntTree t;
    const std::vector<std::pair<int, int>> e = {{0, 10}, {10, 1}, {1, 11}, {11, 2}};   // R0-G01-R1-G02-R2
    for (const auto& [a, b] : e) {
        t.adj[a].insert(b);
        t.adj[b].insert(a);
        t.vertices.insert(a);
        t.vertices.insert(b);
    }
    EXPECT_EQ(arcgraph::childSide(t, 10, 0), (std::set<int>{10, 1, 11, 2}));
    EXPECT_EQ(arcgraph::childSide(t, 1, 10), (std::set<int>{1, 11, 2}));
    EXPECT_EQ(arcgraph::childSide(t, 2, 11), (std::set<int>{2}));
    EXPECT_TRUE(arcgraph::childSide(t, 99, 0).empty());
}

TEST(RingFixTreeEdge, QuantilesAndStepAsRegistered) {
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(false, 5), 1.000);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(false, 11), 1.000);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(false, 12), 0.933);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(false, 39), 0.850);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(false, 135), 0.729);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(true, 19), 0.889);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(true, 20), 0.897);
    EXPECT_DOUBLE_EQ(ringFixTreeEdgeQuantile(true, 40), 0.700);
    // Day 130's edge: m -0.376 on GPS L1/L2, the step one wide-lane cycle (card TET: k = -1).
    EXPECT_EQ(ringFixTreeEdgeStep(-0.376, 0.19029367279836487, 0.24421021342456825), -1);
    EXPECT_EQ(ringFixTreeEdgeStep(0.0, 0.19029367279836487, 0.24421021342456825), 0);
    EXPECT_EQ(ringFixTreeEdgeStep(0.3, 0.2, 0.2), 0);   // not a pair
}

namespace {

RingFixTreeEdgeObs edgeObs(int station, int n, double m, double s, bool wide = false) {
    RingFixTreeEdgeObs o;
    o.edge = {station, "G05", "L1C"};
    o.wide_lane = wide;
    o.score.n = n;
    o.score.m = m;
    o.score.s = s;
    return o;
}

}  // namespace

// Raised at the fifth consecutive sampled epoch, cleared by the score, raised again, cleared when the edge leaves.
TEST(RingFixTreeEdge, FlagStandsFiveSampledEpochsAndClears) {
    RingFixTreeEdgeTest T;
    double t = 0.0;
    for (int k = 0; k < 4; ++k) EXPECT_TRUE(ringFixTreeEdgeFlagStep(T, {edgeObs(0, 135, -0.38, 0.80)}, t += 120).empty());
    std::vector<RingFixTreeEdgeEvent> e = ringFixTreeEdgeFlagStep(T, {edgeObs(0, 135, -0.38, 0.80)}, t += 120);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].raised);
    EXPECT_EQ(e[0].score.n, 135);
    EXPECT_EQ(T.flags, 1);
    e = ringFixTreeEdgeFlagStep(T, {edgeObs(0, 135, -0.38, 0.50)}, t += 120);   // the share falls under 0.729
    ASSERT_EQ(e.size(), 1u);
    EXPECT_FALSE(e[0].raised);
    EXPECT_STREQ(e[0].cause, "score");
    EXPECT_DOUBLE_EQ(e[0].flagged_s, 120.0);
    for (int k = 0; k < 5; ++k) e = ringFixTreeEdgeFlagStep(T, {edgeObs(0, 40, 0.30, 0.75)}, t += 120);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].raised);
    e = ringFixTreeEdgeFlagStep(T, {}, t += 120);   // the edge left the tree
    ASSERT_EQ(e.size(), 1u);
    EXPECT_STREQ(e[0].cause, "gone");
    EXPECT_TRUE(T.edges.empty());
    EXPECT_EQ(T.flags, 2);
    EXPECT_EQ(T.clears, 2);
}

// Under 12 chords the share cannot exceed the quantile 1.000; a mean under 0.2 never flags; one failing epoch restarts
// the standing count.
TEST(RingFixTreeEdge, FlagNeedsTheNullTheMeanAndAnUnbrokenRun) {
    RingFixTreeEdgeTest T;
    double t = 0.0;
    for (int k = 0; k < 10; ++k) {
        EXPECT_TRUE(ringFixTreeEdgeFlagStep(T, {edgeObs(0, 11, 0.4, 1.0)}, t += 120).empty());
        EXPECT_TRUE(ringFixTreeEdgeFlagStep(T, {edgeObs(1, 60, 0.19, 1.0)}, t += 120).empty());
    }
    for (int k = 0; k < 4; ++k) ringFixTreeEdgeFlagStep(T, {edgeObs(2, 20, 0.3, 0.9)}, t += 120);
    ringFixTreeEdgeFlagStep(T, {edgeObs(2, 20, 0.3, 0.8)}, t += 120);   // 0.8 <= 0.850: the run breaks
    for (int k = 0; k < 4; ++k) EXPECT_TRUE(ringFixTreeEdgeFlagStep(T, {edgeObs(2, 20, 0.3, 0.9)}, t += 120).empty());
    EXPECT_EQ(ringFixTreeEdgeFlagStep(T, {edgeObs(2, 20, 0.3, 0.9)}, t += 120).size(), 1u);
    EXPECT_EQ(T.flags, 1);
    EXPECT_EQ(T.clears, 0);
    // Galileo is read against its own column: 20 chords need s above 0.897.
    RingFixTreeEdgeTest G;
    for (int k = 0; k < 6; ++k) EXPECT_TRUE(ringFixTreeEdgeFlagStep(G, {edgeObs(0, 20, 0.34, 0.89, true)}, t += 120).empty());
}

TEST(RingFixTreeEdge, ModeNames) {
    EXPECT_STREQ(ringFixTreeEdgeModeName(RingFixTreeEdgeMode::Off), "off");
    EXPECT_STREQ(ringFixTreeEdgeModeName(RingFixTreeEdgeMode::Flag), "flag");
    EXPECT_STREQ(ringFixTreeEdgeModeName(RingFixTreeEdgeMode::Cut), "cut");
}
