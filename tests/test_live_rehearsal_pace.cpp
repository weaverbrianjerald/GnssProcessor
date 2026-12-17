/**
 * @file test_live_rehearsal_pace.cpp
 * @brief The shared clock of a live rehearsal (network.pace.*): the clock, the producer's pace and stall, the paced
 *        SBF blocks, the age of the user's output rows and the loader's refusals.  On a fake clock: no case sleeps.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/PaceConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "network/driver/Pace.hpp"
#include "realtime/OutputAge.hpp"
#include "realtime/PaceClock.hpp"
#include "realtime/PacedFrames.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

fs::path freshDir(const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("live_rehearsal_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

constexpr double kWall0 = 1.8e9;                           // a wall time (seconds since 1970)
constexpr double kData0 = 2444 * 604800.0 + 345600.0 + 3 * 3600.0;   // 2026 day 316, 03:00 GPS time

PaceClock clockAt(double speed) {
    PaceClock c;
    c.speed = speed;
    c.anchor_wall_s = kWall0;
    c.anchor_data_s = kData0;
    return c;
}

/// A fake wall clock: sleeping moves it.
struct FakeWall {
    double t{ kWall0 };
    int sleeps{ 0 };
    std::function<double()> now() { return [this] { return t; }; }
    std::function<void(double)> sleep() { return [this](double s) { t += s; ++sleeps; }; }
};

/// An SBF block of 20 bytes with its time stamp (the rest is not read here).
std::vector<uint8_t> sbfBlock(uint32_t tow_ms, uint16_t wnc, uint8_t tag) {
    std::vector<uint8_t> b(20, 0);
    b[0] = '$';
    b[1] = '@';
    b[8] = static_cast<uint8_t>(tow_ms & 0xff);
    b[9] = static_cast<uint8_t>((tow_ms >> 8) & 0xff);
    b[10] = static_cast<uint8_t>((tow_ms >> 16) & 0xff);
    b[11] = static_cast<uint8_t>((tow_ms >> 24) & 0xff);
    b[12] = static_cast<uint8_t>(wnc & 0xff);
    b[13] = static_cast<uint8_t>(wnc >> 8);
    b[19] = tag;
    return b;
}

std::vector<uint8_t> blockAt(double data_s, uint8_t tag) {
    const uint16_t wnc = static_cast<uint16_t>(data_s / 604800.0);
    const uint32_t tow_ms = static_cast<uint32_t>(std::llround((data_s - wnc * 604800.0) * 1000.0));
    return sbfBlock(tow_ms, wnc, tag);
}

}  // namespace

TEST(LiveRehearsalPace, TheClockMapsDataTimeToWallTimeAtItsSpeed) {
    const PaceClock c = clockAt(10.0);
    EXPECT_TRUE(c.armed());
    EXPECT_DOUBLE_EQ(c.wallAt(kData0 + 30.0), kWall0 + 3.0);
    EXPECT_DOUBLE_EQ(c.dataAt(kWall0 + 3.0), kData0 + 30.0);
    EXPECT_NEAR(paceAgeOf(c, kData0 + 30.0, kWall0 + 3.05), 0.5, 1e-5);   // wall times near 1.8e9 s: ulp 2.4e-7
    EXPECT_FALSE(paceClockOf(nullptr).armed());
    NetworkPaceConfig off;
    EXPECT_FALSE(paceClockOf(&off).armed());
}

TEST(LiveRehearsalPace, TheWaitSleepsUntilTheClockAndReportsAnEpochAlreadyPassed) {
    const PaceClock c = clockAt(10.0);
    FakeWall w;
    EXPECT_EQ(paceWaitUntil(c, kData0 + 30.0, w.now(), w.sleep(), 0.25), 0.0);   // 3 s of wall in steps of 0.25 s
    EXPECT_NEAR(w.t, kWall0 + 3.0, 1e-9);
    EXPECT_EQ(w.sleeps, 12);
    w.t = kWall0 + 4.0;                                                     // the clock at +40 s of data
    EXPECT_NEAR(paceWaitUntil(c, kData0 + 30.0, w.now(), w.sleep(), 0.25), 10.0, 1e-6);
    EXPECT_EQ(w.sleeps, 12);
}

TEST(LiveRehearsalPace, TheProducerWaitsForEachEpochStallsOnceAndCatchesUp) {
    NetworkPaceConfig cfg;
    cfg.speed = 10.0;
    cfg.anchor_wall_unix_s = kWall0;
    cfg.anchor_data_gps_s = kData0;
    cfg.stall_at_gps_s = kData0 + 60.0;
    cfg.stall_s = 180.0;
    NetworkPace pace = networkPaceOf(&cfg);
    FakeWall w;
    // An epoch before the clock's start (the network's start offset) runs at once and is not counted as behind.
    networkPaceBefore(pace, kData0 - 30.0, w.now(), w.sleep());
    networkPaceAfter(pace, kData0 - 30.0, w.t);
    EXPECT_EQ(pace.before_start, 1);
    EXPECT_EQ(pace.epochs, 0);
    EXPECT_EQ(w.sleeps, 0);
    EXPECT_TRUE(pace.written_after_s.empty());
    std::vector<double> written_wall;
    for (int k = 0; k <= 10; ++k) {
        const double t = kData0 + 30.0 * k;
        networkPaceBefore(pace, t, w.now(), w.sleep());
        w.t += 0.1;   // the epoch's compute: 0.1 s of wall
        networkPaceAfter(pace, t, w.t);
        written_wall.push_back(w.t);
    }
    EXPECT_EQ(pace.epochs, 11);
    EXPECT_TRUE(pace.stalled);
    EXPECT_EQ(pace.stalled_at_s, kData0 + 60.0);
    // Epoch 60 s is written at the clock's 240 s (+1 s of data for the compute); 90 to 240 s are behind the clock
    // and written back to back (0.1 s of wall each); 270 s on wait again.
    EXPECT_NEAR(written_wall[2], kWall0 + 24.1, 1e-6);
    EXPECT_NEAR(pace.written_after_s[2], 181.0, 1e-5);   // wall times near 1.8e9 s: 1e-6 is one ulp
    EXPECT_EQ(pace.behind, 6);   // 90, 120, 150, 180, 210, 240
    EXPECT_NEAR(pace.largest_behind_s, 151.0, 1e-5);
    EXPECT_EQ(pace.waited, 5);   // 0, 30, 60 (the stall), 270, 300
    const std::string line = networkPaceRunEndLine(pace);
    EXPECT_NE(line.find("11 epochs, 5 waited for the clock, 6 already behind it"), std::string::npos) << line;
    EXPECT_NE(line.find("stall: 180 s at week 2444 tow 356460.0; 1 epochs before the start (week 2444 tow "
                        "356400.0)"),
              std::string::npos) << line;
    // A producer restarted inside the window (its start offset at +120 s): the epochs its offset skips are not
    // paced and not counted behind; the first one it runs, already passed by the clock, is behind.
    NetworkPaceConfig no_stall = cfg;
    no_stall.stall_at_gps_s = 0.0;
    no_stall.stall_s = 0.0;
    NetworkPace restarted = networkPaceOf(&no_stall, kData0 + 120.0);
    FakeWall w2;
    w2.t = kWall0 + 15.0;   // the clock at +150 s
    for (int k = 0; k <= 6; ++k) networkPaceBefore(restarted, kData0 + 30.0 * k, w2.now(), w2.sleep());
    EXPECT_EQ(restarted.before_start, 4);   // 0, 30, 60, 90
    EXPECT_EQ(restarted.behind, 1);         // 120 (150 is the clock's own epoch, 180 waits)
    EXPECT_EQ(restarted.waited, 2);
    EXPECT_EQ(restarted.epochs, 3);
    // Off: nothing waits and the clock is never read.
    NetworkPace off = networkPaceOf(nullptr);
    int reads = 0;
    networkPaceBefore(off, kData0, [&] { ++reads; return kWall0; }, [](double) {});
    EXPECT_EQ(reads, 0);
    EXPECT_TRUE(networkPaceRunEndLine(off).empty());
}

TEST(LiveRehearsalPace, AnSbfBlockGivesItsTimeAndDoNotUseGivesNone) {
    double s = 0.0;
    EXPECT_TRUE(sbfBlockSeconds(sbfBlock(345600123u, 2444, 0), s));
    EXPECT_DOUBLE_EQ(s, 2444 * 604800.0 + 345600.123);
    EXPECT_FALSE(sbfBlockSeconds(sbfBlock(4294967295u, 2444, 0), s));
    EXPECT_FALSE(sbfBlockSeconds(sbfBlock(1000u, 65535, 0), s));
    EXPECT_FALSE(sbfBlockSeconds(std::vector<uint8_t>(12, 0), s));
}

TEST(LiveRehearsalPace, BlocksArePassedOnAtTheClockAndThoseBeforeTheStartPassedOver) {
    PacedFrames p;
    // A day file read from 02:59:58: two blocks before the start of the window (03:00), then one a second.
    for (int k = -2; k <= 5; ++k) pacedHold(p, blockAt(kData0 + k, static_cast<uint8_t>(k + 10)));
    pacedHold(p, sbfBlock(4294967295u, 2444, 99));   // no time: keeps the time of the block before (+5 s)
    std::vector<uint8_t> fed;
    const auto feed = [&](const std::vector<uint8_t>& b) { fed.push_back(b[19]); };
    EXPECT_EQ(pacedRelease(p, kData0 + 0.0, feed), 1u);   // the start: 03:00:00
    EXPECT_EQ(p.counts.passed_over, 2);
    EXPECT_EQ(fed, (std::vector<uint8_t>{ 10 }));
    EXPECT_FALSE(pacedWantsMore(p, kData0 + 0.0, 2.0));    // 5 s held beyond the clock: stop reading
    EXPECT_EQ(pacedRelease(p, kData0 + 2.5, feed), 2u);
    EXPECT_TRUE(pacedWantsMore(p, kData0 + 3.0, 2.0));
    EXPECT_EQ(pacedRelease(p, kData0 + 5.0, feed), 4u);   // 3, 4, 5 s and the block without a time
    EXPECT_EQ(fed, (std::vector<uint8_t>{ 10, 11, 12, 13, 14, 15, 99 }));
    EXPECT_EQ(p.counts.without_time, 1);
    EXPECT_EQ(p.counts.released, 7);
    EXPECT_TRUE(p.held.empty());
    EXPECT_NE(pacedRunEndLine(p, 10.0).find("9 read, 7 passed on, 2 older than the start"), std::string::npos)
        << pacedRunEndLine(p, 10.0);
    // A block read before any block with a time is passed on, not passed over.
    PacedFrames q;
    pacedHold(q, sbfBlock(4294967295u, 65535, 7));
    pacedHold(q, blockAt(kData0, 8));
    std::vector<uint8_t> fed_q;
    pacedRelease(q, kData0, [&](const std::vector<uint8_t>& b) { fed_q.push_back(b[19]); });
    EXPECT_EQ(fed_q, (std::vector<uint8_t>{ 7, 8 }));
}

TEST(LiveRehearsalPace, TheAgeTraceTellsCarriedRowsFromUpdateRows) {
    const fs::path dir = freshDir("age");
    OutputAgeTrace t;
    ASSERT_TRUE(outputAgeOpen(t, clockAt(1.0), dir / "output_age.csv"));
    // Second 31 s carried from the anchor 0 s, put out 0.2 s after the clock reached it; the update of 30 s, decided
    // 6 s late; a carried second at 0.8 s of compute (over the bar).
    outputAgeNote(t, OutputKind::Carried, kData0 + 31.0, kData0, kWall0 + 31.2);
    outputAgeNote(t, OutputKind::Update, kData0 + 30.0, kData0 + 30.0, kWall0 + 36.0);
    outputAgeNote(t, OutputKind::Carried, kData0 + 32.0, kData0, kWall0 + 32.8);
    t.out.close();
    std::ifstream in(dir / "output_age.csv");
    std::string header, r1, r2;
    std::getline(in, header);
    std::getline(in, r1);
    std::getline(in, r2);
    EXPECT_EQ(header, "week,tow,kind,anchor_week,anchor_tow,age_s,age_wall_s");
    EXPECT_EQ(r1, "2444,356431.000,carried,2444,356400.000,0.2000,0.2000");
    EXPECT_EQ(r2, "2444,356430.000,update,2444,356430.000,6.0000,6.0000");
    const std::string line = outputAgeRunEndLine(t);
    EXPECT_NE(line.find("carried rows 2"), std::string::npos) << line;
    EXPECT_NE(line.find("1 over 0.5 s of wall time"), std::string::npos) << line;
    EXPECT_NE(line.find("update rows 1, age median 6.000 s"), std::string::npos) << line;
    // Not armed: nothing is opened or kept.
    OutputAgeTrace off;
    EXPECT_FALSE(outputAgeOpen(off, PaceClock{}, dir / "off.csv"));
    outputAgeNote(off, OutputKind::Update, kData0, kData0, kWall0);
    EXPECT_TRUE(off.update_ages_s.empty());
    EXPECT_FALSE(fs::exists(dir / "off.csv"));
    EXPECT_TRUE(outputAgeRunEndLine(off).empty());
}

TEST(LiveRehearsalPace, TheLoaderRefusesAClockWithoutAnchorsAndAStallWithoutTheClock) {
    using TestSupport::contains;
    using TestSupport::loadNetworkConfigCapturing;
    const auto off = loadNetworkConfigCapturing("pace_off", "");
    ASSERT_TRUE(off.ok) << off.text;
    ASSERT_NE(off.config.getNetworkConfig().pace, nullptr);
    EXPECT_FALSE(off.config.getNetworkConfig().pace->armed());
    EXPECT_FALSE(contains(off.text, "network.pace"));
    const auto on = loadNetworkConfigCapturing(
        "pace_on", "    \"pace\": {\"speed\": 10, \"anchor_wall_unix_s\": 1800000000, \"anchor_data_gps_s\": 1478545200},\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(contains(on.text, "network.pace ON (a live rehearsal): speed 10")) << on.text;
    EXPECT_EQ(on.config.getNetworkConfig().pace->anchor_data_gps_s, 1478545200.0);
    const auto refused = [](const char* tag, const std::string& pace, const std::string& why) {
        const auto r = loadNetworkConfigCapturing(tag, "    \"pace\": {" + pace + "},\n");
        EXPECT_FALSE(r.ok) << tag;
        EXPECT_TRUE(contains(r.text, why)) << tag << ": " << r.text;
    };
    refused("pace_neg", "\"speed\": -1", "speed must be 0 (off) or a positive number");
    refused("pace_noanchor", "\"speed\": 10", "anchor_wall_unix_s (seconds since 1970 UTC) is required");
    refused("pace_stall_off", "\"stall_at_gps_s\": 1478545260, \"stall_s\": 180", "a stall needs the clock");
    refused("pace_stall_half",
            "\"speed\": 10, \"anchor_wall_unix_s\": 1800000000, \"anchor_data_gps_s\": 1478545200, \"stall_s\": 180",
            "stall_at_gps_s and stall_s go together");
}

TEST(LiveRehearsalPace, AUserModeFileReadsTheClockToo) {
    // The live user's file is a user-mode file, whose network section the loader skips: the pace is read anyway.
    const fs::path p = freshDir("user_mode") / "user.json";
    {
        std::ofstream f(p);
        f << "{\n  \"processing\": { \"mode\": \"ppp\", \"active_systems\": [ \"GPS\" ] },\n"
             "  \"network\": { \"pace\": { \"speed\": 1, \"anchor_wall_unix_s\": 1800000000, "
             "\"anchor_data_gps_s\": 1478545200 } }\n}\n";
    }
    LogManager log;
    GnssConfig cfg;
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    EXPECT_FALSE(cfg.isNetworkMode());
    ASSERT_NE(cfg.getNetworkConfig().pace, nullptr);
    EXPECT_TRUE(cfg.getNetworkConfig().pace->armed());
    EXPECT_EQ(cfg.getNetworkConfig().pace->speed, 1.0);
    EXPECT_TRUE(paceClockOf(cfg.getNetworkConfig().pace.get()).armed());
}
