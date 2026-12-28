/**
 * @file test_covariance_guard.cpp
 * @brief The judgment of a whole covariance, and the engine's answer to one that lost its validity.
 *
 * Three matrices of real runs (tests/support/DamagedCovariances.hpp: two of Windows, one of Linux) lost their validity in
 * a measurement update, by rounding beside a variance of 1e6 m^2.  No variance of theirs is negative.  The guard has to
 * see it, widen the ambiguities by the rounding's size and leave the held pairs held.  A larger loss starts satellites
 * anew; a valid matrix is not touched.  Card: docs/cards/filter/CVG-COVARIANCE-VALIDITY.md.
 */

#include <gtest/gtest.h>

#include "filter/CovarianceRounding.hpp"
#include "filter/StateKeySchema.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "support/DamagedCovariances.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Hands the engine's guard a covariance and reads what it answered.
struct CovarianceGuardTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.product_parser_ = std::make_unique<ProductParser>(e.config_, e.log_manager_);
        e.rinex_parser_ = std::make_unique<RinexParser>(e.config_, e.log_manager_, *e.product_parser_);
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.ppp_model_ = std::make_unique<PppModel>(e.config_, *e.product_parser_, e.log_manager_, *e.rinex_parser_);
        e.meas_model_ = std::make_unique<MeasurementModel>(*e.state_manager_, *e.ppp_model_, e.config_, e.log_manager_);
        e.kalman_filter_ = std::make_unique<KalmanFilter>(*e.state_manager_, e.config_, e.log_manager_, *e.ppp_model_);
        e.consumer_trace_.armed = true;
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    static KalmanFilter& filter(RealTimeEngine& e) { return *e.kalman_filter_; }
    static const RealTimeEngine::CovarianceGuardCounters& counters(const RealTimeEngine& e) { return e.covariance_guard_; }
    static const std::map<std::string, std::string>& events(const RealTimeEngine& e) { return e.consumer_trace_.events; }
    /// The step after the epoch's last write, of an epoch without a loss so far.
    static void guard(RealTimeEngine& e) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        e.guardCovariance_(ctx, RealTimeEngine::CovarianceGuardStep::EndOfEpoch);
    }
    /// One epoch: @p updates, the step before the integers, @p integers, the step after the last write.
    template <typename Updates, typename Integers>
    static void epoch(RealTimeEngine& e, Updates updates, Integers integers) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        updates();
        e.guardCovariance_(ctx, RealTimeEngine::CovarianceGuardStep::BeforeIntegers);
        integers();
        e.guardCovariance_(ctx, RealTimeEngine::CovarianceGuardStep::EndOfEpoch);
    }
};

} // namespace GnssProcessor

using namespace GnssProcessor;

namespace {

constexpr double kFreshVariance = 1.0e6;   ///< A reset ambiguity's variance in the runs (m^2).

Eigen::MatrixXd full(const testdata::DamagedTriangle& upper) {
    Eigen::MatrixXd P(testdata::kDamagedSize, testdata::kDamagedSize);
    std::size_t k = 0;
    for (Eigen::Index i = 0; i < testdata::kDamagedSize; ++i)
        for (Eigen::Index j = i; j < testdata::kDamagedSize; ++j) P(i, j) = P(j, i) = upper[k++];
    return P;
}

struct Damaged {
    const char*                      name;
    const testdata::DamagedTriangle* upper;
};
const std::vector<Damaged> kDamaged{ { "TodayWindows", &testdata::kDamagedTodayWindows },
                                     { "OneBandWindows", &testdata::kDamagedOneBandWindows },
                                     { "OneBandLinux", &testdata::kDamagedOneBandLinux } };

std::vector<Eigen::Index> all(const Eigen::MatrixXd& P) {
    std::vector<Eigen::Index> out;
    for (Eigen::Index i = 0; i < P.rows(); ++i) out.push_back(i);
    return out;
}

/// Eight Galileo satellites on two bands in the order of the matrices, and the reference E25, frozen at zero.
constexpr const char* kPairs[] = { "E02", "E05", "E09", "E11", "E18", "E24", "E34", "E36" };

class CovarianceGuard : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;

