/**
 * @file test_pivot_keeps_held_pairs.cpp
 * @brief A satellite started anew does not become the reference beside held pairs
 *        (estimation.between_satellite_sd.pivot_keeps_held_pairs).
 *
 * A handover gives every pair of the constellation the new reference's variance in common.  1e6 m^2 of a satellite reset
 * this epoch leave rounding of 4e-9 m^2 in the next update, as much as held pairs know of each other.  With the key on the
 * present reference is kept, also below 45 degrees; with it off the satellite is taken as before, and counted.  With
 * nothing held neither happens.  The cases drive PivotManager on hand-placed states, with observations that carry only
 * what the choice reads (satellite, elevation, observed signals).
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
#include "filter/CovarianceRounding.hpp"
#include "filter/PivotManager.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "measurement/ObservationEquation.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kFresh = 1.0e6;     ///< A reset ambiguity's variance (m^2).
constexpr double kHeld = 1.0e-8;     ///< A held pair's (m^2).
constexpr double kFloat = 1.0e-3;    ///< A well converged float pair's (m^2).
constexpr double kSettled = 0.06;    ///< A satellite's one update after its reset (m^2).

/// E18, the present reference, stands at 44 degrees; E25 at 84 is started anew.  The reference needs 45.
class PivotKeepsHeldPairs : public ::testing::Test {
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

    void load(const std::string& sd_keys) {
        const auto path = gnss_test::tempDir()
            / (std::string("pivot_pairs_") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS", "Galileo"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_ifb": false, "estimate_sat_biases": false,
                    "state_ambiguity_basis": "per_band", "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": true, "pivot_needs_state": true)" << sd_keys << R"(}
                },
                "filter": {"initial_std": {"ambiguity": 1000.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        model = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        pivots = std::make_unique<PivotManager>(config, log);
    }
    void loadKey(bool on) {
        load(on ? R"(, "pivot_keeps_held_pairs": true)" : R"(, "pivot_keeps_held_pairs": false)");
        EXPECT_EQ(config.bssdPivotKeepsHeldPairs(), on);
    }

    static PppObservation sat(const std::string& id, double elevation, bool with_l5 = true) {
        PppObservation o{};
        o.satellite = id;
        o.system = systemOfSat(id);
        o.elevation = elevation;
        for (const char* s : { "C1C", "L1C" }) o.observed[s] = 2.0e7;
        if (with_l5)
            for (const char* s : { "C5Q", "L5Q" }) o.observed[s] = 2.0e7;
        return o;
    }
    void epoch(const std::vector<PppObservation>& obs) {
        pivots->handlePivotHandover(obs, *states, model->ambiguitySeedInput(), "", false, {});
    }

    /// The variance of a satellite's two pairs, without covariance to any other state.
    void setVariance(const std::string& id, double variance) {
        Eigen::MatrixXd P = states->getCovariance();
        for (const char* sig : { "L1C", "L5Q" }) {
            const int i = states->getAmbiguityIndex(StateKeys::makeAmbiguityKey(id, sig));
            P.row(i).setZero();
            P.col(i).setZero();
            P(i, i) = variance;
        }
        states->setCovariance(P);
    }

    /// E18 elected, then the states of all four, those of E02 and E36 with @p variance against it, E25's with @p e25.
    void build(double variance, double e25) {
        epoch({ sat("E18", 60.0), sat("E02", 34.0), sat("E36", 39.0), sat("E25", 50.0) });
        for (const char* id : { "E18", "E02", "E36", "E25" }) {
            const double value = std::string(id) == "E18" ? 0.0 : 1.0;   // the reference stands at zero
            for (const char* sig : { "L1C", "L5Q" }) states->addAmbiguity(StateKeys::makeAmbiguityKey(id, sig), value);
            states->addIonosphereState(id, value);
        }
        pivots->freezePivotAmbiguityCovariance(*states);
        pivots->freezePivotIonoAndBiasCovariance(*states);
        setVariance("E02", variance);
        setVariance("E36", variance);
        setVariance("E25", e25);
        ASSERT_EQ(pivot(), "E18");
    }
    /// The epoch of the case: the reference below 45 degrees, the satellite started anew the only one above.
    static std::vector<PppObservation> theCase(double reference_elevation = 44.0) {
        return { sat("E18", reference_elevation), sat("E02", 34.0), sat("E36", 39.0), sat("E25", 84.0) };
    }
    std::string pivot() const { return pivots->getPivotSatellites().at("Galileo"); }
    void expectCounts(int refusals, int left) const {
        EXPECT_EQ(pivots->roundingRefusals(), refusals);
        EXPECT_EQ(pivots->roundingChoicesLeft(), left);
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

TEST_F(PivotKeepsHeldPairs, TheKeyIsOffUnlessSet) {
    load("");
    EXPECT_FALSE(config.bssdPivotKeepsHeldPairs());
}

// ---------------------------------------------------------------------------
// The case
// ---------------------------------------------------------------------------

TEST_F(PivotKeepsHeldPairs, KeyOnKeepsThePresentReferenceBelowTheThreshold) {
    loadKey(true);
    build(kHeld, kFresh);
    const Eigen::MatrixXd P = states->getCovariance();
    epoch(theCase());
    EXPECT_EQ(pivot(), "E18");
    EXPECT_EQ(states->getCovariance(), P);
    expectCounts(1, 0);
    EXPECT_NE(pivots->roundingPivotRunEndLine().find("1 refused"), std::string::npos);
}

TEST_F(PivotKeepsHeldPairs, KeyOffTakesItGivesEveryPairItsVarianceAndCountsIt) {
    loadKey(false);
    build(kHeld, kFresh);
    epoch(theCase());
    EXPECT_EQ(pivot(), "E25");
    const int i = states->getAmbiguityIndex("E02_L1C"), j = states->getAmbiguityIndex("E36_L1C");
    EXPECT_DOUBLE_EQ(states->getCovariance()(i, j), kFresh);   // what the next update has to cancel
    expectCounts(1, 0);
}

TEST_F(PivotKeepsHeldPairs, TheReferenceNoLongerGoesBackAndForth) {
    loadKey(true);
    build(kHeld, kFresh);
    for (int k = 0; k < 6; ++k) {   // reset at every epoch, as while its phase bias is not settled
        epoch(theCase());
        EXPECT_EQ(pivot(), "E18");
        setVariance("E25", kFresh);
    }
    setVariance("E25", kSettled);   // the first epoch without a reset
    epoch(theCase());
    EXPECT_EQ(pivot(), "E25");
    expectCounts(6, 0);
}

// ---------------------------------------------------------------------------
// The bound follows from the pairs
// ---------------------------------------------------------------------------

TEST_F(PivotKeepsHeldPairs, WithNothingHeldItNeverActs) {
    loadKey(true);
    build(kFloat, kFresh);
    epoch(theCase());
    EXPECT_EQ(pivot(), "E25");
    expectCounts(0, 0);
    EXPECT_TRUE(pivots->roundingPivotRunEndLine().empty());
}

TEST_F(PivotKeepsHeldPairs, AQuarterOfTheInitialVarianceIsStillTooMuch) {
    loadKey(true);
    build(kHeld, 0.25 * kFresh);
    epoch(theCase());
    EXPECT_EQ(pivot(), "E18");
    expectCounts(1, 0);
}

TEST_F(PivotKeepsHeldPairs, ASatelliteOneUpdateAfterItsResetIsTaken) {
    loadKey(true);
    build(kHeld, kSettled);
    epoch(theCase());
    EXPECT_EQ(pivot(), "E25");
    expectCounts(0, 0);
}

TEST_F(PivotKeepsHeldPairs, PairsHeldAgainstEachOtherCountThoughTheReferenceIsNotHeld) {
    loadKey(true);
    build(kFloat, kFresh);
    Eigen::MatrixXd P = states->getCovariance();
    const int i = states->getAmbiguityIndex("E02_L1C"), j = states->getAmbiguityIndex("E36_L1C");
    P(i, j) = P(j, i) = kFloat - 0.5 * kHeld;   // the difference of the two stands at 1e-8
    states->setCovariance(P);
    epoch(theCase());
    EXPECT_EQ(pivot(), "E18");
    expectCounts(1, 0);
}

// ---------------------------------------------------------------------------
// Which one instead
// ---------------------------------------------------------------------------

/// 10 m of sigma cost a candidate as much of its score as 1000 m do, so the higher satellite would be chosen.
TEST_F(PivotKeepsHeldPairs, AnUnsettledSatelliteAboveTheThresholdIsTakenBeforeThePresentReference) {
    loadKey(true);
    build(kHeld, kFresh);
    setVariance("E02", 100.0);
    epoch({ sat("E18", 44.0), sat("E02", 50.0), sat("E36", 39.0), sat("E25", 84.0) });
    EXPECT_EQ(pivot(), "E02");
    expectCounts(1, 0);
}

/// A settled satellite is chosen without the rule: the score counts the variance.
TEST_F(PivotKeepsHeldPairs, ASettledSatelliteAboveTheThresholdNeedsNoRefusal) {
    loadKey(true);
    build(kHeld, kFresh);
    epoch({ sat("E18", 44.0), sat("E02", 50.0), sat("E36", 39.0), sat("E25", 84.0) });
    EXPECT_EQ(pivot(), "E02");
    expectCounts(0, 0);
}

/// A reference without L5Q would leave every Galileo pair without it.
TEST_F(PivotKeepsHeldPairs, ASatelliteWithFewerSignalsIsNoAlternative) {
    loadKey(true);
    build(kHeld, kFresh);
    epoch({ sat("E18", 44.0), sat("E02", 50.0, false), sat("E36", 39.0), sat("E25", 84.0) });
    EXPECT_EQ(pivot(), "E18");
    expectCounts(1, 0);
}

TEST_F(PivotKeepsHeldPairs, WhereAllOthersHaveFewerSignalsTheChoiceStays) {
    loadKey(true);
    build(kHeld, kFresh);
    epoch({ sat("E18", 44.0, false), sat("E02", 34.0, false), sat("E36", 39.0, false), sat("E25", 84.0) });
    EXPECT_EQ(pivot(), "E25");
    expectCounts(0, 1);
}

TEST_F(PivotKeepsHeldPairs, AReferenceBelowTwentyDegreesGivesWayToTheBestAtAnyElevation) {
    loadKey(true);
    build(kHeld, kFresh);
    epoch(theCase(19.0));
    EXPECT_EQ(pivot(), "E36");   // 39 degrees
    expectCounts(1, 0);
}

TEST_F(PivotKeepsHeldPairs, WhereEveryOtherIsStartedAnewAForcedChangeGoesAsBefore) {
    loadKey(true);
    build(kHeld, kFresh);
    setVariance("E36", kFresh);   // E02 alone is held, and out of view
    setVariance("E18", kFresh);   // the reference itself is reset
    epoch({ sat("E18", 60.0), sat("E36", 39.0), sat("E25", 84.0) });
    EXPECT_EQ(pivot(), "E25");
    expectCounts(0, 1);
}

TEST_F(PivotKeepsHeldPairs, AResetReferenceIsReplacedByAGoodSatelliteNotByAFreshOne) {
    loadKey(true);
    build(kHeld, kFresh);
    setVariance("E18", kFresh);
    epoch({ sat("E18", 60.0), sat("E02", 34.0), sat("E36", 39.0), sat("E25", 84.0) });
    EXPECT_TRUE(pivot() == "E02" || pivot() == "E36") << pivot();
    EXPECT_LT(states->getCovariance()(states->getAmbiguityIndex("E02_L1C"), states->getAmbiguityIndex("E36_L1C")), 1.0);
}
