/**
 * @file test_unsettled_float.cpp
 * @brief The float kept through a satellite's unsettled time
 *        (@c network.closed_loop.unsettled_float: "off", "step_variance", "fixed_variance").
 *
 * A network with @c network.ring_fix.unsettled_steps steps a satellite's phase counters at every
 * emission while its two integer flags are not both up, and once more when they rise.  Without the
 * key the user resets both ambiguities at each of those epochs.  With it, the user keeps the
 * ionosphere-free combination of the pair as a float, re-floats only its null direction and adds
 * process noise on the ionosphere-free functional.
 *
 * The cases lock:
 *  - the key's three values parse and name, any other text does not;
 *  - an unsettled pair with a small referenced step is kept; the step form adds
 *    q = max(q_floor^2, s^2 - sigma_settled^2), with sigma_settled from the settled satellites'
 *    robust scale and its floor;
 *  - a step common to the epoch (a datum-wide step) passes once referenced to the settled median;
 *  - the fixed form keeps at the 10 mm bound minus epsilon and resets at the bound plus epsilon,
 *    with q (1.1 mm)^2 when kept and 0 when reset; the step form resets past the pair's reset scale;
 *  - the settle epoch (flags rise with a step) is a Settle, a leave of the kept state;
 *  - a pair without a step resets (no history);
 *  - the user's reference satellite resets, even with a step that would keep;
 *  - a held pair resets, and only that one: the held test reads the differences with the same
 *    signal's other ambiguities, so a float with a small variance of its own is not held;
 *  - with fewer than four settled satellites the step is used unreferenced and counted;
 *  - an unstepped or settled pair gives no verdict, and the "off" mode gives none at all;
 *  - an undifferenced user, a user without the integer row gate and a user with the carry or the
 *    step translation are inert, each with its reason;
 *  - the IF coefficients and the reset scale (2.98 times the code sigma for GPS L1/L2);
 *  - the covariance edit leaves the IF functional's variance (plus q exactly) and its
 *    cross-covariances unchanged, gives the null direction sigma_r^2 and no correlation, stays
 *    symmetric, adds only q at the settle epoch and refuses bad indices;
 *  - the loader reads the key (default "off") and refuses an unknown value; the built-in consumer
 *    sees it through its derived configuration.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "realtime/UnsettledFloat.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

constexpr double kF1 = 1575.42e6;
constexpr double kF2 = 1227.60e6;
constexpr double kResetScale = 0.9;   // m: 2.98 times a 0.3 m code sigma

/// A settled reference satellite: flags up now and before, no counter step, a step.
UnsettledFloatSample settled(const std::string& sat, double step_m, char sys = 'G') {
    UnsettledFloatSample s;
    s.sat = sat; s.constellation = sys;
    s.stepped = false; s.flagged_now = true; s.flagged_before = true;
    s.has_step = true; s.step_m = step_m; s.reset_scale_m = kResetScale;
    return s;
}

/// An unsettled satellite: the counter stepped, the flags are not up.
UnsettledFloatSample unsettled(const std::string& sat, double step_m, bool has_step = true, char sys = 'G') {
    UnsettledFloatSample s;
    s.sat = sat; s.constellation = sys;
    s.stepped = true; s.flagged_now = false; s.flagged_before = false;
    s.has_step = has_step; s.step_m = step_m; s.reset_scale_m = kResetScale;
    return s;
}

/// Six settled GPS satellites with steps of a fraction of a millimetre around @p common.
std::vector<UnsettledFloatSample> settledSet(double common = 0.0) {
    const double dev[] = { -0.4e-3, -0.2e-3, 0.0, 0.1e-3, 0.3e-3, 0.5e-3 };
    const char* sats[] = { "G02", "G05", "G07", "G12", "G15", "G24" };
    std::vector<UnsettledFloatSample> v;
    for (int i = 0; i < 6; ++i) v.push_back(settled(sats[i], common + dev[i]));
    return v;
}

const UnsettledFloatVerdict* find(const std::vector<UnsettledFloatVerdict>& v, const std::string& sat) {
    for (const auto& x : v)
        if (x.sat == sat) return &x;
    return nullptr;
}

fs::path writeNetConfig(const std::string& tag, const std::string& closed_loop) {
    const fs::path p = gnss_test::tempDir() / ("usf_cfg_" + tag + ".json");
    std::ofstream f(p);
    f << "{\n"
         "  \"processing\": {\n"
         "    \"mode\": \"ppp-rtk-network\",\n"
         "    \"active_systems\": [ \"GPS\" ],\n"
         "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
         "  },\n"
         "  \"network\": {\n"
         "    \"clock_datum_station\": \"AAAA\",\n"
      << closed_loop <<
         "    \"stations\": [\n"
         "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
         "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
         "    ]\n"
         "  }\n"
         "}\n";
    f.close();
    return p;
}

/// A symmetric positive definite matrix with correlations everywhere.
Eigen::MatrixXd spd(int n) {
    Eigen::MatrixXd A(n, n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) A(i, j) = std::sin(1.0 + 3.0 * i + 7.0 * j);
    return A * A.transpose() + Eigen::MatrixXd::Identity(n, n);
}

}  // namespace

TEST(UnsettledFloatDecision, TheKeysThreeValuesParse) {
    EXPECT_EQ(parseUnsettledFloatMode("off"), UnsettledFloatMode::Off);
    EXPECT_EQ(parseUnsettledFloatMode("step_variance"), UnsettledFloatMode::StepVariance);
    EXPECT_EQ(parseUnsettledFloatMode("fixed_variance"), UnsettledFloatMode::FixedVariance);
    EXPECT_FALSE(parseUnsettledFloatMode("on").has_value());
    EXPECT_FALSE(parseUnsettledFloatMode("").has_value());
    EXPECT_STREQ(unsettledFloatModeName(UnsettledFloatMode::StepVariance), "step_variance");
    EXPECT_STREQ(unsettledFloatModeName(UnsettledFloatMode::FixedVariance), "fixed_variance");
    EXPECT_STREQ(unsettledFloatModeName(UnsettledFloatMode::Off), "off");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::Keep), "keep");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::Settle), "settle");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::ResetOverBound), "reset_over_bound");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::ResetNoHistory), "reset_no_history");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::ResetReference), "reset_reference");
    EXPECT_STREQ(unsettledFloatActionName(UnsettledFloatAction::ResetHeld), "reset_held");
}

TEST(UnsettledFloatDecision, AnUnsettledPairWithASmallStepIsKeptWithTheStepsVariance) {
    auto v = settledSet();
    v.push_back(unsettled("G27", 4.0e-3));
    const auto out = decideUnsettledFloat(v, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 1u);
    const auto& d = out[0];
    EXPECT_EQ(d.sat, "G27");
    EXPECT_EQ(d.action, UnsettledFloatAction::Keep);
    EXPECT_TRUE(d.referenced);
    // The settled median of {-0.4, -0.2, 0.0, 0.1, 0.3, 0.5} mm is 0.05 mm.
    EXPECT_NEAR(d.step_m, 4.0e-3 - 0.05e-3, 1e-12);
    EXPECT_DOUBLE_EQ(d.bound_m, kResetScale);
    // The settled scale's MAD is below the floor, so sigma_settled = 0.63 mm.
    const double s = d.step_m, sig = kUnsettledSigmaSettledFloorM;
    EXPECT_NEAR(d.q_m2, s * s - sig * sig, 1e-15);
}

TEST(UnsettledFloatDecision, TheStepFormsVarianceHasItsFloorAndFollowsTheSettledScale) {
    // A step near zero takes the floor (1.1 mm)^2.
    auto v = settledSet();
    v.push_back(unsettled("G27", 0.2e-3));
    auto out = decideUnsettledFloat(v, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_DOUBLE_EQ(out[0].q_m2, kUnsettledQFloorM * kUnsettledQFloorM);

    // A wide settled set: sigma_settled = 1.4826 * MAD, above the floor.
    std::vector<UnsettledFloatSample> w = { settled("G02", -3e-3), settled("G05", -1e-3), settled("G07", 0.0),
                                            settled("G12", 1e-3), settled("G15", 3e-3) };
    w.push_back(unsettled("G27", 10e-3));
    out = decideUnsettledFloat(w, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 1u);
    const double sig = 1.4826 * 1e-3;   // deviations {3, 1, 0, 1, 3} mm: MAD 1 mm
    EXPECT_NEAR(out[0].q_m2, 10e-3 * 10e-3 - sig * sig, 1e-15);
}

TEST(UnsettledFloatDecision, ADatumWideStepPassesOnceReferenced) {
    // Every satellite moved by 50 mm (a step common to the epoch, which a differenced user cancels).
    auto v = settledSet(50e-3);
    v.push_back(unsettled("G27", 50e-3 + 2e-3));
    const auto out = decideUnsettledFloat(v, UnsettledFloatMode::FixedVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0].referenced);
    EXPECT_NEAR(out[0].step_m, 2e-3 - 0.05e-3, 1e-12);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::Keep) << "unreferenced, 52 mm would reset at the 10 mm bound";
}

TEST(UnsettledFloatDecision, TheFixedFormKeepsInsideItsBoundAndResetsOutside) {
    const double med = 0.05e-3;   // the settled median of settledSet()
    auto in = settledSet();
    in.push_back(unsettled("G27", med + kUnsettledFixedBoundM - 1e-6));
    auto out = decideUnsettledFloat(in, UnsettledFloatMode::FixedVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::Keep);
    EXPECT_DOUBLE_EQ(out[0].bound_m, kUnsettledFixedBoundM);
    EXPECT_DOUBLE_EQ(out[0].q_m2, kUnsettledFixedQM * kUnsettledFixedQM);

    auto over = settledSet();
    over.push_back(unsettled("G27", med - kUnsettledFixedBoundM - 1e-6));
    out = decideUnsettledFloat(over, UnsettledFloatMode::FixedVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::ResetOverBound);
    EXPECT_DOUBLE_EQ(out[0].q_m2, 0.0);
}

TEST(UnsettledFloatDecision, TheStepFormResetsPastThePairsResetScale) {
    auto v = settledSet();
    v.push_back(unsettled("G27", 0.05e-3 + kResetScale - 1e-4));
    v.push_back(unsettled("G30", 0.05e-3 + kResetScale + 1e-4));
    const auto out = decideUnsettledFloat(v, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(find(out, "G27")->action, UnsettledFloatAction::Keep);
    EXPECT_EQ(find(out, "G30")->action, UnsettledFloatAction::ResetOverBound);
    EXPECT_DOUBLE_EQ(find(out, "G30")->q_m2, 0.0);
}

TEST(UnsettledFloatDecision, TheSettleEpochIsALeaveOfTheKeptState) {
    auto v = settledSet();
    UnsettledFloatSample s = unsettled("G27", 1e-3);
    s.flagged_now = true;          // the flags rise at this epoch, with the settling step
    s.flagged_before = false;
    v.push_back(s);
    for (auto mode : { UnsettledFloatMode::StepVariance, UnsettledFloatMode::FixedVariance }) {
        const auto out = decideUnsettledFloat(v, mode);
        ASSERT_EQ(out.size(), 1u);
        EXPECT_EQ(out[0].action, UnsettledFloatAction::Settle);
        EXPECT_GT(out[0].q_m2, 0.0);
    }
}

TEST(UnsettledFloatDecision, APairWithoutAStepResets) {
    auto v = settledSet();
    v.push_back(unsettled("G27", 0.0, /*has_step=*/false));
    const auto out = decideUnsettledFloat(v, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::ResetNoHistory);
    EXPECT_DOUBLE_EQ(out[0].q_m2, 0.0);
}

