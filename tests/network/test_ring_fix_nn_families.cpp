/**
 * @file test_ring_fix_nn_families.cpp
 * @brief The near-null signature for listed pair families (network.ring_fix.nn_families).
 *
 * The guard, the monitor and the entry re-validation read Galileo E1/E5a chords with the pair (3, 4).  A listed family
 * joins them with the pair of the smallest ionosphere-free phase error from its wavelengths: BeiDou B1I/B3I (13, 16),
 * whose ionosphere-free error is 0.74 mm and whose code geometry-free step is 16 lambda2 - 13 lambda1, about 1.285 m.
 * With the list empty the inputs are the Galileo ones, unchanged.
 */

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "common/Constants.hpp"
#include "network/ar/RingFix.hpp"

using namespace GnssProcessor;

namespace {
double lam(double f) { return Constants::SPEED_OF_LIGHT / f; }

RingFixLink heldLink(double l1, double l2, double gf_m) {
    RingFixLink L;
    L.held = true;
    L.nn_n = 100;
    L.lambda1 = l1;
    L.lambda2 = l2;
    L.nn_gf_m = gf_m;
    return L;
}
}  // namespace

// The pair from the wavelengths: (3, 4), (7, 9) and (13, 16); none for wavelengths in the wrong order.
TEST(RingFixNnFamilies, PairFromWavelengths) {
    using Constants::BDS_B1_FREQ, Constants::BDS_B3_FREQ, Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ;
    EXPECT_EQ(ringFixNearNullPair(lam(GAL_E1_FREQ), lam(GAL_E5A_FREQ)), std::make_pair(3, 4));
    EXPECT_EQ(ringFixNearNullPair(lam(Constants::GPS_L1_FREQ), lam(Constants::GPS_L2_FREQ)), std::make_pair(7, 9));
    EXPECT_EQ(ringFixNearNullPair(lam(BDS_B1_FREQ), lam(BDS_B3_FREQ)), std::make_pair(13, 16));
    EXPECT_EQ(ringFixNearNullPair(lam(BDS_B3_FREQ), lam(BDS_B1_FREQ)), std::make_pair(0, 0));
}

// Empty list: only the Galileo E1/E5a chord, with (3, 4); listed: the BeiDou chord joins with (13, 16), GPS stays out.
TEST(RingFixNnFamilies, InputsReadListedFamiliesOnly) {
    const double b1 = lam(Constants::BDS_B1_FREQ), b3 = lam(Constants::BDS_B3_FREQ);
    const double e1 = lam(Constants::GAL_E1_FREQ), e5 = lam(Constants::GAL_E5A_FREQ);
    NetworkRingFix rf;
    rf.nn_min_epochs = 60;
    rf.links[{ 0, "C19", "L2I", "L6I" }] = heldLink(b1, b3, 0.5);
    rf.links[{ 0, "E11", "L1C", "L5Q" }] = heldLink(e1, e5, 0.2);
    rf.links[{ 0, "G05", "L1C", "L2W" }] = heldLink(lam(Constants::GPS_L1_FREQ), lam(Constants::GPS_L2_FREQ), 0.1);

    std::vector<RingFixNearNullIn> in = ringFixNearNullInputs(rf);
    ASSERT_EQ(in.size(), 1u);
    EXPECT_EQ(in[0].id.sat, "E11");
    EXPECT_EQ(in[0].a, 3);
    EXPECT_EQ(in[0].b, 4);
    EXPECT_DOUBLE_EQ(in[0].step_m, 4.0 * e5 - 3.0 * e1);

    rf.nn_families = { "C:L2I/L6I" };
    in = ringFixNearNullInputs(rf);
    ASSERT_EQ(in.size(), 2u);
    EXPECT_EQ(in[0].id.sat, "C19");   // link order: station, then satellite
    EXPECT_EQ(in[0].a, 13);
    EXPECT_EQ(in[0].b, 16);
    EXPECT_NEAR(in[0].step_m, 1.2848, 5e-4);
    EXPECT_DOUBLE_EQ(in[0].gf_m, 0.5);
    EXPECT_EQ(in[1].id.sat, "E11");

    rf.links.at({ 0, "C19", "L2I", "L6I" }).nn_n = 59;   // a short moving average is not read
    EXPECT_EQ(ringFixNearNullInputs(rf).size(), 1u);
}

// A BeiDou chord one (13, 16) step above its satellite's and its receiver's levels gets k = 1 and the pair (13, 16).
TEST(RingFixNnFamilies, VerdictCarriesTheFamilyPair) {
    const double step = 16.0 * lam(Constants::BDS_B3_FREQ) - 13.0 * lam(Constants::BDS_B1_FREQ);
    std::vector<RingFixNearNullIn> in;
    for (int sta = 0; sta < 4; ++sta)
        for (const char* sat : { "C19", "C20", "C21", "C22" }) {
            RingFixNearNullIn x{ { sta, sat, "L2I", "L6I" }, step, (sta == 0 && std::string(sat) == "C19") ? step : 0.0,
                                 0.0 };
            x.a = 13;
            x.b = 16;
            in.push_back(x);
        }
    int flagged = 0;
    for (const RingFixNearNullVerdict& v : ringFixNearNullVerdicts(in, 0.12, 0.30)) {
        EXPECT_EQ(v.a, 13);
        EXPECT_EQ(v.b, 16);
        if (v.act) {
            ++flagged;
            EXPECT_EQ(v.id.station, 0);
            EXPECT_EQ(v.id.sat, "C19");
            EXPECT_EQ(v.k, 1);
        }
    }
    EXPECT_EQ(flagged, 1);
}

// A receiver's chords are centred per family: a station whose B1I/B3I code bias sits 1.0 m off its E1/E5a one flags
// nothing (one receiver group over both families would flag all eight of its chords), while one BeiDou chord a step
// above its own family is flagged.
TEST(RingFixNnFamilies, ReceiverCentringIsPerFamily) {
    const double sc = 16.0 * lam(Constants::BDS_B3_FREQ) - 13.0 * lam(Constants::BDS_B1_FREQ);
    const double se = 4.0 * lam(Constants::GAL_E5A_FREQ) - 3.0 * lam(Constants::GAL_E1_FREQ);
    std::vector<RingFixNearNullIn> in;
    for (int sta = 0; sta < 4; ++sta) {
        for (const char* sat : { "C19", "C20", "C21", "C22" }) {
            const bool planted = sta == 1 && std::string(sat) == "C20";
            RingFixNearNullIn x{ { sta, sat, "L2I", "L6I" }, sc, (sta == 0 ? 1.0 : 0.0) + (planted ? sc : 0.0), 0.0 };
            x.a = 13;
            x.b = 16;
            in.push_back(x);
        }
        for (const char* sat : { "E11", "E12", "E24", "E26" })
            in.push_back({ { sta, sat, "L1C", "L5Q" }, se, 0.0, 0.0 });
    }
    int flagged = 0;
    for (const RingFixNearNullVerdict& v : ringFixNearNullVerdicts(in, 0.12, 0.30))
        if (v.k != 0) {
            ++flagged;
            EXPECT_EQ(v.id.station, 1);
            EXPECT_EQ(v.id.sat, "C20");
            EXPECT_EQ(v.k, 1);
        }
    EXPECT_EQ(flagged, 1);
}
