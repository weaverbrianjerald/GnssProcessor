/**
 * @file test_satellite_step.cpp
 * @brief The satellites' own between-epoch steps (network/slip/SatelliteStep.hpp): the reading,
 *        the value the slip test pools, the release bar, the PASS A release stage and the loader's three keys.
 *
 * The between-epoch IF phase double difference of satellite s at station i is
 * dd_i(s) = e_s - e_ref(i) + (what is station i's alone) + noise.  The reading gives e_s per satellite; the slip test
 * takes it out and puts the reference's back, so what is left is the station's.
 *
 * Covered:
 *   - a satellite's step is its part, is taken out at every station, and is read about its constellation's median;
 *   - a slip at one station stays in that station's value at its full size;
 *   - a step of a station's own reference that no gate caught stays in every value of that station (the value the
 *     "true" form of the key swallows);
 *   - a satellite that every station has as its reference is read from their shares, and its step is put back;
 *   - a chain the reference gate has moved is not corrected twice, and its reference is still read;
 *   - fewer than five readings read nothing and leave the raw values;
 *   - the release bar: the floor, the satellite's own ordinary step, and the history it is read from;
 *   - the bar of a step that is applied to the clocks: Student's t at one accepted rate, whatever the epoch interval and
 *     the number of pivots; the noise as two estimated variances with their degrees of freedom; a clock with few or no
 *     earlier readings;
 *   - the release stage: the epoch's map, its event row and counters, the first writer kept, off reads nothing;
 *   - where the steps are applied to the clocks it hands every one on, with whether it is large for its clock and
 *     borne out by its stations, and releases nothing without its key;
 *   - the loader: the three values of the slip-test key, the defaults, and what is refused.
 * The driver with this form on real detectors, and the readings that are applied to the clocks, are in
 * test_network_iftd_sat_centre.cpp; the latter through outages in test_clock_step_reading.cpp.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/null_sink.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

/// A deterministic +-3 mm scatter for cell (i, j).
double wobble(int i, int j) {
    static constexpr double w[7] = { 0.0011, -0.0024, 0.0030, -0.0006, 0.0017, -0.0029, 0.0004 };
    return w[(i * 3 + j * 5) % 7];
}

constexpr double kTol = 0.008;   ///< The scatter's reach through a few medians.

/// A pool of @p n_sta stations and the satellites G01..G07.  Station i's reference is @p ref(i).  Each value is built
/// from the satellites' steps @p step (m) as the double difference is, plus @p local of its (station, satellite).
template <class RefOf>
std::vector<IfTdCentreSample> pool(int n_sta, RefOf ref, const std::map<std::string, double>& step,
                                   const std::map<std::pair<int, std::string>, double>& local = {}) {
    const auto at = [](const auto& m, const auto& k) {
        const auto it = m.find(k);
        return it == m.end() ? 0.0 : it->second;
    };
    std::vector<IfTdCentreSample> out;
    for (int i = 0; i < n_sta; ++i) {
        const std::string r = ref(i);
        for (int j = 1; j <= 7; ++j) {
            const std::string sat = "G0" + std::to_string(j);
            if (sat == r) { out.push_back({ i, sat, 0.0, true }); continue; }
            const double v = at(step, sat) - at(step, r) + at(local, std::pair{ i, sat })
                             - at(local, std::pair{ i, r }) + wobble(i, j);
            out.push_back({ i, sat, v, false });
        }
    }
    return out;
}

/// Stations 0 and 1 have G01 as their reference, the others G02, so both have a part of their own.
std::string mixedRef(int i) { return i < 2 ? "G01" : "G02"; }

double leftOf(const SatelliteStepFit& f, const std::vector<IfTdCentreSample>& p, int sta,
              const std::string& sat) {
    for (const auto& s : p)
        if (s.sta == sta && s.sat == sat) return satelliteStepTakenOut(f, s);
    ADD_FAILURE() << "no sample " << sta << " " << sat;
    return 0.0;
}

SatelliteStepEpoch onePair(const SatelliteStepFit& f) {
    SatelliteStepEpoch e;
    e.pair["L1C_L2W"] = f;
    return e;
}

int row(int sta) { return ifTdSatCentreRow({ sta, "G01", 0.0, false }); }

}  // namespace

// --- the reading and the slip test's value ------------------------------------------------

TEST(SatelliteStep, ACommonStepIsTheSatellitesPartAndLeavesNoValue) {
    const auto p = pool(10, mixedRef, { { "G04", 0.12 } });
    const SatelliteStepFit f = satelliteStepFit(p, {});
    for (const auto& s : p) EXPECT_LT(std::abs(satelliteStepTakenOut(f, s)), kTol) << s.sta << s.sat;
    const auto read = satelliteStepReads(onePair(f));
    ASSERT_EQ(read.count("G04"), 1u);
    EXPECT_NEAR(read.at("G04").step_m, 0.12, kTol);
    EXPECT_EQ(read.at("G04").n, 10);
    EXPECT_FALSE(read.at("G04").reference_only);
    for (const auto& [sat, r] : read)
        if (sat != "G04") EXPECT_LT(std::abs(r.step_m), kTol) << sat;
}

TEST(SatelliteStep, AStationSlipKeepsItsFullSize) {
    const auto p = pool(10, mixedRef, { { "G04", 0.12 } }, { { { 3, "G05" }, 0.214 } });
    const SatelliteStepFit f = satelliteStepFit(p, {});
    EXPECT_NEAR(leftOf(f, p, 3, "G05"), 0.214, kTol);
    EXPECT_LT(std::abs(leftOf(f, p, 3, "G04")), kTol);
    EXPECT_LT(std::abs(leftOf(f, p, 4, "G05")), kTol);
}

/// Station 6's reference slips by 2.2 m and no gate catches it: every value of the station carries it, and only of that
/// station.  The station's part of the fit is the same number, which the "true" form takes out.
TEST(SatelliteStep, AnUncaughtStepOfAStationsReferenceStaysInItsValues) {
    const auto p = pool(10, mixedRef, { { "G04", 0.12 } }, { { { 6, "G02" }, 2.20 } });
    const SatelliteStepFit f = satelliteStepFit(p, {});
    for (const std::string sat : { "G01", "G03", "G04", "G05", "G06", "G07" }) {
        EXPECT_NEAR(leftOf(f, p, 6, sat), -2.20, kTol) << sat;
        EXPECT_LT(std::abs(leftOf(f, p, 5, sat)), kTol) << sat;
    }
    for (const auto& s : p)
        if (s.sta == 6 && !s.is_ref) EXPECT_LT(std::abs(ifTdSatCentred(f.fit, s)), kTol) << "the \"true\" form";
}

TEST(SatelliteStep, AReferenceNoStationTracksOtherwiseIsReadFromTheStationsSharingIt) {
    const auto p = pool(8, [](int) { return std::string("G01"); }, { { "G01", 0.09 } });
    const SatelliteStepFit f = satelliteStepFit(p, {});
    EXPECT_EQ(f.reference_only.count("G01"), 1u);
    const auto read = satelliteStepReads(onePair(f));
    ASSERT_EQ(read.count("G01"), 1u);
    EXPECT_NEAR(read.at("G01").step_m, 0.09, kTol);
    EXPECT_EQ(read.at("G01").n, 8);
    EXPECT_TRUE(read.at("G01").reference_only);
    for (const auto& s : p) EXPECT_LT(std::abs(satelliteStepTakenOut(f, s)), kTol) << s.sta << s.sat;
}

/// Four stations share the reference: below the least number, so it has no part, and its step stays in the values.
TEST(SatelliteStep, AReferenceSharedByFourStationsIsNotRead) {
    const auto ref = [](int i) { return std::string(i < 4 ? "G01" : "G02"); };
    auto p = pool(12, ref, { { "G01", 0.09 } });
    p.erase(std::remove_if(p.begin(), p.end(),
                           [](const IfTdCentreSample& s) { return s.sat == "G01" && !s.is_ref; }),
            p.end());
    const SatelliteStepFit f = satelliteStepFit(p, {});
    EXPECT_EQ(satelliteStepReads(onePair(f)).count("G01"), 0u);
    EXPECT_NEAR(leftOf(f, p, 0, "G05"), -0.09, kTol);
    EXPECT_LT(std::abs(leftOf(f, p, 7, "G05")), kTol);
}

/// G01 steps by 0.5 m and is the reference of stations 0 and 1, whose gate takes the median out of the chain.  Without
/// the record of the move the reference's part would be put back into values that no longer lack it.
TEST(SatelliteStep, AChainTheGateHasMovedIsNotCorrectedTwice) {
    auto p = pool(10, mixedRef, { { "G01", 0.50 } });
    for (auto& s : p)
        if (s.sta < 2 && !s.is_ref) s.dd += 0.50;   // the gate's median, -0.50, taken out
    const std::map<int, double> moved = { { row(0), -0.50 }, { row(1), -0.50 } };
    const SatelliteStepFit f = satelliteStepFit(p, moved);
    for (const auto& s : p) EXPECT_LT(std::abs(satelliteStepTakenOut(f, s)), kTol) << s.sta << s.sat;
    EXPECT_NEAR(satelliteStepReads(onePair(f)).at("G01").step_m, 0.50, kTol);
    EXPECT_NEAR(leftOf(satelliteStepFit(p, {}), p, 0, "G05"), 0.50, kTol) << "the double correction";
}

/// The same with G01 every station's reference: the shares are read with the gate's median put back.
TEST(SatelliteStep, AReferenceIsReadThroughTheMovedChainsThatShareIt) {
    auto p = pool(8, [](int) { return std::string("G01"); }, { { "G01", 0.50 } });
    std::map<int, double> moved;
    for (int i = 0; i < 8; ++i) moved[row(i)] = -0.50;
    for (auto& s : p)
        if (!s.is_ref) s.dd += 0.50;
    const SatelliteStepFit f = satelliteStepFit(p, moved);
    EXPECT_NEAR(satelliteStepReads(onePair(f)).at("G01").step_m, 0.50, kTol);
    for (const auto& s : p) EXPECT_LT(std::abs(satelliteStepTakenOut(f, s)), kTol) << s.sta << s.sat;
}

TEST(SatelliteStep, FewerThanFiveReadingsReadNothing) {
    const auto p = pool(4, [](int) { return std::string("G01"); }, { { "G04", 0.12 } });
    const SatelliteStepFit f = satelliteStepFit(p, {});
    EXPECT_TRUE(satelliteStepReads(onePair(f)).empty());
    for (const auto& s : p) EXPECT_EQ(satelliteStepTakenOut(f, s), s.dd);
}

/// A step that every satellite of the constellation has cancels against the reference: it is in no value and is read nowhere.
TEST(SatelliteStep, AStepCommonToTheConstellationIsNotSeen) {
    std::map<std::string, double> all;
    for (int j = 1; j <= 7; ++j) all["G0" + std::to_string(j)] = 0.194;
    const SatelliteStepFit f = satelliteStepFit(pool(10, mixedRef, all), {});
    for (const auto& [sat, r] : satelliteStepReads(onePair(f))) EXPECT_LT(std::abs(r.step_m), kTol) << sat;
}

/// A clock steps by the same amount at every station.  A move that six of ten stations share gives the satellite the
/// same part, and four stations do not bear it out.
TEST(SatelliteStep, TheShareOfTheStationsTellsAClockFromAMoveNeighboursShare) {
    std::map<std::pair<int, std::string>, double> moved;
    for (int i = 4; i < 10; ++i) moved[{ i, "G04" }] = 0.12;
    const auto clock = satelliteStepReads(onePair(satelliteStepFit(pool(10, mixedRef, { { "G04", 0.12 } }), {})));
    const auto move  = satelliteStepReads(onePair(satelliteStepFit(pool(10, mixedRef, {}, moved), {})));
    EXPECT_NEAR(clock.at("G04").step_m, 0.12, kTol);
    EXPECT_NEAR(move.at("G04").step_m, 0.12, kTol);
    EXPECT_DOUBLE_EQ(clock.at("G04").share, 1.0);
    EXPECT_DOUBLE_EQ(move.at("G04").share, 0.6);
    // read as a reference only: the shares of the stations that have it
    const auto ref = [](int i) { return std::string(i < 6 ? "G01" : "G02"); };
    const auto p = pool(12, ref, { { "G01", 0.12 } });
    std::vector<IfTdCentreSample> q;
    for (const auto& s : p)
        if (s.sat != "G01" || s.is_ref) q.push_back(s);
    const auto only = satelliteStepReads(onePair(satelliteStepFit(q, {})));
    ASSERT_TRUE(only.at("G01").reference_only);
    EXPECT_DOUBLE_EQ(only.at("G01").share, 1.0);
}

/// The pair with the most readings speaks for a satellite; a tie keeps the first pair.
TEST(SatelliteStep, TheReadComesFromThePairWithTheMostReadings) {
    SatelliteStepEpoch e;
    e.pair["L1C_L2W"] = satelliteStepFit(pool(6, mixedRef, { { "G04", 0.10 } }), {});
    e.pair["L1C_L5Q"] = satelliteStepFit(pool(9, mixedRef, { { "G04", 0.20 } }), {});
    EXPECT_NEAR(satelliteStepReads(e).at("G04").step_m, 0.20, kTol);
    e.pair["L1C_L2W"] = satelliteStepFit(pool(9, mixedRef, { { "G04", 0.10 } }), {});
    EXPECT_NEAR(satelliteStepReads(e).at("G04").step_m, 0.10, kTol);
}

// --- the bar ------------------------------------------------------------------------------

TEST(SatelliteStep, TheBarIsTheFloorUntilTheHistoryIsLongEnough) {
    std::vector<double> sizes(9, 0.030);
    EXPECT_FALSE(satelliteStepTest(sizes, 0.0199, 0.02, 4.0).release);
    ASSERT_EQ(sizes.size(), 10u);
    sizes.assign(9, 0.030);
    const SatelliteStepVerdict v = satelliteStepTest(sizes, -0.021, 0.02, 4.0);
    EXPECT_TRUE(v.release);
    EXPECT_EQ(v.bar_m, 0.02);
    EXPECT_EQ(v.ordinary_m, 0.0);
}

TEST(SatelliteStep, ANoisyClocksOwnOrdinaryStepRaisesItsBar) {
    std::vector<double> sizes(20, 0.015);
    const SatelliteStepVerdict v = satelliteStepTest(sizes, 0.085, 0.02, 4.0);
    EXPECT_NEAR(v.ordinary_m, 1.4826 * 0.015, 1e-12);
    EXPECT_NEAR(v.bar_m, 4.0 * 1.4826 * 0.015, 1e-12);
    EXPECT_FALSE(v.release);
    EXPECT_TRUE(satelliteStepTest(sizes, -0.095, 0.02, 4.0).release);
    std::vector<double> quiet(20, 0.001);
    EXPECT_EQ(satelliteStepTest(quiet, 0.019, 0.02, 4.0).bar_m, 0.02) << "the floor holds for a quiet clock";
}

TEST(SatelliteStep, TheHistoryKeepsTheLastSixtySizes) {
    std::vector<double> sizes;
    for (int k = 0; k < 70; ++k) satelliteStepTest(sizes, k % 2 ? 0.001 * k : -0.001 * k, 1.0, 4.0);
    ASSERT_EQ(sizes.size(), kSatelliteStepWindow);
    EXPECT_NEAR(sizes.front(), 0.010, 1e-12);
    EXPECT_NEAR(sizes.back(), 0.069, 1e-12);
}

// --- the loader ---------------------------------------------------------------------------

namespace {

/// @p slip goes into network.cycle_slip, @p network into network.
fs::path writeConfig(const std::string& tag, const std::string& slip, const std::string& network) {
    const fs::path p = gnss_test::tempDir() / ("satellite_step_cfg_" + tag + ".json");
    std::ofstream(p) << "{\n"
        "  \"processing\": {\n"
        "    \"mode\": \"ppp-rtk-network\",\n"
        "    \"active_systems\": [ \"GPS\" ],\n"
        "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
        "  },\n"
        "  \"network\": {\n"
        "    \"clock_datum_station\": \"AAAA\",\n"
        "    \"cycle_slip\": { " << slip << " },\n" << network <<
        "    \"stations\": [\n"
        "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
        "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
        "    ]\n"
        "  }\n"
        "}\n";
    return p;
}

struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{ false };
    Loaded(const std::string& tag, const std::string& slip, const std::string& network = "") {
        const fs::path p = writeConfig(tag, slip, network);
        ok = cfg.loadFromJson(p, log);
        std::error_code ec; fs::remove(p, ec);
    }
    SlipQcConfig::IfTdCentre centre() const { return cfg.getNetworkConfig().slip_qc.if_phase_td_sat_centre; }
};

const std::string kTd = "\"if_phase_td\": true";
const std::string kAnchor = "    \"clock_temporal_anchor\": true,\n";
const std::string kRelease = "    \"clock_anchor_step_release\": true,\n";

/// True when the load fails, by a returned false or by a refusal it throws.
bool refused(const std::string& tag, const std::string& slip, const std::string& network = "") {
    try { return !Loaded(tag, slip, network).ok; } catch (const std::exception&) { return true; }
}

}  // namespace

TEST(SatelliteStepConfig, TheSlipTestKeyTakesThreeValues) {
    EXPECT_EQ(Loaded("none", kTd).centre(), SlipQcConfig::IfTdCentre::None);
    EXPECT_EQ(Loaded("false", kTd + ", \"if_phase_td_sat_centre\": false").centre(),
              SlipQcConfig::IfTdCentre::None);
    EXPECT_EQ(Loaded("true", kTd + ", \"if_phase_td_sat_centre\": true").centre(),
              SlipQcConfig::IfTdCentre::StationAndSatellite);
    EXPECT_EQ(Loaded("sat", kTd + ", \"if_phase_td_sat_centre\": \"satellite\"").centre(),
              SlipQcConfig::IfTdCentre::Satellite);
    EXPECT_TRUE(refused("text", kTd + ", \"if_phase_td_sat_centre\": \"satelite\""));
    EXPECT_TRUE(refused("number", kTd + ", \"if_phase_td_sat_centre\": 1"));
}

TEST(SatelliteStepConfig, TheReleaseIsOffByDefaultAndRefusedWithoutWhatItNeeds) {
    const Loaded off("off", kTd, kAnchor);
    ASSERT_TRUE(off.ok);
    EXPECT_FALSE(off.cfg.getNetworkConfig().clock_anchor_step_release);
    EXPECT_EQ(off.cfg.getNetworkConfig().clock_anchor_step_release_floor_m, 0.02);
    EXPECT_EQ(off.cfg.getNetworkConfig().clock_anchor_step_release_k, 4.0);
    EXPECT_TRUE(Loaded("on", kTd, kAnchor + kRelease).ok);
    EXPECT_TRUE(refused("no_anchor", kTd, kRelease));
    EXPECT_TRUE(refused("no_td", "\"if_phase_td\": false", kAnchor + kRelease));
    EXPECT_TRUE(refused("floor", kTd, kAnchor + kRelease + "    \"clock_anchor_step_release_floor_m\": 0.0,\n"));
    EXPECT_TRUE(refused("k", kTd, kAnchor + kRelease + "    \"clock_anchor_step_release_k\": -1.0,\n"));
}

// --- the release stage --------------------------------------------------------------------

namespace {

/// The stage's epoch: a run context, an event trace and the PASS A view over empty station buffers.
struct Stage {
    Loaded                                   L;
    fs::path                                 dir;
    NetworkRunContext                        ctx;
    NetworkRunTraces                         traces;
    SyncedEpoch                              se;
    std::vector<NetStation>                  stations;
    std::vector<std::vector<PppObservation>> modeled;
    std::vector<bool>                        present;
    std::set<std::string>                    shared;
    std::set<std::pair<int, std::string>>    slipped;
    SlipQcChannel                            qc;
    EpochEvents                              events;
    FlagRate                                 fr;
    PassABuffers                             pa{ 0 };
    std::vector<std::map<std::string, DropReason>> drops;
    std::shared_ptr<spdlog::logger>          log{ std::make_shared<spdlog::logger>(
        "test_satellite_step", std::make_shared<spdlog::sinks::null_sink_mt>()) };

    explicit Stage(const std::string& tag, bool on = true) : Stage(tag, on ? kRelease : std::string{}) {}
    Stage(const std::string& tag, const std::string& keys)
        : L(tag, kTd + ", \"if_phase_td_reseed_on_flag\": true", kAnchor + keys),
          dir(gnss_test::tempDir() / ("satellite_step_" + tag)),
          ctx(L.cfg, L.cfg.getNetworkConfig()), traces((fs::create_directories(dir), dir)) {
        EXPECT_TRUE(L.ok);
        se.time = GnssTime{ 2426, 172800.0 };
        traces.events_trace.open(traces.events_trace_path);
    }
    ~Stage() { std::error_code ec; traces.events_trace.close(); fs::remove_all(dir, ec); }

    void epoch(const std::map<std::string, double>& step,
               const std::map<std::pair<int, std::string>, double>& local = {}) {
        const PassAView v{ se, ctx, traces, L.cfg, log, 30.0, 0.0, true, stations, modeled, present, shared,
                           slipped, qc, events.slip, 0, false, 1, false, false, false, false,
                           ctx.entities.arcs, fr, nullptr, 0, pa, false, drops };
        passAClockStepReleaseStage(v, satelliteStepReads(onePair(satelliteStepFit(
                                          pool(10, mixedRef, step, local), {}, {}, {}, /*for_clocks=*/ctx.knobs.cta_step_move))));
        se.time.tow += 30.0;
    }
    int eventRows() {
        traces.events_trace.flush();
        std::ifstream f(traces.events_trace_path);
        std::string line;
        int n = 0;
        while (std::getline(f, line)) n += line.find("clock_step_release") != std::string::npos;
        return n;
    }
};

}  // namespace