TEST(UnsettledFloatDecision, TheUsersReferenceSatelliteResets) {
    // Its ambiguity enters every differenced row: a wandering level would reach every satellite,
    // so refusing the keep is the stated behaviour, whatever the step.
    auto v = settledSet();
    UnsettledFloatSample s = unsettled("G27", 0.1e-3);
    s.is_reference = true;
    v.push_back(s);
    for (auto mode : { UnsettledFloatMode::StepVariance, UnsettledFloatMode::FixedVariance }) {
        const auto out = decideUnsettledFloat(v, mode);
        ASSERT_EQ(out.size(), 1u);
        EXPECT_EQ(out[0].action, UnsettledFloatAction::ResetReference);
        EXPECT_DOUBLE_EQ(out[0].q_m2, 0.0);
    }
}

TEST(UnsettledFloatDecision, AHeldPairResetsAndTheOthersAreKept) {
    auto v = settledSet();
    UnsettledFloatSample held = unsettled("G27", 0.1e-3);
    held.is_held = true;
    v.push_back(held);
    UnsettledFloatSample settling = unsettled("G29", 0.1e-3);   // held at its settle epoch: reset too
    settling.flagged_now = true;
    settling.is_held = true;
    v.push_back(settling);
    UnsettledFloatSample young = unsettled("G30", 0.0, /*has_step=*/false);   // held comes before no history
    young.is_held = true;
    v.push_back(young);
    v.push_back(unsettled("G31", 0.1e-3));   // not held
    for (auto mode : { UnsettledFloatMode::StepVariance, UnsettledFloatMode::FixedVariance }) {
        const auto out = decideUnsettledFloat(v, mode);
        ASSERT_EQ(out.size(), 4u);
        for (const char* sat : { "G27", "G29", "G30" }) {
            EXPECT_EQ(find(out, sat)->action, UnsettledFloatAction::ResetHeld) << sat;
            EXPECT_DOUBLE_EQ(find(out, sat)->q_m2, 0.0) << sat;
        }
        EXPECT_EQ(find(out, "G31")->action, UnsettledFloatAction::Keep);
    }
    // The reference satellite's reason comes first; a settled pair gets no verdict, held or not.
    held.is_reference = true;
    UnsettledFloatSample quiet = settled("G02", 0.0);
    quiet.is_held = true;
    const auto out = decideUnsettledFloat({ held, quiet }, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::ResetReference);
}

