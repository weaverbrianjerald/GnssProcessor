/**
 * @file test_virtual_station_rules.cpp
 * @brief The publication rule of a virtual station (realtime/VirtualStationRules.hpp).
 *
 * Suite names @c VirtualStationRules, @c VirtualStationConfig and @c VirtualStationFile are owned solely by this file.
 */
#include <gtest/gtest.h>

#include "app/ClosedLoopUser.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include "realtime/VirtualStationRules.hpp"
#include "sim/RinexObsWriter.hpp"
#include "support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <array>
#include <map>
#include <optional>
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

TEST(VirtualStationRules, TimeWithoutAnIonosphereDoesNotStartTheWaitAgain) {
    Settled s;
    for (int k = 0; k < 10; ++k) {   // five minutes without a value at the place, the integer marks stand
        auto sats = sky(s.next);
        sats[1].has_ionosphere = false;
        EXPECT_EQ(s.give(sats).count("G02"), 0u);
    }
    EXPECT_EQ(s.p.counters().refused.at(VirtualSatRefusal::NoIonosphere), 10);
    EXPECT_EQ(s.give(sky(s.next)).count("G02"), 0u) << "its drift is not known yet";
    const auto back = s.give(sky(s.next));
    ASSERT_EQ(back.count("G02"), 1u) << "the integers are old enough";
    EXPECT_TRUE(back.at("G02").lost_lock) << "but the rover has not seen the satellite for five minutes";
    // A satellite that leaves the stream for as long waits again.
    for (int k = 0; k < 10; ++k) {
        auto sats = sky(s.next);
        sats.erase(sats.begin() + 1);
        s.give(sats);
    }
    EXPECT_EQ(s.give(sky(s.next)).count("G02"), 0u);
}

TEST(VirtualStationRules, ASatellitesOwnDriftIsNoStep) {
    // A low satellite in a disturbed hour: its correction moves by 0.3 cycle an epoch and faster from epoch to epoch.
    VirtualStationPublisher p{ VirtualStationRule{} };
    double moved = 0.0, rate = 0.3;
    const auto at = [&](int k, double extra = 0.0) {
        auto sats = sky(k);
        moved += rate;
        rate += 0.002;
        sats[3].correction_cyc[0] += moved + extra;
        return sats;
    };
    int k = 0;
    for (; k <= 40; ++k) {
        const auto out = p.step(kStart + kStep * k, 1, at(k));
        if (k > 26) EXPECT_FALSE(out.at("G04").lost_lock) << k;
    }
    EXPECT_EQ(p.counters().marked_steps, 0);
    // A step on top of the drift is still seen, once; whole cycles on top of it are kept.
    EXPECT_TRUE(p.step(kStart + kStep * k, 1, at(k, 0.4)).at("G04").lost_lock);
    ++k;
    EXPECT_FALSE(p.step(kStart + kStep * k, 1, at(k, 0.4)).at("G04").lost_lock);
    ++k;
    const auto out = p.step(kStart + kStep * k, 1, at(k, 5.4));
    EXPECT_FALSE(out.at("G04").lost_lock);
    EXPECT_EQ(out.at("G04").whole, (std::array<long long, 2>{ 5, 0 }));
    // The drift itself changes at once: one mark, then the new drift stands.
    ++k;
    rate -= 0.25;
    EXPECT_TRUE(p.step(kStart + kStep * k, 1, at(k, 5.4)).at("G04").lost_lock);
    for (int j = 1; j <= 3; ++j) EXPECT_FALSE(p.step(kStart + kStep * (k + j), 1, at(k + j, 5.4)).at("G04").lost_lock);
    EXPECT_EQ(p.counters().marked_steps, 2);
}

TEST(VirtualStationRules, AnUnsettledSatelliteTeachesNoDrift) {
    // Before its integers settle, the stream moves a satellite's phases by 0.9 cycle an epoch.  Then it stands.
    VirtualStationPublisher p{ VirtualStationRule{} };
    int seen = 0;
    for (int k = 0; k <= 80; ++k) {
        auto sats = sky(k);
        const int moving = std::min(k, 30);
        sats[2].integer = k > 30;
        for (double& c : sats[2].correction_cyc) c -= 0.45 * std::min(moving, 2) + 0.9 * std::max(moving - 2, 0);
        const auto out = p.step(kStart + kStep * k, 1, sats);
        const auto it = out.find("G03");
        if (it == out.end()) continue;
        EXPECT_EQ(it->second.whole, (std::array<long long, 2>{ 0, 0 })) << k;
        EXPECT_EQ(it->second.lost_lock, seen++ == 0) << k;
    }
    EXPECT_GT(seen, 20);
    EXPECT_EQ(p.counters().whole_steps, 0);
    EXPECT_EQ(p.counters().marked_steps, 0);
}

