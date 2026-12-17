/**
 * @file test_rtcm_live_user.cpp
 * @brief The live user's RTCM input (network.closed_loop.live with realtime.input_format "rtcm"): the MSM header and
 *        its end-of-epoch mark, MSM6 named, the week from the network's first record, Galileo F/NAV (1045) and the
 *        source marks, the lock-time rule, the end mark that cannot be trusted, the station keys of a receiver
 *        without a RINEX file and the comparison with its 1033 and 1006.  Hand-built frames; no case sleeps.
 */
#include <gtest/gtest.h>

#include "app/ClosedLoopUser.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "products/BroadcastEphemerisTypes.hpp"
#include "realtime/ObsEpochAssembly.hpp"
#include "realtime/PacedFrames.hpp"
#include "realtime/RtcmLiveInput.hpp"
#include "rtcm/LockTimeTracker.hpp"
#include "rtcm/RtcmParser.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kWeekS = 604800.0;
constexpr int kWeek = 2444;

/// MSB-first bit writer for hand-built RTCM payloads.
class BitWriter {
public:
    void put(int n, uint64_t value) {
        for (int i = n - 1; i >= 0; --i) {
            const bool bit = ((value >> i) & 0x1ull) != 0;
            if ((bit_count_ & 7u) == 0) bytes_.push_back(0u);
            if (bit) bytes_.back() |= static_cast<uint8_t>(1u << (7 - (bit_count_ & 7u)));
            ++bit_count_;
        }
    }
    void putSigned(int n, int64_t value) {
        const uint64_t mask = (n == 64) ? ~0ull : ((1ull << n) - 1ull);
        put(n, static_cast<uint64_t>(value) & mask);
    }
    void pad() {
        while (bit_count_ % 8) put(1, 0);
    }
    const std::vector<uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<uint8_t> bytes_;
    std::size_t bit_count_{ 0 };
};

/// A whole frame around a payload (the CRC is not checked by the parser).
std::vector<uint8_t> frameOf(const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f{ 0xD3, static_cast<uint8_t>((payload.size() >> 8) & 0x03u),
                            static_cast<uint8_t>(payload.size() & 0xFFu) };
    f.insert(f.end(), payload.begin(), payload.end());
    f.insert(f.end(), { 0, 0, 0 });
    return f;
}

/// An MSM7 frame of one satellite and one signal (GPS 1077: G05 L1C; Galileo 1097: E05 L1C), lock time DF407 index.
std::vector<uint8_t> msm7Of(int type, uint32_t epoch_ms, bool more, int lock_index = 64) {
    BitWriter w;
    w.put(12, static_cast<uint64_t>(type));   // DF002
    w.put(12, 100);                           // DF003
    w.put(30, epoch_ms);                      // DF004 / DF248
    w.put(1, more ? 1 : 0);                   // DF393 multiple-message bit
    w.put(3, 0);                              // DF409
    w.put(7, 0);                              // reserved
    w.put(2, 0);                              // DF411
    w.put(2, 0);                              // DF412
    w.put(1, 0);                              // DF417
    w.put(3, 0);                              // DF418
    w.put(64, 1ull << (63 - 4));              // satellite 5
    w.put(32, 1u << (31 - 1));                // signal 2: 1C
    w.put(1, 1);                              // the cell
    w.put(8, 67);                             // rough range, whole ms
    w.put(4, 0);                              // DF419
    w.put(10, 0);                             // rough range, modulo 1 ms
    w.putSigned(14, -100);                    // rough phase-range rate
    w.putSigned(20, 0);                       // fine pseudorange
    w.putSigned(24, 0);                       // fine phase range
    w.put(10, static_cast<uint64_t>(lock_index));   // DF407
    w.put(1, 0);                              // DF420
    w.put(10, 720);                           // DF408
    w.putSigned(15, 0);                       // fine phase-range rate
    w.pad();
    return frameOf(w.bytes());
}

