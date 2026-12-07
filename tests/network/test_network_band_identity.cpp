/**
 * @file test_network_band_identity.cpp
 * @brief The check of a station's band identity: a constellation whose second band carries another band's measurements
 *        leaves the network at that station, with everything the station carries for it, and returns once it reads
 *        sound again.
 *
 *   1. the judgement of one line of sight (pure): the ratio of two Dopplers against the ratio of two frequencies, and
 *      what is not judged;
 *   2. the runs of failing and clean epochs (pure): when a constellation is parked and when it returns, in seconds;
 *   3. the seam: off it returns the caller's own epoch; as an instrument it withholds nothing; with the response the
 *      constellation leaves whole and the others stay; the time reference takes the station with it; the return;
 *   4. the parking edge: what is erased, what is kept, and the held integers;
 *   5. the run-end report.
 *
 * Suites: BandIdentityResidual, BandIdentityStep, BandIdentitySeam, BandIdentityPark (one file owns all four).
 */
#include <gtest/gtest.h>

#include "config/BandIdentityConfig.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "network/ar/RingFix.hpp"
#include "network/assembly/BandIdentity.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/runend/Teardown.hpp"
#include "network/solve/StationEntry.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

// The bands' frequencies as multiples of 10.23 MHz.
constexpr double kL1 = 154.0, kL2 = 120.0, kE5a = 115.0, kE6 = 125.0;

/// A record with the Doppler of two signals.
RinexObservation dopplers(const std::string& sat, System sys, const std::string& d1, double v1, const std::string& d2,
                          double v2) {
    RinexObservation o;
    o.satellite = sat;
    o.system = sys;
    o.measurements[d1] = v1;
    o.measurements[d2] = v2;
    return o;
}

/// A Galileo record whose E5a columns hold E5a, or E6 when @p wrong.
RinexObservation galileo(const std::string& sat, bool wrong = false, double d1 = -1500.0) {
    return dopplers(sat, System::Galileo, "D1C", d1, "D5Q", d1 * (wrong ? kE6 : kE5a) / kL1);
}

/// A GPS record whose L2 columns hold L2, or another band when @p wrong.
RinexObservation gps(const std::string& sat, bool wrong = false, double d1 = 1800.0) {
    return dopplers(sat, System::GPS, "D1C", d1, "D2W", d1 * (wrong ? kE5a : kL2) / kL1);
}

}  // namespace

// ---------------------------------------------------------------------------
// 1. One line of sight
// ---------------------------------------------------------------------------

TEST(BandIdentityResidual, ASoundPairOfBandsReadsZero) {
    const auto g = bandIdentityResidual(gps("G05"), "L1C", "L2W", 300.0);
    const auto e = bandIdentityResidual(galileo("E11"), "L1C", "L5Q", 300.0);
    ASSERT_TRUE(g.has_value());
    ASSERT_TRUE(e.has_value());
    EXPECT_NEAR(*g, 0.0, 1e-9);
    EXPECT_NEAR(*e, 0.0, 1e-9);
}

TEST(BandIdentityResidual, E6InTheE5aColumnsReadsTheDifferenceOfTheRatios) {
    const auto r = bandIdentityResidual(galileo("E11", true), "L1C", "L5Q", 300.0);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, (kE6 - kE5a) / kL1, 1e-6);   // 0.0649: 0.8117 where E5a gives 0.7468
    EXPECT_GT(*r, NetworkBandIdentityConfig{}.doppler_bound);
}

TEST(BandIdentityResidual, TheBoundSeparatesFromBothSides) {
    const double bound = NetworkBandIdentityConfig{}.doppler_bound;
    for (double sign : {-1.0, 1.0})
        for (double f : {0.99, 1.01}) {
            const double d1 = -2000.0;
            const auto r = bandIdentityResidual(
                dopplers("E11", System::Galileo, "D1C", d1, "D5Q", d1 * (kE5a / kL1 + sign * f * bound)), "L1C", "L5Q", 300.0);
            ASSERT_TRUE(r.has_value());
            EXPECT_EQ(std::abs(*r) > bound, f > 1.0) << sign << " " << f;
        }
}

