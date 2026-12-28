/**
 * @file test_network_stop_return.cpp
 * @brief The phase wind-up walked through a stop of the whole network (network.stop_windup_walk,
 *        network/slip/StopReturn.hpp).
 *
 * StopWalkArc: the steps of one arc's walk: every step before the epoch, none at it, an early end with its reason.
 * NetworkStopReturn, on stations with real models and broadcast orbits:
 *  - an accumulator walked through an hour holds the angle of one fed every 30 s, and without the key it loses its cycles;
 *  - a satellite that sets inside the stop ends there, one without an orbit is counted apart, one unseen for the horizon
 *    before the stop is left alone;
 *  - a shorter time without an epoch, an ordinary step and the key off change nothing; a resumed leg's first epoch reads
 *    the length of the stop from the accumulators;
 *  - the simulator's truth goes on for exactly the time walked;
 *  - the slip detectors start anew only with the joint test and beyond the carried ambiguities' horizon;
 *  - the run-end line and the loader.
 *
 * The orbits are circular broadcast records in the process-wide live store, cleared before and after every case: the
 * product files of the unit suite are empty, so the geometry reads the store.
 */
#include "network/ar/RingFix.hpp"
#include "network/slip/StopReturn.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/state/RunContext.hpp"
#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "model/ModelGeometry.hpp"
#include "model/PppModel.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "slip/IfPhaseSlipDetector.hpp"
#include "../support/ModelStack.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr int    kWeek = 2420;
constexpr double kTow = 300000.0;        // the last epoch before the stop
constexpr double kStopS = 3630.0;        // the first epoch after it: 120 epochs of 30 s are missing
constexpr double kDeg = Constants::PI / 180.0;
constexpr double kTwoPi = 2.0 * Constants::PI;

GnssTime at(double later_s) { return GnssTime{kWeek, kTow + later_s}; }
double seconds(double later_s) { return TimeUtils::continuousGpsSeconds(at(later_s)); }

/// A circular GPS orbit whose satellite stands @p ahead_deg along the track from the reference one (toe: mid-stop).
BroadcastEphemeris record(const std::string& sat, double ahead_deg) {
    BroadcastEphemeris eph;
    eph.satellite = sat;
    eph.system = System::GPS;
    eph.iode = 10;
    eph.kepler.toe = at(0.5 * kStopS);
    eph.kepler.toc = eph.kepler.toe;
    eph.kepler.sqrt_a = 5153.7;
    eph.kepler.i0 = 55.0 * kDeg;
    eph.kepler.omega0 = 1.0;
    eph.kepler.m0 = 0.7 + ahead_deg * kDeg;
    return eph;
}

/// One station under G05 at mid-stop.  G05 is up through the whole stop, G07 sets inside it, G09 has no orbit.
struct WalkRun {
    LogManager                              lm;
    TestSupport::LoadedConfig               loaded;
    fs::path                                trace_dir;
    std::unique_ptr<gnss_test::ModelStack>  stack;      ///< The station's model (moved into the run) and its parsers.
    std::unique_ptr<gnss_test::ModelStack>  reference;  ///< A model of its own, fed every epoch.
    std::unique_ptr<NetworkTestRun>         fx;
    Eigen::Vector3d                         rx{Eigen::Vector3d::Zero()};

