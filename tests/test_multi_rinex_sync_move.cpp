/**
 * @file test_multi_rinex_sync_move.cpp
 * @brief MultiRinexSync::synchronize moves each epoch's observations into the schedule instead of copying them; the
 *        schedule is the same: every synced epoch holds, per station, the observations that station's parser read for
 *        that epoch, in the parser's order, field for field.
 *
 * Three stations: a reference with four epochs, a rover missing the third epoch, and a rover with an extra epoch
 * before the first and its tags 4 ms late (inside the 10 ms tolerance). The parsers keep their own observations
 * (groupByEpoch copies from them), so they are the reference the schedule is compared with.
 *
 * Suite: MultiRinexSyncMove.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// A RINEX 3.04 file of GPS C1C / L1C at the given seconds from 2024-05-08 19:25:00 (negative: before it), two
/// satellites an epoch, values distinct per station, epoch and satellite.
std::filesystem::path writeStation(const std::filesystem::path& dir, const std::string& name,
                                   const std::vector<double>& seconds, double base) {
    const auto path = dir / (name + "_G_30S_MO.rnx");
    std::ofstream f(path, std::ios::binary);
    f << "     3.04           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n";
    char marker[64];
    std::snprintf(marker, sizeof marker, "%-60s", name.c_str());
    f << marker << "MARKER NAME\n"
      << "G    2 C1C L1C                                              SYS / # / OBS TYPES\n"
         "    30.000                                                  INTERVAL\n"
         "  2024     5     8    19    25    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n";
    int k = 0;
    for (const double s : seconds) {
        const int    minute = 25 + static_cast<int>(std::floor(s / 60.0));
        const double sec    = s - 60.0 * std::floor(s / 60.0);
        char ep[64];
        std::snprintf(ep, sizeof ep, "> 2024 05 08 19 %02d %10.7f  0  2\n", minute, sec);
        f << ep;
        for (const char* sat : {"G05", "G07"}) {
            char ln[96];
            const double c1 = base + 1000.0 * k + (sat[2] == '5' ? 0.125 : 0.375);
            std::snprintf(ln, sizeof ln, "%s%14.3f  %14.3f1 \n", sat, c1, 5.25 * c1);
            f << ln;
        }
        ++k;
    }
    return path;
}

}  // namespace

TEST(MultiRinexSyncMove, TheScheduleHoldsEachParsersObservationsForItsEpoch) {
    const auto dir = gnss_test::tempDir() / "gnss_multi_rinex_sync_move";
    std::filesystem::create_directories(dir);
    BaselineConfig bc;
    bc.reference.name       = "REF1";
    bc.reference.rinex_path = writeStation(dir, "REF1", {0.0, 30.0, 59.0, 89.0}, 20000000.0);
    StationConfig r1, r2;
    r1.name       = "ROV1";
    r1.rinex_path = writeStation(dir, "ROV1", {0.0, 30.0, 89.0}, 21000000.0);   // no epoch at 59 s
    r2.name       = "ROV2";
    r2.rinex_path = writeStation(dir, "ROV2", {-30.0, 0.004, 30.004, 59.004, 89.004}, 22000000.0);
    bc.rovers = {r1, r2};

    const auto jpath = dir / "base.json";
    {
        std::string ref = bc.reference.rinex_path.string();
        for (char& c : ref) if (c == '\\') c = '/';
        std::ofstream j(jpath);
        j << "{ \"processing\": { \"mode\": \"ppp\" }, \"files\": { \"observation_path\": \"" << ref << "\" } }\n";
    }
    LogManager lm;
    GnssConfig cfg;
    ASSERT_TRUE(cfg.loadFromJson(jpath, lm));
    ProductParser pp(cfg, lm);
    MultiRinexSync sync(cfg, bc, lm, pp);
    ASSERT_TRUE(sync.load());
    ASSERT_TRUE(sync.synchronize());
    const auto& synced = sync.getSyncedEpochs();
    ASSERT_EQ(synced.size(), 4u);

    int matched = 0;
    for (const char* name : {"REF1", "ROV1", "ROV2"}) {
        const RinexParser* p = sync.parserOf(name);
        ASSERT_NE(p, nullptr) << name;
        const auto& all = p->getObservations();
        for (const auto& se : synced) {
            // The parser's observations of this epoch (within the 10 ms tolerance), in its order.
            std::vector<const RinexObservation*> want;
            for (const auto& o : all)
                if (std::abs(TimeUtils::continuousGpsSeconds(o.time) - TimeUtils::continuousGpsSeconds(se.time)) <=
                    bc.epoch_sync_tolerance_s)
                    want.push_back(&o);
            const auto it = se.by_station.find(name);
            if (want.empty()) {
                EXPECT_TRUE(it == se.by_station.end()) << name;
                continue;
            }
            ASSERT_TRUE(it != se.by_station.end()) << name;
            const auto& got = it->second;
            ASSERT_EQ(got.size(), want.size()) << name;
            for (std::size_t k = 0; k < got.size(); ++k) {
                const RinexObservation& g = got[k];
                const RinexObservation& w = *want[k];
                EXPECT_EQ(g.satellite, w.satellite);
                EXPECT_EQ(g.time.week, w.time.week);
                EXPECT_EQ(bitsOf(g.time.tow), bitsOf(w.time.tow));
                EXPECT_EQ(g.receiver_id, w.receiver_id);
                ASSERT_EQ(g.measurements.vals.size(), w.measurements.vals.size());
                for (std::size_t j = 0; j < g.measurements.vals.size(); ++j) {
                    EXPECT_EQ(bitsOf(g.measurements.vals[j]), bitsOf(w.measurements.vals[j]));
                    EXPECT_EQ(bitsOf(g.variances.vals[j]), bitsOf(w.variances.vals[j]));
                    EXPECT_EQ(g.lli_flags.vals[j], w.lli_flags.vals[j]);
                }
                ++matched;
            }
        }
    }
    // REF1 4 epochs, ROV1 3, ROV2 4 (its extra first epoch is before the schedule), two satellites each.
    EXPECT_EQ(matched, 2 * (4 + 3 + 4));
}
