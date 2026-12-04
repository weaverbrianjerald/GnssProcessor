/**
 * @file test_rinex_header_seed_window.cpp
 * @brief The real-time engine's header-seeding parse, stopped after the first epoch.
 *
 * RealTimeEngine::initProducts parses the configured observation file only to seed
 * header metadata: antenna and receiver type, approximate position, antenna
 * eccentricity, marker name and number, GLONASS slots, and the time of the first
 * epoch (the initial state epoch of PppModel).  Nothing reads its observations.  It
 * sets a parse window of 1 ms (kHeaderSeedSpanS in RealTimeEngineInit.cpp), shorter
 * than any epoch interval the parser accepts (10 ms, 100 Hz), so the parse stops at
 * the second epoch instead of reading a whole day.
 *
 * Checked here, on RINEX 3 and RINEX 2 files written by the test, at 30 s and at
 * 0.01 s epochs:
 *   (a) every value the engine reads equals the full parse's;
 *   (b) the time of the first observation is the first epoch's in both parses, not
 *       the header's TIME OF FIRST OBS (written 30 s earlier here on purpose);
 *   (c) the windowed parse holds the first epoch's observations and no other, and
 *       returns true.
 *
 * Suite: RinexHeaderSeedWindowTest (one suite per file, per the suite ownership rule).
 */

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

/// The engine's window (kHeaderSeedSpanS in src/core/realtime/RealTimeEngineInit.cpp).
constexpr double kHeaderSeedSpanS = 1e-3;

/// Number of epochs each fixture writes.
constexpr int kEpochs = 3;

/// The satellites of every epoch (GPS and GLONASS, so the GLONASS slots are read).
const std::vector<std::string> kSats = { "G07", "G17", "R05" };

/// One header record: the content padded to 60 columns, then the label.
std::string hdr(const std::string& content, const std::string& label) {
    std::string s = content;
    s.resize(60, ' ');
    return s + label + "\n";
}

/// One observation field: F14.3, blank LLI, blank signal strength (16 columns).
std::string fld(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%14.3f  ", v);
    return std::string(b);
}

/// The header records shared by both versions (from MARKER NAME to ANTENNA: DELTA H/E/N).
std::string commonHeader() {
    return hdr("SEED", "MARKER NAME")
         + hdr("10101M001", "MARKER NUMBER")
         + hdr("unit test           unit test", "OBSERVER / AGENCY")
         + hdr("12345               TESTRX              1.0", "REC # / TYPE / VERS")
         + hdr("00000               TRM59800.00     SCIS", "ANT # / TYPE")
         + hdr("  3967283.1000   996406.2000  4970111.4000", "APPROX POSITION XYZ")
         + hdr("        0.1234        0.0010       -0.0020", "ANTENNA: DELTA H/E/N");
}

/// The header's TIME OF FIRST OBS (19:24:30), 30 s before the first epoch (19:25:00).
std::string timeOfFirstObsRecord() {
    return hdr("  2024     5     8    19    24   30.0000000     GPS", "TIME OF FIRST OBS");
}

/// Minute and second of epoch @p k: 19:25:00 plus k times @p dt_s.
struct EpochClock { int minute; double second; };
EpochClock epochClock(int k, double dt_s) {
    const double t = k * dt_s;
    const int whole_minutes = static_cast<int>(t / 60.0);
    return { 25 + whole_minutes, t - 60.0 * whole_minutes };
}

