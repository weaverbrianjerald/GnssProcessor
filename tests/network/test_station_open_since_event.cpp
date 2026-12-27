/**
 * @file test_station_open_since_event.cpp
 * @brief The earthquake response's rule for arcs born since the event (network/qc/StationOpen.hpp): the event's epoch
 *        of each route, the arcs a station's opening bears again, the latch limited to them, and the ring fix's
 *        release of the holds decided since the event.
 *
 * The pure pieces only.  The seam's wiring (route B's and route C's openings, the shield, the close by the verdict)
 * is in test_station_open_response.cpp, on its bench.
 */
#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
#include "common/ParamRef.hpp"
#include "filter/StateKeySchema.hpp"
#include "network/ar/RingFix.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/state/Entities.hpp"
#include "network/state/StationParams.hpp"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kEvent = 1'477'000'000.0;   // an event's epoch (continuous GPS seconds)

/// A station's parameter set with the phase arcs @p arcs ("G05", "L1C").
StationParams arcSet(const std::vector<std::pair<std::string, std::string>>& arcs) {
    StationParams set;
    for (const auto& [sat, obs] : arcs) {
        LocalSlot p;
        p.ref = ambiguityRef(*SatId::parse(sat), *SignalId::fromObsCode(System::GPS, obs));
        EXPECT_TRUE(addParam(set, p));
    }
    return set;
}

/// An arc's carried entry born at @p birth_s and last re-levelled at @p relevel_s.
LocalCarry entry(double birth_s, double relevel_s) {
    LocalCarry lc{};
    lc.value_abs = 1.0;
    lc.var = 1e-6;
    lc.last_seen_s = kEvent + 30.0;
    lc.birth_s = birth_s;
    lc.relevel_s = relevel_s;
    return lc;
}

}  // namespace

// ===========================================================================================
// The event's epoch
// ===========================================================================================

TEST(StationOpenEvent, RouteBReadsRouteAsEpochRouteCTheLastSweepUnderTheBar) {
    const double now = kEvent + 300.0;
    // Route B: route A's epoch, however far back.
    EXPECT_EQ(stationOpenEventS('B', now, kEvent - 60.0, -1.0), kEvent - 60.0);
    EXPECT_EQ(stationOpenEventS('B', now, kEvent - 900.0, now - 30.0), kEvent - 900.0);
    // Route C: just after the last sweep under the bar (the regular sweep is 300 s apart).
    EXPECT_DOUBLE_EQ(stationOpenEventS('C', now, -1.0, now - 300.0), now - 300.0 + 1e-3);
    EXPECT_DOUBLE_EQ(stationOpenEventS('C', now, -1.0, now - 60.0), now - 60.0 + 1e-3);
    // At most 300 s back: an older sweep, or none, dates the event 300 s before the decision.
    EXPECT_EQ(stationOpenEventS('C', now, -1.0, now - 600.0), now - kStationOpenEventBackS);
    EXPECT_EQ(stationOpenEventS('C', now, -1.0, -1.0), now - kStationOpenEventBackS);
    EXPECT_EQ(kStationOpenEventBackS, 300.0);
    // Route A: nothing to do.
    EXPECT_EQ(stationOpenEventS('A', now, kEvent, now - 60.0), -1.0);
}

// ===========================================================================================
// The arcs born since the event
// ===========================================================================================

TEST(StationOpenSince, AnArcBornOrRelevelledSinceTheEventIsListed) {
    EXPECT_TRUE(passAArcBornSince(entry(kEvent, 0.0), kEvent));              // born at the event's epoch
    EXPECT_TRUE(passAArcBornSince(entry(kEvent + 30.0, 0.0), kEvent));       // born after it
    EXPECT_TRUE(passAArcBornSince(entry(kEvent - 600.0, kEvent), kEvent));   // re-levelled at it (the slip test)
    EXPECT_FALSE(passAArcBornSince(entry(kEvent - 600.0, kEvent - 30.0), kEvent));   // older than the event
    EXPECT_FALSE(passAArcBornSince(entry(LocalCarry::kBirthSRestored, 0.0), kEvent));   // restored: never
    const StationParams set = arcSet({{"G05", "L1C"}, {"G05", "L2W"}, {"G12", "L1C"}, {"G20", "L1C"}, {"G25", "L1C"}});
    net::ArcTable arcs;
    net::putArcIn(arcs, net::ArcTuple{2, "G05", "L1C"}, &net::ArcState::amb) = entry(kEvent - 600.0, kEvent);
    net::putArcIn(arcs, net::ArcTuple{2, "G05", "L2W"}, &net::ArcState::amb) = entry(kEvent - 600.0, 0.0);
    net::putArcIn(arcs, net::ArcTuple{2, "G12", "L1C"}, &net::ArcState::amb) = entry(kEvent + 30.0, kEvent + 30.0);
    net::putArcIn(arcs, net::ArcTuple{2, "G25", "L1C"}, &net::ArcState::amb) = entry(LocalCarry::kBirthSRestored, 0.0);
    // Another station's young arc of the same satellite and signal is not this station's.
    net::putArcIn(arcs, net::ArcTuple{3, "G05", "L2W"}, &net::ArcState::amb) = entry(kEvent + 60.0, 0.0);
    // G20 L1C has no carried entry: born at the opening anyway, not listed.
    EXPECT_EQ(passAStationOpenArcsSince(2, set, arcs, kEvent), (std::vector<std::string>{"G05_L1C", "G12_L1C"}));
    EXPECT_TRUE(passAStationOpenArcsSince(2, set, arcs, kEvent + 60.0).empty());
}