    void SetUp() override {
        const auto path = gnss_test::tempDir()
            / (std::string("cov_guard_") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "uncombined_enabled": true, "active_systems": ["GPS", "Galileo"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_ifb": false, "estimate_sat_biases": false,
                    "state_ambiguity_basis": "per_band", "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": true}
                },
                "filter": {"initial_std": {"position": 10.0, "troposphere": 0.5, "ionosphere": 5.0, "ambiguity": 1000.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        engine = std::make_unique<RealTimeEngine>(config, log);
        CovarianceGuardTestAccess::initialize(*engine);
        StateManager& s = states();
        for (const char* sat : kPairs)
            for (const char* sig : { "L1C", "L5Q" }) s.addAmbiguity(StateKeys::makeAmbiguityKey(sat, sig), 1.0);
        for (const char* sig : { "L1C", "L5Q" }) s.addAmbiguity(StateKeys::makeAmbiguityKey("E25", sig), 0.0);
        for (const char* sat : kPairs) s.addIonosphereState(sat, 0.5);
        Eigen::MatrixXd P = Eigen::MatrixXd::Identity(s.getCovariance().rows(), s.getCovariance().cols()) * 0.01;
        for (const char* sig : { "L1C", "L5Q" }) P(at("E25", sig), at("E25", sig)) = 0.0;
        s.setCovariance(P);
    }

    StateManager& states() { return CovarianceGuardTestAccess::states(*engine); }
    const auto& counters() const { return CovarianceGuardTestAccess::counters(*engine); }
    Eigen::Index at(const std::string& sat, const std::string& sig) {
        return states().getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, sig));
    }

    /// Put a 16 by 16 block over the ambiguities of the eight satellites, in the order of the runs' states.
    void put(const Eigen::MatrixXd& block) {
        Eigen::MatrixXd P = states().getCovariance();
        std::vector<Eigen::Index> index;
        for (const char* sat : kPairs)
            for (const char* sig : { "L1C", "L5Q" }) index.push_back(at(sat, sig));
        for (std::size_t a = 0; a < index.size(); ++a)
            for (std::size_t b = 0; b < index.size(); ++b)
                P(index[a], index[b]) = block(static_cast<Eigen::Index>(a), static_cast<Eigen::Index>(b));
        states().setCovariance(P);
    }

    /// An update of this epoch that reads a variance of @p variance, as the one of a reset satellite.
    void readVariance(double variance) {
        const Eigen::MatrixXd kept = states().getCovariance();
        Eigen::MatrixXd P = kept;
        P(at("E25", "L1C"), at("E25", "L1C")) = variance;
        states().setCovariance(P);
        const Eigen::VectorXd x = states().getStateVector();
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(1, P.cols());
        H(0, 0) = 1.0;
        CovarianceGuardTestAccess::filter(*engine).applyPseudoObservation(H, Eigen::VectorXd::Zero(1),
                                                                         Eigen::MatrixXd::Identity(1, 1));
        states().setStateVector(x);
        states().setCovariance(kept);
    }
    void guard() { CovarianceGuardTestAccess::guard(*engine); }
};

}  // namespace

// ---------------------------------------------------------------------------
// The judgment
// ---------------------------------------------------------------------------

TEST(CovarianceRounding, TheThreeMatricesOfTheRunsAreNotValidAndNoVarianceShowsIt) {
    for (const auto& d : kDamaged) {
        const Eigen::MatrixXd P = full(*d.upper);
        EXPECT_GT(P.diagonal().minCoeff(), 0.0) << d.name;
        EXPECT_FALSE(covarianceIsValid(P)) << d.name;
    }
}

TEST(CovarianceRounding, TheRoundingsSizeMakesThemValidAndTheVariancesHardlyGrow) {
    for (const auto& d : kDamaged) {
        const Eigen::MatrixXd P = full(*d.upper);
        Eigen::MatrixXd widened = P;
        addVariance(widened, all(P), updateRounding(kFreshVariance));
        EXPECT_TRUE(covarianceIsValid(widened)) << d.name;
        EXPECT_LT(((widened - P).diagonal().array() / P.diagonal().array()).maxCoeff(), 1.0e-6) << d.name;
    }
}

