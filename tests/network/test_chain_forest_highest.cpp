// Unit tests of the chain's tree grown from the highest links (network.phase_datum_eq34_highest_first;
// network/ar/ArcGraph.hpp, ForestRules::highest_first): suites ChainForestHighest and ChainHighestKey.
//
//   - the walk takes the highest link on offer from the whole hung part, not the links of one vertex;
//   - on random graphs the tree is the maximum spanning tree of the elevations (a Kruskal oracle);
//   - incumbent, held and lead arcs keep their precedence, and a detached fragment comes back whole;
//   - a slipped arc and an ineligible host are refused first and admitted last, highest first;
//   - a tie goes to the lowest arc index; off, the walk does not read the elevations;
//   - the key is off by default, reaches the election, and is inert without the chain.

#include "network/ar/ArcGraph.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"   // EpochEvents
#include "network/driver/RunTypes.hpp"
#include "network/solve/AnchorHygiene.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/state/RunContext.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

namespace GnssProcessor {
namespace {

using namespace arcgraph;

ArcRow row(int station, int prn, double elevation_deg) {
    ArcRow r;
    r.station       = StationId{station};
    r.sat           = SatId{System::GPS, prn};
    r.present       = 1;
    r.elevation_deg = elevation_deg;
    return r;
}

ArcGraph graphOf(int n_sta, int n_sat, const std::vector<ArcRow>& rows) {
    std::vector<StationId> so;
    for (int s = 0; s < n_sta; ++s) so.push_back(StationId{s});
    std::vector<SatId> ko;
    for (int k = 1; k <= n_sat; ++k) ko.push_back(SatId{System::GPS, k});
    return buildArcGraph(ArcFamily{System::GPS, {*SignalId::fromObsCode(System::GPS, "L1C")}}, so, ko, rows);
}

ForestRules highest() {
    ForestRules r;
    r.highest_first = true;
    return r;
}

std::vector<int> arcsInOrder(const SpanningForest& f) {
    std::vector<int> out;
    for (const TreeEdge& e : f.edges) out.push_back(e.arc);
    return out;
}

std::set<int> arcSet(const SpanningForest& f) {
    const std::vector<int> a = arcsInOrder(f);
    return {a.begin(), a.end()};
}

/// Stations A (root) and B, satellites x and y; A sees y high and x low, B sees x high and y in between.
ArcGraph twoByTwo() { return graphOf(2, 2, {row(0, 1, 10.0), row(0, 2, 80.0), row(1, 1, 70.0), row(1, 2, 60.0)}); }

// ---- The rule ----

TEST(ChainForestHighest, TheHighestLinkOnOfferIsTakenFromTheWholeHungPart) {
    const ArcGraph g = twoByTwo();
    const Component c = arcComponents(g, 1, {}).at(0);
    // As built: the root takes both its satellites, B hangs from the first.
    const SpanningForest plain = growChainForest(g, c, {stationVertex(g, 0)}, {}, ForestRules{}, {}, {});
    EXPECT_EQ(arcsInOrder(plain), (std::vector<int>{arcIndex(g, 0, 0), arcIndex(g, 0, 1), arcIndex(g, 1, 0)}));
    // Highest first: A-y (80), B-y (60, over A-x at 10), B-x (70): a chain of three.
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, highest(), {}, {});
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{arcIndex(g, 0, 1), arcIndex(g, 1, 1), arcIndex(g, 1, 0)}));
    EXPECT_EQ(f.parent_arc[static_cast<std::size_t>(satVertex(g, 0))], arcIndex(g, 1, 0));
    for (const TreeEdge& e : f.edges) {
        EXPECT_TRUE(e.highest_first);
        EXPECT_FALSE(e.from_incumbent);
        EXPECT_EQ(e.pass, 1);
    }
}

TEST(ChainForestHighest, TheLongevityOrderIsAnotherRule) {
    // With the elevations as durabilities, the longevity order sorts each vertex's links and the tree stays shallow: the
    // root still takes both its satellites.
    std::vector<ArcRow> rows = twoByTwo().rows;
    for (ArcRow& r : rows) r.durability = r.elevation_deg;
    const ArcGraph g = graphOf(2, 2, rows);
    const Component c = arcComponents(g, 1, {}).at(0);
    ForestRules longevity;
    longevity.by_durability = true;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, longevity, {}, {});
    EXPECT_EQ(arcSet(f).count(arcIndex(g, 0, 0)), 1u);
    EXPECT_EQ(arcSet(growChainForest(g, c, {stationVertex(g, 0)}, {}, highest(), {}, {})).count(arcIndex(g, 0, 0)), 0u);
}

