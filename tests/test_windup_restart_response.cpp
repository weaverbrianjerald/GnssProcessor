/**
 * @file test_windup_restart_response.cpp
 * @brief The user's response to a restart of the phase wind-up accumulator, and the accumulator's walk through the
 *        network epochs the waiting queue skips (card U1S2; realtime/WindUpRestartResponse.hpp).
 *
 * In accumulated mode a satellite unseen for more than estimation.phase_windup_max_gap_s restarts its wind-up from
 * the raw angle: the model steps by whole cycles while the phase goes on, and every integer held on the satellite is
 * wrong by that number (a reference satellite's step reaches every pair of its system).  The cases lock:
 *  - the choice of the ambiguities (@ref windUpRestartTargets): a restarted satellite's own, a restarted reference
 *    satellite's whole system and no other, each ambiguity named once, none for a satellite the state does not hold;
 *  - the engine's seam on a ledger filled by the accumulator itself: off (no key, no queue) it changes nothing and
 *    leaves the ledger; armed by the key or by the waiting queue it resets the restarted satellite's ambiguities, or
 *    the system's for a reference satellite, and clears the ledger;
 *  - the walk: a satellite advanced through the skipped epochs every 30 s keeps its arc over a skip of 630 s (no
 *    restart, no reset), where the same skip without the walk restarts it; before the first position the engine's
 *    walk does nothing.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "realtime/WindUpRestartResponse.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "support/TestTempDir.hpp"       // per-process, per-test scratch directory

namespace fs = std::filesystem;

namespace GnssProcessor {

// Friend shim: expose only the engine members this suite needs.
struct WindUpRestartTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.product_parser_ = std::make_unique<ProductParser>(e.config_, e.log_manager_);
        e.rinex_parser_ = std::make_unique<RinexParser>(e.config_, e.log_manager_, *e.product_parser_);
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.ppp_model_ = std::make_unique<PppModel>(e.config_, *e.product_parser_, e.log_manager_, *e.rinex_parser_);
        e.meas_model_ = std::make_unique<MeasurementModel>(*e.state_manager_, *e.ppp_model_, e.config_,
                                                           e.log_manager_);
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    static PppModel& model(RealTimeEngine& e) { return *e.ppp_model_; }
    /// The response at one epoch, as the epoch runs it after the slip tests.
    static void respond(RealTimeEngine& e, double t_s) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.current_time = GnssTime{ static_cast<int>(t_s / 604800.0), std::fmod(t_s, 604800.0) };
        e.respondToWindUpRestarts_(ctx);
    }
};

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// The choice of the ambiguities
// ---------------------------------------------------------------------------------------------------------------------

const std::vector<std::string> kKeys = { "E03_L1C", "E03_L5Q", "E08_L1C", "E08_L5Q", "G05_L1C", "G05_L2W",
                                         "G09_L1C", "G09_L2W", "G14_L1C", "G14_L2W", "G14_L1C_L2W" };

std::vector<std::string> sorted(std::vector<std::string> v) {
    std::sort(v.begin(), v.end());
    return v;
}

TEST(WindUpRestartTargets, ARestartedSatelliteReFloatsItsOwnAmbiguitiesOnly) {
    const auto t = windUpRestartTargets({ { "G14", 630.0 } }, {}, kKeys);
    ASSERT_EQ(t.size(), 1u);
    EXPECT_EQ(t[0].sat, "G14");
    EXPECT_DOUBLE_EQ(t[0].gap_s, 630.0);
    EXPECT_FALSE(t[0].reference);
    EXPECT_FALSE(t[0].within_system);
    EXPECT_EQ(sorted(t[0].keys), sorted({ "G14_L1C", "G14_L2W", "G14_L1C_L2W" }));   // the combination too
}

TEST(WindUpRestartTargets, ARestartedReferenceReFloatsItsWholeSystemAndNoOther) {
    const auto t = windUpRestartTargets({ { "G09", 630.0 } }, { "G09", "E08" }, kKeys);
    ASSERT_EQ(t.size(), 1u);
    EXPECT_TRUE(t[0].reference);
    EXPECT_EQ(sorted(t[0].keys), sorted({ "G05_L1C", "G05_L2W", "G09_L1C", "G09_L2W", "G14_L1C", "G14_L2W",
                                          "G14_L1C_L2W" }));
}

TEST(WindUpRestartTargets, EachAmbiguityIsNamedOnceWhenAReferenceAndAnotherOfItsSystemRestart) {
    // The ledger's order is by satellite: G05 before the reference G09.  The reference claims the system first.
    const auto t = windUpRestartTargets({ { "E03", 400.0 }, { "G05", 400.0 }, { "G09", 400.0 } }, { "G09" }, kKeys);
    ASSERT_EQ(t.size(), 3u);
    EXPECT_EQ(t[0].sat, "G09");
    EXPECT_TRUE(t[0].reference);
    EXPECT_EQ(t[0].keys.size(), 7u);
    // Then the others in the ledger's order: E03 its own; G05 inside the system already re-floated.
    EXPECT_EQ(t[1].sat, "E03");
    EXPECT_EQ(sorted(t[1].keys), sorted({ "E03_L1C", "E03_L5Q" }));
    EXPECT_EQ(t[2].sat, "G05");
    EXPECT_TRUE(t[2].within_system);
    EXPECT_TRUE(t[2].keys.empty());
    std::set<std::string> named;
    for (const auto& x : t)
        for (const auto& k : x.keys) EXPECT_TRUE(named.insert(k).second) << k << " named twice";
}

TEST(WindUpRestartTargets, ASatelliteTheStateDoesNotHoldNamesNothing) {
    const auto t = windUpRestartTargets({ { "G30", 330.0 } }, {}, kKeys);
    ASSERT_EQ(t.size(), 1u);
    EXPECT_FALSE(t[0].within_system);
    EXPECT_TRUE(t[0].keys.empty());
}

// ---------------------------------------------------------------------------------------------------------------------
// The engine's seam and the walk
// ---------------------------------------------------------------------------------------------------------------------

constexpr double kFloatStd = 0.1;        // m: an ambiguity as it is added
constexpr double kOwnVariance = 3.6e-4;  // m2: a converged ambiguity's variance
constexpr double kT0 = 2418.0 * 604800.0 + 1000.0;   // continuous GPS seconds of the last update before the skip
constexpr double kSkipS = 630.0;                    // a skip of 20 network epochs: the resume 21 intervals on

const std::vector<std::string> kSats = { "G02", "G05", "G07", "G12", "G15", "G24" };

/// A loadable network configuration of the closed-loop user; @p estimation is spliced into estimation.
std::string networkConfig(const std::string& estimation) {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "uncombined_enabled": true},
        "estimation": {"ambiguity_resolution": {"mode": 0}, "accumulate_phase_windup": true)") + estimation + R"(},
        "filter": {"initial_std": {"ambiguity": 100.0}},
        "network": {
            "clock_datum_station": "AAAA",
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

GnssTime timeOf(double t_s) {
    GnssTime t;
    t.week = static_cast<int>(std::floor(t_s / 604800.0));
    t.tow = t_s - static_cast<double>(t.week) * 604800.0;
    return t;
}

/// The built-in user with two converged ambiguities a satellite and an accumulated wind-up.
class WindUpRestartResponse : public ::testing::Test {
protected:
    LogManager log;
    std::unique_ptr<GnssConfig> config;
    std::unique_ptr<RealTimeEngine> engine;
    const Eigen::Vector3d rx{ -2493304.99, -4655214.79, 3565497.67 };

    void build(const std::string& estimation) {
        GnssConfig producer;
        const fs::path p = gnss_test::tempDir() / "windup_restart_response.json";
        { std::ofstream out(p); out << networkConfig(estimation); }
        const bool loaded = producer.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
        ASSERT_TRUE(loaded);
        config = std::make_unique<GnssConfig>(producer.deriveClosedLoopConsumerConfig());
        ASSERT_TRUE(config->accumulatePhaseWindUp());
        ASSERT_TRUE(config->getModelCorrections().enable_phase_windup);
        ASSERT_GT(config->getAmbiguityStd(), 10.0 * kFloatStd);
        engine = std::make_unique<RealTimeEngine>(*config, log);
        WindUpRestartTestAccess::initialize(*engine);
        for (const auto& sat : kSats)
            for (const char* sig : { "L1C", "L2W" })
                states().addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 10.0, kFloatStd);
        converge();
    }

    StateManager& states() { return WindUpRestartTestAccess::states(*engine); }
    PppModel& model() { return WindUpRestartTestAccess::model(*engine); }
    int index(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }

    /// Every ambiguity at the converged variance, without correlations.
    void converge() {
        Eigen::MatrixXd P = states().getCovariance();
        for (const auto& sat : kSats)
            for (const char* sig : { "L1C", "L2W" }) {
                const int i = index(sat, sig);
                P.row(i).setZero();
                P.col(i).setZero();
                P(i, i) = kOwnVariance;
            }
        states().setCovariance(P);
    }

    /// How many of a satellite's two ambiguities stand at the reset's variance.
    int resets(const std::string& sat) {
        const double reset_var = config->getAmbiguityStd() * config->getAmbiguityStd();
        int n = 0;
        for (const char* sig : { "L1C", "L2W" })
            if (std::abs(states().getStateVariance(index(sat, sig)) - reset_var) < 1e-6 * reset_var) ++n;
        return n;
    }
    int resetsAll() {
        int n = 0;
        for (const auto& sat : kSats) n += resets(sat);
        return n;
    }

    /// The accumulator meets @p sat at @p t_s: a fixed geometry above the receiver (only the time matters here).
    void meet(const std::string& sat, double t_s) {
        const Eigen::Vector3d up = rx.normalized();
        const Eigen::Vector3d east = Eigen::Vector3d::UnitZ().cross(up).normalized();
        const Eigen::Vector3d sat_pos = up * 2.656e7 + east * 4.0e6;
        const Eigen::Vector3d sat_vel = up.cross(east) * 3.0e3;
        const Eigen::Vector3d sun(1.0e11, 9.0e10, 2.0e10);
        ASSERT_TRUE(model().antenna().walkWindUp(sat, System::GPS, timeOf(t_s), rx, sat_pos, sat_vel, sun));
    }

    /// G05 seen at the last update and again after the skip, nothing between: a restart in the ledger.
    void restartAfterTheSkip(const std::string& sat = "G05") {
        meet(sat, kT0);
        meet(sat, kT0 + kSkipS);
        ASSERT_EQ(model().antenna().wuRestarts().count(sat), 1u);
        EXPECT_DOUBLE_EQ(model().antenna().wuRestarts().at(sat).gap_s, kSkipS);
    }
};

}  // namespace

TEST_F(WindUpRestartResponse, OffTheRestartChangesNothingAndStaysInTheLedger) {
    build("");
    if (HasFatalFailure()) return;
    restartAfterTheSkip();
    if (HasFatalFailure()) return;
    EXPECT_FALSE(engine->windUpRestartResponseArmed());
    WindUpRestartTestAccess::respond(*engine, kT0 + kSkipS);
    EXPECT_EQ(resetsAll(), 0);
    EXPECT_EQ(model().antenna().wuRestarts().size(), 1u);   // as before the response existed
    EXPECT_EQ(engine->windUpRestartCounters().restarts, 0);
}

TEST_F(WindUpRestartResponse, ArmedByTheKeyARestartReFloatsItsSatelliteOnly) {
    build(R"(, "cycle_slip": {"windup_restart_refloat": true})");
    if (HasFatalFailure()) return;
    ASSERT_TRUE(config->getCycleSlipConfig().windup_restart_refloat);
    restartAfterTheSkip();
    if (HasFatalFailure()) return;
    EXPECT_TRUE(engine->windUpRestartResponseArmed());
    WindUpRestartTestAccess::respond(*engine, kT0 + kSkipS);
    EXPECT_EQ(resets("G05"), 2);
    EXPECT_EQ(resetsAll(), 2);
    EXPECT_TRUE(model().antenna().wuRestarts().empty());   // consumed
    const WindUpRestartCounters& c = engine->windUpRestartCounters();
    EXPECT_EQ(c.restarts, 1);
    EXPECT_EQ(c.reference_restarts, 0);
    EXPECT_EQ(c.refloated, 2);
    EXPECT_EQ(c.none_live, 0);
}

TEST_F(WindUpRestartResponse, ArmedByTheWaitingQueueWithoutTheKeyItActsTheSame) {
    build("");
    if (HasFatalFailure()) return;
    engine->armWindUpRestartResponse();
    restartAfterTheSkip();
    if (HasFatalFailure()) return;
    EXPECT_TRUE(engine->windUpRestartResponseArmed());
    WindUpRestartTestAccess::respond(*engine, kT0 + kSkipS);
    EXPECT_EQ(resets("G05"), 2);
    EXPECT_EQ(resetsAll(), 2);
    EXPECT_TRUE(model().antenna().wuRestarts().empty());
}

TEST_F(WindUpRestartResponse, ARestartOfTheReferenceSatelliteReFloatsItsSystem) {
    build("");
    if (HasFatalFailure()) return;
    engine->armWindUpRestartResponse();
    states().setFrozenPivotSatellites({ "G05" });
    restartAfterTheSkip();
    if (HasFatalFailure()) return;
    WindUpRestartTestAccess::respond(*engine, kT0 + kSkipS);
    EXPECT_EQ(resetsAll(), static_cast<int>(2 * kSats.size()));
    EXPECT_EQ(engine->windUpRestartCounters().reference_restarts, 1);
    EXPECT_EQ(engine->windUpRestartCounters().refloated, static_cast<long long>(2 * kSats.size()));
}

TEST_F(WindUpRestartResponse, ASkipWalkedEveryThirtySecondsKeepsTheArcAndReFloatsNothing) {
    build("");
    if (HasFatalFailure()) return;
    engine->armWindUpRestartResponse();
    meet("G05", kT0);
    for (double t = kT0 + 30.0; t < kT0 + kSkipS; t += 30.0) meet("G05", t);   // the twenty skipped network epochs
    meet("G05", kT0 + kSkipS);                                                 // the resume
    EXPECT_TRUE(model().antenna().wuRestarts().empty());
    const auto arcs = model().antenna().windUpArcs();
    ASSERT_EQ(arcs.size(), 1u);
    EXPECT_DOUBLE_EQ(arcs[0].second.start_epoch_s, kT0);   // one arc, from before the skip
    EXPECT_DOUBLE_EQ(arcs[0].second.epoch_s, kT0 + kSkipS);
    WindUpRestartTestAccess::respond(*engine, kT0 + kSkipS);
    EXPECT_EQ(resetsAll(), 0);
    EXPECT_EQ(engine->windUpRestartCounters().restarts, 0);
}

TEST_F(WindUpRestartResponse, BeforeTheFirstPositionTheEnginesWalkDoesNothing) {
    build("");
    if (HasFatalFailure()) return;
    ASSERT_EQ(engine->epochCount(), 0u);   // no epoch processed: the position is the construction's seed
    RinexObservation o;
    o.satellite = "G05";
    o.system = System::GPS;
    o.time = timeOf(kT0);
    o.measurements["L1C"] = 1.0e8;          // a phase: only the missing first epoch keeps the walk out
    std::vector<RinexObservation> epoch{ o };
    EXPECT_EQ(engine->walkWindUpThrough(epoch), 0u);
    EXPECT_EQ(engine->windUpRestartCounters().walk_epochs, 0);
    EXPECT_TRUE(model().antenna().windUpArcs().empty());
}

}  // namespace GnssProcessor
