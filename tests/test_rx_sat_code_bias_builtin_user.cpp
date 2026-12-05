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
 *     key the same step touches no state of the family;
 *   - the same reaction's freshness flip (the bias staleness gate armed, a record that ages past
 *     it) returns the states of that satellite's signals to the prior, counted as flips, and leaves
 *     another satellite's state alone;
 *   - the wide-lane contradiction (wl_branch_check), entered through the engine's production AR
 *     step RealTimeEngine::resolveAmbiguities on a real StateManager with a resolver set through the
 *     friend: the satellite the resolver names has its states returned to the prior, counted as
 *     wide-lane resets, both when another pair is fixed in the same epoch and when the contradicted
 *     pair is the epoch's only candidate.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/AmbiguityResolver.hpp"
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
    /// One epoch of the code-bias reaction over several observations at @p t.
    static void reactAll(RealTimeEngine& e, const std::vector<PppObservation>& obs, const GnssTime& t) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = obs;
        ctx.current_time = t;
        e.reinflateOnCodeBiasDisc(ctx);
    }
    /// Replace the engine's resolver by one on @p c; the MW wide lanes are not fed (wl_from_float decides).
    static void setResolver(RealTimeEngine& e, const AmbiguityResolverConfig& c) {
        e.ambiguity_resolver_ = std::make_unique<AmbiguityResolver>(c, e.log_manager_);
        e.ar_ignore_mw_wl_ = true;
    }
    /// One epoch of the production AR step, after an applied update.
    static void resolve(RealTimeEngine& e, const std::vector<PppObservation>& obs, const GnssTime& t) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = obs;
        ctx.current_time = t;
        ctx.update_applied = true;
        e.resolveAmbiguities(ctx);
    }
    static const AmbiguityResolution& lastAr(const RealTimeEngine& e) { return e.last_ar_result_; }
    static const AmbiguityResolver& resolver(const RealTimeEngine& e) { return *e.ambiguity_resolver_; }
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
/// network's closed_loop object, @p processing (members, each after a comma) into processing.
std::string networkConfig(const std::string& closed_loop, const std::string& processing = "") {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                       "uncombined_enabled": true)") + processing + R"(},
        "estimation": {"estimate_ifb": true, "ambiguity_resolution": {"mode": 0},
                       "between_satellite_sd": {"enabled": false}},
        "network": {
            "clock_datum_station": "AAAA",
            "closed_loop": {)" + closed_loop + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

/// The network configuration loaded through the loader.
GnssConfig load(const std::string& closed_loop, const std::string& tag, const std::string& processing = "") {
    const fs::path p = gnss_test::tempDir() / ("rscbu_" + tag + ".json");
    { std::ofstream out(p); out << networkConfig(closed_loop, processing); }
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

TEST(RxSatCodeBiasBuiltinUserTest, AFreshnessFlipReturnsThatSatellitesStatesToThePriorAndLeavesTheOthers) {
    // The bias staleness gate armed: a code bias older than 60 s times the hold factor 2 is not applied.
    GnssConfig cfg = load(kOn, "flip", R"(, "enable_ssr_bias_max_age": true, "ssr_bias_max_age_s": 60.0)")
                         .deriveClosedLoopConsumerConfig();
    ASSERT_TRUE(cfg.userRxSatCodeBiasArmed());
    ASSERT_TRUE(cfg.estimateIfb());
    ASSERT_TRUE(cfg.enableSsrBiasMaxAge());
    LogManager log;
    SsrCorrectionStore store;
    auto engine = std::make_unique<RealTimeEngine>(cfg, log);
    RxSatCodeBiasUserTestAccess::initialize(*engine, store);
    StateManager& sm = RxSatCodeBiasUserTestAccess::states(*engine);
    const auto a = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C1C"));
    const auto b = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G05|C2W"));
    const auto c = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G07|C1C"));
    Eigen::VectorXd x = sm.getStateVector();
    Eigen::MatrixXd P = sm.getCovariance();
    x(a) = 0.11;  x(b) = 0.04;  x(c) = -0.06;
    P(a, a) = 0.0004; P(b, b) = 0.0004; P(c, c) = 0.0004; P(a, c) = P(c, a) = 0.0001;
    sm.setStateVector(x);
    sm.setCovariance(P);

    gnss_test::SsrStoreState st = gnss_test::networkSsrState({ "G05", "G07" });
    gnss_test::writeSsrState(store, st);
    auto observe = [&st](const std::string& sat) {
        PppObservation o{};
        o.satellite = sat;
        o.system = System::GPS;
        o.time = st.epoch;
        o.modeled["C1C"] = 2.2e7;
        o.modeled["C2W"] = 2.2e7;
        return o;
    };
    auto react = [&]() {
        RxSatCodeBiasUserTestAccess::reactAll(*engine, { observe("G05"), observe("G07") }, st.epoch);
    };
    react();                                              // fresh: recorded, nothing reset
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.11);
    EXPECT_EQ(engine->rxSatCodeBiasResets().flip, 0);
    // G05's code-bias record ages past the gate (the record stays: a staleness, not an absence).
    ASSERT_TRUE(gnss_test::ageSatellite(st, "G05", 300.0, gnss_test::SsrRecordKind::CodeBias));
    gnss_test::writeSsrState(store, st);
    react();
    const double prior = cfg.getInitialStd().rx_sat_code_bias;
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, a), prior * prior);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, c), 0.0);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(b), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(b, b), prior * prior);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(c), -0.06) << "another satellite's state is left alone";
    EXPECT_DOUBLE_EQ(sm.getCovariance()(c, c), 0.0004);
    EXPECT_EQ(engine->rxSatCodeBiasResets().flip, 2);
    EXPECT_EQ(engine->rxSatCodeBiasResets().disc, 0);
    EXPECT_EQ(sm.rxSatCodeBiasCounters().reset, 2);
}

