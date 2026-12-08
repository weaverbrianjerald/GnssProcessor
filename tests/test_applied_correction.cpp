/**
 * @file test_applied_correction.cpp
 * @brief The satellite correction a phase row applies (realtime/AppliedCorrection.hpp), and the
 *        three step tests of the user engine that read it.
 *
 * The phase row applies the stream's phase bias less its clock correction.  The keep-holds check of
 * a datum change and the keep check of a single-satellite mark were built on their sum;
 * @c network.closed_loop.keep_tests_applied_correction gives them the difference.  The unsettled
 * float reads the difference always.
 *
 * The cases lock:
 *  - the function: alike is no step, oppositely is twice the step, and the form as built is the sum,
 *    to the bit;
 *  - the key's default (false), that the loader reads it and that the derived user sees it;
 *  - at the engine's seams, on a correction store and a state manager: a satellite whose clock and
 *    bias move together is refused as built and kept with the key, one whose clock and bias move
 *    oppositely the other way round, at a datum change and at a single-satellite mark;
 *  - the unsettled float: alike is no step, oppositely is twice the step;
 *  - a satellite held when it turns unsettled is reset and counted, the other held satellites stand,
 *    and the same satellite is kept at its next mark.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/AppliedCorrection.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "support/ModelStack.hpp"        // syntheticObservation
#include "support/SsrStoreFixture.hpp"
#include "support/TestTempDir.hpp"       // per-process, per-test scratch directory

namespace fs = std::filesystem;

namespace GnssProcessor {

// House friend-shim idiom: expose only the engine seams this suite needs.
struct StepTestsTestAccess {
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

constexpr double kHoldVariance = 1.0e-7;
constexpr double kFloatStd = 0.1;        // m: an ambiguity as it is added
constexpr double kOwnVariance = 3.6e-4;  // m2: a held ambiguity's own variance (the receiver-wide part)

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

/// Loads @ref networkConfig into @p cfg.
bool loadNetwork(GnssConfig& cfg, LogManager& log, const std::string& closed_loop) {
    const fs::path p = gnss_test::tempDir() / "step_tests.json";
    { std::ofstream out(p); out << networkConfig(closed_loop); }
    const bool loaded = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return loaded;
}

/// A user engine on a correction store of its own, with two converged ambiguities a satellite.
class StepTestsEngine : public ::testing::Test {
protected:
    LogManager log;
    std::unique_ptr<GnssConfig> config;
    SsrCorrectionStore store;
    gnss_test::SsrStoreState wire;
    std::vector<std::string> sats;
    std::unique_ptr<RealTimeEngine> engine;
    int epoch = 0;

    void build(const std::string& closed_loop, const std::vector<std::string>& satellites) {
        GnssConfig producer;
        ASSERT_TRUE(loadNetwork(producer, log, closed_loop));
        config = std::make_unique<GnssConfig>(producer.deriveClosedLoopConsumerConfig());
        ASSERT_TRUE(config->enableBetweenSatelliteSd());
        ASSERT_TRUE(config->networkRequireSignalIntegerForAr());
        ASSERT_DOUBLE_EQ(config->getArHoldVariance(), kHoldVariance);
        ASSERT_GT(config->getAmbiguityStd(), 10.0 * kFloatStd);
        engine = std::make_unique<RealTimeEngine>(*config, log);
        StepTestsTestAccess::initialize(*engine, store);
        sats = satellites;
        wire = gnss_test::networkSsrState(sats, 0, GnssTime{ 2418, 1000.0 });
        for (const auto& sat : sats)
            for (const char* sig : { "L1C", "L2W" })
                states().addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 10.0, kFloatStd);
    }

    StateManager& states() { return StepTestsTestAccess::states(*engine); }
    int index(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }

    /// One user epoch on the stream as it stands; then the stream is 30 s on.
    void step() {
        gnss_test::writeSsrState(store, wire);
        std::vector<PppObservation> obs;
        for (const auto& sat : sats)
            obs.push_back(gnss_test::syntheticObservation(sat, System::GPS, { "L1C", "L2W" }, epoch));
        StepTestsTestAccess::react(*engine, obs);
        ++epoch;
        gnss_test::advanceSsrEpoch(wire, 30.0);
    }

    /// Moves a satellite's clock by @p clock_m and both its phase biases by @p bias_m.
    void move(const std::string& sat, double clock_m, double bias_m) {
        wire.sats.at(sat).c0_m += clock_m;
        for (auto& [sig, p] : wire.sats.at(sat).phase) p.bias_m += bias_m;
    }

    /// The network's mark: both phase counters of a satellite step.
    void mark(const std::string& sat) {
        for (const char* sig : { "L1C", "L2W" }) gnss_test::bumpPhaseDiscontinuity(wire, sat, sig);
    }

    /// Both integer flags of a satellite, up or down.
    void flag(const std::string& sat, bool up) {
        for (auto& [sig, p] : wire.sats.at(sat).phase) p.signal_integer = up;
    }

    /// How many of a satellite's two ambiguities stand at the reset's variance.
    int resets(const std::string& sat) {
        const double reset_var = config->getAmbiguityStd() * config->getAmbiguityStd();
        int n = 0;
        for (const char* sig : { "L1C", "L2W" })
            if (std::abs(states().getStateVariance(index(sat, sig)) - reset_var) < 1e-6 * reset_var) ++n;
        return n;
    }

    /// Every ambiguity at @p variance, without correlations.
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

    /// Holds the pair (@p a, @p b): on both signals the variance of the difference becomes the hold's.
    void hold(const std::string& a, const std::string& b) {
        Eigen::MatrixXd P = states().getCovariance();
        for (const char* sig : { "L1C", "L2W" }) {
            const int i = index(a, sig), j = index(b, sig);
            P(i, j) = P(j, i) = 0.5 * (P(i, i) + P(j, j) - kHoldVariance);
        }
        states().setCovariance(P);
    }

    /// The variance of the difference of two satellites' ambiguities of a signal.
    double difference(const std::string& a, const std::string& b, const std::string& sig) {
        const Eigen::MatrixXd P = states().getCovariance();
        const int i = index(a, sig), j = index(b, sig);
        return P(i, i) + P(j, j) - 2.0 * P(i, j);
    }

    /// A datum change (every clock moves by half a metre, every clock counter steps) at which G05's
    /// clock and bias also move together by 0.2 m, and G07's move oppositely by 0.2 m.
    void datumChange(bool applied) {
        build(std::string(R"("datum_change_keep_holds": true)")
                  + (applied ? R"(, "keep_tests_applied_correction": true)" : ""),
              { "G02", "G05", "G07", "G12", "G15", "G24" });
        if (HasFatalFailure()) return;
        step();
        step();
        for (const auto& sat : sats) {
            move(sat, 0.5, 0.0);
            gnss_test::bumpClockDiscontinuity(wire, sat);
        }
        move("G05", 0.2, 0.2);
        move("G07", 0.2, -0.2);
        step();
        const auto& c = engine->datumHoldCounters();
        EXPECT_EQ(c.changes_met, 1);
        EXPECT_EQ(c.sats_kept, 5);
        EXPECT_EQ(c.sats_refused, 1);
        EXPECT_EQ(c.refused_over_bound, 1);
        for (const char* sat : { "G02", "G12", "G15", "G24" }) EXPECT_EQ(resets(sat), 0) << sat;
    }

    /// A mark on G05 and G07 among eight satellites: G05's clock and bias move together by 5 cm,
    /// G07's oppositely; the others' clocks move by a fraction of a millimetre, the test's scale.
    void singleMark(bool applied) {
        build(std::string(R"("mark_keep_unstepped": true)")
                  + (applied ? R"(, "keep_tests_applied_correction": true)" : ""),
              { "G02", "G05", "G07", "G12", "G15", "G24", "G27", "G30" });
        if (HasFatalFailure()) return;
        step();
        step();
        move("G02", -0.4e-3, 0.0);
        move("G12", -0.2e-3, 0.0);
        move("G24", 0.1e-3, 0.0);
        move("G27", 0.3e-3, 0.0);
        move("G30", 0.5e-3, 0.0);
        move("G05", 0.05, 0.05);
        move("G07", 0.05, -0.05);
        mark("G05");
        mark("G07");
        step();
        const auto& c = engine->markKeepCounters();
        EXPECT_EQ(c.epochs_marked, 1);
        EXPECT_EQ(c.sats_kept, 1);
        EXPECT_EQ(c.sats_refused, 1);
        EXPECT_EQ(c.refused_over_bound, 1);
        for (const char* sat : { "G02", "G12", "G15", "G24", "G27", "G30" }) EXPECT_EQ(resets(sat), 0) << sat;
    }

    /// Six settled satellites and G27 unsettled from its first epoch, marked at each; after the
    /// second epoch G27 has been reset once, for want of a history.
    void unsettledStart() {
        build(R"("unsettled_float": "step_variance")", { "G02", "G05", "G07", "G12", "G15", "G24", "G27" });
        if (HasFatalFailure()) return;
        flag("G27", false);
        step();
        mark("G27");
        step();
        EXPECT_EQ(engine->unsettledFloatCounters().reset_no_history, 1);
        EXPECT_EQ(engine->unsettledFloatCounters().epochs_kept, 0);
        EXPECT_EQ(resets("G27"), 2);
        setAmbiguities(kOwnVariance);
    }
};

}  // namespace

TEST(AppliedCorrection, TheRowAppliesTheBiasLessTheClock) {
    EXPECT_DOUBLE_EQ(appliedCorrectionM(2.0, 0.5), -1.5);
    EXPECT_DOUBLE_EQ(appliedCorrectionM(0.0, 0.5), 0.5);
    EXPECT_DOUBLE_EQ(appliedCorrectionM(2.0, 0.0), -2.0);
    const double c0 = 12.3, b = -0.45, d = 0.07;
    EXPECT_NEAR(appliedCorrectionM(c0 + d, b + d), appliedCorrectionM(c0, b), 1e-12) << "alike is no step";
    EXPECT_NEAR(appliedCorrectionM(c0 + d, b - d) - appliedCorrectionM(c0, b), -2.0 * d, 1e-12)
        << "oppositely is twice the step";
}

TEST(AppliedCorrection, TheKeepTestsFormAsBuiltIsTheSum) {
    for (const double c0 : { 12.3, -0.1, 1.0 / 3.0 })
        for (const double b : { -0.45, 0.7, 1.0e-4 / 3.0 }) {
            EXPECT_EQ(keepTestCorrectionM(c0, b, false), c0 + b) << "as built, to the bit";
            EXPECT_EQ(keepTestCorrectionM(c0, b, true), appliedCorrectionM(c0, b));
        }
}

TEST(AppliedCorrectionKey, TheLoaderReadsTheKeyAndTheUserSeesIt) {
    LogManager log;
    GnssConfig off;
    ASSERT_TRUE(loadNetwork(off, log, ""));
    EXPECT_FALSE(off.getNetworkConfig().closed_loop.keep_tests_applied_correction);
    EXPECT_FALSE(off.deriveClosedLoopConsumerConfig().getNetworkConfig().closed_loop.keep_tests_applied_correction);
    GnssConfig on;
    ASSERT_TRUE(loadNetwork(on, log, R"("keep_tests_applied_correction": true)"));
    EXPECT_TRUE(on.getNetworkConfig().closed_loop.keep_tests_applied_correction);
    EXPECT_TRUE(on.deriveClosedLoopConsumerConfig().getNetworkConfig().closed_loop.keep_tests_applied_correction);
    EXPECT_FALSE(on.deriveClosedLoopConsumerConfig().ssrMarkKeepUnstepped()) << "it arms neither keep test";
    EXPECT_FALSE(on.deriveClosedLoopConsumerConfig().ssrDatumChangeKeepHolds());
}

TEST_F(StepTestsEngine, ADatumChangeAsBuilt) {
    datumChange(false);
    if (HasFatalFailure()) return;
    EXPECT_EQ(resets("G05"), 2) << "its clock and bias moved together: the row did not move, yet it is reset";
    EXPECT_EQ(resets("G07"), 0) << "they moved oppositely: the row moved by 0.4 m, and it is kept";
}

TEST_F(StepTestsEngine, ADatumChangeOnTheAppliedCorrection) {
    datumChange(true);
    if (HasFatalFailure()) return;
    EXPECT_EQ(resets("G05"), 0) << "the row did not move";
    EXPECT_EQ(resets("G07"), 2) << "the row moved by 0.4 m";
}

TEST_F(StepTestsEngine, ASingleMarkAsBuilt) {
    singleMark(false);
    if (HasFatalFailure()) return;
    EXPECT_EQ(resets("G05"), 2) << "its clock and bias moved together: the row did not move, yet it is reset";
    EXPECT_EQ(resets("G07"), 0) << "they moved oppositely: the row moved by 10 cm, and it is kept";
}

TEST_F(StepTestsEngine, ASingleMarkOnTheAppliedCorrection) {
    singleMark(true);
    if (HasFatalFailure()) return;
    EXPECT_EQ(resets("G05"), 0) << "the row did not move";
    EXPECT_EQ(resets("G07"), 2) << "the row moved by 10 cm";
}

TEST_F(StepTestsEngine, TheUnsettledFloatTakesAClockAndABiasMovingAlikeForNoStep) {
    unsettledStart();
    if (HasFatalFailure()) return;
    move("G27", 0.05, 0.05);
    mark("G27");
    step();
    const auto& c = engine->unsettledFloatCounters();
    EXPECT_EQ(c.entered, 1);
    EXPECT_EQ(c.epochs_kept, 1);
    EXPECT_LT(c.max_abs_step_kept_m, 1e-9);
    EXPECT_NEAR(c.q_sum_m2, kUnsettledQFloorM * kUnsettledQFloorM, 1e-12);
    EXPECT_EQ(resets("G27"), 0) << "the kept pair is not left to the phase-bias reset";
}

TEST_F(StepTestsEngine, TheUnsettledFloatTakesAClockAndABiasMovingOppositelyForTwiceTheStep) {
    unsettledStart();
    if (HasFatalFailure()) return;
    move("G27", 0.05, -0.05);
    mark("G27");
    step();
    const auto& c = engine->unsettledFloatCounters();
    EXPECT_EQ(c.epochs_kept, 1);
    EXPECT_NEAR(c.max_abs_step_kept_m, 0.10, 1e-9);
    EXPECT_EQ(resets("G27"), 0);
}

TEST_F(StepTestsEngine, AHeldUnsettledPairIsResetOnceAndKeptAtItsNextMark) {
    unsettledStart();
    if (HasFatalFailure()) return;
    hold("G27", "G05");
    hold("G07", "G12");
    mark("G27");
    step();
    const auto& c = engine->unsettledFloatCounters();
    EXPECT_EQ(c.reset_held, 1);
    EXPECT_EQ(c.epochs_kept, 0);
    EXPECT_EQ(resets("G27"), 2) << "left to the phase-bias reset";
    for (const char* sat : { "G02", "G05", "G07", "G12", "G15", "G24" }) EXPECT_EQ(resets(sat), 0) << sat;
    for (const char* sig : { "L1C", "L2W" }) {
        EXPECT_NEAR(difference("G07", "G12", sig), kHoldVariance, 1e-12) << "the other held pair stands, " << sig;
        EXPECT_NEAR(states().getStateVariance(index("G05", sig)), kOwnVariance, 1e-12) << "its other end too, " << sig;
    }
    mark("G27");
    step();
    EXPECT_EQ(c.reset_held, 1) << "no longer held";
    EXPECT_EQ(c.entered, 1);
    EXPECT_EQ(c.epochs_kept, 1);
    EXPECT_EQ(c.reset_over_bound + c.reset_reference, 0);
}

}  // namespace GnssProcessor