    explicit WalkRun(const std::string& tag, bool on = true)
        : loaded(TestSupport::loadNetworkConfigCapturing(
              "stopwalk_" + tag, std::string("    \"trace_events\": true,\n") + (on ? "    \"stop_windup_walk\": true,\n" : ""),
              "  \"estimation\": { \"accumulate_phase_windup\": true },\n")) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        auto& store = LiveEphemerisStore::getInstance();
        store.clear();
        store.insert(record("G05", 0.0));
        store.insert(record("G07", 80.0));
        const auto mid = store.computeSatellitePV("G05", at(0.5 * kStopS));
        EXPECT_TRUE(mid.has_value());
        if (mid) rx = 6371.0e3 * mid->position.normalized();
        const auto log = std::make_shared<spdlog::logger>("stopwalk_" + tag, std::make_shared<spdlog::sinks::null_sink_mt>());
        trace_dir = gnss_test::tempDir() / ("stopwalk_" + tag);
        fs::create_directories(trace_dir);
        fx = std::make_unique<NetworkTestRun>(loaded.config, log, trace_dir);
        fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                             /*sh_model=*/nullptr, /*cl_trace_armed=*/false, log);
        stack = std::make_unique<gnss_test::ModelStack>();
        reference = std::make_unique<gnss_test::ModelStack>();
        EXPECT_TRUE(stack->load(lm, tag + "_sta", "ppp-rtk", "", ", \"accumulate_phase_windup\": true", false));
        EXPECT_TRUE(reference->load(lm, tag + "_ref", "ppp-rtk", "", ", \"accumulate_phase_windup\": true", false));
        fx->setup().stations.resize(1);
        fx->setup().stations[0].name = "AAAA00SIM";
        fx->setup().stations[0].ecef = rx;
        fx->setup().stations[0].model = std::move(stack->ppp);
    }
    ~WalkRun() {
        fx->traces().closeAll();
        std::error_code ec;
        fs::remove_all(trace_dir, ec);
        LiveEphemerisStore::getInstance().clear();
    }

    PppModel& model() { return *fx->setup().stations[0].model; }
    StopReturnState& state() { return fx->ctx().carry.stop_return; }
    /// The angle of @p m's accumulator of @p sat (rad; NaN without one).
    static double angle(PppModel& m, const std::string& sat) {
        for (const auto& r : m.windUpRecords())
            if (r.sat == sat) return r.angle_rad;
        return std::numeric_limits<double>::quiet_NaN();
    }
    static double epochOf(PppModel& m, const std::string& sat) {
        for (const auto& r : m.windUpRecords())
            if (r.sat == sat) return r.epoch_s;
        return -1.0;
    }
    double elevation(const std::string& sat, double later_s) {
        const auto pv = LiveEphemerisStore::getInstance().computeSatellitePV(sat, at(later_s));
        return pv ? Model::Geometry::computeTopocentric(rx, pv->position).elevation_deg : -1.0;
    }
    /// The accumulators at the last epoch before the stop: G05 two turns above its raw angle, so that a restart shows.
    void seed() {
        for (PppModel* m : {&model(), reference->ppp.get()}) {
            ASSERT_TRUE(m->walkWindUp("G05", System::GPS, at(0.0), rx));
            ASSERT_TRUE(m->walkWindUp("G07", System::GPS, at(0.0), rx));
            const double g05 = angle(*m, "G05"), g07 = angle(*m, "G07");
            ASSERT_TRUE(m->restoreWindUpRecords({{"G05", g05 + 2.0 * kTwoPi, seconds(0.0), seconds(-7200.0)},
                                                 {"G07", g07, seconds(0.0), seconds(-7200.0)}}));
        }
    }
    void add(const GnssCorrections::WindUpRecord& r) {
        auto all = model().windUpRecords();
        all.push_back(r);
        ASSERT_TRUE(model().restoreWindUpRecords(all));
    }
    /// The seam at @p later_s after the last epoch, @p dt_s after the last processed one.
    void back(double later_s, double dt_s) {
        NetworkEpoch& e = fx->newEpoch(at(later_s));
        e.clock = EpochClock{dt_s, seconds(later_s), true};
        networkStopReturn(fx->run(), e);
    }
    int events(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(trace_dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            if (line.find("WINDUP") == std::string::npos) continue;
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }
};

}  // namespace

// ---- One arc's walk ----

TEST(StopWalkArc, EveryStepBeforeTheEpochAndNoneAtIt) {
    std::vector<double> at_s;
    const auto all = [&at_s](double t) { at_s.push_back(t); return StopWalkStep::Walked; };
    const StopWalkOutcome a = stopWalkArc(1000.0, 1120.0, 30.0, all);   // 1030, 1060, 1090; 1120 is the epoch itself
    EXPECT_EQ(a.end, StopWalkStep::Walked);
    EXPECT_EQ(a.steps, 3);
    EXPECT_DOUBLE_EQ(a.last_s, 1090.0);
    ASSERT_EQ(at_s.size(), 3u);
    EXPECT_DOUBLE_EQ(at_s.front(), 1030.0);
    const StopWalkOutcome b = stopWalkArc(1000.0, 1120.0001, 30.0, all);   // the epoch's clock a tenth of a millisecond late
    EXPECT_EQ(b.steps, 3);
    const StopWalkOutcome c = stopWalkArc(1000.0, 1010.0, 30.0, all);
    EXPECT_EQ(c.steps, 0);
    EXPECT_EQ(c.end, StopWalkStep::Walked);
    EXPECT_DOUBLE_EQ(c.last_s, 1000.0);
}

