/**
 * @file test_ring_fix_truth_tree.cpp
 * @brief The truth audit names the links that are wrong by themselves, the tree's among them (network/ar/RingFixTruthTree.hpp).
 *
 * Cases:
 *  - links that differ from the truth by a shift of each station and satellite are all right, from no shifts and from those of an epoch before a
 *    move of the datum;
 *  - a wrong link of the tree is named, and two of them on one satellite, one of which carries a station;
 *  - where two answers are equally short, the link that changed since the last epoch is named;
 *  - the stage: four held links that close through a wrong tree link are right, the tree link is counted and kept by name; a held link wrong by
 *    itself is wrong; a tree link that no held link closes is counted apart; nothing happens without the truth;
 *  - decisions: on a satellite whose one link so far is a wrong one of the tree, two decisions of one epoch are right; one alone, and one against
 *    links that agree, is wrong.
 */

#include "../support/NetworkTestRun.hpp"

#include "common/GnssIdentity.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixDecide.hpp"
#include "network/ar/RingFixTruthTree.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/ChainFrame.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

const std::vector<std::string> kSats = {"G01", "G02", "G03", "G04", "G05", "G06"};

/// Every station sees every satellite; the integers are off by a shift of each, plus the errors named.
std::vector<RingFixTruthLink> sky(int n_sta, const std::map<std::pair<int, std::string>, long long>& errors, long long seed = 1) {
    std::vector<RingFixTruthLink> L;
    for (int s = 0; s < n_sta; ++s)
        for (std::size_t v = 0; v < kSats.size(); ++v) {
            const auto e = errors.find({s, kSats[v]});
            L.push_back({s, kSats[v], (seed * 7 * s) % 11 - 5 + (seed * 13 * static_cast<long long>(v)) % 17 - 8 + (e == errors.end() ? 0 : e->second)});
        }
    return L;
}

std::map<std::pair<int, std::string>, long long> named(const std::vector<RingFixTruthLink>& L, const std::vector<long long>& r) {
    std::map<std::pair<int, std::string>, long long> out;
    for (std::size_t i = 0; i < L.size(); ++i)
        if (r[i] != 0) out[{L[i].station, L[i].sat}] = r[i];
    return out;
}

/// Five stations and four satellites on L1C/L2W.  The tree: station 0 to every satellite, stations 1 to 4 to G01.  Every other link is held.
struct Bed {
    static constexpr int kSta = 5, kSat = 4;
    NetworkTestRun                           fx;
    std::list<ChainChordCycle>               cycles;
    RingFixDecideChain                       chain;
    std::map<std::pair<int, int>, long long> error;   ///< (station, satellite) -> what both integers of the link are off by.

    explicit Bed(bool with_truth = true) {
        for (int s = 0; s < kSta; ++s) fx.setup().stations.emplace_back().name = "STA" + std::to_string(s);
        fx.ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        if (!with_truth) return;
        rf().truth = std::make_unique<RingFixTruth>();
        for (int s = 0; s < kSta; ++s)
            for (int v = 0; v < kSat; ++v)
                for (int b = 0; b < 2; ++b) rf().truth->arcs[{s, kSats[v], sig(b)}] = {trueN(s, v, b), {}};
    }
    NetworkRingFix& rf() { return *fx.ctx().carry.ring_fix; }
    static const char* sig(int b) { return b == 0 ? "L1C" : "L2W"; }
    static bool tree(int s, int v) { return s == 0 || v == 0; }
    static long long trueN(int s, int v, int b) { return 1000 * (s + 1) + 37 * v - 500 * b; }
    /// What the network imposes: the true integer, a shift of the station and one of the satellite, and the link's own error.
    long long imposed(int s, int v, int b) const {
        const auto e = error.find({s, v});
        return trueN(s, v, b) + 3 * s - 5 * v + b + (e == error.end() ? 0 : e->second);
    }
    static ArcId arc(int s, int v, int b) {
        return ArcId{StationId{s}, *SatId::parse(kSats[static_cast<std::size_t>(v)]), *SignalId::fromObsCode(System::GPS, sig(b))};
    }