TEST(BandIdentityResidual, AMissingZeroOrSmallDopplerIsNotJudged) {
    RinexObservation one = galileo("E11", true);
    one.measurements["D5Q"] = 0.0;   // a file that writes zeros
    EXPECT_FALSE(bandIdentityResidual(one, "L1C", "L5Q", 300.0));
    EXPECT_FALSE(bandIdentityResidual(galileo("E11", true), "L1C", "L7Q", 300.0)) << "no Doppler on that signal";
    EXPECT_FALSE(bandIdentityResidual(galileo("E11", true), "L1X", "L5Q", 300.0)) << "no Doppler on the reference";
    EXPECT_FALSE(bandIdentityResidual(galileo("E11", true, 299.0), "L1C", "L5Q", 300.0)) << "under the floor";
    EXPECT_TRUE(bandIdentityResidual(galileo("E11", true, -301.0), "L1C", "L5Q", 300.0)) << "the floor is on the size";
    EXPECT_FALSE(bandIdentityResidual(
        dopplers("E11", System::Galileo, "D1C", -1500.0, "D5Q", std::numeric_limits<double>::infinity()), "L1C", "L5Q", 300.0));
    EXPECT_FALSE(bandIdentityResidual(galileo("E11", true), "", "L5Q", 300.0));
}

// ---------------------------------------------------------------------------
// 2. The runs of failing and clean epochs
// ---------------------------------------------------------------------------

namespace {

NetworkBandIdentityConfig parking() {
    NetworkBandIdentityConfig c;
    c.response = BandIdentityResponse::Park;
    return c;
}

/// Steps @p n epochs of @p dt seconds and returns the time of the first edge, relative to the first of them (-1: none).
double firstEdge(net::BandIdentityMemo& m, int judged, int failed, double t0, int n, double dt,
                 const NetworkBandIdentityConfig& cfg) {
    for (int k = 0; k < n; ++k)
        if (bandIdentityStep(m, judged, failed, t0 + k * dt, cfg) != BandIdentityEdge::None) return k * dt;
    return -1.0;
}

}  // namespace

TEST(BandIdentityStep, TheParkComesWhenTheFailingRunIsNinetySecondsOldAtEveryRate) {
    for (double dt : {1.0, 30.0}) {
        net::BandIdentityMemo m;
        EXPECT_DOUBLE_EQ(firstEdge(m, 6, 1, 1000.0, 200, dt, parking()), 90.0) << dt;
        EXPECT_DOUBLE_EQ(m.parked_from_s, 1090.0);
        EXPECT_DOUBLE_EQ(m.fail_from_s, 1000.0);
    }
}

TEST(BandIdentityStep, AJudgedEpochWithoutAFailureBreaksTheFailingRun) {
    net::BandIdentityMemo m;
    EXPECT_LT(firstEdge(m, 6, 1, 1000.0, 3, 30.0, parking()), 0.0);   // 60 s of failing epochs
    EXPECT_EQ(m.fail_epochs, 3);
    EXPECT_EQ(bandIdentityStep(m, 1, 0, 1090.0, parking()), BandIdentityEdge::None);   // one satellite judged, sound
    EXPECT_EQ(m.fail_epochs, 0);
    EXPECT_LT(firstEdge(m, 6, 1, 1120.0, 3, 30.0, parking()), 0.0);
}

TEST(BandIdentityStep, AnEpochWithNothingJudgedNeitherExtendsNorBreaksTheFailingRun) {
    net::BandIdentityMemo m;
    bandIdentityStep(m, 6, 1, 1000.0, parking());
    for (double t : {1030.0, 1060.0, 1090.0, 1120.0})
        EXPECT_EQ(bandIdentityStep(m, 0, 0, t, parking()), BandIdentityEdge::None) << "only a failing epoch parks";
    EXPECT_EQ(m.fail_epochs, 1);
    EXPECT_EQ(bandIdentityStep(m, 6, 1, 1150.0, parking()), BandIdentityEdge::Park);
}

TEST(BandIdentityStep, WithoutTheResponseNothingIsParked) {
    NetworkBandIdentityConfig c;
    c.trace = true;
    net::BandIdentityMemo m;
    EXPECT_LT(firstEdge(m, 6, 6, 1000.0, 100, 30.0, c), 0.0);
    EXPECT_EQ(m.fail_epochs, 100);
    EXPECT_LT(m.parked_from_s, 0.0);
}

