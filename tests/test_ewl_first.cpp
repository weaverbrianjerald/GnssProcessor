/**
 * @file test_ewl_first.cpp
 * @brief The extra-wide lane decided first (card GL5U item 1; filter/FixingGateForms.hpp
 *        decideExtraWideLaneCall), on synthetic three-carrier epochs of known integers: a settled
 *        call near its true integers is admitted and rounds to them; a float near a half cycle is
 *        refused by the odds; a first call (no run) waits; a moving float waits; a part common to
 *        every row (the pivot's own L5 offset) is refused; and the hold row pins n_lo - n_x to the
 *        held integer in the filter (KalmanFilter::josephPseudoUpdate on a four-state toy); and held lanes
 *        carry over to a new reference (rekeyExtraWideLanes).
 */

#include <gtest/gtest.h>

#include "filter/FixingGateForms.hpp"
#include "filter/KalmanFilter.hpp"

#include <Eigen/Dense>
#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {
constexpr double kLam2 = 0.244210213425;   // GPS L2
constexpr double kLam5 = 0.254828048791;   // GPS L5
// Known extra-wide-lane integers n_L2 - n_L5 of four satellite pairs.
const std::vector<long> kTrue{ 12, -7, 30, 3 };

std::vector<double> floats(const std::vector<double>& offsets) {
    std::vector<double> e;
    for (std::size_t k = 0; k < kTrue.size(); ++k) e.push_back(static_cast<double>(kTrue[k]) + offsets[k]);
    return e;
}
}  // namespace

TEST(EwlFirst, ASettledCallNearItsIntegersIsAdmittedAndRoundsToThem) {
    // Code-level sigma 0.04 cycle of 5.86 m; the floats moved little since the run's first call.
    const std::vector<double> e = floats({ 0.03, -0.02, 0.05, -0.04 });
    const std::vector<double> s(4, 0.04);
    const std::vector<double> e0 = floats({ 0.05, -0.06, 0.02, -0.01 });
    const std::vector<double> q0(4, 0.08 * 0.08);
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, s, e0, q0, { true, true, true, true }, 0.01);
    EXPECT_TRUE(d.admit) << "fit " << d.max_fit << " odds " << d.min_log_odds;
    for (std::size_t k = 0; k < e.size(); ++k) EXPECT_EQ(std::lround(e[k]), kTrue[k]);
}

TEST(EwlFirst, AFloatNearAHalfCycleIsRefusedByTheOdds) {
    const std::vector<double> e = floats({ 0.03, -0.02, 0.42, -0.04 });
    const std::vector<double> s{ 0.04, 0.04, 0.30, 0.04 };   // a young arc: large sigma, fit passes
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, s, e, std::vector<double>(4, 0.5), { true, true, true, true }, 0.01);
    EXPECT_FALSE(d.fit_refuses);
    EXPECT_TRUE(d.odds_refuse);
    EXPECT_FALSE(d.admit);
}

TEST(EwlFirst, AFirstCallWaitsForItsRun) {
    const std::vector<double> e = floats({ 0.03, -0.02, 0.05, -0.04 });
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, std::vector<double>(4, 0.04), std::vector<double>(4, 0.0),
                                                        std::vector<double>(4, 0.0), { false, false, false, false }, 0.01);
    EXPECT_TRUE(d.settle_refuses);
    EXPECT_FALSE(d.admit);
}

TEST(EwlFirst, AMovingFloatWaits) {
    // One row moved 0.3 cycle while its variance fell from 0.05^2 to 0.04^2.
    const std::vector<double> e = floats({ 0.03, -0.02, 0.05, -0.04 });
    std::vector<double> e0 = floats({ 0.03, -0.02, 0.05, -0.04 });
    e0[1] -= 0.30;
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, std::vector<double>(4, 0.04), e0,
                                                        std::vector<double>(4, 0.05 * 0.05), { true, true, true, true }, 0.01);
    EXPECT_TRUE(d.settle_refuses);
    EXPECT_FALSE(d.admit);
}

