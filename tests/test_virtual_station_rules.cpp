/**
 * @file test_virtual_station_rules.cpp
 * @brief The publication rule of a virtual station (realtime/VirtualStationRules.hpp, card VRS).
 *
 * Suite name @c VirtualStationRules is owned solely by this file.
 */
#include <gtest/gtest.h>

#include "realtime/VirtualStationRules.hpp"

#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kStart = 1.0e9;
constexpr double kStep = 30.0;

/// Six satellites of one constellation whose corrections drift slowly, each at its own rate.
std::vector<VirtualSatInput> sky(int epoch) {
    std::vector<VirtualSatInput> out;
    for (int s = 0; s < 6; ++s) {
        VirtualSatInput in;
        in.sat = "G0" + std::to_string(s + 1);
        in.integer = true;
        in.has_ionosphere = true;
        in.leverage = 0.05;
        in.correction_cyc = { 100.0 * s + 0.004 * s * epoch, -50.0 * s - 0.003 * s * epoch };
        out.push_back(in);
    }
    return out;
}

/// A publisher past the wait, with the epoch number that comes next.
struct Settled {
    VirtualStationPublisher p{ VirtualStationRule{} };
    int next{ 0 };
    Settled() {
        for (; next <= 30; ++next) p.step(kStart + kStep * next, 1, sky(next));
    }
    std::map<std::string, VirtualSatOutput> give(const std::vector<VirtualSatInput>& sats, long long generation = 1) {
        const double t = kStart + kStep * next++;
        return p.step(t, generation, sats);
    }
};

}  // namespace

TEST(VirtualStationRules, ASatelliteIsWrittenAfterTheWaitAndMarkedOnce) {
    VirtualStationPublisher p{ VirtualStationRule{} };
    int first = -1;
    for (int k = 0; k <= 40; ++k) {
        const auto out = p.step(kStart + kStep * k, 1, sky(k));
        if (out.empty()) continue;
        if (first < 0) {
            first = k;
            EXPECT_TRUE(out.at("G01").lost_lock) << "the rover meets the satellite for the first time";
        } else {
            EXPECT_FALSE(out.at("G01").lost_lock) << k;
        }
        EXPECT_EQ(out.size(), 6u);
    }
    EXPECT_EQ(first, 26) << "780 s at 30 s";
    EXPECT_EQ(p.counters().refused.at(VirtualSatRefusal::Waiting), 26 * 6);
}

TEST(VirtualStationRules, AWholeStepIsKeptAndTheSatelliteIsNotMarked) {
    Settled s;
    auto sats = sky(s.next);
    sats[2].correction_cyc[0] += 3.0;   // the network relabels one satellite: 3 and 4 cycles
    sats[2].correction_cyc[1] += 4.0;
    const auto out = s.give(sats);
    EXPECT_FALSE(out.at("G03").lost_lock);
    EXPECT_EQ(out.at("G03").whole, (std::array<long long, 2>{ 3, 4 }));
    EXPECT_EQ(out.at("G01").whole, (std::array<long long, 2>{ 0, 0 }));
    EXPECT_EQ(s.p.counters().whole_steps, 2);
    EXPECT_EQ(s.p.counters().marked_steps, 0);
}

TEST(VirtualStationRules, AnyOtherStepMarksThatSatelliteAlone) {
    Settled s;
    auto sats = sky(s.next);
    sats[4].correction_cyc[1] += 0.4;
    const auto out = s.give(sats);
    EXPECT_TRUE(out.at("G05").lost_lock);
    for (const char* other : { "G01", "G02", "G03", "G04", "G06" }) EXPECT_FALSE(out.at(other).lost_lock) << other;
    EXPECT_EQ(s.p.counters().marked_steps, 1);
    // The new level stands: the next epoch is quiet.
    auto after = sky(s.next);
    after[4].correction_cyc[1] += 0.4;
    EXPECT_FALSE(s.give(after).at("G05").lost_lock);
}