TEST(BandIdentityStep, TheReturnComesSixHundredSecondsAfterTheFirstCleanEpoch) {
    for (double dt : {1.0, 30.0}) {
        net::BandIdentityMemo m;
        m.parked_from_s = 500.0;
        EXPECT_DOUBLE_EQ(firstEdge(m, 3, 0, 1000.0, 1000, dt, parking()), 600.0) << dt;
        EXPECT_LT(m.parked_from_s, 0.0);
    }
}

TEST(BandIdentityStep, AFailureOrTooFewJudgedStartsTheCleanRunAgain) {
    const struct { int judged, failed; } breaks[] = {{6, 1}, {2, 0}, {0, 0}};
    for (const auto& b : breaks) {
        net::BandIdentityMemo m;
        m.parked_from_s = 500.0;
        EXPECT_LT(firstEdge(m, 3, 0, 1000.0, 20, 30.0, parking()), 0.0);   // 570 s clean
        EXPECT_EQ(bandIdentityStep(m, b.judged, b.failed, 1600.0, parking()), BandIdentityEdge::None);
        EXPECT_DOUBLE_EQ(firstEdge(m, 3, 0, 1630.0, 100, 30.0, parking()), 600.0) << b.judged << " " << b.failed;
    }
}

TEST(BandIdentityStep, AParkedConstellationParksOnlyOnce) {
    net::BandIdentityMemo m;
    EXPECT_DOUBLE_EQ(firstEdge(m, 6, 1, 1000.0, 10, 30.0, parking()), 90.0);
    EXPECT_LT(firstEdge(m, 6, 1, 1120.0, 100, 30.0, parking()), 0.0);
    EXPECT_DOUBLE_EQ(m.parked_from_s, 1090.0);
}

// ---------------------------------------------------------------------------
// 3. The seam
// ---------------------------------------------------------------------------

namespace {

const char* kPark = "    \"trace_events\": true,\n    \"band_identity\": { \"trace\": true, \"response\": \"park\" },\n";
const char* kTrace = "    \"trace_events\": true,\n    \"band_identity\": { \"trace\": true },\n";
const char* kOff = "    \"trace_events\": true,\n";

/// Two stations whose models have chosen GPS L1C and L2W and Galileo L1C and L5Q, the event trace open.
struct Rig {
    TestSupport::LoadedConfig        loaded;
    LogManager                       lm;
    std::unique_ptr<ProductParser>   pp;
    std::unique_ptr<RinexParser>     rp;
    fs::path                         trace_dir;
    std::ostringstream               text;
    std::shared_ptr<spdlog::logger>  log;
    std::unique_ptr<NetworkTestRun>  fx;
    SyncedEpoch                      in, scratch;   // the epoch handed in, and the caller's buffer
    double                           tow{259200.0};

    explicit Rig(const std::string& tag, const std::string& extra, bool with_models = true)
        : loaded(TestSupport::loadNetworkConfigCapturing("bid_" + tag, extra)) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const GnssConfig& cfg = loaded.config;
        log = std::make_shared<spdlog::logger>("bid_" + tag, std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        trace_dir = gnss_test::tempDir() / ("bid_" + tag);
        fs::create_directories(trace_dir);
        fx = std::make_unique<NetworkTestRun>(cfg, log, trace_dir);
        fx->traces().openAll(cfg, cfg.getNetworkConfig(), cfg.getGlobalVtecShConfig(), /*sh_model=*/nullptr,
                             /*cl_trace_armed=*/false, log);
        pp = std::make_unique<ProductParser>(cfg, lm);
        rp = std::make_unique<RinexParser>(cfg, lm, *pp);
        auto& st = fx->setup().stations;
        st.resize(2);
        st[0].name = "AAAA";
        st[1].name = "BBBB";
        if (!with_models) return;
        for (NetStation& s : st) {
            s.model = std::make_unique<PppModel>(cfg, *pp, lm, *rp);
            EXPECT_EQ(s.model->restoreCanonicalSignals({{"GPS", "L1", 'L', "L1C"}, {"GPS", "L2", 'L', "L2W"},
                                                        {"Galileo", "E1", 'L', "L1C"}, {"Galileo", "E5a", 'L', "L5Q"}}),
                      4u);
        }
    }

