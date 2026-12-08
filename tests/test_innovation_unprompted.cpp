/**
 * @file test_innovation_unprompted.cpp
 * @brief A satellite the innovations name is reset though no post-fit row is over its limit (key
 *        estimation.innovation_identification_unprompted_slip_m): the ionosphere-free size of its slip, the decision, the
 *        reset in the filter's update, and the key.
 *
 * Suites @c InnovationUnprompted, @c InnovationUnpromptedFilter and @c InnovationUnpromptedConfig are owned solely by
 * this file.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "filter/InnovationIdentification.hpp"
#include "filter/KalmanFilter.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

const double kL1  = Constants::SPEED_OF_LIGHT / Constants::GPS_L1_FREQ;
const double kL2  = Constants::SPEED_OF_LIGHT / Constants::GPS_L2_FREQ;
const double kE1  = Constants::SPEED_OF_LIGHT / Constants::GAL_E1_FREQ;
const double kE5a = Constants::SPEED_OF_LIGHT / Constants::GAL_E5A_FREQ;
const double kNaN = std::numeric_limits<double>::quiet_NaN();

using Metres = std::map<std::string, double>;   ///< By signal.

const Metres kGps{ { "L1C", kL1 }, { "L2W", kL2 } };       ///< The wavelengths.
const Metres kGalileo{ { "L1C", kE1 }, { "L5Q", kE5a } };

/// The ionosphere-free size of a slip.
double size(const Metres& slip, const Metres& wavelengths) {
    InnovationIdentity id;
    id.slip_m = slip;
    return identityIonosphereFreeSlip(id, wavelengths);
}

/// A clear identity.
InnovationIdentity named() {
    InnovationIdentity id;
    id.valid = id.clear = true;
    id.sat   = "G05";
    return id;
}

// ---- The size ---------------------------------------------------------------------------------------------------------

TEST(InnovationUnprompted, OneCycleOnBothPhases) {
    EXPECT_NEAR(size({ { "L1C", kL1 }, { "L2W", kL2 } }, kGps), 0.1070, 1e-4);
    EXPECT_NEAR(size({ { "L1C", -kL1 }, { "L2W", -kL2 } }, kGps), -0.1070, 1e-4);
    EXPECT_NEAR(size({ { "L1C", kE1 }, { "L5Q", kE5a } }, kGalileo), 0.1089, 1e-4);
}

TEST(InnovationUnprompted, OneCycleOnOnePhase) {
    EXPECT_NEAR(size({ { "L1C", kL1 }, { "L2W", 0.0 } }, kGps), 0.4844, 1e-4);
    EXPECT_NEAR(size({ { "L1C", 0.0 }, { "L2W", kL2 } }, kGps), -0.3775, 1e-4);
}

TEST(InnovationUnprompted, AStepOfTheIonosphereHasNoSize) {
    EXPECT_NEAR(size({ { "L1C", -0.5 }, { "L2W", -0.5 * kL2 * kL2 / (kL1 * kL1) } }, kGps), 0.0, 1e-12);
    EXPECT_NEAR(size({ { "L1C", -0.5 }, { "L5Q", -0.5 * kE5a * kE5a / (kE1 * kE1) } }, kGalileo), 0.0, 1e-12);
}

TEST(InnovationUnprompted, ASlipThatIsNotOnTwoFrequenciesHasNone) {
    EXPECT_TRUE(std::isnan(size({}, kGps)));
    EXPECT_TRUE(std::isnan(size({ { "L1C", kL1 } }, kGps)));
    EXPECT_TRUE(std::isnan(size({ { "L1C", kL1 }, { "L1W", kL1 } }, { { "L1C", kL1 }, { "L1W", kL1 } })));
    EXPECT_TRUE(std::isnan(size({ { "L1C", kL1 }, { "L2W", kL2 } }, { { "L1C", kL1 } })));
    EXPECT_TRUE(std::isnan(size({ { "L1C", kL1 }, { "L2W", kL2 } }, { { "L1C", kL1 }, { "L2W", 0.0 } })));
    EXPECT_TRUE(std::isnan(size({ { "L1C", kL1 }, { "L2W", kL2 }, { "L5Q", 0.25 } },
                                { { "L1C", kL1 }, { "L2W", kL2 }, { "L5Q", 0.25 } })));
}

// ---- The decision -----------------------------------------------------------------------------------------------------

TEST(InnovationUnprompted, TheSizeDecides) {
    for (const double sign : { +1.0, -1.0 }) {
        EXPECT_EQ(decideUnpromptedReset(named(), false, sign * 0.081, 0.08), UnpromptedReset::Reset);
        EXPECT_EQ(decideUnpromptedReset(named(), false, sign * 0.080, 0.08), UnpromptedReset::Reset);
        EXPECT_EQ(decideUnpromptedReset(named(), false, sign * 0.079, 0.08), UnpromptedReset::Small);
    }
}

TEST(InnovationUnprompted, WithoutAClearIdentityOrTheKeyThereIsNothingToDecide) {
    InnovationIdentity id = named();
    EXPECT_EQ(decideUnpromptedReset(id, false, 1.0, 0.0), UnpromptedReset::No);
    id.clear = false;
    EXPECT_EQ(decideUnpromptedReset(id, false, 1.0, 0.08), UnpromptedReset::No);
    id       = named();
    id.valid = false;
    EXPECT_EQ(decideUnpromptedReset(id, false, 1.0, 0.08), UnpromptedReset::No);
}

TEST(InnovationUnprompted, ThePivotAndASlipWithoutASizeAreLeftIn) {
    EXPECT_EQ(decideUnpromptedReset(named(), true, 1.0, 0.08), UnpromptedReset::Pivot);
    EXPECT_EQ(decideUnpromptedReset(named(), false, kNaN, 0.08), UnpromptedReset::NoSize);
}

// ---- The filter -------------------------------------------------------------------------------------------------------

/// A configuration with these estimation keys.
bool load(const std::string& estimation, GnssConfig& config, LogManager& log) {
    const auto path = gnss_test::tempDir() / "innovation_unprompted.json";
    {
        std::ofstream out(path);
        out << R"({"processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]}, "estimation": {)" << estimation
            << R"("estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                  "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0},
                  "between_satellite_sd": {"enabled": true}},
                "filter": {"initial_std": {"position": 10.0, "clock": 100.0, "troposphere": 0.1, "ionosphere": 1.0,
                                           "ambiguity": 100.0}}})";
    }
    const bool ok = config.loadFromJson(path, log);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return ok;
}

/// Six GPS satellites against the pivot G12.  The rows read the ambiguities alone, whose standard deviation is one cycle
/// over 4.5, so a slip of one cycle goes into them and leaves no residual.
class InnovationUnpromptedFilter : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser>   rinex;
    std::unique_ptr<StateManager>  states;
    std::unique_ptr<PppModel>      model;
    std::unique_ptr<KalmanFilter>  filter;
    const std::vector<std::string> sats{ "G05", "G06", "G09", "G19", "G24", "G25" };
    double tow{ 345600.0 };

    void build(bool key) {
        ASSERT_TRUE(load(std::string(R"("innovation_identification": true, )")
                             + (key ? R"("innovation_identification_unprompted_slip_m": 0.08, )" : ""),
                         config, log));
        products = std::make_unique<ProductParser>(config, log);
        rinex    = std::make_unique<RinexParser>(config, log, *products);
        states   = std::make_unique<StateManager>(5, log, config);
        model    = std::make_unique<PppModel>(config, *products, log, *rinex);
        filter   = std::make_unique<KalmanFilter>(*states, config, log, *model);
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) states->addAmbiguity(sat + "_" + signal, 0.0, wavelength / 4.5);
        states->setFrozenPivotSatellites({ "G12" });
    }

    /// One pass of the epoch's update, without the rows in @p out.
    KalmanFilter::UpdateResult pass(const std::map<std::string, Metres>& slips, const std::set<std::string>& out = {}) {
        EpochMeasurement m;
        m.time = GnssTime{ 2400, tow };
        std::vector<double> innovations;
        std::vector<int>    columns;
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) {
                if (out.count(sat + "_" + signal)) continue;
                const auto own   = slips.find(sat);
                const auto pivot = slips.find("G12");
                innovations.push_back((own != slips.end() ? own->second.at(signal) : 0.0)
                                      - (pivot != slips.end() ? pivot->second.at(signal) : 0.0));
                columns.push_back(states->getAmbiguityIndex(sat + "_" + signal));
                m.satellite_ids.push_back(sat + "-G12");
                m.signal_types.push_back(signal);
            }
        const auto rows = static_cast<Eigen::Index>(innovations.size());
        m.innovations   = Eigen::Map<const Eigen::VectorXd>(innovations.data(), rows);
        m.R_v           = Eigen::VectorXd::Constant(rows, 0.003 * 0.003);
        m.H             = Eigen::MatrixXd::Zero(rows, static_cast<Eigen::Index>(states->getStateSize()));
        for (Eigen::Index i = 0; i < rows; ++i) m.H(i, columns[static_cast<std::size_t>(i)]) = 1.0;
        const KalmanFilter::UpdateResult result = filter->update(m);
        excluded = m.excluded_measurements;
        return result;
    }
    std::set<std::string> excluded;   ///< By the last pass.

    /// The ambiguities that are reset (their variance is back at the configured 100 m standard deviation).
    std::set<std::string> resetKeys() const {
        std::set<std::string> out;
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) {
                const int i = states->getAmbiguityIndex(sat + "_" + signal);
                if (states->getCovariance()(i, i) > 1.0) out.insert(sat + "_" + signal);
            }
        return out;
    }
    /// The epoch's line of this rule; empty when there is none.
    std::string line() const {
        for (const std::string& text : filter->takeDefaultLogLines())
            if (text.rfind("Innovation identification, no row over the limit: ", 0) == 0) return text.substr(50);
        return {};
    }
    bool runEndSays(const std::string& text) const {
        return filter->innovationIdentificationRunEndLine().find(text) != std::string::npos;
    }

    const Metres oneCycle{ { "L1C", kL1 }, { "L2W", kL2 } };
    const std::set<std::string> both{ "G05_L1C", "G05_L2W" };
};

using Result = KalmanFilter::UpdateResult;

TEST_F(InnovationUnpromptedFilter, WithTheKeyOffTheSlipIsLeftIn) {
    build(false);
    EXPECT_EQ(pass({ { "G05", oneCycle } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "");
    EXPECT_TRUE(runEndSays("1 epochs tested, 1 with a satellite clear; post-fit actions on the named satellite 0"));
    EXPECT_FALSE(runEndSays("no post-fit row over the limit"));
}

TEST_F(InnovationUnpromptedFilter, WithTheKeyOnThatSatelliteIsResetAlone) {
    build(true);
    EXPECT_EQ(pass({ { "G05", oneCycle } }), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(excluded, both);
    EXPECT_EQ(line(), "G05 reset, ionosphere-free slip +0.107 m");
    EXPECT_TRUE(runEndSays("post-fit actions on the named satellite 1"));
    EXPECT_TRUE(runEndSays("named with no post-fit row over the limit: reset 1, left in 0"));
}

TEST_F(InnovationUnpromptedFilter, ANegativeSlipIsResetToo) {
    build(true);
    EXPECT_EQ(pass({ { "G05", { { "L1C", -kL1 }, { "L2W", -kL2 } } } }), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(line(), "G05 reset, ionosphere-free slip -0.107 m");
}

TEST_F(InnovationUnpromptedFilter, OnceAnEpoch) {
    build(true);
    EXPECT_EQ(pass({ { "G05", oneCycle } }), Result::NeedsMeasurementRebuild);
    const std::map<std::string, Metres> next{ { "G06", oneCycle } };
    EXPECT_EQ(pass(next, both), Result::Applied);                     // the same epoch, solved again without G05
    EXPECT_EQ(resetKeys(), both);
    tow += 30.0;
    EXPECT_EQ(pass({}), Result::Applied);                             // nothing named
    EXPECT_TRUE(runEndSays("reset 1, left in 0"));
}

TEST_F(InnovationUnpromptedFilter, AStepOfTheIonosphereIsLeftIn) {
    build(true);
    const Metres step{ { "L1C", kL1 }, { "L2W", kL1 * kL2 * kL2 / (kL1 * kL1) } };
    EXPECT_EQ(pass({ { "G05", step } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "G05 left in, ionosphere-free slip +0.000 m under 0.080");
    EXPECT_TRUE(runEndSays("reset 0, left in 1 (ionosphere-free slip under 0.080 m 1,"));
}

TEST_F(InnovationUnpromptedFilter, ASmallSlipIsLeftIn) {
    build(true);
    EXPECT_EQ(pass({ { "G05", { { "L1C", 0.135 }, { "L2W", 0.175 } } } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "G05 left in, ionosphere-free slip +0.073 m under 0.080");
}

TEST_F(InnovationUnpromptedFilter, ASlipUnderAQuarterCycleOnBothPhasesIsLeftIn) {
    build(true);
    // A smaller prior, so that the slip is still significant: 4.5 cm and -5 cm, 19 cm in the ionosphere-free combination.
    Eigen::MatrixXd P = states->getCovariance();
    for (const std::string& key : both) {
        const int i = states->getAmbiguityIndex(key);
        P(i, i)     = 0.01 * 0.01;
    }
    states->setCovariance(P);
    EXPECT_EQ(pass({ { "G05", { { "L1C", 0.045 }, { "L2W", -0.050 } } } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "G05 left in under the sub-cycle floor or without a row, ionosphere-free slip +0.192 m");
    EXPECT_TRUE(runEndSays("without a row 1)"));
}

TEST_F(InnovationUnpromptedFilter, OnePhaseIsLeftIn) {
    build(true);
    EXPECT_EQ(pass({ { "G05", oneCycle } }, { "G05_L2W" }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "G05 left in, not on two frequencies");
}

TEST_F(InnovationUnpromptedFilter, ThePivotIsLeftIn) {
    build(true);
    EXPECT_EQ(pass({ { "G12", oneCycle } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "G12 left in, the pivot");
    EXPECT_TRUE(runEndSays("the pivot 1,"));
}

TEST_F(InnovationUnpromptedFilter, TwoSlippedSatellitesAreNotClear) {
    build(true);
    EXPECT_EQ(pass({ { "G05", oneCycle }, { "G19", oneCycle } }), Result::Applied);
    EXPECT_EQ(resetKeys(), std::set<std::string>{});
    EXPECT_EQ(line(), "");
    EXPECT_TRUE(runEndSays("reset 0, left in 0"));
}

// ---- The key ----------------------------------------------------------------------------------------------------------

/// The key as loaded; NaN when the configuration is refused.
double loaded(const std::string& estimation) {
    LogManager log;
    GnssConfig config;
    return load(estimation, config, log) ? config.innovationIdentificationUnpromptedSlipM() : kNaN;
}

TEST(InnovationUnpromptedConfig, TheDefaultIsOff) {
    EXPECT_EQ(loaded(""), 0.0);
    EXPECT_EQ(loaded(R"("innovation_identification": true, )"), 0.0);
}

TEST(InnovationUnpromptedConfig, ItIsReadWithTheIdentification) {
    const std::string key = R"("innovation_identification_unprompted_slip_m": 0.08, )";
    EXPECT_EQ(loaded(R"("innovation_identification": true, )" + key), 0.08);
    EXPECT_EQ(loaded(key), 0.0);
}

TEST(InnovationUnpromptedConfig, TheIterationTurnsItOff) {
    EXPECT_EQ(loaded(R"("innovation_identification": true, "innovation_identification_pivot_handover": true,
                        "innovation_identification_iterate": true, "innovation_identification_unprompted_slip_m": 0.08, )"),
              0.0);
}

TEST(InnovationUnpromptedConfig, ANegativeSizeIsRefused) {
    EXPECT_TRUE(std::isnan(loaded(R"("innovation_identification": true,
                                     "innovation_identification_unprompted_slip_m": -0.08, )")));
}

} // namespace
} // namespace GnssProcessor