    /// One epoch: the readings as the decision forms them, the judgement, the audit.
    RingFixDecideReadings epoch(int n_held_sats = kSat) {
        auto rec = std::make_shared<ChainEpochObs>();
        rec->armed = true;
        for (int b = 0; b < 2; ++b)
            for (int s = 0; s < kSta; ++s)
                for (int v = 0; v < kSat; ++v) {
                    if (!tree(s, v)) continue;
                    ChainEdgeObs e;
                    e.sys = "G"; e.signal = sig(b); e.group = std::string("G|") + sig(b); e.station = s; e.sat = kSats[static_cast<std::size_t>(v)];
                    e.lambda_m = b == 0 ? 0.19 : 0.24;
                    e.target_m = e.lambda_m * static_cast<double>(imposed(s, v, b));
                    rec->edges.push_back(e);
                }
        fx.ep().events.phase_datum.chain = rec;
        cycles.clear();
        chain = {};
        rf().links.clear();
        RingFixDecideReadings R;
        for (int s = 1; s < kSta; ++s)
            for (int v = 1; v < kSat; ++v) {
                RingFixDecideObs o;
                o.id = {s, kSats[static_cast<std::size_t>(v)], "L1C", "L2W"};
                bool have[2] = {false, false};
                for (int b = 0; b < 2; ++b) {
                    ChainChordCycle c;
                    c.station = s; c.sat = o.id.sat; c.signal = sig(b);
                    c.cycle.terms = {{arc(s, v, b), 1}, {arc(0, v, b), -1}, {arc(0, 0, b), 1}, {arc(s, 0, b), -1}};
                    c.pin_sum_cyc = static_cast<double>(-imposed(0, v, b) + imposed(0, 0, b) - imposed(s, 0, b));
                    cycles.push_back(c);
                    chain.cyc_of[{s, o.id.sat, sig(b)}] = &cycles.back();
                    if (!rf().truth) continue;
                    std::vector<std::tuple<int, std::string, std::string, int>> terms;
                    for (const arcgraph::CycleTerm& t : c.cycle.terms) terms.emplace_back(t.arc.station.index, t.arc.sat.str(), sig(b), t.coeff);
                    have[b] = ringFixTruthFrameInteger(*rf().truth, terms, c.pin_sum_cyc, true, 0.0, 0.0, b == 0 ? o.truth1 : o.truth2);
                }
                o.have_truth = have[0] && have[1];
                RingFixLink& L = rf().links[o.id];
                L.held = v < n_held_sats;
                L.n1 = imposed(s, v, 0);
                L.n2 = imposed(s, v, 1);
                R.links.push_back(o);
            }
        networkRingFixTruthTree(fx.run(), fx.ep(), chain, R);
        networkRingFixDecideAudit(fx.run(), R);
        return R;
    }
};

}  // namespace

TEST(RingFixTruthTree, AShiftOfEachStationAndSatelliteIsNoError) {
    RingFixTruthShifts shifts;
    std::vector<RingFixTruthLink> L = sky(8, {});
    EXPECT_TRUE(named(L, ringFixTruthSettle(L, shifts)).empty());
    EXPECT_EQ(shifts.station.size(), 8u);
    EXPECT_EQ(shifts.sat.size(), kSats.size());
    L = sky(8, {}, 5);   // the datum of every station and satellite moved since the last epoch
    EXPECT_TRUE(named(L, ringFixTruthSettle(L, shifts)).empty());
    for (const RingFixTruthLink& l : L) EXPECT_EQ(l.off, shifts.station.at(l.station) + shifts.sat.at(l.sat));
    EXPECT_TRUE(ringFixTruthSettle({}, shifts).empty());
    EXPECT_TRUE(shifts.station.empty());
}

TEST(RingFixTruthTree, TheFewestLinksThatNoShiftExplainsAreNamed) {
    const std::map<std::pair<int, std::string>, long long> wrong = {{{2, "G02"}, -1}, {{7, "G02"}, -1}, {{4, "G05"}, 2}};
    for (const bool warm : {false, true}) {
        RingFixTruthShifts shifts;
        if (warm) ringFixTruthSettle(sky(8, {}), shifts);
        const std::vector<RingFixTruthLink> L = sky(8, wrong);
        EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)), wrong) << warm;
    }
}

// G09 is seen by two stations: either link could be the wrong one, and the last epoch says which of them moved.
TEST(RingFixTruthTree, OnATieTheLinkThatChangedIsNamed) {
    const auto with = [](long long at1, long long at5) {
        std::vector<RingFixTruthLink> L = sky(8, {});
        L.push_back({1, "G09", L[1 * kSats.size()].off + at1});
        L.push_back({5, "G09", L[5 * kSats.size()].off + at5});
        return L;
    };
    for (const int moved : {1, 5}) {
        RingFixTruthShifts shifts;
        std::vector<RingFixTruthLink> L = with(4, 4);
        ASSERT_TRUE(named(L, ringFixTruthSettle(L, shifts)).empty());
        L = with(moved == 1 ? 5 : 4, moved == 5 ? 5 : 4);
        for (int epoch = 0; epoch < 3; ++epoch) {
            const auto who = named(L, ringFixTruthSettle(L, shifts));
            ASSERT_EQ(who.size(), 1u);
            EXPECT_EQ(who.begin()->first, std::make_pair(moved, std::string("G09")));
            EXPECT_EQ(who.begin()->second, 1);
        }
    }
}

