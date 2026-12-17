/**
 * @file test_mark_keep_iono_free.cpp
 * @brief The mark test on the ionosphere-free part of the applied correction
 *        (@ref GnssProcessor::decideMarkKeepIonoFree, @c network.closed_loop.keep_test_form "applied_iono_free").
 *
 * Every case is a plain epoch of samples: seven unmarked GPS satellites whose steps share a common
 * clock-like jitter of a fraction of a millimetre (robust sigma 0.30 mm, so with seven steps and one
 * tested quantity the bound is 10.10 sigmas, 3.0 mm), and one marked satellite whose step is the case.
 * Each signal's row sigma is 4 mm (2 mm at 30 degrees in the reference files' model), so the
 * ionosphere-free row's sigma is 11.9 mm and the floor 6.0 mm.
 *
 * The cases lock: kept; over the bound and over the floor (the opposite clock and bias step of the
 * injected event); over the bound and under the floor (kept and flagged); no floor without a sigma;
 * no power; no scale (too few references, zero spread, another signal pair); a pure ionosphere step
 * kept within the wide-lane line and refused past it; a one-band step at its ionosphere-free size;
 * a satellite with one phase signal (tested per signal); a third signal; and the refusals the form
 * shares with the per-signal test.
 */

#include <gtest/gtest.h>

#include "realtime/MarkKeep.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kC  = 299792458.0;
constexpr double kL1 = kC / 1575.42e6;
constexpr double kL2 = kC / 1227.60e6;
constexpr double kL5 = kC / 1176.45e6;
constexpr double kSigma = 4.0e-3;   // m: each signal's row sigma
const double kMu2 = (kL2 * kL2) / (kL1 * kL1);
const double kA1  = (kL2 * kL2) / (kL2 * kL2 - kL1 * kL1);

MarkKeepSample sample(const std::string& sat, const std::string& sig, double lambda, double step_m, bool marked,
                      double sigma = kSigma) {
    MarkKeepSample s;
    s.sat = sat;
    s.constellation = sat[0];
    s.signal = sig;
    s.wavelength_m = lambda;
    s.marked = marked;
    s.settled = true;
    s.has_step = true;
    s.step_m = step_m;
    s.phase_sigma_m = sigma;
    return s;
}

/// Seven unmarked satellites with both L1C and L2W, a common step each (median 0, robust sigma 0.30 mm).
std::vector<MarkKeepSample> references(int n = 7) {
    const double d[] = { -0.4e-3, -0.2e-3, -0.1e-3, 0.0, 0.1e-3, 0.3e-3, 0.5e-3 };
    std::vector<MarkKeepSample> v;
    for (int i = 0; i < n; ++i) {
        const std::string sat = "G1" + std::to_string(i);
        v.push_back(sample(sat, "L1C", kL1, d[i], false));
        v.push_back(sample(sat, "L2W", kL2, d[i], false));
    }
    return v;
}

/// The epoch with the marked satellite G05 stepping by s1 on L1C and s2 on L2W.
std::vector<MarkKeepSample> epoch(double s1, double s2, double sigma = kSigma, int n_ref = 7) {
    std::vector<MarkKeepSample> v = references(n_ref);
    v.push_back(sample("G05", "L1C", kL1, s1, true, sigma));
    v.push_back(sample("G05", "L2W", kL2, s2, true, sigma));
    return v;
}

MarkKeepVerdict only(const std::vector<MarkKeepSample>& v) {
    const auto out = decideMarkKeepIonoFree(v);
    EXPECT_EQ(out.size(), 1u);
    return out.empty() ? MarkKeepVerdict{} : out.front();
}

TEST(MarkKeepIonoFree, TheBoundIsThatOfOneTestedQuantity) {
    EXPECT_NEAR(markKeepMultiplier(7, 1, kMarkKeepFalseRefusal), 10.10, 0.01);
    const MarkKeepVerdict v = only(epoch(1.0e-3, 1.0e-3));
    EXPECT_TRUE(v.iono_free);
    EXPECT_EQ(v.n_ref, 7);
    EXPECT_NEAR(v.bound_m, 10.10 * 1.4826 * 0.2e-3, 0.01e-3);
    EXPECT_NEAR(v.floor_m, 0.5 * std::hypot(kA1, 1.0 - kA1) * kSigma, 1e-9);
    EXPECT_NEAR(v.floor_m, 5.96e-3, 0.01e-3);
}

TEST(MarkKeepIonoFree, ASmallStepIsKept) {
    const MarkKeepVerdict v = only(epoch(1.0e-3, 1.0e-3));
    EXPECT_TRUE(v.keep);
    EXPECT_FALSE(v.under_floor);
    EXPECT_NEAR(v.residual_m, 1.0e-3, 1e-9);
    EXPECT_NEAR(v.residual_cyc, 1.0e-3 / (kL1 * kL2 / (kL1 + kL2)), 1e-9);
}

