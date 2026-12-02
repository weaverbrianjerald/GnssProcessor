/**
 * @file test_network_postfit_slip.cpp
 * @brief The post-fit slip flag's arithmetic (include/network/qc/PostFitSlip.hpp, card PSF): the projection on the
 *        direction the slant ionosphere cannot absorb, the frozen bar from the pool, the station-band scale, the gate
 *        selection (worst first; freed, dispatched, in-episode and unstepped links skipped) and the commit (pool,
 *        histories, episodes and their end).
 */

#include <gtest/gtest.h>

#include "network/qc/PostFitSlip.hpp"

#include <cmath>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)

/// A state whose station 0, band of 40 degrees, holds @p n steps alternating +-a (m) at 30 s before @p t.
PostFitSlipState stateWithHistory(double t, int n, double a) {
    PostFitSlipState st;
    auto& d = st.sta_band_dp[{0, 2}];   // 40 degrees is the sign test's band 2, [35, 50)
    for (int k = n; k >= 1; --k) d.push_back({t - 30.0 * k + 0.5, (k % 2 ? 1.0 : -1.0) * a * (1.0 + 0.1 * (k % 5))});
    return st;
}

PostFitSlipSample sample(int sta, const std::string& sat, double el, double p) {
    PostFitSlipSample s;
    s.sta = sta;
    s.sat = sat;
    s.elev_deg = el;
    s.p_m = p;
    return s;
}

}  // namespace

TEST(PostFitSlip, AnIonosphereShapedResidualProjectsToZero) {
    // The slant ionosphere enters the phases as -(1, mu2) I: no component along u.
    const double mu2 = (kL2 / kL1) * (kL2 / kL1);
    EXPECT_NEAR(postFitSlipProjection(-0.01, -0.01 * mu2, kL1, kL2), 0.0, 1e-15);
    // The (+4, +5) slip's residual left after the ionosphere: 16.9 mm along u.
    const double r1 = 4 * kL1, r2 = 5 * kL2;
    const double t = (r1 + mu2 * r2) / (1 + mu2 * mu2);   // the part the ionosphere absorbs
    EXPECT_NEAR(std::abs(postFitSlipProjection(r1 - t, r2 - mu2 * t, kL1, kL2)), 0.0169, 2e-4);
}

TEST(PostFitSlip, TheBarNeedsTenOverAlphaValuesAndIsTheUpperQuantile) {
    std::deque<double> pool;
    for (int k = 0; k < 99999; ++k) pool.push_back(1.0);
    const PostFitSlipBar cold = postFitSlipBar(pool, 1e-4);   // 99,999 < 100,000: the normal-theory bar
    EXPECT_TRUE(cold.formed);
    EXPECT_FALSE(cold.empirical);
    EXPECT_DOUBLE_EQ(cold.z_bar, kPostFitSlipNormalZ);
    EXPECT_NEAR(std::erfc(kPostFitSlipNormalZ / std::sqrt(2.0)), kPostFitSlipAlpha, 1e-9);   // two-sided level
    pool.push_back(1.0);
    for (int k = 0; k < 5; ++k) pool[static_cast<std::size_t>(k)] = 50.0 + k;   // five large values in 100,000
    const PostFitSlipBar b = postFitSlipBar(pool, 1e-4);
    ASSERT_TRUE(b.formed);
    EXPECT_TRUE(b.empirical);
    EXPECT_EQ(b.pool_n, 100000u);
    EXPECT_DOUBLE_EQ(b.z_bar, 1.0);   // ten values beyond the quantile: the five large ones do not move it
}

TEST(PostFitSlip, TheScaleNeedsFiftyValuesInTheSpan) {
    const double t = 1.0e6;
    EXPECT_TRUE(std::isnan(postFitSlipScale(stateWithHistory(t, 49, 0.001), 0, 2, t)));
    const double s = postFitSlipScale(stateWithHistory(t, 60, 0.001), 0, 2, t);
    EXPECT_GT(s, 0.0005);
    EXPECT_LT(s, 0.002);
    // Values older than the span do not count.
    EXPECT_TRUE(std::isnan(postFitSlipScale(stateWithHistory(t + 1800.0, 60, 0.001), 0, 2, t + 3600.0)));
}