TEST(SatelliteStepRelease, AStepBeyondTheBarIsTheAnchorsClockEvent) {
    Stage s("release");
    for (int k = 0; k < 12; ++k) s.epoch({});
    EXPECT_TRUE(s.events.slip.sat_clock_step.empty()) << "quiet epochs release nothing";
    s.epoch({ { "G04", 0.12 }, { "G06", -0.30 } });
    ASSERT_EQ(s.events.slip.sat_clock_step.size(), 2u);
    EXPECT_NEAR(s.events.slip.sat_clock_step.at("G04"), 0.12, kTol);
    EXPECT_NEAR(s.events.slip.sat_clock_step.at("G06"), -0.30, kTol);
    EXPECT_EQ(s.qc.counters.clock_step_released, 2);
    EXPECT_EQ(s.qc.counters.clock_step_read, 13 * 7);
    EXPECT_NEAR(s.qc.counters.clock_step_max_m, 0.30, kTol);
    EXPECT_EQ(s.eventRows(), 2);
    const auto* sizes = net::getSat(s.ctx.entities.sats, "G04", &net::SatelliteState::clock_step_sizes);
    ASSERT_NE(sizes, nullptr);
    EXPECT_EQ(sizes->size(), 13u);
}

/// Read for the clocks themselves (network/solve/ClockStepMove.hpp): every step with its verdict, no release.  A step is
/// large only against an ordinary step that is known, and what is large for a quiet clock is not for a noisy one.
TEST(SatelliteStepRelease, ForTheClocksEveryStepIsHandedOnWithItsVerdict) {
    Stage s("clocks", std::string("    \"carry_conditional_coupling\": true,\n"
                                  "    \"carry_coupling_time_update\": true,\n"
                                  "    \"shared_carry_full_cov\": true,\n"
                                  "    \"carry_coupling_exact_update\": true,\n"));
    ASSERT_TRUE(s.ctx.knobs.cta_step_move);
    s.epoch({ { "G04", 0.12 } });
    ASSERT_EQ(s.events.slip.sat_step_seen.count("G04"), 1u);
    EXPECT_FALSE(s.events.slip.sat_step_seen.at("G04").large) << "nothing is known of this clock yet";
    for (int k = 0; k < 12; ++k) s.epoch({ { "G06", (k % 2) ? 0.10 : -0.10 } });   // G06 jitters
    s.epoch({ { "G04", 0.12 }, { "G06", 0.12 } });
    const auto& seen = s.events.slip.sat_step_seen;
    EXPECT_NEAR(seen.at("G04").step_m, 0.12, kTol);
    EXPECT_TRUE(seen.at("G04").large);
    EXPECT_GT(seen.at("G04").noise.size_m, 0.0003) << "ten stations with 1 to 3 mm of scatter";
    EXPECT_LT(seen.at("G04").noise.size_m, 0.006) << "its own first step of 12 cm is held";
    EXPECT_GT(seen.at("G06").noise.size_m, 0.08) << "a clock that jitters by 10 cm";
    EXPECT_NEAR(seen.at("G06").step_m, 0.12, kTol);
    EXPECT_FALSE(seen.at("G06").large) << "no more than this clock does anyway";
    EXPECT_FALSE(seen.at("G05").large);
    EXPECT_FALSE(seen.at("G04").split);
    std::map<std::pair<int, std::string>, double> moved;   // six of ten stations move together
    for (int i = 4; i < 10; ++i) moved[{ i, "G04" }] = 0.12;
    s.epoch({}, moved);
    EXPECT_NEAR(seen.at("G04").step_m, 0.12, kTol);
    EXPECT_FALSE(seen.at("G04").large);
    EXPECT_TRUE(seen.at("G04").split);
    EXPECT_FALSE(seen.at("G05").split);
    EXPECT_TRUE(s.events.slip.sat_clock_step.empty()) << "nothing is released";
    EXPECT_EQ(s.eventRows(), 0);
    EXPECT_EQ(s.qc.counters.clock_step_released + s.qc.counters.clock_step_read, 0);
}