TEST(StationOpenSince, OnlyTheListedArcsEnterTheLatchTheirSatellitesPendsVoided) {
    StationParams set = arcSet({{"G05", "L1C"}, {"G05", "L2W"}, {"G12", "L1C"}});
    std::set<std::pair<int, std::string>> funnel;
    RelevelEpochState relevel;
    std::map<net::ArcTuple, RelevelPend> pend;
    pend[net::ArcTuple{2, "G05", "L1C|L2W"}] = RelevelPend{};
    pend[net::ArcTuple{2, "G12", "L1C|L2W"}] = RelevelPend{};
    pend[net::ArcTuple{1, "G05", "L1C|L2W"}] = RelevelPend{};
    const std::vector<std::string> only{"G05_L1C"};
    const int n = passAStationOpenLatch(2, set, /*carry_invariant=*/true, /*carry_warm=*/true, funnel, &relevel,
                                        &pend, &only);
    EXPECT_EQ(n, 1);
    EXPECT_EQ(relevel.free_ambs, (std::set<std::pair<int, std::string>>{{2, "G05_L1C"}}));
    EXPECT_EQ(relevel.free_cause.at({2, "G05_L1C"}), RelevelEpochState::kCauseStationOpen);
    EXPECT_EQ(funnel, (std::set<std::pair<int, std::string>>{{2, "G05_L1C"}}));
    EXPECT_TRUE(pendingReseed(set, std::string("G05_L1C")));
    EXPECT_FALSE(pendingReseed(set, std::string("G05_L2W")));
    EXPECT_FALSE(pendingReseed(set, std::string("G12_L1C")));
    // The station's G05 pend voided; its G12 pend and the other station's G05 pend kept.
    EXPECT_EQ(pend.size(), 2u);
    EXPECT_TRUE(pend.count(net::ArcTuple{2, "G12", "L1C|L2W"}));
    EXPECT_TRUE(pend.count(net::ArcTuple{1, "G05", "L1C|L2W"}));
    // An empty list latches nothing and voids nothing.
    const std::vector<std::string> none;
    EXPECT_EQ(passAStationOpenLatch(2, set, true, true, funnel, &relevel, &pend, &none), 0);
    EXPECT_EQ(pend.size(), 2u);
}

// ===========================================================================================
// The holds decided since the event
// ===========================================================================================

TEST(StationOpenHolds, TheStationsHoldsDecidedSinceTheEventAreReleased) {
    NetworkRingFix rf;
    const RingFixLinkId before{3, "G05", "L1C", "L2W"};
    const RingFixLinkId at{3, "G12", "L1C", "L2W"};
    const RingFixLinkId after{3, "E07", "L1C", "L5Q"};
    const RingFixLinkId other{4, "G12", "L1C", "L2W"};
    const RingFixLinkId unheld{3, "G20", "L1C", "L2W"};
    for (const auto& [id, decided] : std::vector<std::pair<RingFixLinkId, double>>{
             {before, kEvent - 30.0}, {at, kEvent}, {after, kEvent + 60.0}, {other, kEvent + 60.0}}) {
        RingFixLink& L = rf.links[id];
        L.held = true;
        L.n1 = 10;
        L.n2 = 7;
        L.decided_s = decided;
    }
    rf.links[unheld].decided_s = kEvent + 60.0;   // decided once, released since: not held
    const std::vector<RingFixLinkId> out = ringFixReleaseStationSince(rf, 3, kEvent, kEvent + 90.0);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].sat, "E07");   // the table's order
    EXPECT_EQ(out[1].sat, "G12");
    EXPECT_TRUE(rf.links.at(before).held);    // older than the event: kept
    EXPECT_FALSE(rf.links.at(at).held);
    EXPECT_FALSE(rf.links.at(after).held);
    EXPECT_EQ(rf.links.at(after).released_s, kEvent + 90.0);
    EXPECT_EQ(rf.links.at(at).n1, 10);         // the integers kept for the record
    EXPECT_TRUE(rf.links.at(other).held);     // another station's
    EXPECT_EQ(rf.counters.released[static_cast<std::size_t>(RingFixRelease::Opening)], 2);
    long long total = 0;
    for (std::size_t k = 0; k < kRingFixReleaseCount; ++k) total += rf.counters.released[k];
    EXPECT_EQ(total, 2);   // under the one cause, inside the closure's sum
    EXPECT_STREQ(ringFixReleaseName(RingFixRelease::Opening), "opening");
    EXPECT_EQ(kRingFixReleaseCount, 7u);
    // Again: nothing left to release.
    EXPECT_TRUE(ringFixReleaseStationSince(rf, 3, kEvent, kEvent + 120.0).empty());
}