TEST(ChainForestHighest, ATieGoesToTheLowestArcIndex) {
    const ArcGraph g = graphOf(2, 2, {row(0, 2, 50.0), row(0, 1, 50.0), row(1, 1, 50.0), row(1, 2, 50.0)});
    const Component c = arcComponents(g, 1, {}).at(0);
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, highest(), {}, {});
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{0, 1, 2}));
}

TEST(ChainForestHighest, OffTheWalkDoesNotReadTheElevations) {
    std::mt19937 rng(20261208);
    std::uniform_real_distribution<double> el(5.0, 90.0);
    for (int trial = 0; trial < 50; ++trial) {
        std::vector<ArcRow> with, without;
        for (int s = 0; s < 6; ++s)
            for (int k = 1; k <= 5; ++k)
                if (rng() % 2 == 0) {
                    with.push_back(row(s, k, el(rng)));
                    without.push_back(row(s, k, 0.0));
                }
        const ArcGraph a = graphOf(6, 5, with), b = graphOf(6, 5, without);
        const std::vector<Component> ca = arcComponents(a, 1, {});
        for (const Component& c : ca) {
            const int root = stationVertex(a, c.stations.front());
            const SpanningForest fa = growChainForest(a, c, {root}, {}, ForestRules{}, {}, {});
            const SpanningForest fb = growChainForest(b, c, {root}, {}, ForestRules{}, {}, {});
            EXPECT_EQ(arcsInOrder(fa), arcsInOrder(fb));
            EXPECT_EQ(fa.station_order, fb.station_order);
        }
    }
}

/// The maximum spanning tree of a component by Kruskal's rule, the oracle of the growth.
std::set<int> maxSpanningTree(const ArcGraph& g, const Component& c) {
    std::vector<int> parent(g.stations.size() + g.sats.size());
    std::iota(parent.begin(), parent.end(), 0);
    const auto find = [&](int v) {
        while (parent[static_cast<std::size_t>(v)] != v) v = parent[static_cast<std::size_t>(v)];
        return v;
    };
    std::vector<int> arcs = c.arcs;
    std::sort(arcs.begin(), arcs.end(), [&](int x, int y) {
        return g.rows[static_cast<std::size_t>(x)].elevation_deg > g.rows[static_cast<std::size_t>(y)].elevation_deg;
    });
    std::set<int> out;
    for (int a : arcs) {
        const int u = find(stationVertex(g, g.row_station[static_cast<std::size_t>(a)]));
        const int v = find(satVertex(g, g.row_sat[static_cast<std::size_t>(a)]));
        if (u == v) continue;
        parent[static_cast<std::size_t>(u)] = v;
        out.insert(a);
    }
    return out;
}

TEST(ChainForestHighest, TheTreeIsTheMaximumSpanningTreeOfTheElevations) {
    std::mt19937 rng(146);
    std::uniform_real_distribution<double> el(5.0, 90.0);
    int n_checked = 0;
    for (int trial = 0; trial < 100; ++trial) {
        std::vector<ArcRow> rows;
        for (int s = 0; s < 12; ++s)
            for (int k = 1; k <= 9; ++k)
                if (rng() % 3 != 0) rows.push_back(row(s, k, el(rng)));
        const ArcGraph g = graphOf(12, 9, rows);
        for (const Component& c : arcComponents(g, 1, {})) {
            // Any root gives the same tree (the elevations are distinct), and every parent comes before its children.
            const std::set<int> want = maxSpanningTree(g, c);
            for (int s : {c.stations.front(), c.stations.back()}) {
                const SpanningForest f = growChainForest(g, c, {stationVertex(g, s)}, {}, highest(), {}, {});
                EXPECT_EQ(arcSet(f), want);
                EXPECT_EQ(f.edges.size() + 1, c.stations.size() + c.sats.size());
                std::set<int> seen{stationVertex(g, s)};
                for (const TreeEdge& e : f.edges) {
                    const int sv = stationVertex(g, g.row_station[static_cast<std::size_t>(e.arc)]);
                    const int kv = satVertex(g, g.row_sat[static_cast<std::size_t>(e.arc)]);
                    EXPECT_EQ(seen.count(e.attaches_sat ? sv : kv), 1u);
                    EXPECT_TRUE(seen.insert(e.attaches_sat ? kv : sv).second);
                }
                ++n_checked;
            }
        }
    }
    EXPECT_GE(n_checked, 100);
}