/// The level is the epoch's share of one false step in a hundred days, whatever the epoch interval and the number of pivots.
TEST(ClockStepTest, TheLevelIsAnEpochsShareOfTheAcceptedRate) {
    EXPECT_NEAR(clockStepLevel(30.0, 2), 0.01 * 30.0 / 86400.0 / 2.0, 1e-18);
    EXPECT_DOUBLE_EQ(clockStepLevel(30.0, 0), clockStepLevel(30.0, 1));
    EXPECT_DOUBLE_EQ(clockStepLevel(15.0, 1), clockStepLevel(30.0, 2)) << "twice the readings a day, either way";
    EXPECT_EQ(clockStepLevel(0.0, 1), 0.0) << "the first epoch";
}

/// The noise is the root of two estimated variances, and its degrees of freedom are those of their sum.
TEST(ClockStepTest, TheNoiseIsTwoVariancesWithTheirDegreesOfFreedom) {
    const std::vector<double> quiet(60, 0.001);
    const ClockStepNoise n = clockStepNoise(quiet, /*se_m=*/0.001, /*se_free=*/11.0, /*epochs=*/1.0);
    EXPECT_NEAR(n.size_m, 0.001 * std::sqrt(2.0), 1e-12);
    EXPECT_NEAR(n.nu, 4.0 / (1.0 / 60.0 + 1.0 / 11.0), 1e-9);
    const ClockStepNoise late = clockStepNoise(quiet, 0.001, 11.0, /*epochs=*/4.0);
    EXPECT_NEAR(late.size_m, 0.001 * std::sqrt(5.0), 1e-12) << "four epochs of the clock's own steps, one reading's error";
    std::vector<double> stepped = quiet;
    stepped.back() = 1.0;
    EXPECT_LT(clockStepNoise(stepped, 0.001, 11.0, 1.0).size_m, 1.2 * n.size_m) << "one step does not become the ordinary";
    EXPECT_NEAR(clockStepBar({ 1.0, 10.0 }, clockStepLevel(30.0, 2)), 9.90, 0.01);
    EXPECT_TRUE(isClockStep(1.001 * clockStepBar(n, 1e-6), n, 1e-6));
    EXPECT_FALSE(isClockStep(-0.999 * clockStepBar(n, 1e-6), n, 1e-6));
}

