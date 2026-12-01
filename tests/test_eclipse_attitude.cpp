/**
 * @file test_eclipse_attitude.cpp
 * @brief Tests for the GPS shadow-crossing and midnight-turn attitude (card ECA):
 *        the Block IIF constant-rate crossing, the Block IIR mirrored midnight
 *        turn, the shadow arc, the block table and the exclusion decision, and
 *        the frame rotation shared with the noon turn.
 *
 * The hand values were computed with an independent copy of the laws written
 * without project code (D:/GnssProcessorSupport/runs_gps/_tools/yaw/yaw_geom.py:
 * nominal yaw atan2(-tan beta, sin mu), the cylinder arc
 * cos(mu_e) = sqrt(1 - (R/r)^2) / cos(beta), the linear IIF ramp between the
 * nominal values at -mu_e and +mu_e, and the Kouba (2009) noon turn reflected
 * for the midnight); R = 6378137 m and r = 26560 km throughout.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "model/SatAttitude.hpp"

#include <Eigen/Dense>
#include <cmath>

using namespace GnssProcessor;

namespace {

constexpr double kDeg = 3.14159265358979 / 180.0;
constexpr double kR = 6378137.0;
constexpr double kRsat = 26560.0e3;
constexpr double kTolDeg = 1e-6;

SatAttitude::NoonTurnLaw iifLaw()
{
    SatAttitude::NoonTurnLaw law{ 0.11, 0.00836 };
    law.noon = false;
    law.shadow = SatAttitude::ShadowYaw::ConstantRateCrossing;
    law.shadow_radius_m = kR;
    return law;
}

SatAttitude::NoonTurnLaw iirLaw()
{
    SatAttitude::NoonTurnLaw law{ 0.20, 0.00836 };
    law.noon = false;
    law.shadow = SatAttitude::ShadowYaw::MirroredMidnightTurn;
    law.shadow_radius_m = kR;
    return law;
}

/// A circular orbit with sun angle beta: the Sun along +X (far), the satellite at
/// orbit angle mu from the midnight.  Returns ECEF position, the ECEF velocity
/// whose inertial conversion is the orbital velocity, and the Sun.
struct Geo { Eigen::Vector3d pos, vel, sun; };
Geo orbitAt(double beta_rad, double mu_rad)
{
    const Eigen::Vector3d s(1.0, 0.0, 0.0);
    const Eigen::Vector3d n(std::sin(beta_rad), 0.0, std::cos(beta_rad));
    const Eigen::Vector3d p = (s - std::sin(beta_rad) * n).normalized();
    const Eigen::Vector3d q = n.cross(p);
    const Eigen::Vector3d rhat = -std::cos(mu_rad) * p - std::sin(mu_rad) * q;
    const Eigen::Vector3d vhat = std::sin(mu_rad) * p - std::cos(mu_rad) * q;
    Geo g;
    g.pos = kRsat * rhat;
    const Eigen::Vector3d v_in = 3874.0 * vhat;
    const Eigen::Vector3d omega(0.0, 0.0, Constants::EARTH_ANGULAR_VELOCITY);
    g.vel = v_in - omega.cross(g.pos);                // inertialVelocity() adds omega x r back
    g.sun = 1.496e11 * s;
    return g;
}

}  // namespace

TEST(EclipseAttitude, ShadowHalfAngleAtHandPoints)
{
    EXPECT_NEAR(SatAttitude::shadowHalfAngle(0.0, kRsat, kR) / kDeg, 13.894844754, kTolDeg);
    EXPECT_NEAR(SatAttitude::shadowHalfAngle(-8.0 * kDeg, kRsat, kR) / kDeg, 11.397994827, kTolDeg);
    EXPECT_NEAR(SatAttitude::shadowHalfAngle(13.8 * kDeg, kRsat, kR) / kDeg, 1.636677595, 1e-5);
    EXPECT_LT(SatAttitude::shadowHalfAngle(14.0 * kDeg, kRsat, kR), 0.0);   // no shadow arc
    EXPECT_LT(SatAttitude::shadowHalfAngle(0.0, kRsat, 0.0), 0.0);          // degenerate radius
}

TEST(EclipseAttitude, BlockIifYawAtHandPoints)
{
    const auto law = iifLaw();
    const double b = -8.0 * kDeg;
    const double me = 11.397994827 * kDeg;
    struct Row { double mu_deg, yaw_deg, nominal_deg; bool active; };
    const Row rows[] = {
        { -5.698997413, 117.290615559, 125.243989796, true },
        {  0.0,          90.0,          90.0,          true },
        {  5.698997413,  62.709384441,  54.756010204, true },
    };
    for (const Row& r : rows) {
        const auto y = SatAttitude::eclipseTurnYaw(b, r.mu_deg * kDeg, kRsat, law);
        EXPECT_EQ(y.active, r.active) << r.mu_deg;
        EXPECT_TRUE(y.in_shadow) << r.mu_deg;
        EXPECT_NEAR(y.actual_yaw_deg, r.yaw_deg, kTolDeg) << r.mu_deg;
        EXPECT_NEAR(y.nominal_yaw_deg, r.nominal_deg, kTolDeg) << r.mu_deg;
    }
    // The constant rate: equal yaw steps for equal orbit-angle steps.
    const double y1 = SatAttitude::eclipseTurnYaw(b, -0.5 * me, kRsat, law).actual_yaw_deg;
    const double y2 = SatAttitude::eclipseTurnYaw(b, 0.0, kRsat, law).actual_yaw_deg;
    const double y3 = SatAttitude::eclipseTurnYaw(b, 0.5 * me, kRsat, law).actual_yaw_deg;
    EXPECT_NEAR(y2 - y1, y3 - y2, 1e-9);
}

TEST(EclipseAttitude, BlockIifContinuousAtShadowEntryAndExit)
{
    const auto law = iifLaw();
    for (double beta_deg : { -12.0, -8.0, -3.0, -0.2, 0.0, 0.3, 5.0, 11.0 }) {
        const double b = beta_deg * kDeg;
        const double me = SatAttitude::shadowHalfAngle(b, kRsat, kR);
        ASSERT_GT(me, 0.0);
        const double eps = 1e-7;
        for (double edge : { -me, me }) {
            const auto in = SatAttitude::eclipseTurnYaw(b, edge * (1.0 - eps), kRsat, law);
            const auto out = SatAttitude::eclipseTurnYaw(b, edge * (1.0 + eps), kRsat, law);
            EXPECT_TRUE(in.active);
            EXPECT_FALSE(out.active);
            EXPECT_NEAR(in.actual_yaw_deg, out.actual_yaw_deg, 1e-4) << beta_deg << " " << edge;
        }
        // The crossing never needs more than the IIF limit of 0.11 deg/s.
        const auto a = SatAttitude::eclipseTurnYaw(b, -me * (1.0 - eps), kRsat, law);
        const auto z = SatAttitude::eclipseTurnYaw(b, me * (1.0 - eps), kRsat, law);
        const double rate = std::abs(z.actual_yaw_deg - a.actual_yaw_deg) / (2.0 * me / kDeg / 0.00836);
        EXPECT_LT(rate, 0.055) << beta_deg;
    }
}

TEST(EclipseAttitude, NominalOutsideTheShadowAndAboveTheTurnLimit)
{
    const auto iif = iifLaw();
    const auto iir = iirLaw();
    // Outside the arc: exactly the nominal.
    const double b = -8.0 * kDeg;
    const double me = SatAttitude::shadowHalfAngle(b, kRsat, kR);
    for (double mu : { me * 1.001, -me * 1.001, 90.0 * kDeg, 180.0 * kDeg, -170.0 * kDeg }) {
        const auto y = SatAttitude::eclipseTurnYaw(b, mu, kRsat, iif);
        EXPECT_FALSE(y.active);
        EXPECT_EQ(y.actual_yaw_deg, y.nominal_yaw_deg);
    }
    // |beta| beyond the shadow (about 13.9 deg): no crossing anywhere.
    for (double mu_deg = -180.0; mu_deg <= 180.0; mu_deg += 0.5) {
        const auto y = SatAttitude::eclipseTurnYaw(15.0 * kDeg, mu_deg * kDeg, kRsat, iif);
        EXPECT_FALSE(y.active);
        EXPECT_FALSE(y.in_shadow);
    }
    // Block IIR above beta0 = 2.394 deg: in the shadow but no turn, nominal yaw.
    for (double mu_deg = -15.0; mu_deg <= 15.0; mu_deg += 0.25) {
        const auto y = SatAttitude::eclipseTurnYaw(3.0 * kDeg, mu_deg * kDeg, kRsat, iir);
        EXPECT_FALSE(y.active);
        EXPECT_EQ(y.actual_yaw_deg, y.nominal_yaw_deg);
    }
    // A law with no shadow part never acts.
    SatAttitude::NoonTurnLaw none{ 0.11, 0.00836 };
    EXPECT_FALSE(SatAttitude::eclipseTurnYaw(0.5 * kDeg, 0.0, kRsat, none).active);
}

TEST(EclipseAttitude, BlockIirMidnightTurnAtHandPoints)
{
    const auto law = iirLaw();
    const double b = 1.0 * kDeg;
    struct Row { double mu_deg, yaw_deg, nominal_deg; bool active; };
    const Row rows[] = {
        { -3.0, -161.555448879, -161.555448879, false },
        { -1.0, -135.409060438, -134.995636455, true },
        {  0.0, -111.485615461,  -90.0,          true },
        {  1.0,  -87.562170485,  -45.004363545, true },
        {  3.0,  -39.715280533,  -18.444551121, true },
        {  6.0,   -9.480269866,   -9.480269866, false },
    };
    for (const Row& r : rows) {
        const auto y = SatAttitude::eclipseTurnYaw(b, r.mu_deg * kDeg, kRsat, law);
        EXPECT_EQ(y.active, r.active) << r.mu_deg;
        EXPECT_NEAR(y.actual_yaw_deg, r.yaw_deg, kTolDeg) << r.mu_deg;
        EXPECT_NEAR(y.nominal_yaw_deg, r.nominal_deg, kTolDeg) << r.mu_deg;
    }
}

TEST(EclipseAttitude, BlockIirNoonAndMidnightTurnsMirrorEachOther)
{
    const auto law = iirLaw();
    for (double beta_deg : { -2.0, -0.7, 0.4, 1.0, 2.2 }) {
        const double b = beta_deg * kDeg;
        for (double x_deg = -8.0; x_deg <= 8.0; x_deg += 0.1) {
            const auto mid = SatAttitude::eclipseTurnYaw(b, x_deg * kDeg, kRsat, law);
            const auto noon = SatAttitude::noonTurnYaw(b, (180.0 + x_deg) * kDeg, law);
            EXPECT_EQ(mid.active, noon.active) << beta_deg << " " << x_deg;
            // Offsets from the nominal are equal and opposite at the same relative time.
            double d_mid = mid.actual_yaw_deg - mid.nominal_yaw_deg;
            double d_noon = noon.actual_yaw_deg - noon.nominal_yaw_deg;
            EXPECT_NEAR(d_mid, -d_noon, 1e-9) << beta_deg << " " << x_deg;
        }
        // Inside the turn the yaw moves at the 0.20 deg/s limit.
        const auto a = SatAttitude::eclipseTurnYaw(b, -0.05 * kDeg, kRsat, law);
        const auto c = SatAttitude::eclipseTurnYaw(b, 0.05 * kDeg, kRsat, law);
        ASSERT_TRUE(a.active && c.active);
        const double rate = std::abs(c.actual_yaw_deg - a.actual_yaw_deg) / (0.1 / 0.00836);
        EXPECT_NEAR(rate, 0.20, 1e-9) << beta_deg;
    }
}

TEST(EclipseAttitude, BlockTableAndExclusionDecision)
{
    const auto iif = SatAttitude::blockAttitudeLaw(System::GPS, "G27_BLOCKIIF_G066");
    EXPECT_EQ(iif.block, "BLOCKIIF");
    EXPECT_EQ(iif.shadow, SatAttitude::ShadowYaw::ConstantRateCrossing);
    ASSERT_TRUE(iif.noon.has_value());
    EXPECT_DOUBLE_EQ(iif.noon->max_yaw_rate_deg_s, 0.11);
    EXPECT_FALSE(iif.excludedInShadow());

    for (const char* t : { "G05_BLOCKIIR-M_G050", "G20_BLOCKIIR-A_G051", "G13_BLOCKIIR-B_G061", "G11_BLOCKIIR_G046" }) {
        const auto r = SatAttitude::blockAttitudeLaw(System::GPS, t);
        EXPECT_EQ(r.shadow, SatAttitude::ShadowYaw::MirroredMidnightTurn) << t;
        EXPECT_FALSE(r.excludedInShadow()) << t;
        ASSERT_TRUE(r.noon.has_value()) << t;
        EXPECT_DOUBLE_EQ(r.noon->max_yaw_rate_deg_s, 0.20) << t;
    }
    const auto g3 = SatAttitude::blockAttitudeLaw(System::GPS, "G23_BLOCKIIIA_G076");
    EXPECT_EQ(g3.shadow, SatAttitude::ShadowYaw::SmoothTurn);
    EXPECT_FALSE(g3.noon.has_value());
    EXPECT_FALSE(g3.excludedInShadow());
    for (const char* t : { "G28_BLOCKIIIF_G090", "G18_BLOCKIIA_G034" }) {
        const auto r = SatAttitude::blockAttitudeLaw(System::GPS, t);
        EXPECT_EQ(r.shadow, SatAttitude::ShadowYaw::None) << t;
        EXPECT_TRUE(r.excludedInShadow()) << t;
    }
    EXPECT_TRUE(SatAttitude::blockAttitudeLaw(System::Galileo, "E11_GALILEO-1_E101").excludedInShadow());
    // The ATX type of a Galileo satellite carrying a GPS-like block string still has no law.
    EXPECT_TRUE(SatAttitude::blockAttitudeLaw(System::Galileo, "E11_BLOCKIIF_E101").excludedInShadow());
    EXPECT_TRUE(SatAttitude::blockAttitudeLaw(System::GPS, "").excludedInShadow());

    const auto table = SatAttitude::blockAttitudeTable(true, true);
    ASSERT_EQ(table.size(), 9u);
    EXPECT_NE(table[0].find("excluded in shadow"), std::string::npos);
    auto last = [&](size_t i) { return table[i].substr(table[i].rfind('|') + 2); };
    for (size_t i = 1; i <= 5; ++i) {           // IIR-A, IIR-B, IIR-M, IIF, IIIA: kept
        EXPECT_EQ(last(i).rfind("no", 0), 0u) << table[i];
    }
    for (size_t i = 6; i <= 8; ++i) {           // III-F, IIA, other systems: excluded
        EXPECT_EQ(last(i).rfind("yes", 0), 0u) << table[i];
    }
    EXPECT_NE(table[4].find("GPS IIF"), std::string::npos);
    EXPECT_NE(table[5].find("Montenbruck"), std::string::npos);
}

TEST(EclipseAttitude, FrameRotationSharedWithTheNoonTurn)
{
    const auto law = iifLaw();
    const double b = -8.0 * kDeg;
    const Geo g = orbitAt(b, -4.0 * kDeg);
    const auto nominal = SatAttitude::compute(System::GPS, 27, g.pos, g.vel, g.sun, false, true);
    ASSERT_EQ(nominal.mode, SatAttitude::Mode::YawSteering);
    const auto out = SatAttitude::applyEclipseTurn(nominal, law, g.pos, g.vel, g.sun);
    ASSERT_EQ(out.mode, SatAttitude::Mode::ShadowCrossing);

    const auto og = SatAttitude::orbitGeometry(g.pos, g.vel, g.sun);
    ASSERT_TRUE(og.valid);
    const auto y = SatAttitude::eclipseTurnYaw(og.beta_rad, og.orbit_angle_rad, g.pos.norm(), law);
    ASSERT_TRUE(y.active);
    EXPECT_NEAR(out.yaw_offset_deg, y.actual_yaw_deg - y.nominal_yaw_deg, 1e-9);
    // X rotates about +Z (nadir) by the offset; Z is untouched; the frame stays right-handed.
    const double s = nominal.i_s.cross(out.i_s).dot(nominal.k_s);
    const double c = nominal.i_s.dot(out.i_s);
    EXPECT_NEAR(std::atan2(s, c) / kDeg, out.yaw_offset_deg, 1e-9);
    EXPECT_EQ(out.k_s, nominal.k_s);
    EXPECT_NEAR(out.i_s.cross(out.j_s).dot(out.k_s), 1.0, 1e-12);

    // Outside the shadow and with no shadow law: bit-identical frames.
    const Geo far = orbitAt(b, 60.0 * kDeg);
    const auto nf = SatAttitude::compute(System::GPS, 27, far.pos, far.vel, far.sun, false, true);
    const auto of = SatAttitude::applyEclipseTurn(nf, law, far.pos, far.vel, far.sun);
    EXPECT_EQ(of.i_s, nf.i_s);
    EXPECT_EQ(of.j_s, nf.j_s);
    EXPECT_EQ(of.mode, SatAttitude::Mode::YawSteering);
    SatAttitude::NoonTurnLaw none{ 0.11, 0.00836 };
    const auto on = SatAttitude::applyEclipseTurn(nominal, none, g.pos, g.vel, g.sun);
    EXPECT_EQ(on.i_s, nominal.i_s);
}

TEST(EclipseAttitude, ApplyTurnsComposesBothParts)
{
    // Noon part only (shadow None): bit-identical to applyNoonTurn() at a noon turn.
    SatAttitude::NoonTurnLaw noon_only{ 0.11, 0.00836 };
    const double b = 1.5 * kDeg;
    const Geo gn = orbitAt(b, 180.0 * kDeg);
    const auto nom = SatAttitude::compute(System::GPS, 27, gn.pos, gn.vel, gn.sun, false, true);
    const auto a = SatAttitude::applyNoonTurn(nom, noon_only, gn.pos, gn.vel, gn.sun);
    const auto t = SatAttitude::applyTurns(nom, noon_only, gn.pos, gn.vel, gn.sun);
    ASSERT_EQ(a.mode, SatAttitude::Mode::NoonTurn);
    EXPECT_EQ(t.i_s, a.i_s);
    EXPECT_EQ(t.j_s, a.j_s);
    EXPECT_EQ(t.mode, a.mode);

    // Noon part switched off: the noon turn is skipped, the frame stays nominal at noon.
    SatAttitude::NoonTurnLaw shadow_only = iifLaw();
    const auto t2 = SatAttitude::applyTurns(nom, shadow_only, gn.pos, gn.vel, gn.sun);
    EXPECT_EQ(t2.i_s, nom.i_s);
    EXPECT_EQ(t2.mode, SatAttitude::Mode::YawSteering);

    // Both parts: the shadow part acts at the midnight.
    SatAttitude::NoonTurnLaw both = iifLaw();
    both.noon = true;
    const Geo gm = orbitAt(-6.0 * kDeg, 3.0 * kDeg);
    const auto nm = SatAttitude::compute(System::GPS, 27, gm.pos, gm.vel, gm.sun, false, true);
    EXPECT_EQ(SatAttitude::applyTurns(nm, both, gm.pos, gm.vel, gm.sun).mode, SatAttitude::Mode::ShadowCrossing);
}

namespace {
SatAttitude::NoonTurnLaw gps3Law()
{
    SatAttitude::NoonTurnLaw law{ 0.0, 0.00836 };
    law.noon = false;
    law.shadow = SatAttitude::ShadowYaw::SmoothTurn;
    law.shadow_radius_m = kR;
    return law;
}
}  // namespace

TEST(EclipseAttitude, Gps3SmoothTurnAtHandPoints)
{
    // Hand values from an independent copy of Montenbruck et al. (2026), equations 11 to 13, 17, 18.
    const auto law = gps3Law();
    struct Row { double beta_deg, mu_deg, yaw_deg; };
    const Row rows[] = {
        { 3.3,  5.0, -45.971797 }, { 3.3, -5.0, -134.028203 }, { 0.4, 5.0, -41.497704 },
        { 5.7,  5.0, -49.241254 }, { -3.3, 5.0, 45.971797 },   { 3.3, 0.0, -90.0 },
    };
    for (const Row& r : rows) {
        const auto y = SatAttitude::eclipseTurnYaw(r.beta_deg * kDeg, r.mu_deg * kDeg, kRsat, law);
        EXPECT_TRUE(y.active) << r.beta_deg << " " << r.mu_deg;
        EXPECT_NEAR(y.actual_yaw_deg, r.yaw_deg, 1e-5) << r.beta_deg << " " << r.mu_deg;
    }
}

TEST(EclipseAttitude, Gps3NominalOnTheRegionEdgeAndOutside)
{
    const auto law = gps3Law();
    for (double beta_deg : { -5.0, -0.4, 0.4, 3.3, 5.7 }) {
        const double b = beta_deg * kDeg;
        // |s_x| = cos(beta) |sin(mu)| = sin 15 deg on the edge.
        const double mu_edge = std::asin(std::sin(15.0 * kDeg) / std::cos(b));
        for (double centre : { 0.0, 180.0 * kDeg }) {
            for (double side : { -1.0, 1.0 }) {
                const double mu_in = centre + side * mu_edge * (1.0 - 1e-6);
                const double mu_out = centre + side * mu_edge * (1.0 + 1e-6);
                const auto in = SatAttitude::eclipseTurnYaw(b, mu_in, kRsat, law);
                const auto out = SatAttitude::eclipseTurnYaw(b, mu_out, kRsat, law);
                EXPECT_TRUE(in.active);
                EXPECT_FALSE(out.active);
                EXPECT_EQ(out.actual_yaw_deg, out.nominal_yaw_deg);
                EXPECT_NEAR(in.actual_yaw_deg, in.nominal_yaw_deg, 1e-4) << beta_deg << " " << centre << " " << side;
            }
        }
    }
    // |beta| at or above 5.8 deg: nominal everywhere.
    for (double mu_deg = -180.0; mu_deg <= 180.0; mu_deg += 0.5) {
        EXPECT_FALSE(SatAttitude::eclipseTurnYaw(6.0 * kDeg, mu_deg * kDeg, kRsat, law).active);
    }
}

TEST(EclipseAttitude, Gps3SymmetricAboutMidnightAndNoonWithPeakRateInRange)
{
    const auto law = gps3Law();
    for (double beta_deg : { 0.4, 3.3, 5.7 }) {
        const double b = beta_deg * kDeg;
        double peak_mid = 0.0, peak_noon = 0.0;
        const double step_deg = 0.001;
        double prev_mid = 0.0, prev_noon = 0.0;
        for (int i = -25000; i <= 25000; ++i) {
            const double x = i * step_deg;
            const auto mid = SatAttitude::eclipseTurnYaw(b, x * kDeg, kRsat, law);
            const auto noon = SatAttitude::eclipseTurnYaw(b, (180.0 + x) * kDeg, kRsat, law);
            // Symmetric: the offsets from the nominal at +x and -x are equal and opposite.
            const auto mid_m = SatAttitude::eclipseTurnYaw(b, -x * kDeg, kRsat, law);
            EXPECT_NEAR(mid.actual_yaw_deg - mid.nominal_yaw_deg,
                        -(mid_m.actual_yaw_deg - mid_m.nominal_yaw_deg), 1e-7);
            if (i > -25000) {
                auto wrapd = [](double d) { return std::remainder(d, 360.0); };
                const double dt = step_deg / 0.00836;
                peak_mid = std::max(peak_mid, std::abs(wrapd(mid.actual_yaw_deg - prev_mid)) / dt);
                peak_noon = std::max(peak_noon, std::abs(wrapd(noon.actual_yaw_deg - prev_noon)) / dt);
            }
            prev_mid = mid.actual_yaw_deg;
            prev_noon = noon.actual_yaw_deg;
        }
        EXPECT_GE(peak_mid, 0.08) << beta_deg;
        EXPECT_LE(peak_mid, 0.095) << beta_deg;
        EXPECT_NEAR(peak_noon, peak_mid, 1e-6) << beta_deg;     // the same at noon and midnight
    }
}

TEST(EclipseAttitude, IifLowSunAngleExclusionBehindTheTable)
{
    const auto iif = SatAttitude::blockAttitudeLaw(System::GPS, "G27_BLOCKIIF_G066");
    const auto iir = SatAttitude::blockAttitudeLaw(System::GPS, "G05_BLOCKIIR-M_G050");
    const auto g3 = SatAttitude::blockAttitudeLaw(System::GPS, "G23_BLOCKIIIA_G076");
    const auto none = SatAttitude::blockAttitudeLaw(System::GPS, "G28_BLOCKIIIF_G090");
    // Off (0): only a block without a shadow law is excluded, at any beta.
    for (double b : { -0.1, 0.0, 0.3, 5.0 }) {
        EXPECT_FALSE(SatAttitude::excludedInShadowAt(iif, b * kDeg, 0.0));
        EXPECT_FALSE(SatAttitude::excludedInShadowAt(iir, b * kDeg, 0.0));
        EXPECT_FALSE(SatAttitude::excludedInShadowAt(g3, b * kDeg, 0.0));
        EXPECT_TRUE(SatAttitude::excludedInShadowAt(none, b * kDeg, 0.0));
    }
    // On (0.65 deg): IIF below it excluded, at or above kept; other blocks unchanged.
    EXPECT_TRUE(SatAttitude::excludedInShadowAt(iif, -0.13 * kDeg, 0.65));
    EXPECT_TRUE(SatAttitude::excludedInShadowAt(iif, 0.64 * kDeg, 0.65));
    EXPECT_FALSE(SatAttitude::excludedInShadowAt(iif, 0.65 * kDeg, 0.65));
    EXPECT_FALSE(SatAttitude::excludedInShadowAt(iif, -0.97 * kDeg, 0.65));
    EXPECT_FALSE(SatAttitude::excludedInShadowAt(iir, 0.1 * kDeg, 0.65));
    EXPECT_FALSE(SatAttitude::excludedInShadowAt(g3, 0.1 * kDeg, 0.65));
    // The table names it on the IIF row.
    const auto table = SatAttitude::blockAttitudeTable(true, true, 0.65);
    EXPECT_NE(table[4].find("below |beta| 0.65 deg"), std::string::npos);
    EXPECT_EQ(SatAttitude::blockAttitudeTable(true, true, 0.0)[4].find("below"), std::string::npos);
}

namespace {
SatAttitude::NoonTurnLaw iifLawBias(double bias_deg)
{
    SatAttitude::NoonTurnLaw law = iifLaw();
    law.beta_bias_deg = bias_deg;
    return law;
}
}  // namespace

TEST(EclipseAttitude, IifBetaBiasCrossingInTheBand)
{
    for (double beta_deg : { -0.13, -0.19, -0.5 }) {
        const double b = beta_deg * kDeg;
        const auto biased = iifLawBias(0.7);
        // At midnight the crossing passes -90 deg, as for a positive beta.
        EXPECT_NEAR(SatAttitude::eclipseTurnYaw(b, 0.0, kRsat, biased).actual_yaw_deg, -90.0, 1e-9) << beta_deg;
        // The whole crossing equals the present law at +|beta| (same rate, the positive side).
        const double me = SatAttitude::shadowHalfAngle(b, kRsat, kR);
        for (double f = -0.99; f <= 0.99; f += 0.11) {
            const auto y = SatAttitude::eclipseTurnYaw(b, f * me, kRsat, biased);
            const auto p = SatAttitude::eclipseTurnYaw(-b, f * me, kRsat, iifLaw());
            EXPECT_NEAR(y.actual_yaw_deg, p.actual_yaw_deg, 1e-9) << beta_deg << " " << f;
        }
        // Steps against the true nominal at entry and exit are at most 2 atan(tb / sin mu_e).
        const double bound = 2.0 * std::atan(std::abs(std::tan(b)) / std::sin(me)) / kDeg + 1e-6;
        for (double edge : { -me, me }) {
            const auto in = SatAttitude::eclipseTurnYaw(b, edge * (1.0 - 1e-9), kRsat, biased);
            const auto out = SatAttitude::eclipseTurnYaw(b, edge * (1.0 + 1e-9), kRsat, biased);
            EXPECT_LE(std::abs(std::remainder(in.actual_yaw_deg - out.actual_yaw_deg, 360.0)), bound) << beta_deg;
        }
    }
}

TEST(EclipseAttitude, IifBetaBiasBitIdenticalOutsideTheBandAndAtZero)
{
    for (double beta_deg : { -0.97, -1.81, -0.71, 0.0, 0.65, 1.49 }) {
        const double b = beta_deg * kDeg;
        const double me = SatAttitude::shadowHalfAngle(b, kRsat, kR);
        for (double f = -1.2; f <= 1.2; f += 0.07) {
            const auto y = SatAttitude::eclipseTurnYaw(b, f * me, kRsat, iifLawBias(0.7));
            const auto p = SatAttitude::eclipseTurnYaw(b, f * me, kRsat, iifLaw());
            EXPECT_EQ(y.actual_yaw_deg, p.actual_yaw_deg) << beta_deg << " " << f;
        }
    }
    // A bias of 0 is the present law for every beta, in the band too.
    for (double beta_deg : { -0.5, -0.13 }) {
        const double b = beta_deg * kDeg;
        for (double mu_deg = -14.0; mu_deg <= 14.0; mu_deg += 0.5) {
            EXPECT_EQ(SatAttitude::eclipseTurnYaw(b, mu_deg * kDeg, kRsat, iifLawBias(0.0)).actual_yaw_deg,
                      SatAttitude::eclipseTurnYaw(b, mu_deg * kDeg, kRsat, iifLaw()).actual_yaw_deg);
        }
    }
}

TEST(EclipseAttitude, IifBetaBiasNoonTurn)
{
    SatAttitude::NoonTurnLaw iif{ 0.11, 0.00836 };
    SatAttitude::NoonTurnLaw iif_b = iif;
    iif_b.beta_bias_deg = 0.7;
    for (double beta_deg : { -0.3, -0.13 }) {
        const double b = beta_deg * kDeg;
        const auto first = SatAttitude::noonTurnYaw(b, 180.0 * kDeg, iif_b);
        ASSERT_GT(first.end_angle_deg, first.start_angle_deg);
        const double start = first.start_angle_deg, end = first.end_angle_deg;
        // Starts on the true nominal yaw.
        const auto s0 = SatAttitude::noonTurnYaw(b, (start + 1e-7) * kDeg, iif_b);
        EXPECT_NEAR(std::remainder(s0.actual_yaw_deg - s0.nominal_yaw_deg, 360.0), 0.0, 1e-3) << beta_deg;
        // Turns in the direction of a positive beta: the yaw decreases at 0.11 deg/s.
        const auto a = SatAttitude::noonTurnYaw(b, (start + 0.5) * kDeg, iif_b);
        const auto c = SatAttitude::noonTurnYaw(b, (start + 0.6) * kDeg, iif_b);
        ASSERT_TRUE(a.active && c.active);
        EXPECT_NEAR(std::remainder(c.actual_yaw_deg - a.actual_yaw_deg, 360.0) / (0.1 / 0.00836), -0.11, 1e-9) << beta_deg;
        // Meets the true nominal yaw again at its end (modulo 360 deg).
        const auto e1 = SatAttitude::noonTurnYaw(b, (end - 1e-7) * kDeg, iif_b);
        EXPECT_NEAR(std::remainder(e1.actual_yaw_deg - e1.nominal_yaw_deg, 360.0), 0.0, 1e-3) << beta_deg;
        // The law without a bias turns the other way (the yaw increases).
        const auto a0 = SatAttitude::noonTurnYaw(b, (start + 0.5) * kDeg, iif);
        const auto c0 = SatAttitude::noonTurnYaw(b, (start + 0.6) * kDeg, iif);
        EXPECT_GT(std::remainder(c0.actual_yaw_deg - a0.actual_yaw_deg, 360.0), 0.0) << beta_deg;
    }
    // Outside the band the noon turn is unchanged, and the IIR law (no bias) never changes.
    SatAttitude::NoonTurnLaw iir{ 0.20, 0.00836 };
    for (double beta_deg : { -1.5, -0.71, 0.0, 0.4, 2.0 }) {
        for (double mu_deg = 170.0; mu_deg <= 200.0; mu_deg += 0.25) {
            EXPECT_EQ(SatAttitude::noonTurnYaw(beta_deg * kDeg, mu_deg * kDeg, iif_b).actual_yaw_deg,
                      SatAttitude::noonTurnYaw(beta_deg * kDeg, mu_deg * kDeg, iif).actual_yaw_deg);
            EXPECT_EQ(SatAttitude::noonTurnYaw(beta_deg * kDeg, mu_deg * kDeg, iir).actual_yaw_deg,
                      SatAttitude::noonTurnYaw(beta_deg * kDeg, mu_deg * kDeg, iir).actual_yaw_deg);
        }
    }
}
