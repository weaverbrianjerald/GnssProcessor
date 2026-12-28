/**
 * @file test_network_epoch_schedule.cpp
 * @brief The network's epoch schedule (network.epoch_schedule): the union of MultiRinexSync, the keys and their
 *        refusals, and the edge events of a span without the clock datum station.
 *
 *  * NetworkEpochScheduleSync, on small RINEX files: the union equals the reference schedule epoch for epoch when
 *    the reference holds every grid epoch the floor admits; it fills the reference's gap with the other stations'
 *    epochs at the first holder's tag and keeps the reference's tag elsewhere; it honours the floor; the held-out
 *    consumer is matched at each epoch but makes none; an epoch off the grid makes none and is counted; a step not
 *    above twice the tolerance is refused; the report counts the epochs inside the run and names the stations read
 *    outside it, and the schedule is the same whatever the run.
 *  * NetworkEpochScheduleKeys: the default, the parse, the refusals (an unknown value, a floor under 1, the union on
 *    the legacy single-pivot datum), and on the simulator's reference file (the eq34 chain) the knob that keeps the
 *    legacy pivot's epoch skip ("sync_skip") off, the one stage that ends an epoch for want of the datum station.
 *  * NetworkEpochScheduleEdges: the observer writes datum_absent at the first epoch without the datum station and
 *    datum_returned at its return, with the count, and does nothing under the default schedule.
 *
 * The stream aligner without its datum gate is a case of NetworkStreamAlignerTest (test_network_streaming.cpp).
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/EpochSchedule.hpp"
#include "network/state/RunContext.hpp"
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

/// Time of week of 2024-05-08 19:05:00 GPS, the files' origin (a multiple of 30 s).
constexpr double kTow0 = 327900.0;

std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// A RINEX 3.04 file of GPS C1C / L1C at the given seconds from 2024-05-08 19:05:00 (negative: before it), two
/// satellites an epoch, values distinct per station, epoch and satellite.
fs::path writeStation(const fs::path& dir, const std::string& name, const std::vector<double>& seconds, double base) {
    const auto path = dir / (name + "_G_30S_MO.rnx");
    std::ofstream f(path, std::ios::binary);
    f << "     3.04           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n";
    char marker[64];
    std::snprintf(marker, sizeof marker, "%-60s", name.c_str());
    f << marker << "MARKER NAME\n"
      << "G    2 C1C L1C                                              SYS / # / OBS TYPES\n"
         "    30.000                                                  INTERVAL\n"
         "  2024     5     8    19     5    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n";
    int k = 0;
    for (const double s : seconds) {
        const double total  = 300.0 + s;
        const int    minute = static_cast<int>(std::floor(total / 60.0));
        const double sec    = total - 60.0 * minute;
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

/// Seconds of a schedule time from the files' origin.
double sec(const GnssTime& t) { return t.tow - kTow0; }

/// A roster of small files (the first station the reference) and the objects a synchronizer reads.
struct Bed {
    fs::path                       dir;
    BaselineConfig                 bc;
    LogManager                     lm;
    GnssConfig                     cfg;
    std::unique_ptr<ProductParser> pp;
    bool                           loaded{ false };

    Bed(const std::string& tag, const std::vector<std::pair<std::string, std::vector<double>>>& stations) {
        dir = gnss_test::tempDir() / ("gnss_epoch_schedule_" + tag);
        fs::create_directories(dir);
        for (std::size_t i = 0; i < stations.size(); ++i) {
            StationConfig sc;
            sc.name       = stations[i].first;
            sc.rinex_path = writeStation(dir, sc.name, stations[i].second, 20000000.0 + 1.0e6 * static_cast<double>(i));
            if (i == 0) bc.reference = sc;
            else        bc.rovers.push_back(sc);
        }
        const auto jpath = dir / "base.json";
        {
            std::string ref = bc.reference.rinex_path.string();
            for (char& c : ref) if (c == '\\') c = '/';
            std::ofstream j(jpath);
            j << "{ \"processing\": { \"mode\": \"ppp\" }, \"files\": { \"observation_path\": \"" << ref << "\" } }\n";
        }
        loaded = cfg.loadFromJson(jpath, lm);
        pp = std::make_unique<ProductParser>(cfg, lm);
    }

    /// A synchronizer of the roster under @p schedule, loaded and synchronized; @p ok is the outcome.  Each file is
    /// read for @p window_s seconds from its first epoch (0: whole).
    std::unique_ptr<MultiRinexSync> sync(const SyncSchedule& schedule, bool& ok, double window_s = 0.0) {
        auto s = std::make_unique<MultiRinexSync>(cfg, bc, lm, *pp);
        s->setSchedule(schedule);
        s->setParseWindowSeconds(window_s);
        ok = s->load() && s->synchronize();
        return s;
    }
};

SyncSchedule unionOf(int floor, std::set<std::string> not_keys = {}) {
    SyncSchedule s;
    s.union_of_stations = true;
    s.min_stations      = floor;
    s.not_keys          = std::move(not_keys);
    return s;
}

/// The station names of an epoch, in order.
std::string namesOf(const SyncedEpoch& se) {
    std::string out;
    for (const auto& [name, obs] : se.by_station) out += (out.empty() ? "" : " ") + name;
    return out;
}

}  // namespace

// ---------------------------------------------------------------- the union of the synchronizer

TEST(NetworkEpochScheduleSync, TheUnionEqualsTheReferenceScheduleWhenTheReferenceHoldsEveryAdmittedEpoch) {
    // ROV2's extra epoch before the reference's first is held by one station only: under the floor of 2, so it is not
    // scheduled, and it lies before the run.
    Bed bed("equal", {{"REF1", {0.0, 30.0, 60.0, 90.0}},
                      {"ROV1", {0.0, 30.0, 90.0}},
                      {"ROV2", {-30.0, 0.004, 30.004, 60.004, 90.004}}});
    ASSERT_TRUE(bed.loaded);
    bool ok_ref = false, ok_uni = false;
    const auto ref = bed.sync(SyncSchedule{}, ok_ref);
    const auto uni = bed.sync(unionOf(2), ok_uni);
    ASSERT_TRUE(ok_ref);
    ASSERT_TRUE(ok_uni);
    const auto& a = ref->getSyncedEpochs();
    const auto& b = uni->getSyncedEpochs();
    ASSERT_EQ(a.size(), 4u);
    ASSERT_EQ(b.size(), a.size());
    for (std::size_t k = 0; k < a.size(); ++k) {
        EXPECT_EQ(a[k].time.week, b[k].time.week) << k;
        EXPECT_EQ(bitsOf(a[k].time.tow), bitsOf(b[k].time.tow)) << k;
        ASSERT_EQ(namesOf(a[k]), namesOf(b[k])) << k;
        for (const auto& [name, obs] : a[k].by_station) {
            const auto& other = b[k].by_station.at(name);
            ASSERT_EQ(obs.size(), other.size()) << k << ' ' << name;
            for (std::size_t j = 0; j < obs.size(); ++j) {
                EXPECT_EQ(obs[j].satellite, other[j].satellite);
                EXPECT_EQ(bitsOf(obs[j].time.tow), bitsOf(other[j].time.tow));
                ASSERT_EQ(obs[j].measurements.vals.size(), other[j].measurements.vals.size());
                for (std::size_t m = 0; m < obs[j].measurements.vals.size(); ++m)
                    EXPECT_EQ(bitsOf(obs[j].measurements.vals[m]), bitsOf(other[j].measurements.vals[m]));
            }
        }
    }
    const SyncScheduleReport& r = uni->scheduleReport();
    EXPECT_TRUE(r.union_of_stations);
    EXPECT_EQ(r.key_stations, 3u);
    EXPECT_DOUBLE_EQ(r.step_s, 30.0);
    EXPECT_EQ(r.epochs, 4u);
    EXPECT_EQ(r.reference_epochs, 4u);
    EXPECT_EQ(r.without_reference, 0u);
    EXPECT_EQ(r.spans_without_reference, 0u);
    EXPECT_EQ(r.under_floor, 0u);
    EXPECT_EQ(r.off_grid, 0u);
    EXPECT_EQ(r.outsideText(), "read outside the run: ROV2 1 epoch(s)");
    // The reference schedule reports nothing.
    EXPECT_FALSE(ref->scheduleReport().union_of_stations);
    EXPECT_EQ(ref->scheduleReport().epochs, 0u);
}

TEST(NetworkEpochScheduleSync, TheUnionFillsTheReferenceGapAtTheFirstHoldersTagAndKeepsTheReferenceTagElsewhere) {
    Bed bed("gap", {{"REF1", {0.0, 30.0, 120.0, 150.0}},
                    {"ROV1", {0.0, 30.0, 60.004, 90.0, 120.0, 150.0}},
                    {"ROV2", {0.004, 30.004, 60.0, 90.004, 120.0, 150.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok = false;
    const auto uni = bed.sync(unionOf(2), ok);
    ASSERT_TRUE(ok);
    const auto& e = uni->getSyncedEpochs();
    ASSERT_EQ(e.size(), 6u);
    const double want[] = {0.0, 30.0, 60.004, 90.0, 120.0, 150.0};
    for (std::size_t k = 0; k < 6; ++k) EXPECT_NEAR(sec(e[k].time), want[k], 1.0e-4) << k;
    // The reference's epochs carry its tag; ROV2's 4 ms late epochs are matched there as before.
    EXPECT_EQ(namesOf(e[0]), "REF1 ROV1 ROV2");
    EXPECT_EQ(bitsOf(e[0].time.tow), bitsOf(e[0].by_station.at("REF1").front().time.tow));
    // In the gap: no entry for the reference; the time is ROV1's (first in name order), ROV2 matched to it.
    for (std::size_t k : {2u, 3u}) {
        EXPECT_EQ(namesOf(e[k]), "ROV1 ROV2") << k;
        EXPECT_EQ(bitsOf(e[k].time.tow), bitsOf(e[k].by_station.at("ROV1").front().time.tow)) << k;
        EXPECT_EQ(e[k].by_station.at("ROV2").size(), 2u) << k;
    }
    EXPECT_EQ(namesOf(e[4]), "REF1 ROV1 ROV2");
    const SyncScheduleReport& r = uni->scheduleReport();
    EXPECT_EQ(r.epochs, 6u);
    EXPECT_EQ(r.reference_epochs, 4u);
    EXPECT_EQ(r.without_reference, 2u);
    EXPECT_EQ(r.spans_without_reference, 1u);
    EXPECT_EQ(r.longest_span_epochs, 2u);
    EXPECT_NEAR(sec(r.longest_span_start), 60.004, 1.0e-4);
    EXPECT_EQ(r.under_floor, 0u);
}

TEST(NetworkEpochScheduleSync, TheFloorCountsTheKeyStationsOfAnEpochWithoutTheReference) {
    Bed bed("floor", {{"REF1", {0.0, 30.0, 90.0}}, {"ROV1", {0.0, 30.0, 60.0, 90.0}}, {"ROV2", {0.0, 30.0, 90.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok2 = false, ok1 = false;
    const auto two = bed.sync(unionOf(2), ok2);
    const auto one = bed.sync(unionOf(1), ok1);
    ASSERT_TRUE(ok2);
    ASSERT_TRUE(ok1);
    EXPECT_EQ(two->getSyncedEpochs().size(), 3u);
    EXPECT_EQ(two->scheduleReport().under_floor, 1u);
    EXPECT_EQ(two->scheduleReport().without_reference, 0u);
    ASSERT_EQ(one->getSyncedEpochs().size(), 4u);
    EXPECT_EQ(one->scheduleReport().under_floor, 0u);
    EXPECT_EQ(one->scheduleReport().without_reference, 1u);
    EXPECT_EQ(namesOf(one->getSyncedEpochs()[2]), "ROV1");
    EXPECT_NEAR(sec(one->getSyncedEpochs()[2].time), 60.0, 1.0e-4);
}

TEST(NetworkEpochScheduleSync, TheHeldOutConsumerIsMatchedAtEachEpochButMakesNone) {
    Bed bed("user", {{"REF1", {0.0, 30.0, 90.0}}, {"ROV1", {0.0, 30.0, 60.0, 90.0}}, {"USER", {0.0, 30.0, 60.0, 90.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok_out = false, ok_in = false;
    const auto out = bed.sync(unionOf(2, {"USER"}), ok_out);
    const auto in  = bed.sync(unionOf(2), ok_in);
    ASSERT_TRUE(ok_out);
    ASSERT_TRUE(ok_in);
    // Held out: 60 s has one key station (ROV1), under the floor; the consumer is in every scheduled epoch.
    const auto& e = out->getSyncedEpochs();
    ASSERT_EQ(e.size(), 3u);
    for (const auto& se : e) EXPECT_EQ(namesOf(se), "REF1 ROV1 USER");
    EXPECT_EQ(out->scheduleReport().key_stations, 2u);
    EXPECT_EQ(out->scheduleReport().under_floor, 1u);
    // Counted as a key station, the consumer would make the epoch.
    EXPECT_EQ(in->getSyncedEpochs().size(), 4u);
    EXPECT_EQ(in->scheduleReport().key_stations, 3u);
}

TEST(NetworkEpochScheduleSync, AnEpochOffTheGridMakesNoneAndIsCounted) {
    Bed bed("offgrid", {{"REF1", {0.0, 30.0, 60.0, 90.0}},
                        {"ROV1", {0.0, 30.0, 45.0, 60.0, 90.0}},
                        {"ROV2", {0.0, 30.0, 60.0, 90.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok = false;
    const auto uni = bed.sync(unionOf(1), ok);
    ASSERT_TRUE(ok);
    EXPECT_EQ(uni->getSyncedEpochs().size(), 4u);
    EXPECT_DOUBLE_EQ(uni->scheduleReport().step_s, 30.0);   // ROV1 votes 15 s, the two others 30 s
    EXPECT_EQ(uni->scheduleReport().off_grid, 1u);
    EXPECT_EQ(uni->scheduleReport().without_reference, 0u);
}

TEST(NetworkEpochScheduleSync, TheReportCountsTheRunsEpochsAndNamesTheStationReadPastItsEnd) {
    // A run of 105 s; each file is read for 180 s from its own first epoch, as the network reads them.  LATE begins
    // after the run's end: its epochs are its own alone, so the floor leaves them out, and none is of the run.
    Bed bed("late", {{"REF1", {0.0, 30.0, 90.0, 120.0, 150.0, 180.0, 210.0}},
                     {"LATE", {300.0, 330.0, 360.0, 390.0, 420.0}},
                     {"ROV1", {0.0, 30.0, 60.0, 90.0, 120.0, 150.0, 180.0, 210.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok = false;
    SyncSchedule run = unionOf(2);
    run.run_length_s = 105.0;
    const auto uni = bed.sync(run, ok, 180.0);
    ASSERT_TRUE(ok);
    const SyncScheduleReport& r = uni->scheduleReport();
    EXPECT_EQ(uni->getSyncedEpochs().size(), 6u);   // the reference's, 0 to 180 s: three of them (120 s on) after the run
    EXPECT_EQ(r.epochs, 3u);
    EXPECT_EQ(r.reference_epochs, 3u);
    EXPECT_EQ(r.under_floor, 1u);                   // 60 s, ROV1 alone; not LATE's five
    ASSERT_EQ(r.outside.size(), 1u);
    EXPECT_EQ(r.outside[0].first, "LATE");
    EXPECT_EQ(r.outside[0].second, 5u);
    EXPECT_EQ(networkEpochScheduleLine(r, "REF1", 2),
              "Network: EPOCH SCHEDULE union (network.epoch_schedule): 3 producer station(s) on a 30 s grid, 3 epoch(s) in "
              "the run: 3 of the clock datum station REF1, 0 without it in 0 span(s); 1 grid epoch(s) under the floor of 2 "
              "station(s); 0 station epoch(s) off the grid; read outside the run: LATE 5 epoch(s)");
}

TEST(NetworkEpochScheduleSync, TwoLateStationsAddEpochsAfterTheRunAndTheReportLeavesThemOut) {
    Bed bed("late2", {{"REF1", {0.0, 30.0, 60.0, 90.0, 120.0}},
                      {"LAT1", {300.0, 330.0, 345.0, 360.0}},
                      {"LAT2", {300.0, 330.0, 360.0}},
                      {"ROV1", {0.0, 30.0, 60.0, 90.0, 120.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok_run = false, ok_all = false;
    SyncSchedule run = unionOf(2);
    run.run_length_s = 45.0;
    const auto uni = bed.sync(run, ok_run, 120.0);   // a run of 0 and 30 s
    const auto all = bed.sync(unionOf(2), ok_all, 120.0);
    ASSERT_TRUE(ok_run);
    ASSERT_TRUE(ok_all);
    // The schedule is the same with and without the run: the two stations' shared epochs are in it.
    ASSERT_EQ(uni->getSyncedEpochs().size(), 8u);
    ASSERT_EQ(all->getSyncedEpochs().size(), 8u);
    for (std::size_t k = 0; k < 8; ++k) {
        EXPECT_EQ(bitsOf(uni->getSyncedEpochs()[k].time.tow), bitsOf(all->getSyncedEpochs()[k].time.tow)) << k;
        EXPECT_EQ(namesOf(uni->getSyncedEpochs()[k]), namesOf(all->getSyncedEpochs()[k])) << k;
    }
    // Without a run the report counts them; with it neither they nor their span, nor LAT1's epoch off the grid.
    EXPECT_EQ(all->scheduleReport().epochs, 8u);
    EXPECT_EQ(all->scheduleReport().without_reference, 3u);
    EXPECT_EQ(all->scheduleReport().spans_without_reference, 1u);
    EXPECT_EQ(all->scheduleReport().off_grid, 1u);
    const SyncScheduleReport& r = uni->scheduleReport();
    EXPECT_EQ(r.epochs, 2u);
    EXPECT_EQ(r.reference_epochs, 2u);
    EXPECT_EQ(r.without_reference, 0u);
    EXPECT_EQ(r.spans_without_reference, 0u);
    EXPECT_EQ(r.longest_span_epochs, 0u);
    EXPECT_EQ(r.off_grid, 0u);
    EXPECT_EQ(r.outsideText(), "read outside the run: LAT1 4 epoch(s), LAT2 3 epoch(s)");
}

TEST(NetworkEpochScheduleSync, TheRunOfTheReportBeginsAtTheStartOffsetAndAnEarlyFileIsNamed) {
    // EARL alone begins 90 s before the schedule's first epoch.  Offset 45 s: the run begins at 60 s, for 45 s, in
    // which the reference lacks 90 s.  Read for 165 s from its own first epoch, EARL ends at 60 s.
    Bed bed("early", {{"REF1", {0.0, 30.0, 60.0, 120.0, 150.0}},
                      {"EARL", {-90.0, -60.0, -30.0, 0.0, 30.0, 60.0, 90.0, 120.0, 150.0}},
                      {"ROV1", {0.0, 30.0, 60.0, 90.0, 120.0, 150.0}},
                      {"ROV2", {0.0, 30.0, 60.0, 90.0, 120.0, 150.0}}});
    ASSERT_TRUE(bed.loaded);
    bool ok = false;
    SyncSchedule run = unionOf(2);
    run.run_offset_s = 45.0;
    run.run_length_s = 45.0;
    const auto uni = bed.sync(run, ok, 165.0);
    ASSERT_TRUE(ok);
    const SyncScheduleReport& r = uni->scheduleReport();
    ASSERT_EQ(uni->getSyncedEpochs().size(), 6u);
    EXPECT_EQ(namesOf(uni->getSyncedEpochs()[2]), "EARL REF1 ROV1 ROV2");   // 60 s
    EXPECT_EQ(namesOf(uni->getSyncedEpochs()[3]), "ROV1 ROV2");             // 90 s
    EXPECT_EQ(r.epochs, 2u);
    EXPECT_EQ(r.reference_epochs, 1u);
    EXPECT_EQ(r.without_reference, 1u);
    EXPECT_EQ(r.spans_without_reference, 1u);
    EXPECT_EQ(r.longest_span_epochs, 1u);
    EXPECT_NEAR(sec(r.longest_span_start), 90.0, 1.0e-4);
    EXPECT_EQ(r.under_floor, 0u);                   // EARL's three alone lie before the run
    EXPECT_EQ(r.outsideText(), "read outside the run: EARL 3 epoch(s)");
}

TEST(NetworkEpochScheduleSync, AStepNotAboveTwiceTheToleranceIsRefused) {
    Bed bed("tol", {{"REF1", {0.0, 30.0, 60.0}}, {"ROV1", {0.0, 30.0, 60.0}}});
    ASSERT_TRUE(bed.loaded);
    bed.bc.epoch_sync_tolerance_s = 15.0;
    bool ok_uni = true, ok_ref = false;
    (void)bed.sync(unionOf(2), ok_uni);
    (void)bed.sync(SyncSchedule{}, ok_ref);
    EXPECT_FALSE(ok_uni);
    EXPECT_TRUE(ok_ref);
}

// ---------------------------------------------------------------- the keys

namespace {

std::string networkConfig(const std::string& network_extra) {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                       "signal_priorities": {"GPS": "WC"}},
        "network": {"clock_datum_station": "AAAA")") + network_extra + R"(,
                    "stations": [{"name": "AAAA", "position_ecef": [6378137.0, 0.0, 0.0]},
                                 {"name": "BBBB", "position_ecef": [0.0, 6378137.0, 0.0]}]}
    })";
}

bool loadInto(const std::string& tag, const std::string& body, GnssConfig& cfg) {
    const fs::path p = gnss_test::tempDir() / ("gnss_epoch_schedule_cfg_" + tag + ".json");
    { std::ofstream f(p); f << body; }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

TEST(NetworkEpochScheduleKeys, TheDefaultIsTheDatumStationsScheduleAndTheUnionParsesWithItsFloor) {
    GnssConfig off;
    ASSERT_TRUE(loadInto("off", networkConfig(""), off));
    EXPECT_EQ(off.getNetworkConfig().epoch_schedule, NetworkEpochSchedule::DatumStation);
    EXPECT_EQ(off.getNetworkConfig().epoch_schedule_min_stations, 2);

    GnssConfig on;
    ASSERT_TRUE(loadInto("on", networkConfig(R"(, "phase_datum_prioritized": true, "epoch_schedule": "union",
                                               "epoch_schedule_min_stations": 3)"), on));
    EXPECT_EQ(on.getNetworkConfig().epoch_schedule, NetworkEpochSchedule::Union);
    EXPECT_EQ(on.getNetworkConfig().epoch_schedule_min_stations, 3);
}

TEST(NetworkEpochScheduleKeys, RefusesAnUnknownScheduleAFloorUnderOneAndTheUnionOnTheLegacyPivot) {
    GnssConfig unknown, floor0, legacy;
    EXPECT_FALSE(loadInto("unknown", networkConfig(R"(, "phase_datum_prioritized": true, "epoch_schedule": "all")"),
                          unknown));
    EXPECT_FALSE(loadInto("floor0", networkConfig(R"(, "phase_datum_prioritized": true, "epoch_schedule": "union",
                                                   "epoch_schedule_min_stations": 0)"), floor0));
    EXPECT_FALSE(loadInto("legacy", networkConfig(R"(, "epoch_schedule": "union")"), legacy));
}

TEST(NetworkEpochScheduleKeys, UnderTheChainTheLegacyPivotSkipIsOff) {
    // The simulator's reference file arms the eq34 chain; with the union it loads, and the knob that gates the one
    // stage that skips an epoch without the datum station (networkPassAHead_, "sync_skip") resolves to the
    // prioritized path.
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    j["network"]["epoch_schedule"] = "union";
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("chain", j.dump(2), cfg));
    ASSERT_TRUE(cfg.networkPhaseDatumEq34());
    EXPECT_EQ(cfg.getNetworkConfig().epoch_schedule, NetworkEpochSchedule::Union);
    auto fx = std::make_unique<NetworkTestRun>(cfg);
    EXPECT_TRUE(fx->ctx().knobs.phase_datum_prioritized);
}

// ---------------------------------------------------------------- the edge events

namespace {

/// The events trace's rows of tier SCHEDULE: "event,station,statistic".
std::vector<std::string> scheduleRows(const fs::path& path) {
    std::vector<std::string> out;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        std::vector<std::string> c;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) c.push_back(cell);
        if (c.size() > 6 && c[2] == "SCHEDULE") out.push_back(c[3] + "," + c[5] + "," + c[6]);
    }
    return out;
}

/// Runs the observer over epochs at 30 s whose datum station is present (one record) where @p present says; where
/// it is not, the epoch has no entry for it, or with @p empty_entry an entry with no records.
std::vector<std::string> runEdges(const GnssConfig& cfg, const std::vector<bool>& present, const std::string& tag,
                                  EpochScheduleCounters& counters_out, bool empty_entry = false) {
    const fs::path dir = gnss_test::tempDir() / ("gnss_epoch_schedule_edges_" + tag);
    fs::create_directories(dir);
    auto fx = std::make_unique<NetworkTestRun>(cfg);
    fx->traces().events_trace.open(dir / "events.csv");
    for (std::size_t k = 0; k < present.size(); ++k) {
        fx->newEpoch(GnssTime{2313, 259200.0 + 30.0 * static_cast<double>(k)});
        fx->se().by_station["BBBB"] = {};
        if (present[k]) fx->se().by_station["AAAA"].emplace_back();
        else if (empty_entry) fx->se().by_station["AAAA"] = {};
        networkEpochScheduleEdges(fx->run(), fx->ep());
    }
    fx->traces().events_trace.close();
    counters_out = fx->ctx().counters;
    return scheduleRows(dir / "events.csv");
}

}  // namespace

TEST(NetworkEpochScheduleEdges, BothEdgesOfEachSpanAreEventsAndCounted) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("edges", networkConfig(R"(, "phase_datum_prioritized": true, "epoch_schedule": "union")"),
                         cfg));
    EpochScheduleCounters c;
    const auto rows = runEdges(cfg, {true, false, false, false, true, true, false, true}, "on", c);
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[0], "datum_absent,AAAA,");
    EXPECT_EQ(rows[1], "datum_returned,AAAA,3.000000");
    EXPECT_EQ(rows[2], "datum_absent,AAAA,");
    EXPECT_EQ(rows[3], "datum_returned,AAAA,1.000000");
    EXPECT_EQ(c.sched_datum_absent_epochs, 4);
    EXPECT_EQ(c.sched_datum_absent_spans, 2);
    EXPECT_EQ(c.sched_datum_absent_longest, 3);
    EXPECT_EQ(c.sched_datum_returned, 2);
    EXPECT_EQ(c.sched_datum_absent_streak, 0);

    // A span open at the end stays open, and an absent first epoch opens one.
    EpochScheduleCounters open;
    const auto rows_open = runEdges(cfg, {false, true, false, false}, "open", open);
    ASSERT_EQ(rows_open.size(), 3u);
    EXPECT_EQ(open.sched_datum_absent_spans, 2);
    EXPECT_EQ(open.sched_datum_returned, 1);
    EXPECT_EQ(open.sched_datum_absent_streak, 2);
}

TEST(NetworkEpochScheduleEdges, AnEntryOfTheDatumStationWithNoRecordsIsAnAbsence) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("edges_empty", networkConfig(R"(, "phase_datum_prioritized": true, "epoch_schedule": "union")"),
                         cfg));
    EpochScheduleCounters c;
    const auto rows = runEdges(cfg, {true, false, false, true}, "empty", c, true);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0], "datum_absent,AAAA,");
    EXPECT_EQ(rows[1], "datum_returned,AAAA,2.000000");
    EXPECT_EQ(c.sched_datum_absent_epochs, 2);
    EXPECT_EQ(c.sched_datum_returned, 1);
}

TEST(NetworkEpochScheduleEdges, TheDefaultScheduleWritesNothing) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("edges_off", networkConfig(R"(, "phase_datum_prioritized": true)"), cfg));
    EpochScheduleCounters c;
    const auto rows = runEdges(cfg, {true, false, false, true}, "off", c);
    EXPECT_TRUE(rows.empty());
    EXPECT_EQ(c.sched_datum_absent_epochs, 0);
    EXPECT_EQ(c.sched_datum_absent_spans, 0);
}
