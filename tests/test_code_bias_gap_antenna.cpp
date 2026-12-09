/**
 * @file test_code_bias_gap_antenna.cpp
 * @brief The antenna corrections in the test of a hold after a code-bias gap
 *        (network.closed_loop.code_bias_gap_antenna; realtime/CodeBiasGap.hpp).
 *
 * The test compares a held wide lane with the receiver's own code.  The held integers come from
 * rows with the antenna corrections of each band in; the test's code and phase have them only with
 * the key.  The cases lock:
 *  - the arithmetic: as built to the bit without the key; with it, an antenna offset of one band
 *    leaves the reading, and what is equal on the four observations and the wind-up cancel;
 *  - three verdicts the engine logged in user runs, on those runs' own observations;
 *  - at the engine's seams, with the antenna offsets of a GPS III satellite (G01): a right hold is
 *    released as built and kept with the key, a hold two wide lanes off the other way round, a
 *    hold one wide lane off is released with the key, and a satellite without the model's values
 *    is not tested;
 *  - the key's default (false), that the loader reads it and that the derived user sees it.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/CodeBiasGap.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "support/ModelStack.hpp"        // syntheticObservation
#include "support/SsrStoreFixture.hpp"
#include "support/TestTempDir.hpp"       // per-process, per-test scratch directory

namespace fs = std::filesystem;

namespace GnssProcessor {

// House friend-shim idiom: expose only the engine seams this suite needs.
struct CodeBiasGapAntennaTestAccess {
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
    static const CodeBiasGap& gap(const RealTimeEngine& e) { return e.code_bias_gap_; }
    /// One epoch of the gap's two seams, in the engine's order.
    static void epoch(RealTimeEngine& e, const std::vector<PppObservation>& obs) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = obs;
        ctx.current_time = obs.front().time;
        e.observeCodeBiasGaps_(ctx);
        e.revalidateCodeBiasGaps_(ctx);
    }
};

namespace {

constexpr double kL1 = 1575.42e6, kL2 = 1227.60e6, kE5a = 1176.45e6;
constexpr double kHoldVariance = 1.0e-7;
/// G01's two antenna offsets toward the Earth (m; igs20.atx), a difference of 0.504 m.
constexpr double kGps3L1 = 1.18575, kGps3L2 = 0.68161;

double lambda(double f) { return Constants::SPEED_OF_LIGHT / f; }

/// What a difference @p g (m) of a satellite's two antenna offsets adds to the reading as built (cycles).
double offsetCycles(double f1, double f2, double g) {
    return 2.0 * f1 * f2 / (f1 * f1 - f2 * f2) * g / lambda(f1 - f2);
}

/// A satellite held right, whose four observations are the model's values plus the ambiguities, an
/// ionospheric delay and the stream's biases.
CodeBiasGap::HeldLane rightLane(double f1, double f2) {
    CodeBiasGap::HeldLane l;
    l.f1 = f1;
    l.f2 = f2;
    l.n1 = -17.0;
    l.n2 = 42.0;
    l.pb1_m = 0.31;  l.pb2_m = -0.12;
    l.cb1_m = -1.7;  l.cb2_m = -2.8;
    const double iono1 = 4.2, iono2 = iono1 * (f1 / f2) * (f1 / f2);
    l.mod_phi1_m = l.mod_phi2_m = l.mod_p1_m = l.mod_p2_m = 2.2e7;
    l.phi1_m = l.mod_phi1_m + lambda(f1) * l.n1 - iono1 + l.pb1_m;
    l.phi2_m = l.mod_phi2_m + lambda(f2) * l.n2 - iono2 + l.pb2_m;
    l.p1_m = l.mod_p1_m + iono1 + l.cb1_m;
    l.p2_m = l.mod_p2_m + iono2 + l.cb2_m;
    return l;
}

/// One held satellite at one epoch of a logged verdict.
struct LoggedLane {
    int test, epoch;
    const char* sat;
    double phi1_m, phi2_m, p1_m, p2_m;   ///< Less a whole number of metres, the same for the four.
    double pb1_m, pb2_m, cb1_m, cb2_m;
    double n1, n2;
    double g1_m, g2_m;                   ///< The satellite's antenna offset along the line of sight.
};
constexpr LoggedLane kLogged[] = {
#include "support/CodeBiasGapLogged.inc"
};

/// A loadable network configuration whose built-in user differences between satellites;
/// @p closed_loop is spliced into network.closed_loop and @p processing into processing.
std::string networkConfig(const std::string& closed_loop, const std::string& processing = "") {
    return std::string(R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "uncombined_enabled": true)")
        + processing + R"(},
        "estimation": {"ambiguity_resolution": {"mode": 0, "hold_variance": 1.0e-7}},
        "filter": {"initial_std": {"ambiguity": 100.0}},
        "network": {
            "clock_datum_station": "AAAA",
            "require_signal_integer_for_ar": true,
            "closed_loop": {)" + closed_loop + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

/// Loads @p json into @p cfg.
bool loadText(GnssConfig& cfg, LogManager& log, const std::string& json) {
    const fs::path p = gnss_test::tempDir() / "gap_antenna.json";
    { std::ofstream out(p); out << json; }
    const bool loaded = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return loaded;
}

/// A user engine holding six GPS satellites, G01 with a GPS III satellite's antenna offsets and the
/// others with equal ones; the code bias of one satellite's second signal goes missing and returns.
class CodeBiasGapAntennaEngine : public ::testing::Test {
protected:
    const std::vector<std::string> sats{ "G01", "G05", "G07", "G12", "G15", "G24" };
    LogManager log;
    std::unique_ptr<GnssConfig> config;
    SsrCorrectionStore store;
    gnss_test::SsrStoreState wire;
    std::unique_ptr<RealTimeEngine> engine;
    std::string without_model;   ///< A satellite whose model value of the second code is missing.

    StateManager& states() { return CodeBiasGapAntennaTestAccess::states(*engine); }
    const CodeBiasGap& gap() { return CodeBiasGapAntennaTestAccess::gap(*engine); }
    int index(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }
    static int trueN1(const std::string& sat) { return 3 * gnss_test::ssrPrn(sat) - 20; }
    static int trueN2(const std::string& sat) { return 5 - gnss_test::ssrPrn(sat); }

    void build(bool antenna) {
        GnssConfig producer;
        ASSERT_TRUE(loadText(producer, log, networkConfig(
            std::string(R"("code_bias_gap_response": "revalidate", "code_bias_gap_revalidate_ep": 3,
                           "code_bias_gap_window_ep": 6)")
            + (antenna ? R"(, "code_bias_gap_antenna": true)" : ""))));
        config = std::make_unique<GnssConfig>(producer.deriveClosedLoopConsumerConfig());
        ASSERT_EQ(config->getSsrCodeBiasGapResponse(), "revalidate");
        ASSERT_EQ(config->ssrCodeBiasGapAntenna(), antenna);
        engine = std::make_unique<RealTimeEngine>(*config, log);
        CodeBiasGapAntennaTestAccess::initialize(*engine, store);
        wire = gnss_test::networkSsrState(sats, 0, GnssTime{ 2418, 1000.0 });
        for (const auto& sat : sats)
            for (const char* sig : { "L1C", "L2W" })
                states().addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 0.0, 0.1);
    }

    /// Every satellite held at its true integers, @p tested with its L1 integer @p lane_error off.
    void hold(const std::string& tested, int lane_error) {
        Eigen::VectorXd x = states().getStateVector();
        Eigen::MatrixXd P = states().getCovariance();
        for (const auto& sat : sats) {
            const int i1 = index(sat, "L1C"), i2 = index(sat, "L2W");
            x(i1) = lambda(kL1) * (trueN1(sat) + (sat == tested ? lane_error : 0));
            x(i2) = lambda(kL2) * trueN2(sat);
            for (const int i : { i1, i2 }) {
                P.row(i).setZero();
                P.col(i).setZero();
                P(i, i) = kHoldVariance;
            }
        }
        states().setStateVector(x);
        states().setCovariance(P);
    }

    /// One user epoch on the stream as it stands; then the stream is 30 s on.
    void step(int epoch) {
        gnss_test::writeSsrState(store, wire);
        std::vector<PppObservation> all;
        for (const auto& sat : sats) {
            PppObservation o = gnss_test::syntheticObservation(sat, System::GPS, { "C1C", "C2W", "L1C", "L2W" }, epoch);
            const auto& w = wire.sats.at(sat);
            const double range = 2.1e7 + 1.0e5 * gnss_test::ssrPrn(sat) + 512.25 * epoch;
            const bool gps3 = sat == "G01";
            const std::map<char, double> f{ { '1', kL1 }, { '2', kL2 } };
            const std::map<char, double> offset{ { '1', gps3 ? kGps3L1 : 0.7 }, { '2', gps3 ? kGps3L2 : 0.7 } };
            for (const char* name : { "C1C", "C2W", "L1C", "L2W" }) {
                const std::string sig = name;
                const char band = sig[1];
                const double iono = 3.1 * (kL1 / f.at(band)) * (kL1 / f.at(band));
                double& m = o.modeled[sig];
                double& y = o.observed[sig];
                m = range - offset.at(band);
                if (sig[0] == 'L') {
                    m += 0.37 * lambda(f.at(band));   // wind-up: the same cycles on both phases
                    y = m + lambda(f.at(band)) * (band == '1' ? trueN1(sat) : trueN2(sat)) - iono;
                    y += w.phase.at(sig).bias_m;
                } else {
                    y = m + iono + (band == '2' ? 0.21 : 0.0);   // the receiver's own code bias
                    const auto cb = w.code.find(sig);
                    if (cb != w.code.end()) y += cb->second.bias_m;
                }
            }
            if (sat == without_model) o.modeled.erase("C2W");
            all.push_back(o);
        }
        CodeBiasGapAntennaTestAccess::epoch(*engine, all);
        gnss_test::advanceSsrEpoch(wire, 30.0);
    }

    /// @p tested loses the code bias of its second signal for two epochs, and is tested for @p epochs after.
    void gapAndReturn(bool antenna, const std::string& tested, int lane_error, int epochs = 3) {
        build(antenna);
        if (HasFatalFailure()) return;
        hold(tested, lane_error);
        const auto bias = wire.sats.at(tested).code.at("C2W");
        wire.sats.at(tested).code.erase("C2W");
        int epoch = 0;
        step(epoch++);
        step(epoch++);
        EXPECT_EQ(gap().counters().opened, 1u);
        wire.sats.at(tested).code["C2W"] = bias;
        for (int k = 0; k < epochs; ++k) step(epoch++);
        EXPECT_EQ(gap().counters().closed, 1u);
        EXPECT_TRUE(gap().closureHolds());
    }

    /// Whether a satellite's two ambiguities stand at the reset's variance.
    bool reset(const std::string& sat) {
        const double reset_var = config->getAmbiguityStd() * config->getAmbiguityStd();
        int n = 0;
        for (const char* sig : { "L1C", "L2W" })
            if (std::abs(states().getStateVariance(index(sat, sig)) - reset_var) < 1e-6 * reset_var) ++n;
        EXPECT_NE(n, 1) << sat << ": one ambiguity of the two";
        return n == 2;
    }

    /// The verdict: @p tested released and reset, or validated and left; every other satellite left.
    void expectVerdict(const std::string& tested, bool released) {
        EXPECT_EQ(gap().counters().released, released ? 1u : 0u);
        EXPECT_EQ(gap().counters().validated, released ? 0u : 1u);
        EXPECT_EQ(gap().counters().tested_epochs, 3u);
        for (const auto& sat : sats) EXPECT_EQ(reset(sat), released && sat == tested) << sat;
    }
};

}  // namespace

TEST(CodeBiasGapAntenna, WithoutTheKeyTheArithmeticIsAsBuilt) {
    CodeBiasGap::HeldLane l = rightLane(kL1, kL2);
    l.mod_phi1_m = 1.0;  l.mod_phi2_m = -7.0;  l.mod_p1_m = 3.0;  l.mod_p2_m = 1.0e6;   // not read
    const double mw = CodeBiasGap::correctedMelbourneWubbena(l.f1, l.f2, l.phi1_m, l.phi2_m, l.p1_m, l.p2_m,
                                                             l.pb1_m, l.pb2_m, l.cb1_m, l.cb2_m);
    EXPECT_EQ(CodeBiasGap::laneMinusCode(l, false), (l.n1 - l.n2) - mw) << "to the bit";
}

TEST(CodeBiasGapAntenna, RangeClocksAndWindUpCancel) {
    CodeBiasGap::HeldLane l = rightLane(kL1, kL2);
    EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, false), 0.0, 1e-6);
    EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, true), 0.0, 1e-6);
    // 1.7 turns of wind-up in the model and in the phases, and a model 123 m short on all four.
    l.mod_phi1_m += 1.7 * lambda(kL1) - 123.0;  l.phi1_m += 1.7 * lambda(kL1);
    l.mod_phi2_m += 1.7 * lambda(kL2) - 123.0;  l.phi2_m += 1.7 * lambda(kL2);
    l.mod_p1_m -= 123.0;
    l.mod_p2_m -= 123.0;
    EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, false), 0.0, 1e-6);
    EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, true), 0.0, 1e-6);
}

TEST(CodeBiasGapAntenna, AnOffsetOfOneBandReadsAsCyclesWithoutTheKeyOnly) {
    struct Pair { double f1, f2, g1, g2, cycles; };
    for (const Pair& p : { Pair{ kL1, kL2, kGps3L1, kGps3L2, 2.321 },       // G01
                           Pair{ kL1, kE5a, 0.93558, 0.75858, 0.795 },      // E21
                           Pair{ kL1, kL2, 0.7, 0.7, 0.0 } }) {             // equal offsets
        CodeBiasGap::HeldLane l = rightLane(p.f1, p.f2);
        // An offset toward the receiver shortens the code and the phase of its band alike.
        for (double* m : { &l.phi1_m, &l.p1_m, &l.mod_phi1_m, &l.mod_p1_m }) *m -= p.g1;
        for (double* m : { &l.phi2_m, &l.p2_m, &l.mod_phi2_m, &l.mod_p2_m }) *m -= p.g2;
        EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, false), offsetCycles(p.f1, p.f2, p.g1 - p.g2), 1e-6);
        EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, false), p.cycles, 1e-3);
        EXPECT_NEAR(CodeBiasGap::laneMinusCode(l, true), 0.0, 1e-6);
    }
}

TEST(CodeBiasGapAntenna, TheThreeLoggedVerdictsComeOutAsLogged) {
    struct Logged { const char* run; const char* sat; double logged, corrected; };
    // The mean the engine logged, and the same with the satellites' antenna offsets in
    // (worked out apart from this code: gates/ge_port_2026-12-06/HELD_MW_REREAD.md, section 4).
    const Logged cases[] = { { "day 143, ARHT00ATA", "E14", -0.008, -0.053 },
                             { "day 146, ARHT00ATA", "E18", 0.048, -0.019 },
                             { "day 153, ARHT00ATA", "E18", 0.082, 0.008 } };
    for (int c = 0; c < 3; ++c) {
        SCOPED_TRACE(cases[c].run);
        const std::string sat = cases[c].sat;
        CodeBiasGap built, keyed;
        for (CodeBiasGap* g : { &built, &keyed }) {
            g->configure({ CodeBiasGap::Mode::Full, 20, 120 });
            g->observe(sat, "C5X", false);
            g->observe(sat, "C5X", true);
            g->clearEvents();
        }
        for (int epoch = 0; epoch < 20; ++epoch) {
            std::map<std::string, double> raw, with;
            for (const LoggedLane& q : kLogged) {
                if (q.test != c || q.epoch != epoch) continue;
                CodeBiasGap::HeldLane l;
                l.f1 = kL1;  l.f2 = kE5a;
                l.n1 = q.n1;  l.n2 = q.n2;
                l.phi1_m = q.phi1_m;  l.phi2_m = q.phi2_m;  l.p1_m = q.p1_m;  l.p2_m = q.p2_m;
                l.pb1_m = q.pb1_m;  l.pb2_m = q.pb2_m;  l.cb1_m = q.cb1_m;  l.cb2_m = q.cb2_m;
                l.mod_phi1_m = l.mod_p1_m = -q.g1_m;
                l.mod_phi2_m = l.mod_p2_m = -q.g2_m;
                raw[q.sat] = CodeBiasGap::laneMinusCode(l, false);
                with[q.sat] = CodeBiasGap::laneMinusCode(l, true);
            }
            const auto raw_off = CodeBiasGap::medianRemoved(raw), with_off = CodeBiasGap::medianRemoved(with);
            ASSERT_EQ(raw_off.count(sat), 1u) << "epoch " << epoch;
            built.sample(sat, raw_off.at(sat));
            keyed.sample(sat, with_off.at(sat), raw_off.at(sat));
        }
        ASSERT_EQ(built.events().size(), 1u);
        ASSERT_EQ(keyed.events().size(), 1u);
        EXPECT_EQ(built.events()[0].kind, CodeBiasGap::EventKind::Validated);
        EXPECT_NEAR(built.events()[0].mean_cyc, cases[c].logged, 1.6e-3);
        EXPECT_FALSE(built.events()[0].raw_mean_cyc.has_value());
        EXPECT_EQ(keyed.events()[0].kind, CodeBiasGap::EventKind::Validated);
        EXPECT_NEAR(keyed.events()[0].mean_cyc, cases[c].corrected, 1.6e-3);
        ASSERT_TRUE(keyed.events()[0].raw_mean_cyc.has_value());
        EXPECT_DOUBLE_EQ(*keyed.events()[0].raw_mean_cyc, built.events()[0].mean_cyc);
    }
}

TEST(CodeBiasGapAntenna, ABrokenRunRestartsBothMeans) {
    CodeBiasGap g;
    g.configure({ CodeBiasGap::Mode::Revalidate, 2, 6 });
    g.observe("G01", "C2W", false);
    g.observe("G01", "C2W", true);
    g.clearEvents();
    g.sample("G01", 0.4, 2.7);
    g.sample("G01", std::nullopt);
    g.sample("G01", 0.1, 2.4);
    g.sample("G01", -0.1, 2.2);
    ASSERT_EQ(g.events().size(), 1u);
    EXPECT_NEAR(g.events()[0].mean_cyc, 0.0, 1e-12);
    ASSERT_TRUE(g.events()[0].raw_mean_cyc.has_value());
    EXPECT_NEAR(*g.events()[0].raw_mean_cyc, 2.3, 1e-12);
    EXPECT_EQ(g.counters().antenna_epochs, 3u);
    EXPECT_EQ(g.counters().antenna_kept, 1u);
    EXPECT_EQ(g.counters().antenna_released, 0u);
    EXPECT_NEAR(g.counters().antenna_max_cyc, -2.3, 1e-12);
    EXPECT_EQ(g.counters().antenna_max_sat, "G01");
}

TEST_F(CodeBiasGapAntennaEngine, ARightHoldOfAGpsIIISatelliteIsReleasedAsBuilt) {
    gapAndReturn(false, "G01", 0);
    expectVerdict("G01", true);
    EXPECT_EQ(gap().counters().antenna_epochs, 0u);
}

TEST_F(CodeBiasGapAntennaEngine, ARightHoldOfAGpsIIISatelliteIsKeptWithTheKey) {
    gapAndReturn(true, "G01", 0);
    expectVerdict("G01", false);
    EXPECT_EQ(gap().counters().antenna_epochs, 3u);
    EXPECT_EQ(gap().counters().antenna_kept, 1u);
    EXPECT_EQ(gap().counters().antenna_released, 0u);
    EXPECT_NEAR(gap().counters().antenna_max_cyc, -offsetCycles(kL1, kL2, kGps3L1 - kGps3L2), 1e-6);
    EXPECT_EQ(gap().counters().antenna_max_sat, "G01");
}

TEST_F(CodeBiasGapAntennaEngine, AHoldOneLaneOffIsReleasedWithTheKey) {
    for (const std::string sat : { "G01", "G12" })
        for (const int error : { -1, 1 }) {
            SCOPED_TRACE(sat + (error > 0 ? ", one lane up" : ", one lane down"));
            gapAndReturn(true, sat, error);
            expectVerdict(sat, true);
        }
}

TEST_F(CodeBiasGapAntennaEngine, AGpsIIIHoldTwoLanesOffIsKeptAsBuilt) {
    gapAndReturn(false, "G01", -2);
    expectVerdict("G01", false);
}

TEST_F(CodeBiasGapAntennaEngine, AGpsIIIHoldTwoLanesOffIsReleasedWithTheKey) {
    gapAndReturn(true, "G01", -2);
    expectVerdict("G01", true);
    EXPECT_EQ(gap().counters().antenna_released, 1u);
    EXPECT_EQ(gap().counters().antenna_kept, 0u);
}

TEST_F(CodeBiasGapAntennaEngine, ASatelliteWithEqualOffsetsReadsAlike) {
    for (const bool antenna : { false, true }) {
        SCOPED_TRACE(antenna ? "with the key" : "as built");
        gapAndReturn(antenna, "G12", 0);
        expectVerdict("G12", false);
        EXPECT_EQ(gap().counters().antenna_kept, 0u);
    }
}

TEST_F(CodeBiasGapAntennaEngine, WithoutTheModelsValuesASatelliteIsNotTested) {
    without_model = "G01";
    gapAndReturn(true, "G01", 1, 8);
    EXPECT_EQ(gap().counters().tested_epochs, 0u);
    EXPECT_EQ(gap().counters().expired, 1u);
    EXPECT_EQ(gap().counters().released, 0u);
    EXPECT_FALSE(reset("G01"));
}

TEST(CodeBiasGapAntennaKey, IsOffByDefaultReadAndSeenByTheUser) {
    LogManager log;
    GnssConfig off, on, own;
    ASSERT_TRUE(loadText(off, log, networkConfig("")));
    EXPECT_FALSE(off.getNetworkConfig().closed_loop.code_bias_gap_antenna);
    EXPECT_FALSE(off.ssrCodeBiasGapAntenna());
    EXPECT_FALSE(off.deriveClosedLoopConsumerConfig().ssrCodeBiasGapAntenna());

    ASSERT_TRUE(loadText(on, log, networkConfig(R"("code_bias_gap_antenna": true)")));
    EXPECT_TRUE(on.getNetworkConfig().closed_loop.code_bias_gap_antenna);
    EXPECT_FALSE(on.ssrCodeBiasGapAntenna()) << "the producer's own configuration stays off";
    EXPECT_TRUE(on.deriveClosedLoopConsumerConfig().ssrCodeBiasGapAntenna());

    ASSERT_TRUE(loadText(own, log, networkConfig("", R"(, "ssr_code_bias_gap_antenna": true)")));
    EXPECT_TRUE(own.ssrCodeBiasGapAntenna()) << "a standalone user's key";
    EXPECT_TRUE(own.deriveClosedLoopConsumerConfig().ssrCodeBiasGapAntenna()) << "kept, not cleared";
}

}  // namespace GnssProcessor