TEST(MarkKeepIonoFree, TheOppositeClockAndBiasStepIsRefused) {
    // Clock +20 mm and both biases -20 mm: the applied correction moves by -40 mm on both signals.
    const MarkKeepVerdict v = only(epoch(-40.0e-3, -40.0e-3));
    EXPECT_FALSE(v.keep);
    EXPECT_EQ(v.why, MarkKeepRefusal::OverBound);
    EXPECT_NEAR(v.residual_m, 40.0e-3, 1e-9);
}

TEST(MarkKeepIonoFree, AStepOverTheBoundAndUnderTheFloorIsKept) {
    const MarkKeepVerdict v = only(epoch(4.0e-3, 4.0e-3));
    EXPECT_GT(v.residual_m, v.bound_m);
    EXPECT_LT(v.residual_m, v.floor_m);
    EXPECT_TRUE(v.keep);
    EXPECT_TRUE(v.under_floor);
}

TEST(MarkKeepIonoFree, WithoutARowSigmaThereIsNoFloor) {
    const MarkKeepVerdict v = only(epoch(4.0e-3, 4.0e-3, 0.0));
    EXPECT_EQ(v.floor_m, 0.0);
    EXPECT_FALSE(v.keep);
    EXPECT_EQ(v.why, MarkKeepRefusal::OverBound);
}

TEST(MarkKeepIonoFree, ABoundOfHalfANarrowLaneCycleHasNoPower) {
    std::vector<MarkKeepSample> v;
    const double d[] = { -40e-3, -20e-3, -10e-3, 0.0, 10e-3, 30e-3, 50e-3 };   // bound 10.10 x 29.7 mm
    for (int i = 0; i < 7; ++i) {
        v.push_back(sample("G1" + std::to_string(i), "L1C", kL1, d[i], false));
        v.push_back(sample("G1" + std::to_string(i), "L2W", kL2, d[i], false));
    }
    v.push_back(sample("G05", "L1C", kL1, 0.0, true));
    v.push_back(sample("G05", "L2W", kL2, 0.0, true));
    const MarkKeepVerdict r = only(v);
    EXPECT_FALSE(r.keep);
    EXPECT_EQ(r.why, MarkKeepRefusal::NoPower);
}

TEST(MarkKeepIonoFree, TooFewReferencesOrNoSpreadHaveNoScale) {
    EXPECT_EQ(only(epoch(0.0, 0.0, kSigma, 3)).why, MarkKeepRefusal::NoScale);
    std::vector<MarkKeepSample> flat;
    for (int i = 0; i < 7; ++i) {
        flat.push_back(sample("G1" + std::to_string(i), "L1C", kL1, 1.0e-3, false));
        flat.push_back(sample("G1" + std::to_string(i), "L2W", kL2, 1.0e-3, false));
    }
    flat.push_back(sample("G05", "L1C", kL1, 1.0e-3, true));
    flat.push_back(sample("G05", "L2W", kL2, 1.0e-3, true));
    EXPECT_EQ(only(flat).why, MarkKeepRefusal::NoScale) << "zero spread";
}

TEST(MarkKeepIonoFree, AReferenceWithAnotherSignalPairIsLeftOutOfTheGroup) {
    // Three references with L1C and L2W, four with L1C and L5Q: the pair (L1C, L2W) has three.
    std::vector<MarkKeepSample> v = references(3);
    const double d[] = { -0.3e-3, 0.0, 0.2e-3, 0.4e-3 };
    for (int i = 0; i < 4; ++i) {
        v.push_back(sample("G2" + std::to_string(i), "L1C", kL1, d[i], false));
        v.push_back(sample("G2" + std::to_string(i), "L5Q", kL5, d[i], false));
    }
    v.push_back(sample("G05", "L1C", kL1, 0.0, true));
    v.push_back(sample("G05", "L2W", kL2, 0.0, true));
    EXPECT_EQ(only(v).why, MarkKeepRefusal::NoScale);
}

TEST(MarkKeepIonoFree, APureIonosphereStepWithinTheWideLaneLineIsKept) {
    const double g = 0.10;   // m of slant ionosphere on L1: the ionosphere-free step is nil
    const MarkKeepVerdict v = only(epoch(g, kMu2 * g));
    EXPECT_NEAR(v.residual_m, 0.0, 1e-9);
    EXPECT_NEAR(v.wide_lane_cyc, g / kL1 - kMu2 * g / kL2, 1e-6);
    EXPECT_NEAR(v.wide_lane_cyc, -0.149, 0.001);
    EXPECT_TRUE(v.keep);
}

