/**
 * @file test_innovation_unprompted.cpp
 * @brief A satellite the innovations name is reset though no post-fit row is over its limit (key
 *        estimation.innovation_identification_unprompted_slip_m): the ionosphere-free size of its slip, what of it
 *        stood in the residuals of the epoch before, the decision, the reset in the filter's update, and the key.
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

using Metres = std::map<std::string, double>;        ///< By signal.
using Slips  = std::map<std::string, Metres>;        ///< By satellite.
using Names  = std::vector<std::string>;

const Metres kGps{ { "L1C", kL1 }, { "L2W", kL2 } };       ///< The wavelengths.
const Metres kGalileo{ { "L1C", kE1 }, { "L5Q", kE5a } };

/// A slip of this ionosphere-free size (m): the same number of cycles on both phases.
Metres slip(double size_m) {
    const double cycles = size_m * (kL1 + kL2) / (kL1 * kL2);
    return { { "L1C", cycles * kL1 }, { "L2W", cycles * kL2 } };
}

/// A clear identity.
InnovationIdentity named() {
    InnovationIdentity id;
    id.valid = id.clear = true;
    id.sat   = "G05";
    return id;
}

/// What lets a satellite be reset.
UnpromptedEvidence broken(double slip_m = 0.107, double before_m = 0.0) {
    UnpromptedEvidence e;
    e.slip_m   = slip_m;
    e.before_m = before_m;
    e.others   = 5;
    return e;
}

// ---- The size -------------------------------------------------------------------------------------------------------

TEST(InnovationUnprompted, OneCycleOnBothPhases) {
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", kL1 }, { "L2W", kL2 } }, kGps), 0.1070, 1e-4);
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", -kL1 }, { "L2W", -kL2 } }, kGps), -0.1070, 1e-4);
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", kE1 }, { "L5Q", kE5a } }, kGalileo), 0.1089, 1e-4);
}

TEST(InnovationUnprompted, OneCycleOnOnePhase) {
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", kL1 }, { "L2W", 0.0 } }, kGps), 0.4844, 1e-4);
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", 0.0 }, { "L2W", kL2 } }, kGps), -0.3775, 1e-4);
}

TEST(InnovationUnprompted, AStepOfTheIonosphereHasNoSize) {
    const double l2 = -0.5 * kL2 * kL2 / (kL1 * kL1), e5a = -0.5 * kE5a * kE5a / (kE1 * kE1);
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", -0.5 }, { "L2W", l2 } }, kGps), 0.0, 1e-12);
    EXPECT_NEAR(ionosphereFreeSlip({ { "L1C", -0.5 }, { "L5Q", e5a } }, kGalileo), 0.0, 1e-12);
}

TEST(InnovationUnprompted, ASlipThatIsNotOnTwoFrequenciesHasNone) {
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({}, kGps)));
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({ { "L1C", kL1 } }, kGps)));
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({ { "L1C", kL1 }, { "L1W", kL1 } }, { { "L1C", kL1 }, { "L1W", kL1 } })));
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({ { "L1C", kL1 }, { "L2W", kL2 } }, { { "L1C", kL1 } })));
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({ { "L1C", kL1 }, { "L2W", kL2 } }, { { "L1C", kL1 }, { "L2W", 0.0 } })));
    EXPECT_TRUE(std::isnan(ionosphereFreeSlip({ { "L1C", kL1 }, { "L2W", kL2 }, { "L5Q", 0.25 } },
                                              { { "L1C", kL1 }, { "L2W", kL2 }, { "L5Q", 0.25 } })));
}

// ---- The residuals of the epoch before ------------------------------------------------------------------------------

TEST(InnovationUnprompted, TheResidualsAreKeptWithThePivotAtZero) {
    Eigen::VectorXd residuals(5);
    residuals << 0.01, 0.02, 0.5, kNaN, 0.03;
    const PhaseResiduals kept = phaseResiduals({ "G05-G12", "G05-G12", "G05-G12", "G06-G12", "E01" },
                                               { "L1C", "L2W", "C1C", "L1C", "L1C" }, residuals);
    const PhaseResiduals expected{ { "G05", { { "L1C", 0.01 }, { "L2W", 0.02 } } },
                                   { "G12", { { "L1C", 0.0 }, { "L2W", 0.0 } } },
                                   { "E01", { { "L1C", 0.03 } } } };   // no code, no NaN; E01 is undifferenced
    EXPECT_EQ(kept, expected);
}

TEST(InnovationUnprompted, AChangedPivotIsDifferencedAway) {
    const PhaseResiduals kept{ { "G05", { { "L1C", 0.01 } } },
                               { "G06", { { "L1C", 0.04 } } },
                               { "G12", { { "L1C", 0.0 } } } };
    const Names l1{ "L1C", "L1C" };
    const Eigen::VectorXd same = residualsOnRows(kept, { "G05-G12", "G06-G12" }, l1);
    EXPECT_DOUBLE_EQ(same(0), 0.01);
    EXPECT_DOUBLE_EQ(same(1), 0.04);
    const Eigen::VectorXd changed = residualsOnRows(kept, { "G05-G06", "G12-G06" }, l1);
    EXPECT_DOUBLE_EQ(changed(0), 0.01 - 0.04);
    EXPECT_DOUBLE_EQ(changed(1), -0.04);
}

TEST(InnovationUnprompted, ARowHasNoneWithoutItsSatelliteItsPivotOrItsSignal) {
    const PhaseResiduals kept{ { "G05", { { "L1C", 0.01 } } },
                               { "G12", { { "L1C", 0.0 } } },
                               { "E01", { { "L1C", 0.02 } } } };
    const Eigen::VectorXd rows = residualsOnRows(kept, { "G05-G12", "G07-G12", "G05-G07", "G05-G12", "G05-G12", "E01" },
                                                 { "L1C", "L1C", "L1C", "L2W", "C1C", "L1C" });
    EXPECT_DOUBLE_EQ(rows(0), 0.01);
    for (const int none : { 1, 2, 3, 4 }) EXPECT_TRUE(std::isnan(rows(none))) << none;
    EXPECT_DOUBLE_EQ(rows(5), 0.02);
}

TEST(InnovationUnprompted, TheSlipOfASatelliteIsTheEstimateOfTheIdentification) {
    const Names ids{ "G05-G12", "G05-G12", "G06-G12", "G06-G12", "G09-G12", "G09-G12" };
    const Names sigs{ "L1C", "L2W", "L1C", "L2W", "L1C", "L2W" };
    Eigen::MatrixXd S = Eigen::MatrixXd::Constant(6, 6, 2e-5);   // the rows have the pivot in common
    S.diagonal().array() += 1e-5;
    const Eigen::MatrixXd S_inv = S.inverse();
    Eigen::VectorXd v(6);
    v << 0.190, 0.244, 0.002, -0.001, 0.0, 0.003;
    const InnovationIdentity id = identifySlippedSatellite(ids, sigs, v, S_inv);
    ASSERT_EQ(id.sat, "G05");
    const Metres all = satelliteSlip("G05", ids, sigs, v, S_inv);
    ASSERT_EQ(all.size(), 2u);
    for (const auto& [sig, est] : all) EXPECT_NEAR(est, id.slip_m.at(sig), 1e-12);

    // What stood before and what came since add up to it.
    Eigen::VectorXd before(6);
    before << 0.03, 0.05, 0.001, 0.0, -0.002, 0.001;
    const Metres stood = satelliteSlip("G05", ids, sigs, before, S_inv);
    const Metres came  = satelliteSlip("G05", ids, sigs, v - before, S_inv);
    ASSERT_EQ(stood.size(), 2u);
    ASSERT_EQ(came.size(), 2u);
    for (const auto& [sig, est] : all) EXPECT_NEAR(stood.at(sig) + came.at(sig), est, 1e-12);

    // Another satellite's row without a value counts as 0; one of its own is missed.
    Eigen::VectorXd other = before, zero = before, own = before;
    other(2) = kNaN;
    zero(2)  = 0.0;
    own(1)   = kNaN;
    EXPECT_EQ(satelliteSlip("G05", ids, sigs, other, S_inv), satelliteSlip("G05", ids, sigs, zero, S_inv));
    EXPECT_TRUE(satelliteSlip("G05", ids, sigs, own, S_inv).empty());
    EXPECT_TRUE(satelliteSlip("G31", ids, sigs, before, S_inv).empty());
    // The pivot has a slip as well, from the rows that have a value.
    EXPECT_EQ(satelliteSlip("G12", ids, sigs, other, S_inv).size(), 2u);
}

TEST(InnovationUnprompted, TheOthersHaveAResidualOnTwoPhases) {
    const Names ids{ "G05-G12", "G05-G12", "G06-G12", "G06-G12", "G09-G12", "G09-G12", "E01-E02", "E01-E02" };
    Eigen::VectorXd before = Eigen::VectorXd::Zero(8);
    EXPECT_EQ(otherSatellites("G05", ids, before), 3);   // neither the pivot of GPS nor that of Galileo
    EXPECT_EQ(otherSatellites("G12", ids, before), 4);
    before(5) = kNaN;                                    // G09 has one phase left
    EXPECT_EQ(otherSatellites("G05", ids, before), 2);
}

// ---- The decision ---------------------------------------------------------------------------------------------------

TEST(InnovationUnprompted, TheSizeDecides) {
    for (const double sign : { +1.0, -1.0 }) {
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.081), 0.08), UnpromptedReset::Reset);
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.080), 0.08), UnpromptedReset::Reset);
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.079, sign * -0.02), 0.08), UnpromptedReset::Small);
    }
}

TEST(InnovationUnprompted, TheStepDecidesAsTheSizeDoes) {
    for (const double sign : { +1.0, -1.0 }) {
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.125, sign * 0.044), 0.08), UnpromptedReset::Reset);
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.125, sign * 0.046), 0.08), UnpromptedReset::SmallStep);
        EXPECT_EQ(decideUnpromptedReset(named(), broken(sign * 0.125, sign * 0.206), 0.08), UnpromptedReset::Reset);
    }
}

TEST(InnovationUnprompted, OneOtherIsToSpare) {
    UnpromptedEvidence e = broken();
    e.others = 4;
    EXPECT_EQ(decideUnpromptedReset(named(), e, 0.08), UnpromptedReset::Reset);
    e.others = 3;
    EXPECT_EQ(decideUnpromptedReset(named(), e, 0.08), UnpromptedReset::NoSpare);
}

TEST(InnovationUnprompted, WithoutAClearIdentityOrTheKeyThereIsNothingToDecide) {
    InnovationIdentity id = named();
    EXPECT_EQ(decideUnpromptedReset(id, broken(), 0.0), UnpromptedReset::No);
    id.clear = false;
    EXPECT_EQ(decideUnpromptedReset(id, broken(), 0.08), UnpromptedReset::No);
    id       = named();
    id.valid = false;
    EXPECT_EQ(decideUnpromptedReset(id, broken(), 0.08), UnpromptedReset::No);
}

TEST(InnovationUnprompted, TheFirstReasonCounts) {
    UnpromptedEvidence e;   // all reasons at once; then one after another is taken away
    e.pivot = e.held = true;
    const auto decision = [&] { return decideUnpromptedReset(named(), e, 0.08); };
    EXPECT_EQ(decision(), UnpromptedReset::Pivot);
    e.pivot = false;
    EXPECT_EQ(decision(), UnpromptedReset::NoSize);
    e.slip_m = 0.07;
    EXPECT_EQ(decision(), UnpromptedReset::Held);
    e.held = false;
    EXPECT_EQ(decision(), UnpromptedReset::NoStep);
    e.before_m = 0.0;
    EXPECT_EQ(decision(), UnpromptedReset::SmallStep);
    e.before_m = -0.02;
    EXPECT_EQ(decision(), UnpromptedReset::Small);
    e.slip_m = 0.09;
    EXPECT_EQ(decision(), UnpromptedReset::NoSpare);
    e.others = 4;
    EXPECT_EQ(decision(), UnpromptedReset::Reset);
}

TEST(InnovationUnprompted, TheText) {
    EXPECT_EQ(unpromptedEvidenceText(broken(0.107, 0.012)),
              "ionosphere-free slip +0.107 m, before +0.012, step +0.095; 5 others, 2 to spare");
    EXPECT_EQ(unpromptedEvidenceText(broken(-0.107, -1e-9)),
              "ionosphere-free slip -0.107 m, before +0.000, step -0.107; 5 others, 2 to spare");
    EXPECT_EQ(unpromptedEvidenceText(UnpromptedEvidence{}),
              "ionosphere-free slip none, before none, step none; 0 others, 0 to spare");
}

// ---- The filter -----------------------------------------------------------------------------------------------------

/// A configuration with these estimation keys.
bool load(const std::string& estimation, GnssConfig& config, LogManager& log) {
    const auto path = gnss_test::tempDir() / "innovation_unprompted.json";
    {
        std::ofstream out(path);
        out << R"({"processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]}, "estimation": {)" << estimation
            << R"("estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                  "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0, "hold_variance": 1e-7},
                  "between_satellite_sd": {"enabled": true}},
                "filter": {"initial_std": {"position": 10.0, "clock": 100.0, "troposphere": 0.1, "ionosphere": 1.0,
                                           "ambiguity": 100.0}}})";
    }
    const bool ok = config.loadFromJson(path, log);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return ok;
}

using Result = KalmanFilter::UpdateResult;

/// Seven GPS satellites, one of them the pivot, at epochs of 30 s.  The rows read the ambiguities alone.  Their
/// standard deviation at an ordinary epoch is one cycle over 4.5: a slip of one cycle goes into them, with no residual.
class InnovationUnpromptedFilter : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser>   rinex;
    std::unique_ptr<StateManager>  states;
    std::unique_ptr<PppModel>      model;
    std::unique_ptr<KalmanFilter>  filter;
    const Names sats{ "G05", "G06", "G09", "G12", "G19", "G24", "G25" };
    std::string pivot;
    double tow{ 345600.0 };

    void build(bool key = true) {
        ASSERT_TRUE(load(std::string(R"("innovation_identification": true, )")
                             + (key ? R"("innovation_identification_unprompted_slip_m": 0.08, )" : ""),
                         config, log));
        products = std::make_unique<ProductParser>(config, log);
        rinex    = std::make_unique<RinexParser>(config, log, *products);
        states   = std::make_unique<StateManager>(5, log, config);
        model    = std::make_unique<PppModel>(config, *products, log, *rinex);
        filter   = std::make_unique<KalmanFilter>(*states, config, log, *model);
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps)
                states->addAmbiguity(sat + "_" + signal, 0.0, wavelength / 4.5);
        setPivot("G12");
    }
    /// The same, with two quiet epochs: the first has no epoch before it, and the second no interval yet.
    void start(bool key = true) {
        build(key);
        for (int i = 0; i < 2; ++i) {
            EXPECT_EQ(pass({}), Result::Applied);
            next();
        }
    }
    void setPivot(const std::string& sat) {
        pivot = sat;
        states->setFrozenPivotSatellites({ sat });
    }
    /// The standard deviation of one ambiguity.
    void setStd(const std::string& key, double std_m) {
        Eigen::MatrixXd P = states->getCovariance();
        const int i = states->getAmbiguityIndex(key);
        P(i, i)     = std_m * std_m;
        states->setCovariance(P);
    }
    /// On to another epoch, an ordinary one.
    void next(double after_s = 30.0) {
        tow += after_s;
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) setStd(sat + "_" + signal, wavelength / 4.5);
    }

    /// One pass of the epoch's update, without the rows in @p out; the phase noise is @p sigma (m).
    Result pass(const Slips& slips, const std::set<std::string>& out = {}, double sigma = 0.003) {
        EpochMeasurement m;
        m.time = GnssTime{ 2400, tow };
        std::vector<double> innovations;
        std::vector<int>    columns;
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) {
                if (sat == pivot || out.count(sat + "_" + signal)) continue;
                const auto own = slips.find(sat);
                const auto ref = slips.find(pivot);
                innovations.push_back((own != slips.end() ? own->second.at(signal) : 0.0)
                                      - (ref != slips.end() ? ref->second.at(signal) : 0.0));
                columns.push_back(states->getAmbiguityIndex(sat + "_" + signal));
                m.satellite_ids.push_back(sat + "-" + pivot);
                m.signal_types.push_back(signal);
            }
        const auto rows = static_cast<Eigen::Index>(innovations.size());
        m.innovations   = Eigen::Map<const Eigen::VectorXd>(innovations.data(), rows);
        m.R_v           = Eigen::VectorXd::Constant(rows, sigma * sigma);
        m.H             = Eigen::MatrixXd::Zero(rows, static_cast<Eigen::Index>(states->getStateSize()));
        for (Eigen::Index i = 0; i < rows; ++i) m.H(i, columns[static_cast<std::size_t>(i)]) = 1.0;
        const Result result = filter->update(m);
        excluded = m.excluded_measurements;
        line.clear();
        for (const std::string& text : filter->takeDefaultLogLines())
            if (text.rfind("Innovation identification, no row over the limit: ", 0) == 0) line = text.substr(50);
        return result;
    }
    std::set<std::string> excluded;   ///< By the last pass.
    std::string           line;       ///< The line of this rule in the last pass's log; empty when there is none.

    /// An epoch that leaves these misfits in its residuals: settled ambiguities do not follow, the phases are noisy.
    void leave(const Slips& misfits) {
        for (const std::string& sat : sats)
            for (const auto& [signal, wavelength] : kGps) setStd(sat + "_" + signal, 0.001);
        EXPECT_EQ(pass(misfits, {}, 0.2), Result::Applied);
        EXPECT_EQ(line, "");
        next();
    }
    /// The ambiguities of a satellite, held against those of G06.
    void hold(const std::string& sat) {
        for (const std::string& held : { sat, std::string("G06") })
            for (const auto& [signal, wavelength] : kGps) setStd(held + "_" + signal, 1e-5);
    }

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
    /// A line of the rule.
    static std::string says(const std::string& what, const std::string& size, const std::string& before,
                            const std::string& step, const std::string& others = "5 others, 2 to spare") {
        return what + ": ionosphere-free slip " + size + ", before " + before + ", step " + step + "; " + others;
    }
    /// The line of a slip of one cycle on both phases, of which nothing stood before.
    static std::string oneCycle(const std::string& what, const std::string& others = "5 others, 2 to spare") {
        return says(what, "+0.107 m", "+0.000", "+0.107", others);
    }
    bool runEndSays(const std::string& text) const {
        return filter->innovationIdentificationRunEndLine().find(text) != std::string::npos;
    }
    /// Nothing was reset, with this line.
    void expectLeftIn(const std::string& expected) {
        EXPECT_EQ(resetKeys(), std::set<std::string>{});
        EXPECT_EQ(line, expected);
    }
    /// The line starts with this.
    void expectLine(const std::string& start) const { EXPECT_EQ(line.rfind(start, 0), 0u) << line; }

    /// One cycle on both phases: 10.7 cm, ionosphere-free.
    const Slips slipped{ { "G05", kGps } };
    /// 7.3 cm, ionosphere-free.
    const Slips underKey{ { "G05", { { "L1C", 0.135 }, { "L2W", 0.175 } } } };
    /// Under a quarter cycle on each phase, and 19 cm, ionosphere-free.
    const Slips quarter{ { "G05", { { "L1C", 0.045 }, { "L2W", -0.050 } } } };
    const std::set<std::string> both{ "G05_L1C", "G05_L2W" };
    const std::set<std::string> twoOut{ "G24_L1C", "G24_L2W", "G25_L1C", "G25_L2W" };
};

TEST_F(InnovationUnpromptedFilter, WithTheKeyOffTheSlipIsLeftIn) {
    start(false);
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn("");
    EXPECT_TRUE(runEndSays("3 epochs tested, 1 with a satellite clear; post-fit actions on the named satellite 0"));
    EXPECT_FALSE(runEndSays("no post-fit row over the limit"));
}

TEST_F(InnovationUnpromptedFilter, WithTheKeyOnThatSatelliteIsResetAlone) {
    start();
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(excluded, both);
    EXPECT_EQ(line, oneCycle("G05 reset"));
    EXPECT_TRUE(runEndSays("post-fit actions on the named satellite 1"));
    EXPECT_TRUE(runEndSays("named with no post-fit row over the limit: reset 1, left in 0"));
}

TEST_F(InnovationUnpromptedFilter, ANegativeSlipIsResetToo) {
    start();
    EXPECT_EQ(pass({ { "G05", { { "L1C", -kL1 }, { "L2W", -kL2 } } } }), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(line, says("G05 reset", "-0.107 m", "+0.000", "-0.107"));
}

TEST_F(InnovationUnpromptedFilter, OnceAnEpoch) {
    start();
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(pass({ { "G06", kGps } }, both), Result::Applied);   // the same epoch, solved again without G05
    EXPECT_EQ(resetKeys(), both);
    next();
    EXPECT_EQ(pass({}), Result::Applied);                          // nothing named
    EXPECT_TRUE(runEndSays("reset 1, left in 0"));
}

TEST_F(InnovationUnpromptedFilter, AStepOfTheIonosphereIsLeftIn) {
    start();
    EXPECT_EQ(pass({ { "G05", { { "L1C", kL1 }, { "L2W", kL1 * kL2 * kL2 / (kL1 * kL1) } } } }), Result::Applied);
    expectLeftIn(says("G05 left in, step under 0.080 m", "+0.000 m", "+0.000", "+0.000"));
}

TEST_F(InnovationUnpromptedFilter, ASmallSlipIsLeftIn) {
    start();
    EXPECT_EQ(pass(underKey), Result::Applied);
    expectLeftIn(says("G05 left in, step under 0.080 m", "+0.073 m", "+0.000", "+0.073"));
}

TEST_F(InnovationUnpromptedFilter, ASlipUnderAQuarterCycleOnBothPhasesIsLeftIn) {
    start();
    for (const std::string& key : both) setStd(key, 0.01);   // a smaller one, so that the slip is still significant
    EXPECT_EQ(pass(quarter), Result::Applied);
    expectLeftIn(says("G05 left in, under the sub-cycle floor or without a row", "+0.192 m", "+0.000", "+0.192"));
    EXPECT_TRUE(runEndSays("without a row 1)"));
}

TEST_F(InnovationUnpromptedFilter, OnePhaseIsLeftIn) {
    start();
    EXPECT_EQ(pass(slipped, { "G05_L2W" }), Result::Applied);
    expectLeftIn(says("G05 left in, not on two frequencies", "none", "none", "none"));
}

TEST_F(InnovationUnpromptedFilter, ThePivotIsLeftIn) {
    start();
    EXPECT_EQ(pass({ { "G12", kGps } }), Result::Applied);
    expectLeftIn(oneCycle("G12 left in, the pivot", "6 others, 3 to spare"));
}

TEST_F(InnovationUnpromptedFilter, TwoSlippedSatellitesAreNotClear) {
    start();
    EXPECT_EQ(pass({ { "G05", kGps }, { "G19", kGps } }), Result::Applied);
    expectLeftIn("");
    EXPECT_TRUE(runEndSays("reset 0, left in 0"));
}

// Not held.

TEST_F(InnovationUnpromptedFilter, AHeldSatelliteIsLeftIn) {
    start();
    hold("G05");
    EXPECT_EQ(pass(slipped, {}, 0.05), Result::Applied);   // noisy phases: the slip stays in the residuals, unflagged
    expectLeftIn(oneCycle("G05 left in, held"));
}

TEST_F(InnovationUnpromptedFilter, HeldIsReadBeforeTheUpdate) {
    start();
    EXPECT_EQ(pass(slipped, {}, 1e-5), Result::NeedsMeasurementRebuild);   // the update brings it to the hold's scale
    EXPECT_EQ(line, oneCycle("G05 reset"));
}

// A step of this epoch.

TEST_F(InnovationUnpromptedFilter, AWanderIsLeftIn) {
    start();
    leave({ { "G05", slip(0.10) } });
    EXPECT_EQ(pass({ { "G05", slip(0.10) } }), Result::Applied);   // the same misfit still
    expectLeftIn(says("G05 left in, step under 0.080 m", "+0.100 m", "+0.100", "+0.000"));
}

TEST_F(InnovationUnpromptedFilter, ABreakOnTopOfAWanderIsReset) {
    start();
    leave({ { "G05", slip(0.04) } });
    EXPECT_EQ(pass({ { "G05", slip(0.14) } }), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(line, says("G05 reset", "+0.140 m", "+0.040", "+0.100"));
}

TEST_F(InnovationUnpromptedFilter, ABreakThatBringsAWanderBackIsLeftIn) {
    start();
    leave({ { "G05", slip(-0.03) } });
    EXPECT_EQ(pass(underKey), Result::Applied);   // what is left of it is small
    expectLeftIn(says("G05 left in, slip under 0.080 m", "+0.073 m", "-0.030", "+0.103"));
}

TEST_F(InnovationUnpromptedFilter, AChangedPivotIsDifferencedAway) {
    start();
    leave({ { "G25", slip(-0.015) } });
    setPivot("G25");   // its misfit is in every row now: the size of G05 grows by it, the step does not
    EXPECT_EQ(pass({ { "G05", slip(0.07) }, { "G25", slip(-0.015) } }), Result::Applied);
    expectLeftIn(says("G05 left in, step under 0.080 m", "+0.085 m", "+0.015", "+0.070"));
}

TEST_F(InnovationUnpromptedFilter, AfterAGapThereIsNoStep) {
    start();
    next(30.0);   // 60 s since the last epoch
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn(says("G05 left in, no residual before", "+0.107 m", "none", "none", "0 others, 0 to spare"));
    next();       // 30 s later again
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);
    expectLine("G05 reset: ");
}

TEST_F(InnovationUnpromptedFilter, AfterAnEpochWithoutACommittedUpdateThereIsNoStep) {
    start();
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);   // and the epoch ends so
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLine("G05 left in, no residual before: ");
}

TEST_F(InnovationUnpromptedFilter, AtTheFirstTwoEpochsThereIsNoStep) {
    build();
    for (int epoch = 0; epoch < 2; ++epoch) {
        EXPECT_EQ(pass(slipped), Result::Applied);
        expectLine("G05 left in, no residual before: ");
        next();
    }
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);
}

TEST_F(InnovationUnpromptedFilter, ASatelliteAbsentAtTheEpochBeforeHasNoStep) {
    start();
    EXPECT_EQ(pass({}, both), Result::Applied);
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn(says("G05 left in, no residual before", "+0.107 m", "none", "none"));
}

TEST_F(InnovationUnpromptedFilter, ASatelliteWithOnePhaseAtTheEpochBeforeHasNoStep) {
    start();
    EXPECT_EQ(pass({}, { "G05_L2W" }), Result::Applied);
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn(says("G05 left in, no residual before", "+0.107 m", "none", "none"));
}

TEST_F(InnovationUnpromptedFilter, ASatelliteRestartedAtThisEpochHasNoStep) {
    start();
    setStd("G05_L2W", 100.0);   // the initial standard deviation
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn(says("G05 left in, no residual before", "+0.107 m", "none", "none"));
}

TEST_F(InnovationUnpromptedFilter, ASatelliteResetAtTheEpochBeforeHasNoStep) {
    start();
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(pass({}, both), Result::Applied);   // the epoch's last pass, without its rows
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLine("G05 left in, no residual before: ");
}

// One other to spare.

TEST_F(InnovationUnpromptedFilter, FourOthersAreEnough) {
    start();
    EXPECT_EQ(pass(slipped, { "G25_L1C", "G25_L2W" }), Result::NeedsMeasurementRebuild);
    EXPECT_EQ(line, oneCycle("G05 reset", "4 others, 1 to spare"));
}

TEST_F(InnovationUnpromptedFilter, ThreeOthersAreNot) {
    start();
    EXPECT_EQ(pass(slipped, twoOut), Result::Applied);
    expectLeftIn(oneCycle("G05 left in, none to spare", "3 others, 0 to spare"));
}

TEST_F(InnovationUnpromptedFilter, AnotherWithoutAResidualBeforeDoesNotCount) {
    start();
    EXPECT_EQ(pass({}, { "G24_L2W", "G25_L1C", "G25_L2W" }), Result::Applied);
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);
    expectLeftIn(oneCycle("G05 left in, none to spare", "3 others, 0 to spare"));
}

TEST_F(InnovationUnpromptedFilter, AnotherRestartedAtThisEpochDoesNotCount) {
    start();
    for (const char* key : { "G24_L1C", "G24_L2W", "G25_L2W" }) setStd(key, 100.0);   // the initial standard deviation
    EXPECT_EQ(pass(slipped), Result::Applied);
    EXPECT_EQ(line, oneCycle("G05 left in, none to spare", "3 others, 0 to spare"));
}

// The counts.

TEST_F(InnovationUnpromptedFilter, TheCountsAddUp) {
    start();
    EXPECT_EQ(pass({ { "G12", kGps } }), Result::Applied);            // the pivot
    next();
    EXPECT_EQ(pass(slipped, { "G05_L2W" }), Result::Applied);         // not on two frequencies
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);                        // no residual before
    next();
    hold("G05");
    EXPECT_EQ(pass(slipped, {}, 0.05), Result::Applied);              // held; it stays in the residuals
    next();
    EXPECT_EQ(pass(slipped), Result::Applied);                        // step under
    next();
    leave({ { "G05", slip(-0.03) } });
    EXPECT_EQ(pass(underKey), Result::Applied);                       // slip under
    next();
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(pass(slipped, twoOut), Result::Applied);            // none to spare, twice
        next();
    }
    EXPECT_EQ(pass({}), Result::Applied);
    next();
    for (const std::string& key : both) setStd(key, 0.01);
    EXPECT_EQ(pass(quarter), Result::Applied);                        // under the floor
    next();
    EXPECT_EQ(pass(slipped), Result::NeedsMeasurementRebuild);        // reset
    EXPECT_TRUE(runEndSays("named with no post-fit row over the limit: reset 1, left in 9 (the pivot 1, not on two "
                           "frequencies 1, held 1, no residual before 1, step under 0.080 m 1, slip under it 1, none "
                           "to spare 2, under the sub-cycle floor or without a row 1)"))
        << filter->innovationIdentificationRunEndLine();
}

// ---- The key --------------------------------------------------------------------------------------------------------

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