TEST(CovarianceRounding, AValidMatrixIsValidWhateverItsScales) {
    EXPECT_TRUE(covarianceIsValid(Eigen::MatrixXd::Identity(5, 5)));
    Eigen::MatrixXd P = Eigen::MatrixXd::Constant(4, 4, 1.0e6);   // one variance shared by all: singular, not negative
    EXPECT_TRUE(covarianceIsValid(P));
    P.diagonal().array() += 1.0e-3;
    EXPECT_TRUE(covarianceIsValid(P));
    P = Eigen::MatrixXd::Identity(3, 3);
    P(0, 0) = 1.0e6;
    P(1, 1) = 1.0e-9;
    P(2, 2) = 0.0;   // a frozen reference
    EXPECT_TRUE(covarianceIsValid(P));
    EXPECT_TRUE(covarianceIsValid(Eigen::MatrixXd::Zero(3, 3)));
}

TEST(CovarianceRounding, ANegativeVarianceANegativeDirectionAndANonNumberAreNot) {
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(3, 3);
    P(1, 1) = -1.0e-12;
    EXPECT_FALSE(covarianceIsValid(P));
    EXPECT_EQ(weakestState(P), 1);
    P = Eigen::MatrixXd::Identity(3, 3);
    P(0, 2) = P(2, 0) = 1.0 + 1.0e-9;   // a correlation above one
    EXPECT_FALSE(covarianceIsValid(P));
    EXPECT_NE(weakestState(P), 1);
    P = Eigen::MatrixXd::Identity(3, 3);
    P(0, 1) = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(covarianceIsValid(P));
}

TEST(CovarianceRounding, AFrozenReferenceIsNotWidened) {
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(2, 2);
    P(1, 1) = 0.0;
    addVariance(P, { 0, 1 }, 0.5);
    EXPECT_DOUBLE_EQ(P(0, 0), 1.5);
    EXPECT_EQ(P(1, 1), 0.0);
}

// ---------------------------------------------------------------------------
// The engine's answer
// ---------------------------------------------------------------------------

TEST_F(CovarianceGuard, AValidCovarianceIsNotTouched) {
    readVariance(kFreshVariance);
    const Eigen::MatrixXd P = states().getCovariance();
    guard();
    EXPECT_EQ(states().getCovariance(), P);
    EXPECT_EQ(counters().widened + counters().restarted + counters().restarted_whole, 0);
    EXPECT_TRUE(CovarianceGuardTestAccess::events(*engine).empty());
}

TEST_F(CovarianceGuard, ALossOfTheRoundingsSizeIsWidenedAndNoStateStartsAnew) {
    for (const auto& d : kDamaged) {
        put(full(*d.upper));
        readVariance(kFreshVariance);
        const Eigen::MatrixXd P = states().getCovariance();
        ASSERT_FALSE(covarianceIsValid(P)) << d.name;
        const long long before = counters().widened;
        guard();
        const Eigen::MatrixXd Q = states().getCovariance();
        EXPECT_TRUE(covarianceIsValid(Q)) << d.name;
        EXPECT_EQ(counters().widened, before + 1) << d.name;
        EXPECT_NEAR(Q(at("E18", "L1C"), at("E18", "L1C")) - P(at("E18", "L1C"), at("E18", "L1C")),
                    updateRounding(kFreshVariance), 1.0e-15) << d.name;
        EXPECT_EQ(Q(at("E25", "L1C"), at("E25", "L1C")), 0.0) << d.name;   // the reference stays frozen
        EXPECT_EQ(Q(0, 0), P(0, 0)) << d.name;                             // and the position as it was
    }
    EXPECT_EQ(counters().longest_run, 3);
    EXPECT_EQ(counters().restarted + counters().restarted_whole, 0);
    bool named = false;
    for (const auto& [key, action] : CovarianceGuardTestAccess::events(*engine))
        named = named || action.find("cov_rounding") != std::string::npos;
    EXPECT_TRUE(named);
}

/// An integer held on a lost matrix outlives the epoch in which the matrix is mended.
TEST_F(CovarianceGuard, TheIntegerStepIsHandedAValidMatrixAndTheEpochCountsOnce) {
    bool handed_valid = false;
    CovarianceGuardTestAccess::epoch(
        *engine,
        [&] {
            readVariance(kFreshVariance);
            put(full(testdata::kDamagedTodayWindows));
        },
        [&] { handed_valid = covarianceIsValid(states().getCovariance()); });
    EXPECT_TRUE(handed_valid);
    EXPECT_EQ(counters().epochs, 1);
    EXPECT_EQ(counters().before_integers, 1);
    EXPECT_EQ(counters().widened, 1);
    EXPECT_EQ(counters().longest_run, 1);
}