TEST(StopWalkArc, AnEarlyEndKeepsItsReasonAndTheLastTimeWalked) {
    const StopWalkOutcome a = stopWalkArc(0.0, 3600.0, 30.0, [](double t) {
        return t < 100.0 ? StopWalkStep::Walked : StopWalkStep::BelowHorizon;
    });
    EXPECT_EQ(a.end, StopWalkStep::BelowHorizon);
    EXPECT_EQ(a.steps, 3);
    EXPECT_DOUBLE_EQ(a.last_s, 90.0);
    const StopWalkOutcome b = stopWalkArc(0.0, 3600.0, 30.0, [](double) { return StopWalkStep::NoOrbit; });
    EXPECT_EQ(b.end, StopWalkStep::NoOrbit);
    EXPECT_EQ(b.steps, 0);
    EXPECT_DOUBLE_EQ(b.last_s, 0.0);
}

TEST(StopWalkArc, TheStepStaysUnderTheAccumulatorsHorizon) {
    EXPECT_DOUBLE_EQ(stopWalkStepS(300.0), 30.0);
    EXPECT_DOUBLE_EQ(stopWalkStepS(40.0), 20.0);
}

// ---- The seam ----

// After the walk the epoch's own model takes the last step, as in a run; the angle is then that of a model that saw every
// epoch.  A model that saw none of them lost the two turns.
TEST(NetworkStopReturn, TheWalkedAccumulatorHoldsTheAngleOfOneFedEveryEpoch) {
    WalkRun r("walk");
    r.seed();
    if (HasFatalFailure()) return;
    r.back(kStopS, kStopS);
    EXPECT_DOUBLE_EQ(WalkRun::epochOf(r.model(), "G05"), seconds(kStopS - 30.0));
    ASSERT_TRUE(r.model().walkWindUp("G05", System::GPS, at(kStopS), r.rx));
    for (double s = 30.0; s <= kStopS + 0.5; s += 30.0)
        ASSERT_TRUE(r.reference->ppp->walkWindUp("G05", System::GPS, at(s), r.rx));
    EXPECT_NEAR(WalkRun::angle(r.model(), "G05"), WalkRun::angle(*r.reference->ppp, "G05"), 1e-9);
    EXPECT_EQ(r.model().antenna().wuRestarts().count("G05"), 0u);
    EXPECT_EQ(r.state().through.count({0, "G05"}), 1u);

    WalkRun off("walk_off", false);
    off.seed();
    if (HasFatalFailure()) return;
    off.back(kStopS, kStopS);
    ASSERT_TRUE(off.model().walkWindUp("G05", System::GPS, at(kStopS), off.rx));
    EXPECT_EQ(off.model().antenna().wuRestarts().count("G05"), 1u);
    const double turns = (WalkRun::angle(r.model(), "G05") - WalkRun::angle(off.model(), "G05")) / kTwoPi;
    EXPECT_NEAR(turns, std::round(turns), 1e-6);
    EXPECT_GE(std::abs(turns), 1.0);
}

TEST(NetworkStopReturn, ASatelliteThatSetsEndsItsArcAndOneWithoutAnOrbitIsCountedApart) {
    WalkRun r("ends");
    ASSERT_GT(r.elevation("G07", 0.0), 0.0);
    ASSERT_LE(r.elevation("G07", kStopS), 0.0);
    r.seed();
    if (HasFatalFailure()) return;
    r.add({"G09", 1.0, seconds(0.0), seconds(-600.0)});
    r.add({"G12", 1.0, seconds(-330.0), seconds(-7200.0)});   // unseen for 330 s at the last epoch: it had ended
    if (HasFatalFailure()) return;
    r.back(kStopS, kStopS);
    const StopReturnState& S = r.state();
    EXPECT_EQ(S.stops, 1);
    EXPECT_DOUBLE_EQ(S.last_stop_s, seconds(kStopS));
    EXPECT_NEAR(S.last_gap_s, kStopS, 1e-6);
    EXPECT_EQ(S.arcs, 3);
    EXPECT_EQ(S.arcs_through, 1);
    EXPECT_EQ(S.arcs_set, 1);
    EXPECT_EQ(S.arcs_no_orbit, 1);
    EXPECT_EQ(S.through, (std::set<std::pair<int, std::string>>{{0, "G05"}}));
    EXPECT_GT(WalkRun::epochOf(r.model(), "G07"), seconds(0.0));
    EXPECT_LT(WalkRun::epochOf(r.model(), "G07"), seconds(kStopS - 300.0));
    EXPECT_DOUBLE_EQ(WalkRun::epochOf(r.model(), "G12"), seconds(-330.0));
    EXPECT_EQ(r.events({",stop_walk,", "arcs=3 through=1 set=1 no_orbit=1"}), 1);
    EXPECT_EQ(r.events({",stop_arc_ended,", "G07", "set"}), 1);
    EXPECT_EQ(r.events({",stop_arc_ended,", "G09", "no_orbit"}), 1);
}