TEST(UnsettledFloatDecision, TheSeamsOwnPairs) {
    UnsettledFloatSample s = unsettled("G27", 0.0);
    EXPECT_TRUE(unsettledFloatDecides(s)) << "stepped, the flags down";
    s.flagged_now = true;
    EXPECT_TRUE(unsettledFloatDecides(s)) << "stepped, the flags rose this epoch";
    s.flagged_before = true;
    EXPECT_FALSE(unsettledFloatDecides(s)) << "stepped, settled: the mark keep's";
    s.flagged_now = false;
    EXPECT_TRUE(unsettledFloatDecides(s)) << "stepped, the flags fell this epoch";
    s.stepped = false;
    EXPECT_FALSE(unsettledFloatDecides(s)) << "no step";
}

TEST(UnsettledFloatDecision, TooFewSettledSatellitesUseTheStepUnreferenced) {
    std::vector<UnsettledFloatSample> v = { settled("G02", 30e-3), settled("G05", 30e-3), settled("G07", 30e-3) };
    v.push_back(unsettled("G27", 32e-3));
    EXPECT_TRUE(unsettledFloatLacksReference(v, 'G'));
    auto out = decideUnsettledFloat(v, UnsettledFloatMode::FixedVariance);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_FALSE(out[0].referenced);
    EXPECT_DOUBLE_EQ(out[0].step_m, 32e-3);
    EXPECT_EQ(out[0].action, UnsettledFloatAction::ResetOverBound) << "the safe side: unreferenced, larger";

    // Four settled satellites are enough; the reference is per constellation.
    v.push_back(settled("G12", 30e-3));
    EXPECT_FALSE(unsettledFloatLacksReference(v, 'G'));
    EXPECT_TRUE(unsettledFloatLacksReference(v, 'E'));
    v.push_back(unsettled("E11", 2e-3, true, 'E'));
    out = decideUnsettledFloat(v, UnsettledFloatMode::FixedVariance);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_TRUE(find(out, "G27")->referenced);
    EXPECT_EQ(find(out, "G27")->action, UnsettledFloatAction::Keep);
    EXPECT_FALSE(find(out, "E11")->referenced);
    EXPECT_EQ(find(out, "E11")->action, UnsettledFloatAction::Keep);
}