/// The fields of 1045 and 1046 they share (DF252 to DF312), on @p w.
void galileoCommon(BitWriter& w) {
    w.put(6, 11);               // E11
    w.put(12, 1420);            // GST week
    w.put(10, 77);              // IODnav
    w.put(8, 0);                // SISA
    w.putSigned(14, 0);         // IDOT
    w.put(14, 100);             // toc
    w.putSigned(6, 0);
    w.putSigned(21, 0);
    w.putSigned(31, 99999);     // af0
    w.putSigned(16, 0);
    w.putSigned(16, 0);
    w.putSigned(32, 0);
    w.putSigned(16, 0);
    w.put(32, 400000u);         // e
    w.putSigned(16, 0);
    w.put(32, 2702000000u);     // sqrt(A)
    w.put(14, 120);             // toe
    w.putSigned(16, 0);
    w.putSigned(32, 0);
    w.putSigned(16, 0);
    w.putSigned(32, 0);
    w.putSigned(16, 0);
    w.putSigned(32, 0);
    w.putSigned(24, 0);
    w.putSigned(10, 64);        // BGD E1/E5a
}

std::vector<uint8_t> galileo1045() {
    BitWriter w;
    w.put(12, 1045);
    galileoCommon(w);
    w.put(2, 1);                // E5a signal health
    w.put(1, 0);                // E5a data validity
    w.put(7, 0);                // reserved
    w.pad();
    return frameOf(w.bytes());
}

std::vector<uint8_t> galileo1046() {
    BitWriter w;
    w.put(12, 1046);
    galileoCommon(w);
    w.putSigned(10, 32);        // BGD E1/E5b
    w.put(2, 0);
    w.put(1, 0);
    w.put(2, 0);
    w.put(1, 0);
    w.pad();
    return frameOf(w.bytes());
}

/// One message's observations: one satellite, one observable.
std::vector<RinexObservation> messageOf(double tow, const std::string& sat) {
    RinexObservation o;
    o.satellite = sat;
    o.system = sat[0] == 'E' ? System::Galileo : System::GPS;
    o.time = GnssTime{ kWeek, tow };
    o.measurements["C1C"] = 2.0e7;
    return { o };
}

double secondsOf(double tow) { return kWeek * kWeekS + tow; }

}  // namespace

// The parser hands on the header of each MSM it decoded whole, with the multiple-message bit (the receiver's
// end-of-epoch mark), and nothing after another message or after clear().
TEST(RtcmLiveUser, TheMsmHeaderCarriesTheEndOfEpochMark) {
    RtcmParser parser;
    parser.seedTimeAnchor(secondsOf(100.0));
    ASSERT_TRUE(parser.parseFrame(msm7Of(1077, 100000, /*more=*/true)));
    ASSERT_TRUE(parser.lastMsmHeader().has_value());
    EXPECT_EQ(parser.lastMsmHeader()->msg_type, 1077);
    EXPECT_EQ(parser.lastMsmHeader()->system, System::GPS);
    EXPECT_EQ(parser.lastMsmHeader()->msm_subtype, 7);
    EXPECT_TRUE(parser.lastMsmHeader()->multi_message);
    parser.clear();
    EXPECT_FALSE(parser.lastMsmHeader().has_value());
    ASSERT_TRUE(parser.parseFrame(msm7Of(1097, 100000, /*more=*/false)));
    ASSERT_TRUE(parser.lastMsmHeader().has_value());
    EXPECT_EQ(parser.lastMsmHeader()->system, System::Galileo);
    EXPECT_FALSE(parser.lastMsmHeader()->multi_message);
    parser.clear();
    EXPECT_TRUE(parser.parseFrame(galileo1046()));
    EXPECT_FALSE(parser.lastMsmHeader().has_value());
}

// A file of another day replayed now takes its week from the network's first record, not from the host clock.
TEST(RtcmLiveUser, TheWeekComesFromTheSeedNotTheHostClock) {
    RtcmParser parser;
    parser.seedTimeAnchor(secondsOf(99.0));
    ASSERT_TRUE(parser.parseFrame(msm7Of(1077, 100000, false)));
    ASSERT_TRUE(parser.lastMsmHeader().has_value());
    EXPECT_EQ(parser.lastMsmHeader()->epoch_time.week, kWeek);
    EXPECT_NEAR(parser.lastMsmHeader()->epoch_time.tow, 100.0, 1e-9);
    // A second seed does nothing once the stream has given the time.
    parser.seedTimeAnchor(secondsOf(500000.0));
    EXPECT_NEAR(parser.timeAnchorGpsSeconds(), secondsOf(100.0), 1e-6);
}