TEST(PostFitSlip, TheGateTakesTheWorstStepAboveTheBarAndSkipsTheOthers) {
    const double t = 1.0e6;
    PostFitSlipState st = stateWithHistory(t, 60, 0.001);
    for (const char* sat : {"G01", "G02", "G03", "G04", "G05"}) st.last_p[{0, sat}] = {t - 30.0, 0.0};
    PostFitSlipBar bar;
    bar.formed = true;
    bar.z_bar = 5.0;
    std::vector<PostFitSlipSample> v = {sample(0, "G01", 40, 0.002), sample(0, "G02", 40, 0.020),
                                        sample(0, "G03", 40, 0.030), sample(0, "G04", 40, 0.050),
                                        sample(0, "G05", 40, 0.040), sample(0, "G06", 40, 0.090)};
    v[3].freed = true;                                   // G04: freed by a detector
    st.episode_until[{0, "G05"}] = t + 100.0;            // G05: in an episode, still tested
    std::map<std::pair<int, int>, double> scales;
    std::set<std::pair<int, std::string>> dispatched{{0, "G03"}};   // G03: already dispatched
    const auto pick = postFitSlipSelectGateLink(st, v, bar, scales, dispatched, t);   // G06: no step
    ASSERT_TRUE(pick.has_value());
    EXPECT_EQ(pick->sat, "G05");                         // the worst tested step: the link in its episode
    EXPECT_GT(pick->z, 5.0);
    // Without G05, the next worst: G02 (G01 is under the bar).
    st.episode_until.clear();
    std::vector<PostFitSlipSample> w = {v[0], v[1], v[2], v[3], v[5]};
    const auto pick2 = postFitSlipSelectGateLink(st, w, bar, scales, dispatched, t);
    ASSERT_TRUE(pick2.has_value());
    EXPECT_EQ(pick2->sat, "G02");
    // No bar: no test.
    PostFitSlipBar none;
    EXPECT_FALSE(postFitSlipSelectGateLink(st, v, none, scales, {}, t).has_value());
}

TEST(PostFitSlip, TheCommitPoolsCleanLinksOpensEpisodesAndEndsThem) {
    const double t = 1.0e6;
    PostFitSlipState st = stateWithHistory(t, 60, 0.001);
    st.last_p[{0, "G01"}] = {t - 30.0, 0.0};
    st.last_p[{0, "G02"}] = {t - 30.0, 0.0};
    std::map<std::pair<int, int>, double> scales;
    const std::vector<PostFitSlipSample> v = {sample(0, "G01", 40, 0.001), sample(0, "G02", 40, 0.020)};
    postFitSlipCommit(st, v, scales, {{0, "G02"}}, t, 1e-4);
    EXPECT_EQ(st.pool_z.size(), 1u);                     // G01 pooled, G02 dispatched
    EXPECT_EQ(st.counters.tested, 1);
    EXPECT_DOUBLE_EQ(st.episode_until.at({0, "G02"}), t + kPostFitSlipEpisodeS);
    EXPECT_DOUBLE_EQ(st.last_p.at({0, "G02"}).second, 0.020);
    // After the episode the link is back in the pools: the re-coupling edge.
    st.last_p[{0, "G02"}] = {t + kPostFitSlipEpisodeS - 30.0, 0.020};
    const auto back = postFitSlipCommit(st, {sample(0, "G02", 40, 0.021)}, scales, {}, t + kPostFitSlipEpisodeS, 1e-4);
    ASSERT_EQ(back.size(), 1u);
    EXPECT_EQ(back[0].second, "G02");
    EXPECT_EQ(st.counters.recoupled, 1);
}