/// A RINEX 3.04 file: kEpochs epochs at interval @p dt_s, three satellites each.
std::filesystem::path writeRinex3(const std::filesystem::path& dir, double dt_s) {
    const auto path = dir / "SEED00TST_R_20241290000_01D_MO.rnx";
    std::ofstream f(path);
    f << hdr("     3.04           OBSERVATION DATA    M", "RINEX VERSION / TYPE")
      << commonHeader()
      << hdr("G    4 C1C L1C C2W L2W", "SYS / # / OBS TYPES")
      << hdr("R    4 C1C L1C C2P L2P", "SYS / # / OBS TYPES")
      << hdr("    30.000", "INTERVAL")
      << timeOfFirstObsRecord()
      << hdr("  2 R05  1 R09 -2", "GLONASS SLOT / FRQ #")
      << hdr("", "END OF HEADER");
    double v = 20000000.0;
    for (int k = 0; k < kEpochs; ++k) {
        const EpochClock c = epochClock(k, dt_s);
        char line[64];
        std::snprintf(line, sizeof line, "> 2024 05 08 19 %02d %10.7f  0 %2zu\n", c.minute, c.second, kSats.size());
        f << line;
        for (const auto& id : kSats) {
            f << id << fld(v) << fld(v * 5.0) << fld(v + 6.0) << fld(v * 4.0) << "\n";
            v += 1000.0;
        }
    }
    return path;
}

/// A RINEX 2.11 file with the same header values, epochs and satellites.
std::filesystem::path writeRinex2(const std::filesystem::path& dir, double dt_s) {
    const auto path = dir / "seed1290.24o";
    std::ofstream f(path);
    f << hdr("     2.11           OBSERVATION DATA    M (MIXED)", "RINEX VERSION / TYPE")
      << commonHeader()
      << hdr("     4    C1    L1    P2    L2", "# / TYPES OF OBSERV")
      << hdr("    30.000", "INTERVAL")
      << timeOfFirstObsRecord()
      << hdr("", "END OF HEADER");
    double v = 20000000.0;
    for (int k = 0; k < kEpochs; ++k) {
        const EpochClock c = epochClock(k, dt_s);
        char line[64];
        std::snprintf(line, sizeof line, " 24  5  8 19 %2d%11.7f  0%3zu", c.minute, c.second, kSats.size());
        f << line;
        for (const auto& id : kSats) f << id;
        f << "\n";
        for (std::size_t s = 0; s < kSats.size(); ++s) {
            f << fld(v) << fld(v * 5.0) << fld(v + 6.0) << fld(v * 4.0) << "\n";
            v += 1000.0;
        }
    }
    return path;
}

/// Load a minimal configuration naming @p obs through the real JSON loader.
void loadConfig(GnssConfig& cfg, LogManager& lm, const std::filesystem::path& dir,
                const std::filesystem::path& obs) {
    const auto jpath = dir / "header_seed.json";
    std::ofstream j(jpath);
    std::string obs_fwd = obs.string();
    for (char& c : obs_fwd) if (c == '\\') c = '/';
    j << "{\n"
      << "  \"processing\": { \"mode\": \"ppp\" },\n"
      << "  \"files\": { \"observation_path\": \"" << obs_fwd << "\" }\n"
      << "}\n";
    j.close();
    ASSERT_TRUE(cfg.loadFromJson(jpath, lm)) << "config load failed";
}

