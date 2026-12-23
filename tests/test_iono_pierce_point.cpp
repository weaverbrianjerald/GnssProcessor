/**
 * @file test_iono_pierce_point.cpp
 * @brief The pierce point of a line of sight on the ionosphere shell against a ray meeting a sphere, beyond the poles and
 *        at middle latitudes.
 */

#include <gtest/gtest.h>

#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "math/Coordinates.hpp"

#include <Eigen/Dense>
#include <cmath>

using namespace GnssProcessor;

namespace {

constexpr double kDeg = Constants::PI / 180.0;
constexpr double kRe = 6371000.0;
constexpr double kH = 450000.0;

/// Unit vectors of the local frame at (lat, lon) on a sphere: east, north, up.
void localFrame(double lat, double lon, Eigen::Vector3d& e, Eigen::Vector3d& n, Eigen::Vector3d& u) {
    e = Eigen::Vector3d(-std::sin(lon), std::cos(lon), 0.0);
    n = Eigen::Vector3d(-std::sin(lat) * std::cos(lon), -std::sin(lat) * std::sin(lon), std::cos(lat));
    u = Eigen::Vector3d(std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat));
}

/// Direction of a line of sight with elevation el and azimuth az (north to east) at (lat, lon).
Eigen::Vector3d losDirection(double lat, double lon, double el, double az) {
    Eigen::Vector3d e, n, u;
    localFrame(lat, lon, e, n, u);
    return std::cos(el) * (std::sin(az) * e + std::cos(az) * n) + std::sin(el) * u;
}

/// The pierce point by construction: the ray from a receiver on a sphere of radius Re at
/// (lat, lon) along (el, az) meets the sphere of radius Re + H.  Independent of the
/// spherical-trigonometry formulas under test.
void rayPiercePoint(double lat, double lon, double el, double az, double& ipp_lat, double& ipp_lon) {
    Eigen::Vector3d e, n, u;
    localFrame(lat, lon, e, n, u);
    const Eigen::Vector3d p = kRe * u;
    const Eigen::Vector3d d = losDirection(lat, lon, el, az);
    const double b = p.dot(d);
    const double c = kRe * kRe - (kRe + kH) * (kRe + kH);
    const double s = -b + std::sqrt(b * b - c);
    const Eigen::Vector3d q = p + s * d;
    ipp_lat = std::asin(q.z() / q.norm());
    ipp_lon = std::atan2(q.y(), q.x());
}

/// Difference of two longitudes wrapped to (-pi, pi].
double lonDiff(double a, double b) {
    double d = std::fmod(a - b, 2.0 * Constants::PI);
    if (d > Constants::PI) d -= 2.0 * Constants::PI;
    if (d <= -Constants::PI) d += 2.0 * Constants::PI;
    return d;
}

/// Runs computeIppGeometry for a satellite placed along (el, az) from a receiver on the
/// ellipsoid at geodetic (lat, lon), and compares with the ray construction at the latitude
/// the function itself uses (the receiver's geodetic latitude on a sphere of radius Re).
void expectPiercePointMatchesRay(double lat_deg, double lon_deg, double el_deg, double az_deg) {
    const double lat = lat_deg * kDeg, lon = lon_deg * kDeg;
    const double el = el_deg * kDeg, az = az_deg * kDeg;
    const Eigen::Vector3d rx = Coordinates::llhToEcef(lat, lon, 0.0);
    const Eigen::Vector3d sat = rx + 2.0e7 * losDirection(lat, lon, el, az);
    const IppGeometry g = computeIppGeometry(rx, sat, kRe, kH);
    ASSERT_TRUE(g.valid) << "lat " << lat_deg << " az " << az_deg;
    ASSERT_NEAR(g.elevation_rad, el, 1e-9);
    double ref_lat = 0.0, ref_lon = 0.0;
    rayPiercePoint(lat, lon, g.elevation_rad, g.azimuth_rad, ref_lat, ref_lon);
    EXPECT_NEAR(g.ipp_lat_rad, ref_lat, 1e-7) << "lat " << lat_deg << " az " << az_deg;
    EXPECT_NEAR(lonDiff(g.ipp_lon_rad, ref_lon), 0.0, 1e-7) << "lat " << lat_deg << " az " << az_deg;
}

}  // namespace

// A receiver at 80 deg north looking poleward at 10 deg elevation pierces the shell beyond
// the pole, more than 90 deg of longitude away.  The asin-only longitude stopped at 90 deg.
TEST(IonoPiercePointTest, BeyondTheNorthPoleMatchesTheRay) {
    for (double az = 0.0; az < 360.0; az += 5.0) expectPiercePointMatchesRay(80.0, 20.0, 10.0, az);
    for (double az = 0.0; az < 360.0; az += 5.0) expectPiercePointMatchesRay(71.3, -156.6, 12.0, az);
}

// The same in the south (an Antarctic receiver looking south).
TEST(IonoPiercePointTest, BeyondTheSouthPoleMatchesTheRay) {
    for (double az = 0.0; az < 360.0; az += 5.0) expectPiercePointMatchesRay(-77.8, 166.7, 10.0, az);
    for (double az = 0.0; az < 360.0; az += 5.0) expectPiercePointMatchesRay(-68.6, 78.0, 15.0, az);
}

// Away from the poles the longitude offset stays under 90 deg and the result is the asin
// value it always was; it still matches the ray.
TEST(IonoPiercePointTest, MidLatitudeMatchesTheRay) {
    for (double az = 0.0; az < 360.0; az += 15.0) {
        expectPiercePointMatchesRay(45.0, 7.0, 10.0, az);
        expectPiercePointMatchesRay(-33.9, 18.4, 30.0, az);
        expectPiercePointMatchesRay(0.0, -78.5, 5.0, az);
    }
}