/// Without an earlier reading nothing is a step; with few the degrees of freedom are few and the bar is high, however small
/// those few came out.
TEST(ClockStepTest, AClockWithFewReadingsHasAHighBar) {
    EXPECT_FALSE(isClockStep(100.0, clockStepNoise({}, 0.001, 11.0, 1.0), 1e-6));
    double before = std::numeric_limits<double>::infinity();
    for (const std::size_t m : { 1, 3, 10, 60 }) {
        const double bar = clockStepBar(clockStepNoise(std::vector<double>(m, 0.001), 0.001, 11.0, 1.0), clockStepLevel(30.0, 2));
        EXPECT_LT(bar, before) << m;
        before = bar;
    }
    EXPECT_LT(before, 0.010) << "60 readings of 1 mm";
    EXPECT_GT(clockStepBar(clockStepNoise({ 0.001 }, 0.001, 11.0, 1.0), clockStepLevel(30.0, 2)), 0.040) << "one";
    EXPECT_EQ(clockStepNoise({ 0.0001 }, 0.001, 29.0, 1.0).nu, 1.0) << "one small one does not leave the word to the thirty stations";
    EXPECT_EQ(clockStepNoise(std::vector<double>(5, 0.0), 0.001, 29.0, 1.0).nu, 5.0);
    const std::vector<double> quiet(60, 0.001);
    EXPECT_GT(clockStepBar(clockStepNoise(quiet, 0.003, 4.0, 1.0), 1.7e-6), 2.0 * clockStepBar(clockStepNoise(quiet, 0.003, 24.0, 1.0), 1.7e-6))
        << "five stations say less than twenty-five, at the same standard error";
}

