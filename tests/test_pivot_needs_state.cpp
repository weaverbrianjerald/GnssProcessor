/**
 * @file test_pivot_needs_state.cpp
 * @brief The BSSD pivot needs states of its own (estimation.between_satellite_sd.pivot_needs_state).
 *
 * A handover converts a constellation's ambiguities and ionospheres with those of the new pivot.  A
 * satellite that has just entered has none, so the handover converts nothing, while the rows become
 * differences against it.  With the key on such a satellite is refused; with it off it is elected as
 * before, and counted.  The cases drive PivotManager on hand-placed states, with observations that carry
 * only what the pivot selection reads (satellite, elevation, observed signals).
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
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
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kAmbStd = 100.0;   ///< The configured initial ambiguity standard deviation (m).

/// A GPS constellation of G01 (the pivot), G02 and G03, all with states; the pivot threshold is the
/// loader's 45 degrees.  G05 is the newcomer.
class PivotNeedsState : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    SsrCorrectionStore store;   // empty, and isolated from the process-wide store
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<StateManager> states;
    std::unique_ptr<PppModel> ppp;
    std::unique_ptr<MeasurementModel> model;   // supplies the handover's seed input
    std::unique_ptr<PivotManager> pivots;

    /// Load the configuration with @p sd_keys inside estimation.between_satellite_sd.
    void load(const std::string& sd_keys) {
        const auto path = std::filesystem::temp_directory_path()
            / (std::string("pivot_needs_state_")
               + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS", "Galileo"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_ifb": false, "estimate_sat_biases": false,
                    "state_ambiguity_basis": "per_band",
                    "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": true)" << sd_keys << R"(}
                },
                "filter": {"initial_std": {"ambiguity": 100.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        ASSERT_TRUE(config.enableBetweenSatelliteSd());
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        model = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        pivots = std::make_unique<PivotManager>(config, log);
    }
    void loadKey(bool on) { load(on ? R"(, "pivot_needs_state": true)" : R"(, "pivot_needs_state": false)"); }

    static PppObservation sat(const std::string& id, double elevation, bool with_l5 = false) {
        PppObservation o{};
        o.satellite = id;
        o.system = systemOfSat(id);
        o.elevation = elevation;
        for (const char* s : { "C1C", "L1C", "C2W", "L2W" }) o.observed[s] = 2.0e7;
        if (with_l5) { o.observed["C5Q"] = 2.0e7; o.observed["L5Q"] = 2.0e7; }
        return o;
    }

    void epoch(const std::vector<PppObservation>& obs, const std::set<std::string>& exclude = {}) {
        pivots->handlePivotHandover(obs, *states, model->ambiguitySeedInput(), "", false, exclude);
    }

    void addBand(const std::string& id, const char* sig, double value) {
        states->addAmbiguity(StateKeys::makeAmbiguityKey(id, sig), value);
    }
    void addStates(const std::string& id, double l1, double l2, double iono) {
        addBand(id, "L1C", l1);
        addBand(id, "L2W", l2);
        states->addIonosphereState(id, iono);
    }

    /// G01 elected, then the states of all three, the pivot's frozen at 0.
    void build() {
        epoch({ sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0) });
        addStates("G01", 0.0, 0.0, 0.0);
        addStates("G02", 5.0, 6.0, 2.0);
        addStates("G03", 8.0, 9.5, 3.0);
        pivots->freezePivotAmbiguityCovariance(*states);
        pivots->freezePivotIonoAndBiasCovariance(*states);
        ASSERT_EQ(pivot(), "G01");
    }

    /// The epoch of the defect: every satellite with states below 45 degrees, the newcomer above.
    static std::vector<PppObservation> newcomerAlone() {
        return { sat("G01", 40.0), sat("G02", 38.0), sat("G03", 35.0), sat("G05", 80.0) };
    }

    std::string pivot(const char* cons = "GPS") const { return pivots->getPivotSatellites().at(cons); }
    double x(const std::string& key) const { return states->getStateVector()(states->getAmbiguityIndex(key)); }
    double iono(const std::string& id) const { return states->getStateVector()(states->getIonosphereIndex(id)); }

    void expectCounts(int handovers, int refusals) const {
        EXPECT_EQ(pivots->statelessHandovers(), handovers);
        EXPECT_EQ(pivots->statelessRefusals(), refusals);
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, TheKeyIsOffUnlessSet) {
    load("");
    EXPECT_FALSE(config.bssdPivotNeedsState());
}

TEST_F(PivotNeedsState, TheKeyIsReadFromTheBetweenSatelliteSection) {
    loadKey(true);
    EXPECT_TRUE(config.bssdPivotNeedsState());
}

// ---------------------------------------------------------------------------
// The newcomer alone above the threshold
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, KeyOffElectsTheNewcomerConvertsNothingAndCountsIt) {
    loadKey(false);
    build();
    const Eigen::VectorXd x0 = states->getStateVector();
    const Eigen::MatrixXd P0 = states->getCovariance();
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G05");
    EXPECT_EQ(states->getStateVector(), x0);   // the defect: still relative to G01
    EXPECT_EQ(states->getCovariance(), P0);
    expectCounts(1, 0);
}

TEST_F(PivotNeedsState, KeyOnKeepsThePresentReference) {
    loadKey(true);
    build();
    const Eigen::VectorXd x0 = states->getStateVector();
    const Eigen::MatrixXd P0 = states->getCovariance();
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G01");
    EXPECT_EQ(states->getStateVector(), x0);   // and rightly so
    EXPECT_EQ(states->getCovariance(), P0);
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, KeyOnTakesASatelliteWithStatesAboveTheThresholdFirst) {
    loadKey(true);
    build();
    epoch({ sat("G01", 40.0), sat("G02", 50.0), sat("G03", 35.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G02");
    EXPECT_DOUBLE_EQ(x("G03_L1C"), 3.0);   // 8 - 5: converted to G02
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, TheNewcomerIsElectedOnceItHasStates) {
    loadKey(true);
    build();
    epoch(newcomerAlone());
    ASSERT_EQ(pivot(), "G01");
    addStates("G05", 10.0, 12.0, 4.0);   // what the state pre-pass does after the choice of the pivot
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G05");
    EXPECT_DOUBLE_EQ(x("G01_L1C"), -10.0);   // converted with G05's own states
    EXPECT_DOUBLE_EQ(x("G02_L2W"), -6.0);
    EXPECT_DOUBLE_EQ(x("G05_L1C"), 0.0);
    EXPECT_DOUBLE_EQ(iono("G03"), -1.0);
    expectCounts(0, 1);
}

// ---------------------------------------------------------------------------
// The reference gone or excluded
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, ReferenceGoneKeyOnTakesTheBestWithStatesAtAnyElevation) {
    loadKey(true);
    build();
    epoch({ sat("G02", 38.0), sat("G03", 35.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G02");
    EXPECT_DOUBLE_EQ(x("G03_L1C"), 3.0);
    EXPECT_DOUBLE_EQ(x("G03_L2W"), 3.5);
    EXPECT_DOUBLE_EQ(iono("G03"), 1.0);
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, ReferenceGoneKeyOffTakesTheNewcomer) {
    loadKey(false);
    build();
    epoch({ sat("G02", 38.0), sat("G03", 35.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G05");
    EXPECT_DOUBLE_EQ(x("G03_L1C"), 8.0);   // not converted
    expectCounts(1, 0);
}

TEST_F(PivotNeedsState, AnExcludedReferenceIsNotKept) {
    loadKey(true);
    build();
    epoch(newcomerAlone(), { "G01" });
    EXPECT_EQ(pivot(), "G02");
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, ReferenceGoneAndNoSatelliteWithStatesLeavesTheUsualChoice) {
    loadKey(true);
    build();
    epoch({ sat("G05", 80.0), sat("G06", 50.0) });
    EXPECT_EQ(pivot(), "G05");
    expectCounts(1, 0);   // it still happens, and is counted
}

// ---------------------------------------------------------------------------
// Cold start, a new constellation
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, ColdStartElectsTheHighest) {
    loadKey(true);
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G05");
    expectCounts(0, 0);
}

TEST_F(PivotNeedsState, WithNoStatesInTheFilterAHandoverIsFree) {
    loadKey(true);
    epoch({ sat("G01", 60.0), sat("G02", 50.0) });
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G05");
    expectCounts(0, 0);
}

TEST_F(PivotNeedsState, ANewConstellationElectsItsFirstReferenceAsBefore) {
    loadKey(true);
    build();
    epoch({ sat("G01", 60.0), sat("G02", 50.0), sat("E05", 80.0), sat("E11", 30.0) });
    EXPECT_EQ(pivot(), "G01");
    EXPECT_EQ(pivot("Galileo"), "E05");
    expectCounts(0, 0);
}

TEST_F(PivotNeedsState, OneConstellationsStatesAskNothingOfAnother) {
    loadKey(true);
    build();
    epoch({ sat("G01", 60.0), sat("E05", 60.0), sat("E11", 50.0) });
    ASSERT_EQ(pivot("Galileo"), "E05");
    epoch({ sat("G01", 60.0), sat("E05", 30.0), sat("E11", 50.0) });   // Galileo has no states yet
    EXPECT_EQ(pivot("Galileo"), "E11");
    expectCounts(0, 0);
}

// ---------------------------------------------------------------------------
// Part of the states missing
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, OneBandsStateMissingIsRefused) {
    loadKey(true);
    build();
    addBand("G05", "L1C", 10.0);
    states->addIonosphereState("G05", 4.0);
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G01");
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, OneBandsStateMissingIsCountedWithTheKeyOff) {
    loadKey(false);
    build();
    addBand("G05", "L1C", 10.0);
    states->addIonosphereState("G05", 4.0);
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G05");
    EXPECT_DOUBLE_EQ(x("G02_L1C"), -5.0);   // L1C converted,
    EXPECT_DOUBLE_EQ(x("G02_L2W"), 6.0);    // L2W not
    expectCounts(1, 0);
}

TEST_F(PivotNeedsState, TheIonosphereMissingIsRefused) {
    loadKey(true);
    build();
    addBand("G05", "L1C", 10.0);
    addBand("G05", "L2W", 12.0);
    epoch(newcomerAlone());
    EXPECT_EQ(pivot(), "G01");
    expectCounts(0, 1);
}

// Only the pivot's own signals get ambiguities under single differences, so a third signal that the present
// pivot lacks has none at any satellite.  Asking for it would bar every satellite that brings it for good.
TEST_F(PivotNeedsState, ASignalWithoutAmbiguitiesAnywhereAsksForNothing) {
    loadKey(true);
    build();
    addStates("G05", 10.0, 12.0, 4.0);
    epoch({ sat("G01", 40.0), sat("G02", 38.0), sat("G03", 35.0), sat("G05", 80.0, true) });
    EXPECT_EQ(pivot(), "G05");
    EXPECT_DOUBLE_EQ(x("G02_L1C"), -5.0);
    expectCounts(0, 0);
}

// ---------------------------------------------------------------------------
// The replacement of a disturbed reference
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, ADisturbedReferenceGoesToASatelliteWithStates) {
    loadKey(true);
    build();
    states->resetAmbiguity("G01_L1C", kAmbStd);
    epoch({ sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G02");
    EXPECT_DOUBLE_EQ(x("G03_L1C"), 3.0);
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, ADisturbedReferenceGoesToTheNewcomerWithTheKeyOff) {
    loadKey(false);
    build();
    states->resetAmbiguity("G01_L1C", kAmbStd);
    epoch({ sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G05");
    expectCounts(1, 0);
}

TEST_F(PivotNeedsState, ADisturbedReferenceStaysWhenNoOtherHasStates) {
    loadKey(true);
    build();
    states->resetAmbiguity("G01_L1C", kAmbStd);
    epoch({ sat("G01", 60.0), sat("G05", 80.0) });
    EXPECT_EQ(pivot(), "G01");
    const int i = states->getAmbiguityIndex("G01_L1C");
    EXPECT_EQ(states->getStateVector()(i), 0.0);   // re-zeroed in place
    EXPECT_EQ(states->getCovariance()(i, i), 0.0);
    expectCounts(0, 1);
}

// ---------------------------------------------------------------------------
// A request that bars every satellite without the third carrier (ewl_pivot_handover)
// ---------------------------------------------------------------------------

namespace {
/// SCRZ, 2026 day 145, 02:10:00: the reference (G01 here, G16 there) sends no L5, and the one satellite that does
/// (G05 here, G27 there) has come back this epoch.
const std::set<std::string> kWithoutL5 = { "G01", "G02", "G03" };
}  // namespace

TEST_F(PivotNeedsState, ARequestThatLeavesOnlyASatelliteWithoutStatesCannotLand) {
    loadKey(true);
    build();
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0),
                                              sat("G05", 70.0, true) };
    EXPECT_FALSE(pivots->forcedHandoverCanLand("GPS", obs, *states, kWithoutL5));

    // Why the engine does not ask then: the election has nothing else left, not even the present reference.
    const Eigen::VectorXd x0 = states->getStateVector();
    pivots->requestForcedHandover("GPS", "test", kWithoutL5);
    epoch(obs);
    EXPECT_EQ(pivot(), "G05");
    EXPECT_EQ(states->getStateVector(), x0);   // the states stay relative to G01
    expectCounts(1, 0);
}

TEST_F(PivotNeedsState, TheRequestLandsOnceTheSatelliteHasStates) {
    loadKey(true);
    build();
    addStates("G05", 10.0, 12.0, 4.0);
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0),
                                              sat("G05", 70.0, true) };
    ASSERT_TRUE(pivots->forcedHandoverCanLand("GPS", obs, *states, kWithoutL5));
    pivots->requestForcedHandover("GPS", "test", kWithoutL5);
    epoch(obs);
    EXPECT_EQ(pivot(), "G05");
    EXPECT_DOUBLE_EQ(x("G01_L1C"), -10.0);
    EXPECT_DOUBLE_EQ(x("G02_L2W"), -6.0);
    EXPECT_DOUBLE_EQ(iono("G03"), -1.0);
    expectCounts(0, 0);
}

TEST_F(PivotNeedsState, TheRequestTakesTheSatelliteWithStatesNotTheOneThatCameBack) {
    loadKey(true);
    build();
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0, true), sat("G03", 40.0),
                                              sat("G05", 70.0, true) };
    ASSERT_TRUE(pivots->forcedHandoverCanLand("GPS", obs, *states, { "G01", "G03" }));
    pivots->requestForcedHandover("GPS", "test", { "G01", "G03" });
    epoch(obs);
    EXPECT_EQ(pivot(), "G02");
    EXPECT_DOUBLE_EQ(x("G03_L1C"), 3.0);
    expectCounts(0, 1);
}

TEST_F(PivotNeedsState, ASatelliteBarredByAPendingRequestIsNoPlaceToLand) {
    loadKey(true);
    build();
    addStates("G05", 10.0, 12.0, 4.0);
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0),
                                              sat("G05", 70.0, true) };
    ASSERT_TRUE(pivots->forcedHandoverCanLand("GPS", obs, *states, kWithoutL5));
    pivots->requestForcedHandover("GPS", "left over from the post-fit test", { "G05" });
    EXPECT_FALSE(pivots->forcedHandoverCanLand("GPS", obs, *states, kWithoutL5));
}

TEST_F(PivotNeedsState, ARequestLandsOnASatelliteWithStatesBelowTheElevationThreshold) {   // 45 degrees
    loadKey(true);
    build();
    // G05 stands higher but came back this epoch; both send the third carrier.
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0, true),
                                              sat("G05", 42.0, true) };
    ASSERT_TRUE(pivots->forcedHandoverCanLand("GPS", obs, *states, { "G01", "G02" }));
    pivots->requestForcedHandover("GPS", "test", { "G01", "G02" });
    epoch(obs);
    EXPECT_EQ(pivot(), "G03");
    EXPECT_DOUBLE_EQ(x("G02_L1C"), -3.0);   // 5 - 8: converted with G03's own states
    EXPECT_EQ(pivots->statelessHandovers(), 0);
}

TEST_F(PivotNeedsState, AnotherConstellationIsNoPlaceToLand) {
    loadKey(true);
    build();
    epoch({ sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0), sat("E05", 80.0) });
    states->addAmbiguity(StateKeys::makeAmbiguityKey("E05", "L1C"), 1.0);
    states->addAmbiguity(StateKeys::makeAmbiguityKey("E05", "L2W"), 1.0);
    states->addIonosphereState("E05", 1.0);
    const std::vector<PppObservation> obs = { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0), sat("E05", 80.0) };
    EXPECT_FALSE(pivots->forcedHandoverCanLand("GPS", obs, *states, kWithoutL5));
}

// ---------------------------------------------------------------------------
// The run-end line
// ---------------------------------------------------------------------------

TEST_F(PivotNeedsState, TheRunEndLineHasBothCounts) {
    loadKey(true);
    build();
    epoch(newcomerAlone());
    EXPECT_EQ(pivots->statelessPivotRunEndLine(),
              "BSSD reference satellites without states: 0 handover(s), 1 refused (pivot_needs_state on)");
}