TEST(NetworkStopReturn, AnOrdinaryStepAndAShortHoleMoveNothing) {
    WalkRun r("short");
    r.seed();
    if (HasFatalFailure()) return;
    r.back(30.0, 30.0);
    r.back(270.0, 240.0);
    r.back(270.0, 0.0);   // a first epoch within the horizon of the restored accumulators
    EXPECT_EQ(r.state().stops, 0);
    EXPECT_DOUBLE_EQ(WalkRun::epochOf(r.model(), "G05"), seconds(0.0));
    EXPECT_EQ(r.events({"WINDUP"}), 0);
}

TEST(NetworkStopReturn, OffNothingIsReadOrWritten) {
    WalkRun r("off", false);
    r.seed();
    if (HasFatalFailure()) return;
    r.back(kStopS, kStopS);
    EXPECT_EQ(r.state().stops, 0);
    EXPECT_TRUE(r.state().through.empty());
    EXPECT_DOUBLE_EQ(WalkRun::epochOf(r.model(), "G05"), seconds(0.0));
    EXPECT_EQ(r.events({"WINDUP"}), 0);
}

// The first epoch of a leg has no step (0): the restored accumulators say how long the process was down.
TEST(NetworkStopReturn, AResumedLegsFirstEpochReadsTheStopFromTheAccumulators) {
    WalkRun r("resumed");
    r.seed();
    if (HasFatalFailure()) return;
    r.back(kStopS, 0.0);
    EXPECT_EQ(r.state().stops, 1);
    EXPECT_NEAR(r.state().last_gap_s, kStopS, 1e-6);
    EXPECT_EQ(r.state().through.count({0, "G05"}), 1u);
}

TEST(NetworkStopReturn, ARunWithoutAnAccumulatorDoesNothing) {
    WalkRun r("empty");
    r.back(0.0, 0.0);
    r.back(kStopS, kStopS);
    EXPECT_EQ(r.state().stops, 0);
}

// ---- The simulator's truth ----

TEST(NetworkStopReturn, TheTruthGoesOnForTheTimeWalked) {
    WalkRun r("truth");
    r.seed();
    if (HasFatalFailure()) return;
    r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *r.fx->ctx().carry.ring_fix;
    rf.truth = std::make_unique<RingFixTruth>();
    for (const char* sat : {"G05", "G07"}) ringFixTruthObserve(*rf.truth, 0, sat, kTow);
    r.back(kStopS, kStopS);
    for (const char* sat : {"G05", "G07"}) ringFixTruthObserve(*rf.truth, 0, sat, kTow + kStopS);
    EXPECT_EQ(rf.truth->branches.at({0, "G05"}).size(), 1u);   // walked through: the same arc
    EXPECT_EQ(rf.truth->branches.at({0, "G07"}).size(), 2u);   // it set: a new one
}

TEST(RingFixTruthWalked, MovesOnlyABranchThatWasLive) {
    RingFixTruth T;
    ringFixTruthWalked(T, 0, "G05", 1000.0, 4600.0);   // no branch: nothing
    EXPECT_TRUE(T.branches.empty());
    ringFixTruthObserve(T, 0, "G05", 1000.0);
    ringFixTruthWalked(T, 0, "G05", 1500.0, 4600.0);   // last seen 500 s before the walk's start: it had ended
    EXPECT_DOUBLE_EQ(T.branches.at({0, "G05"}).back().last_tow, 1000.0);
    ringFixTruthWalked(T, 0, "G05", 1000.0, 1000.0);   // not walked at all
    EXPECT_DOUBLE_EQ(T.branches.at({0, "G05"}).back().last_tow, 1000.0);
    ringFixTruthWalked(T, 0, "G05", 1000.0, 4600.0);
    EXPECT_DOUBLE_EQ(T.branches.at({0, "G05"}).back().last_tow, 4600.0);
    EXPECT_DOUBLE_EQ(T.branches.at({0, "G05"}).back().start_tow, 1000.0);
}