TEST(VirtualStationRules, WhatAllSatellitesShareIsNoStep) {
    // The clock datum of the constellation moves, by no whole number of cycles.
    Settled s;
    auto sats = sky(s.next);
    for (VirtualSatInput& in : sats) {
        in.correction_cyc[0] += 7.37;
        in.correction_cyc[1] += 5.74;
    }
    for (const auto& [sat, o] : s.give(sats)) {
        EXPECT_FALSE(o.lost_lock) << sat;
        EXPECT_EQ(o.whole, (std::array<long long, 2>{ 0, 0 })) << sat;
    }
}

TEST(VirtualStationRules, ANewSolutionOrAPauseMarksEverySatelliteOnceAndStartsTheWaitAgain) {
    Settled s;
    EXPECT_TRUE(s.give(sky(s.next), 2).empty()) << "a new solution: the integers are young again";
    EXPECT_EQ(s.p.counters().restarts, 1);
    std::map<std::string, VirtualSatOutput> out;
    while (out.empty()) out = s.give(sky(s.next), 2);
    for (const auto& [sat, o] : out) EXPECT_TRUE(o.lost_lock) << sat;
    for (const auto& [sat, o] : s.give(sky(s.next), 2)) EXPECT_FALSE(o.lost_lock) << sat;

    s.next += 3;   // three epochs the network did not give
    EXPECT_TRUE(s.give(sky(s.next), 2).empty());
    EXPECT_EQ(s.p.counters().restarts, 2);
}

TEST(VirtualStationRules, ASatelliteIsLeftOutForTheReasonThatHolds) {
    Settled s;
    auto sats = sky(s.next);
    sats[0].integer = false;
    sats[1].has_ionosphere = false;
    sats[2].leverage = 0.21;
    const auto out = s.give(sats);
    EXPECT_EQ(out.size(), 3u);
    const auto& refused = s.p.counters().refused;
    EXPECT_EQ(refused.at(VirtualSatRefusal::NotInteger), 1);
    EXPECT_EQ(refused.at(VirtualSatRefusal::NoIonosphere), 1);
    EXPECT_EQ(refused.at(VirtualSatRefusal::Outside), 1);
    // Back at the next epoch: the one whose integer was lost waits again, the other two return with a mark.
    const auto back = s.give(sky(s.next));
    EXPECT_EQ(back.count("G01"), 0u);
    ASSERT_EQ(back.count("G02"), 1u);
    EXPECT_TRUE(back.at("G02").lost_lock);
    EXPECT_TRUE(back.at("G03").lost_lock);
}

TEST(VirtualStationRules, TheIonospheresLevelIsHeldStill) {
    VirtualIonosphereLevel level;
    EXPECT_EQ(level.shift('G', { { "G01", 3.0 }, { "G02", 4.0 }, { "G03", 5.0 } }), 0.0);
    // The network gives its values against another satellite: all 2.5 m lower, one of them moves by itself as well.
    EXPECT_DOUBLE_EQ(level.shift('G', { { "G01", 0.5 }, { "G02", 1.5 }, { "G03", 2.6 } }), 2.5);
    EXPECT_DOUBLE_EQ(level.shift('G', { { "G01", 0.5 }, { "G02", 1.5 }, { "G03", 2.6 }, { "G04", 9.0 } }), 2.5);
    EXPECT_EQ(level.shift('E', { { "E01", 7.0 } }), 0.0) << "each constellation has its own";
}

TEST(VirtualStationRules, TwoSatellitesShareNothing) {
    EXPECT_EQ(virtualStationSharedStep({ 1.0, 1.0 }), 0.0);
    EXPECT_EQ(virtualStationSharedStep({ 0.1, 5.0, 0.3 }), 0.3);
    EXPECT_DOUBLE_EQ(virtualStationSharedStep({ 0.1, 5.0, 0.3, 0.2 }), 0.25);
}

}  // namespace GnssProcessor