namespace {

constexpr double kF1 = 1575.42e6;
constexpr double kF2 = 1227.60e6;
const double kLam1 = Constants::SPEED_OF_LIGHT / kF1;
const double kLam2 = Constants::SPEED_OF_LIGHT / kF2;
/// Cycles of N_1 float per cycle of wide lane in the iono-free row (GPS L1/L2).
const double kSlope = kF2 / (kF1 - kF2);

/// The resolver of the wide-lane decision by the iono-free phase, persistence 0 (the event in one epoch).
AmbiguityResolverConfig branchResolverConfig() {
    AmbiguityResolverConfig c;
    c.ar_mode             = 3;
    c.wl_from_float       = true;
    c.nl_iono_free_row    = true;
    c.wl_branch_check     = true;
    c.wl_branch_persist_s = 0.0;
    c.wl_max_frac         = 0.40;
    c.ratio_upper_bound   = 1e30;
    c.min_success_rate    = 0.0;
    c.hold_release_cyc    = 1.0;
    c.nl_sigma_floor_cyc  = 0.0;
    c.min_epochs          = 0;
    return c;
}

/**
 * The engine on the key-on consumer with ambiguity states of G12 (the reference, highest), G13 and,
 * when @p with_clean_pair, G15 on L1C and L2W, every float 0.1 mm, and code-bias states of G12, G13
 * and G15.  G13's DD wide lane is 0.2 cycle from W0 (the code admits W0) and its iono-free N_1 float
 * for W0 + 1 is 0.02 cycle from an integer (the phase is decisive for W0 + 1): a contradiction.  G15's
 * DD wide lane is 0.02 cycle from its integer and the phase agrees: an admitted pair.
 */
struct WideLaneBed {
    GnssConfig cfg;
    LogManager log;
    SsrCorrectionStore store;
    std::unique_ptr<RealTimeEngine> engine;
    Eigen::Index cb_g13_c1c = -1, cb_g13_c2w = -1, cb_g12_c1c = -1, cb_g15_c1c = -1;
    std::vector<PppObservation> obs;