// ---- What keeps its precedence ----

TEST(ChainForestHighest, AnIncumbentEdgeIsKeptUnderAHigherLink) {
    const ArcGraph g = twoByTwo();
    const Component c = arcComponents(g, 1, {}).at(0);
    const SpanningForest f =
        growChainForest(g, c, {stationVertex(g, 0)}, {arcIndex(g, 0, 0)}, highest(), {}, {});
    // A-x (10, the incumbent), then y: A-y (80).  B hangs from x (70, over B-y at 60).
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{arcIndex(g, 0, 0), arcIndex(g, 0, 1), arcIndex(g, 1, 0)}));
    EXPECT_TRUE(f.edges[0].from_incumbent);
    EXPECT_FALSE(f.edges[0].highest_first);
}

TEST(ChainForestHighest, AnUnchangedGraphKeepsTheWholeTree) {
    std::mt19937 rng(147);
    std::uniform_real_distribution<double> el(5.0, 90.0);
    std::vector<ArcRow> rows;
    for (int s = 0; s < 10; ++s)
        for (int k = 1; k <= 8; ++k) rows.push_back(row(s, k, el(rng)));
    const ArcGraph g = graphOf(10, 8, rows);
    const Component c = arcComponents(g, 1, {}).at(0);
    const SpanningForest first = growChainForest(g, c, {stationVertex(g, 0)}, {}, highest(), {}, {});
    for (ArcRow& r : rows) r.elevation_deg = el(rng);   // the sky has moved
    const ArcGraph later = graphOf(10, 8, rows);
    const SpanningForest next =
        growChainForest(later, c, {stationVertex(later, 0)}, arcsInOrder(first), highest(), {}, {});
    EXPECT_EQ(arcSet(next), arcSet(first));
    for (const TreeEdge& e : next.edges) EXPECT_TRUE(e.from_incumbent);
}

TEST(ChainForestHighest, ADetachedFragmentComesBackWholeThroughItsHighestLink) {
    // A hangs x; B, y and C are a fragment of incumbent edges (B-y, C-y).  The links to it: B-x (20) and C-x (40).
    const ArcGraph g = graphOf(3, 2, {row(0, 1, 50.0), row(1, 1, 20.0), row(2, 1, 40.0), row(1, 2, 15.0), row(2, 2, 12.0)});
    const Component c = arcComponents(g, 1, {}).at(0);
    const std::vector<int> incumbent{arcIndex(g, 0, 0), arcIndex(g, 1, 1), arcIndex(g, 2, 1)};
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, incumbent, highest(), {}, {});
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{arcIndex(g, 0, 0), arcIndex(g, 2, 0), arcIndex(g, 2, 1), arcIndex(g, 1, 1)}));
    EXPECT_TRUE(f.edges[1].highest_first);
    EXPECT_TRUE(f.edges[2].from_incumbent && f.edges[3].from_incumbent);
}

TEST(ChainForestHighest, AHeldLinkComesBeforeAHigherOne) {
    const ArcGraph g = twoByTwo();
    const Component c = arcComponents(g, 1, {}).at(0);
    std::vector<char> held(g.rows.size(), 0);
    held[static_cast<std::size_t>(arcIndex(g, 0, 0))] = 1;   // A-x, at 10 degrees
    ForestRules rules = highest();
    rules.held_arcs = &held;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    ASSERT_EQ(f.edges.size(), 3u);
    EXPECT_EQ(f.edges[0].arc, arcIndex(g, 0, 0));
    EXPECT_TRUE(f.edges[0].held_first);
    EXPECT_FALSE(f.edges[0].highest_first);
    EXPECT_EQ(f.edges[1].arc, arcIndex(g, 0, 1));   // A-y, the highest left
}

TEST(ChainForestHighest, AHeldLinkTheRuleReachesIsTakenBeforeTheNextHighest) {
    // Only B holds (B, x).  It is on offer once B is hung, and then goes before A-x although A-x is the higher here.
    const ArcGraph g = graphOf(2, 2, {row(0, 1, 59.0), row(0, 2, 80.0), row(1, 1, 5.0), row(1, 2, 60.0)});
    const Component c = arcComponents(g, 1, {}).at(0);
    std::vector<char> held(g.rows.size(), 0);
    held[static_cast<std::size_t>(arcIndex(g, 1, 0))] = 1;
    ForestRules rules = highest();
    rules.held_arcs = &held;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{arcIndex(g, 0, 1), arcIndex(g, 1, 1), arcIndex(g, 1, 0)}));
    EXPECT_TRUE(f.edges[2].held_first);
}