    /// One epoch 30 s after the last: AAAA with four GPS and four Galileo satellites, of which the first
    /// @p gps_bad and @p gal_bad fail; BBBB with the same satellites, sound.
    const SyncedEpoch& step(int gal_bad, int gps_bad = 0) {
        in = SyncedEpoch{};
        in.time = GnssTime{2313, tow};
        tow += 30.0;
        for (int k = 0; k < 4; ++k) {
            const std::string n = std::to_string(11 + k);
            in.by_station["AAAA"].push_back(gps("G" + n, k < gps_bad));
            in.by_station["AAAA"].push_back(galileo("E" + n, k < gal_bad));
            in.by_station["BBBB"].push_back(gps("G" + n));
            in.by_station["BBBB"].push_back(galileo("E" + n));
        }
        return networkBandIdentity(fx->run(), in, scratch);
    }

    bool parked(System sys, int station = 0) {
        const auto& rows = fx->ctx().entities.stations;
        const auto it = rows.find(StationId{station});
        if (it == rows.end()) return false;
        const auto mit = it->second.band_identity.find(sys);
        return mit != it->second.band_identity.end() && mit->second.parked_from_s >= 0.0;
    }

    const BandIdentityTally& tally(System sys, int station = 0) { return fx->ctx().counters.bid.at({station, sys}); }