TEST(VirtualStationRules, WhatAllDriftsShareDoesNotGrowOverADay) {
    // Satellites rise one after another.  The drift of each falls from +0.25 to -0.25 cycle an epoch on its way across
    // the sky, so at every epoch all of them change the same way.
    VirtualStationPublisher p{ VirtualStationRule{} };
    constexpr int kArc = 100, kEvery = 12;
    std::map<std::string, double> correction;
    std::map<std::string, int> written;
    for (int k = 0; k < 1200; ++k) {
        std::vector<VirtualSatInput> sats;
        for (int s = 0; s * kEvery <= k; ++s) {
            const int age = k - s * kEvery;
            if (age >= kArc) continue;
            VirtualSatInput in;
            in.sat = "G" + std::to_string(100 + s);
            in.integer = in.has_ionosphere = true;
            double& c = correction[in.sat];
            c += 0.25 - 0.5 * age / kArc;
            in.correction_cyc = { c, 1.28 * c };
            sats.push_back(in);
        }
        for (const auto& [sat, o] : p.step(kStart + kStep * k, 1, sats)) {
            EXPECT_EQ(o.whole, (std::array<long long, 2>{ 0, 0 })) << sat << " at " << k;
            EXPECT_EQ(o.lost_lock, written[sat]++ == 0) << sat << " at " << k;
        }
    }
    EXPECT_GT(written.size(), 90u);
    EXPECT_EQ(p.counters().whole_steps, 0);
    EXPECT_EQ(p.counters().marked_steps, 0);
}

