/**
 * @file test_iono_pivot_anchor.cpp
 * @brief Unit tests for the iono-file rows anchored to the pivot (@c network.closed_loop.iono_file_pivot_anchor,
 *        card GL5U2).
 *
 * The rows' covariance sigma_s^2 I + sigma_p^2 11^T equals the undifferenced corrections with one free common level
 * per epoch (the information on the states is the same); the update of the rows does not move at a change of pivot when
 * nothing else changes (the differences of the posterior states are the same before and after the re-reference); a
 * sound pivot anchors the rows; a pivot whose correction disagrees with the epoch's common level falls back to the rows
 * against the highest active satellite, counted.
 *
 * Suite @c IonoPivotAnchor is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/KalmanFilter.hpp"
#include "realtime/NetworkIonoConstraint.hpp"

#include <Eigen/Dense>
#include <map>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

// Four satellites; G01 the pivot.  Corrections c (arbitrary level), sigmas, and the user's slant states x.
const std::vector<std::string> kSats{ "G01", "G02", "G03", "G04" };
const std::map<std::string, double> kValue{ { "G01", 10.30 }, { "G02", 12.05 }, { "G03", 8.92 }, { "G04", 11.47 } };
const std::map<std::string, double> kSigma{ { "G01", 0.020 }, { "G02", 0.030 }, { "G03", 0.025 }, { "G04", 0.040 } };

std::map<std::string, Eigen::Index> columns() {
    std::map<std::string, Eigen::Index> c;
    for (std::size_t i = 0; i < kSats.size(); ++i) c[kSats[i]] = static_cast<Eigen::Index>(i);
    return c;
}

IonoFileRows rowsAgainst(const std::string& ref) {
    IonoFileRows r;
    r.reference = ref;
    for (const auto& s : kSats)
        if (s != ref) r.sats.push_back(s);
    return r;
}

} // namespace

TEST(IonoPivotAnchor, TheRowCovarianceIsOneFreeCommonLevelPerEpoch) {
    Eigen::VectorXd x(4);
    x << 0.0, 1.71, -1.40, 1.12;   // the pivot frozen at 0
    const IonoFileRowSystem sys = ionoFileRowSystem({ rowsAgainst("G01") }, kValue, kSigma, columns(), x);
    ASSERT_EQ(sys.R.rows(), 3);

    // Differenced form, on the non-pivot states (the pivot's column has no variance).
    const Eigen::MatrixXd Hn = sys.H.rightCols(3);
    const Eigen::MatrixXd W = sys.R.inverse();
    const Eigen::MatrixXd J1 = Hn.transpose() * W * Hn;
    const Eigen::VectorXd b1 = Hn.transpose() * W * sys.z;

    // Undifferenced form: d_i = (c_i - x_i) = dx_i + level + e_i, dx_pivot = 0, one free level eliminated.
    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(4, 3);
    A.bottomRows(3) = Eigen::MatrixXd::Identity(3, 3);
    Eigen::VectorXd d(4), w(4);
    for (std::size_t i = 0; i < 4; ++i) {
        d(static_cast<Eigen::Index>(i)) = kValue.at(kSats[i]) - x(static_cast<Eigen::Index>(i));
        w(static_cast<Eigen::Index>(i)) = 1.0 / (kSigma.at(kSats[i]) * kSigma.at(kSats[i]));
    }
    const Eigen::MatrixXd Wd = w.asDiagonal();
    const Eigen::VectorXd one = Eigen::VectorXd::Ones(4);
    const double s = one.dot(Wd * one);
    const Eigen::RowVectorXd aw = one.transpose() * Wd * A;
    const Eigen::MatrixXd J2 = A.transpose() * Wd * A - aw.transpose() * aw / s;
    const Eigen::VectorXd b2 = A.transpose() * Wd * d - aw.transpose() * (one.dot(Wd * d)) / s;

    EXPECT_LT((J1 - J2).cwiseAbs().maxCoeff(), 1e-6 * J2.cwiseAbs().maxCoeff());
    EXPECT_LT((b1 - b2).cwiseAbs().maxCoeff(), 1e-6 * b2.cwiseAbs().maxCoeff());
}

TEST(IonoPivotAnchor, TheUpdateDoesNotMoveAtAHandOver) {
    // Prior in the frame of pivot G01 (frozen: value 0, no variance), correlated float slant states elsewhere.
    Eigen::VectorXd x1(4);
    x1 << 0.0, 1.70, -1.43, 1.15;
    Eigen::MatrixXd P1 = Eigen::MatrixXd::Zero(4, 4);
    P1.bottomRightCorner(3, 3) << 0.09, 0.02, 0.01, 0.02, 0.16, 0.03, 0.01, 0.03, 0.25;

    // The re-reference to pivot G03: x' = x - x(G03), P' = T P T^T (the BSSD hand-over of the slant states).
    Eigen::MatrixXd T = Eigen::MatrixXd::Identity(4, 4);
    for (Eigen::Index i = 0; i < 4; ++i) T(i, 2) -= 1.0;
    T(2, 2) = 0.0;
    const Eigen::VectorXd x2 = T * x1;
    const Eigen::MatrixXd P2 = T * P1 * T.transpose();

    Eigen::VectorXd xa, xb;
    Eigen::MatrixXd Pa, Pb;
    const IonoFileRowSystem s1 = ionoFileRowSystem({ rowsAgainst("G01") }, kValue, kSigma, columns(), x1);
    KalmanFilter::josephPseudoUpdate(x1, P1, s1.H, s1.z, s1.R, xa, Pa);
    const IonoFileRowSystem s2 = ionoFileRowSystem({ rowsAgainst("G03") }, kValue, kSigma, columns(), x2);
    KalmanFilter::josephPseudoUpdate(x2, P2, s2.H, s2.z, s2.R, xb, Pb);

    // Every difference of the posterior states, and its variance, is the same in both frames.
    for (Eigen::Index i = 0; i < 4; ++i)
        for (Eigen::Index j = i + 1; j < 4; ++j) {
            EXPECT_NEAR(xa(i) - xa(j), xb(i) - xb(j), 1e-10) << i << j;
            Eigen::VectorXd g = Eigen::VectorXd::Zero(4);
            g(i) = 1.0;
            g(j) = -1.0;
            EXPECT_NEAR(g.dot(Pa * g), g.dot(Pb * g), 1e-10) << i << j;
        }
}

namespace {

/// Nine satellites with consistent corrections (common level 4.0 m) and states; G01 the pivot.
void epoch(std::vector<IonoFileCorrection>& corr, std::map<std::string, IonoFileUserState>& state,
           std::map<std::string, double>& elev, double pivot_offset_m) {
    const double noise[9] = { 0.000, 0.012, -0.008, 0.005, -0.015, 0.010, -0.004, 0.007, -0.011 };
    for (int k = 0; k < 9; ++k) {
        const std::string s = "G0" + std::to_string(k + 1);
        IonoFileUserState st;
        st.x_m = (k == 0) ? 0.0 : 0.3 * k;
        st.var_m2 = (k == 0) ? 0.0 : 0.01;
        st.pivot = (k == 0);
        st.held = true;
        state[s] = st;
        elev[s] = 80.0 - 6.0 * k;
        IonoFileCorrection c;
        c.sat = s;
        c.valid = true;
        c.value_m = 4.0 + st.x_m + noise[k] + (k == 0 ? pivot_offset_m : 0.0);
        c.sigma_m = 0.02;
        corr.push_back(c);
    }
}

IonoFileSettings anchorSettings() {
    IonoFileSettings s;
    s.combine = IonoFileCombine::Single;
    s.sigma_elev_deg = { 0.0 };
    s.sigma_m = { 0.02 };
    s.pivot_anchor = true;
    return s;
}

} // namespace

TEST(IonoPivotAnchor, ASoundPivotAnchorsTheRows) {
    NetworkIonoConstraint c;
    c.setSettings(anchorSettings());
    std::vector<IonoFileCorrection> corr;
    std::map<std::string, IonoFileUserState> state;
    std::map<std::string, double> elev;
    epoch(corr, state, elev, 0.0);
    const IonoFileDecision dec = c.decide(corr, state, elev);
    ASSERT_EQ(dec.rows.size(), 1u);
    EXPECT_EQ(dec.rows[0].reference, "G01");
    EXPECT_EQ(dec.rows[0].sats.size(), 8u);   // every active satellite against the pivot
    EXPECT_NE(c.runEndLine().find("anchored to the pivot 1 epochs"), std::string::npos) << c.runEndLine();
}

TEST(IonoPivotAnchor, APivotOffTheCommonLevelFallsBackToTodaysRows) {
    NetworkIonoConstraint c;
    c.setSettings(anchorSettings());
    std::vector<IonoFileCorrection> corr;
    std::map<std::string, IonoFileUserState> state;
    std::map<std::string, double> elev;
    epoch(corr, state, elev, 1.0);   // the pivot's correction 1 m off the others' common level
    const IonoFileDecision dec = c.decide(corr, state, elev);
    ASSERT_EQ(dec.rows.size(), 1u);
    EXPECT_EQ(dec.rows[0].reference, "G02");   // the highest active satellite, as without the key
    EXPECT_EQ(dec.rows[0].sats.size(), 7u);
    EXPECT_NE(c.runEndLine().find("refused 1"), std::string::npos) << c.runEndLine();
}

TEST(IonoPivotAnchor, ARefusedSatelliteLosesItsRowAndLeavesThePivotsScaleAndItsReturnIsCounted) {
    NetworkIonoConstraint c;
    c.setSettings(anchorSettings());
    // A few sound epochs fill the screen's pool.
    for (int e = 0; e < 4; ++e) {
        std::vector<IonoFileCorrection> corr;
        std::map<std::string, IonoFileUserState> state;
        std::map<std::string, double> elev;
        epoch(corr, state, elev, 0.0);
        c.decide(corr, state, elev);
    }
    // G05's correction 1 m off the common level: refused, no row; the pivot still anchors the other seven.
    {
        std::vector<IonoFileCorrection> corr;
        std::map<std::string, IonoFileUserState> state;
        std::map<std::string, double> elev;
        epoch(corr, state, elev, 0.0);
        for (auto& k : corr)
            if (k.sat == "G05") k.value_m += 1.0;
        const IonoFileDecision dec = c.decide(corr, state, elev);
        ASSERT_EQ(dec.rows.size(), 1u);
        EXPECT_EQ(dec.rows[0].reference, "G01");
        EXPECT_EQ(dec.rows[0].sats.size(), 7u);
        for (const auto& s : dec.rows[0].sats) EXPECT_NE(s, "G05");
    }
    // Sound again: the screen returns G05, counted (its row waits on the file's own release rule, which also saw
    // the 1 m innovation; the pivot still anchors).
    {
        std::vector<IonoFileCorrection> corr;
        std::map<std::string, IonoFileUserState> state;
        std::map<std::string, double> elev;
        epoch(corr, state, elev, 0.0);
        const IonoFileDecision dec = c.decide(corr, state, elev);
        ASSERT_EQ(dec.rows.size(), 1u);
        EXPECT_EQ(dec.rows[0].reference, "G01");
    }
    const std::string line = c.runEndLine();
    EXPECT_NE(line.find("other satellites refused 1 satellite-epochs, 1 refusals, 1 returns"), std::string::npos) << line;
    EXPECT_NE(line.find("anchored to the pivot 6 epochs"), std::string::npos) << line;
}

namespace {

/// Seven satellites, G01 the pivot; tight corrections (sigma 5 mm) and converged held states (sd 2 mm) on a common
/// level of 4 m, small noise; @p tweak edits the epoch before the screen.
template <typename F>
IonoFileDecision tightEpoch(NetworkIonoConstraint& c, F tweak) {
    const double noise[7] = { 0.000, 0.0012, -0.0008, 0.0005, -0.0015, 0.0010, -0.0004 };
    std::vector<IonoFileCorrection> corr;
    std::map<std::string, IonoFileUserState> state;
    std::map<std::string, double> elev;
    for (int k = 0; k < 7; ++k) {
        const std::string s = "G0" + std::to_string(k + 1);
        IonoFileUserState st;
        st.x_m = (k == 0) ? 0.0 : 0.3 * k;
        st.var_m2 = (k == 0) ? 0.0 : 0.002 * 0.002;
        st.pivot = (k == 0);
        st.held = true;
        state[s] = st;
        elev[s] = 80.0 - 7.0 * k;
        IonoFileCorrection cr;
        cr.sat = s;
        cr.valid = true;
        cr.value_m = 4.0 + st.x_m + noise[k];
        cr.sigma_m = 0.005;
        corr.push_back(cr);
    }
    tweak(corr, state);
    return c.decide(corr, state, elev);
}

IonoFileSettings tightSettings() {
    IonoFileSettings s;
    s.combine = IonoFileCombine::Single;
    s.sigma_elev_deg = { 0.0 };
    s.sigma_m = { 0.005 };
    s.pivot_anchor = true;
    s.state_birth_std_m = 1.0;   // the slant state's birth sd at zenith (filter.initial_std.ionosphere in a run)
    return s;
}

bool hasRow(const IonoFileDecision& dec, const std::string& sat) {
    for (const auto& r : dec.rows)
        for (const auto& s : r.sats)
            if (s == sat) return true;
    return false;
}

}  // namespace

TEST(IonoPivotAnchor, AFloatStateNineCentimetresOffWithAStatedThreeIsNotRefused) {
    NetworkIonoConstraint c;
    c.setSettings(tightSettings());
    const auto none = [](std::vector<IonoFileCorrection>&, std::map<std::string, IonoFileUserState>&) {};
    for (int e = 0; e < 5; ++e) tightEpoch(c, none);
    // G04 not held: its state 9 cm off the common level with a stated 3 cm. Tested against its variance at birth, it
    // keeps its row, and the pivot still anchors.
    const IonoFileDecision dec = tightEpoch(c, [](std::vector<IonoFileCorrection>&,
                                                  std::map<std::string, IonoFileUserState>& st) {
        st["G04"].held = false;
        st["G04"].x_m += 0.09;
        st["G04"].var_m2 = 0.03 * 0.03;
    });
    ASSERT_EQ(dec.rows.size(), 1u);
    EXPECT_EQ(dec.rows[0].reference, "G01");
    EXPECT_TRUE(hasRow(dec, "G04"));
    EXPECT_NE(c.runEndLine().find("not held tested 1 refused 0"), std::string::npos) << c.runEndLine();
}

TEST(IonoPivotAnchor, AHeldSatelliteWithAFiveCentimetreFaultyCorrectionIsRefused) {
    NetworkIonoConstraint c;
    c.setSettings(tightSettings());
    const auto none = [](std::vector<IonoFileCorrection>&, std::map<std::string, IonoFileUserState>&) {};
    for (int e = 0; e < 5; ++e) tightEpoch(c, none);
    // G05 held and converged, its correction 5 cm off: refused, no row; the pivot still anchors the rest.
    const IonoFileDecision dec = tightEpoch(c, [](std::vector<IonoFileCorrection>& corr,
                                                  std::map<std::string, IonoFileUserState>&) {
        for (auto& k : corr)
            if (k.sat == "G05") k.value_m += 0.05;
    });
    ASSERT_EQ(dec.rows.size(), 1u);
    EXPECT_EQ(dec.rows[0].reference, "G01");
    EXPECT_FALSE(hasRow(dec, "G05"));
    EXPECT_NE(c.runEndLine().find("other satellites refused 1 satellite-epochs"), std::string::npos) << c.runEndLine();
}
