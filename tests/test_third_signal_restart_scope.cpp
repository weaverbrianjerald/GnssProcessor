/**
 * @file test_third_signal_restart_scope.cpp
 * @brief Unit tests for the scope of a third-signal restart
 *        (@c estimation.ambiguity_resolution.third_signal_restart_scope, card GL5U2).
 *
 * The release rules on a real StateManager (the partner refloat and the held pairs): a restart of the third signal
 * alone (its first entry, loss of lock on it alone) refloats that signal only, while a restart of a primary signal
 * still refloats every signal of the satellite.  The pivot on the BSSD handover path: a first entry of the pivot's third
 * signal and a counter-step reset of it keep the pivot, re-zero its third-signal column and refloat that signal's
 * single differences, with the primary columns untouched; with the key off both are handed over as before.
 *
 * Suites @c ThirdSignalRestartScope and @c ThirdSignalRestartPivot are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolver.hpp"
#include "filter/PivotManager.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "measurement/ObservationEquation.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// A resolver that only tracks arcs (fixing disabled) with the partner refloat on and the scope as given.
AmbiguityResolverConfig scopeConfig(bool scope) {
    AmbiguityResolverConfig c;
    c.ar_mode = 0;
    c.refloat_partner_signal = true;
    c.third_signal_restart_scope = scope;
    return c;   // primary_bands: GPS on bands 1 and 2, so L5Q is the third signal
}

std::string key(const char* sat, const char* sig) { return StateKeys::makeAmbiguityKey(sat, sig); }

/// Four quiet epochs so that every key present has carried on for at least three.
void settle(AmbiguityResolver& r, StateManager& sm) {
    const std::vector<PppObservation> none;
    for (int k = 0; k < 4; ++k) ASSERT_TRUE(r.resolve(sm, none).release_satellites.empty()) << "epoch " << k;
}

} // namespace

TEST(ThirdSignalRestartScope, FirstEntryOfL5OnANonPivotRefloatsNothingElse) {
    for (const bool scope : { true, false }) {
        GnssConfig cfg;
        LogManager log;
        StateManager sm{ 5, log, cfg };
        for (const char* sat : { "G01", "G02" })
            for (const char* sig : { "L1C", "L2W" }) sm.addAmbiguity(key(sat, sig), 0.0);
        AmbiguityResolver r(scopeConfig(scope), log);
        settle(r, sm);
        sm.addAmbiguity(key("G01", "L5Q"), 0.0);   // the L5 bias settled: the phase enters
        const auto out = r.resolve(sm, std::vector<PppObservation>{});
        if (scope) {
            EXPECT_TRUE(out.release_satellites.empty());
            EXPECT_EQ(r.thirdSignalOnlyRestartCount(), 1);
            EXPECT_EQ(r.partnerReleaseCount(), 0);
        } else {
            EXPECT_EQ(out.release_satellites, (std::vector<std::string>{ "G01" }));
            EXPECT_EQ(r.thirdSignalOnlyRestartCount(), 0);
        }
    }
}

TEST(ThirdSignalRestartScope, LossOfLockOnL5AloneRefloatsL5Only) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    for (const char* sig : { "L1C", "L2W", "L5Q" }) sm.addAmbiguity(key("G01", sig), 0.0);
    AmbiguityResolver r(scopeConfig(true), log);
    settle(r, sm);
    ASSERT_TRUE(sm.noteAmbiguityDiscontinuity(key("G01", "L5Q")));
    EXPECT_TRUE(r.resolve(sm, std::vector<PppObservation>{}).release_satellites.empty());
    EXPECT_EQ(r.thirdSignalOnlyRestartCount(), 1);
    EXPECT_EQ(r.partnerReleaseCount(), 0);

    // L5 leaving the state (its phase left out) is a restart of L5 alone too.
    settle(r, sm);
    sm.removeAmbiguity(key("G01", "L5Q"));
    EXPECT_TRUE(r.resolve(sm, std::vector<PppObservation>{}).release_satellites.empty());
    EXPECT_EQ(r.thirdSignalOnlyRestartCount(), 2);
}

TEST(ThirdSignalRestartScope, LossOfLockOnL1WithL5CarriedRefloatsEverySignal) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    for (const char* sig : { "L1C", "L2W", "L5Q" }) sm.addAmbiguity(key("G01", sig), 0.0);
    AmbiguityResolver r(scopeConfig(true), log);
    settle(r, sm);
    ASSERT_TRUE(sm.noteAmbiguityDiscontinuity(key("G01", "L1C")));
    const auto out = r.resolve(sm, std::vector<PppObservation>{});
    EXPECT_EQ(out.release_satellites, (std::vector<std::string>{ "G01" }));
    EXPECT_EQ(r.partnerReleaseCount(), 1);
    EXPECT_EQ(r.thirdSignalOnlyRestartCount(), 0);
    EXPECT_EQ(r.refloatSatellites(sm, out.release_satellites, 10.0), 3);   // L1, L2 and L5 together
}

namespace {

constexpr double kAmbStd = 100.0;

/// The BSSD handover on an uncombined, per-band GPS configuration (pivot elevation threshold 35 degrees), the scope key
/// on or off.
class ThirdSignalRestartPivot : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    SsrCorrectionStore store;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<StateManager> states;
    std::unique_ptr<PppModel> ppp;
    std::unique_ptr<MeasurementModel> model;
    std::unique_ptr<PivotManager> pivots;

    void load(bool scope) {
        const auto path = std::filesystem::temp_directory_path()
            / (std::string("tsr_pivot_") + ::testing::UnitTest::GetInstance()->current_test_info()->name()
               + (scope ? "_on" : "_off") + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_ifb": false, "estimate_sat_biases": false,
                    "state_ambiguity_basis": "per_band",
                    "ambiguity_resolution": {"mode": 0, "third_signal_restart_scope": )" << (scope ? "true" : "false") << R"(},
                    "between_satellite_sd": {"enabled": true, "pivot_min_elevation": 35.0}
                },
                "filter": {"initial_std": {"ambiguity": 100.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        ASSERT_EQ(config.getArThirdSignalRestartScope(), scope);
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        model = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        pivots = std::make_unique<PivotManager>(config, log);
    }

    static PppObservation sat(const std::string& id, double elevation) {
        PppObservation o{};
        o.satellite = id;
        o.system = System::GPS;
        o.elevation = elevation;
        for (const char* s : { "C1W", "L1W", "C2W", "L2W", "C5Q", "L5Q" }) o.observed[s] = 2.0e7;
        return o;
    }
    std::vector<PppObservation> epoch() const { return { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0) }; }
    void handover() { pivots->handlePivotHandover(epoch(), *states, model->ambiguitySeedInput(), ""); }
    int idx(const std::string& k) const { return states->getAmbiguityIndex(k); }
    double x(const std::string& k) const { return states->getStateVector()(idx(k)); }
    double P(const std::string& a, const std::string& b) const { return states->getCovariance()(idx(a), idx(b)); }

    /// G01 the pivot with its L1W and L2W frozen; G02 and G03 float on all three signals.
    void build(bool pivot_has_l5) {
        handover();   // first epoch: G01 recorded as the pivot
        for (const char* s : { "G01", "G02", "G03" })
            for (const char* g : { "L1W", "L2W", "L5Q" }) {
                if (std::string(s) == "G01" && std::string(g) == "L5Q" && !pivot_has_l5) continue;
                states->addAmbiguity(StateKeys::makeAmbiguityKey(s, g), std::string(s) == "G01" ? 0.0 : 3.0);
            }
        pivots->freezePivotAmbiguityCovariance(*states);
        handover();   // undisturbed: the pivot stays
        ASSERT_EQ(pivots->getPivotSatellites().at("GPS"), "G01");
    }

    /// After the response: the pivot kept, its L5 re-zeroed, every L5 single difference refloated, L1/L2 untouched.
    void expectKept(const Eigen::VectorXd& x0) {
        EXPECT_EQ(pivots->getPivotSatellites().at("GPS"), "G01");
        EXPECT_EQ(x("G01_L5Q"), 0.0);
        EXPECT_EQ(P("G01_L5Q", "G01_L5Q"), 0.0);
        for (const char* s : { "G02_L5Q", "G03_L5Q" }) {
            EXPECT_DOUBLE_EQ(P(s, s), kAmbStd * kAmbStd) << s;
            EXPECT_DOUBLE_EQ(x(s), x0(idx(s))) << s;   // value kept
        }
        for (const char* s : { "G02_L1W", "G02_L2W", "G03_L1W", "G03_L2W" })
            EXPECT_DOUBLE_EQ(x(s), x0(idx(s))) << s;
        EXPECT_EQ(P("G01_L1W", "G01_L1W"), 0.0);
        EXPECT_EQ(P("G01_L2W", "G01_L2W"), 0.0);
        EXPECT_EQ(pivots->thirdSignalPivotResponses(), 1);
        EXPECT_EQ(pivots->thirdSignalSdRefloats(), 2);
    }
};

} // namespace

TEST_F(ThirdSignalRestartPivot, FirstEntryOfL5OnThePivotKeepsThePivot) {
    load(true);
    build(false);
    const auto g02 = states->getAmbiguityGeneration("G02_L5Q");
    states->addAmbiguity("G01_L5Q", 0.0);   // the pivot's L5 enters: a column with the birth variance
    const Eigen::VectorXd x0 = states->getStateVector();
    handover();
    expectKept(x0);
    EXPECT_NE(states->getAmbiguityGeneration("G02_L5Q"), g02);   // the single difference restarted
}

TEST_F(ThirdSignalRestartPivot, ACounterStepOnThePivotKeepsThePivot) {
    load(true);
    build(true);
    states->resetAmbiguity("G01_L5Q", kAmbStd);   // the reset of a counter step on the pivot's L5 bias
    const Eigen::VectorXd x0 = states->getStateVector();
    handover();
    expectKept(x0);
}

TEST_F(ThirdSignalRestartPivot, WithTheKeyOffTheL5RestartHandsThePivotOver) {
    load(false);
    build(true);
    states->resetAmbiguity("G01_L5Q", kAmbStd);
    handover();
    EXPECT_EQ(pivots->getPivotSatellites().at("GPS"), "G02");
    EXPECT_EQ(pivots->thirdSignalPivotResponses(), 0);
}

TEST_F(ThirdSignalRestartPivot, AnL1RestartOnThePivotStillHandsOver) {
    load(true);
    build(true);
    states->resetAmbiguity("G01_L1W", kAmbStd);   // a primary column: the scope does not apply
    handover();
    EXPECT_EQ(pivots->getPivotSatellites().at("GPS"), "G02");
    EXPECT_EQ(pivots->thirdSignalPivotResponses(), 0);
}