TEST(VirtualStationRules, AWrongWholeNumberDoesNotFeedItself) {
    // One satellite's correction truly moves by 0.6 cycle an epoch, more than a whole number could be told from at once.
    VirtualStationPublisher p{ VirtualStationRule{} };
    int written = 0;
    for (int k = 0; k <= 60; ++k) {
        auto sats = sky(k);
        sats[1].correction_cyc[0] += 0.6 * k;
        const auto out = p.step(kStart + kStep * k, 1, sats);
        const auto it = out.find("G02");
        if (it == out.end()) continue;
        EXPECT_EQ(it->second.whole, (std::array<long long, 2>{ 0, 0 })) << k;
        EXPECT_EQ(it->second.lost_lock, written++ == 0) << k;
    }
    EXPECT_GT(written, 20);
    EXPECT_EQ(p.counters().whole_steps, 0);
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

// ---------------------------------------------------------------------------------------------------------------------
// The configuration: a virtual station is a place, without an observation file and without an antenna
// ---------------------------------------------------------------------------------------------------------------------

namespace GnssProcessor {
namespace {

/// A network-mode file whose closed loop is a virtual station at one place; @p keys are added to the section.
ClosedLoopConfig loadPlace(const std::string& tag, const nlohmann::json& keys) {
    nlohmann::json loop = { { "enable", true },
                            { "station", { { "name", "PLACE00XXX" }, { "position_ecef", { -2310667.9, -3825981.3, 4534870.8 } } } },
                            { "replay_products_path", "products.txt" } };
    loop.update(keys);
    nlohmann::json file = nlohmann::json::parse(R"({
      "processing": { "mode": "ppp-rtk-network", "active_systems": ["GPS"], "signal_priorities": { "GPS": "WC" } },
      "network": { "clock_datum_station": "AAAA",
                   "stations": [ { "name": "AAAA", "position_ecef": [ -2493304.99, -4655214.79, 3565497.67 ] },
                                 { "name": "BBBB", "position_ecef": [ -2281621.75, -1453585.08, 5756964.89 ] } ] }
    })");
    file["network"]["closed_loop"] = loop;
    const std::filesystem::path path = gnss_test::tempDir() / ("virtual_station_" + tag + ".json");
    { std::ofstream out(path); out << file.dump(2); }
    LogManager log;
    GnssConfig config;
    EXPECT_TRUE(config.loadFromJson(path, log));
    return config.getNetworkConfig().closed_loop;
}

}  // namespace

TEST(VirtualStationFile, TheNetworksLogSaysWhetherItLookedForWrongIonospheres) {
    const std::filesystem::path dir = gnss_test::tempDir();
    EXPECT_FALSE(networkRanLinkIonoScreen(dir.string()).has_value());   // no log: not known
    const auto say = [&dir](const std::string& line) {
        std::ofstream(dir / "main_log.log") << "[main_log] [info] Network: a first line\n" << line << "\n";
        return networkRanLinkIonoScreen(dir.string());
    };
    EXPECT_EQ(say("[main_log] [info] Network (ring fix): armed"), std::optional<bool>(false));
    EXPECT_EQ(say("[main_log] [warning] Network (ring fix): LINK IONOSPHERE SCREEN: every epoch, the slant ionosphere"),
              std::optional<bool>(true));
}

TEST(VirtualStationFile, ALogThatWasRotatedIsReadToItsStart) {
    const std::filesystem::path dir = gnss_test::tempDir();
    const auto write = [&dir](const std::string& file, const std::string& line) { std::ofstream(dir / file) << line << "\n"; };
    write("main_log.log", "[main_log] [info] the end of the day");
    write("main_log.1.log", "[main_log] [info] the morning");
    EXPECT_EQ(networkRanLinkIonoScreen(dir.string()), std::optional<bool>(false));   // the start is there, without the line
    write("main_log.2.log", "[main_log] [warning] Network (ring fix): LINK IONOSPHERE SCREEN: every epoch, the slant");
    EXPECT_EQ(networkRanLinkIonoScreen(dir.string()), std::optional<bool>(true));
    write("main_log.2.log", "[main_log] [info] the night");
    write("main_log.3.log", "[main_log] [info] an epoch");
    EXPECT_FALSE(networkRanLinkIonoScreen(dir.string()).has_value());   // the oldest file kept: the start can be gone
}

TEST(VirtualStationFile, RemarksStandInTheHeaderAndNoneIsWrittenWithoutThem) {
    const std::filesystem::path file = gnss_test::tempPath("station.26o");
    const auto header = [&file](const std::vector<std::string>& remarks) {
        sim::ObsHeaderSpec spec;
        spec.comments = remarks;
        spec.obs_types = { { 'G', { "C1C", "L1C" } } };
        sim::RinexObsWriter writer;
        EXPECT_TRUE(writer.open(file, spec));
        writer.close();
        std::vector<std::string> out;
        std::ifstream in(file);
        for (std::string line; std::getline(in, line);)
            if (line.size() > 60 && line.substr(60) == "COMMENT") out.push_back(line.substr(0, 60));
        return out;
    };
    EXPECT_TRUE(header({}).empty());
    const std::vector<std::string> two = header({ "ONE", std::string(80, 'X') });
    ASSERT_EQ(two.size(), 2u);
    EXPECT_EQ(two[0], "ONE" + std::string(57, ' '));
    EXPECT_EQ(two[1], std::string(60, 'X'));   // cut at the column where the label stands
}

TEST(VirtualStationConfig, APlaceNeedsNoObservationFileAndNoAntenna) {
    const ClosedLoopConfig place = loadPlace("place", { { "virtual_station", { { "output", "virtual.26o" } } } });
    ASSERT_TRUE(place.virtual_station.has_value());
    EXPECT_TRUE(place.enable);
    EXPECT_EQ(closedLoopUserStationProblem(place), "");
    EXPECT_EQ(place.station.antenna, "ADVNULLANTENNA");
    EXPECT_EQ(place.station.approx_position_ecef, place.station.position_ecef);
}

TEST(VirtualStationConfig, WithoutTheSectionAStationWithoutAFileIsRefusedAsBefore) {
    const ClosedLoopConfig receiver = loadPlace("receiver", nlohmann::json::object());
    EXPECT_FALSE(receiver.virtual_station.has_value());
    EXPECT_FALSE(receiver.enable);
    EXPECT_TRUE(receiver.station.antenna.empty());
    EXPECT_NE(closedLoopUserStationProblem(receiver), "");
}

}  // namespace GnssProcessor