TEST(UnsettledFloatDecision, OnlyUnsettledOrSettlingSteppedPairsAreDecided) {
    auto v = settledSet();
    v.push_back(unsettled("G27", 1e-3));
    v.back().stepped = false;                       // unsettled, no counter step: not this seam's
    UnsettledFloatSample marked = settled("G30", 1e-3);
    marked.stepped = true;                          // settled with a step: the mark keep's, not this one's
    v.push_back(marked);
    EXPECT_TRUE(decideUnsettledFloat(v, UnsettledFloatMode::StepVariance).empty());

    v.push_back(unsettled("G31", 1e-3));
    EXPECT_TRUE(decideUnsettledFloat(v, UnsettledFloatMode::Off).empty()) << "off decides nothing";
    EXPECT_EQ(decideUnsettledFloat(v, UnsettledFloatMode::StepVariance).size(), 1u);
}

TEST(UnsettledFloatDecision, VerdictsAreSortedBySatellite) {
    auto v = settledSet();
    v.push_back(unsettled("G31", 1e-3));
    v.push_back(unsettled("G08", 1e-3));
    v.push_back(unsettled("G27", 1e-3));
    const auto out = decideUnsettledFloat(v, UnsettledFloatMode::StepVariance);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].sat, "G08");
    EXPECT_EQ(out[1].sat, "G27");
    EXPECT_EQ(out[2].sat, "G31");
}

