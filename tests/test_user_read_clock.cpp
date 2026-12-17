/**
 * @file test_user_read_clock.cpp
 * @brief The clock a user reads across a change of the broadcast record a network clock is stamped
 *        with (realtime/UserReadClock.hpp), and the user's step tests across such a change.
 *
 * On a network product stamped with a broadcast record ("sp3+brdc:" and "brdc:" products), the
 * correction c0 steps by the old record's clock less the new one's when the stamp moves to a new
 * record, while the clock the user applies (record plus correction) does not move.  The user's step
 * tests follow the correction from epoch to epoch; they read it against the record of their history.
 *
 * The cases lock:
 *  - the function: no stamp, the same record, or a record not held returns the correction as it is;
 *    a record change returns it against the earlier record (the clock difference of the two records,
 *    to the bit of the store's own evaluation); the stamp rule (a clock stamped on its own);
 *  - the history re-base: no stamp moves nothing (the precise products, byte-identical); a record
 *    change moves each entry by the record step at its own time, times the clock's coefficient; a
 *    record not held leaves the history as it is and says so;
 *  - at the engine's seams, seven GPS satellites switching record at once, their corrections stepping
 *    by the record difference: a datum change at the switch keeps every satellite, a single-satellite
 *    mark at the switch and one epoch after it keeps the marked satellite, and an unsettled satellite
 *    marked at the switch keeps its float with no step; no ambiguity is reset.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/BroadcastEphemerisTypes.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/AppliedCorrection.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "realtime/UnsettledFloat.hpp"
#include "realtime/UserReadClock.hpp"
#include "rinex/RinexParser.hpp"
#include "common/Constants.hpp"

#include <Eigen/Dense>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/ModelStack.hpp"        // syntheticObservation
#include "support/SsrStoreFixture.hpp"
#include "support/TestTempDir.hpp"       // per-process, per-test scratch directory

namespace fs = std::filesystem;

namespace GnssProcessor {

// House friend-shim idiom: expose only the engine seams this suite needs.
struct RecordSwitchTestAccess {
    static void initialize(RealTimeEngine& e, const SsrCorrectionStore& store) {
        e.product_parser_ = std::make_unique<ProductParser>(e.config_, e.log_manager_);
        e.rinex_parser_ = std::make_unique<RinexParser>(e.config_, e.log_manager_, *e.product_parser_);
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.ppp_model_ = std::make_unique<PppModel>(e.config_, *e.product_parser_, e.log_manager_, *e.rinex_parser_);
        e.meas_model_ = std::make_unique<MeasurementModel>(*e.state_manager_, *e.ppp_model_, e.config_,
                                                           e.log_manager_);
        e.ssr_store_override_ = &store;
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    static long long rebased(const RealTimeEngine& e) { return e.rec_hist_rebased_; }
    static long long unknown(const RealTimeEngine& e) { return e.rec_hist_unknown_; }
    /// One epoch of the phase reactions, in the engine's order.
    static void react(RealTimeEngine& e, const std::vector<PppObservation>& obs) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = obs;
        ctx.current_time = obs.front().time;
        e.reactToDatumChange_(ctx);
        e.keepUnsteppedMarks_(ctx);
        e.keepUnsettledFloat_(ctx);
        e.resetOnPhaseBiasDisc(ctx);
    }
};

namespace {

constexpr int    kWeek       = 2418;
constexpr double kStartTow   = 1000.0;   // the product's first epoch
constexpr double kToeTow     = 1200.0;   // both records' toe and toc
constexpr int    kOldIode    = 40;
constexpr int    kNewIode    = 41;
constexpr double kFloatStd   = 0.1;      // m: an ambiguity as it is added
constexpr double kOwnVariance = 3.6e-4;  // m2: a held ambiguity's own variance

LiveEphemerisStore& eph() { return LiveEphemerisStore::getInstance(); }

/// A healthy GPS record of @p sat with a plausible orbit; toc = toe = kToeTow.
BroadcastEphemeris gpsRecord(const std::string& sat, int iode, double af0) {
    BroadcastEphemeris e;
    e.satellite = sat;
    e.system    = System::GPS;
    e.iode      = iode;
    KeplerianEphemeris& k = e.kepler;
    k.toe    = GnssTime{ kWeek, kToeTow };
    k.toc    = GnssTime{ kWeek, kToeTow };
    k.sqrt_a = 5153.7;
    k.e      = 0.01;
    k.i0     = 0.96;
    k.m0     = 0.3 + 0.1 * (sat.back() - '0');
    k.omega0 = 1.1;
    k.omega  = 0.4;
    k.af0    = af0;
    return e;
}

/// The old and the new record of @p sat; the new clock differs by (1 + @p k) ns, a step of about
/// 0.3 (1 + k) m, so the steps of two satellites differ by far more than any keep bound.
void installRecords(const std::string& sat, int k) {
    eph().insertTransmitted(gpsRecord(sat, kOldIode, 1.0e-4));
    eph().insertTransmitted(gpsRecord(sat, kNewIode, 1.0e-4 + (1.0 + k) * 1.0e-9));
}

/// A loadable network configuration whose built-in user differences between satellites and takes
/// only integer-flagged biases; @p closed_loop is spliced into network.closed_loop.
std::string networkConfig(const std::string& closed_loop) {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "uncombined_enabled": true},
        "estimation": {"ambiguity_resolution": {"mode": 0, "hold_variance": 1.0e-7}},
        "filter": {"initial_std": {"ambiguity": 100.0}},
        "network": {
            "clock_datum_station": "AAAA",
            "require_signal_integer_for_ar": true,
            "closed_loop": {)") + closed_loop + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

bool loadNetwork(GnssConfig& cfg, LogManager& log, const std::string& closed_loop) {
    const fs::path p = gnss_test::tempDir() / "record_switch.json";
    { std::ofstream out(p); out << networkConfig(closed_loop); }
    const bool loaded = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return loaded;
}

/// A user engine on a correction store of its own whose clocks are stamped with a broadcast record.
class RecordSwitchEngine : public ::testing::Test {
protected:
    LogManager log;
    std::unique_ptr<GnssConfig> config;
    SsrCorrectionStore store;
    gnss_test::SsrStoreState wire;
    std::vector<std::string> sats;
    std::unique_ptr<RealTimeEngine> engine;
    int epoch = 0;

    void SetUp() override { resetEph(); }
    void TearDown() override { resetEph(); }
    static void resetEph() {
        eph().clear();
        eph().setGalileoSource(LiveEphemerisStore::GalileoNavSource::Any);
        eph().setKeepEarlierRecord(false);
    }

    void build(const std::string& closed_loop, const std::vector<std::string>& satellites) {
        GnssConfig producer;
        ASSERT_TRUE(loadNetwork(producer, log, closed_loop));
        config = std::make_unique<GnssConfig>(producer.deriveClosedLoopConsumerConfig());
        ASSERT_TRUE(config->enableBetweenSatelliteSd());
        engine = std::make_unique<RealTimeEngine>(*config, log);
        RecordSwitchTestAccess::initialize(*engine, store);
        sats = satellites;
        wire = gnss_test::networkSsrState(sats, 0, GnssTime{ kWeek, kStartTow });
        int k = 0;
        for (const auto& sat : sats) {
            installRecords(sat, k++);
            wire.sats.at(sat).clock_iode = kOldIode;
            for (const char* sig : { "L1C", "L2W" })
                states().addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 10.0, kFloatStd);
        }
    }

    StateManager& states() { return RecordSwitchTestAccess::states(*engine); }
    int index(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }

    /// One user epoch on the stream as it stands; then the stream is 30 s on.
    void step() {
        gnss_test::writeSsrState(store, wire);
        std::vector<PppObservation> obs;
        for (const auto& sat : sats)
            obs.push_back(gnss_test::syntheticObservation(sat, System::GPS, { "L1C", "L2W" }, epoch));
        RecordSwitchTestAccess::react(*engine, obs);
        ++epoch;
        gnss_test::advanceSsrEpoch(wire, 30.0);
    }

    /// The record step of @p sat at the stream's epoch (the old record's clock less the new one's).
    double recordStep(const std::string& sat) {
        const auto s = eph().recordStepMetres(sat, wire.epoch, kOldIode, kNewIode, false);
        EXPECT_TRUE(s.has_value()) << sat;
        return s.value_or(0.0);
    }

    /// The network switches the stamp of @p switching to the new record at this epoch: the
    /// correction steps by the record difference, the clock a user applies does not move.
    void switchRecords(const std::vector<std::string>& switching) {
        for (const auto& sat : switching) {
            wire.sats.at(sat).c0_m += recordStep(sat);
            wire.sats.at(sat).clock_iode = kNewIode;
        }
    }

    void mark(const std::string& sat) {
        for (const char* sig : { "L1C", "L2W" }) gnss_test::bumpPhaseDiscontinuity(wire, sat, sig);
    }

    void flag(const std::string& sat, bool up) {
        for (auto& [sig, p] : wire.sats.at(sat).phase) p.signal_integer = up;
    }

    int resets(const std::string& sat) {
        const double reset_var = config->getAmbiguityStd() * config->getAmbiguityStd();
        int n = 0;
        for (const char* sig : { "L1C", "L2W" })
            if (std::abs(states().getStateVariance(index(sat, sig)) - reset_var) < 1e-6 * reset_var) ++n;
        return n;
    }

    int resetsAll() {
        int n = 0;
        for (const auto& sat : sats) n += resets(sat);
        return n;
    }

    void setAmbiguities(double variance) {
        Eigen::MatrixXd P = states().getCovariance();
        for (const auto& sat : sats)
            for (const char* sig : { "L1C", "L2W" }) {
                const int i = index(sat, sig);
                P.row(i).setZero();
                P.col(i).setZero();
                P(i, i) = variance;
            }
        states().setCovariance(P);
    }

    /// The scene's record steps differ between satellites by far more than any keep bound, so a test
    /// that read the correction alone would refuse.
    void expectStepsSpread(const std::vector<std::string>& switching) {
        double lo = 1e9, hi = -1e9;
        for (const auto& sat : switching) {
            const double s = recordStep(sat);
            lo = std::min(lo, s);
            hi = std::max(hi, s);
        }
        EXPECT_GT(std::abs(lo), 0.2);
        EXPECT_GT(hi - lo, 1.0);
    }
};

const std::vector<std::string> kSeven{ "G02", "G05", "G07", "G12", "G15", "G24", "G27" };

}  // namespace

// ---------------------------------------------------------------------------
// The function.

TEST(UserReadClock, TheStampRuleTakesAClockStampedOnItsOwn) {
    EXPECT_EQ(ownClockStamp(-1, 41), 41) << "a network clock without an orbit, stamped";
    EXPECT_EQ(ownClockStamp(-1, -1), -1) << "a precise product";
    EXPECT_EQ(ownClockStamp(41, 41), -1) << "a decoded stream's clock inherits its orbit's IODE";
}

TEST(UserReadClock, TheClockCoefficientOfEachForm) {
    for (const KeepTestForm f : { KeepTestForm::ClockPlusBias, KeepTestForm::Applied, KeepTestForm::AppliedIonoFree })
        EXPECT_NEAR(keepTestCorrectionM(1.25, 0.5, f) - keepTestCorrectionM(1.0, 0.5, f),
                    0.25 * keepTestClockCoefficient(f), 1e-12) << keepTestFormName(f);
}

TEST_F(RecordSwitchEngine, WithoutAStampOrARecordChangeTheCorrectionIsReturnedAsItIs) {
    installRecords("G05", 2);
    const GnssTime t{ kWeek, kStartTow };
    bool unknown = true;
    EXPECT_EQ(userReadClockM(eph(), "G05", t, 1.5, -1, kOldIode, false, &unknown), 1.5);
    EXPECT_FALSE(unknown);
    EXPECT_EQ(userReadClockM(eph(), "G05", t, 1.5, kNewIode, -1, false), 1.5);
    EXPECT_EQ(userReadClockM(eph(), "G05", t, 1.5, kNewIode, kNewIode, true), 1.5);
    EXPECT_EQ(userReadClockM(eph(), "G05", t, 1.5, kNewIode, 77, false, &unknown), 1.5) << "77 is not held";
    EXPECT_TRUE(unknown);
}

TEST_F(RecordSwitchEngine, ARecordChangeReturnsTheCorrectionAgainstTheEarlierRecord) {
    installRecords("G05", 2);   // the new clock 3 ns later
    const GnssTime t{ kWeek, kStartTow };
    const double step = 3.0e-9 * Constants::SPEED_OF_LIGHT;
    // The same toe and orbit in both records: the clock difference is af0's, the radial change none.
    EXPECT_NEAR(*eph().recordStepMetres("G05", t, kOldIode, kNewIode, false), -step, 1e-6);
    EXPECT_NEAR(*eph().recordStepMetres("G05", t, kOldIode, kNewIode, true), -step, 1e-6);
    // The network's correction stamped with the new record is the old one plus the step.
    const double c0_old = 0.75;
    const double c0_new = c0_old - step;
    EXPECT_NEAR(userReadClockM(eph(), "G05", t, c0_new, kNewIode, kOldIode, false), c0_old, 1e-6);
}

TEST_F(RecordSwitchEngine, AHistoryWithoutAStampIsNotMoved) {
    installRecords("G05", 2);
    std::array<std::pair<double, double>, 2> h{ { { 3.0, 0.125 }, { 2.0, 0.25 } } };
    const auto before = h;
    int rec = -1;
    EXPECT_EQ(rebaseHistoryToRecord(eph(), "G05", h, 2, rec, -1, 1.0, false), HistoryRebase::None);
    EXPECT_EQ(rec, -1);
    EXPECT_EQ(h, before) << "to the bit";
    rec = kOldIode;
    EXPECT_EQ(rebaseHistoryToRecord(eph(), "G05", h, 2, rec, kOldIode, 1.0, false), HistoryRebase::None);
    EXPECT_EQ(h, before);
}

TEST_F(RecordSwitchEngine, AHistoryIsMovedByTheRecordStepAtEachEntrysTime) {
    installRecords("G05", 2);
    const double t1 = kWeek * 604800.0 + kStartTow, t0 = t1 + 30.0;
    for (const double coeff : { 1.0, kSatClockPartial }) {
        std::array<std::pair<double, double>, 2> h{ { { t0, 0.125 }, { t1, 0.25 } } };
        int rec = kOldIode;
        EXPECT_EQ(rebaseHistoryToRecord(eph(), "G05", h, 2, rec, kNewIode, coeff, false), HistoryRebase::Rebased);
        EXPECT_EQ(rec, kNewIode);
        const double step0 = *eph().recordStepMetres("G05", GnssTime{ kWeek, kStartTow + 30.0 }, kOldIode, kNewIode, false);
        const double step1 = *eph().recordStepMetres("G05", GnssTime{ kWeek, kStartTow }, kOldIode, kNewIode, false);
        EXPECT_NEAR(h[0].second, 0.125 + coeff * step0, 1e-9);
        EXPECT_NEAR(h[1].second, 0.25 + coeff * step1, 1e-9);
        EXPECT_EQ(h[0].first, t0);
    }
    std::array<std::pair<double, double>, 2> h{ { { t0, 0.125 }, { t1, 0.25 } } };
    const auto before = h;
    int rec = kOldIode;
    EXPECT_EQ(rebaseHistoryToRecord(eph(), "G05", h, 2, rec, 77, 1.0, false), HistoryRebase::Unknown);
    EXPECT_EQ(h, before) << "a record not held leaves the history as it was";
    EXPECT_EQ(rec, 77);
}

// ---------------------------------------------------------------------------
// The step tests, seven GPS satellites switching record at once.

TEST_F(RecordSwitchEngine, ADatumChangeAtASevenSatelliteRecordSwitchKeepsEverySatellite) {
    std::vector<std::string> eight = kSeven;
    eight.push_back("G30");
    build(R"("datum_change_keep_holds": true)", eight);
    if (HasFatalFailure()) return;
    step();
    step();
    expectStepsSpread(kSeven);
    switchRecords(kSeven);
    for (const auto& sat : sats) {
        wire.sats.at(sat).c0_m += 0.5;
        gnss_test::bumpClockDiscontinuity(wire, sat);
    }
    step();
    const auto& c = engine->datumHoldCounters();
    EXPECT_EQ(c.changes_met, 1);
    EXPECT_EQ(c.sats_kept, 8);
    EXPECT_EQ(c.sats_refused, 0);
    EXPECT_LT(c.max_residual_m, 1e-6);
    EXPECT_EQ(resetsAll(), 0);
    EXPECT_EQ(RecordSwitchTestAccess::rebased(*engine), 14) << "seven satellites, two signals";
    EXPECT_EQ(RecordSwitchTestAccess::unknown(*engine), 0);
}

TEST_F(RecordSwitchEngine, ASingleMarkAtASevenSatelliteRecordSwitchAndAfterItIsKept) {
    std::vector<std::string> eight = kSeven;
    eight.push_back("G30");
    build(R"("mark_keep_unstepped": true)", eight);
    if (HasFatalFailure()) return;
    step();
    step();
    expectStepsSpread(kSeven);
    switchRecords(kSeven);
    // The others' clocks move by fractions of a millimetre, the test's scale (a zero spread has none).
    const std::map<std::string, double> sub_mm{ { "G02", -0.4e-3 }, { "G12", -0.2e-3 }, { "G24", 0.1e-3 },
                                                { "G27", 0.3e-3 }, { "G30", 0.5e-3 } };
    for (const auto& [sat, d] : sub_mm) wire.sats.at(sat).c0_m += d;
    mark("G05");                 // a mark of its own at the switch
    step();
    const auto& c = engine->markKeepCounters();
    EXPECT_EQ(c.epochs_marked, 1);
    EXPECT_EQ(c.sats_kept, 1);
    EXPECT_EQ(c.sats_refused, 0);
    mark("G07");                 // and one epoch after it: the history spans the switch
    step();
    EXPECT_EQ(c.epochs_marked, 2);
    EXPECT_EQ(c.sats_kept, 2);
    EXPECT_EQ(c.sats_refused, 0);
    EXPECT_EQ(resetsAll(), 0);
    EXPECT_EQ(RecordSwitchTestAccess::rebased(*engine), 14);
}

TEST_F(RecordSwitchEngine, AnUnsettledSatelliteMarkedAtASevenSatelliteRecordSwitchKeepsItsFloat) {
    build(R"("unsettled_float": "step_variance")", kSeven);
    if (HasFatalFailure()) return;
    flag("G27", false);
    step();
    mark("G27");
    step();
    ASSERT_EQ(engine->unsettledFloatCounters().reset_no_history, 1);
    setAmbiguities(kOwnVariance);
    expectStepsSpread(kSeven);
    switchRecords(kSeven);
    mark("G27");
    step();
    const auto& c = engine->unsettledFloatCounters();
    EXPECT_EQ(c.entered, 1);
    EXPECT_EQ(c.epochs_kept, 1);
    EXPECT_EQ(c.reset_over_bound, 0);
    EXPECT_LT(c.max_abs_step_kept_m, 1e-6);
    EXPECT_EQ(resetsAll(), 0);
    EXPECT_EQ(RecordSwitchTestAccess::rebased(*engine), 7) << "one pair a satellite";
}

}  // namespace GnssProcessor