// MSM6 is named (the live user refuses it aloud); an MSM's epoch is read for the pace without decoding it.
TEST(RtcmLiveUser, Msm6IsNamedAndAnMsmEpochIsReadForThePace) {
    for (int t : { 1076, 1086, 1096, 1126 }) EXPECT_TRUE(isRtcmMsm6Type(t)) << t;
    for (int t : { 1075, 1077, 1074, 1005, 1045, 1070 }) EXPECT_FALSE(isRtcmMsm6Type(t)) << t;
    double s = 0.0;
    ASSERT_TRUE(rtcmMsmEpochSeconds(msm7Of(1077, 100000, true), secondsOf(130.0), s));
    EXPECT_NEAR(s, secondsOf(100.0), 1e-9);
    ASSERT_TRUE(rtcmMsmEpochSeconds(msm7Of(1097, 604799000, true), secondsOf(5.0), s));   // the week before
    EXPECT_NEAR(s, (kWeek - 1) * kWeekS + 604799.0, 1e-9);
    EXPECT_FALSE(rtcmMsmEpochSeconds(galileo1046(), secondsOf(5.0), s));
}

// 1045 is decoded (its E1/E5a delay, its E5a health) and marked F/NAV; 1046 is marked I/NAV.
TEST(RtcmLiveUser, Galileo1045IsDecodedAndBothNavigationMessagesAreMarked) {
    RtcmParser parser;
    parser.seedTimeAnchor(secondsOf(100.0));
    ASSERT_TRUE(parser.parseFrame(galileo1045()));
    ASSERT_EQ(parser.getBroadcastEphemeris().size(), 1u);
    const BroadcastEphemeris f = parser.getBroadcastEphemeris().front();
    EXPECT_EQ(f.satellite, "E11");
    EXPECT_EQ(f.iode, 77);
    EXPECT_EQ(f.health, 1);
    EXPECT_EQ(f.data_source, kGalileoSourceFnav);
    EXPECT_NEAR(f.kepler.tgd0, 64 * std::ldexp(1.0, -32), 1e-15);
    EXPECT_EQ(f.kepler.tgd1, 0.0);
    EXPECT_NEAR(f.kepler.toe.tow, 7200.0, 1e-9);
    parser.clear();
    ASSERT_TRUE(parser.parseFrame(galileo1046()));
    ASSERT_EQ(parser.getBroadcastEphemeris().size(), 1u);
    EXPECT_EQ(parser.getBroadcastEphemeris().front().data_source, kGalileoSourceInav);
    EXPECT_EQ(kGalileoSourceFnav, 258);
    EXPECT_EQ(kGalileoSourceInav, 517);
}

// RTKLIB's two cases, then the one beyond it: a lock time shorter than the time since the signal's previous epoch
// (lost and regained in a gap) is a loss.  The rule of the older paths is unchanged.
TEST(RtcmLiveUser, ALockShorterThanTheIntervalIsALoss) {
    LockTimeTracker t;
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 0.0, 0.0), LockLoss::ZeroTwice);
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 1024.0, 1.0), LockLoss::None);
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 2048.0, 2.0), LockLoss::None);
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 512.0, 3.0), LockLoss::Decreased);
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 2048.0, 5.0), LockLoss::None);
    // Ten seconds without the signal, then a lock of 4 s: lost and regained in the gap, though it grew.
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 4096.0, 15.0), LockLoss::ShorterThanInterval);
    EXPECT_EQ(t.updateTimed("", "G05", "L1C", 8192.0, 19.0), LockLoss::None);
    // Each signal has its own history.
    EXPECT_EQ(t.updateTimed("", "G05", "L2W", 60000.0, 19.0), LockLoss::None);
    // The older rule does not see the gap.
    LockTimeTracker old;
    EXPECT_TRUE(old.update("", "G05", "L1C", 0.0));
    EXPECT_FALSE(old.update("", "G05", "L1C", 2048.0));
    EXPECT_FALSE(old.update("", "G05", "L1C", 4096.0));
}