TEST(UnsettledFloatDecision, AnUndifferencedUserIsInert) {
    const char* r = unsettledFloatInertReason(/*differenced=*/false, true, false, false);
    ASSERT_NE(r, nullptr);
    EXPECT_NE(std::string(r).find("undifferenced"), std::string::npos);
}

TEST(UnsettledFloatDecision, TheOtherInertReasons) {
    EXPECT_EQ(unsettledFloatInertReason(true, true, false, false), nullptr) << "a differenced, gated user acts";
    const char* g = unsettledFloatInertReason(true, false, false, false);
    ASSERT_NE(g, nullptr);
    EXPECT_NE(std::string(g).find("require_signal_integer_for_ar"), std::string::npos);
    const char* t = unsettledFloatInertReason(true, true, true, false);
    ASSERT_NE(t, nullptr);
    EXPECT_NE(std::string(t).find("translation"), std::string::npos);
    const char* c = unsettledFloatInertReason(true, true, false, true);
    ASSERT_NE(c, nullptr);
    EXPECT_NE(std::string(c).find("carry"), std::string::npos);
}

TEST(UnsettledFloatDecision, TheIonoFreeCoefficientsAndTheResetScale) {
    const auto [a1, a2] = ionoFreeCoefficients(kF1, kF2);
    EXPECT_NEAR(a1, 2.546, 1e-3);
    EXPECT_NEAR(a2, -1.546, 1e-3);
    EXPECT_NEAR(a1 + a2, 1.0, 1e-12);
    EXPECT_NEAR(unsettledFloatResetScale(a1, a2, 1.0), 2.978, 1e-3);
    EXPECT_NEAR(unsettledFloatResetScale(a1, a2, 0.3), 0.3 * std::hypot(a1, a2), 1e-12);
}

