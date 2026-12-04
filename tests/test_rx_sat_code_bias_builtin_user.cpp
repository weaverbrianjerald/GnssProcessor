/**
 * @file test_rx_sat_code_bias_builtin_user.cpp
 * @brief The receiver-satellite code-bias family (card RSCB) on the network's built-in user, key
 *        network.closed_loop.rx_sat_code_bias (card RSCBU).
 *
 * The built-in user runs on the configuration derived from the network's
 * (GnssConfig::deriveClosedLoopConsumerConfig); the loader turns the family's own key off on a
 * network configuration, so before this key the family never reached the built-in user.  Tested here:
 *   - off (the default): neither the producer's nor the derived configuration carries the family,
 *     and the birth gate stays closed;
 *   - on: the derived configuration carries the family and the consumer-only mark, the producer's
 *     never does;
 *   - on the derived configuration a state is born only for a signal whose stream code bias is
 *     applied;
 *   - one (satellite, signal) state returns to the prior alone (StateManager);
 *   - the engine's code-bias discontinuity reaction returns the state of the stepping pair to the
 *     prior, counted as a discontinuity, and leaves the satellite's other signal alone; without the
 *     key the same step touches no state of the family.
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
#include "realtime/RealTimeEngine.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "support/ModelStack.hpp"
#include "support/SsrStoreFixture.hpp"
#include "support/TestTempDir.hpp"

namespace GnssProcessor {

// House friend-shim idiom: expose only the engine seams this suite needs.
struct RxSatCodeBiasUserTestAccess {
    static void initialize(RealTimeEngine& e, const SsrCorrectionStore& store) {
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.ssr_store_override_ = &store;
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    /// One epoch of the code-bias reaction over @p obs.
    static void react(RealTimeEngine& e, const PppObservation& obs) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = { obs };
        ctx.current_time = obs.time;
        e.reinflateOnCodeBiasDisc(ctx);
    }
};

}  // namespace GnssProcessor

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// A minimal loadable PPP-RTK network configuration; @p closed_loop is spliced into the
/// network's closed_loop object.
std::string networkConfig(const std::string& closed_loop) {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                       "uncombined_enabled": true},
        "estimation": {"estimate_ifb": true, "ambiguity_resolution": {"mode": 0},
                       "between_satellite_sd": {"enabled": false}},
        "network": {
            "clock_datum_station": "AAAA",
            "closed_loop": {)") + closed_loop + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

/// The network configuration loaded through the loader.
GnssConfig load(const std::string& closed_loop, const std::string& tag) {
    const fs::path p = gnss_test::tempDir() / ("rscbu_" + tag + ".json");
    { std::ofstream out(p); out << networkConfig(closed_loop); }
    LogManager log;
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(p.string(), log)) << tag;
    std::error_code ec;
    fs::remove(p, ec);
    return cfg;
}

const std::string kOn = R"("rx_sat_code_bias": true)";

/// The run-start table's line of the family for a configuration.
std::string familyLine(const GnssConfig& cfg) {
    LogManager lm;
    StateManager sm{ 5, lm, cfg };
    return sm.familiesAsArmed()[1 + static_cast<std::size_t>(StateFamily::RxSatCodeBias)];
}

}  // namespace

TEST(RxSatCodeBiasBuiltinUserTest, OffNeitherConfigurationCarriesTheFamily) {
    const GnssConfig cfg = load("", "off");
    EXPECT_FALSE(cfg.getNetworkConfig().closed_loop.rx_sat_code_bias);
    EXPECT_FALSE(cfg.estimateRxSatCodeBias());
    EXPECT_FALSE(cfg.userRxSatCodeBiasArmed());
    const GnssConfig consumer = cfg.deriveClosedLoopConsumerConfig();
    EXPECT_FALSE(consumer.estimateRxSatCodeBias());
    EXPECT_FALSE(consumer.userRxSatCodeBiasArmed());
    EXPECT_NE(familyLine(consumer).find("born no"), std::string::npos) << familyLine(consumer);
}

TEST(RxSatCodeBiasBuiltinUserTest, OnTheDerivedConsumerCarriesTheFamilyAndTheProducerNever) {
    const GnssConfig cfg = load(kOn, "on");
    ASSERT_TRUE(cfg.isNetworkMode());
    EXPECT_TRUE(cfg.getNetworkConfig().closed_loop.rx_sat_code_bias);
    // The producer: off, its birth gate closed.
    EXPECT_FALSE(cfg.estimateRxSatCodeBias());
    EXPECT_FALSE(cfg.userRxSatCodeBiasArmed());
    EXPECT_NE(familyLine(cfg).find("born no"), std::string::npos) << familyLine(cfg);
    // The derived consumer: a single-receiver PPP-RTK user, with the family and the mark, the
    // gate open.
    const GnssConfig consumer = cfg.deriveClosedLoopConsumerConfig();
    EXPECT_FALSE(consumer.isNetworkMode());
    EXPECT_TRUE(consumer.estimateRxSatCodeBias());
    EXPECT_TRUE(consumer.userRxSatCodeBiasArmed());
    EXPECT_NE(familyLine(consumer).find("born yes"), std::string::npos) << familyLine(consumer);
    // The family's own keys are read as configured.
    EXPECT_EQ(consumer.getRxSatCodeBiasSystems(), (std::vector<std::string>{ "GPS" }));
    EXPECT_DOUBLE_EQ(consumer.getInitialStd().rx_sat_code_bias, 0.15);
    EXPECT_DOUBLE_EQ(consumer.getProcessNoise().rx_sat_code_bias, 1.0e-10);
}

TEST(RxSatCodeBiasBuiltinUserTest, TheConsumerBirthsAStateOnlyForASignalWhoseStreamCodeBiasIsApplied) {
    const GnssConfig cfg = load(kOn, "birth");
    const GnssConfig consumer = cfg.deriveClosedLoopConsumerConfig();
    ASSERT_TRUE(consumer.userRxSatCodeBiasArmed());
    LogManager log;
    ProductParser products(consumer, log);
    RinexParser rinex(consumer, log, products);
    StateManager states(5, log, consumer);
    PppModel ppp(consumer, products, log, rinex);
    MeasurementModel model(states, ppp, consumer, log);
    SsrCorrectionStore store;
    model.setSsrStore(&store);
    Eigen::VectorXd x = states.getStateVector();
    x.segment<3>(states.getPositionIndex()) = Eigen::Vector3d(6378137.0, 0.0, 0.0);
    states.setStateVector(x);

    // G12: the stream carries the code bias of C1C only.
    SsrHeader header;
    SsrCodeBias cb;
    cb.sat = "G12";
    cb.bias_per_signal["C1C"] = 0.1;
    cb.received_time = GnssTime{ 2418, 1000.0 };
    store.pushCodeBias(cb, header);
    const PppObservation o =
        gnss_test::syntheticObservation("G12", System::GPS, { "C1C", "L1C", "C2W", "L2W" }, 0);
    (void)model.computeMeasurementUpdate({ o }, states.getStateVector());

    EXPECT_GE(states.getRxSatCodeBiasIndex("G12|C1C"), 0);
    EXPECT_LT(states.getRxSatCodeBiasIndex("G12|C2W"), 0) << "no stream code bias, no state";
    EXPECT_EQ(states.rxSatCodeBiasCounters().born, 1);
}

TEST(RxSatCodeBiasBuiltinUserTest, OnePairReturnsToThePriorAndTheSatellitesOtherSignalIsKept) {
    const GnssConfig cfg = load(kOn, "pair").deriveClosedLoopConsumerConfig();
    LogManager lm;
    StateManager sm{ 5, lm, cfg };
    const auto a = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C1C"));
    const auto b = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C2W"));
    Eigen::VectorXd x = sm.getStateVector();
    Eigen::MatrixXd P = sm.getCovariance();
    x(a) = 0.12;  x(b) = -0.07;
    P(a, a) = 0.0004; P(b, b) = 0.0009; P(a, b) = P(b, a) = 0.0002; P(a, 0) = P(0, a) = 0.0001;
    sm.setStateVector(x);
    sm.setCovariance(P);

    EXPECT_TRUE(sm.resetRxSatCodeBiasStateToPrior("G05|C1C"));
    const double prior = cfg.getInitialStd().rx_sat_code_bias;
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, a), prior * prior);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, b), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(0, a), 0.0);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(b), -0.07);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(b, b), 0.0009);
    EXPECT_EQ(sm.rxSatCodeBiasCounters().reset, 1);
    EXPECT_EQ(sm.rxSatCodeBiasCounters().reset_satellites, 1);
    EXPECT_FALSE(sm.resetRxSatCodeBiasStateToPrior("G07|C1C")) << "no such state";
    EXPECT_EQ(sm.rxSatCodeBiasCounters().reset, 1);
}

namespace {

/// The engine over @p cfg (held by reference: it outlives the engine) with converged states of G05 C1C and C2W, the stream at its first
/// sighting (counters recorded), then a step of the C1C counter; returns the engine.
std::unique_ptr<RealTimeEngine> stepC1C(GnssConfig& cfg, LogManager& log, SsrCorrectionStore& store,
                                        Eigen::Index& a, Eigen::Index& b) {
    auto engine = std::make_unique<RealTimeEngine>(cfg, log);
    RxSatCodeBiasUserTestAccess::initialize(*engine, store);
    StateManager& sm = RxSatCodeBiasUserTestAccess::states(*engine);
    a = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C1C"));
    b = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C2W"));
    Eigen::VectorXd x = sm.getStateVector();
    Eigen::MatrixXd P = sm.getCovariance();
    x(a) = 0.11;  x(b) = 0.04;
    P(a, a) = 0.0004; P(b, b) = 0.0004;
    sm.setStateVector(x);
    sm.setCovariance(P);

    gnss_test::SsrStoreState st = gnss_test::networkSsrState({ "G05" });
    gnss_test::writeSsrState(store, st);
    PppObservation o{};
    o.satellite = "G05";
    o.system = System::GPS;
    o.time = st.epoch;
    o.modeled["C1C"] = 2.2e7;
    o.modeled["C2W"] = 2.2e7;
    RxSatCodeBiasUserTestAccess::react(*engine, o);   // first sighting: recorded only
    gnss_test::bumpCodeDiscontinuity(st, "G05", "C1C");
    gnss_test::writeSsrState(store, st);
    RxSatCodeBiasUserTestAccess::react(*engine, o);
    return engine;
}

}  // namespace

TEST(RxSatCodeBiasBuiltinUserTest, TheStreamsCodeBiasDiscontinuityReturnsThatPairsStateToThePrior) {
    GnssConfig cfg = load(kOn, "disc").deriveClosedLoopConsumerConfig();
    ASSERT_TRUE(cfg.estimateIfb());
    LogManager log;
    SsrCorrectionStore store;
    Eigen::Index a = -1, b = -1;
    auto engine = stepC1C(cfg, log, store, a, b);
    const StateManager& sm = RxSatCodeBiasUserTestAccess::states(*engine);
    const double prior = cfg.getInitialStd().rx_sat_code_bias;
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, a), prior * prior);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(b), 0.04) << "the satellite's other signal did not step";
    EXPECT_DOUBLE_EQ(sm.getCovariance()(b, b), 0.0004);
    EXPECT_EQ(engine->rxSatCodeBiasResets().disc, 1);
    EXPECT_EQ(engine->rxSatCodeBiasResets().flip, 0);
    EXPECT_EQ(engine->rxSatCodeBiasResets().wide_lane, 0);
}

TEST(RxSatCodeBiasBuiltinUserTest, WithoutTheKeyTheSameStepTouchesNoStateOfTheFamily) {
    GnssConfig cfg = load("", "disc_off").deriveClosedLoopConsumerConfig();
    ASSERT_FALSE(cfg.userRxSatCodeBiasArmed());
    LogManager log;
    SsrCorrectionStore store;
    Eigen::Index a = -1, b = -1;
    auto engine = stepC1C(cfg, log, store, a, b);
    const StateManager& sm = RxSatCodeBiasUserTestAccess::states(*engine);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.11);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, a), 0.0004);
    EXPECT_EQ(engine->rxSatCodeBiasResets().disc, 0);
    EXPECT_EQ(sm.rxSatCodeBiasCounters().reset, 0);
}