// The live user sets the bit on the observable and counts it by rule; the half-cycle bit is kept.
TEST(RtcmLiveUser, TheLossOfLockBitIsSetAndCountedByRule) {
    LockTimeTracker t;
    LockLossCounts c;
    std::vector<RinexObservation> obs = messageOf(10.0, "G05");
    obs[0].lock_time_ms["L1C"] = 0.0;
    obs[0].lli_flags["L1C"] = 0x2;
    markLockTimeLosses(t, obs, c);
    EXPECT_EQ(obs[0].lli_flags.at("L1C"), 0x3);
    obs = messageOf(11.0, "G05");
    obs[0].lock_time_ms["L1C"] = 1024.0;
    obs[0].lli_flags["L1C"] = 0;
    markLockTimeLosses(t, obs, c);
    EXPECT_EQ(obs[0].lli_flags.at("L1C"), 0);
    obs = messageOf(20.0, "G05");
    obs[0].lock_time_ms["L1C"] = 2048.0;
    obs[0].lli_flags["L1C"] = 0;
    markLockTimeLosses(t, obs, c);
    EXPECT_EQ(obs[0].lli_flags.at("L1C"), 0x1);
    EXPECT_EQ(c.values, 3);
    EXPECT_EQ(c.zero_twice, 1);
    EXPECT_EQ(c.shorter_than_interval, 1);
    EXPECT_EQ(c.decreased, 0);
    EXPECT_NE(lockLossLine(c).find("the bit set 2 time(s)"), std::string::npos) << lockLossLine(c);
}

// A receiver that clears the bit at the end of each system's messages: the GPS mark closes the epoch, the Galileo
// message of the same time comes after it, and from then on the marks are ignored and the epochs close on the
// message type that ends them, then (until that is learnt) on the next time.
TEST(RtcmLiveUser, AnEndMarkThatClosedTooEarlyIsNoLongerTrusted) {
    ObsEpochAssembly a;
    a.end_block_name = "end-of-epoch mark (an MSM with the multiple-message bit, DF393, clear)";
    std::vector<ObsEpoch> done;
    const auto add = [&](double tow, const std::string& sat, int kind) {
        for (ObsEpoch& e : obsEpochAdd(a, messageOf(tow, sat), kind, tow)) done.push_back(std::move(e));
    };
    const auto mark = [&](double tow) {
        if (auto e = obsEpochEndBlock(a, secondsOf(tow))) done.push_back(std::move(*e));
    };
    add(0.0, "G05", 1077);
    mark(0.0);                       // closes second 0 with GPS only
    ASSERT_EQ(done.size(), 1u);
    add(0.0, "E05", 1097);           // after its epoch closed: dropped, the mark distrusted
    mark(0.0);
    EXPECT_TRUE(a.end_block_distrusted);
    EXPECT_EQ(a.after_close, 1);
    for (int s = 1; s <= 6; ++s) {
        add(s, "G05", 1077);
        mark(s);
        add(s, "E05", 1097);
        mark(s);
    }
    // Seconds 1 to 3 are completed by the next second; from second 4 on, 1097 (never followed) ends each epoch.
    ASSERT_EQ(done.size(), 7u);
    for (std::size_t i = 1; i < done.size(); ++i) EXPECT_EQ(done[i].obs.size(), 2u) << "epoch " << i;
    EXPECT_EQ(a.closed_by_end_block, 1);
    EXPECT_EQ(a.end_blocks_ignored, 13);
    EXPECT_EQ(a.closed_by_next, 3);
    EXPECT_EQ(a.closed_by_last_kind, 3);
    const std::string line = obsEpochClosingLine(a);
    EXPECT_NE(line.find("so 13 later one(s) were ignored"), std::string::npos) << line;
    EXPECT_EQ(line.find("sent no end-of-epoch"), std::string::npos) << line;
}

