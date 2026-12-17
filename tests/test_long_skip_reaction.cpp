/**
 * @file test_long_skip_reaction.cpp
 * @brief The user's reactions to the network's records across a long skip (an outage is a long skip: the managing
 *        session's ruling of 2026-12-17, card U1S section 7).
 *
 * The user runs no network epoch in an outage; the first complete epoch after it meets the network's first records
 * after the gap against the last ones before it.  The counters the user reacts to are kept from update to update, so
 * a step during the gap reaches the reaction at the first update after it, as a step between two 30 s epochs does.
 *
 * The cases lock, on a correction store and a state manager (the engine's own reactions, in its order):
 *  - a phase-bias counter that stepped during a gap of eight epochs resets that satellite's ambiguities and no other
 *    satellite's, both when the network was silent and when the gap's records reached the store unread (the user
 *    skipped their epochs);
 *  - the check of a datum change (card DHH, network.closed_loop.datum_change_keep_holds) over the unequal intervals
 *    of a skip: the drift of the interval before is scaled by the ratio of the intervals and the bound grows with the
 *    extrapolation's uncertainty (realtime/DatumHold.hpp).  A datum change met at the first update after a skip of
 *    270 s, at the update after that, and after two equal intervals keeps every satellite, as the same change at 30 s
 *    does.  After a skip of 630 s the drift's uncertainty passes the check's line: every satellite of the change is
 *    refused under that name (drift_over_line, not no_history) and its ambiguities are reset.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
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

// House friend-shim idiom: expose only the engine seams this suite needs.  The same definition, token for token, as in
// test_applied_correction.cpp (C++ allows one class to be defined in several translation units only when the
// definitions are identical): an edit of it must be made in both files.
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

constexpr double kFloatStd = 0.1;        // m: an ambiguity as it is added
constexpr double kOwnVariance = 3.6e-4;  // m2: a converged ambiguity's variance
constexpr int kGap = 8;                  // the network epochs of the gap (R8: a step of 270 s)

const std::vector<std::string> kSats = { "G02", "G05", "G07", "G12", "G15", "G24" };

/// A loadable network configuration; @p closed_loop is spliced into network.closed_loop.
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

/// The built-in user of @ref networkConfig on a correction store of its own, with two converged ambiguities a
/// satellite.  One user epoch writes the network's state into the store and runs the reactions; a skipped network
/// epoch moves the network on without a reaction, its records written into the store or not.
class LongSkipReaction : public ::testing::Test {
protected:
    LogManager log;
    std::unique_ptr<GnssConfig> config;
    SsrCorrectionStore store;
    gnss_test::SsrStoreState wire;
    std::unique_ptr<RealTimeEngine> engine;
    int epoch = 0;

    void build(const std::string& closed_loop) {
        GnssConfig producer;
        const fs::path p = gnss_test::tempDir() / "long_skip_reaction.json";
        { std::ofstream out(p); out << networkConfig(closed_loop); }
        const bool loaded = producer.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
        ASSERT_TRUE(loaded);
        config = std::make_unique<GnssConfig>(producer.deriveClosedLoopConsumerConfig());
        ASSERT_GT(config->getAmbiguityStd(), 10.0 * kFloatStd);
        engine = std::make_unique<RealTimeEngine>(*config, log);
        StepTestsTestAccess::initialize(*engine, store);
        wire = gnss_test::networkSsrState(kSats, 0, GnssTime{ 2418, 1000.0 });
        for (const auto& sat : kSats)
            for (const char* sig : { "L1C", "L2W" })
                states().addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 10.0, kFloatStd);
    }

    StateManager& states() { return StepTestsTestAccess::states(*engine); }
    int index(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }

    /// One user epoch on the network's state as it stands; then the network is 30 s on.
    void update() {
        gnss_test::writeSsrState(store, wire);
        std::vector<PppObservation> obs;
        for (const auto& sat : kSats)
            obs.push_back(gnss_test::syntheticObservation(sat, System::GPS, { "L1C", "L2W" }, epoch));
        StepTestsTestAccess::react(*engine, obs);
        ++epoch;
        gnss_test::advanceSsrEpoch(wire, 30.0);
    }

    /// One network epoch the user skips: the network is 30 s on; with @p records its records reach the store unread.
    void skipped(bool records) {
        if (records) gnss_test::writeSsrState(store, wire);
        ++epoch;
        gnss_test::advanceSsrEpoch(wire, 30.0);
    }

    /// The network's mark: both phase counters of a satellite step.
    void mark(const std::string& sat) {
        for (const char* sig : { "L1C", "L2W" }) gnss_test::bumpPhaseDiscontinuity(wire, sat, sig);
    }

    /// A datum change of the constellation: every clock moves by half a metre, every clock counter steps.
    void datumChange() {
        for (const auto& sat : kSats) {
            wire.sats.at(sat).c0_m += 0.5;
            gnss_test::bumpClockDiscontinuity(wire, sat);
        }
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
};

}  // namespace

TEST_F(LongSkipReaction, APhaseCounterThatSteppedInASilentGapResetsOnlyItsSatellite) {
    build("");
    if (HasFatalFailure()) return;
    update();
    update();
    converge();
    for (int k = 0; k < kGap; ++k) {
        if (k == 3) mark("G05");
        skipped(false);
    }
    update();   // the first complete epoch: 270 s after the last
    EXPECT_EQ(resets("G05"), 2);
    for (const auto& sat : kSats)
        if (sat != "G05") EXPECT_EQ(resets(sat), 0) << sat;
}

TEST_F(LongSkipReaction, APhaseCounterThatSteppedInAGapWhoseRecordsCameUnreadResetsOnlyItsSatellite) {
    build("");
    if (HasFatalFailure()) return;
    update();
    update();
    converge();
    for (int k = 0; k < kGap; ++k) {
        if (k == 3) mark("G05");
        skipped(true);
    }
    update();
    EXPECT_EQ(resets("G05"), 2);
    for (const auto& sat : kSats)
        if (sat != "G05") EXPECT_EQ(resets(sat), 0) << sat;
}

TEST_F(LongSkipReaction, TheSameChangeAtThirtySecondsKeepsEverySatellite) {
    build(R"("datum_change_keep_holds": true)");
    if (HasFatalFailure()) return;
    update();
    update();
    converge();
    datumChange();
    update();
    const auto& c = engine->datumHoldCounters();
    EXPECT_EQ(c.changes_met, 1);
    EXPECT_EQ(c.sats_kept, 6);
    EXPECT_EQ(c.sats_refused, 0);
    for (const auto& sat : kSats) EXPECT_EQ(resets(sat), 0) << sat;
}

TEST_F(LongSkipReaction, ADatumChangeMetAfterASkipIsTestedOverTheUnequalIntervalsAndKept) {
    build(R"("datum_change_keep_holds": true)");
    if (HasFatalFailure()) return;
    update();
    update();
    converge();
    for (int k = 0; k < kGap; ++k) {
        if (k == 5) datumChange();
        skipped(false);
    }
    update();   // the change met over a step of 270 s after one of 30 s: the drift scaled, the bound grown
    const auto& c = engine->datumHoldCounters();
    EXPECT_EQ(c.changes_met, 1);
    EXPECT_EQ(c.sats_kept, 6);
    EXPECT_EQ(c.sats_refused, 0);
    EXPECT_EQ(c.refused_no_history, 0);
    EXPECT_EQ(c.refused_drift_over_line, 0);
    for (const auto& sat : kSats) EXPECT_EQ(resets(sat), 0) << sat;

    // A change at the update after the resume meets 30 s after 270 s: kept again.
    converge();
    datumChange();
    update();
    EXPECT_EQ(c.changes_met, 2);
    EXPECT_EQ(c.sats_kept, 12);
    EXPECT_EQ(c.sats_refused, 0);
    for (const auto& sat : kSats) EXPECT_EQ(resets(sat), 0) << sat;

    // Two equal intervals after the gap: kept, as built.
    converge();
    update();
    datumChange();
    update();
    EXPECT_EQ(c.changes_met, 3);
    EXPECT_EQ(c.sats_kept, 18);
    EXPECT_EQ(c.sats_refused, 0);
    for (const auto& sat : kSats) EXPECT_EQ(resets(sat), 0) << sat;
}

TEST_F(LongSkipReaction, PastTheLineADatumChangeAfterALongSkipIsRefusedUnderThatName) {
    build(R"("datum_change_keep_holds": true)");
    if (HasFatalFailure()) return;
    update();
    update();
    converge();
    constexpr int kLongGap = 20;   // R20: a step of 630 s
    for (int k = 0; k < kLongGap; ++k) {
        if (k == 5) datumChange();
        skipped(false);
    }
    update();
    const auto& c = engine->datumHoldCounters();
    EXPECT_EQ(c.changes_met, 1);
    EXPECT_EQ(c.sats_kept, 0);
    EXPECT_EQ(c.sats_refused, 6);
    EXPECT_EQ(c.refused_drift_over_line, 6);
    EXPECT_EQ(c.refused_no_history, 0);
    for (const auto& sat : kSats) EXPECT_EQ(resets(sat), 2) << sat;
}

}  // namespace GnssProcessor