TEST(ChainForestHighest, ALeadArcComesBeforeAHigherOne) {
    const ArcGraph g = twoByTwo();
    const Component c = arcComponents(g, 1, {}).at(0);
    std::vector<char> lead(g.rows.size(), 0);
    lead[static_cast<std::size_t>(arcIndex(g, 0, 0))] = 1;
    ForestRules rules = highest();
    rules.lead_rank = &lead;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    ASSERT_EQ(f.edges.size(), 3u);
    EXPECT_EQ(f.edges[0].arc, arcIndex(g, 0, 0));
    EXPECT_EQ(f.edges[0].lead, 1);
    EXPECT_EQ(f.edges[1].arc, arcIndex(g, 0, 1));
}

// ---- The new-edge test ----

TEST(ChainForestHighest, ASlippedArcIsRefusedWhileAnotherRouteExists) {
    std::vector<ArcRow> rows = twoByTwo().rows;
    rows[1].slipped = 1;   // A-y, the highest
    const ArcGraph g = graphOf(2, 2, rows);
    const Component c = arcComponents(g, 1, {}).at(0);
    ForestRules rules = highest();
    rules.refuse_slipped_first = true;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    EXPECT_EQ(arcsInOrder(f), (std::vector<int>{arcIndex(g, 0, 0), arcIndex(g, 1, 0), arcIndex(g, 1, 1)}));
    for (const TreeEdge& e : f.edges) EXPECT_FALSE(e.slipped);
}

TEST(ChainForestHighest, TheSecondPassTakesTheHighestOfTheRefusedArcs) {
    // y is reached only through slipped or ineligible arcs: A-y (30, slipped), B-y (45, ineligible).
    std::vector<ArcRow> rows{row(0, 1, 50.0), row(1, 1, 50.0), row(0, 2, 30.0), row(1, 2, 45.0)};
    rows[2].slipped       = 1;
    rows[3].eligible_host = false;
    const ArcGraph g = graphOf(2, 2, rows);
    const Component c = arcComponents(g, 1, {}).at(0);
    ForestRules rules = highest();
    rules.refuse_slipped_first    = true;
    rules.refuse_ineligible_first = true;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    ASSERT_EQ(f.edges.size(), 3u);
    EXPECT_EQ(f.edges[2].arc, arcIndex(g, 1, 1));
    EXPECT_EQ(f.edges[2].pass, 2);
    EXPECT_TRUE(f.edges[2].ineligible_host);
    EXPECT_TRUE(f.edges[2].highest_first);
}

TEST(ChainForestHighest, AnArcOfOneBandOnlyIsNoEdgeOfThePair) {
    std::vector<ArcRow> rows = twoByTwo().rows;
    for (ArcRow& r : rows) r.present = 3;
    rows[1].present = 1;   // A-y, the highest, on the first band only
    const ArcGraph g = graphOf(2, 2, rows);
    const Component c = arcComponents(g, 3, {}).at(0);
    ForestRules rules = highest();
    rules.band_mask = 3;
    const SpanningForest f = growChainForest(g, c, {stationVertex(g, 0)}, {}, rules, {}, {});
    EXPECT_EQ(arcSet(f).count(arcIndex(g, 0, 1)), 0u);
    EXPECT_EQ(f.edges.size(), 3u);
}

// ---- The key ----

/// Loads a minimal ppp-rtk-network configuration with @p network_lines in its network section.
std::unique_ptr<GnssConfig> loadCfg(LogManager& log, const std::string& network_lines) {
    auto cfg = std::make_unique<GnssConfig>();
    const std::filesystem::path p = gnss_test::tempDir() / "chain_highest_first.json";
    {
        std::ofstream f(p);
        f << "{\n"
             "  \"processing\": {\n"
             "    \"mode\": \"ppp-rtk-network\",\n"
             "    \"active_systems\": [ \"GPS\" ],\n"
             "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
             "  },\n"
             "  \"network\": {\n"
             "    \"clock_datum_station\": \"AAAA\",\n"
          << network_lines
          << "    \"stations\": [\n"
             "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
             "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
             "    ]\n"
             "  }\n"
             "}\n";
    }
    EXPECT_TRUE(cfg->loadFromJson(p, log));
    std::error_code ec;
    std::filesystem::remove(p, ec);
    return cfg;
}

const std::string kChain = "    \"phase_datum_eq34\": true,\n";
const std::string kKey   = "    \"phase_datum_eq34_highest_first\": true,\n";