TEST(MarkKeepIonoFree, APureIonosphereStepPastTheWideLaneLineIsRefused) {
    const double g = 0.20;   // -0.298 wide-lane cycle
    const MarkKeepVerdict v = only(epoch(g, kMu2 * g));
    EXPECT_GT(std::abs(v.wide_lane_cyc), kMarkKeepWideLaneLineCyc);
    EXPECT_FALSE(v.keep);
    EXPECT_EQ(v.why, MarkKeepRefusal::WideLane);
}

TEST(MarkKeepIonoFree, AOneBandStepIsTestedAtItsIonoFreeSize) {
    // +10 mm on L1C only: 25.5 mm of ionosphere-free step, as the user's ionosphere-free row sees it.
    const MarkKeepVerdict v = only(epoch(10.0e-3, 0.0));
    EXPECT_NEAR(v.residual_m, kA1 * 10.0e-3, 1e-9);
    EXPECT_NEAR(v.residual_m, 25.46e-3, 0.01e-3);
    EXPECT_FALSE(v.keep);
    EXPECT_EQ(v.why, MarkKeepRefusal::OverBound);
}

TEST(MarkKeepIonoFree, ASatelliteWithOnePhaseSignalIsTestedPerSignal) {
    std::vector<MarkKeepSample> v = references();
    v.push_back(sample("G05", "L1C", kL1, 1.0e-3, true));
    const MarkKeepVerdict kept = only(v);
    EXPECT_FALSE(kept.iono_free);
    EXPECT_TRUE(kept.keep);
    EXPECT_EQ(decideMarkKeep(v).front().residual_cyc, kept.residual_cyc) << "the per-signal verdict";
    v.back().step_m = 10.0e-3;
    const MarkKeepVerdict refused = only(v);
    EXPECT_FALSE(refused.iono_free);
    EXPECT_EQ(refused.why, MarkKeepRefusal::OverBound);
}

/// Seven references with L1C, L2W and L5Q: L5Q carries a small departure of its own.
std::vector<MarkKeepSample> threeSignalEpoch(double s1, double s2, double s5) {
    std::vector<MarkKeepSample> v = references();
    const double e[] = { 0.3e-3, -0.2e-3, 0.0, 0.1e-3, -0.4e-3, 0.2e-3, 0.5e-3 };
    for (int i = 0; i < 7; ++i) v.push_back(sample("G1" + std::to_string(i), "L5Q", kL5, v[2 * i].step_m + e[i], false));
    v.push_back(sample("G05", "L1C", kL1, s1, true));
    v.push_back(sample("G05", "L2W", kL2, s2, true));
    v.push_back(sample("G05", "L5Q", kL5, s5, true));
    return v;
}

TEST(MarkKeepIonoFree, AThirdSignalIsTestedOnItsResidualAfterThePair) {
    const double g = 0.05;
    const double mu5 = (kL5 * kL5) / (kL1 * kL1);
    const MarkKeepVerdict iono = only(threeSignalEpoch(g, kMu2 * g, mu5 * g));
    EXPECT_TRUE(iono.keep) << "a pure ionosphere step moves no residual";
    const MarkKeepVerdict l5 = only(threeSignalEpoch(0.0, 0.0, 20.0e-3));
    EXPECT_FALSE(l5.keep) << "a step of L5Q alone";
    EXPECT_EQ(l5.why, MarkKeepRefusal::OverBound);
    EXPECT_NEAR(l5.residual_m, 0.0, 1e-9) << "the pair did not move";
    EXPECT_NEAR(markKeepMultiplier(7, 2, kMarkKeepFalseRefusal), l5.multiplier, 1e-12) << "split over two quantities";
}

TEST(MarkKeepIonoFree, TheRefusalsSharedWithThePerSignalTest) {
    std::vector<MarkKeepSample> unsettled = epoch(0.0, 0.0);
    unsettled.back().settled = false;
    EXPECT_EQ(only(unsettled).why, MarkKeepRefusal::Unsettled);
    std::vector<MarkKeepSample> no_history = epoch(0.0, 0.0);
    no_history.back().has_step = false;
    EXPECT_EQ(only(no_history).why, MarkKeepRefusal::NoHistory);
    std::vector<MarkKeepSample> wide = references(2);
    for (const char* sat : { "G05", "G06" }) {
        wide.push_back(sample(sat, "L1C", kL1, 0.0, true));
        wide.push_back(sample(sat, "L2W", kL2, 0.0, true));
    }
    const auto both = decideMarkKeepIonoFree(wide);
    ASSERT_EQ(both.size(), 2u);
    EXPECT_EQ(both[0].why, MarkKeepRefusal::DatumWide);
    EXPECT_EQ(both[1].why, MarkKeepRefusal::DatumWide);
    EXPECT_TRUE(decideMarkKeepIonoFree(references()).empty()) << "no mark, no verdict";
    EXPECT_STREQ(markKeepRefusalName(MarkKeepRefusal::WideLane), "wide_lane");
}

}  // namespace
}  // namespace GnssProcessor