/// Parse @p obs fully and with the engine's window; compare what the engine reads.
void checkWindowedParseMatchesFull(const std::filesystem::path& dir, const std::filesystem::path& obs,
                                   double dt_s) {
    LogManager lm;
    GnssConfig cfg;
    loadConfig(cfg, lm, dir, obs);
    ProductParser pp(cfg, lm);

    RinexParser full(cfg, lm, pp);
    ASSERT_TRUE(full.parse());
    RinexParser seed(cfg, lm, pp);
    seed.setMaxObservationSpanSeconds(kHeaderSeedSpanS);
    ASSERT_TRUE(seed.parse()) << "the windowed parse must keep the first epoch's observations";

    // (a) every header value the engine and its models read.
    const RinexHeader& hf = full.getHeader();
    const RinexHeader& hs = seed.getHeader();
    EXPECT_EQ(hs.version, hf.version);
    EXPECT_EQ(hs.time_system, hf.time_system);
    EXPECT_EQ(hs.obs_types, hf.obs_types);
    EXPECT_EQ(hs.interval, hf.interval);
    EXPECT_EQ(hs.receiver_type, hf.receiver_type);
    EXPECT_EQ(hs.receiver_version, hf.receiver_version);
    EXPECT_EQ(hs.antenna_type, hf.antenna_type);
    EXPECT_EQ(hs.approx_position, hf.approx_position);
    EXPECT_EQ(hs.antenna_delta_hen, hf.antenna_delta_hen);
    EXPECT_EQ(hs.has_antenna_delta_hen, hf.has_antenna_delta_hen);
    EXPECT_EQ(hs.marker_name, hf.marker_name);
    EXPECT_EQ(hs.marker_number, hf.marker_number);
    EXPECT_EQ(hs.antenna_azimuth_deg, hf.antenna_azimuth_deg);
    EXPECT_EQ(hs.antenna_elevation_deg, hf.antenna_elevation_deg);
    EXPECT_EQ(hs.phase_shifts, hf.phase_shifts);
    EXPECT_EQ(seed.getReceiverSerialNo(), full.getReceiverSerialNo());
    EXPECT_EQ(seed.getArpPositionXyz(), full.getArpPositionXyz());
    EXPECT_EQ(seed.getGlonassFreqSlots(), full.getGlonassFreqSlots());
    EXPECT_EQ(hs.antenna_type, "TRM59800.00     SCIS");
    EXPECT_EQ(hs.receiver_type, "TESTRX");

    // (b) the time of the first observation is the first epoch's, in both parses.
    const GnssTime first_epoch = TimeUtils::GnssTimeFromDate(2024, 5, 8, 19, 25, 0.0, "GPS");
    EXPECT_EQ(full.getTimeOfFirstObs().week, first_epoch.week);
    EXPECT_DOUBLE_EQ(full.getTimeOfFirstObs().tow, first_epoch.tow);
    EXPECT_EQ(seed.getTimeOfFirstObs().week, full.getTimeOfFirstObs().week);
    EXPECT_EQ(seed.getTimeOfFirstObs().tow, full.getTimeOfFirstObs().tow);

    // (c) the windowed parse holds the first epoch only; the full parse every epoch.
    EXPECT_EQ(full.getObservations().size(), kSats.size() * kEpochs) << "interval " << dt_s << " s";
    ASSERT_EQ(seed.getObservations().size(), kSats.size()) << "interval " << dt_s << " s";
    for (std::size_t i = 0; i < kSats.size(); ++i) {
        const RinexObservation& o = seed.getObservations()[i];
        EXPECT_EQ(o.satellite, kSats[i]);
        EXPECT_EQ(o.time.week, first_epoch.week);
        EXPECT_DOUBLE_EQ(o.time.tow, first_epoch.tow);
        const RinexObservation& of = full.getObservations()[i];
        for (const char* code : { "C1C", "L1C" }) {
            ASSERT_EQ(o.measurements.count(code), 1u) << o.satellite << " " << code;
            EXPECT_EQ(o.measurements.at(code), of.measurements.at(code)) << o.satellite << " " << code;
        }
    }
}

std::filesystem::path testDir() {
    const auto dir = gnss_test::tempDir() / "gnss_rinex_header_seed_window";
    std::filesystem::create_directories(dir);
    return dir;
}

}  // namespace

TEST(RinexHeaderSeedWindowTest, Rinex3ThirtySecondsKeepsHeaderAndFirstEpoch) {
    const auto dir = testDir();
    checkWindowedParseMatchesFull(dir, writeRinex3(dir, 30.0), 30.0);
}

TEST(RinexHeaderSeedWindowTest, Rinex3HundredHertzKeepsHeaderAndFirstEpoch) {
    const auto dir = testDir();
    checkWindowedParseMatchesFull(dir, writeRinex3(dir, 0.01), 0.01);
}

TEST(RinexHeaderSeedWindowTest, Rinex2ThirtySecondsKeepsHeaderAndFirstEpoch) {
    const auto dir = testDir();
    checkWindowedParseMatchesFull(dir, writeRinex2(dir, 30.0), 30.0);
}

TEST(RinexHeaderSeedWindowTest, Rinex2HundredHertzKeepsHeaderAndFirstEpoch) {
    const auto dir = testDir();
    checkWindowedParseMatchesFull(dir, writeRinex2(dir, 0.01), 0.01);
}
