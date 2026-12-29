/**
 * @file test_ring_fix_truth_tree.cpp
 * @brief The truth audit names the links that are wrong by themselves, the tree's among them (network/ar/RingFixTruthTree.hpp).
 *
 * Cases:
 *  - links that differ from the truth by a shift of each station and satellite are all right, from no shifts and from those of an epoch before a
 *    move of the datum;
 *  - a wrong link of the tree is named, and two of them on one satellite, one of which carries a station;
 *  - where two answers are equally short, the link that changed since the last epoch is named;
 *  - what is named today where the fewest links are not the wrong ones: a satellite's only link is wrong and one right link joins it, the right link
 *    gives way to another right one, two of three links are wrong alike.  These say how the tie rule acts, not that it is right: a change of the rule
 *    is seen here;
 *  - no link is named exactly where shifts explain every link, on small random networks, from no shifts and from any;
 *  - the names on a tie: with every other link that could stand for the named one, none for a link that many contradict, all above 24 links off;
 *  - the stage: four held links that close through a wrong tree link are right, the tree link is counted and kept by name; a held link wrong by
 *    itself is wrong; a tree link that no held link closes is counted apart; the names on a tie are counted; nothing happens without the truth;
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
#include <random>
#include <set>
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
    std::set<std::pair<int, int>>            floats;  ///< (station, satellite) not held, beside the satellites from n_held_sats on.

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
                L.held = v < n_held_sats && floats.count({s, v}) == 0;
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

// G09 is seen by station 1 alone, at a wrong integer, before the others come: its shift takes the error, and the links that are right disagree with it.
TEST(RingFixTruthTree, WhereTheOnlyLinkIsWrongTheRightOneIsNamedUntilAThirdComes) {
    const auto with = [](const std::vector<int>& right) {
        std::vector<RingFixTruthLink> L = sky(8, {});
        L.push_back({1, "G09", L[1 * kSats.size()].off + 4 + 1});
        for (const int s : right) L.push_back({s, "G09", L[static_cast<std::size_t>(s) * kSats.size()].off + 4});
        return L;
    };
    using Named = std::map<std::pair<int, std::string>, long long>;
    RingFixTruthShifts shifts;
    std::vector<RingFixTruthLink> L = with({});
    EXPECT_TRUE(named(L, ringFixTruthSettle(L, shifts)).empty());         // nothing can tell
    L = with({3});
    EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)), (Named{{{3, "G09"}, -1}}));   // the right one, and on a tie
    EXPECT_TRUE(ringFixTruthTies(L, shifts).back());
    L = with({5});
    EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)), (Named{{{5, "G09"}, -1}}));   // another right one in its place: the mistake is kept
    EXPECT_TRUE(ringFixTruthTies(L, shifts).back());
    L = with({5, 6});
    EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)), (Named{{{1, "G09"}, 1}}));    // the third link corrects it
    const std::vector<bool> tied = ringFixTruthTies(L, shifts);
    EXPECT_EQ(std::count(tied.begin(), tied.end(), true), 0);
}

TEST(RingFixTruthTree, TwoOfThreeLinksWrongAlikeNameTheRightOne) {
    for (const bool warm : {false, true}) {
        RingFixTruthShifts shifts;
        std::vector<RingFixTruthLink> L = sky(8, {});
        const auto add = [&](int s, long long e) { L.push_back({s, "G09", L[static_cast<std::size_t>(s) * kSats.size()].off + 4 + e}); };
        add(5, 0);
        if (warm) ringFixTruthSettle(L, shifts);   // the right one was there first
        add(1, 1);
        add(3, 1);
        const std::map<std::pair<int, std::string>, long long> right_one = {{{5, "G09"}, -1}};
        EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)), right_one) << warm;
        const std::vector<bool> tied = ringFixTruthTies(L, shifts);
        EXPECT_EQ(std::count(tied.begin(), tied.end(), true), 0) << warm;   // one shortest answer: no tie says that it is not the true one
    }
}

// The zero of the audit: none is named exactly where a shift of each station and satellite explains every link, whatever shifts the last epoch left.
TEST(RingFixTruthTree, NoneIsNamedExactlyWhereShiftsExplainEveryLink) {
    std::mt19937 rng(59);
    const auto draw = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    int explained = 0, not_explained = 0;
    RingFixTruthShifts shifts;
    for (int net = 0; net < 400; ++net) {
        std::vector<RingFixTruthLink> L;
        for (int s = 0; s < 5; ++s)
            for (int v = 0; v < 5; ++v)
                if (draw(2) == 0) L.push_back({s, kSats[static_cast<std::size_t>(v)], (net * s) % 7 - (net * v) % 5});
        for (int e = draw(3); e > 0 && !L.empty(); --e) L[static_cast<std::size_t>(draw(static_cast<int>(L.size())))].off += 1 + draw(2);
        // Shifts by walking the links until nothing new is reached, one part of the network after another.
        std::map<int, long long>         a;
        std::map<std::string, long long> b;
        bool all = true;
        for (const RingFixTruthLink& first : L) {
            if (a.count(first.station) != 0) continue;
            a[first.station] = 0;
            for (bool more = true; more;) {
                more = false;
                for (const RingFixTruthLink& l : L) {
                    const bool s = a.count(l.station) != 0, v = b.count(l.sat) != 0;
                    if (s && !v) { b[l.sat] = l.off - a[l.station]; more = true; }
                    if (v && !s) { a[l.station] = l.off - b[l.sat]; more = true; }
                }
            }
        }
        for (const RingFixTruthLink& l : L) all = all && l.off == a[l.station] + b[l.sat];
        EXPECT_EQ(named(L, ringFixTruthSettle(L, shifts)).empty(), all) << net;   // the shifts of the network before, of another one
        ++(all ? explained : not_explained);
    }
    EXPECT_GT(explained, 100);
    EXPECT_GT(not_explained, 100);
}

TEST(RingFixTruthTree, TheNamesOnATieAreThoseThatAnotherShortestAnswerSpares) {
    const auto ties = [](const std::vector<RingFixTruthLink>& L, std::size_t n_named) {
        RingFixTruthShifts shifts;
        const std::vector<long long> err = ringFixTruthSettle(L, shifts);
        const std::vector<bool> tied = ringFixTruthTies(L, shifts);
        EXPECT_EQ(named(L, err).size(), n_named);
        for (std::size_t i = 0; i < L.size(); ++i) EXPECT_TRUE(err[i] != 0 || !tied[i]);
        return std::count(tied.begin(), tied.end(), true);
    };
    EXPECT_EQ(ties(sky(8, {}), 0), 0);
    EXPECT_EQ(ties(sky(8, {{{2, "G02"}, -1}, {{7, "G02"}, -1}, {{4, "G05"}, 2}}), 3), 0);
    // Station 20: two links ask for one shift and two for another.  G08 hangs on it with a station of its own, so that the other answer moves three
    // ends at once: no move of one end finds it, the shifts grown anew do.
    std::vector<RingFixTruthLink> L = sky(8, {{{4, "G05"}, 2}});
    for (const int v : {0, 1, 2, 3}) L.push_back({20, kSats[static_cast<std::size_t>(v)], L[static_cast<std::size_t>(v)].off + (v < 2 ? 0 : 1)});
    L.push_back({20, "G08", 3});
    L.push_back({21, "G08", 9});
    EXPECT_EQ(ties(L, 3), 2);   // station 4's link is wrong in every answer
    // Every station with one wrong link of its own: up to 24 the question is asked, above it is not.
    for (const int n : {24, 25}) {
        std::map<std::pair<int, std::string>, long long> e;
        for (int s = 0; s < n; ++s) e[{s, kSats[static_cast<std::size_t>(s) % kSats.size()]}] = 1 + s % 3;
        EXPECT_EQ(ties(sky(32, e), static_cast<std::size_t>(n)), n == 24 ? 0 : 25) << n;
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
              "Network (ring fix truth audit, the tree's links): link-epochs right 15, WRONG 1, closed by no held link 0; 0 of the WRONG named on a tie; "
              "wrong: STA0 G02 at 1 epoch(s).");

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

// The tree's link of G04 is wrong.  One held link against it is one against one; a second one settles it.
TEST(RingFixTruthTree, TheNamesOnATieAreCounted) {
    Bed bed;
    const RingFixCounters& C = bed.rf().counters;
    bed.error[{0, 3}] = 2;
    bed.floats = {{1, 3}, {2, 3}, {3, 3}, {4, 3}};
    bed.epoch();
    EXPECT_EQ(C.truth_wrong + C.truth_tree_wrong, 0);
    bed.floats.erase({1, 3});
    bed.epoch();
    EXPECT_EQ(C.truth_wrong, 1);   // the right one is named: it is the new one
    EXPECT_EQ(C.truth_tied, 1);
    EXPECT_EQ(C.truth_tree_wrong, 0);
    bed.floats.erase({2, 3});
    bed.epoch();
    EXPECT_EQ(C.truth_wrong, 1);
    EXPECT_EQ(C.truth_tied, 1);
    EXPECT_EQ(C.truth_tree_wrong, 1);
    EXPECT_EQ(C.truth_tree_tied, 0);
    bed.floats.insert({1, 3});     // one against one again, and the last epoch's shifts keep the tree's link named
    bed.epoch();
    EXPECT_EQ(C.truth_wrong, 1);
    EXPECT_EQ(C.truth_tree_wrong, 2);
    EXPECT_EQ(C.truth_tree_tied, 1);
    EXPECT_NE(ringFixTruthTreeLine(bed.rf(), {"STA0"}).find("WRONG 2, closed by no held link 1; 1 of the WRONG named on a tie; wrong: STA0 G04 at 2 epoch(s)."),
              std::string::npos) << ringFixTruthTreeLine(bed.rf(), {"STA0"});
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