// A receiver that marks each epoch's last message: every epoch closes on its own mark, with both systems.
TEST(RtcmLiveUser, ATrueEndMarkClosesEachEpochWithAllItsMessages) {
    ObsEpochAssembly a;
    std::vector<ObsEpoch> done;
    for (int s = 0; s < 5; ++s) {
        for (ObsEpoch& e : obsEpochAdd(a, messageOf(s, "G05"), 1077, s)) done.push_back(std::move(e));
        for (ObsEpoch& e : obsEpochAdd(a, messageOf(s, "E05"), 1097, s)) done.push_back(std::move(e));
        if (auto e = obsEpochEndBlock(a, secondsOf(s))) done.push_back(std::move(*e));
    }
    ASSERT_EQ(done.size(), 5u);
    for (const ObsEpoch& e : done) EXPECT_EQ(e.obs.size(), 2u);
    EXPECT_EQ(a.closed_by_end_block, 5);
    EXPECT_FALSE(a.end_block_distrusted);
}

// The pace holds an RTCM message at the time the caller read: an MSM at its epoch, a navigation message at the time
// of the message before it, one before any time passed on at once.
TEST(RtcmLiveUser, ThePaceHoldsAMessageAtTheTimeTheCallerRead) {
    PacedFrames p;
    p.unit = "RTCM messages";
    pacedHoldAt(p, { 1 }, false, 0.0);
    pacedHoldAt(p, { 2 }, true, secondsOf(100.0));
    pacedHoldAt(p, { 3 }, false, 0.0);
    ASSERT_EQ(p.held.size(), 3u);
    EXPECT_EQ(p.held[0].first, -1.0);
    EXPECT_EQ(p.held[1].first, secondsOf(100.0));
    EXPECT_EQ(p.held[2].first, secondsOf(100.0));
    EXPECT_EQ(p.counts.without_time, 2);
    EXPECT_NE(pacedRunEndLine(p, 10.0).find("the input's RTCM messages passed on"), std::string::npos);
}

// The station's header keys: required (antenna, a priori) on the live user without a RINEX file, refused beside one;
// the loader keeps such a user enabled on the live path only.
TEST(RtcmLiveUser, TheStationKeysStandInForARinexHeaderOnTheLiveUserOnly) {
    using TestSupport::contains;
    using TestSupport::loadNetworkConfigCapturing;
    const auto loaded = loadNetworkConfigCapturing(
        "rtcm_station",
        "    \"closed_loop\": { \"live\": true, \"replay_products_path\": \"products.txt\", \"station\": { \"name\": "
        "\"COVL00USA\", \"position_ecef\": [-2463000.0, -3864000.0, 4425000.0], \"antenna\": \"LEIAR25.R3\", "
        "\"radome\": \"LEIT\", \"antenna_delta_hen\": [0.1, 0.0, 0.0], \"approx_position_ecef\": [-2463000.5, "
        "-3864000.5, 4425000.5], \"receiver_type\": \"LEICA GS18\" } },\n");
    ASSERT_TRUE(loaded.ok) << loaded.text;
    const ClosedLoopConfig& cl = loaded.config.getNetworkConfig().closed_loop;
    EXPECT_TRUE(cl.station.has_header);
    EXPECT_EQ(cl.station.antenna, "LEIAR25.R3");
    EXPECT_EQ(cl.station.radome, "LEIT");
    EXPECT_EQ(cl.station.receiver_type, "LEICA GS18");
    EXPECT_DOUBLE_EQ(cl.station.antenna_delta_hen[0], 0.1);
    EXPECT_TRUE(cl.station.has_approx_position);
    EXPECT_DOUBLE_EQ(cl.station.approx_position_ecef[2], 4425000.5);
    EXPECT_EQ(closedLoopUserStationProblem(cl, /*live=*/true), "");
    EXPECT_TRUE(contains(closedLoopUserStationProblem(cl, /*live=*/false), "is incomplete"));

    ClosedLoopConfig no_apriori = cl;
    no_apriori.station.has_approx_position = false;
    EXPECT_TRUE(contains(closedLoopUserStationProblem(no_apriori, true), "needs antenna and approx_position_ecef"));
    ClosedLoopConfig both = cl;
    both.station.rinex_path = "COVL.rnx";
    EXPECT_TRUE(contains(closedLoopUserStationProblem(both, true), "give one of the two"));
    EXPECT_TRUE(contains(closedLoopUserStationProblem(both, false), "give one of the two"));

    // Enabled: the loader keeps the live user without rinex_path, and disables the same station off the live path.
    const std::string station =
        "\"station\": { \"name\": \"COVL00USA\", \"position_ecef\": [-2463000.0, -3864000.0, 4425000.0], "
        "\"antenna\": \"LEIAR25.R3\", \"approx_position_ecef\": [-2463000.5, -3864000.5, 4425000.5] } },\n";
    const auto live_on = loadNetworkConfigCapturing(
        "rtcm_station_enabled",
        "    \"closed_loop\": { \"enable\": true, \"live\": true, \"replay_products_path\": \"products.txt\", "
            + station);
    ASSERT_TRUE(live_on.ok) << live_on.text;
    EXPECT_TRUE(live_on.config.getNetworkConfig().closed_loop.enable) << live_on.text;
    EXPECT_FALSE(contains(live_on.text, "is incomplete")) << live_on.text;
    const auto live_off = loadNetworkConfigCapturing(
        "rtcm_station_not_live",
        "    \"closed_loop\": { \"enable\": true, \"replay_products_path\": \"products.txt\", " + station);
    EXPECT_FALSE(live_off.config.getNetworkConfig().closed_loop.enable) << live_off.text;
    EXPECT_TRUE(contains(live_off.text, "is incomplete")) << live_off.text;
}