/// Where the noise is not known, or comes out as nothing, no reading is a step.
TEST(ClockStepTest, WithoutANoiseNothingIsAStep) {
    const std::vector<double> quiet(60, 0.001);
    for (const ClockStepNoise& n : { clockStepNoise(quiet, 0.0, 0.0, 1.0), clockStepNoise(std::vector<double>(60, 0.0), 0.0, 11.0, 1.0) }) {
        EXPECT_FALSE(isClockStep(0.5, n, 1e-6));
        EXPECT_TRUE(std::isinf(clockStepBar(n, 1e-6)));
    }
}

/// The standard error of a satellite's part, by hand.  Seven chains leave its part by +-2 mm, three each way and one by nothing:
/// the median part is right, and the error is 1.2533 times the root of 6 x (2 mm)^2 over the degrees of freedom, over root seven.
TEST(ClockStepTest, TheStandardErrorOfAPartFromEitherKindOfStation) {
    const double off[7] = { 0.002, -0.002, 0.002, -0.002, 0.002, -0.002, 0.0 };
    const auto expected = [](double free) { return 1.2533 * std::sqrt(6.0 * 0.002 * 0.002 / free / 7.0); };
    const auto chain = [](std::vector<IfTdCentreSample>& v, int sta, const std::string& ref, double common) {
        v.push_back({ sta, ref, 0.0, true });
        for (const char* sat : { "G11", "G12", "G13", "G14" }) v.push_back({ sta, sat, common, false });
    };
    std::vector<IfTdCentreSample> ordinary, reference, mixed;
    for (int i = 0; i < 7; ++i) {
        chain(ordinary, i, "G01", 0.0);          // G05 is an ordinary satellite, one of five on each chain
        ordinary.push_back({ i, "G05", off[i], false });
        chain(reference, i, "G05", -off[i]);     // G05 is the reference of every chain
        chain(mixed, i, i < 4 ? "G05" : "G01", i < 4 ? -off[i] : 0.0);   // of four, and an ordinary one of the other three
        if (i >= 4) mixed.push_back({ i, "G05", off[i], false });
    }
    const SatelliteStepFit a = satelliteStepFit(ordinary, {}, {}, {}, /*for_clocks=*/true);
    EXPECT_NEAR(a.fit.col.at("G05"), 0.0, 1e-12);
    EXPECT_NEAR(a.se_free.at("G05"), 7.0 * 4.0 / 5.0 - 1.0, 1e-9) << "each chain's own part takes a fifth of a value";
    EXPECT_NEAR(a.se_m.at("G05"), expected(4.6), 1e-9);
    for (const auto* samples : { &reference, &mixed }) {
        const SatelliteStepFit f = satelliteStepFit(*samples, {}, {}, {}, true);
        EXPECT_NEAR(f.fit.col.at("G05"), 0.0, 1e-12);
        EXPECT_NEAR(f.se_free.at("G05"), 6.0, 1e-9);
        EXPECT_NEAR(f.se_m.at("G05"), expected(6.0), 1e-9);
    }
}