TEST(ChainHighestKey, TheKeyIsOffByDefaultAndLoads) {
    LogManager log;
    EXPECT_FALSE(NetworkConfig{}.phase_datum_eq34_highest_first);
    EXPECT_FALSE(GnssConfig{}.networkPhaseDatumEq34HighestFirst());
    const auto off = loadCfg(log, kChain);
    EXPECT_FALSE(off->networkPhaseDatumEq34HighestFirst());
    const auto on = loadCfg(log, kChain + kKey);
    EXPECT_TRUE(on->networkPhaseDatumEq34HighestFirst());
    EXPECT_TRUE(NetworkRunContext(*on, on->getNetworkConfig()).knobs.eq34_highest_first);
    EXPECT_FALSE(NetworkRunContext(*off, off->getNetworkConfig()).knobs.eq34_highest_first);
}

TEST(ChainHighestKey, WithoutTheChainTheKnobIsOff) {
    LogManager log;
    const auto cfg = loadCfg(log, kKey);
    EXPECT_FALSE(NetworkRunContext(*cfg, cfg->getNetworkConfig()).knobs.eq34_highest_first);
}

/// One election of the chain over stations AAAA and BBBB with the elevations of twoByTwo() (AAAA the datum receiver by
/// coverage): the pinned (station index, ambiguity) pairs, and the run's counters.
std::set<std::pair<int, std::string>> electTwoByTwo(const GnssConfig& cfg, ChainDatumCounters::Eq34HighestFirst& tally) {
    std::vector<NetStation> stations(2);
    stations[0].name = "AAAA";
    stations[1].name = "BBBB";
    PhaseDatumCandidates cnd;
    cnd.sat_el.resize(2);
    cnd.usable_keys.resize(2);
    const std::map<std::pair<int, std::string>, double> el{
        {{0, "G01"}, 10.0}, {{0, "G02"}, 80.0}, {{1, "G01"}, 70.0}, {{1, "G02"}, 60.0}};
    for (const auto& [arc, deg] : el) {
        const auto i = static_cast<std::size_t>(arc.first);
        const std::string amb = arc.second + "_L1C";
        cnd.sat_el[i][arc.second]  = deg;
        cnd.usable_keys[i][amb]    = StateKeys::makeSatPhaseBiasKey(arc.second, "L1C");
        cnd.union_keys[amb]        = StateKeys::makeSatPhaseBiasKey(arc.second, "L1C");
        cnd.cover['G'][i]          = i == 0 ? 9 : 1;
        cnd.cand_set['G'].insert(i);
    }
    NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
    std::set<std::string> shared;
    EpochEvents ev;
    const std::set<std::pair<int, std::string>> no_slips;
    // Its own logger: LogManager re-initialisation empties the registry, so the default logger may be null here.
    const auto logger = std::make_shared<spdlog::logger>("chain_highest", std::make_shared<spdlog::sinks::null_sink_mt>());
    networkElectChainDatum(ctx, cfg, logger, stations, {true, true}, cnd, AnchorHygiene{}, no_slips,
                           shared, ev);
    tally = ctx.counters.eq34_highest;
    std::set<std::pair<int, std::string>> pins;
    for (int i = 0; i < 2; ++i)
        for (const auto& [amb, target] : stations[static_cast<std::size_t>(i)].pinned_amb_targets) pins.insert({i, amb});
    return pins;
}

TEST(ChainHighestKey, TheElectionGrowsFromTheHighestLinks) {
    LogManager log;
    ChainDatumCounters::Eq34HighestFirst off, on;
    const std::set<std::pair<int, std::string>> as_built = electTwoByTwo(*loadCfg(log, kChain), off);
    EXPECT_EQ(as_built, (std::set<std::pair<int, std::string>>{{0, "G01_L1C"}, {0, "G02_L1C"}, {1, "G01_L1C"}}));
    EXPECT_EQ(off.elections, 0);
    EXPECT_EQ(off.edges, 0);
    const std::set<std::pair<int, std::string>> grown = electTwoByTwo(*loadCfg(log, kChain + kKey), on);
    EXPECT_EQ(grown, (std::set<std::pair<int, std::string>>{{0, "G02_L1C"}, {1, "G02_L1C"}, {1, "G01_L1C"}}));
    EXPECT_EQ(on.elections, 1);
    EXPECT_EQ(on.edges, 3);
    EXPECT_EQ(on.held, 0);
    EXPECT_EQ(on.kept, 0);
    EXPECT_EQ(on.max_depth, 3);
}

}  // namespace
}  // namespace GnssProcessor