    /// The rows of the event trace whose text holds every one of @p parts.
    int events(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(trace_dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }

    std::string runEnd() {
        NetworkRun& run = fx->run();
        const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
        const NetworkRunEndView view{fx->ctx(), fx->config(), log, fx->traces(), fx->setup(), inputs, /*loop_ms=*/0.0};
        EXPECT_EQ(networkBandIdentityRunEnd(view), 0);
        log->flush();
        return text.str();
    }
};

/// The satellites of a station whose id starts with @p letter.
int count(const SyncedEpoch& se, const std::string& station, char letter) {
    const auto it = se.by_station.find(station);
    if (it == se.by_station.end()) return 0;
    int n = 0;
    for (const RinexObservation& o : it->second) n += o.satellite[0] == letter ? 1 : 0;
    return n;
}

}  // namespace

TEST(BandIdentitySeam, OffItReturnsTheCallersEpochAndKeepsNothing) {
    Rig r("off", kOff);
    for (int k = 0; k < 10; ++k) EXPECT_EQ(&r.step(4, 4), &r.in);
    EXPECT_TRUE(r.fx->ctx().counters.bid.empty());
    EXPECT_TRUE(r.fx->ctx().entities.stations.empty());
    EXPECT_TRUE(r.runEnd().empty());
    EXPECT_EQ(r.events({"band_identity"}), 0);
}

TEST(BandIdentitySeam, AsAnInstrumentItWithholdsNothingAndNamesTheSatellites) {
    Rig r("trace", kTrace);
    for (int k = 0; k < 10; ++k) EXPECT_EQ(&r.step(2), &r.in);
    EXPECT_EQ(&r.step(1), &r.in);   // one of the two reads sound again
    EXPECT_FALSE(r.parked(System::Galileo));
    EXPECT_EQ(r.tally(System::Galileo).los_failed, 21);
    EXPECT_EQ(r.tally(System::Galileo).sats_failed, (std::set<std::string>{"E11", "E12"}));
    EXPECT_DOUBLE_EQ(r.tally(System::Galileo).longest_fail_s, 300.0);
    EXPECT_EQ(r.tally(System::Galileo).longest_fail_epochs, 11);
    EXPECT_EQ(r.tally(System::GPS).los_failed, 0);
    EXPECT_EQ(r.tally(System::Galileo, 1).los_failed, 0);
    EXPECT_EQ(r.events({"band_identity_fail", "AAAA"}), 2) << "one row where a satellite starts failing";
    EXPECT_EQ(r.events({"band_identity_pass", "AAAA", "E12"}), 1);
    EXPECT_EQ(r.events({"BBBB"}), 0);
}

TEST(BandIdentitySeam, ASoundConstellationOwnsNoMemory) {
    Rig r("sound", kPark);
    for (int k = 0; k < 10; ++k) EXPECT_EQ(&r.step(0), &r.in);
    EXPECT_TRUE(r.fx->ctx().entities.stations.empty());
    EXPECT_EQ(r.tally(System::Galileo).los_judged, 40);
}

TEST(BandIdentitySeam, OneFailingSatelliteParksTheWholeConstellationAndNothingElse) {
    Rig r("park", kPark);
    for (int k = 0; k < 3; ++k) EXPECT_EQ(&r.step(1), &r.in);   // 0, 30 and 60 s into the fault
    const SyncedEpoch& out = r.step(1);                         // 90 s
    EXPECT_EQ(&out, &r.scratch);
    EXPECT_TRUE(r.parked(System::Galileo));
    EXPECT_EQ(count(out, "AAAA", 'E'), 0) << "its sound satellites leave too";
    EXPECT_EQ(count(out, "AAAA", 'G'), 4);
    EXPECT_EQ(count(out, "BBBB", 'E'), 4);
    EXPECT_EQ(count(r.in, "AAAA", 'E'), 4) << "the caller's epoch is never changed";
    EXPECT_EQ(r.tally(System::Galileo).parks, 1);
    EXPECT_EQ(r.tally(System::Galileo).records_withheld, 4);
    EXPECT_EQ(r.events({"band_identity_park", "AAAA", "cons=Galileo;whole_station=0", "fail_s=90;fail_epochs=4"}), 1);
}

TEST(BandIdentitySeam, AParkedConstellationWritesNoSatelliteRows) {
    Rig r("quiet", kPark);
    for (int k = 0; k < 4; ++k) r.step(1);
    for (int k = 0; k < 20; ++k) r.step(k % 4);   // satellites change between sound and failing
    EXPECT_EQ(r.events({"band_identity_fail"}), 1);
    EXPECT_EQ(r.events({"band_identity_pass"}), 0);
}

TEST(BandIdentitySeam, AFailingTimeReferenceParksTheWholeStation) {
    Rig r("gps", kPark);
    for (int k = 0; k < 3; ++k) r.step(0, 2);
    const SyncedEpoch& out = r.step(0, 2);
    EXPECT_TRUE(r.parked(System::GPS));
    EXPECT_EQ(out.by_station.count("AAAA"), 0u) << "as if the station had no data";
    EXPECT_EQ(count(out, "BBBB", 'G'), 4);
    EXPECT_FALSE(r.parked(System::Galileo));
    EXPECT_EQ(r.tally(System::Galileo).epochs_parked, 1);
    EXPECT_EQ(r.events({"band_identity_park", "AAAA", "cons=GPS;whole_station=1"}), 1);
}

TEST(BandIdentitySeam, TheReturnAdmitsTheConstellationInItsOwnEpoch) {
    Rig r("return", kPark);
    for (int k = 0; k < 10; ++k) r.step(1);   // the fault: five minutes at 30 s
    ASSERT_TRUE(r.parked(System::Galileo));
    for (int k = 0; k < 20; ++k) EXPECT_EQ(count(r.step(0), "AAAA", 'E'), 0) << k;   // 0 to 570 s of clean epochs
    EXPECT_EQ(&r.step(0), &r.in);                                                    // 600 s
    EXPECT_FALSE(r.parked(System::Galileo));
    EXPECT_EQ(r.tally(System::Galileo).returns, 1);
    EXPECT_EQ(r.tally(System::Galileo).epochs_parked, 27);
    EXPECT_EQ(r.events({"band_identity_return", "AAAA", "clean_s=600"}), 1);
}

TEST(BandIdentitySeam, AStationWithoutDataKeepsItsPark) {
    Rig r("gap", kPark);
    for (int k = 0; k < 4; ++k) r.step(1);
    ASSERT_TRUE(r.parked(System::Galileo));
    r.in = SyncedEpoch{};
    r.in.time = GnssTime{2313, r.tow};
    for (int k = 0; k < 4; ++k) r.in.by_station["AAAA"].push_back(gps("G1" + std::to_string(k)));
    EXPECT_EQ(&networkBandIdentity(r.fx->run(), r.in, r.scratch), &r.in) << "nothing of it to withhold";
    EXPECT_TRUE(r.parked(System::Galileo));
}

TEST(BandIdentitySeam, AModelThatHasNotChosenItsSignalsIsNotJudged) {
    Rig r("nomodel", kPark, /*with_models=*/false);
    for (int k = 0; k < 10; ++k) EXPECT_EQ(&r.step(4, 4), &r.in);
    EXPECT_EQ(r.tally(System::Galileo).los_judged, 0);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "0 of 2 station(s) judged")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "2 station(s) not judged")) << text;
    EXPECT_FALSE(TestSupport::contains(text, "FAILED")) << text;
}