/// One satellite beside the reference on every chain: the chains' own parts take every value, nothing is left to tell an error
/// from, and the satellite is not read for its clock.  With two on a chain half of what is left is nothing, and the error is not.
TEST(ClockStepTest, AChainWithOneSatelliteTellsNoError) {
    std::vector<IfTdCentreSample> one, two;
    for (int i = 0; i < 6; ++i) {
        const double v = 0.001 * (i - 2);
        for (auto* samples : { &one, &two }) {
            samples->push_back({ i, "G01", 0.0, true });
            samples->push_back({ i, "G05", v, false });
        }
        two.push_back({ i, "G06", -0.5 * v, false });
    }
    SatelliteStepEpoch e;
    e.pair["L1C_L2W"] = satelliteStepFit(one, {}, {}, {}, /*for_clocks=*/true);
    EXPECT_EQ(e.pair["L1C_L2W"].se_m.count("G05"), 0u);
    EXPECT_EQ(satelliteStepReads(e).count("G05"), 0u);
    e.pair["L1C_L2W"] = satelliteStepFit(one, {});
    EXPECT_EQ(satelliteStepReads(e).count("G05"), 1u) << "the slip test's reading is as before";
    e.pair["L1C_L2W"] = satelliteStepFit(two, {}, {}, {}, true);
    EXPECT_GT(satelliteStepReads(e).at("G05").se_m, 0.0001);
}