TEST(UnsettledFloatCovariance, TheEditKeepsTheIonoFreeFunctionalAndRefloatsTheNullDirection) {
    const int n = 6, i1 = 1, i2 = 4;
    const auto [a1, a2] = ionoFreeCoefficients(kF1, kF2);
    const Eigen::MatrixXd P0 = spd(n);
    Eigen::MatrixXd P = P0;
    const double sigma_r = 1000.0, q = (1.1e-3) * (1.1e-3);
    ASSERT_TRUE(unsettledFloatCovarianceEdit(P, i1, i2, a1, a2, sigma_r, q, /*refloat=*/true));

    Eigen::VectorXd g = Eigen::VectorXd::Zero(n);   // the IF functional
    g(i1) = a1; g(i2) = a2;
    Eigen::VectorXd e = Eigen::VectorXd::Zero(n);   // the unit null direction
    const double norm = std::hypot(a1, a2);
    e(i1) = -a2 / norm; e(i2) = a1 / norm;
    ASSERT_NEAR(g.dot(e), 0.0, 1e-15);

    // The IF variance rises by exactly q; its covariance with every other state is unchanged.
    EXPECT_NEAR(g.dot(P * g), g.dot(P0 * g) + q, 1e-9);
    for (int k = 0; k < n; ++k) {
        if (k == i1 || k == i2) continue;
        EXPECT_NEAR(P.row(k).dot(g), P0.row(k).dot(g), 1e-12) << "state " << k;
        EXPECT_NEAR(P.row(k).dot(e), 0.0, 1e-12) << "the null direction keeps no correlation, state " << k;
        for (int m = 0; m < n; ++m)
            if (m != i1 && m != i2) EXPECT_DOUBLE_EQ(P(k, m), P0(k, m));
    }
    // The null direction takes sigma_r^2 and no correlation with the IF functional.
    EXPECT_NEAR(e.dot(P * e), sigma_r * sigma_r, 1e-6);
    EXPECT_NEAR(e.dot(P * g), 0.0, 1e-6);
    EXPECT_TRUE(P.isApprox(P.transpose(), 1e-14));
}

TEST(UnsettledFloatCovariance, TheSettleEpochAddsOnlyQ) {
    const int n = 5, i1 = 0, i2 = 3;
    const auto [a1, a2] = ionoFreeCoefficients(kF1, kF2);
    const Eigen::MatrixXd P0 = spd(n);
    Eigen::MatrixXd P = P0;
    const double q = 4e-6;
    ASSERT_TRUE(unsettledFloatCovarianceEdit(P, i1, i2, a1, a2, 1000.0, q, /*refloat=*/false));
    const double f4 = std::pow(a1 * a1 + a2 * a2, 2);
    Eigen::MatrixXd expect = P0;
    expect(i1, i1) += q / f4 * a1 * a1;
    expect(i1, i2) += q / f4 * a1 * a2;
    expect(i2, i1) += q / f4 * a2 * a1;
    expect(i2, i2) += q / f4 * a2 * a2;
    EXPECT_TRUE(P.isApprox(expect, 1e-15));
    Eigen::VectorXd g = Eigen::VectorXd::Zero(n);
    g(i1) = a1; g(i2) = a2;
    EXPECT_NEAR(g.dot(P * g), g.dot(P0 * g) + q, 1e-12);

    // q = 0 without the re-float leaves the matrix as it was.
    Eigen::MatrixXd Pz = P0;
    ASSERT_TRUE(unsettledFloatCovarianceEdit(Pz, i1, i2, a1, a2, 1000.0, 0.0, false));
    EXPECT_TRUE(Pz == P0);
}

TEST(UnsettledFloatCovariance, BadIndicesLeaveTheMatrixUntouched) {
    const Eigen::MatrixXd P0 = spd(4);
    const std::vector<std::pair<int, int>> bad = { { -1, 2 }, { 1, 4 }, { 2, 2 }, { 0, -3 } };
    for (const auto& [i1, i2] : bad) {
        Eigen::MatrixXd P = P0;
        EXPECT_FALSE(unsettledFloatCovarianceEdit(P, i1, i2, 2.546, -1.546, 1000.0, 1e-6, true));
        EXPECT_TRUE(P == P0);
    }
    Eigen::MatrixXd R = Eigen::MatrixXd::Identity(3, 4);
    EXPECT_FALSE(unsettledFloatCovarianceEdit(R, 0, 1, 2.546, -1.546, 1000.0, 1e-6, true));
}