    explicit WideLaneBed(bool with_clean_pair)
        : cfg(load(kOn, with_clean_pair ? "wl_two" : "wl_one").deriveClosedLoopConsumerConfig()) {
        engine = std::make_unique<RealTimeEngine>(cfg, log);
        RxSatCodeBiasUserTestAccess::initialize(*engine, store);
        RxSatCodeBiasUserTestAccess::setResolver(*engine, branchResolverConfig());
        StateManager& sm = RxSatCodeBiasUserTestAccess::states(*engine);
        // Undifferenced floats: the reference carries integers (5, 4) so no state is an unseeded zero.
        auto pair = [&](const std::string& sat, double w, long w_target, double frac_target) {
            const double n1 = 8.0 + frac_target - kSlope * (w - static_cast<double>(w_target));
            const double n2 = n1 - w;
            sm.addAmbiguity(sat + "_L1C", (n1 + 5.0) * kLam1, 1e-4);
            sm.addAmbiguity(sat + "_L2W", (n2 + 4.0) * kLam2, 1e-4);
        };
        sm.addAmbiguity("G12_L1C", 5.0 * kLam1, 1e-4);
        sm.addAmbiguity("G12_L2W", 4.0 * kLam2, 1e-4);
        pair("G13", 3.2, 4, 0.02);                       // code: W0 = 3; phase: W1 = 4
        if (with_clean_pair) pair("G15", 3.02, 3, 0.02); // code and phase: 3
        cb_g13_c1c = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G13|C1C"));
        cb_g13_c2w = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G13|C2W"));
        cb_g12_c1c = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G12|C1C"));
        cb_g15_c1c = static_cast<Eigen::Index>(sm.addRxSatCodeBiasState("G15|C1C"));
        Eigen::VectorXd x = sm.getStateVector();
        Eigen::MatrixXd P = sm.getCovariance();
        x.segment<3>(0) = Eigen::Vector3d(-2493304.0, -4655214.0, 3565497.0);
        for (int d = 0; d < 3; ++d) P(d, d) = 1e-6;
        for (const Eigen::Index i : { cb_g13_c1c, cb_g13_c2w, cb_g12_c1c, cb_g15_c1c }) P(i, i) = 0.0004;
        x(cb_g13_c1c) = 0.11;  x(cb_g13_c2w) = 0.04;  x(cb_g12_c1c) = -0.05;  x(cb_g15_c1c) = 0.07;
        sm.setStateVector(x);
        sm.setCovariance(P);
        for (const auto& [sat, elev] : std::vector<std::pair<const char*, double>>{
                 { "G12", 70.0 }, { "G13", 50.0 }, { "G15", 45.0 } }) {
            if (!with_clean_pair && std::string(sat) == "G15") continue;
            PppObservation o{};
            o.satellite = sat;
            o.system = System::GPS;
            o.time = GnssTime{ 2313, 261600.0 };
            o.elevation = elev;
            obs.push_back(o);
        }
    }
    StateManager& sm() { return RxSatCodeBiasUserTestAccess::states(*engine); }
    void resolve() { RxSatCodeBiasUserTestAccess::resolve(*engine, obs, obs.front().time); }
};

}  // namespace

TEST(RxSatCodeBiasBuiltinUserTest, TheWideLaneContradictionThroughTheEngineReturnsThatSatellitesStatesToThePrior) {
    WideLaneBed bed(true);
    ASSERT_TRUE(bed.cfg.userRxSatCodeBiasArmed());
    bed.resolve();
    const AmbiguityResolution& ar = RxSatCodeBiasUserTestAccess::lastAr(*bed.engine);
    ASSERT_EQ(RxSatCodeBiasUserTestAccess::resolver(*bed.engine).wlBranchCounters().contradictions, 1);
    ASSERT_TRUE(ar.success) << "the clean pair is fixed in the same epoch";
    EXPECT_EQ(ar.bias_reset_satellites, (std::vector<std::string>{ "G13" }));
    const double prior = bed.cfg.getInitialStd().rx_sat_code_bias;
    EXPECT_DOUBLE_EQ(bed.sm().getStateVector()(bed.cb_g13_c1c), 0.0);
    EXPECT_DOUBLE_EQ(bed.sm().getCovariance()(bed.cb_g13_c1c, bed.cb_g13_c1c), prior * prior);
    EXPECT_DOUBLE_EQ(bed.sm().getStateVector()(bed.cb_g13_c2w), 0.0);
    EXPECT_DOUBLE_EQ(bed.sm().getCovariance()(bed.cb_g13_c2w, bed.cb_g13_c2w), prior * prior);
    EXPECT_DOUBLE_EQ(bed.sm().getCovariance()(bed.cb_g12_c1c, bed.cb_g12_c1c), 0.0004) << "the reference is kept";
    EXPECT_DOUBLE_EQ(bed.sm().getCovariance()(bed.cb_g15_c1c, bed.cb_g15_c1c), 0.0004) << "the fixed pair is kept";
    EXPECT_EQ(bed.engine->rxSatCodeBiasResets().wide_lane, 2);
    EXPECT_EQ(bed.engine->rxSatCodeBiasResets().disc, 0);
    EXPECT_EQ(bed.engine->rxSatCodeBiasResets().flip, 0);
}

TEST(RxSatCodeBiasBuiltinUserTest, ALoneContradictedPairStillReturnsThatSatellitesStatesToThePrior) {
    WideLaneBed bed(false);
    bed.resolve();
    ASSERT_EQ(RxSatCodeBiasUserTestAccess::resolver(*bed.engine).wlBranchCounters().contradictions, 1);
    EXPECT_FALSE(RxSatCodeBiasUserTestAccess::lastAr(*bed.engine).success) << "nothing else to fix";
    const double prior = bed.cfg.getInitialStd().rx_sat_code_bias;
    EXPECT_DOUBLE_EQ(bed.sm().getStateVector()(bed.cb_g13_c1c), 0.0);
    EXPECT_DOUBLE_EQ(bed.sm().getCovariance()(bed.cb_g13_c1c, bed.cb_g13_c1c), prior * prior);
    EXPECT_EQ(bed.engine->rxSatCodeBiasResets().wide_lane, 2);
}