/// Where steps are applied to the clocks the release takes their test: 18 mm of a quiet clock is a step, 12 cm of one that
/// jitters by 10 cm is none, whatever the floor says.
TEST(SatelliteStepRelease, WhereStepsAreAppliedTheReleaseTakesTheirTest) {
    Stage s("release_noise", kRelease + "    \"carry_conditional_coupling\": true,\n"
                                        "    \"carry_coupling_time_update\": true,\n"
                                        "    \"shared_carry_full_cov\": true,\n"
                                        "    \"carry_coupling_exact_update\": true,\n");
    ASSERT_TRUE(s.ctx.knobs.cta_step_move);
    for (int k = 0; k < 14; ++k) s.epoch({ { "G06", (k % 2) ? 0.10 : -0.10 } });
    ASSERT_TRUE(s.events.slip.sat_clock_step.empty());
    s.epoch({ { "G04", 0.018 }, { "G06", 0.12 } });
    ASSERT_EQ(s.events.slip.sat_clock_step.size(), 1u);
    EXPECT_NEAR(s.events.slip.sat_clock_step.at("G04"), 0.018, kTol);
    EXPECT_EQ(s.qc.counters.clock_step_released, 1);
    std::map<std::pair<int, std::string>, double> moved;   // six of ten stations move together: let go, as before
    for (int i = 4; i < 10; ++i) moved[{ i, "G05" }] = 0.12;
    s.events.slip.sat_clock_step.clear();
    s.epoch({}, moved);
    EXPECT_EQ(s.events.slip.sat_clock_step.count("G05"), 1u);
    EXPECT_TRUE(s.events.slip.sat_step_seen.at("G05").split);
}

/// The pooled clock event rule wrote the satellite's step first: its value stays.
TEST(SatelliteStepRelease, AStepAlreadyDeclaredStays) {
    Stage s("declared");
    s.events.slip.sat_clock_step["G04"] = 0.111;
    s.epoch({ { "G04", 0.12 } });
    EXPECT_EQ(s.events.slip.sat_clock_step.at("G04"), 0.111);
}

TEST(SatelliteStepRelease, OffNothingIsReadOrWritten) {
    Stage s("off", /*on=*/false);
    s.epoch({ { "G04", 0.50 } });
    EXPECT_TRUE(s.events.slip.sat_clock_step.empty());
    EXPECT_EQ(s.qc.counters.clock_step_read, 0);
    EXPECT_EQ(s.eventRows(), 0);
    EXPECT_EQ(net::getSat(s.ctx.entities.sats, "G04", &net::SatelliteState::clock_step_sizes), nullptr);
}
