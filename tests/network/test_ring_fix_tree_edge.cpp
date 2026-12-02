/**
 * @file test_ring_fix_tree_edge.cpp
 * @brief The tree-edge test of the chain (network.ring_fix.tree_edge_test; card TET).
 *
 * RingFixTreeEdge: the crossing score's orientation and statistics on a hand-built tree (each chord's cycle written
 * out, each orientation checked against the child side); the child side of an edge; the null's quantiles; the
 * reconciling step on the day-130 case; the flag step (raised after the standing count, cleared by the score, cleared
 * when the edge leaves the tree, never raised under 12 chords or below the mean bound) with its counters' closure;
 * under "cut", the choice of one edge per family (the largest n x s, none while the family has a request pending)
 * and the bar a cut puts on the link's integers in the decision step.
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

namespace {

RingFixTreeEdgeObs familyObs(int station, const char* sat, const char* sig, int n, double s) {
    RingFixTreeEdgeObs o;
    o.edge = {station, sat, sig};
    o.group = std::string(sat).substr(0, 1) + "|" + sig;
    o.score.n = n;
    o.score.m = 0.4;
    o.score.s = s;
    return o;
}

}  // namespace

// One cut per family: the flagged edge with the largest n x s; an unflagged edge is never cut.
TEST(RingFixTreeEdge, ChooseCutsTakesTheLargestScorePerFamily) {
    RingFixTreeEdgeTest T;
    const std::vector<RingFixTreeEdgeObs> scored = {
        familyObs(0, "G05", "L1C", 20, 0.90),   // 18.0
        familyObs(1, "G07", "L1C", 30, 0.80),   // 24.0: the GPS cut
        familyObs(2, "G09", "L1C", 60, 0.95),   // not flagged
        familyObs(3, "E11", "L1C", 15, 0.95),   // the Galileo cut
    };
    for (const RingFixTreeEdgeObs& o : scored) T.edges[o.edge].flagged = true;
    T.edges[scored[2].edge].flagged = false;
    const std::vector<std::size_t> cuts = ringFixTreeEdgeChooseCuts(T, scored);
    ASSERT_EQ(cuts.size(), 2u);
    EXPECT_EQ(cuts[0], 1u);
    EXPECT_EQ(cuts[1], 3u);
}

// A family whose request no election has read yet takes no second cut; the other family still does.
TEST(RingFixTreeEdge, ChooseCutsSkipsAFamilyWithAPendingRequest) {
    RingFixTreeEdgeTest T;
    const std::vector<RingFixTreeEdgeObs> scored = {familyObs(0, "G05", "L1C", 20, 0.90),
                                                    familyObs(3, "E11", "L1C", 15, 0.95)};
    for (const RingFixTreeEdgeObs& o : scored) T.edges[o.edge].flagged = true;
    RingFixTreeEdgeCut pending;
    pending.group = "G|L1C";
    T.requests[{4, "G12", "L1C"}] = pending;
    const std::vector<std::size_t> cuts = ringFixTreeEdgeChooseCuts(T, scored);
    ASSERT_EQ(cuts.size(), 1u);
    EXPECT_EQ(cuts[0], 1u);
    EXPECT_TRUE(ringFixTreeEdgeChooseCuts(RingFixTreeEdgeTest{}, scored).empty());   // nothing flagged
}

namespace {

constexpr double kGpsL1 = 0.19029367279836487;
constexpr double kGpsL2 = 0.24421021342456825;

RingFixDecideObs gpsFloat(const RingFixLinkId& id, long long n1, long long n2) {
    RingFixDecideObs o;
    o.id = id;
    o.lambda1 = kGpsL1;
    o.lambda2 = kGpsL2;
    o.have_float = true;
    o.f1 = static_cast<double>(n1) + 0.02;
    o.f2 = static_cast<double>(n2) + 0.02 * (kGpsL2 / kGpsL1);
    o.q11 = 1e-5;
    o.q12 = 0.9e-5;
    o.q22 = 1e-5;
    o.ring = 2;
    o.candidate = true;
    o.root = "S30000SIM";
    o.carry_ok = true;
    o.relevel1_s = 1000.0;
    o.relevel2_s = 1000.0;
    return o;
}

}  // namespace

// A cut's bar refuses the barred pair in the decision until it ends, and only that pair.
TEST(RingFixTreeEdge, ABarRefusesTheBarredIntegersUntilItEnds) {
    const RingFixLinkId id{3, "G05", "L1C", "L2W"};
    double now = 100000.0;
    NetworkRingFix rf;
    RingFixLink& L = rf.links[id];
    L.chord_since_s = now - 2.0 * kRingFixWindowDefaultS;
    L.last_chord_s = now - 30.0;
    L.barred_until_s = now + 120.0;   // four epochs at 30 s
    L.barred_n1 = 11;
    L.barred_n2 = 7;
    for (int k = 0; k < 3; ++k, now += 30.0) {
        const auto ev = ringFixDecideStep(rf, {gpsFloat(id, 11, 7)}, now);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].kind, RingFixEvent::Kind::Refuse);
        EXPECT_EQ(ev[0].refuse, RingFixRefuse::Barred);
    }
    EXPECT_EQ(rf.counters.refused[static_cast<std::size_t>(RingFixRefuse::Barred)], 3);
    EXPECT_STREQ(ringFixRefuseName(RingFixRefuse::Barred), "barred");
    // Another pair is not barred: it counts toward its persistence.
    const auto other = ringFixDecideStep(rf, {gpsFloat(id, 10, 7)}, now);
    ASSERT_EQ(other.size(), 1u);
    EXPECT_EQ(other[0].refuse, RingFixRefuse::Persist);
    now += 30.0;
    ASSERT_EQ(now, L.barred_until_s);
    // From the bar's end the barred pair is decided like any other, at the end of its persistence.
    std::vector<RingFixEvent> ev;
    for (int k = 0; k < kRingFixPersistDefaultEpochs; ++k, now += 30.0) ev = ringFixDecideStep(rf, {gpsFloat(id, 11, 7)}, now);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, RingFixEvent::Kind::Hold);
    EXPECT_EQ(rf.links.at(id).n1, 11);
}

TEST(RingFixTreeEdge, CutOutcomeNames) {
    EXPECT_STREQ(ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome::Pending), "pending");
    EXPECT_STREQ(ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome::Deseated), "deseated");
    EXPECT_STREQ(ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome::InPlace), "in_place");
    EXPECT_STREQ(ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome::Gone), "gone");
}