TEST(UnsettledFloatCovariance, AHeldAmbiguityIsFoundByItsDifferences) {
    // Three satellites A, B, C with two signals each: states A1 A2 B1 B2 C1 C2.  The own variance of a
    // held ambiguity keeps the receiver-wide part; its difference with its pair's other end is small.
    constexpr double kHold = 1.0e-7, kOwn = 3.6e-4;
    const std::vector<int> a1{ 2, 4 }, a2{ 3, 5 };   // A's partners, per signal
    const Eigen::MatrixXd P0 = Eigen::MatrixXd::Identity(6, 6) * kOwn;
    EXPECT_FALSE(unsettledFloatPairHeld(P0, 0, a1, 1, a2, kHold)) << "a float, small as its variance is";

    auto hold = [&](Eigen::MatrixXd& P, int i, int j) {   // var(i - j) becomes 1e-7
        P(i, j) = P(j, i) = kOwn - 0.5e-7;
    };
    Eigen::MatrixXd both = P0;
    hold(both, 0, 2);
    hold(both, 1, 3);
    EXPECT_TRUE(unsettledFloatPairHeld(both, 0, a1, 1, a2, kHold));
    EXPECT_TRUE(unsettledFloatPairHeld(both, 2, { 0, 4 }, 3, { 1, 5 }, kHold)) << "its pair's other end is held too";
    EXPECT_FALSE(unsettledFloatPairHeld(both, 4, { 0, 2 }, 5, { 1, 3 }, kHold)) << "the third satellite is not";

    Eigen::MatrixXd one = P0;
    hold(one, 1, 5);   // the second signal only
    EXPECT_TRUE(unsettledFloatPairHeld(one, 0, a1, 1, a2, kHold)) << "one held ambiguity of the two is enough";

    // The rule's edge, ten times the hold's variance, and a user without a hold variance.
    Eigen::MatrixXd edge = P0;
    edge(0, 2) = edge(2, 0) = kOwn - 0.5 * 0.99e-6;
    EXPECT_TRUE(unsettledFloatPairHeld(edge, 0, a1, 1, a2, kHold));
    edge(0, 2) = edge(2, 0) = kOwn - 0.5 * 1.01e-6;
    EXPECT_FALSE(unsettledFloatPairHeld(edge, 0, a1, 1, a2, kHold));
    EXPECT_FALSE(unsettledFloatPairHeld(both, 0, a1, 1, a2, 0.0));

    // Bad indices: never held, and a partner outside the matrix is passed over.
    EXPECT_FALSE(unsettledFloatPairHeld(both, -1, a1, 1, a2, kHold));
    EXPECT_FALSE(unsettledFloatPairHeld(both, 0, a1, 6, a2, kHold));
    EXPECT_TRUE(unsettledFloatPairHeld(both, 0, { 9, -1, 0, 2 }, 1, {}, kHold));
    EXPECT_FALSE(unsettledFloatPairHeld(both, 0, {}, 1, {}, kHold));
}

TEST(UnsettledFloatKey, TheLoaderReadsTheKeyAndTheConsumerSeesIt) {
    LogManager log;
    std::error_code ec;

    GnssConfig off;
    const fs::path p0 = writeNetConfig("off", "");
    ASSERT_TRUE(off.loadFromJson(p0, log));
    EXPECT_EQ(off.getNetworkConfig().closed_loop.unsettled_float, "off");
    EXPECT_EQ(off.deriveClosedLoopConsumerConfig().getNetworkConfig().closed_loop.unsettled_float, "off");
    fs::remove(p0, ec);

    for (const std::string value : { "step_variance", "fixed_variance" }) {
        GnssConfig cfg;
        const fs::path p = writeNetConfig(value,
            "    \"closed_loop\": { \"unsettled_float\": \"" + value + "\" },\n");
        ASSERT_TRUE(cfg.loadFromJson(p, log)) << value;
        EXPECT_EQ(cfg.getNetworkConfig().closed_loop.unsettled_float, value);
        EXPECT_EQ(cfg.deriveClosedLoopConsumerConfig().getNetworkConfig().closed_loop.unsettled_float, value)
            << "the built-in and replay consumers read the key through their derived configuration";
        fs::remove(p, ec);
    }

    GnssConfig bad;
    const fs::path pb = writeNetConfig("bad", "    \"closed_loop\": { \"unsettled_float\": \"on\" },\n");
    bool ok = true;
    try { ok = bad.loadFromJson(pb, log); } catch (const std::exception&) { ok = false; }
    EXPECT_FALSE(ok) << "an unknown value is refused";
    fs::remove(pb, ec);
}

}  // namespace GnssProcessor