TEST(EwlFirst, APartCommonToEveryRowIsRefused) {
    // The pivot's L5 phase off by 0.10 cycle of the extra-wide lane: the same fraction on every row.
    const std::vector<double> e = floats({ 0.100, 0.098, 0.103, 0.101 });
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, std::vector<double>(4, 0.04), e, std::vector<double>(4, 0.01),
                                                        { true, true, true, true }, 0.01);
    EXPECT_FALSE(d.fit_refuses);
    EXPECT_TRUE(d.common_refuses);
    EXPECT_FALSE(d.admit);
}

TEST(EwlFirst, TheHoldRowPinsTheExtraWideLaneToItsInteger) {
    // States [n2_i, n2_ref, n5_i, n5_ref] in metres; true n2 - n5 between the pair = 12 cycles.
    const double n2i = 40.0, n2r = 10.0, n5i = 28.0 - 0.0, n5r = 10.0;   // (40-10) - (28-10) = 12
    Eigen::VectorXd x(4);
    x << n2i * kLam2 + 0.010, n2r * kLam2, n5i * kLam5 - 0.012, n5r * kLam5;   // floats off by about a centimetre
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(4, 4) * 0.05 * 0.05;
    const double ratio = kLam2 / kLam5;
    Eigen::MatrixXd H(1, 4);
    H << 1.0, -1.0, -ratio, ratio;
    const double e = (x(0) - x(1)) / kLam2 - (x(2) - x(3)) / kLam5;
    const long E = std::lround(e);
    ASSERT_EQ(E, 12);
    Eigen::VectorXd v(1);
    v << kLam2 * (static_cast<double>(E) - e);
    const Eigen::MatrixXd R = Eigen::MatrixXd::Identity(1, 1) * 1e-8;
    Eigen::VectorXd xo;
    Eigen::MatrixXd Po;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R, xo, Po);
    const double e_after = (xo(0) - xo(1)) / kLam2 - (xo(2) - xo(3)) / kLam5;
    EXPECT_NEAR(e_after, 12.0, 1e-3);
    const Eigen::RowVectorXd g = H / kLam2;   // the lane in cycles
    EXPECT_LT((g * Po * g.transpose())(0, 0), 1e-4);   // held: its variance collapses
}

TEST(EwlFirst, AChangeOfReferenceCarriesTheHeldLanes) {
    // The held lanes of the truth bed's S10 user against G09 at 04:22:00 (_rap_tb6e_s10), and the rows of the new
    // reference G07 the next epoch.  The lanes the run decided again there were G08 12, G16 48 and G30 73.
    const std::vector<HeldLane> held{ { "G07", "G09", "L2W", "L5Q", -39 }, { "G08", "G09", "L2W", "L5Q", -27 },
                                      { "G16", "G09", "L2W", "L5Q", 9 },   { "G30", "G09", "L2W", "L5Q", 34 } };
    const std::vector<HeldLane> wanted{ { "G08", "G07", "L2W", "L5Q", 0 }, { "G16", "G07", "L2W", "L5Q", 0 },
                                        { "G30", "G07", "L2W", "L5Q", 0 }, { "G09", "G07", "L2W", "L5Q", 0 },
                                        { "G04", "G07", "L2W", "L5Q", 0 } };   // G04 held nothing: decided afresh
    const auto out = rekeyExtraWideLanes(held, wanted);
    ASSERT_EQ(out.size(), 4u);
    std::map<std::string, long> got;
    for (const auto& l : out) {
        got[l.sat_i] = l.ewl;
        EXPECT_EQ(l.sat_ref, "G07");
        EXPECT_EQ(l.via_ref, "G09");
    }
    EXPECT_EQ(got.at("G08"), 12);
    EXPECT_EQ(got.at("G16"), 48);
    EXPECT_EQ(got.at("G30"), 73);
    EXPECT_EQ(got.at("G09"), 39);   // the old reference's own lane: -E(G07, G09)
    EXPECT_EQ(got.count("G04"), 0u);

    // No change of reference, or no lane of the new reference: nothing to carry.
    EXPECT_TRUE(rekeyExtraWideLanes(held, { { "G08", "G09", "L2W", "L5Q", 0 } }).empty());
    EXPECT_TRUE(rekeyExtraWideLanes({ { "G08", "G09", "L2W", "L5Q", -27 } }, { { "G08", "G07", "L2W", "L5Q", 0 } })
                    .empty());
}