TEST(BandIdentitySeam, TheRunEndReportNamesTheStationsTheDopplerDoesNotJudge) {
    Rig r("coverage", kTrace);
    for (int k = 0; k < 10; ++k) {   // BBBB: Galileo without Doppler at eight epochs of ten, GPS at five
        r.in = SyncedEpoch{};
        r.in.time = GnssTime{2313, r.tow};
        r.tow += 30.0;
        for (const char* station : {"AAAA", "BBBB"}) {
            RinexObservation g = gps("G11"), e = galileo("E11");
            if (station[0] == 'B' && k < 5) g.measurements["D2W"] = 0.0;
            if (station[0] == 'B' && k < 8) e.measurements["D5Q"] = 0.0;
            r.in.by_station[station] = {g, e};
        }
        networkBandIdentity(r.fx->run(), r.in, r.scratch);
    }
    EXPECT_EQ(r.tally(System::Galileo, 1).epochs_judged, 2);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "Galileo: the Doppler does not judge 1 of 2 station(s): BBBB 20%; NOT COVERED: BBBB."))
        << text;
    EXPECT_TRUE(TestSupport::contains(text, "GPS: the Doppler does not judge 0 of 2 station(s); NOT COVERED: none.")) << text;
}

TEST(BandIdentitySeam, TheRunEndReportNamesTheStationsThatFailedAlone) {
    Rig r("report", kPark);
    for (int k = 0; k < 10; ++k) r.step(1);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "AAAA Galileo FAILED on 10 of 40")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "longest run of failing epochs 270 s (10 epoch(s))")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "AAAA Galileo EDGES: 1 park, 0 return (parked by the Doppler 1, by the third band 0)"))
        << text;
    EXPECT_FALSE(TestSupport::contains(text, "third band,")) << text;
    EXPECT_FALSE(TestSupport::contains(text, "BBBB Galileo FAILED")) << text;
    EXPECT_FALSE(TestSupport::contains(text, "AAAA GPS FAILED")) << text;
}

// ---------------------------------------------------------------------------
// 4. The parking edge
// ---------------------------------------------------------------------------

namespace {

/// Carried values of both stations, for GPS and Galileo, and the stations' own.
void fill(net::NetworkEntities& e) {
    const LocalCarry lc{1.0, 0.01, 100.0};
    for (int s = 0; s < 2; ++s) {
        const StationId sid{s};
        net::put(e.stations, sid, &net::StationState::zwd) = lc;
        for (const char* key : {"", "Galileo", "Galileo_RPB_L5Q", "GPS_RPB_L2W"})
            net::put(e.stations, sid, &net::StationState::signals, std::string(key), &net::StationSignalState::rpb) = lc;
        net::put(e.stations, sid, &net::StationState::signals, std::string(""), &net::StationSignalState::rx_clk) = lc;
        for (const char* key : {"E|L1C", "G|L1C"})
            net::put(e.stations, sid, &net::StationState::signals, std::string(key),
                     &net::StationSignalState::eq34_rx_parent) = std::string(key[0] == 'E' ? "E11" : "G11");
        for (const char* sat : {"E11", "G11"}) {
            net::putLos(e, s, sat, &net::LosState::iono_blk) = lc;
            net::putArcAmb(e, s, std::string(sat) + "_L1C", &net::ArcState::amb) = lc;
            net::putArcAmb(e, s, std::string(sat) + "_L1C", &net::ArcState::eq34_prev_target) = 0.0;
        }
    }
    net::putSig(e, "E11_L1C", &net::SatSignalState::anchor_incumbent) = std::string("AAAA");
}

const LocalCarry* rpb(const net::NetworkEntities& e, int s, const std::string& key) {
    const auto it = e.stations.find(StationId{s});
    if (it == e.stations.end()) return nullptr;
    const auto sit = it->second.signals.find(key);
    return sit == it->second.signals.end() || !sit->second.rpb ? nullptr : &*sit->second.rpb;
}

/// A ring fix that holds a link of Galileo and one of GPS at both stations.
std::unique_ptr<NetworkRingFix> holding() {
    auto rf = std::make_unique<NetworkRingFix>();
    for (int s = 0; s < 2; ++s)
        for (const RingFixLinkId& id : {RingFixLinkId{s, "E11", "L1C", "L5Q"}, RingFixLinkId{s, "G11", "L1C", "L2W"}}) {
            RingFixLink& L = rf->links[id];
            L.held = true;
            L.n1 = 10;
            L.n2 = 7;
        }
    return rf;
}

}  // namespace