// ---- The slip detectors ----

TEST(NetworkStopReturn, TheDetectorsStartAnewOnlyWithTheTestAndBeyondTheCarry) {
    struct Case { const char* tag; double level; double stop_s; long long cleared; };
    for (const Case& c : {Case{"det_on", 0.001, kStopS, 1}, Case{"det_no_test", 0.0, kStopS, 0},
                          Case{"det_carried", 0.001, 630.0, 0}}) {
        WalkRun r(c.tag);
        r.seed();
        if (HasFatalFailure()) return;
        r.fx->setup().stations[0].if_slip = std::make_unique<IfPhaseSlipDetector>(r.loaded.config, r.lm);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        r.fx->ctx().carry.ring_fix->max_gap_s = 900.0;
        r.fx->ctx().carry.ring_fix->network_stop_s = 300.0;
        r.fx->ctx().carry.ring_fix->network_stop_test_level = c.level;
        r.back(c.stop_s, c.stop_s);
        EXPECT_EQ(r.state().stops, 1) << c.tag;
        EXPECT_EQ(r.state().detectors_cleared, c.cleared) << c.tag;
        EXPECT_TRUE(r.state().detectors_before.empty()) << c.tag << ": nobody asks the stations";
    }
}

// Where the test asks the stations whether they moved, route D reads the moves over the stop from the detectors as they were.
TEST(NetworkStopReturn, TheDetectorsAreKeptOnceForRouteD) {
    struct Case { const char* tag; bool stations; std::size_t kept; };
    for (const Case& c : {Case{"keep_on", true, 1}, Case{"keep_no_question", false, 0}}) {
        WalkRun r(c.tag);
        r.seed();
        if (HasFatalFailure()) return;
        r.fx->setup().stations[0].if_slip = std::make_unique<IfPhaseSlipDetector>(r.loaded.config, r.lm);
        r.fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        r.fx->ctx().carry.ring_fix->max_gap_s = 900.0;
        r.fx->ctx().carry.ring_fix->network_stop_s = 300.0;
        r.fx->ctx().carry.ring_fix->network_stop_test_level = 0.001;
        r.fx->ctx().carry.ring_fix->network_stop_test_stations = c.stations;
        r.back(kStopS, kStopS);
        EXPECT_EQ(r.state().detectors_cleared, 1) << c.tag << ": they start anew all the same";
        EXPECT_EQ(r.state().detectors_before.size(), c.kept) << c.tag;
    }
}

// ---- The run-end line and the loader ----

TEST(NetworkStopReturn, TheRunEndLineCountsTheArcs) {
    StopReturnState s;
    EXPECT_EQ(stopReturnRunEndText(300.0, s), "no time of 300 s or more without an epoch: no accumulator walked.");
    s.stops = 2;
    s.longest_s = 3630.0;
    s.arcs = 700;
    s.arcs_through = 610;
    s.arcs_set = 88;
    s.arcs_no_orbit = 2;
    s.steps = 80000;
    s.detectors_cleared = 57;
    EXPECT_EQ(stopReturnRunEndText(300.0, s),
              "2 stops of 300 s or more without an epoch (the longest 3630 s): of 700 arc(s) live before them, 610 walked "
              "through, 88 ended at the horizon, 2 without an orbit; 80000 step(s); 57 slip detector(s) started anew.");
}

TEST(NetworkStopReturn, TheKeyLoadsDefaultOff) {
    const TestSupport::LoadedConfig off = TestSupport::loadNetworkConfigCapturing("stopwalk_cfg_off", "");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_FALSE(off.config.getNetworkConfig().stop_windup_walk);
    const TestSupport::LoadedConfig on =
        TestSupport::loadNetworkConfigCapturing("stopwalk_cfg_on", "    \"stop_windup_walk\": true,\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().stop_windup_walk);
}
