/**
 * @file test_innovation_identification.cpp
 * @brief The slipped satellite named from the innovations (filter/InnovationIdentification.hpp):
 *        the chi-square quantile against its table; one slipped satellite named and clear, also the
 *        pivot; no fault gives a valid identity that is not clear; two slipped satellites are not
 *        clear (the conditional step); code rows enter no hypothesis.
 */

#include <gtest/gtest.h>

#include "filter/InnovationIdentification.hpp"

#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.190293672798;
constexpr double kL2 = 0.244210213425;

/// Between-satellite rows of satellites G05..G25 against the pivot G12 on L1C and L2W (and a code row
/// each), with independent rows of sigma 3 mm (phase) and 0.3 m (code).
struct Epoch {
    std::vector<std::string> ids, sigs;
    Eigen::VectorXd v;
    Eigen::MatrixXd S_inv;
};

Epoch makeEpoch(const std::vector<std::pair<std::string, std::pair<double, double>>>& slips, double pivot_l1 = 0.0,
                double pivot_l2 = 0.0) {
    const std::vector<std::string> sats = { "G05", "G06", "G09", "G19", "G24", "G25" };
    Epoch e;
    std::vector<double> v, var;
    int k = 0;
    for (const auto& s : sats) {
        double s1 = 0.0, s2 = 0.0;
        for (const auto& [name, d] : slips)
            if (name == s) { s1 = d.first; s2 = d.second; }
        const double noise = 0.001 * ((k % 3) - 1);   // -1, 0, +1 mm
        for (const auto& [sig, val, sd] : { std::tuple<const char*, double, double>{ "C1C", 0.1 * ((k % 3) - 1), 0.3 },
                                            { "L1C", noise + s1 - pivot_l1, 0.003 },
                                            { "L2W", -noise + s2 - pivot_l2, 0.003 } }) {
            e.ids.push_back(s + "-G12");
            e.sigs.push_back(sig);
            v.push_back(val);
            var.push_back(sd * sd);
        }
        ++k;
    }
    e.v = Eigen::Map<Eigen::VectorXd>(v.data(), static_cast<Eigen::Index>(v.size()));
    Eigen::VectorXd inv(var.size());
    for (size_t i = 0; i < var.size(); ++i) inv(static_cast<Eigen::Index>(i)) = 1.0 / var[i];
    e.S_inv = inv.asDiagonal();
    return e;
}

}  // namespace

TEST(InnovationIdentification, TheChiSquareQuantileMatchesItsTable) {
    EXPECT_NEAR(chiSquareUpperQuantile(0.001, 2), 13.8155, 1e-3);
    EXPECT_NEAR(chiSquareUpperQuantile(0.05, 1), 3.8415, 1e-3);
    EXPECT_NEAR(chiSquareUpperQuantile(0.01, 10), 23.2093, 1e-3);
}

TEST(InnovationIdentification, OneSlippedSatelliteIsNamedAndClear) {
    const Epoch e = makeEpoch({ { "G24", { kL1, kL2 } } });   // a (1,1) slip on G24
    const InnovationIdentity id = identifySlippedSatellite(e.ids, e.sigs, e.v, e.S_inv);
    ASSERT_TRUE(id.valid);
    EXPECT_EQ(id.sat, "G24");
    EXPECT_EQ(id.q, 2);
    EXPECT_TRUE(id.clear);
    EXPECT_GT(id.stat, id.crit);
    EXPECT_LE(id.runner_up_conditional, id.runner_up_crit);
    EXPECT_NEAR(id.slip_m.at("L1C"), kL1, 0.002);
    EXPECT_NEAR(id.slip_m.at("L2W"), kL2, 0.002);
}

TEST(InnovationIdentification, APivotSlipNamesThePivot) {
    const Epoch e = makeEpoch({}, 3 * kL1, 4 * kL2);   // a (3,4) slip on the pivot G12: every row moves
    const InnovationIdentity id = identifySlippedSatellite(e.ids, e.sigs, e.v, e.S_inv);
    ASSERT_TRUE(id.valid);
    EXPECT_EQ(id.sat, "G12");
    EXPECT_TRUE(id.clear);
}

TEST(InnovationIdentification, NoFaultIsValidButNotClear) {
    const Epoch e = makeEpoch({});
    const InnovationIdentity id = identifySlippedSatellite(e.ids, e.sigs, e.v, e.S_inv);
    ASSERT_TRUE(id.valid);
    EXPECT_FALSE(id.clear);
    EXPECT_LT(id.stat, id.crit);
}

TEST(InnovationIdentification, TwoSlippedSatellitesAreNotClear) {
    const Epoch e = makeEpoch({ { "G24", { kL1, kL2 } }, { "G06", { -2 * kL1, -2 * kL2 } } });
    const InnovationIdentity id = identifySlippedSatellite(e.ids, e.sigs, e.v, e.S_inv);
    ASSERT_TRUE(id.valid);
    EXPECT_EQ(id.sat, "G06");                 // the larger slip
    EXPECT_FALSE(id.clear);                   // G24 stays over its point with G06 in the model
    EXPECT_EQ(id.runner_up, "G24");
    EXPECT_GT(id.runner_up_conditional, id.runner_up_crit);
}

TEST(InnovationIdentification, CodeRowsEnterNoHypothesis) {
    Epoch e = makeEpoch({});
    for (Eigen::Index i = 0; i < e.v.size(); ++i)
        if (e.sigs[static_cast<size_t>(i)] == "C1C" && e.ids[static_cast<size_t>(i)] == "G09-G12") e.v(i) = 5.0;   // a 5 m code outlier
    const InnovationIdentity id = identifySlippedSatellite(e.ids, e.sigs, e.v, e.S_inv);
    ASSERT_TRUE(id.valid);
    EXPECT_FALSE(id.clear);   // independent rows: the code row moves no phase hypothesis
}