TEST(BandIdentityPark, NothingTheStationCarriesForTheConstellationCrossesIt) {
    Rig r("erase", kPark);
    net::NetworkEntities& e = r.fx->ctx().entities;
    fill(e);
    for (int k = 0; k < 3; ++k) r.step(1);
    EXPECT_NE(net::getLos(e.los, 0, "E11", &net::LosState::iono_blk), nullptr) << "kept until the edge";
    r.step(1);
    ASSERT_TRUE(r.parked(System::Galileo));
    // Galileo at the station: gone.
    EXPECT_EQ(rpb(e, 0, "Galileo"), nullptr);
    EXPECT_EQ(rpb(e, 0, "Galileo_RPB_L5Q"), nullptr);
    EXPECT_EQ(net::getLos(e.los, 0, "E11", &net::LosState::iono_blk), nullptr);
    EXPECT_EQ(net::getArcAmb(e.arcs, 0, "E11_L1C", &net::ArcState::amb), nullptr);
    EXPECT_EQ(net::getArcAmb(e.arcs, 0, "E11_L1C", &net::ArcState::eq34_prev_target), nullptr);
    // The station's own and its GPS: kept.
    EXPECT_NE(net::get(e.stations, StationId{0}, &net::StationState::zwd), nullptr);
    EXPECT_NE(rpb(e, 0, ""), nullptr);
    EXPECT_NE(rpb(e, 0, "GPS_RPB_L2W"), nullptr);
    EXPECT_NE(net::getLos(e.los, 0, "G11", &net::LosState::iono_blk), nullptr);
    EXPECT_NE(net::getArcAmb(e.arcs, 0, "G11_L1C", &net::ArcState::amb), nullptr);
    // The other station's Galileo: kept.
    EXPECT_NE(rpb(e, 1, "Galileo_RPB_L5Q"), nullptr);
    EXPECT_NE(net::getLos(e.los, 1, "E11", &net::LosState::iono_blk), nullptr);
    EXPECT_NE(net::getArcAmb(e.arcs, 1, "E11_L1C", &net::ArcState::amb), nullptr);
    // The satellite's parent edge is the next election's to move.
    EXPECT_NE(net::getSig(e.sat_signals, "E11_L1C", &net::SatSignalState::anchor_incumbent), nullptr);
    EXPECT_EQ(r.tally(System::Galileo).carries_erased, 6);   // two receiver biases, the ionosphere, the ambiguity, two chain cells
}

TEST(BandIdentityPark, AParkedStationKeepsNothing) {
    Rig r("erase_all", kPark);
    net::NetworkEntities& e = r.fx->ctx().entities;
    fill(e);
    for (int k = 0; k < 4; ++k) r.step(0, 1);
    ASSERT_TRUE(r.parked(System::GPS));
    EXPECT_EQ(net::get(e.stations, StationId{0}, &net::StationState::zwd), nullptr);
    EXPECT_EQ(rpb(e, 0, ""), nullptr);
    EXPECT_EQ(net::getArcAmb(e.arcs, 0, "E11_L1C", &net::ArcState::amb), nullptr);
    EXPECT_EQ(net::getArcAmb(e.arcs, 0, "G11_L1C", &net::ArcState::amb), nullptr);
    EXPECT_NE(net::getArcAmb(e.arcs, 1, "G11_L1C", &net::ArcState::amb), nullptr);
}

TEST(BandIdentityPark, TheHeldIntegersOfTheConstellationAreReleasedAndForgotten) {
    Rig r("links", kPark);
    r.fx->ctx().carry.ring_fix = holding();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    for (int k = 0; k < 4; ++k) r.step(1);
    ASSERT_TRUE(r.parked(System::Galileo));
    EXPECT_EQ(rf.links.count({0, "E11", "L1C", "L5Q"}), 0u);
    EXPECT_TRUE(rf.links.at({0, "G11", "L1C", "L2W"}).held);
    EXPECT_TRUE(rf.links.at({1, "E11", "L1C", "L5Q"}).held) << "no other station's hold is touched";
    EXPECT_EQ(r.tally(System::Galileo).links_released, 1);
    EXPECT_EQ(r.events({"RINGFIX", "release", "AAAA", "E11", "park=1"}), 1);
}