// The receiver's 1033 and 1006 are compared with the station entry: a difference is reported at its first sight,
// the same difference again is counted, not repeated.
TEST(RtcmLiveUser, TheReceiversStationMessagesAreComparedNeverApplied) {
    EXPECT_EQ(antennaTypeWords("LEIAR25.R3      LEIT"), "LEIAR25.R3 LEIT");
    EXPECT_EQ(antennaTypeWords("LEIAR25.R3"), "LEIAR25.R3 NONE");
    EXPECT_EQ(antennaTypeWords("   "), "");

    StationStreamCheck c;
    c.antenna = "LEIAR25.R3 LEIT";
    c.arp = Eigen::Vector3d(-2463000.0, -3864000.0, 4425000.0);
    c.height_m = 0.1;
    RtcmReceiverAntennaDescriptor d;
    d.antenna_descriptor = "LEIAR25.R3      LEIT";
    EXPECT_FALSE(stationCheck1033(c, d).has_value());
    d.antenna_descriptor = "LEIGS18         NONE";
    ASSERT_TRUE(stationCheck1033(c, d).has_value());
    EXPECT_FALSE(stationCheck1033(c, d).has_value());
    EXPECT_EQ(c.n_1033, 3);
    EXPECT_EQ(c.antenna_differs, 2);

    RtcmStationCoords s;
    s.arp_ecef = c.arp + Eigen::Vector3d(0.03, 0.0, 0.0);
    s.has_height = true;
    s.antenna_height = 0.1;
    EXPECT_FALSE(stationCheck1006(c, s).has_value());
    s.antenna_height = 0.103;
    ASSERT_TRUE(stationCheck1006(c, s).has_value());
    EXPECT_FALSE(stationCheck1006(c, s).has_value());
    s.arp_ecef = c.arp + Eigen::Vector3d(1.0, 0.0, 0.0);
    const auto far = stationCheck1006(c, s);
    ASSERT_TRUE(far.has_value());
    EXPECT_NE(far->find("1.000 m from the station entry's"), std::string::npos) << *far;
    EXPECT_EQ(c.n_1006, 4);
    EXPECT_EQ(c.position_differs, 3);
    EXPECT_NE(stationCheckLine(c).find("neither is applied"), std::string::npos);
}
