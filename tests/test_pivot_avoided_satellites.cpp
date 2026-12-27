/**
 * @file test_pivot_avoided_satellites.cpp
 * @brief The satellites a forced change of the reference avoids while another one will do (@c avoid_sats of
 *        @c PivotManager::requestForcedHandover).
 *
 * A satellite with a row held out of the update is a poor reference: its row stands in every difference of its signal.  It
 * is still better than the slipped one that asked to be replaced, so a request that names every candidate must move the
 * reference all the same.  A stream without one signal's code bias is such a request: every satellite has a held row.
 *
 * Suite @c PivotAvoidedSatellites is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/PivotManager.hpp"
#include "filter/StateManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "measurement/ObservationEquation.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// GPS alone, single-differenced, references from 35 degrees up; G01 is the reference, G02 and G03 follow by elevation.
class PivotAvoidedSatellites : public ::testing::Test {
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

    void SetUp() override {
        const auto path = gnss_test::tempDir()
            / (std::string("avoid_") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS"]},
                "estimation": {"estimate_velocity": false, "estimate_ifb": false, "estimate_sat_biases": false,
                               "ambiguity_resolution": {"mode": 0},
                               "between_satellite_sd": {"enabled": true, "pivot_min_elevation": 35.0}}
            })";
        }
        ASSERT_TRUE(config.loadFromJson(path, log));
        products = std::make_unique<ProductParser>(config, log);
        rinex    = std::make_unique<RinexParser>(config, log, *products);
        states   = std::make_unique<StateManager>(5, log, config);
        ppp      = std::make_unique<PppModel>(config, *products, log, *rinex);
        model    = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        pivots   = std::make_unique<PivotManager>(config, log);
        run(sky(), false);
        ASSERT_EQ(pivots->getPivotSatellites().at("GPS"), "G01");
        for (const char* s : { "G01", "G02", "G03", "G04" })
            for (const char* sig : { "L1W", "L2W" }) states->addAmbiguity(std::string(s) + "_" + sig, 0.0);
    }

    static PppObservation sat(const std::string& id, double elevation) {
        PppObservation o{};
        o.satellite = id;
        o.system = System::GPS;
        o.elevation = elevation;
        for (const char* s : { "C1W", "L1W", "C2W", "L2W" }) o.observed[s] = 2.0e7;
        return o;
    }
    /// G04 is below the elevation threshold.
    static std::vector<PppObservation> sky() {
        return { sat("G01", 60.0), sat("G02", 50.0), sat("G03", 40.0), sat("G04", 12.0) };
    }
    void run(const std::vector<PppObservation>& obs, bool forced_only) {
        pivots->handlePivotHandover(obs, *states, model->ambiguitySeedInput(), "", forced_only);
    }
    /// The reference after a forced change that excludes G01 and avoids @p avoid.
    std::string after(const std::set<std::string>& avoid) {
        pivots->requestForcedHandover("GPS", "test", { "G01" }, {}, avoid);
        run(sky(), true);
        return pivots->getPivotSatellites().at("GPS");
    }
};

}  // namespace

TEST_F(PivotAvoidedSatellites, WithoutAnyTheNextByElevationTakesOver) { EXPECT_EQ(after({}), "G02"); }

TEST_F(PivotAvoidedSatellites, AnAvoidedSatelliteIsPassedOver) { EXPECT_EQ(after({ "G02" }), "G03"); }

TEST_F(PivotAvoidedSatellites, WithEveryCandidateAvoidedTheReferenceStillChanges) {
    EXPECT_EQ(after({ "G01", "G02", "G03", "G04" }), "G02");
}

/// A low satellite is no better reference than an avoided high one.
TEST_F(PivotAvoidedSatellites, ALowSatelliteDoesNotReplaceTheAvoidedOnes) {
    EXPECT_EQ(after({ "G02", "G03" }), "G02");
}

/// The satellites to avoid go with their request: the next one names none.
TEST_F(PivotAvoidedSatellites, TheyAreForgottenWithTheRequest) {
    ASSERT_EQ(after({ "G02" }), "G03");
    run(sky(), false);
    pivots->requestForcedHandover("GPS", "test", { "G03" });
    run(sky(), true);
    EXPECT_NE(pivots->getPivotSatellites().at("GPS"), "G03");
    EXPECT_NE(pivots->getPivotSatellites().at("GPS"), "G04");
}