TEST(RingFixTruthTree, AWrongTreeLinkIsNamedAndTheLinksBehindItAreRight) {
    Bed bed;
    bed.epoch();
    const RingFixCounters& C = bed.rf().counters;
    EXPECT_EQ(C.truth_right, 12);
    EXPECT_EQ(C.truth_tree_right, 8);
    EXPECT_EQ(C.truth_wrong + C.truth_tree_wrong + C.truth_tree_open, 0);

    bed.error[{0, 1}] = -1;   // station 0's link to G02, on the path of the four held links of G02
    const RingFixDecideReadings R = bed.epoch();
    int behind = 0;
    for (const RingFixDecideObs& o : R.links) {
        const RingFixLink& L = bed.rf().links.at(o.id);
        EXPECT_TRUE(o.trueAt(L.n1, L.n2)) << o.id.station << " " << o.id.sat;
        EXPECT_FALSE(o.trueAt(L.n1 + 1, L.n2));
        behind += L.n1 != o.truth1 && L.n2 != o.truth2;   // what the frame of the epoch says of it
        EXPECT_EQ(L.n1 != o.truth1, o.id.sat == "G02");
    }
    EXPECT_EQ(behind, 4);
    EXPECT_EQ(C.truth_right, 24);
    EXPECT_EQ(C.truth_wrong, 0);
    EXPECT_EQ(C.truth_tree_wrong, 1);
    EXPECT_EQ(C.truth_tree_right, 15);
    const std::map<std::pair<int, std::string>, std::string> expected = {{{0, "G02"}, "L1C -1 L2W -1"}};
    EXPECT_EQ(bed.rf().truth->tree_wrong, expected);
    EXPECT_EQ(ringFixTruthTreeLine(bed.rf(), {"STA0", "STA1"}),
              "Network (ring fix truth audit, the tree's links): link-epochs right 15, WRONG 1, closed by no held link 0; wrong: STA0 G02 at 1 epoch(s).");

    bed.error = {{{3, 2}, 1}};   // the tree right again, one held link wrong by itself
    bed.epoch();
    EXPECT_EQ(C.truth_wrong, 1);
    EXPECT_EQ(C.truth_right, 35);
    EXPECT_EQ(C.truth_tree_wrong, 1);
    EXPECT_TRUE(bed.rf().truth->tree_wrong.empty());
}

TEST(RingFixTruthTree, ATreeLinkThatNoHeldLinkClosesIsCountedApart) {
    Bed bed;
    bed.error[{0, 3}] = 2;   // no link of G04 is held: nothing can tell
    bed.epoch(3);
    const RingFixCounters& C = bed.rf().counters;
    EXPECT_EQ(C.truth_right, 8);
    EXPECT_EQ(C.truth_tree_open, 1);
    EXPECT_EQ(C.truth_tree_right, 7);
    EXPECT_EQ(C.truth_tree_wrong + C.truth_wrong, 0);
}

TEST(RingFixTruthTree, ADecisionIsJudgedWithTheLinksDecidedBesideIt) {
    const auto hold = [](const Bed& bed, int s, int v, long long off = 0) {
        RingFixEvent ev;
        ev.kind = RingFixEvent::Kind::Hold;
        ev.id = {s, kSats[static_cast<std::size_t>(v)], "L1C", "L2W"};
        ev.gate.n1 = bed.imposed(s, v, 0) + off;
        ev.gate.n2 = bed.imposed(s, v, 1) + off;
        return ev;
    };
    Bed bed;
    bed.error[{0, 3}] = 2;   // the tree's link of G04, and no link of G04 is held yet
    const RingFixDecideReadings R = bed.epoch(3);
    std::map<RingFixLinkId, bool> r = ringFixTruthDecisions(bed.rf(), R, {hold(bed, 1, 3), hold(bed, 2, 3), hold(bed, 3, 3, 1)});
    ASSERT_EQ(r.size(), 3u);
    for (const auto& [id, ok] : r) EXPECT_EQ(ok, id.station != 3) << id.station;
    r = ringFixTruthDecisions(bed.rf(), R, {hold(bed, 1, 3)});   // one against one: the link that is new is named
    EXPECT_FALSE(r.at({1, "G04", "L1C", "L2W"}));
    std::vector<RingFixEvent> logged = {hold(bed, 1, 3), hold(bed, 2, 3)};
    for (RingFixEvent& ev : logged) ev.log_only = true;           // imposed on nothing: against the links held
    for (const auto& [id, ok] : ringFixTruthDecisions(bed.rf(), R, logged)) EXPECT_FALSE(ok) << id.station;
    bed.error.clear();
    const RingFixDecideReadings right = bed.epoch();
    r = ringFixTruthDecisions(bed.rf(), right, {hold(bed, 1, 3), hold(bed, 2, 3, -1)});
    EXPECT_TRUE(r.at({1, "G04", "L1C", "L2W"}));
    EXPECT_FALSE(r.at({2, "G04", "L1C", "L2W"}));
    RingFixEvent refused = hold(bed, 1, 3);
    refused.kind = RingFixEvent::Kind::Refuse;
    EXPECT_TRUE(ringFixTruthDecisions(bed.rf(), right, {refused}).empty());
}

TEST(RingFixTruthTree, NothingWithoutTheTruth) {
    Bed bed(false);
    bed.error[{0, 1}] = -1;
    bed.epoch();
    const RingFixCounters& C = bed.rf().counters;
    EXPECT_EQ(C.truth_right + C.truth_wrong + C.truth_tree_right + C.truth_tree_wrong + C.truth_tree_open, 0);
    EXPECT_TRUE(ringFixTruthTreeLine(bed.rf(), {}).empty());
}