/// The second step still knows the largest variance that the epoch's updates have read.
TEST_F(CovarianceGuard, ALossAfterTheIntegerStepIsAnsweredWithTheEpochsLargestVariance) {
    CovarianceGuardTestAccess::epoch(
        *engine, [&] { readVariance(kFreshVariance); }, [&] { put(full(testdata::kDamagedTodayWindows)); });
    EXPECT_TRUE(covarianceIsValid(states().getCovariance()));
    EXPECT_EQ(counters().epochs, 1);
    EXPECT_EQ(counters().before_integers, 0);
    EXPECT_EQ(counters().widened, 1);
    EXPECT_EQ(counters().restarted + counters().restarted_whole, 0);
}

TEST_F(CovarianceGuard, ALossAtBothStepsIsOneEpochAndTwoAnswers) {
    CovarianceGuardTestAccess::epoch(
        *engine,
        [&] {
            readVariance(kFreshVariance);
            put(full(testdata::kDamagedTodayWindows));
        },
        [&] { put(full(testdata::kDamagedOneBandLinux)); });
    EXPECT_TRUE(covarianceIsValid(states().getCovariance()));
    EXPECT_EQ(counters().epochs, 1);
    EXPECT_EQ(counters().widened, 2);
    EXPECT_EQ(counters().longest_run, 1);
}

TEST_F(CovarianceGuard, AValidEpochEndsTheRun) {
    put(full(testdata::kDamagedTodayWindows));
    readVariance(kFreshVariance);
    guard();   // widened: 1 in a row
    guard();   // valid now
    put(full(testdata::kDamagedTodayWindows));
    readVariance(kFreshVariance);
    guard();
    EXPECT_EQ(counters().widened, 2);
    EXPECT_EQ(counters().longest_run, 1);
}

TEST_F(CovarianceGuard, ALargerLossStartsItsSatelliteAnewAndLeavesTheOthers) {
    Eigen::MatrixXd P = states().getCovariance();
    P(at("E11", "L1C"), at("E11", "L1C")) = -0.0074;   // the variance of the run that broke down
    states().setCovariance(P);
    readVariance(1.0);
    guard();
    const Eigen::MatrixXd Q = states().getCovariance();
    EXPECT_TRUE(covarianceIsValid(Q));
    EXPECT_DOUBLE_EQ(Q(at("E11", "L1C"), at("E11", "L1C")), kFreshVariance);
    EXPECT_DOUBLE_EQ(Q(at("E11", "L5Q"), at("E11", "L5Q")), kFreshVariance);
    EXPECT_NEAR(Q(at("E18", "L1C"), at("E18", "L1C")), 0.01, 1.0e-12);   // but for the rounding's size, tried first
    EXPECT_EQ(counters().restarted, 1);
    EXPECT_EQ(counters().satellites_restarted, 1);
    EXPECT_EQ(counters().widened + counters().restarted_whole, 0);
}

TEST_F(CovarianceGuard, ALossAtThePositionStartsTheWholeCovarianceAnew) {
    Eigen::MatrixXd P = states().getCovariance();
    P(0, 0) = -1.0;
    states().setCovariance(P);
    const Eigen::VectorXd x = states().getStateVector();
    readVariance(1.0);
    guard();
    const Eigen::MatrixXd Q = states().getCovariance();
    EXPECT_TRUE(covarianceIsValid(Q));
    EXPECT_GT(Q(0, 0), 0.0);
    EXPECT_EQ(states().getStateVector(), x);   // the values stay
    EXPECT_EQ(counters().restarted_whole, 1);
    EXPECT_FALSE(CovarianceGuardTestAccess::events(*engine).empty());
    for (const auto& [key, action] : CovarianceGuardTestAccess::events(*engine))
        EXPECT_NE(action.find("cov_restart"), std::string::npos) << key;
}

/// Such a matrix never reaches the guard: the state manager does not take it.
TEST_F(CovarianceGuard, ANonNumberIsNotStored) {
    Eigen::MatrixXd P = states().getCovariance();
    P(1, 0) = P(0, 1) = std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW(states().setCovariance(P), std::invalid_argument);
}
