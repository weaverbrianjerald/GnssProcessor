/**
 * @file test_innovation_pivot_handover.cpp
 * @brief A pivot the innovations name (key estimation.innovation_identification_pivot_handover): a slip of one
 *        or two cycles of either sign on either carrier of the pivot is named clear, with its own slip as the
 *        estimate and the same statistic for both signs, and passes the one floor term the post-fit response
 *        reads for every satellite (identitySlipReachesFloor); a sub-cycle offset under the floor fails it, for
 *        the pivot as for a non-pivot satellite; a slipped non-pivot satellite, an unclear identity and two
 *        slipped satellites do not name the pivot.
 */

#include <gtest/gtest.h>

#include "filter/InnovationIdentification.hpp"

#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.190293672798;
constexpr double kL2 = 0.244210213425;
constexpr double kFloor = 0.25;   // the default sub-cycle floor (estimation.pivot_slip_min_cycles)

const std::map<std::string, double> kLambda = { { "L1C", kL1 }, { "L2W", kL2 } };

/// The innovations of the rows "s-G12" (s in G05..G25) on C1C, L1C and L2W, independent with sd 0.3 m (code) and
/// 3 mm (phase), with -1 / 0 / +1 mm of noise, a slip (pivot_l1, pivot_l2) [m] on the pivot G12 and (s1, s2) on
/// @p sat.
InnovationIdentity identify(double pivot_l1, double pivot_l2, const std::string& sat = "", double s1 = 0.0,
                            double s2 = 0.0) {
    const std::vector<std::string> sats = { "G05", "G06", "G09", "G19", "G24", "G25" };
    std::vector<std::string> ids, sigs;
    std::vector<double> v, inv;
    int k = 0;
    for (const auto& s : sats) {
        const double noise = 0.001 * ((k % 3) - 1);
        const double a1 = (s == sat) ? s1 : 0.0, a2 = (s == sat) ? s2 : 0.0;
        for (const auto& [sig, val, sd] : { std::tuple<const char*, double, double>{ "C1C", 0.1 * ((k % 3) - 1), 0.3 },
                                            { "L1C", noise + a1 - pivot_l1, 0.003 },
                                            { "L2W", -noise + a2 - pivot_l2, 0.003 } }) {
            ids.push_back(s + "-G12");
            sigs.push_back(sig);
            v.push_back(val);
            inv.push_back(1.0 / (sd * sd));
        }
        ++k;
    }
    const Eigen::VectorXd vv = Eigen::Map<Eigen::VectorXd>(v.data(), static_cast<Eigen::Index>(v.size()));
    const Eigen::VectorXd ii = Eigen::Map<Eigen::VectorXd>(inv.data(), static_cast<Eigen::Index>(inv.size()));
    return identifySlippedSatellite(ids, sigs, vv, ii.asDiagonal());
}

/// The post-fit response's condition on an identity, for a satellite of either kind: valid, clear, the satellite
/// named, its slip estimate over the floor (KalmanFilter::resetInnovationNamedSatellite_).
bool responds(const InnovationIdentity& id, const std::string& sat, double floor_frac) {
    return id.valid && id.clear && id.sat == sat && identitySlipReachesFloor(id, kLambda, floor_frac);
}

}  // namespace

TEST(InnovationPivotHandover, BothSignsOnBothCarriersAreNamedAndPassTheFloor) {
    for (const int n : { +1, -1, +2, -2 }) {
        for (const std::string carrier : { "L1C", "L2W" }) {
            const double d1 = carrier == "L1C" ? n * kL1 : 0.0;
            const double d2 = carrier == "L2W" ? n * kL2 : 0.0;
            const InnovationIdentity id = identify(d1, d2);
            SCOPED_TRACE(carrier + " " + std::to_string(n));
            ASSERT_TRUE(id.valid);
            EXPECT_EQ(id.sat, "G12");
            EXPECT_TRUE(id.clear);
            // The pivot's hypothesis column is -1 on every row: the estimate is the pivot's own slip.
            EXPECT_NEAR(id.slip_m.at(carrier), carrier == "L1C" ? d1 : d2, 0.002);
            EXPECT_TRUE(responds(id, "G12", kFloor));
        }
    }
}

TEST(InnovationPivotHandover, TheTwoSignsGiveTheSameStatistic) {
    for (const std::string carrier : { "L1C", "L2W" }) {
        const InnovationIdentity up = carrier == "L1C" ? identify(kL1, 0.0) : identify(0.0, kL2);
        const InnovationIdentity dn = carrier == "L1C" ? identify(-kL1, 0.0) : identify(0.0, -kL2);
        EXPECT_NEAR(up.stat, dn.stat, 1e-6 * up.stat) << carrier;
        EXPECT_NEAR(std::abs(up.slip_m.at(carrier)), std::abs(dn.slip_m.at(carrier)), 1e-9) << carrier;
    }
}

TEST(InnovationPivotHandover, OneFloorTermForThePivotAndANonPivotSatellite) {
    // 0.2 cycle on L1C: named and clear, under lambda / 4 for either kind of satellite; no floor passes both.
    const InnovationIdentity piv = identify(0.2 * kL1, 0.0);
    const InnovationIdentity non = identify(0.0, 0.0, "G24", 0.2 * kL1, 0.0);
    ASSERT_EQ(piv.sat, "G12");
    ASSERT_EQ(non.sat, "G24");
    ASSERT_TRUE(piv.clear);
    ASSERT_TRUE(non.clear);
    EXPECT_FALSE(responds(piv, "G12", kFloor));
    EXPECT_FALSE(responds(non, "G24", kFloor));
    EXPECT_TRUE(responds(piv, "G12", 0.0));
    EXPECT_TRUE(responds(non, "G24", 0.0));
    // One cycle: both pass.
    EXPECT_TRUE(responds(identify(kL1, 0.0), "G12", kFloor));
    EXPECT_TRUE(responds(identify(0.0, 0.0, "G24", kL1, 0.0), "G24", kFloor));
}

TEST(InnovationPivotHandover, ASlippedNonPivotSatelliteDoesNotNameThePivot) {
    const InnovationIdentity id = identify(0.0, 0.0, "G24", kL1, 0.0);
    ASSERT_TRUE(id.valid);
    EXPECT_EQ(id.sat, "G24");
    EXPECT_TRUE(id.clear);
    EXPECT_FALSE(responds(id, "G12", kFloor));
}

TEST(InnovationPivotHandover, AnUnclearIdentityDoesNotRespond) {
    const InnovationIdentity quiet = identify(0.0, 0.0);
    ASSERT_TRUE(quiet.valid);
    EXPECT_FALSE(quiet.clear);
    EXPECT_FALSE(responds(quiet, quiet.sat, kFloor));

    // A pivot slip together with a larger slip of another satellite: not clear, no response.
    const InnovationIdentity two = identify(kL1, 0.0, "G06", -2 * kL1, 0.0);
    ASSERT_TRUE(two.valid);
    EXPECT_FALSE(two.clear);
    EXPECT_FALSE(responds(two, "G12", kFloor));
}
